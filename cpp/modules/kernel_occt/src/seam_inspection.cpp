#include <zima/kernel/seam_inspection.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_Curve.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::kernel {
namespace {
constexpr auto missing="Select a single edge shared by two faces of the active body.";
constexpr auto inconclusive="Cannot evaluate a regular normal section at every station of this edge.";
using Series=std::array<double,5>;
Series multiply(const Series& x,const Series& y) {
    Series r{};
    for(int i=0;i<5;++i)for(int j=0;j+i<5;++j)r[i+j]+=x[i]*y[j];
    return r;
}
struct Support {
    BRepAdaptor_Surface surface;
    Handle(Geom2d_Curve) trace;
    Support(const TopoDS_Face& face,const TopoDS_Edge& edge):surface(face){
        double lo{},hi{};
        trace=BRep_Tool::CurveOnSurface(edge,face,lo,hi);
        if(trace.IsNull()||BRep_Tool::IsClosed(edge,face))throw std::invalid_argument(missing);
    }
};
struct Section {
    gp_Pnt point;
    gp_Vec su,sv,n;
    const BRepAdaptor_Surface& surface;
    gp_Pnt2d uv;
    Section(const Support& support,double t):surface(support.surface),uv(support.trace->Value(t)){
        surface.D1(uv.X(),uv.Y(),point,su,sv);
        n=su.Crossed(sv);
        if(!(n.Magnitude()>1.e-10*su.Magnitude()*sv.Magnitude())||n.Magnitude()<1.e-20)
            throw std::invalid_argument(inconclusive);
        n.Normalize();
    }
    // Intersect with the plane normal to the seam tangent. In the tangent
    // basis solve for u(x), v(x) by series inversion through order four.
    // The projected position is exactly x * transverse to each solved order.
    std::array<double,3> evaluate(const gp_Vec& tangent)const {
        auto transverse=n.Crossed(tangent);
        if(transverse.SquareMagnitude()<1.e-14)throw std::invalid_argument(inconclusive);
        transverse.Normalize();
        const auto along=transverse.Crossed(n);
        const double a=su.Dot(transverse),b=sv.Dot(transverse),c=su.Dot(along),d=sv.Dot(along);
        const double det=a*d-b*c;
        if(!std::isfinite(det)||det==0.)throw std::invalid_argument(inconclusive);
        Series u{},v{},z{};
        constexpr double factorial[]{1.,1.,2.,6.,24.};
        gp_Vec coeff[5][5];
        for(int order=1;order<=4;++order){
            for(int i=0;order>=2&&i<=order;++i){
                const int j=order-i;
                coeff[i][j]=surface.DN(uv.X(),uv.Y(),i,j)/(factorial[i]*factorial[j]);
            }
            gp_Vec known(0.,0.,0.);
            Series up[5]{{1.}},vp[5]{{1.}};
            for(int k=1;k<=order;++k){up[k]=multiply(up[k-1],u);vp[k]=multiply(vp[k-1],v);}
            for(int i=0;i<=order;++i)for(int j=0;j+i<=order;++j)if(i+j>=2)
                known+=coeff[i][j]*multiply(up[i],vp[j])[order];
            const double x=(order==1?1.:0.)-known.Dot(transverse),y=-known.Dot(along);
            u[order]=(x*d-b*y)/det;v[order]=(a*y-c*x)/det;
            z[order]=known.Dot(n)*factorial[order];
        }
        // z'(0) is zero in this basis. Converting the curvature derivatives
        // to physical arc length introduces the cubic term at order four.
        return {z[2],z[3],z[4]-3.*z[2]*z[2]*z[2]};
    }
};
}
SeamInspection inspect_seam(const BodyResult& body,const EdgeReference& reference) {
    if(!reference.valid()||!reference.instance_path.empty())throw std::invalid_argument(missing);
    try {
        const auto topology=read_calculated_body_topology(body,{reference});
        const auto& row=topology.referenced_shapes.at(0);
        if(row.size()!=1||row.front().ShapeType()!=TopAbs_EDGE)throw std::invalid_argument(missing);
        auto edge=TopoDS::Edge(row.front());edge.Orientation(TopAbs_FORWARD);
        if(BRep_Tool::Degenerated(edge)||!BRep_Tool::SameParameter(edge))
            throw std::invalid_argument(inconclusive);
        std::vector<Support> adjacent;
        for(TopExp_Explorer f(topology.shape,TopAbs_FACE);f.More();f.Next()){
            for(TopExp_Explorer e(f.Current(),TopAbs_EDGE);e.More();e.Next())if(edge.IsSame(e.Current())){
                adjacent.emplace_back(TopoDS::Face(f.Current()),edge);break;
            }
        }
        if(adjacent.size()!=2)throw std::invalid_argument(missing);
        BRepAdaptor_Curve rail(edge);
        SeamInspection report{};
        for(int i=0;i<SeamInspection::station_count;++i){
            const double fraction=double(i)/(SeamInspection::station_count-1);
            const double t=std::lerp(rail.FirstParameter(),rail.LastParameter(),fraction);
            gp_Pnt point;gp_Vec tangent;
            rail.D1(t,point,tangent);
            if(tangent.Magnitude()<1.e-14)throw std::invalid_argument(inconclusive);
            tangent.Normalize();
            Section first(adjacent[0],t),second(adjacent[1],t);
            if(first.n.Dot(second.n)<0.)second.n.Reverse();
            const auto update=[&](int order,double error){
                if(!std::isfinite(error))throw std::invalid_argument(inconclusive);
                if(error>report.maxima[order].difference)report.maxima[order]={error,fraction};
            };
            update(0,std::max({first.point.Distance(second.point),first.point.Distance(point),second.point.Distance(point)}));
            update(1,first.n.Angle(second.n)*180./std::numbers::pi);
            const auto left=first.evaluate(tangent),right=second.evaluate(tangent);
            for(int k=0;k<3;++k)update(k+2,std::abs(left[k]-right[k]));
        }
        return report;
    } catch(const Standard_Failure&){throw std::invalid_argument(inconclusive);}
}
} // namespace zima::kernel
