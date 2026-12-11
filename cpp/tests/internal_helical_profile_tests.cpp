#include <zima/document/internal_gear_geometry.hpp>
#include <zima/document/gear_pair.hpp>
#include <array>
#include <iostream>
#include <stdexcept>
using namespace zima::document::gear_geometry;
namespace {
void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
void near(double a,double b,double tolerance=1e-8){check(std::abs(a-b)<tolerance,"Internal helical equation mismatch");}
}
int main(){try{
    unsigned count=0;
    for(double beta:{0.,-25.,25.,40.})for(unsigned teeth:{60u,80u})for(double shift:{0.,.3}) {
        Parameters p;p.kind=Kind::InternalHelical;p.helix_degrees=beta;p.teeth=teeth;p.shift=shift;p.cutter_radius=.2;
        InternalProfile profile({p,30,.1,6});
        const double cb=std::cos(beta*pi/180),an=p.pressure_degrees*pi/180;
        near(2*profile.r,p.module*teeth/cb);near(std::tan(profile.alpha),std::tan(an)/cb);
        near(profile.center_distance*std::cos(profile.working_alpha),profile.rb-profile.cutter_rb);
        near(involute(profile.working_alpha)-involute(profile.alpha),2*(shift-.1)*std::tan(an)/(teeth-30));
        near(fixed_center_pair(p,30,.1,profile.center_distance).shift,shift);
        near(profile.ra,profile.r-p.module*(1-shift));
        near(profile.rf,profile.center_distance+profile.cutter_r+p.module*(p.cutter_depth+.1));
        near(norm(profile.point(true,1)-profile.point(false,0)),0,1e-7);
        // Independent center trajectory of the authored transverse cutter-tip
        // circle. Its envelope normal must be perpendicular to center velocity.
        const auto center=[&](double angle){
            const double a=(double(teeth)/30-1)*angle;
            return Point{profile.center_distance*std::cos(angle)+profile.corner_center.x*std::cos(a)-profile.corner_center.y*std::sin(a),
                -profile.center_distance*std::sin(angle)+profile.corner_center.x*std::sin(a)+profile.corner_center.y*std::cos(a)};};
        for(unsigned i=1;i<40;++i) {
            const double t=double(i)/40,angle=profile.root_first+(profile.root_last-profile.root_first)*t;
            const auto v=profile.point(true,t);const Point normal=Point{v.y,v.x}-center(angle);
            const auto velocity=(center(angle+1e-6)-center(angle-1e-6))*(.5e6);
            near(norm(normal),p.module*p.cutter_radius,1e-8);
            near((normal.x*velocity.x+normal.y*velocity.y)/(norm(normal)*norm(velocity)),0,2e-8);
        }
        // At every regular involute point, the distance from the axis to its
        // normal line is the independently known base-circle radius.
        for(unsigned i=1;i<40;++i) {
            const double t=double(i)/40;
            const auto point=profile.point(false,t);
            const auto tangent=(profile.point(false,t+1e-6)-profile.point(false,t-1e-6))*(.5e6);
            near(std::abs(point.x*tangent.x+point.y*tangent.y)/norm(tangent),profile.rb,2e-6);
        }
        for(bool root:{false,true})for(const auto& segment:root?profile.root:profile.flank)for(unsigned i=0;i<=30;++i) {
            const double t=double(i)/30;
            check(norm(evaluate(segment,t)-profile.point(root,segment.first+(segment.last-segment.first)*t))<=segment.error_bound+1e-10,
                "Internal helical bounded profile lost its error guarantee");
        }
        if(beta==0) {
            auto old=p;old.kind=Kind::Internal;
            const InternalProfile unchanged({old,30,.1,6});
            for(unsigned i=0;i<=40;++i)for(bool root:{false,true}) {
                const auto a=unchanged.point(root,i/40.),b=profile.point(root,i/40.);
                check(a.x==b.x&&a.y==b.y,"Zero-helix profile differs from existing spur geometry");
            }
        }
        ++count;
    }
    Parameters invalid;invalid.kind=Kind::Internal;invalid.teeth=60;invalid.helix_degrees=25;
    bool rejected=false;try{InternalProfile profile({invalid,30,0,6});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"An old spur definition silently acquired helical semantics");
    std::cout<<"PASS "<<count<<" internal helical profile equations, exact spur limit, cutter envelope and bounded native curves\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
