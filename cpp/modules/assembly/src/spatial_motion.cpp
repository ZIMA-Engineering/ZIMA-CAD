#include <zima/assembly/spatial_motion.hpp>
#include <zima/assembly/point_support.hpp>
#include <zima/mechanisms/leaf_deflection.hpp>
#include <zima/assembly/mechanism_readiness.hpp>
#include <zima/assembly/native_pitch_reference.hpp>
#include <zima/assembly/pitch_transmission_geometry.hpp>
#include <zima/kernel/inertia.hpp>
#include <zima/kernel/rational_bezier_spans.hpp>
#include <zima/assembly/mechanism_point_attachment.hpp>
#include <zima/kernel/curve_plane_intersection.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <set>

namespace zima::assembly {
namespace {
using kernel::Vec3;
using Frame=kernel::RigidTransform;
using RowKey=std::pair<std::string,std::string>;
constexpr double linear_tolerance=1e-8,angular_tolerance=1e-10;
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 scale(Vec3 a,double b){return {a.x*b,a.y*b,a.z*b};}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
double norm(Vec3 a){return std::hypot(a.x,a.y,a.z);}
[[noreturn]] void fail(MotionPreparationIssue issue,const std::string& id){throw MotionPreparationError(issue,id);}
Vec3 unit(Vec3 p,const std::string& id){const auto n=norm(p);if(!std::isfinite(n)||n<1e-12)fail(MotionPreparationIssue::InvalidFrame,id);return scale(p,1/n);}
Frame frame(const ComponentPlacement& p){return {kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};}
PointSupport retain_point_support(mechanisms::TransmissionDefinition& d,const AssemblyDocument& geometry,
        const ComponentPlacementReference& row,std::size_t component,std::size_t target) {
    auto c=resolve_point_support(geometry,row);
    if(!c)fail(MotionPreparationIssue::MissingReference,row.id);
    if(norm(c->error(c->point))>linear_tolerance)fail(MotionPreparationIssue::InvalidFrame,row.id);
    const auto a=c->inverse?target:component,b=c->inverse?component:target;
    const auto local=d.bodies[a].construction.inverse_point(c->point);
    const auto frame=d.bodies[b].construction;
    d.contacts.push_back([a,b,local,frame,c=*c](const auto& from,const auto& poses) {
        const auto current=frame.point(poses[b].inverse_point(poses[a].point(local)));
        if(norm(c.error(current))>linear_tolerance)return false;
        if(c.travel && from[a].rotation==poses[a].rotation && from[b].rotation==poses[b].rotation) {
            const auto start=frame.point(from[b].inverse_point(from[a].point(local)));
            if((1.-c.travel(start,current))*norm(sub(current,start))>linear_tolerance)return false;
        }
        return true;
    });
    return *c;
}
RowKey key(const PlacementReferenceBinding& b){return {b.occurrence_id,b.row_id};}
}
#include "cam_profile.inc"
#include "placement_motion_inference.inc"
#include "derived_mechanism_definition.inc"
PreparedSpatialMotion::PreparedSpatialMotion(const AssemblySession& session,const std::string& id,
        std::span<const FlexibleMotionSource> flexibility,bool infer_placement,std::span<const PitchMotionSource> pitch_sources,FollowerSources sources)
    :session_(&session),document_(&session.document()),generation_(session.source_geometry_generation()),document_id_(session.document().document_id) {
    const auto& source=session.document();
    mechanism_id_=id;
    const auto found=std::ranges::find(source.mechanisms,id,&PlanarMechanismDefinition::id);
    if(found==source.mechanisms.end())fail(MotionPreparationIssue::MissingDefinition,id);
    try{source.validate_mechanisms();}catch(const std::exception&){fail(MotionPreparationIssue::InvalidDefinition,id);}
    const auto& authored=*found;
    const auto pitch_count=std::ranges::count_if(authored.couplings,[](const auto& c){return c.pitch_transmission.has_value();});
    if(pitch_sources.size()!=2*static_cast<std::size_t>(pitch_count))fail(MotionPreparationIssue::MissingReference,id);
    std::set<std::pair<std::string,bool>> supplied_pitch;
    for(const auto& item:pitch_sources) {
        const auto coupling=std::ranges::find(authored.couplings,item.coupling_id,&MechanismCoupling::id);
        if(!item.source||coupling==authored.couplings.end()||!coupling->pitch_transmission||
                !supplied_pitch.emplace(item.coupling_id,item.second).second)fail(MotionPreparationIssue::MissingReference,item.coupling_id);
        source_generations_.emplace_back(item.source,item.source->data_generation());
    }
    if(flexibility.size()!=authored.flexibility.size())fail(MotionPreparationIssue::MissingReference,id);
    std::set<std::string> prepared_flexibility;
    for(const auto& binding:flexibility) {
        const auto expected=std::ranges::find(authored.flexibility,binding.id,&MechanismFlexibilityBinding::id);
        if(expected==authored.flexibility.end()||*expected!=static_cast<const MechanismFlexibilityBinding&>(binding)||
                !prepared_flexibility.insert(binding.id).second)fail(MotionPreparationIssue::MissingReference,binding.id);
    }
    std::set<std::pair<std::string,std::string>> flexible_bodies;
    const auto prepare_body=[&](const FlexibleMotionSource& binding) {
        const auto* occurrence=source.find_occurrence(binding.occurrence_id);
        if(!occurrence||!binding.source||
                occurrence->source_document_id!=binding.source->document().document_id||
                occurrence->source_kind!=ComponentSourceKind::Part||occurrence->derived_copy||source.owns_component_result(binding.occurrence_id))
            fail(MotionPreparationIssue::MissingComponent,binding.occurrence_id);
        const auto& definitions=binding.source->document().flexibility;
        const auto definition=std::ranges::find(definitions,binding.definition_id,&document::BodyFlexibilityDefinition::id);
        if(definition==definitions.end()||definition->input_id!=binding.input_id)
            fail(MotionPreparationIssue::MissingReference,binding.definition_id);
        if(!flexible_bodies.emplace(binding.occurrence_id,definition->body_id).second||
           (binding.hose_ends&&definition->kind!=mechanisms::FlexibilityKind::Hose))
            fail(MotionPreparationIssue::InvalidDefinition,binding.definition_id);
        std::unique_ptr<document::PreparedBodyFlexibility> motion;
        try{motion=std::make_unique<document::PreparedBodyFlexibility>(*binding.source,*definition);}
        catch(const std::bad_alloc&){throw;}
        catch(const std::exception&){fail(MotionPreparationIssue::MissingReference,binding.definition_id);}
        return std::pair{definition->body_id,std::move(motion)};
    };
    const auto prepare_ends=[&](const FlexibleMotionSource& binding,const auto& bodies) {
        const auto index=[&](const std::string& occurrence) {
            const auto body=std::ranges::find(bodies,occurrence,&mechanisms::TransmissionBody::id);
            if(body==bodies.end())fail(MotionPreparationIssue::MissingComponent,occurrence);
            return std::size_t(body-bodies.begin());
        };
        rolls_.emplace_back();
        const auto& ends=*binding.hose_ends;
        const PreparedHoseEnds links{index(binding.occurrence_id),index(ends.first_occurrence),index(ends.last_occurrence)};
        auto [body,motion]=prepare_body(binding);
        flexible_.push_back({binding.occurrence_id,binding.definition_id,binding.input_id,std::move(body),
            std::size_t(-1),0,0,std::move(motion),links});
    };
    if(infer_placement||std::ranges::any_of(authored.joints,[](const auto& j){return j.kind==MechanismJointKind::Spherical||j.kind==MechanismJointKind::Cylindrical;})){
        const auto inferred=prepare_placement_motion(source,authored);
        for(const auto& binding:flexibility)prepare_ends(binding,definition().bodies);
        if(!flexible_.empty())checkpoint_.emplace(capture_pose());
        if(inferred)prepare_follower(source,*inferred,{});
        else if(authored.follower)prepare_follower(source,*authored.follower,sources);
        return;
    }
    if(authored.kinematics!=MechanismKinematics::Spatial||!mechanism_has_motion_inputs(authored))fail(MotionPreparationIssue::InvalidDefinition,id);
    mechanisms::TransmissionDefinition d;d.independent_inputs=true;
    d.position_tolerance=linear_tolerance;d.angle_tolerance=angular_tolerance;
    std::map<std::string,std::size_t> members;const auto suppressed=source.effectively_suppressed_occurrences();
    for(const auto& member:authored.components) {
        const auto* part=source.find_occurrence(member.occurrence_id);
        if(!part||part->source_missing||suppressed.contains(member.occurrence_id))fail(MotionPreparationIssue::MissingComponent,member.occurrence_id);
        if(part->grounded&&!member.grounded&&!member.release_grounding)fail(MotionPreparationIssue::InvalidGrounding,member.occurrence_id);
        if(!member.grounded&&!part->value_locks.empty())fail(MotionPreparationIssue::UnreleasedConstraint,member.occurrence_id);
        members.emplace(member.occurrence_id,d.bodies.size());d.bodies.push_back({member.occurrence_id,frame(part->placement),member.grounded});
        poses_.emplace_back(member.occurrence_id);
    }
    // Display visibility does not remove an authored support. Resolve hidden
    // immediate members through a private reference carrier; suppression and
    // missing-source validation above still determine actual availability.
    std::optional<AssemblyDocument> hidden_reference_source;
    if(std::ranges::any_of(source.components,[](const auto& c){return !c.visible;})) {
        hidden_reference_source=source;for(auto& c:hidden_reference_source->components)c.visible=true;
    }
    const auto& geometry=hidden_reference_source?*hidden_reference_source:source;
    const auto ground=d.bodies.size();d.bodies.push_back({source.document_id+":mechanism-ground",{},true});
    const auto body=[&](const MateReference& r) {
        if(r.instance_path.occurrence_ids.empty())return ground;
        const auto member=members.find(r.instance_path.occurrence_ids.front());
        if(member==members.end())fail(MotionPreparationIssue::MissingComponent,r.instance_path.occurrence_ids.front());
        return member->second;
    };
    const auto axis=[&](const MateReference& ref) {
        if(!is_axis_reference(ref.kind))fail(MotionPreparationIssue::UnsupportedReference,ref.owner_id);
        auto value=geometry.resolve_axis(ref);if(value.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,ref.owner_id);
        value.axis.direction=unit(value.axis.direction,ref.owner_id);return value.axis;
    };
    std::set<RowKey> consumed,released;
    for(const auto& binding:authored.released_placement_references) {
        const auto* row=source.find_placement_reference(binding);if(!row)fail(MotionPreparationIssue::MissingReference,binding.row_id);
        if(row->lower_limit||row->upper_limit)fail(MotionPreparationIssue::UnsupportedReference,binding.row_id);
        released.insert(key(binding));
    }
    std::map<std::string,std::size_t> joints;std::map<std::size_t,std::size_t> incoming;
    std::vector<MechanismReferencePair> pairs;
    std::vector<const ComponentPlacementReference*> adopted_rows;
    std::vector<std::vector<std::size_t>> adjacency(d.bodies.size());
    for(const auto& joint:authored.joints) {
        MechanismReferencePair pair;const ComponentPlacementReference* adopted=nullptr;
        if(joint.placement_reference) {
            adopted=source.find_placement_reference(*joint.placement_reference);
            if(!adopted)fail(MotionPreparationIssue::MissingReference,joint.placement_reference->row_id);
            if(adopted->mate_type!=MateKind::AxisCoincident||adopted->offset!=0||adopted->lower_limit||adopted->upper_limit||
                adopted->component_reference.instance_path.occurrence_ids.empty()||
                adopted->component_reference.instance_path.occurrence_ids.front()!=joint.placement_reference->occurrence_id)
                fail(MotionPreparationIssue::UnsupportedReference,adopted->id);
            pair={adopted->component_reference,adopted->target_reference};consumed.insert(key(*joint.placement_reference));
        }else pair=*joint.references;
        const auto first=body(pair.first),second=body(pair.second);
        if(first==second)fail(MotionPreparationIssue::InvalidGrounding,joint.id);
        adjacency[first].push_back(pairs.size());adjacency[second].push_back(pairs.size());
        pairs.push_back(std::move(pair));adopted_rows.push_back(adopted);
    }
    // Support selection order is not ownership. Orient the undirected joint
    // forest from its explicitly grounded members. Preserve the final edge
    // of a candidate spherical 4R for exact validation by the motion solver.
    const bool four_r=authored.couplings.empty()&&!authored.follower&&
        std::ranges::all_of(authored.flexibility,[](const auto& b){return b.hose_ends.has_value();})&&
        std::ranges::count_if(authored.joints,[](const auto& j){return j.kind==MechanismJointKind::Revolute;})==4&&
        std::ranges::all_of(authored.joints,[](const auto& j){return j.kind==MechanismJointKind::Revolute||j.kind==MechanismJointKind::Fixed;});
    std::optional<std::size_t> closure;
    std::vector<bool> reached(d.bodies.size()),oriented(pairs.size());std::vector<std::size_t> queue;
    for(std::size_t i=0;i<d.bodies.size();++i)if(d.bodies[i].grounded){reached[i]=true;queue.push_back(i);}
    for(std::size_t at=0;at<queue.size();++at)for(const auto edge:adjacency[queue[at]]) {
        if(oriented[edge])continue;
        auto& pair=pairs[edge];const auto first=body(pair.first),second=body(pair.second);
        const auto child=first==queue[at]?second:first;
        if(reached[child]){
            if(!four_r||closure||d.bodies[child].grounded||authored.joints[edge].kind!=MechanismJointKind::Revolute)
                fail(MotionPreparationIssue::InvalidGrounding,authored.joints[edge].id);
            closure=edge;
        }
        if(first==queue[at])std::swap(pair.first,pair.second);
        oriented[edge]=true;
        if(!reached[child]){reached[child]=true;queue.push_back(child);}
    }
    if(std::ranges::any_of(reached,[](bool value){return !value;}))fail(MotionPreparationIssue::InvalidGrounding,id);
    for(std::size_t joint_index=0;joint_index<authored.joints.size();++joint_index) {
        const auto& joint=authored.joints[joint_index];const auto& pair=pairs[joint_index];const auto* adopted=adopted_rows[joint_index];
        mechanisms::TransmissionJoint j;j.id=joint.id;j.child=body(pair.first);j.parent=body(pair.second);
        j.kind=joint.kind==MechanismJointKind::Prismatic?mechanisms::JointKind::Prismatic:mechanisms::JointKind::Revolute;
        j.fixed=joint.kind==MechanismJointKind::Fixed;j.lower=joint.lower;j.upper=joint.upper;
        if(j.child==j.parent||j.child==ground||d.bodies[j.child].grounded||(!incoming.emplace(j.child,d.joints.size()).second&&!closure))
            fail(MotionPreparationIssue::InvalidGrounding,j.id);
        if(j.fixed) {
            // The chosen native supports identify partners. A rigid connection
            // retains their complete construction offset; it does not snap them.
            for(const auto& ref:{pair.first,pair.second}) {
                if(!is_point_reference(ref.kind)||geometry.resolve_point(ref).status!=MateStatus::Valid)
                    fail(MotionPreparationIssue::MissingReference,ref.owner_id);
            }
        } else {
            const auto moving=axis(pair.first),target=axis(pair.second);
            if(norm(cross(moving.direction,target.direction))>angular_tolerance||norm(cross(sub(moving.point,target.point),target.direction))>linear_tolerance)
                fail(MotionPreparationIssue::InvalidFrame,j.id);
            if(adopted&&norm(sub(moving.direction,scale(target.direction,adopted->flip?-1.:1.)))>angular_tolerance)
                fail(MotionPreparationIssue::InvalidFrame,adopted->id);
            auto direction=target.direction;
            if(joint.coordinate_reference) {
                const auto& binding=*joint.coordinate_reference;const auto* row=source.find_placement_reference(binding);
                if(!row)fail(MotionPreparationIssue::MissingReference,binding.row_id);
                if(members.at(binding.occurrence_id)!=j.child||row->offset_locked||
                    row->mate_type!=(j.kind==mechanisms::JointKind::Revolute?MateKind::PlaneAngle:MateKind::PlaneCoincident))
                    fail(MotionPreparationIssue::UnsupportedReference,row->id);
                Vec3 positive;
                if(j.kind==mechanisms::JointKind::Revolute)positive=unit(geometry.placement_reference_angle_axis(*row),row->id);
                else {
                    const auto plane=geometry.resolve_plane(row->target_reference);
                    if(plane.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,row->id);
                    positive=scale(unit(plane.plane.normal,row->id),row->flip?-1.:1.);
                }
                if(norm(cross(positive,direction))>angular_tolerance)fail(MotionPreparationIssue::InvalidFrame,row->id);
                direction=dot(positive,direction)<0?scale(direction,-1):direction;
                const double factor=j.kind==mechanisms::JointKind::Revolute?std::numbers::pi/180.:1.;
                const auto measured=geometry.measure_placement_reference(*row);
                if(!measured||!std::isfinite(*measured)||std::abs(j.kind==mechanisms::JointKind::Revolute?
                    std::remainder((*measured-row->offset)*factor,2*std::numbers::pi):*measured-row->offset)>
                    (j.kind==mechanisms::JointKind::Revolute?angular_tolerance:linear_tolerance))
                    fail(MotionPreparationIssue::BranchMismatch,row->id);
                j.construction_coordinate=row->offset*factor;
                if(row->lower_limit)j.lower=j.lower?std::max(*j.lower,*row->lower_limit*factor):*row->lower_limit*factor;
                if(row->upper_limit)j.upper=j.upper?std::min(*j.upper,*row->upper_limit*factor):*row->upper_limit*factor;
                consumed.insert(key(binding));
            }
            const auto local=d.bodies[j.parent].construction.inverse();j.point=local.point(target.point);j.direction=local.direction(direction);
        }
        joints.emplace(j.id,d.joints.size());d.joints.push_back(j);
    }
    // Keep only equations proven invariant for this one degree of freedom.
    // Other construction constraints require an explicit definition decision.
    for(const auto& member:authored.components) {
        const auto index=members.at(member.occurrence_id);const auto& part=*source.find_occurrence(member.occurrence_id);
        for(const auto& row:part.placement_references) {
            // Tooth contact indexes the construction pose only. The transmission
            // owns motion. Keep checking the bearing and all other mates.
            if(row.mate_type==MateKind::GearTeeth)continue;
            if(consumed.contains({member.occurrence_id,row.id})||released.contains({member.occurrence_id,row.id}))continue;
            if(row.mate_type==MateKind::PointCoincident&&point_support_pair(row.component_reference.kind,row.target_reference.kind)) {
                retain_point_support(d,geometry,row,body(row.component_reference),body(row.target_reference));
                continue;
            }
            for(const auto& ref:{row.component_reference,row.target_reference}) {
                const auto status=is_axis_reference(ref.kind)?geometry.resolve_axis(ref).status:
                    is_point_reference(ref.kind)?geometry.resolve_point(ref).status:geometry.resolve_plane(ref).status;
                if(status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,row.id);
            }
            const auto a=body(row.component_reference),b=body(row.target_reference);
            if(d.bodies[a].grounded&&d.bodies[b].grounded)continue;
            const auto edge=incoming.find(index);if(edge==incoming.end())fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
            const auto& j=d.joints[edge->second];
            if(a!=j.child||(b!=j.parent&&!(d.bodies[b].grounded&&d.bodies[j.parent].grounded)))
                fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
            if(j.fixed)continue; // Both supports retain their exact relative frame.
            if(row.mate_type!=MateKind::PlaneCoincident||row.lower_limit||row.upper_limit)fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
            const auto pa=geometry.resolve_plane(row.component_reference),pb=geometry.resolve_plane(row.target_reference);
            if(pa.status!=MateStatus::Valid||pb.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,row.id);
            const auto normal=scale(unit(pb.plane.normal,row.id),row.flip?-1.:1.);
            const auto direction=d.bodies[j.parent].construction.direction(j.direction);
            if(norm(sub(unit(pa.plane.normal,row.id),normal))>angular_tolerance||
                std::abs(dot(sub(pa.plane.point,pb.plane.point),normal)-row.offset)>linear_tolerance||
                (j.kind==mechanisms::JointKind::Revolute?norm(cross(normal,direction))>angular_tolerance:std::abs(dot(normal,direction))>angular_tolerance))
                fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
        }
    }
    for(const auto& outside:source.components)if(!members.contains(outside.occurrence_id)&&!suppressed.contains(outside.occurrence_id))
        for(const auto& row:outside.placement_references)if(row.mate_type!=MateKind::GearTeeth)for(const auto* ref:{&row.component_reference,&row.target_reference}) {
            if(ref->instance_path.occurrence_ids.empty())continue;
            const auto member=members.find(ref->instance_path.occurrence_ids.front());
            if(member!=members.end()&&!d.bodies[member->second].grounded)fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
        }
    std::vector<std::size_t> rigid_groups;
    if(pitch_count) {
        rigid_groups.resize(d.bodies.size());
        for(std::size_t i=0;i<rigid_groups.size();++i)rigid_groups[i]=i;
    }
    const auto rigid_group=[&](std::size_t i){while(rigid_groups[i]!=i)i=rigid_groups[i];return i;};
    if(pitch_count) {
        for(std::size_t i=0;i<d.bodies.size();++i)if(d.bodies[i].grounded)rigid_groups[i]=ground;
        for(const auto& j:d.joints)if(j.fixed)rigid_groups[rigid_group(j.child)]=rigid_group(j.parent);
    }
    for(const auto& c:authored.couplings) {
        double value=c.value;const auto first_joint=joints.at(c.first_joint),second_joint=joints.at(c.second_joint);
        if(c.pitch_transmission) {
            const auto& definition=*c.pitch_transmission;
            std::array<document::NativePitchCircle,2> circles;
            std::array<Vec3,2> directions;
            std::array<std::size_t,2> carriers;
            double relative_sign=1.;
            for(unsigned side=0;side<2;++side) {
                const auto& support=side?definition.second:definition.first;
                const auto native=std::ranges::find_if(pitch_sources,[&](const auto& entry){return entry.coupling_id==c.id&&entry.second==bool(side);});
                if(native==pitch_sources.end()||native->source->document().document_id!=support.source_document_id)
                    fail(MotionPreparationIssue::MissingReference,c.id);
                auto resolved=resolve_occurrence_pitch_circle(source,native->source->document(),support.reference,linear_tolerance);
                if(!resolved.value)fail(MotionPreparationIssue::MissingReference,c.id);
                const auto path=InstancePath::decode(support.reference.instance_path.get());
                const auto wheel=members.find(path.occurrence_ids.front());
                const auto& j=d.joints[side?second_joint:first_joint];
                if(wheel==members.end()||j.fixed||j.kind!=mechanisms::JointKind::Revolute)
                    fail(MotionPreparationIssue::UnsupportedReference,c.id);
                // The two pitch rates must share a carrier. On a grounded
                // sun gear the shaft is the child and the wheel is the parent.
                if(rigid_group(wheel->second)==rigid_group(j.child))carriers[side]=rigid_group(j.parent);
                else if(definition.kind==MechanismPitchTransmissionKind::ParallelGears&&
                        rigid_group(wheel->second)==rigid_group(j.parent)) {
                    carriers[side]=rigid_group(j.child);
                    relative_sign=-relative_sign;
                }else fail(MotionPreparationIssue::UnsupportedReference,c.id);
                circles[side]=std::move(resolved.value->circle);
                const auto axis_point=d.bodies[j.parent].construction.point(j.point);
                directions[side]=d.bodies[j.parent].construction.direction(j.direction);
                if(norm(cross(circles[side].axis,directions[side]))>angular_tolerance||
                        norm(cross(sub(circles[side].center,axis_point),directions[side]))>linear_tolerance)
                    fail(MotionPreparationIssue::InvalidFrame,c.id);
            }
            if(carriers[0]!=carriers[1])fail(MotionPreparationIssue::UnsupportedReference,c.id);
            const auto geometry=inspect_pitch_transmission(definition.kind,circles[0],circles[1],linear_tolerance,angular_tolerance);
            if(geometry.issue!=PitchTransmissionIssue::None)fail(MotionPreparationIssue::InvalidFrame,c.id);
            value=relative_sign*geometry.same_axis_rate_ratio*(dot(directions[0],directions[1])<0?-1.:1.);
        }
        d.couplings.push_back({c.id,c.kind==MechanismCouplingKind::Screw?mechanisms::TransmissionCouplingKind::Screw:
            mechanisms::TransmissionCouplingKind::RotationRatio,first_joint,second_joint,value,c.handedness});
    }
    // A motor is optional. This is only the initial manual control; selecting
    // another movable joint never writes a drive into the native definition.
    d.driven_joint=authored.driven_joint_id.empty()
        ? std::size_t(std::ranges::find_if(d.joints,[](const auto& joint){return !joint.fixed;})-d.joints.begin())
        : joints.at(authored.driven_joint_id);
    for(const auto& binding:flexibility) {
        if(binding.hose_ends){prepare_ends(binding,d.bodies);continue;}
        if(!members.contains(binding.occurrence_id)||!joints.contains(binding.joint_id)||!std::isfinite(binding.ratio)||binding.ratio==0)
            fail(MotionPreparationIssue::InvalidDefinition,binding.definition_id);
        auto [body,motion]=prepare_body(binding);
        const auto index=joints.at(binding.joint_id);auto& joint=d.joints[index];
        const bool angular=joint.kind==mechanisms::JointKind::Revolute;
        const auto kind=motion->definition().kind;
        const bool leaf=kind==mechanisms::FlexibilityKind::LeafSpring;
        if(joint.fixed||(!leaf&&angular!=(kind==mechanisms::FlexibilityKind::SpiralSpring)))
            fail(MotionPreparationIssue::InvalidDefinition,binding.joint_id);
        const double factor=binding.ratio*(angular?180/std::numbers::pi:1.);
        if(!std::isfinite(factor)||factor==0)fail(MotionPreparationIssue::InvalidDefinition,binding.definition_id);
        const auto restrict=[&](std::optional<double> stop,bool lower) {
            if(!stop)return;
            const double value=joint.construction_coordinate+*stop/factor;
            if(!std::isfinite(value))fail(MotionPreparationIssue::InvalidDefinition,binding.definition_id);
            auto& target=(lower==(factor>0))?joint.lower:joint.upper;
            if(!target)target=value;else if(lower==(factor>0))target=std::max(*target,value);else target=std::min(*target,value);
        };
        if(leaf&&!angular) {
            const mechanisms::LeafDeflection bend(motion->definition());
            restrict(bend.lower(),true);restrict(bend.upper(),false);
        }else {
            restrict(motion->definition().lower,true);restrict(motion->definition().upper,false);
        }
        flexible_.push_back({binding.occurrence_id,binding.definition_id,binding.input_id,std::move(body),index,
            factor,joint.construction_coordinate,std::move(motion)});
    }
    try{mechanism_=std::make_unique<mechanisms::TransmissionMechanism>(std::move(d));}
    catch(const std::exception&){fail(MotionPreparationIssue::InvalidDefinition,id);}
    if(!flexible_.empty())checkpoint_.emplace(capture_pose());
    if(authored.follower)prepare_follower(source,*authored.follower,sources);
}
// The guide is fixed in the owning Assembly frame. Its native segments are
// resolved once, never inferred from Viewer edges or rebuilt during a drag.
void PreparedSpatialMotion::prepare_follower(const AssemblyDocument& source,const MechanismFollower& binding,FollowerSources sources) {
    const auto part_source=[&](const document::DocumentSession* session,const std::string& occurrence_id,
                               const std::string& document_id)->const document::PartDocument* {
        if(document_id.empty())return nullptr;
        const auto* occurrence=source.find_occurrence(occurrence_id);
        if(!occurrence||occurrence->source_document_id!=document_id||!session||
                session->document().document_id!=document_id)
            fail(MotionPreparationIssue::MissingReference,occurrence_id);
        source_generations_.emplace_back(session,session->data_generation());
        return &session->document();
    };
    const auto* point_part=part_source(sources.point,binding.point_occurrence_id,binding.point_document_id);
    const auto* path_part=part_source(sources.path,binding.carrier_id,binding.path_document_id);
    const auto body_frame=[](const document::PartDocument* part,const std::string& id) {
        const auto* body=part?part->body_owner_for_object(id):nullptr;
        if(body&&(body->suppressed||!body->scope.placement.reference_valid))
            fail(MotionPreparationIssue::MissingReference,id);
        return body?document::annotation_frame(body->scope.placement):kernel::annotation_frame({},{});
    };
    const auto& bodies=definition().bodies;
    if(!follower_) {
        follower_.emplace();
        const auto& points=point_part?point_part->constructions:source.constructions;
        const auto point=std::ranges::find(points,binding.point_id,&document::ConstructionObject::id);
        auto member=binding.point_occurrence_id;
        Vec3 origin;
        if(point!=points.end()&&point->kind==document::ConstructionKind::Point&&!point->suppressed&&point->reference_valid) {
            if(!point_part)member=mechanism_point_occurrence(*point).value_or("");
            origin=point->origin;
        }else {
            const auto* item=point_part?point_part->find_container(binding.point_id):nullptr;
            if(!item||item->suppressed||!item->placement.reference_valid||item->feature_kind!=document::FeatureKind::Feature||
                    item->feature.type!=document::FeatureType::Point)fail(MotionPreparationIssue::MissingReference,binding.point_id);
            origin={item->placement.x,item->placement.y,item->placement.z};
        }
        const auto body=std::ranges::find(bodies,member,&mechanisms::TransmissionBody::id);
        if(body==bodies.end()||body->grounded)fail(MotionPreparationIssue::InvalidDefinition,binding.point_id);
        auto& guide=*follower_;
        guide.body=std::size_t(body-bodies.begin());
        guide.local=point_part?body_frame(point_part,binding.point_id).world(origin):body->construction.inverse().point(origin);
    }
    auto& guide=*follower_;
    if(!binding.carrier_id.empty()) {
        const auto carrier=std::ranges::find(bodies,binding.carrier_id,&mechanisms::TransmissionBody::id);
        if(carrier==bodies.end())fail(MotionPreparationIssue::MissingComponent,binding.carrier_id);
        if(carrier-bodies.begin()==guide.body)fail(MotionPreparationIssue::InvalidDefinition,binding.carrier_id);
        guide.carrier=std::size_t(carrier-bodies.begin());
        const auto& joints=definition().joints;
        for(std::size_t i=0;i<joints.size();++i) {
            const auto& j=joints[i];
            if(j.child==guide.body&&!j.fixed&&j.kind==mechanisms::JointKind::Prismatic&&bodies[j.parent].grounded)
                guide.slider=i;
        }
    }
    const auto add=[&](auto curve,const std::string& owner) {
        if(path_part) {
            const auto local=body_frame(path_part,owner);
            const auto& placed=bodies[*guide.carrier].construction;
            for(auto& pole:curve.poles)pole=placed.point(local.world(pole));
        }
        curve.validate();
        guide.path.push_back(std::move(curve));
    };
    if(!binding.sketch_entity_id.empty()) {
        const auto& sketches=path_part?path_part->sketches:source.sketches;
        const auto sketch=std::ranges::find(sketches,binding.curve_id,&sketcher::Sketch::id);
        if(sketch==sketches.end()||sketch->suppressed)fail(MotionPreparationIssue::MissingReference,binding.curve_id);
        const auto* owner=path_part?path_part->find_container(sketch->owner_container_id):
            source.find_sketch_container(sketch->owner_container_id);
        if(!owner||owner->suppressed||!owner->placement.reference_valid)
            fail(MotionPreparationIssue::MissingReference,binding.curve_id);
        try {
            const auto geometry=sketch->placement_reference_geometry();
            const auto pieces=kernel::placement_route_pieces(geometry.edges,sketch->id,binding.sketch_entity_id,{});
            if(pieces.empty())fail(MotionPreparationIssue::MissingReference,binding.sketch_entity_id);
            for(const auto& piece:pieces) {
                if(!piece.edge->exact_spline)fail(MotionPreparationIssue::MissingReference,binding.sketch_entity_id);
                auto curve=*piece.edge->exact_spline;
                if(piece.reversed&&binding.contact!=FollowerContact::Point) {
                    std::ranges::reverse(curve.poles);
                    std::ranges::reverse(curve.weights);
                    const auto first=curve.knots.front(),last=curve.knots.back();
                    std::ranges::reverse(curve.knots);
                    for(auto& k:curve.knots)k=first+(last-k);
                }
                add(std::move(curve),owner->id);
            }
        }catch(const std::exception&){fail(MotionPreparationIssue::MissingReference,binding.sketch_entity_id);}
    }else {
        const auto& curves=path_part?path_part->constructions:source.constructions;
        const auto path=std::ranges::find(curves,binding.curve_id,&document::ConstructionObject::id);
        if(path==curves.end()||path->kind!=document::ConstructionKind::Curve3D||
                path->suppressed||!path->reference_valid)fail(MotionPreparationIssue::MissingReference,binding.curve_id);
        try {
            const auto frame=kernel::annotation_frame(path->origin,path->rotation);
            for(const auto& segment:document::curve3d_route(*path).segments) {
                auto curve=kernel::exact_path_segment_geometry(segment);
                for(auto& pole:curve.poles)pole=frame.world(pole);
                add(std::move(curve),path->id);
            }
        }catch(const std::exception&){fail(MotionPreparationIssue::InvalidDefinition,binding.curve_id);}
    }
    if(binding.contact!=FollowerContact::Point) {
        if(!guide.slider||!guide.carrier)fail(MotionPreparationIssue::InvalidFrame,binding.point_id);
        guide.cam=std::make_shared<CamProfile>(guide.path,binding.roller_radius,binding.point_id);
        // Determine the external side once, from the authored construction
        // pose. Never flip sides based on the previous time step.
        const auto forward=cam_travel(1.),reverse=cam_travel(-1.);
        const auto touches=[](const auto& t){return t&&std::abs(*t)<=linear_tolerance;};
        if(touches(forward)==touches(reverse))fail(MotionPreparationIssue::InvalidFrame,binding.point_id);
        guide.contact_side=touches(forward)?1.:-1.;
    }
    if(guide.path.empty()||!on_path())fail(MotionPreparationIssue::InvalidFrame,binding.point_id);
    // Display samples are prepared once. All contact queries use the exact
    // rational supports above, including both endpoints of every segment.
    for(const auto& curve:guide.path) {
        auto& stroke=guide.strokes.emplace_back();
        const auto first=curve.knots[curve.degree],span=curve.knots[curve.poles.size()]-first;
        stroke.push_back(kernel::bspline_value(curve,0));
        for(std::size_t k=curve.degree;k<curve.poles.size();++k) {
            if(curve.knots[k+1]<=curve.knots[k])continue;
            const int count=curve.degree==1?1:64;
            for(int j=1;j<=count;++j)stroke.push_back(kernel::bspline_value(curve,
                (std::lerp(curve.knots[k],curve.knots[k+1],double(j)/count)-first)/span));
        }
    }
    checkpoint_.emplace(capture_pose());
}

std::span<const std::vector<Vec3>> PreparedSpatialMotion::guide_strokes() const {
    if(!follower_)return {};
    return follower_->strokes;
}
Frame PreparedSpatialMotion::guide_frame() const {
    if(!follower_||!follower_->carrier)return {};
    const auto i=*follower_->carrier;
    return body_poses()[i]*definition().bodies[i].construction.inverse();
}

std::optional<Vec3> PreparedSpatialMotion::Follower::project(Vec3 target,Vec3 current,std::optional<Vec3> ray) const {
    // Orthogonal projection preserves the rational parameter. Minimize
    // distance to the pick ray, then evaluate the original spatial curve.
    if(!std::isfinite(norm(target)))return {};
    if(ray) {
        const double n=norm(*ray);
        if(!std::isfinite(n)||n<1e-12)return {};
        *ray=scale(*ray,1/n);
    }
    std::optional<Vec3> best;
    double error{},travel{};
    for(const auto& curve:path) {
        kernel::CurveProjection foot;
        if(ray) {
            auto projected=curve;
            for(auto& p:projected.poles)p=sub(p,scale(*ray,dot(sub(p,target),*ray)));
            foot=kernel::project_bspline(projected,target);
        }else foot=kernel::project_bspline(curve,target);
        const auto p=kernel::bspline_value(curve,foot.parameter);
        if(ray&&dot(sub(p,target),*ray)<0)continue;
        const double distance=norm(sub(p,current));
        if(!best||foot.squared_distance<error-1e-16||
                (std::abs(foot.squared_distance-error)<=1e-16&&distance<travel)) {
            best=p;error=foot.squared_distance;travel=distance;
        }
    }
    return best;
}

bool PreparedSpatialMotion::on_path() const {
    if(!follower_)return true;
    if(follower_->cam) {
        const auto distance=cam_travel(follower_->contact_side);
        return distance&&std::abs(*distance)<=linear_tolerance;
    }
    const auto p=guide_frame().inverse_point(mechanism_->poses()[follower_->body].point(follower_->local));
    const auto foot=follower_->project(p,p);
    return foot&&norm(sub(*foot,p))<=linear_tolerance;
}

// Resolve a moving guide against an independent grounded slide. Intersect
// the native path in its own frame with a plane containing the slider line,
// then require the second transverse equation as well (also for 3D routes).
bool PreparedSpatialMotion::follow_carrier() {
    if(!follower_||!follower_->carrier||!follower_->slider)return true;
    if(follower_->cam) {
        const auto travel=cam_travel(follower_->contact_side);
        if(!travel)return false;
        if(std::abs(*travel)<=linear_tolerance)return true;
        const auto carrier=*follower_->carrier,slider=*follower_->slider;
        const auto before=body_poses()[carrier];
        if(guide_frame()==static_cast<const Frame&>(poses_[carrier]))return false;
        return mechanism_->move_joint(slider,coordinate(slider)+*travel).valid()&&body_poses()[carrier]==before;
    }
    if(on_path())return true;
    const auto slider=*follower_->slider;
    const auto& joint=definition().joints[slider];
    const auto at=guide_frame();
    if(at==static_cast<const Frame&>(poses_[*follower_->carrier]))return false;
    const auto p=at.inverse_point(body_poses()[follower_->body].point(follower_->local));
    const auto axis=at.inverse_direction(body_poses()[joint.parent].direction(joint.direction));
    std::optional<double> travel;
    bool ambiguous=false;
    for(const auto& curve:follower_->path) {
        Vec3 normal{};
        for(const auto& pole:curve.poles) {
            const auto d=sub(pole,p),n=sub(d,scale(axis,dot(d,axis)));
            if(norm(n)>norm(normal))normal=n;
        }
        if(norm(normal)<=linear_tolerance)continue;
        const auto hits=kernel::intersect_curve_plane({curve,p,scale(normal,1/norm(normal)),linear_tolerance});
        for(const auto& hit:hits.points) {
            const auto d=sub(hit.position,p);
            const auto delta=dot(d,axis);
            if(norm(sub(d,scale(axis,delta)))>linear_tolerance)continue;
            if(!travel||std::abs(delta)<std::abs(*travel)-linear_tolerance) {
                travel=delta;ambiguous=false;
            }else if(std::abs(std::abs(delta)-std::abs(*travel))<=linear_tolerance&&
                    std::abs(delta-*travel)>linear_tolerance)ambiguous=true;
        }
    }
    if(!travel||ambiguous)return false;
    const auto before=body_poses()[*follower_->carrier];
    return mechanism_->move_joint(slider,coordinate(slider)+*travel).valid()&&
        body_poses()[*follower_->carrier]==before&&on_path();
}

bool PreparedSpatialMotion::source_current(const AssemblySession& session) const {
    return session_==&session&&document_==&session.document()&&document_id_==session.document().document_id&&generation_==session.source_geometry_generation()&&
        std::ranges::all_of(flexible_,[](const auto& value){return value.motion->source_current();})&&
        std::ranges::all_of(source_generations_,[](const auto& item){return item.first->data_generation()==item.second;});
}
AssemblyMotionResult PreparedSpatialMotion::move_joint(const AssemblySession& session,std::size_t joint,double input) {
    hose_blocked_=false;
    if(!source_current(session))return {true,{}};
    if(checkpoint_)static_cast<void>(capture_pose(*checkpoint_));
    const auto result=mechanism_->move_joint(joint,input);if(!result.valid())return {false,result};
    if(!follow_carrier()||!update_flexibility()) {
        rollback_pose();
        return {false,{mechanisms::MotionStatus::InvalidInput}};
    }
    update_poses();return {false,result};
}
bool PreparedSpatialMotion::restore_pose(const AssemblySession& session,const PoseCheckpoint& checkpoint) {
    if(!source_current(session))return false;
    if(checkpoint_)static_cast<void>(capture_pose(*checkpoint_));
    if(checkpoint.rolls.size()!=rolls_.size()||!mechanism_->restore_pose(checkpoint.rigid))return false;
    rolls_=checkpoint.rolls;
    if(!update_flexibility()){rollback_pose();return false;}
    update_poses();return true;
}
AssemblyMotionResult PreparedSpatialMotion::move_point(const AssemblySession& session,std::size_t body,
        Vec3 local,Vec3 target,std::optional<Vec3> ray) {
    hose_blocked_=false;
    if(!source_current(session))return {true,{}};
    if(checkpoint_)static_cast<void>(capture_pose(*checkpoint_));
    if(follower_&&!follower_->cam&&body==follower_->body&&norm(sub(local,follower_->local))<=linear_tolerance) {
        const auto at=guide_frame();
        if(ray)*ray=at.inverse_direction(*ray);
        const auto foot=follower_->project(at.inverse_point(target),at.inverse_point(mechanism_->poses()[body].point(local)),ray);
        if(!foot)return {false,{mechanisms::MotionStatus::InvalidInput}};
        target=at.point(*foot);ray.reset();
    }
    const auto result=mechanism_->move_point(body,local,target,ray);if(!result.valid())return {false,result};
    if(!follow_carrier()||!update_flexibility()) {
        rollback_pose();
        return {false,{mechanisms::MotionStatus::InvalidInput}};
    }
    update_poses();return {false,result};
}
void PreparedSpatialMotion::reset(){if(!source_current(*session_))return;hose_blocked_=false;
    std::ranges::fill(rolls_,mechanisms::HoseRoll{});
    mechanism_->reset();restore_flexibility();update_poses();
}
AssemblyMotionResult PreparedSpatialMotion::move_frame(const AssemblySession& session,std::size_t body,
        const kernel::RigidTransform& local,const kernel::RigidTransform& target,std::optional<Vec3> ray) {
    hose_blocked_=false;
    if(!source_current(session))return {true,{}};
    if(checkpoint_)static_cast<void>(capture_pose(*checkpoint_));
    const auto result=mechanism_->move_frame(body,local,target,ray);if(!result.valid())return {false,result};
    if(!follow_carrier()||!update_flexibility()) {
        rollback_pose();
        return {false,{mechanisms::MotionStatus::InvalidInput}};
    }
    update_poses();return {false,result};
}
bool PreparedSpatialMotion::update_flexibility() {
    if(!on_path())return false;
    std::size_t hose_index=0;
    for(auto& value:flexible_) {
        if(value.ends) {
            const auto& e=*value.ends;
            const auto& rest=definition().bodies;
            const auto& now=body_poses();
            // The renderer applies the hose occurrence motion. Express both
            // carrier deltas in its current local frame exactly once.
            const auto delta=[&](std::size_t member) {
                if(member==e.hose||(now[member]==rest[member].construction&&now[e.hose]==rest[e.hose].construction))
                    return Frame{};
                return now[e.hose].inverse()*now[member]*rest[member].construction.inverse()*rest[e.hose].construction;
            };
            if(!value.motion->move_ends(delta(e.first),delta(e.last),&rolls_[hose_index++]).valid){hose_blocked_=true;return false;}
            continue;
        }
        const double coordinate=(mechanism_->coordinate(value.joint)-value.construction_coordinate)*value.factor;
        if(!std::isfinite(coordinate))return false;
        const auto& d=value.motion->definition();
        if(d.kind==mechanisms::FlexibilityKind::LeafSpring&&definition().joints[value.joint].kind==mechanisms::JointKind::Prismatic) {
            const mechanisms::LeafDeflection bend(d);
            const auto result=value.motion->move_to(bend.angle(coordinate));
            if(!result.valid||std::abs(bend.displacement(result.coordinate)-coordinate)>1e-8)return false;
            continue;
        }
        const auto result=value.motion->move_to(coordinate);
        const double tolerance=d.kind==mechanisms::FlexibilityKind::Hose?d.linear_tolerance:
            d.kind!=mechanisms::FlexibilityKind::HelicalSpring?1e-9:1e-8;
        if(!result.valid||std::abs(result.coordinate-coordinate)>tolerance)return false;
    }
    return true;
}
void PreparedSpatialMotion::rollback_pose() {
    static_cast<void>(mechanism_->restore_pose(checkpoint_->rigid));
    rolls_=checkpoint_->rolls;
    restore_flexibility();
}
void PreparedSpatialMotion::restore_flexibility() {
    if(!update_flexibility())throw std::runtime_error("Failed to restore an accepted flexible mechanism pose");
}
void PreparedSpatialMotion::update_poses() {
    for(std::size_t i=0;i<poses_.size();++i) {
        Frame value;if(mechanism_->poses()[i]!=definition().bodies[i].construction)value=mechanism_->poses()[i]*definition().bodies[i].construction.inverse();
        poses_[i].rotation=value.rotation;poses_[i].translation=value.translation;
    }
}
}
