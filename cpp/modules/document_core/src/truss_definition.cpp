#include <zima/document/truss_definition.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>

namespace zima::document {
using Json=nlohmann::json;
namespace {
void require(bool ok) {
    if(!ok)throw std::invalid_argument("Invalid native sketch truss definition");
}
unsigned index(const Json& n) {
    require(n.is_number_integer() && n>=0 && n<=std::numeric_limits<unsigned>::max());
    return n.get<unsigned>();
}
const Json& list(const Json& j,const char* key) {
    const auto& a=j.at(key);require(a.is_array());return a;
}
}
void validate_truss(const TrussDefinition& d,bool assembly) {
    require(!d.sketches.empty()&&!d.sections.empty()&&!d.joints.empty());
    std::set<TrussSketch> sources;
    for(const auto& sk:d.sketches) {
        require(!sk.sketch.empty() && sk.occurrence.empty()==sk.document.empty() &&
            (assembly||sk.occurrence.empty()) && sources.insert(sk).second);
    }
    std::set<std::vector<TrussAnchor>> unique;
    std::vector<std::set<std::pair<unsigned,std::string>>> incident(d.joints.size());
    std::set<std::pair<unsigned,unsigned>> edges;
    std::set<unsigned> used;
    for(const auto& m:d.sections) {
        require(m.sketch<d.sketches.size()&&!m.segment.empty()&&m.first!=m.second&&
            m.first<d.joints.size()&&m.second<d.joints.size()&&
            std::isfinite(m.young_MPa)&&m.young_MPa>0.&&std::isfinite(m.area_mm2)&&m.area_mm2>0.&&
            edges.insert(std::minmax(m.first,m.second)).second);
        used.insert(m.sketch);
        for(auto i:{m.first,m.second})incident[i].emplace(m.sketch,m.segment);
    }
    require(used.size()==d.sketches.size());
    for(std::size_t i=0;i<d.joints.size();++i) {
        const auto& j=d.joints[i];
        require(!j.anchors.empty()&&std::ranges::is_sorted(j.anchors)&&unique.insert(j.anchors).second);
        for(double f:j.force_N)require(std::isfinite(f));
        for(const auto& a:j.anchors)require(incident[i].erase({a.sketch,a.segment})==1);
        require(incident[i].empty());
    }
}

Json truss_json(const std::optional<TrussDefinition>& value,bool assembly) {
    if(!value)return nullptr;
    const auto& d=*value;validate_truss(d,assembly);
    Json root={{"connect_crossings",d.connect_crossings},{"sources",Json::array()},
        {"joints",Json::array()},{"sections",Json::array()}};
    for(const auto& sk:d.sketches)
        root["sources"].push_back({{"occurrence",sk.occurrence},{"document",sk.document},{"sketch",sk.sketch}});
    for(const auto& j:d.joints) {
        auto anchors=Json::array();
        for(const auto& a:j.anchors)
            anchors.push_back({{"source",a.sketch},{"segment",a.segment},{"point",a.point}});
        root["joints"].push_back({{"anchors",std::move(anchors)},{"fixed",j.fixed},
            {"force_N",j.force_N},{"visible",j.visible}});
    }
    for(const auto& m:d.sections)root["sections"].push_back({{"source",m.sketch},{"segment",m.segment},
        {"first",m.first},{"second",m.second},{"young_MPa",m.young_MPa},{"area_mm2",m.area_mm2}});
    return root;
}

std::optional<TrussDefinition> read_truss(const Json& root,bool assembly) {
    if(root.is_null())return std::nullopt;
    TrussDefinition d;
    d.connect_crossings=root.at("connect_crossings").get<bool>();
    for(const auto& s:list(root,"sources"))
        d.sketches.push_back({s.at("occurrence"),s.at("document"),s.at("sketch")});
    for(const auto& v:list(root,"joints")) {
        TrussJoint j;
        for(const auto& a:list(v,"anchors"))
            j.anchors.push_back({index(a.at("source")),a.at("segment"),a.at("point")});
        require(list(v,"fixed").size()==3&&list(v,"force_N").size()==3);
        for(int i=0;i<3;++i) {
            j.fixed[i]=v.at("fixed").at(i).get<bool>();
            j.force_N[i]=v.at("force_N").at(i).get<double>();
        }
        j.visible=v.at("visible").get<bool>();
        d.joints.push_back(std::move(j));
    }
    for(const auto& m:list(root,"sections"))
        d.sections.push_back({index(m.at("source")),m.at("segment"),index(m.at("first")),
            index(m.at("second")),m.at("young_MPa").get<double>(),m.at("area_mm2").get<double>()});
    validate_truss(d,assembly);
    return d;
}
} // namespace zima::document
