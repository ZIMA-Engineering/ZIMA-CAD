#include <zima/assembly/pitch_transmission_geometry.hpp>
#include <zima/document/internal_gear_geometry.hpp>
#include <zima/document/sprocket_geometry.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>

namespace zima::assembly {
namespace {
using namespace document::gear_geometry;
using kernel::Vec3;
double dot(Vec3 a,Vec3 b){return kernel::dimension_dot(a,b);}
double norm(Vec3 v){return std::hypot(v.x,v.y,v.z);}
bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
struct FlankInterval {double root,tip,base,first,last;};
FlankInterval flank_interval(const Parameters& p) {
    if(p.kind==Kind::External) {
        const Profile shape(p);
        return {shape.rf,shape.ra,shape.rb,shape.rb*shape.flank_start,shape.rb*shape.flank_end};
    }
    const InternalProfile shape({p,p.pinion_cutter_teeth,p.pinion_cutter_shift,p.rim_thickness});
    const auto coordinate=[&](double t) {
        const auto radius=document::gear_geometry::norm(shape.point(false,t));
        return std::sqrt(std::max(0.,(radius-shape.rb)*(radius+shape.rb)));
    };
    const double a=coordinate(0),b=coordinate(1);
    return {shape.rf,shape.ra,shape.rb,std::min(a,b),std::max(a,b)};
}
}
PitchTransmissionGeometry inspect_pitch_transmission(MechanismPitchTransmissionKind kind,
        const document::NativePitchCircle& first,const document::NativePitchCircle& second,double linear,double angular) {
    const auto fail=[](PitchTransmissionIssue issue,document::gear_geometry::PairPitchIssue gear=PairPitchIssue::None) {
        PitchTransmissionGeometry result;result.issue=issue;result.gear_issue=gear;return result;
    };
    if(!std::isfinite(linear)||linear<=0||!std::isfinite(angular)||angular<=0)return fail(PitchTransmissionIssue::InvalidGeometry);
    for(const auto* circle:{&first,&second})
        if(!finite(circle->center)||!finite(circle->axis)||std::abs(norm(circle->axis)-1)>angular||
                !std::isfinite(circle->radius)||circle->radius<=0||!std::isfinite(circle->axial_min)||
                !std::isfinite(circle->axial_max)||circle->axial_min>circle->axial_max)
            return fail(PitchTransmissionIssue::InvalidGeometry);
    if(norm(kernel::dimension_cross(first.axis,second.axis))>angular)return fail(PitchTransmissionIssue::NonparallelAxes);
    const auto delta=kernel::dimension_sub(second.center,first.center);
    const double axial=dot(delta,first.axis),hand=dot(first.axis,second.axis)<0?-1.:1.;
    const double separation=norm(kernel::dimension_sub(delta,kernel::dimension_scale(first.axis,axial)));
    if(!std::isfinite(separation)||separation<=linear)return fail(PitchTransmissionIssue::InvalidSpacing);
    PitchTransmissionGeometry result;result.center_distance=separation;
    result.axial_overlap=std::min(first.axial_max,axial+std::max(hand*second.axial_min,hand*second.axial_max))-
        std::max(first.axial_min,axial+std::min(hand*second.axial_min,hand*second.axial_max));
    if(kind==MechanismPitchTransmissionKind::ParallelGears) {
        const auto* a=std::get_if<Parameters>(&first.parameters);const auto* b=std::get_if<Parameters>(&second.parameters);
        if(!a||!b)return fail(PitchTransmissionIssue::UnsupportedPair);
        if(result.axial_overlap<=linear)return fail(PitchTransmissionIssue::NoAxialOverlap);
        const auto pitch=parallel_pair_pitch(*a,*b,separation);
        if(pitch.issue!=PairPitchIssue::None)return fail(PitchTransmissionIssue::GearPitch,pitch.issue);
        if(pitch.transverse_backlash < -linear)return fail(PitchTransmissionIssue::NegativeBacklash);
        try {
            const auto one=flank_interval(*a),two=flank_interval(*b);
            const bool internal=a->kind==Kind::Internal||b->kind==Kind::Internal;
            const auto& ring=a->kind==Kind::Internal?one:two;
            const auto& pinion=a->kind==Kind::Internal?two:one;
            if(internal?(separation+pinion.tip>ring.root+linear||separation+pinion.root>ring.tip+linear):
                    (one.tip+two.root>separation+linear||two.tip+one.root>separation+linear))
                return fail(PitchTransmissionIssue::RootTipInterference);
            const double sine=std::sin(pitch.operating_pressure_degrees*std::numbers::pi/180);
            const double origin_one=pitch.first_working_radius*sine,origin_two=pitch.second_working_radius*sine;
            const double low_one=one.first-origin_one,high_one=one.last-origin_one;
            const double low_two=internal?two.first-origin_two:origin_two-two.last;
            const double high_two=internal?two.last-origin_two:origin_two-two.first;
            const double length=std::min(high_one,high_two)-std::max(low_one,low_two);
            if(!std::isfinite(length)||length<=linear)return fail(PitchTransmissionIssue::NoToothContact);
            result.transverse_contact_ratio=length/(2*std::numbers::pi*one.base/a->teeth);
            result.overlap_contact_ratio=result.axial_overlap*std::abs(std::sin(a->helix_degrees*std::numbers::pi/180))/(std::numbers::pi*a->module);
        }catch(const std::invalid_argument&) {return fail(PitchTransmissionIssue::InvalidGeometry);}
        result.same_axis_rate_ratio=pitch.same_axis_rate_ratio;
        result.first_working_radius=pitch.first_working_radius;result.second_working_radius=pitch.second_working_radius;
        result.transverse_backlash=pitch.transverse_backlash;
    }else if(kind==MechanismPitchTransmissionKind::RollerChain) {
        const auto* a=std::get_if<Parameters>(&first.parameters);
        const auto* b=std::get_if<Parameters>(&second.parameters);
        if(!a||!b||a->kind!=Kind::Sprocket||b->kind!=Kind::Sprocket)
            return fail(PitchTransmissionIssue::UnsupportedPair);
        if(a->chain_size!=b->chain_size)return fail(PitchTransmissionIssue::ProfileMismatch);
        if(std::abs(axial)>linear)return fail(PitchTransmissionIssue::NoncoplanarGrooves);
        try {
            const document::sprocket::Profile one(*a),two(*b);
            if(separation<=one.tip+two.tip+linear)return fail(PitchTransmissionIssue::InvalidSpacing);
            result.first_working_radius=one.pitch;result.second_working_radius=two.pitch;
            // Each tooth advances exactly one link. Pitch radii are not proportional to tooth counts.
            result.same_axis_rate_ratio=double(a->teeth)/b->teeth;
        }catch(const std::invalid_argument&) {return fail(PitchTransmissionIssue::InvalidGeometry);}
    }else if(kind==MechanismPitchTransmissionKind::OpenVBelt||kind==MechanismPitchTransmissionKind::CrossedVBelt) {
        const auto* a=std::get_if<document::v_pulley_geometry::Parameters>(&first.parameters);
        const auto* b=std::get_if<document::v_pulley_geometry::Parameters>(&second.parameters);
        if(!a||!b)return fail(PitchTransmissionIssue::UnsupportedPair);
        if(a->profile!=b->profile)return fail(PitchTransmissionIssue::ProfileMismatch);
        if(std::abs(axial)>linear)return fail(PitchTransmissionIssue::NoncoplanarGrooves);
        try {
            const auto one=document::v_pulley_geometry::dimensions(*a),two=document::v_pulley_geometry::dimensions(*b);
            // Coplanar pulleys must have separate rim envelopes. This also
            // guarantees non-degenerate external/internal pitch tangents.
            if(separation<=one.outer_radius+two.outer_radius+linear)return fail(PitchTransmissionIssue::InvalidSpacing);
            result.first_working_radius=one.datum_radius;result.second_working_radius=two.datum_radius;
            result.same_axis_rate_ratio=(kind==MechanismPitchTransmissionKind::CrossedVBelt?-1.:1.)*one.datum_radius/two.datum_radius;
        }catch(const std::invalid_argument&) {return fail(PitchTransmissionIssue::InvalidGeometry);}
    }else return fail(PitchTransmissionIssue::UnsupportedPair);
    for(double number:{result.same_axis_rate_ratio,result.first_working_radius,result.second_working_radius,
            result.transverse_backlash,result.transverse_contact_ratio,result.overlap_contact_ratio})
        if(!std::isfinite(number))return fail(PitchTransmissionIssue::InvalidGeometry);
    result.issue=PitchTransmissionIssue::None;return result;
}
}
