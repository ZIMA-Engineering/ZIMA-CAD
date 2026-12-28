// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_SRC_STEP_WRITER_H_
#define OPENSWSTEP_SRC_STEP_WRITER_H_
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "openswstep/export.h"

namespace openswstep::internal {
using Id = uint64_t;
using openparasolid::Colour;
using openparasolid::ErrorCode;
using openparasolid::ParseError;
using openparasolid::Result;
using openparasolid::Vector3;

// The entities of one body, numbered from one, without units and product data.
struct BodyShape {
  std::string entities;
  uint64_t count = 0;
  double uncertainty = 0;
  std::string representation;  // entity name of the shape representation
  std::vector<Id> items;
  ExportStatistics statistics;
  std::vector<Vector3> vertices;  // in the units of the model
  std::optional<Colour> colour;   // of the body itself
  // All faces with their own colours, if they have any.
  std::vector<std::pair<Id, std::optional<Colour>>> faces;
};
[[nodiscard]] Result<bool> ValidateOptions(const ExportOptions& options);
// Binds and converts one body of the model.
[[nodiscard]] Result<BodyShape> ExportShape(const openparasolid::Model& model,
                                            openparasolid::NodeId body,
                                            const ExportOptions& options);
// Writes a file, see WriteStepFile().
[[nodiscard]] Result<uint64_t> WriteText(const std::string& text,
                                         const std::filesystem::path& output);
[[nodiscard]] Result<BodyShape> BuildBody(
    const openparasolid::Model& model,
    const openparasolid::BodyGeometryBinding& body,
    const ExportOptions& options);
std::string Reference(Id id);
std::string References(std::span<const Id> ids);
std::string Logical(bool value);
std::string Quote(std::string_view text);
// Like Quote, for UTF-8 text with any characters (ISO 10303-21, 6.4.3).
std::string QuoteUtf8(std::string_view text);

// Retains the first serialization failure. Add returns zero after failure;
// Finish always propagates it and never publishes a partial document.
class StepWriter {
 public:
  explicit StepWriter(const ExportOptions& options)
      : options_(options), uncertainty_(options.tolerance) {}
  void IncludeSourceTolerance(double tolerance);
  Id Add(std::string entity);
  std::string Number(double value);
  Id Point(Vector3 value);
  Id Direction(Vector3 value);
  Id Placement(Vector3 origin, Vector3 normal, Vector3 x_axis);
  // Returns the entities of a complete body.
  [[nodiscard]] Result<BodyShape> Shape(std::string_view representation,
                                        std::span<const Id> items,
                                        ExportStatistics statistics);
  // Adds the entities of a body with new numbers and returns its items. Faces
  // without a colour get that of the body, otherwise the given one, if any.
  std::vector<Id> Append(const BodyShape& shape,
                         std::optional<Colour> colour = std::nullopt);
  // Adds the length, angle and tolerance context of representations.
  Id Context();
  // Adds the colours of all bodies appended so far.
  void Styles(Id context);
  // Adds product data for one body and returns the complete document.
  [[nodiscard]] Result<StepDocument> Finish(std::string_view representation,
                                            std::span<const Id> items,
                                            ExportStatistics statistics);
  // Returns the complete document with the entities added so far.
  [[nodiscard]] Result<StepDocument> Document(std::string_view description,
                                              ExportStatistics statistics);

 private:
  const ExportOptions& options_;
  std::string entities_;
  uint64_t count_ = 0;
  double uncertainty_;
  std::vector<std::pair<Id, Colour>> colours_;  // solids, surfaces and faces
  std::optional<ParseError> error_;
};
}  // namespace openswstep::internal
#endif  // OPENSWSTEP_SRC_STEP_WRITER_H_
