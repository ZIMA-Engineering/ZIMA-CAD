#include <zima/assembly/planar_motion_input.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::assembly {
namespace {
using kernel::Vec3;
Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 scale(Vec3 a,double s){return {a.x*s,a.y*s,a.z*s};}
double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
std::optional<Vec3> unit(Vec3 p){const auto n=std::hypot(p.x,p.y,p.z);if(!finite(p)||!std::isfinite(n)||n<=1e-14)return {};return scale(p,1/n);}
}
PlanarMotionInput::PlanarMotionInput(const AssemblySession& session,PreparedPlanarMotion& motion,kernel::RigidTransform parent)
    :session_(&session),motion_(&motion),parent_(parent) {
    if(!parent_.valid())throw std::invalid_argument("Invalid motion display frame");
}
void PlanarMotionInput::set_increments(double linear,double angular) {
    if(active()||!std::isfinite(linear)||!std::isfinite(angular)||linear<0||angular<0)throw std::invalid_argument("Invalid manual motion increments");
    linear_increment_=linear;angular_increment_=angular;
}
std::optional<MotionInputHandle> PlanarMotionInput::handle(double radius) const {
    if(!motion_->source_current(*session_)||!std::isfinite(radius)||radius<=0)return {};
    const auto& d=motion_->definition();const auto& j=d.joints[d.driven_joint];
    const auto& poses=motion_->planar_poses();const auto& a=poses[j.first.body];
    const auto& b=poses[j.second.body];const auto point=a.point(j.first.local);
    const auto world=parent_*motion_->plane_frame();
    MotionInputHandle out;out.center=world.point({point[0],point[1],0});out.normal=world.direction({0,0,1});
    out.angular=j.kind==mechanisms::JointKind::Revolute;
    out.value=motion_->input();out.lower=j.lower;out.upper=j.upper;
    // The displayed moving member may be the first native joint support.
    if(d.bodies[j.second.body].grounded){out.value=-out.value;out.lower=j.upper?std::optional{-*j.upper}:std::nullopt;out.upper=j.lower?std::optional{-*j.lower}:std::nullopt;}
    if(out.angular) {
        // A ground support may be either side of the native relation. Keep the
        // visible grip on the moving member and account for its signed input.
        const auto angle=d.bodies[j.second.body].grounded?a.angle:b.angle;
        out.direction=world.direction({std::cos(angle),std::sin(angle),0});
        out.position=add(out.center,scale(out.direction,radius));
    }else {
        const double c=std::cos(a.angle),s=std::sin(a.angle);
        out.direction=world.direction({c*j.axis[0]-s*j.axis[1],s*j.axis[0]+c*j.axis[1],0});
        const auto p=d.bodies[j.second.body].grounded?point:b.point(j.second.local);out.position=world.point({p[0],p[1],0});
    }
    return out;
}
std::optional<double> PlanarMotionInput::sample(Vec3 origin,Vec3 direction) const {
    return sample_motion_input(frame_,radial_tolerance_,origin,direction);
}
std::optional<double> sample_motion_input(const MotionInputHandle& frame_,double radial_tolerance_,Vec3 origin,Vec3 direction) {
    const auto ray=unit(direction);if(!finite(origin)||!ray)return {};
    const auto w=sub(origin,frame_.center);
    if(frame_.angular) {
        const double denominator=dot(*ray,frame_.normal);
        if(std::abs(denominator)<1e-8)return {};
        const double t=-dot(w,frame_.normal)/denominator;if(!std::isfinite(t)||t<0)return {};
        const auto p=add(w,scale(*ray,t));
        const auto u=dot(p,frame_.direction),v=dot(p,cross(frame_.normal,frame_.direction));
        if(!std::isfinite(u)||!std::isfinite(v)||std::hypot(u,v)<=radial_tolerance_)return {};
        return std::atan2(v,u);
    }
    // Closest point of the exact directed guide to the forward camera ray.
    const double b=dot(*ray,frame_.direction),denominator=1-b*b;
    if(denominator<1e-10)return {};
    const double along=dot(w,frame_.direction),forward=dot(w,*ray);
    const double s=(along-b*forward)/denominator,t=b*s-forward;
    if(!std::isfinite(s)||!std::isfinite(t)||t<0)return {};
    return s;
}
bool PlanarMotionInput::begin(Vec3 origin,Vec3 direction,double radius,double tolerance) {
    if(active()||!std::isfinite(tolerance)||tolerance<=0)return false;
    const auto current=handle(radius);if(!current)return false;
    frame_=*current;radial_tolerance_=tolerance;
    const auto hit=sample(origin,direction);if(!hit)return false;
    const auto& d=motion_->definition();const auto& j=d.joints[d.driven_joint];
    sense_=d.bodies[j.second.body].grounded?-1.:1.;
    saved_=motion_->capture_pose();last_=*hit;anchored_=true;step_.reset(motion_->input(),frame_.angular?angular_increment_:linear_increment_);return true;
}
MotionInputResult PlanarMotionInput::move(Vec3 origin,Vec3 direction) {
    if(!active())return {};
    if(!motion_->source_current(*session_))return {MotionInputStatus::SourceChanged,{}};
    const auto hit=sample(origin,direction);
    if(!hit){anchored_=false;return {MotionInputStatus::InvalidRay,{}};}
    if(!anchored_){last_=*hit;anchored_=true;return {MotionInputStatus::Unchanged,{}};}
    const double raw=*hit-last_;last_=*hit;
    const double delta=frame_.angular?std::atan2(std::sin(raw),std::cos(raw)):raw;
    // An exactly opposite sample cannot establish a winding direction.
    if(frame_.angular&&std::abs(std::abs(delta)-std::numbers::pi)<1e-10)
        return {MotionInputStatus::InvalidRay,{}};
    const double before=motion_->input(),requested=step_.advance(sense_*delta,before);
    const auto& d=motion_->definition();const auto& j=d.joints[d.driven_joint];
    double target=requested;if(j.lower)target=std::max(target,*j.lower);if(j.upper)target=std::min(target,*j.upper);
    step_.limited(requested,target);
    const auto result=motion_->move_to(*session_,target);
    if(result.source_changed)return {MotionInputStatus::SourceChanged,{}};
    if(!result.valid())return {MotionInputStatus::Rejected,result.motion};
    return {target!=requested?MotionInputStatus::AtLimit:motion_->input()==before?MotionInputStatus::Unchanged:MotionInputStatus::Moved,result.motion};
}
bool PlanarMotionInput::finish(bool cancel) {
    if(!active())return false;
    const bool valid=motion_->source_current(*session_)&&(!cancel||motion_->restore_pose(*session_,*saved_));
    saved_.reset();anchored_=false;return valid;
}
} // namespace zima::assembly
