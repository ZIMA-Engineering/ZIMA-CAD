#include <zima/document/linked_sketch_source.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/linked_sketch_visit.hpp>
#include <zima/document/file_path.hpp>
#include <zima/sketcher/profile_transfer.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>

namespace zima::document {
nlohmann::json serialize_linked_sketch_source(const LinkedSketchSource& source) {
    return {{"source_document_id",source.document_id},{"sketch_id",source.sketch_id},
        {"source_path",path_to_utf8(source.source_file)},
        {"context_assembly_document_id",source.context_assembly_id},
        {"context_instance_path",source.dependent_instance_path},
        {"source_instance_path",source.source_instance_path},{"available",source.available}};
}
LinkedSketchSource load_linked_sketch_source(const nlohmann::json& value) {
    LinkedSketchSource source;
    source.document_id=value.at("source_document_id").get<std::string>();
    source.sketch_id=value.at("sketch_id").get<std::string>();
    source.source_file=std::filesystem::u8path(value.at("source_path").get<std::string>());
    source.context_assembly_id=value.at("context_assembly_document_id").get<std::string>();
    source.dependent_instance_path=value.at("context_instance_path").get<std::string>();
    source.source_instance_path=value.at("source_instance_path").get<std::string>();
    source.available=value.at("available").get<bool>();
    return source;
}
namespace {
const sketcher::Sketch* find_source(const PartDocument& part,const std::string& id) {
    const auto found=std::ranges::find(part.sketches,id,&sketcher::Sketch::id);
    if(found==part.sketches.end()||found->suppressed)return nullptr;
    if(const auto* owner=part.find_container(found->owner_container_id);owner&&
        (owner->suppressed||!owner->placement.reference_valid||
            (owner->feature_kind==FeatureKind::Feature&&owner->feature.linked_sketch&&
                !owner->feature.linked_sketch->available)))return nullptr;
    if(const auto* body=part.body_owner_for_object(found->owner_container_id.empty()?id:found->owner_container_id);
            body&&body->suppressed)return nullptr;
    return &*found;
}
}
void validate_linked_sketch_sources(const PartDocument& part) {
    for(const auto& parent:part.history)visit_linked_sketch_definitions(parent,[&](const auto& feature,const auto* serialized) {
        const auto& parameters=feature.feature;const auto& source=*parameters.linked_sketch;
        const auto found=std::ranges::find(part.sketches,parameters.sketch_id,&sketcher::Sketch::id);
        const auto owned=serialized?std::optional{sketcher::Sketch::from_serialized(*serialized)}:std::nullopt;
        const auto* target=owned?&*owned:found!=part.sketches.end()?&*found:nullptr;
        if(parameters.profile_source!=ProfileSource::Internal||
            source.document_id.empty()||source.sketch_id.empty()||source.sketch_id==parameters.sketch_id||
            !target||target->id!=parameters.sketch_id||target->owner_container_id!=feature.id||
            (source.document_id!=part.document_id&&(source.source_file.empty()||source.context_assembly_id.empty()||
                (source.dependent_instance_path.empty()&&source.context_assembly_id!=part.document_id)||source.source_instance_path.empty())))
            throw std::invalid_argument("Invalid Feature definition.");
        if(source.document_id!=part.document_id)return;
        const auto from=std::ranges::find(part.sketches,source.sketch_id,&sketcher::Sketch::id);
        if(from==part.sketches.end())return; // retained unresolved definition
        const auto source_index=part.history_index(from->owner_container_id.empty()?from->id:from->owner_container_id);
        const auto target_index=part.history_index(parent.id);
        if(!source_index||!target_index||*source_index>=*target_index)
            throw std::invalid_argument("The document dependency would create a cycle.");
    });
}
bool refresh_linked_sketch_profiles(PartDocument& part,const LinkedSketchDocumentResolver& resolve,const std::string& only_feature) {
    validate_linked_sketch_sources(part);
    std::vector<HistoryContainer*> ordered;
    for(auto& feature:part.history)if(only_feature.empty()||only_feature==feature.id) {
        bool linked=false;visit_linked_sketch_definitions(feature,[&](const auto&,auto*){linked=true;});
        if(linked)ordered.push_back(&feature);
    }
    std::ranges::sort(ordered,[&](const auto* a,const auto* b){return part.history_index(a->id)<part.history_index(b->id);});
    bool changed=false;
    for(auto* parent:ordered)visit_linked_sketch_definitions(*parent,[&](auto& feature,auto* serialized) {
        auto& binding=*feature.feature.linked_sketch;
        const auto* document=binding.document_id==part.document_id?&part:resolve?resolve(binding):nullptr;
        const auto* source=document&&document->document_id==binding.document_id?find_source(*document,binding.sketch_id):nullptr;
        if(!source) {changed|=binding.available;binding.available=false;return;}
        auto found=std::ranges::find(part.sketches,feature.feature.sketch_id,&sketcher::Sketch::id);
        auto owned=serialized?std::optional{sketcher::Sketch::from_serialized(*serialized)}:std::nullopt;
        auto* target=owned?&*owned:&*found; // validated above, before any changes
        auto next=sketcher::detached_profile_copy(*source,*target);
        const bool different=next.serialized_json()!=target->serialized_json();
        changed|=different||!binding.available;
        if(different) {
            if(serialized)*serialized=next.serialized();
            else *target=std::move(next);
        }
        binding.available=true;
    });
    return changed;
}
}
