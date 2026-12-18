#include <zima/assembly/flexibility_motion_input.hpp>
#include <zima/mechanisms/leaf_deflection.hpp>
#include <numbers>

namespace zima::assembly {
FlexibilityMotionInput::FlexibilityMotionInput(document::PreparedBodyFlexibility& motion,kernel::RigidTransform parent)
    :motion_(&motion),parent_(parent) {
    if(!parent.valid())throw std::invalid_argument("Invalid flexibility display frame");
}
void FlexibilityMotionInput::set_increments(double linear,double angular) {
    if(active()||!std::isfinite(linear)||!std::isfinite(angular)||linear<0||angular<0)throw std::invalid_argument("Invalid manual motion increments");
    linear_increment_=linear;angular_increment_=angular;
}
std::optional<MotionInputHandle> FlexibilityMotionInput::handle(double radius) const {
    if(!motion_->source_current()||!std::isfinite(radius)||radius<=0)return {};
    const auto& d=motion_->definition();const auto frame=parent_*d.frame;
    MotionInputHandle handle;handle.angular=d.kind==mechanisms::FlexibilityKind::SpiralSpring;
    const double units=handle.angular?std::numbers::pi/180.:1.;
    handle.value=motion_->coordinate()*units;
    if(d.lower)handle.lower=*d.lower*units;if(d.upper)handle.upper=*d.upper*units;
    handle.center=frame.translation;handle.normal=frame.direction({0,0,1});
    if(handle.angular) {
        const double a=motion_->coordinate()*std::numbers::pi/180.;
        handle.direction=frame.direction({std::cos(a),std::sin(a),0});
        handle.position=frame.point({radius*std::cos(a),radius*std::sin(a),0});
    }else if(d.kind==mechanisms::FlexibilityKind::LeafSpring) {
        const mechanisms::LeafDeflection bend(d);
        handle.value=bend.displacement(motion_->coordinate());
        handle.lower=bend.lower();handle.upper=bend.upper();
        handle.position=parent_.point(motion_->moving_attachment().translation);
        handle.center=handle.position;
        handle.direction=frame.direction({0,1,0});
    }else {
        handle.direction=frame.direction({1,0,0});
        handle.position=parent_.point(motion_->moving_attachment().translation);
    }
    return handle;
}
bool FlexibilityMotionInput::begin(kernel::Vec3 origin,kernel::Vec3 direction,double radius,double tolerance) {
    if(active()||!std::isfinite(tolerance)||tolerance<=0)return false;
    const auto h=handle(radius);if(!h)return false;
    const auto sample=sample_motion_input(*h,tolerance,origin,direction);if(!sample)return false;
    frame_=*h;radial_tolerance_=tolerance;saved_=motion_->coordinate();last_=*sample;anchored_=true;
    step_.reset(frame_.angular?*saved_:frame_.value,frame_.angular?angular_increment_:linear_increment_);return true;
}
MotionInputStatus FlexibilityMotionInput::move(kernel::Vec3 origin,kernel::Vec3 direction) {
    if(!active())return MotionInputStatus::Inactive;
    if(!motion_->source_current())return MotionInputStatus::SourceChanged;
    const auto sample=sample_motion_input(frame_,radial_tolerance_,origin,direction);
    if(!sample){anchored_=false;return MotionInputStatus::InvalidRay;}
    if(!anchored_){last_=*sample;anchored_=true;return MotionInputStatus::Unchanged;}
    const double raw=*sample-last_;last_=*sample;
    const auto& d=motion_->definition();
    if(d.kind==mechanisms::FlexibilityKind::LeafSpring) {
        const mechanisms::LeafDeflection bend(d);
        const double before=bend.displacement(motion_->coordinate());
        const double requested=step_.advance(raw,before);
        if(!std::isfinite(requested))return MotionInputStatus::Rejected;
        const double target=std::clamp(requested,*frame_.lower,*frame_.upper);
        const bool limited=requested!=target;
        if(target!=before&&!motion_->move_to(bend.angle(target)).valid) {
            step_.limited(requested,before);
            return MotionInputStatus::Rejected;
        }
        // Never feed inverse-trigonometry roundoff back into the step accumulator.
        step_.limited(requested,target);
        return limited?MotionInputStatus::AtLimit:target==before?MotionInputStatus::Unchanged:MotionInputStatus::Moved;
    }
    const double angle=std::atan2(std::sin(raw),std::cos(raw));
    if(frame_.angular&&std::abs(std::abs(angle)-std::numbers::pi)<1e-10)return MotionInputStatus::InvalidRay;
    const double before=motion_->coordinate(),delta=frame_.angular?angle*180/std::numbers::pi:raw;
    const auto proposed=step_.advance(delta,before);
    const auto result=motion_->move_to(proposed);
    if(!result.valid)return MotionInputStatus::Rejected;
    step_.limited(proposed,result.coordinate);
    return result.at_limit?MotionInputStatus::AtLimit:result.coordinate==before?MotionInputStatus::Unchanged:MotionInputStatus::Moved;
}
bool FlexibilityMotionInput::finish(bool cancel) {
    if(!active())return false;
    const bool valid=motion_->source_current()&&(!cancel||motion_->move_to(*saved_).valid);
    saved_.reset();anchored_=false;return valid;
}
}
