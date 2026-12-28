#pragma once
#include <zima/document/derived_copy.hpp>
#include <zima/document/placement_json.hpp>
#include <nlohmann/json.hpp>
namespace zima::document {
inline void to_json(nlohmann::json& j,const DerivedCopyParameters& m) {
    const auto& p=m.resolved_plane;const auto& r=m.reference;
    j={{"source_ids",m.source_ids},{"value_locks",m.value_locks},{"reference",{{"owner_id",r.owner_id},{"semantic_key",r.semantic_key},{"instance_path",r.instance_path},{"offset",r.offset}}},
        {"point",{p.point.x,p.point.y,p.point.z}},{"normal",{p.normal.x,p.normal.y,p.normal.z}},
        {"reference_valid",m.reference_valid},{"subtract_source",m.subtract_source},{"pattern",nullptr}};
    if(m.pattern){const auto& p=*m.pattern;j["pattern"]={{"circular",p.circular},{"count",p.count},{"angle_degrees",p.angle_degrees},
        {"full_circle",p.full_circle},{"origin",{p.origin.x,p.origin.y,p.origin.z}},{"axis",{p.axis.x,p.axis.y,p.axis.z}},
        {"excluded_copies",p.excluded_copies},{"path",nullptr},{"linear",nlohmann::json::array()}};
        // The original distribution has no screw motion. Keep its exact
        // representation when all four optional increments are zero.
        if(p.axial_step!=0.||std::ranges::any_of(p.linear,[](const auto& d){return d.twist_degrees!=0.;}))
            j["pattern"]["screw"]={{"version",1},{"axial_step",p.axial_step},
                {"twist_degrees",{p.linear[0].twist_degrees,p.linear[1].twist_degrees,p.linear[2].twist_degrees}}};
        if(p.path) {
            const auto& path=*p.path;
            auto& out=j["pattern"]["path"];
            out={{"start",path.start},{"spacing",path.spacing},{"full_path",path.full_path},
                {"reversed",path.reversed},{"follow_tangent",path.follow_tangent},
                {"sketch",m.path_sketch},{"plane",nullptr},{"stations",nlohmann::json::array()}};
            if(m.path_plane)out["plane"]=*m.path_plane;
            for(const auto& s:path.stations)out["stations"].push_back({
                {"point",{s.point.x,s.point.y,s.point.z}},
                {"tangent",{s.tangent.x,s.tangent.y,s.tangent.z}}});
        }
        for(const auto& d:p.linear)j["pattern"]["linear"].push_back({{"local_axis",d.local_axis},{"count",d.count},
            {"reverse_count",d.reverse_count},{"distribution",static_cast<int>(d.distribution)},{"spacing",d.spacing},
            {"direction",{d.direction.x,d.direction.y,d.direction.z}}});
    }
}
inline void from_json(const nlohmann::json& j,DerivedCopyParameters& m) {
    m.value_locks=j.value("value_locks",std::set<std::string>{});
    m.source_ids=j.at("source_ids").get<std::vector<std::string>>();
    if(std::ranges::any_of(m.source_ids,
            [](const auto& id){return id.empty();})||
            std::set<std::string>(m.source_ids.begin(),m.source_ids.end()).size()!=
                m.source_ids.size())
        throw std::invalid_argument("Copy requires distinct nonempty sources.");
    const auto& r=j.at("reference");
    m.reference={r.at("instance_path"),r.at("owner_id"),r.at("semantic_key"),r.at("offset")};
    const auto& p=j.at("point");const auto& n=j.at("normal");
    m.resolved_plane=kernel::normalized_mirror_plane({{p.at(0),p.at(1),p.at(2)},{n.at(0),n.at(1),n.at(2)}});
    m.reference_valid=j.at("reference_valid");
    m.subtract_source=j.at("subtract_source");
    m.path_sketch.clear();m.path_plane.reset();m.pattern.reset();
    if(!j.at("pattern").is_null()) {const auto& p=j.at("pattern");kernel::PatternRequest pattern;
        pattern.circular=p.at("circular");pattern.count=p.at("count");pattern.angle_degrees=p.at("angle_degrees");pattern.full_circle=p.at("full_circle");
        pattern.excluded_copies=p.at("excluded_copies").get<std::set<std::string>>();
        const auto vector=[&](const char* key){const auto& v=p.at(key);return kernel::Vec3{v.at(0),v.at(1),v.at(2)};};
        pattern.origin=vector("origin");pattern.axis=vector("axis");
        if(!p.at("path").is_null()) {
            const auto& in=p.at("path");kernel::PlanarPatternRequest path;
            path.start=in.at("start");path.spacing=in.at("spacing");path.full_path=in.at("full_path");
            path.reversed=in.at("reversed");path.follow_tangent=in.at("follow_tangent");
            m.path_sketch=in.at("sketch").get<std::string>();
            if(!in.at("plane").is_null())m.path_plane=in.at("plane").get<ConstructionReference>();
            if(pattern.circular||pattern.count<2||pattern.count>1000||
                    !std::isfinite(path.start)||path.start<0||!std::isfinite(path.spacing)||path.spacing<=0||
                    in.at("stations").size()>1000)
                throw std::invalid_argument("Invalid Pattern path distribution.");
            for(const auto& entry:in.at("stations")) {
                const auto& point=entry.at("point");const auto& tangent=entry.at("tangent");
                kernel::PatternPathStation station{{point.at(0),point.at(1),point.at(2)},
                    {tangent.at(0),tangent.at(1),tangent.at(2)}};
                for(double v:{station.point.x,station.point.y,station.point.z,station.tangent.x,station.tangent.y,station.tangent.z})
                    if(!std::isfinite(v))throw std::invalid_argument("Invalid Pattern path distribution.");
                path.stations.push_back(station);
            }
            pattern.path=std::move(path);
        }
        if(p.at("linear").size()!=3)throw std::invalid_argument("Pole potřebuje tři místní směrové sloty.");
        for(std::size_t i=0;i<3;++i){const auto& value=p.at("linear").at(i);auto& d=pattern.linear[i];
            d.local_axis=value.at("local_axis");d.count=value.at("count");d.reverse_count=value.at("reverse_count");
            if(d.local_axis < -1 || d.local_axis > 2)throw std::invalid_argument("Neplatná místní osa Pole.");
            d.distribution=static_cast<kernel::PatternDistribution>(value.at("distribution").get<int>());d.spacing=value.at("spacing");
            const auto& v=value.at("direction");d.direction={v.at(0),v.at(1),v.at(2)};
        }
        if(p.contains("screw")){
            const auto& screw=p.at("screw");
            const auto& twists=screw.at("twist_degrees");
            if(!screw.at("version").is_number_integer()||screw.at("version")!=1||
                !twists.is_array()||twists.size()!=3||!screw.at("axial_step").is_number())
                throw std::invalid_argument("Invalid Pattern increments.");
            pattern.axial_step=screw.at("axial_step");
            for(std::size_t i=0;i<3;++i){
                if(!twists.at(i).is_number())throw std::invalid_argument("Invalid Pattern increments.");
                pattern.linear[i].twist_degrees=twists.at(i);
            }
            kernel::validate_pattern_increments(pattern);
        }
        if(!pattern.path||m.reference_valid)static_cast<void>(kernel::validated_pattern(pattern));
        else if(std::ranges::any_of(pattern.excluded_copies,[](const auto& id){return !kernel::valid_pattern_exclusion(id);}))
            throw std::invalid_argument("Invalid Pattern occurrence exclusion.");
        m.pattern=std::move(pattern);
    }
}
}
