// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#ifndef OPENSWX_SRC_DRAWING_HIDDEN_LINE_GEOMETRY_H_
#define OPENSWX_SRC_DRAWING_HIDDEN_LINE_GEOMETRY_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "openswx/drawing_geometry.h"

namespace openswx {

/// Finds the parts of lines that the faces of a view hide. Projects the faces
/// once and sorts them into a grid, so that many lines can be tested.
class FaceOccluder {
public:
  FaceOccluder(std::span<const FaceTessellation> faces,
               const std::array<double, 9> &model_to_view);

  std::vector<LineVisibilitySpan> Split(const Line3D &line);

private:
  struct Point {
    double x = 0.0;
    double y = 0.0;
    double depth = 0.0;
  };
  // The first and the last cell that a range covers.
  struct CellRange {
    std::size_t first = 0u;
    std::size_t last = 0u;
  };

  static Point Project(const std::array<double, 9> &matrix, Vec3 point);
  CellRange Cells(double low, double high, double origin, double size) const;

  std::array<double, 9> model_to_view_;
  std::vector<std::array<Point, 3>> triangles_;
  std::size_t side_ = 1u;
  Vec2 origin_;
  Vec2 cell_;
  // The triangles of cell i are cell_triangles_[cell_begin_[i]] and following.
  std::vector<std::size_t> cell_begin_;
  std::vector<uint32_t> cell_triangles_;
  // The last line that each triangle was tested against.
  std::vector<uint64_t> tested_;
  uint64_t line_ = 0u;
};

} // namespace openswx

#endif // OPENSWX_SRC_DRAWING_HIDDEN_LINE_GEOMETRY_H_
