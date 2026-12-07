#include "assembly_profile_test_support.hpp"
#include <zima/workspace/external_placement_references.hpp>
#include <zima/workspace/reference_sources.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/workspace/fem_condition_operations.hpp>
#include <zima/workspace/render_operations.hpp>
#include <zima/workspace/cam_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/placement_reference_visit.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/assembly/reference_instance_index.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <iostream>

using namespace assembly_profile_test;
namespace {
assembly::InstancePath path(std::initializer_list<std::string> ids) {return {std::vector<std::string>(ids)};}
void analysis_frames(Fixture& f,const document::ConstructionReference& reference,double expected_y) {
    const auto id=f.live.active_document_id();
    const auto original=f.live.open_part(id)->session.document();
    const auto material=original.body_history.active_body_id();
    const auto calculations=kernel::body_calculation_count.load();
    for(unsigned kind=0;kind<3;++kind) {
        const auto& doc=f.live.open_part(id)->session.document();
        auto edit=kind==0?workspace::prepare_fem_edit(doc):kind==1?workspace::prepare_render_edit(doc):workspace::prepare_cam_edit(doc);
        document::BodyHistory body;body.scope.id=edit.object_id;body.name="Reference analysis";
        const auto body_id=body.scope.id;
        const auto commit=[&](auto value) {
            if(kind==0)return workspace::commit_fem(f.live,edit,std::move(value));
            if(kind==1)return workspace::commit_render(f.live,edit,std::move(value));
            return workspace::commit_cam(f.live,edit,std::move(value));
        };
        if(kind==0)body.fem=document::FemDefinition{material};
        else if(kind==1)body.render=document::RenderDefinition{{material},false};
        else {
            body.cam.emplace();body.cam->stock_id=material;body.cam->target_id=material;
            body.cam->machine.id="mill";body.cam->machine.name="Mill";
        }
        require(commit(body),"Analysis Body was not created");
        const auto& created=f.live.open_part(id)->session.document();
        edit=kind==0?workspace::prepare_fem_edit(created,body_id):kind==1?workspace::prepare_render_edit(created,body_id):workspace::prepare_cam_edit(created,body_id);
        if(kind==0) {
            document::FemCondition condition;condition.id="external-measurement";condition.name="Reference point";
            condition.kind=document::FemConditionKind::MeasurementPoint;condition.placement.references={reference};
            require(workspace::commit_fem_condition(f.live,edit,condition),"External FEM placement failed");
        }else if(kind==1) {
            document::RenderObject camera;camera.id="external-camera";camera.name="Reference camera";
            camera.placement.references={reference};
            require(workspace::commit_render_object(f.live,edit,camera),"External Render placement failed");
        }else {
            body=*created.body_history.find(body_id);body.cam->work_frame.references={reference};
            require(commit(body),"External CAM placement failed");
        }
        const auto inspect=[&](const document::PartDocument& part) {
            const auto* value=part.body_history.find(body_id);require(value,"Bound analysis Body disappeared");
            const auto& placement=kind==0?value->fem->conditions.front().placement:kind==1?value->render->objects.front().placement:value->cam->work_frame;
            require(placement.reference_valid&&placement.references.front()==reference,"Analysis lost its exact source binding");
            near(placement.x,0);near(placement.y,expected_y);near(placement.z,0);
        };
        inspect(f.live.open_part(id)->session.document());
        const auto saved=document::PartDocument::from_serialized(f.live.open_part(id)->session.document().serialized());inspect(saved);
        require(workspace::step_part_document_history(f.live,id,false)&&workspace::step_part_document_history(f.live,id,true),"Analysis binding Undo/Redo failed");
        inspect(f.live.open_part(id)->session.document());
        require(workspace::step_part_document_history(f.live,id,false)&&workspace::step_part_document_history(f.live,id,false),"Analysis fixture rollback failed");
        require(f.live.open_part(id)->session.document().serialized()==original.serialized(),"Analysis rollback changed the original Part");
    }
    require(kernel::body_calculation_count.load()==calculations,"Analysis placement calculated material");
}
void verify_body_frame_binding(Fixture& f,const document::ConstructionReference& reference,double expected_y) {
    const auto id=f.live.active_document_id(),top=f.live.displayed_document_id();
    const auto original=f.live.open_part(id)->session.document().serialized();
    const auto dependencies=f.live.open_assembly(top)->session.document().dependencies;
    const auto edit=workspace::prepare_body_edit(f.live.open_part(id)->session.document(),{},"External Body");
    auto value=*edit.pending.find(edit.object_id);value.scope.placement.references={reference};
    require(workspace::commit_body_edit(f.live,f.kernel,edit,value,true),"External Body placement was not committed");
    const auto inspect=[&] {
        const auto* body=f.live.open_part(id)->session.document().body_history.find(edit.object_id);
        require(body&&body->scope.placement.reference_valid&&body->scope.placement.references.front()==reference,"External Body lost its binding");
        near(body->scope.placement.x,0);near(body->scope.placement.y,expected_y);near(body->scope.placement.z,0);
        require(f.live.open_assembly(top)->session.document().dependencies!=dependencies,"Body placement omitted the Assembly dependency");
    };
    inspect();
    require(workspace::step_part_document_history(f.live,id,false)&&workspace::step_part_document_history(f.live,id,true),"Body binding Undo/Redo failed");inspect();
    require(workspace::step_part_document_history(f.live,id,false)&&f.live.open_part(id)->session.document().serialized()==original&&
        f.live.open_assembly(top)->session.document().dependencies==dependencies,"Body binding rollback changed source state or dependencies");
}
void verify(const kernel::OcctKernel& kernel,const fs::path& directory,bool nested,bool body_frame) {
    Fixture f(kernel,directory,std::string(nested?"nested":"flat")+(body_frame?"-body":"-identity"));
    const auto source_file=f.live.open_part(f.source)->path;
    const auto original_source_file=directory/(source_file.stem().string()+"-original.prtz");
    fs::copy_file(source_file,original_source_file);
    // This source curve is deliberately unsaved: the open Part must win over
    // its older native file, including its exact source poles.
    f.live.activate(f.source);
    f.live.display_top_level(f.source);
    const std::string curve=f.run("construction.create",{{"kind","curve3d"},{"curve_type","polyline"},{"name","Live source route"},
        {"points",Json::array({{{"values",{{"x",0},{"y",0},{"z",0}}}},
            {{"values",{{"x",20},{"y",0},{"z",0}}}}})}}).at("construction");
    f.run("new",{{"type","part"},{"name",std::string(nested?"nested":"flat")+"-dependent"+(body_frame?"-body":"")}});
    zima::test::rectangular_commands([&](const char* command,commands::Json args){return f.run(command,std::move(args));},
        {{"length_mm","10"},{"width_mm","10"},{"height_mm","10"}});
    const auto dependent=f.live.active_document_id();f.run("save");
    f.live.display_top_level(f.owner);f.live.activate(f.owner);
    const std::string inserted=f.run("component.insert",{{"source",dependent}}).at("occurrence");
    f.run("component.set",{{"instance_path",path({inserted}).encoded()},{"placement",{{"x_mm",100},{"rotation_z_deg",90}}}});
    f.run("component.set",{{"instance_path",path({f.second}).encoded()},{"placement",{{"x_mm",30}}}});
    auto source_path=path({f.second}),dependent_path=path({inserted});
    std::string top=f.owner;
    if(nested) {
        f.run("save");f.run("new",{{"type","assembly"},{"name",body_frame?"top-body":"top-identity"}});
        top=f.live.active_document_id();
        const std::string first=f.run("component.insert",{{"source",f.owner}}).at("occurrence");
        const std::string second=f.run("component.insert",{{"source",f.owner}}).at("occurrence");
        f.run("component.set",{{"instance_path",path({second}).encoded()},{"placement",{{"x_mm",400}}}});
        source_path=path({first,f.second});dependent_path=path({second,inserted});
    }
    require(f.live.activate_occurrence(top,dependent_path).has_value(),"Cannot activate the dependent occurrence");
    if(body_frame) {
        auto* state=f.live.open_part(dependent);auto next=state->session.document();
        auto body=*next.body_history.find(next.body_history.active_body_id());
        body.scope.placement.references.clear();
        body.scope.placement.x=5;body.scope.placement.y=6;body.scope.placement.z=7;
        next.body_history.update_body(std::move(body));state->session.commit(std::move(next),state->session.calculated_boundaries());
    }
    const auto geometry=workspace::context_original_reference_geometry(f.live,top,dependent_path,f.source);
    const auto* source_curve=f.live.open_part(f.source)->session.document().find_construction(curve);
    require(source_curve,"Missing authored source curve");
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& candidate) {
        return candidate.reference.instance_path==source_path.encoded()&&
            (candidate.reference.owner_id==curve||candidate.reference.owner_id==source_curve->entity_id||
             candidate.reference.owner_id==source_curve->container_origin.id)&&kernel::edge_midpoint(candidate).has_value();
    });
    require(edge!=geometry.edges.end(),"The unsaved exact source edge is unavailable");
    const auto midpoint=kernel::edge_midpoint_reference(edge->reference);
    document::ConstructionReference selected{midpoint.instance_path,midpoint.owner_id,midpoint.semantic_key};
    const auto source_revision=f.live.open_part(f.source)->session.revision();
    auto calculations=kernel::body_calculation_count.load();
    const assembly::ReferenceInstanceIndex source_index(f.live.open_assembly(top)->session.document());
    auto bound=workspace::capture_external_placement_reference(f.live,source_index,selected);
    // Compare the selected-source path against the independent full native
    // context reader, including faces, axes and exact curves in rotated frames.
    std::vector<document::ConstructionReference> probes{selected};
    const auto add_probe=[&](const auto& r){
        if(r.instance_path==source_path.encoded())probes.push_back({r.instance_path,r.owner_id,r.semantic_key});
    };
    for(const auto& edge:geometry.edges)if(edge.reference.instance_path==source_path.encoded()) {add_probe(edge.reference);break;}
    for(const auto& axis:geometry.axes)if(axis.reference.instance_path==source_path.encoded()) {add_probe(axis.reference);break;}
    for(const auto& face:geometry.triangle_references)if(face.instance_path==source_path.encoded()&&face.surface) {add_probe(face);break;}
    const auto equivalent=[&](const auto& self,const Json& actual,const Json& expected,const std::string& path)->void {
        if(actual.is_number()&&expected.is_number()) {
            require(std::abs(actual.get<double>()-expected.get<double>())<=1e-8,
                "Selected external geometry differs from the native context oracle");return;
        }
        require(actual.type()==expected.type()&&actual.size()==expected.size(),"External geometry packet structure changed");
        if(actual.is_object())for(auto item=expected.begin();item!=expected.end();++item)self(self,actual.at(item.key()),item.value(),path+"/"+item.key());
        else if(actual.is_array())for(std::size_t i=0;i<actual.size();++i)self(self,actual.at(i),expected.at(i),path+"/"+std::to_string(i));
        else if(actual!=expected)throw std::runtime_error("External geometry identity or definition changed at "+path+": "+actual.dump()+" != "+expected.dump());
    };
    const auto comparable=[](const kernel::ViewerReferenceGeometry& geometry) {
        auto packet=document::serialize_viewer_reference_geometry(geometry);
        // Compare packed floating-point coordinates numerically, not their
        // base64 bit patterns: two exact rigid-transform chains may differ in
        // last-bit rounding. Topology indices and reference IDs stay exact.
        const auto coordinates=[](const auto& points){
            auto result=Json::array();for(const auto& p:points)result.push_back({p.x,p.y,p.z});return result;
        };
        packet["vertices_binary"]=coordinates(geometry.vertices);
        std::vector<kernel::Vec3> edges,points;
        for(const auto& edge:geometry.edges)edges.insert(edges.end(),edge.points.begin(),edge.points.end());
        for(const auto& point:geometry.points)points.push_back(point.position);
        packet["edge_points_binary"]=coordinates(edges);packet["point_positions_binary"]=coordinates(points);
        return packet;
    };
    for(const auto& probe:probes) {
        const auto actual=workspace::capture_external_placement_reference(f.live,source_index,probe);
        const auto expected=workspace::bind_external_placement_reference(f.live,dependent,probe,geometry);
        equivalent(equivalent,comparable(*actual.external_source->reference_geometry),
            comparable(*expected.external_source->reference_geometry),probe.semantic_key);
        require(actual.instance_path==expected.instance_path&&actual.external_source->source_to_part==expected.external_source->source_to_part,
            "Selected external support lost its occurrence frame or persistent identity");
    }
    analysis_frames(f,bound,(nested?500:100)-40);
    require(kernel::body_calculation_count.load()==calculations,"Source capture or analysis placement calculated material");
    verify_body_frame_binding(f,bound,(nested?500:100)-40);
    calculations=kernel::body_calculation_count.load();
    auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);point.name="External midpoint";
    point.references={bound};const auto id=point.id;
    auto pending=f.live.open_part(dependent)->session.document();
    pending.insert_history_entry(document::PartHistoryKind::Construction,id);pending.constructions.push_back(point);
    workspace::validate_external_placement_dependencies(f.live,pending);
    require(workspace::commit_construction(f.live,dependent,point,workspace::ConstructionEditMode::Create),"Point was not committed");
    const auto check=[&](const document::PartDocument& doc,double source_x) {
        const auto* resolved=doc.find_construction(id);require(resolved&&resolved->reference_valid,"External midpoint is unresolved");
        near(resolved->origin.x,body_frame?-5:0);
        near(resolved->origin.y,(nested?500:100)-30-source_x-(body_frame?6:0));
        near(resolved->origin.z,body_frame?-7:0);
        require(resolved->references.front().external_source->source_instance_path==source_path.encoded(),"Wrong repeated source occurrence");
    };
    check(f.live.open_part(dependent)->session.document(),10);
    require(f.live.open_part(f.source)->session.revision()==source_revision&&kernel::body_calculation_count.load()==calculations,
        "Reference confirmation mutated or calculated source material");
    f.run("undo");require(!f.live.open_part(dependent)->session.document().find_construction(id),"Undo retained inserted datum");
    f.run("redo");check(f.live.open_part(dependent)->session.document(),10);
    const auto file=directory/(std::string(nested?"nested":"flat")+(body_frame?"-body":"")+"-roundtrip.prtz");
    f.live.open_part(dependent)->session.document().save(file);
    auto reopened=document::PartDocument::load(file);reopened.resolve_constructions();check(reopened,10);
    // An unsaved source edit changes exact poles. Refresh cannot pin the old
    // saved source or accidentally choose the other occurrence of this Part.
    auto* source=f.live.open_part(f.source);auto source_next=source->session.document();
    source_next.find_construction(curve)->curve_points.back().origin.x=40;
    source_next.resolve_constructions(source->session.calculated_boundaries().back().mesh.original_references);
    source->session.commit(std::move(source_next),source->session.calculated_boundaries());
    workspace::refresh_external_placement_references(f.live,reopened);reopened.resolve_constructions();check(reopened,20);
    // Reverse the document edge using a real source Origin from the dependent.
    // The dependency graph must reject the two-document cycle before commit.
    require(f.live.activate_occurrence(top,source_path).has_value(),"Cannot activate reverse dependency source");
    auto reverse_geometry=workspace::context_original_reference_geometry(f.live,top,source_path,dependent);
    const auto origin=std::ranges::find_if(reverse_geometry.points,[&](const auto& p){return
        p.reference.instance_path==dependent_path.encoded()&&p.reference.semantic_key=="origin:point";});
    require(origin!=reverse_geometry.points.end(),"Missing dependent Origin");
    document::ConstructionReference reverse{origin->reference.instance_path,origin->reference.owner_id,origin->reference.semantic_key};
    reverse=workspace::bind_external_placement_reference(f.live,f.source,reverse,std::move(reverse_geometry));
    auto cyclic=f.live.open_part(f.source)->session.document();
    auto reverse_point=document::PartDocument::create_construction(document::ConstructionKind::Point);reverse_point.references={reverse};
    cyclic.insert_history_entry(document::PartHistoryKind::Construction,reverse_point.id);cyclic.constructions.push_back(std::move(reverse_point));
    bool rejected=false;
    try {workspace::validate_external_placement_dependencies(f.live,cyclic);}
    catch(const workspace::DocumentDependencyError& error){rejected=std::string_view(error.code)=="dependency_cycle";}
    require(rejected,"Cross-Part dependency cycle was accepted");
    const auto source_before=f.live.open_part(f.source)->session.revision();
    const auto assembly_before=f.live.open_assembly(top)->session.revision();
    rejected=false;
    try {static_cast<void>(workspace::commit_construction(f.live,f.source,cyclic.constructions.back(),workspace::ConstructionEditMode::Create));}
    catch(const workspace::DocumentDependencyError& error){rejected=std::string_view(error.code)=="dependency_cycle";}
    require(rejected&&f.live.open_part(f.source)->session.revision()==source_before&&
        f.live.open_assembly(top)->session.revision()==assembly_before,"Rejected cycle changed a source or Assembly transaction");
    // The native frame chain also resolves without any open Assembly context.
    workspace::Workspace standalone;
    const auto* authoritative=f.live.open_part(f.source);
    standalone.add_part(authoritative->session.document(),authoritative->session.calculated_boundaries(),authoritative->path);
    workspace::refresh_external_placement_references(standalone,reopened);reopened.resolve_constructions();check(reopened,20);
    // Saving a nested Assembly can save its dirty source dependencies too.
    // Restore the isolated original fixture before testing source-support loss.
    // Retain the last exact frame, then repair against the authoritative source.
    fs::copy_file(original_source_file,source_file,fs::copy_options::overwrite_existing);
    static_cast<void>(f.live.remove(f.source));
    workspace::refresh_external_placement_references(f.live,reopened);reopened.resolve_constructions();
    const auto missing_origin=reopened.find_construction(id)->origin;
    require(!reopened.find_construction(id)->reference_valid&&
        !reopened.find_construction(id)->references.front().external_source->available,"Missing source support stayed valid");
    reopened=document::PartDocument::from_serialized(reopened.serialized());
    require(reopened.find_construction(id)->origin==missing_origin,"Missing-source native roundtrip changed the retained frame");
    workspace::refresh_external_placement_references(standalone,reopened);reopened.resolve_constructions();check(reopened,20);
    require(kernel::body_calculation_count.load()==calculations,"Source refresh calculated material");
}
}
int main() {
    try {
        const auto temp=fs::canonical(fs::temp_directory_path());
        const auto directory=temp/("zima-external-placement-"+document::PartDocument::create_default().document_id);
        require(fs::create_directory(directory),"Cannot create isolated fixture");
        kernel::OcctKernel kernel;
        for(bool nested:{false,true})for(bool body:{false,true})verify(kernel,directory,nested,body);
        require(directory.parent_path()==temp,"Invalid cleanup root");fs::remove_all(directory);
        std::cout<<"Cross-Part exact midpoints: repeated/nested occurrences, Body frames, source authority, Undo/Redo, native roundtrip and cycles passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
