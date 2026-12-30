#include "profile_solid_fixture.hpp"
#include <zima/workspace/document_operations.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/sheet_transition.hpp>
#include <zima/document/solid_state_calculation.hpp>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
void require(bool condition,const char* message) { if(!condition)throw std::runtime_error(message); }
template<class Function> void fails(Function&& function,const char* message) {
    bool failed=false;try{function();}catch(const std::exception&){failed=true;}require(failed,message);
}
std::string bytes(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}

// Finish writing revision B after the user has undone it to the previously
// saved revision A. A must no longer close silently or skip the next Save.
void verify_undo_during_save(const std::filesystem::path& directory) {
    using namespace zima;
    using namespace zima::workspace;
    Workspace live;
    const auto verify = [&](auto& session, const auto& path, const auto& read) {
        const auto id = session.document().document_id;
        const auto original = session.document().name;
        require(complete_document_save(live, prepare_document_save(live,id,path).write()) &&
                !session.is_dirty(), "Initial save did not establish a clean revision");
        auto edit = session.document();
        edit.name = "Background revision";
        session.commit(std::move(edit));
        auto pending = prepare_document_save(live,id,path);
        require(session.undo() && !session.is_dirty(), "Undo did not reach the last saved revision");
        const auto generation = session.data_generation();
        require(complete_document_save(live,pending.write()) && read(path).name == "Background revision",
            "The pending snapshot was not written");
        require(session.document().name == original && session.data_generation() == generation &&
                session.can_redo(), "Background completion changed the live document or history");
        require(session.is_dirty() && document_needs_save(live,id) &&
                close_document(live,id) == CloseDocumentResult::UnsavedChanges,
            "Undo during Save allowed the previous revision to close without saving");
        auto retry = prepare_document_save_if_needed(live,id,path);
        require(retry && complete_document_save(live,retry->write()) && !session.is_dirty() &&
                read(path).name == original && !prepare_document_save_if_needed(live,id,path),
            "Saving after Undo did not restore the clean revision");
        require(session.redo() && session.is_dirty() && session.undo() && !session.is_dirty(),
            "Saving the undone revision broke subsequent Redo or Undo");

        // Rewriting the clean snapshot while an edit is made keeps its
        // original save point. A failed write must also leave it intact.
        auto clean = prepare_document_save(live,id,path);
        require(session.redo() && complete_document_save(live,clean.write()) &&
                session.is_dirty() && session.undo() && !session.is_dirty(),
            "Rewriting the clean snapshot invalidated its save point");
        require(session.redo(), "Missing Redo for the failed write");
        auto blocked = prepare_document_save(live,id,directory);
        require(session.undo(), "Missing Undo for the failed write");
        fails([&] { static_cast<void>(blocked.write()); }, "Writing to a directory succeeded");
        require(!session.is_dirty() && session.can_redo() && read(path).name == original,
            "Failed background write changed the previous save point");
    };
    auto part = document::PartDocument::create_default();
    live.add_part(part);
    verify(live.open_part(part.document_id)->session, directory/"undo.prtz",
        [](const auto& path) { return document::PartDocument::load(path); });
    auto assembly = assembly::AssemblyDocument::create_default();
    live.add_assembly(assembly);
    verify(live.open_assembly(assembly.document_id)->session, directory/"undo.asmz",
        [](const auto& path) { return assembly::AssemblyDocument::load(path); });
    auto drawing = drawing::DrawingDocument::create_default();
    live.add_drawing(drawing);
    verify(*live.open_drawing(drawing.document_id), directory/"undo.drwz",
        [](const auto& path) { return drawing::DrawingDocument::load(path); });
}
}
int main() {
    using namespace zima;
    using namespace zima::workspace;
    namespace fs=std::filesystem;
    try {
        auto part=document::PartDocument::create_default();
        const auto id=part.document_id;
        const auto directory=fs::canonical(fs::temp_directory_path())/("zima-document-operations-"+id);
        fs::create_directory(directory);
        verify_undo_during_save(directory);
        // Two editors share native history. Ordinary staged workspaces are
        // still private until they explicitly publish a completed command.
        {
            Workspace left;
            left.add_part(part);
            auto group=assembly::AssemblyDocument::create_default();
            left.add_assembly(group);
            left.display_top_level(group.document_id);
            auto right=left.editor_view();
            right.display_top_level(id);
            right.activate(id);
            require(left.displayed_document_id()==group.document_id&&right.displayed_document_id()==id,
                "Switching editors changed the other view");
            Workspace pending=right;
            auto edited=part;
            edited.name="second editor";
            pending.open_part(id)->session.commit_metadata(edited);
            require(left.open_part(id)->session.document().name==part.name,"Draft leaked across editors");
            right=std::move(pending);
            require(left.open_part(id)==right.open_part(id)&&left.open_part(id)->session.document().name==edited.name,
                "Transaction detached editor history");
            require(left.open_part(id)->session.undo()&&right.open_part(id)->session.document().name==part.name&&
                    right.open_part(id)->session.redo()&&left.open_part(id)->session.document().name==edited.name,
                "Shared Undo/Redo diverged");
        }

        const auto part_path=directory/fs::path(u8"díl s mezerou.prtz");
        auto box=zima::test::rectangular_feature(part);part.history.push_back(box);
        kernel::OcctKernel kernel;
        // Failed calculations are editable document state, not a write error.
        for(const auto kind:{document::FeatureKind::Extrusion,document::FeatureKind::Revolution,
                document::FeatureKind::Feature,document::FeatureKind::Sweep2D,document::FeatureKind::HelicalSweep,
                document::FeatureKind::Sweep3D,document::FeatureKind::Fillet,
                document::FeatureKind::Chamfer,document::FeatureKind::Shell,
                document::FeatureKind::Hole,document::FeatureKind::ShaftThread,
                document::FeatureKind::Flat,document::FeatureKind::Bend,
                document::FeatureKind::SheetForm,document::FeatureKind::SurfaceThicken,
                document::FeatureKind::BoundarySurface,document::FeatureKind::SurfaceSewing,
                document::FeatureKind::GeneralSurface,document::FeatureKind::SurfaceIntersection,
                document::FeatureKind::SurfaceTrim,document::FeatureKind::Holes,
                document::FeatureKind::TwistedSheet,document::FeatureKind::Unbend,
                document::FeatureKind::BendBack,document::FeatureKind::DerivedCopy,
                document::FeatureKind::SheetTransition,document::FeatureKind::Straighten,
                document::FeatureKind::RestoreShape}) {
            auto failed_part=document::PartDocument::create_default();
            const auto stock=zima::test::rectangular_feature(failed_part);
            auto feature=document::PartDocument::create_sweep2d_container();
            if(kind==document::FeatureKind::HelicalSweep)feature=document::PartDocument::create_helical_sweep_container();
            else if(kind==document::FeatureKind::Sweep3D)feature=document::PartDocument::create_sweep3d_container();
            else if(kind==document::FeatureKind::Fillet)feature=document::PartDocument::create_fillet_container({{"missing-owner","missing-edge",{}}});
            else if(kind==document::FeatureKind::Chamfer)feature=document::PartDocument::create_chamfer_container({{"missing-owner","missing-edge",{}}});
            else if(kind==document::FeatureKind::Shell)feature=document::PartDocument::create_shell_container({{"missing-owner","missing-face",{}}});
            else if(kind==document::FeatureKind::Hole)feature=document::PartDocument::create_hole_container();
            else if(kind==document::FeatureKind::ShaftThread)feature=document::PartDocument::create_shaft_thread_container();
            else if(kind==document::FeatureKind::TwistedSheet)feature=document::PartDocument::create_twisted_sheet_container();
            else if(kind==document::FeatureKind::SheetTransition)feature=document::create_sheet_transition();
            else if(kind==document::FeatureKind::Straighten || kind==document::FeatureKind::RestoreShape)
                feature=document::PartDocument::create_solid_state_container(kind==document::FeatureKind::RestoreShape);
            else if(kind==document::FeatureKind::GeneralSurface)feature=document::create_general_surface();
            else if(kind==document::FeatureKind::SheetForm) {
                feature=document::create_sheet_form();
                feature.sheet_form=document::copy_sheet_form_definition(document::read_sheet_form_definition(
                    std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/
                    "config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/VentilationWindow.prtz"));
            }
            else feature.feature_kind=kind;
            if(kind==document::FeatureKind::Extrusion || kind==document::FeatureKind::Revolution ||
                kind==document::FeatureKind::Feature) {
                auto sketch=sketcher::Sketch::create_default();
                feature=kind==document::FeatureKind::Extrusion?document::PartDocument::create_extrusion_container(sketch.id):
                    kind==document::FeatureKind::Revolution?document::PartDocument::create_revolution_container(sketch.id):
                    document::PartDocument::create_feature_container(sketch.id);
                if(kind==document::FeatureKind::Feature)feature.feature.type=document::FeatureType::Modeling;
                sketch.owner_container_id=feature.id;failed_part.sketches.push_back(std::move(sketch));
            }
            if(kind==document::FeatureKind::DerivedCopy) {
                feature.derived_copy.source_ids={stock.id};
                feature.derived_copy.reference={{},feature.container_origin.id,"origin:plane:yz"};
            }
            if(kind==document::FeatureKind::Bend) {
                auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
                document::initialize_bend_start_profile(sketch,20);feature.bend.sketch_id=sketch.id;
                feature.bend.thickness_override=true;feature.bend.thickness=1;feature.bend.radius=2;
                document::prepare_bend_sketches(feature,sketch,{1,.5});
                failed_part.sketches.push_back(std::move(sketch));
            }
            failed_part.history={stock,feature};
            document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Body"));
            graph.insert({document::PartHistoryKind::Feature,stock.id});
            graph.insert({document::PartHistoryKind::Feature,feature.id});failed_part.set_body_history(graph);
            auto recovered=kernel.evaluate_history_recovering(failed_part.kernel_operations(false,true));
            if(!recovered.back().calculation_errors.contains(feature.id)) {
                failed_part.reference_errors[feature.id]="Unresolved test support";
                recovered=kernel.evaluate_history_recovering(failed_part.kernel_operations(false,true));
            }
            // These operations prepare material attachments from the previous
            // result before persistence, including an unresolved result.
            if(document::is_solid_state(kind))
                recovered=kernel.evaluate_history_recovering(
                    document::solid_state_calculation_operations(failed_part,&recovered));
            std::cerr<<"Failed save case "<<static_cast<int>(kind)<<"\n";
            require(recovered.size()==2 && recovered.back().calculation_errors.contains(feature.id),
                "Unfinished feature did not retain a calculation error");
            const auto failed_path=directory/("failed-"+std::to_string(static_cast<int>(kind))+".prtz");
            failed_part.save(failed_path,recovered);
            std::vector<kernel::BodyResult> restored;
            const auto reopened=document::PartDocument::load(failed_path,&restored);
            require(reopened.serialized(restored).at("history")==failed_part.serialized(recovered).at("history") && restored.size()==recovered.size() &&
                restored.back().calculation_errors==recovered.back().calculation_errors &&
                restored.back().volume==recovered.front().volume,
                "Saving a failed feature lost its definition, error or last valid body");
            auto malformed=failed_part;malformed.history.back().feature_parent_id="wrong-parent";
            fails([&]{malformed.save(directory/"malformed.prtz",recovered);},
                "Failed-feature saving bypassed hierarchy integrity");
        }
        const auto boundaries=kernel.evaluate_history(part.kernel_operations());
        Workspace workspace;workspace.add_part(part,boundaries,part_path);
        workspace.activate(id);workspace.display_top_level(id);
        auto* state=workspace.open_part(id);
        auto edited=state->session.document();edited.name="saved snapshot";
        state->session.commit(edited,boundaries);
        const auto generation=state->session.data_generation();
        auto job=prepare_document_save(workspace,id,part_path);
        require(!fs::exists(part_path) && state->session.is_dirty(),"Preparing save wrote a file or cleared dirty state");
        auto saved=std::async(std::launch::async,[job=std::move(job)]{return job.write();}).get();
        require(state->session.is_dirty(),"Worker changed live document state");
        require(complete_document_save(workspace,saved),"Save completion failed");
        require(!state->session.is_dirty() && state->session.data_generation()==generation,"Save changed calculated data");
        std::vector<kernel::BodyResult> loaded_boundaries;
        auto loaded=document::PartDocument::load(part_path,&loaded_boundaries);
        require(loaded.document_id==id && loaded.name=="saved snapshot" && loaded.history.size()==1,"Part identity/parameters lost");
        require(loaded_boundaries.size()==boundaries.size() && loaded_boundaries.back().volume==boundaries.back().volume &&
            loaded_boundaries.back().mesh.original_references.triangle_references.size()==boundaries.back().mesh.original_references.triangle_references.size(),"Calculated geometry/references lost");
        const auto native_cache=state->session.native_calculated_cache();
        require(native_cache&&native_cache->operation_count==boundaries.size(),
            "Successful Part save did not retain its exact native cache");
        const auto& original_faces=boundaries.back().mesh.original_references.triangle_references;
        const auto& saved_faces=loaded_boundaries.back().mesh.original_references.triangle_references;
        require(!original_faces.empty(),"Fixture has no persisted face references");
        for(std::size_t i=0;i<original_faces.size();++i)
            require(original_faces[i].owner_id==saved_faces[i].owner_id &&
                original_faces[i].semantic_key==saved_faces[i].semantic_key &&
                original_faces[i].instance_path==saved_faces[i].instance_path,"Original face identity changed during save");
        require(workspace.active_document_id()==id && workspace.displayed_document_id()==id,"Save switched documents");
        const auto saved_bytes=bytes(part_path);
        const auto saved_time=fs::last_write_time(part_path);
        require(!prepare_document_save_if_needed(workspace,id,part_path),
            "Unchanged Part scheduled another native write");
        require(bytes(part_path)==saved_bytes&&fs::last_write_time(part_path)==saved_time,
            "No-op Part Save changed the native file");

        auto metadata=state->session.document();metadata.body_color="#A1B2C3";
        state->session.commit_metadata(std::move(metadata));
        require(state->session.native_calculated_cache()==native_cache,
            "Metadata edit discarded unchanged calculated cache text");
        saved=prepare_document_save(workspace,id,part_path).write();
        require(complete_document_save(workspace,saved),
            "Metadata save completion failed");
        const auto retagged_cache=state->session.native_calculated_cache();
        require(retagged_cache&&retagged_cache!=native_cache&&
            retagged_cache->data==native_cache->data&&
            retagged_cache->final_source_fingerprint==
                native_cache->final_source_fingerprint,
            "Metadata save rebuilt or discarded unchanged calculated bytes");
        loaded_boundaries.clear();loaded=document::PartDocument::load(part_path,&loaded_boundaries);
        require(loaded.body_color=="#A1B2C3"&&loaded_boundaries.size()==boundaries.size()&&
            loaded_boundaries.back().source_fingerprint==boundaries.back().source_fingerprint,
            "Native cache reuse lost metadata or exact calculated geometry");
        auto resized=state->session.document();
        zima::test::resize_rectangular_feature(
            resized,resized.history.front(),{21,10,6});
        const auto resized_boundaries=kernel.evaluate_history(resized.kernel_operations());
        const auto fallback_path=directory/"changed-cache.prtz";
        const auto fresh_cache=resized.save_with_native_cache(
            fallback_path,resized_boundaries,native_cache);
        require(fresh_cache&&fresh_cache!=native_cache,
            "Changed geometry reused a stale native calculated cache");
        std::vector<kernel::BodyResult> fallback_boundaries;
        const auto fallback=document::PartDocument::load(
            fallback_path,&fallback_boundaries);
        require(fallback.serialized(fallback_boundaries)==
                resized.serialized(resized_boundaries),
            "Stale-cache fallback changed geometry, properties or references");

        job=prepare_document_save(workspace,id,part_path);
        edited=state->session.document();edited.name="newer edit";state->session.commit(edited,boundaries);
        require(prepare_document_save_if_needed(workspace,id,part_path).has_value(),
            "Changed Part was skipped by normal Save");
        saved=job.write();require(complete_document_save(workspace,saved),"Save of older snapshot failed");
        require(state->session.is_dirty() && state->session.document().name=="newer edit" &&
            document::PartDocument::load(part_path).name=="saved snapshot","Background save lost a newer edit");
        job=prepare_document_save(workspace,id,part_path);
        state->session.update_calculated_boundaries(boundaries);
        require(complete_document_save(workspace,job.write()) && state->session.is_dirty(),"Older save cleared newly calculated data");

        const auto blocked=directory/"blocked.prtz";fs::create_directory(blocked);
        const auto revision=state->session.revision();
        job=prepare_document_save(workspace,id,blocked);
        fails([&]{static_cast<void>(job.write());},"Writing into a directory succeeded");
        require(state->path==part_path && state->session.is_dirty() && state->session.revision()==revision,"Failed write changed live state");
        fails([&]{static_cast<void>(prepare_document_save(workspace,"missing",part_path));},"Missing document accepted");
        fails([&]{static_cast<void>(prepare_document_save(workspace,id,{}));},"Empty path accepted");

        require(can_step_document_history(workspace,id,HistoryDirection::Undo),"Undo unavailable");
        require(step_document_history(workspace,id,HistoryDirection::Undo) && state->session.document().name=="saved snapshot","Core Undo failed");
        require(step_document_history(workspace,id,HistoryDirection::Redo) && state->session.document().name=="newer edit","Core Redo failed");
        require(!step_document_history(workspace,id,HistoryDirection::Redo),"Empty Redo succeeded");
        require(!step_document_history(workspace,"missing",HistoryDirection::Undo),"Unknown history target succeeded");

        auto assembly=assembly::AssemblyDocument::create_default();const auto assembly_id=assembly.document_id;
        auto leaf=assembly::AssemblyDocument::create_part_occurrence("box",id,part_path,boundaries.back());
        assembly.components.push_back(leaf);const auto assembly_path=directory/"assembly.asmz";
        workspace.add_assembly(assembly,assembly_path);
        auto* group=workspace.open_assembly(assembly_id);
        assembly.name="edited assembly";group->session.commit(assembly);
        auto assembly_job=prepare_document_save(workspace,assembly_id,assembly_path);
        require(complete_document_save(workspace,assembly_job.write()) && !group->session.is_dirty(),"Assembly save failed");
        require(!prepare_document_save_if_needed(workspace,assembly_id,assembly_path),
            "Unchanged Assembly scheduled another native write");
        auto loaded_assembly=assembly::AssemblyDocument::load(assembly_path);
        require(loaded_assembly.document_id==assembly_id && loaded_assembly.components.front().source_document_id==id &&
            loaded_assembly.components.front().occurrence_id==leaf.occurrence_id,"Assembly reference identity lost");
        assembly_job=prepare_document_save(workspace,assembly_id,assembly_path);
        assembly=group->session.document();assembly.name="newer assembly";group->session.commit(assembly);
        require(complete_document_save(workspace,assembly_job.write()) && group->session.is_dirty(),"Assembly save cleared a newer edit");
        assembly_job=prepare_document_save(workspace,assembly_id,assembly_path);
        group->session.update_dependency_snapshots(group->session.document());
        require(complete_document_save(workspace,assembly_job.write()) && group->session.is_dirty(),"Assembly save cleared a newer calculation");
        require(step_document_history(workspace,assembly_id,HistoryDirection::Undo) && group->session.document().name=="edited assembly","Assembly Undo failed");
        require(step_document_history(workspace,assembly_id,HistoryDirection::Redo) && group->session.document().name=="newer assembly","Assembly Redo failed");

        auto drawing=drawing::DrawingDocument::create_default();const auto drawing_id=drawing.document_id;
        drawing.source_document_id=id;drawing.source_path=part_path;drawing.name="saved drawing";
        const auto drawing_path=directory/"drawing.drwz";workspace.add_drawing(drawing,drawing_path);
        auto drawing_job=prepare_document_save(workspace,drawing_id,drawing_path);
        { auto edited=workspace.open_drawing(drawing_id)->document(); edited.name="newer drawing"; workspace.open_drawing(drawing_id)->commit(std::move(edited)); }
        require(complete_document_save(workspace,drawing_job.write()),"Drawing save failed");
        auto loaded_drawing=drawing::DrawingDocument::load(drawing_path);
        require(loaded_drawing.document_id==drawing_id && loaded_drawing.source_document_id==id && loaded_drawing.name=="saved drawing" &&
            workspace.open_drawing(drawing_id)->document().name=="newer drawing","Drawing snapshot or source reference lost");
        require(workspace.open_drawing(drawing_id)->is_dirty(),"Old Drawing save cleared newer edit");
        drawing_job=prepare_document_save(workspace,drawing_id,drawing_path);
        require(complete_document_save(workspace,drawing_job.write()) && !workspace.open_drawing(drawing_id)->is_dirty(),"Current Drawing save did not clear dirty state");
        require(!prepare_document_save_if_needed(workspace,drawing_id,drawing_path),
            "Unchanged Drawing scheduled another native write");
        const auto drawing_revision=workspace.open_drawing(drawing_id)->revision();
        auto wrong_drawing=workspace.open_drawing(drawing_id)->document();wrong_drawing.document_id="wrong-id";
        fails([&]{workspace.open_drawing(drawing_id)->commit(wrong_drawing);},"Drawing identity could be overwritten");
        require(workspace.open_drawing(drawing_id)->revision()==drawing_revision && !workspace.open_drawing(drawing_id)->is_dirty(),"Rejected Drawing edit changed revision");
        require(can_step_document_history(workspace,drawing_id,HistoryDirection::Undo),"Drawing edit has no history");
        require(workspace.active_document_id()==id && workspace.displayed_document_id()==id,"Operations activated another document");

        // Saving a Drawing writes only the source models edited through it.
        auto touched=workspace.open_part(id)->session.document();touched.name="edited through Drawing";
        workspace.open_part(id)->session.commit(touched,boundaries);
        auto unrelated=document::PartDocument::create_default();const auto unrelated_path=directory/"unrelated.prtz";
        workspace.add_part(unrelated,{},unrelated_path);
        workspace.drawing_edited_sources()[drawing_id].insert(id);
        auto together=prepare_document_save_if_needed(workspace,drawing_id,drawing_path);
        require(together.has_value(),"Pending source was ignored by Drawing Save");
        require(complete_document_save(workspace,together->write()),"Combined source/Drawing save failed");
        require(document::PartDocument::load(part_path).name==touched.name,"Drawing Save did not write its source");
        require(!document_needs_save(workspace,id)&&!document_needs_save(workspace,drawing_id),"Combined Save retained dirty state");
        require(!fs::exists(unrelated_path)&&document_needs_save(workspace,unrelated.document_id),"Drawing Save wrote an unrelated model");
        touched.name="snapshot source";workspace.open_part(id)->session.commit(touched,boundaries);
        workspace.drawing_edited_sources()[drawing_id].insert(id);
        auto older=prepare_document_save(workspace,drawing_id,drawing_path);
        touched.name="newer source";workspace.open_part(id)->session.commit(touched,boundaries);
        require(complete_document_save(workspace,older.write()),"Older combined receipt rejected");
        require(document_needs_save(workspace,id)&&document_needs_save(workspace,drawing_id),"Combined receipt cleared a newer source edit");
        const auto unchanged_drawing=bytes(drawing_path);
        const auto source_save_blocker=directory/"source-save-blocker";{std::ofstream out(source_save_blocker);out<<"not a directory";}
        workspace.open_part(id)->path=source_save_blocker/"source.prtz";
        const auto failed=prepare_document_save(workspace,drawing_id,drawing_path);
        fails([&]{static_cast<void>(failed.write());},"Source write failure was ignored");
        require(bytes(drawing_path)==unchanged_drawing&&document_needs_save(workspace,drawing_id),"Source write failure published the Drawing");
        workspace.open_part(id)->path=part_path;
        require(complete_document_save(workspace,prepare_document_save(workspace,id,part_path).write()),"Independent source Save failed");
        require(workspace.drawing_edited_sources()[drawing_id].empty(),"Independent source Save left a stale dependency");

        auto retargeted=prepare_document_save(workspace,id,part_path);
        workspace.open_part(id)->path=directory/"retargeted.prtz";
        require(!complete_document_save(workspace,retargeted.write()) && workspace.open_part(id)->path.filename()=="retargeted.prtz","Old save retargeted a document");
        auto closing=prepare_document_save(workspace,id,part_path);
        require(workspace.remove(id),"Close fixture failed");
        require(!complete_document_save(workspace,closing.write()),"Completion resurrected a closed document");
        workspace.add_part(part,boundaries,directory/"retargeted.prtz");
        require(!complete_document_save(workspace,closing.write()),"Old save attached to a reopened document with the same ID");
        {
            Workspace imported;
            const auto source_path=directory/"hidden-source.prtz";
            auto source=document::PartDocument::create_default();const auto source_id=source.document_id;
            auto top=assembly::AssemblyDocument::create_default();const auto top_id=top.document_id;
            const auto top_path=directory/"imported.asmz";
            top.components.push_back(assembly::AssemblyDocument::create_part_occurrence("Hidden",source_id,source_path,{}));
            imported.add_assembly(top,top_path);imported.add_part(source,{},source_path);
            imported.open_part(source_id)->background_import_source=true;
            const auto snapshot=prepare_document_save(imported,top_id,top_path);
            require(complete_document_save(imported,snapshot.write()),"Assembly did not save hidden sources");
            require(fs::exists(source_path)&&!document_needs_save(imported,top_id),"Assembly source Save remained pending");
            auto changed=source;changed.name="changed hidden source";
            imported.open_part(source_id)->session.commit(changed,{});
            require(document_needs_save(imported,top_id),"Hidden source change did not dirty its owning Assembly");
            require(close_document(imported,top_id,false)==CloseDocumentResult::UnsavedChanges,"Close discarded a hidden source edit");
            const auto before=prepare_document_save(imported,top_id,top_path);
            changed.name="newer hidden source";imported.open_part(source_id)->session.commit(changed,{});
            require(complete_document_save(imported,before.write())&&document_needs_save(imported,top_id),"Older receipt cleared a newer source edit");
            require(complete_document_save(imported,prepare_document_save(imported,top_id,top_path).write()),"Hidden source Save failed");
            require(document::PartDocument::load(source_path).name==changed.name,"Saved Assembly lost current hidden source");
            std::set<std::string> released;
            const auto release=[&](DocumentState&& state) {
                std::visit([&](auto&& value) {
                    if constexpr(requires{value.session;})
                        released.insert(value.session.document().document_id);
                    else released.insert(value.document().document_id);
                },state);
            };
            require(close_document(imported,top_id,false,release)==CloseDocumentResult::Closed,"Saved import could not close");
            require(released==std::set<std::string>{top_id,source_id},
                "Deferred close did not release the complete detached document family");
            require(imported.size()==0&&imported.displayed_document_id().empty(),"Closing last Assembly revealed a hidden Part tab");
            auto other=document::PartDocument::create_default();const auto other_id=other.document_id;
            imported.add_part(other);imported.add_assembly(top,top_path);imported.add_part(source,{},source_path);
            imported.open_part(source_id)->background_import_source=true;
            imported.activate(top_id);imported.display_top_level(top_id);
            imported.activate(source_id);
            require(imported.remove(top_id)&&imported.displayed_document_id()==other_id&&
                imported.active_document_id()==other_id,"Close chose the in-place source over a visible tab");
        }
        {
            // A single plan over an imported tree captures the workspace just
            // once, even when both branches require private publication.
            Workspace imported;
            auto root=assembly::AssemblyDocument::create_default();
            const auto root_path=directory/"branches.asmz";
            auto unrelated=document::PartDocument::create_default();
            imported.add_part(unrelated);
            std::string first;
            for(int i=0;i<2;++i) {
                auto leaf=document::PartDocument::create_default();
                if(!i)first=leaf.document_id;
                const auto leaf_path=directory/("branch-"+std::to_string(i)+".prtz");
                auto child=assembly::AssemblyDocument::create_default();
                const auto child_path=directory/("branch-"+std::to_string(i)+".asmz");
                child.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
                    "Leaf",leaf.document_id,leaf_path,{}));
                if(i)child.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
                    "Shared",first,directory/"branch-0.prtz",{}));
                root.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence(
                    "Branch",child.document_id,child_path,child));
                imported.add_part(leaf,{},leaf_path);
                imported.open_part(leaf.document_id)->background_import_source=true;
                imported.add_assembly(child,child_path);
                imported.open_assembly(child.document_id)->background_import_source=true;
            }
            imported.add_assembly(root,root_path);
            const auto identity=imported.open_part(unrelated.document_id)->runtime_identity;
            const auto before=identity.use_count();
            const auto plan=prepare_document_save(imported,root.document_id,root_path);
            require(identity.use_count()==before+1,"Nested Save copied unrelated models per branch");
            std::size_t expected=0;
            require(plan.allows_targets([&](const auto&){++expected;return true;})&&expected==5,
                "Nested Save plan omitted a source");
            std::atomic_size_t written{};
            auto edit=imported.open_part(first)->session.document();
            edit.name="after capture";
            imported.open_part(first)->session.commit(edit,{});
            const auto receipt=plan.write(&written);
            require(written.load()==expected&&complete_document_save(imported,receipt),
                "Nested Save progress or receipt mismatch");
            written.store(0);
            static_cast<void>(plan.write(&written));
            require(written.load()==expected,"Repeated plan execution reused writes or wrote a shared source twice");
            require(document_needs_save(imported,root.document_id)&&document_needs_save(imported,first),
                "Nested Save cleared an intervening edit");
            require(complete_document_save(imported,prepare_document_save(imported,root.document_id,root_path).write())
                &&!prepare_document_save_if_needed(imported,root.document_id,root_path),
                "Nested Save did not settle after the pending edit");
            const auto reopened=assembly::AssemblyDocument::load(root_path);
            require(reopened.components.size()==2&&reopened.components.front().nested_snapshot.size()==1
                &&reopened.components.front().nested_snapshot.front().source_document_id==first
                &&reopened.components.back().nested_snapshot.size()==2
                &&reopened.components.back().nested_snapshot.back().source_document_id==first,
                "Nested Save lost the leaf identity");
        }
        {
            Workspace many;
            for(int i=0;i<130;++i)many.add_part(document::PartDocument::create_default());
            const auto part_id=[](const auto& state){return std::get<PartState>(state).session.document().document_id;};
            auto& states=many.documents();
            const auto a=part_id(states.front()),b=part_id(states.back());
            require(many.find(a)==&states.front()&&many.find(b)==&states.back(),"Large workspace source lookup failed");
            std::swap(states.front(),states.back());
            require(many.find(a)==&states.back()&&many.find(b)==&states.front(),"Lookup reused an obsolete model slot");
            states.pop_back();
            require(!many.find(a)&&many.find(b)==&states.front(),"Lookup retained a closed model");
            const auto copy=many.snapshot_assembly_save_sources();
            require(copy.find(b)==&copy.documents().front()&&many.find(b)==&states.front(),
                "Lookup returned another workspace's model");
        }
        // Deep activation opens only the editable source. None of the four
        // intermediate Assemblies has a session or tab in this workspace.
        for(const bool edit_part:{true,false}) {
            Workspace live;
            auto leaf=document::PartDocument::create_default();
            const auto leaf_path=directory/"nested.prtz";
            leaf.save(leaf_path,{});
            auto child=assembly::AssemblyDocument::create_default();
            child.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
                "Leaf",leaf.document_id,leaf_path,{}));
            const auto child_path=directory/"nested.asmz";
            child.save(child_path);
            auto root=child;
            auto previous=child_path;
            for(int depth=0;depth<5;++depth) {
                auto parent=assembly::AssemblyDocument::create_default();
                parent.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence(
                    "Nested",root.document_id,previous,root));
                previous=directory/("parent-"+std::to_string(depth)+".asmz");
                parent.save(previous);
                root=std::move(parent);
            }
            live.add_assembly(root,previous);
            if(edit_part) {
                live.add_part(leaf,{},leaf_path);
                auto* source=live.open_part(leaf.document_id);
                source->background_import_source=true;
                leaf.name="Edited Part";
                source->session.commit(leaf,{});
            } else {
                live.add_assembly(child,child_path);
                auto* source=live.open_assembly(child.document_id);
                source->background_import_source=true;
                child.name="Edited Assembly";
                source->session.commit(child);
            }
            require(document_needs_save(live,root.document_id) &&
                close_document(live,root.document_id,false)==CloseDocumentResult::UnsavedChanges,
                "Closing the root lost a deep in-place edit");
            require(complete_document_save(live,prepare_document_save(live,root.document_id,previous).write()),
                "Deep in-place source Save failed");
            require(edit_part?document::PartDocument::load(leaf_path).name==leaf.name:
                assembly::AssemblyDocument::load(child_path).name==child.name,
                "Saving the root omitted its hidden source");
            require(!document_needs_save(live,root.document_id) && live.size()==2 &&
                close_document(live,root.document_id,false)==CloseDocumentResult::Closed && !live.size(),
                "Deep Save opened intermediate sources or exposed another tab");
        }
        // Exact unique test directory, verified under the temporary root before cleanup.
        require(fs::canonical(directory).parent_path()==fs::canonical(fs::temp_directory_path()),"Unsafe test cleanup path");
        fs::remove_all(directory);
        std::cout<<"Native save snapshots, I/O failures, newer edits/calculations, references and history passed without QApplication\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
