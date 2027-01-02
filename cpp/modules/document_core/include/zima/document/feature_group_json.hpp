#pragma once
#include <zima/document/feature_group.hpp>
#include <nlohmann/json.hpp>
#include <set>

namespace zima::document {
inline void validate_feature_groups(const std::vector<FeatureGroup>& groups) {
    std::set<std::string> ids;
    std::set<int> numbers;
    for(const auto& group:groups) {
        if(group.id.empty()||group.number<=0||group.members.size()<2||
           !ids.insert(group.id).second||!numbers.insert(group.number).second)
            throw std::invalid_argument("Invalid feature group.");
        for(const auto& member:group.members)
            if(member.empty()||!ids.insert(member).second)throw std::invalid_argument("Invalid feature group.");
    }
}
inline nlohmann::json store_feature_groups(const std::vector<FeatureGroup>& groups) {
    validate_feature_groups(groups);
    auto result=nlohmann::json::array();
    for(const auto& group:groups)
        result.push_back({{"id",group.id},{"number",group.number},{"members",group.members}});
    return result;
}
inline std::vector<FeatureGroup> read_feature_groups(const nlohmann::json& rows) {
    if(!rows.is_array())throw std::invalid_argument("Invalid feature group.");
    std::vector<FeatureGroup> result;
    for(const auto& row:rows) {
        if(!row.is_object()||row.size()!=3||!row.at("number").is_number_integer())
            throw std::invalid_argument("Invalid feature group.");
        result.push_back({row.at("id").get<std::string>(),row.at("number").get<int>(),
                          row.at("members").get<std::vector<std::string>>()});
    }
    validate_feature_groups(result);
    return result;
}
}
