#pragma once
#include <zima/document/gear_parameters.hpp>
#include <zima/sketcher/sketch.hpp>
#include <array>
#include <stdexcept>

namespace zima::document::sprocket {
// Simplex roller chains, dimensions in millimetres. See the engineering
// tables for the manufacturer data and the nominal gap construction.
struct Chain { unsigned size; const char* name; double pitch,roller,inner; };
inline constexpr std::array chains{
    Chain{6,"06B-1",9.525,6.35,5.72},Chain{8,"08B-1",12.7,8.51,7.75},
    Chain{10,"10B-1",15.875,10.16,9.65},Chain{12,"12B-1",19.05,12.07,11.68},
    Chain{16,"16B-1",25.4,15.88,17.02},Chain{20,"20B-1",31.75,19.05,19.56},
    Chain{24,"24B-1",38.1,25.4,25.4}
};
inline const Chain& chain(unsigned size) {
    for(const auto& row:chains)if(row.size==size)return row;
    throw std::invalid_argument("Unsupported roller chain size.");
}
inline double nominal_width(const Chain& row){return row.inner*(row.pitch<=12.7?.93:.95);}
inline constexpr unsigned min_teeth=9,max_teeth=160;
struct Profile {
    double pitch,seat,flank,tip,root,step,half_seat,cx,cy,tip_angle,flank_angle;
    explicit Profile(const gear_geometry::Parameters& p) {
        const auto& row=chain(p.chain_size);
        const auto z=p.teeth;
        if(z<min_teeth||z>max_teeth)throw std::invalid_argument("Invalid sprocket tooth count.");
        constexpr double pi=std::numbers::pi;
        step=2*pi/z;
        pitch=row.pitch/(2*std::sin(step/2));
        // Minimum gap form. The two flanks are internally tangent to the seat.
        seat=.505*row.roller;
        flank=.12*row.roller*(z+2);
        half_seat=(70.-45./z)*pi/180;
        root=pitch-seat;
        tip=pitch+.55*row.pitch-.5*row.roller;
        cx=pitch+(flank-seat)*std::cos(half_seat);
        cy=-(flank-seat)*std::sin(half_seat);
        const double distance=std::hypot(cx,cy);
        const double cosine=(distance*distance+tip*tip-flank*flank)/(2*distance*tip);
        if(!(cosine>-1&&cosine<1))throw std::invalid_argument("Invalid sprocket profile.");
        tip_angle=std::atan2(cy,cx)+std::acos(cosine);
        flank_angle=std::atan2(tip*std::sin(tip_angle)-cy,tip*std::cos(tip_angle)-cx);
        if(!(root>0&&tip_angle>0&&2*tip_angle<step&&flank_angle>0&&flank_angle<pi-half_seat))
            throw std::invalid_argument("Invalid sprocket profile.");
    }
};

inline sketcher::Sketch section(const std::string& owner,const gear_geometry::Parameters& p) {
    const Profile g(p);
    auto s=sketcher::Sketch::create_default();
    s.id=owner+":sprocket";s.owner_container_id=owner;s.plane_auto=false;
    const auto origin=s.id+":origin";
    s.points.reserve(1+7*p.teeth);s.arcs.reserve(4*p.teeth);
    s.points.push_back({origin,0,0,true,true});
    const auto prefix=[&](unsigned i){return s.id+":gap:"+std::to_string(i)+":";};
    constexpr double pi=std::numbers::pi;
    for(unsigned i=0;i<p.teeth;++i) {
        const auto key=prefix(i);
        const double phase=i*g.step,c=std::cos(phase),sn=std::sin(phase);
        const auto point=[&](const char* id,double x,double y,bool center=false) {
            s.points.push_back({key+id,c*x-sn*y,sn*x+c*y,true,center});
        };
        const double x=g.pitch-g.seat*std::cos(g.half_seat),y=g.seat*std::sin(g.half_seat);
        const double tx=g.tip*std::cos(g.tip_angle),ty=g.tip*std::sin(g.tip_angle);
        point("roller",g.pitch,0,true);
        point("c1",g.cx,-g.cy,true);point("c2",g.cx,g.cy,true);
        point("a",tx,-ty);point("b",x,-y);point("c",x,y);point("d",tx,ty);
        // Positive arc sweeps. The three concave arcs run opposite to the tip.
        const double join=pi-g.half_seat;
        s.arcs.push_back({key+"in",key+"c1",key+"b",key+"a",g.flank,phase-join,phase-g.flank_angle});
        s.arcs.push_back({key+"seat",key+"roller",key+"c",key+"b",g.seat,phase+join,phase+pi+g.half_seat});
        s.arcs.push_back({key+"out",key+"c2",key+"d",key+"c",g.flank,phase+g.flank_angle,phase+join});
        s.arcs.push_back({key+"tip",origin,key+"d",prefix((i+1)%p.teeth)+"a",g.tip,
            phase+g.tip_angle,phase+g.step-g.tip_angle});
    }
    s.validate();return s;
}
}
