#pragma once
#include "../modules/kernel_occt/src/rectangular_spline_spans.hpp"
#include <BRepGProp_Face.hxx>
#include <BRepGProp_Domain.hxx>
#include <BRepGProp_Vinert.hxx>
#include <BRepGProp_VinertGK.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Edge.hxx>
#include <BRepGProp.hxx>

#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include <TopExp_Explorer.hxx>
#include <GProp_GProps.hxx>

// Integrate the exact trimmed BRep with OCCT. A constant-parameter trim
// need not expose knot breaks of the underlying offset surface to GK.
// Build temporary integration faces only for a complete rectangular domain.
namespace zima::test {
struct FormIntegral {
    GProp_GProps properties,tensor;
    double error=0,tensor_error=0;
};
inline FormIntegral form_integral(const TopoDS_Shape& solid) {
    // Use the original solid's common integration origin. Subdivision adds
    // artificial vertices which would otherwise shift that origin.
    gp_XYZ sum(0,0,0);size_t n=0;
    for(TopExp_Explorer it(solid,TopAbs_VERTEX);it.More();it.Next(),++n)
        sum+=BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).XYZ();
    if(!n)throw std::runtime_error("Missing FORM vertices");
    const gp_Pnt origin(sum/double(n));
    FormIntegral result{GProp_GProps(origin),GProp_GProps(origin)};
    const auto integrate=[&](const TopoDS_Face& domain,bool offset=false) {
        BRepGProp_Face face(domain,true);BRepGProp_Domain trim(domain);
        BRepGProp_VinertGK gk;gk.SetLocation(origin);
        const auto error=gk.Perform(face,trim,1e-12,offset,offset);
        if(!std::isfinite(error)||error<0)throw std::runtime_error("FORM GK did not converge");
        result.error=std::max(result.error,error);result.properties.Add(gk);
        if(offset) {
            result.tensor.Add(gk);result.tensor_error=std::max(result.tensor_error,error);
        } else {
            BRepGProp_Face f(domain);BRepGProp_Domain t(domain);
            BRepGProp_Vinert gauss;gauss.SetLocation(origin);
            const auto e=gauss.Perform(f,t,1e-12);
            if(!std::isfinite(e)||e<0)throw std::runtime_error("FORM tensor did not converge");
            result.tensor_error=std::max(result.tensor_error,e);result.tensor.Add(gauss);
        }
    };
    for(TopExp_Explorer it(solid,TopAbs_FACE);it.More();it.Next()) {
        const auto face=TopoDS::Face(it.Current());
        const auto spans=kernel::rectangular_spline_spans(face);
        if(spans.empty())integrate(face);
        else for(const auto& patch:spans)
            integrate(patch,BRepAdaptor_Surface(face).GetType()==GeomAbs_OffsetSurface);
    }
    return result;
}
}
