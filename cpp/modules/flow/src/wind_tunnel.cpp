#include <zima/flow/wind_tunnel.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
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
    return (high.x-low.x)*(high.y-low.y)*(high.z-low.z);
}

namespace {
TunnelBox frame(double mm,const TunnelSettings& s) {
    for(double v:{mm,s.inlet_mm,s.outlet_mm,s.vertical_mm,s.side_mm})
        if(!std::isfinite(v)||v<=0.)throw std::invalid_argument("Invalid tunnel clearance or length unit");
    if(!(std::abs(s.azimuth_deg)<=180.)||!(std::abs(s.elevation_deg)<=90.))
        throw std::invalid_argument("Invalid wind direction");
    const double a=s.azimuth_deg*std::numbers::pi/180.,b=s.elevation_deg*std::numbers::pi/180.;
    const double ca=std::cos(a),sa=std::sin(a),cb=std::cos(b),sb=std::sin(b),r=s.reverse?-1.:1.;
    return {{r*ca*cb,r*sa*cb,r*sb},{-sa,ca,0.},{-r*ca*sb,-r*sa*sb,r*cb},{},{}};
}
TunnelBox expand(TunnelBox box,const TunnelSettings& s) {
    box.low.x-=s.inlet_mm;box.high.x+=s.outlet_mm;
    box.low.y-=s.vertical_mm;box.high.y+=s.vertical_mm;
    box.low.z-=s.side_mm;box.high.z+=s.side_mm;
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
    for(const auto& v:vertices) {
        const auto p=box.local({mm*v.x,mm*v.y,mm*v.z});
        if(&v==vertices.data())box.low=box.high=p;
        box.low={std::min(box.low.x,p.x),std::min(box.low.y,p.y),std::min(box.low.z,p.z)};
        box.high={std::max(box.high.x,p.x),std::max(box.high.y,p.y),std::max(box.high.z,p.z)};
    }
    return expand(box,s);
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
    bounds.Get(l.x,l.y,l.z,h.x,h.y,h.z);
    box=expand(box,settings);
    const auto block=BRepPrimAPI_MakeBox(gp_Pnt(l.x,l.y,l.z),gp_Pnt(h.x,h.y,h.z)).Shape();
    BRepAlgoAPI_Cut cut(block,local);
    if(!cut.IsDone()||cut.HasErrors())throw std::runtime_error("Wind tunnel subtraction failed");
    TopExp_Explorer solids(cut.Shape(),TopAbs_SOLID);
    if(!solids.More())throw std::runtime_error("Empty air domain");
    const auto fluid=solids.Current();
    solids.Next();
    if(solids.More()||!BRepCheck_Analyzer(fluid).IsValid())
        throw std::runtime_error("Expected one connected air domain");
    const double air=volume(fluid),material=volume(local),total=box.volume_mm3();
    if(air>=total||std::abs(total-air-material)>std::max(1.e-10*total,1.e-6*material))
        throw std::runtime_error("Air volume mismatch: block "+std::to_string(total)+" fluid "+
                                 std::to_string(air)+" body "+std::to_string(material));
    auto shape=std::make_shared<TunnelShape>();
    shape->air=BRepBuilderAPI_Transform(fluid,to_local(box,1.).Inverted(),false).Shape();
    return {box,air,material,std::move(shape)};
} catch(const Standard_Failure& e) {
    throw std::runtime_error(e.GetMessageString());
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
