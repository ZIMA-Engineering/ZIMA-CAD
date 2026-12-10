#include "profile_solid_fixture.hpp"
#include <zima/workspace/derived_copy_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/drawing/model_annotations.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <iostream>
#include <cmath>
#include <chrono>

using namespace zima;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void near(double a,double b) {if(std::abs(a-b)>1e-7)throw std::runtime_error("Symmetry coordinate: "+std::to_string(a)+" != "+std::to_string(b));}
void near(kernel::Vec3 a,kernel::Vec3 b) {near(a.x,b.x);near(a.y,b.y);near(a.z,b.z);}
const drawing::ModelAnnotation& axis(const drawing::DrawingView& view,const std::string& owner) {
    const auto found=std::ranges::find_if(view.model_annotations,[&](const auto& item){return item.source.owner_id==owner&&item.source.semantic_id=="mirror:symmetry";});
    check(found!=view.model_annotations.end(),"Mirror symmetry annotation missing");return *found;
}
void projection_matrix() {
    const double q=std::sqrt(.5);
    for(const auto n:std::vector<kernel::Vec3>{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{q,q,0},{-q,-q,0}})
    for(double scale:{.25,1.,3.}) {
        drawing::ModelAnnotationSource source;source.document_id="part";source.instance_path="parent/first";
        source.envelope.valid=true;source.envelope.minimum={-20,-30,-10};source.envelope.maximum={40,50,15};
        source.symmetry_planes.push_back({{"mirror","mirror:symmetry",source.instance_path},{{3,7,11},n}});
        drawing::DrawingView view;view.camera={{1,0,0},{0,1,0},{0,0,1}};view.scale=scale;
        drawing::refresh_model_annotations(view,std::vector{source});
        const auto original=axis(view,"mirror");check(original.kind==drawing::ModelAnnotationKind::Axis&&!original.unresolved,"Mirror axis kind/status incorrect");
        check(original.source.document_id=="part"&&original.source.instance_path=="parent/first","Mirror axis lost occurrence identity");
        const auto geometry=drawing::axis_annotation_geometry(view,original);
        check(geometry.curves.size()==1&&geometry.curves.front().size()==2,"Symmetry plane did not project to one finite line");
        for(const auto p:geometry.curves.front())near(n.x*(p.x-3)+n.y*(p.y-7),0);
        check(std::hypot(geometry.curves[0][1].x-geometry.curves[0][0].x,geometry.curves[0][1].y-geometry.curves[0][0].y)>40,"Axis did not span its model envelope");
        const std::set kinds{drawing::ModelAnnotationKind::Axis};
        drawing::ShowEraseSession show(view);check(show.candidates(drawing::ShowEraseMode::Show,kinds)==std::vector{original.source},"Show/Erase did not offer symmetry axis");
        view.model_annotations=show.preview(drawing::ShowEraseMode::Show,drawing::ShowEraseSelection::KeepSelected,kinds,{original.source});
        view.model_annotations.front().paper_handles={{"arrow_first",{4,5}}};
        const auto saved=drawing::deserialize_model_annotations(drawing::serialize_model_annotations(view.model_annotations));
        check(saved==view.model_annotations,"Existing Axis persistence lost symmetry state");
        source.symmetry_planes.front().plane.point={9,13,17};
        drawing::refresh_model_annotations(view,std::vector{source});
        check(axis(view,"mirror").visible&&axis(view,"mirror").paper_handles==saved.front().paper_handles,"Source refresh lost axis presentation");
        const auto updated=axis(view,"mirror");
        // Face-on and oblique views cannot manufacture a symmetry line.
        for(const auto d:std::vector<kernel::Vec3>{n,kernel::dimension_unit(kernel::dimension_add(n,{0,0,1}))}) {
            view.camera.depth=d;view.camera.horizontal=kernel::dimension_unit(kernel::dimension_cross({0,0,1},d));
            view.camera.vertical=kernel::dimension_cross(d,view.camera.horizontal);
            drawing::refresh_model_annotations(view,std::vector{source});
            check(axis(view,"mirror").unresolved&&axis(view,"mirror").visible,"Ineligible view lost remembered visibility");
            check(drawing::show_erase_candidates(view.model_annotations,drawing::ShowEraseMode::Erase,kinds).empty(),"Oblique plane offered a false symmetry axis");
        }
        view.camera={{1,0,0},{0,1,0},{0,0,1}};drawing::refresh_model_annotations(view,std::vector{source});
        check(axis(view,"mirror")==updated,"Returning edge-on did not recover the same axis");
        auto other=source;other.instance_path="parent/second";other.symmetry_planes.front().reference.instance_path=other.instance_path;
        drawing::refresh_model_annotations(view,std::vector{other});
        check(view.model_annotations.size()==2&&view.model_annotations.front().unresolved&&!view.model_annotations.back().visible,"Missing occurrence silently rebound the axis");
        drawing::DrawingView threshold;threshold.camera={{1,0,0},{0,1,0},{0,0,1}};
        source.symmetry_planes.front().plane.normal=kernel::dimension_add(n,{0,0,5e-9});
        drawing::refresh_model_annotations(threshold,std::vector{source});check(threshold.model_annotations.size()==1,"Angular tolerance rejected edge-on plane");
        source.symmetry_planes.front().plane.normal=kernel::dimension_add(n,{0,0,2e-8});
        drawing::refresh_model_annotations(threshold,std::vector{source});check(threshold.model_annotations.front().unresolved,"Angular tolerance admitted oblique plane");
    }
}
void source_matrix(const std::filesystem::path& directory,bool whole_body) {
    kernel::OcctKernel kernel;workspace::Workspace live;
    auto part=document::PartDocument::create_default();auto stock=test::rectangular_feature(part,{12,16,8});
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Mirror stock");graph.insert({document::PartHistoryKind::Feature,stock.id});
    auto placed=*graph.find(body);placed.scope.placement.x=7;placed.scope.placement.z=11;
    placed.scope.placement.rotation_y=placed.scope.placement.absolute_rotation_y=90;graph.update_body(placed);
    if(whole_body)graph.activate({});part.history={stock};part.set_body_history(graph);part.resolve_constructions();
    const auto path=directory/(whole_body?"body.prtz":"feature.prtz");const auto id=part.document_id;
    live.add_part(part,kernel.evaluate_history(part.kernel_operations()),path);live.activate(id);
    auto edit=workspace::prepare_derived_copy_edit(live,id);auto value=edit.initial;
    value.parameters.source_ids={whole_body?body:stock.id};value.placement.z=30;
    check(workspace::commit_derived_copy(live,kernel,edit,value),"Mirror fixture did not commit");
    const auto owner=value.id;auto* state=live.open_part(id);
    const auto verify=[&](double height) {
        const auto count=kernel::body_calculation_count.load(),revision=state->session.revision();
        const auto sources=workspace::drawing_annotation_sources(&live,id,path);
        check(sources.size()==1&&sources.front().symmetry_planes.size()==1,"Source did not expose one exact mirror plane");
        const auto& mirror=sources.front().symmetry_planes.front();check(mirror.reference.owner_id==owner,"Source assigned symmetry to copied stock");
        // The source plane may choose any point on the plane. Its normal and
        // signed distance, rather than an arbitrary tangential origin, define it.
        near(whole_body?mirror.plane.point.z:mirror.plane.point.x,whole_body?height:7+height);
        near(mirror.plane.normal,whole_body?kernel::Vec3{0,0,1}:kernel::Vec3{1,0,0});
        check(kernel::body_calculation_count.load()==count&&state->session.revision()==revision,"Annotation query calculated or edited the Part");
        return sources;
    };
    verify(30);edit=workspace::prepare_derived_copy_edit(live,id,owner);value=edit.initial;value.placement.z=45;
    check(workspace::commit_derived_copy(live,kernel,edit,value),"Mirror edit did not commit");verify(45);
    check(state->session.undo(),"Mirror Undo failed");verify(30);check(state->session.redo(),"Mirror Redo failed");const auto expected=verify(45);
    state->session.document().save(path,state->session.calculated_boundaries());
    const auto reopened=workspace::drawing_annotation_sources(nullptr,id,path);
    check(reopened.front().symmetry_planes.size()==1,"Native reopening lost Mirror source");
    near(reopened.front().symmetry_planes.front().plane.point,expected.front().symmetry_planes.front().plane.point);
    // Repeated, rotated occurrences retain both the plane and its exact path.
    auto assembly=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        assembly::PartOccurrence component;component.occurrence_id="occurrence-"+std::to_string(i);component.name=component.occurrence_id;
        component.source_document_id=id;component.source_path=path;component.calculated_source=state->session.calculated_boundaries().back();
        component.placement.x=100*i;component.placement.rotation_z=90;assembly.components.push_back(std::move(component));
    }
    assembly.synchronize_history();const auto assembly_id=assembly.document_id;live.add_assembly(assembly,directory/"assembly.asmz");
    const auto count=kernel::body_calculation_count.load();const auto repeated=workspace::drawing_annotation_sources(&live,assembly_id,directory/"assembly.asmz");
    std::set<std::string> paths;
    for(const auto& source:repeated)for(const auto& mirror:source.symmetry_planes) {
        check(source.document_id==id&&mirror.reference.owner_id==owner,"Occurrence lost its actual source owner");
        check(paths.insert(source.instance_path).second,"Repeated Mirror occurrence collapsed");
        near(mirror.plane.normal,whole_body?kernel::Vec3{0,0,1}:kernel::Vec3{0,1,0});
        near(whole_body?mirror.plane.point.z:mirror.plane.point.y,whole_body?45:52);
    }
    check(paths.size()==2&&kernel::body_calculation_count.load()==count,"Occurrence annotation query recalculated or lost sources");
    // An Assembly-owned Mirror has its own identity, independent of the Part
    // Mirror instances carried by its source and result components.
    live.activate(assembly_id);auto assembly_edit=workspace::prepare_derived_copy_edit(live,assembly_id);
    auto assembly_value=assembly_edit.initial;assembly_value.parameters.source_ids={"occurrence-0"};
    assembly_value.parameters.reference.semantic_key="origin:plane:xz";assembly_value.placement.y=25;
    check(workspace::commit_derived_copy(live,kernel,assembly_edit,assembly_value),"Assembly Mirror fixture did not commit");
    const auto assembly_sources=workspace::drawing_annotation_sources(&live,assembly_id,directory/"assembly.asmz");
    const auto& own=assembly_sources.back();check(own.document_id==assembly_id&&own.symmetry_planes.size()==1,"Assembly did not own its Mirror annotation");
    check(own.symmetry_planes.front().reference.owner_id==assembly_value.id&&own.instance_path.empty(),"Assembly Mirror identity is not local to its owner");
    near(own.symmetry_planes.front().plane.normal,{0,1,0});near(own.symmetry_planes.front().plane.point.y,25);
    check(assembly_sources.size()==4,"Assembly Mirror lost copied Part annotations");
    auto top=assembly::AssemblyDocument::create_default();assembly::PartOccurrence nested;
    nested.occurrence_id="nested";nested.source_document_id=assembly_id;nested.source_kind=assembly::ComponentSourceKind::Assembly;
    nested.source_path=directory/"assembly.asmz";nested.placement.x=200;nested.placement.rotation_z=90;top.components.push_back(nested);top.synchronize_history();
    live.add_assembly(top,directory/"top.asmz");const auto before=kernel::body_calculation_count.load();
    const auto deep=workspace::drawing_annotation_sources(&live,top.document_id,directory/"top.asmz");
    const auto owner_packet=std::ranges::find(deep,assembly_id,&drawing::ModelAnnotationSource::document_id);
    check(owner_packet!=deep.end()&&owner_packet->symmetry_planes.size()==1&&owner_packet->instance_path==assembly::InstancePath{}.child("nested").encoded(),"Nested Assembly Mirror lost its occurrence path");
    const auto& nested_plane=owner_packet->symmetry_planes.front();near(nested_plane.plane.normal,{-1,0,0});near(nested_plane.plane.point.x,175);
    check(nested_plane.reference.instance_path==owner_packet->instance_path&&kernel::body_calculation_count.load()==before,"Nested Mirror identity/query calculation changed");
    state=live.open_part(id); // Adding documents can reallocate Workspace storage.
    // Removing eligibility leaves an unresolved annotation; it cannot silently
    // rebind to another repeated occurrence or retain a usable false axis.
    auto changed=state->session.document();
    if(whole_body) {auto graph=changed.body_history;auto body=*graph.find(owner);body.derived_copy->reference_valid=false;graph.update_body(body);changed.set_body_history(graph);}
    else changed.find_container(owner)->derived_copy.reference_valid=false;
    state->session.commit(changed,state->session.calculated_boundaries());
    const auto missing=workspace::drawing_annotation_sources(&live,id,path);check(missing.front().symmetry_planes.empty(),"Unresolved Mirror offered a usable axis");
    check(state->session.undo(),"Mirror reference state Undo failed");verify(45);
    changed=state->session.document();
    if(whole_body) {auto graph=changed.body_history;auto body=*graph.find(owner);body.visible=false;graph.update_body(body);changed.set_body_history(graph);}
    else changed.find_container(owner)->suppressed=true;
    state->session.commit(changed,state->session.calculated_boundaries());
    const auto hidden=workspace::drawing_annotation_sources(&live,id,path);check(hidden.front().symmetry_planes.empty(),"Suppressed/hidden Mirror offered an axis");
    check(state->session.undo(),"Mirror suppression Undo failed");verify(45);
    std::vector<double> timings;drawing::DrawingView measured;
    measured.camera=whole_body?drawing::ProjectionCamera{{1,0,0},{0,0,1},{0,-1,0}}:drawing::ProjectionCamera{{1,0,0},{0,1,0},{0,0,1}};
    const auto calculations=kernel::body_calculation_count.load();
    for(int i=0;i<10;++i) {
        const auto start=std::chrono::steady_clock::now();
        const auto packet=workspace::drawing_annotation_sources(&live,id,path);
        drawing::refresh_model_annotations(measured,packet);
        timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        check(!axis(measured,owner).unresolved,"Timed query lost Mirror axis");
    }
    std::ranges::sort(timings);check(kernel::body_calculation_count.load()==calculations,"Repeated annotation preparation calculated solids");
    std::cout<<(whole_body?"Whole-Body":"In-Body")<<" annotation source + projection ms (10 samples): min="<<timings.front()<<", median="<<timings[5]<<", max="<<timings.back()<<'\n';
}
}
int main() {try {
    const auto directory=std::filesystem::temp_directory_path()/("zima-mirror-annotations-"+document::PartDocument::create_default().document_id);
    std::filesystem::create_directory(directory);
    projection_matrix();source_matrix(directory,false);source_matrix(directory,true);
    std::cout<<"Mirror annotation equations, angular eligibility, occurrences, body frames, source edits, native reopening and Undo/Redo passed\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
