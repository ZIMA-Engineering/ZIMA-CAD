#include <zima/kernel/occt_planar_edge_fillet.hpp>
#include "occt_blend_path.hpp"
#include <zima/kernel/planar_blend.hpp>
#include <Geom_BSplineSurface.hxx>
#include <array>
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
// A native G2/G3/G4 corner is a single polynomial extruded perpendicular
// to the cap. Accept only that law, including its material side. Never fit a
// generic spline from a display polyline or classify it by endpoints alone.
struct Blend {
    unsigned order{};
    double setback{};
    gp_Pnt start;
    gp_Vec t0,t1;
    gp_Vec velocity(double u)const{
        // The first half of the derivative poles equal 2d*T0, the
        // remaining half equal 2d*T1. Evaluate their Bernstein sum.
        double w[8]={};
        for(unsigned i=order;i<2*order;++i)w[i]=1.;
        for(unsigned j=2*order-1;j>0;--j)
            for(unsigned k=0;k<j;++k)w[k]=std::lerp(w[k],w[k+1],u);
        return (t0*(1.-w[0])+t1*w[0])*(2.*setback);
    }
    template<class F> static auto integral(double a,double b,F f){
        constexpr double nodes[]={.09501250983763744,.2816035507792589,.4580167776572274,.6178762444026437,
            .755404408355003,.8656312023878318,.9445750230732326,.9894009349916499};
        constexpr double weights[]={.1894506104550685,.1826034150449236,.1691565193950025,.1495959888165767,
            .1246289712555339,.0951585116824928,.06225352393864789,.0271524594117541};
        const auto m=.5*(a+b),h=.5*(b-a);
        decltype(f(m)) sum{};
        for(int i=0;i<8;++i)sum+=(f(m-nodes[i]*h)+f(m+nodes[i]*h))*weights[i];
        return sum*h;
    }
    double length(double u)const{
        const auto speed=[&](double t){return velocity(t).Magnitude();};
        double sum=0.;
        for(int i=0;i<8;++i)sum+=integral(u*i/8.,u*(i+1)/8.,speed);
        return sum;
    }
    gp_Pnt point(double u)const{
        return start.Translated(integral(0.,u,[&](double t){return velocity(t);}));
    }
};
struct Segment {
    std::size_t index;
    gp_Pnt start,end;
    gp_Vec tangent,last_tangent,a,b;
    double length{},radius{};
    Blend blend;
    bool curved()const{return radius||blend.order;}
};

Blend identify(const Segment& s,const TopoDS_Face& support,const BRepAdaptor_Curve& c,bool reversed){
    if(!is_blend_path_support(support)||std::abs(s.tangent.Dot(s.last_tangent))>1.e-10)
        throw std::invalid_argument(route_error);
    auto surf=BRepAdaptor_Surface(support).BSpline();
    const int n=surf->UDegree();
    const auto delta=gp_Vec(s.start,s.end);
    Blend rail{unsigned(n/2),delta.Dot(s.tangent),s.start,s.tangent,s.last_tangent};
    if(rail.setback<=1.e-7||std::abs(rail.t0.Dot(s.b))>1.e-10||std::abs(rail.t1.Dot(s.b))>1.e-10)
        throw std::invalid_argument(route_error);
    const auto span=gp_Vec(surf->Pole(1,1),surf->Pole(1,2));
    if(!span.IsParallel(s.b,1.e-10))throw std::invalid_argument(route_error);
    auto inside=gp_Vec(surf->Pole(1,1),surf->Pole(2,1)).Crossed(span).Normalized();
    if(support.Orientation()!=TopAbs_REVERSED)inside.Reverse();
    const bool direct=gp_Vec(surf->Pole(1,1),surf->Pole(n+1,1)).Dot(s.tangent)>0.;
    if(inside.Dot(direct?s.last_tangent:-s.tangent)<1.-1.e-10)throw std::invalid_argument(route_error);
    const auto middle=s.start.Translated(s.tangent*rail.setback);
    for(int i=0;i<=n;++i){
        const auto v=(2.*i/n-1.)*rail.setback;
        const auto ideal=middle.Translated((v<0.?s.tangent:s.last_tangent)*v);
        for(int j:{1,2}){
            const auto offset=gp_Vec(ideal,surf->Pole(direct?i+1:n+1-i,j));
            if(offset.Crossed(s.b).Magnitude()>1.e-8)throw std::invalid_argument(route_error);
        }
        const auto u=double(i)/n;
        if(!rail.point(u).IsEqual(c.Value(std::lerp(c.FirstParameter(),c.LastParameter(),reversed?1.-u:u)),1.e-8))
            throw std::invalid_argument(route_error);
    }
    return rail;
}

constexpr int degree=12;
using Matrix=std::array<std::array<double,degree+1>,degree+1>;
double node(int i){return .5*(1.-std::cos(std::numbers::pi*i/degree));}
Matrix interpolation(){
    Matrix a{},inv{};
    for(int i=0;i<=degree;++i){
        const double t=node(i);
        inv[i][i]=a[i][0]=1.;
        for(int r=1;r<=degree;++r)
            for(int j=r;j>=0;--j)a[i][j]=(j?t*a[i][j-1]:0.)+(1.-t)*a[i][j];
    }
    for(int k=0;k<=degree;++k){
        const double pivot=a[k][k];
        for(int j=0;j<=degree;++j){a[k][j]/=pivot;inv[k][j]/=pivot;}
        for(int i=0;i<=degree;++i)if(i!=k){
            const auto factor=a[i][k];
            for(int j=0;j<=degree;++j){a[i][j]-=factor*a[k][j];inv[i][j]-=factor*inv[k][j];}
        }
    }
    return inv;
}

struct BlendPatches {
    occ::handle<Geom_BSplineSurface> strip,side;
};
BlendPatches blend_patches(const Segment& s,double a,double b,double chamfer_depth,double tol){
    const auto& rail=s.blend;
    const auto min_radius=rail.setback/planar_blend_setback(std::numbers::pi/4.,1.,rail.order);
    if(std::max(a,b)>=min_radius-tol)throw std::invalid_argument(fit_error);
    // Evaluate the radius by arc length. Offset the exact crease in its
    // normal plane. The second rail follows the extrusion generator.
    const auto section=[&](double u){
        const auto tangent=rail.velocity(u).Normalized();
        const auto normal=rail.t1*tangent.Dot(rail.t0)-rail.t0*tangent.Dot(rail.t1);
        const auto r=a==b?a:std::lerp(a,b,rail.length(u)/s.length);
        const auto p=gp_Vec(s.start,rail.point(u));
        return std::array{p+normal*r,p,p+s.b*(chamfer_depth>0.?chamfer_depth:r)};
    };
    constexpr int pieces=12,count=pieces*(degree-1)+2;
    static const Matrix inverse=interpolation();
    NCollection_Array2<gp_Pnt> poles(1,count,1,chamfer_depth>0.?2:3),side(1,count,1,2);
    NCollection_Array2<double> weights(1,count,1,poles.UpperCol());
    NCollection_Array1<double> knots(1,pieces+1);
    NCollection_Array1<int> mult(1,pieces+1);
    int index=0;
    for(int piece=0;piece<=pieces;++piece){
        knots(piece+1)=double(piece)/pieces;
        mult(piece+1)=piece==0||piece==pieces?degree+1:degree-1;
        if(piece==pieces)break;
        std::array<decltype(section(0.)),degree+1> values;
        for(int k=0;k<=degree;++k)values[k]=section((piece+node(k))/pieces);
        // Drop the shared interpolation point at internal joins. With
        // uniform knots the neighbouring legs determine the C1 join.
        for(int i=piece?1:0;i<=(piece+1==pieces?degree:degree-1);++i){
            ++index;
            std::array<gp_Vec,3> leg{};
            for(int j=0;j<3;++j)for(int k=0;k<=degree;++k)
                leg[j]+=values[k][j]*inverse[i][k];
            side(index,1)=s.start.Translated(leg[1]);
            side(index,2)=s.start.Translated(leg[2]);
            poles(index,1)=s.start.Translated(leg[0]);
            poles(index,poles.UpperCol())=side(index,2);
            weights(index,1)=weights(index,poles.UpperCol())=1.;
            if(chamfer_depth==0.){
                poles(index,2)=side(index,1);weights(index,2)=std::numbers::sqrt2/2.;
            }
        }
    }
    NCollection_Array1<double> v(1,2);v(1)=0.;v(2)=1.;
    NCollection_Array1<int> vm(1,2);vm(1)=vm(2)=poles.UpperCol();
    BlendPatches result;
    result.strip=new Geom_BSplineSurface(poles,weights,knots,v,mult,vm,degree,vm(1)-1);
    vm(1)=vm(2)=2;
    result.side=new Geom_BSplineSurface(side,knots,v,mult,vm,degree,1);
    const auto limit=std::min(tol*.05,1.e-8);
    for(int i=0;i<=pieces*32;++i){
        const double u=double(i)/(pieces*32);
        const auto exact=section(u);
        if(!result.strip->Value(u,0.).IsEqual(s.start.Translated(exact[0]),limit)||
           !result.strip->Value(u,1.).IsEqual(s.start.Translated(exact[2]),limit)||
           !result.side->Value(u,0.).IsEqual(s.start.Translated(exact[1]),limit))
            throw std::invalid_argument(fit_error);
    }
    return result;
}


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

static OcctPlanarEdgeFilletResult path_cut(const TopoDS_Shape& input,
        std::span<const TopoDS_Edge> edges,const TopoDS_Vertex& start,
        double r0,double r1,double tolerance,double depth=0.,
        std::optional<bool> on_cap={},std::span<const OcctPlanarEdgeChamferSelection> selected={}) {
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
        const bool blend=c.GetType()==GeomAbs_BezierCurve||c.GetType()==GeomAbs_BSplineCurve;
        if(!circle&&!blend&&c.GetType()!=GeomAbs_Line)throw std::invalid_argument(route_error);
        TopoDS_Face extruded;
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
            } else if(blend&&surface.GetType()==GeomAbs_BSplineSurface){
                extruded=face;
            } else if(circle&&surface.GetType()==GeomAbs_Cylinder&&
                      surface.Cylinder().Direct()==(face.Orientation()==TopAbs_FORWARD)) {
                s.a=gp_Vec(s.start,c.Circle().Location()).Normalized();
            } else throw std::invalid_argument(route_error);
        }
        if(blend){
            if(extruded.IsNull()||planes!=1)throw std::invalid_argument(route_error);
            s.blend=identify(s,extruded,c,reverse);
            s.length=s.blend.length(1.);
            s.a=s.last_tangent;
        }
        if(planes!=(s.curved()?1:2)||std::abs(s.a.Dot(s.b))>1.e-9||
           (circle&&std::abs(s.b.Dot(gp_Vec(c.Circle().Axis().Direction())))<1.-1.e-12))
            throw std::invalid_argument(route_error);
        if(!route.empty()) {
            auto& prev=route.back();
            if(prev.last_tangent.Dot(s.tangent)<1.-1.e-12)throw std::invalid_argument(route_error);
            // Straight spans can use either order of the two faces. At a
            // turn, b must be the fixed axial direction of the cylinder.
            if(!s.curved()&&s.a.Dot(prev.b)>1.-1.e-12)std::swap(s.a,s.b);
            if(s.curved()&&!prev.curved()&&prev.a.Dot(s.b)>1.-1.e-12) {
                for(auto& segment:route) {
                    if(segment.curved())throw std::invalid_argument(route_error);
                    std::swap(segment.a,segment.b);
                }
            }
            const auto prior_a=prev.blend.order?-prev.tangent:prev.radius
                ?prev.a*std::cos(prev.length/prev.radius)-prev.tangent*std::sin(prev.length/prev.radius)
                :prev.a;
            if(s.b.Dot(prev.b)<1.-1.e-12||s.a.Dot(prior_a)<1.-1.e-12)
                throw std::invalid_argument(route_error);
        }
        length+=s.length;route.push_back(s);
    }
    if(on_cap){
        for(const auto& part:route){
            const auto& item=selected[part.index];
            if(item.distance_a_face.IsNull()||!adjacent.FindFromKey(item.edge).Contains(item.distance_a_face))
                throw std::invalid_argument(route_error);
            if(!part.curved()){
                const BRepAdaptor_Surface surface(item.distance_a_face);
                if(!gp_Vec(surface.Plane().Axis().Direction()).IsParallel(*on_cap?part.b:part.a,1.e-9))
                    throw std::invalid_argument(route_error);
            }
        }
    }
    BRepBuilderAPI_Sewing sewing(1.e-7);
    std::vector<TopoDS_Face> strips(edges.size());
    double distance=0.;
    for(const auto& part:route) {
        const double a=std::lerp(r0,r1,distance/length);
        distance+=part.length;
        const double b=std::lerp(r0,r1,distance/length);
        occ::handle<Geom_Surface> surface;
        TopoDS_Face wall;
        if(part.blend.order){
            const auto strips=blend_patches(part,a,b,depth,tolerance);
            surface=strips.strip;
            wall=BRepBuilderAPI_MakeFace(strips.side,1.e-8).Face();
        }else if(depth>0.){
            NCollection_Array2<gp_Pnt> p(1,2,1,2);
            p(1,1)=part.start.Translated(part.a*a);p(2,1)=part.end.Translated(part.a*a);
            p(1,2)=part.start.Translated(part.b*depth);p(2,2)=part.end.Translated(part.b*depth);
            surface=new Geom_BezierSurface(p);
        }else surface=patch(part,a,b,tolerance);
        auto& strip=strips[part.index];
        strip=BRepBuilderAPI_MakeFace(surface,1.e-8).Face();
        sewing.Add(strip);
        sewing.Add(band(edges[part.index],BRepBuilderAPI_MakeEdge(surface->VIso(0.)).Edge(),
            part.start,part.end));
        sewing.Add(!wall.IsNull()?wall:part.radius?cylindrical_band(part,a,b):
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
    if(depth>0.)result.removal_domains.push_back(tool);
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
OcctPlanarEdgeFilletResult occt_variable_fillet(const TopoDS_Shape& input,
        std::span<const TopoDS_Edge> edges,const TopoDS_Vertex& start,
        double r0,double r1,double tolerance) {
    return path_cut(input,edges,start,r0,r1,tolerance);
}
bool is_blend_path_support(const TopoDS_Face& face) {
    const BRepAdaptor_Surface surface(face);
    if(surface.GetType()!=GeomAbs_BSplineSurface)return false;
    const auto n=surface.UDegree();
    return (n==4||n==6||n==8)&&surface.VDegree()==1&&surface.NbUPoles()==n+1&&surface.NbVPoles()==2&&
        !surface.IsURational()&&!surface.IsVRational();
}

std::optional<OcctPlanarEdgeChamferResult> blend_path_chamfer(
        const TopoDS_Shape& input,std::span<const OcctPlanarEdgeChamferSelection> selected,
        OcctPlanarEdgeChamferMode mode,double a,double other,double tol,
        std::span<const OcctPlanarEdgeEndFaces> ends){
    if(std::ranges::any_of(ends,[](const auto& e){
        return !e.first.IsNull()||!e.last.IsNull()||e.rounded_first||e.rounded_last||e.arc_first||e.arc_last;
    }))return {};
    std::vector<TopoDS_Edge> edges;
    std::vector<TopoDS_Vertex> open;
    std::optional<bool> on_cap;
    bool curved=false;
    for(const auto& item:selected){
        const auto kind=BRepAdaptor_Curve(item.edge).GetType();
        if(kind!=GeomAbs_Line){
            if(kind!=GeomAbs_BSplineCurve&&kind!=GeomAbs_BezierCurve)return {};
            curved=true;
            if(mode!=OcctPlanarEdgeChamferMode::EqualDistance){
                if(item.distance_a_face.IsNull())return {};
                const bool plane=BRepAdaptor_Surface(item.distance_a_face).GetType()==GeomAbs_Plane;
                if(on_cap&&*on_cap!=plane)return {};
                on_cap=plane;
            }
        }
        edges.push_back(item.edge);
        for(auto v:{TopExp::FirstVertex(item.edge),TopExp::LastVertex(item.edge)}){
            const auto it=std::ranges::find_if(open,[&](const auto& p){return p.IsSame(v);});
            if(it==open.end())open.push_back(v);else open.erase(it);
        }
    }
    if(!curved||open.size()!=2)return {};
    double depth=a;
    if(mode==OcctPlanarEdgeChamferMode::TwoDistances)depth=other;
    if(mode==OcctPlanarEdgeChamferMode::DistanceAngle){
        if(other>=std::numbers::pi/2.)return {};
        depth=a*std::tan(other);
    }
    if(!std::isfinite(depth)||depth<=tol)return {};
    if(on_cap&&!*on_cap)std::swap(a,depth);
    auto cut=path_cut(input,edges,open.front(),a,a,tol,depth,on_cap,selected);
    OcctPlanarEdgeChamferResult result;
    result.shape=cut.shape;result.history=cut.history;
    result.treatment_domains=std::move(cut.removal_domains);
    result.chamfer_faces=std::move(cut.fillet_faces);
    result.source_edges=std::move(cut.source_edges);
    result.generated_from_edges=std::move(cut.generated_from_edges);
    return result;
}
} // namespace zima::kernel
