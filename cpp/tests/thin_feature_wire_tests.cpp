#include "../app/authored_feature_wire.hpp"
#include "../app/feature_view_cue_policy.hpp"
#include "thin_wire_verification.hpp"
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/edge_treatment_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <QCoreApplication>
#include <cstdint>
#include <iostream>
#include <set>
#include <cmath>
#include <numbers>

using namespace zima;
namespace {
void require(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
void sketch_wire_matrix() {
    unsigned cases{};
    for(int kind=0;kind<3;++kind)for(bool closed:{false,true})for(bool interpolating:{false,true})
    for(bool placed:{false,true})for(auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ}) {
        auto doc=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        sketch.plane=plane;sketch.plane_auto=false;sketch.refresh_default_frame();
        static_cast<void>(sketch.add_bspline({{-15,-12},{-5,-4},{1,7},{9,22},{25,25}},3,closed,false,1e-6,interpolating));
        auto feature=kind==0?document::PartDocument::create_sketch_container():document::PartDocument::create_feature_container(sketch.id);
        if(kind==1)feature.feature.type=document::FeatureType::Sketch;
        if(kind==2)for(auto& side:feature.feature.sides)side.operation=document::FeatureSideOperation::None;
        sketch.owner_container_id=feature.id;doc.history={feature};doc.sketches={sketch};
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Native Sketch wire");graph.insert({document::PartHistoryKind::Feature,feature.id});
        if(placed){auto positioned=*graph.find(body);positioned.scope.placement={11,7,-3,20,30,40};graph.update_body(std::move(positioned));}
        doc.set_body_history(graph);doc.resolve_constructions();
        kernel::BodyResult stale;stale.mesh.original_references.edges={{{{-999,0,0},{999,0,0}},{feature.id,"stale-support",{}}}};
        document::DocumentSession session(doc,{stale});
        const auto verify=[&] {
            const auto before=session.document().serialized();const auto& native=session.document().sketches.front();
            auto expected=native.viewer_mesh();native.filter_hidden_3d_geometry(expected);expected=session.document().place_body_mesh(std::move(expected),body);
            const auto wire=app::authored_feature_wire(session,feature.id);
            require(wire.size()==1&&wire.front().points==expected.edges.front().points,"Pure Sketch wire differs from native interpolation or includes stale datum geometry");
            const auto child=app::authored_feature_wire(session,native.id);
            require(child.size()==wire.size()&&child.front().points==wire.front().points,"Explicit Sketch child used a different profile wire");
            require(session.document().serialized()==before,"Sketch wire preparation changed the document");
        };
        verify();
        for(int edit=0;edit<3;++edit) {
            auto changed=session.document();auto& source=changed.sketches.front();const auto p=source.points.front();
            require(source.move_point(p.id,p.x+.3,p.y+.2),"Free spline point did not move in selection-wire matrix");
            source=sketcher::Sketch::from_serialized(source.serialized());session.commit(changed,session.calculated_boundaries());verify();
            require(session.undo(),"Sketch wire edit Undo failed");verify();require(session.redo(),"Sketch wire edit Redo failed");verify();
        }
        ++cases;
    }
    std::cout<<cases<<" pure Sketch wire cases: legacy/current/empty Modeling roles, open/closed control/interpolating splines, XY/XZ and placed Body frames, repeated edits/native readback/Undo/Redo passed"<<std::endl;
}
void copy_wire_matrix() {
    for(bool placed:{false,true})for(bool pattern:{false,true}) {
        auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_rectangle(2,3,12,9));
        auto source=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=source.id;
        source.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;source.feature.sides[0].length=20;
        auto copy=document::PartDocument::create_feature_container(sketch.id);copy.feature_kind=document::FeatureKind::DerivedCopy;
        copy.derived_copy.source_ids={source.id};copy.placement.x=30;
        copy.derived_copy.reference.owner_id=copy.container_origin.id;copy.derived_copy.reference.semantic_key="origin:plane:yz";
        if(pattern) {
            kernel::PatternRequest request;request.circular=true;request.count=3;request.angle_degrees=45;
            copy.derived_copy.pattern=request;copy.derived_copy.reference.semantic_key="origin:axis:z";
        }
        part.history={source,copy};part.sketches={sketch};document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Authored copy wire");graph.insert({document::PartHistoryKind::Feature,source.id});graph.insert({document::PartHistoryKind::Feature,copy.id});
        if(placed){auto positioned=*graph.find(body);positioned.scope.placement={11,7,-3,20,30,40};graph.update_body(positioned);}
        part.set_body_history(graph);part.resolve_constructions();
        // Deliberately incomplete later result geometry cannot define a copy's
        // authored wire. Selection must recover every source preview stroke.
        kernel::BodyResult later;later.mesh.original_references.edges={{{{0,0,0},{1,0,0}},{source.id,"later-fragment",{}}}};
        document::DocumentSession session(part,{later});const auto before=session.document().serialized();
        kernel::ViewerMesh expected;expected.edges=app::authored_feature_wire(session,source.id);
        kernel::ViewerReferenceGeometry local;local.edges=expected.edges;expected.edges=part.construction_reference_geometry_for(body,local).edges;
        const auto& definition=*part.find_container(copy.id);auto parameters=definition.derived_copy;
        document::PartDocument::resolve_copy_reference(parameters,copy.id,definition.placement,{});
        std::vector<kernel::ViewerEdge> local_expected;
        if(pattern)for(unsigned i=1;i<3;++i){auto mesh=kernel::pattern_copy_mesh(expected,*parameters.pattern,i);local_expected.insert(local_expected.end(),mesh.edges.begin(),mesh.edges.end());}
        else local_expected=kernel::mirrored_viewer_mesh(expected,parameters.resolved_plane,copy.id).edges;
        expected.edges=std::move(local_expected);expected=part.place_body_mesh(std::move(expected),body);
        const auto actual=app::authored_feature_wire(session,copy.id);
        require(!actual.empty()&&actual.size()==expected.edges.size(),"Mirror/Pattern selection lost source preview strokes");
        for(std::size_t i=0;i<actual.size();++i)require(actual[i].points==expected.edges[i].points,"Mirror/Pattern wire differs from its creation preview");
        require(session.document().serialized()==before,"Copy wire inspection changed the native document");
    }
    std::cout<<"Mirror/Pattern authored wire: local/placed Body and incomplete downstream geometry passed"<<std::endl;
}
void line_bend_wire(const kernel::OcctKernel& engine) {
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Line Bend authored wire");
    auto flat=document::PartDocument::create_sketch_container();
    flat.feature_kind=document::FeatureKind::Flat;
    flat.flat.thickness_override=true;flat.flat.thickness=2;
    flat.flat.direction=document::ExtrusionDirection::Reverse;
    auto profile=sketcher::Sketch::create_default();
    profile.owner_container_id=flat.id;flat.flat.sketch_id=profile.id;
    static_cast<void>(profile.add_rectangle(-50,-40,50,40));
    part.insert_history_entry(document::PartHistoryKind::Feature,flat.id);
    part.history.push_back(flat);part.sketches.push_back(profile);
    auto bend=document::PartDocument::create_sketch_container();
    bend.feature_kind=document::FeatureKind::LineBend;
    bend.line_bend.radius=5;bend.line_bend.angle_degrees=90;
    bend.line_bend.thickness_override=true;bend.line_bend.thickness=2;
    bend.line_bend.k_factor_override=true;bend.line_bend.k_factor=.5;
    auto line=sketcher::Sketch::create_default();
    line.owner_container_id=bend.id;bend.line_bend.sketch_id=line.id;
    bend.line_bend.segment_id=line.add_segment(-50,0,50,0);
    part.insert_history_entry(document::PartHistoryKind::Feature,bend.id);
    part.history.push_back(bend);part.sketches.push_back(line);
    const auto calculated=engine.evaluate_history(part.kernel_operations());
    require(!calculated.empty()&&calculated.back().calculation_errors.empty(),
        "Line Bend authored-wire fixture did not calculate");
    document::DocumentSession session(part,calculated);
    const auto wire=app::authored_feature_wire(session,bend.id);
    require(wire.size()>1&&std::ranges::all_of(wire,[&](const auto& edge) {
            return edge.reference.owner_id==bend.id;
        })&&std::ranges::any_of(wire,[](const auto& edge) {
            return edge.points.size()>3;
        }),"Line Bend selection reused only its source line or the old Flat wire");
    const auto& output=calculated.back().body_outputs.at(body)->mesh;
    require(std::ranges::all_of(output.triangle_references,
            [&](const auto& face) {
                return face.display_owner_id==bend.id;
            }),"Line Bend faces do not present the authored Line Bend owner");
}
void planar_surface_wire_and_cues(const kernel::OcctKernel& engine) {
    auto part=document::PartDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(-10,-5,20,10));
    auto feature=document::PartDocument::create_feature_container(sketch.id);
    feature.feature.result_type=document::ProfileResultType::Surface;
    feature.feature.profile_plane_offset=3;
    for(auto& side:feature.feature.sides)
        side.operation=document::FeatureSideOperation::None;
    sketch.owner_container_id=feature.id;sketch.plane_offset=3;
    part.history={feature};part.sketches={sketch};
    document::BodyHistoryGraph graph;
    static_cast<void>(graph.create_body("Planar surface wire"));
    graph.insert({document::PartHistoryKind::Feature,feature.id});
    part.set_body_history(graph);part.resolve_constructions();
    const auto calculated=engine.evaluate_history(part.kernel_operations());
    require(!calculated.empty()&&calculated.back().calculation_errors.empty(),
        "Planar surface cue fixture did not calculate");
    document::DocumentSession session(part,calculated);
    const auto wire=app::authored_feature_wire(session,feature.id);
    require(wire.size()==4&&std::ranges::all_of(wire,[&](const auto& edge) {
        return edge.reference.owner_id==feature.id&&
            edge.reference.semantic_key.starts_with("surface-preview:");
    }),"Planar surface selection did not use its authored Sketch boundary");
    require(!app::workspace_detail::shows_feature_direction_label(feature.feature),
        "Planar surface inspection exposed an extrusion direction label");
}
void actual_sketch_wire(const std::filesystem::path& path) {
    std::vector<kernel::BodyResult> bodies;const auto doc=document::PartDocument::load(path,&bodies);
    const auto before=doc.serialized();document::DocumentSession session(doc,bodies);unsigned checked{};
    for(const auto& feature:doc.history)if(app::authored_sketch_profile(feature)) {
        const auto found=std::ranges::find(doc.sketches,feature.id,&sketcher::Sketch::owner_container_id);
        if(found==doc.sketches.end()||found->bsplines.empty())continue;
        auto expected=found->viewer_mesh();found->filter_hidden_3d_geometry(expected);
        std::erase_if(expected.edges,[&](const auto& edge){return edge.reference.semantic_key!="bspline:"+found->bsplines.front().id;});
        if(const auto* body=doc.body_owner_for_object(feature.id))expected=doc.place_body_mesh(std::move(expected),body->scope.id);
        const auto actual=app::authored_feature_wire(session,feature.id);
        std::cout<<"Sketch wire "<<feature.name<<": native="<<expected.edges.front().points.size()<<" samples, selected="
            <<(actual.empty()?0:actual.front().points.size())<<" samples"<<std::endl;
        require(actual.size()==expected.edges.size(),"Sketch selection includes a foreign or duplicate curve");
        require(actual.front().points==expected.edges.front().points,"Sketch selection wire differs from the actual native Sketch curve");
        const auto child=app::authored_feature_wire(session,found->id);
        require(child.size()==actual.size()&&child.front().points==actual.front().points,"Actual native Sketch child used a different selection curve");
        const auto exact=sketcher::sketch_curve_geometry(*found,found->bsplines.front().id);
        const auto native=found->viewer_mesh();const auto edge=std::ranges::find_if(native.edges,[&](const auto& value){return value.reference.semantic_key=="bspline:"+found->bsplines.front().id;});
        for(std::size_t i=0;i<edge->points.size();++i) {
            const auto p=kernel::bspline_value(exact,double(i)/(edge->points.size()-1));const auto world=found->world_point(p.x,p.y),shown=edge->points[i];
            require(std::hypot(world.x-shown.x,world.y-shown.y,world.z-shown.z)<1e-7,"Exact intersection source differs from the native Sketch interpolation");
        }
        ++checked;
    }
    require(checked>0,"No standalone spline Sketch found in the actual review input");
    require(session.document().serialized()==before,"Sketch selection changed the native document");
}
bool longitudinal(const kernel::ViewerEdge& e,kernel::Vec3 normal) {
    if(e.points.size()!=2)return false;
    const auto a=e.points.front(),b=e.points.back();
    const kernel::Vec3 d{b.x-a.x,b.y-a.y,b.z-a.z};
    const auto length=std::hypot(d.x,d.y,d.z);
    return length>1e-7&&std::abs(std::abs(d.x*normal.x+d.y*normal.y+d.z*normal.z)-length)<1e-7;
}
void rectangular_matrix(const kernel::OcctKernel& engine) {
    unsigned fillets{};
    for(auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ})
    for(auto mode:{document::ThinMode::OneSide,document::ThinMode::OtherSide,document::ThinMode::Symmetric})
    for(bool reversed:{false,true}) {
        auto doc=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        sketch.plane=plane;sketch.plane_auto=false;sketch.refresh_default_frame();
        static_cast<void>(sketch.add_rectangle(0,0,20,12));
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        sketch.owner_container_id=feature.id;feature.feature.result_type=document::ProfileResultType::Thin;
        feature.feature.thin_mode=mode;feature.feature.thin_thickness=1;feature.feature.sides[0].length=20;
        feature.feature.reversed_sides=reversed;
        doc.history={feature};doc.sketches={sketch};document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("Thin wire"));graph.insert({document::PartHistoryKind::Feature,feature.id});
        doc.set_body_history(graph);doc.resolve_constructions();sketch=doc.sketches.front();
        const auto wire=doc.feature_preview_edges(feature,{});
        tests::verify_rectangular_thin_start(doc,feature,wire);
        std::vector<kernel::ViewerEdge> rails;for(const auto& edge:wire)if(longitudinal(edge,sketch.normal()))rails.push_back(edge);
        require(rails.size()==8,"A rectangular Thin preview must contain all eight longitudinal edges, without duplicates");
        const double outer=mode==document::ThinMode::OneSide?0:mode==document::ThinMode::OtherSide?-1:-.5;
        const double inner=mode==document::ThinMode::OneSide?1:mode==document::ThinMode::OtherSide?0:.5;
        std::set<std::array<long long,2>> expected,actual;
        for(double offset:{outer,inner})for(double x:{offset,20-offset})for(double y:{offset,12-offset})
            expected.insert({std::llround(x*1e7),std::llround(y*1e7)});
        for(const auto& edge:rails) {
            const auto p=sketch.local_point(edge.points.front());actual.insert({std::llround(p[0]*1e7),std::llround(p[1]*1e7)});
            const auto a=edge.points.front(),b=edge.points.back();
            require(std::abs(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)-20)<1e-7,"Thin rail does not end at its authored length");
        }
        require(actual==expected,"Thin rails do not match the independently calculated inner/outer rectangle corners");
        auto boundaries=engine.evaluate_history(doc.kernel_operations());
        require(!boundaries.empty()&&boundaries.back().calculation_errors.empty(),"Thin fillet input failed");
        const auto& local=boundaries.back().body_boundaries.at(graph.active_body_id()).back();
        std::vector<kernel::EdgeReference> edges;
        for(const auto& edge:local.mesh.edges)if(edge.reference.owner_id==feature.id&&longitudinal(edge,sketch.normal())&&
            edge.reference.semantic_key.starts_with("generated:thin:outside:from:"))edges.push_back(edge.reference);
        require(edges.size()==4,"Thin native input did not expose all four outside longitudinal edges");
        for(double radius:{.1,.25,.4}) {
            workspace::Workspace live;live.add_part(doc,boundaries);live.activate(doc.document_id);
            auto treatment=document::PartDocument::create_fillet_container({edges[0],edges[1]});
            treatment.edge_treatment.primary_size=treatment.edge_treatment.secondary_size=radius;
            treatment.edge_treatment.routes={{edges[0]},{edges[1]}};
            treatment.edge_treatment.route_end_faces.resize(treatment.edge_treatment.routes.size());
            require(workspace::commit_edge_treatment(live,engine,doc.document_id,treatment,workspace::EdgeTreatmentEditMode::Create),
                "Two-edge Thin fillet did not commit");
            auto& state=*live.open_part(doc.document_id);
            require(state.session.calculated_boundaries().back().calculation_errors.empty(),"Two-edge Thin fillet retained a calculation failure");
            const auto* treatment_input=workspace::calculated_operation_input(
                state.session,treatment.id);
            require(treatment_input,"Two-edge Thin fillet lost its calculated input");
            std::vector<std::vector<kernel::ViewerEdge>> expected_groups;
            for(std::size_t route=0;route<treatment.edge_treatment.routes.size();++route) {
                expected_groups.push_back(document::current_treatment_selection_wire(
                    treatment.edge_treatment,route,std::nullopt,
                    treatment_input->mesh));
            }
            const auto expected_preview=app::workspace_detail::
                edge_treatment_preview_wire(expected_groups,
                    treatment.edge_treatment,treatment.feature_kind,
                    treatment.id,&treatment_input->mesh);
            const auto& expected_wire=expected_preview.edges;
            require(expected_wire.size()==
                    4*treatment.edge_treatment.routes.size(),
                "Fillet analytical cage omitted a rail or terminal arc");
            require(expected_preview.labels.empty()&&expected_preview.terminal_labels.size()==
                    2*treatment.edge_treatment.routes.size(),
                "Single-edge Fillet routes did not expose both source nodes");
            const auto same_point=[](const kernel::Vec3& first,
                                     const kernel::Vec3& second) {
                return std::hypot(first.x-second.x,first.y-second.y,
                    first.z-second.z)<=1.0e-7;
            };
            for(std::size_t route=0;
                    route<treatment.edge_treatment.routes.size();++route) {
                const auto offset=4*route;
                const auto& first_rail=expected_wire[offset];
                const auto& second_rail=expected_wire[offset+1];
                const auto& first_arc=expected_wire[offset+2];
                const auto& last_arc=expected_wire[offset+3];
                require(first_rail.overlay&&second_rail.overlay&&
                        first_arc.overlay&&last_arc.overlay&&
                        first_rail.points.size()>=2&&
                        second_rail.points.size()>=2&&
                        first_arc.points.size()>2&&last_arc.points.size()>2&&
                        same_point(first_arc.points.front(),
                            first_rail.points.front())&&
                        same_point(first_arc.points.back(),
                            second_rail.points.front())&&
                        same_point(last_arc.points.front(),
                            first_rail.points.back())&&
                        same_point(last_arc.points.back(),
                            second_rail.points.back()),
                    "Fillet analytical cage is not two rails closed by two arcs");
                const auto label_offset=2*route;
                const auto route_number=route+1;
                require(expected_preview.terminal_labels[label_offset].text==
                            std::to_string(route_number)+".1"&&
                        expected_preview.terminal_labels[label_offset+1].text==
                            std::to_string(route_number)+".2",
                    "Single-edge Fillet route labels do not identify both source nodes");
            }
            const auto authored_wire=app::authored_feature_wire(
                state.session,treatment.id);
            require(authored_wire.size()==expected_wire.size(),
                "Fillet authored wire omitted one of its persisted routes");
            for(std::size_t edge=0;edge<expected_wire.size();++edge)
                require(authored_wire[edge].points==expected_wire[edge].points,
                    "Fillet authored wire differs from its rollback-input route");
            require(state.session.undo()&&state.session.redo(),"Two-edge Thin fillet Undo/Redo failed");++fillets;
        }
    }
    std::cout<<"Thin rectangle matrix: 12 plane/mode/direction variants, eight exact rails each, "<<fillets<<" two-edge fillets passed\n";
}
void edge_treatment_source_node_labels() {
    using Vec3=kernel::Vec3;
    const auto edge=[](std::string key,std::vector<Vec3> points) {
        kernel::ViewerEdge result;
        result.reference={"node-labels",std::move(key),{}};
        result.points=std::move(points);
        for(const auto& point:{result.points.front(),result.points.back()})
            result.edge_treatment_endpoint_references.push_back({"node-labels",
                std::to_string(point.x)+":"+std::to_string(point.y)+":"+std::to_string(point.z),{}});
        result.edge_treatment_side_directions={
            std::vector<Vec3>(result.points.size(),{0,1,0}),
            std::vector<Vec3>(result.points.size(),{0,0,1})};
        return result;
    };
    const auto same=[](const Vec3& first,const Vec3& second) {
        return std::hypot(std::hypot(first.x-second.x,
            first.y-second.y),first.z-second.z)<1.0e-9;
    };
    document::EdgeTreatmentParameters parameters;
    parameters.primary_size=1.;
    const std::vector<kernel::ViewerEdge> open{
        edge("open-a",{{0,0,0},{10,0,0}}),
        edge("open-b",{{10,0,0},{12,1,0},{14,3,0}}),
        edge("open-c",{{14,3,0},{20,3,0}})};
    const std::vector<kernel::ViewerEdge> separate{
        edge("separate",{{30,0,0},{40,0,0}})};
    const auto open_preview=app::workspace_detail::edge_treatment_preview_wire(
        {open,separate},parameters,document::FeatureKind::Chamfer,
        "node-labels",nullptr);
    const std::vector<std::string> open_names{
        "1.1","1.2","1.3","1.4","2.1","2.2"};
    const std::vector<Vec3> open_nodes{
        {0,0,0},{10,0,0},{14,3,0},{20,3,0},{30,0,0},{40,0,0}};
    auto open_labels=open_preview.labels;
    for(const auto& terminal:open_preview.terminal_labels)
        open_labels.emplace_back(terminal.point,terminal.text);
    std::ranges::sort(open_labels,{},&std::pair<Vec3,std::string>::second);
    require(open_labels.size()==open_names.size(),
        "Open treatment routes did not label every unique source node");
    for(std::size_t index=0;index<open_names.size();++index)
        require(open_labels[index].second==open_names[index]&&
                same(open_labels[index].first,open_nodes[index]),
            "Open treatment route source-node numbering is not sequential");

    const std::vector<kernel::ViewerEdge> loop{
        edge("loop-a",{{0,0,0},{10,0,0}}),
        edge("loop-b",{{10,0,0},{10,10,0}}),
        edge("loop-c",{{10,10,0},{0,10,0}}),
        edge("loop-d",{{0,10,0},{0,0,0}})};
    const auto loop_preview=app::workspace_detail::edge_treatment_preview_wire(
        {loop},parameters,document::FeatureKind::Chamfer,
        "node-labels-loop",nullptr);
    const std::vector<std::string> loop_names{
        "1.1","1.2","1.3","1.4"};
    const std::vector<Vec3> loop_nodes{
        {0,0,0},{10,0,0},{10,10,0},{0,10,0}};
    require(loop_preview.labels.size()==loop_names.size(),
        "Closed treatment route duplicated or omitted its closing source node");
    for(std::size_t index=0;index<loop_names.size();++index)
        require(loop_preview.labels[index].second==loop_names[index]&&
                same(loop_preview.labels[index].first,loop_nodes[index]),
            "Closed treatment route source-node numbering is not sequential");
    const std::vector<kernel::ViewerEdge> reordered_loop{
        edge("loop-c-r",{{0,10,0},{10,10,0}}),
        edge("loop-a-r",{{10,0,0},{0,0,0}}),
        edge("loop-d-r",{{0,0,0},{0,10,0}}),
        edge("loop-b-r",{{10,10,0},{10,0,0}})};
    const auto reordered_preview=
        app::workspace_detail::edge_treatment_preview_wire(
            {reordered_loop},parameters,document::FeatureKind::Chamfer,
            "node-labels-loop-reordered",nullptr);
    require(reordered_preview.labels.size()==loop_names.size(),
        "Reordered closed route changed source-node label count");
    for(std::size_t index=0;index<loop_names.size();++index)
        require(reordered_preview.labels[index].second==loop_names[index]&&
                same(reordered_preview.labels[index].first,loop_nodes[index]),
            "Closed route source-node numbering depends on edge order or direction");
    for(const bool closed:{false,true})for(const bool reverse:{false,true})
        for(const auto kind:{document::FeatureKind::Fillet,document::FeatureKind::Chamfer}) {
            const auto& complete=closed?loop:open;
            for(unsigned mask=1;mask<(1u<<complete.size());++mask) {
                auto incomplete=complete;
                for(std::size_t i=0;i<incomplete.size();++i)if(mask&(1u<<i)) {
                    incomplete[i].edge_treatment_side_directions.clear();
                    incomplete[i].edge_treatment_side_references.clear();
                }
                if(reverse) {
                    std::ranges::reverse(incomplete);
                    for(auto& item:incomplete) {
                        std::ranges::reverse(item.points);
                        std::ranges::reverse(item.edge_treatment_endpoint_references);
                        for(auto& directions:item.edge_treatment_side_directions)
                            std::ranges::reverse(directions);
                    }
                }
                const auto paths=app::workspace_detail::ordered_edge_treatment_preview_paths(incomplete);
                require(paths.size()==1&&paths.front().edges.size()==complete.size(),
                    "Missing face guides split the authored route");
                const auto actual=app::workspace_detail::edge_treatment_preview_wire(
                    {incomplete},parameters,kind,"missing-guides",nullptr);
                require(actual.edges.empty()&&actual.dimensions.empty(),
                    "Incomplete guides published a misleading partial cage");
                require(actual.labels.size()+actual.terminal_labels.size()==4,
                    "Missing guides changed source node identity");
                require(actual.terminal_labels.size()==(closed?0:2),
                    "Missing guides turned a closed route into an open path");
                if(!closed) {
                    require(actual.terminal_labels[0].vertex==open.front().edge_treatment_endpoint_references.front()&&
                        actual.terminal_labels[1].vertex==open.back().edge_treatment_endpoint_references.back(),
                        "Missing guides promoted an internal junction to a terminal");
                }
            }
        }
    std::cout<<"Fillet/Chamfer source-node labels: open, sampled curve, disconnected route and closed/reordered loops passed\n";
}
void rolling_edge_treatment_preview() {
    using Vec3=kernel::Vec3;
    kernel::ViewerMesh mesh;
    const kernel::FaceReference plane_face{"preview-plane","face",{}};
    const kernel::FaceReference curved_face{"preview-circle","face",{}};
    const auto append_strip=[&](const std::vector<Vec3>& section,
            const kernel::FaceReference& face) {
        for(std::size_t index=1;index<section.size();++index) {
            const auto first=mesh.vertices.size();
            for(const double z:{0.,20.}) {
                mesh.vertices.push_back(
                    {section[index-1].x,section[index-1].y,z});
                mesh.vertices.push_back(
                    {section[index].x,section[index].y,z});
            }
            const auto vertex=static_cast<std::uint32_t>(first);
            mesh.triangles.insert(mesh.triangles.end(),{
                vertex,vertex+1,vertex+3,vertex,vertex+3,vertex+2});
            mesh.triangle_references.push_back(face);
            mesh.triangle_references.push_back(face);
        }
    };
    append_strip({{0,0,0},{40,0,0}},plane_face);
    std::vector<Vec3> circle;
    constexpr std::size_t samples=64;
    for(std::size_t index=0;index<=samples;++index) {
        const double angle=std::acos(-1.)-
            (std::acos(-1.)/2.)*static_cast<double>(index)/samples;
        circle.push_back({20.+20.*std::cos(angle),
            20.*std::sin(angle),0.});
    }
    append_strip(circle,curved_face);
    kernel::ViewerEdge route;
    route.reference={"preview-route","edge",{}};
    route.points={{0,0,5},{0,0,15}};
    route.edge_treatment_side_references={plane_face,curved_face};
    route.edge_treatment_side_directions={
        std::vector<Vec3>{{1,0,0},{1,0,0}},
        std::vector<Vec3>{{0,1,0},{0,1,0}}};
    document::EdgeTreatmentParameters parameters;
    parameters.primary_size=5.;
    const auto preview=app::workspace_detail::edge_treatment_preview_wire(
        {{{route}}},parameters,document::FeatureKind::Fillet,
        "rolling-preview",&mesh);
    require(preview.edges.size()==4&&preview.edges[2].points.size()>2,
        "Rolling-support Fillet preview lost its two rails and end arcs");
    const auto& first_section=preview.edges[2];
    const auto first_contact=first_section.points.front();
    const auto curved_contact=first_section.points.back();
    require(std::abs(first_contact.y)<1.0e-6&&
            std::abs(first_contact.z-5.)<1.0e-6,
        "Rolling-support preview lost its planar contact");
    const auto point_segment_distance=[](const Vec3& point,
            const Vec3& first,const Vec3& second) {
        const Vec3 segment{second.x-first.x,second.y-first.y,
            second.z-first.z};
        const Vec3 delta{point.x-first.x,point.y-first.y,
            point.z-first.z};
        const double squared=segment.x*segment.x+segment.y*segment.y+
            segment.z*segment.z;
        const double ratio=squared<=1.0e-18?0.:std::clamp(
            (delta.x*segment.x+delta.y*segment.y+delta.z*segment.z)/
                squared,0.,1.);
        return std::hypot(std::hypot(
            point.x-(first.x+ratio*segment.x),
            point.y-(first.y+ratio*segment.y)),
            point.z-(first.z+ratio*segment.z));
    };
    double curved_distance=1.0e100;
    for(std::size_t index=1;index<circle.size();++index)
        curved_distance=std::min(curved_distance,point_segment_distance(
            curved_contact,
            {circle[index-1].x,circle[index-1].y,5.},
            {circle[index].x,circle[index].y,5.}));
    require(curved_distance<1.0e-6&&curved_contact.x>.05,
        "Rolling-support preview fell back to the old tangent-line cage");

    kernel::ViewerMesh terminal_mesh;
    kernel::FaceReference first_support{"terminal-preview","first",{}};
    kernel::FaceReference second_support{"terminal-preview","second",{}};
    kernel::FaceReference terminal_face{"preceding-fillet","radius-14",{}};
    auto terminal_surface=std::make_shared<kernel::SurfaceGeometry>();
    terminal_surface->kind=kernel::SurfaceGeometry::Kind::Cylinder;
    terminal_surface->origin={0,14,0};
    terminal_surface->axis={1,0,0};
    terminal_surface->radial={0,-1,0};
    terminal_surface->radius=14;
    terminal_face.surface=terminal_surface;
    std::vector<Vec3> terminal_circle;
    for(std::size_t index=0;index<=samples;++index) {
        const double angle=std::acos(-1.)-
            (std::acos(-1.)/2.)*static_cast<double>(index)/samples;
        terminal_circle.push_back({0,14.+14.*std::cos(angle),
            14.*std::sin(angle)});
    }
    for(std::size_t index=1;index<terminal_circle.size();++index) {
        const auto vertex=static_cast<std::uint32_t>(
            terminal_mesh.vertices.size());
        for(const double x:{0.,10.}) {
            terminal_mesh.vertices.push_back({x,
                terminal_circle[index-1].y,
                terminal_circle[index-1].z});
            terminal_mesh.vertices.push_back({x,terminal_circle[index].y,
                terminal_circle[index].z});
        }
        terminal_mesh.triangles.insert(terminal_mesh.triangles.end(),{
            vertex,vertex+1,vertex+3,vertex,vertex+3,vertex+2});
        terminal_mesh.triangle_references.push_back(terminal_face);
        terminal_mesh.triangle_references.push_back(terminal_face);
    }
    kernel::ViewerEdge first_boundary;
    first_boundary.points=terminal_circle;
    first_boundary.edge_treatment_side_references={terminal_face,
        first_support};
    kernel::ViewerEdge second_boundary;
    second_boundary.points={{0,0,0},{10,0,0}};
    second_boundary.edge_treatment_side_references={terminal_face,
        second_support};
    terminal_mesh.edges={first_boundary,second_boundary};
    kernel::ViewerEdge terminal_route;
    terminal_route.reference={"terminal-preview","route",{}};
    terminal_route.points={{0,0,0},{0,0,20}};
    terminal_route.edge_treatment_side_references={first_support,
        second_support};
    terminal_route.edge_treatment_side_directions={
        std::vector<Vec3>{{1,0,0},{1,0,0}},
        std::vector<Vec3>{{0,1,0},{0,1,0}}};
    parameters.route_end_faces.resize(1);
    parameters.route_end_faces[0].first_mode=document::EdgeTreatmentParameters::RouteEndMode::Cut;
    const auto terminal_preview=app::workspace_detail::
        edge_treatment_preview_wire({{{terminal_route}}},parameters,
            document::FeatureKind::Fillet,"terminal-preview",
            &terminal_mesh);
    require(terminal_preview.edges.size()==4&&
            terminal_preview.edges[2].points.size()>2,
        "Fillet preview lost its earlier curved terminal");
    const auto& terminal_intersection=terminal_preview.edges[2];
    require(terminal_intersection.points.front().z<1.0e-6&&
            terminal_intersection.points.back().z>10.,
        "Smaller Fillet preview retained a flat end against the larger radius");
    for(const auto& point:terminal_intersection.points)
        require(std::abs(std::hypot(point.y-14.,point.z)-14.)<1.0e-7,
            "Fillet preview terminal is not on the preceding cylinder");
    require(terminal_preview.edges[0].points.front()==
                terminal_intersection.points.front()&&
            terminal_preview.edges[1].points.front()==
                terminal_intersection.points.back(),
        "Fillet preview rails do not end on the preceding radius");

    // Tangent contacts must survive fitted-circle roundoff away from the
    // origin. Tessellated chords must never replace this analytic boundary.
    for(const Vec3 offset:{Vec3{146.603042602539,88.2009124755859,50.},
            Vec3{-239.145,1000.,61.738}}) {
        auto shifted_mesh=terminal_mesh;
        auto shifted_route=terminal_route;
        const auto translate=[&](Vec3& point) {
            point.x+=offset.x;point.y+=offset.y;point.z+=offset.z;
        };
        for(auto& point:shifted_mesh.vertices)translate(point);
        for(auto& edge:shifted_mesh.edges)
            for(auto& point:edge.points)translate(point);
        for(auto& point:shifted_route.points)translate(point);
        for(const double radius:{1.,3.,5.,8.}) {
            auto shifted_parameters=parameters;
            shifted_parameters.primary_size=radius;
            const auto wire=app::workspace_detail::edge_treatment_preview_wire(
                {{{shifted_route}}},shifted_parameters,
                document::FeatureKind::Fillet,"translated-terminal",&shifted_mesh);
            require(wire.edges.size()==4&&wire.edges[2].points.size()>2,
                "Translated tangent terminal lost its analytic cut");
            for(const auto& point:wire.edges[2].points)
                require(std::abs(std::hypot(point.y-offset.y-14.,point.z-offset.z)-14.)<1.e-7,
                    "Translated tangent terminal left its exact cylinder");
        }
    }

    // A Boolean split can publish only the cylinder arc on the opposite side
    // of the route node.  The analytical cylinder still bounds the local
    // Fillet continuation, so both rails must be clipped instead of leaving
    // the first terminal extended beyond the Body.
    kernel::ViewerMesh split_terminal_mesh;
    std::vector<Vec3> opposite_terminal_circle;
    for(std::size_t index=0;index<=samples;++index) {
        const double angle=std::acos(-1.)+
            (std::acos(-1.)/2.)*static_cast<double>(index)/samples;
        opposite_terminal_circle.push_back({0,14.+14.*std::cos(angle),
            14.*std::sin(angle)});
    }
    for(std::size_t index=1;
            index<opposite_terminal_circle.size();++index) {
        const auto vertex=static_cast<std::uint32_t>(
            split_terminal_mesh.vertices.size());
        for(const double x:{0.,10.}) {
            split_terminal_mesh.vertices.push_back({x,
                opposite_terminal_circle[index-1].y,
                opposite_terminal_circle[index-1].z});
            split_terminal_mesh.vertices.push_back({x,
                opposite_terminal_circle[index].y,
                opposite_terminal_circle[index].z});
        }
        split_terminal_mesh.triangles.insert(
            split_terminal_mesh.triangles.end(),{
                vertex,vertex+1,vertex+3,vertex,vertex+3,vertex+2});
        split_terminal_mesh.triangle_references.push_back(terminal_face);
        split_terminal_mesh.triangle_references.push_back(terminal_face);
    }
    first_boundary.points=opposite_terminal_circle;
    split_terminal_mesh.edges={first_boundary,second_boundary};
    const auto split_terminal_preview=app::workspace_detail::
        edge_treatment_preview_wire({{{terminal_route}}},parameters,
            document::FeatureKind::Fillet,"split-terminal-preview",
            &split_terminal_mesh);
    require(split_terminal_preview.edges.size()==4&&
            split_terminal_preview.edges[2].points.size()>2,
        "Boolean-split cylinder left one Fillet preview terminal unclipped");
    const auto& split_intersection=split_terminal_preview.edges[2];
    const auto& split_first=split_terminal_preview.edges[0].points.front();
    const auto& split_second=split_terminal_preview.edges[1].points.front();
    const bool split_contacts=
        (split_first==split_intersection.points.front()&&
         split_second==split_intersection.points.back())||
        (split_first==split_intersection.points.back()&&
         split_second==split_intersection.points.front());
    require(std::min(split_intersection.points.front().z,
                split_intersection.points.back().z)<1.0e-6&&
            std::max(split_intersection.points.front().z,
                split_intersection.points.back().z)>10.&&split_contacts,
        "Boolean-split cylinder did not clip both Fillet preview rails");
    std::cout<<"Rolling-support Fillet preview: calculated plane/circle sections, curved R5-to-R14 terminal and exact lightweight boundary contacts passed\n";
}
void independent_fillet_node_preview() {
    using Vec3=kernel::Vec3;
    kernel::ViewerEdge first,second;
    first.reference={"node-preview","first",{}};
    first.points={{0,0,0},{20,0,0}};
    first.edge_treatment_side_directions={
        std::vector<Vec3>{{0,-1,0},{0,-1,0}},
        std::vector<Vec3>{{0,0,1},{0,0,1}}};
    second.reference={"node-preview","second",{}};
    second.points={{0,0,0},{0,20,0}};
    second.edge_treatment_side_directions={
        std::vector<Vec3>{{-1,0,0},{-1,0,0}},
        std::vector<Vec3>{{0,0,1},{0,0,1}}};
    document::EdgeTreatmentParameters parameters;
    parameters.primary_size=2.;
    using Mode=document::EdgeTreatmentParameters::RouteEndMode;
    parameters.route_end_faces.resize(2);
    for(auto& ends:parameters.route_end_faces)ends.first_mode=ends.last_mode=Mode::RoundedJoin;
    const auto preview=app::workspace_detail::edge_treatment_preview_wire(
        {{{first}},{{second}}},parameters,document::FeatureKind::Fillet,
        "node-preview",nullptr);
    require(preview.edges.size()==7&&
            preview.edges.back().points.size()>2,
        "Behind-node Fillet preview did not replace two end arcs with one intersection");
    const auto& behind_intersection=preview.edges.back().points;
    const auto behind_node_distance=[](const Vec3& point) {
        return std::hypot(std::hypot(point.x,point.y),point.z-2.);
    };
    const auto behind_rail_distance=[](const Vec3& point) {
        return std::hypot(std::hypot(point.x+2.,point.y+2.),point.z);
    };
    require((behind_node_distance(behind_intersection.front())<1.0e-8&&
                behind_rail_distance(behind_intersection.back())<1.0e-8)||
            (behind_node_distance(behind_intersection.back())<1.0e-8&&
                behind_rail_distance(behind_intersection.front())<1.0e-8),
        "Behind-node Fillet preview did not reach its two exact trim ends");
    for(const auto& point:behind_intersection)
        require(std::abs(point.x-point.y)<1.0e-8&&
                std::abs(std::pow(point.y+2.,2)+
                    std::pow(point.z-2.,2)-4.)<1.0e-7&&
                std::abs(std::pow(point.x+2.,2)+
                    std::pow(point.z-2.,2)-4.)<1.0e-7,
            "Behind-node Fillet preview intersection is not on both cylinders");
    kernel::ViewerMesh support;
    kernel::FaceReference floor{"node-preview","floor",{}};
    auto plane=std::make_shared<kernel::SurfaceGeometry>();plane->axis={0,0,1};
    floor.surface=plane;support.triangle_references.push_back(floor);
    first.edge_treatment_side_references={floor};
    second.edge_treatment_side_references={floor};
    const auto before=kernel::body_calculation_count.load();
    for(auto& ends:parameters.route_end_faces)ends.first_mode=ends.last_mode=Mode::RoundedArc;
    const auto rounded=app::workspace_detail::edge_treatment_preview_wire(
        {{{first}},{{second}}},parameters,document::FeatureKind::Fillet,
        "node-preview",&support);
    require(rounded.edges.size()==9&&rounded.edges.back().points.size()==65,
        "Rounded arc node lost its revolved contact rail");
    for(const auto& p:rounded.edges.back().points)
        require(std::abs(p.z)<1.0e-9&&std::abs(p.x*p.x+p.y*p.y-4.)<1.0e-8&&
                p.x<=1.0e-9&&p.y<=1.0e-9,
            "Rounded node rail is not the exact additive circular contact");
    const auto reversed=app::workspace_detail::edge_treatment_preview_wire(
        {{{second}},{{first}}},parameters,document::FeatureKind::Fillet,
        "node-preview",&support);
    require(reversed.edges.size()==rounded.edges.size(),"Reversed arc routes lost their node");
    require(kernel::body_calculation_count.load()==before,"Node wire calculated a Body");
    for(auto& ends:parameters.route_end_faces)ends.first_mode=ends.last_mode=Mode::RoundedJoin;
    first.edge_treatment_side_directions[0]=
        std::vector<Vec3>{{0,1,0},{0,1,0}};
    second.edge_treatment_side_directions[0]=
        std::vector<Vec3>{{1,0,0},{1,0,0}};
    const auto intersecting=app::workspace_detail::
        edge_treatment_preview_wire({{{first}},{{second}}},parameters,
            document::FeatureKind::Fillet,"node-preview",nullptr);
    require(intersecting.edges.size()==7&&
            intersecting.edges.back().points.size()>2,
        "Intersecting Fillet-node preview did not replace two end arcs with one intersection");
    const auto& intersection=intersecting.edges.back().points;
    const auto node_distance=[](const Vec3& point) {
        return std::hypot(std::hypot(point.x,point.y),point.z-2.);
    };
    const auto rail_distance=[](const Vec3& point) {
        return std::hypot(std::hypot(point.x-2.,point.y-2.),point.z);
    };
    require((node_distance(intersection.front())<1.0e-8&&
                rail_distance(intersection.back())<1.0e-8)||
            (node_distance(intersection.back())<1.0e-8&&
                rail_distance(intersection.front())<1.0e-8),
        "Intersecting Fillet-node preview ends do not match its two cylinders");
    for(const auto& point:intersection)
        require(std::abs(point.x-point.y)<1.0e-8&&
                std::abs(std::pow(point.y-2.,2)+
                    std::pow(point.z-2.,2)-4.)<1.0e-7&&
                std::abs(std::pow(point.x-2.,2)+
                    std::pow(point.z-2.,2)-4.)<1.0e-7,
            "Fillet-node preview intersection is not on both analytical cylinders");
    first.edge_treatment_side_directions[0]=
        std::vector<Vec3>{{0,-1,0},{0,-1,0}};
    second.edge_treatment_side_directions[0]=
        std::vector<Vec3>{{-1,0,0},{-1,0,0}};
    second.edge_treatment_side_directions[1]=
        std::vector<Vec3>{{0,0,-1},{0,0,-1}};
    const auto separated=app::workspace_detail::
        edge_treatment_preview_wire({{{first}},{{second}}},parameters,
            document::FeatureKind::Fillet,"node-preview",nullptr);
    require(separated.edges.size()==8,
        "Skew Fillet-node preview invented an intersection");
    const auto& first_end=separated.edges[2];
    const auto& second_end=separated.edges[6];
    require(first_end.points.size()>2&&second_end.points.size()>2,
        "Skew Fillet-node preview lost its exact circular ends");
    for(const auto& point:first_end.points)
        require(std::abs(point.x)<1.0e-9&&
                std::abs(std::hypot(point.y+2.,point.z-2.)-2.)<1.0e-9,
            "First skew Fillet-node preview end is not its exact circular arc");
    for(const auto& point:second_end.points)
        require(std::abs(point.y)<1.0e-9&&
                std::abs(std::hypot(point.x+2.,point.z+2.)-2.)<1.0e-9,
            "Second skew Fillet-node preview end is not its exact circular arc");
    constexpr double angle=std::numbers::pi/3.;
    const Vec3 angled_axis{std::cos(angle),std::sin(angle),0.};
    first.edge_treatment_side_directions[1]=
        std::vector<Vec3>{{0,0,1},{0,0,1}};
    second.points={{0,0,0},{20.*angled_axis.x,20.*angled_axis.y,0}};
    second.edge_treatment_side_directions[0]=
        std::vector<Vec3>{{-angled_axis.y,angled_axis.x,0},
            {-angled_axis.y,angled_axis.x,0}};
    second.edge_treatment_side_directions[1]=
        std::vector<Vec3>{{0,0,1},{0,0,1}};
    const auto angled=app::workspace_detail::
        edge_treatment_preview_wire({{{first}},{{second}}},parameters,
            document::FeatureKind::Fillet,"node-preview",nullptr);
    require(angled.edges.size()==7&&angled.edges.back().points.size()>2,
        "Non-right Fillet-node preview did not create its cylinder intersection");
    const auto axis_distance=[](const Vec3& point,const Vec3& origin,
            const Vec3& axis) {
        const Vec3 delta{point.x-origin.x,point.y-origin.y,
            point.z-origin.z};
        const double progress=delta.x*axis.x+delta.y*axis.y+
            delta.z*axis.z;
        return std::hypot(std::hypot(delta.x-progress*axis.x,
            delta.y-progress*axis.y),delta.z-progress*axis.z);
    };
    const Vec3 first_center{0,-2,2};
    const Vec3 second_center{-2.*angled_axis.y,
        2.*angled_axis.x,2};
    for(const auto& point:angled.edges.back().points)
        require(std::abs(axis_distance(point,first_center,{1,0,0})-2.)<
                    1.0e-7&&
                std::abs(axis_distance(point,second_center,angled_axis)-2.)<
                    1.0e-7,
            "Non-right Fillet-node preview is not on both analytical cylinders");
    std::cout<<"Independent Fillet node preview: right/non-right cylinder trims and skew circular ends passed\n";
}
void planar_terminal_wire() {
    kernel::ViewerEdge route;
    route.points={{0,0,0},{20,0,0}};route.reference={"cap","edge",{}};
    route.edge_treatment_endpoint_references={{"cap","left",{}},{"cap","right",{}}};
    route.edge_treatment_side_directions={{{0,-1,0},{0,-1,0}},{{0,0,1},{0,0,1}}};
    kernel::FaceReference cap{"cap","oblique",{}};
    auto plane=std::make_shared<kernel::SurfaceGeometry>();plane->axis={1,1,0};cap.surface=plane;
    kernel::ViewerMesh mesh;mesh.triangle_references.push_back(cap);
    kernel::ViewerEdge boundary;boundary.points={route.points.front(),{10.,0.,10.}};
    boundary.edge_treatment_side_references={cap};mesh.edges={boundary};
    document::EdgeTreatmentParameters parameters;parameters.primary_size=2;
    parameters.route_end_faces.resize(1);
    parameters.route_end_faces[0].first_vertex=route.edge_treatment_endpoint_references.front();
    parameters.route_end_faces[0].last_vertex=route.edge_treatment_endpoint_references.back();
    parameters.route_end_faces[0].first_mode=document::EdgeTreatmentParameters::RouteEndMode::Cut;
    parameters.route_end_faces[0].first=cap;
    for(const auto kind:{document::FeatureKind::Fillet,document::FeatureKind::Chamfer}) {
        const auto wire=app::workspace_detail::edge_treatment_preview_wire({{route}},parameters,kind,"preview",&mesh);
        require(wire.edges.size()==4,"Oblique cap lost a rail or section");
        for(const auto& point:wire.edges[2].points)
            require(std::abs(point.x+point.y)<1.0e-8,"Explicit cap wire missed its exact plane");
    }
    kernel::FaceReference remote{"cap","remote",{}};
    auto remote_plane=std::make_shared<kernel::SurfaceGeometry>();
    remote_plane->axis={1,0,0};remote_plane->origin={-10,0,0};remote.surface=remote_plane;
    mesh.vertices={{-10,-10,-10},{-10,10,-10},{-10,0,10}};
    mesh.triangles={0,1,2};mesh.triangle_references={remote};
    const auto choices=app::workspace_detail::edge_treatment_preview_end_choices(
        {{route}},parameters,&mesh,0,true);
    require(choices.size()==1&&!choices[0].valid(),
        "Terminal menu offered an unrelated distant ray-hit face");
    kernel::FaceReference curved{"cap","local-cylinder",{}};
    auto cylinder=std::make_shared<kernel::SurfaceGeometry>();
    cylinder->kind=kernel::SurfaceGeometry::Kind::Cylinder;cylinder->radius=10.;curved.surface=cylinder;
    auto local_boundary=boundary;local_boundary.edge_treatment_side_references={cap,curved};
    auto remote_boundary=boundary;remote_boundary.points={{-10,-10,0},{-10,10,0}};
    remote_boundary.edge_treatment_endpoint_references.clear();
    remote_boundary.edge_treatment_side_references={curved,remote};
    mesh.edges={local_boundary,remote_boundary};
    const auto connected_choices=app::workspace_detail::edge_treatment_preview_end_choices(
        {{route}},parameters,&mesh,0,true);
    require(connected_choices.size()==2&&connected_choices[1]==remote,
        "Terminal menu lost the real cap adjacent to its local cylinder");
    mesh.edges={boundary};
    for(const auto kind:{document::FeatureKind::Fillet,document::FeatureKind::Chamfer}) {
        parameters.route_end_faces[0].first=remote;
        const auto extended=app::workspace_detail::edge_treatment_preview_wire({{route}},parameters,kind,"preview",&mesh);
        for(const auto& point:extended.edges[2].points)
            require(std::abs(point.x+10)<1.0e-8,"Remote terminal did not extend beyond the radius to its face");
        auto reversed=parameters;auto& ends=reversed.route_end_faces[0];
        std::swap(ends.first_vertex,ends.last_vertex);std::swap(ends.first_mode,ends.last_mode);
        std::swap(ends.first,ends.last);
        const auto reversed_wire=app::workspace_detail::edge_treatment_preview_wire({{route}},reversed,kind,"preview",&mesh);
        require(reversed_wire.edges[2].points==extended.edges[2].points,
            "Terminal choice followed display order instead of its persisted vertex");
        parameters.route_end_faces[0].first={};
        const auto trimmed=app::workspace_detail::edge_treatment_preview_wire({{route}},parameters,kind,"preview",&mesh);
        for(const auto& point:trimmed.edges[2].points)
            require(std::abs(point.x+point.y)<1.0e-8,"Returning to local trim retained a stale remote end");
        parameters.route_end_faces[0].first_mode=document::EdgeTreatmentParameters::RouteEndMode::NoCut;
        const auto uncut=app::workspace_detail::edge_treatment_preview_wire({{route}},parameters,kind,"preview",&mesh);
        for(const auto& point:uncut.edges[2].points)
            require(std::abs(point.x)<1.0e-8,"No cut retained a trimmed or extended endpoint");
        parameters.route_end_faces[0].first_mode=document::EdgeTreatmentParameters::RouteEndMode::Cut;
    }
    std::cout<<"Terminal wires: oblique local trim, remote extension, repeated Cut/NoCut for Fillet and Chamfer passed\n";
}

void circular_terminal_wire() {
    kernel::ViewerEdge route;route.reference={"circle","route",{}};
    route.edge_treatment_endpoint_references={{"circle","first",{}},{"circle","last",{}}};
    route.edge_treatment_side_directions.resize(2);
    for(int i=0;i<=20;++i) {
        const double angle=i*std::numbers::pi/40.;
        route.points.push_back({0.,10.-10.*std::cos(angle),10.-10.*std::sin(angle)});
        route.edge_treatment_side_directions[0].push_back({1.,0.,0.});
        route.edge_treatment_side_directions[1].push_back({0.,-std::cos(angle),-std::sin(angle)});
    }
    kernel::FaceReference cap{"circle","tangent-cap",{}};
    auto plane=std::make_shared<kernel::SurfaceGeometry>();plane->axis={0,1,0};cap.surface=plane;
    kernel::ViewerMesh mesh;mesh.triangle_references={cap};
    auto boundary=route;boundary.edge_treatment_side_references={cap};mesh.edges={boundary};
    document::EdgeTreatmentParameters parameters;parameters.route_end_faces.resize(1);
    auto& end=parameters.route_end_faces[0];
    end.first_vertex=route.edge_treatment_endpoint_references.front();
    end.last_vertex=route.edge_treatment_endpoint_references.back();
    end.first_mode=document::EdgeTreatmentParameters::RouteEndMode::Cut;
    for(const auto kind:{document::FeatureKind::Fillet,document::FeatureKind::Chamfer})
        for(const double radius:{1.,5.,8.})for(const bool reversed:{false,true}) {
            parameters.primary_size=radius;
            auto selected=route;
            if(reversed) {
                std::ranges::reverse(selected.points);
                std::ranges::reverse(selected.edge_treatment_endpoint_references);
                for(auto& side:selected.edge_treatment_side_directions)std::ranges::reverse(side);
            }
            const auto wire=app::workspace_detail::edge_treatment_preview_wire({{selected}},parameters,kind,"circular-preview",&mesh);
            require(wire.edges.size()==4,"Circular terminal lost its analytical wire");
            // Route ordering is canonical, independent of source sample order.
            const auto& terminal=wire.edges[wire.edges[2].points.front().z>wire.edges[3].points.front().z?2:3];
            for(const auto& point:terminal.points) {
                require(std::abs(point.y)<1.e-7,"Circular terminal missed its exact tangent plane");
            }
            for(std::size_t rail=0;rail<2;++rail)for(const auto& point:wire.edges[rail].points)
                require(point.y>=-1.e-7,"Circular rail still crosses the selected terminal plane");
        }
    std::cout<<"Circular terminal wire: tangent cap, Fillet/Chamfer, R1/R5/R8 and reversed endpoints passed\n";
}
void circular_cylinder_terminal_wire() {
    kernel::ViewerEdge route;route.reference={"rib","route",{}};
    route.edge_treatment_endpoint_references={{"rib","first",{}},{"rib","last",{}}};
    route.edge_treatment_side_references={{"rib","top",{}},{"rib","wall",{}}};
    route.edge_treatment_side_directions.resize(2);
    const double span=std::atan2(24.,18.);
    for(int i=0;i<=40;++i) {
        const double angle=-span+2.*span*i/40.;
        route.points.push_back({-30.+30.*std::cos(angle),40.+30.*std::sin(angle),10.});
        route.edge_treatment_side_directions[0].push_back({0,0,-1});
        route.edge_treatment_side_directions[1].push_back({std::cos(angle),std::sin(angle),0});
    }
    kernel::ViewerMesh mesh;mesh.edges={route};
    for(const bool first:{true,false}) {
        const auto node=first?route.points.front():route.points.back();
        const double y=first?0.:80.;
        kernel::FaceReference face{"boss",first?"first":"last",{}};
        auto surface=std::make_shared<kernel::SurfaceGeometry>();
        surface->kind=kernel::SurfaceGeometry::Kind::Cylinder;
        surface->origin={0,y,0};surface->axis={0,0,1};surface->radius=20.;
        face.surface=surface;
        mesh.triangle_references.push_back(face);
        kernel::ViewerEdge boundary;boundary.edge_treatment_side_references={face};
        const double angle=std::atan2(node.y-y,node.x);
        for(const double offset:{0.,.2,.4})
            boundary.points.push_back({20.*std::cos(angle+offset),y+20.*std::sin(angle+offset),10.});
        mesh.edges.push_back(boundary);
    }
    using Mode=document::EdgeTreatmentParameters::RouteEndMode;
    for(const double radius:{1.,3.,5.})for(const bool reversed:{false,true})
        for(const bool cut_first:{false,true})for(const bool cut_last:{false,true}) {
            document::EdgeTreatmentParameters parameters;parameters.primary_size=radius;
            parameters.route_end_faces.resize(1);auto& end=parameters.route_end_faces.front();
            end.first_vertex=route.edge_treatment_endpoint_references.front();
            end.last_vertex=route.edge_treatment_endpoint_references.back();
            end.first_mode=cut_first?Mode::Cut:Mode::NoCut;
            end.last_mode=cut_last?Mode::Cut:Mode::NoCut;
            auto selected=route;
            if(reversed) {
                std::ranges::reverse(selected.points);
                std::ranges::reverse(selected.edge_treatment_endpoint_references);
                for(auto& side:selected.edge_treatment_side_directions)std::ranges::reverse(side);
            }
            const auto wire=app::workspace_detail::edge_treatment_preview_wire(
                {{selected}},parameters,document::FeatureKind::Fillet,"boss-preview",&mesh);
            require(wire.edges.size()==4,"Cylinder terminal lost its analytical wire");
            for(std::size_t index=2;index<4;++index) {
                const auto& points=wire.edges[index].points;
                const bool first=points.front().y<40.;
                const auto node=first?route.points.front():route.points.back();
                for(const auto& point:points) {
                    if(first?cut_first:cut_last)
                        require(std::abs(std::hypot(point.x,point.y-(first?0.:80.))-20.)<1.e-7,
                            "Circular Fillet end missed its cylindrical terminal");
                    else
                        require(std::abs((point.x-node.x)*(first?.8:-.8)+(point.y-node.y)*.6)<1.e-7,
                            "NoCut cylinder terminal lost its perpendicular section");
                }
            }
        }
    std::cout<<"Circular cylinder wire: R1/R3/R5, reversed routes and independent Cut/NoCut ends passed\n";
}
void revolution_matrix(const kernel::OcctKernel& engine) {
    unsigned cases{};
    for(auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ})
    for(auto mode:{document::ThinMode::OneSide,document::ThinMode::OtherSide,document::ThinMode::Symmetric})
    for(bool reversed:{false,true}) {
        auto doc=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        sketch.plane=plane;sketch.plane_auto=false;sketch.refresh_default_frame();
        static_cast<void>(sketch.add_rectangle(5,0,25,12));const auto axis=sketch.add_segment(0,0,0,12,1e-6,true);
        sketch.segments.back().centerline=true;
        auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
        feature.feature.axis_segment_id=axis;feature.feature.result_type=document::ProfileResultType::Thin;
        feature.feature.thin_mode=mode;feature.feature.thin_thickness=1;feature.feature.reversed_sides=reversed;
        feature.feature.sides[0].operation=document::FeatureSideOperation::Revolution;feature.feature.sides[0].angle_degrees=90;
        doc.history={feature};doc.sketches={sketch};document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("Thin revolution wire"));graph.insert({document::PartHistoryKind::Feature,feature.id});
        doc.set_body_history(graph);doc.resolve_constructions();sketch=doc.sketches.front();
        const auto wire=doc.feature_preview_edges(feature,{});unsigned sweeps{};
        std::set<std::array<long long,2>> expected,actual;
        const double outside=mode==document::ThinMode::OneSide?0:mode==document::ThinMode::OtherSide?1:.5;
        const double inside=mode==document::ThinMode::OneSide?1:mode==document::ThinMode::OtherSide?0:.5;
        for(double d:{-outside,inside})for(double x:{5+d,25-d})for(double y:{d,12-d})expected.insert({std::llround(x*1e7),std::llround(y*1e7)});
        for(const auto& edge:wire)if(edge.reference.semantic_key.starts_with("preview:sweep")) {
            ++sweeps;const auto p=sketch.local_point(edge.points.front());actual.insert({std::llround(p[0]*1e7),std::llround(p[1]*1e7)});
            for(const auto point:edge.points) {
                const auto q=sketch.local_point(point);const auto origin=sketch.world_point(0,q[1]);
                require(std::abs(std::hypot(point.x-origin.x,point.y-origin.y,point.z-origin.z)-p[0])<1e-7,
                    "Thin revolution sweep does not retain its native radius");
            }
        }
        require(sweeps==8&&actual==expected,"Thin revolution omitted or duplicated an authored swept junction");
        auto results=engine.evaluate_history(doc.kernel_operations());require(results.back().calculation_errors.empty(),"Thin revolution failed");
        auto body=results.back();engine.ensure_body_properties(body);
        const double area=(20+2*outside)*(12+2*outside)-(20-2*inside)*(12-2*inside);
        require(std::abs(body.volume-area*15*std::acos(-1.)/2)<1e-5,"Thin revolution volume disagrees with the independent section moment");++cases;
    }
    std::cout<<"Thin revolution: "<<cases<<" plane/mode/direction cases, eight swept junctions and independent volume passed"<<std::endl;
}
void review_fillets(const kernel::OcctKernel& engine,const std::filesystem::path& file) {
    std::vector<kernel::BodyResult> calculated;auto source=document::PartDocument::load(file,&calculated);
    workspace::Workspace regenerated;regenerated.add_part(source,calculated);regenerated.activate(source.document_id);
    static_cast<void>(workspace::regenerate_part(regenerated,engine,source.document_id));
    source=regenerated.open_part(source.document_id)->session.document();
    calculated=regenerated.open_part(source.document_id)->session.calculated_boundaries();
    if(!calculated.back().calculation_errors.empty()) {
        for(const auto& feature:source.history)
            std::cout<<"History "<<feature.name<<" ["<<feature.id
                <<"] kind="<<static_cast<int>(feature.feature_kind)<<'\n';
        for(const auto& [id,error]:calculated.back().calculation_errors)
            std::cout<<"Calculation error "<<id<<": "<<error<<'\n';
    }
    require(calculated.back().calculation_errors.empty(),"Actual review document still fails explicit regeneration");
    const auto review_file=file.parent_path()/"review-regenerated.prtz";
    source.save(review_file,calculated);
    std::cout<<"Regenerated private review: "<<review_file.generic_string()<<std::endl;
    const auto rounded=std::ranges::find(source.history,std::string("Vytažení 007"),&document::HistoryContainer::name);
    require(rounded!=source.history.end(),"Actual rounded review feature 007 is missing");
    const auto profile=std::ranges::find(source.sketches,rounded->feature.sketch_id,&sketcher::Sketch::id);
    require(profile!=source.sketches.end()&&profile->corner_radii.size()==1,"Actual rounded review source is not the reported one-corner profile");
    for(unsigned corners:{1u,2u})for(double radius:{6.,8.619847297682325,10.}) {
        auto edited=*profile;const auto corner=edited.corner_radii.front();
        static_cast<void>(edited.add_corner_fillet(corner.first_segment_id,corner.second_segment_id,radius));
        if(corners==2)static_cast<void>(edited.add_corner_fillet(edited.segments[0].id,edited.segments[3].id,radius));
        const auto before_document=regenerated.open_part(source.document_id)->session.document();
        const auto before=before_document.serialized();
        workspace::commit_profile(regenerated,engine,source.document_id,*rounded,workspace::ProfileEditMode::Replace,edited);
        auto& session=regenerated.open_part(source.document_id)->session;
        require(session.calculated_boundaries().back().calculation_errors.empty(),"Actual 007 one/two-corner radius edit failed");
        const auto after=session.document().serialized();
        if(after!=before) {
            require(session.undo(),"Actual 007 radius edit Undo is unavailable");
            // New corner dimensions reserve identifiers permanently, including
            // across Undo; every authored geometric field must restore exactly.
            auto expected=before_document;expected.dimension_identifiers.retain(session.document().dimension_identifiers);
            require(session.document().serialized()==expected.serialized(),"Actual 007 radius edit Undo lost its source definition");
            require(session.redo()&&session.document().serialized()==after,"Actual 007 radius edit Redo changed its source definition");
        }
        const auto saved=file.parent_path()/("review-007-"+std::to_string(corners)+"-"+std::to_string(radius)+".prtz");
        session.document().save(saved,session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened;const auto loaded=document::PartDocument::load(saved,&reopened);
        require(loaded.serialized()==after&&reopened.back().calculation_errors.empty(),"Actual 007 save/reopen changed or lost the valid rounded profile");
    }
    std::cout<<"Actual 007: six one/two-corner radius edits, Undo/Redo and native save/reopen passed"<<std::endl;
    for(const auto& feature:source.history)if(feature.feature_kind==document::FeatureKind::Feature&&
            feature.feature.result_type==document::ProfileResultType::Thin) {
        const auto* body=source.body_owner_for_object(feature.id);require(body,"Review Thin feature has no Body");
        auto doc=source;auto graph=doc.body_history;graph.activate(body->scope.id);
        const auto entry=std::ranges::find(body->entries,feature.id,&document::PartHistoryEntry::id);
        graph.set_history_cursor(body->scope.id,static_cast<std::size_t>(entry-body->entries.begin())+1);
        doc.set_body_history(graph);
        document::DocumentSession snapshot(doc,calculated);
        const auto* input=workspace::calculated_operation_input(snapshot,{});require(input,"Review Thin input missing");
        const auto sketch=std::ranges::find(doc.sketches,feature.feature.sketch_id,&sketcher::Sketch::id);
        require(sketch!=doc.sketches.end(),"Review Thin profile missing");
        if(sketch->corner_radii.empty()&&sketch->segments.size()==4) {
            const auto wire=app::authored_feature_wire(snapshot,feature.id);
            tests::verify_rectangular_thin_start(doc,feature,wire);
        }
        std::vector<kernel::ViewerEdge> candidates;
        for(const auto& edge:input->mesh.edges)if(edge.reference.owner_id==feature.id&&longitudinal(edge,sketch->normal()))
            candidates.push_back(edge);
        std::cout<<"Review "<<feature.name<<" longitudinal input edges="<<candidates.size()<<std::endl;
        if(candidates.size()<2){std::cout<<"Review has no calculated material edges; input errors:";
            for(const auto& [id,error]:input->calculation_errors)std::cout<<' '<<id<<": "<<error;
            std::cout<<'\n';continue;}
        for(double radius:{.1,.25,.4,1.}) {
            workspace::Workspace live;live.add_part(doc,calculated);live.activate(doc.document_id);
            auto treatment=document::PartDocument::create_fillet_container({candidates[0].reference,candidates[1].reference});
            treatment.edge_treatment.primary_size=treatment.edge_treatment.secondary_size=radius;
            treatment.edge_treatment.routes={{candidates[0].reference},{candidates[1].reference}};
            const auto before=live.open_part(doc.document_id)->session.document().serialized();
            bool committed=false;
            try {
                committed=workspace::commit_edge_treatment(live,engine,doc.document_id,treatment,workspace::EdgeTreatmentEditMode::Create);
            }catch(const std::exception& error) {
                require(live.open_part(doc.document_id)->session.document().serialized()==before,"Rejected review fillet mutated its document");
                std::cout<<"Review "<<feature.name<<" two-edge radius="<<radius<<" rejected: "<<error.what()<<'\n';
                throw;
            }
            require(committed,"Review fillet did not commit");
            const auto& errors=live.open_part(doc.document_id)->session.calculated_boundaries().back().calculation_errors;
            std::cout<<"Review "<<feature.name<<" two-edge radius="<<radius<<" errors="<<errors.size()<<'\n';
            for(const auto& [id,error]:errors)std::cout<<"  "<<(id==treatment.id?"FILLET":"OTHER")<<": "<<error<<'\n';
            require(errors.empty(),"Actual review two-edge fillet retained a calculation error");

        }
    }
}
void review_edge_treatment_preview(const kernel::OcctKernel& engine,
        const std::filesystem::path& file) {
    std::vector<kernel::BodyResult> calculated;
    auto source=document::PartDocument::load(file,&calculated);
    workspace::Workspace live;
    live.add_part(source,calculated);
    live.activate(source.document_id);
    if(!std::getenv("ZIMA_EDGE_TREATMENT_DIAGNOSTIC_SAVED_ONLY"))
        static_cast<void>(workspace::regenerate_part(live,engine,
            source.document_id));
    const auto& session=live.open_part(source.document_id)->session;
    const auto target=std::find_if(session.document().history.rbegin(),
        session.document().history.rend(),[](const auto& feature) {
            return feature.feature_kind==document::FeatureKind::Fillet;
        });
    require(target!=session.document().history.rend(),
        "Actual preview review has no Fillet");
    const auto& feature=*target;
    const auto* input=workspace::calculated_operation_input(session,
        feature.id);
    require(input,"Actual Fillet preview lost its rollback input");
    std::vector<std::vector<kernel::ViewerEdge>> groups;
    for(std::size_t route=0;route<feature.edge_treatment.routes.size();
            ++route)
        groups.push_back(document::current_treatment_selection_wire(
            feature.edge_treatment,route,std::nullopt,input->mesh));
    require(groups.size()==1,
        "Actual preview review expected one Fillet route");
    const auto paths=app::workspace_detail::
        ordered_edge_treatment_preview_paths(
            document::actual_edge_treatment_intervals(groups.front()));
    require(paths.size()==1&&paths.front().edges.size()==1&&
            paths.front().edges.front().points.size()>=2,
        "Actual preview review lost its one-edge route");
    const auto preview=app::workspace_detail::edge_treatment_preview_wire(
        groups,feature.edge_treatment,feature.feature_kind,feature.id,
        &input->mesh);
    require(preview.edges.size()==4,
        "Actual Fillet preview did not retain two rails and two terminal curves");
    const auto& route=paths.front().edges.front();
    const auto start_axis=kernel::dimension_unit({
        route.points[1].x-route.points.front().x,
        route.points[1].y-route.points.front().y,
        route.points[1].z-route.points.front().z});
    const auto end_axis=kernel::dimension_unit({
        route.points.back().x-route.points[route.points.size()-2].x,
        route.points.back().y-route.points[route.points.size()-2].y,
        route.points.back().z-route.points[route.points.size()-2].z});
    const auto axial_span=[](const kernel::ViewerEdge& wire,
            const kernel::Vec3& node,const kernel::Vec3& axis) {
        double minimum=1.0e100,maximum=-1.0e100;
        for(const auto& point:wire.points) {
            const double value=(point.x-node.x)*axis.x+
                (point.y-node.y)*axis.y+(point.z-node.z)*axis.z;
            minimum=std::min(minimum,value);
            maximum=std::max(maximum,value);
        }
        return maximum-minimum;
    };
    const double first_span=axial_span(preview.edges[2],
        route.points.front(),start_axis);
    const double last_span=axial_span(preview.edges[3],
        route.points.back(),end_axis);
    require(first_span>1.0e-3&&last_span>1.0e-3,
        "Actual Fillet preview retained a flat cap at an earlier radius");
    std::cout<<"Actual Fillet preview "<<feature.name<<": first curved span="
        <<first_span<<" mm, last curved span="<<last_span<<" mm passed\n";
}
void diagnose_edge_treatment(const kernel::OcctKernel& engine,
        const std::filesystem::path& file,const std::string& feature_name) {
    std::vector<kernel::BodyResult> calculated;
    auto source=document::PartDocument::load(file,&calculated);
    const auto requested=std::ranges::find_if(source.history,
        [&](const auto& candidate) {
            return candidate.name==feature_name||candidate.id==feature_name;
        });
    if(requested!=source.history.end()) {
        if(const auto* value=std::getenv(
                "ZIMA_EDGE_TREATMENT_DIAGNOSTIC_PRIMARY_SIZE"))
            requested->edge_treatment.primary_size=std::strtod(value,nullptr);
        if(std::getenv("ZIMA_EDGE_TREATMENT_DIAGNOSTIC_MOVE_LAST")) {
            auto graph=source.body_history;
            const auto* owner=graph.owner(requested->id);
            require(owner,"Diagnostic edge treatment has no Body owner");
            auto body=*owner;
            const auto entry=std::ranges::find(body.entries,requested->id,
                &document::PartHistoryEntry::id);
            require(entry!=body.entries.end(),
                "Diagnostic edge treatment is missing from its Body");
            const auto moved=*entry;
            body.entries.erase(entry);
            body.entries.push_back(moved);
            body.cursor=body.entries.size();
            graph.update_body(std::move(body));
            source.set_body_history(std::move(graph));
        }
    }
    if(const auto* input_name=std::getenv(
            "ZIMA_EDGE_TREATMENT_DIAGNOSTIC_LIST_INPUT")) {
        const auto input_feature=std::ranges::find_if(source.history,
            [&](const auto& candidate) {
                return candidate.name==input_name||candidate.id==input_name;
            });
        require(input_feature!=source.history.end(),
            "Requested diagnostic input feature is missing");
        auto graph=source.body_history;
        const auto* owner=graph.owner(input_feature->id);
        require(owner,"Requested diagnostic input has no Body owner");
        auto body=*owner;
        const auto entry=std::ranges::find(body.entries,input_feature->id,
            &document::PartHistoryEntry::id);
        require(entry!=body.entries.end(),
            "Requested diagnostic input is missing from its Body");
        body.cursor=static_cast<std::size_t>(entry-body.entries.begin());
        graph.update_body(std::move(body));
        source.set_body_history(std::move(graph));
        // The persisted calculated cache describes the document's saved final
        // cursor.  A diagnostic rollback must calculate the requested history
        // boundary instead of publishing that later cached body first.
        calculated.clear();
    }
    if(requested!=source.history.end()) {
        const auto operations=source.kernel_operations();
        const auto operation=std::ranges::find(
            operations,requested->id,&kernel::HistoryOperation::owner_id);
        if(operation!=operations.end()) {
            if(const auto* fillet=std::get_if<kernel::FilletRequest>(
                    &operation->primitive))
                std::cout<<"Diagnostic calculation methods: document="
                    <<static_cast<int>(requested->edge_treatment.calculation_method)
                    <<" kernel="<<static_cast<int>(fillet->calculation_method)
                    <<'\n';
            else if(const auto* chamfer=std::get_if<kernel::ChamferRequest>(
                    &operation->primitive))
                std::cout<<"Diagnostic calculation methods: document="
                    <<static_cast<int>(requested->edge_treatment.calculation_method)
                    <<" kernel="<<static_cast<int>(chamfer->calculation_method)
                    <<'\n';
        }
    }
    workspace::Workspace live;
    live.add_part(source,calculated);
    live.activate(source.document_id);
    static_cast<void>(workspace::regenerate_part(live,engine,
        source.document_id));
    auto* state=live.open_part(source.document_id);
    require(state,"Diagnostic Part is not open");
    if(const auto* value=std::getenv(
            "ZIMA_EDGE_TREATMENT_DIAGNOSTIC_TRY_SIZE")) {
        const auto* owner=std::getenv(
            "ZIMA_EDGE_TREATMENT_DIAGNOSTIC_TRY_EDGE_OWNER");
        const auto* suffix=std::getenv(
            "ZIMA_EDGE_TREATMENT_DIAGNOSTIC_TRY_EDGE_SUFFIX");
        require(owner&&suffix,
            "Diagnostic edge owner and semantic suffix are required");
        const auto* input=workspace::calculated_operation_input(state->session);
        require(input,"Diagnostic edge treatment has no cursor input");
        const auto edge=std::ranges::find_if(input->mesh.edges,
            [&](const auto& candidate) {
                return candidate.reference.owner_id==owner&&
                    candidate.reference.semantic_key.ends_with(suffix);
            });
        require(edge!=input->mesh.edges.end(),
            "Diagnostic edge treatment target edge is missing");
        auto treatment=document::PartDocument::create_fillet_container(
            {edge->reference});
        treatment.name="Diagnostic Fillet";
        treatment.edge_treatment.primary_size=std::strtod(value,nullptr);
        treatment.edge_treatment.secondary_size=
            treatment.edge_treatment.primary_size;
        treatment.edge_treatment.calculation_method=
            document::EdgeTreatmentParameters::CalculationMethod::Zima;
        require(workspace::commit_edge_treatment(live,engine,
            source.document_id,treatment,
            workspace::EdgeTreatmentEditMode::Create),
            "Diagnostic edge treatment did not commit");
        state=live.open_part(source.document_id);
        require(state,"Diagnostic Part disappeared after commit");
        const auto& result=state->session.calculated_boundaries().back();
        std::cout<<"Diagnostic Fillet R="
            <<treatment.edge_treatment.primary_size<<" errors="
            <<result.calculation_errors.size()<<" edges="
            <<result.mesh.edges.size()<<'\n';
        for(const auto& [id,error]:result.calculation_errors)
            std::cout<<"Calculation error "<<id<<": "<<error<<'\n';
        return;
    }
    const auto& session=state->session;
    const auto& document=session.document();
    if(const auto* input_name=std::getenv(
            "ZIMA_EDGE_TREATMENT_DIAGNOSTIC_LIST_INPUT")) {
        const auto input_feature=std::ranges::find_if(document.history,
            [&](const auto& candidate) {
                return candidate.name==input_name||candidate.id==input_name;
            });
        require(input_feature!=document.history.end(),
            "Requested diagnostic input feature is missing");
        const auto* boundary=workspace::calculated_operation_input(session);
        if((!boundary||boundary->mesh.edges.empty())) {
            const auto* body=document.body_history.owner(input_feature->id);
            require(body,"Requested diagnostic input has no Body owner");
            const auto entry=std::ranges::find(body->entries,
                input_feature->id,&document::PartHistoryEntry::id);
            require(entry!=body->entries.end()&&entry!=body->entries.begin(),
                "Requested diagnostic input has no predecessor");
            boundary=workspace::calculated_operation_output(session,
                std::prev(entry)->id);
        }
        require(boundary,"Requested diagnostic input has no boundary");
        std::cout<<"Input before "<<input_feature->name<<" edges="
            <<boundary->mesh.edges.size()<<'\n';
        for(std::size_t index=0;index<boundary->mesh.edges.size();++index) {
            const auto& edge=boundary->mesh.edges[index];
            if(edge.points.empty())continue;
            std::cout<<"  "<<index<<" points="<<edge.points.size()
                <<" from=("<<edge.points.front().x<<','
                <<edge.points.front().y<<','<<edge.points.front().z
                <<") to=("<<edge.points.back().x<<','
                <<edge.points.back().y<<','<<edge.points.back().z
                <<") ref="<<edge.reference.owner_id<<" | "
                <<edge.reference.semantic_key<<'\n';
        }
        return;
    }
    std::cout<<"History edge treatments:\n";
    for(const auto& candidate:document.history)
        if(candidate.feature_kind==document::FeatureKind::Fillet||
                candidate.feature_kind==document::FeatureKind::Chamfer)
            std::cout<<"  "<<candidate.name<<" | "<<candidate.id<<'\n';
    if(feature_name=="*") {
        for(const auto& candidate:document.history)
            if(candidate.feature_kind==document::FeatureKind::Fillet||
                    candidate.feature_kind==document::FeatureKind::Chamfer)
                diagnose_edge_treatment(engine,file,candidate.id);
        return;
    }
    const auto feature=std::ranges::find_if(document.history,
        [&](const auto& candidate) {
            return candidate.name==feature_name||candidate.id==feature_name;
        });
    require(feature!=document.history.end(),
        "Requested edge treatment is missing");
    require(feature->feature_kind==document::FeatureKind::Fillet||
            feature->feature_kind==document::FeatureKind::Chamfer,
        "Requested feature is not an edge treatment");
    std::cout<<feature->name<<" kind="
        <<(feature->feature_kind==document::FeatureKind::Fillet?
            "Fillet":"Chamfer")<<" primary="
        <<feature->edge_treatment.primary_size<<" secondary="
        <<feature->edge_treatment.secondary_size<<" mode="
        <<(feature->feature_kind==document::FeatureKind::Fillet?
            static_cast<int>(feature->edge_treatment.fillet_mode):
            static_cast<int>(feature->edge_treatment.chamfer_mode))<<'\n';
    const auto* input=workspace::calculated_operation_input(session,
        feature->id);
    require(input,"Requested edge treatment has no rollback input");
    std::vector<std::vector<kernel::ViewerEdge>> groups;
    for(std::size_t route=0;route<feature->edge_treatment.routes.size();
            ++route) {
        groups.push_back(document::current_treatment_selection_wire(
            feature->edge_treatment,route,std::nullopt,input->mesh));
        std::cout<<feature->name<<" route "<<route<<": stored="
            <<feature->edge_treatment.routes[route].size()<<" resolved="
            <<groups.back().size()<<'\n';
        for(std::size_t index=0;
                index<feature->edge_treatment.routes[route].size();++index) {
            const auto& reference=feature->edge_treatment.routes[route][index];
            std::cout<<"  stored "<<index<<' '<<reference.owner_id<<" | "
                <<reference.semantic_key.substr(0,120)<<'\n';
        }
        const auto surface_kind=[](const kernel::FaceReference& face) {
            if(!face.surface)return '?';
            switch(face.surface->kind) {
            case kernel::SurfaceGeometry::Kind::Plane:return 'P';
            case kernel::SurfaceGeometry::Kind::Cylinder:return 'C';
            case kernel::SurfaceGeometry::Kind::Cone:return 'N';
            case kernel::SurfaceGeometry::Kind::Torus:return 'T';
            }
            return '?';
        };
        for(std::size_t index=0;index<groups.back().size();++index) {
            const auto& edge=groups.back()[index];
            double minimum_dot=2.,maximum_dot=-2.;
            if(edge.edge_treatment_side_directions.size()==2&&
                    edge.edge_treatment_side_directions[0].size()==
                        edge.points.size()&&
                    edge.edge_treatment_side_directions[1].size()==
                        edge.points.size())
                for(std::size_t point=0;point<edge.points.size();++point) {
                    const auto& first=edge.edge_treatment_side_directions[0][point];
                    const auto& second=edge.edge_treatment_side_directions[1][point];
                    const double first_length=std::hypot(
                        std::hypot(first.x,first.y),first.z);
                    const double second_length=std::hypot(
                        std::hypot(second.x,second.y),second.z);
                    if(first_length>1.0e-12&&second_length>1.0e-12) {
                        const double dot=(first.x*second.x+first.y*second.y+
                            first.z*second.z)/(first_length*second_length);
                        minimum_dot=std::min(minimum_dot,dot);
                        maximum_dot=std::max(maximum_dot,dot);
                    }
                }
            std::cout<<"  edge "<<index<<" points="<<edge.points.size()
                <<" guides="<<edge.edge_treatment_side_references.size()<<'/'
                <<edge.edge_treatment_side_directions.size()<<" surfaces=";
            for(const auto& face:edge.edge_treatment_side_references)
                std::cout<<surface_kind(face);
            if(minimum_dot<=1.)std::cout<<" dot="<<minimum_dot<<".."
                <<maximum_dot;
            if(!edge.points.empty())
                std::cout<<" from=("<<edge.points.front().x<<','
                    <<edge.points.front().y<<','<<edge.points.front().z
                    <<") to=("<<edge.points.back().x<<','
                    <<edge.points.back().y<<','<<edge.points.back().z<<')';
            std::cout<<" ref="<<edge.reference.owner_id<<" | "
                <<edge.reference.semantic_key.substr(0,120);
            std::cout<<'\n';
        }
        const auto paths=app::workspace_detail::
            ordered_edge_treatment_preview_paths(groups.back());
        std::cout<<"  ordered paths="<<paths.size();
        for(const auto& path:paths)std::cout<<' '<<path.edges.size();
        std::cout<<'\n';
    }
    const auto preview=app::workspace_detail::edge_treatment_preview_wire(
        groups,feature->edge_treatment,feature->feature_kind,feature->id,
        &input->mesh);
    const auto authored=app::authored_feature_wire(session,feature->id);
    std::size_t preview_points{},authored_points{};
    for(const auto& edge:preview.edges)preview_points+=edge.points.size();
    for(const auto& edge:authored)authored_points+=edge.points.size();
    std::cout<<feature->name<<" input edges="<<input->mesh.edges.size()
        <<" preview="<<preview.edges.size()<<'/'<<preview_points
        <<" authored="<<authored.size()<<'/'<<authored_points<<'\n';
    for(std::size_t index=0;index<preview.edges.size();++index) {
        const auto& edge=preview.edges[index];
        if(edge.points.empty())continue;
        std::cout<<"  preview "<<index<<" points="<<edge.points.size()
            <<" from=("<<edge.points.front().x<<','
            <<edge.points.front().y<<','<<edge.points.front().z
            <<") to=("<<edge.points.back().x<<','
            <<edge.points.back().y<<','<<edge.points.back().z<<")\n";
    }
    for(const auto& [id,error]:
            session.calculated_boundaries().back().calculation_errors)
        std::cout<<"Calculation error "<<id<<": "<<error<<'\n';
    if(feature->feature_kind==document::FeatureKind::Fillet&&
            std::getenv("ZIMA_EDGE_TREATMENT_COMPARE_CHAMFER")) {
        auto comparison=document;
        const auto replacement=std::ranges::find(
            comparison.history,feature->id,&document::HistoryContainer::id);
        require(replacement!=comparison.history.end(),
            "Chamfer comparison lost its source feature");
        replacement->feature_kind=document::FeatureKind::Chamfer;
        replacement->edge_treatment.chamfer_mode=
            document::EdgeTreatmentParameters::ChamferMode::EqualDistance;
        replacement->edge_treatment.secondary_size=
            replacement->edge_treatment.primary_size;
        const auto compared=engine.evaluate_history(
            comparison.kernel_operations());
        require(!compared.empty(),"Chamfer comparison produced no boundary");
        std::cout<<"Chamfer comparison errors="
            <<compared.back().calculation_errors.size()<<'\n';
        for(const auto& [id,error]:compared.back().calculation_errors)
            std::cout<<"  "<<id<<": "<<error<<'\n';
    }
}
void rounded_profile_matrix(const kernel::OcctKernel& engine) {
    unsigned cases{};
    for(auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ})
    for(bool reversed:{false,true})
    for(auto mode:{document::ThinMode::OneSide,document::ThinMode::OtherSide,document::ThinMode::Symmetric})
    for(unsigned corners:{1u,2u}) {
        auto doc=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        sketch.plane=plane;sketch.plane_auto=false;sketch.refresh_default_frame();
        static_cast<void>(sketch.add_rectangle(0,0,30,40));const auto segments=sketch.segments;
        auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
        feature.feature.result_type=document::ProfileResultType::Thin;feature.feature.thin_mode=mode;
        feature.feature.thin_thickness=1;feature.feature.sides[0].length=20;feature.feature.reversed_sides=reversed;
        doc.history={feature};document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Rounded Thin profile"));
        graph.insert({document::PartHistoryKind::Feature,feature.id});doc.set_body_history(graph);
        std::vector<std::string> corner_ids;
        for(double radius:{8.619847297682325,6.,10.}) {
            static_cast<void>(sketch.add_corner_fillet(segments[0].id,segments[1].id,radius));
            if(corners==2)static_cast<void>(sketch.add_corner_fillet(segments[2].id,segments[3].id,radius));
            if(corner_ids.empty())for(const auto& corner:sketch.corner_radii)corner_ids.push_back(corner.id);
            else for(std::size_t i=0;i<corner_ids.size();++i)require(sketch.corner_radii[i].id==corner_ids[i],"Radius edit replaced a source corner identity");
            doc.sketches={sketch};doc.resolve_constructions();
            const auto wire=doc.feature_preview_edges(feature,{});unsigned rails{};
            std::set<std::array<long long,2>> actual,expected_points;
            for(const auto& edge:wire)if(longitudinal(edge,doc.sketches.front().normal()))++rails;
            require(rails==2*(4+corners),"Rounded Thin preview omitted or duplicated native tangent-junction rails");
            auto results=engine.evaluate_history(doc.kernel_operations());
            require(!results.empty()&&results.back().calculation_errors.empty(),"A valid rounded Thin profile failed to calculate");
            auto measured=results.back();engine.ensure_body_properties(measured);
            const double outside=mode==document::ThinMode::OneSide?0:mode==document::ThinMode::OtherSide?1:.5;
            const double inside=mode==document::ThinMode::OneSide?1:mode==document::ThinMode::OtherSide?0:.5;
            const auto quantize=[](double x,double y){return std::array{std::llround(x*1e7),std::llround(y*1e7)};};
            for(double offset:{-outside,inside}) {
                for(const auto& point:std::vector<std::array<double,2>>{{offset,offset},{30-radius,offset},{30-offset,radius},{30-offset,40-offset}})
                    expected_points.insert(quantize(point[0],point[1]));
                if(corners==1)expected_points.insert(quantize(offset,40-offset));
                else {expected_points.insert(quantize(radius,40-offset));expected_points.insert(quantize(offset,40-radius));}
            }
            for(const auto& edge:wire)if(longitudinal(edge,doc.sketches.front().normal())) {
                const auto p=doc.sketches.front().local_point(edge.points.front());actual.insert(quantize(p[0],p[1]));
            }
            require(actual==expected_points,"Rounded Thin rails do not match exact offset line/arc junctions");
            const auto area=[&](double offset){return (30+2*offset)*(40+2*offset)-corners*(1-std::acos(-1.)/4)*std::pow(radius+offset,2);};
            const auto expected=20*(area(outside)-area(-inside));
            require(std::abs(measured.volume-expected)<1e-5,"Rounded Thin volume disagrees with the independent line/arc area integral");
            sketch=sketcher::Sketch::from_serialized(sketch.serialized());++cases;
        }
    }
    std::cout<<"Rounded Thin profiles: "<<cases<<" native volume/rail/identity/radius-edit cases passed"<<std::endl;
}

}
int main(int argc,char** argv) {
    QCoreApplication application(argc,argv);
    try{
        if(argc>1&&std::string_view(argv[1])=="--sketch-profile-wire"){sketch_wire_matrix();copy_wire_matrix();return 0;}
        if(argc>1&&std::string_view(argv[1])=="--edge-treatment-wire") {
            const auto before=kernel::body_calculation_count.load();
            edge_treatment_source_node_labels();rolling_edge_treatment_preview();
            independent_fillet_node_preview();planar_terminal_wire();circular_terminal_wire();circular_cylinder_terminal_wire();
            require(kernel::body_calculation_count.load()==before,"Wire interaction calculated a Body");
            return 0;
        }
        if(const auto* file=std::getenv("ZIMA_SKETCH_WIRE_REVIEW_FILE")){actual_sketch_wire(std::filesystem::u8path(file));return 0;}
        if(const auto* file=std::getenv(
                "ZIMA_EDGE_TREATMENT_PREVIEW_REVIEW_FILE")) {
            kernel::OcctKernel engine;
            if(const auto* feature=std::getenv(
                    "ZIMA_EDGE_TREATMENT_DIAGNOSTIC_FEATURE")) {
                diagnose_edge_treatment(engine,std::filesystem::u8path(file),
                    feature);
                return 0;
            }
            review_edge_treatment_preview(engine,
                std::filesystem::u8path(file));
            return 0;
        }
        kernel::OcctKernel engine;line_bend_wire(engine);
        planar_surface_wire_and_cues(engine);rectangular_matrix(engine);
        edge_treatment_source_node_labels();rolling_edge_treatment_preview();
        independent_fillet_node_preview();planar_terminal_wire();circular_terminal_wire();circular_cylinder_terminal_wire();
        revolution_matrix(engine);rounded_profile_matrix(engine);
        if(const auto* file=std::getenv("ZIMA_THIN_REVIEW_FILE"))review_fillets(engine,std::filesystem::u8path(file));
        return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
