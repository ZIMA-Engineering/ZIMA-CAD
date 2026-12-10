#pragma once
#include <zima/document/part_document.hpp>

namespace zima::document {
namespace placement_reference_visit_detail {
template<class Object,class Visit> void construction(Object& object,const Visit& visit) {
    for(auto& reference:object.references)visit(reference);
    for(auto& end:object.axis_ends)if(end.up_to)visit(end.target);
    for(auto& child:object.curve_points)construction(child,visit);
}
template<class Body,class Visit> void body(Body& value,const Visit& visit) {
    for(auto& reference:value.scope.placement.references)visit(reference);
    if(value.fem)for(auto& condition:value.fem->conditions)
        for(auto& reference:condition.placement.references)visit(reference);
    if(value.render)for(auto& object:value.render->objects)
        for(auto& reference:object.placement.references)visit(reference);
    if(value.cam)for(auto& reference:value.cam->work_frame.references)visit(reference);
}
template<class Feature,class Visit> void feature(Feature& value,const Visit& visit) {
    for(auto& reference:value.placement.references)visit(reference);
    if(value.feature_kind==FeatureKind::Feature)
        for(auto& side:value.feature.sides)if(side.rotation_axis)visit(side.rotation_axis->reference);
    if(value.feature_kind==FeatureKind::Sweep3D)construction(value.sweep3d.path,visit);
    const auto boundary=[&](auto& item) {
        if(item.curve)construction(*item.curve,visit);
        if(item.sketch_feature)feature(*item.sketch_feature,visit);
    };
    if(value.feature_kind==FeatureKind::GeneralSurface)
        for(auto& item:value.general_surface.boundaries)boundary(item);
    if(value.feature_kind==FeatureKind::Loft)
        for(auto& item:value.loft.sketches)boundary(item);
}
template<class Part,class Visit> void definitions(Part& part,const Visit& visit) {
    for(auto& object:part.constructions)construction(object,visit);
    for(auto& value:part.history)feature(value,visit);
    for(auto& section:part.sections)
        for(auto& reference:section.placement.references)visit(reference);
}
}
// Include suppressed definitions: their dependencies remain authored and may
// become active again. Calculated CAM snapshots are results, not input edges.
template<class Visit> void visit_part_placement_references(const PartDocument& part,const Visit& visit) {
    placement_reference_visit_detail::definitions(part,visit);
    for(const auto& body:part.body_history.bodies())placement_reference_visit_detail::body(body,visit);
}
template<class Visit> void edit_part_external_placement_references(PartDocument& part,const Visit& visit) {
    const auto external=[&](auto& reference){if(reference.external_source)visit(reference);};
    placement_reference_visit_detail::definitions(part,external);
    // BodyHistoryGraph owns validation and publication of its editable values.
    // Update only Bodies containing a binding; no local Body is copied here.
    std::vector<std::string> bodies;
    for(const auto& body:part.body_history.bodies()) {
        bool found=false;
        placement_reference_visit_detail::body(body,[&](const auto& reference){found|=reference.external_source.has_value();});
        if(found)bodies.push_back(body.scope.id);
    }
    for(const auto& id:bodies) {
        auto body=*part.body_history.find(id);
        placement_reference_visit_detail::body(body,external);
        part.body_history.update_body(std::move(body));
    }
}
} // namespace zima::document
