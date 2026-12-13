#pragma once
#include <zima/document/spline_catalog.hpp>
#include <zima/kernel/gearing_math.hpp>

namespace zima::document::spline_profile {
using kernel::gearing::Point;
using kernel::gearing::pi;
using kernel::gearing::require;
using kernel::gearing::involute;

inline constexpr double fine_module=1.5;
inline constexpr double fine_pressure=27.5*pi/180;
inline constexpr double pressure=pi/6;
inline constexpr auto invalid="Invalid spline tooth profile";

// Right half of a cutter about +Y. The shaft space opens outwards, the
// hub space inwards. Roll is tan(alpha_r), measured from the base circle.
struct Flank {
    double sign{},floor{},tip{},base{},phase{},line_angle{},distance{};

    Flank(const MechSplineParameters& p,double beta) {
        sign=p.internal?-1.:1.;
        floor=(p.internal?p.major_diameter:p.minor_diameter)/2;
        tip=(p.internal?p.minor_diameter:p.major_diameter)/2;
        const double half_pitch=pi/p.teeth;
        if(p.catalogue=="fine"||p.catalogue=="custom-fine") {
            // Equal tooth and space arcs at the catalogue division circle.
            const double radius=p.tooth_width/half_pitch;
            line_angle=pi/6-(p.internal?half_pitch:0.);
            distance=radius*std::sin(half_pitch/2-sign*line_angle);
            return;
        }
        const bool fine=p.catalogue=="fine-involute"||p.catalogue=="custom-fine-involute";
        const bool major_centering=p.catalogue=="involute-major"||p.catalogue=="custom-involute-major";
        const double depth_ratio=major_centering&&!p.internal?2.2:2.;
        const double m=fine?fine_module:(p.major_diameter-p.minor_diameter)/depth_ratio;
        const double alpha=fine?fine_pressure:pressure;
        const double pitch=m*p.teeth;
        require(p.tooth_width<pi*m,invalid);
        const double shaft_phase=half_pitch-p.tooth_width/pitch-involute(alpha);
        const double rb=pitch*std::cos(alpha)/2;
        if(fine&&p.internal) {
            // The straight hub flank is tangent to the mating shaft
            // involute. Its normal distance is rb times the contact roll.
            line_angle=beta/2-half_pitch;
            distance=rb*(beta/2-shaft_phase);
        } else {
            base=rb;
            phase=p.internal?half_pitch-shaft_phase:shaft_phase;
        }
    }

    Point at(double roll)const {
        const double a=phase+sign*roll;
        return {base*(std::sin(a)-sign*roll*std::cos(a)),
                base*(std::cos(a)+sign*roll*std::sin(a))};
    }
    Point derivative(double roll)const {
        const double a=phase+sign*roll;
        return {base*roll*std::sin(a),base*roll*std::cos(a)};
    }
    Point on_line(double radius,double offset)const {
        require(radius>std::abs(offset),invalid);
        const double along=std::sqrt((radius-offset)*(radius+offset));
        return {offset*std::cos(line_angle)+sign*along*std::sin(line_angle),
                along*std::cos(line_angle)-sign*offset*std::sin(line_angle)};
    }
    struct Section { Point center,foot,wall,end;double start_roll{},end_roll{}; };
    Section section(double r)const {
        Section s;
        const double rc=floor+sign*r;
        if(base>0) {
            // The fillet centre is on the wall normal and on the offset
            // floor circle. Its tangent length from the base is rb*t + sign*r.
            require(rc>=base&&tip>base,invalid);
            s.start_roll=(std::sqrt((rc-base)*(rc+base))-sign*r)/base;
            s.end_roll=std::sqrt((tip-base)*(tip+base))/base;
            require(s.start_roll>0&&sign*(s.end_roll-s.start_roll)>1.e-9,invalid);
            const double a=phase+sign*s.start_roll;
            s.wall=at(s.start_roll);
            s.center=s.wall+Point{-std::cos(a),std::sin(a)}*r;
            s.end=at(s.end_roll);
        } else {
            s.center=on_line(rc,distance-r);
            s.wall=s.center+Point{std::cos(line_angle),-sign*std::sin(line_angle)}*r;
            s.end=on_line(tip,distance);
        }
        s.foot=s.center*(floor/rc);
        require(s.wall.x>0&&s.end.x>0&&s.end.y>0&&sign*(s.end.y-s.wall.y)>1.e-8,invalid);
        return s;
    }

    // Rounded fine-spline tabulations can put the two root blends slightly
    // across the symmetry plane. Keep both diameters and the true flanks.
    double fine_radius(double limit)const {
        if(section(limit).center.x>=0)return limit;
        if(!base)return (distance+sign*floor*std::sin(line_angle))/(1-std::sin(line_angle));
        double lo=0,hi=limit;
        for(int i=0;i<52;++i) {
            const double mid=(lo+hi)/2;
            if(section(mid).center.x>0)lo=mid;
            else hi=mid;
        }
        return lo;
    }
};
}
