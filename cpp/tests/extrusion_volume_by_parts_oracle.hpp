#pragma once
#include "../modules/kernel_occt/src/extrusion_volume_integral.hpp"
#include <BRepAdaptor_Curve2d.hxx>
#include <Geom2dConvert_BSplineCurveToBezierCurve.hxx>
#include <Geom2d_BezierCurve.hxx>

// Independent integration-by-parts oracle, kept out of the product path.
namespace zima::kernel::detail {
// Volume only. Keep the existing independent centroid/inertia calculation.
// S=C(u)+vD makes f=(S-O).(Su x Sv)/3 independent of v. Integration by
// parts removes the nested prefix quadrature, but its endpoint terms must
// remain: imported UV loops need not close exactly in floating point.
// Restrict this path to trim spans monotone in u, so every support-knot
// crossing is partitioned. Other inputs retain the existing GK integrator.
inline std::optional<ExtrusionVolumeIntegral> try_extrusion_volume_integral(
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
        if(generator.IsPeriodic()&&(u0<generator.FirstParameter()||u1>generator.LastParameter()))
            return reject("periodic_domain");
        const double origin_v=std::midpoint(v0,v1);
        struct Flux final : math_Function {
            BRepGProp_Face& surface;const gp_Pnt& location;double v;bool boundary;
            Flux(BRepGProp_Face& s,const gp_Pnt& p,double value,bool b):surface(s),location(p),v(value),boundary(b){}
            bool Value(double parameter,double& result) override {
                double u=parameter,scale=1.;
                if(boundary) {
                    gp_Pnt2d point;gp_Vec2d tangent;surface.D12d(parameter,point,tangent);
                    u=point.X();scale=-(point.Y()-v)*tangent.X();
                }
                gp_Pnt point;gp_Vec normal;surface.Normal(u,v,point,normal);
                result=scale*gp_Vec(location,point).Dot(normal)/3.;
                return std::isfinite(result);
            }
        } flux(surface,location,origin_v,true),prefix_flux(surface,location,origin_v,false);
        std::vector<double> u_knots{u0};
        if(generator.GetType()==GeomAbs_BSplineCurve) {
            const auto spline=generator.BSpline();
            for(int i=1;i<=spline->NbKnots();++i)
                if(spline->Knot(i)>u0&&spline->Knot(i)<u1)u_knots.push_back(spline->Knot(i));
        }
        u_knots.push_back(u1);
        if(u_knots.size()<2||u_knots.front()!=u0||u_knots.back()!=u1||!std::ranges::is_sorted(u_knots))
            return reject("invalid_support_knots");
        struct Trim {TopoDS_Edge edge;std::vector<double> knots;gp_Pnt2d first,last;};
        std::vector<Trim> trims;
        const auto monotone_bezier=[](const Handle(Geom2d_BezierCurve)& curve) {
            bool increasing=true,decreasing=true;double previous=curve->Pole(1).X();
            for(int i=1;i<=curve->NbPoles();++i) {
                const auto u=curve->Pole(i).X(),weight=curve->Weight(i);
                if(!std::isfinite(u)||!std::isfinite(weight)||weight<=0.)return false;
                increasing&=u>=previous;decreasing&=u<=previous;previous=u;
            }
            return increasing||decreasing;
        };
        // Complete eligibility and knot partitioning before any integration.
        for(;domain.More();domain.Next()) {
            const auto edge=domain.Value();
            BRepAdaptor_Curve2d curve(edge,TopoDS::Face(face.Oriented(TopAbs_FORWARD)));
            // Positive-weight rational Bezier curves with ordered U poles
            // are monotone in U. Decomposition at the BSpline knots gives
            // exactly the spans used below, without refitting the pcurve.
            if(curve.GetType()==GeomAbs_BSplineCurve&&curve.Degree()>1) {
                Geom2dConvert_BSplineCurveToBezierCurve arcs(curve.BSpline());
                for(int i=1;i<=arcs.NbArcs();++i)
                    if(!monotone_bezier(arcs.Arc(i)))return reject("non_monotone_trim");
            } else if(curve.GetType()==GeomAbs_BezierCurve) {
                if(!monotone_bezier(curve.Bezier()))return reject("non_monotone_trim");
            } else if(curve.GetType()!=GeomAbs_Line&&curve.GetType()!=GeomAbs_BSplineCurve)
                return reject("unsupported_trim");
            if(!surface.Load(edge))return reject("missing_pcurve");
            const double first=surface.FirstParameter(),last=surface.LastParameter();
            if(!std::isfinite(first)||!std::isfinite(last)||!(first<last))return reject("invalid_trim_range");
            NCollection_Array1<double> source(1,surface.LIntSubs()+1);surface.LKnots(source);
            std::vector<double> knots{first,last};
            for(int i=source.Lower();i<=source.Upper();++i)if(source(i)>first&&source(i)<last)knots.push_back(source(i));
            std::sort(knots.begin(),knots.end());knots.erase(std::unique(knots.begin(),knots.end()),knots.end());
            auto partitions=knots;
            for(std::size_t i=0;i+1<knots.size();++i) {
                const double ua=surface.Value2d(knots[i]).X(),ub=surface.Value2d(knots[i+1]).X();
                if(!std::isfinite(ua)||!std::isfinite(ub)||std::min(ua,ub)<u0||std::max(ua,ub)>u1)
                    return reject("trim_outside_bounds");
                for(auto k=std::upper_bound(u_knots.begin(),u_knots.end(),std::min(ua,ub));
                        k!=u_knots.end()&&*k<std::max(ua,ub);++k) {
                    double a=knots[i],b=knots[i+1];
                    for(int iteration=0;iteration<80;++iteration) {
                        const auto mid=std::midpoint(a,b);if(mid==a||mid==b)break;
                        const auto u=surface.Value2d(mid).X();if(!std::isfinite(u))return reject("invalid_knot_crossing");
                        if(u==*k){a=b=mid;break;}
                        if((ua<ub&&u<*k)||(ua>ub&&u>*k))a=mid;else b=mid;
                    }
                    const auto t=std::midpoint(a,b);
                    if(std::abs(surface.Value2d(t).X()-*k)>
                            64*std::numeric_limits<double>::epsilon()*std::max(1.,std::abs(*k)))return reject("inaccurate_knot_crossing");
                    partitions.push_back(t);
                }
            }
            std::sort(partitions.begin(),partitions.end());
            partitions.erase(std::unique(partitions.begin(),partitions.end()),partitions.end());
            trims.push_back({edge,std::move(partitions),surface.Value2d(first),surface.Value2d(last)});
        }
        // MSVC long double has double precision. Compensate the many span
        // additions explicitly rather than assuming a wider accumulator.
        struct Sum {
            long double value{},correction{};
            void add(long double term) {
                const auto adjusted=term-correction,next=value+adjusted;
                correction=(next-value)-adjusted;value=next;
            }
        } mass;
        long double error=0.,magnitude=0.;
        const auto integrate=[&](math_Function& function,double a,double b)->std::optional<std::pair<double,double>> {
            math_KronrodSingleIntegration integral(function,a,b,31,tolerance*.1,1000);
            if(!integral.IsDone()||!std::isfinite(integral.Value())||!std::isfinite(integral.AbsolutError())||
                    integral.ErrorReached()>tolerance*.1)return std::nullopt;
            return std::pair{integral.Value(),integral.AbsolutError()};
        };
        for(const auto& trim:trims) {
            if(!surface.Load(trim.edge))return reject("missing_pcurve");
            for(std::size_t i=0;i+1<trim.knots.size();++i) {
                const auto value=integrate(flux,trim.knots[i],trim.knots[i+1]);if(!value)return reject("boundary_quadrature");
                mass.add(value->first);error+=value->second;magnitude+=std::abs(value->first);
            }
        }
        auto prefix_knots=u_knots;
        for(const auto& trim:trims){prefix_knots.push_back(trim.first.X());prefix_knots.push_back(trim.last.X());}
        std::sort(prefix_knots.begin(),prefix_knots.end());
        prefix_knots.erase(std::unique(prefix_knots.begin(),prefix_knots.end()),prefix_knots.end());
        std::vector<long double> prefixes(prefix_knots.size()),prefix_errors(prefix_knots.size());
        Sum prefix;long double prefix_error=0.,prefix_magnitude=0.;
        for(std::size_t i=0;i+1<prefix_knots.size();++i) {
            const auto value=integrate(prefix_flux,prefix_knots[i],prefix_knots[i+1]);if(!value)return reject("prefix_quadrature");
            prefix.add(value->first);prefix_error+=value->second;prefix_magnitude+=std::abs(value->first);
            prefixes[i+1]=prefix.value;
            prefix_errors[i+1]=prefix_error+8*std::numeric_limits<double>::epsilon()*prefix_magnitude;
        }
        for(const auto& trim:trims)for(const auto& endpoint:{std::pair{trim.first,-1.},std::pair{trim.last,1.}}) {
            const auto i=std::lower_bound(prefix_knots.begin(),prefix_knots.end(),endpoint.first.X())-prefix_knots.begin();
            const auto factor=endpoint.second*(endpoint.first.Y()-origin_v);
            const auto term=factor*prefixes[i];mass.add(term);magnitude+=std::abs(term);
            error+=std::abs(factor)*prefix_errors[i];
        }
        // Include accumulated arithmetic scale in the numerical acceptance
        // estimate. Near-cancelling/poorly converged faces keep the old path.
        error+=16*std::numeric_limits<double>::epsilon()*magnitude;
        if(!std::isfinite(double(mass.value))||error>tolerance*std::max(1.L,std::abs(mass.value)))return reject("error_budget");
        return ExtrusionVolumeIntegral{double(mass.value),double(error)};
    } catch(const Standard_Failure&) {return reject("kernel_exception");}
}
} // namespace zima::kernel::detail
