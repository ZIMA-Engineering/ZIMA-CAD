#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include "history_cursor_calculation.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace zima::workspace {
namespace {
PartState& part(Workspace& workspace,const std::string& id) {
    auto* state=workspace.open_part(id);
    if(!state)throw BodyOperationError("unsupported_document","Body operations require an open Part.");
    return *state;
}
PartState& checked(Workspace& workspace,const BodyGraphEdit& edit) {
    auto& state=part(workspace,edit.document_id);
    if(state.session.document().body_history!=edit.original)
        throw BodyOperationError("body_history_changed","Body history changed while properties were open.");
    return state;
}
bool calculate_and_commit(Workspace& live,PartState& state,const kernel::OcctKernel& kernel,
    document::BodyHistoryGraph graph,bool exact_final_pass,
    const std::string& edited_body = {}) {
    if(graph==state.session.document().body_history)return false;
    auto next=state.session.document();next.set_body_history(std::move(graph));
    if(!edited_body.empty())
        static_cast<void>(acknowledge_retained_history_edit(next,edited_body));
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto phase_start=std::chrono::steady_clock::now();
    const auto phase=[&](const char* name) {
        const auto now=std::chrono::steady_clock::now();
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Body commit %s: %.3f ms\n",name,
            std::chrono::duration<double,std::milli>(now-phase_start).count());
        phase_start=now;
    };
    auto calculated=calculate_part_with_resolved_references(kernel,next,&state.session.calculated_boundaries(),policy);
    phase("resolved calculation");
    // Matches Body Properties: preserve exact resolved inputs (including signed
    // zero) so the next Save can reuse the calculation's fingerprints.
    if(exact_final_pass) {
        const auto operations=next.kernel_operations();
        // Reference settling already proves the final calculated fingerprint.
        // Avoid copying the complete cached packet through another kernel call
        // when the exact resolved inputs match. Group solid-state calculations
        // retain their established explicit final preparation path.
        const bool prepare_group=std::ranges::any_of(operations,[](const auto& operation) {
            return std::holds_alternative<kernel::FeatureGroupRequest>(operation.primitive);
        });
        if(prepare_group||calculated.empty()||calculated.back().source_fingerprint!=
                kernel::history_fingerprint(operations,operations.size()))
            calculated=calculate_part(kernel,next,&calculated,policy);
    }
    phase("exact fingerprint calculation");
    commit_part_document(live,state.session.document().document_id,std::move(next),std::move(calculated));phase("transaction");return true;
}
}
BodyGraphEdit prepare_body_edit(const document::PartDocument& document,const std::string& id,std::string name) {
    BodyGraphEdit edit{document.document_id,id,document.body_history,document.body_history};
    if(id.empty()) {
        const bool first=edit.pending.bodies().empty();
        edit.object_id=document::create_origin_bound_body(edit.pending,document.document_id,std::move(name));
        if(first)for(const auto& entry:document.history_order)edit.pending.insert(entry);
    } else if(!edit.pending.find(id))throw BodyOperationError("body_not_found","The requested Body does not exist.");
    return edit;
}
BodyGraphEdit prepare_body_boolean_edit(const document::PartDocument& document,const std::string& id,
    std::string name,kernel::BodyCombination operation,std::string target,std::string tool) {
    BodyGraphEdit edit{document.document_id,id,document.body_history,document.body_history};
    if(id.empty())edit.object_id=edit.pending.create_boolean(std::move(name),operation,std::move(target),std::move(tool));
    else if(!edit.pending.find_boolean(id))throw BodyOperationError("boolean_not_found","The requested Body Boolean does not exist.");
    return edit;
}
bool commit_body_edit(Workspace& workspace,const kernel::OcctKernel& kernel,
    const BodyGraphEdit& edit,document::BodyHistory value,bool active) {
    auto& state=checked(workspace,edit);
    const auto* initial=edit.pending.find(edit.object_id);
    if(!initial || value.scope.id!=edit.object_id || value.entries!=initial->entries ||
        value.cursor!=initial->cursor || value.dependencies!=initial->dependencies || value.derived_copy!=initial->derived_copy || value.scale!=initial->scale || value.link!=initial->link)
        throw BodyOperationError("body_identity_changed","Body properties cannot replace identity, contents or dependencies.");
    auto graph=edit.pending;graph.update_body(std::move(value));
    if(active)graph.activate(edit.object_id);
    else if(graph.active_body_id()==edit.object_id)graph.activate({});
    if(edit.original==edit.pending&&initial->material_override!=graph.find(edit.object_id)->material_override) {
        auto updated=*initial;updated.material_override=graph.find(edit.object_id)->material_override;
        auto metadata=edit.original;metadata.update_body(std::move(updated));
        if(metadata==graph&&state.session.document().body_properties.empty()) {
            auto next=state.session.document();next.body_history=std::move(graph);
            commit_part_document_metadata(workspace,edit.document_id,std::move(next));return true;
        }
    }
    return calculate_and_commit(workspace,state,kernel,std::move(graph),true,edit.object_id);
}
bool commit_body_boolean_edit(Workspace& workspace,const kernel::OcctKernel& kernel,
    const BodyGraphEdit& edit,document::BodyBoolean value) {
    auto& state=checked(workspace,edit);
    if(!edit.pending.find_boolean(edit.object_id) || value.id!=edit.object_id)
        throw BodyOperationError("boolean_identity_changed","Boolean properties cannot replace its identity.");
    auto graph=edit.pending;graph.update_boolean(std::move(value));graph.activate({});
    return calculate_and_commit(workspace,state,kernel,std::move(graph),false);
}
bool set_part_body_visibility(Workspace& workspace,const std::string& id,const std::string& body_id,bool visible) {
    auto& state=part(workspace,id);
    const auto* body=state.session.document().body_history.find(body_id);
    if(!body)throw BodyOperationError("body_not_found","The requested Body does not exist.");
    if(body->visible==visible)return false;
    auto next=state.session.document();auto value=*body;value.visible=visible;
    next.body_history.update_body(std::move(value));
    state.session.commit_metadata(std::move(next));return true;
}
bool activate_part_body(Workspace& workspace,const std::string& id,const std::string& body_id) {
    auto& state=part(workspace,id);
    if(state.session.document().body_history.active_body_id()==body_id)return false;
    auto next=state.session.document();next.body_history.activate(body_id);
    state.session.commit_metadata(std::move(next));return true;
}
bool set_part_body_suppressed(Workspace& workspace,const kernel::OcctKernel& kernel,
    const std::string& id,const std::string& body_id,bool suppressed) {
    auto& state=part(workspace,id);auto graph=state.session.document().body_history;
    if(suppressed&&graph.active_body_id()==body_id)
        throw BodyOperationError("active_body","An active Body cannot be suppressed.");
    if(const auto* body=graph.find(body_id)) {
        if(body->suppressed==suppressed)return false;
        const bool metadata_only=body->kind()!=document::BodyKind::Material;
        auto value=*body;value.suppressed=suppressed;graph.update_body(std::move(value));
        if(metadata_only) {
            auto next=state.session.document();next.set_body_history(std::move(graph));
            state.session.commit_metadata(std::move(next));return true;
        }
    } else if(const auto* operation=graph.find_boolean(body_id)) {
        if(operation->suppressed==suppressed)return false;
        auto value=*operation;value.suppressed=suppressed;graph.update_boolean(std::move(value));
    } else throw BodyOperationError("body_not_found","The requested Body does not exist.");
    return calculate_and_commit(workspace,state,kernel,std::move(graph),false);
}
HistoryCursorChange set_body_history_cursor(Workspace& workspace,
        const kernel::OcctKernel& kernel,const std::string& id,
        std::size_t index,const std::string& body_id) {
    auto& state=part(workspace,id);auto next=state.session.document();
    if(body_id.empty()) {
        if(next.body_history.insertion_cursor()==index && next.body_history.active_body_id().empty())return {};
        next.body_history.set_insertion_cursor(index);
        next.body_history.activate({});
    } else {
        const auto* body=next.body_history.find(body_id);
        if(!body)throw BodyOperationError("body_not_found","The requested Body does not exist.");
        if(next.body_history.active_body_id()!=body_id)
            throw BodyOperationError("inactive_body","Activate the Body before changing its history cursor.");
        if(body->cursor==index)return {};
        next.body_history.set_history_cursor(body_id,index);
    }
    if(auto retained=retained_history_cursor_calculation(state.session,next)) {
        static_cast<void>(complete_part_history_boundary(kernel,next,*retained,
            next.body_operation_count_at_history_cursor()));
        state.session.commit(std::move(next),std::move(*retained));
        return {true,true};
    }
    auto calculated=state.session.calculated_boundaries();
    bool materialized{};
    const auto operation_count=next.body_operation_count_at_history_cursor();
    if(operation_count>calculated.size()||history_cursor_calculation_document(next)) {
        PartCalculationPolicy policy;
        const auto operations=next.kernel_operations(false,true);
        if(calculated.size()<operations.size()) {
            policy.edited_document_id=next.document_id;
            policy.edited_history_limit=next.history_index(operations[calculated.size()].owner_id);
        }
        calculated=calculate_part_with_resolved_references(kernel,next,&calculated,policy);
        state.session.commit(std::move(next),std::move(calculated));
        return {true,true};
    }
    std::size_t body_operation_count{};
    if(!body_id.empty()) {
        const auto* body=next.body_history.find(body_id);
        for(std::size_t entry=0;body&&entry<index;++entry) {
            const auto& row=body->entries[entry];
            if(row.kind!=document::PartHistoryKind::Feature)continue;
            const auto* feature=next.find_container(row.id);
            if(feature&&feature->feature_kind!=document::FeatureKind::Sketch&&
                    feature->feature_kind!=document::FeatureKind::SheetProfile&&
                    !document::is_mechanics_compound(feature->feature_kind))
                ++body_operation_count;
        }
    }
    // A later Body's empty input has no local material boundary, even when
    // preceding Bodies contribute to the global operation count.
    if(operation_count&&operation_count<=calculated.size()&&
            (body_id.empty()||body_operation_count))
        materialized=complete_part_history_boundary(
            kernel,next,calculated,operation_count,
            body_id,body_operation_count);
    state.session.commit_metadata(std::move(next));
    if(materialized)state.session.update_calculated_cache_only(
        std::move(calculated));
    return {true,materialized};
}
} // namespace zima::workspace
