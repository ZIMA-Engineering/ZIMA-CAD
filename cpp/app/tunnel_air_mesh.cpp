#include "tunnel_air_mesh.hpp"
#include "graded_volume_mesh.hpp"
#include <algorithm>
#include <cmath>

namespace zima::app {
flow::AirMesh mesh_tunnel(const flow::TunnelDomain& domain,const flow::TunnelSettings& s,
                          double fine,double coarse,const FemProgressCallback& progress) {
    const auto box=domain.box;
    const kernel::Vec3 lo{box.low.x+s.inlet_mm,box.low.y+s.vertical_mm,box.low.z+s.side_mm};
    const kernel::Vec3 hi{box.high.x-s.outlet_mm,box.high.y-s.vertical_mm,box.high.z-s.side_mm};
    if(!(fine>0.&&coarse>=fine&&std::isfinite(coarse)))throw std::invalid_argument("Invalid air mesh sizes");
    // Bound the requested work before entering Gmsh. Outside the near-body
    // envelope the target length grows with Euclidean distance.
    const auto cube=[](double x){return x*x*x;};
    const double envelope=(hi.x-lo.x)*(hi.y-lo.y)*(hi.z-lo.z);
    const double surface=(hi.x-lo.x)*(hi.y-lo.y)+(hi.x-lo.x)*(hi.z-lo.z)+(hi.z-lo.z)*(hi.y-lo.y);
    const double estimate=domain.air_mm3/cube(coarse)+envelope/cube(fine)+surface/(fine*fine);
    if(!(estimate>0.&&estimate<=85000.))throw std::length_error("Air mesh size budget exceeded");
    const auto target=[=](const kernel::Vec3& p) {
        const auto v=box.local(p);
        const auto x=std::max({lo.x-v.x,v.x-hi.x,0.});
        const auto y=std::max({lo.y-v.y,v.y-hi.y,0.});
        const auto z=std::max({lo.z-v.z,v.z-hi.z,0.});
        return std::min(coarse,fine+.38*std::sqrt(x*x+y*y+z*z));
    };
    auto mesh=graded_volume_mesh(flow::tunnel_air_shape(domain),fine,coarse,target,progress);
    if(mesh.tetrahedra.size()>700000)throw std::length_error("Too many air cells");
    flow::AirMesh out;
    out.nodes_mm=std::move(mesh.surface.vertices);
    out.cells.reserve(mesh.tetrahedra.size());
    for(const auto& t:mesh.tetrahedra)out.cells.push_back({t[0],t[1],t[2],t[3]});
    return out;
}
}
