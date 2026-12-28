// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "drawing_hidden_line_geometry.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace openswx {
namespace {

struct ParameterInterval {
  double start = 0.0;
  double end = 1.0;
};

double ColumnDot(const std::array<double, 9> &matrix, std::size_t column,
                 Vec3 point) {
  return matrix[column] * point.x + matrix[3u + column] * point.y +
         matrix[6u + column] * point.z;
}

bool ClipLinearLowerBound(double value_at_start, double value_at_end,
                          double lower_bound, ParameterInterval &interval) {
  constexpr double kLinearTolerance = 1e-18;
  const double delta = value_at_end - value_at_start;
  if (std::abs(delta) < kLinearTolerance) {
    return value_at_start >= lower_bound;
  }
  const double crossing = (lower_bound - value_at_start) / delta;
  if (delta > 0.0) {
    interval.start = std::max(interval.start, crossing);
  } else {
    interval.end = std::min(interval.end, crossing);
  }
  return interval.start < interval.end;
}

} // namespace

FaceOccluder::Point FaceOccluder::Project(const std::array<double, 9> &matrix,
                                          Vec3 point) {
  return {ColumnDot(matrix, 0u, point), ColumnDot(matrix, 1u, point),
          ColumnDot(matrix, 2u, point)};
}

FaceOccluder::FaceOccluder(std::span<const FaceTessellation> faces,
                           const std::array<double, 9> &model_to_view)
    : model_to_view_(model_to_view) {
  constexpr std::size_t kMaximumSide = 256u;
  for (const FaceTessellation &face : faces) {
    for (const std::array<uint32_t, 3> &indices : face.triangles) {
      if (std::any_of(indices.begin(), indices.end(), [&](uint32_t index) {
            return index >= face.vertices.size();
          }))
        continue;
      const std::array<Point, 3> triangle = {
          Project(model_to_view, face.vertices[indices[0]]),
          Project(model_to_view, face.vertices[indices[1]]),
          Project(model_to_view, face.vertices[indices[2]])};
      if (std::all_of(triangle.begin(), triangle.end(), [](const Point &point) {
            return std::isfinite(point.x) && std::isfinite(point.y);
          }))
        triangles_.push_back(triangle);
    }
  }
  if (triangles_.empty())
    return;

  Vec2 low = {triangles_[0][0].x, triangles_[0][0].y}, high = low;
  for (const auto &triangle : triangles_) {
    for (const Point &point : triangle) {
      low = {std::min(low.x, point.x), std::min(low.y, point.y)};
      high = {std::max(high.x, point.x), std::max(high.y, point.y)};
    }
  }
  side_ = std::clamp(static_cast<std::size_t>(
                         std::sqrt(static_cast<double>(triangles_.size()))),
                     std::size_t{1}, kMaximumSide);
  origin_ = low;
  cell_ = {(high.x - low.x) / static_cast<double>(side_),
           (high.y - low.y) / static_cast<double>(side_)};

  // Counts the triangles of each cell, then puts them there.
  const auto for_each_cell = [&](const std::array<Point, 3> &triangle,
                                 const auto &function) {
    const auto [left, right] =
        std::minmax({triangle[0].x, triangle[1].x, triangle[2].x});
    const auto [bottom, top] =
        std::minmax({triangle[0].y, triangle[1].y, triangle[2].y});
    const CellRange columns = Cells(left, right, origin_.x, cell_.x);
    const CellRange rows = Cells(bottom, top, origin_.y, cell_.y);
    for (std::size_t row = rows.first; row <= rows.last; ++row) {
      for (std::size_t column = columns.first; column <= columns.last; ++column)
        function(row * side_ + column);
    }
  };
  cell_begin_.assign(side_ * side_ + 1u, 0u);
  for (const auto &triangle : triangles_)
    for_each_cell(triangle, [&](std::size_t cell) { ++cell_begin_[cell + 1u]; });
  for (std::size_t cell = 1u; cell < cell_begin_.size(); ++cell)
    cell_begin_[cell] += cell_begin_[cell - 1u];
  cell_triangles_.resize(cell_begin_.back());
  std::vector<std::size_t> next(cell_begin_.begin(), cell_begin_.end() - 1);
  for (std::size_t index = 0u; index < triangles_.size(); ++index) {
    for_each_cell(triangles_[index], [&](std::size_t cell) {
      cell_triangles_[next[cell]++] = static_cast<uint32_t>(index);
    });
  }
  tested_.assign(triangles_.size(), 0u);
}

FaceOccluder::CellRange FaceOccluder::Cells(double low, double high,
                                            double origin, double size) const {
  // Wider than the tolerance of the test against a triangle.
  constexpr double kMarginM = 1e-8;
  const auto cell = [&](double value) {
    const double position = size > 0.0 ? (value - origin) / size : 0.0;
    return static_cast<std::size_t>(
        std::clamp(position, 0.0, static_cast<double>(side_ - 1u)));
  };
  return {cell(low - kMarginM), cell(high + kMarginM)};
}

std::vector<LineVisibilitySpan> FaceOccluder::Split(const Line3D &line) {
  constexpr double kBarycentricTolerance = 1e-9;
  constexpr double kDepthToleranceM = 1e-7;
  constexpr double kParameterMergeTolerance = 1e-8;
  const Point line_start = Project(model_to_view_, line.start);
  const Point line_end = Project(model_to_view_, line.end);
  if (triangles_.empty() || !std::isfinite(line_start.x) ||
      !std::isfinite(line_start.y) || !std::isfinite(line_end.x) ||
      !std::isfinite(line_end.y))
    return {{0.0, 1.0, false}};
  std::vector<ParameterInterval> hidden_intervals;

  ++line_;
  const CellRange columns =
      Cells(std::min(line_start.x, line_end.x),
            std::max(line_start.x, line_end.x), origin_.x, cell_.x);
  const CellRange rows =
      Cells(std::min(line_start.y, line_end.y),
            std::max(line_start.y, line_end.y), origin_.y, cell_.y);
  for (std::size_t row = rows.first; row <= rows.last; ++row) {
    const std::size_t begin = cell_begin_[row * side_ + columns.first];
    const std::size_t end = cell_begin_[row * side_ + columns.last + 1u];
    for (std::size_t entry = begin; entry < end; ++entry) {
      const uint32_t triangle = cell_triangles_[entry];
      if (tested_[triangle] == line_)
        continue;
      tested_[triangle] = line_;
      const auto &[a, b, c] = triangles_[triangle];
      const double denominator =
          (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
      if (std::abs(denominator) < 1e-18)
        continue;
      const auto weights = [&, &a = a, &b = b, &c = c](Point point) {
        const double weight_a =
            ((b.y - c.y) * (point.x - c.x) + (c.x - b.x) * (point.y - c.y)) /
            denominator;
        const double weight_b =
            ((c.y - a.y) * (point.x - c.x) + (a.x - c.x) * (point.y - c.y)) /
            denominator;
        return std::array<double, 3>{weight_a, weight_b,
                                     1.0 - weight_a - weight_b};
      };
      const std::array<double, 3> start_weights = weights(line_start);
      const std::array<double, 3> end_weights = weights(line_end);
      ParameterInterval interval;
      bool intersects = true;
      for (std::size_t index = 0u; index < 3u; ++index) {
        if (!ClipLinearLowerBound(start_weights[index], end_weights[index],
                                  -kBarycentricTolerance, interval)) {
          intersects = false;
          break;
        }
      }
      if (!intersects)
        continue;

      const double face_depth_at_start = start_weights[0] * a.depth +
                                         start_weights[1] * b.depth +
                                         start_weights[2] * c.depth;
      const double face_depth_at_end = end_weights[0] * a.depth +
                                       end_weights[1] * b.depth +
                                       end_weights[2] * c.depth;
      const double depth_difference_at_start =
          face_depth_at_start - line_start.depth;
      const double depth_difference_at_end = face_depth_at_end - line_end.depth;
      if (!ClipLinearLowerBound(depth_difference_at_start,
                                depth_difference_at_end, kDepthToleranceM,
                                interval)) {
        continue;
      }
      interval.start = std::clamp(interval.start, 0.0, 1.0);
      interval.end = std::clamp(interval.end, 0.0, 1.0);
      if (interval.end - interval.start > kParameterMergeTolerance) {
        hidden_intervals.push_back(interval);
      }
    }
  }

  if (hidden_intervals.empty())
    return {{0.0, 1.0, false}};
  std::sort(hidden_intervals.begin(), hidden_intervals.end(),
            [](const ParameterInterval &left, const ParameterInterval &right) {
              return left.start < right.start;
            });
  std::vector<ParameterInterval> merged;
  for (const ParameterInterval interval : hidden_intervals) {
    if (merged.empty() ||
        interval.start > merged.back().end + kParameterMergeTolerance) {
      merged.push_back(interval);
    } else {
      merged.back().end = std::max(merged.back().end, interval.end);
    }
  }

  std::vector<LineVisibilitySpan> spans;
  double cursor = 0.0;
  for (const ParameterInterval interval : merged) {
    if (interval.start > cursor + kParameterMergeTolerance) {
      spans.push_back({cursor, interval.start, false});
    }
    spans.push_back({std::max(cursor, interval.start), interval.end, true});
    cursor = interval.end;
  }
  if (cursor < 1.0 - kParameterMergeTolerance) {
    spans.push_back({cursor, 1.0, false});
  }
  return spans;
}

std::vector<LineVisibilitySpan> DrawingGeometryReader::SplitLineByTessellation(
    const Line3D &line, std::span<const FaceTessellation> faces,
    const std::array<double, 9> &model_to_view) {
  return FaceOccluder(faces, model_to_view).Split(line);
}

bool DrawingGeometryReader::IsLineHiddenByTessellation(
    const Line3D &line, std::span<const FaceTessellation> faces,
    const std::array<double, 9> &model_to_view) {
  double hidden_fraction = 0.0;
  for (const LineVisibilitySpan span :
       SplitLineByTessellation(line, faces, model_to_view)) {
    if (span.hidden)
      hidden_fraction += span.end_fraction - span.start_fraction;
  }
  return hidden_fraction >= 0.5;
}

} // namespace openswx
