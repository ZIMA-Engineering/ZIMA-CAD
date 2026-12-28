#pragma once
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <stdexcept>

namespace zima::research {
// A single planar span in an arbitrary 3D frame. Both end tangents are
// free. The bias controls the location of peak deflection along the chord.
// This is a geometric feasibility experiment, not a spring or load solver.
class RouteSpan {
    gp_Pnt origin;
    gp_Vec along,sag,binormal;
    double span,peak,height{},length;
    // Integral from the peak to fraction u along one half parabola.
    static double arc(double width,double rise,double u=1.) {
        if(rise==0)return width*u;
        const double k=2.*rise/width;
        return width*.5*(u*std::hypot(1.,k*u)+std::asinh(k*u)/k);
    }
    RouteSpan(gp_Pnt start,gp_Vec chord,gp_Vec down,double target,double bias)
        :origin(start),along(chord.Normalized()),span(chord.Magnitude()),peak(span*bias),length(target) {
        sag=down-along*down.Dot(along);
        if(!std::isfinite(sag.Magnitude())||sag.Magnitude()<1.e-10)
            throw std::invalid_argument("No resolved bend plane");
        sag.Normalize();
        binormal=along.Crossed(sag);
        if(span==length)return;
        // The sum of half lengths increases monotonically from span to
        // at least 2*height. Maintain the bracket even close to tautness.
        double low=0,high=length*.5;
        for(int i=0;i<80;++i) {
            height=std::midpoint(low,high);
            const auto measured=arc(peak,height)+arc(span-peak,height);
            if(std::abs(measured-length)<=1.e-12*length)break;
            if(measured<length)low=height;else high=height;
        }
    }
public:
    // nullopt means that committing this pose would stretch the route.
    static std::optional<RouteSpan> solve(gp_Pnt start,gp_Pnt end,gp_Vec down,double target,double bias) {
        const gp_Vec chord(start,end);
        if(!std::isfinite(target)||target<=0||!std::isfinite(chord.Magnitude())||
           chord.Magnitude()<=1.e-8||!(bias>=0.05&&bias<=0.95))
            throw std::invalid_argument("Invalid route input");
        constexpr double endpointTolerance=1.e-9; // mm
        const auto distance=chord.Magnitude();
        if(distance>target+endpointTolerance)return {};
        if(std::abs(distance-target)<=endpointTolerance)target=distance;
        return RouteSpan(start,chord,down,target,bias);
    }
    bool taut() const {return height==0;}
    struct Section {
        gp_Pnt center;
        gp_Vec tangent,width;
        double station;
        gp_Pnt lane(double offset) const {return center.Translated(width*offset);}
    };
    Section at(double fraction,double twist) const {
        if(!(fraction>=0&&fraction<=1)||!std::isfinite(twist))
            throw std::invalid_argument("Invalid route section");
        const auto x=span*fraction;
        const auto half=x<peak?peak:span-peak;
        const auto u=(x-peak)/half;
        const auto point=origin.Translated(along*x+sag*(height*(1-u*u)));
        const auto tangent=(along-sag*(2*height*u/half)).Normalized();
        const auto s=arc(peak,height)+arc(half,height,u);
        const auto radians=twist*s/length;
        const auto across=binormal*std::cos(radians)+tangent.Crossed(binormal)*std::sin(radians);
        return {point,tangent,across,s};
    }
};
} // namespace zima::research
