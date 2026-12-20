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
        const auto& b=m.bending;
        if(d.frame){
            for(double x:{b.shear_MPa,b.iy_mm4,b.iz_mm4,b.torsion_mm4})
                require(std::isfinite(x)&&x>0.);
            require(std::isfinite(b.roll_deg));
        }else require(b==FrameSection{});
        used.insert(m.sketch);
        for(auto i:{m.first,m.second})incident[i].emplace(m.sketch,m.segment);
    }
    require(used.size()==d.sketches.size());
    for(std::size_t i=0;i<d.joints.size();++i) {
        const auto& j=d.joints[i];
        require(!j.anchors.empty()&&std::ranges::is_sorted(j.anchors)&&unique.insert(j.anchors).second);
        for(double f:j.force_N)require(std::isfinite(f));
        for(double m:j.rotation.moment_Nmm)require(std::isfinite(m));
        require(d.frame||j.rotation==FrameJoint{});
        for(const auto& a:j.anchors)require(incident[i].erase({a.sketch,a.segment})==1);
        require(incident[i].empty());
    }
}

Json truss_json(const std::optional<TrussDefinition>& value,bool assembly) {
    if(!value)return nullptr;
    const auto& d=*value;validate_truss(d,assembly);
    Json root={{"frame",d.frame},{"connect_crossings",d.connect_crossings},{"sources",Json::array()},
        {"joints",Json::array()},{"sections",Json::array()}};
    for(const auto& sk:d.sketches)
        root["sources"].push_back({{"occurrence",sk.occurrence},{"document",sk.document},{"sketch",sk.sketch}});
    for(const auto& j:d.joints) {
        auto anchors=Json::array();
        for(const auto& a:j.anchors)
            anchors.push_back({{"source",a.sketch},{"segment",a.segment},{"point",a.point}});
        root["joints"].push_back({{"anchors",std::move(anchors)},{"fixed",j.fixed},
            {"force_N",j.force_N},{"visible",j.visible}});
        if(d.frame)root["joints"].back()["rotation"]={{"fixed",j.rotation.fixed_rotation},{"moment_Nmm",j.rotation.moment_Nmm}};
    }
    for(const auto& m:d.sections){
        root["sections"].push_back({{"source",m.sketch},{"segment",m.segment},
        {"first",m.first},{"second",m.second},{"young_MPa",m.young_MPa},{"area_mm2",m.area_mm2}});
        const auto& b=m.bending;
        if(d.frame)root["sections"].back()["bending"]={{"shear_MPa",b.shear_MPa},{"iy_mm4",b.iy_mm4},
            {"iz_mm4",b.iz_mm4},{"torsion_mm4",b.torsion_mm4},{"roll_deg",b.roll_deg}};
    }
    return root;
}

std::optional<TrussDefinition> read_truss(const Json& root,bool assembly,bool supports_frame) {
    if(root.is_null())return std::nullopt;
    TrussDefinition d;
    // Part 86 and Assembly 65 through 68 only supported pinned joints.
    require(root.contains("frame")==supports_frame);
    d.frame=supports_frame&&root.at("frame").get<bool>();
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
        require(v.contains("rotation")==d.frame);
        if(d.frame){
            const auto& r=v.at("rotation");
            require(list(r,"fixed").size()==3&&list(r,"moment_Nmm").size()==3);
            for(int i=0;i<3;++i){
                j.rotation.fixed_rotation[i]=r.at("fixed").at(i).get<bool>();
                j.rotation.moment_Nmm[i]=r.at("moment_Nmm").at(i).get<double>();
            }
        }
        j.visible=v.at("visible").get<bool>();
        d.joints.push_back(std::move(j));
    }
    for(const auto& m:list(root,"sections")){
        d.sections.push_back({index(m.at("source")),m.at("segment"),index(m.at("first")),
            index(m.at("second")),m.at("young_MPa").get<double>(),m.at("area_mm2").get<double>()});
        require(m.contains("bending")==d.frame);
        if(d.frame){
            const auto& b=m.at("bending");
            d.sections.back().bending={b.at("shear_MPa").get<double>(),b.at("iy_mm4").get<double>(),
                b.at("iz_mm4").get<double>(),b.at("torsion_mm4").get<double>(),b.at("roll_deg").get<double>()};
        }
    }
    validate_truss(d,assembly);
    return d;
}
} // namespace zima::document
