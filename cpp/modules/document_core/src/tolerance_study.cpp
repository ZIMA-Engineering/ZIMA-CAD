#include <zima/document/tolerance_study.hpp>
#include <nlohmann/json.hpp>
#include <set>
#include <cmath>
#include <stdexcept>

namespace zima::document {
namespace {
using Json=nlohmann::json;
using Ref=kernel::MeasurementReference;
void check(bool valid) {
    if(!valid)throw std::invalid_argument("Invalid tolerance analysis.");
}
void check_refs(const std::vector<Ref>& refs) {
    check(refs.empty()||refs.size()==2);
    for(const auto& r:refs)check(r.kind>=kernel::MeasurementKind::Point&&r.kind<=kernel::MeasurementKind::Plane&&
        (!r.owner_id.empty()||!r.instance_path.empty())&&!r.semantic_key.empty());
}
void validate(const std::vector<ToleranceStudy>& studies,const ManufacturingTolerance* manufacturing){
    if(manufacturing){
        const auto& g=manufacturing->grade;
        if(manufacturing->ranges.empty())check(g.empty()||g=="f"||g=="m"||g=="c"||g=="v");
        else check(!g.empty());
        std::map<std::string,double> last;
        for(const auto& r:manufacturing->ranges){
            check((r.kind=="linear"||r.kind=="edge"||r.kind=="angle")&&std::isfinite(r.from)&&r.from>=last[r.kind]&&
                  std::isfinite(r.through)&&r.through>r.from&&std::isfinite(r.deviation)&&r.deviation>=0.);
            last[r.kind]=r.through;
        }
    }
    const auto finite=[](std::optional<double> x){return !x||std::isfinite(*x);};
    std::set<std::string> ids;
    for(const auto& s:studies){
        check(!s.id.empty()&&ids.insert(s.id).second&&!s.name.empty()&&!s.terms.empty());
        check_refs(s.references);
        check(finite(s.required_min)&&finite(s.required_max)&&
              (!s.required_min||!s.required_max||*s.required_min<=*s.required_max));
        if(s.direction){
            const auto v=*s.direction;
            check(std::abs(std::hypot(v.x,v.y,v.z)-1.)<1.e-9);
        }
        for(const auto& t:s.terms){
            check_refs(t.supports);
            check(std::isfinite(t.nominal)&&std::isfinite(t.factor)&&t.factor!=0.&&finite(t.lower)&&finite(t.upper)&&
                  finite(t.mean)&&finite(t.sigma)&&(!t.sigma||*t.sigma>=0.)&&t.lower.has_value()==t.upper.has_value()&&
                  (!t.lower||*t.lower<=*t.upper));
            check(t.source=="manual"||t.source=="gap"||t.source=="coating"||
                  (t.source=="distance"&&t.supports.size()==2)||
                  ((t.source=="dimension"||t.source=="parameter"||t.source=="mate")&&!t.key.empty()&&!t.owner.empty()));
        }
    }
}
Json opt(std::optional<double> x){return x?Json(*x):Json(nullptr);}
std::optional<double> num(const Json& j){return j.is_null()?std::optional<double>{}:j.get<double>();}
Json references(const std::vector<Ref>& refs){
    auto result=Json::array();
    for(const auto& r:refs)result.push_back({{"kind",int(r.kind)},{"owner",r.owner_id},{"key",r.semantic_key},{"path",r.instance_path}});
    return result;
}
std::vector<Ref> references(const Json& items){
    check(items.is_array());
    std::vector<Ref> refs;
    for(const auto& j:items)refs.push_back({static_cast<kernel::MeasurementKind>(j.at("kind").get<int>()),
                                           j.at("owner"),j.at("key"),j.at("path")});
    return refs;
}
}
std::string store_tolerances(const std::vector<ToleranceStudy>& studies,const ManufacturingTolerance* manufacturing){
    validate(studies,manufacturing);
    Json root={{"studies",Json::array()}};
    if(manufacturing){
        auto ranges=Json::array();
        for(const auto& r:manufacturing->ranges)ranges.push_back({r.kind,r.from,r.through,r.deviation});
        root["manufacturing"]={{"class",manufacturing->grade},{"ranges",ranges},{"version",1}};
    }
    for(const auto& s:studies){
        auto terms=Json::array();
        for(const auto& t:s.terms)terms.push_back({{"name",t.name},{"source",t.source},{"path",t.path},{"owner",t.owner},
            {"key",t.key},{"factor",t.factor},{"nominal",t.nominal},{"lower",opt(t.lower)},{"upper",opt(t.upper)},
            {"mean",opt(t.mean)},{"sigma",opt(t.sigma)},{"uniform",t.uniform},{"supports",references(t.supports)}});
        Json direction=nullptr;
        if(s.direction)direction=Json::array({s.direction->x,s.direction->y,s.direction->z});
        root["studies"].push_back({{"id",s.id},{"name",s.name},{"suppressed",s.suppressed},
            {"references",references(s.references)},{"direction",direction},{"terms",terms},
            {"required_min",opt(s.required_min)},{"required_max",opt(s.required_max)}});
    }
    return root.dump();
}
void load_tolerances(const std::string& data,std::vector<ToleranceStudy>& studies,ManufacturingTolerance* manufacturing){
    const auto root=Json::parse(data);
    check(root.contains("manufacturing")==bool(manufacturing)&&root.at("studies").is_array());
    ManufacturingTolerance rule;
    if(manufacturing){
        const auto& m=root.at("manufacturing");
        check(m.at("version")==1&&m.at("ranges").is_array());
        rule.grade=m.at("class").get<std::string>();
        for(const auto& r:m.at("ranges")){
            check(r.is_array()&&r.size()==4);
            rule.ranges.push_back({r.at(0),r.at(1),r.at(2),r.at(3)});
        }
    }
    std::vector<ToleranceStudy> parsed;
    for(const auto& j:root.at("studies")){
        auto& s=parsed.emplace_back();
        j.at("id").get_to(s.id);j.at("name").get_to(s.name);j.at("suppressed").get_to(s.suppressed);
        s.references=references(j.at("references"));
        const auto& d=j.at("direction");
        if(!d.is_null()){check(d.is_array()&&d.size()==3);s.direction=kernel::Vec3{d.at(0),d.at(1),d.at(2)};}
        s.required_min=num(j.at("required_min"));s.required_max=num(j.at("required_max"));
        check(j.at("terms").is_array());
        for(const auto& t:j.at("terms"))s.terms.push_back({t.at("name"),t.at("source"),t.at("path"),t.at("owner"),
            t.at("key"),t.at("factor"),t.at("nominal"),num(t.at("lower")),num(t.at("upper")),
            num(t.at("mean")),num(t.at("sigma")),t.at("uniform"),references(t.at("supports"))});
    }
    validate(parsed,manufacturing?&rule:nullptr);
    if(manufacturing)*manufacturing=std::move(rule);
    studies=std::move(parsed);
}
}
