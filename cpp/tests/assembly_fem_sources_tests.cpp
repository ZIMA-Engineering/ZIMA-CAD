#include "profile_solid_fixture.hpp"
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/assembly_fem_operations.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/component_source.hpp>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <iostream>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejected(F action){bool failed=false;try{action();}catch(const std::invalid_argument&){failed=true;}check(failed,"Unavailable/stale FEM source accepted");}
void near(double a,double b){if(std::abs(a-b)>=1e-8){std::cerr<<"Actual "<<a<<", expected "<<b<<'\n';throw std::runtime_error("Placed exact solid equation failed");}}
struct Fixture {
    document::PartDocument part=document::PartDocument::create_default();
    std::vector<kernel::BodyResult> boundaries;
    std::string first,second,boolean;
    Fixture(bool joined=false) {
        auto a=test::rectangular_feature(part,{2,2,2}),b=test::rectangular_feature(part,{2,2,2});
        part.history={a,b};document::BodyHistoryGraph graph;
        first=graph.create_body("First");graph.insert({document::PartHistoryKind::Feature,a.id});
        second=graph.create_body("Second");graph.insert({document::PartHistoryKind::Feature,b.id});
        auto shifted=*graph.find(second);shifted.scope.placement.x=4;graph.update_body(shifted);
        if(joined)boolean=graph.create_boolean("Disconnected union",kernel::BodyCombination::Add,first,second);
        part.set_body_history(graph);part.physical_parameters={{"YOUNG_MODULUS","2000"},{"POISSON_RATIO","0"}};
        part.physical_parameter_units={{"YOUNG_MODULUS","MPa"}};
        kernel::OcctKernel kernel;boundaries=kernel.evaluate_history(part.kernel_operations());
        check(boundaries.back().calculation_errors.empty(),"Source fixture calculation failed");
    }
    auto occurrence() const {return assembly::AssemblyDocument::create_part_occurrence("Multi",part.document_id,{},document::component_source(part,boundaries));}
};
assembly::FemStudy study(const std::vector<assembly::FemSourceSelection>& sources) {
    assembly::FemStudy value;value.name="Selection";value.sources=sources;return value;
}
void pattern_member() {
    Fixture source;workspace::Workspace live;live.add_part(source.part,source.boundaries);
    auto doc=assembly::AssemblyDocument::create_default();
    auto seed=source.occurrence();seed.placement.x=10;seed.grounded=true;
    auto group=assembly::AssemblyDocument::create_part_occurrence("Pattern",seed.source_document_id,{},{});
    group.derived_copy=document::DerivedCopyParameters{{seed.occurrence_id},{{},group.occurrence_id+":origin","origin:axis:z"}};
    auto& p=group.derived_copy->pattern.emplace();p.circular=true;p.full_circle=true;p.count=4;
    doc.components={seed,group};doc.synchronize_history();kernel::OcctKernel k;doc.calculate_derived_copies(k);
    const auto copy=doc.components.back().nested_snapshot.at(0).occurrence_id;
    live.add_assembly(doc);
    const auto path=assembly::InstancePath{{group.occurrence_id,copy}}.encoded();
    auto selection=study({{path,source.part.document_id,source.first}});
    const auto resolved=workspace::read_assembly_fem_sources(live,doc.document_id,selection);
    check(resolved.bodies.size()==1&&resolved.bodies[0].source.instance_path==path,"Pattern FEM source identity");
    check(workspace::assembly_fem_sources_current(live,doc.document_id,selection,resolved),"Pattern FEM source cache");
    const auto published=workspace::assembly_fem_published_bodies(live,doc.document_id);
    check(published.size()==8,"Missing pattern members in published Bodies");
    GProp_GProps props;BRepGProp::VolumeProperties(kernel::read_calculated_body_shape(resolved.bodies[0].placed),props);
    near(props.Mass(),8);near(props.CentreOfMass().X(),0);near(props.CentreOfMass().Y(),10);
}
void multibody_and_nested() {
    Fixture source;workspace::Workspace live;live.add_part(source.part,source.boundaries);
    auto nested=assembly::AssemblyDocument::create_default();auto child=source.occurrence();child.placement.x=3;child.placement.rotation_z=90;
    nested.components.push_back(child);live.add_assembly(nested);
    auto top=assembly::AssemblyDocument::create_default();auto a=source.occurrence(),b=source.occurrence();
    b.placement.x=10;b.visible=false;
    auto sub=assembly::AssemblyDocument::create_assembly_occurrence("Sub",nested.document_id,{},nested);
    sub.placement.y=7;sub.placement.rotation_z=90;top.components={a,b,sub};live.add_assembly(top);
    const auto count=kernel::body_calculation_count.load();
    const auto candidates=workspace::assembly_fem_source_candidates(live,top.document_id);
    check(candidates.size()==3,"Hidden or nested Part missing from candidates");
    const auto path_a=assembly::InstancePath{{a.occurrence_id}}.encoded();
    const auto path_b=assembly::InstancePath{{b.occurrence_id}}.encoded();
    const auto path_sub=assembly::InstancePath{{sub.occurrence_id,child.occurrence_id}}.encoded();
    auto all=study({{path_a,source.part.document_id,{}},{path_b,source.part.document_id,source.second},
        {path_sub,source.part.document_id,source.first}});
    auto resolved=workspace::read_assembly_fem_sources(live,top.document_id,all);
    check(workspace::assembly_fem_sources_current(live,top.document_id,all,resolved),"Fresh sources failed the display cache check");
    const auto published=workspace::assembly_fem_published_bodies(live,top.document_id);
    check(published.size()==6&&!published.front().body_name.empty(),"Published Body selection lost hidden/nested Bodies or authored labels");
    check(resolved.bodies.size()==4,"Whole Part/specific Body expansion failed");
    for(std::size_t i=0;i<resolved.bodies.size();++i) {
        const auto& body=resolved.bodies[i];
        check(body.material.properties==source.part.physical_parameters,"Source Part material changed between Bodies");
        check(body.local->kernel_shape==source.boundaries.back().body_outputs.at(body.source.body_id)->kernel_shape,"Source native archive was changed");
        auto face=body.local->kernel_faces.front().reference;face.instance_path=body.source.instance_path;
        const auto native=kernel::read_calculated_body_topology(body.placed,{face});
        check(!native.referenced_shapes.front().empty(),"Placed occurrence lost native face identity");
        GProp_GProps props;BRepGProp::VolumeProperties(native.shape,props);near(props.Mass(),8);
        if(i==2){near(props.CentreOfMass().X(),14);near(props.CentreOfMass().Y(),0);}
        if(i==3){near(props.CentreOfMass().X(),0);near(props.CentreOfMass().Y(),10);}
    }
    // Both repeated Parts have the same local face ID, but independent paths.
    check(resolved.bodies[1].source.body_id==resolved.bodies[2].source.body_id&&
        resolved.bodies[1].placed->kernel_faces.front().reference!=resolved.bodies[2].placed->kernel_faces.front().reference,
        "Repeated Parts share condition identity");
    const auto revision=live.open_assembly(top.document_id)->session.revision();
    check(kernel::body_calculation_count.load()==count&&live.open_assembly(top.document_id)->session.revision()==revision,"Source preparation recalculated or committed CAD");
    auto updated=live.open_part(source.part.document_id)->session.document();updated.physical_parameters["YOUNG_MODULUS"]="3000";
    auto graph=updated.body_history;
    auto custom=*graph.find(source.second);
    document::MaterialData assigned;
    assigned.properties={{"MATERIAL_NAME","Fixture"},{"YOUNG_MODULUS","71000"},{"POISSON_RATIO","0.33"}};
    assigned.units={{"YOUNG_MODULUS","MPa"},{"POISSON_RATIO","1"}};
    custom.material_override=assigned;
    graph.update_body(custom);
    updated.set_body_history(graph);
    live.open_part(source.part.document_id)->session.commit_metadata(updated);
    check(workspace::assembly_fem_sources_current(live,top.document_id,all,resolved),"A material edit invalidated reusable geometry");
    check(workspace::assembly_fem_current_material(live,resolved.bodies.front()).properties.at("YOUNG_MODULUS")=="3000","Display cache ignored an unsaved material edit");
    resolved=workspace::read_assembly_fem_sources(live,top.document_id,all);
    check(resolved.bodies.back().material.properties.at("YOUNG_MODULUS")=="3000","Unsaved open Part material was ignored");
    for(const auto& b:resolved.bodies) {
        const auto expected=b.source.body_id==source.second?"71000":"3000";
        check(b.material.properties.at("YOUNG_MODULUS")==expected &&
            workspace::assembly_fem_current_material(live,b).properties.at("YOUNG_MODULUS")==expected,
            "Repeated or nested Body lost its own material");
    }
    auto changed=source.boundaries;auto body=changed.back().body_outputs.at(source.first).get();body.source_fingerprint+="-changed";
    changed.back().body_outputs[source.first]=std::move(body);live.open_part(source.part.document_id)->session.update_calculated_boundaries(changed);
    check(!workspace::assembly_fem_sources_current(live,top.document_id,all,resolved),"Changed source geometry reused an old FEM mesh");
    rejected([&]{workspace::read_assembly_fem_sources(live,top.document_id,all);});
    live.open_part(source.part.document_id)->session.update_calculated_boundaries(source.boundaries);
    auto wrong=all;wrong.sources[0].source_document_id="replacement";
    rejected([&]{workspace::read_assembly_fem_sources(live,top.document_id,wrong);});
    auto next=live.open_assembly(top.document_id)->session.document();next.components[0].suppressed=true;
    live.open_assembly(top.document_id)->session.commit(next);
    check(!workspace::assembly_fem_sources_current(live,top.document_id,all,resolved),"Suppressed occurrence reused an old FEM mesh");
    rejected([&]{workspace::read_assembly_fem_sources(live,top.document_id,all);});
    check(live.open_assembly(top.document_id)->session.undo(),"Suppression Undo failed");
    check(workspace::read_assembly_fem_sources(live,top.document_id,all).bodies.size()==4,"Source did not recover after Undo");
    auto moved=live.open_assembly(nested.document_id)->session.document();moved.components[0].placement.y=2;
    live.open_assembly(nested.document_id)->session.commit(moved);
    check(!workspace::assembly_fem_sources_current(live,top.document_id,all,resolved),"Changed nested placement reused an old FEM mesh");
    rejected([&]{workspace::read_assembly_fem_sources(live,top.document_id,all);});
    check(live.open_assembly(nested.document_id)->session.undo(),"Nested placement Undo failed");
    check(workspace::read_assembly_fem_sources(live,top.document_id,all).bodies.size()==4,"Nested source did not recover after Undo");
}
void boolean_result() {
    Fixture source(true);workspace::Workspace live;live.add_part(source.part,source.boundaries);
    auto top=assembly::AssemblyDocument::create_default();auto occurrence=source.occurrence();top.components={occurrence};live.add_assembly(top);
    const auto path=assembly::InstancePath{{occurrence.occurrence_id}}.encoded();
    const auto candidates=workspace::assembly_fem_source_candidates(live,top.document_id);
    check(candidates.size()==1&&candidates[0].bodies==std::vector<std::string>{source.boolean},"Whole Part includes consumed Boolean inputs");
    const auto value=workspace::read_assembly_fem_sources(live,top.document_id,study({{path,source.part.document_id,{}}}));
    check(value.bodies.size()==1&&value.bodies[0].source.body_id==source.boolean,"Boolean output identity lost");
    GProp_GProps props;BRepGProp::VolumeProperties(kernel::read_calculated_body_shape(value.aggregate),props);near(props.Mass(),16);
    rejected([&]{workspace::read_assembly_fem_sources(live,top.document_id,study({{path,source.part.document_id,source.first}}));});
}
void condition_transactions() {
    Fixture source;workspace::Workspace live;live.add_part(source.part,source.boundaries);
    auto doc=assembly::AssemblyDocument::create_default();auto occurrence=source.occurrence();doc.components={occurrence};live.add_assembly(doc);
    const auto path=assembly::InstancePath{{occurrence.occurrence_id}}.encoded();
    auto value=study({{path,source.part.document_id,{}}});
    auto edit=workspace::prepare_assembly_fem_edit(live,doc.document_id);value.id=edit.study_id;
    check(workspace::commit_assembly_fem(live,edit,value),"Study creation failed");
    edit=workspace::prepare_assembly_fem_edit(live,doc.document_id,value.id);
    auto sources=workspace::read_assembly_fem_sources(live,doc.document_id,value);
    const auto face=sources.bodies[0].placed->kernel_faces.front().reference;
    document::FemCondition fixed;fixed.id="fixed";fixed.name="Face support";fixed.region=document::FemRegionKind::Surface;
    fixed.references={{face.owner_id,face.semantic_key,face.instance_path}};
    assembly::FemStudyCondition condition{fixed,{sources.bodies[0].source}};
    const auto count=kernel::body_calculation_count.load();
    check(workspace::commit_assembly_fem_condition(live,edit,condition),"Condition creation failed");
    edit=workspace::prepare_assembly_fem_edit(live,doc.document_id,value.id);
    check(!workspace::commit_assembly_fem_condition(live,edit,condition),"Unchanged condition OK committed");
    auto wrong=condition;wrong.targets={sources.bodies[1].source};
    auto& session=live.open_assembly(doc.document_id)->session;const auto revision=session.revision();
    rejected([&]{workspace::commit_assembly_fem_condition(live,edit,wrong);});
    check(session.revision()==revision,"Invalid target changed the live Assembly");
    workspace::ModelingConfirmation confirmation;
    {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,doc.document_id);
        rejected([&]{workspace::commit_assembly_fem_condition(live,edit,wrong);});
        check(attempt.failed(),"First failed OK was not retained privately");
    }
    auto both=wrong;both.targets={sources.bodies[0].source,sources.bodies[1].source};
    {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,doc.document_id);
        check(workspace::commit_assembly_fem_condition(live,edit,both),"Replacing the target did not validate the actual new domain");
        check(!attempt.accepted(),"Changing targets reused an unrelated failure acknowledgement");
    }
    check(session.document().fem_studies[0].conditions[0].definition.calculation_error.empty(),"Repaired target retained the old error");
    check(session.undo(),"Target replacement Undo failed");edit=workspace::prepare_assembly_fem_edit(live,doc.document_id,value.id);
    {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,doc.document_id);
        rejected([&]{workspace::commit_assembly_fem_condition(live,edit,wrong);});
    }
    {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,doc.document_id);
        check(workspace::commit_assembly_fem_condition(live,edit,wrong)&&attempt.accepted(fixed.id),"Second unchanged failed OK was not committed as unresolved");
    }
    check(!session.document().fem_studies[0].conditions[0].definition.calculation_error.empty(),"Unresolved condition lost its diagnostic");
    check(session.undo()&&session.document().fem_studies[0].conditions[0]==condition,"Failed condition Undo changed the original definition");
    edit=workspace::prepare_assembly_fem_edit(live,doc.document_id,value.id);
    check(workspace::erase_assembly_fem_condition(live,edit,fixed.id)&&session.document().fem_studies[0].conditions.empty(),"Condition deletion failed");
    check(session.undo()&&session.document().fem_studies[0].conditions[0]==condition,"Condition deletion Undo failed");
    check(kernel::body_calculation_count.load()==count,"Condition metadata regenerated CAD");
}
void missing_result_domains() {
    Fixture source;kernel::OcctKernel kernel;
    const auto& original=source.boundaries.back();
    const std::array transformed{
        kernel.subtract_bodies(original,original.body_outputs.at(source.first),{},{}),
        kernel.mirror_body(original,{{10,0,0},{1,0,0}},"mirrored-part")};
    for(const auto& geometry:transformed) {
        check(geometry.solid_present&&!geometry.kernel_shape.empty(),"Derived source fixture has no exact material");
        workspace::Workspace live;live.add_part(source.part,source.boundaries);
        auto top=assembly::AssemblyDocument::create_default();auto occurrence=source.occurrence();
        occurrence.calculated_source=geometry;top.components={occurrence};live.add_assembly(top);
        const auto count=kernel::body_calculation_count.load();
        const auto path=assembly::InstancePath{{occurrence.occurrence_id}}.encoded();
        check(workspace::assembly_fem_source_candidates(live,top.document_id).empty(),"Missing native Body domains were offered as FEM material");
        rejected([&]{workspace::read_assembly_fem_sources(live,top.document_id,study({{path,source.part.document_id,{}}}));});
        rejected([&]{workspace::read_assembly_fem_sources(live,top.document_id,study({{path,source.part.document_id,source.first}}));});
        check(kernel::body_calculation_count.load()==count,"Rejected derived source recalculated uncut material");
    }
}
void closed_source_confirmation() {
    Fixture source;
    const auto file=std::filesystem::temp_directory_path()/("assembly-fem-source-"+kernel::make_stable_id()+".prtz");
    struct RemoveFixture{std::filesystem::path path;~RemoveFixture(){std::error_code error;std::filesystem::remove(path,error);}} cleanup{file};
    source.part.save(file,source.boundaries);
    workspace::Workspace live;auto doc=assembly::AssemblyDocument::create_default();auto occurrence=source.occurrence();
    occurrence.source_path=file;doc.components={occurrence};live.add_assembly(doc);
    const auto path=assembly::InstancePath{{occurrence.occurrence_id}}.encoded();
    auto edit=workspace::prepare_assembly_fem_edit(live,doc.document_id);auto value=study({{path,source.part.document_id,{}}});value.id=edit.study_id;
    check(workspace::commit_assembly_fem(live,edit,value),"Closed source study creation failed");
    edit=workspace::prepare_assembly_fem_edit(live,doc.document_id,value.id);
    const auto sources=workspace::read_assembly_fem_sources(live,doc.document_id,value);
    const auto face=sources.bodies[0].placed->kernel_faces.front().reference;
    document::FemCondition fixed;fixed.id="closed-support";fixed.name="Closed source support";fixed.region=document::FemRegionKind::Surface;
    fixed.references={{face.owner_id,face.semantic_key,face.instance_path}};
    const assembly::FemStudyCondition wrong{fixed,{sources.bodies[1].source}};
    workspace::ModelingConfirmation confirmation;
    const auto fail=[&] {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,doc.document_id);
        rejected([&]{workspace::commit_assembly_fem_condition(live,edit,wrong);});
        check(attempt.failed()&&!attempt.accepted(),"Changed closed source reused a failed-result acknowledgement");
    };
    fail();const auto modified=std::filesystem::last_write_time(file);
    source.part.physical_parameters["YOUNG_MODULUS"]="3000";source.part.save(file,source.boundaries);
    std::filesystem::last_write_time(file,modified+std::chrono::seconds(1));fail();
    workspace::ModelingConfirmationAttempt attempt(confirmation,live,doc.document_id);
    check(workspace::commit_assembly_fem_condition(live,edit,wrong)&&attempt.accepted(fixed.id),"Unchanged closed-source failure did not acknowledge on retry");
}
}
int main(){try{pattern_member();multibody_and_nested();boolean_result();condition_transactions();missing_result_domains();closed_source_confirmation();std::cout<<"Assembly FEM sources: multibody/Boolean selection, repeated/nested placement, native reference identity, source material, stale/suppressed/derived-domain rejection and open/closed-source condition transactions passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
