#pragma once
#include "primitive_properties_dialog.hpp"
#include "profile_sketch_input.hpp"
#include <zima/sketcher/profile_transfer.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QLabel>

namespace zima::app {
inline void bind_profile_sketch_input(PrimitivePropertiesDialog* dialog,workspace::Workspace& live,
        viewer::MeshView* view,QLabel* status,std::optional<sketcher::Sketch>& draft,
        std::string owner_id,std::string owner_path,std::string history_owner={}) {
    auto* input=dialog->profile_sketch_input();if(!input)return;
    struct SourceSketch {const document::PartDocument* document{};const sketcher::Sketch* sketch{};std::filesystem::path file;};
    struct AssemblyInput {const assembly::AssemblyDocument* source{};std::uint64_t generation{};document::PartDocument profiles;};
    const auto assembly_inputs=std::make_shared<std::map<std::string,AssemblyInput>>();
    const auto assembly_profiles=[assembly_inputs](const assembly::AssemblyDocument& source,std::uint64_t generation) {
        auto [entry,fresh]=assembly_inputs->try_emplace(source.document_id);
        if(fresh||entry->second.source!=&source||entry->second.generation!=generation)
            entry->second={&source,generation,source.feature_document()};
        return &entry->second.profiles;
    };
    const auto source_document=[&live,owner_id,owner_path,assembly_profiles](const std::string& path)->SourceSketch {
        if(path==owner_path) {
            if(const auto* part=live.open_part(owner_id))return {&part->session.document(),nullptr,part->path};
            if(const auto* assembly=live.open_assembly(owner_id))
                return {assembly_profiles(assembly->session.document(),assembly->session.data_generation()),nullptr,assembly->path};
            return {};
        }
        if(!live.open_assembly(live.displayed_document_id()))return {};
        const auto occurrence=assembly::InstancePath::decode(path);
        const auto address=live.resolve_occurrence(live.displayed_document_id(),occurrence);
        if(!address)return {};
        const auto file=live.occurrence_source_file(live.displayed_document_id(),occurrence);
        if(!file||file->empty())return {};
        if(const auto* open=live.open_part(address->source_document_id))return {&open->session.document(),nullptr,*file};
        if(const auto* open=live.open_assembly(address->source_document_id))
            return {assembly_profiles(open->session.document(),open->session.data_generation()),nullptr,*file};
        if(address->source_kind==assembly::ComponentSourceKind::Part)
            return {live.cached_part_source_document(*file,address->source_document_id),nullptr,*file};
        if(const auto* cached=live.cached_assembly_source_document(*file,address->source_document_id))
            return {assembly_profiles(*cached,0),nullptr,*file};
        return {};
    };
    const auto resolve=[&draft,dialog,owner_id,history_owner,source_document](const viewer::ViewerCandidate& candidate)->SourceSketch {
        if(!draft||!dialog->pending_value().feature.uses_sketch()||
            (candidate.kind!=viewer::CandidateKind::Container&&candidate.kind!=viewer::CandidateKind::SketchCurve&&
                candidate.kind!=viewer::CandidateKind::SketchSegment))return {};
        auto source=source_document(candidate.instance_path);if(!source.document)return {};
        const auto& document=*source.document;
        const auto found=std::ranges::find(document.sketches,candidate.owner_id,&sketcher::Sketch::id);
        if(found!=document.sketches.end())source.sketch=&*found;
        else if(candidate.kind==viewer::CandidateKind::Container) {
            const auto* feature=document.find_container(candidate.owner_id);
            if(!feature||(feature->feature_kind!=document::FeatureKind::Sketch&&
                !(feature->feature_kind==document::FeatureKind::Feature&&feature->feature.shows_sketch())))return {};
            const auto sketch=std::ranges::find(document.sketches,feature->id,&sketcher::Sketch::owner_container_id);
            if(sketch!=document.sketches.end())source.sketch=&*sketch;
        }
        if(!source.sketch||source.sketch->suppressed||source.sketch->id==draft->id)return {};
        const auto* owner=document.find_container(source.sketch->owner_container_id);
        if(owner&&(owner->suppressed||!owner->placement.reference_valid||
            (owner->feature_kind==document::FeatureKind::Feature&&owner->feature.linked_sketch&&!owner->feature.linked_sketch->available)))return {};
        if(const auto* body=document.body_owner_for_object(source.sketch->owner_container_id);body&&body->suppressed)return {};
        if(document.document_id==owner_id) {
            const auto before=document.history_index(source.sketch->owner_container_id.empty()?source.sketch->id:source.sketch->owner_container_id);
            const auto after=document.history_index(history_owner.empty()?dialog->pending_value().id:history_owner);
            if(!before||(after&&*before>=*after))return {};
        }
        return source;
    };
    dialog->profile_source_candidate=[&live,&draft,dialog,input,status,owner_id,owner_path,resolve](const auto& candidate,bool accept) {
        const auto source=resolve(candidate);if(!source.sketch)return false;if(!accept)return true;
        try {
            document::LinkedSketchSource binding;
            binding.document_id=source.document->document_id;binding.sketch_id=source.sketch->id;
            if(binding.document_id!=owner_id) {
                workspace::require_acyclic_document_dependency(live,owner_id,binding.document_id,source.file);
                binding.source_file=source.file;binding.context_assembly_id=live.displayed_document_id();
                binding.dependent_instance_path=owner_path;binding.source_instance_path=candidate.instance_path;
            }
            auto next=sketcher::detached_profile_copy(*source.sketch,*draft);
            input->end_inspection();draft=std::move(next);
            dialog->set_linked_sketch(std::move(binding),QString::fromStdString(source.document->name+" / "+source.sketch->name));
            dialog->set_profile_sketch_status(*draft);dialog->refresh_sketch_preview();return true;
        }catch(const std::exception& error){status->setText(QObject::tr(error.what()));return false;}
    };
    input->clear=[&draft,dialog,input] {
        if(!draft)return;input->end_inspection();
        draft=sketcher::detached_profile_copy(sketcher::Sketch::create_default(),*draft);
        dialog->set_linked_sketch({},{});dialog->set_profile_sketch_status(*draft);
        dialog->refresh_sketch_preview();if(input->selector()->request)input->selector()->request();
    };
    input->inspect=[view,dialog,owner_id,owner_path](bool on) {
        std::set<viewer::EdgeKey> edges;const auto pending=dialog->pending_value();
        if(on&&pending.feature.linked_sketch) {
            const auto& source=*pending.feature.linked_sketch;
            const auto path=source.document_id==owner_id?owner_path:source.source_instance_path;
            for(const auto& edge:view->mesh().edges)
                if(edge.reference.owner_id==source.sketch_id&&edge.reference.instance_path==path)
                    edges.insert({edge.reference.owner_id,edge.reference.semantic_key,path});
        }
        view->set_constraint_reference_highlights({},std::move(edges));
    };
    if(const auto pending=dialog->pending_value();pending.feature.linked_sketch) {
        const auto& binding=*pending.feature.linked_sketch;
        const auto path=binding.document_id==owner_id?owner_path:binding.source_instance_path;
        auto source=source_document(path);
        QString label=QString::fromStdString(binding.source_file.stem().string())+" / "+QObject::tr("Skica");
        if(source.document) {
            const auto sketch=std::ranges::find(source.document->sketches,binding.sketch_id,&sketcher::Sketch::id);
            if(sketch!=source.document->sketches.end())label=QString::fromStdString(source.document->name+" / "+sketch->name);
        }
        dialog->set_linked_sketch(binding,label);
    }
}
}
