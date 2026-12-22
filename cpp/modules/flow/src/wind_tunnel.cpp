#include <zima/flow/wind_tunnel.hpp>
#include <zima/flow/volume_flow.hpp>
#include <zima/flow/finite_wing.hpp>
#include <zima/flow/sketch_airfoil.hpp>
#include <zima/kernel/planar_profile.hpp>
#include <BRepAdaptor_Surface.hxx>
#include <TopoDS.hxx>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TopoDS_Solid.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <STEPControl_Writer.hxx>
#include <TopExp_Explorer.hxx>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>
#include <stdexcept>

namespace zima::flow {
struct TunnelShape { TopoDS_Shape air; };

const TopoDS_Shape& tunnel_air_shape(const TunnelDomain& domain) {
    if(!domain.shape)throw std::invalid_argument("Missing air domain");
    return domain.shape->air;
}

Vec3 TunnelBox::local(Vec3 p) const {
    const auto dot=[p](Vec3 a){return a.x*p.x+a.y*p.y+a.z*p.z;};
    return {dot(x),dot(y),dot(z)};
}
Vec3 TunnelBox::world(Vec3 p) const {
    return {x.x*p.x+y.x*p.y+z.x*p.z,x.y*p.x+y.y*p.y+z.y*p.z,x.z*p.x+y.z*p.y+z.z*p.z};
}
double TunnelBox::volume_mm3() const {
    return (high.x-low.x)*(high.y-low.y)*(high.z-low.z)*(circular?std::numbers::pi/4.:1.);
}

TunnelInlet tunnel_inlet(const kernel::ProjectionRequest& request,double mm) {
    using Profile=kernel::ExtrusionRequest;
    if(request.profiles.size()!=1||!(mm>0.))throw std::invalid_argument("Expected one tunnel profile");
    const auto& p=request.profiles.front();
    if(!p.inner_profiles.empty()||!p.additional_profile_regions.empty()||p.wall)
        throw std::invalid_argument("Expected one filled profile");
    const auto vec=[](Vec3 v){return gp_Vec(v.x,v.y,v.z);};
    const auto point=[](gp_Vec v){return Vec3{v.X(),v.Y(),v.Z()};};
    const auto normal=vec(request.sketch_normal).Normalized();
    TunnelInlet inlet{request.sketch_id,{},point(normal)};
    if(const auto* circle=std::get_if<Profile::CircleProfile>(&p.outer_profile)) {
        inlet.circular=true;
        inlet.center_mm=point(vec(circle->center)*mm);
        inlet.height_mm=inlet.width_mm=2.*mm*circle->radius;
        const auto axis=std::abs(normal.Z())<.99?gp_Vec(0,0,1):gp_Vec(1,0,0);
        inlet.up=point(axis.Crossed(normal).Normalized());
        return inlet;
    }
    std::vector<Vec3> corners;
    if(const auto* loop=std::get_if<Profile::PolygonProfile>(&p.outer_profile))corners=loop->vertices;
    if(const auto* loop=std::get_if<Profile::CurvedProfile>(&p.outer_profile)) {
        for(const auto& edge:loop->curves) {
            const auto* line=std::get_if<Profile::LineCurve>(&edge);
            if(!line)throw std::invalid_argument("Expected a rectangle");
            if(corners.empty())corners.push_back(line->start);
            if((vec(corners.back())-vec(line->start)).Magnitude()*mm>1.e-7)
                throw std::invalid_argument("Open profile");
            corners.push_back(line->end);
        }
    }
    if(corners.size()==5&&(vec(corners.front())-vec(corners.back())).Magnitude()*mm<=1.e-7)corners.pop_back();
    if(corners.size()!=4)throw std::invalid_argument("Expected four corners");
    const auto a=vec(corners[0]),b=vec(corners[1]),c=vec(corners[2]),d=vec(corners[3]);
    auto u=(b-a)*mm,v=(d-a)*mm;
    if(u.Magnitude()<=1.e-7||v.Magnitude()<=1.e-7||(a+c-b-d).Magnitude()*mm>1.e-7||
       std::abs(u.Normalized().Dot(v.Normalized()))>1.e-9||
       std::abs(normal.Dot(u))>1.e-7||std::abs(normal.Dot(v))>1.e-7)
        throw std::invalid_argument("Not a rectangle in the inlet plane");
    // Prefer a vertical Y axis, independently of the first edge or winding.
    if(std::abs(v.Normalized().Y())>std::abs(u.Normalized().Y()))std::swap(u,v);
    if(u.Y()<0.)u.Reverse();
    inlet.up=point(u.Normalized());
    inlet.center_mm=point((a+c)*(.5*mm));
    inlet.height_mm=u.Magnitude();inlet.width_mm=v.Magnitude();
    return inlet;
}

namespace {
TunnelBox frame(double mm,const TunnelSettings& s) {
    if(s.inlet) {
        const auto& i=*s.inlet;
        const gp_Vec x=gp_Vec(i.normal.x,i.normal.y,i.normal.z)*(s.reverse?-1.:1.);
        const gp_Vec y(i.up.x,i.up.y,i.up.z);
        const auto z=x.Crossed(y);
        if(!(mm>0.&&s.length_mm>0.&&i.height_mm>0.&&i.width_mm>0.&&
             std::abs(x.Magnitude()-1.)<1.e-9&&std::abs(y.Magnitude()-1.)<1.e-9&&
             std::abs(x.Dot(y))<1.e-9&&(!i.circular||i.height_mm==i.width_mm)))
            throw std::invalid_argument("Invalid sketch tunnel");
        TunnelBox box{{x.X(),x.Y(),x.Z()},i.up,{z.X(),z.Y(),z.Z()},{},{},i.circular};
        const auto p=box.local(i.center_mm);
        box.low={p.x,p.y-.5*i.height_mm,p.z-.5*i.width_mm};
        box.high={p.x+s.length_mm,p.y+.5*i.height_mm,p.z+.5*i.width_mm};
        if(!std::isfinite(box.volume_mm3())||!(box.volume_mm3()>0.))throw std::invalid_argument("Invalid tunnel dimensions");
        return box;
    }
    for(double v:{mm,s.inlet_mm,s.outlet_mm,s.vertical_mm,s.side_mm})
        if(!std::isfinite(v)||v<=0.)throw std::invalid_argument("Invalid tunnel clearance or length unit");
    if(s.window||s.orientation) {
        if(s.window&&(s.window->circular||!(s.window->height_mm>0.&&s.window->width_mm>0.)))
            throw std::invalid_argument("Expected a rectangular study window");
        const auto [normal,up]=s.window?std::array{s.window->normal,s.window->up}:*s.orientation;
        const gp_Vec x=gp_Vec(normal.x,normal.y,normal.z)*(s.reverse?-1.:1.),y(up.x,up.y,up.z);
        const auto point=[](gp_Vec v){return Vec3{v.X(),v.Y(),v.Z()};};
        if(!(std::abs(x.Magnitude()-1.)<1.e-9&&std::abs(y.Magnitude()-1.)<1.e-9&&std::abs(x.Dot(y))<1.e-9))
            throw std::invalid_argument("Invalid wind direction");
        return {point(x),up,point(x.Crossed(y)),{},{}};
    }
    if(!(std::abs(s.azimuth_deg)<=180.)||!(std::abs(s.elevation_deg)<=90.))
        throw std::invalid_argument("Invalid wind direction");
    const double a=s.azimuth_deg*std::numbers::pi/180.,b=s.elevation_deg*std::numbers::pi/180.;
    const double ca=std::cos(a),sa=std::sin(a),cb=std::cos(b),sb=std::sin(b),r=s.reverse?-1.:1.;
    return {{r*ca*cb,r*sa*cb,r*sb},{-sa,ca,0.},{-r*ca*sb,-r*sa*sb,r*cb},{},{}};
}
TunnelBox expand(TunnelBox box,const TunnelSettings& s) {
    if(s.window||s.source_mm) {
        const auto centre=box.local(s.window?s.window->center_mm:*s.source_mm);
        const double half_y=s.window?.5*s.window->height_mm:
            std::max(box.high.y-centre.y,centre.y-box.low.y)+s.vertical_mm;
        const double half_z=s.window?.5*s.window->width_mm:
            std::max(box.high.z-centre.z,centre.z-box.low.z)+s.side_mm;
        // Keep a misplaced draft visible at its actual position for repair.
        box.low={centre.x,centre.y-half_y,centre.z-half_z};
        box.high={std::max(box.high.x,centre.x)+s.outlet_mm,centre.y+half_y,centre.z+half_z};
    } else {
        box.low.x-=s.inlet_mm;box.high.x+=s.outlet_mm;
        box.low.y-=s.vertical_mm;box.high.y+=s.vertical_mm;
        box.low.z-=s.side_mm;box.high.z+=s.side_mm;
    }
    if(!(box.volume_mm3()>0.)||!std::isfinite(box.volume_mm3()))
        throw std::invalid_argument("Invalid tunnel bounds");
    return box;
}
double volume(const TopoDS_Shape& solid) {
    GProp_GProps props;
    // Integrate over the individual spline spans, as in the CAD mass properties.
    // A single adaptive pass can miss the leading edge and lose percent-level volume.
    const auto error=BRepGProp::VolumePropertiesGK(solid,props,1.e-12,false,true);
    if(!std::isfinite(error)||error<0.)throw std::runtime_error("Air volume integration failed");
    const double v=props.Mass();
    if(!(v>0.)||!std::isfinite(v))throw std::runtime_error("Invalid enclosed volume");
    return v;
}
gp_Trsf to_local(const TunnelBox& f,double mm) {
    gp_Trsf transform;
    transform.SetValues(mm*f.x.x,mm*f.x.y,mm*f.x.z,0.,
                        mm*f.y.x,mm*f.y.y,mm*f.y.z,0.,
                        mm*f.z.x,mm*f.z.y,mm*f.z.z,0.);
    return transform;
}
}

TunnelBox preview_tunnel(std::span<const Vec3> vertices,double mm,const TunnelSettings& s) {
    if(vertices.empty())throw std::invalid_argument("No preview geometry");
    auto box=frame(mm,s);
    if(s.inlet)return box;
    for(const auto& v:vertices) {
        const auto p=box.local({mm*v.x,mm*v.y,mm*v.z});
        if(&v==vertices.data())box.low=box.high=p;
        box.low={std::min(box.low.x,p.x),std::min(box.low.y,p.y),std::min(box.low.z,p.z)};
        box.high={std::max(box.high.x,p.x),std::max(box.high.y,p.y),std::max(box.high.z,p.z)};
    }
    return expand(box,s);
}

TunnelBox tunnel_envelope(const kernel::BodyResult& body,double mm,const TunnelSettings& s) try {
    auto box=frame(mm,s);
    if(s.inlet)return box;
    const auto local=BRepBuilderAPI_Transform(read_calculated_body_shape(body),to_local(box,mm),true).Shape();
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(local,bounds,false,true);
    if(bounds.IsVoid()||bounds.IsOpen())throw std::runtime_error("Unbounded obstacle");
    auto& l=box.low;auto& h=box.high;
    bounds.Get(l.x,l.y,l.z,h.x,h.y,h.z);
    return expand(box,s);
} catch(const Standard_Failure& e) {
    throw std::runtime_error(e.GetMessageString());
}

TunnelDomain calculate_tunnel(const kernel::BodyResult& body,double mm,const TunnelSettings& settings) try {
    auto box=frame(mm,settings);
    if(!body.has_solid()||!body.calculation_errors.empty()||body.invalid_imported_geometry)
        throw std::invalid_argument("No valid solid");
    // Make a private copy. The displayed mesh does not define the air/material boundary.
    const auto local=BRepBuilderAPI_Transform(read_calculated_body_shape(body),to_local(box,mm),true).Shape();
    if(!TopExp_Explorer(local,TopAbs_SOLID).More()||!BRepCheck_Analyzer(local).IsValid())
        throw std::invalid_argument("Invalid wind tunnel obstacle");
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(local,bounds,false,true);
    if(bounds.IsVoid()||bounds.IsOpen())throw std::runtime_error("Unbounded obstacle");
    auto& l=box.low;
    auto& h=box.high;
    Vec3 lo,hi;
    bounds.Get(lo.x,lo.y,lo.z,hi.x,hi.y,hi.z);
    if(!settings.inlet) {
        l=lo;h=hi;
        box=expand(box,settings);
        if((settings.source_mm||settings.window)&&l.x>=lo.x-Precision::Confusion())
            throw InvalidSourcePlane();
    }
    const auto block=box.circular?
        BRepPrimAPI_MakeCylinder(gp_Ax2({l.x,.5*(l.y+h.y),.5*(l.z+h.z)},gp::DX()),.5*(h.y-l.y),h.x-l.x).Shape():
        BRepPrimAPI_MakeBox(gp_Pnt(l.x,l.y,l.z),gp_Pnt(h.x,h.y,h.z)).Shape();
    if(settings.inlet) {
        // Keep inlet, outlet and walls disjoint from the obstacle, even at tangency.
        TopExp_Explorer shell(block,TopAbs_SHELL);
        if(!shell.More())throw std::runtime_error("Missing tunnel boundary");
        BRepExtrema_DistShapeShape gap(shell.Current(),local);
        if(!gap.IsDone()||gap.Value()<=Precision::Confusion())throw std::invalid_argument("Obstacle touches tunnel");
    }
    double material=volume(local);
    if(settings.window&&(lo.y<=l.y||hi.y>=h.y||lo.z<=l.z||hi.z>=h.z)) {
        // Keep the CAD source intact. Compute the material in the window
        // independently of the air subtraction and bound only this part for meshing.
        BRepAlgoAPI_Common common(block,local);
        if(!common.IsDone()||common.HasErrors()||!TopExp_Explorer(common.Shape(),TopAbs_SOLID).More())
            throw std::invalid_argument("Empty study window");
        material=volume(common.Shape());
        Bnd_Box clipped;
        BRepBndLib::AddOptimal(common.Shape(),clipped,false,true);
        clipped.Get(lo.x,lo.y,lo.z,hi.x,hi.y,hi.z);
        box.clipped=true;
    }
    BRepAlgoAPI_Cut cut(block,local);
    if(!cut.IsDone()||cut.HasErrors())throw std::runtime_error("Wind tunnel subtraction failed");
    TopExp_Explorer solids(cut.Shape(),TopAbs_SOLID);
    if(!solids.More())throw std::runtime_error("Empty air domain");
    const auto fluid=solids.Current();
    solids.Next();
    if(solids.More()||!BRepCheck_Analyzer(fluid).IsValid())
        throw std::runtime_error("Expected one connected air domain");
    const double air=volume(fluid),total=box.volume_mm3();
    if(air>=total||std::abs(total-air-material)>std::max(1.e-10*total,1.e-6*material))
        throw std::runtime_error("Air volume mismatch: block "+std::to_string(total)+" fluid "+
                                 std::to_string(air)+" body "+std::to_string(material));
    auto shape=std::make_shared<TunnelShape>();
    shape->air=BRepBuilderAPI_Transform(fluid,to_local(box,1.).Inverted(),false).Shape();
    return {box,air,material,std::move(shape),lo,hi};
} catch(const Standard_Failure& e) {
    throw std::runtime_error(e.GetMessageString());
}

WingWake wing_wake(const kernel::BodyResult& body,double mm,const TunnelSettings& settings) try {
    const auto stream=frame(mm,settings).x;
    const auto alpha=std::atan2(stream.y,stream.x)*180./std::numbers::pi;
    if(std::abs(stream.z)>1.e-10||!(std::abs(alpha)<=15.)||
       !(mm>0.)||!body.has_solid()||body.invalid_imported_geometry||!body.calculation_errors.empty())
        throw std::invalid_argument("Unsupported wing or flow direction");
    const auto solid=read_calculated_body_shape(body);
    TopExp_Explorer solids(solid,TopAbs_SOLID);
    if(!solids.More())throw std::invalid_argument("Missing wing solid");
    solids.Next();
    if(solids.More())throw std::invalid_argument("Multiple solids");
    // A middle section alone cannot rule out taper, twist or partial cuts.
    // Require two planar tips and exact spanwise generators everywhere else.
    double lo=0.,hi=0.;
    unsigned ends=0;
    for(TopExp_Explorer faces(solid,TopAbs_FACE);faces.More();faces.Next()) {
        const auto face=TopoDS::Face(faces.Current());
        const BRepAdaptor_Surface surface(face);
        if(surface.GetType()==GeomAbs_SurfaceOfExtrusion&&surface.Direction().IsParallel(gp::DZ(),1.e-9))continue;
        if(surface.GetType()==GeomAbs_Cylinder&&surface.Cylinder().Axis().Direction().IsParallel(gp::DZ(),1.e-9))continue;
        if(surface.GetType()!=GeomAbs_Plane)throw std::invalid_argument("Non-prismatic wing surface "+std::to_string(int(surface.GetType())));
        const auto plane=surface.Plane();
        if(plane.Axis().Direction().IsNormal(gp::DZ(),1.e-9))continue;
        if(!plane.Axis().Direction().IsParallel(gp::DZ(),1.e-9))throw std::invalid_argument("Oblique wing face");
        const double z=plane.Location().Z();
        if(!ends||z<lo)lo=z;
        if(!ends||z>hi)hi=z;
        ++ends;
    }
    if(ends!=2||!(hi>lo))throw std::invalid_argument("Expected two wing tip planes");
    const auto profile=section_airfoil(kernel::planar_profile(body,{0,0,(lo+hi)*.5},
            {1,0,0},{0,1,0},{0,0,1}),mm);
    const auto span=(hi-lo)*mm;
    if(span<2.*profile.chord_m*1000.)throw std::invalid_argument("Wing aspect ratio below two");
    const FiniteWing wing(PanelFlow(profile),span*.001,Planform::Rectangular,alpha);
    WingWake wake;
    const auto [x,y]=profile.leading_edge_mm;
    const auto chord=1000.*profile.chord_m;
    const auto centre=.5*(lo+hi)*mm;
    const auto camber=.5*(profile.height(.25,true)+profile.height(.25,false));
    wake.quarter_mm={x+.25*chord,y+camber*chord,centre};
    wake.tail_mm={x+chord,y,centre};
    wake.span_mm=span;wake.area_m2=wing.area_m2();wake.cl=wing.lift_coefficient();
    constexpr int strips=48;
    const auto edge=[&](int i){return wing.span_m()*(double(i)/strips-.5);};
    for(int i=0;i<strips;++i)
        wake.gamma_mm.push_back(1000.*wing.mean_circulation(edge(i),edge(i+1)));
    return wake;
} catch(const Standard_Failure& e) {
    throw std::invalid_argument(e.GetMessageString());
}

std::string tunnel_step(const TunnelDomain& domain) try {
    if(!domain.shape)throw std::invalid_argument("Missing air domain");
    STEPControl_Writer writer;
    std::ostringstream stream;
    if(writer.Transfer(domain.shape->air,STEPControl_AsIs)!=IFSelect_RetDone||
       writer.WriteStream(stream)!=IFSelect_RetDone||!stream)
        throw std::runtime_error("Cannot export wind tunnel");
    return std::move(stream).str();
} catch(const Standard_Failure& e) {
    throw std::runtime_error(e.GetMessageString());
}
}
