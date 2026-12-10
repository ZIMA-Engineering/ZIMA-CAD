#pragma once
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <numbers>

namespace zima::viewer {
// Derived control paths only. Values use radians/mm and exact authored limits;
// these display segments never become selectable CAD reference geometry.
inline std::vector<std::pair<kernel::Vec3,kernel::Vec3>> motion_guides(
        kernel::Vec3 center,kernel::Vec3 grip,kernel::Vec3 direction,kernel::Vec3 normal,
        bool angular,double value,std::optional<double> lower,std::optional<double> upper,double radius) {
    using namespace kernel;
    std::vector<std::pair<Vec3,Vec3>> result;
    if(angular) {
        const auto radial=dimension_sub(grip,center),side=dimension_cross(dimension_unit(normal),radial);
        double start=0.,span=2*std::numbers::pi;
        if(lower&&upper&&*upper-*lower<2*std::numbers::pi){start=*lower-value;span=std::max(0.,*upper-*lower);}
        else if(lower&&!upper)start=*lower-value;
        else if(upper&&!lower)start=*upper-value-2*std::numbers::pi;
        const int steps=std::max(1,static_cast<int>(std::ceil(64*span/(2*std::numbers::pi))));
        const auto point=[&](double angle){return dimension_add(center,dimension_add(dimension_scale(radial,std::cos(angle)),dimension_scale(side,std::sin(angle))));};
        result.reserve(steps+1);
        for(int i=0;i<steps;++i)result.emplace_back(point(start+span*i/steps),point(start+span*(i+1)/steps));
        result.emplace_back(center,grip);
    }else {
        const auto axis=dimension_unit(direction);
        result.emplace_back(dimension_add(grip,dimension_scale(axis,lower?*lower-value:-radius)),
            dimension_add(grip,dimension_scale(axis,upper?*upper-value:radius)));
    }
    return result;
}
}
