#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <nlohmann/json_fwd.hpp>

namespace zima::document {
// The target owns its native Sketch and frame. This binding identifies only
// the read-only source of its local profile, never a world-space projection.
struct LinkedSketchSource {
    std::string document_id;
    std::string sketch_id;
    std::filesystem::path source_file;
    std::string context_assembly_id;
    std::string dependent_instance_path;
    std::string source_instance_path;
    bool available{true};
    bool operator==(const LinkedSketchSource&) const = default;
};
[[nodiscard]] nlohmann::json serialize_linked_sketch_source(const LinkedSketchSource&);
[[nodiscard]] LinkedSketchSource load_linked_sketch_source(const nlohmann::json&);
struct PartDocument;
void validate_linked_sketch_sources(const PartDocument&);
// Explicit refresh only. Missing sources retain the last profile and frame;
// callers receive an unresolved binding and must not calculate new material.
// The resolver's document must remain valid until its next invocation.
using LinkedSketchDocumentResolver=std::function<const PartDocument*(const LinkedSketchSource&)>;
bool refresh_linked_sketch_profiles(PartDocument&,const LinkedSketchDocumentResolver& = {},
    const std::string& only_feature = {});
}
