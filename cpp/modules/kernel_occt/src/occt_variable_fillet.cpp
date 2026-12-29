#include <zima/kernel/occt_planar_edge_fillet.hpp>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <BRep_Tool.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <Geom_BezierSurface.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <NCollection_IndexedDataMap.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::kernel {
namespace {
constexpr auto route_error="Select one open tangent path of lines and circular arcs without end treatments.";
constexpr auto fit_error="The fillet does not fit on both faces. Reduce the radius or check their boundaries.";
using Adjacency=NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher>;
struct Segment {
    std::size_t index;
    gp_Pnt start,end;
    gp_Vec tangent,last_tangent,a,b;
    double length{},radius{};
};

// A rational quadratic in the transverse parameter gives circular sections.
// Along a line the poles vary linearly. On a circular turn form the Bernstein
// coefficients of cos and sin about the middle, then multiply by the linear
// radius law. The first omitted term bounds the error at either end.
occ::handle<Geom_BezierSurface> patch(const Segment& s,double r0,double r1,double tol) {
    constexpr int n=16;
    const int degree=s.radius?n+1:1;
    NCollection_Array2<gp_Pnt> poles(1,degree+1,1,3);
    NCollection_Array2<double> weights(1,degree+1,1,3);
    if(!s.radius) {
        poles(1,2)=s.start;poles(2,2)=s.end;
        poles(1,1)=s.start.Translated(s.a*r0);poles(2,1)=s.end.Translated(s.a*r1);
        poles(1,3)=s.start.Translated(s.b*r0);poles(2,3)=s.end.Translated(s.b*r1);
    } else {
        const double half=.5*s.length/s.radius;
        if(std::max(r0,r1)>=s.radius-tol)throw std::invalid_argument(fit_error);
        const auto center=s.start.Translated(s.a*s.radius);
        const auto x=-s.a*std::cos(half)+s.tangent*std::sin(half);
        const auto y=s.a*std::sin(half)+s.tangent*std::cos(half);
        // Multiply a degree k-1 Bernstein polynomial by half*(2u-1),
        // folding in the Taylor factorial via Horner's rule.
        gp_Vec d[n+1];
        const auto coeff=[&](int i){return (i%2?y:x)*(i%4<2?1.:-1.);};
        d[0]=coeff(n);
        double error=s.radius*half;
        for(int k=1;k<=n;++k) {
            error*=half/(k+1);
            for(int i=k;i>=0;--i) {
                const double u=double(i)/k;
                d[i]=coeff(n-k)+((i?d[i-1]*u:gp_Vec())-d[i]*(1.-u))*(half/(n-k+1));
            }
        }
        if(error>std::min(tol,1.e-7)*.01)throw std::invalid_argument(route_error);
        for(int i=0;i<=degree;++i) {
            const double u=double(i)/degree;
            const auto v=(i?d[i-1]*u:gp_Vec());
            const auto w=i<n+1?d[i]*(1.-u):gp_Vec();
            poles(i+1,2)=center.Translated((v+w)*s.radius);
            poles(i+1,1)=center.Translated(v*(s.radius-r1)+w*(s.radius-r0));
            poles(i+1,3)=poles(i+1,2).Translated(s.b*std::lerp(r0,r1,u));
        }
    }
    for(int i=1;i<=degree+1;++i) {
        weights(i,1)=weights(i,3)=1.;
        weights(i,2)=std::numbers::sqrt2/2.;
    }
    return new Geom_BezierSurface(poles,weights);
}

TopoDS_Face band(const TopoDS_Edge& edge,const TopoDS_Edge& rail,
        const gp_Pnt& p,const gp_Pnt& q) {
    BRepBuilderAPI_MakeWire wire;
    wire.Add(edge);
    const BRepAdaptor_Curve curve(rail);
    wire.Add(BRepBuilderAPI_MakeEdge(q,curve.Value(curve.LastParameter())).Edge());
    wire.Add(rail);
    wire.Add(BRepBuilderAPI_MakeEdge(curve.Value(curve.FirstParameter()),p).Edge());
    return BRepBuilderAPI_MakeFace(wire.Wire(),true).Face();
}

TopoDS_Face cylindrical_band(const Segment& s,double r0,double r1) {
    const auto axis=(-s.a).Crossed(s.tangent);
    const double sign=axis.Dot(s.b)>0.?1.:-1.;
    const double turn=s.length/s.radius;
    occ::handle<Geom_CylindricalSurface> cylinder=new Geom_CylindricalSurface(
        gp_Ax3(s.start.Translated(s.a*s.radius),gp_Dir(axis),gp_Dir(-s.a)),s.radius);
    BRepBuilderAPI_MakeWire wire;
    gp_Pnt2d pts[]={{0.,0.},{turn,0.},{turn,sign*r1},{0.,sign*r0}};
    for(int i=0;i<4;++i)wire.Add(BRepBuilderAPI_MakeEdge(
        GCE2d_MakeSegment(pts[i],pts[(i+1)%4]).Value(),cylinder).Edge());
    auto face=BRepBuilderAPI_MakeFace(cylinder,wire.Wire(),true).Face();
    if(!BRepLib::BuildCurves3d(face,1.e-9))throw std::invalid_argument(fit_error);
    return face;
}

TopoDS_Face cap(const gp_Pnt& p,const occ::handle<Geom_Curve>& section) {
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(section).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(section->Value(1.),p).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(p,section->Value(0.)).Edge());
    return BRepBuilderAPI_MakeFace(wire.Wire(),true).Face();
}
} // namespace

OcctPlanarEdgeFilletResult occt_variable_fillet(const TopoDS_Shape& input,
        std::span<const TopoDS_Edge> edges,const TopoDS_Vertex& start,
        double r0,double r1,double tolerance) {
    using Clock=std::chrono::steady_clock;
    const auto begun=Clock::now();
    if(edges.empty()||start.IsNull()||!(std::isfinite(r0)&&std::isfinite(r1)&&
       r0>tolerance&&r1>tolerance&&tolerance>0.))throw std::invalid_argument(route_error);
    Adjacency adjacent,owners;
    TopExp::MapShapesAndUniqueAncestors(input,TopAbs_EDGE,TopAbs_SOLID,owners);
    TopoDS_Shape solid;
    TopExp::MapShapesAndAncestors(input,TopAbs_EDGE,TopAbs_FACE,adjacent);
    std::vector<Segment> route;
    std::vector<bool> used(edges.size());
    auto cursor=start;
    double length=0.;
    while(route.size()<edges.size()) {
        auto next=edges.size();
        bool reverse=false;
        for(std::size_t i=0;i<edges.size();++i)if(!used[i]) {
            auto edge=edges[i];edge.Orientation(TopAbs_FORWARD);
            const auto a=TopExp::FirstVertex(edge),b=TopExp::LastVertex(edge);
            if(!cursor.IsSame(a)&&!cursor.IsSame(b))continue;
            if(next!=edges.size()||a.IsSame(b))throw std::invalid_argument(route_error);
            next=i;reverse=cursor.IsSame(b);
        }
        if(next==edges.size())throw std::invalid_argument(route_error);
        used[next]=true;
        auto edge=edges[next];edge.Orientation(TopAbs_FORWARD);
        cursor=reverse?TopExp::FirstVertex(edge):TopExp::LastVertex(edge);
        if(cursor.IsSame(start)||!adjacent.Contains(edge))throw std::invalid_argument(route_error);
        if(!owners.Contains(edge)||owners.FindFromKey(edge).Size()!=1)
            throw std::invalid_argument(route_error);
        const auto& owner=owners.FindFromKey(edge).First();
        if(!solid.IsNull()&&!owner.IsSame(solid))throw std::invalid_argument(route_error);
        solid=owner;
        BRepAdaptor_Curve c(edge);
        const bool circle=c.GetType()==GeomAbs_Circle;
        if(!circle&&c.GetType()!=GeomAbs_Line)throw std::invalid_argument(route_error);
        Segment s{};s.index=next;
        c.D1(reverse?c.LastParameter():c.FirstParameter(),s.start,s.tangent);
        c.D1(reverse?c.FirstParameter():c.LastParameter(),s.end,s.last_tangent);
        s.tangent.Normalize();s.last_tangent.Normalize();
        if(reverse){s.tangent.Reverse();s.last_tangent.Reverse();}
        s.radius=circle?c.Circle().Radius():0.;
        s.length=(c.LastParameter()-c.FirstParameter())*(circle?s.radius:1.);
        if(s.length<=tolerance)throw std::invalid_argument(route_error);
        const auto& supports=adjacent.FindFromKey(edge);
        if(supports.Size()!=2)throw std::invalid_argument(route_error);
        int planes=0;
        for(const auto& item:supports) {
            const auto face=TopoDS::Face(item);
            const BRepAdaptor_Surface surface(face);
            if(surface.GetType()==GeomAbs_Plane) {
                auto normal=gp_Vec(surface.Plane().Axis().Direction());
                if(face.Orientation()!=TopAbs_REVERSED)normal.Reverse();
                if(planes++==0)s.b=normal;else s.a=normal;
            } else if(circle&&surface.GetType()==GeomAbs_Cylinder&&
                      surface.Cylinder().Direct()==(face.Orientation()==TopAbs_FORWARD)) {
                s.a=gp_Vec(s.start,c.Circle().Location()).Normalized();
            } else throw std::invalid_argument(route_error);
        }
        if(planes!=(circle?1:2)||std::abs(s.a.Dot(s.b))>1.e-9||
           (circle&&std::abs(s.b.Dot(gp_Vec(c.Circle().Axis().Direction())))<1.-1.e-12))
            throw std::invalid_argument(route_error);
        if(!route.empty()) {
            auto& prev=route.back();
            if(prev.last_tangent.Dot(s.tangent)<1.-1.e-12)throw std::invalid_argument(route_error);
            // Straight spans can use either order of the two faces. At a
            // turn, b must be the fixed axial direction of the cylinder.
            if(!circle&&s.a.Dot(prev.b)>1.-1.e-12)std::swap(s.a,s.b);
            if(circle&&!prev.radius&&prev.a.Dot(s.b)>1.-1.e-12) {
                for(auto& segment:route) {
                    if(segment.radius)throw std::invalid_argument(route_error);
                    std::swap(segment.a,segment.b);
                }
            }
            const auto prior_a=prev.radius
                ?prev.a*std::cos(prev.length/prev.radius)-prev.tangent*std::sin(prev.length/prev.radius)
                :prev.a;
            if(s.b.Dot(prev.b)<1.-1.e-12||s.a.Dot(prior_a)<1.-1.e-12)
                throw std::invalid_argument(route_error);
        }
        length+=s.length;route.push_back(s);
    }
    BRepBuilderAPI_Sewing sewing(1.e-7);
    std::vector<TopoDS_Face> strips(edges.size());
    double distance=0.;
    for(const auto& part:route) {
        const double a=std::lerp(r0,r1,distance/length);
        distance+=part.length;
        const double b=std::lerp(r0,r1,distance/length);
        const auto surface=patch(part,a,b,tolerance);
        auto& strip=strips[part.index];
        strip=BRepBuilderAPI_MakeFace(surface,1.e-8).Face();
        sewing.Add(strip);
        sewing.Add(band(edges[part.index],BRepBuilderAPI_MakeEdge(surface->VIso(0.)).Edge(),
            part.start,part.end));
        sewing.Add(part.radius?cylindrical_band(part,a,b):
            band(edges[part.index],BRepBuilderAPI_MakeEdge(surface->VIso(1.)).Edge(),
                part.start,part.end));
        if(&part==&route.front())sewing.Add(cap(part.start,surface->UIso(0.)));
        if(&part==&route.back())sewing.Add(cap(part.end,surface->UIso(1.)));
    }
    sewing.Perform();
    if(sewing.SewedShape().IsNull()||sewing.SewedShape().ShapeType()!=TopAbs_SHELL||
       sewing.NbFreeEdges()||sewing.NbMultipleEdges())throw std::invalid_argument(fit_error);
    auto tool=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
    if(!BRepLib::OrientClosedSolid(tool)||!BRepCheck_Analyzer(tool,true,false,true).IsValid())
        throw std::invalid_argument(fit_error);
    const auto prepared=Clock::now();
    BRepAlgoAPI_Cut cut;
    cut.SetArguments({input});cut.SetTools({tool});
    cut.SetNonDestructive(true);cut.SetRunParallel(false);
    cut.SetToFillHistory(true);cut.SetFuzzyValue(tolerance);cut.Build();
    const auto cut_done=Clock::now();
    if(!cut.IsDone()||cut.HasErrors()||cut.Shape().IsNull()||
       !BRepCheck_Analyzer(cut.Shape(),true,false,true).IsValid())throw std::invalid_argument(fit_error);
    OcctPlanarEdgeFilletResult result;
    result.shape=cut.Shape();result.history=cut.History();
    result.source_edges.assign(edges.begin(),edges.end());
    result.generated_from_edges.resize(edges.size());result.fillet_faces.resize(edges.size());
    Adjacency boundaries;
    TopExp::MapShapesAndAncestors(result.shape,TopAbs_EDGE,TopAbs_FACE,boundaries);
    for(int i=1;i<=boundaries.Extent();++i)
        if(!BRep_Tool::Degenerated(TopoDS::Edge(boundaries.FindKey(i)))&&
           boundaries.FindFromIndex(i).Size()!=2)throw std::invalid_argument(fit_error);
    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> before,after,output;
    TopExp::MapShapes(input,TopAbs_SOLID,before);
    TopExp::MapShapes(result.shape,TopAbs_SOLID,after);
    if(before.Extent()!=after.Extent())throw std::invalid_argument(fit_error);
    TopExp::MapShapes(result.shape,TopAbs_FACE,output);
    for(std::size_t i=0;i<edges.size();++i) {
        const auto source=sewing.IsModified(strips[i])?sewing.Modified(strips[i]):strips[i];
        auto& faces=result.fillet_faces[i];
        if(output.Contains(source))faces.push_back(TopoDS::Face(source));
        for(const auto& item:cut.Modified(source))
            if(output.Contains(item))faces.push_back(TopoDS::Face(item));
        if(faces.size()!=1)throw std::invalid_argument(fit_error);
        // Both whole contact curves must meet descendants of the selected
        // supports. Reject a clipped, swallowed or disconnected strip even
        // when the Boolean itself reports a valid solid.
        const BRepAdaptor_Surface chart(strips[i]);
        int count=0;
        bool contacts[2]{};
        for(TopExp_Explorer it(faces.front(),TopAbs_EDGE);it.More();it.Next()) {
            ++count;
            const BRepAdaptor_Curve c(TopoDS::Edge(it.Current()));
            const auto p=c.Value(c.FirstParameter()),q=c.Value(c.LastParameter());
            for(int side=0;side<2;++side) {
                const auto a=chart.Value(0.,side),b=chart.Value(1.,side);
                if(!((a.IsEqual(p,tolerance)&&b.IsEqual(q,tolerance))||
                     (a.IsEqual(q,tolerance)&&b.IsEqual(p,tolerance))))continue;
                for(const auto& other:boundaries.FindFromKey(it.Current())) {
                    if(other.IsSame(faces.front()))continue;
                    for(const auto& support:adjacent.FindFromKey(edges[i])) {
                        if(support.IsSame(other)||cut.Modified(support).Contains(other))
                            contacts[side]=true;
                    }
                }
            }
        }
        if(count!=4||!contacts[0]||!contacts[1])throw std::invalid_argument(fit_error);
        auto& generated=result.generated_from_edges[i];
        for(const auto& item:result.history->Generated(edges[i]))generated.Append(item);
        generated.Append(faces.front());
    }
    using Ms=std::chrono::duration<double,std::milli>;
    result.metrics={edges.size(),1,edges.size(),Ms(prepared-begun).count(),
        Ms(cut_done-prepared).count(),Ms(Clock::now()-cut_done).count()};
    return result;
}
} // namespace zima::kernel
