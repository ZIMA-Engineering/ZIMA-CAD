#include <zima/kernel/profile_centerlines.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>
#include <zima/kernel/solid_straightening.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/document_session.hpp>
#include <zima/document/profile_serialization.hpp>
#include <zima/document/feature_rotation_span.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/drawing/drawing_document.hpp>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <iostream>
#include <set>
using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b){if(!std::isfinite(a)||std::abs(a-b)>1e-7)throw std::runtime_error("Expected "+std::to_string(b)+", got "+std::to_string(a));}
void near(kernel::Vec3 a,kernel::Vec3 b){near(a.x,b.x);near(a.y,b.y);near(a.z,b.z);}
std::set<std::string> identities(const kernel::ViewerReferenceGeometry& refs){std::set<std::string> result;for(const auto& a:refs.axes)if(a.reference.semantic_key.starts_with("centerline:from:"))result.insert(a.reference.semantic_key);for(const auto& e:refs.edges)if(e.reference.semantic_key.starts_with("centerline:from:"))result.insert(e.reference.semantic_key);for(const auto& p:refs.points)if(p.reference.semantic_key.starts_with("profile:path-point:")&&p.reference.semantic_key.find(":from:centerline:")!=std::string::npos)result.insert(p.reference.semantic_key);return result;}
document::PartDocument fixture(bool revolve){
 auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(5,0,15,8));
 auto feature=revolve?document::PartDocument::create_revolution_container(sketch.id):document::PartDocument::create_extrusion_container(sketch.id);
 if(revolve){const auto axis=sketch.add_segment(0,-2,0,10);sketch.set_segment_centerline(axis,true);feature.revolution.axis_segment_id=axis;feature.revolution.angle_degrees=90;feature.revolution.origin_centerline=feature.revolution.centroid_centerline=true;}
 else feature.extrusion.origin_centerline=feature.extrusion.centroid_centerline=true;
 sketch.owner_container_id=feature.id;auto part=document::PartDocument::create_default();part.history={feature};part.sketches={sketch};
 document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Centerlines"));graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();return part;
}
}
void grouped_centerlines(const kernel::OcctKernel& kernel) {
    const auto extruded=fixture(false).kernel_operations().front();
    const auto revolved=fixture(true).kernel_operations().front();
    kernel::FeatureGroupRequest group;
    group.children.push_back(std::get<kernel::ExtrusionRequest>(extruded.primitive));
    group.children.push_back(std::get<kernel::RevolutionRequest>(revolved.primitive));
    auto expected=identities(kernel.evaluate_history({extruded}).back().mesh.original_references);
    const auto rotated=identities(kernel.evaluate_history({revolved}).back().mesh.original_references);
    expected.insert(rotated.begin(),rotated.end());
    kernel::HistoryOperation combined=extruded;
    combined.primitive=group;
    const auto check_group=[&] {
        const auto bodies=kernel.evaluate_history({combined});
        check(identities(bodies.back().mesh.original_references)==expected,
            "Combining Extrusion and Revolution lost authored centerline references");
        return bodies.back().volume;
    };
    const double volume=check_group();
    std::reverse(group.children.begin(),group.children.end());
    combined.primitive=group;
    near(check_group(),volume);
}
void body_cursor_profile_axes(const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Cursor axes");
    for(int index=0;index<3;++index) {
        auto sketch=sketcher::Sketch::create_default();
        if(index==1)static_cast<void>(sketch.add_rectangle(4,-6,16,6));
        else static_cast<void>(sketch.add_circle(index==0?0:8,0,index==0?5:2));
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.origin_centerline=feature.feature.centroid_centerline=index!=1;
        feature.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
        feature.feature.sides[0].length=10;
        if(index==2) {
            feature.combine_mode=document::CombineMode::Subtract;
            feature.feature.sides[0].extrusion_extent=document::EndCondition::ThroughAll;
        }
        sketch.owner_container_id=feature.id;part.sketches.push_back(sketch);part.history.push_back(feature);
        graph.insert({document::PartHistoryKind::Feature,feature.id});
    }
    part.set_body_history(graph);part.resolve_constructions();
    const auto calculated=kernel.evaluate_history(part.kernel_operations());
    std::vector<kernel::BodyResult> persisted;
    const auto reopened=document::PartDocument::from_serialized(part.serialized(calculated),&persisted);
    document::DocumentSession session(reopened,persisted);
    const auto* allocation=session.calculated_boundaries().data();
    const auto revision=session.revision(),generation=session.data_generation();
    const auto& references=persisted.back().body_boundaries.at(body).back().mesh.original_references.axes;
    const auto& endpoints=persisted.back().body_boundaries.at(body).back().mesh.original_references.points;
    for(std::size_t count=0;count<=3;++count) {
        auto context=session.document().body_history;context.set_history_cursor(body,count);
        const auto displayed=session.body_context_mesh(&context);
        std::set<std::string> owners;
        for(std::size_t i=0;i<count;++i)owners.insert(part.history[i].id);
        std::size_t expected{};
        for(const auto& axis:references)if(owners.contains(axis.reference.owner_id)) {
            ++expected;
            const auto found=std::ranges::find(displayed.axes,axis.reference,&kernel::ViewerAxis::reference);
            check(found!=displayed.axes.end(),"Body cursor lost a preceding persisted profile axis");
            near(found->point,axis.point);near(found->direction,axis.direction);near(found->display_length,axis.display_length);
        }
        check(displayed.axes.size()==expected,"Body cursor leaked downstream or duplicated profile axes");
        std::size_t expected_points{};
        for(const auto& point:endpoints)if(point.reference.semantic_key.starts_with("profile:path-point:")&&owners.contains(point.reference.owner_id)) {
            ++expected_points;
            const auto found=std::ranges::find(displayed.points,point.reference,&kernel::ViewerPoint::reference);
            check(found!=displayed.points.end(),"Body cursor lost a preceding axis endpoint");
            near(found->position,point.position);
            check(found->always_visible&&found->display_owner_id==point.display_owner_id,"Body cursor lost endpoint presentation");
        }
        check(std::ranges::count_if(displayed.points,[](const auto& point){return point.reference.semantic_key.starts_with("profile:path-point:");})==expected_points,
            "Body cursor leaked downstream or duplicated axis endpoints");
        if(count)near(session.calculated_body_boundary(body,count)->volume,persisted.back().body_boundaries.at(body)[count-1].volume);
    }
    check(session.calculated_boundaries().data()==allocation&&session.revision()==revision&&session.data_generation()==generation&&
        !session.can_undo(),"Body cursor inspection mutated calculated geometry or history");
}
void repeated_mixed_state_centerlines(const kernel::OcctKernel& kernel) {
    auto part=fixture(true);auto& feature=part.history.front();
    const auto source=feature.id,axis=feature.revolution.axis_segment_id;
    feature.feature_kind=document::FeatureKind::Feature;
    feature.feature.sketch_id=part.sketches.front().id;feature.feature.axis_segment_id=axis;
    feature.feature.centroid_centerline=true;
    feature.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;feature.feature.sides[0].length=7;
    feature.feature.sides[1].operation=document::FeatureSideOperation::Revolution;feature.feature.sides[1].angle_degrees=90;
    auto calculated=workspace::calculate_part(kernel,part);
    for(int step=0;step<4;++step) {
        const bool restore=step%2!=0;
        auto state=document::PartDocument::create_solid_state_container(restore);state.solid_state.owners={source};
        const auto state_id=state.id;
        part.history.push_back(std::move(state));
        auto graph=part.body_history;graph.insert({document::PartHistoryKind::Feature,state_id});part.set_body_history(graph);
        calculated=workspace::calculate_part(kernel,part,&calculated);
        const auto check_display=[&](const kernel::BodyResult& body) {
            int curves=0;
            for(const auto& edge:body.mesh.edges) {
                std::string storage;
                if(!kernel::solid_state_source_key(edge.reference.semantic_key,storage).starts_with("centerline:from:centroid:"))continue;
                ++curves;
                check(edge.reference.owner_id==state_id&&edge.exact_spline&&edge.construction&&edge.overlay&&edge.dash_dot,
                    "Repeated mixed state lost rotation centerline identity, exact curve or style");
            }
            check(curves==(restore?1:0),"Repeated mixed state lost or duplicated its rotation centerline");
        };
        check_display(calculated.back());
        document::DocumentSession session(part,calculated);
        const auto displayed=session.body_context_mesh();
        check(std::ranges::none_of(displayed.points,[&](const auto& point){return point.reference.owner_id==source&&point.reference.semantic_key.starts_with("profile:path-point:");}),
            "Body cursor revived original endpoints after a solid-state replacement");
        for(const auto& point:calculated.back().mesh.points)if(point.reference.owner_id==state_id) {
            const auto shown=std::ranges::find(displayed.points,point.reference,&kernel::ViewerPoint::reference);
            check(shown!=displayed.points.end(),"Body cursor lost a transformed axis endpoint");near(shown->position,point.position);
        }
        std::vector<kernel::BodyResult> reopened;
        static_cast<void>(document::PartDocument::from_serialized(part.serialized(calculated),&reopened));
        check(!reopened.empty(),"Repeated mixed state native packet missing");check_display(reopened.back());
    }
    workspace::Workspace live;const auto document_id=part.document_id;
    const auto first_state=part.history[1].id,last_state=part.history.back().id;
    live.add_part(part,calculated);
    check(workspace::set_part_history_suppressed(live,document_id,kernel,first_state,true),"Repeated state suppression did not change history");
    const auto& suppressed=live.open_part(document_id)->session.document();
    check(!suppressed.find_container(source)->suppressed,"State suppression suppressed its prerequisite source");
    for(std::size_t i=1;i<part.history.size();++i)
        check(suppressed.find_container(part.history[i].id)->suppressed,"State suppression omitted a later dependent state");
    check(workspace::set_part_history_suppressed(live,document_id,kernel,last_state,false),"Repeated state restoration did not change history");
    auto restored_definition=live.open_part(document_id)->session.document().serialized(),authored_definition=part.serialized();
    // A committed transaction refreshes this derived calculation-cache stamp.
    // Compare authored history independently, as in native IO verification.
    restored_definition.erase("calculation_definition_fingerprint");authored_definition.erase("calculation_definition_fingerprint");
    check(restored_definition==authored_definition,
        "Final state restoration did not restore every earlier prerequisite state");
}
void disconnected_twist(const kernel::OcctKernel& kernel) {
    auto part=fixture(false);auto& feature=part.history.front();auto& sketch=part.sketches.front();
    sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
    static_cast<void>(sketch.add_rectangle(0,0,4,2));
    static_cast<void>(sketch.add_rectangle(10,0,12,2));
    static_cast<void>(sketch.add_rectangle(1,.5,2,1.5));
    feature.feature_kind=document::FeatureKind::Feature;feature.feature.sketch_id=sketch.id;
    feature.feature.centroid_centerline=feature.feature.origin_centerline=true;
    feature.feature.individual_centroid_centerlines=true;
    feature.feature.sides[0].operation=document::FeatureSideOperation::Twist;
    feature.feature.sides[0].length=100;feature.feature.sides[0].angle_degrees=90;
    const double area=11,cx=(60-1.5)/area;
    for(bool smooth:{false,true})for(bool reverse:{false,true}) {
        feature.feature.sides[0].twist_smooth=smooth;feature.feature.sides[0].twist_reverse=reverse;
        const auto operations=part.kernel_operations();
        const auto& group=std::get<kernel::FeatureGroupRequest>(operations.front().primitive);
        check(group.children.size()==2,"Disconnected Twist did not retain both profile regions");
        const auto bodies=kernel.evaluate_history(operations);
        const auto& datums=bodies.back().mesh.original_references;
        check(std::ranges::count_if(datums.axes,[](const auto& axis){return axis.reference.semantic_key.starts_with("centerline:from:centroid:")&&axis.reference.semantic_key.find(":end:")!=std::string::npos;})==1,
            "Disconnected Twist did not publish exactly one combined centroid axis");
        const auto centroid_axis=std::ranges::find_if(datums.axes,[](const auto& axis){return axis.reference.semantic_key.starts_with("centerline:from:centroid:")&&axis.reference.semantic_key.find(":end:")!=std::string::npos;});
        near(centroid_axis->point,{cx,1,50});near(centroid_axis->direction,{0,0,1});near(centroid_axis->display_length,102);
        check(std::ranges::count_if(datums.edges,[](const auto& edge){return edge.reference.semantic_key.starts_with("centerline:from:origin:")&&edge.exact_spline&&edge.construction&&edge.overlay&&edge.dash_dot;})==1,
            "Twist lost its origin trajectory or persisted exact curve");
        check(bodies.back().calculation_errors.empty(),"Disconnected Twist failed calculation");
        check(std::abs(bodies.back().volume-area*100)<.2,"Disconnected Twist changed section volume");
        const auto preview=part.feature_preview_edges(feature);
        std::set<std::string> regions,cap_keys;
        for(const auto& child:group.children) {
            const auto& twist=std::get<kernel::Sweep3DRequest>(child);
            check(twist.twist&&twist.twist->axis_point,"Disconnected Twist has no shared axis");
            near(*twist.twist->axis_point,{cx,1,0});
            const auto& section=twist.sections.front();regions.insert(section.profile.region_id);
            const auto& vertices=std::get<kernel::ExtrusionRequest::PolygonProfile>(section.profile.outer_profile).vertices;
            const auto plan=kernel.prepare_straightening(twist,.9);
            near(plan.source_end_centroid,{cx+(reverse?1:-1)*(plan.source_start_centroid.y-1),
                1+(reverse?-1:1)*(plan.source_start_centroid.x-cx),100});
            near(plan.straight_end_centroid,{plan.source_start_centroid.x,plan.source_start_centroid.y,90});
            const auto axis_key="centerline:from:centroid:region:"+section.profile.region_id;
            const auto curved_axis=std::ranges::find_if(datums.edges,[&](const auto& edge){return edge.reference.semantic_key==axis_key;});
            check(curved_axis!=datums.edges.end()&&curved_axis->exact_spline&&curved_axis->dash_dot,
                "Disconnected Twist omitted an individual curved centroid trajectory");
            near(curved_axis->points.front(),plan.source_start_centroid);near(curved_axis->points.back(),plan.source_end_centroid);
            for(unsigned sample=0;sample<=80;++sample) {
                const auto p=kernel::bspline_value(*curved_axis->exact_spline,double(sample)/80);
                const double t=p.z/100;
                const auto ramp_integral=[](double u){return u*u*u*(1-.5*u);};
                const double progress=!smooth?t:t<.2?.25*ramp_integral(t/.2):
                    t>.8?1-.25*ramp_integral((1-t)/.2):(t-.1)/.8;
                const double angle=(reverse?-1:1)*std::numbers::pi*.5*progress;
                const double dx=plan.source_start_centroid.x-cx,dy=plan.source_start_centroid.y-1;
                check(std::hypot(p.x-(cx+dx*std::cos(angle)-dy*std::sin(angle)),
                    p.y-(1+dx*std::sin(angle)+dy*std::cos(angle)))<=twist.linear_tolerance,
                    "Individual centroid path does not follow the authored Twist law");
            }
            for(bool start:{true,false}) {
                const auto key="profile:path-point:"+std::string(start?"start:from:":"end:from:")+axis_key;
                const auto point=std::ranges::find_if(datums.points,[&](const auto& value){return value.reference.semantic_key==key;});
                check(point!=datums.points.end(),"Twisted centroid axis has no independently selectable endpoint");
                near(point->position,start?plan.source_start_centroid:plan.source_end_centroid);
                auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);
                follower.definition=document::ConstructionDefinition::PointReference;
                follower.references={{"",point->reference.owner_id,point->reference.semantic_key}};
                check(document::resolve_construction(follower,datums),"Twist endpoint cannot drive a dependent native point");
                near(follower.origin,point->position);
            }
            for(std::size_t i=0;i<vertices.size();++i) {
                const auto& p=vertices[i];
                const kernel::Vec3 end{cx+(reverse?1:-1)*(p.y-1),1+(reverse?-1:1)*(p.x-cx),100};
                const auto key="sweep:vertex:end:at:twist:path:end:profile:"+section.profile_id+":from:"+section.profile.outer_vertex_source_ids[i];
                const auto& refs=bodies.back().mesh.original_references;
                const auto found=std::ranges::find_if(refs.points,[&](const auto& point){return point.reference.semantic_key==key;});
                check(found!=refs.points.end(),"Disconnected Twist lost a source endpoint identity");near(found->position,end);
                check(std::ranges::any_of(preview,[&](const auto& edge){return std::ranges::any_of(edge.points,[&](const auto& point){const auto delta=kernel::dimension_sub(point,end);return kernel::dimension_dot(delta,delta)<1e-14;});}),
                    "Disconnected Twist calculated endpoint differs from lightweight preview");
            }
        }
        check(regions.size()==2,"Disconnected Twist merged persisted region identities");
        for(const auto& ref:bodies.back().mesh.original_references.triangle_references)
            if(ref.semantic_key.starts_with("sweep:cap:"))cap_keys.insert(ref.semantic_key);
        check(cap_keys.size()==4,"Disconnected Twist merged distinct region cap identities");
        auto changed=operations;
        std::get<kernel::Sweep3DRequest>(std::get<kernel::FeatureGroupRequest>(changed.front().primitive).children.front()).twist->axis_point->x+=1;
        check(kernel::history_fingerprint(changed,1)!=kernel::history_fingerprint(operations,1),"Twist axis absent from geometry cache input");
        auto without_axes=operations;
        auto& settings=*std::get<kernel::Sweep3DRequest>(std::get<kernel::FeatureGroupRequest>(without_axes.front().primitive).children.front()).twist;
        settings.centerlines.origin_enabled=settings.centerlines.centroid_enabled=false;
        check(kernel::history_fingerprint(without_axes,1)!=kernel::history_fingerprint(operations,1),"Twist centerline settings absent from geometry cache input");
        std::vector<kernel::BodyResult> reopened;
        const auto loaded=document::PartDocument::from_serialized(part.serialized(bodies),&reopened);
        check(loaded.serialized()==part.serialized()&&!reopened.empty(),"Disconnected Twist native definition or geometry did not reopen");
        near(reopened.back().volume,bodies.back().volume);
        check(identities(reopened.back().mesh.original_references)==identities(datums),"Twist centerline identities did not survive native reopen");
        if(smooth&&!reverse) {
            auto state_history=operations;
            state_history.push_back({"straight",kernel::SolidStateRequest{false,true,.9,{}}});
            state_history.push_back({"restore",kernel::SolidStateRequest{true,true,1,{}}});
            state_history.push_back({"straight-again",kernel::SolidStateRequest{false,true,1.1,{}}});
            state_history.push_back({"restore-again",kernel::SolidStateRequest{true,true,1,{}}});
            for(auto& operation:state_history)operation.body=operations.front().body;
            const auto states=kernel.evaluate_history(state_history);
            for(const auto& state:std::span(states).subspan(1)) {
                const auto axis=std::ranges::find_if(state.mesh.axes,[](const auto& value){std::string storage;return kernel::solid_state_source_key(value.reference.semantic_key,storage).starts_with("centerline:from:centroid:");});
                check(axis!=state.mesh.axes.end(),"Twist centroid axis disappeared during state replay");
            }
            check(states.back().calculation_errors.empty(),"Disconnected Twist state sequence failed");
            near(states[1].volume,area*90);near(states[3].volume,area*110);
            near(states[2].volume,bodies.back().volume);near(states.back().volume,bodies.back().volume);
        }
    }
}
void grouped_profile_axes(const kernel::OcctKernel& kernel) {
    for(bool ellipse:{false,true}) {
        auto part=fixture(false);
        auto& sketch=part.sketches.front();sketch=sketcher::Sketch::create_default();
        sketch.owner_container_id=part.history.front().id;
        if(ellipse)static_cast<void>(sketch.add_ellipse(0,0,5,0,0,3));
        else static_cast<void>(sketch.add_circle(0,0,5));
        auto& feature=part.history.front();feature.feature_kind=document::FeatureKind::Feature;
        feature.feature.sketch_id=sketch.id;
        feature.feature.origin_centerline=feature.feature.centroid_centerline=true;
        for(auto& side:feature.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=10;}
        const auto feature_id=feature.feature_id;
        part.resolve_constructions();
        const auto operations=part.kernel_operations();
        const auto bodies=kernel.evaluate_history(operations);
        const auto& refs=bodies.back().mesh.original_references;
        const auto count=std::ranges::count_if(refs.axes,[](const auto& axis){return axis.reference.semantic_key.starts_with("axis:profile:");});
        check(count==2,"General Feature lost circular/elliptical profile axes of its two authored sides");
        for(const auto& axis:refs.axes)if(axis.reference.semantic_key.starts_with("axis:profile:")) {
            check(axis.reference.owner_id==operations.front().owner_id,"Profile axis has the wrong reference owner");
            const auto parent=kernel::feature_side_parent(axis.reference.semantic_key.substr(std::string("axis:profile:from:").size()));
            if(!parent||parent->feature_id!=feature_id)
                throw std::runtime_error("Profile axis lost authored side ancestry: "+axis.reference.semantic_key+" expected "+feature_id);
            auto follower=document::PartDocument::create_construction(document::ConstructionKind::Axis);
            follower.definition=document::ConstructionDefinition::AxisReference;
            follower.references={{"",axis.reference.owner_id,axis.reference.semantic_key}};
            check(document::resolve_construction(follower,refs),"Profile axis cannot be used as a reference");
            for(bool start:{true,false}) {
                const auto key="profile:path-point:"+std::string(start?"start:from:":"end:from:")+axis.reference.semantic_key;
                const auto endpoint=std::ranges::find_if(refs.points,[&](const auto& point){return point.reference.owner_id==axis.reference.owner_id&&point.reference.semantic_key==key;});
                check(endpoint!=refs.points.end(),"Automatic profile axis has no independent endpoint");
                near(endpoint->position,kernel::dimension_add(axis.point,kernel::dimension_scale(axis.direction,(start?-1:1)*5.)));
                check(axis.display_length>10.,"Automatic axis lost its display overhang");
                auto contact=document::PartDocument::create_construction(document::ConstructionKind::Point);
                contact.definition=document::ConstructionDefinition::PointReference;
                contact.references={{"",endpoint->reference.owner_id,endpoint->reference.semantic_key}};
                check(document::resolve_construction(contact,refs),"A dependent Point cannot bind an automatic axis endpoint");
                near(contact.origin,endpoint->position);
            }
            check(std::ranges::any_of(bodies.back().mesh.axes,[&](const auto& visible){return visible.reference==axis.reference;}),
                "General Feature profile axis is unavailable in ordinary View");
        }
        std::vector<kernel::BodyResult> reopened;
        static_cast<void>(document::PartDocument::from_serialized(part.serialized(bodies),&reopened));
        for(const auto& axis:refs.axes)check(std::ranges::any_of(reopened.back().mesh.original_references.axes,
            [&](const auto& saved){return saved.reference==axis.reference;}),"Native reopening lost an axis identity");
    }
}
void axis_display_contract(const kernel::OcctKernel& kernel) {
    kernel::ViewerEdge line;line.points={{0,0,0},{10,0,0}};
    auto ends=kernel::axis_curve_overhang(line);check(ends.has_value(),"Straight construction line has no overhang");
    near((*ends)[0],{-1,0,0});near((*ends)[1],{11,0,0});near(line.points.front(),{0,0,0});
    line.construction=true;
    check(!kernel::axis_curve_overhang(line),"Auxiliary geometry received axis overhang");
    line.dash_dot=true;
    check(kernel::axis_curve_overhang(line).has_value(),"Sketch centerline lost axis overhang");
    line.infinite=true;check(!kernel::axis_curve_overhang(line),"Infinite axis received artificial ends");
    kernel::RevolutionRequest turn;turn.axis_direction={0,0,1};turn.angle_degrees=90;
    turn.centerlines.origin_enabled=true;turn.centerlines.origin={10,0,0};turn.centerlines.origin_id="origin";
    auto refs=kernel::profile_centerlines::revolution(turn,"turn");
    ends=kernel::axis_curve_overhang(refs.edges.front());check(ends.has_value(),"Rotation arc lacks tangent overhang");
    near((*ends)[0],{10,-1,0});near((*ends)[1],{-1,10,0});
    near(refs.points.front().position,{10,0,0});near(refs.points.back().position,{0,10,0});
    turn.angle_degrees=360;refs=kernel::profile_centerlines::revolution(turn,"turn");
    check(!kernel::axis_curve_overhang(refs.edges.front()),"Closed rotation axis has an artificial seam overhang");
    turn.centerlines.origin={1e6,0,0};refs=kernel::profile_centerlines::revolution(turn,"turn");
    check(!kernel::axis_curve_overhang(refs.edges.front()),"Large closed rotation axis gained a rounding seam overhang");
    for(bool rotation:{false,true}) {
        auto part=fixture(rotation);
        if(!rotation) {
            auto& sketch=part.sketches.front();const auto owner=sketch.owner_container_id;
            sketch=sketcher::Sketch::create_default();sketch.owner_container_id=owner;
            part.history.front().extrusion.sketch_id=sketch.id;
            part.history.front().extrusion.length_forward=15;
            static_cast<void>(sketch.add_circle(0,0,5));
        }
        const auto calculated=kernel.evaluate_history(part.kernel_operations());
        if(rotation) {
            workspace::Workspace live;const auto id=part.document_id;
            live.add_part(part,calculated);
            const auto sources=workspace::drawing_annotation_sources(&live,id,"axis-source.prtz");
            bool found=false;
            for(const auto& source:sources)for(const auto& curve:source.construction)
                if(curve.reference.semantic_key.starts_with("centerline:from:centroid:")) {
                    found=true;check(curve.exact_spline&&kernel::axis_curve_overhang(curve),
                        "Drawing source lost calculated rotation path or tangent geometry");
                }
            check(found,"Drawing source did not expose the current curved rotation axis");
        }
        const auto saved=document::load_body_result(document::serialize_body_result(calculated.back()));
        for(const auto& source:calculated.back().mesh.original_references.points) {
            if(source.always_visible)continue;
            const auto& points=saved.mesh.original_references.points;
            const auto found=std::ranges::find(points,source.reference,&kernel::ViewerPoint::reference);
            check(found!=points.end()&&!found->always_visible,"A cached vertex became a visible marker");
            near(found->position,source.position);
        }
        const auto& axes=saved.mesh.original_references.axes;
        const auto axis=std::ranges::find_if(axes,[](const auto& a){return a.reference.semantic_key=="axis:primary";});
        check(axis!=axes.end(),"Standalone circular/rotation axis missing");
        near(kernel::axis_display_length(*axis),axis->display_length);
        for(bool start:{true,false}) {
            const auto key="profile:path-point:"+std::string(start?"start:from:":"end:from:")+axis->reference.semantic_key;
            const auto point=std::ranges::find_if(saved.mesh.original_references.points,[&](const auto& p){return p.reference.semantic_key==key;});
            check(point!=saved.mesh.original_references.points.end()&&point->always_visible,"Standalone automatic axis endpoint missing after native reopen");
            const auto expected=rotation?kernel::Vec3{0,start?0.:8.,0}:kernel::Vec3{0,0,start?0.:15.};
            near(point->position,expected);
        }
    }
    {
        auto part=fixture(false);auto& sketch=part.sketches.front();const auto owner=sketch.owner_container_id;
        sketch=sketcher::Sketch::create_default();sketch.owner_container_id=owner;
        static_cast<void>(sketch.add_circle(0,0,5));part.history.front().extrusion.sketch_id=sketch.id;
        part.history.front().extrusion.length_forward=15;
        auto& placement=part.history.front().placement;
        placement.x=7;placement.y=9;placement.z=11;
        placement.absolute_rotation_x=17;placement.absolute_rotation_y=29;placement.absolute_rotation_z=43;
        part.resolve_constructions();
        const auto resolved=part.sketches.front();
        const auto calculated=kernel.evaluate_history(part.kernel_operations());
        const auto& points=calculated.back().mesh.original_references.points;
        const auto direction=kernel::dimension_scale(resolved.resolved_normal,15.);
        for(bool start:{true,false}) {
            const auto key=std::string("profile:path-point:")+(start?"start:from:axis:primary":"end:from:axis:primary");
            const auto point=std::ranges::find_if(points,[&](const auto& p){return p.reference.semantic_key==key;});
            check(point!=points.end(),"Oblique cylinder has no axial end point");
            near(point->position,start?resolved.resolved_origin:kernel::dimension_add(resolved.resolved_origin,direction));
        }
    }
    kernel::Sweep3DRequest path;path.path_points={{0,0,-10},{-10,0,-20}};path.path_point_ids={"s0","s1"};
    path.path_segments.push_back({"arc",path.path_points.front(),path.path_points.back(),{},kernel::Vec3{-std::sqrt(50.),0,-20+std::sqrt(50.)}});
    kernel::Sweep3DRequest::Section section;section.profile_id="section";section.point_id="s0";section.profile_normal={-1,0,0};
    section.profile.region_id="section";section.profile.outer_boundary_id="outline";
    section.profile.outer_profile=kernel::ExtrusionRequest::PolygonProfile{{{0,-.5,-10.5},{0,.5,-10.5},{0,.5,-9.5},{0,-.5,-9.5}}};
    section.profile.outer_edge_source_ids={"a","b","c","d"};section.profile.outer_vertex_source_ids={"p0","p1","p2","p3"};
    path.sections={section};path.attachment_endpoints=true;path.linear_tolerance=1e-5;
    const auto swept=kernel.evaluate_history({{"sweep",path}}).back();
    const auto saved=document::load_body_result(document::serialize_body_result(swept));
    const auto edge=std::ranges::find_if(saved.mesh.edges,[](const auto& e){return e.reference.semantic_key=="centerline:from:arc";});
    check(edge!=saved.mesh.edges.end()&&edge->exact_spline,"Sweep tangent geometry did not persist");
    ends=kernel::axis_curve_overhang(*edge);check(ends.has_value(),"Sweep arc lacks overhang");
    near((*ends)[0],{1,0,-10});near((*ends)[1],{-10,0,-21});
    for(const auto& p:saved.mesh.points)if(p.reference.semantic_key.starts_with("sweep:path-point:"))
        near(p.position,p.reference.semantic_key.starts_with("sweep:path-point:start:")?path.path_points.front():path.path_points.back());
    // Coarse display samples still use the exact tangent, never a chord direction.
    auto coarse=*edge;coarse.points={edge->points.front(),edge->points.back()};
    const auto coarse_ends=kernel::axis_curve_overhang(coarse);near((*coarse_ends)[0],(*ends)[0]);near((*coarse_ends)[1],(*ends)[1]);
    auto cubic=path;
    cubic.path_segments={{"spline",path.path_points.front(),path.path_points.back(),
        {path.path_points.front(),{-5,0,-10},{-10,0,-15},path.path_points.back()}}};
    const auto spline_body=kernel.evaluate_history({{"spline-sweep",cubic}}).back();
    const auto spline_packet=document::load_body_result(document::serialize_body_result(spline_body));
    const auto spline_edge=std::ranges::find_if(spline_packet.mesh.edges,[](const auto& e){return e.reference.semantic_key=="centerline:from:spline";});
    check(spline_edge!=spline_packet.mesh.edges.end()&&spline_edge->exact_spline,"Sweep spline lacks persisted exact tangents");
    const auto spline_ends=kernel::axis_curve_overhang(*spline_edge);
    check(spline_ends.has_value(),"Sweep spline lacks tangent overhangs");
    near((*spline_ends)[0],{1,0,-10});near((*spline_ends)[1],{-10,0,-21});
    auto sketch=sketcher::Sketch::create_default();const auto aux=sketch.add_segment(0,0,10,0);
    sketch.set_segment_centerline(aux,true);
    const auto shared=sketch.segments.front().second_point_id;
    const auto profile=sketch.add_segment(10,0,10,10);
    sketch.segments.back().first_point_id=shared;
    const auto before=sketch.serialized();const auto packet=sketch.viewer_mesh();
    const auto shared_point=std::ranges::find_if(packet.points,[&](const auto& p){return p.reference.semantic_key=="point:"+shared;});
    const auto aux_point=std::ranges::find_if(packet.points,[&](const auto& p){return p.reference.semantic_key=="point:"+sketch.segments.front().first_point_id;});
    check(shared_point!=packet.points.end()&&!shared_point->construction&&aux_point!=packet.points.end()&&aux_point->construction,
        "Auxiliary point color classification changed a shared profile point");
    check(sketch.serialized()==before,"Viewer point roles changed authored Sketch geometry");
}
void coincident_revolution_endpoints() {
    auto part=fixture(true);
    auto request=std::get<kernel::RevolutionRequest>(part.kernel_operations().front().primitive);
    request.centerlines.centroid_enabled=false;
    request.centerlines.origin=request.axis_point;
    for(const bool forward:{true,false}) {
        request.first_cap_is_start=forward;
        const auto refs=kernel::profile_centerlines::revolution(request,"feature");
        check(refs.points.size()==2,"On-axis rotation must retain both authored endpoints");
        check(refs.points[0].reference!=refs.points[1].reference,
            "Coincident automatic-axis endpoints have the same identity");
        check(refs.points[0].reference.semantic_key.starts_with("profile:path-point:start:"),
            "On-axis Start identity was replaced with a center identity");
        check(refs.points[1].reference.semantic_key.starts_with("profile:path-point:end:"),
            "On-axis End identity was replaced with a center identity");
        near(refs.points[0].position,request.axis_point);
        near(refs.points[1].position,request.axis_point);
        for(const auto& point:refs.points) {
            auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);
            follower.definition=document::ConstructionDefinition::PointReference;
            follower.references={{"",point.reference.owner_id,point.reference.semantic_key}};
            check(document::resolve_construction(follower,refs),
                "A follower cannot distinguish coincident Start/End references");
            near(follower.origin,point.position);
        }
    }
}
void individual_profile_centroid_axes(const kernel::OcctKernel& kernel) {
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(0,0,8,8));
    static_cast<void>(sketch.add_rectangle(2,2,6,6));
    static_cast<void>(sketch.add_rectangle(12,0,16,4));
    auto feature=document::PartDocument::create_feature_container(sketch.id);
    feature.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
    feature.feature.sides[0].length=10;
    feature.feature.sides[1].operation=document::FeatureSideOperation::None;
    feature.feature.origin_centerline=false;
    feature.feature.centroid_centerline=false;
    feature.feature.individual_centroid_centerlines=true;
    sketch.owner_container_id=feature.id;
    auto part=document::PartDocument::create_default();part.history={feature};part.sketches={sketch};
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Individual profile axes"));
    graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
    const auto operations=part.kernel_operations();
    const auto& group_request=std::get<kernel::FeatureGroupRequest>(operations.front().primitive);
    check(group_request.children.size()==1,"Individual profile fixture did not produce one active Feature side");
    const auto& request=std::get<kernel::ExtrusionRequest>(group_request.children.front());
    check(request.centerlines.individual_centroids_enabled,"Individual centroid option did not reach the kernel request");
    check(request.additional_profile_regions.size()==1,"Disconnected profile fixture did not produce two regions");
    const auto calculated=kernel.evaluate_history(operations);
    const auto active_side=[](const std::string& key) {
        const auto offset=key.find("feature-side:");
        if(offset==std::string::npos)return false;
        const auto parent=kernel::feature_side_parent(key.substr(offset));
        return parent&&parent->side==kernel::FeatureSide::End;
    };
    const auto collect=[&](const kernel::BodyResult& body) {
        std::vector<kernel::ViewerAxis> result;
        for(const auto& axis:body.mesh.original_references.axes)
            if(axis.reference.semantic_key.starts_with("centerline:from:centroid:region:")&&
               active_side(axis.reference.semantic_key))result.push_back(axis);
        std::ranges::sort(result,{},[](const auto& axis){return axis.point.x;});
        return result;
    };
    const auto axes=collect(calculated.back());
    check(axes.size()==2,"Individual profile option did not create exactly one axis per disconnected region");
    near(axes[0].point,{4,4,5});near(axes[1].point,{14,2,5});
    for(const auto& axis:axes){near(axis.direction,{0,0,1});near(axis.display_length,12);}
    check(std::ranges::count_if(calculated.back().mesh.original_references.points,[&](const auto& point){
        return point.reference.semantic_key.find(":from:centerline:from:centroid:region:")!=std::string::npos&&
            active_side(point.reference.semantic_key);
    })==4,"Individual profile axes do not have independent endpoints");
    auto combined=part;combined.history.front().feature.centroid_centerline=true;
    const auto combined_result=kernel.evaluate_history(combined.kernel_operations());
    const auto whole=std::ranges::find_if(combined_result.back().mesh.original_references.axes,[&](const auto& axis){
        return axis.reference.semantic_key.starts_with("centerline:from:centroid:")&&
            !axis.reference.semantic_key.starts_with("centerline:from:centroid:region:")&&
            active_side(axis.reference.semantic_key);
    });
    check(whole!=combined_result.back().mesh.original_references.axes.end(),"Combined profile centroid disappeared beside individual axes");
    const double first_area=48,total=first_area+16;
    near(whole->point,{(first_area*4+16*14)/total,(first_area*4+16*2)/total,5});
    auto disabled=part;disabled.history.front().feature.individual_centroid_centerlines=false;
    check(kernel::history_fingerprint(disabled.kernel_operations(),1)!=kernel::history_fingerprint(operations,1),
        "Individual centroid option is absent from the geometry fingerprint");
    check(collect(kernel.evaluate_history(disabled.kernel_operations()).back()).empty(),
        "Disabled individual profile axes remained in the result");
    auto changed=part;changed.history.front().feature.sides[0].length=18;
    const auto moved=kernel.evaluate_history(changed.kernel_operations());const auto moved_axes=collect(moved.back());
    check(identities(moved.back().mesh.original_references)==identities(calculated.back().mesh.original_references),
        "Extrusion length edit changed individual profile-axis identities");
    near(moved_axes[0].point.z,9);near(moved_axes[1].point.z,9);near(moved_axes[0].display_length,20);near(moved_axes[1].display_length,20);
    std::vector<kernel::BodyResult> reopened_results;
    const auto reopened=document::PartDocument::from_serialized(part.serialized(calculated),&reopened_results);
    check(reopened.history.front().feature.individual_centroid_centerlines,
        "Native save/reopen lost the individual profile-axis option");
    check(identities(reopened_results.back().mesh.original_references)==identities(calculated.back().mesh.original_references),
        "Native save/reopen changed individual profile-axis references");
    document::DocumentSession session(part);session.commit(changed,moved);
    check(session.undo()&&session.redo(),"Individual profile-axis edit lacks Undo/Redo");
}
void extrusion_identity_matrix(const kernel::OcctKernel& kernel) {
    const auto source=fixture(false);
    std::set<std::string> baseline;
    for(const auto result:{document::ProfileResultType::Solid,
                          document::ProfileResultType::Thin,
                          document::ProfileResultType::Surface})
    for(const auto extent:{document::ProfileExtentMode::OneSide,
                          document::ProfileExtentMode::TwoSides,
                          document::ProfileExtentMode::Symmetric})
    for(const auto direction:{document::ExtrusionDirection::Forward,
                             document::ExtrusionDirection::Reverse}) {
        auto part=source;
        auto& p=part.history.front().extrusion;
        p.result_type=result;p.extent_mode=extent;p.direction=direction;
        p.length_forward=17;p.length_reverse=9;p.thin_thickness=.5;
        const auto operations=part.kernel_operations();
        const auto bodies=kernel.evaluate_history(operations);
        const auto& refs=bodies.back().mesh.original_references;
        if(baseline.empty())baseline=identities(refs);
        check(identities(refs)==baseline,"Extrusion mode changed automatic-axis identity");
        const auto& request=std::get<kernel::ExtrusionRequest>(operations.front().primitive);
        const auto seeds=kernel::profile_centerlines::seeds(request);
        const auto vector=request.direction;
        const double length=std::sqrt(vector.x*vector.x+vector.y*vector.y+vector.z*vector.z);
        const kernel::Vec3 unit{vector.x/length,vector.y/length,vector.z/length};
        for(const auto& [key,seed]:seeds)for(const bool start:{true,false}) {
            const auto semantic="profile:path-point:"+std::string(start?"start:from:":"end:from:")+key;
            const auto point=std::ranges::find_if(refs.points,[&](const auto& item){return item.reference.semantic_key==semantic;});
            check(point!=refs.points.end(),"Extrusion mode lost an authored endpoint");
            const double t=request.start_offset+(start==request.first_cap_is_start?0:length);
            near(point->position,{seed.x+t*unit.x,seed.y+t*unit.y,seed.z+t*unit.z});
            auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);
            follower.definition=document::ConstructionDefinition::PointReference;
            follower.references={{"",point->reference.owner_id,semantic}};
            check(document::resolve_construction(follower,refs),"Extrusion endpoint rejected a dependent reference");
            near(follower.origin,point->position);
        }
        std::vector<kernel::BodyResult> reopened;
        static_cast<void>(document::PartDocument::from_serialized(part.serialized(bodies),&reopened));
        check(identities(reopened.back().mesh.original_references)==baseline,
            "Extrusion mode lost centerline identities on reopen");
    }
}
void limited_centerline_matrix(const kernel::OcctKernel& kernel) {
    using E=kernel::ExtrusionRequest;
    auto operations=fixture(false).kernel_operations();
    auto& request=std::get<E>(operations.front().primitive);
    const auto expected=identities(kernel.evaluate_history(operations).back().mesh.original_references);
    request.target_face={"upper-datum","plane",{}};
    request.target_is_datum=true;
    request.target_plane_origin={0,0,20};request.target_plane_normal={-.2,0,1};
    request.extent=E::Extent::UpToPlane;
    for(const bool reverse:{false,true})
    for(const bool thin:{false,true}) {
        request.wall=thin?std::optional<kernel::ProfileWall>{{-.25,.25,{}}}:std::nullopt;
        request.reverse_limit=reverse?std::optional<kernel::ExtrusionLimit>{
            {true,{"lower-datum","plane",{}},true,{0,0,-8},{-.1,0,1},{}}}:std::nullopt;
        const auto bodies=kernel.evaluate_history(operations);
        const auto& refs=bodies.back().mesh.original_references;
        check(identities(refs)==expected,"Reference limit changed automatic-axis identity");
        for(const auto& point:refs.points) {
            if(point.reference.semantic_key.starts_with("profile:path-point:end:"))
                near(point.position.z,20+.2*point.position.x);
            if(point.reference.semantic_key.starts_with("profile:path-point:start:"))
                near(point.position.z,reverse?-8+.1*point.position.x:0);
        }
    }
}
void stationary_references(const kernel::OcctKernel& kernel) {
    for(const bool rotated:{false,true}) {
        const auto part=fixture(rotated);
        const auto operations=part.kernel_operations();
        const auto owner=operations.front().owner_id;
        const auto calculated=kernel.evaluate_history(operations);
        const auto& active=calculated.back().mesh.original_references;
        const auto stationary=rotated
            ?kernel::profile_centerlines::stationary(std::get<kernel::RevolutionRequest>(operations.front().primitive),owner)
            :kernel::profile_centerlines::stationary(std::get<kernel::ExtrusionRequest>(operations.front().primitive),owner);
        check(stationary.axes.size()==2&&stationary.points.size()==4,
            "A stationary profile needs two automatic datums and four endpoint identities");
        for(const auto& target:stationary.points) {
            const auto original=std::ranges::find_if(active.points,[&](const auto& point){return point.reference==target.reference;});
            check(original!=active.points.end(),"Disabling an operation changed endpoint identity");
            auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);
            follower.definition=document::ConstructionDefinition::PointReference;
            follower.references={{"",target.reference.owner_id,target.reference.semantic_key}};
            const auto authored=follower.references;
            check(document::resolve_construction(follower,active),"Active endpoint reference failed");
            near(follower.origin,original->position);
            check(document::resolve_construction(follower,stationary),"Stationary endpoint reference failed");
            near(follower.origin,target.position);
            check(follower.references==authored,"Disabling an operation rewrote its follower reference");
            check(document::resolve_construction(follower,active),"Restoring an operation broke its follower");
            near(follower.origin,original->position);
        }
        for(const auto& target:stationary.axes) {
            auto follower=document::PartDocument::create_construction(document::ConstructionKind::Axis);
            follower.definition=document::ConstructionDefinition::AxisReference;
            follower.references={{"",target.reference.owner_id,target.reference.semantic_key}};
            check(document::resolve_construction(follower,stationary),"Stationary automatic axis cannot be referenced");
        }
        const auto seeds=rotated
            ?kernel::profile_centerlines::seeds(std::get<kernel::RevolutionRequest>(operations.front().primitive))
            :kernel::profile_centerlines::seeds(std::get<kernel::ExtrusionRequest>(operations.front().primitive));
        for(const auto& [key,position]:seeds)for(const auto& point:stationary.points)
            if(point.reference.semantic_key.ends_with(key))near(point.position,position);
    }
}

void mirrored_feature_limit(const kernel::OcctKernel& kernel) {
    auto operation=fixture(false).kernel_operations().front();
    auto forward=std::get<kernel::ExtrusionRequest>(operation.primitive);
    forward.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
    forward.target_face={"datum","plane",{}};forward.target_is_datum=true;
    forward.target_plane_origin={0,0,20};forward.target_plane_normal={-.2,0,1};
    auto reverse=forward;reverse.direction={-forward.direction.x,-forward.direction.y,-forward.direction.z};
    reverse.first_cap_is_start=false;reverse.mirror_forward_limit=true;
    kernel::FeatureGroupRequest group;
    group.children={kernel::feature_side_request(forward,"feature",kernel::FeatureSide::End),
        kernel::feature_side_request(reverse,"feature",kernel::FeatureSide::Start)};
    operation.primitive=group;
    const auto bodies=kernel.evaluate_history({operation});near(bodies.back().volume,3520);
    std::size_t positive{},negative{};
    for(const auto& point:bodies.back().mesh.original_references.points) {
        const auto& key=point.reference.semantic_key;
        if(!key.starts_with("profile:path-point:"))continue;
        if(point.position.z>1e-8){near(point.position.z,20+.2*point.position.x);++positive;}
        if(point.position.z<-1e-8){near(point.position.z,-20-.2*point.position.x);++negative;}
    }
    check(positive==2&&negative==2,"Mirrored Feature target did not preserve both automatic paths");
    const auto keys=identities(bodies.back().mesh.original_references);
    std::reverse(group.children.begin(),group.children.end());operation.primitive=group;
    const auto swapped=kernel.evaluate_history({operation});near(swapped.back().volume,3520);
    check(keys==identities(swapped.back().mesh.original_references),"Mirrored Feature limit depends on child evaluation order");
}
void feature_side_ancestry(const kernel::OcctKernel& kernel) {
    for(const auto side:{kernel::FeatureSide::Start,kernel::FeatureSide::End}) {
        const kernel::FeatureSideParent expected{"feature:with:colons",side,"sketch:point:with:colons"};
        const auto key=kernel::feature_side_parent_key(expected);
        const auto recovered=kernel::feature_side_parent(key);
        check(recovered&&*recovered==expected,"Side ancestry cannot recover its exact source parent");
        check(!kernel::feature_side_parent(key+":trailing"),"Side ancestry accepted trailing data");
        check(!kernel::feature_side_parent(key.substr(0,key.size()-1)),"Side ancestry accepted a truncated parent");
    }
    for(const auto* malformed:{"", "feature-side:", "feature-side:0::end:1:x",
        "feature-side:01:x:end:1:y", "feature-side:1:x:unknown:1:y",
        "feature-side:999999999999999999999999999999:x:end:1:y"})
        check(!kernel::feature_side_parent(malformed),"Malformed side ancestry was accepted");

    auto part=fixture(true);
    const auto rotated=std::get<kernel::RevolutionRequest>(part.kernel_operations().front().primitive);
    auto& container=part.history.front();
    container.feature_kind=document::FeatureKind::Extrusion;
    container.extrusion.sketch_id=part.sketches.front().id;
    container.extrusion.origin_centerline=container.extrusion.centroid_centerline=true;
    auto operation=part.kernel_operations().front();
    const auto extruded=std::get<kernel::ExtrusionRequest>(operation.primitive);
    check(extruded.profile_region_id==rotated.profile_region_id,"Fixture does not share one authored profile");
    const auto start=kernel::feature_side_request(extruded,container.feature_id,kernel::FeatureSide::Start);
    const auto end=kernel::feature_side_request(rotated,container.feature_id,kernel::FeatureSide::End);
    const auto replacement=kernel::feature_side_request(extruded,container.feature_id,kernel::FeatureSide::End);
    check(end.profile_region_id==replacement.profile_region_id&&
          end.outer_edge_source_ids==replacement.outer_edge_source_ids&&
          end.outer_vertex_source_ids==replacement.outer_vertex_source_ids,
        "Replacing Revolution with Extrusion changed authored side ancestry");
    check(start.profile_region_id!=end.profile_region_id,"Both sides have the same profile-region child identity");
    for(std::size_t i=0;i<start.outer_edge_source_ids.size();++i) {
        const auto source=kernel::feature_side_parent(start.outer_edge_source_ids[i]);
        check(source&&source->source_id==extruded.outer_edge_source_ids[i]&&
              source->feature_id==container.feature_id&&source->side==kernel::FeatureSide::Start,
            "Side face ancestry lost its original Sketch curve");
    }
    kernel::FeatureGroupRequest group;group.children={start,end};operation.primitive=group;
    const auto bodies=kernel.evaluate_history({operation});
    std::set<std::string> caps;
    for(const auto& face:bodies.back().mesh.original_references.triangle_references)caps.insert(face.semantic_key);
    for(const auto& parent:{start.profile_region_id,end.profile_region_id})
        check(caps.contains("end:from:"+std::to_string(parent.size())+":"+parent),
            "A combined Feature lost an original endpoint cap");
    const auto inactive=kernel::profile_centerlines::stationary(end,operation.owner_id);
    for(const auto& point:inactive.points)
        check(std::ranges::any_of(bodies.back().mesh.original_references.points,
                [&](const auto& active){return active.reference==point.reference;}),
            "Disabling a side changed its scoped automatic endpoint identity");
}
void grouped_original_topology(const kernel::OcctKernel& kernel) {
  for(const bool opposite:{false,true}) {
    auto part=fixture(false);
    auto operation=part.kernel_operations().front();
    const auto source=std::get<kernel::ExtrusionRequest>(operation.primitive);
    auto first=kernel::feature_side_request(source,part.history.front().feature_id,kernel::FeatureSide::Start);
    auto second=kernel::feature_side_request(source,part.history.front().feature_id,kernel::FeatureSide::End);
    first.direction={0,0,opposite?-10.:10.};second.direction={0,0,20};
    // The shorter solid is fully consumed by the longer one. Its references
    // must still describe the authored child, not fragments of the union.
    operation.primitive=first;
    const auto first_body=kernel.evaluate_history({operation}).back();
    operation.primitive=second;
    const auto second_body=kernel.evaluate_history({operation}).back();
    kernel::FeatureGroupRequest group;group.children={first,second};
    for(const bool reversed:{false,true}) {
        if(reversed)std::reverse(group.children.begin(),group.children.end());
        operation.primitive=group;
        const auto combined=kernel.evaluate_history({operation}).back();
        near(combined.volume,second_body.volume+(opposite?first_body.volume:0));
        // Exercise the production native packet codec as well as calculation.
        const auto restored=document::load_body_result(document::serialize_body_result(combined));
        const auto& actual=restored.mesh.original_references;
        for(const auto* body:{&first_body,&second_body}) {
            const auto& expected=body->mesh.original_references;
            for(const auto& edge:expected.edges) {
                const auto found=std::ranges::find_if(actual.edges,[&](const auto& candidate){return candidate.reference==edge.reference;});
                check(found!=actual.edges.end(),"Union lost an original child edge identity");
                check(found->points.size()==edge.points.size(),"Union trimmed an original child edge");
                for(std::size_t i=0;i<edge.points.size();++i)near(found->points[i],edge.points[i]);
            }
            for(const auto& face:expected.triangle_references)
                check(std::ranges::any_of(actual.triangle_references,[&](const auto& found){return found==face;}),
                    "Union lost an original child face identity");
            for(const auto& point:expected.points) {
                const auto found=std::ranges::find_if(actual.points,[&](const auto& candidate){return candidate.reference==point.reference;});
                check(found!=actual.points.end(),"Union lost an original child point identity");
                near(found->position,point.position);
                auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);
                follower.definition=document::ConstructionDefinition::PointReference;
                follower.references={{"",point.reference.owner_id,point.reference.semantic_key}};
                check(document::resolve_construction(follower,actual),"Union broke a child point follower");
                near(follower.origin,point.position);
            }
        }
    }
  }
}
void inactive_profile_history(const kernel::OcctKernel& kernel) {
    for(const bool rotated:{false,true})
    for(const auto side:{kernel::FeatureSide::Start,kernel::FeatureSide::End})
    for(const auto result:{document::ProfileResultType::Solid,document::ProfileResultType::Thin,document::ProfileResultType::Surface}) {
        auto part=fixture(rotated);
        part.history.front().extrusion.result_type=result;
        part.history.front().revolution.result_type=result;
        auto operation=part.kernel_operations().front();
        kernel::FeatureGroupRequest active,inactive;
        const auto add=[&](auto request) {
            request=kernel::feature_side_request(request,part.history.front().feature_id,side);
            if(side==kernel::FeatureSide::Start) {
                request.first_cap_is_start=false;
                if constexpr(std::is_same_v<decltype(request),kernel::ExtrusionRequest>)
                    request.direction=kernel::Vec3{0,0,-20};
                else request.axis_direction=kernel::Vec3{0,-1,0};
            }
            active.children.push_back(request);inactive.reference_profiles.push_back(request);
        };
        if(rotated)add(std::get<kernel::RevolutionRequest>(operation.primitive));
        else add(std::get<kernel::ExtrusionRequest>(operation.primitive));
        operation.primitive=active;
        const auto before=kernel.evaluate_history({operation});
        auto mixed=active;
        const auto opposite=side==kernel::FeatureSide::Start?kernel::FeatureSide::End:kernel::FeatureSide::Start;
        const auto source=part.kernel_operations().front();
        if(rotated)mixed.reference_profiles.push_back(kernel::feature_side_request(
            std::get<kernel::RevolutionRequest>(source.primitive),part.history.front().feature_id,opposite));
        else mixed.reference_profiles.push_back(kernel::feature_side_request(
            std::get<kernel::ExtrusionRequest>(source.primitive),part.history.front().feature_id,opposite));
        operation.primitive=mixed;
        const auto one_disabled=kernel.evaluate_history({operation}).back();
        near(one_disabled.volume,before.back().volume);
        const auto expected_stationary=std::visit([&](const auto& request){return kernel::profile_centerlines::stationary(request,operation.owner_id);},mixed.reference_profiles.front());
        for(const auto& point:expected_stationary.points) {
            const auto found=std::ranges::find_if(one_disabled.mesh.original_references.points,[&](const auto& p){return p.reference==point.reference;});
            check(found!=one_disabled.mesh.original_references.points.end(),"Active side removed inactive side datums");
            near(found->position,point.position);
        }
        operation.primitive=inactive;
        const auto disabled=kernel.evaluate_history_incremental({operation},before);
        const auto& body=disabled.back();
        near(body.volume,0);near(body.surface_area,0);
        check(body.mesh.triangles.empty(),"Inactive side created visible material");
        check(body.source_fingerprint!=before.back().source_fingerprint,"Inactive side reused the active cache");
        const auto restored=document::load_body_result(document::serialize_body_result(body));
        const auto& refs=restored.mesh.original_references;
        for(const auto& edge:before.back().mesh.original_references.edges) {
            if(!edge.reference.semantic_key.starts_with("start:")&&!edge.reference.semantic_key.starts_with("end:"))continue;
            check(std::ranges::any_of(refs.edges,[&](const auto& p){return p.reference==edge.reference;}),"Inactive side lost an endpoint rim");
        }
        for(const auto& face:before.back().mesh.original_references.triangle_references) {
            if(!face.semantic_key.starts_with("start:from:")&&!face.semantic_key.starts_with("end:from:"))continue;
            check(std::ranges::any_of(refs.triangle_references,[&](const auto& p){return p==face;}),"Inactive side lost an endpoint cap");
        }
        for(const auto& point:before.back().mesh.original_references.points) {
            if(!point.reference.semantic_key.starts_with("start:")&&!point.reference.semantic_key.starts_with("end:")&&!point.reference.semantic_key.starts_with("profile:path-point:"))continue;
            const auto found=std::ranges::find_if(refs.points,[&](const auto& p){return p.reference==point.reference;});
            check(found!=refs.points.end(),
                "Inactive side lost an endpoint point");
            near(found->position.z,0);
            auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);
            follower.definition=document::ConstructionDefinition::PointReference;
            follower.references={{"",point.reference.owner_id,point.reference.semantic_key}};
            check(document::resolve_construction(follower,refs),"Inactive history endpoint broke its follower");
            near(follower.origin,found->position);
        }
        operation.primitive=active;
        const auto enabled=kernel.evaluate_history_incremental({operation},disabled);
        near(enabled.back().volume,before.back().volume);
        check(identities(enabled.back().mesh.original_references)==identities(before.back().mesh.original_references),"Reactivation changed automatic path identity");
        // A datum-only operation neither adds nor subtracts from preceding
        // material, and a following real operation still calculates normally.
        auto preceding=fixture(false).kernel_operations().front();
        preceding.body=operation.body;
        const auto base=kernel.evaluate_history({preceding}).back();
        operation.primitive=inactive;
        for(const auto boolean:{kernel::BooleanOperation::Add,kernel::BooleanOperation::Subtract}) {
            operation.operation=boolean;
            near(kernel.evaluate_history({preceding,operation}).back().volume,base.volume);
        }
        operation.operation=kernel::BooleanOperation::Add;
        near(kernel.evaluate_history({operation,preceding}).back().volume,base.volume);
    }
}
void inactive_profile_regions(const kernel::OcctKernel& kernel) {
    auto part=fixture(false);
    static_cast<void>(part.sketches.front().add_circle(10,4,1));
    auto operation=part.kernel_operations().front();
    auto request=std::get<kernel::ExtrusionRequest>(operation.primitive);
    auto island=fixture(false);
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(20,0,24,4));
    sketch.owner_container_id=island.history.front().id;
    island.history.front().extrusion.sketch_id=sketch.id;island.sketches={sketch};
    const auto second=std::get<kernel::ExtrusionRequest>(island.kernel_operations().front().primitive);
    kernel::ExtrusionRequest::ProfileRegion region;
    region.region_id=second.profile_region_id;region.outer_profile=second.outer_profile;
    region.outer_boundary_id=second.outer_boundary_id;
    region.outer_edge_source_ids=second.outer_edge_source_ids;region.outer_vertex_source_ids=second.outer_vertex_source_ids;
    request.additional_profile_regions.push_back(region);
    check(!request.additional_profile_regions.empty(),"Inactive region fixture has only one region");
    operation.primitive=request;
    const auto active=kernel.evaluate_history({operation}).back();
    kernel::FeatureGroupRequest group;group.reference_profiles.push_back(request);
    operation.primitive=group;
    const auto inactive=kernel.evaluate_history({operation}).back();
    std::set<std::string> caps;
    double area=0;
    for(const auto& face:inactive.mesh.original_references.triangle_references) {
        if(!caps.insert(face.semantic_key).second)continue;
        check(face.measured_area.has_value(),"Inactive cap has no measured source area");
        area+=*face.measured_area;
        check(std::ranges::any_of(active.mesh.original_references.triangle_references,[&](const auto& f){return f==face;}),"Inactive region changed cap parent");
    }
    check(caps.size()==4,"Inactive regions lost distinct Start/End caps");
    near(area,2*(96-std::numbers::pi));
    near(inactive.volume,0);near(inactive.surface_area,0);
}
void inactive_cap_target(const kernel::OcctKernel& kernel) {
    auto source=fixture(false).kernel_operations().front();
    const auto request=std::get<kernel::ExtrusionRequest>(source.primitive);
    kernel::FeatureGroupRequest group;group.reference_profiles.push_back(request);
    source.primitive=group;
    const auto datums=kernel.evaluate_history({source});
    const auto& faces=datums.back().mesh.original_references.triangle_references;
    const auto cap=std::ranges::find_if(faces,[](const auto& face){return face.semantic_key.starts_with("end:from:");});
    check(cap!=faces.end(),"Inactive target cap missing");
    auto follower=fixture(false).kernel_operations().front();follower.body=source.body;
    auto& extrusion=std::get<kernel::ExtrusionRequest>(follower.primitive);
    for(auto& point:std::get<kernel::ExtrusionRequest::PolygonProfile>(extrusion.outer_profile).vertices)point.z-=5;
    extrusion.direction={0,0,10};
    extrusion.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
    extrusion.target_face=*cap;extrusion.target_is_datum=false;
    extrusion.target_plane_origin={0,0,0};extrusion.target_plane_normal={0,0,1};
    extrusion.centerlines.origin_enabled=extrusion.centerlines.centroid_enabled=false;
    const auto result=kernel.evaluate_history_incremental({source,follower},datums).back();
    near(result.volume,400);
}
void native_feature_history(const kernel::OcctKernel& kernel) {
    auto part=fixture(true);
    const auto axis=part.history.front().revolution.axis_segment_id;
    auto feature=document::PartDocument::create_feature_container(part.sketches.front().id);
    auto& p=feature.feature;p.axis_segment_id=axis;
    p.origin_centerline=p.centroid_centerline=true;
    p.sides[0].length=20;p.sides[1].operation=document::FeatureSideOperation::Extrusion;p.sides[1].length=7;
    part.sketches.front().owner_container_id=feature.id;
    part.history={feature};
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Feature"));
    graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
    auto bodies=kernel.evaluate_history(part.kernel_operations());near(bodies.back().volume,2160);
    std::vector<kernel::BodyResult> saved;
    auto reopened=document::PartDocument::from_serialized(part.serialized(bodies),&saved);
    check(reopened.history.front().feature_kind==document::FeatureKind::Feature&&reopened.history.front().feature==p,
        "Native Feature lost its type or definition");
    near(kernel.evaluate_history(reopened.kernel_operations()).back().volume,2160);
    const auto directory=std::filesystem::temp_directory_path()/("zima-feature-"+part.document_id);
    check(std::filesystem::create_directory(directory),"Cannot create native Feature test directory");
    const auto file=directory/"feature.prtz";
    part.save(file,bodies);
    const auto from_file=document::PartDocument::load(file,&saved);
    check(from_file.history.front().feature==p,"PRTZ file lost Feature parameters");
    near(kernel.evaluate_history(from_file.kernel_operations()).back().volume,2160);
    std::filesystem::remove(file);
    for(const auto& item:std::filesystem::directory_iterator(directory))std::filesystem::remove(item.path());
    std::filesystem::remove(directory);
    const auto parameters=[&]() -> document::FeatureParameters& {return part.history.front().feature;};
    parameters().sides[1].operation=document::FeatureSideOperation::Revolution;
    bodies=kernel.evaluate_history(part.kernel_operations());
    const auto references=bodies.back().mesh.original_references;
    const auto parent=kernel::feature_side_parent_key({feature.feature_id,kernel::FeatureSide::Start,part.sketches.front().id});
    const auto endpoint=std::ranges::find_if(references.points,[&](const auto& point){
        return point.reference.semantic_key.starts_with("profile:path-point:start:")&&point.reference.semantic_key.ends_with(parent);
    });
    check(endpoint!=references.points.end(),"Native rotated side has no centroid endpoint");
    auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);
    follower.definition=document::ConstructionDefinition::PointReference;
    follower.references={{"",endpoint->reference.owner_id,endpoint->reference.semantic_key}};
    const auto stored_reference=follower.references;
    part.constructions.push_back(follower);part.insert_history_entry(document::PartHistoryKind::Construction,follower.id);
    part.resolve_constructions(references);
    near(part.constructions.back().origin,endpoint->position);
    parameters().sides[1].operation=document::FeatureSideOperation::None;
    const auto disabled=kernel.evaluate_history(part.kernel_operations());near(disabled.back().volume,1600);
    part.resolve_constructions(disabled.back().mesh.original_references);
    check(part.constructions.back().references==stored_reference,"Disabling native Feature rewrote the follower reference");
    near(part.constructions.back().origin.z,0);
    const auto with_follower=document::PartDocument::from_serialized(part.serialized(disabled));
    check(with_follower.constructions.back().references==stored_reference,"Native save lost the dependent Point reference");
    check(part.history.front().feature_id==feature.feature_id,"Operation edit changed Feature identity");
    for(const auto& point:references.points)if(point.reference.semantic_key.starts_with("profile:path-point:")) {
        check(std::ranges::any_of(disabled.back().mesh.original_references.points,
                [&](const auto& p){return p.reference==point.reference;}),
            "Native Feature operation edit lost an automatic endpoint");
    }
    for(const auto result:{document::ProfileResultType::Thin,document::ProfileResultType::Surface}) {
        parameters().result_type=result;parameters().sides[1].operation=document::FeatureSideOperation::Extrusion;
        const auto calculated=kernel.evaluate_history(part.kernel_operations());
        if(result==document::ProfileResultType::Surface) {near(calculated.back().volume,0);near(calculated.back().surface_area,972);}
        else check(calculated.back().volume>0,"Native thin Feature has no volume");
    }
    parameters().result_type=document::ProfileResultType::Solid;
    parameters().sides[0].operation=parameters().sides[1].operation=document::FeatureSideOperation::None;
    const auto reference_only=kernel.evaluate_history(part.kernel_operations());
    near(reference_only.back().volume,0);near(reference_only.back().surface_area,0);
    check(!reference_only.back().mesh.original_references.points.empty(),"Native reference-only Feature lost its points");
    const auto closed=part.sketches.front();
    part.erase_history_object(follower.id);
    // Empty and open sketches are valid only while both sides are inactive.
    for(const bool open:{false,true}) {
        part.sketches.front().segments.clear();
        part.sketches.front().points.clear();
        part.sketches.front().constraints.clear();
        part.sketches.front().dimensions.clear();
        if(open) {
            part.sketches.front().points=closed.points;
            part.sketches.front().segments.push_back(closed.segments.front());
        }
        const auto requests=part.kernel_operations();
        const auto calculated=kernel.evaluate_history(requests);
        near(calculated.back().volume,0);near(calculated.back().surface_area,0);
        const auto& refs=calculated.back().mesh.original_references;
        for(const auto& old:reference_only.back().mesh.original_references.points) {
            if(old.reference.semantic_key.find("centerline:from:origin:")==std::string::npos)continue;
            check(std::ranges::any_of(refs.points,[&](const auto& point){return point.reference==old.reference;}),
                "Sketch-only Feature lost its persistent origin endpoints");
        }
        check(part.feature_preview_edges(part.history.front()).empty(),"Sketch-only Feature created a body preview");
        const auto roundtrip=document::PartDocument::from_serialized(part.serialized(calculated));
        near(kernel.evaluate_history(roundtrip.kernel_operations()).back().volume,0);
    }
}

void logical_feature_rail_treatment(const kernel::OcctKernel& kernel) {
    auto part=fixture(false);
    auto& source=part.history.front();
    source.feature_kind=document::FeatureKind::Feature;
    source.feature=document::FeatureParameters{};
    source.feature.sketch_id=part.sketches.front().id;
    source.feature.sides[0].operation=
        document::FeatureSideOperation::Extrusion;
    source.feature.sides[0].length=12.;
    source.feature.sides[1].operation=
        document::FeatureSideOperation::None;
    const auto source_id=source.id;
    const auto one_side=kernel.evaluate_history(part.kernel_operations());
    const auto rail=std::ranges::find_if(
        one_side.back().mesh.original_references.edges,
        [&](const auto& edge) {
            constexpr std::string_view prefix="generated:";
            if(edge.reference.owner_id!=source_id||
                    !edge.reference.semantic_key.starts_with(prefix))
                return false;
            const auto parent=kernel::feature_side_parent(
                std::string_view(edge.reference.semantic_key).substr(
                    prefix.size()));
            return parent&&parent->feature_id==source.feature_id&&
                parent->side==kernel::FeatureSide::End;
        });
    check(rail!=one_side.back().mesh.original_references.edges.end(),
        "One-sided Feature has no stable longitudinal rail");
    const auto counterpart=kernel::feature_side_rail_counterpart(
        rail->reference);
    check(counterpart.has_value(),
        "Feature rail has no opposite-side logical identity");
    auto fillet=document::PartDocument::create_fillet_container(
        {rail->reference});
    fillet.edge_treatment.primary_size=1.;
    fillet.edge_treatment.calculation_method=
        document::EdgeTreatmentParameters::CalculationMethod::Zima;
    part.history.push_back(fillet);
    auto graph=part.body_history;
    graph.insert({document::PartHistoryKind::Feature,fillet.id});
    part.set_body_history(std::move(graph));
    part.resolve_constructions();
    const auto rounded_one=kernel.evaluate_history(part.kernel_operations());

    auto two_sided=part;
    auto* two_source=two_sided.find_container(source_id);
    two_source->feature.sides[1].operation=
        document::FeatureSideOperation::Extrusion;
    two_source->feature.sides[1].length=7.;
    const auto expanded=kernel.evaluate_history(two_sided.kernel_operations());
    auto explicit_two=two_sided;
    explicit_two.find_container(fillet.id)->edge_treatment.routes={{
        rail->reference,*counterpart}};
    const auto explicit_expanded=kernel.evaluate_history(
        explicit_two.kernel_operations());
    near(expanded.back().volume,explicit_expanded.back().volume);
    near(expanded.back().surface_area,explicit_expanded.back().surface_area);
    check(two_sided.find_container(fillet.id)->edge_treatment.routes==
            std::vector<std::vector<kernel::EdgeReference>>{{rail->reference}},
        "Expanding a Feature rail rewrote its persisted Fillet selection");

    auto opposite_only=two_sided;
    opposite_only.find_container(source_id)->feature.sides[0].operation=
        document::FeatureSideOperation::None;
    const auto surviving=kernel.evaluate_history(
        opposite_only.kernel_operations());
    auto explicit_surviving=opposite_only;
    explicit_surviving.find_container(fillet.id)->edge_treatment.routes={{
        *counterpart}};
    const auto expected_surviving=kernel.evaluate_history(
        explicit_surviving.kernel_operations());
    near(surviving.back().volume,expected_surviving.back().volume);
    near(surviving.back().surface_area,
        expected_surviving.back().surface_area);

    std::vector<kernel::BodyResult> restored;
    const auto reopened=document::PartDocument::from_serialized(
        two_sided.serialized(expanded),&restored);
    check(reopened.find_container(fillet.id)->edge_treatment.routes==
            std::vector<std::vector<kernel::EdgeReference>>{{rail->reference}},
        "Native reopening rewrote a logical Feature rail selection");
    const auto rebuilt=kernel.evaluate_history(reopened.kernel_operations());
    near(rebuilt.back().volume,expanded.back().volume);
    near(rebuilt.back().surface_area,expanded.back().surface_area);

    document::DocumentSession session(part,rounded_one);
    session.commit(two_sided,expanded);
    check(session.undo()&&
            session.document().find_container(source_id)->
                feature.sides[1].operation==
                    document::FeatureSideOperation::None,
        "Logical Feature rail expansion lacks Undo");
    check(session.redo()&&
            session.document().find_container(source_id)->
                feature.sides[1].operation==
                    document::FeatureSideOperation::Extrusion,
        "Logical Feature rail expansion lacks Redo");
    std::cout<<"Feature rail Fillet: one/two/opposite branch, native reopen and Undo/Redo passed\n";
}
void bounded_feature_rotations(const kernel::OcctKernel& kernel) {
    auto baseline=fixture(true);baseline.history.front().revolution.angle_degrees=360;
    const auto full_volume=kernel.evaluate_history(baseline.kernel_operations()).back().volume;
    auto part=fixture(true);const auto axis=part.history.front().revolution.axis_segment_id;
    auto& feature=part.history.front();feature.feature_kind=document::FeatureKind::Feature;
    auto& p=feature.feature;p.sketch_id=part.sketches.front().id;p.axis_segment_id=axis;
    for(auto& side:p.sides){side.operation=document::FeatureSideOperation::Revolution;side.angle_degrees=180;}
    near(kernel.evaluate_history(part.kernel_operations()).back().volume,full_volume);
    check(!part.feature_preview_edges(feature).empty(),"Two half-turn preview missing");
    p.sides[0].angle_degrees=300;document::normalize_feature_rotations(p,0);
    near(kernel.evaluate_history(part.kernel_operations()).back().volume,full_volume);
    p.sides[0].rotation_extent=document::FeatureRotationExtent::Full;document::normalize_feature_rotations(p,0);
    near(kernel.evaluate_history(part.kernel_operations()).back().volume,full_volume);
    const auto reopened=document::PartDocument::from_serialized(part.serialized());
    check(reopened.history.front().feature==p,"Rotation normalization did not survive serialization");
    p.sides[0].rotation_extent=document::FeatureRotationExtent::UpTo;
    p.sides[1].operation=document::FeatureSideOperation::Revolution;
    p.sides[1].rotation_extent=document::FeatureRotationExtent::UpTo;
    for(auto& side:p.sides) {
        document::ExtrusionParameters::EndTarget target;target.kind=document::EndTargetKind::Plane;
        target.reference={"target","face:plane",{}};target.fallback_normal={1,0,0};side.targets={target};
    }
    near(kernel.evaluate_history(part.kernel_operations()).back().volume,full_volume);
    check(!part.feature_preview_edges(feature).empty(),"Reference-limited full-turn preview missing");
    p.sides[1].targets[0].fallback_normal={-1,0,0};
    const auto targets=p.sides;
    const auto rejected=[&](auto action) {
        try{action();}catch(const std::exception& e){
            check(std::string(e.what())=="Combined rotation angle must not exceed 360 degrees.","Wrong rotation conflict");return;
        }throw std::runtime_error("Overlapping reference-limited rotations were accepted");
    };
    rejected([&]{static_cast<void>(part.kernel_operations());});
    rejected([&]{static_cast<void>(part.feature_preview_edges(feature));});
    check(p.sides==targets,"Rotation conflict changed an oriented target");
    p.symmetric=true;
    rejected([&]{static_cast<void>(part.kernel_operations());});
    rejected([&]{static_cast<void>(part.feature_preview_edges(feature));});
    p.symmetric=false;p.sides[1].operation=document::FeatureSideOperation::Extrusion;p.sides[1].length=20;
    check(!part.feature_preview_edges(feature).empty(),"Mixed operation preview was restricted");
    check(kernel.evaluate_history(part.kernel_operations()).back().volume>0,"Mixed rotation/extrusion was restricted");
}
void mixed_feature_directions(const kernel::OcctKernel& kernel) {
    for(const bool opposite_profile:{false,true})
    for(const bool reversed_axis:{false,true})for(const std::size_t rotation_side:{0u,1u}) {
        auto part=fixture(true);auto& sketch=part.sketches.front();
        if(opposite_profile)for(auto& point:sketch.points)point.x=-point.x;
        auto& feature=part.history.front();const auto axis_id=feature.revolution.axis_segment_id;
        auto& axis=*std::ranges::find(sketch.segments,axis_id,&sketcher::SketchSegment::id);
        if(reversed_axis)std::swap(axis.first_point_id,axis.second_point_id);
        feature.feature_kind=document::FeatureKind::Feature;
        feature.feature.sketch_id=sketch.id;feature.feature.axis_segment_id=axis_id;
        feature.feature.sides[rotation_side].operation=document::FeatureSideOperation::Revolution;
        feature.feature.sides[rotation_side].angle_degrees=60;
        feature.feature.sides[1-rotation_side].operation=document::FeatureSideOperation::Extrusion;
        feature.feature.sides[1-rotation_side].length=7;
        const auto operations=part.kernel_operations();
        const auto body=kernel.evaluate_history(operations).back();
        near(body.volume,560+800*std::numbers::pi/3);
        auto isolated=part;isolated.history.front().feature.sides[1-rotation_side].operation=document::FeatureSideOperation::None;
        const auto rotated=kernel.evaluate_history(isolated.kernel_operations()).back();
        for(const auto point:rotated.mesh.vertices)
            check(point.z*(rotation_side==0?1:-1)>-1e-8,"Feature rotation starts on the opposite authored side to extrusion");
        const auto preview=isolated.feature_preview_edges(isolated.history.front());
        check(!preview.empty(),"Rotation preview missing");
        for(const auto& edge:preview)for(const auto point:edge.points)
            check(point.z*(rotation_side==0?1:-1)>-1e-8,"Feature preview rotates into the wrong half-space");
        std::vector<kernel::BodyResult> saved;
        const auto reopened=document::PartDocument::from_serialized(part.serialized({body}),&saved);
        check(saved.size()==1 && reopened.history.front().feature==feature.feature,
            "Mixed Feature lost calculated geometry or authored side parameters on reopening");
        near(kernel.evaluate_history(reopened.kernel_operations()).back().volume,body.volume);
    }
}
void grouped_surface_history(const kernel::OcctKernel& kernel) {
    auto base=fixture(false).kernel_operations().front();
    const auto solid=kernel.evaluate_history({base}).back();
    auto first=std::get<kernel::ExtrusionRequest>(base.primitive);first.surface_result=true;
    first.direction={0,0,10};
    auto second=first;second.direction={0,0,-10};second.first_cap_is_start=false;
    kernel::FeatureGroupRequest group;
    group.children={kernel::feature_side_request(first,"surface",kernel::FeatureSide::End),
                    kernel::feature_side_request(second,"surface",kernel::FeatureSide::Start)};
    auto surface=base;surface.owner_id="surface";surface.primitive=group;
    const auto standalone=kernel.evaluate_history({surface}).back();
    const auto combined=kernel.evaluate_history({base,surface}).back();
    near(combined.volume,solid.volume);
    near(combined.surface_area,solid.surface_area+standalone.surface_area);
}
void verify_hidden_sketch_axis_drawing(const kernel::OcctKernel& kernel) {
    auto part=fixture(false);auto& sketch=part.sketches.front();
    const auto axis=sketch.add_segment(0,-2,0,10);sketch.set_segment_centerline(axis,true);
    check(!sketch.geometry_visible_in_3d(axis),"Unused construction axis is visible in the model by default");
    const auto owner=sketch.id,key="segment:"+axis;
    const auto contains=[&](const auto& edges){return std::ranges::any_of(edges,[&](const auto& edge){return edge.reference.owner_id==owner&&edge.reference.semantic_key==key;});};
    check(contains(sketch.viewer_mesh().edges),"Hidden model axis is unavailable while editing its Sketch");
    check(!contains(part.construction_viewer_mesh().edges),"Non-rotation construction axis leaked into model datums");
    const auto calculated=kernel.evaluate_history(part.kernel_operations());
    std::vector<kernel::BodyResult> restored;
    auto reopened=document::PartDocument::from_serialized(part.serialized(calculated),&restored);
    check(!reopened.sketches.front().geometry_visible_in_3d(axis),"Native reopen changed model axis visibility");
    workspace::Workspace live;const auto id=reopened.document_id;live.add_part(std::move(reopened),std::move(restored));
    const auto sources=workspace::drawing_annotation_sources(&live,id,"hidden-axis.prtz");
    check(std::ranges::any_of(sources,[&](const auto& source){return contains(source.construction);}),
        "Hiding the unused axis in the model removed its Drawing source");
    drawing::DrawingView view;view.id="hidden-axis-view";view.source_document_id=id;
    drawing::refresh_model_annotations(view,sources);
    const auto annotation=std::ranges::find_if(view.model_annotations,[&](const auto& item){return item.source.owner_id==owner&&item.source.semantic_id==key;});
    check(annotation!=view.model_annotations.end()&&annotation->kind==drawing::ModelAnnotationKind::Construction&&!annotation->curves.empty(),
        "A model-hidden construction axis cannot be projected as a Drawing annotation");
    std::cout<<"Unused Sketch axis: hidden in model, editable in Sketcher, native reopen and Drawing annotation available passed\n";
}

void two_sided_feature_seams(const kernel::OcctKernel& kernel) {
    for(int profile=0;profile<3;++profile)for(bool reversed:{false,true})for(bool symmetric:{false,true}) {
        auto part=fixture(false);auto& sketch=part.sketches.front();
        sketch=sketcher::Sketch::create_default();sketch.owner_container_id=part.history.front().id;
        if(profile==0)static_cast<void>(sketch.add_rectangle(-5,-4,5,4));
        else if(profile==1)static_cast<void>(sketch.add_circle(0,0,5));
        else {static_cast<void>(sketch.add_arc(0,0,5,0,-5,0));static_cast<void>(sketch.add_segment(-5,0,5,0));}
        auto& feature=part.history.front();feature.feature_kind=document::FeatureKind::Feature;
        feature.feature.sketch_id=sketch.id;feature.feature.symmetric=symmetric;feature.feature.reversed_sides=reversed;
        for(auto& side:feature.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=10;}
        if(!symmetric)feature.feature.sides[1].length=7;
        part.resolve_constructions();auto bodies=kernel.evaluate_history(part.kernel_operations());
        const double area=profile==0?80:25*std::numbers::pi/(profile==2?2:1);
        near(bodies.back().volume,area*(symmetric?20:17));
        std::set<std::string> sides;
        auto inspect=[&](const kernel::ViewerMesh& mesh) {
            unsigned count{};
            for(const auto& edge:mesh.edges)if(kernel::opposite_feature_side_faces(edge)) {
                ++count;check(!edge.parameter_seam,"An authored two-side join is hidden as a UV seam");
                for(const auto& point:edge.points)near(point.z,0.);
                for(const auto& face:edge.edge_treatment_side_references)sides.insert(face.semantic_key);
            }
            check(count>0,"Two-sided Feature lost its shared topological boundary");
            check(sides.size()>=2,"Opposite side faces were merged");
            auto only=mesh;std::erase_if(only.edges,[](const auto& edge){return !kernel::opposite_feature_side_faces(edge);});
            // No silhouettes: isolate the authored join while retaining its
            // real adjacent-face inward directions for drawing filtering.
            only.vertices.clear();only.triangles.clear();only.triangle_references.clear();only.original_references={};
            drawing::DrawingView view;view.camera=drawing::standard_camera(drawing::ViewOrientation::Isometric);
            drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(only));
            check(view.projected_edges.empty()&&drawing::project_edges(only,view.camera).empty(),"Smooth authored join leaked into a Drawing");
            // A real crease at the same ancestry boundary must survive.
            for(auto& edge:only.edges)for(auto& v:edge.edge_treatment_side_directions[1])v={1,0,1};
            check(!drawing::project_edges(only,view.camera).empty(),"Drawing suppressed a real crease");
        };
        inspect(bodies.back().mesh);const auto initial=sides;
        std::vector<kernel::BodyResult> cache;auto saved=document::PartDocument::from_serialized(part.serialized(bodies),&cache);
        sides.clear();inspect(cache.back().mesh);check(sides==initial,"Native reopen changed side identity");
        saved.history.front().feature.sides[0].length=13;
        auto edited=kernel.evaluate_history(saved.kernel_operations());sides.clear();inspect(edited.back().mesh);
        check(sides==initial,"Length edit changed the authored face branches");
    }
    std::cout<<"Two-sided rectangle/circle/arc: both directions, symmetric/unequal lengths, visible joins, distinct ancestry, native reopen, edits and interactive/precise Drawing suppression passed\n";
}

int main(){try {
 if(std::getenv("ZIMA_VERIFY_FEATURE_SEAMS_ONLY")){kernel::OcctKernel kernel;two_sided_feature_seams(kernel);return 0;}
 coincident_revolution_endpoints();
 using E=kernel::ExtrusionRequest;E request;request.centerlines.origin={0,0,0};request.centerlines.normal={0,0,1};
 request.outer_profile=E::PolygonProfile{{{0,0,0},{20,0,0},{20,10,0},{0,10,0}}};
 near(kernel::profile_centerlines::centroid(request),{10,5,0});
 request.inner_profiles={E::CircleProfile{{5,5,0},2}};
 const double hole=4*std::numbers::pi;near(kernel::profile_centerlines::centroid(request),{(2000-5*hole)/(200-hole),5,0});
 request.outer_profile=E::CurvedProfile{{E::ArcCurve{{-3,0,0},{0,3,0},{3,0,0}},E::LineCurve{{3,0,0},{-3,0,0}}}};request.inner_profiles.clear();
 near(kernel::profile_centerlines::centroid(request),{0,4/std::numbers::pi,0});
 request.outer_profile=E::CurvedProfile{{E::ArcCurve{{7,4,0},{10,7,0},{13,4,0}},E::LineCurve{{13,4,0},{7,4,0}}}};
 near(kernel::profile_centerlines::centroid(request),{10,4+4/std::numbers::pi,0});
 request.outer_profile=E::EllipseProfile{{3,7,0},{1,0,0},5,2};near(kernel::profile_centerlines::centroid(request),{3,7,0});
 E::BSplineCurve parabola;parabola.start={-1,0,0};parabola.end={1,0,0};parabola.control_points={{-1,0,0},{0,1,0},{1,0,0}};parabola.degree=2;parabola.knots={0,0,0,1,1,1};parabola.weights={1,1,1};
 request.outer_profile=E::CurvedProfile{{parabola,E::LineCurve{{1,0,0},{-1,0,0}}}};near(kernel::profile_centerlines::centroid(request),{0,.2,0});
 request.centerlines.origin={3,5,7};request.centerlines.normal={1,0,0};request.outer_profile=E::PolygonProfile{{{3,5,7},{3,15,7},{3,15,13},{3,5,13}}};near(kernel::profile_centerlines::centroid(request),{3,10,10});
 kernel::OcctKernel kernel;
 two_sided_feature_seams(kernel);
 verify_hidden_sketch_axis_drawing(kernel);
 axis_display_contract(kernel);
 mixed_feature_directions(kernel);
 bounded_feature_rotations(kernel);
 logical_feature_rail_treatment(kernel);
 inactive_profile_history(kernel);
 inactive_profile_regions(kernel);
 inactive_cap_target(kernel);
 native_feature_history(kernel);
 grouped_surface_history(kernel);
 grouped_original_topology(kernel);
 grouped_centerlines(kernel);
 body_cursor_profile_axes(kernel);
 repeated_mixed_state_centerlines(kernel);
 disconnected_twist(kernel);
 grouped_profile_axes(kernel);
 individual_profile_centroid_axes(kernel);
 extrusion_identity_matrix(kernel);
 limited_centerline_matrix(kernel);
 mirrored_feature_limit(kernel);
 stationary_references(kernel);
 feature_side_ancestry(kernel);
 for(bool revolve:{false,true}){
  auto part=fixture(revolve);auto operations=part.kernel_operations();auto bodies=kernel.evaluate_history(operations);const auto original=identities(bodies.back().mesh.original_references);
  check(!original.empty(),"Profile references absent from persisted packet");
  auto disabled=part;if(revolve)disabled.history.front().revolution.origin_centerline=disabled.history.front().revolution.centroid_centerline=false;else disabled.history.front().extrusion.origin_centerline=disabled.history.front().extrusion.centroid_centerline=false;
  auto plain=kernel.evaluate_history(disabled.kernel_operations());near(plain.back().volume,bodies.back().volume);check(identities(plain.back().mesh.original_references).empty(),"Disabled options created centerlines");
  auto changed=part;if(revolve)changed.history.front().revolution.angle_degrees=135;else changed.history.front().extrusion.length_forward=25;
  auto moved=kernel.evaluate_history(changed.kernel_operations());check(identities(moved.back().mesh.original_references)==original,"Extent edit changed reference identity");
  check(moved.back().source_fingerprint!=bodies.back().source_fingerprint,"Centerline extent reused stale cache");
  nlohmann::json data;document::save_profile_parameters(changed.history.front(),data);auto restored=changed.history.front();document::load_profile_parameters(restored,data);
  check(restored.extrusion==changed.history.front().extrusion&&restored.revolution==changed.history.front().revolution,"Centerline options did not round-trip");
  if(revolve){
   const auto& refs=moved.back().mesh.original_references;check(refs.edges.end()!=std::ranges::find_if(refs.edges,[](const auto& e){return e.reference.semantic_key.starts_with("centerline:from:centroid:")&&e.exact_spline.has_value();}),"Rotated centerline has no exact curve");
   changed.history.front().revolution.angle_degrees=360;auto full=kernel.evaluate_history(changed.kernel_operations());
   check(std::ranges::none_of(full.back().mesh.original_references.points,[](const auto& p){return p.reference.semantic_key.starts_with("profile:path-point:")&&p.reference.semantic_key.find(":from:centerline:")!=std::string::npos;}),"Full revolution exposed an unwanted path grip point");
   changed.history.front().revolution.angle_degrees=135;
  }else {
   const auto& refs=moved.back().mesh.original_references;check(original.size()==6,"Extrusion requires two axes and four endpoints");
   for(const auto& point:refs.points)if(point.reference.semantic_key.starts_with("profile:path-point:end:"))near(point.position.z,25);
   auto& r=std::get<E>(operations.front().primitive);r.extent=E::Extent::UpToPlane;r.target_is_datum=true;r.target_face={"origin","plane:xy",{}};r.target_plane_origin={0,0,20};r.target_plane_normal={-.5,0,1};
   const auto clipped=kernel.evaluate_history(operations);for(const auto& point:clipped.back().mesh.original_references.points)if(point.reference.semantic_key.starts_with("profile:path-point:end:"))near(point.position.z,20+.5*point.position.x);
  }
  std::vector<kernel::BodyResult> reopened_results;auto reopened=document::PartDocument::from_serialized(changed.serialized(moved),&reopened_results);
  check(identities(reopened_results.back().mesh.original_references)==identities(moved.back().mesh.original_references),"Native save/reopen lost centerline references");
  const auto& refs=reopened_results.back().mesh.original_references;
  for(const auto& point:refs.points)if(point.reference.semantic_key.starts_with("profile:path-point:end:")) {
   auto follower=document::PartDocument::create_construction(document::ConstructionKind::Point);follower.definition=document::ConstructionDefinition::PointReference;
   follower.references={{"",point.reference.owner_id,point.reference.semantic_key}};
   check(document::resolve_construction(follower,refs),"Downstream point cannot bind profile endpoint");near(follower.origin,point.position);
  }
  if(!revolve){
   const auto axis=std::ranges::find_if(refs.axes,[](const auto& a){return a.reference.semantic_key.starts_with("centerline:from:centroid:");});
   check(axis!=refs.axes.end(),"Centroid axis missing");auto follower=document::PartDocument::create_construction(document::ConstructionKind::Axis);follower.definition=document::ConstructionDefinition::AxisReference;follower.references={{"",axis->reference.owner_id,axis->reference.semantic_key}};
   check(document::resolve_construction(follower,refs),"Downstream axis cannot bind centroid axis");
   check(std::ranges::any_of(moved.back().mesh.axes,[&](const auto& a){return a.reference==axis->reference;}),"Profile axis is not visible in ordinary View");
  }
  document::DocumentSession session(part);session.commit(changed,moved);check(session.undo(),"Centerline edit lacks Undo");check(session.redo(),"Centerline edit lacks Redo");
 }
 std::cout<<"Profile centerlines: analytic moments, holes, stable references, end limits, exact arcs, full rotation and persistence passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
