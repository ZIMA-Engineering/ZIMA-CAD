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
    const auto& g=d.gravity;
    for(double value:{g.density_kg_m3,g.acceleration_m_s2})require(value>0.&&std::isfinite(value));
    require(std::isfinite(g.azimuth_deg)&&g.elevation_deg>=-90.&&g.elevation_deg<=90.);
    require(!d.sketches.empty()&&!d.sections.empty()&&!d.joints.empty());
    for(const auto& p:d.profiles) {
        require(!p.name.empty()&&!p.loops.empty()&&std::isfinite(p.principal_deg));
        for(double v:{p.area_mm2,p.iy_mm4,p.iz_mm4})require(v>0.&&std::isfinite(v));
        for(const auto& loop:p.loops) {
            require(!loop.empty());
            for(std::size_t i=0;i<loop.size();++i){
                const auto& v=loop[i];const auto& w=loop[(i+1)%loop.size()];
                for(double x:{v.y,v.z,v.cy,v.cz,v.sweep})require(std::isfinite(x));
                if(v.sweep==0.)require(v.y!=w.y||v.z!=w.z);
                else {
                    const double a=v.y-v.cy,b=v.z-v.cz,c=std::cos(v.sweep),s=std::sin(v.sweep);
                    require(std::abs(v.sweep)<=6.28318530718&&std::hypot(a,b)>0.&&
                        std::hypot(v.cy+a*c-b*s-w.y,v.cz+a*s+b*c-w.z)<1e-6);
                }
            }
        }
    }
    std::set<TrussSketch> sources;
    for(const auto& sk:d.sketches) {
        require(!sk.sketch.empty() && sk.occurrence.empty()==sk.document.empty() &&
            (assembly||sk.occurrence.empty()) && sources.insert(sk).second);
    }
    std::set<std::vector<TrussAnchor>> unique;
    std::vector<std::set<std::pair<unsigned,std::string>>> incident(d.joints.size());
    std::set<std::pair<unsigned,unsigned>> edges;
    std::set<unsigned> used;
    for(const auto& p:d.measurements){
        require(p.index<(p.member?d.sections.size():d.joints.size()));
        require(p.fraction>=0&&p.fraction<=1&&(p.member||p.fraction==0));
    }
    for(const auto& m:d.sections) {
        if(m.material){
            const auto& mat=*m.material;
            require(mat.axis<=3);
            require(!mat.name.empty()&&mat.name.find_first_not_of(" \t\n\r")!=std::string::npos);
            require(std::isfinite(mat.density_kg_m3)&&mat.density_kg_m3>0.&&
                    std::isfinite(mat.shear_MPa)&&mat.shear_MPa>0.);
            require(!d.frame||m.bending.shear_MPa==mat.shear_MPa);
        }
        if(m.cable_initial_N)require(std::isfinite(*m.cable_initial_N)&&*m.cable_initial_N>=0.);
        require(std::isfinite(m.temperature.delta_K)&&std::isfinite(m.temperature.expansion_per_K)&&
                std::isfinite(m.temperature.delta_K*m.temperature.expansion_per_K));
        require(m.sketch<d.sketches.size()&&!m.segment.empty()&&m.first!=m.second&&
            m.first<d.joints.size()&&m.second<d.joints.size()&&
            std::isfinite(m.young_MPa)&&m.young_MPa>0.&&std::isfinite(m.area_mm2)&&m.area_mm2>0.&&
            edges.insert(std::minmax(m.first,m.second)).second);
        require(m.profile<=d.profiles.size()&&std::isfinite(m.profile_deg));
        if(m.profile){
            const auto& p=d.profiles[m.profile-1];
            require(m.area_mm2==p.area_mm2);
            if(d.frame)require(m.bending.iy_mm4==p.iy_mm4&&m.bending.iz_mm4==p.iz_mm4&&
                std::abs(m.bending.roll_deg-(m.profile_deg+p.principal_deg))<1e-9);
        }else require(m.profile_deg==0.);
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
        require(std::isfinite(j.mass_kg)&&j.mass_kg>=0.);
        for(double f:j.force_N)require(std::isfinite(f));
        for(double m:j.rotation.moment_Nmm)require(std::isfinite(m));
        require(d.frame||j.rotation==FrameJoint{});
        if(j.rotation.hinged)require(j.rotation.fixed_rotation==std::array<bool,3>{}&&
                                     j.rotation.moment_Nmm==std::array<double,3>{});
        for(const auto& a:j.anchors)require(incident[i].erase({a.sketch,a.segment})==1);
        require(incident[i].empty());
    }
}

Json truss_json(const TrussDefinition& d,bool assembly) {
    validate_truss(d,assembly);
    Json root={{"frame",d.frame},{"connect_crossings",d.connect_crossings},{"sources",Json::array()},
        {"joints",Json::array()},{"sections",Json::array()}};
    const auto& g=d.gravity;
    root["gravity"]={{"enabled",g.enabled},{"density_kg_m3",g.density_kg_m3},
                     {"acceleration_m_s2",g.acceleration_m_s2},{"azimuth_deg",g.azimuth_deg},
                     {"elevation_deg",g.elevation_deg}};
    root["measurements"]=Json::array();
    for(const auto& p:d.measurements)
        root["measurements"].push_back({{"member",p.member},{"index",p.index},{"fraction",p.fraction}});
    root["profiles"]=Json::array();
    for(const auto& p:d.profiles){
        auto loops=Json::array();
        for(const auto& loop:p.loops){
            auto edges=Json::array();
            for(const auto& v:loop)edges.push_back({v.y,v.z,v.cy,v.cz,v.sweep});
            loops.push_back(std::move(edges));
        }
        root["profiles"].push_back({{"name",p.name},{"loops",std::move(loops)},{"area_mm2",p.area_mm2},
            {"iy_mm4",p.iy_mm4},{"iz_mm4",p.iz_mm4},{"principal_deg",p.principal_deg}});
    }
    for(const auto& sk:d.sketches)
        root["sources"].push_back({{"occurrence",sk.occurrence},{"document",sk.document},{"sketch",sk.sketch}});
    for(const auto& j:d.joints) {
        auto anchors=Json::array();
        for(const auto& a:j.anchors)
            anchors.push_back({{"source",a.sketch},{"segment",a.segment},{"point",a.point}});
        root["joints"].push_back({{"anchors",std::move(anchors)},{"fixed",j.fixed},
            {"force_N",j.force_N},{"visible",j.visible},{"mass_kg",j.mass_kg}});
        if(d.frame)root["joints"].back()["rotation"]={{"fixed",j.rotation.fixed_rotation},{"moment_Nmm",j.rotation.moment_Nmm},{"hinged",j.rotation.hinged}};
    }
    for(const auto& m:d.sections){
        root["sections"].push_back({{"source",m.sketch},{"segment",m.segment},
        {"first",m.first},{"second",m.second},{"young_MPa",m.young_MPa},{"area_mm2",m.area_mm2},
        {"delta_K",m.temperature.delta_K},{"expansion_per_K",m.temperature.expansion_per_K}});
        auto& material=root["sections"].back()["material"];
        if(m.material)material={{"name",m.material->name},{"from_part",m.material->from_part},{"axis",m.material->axis},
            {"density_kg_m3",m.material->density_kg_m3},{"shear_MPa",m.material->shear_MPa}};
        root["sections"].back()["cable_initial_N"]=m.cable_initial_N?Json(*m.cable_initial_N):Json(nullptr);
        const auto& b=m.bending;
        if(m.profile){
            root["sections"].back()["profile"]=m.profile;
            root["sections"].back()["profile_deg"]=m.profile_deg;
        }
        if(d.frame)root["sections"].back()["bending"]={{"shear_MPa",b.shear_MPa},{"iy_mm4",b.iy_mm4},
            {"iz_mm4",b.iz_mm4},{"torsion_mm4",b.torsion_mm4},{"roll_deg",b.roll_deg}};
    }
    return root;
}

std::optional<TrussDefinition> read_truss(const Json& root,bool assembly,bool supports_frame,bool supports_profiles,bool joint_types,bool thermal_and_points,bool cables,bool materials) {
    if(root.is_null())return std::nullopt;
    TrussDefinition d;
    // Part 91 / Assembly 73 introduce both cable sections and self-weight.
    // Previous studies have no gravity, even when they have catalog profiles.
    require(root.contains("gravity")==cables);
    if(cables){
        const auto& g=root.at("gravity");
        for(auto key:{"density_kg_m3","acceleration_m_s2","azimuth_deg","elevation_deg"})
            require(g.at(key).is_number());
        d.gravity={g.at("enabled").get<bool>(),g.at("density_kg_m3").get<double>(),
            g.at("acceleration_m_s2").get<double>(),g.at("azimuth_deg").get<double>(),
            g.at("elevation_deg").get<double>()};
    }
    // Part 86 and Assembly 65 through 68 only supported pinned joints.
    require(root.contains("frame")==supports_frame);
    // Part 87 and Assembly 69 used only numeric properties and the bending roll.
    require(root.contains("profiles")==supports_profiles);
    if(supports_profiles)for(const auto& row:list(root,"profiles")){
        auto& p=d.profiles.emplace_back();
        p.name=row.at("name");p.area_mm2=row.at("area_mm2");p.iy_mm4=row.at("iy_mm4");
        p.iz_mm4=row.at("iz_mm4");p.principal_deg=row.at("principal_deg");
        for(const auto& loop:list(row,"loops")){
            require(loop.is_array());
            auto& out=p.loops.emplace_back();
            for(const auto& v:loop){
                require(v.is_array()&&v.size()==5);
                out.push_back({v.at(0),v.at(1),v.at(2),v.at(3),v.at(4)});
            }
        }
    }
    // Part 89 -> 90, Assembly 71 -> 72. Existing studies have no
    // measurements or thermal strain. Never alter the original references.
    require(root.contains("measurements")==thermal_and_points);
    if(thermal_and_points)for(const auto& p:list(root,"measurements"))
        d.measurements.push_back({p.at("member").get<bool>(),index(p.at("index")),p.at("fraction").get<double>()});
    d.frame=supports_frame&&root.at("frame").get<bool>();
    d.connect_crossings=root.at("connect_crossings").get<bool>();
    for(const auto& s:list(root,"sources"))
        d.sketches.push_back({s.at("occurrence"),s.at("document"),s.at("sketch")});
    for(const auto& v:list(root,"joints")) {
        TrussJoint j;
        require(v.contains("mass_kg")==materials);
        if(materials){
            require(v.at("mass_kg").is_number());
            j.mass_kg=v.at("mass_kg").get<double>();
        }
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
            require(r.contains("hinged")==joint_types);
            // Frames through Part 88 / Assembly 70 share every rotation.
            if(joint_types)j.rotation.hinged=r.at("hinged").get<bool>();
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
        // Old studies retain their numeric properties even if a source Part
        // now has a material. Library entries never depend on a file path.
        require(m.contains("material")==materials);
        if(materials&&!m.at("material").is_null()){
            const auto& mat=m.at("material");
            require(mat.at("density_kg_m3").is_number()&&mat.at("shear_MPa").is_number());
            d.sections.back().material=MemberMaterial{mat.at("name").get<std::string>(),
                mat.at("density_kg_m3").get<double>(),mat.at("shear_MPa").get<double>(),mat.at("from_part").get<bool>(),index(mat.at("axis"))};
        }
        require(m.contains("delta_K")==thermal_and_points&&m.contains("expansion_per_K")==thermal_and_points);
        if(thermal_and_points)d.sections.back().temperature={m.at("delta_K").get<double>(),m.at("expansion_per_K").get<double>()};
        // Payloads before Part 91 / Assembly 73 always used bilateral members.
        require(m.contains("cable_initial_N")==cables);
        if(cables&&!m.at("cable_initial_N").is_null()){
            require(m.at("cable_initial_N").is_number());
            d.sections.back().cable_initial_N=m.at("cable_initial_N").get<double>();
        }else d.sections.back().cable_initial_N.reset();
        require(m.contains("profile")==m.contains("profile_deg"));
        if(m.contains("profile")){
            require(supports_profiles);
            d.sections.back().profile=index(m.at("profile"));
            require(d.sections.back().profile!=0);
            d.sections.back().profile_deg=m.at("profile_deg").get<double>();
        }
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
Json truss_studies_json(const TrussStudies& studies,bool assembly) {
    if(studies.empty())return nullptr;
    auto rows=Json::array();
    for(const auto& [id,study]:studies){
        require(id>0);
        rows.push_back({{"id",id},{"definition",truss_json(study,assembly)}});
    }
    return rows;
}
TrussStudies read_truss_studies(const Json& root,bool assembly,int version) {
    TrussStudies studies;
    if(root.is_null())return studies;
    // Convert a single legacy definition to study 1 without changing its bindings.
    if(version<(assembly?71:89)){
        require(root.is_object());
        studies.emplace(1,read_truss(root,assembly,version>=(assembly?69:87),version>=(assembly?70:88),false,false,false,false).value());
        return studies;
    }
    require(root.is_array()&&!root.empty());
    for(const auto& row:root){
        const auto id=index(row.at("id"));
        require(id>0&&!studies.contains(id)&&row.at("definition").is_object());
        studies.emplace(id,read_truss(row.at("definition"),assembly,true,true,true,version>=(assembly?72:90),version>=(assembly?73:91),version>=(assembly?74:92)).value());
    }
    return studies;
}
} // namespace zima::document
