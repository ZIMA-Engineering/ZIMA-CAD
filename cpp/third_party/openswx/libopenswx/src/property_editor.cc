// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#include "openswx/property_editor.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <functional>
#include <span>
#include <type_traits>
#include <utility>

#include <pugixml.hpp>

#include "internal/typed_property.h"
#include "internal/xml_readers.h"
#include "internal/xml_text.h"

namespace openswx {

// SolidWorks stores the properties of the file and of each configuration in one
// XML stream each:
//
//   <propertySection name="UserDefinedProperties">
//     <property name="Mass" pid="4"><vt:lpstr>0.10</vt:lpstr>
//       <FPVals>..</FPVals></property>
//     <property name="" pid="16777220"><vt:lpstr>formula</vt:lpstr></property>
//     <propertyNameDictionaryElement name="Mass" pid="4">
//       </propertyNameDictionaryElement>
//
// <FPVals> repeats the value for display. Document Manager ignores properties
// without a dictionary element. Edits replace, insert or remove whole elements
// in the text, so that everything else keeps its exact form.

namespace {

constexpr std::string_view kProperty = "property";
constexpr std::string_view kDictionary = "propertyNameDictionaryElement";
constexpr uint32_t kFirstId = 3;  // as assigned by SolidWorks

struct Element {
  std::size_t begin{};
  std::size_t end{};
  bool dictionary{};
  std::string name;
  uint32_t id{};
};

// Returns the elements of the user-defined section, or std::nullopt if the
// stream is not structured as expected.
std::optional<std::vector<Element>> FindElements(std::string_view xml) {
  // Without comments and CDATA, an end tag in the text is always a real one.
  if (xml.find("<!") != std::string_view::npos) return std::nullopt;
  pugi::xml_document document;
  if (!document.load_buffer(xml.data(), xml.size(), pugi::parse_default,
                            pugi::encoding_utf8))
    return std::nullopt;

  pugi::xml_node section;
  for (const pugi::xml_node node :
       document.document_element().children("propertySection")) {
    if (std::string_view(node.attribute("name").as_string()) !=
        "UserDefinedProperties")
      continue;
    if (section) return std::nullopt;
    section = node;
  }
  std::vector<Element> elements;
  for (const pugi::xml_node node : section.children()) {
    const std::string_view tag = node.name();
    const auto offset = node.offset_debug();  // of the tag name
    if ((tag != kProperty && tag != kDictionary) || offset < 1)
      return std::nullopt;
    Element element;
    element.begin = static_cast<std::size_t>(offset) - 1;
    if (!elements.empty() && element.begin < elements.back().end)
      return std::nullopt;
    const std::string end_tag = "</" + std::string(tag) + ">";
    element.end = xml.find(end_tag, element.begin);
    if (element.end == std::string_view::npos) return std::nullopt;
    element.end += end_tag.size();
    element.dictionary = tag == kDictionary;
    element.name = node.attribute("name").as_string();
    element.id = node.attribute("pid").as_uint();
    if (!element.name.empty() &&
        (element.id == 0 || element.id >= internal::kExpressionIdOffset))
      return std::nullopt;
    elements.push_back(std::move(element));
  }
  if (elements.empty()) return std::nullopt;
  return elements;
}

// Returns the property with this name, preferring the exact spelling.
const Element* FindProperty(const std::vector<Element>& elements,
                            std::string_view name) {
  if (name.empty()) return nullptr;
  const Element* match = nullptr;
  const std::string folded = internal::FoldCase(name);
  for (const Element& element : elements) {
    if (element.dictionary) continue;
    if (element.name == name) return &element;
    if (!match && internal::FoldCase(element.name) == folded) match = &element;
  }
  return match;
}

bool IsPropertyName(std::string_view name) {
  return !name.empty() && internal::IsXmlText(name) &&
         name.find_first_of("\t\r\n") == std::string_view::npos;
}

struct Encoded {
  std::string_view type;  // variant type without the "vt:" prefix
  int type_id{};          // swCustomInfoType_e, as SolidWorks 2025 writes it
  std::string text;
};

// Returns std::nullopt if the value cannot be stored.
std::optional<Encoded> Encode(const NewPropertyValue& value) {
  return std::visit(
      [](const auto& v) -> std::optional<Encoded> {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::string>) {
          if (!internal::IsXmlText(v)) return std::nullopt;
          return Encoded{"lpstr", 30, v};
        } else if constexpr (std::is_same_v<T, bool>) {
          return Encoded{"bool", 11, v ? "Yes" : "No"};
        } else if constexpr (std::is_same_v<T, int32_t>) {
          return Encoded{"i4", 3, std::to_string(v)};
        } else if constexpr (std::is_same_v<T, double>) {
          if (!std::isfinite(v)) return std::nullopt;
          std::array<char, 32> buffer{};
          const auto result =
              std::to_chars(buffer.data(), buffer.data() + buffer.size(), v);
          return Encoded{"r8", 3, std::string(buffer.data(), result.ptr)};
        } else {
          const int year = static_cast<int>(v.year());
          if (!v.ok() || year < 1601 || year > 9999) return std::nullopt;
          // Around noon, so that the day is the same in nearly all time zones.
          std::array<char, 32> buffer{};
          std::snprintf(buffer.data(), buffer.size(),
                        "%04d-%02u-%02uT11:00:00Z", year,
                        static_cast<unsigned>(v.month()),
                        static_cast<unsigned>(v.day()));
          return Encoded{"filetime", 64, buffer.data()};
        }
      },
      value);
}

// Newer SolidWorks versions write more attributes and <FPVals>. New elements
// follow the other elements in the stream.
std::string FormatProperty(std::string_view xml,
                           const std::vector<Element>& elements,
                           std::string_view name, uint32_t id,
                           const Encoded& value) {
  const auto contains = [&](std::string_view text) {
    return xml.find(text) != std::string_view::npos;
  };
  const bool is_text = value.type == "lpstr";
  std::string out = "<property name=\"" + internal::EscapeXmlAttribute(name) +
                    "\" pid=\"" +
                    std::to_string(id) + "\"";
  if (is_text && contains(" IsEquation=\"")) out += " IsEquation=\"False\"";
  if (contains(" TypeID=\""))
    out += " TypeID=\"" + std::to_string(value.type_id) + "\"";
  out += ">";

  const std::string tag = "vt:" + std::string(value.type);
  std::string element = "<" + tag;
  if (is_text && !value.text.empty() && internal::Trim(value.text).empty())
    element += " xml:space=\"preserve\"";
  element += ">" + internal::EscapeXmlText(value.text) + "</" + tag + ">";
  out += element;

  // Dates have a different, language-dependent format there.
  const bool has_properties =
      std::any_of(elements.begin(), elements.end(),
                  [](const Element& e) { return !e.name.empty(); });
  if (!value.text.empty() && value.type != "filetime" &&
      (contains("<FPVals>") || contains(" TypeID=\"") || !has_properties))
    out += "<FPVals>" + element + "</FPVals>";
  return out + "</property>";
}

struct Edit {
  std::size_t begin{};
  std::size_t end{};
  std::string text;
};

// Applies edits that are sorted by position and do not overlap.
std::string Apply(std::string_view xml, const std::vector<Edit>& edits) {
  std::string out;
  std::size_t position = 0;
  for (const Edit& edit : edits) {
    out += xml.substr(position, edit.begin - position);
    out += edit.text;
    position = edit.end;
  }
  out += xml.substr(position);
  return out;
}

std::string StreamName(std::optional<int> configuration) {
  return configuration ? "docProps/Config-" + std::to_string(*configuration) +
                             "-Properties.xml"
                       : "docProps/custom.xml";
}

struct Stream {
  std::string xml;
  std::vector<Element> elements;
};

Result<Stream> Load(const ContainerEditor& editor,
                    std::optional<int> configuration) {
  const std::string name = StreamName(configuration);
  if (!editor.Contains(name))
    return Result<Stream>::Err(
        configuration ? "No properties stored for configuration index " +
                            std::to_string(*configuration)
                      : "File has no custom properties");
  const auto bytes = editor.ReadStream(name);
  if (!bytes.ok()) return Result<Stream>::Err(bytes.error());
  Stream stream;
  stream.xml.assign(bytes.value().begin(), bytes.value().end());
  auto elements = FindElements(stream.xml);
  if (!elements)
    return Result<Stream>::Err("Unexpected structure in stream: " + name);
  stream.elements = std::move(*elements);
  return Result<Stream>::Ok(std::move(stream));
}

std::span<const uint8_t> AsBytes(std::string_view text) {
  return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

// Stores the edited stream. In a damaged stream, an edit may change how other
// parts are read, so the property has to be found again with the given text, or
// not at all if it was removed.
std::optional<std::string> Store(ContainerEditor& editor,
                                 std::optional<int> configuration,
                                 std::string_view name, std::string_view xml,
                                 std::string_view expected) {
  const std::string stream = StreamName(configuration);
  const auto elements = FindElements(xml);
  const Element* found = elements ? FindProperty(*elements, name) : nullptr;
  const std::string_view text =
      found ? xml.substr(found->begin, found->end - found->begin)
            : std::string_view();
  if (!elements || text != expected)
    return "Unexpected structure in stream: " + stream;
  const auto stored = editor.SetStream(stream, AsBytes(xml));
  if (!stored.ok()) return stored.error();
  return std::nullopt;
}

// Returns true if the element belongs to the property with this identifier.
bool BelongsTo(const Element& element, uint32_t id) {
  return element.id == id ||
         (!element.dictionary && element.name.empty() &&
          element.id == id + internal::kExpressionIdOffset);
}

// ── Cut lists ────────────────────────────────────────────────────────────────
//
//   <Configuration id="0" Name="Default">
//     <Feature Name="Tube&lt;1&gt;" ..>
//       <CustomProperty Name="PartNo" Description="7" PropertyEditable="TRUE"
//         Type="Text">7</CustomProperty>
//       <Quantity id="">1</Quantity> ..
//
// Description holds the text as entered, the content its evaluated value. The
// stream is a copy of data in the model. SolidWorks only applies edits that are
// marked: AddedByAPI, ModifiedByAPI or, with the element still present, Deleted.

constexpr std::string_view kCutListEndTag = "</CustomProperty>";

struct CutListProperty {
  std::size_t begin{};
  std::size_t end{};
  std::string name;
  bool editable{};
  bool added{};
  bool deleted{};
};

struct CutListFeature {
  std::vector<CutListProperty> properties;
  std::size_t end{};  // position of the end tag
};

struct CutListStream {
  std::string name;
  std::string xml;
};

Result<CutListStream> LoadCutList(const ContainerEditor& editor,
                                  std::string name) {
  CutListStream stream{std::move(name), {}};
  const auto bytes = editor.ReadStream(stream.name);
  if (!bytes.ok()) return Result<CutListStream>::Err(bytes.error());
  stream.xml.assign(bytes.value().begin(), bytes.value().end());
  return Result<CutListStream>::Ok(std::move(stream));
}

// Returns the first item with this name, or std::nullopt if there is none.
Result<std::optional<CutListFeature>> FindFeature(const CutListStream& stream,
                                                  std::string_view item) {
  using Found = Result<std::optional<CutListFeature>>;
  const auto unexpected = [&] {
    return Found::Err("Unexpected structure in stream: " + stream.name);
  };
  const std::string_view xml = stream.xml;
  pugi::xml_document document;
  if (xml.find("<!") != std::string_view::npos ||
      !document.load_buffer(xml.data(), xml.size(), pugi::parse_default,
                            pugi::encoding_utf8))
    return unexpected();
  for (const pugi::xml_node node :
       document.document_element().children("Feature")) {
    if (node.attribute("Name").as_string() != item) continue;
    CutListFeature feature;
    std::size_t position = static_cast<std::size_t>(node.offset_debug());
    for (const pugi::xml_node child : node.children()) {
      const auto offset = child.offset_debug();
      if (offset < 1 || static_cast<std::size_t>(offset) <= position)
        return unexpected();
      position = static_cast<std::size_t>(offset) - 1;
      if (std::string_view(child.name()) != "CustomProperty") continue;
      CutListProperty property;
      property.begin = position;
      property.end = xml.find(kCutListEndTag, position);
      if (property.end == std::string_view::npos) return unexpected();
      property.end += kCutListEndTag.size();
      position = property.end;
      property.name = child.attribute("Name").as_string();
      property.editable = child.attribute("PropertyEditable").as_bool(true);
      property.added = child.attribute("AddedByAPI").as_bool();
      property.deleted = child.attribute("Deleted").as_bool();
      feature.properties.push_back(std::move(property));
    }
    feature.end = xml.find("</Feature>", position);
    if (feature.end == std::string_view::npos) return unexpected();
    return Found::Ok(std::move(feature));
  }
  return Found::Ok(std::nullopt);
}

const CutListProperty* FindProperty(const CutListFeature& feature,
                                    std::string_view name, bool deleted) {
  if (name.empty()) return nullptr;
  const CutListProperty* match = nullptr;
  const std::string folded = internal::FoldCase(name);
  for (const CutListProperty& property : feature.properties) {
    if (property.deleted != deleted) continue;
    if (property.name == name) return &property;
    if (!match && internal::FoldCase(property.name) == folded) match = &property;
  }
  return match;
}

// Returns the element with the marks that Document Manager sets on removal.
std::string MarkDeleted(std::string_view element) {
  std::size_t tag_end = 0;  // quoted values may contain '>'
  for (char quote = 0; tag_end < element.size(); ++tag_end) {
    const char c = element[tag_end];
    if (!quote && c == '>') break;
    if (quote ? c == quote : c == '"' || c == '\'') quote = quote ? 0 : c;
  }
  std::string tag(element.substr(0, tag_end));
  for (const std::string key : {" ModifiedByAPI=\"", " AddedByAPI=\""}) {
    const std::size_t begin = tag.find(key);
    if (begin == std::string::npos) continue;
    const std::size_t end = tag.find('"', begin + key.size());
    if (end != std::string::npos) tag.erase(begin, end + 1 - begin);
  }
  return tag + " Deleted=\"1\" ModifiedByAPI=\"FALSE\" AddedByAPI=\"FALSE\"" +
         std::string(element.substr(tag_end));
}

// Applies an edit to the stream, checked like in Store().
std::optional<std::string> ApplyChecked(CutListStream& stream,
                                        std::string_view item,
                                        std::string_view name,
                                        const Edit& edit,
                                        std::string_view expected) {
  stream.xml = Apply(stream.xml, {edit});
  const auto feature = FindFeature(stream, item);
  if (!feature.ok()) return feature.error();
  const CutListProperty* found =
      feature.value() ? FindProperty(*feature.value(), name, false) : nullptr;
  const std::string_view text =
      found ? std::string_view(stream.xml)
                  .substr(found->begin, found->end - found->begin)
            : std::string_view();
  if (text != expected) return "Unexpected structure in stream: " + stream.name;
  return std::nullopt;
}

// Returns an error, or true if the property existed.
using CutListEdit =
    std::function<Result<bool>(CutListStream&, const CutListFeature&)>;

// Applies an edit to the item in the cut lists of all configurations. SolidWorks
// only reads that of the active configuration, but uses it for all of them.
// The editor stays unchanged if one of them fails.
Result<bool> EditCutLists(ContainerEditor& editor, std::string_view item,
                          const CutListEdit& edit) {
  std::vector<CutListStream> edited;
  bool existed = false;
  for (const std::string& name : editor.stream_names()) {
    if (!name.starts_with("docProps/Config-") ||
        !name.ends_with("-Cutlist-Properties.xml"))
      continue;
    auto loaded = LoadCutList(editor, name);
    if (!loaded.ok()) return Result<bool>::Err(loaded.error());
    CutListStream stream = std::move(loaded).value();
    const auto feature = FindFeature(stream, item);
    if (!feature.ok()) return Result<bool>::Err(feature.error());
    if (!feature.value()) continue;
    const auto result = edit(stream, *feature.value());
    if (!result.ok()) return result;
    existed = existed || result.value();
    edited.push_back(std::move(stream));
  }
  if (edited.empty())
    return Result<bool>::Err("No such cut-list item: " + std::string(item));
  for (const CutListStream& stream : edited) {
    const auto stored = editor.SetStream(stream.name, AsBytes(stream.xml));
    if (!stored.ok()) return stored;
  }
  return Result<bool>::Ok(existed);
}

}  // namespace

Result<std::vector<TypedProperty>> ReadProperties(
    const ContainerEditor& editor, std::optional<int> configuration) {
  using Properties = Result<std::vector<TypedProperty>>;
  const auto stream = Load(editor, configuration);
  if (!stream.ok()) return Properties::Err(stream.error());
  return Properties::Ok(
      internal::ParseTypedPropertyXml(AsBytes(stream.value().xml)));
}

Result<bool> SetProperty(ContainerEditor& editor,
                         std::optional<int> configuration,
                         std::string_view name, const NewPropertyValue& value) {
  if (!IsPropertyName(name)) return Result<bool>::Err("Invalid property name");
  const auto encoded = Encode(value);
  if (!encoded)
    return Result<bool>::Err("Value cannot be stored for property: " +
                             std::string(name));
  auto loaded = Load(editor, configuration);
  if (!loaded.ok()) return Result<bool>::Err(loaded.error());
  const auto& [xml, elements] = loaded.value();

  std::vector<Edit> edits;
  std::string property;
  const Element* existing = FindProperty(elements, name);
  if (existing) {
    property =
        FormatProperty(xml, elements, existing->name, existing->id, *encoded);
    for (const Element& element : elements) {
      if (&element == existing)
        edits.push_back({element.begin, element.end, property});
      else if (!element.dictionary && BelongsTo(element, existing->id))
        edits.push_back({element.begin, element.end, {}});
    }
  } else {
    uint32_t id = kFirstId;
    std::size_t property_end = elements.front().begin;
    for (const Element& element : elements) {
      if (!element.dictionary) property_end = element.end;
      if (element.id < internal::kExpressionIdOffset)
        id = std::max(id, element.id + 1);
    }
    if (id >= internal::kExpressionIdOffset)
      return Result<bool>::Err("No free property identifier");
    property = FormatProperty(xml, elements, name, id, *encoded);
    std::string dictionary = "<" + std::string(kDictionary) + " name=\"" +
                             internal::EscapeXmlAttribute(name) + "\" pid=\"" +
                             std::to_string(id) + "\"></" +
                             std::string(kDictionary) + ">";
    // Dictionary elements may precede the last properties.
    const std::size_t end = elements.back().end;
    if (end == property_end) {
      edits.push_back({end, end, property + dictionary});
    } else {
      edits.push_back({property_end, property_end, property});
      edits.push_back({end, end, std::move(dictionary)});
    }
  }
  if (const auto error = Store(editor, configuration, name,
                               Apply(xml, edits), property))
    return Result<bool>::Err(*error);
  return Result<bool>::Ok(existing != nullptr);
}

Result<bool> RemoveProperty(ContainerEditor& editor,
                            std::optional<int> configuration,
                            std::string_view name) {
  auto loaded = Load(editor, configuration);
  if (!loaded.ok()) return Result<bool>::Err(loaded.error());
  const auto& [xml, elements] = loaded.value();
  const Element* existing = FindProperty(elements, name);
  if (!existing) return Result<bool>::Ok(false);

  std::vector<Edit> edits;
  for (const Element& element : elements)
    if (BelongsTo(element, existing->id))
      edits.push_back({element.begin, element.end, {}});
  if (const auto error = Store(editor, configuration, name,
                               Apply(xml, edits), {}))
    return Result<bool>::Err(*error);
  return Result<bool>::Ok(true);
}

Result<std::vector<CutListItem>> ReadCutList(const ContainerEditor& editor,
                                             int configuration) {
  using Items = Result<std::vector<CutListItem>>;
  const std::string name = "docProps/Config-" + std::to_string(configuration) +
                           "-Cutlist-Properties.xml";
  if (!editor.Contains(name))
    return Items::Err("No cut list stored for configuration index " +
                      std::to_string(configuration));
  const auto stream = LoadCutList(editor, name);
  if (!stream.ok()) return Items::Err(stream.error());
  return Items::Ok(internal::ParseCutlistXml(AsBytes(stream.value().xml)));
}

Result<bool> SetCutListProperty(ContainerEditor& editor, std::string_view item,
                                std::string_view name,
                                const NewPropertyValue& value) {
  if (!IsPropertyName(name)) return Result<bool>::Err("Invalid property name");
  const auto encoded = Encode(value);
  if (!encoded)
    return Result<bool>::Err("Value cannot be stored for property: " +
                             std::string(name));
  // Type names as written by Document Manager.
  std::string_view type = "Text";
  if (encoded->type == "i4" || encoded->type == "r8") type = "number";
  if (encoded->type == "bool") type = "Yes or No";
  if (encoded->type == "filetime") type = "Date";
  // The date without time. SolidWorks stores line breaks as a line feed here.
  std::string text =
      type == "Date" ? encoded->text.substr(0, 10) : encoded->text;
  std::erase(text, '\r');

  return EditCutLists(
      editor, item,
      [&](CutListStream& stream, const CutListFeature& feature) {
        const CutListProperty* active = FindProperty(feature, name, false);
        const CutListProperty* existing =
            active ? active : FindProperty(feature, name, true);
        if (existing && !existing->editable)
          return Result<bool>::Err("Cut-list property is not editable: " +
                                   existing->name);
        std::string element = "<CustomProperty Name=\"" +
                              internal::EscapeXmlAttribute(existing ? existing->name : name) +
                              "\" Description=\"" + internal::EscapeXmlAttribute(text) +
                              "\" Type=\"" + std::string(type) + "\"";
        if (!existing || existing->added) element += " AddedByAPI=\"TRUE\"";
        element += " PropertyEditable=\"TRUE\"";
        if (existing) element += " ModifiedByAPI=\"TRUE\"";
        element += ">" + internal::EscapeXmlText(text) + std::string(kCutListEndTag);
        const Edit edit =
            existing ? Edit{existing->begin, existing->end, element}
                     : Edit{feature.end, feature.end, element};
        if (const auto error =
                ApplyChecked(stream, item, name, edit, element))
          return Result<bool>::Err(*error);
        return Result<bool>::Ok(active != nullptr);
      });
}

Result<bool> RemoveCutListProperty(ContainerEditor& editor,
                                   std::string_view item,
                                   std::string_view name) {
  return EditCutLists(
      editor, item,
      [&](CutListStream& stream, const CutListFeature& feature) {
        const CutListProperty* existing = FindProperty(feature, name, false);
        if (!existing) return Result<bool>::Ok(false);
        if (!existing->editable)
          return Result<bool>::Err("Cut-list property is not editable: " +
                                   existing->name);
        Edit edit{existing->begin, existing->end, {}};
        // A property that the model knows has to stay with a mark.
        if (!existing->added)
          edit.text = MarkDeleted(std::string_view(stream.xml).substr(
              existing->begin, existing->end - existing->begin));
        if (const auto error = ApplyChecked(stream, item, name, edit, {}))
          return Result<bool>::Err(*error);
        return Result<bool>::Ok(true);
      });
}

}  // namespace openswx
