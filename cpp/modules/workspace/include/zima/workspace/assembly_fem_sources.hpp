#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/document/engineering_metadata.hpp>

namespace zima::workspace {
struct AssemblyFemSourceCandidate {
    assembly::FemSourceSelection source;
    std::string occurrence_name;
    // Resulting authored Body IDs, never a solid enumeration or a display name.
    std::vector<std::string> bodies;
};
struct AssemblyFemSourceBody {
    assembly::FemSourceSelection source;
    kernel::BodySnapshot local;
    kernel::BodySnapshot placed;
    document::MaterialData material;
    std::vector<kernel::KernelRigidPlacement> occurrence_frames;
};
struct AssemblyFemWeldBody {
    assembly::FemWeldSelection selection;
    assembly::WeldDefinition definition;
    kernel::BodySnapshot solid;
    std::array<std::size_t,2> supports;
    std::vector<assembly::WeldContacts> segments;
    assembly::WeldSpots spots;
    std::vector<assembly::WeldPatch> patches;
    bool interface_only{};
    std::shared_ptr<const assembly::WeldPatch> seam_patch;
};
struct AssemblyFemSources {
    std::vector<AssemblyFemSourceBody> bodies;
    kernel::BodyResult aggregate;
    std::vector<AssemblyFemWeldBody> welds;
};
struct AssemblyFemPublishedBody {
    assembly::FemSourceSelection source;
    std::string occurrence_name,body_name;
    kernel::BodySnapshot geometry;
};
// Lightweight input/inspection packet. It uses published geometry and already
// cached labels only; it never loads a document or validates analysis inputs.
[[nodiscard]] std::vector<AssemblyFemPublishedBody> assembly_fem_published_bodies(
    const Workspace&,const std::string& assembly_id);
// Compose selected placed Bodies without changing their topology identities.
[[nodiscard]] kernel::BodyResult assembly_fem_aggregate(std::span<const kernel::BodySnapshot>);
// Read the last published Assembly only: no source loading, calculation or mates.
[[nodiscard]] std::vector<AssemblyFemSourceCandidate> assembly_fem_source_candidates(
    const Workspace&,const std::string& assembly_id);
// Explicit analysis preparation validates current sources and keeps the Assembly's
// published placement. A source change requires explicit Assembly regeneration.
// Source Parts are read without activating them; open, unsaved Parts take priority.
[[nodiscard]] AssemblyFemSources read_assembly_fem_sources(
    const Workspace&,const std::string& assembly_id,const assembly::FemStudy&);
// Hot display/cache check: inspect immutable published snapshots and open source
// documents only. Explicit calculation still performs the full source check.
[[nodiscard]] bool assembly_fem_sources_current(const Workspace&,const std::string& assembly_id,
    const assembly::FemStudy&,const AssemblyFemSources&);
[[nodiscard]] document::MaterialData assembly_fem_current_material(const Workspace&,const AssemblyFemSourceBody&);
}
