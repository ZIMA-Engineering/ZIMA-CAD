#include <zima/assembly/gear_alignment.hpp>
#include <zima/assembly/native_pitch_reference.hpp>
#include <zima/document/mech_gear.hpp>
#include <charconv>
#include <zima/document/internal_gear_geometry.hpp>
#include <zima/document/sprocket_geometry.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <map>
#include <numeric>

namespace zima::assembly {
namespace {
using namespace document::gear_geometry;
using kernel::Vec3;
double dot(Vec3 a,Vec3 b){return kernel::dimension_dot(a,b);}
double norm(Vec3 v){return std::hypot(v.x,v.y,v.z);}
bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
struct FlankInterval {double root,tip,base,first,last,half_space;};
FlankInterval flank_interval(const Parameters& p) {
    if(p.kind==Kind::External) {
        const Profile shape(p);
        return {shape.rf,shape.ra,shape.rb,shape.rb*shape.flank_start,shape.rb*shape.flank_end,shape.phase+involute(shape.alpha)};
    }
    const InternalProfile shape({p,p.pinion_cutter_teeth,p.pinion_cutter_shift,p.rim_thickness});
    const auto coordinate=[&](double t) {
        const auto radius=document::gear_geometry::norm(shape.point(false,t));
        return std::sqrt(std::max(0.,(radius-shape.rb)*(radius+shape.rb)));
    };
    const double a=coordinate(0),b=coordinate(1);
    const double u=(std::sqrt((shape.r-shape.rb)*(shape.r+shape.rb))-
        shape.center_distance*std::sin(shape.working_alpha))/shape.cutter_rb;
    const auto p0=shape.point(false,(u-shape.flank_first)/(shape.flank_last-shape.flank_first));
    return {shape.rf,shape.ra,shape.rb,std::min(a,b),std::max(a,b),std::atan2(p0.x,p0.y)};
}
}
std::optional<GearJointPair> match_gear_joints(const AssemblyDocument& doc,
        const PlanarMechanismDefinition& m,const MechanismPitchTransmission& pitch,
        const std::array<document::NativePitchCircle,2>& circles) {
    if(pitch.kind!=MechanismPitchTransmissionKind::ParallelGears||m.kinematics!=MechanismKinematics::Spatial)
        return {};
    // Collapse rigid links and all grounded members into bearing groups.
    // Axis selection order is independent of the direction of the joint tree.
    const std::size_t ground=m.components.size();
    std::vector<std::size_t> groups(ground+1);
    std::iota(groups.begin(),groups.end(),0);
    std::map<std::string,std::size_t> members;
    for(std::size_t i=0;i<ground;++i) {
        const auto& c=m.components[i];
        if(!members.emplace(c.occurrence_id,i).second)return {};
        if(c.grounded)groups[i]=ground;
    }
    const auto group=[&](std::size_t i){while(i!=groups[i])i=groups[i];return i;};
    const auto body=[&](const MateReference& r) {
        if(r.instance_path.occurrence_ids.empty())return ground;
        const auto it=members.find(r.instance_path.occurrence_ids.front());
        return it==members.end()?ground+1:it->second;
    };
    struct Edge {const MechanismJoint* joint;std::size_t a,b;const MateReference *one,*two;};
    std::vector<Edge> edges;
    for(const auto& j:m.joints) {
        const auto* row=j.placement_reference?doc.find_placement_reference(*j.placement_reference):nullptr;
        if(!row&&!j.references)return {};
        const auto& a=row?row->component_reference:j.references->first;
        const auto& b=row?row->target_reference:j.references->second;
        const auto i=body(a),k=body(b);
        if(i>ground||k>ground)return {};
        if(j.kind==MechanismJointKind::Fixed)groups[group(i)]=group(k);
        else edges.push_back({&j,i,k,&a,&b});
    }
    std::array<std::size_t,2> wheels;
    for(int side=0;side<2;++side) {
        const auto& support=side?pitch.second:pitch.first;
        const auto path=InstancePath::decode(support.reference.instance_path.get());
        if(path.occurrence_ids.size()!=1)return {};
        const auto it=members.find(path.occurrence_ids.front());
        if(it==members.end())return {};
        wheels[side]=group(it->second);
    }
    if(wheels[0]==wheels[1])return {};
    std::vector<std::vector<std::size_t>> links(groups.size());
    for(std::size_t i=0;i<edges.size();++i) {
        auto& e=edges[i];e.a=group(e.a);e.b=group(e.b);
        links[e.a].push_back(i);links[e.b].push_back(i);
    }
    struct Bearing {std::string id;std::size_t carrier;bool reversed;};
    std::array<std::vector<Bearing>,2> found;
    std::vector<std::size_t> queue{group(ground)};
    std::vector<bool> reached(groups.size()),used(edges.size());
    reached[queue.front()]=true;
    for(std::size_t n=0;n<queue.size();++n)for(const auto i:links[queue[n]]) {
        if(used[i])continue;
        used[i]=true;
        const auto& edge=edges[i];
        const auto parent=queue[n],child=edge.a==parent?edge.b:edge.a;
        if(reached[child])return {};
        reached[child]=true;queue.push_back(child);
        if(edge.joint->kind!=MechanismJointKind::Revolute)continue;
        for(int side=0;side<2;++side) {
            if(wheels[side]!=child&&wheels[side]!=parent)continue;
            const auto coaxial=[&](const MateReference& r) {
                const auto resolved=doc.resolve_axis(r);
                if(resolved.status!=MateStatus::Valid)return false;
                const auto& axis=resolved.axis;
                const auto& c=circles[side];
                return norm(axis.direction)>1.e-12&&
                    norm(kernel::dimension_cross(axis.direction,c.axis))<=1.e-10*norm(axis.direction)&&
                    norm(kernel::dimension_cross(kernel::dimension_sub(axis.point,c.center),c.axis))<=1.e-8;
            };
            if(coaxial(*edge.one)&&coaxial(*edge.two))
                found[side].push_back({edge.joint->id,wheels[side]==parent?child:parent,wheels[side]==parent});
        }
    }
    std::optional<GearJointPair> result;
    for(const auto& a:found[0])for(const auto& b:found[1]) {
        if(a.carrier!=b.carrier||a.id==b.id)continue;
        if(result)return {}; // Never guess between ambiguous bearings.
        result=GearJointPair{a.id,b.id,a.reversed!=b.reversed};
    }
    return result;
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

bool is_tooth_flank_key(std::string_view key) {
    return key.ends_with(":right-flank")||key.ends_with(":left-flank");
}

struct GearSource {
    struct Wheel {
        document::NativePitchCircle circle;
        std::string cut_id,feature_id,sketch_id,pattern_id;
    };
    std::string document_id;
    std::vector<Wheel> wheels;
};

void capture_gear_source(PartOccurrence& occurrence,const document::PartDocument& part) {
    occurrence.gear_source.reset();
    std::shared_ptr<GearSource> source;
    for(const auto& gear:part.history) {
        if(gear.feature_kind!=document::FeatureKind::MechGear||gear.suppressed)continue;
        const auto* cut=part.find_container(gear.id+":cut");
        if(!cut||cut->suppressed||cut->mech_gear_binding.parent_id!=gear.id||cut->mech_gear_binding.role!="cut")continue;
        auto native=document::resolve_native_pitch_circle(part,gear.id,std::string(document::gear_pitch_centerline_key));
        if(!native.circle||!std::holds_alternative<Parameters>(native.circle->parameters))continue;
        if(!source) {
            source=std::make_shared<GearSource>();
            source->document_id=part.document_id;
        }
        const auto* pattern=part.find_container(gear.id+":pattern");
        source->wheels.push_back({std::move(*native.circle),cut->id,cut->feature_id,cut->feature.sketch_id,
            pattern&&!pattern->suppressed&&pattern->mech_gear_binding.parent_id==gear.id&&
                pattern->mech_gear_binding.role=="pattern"?pattern->id:std::string{}});
    }
    occurrence.gear_source=std::move(source);
}

static std::optional<ToothFlank> decode_flank(document::NativePitchCircle circle,
    const std::string& cut_id,const std::string& feature_id,const std::string& sketch_id,
    bool pattern,std::string_view key) {
    unsigned copy=0;
    if(pattern) {
        constexpr std::string_view prefix="pattern:copy-";
        if(!key.starts_with(prefix))return {};
        key.remove_prefix(prefix.size());
        const auto [end,error]=std::from_chars(key.data(),key.data()+key.size(),copy);
        if(error!=std::errc{}||copy==0||copy>=std::get<Parameters>(circle.parameters).teeth)return {};
        key.remove_prefix(end-key.data());
        const auto source=":mirror:from:"+std::to_string(cut_id.size())+":"+cut_id;
        if(!key.starts_with(source))return {};
        key.remove_prefix(source.size());
    }
    // Consume only an intact, named cutter flank. Split, filleted, root and
    // tooth-tip faces are not equivalent, even if a key mentions the cutter.
    const auto tagged=[](const std::string& id){return std::to_string(id.size())+":"+id;};
    const auto feature="generated:feature-side:"+tagged(feature_id);
    if(!key.starts_with(feature))return {};
    key.remove_prefix(feature.size());
    const bool positive=key.starts_with(":end:");
    if(!positive&&!key.starts_with(":start:"))return {};
    key.remove_prefix(positive?5:7);
    const auto source=sketch_id+":";
    const bool right=key==tagged(source+"right-flank");
    if(!right&&key!=tagged(source+"left-flank"))return {};
    return ToothFlank{std::move(circle),copy,right,positive};
}

std::optional<ToothFlank> resolve_tooth_flank(const AssemblyDocument& doc,
        const document::PartDocument& part,const kernel::FaceReference& face) {
    const auto* child=part.find_container(face.owner_id);
    if(!child||child->suppressed)return {};
    const auto& binding=child->mech_gear_binding;
    const auto* gear=part.find_container(binding.parent_id);
    if(!gear||gear->feature_kind!=document::FeatureKind::MechGear)return {};
    const auto* cut=part.find_container(gear->id+":cut");
    if(!cut||cut->suppressed||cut->mech_gear_binding.parent_id!=gear->id||cut->mech_gear_binding.role!="cut")return {};
    if(child!=cut&&binding.role!="pattern")return {};
    auto pitch=resolve_occurrence_pitch_circle(doc,part,{gear->id,std::string(document::gear_pitch_centerline_key),face.instance_path});
    if(!pitch.value)return {};
    return decode_flank(std::move(pitch.value->circle),cut->id,cut->feature_id,cut->feature.sketch_id,
        binding.role=="pattern",face.semantic_key);
}

std::optional<ToothFlank> resolve_tooth_flank(const AssemblyDocument& doc,const MateReference& ref) {
    if(ref.kind!=MateReferenceKind::Face||ref.instance_path.occurrence_ids.size()!=1||
        ref.owner_id.empty()||!is_tooth_flank_key(ref.semantic_key))return {};
    const auto& id=ref.instance_path.occurrence_ids.front();
    const auto* part=doc.find_occurrence(id);
    if(!part||!part->gear_source||part->source_missing||part->source_kind!=ComponentSourceKind::Part||
        part->derived_copy||part->source_document_id!=part->gear_source->document_id||
        doc.owns_component_result(id)||doc.effectively_suppressed_occurrences().contains(id))return {};
    for(const auto& wheel:part->gear_source->wheels) {
        if(ref.owner_id!=wheel.cut_id&&ref.owner_id!=wheel.pattern_id)continue;
        // Only use the face identity to check survival. All coordinates come
        // from the native circle and the solved component transform.
        if(!std::ranges::any_of(part->calculated_source->mesh.triangle_references,[&](const auto& face){
            return face.owner_id==ref.owner_id&&face.semantic_key==ref.semantic_key&&face.instance_path.empty();
        }))return {};
        const auto& p=part->placement;
        const kernel::RigidTransform frame{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
        if(!frame.valid())return {};
        auto circle=wheel.circle;
        circle.center=frame.point(circle.center);circle.axis=frame.direction(circle.axis);
        circle.radial_x=frame.direction(circle.radial_x);circle.radial_y=frame.direction(circle.radial_y);
        return decode_flank(std::move(circle),wheel.cut_id,wheel.feature_id,wheel.sketch_id,
            ref.owner_id==wheel.pattern_id,ref.semantic_key);
    }
    return {};
}

const char* tooth_fit_error(const ToothFit& fit) {
    if(fit.pitch.issue==PitchTransmissionIssue::NonparallelAxes)return "The wheel axes must be parallel.";
    if(fit.issue==ToothFitIssue::OppositeFlanks)return "Select the opposite flank of the mating gear.";
    if(fit.issue==ToothFitIssue::DifferentWidths||fit.pitch.issue==PitchTransmissionIssue::NoAxialOverlap)
        return "The selected flanks do not overlap axially.";
    if(fit.issue==ToothFitIssue::OutsideContact)return "Pick a flank of the mating gear in the contact zone.";
    if(fit.pitch.issue==PitchTransmissionIssue::GearPitch)
        return "Check module, pressure angle, helix and center distance.";
    if(fit.pitch.issue==PitchTransmissionIssue::NegativeBacklash||fit.pitch.issue==PitchTransmissionIssue::RootTipInterference)
        return "The gears interfere. Check the center distance.";
    return "Check the gear profiles, center distance and axial overlap.";
}

ToothFit align_tooth_flanks(const ToothFlank& a,const ToothFlank& b) {
    using namespace kernel;
    const auto& x=a.gear;const auto& y=b.gear;
    ToothFit result;
    result.pitch=inspect_pitch_transmission(MechanismPitchTransmissionKind::ParallelGears,x,y);
    if(result.pitch.issue!=PitchTransmissionIssue::None)return result;
    const auto& p=std::get<Parameters>(x.parameters);
    const auto& q=std::get<Parameters>(y.parameters);
    if(a.copy>=p.teeth||b.copy>=q.teeth)return result;
    constexpr double rad=std::numbers::pi/180.,full=2*std::numbers::pi,eps=1.e-8;
    const double h=dot(x.axis,y.axis)>0?1.:-1.;
    const double k=p.kind==Kind::Internal?-1.:1.,l=q.kind==Kind::Internal?-1.:1.;
    const double s=a.right?1.:-1.,t=b.right?1.:-1.;
    if(s*t!=h*k*l){result.issue=ToothFitIssue::OppositeFlanks;return result;}
    const auto delta=dimension_sub(y.center,x.center);
    const auto offset=dot(delta,x.axis);
    const auto direction=dimension_scale(dimension_sub(delta,dimension_scale(x.axis,offset)),1/result.pitch.center_distance);
    const auto u=dimension_scale(direction,l),v=dimension_scale(direction,-k);
    const auto width=[](const ToothFlank& f,double beta) {
        auto lo=f.gear.axial_min,hi=f.gear.axial_max;
        // A helical sweep is one surface. Straight gears have independent
        // extrusion faces on either side of the sketch plane.
        if(beta==0.){if(f.positive_width)lo=0.;else hi=0.;}
        return std::pair{lo,hi};
    };
    const auto [a0,a1]=width(a,p.helix_degrees);
    const auto [b0,b1]=width(b,q.helix_degrees);
    double low=std::max(a0,offset+std::min(h*b0,h*b1)),high=std::min(a1,offset+std::max(h*b0,h*b1));
    if(high-low<=eps){result.issue=ToothFitIssue::DifferentWidths;return result;}
    const auto one=flank_interval(p),two=flank_interval(q);
    const double r=result.pitch.first_working_radius,d=result.pitch.second_working_radius;
    const auto alpha=std::acos(std::clamp(one.base/r,0.,1.));
    const auto phase=[&](const ToothFlank& f,Vec3 radial,const FlankInterval& flank,double sign,double kind,double z){
        const auto& c=f.gear;const auto& g=std::get<Parameters>(c.parameters);
        const auto ref=std::acos(std::clamp(flank.base/c.radius,0.,1.));
        const auto az=std::atan2(dot(radial,c.radial_y),dot(radial,c.radial_x));
        return full*f.copy/g.teeth+(1.-sign)*flank.half_space-az+z*std::tan(rad*g.helix_degrees)/c.radius
            -kind*sign*(involute(alpha)-involute(ref));
    };
    // Signed displacement along the line of action equals base radius
    // times phase. Wrap only a full turn, never a tooth pitch.
    const auto mid=std::midpoint(low,high);
    const double shift=s*one.base*std::remainder(phase(a,u,one,s,k,mid),full);
    const double rate=s*one.base*std::tan(rad*p.helix_degrees)/x.radius;
    const auto trim=[&](const FlankInterval& flank,double radius,double sign) {
        double i=(flank.first-radius*std::sin(alpha))*sign,j=(flank.last-radius*std::sin(alpha))*sign;
        if(i>j)std::swap(i,j);
        if(std::abs(rate)<1.e-14)return shift>=i-eps&&shift<=j+eps;
        const double z0=mid+(i-shift)/rate,z1=mid+(j-shift)/rate;
        low=std::max(low,std::min(z0,z1));high=std::min(high,std::max(z0,z1));
        return high-low>eps;
    };
    if(!trim(one,r,k)||!trim(two,d,-l)){result.issue=ToothFitIssue::OutsideContact;return result;}
    const auto line=dimension_add(dimension_scale(u,k*std::sin(alpha)),
        dimension_scale(dimension_cross(x.axis,u),s*std::cos(alpha)));
    const auto pitch=dimension_add(x.center,dimension_scale(u,r));
    const auto contact=[&](double z){return dimension_add(pitch,dimension_add(
        dimension_scale(x.axis,z),dimension_scale(line,shift+rate*(z-mid))));};
    result.start=contact(low);result.end=contact(high);
    result.turn_degrees=std::remainder(-t*shift/two.base-phase(b,v,two,t,l,h*(mid-offset)),full)/rad;
    if(!finite(result.start)||!finite(result.end)||!std::isfinite(result.turn_degrees))return result;
    if(std::abs(result.turn_degrees)<1.e-10)result.turn_degrees=0.;
    result.issue=ToothFitIssue::None;
    return result;
}
}
