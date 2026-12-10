#include <zima/mechanisms/flexibility.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::mechanisms {
namespace {
using kernel::Vec3;
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
double norm(Vec3 p){return std::hypot(p.x,p.y,p.z);}
// Stable exact zero limits; small nonzero angles retain their sign and curvature.
double sinc(double a) {
    if(std::abs(a)>1e-4)return std::sin(a)/a;
    const double b=a*a;return 1-b/6+b*b/120-b*b*b/5040;
}
Vec3 neutral(double s,double k) {
    const double a=k*s,half=sinc(a/2);
    return {s*sinc(a),s*a*.5*half*half,0};
}
kernel::RigidTransform end_frame(const FlexibilityDefinition& d,double value) {
    kernel::RigidTransform local;
    if(d.kind==FlexibilityKind::HelicalSpring)local.translation={d.length+value,0,0};
    else {
        const double a=value*std::numbers::pi/180.,c=std::cos(a),s=std::sin(a);
        local.rotation={c,-s,0,s,c,0,0,0,1};local.translation=neutral(d.length,a/d.length);
    }
    return d.frame*local;
}
}
PreparedFlexibility::PreparedFlexibility(FlexibilityDefinition definition,std::vector<FlexibilitySample> samples,std::vector<CoilSectionWeight> sections)
    :definition_(std::move(definition)),source_(std::move(samples)),local_(source_),output_(source_),trial_(source_),coil_sections_(std::move(sections)) {
    const auto& d=definition_;
    if((d.kind!=FlexibilityKind::HelicalSpring&&d.kind!=FlexibilityKind::LeafSpring)||!d.frame.valid()||
        !std::isfinite(d.length)||d.length<=1e-9||source_.empty()||
        (d.lower&&(!std::isfinite(*d.lower)||*d.lower>0))||
        (d.upper&&(!std::isfinite(*d.upper)||*d.upper<0)))
        throw std::invalid_argument("Invalid flexibility definition or nominal range");
    bool deforming=false;
    for(auto& sample:local_) {
        if(!finite(sample.point)||!finite(sample.normal)||norm(sample.normal)<1e-12||
                (sample.role!=FlexibilityRole::Fixed&&sample.role!=FlexibilityRole::Moving&&sample.role!=FlexibilityRole::Deforming))
            throw std::invalid_argument("Invalid flexibility region sample");
        sample.point=d.frame.inverse_point(sample.point);sample.normal=d.frame.inverse_direction(sample.normal);
        if(sample.role==FlexibilityRole::Deforming) {
            deforming=true;
            // A coil's wire section may extend past its centreline endpoints.
            // The authored axial affine map remains valid there; clipping it
            // would tear the end section. A leaf retains its finite bend span.
            if(d.kind==FlexibilityKind::LeafSpring&&
                    (sample.point.x < -1e-8 || sample.point.x>d.length+1e-8))
                throw std::invalid_argument("Deforming region exceeds its attachment span");
        }
    }
    if(!deforming)throw std::invalid_argument("Flexibility has no deforming region");
    if(!coil_sections_.empty()) {
        bool usable=d.kind==FlexibilityKind::HelicalSpring&&d.lower&&d.upper&&coil_sections_.size()==local_.size();
        if(usable)for(std::size_t i=0;i<local_.size();++i)if(local_[i].role==FlexibilityRole::Deforming) {
            const auto& w=coil_sections_[i];
            usable=usable&&std::isfinite(w.weight)&&w.weight>=0&&w.weight<=1&&finite(w.gradient)&&
                1+*d.lower*w.gradient.x>1e-10&&1+*d.upper*w.gradient.x>1e-10;
        }
        // The existing authored range remains supported even when it cannot
        // accommodate the terminal transition of the section-preserving map.
        if(!usable)coil_sections_.clear();
    }
    // Authored endpoints must be admissible, not silently replaced by nearer
    // stops. Local folding is affine in the control, so endpoint checks cover
    // the complete finite authored interval for every prepared sample.
    if((d.lower&&!move_to(*d.lower).valid)||(d.upper&&!move_to(*d.upper).valid))
        throw std::invalid_argument("Flexibility limit collapses or folds the region");
    reset();
}
FlexibilityResult PreparedFlexibility::move_to(double requested) {
    if(!std::isfinite(requested))return {false,false,coordinate_};
    const auto& d=definition_;double value=requested;
    if(d.lower)value=std::max(value,*d.lower);
    if(d.upper)value=std::min(value,*d.upper);
    const bool limited=value!=requested;
    if(value==0){reset();return {true,limited,0};}
    const double scale=1+value/d.length;
    const double k=value*(std::numbers::pi/180.)/d.length;
    if(d.kind==FlexibilityKind::HelicalSpring&&(!std::isfinite(scale)||scale<=1e-10))return {false,false,coordinate_};
    const auto end=end_frame(d,value);if(!end.valid())return {false,false,coordinate_};
    for(std::size_t i=0;i<local_.size();++i) {
        const auto& input=local_[i];auto& result=trial_[i];
        if(input.role==FlexibilityRole::Fixed){result=source_[i];continue;}
        Vec3 p=input.point,n=input.normal;
        if(d.kind==FlexibilityKind::HelicalSpring) {
            if(input.role==FlexibilityRole::Moving)p.x+=value;
            else if(!coil_sections_.empty()) {
                const auto& w=coil_sections_[i];const double jacobian=1+value*w.gradient.x;
                if(!std::isfinite(jacobian)||jacobian<=1e-10)return {false,false,coordinate_};
                p.x+=value*w.weight;
                const double factor=value*n.x/jacobian;
                n={n.x-factor*w.gradient.x,n.y-factor*w.gradient.y,n.z-factor*w.gradient.z};
            }else {p.x*=scale;n.x/=scale;}
            p=d.frame.point(p);n=d.frame.direction(n);
        }else if(input.role==FlexibilityRole::Moving) {
            p=end.point({p.x-d.length,p.y,p.z});n=end.direction(n);
        }else {
            const double jacobian=1-k*p.y;
            if(!std::isfinite(jacobian)||jacobian<=1e-10)return {false,false,coordinate_};
            const auto center=neutral(p.x,k);const double a=k*p.x,c=std::cos(a),s=std::sin(a);
            p=d.frame.point({center.x-s*p.y,center.y+c*p.y,p.z});
            // Inverse-transpose of the section map, including fibre stretch.
            n=d.frame.direction({c*n.x/jacobian-s*n.y,s*n.x/jacobian+c*n.y,n.z});
        }
        const double length=norm(n);
        if(!finite(p)||!finite(n)||!std::isfinite(length)||length<1e-12)return {false,false,coordinate_};
        result.point=p;result.normal={n.x/length,n.y/length,n.z/length};
    }
    output_.swap(trial_);attachment_=end;coordinate_=value;
    return {true,limited,value};
}
void PreparedFlexibility::reset() {
    std::copy(source_.begin(),source_.end(),output_.begin());
    coordinate_=0;attachment_=end_frame(definition_,0);
}
} // namespace zima::mechanisms
