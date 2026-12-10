#pragma once
#include <zima/kernel/rigid_transform.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace zima::mechanisms {

// Disposable binding to an authored circular, constant-pitch helix. All
// coordinates are in the flexibility frame (axial X). No display polyline
// participates in projection. Unsupported/ambiguous inputs retain the ordinary
// affine evaluator. A bound section translates without stretching its profile;
// the short terminal transitions retain both original end sections and end cuts.
struct CoilSectionWeight {
    double weight{};
    kernel::Vec3 gradient;
};
struct CoilSectionField {
    double start{}, height{}, radius{}, pitch{}, phase{}, center_y{}, center_z{};
    double length{}; // distance between the authored flexibility attachments

    [[nodiscard]] std::optional<CoilSectionWeight> bind(kernel::Vec3 p) const {
        if(!std::isfinite(pitch)||std::abs(pitch)<1e-9||height<=1e-9||radius<=1e-9||length<=1e-9)return {};
        const double omega=2*std::numbers::pi/pitch;
        const double angle=std::atan2(p.z-center_z,p.y-center_y)-phase;
        const double seed=(angle+2*std::numbers::pi*std::round((omega*(p.x-start)-angle)/(2*std::numbers::pi)))/omega;
        struct Projection {double q{},distance{},denominator{};kernel::Vec3 tangent;};
        const auto evaluate=[&](double q) {
            const double a=phase+omega*q,c=std::cos(a),s=std::sin(a);
            const kernel::Vec3 residual{start+q-p.x,center_y+radius*c-p.y,center_z+radius*s-p.z};
            const kernel::Vec3 tangent{1,-radius*omega*s,radius*omega*c};
            const double den=1+radius*radius*omega*omega-radius*omega*omega*(residual.y*c+residual.z*s);
            return std::pair{Projection{q,residual.x*residual.x+residual.y*residual.y+residual.z*residual.z,den,tangent},
                residual.x+residual.y*tangent.y+residual.z*tangent.z};
        };
        auto best=evaluate(0).first;
        bool ambiguous=false;
        const auto consider=[&](Projection v) {
            const double tolerance=1e-16*std::max({1.,best.distance,v.distance});
            if(v.distance<best.distance-tolerance){best=v;ambiguous=false;}
            else if(std::abs(v.distance-best.distance)<=tolerance&&std::abs(v.q-best.q)>1e-7)ambiguous=true;
        };
        consider(evaluate(height).first);
        for(int turn=-1;turn<=1;++turn) {
            const double middle=seed+turn*std::abs(pitch);
            double lo=std::max(0.,middle-.49*std::abs(pitch)),hi=std::min(height,middle+.49*std::abs(pitch));
            if(lo>hi)continue;
            double q=std::clamp(middle,lo,hi);bool converged=false;
            for(unsigned iteration=0;iteration<40;++iteration) {
                const auto [v,error]=evaluate(q);
                if(v.denominator<=1e-12)break;
                if(std::abs(error)<=1e-11*std::max(1.,std::sqrt(1+radius*radius*omega*omega))){converged=true;break;}
                if(error<0)lo=q;else hi=q;
                const double next=q-error/v.denominator;
                q=next>lo&&next<hi?next:(lo+hi)*.5;
            }
            if(converged)consider(evaluate(q).first);
        }
        if(ambiguous||best.denominator<=1e-12)return {};
        const double station=(start+best.q)/length;
        // Uniform spacing through the central 80%; C2 transition to zero
        // end strain. The end planes additionally remain rigid after trimming.
        const auto law=[](double t) -> std::pair<double,double> {
            constexpr double b=.1;
            if(t<=0)return {0,0};if(t>=1)return {1,0};
            if(t>1-b){const double u=(1-t)/b;return {1-b*(u*u*u-.5*u*u*u*u)/(1-b),(3*u*u-2*u*u*u)/(1-b)};}
            if(t<b){const double u=t/b;return {b*(u*u*u-.5*u*u*u*u)/(1-b),(3*u*u-2*u*u*u)/(1-b)};}
            return {(t-b/2)/(1-b),1/(1-b)};
        };
        auto [a,da]=law(station);
        // A genuine sweep end section is rigid even when its oblique disk
        // extends beyond its centre's axial station.
        if(best.q<=1e-10&&std::abs(start)<1e-9)return CoilSectionWeight{0,{}};
        if(best.q>=height-1e-10&&std::abs(start+height-length)<1e-9)return CoilSectionWeight{1,{}};
        const double u=p.x/length;
        double b=.5,db=0;
        constexpr double band=.1;
        if(u<=0)return CoilSectionWeight{0,{}};
        if(u>=1)return CoilSectionWeight{1,{}};
        if(u<band){const double t=u/band;b=.5*t*t*(3-2*t);db=3*t*(1-t)/band;}
        else if(u>1-band){const double t=(1-u)/band;b=1-.5*t*t*(3-2*t);db=3*t*(1-t)/band;}
        const double den=a*b+(1-a)*(1-b);
        if(den<=1e-14)return {};
        const double from_station=b*(1-b)*da/(den*den*length*best.denominator);
        const double from_plane=a*(1-a)*db/(den*den*length);
        auto gradient=best.tangent;
        gradient={from_station*gradient.x+from_plane,from_station*gradient.y,from_station*gradient.z};
        if(best.q<=1e-10||best.q>=height-1e-10)gradient={from_plane,0,0};
        return CoilSectionWeight{a*b/den,gradient};
    }
};
} // namespace zima::mechanisms
