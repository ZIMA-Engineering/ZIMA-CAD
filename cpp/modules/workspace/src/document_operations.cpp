#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/symbol_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/save_properties.hpp>
#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/frame_source_stamp.hpp>
#include <stdexcept>
#include <cctype>
#include <type_traits>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace zima::workspace {
namespace {
// In-place activation can open a leaf directly through the published
// occurrence tree. A closed intermediate Assembly must not hide that edit
// from its visible owner's dirty marker, Save or close confirmation.
template<class Visit>
bool visit_save_sources(const Workspace& live,const AssemblyState& owner,Visit visit) {
    const auto nested=[&](const auto& self,const auto& children)->bool {
        for(const auto& child:children) {
            if(!child.derived_source_id.empty() || child.pattern_group)continue;
            if(const auto* source=live.find(child.source_document_id)) {
                // Open subassemblies own their current children. Do not
                // follow an older snapshot after insertion or removal.
                const bool hidden=std::visit([](const auto& state) {
                    if constexpr(requires{state.background_import_source;})return state.background_import_source;
                    else return false;
                },*source);
                if(hidden && visit(child.source_document_id))return true;
            } else if(self(self,child.children))return true;
        }
        return false;
    };
    for(const auto& component:owner.session.document().components) {
        if(component.derived_copy || component.source_kind==assembly::ComponentSourceKind::Pattern)continue;
        if(live.find(component.source_document_id)) {
            if(visit(component.source_document_id))return true;
        } else if(nested(nested,component.nested_snapshot))return true;
    }
    return false;
}
}

struct DocumentSave::Preparation {
    std::shared_ptr<const Workspace> models;
    std::map<std::string,std::shared_ptr<const DocumentSave>> sources;
    std::map<std::string,bool> needs_save;
};

DocumentSave prepare_document_save(const Workspace& workspace,
    const std::string& requested, const std::filesystem::path& target) {
    // All children belong to this same owner-thread capture. A separate copy
    // of every open model per nested Assembly made memory grow quadratically.
    DocumentSave::Preparation plan;
    return DocumentSave::prepare(workspace,requested,target,plan);
}

DocumentSave DocumentSave::prepare(const Workspace& workspace,
    const std::string& requested, const std::filesystem::path& target,
    Preparation& plan) {
    auto& models=plan.models;
    const auto id=family_owner(workspace,requested);
    if(id!=requested) {
        const auto* parent=workspace.find(id);
        if(!parent)throw std::invalid_argument("The owning family document is not open.");
        const auto path=std::visit([](const auto& value){return value.path;},*parent);
        if(!path.empty()&&std::filesystem::absolute(path).lexically_normal()!=std::filesystem::absolute(target).lexically_normal())
            throw std::invalid_argument("A family variant must be saved in its owning file.");
    }
    const auto* state=workspace.find(id);
    if(!state)throw std::invalid_argument("Document is not open");
    if(target.empty())throw std::invalid_argument("Save path is empty");
    workspace.require_part_write(id,target);
    workspace.reserve_file(target);
    DocumentSave job;
    // The same native owner can occur in many branches. Share the immutable
    // plan, but publish its receipt to every dependent working context.
    const auto include_source=[&](const std::string& source_id,const std::filesystem::path& path) {
        auto [it,inserted]=plan.sources.try_emplace(source_id);
        if(inserted)
            it->second=std::make_shared<const DocumentSave>(prepare(workspace,source_id,path,plan));
        else if(!it->second)throw std::invalid_argument("Cyclic Assembly source dependency");
        job.sources_.push_back(it->second);
    };
    job.receipt_.id_=id;job.receipt_.target_=target;job.receipt_.kind_=state->index();
    std::visit([&](const auto& value) {
        using State=std::decay_t<decltype(value)>;
        job.receipt_.original_path_=value.path;
        job.receipt_.runtime_identity_=value.runtime_identity;
        if constexpr(std::is_same_v<State, DrawingState>) {
            job.snapshot_=value.document(); job.receipt_.revision_=value.revision();job.receipt_.generation_=value.data_generation();
        }
        else {
            job.receipt_.revision_=value.session.revision();
            job.receipt_.generation_=value.session.data_generation();
            job.receipt_.allocations_=value.session.document().dimension_identifiers.allocation_count();
            if constexpr(std::is_same_v<State, PartState>) {
                if(value.generated_revision()&&target==value.path) {
                    job.receipt_.frame_owner_=value.frame_edits->owner;
                    job.receipt_.frame_before_=value.frame_edits->disk_stamp;
                }
                if(value.symbol_definition) {
                    auto extension=target.extension().string();
                    std::ranges::transform(extension,extension.begin(),[](unsigned char c){return std::tolower(c);});
                    if(extension!=".symz")throw std::invalid_argument("A symbol document requires the symz extension");
                    job.snapshot_=DocumentSave::Part{value.session.document(),
                        value.session.calculated_boundaries(),
                        value.session.native_calculated_cache()};
                } else job.snapshot_=DocumentSave::Part{value.session.document(),
                    value.session.calculated_boundaries(),
                    value.session.native_calculated_cache()};
            }
            else job.snapshot_=value.session.document();
        }
    },*state);
    if(const auto* assembly=std::get_if<AssemblyState>(state)) {
        // The worker needs the current native model graph including edited
        // sources, but no Drawing tabs or Undo/Redo history. Use the same
        // isolated model copying path as Drawing preparation.
        if(!models)models=std::make_shared<const Workspace>(workspace.snapshot_assembly_save_sources());
        job.context_=models;
        std::set<std::string> included;
        visit_save_sources(workspace,*assembly,[&](const auto& source) {
            const auto source_id=family_owner(workspace,source);
            if(source_id==id || !included.insert(source_id).second)return false;
            const auto* state=workspace.find(source_id);
            if(!state)return false;
            auto [needed,first]=plan.needs_save.try_emplace(source_id);
            if(first)needed->second=document_needs_save(workspace,source_id);
            if(!needed->second)return false;
            const auto source_path=std::visit([](const auto& value){return value.path;},*state);
            if(source_path.empty())throw std::invalid_argument("An edited Assembly source has no native filename. Save the source model first.");
            include_source(source_id,source_path);
            return false;
        });
    }
    if(std::holds_alternative<DrawingState>(*state)) {
        if(const auto pending=workspace.drawing_edited_sources().find(id);pending!=workspace.drawing_edited_sources().end()) {
            std::set<std::string> included;
            for(const auto& source:pending->second) {
                const auto source_id=family_owner(workspace,source);
                if(!included.insert(source_id).second)continue;
                const auto* model=workspace.find(source_id);
                if(!model||std::holds_alternative<DrawingState>(*model))
                    throw std::invalid_argument("Edited Drawing source is no longer open. Save the source model first.");
                const auto source_path=std::visit([](const auto& value){return value.path;},*model);
                if(source_path.empty())throw std::invalid_argument("Edited Drawing source has no native filename. Save the source model first.");
                include_source(source_id,source_path);
            }
        }
    }
    return job;
}

std::optional<DocumentSave> prepare_document_save_if_needed(
    const Workspace& workspace,const std::string& document_id,
    const std::filesystem::path& target) {
    if(!document_needs_save(workspace,document_id))return std::nullopt;
    return prepare_document_save(workspace,document_id,target);
}

namespace {
// A hidden exchange subassembly normally has every descendant open in the
// isolated capture. Refresh only those models in its private working copy.
// Missing, closed and Family sources need the full resolver and cache context.
Workspace save_context(const Workspace& models,const std::string& id) {
    const auto* owner=models.open_assembly(id);
    if(!owner||!owner->background_import_source)return models.snapshot_assembly_save_sources();
    std::set<const DocumentState*> selected;
    const auto collect=[&](auto& self,const std::string& source)->bool {
        const auto* state=models.find(source);
        if(!state)return false;
        if(!selected.insert(state).second)return true;
        if(const auto* part=std::get_if<PartState>(state)) {
            const auto& family=part->session.document().family;
            return family.parent_id.empty()&&family.evaluated.empty();
        }
        const auto* assembly=std::get_if<AssemblyState>(state);
        if(!assembly)return false;
        const auto& doc=assembly->session.document();
        if(!doc.family.parent_id.empty()||!doc.family.evaluated.empty())return false;
        for(const auto& child:doc.components)
            if(!self(self,child.source_document_id))return false;
        return true;
    };
    if(!collect(collect,id))return models.snapshot_assembly_save_sources();
    Workspace result;
    result.part_write_error=models.part_write_error;
    result.documents().reserve(selected.size());
    // Pointers are to elements of one immutable vector, preserving model order.
    for(const auto* state:selected)result.documents().push_back(*state);
    return result;
}
}

// One publication per independent workspace, including each private worker
// context. A shared receipt must still reach every context that consumes it.
struct SavedDocument::Publication {
    Workspace& workspace;
    std::map<std::string,std::vector<DocumentState*>> families;
    std::map<const SavedDocument*,bool> source_status;

    explicit Publication(Workspace& live) : workspace(live) {
        // Completing a save only updates sessions in place. Family membership
        // does not change and no documents are inserted or removed.
        for(auto& state:workspace.documents())std::visit([&](const auto& model) {
            if constexpr(requires{model.session;}) {
                const auto& parent=model.session.document().family.parent_id;
                if(!parent.empty())families[parent].push_back(&state);
            }
        },state);
    }

    bool complete(const SavedDocument& saved);
};

SavedDocument DocumentSave::write(std::atomic_size_t* written) const {
    Writes writes;
    return write_once(writes,written);
}

SavedDocument DocumentSave::write_once(Writes& writes,std::atomic_size_t* written) const {
    const bool profiling=std::getenv("ZIMA_CPP_PROFILE_DOCUMENT_SAVE")!=nullptr;
    auto started=std::chrono::steady_clock::now(),previous=started;
    const auto phase=[&](const char* name) {
        if(!profiling)return;
        const auto now=std::chrono::steady_clock::now();
        std::fprintf(stderr,"Document Save %s %s %.3f ms total %.3f ms\n",receipt_.id_.c_str(),name,
            std::chrono::duration<double,std::milli>(now-previous).count(),
            std::chrono::duration<double,std::milli>(now-started).count());
        previous=now;
    };
    auto result=receipt_;
    // A source failure prevents publication of its dependent document.
    for(const auto& source:sources_) {
        auto [it,first]=writes.try_emplace(source.get());
        if(first)it->second=std::make_shared<const SavedDocument>(source->write_once(writes,written));
        result.sources_.push_back(it->second);
    }
    phase("edited sources");
    std::visit([&](const auto& snapshot) {
        using Snapshot=std::decay_t<decltype(snapshot)>;
        if constexpr(std::is_same_v<Snapshot, Part>) {
            auto candidate=snapshot;
            const bool changed=refresh_save_properties(candidate.document,candidate.boundaries);
            if(!result.frame_before_.empty()&&frame::source_stamp(result.target_)!=result.frame_before_)
                throw std::runtime_error("Frame source changed.");
            result.native_cache_=candidate.document.save_with_native_cache(
                receipt_.target_,candidate.boundaries,
                changed?document::NativeCalculatedCachePtr{}:
                    std::move(candidate.native_cache),{},
                document::NativeCalculatedCacheReuse::
                    UnchangedCalculatedPacket);
            if(!result.frame_before_.empty()) {
                result.frame_after_=frame::source_stamp(result.target_);
                if(result.frame_after_.empty())throw std::runtime_error("Frame source changed.");
            }
            if(changed)result.analysis_=SavedPartAnalysis{std::move(candidate.document),std::move(candidate.boundaries)};
        } else if constexpr(std::is_same_v<Snapshot,assembly::AssemblyDocument>) {
            auto context=save_context(*context_,receipt_.id_);
            phase("isolated model sources");
            SavedDocument::Publication publication(context);
            for(const auto& source:result.sources_)static_cast<void>(publication.complete(*source));
            // Reuse the ordinary current-source publication contract. This
            // shares already calculated data and preserves Assembly-owned cuts;
            // it does not calculate geometry or solve component placements.
            context.refresh_source_geometry();
            phase("current source publication");
            const auto* current=context.open_assembly(receipt_.id_);
            auto candidate=current->session.document();
            std::map<std::string,assembly::AssemblyDocument> members;
            const bool sources_changed=current->session.data_generation()!=receipt_.generation_;
            const bool changed=refresh_save_properties(candidate,context,receipt_.original_path_,&members)||sources_changed;
            phase("physical analysis");
            candidate.save(receipt_.target_);
            phase("serialization and native write");
            if(changed)result.analysis_=SavedAssemblyAnalysis{std::move(candidate),std::move(members)};
        } else snapshot.save(receipt_.target_);
    },snapshot_);
    phase("complete");
    if(written)written->fetch_add(1,std::memory_order_relaxed);
    return result;
}

bool complete_document_save(Workspace& workspace, const SavedDocument& saved) {
    return SavedDocument::Publication(workspace).complete(saved);
}

bool SavedDocument::Publication::complete(const SavedDocument& saved) {
    bool sources_current=true;
    for(const auto& source:saved.sources_) {
        auto [it,first]=source_status.try_emplace(source.get());
        if(first)it->second=complete(*source)&&!document_needs_save(workspace,source->id_);
        if(!it->second)sources_current=false;
    }
    auto* state=workspace.find(saved.id_);
    if(!state || state->index()!=saved.kind_)return false;
    return std::visit([&](auto& value) {
        if(value.path!=saved.original_path_ || value.runtime_identity!=saved.runtime_identity_)return false;
        if constexpr(std::is_same_v<std::decay_t<decltype(value)>,PartState>) {
            // Apply this also to the isolated Save context, before serializing
            // the Assembly. Never acknowledge an ordinary user edit as stock.
            if(!saved.frame_after_.empty()) {
                if(value.frame_edits&&value.frame_edits->disk_stamp==saved.frame_before_)
                    value.frame_edits->disk_stamp=saved.frame_after_;
                if(auto* owner=workspace.open_assembly(saved.frame_owner_))
                    owner->session.advance_frame_checkpoint(saved.id_,saved.frame_before_,saved.frame_after_);
            }
        }
        value.path=saved.target_;
        const auto rows=families.find(saved.id_);
        if(rows!=families.end())for(auto* member:rows->second)
            std::visit([&](auto& other){other.path=saved.target_;},*member);
        using State=std::decay_t<decltype(value)>;
        // A successful write of edited data supersedes the previous clean
        // revision even if Undo has returned to it during the write. Only a
        // matching receipt below can establish a new clean revision. A
        // repeated source in the same save may already have established it.
        if constexpr(std::is_same_v<State, DrawingState>) {
            if(sources_current&&value.revision()==saved.revision_ && value.data_generation()==saved.generation_) {
                value.mark_saved();workspace.drawing_edited_sources().erase(saved.id_);
            } else value.invalidate_superseded_revision(saved.revision_);
        } else {
            if(sources_current && value.session.revision()==saved.revision_ &&
               value.session.data_generation()==saved.generation_ &&
               value.session.document().dimension_identifiers.allocation_count()==saved.allocations_) {
                if constexpr(std::is_same_v<State,PartState>) {
                    if(const auto* analysis=std::get_if<SavedPartAnalysis>(&saved.analysis_))
                        value.session.update_save_analysis(analysis->document,analysis->boundaries);
                    value.session.update_saved_native_cache(saved.native_cache_);
                } else if(const auto* analysis=std::get_if<SavedAssemblyAnalysis>(&saved.analysis_))
                    value.session.update_dependency_snapshots(analysis->document);
                // Family edits route through their owning session. A matching
                // owner/source generation therefore also guards the authored
                // rows; merge only derived analysis into linked open tabs.
                if(rows!=families.end()&&!std::holds_alternative<std::monostate>(saved.analysis_))
                    for(auto* member:rows->second)std::visit([&](auto& child) {
                        using Child=std::decay_t<decltype(child)>;
                        if constexpr(std::is_same_v<State,Child>) {
                            const auto& current=child.session.document();
                            if(current.family.parent_id!=saved.id_)return;
                            const auto& family=value.session.document().family.evaluated;
                            const auto packet=family.find(current.family.row_id);
                            if(packet==family.end())return;
                            if constexpr(std::is_same_v<State,PartState>) {
                                std::vector<kernel::BodyResult> cache;
                                auto analyzed=document::PartDocument::from_serialized(*packet->second,&cache);
                                child.session.update_save_analysis(std::move(analyzed),std::move(cache));
                            } else {
                                const auto& analyzed=std::get<SavedAssemblyAnalysis>(saved.analysis_).family.at(current.family.row_id);
                                child.session.update_dependency_snapshots(analyzed);
                            }
                            child.session.mark_saved();
                        }
                    },*member);
                value.session.mark_saved();
                for(auto& [drawing,sources]:workspace.drawing_edited_sources())
                    std::erase_if(sources,[&](const auto& source){return family_owner(workspace,source)==saved.id_;});
            } else value.session.invalidate_superseded_revision(saved.revision_);
        }
        return true;
    },*state);
}

namespace {
bool document_needs_save_impl(const Workspace& workspace, const std::string& requested,
    std::set<std::string>& visited) {
    const auto id=family_owner(workspace,requested);
    if(!visited.insert(id).second||workspace.part_read_only(id))return false;
    const auto* state=workspace.find(id);
    if(!state)throw std::invalid_argument("Document is not open");
    if(const auto* assembly=std::get_if<AssemblyState>(state);assembly &&
        visit_save_sources(workspace,*assembly,[&](const auto& source) {
            return document_needs_save_impl(workspace,source,visited);
        }))return true;
    if(const auto pending=workspace.drawing_edited_sources().find(id);pending!=workspace.drawing_edited_sources().end()&&!pending->second.empty())return true;
    return std::visit([&](const auto& value) {
        using State=std::decay_t<decltype(value)>;
        const bool dirty=[&] {
            if constexpr(std::is_same_v<State,DrawingState>)return value.is_dirty();
            else return value.session.is_dirty();
        }();
        if(dirty || value.path.empty())return true;
        if constexpr(std::is_same_v<State,PartState>) {if(save_properties_pending(value))return true;}
        else if constexpr(std::is_same_v<State,AssemblyState>) {if(save_properties_pending(value,workspace))return true;}
        std::error_code error;
        return !std::filesystem::is_regular_file(value.path,error);
    },*state);
}
} // namespace
bool document_needs_save(const Workspace& workspace,const std::string& requested) {
    std::set<std::string> visited;
    return document_needs_save_impl(workspace,requested,visited);
}
namespace {
bool document_has_unsaved_authored_changes_impl(const Workspace& workspace,
        const std::string& requested,std::set<std::string>& visited) {
    const auto id=family_owner(workspace,requested);
    if(!visited.insert(id).second)return false;
    const auto* state=workspace.find(id);
    if(!state)throw std::invalid_argument("Document is not open");
    if(const auto* assembly=std::get_if<AssemblyState>(state);assembly &&
        visit_save_sources(workspace,*assembly,[&](const auto& source) {
            return document_has_unsaved_authored_changes_impl(workspace,source,visited);
        }))return true;
    if(const auto pending=workspace.drawing_edited_sources().find(id);
            pending!=workspace.drawing_edited_sources().end()&&!pending->second.empty())return true;
    return std::visit([](const auto& value) {
        using State=std::decay_t<decltype(value)>;
        const bool dirty=[&] {
            if constexpr(std::is_same_v<State,DrawingState>)return value.is_dirty();
            else return value.session.is_dirty();
        }();
        if(dirty||value.path.empty())return true;
        std::error_code error;
        return !std::filesystem::is_regular_file(value.path,error);
    },*state);
}
bool document_has_unsaved_authored_changes(const Workspace& workspace,
        const std::string& requested) {
    std::set<std::string> visited;
    return document_has_unsaved_authored_changes_impl(workspace,requested,visited);
}
}
CloseDocumentResult close_document(Workspace& workspace, const std::string& id,
        bool discard, const DocumentRelease& release) {
    if(!workspace.find(id))return CloseDocumentResult::NotOpen;
    if(family_owner(workspace,id)!=id)return workspace.remove(id,release)?CloseDocumentResult::Closed:CloseDocumentResult::NotOpen;
    // Current source packets and deferred physical analysis are derived data.
    // They make an explicit Save useful, but closing an otherwise unchanged
    // document must not report that display refresh as an authored edit.
    if(!discard && document_has_unsaved_authored_changes(workspace,id))
        return CloseDocumentResult::UnsavedChanges;
    std::vector<std::string> members;
    for(const auto& state:workspace.documents())std::visit([&](const auto& value){
        if constexpr(requires{value.session;})if(value.session.document().family.parent_id==id)members.push_back(value.session.document().document_id);
        if constexpr(std::is_same_v<std::decay_t<decltype(value)>,PartState>) {
            if(value.background_import_source&&value.generated_revision()&&value.frame_edits->owner==id)
                members.push_back(value.session.document().document_id);
        }
    },state);
    for(const auto& member:members)static_cast<void>(workspace.remove(member,release));
    workspace.drawing_edited_sources().erase(id);
    return workspace.remove(id,release)?CloseDocumentResult::Closed:CloseDocumentResult::NotOpen;
}

bool can_step_document_history(const Workspace& workspace,
    const std::string& requested, HistoryDirection direction) {
    const auto id=family_owner(workspace,requested);
    const bool redo=direction==HistoryDirection::Redo;
    if(const auto grouped=can_step_source_appearance(workspace,id,redo))return *grouped;
    if(const auto* part=workspace.open_part(id))return redo?part->session.can_redo():part->session.can_undo();
    if(const auto* assembly=workspace.open_assembly(id))return redo?assembly->session.can_redo():assembly->session.can_undo();
    if(const auto* drawing=workspace.open_drawing(id))return redo?drawing->can_redo():drawing->can_undo();
    return false;
}

bool step_document_history(Workspace& workspace,
    const std::string& requested, HistoryDirection direction) {
    const auto id=family_owner(workspace,requested);
    const bool redo=direction==HistoryDirection::Redo;
    if(const auto grouped=step_source_appearance(workspace,id,redo))return *grouped;
    if(workspace.open_part(id)){const auto changed=step_part_document_history(workspace,id,redo);if(changed)restore_family_tabs(workspace,id);return changed;}
    if(workspace.open_assembly(id)){const auto changed=step_assembly_document_history(workspace,id,redo);if(changed)restore_family_tabs(workspace,id);return changed;}
    if(auto* drawing=workspace.open_drawing(id))return redo?drawing->redo():drawing->undo();
    return false;
}
} // namespace zima::workspace
