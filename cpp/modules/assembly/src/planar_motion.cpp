#include <zima/assembly/planar_motion.hpp>
#include <zima/assembly/point_support.hpp>
#include <zima/assembly/mechanism_readiness.hpp>
#include <zima/kernel/inertia.hpp>
#include <cmath>
#include <map>
#include <set>

namespace zima::assembly {
namespace {
using kernel::Vec3;
using mechanisms::Point2;
constexpr double position_tolerance=1e-8, angle_tolerance=1e-10;
Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 scale(Vec3 a,double s){return {a.x*s,a.y*s,a.z*s};}
double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double norm(Vec3 a){return std::sqrt(dot(a,a));}
bool finite(Vec3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
[[noreturn]] void fail(MotionPreparationIssue issue,const std::string& id){throw MotionPreparationError(issue,id);}
Vec3 unit(Vec3 a,const std::string& id){const double n=norm(a);if(!finite(a)||n<1e-12)fail(MotionPreparationIssue::UnsupportedReference,id);return scale(a,1/n);}
Point2 rotate(Point2 p,double a){const double c=std::cos(a),s=std::sin(a);return {c*p[0]-s*p[1],s*p[0]+c*p[1]};}
bool parallel(Vec3 a,Vec3 b){return norm(cross(a,b))<=angle_tolerance;}
using RowKey=std::pair<std::string,std::string>;
RowKey key(const PlacementReferenceBinding& b){return {b.occurrence_id,b.row_id};}
}

MotionPreparationError::MotionPreparationError(MotionPreparationIssue code,std::string id)
    :std::runtime_error("Planar motion preparation issue "+std::to_string(static_cast<int>(code))+": "+id),issue(code),identity(std::move(id)){}

PreparedPlanarMotion::PreparedPlanarMotion(const AssemblySession& session,const std::string& id)
    :session_(&session),document_(&session.document()),generation_(session.source_geometry_generation()),document_id_(session.document().document_id) {
    const auto& document=session.document();
    const auto found=std::ranges::find(document.mechanisms,id,&PlanarMechanismDefinition::id);
    if(found==document.mechanisms.end())fail(MotionPreparationIssue::MissingDefinition,id);
    try {document.validate_mechanisms();}catch(const std::exception&){fail(MotionPreparationIssue::InvalidDefinition,id);}
    const auto& authored=*found;
    if(authored.kinematics!=MechanismKinematics::Planar||!mechanism_has_motion_inputs(authored))fail(MotionPreparationIssue::InvalidDefinition,id);
    // Hidden material remains an exact authored support. Only the private
    // resolver carrier exposes it; ordinary display and suppression stay intact.
    std::optional<AssemblyDocument> hidden_reference_source;
    if(std::ranges::any_of(document.components,[](const auto& c){return !c.visible;})) {
        hidden_reference_source=document;for(auto& c:hidden_reference_source->components)c.visible=true;
    }
    const auto& geometry=hidden_reference_source?*hidden_reference_source:document;
    origin_=authored.origin;x_axis_=authored.x_axis;y_axis_=authored.y_axis;normal_=cross(x_axis_,y_axis_);
    if(authored.plane_reference) {
        const auto plane=geometry.resolve_plane(*authored.plane_reference);
        if(plane.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,authored.plane_reference->owner_id);
        // A changed plane must be repaired in the definition. Its last-valid
        // stored frame is not authority to move against a different support.
        if(!parallel(normal_,unit(plane.plane.normal,id)) ||
            std::abs(dot(sub(origin_,plane.plane.point),normal_))>position_tolerance)
            fail(MotionPreparationIssue::InvalidFrame,id);
    }
    mechanisms::PlanarDefinition definition;
    definition.position_tolerance=position_tolerance;definition.angle_tolerance=angle_tolerance;
    const auto projected=[&](Vec3 p)->Point2 {const auto d=sub(p,origin_);return {dot(d,x_axis_),dot(d,y_axis_)};};
    const auto suppressed=document.effectively_suppressed_occurrences();
    std::map<std::string,std::size_t> members;
    for(const auto& member:authored.components) {
        const auto* component=document.find_occurrence(member.occurrence_id);
        if(!component||component->source_missing||suppressed.contains(member.occurrence_id))
            fail(MotionPreparationIssue::MissingComponent,member.occurrence_id);
        if(component->grounded&&!member.grounded&&!member.release_grounding)
            fail(MotionPreparationIssue::InvalidGrounding,member.occurrence_id);
        // Keep the native Z-Y-X placement convention. Only its initial in-plane
        // bearing is needed; motion retains arbitrary fixed out-of-plane tilt.
        const auto& p=component->placement;
        const auto frame=kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z});
        auto direction=kernel::inertia_transform(frame,{1,0,0});
        if(std::hypot(dot(direction,x_axis_),dot(direction,y_axis_))<1e-8)
            direction=kernel::inertia_transform(frame,{0,1,0});
        const double angle=std::atan2(dot(direction,y_axis_),dot(direction,x_axis_));
        members.emplace(member.occurrence_id,definition.bodies.size());
        definition.bodies.push_back({member.occurrence_id,{projected({p.x,p.y,p.z}),angle},member.grounded});
        poses_.emplace_back(member.occurrence_id);
    }
    const auto member_count=definition.bodies.size();
    std::optional<std::size_t> owning_ground;
    const auto body_index=[&](const MateReference& r)->std::size_t {
        if(r.instance_path.occurrence_ids.empty()) {
            if(!owning_ground) {owning_ground=definition.bodies.size();definition.bodies.push_back({document.document_id+":mechanism-ground",{},true});}
            return *owning_ground;
        }
        const auto member=members.find(r.instance_path.occurrence_ids.front());
        if(member==members.end())fail(MotionPreparationIssue::MissingComponent,r.instance_path.occurrence_ids.front());
        return member->second; // nested leaf geometry still moves its immediate owner
    };
    const auto local_point=[&](std::size_t body,Vec3 point)->mechanisms::BodyPoint {
        const auto p=projected(point);const auto& frame=definition.bodies[body].construction;
        return {body,rotate({p[0]-frame.origin[0],p[1]-frame.origin[1]},-frame.angle)};
    };
    // Preparation-local exact reference cache. No references or scene packets are
    // resolved again in move_to, and no display vertices define these anchors.
    struct Support {MateReference reference;Vec3 point,direction;};
    std::vector<Support> cache;
    const auto support=[&](const MateReference& r)->Support {
        if(const auto prior=std::ranges::find(cache,r,&Support::reference);prior!=cache.end())return *prior;
        Support out{r};
        if(is_axis_reference(r.kind)) {
            const auto axis=geometry.resolve_axis(r);if(axis.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,r.owner_id);
            out.point=axis.axis.point;out.direction=unit(axis.axis.direction,r.owner_id);
        }else if(is_point_reference(r.kind)) {
            const auto point=geometry.resolve_point(r);if(point.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,r.owner_id);
            out.point=point.point;
        }else fail(MotionPreparationIssue::UnsupportedReference,r.owner_id);
        if(!finite(out.point))fail(MotionPreparationIssue::UnsupportedReference,r.owner_id);
        cache.push_back(out);return out;
    };
    std::set<RowKey> consumed,released;
    for(const auto& binding:authored.released_placement_references) {
        const auto* row=document.find_placement_reference(binding);
        if(!row)fail(MotionPreparationIssue::MissingReference,binding.row_id);
        // Existing placement limits need an explicit coordinate/phase mapping.
        // Until that adapter is present, never discard those stops by releasing
        // their construction equality. Authored mechanism limits are supported.
        if(row->lower_limit||row->upper_limit)fail(MotionPreparationIssue::UnsupportedReference,binding.row_id);
        released.insert(key(binding));
    }
    std::map<std::string,std::size_t> joint_indices;
    for(const auto& joint:authored.joints) {
        MechanismReferencePair pair;
        const ComponentPlacementReference* row=nullptr;
        if(joint.placement_reference) {
            row=document.find_placement_reference(*joint.placement_reference);
            if(!row)fail(MotionPreparationIssue::MissingReference,joint.placement_reference->row_id);
            if((joint.kind==MechanismJointKind::Revolute && row->mate_type!=MateKind::PointCoincident && row->mate_type!=MateKind::AxisCoincident)||
                (joint.kind==MechanismJointKind::Prismatic && row->mate_type!=MateKind::AxisCoincident)||row->offset!=0||row->lower_limit||row->upper_limit)
                fail(MotionPreparationIssue::UnsupportedReference,row->id);
            if(row->component_reference.instance_path.occurrence_ids.empty()||
                row->component_reference.instance_path.occurrence_ids.front()!=joint.placement_reference->occurrence_id)
                fail(MotionPreparationIssue::InvalidDefinition,row->id);
            pair={row->component_reference,row->target_reference};consumed.insert(key(*joint.placement_reference));
        }else pair=*joint.references;
        const auto a=support(pair.first),b=support(pair.second);
        const auto first=body_index(pair.first),second=body_index(pair.second);
        mechanisms::PlanarJoint converted;converted.id=joint.id;
        converted.first=local_point(first,a.point);converted.second=local_point(second,b.point);
        converted.lower=joint.lower;converted.upper=joint.upper;
        const bool axes=is_axis_reference(pair.first.kind)&&is_axis_reference(pair.second.kind);
        const bool points=is_point_reference(pair.first.kind)&&is_point_reference(pair.second.kind);
        if(joint.kind==MechanismJointKind::Revolute) {
            if((axes&&(!parallel(a.direction,normal_)||!parallel(b.direction,normal_)))||(!axes&&!points))
                fail(MotionPreparationIssue::UnsupportedReference,joint.id);
            if(points&&std::abs(dot(sub(a.point,b.point),normal_))>position_tolerance)
                fail(MotionPreparationIssue::InvalidFrame,joint.id);
            converted.kind=mechanisms::JointKind::Revolute;
        }else {
            if(!axes||std::abs(dot(a.direction,normal_))>angle_tolerance||!parallel(a.direction,b.direction))
                fail(MotionPreparationIssue::UnsupportedReference,joint.id);
            if(std::abs(dot(sub(a.point,b.point),normal_))>position_tolerance)fail(MotionPreparationIssue::InvalidFrame,joint.id);
            converted.kind=mechanisms::JointKind::Prismatic;
            converted.axis=rotate({dot(a.direction,x_axis_),dot(a.direction,y_axis_)},-definition.bodies[first].construction.angle);
            converted.relative_angle=definition.bodies[second].construction.angle-definition.bodies[first].construction.angle;
        }
        if(row&&axes&&norm(sub(a.direction,scale(b.direction,row->flip?-1.:1.)))>angle_tolerance)
            fail(MotionPreparationIssue::InvalidFrame,row->id);
        joint_indices.emplace(joint.id,definition.joints.size());definition.joints.push_back(converted);
    }
    // Preserve every ordinary mate unless explicitly released. Seating planes
    // parallel to the motion plane are invariant under these planar deltas.
    // Other unconverted equations are rejected, never silently dropped.
    for(const auto& member:authored.components) {
        const auto& component=*document.find_occurrence(member.occurrence_id);
        for(const auto& row:component.placement_references) {
            // Tooth contact indexes the construction pose only. The transmission
            // owns motion. Keep checking the bearing and all other mates.
            if(row.mate_type==MateKind::GearTeeth)continue;
            if(released.contains({member.occurrence_id,row.id})||consumed.contains({member.occurrence_id,row.id}))continue;
            if(row.mate_type==MateKind::PointCoincident&&point_support_pair(row.component_reference.kind,row.target_reference.kind)) {
                const auto c=resolve_point_support(geometry,row);
                if(!c)fail(MotionPreparationIssue::MissingReference,row.id);
                if(norm(c->error(c->point))>position_tolerance)fail(MotionPreparationIssue::InvalidFrame,row.id);
                const auto support_body=body_index(c->inverse?row.component_reference:row.target_reference);
                const auto point_body=body_index(c->inverse?row.target_reference:row.component_reference);
                const auto angle=definition.bodies[support_body].construction.angle;
                mechanisms::PlanarPointSupport contact{local_point(support_body,c->point),local_point(point_body,c->point)};
                const auto x=dot(c->direction,x_axis_),y=dot(c->direction,y_axis_),len=std::hypot(x,y);
                if(!c->planar&&std::abs(dot(normal_,c->direction))>angle_tolerance)
                    contact.normals={{1.,0.},{0.,1.}};
                else if(len>angle_tolerance)
                    contact.normals.push_back(rotate(c->planar?Point2{x/len,y/len}:Point2{-y/len,x/len},-angle));
                if(c->project)contact.within_trim=[c=*c,angle,u=x_axis_,v=y_axis_](Point2 delta) {
                    const auto d=rotate(delta,angle);
                    return norm(c.error(add(c.point,add(scale(u,d[0]),scale(v,d[1])))))<=position_tolerance;
                };
                definition.contacts.push_back(std::move(contact));
                continue;
            }
            if(row.mate_type!=MateKind::PlaneCoincident||row.lower_limit||row.upper_limit)
                fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
            const auto a=geometry.resolve_plane(row.component_reference),b=geometry.resolve_plane(row.target_reference);
            if(a.status!=MateStatus::Valid||b.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,row.id);
            const auto target=scale(unit(b.plane.normal,row.id),row.flip?-1.:1.);
            if(!parallel(target,normal_)||norm(sub(unit(a.plane.normal,row.id),target))>angle_tolerance||
                std::abs(dot(sub(a.plane.point,b.plane.point),target)-row.offset)>position_tolerance)
                fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
        }
    }
    for(const auto& outside:document.components)if(!members.contains(outside.occurrence_id)&&!suppressed.contains(outside.occurrence_id))
        for(const auto& row:outside.placement_references)if(row.mate_type!=MateKind::GearTeeth)for(const auto* ref:{&row.component_reference,&row.target_reference}) {
            if(ref->instance_path.occurrence_ids.empty())continue;
            const auto member=members.find(ref->instance_path.occurrence_ids.front());
            if(member!=members.end()&&!definition.bodies[member->second].grounded)
                fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
        }
    // The planar solver needs one input coordinate, but manual manipulation
    // does not require an authored motor. Prefer a joint with a fixed support
    // so the existing camera-ray control has an invariant interaction plane.
    if(authored.driven_joint_id.empty()) {
        const auto initial=std::ranges::find_if(definition.joints,[&](const auto& joint){
            return definition.bodies[joint.first.body].grounded||definition.bodies[joint.second.body].grounded;
        });
        definition.driven_joint=initial==definition.joints.end()?0:std::size_t(initial-definition.joints.begin());
    }else definition.driven_joint=joint_indices.at(authored.driven_joint_id);
    for(const auto& branch:authored.branches) {
        std::array<mechanisms::BodyPoint,3> points;
        for(std::size_t i=0;i<3;++i) {
            const auto& j=definition.joints[joint_indices.at(branch.points[i].joint_id)];
            points[i]=branch.points[i].second?j.second:j.first;
        }
        const auto point=[&](std::size_t i){return definition.bodies[points[i].body].construction.point(points[i].local);};
        const auto a=point(0),b=point(1),c=point(2);
        const double area=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
        if(branch.side*area<=0)fail(MotionPreparationIssue::BranchMismatch,id);
        definition.branches.push_back({points[0],points[1],points[2]});
    }
    double length_scale=1.;
    for(const auto& j:definition.joints)for(const auto& point:{j.first,j.second})length_scale=std::max(length_scale,std::hypot(point.local[0],point.local[1]));
    definition.length_scale=length_scale;
    try {mechanism_=std::make_unique<mechanisms::PlanarMechanism>(std::move(definition));}
    catch(const std::exception&){fail(MotionPreparationIssue::InvalidDefinition,id);}
    if(poses_.size()!=member_count)fail(MotionPreparationIssue::InvalidDefinition,id);
}

bool PreparedPlanarMotion::source_current(const AssemblySession& session) const {
    return session_==&session && document_==&session.document() && document_id_==session.document().document_id &&
        generation_==session.source_geometry_generation();
}
AssemblyMotionResult PreparedPlanarMotion::move_to(const AssemblySession& session,double input) {
    if(!source_current(session))return {true,{}};
    const auto before=mechanism_->input();const auto result=mechanism_->move_to(input);
    if(result.valid()&&before!=mechanism_->input())update_poses();
    return {false,result};
}
bool PreparedPlanarMotion::restore_pose(const AssemblySession& session,const PoseCheckpoint& saved) {
    if(!source_current(session)||!mechanism_->restore_pose(saved))return false;
    update_poses();return true;
}
void PreparedPlanarMotion::reset(){mechanism_->reset();update_poses();}
void PreparedPlanarMotion::update_poses() {
    const auto& current=mechanism_->poses();const auto& construction=mechanism_->definition().bodies;
    const double x[]{x_axis_.x,x_axis_.y,x_axis_.z},y[]{y_axis_.x,y_axis_.y,y_axis_.z},n[]{normal_.x,normal_.y,normal_.z};
    for(std::size_t i=0;i<poses_.size();++i) {
        auto& transform=poses_[i];
        if(current[i]==construction[i].construction) {transform.rotation={1,0,0,0,1,0,0,0,1};transform.translation={};continue;}
        const auto& initial=construction[i].construction;const auto& pose=current[i];
        const double delta=pose.angle-initial.angle,c=std::cos(delta),s=std::sin(delta);
        for(int r=0;r<3;++r)for(int col=0;col<3;++col)
            transform.rotation[3*r+col]=c*(x[r]*x[col]+y[r]*y[col])+s*(y[r]*x[col]-x[r]*y[col])+n[r]*n[col];
        const auto start=add(origin_,add(scale(x_axis_,initial.origin[0]),scale(y_axis_,initial.origin[1])));
        const auto finish=add(origin_,add(scale(x_axis_,pose.origin[0]),scale(y_axis_,pose.origin[1])));
        transform.translation=sub(finish,transform.direction(start));
    }
}
} // namespace zima::assembly
