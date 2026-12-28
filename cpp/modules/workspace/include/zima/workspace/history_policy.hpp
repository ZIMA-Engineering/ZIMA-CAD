#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/feature_sketches.hpp>
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace zima::workspace {
using HistoryDependencies=std::set<std::pair<std::string,std::string>>; // source, consumer
// Includes the selected object and the transitive persisted dependency closure.
// Suppression follows consumers; restoration follows prerequisite sources.
[[nodiscard]] std::set<std::string> part_history_dependency_closure(
    const document::PartDocument&,const std::string&,bool consumers);
struct HistoryDependencyCollector {
    std::map<std::string,std::string> owners;
    HistoryDependencies edges;
    std::set<std::tuple<std::string,std::string,std::string,std::string>> references;
    void alias(const std::string& id,const std::string& root) {
        if (!id.empty()) owners[id]=root;
    }
    void use(const std::string& consumer,const std::string& owner) {
        const auto source=owners.find(owner);
        if (source!=owners.end() && source->second!=consumer)
            edges.emplace(source->second,consumer);
    }
    template<class Ref> void reference(const std::string& consumer,const Ref& ref) {
        use(consumer,ref.owner_id);
        references.emplace(consumer,ref.instance_path,ref.owner_id,ref.semantic_key);
    }
    void origin(const document::ContainerOrigin& origin,const std::string& root) {
        alias(origin.id,root);
        for (const auto& child : origin.children) alias(child.id,root);
    }
    void register_construction(const document::ConstructionObject& object,const std::string& root) {
        alias(object.id,root);alias(object.entity_id,root);origin(object.container_origin,root);
        for (const auto& point : object.curve_points) register_construction(point,root);
    }
    void construction(const document::ConstructionObject& object,const std::string& root) {
        for (const auto& ref : object.references) reference(root,ref);
        for(std::size_t i=0;i<(object.axis_extent_mode==document::AxisExtentMode::TwoSides?2u:1u);++i)
            if(object.axis_ends[i].up_to)reference(root,object.axis_ends[i].target);
        for (const auto& point : object.curve_points) construction(point,root);
    }
    void sketch(const sketcher::Sketch& sketch,const std::string& root) {
        use(root,sketch.plane_reference_owner_id);
        if (sketch.owner_container_id.empty() && !sketch.plane_reference_owner_id.empty())
            references.emplace(root, "", sketch.plane_reference_owner_id, "sketch-plane");
        for (const auto& ref : sketch.external_references) {
            use(root,ref.source_owner_id);
            references.emplace(root,ref.source_instance_path,ref.source_owner_id,ref.source_semantic_key);
        }
    }
    void feature(const document::HistoryContainer& feature) {
        const auto& root=feature.id;
        if(!feature.mechanics_binding().parent_id.empty())
            use(root,feature.mechanics_binding().parent_id);
        for (const auto& ref : feature.placement.references) reference(root,ref);
        const auto targets=[&](document::EndCondition condition,const auto& values) {
            if (condition==document::EndCondition::UpTo)
                for (const auto& value : values) reference(root,value.reference);
        };
        const auto width_targets=[&](const auto& width) {
            for(std::size_t side=0;side<2;++side) {
                const auto value=width.effective_side(side);
                if(value.operation==document::FeatureSideOperation::Extrusion)
                    targets(value.extrusion_extent,value.targets);
            }
        };
        if(feature.sheet_profile_binding.width)width_targets(*feature.sheet_profile_binding.width);
        using document::FeatureKind;
        switch(feature.feature_kind) {
        case FeatureKind::DerivedCopy:
            for(const auto& source:feature.derived_copy.source_ids)use(root,source);
            reference(root,feature.derived_copy.reference);
            if(feature.derived_copy.pattern&&feature.derived_copy.pattern->path) {
                if(feature.derived_copy.path_plane)reference(root,*feature.derived_copy.path_plane);
                if(!feature.derived_copy.path_sketch.empty()) {
                    auto owned=sketcher::Sketch::from_serialized(feature.derived_copy.path_sketch);
                    owned.plane_reference_owner_id.clear();sketch(owned,root);
                }
            }
            break;
        case FeatureKind::MechSpline:
        case FeatureKind::MechGear:
            for(std::size_t side=0;side<2;++side) {
                const auto value=feature.feature.effective_side(side);
                if(value.operation==document::FeatureSideOperation::Extrusion)
                    targets(value.extrusion_extent,value.targets);
                else if(value.operation==document::FeatureSideOperation::Revolution&&
                        value.rotation_extent==document::FeatureRotationExtent::UpTo)
                    for(const auto& target:value.targets)reference(root,target.reference);
            }
            break;
        case FeatureKind::MechGroove:
            reference(root,feature.mech_groove.support);
            break;
        case FeatureKind::MechKeyway:
            reference(root,feature.mech_keyway.support);
            if(feature.mech_keyway.position==document::KeywayPosition::TwoSided)
                for(const auto& limit:feature.mech_keyway.limits)
                    if(limit.termination==document::KeywayTermination::UpTo)reference(root,limit.reference);
            break;
        case FeatureKind::Feature:
            use(root,feature.feature.sketch_id);
              if(feature.feature.type==document::FeatureType::Wrapping) {
                  if(feature.feature.wrapping.target)reference(root,feature.feature.wrapping.target->reference);
                  for(const auto& target:feature.feature.wrapping.continuations)reference(root,target.reference);
                  break;
              }
            if(feature.feature.type==document::FeatureType::Projection) {
                for(const auto& target:feature.feature.projection.targets)reference(root,target.reference);
                if(feature.feature.projection.direction==document::ProjectionDirection::Reference)
                    reference(root,feature.feature.projection.direction_reference);
                break;
            }
            for(std::size_t side=0;side<2;++side) {
                const auto& value=feature.feature.effective_side(side);
                if(value.operation==document::FeatureSideOperation::Extrusion)
                    targets(value.extrusion_extent,value.targets);
                else if(value.operation==document::FeatureSideOperation::Revolution &&
                        value.rotation_extent==document::FeatureRotationExtent::UpTo)
                    targets(document::EndCondition::UpTo,value.targets);
            }
            break;
        case FeatureKind::Extrusion:
            use(root,feature.extrusion.sketch_id);
            targets(feature.extrusion.end_condition_forward,feature.extrusion.end_targets_forward);
            if (feature.extrusion.extent_mode==document::ProfileExtentMode::TwoSides)
                targets(feature.extrusion.end_condition_reverse,feature.extrusion.end_targets_reverse);
            break;
        case FeatureKind::Revolution: use(root,feature.revolution.sketch_id);break;
        case FeatureKind::ShaftThread:
            reference(root,feature.shaft_thread.cylinder);reference(root,feature.shaft_thread.start);
            if (feature.shaft_thread.chamfer) reference(root,*feature.shaft_thread.chamfer);
            if (feature.shaft_thread.end_condition==document::EndCondition::UpTo && feature.shaft_thread.end)
                reference(root,*feature.shaft_thread.end);
            break;
        case FeatureKind::Thread:
            targets(feature.thread.end_condition_forward,feature.thread.end_targets_forward);
            if (feature.thread.enabled) targets(feature.thread.length_end_condition,feature.thread.length_end_targets);
            break;
        case FeatureKind::Fillet: case FeatureKind::Chamfer:
            for (const auto& ref : feature.edge_treatment.flattened_edges()) reference(root,ref);
            for (const auto& ref : feature.edge_treatment.route_start_vertices) reference(root,ref);
            break;
        case FeatureKind::Shell:
            for (const auto& ref : feature.shell.selected_faces) reference(root,ref);
            break;
        case FeatureKind::DrillPoint:
            for (const auto& ref : feature.drill_point.bottom_faces) reference(root,ref);
            break;
        case FeatureKind::Sweep2D:
            if(feature.sweep2d.path_plane)reference(root,*feature.sweep2d.path_plane);
            for(const auto& data:feature.sweep2d.sketches()){auto owned=sketcher::Sketch::from_serialized(data);owned.plane_reference_owner_id.clear();sketch(owned,root);}
            break;
        case FeatureKind::HelicalSweep:
            for(const auto& data:feature.helical.sketches){auto owned=sketcher::Sketch::from_serialized(data);owned.plane_reference_owner_id.clear();sketch(owned,root);}
            break;
        case FeatureKind::Loft:
            for(const auto& boundary:feature.loft.sketches) {
                for(const auto& ref:boundary.sketch_feature->placement.references)reference(root,ref);
                sketch(sketcher::Sketch::from_serialized(boundary.sketch_serialized),root);
            }
            break;
        case FeatureKind::BoundarySurface:
            for(const auto& boundary:feature.boundary_surface.boundaries) {
                use(root,boundary.owner_id);
                references.emplace(root,"",boundary.owner_id,boundary.curve_id);
                if(boundary.continuity!=kernel::SurfaceContinuity::G0&&boundary.support)reference(root,*boundary.support);
            }
            break;
        case FeatureKind::SurfaceThicken:
            reference(root,feature.surface_thicken.face);
            if(feature.surface_thicken.hem)reference(root,feature.surface_thicken.hem->edge);
            break;
        case FeatureKind::SheetForm:
            reference(root,feature.sheet_form.support);break;
        case FeatureKind::SurfaceSewing:
            for(const auto& face:feature.surface_sewing.faces)reference(root,face);
            break;
        case FeatureKind::SurfaceTrim:
            reference(root,feature.surface_trim.target);
            for(const auto& tool:feature.surface_trim.tools)reference(root,tool.reference);
            break;
        case FeatureKind::SurfaceIntersection:
            for(const auto& face:feature.surface_intersection.faces)reference(root,face);
            break;
        case FeatureKind::GeneralSurface:
            for(const auto& boundary:feature.general_surface.boundaries) {
                if(boundary.curve)construction(*boundary.curve,root);
                else if(!boundary.sketch_serialized.empty()) {
                    for(const auto& ref:boundary.sketch_feature->placement.references)reference(root,ref);
                    sketch(sketcher::Sketch::from_serialized(boundary.sketch_serialized),root);
                }
            }
            break;
        case FeatureKind::Sweep3D:
            construction(feature.sweep3d.path,root);
            for (const auto& profile : feature.sweep3d.profiles) {
                use(root,profile.sketch_id);
                if (!profile.sketch_serialized.empty()) sketch(sketcher::Sketch::from_serialized(profile.sketch_serialized),root);
            }
            break;
        case FeatureKind::SheetProfile:
            use(root,feature.sheet_profile.sketch_id);
            width_targets(feature.sheet_profile.width);
            break;
        default:break;
        }
        // Generated Flats and Bends are ordinary executable history features,
        // but their definition is owned by the preceding Profile container.
        // Keep that parent/child dependency explicit so suppression, history
        // moves and deletion cannot split the atomic Profile group.
        if(!feature.sheet_profile_binding.parent_id.empty())
            use(root,feature.sheet_profile_binding.parent_id);
    }
};
inline HistoryDependencyCollector part_history_dependency_graph(const document::PartDocument& document) {
    HistoryDependencyCollector graph;
    for (const auto& feature : document.history) {
        graph.alias(feature.id,feature.id);graph.alias(feature.feature_id,feature.id);graph.origin(feature.container_origin,feature.id);
        // References to embedded native objects belong to their history feature.
        // Register every alias before collecting references, including consumers
        // which appear earlier in storage than their referenced object.
        if (feature.feature_kind == document::FeatureKind::Sweep3D)
            graph.register_construction(feature.sweep3d.path,feature.id);
        if(feature.feature_kind==document::FeatureKind::GeneralSurface||feature.feature_kind==document::FeatureKind::Loft)
            for(const auto& boundary:feature.feature_kind==document::FeatureKind::Loft?feature.loft.sketches:feature.general_surface.boundaries) {
                if(boundary.curve)graph.register_construction(*boundary.curve,feature.id);
                else {
                    const auto& owned=*boundary.sketch_feature;
                    graph.alias(owned.id,feature.id);graph.alias(owned.feature_id,feature.id);graph.alias(owned.container_origin.id,feature.id);
                    for(const auto& child:owned.container_origin.children)graph.alias(child.id,feature.id);
                }
            }
        document::visit_feature_sketches(feature,[&](const auto& data,std::size_t) {
            graph.alias(sketcher::Sketch::from_serialized(data).id,feature.id);
        });
    }
    for (const auto& object : document.constructions) graph.register_construction(object,object.id);
    for (const auto& sketch : document.sketches)
        graph.alias(sketch.id,sketch.owner_container_id.empty() ? sketch.id : sketch.owner_container_id);
    for (const auto& feature : document.history) graph.feature(feature);
    for(const auto& feature:document.history)
        if(feature.feature_kind==document::FeatureKind::SheetFromBody)
            for(const auto& binding:feature.sheet_from_body.child_bindings)
                if(!binding.detached)graph.use(binding.feature_id,binding.parent_feature_id);
    for (const auto& object : document.constructions) graph.construction(object,object.id);
    for (const auto& sketch : document.sketches)
        graph.sketch(sketch,sketch.owner_container_id.empty() ? sketch.id : sketch.owner_container_id);
    return graph;
}
inline HistoryDependencies part_history_dependencies(const document::PartDocument& document) {
    return part_history_dependency_graph(document).edges;
}

// Returns stable topological waves for a selected subset of history objects.
// Dependency paths through objects outside the subset are still respected.
// This lets calculation planners run independent edge treatments together
// without losing an indirect dependency through an intermediate feature.
inline std::vector<std::vector<std::string>>
selected_history_dependency_layers(const std::vector<std::string>& order,
        const std::set<std::string>& selected,
        const HistoryDependencies& dependencies) {
    std::map<std::string,std::size_t> positions;
    for(std::size_t index=0;index<order.size();++index)
        if(!positions.emplace(order[index],index).second)
            throw std::invalid_argument(
                "History dependency layer order contains duplicate objects");
    for(const auto& id:selected)
        if(!positions.contains(id))
            throw std::invalid_argument(
                "History dependency layer selection is absent from its order");

    std::map<std::string,std::set<std::string>> adjacency;
    for(const auto& [source,consumer]:dependencies)
        adjacency[source].insert(consumer);
    HistoryDependencies selected_dependencies;
    for(const auto& source:selected) {
        std::set<std::string> visited;
        std::vector<std::string> pending;
        if(const auto found=adjacency.find(source);found!=adjacency.end())
            pending.assign(found->second.begin(),found->second.end());
        while(!pending.empty()) {
            auto current=std::move(pending.back());
            pending.pop_back();
            if(current==source)
                throw std::invalid_argument(
                    "History dependency layer selection contains a cycle");
            if(!visited.insert(current).second)continue;
            if(selected.contains(current))
                selected_dependencies.emplace(source,current);
            if(const auto found=adjacency.find(current);
                    found!=adjacency.end())
                pending.insert(pending.end(),found->second.begin(),
                    found->second.end());
        }
    }

    std::map<std::string,std::size_t> prerequisites;
    for(const auto& id:selected)prerequisites.emplace(id,0);
    for(const auto& [source,consumer]:selected_dependencies) {
        static_cast<void>(source);
        ++prerequisites.at(consumer);
    }
    std::set<std::string> scheduled;
    std::vector<std::vector<std::string>> result;
    while(scheduled.size()<selected.size()) {
        std::vector<std::string> layer;
        for(const auto& id:order)
            if(selected.contains(id)&&!scheduled.contains(id)&&
               prerequisites.at(id)==0)
                layer.push_back(id);
        if(layer.empty())
            throw std::invalid_argument(
                "History dependency layer selection contains a cycle");
        for(const auto& source:layer)scheduled.insert(source);
        for(const auto& source:layer)
            for(const auto& [dependency_source,consumer]:
                    selected_dependencies)
                if(dependency_source==source)
                    --prerequisites.at(consumer);
        result.push_back(std::move(layer));
    }
    return result;
}

inline HistoryDependencies part_body_dependencies(const document::PartDocument& document) {
    const auto features = part_history_dependency_graph(document);
    HistoryDependencies result;
    for (const auto& body : document.body_history.bodies()) {
        for (const auto& reference : body.scope.placement.references) {
            if (!reference.instance_path.empty()) continue;
            const auto* source = document.body_owner_for_object(reference.owner_id);
            if (source && source->scope.id != body.scope.id)
                result.emplace(source->scope.id, body.scope.id);
        }
    }
    for (const auto& [consumer,path,owner,key] : features.references) {
        if (!path.empty()) continue;
        const auto* from = document.body_owner_for_object(owner);
        const auto* to = document.body_owner_for_object(consumer);
        if (from && to && from != to) result.emplace(from->scope.id,to->scope.id);
    }
    for (const auto& [source,consumer] : features.edges) {
        const auto* from = document.body_history.owner(source);
        const auto* to = document.body_history.owner(consumer);
        if (from && to && from != to) result.emplace(from->scope.id,to->scope.id);
    }
    return result;
}

inline HistoryDependencies assembly_component_dependencies(const assembly::AssemblyDocument& document) {
    HistoryDependencyCollector graph;
    for (const auto& component : document.components) graph.alias(component.occurrence_id,component.occurrence_id);
    for (const auto& object : document.constructions) graph.register_construction(object,object.id);
    for(const auto& value:document.sketch_containers) {
        graph.alias(value.id,value.id);graph.alias(value.feature_id,value.id);graph.origin(value.container_origin,value.id);
    }
    for(const auto& sketch:document.sketches)
        if(document.find_sketch_container(sketch.owner_container_id))graph.alias(sketch.id,sketch.owner_container_id);
    const auto reference=[&](const std::string& consumer,const std::string& owner,const assembly::InstancePath& path) {
        graph.use(consumer,path.occurrence_ids.empty() ? owner : path.occurrence_ids.front());
    };
    const auto construction=[&](auto&& self,const document::ConstructionObject& object,const std::string& root) -> void {
        for (const auto& ref : object.references) reference(root,ref.owner_id,assembly::InstancePath::decode(ref.instance_path));
        for (const auto& point : object.curve_points) self(self,point,root);
    };
    for (const auto& object : document.constructions) construction(construction,object,object.id);
    for(const auto& value:document.sketch_containers)
        for(const auto& ref:value.placement.references)reference(value.id,ref.owner_id,assembly::InstancePath::decode(ref.instance_path));
    for (const auto& dependency : document.dependencies)
        graph.edges.emplace(dependency.prerequisite_occurrence_id,dependency.dependent_occurrence_id);
    for (const auto& component : document.components)
        for (const auto& row : component.placement_references)
            reference(component.occurrence_id,row.target_reference.owner_id,row.target_reference.instance_path);
    for(const auto& component:document.components)if(component.derived_copy) {
        const auto& copy=*component.derived_copy;
        for(const auto& source:copy.source_ids)graph.use(component.occurrence_id,source);
        const auto collect=[&](const auto& ref){reference(component.occurrence_id,ref.owner_id,assembly::InstancePath::decode(ref.instance_path));};
        collect(copy.reference);
        if(copy.pattern&&copy.pattern->path) {
            if(copy.path_plane)collect(*copy.path_plane);
            if(!copy.path_sketch.empty())for(const auto& ref:sketcher::Sketch::from_serialized(copy.path_sketch).external_references)
                reference(component.occurrence_id,ref.source_owner_id,assembly::InstancePath::decode(ref.source_instance_path));
        }
    }
    // Include chains through Assembly datum containers, not just direct mates.
    auto edges=graph.edges;
    for (;;) {
        auto expanded=edges;
        for (const auto& [source,middle] : edges)
            for (const auto& [other,consumer] : edges)
                if (middle==other && source!=consumer) expanded.emplace(source,consumer);
        if (expanded==edges) return edges;
        edges=std::move(expanded);
    }
}

inline std::vector<std::string> reordered_history(std::vector<std::string> order,
        const std::string& moved,const std::string& before) {
    const auto source=std::ranges::find(order,moved);
    if (source==order.end() || moved==before) return order;
    if (!before.empty() && std::ranges::find(order,before)==order.end()) return order;
    order.erase(source);
    order.insert(before.empty() ? order.end() : std::ranges::find(order,before),moved);
    return order;
}
inline bool history_order_preserves_dependencies(const std::vector<std::string>& before,
        const std::vector<std::string>& after,const HistoryDependencies& edges) {
    std::map<std::string,std::size_t> old_positions,new_positions;
    for (std::size_t i=0;i<before.size();++i) old_positions[before[i]]=i;
    for (std::size_t i=0;i<after.size();++i) new_positions[after[i]]=i;
    if (old_positions.size()!=before.size() || new_positions.size()!=after.size() || before.size()!=after.size()) return false;
    for (const auto& [id,position] : old_positions) if (!new_positions.contains(id)) return false;
    for (const auto& [source,consumer] : edges) {
        if (!old_positions.contains(source) || !old_positions.contains(consumer)) continue;
        // Existing broken relationships do not prevent unrelated repairs.
        if (old_positions.at(source)<old_positions.at(consumer) &&
            new_positions.at(source)>=new_positions.at(consumer)) return false;
    }
    return true;
}
template<class T,class Id> void sort_history_records(std::vector<T>& values,
        const std::vector<std::string>& order,Id id) {
    std::map<std::string,std::size_t> positions;
    for (std::size_t i=0;i<order.size();++i) positions[order[i]]=i;
    std::stable_sort(values.begin(),values.end(),[&](const auto& a,const auto& b) {
        const auto left=positions.find(id(a)),right=positions.find(id(b));
        return (left==positions.end() ? order.size() : left->second)<
               (right==positions.end() ? order.size() : right->second);
    });
}
}
