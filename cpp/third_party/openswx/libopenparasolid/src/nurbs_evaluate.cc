// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "evaluate_internal.h"

namespace openparasolid::internal {
namespace {
constexpr uint32_t kMaxDegree = 64;
constexpr std::size_t kMaxValues = 1000000;

ParseError Invalid(const char* message) {
  return {ErrorCode::kInvalidRecord, 0, message};
}

std::optional<ParseError> ValidateAxis(const SplineAxis& axis) {
  if (axis.degree > kMaxDegree || axis.knots.size() > kMaxValues ||
      axis.multiplicities.size() > kMaxValues ||
      uint64_t{axis.control_count} + axis.degree + 1 > kMaxValues) {
    return ParseError{ErrorCode::kResourceLimit, 0,
                      "NURBS evaluation exceeds degree or knot limits"};
  }
  if (axis.degree == 0 || axis.degree >= axis.control_count ||
      axis.knots.size() < 2 ||
      axis.knots.size() != axis.multiplicities.size() ||
      (axis.periodic && !axis.closed)) {
    return Invalid("Invalid NURBS degree, knot arrays or closure flags");
  }
  uint64_t expanded = 0;
  for (std::size_t i = 0; i < axis.knots.size(); ++i) {
    const auto count = axis.multiplicities[i];
    if (!std::isfinite(axis.knots[i]) ||
        (i > 0 && axis.knots[i] <= axis.knots[i - 1]) || count == 0 ||
        count > axis.degree + 1 ||
        (i > 0 && i + 1 < axis.knots.size() && count > axis.degree)) {
      return Invalid("Invalid NURBS distinct knots or multiplicities");
    }
    expanded += count;
  }
  if (expanded != uint64_t{axis.control_count} + axis.degree + 1) {
    return Invalid(
        "NURBS expanded knot count does not match controls and degree");
  }
  return std::nullopt;
}

std::optional<ParseError> ValidateControls(const SplineControlNet& controls,
                                           uint64_t count, bool surface) {
  const uint16_t dimension = controls.dimension;
  if ((surface && dimension != (controls.rational ? 4 : 3)) ||
      (!surface && controls.rational && dimension != 3 && dimension != 4) ||
      (!surface && !controls.rational && dimension != 2 && dimension != 3)) {
    return Invalid("Invalid NURBS control dimension");
  }
  // Check the product bound before multiplication or allocating any scratch
  // storage. A surface has u_count*v_count controls, not u_count+v_count.
  if (controls.values.size() > kMaxValues || count > kMaxValues / dimension) {
    return ParseError{ErrorCode::kResourceLimit, 0,
                      "NURBS evaluation exceeds control value limit"};
  }
  if (controls.values.size() != count * dimension) {
    return Invalid("Invalid NURBS control array size");
  }
  for (std::size_t i = 0; i < controls.values.size(); ++i) {
    if (!std::isfinite(controls.values[i]) ||
        (controls.rational && i % dimension + 1 == dimension &&
         controls.values[i] <= 0)) {
      return Invalid(
          "NURBS controls must be finite with positive rational weights");
    }
  }
  return std::nullopt;
}

struct AxisEvaluation {
  std::vector<double> knots;
  std::size_t degree;
  std::size_t span;
  double parameter;
};

// Call only after axis and control data have passed all size/shape checks.
Result<AxisEvaluation> PrepareAxis(const SplineAxis& axis, double parameter) {
  std::vector<double> knots;
  knots.reserve(std::size_t{axis.control_count} + axis.degree + 1);
  for (std::size_t i = 0; i < axis.knots.size(); ++i) {
    knots.insert(knots.end(), axis.multiplicities[i], axis.knots[i]);
  }
  const double start = knots[axis.degree];
  const double end = knots[axis.control_count];
  if (!(start < end)) {
    return Result<AxisEvaluation>::Err(
        Invalid("NURBS parameter domain is empty"));
  }
  if (parameter < start || parameter > end) {
    return Result<AxisEvaluation>::Err(
        {ErrorCode::kInvalidOptions, 0,
         "NURBS parameter is outside its knot domain"});
  }
  // Right-hand polynomial at interior knots, left-hand polynomial at the end.
  const auto boundary =
      parameter >= end
          ? std::lower_bound(knots.begin(), knots.end(), end)
          : std::upper_bound(knots.begin(), knots.end(), parameter);
  const auto span = static_cast<std::size_t>(boundary - knots.begin() - 1);
  return Result<AxisEvaluation>::Ok(
      {std::move(knots), axis.degree, span, parameter});
}

// Homogeneous value and natural partials. Extended precision reduces
// intermediate overflow; projected output must still fit in double.
struct Jet {
  std::array<long double, 4> value{};
  std::array<long double, 4> du{};
  std::array<long double, 4> dv{};
};
struct SecondJet : Jet {
  std::array<long double, 4> duu{};
  std::array<long double, 4> duv{};
  std::array<long double, 4> dvv{};
};
struct MixedJet : SecondJet {
  std::array<long double, 4> duuv{};
  std::array<long double, 4> duvv{};
};
enum class ParameterAxis { kU, kV };

template <typename J>
J Control(const SplineControlNet& controls, std::size_t index) {
  J result;
  const std::size_t dimension = controls.dimension;
  const std::size_t spatial = dimension - (controls.rational ? 1u : 0u);
  for (std::size_t i = 0; i < spatial; ++i) {
    result.value[i] = controls.values[index * dimension + i];
  }
  result.value[3] =
      controls.rational ? controls.values[index * dimension + spatial] : 1;
  return result;
}

template <typename J>
Result<J> Interpolate(const AxisEvaluation& axis, std::span<J> work,
                      ParameterAxis direction) {
  // Descending updates preserve the previous de Boor recursion level.
  for (std::size_t level = 1; level <= axis.degree; ++level) {
    for (std::size_t j = axis.degree; j >= level; --j) {
      const std::size_t i = axis.span - axis.degree + j;
      const long double low = axis.knots[i];
      const long double width =
          static_cast<long double>(axis.knots[i + axis.degree + 1 - level]) -
          low;
      if (!std::isfinite(width) || width <= 0) {
        return Result<J>::Err(
            Invalid("NURBS knot interval is degenerate or not representable"));
      }
      const long double alpha =
          (static_cast<long double>(axis.parameter) - low) / width;
      const J left = work[j - 1];
      const J right = work[j];
      for (std::size_t c = 0; c < 4; ++c) {
        work[j].value[c] = std::lerp(left.value[c], right.value[c], alpha);
        work[j].du[c] = std::lerp(left.du[c], right.du[c], alpha);
        work[j].dv[c] = std::lerp(left.dv[c], right.dv[c], alpha);
        auto& derivative =
            direction == ParameterAxis::kU ? work[j].du : work[j].dv;
        derivative[c] += (right.value[c] - left.value[c]) / width;
        if constexpr (std::is_same_v<J, MixedJet>) {
          work[j].duuv[c] = std::lerp(left.duuv[c], right.duuv[c], alpha);
          work[j].duvv[c] = std::lerp(left.duvv[c], right.duvv[c], alpha);
          const long double duv = (right.duv[c] - left.duv[c]) / width;
          if (direction == ParameterAxis::kU) {
            work[j].duuv[c] += 2 * duv;
            work[j].duvv[c] += (right.dvv[c] - left.dvv[c]) / width;
          } else {
            work[j].duvv[c] += 2 * duv;
            work[j].duuv[c] += (right.duu[c] - left.duu[c]) / width;
          }
        }
        if constexpr (std::is_base_of_v<SecondJet, J>) {
          work[j].duu[c] = std::lerp(left.duu[c], right.duu[c], alpha);
          work[j].duv[c] = std::lerp(left.duv[c], right.duv[c], alpha);
          work[j].dvv[c] = std::lerp(left.dvv[c], right.dvv[c], alpha);
          const long double du = (right.du[c] - left.du[c]) / width,
                            dv = (right.dv[c] - left.dv[c]) / width;
          if (direction == ParameterAxis::kU) {
            work[j].duu[c] += 2 * du;
            work[j].duv[c] += dv;
          } else {
            work[j].dvv[c] += 2 * dv;
            work[j].duv[c] += du;
          }
        }
      }
    }
  }
  return Result<J>::Ok(work[axis.degree]);
}

Result<SurfaceEvaluation> Project(const Jet& jet) {
  const long double weight = jet.value[3];
  if (!std::isfinite(weight) || weight <= 0) {
    return Result<SurfaceEvaluation>::Err(
        Invalid("NURBS evaluation produced an invalid homogeneous weight"));
  }
  std::array<double, 3> position{}, du{}, dv{};
  for (std::size_t i = 0; i < position.size(); ++i) {
    const long double point = jet.value[i] / weight;
    const long double u_tangent = (jet.du[i] - point * jet.du[3]) / weight;
    const long double v_tangent = (jet.dv[i] - point * jet.dv[3]) / weight;
    constexpr long double limit = std::numeric_limits<double>::max();
    if (!std::isfinite(point) || !std::isfinite(u_tangent) ||
        !std::isfinite(v_tangent) || std::abs(point) > limit ||
        std::abs(u_tangent) > limit || std::abs(v_tangent) > limit) {
      return Result<SurfaceEvaluation>::Err(Invalid(
          "NURBS evaluation produced a nonfinite or out-of-range result"));
    }
    position[i] = static_cast<double>(point);
    du[i] = static_cast<double>(u_tangent);
    dv[i] = static_cast<double>(v_tangent);
  }
  return Result<SurfaceEvaluation>::Ok({{position[0], position[1], position[2]},
                                        {du[0], du[1], du[2]},
                                        {dv[0], dv[1], dv[2]}});
}
}  // namespace

Result<CurveEvaluation> EvaluateNurbsCurve(const NurbsCurveGeometry& curve,
                                           double parameter) {
  if (auto error = ValidateAxis(curve.axis)) {
    return Result<CurveEvaluation>::Err(std::move(*error));
  }
  if (auto error =
          ValidateControls(curve.controls, curve.axis.control_count, false)) {
    return Result<CurveEvaluation>::Err(std::move(*error));
  }
  const auto axis = PrepareAxis(curve.axis, parameter);
  if (!axis.ok()) return Result<CurveEvaluation>::Err(axis.error());
  std::vector<Jet> work;
  work.reserve(axis.value().degree + 1);
  for (std::size_t j = 0; j <= axis.value().degree; ++j) {
    work.push_back(
        Control<Jet>(curve.controls, axis.value().span - axis.value().degree + j));
  }
  auto jet =
      Interpolate<Jet>(axis.value(), work, ParameterAxis::kU);
  if (!jet.ok()) return Result<CurveEvaluation>::Err(jet.error());
  auto projected = Project(jet.value());
  if (!projected.ok()) return Result<CurveEvaluation>::Err(projected.error());
  return Result<CurveEvaluation>::Ok(
      {projected.value().position, projected.value().u_derivative});
}

Result<std::array<double, 2>> NurbsCurveDomain(
    const NurbsCurveGeometry& curve) {
  if (auto error = ValidateAxis(curve.axis))
    return Result<std::array<double, 2>>::Err(std::move(*error));
  if (auto error =
          ValidateControls(curve.controls, curve.axis.control_count, false))
    return Result<std::array<double, 2>>::Err(std::move(*error));
  std::array<double, 2> result{};
  std::size_t slot = 0;
  for (uint32_t index : {curve.axis.degree, curve.axis.control_count}) {
    uint64_t end = 0;
    for (std::size_t i = 0; i < curve.axis.knots.size(); ++i) {
      end += curve.axis.multiplicities[i];
      if (index < end) {
        result[slot++] = curve.axis.knots[i];
        break;
      }
    }
  }
  if (slot != result.size() || result[0] >= result[1])
    return Result<std::array<double, 2>>::Err(
        Invalid("Empty NURBS curve domain"));
  return Result<std::array<double, 2>>::Ok(result);
}

Result<std::array<double, 4>> NurbsSurfaceDomain(
    const NurbsSurfaceGeometry& surface) {
  for (const auto* axis : {&surface.u, &surface.v})
    if (auto error = ValidateAxis(*axis))
      return Result<std::array<double, 4>>::Err(std::move(*error));
  if (auto error = ValidateControls(
          surface.controls,
          uint64_t{surface.u.control_count} * surface.v.control_count, true))
    return Result<std::array<double, 4>>::Err(std::move(*error));
  std::array<double, 4> result{};
  std::size_t slot = 0;
  for (const auto* axis : {&surface.u, &surface.v}) {
    for (uint32_t index : {axis->degree, axis->control_count}) {
      uint64_t end = 0;
      for (std::size_t i = 0; i < axis->knots.size(); ++i) {
        end += axis->multiplicities[i];
        if (index < end) {
          result[slot++] = axis->knots[i];
          break;
        }
      }
    }
  }
  if (slot != result.size() || result[0] >= result[1] || result[2] >= result[3])
    return Result<std::array<double, 4>>::Err(
        Invalid("Empty NURBS surface domain"));
  return Result<std::array<double, 4>>::Ok(result);
}

namespace {
template <typename J>
Result<J> SurfaceJet(const NurbsSurfaceGeometry& surface, double u, double v) {
  for (const auto* axis : {&surface.u, &surface.v}) {
    if (auto error = ValidateAxis(*axis)) {
      return Result<J>::Err(std::move(*error));
    }
  }
  const uint64_t count =
      uint64_t{surface.u.control_count} * surface.v.control_count;
  if (auto error = ValidateControls(surface.controls, count, true)) {
    return Result<J>::Err(std::move(*error));
  }
  const auto u_axis = PrepareAxis(surface.u, u);
  if (!u_axis.ok()) return Result<J>::Err(u_axis.error());
  const auto v_axis = PrepareAxis(surface.v, v);
  if (!v_axis.ok()) return Result<J>::Err(v_axis.error());
  std::vector<J> u_work, v_work;
  u_work.reserve(u_axis.value().degree + 1);
  v_work.reserve(v_axis.value().degree + 1);
  for (std::size_t i = 0; i <= u_axis.value().degree; ++i) {
    const std::size_t u_index = u_axis.value().span - u_axis.value().degree + i;
    v_work.clear();
    for (std::size_t j = 0; j <= v_axis.value().degree; ++j) {
      const std::size_t v_index =
          v_axis.value().span - v_axis.value().degree + j;
      // XT stores contiguous v rows: control(u,v) is at u*n_v + v.
      v_work.push_back(Control<J>(surface.controls,
                               u_index * surface.v.control_count + v_index));
    }
    auto row = Interpolate<J>(v_axis.value(), v_work, ParameterAxis::kV);
    if (!row.ok()) return Result<J>::Err(row.error());
    u_work.push_back(std::move(row).value());
  }
  return Interpolate<J>(u_axis.value(), u_work, ParameterAxis::kU);
}
}  // namespace

Result<SurfaceEvaluation> EvaluateNurbsSurface(
    const NurbsSurfaceGeometry& surface, double u, double v) {
  const auto jet = SurfaceJet<Jet>(surface, u, v);
  if (!jet.ok()) return Result<SurfaceEvaluation>::Err(jet.error());
  return Project(jet.value());
}

namespace {
Result<SurfaceCurvature> Curvature(const SecondJet& jet) {
  const auto projected = Project(jet);
  if (!projected.ok()) return Result<SurfaceCurvature>::Err(projected.error());
  const long double w = jet.value[3];
  std::array<std::array<double, 3>, 3> second{};
  for (std::size_t i = 0; i < 3; ++i) {
    const long double p = jet.value[i] / w, du = (jet.du[i] - p * jet.du[3]) / w,
                      dv = (jet.dv[i] - p * jet.dv[3]) / w;
    const std::array<long double, 3> value{
        (jet.duu[i] - 2 * jet.du[3] * du - jet.duu[3] * p) / w,
        (jet.duv[i] - jet.du[3] * dv - jet.dv[3] * du - jet.duv[3] * p) / w,
        (jet.dvv[i] - 2 * jet.dv[3] * dv - jet.dvv[3] * p) / w};
    for (std::size_t k = 0; k < 3; ++k) {
      if (!std::isfinite(value[k]) ||
          std::abs(value[k]) > std::numeric_limits<double>::max())
        return Result<SurfaceCurvature>::Err(
            Invalid("NURBS second derivative is not representable"));
      second[k][i] = static_cast<double>(value[k]);
    }
  }
  const auto vector = [](const std::array<double, 3>& a) {
    return Vector3{a[0], a[1], a[2]};
  };
  return Result<SurfaceCurvature>::Ok({projected.value(), vector(second[0]),
                                       vector(second[1]), vector(second[2])});
}
}  // namespace

Result<SurfaceCurvature> EvaluateNurbsCurvature(
    const NurbsSurfaceGeometry& surface, double u, double v) {
  using Return = Result<SurfaceCurvature>;
  const auto domain = NurbsSurfaceDomain(surface);
  if (!domain.ok()) return Return::Err(domain.error());
  const auto& r = domain.value();
  const double u_end = std::clamp(u, r[0], r[1]),
               v_end = std::clamp(v, r[2], r[3]);
  if (u == u_end && v == v_end) {
    const auto jet = SurfaceJet<SecondJet>(surface, u, v);
    if (!jet.ok()) return Return::Err(jet.error());
    return Curvature(jet.value());
  }
  // Beyond an end the surface is ruled along the derivative at that end.
  const auto evaluated = SurfaceJet<MixedJet>(surface, u_end, v_end);
  if (!evaluated.ok()) return Return::Err(evaluated.error());
  const auto& jet = evaluated.value();
  const auto edge = Curvature(jet);
  if (!edge.ok()) return edge;
  const auto read = [](Vector3 a) {
    return std::array<long double, 3>{a.x, a.y, a.z};
  };
  const auto& e = edge.value();
  const auto p = read(e.first.position), pu = read(e.first.u_derivative),
             pv = read(e.first.v_derivative), puu = read(e.uu),
             puv = read(e.uv), pvv = read(e.vv);
  const long double s = static_cast<long double>(u) - u_end,
                    t = static_cast<long double>(v) - v_end, w = jet.value[3];
  std::array<std::array<double, 3>, 6> out{};
  for (std::size_t i = 0; i < 3; ++i) {
    const long double puuv =
        (jet.duuv[i] - puu[i] * jet.dv[3] - 2 * puv[i] * jet.du[3] -
         2 * pu[i] * jet.duv[3] - pv[i] * jet.duu[3] - p[i] * jet.duuv[3]) /
        w;
    const long double puvv =
        (jet.duvv[i] - pvv[i] * jet.du[3] - 2 * puv[i] * jet.dv[3] -
         2 * pv[i] * jet.duv[3] - pu[i] * jet.dvv[3] - p[i] * jet.duvv[3]) /
        w;
    const std::array<long double, 6> value{
        p[i] + s * pu[i] + t * pv[i] + s * t * puv[i],
        pu[i] + t * puv[i],
        pv[i] + s * puv[i],
        s == 0 ? puu[i] + t * puuv : 0,
        puv[i],
        t == 0 ? pvv[i] + s * puvv : 0};
    for (std::size_t k = 0; k < value.size(); ++k) {
      if (!std::isfinite(value[k]) ||
          std::abs(value[k]) > std::numeric_limits<double>::max())
        return Return::Err(
            Invalid("Continued NURBS surface is not representable"));
      out[k][i] = static_cast<double>(value[k]);
    }
  }
  const auto vector = [](const std::array<double, 3>& a) {
    return Vector3{a[0], a[1], a[2]};
  };
  return Return::Ok({{vector(out[0]), vector(out[1]), vector(out[2])},
                     vector(out[3]),
                     vector(out[4]),
                     vector(out[5])});
}
Result<SurfaceEvaluation> EvaluateSurfaceBeyond(const Model& model,
                                                NodeId surface, double u,
                                                double v) {
  using Return = Result<SurfaceEvaluation>;
  const auto* node = model.FindNode(surface);
  const auto* nurbs = node && node->geometry
                          ? std::get_if<NurbsSurfaceGeometry>(
                                &model.geometry()[*node->geometry].payload)
                          : nullptr;
  if (!nurbs || !std::isfinite(u) || !std::isfinite(v))
    return EvaluateSurface(model, surface, u, v);
  const auto domain = NurbsSurfaceDomain(*nurbs);
  if (!domain.ok()) return Return::Err(domain.error());
  const auto& r = domain.value();
  if (u >= r[0] && u <= r[1] && v >= r[2] && v <= r[3])
    return EvaluateSurface(model, surface, u, v);
  const auto beyond = EvaluateNurbsCurvature(*nurbs, u, v);
  if (!beyond.ok()) return Return::Err(beyond.error());
  return Return::Ok(beyond.value().first);
}
}  // namespace openparasolid::internal
