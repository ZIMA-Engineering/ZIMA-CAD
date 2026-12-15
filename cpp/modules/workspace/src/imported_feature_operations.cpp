#include <zima/workspace/import_face_edit.hpp>
#include <zima/kernel/import_face_edit.hpp>
#include <zima/workspace/origin_display_operations.hpp>
#include <zima/workspace/feature_reference_input.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/figure_source.hpp>
#include <algorithm>
#include <cctype>

namespace zima::workspace {
const document::HistoryContainer& imported_feature(
    const Workspace& live, const std::string& id, const std::string& container) {
    const auto* state = live.open_part(id);
    if (!state) throw ImportOperationError("unsupported_document", "Imported feature properties require an open Part.");
    const auto* value = state->session.document().find_container(container);
    if (!value) throw ImportOperationError("container_not_found", "The requested container does not exist.");
    if (value->feature_kind != document::FeatureKind::ImportedStep)
        throw ImportOperationError("wrong_feature", "This container is not an imported body.");
    return *value;
}
bool commit_imported_feature(Workspace& live, const kernel::OcctKernel& kernel,
    const std::string& id, document::HistoryContainer value) {
    if(value.combine_mode==document::CombineMode::Subtract)
        static_cast<void>(materialize_part_history_input_boundary(
            live,kernel,id,value.id));
    const auto original = imported_feature(live, id, value.id);
    if (value.feature_kind != original.feature_kind ||
        value.feature_id != original.feature_id || value.feature_parent_id != original.feature_parent_id ||
        value.container_origin != original.container_origin)
        throw ImportOperationError("identity_changed", "Editing must preserve the container identity.");
    if (value.imported_step != original.imported_step)
        throw ImportOperationError("immutable_source", "Imported geometry and its original identities cannot be changed by a property edit.");
    try { document::validate_native_metadata_text(value.name); }
    catch (const std::exception& error) { throw ImportOperationError("invalid_arguments", error.what()); }
    if (value.name.empty() || std::ranges::all_of(value.name, [](unsigned char c) { return std::isspace(c) != 0; }))
        throw ImportOperationError("invalid_arguments", "Specify a nonempty object name.");
    auto* state = live.open_part(id);
    const auto& before = state->session.document();
    if (const auto* body = before.body_owner_for_object(value.id)) {
        if (body->derived_copy) throw ImportOperationError("read_only_body", "A derived Body cannot be edited directly.");
        if (body->scope.id != before.body_history.active_body_id())
            throw ImportOperationError("inactive_body", "Activate the owning Body before editing its history.");
    }
    if (value.combine_mode == document::CombineMode::Subtract) {
        const auto boundary = state->session.rollback_boundary(value.id);
        if (!boundary || !boundary->input_body)
            throw ImportOperationError("missing_input", "Imported subtraction requires an earlier calculated body.");
    }
    if (value == original) return false;
    if(const auto changed=commit_origin_display_only(live,id,value))return *changed;
    const auto& previous = state->session.calculated_boundaries();
    constexpr std::string_view accepted_invalid_step = "Invalid STEP geometry was imported by request. Some faces may not be displayed; physical properties are unavailable.";
    const bool known_import_warning=value.combine_mode==original.combine_mode&&
        original.imported_step.allow_invalid_geometry&&!previous.empty()&&
        previous.back().invalid_imported_geometry&&previous.back().calculation_errors.contains(original.id)&&
        previous.back().calculation_errors.at(original.id)==accepted_invalid_step;
    PartCalculationPolicy policy;
    policy.reject_errors = !known_import_warning;
    policy.edited_document_id = id;
    policy.edited_history_limit = before.history_index(value.id);
    auto next = before;
    *next.find_container(value.id) = std::move(value);
    auto references = construction_reference_source_geometry(previous);
    append_reference_geometry(references, next.origin_viewer_mesh().original_references);
    append_reference_geometry(references, next.construction_viewer_mesh().original_references);
    next.resolve_constructions(references);
    // Preserve the imported-feature GUI calculation boundary and refresh.
    auto calculated = calculate_part_with_resolved_references(kernel, next, &previous, policy);
    if(known_import_warning) {
        const auto& edited=*next.find_container(original.id);
        if(!edited.placement.references.empty()&&!edited.placement.reference_valid&&
                !next.removed_reference_states.contains(edited.id))
            throw std::runtime_error("Navržené reference umístění prvku nelze vyřešit.");
        if(!calculated.empty())if(const auto error=calculated.back().calculation_errors.find(original.id);
                error!=calculated.back().calculation_errors.end()&&error->second!=accepted_invalid_step)
            throw std::runtime_error(error->second);
    }
    static_cast<void>(refresh_sketch_external_references(next, calculated));
    commit_part_document(live, id, std::move(next), std::move(calculated));
    return true;
}
bool set_imported_feature_reference(Workspace& live, const kernel::OcctKernel& kernel,
    const std::string& id, const std::string& container, std::size_t index,
    document::ConstructionReference source, bool derive_orientation) {
    static_cast<void>(imported_feature(live, id, container));
    auto value = prepare_part_feature_reference(live, id, container, index, std::move(source), derive_orientation);
    return commit_imported_feature(live, kernel, id, std::move(value));
}

bool delete_imported_faces(Workspace& live, const kernel::OcctKernel& kernel,
        const std::string& id, const std::string& container, const std::set<std::string>& keys) {
    if(keys.empty())return false;
    const auto& original=imported_feature(live,id,container);
    auto& session=live.open_part(id)->session;
    const auto& before=session.document();
    const auto* body=before.body_owner_for_object(container);
    if(document::figure::embedded(original.imported_step.source_path)||
        !body||body->scope.id!=before.body_history.active_body_id()||body->derived_copy||
        !original.placement.reference_valid||before.removed_reference_states.contains(container)||
        original.combine_mode==document::CombineMode::Subtract)
        throw ImportOperationError("unavailable_body","The imported body cannot be edited.");
    const auto& source=original.imported_step;
    const auto frozen=kernel::remove_imported_faces(
        {source.source_path,source.component_path,source.frozen_brep,{},container,source.topology},keys);
    auto next=before;
    auto& updated=next.find_container(container)->imported_step;
    updated.frozen_brep=frozen.brep;
    updated.topology=frozen.topology;
    const auto& previous=session.calculated_boundaries();
    auto calculated=calculate_part_with_resolved_references(kernel,next,&previous);
    if(calculated.empty()||calculated.back().calculation_errors.contains(container))
        throw ImportOperationError("invalid_shape","The imported body cannot be edited.");
    for(const auto& [owner,error]:calculated.back().calculation_errors) {
        if(previous.empty()||!previous.back().calculation_errors.contains(owner)||
            previous.back().calculation_errors.at(owner)!=error)
            throw ImportOperationError("broken_dependency","The imported body cannot be edited.");
    }
    commit_part_document(live,id,std::move(next),std::move(calculated));
    return true;
}

bool transform_imported_feature_to_origin(Workspace& live, const kernel::OcctKernel& kernel,
    const std::string& id, const std::string& container) {
    const auto original = imported_feature(live, id, container);
    auto* state = live.open_part(id);
    const auto& before = state->session.document();
    const auto* body = before.body_owner_for_object(container);
    if (!body || body->scope.id != before.body_history.active_body_id())
        throw ImportOperationError("inactive_body", "Activate the owning Body before editing its history.");
    if (body->derived_copy)
        throw ImportOperationError("read_only_body", "A derived Body cannot be edited directly.");
    if (!original.placement.reference_valid || before.removed_reference_states.contains(container))
        throw ImportOperationError("unresolved_placement", "Repair the imported geometry placement before transforming it to the Body origin.");
    if (original.placement == document::Placement{}) return false;
    // Resetting this Origin intentionally changes its frame. Geometry references
    // retain their exact shape and identity, but an explicit Origin consumer
    // cannot be silently retargeted to a different datum.
    std::set<std::string> origins{original.container_origin.id};
    for (const auto& child : original.container_origin.children) origins.insert(child.id);
    for (const auto& [consumer, path, owner, key] : part_history_dependency_graph(before).references)
        if (consumer != container && path.empty() && origins.contains(owner))
            throw ImportOperationError("referenced_origin", "The imported Origin is referenced. Replace those Origin references before transforming the geometry.");
    const auto& source = original.imported_step;
    if (!source.frozen_brep || source.frozen_brep->empty())
        throw ImportOperationError("missing_geometry", "The imported geometry has no stored exact shape.");
    kernel::StepRequest request{source.source_path, source.component_path,
        source.frozen_brep, {}, container, source.topology};
    request.translation = {original.placement.x, original.placement.y, original.placement.z};
    request.rotation_degrees = {original.placement.rotation_x,
        original.placement.rotation_y, original.placement.rotation_z};
    request.allow_invalid_geometry = source.allow_invalid_geometry;
    const auto frozen = kernel.freeze_step_components({request});
    auto next = before;
    auto& changed = *next.find_container(container);
    changed.imported_step.frozen_brep = frozen.front().brep;
    changed.imported_step.topology = frozen.front().topology;
    changed.placement = {};
    // This is a new explicit command, not a Properties source replacement.
    // Keep an already accepted invalid import's diagnostic, but reject new
    // failures anywhere downstream before publishing the single transaction.
    const auto& previous = state->session.calculated_boundaries();
    auto calculated = calculate_part_with_resolved_references(kernel, next, &previous);
    if (!calculated.empty()) for (const auto& [owner, error] : calculated.back().calculation_errors) {
        if (previous.empty()) throw std::runtime_error(error);
        const auto old = previous.back().calculation_errors.find(owner);
        if (old == previous.back().calculation_errors.end() || old->second != error)
            throw std::runtime_error(error);
    }
    commit_part_document(live, id, std::move(next), std::move(calculated));
    return true;
}
}
