#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::kernel {
// Local X runs into the selected outer skin. Y runs through the gauge.
// Both material sides come from the same analytic centre line.
struct HemSpan {
    std::string key;
    Vec3 first,last;
    std::optional<Vec3> arc_mid;
};
inline std::vector<HemSpan> panel_hem_section(const PanelHem& h,double t) {
    using Profile=PanelHem::Profile;
    if(h.stage<1||h.stage>3)throw std::invalid_argument("Invalid hem stage.");
    const double g=h.clearance;
    if(h.profile<Profile::Flat||h.profile>Profile::Rope||
       !std::isfinite(t)||!std::isfinite(g)||!std::isfinite(h.developed)||
       t<=1.e-5||g<=1.e-5||h.developed<=1.e-5||!(h.opening>0&&h.opening<135))
        throw std::invalid_argument("Invalid panel hem dimensions.");
    constexpr auto pi=std::numbers::pi;
    constexpr auto rad=pi/180.;
    const double nose=t/2+g*(h.profile==Profile::Wedge?.27:h.profile==Profile::Rope?.77:.5);
    const double turn=h.stage==1?h.opening*rad:h.stage==2?pi*.75:
        h.profile==Profile::Wedge?145.*rad:h.profile==Profile::Rope?210.*rad:pi;
    const double knee=t/2+.1*g;
    const double correction=h.stage==3?turn-pi:0.;
    const double ramp=correction==0?0:
        (g+t-nose*(1-std::cos(turn))+std::copysign(knee*(1-std::cos(correction)),correction))/std::sin(turn);
    const double land=h.developed-nose*turn-ramp-knee*std::abs(correction);
    if(!(land>1.e-5)||(correction!=0&&!(ramp>1.e-5)))
        throw std::invalid_argument("The developed hem length is too short for this section.");
    std::vector<HemSpan> spans;
    for(const bool inner:{false,true}) {
        const std::string side=inner?"inner:":"outer:";
        Vec3 p{0.,inner?t:0.,0.};
        double heading=pi;
        std::vector<HemSpan> path;
        const auto line=[&](const std::string& key,double length){
            const auto start=p;
            p.x+=length*std::cos(heading);p.y+=length*std::sin(heading);
            path.push_back({side+key,start,p,{}});
        };
        const auto arc=[&](const std::string& key,double radius,double angle){
            const double r=radius+std::copysign(t/2,angle)*(inner?1:-1);
            const double begin=heading-std::copysign(pi/2,angle);
            const Vec3 origin{p.x-r*std::cos(begin),p.y-r*std::sin(begin),0.};
            const auto at=[&](double u){return Vec3{origin.x+r*std::cos(begin+u),origin.y+r*std::sin(begin+u),0.};};
            path.push_back({side+key,p,at(angle),at(angle*.5)});
            p=path.back().last;
            heading+=angle;
        };
        arc("nose",nose,-turn);
        if(correction!=0) {
            line("shoulder",ramp);
            arc("knee",knee,correction);
        }
        line("land",land);
        if(!inner)spans=std::move(path);
        else {
            spans.push_back({"tip",spans.back().last,p,{}});
            for(auto it=path.rbegin();it!=path.rend();++it)
                spans.push_back({it->key,it->last,it->first,it->arc_mid});
        }
    }
    spans.push_back({"root",spans.back().last,spans.front().first,{}});
    return spans;
}
} // namespace zima::kernel
