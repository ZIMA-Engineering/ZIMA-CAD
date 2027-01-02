#pragma once
#include <zima/document/part_document.hpp>
#include <nlohmann/json.hpp>

namespace zima::document {
// Published v9 Parts use outer INI 59 / payload 82. The additive 60 / 83
// extension introduces a V-pulley feature. The 61 / 84 extension adds explicitly
// modeled threads and version-4 mechanical gearing; earlier thread definitions
// retain their cosmetic behavior and version-3 gear kinds retain their geometry.
// The 62 / 85 extension records exact calculated-prefix scope without dropping
// deferred authored history. Conversion runs only in memory. Never rewrite an input's
// version before checking its original calculated-definition fingerprint.
struct PartFormatConversion {
    int source_version{};
    static int payload_version(const std::string& outer_version) {
        if(outer_version=="59")return 82;
        if(outer_version=="60")return 83;
        if(outer_version=="61")return 84;
        if(outer_version=="62")return 85;
        if(outer_version=="63")return 86;
        if(outer_version=="64")return 87; // Rigid-frame inputs in sketch_truss.
        if(outer_version=="81")return 104; // Multi-body print placements.
        if(outer_version=="80")return 103; // Ordered Tree groups and centered free Profiles.
        if(outer_version=="79")return 102; // Part-owned 3D print setups.
        if(outer_version=="78")return 101; // Parts with internal infill.
        if(outer_version=="77")return 100; // Manufacturing tolerances and inspection chains.
        if(outer_version=="76")return 99; // CAM press brake studies.
        if(outer_version=="75")return 98; // Panel hems and sheet panels.
        if(outer_version=="74")return 97; // Point trajectories in Modeling Features.
        if(outer_version=="73")return 96; // Native stock in an editable Body.
        if(outer_version=="72")return 95; // Optional local Body materials.
        if(outer_version=="71")return 94; // Explicit transition-tab rim attachment.
        if(outer_version=="70")return 93; // Part blocks, transition tabs and CFD study definitions.
        if(outer_version=="69")return 92; // Member materials and joint masses.
        if(outer_version=="68")return 91; // Straight tension-only members and initial tension.
        if(outer_version=="67")return 90; // Member temperatures and measurement points.
        if(outer_version=="66")return 89; // Independent member FEM studies.
        if(outer_version=="65")return 88; // Embedded member sections, empty on conversion.
        throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
    }
    static PartFormatConversion plan(const nlohmann::json& source) {
        const int version=source.at("format_version");
        if(version<82||version>104)
            throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        return {version};
    }
    void validate_source(const nlohmann::json& source) const {
        const ManufacturingTolerance empty_rule;
        if((source_version>=103)!=source.contains("feature_groups")||
           (source_version>=102)!=source.contains("print_studies"))
            throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        if(source_version==101&&std::ranges::none_of(source.at("history"),[](const auto& item){return item.contains("infill");}))
            throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        for(const auto& item:source.at("history"))
            if(item.contains("infill")!=(item.at("type")=="infill")||(source_version<101&&item.contains("infill")))
                throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        if(source_version<100&&source.contains("tolerances")&&source.at("tolerances")!=nlohmann::json::parse(store_tolerances({},&empty_rule)))throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        if(source_version<99&&source.contains("brake_studies")&&!source.at("brake_studies").empty())
            throw std::invalid_argument("Invalid press brake study.");
        // 97 -> 98. Older Parts have no face-driven panel hems. All existing
        // surface offsets remain ordinary thickenings, including symmetric ones.
        // The native readers supply nullopt and false respectively.
        for(const auto& item:source.at("history"))
            if(item.contains("surface_thicken")&&(item.at("surface_thicken").contains("sheet_panel")||
                    item.at("surface_thicken").contains("panel_hem"))&&
                    (source_version<98||item.at("type")!="surface_thicken"))
                throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        // 96 -> 97 adds an explicit result kind. Existing point-only
        // Sketches retain their authored side state and result type.
        if(source_version<97)for(const auto& item:source.at("history"))
            if(item.contains("feature")&&item.at("feature").is_object()&&item.at("feature").value("result_type","")=="curves")
                throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        // 95 -> 96. Existing STEP imports retain frozen geometry without
        // acquiring an external document dependency.
        for(const auto& item:source.at("history"))
            if(item.contains("stock")&&(source_version<96||item.at("type")!="imported_step"))
                throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        // 94 -> 95. Pre-extension rows have no local material. Their empty
        // optional continues to resolve against the current Part material.
        if(source_version<95)for(const auto& body:source.at("body_history").at("bodies"))
            if(body.contains("material_override"))
                throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
        if(source.contains("sketch_truss")!=(source_version>=86))
            throw std::runtime_error("Invalid Part sketch truss extension");
        if(source_version<85&&source.contains("calculated_scope"))
            throw std::runtime_error("Unsupported calculated Body cache format");
        if(source_version>=85)static_cast<void>(source.at("calculated_scope"));
        for(const auto& row:source.at("history")) {
            if(source_version<94&&row.contains("sheet_tab")&&row.at("sheet_tab").contains("rim"))
                throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
            if(source_version<93&&(row.at("type")=="block"||row.contains("block")||
                row.at("type")=="sheet_tab"||row.contains("sheet_tab")))
                throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
            if(source_version==82&&(row.at("type")=="mech_v_pulley"||row.contains("mech_v_pulley")))
                throw std::runtime_error("V-pulley definitions require Part format 83");
            if(source_version<84&&((row.contains("modeled")&&
                    (row.at("type")=="thread"||row.at("type")=="shaft_thread"||row.at("type")=="hole"))||
                    (row.at("type")=="shaft_thread"&&row.contains("left_hand"))))
                throw std::runtime_error("Modeled thread definitions require Part format 84");
            if(source_version<84&&row.contains("mech_gear")&&row.at("mech_gear").at("version")!=3)
                throw std::runtime_error("Unsupported involute gear definition");
        }
    }
    // Explicit 84 -> 85 conversion: existing caches cover complete history.
    // Their original definition fingerprint is checked before this default is
    // used. A missing cache remains missing; no geometry or cursor is changed.
    nlohmann::json calculation_scope(const nlohmann::json& source) const {
        return source_version<85?nlohmann::json(nullptr):source.at("calculated_scope");
    }
    void initialize_extension(PartDocument& converted) const {
        // 103 -> 104. read_print_studies maps each old Body to one unshifted
        // entry, preserving the original plate and simulation definitions.
        // 102 -> 103. Existing history is ungrouped. Profiles keep their signed skin.
        if(source_version<103)converted.feature_groups.clear();
        // 101 -> 102. No CAM print jobs are inferred from existing solids or infill.
        if(source_version<102)converted.print_studies.clear();
        // 100 -> 101 adds an optional history kind. Existing histories have no infill.
        if(source_version<101)for(auto& row:converted.history)row.infill={};
        // 98 -> 99. Never infer a manufacturing order from construction history.
        if(source_version<99)converted.brake_studies.clear();
        if(source_version<98)for(auto& row:converted.history) {
            row.surface_thicken.hem.reset();
            row.surface_thicken.sheet_panel=false;
        }
        // 85 -> 86. Older files contain no sketch truss inputs.
        if(source_version<86)converted.sketch_trusses.clear();
        // Explicit 82 -> 83 converter: old features have no pulley definition.
        // Their identities, placements, sides, private geometry and calculated
        // packets have already been validated by the version-82 reader. Retain
        // all of them, including last valid frames and unresolved definitions.
        // 93 -> 94. An end does not identify a particular skin or trimmed
        // descendant. Preserve its offset from the whole arc until repicked.
        if(source_version<94)for(auto& row:converted.history)row.sheet_tab.rim.reset();
        if(source_version<93)for(auto& row:converted.history)row.block.reset();
        if(source_version==82)
            for(auto& row:converted.history)row.mech_v_pulley=MechVPulleyParameters{};
        // Explicit 83 -> 84 default initialization. It changes no material,
        // reference, frame or calculated fingerprint and never writes a file.
        if(source_version<84)for(auto& row:converted.history) {
            row.hole.thread_modeled=false;row.thread.modeled=false;
            row.shaft_thread.modeled=false;row.shaft_thread.left_hand=false;
        }
    }
};
}
