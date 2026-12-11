#pragma once
#include <zima/kernel/hypoid_gear_geometry.hpp>

namespace zima::kernel::gearing {
// Select finite generating patches whose side boundaries lie completely beyond
// the authored normal face-width limits. The solid is trimmed by the real blank,
// not by ruled caps joining different points on the two generated flanks.
struct FaceMilledGearDomain {
    HypoidEnvelope envelope;
    double low{},high{},theta_low{},theta_high{},delta{},radius{},axis_origin{};
    FaceMilledGearDomain(HypoidParameters p,unsigned member,double negative,double positive)
        :envelope(p,member),low(-negative),high(positive) {
        require(std::isfinite(negative)&&std::isfinite(positive)&&negative>=0&&positive>=0&&high>low,
            "Invalid face-milled gear width");
        const auto& pitch=envelope.pitch;
        delta=member?pitch.delta2:pitch.delta1;radius=member?pitch.R2:pitch.R1;
        axis_origin=radius*std::cos(delta);
        require((radius+low)*std::sin(delta)-pitch.dedendum[member]*std::cos(delta)>0,
            "Face-milled gear root reaches its axis");
        const double center=pitch.beta2-pi/2;
        const auto find=[&](bool upper){
            for(double extent=.01;extent<1.4;extent*=1.35){
                const double theta=center+(upper?extent:-extent);
                bool covered=true;
                for(unsigned branch=0;branch<3&&covered;++branch)for(int side:{-1,1}){
                    if(!outside(branch,side,theta,upper,0,1,0)){covered=false;break;}
                }
                if(covered)return theta;
            }
            throw std::invalid_argument("Generating surfaces do not cover the face-milled gear width");
        };
        theta_low=find(false);theta_high=find(true);
        for(int side:{-1,1})require(mouth_outside(side,theta_low,theta_high,0),
            "Generating surfaces do not cover the face-milled gear width");
    }
    template<class S> std::array<S,3> point(unsigned branch,S t,S theta,int side)const{
        const unsigned flank=side<0?0:1;
        const double a=branch==0?0:branch==1?pi/2:envelope.join_height;
        const double b=branch==0?side*(envelope.foot[flank]-envelope.pitch.parameters.cutter_radius):
            branch==1?envelope.alpha:envelope.outer_height;
        return envelope.point(branch,S(a)+S(b-a)*t,theta,side);
    }
    double along(const std::array<double,3>& p)const{
        return std::hypot(p[0],p[1])*std::sin(delta)+p[2]*std::cos(delta)-radius;
    }
    // Display and independent equation checks only. Native trimming uses the
    // exact conical/planar blank boundaries, never these sampled display wires.
    double theta_at(unsigned branch,double t,int side,double station)const{
        double a=theta_low,b=theta_high;
        for(unsigned iteration=0;iteration<60;++iteration){
            const double mid=(a+b)*.5;
            if(along(point(branch,t,mid,side))<station)a=mid;else b=mid;
        }
        const double value=(a+b)*.5;
        require(std::abs(along(point(branch,t,value,side))-station)<1e-8*envelope.pitch.parameters.module,
            "Face-milled gear boundary is unresolved");
        return value;
    }
private:
    static detail::Interval square(detail::Interval x){
        const double a=x.lo*x.lo,b=x.hi*x.hi;
        return {x.lo<=0&&x.hi>=0?0:detail::down(std::min(a,b)),detail::up(std::max(a,b))};
    }
    bool outside(unsigned branch,int side,double theta,bool upper,double a,double b,unsigned depth)const{
        using I=detail::Interval;
        try {
            const auto p=point(branch,I(a,b),I(theta),side);
            const auto r=worm_detail::sqrt(square(p[0])+square(p[1]));
            const auto s=r*I(std::sin(delta))+p[2]*I(std::cos(delta))-I(radius);
            const double margin=.05*envelope.pitch.parameters.module;
            if(upper?s.lo>high+margin:s.hi<low-margin)return true;
            if(upper?s.hi<=high+margin:s.lo>=low-margin)return false;
        }catch(const std::invalid_argument&){}
        if(depth==10)return false;
        const double mid=(a+b)*.5;
        return outside(branch,side,theta,upper,a,mid,depth+1)&&outside(branch,side,theta,upper,mid,b,depth+1);
    }
    bool mouth_outside(int side,double a,double b,unsigned depth)const{
        using I=detail::Interval;
        try {
            const auto p=point(2,I(1),I(a,b),side);
            const auto r=worm_detail::sqrt(square(p[0])+square(p[1]));
            const auto height=r*I(std::cos(delta))-p[2]*I(std::sin(delta));
            const double required=envelope.pitch.addendum[envelope.member]+1e-6*envelope.pitch.parameters.module;
            if(height.lo>required)return true;
            if(height.hi<=required)return false;
        }catch(const std::invalid_argument&){}
        if(depth==12)return false;
        const double mid=(a+b)*.5;
        return mouth_outside(side,a,mid,depth+1)&&mouth_outside(side,mid,b,depth+1);
    }
};
}
