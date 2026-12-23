#pragma once
#include <cmath>
#include <numbers>
#include <zima/document/part_document.hpp>
#include <zima/kernel/dimension_layout.hpp>

namespace zima::app {
inline std::vector<kernel::ViewerDimension> mech_groove_view_dimensions(const document::HistoryContainer& owner) {
    using namespace kernel;
    const auto& p=owner.mech_groove;if(p.section.empty())return {};
    const auto section=sketcher::Sketch::from_serialized(p.section);
    const auto point=[&](double r,double z){return dimension_add(section.resolved_origin,
        dimension_add(dimension_scale(section.resolved_x_axis,r),dimension_scale(section.resolved_y_axis,z)));};
    const double radius=p.support_diameter/2,floor=radius+(p.internal?p.depth:-p.depth);
    std::vector<ViewerDimension> result;
    const auto linear=[&](const char* key,Vec3 a,Vec3 b,double value,Vec3 offset,bool driving) {
        ViewerDimension d{a,b,dimension_add(a,offset),dimension_add(b,offset),value,{owner.id,std::string("parameter:groove_")+key,{}}};
        d.plane_normal=section.resolved_normal;d.driving=driving;result.push_back(std::move(d));
    };
    if(document::is_relief(p.profile)) {
        using Profile=document::GrooveProfile;
        if(p.profile==Profile::ReliefE) {
            const double mouth=p.radius/std::tan(27.5*std::numbers::pi/180.);
            linear("width",point(mouth,-p.radius),point(mouth,p.radius),p.width,
                dimension_scale(section.resolved_x_axis,8),true);
            linear("depth",point(mouth,0),point(mouth-p.depth,0),p.depth,
                dimension_scale(section.resolved_y_axis,p.radius+8),true);
            const auto start=point(mouth,p.radius);
            linear("length",start,dimension_add(start,dimension_scale(section.resolved_normal,p.reverse?-p.length:p.length)),
                p.length,dimension_scale(section.resolved_x_axis,-p.depth-8),true);
            result.back().plane_normal=section.resolved_y_axis;
        } else {
            const double dir=p.reverse?-1.:1.;
            const double first=p.profile==Profile::ReliefD?-.5*p.width:0.;
            const double station=p.profile==Profile::ReliefD?0.:dir*(p.radius-p.shoulder);
            linear("width",point(radius,dir*first),point(radius,dir*(first+p.width)),p.width,
                dimension_scale(section.resolved_x_axis,8),true);
            const double z=p.profile==Profile::ReliefG?dir*p.radius:station;
            linear("depth",point(radius,z),point(floor,z),p.depth,
                dimension_scale(section.resolved_y_axis,dir*(p.width+8)),true);
            ViewerDimension d;d.reference={owner.id,"parameter:groove_radius",{}};d.kind=ViewerDimensionKind::Radius;
            d.witness_first=point(floor+(p.internal?-p.radius:p.radius),z);
            d.witness_second=point(floor,z);d.line_first=d.witness_first;d.line_second=d.witness_second;
            d.value=p.radius;d.plane_normal=section.resolved_normal;d.driving=true;
            d.label_position=dimension_add(d.witness_second,dimension_scale(section.resolved_y_axis,-dir*(p.width+8)));
            result.push_back(std::move(d));
        }
        return result;
    }
    linear("width",point(radius,-p.width/2),point(radius,p.width/2),p.width,
        dimension_scale(section.resolved_x_axis,8),p.profile==document::GrooveProfile::Rectangular);
    linear("depth",point(radius,0),point(floor,0),p.depth,
        dimension_scale(section.resolved_y_axis,p.width/2+8),p.catalogue.empty());
    if(p.profile==document::GrooveProfile::Circular) {
        ViewerDimension d;d.reference={owner.id,"parameter:groove_radius",{}};d.kind=ViewerDimensionKind::Radius;
        d.witness_first=point(radius+(p.internal?1.:-1.)*(p.depth-p.radius),0);
        d.witness_second=point(floor,0);d.line_first=d.witness_first;d.line_second=d.witness_second;
        d.value=p.radius;d.plane_normal=section.resolved_normal;d.driving=p.catalogue.empty();
        d.label_position=dimension_add(d.witness_second,dimension_scale(section.resolved_y_axis,-p.width/2-8));result.push_back(std::move(d));
    }
    return result;
}
}
