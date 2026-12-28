// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "tolerant_spline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "nurbs_patch.h"
#include "nurbs_wire.h"

namespace openswstep::internal {
namespace {
using namespace openparasolid;
constexpr unsigned kMaxTrimDepth = 64;

const GeometryObject* Object(const Model& model, NodeId id) {
  const auto* node = model.FindNode(id);
  return node && node->geometry ? &model.geometry()[*node->geometry] : nullptr;
}
// The curve of a fin in the parameter space of its surface. Senses do not
// change the course of a curve or its parameter; the ends are compared with the
// vertices later.
const NurbsCurveGeometry* ParameterCurve(const Model& model,
                                         const BoundFinGeometry& fin) {
  auto id = fin.curve;
  for (unsigned depth = 0; depth < kMaxTrimDepth; ++depth) {
    const auto* object = Object(model, id);
    if (!object) return nullptr;
    if (const auto* trim =
            std::get_if<TrimmedCurveGeometry>(&object->payload)) {
      id = trim->basis_curve;
      continue;
    }
    const auto* curve = std::get_if<SurfaceCurveGeometry>(&object->payload);
    if (!curve || curve->surface != fin.surface) return nullptr;
    const auto* basis = Object(model, curve->parameter_curve);
    if (!basis) return nullptr;
    const auto* spline = std::get_if<NurbsCurveGeometry>(&basis->payload);
    if (!spline || spline->controls.rational ||
        spline->controls.dimension != 2 || spline->axis.periodic ||
        spline->axis.closed ||
        spline->controls.values.size() !=
            2 * std::size_t{spline->axis.control_count})
      return nullptr;
    return spline;
  }
  return nullptr;
}
double Length(Vector3 a, Vector3 b) {
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}
using Lifted = Result<std::optional<NurbsCurveGeometry>>;
// The greatest lengths of the first three derivatives of one coordinate of a
// polynomial curve between two of its knots, from its Bezier controls.
std::array<double, 3> DerivativeBounds(std::vector<double> controls,
                                       double span) {
  std::array<double, 3> out{};
  for (auto &bound : out) {
    if (controls.size() < 2)
      break;
    const double scale = static_cast<double>(controls.size() - 1) / span;
    for (std::size_t i = 0; i + 1 < controls.size(); ++i) {
      controls[i] = scale * (controls[i + 1] - controls[i]);
      bound = std::max(bound, std::abs(controls[i]));
    }
    controls.pop_back();
  }
  return out;
}
// A polynomial curve up to the third degree in the parameter space of a
// cylinder. Cubic pieces with its ends and tangents have the exact height. They
// differ across the axis by at most h^4 / 384 times the fourth derivative of
// r exp(i a), which is bounded by the derivatives of the angle a.
Result<std::optional<NurbsCurveGeometry>>
CurveOnCylinder(const CylinderGeometry &cylinder,
                const NurbsCurveGeometry &curve, double allowance,
                uint64_t &checks) {
  using Return = Result<std::optional<NurbsCurveGeometry>>;
  constexpr double kMaxPieces = 4096;
  if (curve.axis.degree < 2 || curve.axis.degree > 3)
    return Return::Ok(std::nullopt);
  const auto n = cylinder.axis, x = cylinder.x_axis, o = cylinder.origin;
  const Vector3 y{n.y * x.z - n.z * x.y, n.z * x.x - n.x * x.z,
                  n.x * x.y - n.y * x.x};
  NurbsCurveGeometry out;
  out.axis.degree = 3;
  out.controls.dimension = 3;
  const auto add = [&](double c, double s, double h) {
    out.controls.values.insert(out.controls.values.end(),
                               {o.x + c * x.x + s * y.x + h * n.x,
                                o.y + c * x.y + s * y.y + h * n.y,
                                o.z + c * x.z + s * y.z + h * n.z});
  };
  auto flat = curve; // with a third coordinate of zero
  flat.controls.dimension = 3;
  flat.controls.values.clear();
  for (std::size_t i = 0; i < curve.controls.values.size(); i += 2)
    flat.controls.values.insert(
        flat.controls.values.end(),
        {curve.controls.values[i], curve.controls.values[i + 1], 0});
  double used = 0;
  for (std::size_t k = 0; k + 1 < curve.axis.knots.size(); ++k) {
    const double low = curve.axis.knots[k], high = curve.axis.knots[k + 1];
    const auto bezier = RestrictNurbsWire(flat, low, high, checks);
    if (!bezier.ok())
      return Return::Err(bezier.error());
    const auto &p = bezier.value().controls.values;
    if (p.size() != 3 * (std::size_t{curve.axis.degree} + 1))
      return Return::Ok(std::nullopt);
    std::vector<double> angles;
    for (std::size_t i = 0; i < p.size(); i += 3)
      angles.push_back(p[i]);
    const auto [a, b, c] = DerivativeBounds(angles, high - low);
    const double fourth = cylinder.radius * (a * a * a * a + 6 * a * a * b +
                                             3 * b * b + 4 * a * c);
    const double count =
        std::max(1., std::ceil((high - low) *
                               std::pow(fourth / (384 * allowance), .25)));
    used += count;
    if (!(used <= kMaxPieces))
      return Return::Ok(std::nullopt);
    const auto pieces = static_cast<unsigned>(count);
    for (unsigned i = 0; i <= pieces; ++i) {
      const double t =
          i == pieces ? high
                      : std::lerp(low, high, static_cast<double>(i) / count);
      const auto at = EvaluateCurve(GeometryPayload{bezier.value()}, t);
      if (!at.ok())
        return Return::Err(at.error());
      const double step = (high - low) / count / 3,
                   turn = step * at.value().first_derivative.x,
                   climb = step * at.value().first_derivative.y,
                   angle = at.value().position.x,
                   height = at.value().position.y,
                   cosine = cylinder.radius * std::cos(angle),
                   sine = cylinder.radius * std::sin(angle);
      // The control points before, at and after this end.
      if (i)
        add(cosine + turn * sine, sine - turn * cosine, height - climb);
      if (i || !k) {
        add(cosine, sine, height);
        out.axis.knots.push_back(t);
        out.axis.multiplicities.push_back(3);
      }
      if (i < pieces)
        add(cosine - turn * sine, sine + turn * cosine, height + climb);
    }
  }
  out.axis.multiplicities.front() = 4;
  out.axis.multiplicities.back() = 4;
  out.axis.control_count =
      static_cast<uint32_t>(out.controls.values.size() / 3);
  return Return::Ok(std::move(out));
}
// A straight curve in the parameter space of a cylinder that is no parameter
// line is a helix. Cubic pieces with its ends and tangents differ from it by at
// most r h^4 / 384 for a turn of h, because its fourth derivative has length r.
std::optional<NurbsCurveGeometry> Helix(const CylinderGeometry& cylinder,
                                        const NurbsCurveGeometry& curve,
                                        double allowance) {
  if (curve.axis.degree != 1 || curve.axis.control_count != 2)
    return std::nullopt;
  const auto& p = curve.controls.values;
  const double turn = p[2] - p[0], rise = p[3] - p[1];
  if (!std::isfinite(rise) || !(std::abs(turn) < 2 * std::numbers::pi))
    return std::nullopt;
  const double count = std::ceil(
      std::abs(turn) * std::pow(cylinder.radius / (384 * allowance), .25));
  if (!(count >= 1 && count <= 4096)) return std::nullopt;
  const auto pieces = static_cast<unsigned>(count);
  const auto n = cylinder.axis, x = cylinder.x_axis, o = cylinder.origin;
  const Vector3 y{n.y * x.z - n.z * x.y, n.z * x.x - n.x * x.z,
                  n.x * x.y - n.y * x.x};
  const double low = curve.axis.knots.front(), high = curve.axis.knots.back();
  NurbsCurveGeometry out;
  out.axis.degree = 3;
  out.axis.control_count = 3 * pieces + 1;
  out.controls.dimension = 3;
  for (unsigned i = 0; i <= pieces; ++i) {
    const double part = static_cast<double>(i) / pieces,
                 angle = p[0] + part * turn, height = p[1] + part * rise,
                 c = cylinder.radius * std::cos(angle),
                 s = cylinder.radius * std::sin(angle),
                 step = turn / pieces / 3, climb = rise / pieces / 3;
    // The control points before, at and after this end.
    for (const int side : {-1, 0, 1}) {
      if ((!i && side < 0) || (i == pieces && side > 0)) continue;
      const double a = c - side * step * s, b = s + side * step * c,
                   h = height + side * climb;
      out.controls.values.insert(
          out.controls.values.end(),
          {o.x + a * x.x + b * y.x + h * n.x, o.y + a * x.y + b * y.y + h * n.y,
           o.z + a * x.z + b * y.z + h * n.z});
    }
    out.axis.knots.push_back(i == pieces ? high : std::lerp(low, high, part));
    out.axis.multiplicities.push_back(i && i < pieces ? 3 : 4);
  }
  return out;
}
Lifted OnPlane(const PlaneGeometry& plane, NurbsCurveGeometry curve) {
  const auto n = plane.normal, x = plane.x_axis;
  const Vector3 y{n.y * x.z - n.z * x.y, n.z * x.x - n.x * x.z,
                  n.x * x.y - n.y * x.x};
  const auto uv = std::move(curve.controls.values);
  curve.controls.values.clear();
  curve.controls.dimension = 3;
  for (std::size_t i = 0; i < uv.size(); i += 2)
    curve.controls.values.insert(
        curve.controls.values.end(),
        {plane.origin.x + uv[i] * x.x + uv[i + 1] * y.x,
         plane.origin.y + uv[i] * x.y + uv[i + 1] * y.y,
         plane.origin.z + uv[i] * x.z + uv[i + 1] * y.z});
  return Lifted::Ok(std::move(curve));
}
// A curve that is one straight piece along U (`along_u`) or V, at the constant
// other parameter `at`.
struct ParameterSegment {
  bool along_u;
  double at, first, last;  // in the direction of the fin
};
std::optional<ParameterSegment> Segment(const NurbsCurveGeometry& curve,
                                        double first, double last) {
  const auto& p = curve.controls.values;
  if (curve.axis.degree != 1 || curve.axis.control_count != 2 ||
      std::min(first, last) != curve.axis.knots.front() ||
      std::max(first, last) != curve.axis.knots.back())
    return std::nullopt;
  const bool along_u = p[1] == p[3];
  if (along_u == (p[0] == p[2])) return std::nullopt;
  ParameterSegment out{along_u, along_u ? p[1] : p[0], p[along_u ? 0 : 1],
                       p[along_u ? 2 : 3]};
  if (first > last) std::swap(out.first, out.last);
  return out;
}
// Tolerant curves can run slightly beyond the ends of a B-surface. The face
// ends there, so that its edge has to follow the end itself.
std::optional<ParameterSegment> Inside(const NurbsSurfaceGeometry &surface,
                                       ParameterSegment segment) {
  constexpr double kMaxExcess = 1e-3; // of the domain
  const auto move = [](const SplineAxis &axis, double &value) {
    if (axis.knots.size() < 2)
      return false;
    const double low = axis.knots.front(), high = axis.knots.back(),
                 before = value;
    value = std::clamp(value, low, high);
    return std::abs(value - before) <= kMaxExcess * (high - low);
  };
  const auto &along = segment.along_u ? surface.u : surface.v,
             &across = segment.along_u ? surface.v : surface.u;
  if (!move(across, segment.at) || !move(along, segment.first) ||
      !move(along, segment.last) || segment.first == segment.last)
    return std::nullopt;
  return segment;
}
// A straight or circular line of a cylinder. The arc is an exact rational
// spline whose knots are angles.
struct CylinderLine {
  NurbsCurveGeometry curve;
  std::optional<CircleGeometry> circle;
};
std::optional<CylinderLine> OnCylinder(const CylinderGeometry& cylinder,
                                       const ParameterSegment& segment) {
  const auto n = cylinder.axis, x = cylinder.x_axis, o = cylinder.origin;
  const Vector3 y{n.y * x.z - n.z * x.y, n.z * x.x - n.x * x.z,
                  n.x * x.y - n.y * x.x};
  const double low = std::min(segment.first, segment.last),
               high = std::max(segment.first, segment.last);
  CylinderLine out;
  auto& controls = out.curve.controls;
  auto& axis = out.curve.axis;
  const auto add = [&](double angle, double height, double scale, double w) {
    const double c = cylinder.radius * scale * std::cos(angle),
                 s = cylinder.radius * scale * std::sin(angle);
    controls.values.insert(controls.values.end(),
                           {w * (o.x + c * x.x + s * y.x + height * n.x),
                            w * (o.y + c * x.y + s * y.y + height * n.y),
                            w * (o.z + c * x.z + s * y.z + height * n.z)});
    if (controls.rational) controls.values.push_back(w);
  };
  if (!segment.along_u) {
    controls.dimension = 3;
    axis.degree = 1;
    axis.control_count = 2;
    axis.knots = {low, high};
    axis.multiplicities = {2, 2};
    add(segment.at, low, 1, 1);
    add(segment.at, high, 1, 1);
    return out;
  }
  if (!(high - low < 2 * std::numbers::pi)) return std::nullopt;
  const auto pieces =
      1 + static_cast<unsigned>((high - low) / (std::numbers::pi / 2));
  const double half = (high - low) / pieces / 2, w = std::cos(half);
  controls.dimension = 4;
  controls.rational = true;
  axis.degree = 2;
  axis.control_count = 2 * pieces + 1;
  add(low, segment.at, 1, 1);
  for (unsigned i = 0; i < pieces; ++i) {
    add(low + (2 * i + 1) * half, segment.at, 1 / w, w);
    add(i + 1 == pieces ? high : low + (2 * i + 2) * half, segment.at, 1, 1);
    axis.knots.push_back(low + 2 * i * half);
    axis.multiplicities.push_back(i ? 2 : 3);
  }
  axis.knots.push_back(high);
  axis.multiplicities.push_back(3);
  out.circle = CircleGeometry{
      {o.x + segment.at * n.x, o.y + segment.at * n.y, o.z + segment.at * n.z},
      n,
      x,
      cylinder.radius};
  return out;
}

// The curve of a fin in space as cubic pieces through its points, with its
// tangents. The distance is only sampled between the points; the checks of the
// faces must prove that the edge stays on their surfaces.
Result<std::optional<NurbsCurveGeometry>>
Trace(const Model &model, const BoundFinGeometry &fin,
      const NurbsCurveGeometry &source, double allowance, uint64_t &checks) {
  using Return = Result<std::optional<NurbsCurveGeometry>>;
  constexpr unsigned kMaxDepth = 16;
  constexpr uint64_t kCost = 128;
  const double low = std::min(fin.start, fin.end),
               high = std::max(fin.start, fin.end);
  const auto evaluate = [&](double t) -> Result<CurveEvaluation> {
    if (checks < kCost)
      return Result<CurveEvaluation>::Err(
          {ErrorCode::kResourceLimit, 0,
           "Tolerant edge work budget exhausted"});
    checks -= kCost;
    return EvaluateCurve(model, fin.curve, t);
  };
  const auto along = [](const CurveEvaluation &at, double h) {
    const auto &p = at.position, &d = at.first_derivative;
    return Vector3{p.x + h * d.x, p.y + h * d.y, p.z + h * d.z};
  };
  std::vector<double> knots{low};
  for (const double knot : source.axis.knots)
    if (knot > low && knot < high)
      knots.push_back(knot);
  knots.push_back(high);
  NurbsCurveGeometry out;
  out.axis.degree = 3;
  out.axis.knots = {low};
  out.axis.multiplicities = {4};
  out.controls.dimension = 3;
  auto &values = out.controls.values;
  const auto append = [&](Vector3 p) {
    values.insert(values.end(), {p.x, p.y, p.z});
  };
  auto left = evaluate(low);
  if (!left.ok())
    return Return::Err(left.error());
  append(left.value().position);
  struct Piece {
    double low, high;
    CurveEvaluation left, right;
    unsigned depth;
  };
  for (std::size_t i = 1; i < knots.size(); ++i) {
    const auto right = evaluate(knots[i]);
    if (!right.ok())
      return Return::Err(right.error());
    std::vector<Piece> pending{
        {knots[i - 1], knots[i], left.value(), right.value(), 0}};
    left = right;
    while (!pending.empty()) {
      const auto part = pending.back();
      pending.pop_back();
      const double width = part.high - part.low,
                   middle = std::midpoint(part.low, part.high);
      const auto &a = part.left.position, &d = part.right.position;
      const auto b = along(part.left, width / 3),
                 c = along(part.right, -width / 3);
      const auto center = evaluate(middle);
      if (!center.ok())
        return Return::Err(center.error());
      bool close = true;
      for (const double s : {.25, .5, .75}) {
        const auto at = s == .5 ? center : evaluate(part.low + s * width);
        if (!at.ok())
          return Return::Err(at.error());
        const double r = 1 - s, x = r * r * r, y = 3 * r * r * s,
                     z = 3 * r * s * s, w = s * s * s;
        close = close && Length({x * a.x + y * b.x + z * c.x + w * d.x,
                                 x * a.y + y * b.y + z * c.y + w * d.y,
                                 x * a.z + y * b.z + z * c.z + w * d.z},
                                at.value().position) <= allowance;
      }
      if (close) {
        append(b);
        append(c);
        append(d);
        out.axis.knots.push_back(part.high);
        out.axis.multiplicities.push_back(3);
        continue;
      }
      if (part.depth >= kMaxDepth || middle == part.low || middle == part.high)
        return Return::Ok(std::nullopt);
      pending.push_back(
          {middle, part.high, center.value(), part.right, part.depth + 1});
      pending.push_back(
          {part.low, middle, part.left, center.value(), part.depth + 1});
    }
  }
  out.axis.multiplicities.back() = 4;
  out.axis.control_count = static_cast<uint32_t>(values.size() / 3);
  return Return::Ok(std::move(out));
}

struct Use {
  const BoundFinGeometry* fin;
  NurbsCurveGeometry curve;              // in space
  std::optional<CircleGeometry> circle;  // the same curve, by angles
  bool on_spline;                        // on a B-surface
  bool approximate;                      // `curve` is not exact
  double first, last;                    // in the direction of the fin
};
Result<std::optional<Use>> Lift(const Model& model, const BoundFinGeometry& fin,
                                double allowance, uint64_t& checks) {
  using Return = Result<std::optional<Use>>;
  const auto* curve = ParameterCurve(model, fin);
  const auto* surface = Object(model, fin.surface);
  if (!curve || !surface) return Return::Ok(std::nullopt);
  auto segment = Segment(*curve, fin.start, fin.end);
  if (const auto *spline = std::get_if<NurbsSurfaceGeometry>(&surface->payload);
      spline && segment)
    segment = Inside(*spline, *segment);
  Use use{&fin, {}, std::nullopt, false, false, fin.start, fin.end};
  auto lifted = Lifted::Ok(std::nullopt);
  if (const auto* plane = std::get_if<PlaneGeometry>(&surface->payload)) {
    lifted = OnPlane(*plane, *curve);
  } else if (!segment) {
    const auto* cylinder = std::get_if<CylinderGeometry>(&surface->payload);
    if (!cylinder) return Return::Ok(std::nullopt);
    use.approximate = true;
    if (curve->axis.degree == 1) {
      lifted = Lifted::Ok(Helix(*cylinder, *curve, allowance));
    } else {
      lifted = CurveOnCylinder(*cylinder, *curve, allowance, checks);
    }
  } else {
    // The own parameter of a parameter line is used from here.
    if (const auto* spline =
            std::get_if<NurbsSurfaceGeometry>(&surface->payload)) {
      auto line = ParameterLine(*spline, segment->along_u, segment->at, checks);
      if (!line.ok()) return Return::Err(line.error());
      lifted = Lifted::Ok(std::move(line).value());
    } else if (const auto* cylinder =
                   std::get_if<CylinderGeometry>(&surface->payload)) {
      auto line = OnCylinder(*cylinder, *segment);
      if (!line) return Return::Ok(std::nullopt);
      use.circle = line->circle;
      lifted = Lifted::Ok(std::move(line->curve));
    }
    use.first = segment->first;
    use.last = segment->last;
  }
  if (!lifted.ok()) return Return::Err(lifted.error());
  if (!lifted.value()) return Return::Ok(std::nullopt);
  auto part = RestrictNurbsWire(*lifted.value(), use.first, use.last, checks);
  if (!part.ok()) return Return::Err(part.error());
  use.curve = WithoutStops(std::move(part).value(), allowance);
  use.on_spline =
      std::holds_alternative<NurbsSurfaceGeometry>(surface->payload);
  return Return::Ok(std::move(use));
}
struct Master {
  GeometryPayload geometry;
  double first, last;
  bool forward;  // sense of the fin that `first` and `last` belong to
};
Result<std::optional<Master>> AsMaster(const Use& use) {
  using Return = Result<std::optional<Master>>;
  const bool forward = use.fin->use.sense == TopologySense::kForward;
  if (use.circle)
    return Return::Ok(Master{*use.circle, use.first, use.last, forward});
  if (use.curve.axis.control_count != 2 || use.curve.controls.rational)
    return Return::Ok(Master{use.curve, use.first, use.last, forward});
  const auto a = EvaluateCurve(GeometryPayload{use.curve}, use.first),
             b = EvaluateCurve(GeometryPayload{use.curve}, use.last);
  if (!a.ok()) return Return::Err(a.error());
  if (!b.ok()) return Return::Err(b.error());
  const auto p = a.value().position, q = b.value().position;
  const double length = Length(p, q);
  if (!(length > 0) || !std::isfinite(length)) return Return::Ok(std::nullopt);
  return Return::Ok(Master{
      LineGeometry{
          p,
          {(q.x - p.x) / length, (q.y - p.y) / length, (q.z - p.z) / length}},
      0, length, forward});
}
Result<std::optional<IntersectionCurveRecovery>>
Recover(const Model &model, NodeId edge,
        const std::vector<const BoundFinGeometry *> &fins,
        const std::map<uint32_t, Vector3> &vertices, double tolerance,
        bool trace, uint64_t &checks) {
  using Return = Result<std::optional<IntersectionCurveRecovery>>;
  // Part of the tolerance for curves that are not exact.
  const double allowance = tolerance / (trace ? 64 : 1024);
  std::vector<Use> uses;
  for (const auto* fin : fins) {
    auto use = Lift(model, *fin, allowance, checks);
    if (!use.ok()) return Return::Err(use.error());
    if (!use.value() && trace) {
      const auto *source = ParameterCurve(model, *fin);
      if (!source)
        return Return::Ok(std::nullopt);
      auto traced = Trace(model, *fin, *source, allowance, checks);
      if (!traced.ok())
        return Return::Err(traced.error());
      if (traced.value())
        use = Result<std::optional<Use>>::Ok(
            Use{fin, std::move(*traced.value()), std::nullopt, false, true,
                fin->start, fin->end});
    }
    if (!use.value()) return Return::Ok(std::nullopt);
    uses.push_back(std::move(*use.value()));
  }
  // Lines first, then circles and the parameter lines of the B-surfaces.
  std::stable_sort(uses.begin(), uses.end(), [](const Use &a, const Use &b) {
    const auto rank = [](const Use &use) {
      return use.curve.axis.control_count == 2   ? 0
             : use.circle                        ? 1
             : use.on_spline && !use.approximate ? 2
                                                 : 3;
    };
    return rank(a) < rank(b);
  });
  std::optional<ParseError> first_error;
  for (const auto& candidate : uses) {
    if (candidate.approximate && !trace)
      continue;
    const auto master = AsMaster(candidate);
    if (!master.ok()) return Return::Err(master.error());
    if (!master.value()) continue;
    const auto& m = *master.value();
    IntersectionCurveRecovery out{edge, m.geometry, {}};
    std::optional<ParseError> error;
    for (const auto& use : uses) {
      const bool same =
          (use.fin->use.sense == TopologySense::kForward) == m.forward;
      const double first = same ? m.first : m.last,
                   last = same ? m.last : m.first;
      const auto follows =
          FollowsCurve({&m.geometry, first, last}, use.curve,
                       use.first > use.last, tolerance - allowance, checks);
      if (!follows.ok()) {
        error = follows.error();
        break;
      }
      for (const auto& [vertex, parameter] :
           {std::pair{use.fin->use.start_vertex, first},
            std::pair{use.fin->use.end_vertex, last}}) {
        const auto found = vertices.find(vertex.value);
        const auto point = EvaluateCurve(m.geometry, parameter);
        if (!point.ok()) return Return::Err(point.error());
        if (found == vertices.end() ||
            Length(point.value().position, found->second) > tolerance)
          error = {ErrorCode::kUnsupportedFormat, 0,
                   "Tolerant spline edge misses its vertices"};
      }
      out.uses.push_back({use.fin->use.fin, first, last});
    }
    if (!error) return Return::Ok(std::move(out));
    if (error->code == ErrorCode::kResourceLimit) return Return::Err(*error);
    if (!first_error) first_error = error;
  }
  // Edges on cylinders have a second procedure with an existing curve.
  if (!trace && std::any_of(fins.begin(), fins.end(), [&](const auto* fin) {
        const auto* surface = Object(model, fin->surface);
        return surface &&
               std::holds_alternative<CylinderGeometry>(surface->payload);
      }))
    return Return::Ok(std::nullopt);
  return Return::Err(first_error
                         ? *first_error
                         : ParseError{ErrorCode::kUnsupportedFormat, 0,
                                      "Tolerant spline edge is degenerate"});
}
}  // namespace
Result<std::optional<LiftedCurve>> LiftParameterCurve(
    const Model& model, const BoundFinGeometry& fin, double allowance,
    uint64_t& checks) {
  using Return = Result<std::optional<LiftedCurve>>;
  auto use = Lift(model, fin, allowance, checks);
  if (!use.ok()) return Return::Err(use.error());
  if (!use.value()) return Return::Ok(std::nullopt);
  return Return::Ok(LiftedCurve{std::move(use.value()->curve),
                                use.value()->first > use.value()->last});
}
Result<std::vector<IntersectionCurveRecovery>>
RecoverTolerantSplines(const Model &model, const BodyGeometryBinding &body,
                       double tolerance, uint64_t &remaining_checks,
                       const std::set<uint32_t> *traced_edges) {
  using Return = Result<std::vector<IntersectionCurveRecovery>>;
  std::map<uint32_t, std::vector<const BoundFinGeometry*>> edges;
  for (const auto& face : body.faces)
    for (const auto& loop : face.loops)
      for (const auto& fin : loop.fins)
        edges[fin.use.edge.value].push_back(&fin);
  std::map<uint32_t, Vector3> vertices;
  for (const auto& vertex : body.vertices)
    vertices.emplace(vertex.vertex.value, vertex.position);
  std::vector<IntersectionCurveRecovery> out;
  for (const auto& [id, fins] : edges) {
    if (traced_edges && !traced_edges->contains(id))
      continue;
    if (!std::all_of(fins.begin(), fins.end(), [](const auto* fin) {
          return fin->use.fin_curve.value != 0 &&
                 fin->use.start_vertex != fin->use.end_vertex;
        }))
      continue;
    auto recovered = Recover(model, NodeId{id}, fins, vertices, tolerance,
                             traced_edges != nullptr, remaining_checks);
    if (!recovered.ok())
      return Return::Err({recovered.error().code, recovered.error().offset,
                          "STEP tolerant edge " + std::to_string(id) + ": " +
                              recovered.error().message});
    if (recovered.value()) {
      out.push_back(std::move(*recovered.value()));
    } else if (traced_edges) {
      // The body needs all of them, so that the others are of no use.
      return Return::Err({ErrorCode::kUnsupportedFormat, 0,
                          "STEP tolerant edge " + std::to_string(id) +
                              ": Tolerant edge cannot be traced"});
    }
  }
  return Return::Ok(std::move(out));
}
}  // namespace openswstep::internal
