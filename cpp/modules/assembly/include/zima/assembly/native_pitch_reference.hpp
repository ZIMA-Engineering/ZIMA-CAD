#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/native_pitch_circle.hpp>
#include <zima/kernel/rigid_transform.hpp>

namespace zima::assembly {
enum class PitchReferenceIssue {
    None, MissingOccurrence, UnsupportedOccurrence, InactiveOccurrence,
    SourceMismatch, InvalidPlacement, NativeReference
};
struct OccurrencePitchCircle {
    kernel::EdgeReference reference;
    std::string source_document_id;
    document::NativePitchCircle circle; // Owning Assembly construction coordinates.
};
struct OccurrencePitchResult {
    PitchReferenceIssue issue{PitchReferenceIssue::MissingOccurrence};
    document::NativePitchIssue native_issue{document::NativePitchIssue::None};
    std::optional<OccurrencePitchCircle> value;
};

// Resolve an immediate native Part's authored circle in its owning Assembly.
// The command supplies its authoritative source snapshot and checks source
// generations. This does not read files, calculate material, solve placement,
// certify tooth contact or change active-document ownership. A nested source
// needs its own complete source/occurrence chain, never just the first path item.
[[nodiscard]] inline OccurrencePitchResult resolve_occurrence_pitch_circle(
        const AssemblyDocument& assembly,const document::PartDocument& source,
        const kernel::EdgeReference& reference,double linear_tolerance=1e-7) {
    const auto fail=[](PitchReferenceIssue issue) {return OccurrencePitchResult{issue,{},{}};};
    InstancePath path;
    try {path=InstancePath::decode(reference.instance_path.get());}
    catch(const std::invalid_argument&) {return fail(PitchReferenceIssue::MissingOccurrence);}
    if(path.encoded()!=reference.instance_path.get())return fail(PitchReferenceIssue::MissingOccurrence);
    if(path.occurrence_ids.empty())return fail(PitchReferenceIssue::MissingOccurrence);
    if(path.occurrence_ids.size()!=1)return fail(PitchReferenceIssue::UnsupportedOccurrence);
    const auto& id=path.occurrence_ids.front();const auto* occurrence=assembly.find_occurrence(id);
    if(!occurrence||occurrence->source_missing)return fail(PitchReferenceIssue::MissingOccurrence);
    if(occurrence->source_kind!=ComponentSourceKind::Part||occurrence->derived_copy||assembly.owns_component_result(id))
        return fail(PitchReferenceIssue::UnsupportedOccurrence);
    if(assembly.effectively_suppressed_occurrences().contains(id))return fail(PitchReferenceIssue::InactiveOccurrence);
    if(occurrence->source_document_id!=source.document_id)return fail(PitchReferenceIssue::SourceMismatch);
    const auto& p=occurrence->placement;
    const kernel::RigidTransform frame{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
    if(!occurrence->placement_valid||!frame.valid())return fail(PitchReferenceIssue::InvalidPlacement);
    auto native=document::resolve_native_pitch_circle(source,reference.owner_id,reference.semantic_key,linear_tolerance);
    if(!native.circle)return {PitchReferenceIssue::NativeReference,native.issue,{}};
    auto& circle=*native.circle;
    circle.center=frame.point(circle.center);circle.axis=frame.direction(circle.axis);
    circle.radial_x=frame.direction(circle.radial_x);circle.radial_y=frame.direction(circle.radial_y);
    if(!std::isfinite(circle.center.x)||!std::isfinite(circle.center.y)||!std::isfinite(circle.center.z))
        return fail(PitchReferenceIssue::InvalidPlacement);
    return {PitchReferenceIssue::None,document::NativePitchIssue::None,
        OccurrencePitchCircle{reference,source.document_id,std::move(circle)}};
}
}
