#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QVariant>

namespace zima::app {
// A proof for the latest in-Assembly Part appearance transaction, not a second
// history stack. Any intervening publication, source edit or context change
// invalidates it. The native session remains the sole owner of Undo/Redo.
struct AppearanceHistoryScene {
    using Generations=std::vector<std::pair<std::shared_ptr<const int>,std::uint64_t>>;
    std::string document,displayed,path,body;
    std::shared_ptr<const int> identity;
    std::uint64_t before{},after{};
    std::size_t publication{};
    const void* calculated{};
    Generations generations;
};
inline AppearanceHistoryScene::Generations appearance_history_generations(const workspace::Workspace& live) {
    AppearanceHistoryScene::Generations result;
    for(const auto& state:live.documents()) {
        if(const auto* part=std::get_if<workspace::PartState>(&state))
            result.emplace_back(part->runtime_identity,part->session.data_generation());
        else if(const auto* assembly=std::get_if<workspace::AssemblyState>(&state))
            result.emplace_back(assembly->runtime_identity,assembly->session.data_generation());
    }
    return result;
}
}
Q_DECLARE_METATYPE(std::shared_ptr<zima::app::AppearanceHistoryScene>)

namespace zima::app {
inline void remember_appearance_history_scene(const workspace::Workspace& live,
        viewer::MeshView& view,std::uint64_t before) {
    view.setProperty("appearanceHistoryScene",QVariant{});
    const auto* part=live.open_part(live.active_document_id());
    if(!part||!live.open_assembly(live.displayed_document_id())||
            !part->session.document().family.parent_id.empty()||
            !part->session.document().family.evaluated.empty()||part->session.revision()==before)return;
    auto state=std::make_shared<AppearanceHistoryScene>();
    state->document=live.active_document_id();state->displayed=live.displayed_document_id();
    state->path=live.active_occurrence_path();state->body=part->session.document().body_history.active_body_id();
    state->identity=part->runtime_identity;state->before=before;state->after=part->session.revision();
    state->publication=view.base_mesh_revision();state->calculated=part->session.calculated_boundaries().data();
    state->generations=appearance_history_generations(live);
    view.setProperty("appearanceHistoryScene",QVariant::fromValue(std::move(state)));
}
inline std::function<bool()> retain_appearance_history_scene(workspace::Workspace& live,
        viewer::MeshView& view,bool redo) {
    const auto state=view.property("appearanceHistoryScene").value<std::shared_ptr<AppearanceHistoryScene>>();
    if(!state)return {};
    const auto* part=live.open_part(state->document);
    const auto context_matches=[&] {
        return part&&part->runtime_identity==state->identity&&
            live.active_document_id()==state->document&&live.displayed_document_id()==state->displayed&&
            live.active_occurrence_path()==state->path&&
            part->session.document().body_history.active_body_id()==state->body&&
            view.base_mesh_revision()==state->publication&&
            part->session.calculated_boundaries().data()==state->calculated;
    };
    if(!context_matches()||part->session.revision()!=(redo?state->before:state->after)||
            appearance_history_generations(live)!=state->generations) {
        view.setProperty("appearanceHistoryScene",QVariant{});return {};
    }
    const auto source=part->source_geometry;
    const bool current_source=source&&part->source_generation==part->session.data_generation();
    // Validate again after the ordinary native history/dependency transaction.
    // It may change only this Part's generation, exactly once, and must restore
    // the recorded revision with the same immutable calculated allocation.
    return [&live,&view,state,redo,source,current_source] {
        const auto* part=live.open_part(state->document);
        auto expected=state->generations;
        for(auto& [identity,generation]:expected)if(identity==state->identity)++generation;
        if(!part||part->runtime_identity!=state->identity||
                part->session.revision()!=(redo?state->after:state->before)||
                part->session.calculated_boundaries().data()!=state->calculated||
                part->session.document().body_history.active_body_id()!=state->body||
                live.active_document_id()!=state->document||live.displayed_document_id()!=state->displayed||
                live.active_occurrence_path()!=state->path||view.base_mesh_revision()!=state->publication||
                appearance_history_generations(live)!=expected) {
            view.setProperty("appearanceHistoryScene",QVariant{});return false;
        }
        // This is the same command-owned appearance-only proof used on OK.
        // Keep the already current source packet; never bless a stale packet.
        if(current_source&&part->source_geometry&&part->source_geometry->shares_with(*source))
            part->source_generation=part->session.data_generation();
        state->generations=std::move(expected);
        return true;
    };
}
}
