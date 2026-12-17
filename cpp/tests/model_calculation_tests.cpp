#include <zima/document/placement_json.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/document/trajectory_point_release.hpp>
#include "profile_solid_fixture.hpp"
#include <zima/document/edge_treatment_selection.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/edge_treatment_operations.hpp>
#include <algorithm>
#include <nlohmann/json.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <set>
#include <stdexcept>
#include <tuple>

using namespace zima;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void near(double value,double expected,const char* message){if(std::abs(value-expected)>=1e-7)throw std::runtime_error(std::string(message)+": expected "+std::to_string(expected)+", got "+std::to_string(value));}
template<class F> void fails(F&& f,const char* message){bool failed=false;try{f();}catch(const std::exception&){failed=true;}require(failed,message);}
double measured_volume(const kernel::OcctKernel& kernel,kernel::BodyResult body){
    kernel.ensure_body_properties(body);return body.volume;
}
auto face_ids(const kernel::ViewerMesh& mesh){
    std::set<std::tuple<std::string,std::string,std::string>> ids;
    for(const auto& face:mesh.original_references.triangle_references)
        ids.emplace(face.owner_id,face.semantic_key,face.instance_path);
    return ids;
}
// Select a known geometric corner; never derive its persisted identity from enumeration.
kernel::ViewerPoint upper_corner(const kernel::ViewerReferenceGeometry& geometry,const std::string& owner){
    const auto point=std::find_if(geometry.points.begin(),geometry.points.end(),[&](const auto& p){
        return p.reference.owner_id==owner && p.position.x>0 && p.position.y>0 && p.position.z>0;
    });
    require(point!=geometry.points.end(),"Fixture has no positive corner");return *point;
}
document::ConstructionReference reference_to(const kernel::ViewerPoint& point){
    return {point.reference.instance_path,point.reference.owner_id,point.reference.semantic_key};
}
void verify_reference_chain(const kernel::OcctKernel& kernel){
    auto part=document::PartDocument::create_default();
    auto first=zima::test::rectangular_feature(part,{10,10,10});
    auto second=zima::test::rectangular_feature(part,{2,2,2});
    auto third=zima::test::rectangular_feature(part,{2,2,2});
    part.history={first,second,third};
    // Obtain the persisted original point IDs from calculated source objects.
    const auto initial=workspace::calculate_part(kernel,part);
    const auto geometry=initial.back().mesh.original_references;
    part.history[1].placement.references={reference_to(upper_corner(geometry,first.id))};
    part.history[2].placement.references={reference_to(upper_corner(geometry,second.id))};
    auto section=document::create_section();
    section.placement.references={reference_to(upper_corner(geometry,third.id))};
    part.sections={section};
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
    near(part.history[1].placement.x,5,"First reference link did not converge");
    near(part.history[2].placement.x,6,"Second reference link did not converge");
    near(part.sections.front().plane_origin.x,7,"Section did not follow the final calculated link");
    require(calculated.back().calculation_errors.empty(),"Valid placement chain failed calculation");
    const auto original_ids=face_ids(calculated.back().mesh);
    zima::test::resize_rectangular_feature(part,part.history[0],{20,10,10});
    workspace::Workspace live;live.add_part(part,calculated);const auto id=part.document_id;
    const auto revision=live.open_part(id)->session.revision();
    static_cast<void>(workspace::regenerate_part(live,kernel,id));
    auto* state=live.open_part(id);
    near(state->session.document().history[1].placement.x,10,"Source edit did not move first link");
    near(state->session.document().history[2].placement.x,11,"Source edit did not move second link");
    near(state->session.document().sections.front().plane_origin.x,12,"Section retained an old source point");
    require(state->session.revision()!=revision&&state->session.can_undo(),"Changed placement did not commit one history transaction");
    require(face_ids(state->session.calculated_boundaries().back().mesh)==original_ids,"Regeneration replaced persisted source face IDs");
    const auto stable_revision=state->session.revision();
    const auto stable_history=state->session.document().history;
    static_cast<void>(workspace::regenerate_part(live,kernel,id));
    require(state->session.revision()==stable_revision&&state->session.document().history==stable_history,"Unchanged regeneration created another Undo step");
    require(state->session.undo(),"Placement regeneration cannot be undone");
    near(state->session.document().history[1].placement.x,5,"Undo lost the previous placement");
    require(state->session.redo(),"Placement regeneration cannot be redone");
    near(state->session.document().history[2].placement.x,11,"Redo lost the recalculated placement");
}
void verify_history_frame_roundoff() {
    for(bool in_body:{false,true})for(bool flip:{false,true})for(double zero:{0.,-0.}) {
        auto part=document::PartDocument::create_default();
        auto target=test::rectangular_feature(part,{2,2,2});
        kernel::ViewerReferenceGeometry geometry;
        geometry.points.push_back({{100,20,30},{"support","anchor",{}}});
        geometry.axes.push_back({{}, {0,1,0},10,{"support","front",{}}});
        geometry.axes.push_back({{}, {0,0,1},10,{"support","top",{}}});
        target.placement.references={{{},"support","anchor"},
            {{},"support","front",zero,false,"front",true,true},
            {{},"support","top",zero,false,"top",true,true}};
        target.placement.references[1].flip=flip;
        part.history={target};
        if(in_body) {
            document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Frame roundoff"));
            graph.insert({document::PartHistoryKind::Feature,target.id});part.set_body_history(graph);
        }
        part.resolve_constructions(geometry);
        auto& placement=part.find_container(target.id)->placement;
        require(placement.reference_valid,"Roundoff fixture did not resolve");
        const auto solved_rotation_y=placement.rotation_y;
        placement.x+=1e-12;
        placement.rotation_y+=1.5e-12;placement.absolute_rotation_y+=1.5e-12;
        const auto retained=placement;
        document::HistoryReferenceViews views;
        views[target.id].owners.emplace("support","");
        views[target.id].geometry=geometry;
        views[target.id].unchanged_placement_input=true;
        for(int repeat=0;repeat<4;++repeat) {
            part.resolve_constructions(geometry,views);
            const auto& current=part.find_container(target.id)->placement;
            require(current==retained,"Unchanged history references rounded the persisted frame again");
            require(std::signbit(current.references[1].offset)==std::signbit(zero),"Frame retention normalized a signed offset");
            part=document::PartDocument::from_serialized(part.serialized());
        }
        part.resolve_constructions(geometry);
        require(part.find_container(target.id)->placement.rotation_y==solved_rotation_y,
            "An unproven input retained a previous rounded frame");
        geometry.points.front().position.x+=1e-6;
        part.resolve_constructions(geometry);
        require(std::abs(part.find_container(target.id)->placement.x-geometry.points.front().position.x)<1e-13,
            "Frame retention ignored a real source movement");
        auto& corrected=part.find_container(target.id)->placement;
        corrected.rotation_offset_x=2.;
        const auto old_rotation=corrected.rotation_x;
        part.resolve_constructions(geometry);
        require(std::abs(part.find_container(target.id)->placement.rotation_x-old_rotation)>1.,
            "Frame retention ignored an authored correction");
        const auto before_loss=part.find_container(target.id)->placement;
        geometry.points.clear();part.resolve_constructions(geometry);
        const auto& lost=part.find_container(target.id)->placement;
        require(!lost.reference_valid&&lost.x==before_loss.x&&lost.rotation_x==before_loss.rotation_x,
            "Missing reference lost its last valid frame or became valid");
    }
    std::cout<<"History frame roundoff: Body/no Body, both sides, signed zeros, repeated resolution/reopen, source movement, correction and loss passed\n";
}
void verify_axis_endpoint_history_reference(const kernel::OcctKernel& kernel) {
    for(bool in_body:{false,true}) {
        auto part=document::PartDocument::create_default();
        const auto prefix=zima::test::rectangular_feature(part,{20,20,20});
        auto source_profile=sketcher::Sketch::create_default();static_cast<void>(source_profile.add_circle(0,0,3));
        auto stock=document::PartDocument::create_feature_container(source_profile.id);
        stock.combine_mode=document::CombineMode::Subtract;
        source_profile.owner_container_id=stock.id;part.sketches.push_back(source_profile);
        auto profile=sketcher::Sketch::create_default();
        static_cast<void>(profile.add_rectangle(0,0,1,1));
        auto datum=document::PartDocument::create_feature_container(profile.id);
        datum.feature.sides[0].length=1;profile.owner_container_id=datum.id;
        part.history={prefix,stock,datum};part.sketches.push_back(profile);
        if(in_body) {
            document::BodyHistoryGraph graph;graph.create_body("Axis endpoint input");
            graph.insert({document::PartHistoryKind::Feature,prefix.id});
            graph.insert({document::PartHistoryKind::Feature,stock.id});graph.insert({document::PartHistoryKind::Feature,datum.id});part.set_body_history(graph);
        }
        auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto& points=calculated.back().mesh.original_references.points;
        const auto endpoint=std::ranges::find_if(points,[&](const auto& p){return p.reference.owner_id==stock.id&&p.reference.semantic_key.starts_with("profile:path-point:end:from:");});
        require(endpoint!=points.end(),"Axis endpoint fixture has no authored path endpoint");
        const auto reference=reference_to(*endpoint);part.history.back().placement.references={reference};
        kernel::HistoryOutputPolicy output;output.final_boundary_first=true;
        output.reference_output_owners[stock.id].insert({reference.owner_id,reference.semantic_key,reference.instance_path});
        const auto axis_key=kernel::axis_endpoint_parent_key(reference.semantic_key);
        const auto& axes=calculated.back().mesh.original_references.axes;
        const auto axis=std::ranges::find_if(axes,[&](const auto& a){
            return a.reference.owner_id==stock.id&&a.reference.semantic_key==axis_key;
        });
        require(axis!=axes.end(),"Missing profile axis for generated endpoint");
        output.reference_output_owners[stock.id].insert({stock.id,axis_key,reference.instance_path});
        const auto exact=kernel.evaluate_history_recovering(part.kernel_operations(),{},output);
        const auto& boundary=in_body?exact.back().body_boundaries.begin()->second[1]:exact[1];
        require(std::ranges::any_of(boundary.mesh.original_references.points,[&](const auto& p){return p.reference.owner_id==reference.owner_id&&p.reference.semantic_key==reference.semantic_key;}),
            "Exact requested boundary omitted its authored axis endpoint");
        const auto& requested_axes=boundary.mesh.original_references.axes;
        require(std::ranges::count_if(requested_axes,[&](const auto& a){
            return a.reference==axis->reference&&a.point==axis->point&&a.direction==axis->direction;
        })==1,"Exact requested boundary lost or changed the generated profile axis");
        auto without_base=part;
        without_base.erase_history_object(prefix.id);
        const kernel::HistoryReferenceIdentity missing_cut_edge{stock.id,"generated:missing-cut-edge",{}};
        auto empty_output=output;
        empty_output.reference_output_owners[stock.id].insert(missing_cut_edge);
        const auto empty=kernel.evaluate_history_recovering(without_base.kernel_operations(),{},empty_output);
        const auto& empty_boundary=in_body?empty.back().body_boundaries.begin()->second[0]:empty[0];
        require(empty_boundary.mesh.triangles.empty()&&
                    empty_boundary.history_reference_coverage.contains(missing_cut_edge),
            "Deleting the base must leave an exact empty cut boundary with evaluated references");
        require(std::ranges::none_of(empty_boundary.mesh.original_references.edges,[&](const auto& edge) {
                    return edge.reference.owner_id==stock.id&&edge.reference.semantic_key=="generated:missing-cut-edge";
                }),
            "An empty cut boundary supplied a generated edge without material");
        for(double length:{14.,8.,10.}) {
            part.history[1].feature.sides[0].length=length;
            calculated=workspace::calculate_part_with_resolved_references(kernel,part,&calculated);
            require(calculated.back().calculation_errors.empty()&&part.history.back().placement.reference_valid,
                "A fresh exact history boundary lost a generated axis endpoint");
            near(part.history.back().placement.z,length,"Axis endpoint attachment retained an old length");
            require(part.history.back().placement.references.front()==reference,"Axis endpoint reference identity changed");
            require(!calculated.back().mesh.triangles.empty(),"Axis endpoint dependent datum lost final display");
            near(measured_volume(kernel,calculated.back()),8000-9*std::acos(-1.)*std::min(length,10.)+(length<10?0.:1.),"Axis endpoint chain changed its independently calculated volume");
            part=document::PartDocument::from_serialized(part.serialized());
        }
        workspace::PartCalculationPolicy complete;
        complete.publish_complete_history=true;
        for(bool settled:{false,true})for(bool reuse:{false,true}) {
            auto candidate=part;
            const auto full=settled?workspace::calculate_part_with_resolved_references(
                kernel,candidate,reuse?&calculated:nullptr,complete):
                workspace::calculate_part(kernel,candidate,reuse?&calculated:nullptr,complete);
            const auto& input=in_body?full.back().body_boundaries.begin()->second[1]:full[1];
            require(input.history_reference_coverage.contains(
                    {reference.owner_id,reference.semantic_key,reference.instance_path}),
                "Complete history publication omitted exact authored reference demand");
            const auto statuses=workspace::cached_history_placement_reference_status(candidate,full);
            require(statuses.at(datum.id).available.contains(
                    reference.owner_id,reference.semantic_key,reference.instance_path),
                "Complete history publication lost the source endpoint in cached Tree validation");
            if(!reuse)require(!input.mesh.triangles.empty(),
                "Reference settling discarded the requested complete history publication policy");
        }
    }
}
void verify_native_feature_datums_through_history(const kernel::OcctKernel& kernel) {
    using Type=document::FeatureType;
    unsigned cases{};
    for(bool in_body:{false,true})for(const auto type:{Type::Point,Type::Axis,Type::Plane,Type::Sketch,Type::Modeling})
    for(int support:{0,1,2})for(bool flip:{false,true}) {
        if(support==0&&flip)continue;
        if(support==1&&type!=Type::Axis&&type!=Type::Plane)continue;
        auto part=document::PartDocument::create_default();
        auto stock=zima::test::rectangular_feature(part,{20,20,20});
        auto profile=sketcher::Sketch::create_default();static_cast<void>(profile.add_rectangle(-1,-1,1,1));
        auto source=document::PartDocument::create_feature_container(profile.id);
        source.feature.type=type;source.feature.sides[0].length=4;source.placement.x=20;source.placement.y=3;source.placement.z=2;
        profile.owner_container_id=source.id;part.sketches.push_back(profile);
        auto plane_profile=sketcher::Sketch::create_default();
        auto intervening=document::PartDocument::create_feature_container(plane_profile.id);
        intervening.feature.type=Type::Plane;plane_profile.owner_container_id=intervening.id;part.sketches.push_back(plane_profile);
        auto target_profile=sketcher::Sketch::create_default();static_cast<void>(target_profile.add_rectangle(-.5,-.5,.5,.5));
        auto target=document::PartDocument::create_feature_container(target_profile.id);target.feature.sides[0].length=1;
        target_profile.owner_container_id=target.id;part.sketches.push_back(target_profile);
        target.placement.references={{{},support==2?source.container_origin.id:source.id,support==2?"origin:point":"point"}};
        if(support) {
            document::ConstructionReference orientation{{},support==2?source.container_origin.id:source.id,
                support==2?"origin:plane:xy":type==Type::Axis?"axis":"plane"};
            orientation.orientation_only=true;orientation.orientation_drives_rotation=true;orientation.orientation_role="front";
            // use_axis selects a surface's axis, not an authored Axis datum.
            orientation.flip=flip;
            target.placement.references.push_back(orientation);
        }
        part.history={stock,source,intervening,target};
        if(in_body) {
            document::BodyHistoryGraph graph;const auto body_id=graph.create_body("Native datum boundary");
            for(const auto& item:part.history)graph.insert({document::PartHistoryKind::Feature,item.id});
            auto body=*graph.find(body_id);body.scope.placement.x=100;body.scope.placement.rotation_z=25;graph.update_body(body);part.set_body_history(graph);
        }
        const auto references=target.placement.references;
        std::vector<kernel::BodyResult> calculated;
        for(double x:{20.,25.,17.}) {
            part.history[1].placement.x=x;
            calculated=workspace::calculate_part_with_resolved_references(kernel,part,calculated.empty()?nullptr:&calculated);
            if(!calculated.back().calculation_errors.empty()||!part.history.back().placement.reference_valid)
                throw std::runtime_error("Native datum through Plane: type="+std::to_string(int(type))+" body="+std::to_string(in_body)+
                    " support="+std::to_string(support)+" flip="+std::to_string(flip)+" x="+std::to_string(x)+
                    " errors="+nlohmann::json(calculated.back().calculation_errors).dump());
            near(part.history.back().placement.x,x,"Native datum point retained its old X");
            near(part.history.back().placement.y,3,"Native datum point changed Y");
            near(part.history.back().placement.z,2,"Native datum point changed Z");
            require(part.history.back().placement.references==references,"Native datum publication changed reference identity or side");
            require(!calculated.back().mesh.triangles.empty(),"Native datum dependency lost the visible Body");
            const auto statuses=workspace::cached_history_placement_reference_status(part,calculated);
            const auto status=statuses.find(target.id);
            if(status!=statuses.end())for(const auto& reference:references)
                if(status->second.requested.contains(reference.owner_id,reference.semantic_key,reference.instance_path))
                    require(status->second.available.contains(reference.owner_id,reference.semantic_key,reference.instance_path),
                        "Cached Tree validation lost a valid native Feature datum");
            part=document::PartDocument::from_serialized(part.serialized());
        }
        ++cases;
    }
    std::cout<<cases<<" native Feature datum cases through a Plane: repeated moves, point/axis/plane/Origin supports, both sides, Body frames and reopen passed\n";
    for(bool in_body:{false,true})for(int invalid=0;invalid<4;++invalid) {
        auto part=document::PartDocument::create_default();auto stock=test::rectangular_feature(part,{20,20,20});
        auto profile=sketcher::Sketch::create_default();static_cast<void>(profile.add_rectangle(-1,-1,1,1));
        auto source=document::PartDocument::create_feature_container(profile.id);source.feature.sides[0].length=2;source.placement.x=20;
        profile.owner_container_id=source.id;part.sketches.push_back(profile);
        auto target=test::rectangular_feature(part,{1,1,1});
        target.placement.references={{{},source.id,"point"}};part.history={stock,source,target};
        const auto order=[&] {
            if(in_body) {
                document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Unavailable datum"));
                for(const auto& entry:part.history)graph.insert({document::PartHistoryKind::Feature,entry.id});part.set_body_history(graph);
            } else {
                part.history_order.clear();for(const auto& entry:part.history)part.history_order.push_back({document::PartHistoryKind::Feature,entry.id});
            }
        };order();
        const auto warm=workspace::calculate_part_with_resolved_references(kernel,part);
        require(part.history.back().placement.reference_valid&&warm.back().calculation_errors.empty(),"Negative datum fixture did not start valid");
        if(invalid==0)part.history[1].suppressed=true;
        if(invalid==1) {
            auto& s=*std::ranges::find(part.sketches,source.id,&sketcher::Sketch::owner_container_id);
            s.segments.clear();s.arcs.clear();s.circles.clear();s.constraints.clear();s.dimensions.clear();
            part.history[1].placement.x=30;
        }
        if(invalid==2)std::swap(part.history[1],part.history[2]);
        if(invalid==3)part.history[2].placement.references.front().semantic_key="missing-native-point";
        order();
        const auto wanted=part.find_container(target.id)->placement.references;
        const auto calculated=workspace::calculate_part_with_resolved_references(kernel,part,&warm);
        const auto* consumer=part.find_container(target.id);
        if(invalid==1) {
            // The authored work frame is independent of incomplete Body
            // topology. It must follow its current position, never a cache.
            require(consumer->placement.reference_valid&&consumer->placement.references==wanted&&
                calculated.back().calculation_errors.contains(source.id)&&!calculated.back().calculation_errors.contains(target.id),
                "Incomplete Modeling profile lost its valid authored datum frame");
            near(consumer->placement.x,30,"Incomplete Modeling frame retained a stale position");continue;
        }
        // A lost source invalidates only the stored reference. The dependent
        // feature keeps its last resolved frame and calculated geometry so its
        // Properties can replace the reference without collapsing downstream
        // history or painting an otherwise usable branch red.
        if(consumer->placement.reference_valid||consumer->placement.references!=wanted||
            calculated.back().calculation_errors.contains(target.id)||
            calculated.back().mesh.triangles.empty())
            throw std::runtime_error("Native unavailable datum case="+std::to_string(invalid)+" valid="+std::to_string(consumer->placement.reference_valid)+
                " errors="+nlohmann::json(calculated.back().calculation_errors).dump());
        near(consumer->placement.x,20,"Unavailable datum lost its last valid X frame");
    }
}
// A manually positioned owner may already be unchanged while its owned
// Sketch still carries the preceding resolved frame (including loaded data).
void verify_terminal_reference_publication(const kernel::OcctKernel& kernel) {
    for(const bool suppressed:{false,true}) {
        auto part=document::PartDocument::create_default();
        auto profile=sketcher::Sketch::create_default();
        const auto circle=profile.add_circle(0,0,5);
        auto stock=document::PartDocument::create_feature_container(profile.id);
        stock.feature.sides[0].length=10;profile.owner_container_id=stock.id;
        auto datum_profile=sketcher::Sketch::create_default();
        auto datum=document::PartDocument::create_feature_container(datum_profile.id);
        datum.feature.type=document::FeatureType::Plane;
        datum.suppressed=suppressed;datum_profile.owner_container_id=datum.id;
        part.history={stock,datum};part.sketches={profile,datum_profile};
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Terminal datum");
        graph.insert({document::PartHistoryKind::Feature,stock.id});
        graph.insert({document::PartHistoryKind::Feature,datum.id});part.set_body_history(graph);
        auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
        for(const double radius:{6.,3.5,5.}) {
            auto next=part;
            auto& source=*std::ranges::find(next.sketches,profile.id,&sketcher::Sketch::id);
            std::ranges::find(source.circles,circle,&sketcher::SketchCircle::id)->radius=radius;
            const auto policy=workspace::feature_definition_calculation_policy(part,calculated,stock.id);
            auto changed=workspace::calculate_part_with_resolved_references(kernel,next,&calculated,policy);
            require(!changed.back().mesh.triangles.empty()&&
                    !changed.back().body_boundaries.at(body).back().mesh.triangles.empty(),
                "Terminal datum lost final viewer geometry after a radius edit");
            document::DocumentSession session(next,changed);
            require(!session.body_context_mesh().triangles.empty(),
                "Radius edit left the active Body invisible in the View");
            near(measured_volume(kernel,changed.back()),std::acos(-1.)*radius*radius*10,
                "Terminal datum changed the edited solid");
            std::vector<kernel::BodyResult> reopened;
            const auto restored=document::PartDocument::from_serialized(next.serialized(changed),&reopened);
            document::DocumentSession loaded(restored,reopened);
            require(!loaded.body_context_mesh().triangles.empty(),
                "Save/reopen lost final viewer geometry after a radius edit");
            part=std::move(next);calculated=std::move(changed);
        }
    }
}
void verify_profile_frame_convergence(const kernel::OcctKernel& kernel){
    for(bool multi_body:{false,true})for(double x:{-2.0,2.0})for(double angle:{0.0,90.0}) {
        auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
        if(multi_body)static_cast<void>(graph.create_body("First"));
        auto first=test::rectangular_feature(part,{8,6,4});
        if(multi_body)graph.insert({document::PartHistoryKind::Feature,first.id});
        auto cut=test::rectangular_feature(part,{2,1,4});
        cut.combine_mode=document::CombineMode::Subtract;cut.placement.x=x;
        cut.placement.rotation_z=angle;cut.placement.absolute_rotation_z=angle;
        if(multi_body)graph.insert({document::PartHistoryKind::Feature,cut.id});
        part.history={first,cut};
        if(multi_body) {
            static_cast<void>(graph.create_body("Later"));
            auto later=test::rectangular_feature(part,{8,6,4});later.placement.x=80;
            graph.insert({document::PartHistoryKind::Feature,later.id});part.history.push_back(later);
            part.set_body_history(graph);
        }
        const auto initial=workspace::calculate_part(kernel,part);
        workspace::Workspace live;live.add_part(part,initial);
        static_cast<void>(workspace::regenerate_part(live,kernel,part.document_id));
        auto& session=live.open_part(part.document_id)->session;
        const auto& resolved=session.document();const auto& result=session.calculated_boundaries();
        const auto fingerprints=kernel::history_fingerprints(resolved.kernel_operations(false,true));
        require(result.size()+1==fingerprints.size(),"Frame convergence lost a history boundary");
        for(std::size_t i=0;i<result.size();++i)
            require(result[i].source_fingerprint==fingerprints[i+1],"Profile frame and calculated history disagree");
        near(measured_volume(kernel,result.back()),multi_body?376:184,"Resolved subtraction has incorrect volume");
        double min_x=1e100,max_x=-1e100,min_y=1e100,max_y=-1e100;
        for(const auto& point:result.back().mesh.original_references.points)if(point.reference.owner_id==cut.id) {
            min_x=std::min(min_x,point.position.x);max_x=std::max(max_x,point.position.x);
            min_y=std::min(min_y,point.position.y);max_y=std::max(max_y,point.position.y);
        }
        const double half_x=angle==0?1:0.5,half_y=angle==0?0.5:1;
        near(min_x,x-half_x,"Cut references retained the old X frame");near(max_x,x+half_x,"Cut X extent is wrong");
        near(min_y,-half_y,"Cut references retained the old rotation");near(max_y,half_y,"Cut Y extent is wrong");
        std::vector<kernel::BodyResult> restored;
        const auto reopened=document::PartDocument::from_serialized(resolved.serialized(result),&restored);
        require(face_ids(restored.back().mesh)==face_ids(result.back().mesh),"Save/reopen changed source identities");
        near(measured_volume(kernel,restored.back()),measured_volume(kernel,result.back()),"Save/reopen changed calculated geometry");
        require(reopened.find_container(cut.id)->placement.x==x,"Save/reopen lost authored placement");
        const auto fingerprint=result.back().source_fingerprint;
        const auto stable_revision=session.revision();
        static_cast<void>(workspace::regenerate_part(live,kernel,part.document_id));
        require(session.revision()==stable_revision,"Stable frame regeneration created an Undo step");
        require(session.calculated_boundaries().back().source_fingerprint==fingerprint,"Stable frame regenerated different inputs");
        require(session.undo(),"Frame-only regeneration was not undoable");
        require(session.calculated_boundaries().back().source_fingerprint==initial.back().source_fingerprint,"Undo lost original calculation");
        require(session.redo(),"Frame-only regeneration was not redoable");
        require(session.calculated_boundaries().back().source_fingerprint==fingerprint,"Redo lost resolved calculation");
    }
}
void verify_history_boundary_placement_isolation(
        const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{20,16,12});
    auto datum_sketch=sketcher::Sketch::create_default();
    auto datum=document::PartDocument::create_feature_container(
        datum_sketch.id);
    datum.feature.type=document::FeatureType::Plane;
    datum_sketch.owner_container_id=datum.id;
    auto attached=test::rectangular_feature(part,{4,4,4});
    const auto face_key=test::profile_key(part,stock,"x_max");
    document::ConstructionReference face{{},stock.id,face_key};
    face.supports_offset=true;
    face.orientation_role="front";
    face.orientation_drives_rotation=true;
    attached.placement.references={face};
    part.history={stock,datum,attached};
    part.sketches.push_back(datum_sketch);
    document::BodyHistoryGraph graph;
    const auto body_id=graph.create_body("Boundary placement");
    graph.insert({document::PartHistoryKind::Feature,stock.id});
    graph.insert({document::PartHistoryKind::Feature,datum.id});
    graph.insert({document::PartHistoryKind::Feature,attached.id});
    graph.set_history_cursor(body_id,graph.find(body_id)->entries.size());
    part.set_body_history(std::move(graph));

    auto calculated=workspace::calculate_part_with_resolved_references(
        kernel,part);
    require(calculated.back().calculation_errors.empty()&&
        part.history[2].placement.reference_valid,
        "Boundary placement fixture did not calculate");
    const auto identity=kernel::HistoryReferenceIdentity{
        stock.id,face_key,std::string{}};
    const auto& stock_boundary=calculated.back().body_boundaries.at(
        body_id)[1];
    require(stock_boundary.history_reference_coverage.contains(identity),
        "Exact placement input boundary was not retained");
    const auto requested=[&](const auto& reference) {
        return reference.owner_id==stock.id&&
            reference.semantic_key==face_key&&
            reference.instance_path.empty();
    };
    require(!stock_boundary.mesh.original_references.triangle_references.
            empty()&&std::ranges::all_of(
                stock_boundary.mesh.original_references.triangle_references,
                requested)&&std::ranges::all_of(
                stock_boundary.mesh.original_references.edges,
                [&](const auto& edge){return requested(edge.reference);})&&
            std::ranges::all_of(
                stock_boundary.mesh.original_references.points,
                [&](const auto& point){return requested(point.reference);})&&
            std::ranges::all_of(
                stock_boundary.mesh.original_references.axes,
                [&](const auto& axis){return requested(axis.reference);}),
        "Exact placement packet retained unrelated reference geometry");
    require(stock_boundary.mesh.triangles.empty(),
        "Exact placement packet retained an intermediate display mesh");
    require(stock_boundary.kernel_shape.empty(),
        "Exact placement packet retained an intermediate B-Rep archive");
    const auto stable=part.history[2].placement;

    auto poisoned=calculated;
    std::size_t changed_faces{};
    for(auto& reference:poisoned.back().mesh.original_references.
            triangle_references)
        if(reference.owner_id==stock.id&&
           reference.semantic_key==face_key&&reference.surface) {
            auto surface=std::make_shared<kernel::SurfaceGeometry>(
                *reference.surface);
            surface->reversed=!surface->reversed;
            reference.surface=std::move(surface);
            ++changed_faces;
        }
    require(changed_faces>0,
        "Boundary placement fixture has no final source face");
    auto final_driven=part;
    final_driven.resolve_constructions(
        poisoned.back().mesh.original_references);
    require(final_driven.history[2].placement!=stable,
        "Final-face side perturbation did not exercise placement orientation");

    auto exact=part;
    auto repeated=workspace::calculate_part_with_resolved_references(
        kernel,exact,&poisoned);
    require(exact.history[2].placement==stable,
        "Later final geometry changed an earlier placement input");
    const auto once=exact.history[2].placement;
    repeated=workspace::calculate_part_with_resolved_references(
        kernel,exact,&repeated);
    require(exact.history[2].placement==once,
        "Exact boundary placement changed on repeated regeneration");

    std::vector<kernel::BodyResult> reopened_boundaries;
    auto reopened=document::PartDocument::from_serialized(
        part.serialized(calculated),&reopened_boundaries);
    require(reopened_boundaries.back().body_boundaries.at(body_id)[1].
        history_reference_coverage.empty(),
        "Disposable boundary coverage leaked into native storage");
    auto reopened_calculated=
        workspace::calculate_part_with_resolved_references(
            kernel,reopened,&reopened_boundaries);
    require(reopened.history[2].placement==stable&&
        reopened_calculated.back().body_boundaries.at(body_id)[1].
            history_reference_coverage.contains(identity),
        "Save/reopen did not rebuild the exact placement boundary");

    const auto native_path=std::filesystem::temp_directory_path()/
        ("zima-exact-reference-"+part.document_id+".prtz");
    require(!std::filesystem::exists(native_path),"Native reference test path is already occupied");
    part.save(native_path,calculated);
    std::vector<kernel::BodyResult> native_boundaries;
    auto native_document=document::PartDocument::load(native_path,&native_boundaries);
    std::filesystem::remove(native_path);
    require(native_boundaries[1].history_reference_coverage.empty(),
        "Disposable calculation proof was persisted as authoritative geometry");
    kernel::OcctKernel cold_native_kernel;
    const auto rebuilt=workspace::calculate_part_with_resolved_references(
        cold_native_kernel,native_document,&native_boundaries);
    require(native_document.history[2].placement==stable&&
        rebuilt.back().body_boundaries.at(body_id)[1].history_reference_coverage.contains(identity),
        "Native file reopen did not reconstruct the exact historical placement input");

    std::vector<kernel::BodyResult> cold_boundaries;
    auto cold_document=document::PartDocument::from_serialized(
        part.serialized(calculated),&cold_boundaries);
    auto archived_local=cold_boundaries.back().body_boundaries.at(
        body_id).get();
    std::size_t reversed_faces{};
    for(auto& reference:archived_local[1].mesh.original_references.
            triangle_references)
        if(reference.owner_id==stock.id&&
           reference.semantic_key==face_key&&reference.surface) {
            auto surface=std::make_shared<kernel::SurfaceGeometry>(
                *reference.surface);
            surface->reversed=!surface->reversed;
            reference.surface=std::move(surface);
            ++reversed_faces;
        }
    require(reversed_faces>0,
        "Cold boundary fixture has no archived oriented face");
    cold_boundaries.back().body_boundaries.at(body_id)=archived_local;
    document::HistoryReferenceViews archived_views;
    auto& archived_view=archived_views[attached.id];
    archived_view.owners.emplace(stock.id,std::string{});
    archived_view.geometry=
        archived_local[1].mesh.original_references;
    cold_document.resolve_constructions(
        cold_boundaries.back().mesh.original_references,archived_views);
    const auto archived_frame=cold_document.history[2].placement;
    require(archived_frame!=stable,
        "Cold boundary fixture did not distinguish its archived face side");
    workspace::Workspace cold_live;
    cold_live.add_part(cold_document,std::move(cold_boundaries));
    kernel::OcctKernel cold_kernel;
    static_cast<void>(workspace::regenerate_part(cold_live,cold_kernel,
        cold_document.document_id));
    const auto* cold_state=cold_live.open_part(cold_document.document_id);
    require(cold_state&&cold_state->session.document().history[2].placement==
            archived_frame,
        "Cold regeneration replaced an unchanged archived reference frame");
    static_cast<void>(cold_state->session.document().serialized(
        cold_state->session.calculated_boundaries()));

    auto changed=part;
    test::resize_rectangular_feature(changed,changed.history[0],
        {24,16,12});
    workspace::Workspace live;
    live.add_part(changed,calculated);
    auto* state=live.open_part(changed.document_id);
    static_cast<void>(workspace::regenerate_part(
        live,kernel,changed.document_id));
    const auto moved=state->session.document().history[2].placement;
    require(moved.reference_valid&&moved!=stable,
        "A changed preceding source did not update placement");
    const auto revision=state->session.revision();
    static_cast<void>(workspace::regenerate_part(
        live,kernel,changed.document_id));
    require(state->session.revision()==revision&&
        state->session.document().history[2].placement==moved,
        "Stable boundary regeneration created a transaction or moved placement");
    require(state->session.undo()&&
        state->session.document().history[2].placement==stable&&
        state->session.redo()&&
        state->session.document().history[2].placement==moved,
        "Boundary placement Undo/Redo lost either resolved frame");
}
void verify_edge_treatment_preserves_history_boundary_placement(
        const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{20,16,12});
    auto attached=test::rectangular_feature(part,{4,4,4});
    const auto face_key=test::profile_key(part,stock,"x_max");
    document::ConstructionReference face{{},stock.id,face_key};
    face.supports_offset=true;
    face.orientation_role="front";
    face.orientation_drives_rotation=true;
    attached.placement.references={face};
    part.history={stock,attached};
    document::BodyHistoryGraph graph;
    const auto body_id=graph.create_body("Treatment boundary placement");
    graph.insert({document::PartHistoryKind::Feature,stock.id});
    graph.insert({document::PartHistoryKind::Feature,attached.id});
    graph.set_history_cursor(body_id,graph.find(body_id)->entries.size());
    part.set_body_history(std::move(graph));

    auto calculated=workspace::calculate_part_with_resolved_references(
        kernel,part);
    require(calculated.back().calculation_errors.empty()&&
            part.history[1].placement.reference_valid,
        "Treatment placement fixture did not calculate");
    const auto stable=part.history[1].placement;

    auto poisoned=calculated;
    std::size_t changed_faces{};
    for(auto& reference:poisoned.back().mesh.original_references.
            triangle_references)
        if(reference.owner_id==stock.id&&
           reference.semantic_key==face_key&&reference.surface) {
            auto surface=std::make_shared<kernel::SurfaceGeometry>(
                *reference.surface);
            surface->reversed=!surface->reversed;
            reference.surface=std::move(surface);
            ++changed_faces;
        }
    require(changed_faces>0,
        "Treatment fixture has no final source face to perturb");
    auto final_driven=part;
    final_driven.resolve_constructions(
        poisoned.back().mesh.original_references);
    require(final_driven.history[1].placement!=stable,
        "Treatment fixture did not distinguish final and history boundaries");

    const kernel::ViewerEdge* selected{};
    double longest{};
    for(const auto& edge:calculated.back().mesh.edges) {
        if(!edge.reference.valid()||!edge.reference.instance_path.empty()||
           edge.points.size()!=2)continue;
        const auto& a=edge.points[0];const auto& b=edge.points[1];
        const auto length=std::sqrt(
            (a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+
            (a.z-b.z)*(a.z-b.z));
        if(length>longest){longest=length;selected=&edge;}
    }
    require(selected,"Treatment fixture has no straight input edge");
    auto fillet=document::PartDocument::create_fillet_container(
        {selected->reference});
    fillet.edge_treatment.primary_size=.25;
    fillet.edge_treatment.calculation_method=
        document::EdgeTreatmentParameters::CalculationMethod::Zima;
    const auto fillet_id=fillet.id;

    workspace::Workspace live;
    live.add_part(part,std::move(poisoned));
    require(workspace::commit_edge_treatment(live,kernel,part.document_id,
            std::move(fillet),workspace::EdgeTreatmentEditMode::Create),
        "Treatment fixture did not commit");
    const auto* state=live.open_part(part.document_id);
    require(state&&state->session.document().history[1].placement==stable,
        "Edge treatment resolved an older placement from final geometry");
    require(state->session.document().find_container(fillet_id)&&
            state->session.calculated_boundaries().back().calculation_errors.
                empty(),
        "Edge treatment failed after exact-boundary placement resolution");
}
void verify_recovery_policy(const kernel::OcctKernel& kernel){
    auto part=document::PartDocument::create_default();
    auto box=zima::test::rectangular_feature(part,{10,10,10});
    auto broken=document::PartDocument::create_extrusion_container("missing-profile");
    broken.extrusion.sketch_id="missing-profile";part.history={box,broken};
    const auto recovered=workspace::calculate_part(kernel,part);
    near(measured_volume(kernel,recovered.back()),1000,"Recovery erased valid input geometry");
    require(recovered.back().calculation_errors.contains(broken.id),"Recovery lost the failed feature owner");
    workspace::PartCalculationPolicy policy{true,part.document_id,0};
    static_cast<void>(workspace::calculate_part(kernel,part,nullptr,policy));
    policy.edited_history_limit=1;
    fails([&]{static_cast<void>(workspace::calculate_part(kernel,part,nullptr,policy));},"Editing a failed feature did not reject calculation");
    policy.edited_history_limit.reset();
    fails([&]{static_cast<void>(workspace::calculate_part(kernel,part,nullptr,policy));},"Creation accepted a failed calculation");
    policy.edited_history_limit=0;policy.edited_document_id="another-part";
    fails([&]{static_cast<void>(workspace::calculate_part(kernel,part,nullptr,policy));},"Another document inherited rollback error filtering");
    workspace::Workspace live;live.add_part(part,recovered);
    const auto generation=live.open_part(part.document_id)->session.data_generation();
    fails([&]{static_cast<void>(workspace::regenerate_part(live,kernel,part.document_id,policy));},"Strict regeneration unexpectedly committed");
    require(live.open_part(part.document_id)->session.data_generation()==generation,"Rejected regeneration changed the session");
    static_cast<void>(workspace::regenerate_part(live,kernel,part.document_id));
    near(measured_volume(kernel,live.open_part(part.document_id)->session.calculated_boundaries().back()),1000,"Explicit recovery lost valid geometry");
    fails([&]{static_cast<void>(workspace::regenerate_part(live,kernel,"missing"));},"Missing Part was accepted");
}
void verify_deferred_history_boundary(const kernel::OcctKernel& kernel){
    auto part=document::PartDocument::create_default();
    auto first=zima::test::rectangular_feature(part,{10,10,10});
    auto second=zima::test::rectangular_feature(part,{6,6,6});second.placement.x=4;
    auto third=zima::test::rectangular_feature(part,{4,4,4});third.placement.x=-4;
    part.history={first,second,third};
    document::BodyHistoryGraph graph;
    static_cast<void>(graph.create_body("Deferred history"));
    for(const auto& feature:part.history)
        graph.insert({document::PartHistoryKind::Feature,feature.id});
    part.set_body_history(std::move(graph));
    auto complete=workspace::calculate_part(kernel,part);
    while(const auto deferred=workspace::deferred_part_history_boundary(
            part,complete))
        require(workspace::complete_part_history_boundary(
            kernel,part,complete,*deferred),
            "History fixture could not complete its baseline boundary");
    require(complete.size()==3&&std::ranges::all_of(complete,[](const auto& boundary) {
        return !boundary.mesh.triangles.empty();
    }),"History fixture did not start with complete boundaries");

    auto edited=part;
    zima::test::resize_rectangular_feature(edited,edited.history.front(),{12,10,10});
    auto policy=workspace::feature_definition_calculation_policy(
        part,complete,first.id);
    auto deferred=workspace::calculate_part(kernel,edited,&complete,policy);
    require(deferred.size()==complete.size()&&
        deferred[1].mesh.triangles.empty()&&
        !deferred.back().mesh.triangles.empty(),
        "Existing feature edit did not prioritize the final boundary");
    require(workspace::deferred_part_history_boundary(edited,deferred)==1,
        "Idle completion did not identify the first deferred boundary");
    const auto final_volume=measured_volume(kernel,deferred.back());
    const auto final_fingerprint=deferred.back().source_fingerprint;
    const auto final_ids=face_ids(deferred.back().mesh);

    auto cursor_calculation_document=edited;
    cursor_calculation_document.set_history_cursor(2);
    const auto cursor_calculated=workspace::calculate_part_with_resolved_references(
        kernel,cursor_calculation_document,&complete,policy);
    const auto active_body=cursor_calculation_document.body_history.
        active_body_id();
    const auto retained=cursor_calculated.back().body_boundaries.find(
        active_body);
    require(retained!=cursor_calculated.back().body_boundaries.end()&&
            cursor_calculated.size()==2&&retained->second.size()==2&&
            !retained->second[1].mesh.triangles.empty()&&
            !cursor_calculated.back().mesh.triangles.empty(),
        "Calculation at a history cursor did not publish its visible Body");
    std::vector<kernel::BodyResult> reopened_cursor_boundaries;
    const auto reopened_cursor=document::PartDocument::from_serialized(
        cursor_calculation_document.serialized(cursor_calculated),
        &reopened_cursor_boundaries);
    document::DocumentSession reopened_cursor_session(
        reopened_cursor,std::move(reopened_cursor_boundaries));
    require(!reopened_cursor_session.body_context_mesh().triangles.empty(),
        "Save/reopen lost the calculated Body visible at the history cursor");

    {
        workspace::Workspace cursor_live;
        cursor_live.add_part(edited,deferred);
        auto* cursor_state=cursor_live.open_part(edited.document_id);
        const auto body_id=
            cursor_state->session.document().body_history.active_body_id();
        const auto revision=cursor_state->session.revision();
        const auto change=workspace::set_body_history_cursor(
            cursor_live,kernel,edited.document_id,2,body_id);
        require(change.changed&&change.boundary_materialized&&
            cursor_state->session.revision()==revision+1&&
            !cursor_state->session.body_context_mesh().triangles.empty(),
            "History cursor did not materialize its exact visible Body");
        near(measured_volume(kernel,cursor_state->session.calculated_boundaries().back()),1236,
            "Cursor material differs from independently expected box union");
        require(cursor_state->session.calculated_boundaries().size()==2&&
                measured_volume(kernel,cursor_state->session.calculated_boundaries().back())==
                    measured_volume(kernel,cursor_calculated.back())&&
                face_ids(cursor_state->session.calculated_boundaries().back().mesh)==
                    face_ids(cursor_calculated.back().mesh),
            "History cursor did not publish its exact prefix result");
        const auto generation=cursor_state->session.data_generation();
        const auto* allocation=
            cursor_state->session.calculated_boundaries().data();
        const auto same=workspace::set_body_history_cursor(
            cursor_live,kernel,edited.document_id,2,body_id);
        require(!same.changed&&!same.boundary_materialized&&
            cursor_state->session.data_generation()==generation&&
            cursor_state->session.calculated_boundaries().data()==allocation,
            "Unchanged history cursor recalculated or created a transaction");
        require(cursor_state->session.undo()&&
                cursor_state->session.document().body_history.find(body_id)->
                    cursor==3&&
                cursor_state->session.redo()&&
                cursor_state->session.document().body_history.find(body_id)->
                    cursor==2&&
                !cursor_state->session.body_context_mesh().triangles.empty(),
            "History cursor Undo/Redo lost the materialized Body");
    }

    workspace::Workspace live;live.add_part(edited,std::move(deferred));
    auto* state=live.open_part(edited.document_id);
    const auto revision=state->session.revision();
    const auto generation=state->session.data_generation();
    const auto authored=state->session.document().serialized();
    const auto* document_address=&state->session.document();
    const auto* container_address=state->session.document().find_container(first.id);
    const bool undo_before=state->session.can_undo();
    require(!state->session.is_dirty(),
        "Fresh deferred-boundary fixture unexpectedly started dirty");
    require(workspace::materialize_part_history_input_boundary(
        live,kernel,edited.document_id,third.id),
        "Deferred input boundary was not materialized for Properties");
    require(!state->session.calculated_boundaries()[1].mesh.triangles.empty(),
        "Materialized rollback boundary has no viewer geometry");
    require(state->session.revision()==revision&&
        state->session.can_undo()==undo_before&&
        state->session.document().serialized()==authored&&
        !state->session.is_dirty(),
        "Boundary materialization changed authored history, Undo or dirty state");
    require(&state->session.document()==document_address&&
        state->session.document().find_container(first.id)==container_address,
        "Cache-only boundary materialization invalidated editor document pointers");
    require(state->session.data_generation()==generation+1,
        "Published rollback cache did not advance its data generation");
    require(measured_volume(kernel,state->session.calculated_boundaries().back())==final_volume&&
        state->session.calculated_boundaries().back().source_fingerprint==final_fingerprint&&
        face_ids(state->session.calculated_boundaries().back().mesh)==final_ids,
        "Boundary materialization changed the final calculated result");
    const auto completed_generation=state->session.data_generation();
    require(!workspace::materialize_part_history_input_boundary(
            live,kernel,edited.document_id,third.id)&&
        state->session.data_generation()==completed_generation,
        "Complete rollback boundary was calculated or published twice");
    auto background_candidate=state->session.calculated_boundaries();
    require(workspace::complete_part_history_boundary(
            kernel,state->session.document(),background_candidate,1)&&
        !workspace::deferred_part_history_boundary(
            state->session.document(),background_candidate)&&
        measured_volume(kernel,background_candidate.back())==final_volume&&
        face_ids(background_candidate.back().mesh)==final_ids,
        "Private idle completion changed the final result or left a deferred row");
}
void verify_failed_source_reference_is_reported_downstream(
        const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{20,20,20});
    const kernel::EdgeReference edge{stock.id,test::profile_key(part,stock,
        "edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}};
    auto fillet=document::PartDocument::create_fillet_container({edge});
    fillet.edge_treatment.primary_size=2;
    part.history={stock,fillet};
    const auto rounded=workspace::calculate_part(kernel,part);
    const auto generated_face=std::ranges::find_if(
        rounded.back().mesh.original_references.triangle_references,
        [&](const auto& face) {return face.owner_id==fillet.id;});
    require(generated_face!=rounded.back().mesh.original_references.
            triangle_references.end(),
        "Failed-reference fixture has no Fillet output face");

    auto attached=test::rectangular_feature(part,{2,2,2});
    attached.placement.references={{{},generated_face->owner_id,
        generated_face->semantic_key}};
    part.history.push_back(attached);
    document::BodyHistoryGraph graph;
    const auto body_id=graph.create_body("Failed reference");
    for(const auto& feature:part.history)
        graph.insert({document::PartHistoryKind::Feature,feature.id});
    graph.set_history_cursor(body_id,graph.find(body_id)->entries.size());
    part.set_body_history(std::move(graph));
    auto calculated=workspace::calculate_part_with_resolved_references(
        kernel,part);
    require(calculated.back().calculation_errors.empty()&&
            part.history.back().placement.reference_valid,
        "Failed-reference fixture did not calculate initially");

    auto changed=part;
    auto source_sketch=std::ranges::find(changed.sketches,
        stock.extrusion.sketch_id,&sketcher::Sketch::id);
    require(source_sketch!=changed.sketches.end(),
        "Failed-reference fixture lost its source Sketch");
    auto circle=sketcher::Sketch::create_default();
    circle.id=source_sketch->id;
    circle.owner_container_id=stock.id;
    static_cast<void>(circle.add_circle(0,0,8));
    *source_sketch=std::move(circle);
    const auto policy=workspace::feature_definition_calculation_policy(
        part,calculated,stock.id);
    auto failed=workspace::calculate_part_with_resolved_references(
        kernel,changed,&calculated,policy);
    const auto& errors=failed.back().calculation_errors;
    require(!errors.contains(stock.id)&&errors.contains(fillet.id)&&
            !errors.contains(attached.id)&&!failed.back().mesh.triangles.empty(),
        "A missing Fillet reference incorrectly invalidated the retained dependent feature");
    require(!changed.history.back().placement.reference_valid&&
            changed.history.back().placement.references.front().owner_id==
                fillet.id&&
            changed.history.back().placement.references.front().semantic_key==
                generated_face->semantic_key,
        "A missing dependent reference was retargeted or removed instead of becoming unresolved");

    auto repaired=changed;
    *std::ranges::find(repaired.sketches,stock.extrusion.sketch_id,
        &sketcher::Sketch::id)=*std::ranges::find(part.sketches,
            stock.extrusion.sketch_id,&sketcher::Sketch::id);
    const auto recovered=workspace::calculate_part_with_resolved_references(
        kernel,repaired,&failed);
    require(recovered.back().calculation_errors.empty()&&
            repaired.history.back().placement.reference_valid,
        "A dependent reference did not recover when its source geometry returned");
}
void verify_independent_history_continues_after_failure(
        const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{10,10,10});
    auto broken=test::rectangular_feature(part,{4,4,4});
    broken.extrusion.sketch_id="missing-profile";
    part.history={stock,broken};
    auto failed=workspace::calculate_part_with_resolved_references(kernel,part);
    require(failed.size()==2&&
            failed.back().calculation_errors.contains(broken.id),
        "Broken-history fixture did not retain its failed container");
    near(measured_volume(kernel,failed.back()),1000,
        "Failed container changed its last valid Body");

    auto continued=part;
    auto cut=test::rectangular_feature(continued,{2,2,2});
    cut.combine_mode=document::CombineMode::Subtract;
    continued.history.push_back(cut);
    auto calculated=workspace::calculate_part_with_resolved_references(
        kernel,continued,&failed);
    require(calculated.size()==3&&
            calculated.back().calculation_errors.contains(broken.id)&&
            !calculated.back().calculation_errors.contains(cut.id),
        "Independent container did not continue after a failed predecessor");
    near(measured_volume(kernel,calculated.back()),992,
        "Independent downstream Cut was not applied to the last valid Body");

    std::vector<kernel::BodyResult> reopened_boundaries;
    auto reopened=document::PartDocument::from_serialized(
        continued.serialized(calculated),&reopened_boundaries);
    auto regenerated=workspace::calculate_part_with_resolved_references(
        kernel,reopened,&reopened_boundaries);
    require(regenerated.back().calculation_errors.contains(broken.id)&&
            !regenerated.back().calculation_errors.contains(cut.id),
        "Save/reopen changed failed-history continuation");
    near(measured_volume(kernel,regenerated.back()),992,
        "Save/reopen lost the independent downstream result");

    workspace::Workspace live;
    live.add_part(part,std::move(failed));
    auto* state=live.open_part(part.document_id);
    state->session.commit(continued,std::move(calculated));
    require(state->session.undo(),
        "Failed-history continuation could not be undone");
    near(measured_volume(kernel,state->session.calculated_boundaries().back()),
        1000,"Undo did not restore the failed predecessor boundary");
    require(state->session.redo(),
        "Failed-history continuation could not be redone");
    near(measured_volume(kernel,state->session.calculated_boundaries().back()),
        992,"Redo did not restore the independent downstream result");

    auto related=part;
    related.relations="marker = 1\n";
    workspace::Workspace related_live;
    related_live.add_part(related,
        workspace::calculate_part_with_resolved_references(kernel,related));
    auto* related_state=related_live.open_part(related.document_id);
    auto edited=related_state->session.document();
    test::resize_rectangular_feature(edited,edited.history.front(),{12,10,10});
    related_state->session.commit(
        std::move(edited),related_state->session.calculated_boundaries());
    static_cast<void>(workspace::regenerate_part(
        related_live,kernel,related.document_id));
    require(related_state->session.calculated_boundaries().back().
                calculation_errors.contains(broken.id)&&
            related_state->session.document().user_parameters.at("marker")=="1",
        "Relations blocked regeneration around an existing failed container");
    near(measured_volume(kernel,
            related_state->session.calculated_boundaries().back()),1200,
        "Valid history did not regenerate before an existing failed container");
    std::vector<kernel::BodyResult> related_reopened_boundaries;
    const auto related_reopened=document::PartDocument::from_serialized(
        related_state->session.document().serialized(
            related_state->session.calculated_boundaries()),
        &related_reopened_boundaries);
    require(related_reopened.find_container(broken.id)&&
            related_reopened_boundaries.back().calculation_errors.
                contains(broken.id),
        "An existing failed container could not be saved and reopened");
}
void verify_valid_reference_across_failed_history(const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{10,10,10});part.history={stock};
    auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
    const auto corner=upper_corner(cache.back().mesh.original_references,stock.id);
    auto broken=test::rectangular_feature(part,{4,4,4});broken.extrusion.sketch_id="missing-profile";
    auto sketch=sketcher::Sketch::create_default();
    auto owner=document::PartDocument::create_sketch_container();
    owner.feature.sketch_id=sketch.id;owner.placement.references={reference_to(corner)};
    sketch.owner_container_id=owner.id;sketch.plane_reference_owner_id=owner.container_origin.id;
    part.sketches.push_back(sketch);part.history={stock,broken,owner};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Reference across failure");
    for(const auto& feature:part.history)graph.insert({document::PartHistoryKind::Feature,feature.id});
    graph.set_history_cursor(body,3);part.set_body_history(graph);
    workspace::Workspace live;
    for(unsigned step=0;step<3;++step) {
        test::resize_rectangular_feature(part,part.history.front(),{10.+2*step,10,10});
        cache=workspace::calculate_part_with_resolved_references(kernel,part,&cache);
        require(cache.back().calculation_errors.contains(broken.id)&&part.history.back().placement.reference_valid,
            "An unrelated failed predecessor invalidated a Sketch reference to a surviving earlier source");
        require(part.history.back().placement.references==owner.placement.references,"Surviving source identity changed");
        near(part.history.back().placement.x,5.+step,"Sketch did not follow the surviving source through failed history");
        near(part.sketches.back().resolved_origin.x,5.+step,"Owned Sketch frame did not follow the valid placement");
        part=document::PartDocument::from_serialized(part.serialized(cache),&cache);
        require(part.history.back().placement.reference_valid,"Save/reopen invalidated the independent Sketch");
        if(!step)live.add_part(part,cache);else live.open_part(part.document_id)->session.commit(part,cache);
    }
    auto& session=live.open_part(part.document_id)->session;
    require(session.undo()&&session.document().history.back().placement.reference_valid,"Undo lost valid Sketch placement");
    near(session.document().history.back().placement.x,6,"Undo lost the earlier Sketch frame");
    require(session.redo()&&session.document().history.back().placement.reference_valid,"Redo lost valid Sketch placement");
    near(session.document().history.back().placement.x,7,"Redo lost the current Sketch frame");
}
void verify_failed_predecessor_rollback_remains_editable(
        const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{20,20,20});
    const kernel::EdgeReference stock_edge{stock.id,
        test::profile_key(part,stock,
            "edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}};
    auto first=document::PartDocument::create_fillet_container({stock_edge});
    first.edge_treatment.primary_size=2.;
    first.edge_treatment.calculation_method=
        document::EdgeTreatmentParameters::CalculationMethod::Zima;
    part.history={stock,first};
    const auto first_calculated=workspace::calculate_part(kernel,part);
    require(first_calculated.back().calculation_errors.empty(),
        "Failed-predecessor fixture could not calculate its first Fillet");

    std::optional<document::HistoryContainer> second;
    std::vector<kernel::BodyResult> complete;
    for(const auto& edge:first_calculated.back().mesh.edges) {
        if(edge.reference.owner_id!=first.id)continue;
        auto candidate=document::PartDocument::create_fillet_container(
            {edge.reference});
        candidate.edge_treatment.primary_size=.4;
        candidate.edge_treatment.calculation_method=
            document::EdgeTreatmentParameters::CalculationMethod::Zima;
        auto candidate_part=part;
        candidate_part.history.push_back(candidate);
        auto candidate_calculated=workspace::calculate_part(
            kernel,candidate_part,&first_calculated);
        if(candidate_calculated.back().calculation_errors.empty()) {
            second=std::move(candidate);
            part=std::move(candidate_part);
            complete=std::move(candidate_calculated);
            break;
        }
    }
    require(second&&complete.size()==3,
        "Failed-predecessor fixture found no dependent Fillet edge");
    const auto second_route=second->edge_treatment.routes;

    auto failed=part;
    failed.history[1].edge_treatment.primary_size=1000.;
    auto failed_calculated=workspace::calculate_part(
        kernel,failed,&complete);
    require(failed_calculated.back().calculation_errors.contains(first.id)&&
            failed_calculated.back().calculation_errors.contains(second->id),
        "Invalid first Fillet did not mark its dependent Fillet invalid");

    workspace::Workspace live;
    live.add_part(failed,std::move(failed_calculated));
    auto* state=live.open_part(failed.document_id);
    const auto revision=state->session.revision();
    const auto generation=state->session.data_generation();
    const auto authored=state->session.document().serialized();
    const auto rollback=state->session.rollback_boundary(second->id);
    require(rollback&&rollback->input_body&&
            rollback->input_body->calculation_errors.contains(first.id)&&
            !rollback->input_body->mesh.triangles.empty(),
        "Dependent Fillet lost the cached last-valid rollback Body");
    require(!workspace::materialize_part_history_input_boundary(
            live,kernel,failed.document_id,second->id),
        "Invalid predecessor unexpectedly materialized an exact rollback Body");
    require(state->session.revision()==revision&&
            state->session.data_generation()==generation&&
            state->session.document().serialized()==authored&&
            state->session.document().find_container(second->id)->
                edge_treatment.routes==second_route,
        "Opening a dependent invalid Fillet changed its authored state or cache");
    require(document::current_treatment_selection_wire(
            state->session.document().find_container(second->id)->
                edge_treatment,0,std::nullopt,rollback->input_body->mesh).empty(),
        "Dependent invalid Fillet guessed a replacement edge on the last-valid Body");
}
void verify_failed_treatment_keeps_complete_route(const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{20,20,20});
    part.history={stock};
    auto calculated=workspace::calculate_part(kernel,part);
    require(!calculated.empty()&&calculated.back().mesh.edges.size()>1,
        "Failed-route fixture requires two native input edges");
    const auto first=calculated.back().mesh.edges[0];
    const auto second=calculated.back().mesh.edges[1];
    auto fillet=document::PartDocument::create_fillet_container({first.reference,second.reference});
    fillet.edge_treatment.primary_size=1000.;
    part.history.push_back(fillet);
    // Model the compact input packet after unsuccessful construction: it
    // contains one current member but is not proof of deletion of the other.
    calculated.back().mesh.edges={first};
    calculated.back().mesh.original_references.edges.clear();
    auto failed=calculated.back();
    failed.calculation_errors[fillet.id]="Fillet construction failed";
    calculated.push_back(std::move(failed));
    const auto authored=part.serialized();
    const auto count=kernel::body_calculation_count.load();
    require(!workspace::refresh_edge_treatment_references(part,calculated)&&
            part.serialized()==authored&&kernel::body_calculation_count.load()==count,
        "Failed construction silently shortened the authored route or calculated geometry");
    // Actual native reference loss retains the established repair policy,
    // even when the remaining sharp route cannot currently be constructed.
    calculated.front().kernel_edges=std::vector<kernel::BodyResult::KernelBinding<kernel::EdgeReference>>{
        {"",first.reference}};
    require(workspace::refresh_edge_treatment_references(part,calculated)&&
            part.find_container(fillet.id)->edge_treatment.routes==
                std::vector<std::vector<kernel::EdgeReference>>{{first.reference}}&&
            kernel::body_calculation_count.load()==count,
        "Failure protection disabled successful partial-route repair");
}
void verify_zima_edge_treatment_dependent_cut_identity(
        const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{20,20,20});
    const kernel::EdgeReference stock_edge{stock.id,
        test::profile_key(part,stock,
            "edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}};
    auto fillet=document::PartDocument::create_fillet_container({stock_edge});
    fillet.edge_treatment.primary_size=2.;
    fillet.edge_treatment.calculation_method=
        document::EdgeTreatmentParameters::CalculationMethod::Zima;
    part.history={stock,fillet};
    auto calculated=workspace::calculate_part(kernel,part);
    require(calculated.size()==2&&
            calculated.back().calculation_errors.empty(),
        "Dependent-cut fixture could not calculate its ZIMA Fillet");
    const auto generated_edge=std::ranges::find_if(
        calculated.back().mesh.edges,[&](const auto& edge) {
            return edge.reference.owner_id==fillet.id&&
                edge.edge_treatment_endpoint_references.size()==2;
        });
    require(generated_edge!=calculated.back().mesh.edges.end(),
        "ZIMA Fillet exposed no generated edge with stable endpoints");
    const auto endpoint=generated_edge->edge_treatment_endpoint_references.front();
    const auto generated_point=std::ranges::find(
        calculated.back().mesh.original_references.points,endpoint,
        &kernel::ViewerPoint::reference);
    require(generated_point!=
            calculated.back().mesh.original_references.points.end(),
        "ZIMA Fillet endpoint is absent from reference geometry");

    auto cut=test::rectangular_feature(part,{2,2,2});
    cut.combine_mode=document::CombineMode::Subtract;
    cut.placement.references={reference_to(*generated_point)};
    const auto cut_reference=cut.placement.references.front();
    const auto cut_id=cut.id;
    part.history.push_back(cut);
    calculated=workspace::calculate_part_with_resolved_references(
        kernel,part,&calculated);
    require(calculated.size()==3&&
            calculated.back().calculation_errors.empty()&&
            part.find_container(cut_id)->placement.reference_valid&&
            part.find_container(cut_id)->placement.references.front()==
                cut_reference,
        "Cut could not consume the ZIMA Fillet endpoint identity");
    const auto initial_cut_z=part.find_container(cut_id)->placement.z;

    auto radius_edit=part;
    radius_edit.find_container(fillet.id)->edge_treatment.primary_size=3.;
    auto radius_calculated=workspace::calculate_part_with_resolved_references(
        kernel,radius_edit,&calculated);
    require(radius_calculated.back().calculation_errors.empty()&&
            radius_edit.find_container(cut_id)->placement.reference_valid&&
            radius_edit.find_container(cut_id)->placement.references.front()==
                cut_reference,
        "ZIMA Fillet radius edit replaced the dependent Cut reference");

    auto resized=radius_edit;
    test::resize_rectangular_feature(resized,*resized.find_container(stock.id),
        {20,20,24});
    auto resized_calculated=workspace::calculate_part_with_resolved_references(
        kernel,resized,&radius_calculated);
    require(resized_calculated.back().calculation_errors.empty()&&
            resized.find_container(cut_id)->placement.reference_valid&&
            resized.find_container(cut_id)->placement.references.front()==
                cut_reference&&
            std::abs(resized.find_container(cut_id)->placement.z-
                initial_cut_z)>1.,
        "Dependent Cut did not follow the regenerated ZIMA Fillet endpoint");

    document::DocumentSession session(radius_edit,radius_calculated);
    session.commit(resized,resized_calculated);
    require(session.undo()&&
            session.document().find_container(cut_id)->placement.reference_valid&&
            session.document().find_container(cut_id)->placement.references.front()==
                cut_reference,
        "Dependent Cut reference failed Undo after a ZIMA Fillet regeneration");
    require(session.redo()&&
            session.document().find_container(cut_id)->placement.reference_valid&&
            session.document().find_container(cut_id)->placement.references.front()==
                cut_reference&&
            session.calculated_boundaries().back().calculation_errors.empty(),
        "Dependent Cut reference failed Redo after a ZIMA Fillet regeneration");

    const auto path=std::filesystem::temp_directory_path()/
        ("zima-zima-fillet-dependent-cut-"+part.document_id+".prtz");
    session.document().save(path,session.calculated_boundaries());
    std::vector<kernel::BodyResult> saved;
    auto reopened=document::PartDocument::load(path,&saved);
    const auto cold=workspace::calculate_part_with_resolved_references(
        kernel,reopened,&saved);
    std::filesystem::remove(path);
    require(cold.size()==3&&cold.back().calculation_errors.empty()&&
            reopened.find_container(cut_id)->placement.reference_valid&&
            reopened.find_container(cut_id)->placement.references.front()==
                cut_reference,
        "Dependent Cut lost its ZIMA Fillet endpoint after save/reopen");
}
void verify_retained_edge_treatment_boundary(const kernel::OcctKernel& kernel){
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{10,10,10});
    auto fillet=document::PartDocument::create_fillet_container({{
        stock.id,test::profile_key(part,stock,
            "edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}}});
    fillet.edge_treatment.primary_size=1;
    auto cut=test::rectangular_feature(part,{2,2,2});
    cut.combine_mode=document::CombineMode::Subtract;
    part.history={stock,fillet,cut};
    auto complete=workspace::calculate_part(kernel,part);
    while(const auto deferred=workspace::deferred_part_history_boundary(
            part,complete))
        require(workspace::complete_part_history_boundary(
            kernel,part,complete,*deferred),
            "Edge-treatment fixture could not complete its baseline boundary");
    require(complete.size()==3&&std::ranges::all_of(complete,[](const auto& boundary) {
        return !boundary.mesh.triangles.empty();
    }),"Edge-treatment history fixture did not start with complete boundaries");

    auto edited=part;
    test::resize_rectangular_feature(edited,edited.history.front(),{12,10,10});
    const auto policy=workspace::feature_definition_calculation_policy(
        part,complete,stock.id);
    auto deferred=workspace::calculate_part(kernel,edited,&complete,policy);
    const auto reference=workspace::calculate_part(kernel,edited);
    // Fillet Properties consumes the complete preceding Body. Both its input
    // and identity-bearing output must survive final-first publication.
    require(deferred.size()==3&&
        !deferred[0].mesh.triangles.empty()&&!deferred[0].mesh.edges.empty()&&
        !deferred[1].mesh.triangles.empty()&&!deferred[1].mesh.edges.empty()&&
        !deferred.back().mesh.triangles.empty(),
        "Final-first edit lost the identity-bearing Fillet output");
    require(std::abs(measured_volume(kernel,deferred.back())-
            measured_volume(kernel,reference.back()))<1e-8,
        "Deferring an intermediate Fillet packet changed the final volume");
    require(face_ids(deferred.back().mesh)==face_ids(reference.back().mesh),
        "Deferring an intermediate Fillet packet changed final face identities");

    require(face_ids(deferred[1].mesh)==face_ids(reference[1].mesh),
        "Retained Fillet output changed its own face identities");
}
void verify_edge_treatment_end_face(const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    auto stock=test::rectangular_feature(part,{20,20,30});
    const kernel::EdgeReference edge{stock.id,test::profile_key(part,stock,
        "edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}};
    auto fillet=document::PartDocument::create_fillet_container({edge});
    fillet.edge_treatment.primary_size=2.;
    fillet.edge_treatment.calculation_method=
        document::EdgeTreatmentParameters::CalculationMethod::Zima;
    part.history={stock,fillet};
    const auto check_result=[&](const auto& boundaries,const char* message) {
        require(boundaries.size()==2 &&
                boundaries.back().calculation_errors.empty() &&
                std::ranges::any_of(boundaries.back().mesh.triangle_references,
                    [&](const auto& face){return face.owner_id==fillet.id;}),message);
        const double expected=20.*20.*30.-30.*(4.-std::acos(-1.));
        near(measured_volume(kernel,boundaries.back()),expected,
            "Fillet did not remove the expected volume");
    };
    const auto automatic=workspace::calculate_part(kernel,part);
    check_result(automatic,"Automatic ZIMA Fillet termination failed");

    auto stock_only=part;
    stock_only.history.pop_back();
    const auto stock_boundaries=workspace::calculate_part(kernel,stock_only);
    const auto& points=stock_boundaries.back().mesh.original_references.points;
    const auto vertex=std::ranges::find_if(points,[&](const auto& point) {
        return point.reference.owner_id==stock.id && point.reference.valid() &&
               std::abs(point.position.x-10.)<1e-8 &&
               std::abs(point.position.y+10.)<1e-8 &&
               std::abs(point.position.z-15.)<1e-8;
    });
    require(vertex!=points.end(),"Fillet fixture lost the exact upper route endpoint");
    auto& end=part.history.back().edge_treatment.route_end_faces.front();
    end.first={stock.id,test::profile_key(part,stock,"z_max"),{}};
    const auto incomplete=workspace::calculate_part(kernel,part);
    require(incomplete.back().calculation_errors.contains(fillet.id),
        "Explicit Fillet end face was accepted without a Cut endpoint");
    end.first_mode=document::EdgeTreatmentParameters::RouteEndMode::Cut;
    end.first_vertex=vertex->reference;
    const auto calculated=workspace::calculate_part(kernel,part);
    check_result(calculated,"ZIMA Fillet did not calculate with a persisted Cut endpoint");

    std::vector<kernel::BodyResult> restored;
    const auto reopened=document::PartDocument::from_serialized(part.serialized(calculated),&restored);
    const auto* reopened_fillet=reopened.find_container(fillet.id);
    require(reopened_fillet && reopened_fillet->edge_treatment.route_end_faces.front()==end,
        "Native Part lost the Fillet face, endpoint or Cut mode");
    check_result(restored,"Reopened ZIMA Fillet lost its calculated result");
    auto rejected=part;
    rejected.history.back().edge_treatment.calculation_method=
        document::EdgeTreatmentParameters::CalculationMethod::Occt;
    const auto occt=workspace::calculate_part(kernel,rejected);
    require(!occt.back().calculation_errors.empty(),
        "OCCT accepted a ZIMA-only endpoint-face definition");
}
void verify_assembly(const kernel::OcctKernel& kernel){
    auto part=document::PartDocument::create_default();
    auto box=zima::test::rectangular_feature(part,{10,10,10});part.history={box};
    workspace::Workspace live;live.add_part(part,workspace::calculate_part(kernel,part));
    auto assembly=assembly::AssemblyDocument::create_default();const auto id=assembly.document_id;
    live.add_assembly(assembly);
    const auto occurrence=live.insert_open_part(id,part.document_id,"source");
    live.activate(part.document_id);live.display_top_level(id);
    auto changed=part;zima::test::resize_rectangular_feature(changed,changed.history.front(),{20,10,10});
    live.open_part(part.document_id)->session.commit(changed,workspace::calculate_part(kernel,changed));
    near(measured_volume(kernel,live.open_assembly(id)->session.document().find_occurrence(occurrence)->calculated_source.get()),1000,"Source edit implicitly regenerated parent");
    workspace::regenerate_assembly(live,kernel,id);
    const auto* parent=live.open_assembly(id);
    near(measured_volume(kernel,parent->session.document().find_occurrence(occurrence)->calculated_source.get()),2000,"Explicit Assembly regeneration ignored unsaved Part");
    require(live.open_part(part.document_id)->session.is_dirty(),"Assembly regeneration saved a source document");
    require(live.active_document_id()==part.document_id&&live.displayed_document_id()==id,"Regeneration changed editing/display ownership");
    require(parent->session.document().components.size()==1&&parent->session.document().components.front().occurrence_id==occurrence,"Regeneration replaced occurrence identity");
    // A centered 2x20x40 cutter removes a 2x10x10 slice: 2000 - 200 = 1800.
    auto cut_model=parent->session.document();
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(-1,-10,1,10));
    auto cutter=document::PartDocument::create_extrusion_container(sketch.id);
    cutter.extrusion.extent_mode=document::ProfileExtentMode::Symmetric;
    cutter.extrusion.length_forward=20;cutter.extrusion.height=20;
    cutter.combine_mode=document::CombineMode::Subtract;
    cutter.placement.x=30;
    cutter.placement.references={{{},id+":origin","origin:point"}};
    sketch.owner_container_id=cutter.id;cut_model.sketches.push_back(sketch);
    assembly::AssemblyCut cut;cut.definition=cutter;cut.target_occurrence_ids={occurrence};cut_model.cuts.push_back(cut);
    workspace::calculate_resolved_assembly_cuts(kernel,cut_model);
    near(cut_model.cuts.front().definition.placement.x,0,"Assembly cutter reference was not resolved");
    near(measured_volume(kernel,cut_model.find_occurrence(occurrence)->calculated_source.get()),1800,"Assembly cutter volume is incorrect");
    near(measured_volume(kernel,live.open_part(part.document_id)->session.calculated_boundaries().back()),2000,"Assembly cutter modified its source Part");
    require(cut_model.cuts.front().input_component_bodies.contains(occurrence),"Cut lost the real rollback input");
    require(cut_model.cuts.front().definition.id==cutter.id,"Cut calculation changed feature identity");
}
}
int main(){try{
    if(std::getenv("ZIMA_VERIFY_FAILED_TREATMENT_ROUTE_ONLY")) {
        const kernel::OcctKernel kernel;
        verify_failed_treatment_keeps_complete_route(kernel);
        verify_failed_predecessor_rollback_remains_editable(kernel);
        verify_zima_edge_treatment_dependent_cut_identity(kernel);
        std::cout<<"Failed route retention, predecessor rollback and dependent Cut identity passed\n";
        return 0;
    }
    kernel::OcctKernel kernel;
    {
        kernel::ViewerReferenceGeometry geometry;
        geometry.edges.push_back({{{0,0,0},{10,0,0}},{"path","curve:segment:a:b",{}}});
        geometry.edges.push_back({{{10,0,0},{10,20,0}},{"path","curve:segment:b:c",{}}});
        geometry.points.push_back({{4,0,0},{"start","point",{}}});
        document::ConstructionReference path{{},"path",kernel::placement_route_key("curve:segment:a:b")};
        document::ConstructionReference start{{},"start","point"};
        start.station_mode=document::PlacementStationMode::Distance;
        start.offset=11.;
        document::Placement placement;
        placement.references={path,start};
        require(document::resolve_placement(placement,geometry),"Cannot resolve whole route placement");
        near(placement.x,10.,"Whole route did not pass the corner");
        near(placement.y,5.,"Whole route length from the anchor is incorrect");
        nlohmann::json saved=placement;
        auto reopened=saved.get<document::Placement>();
        require(reopened==placement,"Native station mode did not round trip");
        reopened.references[1].station_mode=document::PlacementStationMode::Fraction;
        reopened.references[1].offset=.5;
        require(document::resolve_placement(reopened,geometry),"Cannot resolve route fraction");
        near(reopened.y,7.,"Open-route fraction did not use the remainder after the anchor");
        reopened.references[1].station_mode=document::PlacementStationMode::Distance;
        reopened.references[1].offset=27.;
        require(!document::resolve_placement(reopened,geometry),"Out-of-range route station was accepted");
        near(reopened.y,7.,"Invalid station moved the last valid frame");
        geometry.vertices={{0,8,0},{0,8,1},{10,8,1}};
        geometry.triangles={0,1,2};
        geometry.triangle_references.push_back({"offset-plane","plane",{}});
        document::ConstructionReference plane{{},"offset-plane","plane",4.,true};
        auto intersect=placement;
        intersect.references={path,plane};
        intersect.x=5.;intersect.y=0.;
        require(document::resolve_placement(intersect,geometry),"Route and plane did not find the next span");
        near(intersect.x,10.,"Plane intersection did not stay on the route");
        near(intersect.y,12.,"Plane offset is wrong on the whole route");
        geometry.edges.push_back({{{10,20,0},{0,0,0}},{"path","curve:segment:c:a",{}}});
        reopened.references[1].station_mode=document::PlacementStationMode::Fraction;
        reopened.references[1].offset=1.;
        require(document::resolve_placement(reopened,geometry),"Cannot wrap a closed route");
        near(reopened.x,4.,"A full closed-route lap did not return to its anchor");
        near(reopened.y,0.,"Closed route wrap has the wrong position");
    }
    {
        auto sketch=sketcher::Sketch::create_default();
        const auto first=sketch.add_segment(0,0,10,0);
        const auto second=sketch.add_segment(10,0,10,10);
        static_cast<void>(sketch.add_corner_fillet(first,second,2.));
        const auto check_rounding=[](const auto& pieces,const kernel::Vec3& anchor,const kernel::Vec3& midpoint) {
            const auto span=kernel::placement_route_span(pieces,anchor);
            require(pieces.size()==3 && span,"Rounded route must include two trimmed legs and its arc");
            near(span->total,16.+std::numbers::pi,"Rounded route length used the sharp corner or a tessellation");
            const auto position=kernel::placement_route_station(pieces,anchor,8.+std::numbers::pi/2.,false);
            require(position && kernel::same_route_point(*position,midpoint),
                "Distance through a rounded corner did not follow the arc");
        };
        const auto sketch_geometry=sketch.placement_reference_geometry();
        check_rounding(kernel::placement_route_pieces(sketch_geometry.edges,sketch.id,
                kernel::placement_route_key("segment:"+first),{}),
            sketch.world_point(0,0),sketch.world_point(8.+std::sqrt(2.),2.-std::sqrt(2.)));
        auto part=document::PartDocument::create_default();
        auto route=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
        route.curve_type=document::Curve3DType::Polyline;
        route.curve_rounding_enabled=true;
        for (const auto position : {kernel::Vec3{0,0,0},{10,0,0},{10,10,0}}) {
            auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
            point.parent_construction_id=route.id;point.origin=position;
            route.curve_points.push_back(std::move(point));
        }
        route.curve_points[1].curve_radius=2.;
        part.constructions.push_back(route);
        const auto spatial=part.construction_viewer_mesh().original_references;
        check_rounding(kernel::placement_route_pieces(spatial.edges,route.entity_id,"placement-route:3d",{}),
            {0,0,0},{8.+std::sqrt(2.),2.-std::sqrt(2.),0});
    }
    {
        auto route=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
        auto first=document::PartDocument::create_construction(document::ConstructionKind::Point);
        first.parent_construction_id=route.id;
        first.origin={2,3,4};first.rotation={22,-17,31};
        first.references.push_back({{},"outside","point"});
        auto second=document::PartDocument::create_construction(document::ConstructionKind::Point);
        second.parent_construction_id=route.id;
        second.origin={9,8,7};second.rotation={17,29,-10};
        document::ConstructionReference local{{},route.container_origin.id,"origin:plane:xy"};
        local.orientation_only=true;local.orientation_drives_rotation=true;local.orientation_role="front";
        second.references={local,{{},"outside","point"}};
        auto independent=document::PartDocument::create_construction(document::ConstructionKind::Point);
        independent.parent_construction_id=route.id;
        independent.origin={10,12,7};
        route.curve_points={first,second,independent};
        require(document::release_curve_point_references(route),"Curve points were not released");
        require(route.curve_points[0].references.empty() && route.curve_points[0].origin==first.origin &&
                route.curve_points[0].rotation==first.rotation && route.curve_points[0].absolute_rotation==first.rotation &&
                route.curve_points[1].references==std::vector{local} &&
                route.curve_points[1].origin==second.origin && route.curve_points[1].rotation==second.rotation &&
                route.curve_points[2]==independent && !document::release_curve_point_references(route),
            "Releasing Curve points changed their frames or modified internal dependencies");
    }
    {
        auto part=document::PartDocument::create_default();
        auto solid=zima::test::rectangular_feature(part);
        auto earlier_point=document::PartDocument::create_feature_container(kernel::make_stable_id());
        earlier_point.feature.type=document::FeatureType::Point;
        auto edited_point=document::PartDocument::create_feature_container(kernel::make_stable_id());
        edited_point.feature.type=document::FeatureType::Point;
        part.history={solid,earlier_point,edited_point};
        document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("Point rollback input"));
        for(const auto& entry:part.history)
            graph.insert({document::PartHistoryKind::Feature,entry.id});
        part.set_body_history(graph);
        const auto verify_input=[&](document::PartDocument snapshot,std::vector<kernel::BodyResult> calculated,
                                    const char* failure) {
            workspace::Workspace live;
            live.add_part(std::move(snapshot),std::move(calculated));
            auto& session=live.open_part(part.document_id)->session;
            const auto prior=session.rollback_boundary(edited_point.id);
            const bool materialized=workspace::materialize_part_history_input_boundary(
                live,kernel,part.document_id,edited_point.id);
            const auto boundary=session.rollback_boundary(edited_point.id);
            if(!(boundary&&boundary->input_body&&boundary->input_body->mesh.triangles.size()>=36))
                std::cerr<<failure<<" triangles="<<(boundary&&boundary->input_body?boundary->input_body->mesh.triangles.size():0)
                    <<" solid="<<(boundary&&boundary->input_body?boundary->input_body->has_solid():false)
                    <<" materialized="<<materialized<<" prior_shape="<<(prior&&prior->input_body?prior->input_body->kernel_shape.size():0)<<'\n';
            require(boundary && boundary->input_body && boundary->input_body->mesh.triangles.size()>=36,
                failure);
        };
        const auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
        verify_input(part,calculated,"In-memory Point rollback lost the preceding solid");
        auto partial=calculated;
        auto& rows=partial.back().body_boundaries.begin()->second;
        auto compact=rows.get();
        auto& input=compact[1];
        input.kernel_shape={};input.kernel_faces={};input.calculation_provenance.reset();
        input.physical_properties_current=false;input.solid_present=true;
        input.mesh.triangles.resize(6);input.mesh.triangle_references.resize(2);
        rows=std::move(compact);
        verify_input(part,std::move(partial),"Partial dependency faces were mistaken for complete rollback material");
        const auto file=std::filesystem::temp_directory_path()/
            ("zima-point-rollback-"+kernel::make_stable_id()+".prtz");
        part.save(file,calculated);
        std::vector<kernel::BodyResult> saved;
        auto reopened=document::PartDocument::load(file,&saved);
        std::filesystem::remove(file);
        verify_input(std::move(reopened),std::move(saved),"Reopened Point rollback lost the preceding solid");
    }
    verify_history_frame_roundoff();verify_reference_chain(kernel);verify_profile_frame_convergence(kernel);
    verify_terminal_reference_publication(kernel);
    verify_axis_endpoint_history_reference(kernel);
    verify_native_feature_datums_through_history(kernel);
    verify_history_boundary_placement_isolation(kernel);
    verify_failed_source_reference_is_reported_downstream(kernel);
    verify_independent_history_continues_after_failure(kernel);
    verify_valid_reference_across_failed_history(kernel);
    verify_failed_predecessor_rollback_remains_editable(kernel);
    verify_failed_treatment_keeps_complete_route(kernel);
    verify_zima_edge_treatment_dependent_cut_identity(kernel);
    verify_edge_treatment_preserves_history_boundary_placement(kernel);
    verify_recovery_policy(kernel);
    verify_deferred_history_boundary(kernel);verify_retained_edge_treatment_boundary(kernel);
    verify_edge_treatment_end_face(kernel);
    verify_assembly(kernel);
    std::cout<<"Model calculation: reference convergence, deferred rollback materialization, source identity, Undo, error policy, explicit Assembly refresh and cuts passed without Qt.\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
