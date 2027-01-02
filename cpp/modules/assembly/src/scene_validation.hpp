#pragma once

#include <zima/assembly/assembly_document.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <unordered_set>

namespace zima::assembly::detail {

inline void validate_scene_definition(const AssemblyDocument& source) {
    source.validate_mechanisms();
    if(std::ranges::count_if(source.components,[](const auto& value){return is_skeleton(value);})>1)
        throw std::runtime_error("An Assembly can contain only one Skeleton.");
    std::unordered_set<std::string> cut_ids,dependency_ids;
    for(const auto& cut:source.cuts) {
        const auto& feature=cut.definition;
        const bool extrusion=feature.feature_kind==document::FeatureKind::Extrusion;
        const bool revolution=feature.feature_kind==document::FeatureKind::Revolution;
        const bool shared=feature.feature_kind==document::FeatureKind::Feature;
        const auto& sketch_id=shared?feature.feature.sketch_id:extrusion?
            feature.extrusion.sketch_id:feature.revolution.sketch_id;
        if(feature.id.empty()||!cut_ids.insert(feature.id).second||(!extrusion&&!revolution&&!shared)||
            (!is_reference_curve_feature(feature)&&feature.combine_mode!=document::CombineMode::Subtract)||
            std::ranges::none_of(source.sketches,[&](const auto& sketch){return sketch.id==sketch_id;}))
            throw std::runtime_error("Assembly cut definition is invalid");
        std::unordered_set<std::string> targets;
        for(const auto& id:cut.target_occurrence_ids) {
            const auto* target=source.find_occurrence(id);
            const auto weld=std::ranges::find(source.welds,id,&Weld::id);
            if(!targets.insert(id).second||(target?(target->derived_copy||is_skeleton(*target)):
                (weld==source.welds.end()||weld->definition.is_seam()||weld->interface_only)))
                throw std::runtime_error("Assembly cut target must be a unique immediate component occurrence");
        }
    }
    DependencyGraph graph;
    for(const auto& dependency:source.dependencies) {
        if(dependency.dependency_id.empty()||!dependency_ids.insert(dependency.dependency_id).second||
            !source.find_occurrence(dependency.dependent_occurrence_id)||!source.find_occurrence(dependency.prerequisite_occurrence_id))
            throw std::runtime_error("Assembly component dependency is invalid");
        graph.add_dependency(dependency.dependent_occurrence_id,dependency.prerequisite_occurrence_id);
    }
}

inline void validate_scene_occurrence(const PartOccurrence& component,std::unordered_set<std::string>& ids) {
    if(component.occurrence_id.empty()||!ids.insert(component.occurrence_id).second)
        throw std::runtime_error("Assembly occurrence IDs must be non-empty and unique");
}
inline void validate_scene_triangle_index(std::uint32_t index,std::size_t vertices,bool original) {
    if(index>=vertices)throw std::runtime_error(original?"Component reference triangle index is invalid":
        "Component viewer triangle index is invalid");
}
inline void validate_scene_alignment(std::size_t triangles,std::size_t references,bool original) {
    if(references!=triangles/3)throw std::runtime_error(original?"Assembly reference triangle data are not aligned":
        "Assembly triangle references are not aligned");
}
template<class HasFace> void validate_scene_cut_targets(const AssemblyDocument& source,const HasFace& has_face) {
    for(const auto& cut:source.cuts) {
        const auto& feature=cut.definition;
        if(feature.feature_kind!=document::FeatureKind::Extrusion||
            (feature.extrusion.extent!=document::ExtrusionExtent::UpToPlane&&
             feature.extrusion.extent!=document::ExtrusionExtent::UpToSurface))continue;
        const auto& target=feature.extrusion.target_face;
        const bool datum=target.instance_path.empty()&&std::ranges::any_of(source.constructions,[&](const auto& object){
            return object.id==target.owner_id&&object.kind==document::ConstructionKind::Plane;
        });
        if(!datum&&!has_face(target))throw std::runtime_error("Assembly cut target face reference is missing");
    }
}

// Run the same preflight as build_scene without allocating and transforming the
// component display packet. Geometry remains in its immutable source snapshots.
inline void validate_serialization_scene(const AssemblyDocument& source) {
    validate_scene_definition(source);
    const auto suppressed=source.effectively_suppressed_occurrences();
    std::unordered_set<std::string> ids;
    std::size_t triangles{},references{},original_triangles{},original_references{};
    const auto visible=[&](const auto& component){return component.visible&&!suppressed.contains(component.occurrence_id);};
    for(const auto& component:source.components) {
        validate_scene_occurrence(component,ids);
        if(!visible(component))continue;
        const auto topology=component.calculated_source.scene_topology();
        if(!topology.indices_valid)validate_scene_triangle_index(0,0,false);
        if(!topology.original_indices_valid)validate_scene_triangle_index(0,0,true);
        triangles+=topology.triangles;references+=topology.references;
        original_triangles+=topology.original_triangles;
        original_references+=topology.original_references;
    }
    // Keep authored construction/Sketch validation and frame preparation. Bounds
    // and placement-dimension strokes are display products, not input validation.
    static_cast<void>(source.origin_viewer_mesh());
    static_cast<void>(source.construction_viewer_mesh());
    validate_scene_cut_targets(source,[&](const auto& target) {
        for(const auto& component:source.components)if(visible(component)) {
            kernel::ReferencePathPrefix paths(InstancePath{}.child(component.occurrence_id).encoded());
            const auto contains=[&](const auto& faces) {
                for(auto reference:faces) {
                    reference.instance_path=paths(reference.instance_path);
                    if(reference==target)return true;
                }
                return false;
            };
            if(contains(component.calculated_source->mesh.original_references.triangle_references))return true;
            if(component.source_kind==ComponentSourceKind::Part) {
                document::PartDocument origin;origin.document_id=component.source_document_id;
                if(contains(origin.origin_viewer_mesh().original_references.triangle_references))return true;
            }
        }
        return false;
    });
    // Built-in Part Origins add complete, aligned triangles to both counts;
    // their contribution cancels. Preserve the existing aggregate check.
    validate_scene_alignment(triangles,references,false);
    validate_scene_alignment(original_triangles,original_references,true);
    static_cast<void>(document::part_annotation_frames(source.feature_document()));
}

} // namespace zima::assembly::detail
