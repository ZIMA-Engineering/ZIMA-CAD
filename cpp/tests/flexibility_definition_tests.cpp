#include <zima/document/flexibility_definition.hpp>
#include <zima/document/document_copy_json.hpp>
#include <zima/document/document_session.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <limits>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void rejected(const auto& action){try{action();}catch(const std::exception&){return;}throw std::runtime_error("Invalid flexibility data accepted");}
document::BodyFlexibilityDefinition spring() {
    document::BodyFlexibilityDefinition d;d.name="Tension spring";d.body_id="spring-body";
    d.fixed_point={"part:origin","origin:point",{}};d.moving_point={"guide","end",{}};
    d.last_frame={kernel::inertia_frame({17,-23,41}),{25,-12,8}};d.nominal_length=70;d.lower=-40;d.upper=30;
    d.regions={{"coil",{},mechanisms::FlexibilityRole::Deforming},
        {"fixed-hook",{},mechanisms::FlexibilityRole::Fixed},{"moving-hook",{},mechanisms::FlexibilityRole::Moving},
        {"trim",kernel::FaceReference{"trim","trimmed-coil-end",{}},mechanisms::FlexibilityRole::Deforming}};
    return d;
}
}
int main(){try {
    auto a=spring(),b=spring();b.kind=mechanisms::FlexibilityKind::LeafSpring;b.body_id="leaf-body";b.name="Leaf spring";
    b.bend_plane=kernel::FaceReference{"leaf-plane","plane",{}};b.lower=-60;b.upper=90;
    const std::vector<document::BodyFlexibilityDefinition> rows{a,b};
    const auto encoded=document::flexibility_definitions_json(rows);
    check(document::flexibility_definitions_from_json(nlohmann::json::parse(encoded.dump()))==rows,"Flexibility identity, frame, roles or limits changed");
    // Missing source objects remain structurally valid for repair; the resolver
    // later reports availability without deleting the native definition.
    auto lost=a;lost.body_id="removed-body";lost.fixed_point.owner_id="deleted-point";
    check(document::flexibility_definitions_from_json(document::flexibility_definitions_json({lost})).front()==lost,"Reference loss discarded the last valid frame");
    auto copied=encoded;document::remap_document_identity(copied,"part","copy");
    const auto copy=document::flexibility_definitions_from_json(copied);
    check(copy[0].fixed_point.owner_id=="copy:origin"&&copy[0].regions==a.regions&&copy[0].input_id==a.input_id&&copy[0].last_frame==a.last_frame,"Document copy changed authored flexibility or lost a local reference");
    for(int variant=0;variant<9;++variant) {
        auto bad=a;
        switch(variant){
        case 0:bad.lower=-70;break;
        case 1:bad.lower=.1;break;
        case 2:bad.upper=-.1;break;
        case 3:bad.last_frame.rotation[0]=2;break;
        case 4:bad.nominal_length=std::numeric_limits<double>::quiet_NaN();break;
        case 5:bad.regions.clear();break;
        case 6:bad.fixed_point.instance_path="external";break;
        case 7:bad.regions.push_back(bad.regions[0]);break;
        case 8:bad.moving_point=bad.fixed_point;break;
        }
        rejected([&]{static_cast<void>(document::flexibility_definitions_json({bad}));});
    }
    rejected([&]{static_cast<void>(document::flexibility_definitions_json({a,a}));});
    auto same_body=b;same_body.body_id=a.body_id;
    rejected([&]{static_cast<void>(document::flexibility_definitions_json({a,same_body}));});
    auto bad_input=b;bad_input.input_id=a.input_id;
    rejected([&]{static_cast<void>(document::flexibility_definitions_json({a,bad_input}));});
    b.bend_plane.reset();rejected([&]{static_cast<void>(document::flexibility_definitions_json({b}));});
    for(const auto* field:{"input_id","fixed_point","regions","frame"}) {
        auto bad=encoded;bad[0].erase(field);rejected([&]{static_cast<void>(document::flexibility_definitions_from_json(bad));});
    }
    a.lower.reset();a.upper.reset();check(document::flexibility_definitions_from_json(document::flexibility_definitions_json({a})).front()==a,"Optional limits changed");
    for(const auto* unit:{"mm","in"}) {
        auto part=document::PartDocument::create_default();part.document_units["Length"]=unit;
        const auto initial=part.serialized();document::DocumentSession session(part);
        part.flexibility={a};const auto with_control=part.serialized();
        // Family bounds allocate two persistent dimension identities. Compare
        // motion metadata with the same reserved IDs, not an earlier registry.
        auto nominal=part;nominal.synchronize_dimension_identifiers();nominal.flexibility.clear();
        const auto reserved=nominal.serialized();
        auto authored=with_control;authored["flexibility"]=initial.at("flexibility");
        authored["dimension_identifiers"]=initial.at("dimension_identifiers");
        authored["calculation_definition_fingerprint"]=initial.at("calculation_definition_fingerprint");
        check(authored==initial,"Flexibility changed unrelated authored data");
        const auto& entries=with_control.at("dimension_identifiers").at("entries");
        check(entries.size()==2&&entries[0].at("owner")==a.id&&entries[1].at("owner")==a.id&&
            entries[0].at("key")=="parameter:flexibility_lower"&&entries[1].at("key")=="parameter:flexibility_upper",
            "Flexibility bounds lost their persistent Family identities");
        check(reserved.at("calculation_definition_fingerprint")==with_control.at("calculation_definition_fingerprint"),"Flexibility invalidated nominal material calculation");
        auto changed_limits=part;changed_limits.flexibility.front().lower=-20;changed_limits.flexibility.front().upper=40;
        const auto changed=changed_limits.serialized();
        check(changed.at("dimension_identifiers")==with_control.at("dimension_identifiers")&&
            changed.at("calculation_definition_fingerprint")==with_control.at("calculation_definition_fingerprint"),
            "Editing flexibility bounds changed identities or nominal calculation");
        const auto* boundaries=&session.calculated_boundaries();const auto calls=kernel::body_calculation_count.load();
        session.commit_metadata(part);check(session.document().flexibility==part.flexibility,"Part commit lost flexibility");
        check(&session.calculated_boundaries()==boundaries&&kernel::body_calculation_count.load()==calls,
            "Flexibility metadata commit replaced or recalculated nominal material");
        check(session.undo()&&session.document().flexibility.empty(),"Part flexibility Undo failed");
        check(session.redo()&&session.document().flexibility==part.flexibility,"Part flexibility Redo failed");
        const auto folder=std::filesystem::current_path()/"build/verification/flexibility-native-storage-1208";
        std::filesystem::create_directories(folder);const auto file=folder/(part.document_id+".prtz");
        part.save(file);const auto reopened=document::PartDocument::load(file);
        check(reopened.serialized()==with_control,"Native Part save/reopen changed flexibility or nominal document");
        auto historical=with_control;historical["format_version"]=81;historical.erase("flexibility");
        rejected([&]{static_cast<void>(document::PartDocument::from_serialized(historical));});
        auto missing=with_control;missing.erase("flexibility");
        rejected([&]{static_cast<void>(document::PartDocument::from_serialized(missing));});
        const auto before=session.document().serialized();auto broken=session.document();
        broken.flexibility.front().nominal_length=0;
        rejected([&]{session.commit_metadata(broken);});
        check(session.document().serialized()==before,"Invalid definition modified its Part session");
    }
    std::cout<<"Flexibility definitions: exact JSON roundtrip, roles, local references, copy namespace, retained missing source, limits and structural rejection passed\n";
    std::cout<<"Native Part: mm/in roundtrip, reserved Family identities, metadata fingerprint, Undo/Redo, legacy/missing-data rejection and atomic invalid commit passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
