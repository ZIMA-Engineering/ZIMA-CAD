#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <nlohmann/json.hpp>

namespace zima::assembly {
// Published v9: outer INI 42 / payload 56. The 44 / 58 extension adds FEM
// studies. Conversion is read-only and never rewrites sources or dependencies.
struct AssemblyFormatConversion {
    int source_version{};
    static int payload_version(const std::string& outer_version) {
        if(outer_version=="42")return 56;
        if(outer_version=="44")return 58;
        throw std::runtime_error("Unsupported ZIMA-CAD Assembly document format");
    }
    static AssemblyFormatConversion plan(const nlohmann::json& source) {
        const int version=source.at("format_version");
        if(version!=56&&version!=58)throw std::runtime_error("Invalid Assembly Container data");
        return {version};
    }
    void validate_source(const nlohmann::json& source) const {
        if(source_version<58&&source.contains("fem_studies"))throw std::runtime_error("Invalid Assembly FEM study.");
        if(source_version==58&&(!source.contains("fem_studies")||!source.at("fem_studies").is_array()))
            throw std::runtime_error("Invalid Assembly FEM study.");
    }
    void initialize_extension(AssemblyDocument& converted) const {
        // Explicit 56 -> 58 additive conversion. Existing geometry, placement,
        // references and mechanisms are retained; no implicit bond is created.
        if(source_version<58)converted.fem_studies.clear();
    }
};
}
