#pragma once

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepGProp_Domain.hxx>
#include <Geom_SurfaceOfLinearExtrusion.hxx>
#include <GeomAdaptor_Curve.hxx>
#include <Geom_BSplineCurve.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include <math_Function.hxx>
#include <math_KronrodSingleIntegration.hxx>
#include <Standard_Failure.hxx>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace zima::kernel::detail {

struct ExtrusionVolumeIntegral {
    double volume{},absolute_error{};
};

// Retain the exact boundary integral's definition
// F(u)*dv, but cache complete generator spans. Every query integrates only its
// last partial span. This needs neither monotone trims nor integration by parts.
inline std::optional<ExtrusionVolumeIntegral> try_cached_extrusion_volume_integral(
        const TopoDS_Face& face,const gp_Pnt& location,double tolerance,const char** rejection=nullptr) {
    const auto reject=[&](const char* reason)->std::optional<ExtrusionVolumeIntegral> {
        if(rejection)*rejection=reason;return std::nullopt;
    };
    if(!std::isfinite(tolerance)||tolerance<=0.)return reject("invalid_tolerance");
    if((face.Orientation()!=TopAbs_FORWARD&&face.Orientation()!=TopAbs_REVERSED)||
            face.NbChildren()==0||BRepAdaptor_Surface(face).GetType()!=GeomAbs_SurfaceOfExtrusion)
        return reject("unsupported_face");
    try {
        BRepGProp_Face surface(face,true);BRepGProp_Domain domain(face);
        if(!domain.More())return reject("missing_domain");
        double u0,u1,v0,v1;surface.Bounds(u0,u1,v0,v1);
        if(!std::isfinite(u0)||!std::isfinite(u1)||!std::isfinite(v0)||!std::isfinite(v1)||!(u0<u1)||!(v0<v1))
            return reject("invalid_bounds");
        const auto support=Handle(Geom_SurfaceOfLinearExtrusion)::DownCast(BRep_Tool::Surface(face));
        if(support.IsNull())return reject("unsupported_support");
        GeomAdaptor_Curve generator(support->BasisCurve());
        // Multi-period integration needs an explicitly repeated knot partition.
        if(generator.IsPeriodic()&&(u0<generator.FirstParameter()||u1>generator.LastParameter()))
            return reject("periodic_domain");
        struct Prefix final:math_Function {
            BRepGProp_Face& surface;const gp_Pnt& location;double v,tolerance;
            std::vector<double> knots,values{0.},errors{0.};
            double correction{},quadrature_error{},magnitude{};
            double periodic_first=-std::numeric_limits<double>::infinity(),periodic_last=std::numeric_limits<double>::infinity();
            Prefix(BRepGProp_Face& s,const gp_Pnt& p,double value,double tol)
                :surface(s),location(p),v(value),tolerance(tol){}
            bool Value(double u,double& value) override {
                gp_Pnt p;gp_Vec normal;surface.Normal(u,v,p,normal);
                value=gp_Vec(location,p).Dot(normal)/3.;return std::isfinite(value);
            }
            bool integrate(double a,double b,double& value,double& error) {
                if(a==b){value=error=0.;return true;}
                math_KronrodSingleIntegration integral(*this,a,b,31,tolerance*.01,1000);
                if(!integral.IsDone()||!std::isfinite(integral.Value())||!std::isfinite(integral.AbsolutError())||
                        integral.ErrorReached()>tolerance*.01)return false;
                value=integral.Value();error=integral.AbsolutError();return true;
            }
            bool at(double u,double& value,double& error) {
                if(!std::isfinite(u)||u<periodic_first||u>periodic_last)return false;
                if(u==knots.front()){value=error=0.;return true;}
                if(u<knots.front())return integrate(knots.front(),u,value,error);
                const auto i=std::upper_bound(knots.begin(),knots.end(),u)-knots.begin()-1;
                while(values.size()<=std::size_t(i)) {
                    const auto n=values.size();double mass,err;
                    if(!integrate(knots[n-1],knots[n],mass,err))return false;
                    const auto adjusted=mass-correction,next=values.back()+adjusted;
                    correction=(next-values.back())-adjusted;
                    values.push_back(next);quadrature_error+=err;magnitude+=std::abs(mass);
                    errors.push_back(quadrature_error+8*std::numeric_limits<double>::epsilon()*magnitude);
                }
                if(!integrate(knots[i],u,value,error))return false;
                value+=values[i];error+=errors[i];return true;
            }
        } prefix(surface,location,std::midpoint(v0,v1),tolerance);
        if(generator.IsPeriodic()){prefix.periodic_first=generator.FirstParameter();prefix.periodic_last=generator.LastParameter();}
        prefix.knots.push_back(u0);
        // Use the actual authored knots without merging near-boundary spans.
        if(generator.GetType()==GeomAbs_BSplineCurve) {
            const auto spline=generator.BSpline();
            for(int i=1;i<=spline->NbKnots();++i)if(spline->Knot(i)>u0)prefix.knots.push_back(spline->Knot(i));
        }
        struct Boundary final:math_Function {
            BRepGProp_Face& surface;Prefix& prefix;double max_error{};
            Boundary(BRepGProp_Face& s,Prefix& p):surface(s),prefix(p){}
            bool Value(double t,double& value) override {
                gp_Pnt2d p;gp_Vec2d tangent;surface.D12d(t,p,tangent);
                if(tangent.Y()==0.){value=0.;return true;}
                double error;if(!prefix.at(p.X(),value,error))return false;
                value*=tangent.Y();max_error=std::max(max_error,error*std::abs(tangent.Y()));
                return std::isfinite(value);
            }
        } boundary(surface,prefix);
        double mass=0.,correction=0.,error=0.,magnitude=0.;
        for(;domain.More();domain.Next()) {
            if(!surface.Load(domain.Value()))return reject("missing_pcurve");
            const auto first=surface.FirstParameter(),last=surface.LastParameter();
            if(!std::isfinite(first)||!std::isfinite(last)||!(first<last))return reject("invalid_trim_range");
            NCollection_Array1<double> source(1,surface.LIntSubs()+1);surface.LKnots(source);
            std::vector<double> knots{first,last};
            for(const auto t:source)if(t>first&&t<last)knots.push_back(t);
            std::sort(knots.begin(),knots.end());knots.erase(std::unique(knots.begin(),knots.end()),knots.end());
            for(std::size_t i=0;i+1<knots.size();++i) {
                boundary.max_error=0.;
                math_KronrodSingleIntegration integral(boundary,knots[i],knots[i+1],31,tolerance*.1,1000);
                if(!integral.IsDone()||!std::isfinite(integral.Value())||!std::isfinite(integral.AbsolutError())||
                        integral.ErrorReached()>tolerance*.1)return reject("boundary_quadrature");
                const auto adjusted=integral.Value()-correction,next=mass+adjusted;
                correction=(next-mass)-adjusted;mass=next;magnitude+=std::abs(integral.Value());
                error+=integral.AbsolutError()+boundary.max_error*(knots[i+1]-knots[i]);
            }
        }
        error+=16*std::numeric_limits<double>::epsilon()*magnitude;
        if(!std::isfinite(mass)||error>tolerance*std::max(1.,std::abs(mass)))return reject("error_budget");
        return ExtrusionVolumeIntegral{mass,error};
    } catch(const Standard_Failure&) {return reject("kernel_exception");}
}

} // namespace zima::kernel::detail
