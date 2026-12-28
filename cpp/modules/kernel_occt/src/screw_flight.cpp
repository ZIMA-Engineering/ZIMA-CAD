#include <zima/kernel/screw_flight.hpp>
#include <zima/kernel/imported_brep.hpp>
#include "bounded_screw_surface.hpp"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <TopoDS.hxx>
#include <TopExp_Explorer.hxx>
#include <numbers>
#include <TopoDS_Face.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Shell.hxx>

namespace zima::kernel {
namespace {
constexpr double pi=std::numbers::pi;
constexpr double tol=1e-6; // mm, for each of the radial and rotational approximations
void invalid() {throw std::invalid_argument("Invalid screw flight dimensions or cut.");}

// Offset the helicoid along its unit normal, which varies across the strip.
// Cubic Hermite interpolation error is <= max|f''''| h^4 / 384. For each
// component of (a,r)/hypot(a,r), differentiation gives a bound of 204/rho^4
// on an interval where hypot(a,r) >= rho. Both skins share the same knots.
Handle(Geom_BSplineCurve) skin(const ScrewFlight& p,double offset) {
    const double lead=p.pitch/(2*pi),lo=p.bore/2,hi=p.diameter/2;
    const auto hand=p.left?-1.:1.;
    const double step=std::pow(384*tol/(300*std::abs(offset)),.25);
    std::vector<double> knots{lo};
    while(knots.back()<hi) {
        const double r=knots.back(),next=std::min(hi,r+step*std::hypot(lead,r));
        if(next<=r||knots.size()>4096)invalid();
        knots.push_back(next);
    }
    const int n=static_cast<int>(knots.size());
    NCollection_Array1<gp_Pnt> poles(1,3*n-2);
    NCollection_Array1<double> u(1,n);
    NCollection_Array1<int> mult(1,n);
    for(int i=0;i<n;++i) {
        const double r=knots[i],q=std::hypot(r,lead),k=offset/q;
        const gp_Pnt point(r,-hand*lead*k,r*k);
        const gp_Vec derivative(1,hand*lead*r*k/(q*q),lead*lead*k/(q*q));
        poles(3*i+1)=point;
        if(i>0)poles(3*i)=point.Translated(derivative*((knots[i-1]-r)/3));
        if(i+1<n)poles(3*i+2)=point.Translated(derivative*((knots[i+1]-r)/3));
        u(i+1)=r;mult(i+1)=i==0||i==n-1?4:3;
    }
    Handle(Geom_BSplineCurve) curve=new Geom_BSplineCurve(poles,u,mult,3);
    for(int i=n-1;i>=2;--i)if(!curve->RemoveKnot(i,2,1.e-9))invalid();
    return curve;
}
Handle(Geom_BSplineCurve) line(gp_Pnt a,gp_Pnt b) {
    NCollection_Array1<gp_Pnt> poles(1,2);poles(1)=a;poles(2)=b;
    NCollection_Array1<double> u(1,2);u(1)=0;u(2)=1;
    NCollection_Array1<int> mult(1,2);mult.Init(2);
    return new Geom_BSplineCurve(poles,u,mult,1);
}
}

FlightBlank develop_flight(const ScrewFlight& p) {
    for(double x:{p.bore,p.diameter,p.pitch,p.thickness,p.sweep,p.gap,p.kerf,
                  p.bore_correction,p.diameter_correction})if(!std::isfinite(x))invalid();
    if(p.bore<=0||p.diameter<=p.bore||p.pitch<=0||p.thickness<=0||p.sweep<=0||p.sweep>360)invalid();
    // Bound a full turn by the smallest pitch projected on the surface normal.
    // Avoid both a singular offset and overlap across the end seam.
    const double lead=p.pitch/(2*pi),r=p.bore/2;
    if(p.thickness/2>=lead+r*r/lead||
       (p.sweep==360&&p.thickness>=p.pitch*r/std::hypot(r,lead)))invalid();
    const double inner=std::hypot(pi*p.bore,p.pitch),outer=std::hypot(pi*p.diameter,p.pitch);
    // Rationalize (outer-inner)/width for narrow strips and high pitch.
    const double angle=2*pi*pi*(p.diameter+p.bore)/(inner+outer);
    FlightBlank b;
    b.inner_length=inner*(p.sweep/360);b.outer_length=outer*(p.sweep/360);
    b.inside=inner/angle+p.bore_correction/2;
    b.outside=outer/angle+p.diameter_correction/2;
    b.theoretical_gap=360-p.sweep*(angle/(2*pi));
    b.gap_degrees=p.cut==ScrewFlight::Cut::Automatic?b.theoretical_gap:
        p.cut==ScrewFlight::Cut::Slit?0:p.gap;
    if(!(b.inside>0&&b.outside>b.inside&&std::isfinite(b.outside)&&
         b.gap_degrees>=0&&b.gap_degrees<360))invalid();
    b.slit=b.gap_degrees==0;
    if(b.slit&&(p.kerf<=0||p.kerf>=2*b.inside))invalid();
    b.inner_half_angle=b.slit?std::asin(p.kerf/(2*b.inside)):b.gap_degrees*pi/360;
    b.outer_half_angle=b.slit?std::asin(p.kerf/(2*b.outside)):b.inner_half_angle;
    return b;
}

FrozenStepComponent form_flight(const ScrewFlight& p) {
    (void)develop_flight(p);
    const double angle=(p.left?-1:1)*p.sweep*pi/180, height=p.pitch*(p.sweep/360);
    const auto a=skin(p,-p.thickness/2),b=skin(p,p.thickness/2);
    const gp_Ax1 axis(gp_Pnt(0,0,0),gp_Dir(0,0,1));
    const double radius=p.diameter/2+p.thickness;
    std::map<std::string,TopoDS_Shape> faces;
    BRepBuilderAPI_Sewing sew(1.e-7);
    const auto face=[&](std::string key,const Handle(Geom_BSplineSurface)& surface) {
        BRepBuilderAPI_MakeFace make(surface,1.e-8);
        if(!make.IsDone())invalid();
        faces.emplace(key,make.Face());sew.Add(make.Face());
    };
    const auto sweep=[&](const char* key,const Handle(Geom_BSplineCurve)& curve) {
        face(key,bounded_screw::screw_surface(curve,axis,height,angle,tol,radius).surface);
    };
    sweep("negative",a);sweep("positive",b);
    sweep("inside",line(a->StartPoint(),b->StartPoint()));
    sweep("outside",line(a->EndPoint(),b->EndPoint()));
    NCollection_Array1<double> v(1,2);v(1)=0;v(2)=1;
    NCollection_Array1<int> m(1,2);m.Init(2);
    for(bool end:{false,true}) {
        gp_Trsf transform;
        if(end) {transform.SetRotation(axis,angle);transform.SetTranslationPart(gp_Vec(0,0,height));}
        NCollection_Array2<gp_Pnt> poles(1,a->NbPoles(),1,2);
        for(int i=1;i<=a->NbPoles();++i) {
            poles(i,1)=a->Pole(i).Transformed(transform);
            poles(i,2)=b->Pole(i).Transformed(transform);
        }
        face(end?"end":"start",new Geom_BSplineSurface(poles,a->Knots(),v,a->Multiplicities(),m,3,1));
    }
    sew.Perform();
    if(sew.NbFreeEdges()||sew.NbMultipleEdges()||sew.SewedShape().ShapeType()!=TopAbs_SHELL)invalid();
    auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sew.SewedShape())).Solid();
    BRepLib::SameParameter(solid,1.e-8,true);
    if(!BRepLib::OrientClosedSolid(solid)||!BRepCheck_Analyzer(solid).IsValid())invalid();
    // Name seams and corners by the incident authored faces, never OCCT order.
    std::map<std::string,TopoDS_Shape> refs;
    for(auto& [key,shape]:faces) {
        if(sew.IsModified(shape))shape=sew.Modified(shape);
        if(shape.ShapeType()!=TopAbs_FACE)invalid();
        refs.emplace("flight:"+key,shape);
    }
    for(auto kind:{TopAbs_EDGE,TopAbs_VERTEX})for(TopExp_Explorer it(solid,kind);it.More();it.Next()) {
        std::string name="flight";
        for(const auto& [key,shape]:faces)for(TopExp_Explorer sub(shape,kind);sub.More();sub.Next())
            if(it.Current().IsSame(sub.Current())){name+=":"+key;break;}
        const auto [slot,added]=refs.emplace(name,it.Current());
        if(!added&&!it.Current().IsSame(slot->second))invalid();
    }
    if(refs.size()!=26)invalid();
    return freeze_imported_brep(solid,refs);
}
} // namespace zima::kernel
