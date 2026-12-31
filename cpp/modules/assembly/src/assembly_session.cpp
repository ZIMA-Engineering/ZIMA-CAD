#include <zima/assembly/assembly_session.hpp>
#include "weld_dependencies.hpp"
#include <zima/assembly/file_relocation.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <type_traits>
#include <utility>

namespace zima::assembly {
namespace {
void refresh_symbol_contacts(AssemblyDocument& document) {
    if(std::ranges::none_of(document.symbol_annotations,[](const auto& value){return value.reference&&value.reference->surface_kind.has_value();}))return;
    const auto scene=document.build_scene();
    for(auto& value:document.symbol_annotations)if(value.reference&&value.reference->surface_kind) {
        const auto path=InstancePath::decode(value.reference->instance_path).occurrence_ids;
        std::string source_id=document.document_id;
        if(!path.empty()) {
            const auto* occurrence=document.find_occurrence(path.front());
            source_id=occurrence?occurrence->source_document_id:std::string{};
            const auto* children=occurrence?&occurrence->nested_snapshot:nullptr;
            for(std::size_t i=1;i<path.size();++i) {
                const OccurrenceSnapshot* found=nullptr;
                if(children)for(const auto& child:*children)if(child.occurrence_id==path[i]){found=&child;break;}
                source_id=found?found->source_document_id:std::string{};
                children=found?&found->children:nullptr;
            }
        }
        if(source_id!=value.reference->document_id){value.unresolved=true;continue;}
        static_cast<void>(symbols::refresh_surface_attachment(value,scene.original_references));
    }
}
}
void AssemblySession::rebase_native_files(std::span<const document::FileRelocation> files,
        const std::filesystem::path& owning_file) {
    document::FileRelocationEdits edits(files);
    prepare_native_file_rebase(edits, owning_file);
    edits.apply();
}
void AssemblySession::prepare_native_file_rebase(document::FileRelocationEdits& edits,
        const std::filesystem::path& owning_file) {
    const auto before = edits.edit_count();
    const auto collect = [&](AssemblyDocument& value) {
        collect_file_relocation_edits(value, edits, owning_file);
    };
    collect(current_->document);
    const auto collect_history=[&](States& states) {
        for(auto& state:states) {
            if(state.use_count()!=1)state=std::make_shared<State>(*state);
            // Deferred relocation stores writable field addresses. A later
            // session copy must not share a state exposed to that batch.
            state->externally_mutable=true;
            collect(state->document);
        }
    };
    collect_history(undo_);collect_history(redo_);
    if (edits.edit_count() != before) edits.track_generation(data_generation_);
}

void AssemblySession::advance_frame_checkpoint(const std::string& part,const std::string& before,
        const std::string& after) {
    if(before.empty()||after.empty()||before==after)return;
    const auto advance=[&](auto& state) {
        const auto matches=[&](const auto& p) {
            if(p.source_stamp!=before)return false;
            const auto* c=state->document.find_occurrence(p.occurrence);
            return c&&c->source_document_id==part;
        };
        if(std::ranges::none_of(state->document.frames,[&](const auto& frame) {
            return std::ranges::any_of(frame.positions,matches);
        }))return;
        if(state.use_count()!=1)state=std::make_shared<State>(*state);
        const auto update=[&](auto& positions) {
            for(auto& p:positions)if(matches(p))p.source_stamp=after;
        };
        for(auto& frame:state->document.frames) {
            update(frame.positions);
            if(frame.division)update(frame.division->runs);
            if(frame.route)update(frame.route->runs);
        }
        state->dependency_state_dirty=true;
    };
    advance(current_);
    for(auto& state:undo_)advance(state);
    for(auto& state:redo_)advance(state);
}

AssemblySession::AssemblySession(AssemblyDocument document)
    : current_(std::make_shared<State>(State{std::move(document),0,false})) {
    document::validate_render_scenes(current_->document.renders);
    validate_fem_studies(current_->document.fem_studies);
    current_->document.synchronize_history();
    zima::document::validate_physical_units(current_->document);
    current_->document.synchronize_dimension_identifiers();
    saved_dimension_allocations_=current_->document.dimension_identifiers.allocation_count();
    saved_sketch_views_=current_->document.sketch_views;
}
AssemblySession::States AssemblySession::copy_states(const States& states) {
    States result;result.reserve(states.size());
    for(const auto& state:states) {
        if(state->externally_mutable) {
            auto independent=std::make_shared<State>(*state);independent->externally_mutable=false;
            result.push_back(std::move(independent));
        } else result.push_back(state);
    }
    return result;
}
AssemblySession::AssemblySession(const AssemblySession& other) : AssemblySession(other,true) {}
AssemblySession AssemblySession::current_state_copy() const {return AssemblySession(*this,false);}
AssemblySession::AssemblySession(const AssemblySession& other,bool include_history)
    : data_generation_(other.data_generation_),appearance_refreshes_(other.appearance_refreshes_),source_refreshes_(other.source_refreshes_),current_(std::make_shared<State>(*other.current_)),
      undo_(include_history?copy_states(other.undo_):States{}),redo_(include_history?copy_states(other.redo_):States{}),next_revision_(other.next_revision_),
      saved_revision_(other.saved_revision_),saved_dimension_allocations_(other.saved_dimension_allocations_),
      saved_sketch_views_(other.saved_sketch_views_) {current_->externally_mutable=false;}
AssemblySession& AssemblySession::operator=(const AssemblySession& other) {
    if(this!=&other){AssemblySession copy(other);*this=std::move(copy);}return *this;
}
const AssemblyDocument& AssemblySession::document() const {return current_->document;}
std::uint64_t AssemblySession::revision() const {return current_->revision;}
bool AssemblySession::is_dirty() const {
    return current_->revision!=saved_revision_ || current_->dependency_state_dirty ||
        current_->document.sketch_views!=saved_sketch_views_ ||
        current_->document.dimension_identifiers.allocation_count()!=saved_dimension_allocations_;
}
bool AssemblySession::can_undo() const {return !undo_.empty();}
bool AssemblySession::can_redo() const {return !redo_.empty();}
void AssemblySession::replace(AssemblyDocument document) {
    document::validate_render_scenes(document.renders);
    validate_fem_studies(document.fem_studies);
    document.validate_mechanisms();
    document.synchronize_history();
    zima::document::validate_physical_units(document);
    if (std::ranges::count_if(document.components, [](const auto& value) { return is_skeleton(value); }) > 1)
        throw std::runtime_error("An Assembly can contain only one Skeleton.");
    document.synchronize_dimension_identifiers();
    auto next=std::make_shared<State>(State{std::move(document),0,false});
    auto saved_views=next->document.sketch_views;
    const auto allocations=next->document.dimension_identifiers.allocation_count();
    current_=std::move(next);undo_.clear();redo_.clear();next_revision_=1;saved_revision_=0;
    saved_dimension_allocations_=allocations;++data_generation_;
    saved_sketch_views_=std::move(saved_views);
}
void AssemblySession::commit(AssemblyDocument document) {
    detail::invalidate_detached_welds(document,&current_->document);
    document::validate_render_scenes(document.renders);
    validate_fem_studies(document.fem_studies);
    document.validate_mechanisms();
    document.synchronize_history();
    zima::document::validate_physical_units(document);
    const auto intercept=commit_interceptor;if(intercept&&intercept(document))return;
    if (std::ranges::count_if(document.components, [](const auto& value) { return is_skeleton(value); }) > 1)
        throw std::runtime_error("An Assembly can contain only one Skeleton.");
    document.dimension_identifiers.retain(current_->document.dimension_identifiers);
    document.synchronize_dimension_identifiers();
    refresh_symbol_contacts(document);
    // Validation and allocation finish before any live state changes.
    auto next=std::make_shared<State>(State{std::move(document),next_revision_,false});
    undo_.push_back(std::move(current_));current_=std::move(next);++next_revision_;
    redo_.clear();++data_generation_;
}
void AssemblySession::update_dependency_snapshots(AssemblyDocument document) {
    zima::document::validate_physical_units(document);
    if (std::ranges::count_if(document.components, [](const auto& value) { return is_skeleton(value); }) > 1)
        throw std::runtime_error("An Assembly can contain only one Skeleton.");
    document.dimension_identifiers.retain(current_->document.dimension_identifiers);
    document.synchronize_dimension_identifiers();
    refresh_symbol_contacts(document);
    static_assert(std::is_nothrow_move_assignable_v<AssemblyDocument>);
    current_->document=std::move(document);current_->dependency_state_dirty=true;++data_generation_;
}
void AssemblySession::update_source_geometry(AssemblyDocument document, bool geometry_unchanged) {
    // Display-only refresh preserves dirty/history state and does not evaluate
    // physical relations, dimensions, mates or body operations.
    static_assert(std::is_nothrow_move_assignable_v<AssemblyDocument>);
    refresh_symbol_contacts(document);
    current_->document=std::move(document);++data_generation_;
    ++source_refreshes_;
    if(geometry_unchanged)++appearance_refreshes_;
}
bool AssemblySession::step(States& from,States& to) {
    if(from.empty())return false;
    static_assert(std::is_nothrow_move_assignable_v<zima::document::DimensionIdentifiers>);
    auto identifiers=from.back()->document.dimension_identifiers;
    identifiers.retain(current_->document.dimension_identifiers);
    // Allocate an independent writable candidate before changing either stack.
    // Unshared histories still replay their original geometry allocations.
    auto next=from.back().use_count()==1?from.back():std::make_shared<State>(*from.back());
    next->document.sketch_views=current_->document.sketch_views;
    to.push_back(std::move(current_));current_=std::move(next);
    current_->document.dimension_identifiers=std::move(identifiers);from.pop_back();++data_generation_;return true;
}
bool AssemblySession::undo(){return step(undo_,redo_);}
bool AssemblySession::redo(){return step(redo_,undo_);}
void AssemblySession::remember_sketch_view(const std::string& id, document::SketchViewState view) {
    auto& views=current_->document.sketch_views;
    const auto found=views.find(id);
    if((found==views.end()&&view==document::SketchViewState{})||
        (found!=views.end()&&found->second==view))return;
    static_cast<void>(document::serialize_sketch_views({{id,view}}));
    if(view==document::SketchViewState{})views.erase(id);else views[id]=view;
    ++data_generation_;
}
void AssemblySession::update_family_evaluated(zima::document::FamilyDocument value) {
    current_->document.family=std::move(value);current_->dependency_state_dirty=true;++data_generation_;
}
void AssemblySession::mark_saved(){
    saved_sketch_views_=current_->document.sketch_views;
    saved_revision_=current_->revision;saved_dimension_allocations_=current_->document.dimension_identifiers.allocation_count();
    current_->dependency_state_dirty=false;
}
} // namespace zima::assembly
