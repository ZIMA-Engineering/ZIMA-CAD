#pragma once
#include <zima/document/part_document.hpp>
#include <nlohmann/json.hpp>

namespace zima::document {
// Published v9 Parts use outer INI 59 / payload 82. The additive 60 / 83
// extension introduces a V-pulley feature without changing existing definitions.
// Conversion runs only in memory. In particular, never rewrite an input's
// version before checking its original calculated-definition fingerprint.
struct PartFormatConversion {
    int source_version{};
    static int payload_version(const std::string& outer_version) {
        if(outer_version=="59")return 82;
        if(outer_version=="60")return 83;
        throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
    }
    static PartFormatConversion plan(const nlohmann::json& source) {
        const int version=source.at("format_version");
        if(version!=82&&version!=83)
            throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        return {version};
    }
    void validate_source(const nlohmann::json& source) const {
        if(source_version!=82)return;
        for(const auto& row:source.at("history"))
            if(row.at("type")=="mech_v_pulley"||row.contains("mech_v_pulley"))
                throw std::runtime_error("V-pulley definitions require Part format 83");
    }
    void initialize_extension(PartDocument& converted) const {
        if(source_version!=82)return;
        // Explicit 82 -> 83 converter: old features have no pulley definition.
        // Their identities, placements, sides, private geometry and calculated
        // packets have already been validated by the version-82 reader. Retain
        // all of them, including last valid frames and unresolved definitions.
        for(auto& row:converted.history)row.mech_v_pulley=MechVPulleyParameters{};
    }
};
}
