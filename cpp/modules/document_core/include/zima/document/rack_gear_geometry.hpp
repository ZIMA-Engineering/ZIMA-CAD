#pragma once
#include <zima/document/gear_geometry.hpp>

namespace zima::document::gear_geometry {
// Straight rack in local XY: pitch line Y=0, centred length along X,
// material below the teeth, extrusion along Z. Root circles meet the exact
// straight pressure flanks tangentially; viewer samples never define them.
class RackProfile {
public:
    Parameters parameters;
    double alpha{},pitch{},length{},top{},root{},bottom{},radius{},half_space{},cx{},cy{},join_y{},join_x{},tip_x{};
    explicit RackProfile(Parameters p):parameters(p) {
        for(double v:{p.module,p.pressure_degrees,p.shift,p.helix_degrees,p.cutter_depth,
                p.cutter_radius,p.tip_shortening,p.thickness_reduction,p.rim_thickness})
            require(std::isfinite(v),"Gear parameters must be finite");
        require(p.module>1e-6&&p.teeth>=2&&p.teeth<=1000&&p.pressure_degrees>0&&p.pressure_degrees<90&&
            p.shift==0&&p.helix_degrees==0&&p.cutter_depth>0&&p.cutter_radius>=0&&
            p.tip_shortening>=0&&p.thickness_reduction>=0&&p.rim_thickness>0,"Invalid straight rack parameters");
        alpha=p.pressure_degrees*pi/180;pitch=pi*p.module;length=p.teeth*pitch;
        top=p.module*(1-p.tip_shortening);root=-p.module*p.cutter_depth;bottom=root-p.rim_thickness;
        radius=p.module*p.cutter_radius;half_space=pitch/4+p.thickness_reduction/2;
        cy=root+radius;cx=half_space+cy*std::tan(alpha)-radius/std::cos(alpha);
        join_y=cy-radius*std::sin(alpha);join_x=cx+radius*std::cos(alpha);
        tip_x=half_space+top*std::tan(alpha);
        require(cx>=0&&top>join_y&&tip_x>0&&2*tip_x<pitch-1e-7*p.module,
            "Rack root or tooth tip is overlapping");
    }
    [[nodiscard]] double space_half_width(double y)const {
        if(y<root||y>top)throw std::invalid_argument("Rack profile ordinate is outside its tooth");
        if(radius>0&&y<join_y)return cx+std::sqrt(std::max(0.,radius*radius-(y-cy)*(y-cy)));
        return half_space+y*std::tan(alpha);
    }
    [[nodiscard]] Point root_point(double angle)const {
        return {cx+radius*std::cos(angle),cy+radius*std::sin(angle)};
    }
    [[nodiscard]] double area()const {
        double root_integral=0;
        if(radius>0) {
            const double v=-radius*std::sin(alpha);
            root_integral=cx*(join_y-root)+.5*(v*radius*std::cos(alpha)+radius*radius*(-alpha+pi/2));
        }
        const double flank_integral=half_space*(top-join_y)+.5*std::tan(alpha)*(top*top-join_y*join_y);
        return length*(top-bottom)-2*parameters.teeth*(root_integral+flank_integral);
    }
};
}
