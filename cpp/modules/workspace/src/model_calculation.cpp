#include "component_regeneration.hpp"
#include "projected_cuts.hpp"
#include <zima/workspace/stock_measurements.hpp>
#include <zima/workspace/frame_regeneration.hpp>
#include <zima/workspace/component_set_edit.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/sheet_state_operations.hpp>
#include <zima/workspace/sheet_form_operations.hpp>
#include <zima/document/sheet_tab.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/workspace/flexibility_operations.hpp>
#include <zima/document/linked_sketch_visit.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/workspace/external_placement_references.hpp>
#include <zima/workspace/linked_sketch_profiles.hpp>
#include <zima/document/placement_reference_visit.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/edge_treatment_operations.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <zima/kernel/sheet_reference_aliases.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/assembly/scene_reference_geometry.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/opening_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/body_link_operations.hpp>
#include <zima/workspace/inserted_stock.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/workspace/part_block.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/sketch_reference_operations.hpp>
#include <zima/workspace/sheet_exchange_operations.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/workspace/mech_keyway_operations.hpp>
#include <zima/workspace/mech_groove_operations.hpp>
#include <zima/workspace/mech_v_pulley_operations.hpp>
#include <zima/workspace/mech_spline_operations.hpp>
#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/feature_material_wire.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/solid_state_reference_views.hpp>
#include <zima/document/solid_state_calculation.hpp>
#include <zima/document/profile_targets.hpp>
#include "group_solid_state_calculation.hpp"
#include "history_cursor_calculation.hpp"
#include "ordered_up_to_assembly_sources.hpp"
#include "sketch_reference_refresh.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <future>
#include <limits>
#include <stdexcept>

namespace zima::workspace {

namespace { thread_local CalculationExecutionScope::Runner calculation_runner; }
CalculationExecutionScope::CalculationExecutionScope(Runner runner)
    : previous_(std::move(calculation_runner)) { calculation_runner = std::move(runner); }
CalculationExecutionScope::~CalculationExecutionScope() { calculation_runner = std::move(previous_); }

PartCalculationPolicy feature_definition_calculation_policy(
    const document::PartDocument& before, const std::vector<kernel::BodyResult>& previous,
    const std::string& container_id) {
    PartCalculationPolicy policy;
    if (const auto* existing = before.find_container(container_id)) {
        policy.edited_document_id = before.document_id;
        policy.edited_history_limit = before.history_index(container_id);
        policy.reject_errors = existing->feature_kind != document::FeatureKind::Sketch &&
            (previous.empty() || !previous.back().calculation_errors.contains(container_id));
    }
    return policy;
}

static void validate_part_calculation(const document::PartDocument& document,
    const std::vector<kernel::BodyResult>& calculated,const PartCalculationPolicy& policy) {
    if(policy.reject_errors&&policy.edited_history_limit&&
            policy.edited_document_id==document.document_id&&
            *policy.edited_history_limit<document.history.size()) {
        const auto& edited=document.history[*policy.edited_history_limit];
        if(!edited.placement.references.empty()&&
                !edited.placement.reference_valid&&
                !document.removed_reference_states.contains(edited.id))
            throw std::runtime_error(
                "Navržené reference umístění prvku nelze vyřešit.");
    }
    if (policy.reject_errors && !calculated.empty()) {
        const auto& errors = calculated.back().calculation_errors;
        if (policy.edited_history_limit && policy.edited_document_id == document.document_id &&
            *policy.edited_history_limit < document.history.size()) {
            // Editing validates this operation and its real input. Later errors
            // remain attached to later containers, outside this transaction.
            const auto& owner = document.history[*policy.edited_history_limit].id;
            if (const auto issue = errors.find(owner); issue != errors.end()) {
                if(const auto ordered=calculated.back().ordered_up_to_failures.find(owner);
                        ordered!=calculated.back().ordered_up_to_failures.end()) {
                    const auto& d=ordered->second;throw kernel::OrderedUpToError(d.failure,d.row,d.other_row);
                }
                throw std::runtime_error(issue->second);
            }
        } else if (!errors.empty()) {
            throw std::runtime_error(errors.begin()->second);
        }
    }
}

struct HistoryBoundaryReferenceDemand {
    std::string output_owner;
    std::vector<document::ConstructionReference> references;
};

static std::map<std::string,HistoryBoundaryReferenceDemand>
history_boundary_reference_demands(
        const document::PartDocument& document,
        const std::vector<kernel::HistoryOperation>& operations) {
    const auto graph=part_history_dependency_graph(document);
    std::map<std::string,const kernel::HistoryOperation*> operation_by_owner;
    for(const auto& operation:operations)
        operation_by_owner.emplace(operation.owner_id,&operation);
    std::map<std::string,std::vector<document::ConstructionReference>>
        references_by_consumer;
    std::set<std::string> sketch_owners;
    for (const auto& sketch : document.sketches) sketch_owners.insert(sketch.id);
    for(const auto& feature:document.history)if(feature.feature_kind==document::FeatureKind::Loft)
        for(const auto& owned:feature.loft.sketches)
            sketch_owners.insert(sketcher::Sketch::from_serialized(owned.sketch_serialized).id);
    std::set<std::string> planar_path_owners;
    for(const auto& feature:document.history)if(feature.feature_kind==document::FeatureKind::Sweep2D&&!feature.sweep2d.path_sketch.empty())
        planar_path_owners.insert(sketcher::Sketch::from_serialized(feature.sweep2d.path_sketch).id);
    HistoryDependencyCollector sweep_trajectories;
    for (const auto& feature : document.history)
        if (feature.feature_kind == document::FeatureKind::Sweep3D)
            sweep_trajectories.register_construction(feature.sweep3d.path, feature.id);
    for(const auto& [consumer,path,owner,key]:graph.references) {
        if(path.empty()&&sketch_owners.contains(owner))
            if(const auto edge=kernel::edge_midpoint_source(kernel::VertexReference{owner,key,path});
                    edge&&edge->semantic_key.starts_with("segment:"))continue;
        if(path.empty()&&key.starts_with("generated:sheet-boundary:"))continue;
        // A Block marker has no material boundary. Its Origin is already
        // published by ordered authored reference resolution. Requesting the
        // preceding solid's packet here masks that frame with an empty result.
        if(path.empty()&&owner.ends_with(":origin"))
            if(const auto* marker=document.find_container(owner.substr(0,owner.size()-7));
               marker&&marker->feature_kind==document::FeatureKind::Block&&marker->container_origin.id==owner)continue;
        // A 2D Sweep owns an ordinary native path Sketch. Ordered resolution
        // publishes it before the Point; calculated material is not its source.
        if(path.empty()&&planar_path_owners.contains(owner)&&
            (key.starts_with("placement-route:")||key.starts_with("point:")||kernel::is_placement_route_member(key)))continue;
        // Owned Sketch geometry is published by ordered document resolution
        // after its frame is resolved. Treating these identities as calculated
        // Body topology masks the live Sketch with an empty history packet.
        if (path.empty() && sketch_owners.contains(owner) &&
            (key.starts_with("point:") || key.starts_with("segment:") ||
             key.starts_with("circle:") || key.starts_with("arc:") ||
             key.starts_with("ellipse:") || key.starts_with("elliptical_arc:") ||
             key.starts_with("bspline:"))) continue;
        // Ordered document resolution publishes trajectory points and curves
        // independently of the Sweep's calculated result.
        if (path.empty() && sweep_trajectories.owners.contains(owner)) continue;
        // Helical paths are likewise authored reference geometry, including
        // curve-only mode. A material boundary must not mask them with its
        // empty/non-trajectory packet when resolving a downstream Point.
        if(path.empty())if(const auto* feature=document.find_container(owner);
                feature&&feature->feature_kind==document::FeatureKind::HelicalSweep&&
                (key=="placement-route:3d"||key.starts_with("curve:segment:helical:")||
                 key.starts_with("sweep:path-point:")||key.starts_with("helical:axis-point:")||
                 key.starts_with("helical:rotation-axis:")))continue;
        const auto alias=graph.owners.find(owner);
        if(alias==graph.owners.end()||
           !operation_by_owner.contains(alias->second))continue;
        // A feature's own Origin plane is resolved before its material
        // operation. It cannot come from the preceding Body
        // boundary. Keep other features' origins and all material references on
        // the existing demand path; only omit this local self-reference packet.
        if(path.empty()&&alias->second==consumer)
            if(const auto* feature=document.find_container(consumer);
                    feature&&owner==feature->container_origin.id&&
                    (key=="origin:plane:xy"||key=="origin:plane:xz"||
                     key=="origin:plane:yz"))continue;
        references_by_consumer[consumer].push_back(
            {path,owner,key});
    }
    std::map<std::string,HistoryBoundaryReferenceDemand> result;
    const auto visit=[&](const std::vector<document::PartHistoryEntry>& entries,
            const std::string& body_id) {
        std::string previous_output;
        for(const auto& entry:entries) {
            if(!previous_output.empty())
                if(const auto requested=references_by_consumer.find(entry.id);
                        requested!=references_by_consumer.end()) {
                    const auto& boundary=*operation_by_owner.at(
                        previous_output);
                    auto& demand=result[entry.id];
                    for(const auto& reference:requested->second) {
                        const auto source=graph.owners.find(
                            reference.owner_id);
                        if(source==graph.owners.end())continue;
                        const auto source_operation=operation_by_owner.find(
                            source->second);
                        if(source_operation==operation_by_owner.end()||
                           source_operation->second->body.id!=boundary.body.id)
                            continue;
                        demand.output_owner=previous_output;
                        demand.references.push_back(reference);
                    }
                    if(demand.references.empty())result.erase(entry.id);
                }
            if(const auto operation=operation_by_owner.find(entry.id);
                    operation!=operation_by_owner.end()&&
                    operation->second->body.id==body_id)
                previous_output=entry.id;
        }
    };
    if(document.body_history.bodies().empty())
        visit(document.history_order,{});
    else for(const auto& body_id:document.body_history.order())
        if(const auto* body=document.body_history.find(body_id);
                body&&!body->suppressed)
            visit(body->entries,body_id);
    return result;
}

static kernel::HistoryOutputPolicy history_output_policy(
    const document::PartDocument& document,const bool final_boundary_first,
    const std::vector<kernel::HistoryOperation>& operations) {
    kernel::HistoryOutputPolicy result;
    result.final_boundary_first=final_boundary_first;
    for(const auto& [consumer,demand]:
            history_boundary_reference_demands(document,operations)) {
        static_cast<void>(consumer);
        auto& requested=result.reference_output_owners[
            demand.output_owner];
        for(const auto& reference:demand.references)
            requested.emplace(reference.owner_id,
                reference.semantic_key,reference.instance_path);
    }
    // Complete display packets still require the exact authored identities
    // requested at their history boundaries. Publication size does not replace
    // reference demand, including when reusing a compact source-body cache.
    if(!result.final_boundary_first)return result;
    const auto graph=part_history_dependency_graph(document);
    visit_document_sketches(document,[&](const auto& sketch) {
        const bool needs_input=std::ranges::any_of(
            sketch.external_references,[&](const auto& reference) {
                if(reference.body_edge)return true;
                return reference.intersection&&
                    reference.source_document_id==document.document_id&&
                    reference.source_instance_path.empty()&&
                    reference.context_assembly_document_id.empty();
            });
        if(!needs_input)return true;
        const auto owner=graph.owners.find(sketch.owner_container_id);
        const auto& consumer=owner==graph.owners.end()
            ?sketch.owner_container_id:owner->second;
        if(document.find_container(consumer))
            result.input_boundary_consumers.insert(consumer);
        return true;
    });
    // Edge-treatment Properties displays and picks the complete input Body,
    // not only the route edges. A narrow dependency packet can contain some
    // requested faces (for example Hole walls) and still omit the rest of the
    // shaded solid. Publish its exact input during explicit calculation so
    // opening Properties does not mistake that partial packet for a full one.
    // H commands likewise need their complete rollback input while editing
    // the owned base/guide/section sketches; retain it at explicit calculation.
    for(const auto& feature:document.history)
        if(feature.feature_kind==document::FeatureKind::Fillet||
                feature.feature_kind==document::FeatureKind::Chamfer||
                feature.feature_kind==document::FeatureKind::DrillPoint||
                feature.feature_kind==document::FeatureKind::HelicalSweep)
            result.input_boundary_consumers.insert(feature.id);
    // Native point limits need the same real rollback input for replacement
    // and inspection. Retain it during the explicit calculation; opening the
    // unchanged editor must not reconstruct a compact dependency-only row.
    const auto native_point_limit=[](const auto& self,const auto& value)->bool {
        if constexpr(requires {value.target_is_point;}) {
            if((value.extent==kernel::ExtrusionRequest::Extent::UpToPlane||
                    value.extent==kernel::ExtrusionRequest::Extent::UpToSurface)&&value.target_is_point)return true;
            if(value.reverse_limit&&value.reverse_limit->native_point)return true;
        }
        if constexpr(requires {value.ordered_end_limit;})
            if(value.ordered_end_limit&&std::ranges::any_of(value.ordered_end_limit->patches,
                    [](const auto& patch){return patch.target.native_point;}))return true;
        using Request=std::decay_t<decltype(value)>;
        if constexpr(std::is_same_v<Request,kernel::FeatureGroupRequest>)
            for(const auto& child:value.children)if(std::visit([&](const auto& request){return self(self,request);},child))return true;
        if constexpr(std::is_same_v<Request,kernel::ThreadSurfaceRequest>)
            for(const auto& group:{value.cuts_before,value.cuts_after})if(group&&self(self,*group))return true;
        return false;
    };
    for(std::size_t index=1;index<operations.size();++index) {
        const auto* feature=document.find_container(operations[index].owner_id);
        if(!feature||feature->suppressed||
                (feature->feature_kind!=document::FeatureKind::Fillet&&
                 feature->feature_kind!=document::FeatureKind::Chamfer&&
                 feature->feature_kind!=document::FeatureKind::HelicalSweep&&
                 !std::visit([&](const auto& request){return native_point_limit(native_point_limit,request);},operations[index].primitive)))continue;
        for(std::size_t previous=index;previous>0;--previous)
            if(operations[previous-1].body.id==operations[index].body.id) {
                result.retained_output_owners.insert(operations[previous-1].owner_id);
                break;
            }
    }
    // Tabs need their current trimmed rim, before their own Boolean.
    // Bound Profile children now expose their own extent editor. Retain the
    // exact input during calculation, just as for other input-body consumers;
    // entering an unchanged child editor must not replay compact history.
    for(std::size_t index=0;index<operations.size();++index) {
        const auto* feature=document.find_container(operations[index].owner_id);
        if(!feature||feature->suppressed||
                (feature->sheet_profile_binding.parent_id.empty()&&
                 !(feature->feature_kind==document::FeatureKind::SheetTab&&feature->sheet_tab.rim)))continue;
        result.input_boundary_consumers.insert(feature->id);
        for(std::size_t previous=index;previous>0;--previous)
            if(operations[previous-1].body.id==operations[index].body.id) {
                result.retained_output_owners.insert(operations[previous-1].owner_id);
                break;
            }
    }
    // A subtraction consumes the complete Body immediately before its tool.
    // Keep that exact input as a native continuation checkpoint. Without it,
    // reopening a Part whose sheet was assembled by a direct additive block
    // must rebuild every preceding Flat and Bend before an ordinary Feature
    // cut can be edited. The checkpoint is also the actual rollback scene, so
    // it preserves geometry and reference identity rather than caching a
    // separately approximated operand.
    for(std::size_t index=1;index<operations.size();++index)
        if(!operations[index].suppressed&&
                operations[index].operation==
                    kernel::BooleanOperation::Subtract)
            result.retained_output_owners.insert(
                operations[index-1].owner_id);
    // Projection and Wrap previews and target replacement consume the bounded input
    // faces. Retain that already calculated Body checkpoint so reopening its
    // Properties never has to regenerate a compact dependency-only packet.
    for(std::size_t index=1;index<operations.size();++index) {
        const auto* feature=document.find_container(operations[index].owner_id);
        if(!feature||feature->suppressed||
                feature->feature_kind!=document::FeatureKind::Feature||
                (feature->feature.type!=document::FeatureType::Projection&&
                 feature->feature.type!=document::FeatureType::Wrapping))continue;
        for(std::size_t previous=index;previous>0;--previous)
            if(operations[previous-1].body.id==operations[index].body.id) {
                result.retained_output_owners.insert(operations[previous-1].owner_id);
                break;
            }
    }
    // A Solid State boundary owns the transformed reference view consumed by
    // later placement and by a subsequent Restore.  The forward OCCT shape is
    // enough to continue geometry calculation, but the compact dependency
    // packet cannot publish that semantic face/edge/point correspondence.
    // State commands are uncommon, so retain precisely their output packets.
    for(const auto& feature:document.history)
        if(!feature.suppressed&&document::is_solid_state(feature.feature_kind))
            result.retained_output_owners.insert(feature.id);

    // Associative conversion consumes the current source Body, including cuts
    // inserted before the conversion. Authored historical supports do not
    // represent that boundary: their edges can still extend through removed
    // material. Retain only the exact source output needed by each live link.
    for(const auto& feature:document.history) {
        if(feature.suppressed||
                feature.feature_kind!=document::FeatureKind::SheetFromBody||
                std::ranges::none_of(feature.sheet_from_body.child_bindings,
                    [](const auto& binding) {return !binding.detached;}))
            continue;
        std::string source_output;
        for(const auto& operation:operations) {
            if(operation.owner_id==feature.id)break;
            if(operation.body.id==feature.sheet_from_body.source_body_id)
                source_output=operation.owner_id;
        }
        if(!source_output.empty())
            result.retained_output_owners.insert(source_output);
    }

    // Saved Body Properties remain analysis-only unless their Origin is used
    // as a real placement/construction input.  In that case AggregateProperty
    // demand is already exact; retain the measured history boundary as well so
    // the refreshed centroid is available before the downstream placement is
    // settled.  Unreferenced records continue to be completed in background.
    if(!document.body_properties.empty()) {
        std::set<std::string> referenced_origins;
        const auto collect=[&](const document::ConstructionReference& reference) {
            if(reference.instance_path.empty()&&reference.owner_id.ends_with(":origin"))
                referenced_origins.insert(reference.owner_id);
        };
        for(const auto& body:document.body_history.bodies()) {
            for(const auto& reference:body.scope.placement.references)collect(reference);
            if(body.derived_copy)collect(body.derived_copy->reference);
        }
        for(const auto& reference:graph.references)
            if(std::get<1>(reference).empty()&&std::get<2>(reference).ends_with(":origin"))
                referenced_origins.insert(std::get<2>(reference));
        const auto retain_last_feature=[&](const document::BodyHistory& body,
                const std::string& through) {
            std::size_t limit=body.entries.size();
            if(!through.empty()) {
                const auto found=std::ranges::find(body.entries,through,
                    &document::PartHistoryEntry::id);
                if(found!=body.entries.end())limit=static_cast<std::size_t>(
                    found-body.entries.begin())+1;
            }
            while(limit) {
                const auto& entry=body.entries[--limit];
                if(entry.kind!=document::PartHistoryKind::Feature)continue;
                const auto* feature=document.find_container(entry.id);
                if(feature&&feature->feature_kind!=document::FeatureKind::Sketch) {
                    result.retained_output_owners.insert(feature->id);
                    break;
                }
            }
        };
        for(const auto& row:document.body_properties) {
            if(!referenced_origins.contains(row.id+":origin"))continue;
            if(const auto* body=document.body_history.find(row.body_id)) {
                retain_last_feature(*body,row.after_object_id);
            } else if(const auto* owner=document.body_history.owner(
                    row.after_object_id)) {
                retain_last_feature(*owner,row.after_object_id);
            } else if(const auto* feature=document.find_container(
                    row.after_object_id);
                    feature&&feature->feature_kind!=document::FeatureKind::Sketch) {
                result.retained_output_owners.insert(feature->id);
            }
        }
    }
    // A cursor inside history is an explicit output consumer.  Publish that
    // exact Body boundary as part of the requested calculation; otherwise the
    // final-first packet contains only dependency edges there and the View is
    // blank immediately after inserting or editing a feature at the cursor.
    if(const auto* body=document.body_history.find(
            document.body_history.active_body_id());
            body&&body->cursor<body->entries.size()) {
        for(std::size_t index=body->cursor;index>0;--index) {
            const auto& entry=body->entries[index-1];
            if(entry.kind!=document::PartHistoryKind::Feature)continue;
            const auto* feature=document.find_container(entry.id);
            if(feature&&feature->feature_kind!=document::FeatureKind::Sketch) {
                result.retained_output_owners.insert(feature->id);
                break;
            }
        }
    } else if(document.body_history.bodies().empty()&&
            document.effective_history_cursor()<document.history_order.size()) {
        const auto cursor=document.effective_history_cursor();
        for(std::size_t index=cursor;index>0;--index) {
            const auto& entry=document.history_order[index-1];
            if(entry.kind!=document::PartHistoryKind::Feature)continue;
            const auto* feature=document.find_container(entry.id);
            if(feature&&feature->feature_kind!=document::FeatureKind::Sketch) {
                result.retained_output_owners.insert(feature->id);
                break;
            }
        }
    }
    return result;
}

std::vector<zima::kernel::BodyResult> calculate_part(
    const zima::kernel::OcctKernel& kernel,
    const zima::document::PartDocument& document,
    const std::vector<zima::kernel::BodyResult>* previous,
    const PartCalculationPolicy& policy) {
    if(auto* attempt=ModelingConfirmationAttempt::current();attempt&&attempt->applies(document)) {
        auto candidate=document;
        auto result=attempt->calculate(candidate,policy,[&](auto& input,const auto& effective) {
            return calculate_part(kernel,input,previous,effective);
        });
        if(!attempt->accepted())validate_part_calculation(candidate,result,policy);
        return result;
    }
    if (calculation_runner) {
        std::vector<kernel::BodyResult> result;
        const auto runner = calculation_runner;
        runner([&] {
            CalculationExecutionScope synchronous({});
            result = calculate_part(kernel,document,previous,policy);
        });
        return result;
    }
    if(!document.removed_reference_states.empty()) {
        auto repaired=document;
        if(refresh_removed_reference_states(repaired))return calculate_part(kernel,repaired,previous,policy);
    }
    if(!policy.calculation_operation_limit&&!policy.publish_complete_history)
        if(const auto prefix=history_cursor_calculation_document(document))
            return calculate_part(kernel,*prefix,previous,policy);
    auto operations = group_solid_state_operations(kernel,document,previous);
    auto output_policy=history_output_policy(document,!policy.publish_complete_history,operations);
    // Material provenance needs the actual preceding solid and any later
    // machining boundaries, including cuts later filled by a local addition.
    if(document::has_inserted_stock(document)) {
        std::set<std::string> active;
        std::map<std::string,std::string> preceding;
        for(const auto& op:operations)if(!op.suppressed) {
            const auto* feature=document.find_container(op.owner_id);
            if(feature&&feature->imported_step.weldment&&feature->combine_mode==document::CombineMode::Add) {
                if(preceding.contains(op.body.id))output_policy.retained_output_owners.insert(preceding.at(op.body.id));
                active.insert(op.body.id);
            }
            if(active.contains(op.body.id))output_policy.retained_output_owners.insert(op.owner_id);
            preceding[op.body.id]=op.owner_id;
        }
    }
    if(policy.calculation_operation_limit&&
            *policy.calculation_operation_limit<operations.size()) {
        const auto limit=*policy.calculation_operation_limit;
        output_policy.terminal_references_only=!policy.require_complete_terminal&&limit>0&&
            !output_policy.input_boundary_consumers.contains(operations[limit].owner_id)&&
            !output_policy.retained_output_owners.contains(operations[limit-1].owner_id)&&
            // Technological thread surfaces are appended outside the native
            // solid packet. Keep their established complete publication path.
            std::none_of(operations.begin(),operations.begin()+
                static_cast<std::ptrdiff_t>(limit),[](const auto& operation) {
                    return std::holds_alternative<kernel::ThreadSurfaceRequest>(
                        operation.primitive);
                });
        // The calculation stops before a dependent input is refreshed, but
        // its eventual consumers are already known. Preserve their exact
        // boundary demands and standalone copy operands during this pass.
        for(const auto& operation:operations)if(operation.feature_copy) {
            const auto& copy=*operation.feature_copy;
            if(copy.copy_sources.empty()) {
                if(!copy.source_feature_id.empty())output_policy.retained_operand_owners.insert(copy.source_feature_id);
            } else for(const auto& source:copy.copy_sources)
                if(!source.feature_id.empty())output_policy.retained_operand_owners.insert(source.feature_id);
        }
        operations.resize(*policy.calculation_operation_limit);
        std::set<std::string> available;
        for(const auto& operation:operations)available.insert(operation.owner_id);
        std::erase_if(output_policy.reference_output_owners,[&](const auto& demand){return !available.contains(demand.first);});
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND")) {
            std::fprintf(stderr,"Part prepared output plan: operations=%zu operands=%zu\n",
                operations.size(),output_policy.retained_operand_owners.size());
            for(const auto& owner:output_policy.retained_operand_owners)
                std::fprintf(stderr,"Part prepared operand: %s\n",owner.c_str());
        }
    }
    // Explicit calculation must rebuild combined solid states from their real
    // source geometry, rather than accept a persisted final-state snapshot.
    // Retain the valid source prefix; opening and unchanged OK never get here.
    std::vector<kernel::BodyResult> source_prefix;
    auto calculation_input=previous;
    if(previous&&std::ranges::any_of(operations,[](const auto& op) {
        return std::holds_alternative<kernel::FeatureGroupRequest>(op.primitive)&&kernel::solid_state_candidate(op);
    })) {
        const auto state=std::ranges::find_if(operations,[](const auto& op){return std::holds_alternative<kernel::SolidStateRequest>(op.primitive);});
        if(state!=operations.end()) {
            const auto count=std::min(previous->size(),static_cast<std::size_t>(state-operations.begin()));
            source_prefix.assign(previous->begin(),previous->begin()+count);calculation_input=&source_prefix;
        }
    }
    const std::vector<kernel::BodyResult> empty_previous;
    // Saved analysis frames are real placement inputs and must be refreshed
    // before reference settling. Otherwise aggregate analysis is demand driven.
    const bool eager_analysis=std::getenv("ZIMA_CPP_EAGER_ANALYSIS")!=nullptr;
    kernel::FaceMeasurementScope face_measurements(std::getenv("ZIMA_CPP_EAGER_FACE_MEASUREMENTS")!=nullptr);
    const auto analysis_is_geometry_input=[&] {
        if(document.body_properties.empty())return false;
        std::set<std::string> origins;
        for(const auto& row:document.body_properties)origins.insert(row.id+":origin");
        const auto referenced=[&](const document::ConstructionReference& reference) {
            return reference.instance_path.empty()&&origins.contains(reference.owner_id);
        };
        for(const auto& body:document.body_history.bodies()) {
            if(std::ranges::any_of(body.scope.placement.references,referenced))return true;
            if(body.derived_copy&&referenced(body.derived_copy->reference))return true;
        }
        const auto graph=part_history_dependency_graph(document);
        return std::ranges::any_of(graph.references,[&](const auto& reference) {
            return std::get<1>(reference).empty()&&origins.contains(std::get<2>(reference));
        });
    };
    const auto demand=eager_analysis||analysis_is_geometry_input()
        ?kernel::AggregatePropertyDemand::All
        :policy.refresh_physical_properties
            ?kernel::AggregatePropertyDemand::Final
            :document.body_properties.empty()
                ?kernel::AggregatePropertyDemand::Deferred
                :kernel::AggregatePropertyDemand::DeferredAdaptive;
    kernel::AggregatePropertyScope properties(demand);
    auto calculated = kernel.evaluate_history_recovering(operations,
        calculation_input == nullptr ? empty_previous : *calculation_input,
        // Ordinary regeneration needs the current final Body immediately too.
        // Dependency analysis retains the exact earlier inputs that are
        // actually consumed; all other history rows stay as lightweight live
        // native boundaries instead of publishing a full mesh/B-Rep packet.
        output_policy);
    validate_part_calculation(document,calculated,policy);
    return calculated;
}

static kernel::ViewerReferenceGeometry construction_resolution_geometry(
    const document::PartDocument& document,const std::vector<kernel::BodyResult>& calculated) {
    // Ordinary solid profiles, treatments and non-path copies resolve only
    // their authored placement references (including the owned Loft frames).
    // Keep every matching native support, but avoid carrying unrelated Body
    // faces through every history boundary and owned-Sketch frame solve.
    // Commands with additional implicit geometry consumers retain the full
    // preparation path. This selects input; it does not change the solver.
    const bool explicit_inputs=document.constructions.empty()&&
        document.sections.empty()&&document.body_properties.empty()&&
        document.body_history.booleans().empty()&&
        std::ranges::all_of(document.body_history.bodies(),[](const auto& body) {
            return !body.derived_copy&&!body.scale&&!body.link&&
                !body.fem&&!body.render&&!body.cam;
        })&&std::ranges::all_of(document.history,[](const auto& feature) {
            using Kind=document::FeatureKind;
            if(!feature.sheet_profile_binding.parent_id.empty())return false;
            switch(feature.feature_kind) {
            case Kind::Sketch:case Kind::Extrusion:case Kind::Fillet:
            case Kind::Chamfer:case Kind::Shell:return true;
            case Kind::Revolution:return !feature.revolution.sheet_metal;
            case Kind::DerivedCopy:return !feature.derived_copy.pattern||
                !feature.derived_copy.pattern->path;
            case Kind::Feature:return feature.feature.type==document::FeatureType::Sketch||
                feature.feature.type==document::FeatureType::Modeling;
            case Kind::Loft:return std::ranges::all_of(feature.loft.sketches,[](const auto& boundary) {
                return !boundary.curve&&boundary.sketch_feature&&
                    boundary.sketch_feature->feature_kind==Kind::Feature&&
                    boundary.sketch_feature->feature.type==document::FeatureType::Sketch;
            });
            default:return false;
            }
        });
    if(explicit_inputs&&!std::getenv("ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT")) {
        std::vector<document::ConstructionReference> references;
        document::visit_part_placement_references(document,[&](const auto& reference) {
            references.push_back(reference);
        });
        for(const auto& feature:document.history)
            if(feature.feature_kind==document::FeatureKind::DerivedCopy)
                references.push_back(feature.derived_copy.reference);
        const auto source=construction_reference_source_geometry(calculated);
        return document::PlacementReferenceGeometryIndex(source,references).select(references);
    }
    // Independent imports consume only numeric local placement. Body placement
    // still needs every referenced face/edge/point/axis, selected from the exact
    // current source by the same approved lookup used in the dialog. All other
    // histories retain the complete established reference preparation path.
    const bool independent_imports=!document.body_history.bodies().empty()&&
        document.body_history.booleans().empty()&&document.constructions.empty()&&
        document.sketches.empty()&&document.sections.empty()&&!document.history.empty()&&
        std::ranges::all_of(document.history,[](const auto& feature) {
            return feature.feature_kind==document::FeatureKind::ImportedStep&&feature.placement.references.empty();
        })&&std::ranges::all_of(document.body_history.bodies(),[](const auto& body) {
            return !body.derived_copy&&!body.scale&&!body.link;
        })&&!calculated.empty()&&calculated.back().solid_state_reference_views.empty();
    if(!independent_imports)return construction_reference_source_geometry(calculated);
    std::vector<document::ConstructionReference> references;
    for(const auto& body:document.body_history.bodies())
        references.insert(references.end(),body.scope.placement.references.begin(),body.scope.placement.references.end());
    return document::PlacementReferenceGeometryIndex(calculated.back().mesh.original_references,references).select(references);
}

static kernel::ViewerReferenceGeometry select_visible_references(
        const kernel::ViewerMesh& source,
        const std::vector<document::ConstructionReference>& references) {
    using Key=kernel::HistoryReferenceIdentity;
    std::set<Key> requested;
    for(const auto& reference:references)
        requested.emplace(reference.owner_id,reference.semantic_key,
            reference.instance_path);
    const auto accepts=[&](const auto& reference) {
        return requested.contains({reference.owner_id,
            reference.semantic_key,reference.instance_path});
    };
    if(source.triangles.size()!=source.triangle_references.size()*3)
        throw std::invalid_argument(
            "Calculated history reference packet is invalid");
    kernel::ViewerReferenceGeometry result;
    for(std::size_t triangle=0;
            triangle<source.triangle_references.size();++triangle) {
        const auto& reference=source.triangle_references[triangle];
        if(!reference.valid()||!accepts(reference))continue;
        const auto base=static_cast<std::uint32_t>(result.vertices.size());
        for(std::size_t corner=0;corner<3;++corner) {
            const auto index=source.triangles[3*triangle+corner];
            if(index>=source.vertices.size())throw std::invalid_argument(
                "Calculated history reference packet is invalid");
            result.vertices.push_back(source.vertices[index]);
            result.triangles.push_back(base+
                static_cast<std::uint32_t>(corner));
        }
        result.triangle_references.push_back(reference);
    }
    for(const auto& edge:source.edges)
        if(edge.reference.valid()&&accepts(edge.reference))
            result.edges.push_back(edge);
    for(const auto& point:source.points)
        if(point.reference.valid()&&accepts(point.reference))
            result.points.push_back(point);
    for(const auto& axis:source.axes)
        if(axis.reference.valid()&&accepts(axis.reference))
            result.axes.push_back(axis);
    return result;
}

static kernel::ViewerReferenceGeometry select_boundary_references(
        const kernel::BodyResult& boundary,
        const std::vector<document::ConstructionReference>& references,
        bool sheet_attachment=false) {
    // Sheet attachments use the current branch boundary. An authored thickness
    // face may have acquired a later coplanar extension under its oldest identity;
    // its original creation packet does not contain that joining region.
    if(sheet_attachment&&!boundary.mesh.triangles.empty()) {
        auto result=select_visible_references(boundary.mesh,references);
        for(auto& edge:result.edges)
            kernel::retain_sheet_endpoint_aliases(edge,result.points,boundary.mesh.original_references);
        kernel::append_sheet_edge_midpoints(result);
        return result;
    }
    const document::PlacementReferenceGeometryIndex originals(
        boundary.mesh.original_references,references);
    auto result=originals.select(references);
    std::vector<document::ConstructionReference> missing;
    for(const auto& reference:references)
        if(!originals.contains(reference))missing.push_back(reference);
    if(!missing.empty())append_reference_geometry(result,
        select_visible_references(boundary.mesh,missing));
    // A newly selected midpoint may not have been requested when this exact
    // saved boundary was calculated. Derive the datum from that boundary's
    // current native edge without replaying the solid or changing its identity.
    for(const auto& reference:missing)if(kernel::is_reference_midpoint(reference.semantic_key)) {
        const kernel::VertexReference datum{reference.owner_id,reference.semantic_key,reference.instance_path};
        auto point=kernel::find_reference_midpoint(boundary.mesh,datum);
        if(!point)point=kernel::find_reference_midpoint(boundary.mesh.original_references,datum);
        if(point)
            if(std::ranges::none_of(result.points,[&](const auto& p){return p.reference==point->reference;}))
                result.points.push_back(*point);
    }
    return result;
}

static const kernel::BodyResult* find_exact_operation_output(
        const std::vector<kernel::HistoryOperation>& operations,
        const std::vector<kernel::BodyResult>& calculated,
        const std::string& owner) {
    const auto operation=std::ranges::find(operations,owner,
        &kernel::HistoryOperation::owner_id);
    if(operation==operations.end())return nullptr;
    const auto global_index=static_cast<std::size_t>(
        operation-operations.begin());
    if(global_index>=calculated.size())return nullptr;
    if(operation->body.id.empty())return &calculated[global_index];
    std::size_t local_index{};
    for(auto current=operations.begin();current<=operation;++current)
        if(current->body.id==operation->body.id)++local_index;
    if(calculated.empty())return nullptr;
    const auto body=calculated.back().body_boundaries.find(
        operation->body.id);
    if(body==calculated.back().body_boundaries.end()||
       body->second.size()<local_index)return nullptr;
    return &body->second[local_index-1];
}

static const kernel::BodyResult& exact_operation_output(
        const std::vector<kernel::HistoryOperation>& operations,
        const std::vector<kernel::BodyResult>& calculated,
        const std::string& owner) {
    const auto* result=find_exact_operation_output(
        operations,calculated,owner);
    if(!result)throw std::runtime_error(
        "Calculated history reference output is missing");
    return *result;
}

std::map<std::string,HistoryReferenceStatus> cached_history_placement_reference_status(
        const document::PartDocument& document,
        const std::vector<kernel::BodyResult>& calculated) {
    std::map<std::string,HistoryReferenceStatus> result;
    if(calculated.empty())return result;
    if(auto prefix=document::history_cursor_reference_document(document))
        return cached_history_placement_reference_status(*prefix,calculated);
    const auto attachment=[](const document::HistoryContainer& feature) {
        return !feature.suppressed&&
            (!feature.placement.references.empty()||
             (feature.feature_kind==document::FeatureKind::Flat&&feature.flat.sheet_attachment)||
             (feature.feature_kind==document::FeatureKind::Bend&&feature.bend.sheet_attachment)||
             (feature.feature_kind==document::FeatureKind::SheetProfile&&feature.sheet_profile.sheet_attachment));
    };
    if(std::ranges::none_of(document.history,attachment))return result;
    const auto operations=document.kernel_operations(false,true);
    for(const auto& [consumer,demand]:history_boundary_reference_demands(document,operations)) {
        const auto* feature=document.find_container(consumer);
        if(!feature||!attachment(*feature))continue;
        auto& status=result[consumer];
        // Origin datums belong to the authored definition, not to a material
        // boundary. Let the ordinary native reference index validate them,
        // including missing/suppressed Origins. A missing boundary face must
        // still use the strict boundary status rather than a historical face.
        for(const auto& reference:demand.references)
            if(!reference.semantic_key.starts_with("origin:"))
                status.requested.add(reference);
        // Native Feature points, axes and planes are authored datums, not
        // faces of the material boundary. Use the same native generator and
        // ordered-source eligibility as placement_history_reference_views.
        // This is a read-only identity check: no solving or kernel replay.
        const auto output=std::ranges::find(operations,demand.output_owner,
            &kernel::HistoryOperation::owner_id);
        std::set<std::string> native_owners;
        for(const auto& reference:demand.references)
            if(reference.instance_path.empty()&&native_owners.insert(reference.owner_id).second)
                if(const auto* source=document.find_container(reference.owner_id);
                        source&&source->feature_kind==document::FeatureKind::Feature&&
                        !source->suppressed&&source->placement.reference_valid) {
                    const auto operation=std::ranges::find(operations,source->id,
                        &kernel::HistoryOperation::owner_id);
                    if(operation!=operations.end()&&operation<=output)
                        status.available.add_geometry(
                            document.feature_result_mesh(*source).original_references);
                }
        if(calculated.back().calculation_errors.contains(demand.output_owner))continue;
        if(const auto* boundary=find_exact_operation_output(operations,calculated,demand.output_owner))
            status.available.add_geometry(select_boundary_references(*boundary,demand.references));
    }
    return result;
}

static void remove_reference_identities(
        kernel::ViewerReferenceGeometry& geometry,
        const std::set<kernel::HistoryReferenceIdentity>& identities) {
    const auto keep=[&](const auto& reference) {
        return !identities.contains({reference.owner_id,
            reference.semantic_key,reference.instance_path});
    };
    std::erase_if(geometry.edges,[&](const auto& edge) {
        return !keep(edge.reference);
    });
    std::erase_if(geometry.points,[&](const auto& point) {
        return !keep(point.reference);
    });
    std::erase_if(geometry.axes,[&](const auto& axis) {
        return !keep(axis.reference);
    });
    std::size_t retained{};
    for(std::size_t triangle=0;
            triangle<geometry.triangle_references.size();++triangle) {
        if(!keep(geometry.triangle_references[triangle]))continue;
        if(retained!=triangle) {
            geometry.triangle_references[retained]=
                std::move(geometry.triangle_references[triangle]);
            for(std::size_t corner=0;corner<3;++corner)
                geometry.triangles[retained*3+corner]=
                    geometry.triangles[triangle*3+corner];
        }
        ++retained;
    }
    geometry.triangle_references.resize(retained);
    geometry.triangles.resize(retained*3);
    std::vector<std::uint32_t> remap(geometry.vertices.size(),
        std::numeric_limits<std::uint32_t>::max());
    std::vector<kernel::Vec3> vertices;
    vertices.reserve(std::min(
        geometry.vertices.size(),geometry.triangles.size()));
    for(auto& index:geometry.triangles) {
        if(index>=geometry.vertices.size())throw std::invalid_argument(
            "Calculated history reference packet is invalid");
        auto& target=remap[index];
        if(target==std::numeric_limits<std::uint32_t>::max()) {
            target=static_cast<std::uint32_t>(vertices.size());
            vertices.push_back(geometry.vertices[index]);
        }
        index=target;
    }
    geometry.vertices=std::move(vertices);
}

static void replace_exact_operation_references(
        const std::vector<kernel::HistoryOperation>& operations,
        std::vector<kernel::BodyResult>& calculated,
        const std::string& owner,
        const std::set<kernel::HistoryReferenceIdentity>& identities,
        const kernel::ViewerReferenceGeometry& replacement) {
    const auto operation=std::ranges::find(operations,owner,
        &kernel::HistoryOperation::owner_id);
    if(operation==operations.end())throw std::runtime_error(
        "History reference output operation is missing");
    const auto global_index=static_cast<std::size_t>(
        operation-operations.begin());
    const auto replace=[&](kernel::BodyResult& boundary) {
        remove_reference_identities(
            boundary.mesh.original_references,identities);
        append_reference_geometry(
            boundary.mesh.original_references,replacement);
        boundary.history_reference_coverage.insert(
            identities.begin(),identities.end());
    };
    if(operation->body.id.empty()) {
        replace(calculated.at(global_index));
        return;
    }
    std::size_t local_index{};
    for(auto current=operations.begin();current<=operation;++current)
        if(current->body.id==operation->body.id)++local_index;
    auto body=calculated.back().body_boundaries.find(
        operation->body.id);
    if(body==calculated.back().body_boundaries.end()||
       body->second.size()<local_index)
        throw std::runtime_error(
            "Calculated Body history reference output is missing");
    auto local=body->second.get();
    replace(local[local_index-1]);
    body->second=std::move(local);
}

struct PlacementHistoryReferenceViews {
    document::HistoryReferenceViews views;
    std::set<std::string> state_output_consumers;
};

static PlacementHistoryReferenceViews placement_history_reference_views(
        const document::PartDocument& document,
        const std::vector<kernel::HistoryOperation>& operations,
        std::vector<kernel::BodyResult>& calculated,
        const std::vector<kernel::BodyResult>* baseline) {
    PlacementHistoryReferenceViews result;
    if(calculated.empty())return result;
    using Key=kernel::HistoryReferenceIdentity;
    for(const auto& [consumer,demand]:
            history_boundary_reference_demands(document,operations)) {
        std::vector<document::ConstructionReference> requested;
        std::set<Key> identities;
        for(const auto& reference:demand.references)
            if(identities.emplace(reference.owner_id,
                    reference.semantic_key,reference.instance_path).second)
                requested.push_back(reference);
        if(requested.empty())continue;
        const auto* attached=document.find_container(consumer);
        const bool sheet_attachment=attached&&(
            (attached->feature_kind==document::FeatureKind::Bend&&attached->bend.sheet_attachment)||
            (attached->feature_kind==document::FeatureKind::Flat&&attached->flat.sheet_attachment)||
            (attached->feature_kind==document::FeatureKind::Revolution&&attached->revolution.sheet_metal&&attached->revolution.sheet_attachment)||
            (attached->feature_kind==document::FeatureKind::TwistedSheet&&attached->twisted_sheet.sheet_attachment)||
            (attached->feature_kind==document::FeatureKind::SheetProfile&&attached->sheet_profile.sheet_attachment));
        const auto output_operation=std::ranges::find(operations,demand.output_owner,&kernel::HistoryOperation::owner_id);
        const auto native_source_available=[&](const document::HistoryContainer& source) {
            const auto operation=std::ranges::find(operations,source.id,&kernel::HistoryOperation::owner_id);
            return operation!=operations.end()&&operation<=output_operation&&
                !source.suppressed&&source.placement.reference_valid;
        };
        auto& boundary=exact_operation_output(operations,calculated,
            demand.output_owner);
        bool unchanged_placement_input=false;
        if(baseline)if(const auto* saved=find_exact_operation_output(
                operations,*baseline,demand.output_owner)) {
            const auto operation=std::ranges::find(operations,
                demand.output_owner,&kernel::HistoryOperation::owner_id);
            const auto global_index=static_cast<std::size_t>(
                operation-operations.begin());
            const bool same_output=global_index<baseline->size()&&
                baseline->at(global_index).source_fingerprint==
                    calculated.at(global_index).source_fingerprint&&
                saved->source_fingerprint==boundary.source_fingerprint;
            if(same_output) {
                auto saved_geometry=select_boundary_references(
                    *saved,requested,sheet_attachment);
                const document::PlacementReferenceGeometryIndex index(
                    saved_geometry,requested);
                // A compact saved display face can retain its identity and
                // triangles without the analytic support needed by placement.
                // It must not replace the complete reference just calculated
                // at this boundary (notably a Cylinder used by Sweep Points).
                std::set<std::pair<Key,kernel::SurfaceGeometry::Kind>> saved_supports;
                for(const auto& face:saved_geometry.triangle_references)if(face.surface)
                    saved_supports.emplace(Key{face.owner_id,face.semantic_key,face.instance_path},face.surface->kind);
                const auto supports_complete=[&](const auto& faces) {
                    return std::ranges::all_of(faces,[&](const auto& face) {
                        const Key key{face.owner_id,face.semantic_key,face.instance_path};
                        return !face.surface||!identities.contains(key)||
                            saved_supports.contains({key,face.surface->kind});
                    });
                };
                if(std::ranges::all_of(requested,[&](const auto& reference) {
                        return index.contains(reference);
                    }) && supports_complete(boundary.mesh.original_references.triangle_references) &&
                    supports_complete(boundary.mesh.triangle_references)) {
                    // Incremental regeneration can share this exact immutable
                    // history packet with its baseline. Replacing it with its
                    // own references needlessly copies the entire Body history
                    // once per consumer. Identity of the packet, plus complete
                    // coverage, proves there is nothing to restore here.
                    if(saved!=&boundary||!std::includes(
                            boundary.history_reference_coverage.begin(),
                            boundary.history_reference_coverage.end(),
                            identities.begin(),identities.end()))
                        replace_exact_operation_references(operations,calculated,
                            demand.output_owner,identities,saved_geometry);
                    const auto consumer_operation=std::ranges::find(operations,
                        consumer,&kernel::HistoryOperation::owner_id);
                    const auto consumer_index=static_cast<std::size_t>(
                        consumer_operation-operations.begin());
                    const auto* consumer_feature=document.find_container(consumer);
                    const bool complete_placement_input=consumer_feature&&
                        std::ranges::all_of(consumer_feature->placement.references,
                            [&](const auto& reference) {
                                return identities.contains({reference.owner_id,
                                    reference.semantic_key,reference.instance_path});
                            });
                    if(complete_placement_input&&consumer_operation!=operations.end()&&
                       consumer_index<baseline->size()&&
                       consumer_index<calculated.size()) {
                        const auto* saved_consumer=find_exact_operation_output(
                            operations,*baseline,consumer);
                        const auto* current_consumer=find_exact_operation_output(
                            operations,calculated,consumer);
                        unchanged_placement_input=saved_consumer&&current_consumer&&
                            baseline->at(consumer_index).source_fingerprint==
                                calculated.at(consumer_index).source_fingerprint&&
                            saved_consumer->source_fingerprint==current_consumer->source_fingerprint;
                    }
                }
            }
        }
        const auto& resolved_boundary=exact_operation_output(
            operations,calculated,demand.output_owner);
        const bool output_failed=calculated.back().calculation_errors.contains(
            demand.output_owner);
        for(const auto& reference:requested)
            if(!output_failed&&
               !resolved_boundary.history_reference_coverage.contains({
                    reference.owner_id,reference.semantic_key,
                    reference.instance_path})) {
                if(std::getenv("ZIMA_CPP_TRACE_HISTORY_REFERENCES"))
                    std::fprintf(stderr,"Missing history coverage: consumer=%s boundary=%s owner=%s key=%s path=%s covered=%zu\n",
                        consumer.c_str(),demand.output_owner.c_str(),reference.owner_id.c_str(),
                        reference.semantic_key.c_str(),reference.instance_path.c_str(),
                        resolved_boundary.history_reference_coverage.size());
                throw std::runtime_error(
                    "Exact history reference boundary was not calculated");
            }
        document::HistoryReferenceView view;
        view.unchanged_placement_input=unchanged_placement_input&&!output_failed;
        for(const auto& reference:requested)
            view.owners.emplace(reference.owner_id,
                reference.instance_path);
        if(const auto* output=document.find_container(demand.output_owner);
                output&&document::is_solid_state(output->feature_kind))
            result.state_output_consumers.insert(consumer);
        // A failed operation has no authored output of its own. Its recovery
        // packet still carries the unchanged input from earlier valid owners.
        // Keep those exact identities available without exposing retained
        // geometry as a result of any failed source operation.
        if(!output_failed)
            view.geometry=select_boundary_references(
                resolved_boundary,requested,sheet_attachment);
        else {
            const auto graph=part_history_dependency_graph(document);
            auto retained=requested;
            std::erase_if(retained,[&](const auto& reference) {
                const auto owner=graph.owners.find(reference.owner_id);
                if(owner==graph.owners.end()||calculated.back().calculation_errors.contains(owner->second))return true;
                const auto* source=document.find_container(owner->second);
                return !source||!native_source_available(*source);
            });
            view.geometry=select_boundary_references(resolved_boundary,retained,sheet_attachment);
        }
        {
            // Feature work-frame datums are native document geometry, not
            // vertices/faces of the calculated solid. An exact Body view must
            // carry the same datums as ordinary ordered reference resolution;
            // otherwise masking a source owner also masks its freshly resolved
            // origin, Axis or Plane. Reuse the shared native generators and
            // select only requested identities, without replacing body faces.
            // A valid authored frame remains usable while its Modeling
            // profile is incomplete, just as in ordinary ordered resolution;
            // that does not make its failed calculated faces available.
            const document::PlacementReferenceGeometryIndex body_index(view.geometry,requested);
            std::vector<document::ConstructionReference> native_requests;
            for(const auto& reference:requested)if(!body_index.contains(reference))native_requests.push_back(reference);
            std::set<std::string> native_owners;
            for(const auto& reference:native_requests)if(native_owners.insert(reference.owner_id).second)
                if(const auto* source=document.find_container(reference.owner_id);
                        source&&source->feature_kind==document::FeatureKind::Feature&&
                        native_source_available(*source)) {
                    const auto native=document.feature_result_mesh(*source).original_references;
                    append_reference_geometry(view.geometry,
                        document::PlacementReferenceGeometryIndex(native,native_requests).select(native_requests));
                }
        }
        {
            // A Helical cap and its native path/axis share a feature owner.
            // Selecting an exact material boundary must retain the authored
            // references too, including a Curve Point attached to that cap's
            // centerline endpoint. They come from ZIMA data, not solid topology.
            const document::PlacementReferenceGeometryIndex existing(view.geometry);
            for(const auto& [owner,path]:view.owners)if(path.empty())
                if(const auto* source=document.find_container(owner);source&&
                    source->feature_kind==document::FeatureKind::HelicalSweep&&
                    source->helical.reference_valid&&native_source_available(*source)) {
                    auto native=document::PartDocument::helical_curve_geometry(*source).original_references;
                    const auto present=[&](const auto& value){return existing.contains(
                        document::ConstructionReference{value.reference.instance_path,value.reference.owner_id,value.reference.semantic_key});};
                    std::erase_if(native.edges,present);std::erase_if(native.points,present);std::erase_if(native.axes,present);
                    append_reference_geometry(view.geometry,native);
                }
        }
        if(const auto* body=document.body_history.owner(consumer)) {
            kernel::ViewerMesh placed;
            placed.original_references=std::move(view.geometry);
            view.geometry=document.place_body_mesh(std::move(placed),
                body->scope.id).original_references;
        }
        if(std::ranges::any_of(requested,[](const auto& reference){return reference.owner_id.ends_with(":origin");})) {
            const document::PlacementReferenceGeometryIndex current(view.geometry,requested);
            std::vector<document::ConstructionReference> missing;
            for(const auto& reference:requested)if(!current.contains(reference))
                if(const auto source=std::ranges::find(document.history,reference.owner_id,[](const auto& feature){return feature.container_origin.id;});
                        source!=document.history.end()&&native_source_available(*source))missing.push_back(reference);
            if(!missing.empty()) {
                // This established generator already returns world-space,
                // ordered container Origins, including translated Bodies.
                const auto origins=document.history_origin_reference_geometry_before(consumer);
                append_reference_geometry(view.geometry,
                    document::PlacementReferenceGeometryIndex(origins,missing).select(missing));
            }
        }
        result.views.emplace(consumer,std::move(view));
    }
    return result;
}

static void merge_history_reference_views(
        document::HistoryReferenceViews& target,
        document::HistoryReferenceViews source,
        const std::set<std::string>& state_output_consumers) {
    for(auto& [entry,view]:source) {
        auto& existing=target[entry];
        if(state_output_consumers.contains(entry)&&!existing.owners.empty()) {
            view.unchanged_placement_input=false;
            // An exact boundary produced by Solid State retains the ordinary
            // authored reference packet; its transformed correspondence is
            // published separately in the state view. Keep that state packet
            // authoritative only for the owners it actually transforms, and
            // let the exact placement packet continue to supply every other
            // owner. Later non-state boundaries retain the established exact-
            // output precedence below.
            document::history_reference_detail::retain(view.geometry,
                existing.owners,false);
            document::history_reference_detail::append(view.geometry,
                existing.geometry);
            view.owners.insert(existing.owners.begin(),
                existing.owners.end());
            existing=std::move(view);
            continue;
        }
        existing.unchanged_placement_input=existing.owners.empty()&&view.unchanged_placement_input;
        document::history_reference_detail::retain(existing.geometry,
            view.owners,false);
        document::history_reference_detail::append(existing.geometry,
            view.geometry);
        existing.owners.insert(view.owners.begin(),view.owners.end());
    }
}

#include "dependency_material_preparation.hpp"

// Settle dependent inputs in history order before calculating their material.
// The ordinary full-history convergence pass still verifies the result. This
// preparation changes scheduling, never the placement or Sketch equations.
static std::vector<kernel::BodyResult> prepare_edited_placement_input(
        const kernel::OcctKernel& kernel,document::PartDocument& document,
        const std::vector<kernel::BodyResult>* previous,
        const PartCalculationPolicy& policy,bool rebuild_prefix=false) {
    if(!previous||previous->empty()||!policy.edited_history_limit||
            policy.edited_document_id!=document.document_id||
            *policy.edited_history_limit>=document.history.size()||
            document.body_history.bodies().size()!=1||
            !document.body_history.booleans().empty()||
            !document.constructions.empty()||!document.body_properties.empty()||
            !document.removed_reference_states.empty())return {};
    const auto& body=document.body_history.bodies().front();
    if(body.suppressed||body.kind()!=document::BodyKind::Material||body.derived_copy||
            body.scale||body.link||std::ranges::any_of(body.scope.placement.references,
                [&](const auto& reference) {
                    return !reference.instance_path.empty()||
                        reference.owner_id!=document.document_id+":origin";
                })||
            body.entries.size()!=document.history.size())return {};
    const auto operations=group_solid_state_cached_operations(document,previous);
    if(operations.size()!=document.history.size())return {};
    // Compound/generated histories and independent datum rows retain their
    // existing calculation lifecycle. Sheet branches also need their complete
    // ownership context: truncating at one consumer can change a common-parent
    // branch's reference view. A simple material history has one exact operation
    // and one owning row at each boundary.
    for(std::size_t index=0;index<operations.size();++index) {
        const auto& feature=document.history[index];
        if(operations[index].owner_id!=feature.id||body.entries[index].id!=feature.id||
                operations[index].sheet_material||
                feature.feature_kind==document::FeatureKind::SheetFromBody||
                feature.feature_kind==document::FeatureKind::SheetProfile||
                document::is_mechanics_compound(feature.feature_kind))return {};
    }
    if(!std::getenv("ZIMA_CPP_DISABLE_DEPENDENCY_BATCH")) {
        auto candidate=document;
        try {
            auto prepared=prepare_dependency_material_input(kernel,candidate,*previous,policy,rebuild_prefix);
            if(!prepared.empty()) {
                document=std::move(candidate);
                return prepared;
            }
        } catch(const std::exception& error) {
            if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Part dependency preparation fallback: %s\n",error.what());
        }
    }
    if(rebuild_prefix)return {};
    const auto demands=history_boundary_reference_demands(document,operations);
    const auto dependencies=part_history_dependency_graph(document);
    auto affected=part_history_dependency_closure(document,
        document.history[*policy.edited_history_limit].id,true);
    std::vector<std::size_t> consumers;
    for(std::size_t consumer=*policy.edited_history_limit+1;
            consumer<document.history.size();++consumer) {
        const auto& feature=document.history[consumer];
        if(!demands.contains(feature.id))continue;
        const bool changed_source=std::ranges::any_of(dependencies.references,
            [&](const auto& reference) {
                const auto& [owner,path,source,key]=reference;
                const auto alias=dependencies.owners.find(source);
                return owner==feature.id&&path.empty()&&
                    alias!=dependencies.owners.end()&&alias->second!=feature.id&&
                    affected.contains(alias->second);
            });
        if(changed_source)consumers.push_back(consumer);
    }
    if(consumers.empty())return {};

    auto calculation_policy=policy;
    calculation_policy.refresh_physical_properties=false;
    std::vector<kernel::BodyResult> calculated;
    for(const auto consumer:consumers) {
        calculation_policy.calculation_operation_limit=consumer;
        calculated=calculate_part(kernel,document,calculated.empty()?previous:&calculated,calculation_policy);
        if(calculated.size()!=consumer||!calculated.back().calculation_errors.empty())return calculated;
        // Resolve only the prepared prefix plus its consumer. Later definitions
        // must not see an incomplete reference packet and become unresolved.
        auto prefix=document;
        prefix.history.resize(consumer+1);
        auto prefix_body=body;
        prefix_body.entries.resize(consumer+1);
        prefix_body.cursor=std::min(prefix_body.cursor,prefix_body.entries.size());
        prefix.history_order=prefix_body.entries;
        prefix.history_cursor=std::min(prefix.history_cursor,prefix.history_order.size());
        prefix.body_history.update_body(std::move(prefix_body));
        std::erase_if(prefix.sketches,[&](const auto& sketch) {
            return !prefix.find_container(sketch.owner_container_id);
        });
        auto geometry=construction_resolution_geometry(prefix,calculated);
        auto prepared_operations=group_solid_state_cached_operations(document,&calculated);
        prepared_operations.resize(consumer);
        auto views=placement_history_reference_views(prefix,prepared_operations,calculated,
            policy.history_reference_baseline);
        prefix.resolve_constructions(std::move(geometry),views.views);
        static_cast<void>(refresh_owned_sketch_external_references(
            prefix,calculated,kernel,prefix.history.back().id));
        static_cast<void>(refresh_profile_end_targets(prefix,calculated));
        // Publish only this consumer. Earlier inputs were already prepared;
        // later containers have not received their complete input yet.
        for(const auto& feature:prefix.history)if(feature.id==document.history[consumer].id) {
            document.reference_errors.erase(feature.id);
            if(const auto error=prefix.reference_errors.find(feature.id);
                    error!=prefix.reference_errors.end())document.reference_errors.insert(*error);
        }
        *document.find_container(prefix.history.back().id)=std::move(prefix.history.back());
        for(auto& sketch:prefix.sketches)if(sketch.owner_container_id==document.history[consumer].id) {
            const auto target=std::ranges::find(document.sketches,sketch.id,&sketcher::Sketch::id);
            *target=std::move(sketch);
        }
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Part prepared reference input: operations=%zu consumer=%s\n",consumer,
            document.history[consumer].id.c_str());
    }
    return calculated;
}

static std::vector<zima::kernel::BodyResult>
calculate_part_reference_state(
    const zima::kernel::OcctKernel& kernel,
    zima::document::PartDocument& document,
    const std::vector<zima::kernel::BodyResult>* previous,
    const PartCalculationPolicy& policy) {
    if(!policy.calculation_operation_limit&&!policy.publish_complete_history)
        if(auto prefix=history_cursor_calculation_document(document)) {
            auto calculated=calculate_part_reference_state(kernel,*prefix,previous,policy);
            publish_history_cursor_definitions(document,*prefix);
            return calculated;
        }
    // An acknowledged settling failure is retried only by explicit calculation.
    // Other source/preparation errors keep their established repair lifecycle.
    std::erase_if(document.reference_errors,[](const auto& error) {
        return error.second==PartReferenceConvergenceError::message;
    });
    if(policy.edited_document_id==document.document_id&&
            policy.edited_history_limit&&
            *policy.edited_history_limit<document.history.size())
        static_cast<void>(acknowledge_retained_history_edit(
            document,document.history[*policy.edited_history_limit].id));
    static_cast<void>(refresh_removed_reference_states(document));
    document.synchronize_derived_copy_sources();
    refresh_cached_external_profile_target_frames(document);
    auto calculated=prepare_edited_placement_input(kernel,document,previous,policy);
    SheetFromBodySourceCache sheet_source_cache;
    std::set<std::pair<std::string,std::string>> prepared_sheet_sources;
    const auto* incremental_source = calculated.empty()?previous:&calculated;
    bool may_reuse_local_sketch_references=
        policy.reuse_unchanged_local_sketch_references;
    // A downstream container may reference geometry produced by another
    // downstream container.  Each pass advances that dependency chain by one
    // history boundary; the final unchanged pass proves that the calculated
    // body and all persisted placements describe the same state.
    const auto pass_limit = 2 * document.history.size() + 3;
    const auto attached_flat_profiles=[&] {
        std::map<std::string,std::string> profiles;
        for(const auto& feature:document.history)if(feature.feature_kind==document::FeatureKind::Flat&&feature.flat.sheet_attachment)
            for(const auto& sketch:document.sketches)if(sketch.id==feature.flat.sketch_id)profiles.emplace(sketch.id,sketch.serialized());
        return profiles;
    };
    // Resolving an owned profile can move its Sketch frame without changing
    // the owning history container. Those frames are geometry inputs too.
    // Compare their exact bits without normalizing or rewriting any side data;
    // avoid serializing whole Sketches just to track a rigid frame.
    const auto sketch_frames=[&] {
        std::vector<std::array<std::uint64_t,12>> frames;
        frames.reserve(document.sketches.size());
        for(const auto& sketch:document.sketches) {
            std::array<std::uint64_t,12> frame;std::size_t index=0;
            for(const auto& vector:{sketch.resolved_origin,sketch.resolved_x_axis,
                    sketch.resolved_y_axis,sketch.resolved_normal})
                for(double value:{vector.x,vector.y,vector.z})frame[index++]=std::bit_cast<std::uint64_t>(value);
            frames.push_back(frame);
        }
        return frames;
    };
    for (std::size_t pass = 0; pass < pass_limit; ++pass) {
        const auto history_before = document.history;
        const auto constructions_before = document.constructions;
        const auto bodies_before = document.body_history.bodies();
        const auto flat_profiles_before=attached_flat_profiles();
        const auto sketch_frames_before=sketch_frames();
        auto phase_start=std::chrono::steady_clock::now();
        const auto phase=[&](const char* name) {
            const auto now=std::chrono::steady_clock::now();
            if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Part settling pass=%zu %s: %.3f ms\n",pass,name,
                std::chrono::duration<double,std::milli>(now-phase_start).count());
            phase_start=now;
        };
        PartCalculationPolicy calculation_policy;
        calculation_policy.refresh_physical_properties=policy.refresh_physical_properties;
        calculation_policy.publish_complete_history=policy.publish_complete_history;
        // Editing prioritizes the final visible result. Intermediate packets
        // without a real calculation dependency are completed only when a
        // later history editor explicitly requests that rollback boundary.
        calculation_policy.edited_history_limit=policy.edited_history_limit;
        bool preparing_sheet_source{};
        if(const auto changed=changed_sheet_from_body_source(document);
                changed&&!prepared_sheet_sources.contains(*changed)) {
            const auto operations=group_solid_state_cached_operations(document,incremental_source);
            const auto boundary=std::ranges::find(operations,changed->first,&kernel::HistoryOperation::owner_id);
            if(boundary!=operations.end()&&boundary!=operations.begin()) {
                // Old generated sheet geometry is not an input to its own
                // source/RIP refresh. Publish only the real source prefix,
                // then use the ordinary settling path for the refreshed sheet.
                calculation_policy.calculation_operation_limit=static_cast<std::size_t>(boundary-operations.begin());
                prepared_sheet_sources.insert(*changed);
                preparing_sheet_source=true;
            }
        }
        calculated = calculate_part(kernel, document, incremental_source, calculation_policy);
        phase("calculation");
        for(const auto& boundary:calculated)for(const auto& region:boundary.resolved_projection_regions)
            if(auto* feature=document.find_container(region.owner_id);feature&&
                    feature->feature_kind==document::FeatureKind::Feature&&
                    feature->feature.type==document::FeatureType::Projection&&
                    feature->feature.projection.output==document::ProjectionOutput::Surface&&
                    !boundary.calculation_errors.contains(feature->id)&&
                    region.intent_index<feature->feature.projection.regions.size())
                feature->feature.projection.regions[region.intent_index].boundary_key=region.boundary_key;
        bool rims_changed=false;
        for(auto& feature:document.history) {
            if(feature.feature_kind!=document::FeatureKind::SheetTab||feature.suppressed||!feature.sheet_tab.rim)continue;
            const auto* input=calculated_operation_input(document,calculated,feature.id);
            if(!input)continue; // Inactive history, outside this calculation.
            auto& tab=feature.sheet_tab;
            auto next=*tab.rim;
            next.missing=true; // Retain the last interval and the exact authored reference.
            const auto regions=sheet_state_regions(document,feature.id);
            const auto cylinder=std::ranges::find(regions,tab.source_id,&kernel::SheetMaterialDefinition::owner_id);
            if(cylinder!=regions.end())try {
                const auto generator=document::sheet_tab_generator(document,*cylinder);
                if(auto resolved=document::resolve_sheet_tab_rim(tab,input->mesh,generator,*cylinder))
                    next=std::move(*resolved);
            } catch(const std::invalid_argument&) {} // Removed or no longer cylindrical.
            if(next!=*tab.rim) {
                tab.rim=std::move(next);
                rims_changed=true;
            }
        }
        if(rims_changed||refresh_edge_treatment_references(document,calculated)) {
            incremental_source=&calculated;continue;
        }
        for(const auto& boundary:calculated)if(!boundary.resolved_up_to_limits.empty())for(auto& feature:document.history)
            if(feature.feature_kind==document::FeatureKind::Feature&&!boundary.calculation_errors.contains(feature.id))
                static_cast<void>(document::resolve_feature_up_to_choices(feature.feature,feature.id,feature.feature_id,boundary.resolved_up_to_limits));
        // Saved centroids use this pass's actual input boundary, before any
        // downstream placement consumes the refreshed frame. No kernel call.
        // Persist the native retained boundary only after successful explicit
        // calculation. It is validation intent, so the settling pass reuses
        // unchanged geometry rather than invoking Splitter a second time.
        if(!calculated.empty())for(auto& feature:document.history)
            if(feature.feature_kind==document::FeatureKind::SurfaceTrim&&!feature.suppressed&&
                feature.surface_trim.retained_region_key.empty()&&!calculated.back().calculation_errors.contains(feature.id)) {
                std::set<std::string> keys;
                for(const auto& face:calculated.back().mesh.original_references.triangle_references)
                    if(face.owner_id==feature.id&&face.semantic_key.starts_with("trim:face:from:"))keys.insert(face.semantic_key);
                if(keys.size()==1)feature.surface_trim.retained_region_key=*keys.begin();
            }
        document::refresh_body_properties(document,calculated);
        const bool terminal_append=previous&&
            !policy.unchanged_last_operation_owner.empty()&&
            calculated.size()==previous->size()+1;
        const bool terminal_edit=previous&&
            calculated.size()==previous->size();
        bool unchanged_source_prefix=(policy.reuse_unchanged_local_sketch_references ||
            policy.reuse_unchanged_reference_resolution) && previous&&
            (terminal_edit||terminal_append)&&!calculated.empty()&&
            policy.edited_history_limit&&*policy.edited_history_limit+1==document.history.size();
        // A terminal edit may change only its last boundary. A terminal append
        // must retain every already calculated boundary exactly. This proves
        // reuse from actual geometry fingerprints rather than from row count.
        const auto unchanged_boundary_count=terminal_append?previous->size():
            (calculated.empty()?0:calculated.size()-1);
        for(std::size_t index=0;
                unchanged_source_prefix&&index<unchanged_boundary_count;++index)
            unchanged_source_prefix=calculated[index].source_fingerprint==
                previous->at(index).source_fingerprint;
        // Appending to one Body can insert its operation before another
        // Body's last packet. In that case the old terminal fingerprint was
        // the document aggregate, not a local operation at the same index.
        // Prove the complete previous input and every retained local result
        // before reusing any upstream Sketch or placement state.
        if(!unchanged_source_prefix&&terminal_append&&previous&&!previous->empty()&&
                policy.reuse_unchanged_reference_resolution&&policy.edited_history_limit&&
                *policy.edited_history_limit+1==document.history.size()&&
                document.history.back().id==policy.unchanged_last_operation_owner&&
                document.history.back().feature_kind==document::FeatureKind::SurfaceThicken&&
                !previous->back().body_boundaries.empty()&&document.body_history.booleans().empty()) {
            auto ops=group_solid_state_cached_operations(document,&calculated);
            const auto added=std::ranges::find(ops,policy.unchanged_last_operation_owner,
                &kernel::HistoryOperation::owner_id);
            if(added!=ops.end()&&ops.size()==calculated.size()&&!added->body.id.empty()) {
                const auto body_id=added->body.id;
                ops.erase(added);
                const auto& prior=previous->back().body_boundaries;
                const auto& now=calculated.back().body_boundaries;
                unchanged_source_prefix=prior.size()==now.size()&&prior.contains(body_id)&&
                    previous->back().source_fingerprint==kernel::history_fingerprint(ops,ops.size())&&
                    std::ranges::all_of(prior,[&](const auto& entry) {
                        const auto found=now.find(entry.first);
                        if(found==now.end()||found->second.size()!=entry.second.size()+(entry.first==body_id?1:0))return false;
                        for(std::size_t k=0;k<entry.second.size();++k) {
                            const auto& saved=entry.second[k];
                            const auto& current=found->second[k];
                            if(saved.source_fingerprint.empty()||current.source_fingerprint!=saved.source_fingerprint||
                                !saved.calculation_errors.empty()||!current.calculation_errors.empty())return false;
                        }
                        return true;
                    });
            }
        }
        std::optional<std::vector<kernel::HistoryOperation>> unchanged_operations;
        const bool last_operation_proven=unchanged_source_prefix&&
            !policy.unchanged_last_operation_owner.empty()&&
            document.history[*policy.edited_history_limit].id==
                policy.unchanged_last_operation_owner;
        if(unchanged_source_prefix&&!last_operation_proven) {
            auto operations=group_solid_state_cached_operations(document,&calculated);
            unchanged_source_prefix=operations.size()==calculated.size()&&
                operations.back().owner_id==document.history[*policy.edited_history_limit].id;
            if(unchanged_source_prefix)unchanged_operations=std::move(operations);
        }
        const bool unchanged_reference_inputs = document.history==history_before &&
            document.constructions==constructions_before &&
            document.body_history.bodies()==bodies_before &&
            attached_flat_profiles()==flat_profiles_before &&
            sketch_frames()==sketch_frames_before;
        const bool reuse_reference_resolution=
            policy.reuse_unchanged_reference_resolution &&
            unchanged_source_prefix && unchanged_reference_inputs;
        const bool has_sheet_profiles=std::ranges::any_of(document.history,[](const auto& feature){
            return feature.feature_kind==document::FeatureKind::SheetProfile&&!feature.suppressed;
        });
        const bool has_mech_keyways=std::ranges::any_of(document.history,[](const auto& feature){
            return feature.feature_kind==document::FeatureKind::MechKeyway&&!feature.suppressed;
        });
        const bool has_mech_v_pulleys=std::ranges::any_of(document.history,[](const auto& feature){
            return feature.feature_kind==document::FeatureKind::MechVPulley&&!feature.suppressed;
        });
        const bool has_mech_grooves=std::ranges::any_of(document.history,[](const auto& feature){
            return feature.feature_kind==document::FeatureKind::MechGroove&&!feature.suppressed;
        });
        const bool has_mech_splines=std::ranges::any_of(document.history,[](const auto& feature){
            return feature.feature_kind==document::FeatureKind::MechSpline&&!feature.suppressed;
        });
        const bool has_mech_gears=std::ranges::any_of(document.history,[](const auto& feature){
            return feature.feature_kind==document::FeatureKind::MechGear&&!feature.suppressed;
        });
        document::HistoryReferenceViews state_views;
        if(!reuse_reference_resolution||has_sheet_profiles||has_mech_keyways||has_mech_grooves||has_mech_v_pulleys||has_mech_splines||has_mech_gears) {
            auto reference_geometry=construction_resolution_geometry(document,calculated);
            phase("reference source geometry");
            state_views=calculated.empty()?document::HistoryReferenceViews{}:
                document::solid_state_reference_views(document,calculated.back(),reference_geometry);
            phase("reference solid states");
            if(!calculated.empty()) {
                auto resolved_operations=
                    group_solid_state_cached_operations(document,&calculated);
                if(preparing_sheet_source&&resolved_operations.size()>=calculated.size())
                    resolved_operations.resize(calculated.size());
                if(resolved_operations.size()!=calculated.size())
                    throw std::runtime_error(
                        "Calculated history reference plan is inconsistent");
                phase("reference operation plan");
                auto placement_views=placement_history_reference_views(
                    document,resolved_operations,calculated,
                    policy.history_reference_baseline);
                merge_history_reference_views(state_views,
                    std::move(placement_views.views),
                    placement_views.state_output_consumers);
            }
            phase("reference preparation");
            if(!reuse_reference_resolution) {
                const bool angular_form=std::ranges::any_of(document.history,[](const auto& feature) {
                    return feature.feature_kind==document::FeatureKind::SheetForm&&!feature.suppressed&&
                        feature.sheet_form.definition&&feature.sheet_form.definition->find("FORM_ANGLE")!=std::string::npos;
                });
                if(angular_form) {
                    document.resolve_constructions(reference_geometry,state_views);
                    refresh_sheet_form_angles(kernel,document,reference_geometry,state_views);
                } else document.resolve_constructions(std::move(reference_geometry),state_views);
            }
            phase("reference resolution");
        }
        const bool sheet_from_body_changed=
            refresh_sheet_from_body_associations(document,calculated,kernel,&sheet_source_cache);
        const bool mech_v_pulleys_changed=has_mech_v_pulleys&&refresh_mech_v_pulleys(
            document,construction_resolution_geometry(document,calculated),state_views);
        const bool mech_grooves_changed=has_mech_grooves&&refresh_mech_grooves(
            document,construction_resolution_geometry(document,calculated),state_views);
        phase("Sheet from Body associations");
        // A changed placement describes the next geometry pass. Projecting
        // this pass's old source mesh into that new Sketch frame can create
        // a false constraint conflict while the dependency chain is settling.
        if(sheet_from_body_changed||mech_grooves_changed||mech_v_pulleys_changed||document.history!=history_before||document.constructions!=constructions_before||
            document.body_history.bodies()!=bodies_before||attached_flat_profiles()!=flat_profiles_before||
            sketch_frames()!=sketch_frames_before) {
            if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Part settling pass=%zu advances history=%d constructions=%d bodies=%d flat-profiles=%d frames=%d\n",
                pass,int(document.history!=history_before),
                int(document.constructions!=constructions_before),
                int(document.body_history.bodies()!=bodies_before),
                int(attached_flat_profiles()!=flat_profiles_before),
                int(sketch_frames()!=sketch_frames_before));
            may_reuse_local_sketch_references=false;
            if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))
                for(std::size_t row=0;row<std::min(history_before.size(),document.history.size());++row) {
                    const auto& a=history_before[row];const auto& b=document.history[row];
                    if(a==b)continue;
                    std::fprintf(stderr,"Part settling changed row=%zu owner=%s placement=%d feature=%d copy=%d loft=%d origin=(%.17g,%.17g,%.17g)->(%.17g,%.17g,%.17g) rotation=(%.17g,%.17g,%.17g)->(%.17g,%.17g,%.17g)\n",
                        row,b.id.c_str(),int(a.placement!=b.placement),int(a.feature!=b.feature),int(a.derived_copy!=b.derived_copy),int(a.loft!=b.loft),
                        a.placement.x,a.placement.y,a.placement.z,b.placement.x,b.placement.y,b.placement.z,
                        a.placement.rotation_x,a.placement.rotation_y,a.placement.rotation_z,b.placement.rotation_x,b.placement.rotation_y,b.placement.rotation_z);
                }
            if(sheet_from_body_changed) {
                // Generated children changed the dependent Body definition.
                // Retain the already calculated source prefix, but never
                // carry the conversion boundary itself into the settling
                // pass: its multi-Body context fingerprint belongs to the old
                // generated definitions even when the final boundary happens
                // to compare equal.
                const auto operations=
                    group_solid_state_cached_operations(document,&calculated);
                const auto conversion=std::ranges::find_if(operations,
                    [&](const auto& operation) {
                        const auto* feature=document.find_container(
                            operation.owner_id);
                        return feature&&feature->feature_kind==
                            document::FeatureKind::SheetFromBody;
                    });
                if(conversion!=operations.end())
                    calculated.resize(std::min(calculated.size(),
                        static_cast<std::size_t>(
                            conversion-operations.begin())));
            }
            incremental_source=&calculated;continue;
        }
        if(preparing_sheet_source) {
            // An invalid RIP may retain the last valid boundary without
            // changing any definition. Still complete ordinary material and
            // diagnostics; never publish a source-only calculation as final.
            incremental_source=&calculated;continue;
        }
        const bool reuse_local_sketch_references=
            may_reuse_local_sketch_references&&unchanged_source_prefix;
        const bool external_references_changed = reuse_local_sketch_references?false:
            refresh_sketch_external_references(document, calculated,&kernel);
        phase("Sketch external references");
        const bool drill_points_changed =
            prune_missing_drill_point_references(document, calculated);
        phase("Drill Point references");
        const bool profile_targets_changed=refresh_profile_end_targets(document,calculated);
        const bool sheet_profiles_changed=has_sheet_profiles&&refresh_sheet_profile_definitions(
            document,construction_resolution_geometry(document,calculated),state_views);
        const bool mech_keyways_changed=has_mech_keyways&&refresh_mech_keyways(
            document,construction_resolution_geometry(document,calculated),state_views);
        const bool mech_splines_changed=has_mech_splines&&refresh_mech_splines(
            document,construction_resolution_geometry(document,calculated),state_views);
        const bool mech_gears_changed=has_mech_gears&&refresh_mech_gears(
            document,construction_resolution_geometry(document,calculated),state_views);
        phase("profile targets");
        const bool opening_targets_changed=refresh_opening_end_targets(document,calculated);
        phase("opening targets");
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Part settling pass=%zu changes external=%d drill=%d profile=%d opening=%d history=%d constructions=%d bodies=%d frames=%d sheet-profiles=%d\n",
            pass,int(external_references_changed),int(drill_points_changed),
            int(profile_targets_changed),int(opening_targets_changed),
            int(document.history!=history_before),
            int(document.constructions!=constructions_before),
            int(document.body_history.bodies()!=bodies_before),
            int(sketch_frames()!=sketch_frames_before),int(sheet_profiles_changed));
        const auto current_fingerprint=[&] {
            if(unchanged_operations)
                return kernel::history_fingerprint(*unchanged_operations,calculated.size());
            return kernel::history_fingerprint(
                group_solid_state_cached_operations(document,&calculated),
                calculated.size());
        };
        if (!external_references_changed && !drill_points_changed && !profile_targets_changed && !opening_targets_changed && !sheet_profiles_changed && !mech_keyways_changed && !mech_splines_changed && !mech_gears_changed &&
            attached_flat_profiles()==flat_profiles_before && sketch_frames()==sketch_frames_before &&
            document.history == history_before &&
            document.constructions == constructions_before &&
            document.body_history.bodies() == bodies_before &&
            (calculated.empty() || reuse_reference_resolution || calculated.back().source_fingerprint ==
                current_fingerprint())) {
            if(!document.sections.empty()){
                auto geometry=construction_reference_source_geometry(calculated);
                append_reference_geometry(geometry,document.origin_viewer_mesh().original_references);
                append_reference_geometry(geometry,document.construction_viewer_mesh().original_references);
                append_reference_geometry(geometry,document.history_origin_reference_geometry_before({}));
                append_reference_geometry(geometry,document.body_origin_reference_geometry());
                zima::document::resolve_section_placements(document.sections,geometry);
            }
            if(!calculated.empty())for(const auto& feature:document.history)
                if(feature.feature_kind==document::FeatureKind::SheetFromBody&&
                        !feature.sheet_from_body.child_bindings.empty()) {
                    // Bound children retain their last valid authored geometry
                    // when a source/RIP cannot be rebuilt. Diagnose the owning
                    // conversion without replacing that retained sheet by its
                    // source solid or adding both sets of material together.
                    auto& errors=calculated.back().calculation_errors;
                    errors.erase(feature.id);
                    if(!feature.suppressed&&std::ranges::any_of(
                            feature.sheet_from_body.child_bindings,
                            [](const auto& child){return !child.detached&&!child.references_valid;}))
                        errors[feature.id]="Sheet from Body is unresolved. Edit its references or regenerate.";
                }
            // FEM consumes the settled material snapshot. Refresh owned Sketch
            // references here, with actual trimmed body edges, without another
            // material calculation or a second placement solve.
            if(!calculated.empty())for(const auto& original:document.body_history.bodies())if(original.fem) {
                auto body=original;
                const auto source=calculated.back().body_outputs.find(body.fem->source_id);
                const kernel::ViewerMesh empty;
                const auto& mesh=source==calculated.back().body_outputs.end()?empty:source->second->mesh;
                for(auto& condition:body.fem->conditions) {
                    if(condition.placement.reference_valid)document::refresh_fem_condition_sketch(condition,document.document_id,mesh);
                    document::refresh_fem_cylindrical_region(condition,mesh);
                }
                if(body!=original)document.body_history.update_body(std::move(body));
            }
            if(has_mech_keyways||has_mech_splines||has_mech_gears){
                if(!calculated.empty())for(const auto& feature:document.history) {
                    if(!document::is_mechanics_compound(feature.feature_kind))continue;
                    auto& errors=calculated.back().calculation_errors;
                    errors.erase(feature.id);
                    const auto* body=document.body_owner_for_object(feature.id);
                    if(!body||body->suppressed||feature.suppressed)continue;
                    const auto row=std::ranges::find(body->entries,feature.id,&document::PartHistoryEntry::id);
                    if(row==body->entries.end()||static_cast<std::size_t>(row-body->entries.begin())>=body->cursor)continue;
                    if(const auto error=document.reference_errors.find(feature.id);error!=document.reference_errors.end())
                        errors[feature.id]=error->second;
                }
                if(has_mech_keyways){bind_mech_keyway_annotations(kernel,document,calculated);bind_mech_keyway_roughness(document,calculated);}
            }
            validate_part_calculation(document,calculated,policy);
            if(!calculated.empty()&&!policy.calculation_operation_limit&&
               document::has_inserted_stock(document)&&calculated.back().calculation_errors.empty())
                calculate_stock_regions(document,calculated.back(),group_solid_state_cached_operations(document,&calculated));
            return calculated;
        }
        incremental_source = &calculated;
    }
    throw PartReferenceConvergenceError();
}

std::vector<kernel::BodyResult> calculate_part_with_resolved_references(
    const kernel::OcctKernel& kernel,document::PartDocument& document,
    const std::vector<kernel::BodyResult>* previous,const PartCalculationPolicy& policy) {
    if(auto* attempt=ModelingConfirmationAttempt::current();attempt&&attempt->applies(document)) {
        auto result=attempt->calculate(document,policy,[&](auto& input,const auto& effective) {
            return calculate_part_with_resolved_references(kernel,input,previous,effective);
        },[&](auto& input,const auto& effective) {
            return calculate_part(kernel,input,previous,effective);
        });
        if(!attempt->accepted())validate_part_calculation(document,result,policy);
        return result;
    }
    if (calculation_runner) {
        std::vector<kernel::BodyResult> result;
        const auto runner = calculation_runner;
        runner([&] {
            CalculationExecutionScope synchronous({});
            result = calculate_part_reference_state(kernel,document,previous,policy);
        });
        return result;
    }
    return calculate_part_reference_state(kernel,document,previous,policy);
}

void calculate_resolved_assembly_cuts(
    const zima::kernel::OcctKernel& kernel,
    zima::assembly::AssemblyDocument& document,bool refresh_physical_properties,const Workspace* authoritative_sources,
    bool recover_errors) {
    if(auto* attempt=ModelingConfirmationAttempt::current();attempt&&attempt->applies(document)) {
        attempt->calculate(document,[&](auto& candidate,bool recover) {
            calculate_resolved_assembly_cuts(kernel,candidate,refresh_physical_properties,authoritative_sources,recover);
        });
        return;
    }
    if (calculation_runner) {
        const auto runner = calculation_runner;
        runner([&] {
            CalculationExecutionScope synchronous({});
            calculate_resolved_assembly_cuts(kernel,document,refresh_physical_properties,authoritative_sources,recover_errors);
        });
        return;
    }
    kernel::AggregatePropertyScope properties(refresh_physical_properties?
        kernel::AggregatePropertyDemand::All:kernel::AggregatePropertyDemand::Deferred);
    kernel::FaceMeasurementScope face_measurements(std::getenv("ZIMA_CPP_EAGER_FACE_MEASUREMENTS")!=nullptr);
    const bool profile_assembly=std::getenv("ZIMA_CPP_PROFILE_COMMAND")!=nullptr;
    auto assembly_phase_start=profile_assembly?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    const auto assembly_phase=[&](const char* name) {
        if(!profile_assembly)return;
        const auto now=std::chrono::steady_clock::now();
        std::fprintf(stderr,"Assembly calculation %s: %.3f ms\n",name,
            std::chrono::duration<double,std::milli>(now-assembly_phase_start).count());
        assembly_phase_start=now;
    };
    // Assembly-owned cutters use the exact same persisted placement solver
    // as Part history containers.  The input universe is the Assembly's real
    // pre-cut component geometry plus its own Origin/constructions; no OCCT
    // topology is traversed to define or recover a reference here.
    kernel::ViewerReferenceGeometry reference_geometry;
    if(!document.cuts.empty()) {
        // Reference Features consume only their authored supports. Reuse the
        // established exact component selector before occurrence transforms;
        // native Sketch geometry without external inputs adds no source work.
        // Material operations, external profiles and compound supports retain
        // their complete input path.
        const auto origin_id=document.document_id+":origin";
        const auto own_origin=[&](const auto& reference) {
            return reference.instance_path.empty()&&reference.owner_id==origin_id&&
                reference.branch_sources.empty()&&!reference.perpendicular_distance;
        };
        std::vector<document::ConstructionReference> requested;
        const auto simple_references=[&](const auto& references) {
            requested.insert(requested.end(),references.begin(),references.end());
            return std::ranges::all_of(references,[](const auto& reference) {
                return reference.branch_sources.empty()&&!reference.perpendicular_distance;
            });
        };
        const bool selected_input=std::ranges::all_of(document.cuts,[&](const auto& cut) {
            const auto& definition=cut.definition;
            if(definition.feature_kind!=document::FeatureKind::Feature ||
                    definition.feature.profile_source!=document::ProfileSource::Internal ||
                    (definition.feature.type!=document::FeatureType::Point &&
                     definition.feature.type!=document::FeatureType::Axis &&
                     definition.feature.type!=document::FeatureType::Plane &&
                     definition.feature.type!=document::FeatureType::Sketch))return false;
            for(std::size_t side=0;side<2;++side) {
                const auto effective=definition.feature.effective_side(side);
                if(effective.operation==document::FeatureSideOperation::Extrusion &&
                        effective.extrusion_extent==document::EndCondition::UpTo)return false;
            }
            return simple_references(definition.placement.references);
        })&&std::ranges::all_of(document.constructions,[&](const auto& object) {
            return object.kind!=document::ConstructionKind::Curve3D&&object.curve_points.empty()&&
                !object.axis_ends[0].up_to&&!object.axis_ends[1].up_to&&
                simple_references(object.references);
        })&&std::ranges::all_of(document.sketch_containers,[&](const auto& feature) {
            return feature.feature_kind==document::FeatureKind::Sketch&&
                simple_references(feature.placement.references);
        })&&std::ranges::all_of(document.sketches,[](const auto& sketch) {
            return sketch.external_references.empty()&&sketch.plane_reference_owner_id.empty();
        });
        const bool origin_only=selected_input&&std::ranges::all_of(requested,own_origin);
        if(!origin_only)reference_geometry=selected_input
            ?assembly::selected_scene_reference_geometry(document,requested)
            :document.build_drawing_scene().original_references;
        if(profile_assembly)std::fprintf(stderr,"Assembly calculation component reference scenes: %u\n",
            origin_only?0u:1u);
        append_reference_geometry(reference_geometry,
            document.origin_viewer_mesh().original_references);
        append_reference_geometry(reference_geometry,
            document.construction_viewer_mesh().original_references);
    }
    assembly_phase("input references");
    // Without a cut/profile definition this packet has no consumer. Keep
    // standalone Sketch intersections, derived copies and Sections below:
    // each still prepares its own current exact input when required.
    // Curves enter the resolver only after their current explicit calculation.
    // Old persisted results remain displayable, never duplicate active inputs.
    const auto old_curve=[&](const auto& item) {
        const auto* feature=document.find_cut(item.reference.owner_id);
        return item.reference.instance_path.empty()&&feature&&assembly::is_reference_curve_feature(feature->definition);
    };
    std::erase_if(reference_geometry.edges,old_curve);std::erase_if(reference_geometry.points,old_curve);std::erase_if(reference_geometry.axes,old_curve);
    const auto order=document.complete_history_order();
    const auto order_index=[&](const std::string& id) {
        const auto found=std::ranges::find(order,id,&assembly::AssemblyDocument::HistoryEntry::id);
        return static_cast<std::size_t>(found-order.begin());
    };
    const auto refresh_intersection=[&](auto& sketch) {
        if(std::ranges::none_of(sketch.external_references,[](const auto& r){return sketcher::is_intersection_reference(r);}))return;
        const auto values=calculate_assembly_sketch_intersections(kernel,document,sketch,authoritative_sources);
        if(!values.empty())static_cast<void>(sketch.refresh_external_references({}, {},false,nullptr,false,&values));
    };
    std::set<std::string> refreshed_sketches;
    const auto refresh_standalone_before=[&](std::size_t boundary) {
        for(auto& sketch:document.sketches)if(document.find_sketch_container(sketch.owner_container_id)&&
            order_index(sketch.owner_container_id)<boundary&&refreshed_sketches.insert(sketch.id).second)refresh_intersection(sketch);
    };
    for (auto& cut : document.cuts) {
        cut.input_component_bodies.clear();
        cut.calculated_tool.reset();
        cut.preview_wire.clear();
        // Datums also need their input boundary when Properties rolls back
        // later Assembly operations. Snapshots share the calculated packets.
        for (const auto& component : document.components) {
            cut.input_component_bodies.emplace(
                component.occurrence_id, component.calculated_source);
        }
        refresh_standalone_before(order_index(cut.definition.id));
        if (cut.definition.suppressed) continue;
        try {
        for(auto& sketch:document.sketches)if(sketch.owner_container_id==cut.definition.id&&
            std::ranges::any_of(sketch.external_references,[](const auto& reference){return reference.body_edge;})) {
            const auto body=assembly_sketch_body_reference_geometry(document,sketch);
            std::set<std::string> sources;
            for(const auto& reference:sketch.external_references)sources.insert(reference.source_document_id);
            for(const auto& source:sources)static_cast<void>(sketch.refresh_external_references(source,reference_geometry,false,&body));
        }
        zima::document::PartDocument cutter_document;
        cutter_document.document_id=document.document_id;
        cutter_document.document_precision = document.document_precision;
        cutter_document.user_parameters = document.user_parameters;
        cutter_document.relations = document.relations;
        cutter_document.sketches = document.sketches;
        cutter_document.constructions = document.constructions;
        if(cut.definition.feature_kind==document::FeatureKind::Feature) {
            auto& definition=cut.definition.feature;
            for(std::size_t side=0;side<(definition.symmetric?1u:2u);++side) {
                const auto value=definition.effective_side(side);
                const bool up_to=(value.operation==document::FeatureSideOperation::Extrusion&&value.extrusion_extent==document::EndCondition::UpTo) ||
                    (value.operation==document::FeatureSideOperation::Revolution&&value.rotation_extent==document::FeatureRotationExtent::UpTo);
                if(!up_to || (definition.type==document::FeatureType::Axis&&!value.axis_enabled))continue;
                auto& targets=definition.sides[side].targets;
                if(targets.empty())throw std::runtime_error("Select at least one Feature end reference.");
                if(definition.type==document::FeatureType::Axis&&targets.size()!=1)
                    throw std::runtime_error("Select exactly one extrusion end reference.");
                for(auto& target:targets) {
                    const auto resolved=document::resolve_profile_target(target,reference_geometry);
                    if(!resolved)throw std::runtime_error("The original extrusion target is unavailable.");
                    target=*resolved;
                }
            }
        }
        cutter_document.history = {cut.definition};
        assembly_phase("definition and supports");
        cutter_document.resolve_constructions(reference_geometry);
        assembly_phase("owned frame resolution");
        cut.definition = cutter_document.history.front();
        const auto owned_sketch = std::find_if(cutter_document.sketches.begin(),
            cutter_document.sketches.end(), [&](const auto& sketch) {
                return sketch.owner_container_id == cut.definition.id;
            });
        if (owned_sketch != cutter_document.sketches.end()) {
            refresh_intersection(*owned_sketch);
            const auto target = std::find_if(document.sketches.begin(),
                document.sketches.end(), [&](const auto& sketch) {
                    return sketch.id == owned_sketch->id;
                });
            if (target != document.sketches.end()) *target = *owned_sketch;
        }
        if(cut.definition.feature_kind==document::FeatureKind::Feature && cut.definition.feature.sketch_only()) {
            if(!cut.definition.placement.reference_valid)
                throw std::runtime_error("The proposed feature placement references cannot be resolved.");
            static_cast<void>(cutter_document.kernel_operations(true)); // Validate the native definition, without calculating a body.
            append_reference_geometry(reference_geometry,cutter_document.feature_result_mesh(cut.definition).original_references);
            continue;
        }
        if(assembly::is_reference_curve_feature(cut.definition)) {
            const auto preview_input=document.build_drawing_scene();
            cut.preview_wire=cut.definition.feature.type==document::FeatureType::Projection
                ?cutter_document.projection_preview_mesh(cut.definition,preview_input).edges
                :cutter_document.wrapping_preview_mesh(cut.definition,preview_input).edges;
            // Store the creation preview as ordinary selection strokes. The
            // View owns the transient overlay mode and highlight color.
            for(auto& edge:cut.preview_wire)edge.overlay=false;
            detail::prepare_assembly_curve_carrier(document,cutter_document);
            auto operations=cutter_document.kernel_operations(true);
            detail::attach_ordered_up_to_sources(document,operations);
            const auto calculated=kernel.evaluate_history(operations);
            if(calculated.empty())throw std::runtime_error("Reference curve calculation produced no result.");
            auto result=calculated.back();
            if(!result.calculation_errors.empty())throw std::runtime_error(result.calculation_errors.begin()->second);
            // The standalone operation has no material input. Keep its native
            // result and exact reference packet; component data stay shared.
            result.mesh.edges=result.mesh.original_references.edges;
            result.mesh.points=result.mesh.original_references.points;
            append_reference_geometry(reference_geometry,result.mesh.original_references);
            cut.reference_result=std::move(result);
            continue;
        }
        if(cut.target_occurrence_ids.empty())continue;
        // Reference-only features above consume their exact supports, not the
        // material of the legacy/default target list. Existing component errors
        // must still prevent a material cut from consuming that invalid input.
        for(const auto& target_id:cut.target_occurrence_ids)
            if(const auto* target=document.find_occurrence(target_id);target&&!target->suppressed&&
                    !target->calculated_source.get().calculation_errors.empty())
                throw std::runtime_error(target->calculated_source.get().calculation_errors.begin()->second);
        auto cutter_operations = cutter_document.kernel_operations(true);
        if (cutter_operations.size() != 1) {
            throw std::runtime_error(
                "Assembly cut did not produce one cutter operation");
        }
        cutter_operations.front().operation =
            zima::kernel::BooleanOperation::Add;
        if(cut.definition.feature_kind==document::FeatureKind::Feature)
            detail::attach_ordered_up_to_sources(document,cutter_operations);
        bool bounded_tool=false;
        if(cut.definition.feature_kind==document::FeatureKind::Feature)
            for(std::size_t side=0;side<(cut.definition.feature.symmetric?1u:2u);++side) {
                const auto value=cut.definition.feature.effective_side(side);
                bounded_tool|=value.operation==document::FeatureSideOperation::Extrusion&&value.extrusion_extent==document::EndCondition::ThroughAll;
            }
        const auto cutter_boundaries = bounded_tool
            ? std::vector<kernel::BodyResult>{kernel.calculate_feature_tool(cutter_operations.front(),{}, {},
                feature_preview_assembly_input(document,cut.target_occurrence_ids),
                feature_preview_external_sources(document,cut.definition))}
            : kernel.evaluate_history(cutter_operations);
        if (cutter_boundaries.empty()) {
            throw std::runtime_error("Assembly cut body is empty");
        }
        if(!cutter_boundaries.back().calculation_errors.empty())
            throw std::runtime_error(cutter_boundaries.back().calculation_errors.begin()->second);
        if(cut.definition.feature_kind==document::FeatureKind::Feature)
            for(const auto& boundary:cutter_boundaries)
                static_cast<void>(document::resolve_feature_up_to_choices(cut.definition.feature,cut.definition.id,
                    cut.definition.feature_id,boundary.resolved_up_to_limits));
        bool has_weld=false;
        for (const auto& target_id : cut.target_occurrence_ids) {
            auto* target = document.find_occurrence(target_id);
            if(!target&&std::ranges::find(document.welds,target_id,&assembly::Weld::id)!=document.welds.end()){
                has_weld=true;continue;
            }
            if (target == nullptr) {
                throw std::runtime_error(
                    "Assembly cut target must be an immediate component occurrence");
            }
            if (target->suppressed) continue;
            target->calculated_source = kernel.subtract_bodies(
                zima::assembly::calculate_component_body(*target,kernel), cutter_boundaries.back(),
                {target->placement.x, target->placement.y, target->placement.z},
                {target->placement.rotation_x, target->placement.rotation_y,
                 target->placement.rotation_z}, cutter_operations.front().boolean_tolerance,
                cutter_operations.front().mesh_deflection);
        }
        if(has_weld||cut.project_to_parts)cut.calculated_tool=kernel::BodySnapshot(cutter_boundaries.back());
        for (const auto& edge : cutter_boundaries.back().mesh.original_references.edges)
            if (document::feature_material_wire_edge(cut.definition,edge))
                cut.preview_wire.push_back(edge);
        } catch(const std::exception& error) {
            if(!recover_errors)throw;
            // Every target retains its real input. A failure on a later target
            // rolls back earlier subtractions in this same operation as well.
            // BodyResult already persists calculation errors in .asmz; neither
            // a new file field nor a successful-looking cached cutter is needed.
            bool retained{};
            if(assembly::is_reference_curve_feature(cut.definition)) {
                auto result=cut.reference_result.get();result.calculation_errors[cut.definition.id]=error.what();
                cut.reference_result=std::move(result);retained=true;
            }
            for(const auto& target_id:cut.target_occurrence_ids) {
                auto* target=document.find_occurrence(target_id);
                const auto input=cut.input_component_bodies.find(target_id);
                if(!target||input==cut.input_component_bodies.end())continue;
                auto body=input->second.get();
                body.calculation_errors[cut.definition.id]=error.what();
                target->calculated_source=std::move(body);retained=true;
            }
            cut.preview_wire.clear();
            if(!retained)throw;
        }
    }
    assembly_phase("feature results");
    refresh_standalone_before(order.size());
    // Publish new exact curve results to their dependent construction frames
    // during explicit calculation, before derived copies consume those frames.
    if(std::ranges::any_of(document.cuts,[](const auto& cut) {
            return assembly::is_reference_curve_feature(cut.definition);
        }))document.resolve_constructions();
    document.calculate_derived_copies(kernel);
    assembly_phase("dependent constructions and copies");
    if(!document.sections.empty()){
        auto geometry=document.build_drawing_scene().original_references;
        append_reference_geometry(geometry,document.origin_viewer_mesh().original_references);
        append_reference_geometry(geometry,document.construction_viewer_mesh().original_references);
        zima::document::resolve_section_placements(document.sections,geometry);
        for(auto& section:document.sections)refresh_intersection(section.sketch);
    }
    assembly_phase("sections");
    document.resolve_render_objects();
    assembly_phase("render placements");
}

PartRegenerationResult regenerate_part(Workspace& workspace,
    const kernel::OcctKernel& kernel, const std::string& document_id,
    const PartCalculationPolicy& policy) {
    auto* part = workspace.open_part(document_id);
    if (!part) throw std::invalid_argument("Regeneration requires an open Part document");
    if(auto prefix=history_cursor_calculation_document(part->session.document())) {
        auto limited=workspace;
        limited.open_part(document_id)->session=document::DocumentSession(
            std::move(*prefix),part->session.calculated_boundaries());
        const auto result=regenerate_part(limited,kernel,document_id,policy);
        const auto& calculated=limited.open_part(document_id)->session;
        auto next=part->session.document();
        publish_history_cursor_definitions(next,calculated.document());
        if(next.serialized()!=part->session.document().serialized())
            part->session.commit(std::move(next),calculated.calculated_boundaries());
        else part->session.update_calculated_boundaries(calculated.calculated_boundaries());
        return result;
    }
    const auto& previous = part->session.document();
    auto next = previous;
    auto relation_input=part->session.calculated_boundaries();
    auto regeneration_stage=std::chrono::steady_clock::now();
    const auto regeneration_phase=[&](const char* name) {
        const auto now=std::chrono::steady_clock::now();
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Part regeneration: phase=%s ms=%.3f\n",name,
            std::chrono::duration<double,std::milli>(now-regeneration_stage).count());
        regeneration_stage=now;
    };
    // Explicit Regenerate is an analysis boundary. Complete the cached
    // physical values before evaluating a program that may read output-only
    // quantities such as model.mass. Ordinary metadata editing and queries
    // remain calculation-free.
    static_cast<void>(complete_part_physical_analysis(
        kernel,next,relation_input,true));
    regeneration_phase("input-analysis");
    auto relation_values=document::physical_values(next,relation_input);
    // Calculated physical quantities are output-only. RelationProgram rejects
    // every direct or transitive attempt to drive a dimension from them, so
    // exact mass/inertia must not extend the geometry regeneration path.
    apply_relation_dimensions(next,relation_values);
    refresh_body_links(workspace,next,part->path);
    refresh_inserted_stock(workspace,next,part->path);
    refresh_part_blocks(workspace,next,part->path);
    refresh_external_placement_references(workspace,next);
    refresh_external_profile_targets(workspace,kernel,next);
    refresh_linked_sketch_profiles(workspace,next);
    regeneration_phase("source-definitions");
    // Native snapshots must be recalculated by this runtime at least once.
    // Thereafter explicit regeneration uses the existing dependency-aware
    // incremental calculation, retaining only unchanged live calculations.
    auto relation_policy=policy;
    relation_policy.refresh_physical_properties=false;
    // Keep analysis completed above on the unchanged live inputs. Passing the
    // original session snapshot here drops those values and integrates the
    // identical output again. Kernel fingerprints still invalidate changed
    // geometry and native snapshots still follow the ordinary cold path.
    const auto& current=relation_input;
    relation_policy.history_reference_baseline=
        current.empty()?nullptr:&current;
    const bool live_input=kernel.has_current_calculation(current);
    std::vector<kernel::BodyResult> prepared;
    if(!live_input&&!current.empty()&&!std::getenv("ZIMA_CPP_DISABLE_DEPENDENCY_BATCH")) {
        // Rebuild the unsupported prefix with this kernel, then use the same
        // resolved-operand scheduler as an edit. Saved boundaries supply only
        // reference ancestry; they must never satisfy the cold calculation.
        const auto operations=next.kernel_operations(true,true);
        std::size_t first=1;
        for(std::size_t index=0;index<operations.size();++index)
            if(!independent_material_operand(operations[index])&&
                    !std::holds_alternative<kernel::FilletRequest>(operations[index].primitive)&&
                    !std::holds_alternative<kernel::ChamferRequest>(operations[index].primitive))first=index+1;
        if(first<next.history.size()) {
            auto preparation_policy=relation_policy;
            preparation_policy.edited_document_id=next.document_id;
            preparation_policy.edited_history_limit=first;
            auto candidate=next;
            prepared=prepare_edited_placement_input(kernel,candidate,&current,preparation_policy,true);
            if(!prepared.empty())next=std::move(candidate);
        }
    }
    auto calculated = calculate_part_with_resolved_references(kernel, next,
        prepared.empty()?(live_input?&current:nullptr):&prepared, relation_policy);
    regeneration_phase("geometry");
    // The calculation above has already settled construction and placement
    // references against their exact history/state views.  Resolving them a
    // second time from the final Body would discard those immutable input
    // boundaries and let a later Fillet change an earlier placement.
    const bool references_changed =
        refresh_sketch_external_references(next, calculated) |
        workspace.refresh_context_external_references(next) |
        refresh_context_sketch_intersections(workspace,kernel,next) |
        prune_missing_drill_point_references(next, calculated);
    if (references_changed) calculated = calculate_part_with_resolved_references(kernel, next, &calculated, relation_policy);
    refresh_flexibility_definitions(next,calculated);
    regeneration_phase("external-references");
    // A dimension relation can change geometry. Analyze the accepted result
    // before publishing output-only relation parameters so their values match
    // this regeneration rather than its input cache.
    static_cast<void>(complete_part_physical_analysis(
        kernel,next,calculated,true));
    regeneration_phase("result-analysis");
    relation_values=part_relation_values(next,calculated);
    apply_relation_parameters(next,relation_values);
    const bool sketches_changed = next.sketches.size() != previous.sketches.size() ||
        !std::equal(next.sketches.begin(), next.sketches.end(), previous.sketches.begin(),
            [](const auto& left, const auto& right) { return left.serialized() == right.serialized(); });
    if (references_changed || sketches_changed || next.appearance!=previous.appearance ||
        next.body_color!=previous.body_color || next.face_colors!=previous.face_colors || next.user_parameters!=previous.user_parameters ||
        next.user_parameter_values!=previous.user_parameter_values || next.user_parameter_order!=previous.user_parameter_order ||
        zima::document::serialize_sections(next.sections)!=zima::document::serialize_sections(previous.sections) || next.history != previous.history ||
        next.reference_errors != previous.reference_errors || next.removed_reference_states!=previous.removed_reference_states ||
        next.constructions != previous.constructions || next.flexibility != previous.flexibility ||
        next.body_history.bodies() != previous.body_history.bodies() ||
        // Numeric equality can hide a changed rigid Euler zero sign. Publish
        // the exact document used by this calculation when its persisted input
        // fingerprint differs, rather than attaching the new result to the old
        // document. Keep authored side data and the fingerprint format intact.
        (!calculated.empty() && calculated.back().source_fingerprint !=
            kernel::history_fingerprint(group_solid_state_cached_operations(previous,&calculated),calculated.size()))) {
        part->session.commit(std::move(next), std::move(calculated));
    } else {
        part->session.update_calculated_boundaries(std::move(calculated));
    }
    regeneration_phase("publication");
    return {references_changed};
}

namespace {
struct HistoryBoundaryLocation {
    std::string body_id;
    std::size_t body_index{};
};

HistoryBoundaryLocation history_boundary_location(
        const std::vector<kernel::HistoryOperation>& operations,
        const std::vector<kernel::BodyResult>& calculated,
        const std::size_t operation_count) {
    if(operation_count==0||operation_count>operations.size()||
            operation_count>calculated.size())
        throw std::out_of_range(
            "History boundary materialization is outside the calculated history");
    HistoryBoundaryLocation result;
    result.body_id=operations[operation_count-1].body.id;
    if(result.body_id.empty())return result;
    for(std::size_t index=0;index<operation_count;++index)
        if(operations[index].body.id==result.body_id)++result.body_index;
    const auto found=calculated.back().body_boundaries.find(result.body_id);
    if(found==calculated.back().body_boundaries.end()||
            found->second.size()<result.body_index)
        throw std::runtime_error("Calculated Body history boundary is missing");
    return result;
}

HistoryBoundaryLocation history_boundary_location(
        const std::vector<kernel::HistoryOperation>& operations,
        const std::size_t operation_count) {
    if(operation_count==0||operation_count>operations.size())
        throw std::out_of_range(
            "History boundary materialization is outside the operation plan");
    HistoryBoundaryLocation result;
    result.body_id=operations[operation_count-1].body.id;
    if(result.body_id.empty())return result;
    for(std::size_t index=0;index<operation_count;++index)
        if(operations[index].body.id==result.body_id)++result.body_index;
    return result;
}

const kernel::BodyResult& history_boundary(
        const std::vector<kernel::BodyResult>& calculated,
        const std::size_t operation_count,
        const HistoryBoundaryLocation& location) {
    if(location.body_id.empty())return calculated[operation_count-1];
    return calculated.back().body_boundaries.at(location.body_id)[
        location.body_index-1];
}

bool complete_history_geometry(const kernel::BodyResult& value,
        const kernel::HistoryOperation& operation) {
    // A compact dependency row may intentionally contain identity-bearing
    // sampled edges only. That is sufficient for reference settling, but it is
    // not the real rollback body required by Properties. A deliberately empty
    // datum Feature is already complete without a solid viewer mesh.
    const auto* group=std::get_if<kernel::FeatureGroupRequest>(
        &operation.primitive);
    const bool datum=group&&group->allow_empty&&group->children.empty();
    if(!value.mesh.triangles.empty()) {
        // A compact dependency packet can contain a few valid display faces
        // (for example Hole cylinders) while omitting the rest of the solid.
        // The material flag without its native shape is not a complete input
        // for Properties, even though the packet contains some triangles.
        if(value.has_solid()&&value.kernel_shape.empty())return false;
        // A datum passes through the preceding solid. A saved intermediate
        // packet can retain a B-Rep and some triangles without representing
        // the exact material at this boundary. Verify the prefix once before
        // displaying that packet as the input to Properties.
        if(datum && value.has_solid() &&
            (value.kernel_shape.empty() || !value.calculation_provenance))
            return false;
        // Sheet commands attach to the actual current boundary wire. A cached
        // viewer solid without its authored edge packet is therefore still a
        // deferred rollback boundary, even though it is sufficient to draw.
        // Materialize only when the user explicitly enters that history point.
        const bool sheet_boundary=
            operation.sheet_operation!=kernel::SheetOperation::None||
            operation.sheet_material.has_value()||
            !operation.sheet_regions.empty();
        // Sheet attachment consumes the current boundary edges (see
        // sheet_attachment_reference_geometry), not historical originals.
        // A complete retained first Flat can legitimately have no original
        // edge packet while publishing its exact current material boundary.
        return !sheet_boundary||!value.mesh.edges.empty();
    }
    return datum && !value.has_solid() && value.kernel_shape.empty();
}
}

std::optional<std::size_t> deferred_part_history_boundary(
        const document::PartDocument& document,
        const std::vector<kernel::BodyResult>& calculated) {
    if(calculated.empty())return std::nullopt;
    const auto operations=group_solid_state_cached_operations(
        document,&calculated);
    if(operations.size()!=calculated.size())return std::nullopt;
    for(std::size_t index=0;index+1<operations.size();++index) {
        const auto& operation=operations[index];
        if(operation.suppressed||
                calculated.back().calculation_errors.contains(
                    operation.owner_id))continue;
        const auto location=history_boundary_location(
            operations,calculated,index+1);
        if(!complete_history_geometry(history_boundary(
                calculated,index+1,location),operation))return index+1;
    }
    return std::nullopt;
}

bool complete_part_history_boundary(const kernel::OcctKernel& kernel,
        const document::PartDocument& document,
        std::vector<kernel::BodyResult>& current,
        const std::size_t operation_count,
        const std::string& known_body_id,
        const std::size_t known_body_index) {
    if(operation_count==0)return false;
    const auto operations=group_solid_state_cached_operations(
        document,&current);
    if(operation_count>operations.size())throw std::out_of_range(
        "History boundary materialization is outside the operation plan");
    const auto& operation=operations[operation_count-1];
    HistoryBoundaryLocation location;
    if(!known_body_id.empty()) {
        location.body_id=known_body_id;
        location.body_index=known_body_index;
        const auto found=current.back().body_boundaries.find(
            location.body_id);
        if(location.body_index==0||
           found==current.back().body_boundaries.end()||
           found->second.size()<location.body_index)
            throw std::runtime_error(
                "Known calculated Body history boundary is missing");
    } else {
        location=history_boundary_location(operations,operation_count);
    }
    if(current.size()>=operation_count) {
        if(location.body_id.empty()) {
            if(kernel::restore_calculated_body_face_mesh(current[operation_count-1],operation.mesh_deflection))return true;
            if(complete_history_geometry(
                    current[operation_count-1],operation))
                return false;
        } else {
            const auto found=current.back().body_boundaries.find(
                location.body_id);
            if(found==current.back().body_boundaries.end()||
                    found->second.size()<location.body_index)
                throw std::runtime_error(
                    "Calculated Body history boundary is missing");
            const auto& retained=found->second[location.body_index-1];
            if(!retained.mesh.triangles.empty()&&std::ranges::none_of(retained.mesh.triangle_references,
                    [](const auto& face){return face.valid();})) {
                auto restored=retained;
                if(kernel::restore_calculated_body_face_mesh(restored,operation.mesh_deflection)) {
                    auto rows=found->second.get();rows[location.body_index-1]=std::move(restored);
                    current.back().body_boundaries[location.body_id]=std::move(rows);
                    return true;
                }
            }
            if(complete_history_geometry(found->second[
                    location.body_index-1],operation))return false;
        }
    }
    PartCalculationPolicy policy;
    policy.calculation_operation_limit=operation_count;
    policy.require_complete_terminal=true;
    // Reuse a proven live prefix when available. A compact saved packet is
    // still useful as an identity baseline; the kernel validates its exact
    // inputs and falls back to ordinary calculation when native state is absent.
    // Dependency-only publication is never sufficient for a rollback scene.
    // A failed operation is a no-op in material flow. Its saved intermediate
    // packet may be compact too; reconstruct that exact prefix for display,
    // retaining every already reported error. Never borrow later geometry or
    // accept a newly failing prefix as a replacement for a valid input.
    const auto expected_errors=current.size()>=operation_count
        ?current[operation_count-1].calculation_errors
        :decltype(kernel::BodyResult{}.calculation_errors){};
    auto calculated=calculate_part(
        kernel,document,&current,policy);
    if(calculated.size()!=operation_count||calculated.empty()||
            calculated.back().calculation_errors!=expected_errors)
        throw std::runtime_error("History boundary materialization failed");
    kernel::BodyResult published_boundary=calculated.back();
    kernel::BodyResult body_boundary=published_boundary;
    if(!location.body_id.empty()) {
        const auto found=calculated.back().body_boundaries.find(
            location.body_id);
        if(found==calculated.back().body_boundaries.end()||
                found->second.size()<location.body_index)
            throw std::runtime_error(
                "Materialized Body history boundary is missing");
        body_boundary=found->second[location.body_index-1];
    }
    if(!complete_history_geometry(body_boundary,operation))
        throw std::runtime_error(
            "Materialized history boundary has no geometry");
    if(current.size()<operation_count) {
        // A document saved without a calculated cache can still contain a
        // valid earlier input before a broken downstream feature. Publish the
        // explicitly calculated prefix for editing that embedded Sketch.
        current=std::move(calculated);
        return true;
    }
    // The top-level row carries the global operation-prefix fingerprint. The
    // nested row carries the Body-local prefix fingerprint. They describe the
    // same shape here, but are distinct persistence contracts.
    current[operation_count-1]=std::move(published_boundary);
    if(!location.body_id.empty()) {
        auto rows=current.back().body_boundaries.at(location.body_id).get();
        rows[location.body_index-1]=std::move(body_boundary);
        current.back().body_boundaries[location.body_id]=std::move(rows);
    }
    return true;
}

bool materialize_part_history_boundary(Workspace& workspace,
    const kernel::OcctKernel& kernel,const std::string& document_id,
    const std::size_t operation_count) {
    auto* part=workspace.open_part(document_id);
    if(!part)throw std::invalid_argument(
        "History boundary materialization requires an open Part document");
    auto published=part->session.calculated_boundaries();
    if(!complete_part_history_boundary(
            kernel,part->session.document(),published,operation_count))
        return false;
    part->session.update_calculated_cache_only(std::move(published));
    return true;
}

bool materialize_part_history_input_boundary(Workspace& workspace,
    const kernel::OcctKernel& kernel,const std::string& document_id,
    const std::string& container_id) {
    auto* part=workspace.open_part(document_id);
    if(!part)throw std::invalid_argument(
        "History input materialization requires an open Part document");
    const auto& document=part->session.document();
    if(!document.find_container(container_id))return false;
    std::string preceding_owner;
    std::string body_id;
    if(!document.body_history.bodies().empty()) {
        const auto boundary=document.body_history.rollback_before(container_id);
        body_id=boundary.body_id;
        const auto* body=document.body_history.find(body_id);
        if(!body)throw std::runtime_error("History input Body is missing");
        for(std::size_t entry=boundary.entry_count;entry>0;--entry) {
            const auto& candidate=body->entries[entry-1];
            if(candidate.kind!=document::PartHistoryKind::Feature)continue;
            const auto* feature=document.find_container(candidate.id);
            if(feature&&feature->feature_kind!=document::FeatureKind::Sketch&&
               feature->feature_kind!=document::FeatureKind::SheetProfile&&
               !document::is_mechanics_compound(feature->feature_kind)) {
                preceding_owner=feature->id;
                break;
            }
        }
    } else {
        const auto target=document.history_index(container_id);
        if(!target)return false;
        for(std::size_t index=*target;index>0;--index) {
            const auto& feature=document.history[index-1];
            if(feature.feature_kind!=document::FeatureKind::Sketch&&
               feature.feature_kind!=document::FeatureKind::SheetProfile&&
               !document::is_mechanics_compound(feature.feature_kind)) {
                preceding_owner=feature.id;
                break;
            }
        }
    }
    if(preceding_owner.empty())return false;
    // Keep a complete cached last-valid rollback body. A compact saved row
    // still needs its exact prefix materialized; otherwise Properties loses
    // the preceding material even though the final Body remains visible.
    // A failure before any material exists has an intentionally empty input.
    // Compact solid/surface rows retain their material flag or face references.
    if(const auto rollback=part->session.rollback_boundary(container_id);
            rollback&&rollback->input_body&&
            rollback->input_body->calculation_errors.contains(
                preceding_owner)) {
        const auto& input=*rollback->input_body;
        if(((!input.has_solid()||!input.kernel_shape.empty())&&
                !input.mesh.triangles.empty()&&std::ranges::any_of(input.mesh.triangle_references,
                [](const auto& face){return face.valid();}))||(!input.has_solid()&&
                input.kernel_shape.empty()&&
                input.mesh.original_references.triangle_references.empty()))return false;
    }
    const auto operations=group_solid_state_cached_operations(
        document,&part->session.calculated_boundaries());
    std::optional<std::size_t> operation_count;
    for(std::size_t index=0;index<operations.size();++index)
        if(operations[index].owner_id==preceding_owner&&
                (body_id.empty()||operations[index].body.id==body_id))
            operation_count=index+1;
    if(!operation_count)throw std::runtime_error(
        "History input operation is missing from the calculated plan");
    return materialize_part_history_boundary(
        workspace,kernel,document_id,*operation_count);
}

void calculate_body_properties(Workspace& workspace,const kernel::OcctKernel& kernel,
    const std::string& id,const document::BodyProperties& position) {
    auto* part=workspace.open_part(id);
    if(!part)throw std::invalid_argument("Body properties require an open Part.");
    auto calculated=part->session.calculated_boundaries();
    const auto inputs=document::body_properties_inputs(part->session.document(),calculated,position);
    std::map<std::string,kernel::BodyResult> analysis;
    for(const auto& input:inputs)if(!input.body->physical_properties_current) {
        auto body=*input.body;
        const auto integrate=[&]{kernel.ensure_body_properties(body);};
        if(calculation_runner)calculation_runner(integrate);else integrate();
        analysis.insert_or_assign(body.source_fingerprint,std::move(body));
    }
    if(analysis.empty())return;
    const auto update=[&](auto&& self,kernel::BodyResult& result)->bool {
        bool changed=false;
        if(const auto found=analysis.find(result.source_fingerprint);found!=analysis.end()&&!result.physical_properties_current) {
            const auto& source=found->second;
            result.volume=source.volume;result.surface_area=source.surface_area;
            result.volume_integrals=source.volume_integrals;result.surface_centroid=source.surface_centroid;
            result.physical_properties_current=true;result.solid_present=source.solid_present;changed=true;
        }
        for(auto& [body,values]:result.body_boundaries) {
            auto local=values.get();bool updated=false;
            for(auto& value:local)updated=self(self,value)||updated;
            if(updated){values=std::move(local);changed=true;}
        }
        for(auto* snapshots:{&result.body_inputs,&result.body_outputs})for(auto& [body,value]:*snapshots) {
            auto local=value.get();
            if(self(self,local)){value=std::move(local);changed=true;}
        }
        return changed;
    };
    for(auto& result:calculated)update(update,result);
    // Inspection completes physical integrals for an unchanged shape. Keep
    // authored records, dirty state and Undo history unchanged until Save.
    part->session.update_calculated_cache_only(std::move(calculated));
}

bool complete_part_physical_analysis(const kernel::OcctKernel& kernel,
    document::PartDocument& document,std::vector<kernel::BodyResult>& calculated,
    bool include_final_body) {
    if(calculated.empty())return false;
    std::map<std::string,kernel::BodyResult> analysis;
    std::vector<kernel::BodyPropertyAnalysis> completed_analysis;
    const auto request=[&](const kernel::BodyResult& source) {
        if(source.invalid_imported_geometry)return;
        if(source.physical_properties_current)return;
        if(source.source_fingerprint.empty())
            throw std::runtime_error("Deferred physical analysis has no source fingerprint");
        if(analysis.contains(source.source_fingerprint))return;
        auto body=source;kernel.ensure_body_properties(body,completed_analysis);
        analysis.emplace(body.source_fingerprint,std::move(body));
    };
    if(include_final_body)request(calculated.back());
    for(const auto& row:document.body_properties)try {
        for(const auto& input:document::body_properties_inputs(document,calculated,row))request(*input.body);
    }catch(const std::invalid_argument&) {
        // Broken records remain editable/removable and keep their established
        // error. They must not block unrelated final-body analysis.
    }
    for(auto& entry:completed_analysis)
        analysis.try_emplace(entry.properties.source_fingerprint,std::move(entry.properties));
    if(analysis.empty())return false;
    const auto update=[&](auto&& self,kernel::BodyResult& result)->bool {
        bool changed=false;
        if(const auto found=analysis.find(result.source_fingerprint);
                found!=analysis.end()&&!result.physical_properties_current) {
            const auto& source=found->second;
            result.volume=source.volume;result.surface_area=source.surface_area;
            result.volume_integrals=source.volume_integrals;
            result.surface_centroid=source.surface_centroid;
            result.physical_properties_current=true;
            result.solid_present=source.solid_present;changed=true;
        }
        for(auto& [body,values]:result.body_boundaries) {
            auto local=values.get();bool updated=false;
            for(auto& value:local)updated=self(self,value)||updated;
            if(updated){values=std::move(local);changed=true;}
        }
        for(auto* snapshots:{&result.body_inputs,&result.body_outputs})
            for(auto& [body,value]:*snapshots) {
                auto local=value.get();
                if(self(self,local)){value=std::move(local);changed=true;}
            }
        return changed;
    };
    bool changed=false;
    for(auto& result:calculated)changed=update(update,result)||changed;
    if(changed) {
        document::refresh_body_properties(document,calculated);
        static_cast<void>(apply_physical_relation_parameters(
            document,part_relation_values(document,calculated)));
    }
    return changed;
}

static void regenerate_assembly_impl(Workspace& workspace, const kernel::OcctKernel& kernel,
    const std::string& document_id, const PartCalculationPolicy& policy,const FrameRefresh& refresh_frames) {
    const auto id=document_id;
    reconcile_external_sketch_dependencies(workspace,id);
    std::set<std::string> regenerated_parts;
    std::set<std::string> visiting_parts;
    const std::function<void(const std::string&)> regenerate_part_dependencies =
        [&](const std::string& part_id) {
            if (regenerated_parts.contains(part_id)) return;
            if (!visiting_parts.insert(part_id).second) {
                throw std::runtime_error(
                    "External Sketch document dependency cycle detected");
            }
            auto* part = workspace.open_part(part_id);
            if (part == nullptr) {
                visiting_parts.erase(part_id);
                return;
            }
            std::set<std::string> sources;
            bool has_context=false;
            visit_document_sketches(part->session.document(),[&](const auto& sketch) {
                for(const auto& reference:sketch.external_references)
                    if(reference.context_assembly_document_id==id) {
                        has_context=true;
                        if(reference.source_document_id!=part_id)sources.insert(reference.source_document_id);
                    }
                return true;
            });
            bool has_external_targets=false;
            bool has_linked_sketches=false;
            for(const auto& parent:part->session.document().history)
                document::visit_linked_sketch_definitions(parent,[&](const auto& feature,auto*) {
                    const auto& source=*feature.feature.linked_sketch;
                    has_linked_sketches=has_context=true;
                    if(source.document_id!=part_id)sources.insert(source.document_id);
                });
            for(const auto& feature:part->session.document().history)if(feature.feature_kind==document::FeatureKind::Feature)
                document::visit_feature_targets(feature.feature,[&](const auto& target){
                    if(target.external_source&&target.external_source->context_assembly_id==id) {
                        has_context=has_external_targets=true;sources.insert(target.external_source->document_id);
                    }});
            bool has_external_placement=false;
            document::visit_part_placement_references(part->session.document(),[&](const auto& reference) {
                if(reference.external_source&&reference.external_source->context_assembly_id==id) {
                    has_context=has_external_placement=true;
                    sources.insert(reference.external_source->document_id);
                }
            });
            for(const auto& source:sources)regenerate_part_dependencies(source);
            if (has_context) {
                part=workspace.open_part(part_id);
                auto next=part->session.document();
                const auto previous_history=next.history;
                const auto previous_constructions = next.constructions;
                const auto previous_bodies=has_external_placement?next.body_history.bodies():std::vector<document::BodyHistory>{};
                if(has_external_placement)refresh_external_placement_references(workspace,next);
                if(has_external_targets)refresh_external_profile_targets(workspace,kernel,next);
                if(has_linked_sketches)refresh_linked_sketch_profiles(workspace,next);
                const auto& previous = part->session.calculated_boundaries();
                auto calculated = (has_external_targets||has_external_placement||has_linked_sketches)?calculate_part_with_resolved_references(kernel,next,&previous,policy):
                    calculate_part(kernel, next, &previous, policy);
                next.resolve_constructions(calculated.empty()
                    ? zima::kernel::ViewerReferenceGeometry{}
                    : calculated.back().mesh.original_references);
                const bool references_changed =
                    (next.history!=previous_history) |
                    refresh_sketch_external_references(next, calculated) |
                    workspace.refresh_context_external_references(next) |
                    refresh_context_sketch_intersections(workspace,kernel,next);
                if (references_changed) {
                    calculated = calculate_part_with_resolved_references(kernel, next, &calculated, policy);
                }
                refresh_flexibility_definitions(next,calculated);
                if (references_changed ||
                    next.flexibility != part->session.document().flexibility ||
                    next.reference_errors != part->session.document().reference_errors ||
                    (has_external_placement&&next.body_history.bodies()!=previous_bodies) ||
                    next.constructions != previous_constructions) {
                    part->session.commit(std::move(next), std::move(calculated));
                } else {
                    part->session.update_calculated_boundaries(
                        std::move(calculated));
                }
            }
            visiting_parts.erase(part_id);
            regenerated_parts.insert(part_id);
        };
    for (const auto& state : workspace.documents()) {
        const auto* part = std::get_if<zima::workspace::PartState>(&state);
        if (part != nullptr) {
            regenerate_part_dependencies(
                part->session.document().document_id);
        }
    }
    workspace.regenerate_assembly_from_open_dependencies(id);
    if (auto* regenerated = workspace.open_assembly(id)) {
        auto next = regenerated->session.document();
        refresh_linked_sketch_profiles(workspace,next);
        // A STEP composition has no Sketch references. Avoid preparing a full
        // flattened reference scene with no consumer. The visitor includes
        // embedded profiles, pattern paths and section Sketches.
        bool has_sketch=false;
        visit_document_sketches(next,[&](const auto&) {has_sketch=true;return false;});
        const bool references_changed =
            has_sketch && refresh_assembly_sketch_external_references(next);
        const auto intersection_sketches=[](const auto& document) {
            std::vector<std::string> result;
            visit_document_sketches(document,[&](const auto& sketch) {
                if(std::ranges::any_of(sketch.external_references,[](const auto& r){return sketcher::is_intersection_reference(r);}))result.push_back(sketch.serialized());
                return true;
            });return result;
        };
        const bool frames_changed=refresh_frames&&!next.frames.empty()&&refresh_frames(workspace,next);
        // Frame edits may have opened a generated Part in the staged workspace.
        // Do not retain a document vector pointer across source publication.
        if(frames_changed)regenerated=workspace.open_assembly(id);
        const bool sets_changed=component_set::regenerate(workspace,kernel,next);
        const auto before_intersections=intersection_sketches(next);
        calculate_resolved_assembly_cuts(kernel,next,false,&workspace,true);
        regenerate_welds(next);
        const bool intersections_changed=before_intersections!=intersection_sketches(next);
        if (sets_changed || frames_changed || references_changed || intersections_changed || !next.cuts.empty() || !next.welds.empty() ||
            next.renders != regenerated->session.document().renders) {
            if(std::ranges::any_of(next.cuts,[](const auto& cut){return cut.project_to_parts;}))
                commit_projected_cuts(workspace,kernel,std::move(next));
            else regenerated->session.commit(std::move(next));
        }
    }
}

void regenerate_assembly(Workspace& workspace,const kernel::OcctKernel& kernel,
    const std::string& document_id,const PartCalculationPolicy& policy) {
    regenerate_assembly(workspace,kernel,document_id,policy,{});
}

void regenerate_assembly(Workspace& workspace,const kernel::OcctKernel& kernel,
    const std::string& document_id,const PartCalculationPolicy& policy,const FrameRefresh& refresh_frames) {
    const auto id=document_id;
    const auto* current=workspace.open_assembly(id);
    if(!current)throw std::invalid_argument("Regeneration requires an open Assembly document");
    if(current->session.document().relations.empty()){
        if(!refresh_frames||current->session.document().frames.empty())
            return regenerate_assembly_impl(workspace,kernel,id,policy,{});
        auto staged=workspace;
        regenerate_assembly_impl(staged,kernel,id,policy,refresh_frames);
        workspace=std::move(staged);
        return;
    }
    if(regenerate_component_inputs(workspace,kernel,id,policy,[&](Workspace& staged,const std::string& owner) {
        regenerate_assembly_impl(staged,kernel,owner,policy,owner==id?refresh_frames:FrameRefresh{});
    }))return;
    auto staged=workspace;
    auto original=current->session;
    auto draft=original.document();
    apply_relation_dimensions(draft,assembly::physical_values(draft));
    staged.open_assembly(id)->session.commit(std::move(draft));
    regenerate_assembly_impl(staged,kernel,id,policy,refresh_frames);
    auto result=staged.open_assembly(id)->session.document();
    apply_relation_parameters(result,assembly::physical_values(result));
    auto& session=staged.open_assembly(id)->session;
    session=std::move(original);
    session.commit(std::move(result));
    workspace=std::move(staged);
}

} // namespace zima::workspace
