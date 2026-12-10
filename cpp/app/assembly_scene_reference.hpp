#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/assembly/scene_reference_geometry.hpp>
#include <QString>
#include <QVariant>
#include <QPointer>
#include <QElapsedTimer>
#include <algorithm>
#include <cstdio>
#include <future>
#include <stdexcept>
#include <thread>

namespace zima::app {
// Persisted mate/placement dimensions belong to the unchanged native packet.
// Their shared visibility filter, not a command's transient inspector, owns
// them. Callers must still validate their editing and publication context.
inline bool has_only_native_assembly_dimensions(const viewer::MeshView& view) {
    return std::ranges::all_of(view.mesh().dimensions,[](const auto& dimension) {
        return dimension.reference.semantic_key.starts_with("placement-reference:");
    });
}
struct AssemblyReferenceSnapshot {
    struct Nested {
        std::string document_id;
        kernel::BodySnapshot source;
        std::shared_ptr<kernel::ViewerReferenceGeometry> geometry_storage=std::make_shared<kernel::ViewerReferenceGeometry>();
        const kernel::ViewerReferenceGeometry& references() const {return *geometry_storage;}
        kernel::ViewerReferenceGeometry& writable_references() {
            if(geometry_storage.use_count()!=1)geometry_storage=std::make_shared<kernel::ViewerReferenceGeometry>(*geometry_storage);
            return *geometry_storage;
        }
        std::vector<assembly::OccurrenceSnapshot> surface_frames;
        // Established while separating the native annotation suffix. Retained
        // with this immutable packet, so republishing an unchanged source does
        // not copy and split all of its material references again.
        std::optional<std::array<std::size_t,6>> material_reference_counts;
    };
    std::shared_ptr<const int> source_identity;
    std::string document_id;
    std::uint64_t generation{},publication{};
    struct Prepared {
        kernel::ViewerReferenceGeometry geometry;
        std::shared_ptr<const std::vector<Nested>> nested;
    };
    std::shared_ptr<const Prepared> prepared;
};
struct ActiveAssemblyReferenceSnapshot {
    std::shared_ptr<const int> source_identity,root_identity;
    std::string document_id,root_id,path;
    std::uint64_t generation{},root_generation{},publication{};
    kernel::ViewerReferenceGeometry geometry;
};
// One command-owned rollback packet may survive its private Sketch editor.
// The caller proves the exact source, occurrence and history boundary; MeshView
// retains the already prepared geometry, picking indices and GPU upload.
struct OwnedProfileInput {
    QPointer<viewer::MeshView> view;
    std::string key;
    std::function<bool()> source_current;
    std::uint64_t publication{};
    ~OwnedProfileInput() { if(view)view->discard_retained_scene(key); }
    bool retain() const {
        return view&&source_current()&&view->base_mesh_revision()==publication&&
            view->retain_scene_on_replacement(key);
    }
    bool restore() {
        if(!view||!source_current())return false;
        if(view->base_mesh_revision()!=publication&&!view->restore_retained_scene(key))return false;
        publication=view->base_mesh_revision();return true;
    }
};
}
Q_DECLARE_METATYPE(std::shared_ptr<const zima::app::AssemblyReferenceSnapshot>)
Q_DECLARE_METATYPE(std::shared_ptr<const zima::app::ActiveAssemblyReferenceSnapshot>)

namespace zima::app {
// A transient command can retain its displayed input only while both the
// writable source and the displayed Assembly retain their exact generations.
inline std::function<bool()> retain_active_assembly_input(workspace::Workspace& live,
        viewer::MeshView& view) {
    const auto id=live.active_document_id();
    const auto* part=live.open_part(id);const auto* assembly=live.open_assembly(id);
    const auto* top=live.open_assembly(live.displayed_document_id());
    if((!part&&!assembly)||!top)return {};
    return [&live,&view,id,identity=part?part->runtime_identity:assembly->runtime_identity,
            generation=part?part->session.data_generation():assembly->session.data_generation(),
            top_id=live.displayed_document_id(),top_identity=top->runtime_identity,
            top_generation=top->session.data_generation(),path=live.active_occurrence_path(),
            publication=view.base_mesh_revision()] {
        const auto* part=live.open_part(id);const auto* assembly=live.open_assembly(id);
        const auto* top=live.open_assembly(top_id);
        const bool current=part?part->runtime_identity==identity&&part->session.data_generation()==generation:
            assembly&&assembly->runtime_identity==identity&&assembly->session.data_generation()==generation;
        return current&&top&&top->runtime_identity==top_identity&&top->session.data_generation()==top_generation&&
            live.active_document_id()==id&&live.displayed_document_id()==top_id&&live.active_occurrence_path()==path&&
            view.base_mesh_revision()==publication;
    };
}
// Presentation and reference entry must consume the same complete history
// boundary, including components and construction geometry, not only cuts.
inline assembly::AssemblyDocument assembly_input_before_feature(
        const assembly::AssemblyDocument& source,const std::string& id) {
    const auto order=source.complete_history_order();
    const auto feature=std::ranges::find(order,id,&assembly::AssemblyDocument::HistoryEntry::id);
    if(feature==order.end())throw std::invalid_argument(QT_TR_NOOP("Feature is missing from Assembly history."));
    return source.history_view_document(static_cast<std::size_t>(feature-order.begin()));
}
// Published only by the ordinary root Assembly scene path, and invalidated by
// any MeshView publication. No preview, rollback or stale packet can qualify.
inline bool current_assembly_reference_scene(const workspace::Workspace& live,
        const viewer::MeshView& view,const std::string& id) {
    const auto* source=live.open_assembly(id);
    return source && live.displayed_document_id()==id && live.active_document_id()==id &&
        live.active_occurrence_path().empty() &&
        view.property("assemblyReferenceSceneDocument").toString()==QString::fromStdString(id) &&
        view.property("assemblyReferenceSceneGeneration").toULongLong()==source->session.data_generation() &&
        view.property("assemblyReferenceScenePublication").toULongLong()==view.base_mesh_revision();
}

// Analytic supports in a source packet use leaf-local frames. Transform them
// once with the published scene, rather than doing the same complete traversal
// whenever an independent command opens. The disposable snapshot belongs to
// its View; both source generation and publication must still match on reuse.
inline const kernel::ViewerReferenceGeometry& prepared_assembly_reference_geometry(
        const workspace::Workspace& live,viewer::MeshView& view,const std::string& id,
        const std::shared_ptr<const AssemblyReferenceSnapshot>& previous = {}) {
    const auto* source=live.open_assembly(id);
    // The ordinary native root packet can also be displayed while a Part is
    // active. Its publication stamp proves the input independently of writable
    // ownership; previews and occurrence overrides never receive this stamp.
    Q_ASSERT(source && live.displayed_document_id()==id &&
        view.property("assemblyReferenceSceneDocument").toString()==QString::fromStdString(id) &&
        view.property("assemblyReferenceSceneGeneration").toULongLong()==source->session.data_generation() &&
        view.property("assemblyReferenceScenePublication").toULongLong()==view.base_mesh_revision());
    using Snapshot=std::shared_ptr<const AssemblyReferenceSnapshot>;
    const auto cached=view.property("preparedAssemblyReferences").value<Snapshot>();
    if(cached && cached->source_identity==source->runtime_identity && cached->document_id==id &&
            cached->generation==source->session.data_generation() && cached->publication==view.base_mesh_revision())
        return cached->prepared->geometry;
    const bool profile=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND");
    QElapsedTimer timer;if(profile)timer.start();
    const auto phase=[&](const char* name) {
        if(profile){std::fprintf(stderr,"Assembly exact references %s: %.3f ms\n",name,timer.nsecsElapsed()/1e6);timer.restart();}
    };
    auto next=std::make_shared<AssemblyReferenceSnapshot>();
    auto prepared=std::make_shared<AssemblyReferenceSnapshot::Prepared>();
    auto nested=std::make_shared<std::vector<AssemblyReferenceSnapshot::Nested>>();
    std::vector<const assembly::AssemblyDocument*> nested_documents;
    prepared->nested=nested;
    next->prepared=prepared;
    next->source_identity=source->runtime_identity;next->document_id=id;
    next->generation=source->session.data_generation();next->publication=view.base_mesh_revision();
    // Component snapshots already contain build_scene() in the source frame.
    // Prepare each distinct native Assembly once, while publishing/loading,
    // rather than rebuilding its material when a reference command opens.
    const auto prepare_nested=[&](const auto& self,const assembly::AssemblyDocument& parent,
            const std::filesystem::path& parent_file) -> void {
        for(const auto& component:parent.components) {
            if(component.source_kind!=assembly::ComponentSourceKind::Assembly || component.derived_copy || component.source_missing)continue;
            if(std::ranges::any_of(*nested,[&](const auto& item) {
                return item.document_id==component.source_document_id&&item.source.shares_with(component.calculated_source);
            }))continue;
            auto file=component.source_path;
            if(file.is_relative())file=parent_file.parent_path()/file;
            const auto* opened=live.open_assembly(component.source_document_id);
            const auto* document=opened?&opened->session.document():live.cached_assembly_source_document(file,component.source_document_id);
            if(!document)continue;
            nested->emplace_back();auto& packet=nested->back();
            packet.document_id=component.source_document_id;packet.source=component.calculated_source;
            packet.surface_frames=document->occurrence_snapshot();
            nested_documents.push_back(document);
            self(self,*document,file);
        }
    };
    prepare_nested(prepare_nested,source->session.document(),source->path);
    phase("nested source enumeration");
    // A root placement edit does not alter leaf-local packets or the internal
    // placement chains used to transform their analytic supports. Reuse only
    // when both of those actual inputs are identical for the entire collection.
    // A replacement publication invalidates the root packet immediately. Its
    // previous snapshot may still supply nested data, but only after proving
    // equality of every input below. It never certifies the new root geometry.
    const auto& reuse=cached?cached:previous;
    const bool same_nested=reuse&&reuse->source_identity==source->runtime_identity&&reuse->document_id==id&&
        reuse->prepared->nested&&std::ranges::equal(*nested,*reuse->prepared->nested,[](const auto& a,const auto& b) {
            return a.document_id==b.document_id&&a.source.shares_with(b.source)&&a.surface_frames==b.surface_frames;
        });
    std::vector<std::size_t> changed_nested;
    if(same_nested) {
        prepared->nested=reuse->prepared->nested;
        view.setProperty("assemblyNestedReferenceReuseCount",view.property("assemblyNestedReferenceReuseCount").toULongLong()+1);
    } else for(std::size_t i=0;i<nested->size();++i) {
        auto& item=(*nested)[i];
        if(reuse&&reuse->source_identity==source->runtime_identity&&reuse->document_id==id&&reuse->prepared->nested) {
            const auto prior=std::ranges::find_if(*reuse->prepared->nested,[&](const auto& candidate) {
                return candidate.document_id==item.document_id&&candidate.source.shares_with(item.source)&&
                    candidate.surface_frames==item.surface_frames;
            });
            if(prior!=reuse->prepared->nested->end()) {
                item=*prior;
                view.setProperty("assemblyNestedReusedPacketCount",view.property("assemblyNestedReusedPacketCount").toULongLong()+1);
                continue;
            }
        }
        changed_nested.push_back(i);
    }
    // Both preparations read immutable current native inputs and write private
    // packets. Join before publishing any Qt state or exposing the new snapshot.
    // Keep the same scalar geometry/transform order inside each packet.
    const bool parallel=!changed_nested.empty()&&!qEnvironmentVariableIsSet("ZIMA_SERIAL_ASSEMBLY_REFERENCE_PREPARATION")&&
        (qEnvironmentVariableIsSet("ZIMA_FORCE_ASSEMBLY_REFERENCE_THREADS")||
         (view.mesh().original_references.triangle_references.size()>=65536&&std::thread::hardware_concurrency()>=3));
    const auto root_references=[&] {
        return assembly::scene_reference_geometry(source->session.document(),view.mesh().original_references);
    };
    std::future<kernel::ViewerReferenceGeometry> pending_root;
    if(parallel)pending_root=std::async(std::launch::async,root_references);
    else {
        prepared->geometry=root_references();
        phase("root frames");
    }
    for(const auto i:changed_nested) {
        auto& item=(*nested)[i];
        item.writable_references()=assembly::scene_reference_geometry(*nested_documents[i],item.source->mesh.original_references);
    }
    if(parallel)prepared->geometry=pending_root.get();
    view.setProperty("assemblyNestedPreparedPacketCount",view.property("assemblyNestedPreparedPacketCount").toULongLong()+changed_nested.size());
    if(parallel)view.setProperty("assemblyParallelReferencePreparationCount",
        view.property("assemblyParallelReferencePreparationCount").toULongLong()+1);
    phase(parallel?"root and nested frames parallel":same_nested?"nested frames reused":"nested frames prepared");
    view.setProperty("preparedAssemblyReferences",QVariant::fromValue(Snapshot{next}));
    view.setProperty("assemblyReferencePreparationCount",view.property("assemblyReferencePreparationCount").toULongLong()+1);
    return prepared->geometry;
}

// Borrow only a packet whose immutable component snapshot still belongs to
// this exact displayed root generation. The command keeps its normal native
// document frame and occurrence-relative identities, including repeated parts.
inline const kernel::ViewerReferenceGeometry* prepared_displayed_assembly_references(
        const workspace::Workspace& live,const viewer::MeshView& view) {
    using Snapshot=std::shared_ptr<const AssemblyReferenceSnapshot>;
    const auto cached=view.property("preparedAssemblyReferences").value<Snapshot>();
    const auto* root=live.open_assembly(live.displayed_document_id());
    if(!cached||!root||cached->document_id!=live.displayed_document_id()||
            cached->source_identity!=root->runtime_identity||cached->generation!=root->session.data_generation()||
            cached->publication!=view.base_mesh_revision())return nullptr;
    return &cached->prepared->geometry;
}
inline const kernel::ViewerReferenceGeometry* prepared_active_assembly_references(
        const workspace::Workspace& live,viewer::MeshView& view,const std::string& id) {
    const auto local=view.property("preparedActiveAssemblyReferences")
        .value<std::shared_ptr<const ActiveAssemblyReferenceSnapshot>>();
    const auto* active=live.open_assembly(id);
    const auto* displayed=live.open_assembly(live.displayed_document_id());
    if(local&&active&&displayed&&local->document_id==id&&local->source_identity==active->runtime_identity&&
            local->generation==active->session.data_generation()&&local->root_id==live.displayed_document_id()&&
            local->root_identity==displayed->runtime_identity&&local->root_generation==displayed->session.data_generation()&&
            local->path==live.active_occurrence_path()&&local->publication==view.base_mesh_revision()&&live.active_document_id()==id)
        return &local->geometry;
    using Snapshot=std::shared_ptr<const AssemblyReferenceSnapshot>;
    const auto cached=view.property("preparedAssemblyReferences").value<Snapshot>();
    const auto* root=live.open_assembly(live.displayed_document_id());
    if(!cached||!root||cached->document_id!=live.displayed_document_id()||
            cached->source_identity!=root->runtime_identity||cached->generation!=root->session.data_generation()||
            cached->publication!=view.base_mesh_revision()||live.active_document_id()!=id)return nullptr;
    if(live.active_occurrence_path().empty())return cached->document_id==id?&cached->prepared->geometry:nullptr;
    const auto path=assembly::InstancePath::decode(live.active_occurrence_path());
    const auto* parent=&root->session.document();auto parent_file=root->path;
    for(std::size_t depth=0;depth<path.occurrence_ids.size();++depth) {
        const auto* component=parent->find_occurrence(path.occurrence_ids[depth]);
        if(!component||component->source_kind!=assembly::ComponentSourceKind::Assembly||component->derived_copy)return nullptr;
        if(depth+1==path.occurrence_ids.size()) {
            if(component->source_document_id!=id)return nullptr;
            if(!cached->prepared->nested)return nullptr;
            const auto found=std::ranges::find_if(*cached->prepared->nested,[&](const auto& item) {
                return item.document_id==id&&item.source.shares_with(component->calculated_source);
            });
            return found==cached->prepared->nested->end()?nullptr:&found->references();
        }
        auto file=component->source_path;
        if(file.is_relative())file=parent_file.parent_path()/file;
        const auto* opened=live.open_assembly(component->source_document_id);
        parent=opened?&opened->session.document():live.cached_assembly_source_document(file,component->source_document_id);
        if(!parent)return nullptr;
        parent_file=std::move(file);
    }
    return nullptr;
}

// Invoke after the ordinary scene has refreshed native sources and published.
// The active source's immutable component packet is already calculated. Reuse
// its exact references instead of rebuilding that Assembly when a command opens.
// This cache does not certify the displayed material for activation/tab reuse.
inline void prepare_active_assembly_references(const workspace::Workspace& live,
        viewer::MeshView& view) {
    const auto* root=live.open_assembly(live.displayed_document_id());
    const auto* active=live.open_assembly(live.active_document_id());
    if(!root||!active||live.active_occurrence_path().empty()||
            active->session.document().effective_history_cursor()!=active->session.document().complete_history_order().size())return;
    if(prepared_active_assembly_references(live,view,live.active_document_id()))return;
    const auto path=assembly::InstancePath::decode(live.active_occurrence_path());
    const auto* parent=&root->session.document();auto parent_file=root->path;
    for(std::size_t depth=0;depth<path.occurrence_ids.size();++depth) {
        const auto* component=parent->find_occurrence(path.occurrence_ids[depth]);
        if(!component||component->source_kind!=assembly::ComponentSourceKind::Assembly||component->derived_copy||
                component->source_missing||parent->owns_component_result(component->occurrence_id))return;
        if(depth+1==path.occurrence_ids.size()) {
            if(component->source_document_id!=live.active_document_id())return;
            auto next=std::make_shared<ActiveAssemblyReferenceSnapshot>();
            next->source_identity=active->runtime_identity;next->generation=active->session.data_generation();
            next->root_identity=root->runtime_identity;next->root_generation=root->session.data_generation();
            next->document_id=live.active_document_id();next->root_id=live.displayed_document_id();
            next->path=live.active_occurrence_path();next->publication=view.base_mesh_revision();
            next->geometry=assembly::scene_reference_geometry(active->session.document(),component->calculated_source->mesh.original_references);
            view.setProperty("preparedActiveAssemblyReferences",QVariant::fromValue(
                std::shared_ptr<const ActiveAssemblyReferenceSnapshot>{std::move(next)}));
            return;
        }
        auto file=component->source_path;
        if(file.is_relative())file=parent_file.parent_path()/file;
        const auto* opened=live.open_assembly(component->source_document_id);
        parent=opened?&opened->session.document():live.cached_assembly_source_document(file,component->source_document_id);
        if(!parent)return;
        parent_file=std::move(file);
    }
}

// Call only after restoring the exact retained base publication. Immutable
// analytic data can travel with that packet; only its View stamp changes.
inline void restore_assembly_reference_snapshot(const workspace::Workspace& live,
        viewer::MeshView& view,const std::shared_ptr<const AssemblyReferenceSnapshot>& snapshot,
        std::size_t retained_publication) {
    if(!snapshot||snapshot->publication!=retained_publication||
            snapshot->document_id!=live.displayed_document_id())return;
    const auto* source=live.open_assembly(snapshot->document_id);
    if(!source||source->runtime_identity!=snapshot->source_identity||
            source->session.data_generation()!=snapshot->generation)return;
    auto restored=std::make_shared<AssemblyReferenceSnapshot>(*snapshot);
    restored->publication=view.base_mesh_revision();
    view.setProperty("preparedAssemblyReferences",QVariant::fromValue(
        std::shared_ptr<const AssemblyReferenceSnapshot>{std::move(restored)}));
}

// Keep the ordinary full-history packet only for returning from an edit. The
// command still publishes and picks its real rollback/input scene. Restoration
// runs after refresh_scene has refreshed sources and restored normal selection.
inline std::function<bool()> retain_assembly_command_scene(workspace::Workspace& live,
        viewer::MeshView& view,const std::string& id,
        std::function<std::string()> retain_replaced = {}) {
    if(!current_assembly_reference_scene(live,view,id))return {};
    const auto key=id+":properties";
    if(!view.retain_scene_on_replacement(key))return {};
    struct Retained {
        QPointer<viewer::MeshView> view;
        std::string key;
        ~Retained(){if(view)view->discard_retained_scene(key);}
    };
    const auto retained=std::make_shared<Retained>();
    retained->view=&view;retained->key=key;
    const auto* source=live.open_assembly(id);
    return [&live,id,retained,retain_replaced=std::move(retain_replaced),identity=source->runtime_identity,
            references=view.property("preparedAssemblyReferences").value<std::shared_ptr<const AssemblyReferenceSnapshot>>(),
            generation=source->session.data_generation(),publication=view.base_mesh_revision()] {
        auto* current=retained->view.data();
        const auto* source=live.open_assembly(id);
        if(!current||!source||source->runtime_identity!=identity||
                source->session.data_generation()!=generation||
                live.active_document_id()!=id||live.displayed_document_id()!=id||
                !live.active_occurrence_path().empty())return false;
        if(current->base_mesh_revision()==publication) {
            current->discard_retained_scene(retained->key);return true;
        }
        if(!current->restore_retained_scene(retained->key,retain_replaced?retain_replaced():std::string{}))return false;
        restore_assembly_reference_snapshot(live,*current,references,publication);
        return true;
    };
}
}
