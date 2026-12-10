#include "profile_solid_fixture.hpp"
#include <zima/document/pattern_path.hpp>
#include <zima/document/derived_copy_json.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/workspace/derived_copy_operations.hpp>
#include <zima/workspace/assembly_history_operations.hpp>
#include <zima/document/pattern_dimensions.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/command_host/host.hpp>
#include <iostream>
#include <numbers>
using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b){if(!std::isfinite(a)||std::abs(a-b)>1e-6)throw std::runtime_error("Expected "+std::to_string(b)+", got "+std::to_string(a));}
sketcher::Sketch circle() {
    auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
    static_cast<void>(sketch.add_circle(0,0,30));return sketch;
}
document::DerivedCopyParameters definition() {
    document::DerivedCopyParameters copy;copy.pattern=kernel::PatternRequest{};
    copy.pattern->path=kernel::PlanarPatternRequest{};copy.pattern->count=4;
    copy.path_sketch=circle().serialized();return copy;
}
void native_geometry() {
    kernel::OcctKernel engine;test::ProfilePrism stock{2,4,6};stock.translation={29,-2,-3};
    const auto source=engine.evaluate_history({{"source",stock}}).back();
    for(bool follow:{false,true})for(bool reverse:{false,true}) {
        auto copy=definition();copy.pattern->path->follow_tangent=follow;copy.pattern->path->reversed=reverse;
        document::resolve_pattern_path(copy,"route",{},{});
        const auto p=kernel::validated_pattern(*copy.pattern);
        near(p.path->stations.front().point.x,30);near(p.path->stations.front().point.y,0);
        const auto result=engine.pattern_body(source,p,"copies");
        near(result.volume,144);near(result.surface_area,3*source.surface_area);
        check(result.volume_integrals.has_value(),"Path copies lost mass integrals");
        near(result.volume_integrals->centroid.x,-10);near(result.volume_integrals->centroid.y,0);
        for(unsigned i=1;i<4;++i) {
            const double angle=(reverse?-1.:1.)*i*std::numbers::pi/2;
            const auto center=kernel::pattern_point({30,0,0},p,i);
            near(center.x,30*std::cos(angle));near(center.y,30*std::sin(angle));near(center.z,0);
            const auto x=kernel::pattern_vector({1,0,0},p,i);
            near(x.x,follow?std::cos(angle):1);near(x.y,follow?std::sin(angle):0);near(x.z,0);
        }
        const auto persisted=nlohmann::json(copy).get<document::DerivedCopyParameters>();
        check(persisted==copy,"Path native definition round trip changed its frame or identity");
        auto excluded=p;excluded.excluded_copies={"copy-path-1"};
        const auto partial=engine.pattern_body(source,excluded,"copies");near(partial.volume,96);
        near(partial.volume_integrals->centroid.x,-15);near(partial.volume_integrals->centroid.y,reverse?15:-15);
        std::set<std::string> before,after;
        for(const auto& ref:result.mesh.original_references.triangle_references)
            if(ref.semantic_key.find("copy-path-2")!=std::string::npos)before.insert(ref.semantic_key);
        for(const auto& ref:partial.mesh.original_references.triangle_references)
            if(ref.semantic_key.find("copy-path-2")!=std::string::npos)after.insert(ref.semantic_key);
        check(!before.empty()&&before==after,"Exclusion changed surviving path face identities");
        excluded.excluded_copies={"copy-path-1","copy-path-2","copy-path-3"};
        near(engine.pattern_body(source,excluded,"copies").volume,0);
    }
    // Independent Sketch references use the exact authored axes, including a
    // rotated plane. Losing that source keeps the last resolved frames.
    auto sketch=circle();sketch.plane_reference_owner_id="external-plane";sketch.resolved_x_axis={0,1,0};sketch.resolved_y_axis={0,0,1};sketch.resolved_normal={1,0,0};
    const auto mesh=document::pattern_sketch_reference_geometry(sketch);kernel::ViewerReferenceGeometry refs;
    refs.edges=mesh.edges;refs.axes=mesh.axes;
    const auto selected=std::ranges::find_if(mesh.edges,[](const auto& edge){return !edge.construction&&kernel::is_placement_route_member(edge.reference.semantic_key);});
    check(selected!=mesh.edges.end(),"External path fixture has no authored edge");
    auto copy=definition();copy.path_sketch.clear();copy.reference={{},sketch.id,kernel::placement_route_key(selected->reference.semantic_key)};
    document::resolve_pattern_path(copy,"external",{},refs);
    near(copy.pattern->axis.x,1);near(copy.pattern->path->stations[1].point.z,30);
    const auto retained=copy.pattern;
    refs.edges.clear();bool rejected=false;try{document::resolve_pattern_path(copy,"external",{},refs);}catch(const std::exception&){rejected=true;}
    check(rejected&&!copy.reference_valid&&copy.pattern==retained,"Missing path reset the last valid frames");
    check(nlohmann::json(copy).get<document::DerivedCopyParameters>()==copy,"Unresolved native path lost its last frame");
}
void document_history() {
    kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();auto source=test::rectangular_feature(part,{2,4,6});
    for(auto& point:part.sketches.back().points)point.x+=30;
    document::BodyHistoryGraph graph;const auto body_id=graph.create_body("Path source");
    graph.insert({document::PartHistoryKind::Feature,source.id});part.history={source};part.set_body_history(graph);part.resolve_constructions();
    workspace::Workspace live;const auto id=part.document_id;
    auto initial=engine.evaluate_history(part.kernel_operations());near(initial.back().volume,48);
    live.add_part(part,std::move(initial));live.activate(id);
    auto edit=workspace::prepare_derived_copy_edit(live,id,{},true);auto draft=edit.initial;
    draft.parameters=definition();draft.parameters.source_ids={source.id};
    check(workspace::commit_derived_copy(live,engine,edit,draft),"Native path creation did not commit");
    auto& session=live.open_part(id)->session;
    near(session.calculated_boundaries().back().body_outputs.at(body_id)->volume,192);
    for(unsigned count:{7U,3U,5U}) {
        edit=workspace::prepare_derived_copy_edit(live,id,draft.id,true);auto value=edit.initial;
        value.parameters.pattern->count=count;
        check(workspace::commit_derived_copy(live,engine,edit,value),"Path count edit failed");
        near(session.calculated_boundaries().back().body_outputs.at(body_id)->volume,count*48);
        near(engine.evaluate_history(session.document().kernel_operations()).back().body_outputs.at(body_id)->volume,count*48);
    }
    const auto revision=session.revision();edit=workspace::prepare_derived_copy_edit(live,id,draft.id,true);
    check(!workspace::commit_derived_copy(live,engine,edit,edit.initial)&&session.revision()==revision,"Unchanged path created an edit");
    check(session.undo(),"Path Undo failed");near(session.calculated_boundaries().back().body_outputs.at(body_id)->volume,144);
    check(session.redo(),"Path Redo failed");near(session.calculated_boundaries().back().body_outputs.at(body_id)->volume,240);
    const auto file=std::filesystem::temp_directory_path()/(id+"-pattern-path.prtz");
    session.document().save(file,session.calculated_boundaries());
    const auto loaded=document::PartDocument::load(file);
    check(loaded.find_container(draft.id)->derived_copy==session.document().find_container(draft.id)->derived_copy,
        "Native path reopen changed its authored Sketch or reference");
    near(engine.evaluate_history(loaded.kernel_operations()).back().body_outputs.at(body_id)->volume,240);
    std::filesystem::remove(file);
    edit=workspace::prepare_derived_copy_edit(live,id,draft.id,true);auto invalid=edit.initial;
    invalid.parameters.pattern->path->full_path=false;invalid.parameters.pattern->path->spacing=1e6;
    workspace::ModelingConfirmation confirmation;const auto before=session.revision();bool rejected=false;
    {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);
        try{static_cast<void>(workspace::commit_derived_copy(live,engine,edit,invalid));}catch(const std::exception&){rejected=true;}
        check(rejected&&attempt.failed()&&session.revision()==before,"First failed path OK changed the document or skipped acknowledgement");
    }
    const auto calculations=kernel::body_calculation_count.load();
    {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);
        check(workspace::commit_derived_copy(live,engine,edit,invalid)&&attempt.accepted(draft.id),"Second unchanged path OK did not save its unresolved definition");
    }
    check(kernel::body_calculation_count.load()==calculations,"Second failed path OK recalculated geometry");
    check(!session.document().find_container(draft.id)->derived_copy.reference_valid,"Unresolved path was published as valid");
    check(session.undo(),"Unresolved path Undo failed");near(session.calculated_boundaries().back().body_outputs.at(body_id)->volume,240);
}
void assembly_history() {
    kernel::OcctKernel engine;auto source_part=document::PartDocument::create_default();
    auto feature_source=test::rectangular_feature(source_part,{2,4,6});
    for(auto& point:source_part.sketches.back().points)point.x+=30;
    source_part.history={feature_source};source_part.resolve_constructions();
    const auto boundaries=engine.evaluate_history(source_part.kernel_operations());const auto solid=boundaries.back();
    const auto source_file=std::filesystem::temp_directory_path()/(source_part.document_id+"-path-source.prtz");
    source_part.save(source_file,boundaries);
    for(bool external:{false,true}) {
        auto document=assembly::AssemblyDocument::create_default();
        auto component=assembly::AssemblyDocument::create_part_occurrence("Seed",source_part.document_id,source_file,solid);
        auto copy=assembly::AssemblyDocument::create_part_occurrence("Path copies",source_part.document_id,source_file,{});
        copy.derived_copy=definition();copy.derived_copy->source_ids={component.occurrence_id};
        auto sketch=circle();auto feature=document::PartDocument::create_sketch_container();sketch.owner_container_id=feature.id;
        document.sketches={sketch};document.sketch_containers={feature};
        if(external) {
            const auto refs=document::pattern_sketch_reference_geometry(sketch);
            const auto edge=std::ranges::find_if(refs.edges,[](const auto& e){return !e.construction&&kernel::is_placement_route_member(e.reference.semantic_key);});
            copy.derived_copy->path_sketch.clear();copy.derived_copy->reference={{},sketch.id,kernel::placement_route_key(edge->reference.semantic_key)};
        }
        document.components={component,copy};
        using Kind=assembly::AssemblyDocument::HistoryKind;
        document.history_order={{Kind::Sketch,feature.id},{Kind::Component,component.occurrence_id},{Kind::Component,copy.occurrence_id}};
        document.synchronize_history();document.calculate_derived_copies(engine);
        near(document.components.back().calculated_source->volume,144);
        workspace::validate_assembly_history_order(document);
        if(external) {
            auto reordered=document.history_order;std::swap(reordered.front(),reordered.back());bool rejected=false;
            try{workspace::validate_assembly_history_order(document,&reordered);}catch(const std::exception&){rejected=true;}
            check(rejected,"Assembly allowed Pattern before its layout Sketch");
        }
        const auto snapshot=document.components.back().calculated_source;
        static_cast<void>(document.build_scene());check(document.components.back().calculated_source.shares_with(snapshot),"Assembly display recalculated path copies");
        const auto file=std::filesystem::temp_directory_path()/(document.document_id+"-pattern-path.asmz");document.save(file);
        auto loaded=assembly::AssemblyDocument::load(file);std::filesystem::remove(file);
        check(loaded.components.back().derived_copy==document.components.back().derived_copy,"Assembly reopen changed path identity");
        loaded.components.back().derived_copy->pattern->excluded_copies={"copy-path-2"};loaded.calculate_derived_copies(engine);
        near(loaded.components.back().calculated_source->volume,96);
        workspace::Workspace live;const auto id=loaded.document_id,copy_id=loaded.components.back().occurrence_id;
        live.add_assembly(std::move(loaded));live.activate(id);
        auto edit=workspace::prepare_derived_copy_edit(live,id,copy_id,true);auto invalid=edit.initial;
        invalid.parameters.pattern->path->full_path=false;invalid.parameters.pattern->path->spacing=1e6;
        auto& session=live.open_assembly(id)->session;const auto revision=session.revision();
        workspace::ModelingConfirmation confirmation;bool rejected=false;
        {
            workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);
            try{static_cast<void>(workspace::commit_derived_copy(live,engine,edit,invalid));}catch(const std::exception&){rejected=true;}
            check(rejected&&attempt.failed()&&session.revision()==revision,"First Assembly path failure changed the document");
        }
        const auto calculations=kernel::body_calculation_count.load();
        {
            workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);
            check(workspace::commit_derived_copy(live,engine,edit,invalid)&&attempt.accepted(copy_id),"Assembly path failure did not persist after acknowledgement");
        }
        check(kernel::body_calculation_count.load()==calculations,"Repeated Assembly path failure calculated again");
        check(!session.document().find_occurrence(copy_id)->derived_copy->reference_valid,"Failed Assembly path remains valid");
        check(session.undo(),"Unresolved Assembly path Undo failed");near(session.document().find_occurrence(copy_id)->calculated_source->volume,96);
        check(session.redo(),"Unresolved Assembly path Redo failed");
        const auto failed_file=std::filesystem::temp_directory_path()/(id+"-unresolved-path.asmz");session.document().save(failed_file);
        const auto failed=assembly::AssemblyDocument::load(failed_file);std::filesystem::remove(failed_file);
        check(!failed.find_occurrence(copy_id)->derived_copy->reference_valid,"Unresolved Assembly path did not reopen");
    }
    std::filesystem::remove(source_file);
}
void whole_body_history() {
    kernel::OcctKernel engine;auto part=document::PartDocument::create_default();
    auto source=test::rectangular_feature(part,{2,4,6});for(auto& point:part.sketches.back().points)point.x+=30;
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Whole source");
    graph.insert({document::PartHistoryKind::Feature,source.id});graph.activate({});
    part.history={source};part.set_body_history(graph);part.resolve_constructions();
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,engine.evaluate_history(part.kernel_operations()));live.activate(id);
    auto edit=workspace::prepare_derived_copy_edit(live,id,{},true);auto value=edit.initial;
    value.parameters=definition();value.parameters.source_ids={body};
    check(edit.sources.body_id.empty()&&workspace::commit_derived_copy(live,engine,edit,value),"Whole-Body path creation failed");
    auto& session=live.open_part(id)->session;near(session.calculated_boundaries().back().body_outputs.at(value.id)->volume,144);
    for(double radius:{40.,20.,30.}) {
        edit=workspace::prepare_derived_copy_edit(live,id,value.id,true);value=edit.initial;
        auto sketch=sketcher::Sketch::from_serialized(value.parameters.path_sketch);sketch.circles.front().radius=radius;
        value.parameters.path_sketch=sketch.serialized();
        check(workspace::commit_derived_copy(live,engine,edit,value),"Whole-Body path Sketch edit failed");
        const auto& copy=*session.document().body_history.find(value.id)->derived_copy;
        near(copy.pattern->path->stations.front().point.x,radius);
        near(session.calculated_boundaries().back().body_outputs.at(value.id)->volume,144);
    }
    const auto file=std::filesystem::temp_directory_path()/(id+"-whole-body-path.prtz");session.document().save(file,session.calculated_boundaries());
    const auto loaded=document::PartDocument::load(file);std::filesystem::remove(file);
    near(engine.evaluate_history(loaded.kernel_operations()).back().body_outputs.at(value.id)->volume,144);
    check(session.undo(),"Whole-Body path Undo failed");near(session.document().body_history.find(value.id)->derived_copy->pattern->path->stations.front().point.x,20);
    check(session.redo(),"Whole-Body path Redo failed");near(session.document().body_history.find(value.id)->derived_copy->pattern->path->stations.front().point.x,30);
}
void external_route_edits() {
    kernel::OcctKernel engine;auto part=document::PartDocument::create_default();
    auto source=test::rectangular_feature(part,{2,4,6});for(auto& point:part.sketches.back().points)point.x+=30;
    auto layout=circle();auto feature=document::PartDocument::create_sketch_container();layout.owner_container_id=feature.id;
    document::BodyHistoryGraph graph;const auto body=graph.create_body("External route");
    graph.insert({document::PartHistoryKind::Feature,source.id});graph.insert({document::PartHistoryKind::Feature,feature.id});
    part.history={source,feature};part.sketches.push_back(layout);part.set_body_history(graph);part.resolve_constructions();
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,engine.evaluate_history(part.kernel_operations()));live.activate(id);
    auto edit=workspace::prepare_derived_copy_edit(live,id,{},true);auto value=edit.initial;
    value.parameters=definition();value.parameters.path_sketch.clear();value.parameters.source_ids={source.id};
    value.parameters.pattern->path->follow_tangent=false;
    value.parameters.reference={{},layout.id,"placement-route:circle:"+layout.circles.front().id};
    check(workspace::commit_derived_copy(live,engine,edit,value),"Existing Sketch path creation failed");
    auto& session=live.open_part(id)->session;
    for(double radius:{45.,20.,35.}) {
        check(workspace::mutate_document_sketch(live,id,layout.id,[&](auto& sketch){sketch.circles.front().radius=radius;}),
            "Source Sketch edit did not commit");
        static_cast<void>(workspace::regenerate_part(live,engine,id));
        const auto& copy=session.document().find_container(value.id)->derived_copy;
        near(copy.pattern->path->stations.front().point.x,radius);
        const auto& calculated=session.calculated_boundaries().back().body_outputs.at(body).get();
        near(calculated.volume,192);check(calculated.volume_integrals.has_value(),"Edited path mass properties missing");
        near(calculated.volume_integrals->centroid.x,30-radius);
        near(calculated.volume_integrals->centroid.y,0);near(calculated.volume_integrals->centroid.z,0);
        check(copy.reference.owner_id==layout.id&&copy.reference.semantic_key==value.parameters.reference.semantic_key,
            "Source Sketch edit changed the path identity");
    }
    const auto retained=session.document().find_container(value.id)->derived_copy.pattern;
    auto missing=session.document();missing.erase_history_object(feature.id);
    auto failed=workspace::calculate_part_with_resolved_references(engine,missing,&session.calculated_boundaries());
    check(!missing.find_container(value.id)->derived_copy.reference_valid&&
        missing.find_container(value.id)->derived_copy.pattern==retained,"Missing Sketch reset the last valid route frames");
    check(std::ranges::any_of(failed,[&](const auto& boundary){return boundary.calculation_errors.contains(value.id);}),
        "Missing Sketch was accepted as valid material");
    session.commit(std::move(missing),std::move(failed));
    const auto file=std::filesystem::temp_directory_path()/(id+"-missing-path.prtz");session.document().save(file,session.calculated_boundaries());
    const auto reopened=document::PartDocument::load(file);std::filesystem::remove(file);
    check(!reopened.find_container(value.id)->derived_copy.reference_valid&&reopened.find_container(value.id)->derived_copy.pattern==retained,
        "Native reopen lost unresolved route frames");
    check(session.undo(),"Deleted route Undo failed");static_cast<void>(workspace::regenerate_part(live,engine,id));
    check(session.document().find_container(value.id)->derived_copy.reference_valid,"Restored route did not repair its Pattern");
    near(session.calculated_boundaries().back().body_outputs.at(body)->volume,192);
}
void dimensions() {
    auto copy=definition();
    check(document::pattern_dimension_values(copy).size()==2,"Full path exposes manual spacing");
    check(document::assign_pattern_dimension(copy,"pattern:path:start",2),"Path start dimension missing");
    copy.pattern->path->full_path=false;
    check(document::assign_pattern_dimension(copy,"pattern:path:spacing",12),"Path spacing dimension missing");
    copy.value_locks.insert("pattern:path:spacing");bool rejected=false;
    try{document::assign_pattern_dimension(copy,"pattern:path:spacing",15);}catch(const std::exception&){rejected=true;}
    check(rejected&&copy.pattern->path->spacing==12,"Locked path spacing changed");
}
void command_roundtrip() {
    kernel::OcctKernel engine;auto part=document::PartDocument::create_default();
    auto source=test::rectangular_feature(part,{2,4,6});for(auto& point:part.sketches.back().points)point.x+=30;
    document::BodyHistoryGraph graph;const auto body=graph.create_body("CLI source");
    graph.insert({document::PartHistoryKind::Feature,source.id});part.history={source};part.set_body_history(graph);part.resolve_constructions();
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,engine.evaluate_history(part.kernel_operations()));live.activate(id);
    auto directory=std::filesystem::temp_directory_path();command_host::Host host(live,engine,directory);
    const auto run=[&](const char* command,commands::Json arguments) {
        auto result=host.execute({{"command",command},{"arguments",std::move(arguments)}});
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);return result.data;
    };
    const auto object=run("pattern.create",{{"source",source.id},{"mode","path"},{"count",4},
        {"path",{{"sketch",commands::Json::parse(circle().serialized())},{"plane",{{"owner",body+":origin"},{"key","origin:plane:xy"},{"offset_mm",0}}}}}}).at("object").get<std::string>();
    auto& session=live.open_part(id)->session;near(session.calculated_boundaries().back().body_outputs.at(body)->volume,192);
    const auto queried=run("pattern.get",{{"object",object}}).at("pattern");
    check(queried.at("mode")=="path","CLI path mode not exposed");
    check(!run("pattern.set",{{"object",object},{"path",queried.at("path")}}).at("changed").get<bool>(),"Query-to-input path round trip changed the definition");
    run("pattern.set",{{"object",object},{"count",3}});near(session.calculated_boundaries().back().body_outputs.at(body)->volume,144);
    for(const auto args:{commands::Json{{"angle_degrees",45}},commands::Json{{"path",{{"start_mm",-1}}}},
            commands::Json{{"path",{{"full_path",false},{"spacing_mm",1e6}}}}}) {
        const auto revision=session.revision();auto value=args;value["object"]=object;
        check(!host.execute({{"command","pattern.set"},{"arguments",value}}).ok&&session.revision()==revision,"Invalid path command changed the document");
    }
}
}
int main(){
#ifdef _WIN32
    _putenv_s("ZIMA_CPP_EAGER_ANALYSIS","1");
#else
    setenv("ZIMA_CPP_EAGER_ANALYSIS","1",1);
#endif
    try{std::cerr<<"native geometry\n";native_geometry();std::cerr<<"document history\n";document_history();std::cerr<<"whole Body history\n";whole_body_history();std::cerr<<"assembly history\n";assembly_history();std::cerr<<"external route edits\n";external_route_edits();dimensions();std::cerr<<"commands\n";command_roundtrip();std::cout<<"Planar Pattern native geometry, exact references and history passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
