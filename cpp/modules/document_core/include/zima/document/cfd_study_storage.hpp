#pragma once
#include <zima/document/cfd_study.hpp>
#include <nlohmann/json.hpp>
#include <set>

namespace zima::document {
inline void validate_cfd_studies(const std::vector<CfdStudy>& studies) {
    std::set<std::string> ids;
    for(const auto& row:studies)
        if(row.id.empty()||row.name.empty()||!ids.insert(row.id).second||
           (row.kind!="profile"&&row.kind!="wing"&&row.kind!="tunnel"&&row.kind!="pipe1d-v1")||
           (row.kind=="pipe1d-v1"&&row.source.empty()))
            throw std::invalid_argument("Invalid CFD study.");
}
inline nlohmann::json store_cfd_studies(const std::vector<CfdStudy>& studies) {
    validate_cfd_studies(studies);
    auto result=nlohmann::json::array();
    for(const auto& row:studies)
        result.push_back({{"id",row.id},{"name",row.name},{"kind",row.kind},
                          {"source",row.source},{"settings",row.settings}});
    return result;
}
inline std::vector<CfdStudy> read_cfd_studies(const nlohmann::json& root,bool current) {
    std::vector<CfdStudy> result;
    if(!current) {
        if(root.contains("cfd_studies")&&!root.at("cfd_studies").empty())
            throw std::invalid_argument("Invalid CFD study.");
        return result;
    }
    const auto& rows=root.at("cfd_studies");
    if(!rows.is_array())throw std::invalid_argument("Invalid CFD study.");
    for(const auto& row:rows) {
        auto& study=result.emplace_back();
        row.at("id").get_to(study.id);
        row.at("name").get_to(study.name);
        row.at("kind").get_to(study.kind);
        row.at("source").get_to(study.source);
        row.at("settings").get_to(study.settings);
    }
    validate_cfd_studies(result);
    return result;
}
}
