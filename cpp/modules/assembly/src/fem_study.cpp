#include <zima/assembly/fem_study.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <set>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace zima::assembly {
namespace {
[[noreturn]] void invalid() {throw std::invalid_argument("Invalid Assembly FEM study.");}
void validate_source(const FemSourceSelection& source) {
    if(source.instance_path.empty()||source.source_document_id.empty())invalid();
    const auto path=InstancePath::decode(source.instance_path);
    if(path.occurrence_ids.empty()||path.encoded()!=source.instance_path)invalid();
}
bool same_occurrence(const FemSourceSelection& a,const FemSourceSelection& b) {
    return a.instance_path==b.instance_path&&a.source_document_id==b.source_document_id;
}
nlohmann::json source_json(const FemSourceSelection& source) {
    return {{"instance_path",source.instance_path},{"source_document",source.source_document_id},{"body",source.body_id}};
}
FemSourceSelection read_source(const nlohmann::json& json) {
    return {json.at("instance_path").get<std::string>(),json.at("source_document").get<std::string>(),json.at("body").get<std::string>()};
}
auto source_key(const FemSourceSelection& source) {
    return std::tuple{source.instance_path,source.source_document_id,source.body_id};
}
}

document::FemDefinition fem_calculation_definition(const FemStudy& study) {
    document::FemDefinition result;
    result.reference_scope=document::FemReferenceScope::Assembly;
    result.source_id=study.id;
    result.mesh=study.mesh;
    for(const auto& condition:study.conditions)result.conditions.push_back(condition.definition);
    return result;
}

void validate_fem_study(const FemStudy& study) {
    if(study.id.empty()||study.name.empty()||study.sources.empty())invalid();
    document::validate_fem_definition(fem_calculation_definition(study));
    for(std::size_t i=0;i<study.sources.size();++i) {
        const auto& source=study.sources[i];validate_source(source);
        for(std::size_t j=0;j<i;++j) {
            const auto& previous=study.sources[j];
            if(source.instance_path!=previous.instance_path)continue;
            if(source.source_document_id!=previous.source_document_id||source.body_id.empty()||
                    previous.body_id.empty()||source.body_id==previous.body_id)invalid();
        }
    }
    const auto selected=[&](const FemSourceSelection& body) {
        return std::ranges::any_of(study.sources,[&](const auto& source){
            return same_occurrence(body,source)&&(source.body_id.empty()||source.body_id==body.body_id);
        });
    };
    std::set<std::string> ids{study.id};
    for(const auto& condition:study.conditions) {
        if(!ids.insert(condition.definition.id).second||condition.definition.kind==document::FemConditionKind::HeatSource)invalid();
        const bool distance=condition.definition.kind==document::FemConditionKind::MeasurementDistance;
        if(condition.targets.empty()!=distance)invalid();
        if(condition.definition.kind==document::FemConditionKind::MeasurementPoint&&condition.targets.size()!=1)
            throw std::invalid_argument("Select exactly one Body for the measurement point.");
        std::set<decltype(source_key(FemSourceSelection{}))> targets;
        for(const auto& target:condition.targets) {
            validate_source(target);
            if(target.body_id.empty()||!selected(target)||!targets.insert(source_key(target)).second)invalid();
        }
        for(const auto& reference:condition.definition.references)
            if(std::ranges::none_of(condition.targets,[&](const auto& target){return target.instance_path==reference.instance_path;}))invalid();
        for(const auto& reference:condition.definition.placement.references)if(!reference.external_source&&!reference.instance_path.empty()) {
            const auto path=InstancePath::decode(reference.instance_path);
            if(path.occurrence_ids.empty()||path.encoded()!=reference.instance_path)invalid();
        }
    }
    std::set<std::string> weld_ids;
    for(const auto& weld:study.welds)
        if(weld.weld_id.empty()||!weld_ids.insert(weld.weld_id).second||
           (weld.spot?(!weld.material.empty()||weld.young_MPa!=0||weld.poisson!=0):
           (weld.material.empty()||
           !std::isfinite(weld.young_MPa)||weld.young_MPa<=0||
           !std::isfinite(weld.poisson)||weld.poisson<=-1||weld.poisson>=.5)))
            throw std::invalid_argument("Invalid FEM weld selection or elastic properties.");
    using SourceKey=decltype(source_key(FemSourceSelection{}));
    std::set<std::pair<SourceKey,SourceKey>> pairs;
    for(const auto& connection:study.connections) {
        if(connection.id.empty()||connection.name.empty()||!ids.insert(connection.id).second)invalid();
        validate_source(connection.first);validate_source(connection.second);
        if(connection.first.body_id.empty()||connection.second.body_id.empty()||
                connection.first==connection.second||!selected(connection.first)||!selected(connection.second))invalid();
        auto first=source_key(connection.first),second=source_key(connection.second);
        if(second<first)std::swap(first,second);
        if(!pairs.emplace(std::move(first),std::move(second)).second)invalid();
    }
}

void validate_fem_studies(const std::vector<FemStudy>& studies) {
    std::set<std::string> ids;
    for(const auto& study:studies) {
        validate_fem_study(study);
        if(!ids.insert(study.id).second)invalid();
        for(const auto& condition:study.conditions)if(!ids.insert(condition.definition.id).second)invalid();
        for(const auto& connection:study.connections)if(!ids.insert(connection.id).second)invalid();
    }
}

void to_json(nlohmann::json& json,const FemStudy& study) {
    validate_fem_study(study);
    // Keep the existing mesh/condition encoding and validation in one place.
    auto controls=fem_calculation_definition(study);controls.conditions.clear();controls.reference_scope=document::FemReferenceScope::Part;
    nlohmann::json calculation=controls;
    calculation.erase("source");
    calculation.erase("conditions");
    json={{"id",study.id},{"name",study.name},{"calculation",std::move(calculation)},
        {"sources",nlohmann::json::array()},{"conditions",nlohmann::json::array()},{"connections",nlohmann::json::array()}};
    json["welds"]=nlohmann::json::array();
    for(const auto& w:study.welds)json["welds"].push_back({{"id",w.weld_id},{"spot",w.spot},{"material",w.material},
        {"young_MPa",w.young_MPa},{"poisson",w.poisson}});
    for(const auto& source:study.sources)json["sources"].push_back(source_json(source));
    for(const auto& condition:study.conditions) {
        nlohmann::json targets=nlohmann::json::array();
        for(const auto& target:condition.targets)targets.push_back(source_json(target));
        nlohmann::json definition;document::to_json(definition,condition.definition,document::FemReferenceScope::Assembly);
        json["conditions"].push_back({{"definition",std::move(definition)},{"targets",std::move(targets)}});
    }
    for(const auto& connection:study.connections)json["connections"].push_back({
        {"id",connection.id},{"name",connection.name},{"kind","bonded"},
        {"first",source_json(connection.first)},{"second",source_json(connection.second)}});
}

void from_json(const nlohmann::json& json,FemStudy& value) {
    FemStudy next;
    next.id=json.at("id").get<std::string>();next.name=json.at("name").get<std::string>();
    auto calculation=json.at("calculation");
    if(calculation.contains("source")||calculation.contains("conditions"))invalid();
    calculation["source"]=next.id;
    const auto definition=calculation.get<document::FemDefinition>();
    if(definition.analysis!=document::FemAnalysisKind::LinearElasticStatic||definition.thermal)invalid();
    next.mesh=definition.mesh;
    for(const char* field:{"sources","conditions","connections"})if(!json.at(field).is_array())invalid();
    for(const auto& source:json.at("sources"))next.sources.push_back(read_source(source));
    for(const auto& condition:json.at("conditions")) {
        FemStudyCondition entry;document::from_json(condition.at("definition"),entry.definition,document::FemReferenceScope::Assembly);
        if(!condition.at("targets").is_array())invalid();
        for(const auto& target:condition.at("targets"))entry.targets.push_back(read_source(target));
        next.conditions.push_back(std::move(entry));
    }
    for(const auto& connection:json.at("connections")) {
        if(connection.at("kind")!="bonded")invalid();
        next.connections.push_back({connection.at("id").get<std::string>(),connection.at("name").get<std::string>(),
            read_source(connection.at("first")),read_source(connection.at("second"))});
    }
    if(!json.at("welds").is_array())invalid();
    for(const auto& w:json.at("welds"))next.welds.push_back({
        w.at("id"),w.at("material"),w.at("young_MPa"),w.at("poisson"),w.at("spot")});
    validate_fem_study(next);
    value=std::move(next);
}
} // namespace zima::assembly
