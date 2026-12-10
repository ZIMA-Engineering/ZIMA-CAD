#include "profile_command_fixture.hpp"
#include "profile_request_fixture.hpp"
#include "body_measurement_fixture.hpp"
#include "failed_history_measurement_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/interchange/step_model.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/placement_json.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace zima;
using commands::Json;
namespace fs=std::filesystem;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
commands::Result run(command_host::Host& host,const std::string& command,Json args=Json::object()) {
    auto result=host.execute({{"command",command},{"arguments",std::move(args)}});
    if(!result.ok)throw std::runtime_error(command+": "+result.code+": "+result.message);return result;
}
void volume(const kernel::OcctKernel& engine,const workspace::PartState& state,double expected) {
    const auto actual=test::measured_volume(engine,state.session.calculated_boundaries().back());
    if(std::abs(actual-expected)>1e-6)throw std::runtime_error("Expected volume "+std::to_string(expected)+", got "+std::to_string(actual));
}
void verify_failed_cursor(const kernel::OcctKernel& kernel,const fs::path& directory) {
    for(bool following_cut:{false,true}) {
        auto doc=test::failed_history_measurement(following_cut);
        auto calculated=workspace::calculate_part_with_resolved_references(kernel,doc);
        require(calculated.back().calculation_errors.size()==1,"Cursor fixture must contain a real failed material operation");
        const auto errors=calculated.back().calculation_errors;
        const auto body=doc.body_history.bodies().front().scope.id;
        const auto end=doc.body_history.find(body)->entries.size();
        const auto file=directory/(following_cut?"failed-cursor-after-cut.prtz":"failed-cursor-final.prtz");
        doc.save(file,calculated);calculated.clear();doc=document::PartDocument::load(file,&calculated);
        workspace::Workspace live;const auto id=doc.document_id;live.add_part(doc,calculated);
        auto& session=live.open_part(id)->session;
        static_cast<void>(workspace::activate_part_body(live,id,body));
        for(int pass=0;pass<2;++pass)for(const auto cursor:{std::size_t{1},std::size_t{3},end}) {
            static_cast<void>(workspace::set_body_history_cursor(live,kernel,id,cursor,body));
            require(session.document().body_history.find(body)->cursor==cursor,"Failed material prevented history movement");
            require(session.calculated_boundaries().back().calculation_errors==errors,"History movement discarded the failed operation");
            require(!session.body_context_mesh().triangles.empty(),"Failed history movement lost retained input material");
        }
        require(session.undo()&&session.redo(),"Failed material cursor Undo/Redo failed");
        session.document().save(file,session.calculated_boundaries());
        calculated.clear();doc=document::PartDocument::load(file,&calculated);
        require(doc.body_history.find(body)->cursor==end&&calculated.back().calculation_errors==errors,
            "Failed material cursor lost its state on reopen");
    }
}
void verify_import_resolution(const kernel::OcctKernel& kernel,const fs::path& directory) {
    const auto path=directory/"reference-preparation.step";
    kernel.export_step({{test::profile_body(kernel,{10,10,10}),{},{}}},path.string());
    auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},path);
    auto source=imported.document;
    auto no_sketch=source;no_sketch.reference_errors.emplace("retired-profile","Old reference error");
    require(workspace::refresh_sketch_external_references(no_sketch,imported.calculated)&&no_sketch.reference_errors.empty(),
        "A Part without Sketch consumers retained stale reference errors");
    require(!workspace::refresh_sketch_external_references(no_sketch,imported.calculated),
        "An unchanged Part without Sketch consumers reported a reference change");
    const auto first=source.body_history.bodies().front().scope.id;
    auto second_feature=document::PartDocument::create_imported_step_container(
        path,source.history.front().imported_step.component_path,"Second import");
    second_feature.imported_step=source.history.front().imported_step;
    source.history.push_back(second_feature);
    auto graph=source.body_history;
    const auto second=graph.create_body("Second import");
    graph.insert({document::PartHistoryKind::Feature,second_feature.id});source.set_body_history(graph);
    for(const bool rotated:{false,true}) {
        auto positioned=source;graph=positioned.body_history;auto first_body=*graph.find(first);
        first_body.scope.placement.references.clear();
        first_body.scope.placement.x=17;first_body.scope.placement.y=-9;first_body.scope.placement.z=4;
        if(rotated){
            first_body.scope.placement.rotation_x=first_body.scope.placement.absolute_rotation_x=23;
            first_body.scope.placement.rotation_z=first_body.scope.placement.absolute_rotation_z=41;
        }
        graph.update_body(first_body);positioned.set_body_history(graph);
        const auto previous=workspace::calculate_part(kernel,positioned);
        const auto& geometry=previous.back().mesh.original_references;
        const auto face=std::ranges::find_if(geometry.triangle_references,[&](const auto& ref) {
            return ref.owner_id==positioned.history.front().id&&ref.surface&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
        });
        require(face!=geometry.triangle_references.end(),"Import reference fixture has no source plane");
        for(const bool flip:{false,true})for(const double offset:{0.,-0.,2.,-2.}) {
            auto bounded=positioned;graph=bounded.body_history;auto target=*graph.find(second);
            document::ConstructionReference ref;ref.owner_id=face->owner_id;ref.semantic_key=face->semantic_key;
            ref.supports_offset=true;ref.offset=offset;ref.flip=flip;
            ref.orientation_role="front";ref.orientation_drives_rotation=true;
            target.scope.placement.references={ref};graph.update_body(target);bounded.set_body_history(graph);
            auto complete=bounded;
            auto expected=previous;
            bool settled=false;
            for(unsigned pass=0;pass<7;++pass) {
                expected=workspace::calculate_part(kernel,complete,&expected);
                const auto before_graph=complete.body_history;const auto before_history=complete.history;
                complete.resolve_constructions(expected.back().mesh.original_references);
                if(complete.body_history==before_graph&&complete.history==before_history){settled=true;break;}
            }
            require(settled,"Complete reference comparison did not converge");
            const auto actual=workspace::calculate_part_with_resolved_references(kernel,bounded,&previous);
            if(bounded.body_history!=complete.body_history||bounded.history!=complete.history) {
                std::cerr<<"Reference comparison rotated="<<rotated<<" flip="<<flip<<" offset="<<offset
                    <<" bounded="<<bounded.body_history.serialized()<<" complete="<<complete.body_history.serialized()<<'\n';
                for(std::size_t i=0;i<bounded.history.size();++i)
                    std::cerr<<"Feature placement "<<i<<" bounded="<<Json(bounded.history[i].placement).dump()
                        <<" complete="<<Json(complete.history[i].placement).dump()<<'\n';
            }
            require(bounded.body_history==complete.body_history&&bounded.history==complete.history,
                "Bounded import reference preparation changed resolved definitions");
            const auto& stored=bounded.body_history.find(second)->scope.placement.references.front();
            require(stored.flip==flip&&std::signbit(stored.offset)==std::signbit(offset),
                "Bounded import reference preparation changed a zero/contact side");
            require(document::serialize_body_result(actual.back())==document::serialize_body_result(expected.back()),
                "Bounded import reference preparation changed complete geometry, identity or properties");
        }
    }
}
void verify(const kernel::OcctKernel& kernel,fs::path directory) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Interaction interaction;options.interaction=[&]{return interaction;};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","bodies"}});const auto id=live.active_document_id();
    auto* state=live.open_part(id);
    const auto first=state->session.document().body_history.active_body_id();
    const auto first_box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","10"},{"height_mm","10"}}).data.at("container").get<std::string>();
    volume(kernel,*state,1000);
    const auto created=run(host,"body.create",{{"name","Tool"}}).data;
    const auto tool=created.at("body").get<std::string>();
    require(created.at("placement").at("x")==0 && created.at("placement").at("references").size()==5,"New Body is not fully attached to the Part origin");
    for(const auto& ref:created.at("placement").at("references"))require(ref.at("owner_id")==id+":origin","New Body references another object");
    const auto tool_box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","4"},{"width_mm","4"},{"height_mm","4"}}).data.at("container").get<std::string>();
    require(state->session.document().body_history.owner(first_box)->scope.id==first && state->session.document().body_history.owner(tool_box)->scope.id==tool,"Features crossed Body ownership");
    const auto before=state->session.revision();const auto* cache=state->session.calculated_boundaries().data();
    const auto info=run(host,"body.list").data;run(host,"body.get",{{"body",tool}});
    require(info.at("items").size()==2 && state->session.revision()==before && state->session.calculated_boundaries().data()==cache,"Body query changed calculated data");
    require(run(host,"body.set",{{"body",tool},{"name","Tool"}}).data.at("changed")==false && state->session.calculated_boundaries().data()==cache,"No-op Body properties recalculated");
    require(!host.execute({{"command","body.set"},{"arguments",{{"body",tool},{"name","   "}}}}).ok && state->session.revision()==before,"Empty name partly committed");
    require(!host.execute({{"command","body.set"},{"arguments",{{"body",tool},{"visible","false"}}}}).ok && state->session.revision()==before,"String bypassed typed visibility");
    run(host,"body.set",{{"body",tool},{"name","Tool renamed"},{"visible",false}});
    require(!state->session.document().body_history.find(tool)->visible,"Visibility not persisted");
    run(host,"undo");require(state->session.document().body_history.find(tool)->name=="Tool","Body edit did not participate in shared Undo");
    run(host,"redo");run(host,"body.set",{{"body",tool},{"visible",true}});
    {
        const auto geometry=state->session.calculated_boundaries().back();
        const auto visible=[&](const std::string& feature){
            const auto mesh=state->session.body_context_mesh();
            return std::ranges::any_of(mesh.triangle_references,[&](const auto& face){return face.owner_id==feature;});
        };
        for(const auto& active:{first,tool}) {
            run(host,"body.activate",{{"body",active}});
            require(visible(first_box)&&visible(tool_box),"Activation hid another visible Body");
        }
        run(host,"body.set",{{"body",first},{"visible",false}});
        for(const auto& active:{first,tool}) {
            run(host,"body.activate",{{"body",active}});
            require(!visible(first_box)&&visible(tool_box),"Activation revealed a hidden Body or hid its sibling");
            require(!state->session.document().body_history.find(first)->visible,"Activation changed stored visibility");
        }
        require(state->session.calculated_boundaries().back().kernel_shape==geometry.kernel_shape&&
            state->session.calculated_boundaries().back().source_fingerprint==geometry.source_fingerprint,
            "Activation or visibility regenerated body geometry");
        run(host,"body.set",{{"body",first},{"visible",true}});
    }
    {
        const auto original=state->session.document().body_history;
        auto calculated=state->session.calculated_boundaries();
        const auto* calculated_allocation=
            state->session.calculated_boundaries().data();
        const auto unchanged_geometry=[&]{
            const auto& current=state->session.calculated_boundaries();
            require(current.data()==calculated_allocation,
                "Body display metadata copied the immutable calculated cache");
            require(current.size()==calculated.size(),"Body display metadata changed history boundaries");
            for(std::size_t i=0;i<current.size();++i) {
                const bool shape=current[i].kernel_shape==calculated[i].kernel_shape;
                const bool fingerprint=current[i].source_fingerprint==calculated[i].source_fingerprint;
                const bool properties=current[i].physical_properties_current==calculated[i].physical_properties_current;
                if(!shape||!fingerprint||!properties)
                    throw std::runtime_error("Body visibility or cursor changed calculated geometry at boundary "+
                        std::to_string(i)+" (shape="+std::to_string(shape)+", fingerprint="+
                        std::to_string(fingerprint)+", properties="+std::to_string(properties)+")");
            }
        };
        const auto revision=state->session.revision();
        const auto hidden=run(host,"body.set",{{"body",first},{"visible",false}}).data;
        auto expected=original;auto hidden_body=*expected.find(first);hidden_body.visible=false;expected.update_body(hidden_body);
        require(hidden.at("changed")==true && hidden.at("body_calculated")==false &&
            state->session.revision()==revision+1 && state->session.document().body_history==expected,
            "Visibility did not change only the requested Body in one metadata transaction");
        unchanged_geometry();
        const auto same_revision=state->session.revision(),same_generation=state->session.data_generation();
        require(run(host,"body.set",{{"body",first},{"visible",false}}).data.at("changed")==false &&
            state->session.revision()==same_revision && state->session.data_generation()==same_generation && !host.change(),
            "No-op visibility created an Undo entry");
        require(!host.execute({{"command","body.set"},{"arguments",{{"body","missing"},{"visible",false}}}}).ok &&
            state->session.revision()==same_revision,"Invalid visibility target changed state");
        run(host,"save");std::vector<kernel::BodyResult> reopened;
        const auto saved=document::PartDocument::load(directory/"bodies.prtz",&reopened);
        require(saved.body_history==expected && !reopened.empty() && test::measured_volume(kernel,reopened.back())==test::measured_volume(kernel,calculated.back()),
            "Native save lost visibility, placement or calculated geometry");
        run(host,"undo");require(state->session.document().body_history==original,"Visibility Undo changed more than visibility");
        run(host,"redo");require(state->session.document().body_history==expected,"Visibility Redo failed");
        // Save analysis may replace the calculated packet with an equivalent
        // immutable snapshot. Metadata commits after that point must share it.
        calculated=state->session.calculated_boundaries();
        calculated_allocation=state->session.calculated_boundaries().data();
        run(host,"body.set",{{"body",first},{"visible",true}});
        const auto cursor=original.insertion_cursor();
        const auto cursor_revision=state->session.revision();
        const auto global=run(host,"body.cursor",{{"index",cursor}}).data;
        auto global_expected=original;global_expected.activate({});
        require(global.at("changed")==true && global.at("body_calculated")==false &&
            state->session.revision()==cursor_revision+1 && state->session.document().body_history==global_expected,
            "A global cursor at the same index did not atomically end Body activation");
        unchanged_geometry();
        run(host,"undo");require(state->session.document().body_history==original,"Global cursor Undo lost the active Body");
        run(host,"redo");
        const auto no_op_revision=state->session.revision();
        require(run(host,"body.cursor",{{"index",cursor}}).data.at("changed")==false &&
            state->session.revision()==no_op_revision && !host.change(),"Unchanged global cursor created an Undo entry");
        run(host,"body.activate",{{"body",tool}});
        const auto failed_revision=state->session.revision();const auto failed_graph=state->session.document().body_history;
        require(!host.execute({{"command","body.cursor"},{"arguments",{{"index",original.order().size()+1}}}}).ok &&
            state->session.revision()==failed_revision && state->session.document().body_history==failed_graph,
            "An invalid global cursor deactivated the Body before validation");
        unchanged_geometry();
    }
    const auto original_graph=state->session.document().body_history;
    {
        const auto revision=state->session.revision();
        require(host.execute({{"command","body.suppress"},{"arguments",{{"body",tool},{"suppressed",true}}}}).code=="active_body" &&
            state->session.revision()==revision,"Active Body suppression changed the document");
        run(host,"body.suppress",{{"body",first},{"suppressed",true}});volume(kernel,*state,64);
        require(state->session.document().body_history.find(first)->suppressed &&
            !state->session.document().find_container(first_box)->suppressed,"Body suppression changed feature suppression");
        const auto changed_revision=state->session.revision();
        require(run(host,"body.suppress",{{"body",first},{"suppressed",true}}).data.at("changed")==false &&
            state->session.revision()==changed_revision,"No-op suppression created a transaction");
        run(host,"undo");volume(kernel,*state,1064);
        run(host,"redo");volume(kernel,*state,64);
        require(!host.execute({{"command","body.activate"},{"arguments",{{"body",first}}}}).ok,
            "Suppressed Body became active");
        run(host,"body.suppress",{{"body",first},{"suppressed",false}});volume(kernel,*state,1064);
        require(state->session.document().body_history==original_graph,"Restoring Body changed history");
    }
    {
        require(host.execute({{"command","body.scale"},{"arguments",{{"source",first},{"factor",2}}}}).code=="active_body",
            "Scale creation bypassed active Body context");
        run(host,"body.activate");
        const auto scaled=run(host,"body.scale",{{"source",first},{"factor",2},{"name","Scaled"}}).data;
        require(scaled.at("derived")==true&&scaled.at("history").empty()&&scaled.at("scale").at("source")==first,
            "Scale command created a feature history or lost its source");volume(kernel,*state,9064);
        const auto revision=state->session.revision();
        require(!host.execute({{"command","body.scale"},{"arguments",{{"source",first},{"factor",-1}}}}).ok&&
            state->session.revision()==revision,"Invalid Scale partly committed");
        run(host,"body.suppress",{{"body",first},{"suppressed",true}});volume(kernel,*state,8064);
        run(host,"undo");volume(kernel,*state,9064);run(host,"undo");volume(kernel,*state,1064);run(host,"undo");
        require(state->session.document().body_history==original_graph,"Scale Undo did not restore editing context");
    }
    const auto cut=run(host,"body.boolean.create",{{"operation","subtract"},{"target",first},{"tool",tool}}).data.at("boolean").get<std::string>();
    volume(kernel,*state,936);require(state->session.document().body_history.active_body_id().empty(),"Boolean did not finish Body editing");
    require(state->session.document().body_history.find(first)->entries==original_graph.find(first)->entries &&
        state->session.document().body_history.find(tool)->entries==original_graph.find(tool)->entries,"Boolean replaced source history");
    const auto revision=state->session.revision();const auto* boolean_cache=state->session.calculated_boundaries().data();
    run(host,"body.boolean.get",{{"boolean",cut}});
    require(run(host,"body.boolean.set",{{"boolean",cut},{"operation","subtract"}}).data.at("changed")==false && state->session.calculated_boundaries().data()==boolean_cache,"Boolean no-op recalculated");
    require(!host.execute({{"command","body.boolean.set"},{"arguments",{{"boolean",cut},{"tool",first}}}}).ok && state->session.revision()==revision,"Invalid Boolean inputs partly committed");
    require(!host.execute({{"command","body.boolean.create"},{"arguments",{{"operation","add"},{"target",first},{"tool",tool}}}}).ok && state->session.revision()==revision,"Consumed results reused by another Boolean");
    run(host,"body.boolean.set",{{"boolean",cut},{"operation","intersect"}});volume(kernel,*state,64);
    run(host,"undo");volume(kernel,*state,936);run(host,"redo");volume(kernel,*state,64);
    run(host,"body.boolean.set",{{"boolean",cut},{"operation","add"}});volume(kernel,*state,1000);
    require(state->session.document().find_container(first_box)->id==first_box && state->session.document().find_container(tool_box)->id==tool_box,"Boolean changed original feature identities");
    // Exercise the exact same body placement transaction as the GUI. The
    // persisted origin-plane offset drives the resulting position.
    auto edit=workspace::prepare_body_edit(state->session.document(),tool);
    auto moved=*edit.pending.find(tool);moved.scope.placement.references.at(2).offset=20;
    require(workspace::commit_body_edit(live,kernel,edit,moved,false),"Body placement did not commit");volume(kernel,*state,1064);
    require(state->session.document().body_history.find(tool)->scope.placement.x==20 &&
        state->session.document().body_history.find(tool)->scope.placement.references.at(2).owner_id==id+":origin","Body lost its original placement reference");
    run(host,"undo");volume(kernel,*state,1000);run(host,"redo");volume(kernel,*state,1064);
    // A stale properties draft cannot overwrite a later graph edit.
    edit=workspace::prepare_body_edit(state->session.document(),tool);moved=*edit.pending.find(tool);moved.name="stale edit";
    run(host,"body.activate",{{"body",first}});
    bool stale=false;try{static_cast<void>(workspace::commit_body_edit(live,kernel,edit,moved,false));}
    catch(const workspace::BodyOperationError& error){stale=std::string(error.code)=="body_history_changed";}
    require(stale && state->session.document().body_history.find(tool)->name=="Tool renamed","Stale draft overwrote newer graph state");
    const auto preserved_volume=test::measured_volume(kernel,state->session.calculated_boundaries().back());
    run(host,"body.cursor",{{"index",0},{"body",first}});
    require(state->session.document().body_history.find(first)->cursor==0,"Body cursor not changed");volume(kernel,*state,preserved_volume);
    const auto cursor_revision=state->session.revision();const auto* cursor_cache=state->session.calculated_boundaries().data();
    run(host,"body.cursor",{{"index",0},{"body",first}});
    require(state->session.revision()==cursor_revision && state->session.calculated_boundaries().data()==cursor_cache,"No-op cursor rebuilt history");
    require(!host.execute({{"command","body.cursor"},{"arguments",{{"index",-1}}}}).ok && state->session.revision()==cursor_revision,"Negative cursor partly committed");
    require(host.execute({{"command","body.cursor"},{"arguments",{{"index",0},{"body",tool}}}}).code=="inactive_body","Inactive Body cursor changed");
    run(host,"body.activate",{{"body",tool}});
    run(host,"body.cursor",{{"index",0},{"body",tool}});
    require(state->session.document().body_history.find(tool)->cursor==0,
        "A later Body could not move to its empty input boundary");
    volume(kernel,*state,preserved_volume);
    run(host,"body.cursor",{{"index",1},{"body",tool}});
    run(host,"body.activate",{{"body",first}});
    const auto inserted=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","2"},{"width_mm","2"},{"height_mm","2"}}).data.at("container").get<std::string>();
    require(state->session.document().body_history.find(first)->entries.front().id==inserted &&
        state->session.document().body_history.find(tool)->entries.front().id==tool_box,"Cursor insertion crossed Body boundary");
    run(host,"body.cursor",{{"index",0}});
    const auto at_front=run(host,"body.create",{{"name","First in tree"},{"active",false}}).data.at("body").get<std::string>();
    require(state->session.document().body_history.order().front()==at_front,"Document cursor did not place new Body");
    interaction.editing=true;
    require(host.execute_text("body.create forbidden").code=="editing_in_progress","Body command bypassed GUI edit guard");run(host,"body.list");interaction.editing=false;
    run(host,"save");std::vector<kernel::BodyResult> reloaded;
    const auto loaded=document::PartDocument::load(directory/"bodies.prtz",&reloaded);
    require(loaded.body_history==state->session.document().body_history && !reloaded.empty() &&
        loaded.body_history.find_boolean(cut)->tool_id==tool,"Save/load lost body graph or Boolean identity");
    run(host,"new",{{"type","assembly"},{"name","other"}});
    require(run(host,"body.list",{{"document",id}}).data.at("document")==id && live.active_document_id()!=id,"Read inactive Body graph switched documents");
    require(host.execute_text("body.create forbidden").code=="unsupported_document","Body created in Assembly");
    const auto owner=live.active_document_id();
    const std::string occurrence=run(host,"component.insert",{{"source",id}}).data.at("occurrence");
    const auto owner_revision=live.open_assembly(owner)->session.revision();
    const auto path=assembly::InstancePath{}.child(occurrence).encoded();
    run(host,"component.activate",{{"instance_path",path}});interaction.active_occurrence=path;
    run(host,"body.set",{{"body",first},{"visible",false}});
    require(live.active_document_id()==id && live.displayed_document_id()==owner &&
        live.active_occurrence_path()==path && live.open_assembly(owner)->session.revision()==owner_revision,
        "Body visibility changed the parent Assembly or exact active occurrence");

}
}
int main() {
    try {
        kernel::OcctKernel kernel;
        const auto directory=fs::canonical(fs::temp_directory_path())/("zima-body-commands-"+document::PartDocument::create_default().document_id);
        fs::create_directory(directory);verify(kernel,directory);verify_import_resolution(kernel,directory);
        verify_failed_cursor(kernel,directory);
        {
            workspace::Workspace live;command_host::Options options;
            options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
            auto working=directory;command_host::Host host(live,kernel,working,options);
            run(host,"new",{{"type","part"},{"name","linked-source"}});
            const auto source=live.active_document_id();const auto source_body=live.open_part(source)->session.document().body_history.active_body_id();
            test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","10"},{"height_mm","10"}});
            run(host,"body.activate");run(host,"save");
            run(host,"new",{{"type","part"},{"name","linked-target"}});run(host,"body.activate");
            const auto target=live.active_document_id();
            const auto created=run(host,"body.link",{{"file","linked-source.prtz"},{"source_body",source_body}}).data;
            const auto body=created.at("body").get<std::string>();volume(kernel,*live.open_part(target),1000);
            require(created.at("link").at("document")==source&&created.at("link").at("body")==source_body,"CLI lost source identities");
            require(!run(host,"body.link",{{"file","linked-source.prtz"},{"source_body",source_body},{"body",body}}).data.at("changed").get<bool>(),"CLI no-op link created a transaction");
            run(host,"save");
            const auto self=host.execute({{"command","body.link"},{"arguments",{{"file","linked-target.prtz"},{"source_body",body}}}});
            require(!self.ok&&self.code=="dependency_cycle","CLI did not reject a document cycle");
        }
        require(directory.parent_path()==fs::canonical(fs::temp_directory_path()),"Unsafe cleanup directory");fs::remove_all(directory);
        std::cout<<"Bodies, origin references, ownership, Boolean volumes, cursors, no-op, failures and history passed without Qt\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
