// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "openswstep/export.h"

#include <algorithm>
#include <cmath>

#include "step_writer.h"
#include "tolerant_circle.h"

namespace openswstep {
namespace internal {
Result<bool> ValidateOptions(const ExportOptions& options) {
  if ((options.length_unit != LengthUnit::kMetre &&
       options.length_unit != LengthUnit::kMillimetre) ||
      !std::isfinite(options.tolerance) || options.tolerance <= 0 ||
      options.max_entities == 0 || options.max_output_bytes == 0 ||
      options.max_polygon_checks == 0 || options.product_name.size() > 1024 ||
      !std::all_of(options.product_name.begin(), options.product_name.end(),
                   [](unsigned char ch) { return ch >= 32 && ch <= 126; }))
    return Result<bool>::Err({ErrorCode::kInvalidOptions, 0,
                              "STEP export requires explicit length units, "
                              "positive finite tolerance and budgets, and an "
                              "ASCII product name (maximum 1024 bytes)"});
  return Result<bool>::Ok(true);
}
Result<BodyShape> ExportShape(const openparasolid::Model& model,
                              openparasolid::NodeId body,
                              const ExportOptions& options) {
  const auto build = [&](const openparasolid::BodyGeometryBinding& bound_body,
                         const ExportOptions& writer_options) {
    auto shape = BuildBody(model, bound_body, writer_options);
    if (!shape.ok()) return shape;
    auto value = std::move(shape).value();
    if (const auto* node = model.FindNode(body)) value.colour = node->colour;
    for (const auto& vertex : bound_body.vertices)
      value.vertices.push_back(vertex.position);
    return Result<BodyShape>::Ok(std::move(value));
  };
  auto binding_options = options.binding;
  binding_options.face.use_source_edge_tolerances =
      options.use_source_edge_tolerances;
  auto bound = openparasolid::BindBodyGeometryWithOverrides(
      model, body, options.fin_intervals, options.wire_intervals,
      options.tolerance, binding_options);
  if (!bound.ok() &&
      bound.error().code == openparasolid::ErrorCode::kUnsupportedFormat) {
    uint64_t remaining = options.max_polygon_checks;
    const auto recovered = ResolveClosedTolerantRingIntervals(
        model, body, options.fin_intervals, options.tolerance,
        options.use_source_edge_tolerances, binding_options, remaining);
    if (!recovered.ok()) return Result<BodyShape>::Err(recovered.error());
    if (!recovered.value().empty()) {
      auto intervals = options.fin_intervals;
      intervals.insert(intervals.end(), recovered.value().begin(),
                       recovered.value().end());
      bound = openparasolid::BindBodyGeometryWithOverrides(
          model, body, intervals, options.wire_intervals, options.tolerance,
          binding_options);
      if (!bound.ok()) return Result<BodyShape>::Err(bound.error());
      auto writer_options = options;
      writer_options.max_polygon_checks = remaining;
      return build(bound.value(), writer_options);
    }
  }
  if (!bound.ok()) return Result<BodyShape>::Err(bound.error());
  return build(bound.value(), options);
}
}  // namespace internal
openparasolid::Result<StepDocument> ExportBody(
    const openparasolid::Model& model, openparasolid::NodeId body,
    const ExportOptions& options) {
  using openparasolid::Result;
  const auto valid = internal::ValidateOptions(options);
  if (!valid.ok()) return Result<StepDocument>::Err(valid.error());
  const auto shape = internal::ExportShape(model, body, options);
  if (!shape.ok()) return Result<StepDocument>::Err(shape.error());
  internal::StepWriter writer(options);
  const auto items = writer.Append(shape.value());
  return writer.Finish(shape.value().representation, items,
                       shape.value().statistics);
}
openparasolid::Result<StepDocument> ExportParasolid(
    std::span<const uint8_t> data, openparasolid::NodeId body,
    const ExportOptions& options, const openparasolid::SchemaCatalog* catalog) {
  using namespace openparasolid;
  const auto valid = internal::ValidateOptions(options);
  if (!valid.ok()) return Result<StepDocument>::Err(valid.error());
  const auto decoded = SchemaParser::Parse(data, catalog, options.parsing);
  if (!decoded.ok()) return Result<StepDocument>::Err(decoded.error());
  if (decoded.value().header.kind != StreamKind::kTransmit &&
      decoded.value().header.kind != StreamKind::kPartition)
    return Result<StepDocument>::Err(
        {ErrorCode::kUnsupportedFormat, 0,
         "STEP export requires an ordinary transmit/partition, without "
         "unapplied history"});
  if (!decoded.value().complete) {
    if (!decoded.value().diagnostics.empty())
      return Result<StepDocument>::Err(
          decoded.value().diagnostics.front().error);
    return Result<StepDocument>::Err({ErrorCode::kInvalidRecord,
                                      decoded.value().decoded_end,
                                      "Incomplete Parasolid stream"});
  }
  auto model = ModelBuilder::Build(decoded.value(), options.model);
  if (!model.ok()) return Result<StepDocument>::Err(model.error());
  return ExportBody(model.value(), body, options);
}
}  // namespace openswstep
