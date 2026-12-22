#include <zima/flow/wind_tunnel.hpp>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <STEPControl_Reader.hxx>
#include <TopExp_Explorer.hxx>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {
using namespace zima;
void check(bool valid,const char* why) {
    if(!valid)throw std::runtime_error(why);
}
void near(double a,double b) {
    if(!(std::abs(a-b)<.00001))throw std::runtime_error(
        "Wrong distance or volume, expected "+std::to_string(b)+", got "+std::to_string(a));
}
kernel::BodyResult obstacle(const TopoDS_Shape& solid) {
    kernel::BodyResult body;
    std::ostringstream data;
    BRepTools::Write(solid,data);
    body.kernel_shape=data.str();
    body.physical_properties_current=false;
    body.solid_present=true;
    return body;
}
void reject(const kernel::BodyResult& body,flow::TunnelSettings s) {
    try {(void)flow::calculate_tunnel(body,1.,s);}
    catch(const std::exception&){return;}
    throw std::runtime_error("Accepted invalid domain");
}
}

int main() try {
    const auto block=BRepPrimAPI_MakeBox(2.,3.,5.).Shape();
    auto body=obstacle(block);
    body.kernel_placements.push_back({{12.,-8.,3.},{}});
    // Deliberately wrong preview. The exact calculation must ignore it.
    body.mesh.vertices={{0.,0.,0.},{1000.,1000.,1000.}};
    flow::TunnelSettings s{0.,0.,false,1.,2.,3.,4.};
    const auto approx=flow::preview_tunnel(body.mesh.vertices,10.,s);
    near(approx.high.x,10002.);
    const auto domain=flow::calculate_tunnel(body,10.,s);
    const auto& box=domain.box;
    near(box.low.x,119.);near(box.high.x,142.);
    near(box.low.y,-84.);near(box.high.y,-46.);
    near(box.low.z,27.);near(box.high.z,83.);
    near(domain.material_mm3,30000.);
    // The box conservatively includes the modelling tolerance on every face.
    check(std::abs(domain.air_mm3-(23.*38.*56.-30000.))<.02,"Scaled obstacle clearance");
    near(domain.air_mm3,box.volume_mm3()-30000.);
    const auto original=body.kernel_shape;
    for(bool reverse:{false,true}) {
        auto source=s;
        source.reverse=reverse;
        source.source_mm=kernel::Vec3{reverse?149.:112.,-70.,50.};
        const auto draft=flow::preview_tunnel(body.mesh.vertices,10.,source);
        const auto exact=flow::tunnel_envelope(body,10.,source);
        const auto actual=flow::calculate_tunnel(body,10.,source).box;
        for(auto b:{draft,exact,actual}) {
            near(b.inlet_center().x,source.source_mm->x);near(b.inlet_center().y,-70.);
            near(b.inlet_center().z,50.);
        }
        source.window=flow::TunnelInlet{"rectangle",*source.source_mm,{1.,0.,0.},{0.,1.,0.},80.,12.};
        const auto strip=flow::calculate_tunnel(body,10.,source);
        check(strip.box.clipped,"Strip must clip both sides");
        near(strip.material_mm3,20.*30.*12.);
        near(strip.air_mm3+strip.material_mm3,strip.box.volume_mm3());
        source.window->center_mm.z=500.;
        reject(body,source);
        source.window.reset();
        source.source_mm->x=130.;
        try { (void)flow::calculate_tunnel(body,10.,source);throw std::runtime_error("Inlet through obstacle"); }
        catch(const flow::InvalidSourcePlane&) {}
    }
    for(double angle:{-150.,0.,27.,90.,180.})for(double elevation:{-90.,-32.,0.,39.,90.})for(bool flip:{true,false}) {
        s.azimuth_deg=angle;s.elevation_deg=elevation;s.reverse=flip;
        const auto f=flow::preview_tunnel(body.mesh.vertices,10.,s);
        near(f.x.y*f.y.z-f.x.z*f.y.y,f.z.x);
        near(f.x.z*f.y.x-f.x.x*f.y.z,f.z.y);
        near(f.x.x*f.y.y-f.x.y*f.y.x,f.z.z);
        const auto p=f.world(f.local({-5.,7.,35.}));
        near(p.x,-5.);near(p.y,7.);near(p.z,35.);
    }
    s.azimuth_deg=22.;s.elevation_deg=-35.;s.reverse=true;
    const auto rotated=flow::calculate_tunnel(body,10.,s);
    const auto& f=rotated.box;
    for(double x:{120.,140.})for(double y:{-80.,-50.})for(double z:{30.,80.}) {
        const auto v=f.local({x,y,z});
        check(v.x-f.low.x>=1.-1.e-6&&f.high.x-v.x>=2.-1.e-6&&
              v.y-f.low.y>=4.-1.e-6&&f.high.y-v.y>=4.-1.e-6&&
              v.z-f.low.z>=3.-1.e-6&&f.high.z-v.z>=3.-1.e-6,"Clearance lost");
    }
    near(rotated.air_mm3+30000.,f.volume_mm3());
    // Centre of mass checks world orientation and translation after STEP serialization.
    std::istringstream input(flow::tunnel_step(rotated));
    STEPControl_Reader reader;
    check(reader.ReadStream("tunnel.step",input)==IFSelect_RetDone&&reader.TransferRoots()==1,"STEP import");
    TopExp_Explorer solids(reader.OneShape(),TopAbs_SOLID);
    check(solids.More(),"No STEP solid");
    GProp_GProps props;
    BRepGProp::VolumeProperties(solids.Current(),props);
    solids.Next();check(!solids.More(),"Trapped air in STEP");
    near(props.Mass(),rotated.air_mm3);
    const auto centre=f.world({.5*(f.low.x+f.high.x),.5*(f.low.y+f.high.y),.5*(f.low.z+f.high.z)});
    const auto expected=[&](double value,double obstacle) {
        return (value*f.volume_mm3()-30000.*obstacle)/rotated.air_mm3;
    };
    near(props.CentreOfMass().X(),expected(centre.x,130.));
    near(props.CentreOfMass().Y(),expected(centre.y,-65.));
    near(props.CentreOfMass().Z(),expected(centre.z,55.));
    check(original==body.kernel_shape&&body.kernel_placements.size()==1,"Source modified");
    reject({},s);
    const auto cavity=BRepPrimAPI_MakeBox(gp_Pnt(.5,.5,.5),1.,1.,1.).Shape();
    reject(obstacle(BRepAlgoAPI_Cut(block,cavity).Shape()),s);
    s.side_mm=0.;reject(body,s);
    s.side_mm=3.;s.azimuth_deg=std::numeric_limits<double>::quiet_NaN();reject(body,s);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 1;
}
