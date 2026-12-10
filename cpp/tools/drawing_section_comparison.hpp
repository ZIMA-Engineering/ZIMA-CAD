#pragma once
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace {
// These labels are refreshed by DrawingProjection from the source Section.
// Only the historical Drawing comparison ignores them. The independently
// refreshed original Part and converted Part must still agree on every label.
void omit_refreshed_section_labels(nlohmann::json& packet) {
    for(auto& sheet:packet.at("sheets"))for(auto& view:sheet.at("views")) {
        for(const auto* field:{"section_markers","section_snapshot"})
            if(view.contains(field))for(auto& section:view.at(field))
                section.at("sketch").erase("name");
        if(view.contains("section_component_names"))
            for(auto& name:view.at("section_component_names"))name="";
    }
}
void verify_section_label_comparison() {
    using nlohmann::json;
    const json section={{"id","section"},{"flip",false},
        {"sketch",{{"name","Old name"},{"points",{{1,2},{3,4}}}}}};
    const json original={{"sheets",json::array({{{"views",json::array({
        {{"section_markers",json::array({section})},{"section_snapshot",json::array({section})},
         {"section_component_names",{{"body","Old body name"}}}}})}}})}};
    auto refreshed=original;
    auto& view=refreshed["sheets"][0]["views"][0];
    view["section_markers"][0]["sketch"]["name"]="Current name";
    view["section_snapshot"][0]["sketch"]["name"]="Current name";
    view["section_component_names"]["body"]="Current body name";
    auto normalized=original;omit_refreshed_section_labels(normalized);
    auto compare=[&](json value){omit_refreshed_section_labels(value);return value==normalized;};
    if(!compare(refreshed))throw std::runtime_error("Derived Section label comparison failed");
    for(int variant=0;variant<4;++variant) {
        auto changed=refreshed;auto& candidate=changed["sheets"][0]["views"][0];
        if(variant==0)candidate["section_markers"][0]["id"]="different";
        if(variant==1)candidate["section_snapshot"][0]["flip"]=true;
        if(variant==2)candidate["section_markers"][0]["sketch"]["points"][0][0]=42;
        if(variant==3)candidate["section_component_names"]["different-body"]="New body";
        if(compare(changed))throw std::runtime_error("Section audit ignored geometry, side or identity");
    }
}
}
