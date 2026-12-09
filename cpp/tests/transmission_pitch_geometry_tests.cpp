#include <zima/document/gear_pair.hpp>
#include <zima/document/internal_gear_geometry.hpp>
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <string>

// Preparation for exact transmission picking. These checks do not implement a
// transmission command or certify root/tip interference and complete contact.
using namespace zima::document::gear_geometry;
namespace {
double max_error{};
unsigned comparisons{};
void near(double actual,double expected,double scale,const char* context) {
    const double error=std::abs(actual-expected);
    max_error=std::max(max_error,error);++comparisons;
    if(!std::isfinite(actual)||!std::isfinite(expected)||error>1e-10*std::max(1.,scale)) {
        std::cerr<<context<<": "<<actual<<" != "<<expected<<'\n';
        throw std::runtime_error("Independent pitch equation failed");
    }
}
double analytical_thickness(const Parameters& p,double radius) {
    const double beta=p.helix_degrees*pi/180,an=p.pressure_degrees*pi/180;
    const double alpha=std::atan(std::tan(an)/std::cos(beta));
    const double reference=p.module*p.teeth/(2*std::cos(beta));
    const double at_radius=std::acos(reference*std::cos(alpha)/radius);
    // Internal tooth space grows when the shift increases, whereas an external
    // tooth grows. Thickness reduction is a normal reference-circle arc length.
    const double sign=p.kind==Kind::Internal?-1.:1.;
    return radius*(pi/p.teeth+sign*(4*p.shift*std::tan(an)/p.teeth+
        2*(involute(alpha)-involute(at_radius)))-p.thickness_reduction/(reference*std::cos(beta)));
}
double material_from_boundary(Point q,unsigned teeth) {
    const double radius=norm(q);
    return radius*(2*pi/teeth-2*std::atan2(q.x,q.y));
}
}
int main() try {
    std::cout<<std::setprecision(16);
    unsigned external{},internal{},closure{};
    // The first experimental 20-tooth cutter fixture cannot retain its rounded
    // tip. Keep the rejection visible; use the established 30-tooth cutter for
    // the thickness comparison rather than treating an invalid profile as valid.
    {
        Parameters invalid;invalid.kind=Kind::Internal;invalid.module=.5;invalid.teeth=60;invalid.shift=-.15;
        bool rejected=false;
        try { const InternalProfile p({invalid,20,.1,1.5}); }
        catch(const std::invalid_argument& e) { rejected=std::string(e.what())=="Rounded pinion cutter tip intersects its opposite flank"; }
        if(!rejected)throw std::runtime_error("Invalid experimental cutter fixture was accepted");
        std::cout<<"Expected rejection: rounded 20-tooth cutter fixture\n";
    }
    for(double m:{.5,2.,7.})for(unsigned teeth:{20u,40u})
    for(double shift:{-.15,0.,.4})for(double beta:{-25.,0.,25.})for(double allowance:{0.,.07}) {
        Parameters p;p.module=m;p.teeth=teeth;p.shift=shift;p.helix_degrees=beta;p.thickness_reduction=allowance*m;
        const Profile generated(p);
        for(double f:{.1,.5,.9}) {
            const double u=generated.flank_start+f*(generated.flank_end-generated.flank_start);
            const auto q=generated.flank_point(u);
            near(material_from_boundary(q,teeth),analytical_thickness(p,norm(q)),m,"External generated flank");
        }
        ++external;
    }
    for(double m:{.5,2.,7.})for(unsigned teeth:{60u,90u})
    for(double shift:{-.15,0.,.4})for(double allowance:{0.,.07}) {
        Parameters p;p.module=m;p.teeth=teeth;p.shift=shift;p.kind=Kind::Internal;p.thickness_reduction=allowance*m;
        const InternalProfile generated([&] {
            try { return InternalProfile({p,30,0.,3*m}); }
            catch (...) { std::cerr<<"Internal fixture m="<<m<<" teeth="<<teeth<<" shift="<<shift<<" allowance="<<allowance<<'\n';throw; }
        }());
        for(double f:{.1,.5,.9}) {
            const auto q=generated.point(false,f);
            near(material_from_boundary(q,teeth),analytical_thickness(p,norm(q)),m,"Internal generated flank");
        }
        ++internal;
    }
    for(bool internal_pair:{false,true})for(double m:{.5,2.,7.})
    for(double beta: {0.,25.})for(double first_shift:{-.1,.3})for(double second_shift:{0.,.2})
    for(double allowance:{0.,.06})for(double extra_distance:{0.,.05}) {
        if(internal_pair&&beta!=0)continue;
        Parameters first;first.module=m;first.teeth=internal_pair?80:30;first.kind=internal_pair?Kind::Internal:Kind::External;
        first.shift=first_shift;first.helix_degrees=beta;first.thickness_reduction=allowance*m;
        Parameters second=first;second.teeth=20;second.kind=Kind::External;second.shift=second_shift;
        second.helix_degrees=-beta;second.thickness_reduction=.5*allowance*m;
        const double count=double(first.teeth)+(internal_pair?-double(second.teeth):double(second.teeth));
        const double a=m*count/(2*std::cos(beta*pi/180))+extra_distance*m;
        const auto inverse=fixed_center_pair(first,second.teeth,second.shift,a);
        const double rw1=a*first.teeth/count,rw2=a*second.teeth/count;
        const double direct=2*pi*a/count-analytical_thickness(first,rw1)-analytical_thickness(second,rw2);
        // Compare separate tooth/space arc lengths with the existing inverse
        // fixed-centre calculation, including its opposite internal sign.
        const double residual=(internal_pair?-1.:1.)*4*a/count*std::tan(first.pressure_degrees*pi/180)*
            (inverse.shift-first.shift)+2*a/(m*count)*(first.thickness_reduction+second.thickness_reduction);
        near(direct,residual,m,"Working tooth-space closure");
        ++closure;
    }
    // KHK Calculation of Gear Dimensions, table 4.7; published inputs/results
    // are rounded. See the linked source and derivation in the development note.
    Parameters ring;ring.kind=Kind::Internal;ring.module=3;ring.teeth=24;
    const auto published=fixed_center_pair(ring,16,0,13.1683);
    if(std::abs(published.shift-.5)>3e-5||std::abs(published.operating_pressure_degrees-31.0937)>3e-4)
        throw std::runtime_error("KHK table 4.7 rounded example mismatch");
    std::cout<<"PASS external_profiles="<<external<<" internal_profiles="<<internal
        <<" closure_cases="<<closure<<" comparisons="<<comparisons<<" max_error_mm="<<max_error
        <<" khk_shift="<<published.shift<<" khk_angle_deg="<<published.operating_pressure_degrees<<'\n';
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
