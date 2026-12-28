#include "mechanism_serialization.hpp"
#include <cmath>
#include <set>
#include <stdexcept>

namespace zima::assembly {
namespace {
using Json=nlohmann::json;
Json vector_json(const kernel::Vec3& p){return Json::array({p.x,p.y,p.z});}
kernel::Vec3 vector_from(const Json& p){if(!p.is_array()||p.size()!=3)throw std::invalid_argument("Invalid mechanism frame");return {p.at(0),p.at(1),p.at(2)};}
Json binding_json(const PlacementReferenceBinding& b){return {{"occurrence_id",b.occurrence_id},{"row_id",b.row_id}};}
PlacementReferenceBinding binding_from(const Json& b){return {b.at("occurrence_id"),b.at("row_id")};}
Json reference_json(const MateReference& r){return {{"kind",static_cast<int>(r.kind)},{"instance_path",r.instance_path.encoded()},{"owner_id",r.owner_id},{"semantic_key",r.semantic_key}};}
MateReference reference_from(const Json& r){return {static_cast<MateReferenceKind>(r.at("kind").get<int>()),InstancePath::decode(r.at("instance_path").get<std::string>()),r.at("owner_id"),r.at("semantic_key")};}
bool finite(const kernel::Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
double dot(const kernel::Vec3& a,const kernel::Vec3& b){return a.x*b.x+a.y*b.y+a.z*b.z;}
void require(bool valid){if(!valid)throw std::invalid_argument("Invalid native mechanism definition");}
bool valid_reference(const MateReference& r){return r.kind>=MateReferenceKind::Face&&r.kind<=MateReferenceKind::SphereFace&&
    !r.owner_id.empty()&&!r.semantic_key.empty()&&std::ranges::none_of(r.instance_path.occurrence_ids,[](const auto& id){return id.empty();});}
Json pitch_support_json(const MechanismPitchSupport& support) {
    const auto& r=support.reference;
    return {{"source_document_id",support.source_document_id},{"owner_id",r.owner_id},
        {"semantic_key",r.semantic_key},{"instance_path",r.instance_path.get()}};
}
MechanismPitchSupport pitch_support_from(const Json& value) {
    return {value.at("source_document_id"),{value.at("owner_id"),value.at("semantic_key"),
        value.at("instance_path").get<std::string>()}};
}
Json pitch_json(const MechanismPitchTransmission& value) {
    return {{"kind",value.kind==MechanismPitchTransmissionKind::ParallelGears?"parallel_gears":
        value.kind==MechanismPitchTransmissionKind::RollerChain?"roller_chain":
        value.kind==MechanismPitchTransmissionKind::OpenVBelt?"open_v_belt":"crossed_v_belt"},
        {"first",pitch_support_json(value.first)},{"second",pitch_support_json(value.second)}};
}
MechanismPitchTransmission pitch_from(const Json& value) {
    const auto kind=value.at("kind").get<std::string>();
    require(kind=="parallel_gears"||kind=="open_v_belt"||kind=="crossed_v_belt"||kind=="roller_chain");
    return {kind=="roller_chain"?MechanismPitchTransmissionKind::RollerChain:
        kind=="parallel_gears"?MechanismPitchTransmissionKind::ParallelGears:
        kind=="open_v_belt"?MechanismPitchTransmissionKind::OpenVBelt:MechanismPitchTransmissionKind::CrossedVBelt,
        pitch_support_from(value.at("first")),pitch_support_from(value.at("second"))};
}
}

const ComponentPlacementReference* AssemblyDocument::find_placement_reference(const PlacementReferenceBinding& binding) const {
    const auto* occurrence=find_occurrence(binding.occurrence_id);
    if(!occurrence)return nullptr;
    const auto found=std::ranges::find(occurrence->placement_references,binding.row_id,&ComponentPlacementReference::id);
    return found==occurrence->placement_references.end()?nullptr:&*found;
}

void validate_motion_program(const MechanismProgram& program) {
    require(!program.point_id.empty()&&!program.steps.empty()&&program.steps.size()<=4096);
    std::set<std::string> ids;
    bool follows_blend=false;
    for(const auto& step:program.steps) {
        if(follows_blend||step.arrival=="blend")require(step.path=="line");
        follows_blend=step.arrival=="blend";
        require(!step.id.empty()&&ids.insert(step.id).second&&!step.target_id.empty()&&finite(step.offset));
        require(step.path=="line"||step.path=="joints"||step.path=="curve");
        require(step.path=="curve"?!step.curve_id.empty():
            step.curve_id.empty()&&step.sketch_entity_id.empty()&&!step.reverse&&!step.laps);
        require(step.laps>=0&&step.laps<=1000);
        require(std::isfinite(step.timing)&&step.timing>0&&(!step.by_speed||step.path!="joints"));
        require(step.arrival=="stop"||step.arrival=="pass"||step.arrival=="blend");
        require(std::isfinite(step.dwell)&&step.dwell>=0&&(step.arrival=="stop"||step.dwell==0));
        require(std::isfinite(step.tolerance)&&(step.arrival=="blend"?step.tolerance>0:step.tolerance==0));
    }
    require(program.steps.back().arrival=="stop");
}
void AssemblyDocument::validate_mechanisms() const {
    for(const auto& occurrence:components) {
        const auto& rows=occurrence.placement_references;
        for(std::size_t i=0;i<rows.size();++i) {
            require(!rows[i].id.empty());
            for(std::size_t j=0;j<i;++j)require(rows[i].id!=rows[j].id);
        }
    }
    std::set<std::string> mechanism_ids;
    for(const auto& m:mechanisms) {
        require(!m.id.empty()&&mechanism_ids.insert(m.id).second&&!m.name.empty());
        require(m.kinematics==MechanismKinematics::Planar||m.kinematics==MechanismKinematics::Spatial);
        require(m.kinematics==MechanismKinematics::Spatial||(m.couplings.empty()&&m.flexibility.empty()&&!m.follower));
        if(m.program) {
            require(m.kinematics==MechanismKinematics::Spatial);
            validate_motion_program(*m.program);
        }
        if(m.follower) {
            const auto& f=*m.follower;
            require(std::isfinite(f.roller_radius));
            require(f.contact==FollowerContact::Roller?f.roller_radius>0:
                    (f.contact==FollowerContact::Point||f.contact==FollowerContact::Flat)&&f.roller_radius==0);
        }
        if(m.follower)require(!m.follower->point_id.empty()&&!m.follower->curve_id.empty()&&
            m.follower->point_id!=m.follower->curve_id&&
            m.follower->point_occurrence_id.empty()==m.follower->point_document_id.empty()&&
            (m.follower->path_document_id.empty()||!m.follower->carrier_id.empty()));
        require(m.kinematics==MechanismKinematics::Planar||(!m.plane_reference&&m.branches.empty()));
        require(finite(m.origin)&&finite(m.x_axis)&&finite(m.y_axis)&&
            std::abs(dot(m.x_axis,m.x_axis)-1)<1e-10&&std::abs(dot(m.y_axis,m.y_axis)-1)<1e-10&&
            std::abs(dot(m.x_axis,m.y_axis))<1e-10&&std::isfinite(m.drive_speed));
        if(m.plane_reference)require(valid_reference(*m.plane_reference)&&m.plane_reference->kind==MateReferenceKind::Face);
        std::set<std::string> members,joint_ids;
        for(const auto& member:m.components) {
            require(!member.occurrence_id.empty()&&members.insert(member.occurrence_id).second&&!(member.grounded&&member.release_grounding));
        }
        const auto valid_binding=[&](const PlacementReferenceBinding& b){return members.contains(b.occurrence_id)&&!b.row_id.empty();};
        const auto valid_support=[&](const MateReference& r){return valid_reference(r)&&
            (r.instance_path.occurrence_ids.empty()||members.contains(r.instance_path.occurrence_ids.front()));};
        std::set<std::pair<std::string,std::string>> used_rows;
        for(const auto& j:m.joints) {
            require(!j.id.empty()&&joint_ids.insert(j.id).second&&
                (j.kind==MechanismJointKind::Revolute||j.kind==MechanismJointKind::Prismatic||
                    ((j.kind==MechanismJointKind::Fixed||j.kind==MechanismJointKind::Spherical||j.kind==MechanismJointKind::Cylindrical)&&m.kinematics==MechanismKinematics::Spatial))&&
                j.placement_reference.has_value()!=j.references.has_value());
            if(j.placement_reference)require(valid_binding(*j.placement_reference)&&
                used_rows.emplace(j.placement_reference->occurrence_id,j.placement_reference->row_id).second);
            if(j.references)require(valid_support(j.references->first)&&valid_support(j.references->second));
            if(j.coordinate_reference)require(m.kinematics==MechanismKinematics::Spatial&&
                valid_binding(*j.coordinate_reference)&&used_rows.emplace(j.coordinate_reference->occurrence_id,j.coordinate_reference->row_id).second);
            if(j.kind==MechanismJointKind::Fixed)require(!j.coordinate_reference&&!j.lower&&!j.upper);
            require((!j.lower||std::isfinite(*j.lower))&&(!j.upper||std::isfinite(*j.upper))&&
                (!j.lower||!j.upper||*j.lower<=*j.upper));
        }
        if(!m.driven_joint_id.empty()) {
            require(joint_ids.contains(m.driven_joint_id));
            require(std::ranges::find(m.joints,m.driven_joint_id,&MechanismJoint::id)->kind!=MechanismJointKind::Fixed);
        }
        std::set<std::string> coupling_ids;
        for(const auto& c:m.couplings) {
            require(!c.id.empty()&&coupling_ids.insert(c.id).second&&
            joint_ids.contains(c.first_joint)&&joint_ids.contains(c.second_joint)&&c.first_joint!=c.second_joint&&
            std::isfinite(c.value)&&c.value!=0&&(c.handedness==1||c.handedness==-1)&&
            (c.kind==MechanismCouplingKind::RotationRatio||(c.kind==MechanismCouplingKind::Screw&&c.value>0)));
            if(c.pitch_transmission) {
                const auto& transmission=*c.pitch_transmission;
                require(c.kind==MechanismCouplingKind::RotationRatio&&
                    (transmission.kind==MechanismPitchTransmissionKind::ParallelGears||
                    transmission.kind==MechanismPitchTransmissionKind::OpenVBelt||
                    transmission.kind==MechanismPitchTransmissionKind::RollerChain||
                    transmission.kind==MechanismPitchTransmissionKind::CrossedVBelt));
                for(const auto* support:{&transmission.first,&transmission.second}) {
                    const auto path=InstancePath::decode(support->reference.instance_path.get());
                    require(!support->source_document_id.empty()&&support->reference.valid()&&
                        path.occurrence_ids.size()==1&&members.contains(path.occurrence_ids.front())&&
                        path.encoded()==support->reference.instance_path.get());
                }
                require(transmission.first.reference!=transmission.second.reference);
                for(const auto* id:{&c.first_joint,&c.second_joint})
                    require(std::ranges::find(m.joints,*id,&MechanismJoint::id)->kind==MechanismJointKind::Revolute);
            }
        }
        std::set<std::string> flexible_ids;
        std::set<std::pair<std::string,std::string>> flexible_inputs;
        for(const auto& b:m.flexibility) {
            require(!b.id.empty()&&flexible_ids.insert(b.id).second&&members.contains(b.occurrence_id)&&
                !b.definition_id.empty()&&!b.input_id.empty()&&
                flexible_inputs.emplace(b.occurrence_id,b.input_id).second&&std::isfinite(b.ratio)&&b.ratio!=0);
            if(b.hose_ends) {
                require(b.joint_id.empty()&&b.ratio==1&&members.contains(b.hose_ends->first_occurrence)&&
                    members.contains(b.hose_ends->last_occurrence));
            }else require(joint_ids.contains(b.joint_id)&&
                std::ranges::find(m.joints,b.joint_id,&MechanismJoint::id)->kind!=MechanismJointKind::Fixed);
        }
        std::set<std::pair<std::string,std::string>> released;
        for(const auto& row:m.released_placement_references)require(valid_binding(row)&&
            !used_rows.contains({row.occurrence_id,row.row_id})&&released.emplace(row.occurrence_id,row.row_id).second);
        for(const auto& branch:m.branches) {
            require(branch.side==1||branch.side==-1);
            for(const auto& point:branch.points)require(joint_ids.contains(point.joint_id));
        }
    }
}

namespace detail {
Json mechanisms_json(const std::vector<PlanarMechanismDefinition>& definitions) {
    auto result=Json::array();
    for(const auto& m:definitions) {
        Json value{{"id",m.id},{"name",m.name},{"origin",vector_json(m.origin)},
            {"follower",m.follower?Json{{"point_id",m.follower->point_id},{"curve_id",m.follower->curve_id},
                {"sketch_entity_id",m.follower->sketch_entity_id},{"carrier_id",m.follower->carrier_id},
                {"point_occurrence_id",m.follower->point_occurrence_id},{"point_document_id",m.follower->point_document_id},
                {"path_document_id",m.follower->path_document_id},
                {"contact",m.follower->contact==FollowerContact::Roller?"roller":
                    m.follower->contact==FollowerContact::Flat?"flat":"point"},
                {"roller_radius",m.follower->roller_radius}}:Json(nullptr)},
            {"x_axis",vector_json(m.x_axis)},{"y_axis",vector_json(m.y_axis)},
            {"plane_reference",m.plane_reference?reference_json(*m.plane_reference):Json(nullptr)},
            {"driven_joint_id",m.driven_joint_id},{"drive_speed",m.drive_speed},
            {"kinematics",m.kinematics==MechanismKinematics::Planar?"planar":"spatial"},{"couplings",Json::array()},{"flexibility",Json::array()},
            {"components",Json::array()},{"joints",Json::array()},
            {"released_placement_references",Json::array()},{"branches",Json::array()}};
        for(const auto& c:m.components)value["components"].push_back({{"occurrence_id",c.occurrence_id},{"grounded",c.grounded},{"release_grounding",c.release_grounding}});
        for(const auto& j:m.joints)value["joints"].push_back({{"id",j.id},{"name",j.name},
            {"kind",j.kind==MechanismJointKind::Revolute?"revolute":j.kind==MechanismJointKind::Prismatic?"prismatic":j.kind==MechanismJointKind::Spherical?"spherical":j.kind==MechanismJointKind::Cylindrical?"cylindrical":"fixed"},
            {"placement_reference",j.placement_reference?binding_json(*j.placement_reference):Json(nullptr)},
            {"references",j.references?Json{{"first",reference_json(j.references->first)},{"second",reference_json(j.references->second)}}:Json(nullptr)},
            {"lower",j.lower?Json(*j.lower):Json(nullptr)},{"upper",j.upper?Json(*j.upper):Json(nullptr)},
            {"coordinate_reference",j.coordinate_reference?binding_json(*j.coordinate_reference):Json(nullptr)}});
        for(const auto& c:m.couplings)value["couplings"].push_back({{"id",c.id},
            {"kind",c.kind==MechanismCouplingKind::RotationRatio?"rotation_ratio":"screw"},
            {"first_joint",c.first_joint},{"second_joint",c.second_joint},{"value",c.value},{"handedness",c.handedness},
            {"pitch_transmission",c.pitch_transmission?pitch_json(*c.pitch_transmission):Json(nullptr)}});
        for(const auto& b:m.flexibility) {
            Json row={{"id",b.id},{"occurrence_id",b.occurrence_id},{"definition_id",b.definition_id},{"input_id",b.input_id}};
            if(b.hose_ends) {
                row["version"]=2;
                row["first_occurrence"]=b.hose_ends->first_occurrence;
                row["last_occurrence"]=b.hose_ends->last_occurrence;
            }else {
                row["joint_id"]=b.joint_id;
                row["ratio"]=b.ratio;
            }
            value["flexibility"].push_back(std::move(row));
        }
        for(const auto& b:m.released_placement_references)value["released_placement_references"].push_back(binding_json(b));
        for(const auto& b:m.branches) {
            auto points=Json::array();for(const auto& p:b.points)points.push_back({{"joint_id",p.joint_id},{"second",p.second}});
            value["branches"].push_back({{"side",b.side},{"points",std::move(points)}});
        }
        if(m.program) {
            const auto& p=*m.program;
            auto steps=Json::array();
            for(const auto& s:p.steps)
                steps.push_back({{"id",s.id},{"target",s.target_id},{"path",s.path},{"curve",s.curve_id},
                    {"entity",s.sketch_entity_id},{"reverse",s.reverse},{"laps",s.laps},{"speed",s.by_speed},
                    {"timing",s.timing},{"arrival",s.arrival},{"dwell",s.dwell},{"tolerance",s.tolerance},
                    {"hold",s.keep_orientation},{"offset",vector_json(s.offset)}});
            value["program"]={{"point",p.point_id},{"start",p.start_id},{"steps",std::move(steps)}};
        }
        result.push_back(std::move(value));
    }
    return result;
}
std::vector<PlanarMechanismDefinition> mechanisms_from_json(const Json& definitions,int source_version) {
    require(definitions.is_array());std::vector<PlanarMechanismDefinition> result;
    for(const auto& value:definitions) {
        PlanarMechanismDefinition m;m.id=value.at("id");m.name=value.at("name");
        if(value.contains("program")) {
            require(source_version>=64);
            const auto& data=value.at("program");
            auto& p=m.program.emplace();p.point_id=data.at("point");p.start_id=data.at("start");
            const auto& steps=data.at("steps");
            require(steps.is_array()&&steps.size()<=4096);
            for(const auto& item:steps) {
                require(item.at("laps").is_number_integer()&&item.at("laps")>=0&&item.at("laps")<=1000);
                auto& s=p.steps.emplace_back();
                s.id=item.at("id");s.target_id=item.at("target");s.path=item.at("path");
                s.curve_id=item.at("curve");s.sketch_entity_id=item.at("entity");
                s.reverse=item.at("reverse");s.laps=item.at("laps");s.by_speed=item.at("speed");
                s.timing=item.at("timing");s.arrival=item.at("arrival");s.dwell=item.at("dwell");
                s.tolerance=item.at("tolerance");s.keep_orientation=item.at("hold");s.offset=vector_from(item.at("offset"));
            }
            validate_motion_program(p);
        }
        if(source_version>=60&&!value.at("follower").is_null()) {
            const auto& f=value.at("follower");
            m.follower=MechanismFollower{f.at("point_id"),f.at("curve_id")};
            // Earlier definitions always constrained a geometric point.
            if(source_version>=62) {
                const auto kind=f.at("contact").get<std::string>();
                require(kind=="point"||kind=="roller"||kind=="flat");
                m.follower->contact=kind=="point"?FollowerContact::Point:
                    kind=="roller"?FollowerContact::Roller:FollowerContact::Flat;
                require(f.at("roller_radius").is_number());
                m.follower->roller_radius=f.at("roller_radius").get<double>();
            }
            if(source_version>=61) {
                m.follower->sketch_entity_id=f.at("sketch_entity_id").get<std::string>();
                m.follower->carrier_id=f.at("carrier_id").get<std::string>();
                m.follower->point_occurrence_id=f.at("point_occurrence_id").get<std::string>();
                m.follower->point_document_id=f.at("point_document_id").get<std::string>();
                m.follower->path_document_id=f.at("path_document_id").get<std::string>();
            }
        }
        const auto mode=value.at("kinematics").get<std::string>();require(mode=="planar"||mode=="spatial");
        m.kinematics=mode=="planar"?MechanismKinematics::Planar:MechanismKinematics::Spatial;
        m.origin=vector_from(value.at("origin"));m.x_axis=vector_from(value.at("x_axis"));m.y_axis=vector_from(value.at("y_axis"));
        if(!value.at("plane_reference").is_null())m.plane_reference=reference_from(value.at("plane_reference"));
        m.driven_joint_id=value.at("driven_joint_id");m.drive_speed=value.at("drive_speed");
        require(value.at("components").is_array()&&value.at("joints").is_array()&&value.at("released_placement_references").is_array()&&value.at("branches").is_array());
        for(const auto& c:value.at("components"))m.components.push_back({c.at("occurrence_id"),c.at("grounded"),c.at("release_grounding")});
        for(const auto& source:value.at("joints")) {
            MechanismJoint j;j.id=source.at("id");j.name=source.at("name");const auto kind=source.at("kind").get<std::string>();
            require(kind=="revolute"||kind=="prismatic"||kind=="fixed"||kind=="spherical"||kind=="cylindrical");
            j.kind=kind=="revolute"?MechanismJointKind::Revolute:kind=="prismatic"?MechanismJointKind::Prismatic:kind=="spherical"?MechanismJointKind::Spherical:kind=="cylindrical"?MechanismJointKind::Cylindrical:MechanismJointKind::Fixed;
            if(!source.at("placement_reference").is_null())j.placement_reference=binding_from(source.at("placement_reference"));
            if(!source.at("references").is_null())j.references=MechanismReferencePair{reference_from(source.at("references").at("first")),reference_from(source.at("references").at("second"))};
            if(!source.at("lower").is_null())j.lower=source.at("lower").get<double>();
            if(!source.at("upper").is_null())j.upper=source.at("upper").get<double>();
            if(!source.at("coordinate_reference").is_null())j.coordinate_reference=binding_from(source.at("coordinate_reference"));
            m.joints.push_back(std::move(j));
        }
        require(value.at("couplings").is_array());
        for(const auto& source:value.at("couplings")) {
            MechanismCoupling c;c.id=source.at("id");c.first_joint=source.at("first_joint");c.second_joint=source.at("second_joint");
            const auto kind=source.at("kind").get<std::string>();require(kind=="rotation_ratio"||kind=="screw");
            c.kind=kind=="screw"?MechanismCouplingKind::Screw:MechanismCouplingKind::RotationRatio;
            c.value=source.at("value");c.handedness=source.at("handedness");
            if((source_version==57||source_version>=59)&&source.contains("pitch_transmission")&&!source.at("pitch_transmission").is_null())
                c.pitch_transmission=pitch_from(source.at("pitch_transmission"));
            m.couplings.push_back(std::move(c));
        }
        require(value.at("flexibility").is_array());
        for(const auto& source:value.at("flexibility")) {
            MechanismFlexibilityBinding b;b.id=source.at("id");b.occurrence_id=source.at("occurrence_id");
            b.definition_id=source.at("definition_id");b.input_id=source.at("input_id");
            // The original, unversioned record always drove one joint.
            require(!source.contains("version")||source.at("version").is_number_integer());
            const auto version=source.value("version",Json(1));
            if(version==1) {
                require(!source.contains("first_occurrence")&&!source.contains("last_occurrence"));
                b.hose_ends.reset();b.joint_id=source.at("joint_id");b.ratio=source.at("ratio");
            }else {
                require(source_version>=83&&version==2&&!source.contains("joint_id")&&!source.contains("ratio"));
                b.hose_ends=MechanismHoseEnds{source.at("first_occurrence"),source.at("last_occurrence")};
            }
            m.flexibility.push_back(std::move(b));
        }
        for(const auto& b:value.at("released_placement_references"))m.released_placement_references.push_back(binding_from(b));
        for(const auto& b:value.at("branches")) {
            MechanismBranch branch;branch.side=b.at("side");require(b.at("points").is_array()&&b.at("points").size()==3);
            for(std::size_t i=0;i<3;++i)branch.points[i]={b.at("points").at(i).at("joint_id"),b.at("points").at(i).at("second")};
            m.branches.push_back(std::move(branch));
        }
        result.push_back(std::move(m));
    }
    return result;
}
}
} // namespace zima::assembly
