// Reauthor the factory cutter with two ordinary datum planes. Keep the
// existing profile, its extrusion, the linked Shell and all four role IDs.
#include <zima/workspace/relation_operations.hpp>
namespace {
void prepare_angle_form(const std::filesystem::path& path,const std::filesystem::path& output) {
    auto source=document::read_sheet_form_definition(path);
    auto& part=source.part;
    check(part.form_outward&&source.solid_cut_supports.size()==2&&!part.user_parameters.contains("FORM_ANGLE"),
          "Expected the original linked corner cutter");
    auto graph=part.body_history;
    const auto active=graph.active_body_id();
    graph.activate(source.bodies.front());
    graph.set_history_cursor(source.bodies.front(),0);
    part.user_parameters["FORM_ANGLE"]=part.user_parameter_values["FORM_ANGLE"][""]="90";
    part.user_parameter_order.push_back("FORM_ANGLE");
    std::string rules="input(FORM_ANGLE, angle)\nrequire(FORM_ANGLE > 0 and FORM_ANGLE < 180)\n";
    for(unsigned i=0;i<2;++i) {
        auto plane=document::PartDocument::create_construction(document::ConstructionKind::Plane);
        plane.name=i?"Second contact":"First contact";
        plane.base_plane_auto=false;
        plane.base_plane=i?document::LocalDatumPlane::XZ:document::LocalDatumPlane::XY;
        plane.references.clear();
        plane.display_size=24;
        graph.insert({document::PartHistoryKind::Construction,plane.id});
        auto& target=part.history.front().feature.sides[i].targets.at(0);
        target.reference={plane.entity_id,"plane",{}};
        target.label=plane.name;
        part.constructions.push_back(plane);
    }
    graph.set_history_cursor(source.bodies.front(),3);
    graph.activate(active);
    part.set_body_history(graph);
    part.synchronize_dimension_identifiers();
    for(unsigned i=0;i<2;++i) {
        const auto dim=part.dimension_identifiers.identifier(part.constructions[i].id,"parameter:placement:rotation_x");
        check(!dim.empty()&&workspace::relation_dimensions(part).contains(dim),"Missing angle target");
        rules+=dim+(i?" = (acosd(0) - FORM_ANGLE) / 2\n":" = (FORM_ANGLE - acosd(0)) / 2\n");
    }
    part.relations=rules+part.relations;
    kernel::OcctKernel engine;
    part.resolve_constructions();
    workspace::apply_relation_dimensions(part,{});
    workspace::PartCalculationPolicy policy;
    policy.reject_errors=true;
    policy.refresh_physical_properties=true;
    policy.publish_complete_history=true;
    auto results=workspace::calculate_part_with_resolved_references(engine,part,nullptr,policy);
    const auto current=document::sheet_form_definition(part,results);
    near(current.calculated->back().body_outputs.at(current.bodies[0])->volume,
         source.calculated->back().body_outputs.at(source.bodies[0])->volume);
    part.save(output,results);
    auto saved=document::read_sheet_form_definition(output);
    check(saved.part.relations==part.relations&&saved.bodies==source.bodies,"Lost angular FORM definitions");
}
void verify_angle_form(const std::filesystem::path& path,double degrees,bool reverse,double inner_radius) {
    using namespace kernel::sheet_material;
    const auto source=document::read_sheet_form_definition(path);
    near(source.bend_angle.value(),std::numbers::pi/2);
    kernel::OcctKernel engine;
    auto stock=experiment_corner_stock(engine,1.,inner_radius);
    stock.history[1].bend.angle_degrees=degrees;
    auto baseline=workspace::calculate_part_with_resolved_references(engine,stock);
    valid(baseline.back());
    const auto frame=experiment_corner_bend(stock);
    const auto angle=degrees*std::numbers::pi/180.;
    near(frame.angle,angle,1e-10);
    const auto position=add(frame.origin,mul(frame.tangent,frame.radius*std::tan(angle/2)));
    const auto side=[&](kernel::Vec3 normal) {
        const auto& faces=baseline.back().mesh.triangle_references;
        const auto found=std::ranges::find_if(faces,[&](const auto& f) {
            return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                dot(mul(f.surface->axis,f.surface->reversed?-1.:1.),normal)>1.-1e-10&&
                std::abs(dot(sub(position,f.surface->origin),normal))<1e-7;
        });
        check(found!=faces.end(),"Missing angular bend side");
        return *found;
    };
    auto first=side(frame.radial),second=side(add(mul(frame.radial,std::cos(angle)),mul(frame.tangent,std::sin(angle))));
    if(reverse)std::swap(first,second);
    auto feature=document::create_sheet_form();
    feature.sheet_form=document::copy_sheet_form_definition(source);
    feature.sheet_form.support=first;feature.sheet_form.thickness=1.;
    const auto origin=stock.body_history.bodies().front().origin().id;
    feature.placement.references={{{},first.owner_id,first.semantic_key,0.,true},
        {{},second.owner_id,second.semantic_key,0.,true},{{},origin,"origin:point",0.,true}};
    auto front=feature.placement.references.front();front.orientation_only=true;
    front.orientation_drives_rotation=true;front.orientation_role="front";
    feature.placement.references.push_back(front);
    const auto id=stock.document_id;
    workspace::Workspace live;live.add_part(stock,baseline);
    auto& session=live.open_part(id)->session;
    const auto original=feature.sheet_form.definition;
    check(workspace::resolve_sheet_form_draft(session,feature),"Angular FORM draft not resolved");
    near(feature.placement.x,position.x);near(feature.placement.y,position.y);near(feature.placement.z,position.z);
    check(feature.sheet_form.definition==original,"Preview changed the cutter");
    std::cout<<"Draft at "<<degrees<<" degrees resolved"<<std::endl;
    check(workspace::commit_sheet_form(live,engine,id,feature),"Angular FORM did not commit");
    const auto placed=*session.document().find_container(feature.id);
    const auto current=document::stored_sheet_form_definition(placed.sheet_form);
    near(current.bend_angle.value(),angle,1e-10);
    near(current.part.constructions[0].absolute_rotation.x,(degrees-90.)/2);
    near(current.part.constructions[1].absolute_rotation.x,(90.-degrees)/2);
    valid(session.calculated_boundaries().back());
    verify_corner_transition_radii(session.calculated_boundaries().back(),feature.id,1.);
    verify_complete_corner(engine,stock,baseline,session.document().kernel_operations());
    if(const auto out=std::getenv("ZIMA_ANGLE_FORM_FIXTURE"))session.document().save(out,session.calculated_boundaries());
    const auto volume=measured_volume(engine,session.calculated_boundaries().back());
    std::cout<<"Finished at "<<degrees<<" volume="<<volume<<std::endl;
    check(!workspace::commit_sheet_form(live,engine,id,placed),"Unchanged FORM created a transaction");
    check(session.undo()&&!session.document().find_container(feature.id),"FORM Undo failed");
    check(session.redo()&&*session.document().find_container(feature.id)==placed,"FORM Redo failed");
    auto unfold=document::PartDocument::create_sketch_container();
    unfold.feature_kind=document::FeatureKind::Unbend;unfold.sheet_state.all=true;
    check(workspace::commit_sheet_state(live,engine,id,unfold),"Unbend did not commit");
    valid(session.calculated_boundaries().back());
    auto restore=document::PartDocument::create_sketch_container();
    restore.feature_kind=document::FeatureKind::BendBack;restore.sheet_state.all=true;
    check(workspace::commit_sheet_state(live,engine,id,restore),"Bend Back did not commit");
    valid(session.calculated_boundaries().back());
    near(measured_volume(engine,session.calculated_boundaries().back()),volume);
    check(session.undo()&&session.undo(),"Bend Back/Unbend Undo failed");
    auto next=session.document();
    auto previous=session.calculated_boundaries();
    for(const double target:{90.,degrees}) {
        next.history[1].bend.angle_degrees=target;
        auto result=workspace::calculate_part_with_resolved_references(engine,next,&previous);
        valid(result.back());
        const auto& form=*next.find_container(feature.id);
        const auto copy=document::stored_sheet_form_definition(form.sheet_form);
        near(copy.bend_angle.value(),target*std::numbers::pi/180.,1e-10);
        check(copy.part.document_id==current.part.document_id&&copy.bodies==current.bodies,"Regen replaced the FORM");
        previous=std::move(result);
        std::cout<<"Regenerated at "<<target<<std::endl;
    }
    std::vector<kernel::BodyResult> cache;
    auto reopened=document::PartDocument::from_serialized(next.serialized(previous),&cache);
    check(*reopened.find_container(feature.id)==*next.find_container(feature.id),"Reopen changed the FORM");
    valid(cache.back());near(measured_volume(engine,cache.back()),volume);
}
}
