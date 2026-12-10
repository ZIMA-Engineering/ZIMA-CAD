#include <zima/document/internal_gear_geometry.hpp>
#include <chrono>
#include <complex>
#include <iostream>

using namespace zima::document::gear_geometry;
namespace {
using C=std::complex<double>;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double actual,double expected,double tolerance=1e-9){
    if(std::abs(actual-expected)>tolerance)throw std::runtime_error("Internal gear equation mismatch: "+
        std::to_string(actual)+" versus "+std::to_string(expected));
}
C rot(double angle){return std::polar(1.,angle);}
C authored(Point point){return {point.y,point.x};}

// Independent inverse cutter motion. This class uses polar involute membership
// and the circular cutter corner, not the constructed envelope or cubic fit.
bool cutter_interior(const InternalProfile& p,C ring_point,double roll,double margin){
    const auto local=rot(-p.ratio*roll)*(rot(roll)*ring_point-C(p.center_distance,0));
    const double radius=std::abs(local);
    if(radius>p.cutter_ra-margin||radius<p.cutter_rb+margin)return false;
    const double angle=std::abs(std::remainder(std::arg(local),2*pi/p.parameters.cutter_teeth));
    const double join=p.cutter_rb*std::hypot(1.,p.flank_first);
    if(radius<=join){
        const double alpha=std::acos(p.cutter_rb/radius);
        return angle+margin/radius<p.cutter_base_angle-involute(alpha);
    }
    const auto center=C(p.corner_center.x,p.corner_center.y);
    if(angle<=std::arg(center))return true;
    return std::abs(std::polar(radius,angle)-center)<p.rho-margin;
}
void profile_case(InternalParameters input){
    const auto begin=std::chrono::steady_clock::now();
    const InternalProfile p(input);
    const double construction_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    const double module=input.gear.module;
    near(p.rb,input.gear.teeth*module*.5*std::cos(p.alpha));
    near(p.center_distance*std::cos(p.working_alpha),p.rb-p.cutter_rb);
    near(norm(p.point(true,0)),p.rf,1e-8*module);
    near(norm(p.point(false,1)),p.ra,1e-8*module);
    const auto root_join=p.point(true,1),flank_join=p.point(false,0);
    near(norm(root_join-flank_join),0,1e-8*module);
    const auto root_tangent=p.tangent(true,1),flank_tangent=p.tangent(false,0);
    near(cross(root_tangent,flank_tangent)/(norm(root_tangent)*norm(flank_tangent)),0,1e-9);
    check(root_tangent.x*flank_tangent.x+root_tangent.y*flank_tangent.y>0,"Internal root reverses at its involute join");
    double measured=0;
    for(bool root:{true,false}){
        for(const auto& cubic:root?p.root:p.flank)for(unsigned j=0;j<=32;++j){
            const double t=double(j)/32;
            const double error=norm(evaluate(cubic,t)-p.point(root,cubic.first+(cubic.last-cubic.first)*t));
            check(error<=cubic.error_bound+1e-11*module,"Internal cubic exceeded its derivative bound");
            measured=std::max(measured,error);
        }
        for(unsigned j=0;j<=80;++j){
            const double t=double(j)/80;
            const auto point=authored(p.point(root,t));
            const double u=p.flank_first+(p.flank_last-p.flank_first)*t;
            const double roll=root?p.root_first+(p.root_last-p.root_first)*t:
                (u-p.working_alpha-p.cutter_base_angle)/p.ratio;
            const auto local=rot(-p.ratio*roll)*(rot(roll)*point-C(p.center_distance,0));
            if(root){
                const auto center=C(p.corner_center.x,p.corner_center.y);
                near(std::abs(local-center),p.rho,1e-8*module);
                const auto relative_velocity=C(0,1)*((p.ratio-1)*local-rot(-p.ratio*roll)*C(p.center_distance,0));
                near(std::real(std::conj(local-center)*relative_velocity),0,1e-7*module*module);
            }else{
                const auto cutter=rot(p.cutter_base_angle)*p.cutter_rb*
                    C(std::cos(u)+u*std::sin(u),-std::sin(u)+u*std::cos(u));
                near(std::abs(local-cutter),0,1e-8*module);
            }
            // Sampled global sweep check is additional evidence, not a proof of
            // all interference branches. Product acceptance also needs solids
            // and complete mating-pair tests.
            for(unsigned step=0;step<=800;++step){
                const double theta=-pi+2*pi*step/800;
                check(!cutter_interior(p,point,theta,1e-5*module),"A constructed internal boundary is cut away at another roll");
            }
        }
    }
    // At the reference circle, space width is pi*m/2 + 2*x*m*tan(alpha) + b.
    if(p.ra<p.r&&p.r<norm(flank_join)){
        const double u=(p.r*std::sin(p.alpha)-p.center_distance*std::sin(p.working_alpha))/p.cutter_rb;
        const double t=(u-p.flank_first)/(p.flank_last-p.flank_first);
        const auto point=p.point(false,t);
        near(2*p.r*std::atan2(point.x,point.y),pi*module/2+2*input.gear.shift*module*std::tan(p.alpha)+
            input.gear.thickness_reduction,1e-8*module);
    }
    std::cout<<"ring="<<input.gear.teeth<<" cutter="<<input.cutter_teeth<<" x="<<input.gear.shift
        <<" m="<<module<<" cubics="<<p.root.size()+p.flank.size()<<" bound="<<p.max_bound
        <<" sampled_error="<<measured<<" construct_ms="<<construction_ms<<'\n';
}
void pair_case(unsigned pinion_teeth,unsigned ring_teeth,double ring_shift,bool expected_interference=false){
    InternalParameters parameters;parameters.gear.teeth=ring_teeth;parameters.gear.shift=ring_shift;
    if(!expected_interference)parameters.gear.tip_shortening=.1;
    const InternalProfile ring(parameters);
    Parameters pinion_parameters;pinion_parameters.teeth=pinion_teeth;
    if(!expected_interference)pinion_parameters.cutter_radius=.25;
    const Profile pinion(pinion_parameters);
    const double working=internal_detail::inverse_involute(involute(ring.alpha)+
        2*ring_shift*std::tan(ring.alpha)/(ring_teeth-pinion_teeth));
    const double distance=(ring.rb-pinion.rb)/std::cos(working);
    const double contact_length=std::sqrt(pinion.ra*pinion.ra-pinion.rb*pinion.rb)-
        std::sqrt(ring.ra*ring.ra-ring.rb*ring.rb)+distance*std::sin(working);
    const double contact_ratio=contact_length/(pi*parameters.gear.module*std::cos(ring.alpha));
    check(contact_ratio>1,"Internal pair does not have continuous transverse contact");
    // Independent radius-to-angle inversion of the analytic ring boundary.
    const auto ring_material=[&](C p){
        const double radius=std::abs(p),margin=1e-5*parameters.gear.module;
        if(radius<ring.ra+margin)return false;
        if(radius>ring.rf+margin)return true;
        const bool root=radius>=norm(ring.point(true,1));
        double lo=0,hi=1;
        for(unsigned iteration=0;iteration<50;++iteration){
            const double mid=(lo+hi)/2;
            if(norm(ring.point(root,mid))>radius)lo=mid;else hi=mid;
        }
        const auto boundary=ring.point(root,(lo+hi)/2);
        const double half_angle=std::atan2(boundary.x,boundary.y);
        return std::abs(std::remainder(std::arg(p),2*pi/ring_teeth))>half_angle+margin/radius;
    };
    std::vector<C> pinion_boundary;
    for(unsigned tooth=0;tooth<pinion_teeth;++tooth){
        const auto phase=rot(2*pi*tooth/pinion_teeth-pi/2-pi/pinion_teeth);
        for(bool root:{true,false})for(unsigned j=0;j<=24;++j){
            const double t=double(j)/24;
            const auto point=root?pinion.root_point(-pi/2+(pinion.root_end+pi/2)*t):
                pinion.flank_point(pinion.flank_start+(pinion.flank_end-pinion.flank_start)*t);
            for(double sign:{-1.,1.})pinion_boundary.push_back(phase*C(sign*point.x,point.y));
        }
        const auto tip=pinion.flank_point(pinion.flank_end);
        const double angle=std::atan2(tip.x,tip.y);
        for(unsigned j=0;j<=24;++j){
            const double t=double(j)/24;
            pinion_boundary.push_back(phase*std::polar(pinion.ra,pi/2+angle+(2*pi/pinion_teeth-2*angle)*t));
        }
    }
    for(unsigned phase=0;phase<=40;++phase){
        const double ring_angle=2*pi*phase/(40*ring_teeth);
        const double pinion_angle=ring_angle*ring_teeth/pinion_teeth;
        for(const auto point:pinion_boundary){
            const auto in_ring=rot(-ring_angle)*(C(distance,0)+rot(pinion_angle)*point);
            if(ring_material(in_ring)) {
                if(expected_interference){std::cout<<"Pair "<<pinion_teeth<<"/"<<ring_teeth<<": expected interference detected\n";return;}
                std::cerr<<"interference pair="<<pinion_teeth<<"/"<<ring_teeth<<" shift="<<ring_shift
                    <<" phase="<<phase<<" pinion_point="<<point<<" ring_point="<<in_ring<<'\n';
                throw std::runtime_error("Pinion enters internal gear material during a complete tooth engagement");
            }
        }
    }
    check(!expected_interference,"Internal pair interference was not detected");
    std::cout<<"Pair "<<pinion_teeth<<"/"<<ring_teeth<<" x_ring="<<ring_shift<<" a="<<distance
        <<" contact_ratio="<<contact_ratio<<": complete tooth engagement sampled without interference\n";
}
}
int main(){try{
    // Published KHK example, Table 1, Brian Dengel, December 2019.
    const double a=20*pi/180;
    const double working=internal_detail::inverse_involute(involute(a)+2*.516*std::tan(a)/(24-16));
    // The published rounded involute and angle differ by 0.00027 degrees.
    // Check that table at its observed rounding accuracy, then check our own
    // working geometry against the exact defining equation in every case.
    near(involute(working),.061857,5e-7);
    near(internal_detail::inverse_involute(.061857)*180/pi,31.321258,5e-4);
    near((24-16)*3*.5*std::cos(a)/std::cos(working),13.2,1e-4);
    for(unsigned teeth:{60u,100u})for(double module:{.1,2.,10.})for(double shift:{-.2,0.,.4}){
        InternalParameters p;p.gear.teeth=teeth;p.gear.module=module;p.gear.shift=shift;
        p.rim_thickness=3*module;profile_case(p);
    }
    for(double cutter_shift:{-.1,.25})for(double backlash:{0.,.12}){
        InternalParameters p;p.gear.teeth=80;p.cutter_teeth=36;p.cutter_shift=cutter_shift;
        p.gear.cutter_radius=.2;
        p.gear.thickness_reduction=backlash;profile_case(p);
    }
    for(unsigned pinion:{30u,24u})for(double shift:{0.,.4})pair_case(pinion,60,shift);
    pair_case(20,60,0,true);
    std::cout<<"Internal analytic envelope, tangent join, pitch-space width, bounded cubic fits and independent sampled cutter sweep passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
