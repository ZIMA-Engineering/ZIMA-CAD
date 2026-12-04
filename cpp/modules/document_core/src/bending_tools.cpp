#include <zima/document/bending_tools.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <tuple>
#include <numbers>

namespace zima::document {
namespace {
bool same(double a,double b){return std::abs(a-b)<=1e-7*std::max({1.,std::abs(a),std::abs(b)});}
nlohmann::json encode(const BendingToolRecord& t) {
    return {{"id",t.id},{"group_id",t.group_id},{"group_name",t.group_name},
        {"name",t.name},{"manufacturer",t.manufacturer},{"punch",t.punch},{"note",t.note},
        {"thickness_mm",t.thickness_mm},{"opening_mm",t.opening_mm},
        {"inside_radius_mm",t.inside_radius_mm},{"k_factor",t.k_factor},
        {"minimum_angle",t.minimum_angle},{"maximum_angle",t.maximum_angle},{"preferred",t.preferred},
        {"allowance_method",t.allowance_method==BendAllowanceMethod::KFactor?"k_factor":"deduction_90"},
        {"deduction90_mm",t.deduction90_mm}};
}
BendingToolRecord decode(const nlohmann::json& j) {
    BendingToolRecord t;
    t.id=j.at("id");t.group_id=j.at("group_id");t.group_name=j.at("group_name");
    t.name=j.at("name");t.manufacturer=j.at("manufacturer");t.punch=j.at("punch");t.note=j.at("note");
    t.thickness_mm=j.at("thickness_mm");t.opening_mm=j.at("opening_mm");
    t.inside_radius_mm=j.at("inside_radius_mm");t.k_factor=j.at("k_factor");
    t.minimum_angle=j.at("minimum_angle");t.maximum_angle=j.at("maximum_angle");t.preferred=j.at("preferred");
    const auto method=j.at("allowance_method").get<std::string>();
    if(method=="k_factor")t.allowance_method=BendAllowanceMethod::KFactor;
    else if(method=="deduction_90")t.allowance_method=BendAllowanceMethod::Deduction90;
    else throw std::invalid_argument("Unsupported bend allowance method.");
    t.deduction90_mm=j.at("deduction90_mm");
    validate_bending_tool(t);return t;
}
}
void validate_bending_tool(const BendingToolRecord& t) {
    if(t.id.empty()||t.group_id.empty()||t.group_name.empty()||t.name.empty())
        throw std::invalid_argument("A bending tool needs an identifier, material group and name.");
    for(double v:{t.thickness_mm,t.opening_mm,t.inside_radius_mm,t.k_factor,t.minimum_angle,t.maximum_angle,t.deduction90_mm})
        if(!std::isfinite(v))throw std::invalid_argument("Bending tool values must be finite numbers.");
    if(t.thickness_mm<=0||t.opening_mm<=0||t.inside_radius_mm<0||t.k_factor<0||t.k_factor>1||
       t.minimum_angle<0||t.maximum_angle>180||t.minimum_angle>t.maximum_angle)
        throw std::invalid_argument("Check tool thickness, V opening, radius, K factor and angle range.");
    if(t.allowance_method!=BendAllowanceMethod::KFactor&&t.allowance_method!=BendAllowanceMethod::Deduction90)
        throw std::invalid_argument("Unsupported bend allowance method.");
    if(t.deduction90_mm<0||(t.allowance_method==BendAllowanceMethod::Deduction90&&
            (!same(t.minimum_angle,90)||!same(t.maximum_angle,90)||
             2*(t.inside_radius_mm+t.thickness_mm)-t.deduction90_mm<=1e-9)))
        throw std::invalid_argument("A 90-degree deduction needs a positive developed bend length and a 90-degree angle range.");
}
void validate_bending_catalogue(const BendingCatalogue& c) {
    std::set<std::string> groups,tools;
    std::set<std::pair<std::string,double>> preferred;
    for(const auto& g:c.groups) {
        if(g.id.empty()||g.name.empty()||!groups.insert(g.id).second)
            throw std::invalid_argument("Bending material groups must have unique identifiers and nonempty names.");
        std::set<double> thicknesses;
        for(double t:g.thicknesses)if(!std::isfinite(t)||t<=0||!thicknesses.insert(t).second)
            throw std::invalid_argument("Sheet thicknesses must be positive and unique within a group.");
    }
    for(const auto& t:c.tools) {
        validate_bending_tool(t);
        const auto g=std::ranges::find(c.groups,t.group_id,&BendingMaterialGroup::id);
        if(!tools.insert(t.id).second||g==c.groups.end()||
           std::ranges::find(g->thicknesses,t.thickness_mm)==g->thicknesses.end())
            throw std::invalid_argument("A bending tool must belong to an existing group and thickness.");
        if(t.preferred&&!preferred.emplace(t.group_id,t.thickness_mm).second)
            throw std::invalid_argument("Choose only one default tool for each group and thickness.");
    }
}
bool bending_tool_matches(const BendingToolRecord& t,double thickness,double radius,double angle,bool match_radius) {
    return std::isfinite(thickness)&&std::isfinite(radius)&&std::isfinite(angle)&&same(t.thickness_mm,thickness)&&
        (!match_radius||t.allowance_method==BendAllowanceMethod::Deduction90||same(t.inside_radius_mm,radius))&&std::abs(angle)>=t.minimum_angle-1e-7&&
        std::abs(angle)<=t.maximum_angle+1e-7;
}
std::string serialize_bending_tool(const BendingToolRecord& t){validate_bending_tool(t);return encode(t).dump();}
void validate_bending_assignment(const std::optional<BendingToolRecord>& tool,double t,double r,double k,double a) {
    if(!tool)return;
    validate_bending_tool(*tool);
    if(!bending_tool_matches(*tool,t,r,a)||(tool->allowance_method==BendAllowanceMethod::KFactor&&!same(tool->k_factor,k)))
        throw std::invalid_argument("The selected bending tool does not match this bend. Select a compatible tool or use manual values.");
    if(tool->allowance_method==BendAllowanceMethod::Deduction90&&
            (!same(std::abs(a),90)||2*(r+t)-tool->deduction90_mm<=1e-9))
        throw std::invalid_argument("The selected deduction requires a 90-degree bend with a positive developed length.");
}
double bending_development_radius(const std::optional<BendingToolRecord>& tool,double t,double r,double k,double a) {
    validate_bending_assignment(tool,t,r,k,a);
    if(tool&&tool->allowance_method==BendAllowanceMethod::Deduction90)
        return (2*(r+t)-tool->deduction90_mm)/(std::numbers::pi/2);
    return r+k*t;
}
BendingToolRecord parse_bending_tool(const std::string& text){return decode(nlohmann::json::parse(text));}
std::string serialize_bending_catalogue(const BendingCatalogue& c) {
    validate_bending_catalogue(c);nlohmann::json groups=nlohmann::json::array(),tools=nlohmann::json::array();
    for(const auto& g:c.groups)groups.push_back({{"id",g.id},{"name",g.name},{"labels",g.labels},{"thicknesses",g.thicknesses}});
    for(const auto& t:c.tools)tools.push_back(encode(t));
    return nlohmann::json{{"format","zima-bending-catalogue"},{"version",2},{"groups",groups},{"tools",tools}}.dump(2)+"\n";
}
BendingCatalogue parse_bending_catalogue(const std::string& text) {
    const auto j=nlohmann::json::parse(text);
    if(j.at("format")!="zima-bending-catalogue"||j.at("version")!=2)
        throw std::invalid_argument("Unsupported bending catalogue format.");
    BendingCatalogue c;
    for(const auto& g:j.at("groups"))c.groups.push_back({g.at("id"),g.at("name"),
        g.at("labels").get<std::map<std::string,std::string>>(),g.at("thicknesses").get<std::vector<double>>()});
    for(const auto& t:j.at("tools"))c.tools.push_back(decode(t));
    validate_bending_catalogue(c);return c;
}
void add_missing_bending_tools(BendingCatalogue& target,const BendingCatalogue& source) {
    validate_bending_catalogue(target);validate_bending_catalogue(source);
    auto next=target;
    for(const auto& group:source.groups) {
        auto found=std::ranges::find(next.groups,group.id,&BendingMaterialGroup::id);
        if(found==next.groups.end())next.groups.push_back(group);
        else for(double thickness:group.thicknesses)
            if(std::ranges::find(found->thicknesses,thickness)==found->thicknesses.end())found->thicknesses.push_back(thickness);
    }
    for(auto tool:source.tools) {
        if(std::ranges::find(next.tools,tool.id,&BendingToolRecord::id)!=next.tools.end())continue;
        tool.group_name=std::ranges::find(next.groups,tool.group_id,&BendingMaterialGroup::id)->name;
        if(tool.preferred&&std::ranges::any_of(next.tools,[&](const auto& other){
            return other.preferred&&other.group_id==tool.group_id&&other.thickness_mm==tool.thickness_mm;
        }))tool.preferred=false;
        next.tools.push_back(std::move(tool));
    }
    validate_bending_catalogue(next);target=std::move(next);
}
}
