#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/figure_source.hpp>
#include <zima/kernel/axis_display.hpp>
#include <algorithm>
#include <limits>
#include <optional>
#include <set>
#include <unordered_map>

namespace zima::app {

inline const std::string& surface_boundary_wire_owner(const document::GeneralSurfaceBoundary& boundary) {
    return boundary.curve?boundary.curve->id:boundary.sketch_feature->feature.sketch_id;
}

// Resolve persisted wire packet owners to their authored object identity.
// Surface-result rim edges deliberately do not count as construction wires.
inline std::optional<std::string> surface_wire_owner(
        const document::PartDocument& part,const std::string& id) {
    if(const auto* feature=part.find_container(id);feature&&feature->feature_kind==document::FeatureKind::Feature&&
        ((feature->feature.type==document::FeatureType::Projection&&feature->feature.projection.output==document::ProjectionOutput::Curves)||
         (feature->feature.type==document::FeatureType::Wrapping&&feature->feature.wrapping.output==document::WrappingOutput::Curves)))return id;
    for(const auto& sketch:part.sketches)if(sketch.id==id||sketch.owner_container_id==id)return sketch.id;
    for(const auto& curve:part.constructions)if(curve.kind==document::ConstructionKind::Curve3D&&
        (curve.id==id||curve.entity_id==id))return curve.id;
    for(const auto& feature:part.history) {
        if(feature.feature_kind==document::FeatureKind::SurfaceIntersection&&feature.id==id)return id;
        if(feature.feature_kind!=document::FeatureKind::GeneralSurface)continue;
        for(const auto& boundary:feature.general_surface.boundaries) {
            if(boundary.curve) {
                if(boundary.curve->id==id||boundary.curve->entity_id==id)return boundary.curve->id;
            } else {
                if(boundary.sketch_feature&&(boundary.sketch_feature->feature.sketch_id==id||boundary.sketch_feature->id==id))
                    return boundary.sketch_feature->feature.sketch_id;
            }
        }
    }
    return {};
}

// A solid feature's source Sketch is a wire owner, but its outer Tree row
// represents the calculated result. Only actual wire containers offer Hide.
inline std::optional<std::string> surface_wire_container_owner(
        const document::PartDocument& part,const std::string& id) {
    const auto* feature=part.find_container(id);
    if(feature&&(feature->feature_kind==document::FeatureKind::Sketch||
        feature->feature_kind==document::FeatureKind::SurfaceIntersection||
        (feature->feature_kind==document::FeatureKind::Feature&&(feature->feature.type==document::FeatureType::Sketch||
            (feature->feature.type==document::FeatureType::Projection&&feature->feature.projection.output==document::ProjectionOutput::Curves)||
            (feature->feature.type==document::FeatureType::Wrapping&&feature->feature.wrapping.output==document::WrappingOutput::Curves)))))
        return surface_wire_owner(part,id);
    return {};
}

inline std::set<std::string> hidden_surface_wires(const document::PartDocument& part,
        std::size_t history_limit=std::numeric_limits<std::size_t>::max()) {
    std::set<std::string> active,hidden;
    for(std::size_t i=0;i<std::min(part.effective_history_cursor(),part.history_order.size());++i)
        active.insert(part.history_order[i].id);
    for(std::size_t i=0;i<std::min(history_limit,part.history.size());++i) {
        const auto& feature=part.history[i];
        // Passive Bodies display their complete calculated history, including
        // a conversion after the active Body's cursor (for example on reopen).
        const auto* conversion_body=feature.feature_kind==document::FeatureKind::SheetFromBody
            ?part.body_owner_for_object(feature.id):nullptr;
        const bool passive_conversion=conversion_body&&!conversion_body->suppressed&&
            conversion_body->scope.id!=part.body_history.active_body_id();
        if(feature.suppressed||(!part.history_order.empty()&&!active.contains(feature.id)&&!passive_conversion))continue;
        if(feature.feature_kind==document::FeatureKind::GeneralSurface)
            for(const auto& boundary:feature.general_surface.boundaries)
                hidden.insert(surface_boundary_wire_owner(boundary));
        if(feature.feature_kind==document::FeatureKind::SheetFromBody)
            for(const auto& rip:feature.sheet_from_body.rip_sketches)
                hidden.insert(rip);
        if(feature.feature_kind==document::FeatureKind::SurfaceTrim)
            for(const auto& tool:feature.surface_trim.tools)if(!tool.face)
                if(const auto owner=surface_wire_owner(part,tool.reference.owner_id))hidden.insert(*owner);
    }
    for(const auto& [owner,visible]:part.surface_wire_visibility)
        if(visible)hidden.erase(owner);else hidden.insert(owner);
    return hidden;
}

inline std::set<std::string> surface_wire_packet_owners(const document::PartDocument& part,
        const std::set<std::string>& wires) {
    auto owners=wires;
    const auto curve=[&](const document::ConstructionObject& value) {
        if(!wires.contains(value.id))return;
        owners.insert(value.entity_id);owners.insert(value.container_origin.id);owners.insert(value.id+":origin");
        for(const auto& point:value.curve_points) {
            owners.insert(point.id);owners.insert(point.entity_id);
            owners.insert(point.container_origin.id);owners.insert(point.id+":origin");
        }
    };
    for(const auto& value:part.constructions)curve(value);
    for(const auto& feature:part.history)if(feature.feature_kind==document::FeatureKind::GeneralSurface)
        for(const auto& boundary:feature.general_surface.boundaries)
            if(boundary.curve)curve(*boundary.curve);
            else if(boundary.sketch_feature&&wires.contains(boundary.sketch_feature->feature.sketch_id)) {
                owners.insert(boundary.sketch_feature->id);owners.insert(boundary.sketch_feature->container_origin.id);
            }
    return owners;
}

inline void filter_surface_wires(kernel::ViewerMesh& mesh,const std::set<std::string>& owners) {
    const auto hidden=[&](const auto& value){return owners.contains(value.reference.owner_id);};
    std::erase_if(mesh.edges,hidden);std::erase_if(mesh.points,hidden);
    std::erase_if(mesh.axes,hidden);std::erase_if(mesh.dimensions,hidden);
    // Original reference packets remain available for explicit reference entry.
}

inline void filter_feature_rotation_axes(kernel::ViewerMesh& mesh,const document::PartDocument& part) {
    std::set<std::string> owners;
    for(const auto& feature:part.history)
        if(!feature.feature.rotation_axis_visible)owners.insert(feature.id);
    if(owners.empty())return;
    for(const auto& feature:part.history)
        if(owners.contains(feature.mechanics_binding().parent_id))owners.insert(feature.id);
    const auto hidden=[&](const auto& value) {
        if(!owners.contains(value.reference.owner_id))return false;
        std::string storage;
        const auto key=kernel::construction_source_key(value.reference.semantic_key,storage);
        return key=="axis:primary"||kernel::axis_endpoint_parent_key(key)=="axis:primary";
    };
    std::erase_if(mesh.axes,hidden);std::erase_if(mesh.points,hidden);
    // Do not filter original_references: hidden axes are still valid supports.
}

// Conversion of a solid into its retained faces retires automatic datums of
// that solid from ordinary display. Their persisted reference packet remains
// available to explicit inspection and rollback editing.
inline void filter_surface_shell_datums(kernel::ViewerMesh& mesh,const document::PartDocument& part,
        const document::BodyHistoryGraph* display_context=nullptr) {
    filter_feature_rotation_axes(mesh,part);
    const auto& context=display_context?*display_context:part.body_history;
    std::set<std::string> retired;
    for(const auto& body:context.bodies()) {
        std::set<std::string> preceding;
        // DocumentSession displays the active Body at its local boundary and
        // every passive Body at its calculated final boundary, in any order.
        const auto limit=body.scope.id==context.active_body_id()?body.cursor:body.entries.size();
        for(std::size_t i=0;i<std::min(limit,body.entries.size());++i) {
            const auto& entry=body.entries[i];
            const auto* feature=part.find_container(entry.id);
            if(!feature||feature->suppressed)continue;
            if(feature->feature_kind==document::FeatureKind::Shell&&feature->shell.thickness==0.)
                retired.insert(preceding.begin(),preceding.end());
            preceding.insert(feature->id);
        }
    }
    const auto hidden=[&](const auto& value){
        if(!retired.contains(value.reference.owner_id))return false;
        const auto& key=value.reference.semantic_key;
        return key=="axis:primary"||key.starts_with("axis:profile:")||key.starts_with("centerline:from:")||
            key.starts_with("helical:rotation-axis:")||key.starts_with("sweep:path-point:")||
            key.starts_with("profile:path-point:")||key.starts_with("helical:axis-point:");
    };
    std::erase_if(mesh.edges,hidden);std::erase_if(mesh.points,hidden);std::erase_if(mesh.axes,hidden);
}

inline bool reveals_hidden_active_body(const document::BodyHistoryGraph& history) {
    const auto* active = history.find(history.active_body_id());
    if (!active || active->visible) return false;
    const auto context = history.visible_context();
    return std::ranges::find(context, active->scope.id) != context.end();
}

inline void filter_hidden_body_geometry(kernel::ViewerMesh& mesh,const document::PartDocument& part) {
    filter_surface_shell_datums(mesh,part);
    document::figure::hide_facets(mesh,part);
    if(std::ranges::none_of(part.body_history.bodies(),[](const auto& body){return !body.visible;}))return;
    const bool reveal_active = reveals_hidden_active_body(part.body_history);
    std::unordered_map<std::string,bool> hidden_owners;
    const auto hidden=[&](const auto& item) {
        const auto& owner=item.reference.owner_id;
        if(const auto found=hidden_owners.find(owner);found!=hidden_owners.end())return found->second;
        const auto* body=part.body_history.find(owner);
        if(!body)body=part.body_owner_for_object(owner);
        const bool value=body&&!body->visible&&
            !(reveal_active&&body->scope.id==part.body_history.active_body_id());
        hidden_owners.emplace(owner,value);return value;
    };
    std::erase_if(mesh.edges,hidden);std::erase_if(mesh.points,hidden);
    std::erase_if(mesh.axes,hidden);std::erase_if(mesh.dimensions,hidden);std::erase_if(mesh.constraint_markers,hidden);
    // Keep reference data available to explicit editing/inspection commands.
}
} // namespace zima::app
