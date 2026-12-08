#pragma once
#include <zima/workspace/external_placement_references.hpp>
#include <zima/workspace/reference_sources.hpp>
#include <zima/assembly/reference_instance_index.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/history_reference_view.hpp>
#include <QObject>
#include <QVariant>
#include <map>
#include <set>
#include <tuple>

namespace zima::app {
using ExternalPlacementPointTransform=std::function<kernel::Vec3(kernel::Vec3)>;
struct ExternalPlacementEntry {
    std::shared_ptr<const int> root_identity;
    std::string root_id,part_id,path;
    std::size_t generation{},publication{};
    std::unique_ptr<assembly::ReferenceInstanceIndex> sources;
    using Key=std::tuple<std::string,std::string,std::string>;
    std::map<Key,std::optional<document::ConstructionReference>> selected;
};
}
Q_DECLARE_METATYPE(std::shared_ptr<zima::app::ExternalPlacementEntry>)
Q_DECLARE_METATYPE(zima::app::ExternalPlacementPointTransform)

namespace zima::app {
inline ExternalPlacementPointTransform external_placement_entry_frame(const QObject* entry) {
    return entry?entry->property("externalPlacementPointTransform").value<ExternalPlacementPointTransform>():ExternalPlacementPointTransform{};
}
inline std::optional<document::ConstructionReference> external_placement_pick(
        const workspace::Workspace& live,QObject* entry,std::size_t publication,
        const document::ConstructionReference& reference) {
    if(!entry||live.active_occurrence_path().empty()||reference.instance_path==live.active_occurrence_path()||
            !live.open_part(live.active_document_id()))return {};
    const auto* root=live.open_assembly(live.displayed_document_id());if(!root)return {};
    using State=std::shared_ptr<ExternalPlacementEntry>;
    auto state=entry->property("externalPlacementEntry").value<State>();
    if(!state||state->root_identity!=root->runtime_identity||state->generation!=root->session.data_generation()||
            state->publication!=publication||state->root_id!=live.displayed_document_id()||
            state->part_id!=live.active_document_id()||state->path!=live.active_occurrence_path()) {
        state=std::make_shared<ExternalPlacementEntry>();state->root_identity=root->runtime_identity;
        state->generation=root->session.data_generation();state->publication=publication;
        state->root_id=live.displayed_document_id();state->part_id=live.active_document_id();state->path=live.active_occurrence_path();
        entry->setProperty("externalPlacementEntry",QVariant::fromValue(state));
    }
    const ExternalPlacementEntry::Key key{reference.instance_path,reference.owner_id,reference.semantic_key};
    if(const auto found=state->selected.find(key);found!=state->selected.end())return found->second;
    std::optional<document::ConstructionReference> result;
    try {
        const auto occurrence=assembly::InstancePath::decode(reference.instance_path);
        const auto source=live.resolve_occurrence(state->root_id,occurrence);
        if(source&&source->source_kind==assembly::ComponentSourceKind::Part&&source->source_document_id!=state->part_id&&
                live.derived_source_path(state->root_id,occurrence)==occurrence) {
            if(!state->sources)state->sources=std::make_unique<assembly::ReferenceInstanceIndex>(root->session.document());
            result=workspace::capture_external_placement_reference(live,*state->sources,reference);
        }
    }catch(const std::runtime_error&) {}catch(const std::invalid_argument&) {}
    state->selected.emplace(key,result);return result;
}

// Placement authoring stays inside the exact active Part occurrence. Passive
// Assembly context remains available to the separate Up-to termination entry.
// Persisted external bindings still use the resolution/repair helpers below.
inline std::optional<document::ConstructionReference> placement_entry_reference(
        const workspace::Workspace& live,QObject*,std::size_t,
        document::ConstructionReference reference) {
    if(live.open_part(live.active_document_id())&&reference.instance_path!=live.active_occurrence_path())
        return {};
    try {
        auto path=assembly::InstancePath::decode(reference.instance_path);
        const auto active=assembly::InstancePath::decode(live.active_occurrence_path());
        if(path.occurrence_ids.size()<active.occurrence_ids.size()||
                !std::equal(active.occurrence_ids.begin(),active.occurrence_ids.end(),path.occurrence_ids.begin()))return {};
        path.occurrence_ids.erase(path.occurrence_ids.begin(),path.occurrence_ids.begin()+active.occurrence_ids.size());
        reference.instance_path=path.encoded();return reference;
    }catch(const std::invalid_argument&) {return {};}
}

// Persisted external packets belong to Part coordinates. The existing native
// owner conversion supplies the command's Body/Curve frame; it does not solve
// placement or change the source document.
inline kernel::ViewerReferenceGeometry external_placement_local_geometry(
        const document::PartDocument& part,const std::string& frame_owner,
        const document::ConstructionReference& reference,
        const std::function<kernel::Vec3(kernel::Vec3)>& point_transform={}) {
    if(!reference.external_source||!reference.external_source->available||!reference.external_source->reference_geometry)return {};
    if(point_transform) {
        workspace::ReferenceFrame frame;
        frame.point=point_transform;
        frame.direction=[&](auto direction) {
            const auto zero=point_transform({});const auto point=point_transform(direction);
            return kernel::Vec3{point.x-zero.x,point.y-zero.y,point.z-zero.z};
        };
        frame.surface_point=[&](const auto&,auto point){return frame.point(point);};
        frame.surface_direction=[&](const auto&,auto direction){return frame.direction(direction);};
        kernel::ViewerReferenceGeometry geometry;
        workspace::append_original_reference_geometry(geometry,*reference.external_source->reference_geometry,frame,
            [](auto,const auto&,const auto&,const auto&){return true;});
        return geometry;
    }
    auto geometry=*reference.external_source->reference_geometry;
    if(!frame_owner.empty())geometry=part.construction_reference_geometry_for(frame_owner,std::move(geometry));
    return document::PlacementReferenceGeometryIndex(geometry,{reference}).select({reference});
}
inline void append_placement_entry_geometry(kernel::ViewerReferenceGeometry& geometry,
        const std::vector<document::ConstructionReference>& references,
        const document::PartDocument* part,const std::string& frame_owner,
        const std::function<kernel::Vec3(kernel::Vec3)>& point_transform={}) {
    if(!part)return;
    const document::PlacementReferenceGeometryIndex existing(geometry);
    std::set<ExternalPlacementEntry::Key> added;
    std::vector<const document::ConstructionReference*> pending;
    for(const auto& reference:references)if(reference.external_source&&!existing.contains(reference)&&
            added.emplace(reference.instance_path,reference.owner_id,reference.semantic_key).second)
        pending.push_back(&reference);
    for(const auto* reference:pending)
        document::history_reference_detail::append(geometry,external_placement_local_geometry(*part,frame_owner,*reference,point_transform));
}
inline kernel::ViewerReferenceGeometry select_placement_entry_geometry(
        const document::PlacementReferenceGeometryIndex& index,
        const std::vector<document::ConstructionReference>& references,
        const document::PartDocument* part,const std::string& frame_owner,
        const std::function<kernel::Vec3(kernel::Vec3)>& point_transform={}) {
    auto geometry=index.select(references);
    append_placement_entry_geometry(geometry,references,part,frame_owner,point_transform);
    return geometry;
}
}
