#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <nlohmann/json.hpp>

namespace zima::assembly {
// 42/56 is the v9 baseline. 43/57 introduced experimental pitch supports,
// 44/58 shipped FEM without those supports. 45/59 combines both extensions.
// Reading an old file never rewrites that file or its dependencies.
struct AssemblyFormatConversion {
    int source_version{};
    static int payload_version(const std::string& outer_version) {
        if(outer_version=="42")return 56;
        if(outer_version=="43")return 57;
        if(outer_version=="44")return 58;
        if(outer_version=="45")return 59;
        throw std::runtime_error("Unsupported ZIMA-CAD Assembly document format");
    }
    static AssemblyFormatConversion plan(const nlohmann::json& source) {
        const int version=source.at("format_version");
        if(version<56||version>59)throw std::runtime_error("Invalid Assembly Container data");
        return {version};
    }
    void validate_source(const nlohmann::json& source) const {
        if(source_version<58&&source.contains("fem_studies"))
            throw std::runtime_error("Invalid Assembly FEM study.");
        if(source_version>=58&&(!source.contains("fem_studies")||!source.at("fem_studies").is_array()))
            throw std::runtime_error("Invalid Assembly FEM study.");
        for(const auto& mechanism:source.at("mechanisms"))for(const auto& coupling:mechanism.at("couplings")) {
            const bool present=coupling.contains("pitch_transmission");
            if((source_version==59&&!present)||((source_version==56||source_version==58)&&present))
                throw std::runtime_error("Invalid native mechanism definition");
        }
    }
    void initialize_extension(AssemblyDocument& converted) const {
        // Explicit 56/57 -> 58 additive conversion: no authored analysis,
        // geometry, connection or hidden automatic calculation is invented.
        if(source_version<58)converted.fem_studies.clear();
        if(source_version!=56&&source_version!=58)return;
        // Upgrade a manual-only coupling to 59. Existing manually authored ratio/lead,
        // joint IDs, phase, supports, limits and release decisions are unchanged.
        for(auto& mechanism:converted.mechanisms)for(auto& coupling:mechanism.couplings)
            coupling.pitch_transmission.reset();
    }
};
}
