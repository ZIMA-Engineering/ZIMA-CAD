#include "edit_published_geometry.hpp"
#include "profile_solid_fixture.hpp"
#include <zima/drawing/annotation_guides.hpp>
#include <zima/drawing/view_orientation.hpp>
#include <zima/document/native_read_capture.hpp>
#include <zima/command_host/host.hpp>
#include <zima/workspace/drawing_view_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/workspace/drawing_projection.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/drawing/detail_view.hpp>
#include <zima/drawing/view_breaks.hpp>
#include <zima/document/file_path.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include "../modules/workspace/src/drawing_sheet_seams.hpp"
#include "../modules/drawing/src/drawing_projection.hpp"
#include <algorithm>
#include <iostream>
#include <cmath>
#include <chrono>
#include <set>
using namespace zima;using commands::Json;namespace fs=std::filesystem;
namespace {
void require(bool yes,const char* text){if(!yes)throw std::runtime_error(text);}
commands::Result run(command_host::Host& host,const char* name,Json args=Json::object()){
    auto result=host.execute({{"command",name},{"arguments",std::move(args)}});if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);return result;
}
void verify_camera_adjacency() {
    // Shared and duplicate positions, opposite windings, a collapsed face,
    // a thread with its own owner, distinct occurrences and missing metadata.
    kernel::ViewerMesh mesh;
    mesh.vertices={{0,0,0},{1,0,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{1e-10,0,0}};
    mesh.triangles={0,1,2, 1,6,3, 0,2,1, 0,1,1, 1,4,3, 3,4,5, 0,3,2};
    kernel::FaceReference a{"owner","face","left"},b{"owner","face","right"};
    kernel::FaceReference thread{"thread","thread:surface:root:1","left"};
    mesh.triangle_references={a,a,b,b,thread,a};
    for(bool packed:{false,true}) {
        if(packed)mesh.triangle_references.compact();
        drawing::detail::ProjectionAdjacency shared;
        for(auto orientation:{drawing::ViewOrientation::Front,drawing::ViewOrientation::Back,
                drawing::ViewOrientation::Top,drawing::ViewOrientation::Left,drawing::ViewOrientation::Right}) {
            const auto camera=drawing::standard_camera(orientation);
            const auto expected=drawing::detail::project_drawing_edges(mesh,camera,true,false,true);
            const auto indexed=drawing::detail::project_drawing_edges(mesh,camera,true,false,true,&shared);
            require(!expected.empty()&&indexed==expected,"Shared adjacency changed ordered camera strokes");
        }
    }
}
void verify_shared_triangle_faces() {
    // Preserve full face details even for adjacent records with identical
    // occurrence and owner labels. The projected array outlives the source.
    for(const bool packed:{false,true}) {
        auto triangles=[&] {
            kernel::ViewerMesh mesh;
            mesh.vertices={{0,0,1},{1,0,1},{0,1,1},{0,0,0},{1,0,0},{0,1,0},{0,0,2},{1,0,2},{0,1,2}};
            mesh.triangles={0,1,2,3,4,5,6,7,8};
            kernel::FaceReference face{"owner","face","occurrence"};
            face.measured_area=12.5;face.display_owner_id="display";
            auto other=face;other.measured_area=18.25;
            mesh.triangle_references={face,face,other};
            if(packed)mesh.triangle_references.compact();
            auto result=drawing::project_triangles(mesh,drawing::ProjectionCamera{{1,0,0},{0,1,0},{0,0,1}});
            const auto& original=std::as_const(mesh).triangle_references;
            require(result.size()==3&&result.front().depth==0&&result.back().depth==2,
                "Projected depth ordering changed");
            require(&result[0].source.get()==&result[1].source.get()&&
                &result[1].source.get()!=&result[2].source.get()&&
                (!packed||&result[1].source.get()==&original[0]),
                "Projected faces lost sharing or conflated different supports");
            mesh.triangle_references.front().display_owner_id="edited";
            return result;
        }();
        require(triangles.front().source.get().display_owner_id=="display"&&
            triangles[1].source.get().measured_area==12.5&&triangles[2].source.get().measured_area==18.25,
            "Projected faces did not retain the immutable snapshot");
    }
}
double width(const drawing::DrawingView& view){double low=1e100,high=-1e100;for(const auto& t:view.projected_triangles)for(auto p:t.points){low=std::min(low,p.x);high=std::max(high,p.x);}return high-low;}
void near(double a,double b){require(std::abs(a-b)<1e-6,"Projected size or dimension differs from the analytical box size");}
#include "drawing_associative_assembly_tests.inc"
#include "drawing_sheet_attachment_tests.inc"
void verify_detail_dimensions(const fs::path& directory) {
    auto document=drawing::DrawingDocument::create_default();
    drawing::DrawingView parent;parent.id="dimension-parent";parent.source_document_id="part";
    drawing::ModelAnnotation dimension;dimension.source={"part","feature","dimension:length",{}};
    dimension.value=10;dimension.text="10";dimension.visible=true;dimension.paper_handles["text"]={30,40};
    dimension.curves={{{-5,0},{5,0}}};dimension.plane_normal={0,-1,0};
    parent.model_annotations={dimension};
    drawing::DrawingView detail;detail.id="dimension-detail";detail.detail_view=true;detail.parent_view_id=parent.id;
    detail.crop=drawing::ViewCrop{drawing::ViewCropShape::Circle,{0,0},{{8,8}}};detail.scale=2;
    drawing::refresh_detail_view(detail,parent);
    require(detail.model_annotations.size()==1&&!detail.model_annotations.front().visible&&detail.model_annotations.front().paper_handles.empty(),
        "New detail inherited parent dimension visibility or paper placement");
    detail.model_annotations.front().visible=true;detail.model_annotations.front().paper_handles["text"]={3,7};
    detail.model_annotations.front().view_layout=kernel::DimensionLayout{};
    auto nested=detail;nested.id="nested-dimension-detail";nested.parent_view_id=detail.id;nested.model_annotations.clear();
    drawing::refresh_detail_view(nested,detail);
    require(!nested.model_annotations.front().visible&&nested.model_annotations.front().paper_handles.empty(),"Nested detail inherited dimensions");
    for(double length:{12.,8.,14.}) {
        parent.model_annotations.front().visible=false;parent.model_annotations.front().value=length;
        parent.model_annotations.front().text=std::to_string(length);
        auto added=dimension;added.source.semantic_id="dimension:new";parent.model_annotations.resize(1);parent.model_annotations.push_back(added);
        const auto unchanged=parent.model_annotations;
        drawing::refresh_detail_view(detail,parent);
        const auto& own=detail.model_annotations.front();
        require(own.visible&&own.value==length&&own.paper_handles.at("text")==drawing::Point2{3,7}&&own.view_layout.has_value(),
            "Detail refresh lost its own dimensions or failed to update model values");
        require(!detail.model_annotations.back().visible&&detail.model_annotations.back().paper_handles.empty(),"New model dimension appeared automatically in detail");
        require(parent.model_annotations==unchanged,"Detail refresh changed parent dimensions");
    }
    document.sheets.front().views={parent,detail,nested};const auto path=directory/"detail-dimensions.drwz";document.save(path);
    const auto reopened=drawing::DrawingDocument::load(path);
    for(const auto& view:document.sheets.front().views)
        require(reopened.find_view(view.id)->model_annotations==view.model_annotations,"Detail dimension ownership did not survive reopen");
}
void verify_inherited_break_axes() {
    for(auto orientation:{drawing::ViewOrientation::Front,drawing::ViewOrientation::Back,drawing::ViewOrientation::Left,drawing::ViewOrientation::Right,drawing::ViewOrientation::Top,drawing::ViewOrientation::Bottom})
    for(auto method:{drawing::ProjectionMethod::FirstAngle,drawing::ProjectionMethod::ThirdAngle})
    for(auto direction:{drawing::ProjectionDirection::Left,drawing::ProjectionDirection::Right,drawing::ProjectionDirection::Top,drawing::ProjectionDirection::Bottom})
    for(bool vertical:{false,true}) {
        drawing::DrawingView parent;parent.id="parent";parent.camera=drawing::standard_camera(orientation);
        parent.breaks={{"first",vertical,-24,8,2,drawing::BreakMark::Zigzag},{"second",vertical,12,10,2,drawing::BreakMark::Straight}};
        drawing::DrawingView child;child.id="child";child.parent_view_id=parent.id;child.projection_direction=direction;child.inherit_parent_breaks=true;
        child.camera=drawing::projected_camera(parent.camera,direction,method);
        const auto axis=vertical?parent.camera.vertical:parent.camera.horizontal;
        const bool shared=std::abs(kernel::dimension_dot(axis,child.camera.depth))<1e-8;
        for(int edit=0;edit<3;++edit) {
            parent.breaks.front().start-=1;drawing::refresh_inherited_view_breaks(child,parent);
            require(child.breaks.size()==(shared?2:0),"Projected view inherited a cut along its depth or omitted a shared cut");
            if(shared)for(double coordinate:{-40.,-25.,-20.,0.,15.,24.}) {
                const drawing::Point2 parent_point=vertical?drawing::Point2{0,coordinate}:drawing::Point2{coordinate,0};
                const drawing::Point2 child_point{coordinate*kernel::dimension_dot(axis,child.camera.horizontal),coordinate*kernel::dimension_dot(axis,child.camera.vertical)};
                require(drawing::break_hidden(parent,parent_point)==drawing::break_hidden(child,child_point),"Inherited break moved to another model location");
            }
        }
        child.inherit_parent_breaks=false;const auto own=child.breaks;parent.breaks.clear();drawing::refresh_inherited_view_breaks(child,parent);
        require(child.breaks==own,"Detached projected breaks kept following the parent");
        child.inherit_parent_breaks=true;drawing::refresh_inherited_view_breaks(child,parent);require(child.breaks.empty(),"Parent break removal did not reach the projection");
    }
    std::cout<<"Projected breaks: 96 camera/method/direction/axis combinations, three edits and independent model-point checks passed\n";
}
void verify_current_state_snapshots(const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();auto box=test::rectangular_feature(part,{20,10,6});part.history={box};
    auto geometry=kernel.evaluate_history(part.kernel_operations());
    document::DocumentSession part_session(part,geometry);
    auto assembly=assembly::AssemblyDocument::create_default();
    for(int i=0;i<64;++i)assembly.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        "Repeated "+std::to_string(i),part.document_id,{},geometry.back()));
    assembly::AssemblySession assembly_session(assembly);
    for(int i=0;i<40;++i) {
        part.name="Unsaved "+std::to_string(i);part_session.commit(part,geometry);
        assembly.name="Unsaved "+std::to_string(i);assembly_session.commit(assembly);
    }
    require(part_session.undo()&&assembly_session.undo(),"Cannot prepare snapshot Redo fixture");
    const auto check=[&](auto& original) {
        auto copy=original.current_state_copy();
        require(copy.revision()==original.revision()&&copy.data_generation()==original.data_generation()&&
            copy.is_dirty()==original.is_dirty()&&!copy.can_undo()&&!copy.can_redo(),"Read snapshot lost current metadata or copied history");
        require(copy.document().serialized()==original.document().serialized(),"Read snapshot changed current document");
        auto changed=copy.document();changed.name="Private edit";copy.commit(changed);
        require(original.document().name!="Private edit"&&original.can_undo()&&original.can_redo(),"Private snapshot mutated live state or history");
        const auto history_names=[](auto session) {
            std::vector<std::string> names{session.document().name};
            auto forward=session;
            while(session.undo())names.push_back(session.document().name);
            names.push_back("<redo>");
            while(forward.redo())names.push_back(forward.document().name);
            return names;
        };
        const auto baseline=history_names(original);
        const auto original_generation=original.data_generation();
        auto independent=original;
        require(independent.undo()&&independent.redo(),"Copied session lost replayable history");
        auto branch=independent.document();branch.name="Independent branch";independent.commit(branch);
        independent.mark_saved();
        require(history_names(original)==baseline&&original.data_generation()==original_generation,
            "Copied session replay/commit/save mutated original history");
        auto renamed=original;
        const auto from=fs::absolute("snapshot-source.prtz").lexically_normal();
        const auto to=fs::absolute("snapshot-renamed.prtz").lexically_normal();
        const std::array files{document::FileRelocation{original.document().document_id,from,to}};
        if constexpr(requires{renamed.rebase_native_files(files);})renamed.rebase_native_files(files);
        else renamed.rebase_native_files(files,from);
        require(history_names(original)==baseline&&original.data_generation()==original_generation,
            "File rebase modified shared original Undo/Redo states");
        for(const auto& name:history_names(renamed))require(name=="snapshot-renamed"||name=="<redo>",
            "File rebase missed a copied current/Undo/Redo state");
        auto pending=original;
        document::FileRelocationEdits deferred(files);
        if constexpr(requires{pending.prepare_native_file_rebase(deferred);})pending.prepare_native_file_rebase(deferred);
        else pending.prepare_native_file_rebase(deferred,from);
        auto during_batch=pending;
        deferred.apply();
        require(history_names(during_batch)==baseline&&history_names(original)==baseline,
            "Deferred relocation mutated a session copied after preparation");
        double full_ms=0,current_ms=0;std::size_t sum=0;
        for(int repeat=0;repeat<5;++repeat) {
            auto start=std::chrono::steady_clock::now();
            for(int i=0;i<20;++i){auto full=original;sum+=full.revision();}
            full_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            start=std::chrono::steady_clock::now();
            for(int i=0;i<20;++i){auto current=original.current_state_copy();sum+=current.revision();}
            current_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        }
        require(sum>0,"Snapshot benchmark did no work");
        std::cout<<"Snapshot 40 history states, 20 copies/sample: full_ms="<<full_ms/5<<" current_ms="<<current_ms/5<<"\n";
    };
    check(part_session);check(assembly_session);
    auto snapshot=part_session.current_state_copy();
    require(snapshot.calculated_boundaries().size()==geometry.size()&&snapshot.calculated_boundaries().back().kernel_shape==geometry.back().kernel_shape,
        "Read snapshot lost calculated source geometry");
}
void verify_projection_reuse(const kernel::OcctKernel& kernel,const fs::path& dir) {
    auto part=document::PartDocument::create_default();auto box=zima::test::rectangular_feature(part,{20,10,6});part.history={box};
    static_cast<void>(test::family_length_binding(part,box));
    auto calculated=kernel.evaluate_history(part.kernel_operations());
    const auto path=dir/"reuse.prtz";
    workspace::Workspace live;live.add_part(part,calculated,path);
    drawing::DrawingView original;original.id="reuse-view";original.source_document_id=part.document_id;original.source_path=path;
    auto& session=live.open_part(part.document_id)->session;
    for(int i=0;i<8;++i)session.commit(part,calculated);
    require(session.undo(),"Projection fixture has no history");
    const auto generation=session.data_generation();
    workspace::DrawingProjection preview(&live,dir/"reuse.drwz");preview.project(original,{});
    require(preview.calculated_camera_count()==1,"Initial projection not calculated");
    require(session.data_generation()==generation&&session.can_undo()&&session.can_redo(),"Projection changed live history or generation");
    workspace::DrawingProjection interactive(&live,dir/"interactive.drwz");auto display=original;interactive.project(display,{.interactive=true});
    require(interactive.calculated_camera_count()==0&&display.output_source,"Interactive view calculated exact output or lost its source snapshot");
    require(!display.projected_edges.empty()&&std::ranges::all_of(display.projected_edges,[](const auto& e){return e.vertex_depths.size()==e.points.size();}),"Interactive geometry lacks per-vertex depth");
    workspace::DrawingProjection display_commit(&live,dir/"interactive.drwz",&interactive);
    auto accepted_display=display;display_commit.project(accepted_display,{.interactive=true});
    require(display_commit.source_load_count()==0&&display_commit.calculated_interactive_camera_count()==0,
        "Unchanged preview source or interactive camera calculated twice on OK");
    require(accepted_display.output_source==display.output_source&&accepted_display.measurement_geometry==display.measurement_geometry,
        "Preview commit lost its original geometry snapshot");
    auto unrelated=document::PartDocument::create_default();const auto unrelated_id=unrelated.document_id;
    live.add_part(unrelated,{},dir/"unrelated.prtz");
    unrelated.name="Unrelated edit";live.open_part(unrelated_id)->session.commit(unrelated);
    const auto fresh_started=std::chrono::steady_clock::now();
    for(int repeat=0;repeat<20;++repeat) {
        workspace::DrawingProjection fresh(&live,dir/"interactive.drwz");
        auto packet=display;fresh.project(packet,{.interactive=true});
        require(fresh.source_load_count()==1&&fresh.calculated_interactive_camera_count()==1&&
            packet.measurement_geometry==display.measurement_geometry,
            "Fresh Part projection changed reference geometry");
    }
    const auto fresh_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-fresh_started).count();
    const auto reuse_started=std::chrono::steady_clock::now();
    for(int repeat=0;repeat<20;++repeat) {
        workspace::DrawingProjection independent(&live,dir/"interactive.drwz",&interactive);
        auto packet=display;independent.project(packet,{.interactive=true});
        require(independent.source_load_count()==0&&independent.calculated_interactive_camera_count()==0&&
            packet.output_source==display.output_source&&packet.measurement_geometry==display.measurement_geometry,
            "Unrelated Part edit invalidated a calculated Part projection");
    }
    std::cout<<"Part projection after unrelated edit, 20 preparations fresh_ms="<<fresh_ms<<" reuses_ms="<<
        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-reuse_started).count()<<"\n";
    workspace::Workspace unsaved;unsaved.documents()=live.documents();
    auto edited=part;zima::test::profile_dimension(edited,edited.history.front(),0)=25;
    unsaved.open_part(part.document_id)->session.commit(edited,kernel.evaluate_history(edited.kernel_operations()));
    workspace::DrawingProjection unsaved_commit(&unsaved,dir/"interactive.drwz",&interactive);
    auto unsaved_display=display;unsaved_commit.project(unsaved_display,{.interactive=true});
    require(unsaved_commit.source_load_count()==1&&unsaved_commit.calculated_interactive_camera_count()==1,
        "Unsaved edit with the same runtime identity reused a stale interactive view");near(width(unsaved_display),25);
    auto saved_display=drawing::DrawingDocument::create_default();saved_display.sheets.front().views={display};saved_display.save(dir/"interactive.drwz");
    {
        std::ifstream input(dir/"interactive.drwz",std::ios::binary);
        std::string line;
        while(std::getline(input,line)&&!line.starts_with("param.cpp_drawing=")){}
        const auto packet=Json::parse(line.substr(std::string("param.cpp_drawing=").size()));
        const auto& row=packet.at("sheets").at(0).at("views").at(0);
        require(packet.at("version")==15&&packet.at("output_sources").at("0").is_array()&&
            packet.at("measurement_sources").at("0").is_array()&&row.at("projected_edges")==Json::array()&&
            row.at("projected_triangles")==Json::array()&&packet.at("output_sources").size()==1,
            "Interactive Drawing stored duplicate projection arrays or lost its native snapshot");
        // Alter one byte near the end of a checksummed frame, keeping valid JSON.
        const auto block=packet.at("output_sources").at("0").at(0).at(1).get<std::string>();
        const auto start=line.find(block);
        require(start!=std::string::npos&&block.size()>12,"Missing compressed Drawing block");
        auto& byte=line[start+block.size()-9];
        byte=byte=='A'?'B':'A';
        {
            std::ofstream bad(dir/"corrupt.drwz",std::ios::binary);
            bad<<"[Document]\nformat_version=22\ntype=drawing\n"<<line<<"\n";
        }
        bool rejected=false;
        try { (void)drawing::DrawingDocument::load(dir/"corrupt.drwz"); }
        catch(const std::exception&) {rejected=true;}
        require(rejected,"A damaged Drawing snapshot was accepted");
    }
    auto reopened=drawing::DrawingDocument::load(dir/"interactive.drwz").sheets.front().views.front();
    require(reopened.projected_triangles.size()==display.projected_triangles.size()&&
        reopened.projected_edges.size()==display.projected_edges.size()&&
        *reopened.measurement_geometry==*display.measurement_geometry,
        "Reopening an interactive Drawing changed the projection or its measurement references");
    require(reopened.output_source&&reopened.projected_edges.front().vertex_depths==display.projected_edges.front().vertex_depths,"Reopened drawing lost deferred output geometry");
    drawing::prepare_output_view(reopened);
    require(!reopened.output_source&&reopened.projected_edges.size()==original.projected_edges.size(),"Deferred output changed edge count");
    for(std::size_t i=0;i<original.projected_edges.size();++i)require(reopened.projected_edges[i].points==original.projected_edges[i].points&&reopened.projected_edges[i].hidden==original.projected_edges[i].hidden&&reopened.projected_edges[i].source==original.projected_edges[i].source,"Deferred output changed exact geometry, visibility or identity");
    auto broken=display;broken.breaks={{"depth-break",false,2,3,1,drawing::BreakMark::Zigzag}};
    const auto clipped=drawing::broken_edges(broken);require(!clipped.empty(),"Interactive break removed every edge");
    for(const auto& edge:clipped)require(edge.points.size()==edge.vertex_depths.size(),"Interactive break lost interpolated depth");
    auto detail=display;detail.id="depth-detail";detail.detail_view=true;detail.parent_view_id=display.id;
    detail.crop=drawing::ViewCrop{drawing::ViewCropShape::Circle,{0,0},{{5,5}}};
    drawing::refresh_detail_view(detail,broken);
    require(detail.output_source==broken.output_source&&detail.breaks.size()==1&&detail.measurement_geometry==broken.measurement_geometry,"Detail lost source, break or measurement snapshot");
    drawing::prepare_output_view(detail);require(!detail.output_source&&detail.crop&&detail.breaks.size()==1,"Output preparation discarded detail or break settings");
    workspace::DrawingProjection commit(&live,dir/"reuse.drwz",&preview);auto reused=original;commit.project(reused,{});
    require(commit.calculated_camera_count()==0,"Unchanged source repeated camera calculation");
    require(reused.projected_edges.size()==original.projected_edges.size()&&reused.projected_triangles.size()==original.projected_triangles.size(),"Reuse changed geometry counts");
    for(std::size_t i=0;i<original.projected_edges.size();++i) {
        const auto& a=original.projected_edges[i];const auto& b=reused.projected_edges[i];
        require(a.points==b.points&&a.source==b.source&&a.hidden==b.hidden&&a.tangent==b.tangent&&a.silhouette==b.silhouette,"Reuse changed edge geometry or visibility");
    }
    // Identical IDs do not imply identical geometry. Open unsaved source edits
    // and a new camera must both invalidate the corresponding projection.
    zima::test::profile_dimension(part,part.history.front(),0)=35;
    workspace::Workspace changed;changed.add_part(part,kernel.evaluate_history(part.kernel_operations()),path);
    workspace::DrawingProjection after_edit(&changed,dir/"reuse.drwz",&preview);auto updated=original;after_edit.project(updated,{});
    require(after_edit.calculated_camera_count()==1,"Changed source reused stale geometry");near(width(updated),35);
    updated.camera=drawing::standard_camera(drawing::ViewOrientation::Right);after_edit.project(updated,{});
    require(after_edit.calculated_camera_count()==2,"Changed camera reused stale geometry");
    // Preserve signed coordinates in cache validity; never merge side states.
    auto positive_zero=calculated;require(!positive_zero.back().mesh.vertices.empty(),"Missing box vertices");
    positive_zero.back().mesh.vertices.front().z=0.;
    workspace::Workspace zero_before;zero_before.add_part(live.open_part(part.document_id)->session.document(),positive_zero,path);
    workspace::DrawingProjection zero_preview(&zero_before,dir/"reuse.drwz");auto zero_view=original;zero_preview.project(zero_view,{});
    auto negative_zero=positive_zero;negative_zero.back().mesh.vertices.front().z=-0.;
    workspace::Workspace zero;zero.add_part(live.open_part(part.document_id)->session.document(),negative_zero,path);
    workspace::DrawingProjection changed_zero(&zero,dir/"reuse.drwz",&zero_preview);changed_zero.project(zero_view,{});
    require(changed_zero.calculated_camera_count()==1,"Changed signed source coordinate reused stale projection");
    const auto& unchanged=live.open_part(part.document_id)->session.document();unchanged.save(path,calculated);
    workspace::DrawingProjection disk_preview(nullptr,dir/"reuse.drwz");auto disk_view=original;disk_preview.project(disk_view,{});
    workspace::DrawingProjection disk_commit(nullptr,dir/"reuse.drwz",&disk_preview);disk_commit.project(disk_view,{});
    require(disk_commit.calculated_camera_count()==0,"Unchanged native source repeated projection");
    part.save(path,kernel.evaluate_history(part.kernel_operations()));
    workspace::DrawingProjection disk_changed(nullptr,dir/"reuse.drwz",&disk_preview);disk_changed.project(disk_view,{});
    require(disk_changed.calculated_camera_count()==1,"Modified native source reused stale projection");near(width(disk_view),35);
    // A nested dependency can change without changing the root Assembly or its
    // timestamp. Validate native bytes across the complete loaded hierarchy.
    unchanged.save(path,calculated);
    auto nested=assembly::AssemblyDocument::create_default();
    nested.components.push_back(assembly::AssemblyDocument::create_part_occurrence("Part",part.document_id,path,calculated.back()));
    const auto nested_path=dir/"nested.asmz";nested.save(nested_path);
    auto group=assembly::AssemblyDocument::create_default();
    group.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence("Nested",nested.document_id,nested_path,nested));
    const auto group_path=dir/"group.asmz";group.save(group_path);
    auto assembly_view=original;assembly_view.source_document_id=group.document_id;assembly_view.source_path=group_path;
    workspace::Workspace opened;opened.add_assembly(group,group_path);opened.refresh_source_geometry();
    workspace::Workspace hydrated;
    require(workspace::insert_native_document(hydrated,workspace::read_native_document(group_path))==group.document_id,
        "Opening Assembly for Drawing snapshot failed");
    {
        auto snapshot=hydrated.snapshot_drawing_sources();
        require(snapshot.cached_part_source_session(path,part.document_id)&&
            snapshot.cached_assembly_source_document(nested_path,nested.document_id),
            "First Drawing lost sources already loaded in 3D");
    }
    const auto source_before=opened.open_assembly(group.document_id)->session.document().components.front().calculated_source;
    document::NativeReadCapture inherited;
    {
        document::NativeReadCapture::Scope capture(inherited);
        auto snapshot=opened.snapshot_drawing_sources();snapshot.refresh_source_geometry();
        require(snapshot.open_assembly(group.document_id)->session.document().components.front().calculated_source.shares_with(source_before),
            "Drawing snapshot replaced unchanged native source geometry");
    }
    require(inherited.contains(path)&&inherited.contains(nested_path),"Drawing cache reuse lost native dependency evidence");
    workspace::DrawingProjection nested_preview(nullptr,dir/"reuse.drwz");nested_preview.project(assembly_view,{.interactive=true,.placement_only=true});
    const auto placement_edges=assembly_view.projected_edges;
    const auto placement_triangles=assembly_view.projected_triangles;
    workspace::DrawingProjection nested_commit(nullptr,dir/"reuse.drwz",&nested_preview);nested_commit.project(assembly_view,{.interactive=true});
    require(nested_commit.source_load_count()==0&&nested_commit.calculated_interactive_camera_count()==0,"Unchanged nested Assembly was prepared twice");
    require(assembly_view.projected_edges.shares_with(placement_edges)&&assembly_view.projected_triangles.shares_with(placement_triangles),
        "Placement commit copied or replaced unchanged calculated geometry");
    require(!nested_commit.source(assembly_view).bom.empty(),"Placement reuse omitted deferred Assembly metadata");
    auto expected_annotations=assembly_view;
    drawing::refresh_model_annotations(expected_annotations,workspace::drawing_annotation_sources(nullptr,group.document_id,group_path));
    auto annotation_document=drawing::DrawingDocument::create_default();annotation_document.sheets.front().views={assembly_view};
    annotation_document.save(dir/"cached-annotations.drwz");
    annotation_document.sheets.front().views={expected_annotations};annotation_document.save(dir/"uncached-annotations.drwz");
    const auto annotation_bytes=[](const fs::path& file){std::ifstream input(file,std::ios::binary);return std::string(std::istreambuf_iterator<char>(input),{});};
    require(annotation_bytes(dir/"cached-annotations.drwz")==annotation_bytes(dir/"uncached-annotations.drwz"),
        "Validated source reuse changed serialized annotations, geometry, frames or reference identities");
    auto linked=annotation_document;
    auto& linked_views=linked.sheets.front().views;
    linked_views.front().source_path=group_path.filename();
    auto second=linked_views.front();second.id="other-view";second.x+=50;
    second.camera=drawing::standard_camera(drawing::ViewOrientation::Right);
    linked_views.push_back(second);
    auto duplicate=second;duplicate.id="same-camera";duplicate.y+=35;duplicate.scale*=2;
    linked_views.push_back(duplicate);
    const auto linked_path=dir/"linked.drwz";
    linked.save(linked_path);
    {
        std::ifstream input(linked_path,std::ios::binary);
        std::string line;
        while(std::getline(input,line)&&!line.starts_with("param.cpp_drawing=")){}
        const auto packet=Json::parse(line.substr(std::string("param.cpp_drawing=").size()));
        require(packet.at("version")==16&&packet.at("output_sources").empty()&&
            packet.at("measurement_sources").empty(),"Linked views duplicated the native model");
        for(const auto& row:packet.at("sheets").at(0).at("views"))
            require(row.at("linked_geometry")==true&&row.at("projected_edges").empty()&&
                row.at("projected_triangles").empty(),"Linked view stored a redundant projection");
    }
    const auto frozen=drawing::DrawingDocument::load(linked_path);
    const auto& original_views=frozen.sheets.front().views;
    require(original_views.size()==3&&original_views[0].output_source&&
        original_views[1].output_source==original_views[0].output_source&&
        *original_views[0].measurement_geometry==*assembly_view.measurement_geometry,
        "Linked views lost shared source or exact measurement identities");
    require(original_views[1].projected_edges.data()!=original_views[0].projected_edges.data()&&
        original_views[1].projected_edges.data()==original_views[2].projected_edges.data()&&
        original_views[1].projected_triangles.data()==original_views[2].projected_triangles.data(),
        "Reopen did not separate distinct cameras or deduplicate identical ones");
    near(original_views[2].scale,duplicate.scale);near(original_views[2].y,duplicate.y);
    near(width(original_views.front()),20);
    auto break_document=linked;
    auto& parent=break_document.sheets.front().views[0];
    auto& projected=break_document.sheets.front().views[1];
    const auto& curves=parent.measurement_geometry->curves;
    const auto span=std::ranges::find_if(curves,[](const auto& c){
        return c.line&&c.points.size()>1&&std::abs(c.points.front().x-c.points.back().x)>19;
    });
    require(span!=curves.end(),"No spanning edge for linked break");
    const double center=-.5*(span->points.front().x+span->points.back().x);
    parent.breaks={{"removed",false,center-4,8,2,drawing::BreakMark::Zigzag}};
    projected.parent_view_id=parent.id;
    projected.projection_direction=drawing::ProjectionDirection::Top;
    projected.camera=drawing::projected_camera(parent.camera,projected.projection_direction,break_document.sheets.front().projection_method);
    projected.inherit_parent_breaks=true;
    drawing::refresh_inherited_view_breaks(projected,parent);
    require(!projected.breaks.empty(),"Linked child did not inherit the shared axis");
    auto dim=drawing::make_drawing_dimension(parent.id);
    dim.attachments={{drawing::DimensionAttachmentKind::CurvePoint,span->source,{},0},
                     {drawing::DimensionAttachmentKind::CurvePoint,span->source,{},1}};
    drawing::refresh_drawing_dimension(parent,dim);
    break_document.sheets.front().dimensions={dim};
    const auto broken_path=dir/"linked-break.drwz";
    break_document.save(broken_path);
    const auto check_break=[&](double length) {
        const auto opened=drawing::DrawingDocument::load(broken_path);
        const auto& sheet=opened.sheets.front();
        const auto& base=sheet.views[0];const auto& child=sheet.views[1];
        require(base.breaks==parent.breaks&&child.breaks==projected.breaks&&child.inherit_parent_breaks&&
                child.output_source==base.output_source&&drawing::break_hidden(base,{center,0}),
                "Linked view lost break position, inheritance or source");
        const auto& saved_dim=sheet.dimensions.at(0);
        require(saved_dim.attachments.front().reference==span->source,"Linked break lost edge identity");
        const auto measurement=drawing::evaluate_drawing_dimension(base,saved_dim);
        require(measurement.state==drawing::MeasurementState::Resolved,"Spanning dimension became unresolved");
        near(measurement.presentations.at(0).value,length);
    };
    check_break(20);
    auto vector_view=original_views.front();drawing::prepare_output_view(vector_view);
    require(!vector_view.projected_edges.empty()&&!vector_view.output_source,
        "Deferred vector output from a linked view failed");
    fs::rename(group_path,dir/"group-temporary.asmz");
    bool missing_rejected=false;
    try { (void)drawing::DrawingDocument::load(linked_path); }
    catch(const std::exception&) {missing_rejected=true;}
    fs::rename(dir/"group-temporary.asmz",group_path);
    require(missing_rejected,"Missing linked source produced a blank Drawing");
    auto replaced=linked;
    replaced.sheets.front().views.front().source_path=nested_path;
    replaced.sheets.front().views.resize(1);
    replaced.save(dir/"unlinked.drwz");
    const auto unlinked=drawing::DrawingDocument::load(dir/"unlinked.drwz");
    require(unlinked.sheets.front().views.front().source_document_id==group.document_id&&
        *unlinked.sheets.front().views.front().measurement_geometry==*assembly_view.measurement_geometry,
        "An unrelated model replaced the embedded fallback");
    near(width(unlinked.sheets.front().views.front()),20);
    const auto timestamp=fs::last_write_time(path);
    part.save(path,kernel.evaluate_history(part.kernel_operations()));fs::last_write_time(path,timestamp);
    near(width(original_views.front()),20);
    near(width(drawing::DrawingDocument::load(linked_path).sheets.front().views.front()),35);
    check_break(35);
    workspace::DrawingProjection nested_changed(nullptr,dir/"reuse.drwz",&nested_preview);nested_changed.project(assembly_view,{.interactive=true});
    require(nested_changed.source_load_count()==1&&nested_changed.calculated_interactive_camera_count()==1,
        "Changed nested Part with unchanged timestamp reused stale preview");near(width(assembly_view),35);
    workspace::DrawingProjection cached_changed(&opened,dir/"reuse.drwz");auto cached_view=original;
    cached_view.source_document_id=group.document_id;cached_view.source_path=group_path;
    cached_changed.project(cached_view,{.interactive=true});near(width(cached_view),35);
    require(opened.open_assembly(group.document_id)->session.document().components.front().calculated_source.shares_with(source_before),
        "Preparing a Drawing published changed source geometry into the open Assembly");
    require(!inherited.unchanged(),"Native cache reuse lost same-timestamp invalidation");
    require(!hydrated.snapshot_drawing_sources().cached_part_source_session(path,part.document_id),
        "First Drawing reused an obsolete hydrated Part with preserved file timestamp");
    workspace::DrawingProjection changed_hydrated(&hydrated,dir/"reuse.drwz");
    auto hydrated_view=cached_view;changed_hydrated.project(hydrated_view,{.interactive=true});
    near(width(hydrated_view),35);
    // A source becoming available must also invalidate an earlier missing state.
    const auto absent=dir/"missing.prtz";
    document::NativeReadCapture capture;
    {document::NativeReadCapture::Scope scope(capture);document::NativeReadCapture::observe(absent);}
    require(capture.unchanged(),"Stable missing dependency changed");unchanged.save(absent,calculated);
    require(!capture.unchanged(),"Newly available dependency did not invalidate the capture");
    document::NativeReadCapture outer,inner;
    {document::NativeReadCapture::Scope first(outer);{document::NativeReadCapture::Scope second(inner);document::NativeReadCapture::observe(path);}}
    require(outer.contains(path)&&inner.contains(path)&&outer.unchanged()&&inner.unchanged(),"Nested native captures lost their outer dependency");
    auto long_directory=dir/"capture-long-path";
    for(int i=0;i<10;++i)long_directory/="native-source-path-0123456789";
    fs::create_directories(document::native_file_io_path(long_directory));
    const auto long_path=long_directory/"source.prtz";
    {std::ofstream file(document::native_file_io_path(long_path));file<<"first";}
    document::NativeReadCapture long_capture;
    {document::NativeReadCapture::Scope scope(long_capture);document::NativeReadCapture::observe(long_path);}
    require(long_capture.unchanged(),"Unchanged long native path invalidated cache");
    {std::ofstream file(document::native_file_io_path(long_path));file<<"other";}
    require(!long_capture.unchanged(),"Long native path hid changed source bytes");
    fs::remove(document::native_file_io_path(long_path));
    for(auto folder=long_directory;folder!=dir;folder=folder.parent_path())
        fs::remove(document::native_file_io_path(folder));
}
void verify_editing(const kernel::OcctKernel& kernel,fs::path dir) {
    workspace::Workspace live;auto part=document::PartDocument::create_default();auto box=zima::test::rectangular_feature(part,{20,10,6});part.history={box};
    static_cast<void>(test::family_length_binding(part,box));
    auto boundaries=kernel.evaluate_history(part.kernel_operations());
    auto section=document::create_section();static_cast<void>(section.sketch.add_segment(-30,0,30,0));part.sections.push_back(section);
    live.add_part(part,boundaries,dir/"editing.prtz");
    auto doc=drawing::DrawingDocument::create_default();const auto sheet=doc.sheets.front().id,id=doc.document_id;doc.sheets.front().default_scale=2;
    live.add_drawing(doc,dir/"editing.drwz");live.activate(id);live.display_top_level(id);command_host::Host host(live,kernel,dir);
    const auto source_revision=live.open_part(part.document_id)->session.revision();
    const auto base=run(host,"drawing.view.create",{{"sheet",sheet},{"source",part.document_id},{"name","Hlavní pohled"},{"x_mm",80},{"y_mm",50}}).data;
    const auto parent=base.at("view").get<std::string>();near(base.at("scale").get<double>(),2);near(width(*live.open_drawing(id)->document().find_view(parent)),20);
    for(const auto* direction:{"top_right","top_left","bottom_left","bottom_right"}) {
        const auto revision=live.open_drawing(id)->revision();const auto count=live.open_drawing(id)->document().sheets.front().views.size();
        const auto rejected=host.execute({{"command","drawing.view.create"},{"arguments",{{"sheet",sheet},{"parent_view",parent},{"projection_direction",direction},{"distance_mm",30}}}});
        require(!rejected.ok&&live.open_drawing(id)->revision()==revision&&live.open_drawing(id)->document().sheets.front().views.size()==count,"Diagonal projected view creation was accepted or partially committed");
    }
    for(auto delta:std::array{drawing::Point2{-10,5},drawing::Point2{-5,10},drawing::Point2{5,10},drawing::Point2{10,5},drawing::Point2{10,-5},drawing::Point2{5,-10},drawing::Point2{-5,-10},drawing::Point2{-10,-5}}) {
        const auto direction=drawing::cardinal_projection_direction(delta);
        require(drawing::is_cardinal_projection(direction),"Off-axis projected placement created a diagonal direction");
        const auto ray=workspace::projection_placement(direction,1);
        require(std::abs(ray.x)+std::abs(ray.y)==1,"Projected placement did not snap to a single paper axis");
    }
    const auto child=run(host,"drawing.view.create",{{"sheet",sheet},{"parent_view",parent},{"projection_direction","right"},{"distance_mm",30}}).data.at("view").get<std::string>();
    require(live.open_drawing(id)->document().find_view(child)->name=="Pohled 2","CLI projected view has no numbered name");
    near(width(*live.open_drawing(id)->document().find_view(child)),10);near(live.open_drawing(id)->document().find_view(child)->x,50);
    const auto grand=run(host,"drawing.view.create",{{"sheet",sheet},{"parent_view",child},{"projection_direction","top"},{"distance_mm",25}}).data.at("view").get<std::string>();
    run(host,"drawing.view.set",{{"view",parent},{"x_mm",100},{"y_mm",60},{"scale",.5},{"orientation","back"},{"display_style","hidden_edges"},{"value_locks",Json::array({"scale"})}});
    const auto& current=live.open_drawing(id)->document();near(current.find_view(child)->x,70);near(current.find_view(grand)->x,70);near(current.find_view(grand)->y,85);
    near(current.find_view(parent)->scale,.5);near(current.find_view(child)->scale,2);require(current.find_view(parent)->value_locks.contains("scale"),"View value locks lost");
    run(host,"undo");near(live.open_drawing(id)->document().find_view(grand)->y,75);run(host,"redo");near(live.open_drawing(id)->document().find_view(grand)->y,85);
    run(host,"drawing.view.set",{{"view",child},{"distance_mm",40}});near(live.open_drawing(id)->document().find_view(child)->x,60);near(live.open_drawing(id)->document().find_view(grand)->x,60);
    const auto revision=live.open_drawing(id)->revision(),generation=live.open_drawing(id)->data_generation();
    for(const auto& args:std::vector<Json>{
        {{"view",parent},{"scale",0}},{{"view",parent},{"scale",1},{"use_sheet_scale",true}},{{"view",parent},{"name","   "}},
        {{"view",child},{"source",part.document_id}},{{"view",child},{"x_mm",0}},{{"view",parent},{"value_locks",Json::array({"other"})}},
        {{"view",parent},{"camera",{{"horizontal",{1,0,0}},{"vertical",{0,1,0}},{"depth",{0,0,-1}}}}},
        {{"view",parent},{"camera",{{"horizontal",{2,0,0}},{"vertical",{0,1,0}},{"depth",{0,0,-1}}}}},
        {{"view",parent},{"section","missing"}}}) {
        require(!host.execute({{"command","drawing.view.set"},{"arguments",args}}).ok,"Invalid view edit accepted");
        require(live.open_drawing(id)->revision()==revision&&live.open_drawing(id)->data_generation()==generation,"Failed edit changed Drawing history");
    }
    run(host,"drawing.view.set",{{"view",parent},{"camera",{{"horizontal",{0,1,0}},{"vertical",{0,0,1}},{"depth",{1,0,0}}}}});near(width(*live.open_drawing(id)->document().find_view(parent)),10);
    run(host,"undo");
    // A late descendant error must not publish the already-projected parent.
    auto bad=live.open_drawing(id)->document();bad.find_view(grand)->section_id="missing";live.open_drawing(id)->commit(bad);const auto bad_revision=live.open_drawing(id)->revision();
    require(!host.execute({{"command","drawing.view.set"},{"arguments",{{"view",parent},{"x_mm",150}}}}).ok&&live.open_drawing(id)->revision()==bad_revision,"Descendant failure partly committed parent");
    near(live.open_drawing(id)->document().find_view(parent)->x,100);run(host,"undo");
    require(live.open_part(part.document_id)->session.revision()==source_revision,"Drawing edit regenerated its source");
    run(host,"drawing.view.set",{{"view",parent},{"guide_count",7},{"guide_spacing_mm",1.234}});
    const auto breaks=Json::array({{{"id","one"},{"vertical",false},{"start",-15},{"length",5},{"gap",1},{"mark",2}}});
    run(host,"drawing.view.set",{{"view",parent},{"breaks",breaks}});run(host,"undo");require(live.open_drawing(id)->document().find_view(parent)->breaks.empty(),"Undo retained break");run(host,"redo");
    run(host,"save");const auto saved=drawing::DrawingDocument::load(dir/"editing.drwz");require(saved.find_view(grand)&&saved.find_view(parent)->name=="Hlavní pohled","Native Drawing lost edited views");
    require(saved.find_view(parent)->breaks.size()==1&&saved.find_view(child)->breaks.empty(),"View break leaked to child or failed to persist");
    require(saved.find_view(parent)->dimension_guide_count==7&&saved.find_view(parent)->dimension_guide_spacing==1.234,"Guide count or spacing did not persist");
    for(double start:{-2.,-1.,0.}) {
        const auto vertical=Json::array({{{"id","shared"},{"vertical",true},{"start",start},{"length",1},{"gap",1},{"mark",2}}});
        run(host,"drawing.view.set",{{"view",parent},{"breaks",vertical}});
        const auto& inherited=*live.open_drawing(id)->document().find_view(child);
        require(inherited.inherit_parent_breaks&&inherited.breaks==live.open_drawing(id)->document().find_view(parent)->breaks,"Parent edits did not update projected breaks");
    }
    run(host,"drawing.view.set",{{"view",child},{"inherit_parent_breaks",false}});
    const auto own=live.open_drawing(id)->document().find_view(child)->breaks;
    run(host,"drawing.view.set",{{"view",parent},{"breaks",Json::array()}});
    require(live.open_drawing(id)->document().find_view(child)->breaks==own,"Detached projected breaks changed with the parent");
    run(host,"undo");run(host,"undo");require(live.open_drawing(id)->document().find_view(child)->inherit_parent_breaks,"Undo lost break inheritance");
    run(host,"redo");run(host,"redo");run(host,"save");
    const auto detached=drawing::DrawingDocument::load(dir/"editing.drwz");
    require(!detached.find_view(child)->inherit_parent_breaks&&detached.find_view(child)->breaks==own,"Detached breaks did not reopen");
    run(host,"drawing.view.set",{{"view",child},{"inherit_parent_breaks",true}});run(host,"save");
    require(drawing::DrawingDocument::load(dir/"editing.drwz").find_view(child)->inherit_parent_breaks,"Inherited breaks did not reopen");
    run(host,"drawing.view.delete",{{"view",parent}});run(host,"undo");require(live.open_drawing(id)->document().find_view(grand),"Undo lost view identities");
    auto empty=document::PartDocument::create_default();live.add_part(empty,{},{});
    require(!host.execute({{"command","drawing.view.create"},{"arguments",{{"sheet",sheet},{"source",empty.document_id}}}}).ok,"Uncalculated empty source accepted");
    // Separate sources in one projection session must never reuse another mesh.
    auto second=part;second.document_id=document::PartDocument::create_default().document_id;zima::test::resize_rectangular_feature(second,second.history.front(),{7,7,7});auto small=kernel.evaluate_history(second.kernel_operations());live.add_part(second,small,{});
    const auto unsaved_view=run(host,"drawing.view.create",{{"sheet",sheet},{"source",second.document_id}}).data.at("view").get<std::string>();
    near(width(*live.open_drawing(id)->document().find_view(unsaved_view)),7);
    require(live.open_drawing(id)->document().sheets.front().bom_rows.front().source_document_id==part.document_id&&
        live.open_drawing(id)->document().sheets.front().bom_source_document_id==part.document_id,
        "Independent view source changed the sheet title-block and BOM variant");
    workspace::DrawingProjection projection(&live,{});auto a=drawing::DrawingDocument::create_view(part.document_id,{},{}),b=drawing::DrawingDocument::create_view(second.document_id,{},{});
    projection.project(a,{});projection.project(b,{});near(width(a),20);near(width(b),7);a.camera=drawing::standard_camera(drawing::ViewOrientation::Right);projection.project(a,{});near(width(a),10);
    const auto section_view=run(host,"drawing.view.create",{{"sheet",sheet},{"source",part.document_id},{"section",section.id},{"scale",2}}).data.at("view").get<std::string>();
    const auto* cut=live.open_drawing(id)->document().find_view(section_view);
    require(cut->section_snapshot&&cut->section_snapshot->id==section.id&&!cut->section_parent_id.empty()&&std::ranges::any_of(cut->projected_edges,[](const auto& edge){return edge.hatch;}),"Command Section view lost its cut, hatch or trace parent");
    run(host,"drawing.view.set",{{"view",parent},{"section_markers",Json::array({section.id})}});
    require(run(host,"drawing.view.get",{{"view",parent}}).data.at("section_markers")==Json::array({section.id}),"Section trace selection did not persist");
    run(host,"drawing.view.set",{{"view",section_view},{"section",""}});require(!live.open_drawing(id)->document().find_view(section_view)->section_snapshot,"Clearing Section kept the old cut");
    require(live.open_part(part.document_id)->session.revision()==source_revision,"Section view edit changed its source model");
}
void verify(const kernel::OcctKernel& kernel,fs::path dir){
    fs::create_directory(dir/"drawings");const auto source_path=dir/"source.prtz";
    auto part=document::PartDocument::create_default();auto box=zima::test::rectangular_feature(part,{20,10,6});part.history={box};
    static_cast<void>(test::family_length_binding(part,box));
    auto boundaries=kernel.evaluate_history(part.kernel_operations());part.save(source_path,boundaries);
    workspace::Workspace live;live.add_part(part,boundaries,source_path);
    auto doc=drawing::DrawingDocument::create_default();doc.source_document_id=part.document_id;doc.source_path="../source.prtz";doc.sheets.front().bom_source_document_id=part.document_id;
    auto parent=drawing::DrawingDocument::create_view(part.document_id,"../source.prtz",boundaries.back().mesh);
    auto child=drawing::DrawingDocument::create_view(part.document_id,"../source.prtz",boundaries.back().mesh);child.parent_view_id=parent.id;child.projection_direction=drawing::ProjectionDirection::Right;
    auto grand=drawing::DrawingDocument::create_view(part.document_id,"../source.prtz",boundaries.back().mesh);grand.parent_view_id=child.id;grand.projection_direction=drawing::ProjectionDirection::Top;
    doc.sheets.front().views={grand,child,parent};const auto sheet=doc.sheets.front().id;
    auto dim=drawing::make_drawing_dimension(parent.id);const auto curve=std::ranges::find_if(parent.measurement_geometry->curves,[](const auto& c){return c.points.size()>1&&std::abs(c.points.front().x-c.points.back().x)>19;});require(curve!=parent.measurement_geometry->curves.end(),"Box has no original measuring curve");
    dim.attachments={{drawing::DimensionAttachmentKind::CurvePoint,curve->source,{},0},{drawing::DimensionAttachmentKind::CurvePoint,curve->source,{},1}};
    drawing::refresh_drawing_dimension(parent,dim);near(drawing::evaluate_drawing_dimension(parent,dim).presentations[0].value,20);doc.sheets.front().dimensions={dim};
    live.add_drawing(doc,dir/"drawings/view.drwz");const auto id=doc.document_id;live.activate(id);live.display_top_level(id);command_host::Host host(live,kernel,dir);auto* state=live.open_drawing(id);
    const auto limited=run(host,"drawing.view.list",{{"limit",1}}).data;require(limited.at("total")==3&&limited.at("items").size()==1,"Drawing view query limit lost total");
    const auto references=run(host,"drawing.view.references",{{"view",parent.id}}).data;
    require(references.at("total").get<int>()>0&&references.at("source_document")==part.document_id,"Drawing view lost persisted measuring references");
    const auto query_revision=state->revision();run(host,"drawing.view.get",{{"view",parent.id}});require(state->revision()==query_revision,"Reading a view changed history");
    auto changed=part;zima::test::profile_dimension(changed,changed.history.front(),0)=40;auto larger=kernel.evaluate_history(changed.kernel_operations());live.open_part(part.document_id)->session.commit(changed,larger);
    near(width(*state->document().find_view(parent.id)),20);const auto source_revision=live.open_part(part.document_id)->session.revision();
    run(host,"regenerate");near(width(*state->document().find_view(parent.id)),40);
    near(drawing::evaluate_drawing_dimension(*state->document().find_view(parent.id),state->document().sheets.front().dimensions.front()).presentations[0].value,40);
    const auto expected=drawing::projected_camera(parent.camera,child.projection_direction,doc.sheets.front().projection_method);
    const auto& actual=state->document().find_view(child.id)->camera;near(actual.horizontal.x,expected.horizontal.x);near(actual.horizontal.y,expected.horizontal.y);near(actual.vertical.z,expected.vertical.z);
    require(live.open_part(part.document_id)->session.revision()==source_revision&&state->document().sheets.front().bom_rows.size()==1&&!state->document().find_view(parent.id)->model_annotations.empty(),"Regeneration changed source or omitted BOM and annotations");
    run(host,"undo");near(width(*state->document().find_view(parent.id)),20);run(host,"redo");near(width(*state->document().find_view(parent.id)),40);
    const auto before_rotation=state->document();
    auto dimensioned=before_rotation;
    auto child_dimension=drawing::make_drawing_dimension(child.id);child_dimension.attachments=dim.attachments;
    auto grand_dimension=drawing::make_drawing_dimension(grand.id);grand_dimension.attachments=dim.attachments;
    dimensioned.sheets.front().dimensions.push_back(child_dimension);dimensioned.sheets.front().dimensions.push_back(grand_dimension);
    state->commit(dimensioned);
    const auto root_camera=dimensioned.find_view(parent.id)->camera;
    const auto camera=drawing::rotated_camera(root_camera,0,0,27);
    const auto vector=[](kernel::Vec3 p){return Json::array({p.x,p.y,p.z});};
    run(host,"drawing.view.set",{{"view",parent.id},{"camera",{{"horizontal",vector(camera.horizontal)},{"vertical",vector(camera.vertical)},{"depth",vector(camera.depth)}}}});
    require(state->document().sheets.front().dimensions.empty(),"Camera roll retained measurements in changed projection planes");
    for(const auto& annotation:dimensioned.find_view(parent.id)->model_annotations) {
        const auto& current=state->document().find_view(parent.id)->model_annotations;
        const auto found=std::ranges::find(current,annotation.source,&drawing::ModelAnnotation::source);
        require(found!=current.end()&&found->value==annotation.value&&found->model_dimension==annotation.model_dimension,"Rotating Drawing changed model dimensions");
    }
    run(host,"undo");require(state->document().sheets.front().dimensions==dimensioned.sheets.front().dimensions,"Rotation Undo lost Drawing dimensions");
    run(host,"redo");require(state->document().sheets.front().dimensions.empty(),"Rotation Redo retained Drawing dimensions");
    run(host,"undo");run(host,"undo");
    require(state->document().sheets.front().dimensions==before_rotation.sheets.front().dimensions,"Rotation checks did not restore the initial dimensions");
    const auto snapshot_references=run(host,"drawing.view.references",{{"view",parent.id}}).data;
    changed.save(source_path,larger);
    const auto open_mesh=workspace::read_drawing_source(&live,source_path,part.document_id).second;
    const auto closed_mesh=workspace::read_drawing_source(nullptr,source_path,part.document_id).second;
    require(open_mesh.original_references.points.size()==closed_mesh.original_references.points.size()&&open_mesh.original_references.edges.size()==closed_mesh.original_references.edges.size()&&open_mesh.edges.size()==closed_mesh.edges.size(),"Open and closed Parts expose different reference packets");
    live.remove(part.document_id);state=live.open_drawing(id);fs::remove(source_path);const auto revision=state->revision(),generation=state->data_generation();
    require(run(host,"drawing.view.references",{{"view",parent.id}}).data==snapshot_references,"View reference query loaded a missing source");
    require(!host.execute({{"command","regenerate"}}).ok&&state->revision()==revision&&state->data_generation()==generation,"Missing source partially committed drawing regeneration");
    changed.save(source_path,larger);run(host,"regenerate");require(live.size()==1,"Drawing regeneration opened source tabs");near(width(*state->document().find_view(parent.id)),40);
    run(host,"save");const auto persisted=drawing::DrawingDocument::load(state->path);require(persisted.sheets.front().views.size()==3&&persisted.find_view(parent.id)->measurement_geometry->curves.size()==state->document().find_view(parent.id)->measurement_geometry->curves.size(),"Regenerated view data did not persist");
    auto cyclic=state->document();cyclic.find_view(parent.id)->parent_view_id=child.id;state->commit(cyclic);const auto cycle_revision=state->revision();
    auto failed=host.execute({{"command","regenerate"}});require(!failed.ok&&failed.code=="dependency_cycle"&&state->revision()==cycle_revision,"Projection cycle was accepted or partly committed");run(host,"undo");
    auto wrong=changed;wrong.document_id="other-part";wrong.save(source_path,larger);const auto before=state->revision();failed=host.execute({{"command","regenerate"}});require(!failed.ok&&failed.code=="source_identity"&&state->revision()==before,"Wrong native source identity was accepted");changed.save(source_path,larger);
    auto next=state->document();auto independent=drawing::DrawingDocument::create_view(part.document_id,"../source.prtz",larger.back().mesh);independent.section_parent_id=parent.id;next.sheets.front().views.push_back(independent);state->commit(next);
    const auto removed=run(host,"drawing.view.delete",{{"view",parent.id}}).data.at("removed");require(removed.size()==3&&state->document().sheets.front().views.size()==1&&state->document().sheets.front().dimensions.empty()&&state->document().find_view(independent.id)->section_parent_id.empty(),"View deletion left descendants, dimensions or a dangling section-parent link");
    run(host,"undo");require(state->document().find_view(grand.id)&&state->document().sheets.front().dimensions.front().id==dim.id,"View deletion Undo lost stable identities");
    failed=host.execute({{"command","drawing.view.list"},{"arguments",{{"limit",4294967297LL}}}});require(!failed.ok,"Overflowed view query limit accepted");
    auto wire=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_segment(0,0,8,6));wire.sketches.push_back(sketch);
    const auto wire_path=dir/fs::path(u8"Skica česká.PRTZ");wire.save(wire_path);
    const auto wire_mesh=workspace::read_drawing_source(nullptr,wire_path,wire.document_id).second;
    require(std::ranges::any_of(wire_mesh.edges,[](const auto& edge){return edge.points.size()==2&&std::abs(std::hypot(edge.points[1].x-edge.points[0].x,edge.points[1].y-edge.points[0].y)-10)<1e-6;}),"Closed Sketch-only Part lost its 10 mm curve");
    require(workspace::build_title_block_context_for_source(wire.document_id,wire_path,nullptr).file_stem=="Skica česká"&&!workspace::drawing_annotation_sources(nullptr,wire.document_id,wire_path).empty(),"Uppercase native extension or Unicode metadata failed");

}
}
void verify_breaks(const fs::path& dir) {
    drawing::DrawingView v;v.id="break-view";v.source_document_id="rod";v.scale=.5;v.camera={{1,0,0},{0,1,0},{0,0,-1}};
    v.breaks={{"first",false,100,700,8,drawing::BreakMark::Zigzag},{"second",false,850,50,5,drawing::BreakMark::Straight}};
    drawing::validate_view_breaks(v);
    near(drawing::break_map(v,{1000,0}).x,276);near(drawing::break_map(v,{800,0}).x,116);
    for(double x:{-100.,0.,100.,300.,800.,825.,850.,875.,900.,1000.})near(drawing::break_map(v,drawing::break_map(v,{x,5}),true).x,x);
    for(double scale:{.1,.5,2.}) {
        v.scale=scale;
        near((drawing::break_map(v,{800,0}).x-drawing::break_map(v,{100,0}).x)*scale,8);
    }
    v.scale=.5;
    auto fragments=drawing::break_fragments(v,{{0,0},{1000,0}});require(fragments.size()==3,"Multiple breaks lost retained fragments");near(fragments[1].front().x,800);near(fragments[1].back().x,850);
    drawing::ProjectedEdge e;e.points={{0,0},{1000,0}};e.source={"rod","edge",""};v.projected_edges={e};
    auto edges=drawing::broken_edges(v);require(edges.size()==3&&edges[2].source==e.source,"Break changed original edge identity");
    auto geometry=drawing::MeasurementGeometry{};geometry.points={{{"rod","a",""},{0,0,0}},{{"rod","b",""},{1000,0,0}},{{"rod","hidden",""},{500,0,0}}};drawing::MeasurementCurve curve;curve.source=e.source;curve.points={{0,0,0},{1000,0,0}};curve.line=true;geometry.curves={curve};v.measurement_geometry=drawing::share_measurement_geometry(geometry);
    require(drawing::measurement_candidates(v,{500,0},2,{}).empty(),"Hidden source offered a measurement candidate");
    auto d=drawing::make_drawing_dimension(v.id);drawing::DimensionAttachment a,b;a.kind=b.kind=drawing::DimensionAttachmentKind::Point;a.reference={"rod","a",""};b.reference={"rod","b",""};d.attachments={a,b};drawing::resize_dimension_segments(d);
    auto result=drawing::evaluate_drawing_dimension(v,d);require(result.state==drawing::MeasurementState::Resolved,"Spanning length became hidden");near(result.presentations[0].value,1000);
    d.attachments[1].reference={"rod","hidden",""};require(drawing::evaluate_drawing_dimension(v,d).state==drawing::MeasurementState::Hidden,"Hidden anchor was fabricated at break boundary");
    drawing::ProjectedTriangle triangle;triangle.points={drawing::Point2{0,0},drawing::Point2{1000,0},drawing::Point2{0,20}};v.projected_triangles={triangle};
    for(double scale:{.5,2.})for(bool vertical:{false,true}) {
        auto marks_view=v;marks_view.scale=scale;marks_view.breaks.resize(1);marks_view.breaks[0].vertical=vertical;
        if(vertical)zima::test::edit_published(marks_view.projected_edges,[&](auto& values){for(auto& edge:values)for(auto& p:edge.points)std::swap(p.x,p.y);});
        if(vertical)zima::test::edit_published(marks_view.projected_triangles,[&](auto& values){for(auto& face:values)for(auto& p:face.points)std::swap(p.x,p.y);});
        const auto marks=drawing::break_marks(marks_view);
        require(!marks.empty()&&marks[0].size()==6,"Zigzag mark missing its two arms");
        const auto a=marks[0][1],b=marks[0][2],c=marks[0][3];
        const double ux=a.x-b.x,uy=a.y-b.y,vx=c.x-b.x,vy=c.y-b.y;
        near(std::acos((ux*vx+uy*vy)/std::hypot(ux,uy)/std::hypot(vx,vy))*180/std::acos(-1.),20);
    }
    double area=0;for(const auto& t:drawing::broken_triangles(v)){const auto a=t.points[0],b=t.points[1],c=t.points[2];area+=std::abs((b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x))/2;}near(area,2175);
    auto doc=drawing::DrawingDocument::create_default();doc.sheets.front().views={v};doc.save(dir/"breaks.drwz");auto loaded=drawing::DrawingDocument::load(dir/"breaks.drwz");require(loaded.sheets.front().views.front().breaks==v.breaks,"Break native round trip changed settings");
    for(auto& cut:v.breaks)cut.vertical=true;near(drawing::break_map(v,{0,1000}).y,276);
    const auto valid=v.breaks;
    for(int fault=0;fault<6;++fault) {
        v.breaks=valid;
        if(fault==0)v.breaks[1].id=v.breaks[0].id;
        if(fault==1)v.breaks[1].vertical=false;
        if(fault==2)v.breaks[0].length=0;
        if(fault==3)v.breaks[0].gap=0;
        if(fault==4)v.breaks[0].mark=static_cast<drawing::BreakMark>(3);
        if(fault==5)v.breaks[1].start=v.breaks[0].start+v.breaks[0].length;
        bool rejected=false;try{drawing::validate_view_breaks(v);}catch(...){rejected=true;}
        require(rejected,"Invalid break configuration accepted");
    }
    v.breaks=valid;
    v.breaks[1].start=200;bool rejected=false;try{drawing::validate_view_breaks(v);}catch(...){rejected=true;}require(rejected,"Overlapping breaks accepted");
}
void verify_annotation_guides() {
    using namespace zima;
    for(auto shape:{drawing::ViewCropShape::Circle,drawing::ViewCropShape::Ellipse,drawing::ViewCropShape::Spline})
      for(double scale:{.5,1.,3.})for(bool broken:{false,true}) {
        drawing::DrawingView detail;detail.detail_view=true;detail.scale=scale;detail.dimension_guide_offset=5;detail.dimension_guide_count=1;
        detail.camera=drawing::standard_camera(drawing::ViewOrientation::Front);
        detail.crop=drawing::ViewCrop{shape,{0,0},shape==drawing::ViewCropShape::Spline?
            std::vector<drawing::Point2>{{-8,-4},{8,-4},{8,4},{-8,4}}:std::vector<drawing::Point2>{{10,shape==drawing::ViewCropShape::Circle?10.:5.}}};
        if(broken)detail.breaks={{"detail-break",false,-2,4,2,drawing::BreakMark::None}};
        drawing::ProjectedEdge edge;edge.points={{-1000,-1000},{1000,1000}};detail.projected_edges={edge};
        const double height=shape==drawing::ViewCropShape::Circle?10:5;
        const auto guides=drawing::annotation_guides(detail);require(guides.size()==4,"Detail has no own dimension frame");
        const auto a=drawing::break_paper(detail,guides[0].first),c=drawing::break_paper(detail,guides[1].second);
        near(a.x,-10*scale-5);near(c.x,10*scale+5);near(a.y,-height*scale-5);near(c.y,height*scale+5);
        require(drawing::snap_annotation(detail,drawing::break_paper(detail,{0,c.y+.1},true),.5).guide.has_value(),"Detail frame snapping uses parent bounds");
        drawing::ModelAnnotation item;item.model_envelope.include({-1000,-1000,-1000});item.model_envelope.include({1000,1000,1000});
        const auto own=drawing::drawing_dimension_envelope(detail,item);
        require(own.valid,"Detail dimension envelope missing");near(own.minimum.y,-height);near(own.maximum.y,height);
        detail.detail_view=false;require(drawing::drawing_dimension_envelope(detail,item)==item.model_envelope,"Ordinary model dimension frame changed");
    }
    drawing::DrawingView view;view.scale=2;view.dimension_guide_offset=5;view.dimension_guide_spacing=3;
    drawing::ProjectedEdge edge;edge.points={{0,0},{10,10}};view.projected_edges={edge};
    const auto snapped=drawing::snap_annotation(view,{10,25.2},.5);
    require(snapped.guide.has_value()&&std::abs(snapped.point.y-25)<1e-9,"Guide did not snap in paper millimetres");
    auto other=view;other.dimension_guide_offset=15;
    require(!drawing::snap_annotation(other,{10,25.2},.5).guide,"Another view supplied snap geometry");
    view.x=500;view.y=200;
    require(drawing::snap_annotation(view,{10,25.2},.5).point==snapped.point,"Sheet placement changed view-local snapping");
    view.dimension_guide_count=1;require(drawing::annotation_guides(view).size()==4&&!drawing::snap_annotation(view,{10,28.2},.5).guide,"Removed guide remains available for snapping");
    drawing::ModelAnnotation annotation;annotation.visible=true;
    annotation.model_envelope.include({-100,-100,-100});annotation.model_envelope.include({100,100,100});
    view.model_annotations={annotation};view.camera=drawing::standard_camera(drawing::ViewOrientation::Isometric);
    const auto rectangle=drawing::annotation_guides(view);
    require(rectangle.size()==4,"Model envelope replaced the 2D guide rectangle");
    near(rectangle[0].first.x,-5);near(rectangle[0].first.y,-5);near(rectangle[1].second.x,25);near(rectangle[1].second.y,25);
    view.breaks={{"middle",false,2,6,2,drawing::BreakMark::None}};
    const auto shortened=drawing::annotation_guides(view);require(shortened.size()==4,"Break split the helper rectangle");
    near(drawing::break_paper(view,shortened[1].first).x,15);
    require(drawing::snap_annotation(view,drawing::break_paper(view,{15.1,10},true),.5).guide.has_value(),"Broken-view guide did not snap in displayed coordinates");
    view.breaks.clear();
    view.dimension_guide_count=0;require(drawing::annotation_guides(view).empty(),"Zero count still generates guides");
    auto names=drawing::DrawingDocument::create_default();names.sheets.front().views={view,view};
    names.sheets.front().views[0].name="Custom";names.sheets.front().views[1].name="Pohled 3";
    require(workspace::next_drawing_view_name(names)=="Pohled 4","Default view name collides with an existing name");
    const auto camera=drawing::standard_camera(drawing::ViewOrientation::Isometric);
    const auto rotated=drawing::rotated_camera(camera,17,-23,31);
    const auto dot=[](auto a,auto b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    require(std::abs(dot(rotated.depth,rotated.depth)-1)<1e-12&&std::abs(dot(rotated.horizontal,rotated.vertical))<1e-12,"Degree rotation damaged camera basis");
    const auto rolled=drawing::rotated_camera(camera,0,0,90);
    near(dot(rolled.depth,camera.depth),1);near(dot(rolled.horizontal,camera.vertical),-1);near(dot(rolled.vertical,camera.horizontal),1);
    const auto quarter=drawing::rotated_camera(camera,90,0);
    const auto expected=drawing::projected_camera(camera,drawing::ProjectionDirection::Right,drawing::ProjectionMethod::ThirdAngle);
    require(std::abs(dot(quarter.depth,expected.depth)-1)<1e-12,"Degree rotation differs from existing quarter turn");
}
void verify_projected_lengths() {
    drawing::DrawingView view;view.id="projected-length";
    drawing::MeasurementGeometry geometry;
    geometry.points={{{"part","a","one"},{0,0,0}},{{"part","b","one"},{10,20,30}}};
    view.measurement_geometry=drawing::share_measurement_geometry(geometry);
    auto d=drawing::make_drawing_dimension(view.id);
    d.attachments={{drawing::DimensionAttachmentKind::Point,{"part","a","one"}},
                   {drawing::DimensionAttachmentKind::Point,{"part","b","one"}}};
    drawing::resize_dimension_segments(d);
    for(auto orientation:{drawing::ViewOrientation::Front,drawing::ViewOrientation::Top,drawing::ViewOrientation::Isometric})
        for(double roll:{0.,37.,90.})for(double scale:{.5,2.}) {
            view.camera=drawing::rotated_camera(drawing::standard_camera(orientation),17,-23,roll);view.scale=scale;
            const auto h=view.camera.horizontal,v=view.camera.vertical;
            const double x=10*h.x+20*h.y+30*h.z,y=10*v.x+20*v.y+30*v.z;
            for(auto direction:{drawing::DimensionDirection::Horizontal,drawing::DimensionDirection::Vertical,drawing::DimensionDirection::Automatic}) {
                d.direction=direction;auto result=drawing::evaluate_drawing_dimension(view,d);
                require(result.state==drawing::MeasurementState::Resolved,"Oblique projected length unresolved");
                near(result.presentations[0].value,direction==drawing::DimensionDirection::Horizontal?std::abs(x):direction==drawing::DimensionDirection::Vertical?std::abs(y):std::hypot(x,y));
                view.x+=20;view.y-=15;near(drawing::evaluate_drawing_dimension(view,d).presentations[0].value,result.presentations[0].value);
            }
        }
}
int main(){try{
    verify_sheet_attachment_intervals();
    {kernel::OcctKernel engine;const auto dir=fs::temp_directory_path()/("zima-sheet-drawing-"+document::PartDocument::create_default().document_id);fs::create_directory(dir);verify_sheet_box_drawing(engine,dir);fs::remove_all(dir);}
    verify_camera_adjacency();verify_shared_triangle_faces();verify_projected_lengths();verify_annotation_guides();verify_inherited_break_axes();kernel::OcctKernel kernel;const auto root=fs::canonical(fs::temp_directory_path());const auto dir=root/("zima-drawing-view-"+document::PartDocument::create_default().document_id);fs::create_directory(dir);verify_detail_dimensions(dir);verify_current_state_snapshots(kernel);verify_associative_assembly(kernel,dir);verify_projection_reuse(kernel,dir);verify_breaks(dir);verify(kernel,dir);verify_editing(kernel,dir);require(dir.parent_path()==root,"Unsafe cleanup");fs::remove_all(dir);std::cout<<"Drawing view snapshots, original references, parent-first regeneration, dimensions, native sources and deletion passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
