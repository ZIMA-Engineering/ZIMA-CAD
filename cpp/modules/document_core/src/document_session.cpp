#include <zima/document/weldment_source.hpp>
#include <zima/document/document_session.hpp>
#include "part_history.hpp"
#include <zima/document/placement_reference_visit.hpp>
#include <zima/document/linked_sketch_visit.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>
#include <zima/kernel/sheet_material.hpp>

#include <algorithm>
#include <iterator>
#include <unordered_set>
#include <utility>
#include <type_traits>

namespace zima::document {
namespace {
void publish_profile_axes(zima::kernel::ViewerMesh& mesh) {
    // Calculated intermediate boundaries may retain these axes only in the
    // persisted reference packet. Publish that exact geometry without OCCT.
    const auto replaced=[&](const auto& reference) {
        return std::ranges::any_of(mesh.triangle_references,[&](const auto& face) {
            return face.display_owner_id==reference.owner_id &&
                face.instance_path==reference.instance_path &&
                (zima::kernel::solid_state_parent(face.semantic_key).has_value()||
                    face.semantic_key.starts_with("sheet-state:"));
        });
    };
    for (const auto& axis : mesh.original_references.axes) {
        // Form axes follow the calculated material state. Their persisted
        // creation frame must not resurrect a hidden unfolded datum.
        if (zima::kernel::sheet_material::is_form_centroid_axis(axis.reference)) continue;
        if (axis.reference.semantic_key != "axis:primary" &&
            !axis.reference.semantic_key.starts_with("axis:profile:") &&
            !axis.reference.semantic_key.starts_with("centerline:from:")) continue;
        if (replaced(axis.reference)) continue;
        if (std::ranges::none_of(mesh.axes,[&](const auto& visible) {
            return visible.reference==axis.reference;
        })) mesh.axes.push_back(axis);
    }
    // Sweep axes can be stored as exact reference strokes rather than ViewerAxis
    // records. Rollback must expose those same strokes from its input boundary.
    // Never resurrect the creation frame of a later material-state result.
    for(const auto& edge:mesh.original_references.edges) {
        const auto& key=edge.reference.semantic_key;
        if(key!="axis:primary"&&!key.starts_with("axis:profile:")&&
            !key.starts_with("centerline:from:"))continue;
        if(replaced(edge.reference))continue;
        if(std::ranges::none_of(mesh.edges,[&](const auto& visible){return visible.reference==edge.reference;}))
            mesh.edges.push_back(edge);
    }
    for(const auto& point:mesh.original_references.points) {
        if(!point.reference.semantic_key.starts_with("profile:path-point:")||replaced(point.reference))continue;
        if(std::ranges::none_of(mesh.points,[&](const auto& visible){return visible.reference==point.reference;}))
            mesh.points.push_back(point);
    }
}
void refresh_symbol_contacts(PartDocument& document,const std::vector<kernel::BodyResult>& boundaries) {
    if(std::ranges::none_of(document.symbol_annotations,[](const auto& value){return value.reference&&value.reference->surface_kind.has_value();}))return;
    const kernel::ViewerReferenceGeometry empty;
    const auto& geometry=boundaries.empty()?empty:boundaries.back().mesh.original_references;
    for(auto& value:document.symbol_annotations)if(value.reference&&value.reference->surface_kind) {
        if(value.reference->document_id!=document.document_id) { value.unresolved=true;continue; }
        static_cast<void>(symbols::refresh_surface_attachment(value,geometry));
    }
}

void retain_shaft_reference_geometry(PartDocument& document,
        const std::vector<zima::kernel::BodyResult>& boundaries) {
    if (boundaries.empty()) return;
    for (auto& feature : document.history) {
        if (feature.feature_kind!=FeatureKind::ShaftThread) continue;
        const auto snapshot=std::ranges::find_if(boundaries,[&](const auto& body) {
            return body.shaft_thread_owner==feature.id;
        });
        auto& p=feature.shaft_thread;
        const std::array<zima::kernel::FaceReference*,4> refs{
            &p.cylinder,&p.start,p.chamfer ? &*p.chamfer : nullptr,p.end ? &*p.end : nullptr};
        for (std::size_t i=0;i<refs.size();++i) {
            if (!refs[i]) continue;
            if (snapshot!=boundaries.end() && snapshot->shaft_thread_references[i]==*refs[i] &&
                snapshot->shaft_thread_references[i].surface) {
                refs[i]->surface=snapshot->shaft_thread_references[i].surface;
            } else {
                const auto& geometry=boundaries.back().mesh.original_references;
                const auto source=std::ranges::find_if(geometry.triangle_references,[&](const auto& ref) {
                    return ref==*refs[i] && ref.surface;
                });
                if (source!=geometry.triangle_references.end()) refs[i]->surface=source->surface;
            }
        }
    }
}

zima::kernel::ViewerReferenceGeometry references_for_owners(
    const zima::kernel::ViewerReferenceGeometry& source,
    const std::unordered_set<std::string>& owners) {
    zima::kernel::ViewerReferenceGeometry result;
    for (std::size_t triangle = 0;
         triangle < source.triangle_references.size(); ++triangle) {
        const auto& reference = source.triangle_references[triangle];
        if (!owners.contains(reference.owner_id)) continue;
        const auto offset = static_cast<std::uint32_t>(result.vertices.size());
        for (int corner = 0; corner < 3; ++corner) {
            result.vertices.push_back(source.vertices.at(
                source.triangles.at(triangle * 3 + corner)));
            result.triangles.push_back(offset + corner);
        }
        result.triangle_references.push_back(reference);
    }
    std::ranges::copy_if(source.edges, std::back_inserter(result.edges),
        [&](const auto& value) { return owners.contains(value.reference.owner_id); });
    std::ranges::copy_if(source.points, std::back_inserter(result.points),
        [&](const auto& value) { return owners.contains(value.reference.owner_id); });
    std::ranges::copy_if(source.axes, std::back_inserter(result.axes),
        [&](const auto& value) { return owners.contains(value.reference.owner_id); });
    return result;
}

}  // namespace

void DocumentSession::rebase_native_files(std::span<const FileRelocation> files) {
    FileRelocationEdits edits(files);
    prepare_native_file_rebase(edits);
    edits.apply();
}
void DocumentSession::prepare_native_file_rebase(FileRelocationEdits& edits) {
    const auto before = edits.edit_count();
    const auto collect=[&](PartDocument& doc) {
        edits.document_name(doc.document_id,doc.name);
        doc.body_history.prepare_link_file_rebase(edits);
        for(auto& feature:doc.history)if(const auto& stock=feature.imported_step.weldment)
            edits.source_path_utf8(stock->document_id,feature.imported_step.source_path);
        placement_reference_visit_detail::definitions(doc,[&](auto& reference) {
            if(reference.external_source)edits.source_reference(reference.external_source->document_id,
                reference.external_source->source_file,{});
        });
        for(auto& feature:doc.history)if(feature.feature_kind==FeatureKind::Feature)
            visit_feature_targets(feature.feature,[&](auto& target){if(target.external_source) {
                auto& source=*target.external_source;edits.source_reference(source.document_id,source.source_file,{});
            }});
        for(auto& feature:doc.history)visit_linked_sketch_definitions(feature,[&](auto& owner,auto*) {
            auto& source=*owner.feature.linked_sketch;
            if(source.document_id!=doc.document_id)edits.source_reference(source.document_id,source.source_file,{});
        });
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

DocumentSession::DocumentSession(
    PartDocument document,
    std::vector<zima::kernel::BodyResult> calculated_boundaries,
    NativeCalculatedCachePtr native_cache)
    : current_(std::make_shared<State>(State{std::move(document),
          std::make_shared<const std::vector<zima::kernel::BodyResult>>(
              std::move(calculated_boundaries)),std::move(native_cache),0,false})) {
    validate_physical_units(current_->document);
    validate_flexibility_definitions(current_->document.flexibility);
    refresh_body_properties(current_->document,*current_->calculated_boundaries);
    retain_shaft_reference_geometry(current_->document,*current_->calculated_boundaries);
    current_->document.synchronize_dimension_identifiers();
    saved_dimension_allocations_ = current_->document.dimension_identifiers.allocation_count();
    saved_sketch_views_ = current_->document.sketch_views;
}

DocumentSession::States DocumentSession::copy_states(const States& states) {
    States result;result.reserve(states.size());
    for(const auto& state:states) {
        if(state->externally_mutable) {
            auto independent=std::make_shared<State>(*state);independent->externally_mutable=false;
            result.push_back(std::move(independent));
        } else result.push_back(state);
    }
    return result;
}
DocumentSession::DocumentSession(const DocumentSession& other) : DocumentSession(other,true) {}
DocumentSession DocumentSession::current_state_copy() const {return DocumentSession(*this,false);}
DocumentSession DocumentSession::workspace_copy() const {
    DocumentSession result(*this,true);
    result.current_->calculated_boundaries =
        std::make_shared<const std::vector<zima::kernel::BodyResult>>(
            *current_->calculated_boundaries);
    return result;
}
DocumentSession::DocumentSession(const DocumentSession& other,bool include_history)
    : data_generation_(other.data_generation_), current_(std::make_shared<State>(*other.current_)),
      undo_(include_history?copy_states(other.undo_):States{}), redo_(include_history?copy_states(other.redo_):States{}),
      next_revision_(other.next_revision_), saved_revision_(other.saved_revision_),
      saved_dimension_allocations_(other.saved_dimension_allocations_),
      saved_sketch_views_(other.saved_sketch_views_) {current_->externally_mutable=false;}
DocumentSession& DocumentSession::operator=(const DocumentSession& other) {
    if(this!=&other){DocumentSession copy(other);*this=std::move(copy);}
    return *this;
}

const PartDocument& DocumentSession::document() const { return current_->document; }
std::uint64_t DocumentSession::revision() const { return current_->revision; }
bool DocumentSession::is_dirty() const {
    return current_->revision != saved_revision_ || current_->calculated_state_dirty ||
        current_->document.sketch_views != saved_sketch_views_ ||
        current_->document.dimension_identifiers.allocation_count() != saved_dimension_allocations_;
}
bool DocumentSession::can_undo() const { return !undo_.empty(); }
bool DocumentSession::can_redo() const { return !redo_.empty(); }
const std::vector<zima::kernel::BodyResult>&
DocumentSession::calculated_boundaries() const {
    return *current_->calculated_boundaries;
}

std::optional<zima::kernel::BodyResult> DocumentSession::calculated_boundary(
    const std::size_t operation_count) const {
    if (operation_count == 0 ||
        current_->calculated_boundaries->size() < operation_count) {
        return std::nullopt;
    }
    auto result = (*current_->calculated_boundaries)[operation_count - 1];
    const auto operations = current_->document.kernel_operations();
    std::unordered_set<std::string> owners;
    for (std::size_t operation = 0;
         operation < operation_count && operation < operations.size();
         ++operation) {
        if (!operations[operation].suppressed) {
            owners.insert(operations[operation].owner_id);
        }
    }
    result.mesh.original_references = references_for_owners(
        current_->calculated_boundaries->back().mesh.original_references, owners);
    publish_profile_axes(result.mesh);
    return result;
}

zima::kernel::ViewerMesh DocumentSession::body_context_mesh(const BodyHistoryGraph* context) const {
    zima::kernel::ViewerMesh result;
    if (current_->calculated_boundaries->empty()) return result;
    const auto& document = current_->document;
    const auto& graph = context ? *context : document.body_history;
    const auto& outputs = current_->calculated_boundaries->back().body_outputs;
    for (const auto& id : graph.visible_context()) {
        zima::kernel::ViewerMesh mesh;
        if (id == graph.active_body_id()) {
            const auto& body = *graph.find(id);
            std::size_t count{};
            for (std::size_t index = 0; index < body.cursor; ++index) {
                const auto& entry = body.entries[index];
                const auto* feature = entry.kind == PartHistoryKind::Feature ? document.find_container(entry.id) : nullptr;
                if (publishes_body_operation(feature)) ++count;
            }
            auto local = calculated_body_boundary(id, count);
            if (!local) continue;
            mesh = document.place_body_mesh(std::move(local->mesh), id);
        } else {
            const auto found = outputs.find(id);
            if (found == outputs.end()) continue;
            mesh = found->second->mesh;
        }
        // This mesh is a disposable local copy, never a cached body output.
        // Transfer its arrays into the context instead of copying every
        // reference/edge again. Later bodies keep the same order and offsets.
        const auto append = [](auto& target, auto& source) {
            if (target.empty()) target = std::move(source);
            else target.insert(target.end(), std::make_move_iterator(source.begin()),
                std::make_move_iterator(source.end()));
        };
        const auto offset = static_cast<std::uint32_t>(result.vertices.size());
        append(result.vertices, mesh.vertices);
        for (const auto index : mesh.triangles) result.triangles.push_back(offset + index);
        append(result.triangle_references, mesh.triangle_references);
        append(result.edges, mesh.edges); append(result.points, mesh.points); append(result.axes, mesh.axes);
        append(result.dimensions, mesh.dimensions); append(result.constraint_markers, mesh.constraint_markers);
        append(result.images, mesh.images);
        auto& refs = result.original_references;
        const auto ref_offset = static_cast<std::uint32_t>(refs.vertices.size());
        append(refs.vertices, mesh.original_references.vertices);
        for (const auto index : mesh.original_references.triangles) refs.triangles.push_back(ref_offset + index);
        append(refs.triangle_references, mesh.original_references.triangle_references);
        append(refs.edges, mesh.original_references.edges); append(refs.points, mesh.original_references.points);
        append(refs.axes, mesh.original_references.axes);
    }
    return result;
}

std::optional<BooleanEditInputs> DocumentSession::boolean_edit_inputs(const std::string& id) const {
    const auto* operation = current_->document.body_history.find_boolean(id);
    if (!operation || current_->calculated_boundaries->empty()) return std::nullopt;
    const auto& outputs = current_->calculated_boundaries->back().body_outputs;
    const auto target = outputs.find(operation->target_id);
    const auto tool = outputs.find(operation->tool_id);
    if (target == outputs.end() || tool == outputs.end()) return std::nullopt;
    return BooleanEditInputs{operation->target_id, operation->tool_id, target->second, tool->second};
}

std::optional<zima::kernel::BodyResult> DocumentSession::calculated_body_boundary(
    const std::string& body_id, const std::size_t operation_count) const {
    if (operation_count == 0 || current_->calculated_boundaries->empty()) return std::nullopt;
    const auto& caches = current_->calculated_boundaries->back().body_boundaries;
    const auto found = caches.find(body_id);
    if (found == caches.end() || found->second.size() < operation_count) return std::nullopt;
    auto result = found->second[operation_count - 1];
    std::unordered_set<std::string> owners;
    std::size_t count{};
    const auto* body = current_->document.body_history.find(body_id);
    if (!body) return std::nullopt;
    for (const auto& entry : body->entries) {
        if (entry.kind != PartHistoryKind::Feature) continue;
        const auto* feature = current_->document.find_container(entry.id);
        if (!publishes_body_operation(feature)) continue;
        if (count++ == operation_count) break;
        if (!feature->suppressed) owners.insert(feature->id);
    }
    result.mesh.original_references = references_for_owners(
        found->second.back().mesh.original_references, owners);
    publish_profile_axes(result.mesh);
    return result;
}

std::optional<HistoryRollbackBoundary> DocumentSession::rollback_boundary(
    const std::string& container_id) const {
    const auto index = current_->document.history_index(container_id);
    if (!index) return std::nullopt;
    if (!current_->document.body_history.bodies().empty()) {
        const auto boundary = current_->document.body_history.rollback_before(container_id);
        const auto* body = current_->document.body_history.find(boundary.body_id);
        std::size_t operations{};
        for (std::size_t entry = 0; entry < boundary.entry_count; ++entry) {
            if (body->entries[entry].kind != PartHistoryKind::Feature) continue;
            const auto* container = current_->document.find_container(body->entries[entry].id);
            if (publishes_body_operation(container)) ++operations;
        }
        return HistoryRollbackBoundary{*index, calculated_body_boundary(boundary.body_id, operations)};
    }
    // Sketch containers occupy real history positions but do not produce an
    // OCCT boundary.  The input boundary index therefore counts only body
    // operations preceding the edited container, while history_index keeps
    // the actual Tree/history position used to suppress downstream items.
    std::size_t calculated_before{};
    if (current_->document.history_order.empty()) {
        for (std::size_t history_index = 0; history_index < *index;
             ++history_index) {
            if (publishes_body_operation(
                    &current_->document.history[history_index])) {
                ++calculated_before;
            }
        }
    } else {
        const auto ordered = std::find_if(
            current_->document.history_order.begin(),
            current_->document.history_order.end(), [&](const auto& entry) {
                return entry.kind == PartHistoryKind::Feature &&
                    entry.id == container_id;
            });
        if (ordered == current_->document.history_order.end()) {
            return std::nullopt;
        }
        for (auto entry = current_->document.history_order.begin();
             entry != ordered; ++entry) {
            if (entry->kind != PartHistoryKind::Feature) continue;
            const auto* container =
                current_->document.find_container(entry->id);
            if (publishes_body_operation(container)) {
                ++calculated_before;
            }
        }
    }
    if (current_->calculated_boundaries->size() < calculated_before) {
        return std::nullopt;
    }
    HistoryRollbackBoundary result{*index, std::nullopt};
    if (calculated_before > 0) {
        result.input_body = calculated_boundary(calculated_before);
    }
    return result;
}

void DocumentSession::replace(
    PartDocument document,
    std::vector<zima::kernel::BodyResult> calculated_boundaries) {
    validate_physical_units(document);
    validate_flexibility_definitions(document.flexibility);
    refresh_body_properties(document,calculated_boundaries);
    retain_shaft_reference_geometry(document,calculated_boundaries);
    document.synchronize_dimension_identifiers();
    const auto allocations=document.dimension_identifiers.allocation_count();
    auto saved_views=document.sketch_views;
    auto next=std::make_shared<State>(State{std::move(document),
        std::make_shared<const std::vector<zima::kernel::BodyResult>>(
            std::move(calculated_boundaries)),{},0,false});
    current_=std::move(next);
    undo_.clear();
    redo_.clear();
    next_revision_ = 1;
    saved_revision_ = 0;
    saved_dimension_allocations_ = allocations;
    saved_sketch_views_ = std::move(saved_views);
    ++data_generation_;
}

void DocumentSession::commit(
    PartDocument document,
    std::vector<zima::kernel::BodyResult> calculated_boundaries) {
    validate_physical_units(document);
    validate_flexibility_definitions(document.flexibility);
    const auto intercept=commit_interceptor;
    if(intercept&&intercept(document,calculated_boundaries))return;
    static_assert(std::is_nothrow_move_assignable_v<PartDocument>);
    refresh_body_properties(document,calculated_boundaries);
    retain_shaft_reference_geometry(document,calculated_boundaries);
    document.dimension_identifiers.retain(current_->document.dimension_identifiers);
    refresh_symbol_contacts(document,calculated_boundaries);
    document.synchronize_dimension_identifiers();
    // Finish validation and allocation before publishing either document or
    // history. Consumers must never observe a rejected edit as a new generation.
    auto next=std::make_shared<State>(State{std::move(document),
        std::make_shared<const std::vector<zima::kernel::BodyResult>>(
            std::move(calculated_boundaries)),{},next_revision_,false});
    undo_.push_back(std::move(current_));
    current_=std::move(next);
    ++next_revision_;
    redo_.clear();
    ++data_generation_;
}

void DocumentSession::commit_metadata(PartDocument document) {
    validate_physical_units(document);
    validate_flexibility_definitions(document.flexibility);
    const auto intercept=metadata_commit_interceptor;
    if(intercept&&intercept(document))return;
    const auto& calculated=*current_->calculated_boundaries;
    static_assert(std::is_nothrow_move_assignable_v<PartDocument>);
    refresh_body_properties(document,calculated);
    retain_shaft_reference_geometry(document,calculated);
    document.dimension_identifiers.retain(current_->document.dimension_identifiers);
    refresh_symbol_contacts(document,calculated);
    document.synchronize_dimension_identifiers();
    auto next=std::make_shared<State>(State{std::move(document),
        current_->calculated_boundaries,current_->native_cache,
        next_revision_,false});
    undo_.push_back(std::move(current_));
    current_=std::move(next);
    ++next_revision_;
    redo_.clear();
    ++data_generation_;
}

void DocumentSession::update_calculated_boundaries(
    std::vector<zima::kernel::BodyResult> calculated_boundaries) {
    // Publish cached body metadata without evaluating the authored relation source.
    auto document=current_->document;
    refresh_body_properties(document,calculated_boundaries);
    retain_shaft_reference_geometry(document,calculated_boundaries);
    refresh_symbol_contacts(document,calculated_boundaries);
    current_->document=std::move(document);
    current_->calculated_boundaries =
        std::make_shared<const std::vector<zima::kernel::BodyResult>>(
            std::move(calculated_boundaries));
    current_->native_cache.reset();
    current_->calculated_state_dirty = true;
    ++data_generation_;
}

void DocumentSession::update_calculated_cache_only(
        std::vector<zima::kernel::BodyResult> calculated_boundaries) {
    current_->calculated_boundaries =
        std::make_shared<const std::vector<zima::kernel::BodyResult>>(
            std::move(calculated_boundaries));
    current_->native_cache.reset();
    // This path completes a disposable intermediate viewer/rollback cache.
    // Authored data, derived document metadata and final geometry are proven
    // unchanged, so opening and cancelling Properties must not turn a saved
    // document dirty merely because an omitted cache row was materialized.
    ++data_generation_;
}

void DocumentSession::update_calculated_analysis(
        std::vector<zima::kernel::BodyResult> calculated_boundaries) {
    refresh_body_properties(current_->document,calculated_boundaries);
    current_->calculated_boundaries =
        std::make_shared<const std::vector<zima::kernel::BodyResult>>(
            std::move(calculated_boundaries));
    current_->native_cache.reset();
    current_->calculated_state_dirty = true;
    ++data_generation_;
}

void DocumentSession::update_save_analysis(PartDocument document,
    std::vector<zima::kernel::BodyResult> calculated_boundaries) {
    // Editing focus (including Body activation) deliberately does not create a
    // revision. Merge derived fields instead of restoring the snapshot's focus.
    auto current=current_->document;
    current.user_parameters=std::move(document.user_parameters);
    current.user_parameter_values=std::move(document.user_parameter_values);
    current.user_parameter_order=std::move(document.user_parameter_order);
    current.family.evaluated=std::move(document.family.evaluated);
    refresh_body_properties(current,calculated_boundaries);
    current_->document=std::move(current);
    current_->calculated_boundaries=
        std::make_shared<const std::vector<zima::kernel::BodyResult>>(
            std::move(calculated_boundaries));
    current_->native_cache.reset();
    current_->calculated_state_dirty=true;
    ++data_generation_;
}

bool DocumentSession::step(States& from,States& to) {
    if(from.empty())return false;
    static_assert(std::is_nothrow_move_assignable_v<DimensionIdentifiers>);
    auto identifiers=from.back()->document.dimension_identifiers;
    identifiers.retain(current_->document.dimension_identifiers);
    // Allocate an independent writable candidate before changing either stack.
    // Unshared histories still replay their original geometry allocations.
    auto next=from.back().use_count()==1?from.back():std::make_shared<State>(*from.back());
    next->document.sketch_views=current_->document.sketch_views;
    to.push_back(std::move(current_));
    current_=std::move(next);
    current_->document.dimension_identifiers=std::move(identifiers);
    from.pop_back();
    ++data_generation_;
    return true;
}
const PartDocument* DocumentSession::history_document(bool redo) const noexcept {
    const auto& history=redo?redo_:undo_;
    return history.empty()?nullptr:&history.back()->document;
}
bool DocumentSession::undo() { return step(undo_,redo_); }
bool DocumentSession::redo() { return step(redo_,undo_); }

void DocumentSession::activate_body(const std::string& id) {
    current_->document.body_history.activate(id);
}

void DocumentSession::remember_sketch_view(const std::string& id, SketchViewState view) {
    auto& views=current_->document.sketch_views;
    const auto found=views.find(id);
    if((found==views.end()&&view==SketchViewState{})||
        (found!=views.end()&&found->second==view))return;
    static_cast<void>(serialize_sketch_views({{id,view}}));
    if(view==SketchViewState{})views.erase(id);else views[id]=view;
    ++data_generation_;
}

void DocumentSession::update_family_evaluated(FamilyDocument value) {
    current_->document.family=std::move(value);current_->calculated_state_dirty=true;++data_generation_;
}

void DocumentSession::mark_saved() {
    saved_sketch_views_ = current_->document.sketch_views;
    saved_revision_ = current_->revision;
    saved_dimension_allocations_ = current_->document.dimension_identifiers.allocation_count();
    current_->calculated_state_dirty = false;
}

}  // namespace zima::document
