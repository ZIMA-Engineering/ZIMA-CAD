#pragma once
#include "assembly_scene_reference.hpp"
#include "assembly_descendant_annotations.hpp"

namespace zima::app {
// Navigation can reuse the last explicit synchronization only while all open
// source sessions, including hidden dependencies, still have the same inputs.
inline auto assembly_scene_sources(const workspace::Workspace& live) {
    using Source=std::tuple<std::shared_ptr<const int>,std::uint64_t,std::filesystem::path>;
    std::vector<Source> result;
    result.reserve(live.documents().size());
    for(const auto& state:live.documents()) {
        if(const auto* part=std::get_if<workspace::PartState>(&state))
            result.emplace_back(part->runtime_identity,part->session.data_generation(),part->path);
        else if(const auto* assembly=std::get_if<workspace::AssemblyState>(&state))
            result.emplace_back(assembly->runtime_identity,assembly->session.data_generation(),assembly->path);
    }
    return result;
}
struct SynchronizedAssemblyInputs {
    std::string top,active;
    decltype(assembly_scene_sources(std::declval<const workspace::Workspace&>())) sources;
};

inline bool activation_has_idle_sketch(const document::PartDocument& doc) {
    return std::ranges::any_of(doc.sketches,[&](const auto& sketch) {
        if(sketch.suppressed)return false;
        const auto* owner=doc.find_container(sketch.owner_container_id);
        return owner&&!owner->suppressed&&(owner->feature_kind==document::FeatureKind::Sketch||
            (owner->feature_kind==document::FeatureKind::Feature&&owner->feature.shows_sketch()));
    });
}
// Activation changes edit ownership, not the current material. Only reuse a
// known ordinary root packet; previews and changed sources fail this stamp.
inline std::function<bool()> retain_activation_material(workspace::Workspace& live,
        viewer::MeshView& view) {
    const auto id=live.displayed_document_id();
    const auto* top=live.open_assembly(id);
    using Snapshot=std::shared_ptr<const AssemblyReferenceSnapshot>;
    const auto prepared=view.property("preparedAssemblyReferences").value<Snapshot>();
    if(!top||!prepared||prepared->document_id!=id||prepared->source_identity!=top->runtime_identity||
            prepared->generation!=top->session.data_generation()||prepared->publication!=view.base_mesh_revision())return {};
    return [&live,&view,id,prepared,geometry=top->session.source_geometry_generation()] {
        const auto* current=live.open_assembly(id);
        if(!current || current->runtime_identity!=prepared->source_identity ||
                current->session.source_geometry_generation()!=geometry ||
                live.displayed_document_id()!=id || view.base_mesh_revision()!=prepared->publication)return false;
        // Hydrating a cached source may publish only mass/appearance metadata.
        // The session proves identical occurrence frames and immutable outputs.
        // refresh_scene applies the current styles separately. Keep the analytic
        // references with that same material and advance only their data stamp.
        if(current->session.data_generation()!=prepared->generation) {
            const auto prior=view.property("preparedAssemblyReferences").value<Snapshot>();
            if(!prior || prior->prepared!=prepared->prepared || prior->publication!=prepared->publication)return false;
            if(prior->generation==current->session.data_generation())return true;
            auto next=std::make_shared<AssemblyReferenceSnapshot>(*prepared);
            next->generation=current->session.data_generation();
            view.setProperty("preparedAssemblyReferences",QVariant::fromValue(Snapshot{std::move(next)}));
        }
        return true;
    };
}

// The ordinary override path is still required for edited material, hidden
// Bodies and app-owned geometry absent from the source packet. Inspect native
// definitions without opening intermediate documents or calculating geometry.
inline bool activation_uses_published_material(const workspace::Workspace& live,
        const assembly::InstancePath& path,bool sketch_annotations=false) {
    const auto* root=live.open_assembly(live.displayed_document_id());
    if(!root)return false;
    const auto* parent=&root->session.document();auto parent_file=root->path;
    for(std::size_t depth=0;depth<path.occurrence_ids.size();++depth) {
        const auto* component=parent->find_occurrence(path.occurrence_ids[depth]);
        if(!component||!component->visible||parent->effectively_suppressed_occurrences().contains(component->occurrence_id)||
                parent->owns_component_result(component->occurrence_id))return false;
        auto file=component->source_path;
        if(file.is_relative())file=parent_file.parent_path()/file;
        if(component->source_kind==assembly::ComponentSourceKind::Part) {
            if(depth+1!=path.occurrence_ids.size())return false;
            const auto* source=live.open_part(component->source_document_id);
            if(!source)return false;
            const auto& document=source->session.document();
            const auto& bodies=document.body_history.bodies();
            return bodies.size()==1&&bodies.front().visible&&!bodies.front().suppressed&&
                bodies.front().cursor==bodies.front().entries.size()&&
                // Material-feature profiles are not idle Sketch annotations.
                // Their mere ownership must not republish unchanged solids on
                // activation; the retained generation/publication guard still
                // validates the complete current source packet.
                (!sketch_annotations?!activation_has_idle_sketch(document):
                    std::ranges::all_of(document.history,[](const auto& feature) {
                        return feature.feature_kind==document::FeatureKind::ImportedStep||part_sketch_annotation(feature);
                    }))&&document.constructions.empty();
        }
        if(component->source_kind!=assembly::ComponentSourceKind::Assembly)return false;
        const auto* opened=live.open_assembly(component->source_document_id);
        parent=opened?&opened->session.document():live.cached_assembly_source_document(file,component->source_document_id);
        if(!parent)return false;
        parent_file=std::move(file);
        if(depth+1==path.occurrence_ids.size()) {
            // The replaceable annotation suffix already carries these native
            // datums. Their presence does not change the component material.
            if(sketch_annotations)return supports_assembly_sketch_layer(*parent);
            return parent->sketches.empty()&&parent->constructions.empty()&&parent->cuts.empty()&&
                parent->effective_history_cursor()==parent->complete_history_order().size();
        }
    }
    return true;
}
}
