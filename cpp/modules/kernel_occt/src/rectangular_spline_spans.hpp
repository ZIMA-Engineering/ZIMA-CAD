#pragma once
#include <BRepAdaptor_Curve2d.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_OffsetSurface.hxx>
#include <Precision.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <algorithm>
#include <cmath>
#include <vector>

namespace zima::kernel {
// OCCT's GK span option splits U, but its outer integral follows the knots of
// the trimming pcurve. A straight isoparametric trim has no internal knots and
// can alias alternating straight/curved V spans (rounded-base helical tubes).
// Subdivide only certified rectangular domains for analysis, on their exact
// surface. These temporary faces never enter the Body or reference topology.
inline std::vector<TopoDS_Face> rectangular_spline_spans(const TopoDS_Face& face) {
    BRepAdaptor_Surface surface(face);
    // An offset retains its basis parameters and knot breaks. Use those
    // breaks for integration, while evaluating the actual offset surface.
    const auto authored=BRep_Tool::Surface(face);
    auto basis=authored;
    while(const auto offset=occ::down_cast<Geom_OffsetSurface>(basis))basis=offset->BasisSurface();
    const auto spline=occ::down_cast<Geom_BSplineSurface>(basis);
    if(spline.IsNull())return {};
    const bool offset_basis=authored!=basis;
    if(spline->NbVKnots()<3&&(!offset_basis||spline->NbUKnots()<3))return {};
    const double u0=surface.FirstUParameter(),u1=surface.LastUParameter();
    const double v0=surface.FirstVParameter(),v1=surface.LastVParameter();
    const double eps=1e-10*std::max({1.,std::abs(u0),std::abs(u1),std::abs(v0),std::abs(v1)});
    if(!std::isfinite(eps)||u1-u0<=eps||v1-v0<=eps)return {};
    unsigned wires=0,edges=0,sides=0;
    for(TopExp_Explorer it(face,TopAbs_WIRE);it.More();it.Next())++wires;
    if(wires!=1)return {};
    const auto near=[&](double a,double b){return std::abs(a-b)<=eps;};
    for(TopExp_Explorer it(face,TopAbs_EDGE);it.More();it.Next()) {
        BRepAdaptor_Curve2d curve(TopoDS::Edge(it.Current()),face);
        const auto a=curve.Value(curve.FirstParameter()),b=curve.Value(curve.LastParameter());
        if(curve.GetType()==GeomAbs_BSplineCurve) {
            // Boolean trimming can store a straight side as a spline. Certify
            // its entire trimmed control polygon, not sampled display points.
            // Positive weights and ordered collinear poles keep the boundary
            // on this segment without introducing a reversed traversal.
            auto spline=occ::down_cast<Geom2d_BSplineCurve>(curve.BSpline()->Copy());
            spline->Segment(curve.FirstParameter(),curve.LastParameter(),eps);
            const gp_Vec2d direction(a,b);
            const double length=direction.Magnitude();
            if(length<=eps)return {};
            double previous=-eps;
            for(int pole=1;pole<=spline->NbPoles();++pole) {
                const gp_Vec2d delta(a,spline->Pole(pole));
                const double distance=delta.Dot(direction)/length;
                if(spline->Weight(pole)<=0.||std::abs(delta.Crossed(direction))>eps*length||
                        distance<previous-eps||distance>length+eps)return {};
                previous=distance;
            }
        } else if(curve.GetType()!=GeomAbs_Line)return {};
        unsigned side=0;
        if(near(a.X(),b.X())&&near(std::min(a.Y(),b.Y()),v0)&&near(std::max(a.Y(),b.Y()),v1))
            side=near(a.X(),u0)?1:near(a.X(),u1)?2:0;
        else if(near(a.Y(),b.Y())&&near(std::min(a.X(),b.X()),u0)&&near(std::max(a.X(),b.X()),u1))
            side=near(a.Y(),v0)?4:near(a.Y(),v1)?8:0;
        if(!side||(sides&side))return {};
        sides|=side;++edges;
    }
    if(edges!=4||sides!=15)return {};
    std::vector<double> u_bounds{u0},v_bounds{v0};
    // OCCT sees an offset rather than its spline basis, so its GK evaluator
    // cannot discover the basis U breaks either. Retain both knot directions
    // explicitly for offsets; ordinary splines already expose their U spans.
    if(offset_basis)for(int i=1;i<=spline->NbUKnots();++i) {
        const double u=spline->UKnot(i);
        if(u>u0+eps&&u<u1-eps)u_bounds.push_back(u);
    }
    for(int i=1;i<=spline->NbVKnots();++i) {
        const double v=spline->VKnot(i);
        if(v>v0+eps&&v<v1-eps)v_bounds.push_back(v);
    }
    if(u_bounds.size()==1&&v_bounds.size()==1)return {};
    u_bounds.push_back(u1);v_bounds.push_back(v1);
    std::vector<TopoDS_Face> result;result.reserve((u_bounds.size()-1)*(v_bounds.size()-1));
    for(std::size_t v=1;v<v_bounds.size();++v)for(std::size_t u=1;u<u_bounds.size();++u) {
        auto patch=BRepBuilderAPI_MakeFace(authored,u_bounds[u-1],u_bounds[u],
            v_bounds[v-1],v_bounds[v],Precision::Confusion()).Face();
        patch.Orientation(face.Orientation());result.push_back(patch);
    }
    return result;
}
}
