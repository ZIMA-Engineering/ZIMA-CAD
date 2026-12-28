// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#include "openswstep/assembly.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <span>
#include <utility>

#include "assembly_bodies.h"
#include "hidden_bodies.h"
#include "openparasolid/model.h"
#include "openparasolid/schema.h"
#include "openswx/container.h"
#include "openswx/document.h"
#include "openswx/saved_geometry.h"
#include "part_colour.h"
#include "step_writer.h"

namespace openswstep {
namespace {
using internal::Id;
using internal::QuoteUtf8;
using internal::Reference;
using internal::References;
using internal::StepWriter;
using openparasolid::ErrorCode;
using openparasolid::Result;
using openparasolid::Vector3;
using Kind = ModelExportIssueKind;

std::string Utf8(const std::filesystem::path& path) {
  const auto text = path.u8string();
  return {text.begin(), text.end()};
}
std::filesystem::path FromUtf8(std::string_view text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
std::string Lower(std::string text) {
  for (char& ch : text)
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  return text;
}
// Splits a stored Windows path. A drive or server name is an ordinary part.
std::vector<std::string> Parts(std::string_view path) {
  std::vector<std::string> parts(1);
  for (const char ch : path) {
    if (ch == '\\' || ch == '/')
      parts.emplace_back();
    else
      parts.back() += ch;
  }
  std::erase(parts, "");
  return parts;
}
std::optional<std::filesystem::path> Find(std::filesystem::path folder,
                                          std::span<const std::string> parts) {
  std::error_code error;
  for (const auto& part : parts) {
    if (part == "." || part == "..") return std::nullopt;
    auto next = folder / FromUtf8(part);
    if (!std::filesystem::exists(next, error)) {
      bool found = false;
      const auto wanted = Lower(part);
      for (std::filesystem::directory_iterator it(folder, error), end;
           !error && it != end; it.increment(error))
        if (Lower(Utf8(it->path().filename())) == wanted) {
          next = it->path();
          found = true;
          break;
        }
      if (!found) return std::nullopt;
    }
    folder = std::move(next);
  }
  if (!std::filesystem::is_regular_file(folder, error)) return std::nullopt;
  return folder;
}
// A document on disk, or a virtual component inside another document.
struct Source {
  std::string key;
  std::string name;  // file name without the extension
  std::filesystem::path path;
  openswx::DocumentType type = openswx::DocumentType::kPart;
  std::optional<openswx::Document> document;
  std::optional<openswx::ContainerInspection> container;
  std::map<std::string, openparasolid::Colour> colours;  // by "Config-N"
  std::vector<uint32_t> displayed_faces;  // of the active configuration
  std::string error;
  bool is_virtual = false;
};
// The bodies that an assembly stores for a component it has changed.
struct Change {
  const Source* assembly;
  std::vector<std::string> component;  // names below the current document
  std::vector<std::string> streams;
};
using Changes = std::vector<Change>;  // changes of outer assemblies first
struct Occurrence {
  std::size_t product;
  std::string name;
  std::array<double, 16> transform;
};
// Bodies with the same STEP shape representation.
struct Shapes {
  std::string representation;
  std::vector<Id> items;
};
struct Product {
  std::string name, configuration;
  bool assembly = false;
  std::vector<Shapes> shapes;
  std::vector<Occurrence> occurrences;
};
bool IsRigid(const std::array<double, 16>& t) {
  for (const double value : t)
    if (!std::isfinite(value)) return false;
  if (t[3] != 0 || t[7] != 0 || t[11] != 0 || t[15] != 1) return false;
  for (unsigned i = 0; i < 3; ++i)
    for (unsigned j = i; j < 3; ++j) {
      double product = 0;
      for (unsigned k = 0; k < 3; ++k) product += t[4 * i + k] * t[4 * j + k];
      if (std::abs(product - (i == j ? 1 : 0)) > 1e-9) return false;
    }
  const double determinant = t[0] * (t[5] * t[10] - t[6] * t[9]) -
                             t[1] * (t[4] * t[10] - t[6] * t[8]) +
                             t[2] * (t[4] * t[9] - t[5] * t[8]);
  return determinant > 0;  // a mirrored placement has no STEP equivalent
}

class ModelExporter {
 public:
  explicit ModelExporter(const ModelExportOptions& options)
      : options_(options), output_(OutputOptions(options)), writer_(output_) {}

  Result<ModelDocument> Run(const std::filesystem::path& input) {
    using Return = Result<ModelDocument>;
    root_folder_ = input.parent_path();
    auto* source = Open(input);
    if (!source) return Return::Err(TooManyDocuments());
    if (!source->error.empty())
      return Return::Err({ErrorCode::kIo, 0, source->error});
    if (source->type == openswx::DocumentType::kDrawing)
      return Return::Err({ErrorCode::kUnsupportedFormat, 0,
                          "Drawings have no exportable bodies"});
    std::string configuration = options_.configuration;
    if (configuration.empty()) configuration = DefaultConfiguration(*source);
    const auto root = Export(*source, configuration, "", 0, {});
    for (std::size_t i = 0; i < result_.issues.size(); ++i)
      result_.issues[i].references = references_[issue_keys_[i]];
    if (!root) return Return::Ok(std::move(result_));
    return Write();
  }

 private:
  static ExportOptions OutputOptions(const ModelExportOptions& options) {
    auto output = options.body;
    output.max_entities = options.max_entities;
    output.max_output_bytes = options.max_output_bytes;
    return output;
  }
  static openparasolid::ParseError TooManyDocuments() {
    return {ErrorCode::kResourceLimit, 0, "Document limit exceeded"};
  }
  static std::string DefaultConfiguration(const Source& source) {
    const auto& document = *source.document;
    if (!document.active_configuration.empty())
      return document.active_configuration;
    return document.configurations.empty()
               ? std::string{}
               : document.configurations.front().name;
  }
  void Report(Kind kind, std::string component, std::string file,
              std::string configuration, std::string message,
              const std::string& key, bool omitted = true) {
    result_.issues.push_back({kind, std::move(component), std::move(file),
                              std::move(configuration), std::move(message), 0,
                              omitted});
    issue_keys_.push_back(key);
  }
  // Returns null if the document limit is reached.
  Source* Add(Source source) {
    if (sources_.size() >= options_.max_documents) return nullptr;
    return &sources_.emplace(source.key, std::move(source)).first->second;
  }
  Source* Open(const std::filesystem::path& path) {
    std::error_code error;
    auto canonical = std::filesystem::weakly_canonical(path, error);
    if (error) canonical = path;
    const auto key = Utf8(canonical);
    if (const auto found = sources_.find(key); found != sources_.end())
      return &found->second;
    Source source;
    source.key = key;
    source.path = path;
    source.name = Utf8(path.stem());
    auto document = openswx::SwxDocument::Open(path);
    auto container = document.ok()
                         ? openswx::InspectContainer(path)
                         : openswx::Result<openswx::ContainerInspection>::Err(
                               document.error());
    Fill(source, document, container);
    return Add(std::move(source));
  }
  static void Fill(Source& source,
                   openswx::Result<openswx::SwxDocument>& document,
                   openswx::Result<openswx::ContainerInspection>& container) {
    if (!document.ok() || !container.ok()) {
      source.error = document.ok() ? container.error() : document.error();
      return;
    }
    source.document = std::move(document).value().doc();
    source.type = source.document->type;
    source.document->preview_png = {};
    source.document->preview_bmp = {};
    for (auto& configuration : source.document->configurations) {
      configuration.preview_png = {};
      configuration.preview_bmp = {};
    }
    source.container = std::move(container).value();
    if (source.type == openswx::DocumentType::kPart) {
      ReadColours(source);
      ReadDisplay(source);
    }
    KeepNeededStreams(*source.container);
  }
  static void ReadColours(Source& source) {
    for (const auto& stream : source.container->streams) {
      std::string_view name = stream.name;
      if (name.starts_with("Contents/")) name.remove_prefix(9);
      if (!name.starts_with("Config-") || !stream.selected_as_primary ||
          name.find_first_not_of("0123456789", 7) != name.npos ||
          stream.status != openswx::StreamDecodeStatus::kDecoded)
        continue;
      if (const auto colour = internal::ReadPartColour(stream.decoded_data))
        source.colours.emplace(name, *colour);
    }
  }
  static void ReadDisplay(Source& source) {
    for (const auto& stream : source.container->streams)
      if (stream.name == "Contents/DisplayLists" &&
          stream.selected_as_primary &&
          stream.status == openswx::StreamDecodeStatus::kDecoded)
        source.displayed_faces =
            internal::ReadDisplayedFaces(stream.decoded_data);
  }
  // An assembly can have thousands of files. Keep only the bodies, the streams
  // that select them, and virtual components.
  static void KeepNeededStreams(openswx::ContainerInspection& container) {
    std::erase_if(container.streams, [](const openswx::StreamInfo& stream) {
      std::string_view name = stream.name;
      if (name.starts_with("VirtualComp/") ||
          name.starts_with("_MO_VERSION_") ||
          name.starts_with("swXmlContents/KeyWords") ||
          name.starts_with("swXmlContents/Keywords") ||
          name.starts_with("swXmlContents/Features"))
        return false;
      if (name.starts_with("Attachments/Config-")) return false;
      if (name.starts_with("Contents/")) name.remove_prefix(9);
      return !(name.starts_with("CMgrHdr") ||
               (name.starts_with("Config-") &&
                (name.ends_with("-Partition") || name.ends_with("-Body") ||
                 name.ends_with("-Attachment") ||
                 name.find("-FeatureBodies/") != name.npos)));
    });
  }
  // Opens the document that the parent stores for a virtual component. Returns
  // null if there is none.
  Source* OpenVirtual(const Source& parent,
                      const openswx::Component& component) {
    const auto parts = Parts(component.path);
    if (parts.empty()) return nullptr;
    const auto& file = parts.back();
    const auto name = file.substr(0, file.find('^'));
    const auto type = Lower(file).ends_with(".sldasm")
                          ? openswx::DocumentType::kAssembly
                          : openswx::DocumentType::kPart;
    const auto short_name = "VirtualComp/" + name;
    // Newer files add the document type.
    const auto long_name =
        short_name +
        (type == openswx::DocumentType::kAssembly ? "-sldasm" : "-sldprt");
    const auto key = parent.key + "\n" + long_name;
    if (const auto found = sources_.find(key); found != sources_.end())
      return &found->second;
    for (const auto& stream : parent.container->streams) {
      if ((stream.name != short_name && stream.name != long_name) ||
          !stream.selected_as_primary ||
          stream.status != openswx::StreamDecodeStatus::kDecoded)
        continue;
      Source source;
      source.key = key;
      source.path = parent.path;
      source.name = name;
      source.is_virtual = true;
      const std::span<const uint8_t> bytes(stream.decoded_data);
      auto document = openswx::SwxDocument::Parse(bytes, type);
      auto container = openswx::InspectContainer(bytes);
      Fill(source, document, container);
      return Add(std::move(source));
    }
    return nullptr;
  }
  std::optional<std::filesystem::path> Resolve(
      const openswx::Component& component, const Source& parent) const {
    if (options_.resolver) return options_.resolver(component, parent.path);
    const auto parts = Parts(component.path);
    if (parts.empty()) return std::nullopt;
    std::vector<std::filesystem::path> folders{parent.path.parent_path(),
                                               root_folder_};
    folders.insert(folders.end(), options_.search_directories.begin(),
                   options_.search_directories.end());
    for (const auto& folder : folders)
      for (std::size_t first = 0; first < parts.size(); ++first)
        if (auto found = Find(folder.empty() ? "." : folder,
                              std::span(parts).subspan(first)))
          return found;
    return std::nullopt;
  }

  // Returns the product of a document, or nothing if it is left out.
  std::optional<std::size_t> Export(Source& source,
                                    const std::string& configuration,
                                    const std::string& component,
                                    uint32_t depth, const Changes& changes) {
    const auto document_key = source.key + "\n\n" + configuration;
    // A changed component is a product of its own.
    const auto key =
        changes.empty() ? document_key : document_key + "\n" + component;
    ++references_[key];
    if (const auto found = products_by_key_.find(key);
        found != products_by_key_.end())
      return found->second;
    if (depth > options_.max_depth) {
      // Not remembered: the document can be allowed at another place.
      const auto limit_key = key + "\ndepth";
      if (references_[limit_key]++ == 0)
        Report(Kind::kLimitExceeded, component, Utf8(source.path),
               configuration, "Nesting limit exceeded", limit_key);
      return std::nullopt;
    }
    if (active_.contains(document_key)) {
      Report(Kind::kCyclicReference, component, Utf8(source.path),
             configuration, "The assembly contains itself", key);
      return std::nullopt;
    }
    std::optional<std::size_t> product;
    const auto& configurations = source.document->configurations;
    const auto found = std::find_if(
        configurations.begin(), configurations.end(),
        [&](const auto& value) { return value.name == configuration; });
    if (configuration.empty() || found == configurations.end()) {
      Report(Kind::kConfigurationNotFound, component, Utf8(source.path),
             configuration, "The document has no such configuration", key);
    } else if (source.type == openswx::DocumentType::kAssembly) {
      active_.insert(document_key);
      product = Assembly(source, *found, component, depth, changes);
      active_.erase(document_key);
    } else {
      product = Part(source, *found, component, key, changes);
    }
    products_by_key_.emplace(key, product);
    return product;
  }
  void ReportFeature(const Source& assembly, const std::string& configuration,
                     const std::string& component, std::string message) {
    const auto key = "\nfeature\n" + component;
    references_[key] = 1;
    Report(Kind::kUnsupportedAssemblyFeature, component, Utf8(assembly.path),
           configuration, std::move(message), key);
  }
  // Adds the changes that the features of this assembly make.
  void ReadChanges(const Source& source, const openswx::Configuration& stored,
                   const std::string& component, Changes& changes) {
    const auto config = "Config-" + std::to_string(stored.index);
    const openswx::StreamInfo* table = nullptr;
    bool has_bodies = false;
    for (const auto& stream : source.container->streams) {
      if (!stream.selected_as_primary) continue;
      if (stream.name == "Contents/" + config + "-Attachment" &&
          stream.status == openswx::StreamDecodeStatus::kDecoded)
        table = &stream;
      if (stream.name.starts_with("Attachments/" + config + "_caBody"))
        has_bodies = true;
    }
    if (!has_bodies) return;
    const auto bodies =
        table ? internal::ReadChangedBodies(table->decoded_data) : std::nullopt;
    if (!bodies) {
      ReportFeature(source, stored.name, component,
                    "Features of the assembly change parts, but the stored "
                    "assignment cannot be read; the parts are unchanged");
      return;
    }
    const auto first = static_cast<std::ptrdiff_t>(changes.size());
    for (const auto& body : *bodies) {
      auto found = std::find_if(
          changes.begin() + first, changes.end(),
          [&](const auto& value) { return value.component == body.component; });
      if (found == changes.end())
        found = changes.insert(found, {&source, body.component, {}});
      if (std::find(found->streams.begin(), found->streams.end(),
                    body.stream) == found->streams.end())
        found->streams.push_back(body.stream);
    }
  }
  std::optional<std::size_t> Assembly(const Source& source,
                                      const openswx::Configuration& stored,
                                      const std::string& component,
                                      uint32_t depth, Changes changes) {
    ReadChanges(source, stored, component, changes);
    for (const auto& change : changes)
      if (change.component.empty() ||
          std::none_of(stored.components.begin(), stored.components.end(),
                       [&](const auto& child) {
                         return child.name == change.component.front();
                       }))
        ReportFeature(*change.assembly, "", component,
                      "A feature of the assembly changes an unknown component");
    Product product;
    product.name = source.name;
    product.configuration = stored.name;
    product.assembly = true;
    for (const auto& child : stored.components) {
      if (child.is_suppressed || (child.is_hidden && !options_.include_hidden))
        continue;
      const auto path =
          component.empty() ? child.name : component + "/" + child.name;
      Changes below;
      for (const auto& change : changes)
        if (!change.component.empty() && change.component.front() == child.name)
          below.push_back(
              {change.assembly,
               {change.component.begin() + 1, change.component.end()},
               change.streams});
      const auto exported = Child(source, child, path, depth, below);
      if (exported)
        product.occurrences.push_back({*exported, child.name, child.transform});
    }
    if (product.occurrences.empty()) return std::nullopt;
    products_.push_back(std::move(product));
    return products_.size() - 1;
  }
  std::optional<std::size_t> Child(const Source& parent,
                                   const openswx::Component& child,
                                   const std::string& path, uint32_t depth,
                                   const Changes& changes) {
    const auto missing_key =
        "\n" + child.path + "\n" + child.configuration_name + "\n";
    const auto report = [&](Kind kind, const char* message) {
      const auto key =
          missing_key + (kind == Kind::kFileNotFound ? parent.key : path);
      if (references_[key]++ == 0)
        Report(kind, path, child.path, child.configuration_name, message, key);
      return std::nullopt;
    };
    if (++occurrences_ > options_.max_occurrences)
      return report(Kind::kLimitExceeded, "Component limit exceeded");
    if (!IsRigid(child.transform))
      return report(Kind::kUnsupportedPlacement,
                    "The placement is mirrored, scaled or damaged");
    Source* source = OpenVirtual(parent, child);
    if (!source) {
      if (child.is_virtual)
        return report(Kind::kFileNotFound,
                      "The assembly does not contain the virtual component");
      const auto file = Resolve(child, parent);
      if (!file) return report(Kind::kFileNotFound, "The file was not found");
      source = Open(*file);
    }
    if (!source) return report(Kind::kLimitExceeded, "Document limit exceeded");
    if (!source->error.empty()) {
      const auto key = source->key;
      if (references_[key]++ == 0)
        Report(Kind::kUnreadableFile, path, Utf8(source->path),
               child.configuration_name, source->error, key);
      return std::nullopt;
    }
    const auto configuration = child.configuration_name.empty()
                                   ? DefaultConfiguration(*source)
                                   : child.configuration_name;
    return Export(*source, configuration, path, depth + 1, changes);
  }
  struct Body {
    std::optional<internal::BodyShape> shape;
    std::string error;
    bool hidden = false;
  };
  // In multiples of the tolerance of the body.
  static constexpr double kMaxEdgeTolerance = 10;
  // The greatest tolerance that is stored with an edge of the body, or zero.
  static double EdgeTolerance(const openparasolid::Model &model,
                              openparasolid::NodeId body) {
    const auto topology = openparasolid::ValidateBodyTopology(model, body);
    double out = 0;
    if (!topology.ok())
      return out;
    for (const auto &region : topology.value().boundary.regions)
      for (const auto &shell : region.shells)
        for (const auto &face : shell.faces)
          for (const auto &loop : face.loops)
            for (const auto &fin : loop.fins)
              if (const auto *edge = model.FindNode(fin.edge);
                  edge && edge->edge_tolerance)
                out = std::max(out, *edge->edge_tolerance);
    return out;
  }
  void Convert(const openswx::ParasolidPayload& data,
               std::span<const openparasolid::NodeId> selected,
               std::span<const uint32_t> displayed_faces,
               std::vector<Body>& bodies) const {
    const auto fail = [&](const std::string& message) {
      bodies.insert(bodies.end(), selected.size(),
                    {std::nullopt, message, false});
    };
    const auto parsed = openparasolid::SchemaParser::Parse(
        data.payload.data, nullptr, options_.body.parsing);
    if (!parsed.ok()) return fail(parsed.error().message);
    if (!parsed.value().complete) return fail("Incomplete Parasolid data");
    const auto model =
        openparasolid::ModelBuilder::Build(parsed.value(), options_.body.model);
    if (!model.ok()) return fail(model.error().message);
    const auto hidden =
        internal::FindHiddenBodies(model.value(), selected, displayed_faces);
    for (std::size_t i = 0; i < selected.size(); ++i) {
      const auto body = selected[i];
      auto shape = internal::ExportShape(model.value(), body, options_.body);
      if (!shape.ok() && options_.fallback_tolerance > 0 &&
          options_.fallback_tolerance < options_.body.tolerance) {
        // Details close to the tolerance, such as a step of one micrometre,
        // are ambiguous only at the coarser setting. Keep the first error.
        auto fine = options_.body;
        fine.tolerance = options_.fallback_tolerance;
        auto second = internal::ExportShape(model.value(), body, fine);
        if (second.ok()) shape = std::move(second);
      }
      if (!shape.ok() && options_.body.use_source_edge_tolerances) {
        // Edges can be less accurate than the setting in the part itself.
        auto coarse = options_.body;
        coarse.tolerance = EdgeTolerance(model.value(), body);
        if (coarse.tolerance > options_.body.tolerance &&
            coarse.tolerance <= kMaxEdgeTolerance * options_.body.tolerance) {
          auto third = internal::ExportShape(model.value(), body, coarse);
          if (third.ok())
            shape = std::move(third);
        }
      }
      if (shape.ok())
        bodies.push_back({std::move(shape).value(), {}, hidden[i]});
      else
        bodies.push_back({std::nullopt, shape.error().message, hidden[i]});
    }
  }
  // Replaces the changed bodies of a part. Returns false if they cannot be
  // assigned.
  bool Apply(const Change& change, std::vector<Body>& bodies) const {
    if (!change.component.empty()) return false;
    std::vector<Body> changed;
    for (const auto& name : change.streams) {
      openswx::ContainerInspection container;
      container.kind = change.assembly->container->kind;
      for (const auto& stream : change.assembly->container->streams)
        if (stream.name == "Attachments/" + name)
          container.streams.push_back(stream);
      const auto before = changed.size();
      for (const auto& data :
           openswx::ExtractParasolidStreams(container).payloads) {
        if (data.kind != openswx::ParasolidPayloadKind::kPartition) continue;
        const auto parsed = openparasolid::SchemaParser::Parse(
            data.payload.data, nullptr, options_.body.parsing);
        if (!parsed.ok()) return false;
        std::vector<openparasolid::NodeId> selected;
        for (const auto& node : parsed.value().nodes)
          if (node.node_type == kBodyNode)
            selected.push_back(openparasolid::NodeId{node.index});
        Convert(data, selected, {}, changed);
      }
      if (changed.size() == before) return false;
    }
    if (bodies.size() == 1) {
      bodies = std::move(changed);
      return true;
    }
    // Several bodies: a changed body keeps vertices of its original.
    std::vector<bool> replaced(bodies.size());
    for (auto& body : changed) {
      std::size_t best = 0, best_count = 0;
      bool unique = false;
      for (std::size_t i = 0; i < bodies.size(); ++i) {
        const auto count = CommonVertices(body, bodies[i]);
        if (count > best_count) {
          best = i;
          best_count = count;
          unique = true;
        } else if (count == best_count) {
          unique = false;
        }
      }
      if (!unique) return false;
      replaced[best] = true;
      body.hidden = bodies[best].hidden;
    }
    std::vector<Body> result;
    for (std::size_t i = 0; i < bodies.size(); ++i)
      if (!replaced[i]) result.push_back(std::move(bodies[i]));
    for (auto& body : changed) result.push_back(std::move(body));
    bodies = std::move(result);
    return true;
  }
  static std::size_t CommonVertices(const Body& a, const Body& b) {
    if (!a.shape || !b.shape) return 0;
    const auto& points = b.shape->vertices;
    return static_cast<std::size_t>(std::count_if(
        a.shape->vertices.begin(), a.shape->vertices.end(),
        [&](const Vector3& p) {
          return std::any_of(
              points.begin(), points.end(), [&](const Vector3& q) {
                return std::abs(p.x - q.x) < 1e-8 &&
                       std::abs(p.y - q.y) < 1e-8 && std::abs(p.z - q.z) < 1e-8;
              });
        }));
  }
  std::optional<std::size_t> Part(Source& source,
                                  const openswx::Configuration& stored,
                                  const std::string& component,
                                  const std::string& key,
                                  const Changes& changes) {
    const auto& configuration = stored.name;
    const auto file = Utf8(source.path);
    const auto report = [&](Kind kind, std::string message, bool omitted) {
      Report(kind, component, file, configuration, std::move(message), key,
             omitted);
    };
    if (!source.container) {
      auto container = openswx::InspectContainer(source.path);
      if (!container.ok()) {
        report(Kind::kUnreadableFile, container.error(), true);
        return std::nullopt;
      }
      source.container = std::move(container).value();
      KeepNeededStreams(*source.container);
    }
    openswx::SavedGeometryOptions limits;
    limits.max_decoded_bytes = uint64_t{1} << 30;
    limits.max_nodes_per_payload = options_.body.parsing.max_nodes;
    limits.max_fields_per_payload = options_.body.parsing.max_total_fields;
    limits.max_values_per_payload = options_.body.parsing.max_values;
    const auto resolved =
        openswx::ResolveSavedGeometry(*source.container, configuration, limits);
    if (!resolved.ok()) {
      report(Kind::kUnreadableFile, resolved.error(), true);
      return std::nullopt;
    }
    const auto& geometry = resolved.value();
    const auto extraction = openswx::ExtractParasolidStreams(*source.container);
    // The file stores the display of the active configuration only.
    std::span<const uint32_t> displayed_faces;
    if (!options_.include_hidden_bodies &&
        configuration == source.document->active_configuration)
      displayed_faces = source.displayed_faces;
    std::vector<Body> bodies;
    for (const auto& candidate : geometry.candidates) {
      if (!candidate.selected_body_source) continue;
      std::vector<openparasolid::NodeId> selected;
      for (const auto& body : candidate.bodies)
        if (body.kind != openswx::SavedBodyKind::kWire)
          selected.push_back(openparasolid::NodeId{body.body_id});
      if (selected.empty()) continue;
      Convert(extraction.payloads[candidate.payload_index], selected,
              displayed_faces, bodies);
    }
    // Another configuration of the part reads the file again.
    if (!source.is_virtual) source.container.reset();
    if (bodies.empty()) {
      report(Kind::kNoStoredBodies,
             "No bodies are stored for this configuration", true);
      return std::nullopt;
    }
    for (auto change = changes.rbegin(); change != changes.rend(); ++change)
      if (!Apply(*change, bodies))
        ReportFeature(*change->assembly, configuration, component,
                      "A feature of the assembly changes this part, but the "
                      "stored bodies cannot be used; the part is unchanged");
    const auto stored_bodies = bodies.size();
    if (const auto hidden =
            std::erase_if(bodies, [](const auto& body) { return body.hidden; });
        hidden != 0)
      report(Kind::kHiddenBodies,
             std::to_string(hidden) + " of " + std::to_string(stored_bodies) +
                 " bodies are hidden and left out",
             false);
    std::vector<internal::BodyShape> shapes;
    std::size_t failed = 0;
    std::string first_error;
    for (auto& body : bodies) {
      if (body.shape) {
        shapes.push_back(std::move(*body.shape));
      } else if (failed++ == 0) {
        first_error = body.error;
      }
    }
    if (failed != 0) {
      report(Kind::kUnsupportedBody,
             std::to_string(failed) + " of " + std::to_string(bodies.size()) +
                 " bodies cannot be exported: " + first_error,
             true);
      if (!options_.allow_incomplete_parts || shapes.empty())
        return std::nullopt;
    }
    if (geometry.needs_rebuild.value_or(false))
      report(Kind::kOutdatedBodies,
             "The file marks this configuration as needing a rebuild", false);
    Product product;
    product.name = source.name;
    product.configuration = configuration;
    const auto found =
        source.colours.find("Config-" + std::to_string(stored.index));
    const auto colour = found == source.colours.end()
                            ? std::nullopt
                            : std::optional(found->second);
    for (const auto& shape : shapes) {
      auto kind = std::find_if(
          product.shapes.begin(), product.shapes.end(), [&](const auto& value) {
            return value.representation == shape.representation;
          });
      if (kind == product.shapes.end())
        kind = product.shapes.insert(kind, {shape.representation, {}});
      const auto items = writer_.Append(shape, colour);
      kind->items.insert(kind->items.end(), items.begin(), items.end());
    }
    result_.statistics.bodies += shapes.size();
    products_.push_back(std::move(product));
    return products_.size() - 1;
  }

  Id Origin(const std::array<double, 16>& t) {
    return writer_.Placement({t[12], t[13], t[14]}, {t[8], t[9], t[10]},
                             {t[0], t[1], t[2]});
  }
  // Children precede their assemblies in products_.
  Result<ModelDocument> Write() {
    struct Written {
      Id definition = 0, representation = 0, origin = 0;
    };
    constexpr std::array<double, 16> kIdentity{1, 0, 0, 0, 0, 1, 0, 0,
                                               0, 0, 1, 0, 0, 0, 0, 1};
    auto& w = writer_;
    const auto application = w.Add("APPLICATION_CONTEXT('automotive design')");
    w.Add(
        "APPLICATION_PROTOCOL_DEFINITION('international "
        "standard','automotive_design',2000," +
        Reference(application) + ')');
    const auto product_context = w.Add(
        "PRODUCT_CONTEXT(''," + Reference(application) + ",'mechanical')");
    const auto definition_context =
        w.Add("PRODUCT_DEFINITION_CONTEXT('part definition'," +
              Reference(application) + ",'design')");
    const auto context = w.Context();
    std::vector<Written> written(products_.size());
    std::vector<Id> parts, assemblies;
    uint64_t occurrence_id = 0;
    for (std::size_t i = 0; i < products_.size(); ++i) {
      const auto& product = products_[i];
      const auto name = QuoteUtf8(product.name);
      const auto id =
          QuoteUtf8(product.name + " [" + product.configuration + "]");
      const auto entity = w.Add("PRODUCT(" + id + ',' + name + ",'',(" +
                                Reference(product_context) + "))");
      (product.assembly ? assemblies : parts).push_back(entity);
      const auto formation = w.Add("PRODUCT_DEFINITION_FORMATION('',''," +
                                   Reference(entity) + ')');
      auto& out = written[i];
      out.definition =
          w.Add("PRODUCT_DEFINITION('design',''," + Reference(formation) + ',' +
                Reference(definition_context) + ')');
      const auto shape = w.Add("PRODUCT_DEFINITION_SHAPE('',''," +
                               Reference(out.definition) + ')');
      out.origin = Origin(kIdentity);
      std::vector<Id> items{out.origin};
      for (const auto& occurrence : product.occurrences)
        items.push_back(Origin(occurrence.transform));
      out.representation =
          w.Add("SHAPE_REPRESENTATION(" + name + ',' + References(items) + ',' +
                Reference(context) + ')');
      w.Add("SHAPE_DEFINITION_REPRESENTATION(" + Reference(shape) + ',' +
            Reference(out.representation) + ')');
      for (const auto& bodies : product.shapes) {
        const auto representation =
            w.Add(bodies.representation + '(' + name + ',' +
                  References(bodies.items) + ',' + Reference(context) + ')');
        w.Add("SHAPE_REPRESENTATION_RELATIONSHIP('',''," +
              Reference(out.representation) + ',' + Reference(representation) +
              ')');
      }
      for (std::size_t k = 0; k < product.occurrences.size(); ++k) {
        const auto& occurrence = product.occurrences[k];
        const auto& child = written[occurrence.product];
        const auto usage = w.Add("NEXT_ASSEMBLY_USAGE_OCCURRENCE('" +
                                 std::to_string(++occurrence_id) + "'," +
                                 QuoteUtf8(occurrence.name) + ",''," +
                                 Reference(out.definition) + ',' +
                                 Reference(child.definition) + ",$)");
        const auto placed =
            w.Add("PRODUCT_DEFINITION_SHAPE('',''," + Reference(usage) + ')');
        const auto transform = w.Add("ITEM_DEFINED_TRANSFORMATION('',''," +
                                     Reference(child.origin) + ',' +
                                     Reference(items[k + 1]) + ')');
        const auto relation = w.Add(
            "(REPRESENTATION_RELATIONSHIP('',''," +
            Reference(child.representation) + ',' +
            Reference(out.representation) +
            ") REPRESENTATION_RELATIONSHIP_WITH_TRANSFORMATION(" +
            Reference(transform) + ") SHAPE_REPRESENTATION_RELATIONSHIP())");
        w.Add("CONTEXT_DEPENDENT_SHAPE_REPRESENTATION(" + Reference(relation) +
              ',' + Reference(placed) + ')');
      }
      result_.statistics.occurrences += product.occurrences.size();
    }
    for (const auto& [name, products] :
         {std::pair{"part", &parts}, std::pair{"assembly", &assemblies}})
      if (!products->empty())
        w.Add(std::string("PRODUCT_RELATED_PRODUCT_CATEGORY('") + name +
              "',$," + References(*products) + ')');
    w.Styles(context);
    auto document = w.Document("Exact source B-rep", {});
    if (!document.ok()) return Result<ModelDocument>::Err(document.error());
    auto step = std::move(document).value();
    result_.text = std::move(step.text);
    result_.statistics.parts = parts.size();
    result_.statistics.assemblies = assemblies.size();
    result_.statistics.entities = step.statistics.entities;
    result_.statistics.length_uncertainty = step.statistics.length_uncertainty;
    return Result<ModelDocument>::Ok(std::move(result_));
  }

  static constexpr uint16_t kBodyNode = 12;

  const ModelExportOptions& options_;
  const ExportOptions output_;
  StepWriter writer_;
  std::filesystem::path root_folder_;
  std::map<std::string, Source> sources_;
  std::map<std::string, std::optional<std::size_t>> products_by_key_;
  std::set<std::string> active_;
  std::vector<Product> products_;
  std::map<std::string, uint64_t> references_;
  std::vector<std::string> issue_keys_;  // one for each reported issue
  uint64_t occurrences_ = 0;
  ModelDocument result_;
};
}  // namespace

ExportOptions SolidWorksExportOptions() {
  ExportOptions options;
  options.length_unit = LengthUnit::kMetre;
  options.tolerance = 1e-6;
  openparasolid::IntersectionEvaluationOptions intersection;
  intersection.chart_tolerance = 1e-7;
  intersection.solve_tolerance = 1e-9;
  // Stored trims can end a few nanometres behind the stored chart.
  intersection.chart_parameter_tolerance = 1e-8;
  options.binding.intersection = intersection;
  options.parsing.max_nodes = options.model.max_nodes = 2000000;
  options.parsing.max_total_fields = options.model.max_fields = 20000000;
  options.parsing.max_values = options.model.max_values = 20000000;
  options.model.max_references = 20000000;
  return options;
}
bool ModelDocument::complete() const {
  return !text.empty() &&
         std::none_of(issues.begin(), issues.end(),
                      [](const auto& issue) { return issue.omitted; });
}
Result<ModelDocument> ExportModel(const std::filesystem::path& input,
                                  const ModelExportOptions& options) {
  const auto valid = internal::ValidateOptions(options.body);
  if (!valid.ok()) return Result<ModelDocument>::Err(valid.error());
  if (options.body.length_unit != LengthUnit::kMetre)
    return Result<ModelDocument>::Err(
        {ErrorCode::kInvalidOptions, 0, "SolidWorks files store metres"});
  if (!std::isfinite(options.fallback_tolerance) ||
      options.fallback_tolerance < 0)
    return Result<ModelDocument>::Err(
        {ErrorCode::kInvalidOptions, 0,
         "The fallback tolerance must be finite and not negative"});
  if (!options.max_entities || !options.max_output_bytes ||
      !options.max_documents || !options.max_occurrences)
    return Result<ModelDocument>::Err(
        {ErrorCode::kInvalidOptions, 0, "Export limits must be positive"});
  return ModelExporter(options).Run(input);
}
Result<uint64_t> WriteStepFile(const ModelDocument& document,
                               const std::filesystem::path& output) {
  if (document.text.empty())
    return Result<uint64_t>::Err(
        {ErrorCode::kInvalidOptions, 0, "The document has no geometry"});
  return internal::WriteText(document.text, output);
}
const char* ToString(ModelExportIssueKind kind) noexcept {
  switch (kind) {
    case Kind::kFileNotFound:
      return "file_not_found";
    case Kind::kUnreadableFile:
      return "unreadable_file";
    case Kind::kConfigurationNotFound:
      return "configuration_not_found";
    case Kind::kNoStoredBodies:
      return "no_stored_bodies";
    case Kind::kUnsupportedBody:
      return "unsupported_body";
    case Kind::kUnsupportedPlacement:
      return "unsupported_placement";
    case Kind::kCyclicReference:
      return "cyclic_reference";
    case Kind::kLimitExceeded:
      return "limit_exceeded";
    case Kind::kOutdatedBodies:
      return "outdated_bodies";
    case Kind::kUnsupportedAssemblyFeature:
      return "unsupported_assembly_feature";
    case Kind::kHiddenBodies:
      return "hidden_bodies";
  }
  return "unknown";
}
}  // namespace openswstep
