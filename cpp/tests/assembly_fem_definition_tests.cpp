#include <zima/assembly/fem_study.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Callback>void rejects(Callback action) {
    bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}
    check(rejected,"Invalid Assembly FEM definition was accepted");
}
assembly::FemStudy fixture() {
    assembly::FemStudy study;study.id="study";study.name="Two nested occurrences";
    const auto first=assembly::InstancePath{{"left","part"}}.encoded();
    const auto second=assembly::InstancePath{{"right","part"}}.encoded();
    study.sources={{first,"source-part",{}},{second,"source-part","body-a"}};
    document::FemCondition constraint;constraint.id="support";constraint.name="Placed support";
    constraint.placement.x=12;constraint.placement.y=3;constraint.placement.z=-5;
    // Unresolved references retain their authored definition and last frame.
    constraint.placement.reference_valid=false;
    constraint.region=document::FemRegionKind::Surface;
    constraint.references={{"authored-feature","surface",first}};
    constraint.placement.references={{first,"authored-feature","surface",-0.,false}};
    study.conditions.push_back({constraint,{{first,"source-part","body-b"}}});
    return study;
}
void definitions() {
    auto study=fixture();
    assembly::validate_fem_study(study);
    const nlohmann::json plain=study;
    check(plain.get<assembly::FemStudy>()==study,"Occurrence/Body/condition roundtrip changed identity");
    check(plain.at("connections").empty(),"Placement created an implicit bond");
    auto weld=study;weld.welds.push_back({"deposit","S235JR",210000,.3});
    check(nlohmann::json(weld).get<assembly::FemStudy>()==weld,"Weld elasticity changed on readback");
    rejects([&]{auto bad=weld;bad.welds.push_back(weld.welds.front());assembly::validate_fem_study(bad);});
    rejects([&]{auto bad=weld;bad.welds.front().young_MPa=0;assembly::validate_fem_study(bad);});
    rejects([&]{auto bad=weld;bad.welds.front().poisson=.5;assembly::validate_fem_study(bad);});
    rejects([&]{auto bad=weld;bad.welds.front().poisson=-1;assembly::validate_fem_study(bad);});
    check(!plain.at("calculation").contains("source"),"Transient aggregate leaked into persisted source links");
    const auto input=assembly::fem_calculation_definition(study);
    check(input.reference_scope==document::FemReferenceScope::Assembly,"Assembly calculation lost occurrence scope");
    document::validate_fem_definition(input);
    rejects([&]{document::validate_fem_condition(input.conditions[0]);});
    rejects([&]{static_cast<void>(nlohmann::json(input));});
    nlohmann::json condition;document::to_json(condition,input.conditions[0],document::FemReferenceScope::Assembly);
    rejects([&]{static_cast<void>(condition.get<document::FemCondition>());});
    auto invalid_path=study;invalid_path.conditions[0].definition.placement.references[0].instance_path="invalid";
    rejects([&]{assembly::validate_fem_study(invalid_path);});
    check(input.source_id==study.id&&input.conditions[0]==study.conditions[0].definition,"Common solver adapter changed the condition");
    auto measurement=fixture();
    measurement.conditions[0].definition.kind=document::FemConditionKind::MeasurementPoint;
    measurement.conditions[0].definition.region=document::FemRegionKind::Point;
    measurement.conditions[0].definition.references.clear();
    assembly::validate_fem_study(measurement);
    measurement.conditions[0].targets.push_back(measurement.sources[1]);
    rejects([&]{assembly::validate_fem_study(measurement);});
    auto first=study.conditions[0].targets[0],second=study.sources[1];
    study.connections.push_back({"bond","Explicit bond",first,second});
    const nlohmann::json bonded=study;
    check(bonded.get<assembly::FemStudy>()==study,"Explicit bond roundtrip changed ownership");
    rejects([&]{auto copy=study;copy.sources.push_back(first);assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.sources.push_back(copy.sources.back());assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.sources[0].instance_path="broken";assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.sources[0].source_document_id.clear();assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.connections[0].first.body_id.clear();assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.connections[0].second=first;assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.connections[0].second.body_id="unselected-body";assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.connections.push_back({"duplicate","Reverse pair",second,first});assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.conditions[0].targets.clear();assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.conditions[0].targets[0].body_id.clear();assembly::validate_fem_study(copy);});
    rejects([&]{auto copy=study;copy.conditions[0].definition.references={{"face-owner","face","unknown-path"}};assembly::validate_fem_study(copy);});
    rejects([&]{assembly::validate_fem_studies({study,study});});
    auto individual=fixture();individual.sources[0].body_id="body-b";
    individual.sources.push_back({individual.sources[0].instance_path,"source-part","body-a"});
    assembly::validate_fem_study(individual);
    check(nlohmann::json(individual).get<assembly::FemStudy>()==individual,"Separate Bodies of one occurrence were conflated");
    auto destination=individual;
    auto invalid=bonded;invalid["connections"][0]["kind"]="automatic-contact";
    rejects([&]{from_json(invalid,destination);});
    check(destination==individual,"Failed read changed the existing definition");
    invalid=bonded;invalid["sources"]=nlohmann::json::object();
    rejects([&]{from_json(invalid,destination);});
    invalid=bonded;invalid["calculation"]["source"]="part";
    rejects([&]{from_json(invalid,destination);});
    invalid=bonded;invalid["calculation"]["mesh"]["order"]=1.5;
    rejects([&]{from_json(invalid,destination);});
}
}
int main(){try{definitions();std::cout<<"Assembly FEM definitions: occurrence/Body identity, explicit bonds, target ownership, roundtrip and atomic rejection passed\n";return 0;}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
