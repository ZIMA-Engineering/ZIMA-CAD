#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/fem_region_validation.hpp>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zima::kernel {
std::vector<TopoDS_Shape> cylindrical_calculated_mesh_region(
        const std::vector<TopoDS_Shape>& targets,Vec3 origin,Vec3 axis,
        double radius,double length,bool reversed) {
    if(targets.empty()||!std::isfinite(radius)||radius<=1e-9||
            !std::isfinite(length)||length<=1e-7)
        throw std::invalid_argument("Invalid cylindrical FEM region.");
    const gp_Pnt start(origin.x,origin.y,origin.z);
    const gp_Dir direction(axis.x,axis.y,axis.z);
    const auto travel=reversed?direction.Reversed():direction;
    // The cutter only supplies the two axial limits. The output is an exact
    // trimmed subset of each selected material face, including existing holes.
    const auto slab=BRepPrimAPI_MakeCylinder(gp_Ax2(start,travel),
        radius+std::max(1.,radius*.1),length).Shape();
    std::vector<TopoDS_Shape> result,seen;
    for(const auto& shape:targets)for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        const auto face=TopoDS::Face(it.Current());
        if(std::ranges::any_of(seen,[&](const auto& prior){return prior.IsSame(face);}))continue;
        seen.push_back(face);
        const BRepAdaptor_Surface support(face);
        if(support.GetType()!=GeomAbs_Cylinder)
            throw std::invalid_argument("Select coaxial cylindrical body faces.");
        const auto cylinder=support.Cylinder();
        if(!cylinder.Axis().Direction().IsParallel(direction,1e-9)||
                gp_Lin(cylinder.Axis()).Distance(start)>1e-7||
                std::abs(cylinder.Radius()-radius)>1e-7)
            throw std::invalid_argument("Select coaxial cylindrical body faces.");
        BRepAlgoAPI_Common common(face,slab);
        if(!common.IsDone())throw std::runtime_error("The cylindrical FEM region could not be calculated.");
        for(TopExp_Explorer clipped(common.Shape(),TopAbs_FACE);clipped.More();clipped.Next()) {
            GProp_GProps area;BRepGProp::SurfaceProperties(clipped.Current(),area);
            if(area.Mass()>1e-12)result.push_back(clipped.Current());
        }
    }
    if(result.empty())throw std::invalid_argument("The cylindrical region does not overlap the selected faces.");
    return result;
}
void validate_cylindrical_mesh_region(const BodyResult& source,const std::vector<FaceReference>& references,
        Vec3 origin,Vec3 axis,double radius,double length,bool reversed) {
    std::vector<CalculatedTopologyReference> refs;for(const auto& r:references)refs.emplace_back(r);
    const auto native=read_calculated_body_topology(source,refs);
    std::vector<TopoDS_Shape> faces;
    for(const auto& row:native.referenced_shapes)faces.insert(faces.end(),row.begin(),row.end());
    static_cast<void>(cylindrical_calculated_mesh_region(faces,origin,axis,radius,length,reversed));
}
}
