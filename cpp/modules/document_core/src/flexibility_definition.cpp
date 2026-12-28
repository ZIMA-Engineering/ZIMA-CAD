#include <zima/document/flexibility_definition.hpp>
#include <zima/document/metadata.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <set>
#include <tuple>

namespace zima::document {
namespace {
using Json=nlohmann::json;
using Kind=mechanisms::FlexibilityKind;
using Role=mechanisms::FlexibilityRole;
void require(bool valid){if(!valid)throw std::invalid_argument("Invalid native Part flexibility definition");}
template<class Ref> bool valid(const Ref& r){return !r.owner_id.empty()&&!r.semantic_key.empty()&&r.instance_path.empty();}
template<class Ref> Json reference_json(const Ref& r){return {{"owner_id",r.owner_id},{"semantic_key",r.semantic_key}};}
template<class Ref> Ref reference_from(const Json& r){return {r.at("owner_id"),r.at("semantic_key"),{}};}
std::string role_name(Role role){switch(role){case Role::Fixed:return "fixed";case Role::Deforming:return "deforming";case Role::Moving:return "moving";}throw std::invalid_argument("Invalid flexibility role");}
Role role_from(const std::string& value){if(value=="fixed")return Role::Fixed;if(value=="deforming")return Role::Deforming;if(value=="moving")return Role::Moving;throw std::invalid_argument("Invalid flexibility role");}
}
void validate_flexibility_definitions(const std::vector<BodyFlexibilityDefinition>& rows) {
    std::set<std::string> ids,inputs,bodies;
    for(const auto& row:rows) {
        require(!row.id.empty()&&!row.input_id.empty()&&!row.body_id.empty()&&!row.name.empty()&&
            ids.insert(row.id).second&&inputs.insert(row.input_id).second&&bodies.insert(row.body_id).second);
        validate_native_metadata_text(row.name);
        require(row.kind==Kind::HelicalSpring||row.kind==Kind::LeafSpring||row.kind==Kind::SpiralSpring||row.kind==Kind::Hose);
        require(valid(row.fixed_point)&&valid(row.moving_point)&&row.fixed_point!=row.moving_point&&
            (!row.bend_plane||valid(*row.bend_plane))&&(row.kind!=Kind::LeafSpring||row.bend_plane.has_value()));
        require(row.last_frame.valid()&&std::isfinite(row.nominal_length)&&row.nominal_length>0&&
            (!row.lower||(std::isfinite(*row.lower)&&*row.lower<=0))&&
            (!row.upper||(std::isfinite(*row.upper)&&*row.upper>=0)));
        if(row.kind==Kind::HelicalSpring&&row.lower)require(*row.lower>-row.nominal_length);
        std::set<std::tuple<std::string,std::string,std::string>> selections;
        bool deforming=false;
        for(const auto& region:row.regions) {
            require(!region.feature_id.empty()&&(!region.face||valid(*region.face))&&
                (region.role==Role::Fixed||region.role==Role::Deforming||region.role==Role::Moving));
            require(selections.emplace(region.feature_id,region.face?region.face->owner_id:"",
                region.face?region.face->semantic_key:"").second);
            deforming|=region.role==Role::Deforming;
        }
        require(deforming);
        if(row.kind==Kind::Hose) {
            require(!row.bend_plane&&row.regions.size()==1&&!row.regions.front().face&&
                row.fixed_point.owner_id==row.regions.front().feature_id&&row.moving_point.owner_id==row.fixed_point.owner_id&&
                std::isfinite(row.minimum_bend_radius)&&row.minimum_bend_radius>=0&&
                std::isfinite(row.bow_bias)&&row.bow_bias>=0&&row.bow_bias<=1);
        }
    }
}
Json flexibility_definitions_json(const std::vector<BodyFlexibilityDefinition>& rows) {
    validate_flexibility_definitions(rows);
    auto out=Json::array();
    for(const auto& row:rows) {
        Json value{{"id",row.id},{"input_id",row.input_id},{"body_id",row.body_id},{"name",row.name},
            {"kind",row.kind==Kind::Hose?"hose":row.kind==Kind::HelicalSpring?"helical_spring":row.kind==Kind::SpiralSpring?"spiral_spring":"leaf_spring"},
            {"fixed_point",reference_json(row.fixed_point)},{"moving_point",reference_json(row.moving_point)},
            {"bend_plane",row.bend_plane?reference_json(*row.bend_plane):Json(nullptr)},
            {"frame",{{"rotation",row.last_frame.rotation},{"translation",Json::array({row.last_frame.translation.x,row.last_frame.translation.y,row.last_frame.translation.z})}}},
            {"nominal_length",row.nominal_length},{"lower",row.lower?Json(*row.lower):Json(nullptr)},
            {"upper",row.upper?Json(*row.upper):Json(nullptr)},{"regions",Json::array()}};
        if(row.kind==Kind::SpiralSpring)value["version"]=2;
        if(row.kind==Kind::Hose) {
            value["version"]=3;
            value["minimum_bend_radius"]=row.minimum_bend_radius;
            value["bow_bias"]=row.bow_bias;
        }
        for(const auto& region:row.regions)value["regions"].push_back({{"feature_id",region.feature_id},
            {"face",region.face?reference_json(*region.face):Json(nullptr)},{"role",role_name(region.role)}});
        out.push_back(std::move(value));
    }
    return out;
}
std::vector<BodyFlexibilityDefinition> flexibility_definitions_from_json(const Json& source) {
    require(source.is_array());std::vector<BodyFlexibilityDefinition> rows;
    for(const auto& value:source) {
        BodyFlexibilityDefinition row;row.id=value.at("id");row.input_id=value.at("input_id");
        row.body_id=value.at("body_id");row.name=value.at("name");
        const auto kind=value.at("kind").get<std::string>();
        const auto version=value.value("version",1);
        require((version==1&&(kind=="helical_spring"||kind=="leaf_spring"))||(version==2&&kind=="spiral_spring")||
                (version==3&&kind=="hose"));
        // Versions 1 and 2 have no route settings. Keep the initialized defaults.
        if(version==3) {
            row.minimum_bend_radius=value.at("minimum_bend_radius");
            row.bow_bias=value.at("bow_bias");
        }
        row.kind=kind=="hose"?Kind::Hose:kind=="helical_spring"?Kind::HelicalSpring:kind=="spiral_spring"?Kind::SpiralSpring:Kind::LeafSpring;
        row.fixed_point=reference_from<kernel::VertexReference>(value.at("fixed_point"));
        row.moving_point=reference_from<kernel::VertexReference>(value.at("moving_point"));
        if(!value.at("bend_plane").is_null())row.bend_plane=reference_from<kernel::FaceReference>(value.at("bend_plane"));
        row.last_frame.rotation=value.at("frame").at("rotation").get<kernel::Matrix3>();
        const auto& t=value.at("frame").at("translation");require(t.is_array()&&t.size()==3);
        row.last_frame.translation={t.at(0),t.at(1),t.at(2)};row.nominal_length=value.at("nominal_length");
        if(!value.at("lower").is_null())row.lower=value.at("lower").get<double>();
        if(!value.at("upper").is_null())row.upper=value.at("upper").get<double>();
        require(value.at("regions").is_array());
        for(const auto& r:value.at("regions")) {
            FlexibilityRegion region;region.feature_id=r.at("feature_id");region.role=role_from(r.at("role"));
            if(!r.at("face").is_null())region.face=reference_from<kernel::FaceReference>(r.at("face"));
            row.regions.push_back(std::move(region));
        }
        rows.push_back(std::move(row));
    }
    validate_flexibility_definitions(rows);return rows;
}
} // namespace zima::document
