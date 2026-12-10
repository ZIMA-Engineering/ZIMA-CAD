#pragma once
#include <zima/document/worm_gear_geometry.hpp>
#include <zima/sketcher/sketch.hpp>

namespace zima::document {
// One closed, authored transverse profile for every start. A direct screw
// retains the shaft core and avoids subtracting a many-turn cutter from it.
// Endpoint and curve identities depend on start/role, never adaptive pole count.
inline sketcher::Sketch worm_transverse_section(const std::string& owner,
        const gear_geometry::WormProfile& profile) {
    using namespace gear_geometry;
    require(!owner.empty(),"Gear section owners are unavailable");
    auto sketch=sketcher::Sketch::create_default();
    sketch.id=owner+":worm-profile";sketch.owner_container_id=owner;sketch.plane_auto=false;
    const auto id=[&](const std::string& role){return sketch.id+":"+role;};
    const double pitch=2*pi/profile.parameters.starts,phase=-pi/profile.parameters.starts-pi/2;
    const auto point=[&](const std::string& role,Point p,bool construction=false){
        const auto key=id(role);sketch.points.push_back({key,p.x,p.y,true,construction});return key;
    };
    point("center",{},true);
    const auto role=[](unsigned start,const std::string& name){return "start:"+std::to_string(start)+":"+name;};
    const auto position=[&](Point p,unsigned start,int side){p.x*=side;return rotate(p,phase-pitch*start);};
    const auto foot=profile.point(true,pi/2),join=profile.point(false,profile.join),tip=profile.point(false,profile.parameters.module);
    for(unsigned start=0;start<profile.parameters.starts;++start)for(int side:{-1,1}) {
        const std::string prefix=side<0?"left":"right";
        point(role(start,prefix+"-foot"),position(foot,start,side));
        if(!profile.root.empty())point(role(start,prefix+"-join"),position(join,start,side));
        point(role(start,prefix+"-tip"),position(tip,start,side));
    }
    const auto spline=[&](unsigned start,int side,const std::string& name,
            const std::string& first,const std::string& last,const std::vector<Cubic>& curves) {
        if(curves.empty())return;
        sketcher::SketchBSpline spline;spline.id=id(role(start,name));spline.degree=3;
        spline.control_point_ids.push_back(id(role(start,first)));
        const double a=curves.front().first,length=curves.back().last-a;
        require(length!=0,"Invalid worm or generating cutter parameters");
        for(std::size_t i=0;i<curves.size();++i) {
            const auto& c=curves[i];
            spline.knots.insert(spline.knots.end(),i==0?4:3,(c.first-a)/length);
            for(unsigned pole=1;pole<=3;++pole) {
                if(i+1==curves.size()&&pole==3)spline.control_point_ids.push_back(id(role(start,last)));
                else spline.control_point_ids.push_back(point(role(start,name+":pole:"+std::to_string(3*i+pole)),
                    position(c.poles[pole],start,side),true));
            }
        }
        spline.knots.insert(spline.knots.end(),4,1.);
        spline.weights.assign(spline.control_point_ids.size(),1.);
        sketch.bsplines.push_back(std::move(spline));
    };
    const auto arc=[&](const std::string& name,const std::string& first,const std::string& last,double radius) {
        const auto* a=sketch.find_point(id(first));const auto* b=sketch.find_point(id(last));
        const double begin=std::atan2(a->y,a->x);double end=std::atan2(b->y,b->x);
        while(end<=begin)end+=2*pi;
        sketch.arcs.push_back({id(name),id("center"),id(first),id(last),radius,begin,end});
    };
    for(unsigned start=0;start<profile.parameters.starts;++start) {
        for(int side:{-1,1}) {
            const std::string prefix=side<0?"left":"right";
            const auto join_name=prefix+(profile.root.empty()?"-foot":"-join");
            spline(start,side,prefix+"-root",prefix+"-foot",join_name,profile.root);
            spline(start,side,prefix+"-flank",join_name,prefix+"-tip",profile.flank);
        }
        const unsigned next=(start+1)%profile.parameters.starts;
        arc(role(start,"tip"),role(next,"left-tip"),role(start,"right-tip"),profile.ra);
        arc(role(start,"root"),role(start,"right-foot"),role(start,"left-foot"),profile.rf);
    }
    sketch.validate();return sketch;
}

inline sketcher::Sketch worm_wheel_blank(const std::string& owner,const gear_geometry::WormParameters& parameters,double low,double high) {
    using namespace gear_geometry;
    const WormWheelEnvelope e(parameters);
    require(std::isfinite(low)&&std::isfinite(high)&&high>low&&
        std::max(std::abs(low),std::abs(high))<e.r1-1.1*e.m,"Worm wheel width crosses the generating surface singularity");
    auto sketch=sketcher::Sketch::create_default();
    sketch.id=owner+":wheel-blank";sketch.owner_container_id=owner;sketch.plane_auto=false;
    sketch.plane=sketcher::SketchPlane::XZ;sketch.refresh_default_frame();
    const auto id=[&](const std::string& role){return sketch.id+":"+role;};
    const double radius=e.r1-e.m;
    const double bottom=-high,top=-low; // Native XZ's in-plane Y points along -Z.
    const double rb=e.E-std::sqrt(radius*radius-bottom*bottom),rt=e.E-std::sqrt(radius*radius-top*top);
    sketch.points={{id("center"),e.E,0,true,true},{id("axis-bottom"),0,bottom,true,false},
        {id("axis-top"),0,top,true,false},{id("bottom"),rb,bottom,true,false},{id("top"),rt,top,true,false}};
    sketch.segments={{id("bottom-edge"),id("axis-bottom"),id("bottom")},
        {id("top-edge"),id("top"),id("axis-top")},{id("axis-boundary"),id("axis-top"),id("axis-bottom")},
        {id("axis"),id("axis-top"),id("axis-bottom"),true,true}};
    double a=std::atan2(top,rt-e.E),b=std::atan2(bottom,rb-e.E);while(b<=a)b+=2*pi;
    sketch.arcs.push_back({id("throat"),id("center"),id("top"),id("bottom"),radius,a,b});
    sketch.validate();return sketch;
}

// Persist the actual mid-plane cutter section as ordinary authored B-splines.
// The solid uses the full analytic generating law, not a Loft of this section.
inline sketcher::Sketch worm_wheel_section(const std::string& owner,const gear_geometry::WormParameters& parameters,double& max_bound) {
    using namespace gear_geometry;
    const WormWheelEnvelope e(parameters);
    auto sketch=sketcher::Sketch::create_default();
    sketch.id=owner+":wheel-section";sketch.owner_container_id=owner;sketch.plane_auto=false;
    const auto id=[&](const std::string& role){return sketch.id+":"+role;};
    const double tolerance=std::min(1e-5,1e-5*parameters.module);
    const auto point=[&](const std::string& role,Point p,bool construction=false) {
        const auto key=id(role);if(!sketch.find_point(key))sketch.points.push_back({key,p.x,p.y,true,construction});return key;
    };
    constexpr std::array names{"floor","root","flank"};
    constexpr std::array ends{"floor-center","foot","join","outer"};
    for(int side:{-1,1})for(unsigned branch=0;branch<3;++branch) {
        const std::string prefix=side<0?"left-":"right-",name=prefix+names[branch];
        const double a=branch==0?0:branch==1?pi/2:e.join;
        const double b=branch==0?e.zc:branch==1?e.alpha:-1.1*e.m;
        const auto value=[&](double u){const auto q=e.point(branch,u,0.,side);return Point{q[0],q[1]};};
        const auto derivative=[&](double u){using J=detail::Jet<double>;const auto q=e.point(branch,J::variable(u),J(0),side);return Point{q[0].c[1],q[1].c[1]};};
        std::vector<Cubic> curves;
        const auto fit=[&](auto&& self,double start,double end,unsigned depth)->void {
            require(depth<30,"Gear curve precision could not be reached");
            using I=detail::Interval;using J=detail::Jet<I>;
            const auto q=e.point(branch,J::variable({std::min(start,end),std::max(start,end)}),J(0),side);
            const double bound=detail::up(std::hypot(detail::magnitude(q[0].c[4]),detail::magnitude(q[1].c[4]))*std::pow(end-start,4)/16);
            if(bound>tolerance){const auto mid=(start+end)/2;self(self,start,mid,depth+1);self(self,mid,end,depth+1);return;}
            const auto first=value(start),last=value(end);const auto dt=(end-start)/3;
            curves.push_back({start,end,bound,{first,first+derivative(start)*dt,last-derivative(end)*dt,last}});
            max_bound=std::max(max_bound,bound);
        };
        fit(fit,a,b,0);
        const auto first=point(branch?prefix+ends[branch]:ends[0],value(a));
        const auto last=point(prefix+ends[branch+1],value(b));
        sketcher::SketchBSpline spline;spline.id=id(name);spline.degree=3;spline.control_point_ids.push_back(first);
        for(std::size_t i=0;i<curves.size();++i) {
            spline.knots.insert(spline.knots.end(),i?3:4,(curves[i].first-a)/(b-a));
            for(unsigned pole=1;pole<=3;++pole)spline.control_point_ids.push_back(i+1==curves.size()&&pole==3?last:
                point(name+":pole:"+std::to_string(3*i+pole),curves[i].poles[pole],true));
        }
        spline.knots.insert(spline.knots.end(),4,1.);spline.weights.assign(spline.control_point_ids.size(),1.);
        sketch.bsplines.push_back(std::move(spline));
    }
    sketch.segments.push_back({id("mouth"),id("left-outer"),id("right-outer")});
    sketch.validate();return sketch;
}
}
