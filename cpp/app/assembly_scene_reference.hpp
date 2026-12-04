#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QString>
#include <QVariant>
#include <QPointer>
#include <algorithm>
#include <stdexcept>

namespace zima::app {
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
        return current->restore_retained_scene(retained->key,retain_replaced?retain_replaced():std::string{});
    };
}
}
