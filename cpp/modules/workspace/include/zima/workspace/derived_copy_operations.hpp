#pragma once
#include <zima/workspace/model_calculation.hpp>
#include <stdexcept>
#include <functional>
namespace zima::workspace {
class DerivedCopyError : public std::runtime_error {
public:
    DerivedCopyError(const char* code,const char* message):std::runtime_error(message),code(code){}
    const char* code;
};
enum class CopySourceKind { Body, Boolean, Solid, Component, Frame };
struct CopySource {
    std::string id,name;
    CopySourceKind kind{};
    bool visible{true};
};
struct CopySources {
    std::size_t boundary{};
    std::string body_id;
    std::size_t body_cursor{};
    std::vector<CopySource> items;
    std::vector<std::string> context_bodies;
};
struct DerivedCopyDefinition {
    std::string id,name;
    bool visible{true};
    document::Placement placement;
    document::DerivedCopyParameters parameters;
    bool operator==(const DerivedCopyDefinition&) const = default;
};
// Read persisted data only. body_cursor is inside the active owning Body;
// boundary limits the surrounding Part context. Editing stops before the copy.
// Assembly sources are preceding, unsuppressed immediate occurrences.
// An active Part Body offers only its own solid features before its cursor,
// including Fillet/Chamfer material changes that the in-Body evaluator can
// replay. Treatments are not offered as separate Body-copy sources.
// At Part level both available Bodies and their solid features are offered.
[[nodiscard]] CopySources derived_copy_sources(const Workspace&,const std::string& document,const std::string& object={});
[[nodiscard]] kernel::ViewerMesh derived_copy_source_mesh(const document::DocumentSession&,const CopySource&);
[[nodiscard]] DerivedCopyDefinition derived_copy_definition(const Workspace&,const std::string& document,const std::string& object);
[[nodiscard]] std::string next_derived_copy_name(const Workspace&,const std::string& document,
    const std::string& prefix,const std::string& excluded_id={});
struct DerivedCopyEdit {
    std::string document_id;
    std::uint64_t revision{};
    bool creating{};
    DerivedCopyDefinition initial;
    CopySources sources;
    kernel::ViewerReferenceGeometry references;
};
// Geometry is prepared once from stored viewer references for explicit editing.
// Assembly preparation shares current source packets, like GUI scene refresh;
// it does not calculate sources, mates or existing derived operations.
// Query commands above must not call this function. Existing-object type comes
// from its data; the pattern argument selects only the type of a new copy.
// For new Assembly copies the GUI can supply a still-current ordinary scene.
// The provider runs after source refresh, must recheck its publication/generation
// guard, and returns null when reuse is no longer valid. The pointer is borrowed
// only during this call; filtering and the edit's private snapshot remain owned.
[[nodiscard]] DerivedCopyEdit prepare_derived_copy_edit(Workspace&,const std::string& document,
    const std::string& object={},bool pattern=false,
    const std::function<const kernel::ViewerReferenceGeometry*()>& prepared_assembly_references={});
[[nodiscard]] bool commit_derived_copy(Workspace&,const kernel::OcctKernel&,const DerivedCopyEdit&,
    DerivedCopyDefinition);
// The GUI may move the edit's private reference packet into its selection
// context. Borrow that same packet for confirmation instead of keeping a second
// complete copy. It must remain valid for the duration of this call.
[[nodiscard]] bool commit_derived_copy(Workspace&,const kernel::OcctKernel&,const DerivedCopyEdit&,
    DerivedCopyDefinition,const kernel::ViewerReferenceGeometry&);
} // namespace zima::workspace
