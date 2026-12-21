#pragma once
#include <zima/kernel/sheet_material.hpp>
#include <cmath>
#include <numbers>

namespace zima::kernel::transition_tab {
// A symmetric strip at the end of a cylinder. The across coordinate measures
// arc length on the reference layer, not a chord. Depth is radial at entry.
// This is a forming model. The transverse sections retain their reference
// lengths, but the longitudinal fibres away from the centre stretch.
struct Strip {
    double radius{},width{},height{},thickness{};
    // Unit axes of the selected circular edge at its station. Anchor lies
    // on the neutral layer. Rise points out of the parent end face.
    Vec3 anchor{},across{1,0,0},rise{0,0,1},outward{0,1,0};

    double mid_offset{}; // radial offset of the physical middle from the neutral layer
    void validate() const {
        using namespace sheet_material;
        for(auto x:{radius,width,height,thickness,mid_offset,anchor.x,anchor.y,anchor.z})
            if(!std::isfinite(x))throw std::invalid_argument("Non-finite transition tab parameter");
        if(!(width>0&&height>0&&thickness>0&&std::abs(mid_offset)<=thickness*.5+1e-10&&
                radius+mid_offset>thickness*.5&&width<radius*std::numbers::pi))
            throw std::invalid_argument("Invalid transition tab dimensions");
        for(auto axis:{across,rise,outward})
            if(!(std::abs(dot(axis,axis)-1.)<1e-10))throw std::invalid_argument("Invalid transition tab axis");
        if(std::max({std::abs(dot(across,rise)),std::abs(dot(across,outward)),std::abs(dot(rise,outward))})>1e-10)
            throw std::invalid_argument("Invalid transition tab frame");
    }
    // Quintic end conditions give zero first and second axial derivatives
    // of curvature at both boundaries. Evaluate near the flat end without
    // subtracting nearly equal numbers.
    double curvature(double z) const {
        if(z<=0)return 1/radius;
        if(z>=height)return 0;
        const double t=(height-z)/height;
        return t*t*t*(10.+t*(-15.+6.*t))/radius;
    }
    Vec3 point(double s,double z,double depth,bool flat=false) const {
        using namespace sheet_material;
        const double k=flat?0.:curvature(z);
        depth+=mid_offset;
        double x=s,y=depth;
        if(k!=0) {
            const double a=k*s,half=std::sin(.5*a);
            x=(1.+k*depth)*(std::sin(a)/k);
            y=depth*std::cos(a)-2.*half*(half/k);
        }
        return add(anchor,add(mul(rise,z),add(mul(across,x),mul(outward,y))));
    }
    // Inverse material map. Rationalize the difference of radii at the
    // straight end to retain depth at arbitrarily small nonzero curvature.
    Vec3 coordinates(Vec3 p,bool flat=false) const {
        using namespace sheet_material;
        const auto d=sub(p,anchor);
        const double x=dot(d,across),y=dot(d,outward),z=dot(d,rise),k=flat?0.:curvature(z);
        if(k==0.)return {x,z,y-mid_offset};
        const double r=std::hypot(k*x,1.+k*y);
        return {std::atan2(k*x,1.+k*y)/k,z,(2.*y+k*(x*x+y*y))/(1.+r)-mid_offset};
    }
};

// Map a bounded interval of the cylinder's existing material coordinates.
// The caller supplies the surviving rim limits, measured along the neutral
// layer. Never allow the strip to cross the seam or a trimmed end.
inline Strip at_rim(const SheetMaterialDefinition& source,double lower,double upper,
        double station,double axial_end,bool positive_end,double width,double height) {
    using namespace sheet_material;
    if(source.kind!=SheetMaterialDefinition::Kind::Cylinder||!(source.neutral_radius>0.)||
        std::abs(source.thickness_sign)!=1.||!std::isfinite(source.angle)||
        !(lower>=0.&&upper<=source.neutral_radius*source.angle+1e-9&&
          station-width*.5>=lower-1e-9&&station+width*.5<=upper+1e-9))
        throw std::invalid_argument("Transition tab exceeds the available circular rim");
    const double depth=source.neutral_radius-source.radius;
    const Coordinate centre{axial_end,station,depth,false};
    const auto axes=basis(source,centre);
    Strip result{source.neutral_radius,width,height,source.thickness,point(source,centre),
        axes[1],mul(axes[0],positive_end?1.:-1.),axes[2],.5*source.thickness_sign*source.thickness-depth};
    result.validate();
    return result;
}

// Exact circular sections, never polylines from the display mesh. The terminal
// profile uses an actual line on each skin, available to downstream commands.
inline Sweep3DRequest solid(const Strip& strip,bool flat=false,double tolerance=1e-6) {
    strip.validate();
    if(!(std::isfinite(tolerance)&&tolerance>0.))throw std::invalid_argument("Invalid transition tolerance");
    Sweep3DRequest request;
    request.linear_tolerance=tolerance;
    request.separate_segments=false;
    request.smooth_loft=true;
    const int intervals=flat?1:16;
    using Profile=ExtrusionRequest;
    for(int i=0;i<=intervals;++i) {
        const double z=strip.height*i/intervals;
        const auto center=strip.point(0,z,0,flat);
        const std::string id=i==0?"tab:inlet":i==intervals?"tab:outlet":"tab:interior";
        if(i>0)request.path_segments.push_back({"tab:span",request.path_points.back(),center});
        request.path_points.push_back(center);request.path_point_ids.push_back(id);
        if(i>0&&i<intervals)request.canonical_station_ids.insert(id);
        Sweep3DRequest::Section section;
        section.point_index=i;section.point_id=id;section.profile_id="tab:section";
        section.profile_normal=strip.rise;
        auto& profile=section.profile;
        profile.region_id="tab:material";profile.outer_boundary_id="tab:boundary";
        profile.outer_edge_source_ids={"tab:outer:from:width","tab:thickness:from:right",
                                       "tab:inner:from:width","tab:thickness:from:left"};
        profile.outer_vertex_source_ids={"tab:left:outer","tab:right:outer","tab:right:inner","tab:left:inner"};
        const auto point=[&](int side,int layer){return strip.point(side*strip.width*.5,z,layer*strip.thickness*.5,flat);};
        Profile::CurvedProfile wire;
        for(int layer:{1,-1}) {
            const auto start=point(-layer,layer),end=point(layer,layer);
            if(flat||i==intervals)wire.curves.emplace_back(Profile::LineCurve{start,end});
            else wire.curves.emplace_back(Profile::ArcCurve{start,point(0,layer),end});
            wire.curves.emplace_back(Profile::LineCurve{end,point(layer,-layer)});
        }
        profile.outer_profile=std::move(wire);
        request.sections.push_back(std::move(section));
    }
    return request;
}
}
