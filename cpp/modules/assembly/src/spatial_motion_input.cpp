#include <zima/assembly/spatial_motion_input.hpp>
#include <algorithm>
#include <numbers>

namespace zima::assembly {
namespace {
using kernel::Vec3;
Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 scale(Vec3 a,double b){return {a.x*b,a.y*b,a.z*b};}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
}
SpatialMotionInput::SpatialMotionInput(const AssemblySession& s,PreparedSpatialMotion& m,kernel::RigidTransform parent)
    :session_(&s),motion_(&m),parent_(parent),joint_(m.definition().driven_joint) {
    if(!parent.valid())throw std::invalid_argument("Invalid motion display frame");
}
bool SpatialMotionInput::select_joint(std::size_t index) {
    if(active()||index>=motion_->definition().joints.size()||motion_->definition().joints[index].fixed)return false;
    joint_=index;return true;
}
void SpatialMotionInput::set_increments(double linear,double angular) {
    if(active()||!std::isfinite(linear)||!std::isfinite(angular)||linear<0||angular<0)throw std::invalid_argument("Invalid manual motion increments");
    linear_increment_=linear;angular_increment_=angular;
}
std::optional<MotionInputHandle> SpatialMotionInput::handle(double radius) const {
    return handle(joint_,radius);
}
std::optional<MotionInputHandle> SpatialMotionInput::handle(std::size_t index,double radius) const {
    if(!motion_->source_current(*session_)||!std::isfinite(radius)||radius<=0)return {};
    const auto& d=motion_->definition();if(index>=d.joints.size()||d.joints[index].fixed)return {};
    const auto& j=d.joints[index];const auto& poses=motion_->body_poses();
    MotionInputHandle h;h.angular=j.kind==mechanisms::JointKind::Revolute;
    h.value=motion_->coordinate(index);h.lower=motion_->limits(index).lower;h.upper=motion_->limits(index).upper;
    h.center=parent_.point(poses[j.parent].point(j.point));h.normal=parent_.direction(poses[j.parent].direction(j.direction));
    if(h.angular) {
        const auto initial_axis=d.bodies[j.parent].construction.direction(j.direction);
        auto radial=cross(initial_axis,std::abs(initial_axis.z)<.9?Vec3{0,0,1}:Vec3{0,1,0});
        radial=scale(radial,1/std::hypot(radial.x,radial.y,radial.z));
        h.direction=parent_.direction(poses[j.child].direction(d.bodies[j.child].construction.inverse_direction(radial)));
        h.position=add(h.center,scale(h.direction,radius));
    }else {
        h.direction=h.normal;h.position=add(h.center,scale(h.direction,motion_->coordinate(index)-j.construction_coordinate));
    }
    return h;
}
bool SpatialMotionInput::begin(Vec3 origin,Vec3 direction,double radius,double tolerance) {
    if(active()||!std::isfinite(tolerance)||tolerance<=0)return false;
    const auto h=handle(radius);if(!h)return false;frame_=*h;radial_tolerance_=tolerance;
    const auto sample=sample_motion_input(frame_,tolerance,origin,direction);if(!sample)return false;
    saved_=motion_->capture_pose();last_=*sample;anchored_=true;center_drag_=false;step_.reset(motion_->coordinate(joint_),frame_.angular?angular_increment_:linear_increment_);return true;
}
bool SpatialMotionInput::begin_center(Vec3 origin,Vec3 direction) {
    if(active()||!motion_->source_current(*session_)||!std::isfinite(std::hypot(direction.x,direction.y,direction.z)))return false;
    const auto& joint=motion_->definition().joints[joint_];
    return begin_point(joint.child,motion_->body_poses()[joint.child].inverse().point(motion_->body_poses()[joint.parent].point(joint.point)));
}
bool SpatialMotionInput::begin_point(std::size_t body,Vec3 local) {
    if(active()||!motion_->source_current(*session_)||body>=motion_->body_poses().size()||!std::isfinite(std::hypot(local.x,local.y,local.z)))return false;
    point_body_=body;center_local_=local;saved_=motion_->capture_pose();center_drag_=true;return true;
}
bool SpatialMotionInput::begin_frame_rotation(std::size_t body,const kernel::RigidTransform& local,
        std::size_t axis,Vec3 origin,Vec3 direction,double radius) {
    if(active()||axis>=3||!local.valid()||!std::isfinite(radius)||radius<=0||
        !motion_->source_current(*session_)||body>=motion_->body_poses().size())return false;
    const std::array<Vec3,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
    frame_local_=local;frame_start_=motion_->body_poses()[body]*local;
    const auto world=parent_*frame_start_;
    frame_.angular=true;frame_.center=world.translation;frame_.normal=world.direction(axes[axis]);
    frame_.direction=world.direction(axes[(axis+1)%3]);frame_.position=add(frame_.center,scale(frame_.direction,radius));
    radial_tolerance_=radius*1e-6;
    const auto sample=sample_motion_input(frame_,radial_tolerance_,origin,direction);if(!sample)return false;
    point_body_=body;saved_=motion_->capture_pose();last_=*sample;anchored_=true;frame_angle_=0;frame_rotation_drag_=true;return true;
}
MotionInputResult SpatialMotionInput::move(Vec3 origin,Vec3 direction) {
    if(!active())return {};
    if(!motion_->source_current(*session_))return {MotionInputStatus::SourceChanged,{}};
    if(center_drag_) {
        const auto inverse=parent_.inverse();
        const auto result=motion_->move_point(*session_,point_body_,center_local_,inverse.point(origin),inverse.direction(direction));
        return {result.source_changed?MotionInputStatus::SourceChanged:result.valid()?MotionInputStatus::Moved:MotionInputStatus::Rejected,result.motion};
    }
    const auto sample=sample_motion_input(frame_,radial_tolerance_,origin,direction);
    if(!sample){anchored_=false;return {MotionInputStatus::InvalidRay,{}};}
    if(!anchored_){last_=*sample;anchored_=true;return {MotionInputStatus::Unchanged,{}};}
    const auto raw=*sample-last_;last_=*sample;
    const auto delta=frame_.angular?std::atan2(std::sin(raw),std::cos(raw)):raw;
    if(frame_.angular&&std::abs(std::abs(delta)-std::numbers::pi)<1e-10)return {MotionInputStatus::InvalidRay,{}};
    if(frame_rotation_drag_) {
        frame_angle_+=delta;
        const auto axis=parent_.inverse_direction(frame_.normal);
        const auto angle=manual_motion_step(frame_angle_,0.,angular_increment_);
        const double c=std::cos(angle),s=std::sin(angle);
        const auto turn=[&](Vec3 p){return add(add(scale(p,c),scale(cross(axis,p),s)),
            scale(axis,(axis.x*p.x+axis.y*p.y+axis.z*p.z)*(1-c)));};
        const auto x=turn(frame_start_.direction({1,0,0})),y=turn(frame_start_.direction({0,1,0})),z=turn(frame_start_.direction({0,0,1}));
        const kernel::RigidTransform target{{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},frame_start_.translation};
        const auto result=motion_->move_frame(*session_,point_body_,frame_local_,target);
        return {result.source_changed?MotionInputStatus::SourceChanged:result.valid()?MotionInputStatus::Moved:MotionInputStatus::Rejected,result.motion};
    }
    const auto before=motion_->coordinate(joint_),requested=step_.advance(delta,before);double target=requested;
    const auto& limits=motion_->limits(joint_);
    if(limits.lower)target=std::max(target,*limits.lower);if(limits.upper)target=std::min(target,*limits.upper);
    step_.limited(requested,target);
    const auto result=motion_->move_joint(*session_,joint_,target);
    if(result.source_changed)return {MotionInputStatus::SourceChanged,{}};
    if(!result.valid())return {MotionInputStatus::Rejected,result.motion};
    return {target!=requested?MotionInputStatus::AtLimit:motion_->coordinate(joint_)==before?MotionInputStatus::Unchanged:MotionInputStatus::Moved,result.motion};
}
bool SpatialMotionInput::finish(bool cancel) {
    if(!active())return false;
    const bool valid=motion_->source_current(*session_)&&(!cancel||motion_->restore_pose(*session_,*saved_));
    saved_.reset();anchored_=false;center_drag_=false;frame_rotation_drag_=false;return valid;
}
}
