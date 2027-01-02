#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <nlohmann/json.hpp>

namespace zima::assembly {
// 42/56 is the v9 baseline. 43/57 introduced experimental pitch supports,
// 44/58 shipped FEM without those supports. 45/59 combines both extensions.
// 46/60 adds a roller chain pitch pair and an optional Point on Curve3D.
// 47/61 adds the exact Sketch entity and the path carrier, if any.
// 48/62 adds the follower contact kind and roller radius in millimetres.
// 49/63 adds optional named positions on immediate component occurrences.
// 50/64 adds independent position mates, the selected position and a spatial program.
// 51/65 adds optional sketch truss inputs, without analysis results.
// 52/66 adds Assembly-owned welds and their calculated deposits.
// 53/67 adds explicit weld selections and elastic constants to FEM studies.
// 54/68 adds resistance spots and direct FEM contact discs.
// Reading an old file never rewrites that file or its dependencies.
struct AssemblyFormatConversion {
    int source_version{};
    static int payload_version(const std::string& outer_version) {
        if(outer_version=="42")return 56;
        if(outer_version=="43")return 57;
        if(outer_version=="44")return 58;
        if(outer_version=="45")return 59;
        if(outer_version=="46")return 60;
        if(outer_version=="47")return 61;
        if(outer_version=="48")return 62;
        if(outer_version=="49")return 63;
        if(outer_version=="50")return 64;
        if(outer_version=="51")return 65;
        if(outer_version=="52")return 66;
        if(outer_version=="53")return 67;
        if(outer_version=="54")return 68;
        if(outer_version=="55")return 69; // Rigid-frame inputs in sketch_truss.
        if(outer_version=="63")return 77; // Signed weld caps and straight flare joints.
        if(outer_version=="74")return 88; // Ordered Tree groups.
        if(outer_version=="73")return 87; // Named exploded views and manufacturing tolerance.
        if(outer_version=="72")return 86; // Tolerance studies.
        if(outer_version=="71")return 85; // Optional division of straight and circular Frame members.
        if(outer_version=="70")return 84; // Assembly-owned component sets and linked placements.
        if(outer_version=="69")return 83; // Live frame sources in Mirrors and Patterns.
        if(outer_version=="68")return 82; // Frame roll, section copes and independent copy orientation.
        if(outer_version=="67")return 81; // Acknowledged, unresolved frame definitions.
        if(outer_version=="66")return 80; // Frame heights and oriented circular paths.
        if(outer_version=="65")return 79; // Sketch-driven frames and position sharing.
        if(outer_version=="64")return 78; // Connected fillet runs, corner solutions and rim depth.
        if(outer_version=="62")return 76; // Named CFD definitions, no result caches.
        if(outer_version=="61")return 75; // Gear teeth as a component placement reference.
        if(outer_version=="60")return 74; // Member materials and joint masses.
        if(outer_version=="59")return 73; // Straight tension-only members and initial tension.
        if(outer_version=="58")return 72; // Member temperatures and measurement points.
        if(outer_version=="57")return 71; // Independent member FEM studies.
        if(outer_version=="56")return 70; // Embedded member sections, empty on conversion.
        throw std::runtime_error("Unsupported ZIMA-CAD Assembly document format");
    }
    static AssemblyFormatConversion plan(const nlohmann::json& source) {
        const int version=source.at("format_version");
        if(version<56||version>88)throw std::runtime_error("Invalid Assembly Container data");
        return {version};
    }
    void validate_source(const nlohmann::json& source) const {
        if((source_version>=88)!=source.contains("feature_groups"))throw std::runtime_error("Invalid Assembly Container data");
        if((source_version>=87)!=source.contains("explosions"))throw std::runtime_error("Invalid Assembly Container data");
        if(source_version<86&&source.contains("tolerances"))throw std::runtime_error("Invalid Assembly Container data");
        if(source_version<84&&source.contains("component_sets"))throw std::runtime_error("Invalid Assembly Container data");
        if(source_version<83&&source.contains("frame_copy_sources"))throw std::runtime_error("Invalid Assembly Container data");
        if(source_version<79&&source.contains("frames"))throw std::runtime_error("Invalid Assembly Container data");
        if(source.contains("welds")!=(source_version>=66)||(source_version>=66&&!source.at("welds").is_array()))
            throw std::runtime_error("Invalid weld definition.");
        if(source.contains("sketch_truss")!=(source_version>=65))
            throw std::runtime_error("Invalid Assembly sketch truss extension");
        if(source_version<58&&source.contains("fem_studies"))
            throw std::runtime_error("Invalid Assembly FEM study.");
        if(source_version>=58&&(!source.contains("fem_studies")||!source.at("fem_studies").is_array()))
            throw std::runtime_error("Invalid Assembly FEM study.");
        if(source_version>=58)for(const auto& study:source.at("fem_studies"))
            if(study.contains("welds")!=(source_version>=67))
                throw std::runtime_error("Invalid Assembly FEM study.");
        if(source_version>=66)for(const auto& weld:source.at("welds"))
            if(weld.contains("spot")!=(source_version>=68)||(source_version<68&&weld.at("kind")=="spot"))
                throw std::runtime_error("Invalid weld definition.");
        if(source_version>=67)for(const auto& study:source.at("fem_studies"))
            for(const auto& weld:study.at("welds"))if(weld.contains("spot")!=(source_version>=68))
                throw std::runtime_error("Invalid Assembly FEM study.");
        // Old components have no presets. Reject newer data disguised as
        // an old file rather than silently changing the meaning of its rows.
        if(source_version<63)for(const auto& component:source.at("components"))
            if(component.contains("positions"))throw std::runtime_error("Invalid Assembly Container data");
        for(const auto& mechanism:source.at("mechanisms")) {
            if(source_version<64&&mechanism.contains("program"))
                throw std::runtime_error("Invalid native mechanism definition");
            if(mechanism.contains("follower")!=(source_version>=60))
                throw std::runtime_error("Invalid native mechanism definition");
            if(source_version>=60&&!mechanism.at("follower").is_null()) {
                const auto& binding=mechanism.at("follower");
                if(binding.contains("sketch_entity_id")!=(source_version>=61)||
                   binding.contains("carrier_id")!=(source_version>=61)||
                   binding.contains("point_occurrence_id")!=(source_version>=61)||
                   binding.contains("point_document_id")!=(source_version>=61)||
                   binding.contains("path_document_id")!=(source_version>=61)||
                   binding.contains("contact")!=(source_version>=62)||
                   binding.contains("roller_radius")!=(source_version>=62))
                    throw std::runtime_error("Invalid native mechanism definition");
            }
            for(const auto& coupling:mechanism.at("couplings")) {
                if(source_version<60&&coupling.contains("pitch_transmission")&&
                        coupling.at("pitch_transmission").is_object()&&
                        coupling.at("pitch_transmission").value("kind","")=="roller_chain")
                    throw std::runtime_error("Invalid native mechanism definition");
                const bool present=coupling.contains("pitch_transmission");
                if((source_version>=59&&!present)||((source_version==56||source_version==58)&&present))
                    throw std::runtime_error("Invalid native mechanism definition");
            }
        }
    }
    void initialize_extension(AssemblyDocument& converted) const {
        // Explicit 56/57 -> 58 additive conversion: no authored analysis,
        // geometry, connection or hidden automatic calculation is invented.
        if(source_version<58)converted.fem_studies.clear();
        if(source_version<60)for(auto& mechanism:converted.mechanisms)mechanism.follower.reset();
        // A 60 route always used the fixed Assembly frame, even when it
        // referenced a moving component. Do not infer motion on read.
        if(source_version==60)for(auto& mechanism:converted.mechanisms)if(mechanism.follower) {
            mechanism.follower->sketch_entity_id.clear();
            mechanism.follower->carrier_id.clear();
            mechanism.follower->point_occurrence_id.clear();
            mechanism.follower->point_document_id.clear();
            mechanism.follower->path_document_id.clear();
        }
        if(source_version!=56&&source_version!=58)return;
        // Upgrade a manual-only coupling to 59. Existing manually authored ratio/lead,
        // joint IDs, phase, supports, limits and release decisions are unchanged.
        for(auto& mechanism:converted.mechanisms)for(auto& coupling:mechanism.couplings)
            coupling.pitch_transmission.reset();
    }
};
}
