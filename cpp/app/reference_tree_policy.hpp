#pragma once
#include <zima/workspace/reference_index.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/edge_treatment_selection.hpp>
#include "construction_reference_index.hpp"
#include <algorithm>
#include <set>
#include <tuple>
#include <optional>

namespace zima::app {
template<class Index> std::string placement_reference_issue(const document::Placement& placement,const Index& index,
        const workspace::HistoryReferenceStatus* history=nullptr) {
    std::string issue=placement.reference_valid ? "" : "placement";
    for (const auto& ref : placement.references)
        issue+=history&&history->requested.contains(ref.owner_id,ref.semantic_key,ref.instance_path)
            ?history->available.missing(ref):index.missing(ref);
    return issue;
}
template<class Index> std::string construction_reference_issue(const document::ConstructionObject& object,const Index& index) {
    std::string issue=object.reference_valid ? "" : "construction";
    for (const auto& ref : object.references) issue+=index.missing(ref);
    for (const auto& point : object.curve_points) issue+=construction_reference_issue(point,index);
    return issue;
}
template<class Document> std::string sketch_reference_issue(const sketcher::Sketch& sketch,const Document& document,
        const std::string& owned_origin={}) {
    std::string issue;
    if (!sketch.plane_reference_owner_id.empty() && sketch.plane_reference_owner_id!=owned_origin &&
        std::ranges::none_of(document.constructions,[&](const auto& object) {
            return (object.id==sketch.plane_reference_owner_id || object.entity_id==sketch.plane_reference_owner_id)
                && object.reference_valid;
        }))
        issue+="plane:"+sketch.plane_reference_owner_id;
    for (const auto& ref : sketch.external_references)
        if (ref.broken) issue+="external:"+ref.id+":"+ref.source_owner_id+":"+ref.source_semantic_key;
    return issue;
}
template<class Document,class Index> std::string feature_reference_issue(const document::HistoryContainer& feature,
        const Document& document,const Index& index,const kernel::ViewerMesh* input=nullptr,
        const workspace::HistoryReferenceStatus* history=nullptr) {
    std::string issue=placement_reference_issue(feature.placement,index,history);
    const auto profile=[&](const std::string& id) {
        const auto found=std::ranges::find_if(document.sketches,[&](const auto& s){return s.id==id;});
        if (found==document.sketches.end()) issue+="profile:"+id;
        else issue+=sketch_reference_issue(*found,document,
            found->owner_container_id==feature.id?feature.container_origin.id:std::string{});
    };
    const auto target=[&](document::EndCondition condition,const auto& targets) {
        if (condition!=document::EndCondition::UpTo) return;
        if (targets.empty()) issue+="target:empty";
        for (const auto& t : targets) issue+=index.missing(t.reference);
    };
    using document::FeatureKind;
    switch(feature.feature_kind) {
    case FeatureKind::Extrusion:
        profile(feature.extrusion.sketch_id);
        target(feature.extrusion.end_condition_forward,feature.extrusion.end_targets_forward);
        if (feature.extrusion.extent_mode==document::ProfileExtentMode::TwoSides)
            target(feature.extrusion.end_condition_reverse,feature.extrusion.end_targets_reverse);
        break;
    case FeatureKind::Revolution:
        profile(feature.revolution.sketch_id);
        for (const auto& sketch : document.sketches) if (sketch.id==feature.revolution.sketch_id &&
            std::ranges::none_of(sketch.segments,[&](const auto& segment) { return segment.id==feature.revolution.axis_segment_id; })) issue+="axis:"+feature.revolution.axis_segment_id;
        break;
    case FeatureKind::Sweep2D:
        if(feature.sweep2d.path_plane)issue+=index.missing(*feature.sweep2d.path_plane);
        for(const auto& data:feature.sweep2d.sketches()){auto sketch=sketcher::Sketch::from_serialized(data);sketch.plane_reference_owner_id.clear();issue+=sketch_reference_issue(sketch,document);}
        if(!feature.sweep2d.reference_valid)issue+="Invalid Sweep planes";
        break;
    case FeatureKind::HelicalSweep:
        for(const auto& data:feature.helical.sketches){auto s=sketcher::Sketch::from_serialized(data);s.plane_reference_owner_id.clear();issue+=sketch_reference_issue(s,document);}
        break;
    case FeatureKind::Sweep3D:
        issue+=construction_reference_issue(feature.sweep3d.path,index);
        for (const auto& entry : feature.sweep3d.profiles) {
            if (std::ranges::none_of(feature.sweep3d.path.curve_points,[&](const auto& point){return point.id==entry.point_id;}))
                issue+="profile-point:"+entry.point_id;
            if (!entry.sketch_serialized.empty()) {
                auto sketch=sketcher::Sketch::from_serialized(entry.sketch_serialized);
                // This frame belongs to the embedded profile station, not to
                // the document's registry of independent construction planes.
                if (sketch.owner_container_id==feature.id && sketch.id==entry.sketch_id &&
                    sketch.plane_reference_owner_id=="sweep3d:profile:"+entry.id)
                    sketch.plane_reference_owner_id.clear();
                issue+=sketch_reference_issue(sketch,document);
            }
        }
        break;
    case FeatureKind::ShaftThread:
        issue+=index.missing(feature.shaft_thread.cylinder);
        issue+=index.missing(feature.shaft_thread.start);
        if (feature.shaft_thread.chamfer) issue+=index.missing(*feature.shaft_thread.chamfer);
        if (feature.shaft_thread.end_condition==document::EndCondition::UpTo) {
            if (feature.shaft_thread.end) issue+=index.missing(*feature.shaft_thread.end);
            else issue+="target:empty";
        }
        break;
    case FeatureKind::Thread:
        target(feature.thread.end_condition_forward,feature.thread.end_targets_forward);
        if (feature.thread.enabled) target(feature.thread.length_end_condition,feature.thread.length_end_targets);
        break;
    case FeatureKind::Fillet: case FeatureKind::Chamfer:
        if (input) {
            for(std::size_t route=0;
                    route<feature.edge_treatment.routes.size();++route)
                for(std::size_t segment=0;
                        segment<feature.edge_treatment.routes[route].size();
                        ++segment)
                    if(document::current_treatment_selection_wire(
                            feature.edge_treatment,route,segment,*input).empty())
                        issue+="["+
                            feature.edge_treatment.routes[route][segment].owner_id+
                            "|"+feature.edge_treatment.routes[route][segment].semantic_key+
                            "]";
        }
        break;
    case FeatureKind::Shell:
        for (const auto& face : feature.shell.removed_faces) issue+=index.missing(face);
        break;
    case FeatureKind::DrillPoint:
        for (const auto& face : feature.drill_point.bottom_faces) issue+=index.missing(face);
        break;
    default: break;
    }
    for (const auto& sketch : document.sketches)
        if (sketch.owner_container_id==feature.id)
            issue+=sketch_reference_issue(sketch,document,feature.container_origin.id);
    return issue;
}
inline zima::workspace::ReferenceIndex assembly_reference_index(const assembly::AssemblyDocument& document) {
    zima::workspace::ReferenceIndex index;
    // Visibility is a presentation choice, not a lost persisted reference.
    auto reference_document=document;
    for (auto& component : reference_document.components) component.visible=true;
    auto geometry=reference_document.build_scene().original_references;
    kernel::append_edge_midpoints(geometry);
    index.add_geometry(geometry);
    for(const auto& object:document.constructions)
        add_construction_origin_references(index,object);
    return index;
}
// One immutable Tree publication owns this lookup. Local datum identities are
// an exact subset of the established full builder, independent of solid meshes.
// A query outside that subset still uses the complete visibility-independent
// builder once. Never retain this object across edits or source refreshes.
class AssemblyTreeReferenceIndex {
public:
    explicit AssemblyTreeReferenceIndex(const assembly::AssemblyDocument& document)
        : document_(document) {
        auto datums=document.origin_viewer_mesh().original_references;
        kernel::append_edge_midpoints(datums);
        local_.add_geometry(datums);
        for(const auto& object:document.constructions)
            add_construction_origin_references(local_,object);
    }
    bool contains(const std::string& owner,const std::string& semantic,const std::string& path={}) const {
        if(local_.contains(owner,semantic,path))return true;
        if(!complete_)complete_=assembly_reference_index(document_);
        return complete_->contains(owner,semantic,path);
    }
    template<class Ref> std::string missing(const Ref& ref) const {
        if(contains(ref.owner_id,ref.semantic_key,ref.instance_path))return {};
        return "["+ref.instance_path+"|"+ref.owner_id+"|"+ref.semantic_key+"]";
    }
    bool full_index_materialized() const { return complete_.has_value(); }
private:
    const assembly::AssemblyDocument& document_;
    workspace::ReferenceIndex local_;
    mutable std::optional<workspace::ReferenceIndex> complete_;
};
template<class Index> std::string occurrence_reference_issue(const assembly::PartOccurrence& component,const Index& index) {
    std::string issue;
    for (const auto& row : component.placement_references) {
        for (const auto* ref : {&row.component_reference,&row.target_reference})
            if (!index.contains(ref->owner_id,ref->semantic_key,ref->instance_path.encoded()))
                issue+="["+ref->instance_path.encoded()+"|"+ref->owner_id+"|"+ref->semantic_key+"]";
    }
    return issue;
}
}
