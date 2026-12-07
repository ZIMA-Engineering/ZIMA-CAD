#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <nlohmann/json_fwd.hpp>

namespace zima::document {
// A read-only native dependency of one selected placement support. The packet
// contains exact authored reference data in the dependent Part's coordinates;
// it is neither source history nor a replacement for the source document.
// Copies of a pending definition share this immutable packet.
struct ExternalPlacementSource {
    std::string document_id;
    std::filesystem::path source_file;
    std::string dependent_document_id;
    std::string context_assembly_id;
    std::string dependent_instance_path;
    std::string source_instance_path;
    std::vector<kernel::KernelRigidPlacement> source_to_part;
    std::shared_ptr<const kernel::ViewerReferenceGeometry> reference_geometry;
    // Explicit regeneration may retain the last packet for repair while
    // marking its source unavailable. Such data must not drive a new solve.
    bool available{true};
    bool operator==(const ExternalPlacementSource&) const;
};

// The solver's occurrence key includes both source and dependent context.
// Reusing one Part twice, or in two Assemblies, must not alias supports.
[[nodiscard]] std::string external_placement_instance_key(const ExternalPlacementSource&);
[[nodiscard]] nlohmann::json serialize_external_placement_source(const ExternalPlacementSource&);
[[nodiscard]] ExternalPlacementSource load_external_placement_source(const nlohmann::json&);
struct PartDocument;
// Append only the current document's exact external supports. Body-local
// calculation carriers already receive their correctly transformed inputs.
void append_cached_external_placement_geometry(const PartDocument&,kernel::ViewerReferenceGeometry&);
// Re-identify only the dependent namespace when copying a native document.
// The referenced source document and authored support identities stay intact.
void remap_external_placement_document_identity(nlohmann::json&,const std::string& old_id,
    const std::string& new_id,const std::filesystem::path& source_directory);
void remap_external_placement_path(std::string&,const std::string& old_id,const std::string& new_id);
} // namespace zima::document
