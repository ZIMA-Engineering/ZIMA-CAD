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
}

const ComponentPlacementReference* AssemblyDocument::find_placement_reference(const PlacementReferenceBinding& binding) const {
    const auto* occurrence=find_occurrence(binding.occurrence_id);
    if(!occurrence)return nullptr;
    const auto found=std::ranges::find(occurrence->placement_references,binding.row_id,&ComponentPlacementReference::id);
    return found==occurrence->placement_references.end()?nullptr:&*found;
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
        require(finite(m.origin)&&finite(m.x_axis)&&finite(m.y_axis)&&
            std::abs(dot(m.x_axis,m.x_axis)-1)<1e-10&&std::abs(dot(m.y_axis,m.y_axis)-1)<1e-10&&
            std::abs(dot(m.x_axis,m.y_axis))<1e-10&&std::isfinite(m.drive_speed));
        if(m.plane_reference)require(valid_reference(*m.plane_reference)&&m.plane_reference->kind==MateReferenceKind::Face);
        std::set<std::string> members,joint_ids;bool grounded=false;
        for(const auto& member:m.components) {
            require(!member.occurrence_id.empty()&&members.insert(member.occurrence_id).second&&!(member.grounded&&member.release_grounding));
            grounded|=member.grounded;
        }
        require(grounded&&members.size()>=2);
        const auto valid_binding=[&](const PlacementReferenceBinding& b){return members.contains(b.occurrence_id)&&!b.row_id.empty();};
        const auto valid_support=[&](const MateReference& r){return valid_reference(r)&&
            (r.instance_path.occurrence_ids.empty()||members.contains(r.instance_path.occurrence_ids.front()));};
        std::set<std::pair<std::string,std::string>> used_rows;
        for(const auto& j:m.joints) {
            require(!j.id.empty()&&joint_ids.insert(j.id).second&&
                (j.kind==MechanismJointKind::Revolute||j.kind==MechanismJointKind::Prismatic)&&
                j.placement_reference.has_value()!=j.references.has_value());
            if(j.placement_reference)require(valid_binding(*j.placement_reference)&&
                used_rows.emplace(j.placement_reference->occurrence_id,j.placement_reference->row_id).second);
            if(j.references)require(valid_support(j.references->first)&&valid_support(j.references->second));
            require((!j.lower||std::isfinite(*j.lower))&&(!j.upper||std::isfinite(*j.upper))&&
                (!j.lower||!j.upper||*j.lower<=*j.upper));
        }
        require(joint_ids.contains(m.driven_joint_id));
        std::set<std::pair<std::string,std::string>> released;
        for(const auto& row:m.released_placement_references)require(valid_binding(row)&&released.emplace(row.occurrence_id,row.row_id).second);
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
            {"x_axis",vector_json(m.x_axis)},{"y_axis",vector_json(m.y_axis)},
            {"plane_reference",m.plane_reference?reference_json(*m.plane_reference):Json(nullptr)},
            {"driven_joint_id",m.driven_joint_id},{"drive_speed",m.drive_speed},
            {"components",Json::array()},{"joints",Json::array()},
            {"released_placement_references",Json::array()},{"branches",Json::array()}};
        for(const auto& c:m.components)value["components"].push_back({{"occurrence_id",c.occurrence_id},{"grounded",c.grounded},{"release_grounding",c.release_grounding}});
        for(const auto& j:m.joints)value["joints"].push_back({{"id",j.id},{"name",j.name},
            {"kind",j.kind==MechanismJointKind::Revolute?"revolute":"prismatic"},
            {"placement_reference",j.placement_reference?binding_json(*j.placement_reference):Json(nullptr)},
            {"references",j.references?Json{{"first",reference_json(j.references->first)},{"second",reference_json(j.references->second)}}:Json(nullptr)},
            {"lower",j.lower?Json(*j.lower):Json(nullptr)},{"upper",j.upper?Json(*j.upper):Json(nullptr)}});
        for(const auto& b:m.released_placement_references)value["released_placement_references"].push_back(binding_json(b));
        for(const auto& b:m.branches) {
            auto points=Json::array();for(const auto& p:b.points)points.push_back({{"joint_id",p.joint_id},{"second",p.second}});
            value["branches"].push_back({{"side",b.side},{"points",std::move(points)}});
        }
        result.push_back(std::move(value));
    }
    return result;
}
std::vector<PlanarMechanismDefinition> mechanisms_from_json(const Json& definitions) {
    require(definitions.is_array());std::vector<PlanarMechanismDefinition> result;
    for(const auto& value:definitions) {
        PlanarMechanismDefinition m;m.id=value.at("id");m.name=value.at("name");
        m.origin=vector_from(value.at("origin"));m.x_axis=vector_from(value.at("x_axis"));m.y_axis=vector_from(value.at("y_axis"));
        if(!value.at("plane_reference").is_null())m.plane_reference=reference_from(value.at("plane_reference"));
        m.driven_joint_id=value.at("driven_joint_id");m.drive_speed=value.at("drive_speed");
        require(value.at("components").is_array()&&value.at("joints").is_array()&&value.at("released_placement_references").is_array()&&value.at("branches").is_array());
        for(const auto& c:value.at("components"))m.components.push_back({c.at("occurrence_id"),c.at("grounded"),c.at("release_grounding")});
        for(const auto& source:value.at("joints")) {
            MechanismJoint j;j.id=source.at("id");j.name=source.at("name");const auto kind=source.at("kind").get<std::string>();
            require(kind=="revolute"||kind=="prismatic");j.kind=kind=="revolute"?MechanismJointKind::Revolute:MechanismJointKind::Prismatic;
            if(!source.at("placement_reference").is_null())j.placement_reference=binding_from(source.at("placement_reference"));
            if(!source.at("references").is_null())j.references=MechanismReferencePair{reference_from(source.at("references").at("first")),reference_from(source.at("references").at("second"))};
            if(!source.at("lower").is_null())j.lower=source.at("lower").get<double>();
            if(!source.at("upper").is_null())j.upper=source.at("upper").get<double>();
            m.joints.push_back(std::move(j));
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
