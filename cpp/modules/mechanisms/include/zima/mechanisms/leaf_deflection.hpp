#pragma once
#include <zima/mechanisms/flexibility.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace zima::mechanisms {
// Signed end displacement along the original transverse axis of a constant
// curvature leaf. Native definitions and rotary joints retain degrees.
class LeafDeflection {
    // First positive stationary point of (1-cos(a))/a, tan(a/2) = a.
    // Beyond it the same displacement could select a different bend.
    static constexpr double peak=2.3311223704144226*180./std::numbers::pi;
    double length_,min_angle_,max_angle_;
public:
    explicit LeafDeflection(const FlexibilityDefinition& d)
        :length_(d.length),min_angle_(std::max(-peak,d.lower.value_or(-peak))),
         max_angle_(std::min(peak,d.upper.value_or(peak))) {}
    [[nodiscard]] double displacement(double degrees)const {
        const double half=degrees*(std::numbers::pi/360.);
        if(half==0)return 0;
        const double sine=std::sin(half);
        return length_*(sine*(sine/half));
    }
    [[nodiscard]] double lower()const{return displacement(min_angle_);}
    [[nodiscard]] double upper()const{return displacement(max_angle_);}
    [[nodiscard]] double angle(double mm)const {
        if(mm==0)return 0;
        if(mm<=lower())return min_angle_;
        if(mm>=upper())return max_angle_;
        // The inverse is monotone on this branch, including near its flat
        // extrema. Bound the initial interval in proportion to tiny strokes.
        const double target=std::abs(mm);
        double lo=0,hi=std::min(peak,200.*(target/length_));
        for(int i=0;i<56;++i) {
            const double mid=std::midpoint(lo,hi);
            if(mid==lo||mid==hi)break;
            if(displacement(mid)<target)lo=mid;else hi=mid;
        }
        return std::copysign(std::midpoint(lo,hi),mm);
    }
};
}
