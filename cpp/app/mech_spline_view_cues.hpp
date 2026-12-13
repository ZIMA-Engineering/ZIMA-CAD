#pragma once
#include "feature_view_cues.hpp"
#include <zima/document/spline_catalog.hpp>
#include <zima/workspace/mech_spline_operations.hpp>

namespace zima::app {
inline kernel::ViewerMesh mech_spline_view_dimensions(const workspace::MechSplineDraft& draft) {
    auto owner=draft.cut;owner.id=draft.parent.id;
    auto display=workspace_detail::feature_view_cues(owner,draft.section).dimensions;
    const auto& p=draft.parent.mech_spline;const auto& s=draft.section;
    const auto point=[&](double x,double y){return kernel::dimension_add(s.resolved_origin,
        kernel::dimension_add(kernel::dimension_scale(s.resolved_x_axis,x),kernel::dimension_scale(s.resolved_y_axis,y)));};
    const auto linear=[&](const char* key,double first,double last,double value,double offset,bool driving) {
        kernel::ViewerDimension d{point(0,first),point(0,last),point(offset,first),point(offset,last),value,
            {owner.id,std::string("parameter:spline_")+key,{}}};
        d.plane_normal=s.resolved_normal;d.driving=driving;d.measurement_direction=s.resolved_y_axis;
        display.dimensions.push_back(std::move(d));
    };
    linear("minor",-p.minor_diameter/2,p.minor_diameter/2,p.minor_diameter,-p.major_diameter/2-6,document::custom_spline(p.catalogue));
    linear("major",-p.major_diameter/2,p.major_diameter/2,p.major_diameter,-p.major_diameter/2-12,document::custom_spline(p.catalogue));
    if(!p.internal) {
        linear("offset",p.major_diameter/2,p.major_diameter/2+p.tool_offset,p.tool_offset,p.tooth_width+3,true);
        // Keep the zero-length annotation selectable, clear of coincident witnesses.
        display.dimensions.back().label_position=point(p.tooth_width+6,p.major_diameter/2+p.tool_offset/2+3);
    }
    if(std::ranges::any_of(owner.feature.sides,[](const auto& side){return side.operation==document::FeatureSideOperation::Revolution;})) {
        const auto floor=p.internal?p.major_diameter/2:p.minor_diameter/2;
        linear("cutter",floor,floor+(p.internal?-p.cutter_radius:p.cutter_radius),p.cutter_radius,p.tooth_width+6,true);
    }
    return display;
}
}
