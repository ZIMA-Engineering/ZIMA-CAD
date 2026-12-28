// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "step_writer.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

#include "openswstep/version.h"

namespace openswstep::internal {
void StepWriter::IncludeSourceTolerance(double tolerance) {
  uncertainty_ = std::max(uncertainty_, tolerance);
}
std::string Reference(Id id) { return "#" + std::to_string(id); }
std::string References(std::span<const Id> ids) {
  std::string text = "(";
  bool first = true;
  for (const auto id : ids) {
    if (!first) text += ',';
    first = false;
    text += Reference(id);
  }
  return text + ')';
}
std::string Logical(bool value) { return value ? ".T." : ".F."; }
std::string Quote(std::string_view text) {
  std::string result = "'";
  for (char ch : text) {
    result += ch;
    if (ch == '\'' || ch == '\\') result += ch;
  }
  return result + '\'';
}
std::string QuoteUtf8(std::string_view text) {
  constexpr char kHex[] = "0123456789ABCDEF";
  std::string result = "'";
  for (std::size_t i = 0; i < text.size();) {
    const auto lead = static_cast<unsigned char>(text[i]);
    if (lead >= 32 && lead <= 126) {
      result += text[i];
      if (lead == '\'' || lead == '\\') result += text[i];
      ++i;
      continue;
    }
    std::size_t length = lead < 0x80             ? 1
                         : (lead & 0xE0) == 0xC0 ? 2
                         : (lead & 0xF0) == 0xE0 ? 3
                         : (lead & 0xF8) == 0xF0 ? 4
                                                 : 0;
    uint32_t code = length < 2 ? lead : lead & (0xFFu >> (length + 1));
    bool valid = length >= 2 && length <= text.size() - i;
    for (std::size_t k = 1; valid && k < length; ++k) {
      const auto next = static_cast<unsigned char>(text[i + k]);
      valid = (next & 0xC0) == 0x80;
      code = code << 6 | (next & 0x3Fu);
    }
    if (!valid || code < 0x80 || code > 0x10FFFF ||
        (code >= 0xD800 && code < 0xE000)) {
      result += '_';  // control character or damaged text
      ++i;
      continue;
    }
    const unsigned digits = code > 0xFFFF ? 8 : 4;
    result += digits == 8 ? "\\X4\\" : "\\X2\\";
    for (unsigned k = digits; k-- > 0;) result += kHex[code >> (4 * k) & 15u];
    result += "\\X0\\";
    i += length;
  }
  return result + '\'';
}
Id StepWriter::Add(std::string entity) {
  if (error_) return 0;
  if (count_ >= options_.max_entities) {
    error_ =
        ParseError{ErrorCode::kResourceLimit, 0, "STEP entity limit exceeded"};
    return 0;
  }
  const auto record = Reference(count_ + 1) + "=" + entity + ";\n";
  if (record.size() > options_.max_output_bytes - entities_.size()) {
    error_ = ParseError{ErrorCode::kResourceLimit, 0,
                        "STEP output byte limit exceeded"};
    return 0;
  }
  entities_ += record;
  return ++count_;
}
std::string StepWriter::Number(double value) {
  if (!std::isfinite(value)) {
    if (!error_)
      error_ = ParseError{ErrorCode::kInvalidRecord, 0, "Nonfinite STEP real"};
    return "0.";
  }
  if (value == 0) value = 0;  // Canonicalize negative zero.
  std::array<char, 64> buffer{};
  const auto converted = std::to_chars(
      buffer.data(), buffer.data() + buffer.size(), value,
      std::chars_format::general, std::numeric_limits<double>::max_digits10);
  if (converted.ec != std::errc{}) {
    if (!error_)
      error_ =
          ParseError{ErrorCode::kInvalidRecord, 0, "Cannot format STEP real"};
    return "0.";
  }
  std::string result(buffer.data(), converted.ptr);
  std::replace(result.begin(), result.end(), 'e', 'E');
  if (result.find('.') == std::string::npos) {
    const auto exponent = result.find('E');
    result.insert(exponent == std::string::npos ? result.size() : exponent,
                  ".");
  }
  return result;
}
Id StepWriter::Point(Vector3 value) {
  return Add("CARTESIAN_POINT('',(" + Number(value.x) + ',' + Number(value.y) +
             ',' + Number(value.z) + "))");
}
Id StepWriter::Direction(Vector3 value) {
  return Add("DIRECTION('',(" + Number(value.x) + ',' + Number(value.y) + ',' +
             Number(value.z) + "))");
}
Id StepWriter::Placement(Vector3 origin, Vector3 normal, Vector3 x_axis) {
  const auto point = Point(origin);
  const auto axis = Direction(normal);
  const auto x = Direction(x_axis);
  return Add("AXIS2_PLACEMENT_3D(''," + Reference(point) + ',' +
             Reference(axis) + ',' + Reference(x) + ')');
}
Id StepWriter::Context() {
  const auto prefix =
      options_.length_unit == LengthUnit::kMillimetre ? ".MILLI." : "$";
  const auto length = Add(std::string("(LENGTH_UNIT() NAMED_UNIT(*) SI_UNIT(") +
                          prefix + ",.METRE.))");
  const auto angle =
      Add("(NAMED_UNIT(*) PLANE_ANGLE_UNIT() SI_UNIT($,.RADIAN.))");
  const auto solid_angle =
      Add("(NAMED_UNIT(*) SI_UNIT($,.STERADIAN.) SOLID_ANGLE_UNIT())");
  const auto uncertainty = Add("UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(" +
                               Number(uncertainty_) + ")," + Reference(length) +
                               ",'distance_accuracy_value','')");
  return Add("(GEOMETRIC_REPRESENTATION_CONTEXT(3) "
             "GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((" +
          Reference(uncertainty) + ")) GLOBAL_UNIT_ASSIGNED_CONTEXT((" +
          Reference(length) + ',' + Reference(angle) + ',' +
          Reference(solid_angle) + ")) REPRESENTATION_CONTEXT('','3D'))");
}
Result<BodyShape> StepWriter::Shape(std::string_view representation,
                                    std::span<const Id> items,
                                    ExportStatistics statistics) {
  if (error_) return Result<BodyShape>::Err(*error_);
  return Result<BodyShape>::Ok({std::move(entities_),
                                count_,
                                uncertainty_,
                                std::string(representation),
                                {items.begin(), items.end()},
                                statistics,
                                {},
                                {},
                                {}});
}
std::vector<Id> StepWriter::Append(const BodyShape& shape,
                                   std::optional<Colour> colour) {
  if (error_) return {};
  if (shape.count > options_.max_entities - count_) {
    error_ =
        ParseError{ErrorCode::kResourceLimit, 0, "STEP entity limit exceeded"};
    return {};
  }
  std::string text;
  if (count_ == 0) {
    text = shape.entities;
  } else {
    text.reserve(shape.entities.size() + shape.entities.size() / 8);
    bool quoted = false;
    for (std::size_t i = 0; i < shape.entities.size();) {
      const char ch = shape.entities[i++];
      text += ch;
      if (ch == '\'') quoted = !quoted;
      if (ch != '#' || quoted) continue;
      Id id = 0;
      while (i < shape.entities.size() && shape.entities[i] >= '0' &&
             shape.entities[i] <= '9')
        id = id * 10 + static_cast<Id>(shape.entities[i++] - '0');
      text += std::to_string(id + count_);
    }
  }
  if (text.size() > options_.max_output_bytes - entities_.size()) {
    error_ = ParseError{ErrorCode::kResourceLimit, 0,
                        "STEP output byte limit exceeded"};
    return {};
  }
  entities_ += text;
  std::vector<Id> items;
  for (const auto id : shape.items) items.push_back(id + count_);
  if (!shape.faces.empty()) {
    if (shape.colour) colour = shape.colour;
    const auto effective = [&](const auto& face) {
      return face.second ? face.second : colour;
    };
    const auto first = effective(shape.faces.front());
    if (std::all_of(
            shape.faces.begin(), shape.faces.end(),
            [&](const auto& face) { return effective(face) == first; })) {
      colour = first;
    } else {
      // Like SolidWorks: the body has its own colour, and faces override it.
      for (const auto& face : shape.faces)
        if (face.second && face.second != colour)
          colours_.emplace_back(face.first + count_, *face.second);
    }
    if (colour)
      for (const auto id : items) colours_.emplace_back(id, *colour);
  }
  count_ += shape.count;
  IncludeSourceTolerance(shape.uncertainty);
  return items;
}
void StepWriter::Styles(Id context) {
  if (colours_.empty()) return;
  std::map<Colour, Id> styles;
  std::vector<Id> items;
  for (const auto& [item, colour] : colours_) {
    auto& style = styles[colour];
    if (style == 0) {
      const auto rgb =
          Add("COLOUR_RGB(''," + Number(colour.red) + ',' +
              Number(colour.green) + ',' + Number(colour.blue) + ')');
      const auto fill =
          Add("FILL_AREA_STYLE_COLOUR(''," + Reference(rgb) + ')');
      const auto area = Add("FILL_AREA_STYLE('',(" + Reference(fill) + "))");
      const auto surface =
          Add("SURFACE_STYLE_FILL_AREA(" + Reference(area) + ')');
      const auto side =
          Add("SURFACE_SIDE_STYLE('',(" + Reference(surface) + "))");
      const auto usage =
          Add("SURFACE_STYLE_USAGE(.BOTH.," + Reference(side) + ')');
      style = Add("PRESENTATION_STYLE_ASSIGNMENT((" + Reference(usage) + "))");
    }
    items.push_back(Add("STYLED_ITEM('',(" + Reference(style) + ")," +
                        Reference(item) + ')'));
  }
  Add("MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION(''," +
      References(items) + ',' + Reference(context) + ')');
}
Result<StepDocument> StepWriter::Finish(std::string_view representation,
                                        std::span<const Id> items,
                                        ExportStatistics statistics) {
  const auto application = Add("APPLICATION_CONTEXT('automotive design')");
  Add("APPLICATION_PROTOCOL_DEFINITION('international "
      "standard','automotive_design',2000," +
      Reference(application) + ')');
  const auto product_context =
      Add("PRODUCT_CONTEXT(''," + Reference(application) + ",'mechanical')");
  const auto product = Add("PRODUCT('body'," + Quote(options_.product_name) +
                           ",'',(" + Reference(product_context) + "))");
  Add("PRODUCT_RELATED_PRODUCT_CATEGORY('part',$,(" + Reference(product) +
      "))");
  const auto formation =
      Add("PRODUCT_DEFINITION_FORMATION('',''," + Reference(product) + ')');
  const auto definition_context =
      Add("PRODUCT_DEFINITION_CONTEXT('part definition'," +
          Reference(application) + ",'design')");
  const auto definition =
      Add("PRODUCT_DEFINITION('design',''," + Reference(formation) + ',' +
          Reference(definition_context) + ')');
  const auto shape =
      Add("PRODUCT_DEFINITION_SHAPE('',''," + Reference(definition) + ')');
  const auto context = Context();
  const auto representation_id =
      Add(std::string(representation) + '(' + Quote(options_.product_name) +
          ',' + References(items) + ',' + Reference(context) + ')');
  Add("SHAPE_DEFINITION_REPRESENTATION(" + Reference(shape) + ',' +
      Reference(representation_id) + ')');
  Styles(context);
  return Document("Exact source B-rep", statistics);
}
Result<StepDocument> StepWriter::Document(std::string_view description,
                                          ExportStatistics statistics) {
  if (error_) return Result<StepDocument>::Err(*error_);
  const std::string header =
      "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION((" + Quote(description) +
      "),'2;1');\n"
      "FILE_NAME('model.step','1970-01-01T00:00:00',(''),(''),"
      "'libopenswstep " OPENSWSTEP_VERSION_STRING
      "','openswx','');\n"
      "FILE_SCHEMA(('AUTOMOTIVE_DESIGN'));\nENDSEC;\nDATA;\n";
  constexpr std::string_view footer = "ENDSEC;\nEND-ISO-10303-21;\n";
  const auto available = options_.max_output_bytes - entities_.size();
  if (header.size() > available || footer.size() > available - header.size())
    return Result<StepDocument>::Err(
        {ErrorCode::kResourceLimit, 0, "STEP output byte limit exceeded"});
  statistics.entities = count_;
  statistics.length_uncertainty = uncertainty_;
  return Result<StepDocument>::Ok(
      {header + entities_ + std::string(footer), statistics});
}
}  // namespace openswstep::internal
