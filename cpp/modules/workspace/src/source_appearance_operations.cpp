#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <algorithm>

namespace zima::workspace {
namespace {
using History=AssemblyState::SourceAppearanceHistory;
[[noreturn]] void stale() {throw AppearanceError("stale_edit","The appearance changed while its properties were open.");}
// Source edits and component Relations share the same multi-document
// history boundary. A subassembly participates with its own native session.
bool matches(const Workspace& live,const History::Source& source,bool redo) {
    const auto test=[&](const auto* state) {
        return state&&state->runtime_identity==source.identity&&
            state->session.revision()==(redo?source.before:source.after)&&
            state->session.history_revision(redo)==(redo?source.after:source.before);
    };
    return test(live.open_part(source.id))||test(live.open_assembly(source.id));
}
std::pair<const AssemblyState*,const History*> history(const Workspace& live,const std::string& id,bool redo) {
    for(const auto& state:live.documents())if(const auto* owner=std::get_if<AssemblyState>(&state))
        for(const auto& item:owner->source_appearance_history) {
            if(owner->session.document().document_id==id&&owner->session.revision()==(redo?item.before:item.after)&&
                    owner->session.history_revision(redo)==(redo?item.after:item.before))return {owner,&item};
            for(const auto& source:item.sources)
                if(source.id==id&&matches(live,source,redo))return {owner,&item};
        }
    return {};
}
bool current(const Workspace& live,const AssemblyState& owner,const History& item,bool redo) {
    if(owner.session.revision()!=(redo?item.before:item.after)||owner.session.history_revision(redo)!=(redo?item.after:item.before))return false;
    for(const auto& source:item.sources) {
        if(!matches(live,source,redo)||live.part_read_only(source.id))return false;
    }
    return true;
}
void publish(PartState& target,document::DocumentSession next) {
    const bool reusable=target.source_geometry&&target.source_generation==target.session.data_generation()&&
        target.session.calculated_boundaries().data()==next.calculated_boundaries().data();
    auto geometry_commit=std::move(target.session.commit_interceptor);
    auto metadata_commit=std::move(target.session.metadata_commit_interceptor);
    target.session=std::move(next);
    target.session.commit_interceptor=std::move(geometry_commit);
    target.session.metadata_commit_interceptor=std::move(metadata_commit);
    if(reusable)target.source_generation=target.session.data_generation();
}
}
SourceAppearanceEdit prepare_source_appearance_edit(Workspace& live,const std::string& top,
        const std::vector<assembly::InstancePath>& paths) {
    SourceAppearanceEdit result;result.assembly_id=live.active_document_id();
    const auto* owner=live.open_assembly(result.assembly_id);
    if(!owner)throw AppearanceError("unsupported_document","Appearance requires an open Part or an owned Part occurrence.");
    result.revision=owner->session.revision();result.identity=owner->runtime_identity;
    std::set<std::string> ids;
    for(const auto& path:paths) {
        const auto address=live.resolve_occurrence(top,path);
        if(!address||address->owner_assembly_document_id!=result.assembly_id||address->source_kind!=assembly::ComponentSourceKind::Part)
            throw AppearanceError("unsupported_context","Select a Part in its immediate owning Assembly.");
        const auto source=open_component_source(live,top,path);
        if(ids.insert(source.document_id).second)
            result.sources.push_back(prepare_appearance_edit(live,source.document_id,{},std::string{}));
    }
    return result;
}
bool commit_source_appearance(Workspace& live,const SourceAppearanceEdit& edit,const kernel::SurfaceStyle& style) {
    const auto* owner=std::as_const(live).open_assembly(edit.assembly_id);
    if(live.active_document_id()!=edit.assembly_id||!owner||owner->runtime_identity!=edit.identity||owner->session.revision()!=edit.revision)stale();
    kernel::Appearance check;check.body=style;document::validate_appearance(check);
    std::set<std::string> owners,changed;
    for(const auto& source:edit.sources) {
        const auto* part=std::as_const(live).open_part(source.document_id);
        if(!part||part->runtime_identity!=source.runtime_identity||part->session.revision()!=source.revision||part_appearance(part->session.document())!=source.initial)stale();
        auto value=source.initial;value.body=style;value.bodies.clear();value.groups.clear();
        if(value!=source.initial){owners.insert(family_owner(live,source.document_id));changed.insert(source.document_id);}
    }
    if(changed.empty())return false;
    // Stage only affected source families. The displayed Assembly and unrelated
    // source geometry are not copied or calculated for this metadata command.
    Workspace staged;
    for(const auto& state:live.documents())if(const auto* part=std::get_if<PartState>(&state)) {
        const auto& id=part->session.document().document_id;
        if(!owners.contains(family_owner(live,id)))continue;
        staged.add_part(part->session.document(),part->session.calculated_boundaries(),part->path);
        staged.open_part(id)->session=part->session;
    }
    std::set<std::string> applied;
    for(const auto& id:changed)if(applied.insert(family_owner(staged,id)).second) {
        auto* part=staged.open_part(id);auto next=part->session.document();
        next.appearance=part_appearance(next);next.appearance.body=style;next.appearance.bodies.clear();next.appearance.groups.clear();
        next.body_color=style.color;next.face_colors.clear();part->session.commit_metadata(std::move(next));
    }
    const auto marker_id=family_owner(live,edit.assembly_id);
    auto* marker=live.open_assembly(marker_id);auto prepared=marker->session;
    History entry;entry.before=prepared.revision();prepared.commit(prepared.document());entry.after=prepared.revision();
    for(const auto& state:staged.documents())if(const auto* part=std::get_if<PartState>(&state)) {
        const auto& id=part->session.document().document_id;const auto* original=std::as_const(live).open_part(id);
        if(part->session.revision()!=original->session.revision())entry.sources.push_back({id,original->runtime_identity,original->session.revision(),part->session.revision()});
    }
    marker->source_appearance_history.reserve(marker->source_appearance_history.size()+1);
    // All potentially failing preparation precedes publication.
    // Workspace lookup visits document identities. Do not look up another
    // source after moving a session out of that Workspace: its moved-from
    // document no longer owns an identity. Prepare every session first.
    std::vector<std::pair<std::string,document::DocumentSession>> publication;
    publication.reserve(entry.sources.size());
    for(const auto& source:entry.sources)
        publication.emplace_back(source.id,staged.open_part(source.id)->session);
    for(auto& [id,session]:publication)publish(*live.open_part(id),std::move(session));
    marker=live.open_assembly(marker_id);marker->session=std::move(prepared);marker->source_appearance_history.push_back(std::move(entry));
    return true;
}
std::optional<bool> can_step_source_appearance(const Workspace& live,const std::string& id,bool redo) {
    const auto [owner,item]=history(live,id,redo);if(!item)return {};
    return current(live,*owner,*item,redo);
}
std::optional<bool> step_source_appearance(Workspace& live,const std::string& id,bool redo) {
    const auto [owner,item]=history(live,id,redo);if(!item)return {};
    if(!current(live,*owner,*item,redo))return false;
    const auto owner_id=owner->session.document().document_id;
    auto next_owner=owner->session;if(redo)next_owner.redo();else next_owner.undo();
    std::vector<std::pair<std::string,document::DocumentSession>> sources;
    std::vector<std::pair<std::string,assembly::AssemblySession>> assemblies;
    for(const auto& source:item->sources) {
        if(const auto* part=std::as_const(live).open_part(source.id)) {
            auto next=part->session;if(redo)next.redo();else next.undo();
            sources.emplace_back(source.id,std::move(next));
        } else {
            auto next=std::as_const(live).open_assembly(source.id)->session;
            if(redo)next.redo();else next.undo();
            assemblies.emplace_back(source.id,std::move(next));
        }
    }
    for(auto& [source,next]:assemblies)live.open_assembly(source)->session=std::move(next);
    for(auto& [source,next]:sources)publish(*live.open_part(source),std::move(next));
    live.open_assembly(owner_id)->session=std::move(next_owner);return true;
}
}
