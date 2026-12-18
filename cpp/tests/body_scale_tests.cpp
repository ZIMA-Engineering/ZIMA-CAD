#include "profile_solid_fixture.hpp"
#include <zima/workspace/body_scale_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/scale_geometry.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <zima/interchange/step_model.hpp>
#include <zima/document/body_properties.hpp>
#include <zima/workspace/component_operations.hpp>
#include <iostream>
#include <limits>
#include <source_location>

using namespace zima;
static void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
static void near(double value,double expected,
    std::source_location source=std::source_location::current()){
    if(std::abs(value-expected)>=1e-7)
        throw std::runtime_error("Incorrect scaled measure at line "+
            std::to_string(source.line())+": expected "+
            std::to_string(expected)+", got "+std::to_string(value));
}
template<class F>static void rejects(F action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}require(failed,"Invalid scale accepted");}
static void verify_derived_reference_database(const kernel::OcctKernel& kernel,bool mirror) {
    auto part=document::PartDocument::create_default();auto feature=test::rectangular_feature(part,{10,8,6});part.history={feature};
    document::BodyHistoryGraph graph;const auto source=graph.create_body("Source");
    graph.insert({document::PartHistoryKind::Feature,feature.id});graph.activate({});
    document::BodyHistory derived;derived.scope.id="derived-body";derived.name="Derived";
    if(mirror) {
        derived.derived_copy=document::DerivedCopyParameters{{source},{{},derived.scope.id+":origin","origin:plane:yz"}};
        static_cast<void>(graph.create_derived_copy(derived));
    } else {
        derived.scale=document::BodyScale{source,2,{}};static_cast<void>(graph.create_scale(derived));
    }
    auto suppressed=*graph.find(source);suppressed.suppressed=true;graph.update_body(suppressed);part.set_body_history(graph);
    const auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
    const auto parent_directory=std::filesystem::canonical(std::filesystem::temp_directory_path());
    const auto directory=parent_directory/("zima-derived-reference-"+part.document_id);
    std::filesystem::create_directory(directory);const auto part_path=directory/"source.prtz";
    part.save(part_path,calculated);
    std::vector<kernel::BodyResult> restored;
    const auto reopened=document::PartDocument::load(part_path,&restored);
    require(reopened.body_history.find(source)->suppressed,"Derived reference test lost source suppression");
    const auto& original=restored.back().body_outputs.at(source)->mesh.original_references;
    const auto& references=restored.back().body_outputs.at(derived.scope.id)->mesh.original_references;
    require(!references.points.empty()&&!references.edges.empty()&&!references.triangle_references.empty(),"Derived Body lost its original reference database");
    std::string face_key;
    for(const auto& face:references.triangle_references)if(face.surface) {
        const auto parent=mirror?kernel::mirror_parent_reference(face.semantic_key):kernel::scale_parent_reference(face.semantic_key);
        require(face.owner_id==derived.scope.id&&parent.has_value(),"Derived face reused the source identity");
        const auto found=std::ranges::find_if(original.triangle_references,[&](const auto& ref){return ref.owner_id==parent->owner_id&&ref.semantic_key==parent->semantic_key;});
        require(found!=original.triangle_references.end()&&found->surface,"Derived face lost its persisted source parent");
        const auto point=mirror?kernel::mirrored_point(found->surface->origin,{{},{1,0,0}}):kernel::scaled_body_point(found->surface->origin,2,{});
        near(face.surface->origin.x,point.x);near(face.surface->origin.y,point.y);near(face.surface->origin.z,point.z);
        const auto axis=mirror?kernel::mirrored_vector(found->surface->axis,{{},{1,0,0}}):found->surface->axis;
        require(face.surface->axis==axis&&face.surface->reversed==found->surface->reversed,"Derived face lost its oriented side");
        if(face_key.empty())face_key=face.semantic_key;
    }
    require(!face_key.empty(),"Derived Body has no persisted plane for mating");
    auto model=assembly::AssemblyDocument::create_default();
    auto target=assembly::AssemblyDocument::create_part_occurrence("Target",reopened.document_id,part_path,restored.back());
    auto moving=assembly::AssemblyDocument::create_part_occurrence("Moving",reopened.document_id,part_path,restored.back());
    target.grounded=true;target.placement={37,13,-5};moving.grounded=false;
    const auto reference=[&](const std::string& occurrence){return assembly::MateReference{assembly::MateReferenceKind::Face,
        assembly::InstancePath{}.child(occurrence),derived.scope.id,face_key};};
    moving.placement_references.push_back({assembly::MateKind::PlaneCoincident,reference(moving.occurrence_id),reference(target.occurrence_id)});
    model.components={target,moving};
    for(bool flip:{false,true})for(double offset:{0.0,-0.0}) {
        auto trial=model;auto& row=trial.components.back().placement_references.front();row.flip=flip;row.offset=offset;
        trial.calculate_placement_references();
        require(trial.resolve_plane(row.component_reference).status==assembly::MateStatus::Valid&&
            trial.resolve_plane(row.target_reference).status==assembly::MateStatus::Valid,"Assembly cannot resolve a derived Body plane before save");
        const auto assembly_path=directory/"assembly.asmz";trial.save(assembly_path);trial=assembly::AssemblyDocument::load(assembly_path);
        const auto& persisted=trial.components.back().placement_references.front();
        require(persisted.flip==flip&&std::signbit(persisted.offset)==std::signbit(offset),"Derived face mating lost its side choice");
        const auto a=trial.resolve_plane(persisted.component_reference),b=trial.resolve_plane(persisted.target_reference);
        require(a.status==assembly::MateStatus::Valid&&b.status==assembly::MateStatus::Valid,"Assembly cannot resolve a derived Body plane after reopen");
        const auto n=b.plane.normal,p=a.plane.normal;
        near(p.x*n.x+p.y*n.y+p.z*n.z,flip?-1:1);
        near((a.plane.point.x-b.plane.point.x)*n.x+(a.plane.point.y-b.plane.point.y)*n.y+(a.plane.point.z-b.plane.point.z)*n.z,0);
    }
    require(std::filesystem::canonical(directory).parent_path()==parent_directory,"Unexpected derived reference test directory");
    std::filesystem::remove_all(directory);
}
static void verify_editable_body_copy(const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto block=test::rectangular_feature(part,{10,8,6});
    auto cut=test::rectangular_feature(part,{2,2,20});
    cut.combine_mode=document::CombineMode::Subtract;
    part.history={block,cut};
    document::BodyHistoryGraph graph;
    const auto source=graph.create_body("Original");
    graph.insert({document::PartHistoryKind::Feature,block.id});
    auto placed=*graph.find(source);placed.scope.placement.x=35;placed.scope.placement.rotation_z=90;
    graph.update_body(placed);
    const auto copy=graph.create_body("Editable copy");
    auto definition=*graph.find(copy);definition.copy_source_id=source;graph.update_body(definition);
    require(graph.find(copy)->scope.translation()==graph.find(source)->scope.translation()&&
        graph.find(copy)->scope.rotation_degrees()==graph.find(source)->scope.rotation_degrees(),"Copy lost its source frame");
    graph.insert({document::PartHistoryKind::Feature,cut.id});
    rejects([&]{graph.move_step(copy,0);});rejects([&]{graph.erase_step(source);});
    part.set_body_history(graph);
    const auto check=[&](const auto& result,double depth,double x){
        require(result.calculation_errors.empty(),"Copy or local feature failed");
        const auto measure=[&](const auto& value,double expected) {
            auto body=value;kernel.ensure_body_properties(body);near(body.volume,expected);
            require(body.volume_integrals.has_value(),"Body Copy centroid missing");
            near(body.volume_integrals->centroid.x,x);
        };
        measure(result.body_outputs.at(source).get(),80*depth);
        measure(result.body_outputs.at(copy).get(),76*depth);
        require(result.body_boundaries.at(copy).size()==2,"Copy did not retain both base and local feature");
        const auto& mesh=result.body_outputs.at(copy)->mesh;
        require(std::ranges::any_of(mesh.triangle_references,[&](const auto& face){return face.owner_id==copy;})&&
            std::ranges::none_of(mesh.triangle_references,[&](const auto& face){return face.owner_id==block.id;}),
            "Copied faces alias their source");
    };
    auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
    check(cache.back(),6,35);
    const auto path=std::filesystem::temp_directory_path()/("zima-editable-copy-"+part.document_id+".prtz");
    part.save(path,cache);
    std::vector<kernel::BodyResult> restored;
    auto reopened=document::PartDocument::load(path,&restored);
    require(reopened.body_history.find(copy)->copy_source_id==source&&reopened.body_history.active_body_id()==copy,
        "Native reopen lost editable Body Copy");
    check(restored.back(),6,35);
    reopened.find_container(block.id)->extrusion.length_forward=4;
    auto moved=*reopened.body_history.find(source);
    moved.scope.placement.x=-17;moved.scope.placement.rotation_z=45;
    reopened.body_history.update_body(moved);
    auto changed=workspace::calculate_part_with_resolved_references(kernel,reopened,&restored);
    check(changed.back(),8,-17);
    kernel::OcctKernel fresh;
    const auto rebuilt=workspace::calculate_part_with_resolved_references(fresh,reopened);
    check(rebuilt.back(),8,-17);
    std::filesystem::remove(path);
}
int main(){try{
    for(const std::string key:{"axis:point:start","axis:point:end","axis:start","axis:end",
            "profile:path-point:start:from:axis:profile:1","profile:path-point:end:from:axis:profile:1",
            "sweep:path-point:start:from:path","sweep:path-point:end:from:path",
            "helical:axis-point:start:from:axis","helical:axis-point:end:from:axis"}) {
        kernel::ViewerMesh initial;
        initial.points.push_back({{2,3,4},{"source",key,{}}});initial.points.back().display_owner_id="source";
        initial.axes.push_back({{2,3,4},{0,0,1},12,{"source",kernel::axis_endpoint_parent_key(key),{}}});
        initial.original_references.points=initial.points;initial.original_references.axes=initial.axes;
        for(int operation=0;operation<6;++operation) {
            kernel::PatternRequest pattern;pattern.linear[0].count=2;pattern.linear[0].spacing=20;
            const kernel::MirrorPlane plane{{10,0,0},{1,0,0}};
            auto copied=operation==0?kernel::scaled_body_mesh(initial,2,{3,-7,11},"copy"):
                operation==1?kernel::mirrored_viewer_mesh(initial,plane,"copy"):
                kernel::pattern_copy_mesh(initial,pattern,1,"copy");
            auto expected=operation==0?kernel::scaled_body_point(initial.points.front().position,2,{3,-7,11}):
                operation==1?kernel::mirrored_point(initial.points.front().position,plane):
                kernel::pattern_point(initial.points.front().position,pattern,1);
            if(operation==3||operation==4) {copied=kernel::scaled_body_mesh(copied,.5,{},"scaled");expected=kernel::scaled_body_point(expected,.5,{});}
            if(operation==4) {copied=kernel::mirrored_viewer_mesh(copied,plane,"nested");expected=kernel::mirrored_point(expected,plane);}
            if(operation==5) {copied=kernel::pattern_copy_mesh(copied,pattern,1,"nested");expected=kernel::pattern_point(expected,pattern,1);}
            for(const auto original:{false,true}) {
                const auto& points=original?copied.original_references.points:copied.points;
                const auto& axes=original?copied.original_references.axes:copied.axes;
                require(points.front().position==expected,"Copied axis endpoint has a different transformed position");
                require(points.front().display_owner_id==axes.front().reference.owner_id,"Copied endpoint kept source display ownership");
                require(kernel::axis_endpoint_parent_key(points.front().reference.semantic_key)==axes.front().reference.semantic_key,
                    "Copied endpoint no longer identifies its transformed Axis");
                std::string storage;require(kernel::construction_source_key(points.front().reference.semantic_key,storage)==key,
                    "Nested copied endpoint lost its presentation type");
                near(axes.front().display_length,12*(operation==0?2.:operation==3||operation==4?.5:1.));
            }
            kernel::BodyResult packet;packet.mesh=copied;
            const auto reopened=document::load_body_result(document::serialize_body_result(packet));
            require(reopened.mesh.points.front().position==copied.points.front().position&&
                reopened.mesh.points.front().reference==copied.points.front().reference&&
                reopened.mesh.points.front().display_owner_id==copied.points.front().display_owner_id&&
                reopened.mesh.axes.front().point==copied.axes.front().point&&
                reopened.mesh.axes.front().direction==copied.axes.front().direction&&
                reopened.mesh.axes.front().display_length==copied.axes.front().display_length&&
                reopened.mesh.axes.front().reference==copied.axes.front().reference,
                "Copied axis/endpoint persistence changed identity or position");
        }
    }
    kernel::OcctKernel kernel;
    verify_editable_body_copy(kernel);
    verify_derived_reference_database(kernel,true);verify_derived_reference_database(kernel,false);
    const auto source=kernel.evaluate_history({{"box",test::ProfilePrism{10,10,10}}}).back();
    for(double factor:{0.5,1.,2.}) {
        const kernel::Vec3 center{3,-7,11};
        const auto scaled=kernel.scale_body(source,factor,center,"scale");
        near(scaled.volume,source.volume*std::pow(factor,3));near(scaled.surface_area,source.surface_area*factor*factor);
        near(kernel.compound_bodies({{scaled}}).volume,scaled.volume);
        require(scaled.mesh.vertices.size()==source.mesh.vertices.size()&&scaled.mesh.triangles==source.mesh.triangles,"Scale changed tessellation winding");
        for(std::size_t i=0;i<source.mesh.vertices.size();++i)
            require(scaled.mesh.vertices[i]==kernel::scaled_body_point(source.mesh.vertices[i],factor,center),"Viewer scale differs from solid scale");
        for(std::size_t i=0;i<source.mesh.triangle_references.size();++i) {
            const auto& original=source.mesh.triangle_references[i];const auto& result=scaled.mesh.triangle_references[i];
            require(original.sheet_role==result.sheet_role,"Scale changed the material side");
            if(original.surface)require(result.surface&&result.surface->axis==original.surface->axis&&
                result.surface->radial==original.surface->radial&&result.surface->reversed==original.surface->reversed,
                "Scale changed the oriented surface side");
        }
        require(scaled.volume_integrals&&source.volume_integrals,"Missing exact mass properties");
        for(int i=0;i<9;++i)near(scaled.volume_integrals->inertia[i],source.volume_integrals->inertia[i]*std::pow(factor,5));
        for(const auto& ref:scaled.mesh.original_references.triangle_references)if(ref.valid()) {
            const auto parent=kernel::scale_parent_reference(ref.semantic_key);
            require(ref.owner_id=="scale"&&parent&&parent->owner_id=="box","Scale lost topology ancestry");
        }
        const auto restored=document::load_body_result(document::serialize_body_result(scaled));
        near(restored.volume,scaled.volume);
        require(restored.mesh.vertices==scaled.mesh.vertices,"Scale viewer persistence changed");
    }
    for(double factor:{0.,-1.,std::numeric_limits<double>::infinity()})rejects([&]{kernel.scale_body(source,factor,{},"invalid");});
    workspace::Workspace live;auto part=document::PartDocument::create_default();
    auto feature=test::rectangular_feature(part,{10,10,10});part.history={feature};
    document::BodyHistoryGraph graph;const auto input=graph.create_body("Source");
    graph.insert({document::PartHistoryKind::Feature,feature.id});graph.set_history_cursor(input,0);
    graph.activate({});part.set_body_history(graph);
    const auto id=part.document_id;live.add_part(part,workspace::calculate_part_with_resolved_references(kernel,part));
    auto edit=workspace::prepare_body_scale_edit(live.open_part(id)->session.document());
    document::BodyHistory body;body.scope.id=edit.object_id;body.name="Scaled";body.scale=document::BodyScale{input,2,{}};
    require(workspace::commit_body_scale(live,kernel,edit,body),"Scale did not commit");
    const auto result_volume=[&](const std::string& owner){
        auto result=live.open_part(owner)->session.calculated_boundaries().back();
        kernel.ensure_body_properties(result);return result.volume;
    };
    near(result_volume(id),9000);
    auto current=live.open_part(id)->session.document().body_history;
    require(current.find(body.scope.id)->entries.empty(),"Scale contains feature history");
    rejects([&]{current.activate(body.scope.id);});rejects([&]{current.move_body(body.scope.id,0);});
    rejects([&]{current.move_body(input,1);});rejects([&]{current.erase_step(input);});
    require(workspace::set_part_body_suppressed(live,kernel,id,input,true),"Source was not suppressed");near(result_volume(id),8000);
    {
        const auto* state=live.open_part(id);
        const auto exported=interchange::step_product(state->session.document(),state->session.calculated_boundaries());
        require(exported.children.size()==1&&exported.children.front().definition_id==body.scope.id,"STEP includes suppressed source");
        document::BodyProperties record;record.after_object_id=body.scope.id;
        auto measured_document=state->session.document();
        workspace::PartCalculationPolicy analysis;analysis.refresh_physical_properties=true;
        const auto measured=workspace::calculate_part_with_resolved_references(
            kernel,measured_document,&state->session.calculated_boundaries(),analysis);
        near(document::evaluate_body_properties(measured_document,measured,record).volume,8000);
    }
    live.open_part(id)->session.undo();near(result_volume(id),9000);
    live.open_part(id)->session.redo();near(result_volume(id),8000);
    edit=workspace::prepare_body_scale_edit(live.open_part(id)->session.document(),body.scope.id);
    require(!workspace::commit_body_scale(live,kernel,edit,body),"Unchanged Scale recalculated");
    body.scale->factor=1.5;require(workspace::commit_body_scale(live,kernel,edit,body),"Scale edit failed");near(result_volume(id),3375);
    {
        auto* state=live.open_part(id);auto next=state->session.document();
        next.find_container(feature.id)->extrusion.length_forward=10;
        auto calculated=workspace::calculate_part_with_resolved_references(kernel,next,&state->session.calculated_boundaries());
        state->session.commit(std::move(next),std::move(calculated));near(result_volume(id),6750);
        state->session.undo();near(result_volume(id),3375);
    }
    auto packet=live.open_part(id)->session.document().serialized(live.open_part(id)->session.calculated_boundaries());
    std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::from_serialized(packet,&cache);
    require(reopened.body_history==live.open_part(id)->session.document().body_history,"Scale/source suppression lost on reopen");
    auto reopened_result=cache.back();kernel.ensure_body_properties(reopened_result);near(reopened_result.volume,3375);
    document::FamilyTable table;table.columns={"Source","Scaled"};
    table.bindings["Source"]={"body",input,{}};table.bindings["Scaled"]={"body",body.scope.id,{}};
    table.instances={{"Original",{{"Source","yes"},{"Scaled","no"}}},{"Enlarged",{{"Source","no"},{"Scaled","yes"}}},{"Empty",{{"Source","no"},{"Scaled","no"}}}};
    static_cast<void>(workspace::set_family_table(live,id,table));
    const auto original=workspace::open_family_instance(live,kernel,id,"Original",false);
    const auto enlarged=workspace::open_family_instance(live,kernel,id,"Enlarged",false);
    const auto empty=workspace::open_family_instance(live,kernel,id,"Empty",false);
    near(result_volume(original),1000);near(result_volume(enlarged),3375);near(result_volume(empty),0);
    require(!live.open_part(enlarged)->session.document().find_container(feature.id)->suppressed,"Family Body presence suppressed source features");
    auto assembly=assembly::AssemblyDocument::create_default();const auto assembly_id=assembly.document_id;
    live.add_assembly(std::move(assembly));live.display_top_level(assembly_id);live.activate(assembly_id);
    const auto occurrence=workspace::insert_component(live,assembly_id,enlarged);
    auto occurrence_result=live.open_assembly(assembly_id)->session.document().find_occurrence(occurrence)->calculated_source.get();
    kernel.ensure_body_properties(occurrence_result);near(occurrence_result.volume,3375);
    std::cout<<"Body scale geometry, ancestry, suppression, family presence, no-op, Undo/Redo and persistence passed\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
