#include <zima/kernel/sheet_exchange.hpp>
#include <zima/kernel/sheet_reference_aliases.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/sheet_exchange_operations.hpp>
#include <zima/interchange/dxf.hpp>
#include <zima/interchange/step_model.hpp>
#include <QTemporaryDir>
#include <source_location>
#include <zima/document/flat.hpp>
#include <zima/document/profile_status.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/line_bend.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/solid_state_calculation.hpp>
#include <zima/document/sheet_rip.hpp>
#include <zima/document/sheet_from_body.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/metadata_operations.hpp>
#include <zima/workspace/flat_operations.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/sheet_state_operations.hpp>
#include <zima/workspace/line_bend_operations.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Shape.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepTools.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include <iostream>
#include <map>
#include <array>
#include <cmath>
#include <chrono>
#include <numbers>
#include <iomanip>
#include <fstream>
#include <atomic>
#include <future>
#include <thread>
#include "profile_solid_fixture.hpp"
#include "../app/reference_tree_policy.hpp"

namespace {
using namespace zima;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-5,const std::source_location location=std::source_location::current()){if(std::abs(a-b)>tolerance)throw std::runtime_error("Mismatch at line "+std::to_string(location.line())+": "+std::to_string(a)+" versus "+std::to_string(b));}
double measured_volume(const kernel::OcctKernel& engine,const kernel::BodySnapshot& snapshot) {
    auto body=snapshot.get();engine.ensure_body_properties(body);return body.volume;
}
void curved_partition_contract(kernel::OcctKernel& engine) {
    for(const auto rotation:std::array<kernel::Vec3,2>{{{0,0,0},{17,31,43}}}) {
        test::CircularExtrusion cylinder{10,5};cylinder.translation={23,-41,7};cylinder.rotation_degrees=rotation;
        const auto body=engine.evaluate_history({{"curved-partition",static_cast<kernel::ExtrusionRequest>(cylinder)}}).back();
        const auto source_shape=body.kernel_shape.get();
        for(bool upper:{false,true}) {
            const auto cap=std::ranges::find_if(body.mesh.original_references.triangle_references,[&](const auto& face) {
                return face.semantic_key.starts_with(upper?"end:":"start:")&&face.surface&&
                    face.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
            });
            check(cap!=body.mesh.original_references.triangle_references.end(),"Curved partition cap missing");
            auto frame=kernel::annotation_frame(cylinder.translation,rotation);
            frame.origin=frame.world({0,0,upper?5.:0.});
            const auto native=engine.capture_reference_face(body,*cap);
            for(double sign:{-1.,1.})for(bool quarter:{false,true}) {
                std::vector<std::array<double,3>> planes{{sign,0,0}};
                if(quarter)planes.push_back({0,sign,0});
                const auto result=kernel::clip_sheet_face_contour(native,frame,planes,1e-6);
                check(!result.arcs.empty()&&result.curves.size()==(quarter?2:1),"Curved partition omitted its arc or cut borders");
                double sweep{};
                for(const auto& arc:result.arcs) {
                    near(arc.radius,10,1e-7);near(arc.center.x,0,1e-7);near(arc.center.y,0,1e-7);
                    double angle=std::atan2(arc.end.y,arc.end.x)-std::atan2(arc.start.y,arc.start.x);
                    if(arc.clockwise)angle=-angle;
                    if(angle<0)angle+=2*std::numbers::pi;
                    sweep+=angle;
                    const double middle=std::atan2(arc.start.y,arc.start.x)+(arc.clockwise?-1:1)*angle*.5;
                    check(sign*std::cos(middle)>=-1e-8&&(!quarter||sign*std::sin(middle)>=-1e-8),
                        "Curved partition retained the opposite side");
                }
                near(sweep,quarter?std::numbers::pi*.5:std::numbers::pi,1e-7);
                for(const auto& curve:result.curves) {
                    check(curve.degree==1&&curve.poles.size()==2,"Curved partition approximated a cut border");
                    for(const auto p:curve.poles)check(sign*p.x>=-1e-7&&(!quarter||sign*p.y>=-1e-7),
                        "Curved partition border escaped its half-planes");
                }
            }
        }
        check(body.kernel_shape.get()==source_shape,"Curved partition changed its source");
    }
}
void rip_contract(kernel::OcctKernel& engine) {
    // RIP consumes every exact ordinary native curve while construction
    // geometry remains inert. RIP imprints local source-face regions; sheet
    // conversion owns the later branch construction, not through-solid cuts.
    auto exact=sketcher::Sketch::create_default();
    const std::vector<std::string> expected{
        exact.add_segment(0,1,10,1),
        exact.add_circle(3,3,1),
        exact.add_arc(5,3,6,3,5,4),
        exact.add_ellipse(7,3,8.5,3,7,3.5),
        exact.add_elliptical_arc(2,6,3.5,6,2,6.5,3.5,6,2,6.5),
        exact.add_bspline({{5,6},{6,7},{8,5},{9,6}},3)};
    static_cast<void>(exact.add_segment(0,7,10,7,1e-6,true));
    if(exact.segments.size()!=2||exact.circles.size()!=1||
            exact.arcs.size()!=1||exact.ellipses.size()!=1||
            exact.elliptical_arcs.size()!=1||exact.bsplines.size()!=1)
        throw std::runtime_error("Invalid native RIP curve fixture");
    const auto request=document::sheet_rip_request({&exact},.05);
    if(request.curves.size()!=expected.size()) {
        std::string actual_ids;
        for(const auto& curve:request.curves)
            actual_ids+=" "+curve.source_id;
        throw std::runtime_error(
            "RIP did not consume every ordinary native Sketch curve exactly once: expected "+
            std::to_string(expected.size())+", actual "+
            std::to_string(request.curves.size())+"; ids:"+actual_ids);
    }
    for(const auto& id:expected)
        check(std::ranges::count(request.curves,id,
                &kernel::SheetRipCurve::source_id)==1,
            "RIP changed or omitted a native Sketch curve identity");
    check(std::ranges::none_of(request.curves,[](const auto& curve) {
            return curve.source_id.empty();
        }),"RIP emitted an unidentified native Sketch curve");
    bool duplicate_rejected{};
    try {static_cast<void>(document::sheet_rip_request(
        {&exact,&exact},.05));}
    catch(const std::invalid_argument&) {duplicate_rejected=true;}
    check(duplicate_rejected,
        "RIP accepted the same Sketch reference more than once");

    const auto split=[&](sketcher::Sketch sketch,const char* owner,unsigned expected_faces=7) {
        const auto rip=document::sheet_rip_request({&sketch},.01);
        test::ProfilePrism stock{10,8,6};
        const auto result=engine.evaluate_history({
            {std::string(owner)+":stock",stock},
            {owner,rip}}).back();
        check(result.calculation_errors.empty(),
            "RIP partition produced a calculation error");
        near(measured_volume(engine,result),480,.0001);
        const auto shape=kernel::read_calculated_body_shape(result);
        unsigned solids{};
        for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())
            ++solids;
        check(solids==1,"RIP cut through the source solid");
        unsigned faces{};
        for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next())++faces;
        check(faces==expected_faces,"RIP did not split exactly its local source face");
    };
    auto open=sketcher::Sketch::create_default();
    static_cast<void>(open.add_segment(0,4,10,4));
    split(std::move(open),"rip-open");
    auto closed=sketcher::Sketch::create_default();
    static_cast<void>(closed.add_circle(5,4,2));
    split(std::move(closed),"rip-closed");
    auto arc=sketcher::Sketch::create_default();
    static_cast<void>(arc.add_arc(5,-3,10,4,0,4));split(std::move(arc),"rip-arc");
    auto ellipse=sketcher::Sketch::create_default();
    static_cast<void>(ellipse.add_ellipse(5,4,8,4,5,6));split(std::move(ellipse),"rip-ellipse");
    auto elliptic=sketcher::Sketch::create_default();
    static_cast<void>(elliptic.add_elliptical_arc(5,0,10,0,5,4,10,0,0,0));split(std::move(elliptic),"rip-elliptic-arc");
    auto spline=sketcher::Sketch::create_default();
    static_cast<void>(spline.add_bspline({{0,4},{3,6},{7,2},{10,4}},3));split(std::move(spline),"rip-spline");
    auto junction=sketcher::Sketch::create_default();
    static_cast<void>(junction.add_segment(0,4,10,2));
    static_cast<void>(junction.add_segment(0,4,10,6));
    check(junction.points.size()==3,"RIP junction does not share its native start point");
    split(std::move(junction),"rip-junction",8);
}
void rip_conversion_contract(kernel::OcctKernel& engine) {
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("RIP source");
    auto flat=document::PartDocument::create_sketch_container();
    flat.feature_kind=document::FeatureKind::Flat;
    flat.flat.thickness_override=true;
    flat.flat.thickness=2;
    flat.flat.direction=document::ExtrusionDirection::Reverse;
    auto profile=sketcher::Sketch::create_default();
    profile.owner_container_id=flat.id;
    flat.flat.sketch_id=profile.id;
    static_cast<void>(profile.add_rectangle(-50,-40,50,40));
    part.insert_history_entry(document::PartHistoryKind::Feature,flat.id);
    part.history.push_back(flat);
    part.sketches.push_back(profile);
    auto rip_feature=document::PartDocument::create_sketch_container();
    rip_feature.feature_kind=document::FeatureKind::Sketch;
    auto rip=sketcher::Sketch::create_default();
    rip.owner_container_id=rip_feature.id;
    static_cast<void>(rip.add_segment(-50,0,50,0));
    part.insert_history_entry(document::PartHistoryKind::Feature,
        rip_feature.id);
    part.history.push_back(rip_feature);
    part.sketches.push_back(rip);

    const auto cache=workspace::calculate_part_with_resolved_references(
        engine,part);
    const auto& faces=cache.back().body_outputs.at(body)->mesh.
        original_references.triangle_references;
    const auto seed=std::ranges::find_if(faces,[&](const auto& face) {
        return face.owner_id==flat.id&&face.surface&&
            face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
            std::abs(face.surface->axis.z)>.99&&std::abs(face.surface->origin.z)<1e-7;
    });
    check(seed!=faces.end(),"RIP conversion fixture has no source skin");
    const double source_volume=measured_volume(engine,
        cache.back().body_outputs.at(body));
    const auto converted=workspace::prepare_sheet_from_body(part,cache,
        *seed,2,engine,true,{},std::vector<std::string>{rip.id});
    const auto* boundary=converted.document.find_container(
        converted.container_id);
    check(boundary&&boundary->sheet_from_body.rip_sketches==
            std::vector<std::string>{rip.id},
        "Sheet from Body did not persist its RIP Sketch reference");
    check(converted.created.size()==2&&
            std::ranges::count_if(boundary->sheet_from_body.child_bindings,
                [](const auto& binding){return binding.root;})==2,
        "RIP conversion did not author both material root regions");
    check(!converted.created.empty()&&
            converted.calculated.back().calculation_errors.empty(),
        "Sheet from Body did not calculate through its RIP Sketch");
    near(measured_volume(engine,
        converted.calculated.back().body_outputs.at(body)),source_volume,.001);
    auto reopened=document::PartDocument::from_serialized(
        converted.document.serialized());
    const auto cold=workspace::calculate_part_with_resolved_references(
        engine,reopened);
    check(cold.back().calculation_errors.empty(),
        "RIP Sheet from Body failed cold regeneration");
    near(measured_volume(engine,cold.back().body_outputs.at(body)),
        source_volume,.001);
    workspace::Workspace live;
    auto before=converted.document;
    before.body_history.activate(body);
    const auto id=before.document_id;
    live.add_part(before,converted.calculated);
    auto& session=live.open_part(id)->session;
    const auto revision=session.revision();
    workspace::delete_part_history(live,id,engine,rip_feature.id);
    check(session.revision()==revision+1&&!session.document().find_container(rip_feature.id),
        "RIP source deletion did not commit exactly once");
    const auto verify_release=[&] {
        const auto* conversion=session.document().find_container(converted.container_id);
        check(conversion&&std::ranges::all_of(conversion->sheet_from_body.child_bindings,
            [](const auto& binding){return binding.detached;}),
            "Deleting the RIP Sketch did not release its converted sheet");
        auto saved=document::PartDocument::from_serialized(session.document().serialized());
        const auto regenerated=workspace::calculate_part_with_resolved_references(engine,saved);
        check(regenerated.back().calculation_errors.empty(),"Released RIP sheet failed cold regeneration");
        near(measured_volume(engine,regenerated.back().body_outputs.at(body)),source_volume,.001);
    };
    verify_release();
    for(int repeat=0;repeat<2;++repeat) {
        check(workspace::step_part_document_history(live,id,false)&&
            session.document().find_container(rip_feature.id),"RIP source deletion Undo failed");
        check(std::ranges::none_of(session.document().find_container(converted.container_id)->sheet_from_body.child_bindings,
            [](const auto& binding){return binding.detached;}),"RIP Undo did not restore source bindings");
        check(workspace::step_part_document_history(live,id,true),"RIP source deletion Redo failed");
        verify_release();
    }
}
void owned_rip_contract(kernel::OcctKernel& engine) {
    for(const bool same_body:{true,false}) {
        auto part=document::PartDocument::create_default();
        const auto source=part.body_history.create_body("Source");
        auto solid=test::rectangular_feature(part,{100,80,3});
        part.insert_history_entry(document::PartHistoryKind::Feature,solid.id);part.history.push_back(solid);
        auto cache=workspace::calculate_part_with_resolved_references(engine,part);
        const auto& faces=cache.back().body_outputs.at(source)->mesh.triangle_references;
        const auto face=std::ranges::find_if(faces,[](const auto& f){return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&f.surface->origin.z>1.49&&std::abs(f.surface->axis.z)>.99;});
        check(face!=faces.end(),"Owned RIP source face missing");const auto seed=*face;
        const auto target=same_body?source:part.body_history.create_body("Sheet");
        auto marker=document::PartDocument::create_sheet_from_body_container();
        auto draft=document::create_general_surface_sketch(marker);
        auto sketch=sketcher::Sketch::from_serialized(draft.sketch_serialized);
        draft.sketch_feature->placement.z=1.5;
        const auto line=sketch.add_segment(-50,0,50,0);
        auto dimension=sketch.create_segment_dimension(line);sketch.apply_dimension(dimension);
        draft.sketch_serialized=sketch.serialized();
        document::resolve_general_surface_sketch(draft,{});
        const auto before=part.serialized();
        check(workspace::stage_sheet_from_body_rips(part,{}, {sketch.id},{draft}),"RIP draft was not staged");
        check(!workspace::stage_sheet_from_body_rips(part,{}, {sketch.id},{draft}),"Unchanged RIP staging reported changes");
        {
            auto invalid=part;invalid.find_container(sketch.owner_container_id)->placement.z=99;
            invalid.resolve_constructions();
            workspace::Workspace live;live.add_part(part,cache);
            auto& session=live.open_part(part.document_id)->session;
            const auto revision=session.revision();const auto unchanged=session.document().serialized();
            workspace::ModelingConfirmation confirmation;
            for(int press=0;press<2;++press) {
                auto pending=invalid;
                workspace::stage_unresolved_sheet_from_body(pending,marker,seed,1,true,{}, {sketch.id});
                workspace::ModelingConfirmationAttempt attempt(confirmation,live,part.document_id);
                bool rejected{};
                try {
                    workspace::PartCalculationPolicy policy;policy.reject_errors=false;
                    auto failed=attempt.calculate(pending,policy,[&](auto& candidate,const auto& recovery) {
                        return workspace::calculate_part_with_resolved_references(engine,candidate,&cache,recovery);
                    });
                    check(press==1&&attempt.accepted(marker.id),"Failed RIP was accepted before the second OK");
                    workspace::commit_part_document(live,part.document_id,std::move(pending),std::move(failed));
                }catch(const std::runtime_error&) {rejected=true;}
                if(press==0)check(rejected&&attempt.failed()&&session.revision()==revision&&session.document().serialized()==unchanged,"First failed RIP confirmation changed the document");
                else check(!rejected&&session.revision()==revision+1,"Second failed RIP confirmation did not commit once");
            }
            auto saved=document::PartDocument::from_serialized(session.document().serialized(session.calculated_boundaries()));
            auto cold=workspace::calculate_part_with_resolved_references(engine,saved);
            check(cold.back().calculation_errors.contains(marker.id)&&document::sheet_from_body_rip_owner(saved,sketch.id),"Unresolved RIP lost its error or owned Sketch on reopen");
            near(measured_volume(engine,cold.back().body_outputs.at(source)),24000,.01);
            saved.find_container(sketch.owner_container_id)->placement.z=1.5;
            auto repaired=workspace::calculate_part_with_resolved_references(engine,saved,&cold);
            check(repaired.back().calculation_errors.empty()&&saved.find_container(marker.id)->sheet_from_body.child_bindings.size()==2,"RIP repair did not generate its sheet branches");
            near(measured_volume(engine,repaired.back().body_outputs.at(target)),8000,.01);
            workspace::commit_part_document(live,part.document_id,std::move(saved),std::move(repaired));
            check(session.undo()&&session.calculated_boundaries().back().calculation_errors.contains(marker.id),"RIP repair Undo lost the unresolved definition");
            check(session.redo()&&session.calculated_boundaries().back().calculation_errors.empty(),"RIP repair Redo failed");
        }
        const auto converted=workspace::prepare_sheet_from_body(part,cache,seed,1,engine,true,{}, {sketch.id});
        check(converted.calculated.back().calculation_errors.empty()&&converted.created.size()==2,"Owned RIP conversion failed");
        near(measured_volume(engine,converted.calculated.back().body_outputs.at(target)),8000,.01);
        check(document::sheet_from_body_rip_owner(converted.document,sketch.id)&&
            document::sheet_from_body_rip_owner(converted.document,sketch.owner_container_id)->id==converted.container_id,"RIP ownership missing");
        auto reopened=document::PartDocument::from_serialized(converted.document.serialized());
        auto cold=workspace::calculate_part_with_resolved_references(engine,reopened);
        check(cold.back().calculation_errors.empty(),"Owned RIP cold regeneration failed");
        near(measured_volume(engine,cold.back().body_outputs.at(target)),8000,.01);
        {
            auto broken=reopened;
            broken.find_container(sketch.owner_container_id)->placement.z=99;
            workspace::stage_unresolved_sheet_from_body(broken,*broken.find_container(converted.container_id),seed,1,true,{}, {sketch.id});
            auto failed=workspace::calculate_part_with_resolved_references(engine,broken,&cold);
            check(failed.back().calculation_errors.contains(converted.container_id),"Failed conversion edit lost its parent diagnostic");
            check(broken.find_container(converted.container_id)->sheet_from_body.child_bindings.size()==2,"Failed conversion edit discarded authored children");
            // An edited conversion keeps its last valid sheet, whereas a
            // failed first creation (above) keeps the unconverted solid.
            near(measured_volume(engine,failed.back().body_outputs.at(target)),8000,.01);
            auto restored=document::PartDocument::from_serialized(broken.serialized(failed));
            const auto restored_cache=workspace::calculate_part_with_resolved_references(engine,restored);
            check(restored_cache.back().calculation_errors.contains(converted.container_id),"Failed conversion edit lost its diagnostic after cold reopen");
            restored.find_container(sketch.owner_container_id)->placement.z=1.5;
            const auto fixed=workspace::calculate_part_with_resolved_references(engine,restored,&restored_cache);
            check(fixed.back().calculation_errors.empty(),"Failed conversion edit could not be repaired");
            near(measured_volume(engine,fixed.back().body_outputs.at(target)),8000,.01);
        }
        auto removed=reopened;
        check(workspace::stage_sheet_from_body_rips(removed,converted.container_id,{},{}),"Removing owned RIP did not change its definition");
        check(!removed.find_container(sketch.owner_container_id),"Removing RIP retained its owned Sketch feature");
        const auto unsplit=workspace::prepare_edited_sheet_from_body(removed,cold,converted.container_id,seed,1,engine,true);
        check(unsplit.calculated.back().calculation_errors.empty(),"Removing owned RIP broke conversion Properties");
        near(measured_volume(engine,unsplit.calculated.back().body_outputs.at(target)),8000,.01);
        auto released=reopened;
        check(workspace::release_sheet_from_body_bindings(released,converted.container_id,&cold),"Owned RIP release failed");
        check(!document::sheet_from_body_rip_owner(released,sketch.id),"Released RIP is still owned");
        auto released_cache=workspace::calculate_part_with_resolved_references(engine,released);
        check(released_cache.back().calculation_errors.empty(),"Released RIP failed regeneration");
        const auto native=std::ranges::find(released.sketches,sketch.id,&sketcher::Sketch::id);
        check(native!=released.sketches.end()&&!native->suppressed&&native->segments==sketch.segments&&native->dimensions==sketch.dimensions,"Released RIP lost editable geometry or dimensions");
        near(native->resolved_origin.z,1.5);
        near(measured_volume(engine,released_cache.back().body_outputs.at(target)),8000,.01);
        workspace::Workspace live;live.add_part(reopened,cold);
        workspace::delete_part_history(live,reopened.document_id,engine,converted.container_id);
        auto& session=live.open_part(reopened.document_id)->session;
        check(!session.document().find_container(sketch.owner_container_id),"Deleting conversion orphaned its owned RIP");
        check(workspace::step_part_document_history(live,reopened.document_id,false)&&document::sheet_from_body_rip_owner(session.document(),sketch.id),"Owned RIP deletion Undo failed");
        check(workspace::step_part_document_history(live,reopened.document_id,true)&&!session.document().find_container(sketch.owner_container_id),"Owned RIP deletion Redo failed");
    }
}
void line_bend_contract(kernel::OcctKernel& engine) {
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Line Bend sheet");
    auto flat=document::PartDocument::create_sketch_container();
    flat.feature_kind=document::FeatureKind::Flat;
    flat.flat.thickness_override=true;
    flat.flat.thickness=2;
    flat.flat.direction=document::ExtrusionDirection::Reverse;
    auto profile=sketcher::Sketch::create_default();
    profile.owner_container_id=flat.id;
    flat.flat.sketch_id=profile.id;
    static_cast<void>(profile.add_rectangle(-50,-40,50,40));
    part.insert_history_entry(document::PartHistoryKind::Feature,flat.id);
    part.history.push_back(flat);
    part.sketches.push_back(profile);
    const auto flat_calculated=
        workspace::calculate_part_with_resolved_references(engine,part);

    auto bend=document::PartDocument::create_sketch_container();
    bend.feature_kind=document::FeatureKind::LineBend;
    bend.line_bend.radius=5;
    bend.line_bend.angle_degrees=90;
    bend.line_bend.thickness_override=true;
    bend.line_bend.thickness=2;
    bend.line_bend.k_factor_override=true;
    bend.line_bend.k_factor=.5;
    bend.line_bend.fixed_side=1;
    auto line=sketcher::Sketch::create_default();
    line.owner_container_id=bend.id;
    bend.line_bend.sketch_id=line.id;
    bend.line_bend.segment_id=line.add_segment(-50,0,50,0);
    part.insert_history_entry(document::PartHistoryKind::Feature,bend.id);
    part.history.push_back(bend);
    part.sketches.push_back(line);

    const auto calculated=workspace::calculate_part_with_resolved_references(
        engine,part);
    check(calculated.back().calculation_errors.empty(),
        "Line Bend produced a calculation error");
    near(measured_volume(engine,calculated.back().body_outputs.at(body)),
        16000,.01);
    const auto& mesh=calculated.back().body_outputs.at(body)->mesh;
    const auto request=document::line_bend_request(bend,line,
        document::sheet_metal_defaults(part));
    auto material=document::line_bend_material_definition(bend,line,
        document::sheet_metal_defaults(part));
    const double material_length=request.angle*request.neutral_radius;
    material.unfolded=true;
    const auto authored_center=line.world_point(-50,0);
    near(kernel::sheet_material::coordinates(material,authored_center).length,
        material_length*.5,1e-8);
    check(std::ranges::all_of(mesh.triangle_references,
            [&](const auto& face) {
                return face.owner_id==bend.id&&
                    face.display_owner_id==bend.id;
            })&&std::ranges::all_of(mesh.edges,[&](const auto& edge) {
                return edge.reference.owner_id==bend.id&&
                    edge.display_owner_id==bend.id;
            }),"Line Bend result still selects an earlier sheet feature");
    check(std::ranges::any_of(mesh.triangle_references,[&](const auto& face) {
            return face.owner_id==bend.id&&face.surface&&
                face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&
                face.sheet_owner==bend.id;
        }),"Line Bend did not publish its cylindrical material region");
    const auto axis=std::ranges::find_if(mesh.axes,[&](const auto& value) {
        return value.reference.owner_id==bend.id&&
            value.reference.semantic_key=="line-bend:axis";
    });
    check(axis!=mesh.axes.end(),"Line Bend did not publish its bend axis");
    const auto expected_axis=kernel::sheet_material::add(
        kernel::sheet_material::sub(request.origin,
            kernel::sheet_material::mul(request.radial,request.radius)),
        kernel::sheet_material::mul(request.along,
            (request.along_min+request.along_max)*.5));
    near(std::hypot(axis->point.x-expected_axis.x,
        axis->point.y-expected_axis.y,axis->point.z-expected_axis.z),0,1e-8);
    const auto& flat_mesh=flat_calculated.back().body_outputs.at(body)->mesh;
    const auto preview=document::line_bend_preview(bend,line,
        document::sheet_metal_defaults(part),flat_mesh);
    check(preview.edges.size()>flat_mesh.edges.size()&&
            std::ranges::all_of(preview.edges,[&](const auto& edge) {
                return edge.reference.owner_id==bend.id;
            })&&std::ranges::any_of(preview.edges,[](const auto& edge) {
                return edge.points.size()>3;
            }),"Line Bend authored preview is not the complete bent sheet wire");
    {
        auto state_part=part;
        auto unbend=document::PartDocument::create_sketch_container();
        unbend.feature_kind=document::FeatureKind::Unbend;
        unbend.name="Line Bend Unbend";
        unbend.sheet_state.all=true;
        state_part.insert_history_entry(document::PartHistoryKind::Feature,
            unbend.id);
        state_part.history.push_back(unbend);
        auto state=workspace::calculate_part_with_resolved_references(
            engine,state_part);
        for(const auto& [owner,error]:state.back().calculation_errors)
            std::cerr<<"Line Bend Unbend "<<owner<<": "<<error<<'\n';
        check(state.back().calculation_errors.empty(),
            "Line Bend cannot be unbent");
        near(measured_volume(engine,state.back().body_outputs.at(body)),
            16000,.01);
        auto bend_back=document::PartDocument::create_sketch_container();
        bend_back.feature_kind=document::FeatureKind::BendBack;
        bend_back.name="Line Bend Bend Back";
        bend_back.sheet_state.all=true;
        state_part.insert_history_entry(document::PartHistoryKind::Feature,
            bend_back.id);
        state_part.history.push_back(bend_back);
        state=workspace::calculate_part_with_resolved_references(
            engine,state_part,&state);
        check(state.back().calculation_errors.empty(),
            "Unbent Line Bend cannot be bent back");
        near(measured_volume(engine,state.back().body_outputs.at(body)),
            16000,.01);
    }
    {
        auto chained=part;
        auto next=document::PartDocument::create_sketch_container();
        next.feature_kind=document::FeatureKind::LineBend;
        next.line_bend.radius=4;
        next.line_bend.angle_degrees=45;
        next.line_bend.thickness_override=true;
        next.line_bend.thickness=2;
        next.line_bend.k_factor_override=true;
        next.line_bend.k_factor=.5;
        auto next_line=sketcher::Sketch::create_default();
        next_line.owner_container_id=next.id;
        next.line_bend.sketch_id=next_line.id;
        next.line_bend.segment_id=next_line.add_segment(-50,20,50,20);
        document::ConstructionReference current_edge;
        current_edge.owner_id=bend.id;
        current_edge.semantic_key=mesh.edges.front().reference.semantic_key;
        next.placement.references.push_back(std::move(current_edge));
        chained.insert_history_entry(document::PartHistoryKind::Feature,
            next.id);
        chained.history.push_back(next);
        chained.sketches.push_back(next_line);
        const auto operations=chained.kernel_operations();
        const auto operation=std::ranges::find(operations,next.id,
            &kernel::HistoryOperation::owner_id);
        check(operation!=operations.end()&&operation->sheet_material&&
                operation->sheet_material->parent_owner_id==bend.id,
            "A chained Line Bend does not attach to the current Line Bend edge");
    }
    {
        workspace::Workspace live;live.add_part(part);
        auto* state=live.open_part(part.document_id);
        state->session.update_calculated_boundaries(calculated);
        const auto revision=state->session.revision();
        const auto* cache=state->session.calculated_boundaries().data();
        check(!workspace::commit_line_bend(live,engine,part.document_id,
                bend,line)&&state->session.revision()==revision&&
                state->session.calculated_boundaries().data()==cache,
            "Unchanged Line Bend recalculated geometry or created Undo");
        auto invalid=line;
        static_cast<void>(invalid.add_segment(-50,10,50,10));
        bool rejected{};
        try {static_cast<void>(workspace::commit_line_bend(live,engine,
            part.document_id,bend,std::move(invalid)));}
        catch(const std::invalid_argument&) {rejected=true;}
        check(rejected&&state->session.revision()==revision&&
                state->session.calculated_boundaries().data()==cache,
            "Invalid Line Bend partly changed history or geometry");
    }
    auto reopened=document::PartDocument::from_serialized(part.serialized());
    const auto* restored=reopened.find_container(bend.id);
    check(restored&&restored->feature_kind==document::FeatureKind::LineBend&&
            restored->line_bend==bend.line_bend,
        "Line Bend parameters changed during native round trip");
    const auto cold=workspace::calculate_part_with_resolved_references(
        engine,reopened);
    check(cold.back().calculation_errors.empty(),
        "Line Bend failed cold regeneration");
    near(measured_volume(engine,cold.back().body_outputs.at(body)),16000,.01);
    {
        auto zero=part;
        zero.find_container(bend.id)->line_bend.angle_degrees=0;
        const auto operations=zero.kernel_operations();
        const auto operation=std::ranges::find(operations,bend.id,
            &kernel::HistoryOperation::owner_id);
        check(operation!=operations.end()&&operation->suppressed,
            "Zero-degree Line Bend is not a straight inactive state");
        const auto zero_result=
            workspace::calculate_part_with_resolved_references(
                engine,zero,&calculated);
        check(zero_result.back().calculation_errors.empty(),
            "Zero-degree Line Bend produced a calculation error");
        near(measured_volume(engine,
            zero_result.back().body_outputs.at(body)),16000,.01);
    }

    {
        // POKUS.PRTZ regression: the authored line crosses the complete
        // rectangular sheet obliquely. Endpoint partition planes previously
        // cut two large triangular wedges from this exact arrangement.
        constexpr double width=163.77951049804688;
        constexpr double height=94.25962829589844;
        auto oblique=document::PartDocument::create_default();
        const auto oblique_body=oblique.body_history.create_body(
            "Oblique Line Bend");
        auto oblique_flat=document::PartDocument::create_sketch_container();
        oblique_flat.feature_kind=document::FeatureKind::Flat;
        oblique_flat.flat.thickness_override=true;
        oblique_flat.flat.thickness=1;
        oblique_flat.flat.direction=document::ExtrusionDirection::Reverse;
        auto oblique_profile=sketcher::Sketch::create_default();
        oblique_profile.owner_container_id=oblique_flat.id;
        oblique_flat.flat.sketch_id=oblique_profile.id;
        static_cast<void>(oblique_profile.add_rectangle(0,0,width,height));
        oblique.insert_history_entry(document::PartHistoryKind::Feature,
            oblique_flat.id);
        oblique.history.push_back(oblique_flat);
        oblique.sketches.push_back(oblique_profile);
        const auto oblique_flat_result=
            workspace::calculate_part_with_resolved_references(engine,oblique);

        auto oblique_bend=document::PartDocument::create_sketch_container();
        oblique_bend.feature_kind=document::FeatureKind::LineBend;
        oblique_bend.line_bend.radius=1;
        oblique_bend.line_bend.angle_degrees=90;
        oblique_bend.line_bend.thickness_override=true;
        oblique_bend.line_bend.thickness=1;
        oblique_bend.line_bend.k_factor_override=true;
        oblique_bend.line_bend.k_factor=.3183;
        oblique_bend.line_bend.fixed_side=1;
        auto oblique_line=sketcher::Sketch::create_default();
        oblique_line.owner_container_id=oblique_bend.id;
        oblique_bend.line_bend.sketch_id=oblique_line.id;
        oblique_bend.line_bend.segment_id=oblique_line.add_segment(
            101.05405093447132,0,69.12366156353653,height);
        oblique.insert_history_entry(document::PartHistoryKind::Feature,
            oblique_bend.id);
        oblique.history.push_back(oblique_bend);
        oblique.sketches.push_back(oblique_line);

        const auto oblique_result=
            workspace::calculate_part_with_resolved_references(engine,oblique);
        check(oblique_result.back().calculation_errors.empty(),
            "Oblique Line Bend reproduced from POKUS.PRTZ failed");
        const double oblique_segment_length=std::hypot(
            101.05405093447132-69.12366156353653,height);
        const double oblique_expected_volume=width*height+
            oblique_segment_length*(std::numbers::pi/2)*
                (.5-oblique_bend.line_bend.k_factor);
        const double oblique_valid_volume=measured_volume(engine,
            oblique_result.back().body_outputs.at(oblique_body));
        near(oblique_valid_volume,oblique_expected_volume,.05);
        const auto& oblique_mesh=
            oblique_result.back().body_outputs.at(oblique_body)->mesh;
        check(std::ranges::none_of(oblique_mesh.edges,[](const auto& edge) {
                return edge.reference.semantic_key.find(
                    "line-bend:partition:first")!=std::string::npos||
                    edge.reference.semantic_key.find(
                    "line-bend:partition:last")!=std::string::npos;
            }),"Oblique Line Bend retained an artificial endpoint seam");
        std::size_t straight_boundaries{},attachable_boundaries{};
        for(const auto& edge:oblique_mesh.edges) {
            if(kernel::sheet_edge_role(edge)!=
                    kernel::SheetEdgeRole::Boundary||edge.points.size()<2)
                continue;
            const auto delta=kernel::sheet_material::sub(
                edge.points.back(),edge.points.front());
            const double edge_length=std::sqrt(
                kernel::sheet_material::dot(delta,delta));
            if(edge_length<1e-6)continue;
            const auto direction=kernel::sheet_material::mul(
                delta,1/edge_length);
            if(std::ranges::any_of(edge.points,[&](const auto& point) {
                    return std::sqrt(kernel::sheet_material::dot(
                        kernel::sheet_material::cross(
                            kernel::sheet_material::sub(
                                point,edge.points.front()),direction),
                        kernel::sheet_material::cross(
                            kernel::sheet_material::sub(
                                point,edge.points.front()),direction)))>1e-6;
                }))continue;
            ++straight_boundaries;
            try {
                static_cast<void>(document::bend_sheet_references(edge));
                ++attachable_boundaries;
            } catch(const std::invalid_argument&) {}
        }
        check(straight_boundaries>=4&&
                attachable_boundaries==straight_boundaries,
            "A straight boundary after an oblique Line Bend is not prepared for a following Bend");
        const auto oblique_preview=document::line_bend_preview(oblique_bend,
            oblique_line,document::sheet_metal_defaults(oblique),
            oblique_flat_result.back().body_outputs.at(oblique_body)->mesh);
        check(std::ranges::any_of(oblique_preview.dimensions,
                [&](const auto& dimension) {
                    return dimension.reference.owner_id==oblique_bend.id&&
                        dimension.reference.semantic_key=="parameter:angle"&&
                        dimension.kind==kernel::ViewerDimensionKind::Angular&&
                        std::abs(dimension.value-90)<1e-9;
                }),"Line Bend preview has no editable angle dimension");

        auto invalid=oblique;
        auto* invalid_bend=invalid.find_container(oblique_bend.id);
        auto invalid_line=*std::ranges::find(invalid.sketches,
            oblique_line.id,&sketcher::Sketch::id);
        invalid_line.segments.clear();invalid_line.points.clear();
        invalid_bend->line_bend.segment_id=invalid_line.add_segment(
            40,40,80,40);
        *std::ranges::find(invalid.sketches,oblique_line.id,
            &sketcher::Sketch::id)=std::move(invalid_line);
        const auto rejected=workspace::calculate_part_with_resolved_references(
            engine,invalid,&oblique_result);
        check(rejected.back().calculation_errors.contains(oblique_bend.id)&&
                rejected.back().body_outputs.contains(oblique_body),
            "A Line Bend ending inside continuous material was not rejected safely");
        near(measured_volume(engine,
            rejected.back().body_outputs.at(oblique_body)),
            width*height,.05);
    }

    const auto verify_variant=[&](int fixed_side,bool inner_tab) {
        auto variant=document::PartDocument::create_default();
        const auto variant_body=variant.body_history.create_body(
            inner_tab?"Inner Line Bend tab":"Line Bend direction variant");
        auto variant_flat=document::PartDocument::create_sketch_container();
        variant_flat.feature_kind=document::FeatureKind::Flat;
        variant_flat.flat.thickness_override=true;
        variant_flat.flat.thickness=2;
        variant_flat.flat.direction=document::ExtrusionDirection::Reverse;
        auto variant_profile=sketcher::Sketch::create_default();
        variant_profile.owner_container_id=variant_flat.id;
        variant_flat.flat.sketch_id=variant_profile.id;
        const double relief=75*std::numbers::pi/180*(5+1)*.5;
        if(inner_tab) {
            const std::array<std::array<double,2>,8> outline{{
                {-50,-40},{50,-40},{50,-relief},{20,-relief},
                {20,40},{-20,40},{-20,-relief},{-50,-relief}}};
            for(std::size_t i=0;i<outline.size();++i) {
                const auto& first=outline[i];
                const auto& last=outline[(i+1)%outline.size()];
                static_cast<void>(variant_profile.add_segment(
                    first[0],first[1],last[0],last[1]));
            }
        } else static_cast<void>(variant_profile.add_rectangle(
            -50,-40,50,40));
        variant.insert_history_entry(document::PartHistoryKind::Feature,
            variant_flat.id);
        variant.history.push_back(variant_flat);
        variant.sketches.push_back(variant_profile);

        auto variant_bend=document::PartDocument::create_sketch_container();
        variant_bend.feature_kind=document::FeatureKind::LineBend;
        variant_bend.line_bend.radius=5;
        variant_bend.line_bend.angle_degrees=75;
        variant_bend.line_bend.thickness_override=true;
        variant_bend.line_bend.thickness=2;
        variant_bend.line_bend.k_factor_override=true;
        variant_bend.line_bend.k_factor=.5;
        variant_bend.line_bend.fixed_side=fixed_side;
        auto variant_line=sketcher::Sketch::create_default();
        variant_line.owner_container_id=variant_bend.id;
        variant_bend.line_bend.sketch_id=variant_line.id;
        variant_bend.line_bend.segment_id=inner_tab?
            variant_line.add_segment(-20,0,20,0):
            variant_line.add_segment(-50,0,50,0);
        variant.insert_history_entry(document::PartHistoryKind::Feature,
            variant_bend.id);
        variant.history.push_back(variant_bend);
        variant.sketches.push_back(variant_line);

        const auto variant_request=document::line_bend_request(variant_bend,
            variant_line,document::sheet_metal_defaults(variant));
        auto variant_material=document::line_bend_material_definition(
            variant_bend,variant_line,
            document::sheet_metal_defaults(variant));
        auto variant_before=variant_material;
        variant_before.unfolded=true;
        const double variant_length=variant_request.angle*
            variant_request.neutral_radius;
        const kernel::sheet_material::Coordinate moving_point{
            (variant_request.along_min+variant_request.along_max)*.5,
            variant_length+10,0,true};
        const auto original=kernel::sheet_material::point(variant_before,
            moving_point);
        const auto folded=kernel::sheet_material::point(variant_material,
            moving_point);
        const auto displacement=kernel::sheet_material::sub(folded,original);
        const double normal_displacement=kernel::sheet_material::dot(
            displacement,variant_line.resolved_normal);
        check(normal_displacement>1e-6,
            "Line Bend direction does not follow its Sketch plane side");

        const auto result=workspace::calculate_part_with_resolved_references(
            engine,variant);
        check(result.back().calculation_errors.empty(),inner_tab?
            "Finite inner Line Bend produced a calculation error":
            "Line Bend side/direction variant produced a calculation error");
        near(measured_volume(engine,
            result.back().body_outputs.at(variant_body)),
            inner_tab?11200.-120*relief:16000.,.2);
        const bool has_cylinder=std::ranges::any_of(
                result.back().body_outputs.at(variant_body)->mesh.
                    triangle_references,
                [&](const auto& face) {
                    return face.owner_id==variant_bend.id&&face.surface&&
                        face.surface->kind==
                            kernel::SurfaceGeometry::Kind::Cylinder;
                });
        check(has_cylinder,inner_tab?
            "Finite inner Line Bend has no cylindrical material region":
            "Line Bend side/direction variant has no cylindrical region");
    };
    for(const int fixed_side:{-1,1})
        verify_variant(fixed_side,false);
    // The segment endpoints lie on the two re-entrant relief edges. Those
    // material boundaries isolate the finite moving tongue without endpoint
    // planes cutting the rest of the sheet.
    verify_variant(-1,true);
}
void empty_conversion_contract(kernel::OcctKernel& kernel) {
    for(const bool with_source:{false,true}) {
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Boundary source");
        std::string source_id;
        if(with_source) {
            auto box=test::rectangular_feature(part,{20,30,4});source_id=box.id;
            part.insert_history_entry(document::PartHistoryKind::Feature,box.id);
            part.history.push_back(box);
        }
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto before=part.serialized();
        auto boundary=workspace::prepare_sheet_from_body_boundary(part,cache,2,kernel,true);
        check(part.serialized()==before,"Empty conversion changed its source document");
        const auto* marker=boundary.document.find_container(boundary.container_id);
        check(marker&&marker->sheet_from_body.replaces_body&&
                marker->sheet_from_body.source_body_id==body&&
                !marker->sheet_from_body.source_face.reference.valid()&&
                marker->sheet_from_body.child_bindings.empty()&&boundary.created.empty(),
            "Empty conversion selected a source or generated sheet children");
        const auto verify_empty=[&](const auto& calculated) {
            check(!calculated.empty()&&calculated.back().calculation_errors.empty()&&
                    calculated.back().mesh.triangles.empty(),
                "Empty conversion did not hide preceding material");
        };
        verify_empty(boundary.calculated);
        if(with_source)check(!boundary.document.find_container(source_id)->suppressed,
            "Empty conversion suppressed the editable source definition");
        if(with_source) {
            const auto& faces=cache.back().mesh.original_references.triangle_references;
            const auto face=std::ranges::find_if(faces,[](const auto& value) {
                return value.surface&&value.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                    std::abs(value.surface->axis.z)>0.99;
            });
            check(face!=faces.end(),"Boundary edit fixture has no planar face");
            auto populated=workspace::prepare_edited_sheet_from_body(boundary.document,
                boundary.calculated,boundary.container_id,*face,1,kernel,true);
            check(populated.container_id==boundary.container_id&&!populated.created.empty(),
                "Editing the empty conversion lost its identity or failed to create children");
            const auto children=populated.document.find_container(boundary.container_id)->
                sheet_from_body.generated_features;
            auto resized=workspace::prepare_edited_sheet_from_body(populated.document,
                populated.calculated,boundary.container_id,*face,1.5,kernel,true);
            check(resized.document.find_container(boundary.container_id)->sheet_from_body.
                    generated_features==children,"Conversion Properties replaced stable child identities");
            check(resized.calculated.back().calculation_errors.empty(),
                "Conversion Properties failed to recalculate the changed thickness");
            auto cleared=workspace::prepare_edited_sheet_from_body(resized.document,
                resized.calculated,boundary.container_id,std::nullopt,1.5,kernel,true);
            verify_empty(cleared.calculated);
            for(const auto& child:children)check(!cleared.document.find_container(child),
                "Clearing conversion Properties left a bound generated child");
            check(cleared.document.find_container(source_id)&&
                    !cleared.document.find_container(source_id)->suppressed,
                "Conversion Properties damaged its preceding solid");
        }
        QTemporaryDir folder;check(folder.isValid(),"Empty conversion temporary folder failed");
        const auto path=std::filesystem::path(folder.path().toStdString())/"boundary.prtz";
        boundary.document.save(path,boundary.calculated);
        auto reopened=document::PartDocument::load(path);
        verify_empty(workspace::calculate_part_with_resolved_references(kernel,reopened));
        workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
        workspace::commit_part_document(live,id,boundary.document,boundary.calculated);
        auto& session=live.open_part(id)->session;
        for(int repeat=0;repeat<2;++repeat) {
            check(session.undo()&&!session.document().find_container(boundary.container_id),
                "Empty conversion Undo retained its marker");
            if(with_source)check(!session.calculated_boundaries().back().mesh.triangles.empty(),
                "Empty conversion Undo did not restore source material");
            check(session.redo()&&session.document().find_container(boundary.container_id),
                "Empty conversion Redo lost its marker");
            verify_empty(session.calculated_boundaries());
        }
        workspace::delete_part_history(live,id,kernel,boundary.container_id);
        check(!session.document().find_container(boundary.container_id),
            "Empty conversion deletion retained its marker");
        if(with_source) {
            near(measured_volume(kernel,session.calculated_boundaries().back()),2400,.001);
            check(session.undo(),"Empty conversion deletion has no Undo");
            static_cast<void>(workspace::set_part_history_cursor(live,id,kernel,1));
            check(!session.body_context_mesh().triangles.empty(),
                "Rolling back before the empty conversion did not display the source");
            static_cast<void>(workspace::set_part_history_cursor(live,id,kernel,2));
            check(session.body_context_mesh().triangles.empty(),
                "Returning past the empty conversion displayed source material");
        }
        auto next=test::rectangular_feature(boundary.document,{7,8,3});
        boundary.document.insert_history_entry(document::PartHistoryKind::Feature,next.id);
        boundary.document.history.push_back(next);
        const auto next_cache=workspace::calculate_part_with_resolved_references(
            kernel,boundary.document,&boundary.calculated);
        near(measured_volume(kernel,next_cache.back()),168,.001);
    }
}

void bent_conversion_contract(kernel::OcctKernel&);
void boundary_graph_correction_contract(const workspace::SheetBodyConversion&,kernel::OcctKernel&,
    std::vector<std::size_t>* observed_calculations=nullptr,
    const std::filesystem::path& output="build");
void contract(bool include_oblique_corners = true) {
    // Shared coincident vertices may have another branch's public identity.
    // Recovery must keep native aliases without resurrecting shortened edges.
    {
        kernel::ViewerReferenceGeometry authored;
        kernel::ViewerEdge edge;
        edge.reference={"flat","boundary",{}};
        edge.points={{0,0,0},{10,0,0}};
        edge.edge_treatment_endpoint_references={{"flat","first",{}},{"flat","last",{}}};
        edge.edge_treatment_side_references.resize(2);
        edge.edge_treatment_side_references[0].sheet_role=kernel::SheetFaceRole::SideA;
        edge.edge_treatment_side_references[1].sheet_role=kernel::SheetFaceRole::ThicknessFace;
        edge.exact_spline=kernel::BSplineGeometry{1,edge.points,{0,0,10,10},{1,1}};
        authored.edges.push_back(edge);
        for(std::size_t end=0;end<2;++end)
            authored.points.push_back({edge.points[end],edge.edge_treatment_endpoint_references[end]});
        for(bool reverse:{false,true})for(bool markers:{false,true}) {
            auto published=edge;
            published.edge_treatment_endpoint_references={{"bend","joined-a",{}},{"bend","joined-b",{}}};
            published.points.front().y=2e-14;
            if(reverse)std::ranges::reverse(published.points);
            auto points=markers?authored.points:std::vector<kernel::ViewerPoint>{};
            kernel::retain_sheet_endpoint_aliases(published,points,authored);
            check(points.size()==2&&published.reference==edge.reference&&
                    published.edge_treatment_side_references==edge.edge_treatment_side_references,
                "Sheet alias recovery changed edge identity, material side or point count");
            for(std::size_t end=0;end<2;++end) {
                const auto expected=reverse?1-end:end;
                check(published.edge_treatment_endpoint_references[end]==edge.edge_treatment_endpoint_references[expected],
                    "Sheet alias recovery changed endpoint order");
                const auto position=end?published.points.back():published.points.front();
                near(position.x,edge.points[expected].x,1e-12);near(position.y,0.,1e-12);
            }
            kernel::retain_sheet_endpoint_aliases(published,points,authored);
            check(points.size()==2,"Repeated sheet alias publication duplicated a point");
        }
        for(int variant:{0,1,2,3}) {
            auto changed=edge;
            changed.edge_treatment_endpoint_references={{"bend","joined-a",{}},{"bend","joined-b",{}}};
            if(variant<2)changed.points[variant].x+=variant?-.01:.01;
            if(variant==2)changed.reference.owner_id="another-branch";
            if(variant==3)changed.exact_spline=kernel::BSplineGeometry{2,{{0,0,0},{5,1,0},{10,0,0}},
                {0,0,0,1,1,1},{1,1,1}};
            const auto identities=changed.edge_treatment_endpoint_references;
            std::vector<kernel::ViewerPoint> points;
            kernel::retain_sheet_endpoint_aliases(changed,points,authored);
            check(points.empty()&&changed.edge_treatment_endpoint_references==identities,
                "Changed, shortened or foreign sheet edge recovered an unrelated point alias");
        }
    }
    kernel::OcctKernel kernel;
    empty_conversion_contract(kernel);
    std::cout<<"Empty conversion passed\n"<<std::flush;
    curved_partition_contract(kernel);
    rip_contract(kernel);
    std::cout<<"Curved partitions and native RIP passed\n"<<std::flush;
    rip_conversion_contract(kernel);
    std::cout<<"RIP conversion passed\n"<<std::flush;
    owned_rip_contract(kernel);
    line_bend_contract(kernel);
    {
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Rounded solid");
        auto box=test::rectangular_feature(part,{100,80,20});
        part.insert_history_entry(document::PartHistoryKind::Feature,box.id);part.history.push_back(box);
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        std::vector<kernel::EdgeReference> edges;
        for(const auto& edge:cache.back().body_outputs.at(body)->mesh.edges)
            if(std::ranges::any_of(edge.points,[](auto p){return std::hypot(p.x+50,p.y+40,p.z+10)<1e-6;}))edges.push_back(edge.reference);
        check(edges.size()==3,"Rounded corner fixture lacks three joining edges");
        auto fillet=document::PartDocument::create_fillet_container(edges);fillet.edge_treatment.primary_size=4;
        part.insert_history_entry(document::PartHistoryKind::Feature,fillet.id);part.history.push_back(fillet);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;
        cache=workspace::calculate_part_with_resolved_references(kernel,part,&cache,policy);
        const auto& references=cache.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::max_element(references,{},[](const auto& f){return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Plane?f.measured_area.value_or(0):0;});
        const auto before=part.serialized();bool rejected=false;
        std::string rejection;
        try {
            const auto conversion=workspace::prepare_sheet_from_body(
                part,cache,*seed,1,kernel);
            rejection="created="+std::to_string(conversion.created.size())+
                " skipped="+std::to_string(conversion.skipped);
        }
        catch(const std::invalid_argument& error) {
            rejection=error.what();
            rejected=rejection==
                "Sheet conversion cannot reproduce this surface transition.";
        }
        if(!rejected||part.serialized()!=before)
            throw std::runtime_error(
                "Three-edge corner blend was silently converted or modified: "+
                (rejection.empty()?"no rejection":rejection));
    }
    {
        // Three rounded perimeter edges reproduce the real Sheet-from-Body
        // branch layout: two outside bends meet one neighbour and the middle
        // bend meets neighbours at both ends. Each meeting extension must stop
        // at the thickness- and angle-corrected endpoint (one thickness for
        // this right-angle fixture).
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Three rounded sheet branches");
        constexpr double width=355.2950439453125;
        constexpr double height=154.76907755780147;
        constexpr double bottom_y=-10.449853897094727;
        constexpr double top_y=166.9654541015625;
        auto source_profile=sketcher::Sketch::create_default();
        // Keep the perimeter clockwise and the opening off-centre.  After a
        // STEP round trip this makes the source-face entry run opposite to
        // one native Bend End. Conversion must select the matching endpoint
        // explicitly; relying on the kernel edge order misplaces the holed
        // child Flat at the far end of its attachment.
        const std::vector<std::string> rectangle{
            source_profile.add_segment(width/2,bottom_y,-width/2,bottom_y),
            source_profile.add_segment(-width/2,bottom_y,-width/2,top_y),
            source_profile.add_segment(-width/2,top_y,width/2,top_y),
            source_profile.add_segment(width/2,top_y,width/2,bottom_y)};
        static_cast<void>(source_profile.add_circle(
            -width/4,bottom_y+40,5));
        const auto bottom_segment=std::ranges::find(
            source_profile.segments,rectangle.front(),
            &sketcher::SketchSegment::id);
        check(bottom_segment!=source_profile.segments.end(),
            "Three-branch fixture lost its bottom profile segment");
        static_cast<void>(source_profile.add_symmetric_constraint(
            bottom_segment->first_point_id,bottom_segment->second_point_id,
            "sketch_axis:y"));
        auto box=document::PartDocument::create_feature_container(
            source_profile.id);
        source_profile.owner_container_id=box.id;
        box.feature.sides[0].length=height;
        const auto origin=body+":origin";
        const auto frame_reference=[&](const char* plane,const char* role,
                bool orientation_only) {
            document::ConstructionReference reference;
            reference.owner_id=origin;
            reference.semantic_key=std::string("origin:plane:")+plane;
            reference.supports_offset=true;
            reference.orientation_drives_rotation=true;
            reference.orientation_role=role;
            reference.orientation_only=orientation_only;
            return reference;
        };
        box.placement.references={
            frame_reference("xz","front",false),
            frame_reference("xy","top",false),
            frame_reference("yz","top",false),
            frame_reference("xz","front",true),
            frame_reference("xy","top",true)};
        document::set_sheet_metal_defaults(part,
            {1.,0.318309886184});
        part.sketches.push_back(std::move(source_profile));
        part.insert_history_entry(document::PartHistoryKind::Feature,box.id);
        part.history.push_back(box);
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto& box_edges=cache.back().body_outputs.at(body)->mesh.edges;
        double bottom=INFINITY;
        for(const auto& edge:box_edges)for(const auto point:edge.points)
            bottom=std::min(bottom,point.z);
        std::vector<kernel::EdgeReference> perimeter;
        for(const auto& edge:box_edges)
            if(edge.points.size()==2&&std::ranges::all_of(edge.points,
                    [&](const auto& point){return std::abs(point.z-bottom)<1e-6;})&&
                    !std::ranges::all_of(edge.points,[&](const auto& point) {
                        return std::abs(point.y-top_y)<1e-6;
                    }))
                perimeter.push_back(edge.reference);
        check(perimeter.size()==3,
            "Three-branch fixture lacks its U-shaped bottom edge set");
        auto fillet=document::PartDocument::create_fillet_container(perimeter);
        fillet.edge_treatment.routes.clear();
        fillet.edge_treatment.route_end_faces.clear();
        for(const auto& edge:perimeter) {
            fillet.edge_treatment.routes.push_back({edge});
            fillet.edge_treatment.route_end_faces.emplace_back();
        }
        fillet.edge_treatment.primary_size=11;
        part.insert_history_entry(document::PartHistoryKind::Feature,fillet.id);
        part.history.push_back(fillet);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;
        cache=workspace::calculate_part_with_resolved_references(
            kernel,part,&cache,policy);
        const auto& faces=cache.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[&](const auto& face) {
            return face.surface&&face.surface->kind==
                    kernel::SurfaceGeometry::Kind::Plane&&
                    std::abs(face.surface->origin.z-bottom)<1e-6&&
                    face.surface->axis.z<-.999999&&!face.surface->reversed;
        });
        check(seed!=faces.end()&&seed->surface&&
                seed->surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                std::abs(seed->surface->origin.z-bottom)<1e-6,
            "Three-branch fixture lacks its rounded bottom face");
        const auto converted=workspace::prepare_sheet_from_body(
            part,cache,*seed,1,kernel);
        check(converted.created.size()==7&&converted.skipped==0,
            "Three rounded edges did not create four Flats and three Bends");
        const auto* conversion=converted.document.find_container(
            converted.container_id);
        check(conversion&&conversion->sheet_from_body.child_bindings.size()==
                    converted.created.size()&&
                conversion->sheet_from_body.child_bindings.front().root,
            "Sheet conversion did not retain one source binding per child");
        for(const auto& binding:
                conversion->sheet_from_body.child_bindings) {
            check(!binding.faces.empty()&&!binding.edges.empty()&&
                    binding.references_valid&&!binding.detached,
                "Sheet conversion source binding is incomplete");
            if(!binding.bend)continue;
            const auto has_role=[&](document::SheetFromBodyFaceRole role) {
                return std::ranges::any_of(binding.faces,
                    [&](const auto& face){return face.role==role;});
            };
            check((has_role(document::SheetFromBodyFaceRole::BendInner)||
                    has_role(document::SheetFromBodyFaceRole::BendOuter))&&
                    has_role(document::SheetFromBodyFaceRole::Adjacent),
                "Converted Bend did not retain its radius and adjacent source faces");
            check(std::ranges::any_of(binding.edges,[](const auto& edge) {
                    return edge.role==
                        document::SheetFromBodyEdgeRole::Entry;
                })&&std::ranges::any_of(binding.edges,[](const auto& edge) {
                    return edge.role==
                        document::SheetFromBodyEdgeRole::Exit;
                }),
                "Converted Bend did not retain its source entry and exit edges");
        }
        std::size_t double_meeting{},single_meeting{},bends{};
        std::string middle_bend;
        for(const auto& id:converted.created) {
            const auto* feature=converted.document.find_container(id);
            if(feature->feature_kind!=document::FeatureKind::Bend)continue;
            ++bends;
            const auto extension=document::bend_profile_extensions(*feature);
            const auto first=std::abs(extension[0]);
            const auto last=std::abs(extension[1]);
            const bool first_zero=first<1e-8,last_zero=last<1e-8;
            const bool first_ten=std::abs(first-10)<1e-8;
            const bool last_ten=std::abs(last-10)<1e-8;
            if(first_ten&&last_ten) {
                ++double_meeting;middle_bend=id;
            } else if((first_zero&&last_ten)||(last_zero&&first_ten))
                ++single_meeting;
            else throw std::runtime_error(
                "Sheet meeting-end setback is not radius 11 minus thickness 1");
        }
        check(bends==3&&double_meeting==1&&single_meeting==2,
            "Converted Bend meeting ends did not use the 11 - 1 setback");
        std::size_t clipped_flats{};
        for(const auto& id:converted.created) {
            const auto* flat=converted.document.find_container(id);
            if(!flat||flat->feature_kind!=document::FeatureKind::Flat)
                continue;
            const auto sketch=std::ranges::find(converted.document.sketches,
                flat->flat.sketch_id,&sketcher::Sketch::id);
            if(sketch==converted.document.sketches.end())continue;
            const auto first=std::ranges::find(sketch->external_references,
                sketch->id+":flat-attachment:first",
                &sketcher::SketchExternalReference::id);
            const auto last=std::ranges::find(sketch->external_references,
                sketch->id+":flat-attachment:last",
                &sketcher::SketchExternalReference::id);
            if(first==sketch->external_references.end()||
                    last==sketch->external_references.end())continue;
            check(first->cached_points.size()==1&&
                    last->cached_points.size()==1,
                "Converted Flat lost its Bend endpoint stations");
            ++clipped_flats;
        }
        check(clipped_flats==3,
            "Three-branch conversion did not clip every Flat after its Bend");
        check(converted.calculated.back().calculation_errors.empty()&&
                converted.calculated.back().body_outputs.at(body)->has_solid(),
            "Three-branch conversion produced no solid sheet");

        // Reimport the same analytic source as STEP. Unlike an editable
        // native solid, an imported body is finished supplier geometry: its
        // endpoint spans must be preserved verbatim rather than shortened a
        // second time by ZIMA's native-solid clearance rule.
        QTemporaryDir imported_fixture(
            QStringLiteral("build/three-sheet-step-XXXXXX"));
        check(imported_fixture.isValid(),
            "Cannot isolate imported three-branch fixture");
        const auto step_path=std::filesystem::u8path(
            imported_fixture.path().toStdString())/"finished-sheet.step";
        kernel.export_step(std::vector<kernel::PlacedBody>{{
            cache.back().body_outputs.at(body).get(),{},{}}},
            step_path.string());
        auto imported=interchange::import_step_part(
            document::PartDocument::create_default(),{},step_path);
        const auto& imported_faces=
            imported.calculated.back().mesh.original_references.
                triangle_references;
        const auto imported_seed=std::ranges::find_if(
            imported_faces,[&](const auto& face) {
                if(!face.surface||face.surface->kind!=
                        kernel::SurfaceGeometry::Kind::Plane)
                    return false;
                const auto& surface=*face.surface;
                const double outward_x=surface.axis.x*
                    (surface.reversed?-1:1);
                return std::abs(surface.origin.x+width/2)<1e-6&&
                    outward_x<-.999999;
            });
        check(imported_seed!=imported_faces.end()&&imported_seed->surface&&
                imported_seed->surface->kind==
                    kernel::SurfaceGeometry::Kind::Plane,
            "Imported finished sheet lacks a planar seed");
        const auto reconverted=workspace::prepare_sheet_from_body(
            imported.document,imported.calculated,*imported_seed,1,kernel);
        check(reconverted.created.size()==7&&reconverted.skipped==0,
            "Imported finished sheet did not reproduce its seven branches");
        const document::HistoryContainer* holed_flat=nullptr;
        std::size_t imported_flat_circles{};
        for(const auto& id:reconverted.created) {
            const auto* feature=reconverted.document.find_container(id);
            if(!feature||feature->feature_kind!=document::FeatureKind::Flat)
                continue;
            const auto sketch=std::ranges::find(reconverted.document.sketches,
                feature->flat.sketch_id,&sketcher::Sketch::id);
            check(sketch!=reconverted.document.sketches.end(),
                "Imported STEP Flat lost its profile Sketch");
            imported_flat_circles+=sketch->circles.size();
            if(!sketch->circles.empty())holed_flat=feature;
        }
        check(imported_flat_circles==1&&holed_flat,
            "Imported STEP full-circle opening was not retained as one native Sketch circle");
        const auto reconverted_geometry=
            workspace::construction_reference_source_geometry(
                reconverted.calculated);
        unsigned reverse_anchors{};
        for(const auto& id:reconverted.created) {
            const auto* feature=reconverted.document.find_container(id);
            if(!feature||feature->placement.references.size()<3)continue;
            const auto* edge=document::current_sheet_attachment_edge(
                feature->placement.references,reconverted_geometry);
            if(!edge||edge->edge_treatment_endpoint_references.size()!=2)
                continue;
            const auto& anchor=feature->placement.references[2];
            const auto& endpoint=
                edge->edge_treatment_endpoint_references.back();
            reverse_anchors+=anchor.owner_id==endpoint.owner_id&&
                anchor.semantic_key==endpoint.semantic_key&&
                anchor.instance_path==endpoint.instance_path;
        }
        check(reverse_anchors>0,
            "Imported STEP conversion ignored a reversed attachment endpoint");
        constexpr std::array imported_branch_order{
            document::FeatureKind::Flat,
            document::FeatureKind::Bend,document::FeatureKind::Flat,
            document::FeatureKind::Bend,document::FeatureKind::Flat,
            document::FeatureKind::Bend,document::FeatureKind::Flat};
        for(std::size_t index=0;index<imported_branch_order.size();++index) {
            const auto* feature=reconverted.document.find_container(
                reconverted.created[index]);
            check(feature&&feature->feature_kind==imported_branch_order[index],
                "Imported STEP conversion did not complete each Bend branch before starting the next branch");
        }
        std::size_t imported_elevens{},imported_zeros{};
        for(const auto& id:reconverted.created) {
            const auto* feature=reconverted.document.find_container(id);
            if(feature->feature_kind!=document::FeatureKind::Bend)continue;
            for(const auto extension:document::bend_profile_extensions(*feature)) {
                if(std::abs(extension)<1e-8)++imported_zeros;
                else if(std::abs(std::abs(extension)-11)<1e-8)
                    ++imported_elevens;
                else throw std::runtime_error(
                    "Imported STEP meeting end received a second setback");
            }
        }
        check(imported_elevens==4&&imported_zeros==2,
            "Imported STEP did not preserve its finished meeting endpoints");
        const auto complete_imported_sheet=[&](const auto& calculated) {
            return !calculated.empty()&&
                calculated.back().calculation_errors.empty()&&
                std::ranges::any_of(
                    calculated.back().body_outputs,
                    [](const auto& output){return output.second->has_solid();});
        };
        const auto check_imported_attachments=[&](const document::PartDocument& current) {
            for(const auto& id:reconverted.created) {
                const auto* expected=reconverted.document.find_container(id);
                const auto* actual=current.find_container(id);
                check(expected&&actual&&actual->placement.reference_valid&&
                        actual->placement.references==expected->placement.references,
                    "Imported sheet attachment lost its authored reference identity");
                near(actual->placement.x,expected->placement.x,1e-7);
                near(actual->placement.y,expected->placement.y,1e-7);
                near(actual->placement.z,expected->placement.z,1e-7);
                for(const auto& sketch:reconverted.document.sketches)if(sketch.owner_container_id==id) {
                    const auto found=std::ranges::find(current.sketches,sketch.id,&sketcher::Sketch::id);
                    check(found!=current.sketches.end(),"Imported sheet attachment lost its Sketch");
                    for(const auto delta:{kernel::sheet_material::sub(found->resolved_origin,sketch.resolved_origin),
                            kernel::sheet_material::sub(found->resolved_x_axis,sketch.resolved_x_axis),
                            kernel::sheet_material::sub(found->resolved_y_axis,sketch.resolved_y_axis),
                            kernel::sheet_material::sub(found->resolved_normal,sketch.resolved_normal)})
                        near(std::hypot(delta.x,delta.y,delta.z),0.,1e-7);
                }
            }
        };
        check_imported_attachments(reconverted.document);
        auto imported_cold_document=reconverted.document;
        const auto imported_cold=
            workspace::calculate_part_with_resolved_references(
                kernel,imported_cold_document);
        check(complete_imported_sheet(imported_cold),
            "Imported STEP conversion failed cold regeneration");
        check_imported_attachments(imported_cold_document);
        const auto* converted_sheet_body=
            reconverted.document.body_owner_for_object(holed_flat->id);
        check(converted_sheet_body,
            "Imported holed Flat has no owning sheet Body");
        const auto sheet_output=reconverted.calculated.back().body_outputs.find(
            converted_sheet_body->scope.id);
        check(sheet_output!=reconverted.calculated.back().body_outputs.end(),
            "Imported holed sheet Body has no calculated output");
        const auto& sheet_geometry=
            sheet_output->second->mesh.original_references;
        std::vector<const kernel::ViewerEdge*> bend_candidates;
        for(const auto& edge:sheet_geometry.edges) {
            if(edge.reference.owner_id!=holed_flat->id||
                    kernel::sheet_edge_role(edge)!=
                        kernel::SheetEdgeRole::Boundary||
                    edge.edge_treatment_endpoint_references.size()!=2)
                continue;
            try {
                static_cast<void>(document::bend_sheet_references(edge,
                    edge.edge_treatment_endpoint_references.front()));
                bend_candidates.push_back(&edge);
            } catch(const std::invalid_argument&) {}
        }
        std::ranges::sort(bend_candidates,{},[](const auto* edge) {
            const auto delta=kernel::sheet_material::sub(
                edge->points.back(),edge->points.front());
            return kernel::sheet_material::dot(delta,delta);
        });
        std::ranges::reverse(bend_candidates);
        bool appended_bend{};
        std::string appended_bend_error;
        for(const auto* edge:bend_candidates)try {
            auto with_bend=reconverted.document;
            with_bend.body_history.activate(converted_sheet_body->scope.id);
            auto bend=document::PartDocument::create_sketch_container();
            bend.feature_kind=document::FeatureKind::Bend;
            bend.name="STEP circle follow-up Bend";
            bend.bend.sheet_attachment=true;
            const auto defaults=document::sheet_metal_defaults(with_bend);
            bend.bend.thickness=defaults.thickness_mm.value_or(1.);
            bend.bend.k_factor=defaults.k_factor;
            bend.bend.radius_follows_thickness=true;
            bend.bend.angle_degrees=90;
            bend.placement.references=document::bend_sheet_references(*edge,
                edge->edge_treatment_endpoint_references.front());
            auto profile=sketcher::Sketch::create_default();
            profile.owner_container_id=bend.id;
            profile.name=bend.name;
            bend.bend.sketch_id=profile.id;
            document::initialize_bend_start_profile(profile,40);
            with_bend.insert_history_entry(
                document::PartHistoryKind::Feature,bend.id);
            with_bend.history.push_back(bend);
            with_bend.sketches.push_back(profile);
            with_bend.resolve_constructions(sheet_geometry);
            workspace::PartCalculationPolicy bend_policy;
            bend_policy.reject_errors=true;
            kernel::OcctKernel bend_kernel;
            const auto bent=workspace::calculate_part_with_resolved_references(
                bend_kernel,with_bend,&reconverted.calculated,bend_policy);
            auto reopened=document::PartDocument::from_serialized(
                with_bend.serialized());
            kernel::OcctKernel bend_cold_kernel;
            const auto bent_cold=workspace::
                calculate_part_with_resolved_references(
                    bend_cold_kernel,reopened);
            check(bent_cold.back().calculation_errors.empty()&&
                    bent_cold.back().body_outputs.at(
                        converted_sheet_body->scope.id)->has_solid(),
                "Bend after a STEP circle failed cold regeneration");
            appended_bend=true;
            break;
        } catch(const std::exception& error) {
            appended_bend_error=error.what();
        }
        if(!appended_bend)throw std::runtime_error(
            "A native Bend could not follow a STEP Flat containing a split circular opening: "+
            appended_bend_error);
        QTemporaryDir imported_native_fixture(
            QStringLiteral("build/three-sheet-native-XXXXXX"));
        check(imported_native_fixture.isValid(),
            "Cannot isolate imported native sheet fixture");
        const auto imported_native_path=std::filesystem::u8path(
            imported_native_fixture.path().toStdString())/
                "imported-finished-sheet.prtz";
        reconverted.document.save(
            imported_native_path,reconverted.calculated);
        auto imported_reopened=document::PartDocument::load(
            imported_native_path);
        check_imported_attachments(imported_reopened);
        const auto imported_reopened_cold=
            workspace::calculate_part_with_resolved_references(
                kernel,imported_reopened);
        check(complete_imported_sheet(imported_reopened_cold)&&
                std::ranges::all_of(reconverted.created,[&](const auto& id) {
                    return imported_reopened.find_container(id)!=nullptr;
                }),
            "Imported STEP conversion failed save, reopen or cold regeneration");
        check_imported_attachments(imported_reopened);
        workspace::Workspace imported_live;
        const auto imported_document_id=imported.document.document_id;
        imported_live.add_part(imported.document,imported.calculated);
        workspace::commit_part_document(imported_live,imported_document_id,
            reconverted.document,reconverted.calculated);
        check(workspace::step_part_document_history(
                    imported_live,imported_document_id,false)&&
                std::ranges::none_of(reconverted.created,[&](const auto& id) {
                    return imported_live.open_part(imported_document_id)->
                        session.document().find_container(id)!=nullptr;
                }),
            "Imported STEP conversion Undo did not restore its source history");
        check(workspace::step_part_document_history(
                    imported_live,imported_document_id,true)&&
                std::ranges::all_of(reconverted.created,[&](const auto& id) {
                    return imported_live.open_part(imported_document_id)->
                        session.document().find_container(id)!=nullptr;
                })&&complete_imported_sheet(imported_live.open_part(
                    imported_document_id)->session.calculated_boundaries()),
            "Imported STEP conversion Redo did not restore its native sheet");
        check_imported_attachments(imported_live.open_part(imported_document_id)->session.document());

        workspace::Workspace live;
        const auto document_id=converted.document.document_id;
        live.add_part(converted.document,converted.calculated);
        check(workspace::explode_sheet_from_body(live,kernel,document_id,
                converted.container_id,middle_bend),
            "Middle Bend could not be released before independent deletion");
        const auto deletion_plan=workspace::plan_history_deletion(
            live.open_part(document_id)->session.document(),middle_bend);
        check(deletion_plan.removed==std::set<std::string>{middle_bend}&&
                deletion_plan.affected.size()==1&&
                converted.document.find_container(
                    *deletion_plan.affected.begin())->feature_kind==
                    document::FeatureKind::Flat,
            "Middle-Bend deletion affected more than its directly attached Flat");
        workspace::delete_part_history(live,document_id,kernel,middle_bend);
        auto& deleted=live.open_part(document_id)->session;
        check(!deleted.document().find_container(middle_bend)&&
                deleted.document().history.size()==
                    converted.document.history.size()-1&&
                deleted.calculated_boundaries().back().calculation_errors.empty()&&
                deleted.calculated_boundaries().back().body_outputs.at(body)->has_solid(),
            "Deleting the middle Bend removed another sheet feature or solid");
        std::size_t retained_flats{};
        std::string invalid_flat;
        for(const auto& id:converted.created) {
            const auto* before=converted.document.find_container(id);
            if(before->feature_kind!=document::FeatureKind::Flat)continue;
            const auto* after=deleted.document().find_container(id);
            check(after,"Deleting the middle Bend removed an independent Flat");
            check(std::ranges::any_of(
                    deleted.calculated_boundaries().back().mesh.
                        triangle_references,
                    [&](const auto& face){return face.owner_id==id;}),
                ("A retained Flat is displayed under another feature identity: "+
                    id+" ("+after->name+")").c_str());
            if(deleted.document().removed_reference_states.contains(id))
                invalid_flat=id;
            ++retained_flats;
        }
        check(retained_flats==4,
            "Middle-Bend deletion did not retain all four Flats");
        check(!invalid_flat.empty()&&
                deleted.document().removed_reference_states.size()==1,
            "Middle-Bend deletion marked more than its directly attached Flat");
        auto edited=deleted.document();
        edited.find_container(invalid_flat)->name+=" edited";
        const auto edit_policy=workspace::feature_definition_calculation_policy(
            deleted.document(),deleted.calculated_boundaries(),invalid_flat);
        const auto edited_calculated=
            workspace::calculate_part_with_resolved_references(
                kernel,edited,&deleted.calculated_boundaries(),edit_policy);
        check(edited_calculated.back().calculation_errors.empty()&&
                edited_calculated.back().body_outputs.at(body)->has_solid(),
            "Opening or confirming a retained Flat Properties edit crashed or lost its solid");
        QTemporaryDir deletion_fixture("build/three-sheet-branches-XXXXXX");
        check(deletion_fixture.isValid(),
            "Cannot isolate three-branch deletion fixture");
        const auto path=std::filesystem::u8path(
            deletion_fixture.path().toStdString())/"deleted-middle-bend.prtz";
        deleted.document().save(path,deleted.calculated_boundaries());
        auto reopened=document::PartDocument::load(path);
        const auto cold=workspace::calculate_part_with_resolved_references(
            kernel,reopened);
        check(cold.back().calculation_errors.empty()&&
                cold.back().body_outputs.at(body)->has_solid(),
            "Middle-Bend deletion failed save, reopen and cold regeneration");
        check(workspace::step_part_document_history(live,document_id,false)&&
                deleted.document().find_container(middle_bend),
            "Middle-Bend deletion Undo did not restore the Bend");
        check(workspace::step_part_document_history(live,document_id,true)&&
                !deleted.document().find_container(middle_bend)&&
                deleted.calculated_boundaries().back().calculation_errors.empty(),
            "Middle-Bend deletion Redo did not retain the remaining sheets");
    }
    for(const int extent:{0,1,2}) {
        // A vertical corner fillet crossed by the two cap fillets has the same
        // topology as the 04 native-solid fixture.  Starting on one side must
        // always grow outwards: the adjacent side is the common branch Flat
        // and remains whole, while both cap faces are split by their inferred
        // continuation Bends.  Reversing that ownership still creates eleven
        // features, so the orientation counts below protect the topology and
        // not merely the feature count.
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body(
            "Outward corner continuation");
        constexpr double height=457.040232070199;
        constexpr double radius=10;
        const std::array<std::array<double,2>,6> points{{
            {{0,0}},{{361.261461397387,0}},
            {{665.975309029948,298.8665239324305}},
            {{565.6859241492795,401.11807068178155}},
            {{302.74695795542806,143.22478672484596}},
            {{0,143.22478672484596}}}};
        auto profile=sketcher::Sketch::create_default();
        for(std::size_t index=0;index<points.size();++index) {
            const auto& first=points[index];
            const auto& second=points[(index+1)%points.size()];
            static_cast<void>(profile.add_segment(first[0],first[1],
                second[0],second[1]));
        }
        auto source=document::PartDocument::create_feature_container(
            profile.id);
        profile.owner_container_id=source.id;
        source.feature.sides[0].length=height;
        double bottom_z=0,top_z=height;
        if(extent==1) {
            source.feature.symmetric=true;
            source.feature.sides[0].length=height/2;
            bottom_z=-height/2;top_z=height/2;
        } else if(extent==2) {
            source.feature.sides[0].length=height*.35;
            source.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
            source.feature.sides[1].length=height*.65;
            bottom_z=-height*.65;top_z=height*.35;
        }
        part.insert_history_entry(document::PartHistoryKind::Feature,
            source.id);
        part.history.push_back(source);
        part.sketches.push_back(profile);
        auto cache=workspace::calculate_part_with_resolved_references(
            kernel,part);
        const auto& source_edges=
            cache.back().body_outputs.at(body)->mesh.edges;
        const auto vertical=std::ranges::find_if(
                source_edges,[&](const auto& edge) {
            return edge.points.size()>=2&&
                std::ranges::all_of(edge.points,[&](const auto point) {
                    return std::abs(point.x-points[1][0])<1e-6&&
                        std::abs(point.y-points[1][1])<1e-6;
                });
        });
        check(vertical!=source_edges.end(),
            "Outward-corner fixture lacks its vertical corner edge");
        auto corner=document::PartDocument::create_fillet_container(
            {vertical->reference});
        corner.edge_treatment.primary_size=radius;
        part.insert_history_entry(document::PartHistoryKind::Feature,
            corner.id);
        part.history.push_back(corner);
        workspace::PartCalculationPolicy policy;
        policy.reject_errors=true;
        cache=workspace::calculate_part_with_resolved_references(
            kernel,part,&cache,policy);

        const auto& rounded_edges=
            cache.back().body_outputs.at(body)->mesh.edges;
        const auto line_distance=[](const auto point,const auto& first,
                const auto& second) {
            const kernel::Vec3 a{first[0],first[1],0};
            const kernel::Vec3 b{second[0],second[1],0};
            const kernel::Vec3 p{point.x,point.y,0};
            const auto delta=kernel::sheet_material::sub(b,a);
            return std::abs(kernel::sheet_material::cross(
                kernel::sheet_material::sub(p,a),delta).z)/
                std::sqrt(kernel::sheet_material::dot(delta,delta));
        };
        const auto cap_route=[&](double z) {
            const kernel::ViewerEdge* first_side=nullptr;
            const kernel::ViewerEdge* arc=nullptr;
            const kernel::ViewerEdge* second_side=nullptr;
            for(const auto& edge:rounded_edges) {
                if(edge.points.size()<2||!std::ranges::all_of(
                        edge.points,[&](const auto point) {
                            return std::abs(point.z-z)<1e-6;
                        }))continue;
                const bool on_first=std::ranges::all_of(
                    edge.points,[&](const auto point) {
                        return line_distance(point,points[0],points[1])<1e-6;
                    });
                const bool on_second=std::ranges::all_of(
                    edge.points,[&](const auto point) {
                        return line_distance(point,points[1],points[2])<1e-6;
                    });
                const bool in_corner=std::ranges::all_of(
                    edge.points,[&](const auto point) {
                        return std::hypot(point.x-points[1][0],
                            point.y-points[1][1])<3*radius;
                    });
                if(on_first)first_side=&edge;
                else if(on_second)second_side=&edge;
                else if(in_corner)arc=&edge;
            }
            check(first_side&&arc&&second_side,
                "Outward-corner fixture lacks a rounded cap route");
            return std::vector<kernel::EdgeReference>{
                first_side->reference,arc->reference,second_side->reference};
        };
        auto bottom_route=cap_route(bottom_z);
        auto top_route=cap_route(top_z);
        auto caps=document::PartDocument::create_fillet_container(
            bottom_route);
        caps.edge_treatment.routes={
            std::move(bottom_route),std::move(top_route)};
        caps.edge_treatment.route_end_faces.resize(2);
        caps.edge_treatment.primary_size=radius;
        part.insert_history_entry(document::PartHistoryKind::Feature,caps.id);
        part.history.push_back(caps);
        cache=workspace::calculate_part_with_resolved_references(
            kernel,part,&cache,policy);
        const auto& faces=
            cache.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[](const auto& face) {
            return face.surface&&face.surface->kind==
                    kernel::SurfaceGeometry::Kind::Plane&&
                std::abs(face.surface->origin.y)<1e-6&&
                std::abs(face.surface->axis.y)>.999999;
        });
        check(seed!=faces.end(),
            "Outward-corner fixture lacks its first side face");
        const auto converted=workspace::prepare_sheet_from_body(
            part,cache,*seed,5,kernel);
        if(converted.created.size()!=11||converted.skipped!=0)
            throw std::runtime_error(
                "Outward corner did not create six Flats and five Bends: created="+
                std::to_string(converted.created.size())+" skipped="+
                std::to_string(converted.skipped));
        const auto check_vertical_span=[&](const document::PartDocument& document) {
            std::size_t vertical_edges{};
            for(const auto& id:converted.created) {
                const auto* feature=document.find_container(id);
                check(feature!=nullptr,"Corner conversion changed a generated feature identity");
                if(feature->feature_kind!=document::FeatureKind::Bend)continue;
                const auto sketch=std::ranges::find(document.sketches,
                    feature->bend.sketch_id,&sketcher::Sketch::id);
                check(sketch!=document.sketches.end(),"Corner Bend lost its profile");
                const auto preview=document::bend_preview(*feature,*sketch,
                    document::sheet_metal_defaults(document));
                for(const auto& edge:preview.edges)
                    if(edge.reference.semantic_key.find("outer-start")!=std::string::npos&&
                            edge.points.size()>=2&&std::abs(edge.points.front().z-edge.points.back().z)>radius) {
                        ++vertical_edges;
                        near(std::min(edge.points.front().z,edge.points.back().z),bottom_z+radius,1e-5);
                        near(std::max(edge.points.front().z,edge.points.back().z),top_z-radius,1e-5);
                    }
            }
            check(vertical_edges==1,"Corner conversion lost its complete vertical Bend span");
        };
        check_vertical_span(converted.document);
        std::size_t cap_flats{},side_flats{};
        std::size_t bends{};
        for(const auto& id:converted.created) {
            const auto* feature=converted.document.find_container(id);
            if(feature->feature_kind==document::FeatureKind::Bend) {
                ++bends;
                continue;
            }
            if(feature->feature_kind!=document::FeatureKind::Flat)continue;
            const auto sketch=std::ranges::find(converted.document.sketches,
                feature->flat.sketch_id,&sketcher::Sketch::id);
            check(sketch!=converted.document.sketches.end(),
                "Outward-corner Flat lost its profile");
            const auto normal=sketch->resolved_normal;
            if(std::abs(normal.z)>.999999)++cap_flats;
            else ++side_flats;
        }
        check(bends==5&&cap_flats==4&&side_flats==2,
            "Corner continuation turned back into the common branch face");
        check(converted.calculated.back().calculation_errors.empty()&&
                converted.calculated.back().body_outputs.at(body)->has_solid(),
            "Outward corner continuation produced no solid sheet");
        auto reopened=document::PartDocument::from_serialized(
            converted.document.serialized());
        const auto cold=workspace::calculate_part_with_resolved_references(
            kernel,reopened);
        check(cold.back().calculation_errors.empty()&&
                cold.back().body_outputs.at(body)->has_solid(),
            "Outward corner continuation failed cold regeneration");
        check_vertical_span(reopened);
        for(const double change:{7.,-7.}) {
            reopened.find_container(source.id)->feature.sides[0].length+=change;
            top_z+=change;
            if(extent==1)bottom_z-=change;
            const auto edited=workspace::calculate_part_with_resolved_references(
                kernel,reopened);
            check(edited.back().calculation_errors.empty(),
                "Split-boundary conversion failed after a source length edit");
            check_vertical_span(reopened);
        }
    }
    {
        // A thick ordinary solid is a valid source. Its opposite-face spacing
        // is not the requested sheet thickness: the selected outer skin and
        // its analytic cylinder define Flat-Bend-Flat, while the requested
        // thickness defines the newly authored sheet.
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Single rounded edge");
        auto box=test::rectangular_feature(part,{100,80,20});
        part.insert_history_entry(document::PartHistoryKind::Feature,box.id);
        part.history.push_back(box);
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto edge=std::ranges::find_if(
            cache.back().body_outputs.at(body)->mesh.edges,[](const auto& value) {
                return value.points.size()>=2&&
                    std::ranges::all_of(value.points,[](auto point) {
                        return std::abs(point.x+50)<1e-6&&
                            std::abs(point.y+40)<1e-6;
                    });
            });
        check(edge!=cache.back().body_outputs.at(body)->mesh.edges.end(),
            "Single-edge solid fixture lacks its rounded edge");
        auto fillet=document::PartDocument::create_fillet_container(
            {edge->reference});
        fillet.edge_treatment.primary_size=4;
        part.insert_history_entry(document::PartHistoryKind::Feature,fillet.id);
        part.history.push_back(fillet);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;
        cache=workspace::calculate_part_with_resolved_references(
            kernel,part,&cache,policy);
        // Use the calculated boundary packet offered to commands.  The
        // per-Body snapshot is sufficient for display, but the command packet
        // owns the complete current face adjacency used by Sheet from Body.
        const auto& mesh=cache.back().mesh;
        const auto face_key=[](const auto& face) {
            return face.owner_id+":"+face.semantic_key;
        };
        std::map<std::string,kernel::FaceReference> available;
        for(const auto& face:mesh.triangle_references)
            available.emplace(face_key(face),face);
        for(const auto& face:mesh.original_references.triangle_references)
            if(available.contains(face_key(face)))available[face_key(face)]=face;
        std::optional<kernel::FaceReference> cylinder,seed;
        for(const auto& candidate:mesh.edges) {
            if(candidate.points.empty()||
                    candidate.edge_treatment_side_references.size()!=2)continue;
            const auto first=available.find(face_key(
                candidate.edge_treatment_side_references[0]));
            const auto second=available.find(face_key(
                candidate.edge_treatment_side_references[1]));
            if(first==available.end()||second==available.end())continue;
            const auto* curved=first->second.surface&&first->second.surface->kind==
                kernel::SurfaceGeometry::Kind::Cylinder?&first->second:
                second->second.surface&&second->second.surface->kind==
                kernel::SurfaceGeometry::Kind::Cylinder?&second->second:nullptr;
            const auto* plane=first->second.surface&&first->second.surface->kind==
                kernel::SurfaceGeometry::Kind::Plane?&first->second:
                second->second.surface&&second->second.surface->kind==
                kernel::SurfaceGeometry::Kind::Plane?&second->second:nullptr;
            if(!curved||!plane)
                continue;
            using namespace kernel::sheet_material;
            auto plane_normal=plane->surface->axis;
            if(plane->surface->reversed)plane_normal=mul(plane_normal,-1);
            const auto at=candidate.points[candidate.points.size()/2];
            const auto radial=sub(at,curved->surface->origin);
            auto cylinder_normal=unit(sub(radial,mul(curved->surface->axis,
                dot(radial,curved->surface->axis))));
            if(curved->surface->reversed)
                cylinder_normal=mul(cylinder_normal,-1);
            if(dot(plane_normal,cylinder_normal)<.999999)continue;
            cylinder=*curved;seed=*plane;break;
        }
        check(cylinder&&seed,
            "Single-edge solid fixture lacks an adjacent planar skin");
        const auto converted=workspace::prepare_sheet_from_body(
            part,cache,*seed,1,kernel);
        check(converted.created.size()==3&&converted.skipped==0,
            "Thick solid skin did not convert to Flat-Bend-Flat");
        const auto bend=std::ranges::find_if(converted.created,[&](const auto& id) {
            return converted.document.find_container(id)->feature_kind==
                document::FeatureKind::Bend;
        });
        check(bend!=converted.created.end(),
            "Thick solid skin conversion created no Bend");
        const auto following_flat=std::next(bend);
        check(following_flat!=converted.created.end()&&
                converted.document.find_container(*following_flat)->feature_kind==
                    document::FeatureKind::Flat,
            "Thick solid skin conversion has no Flat after its Bend");
        const auto following_sketch_id=converted.document.find_container(
            *following_flat)->flat.sketch_id;
        const auto& following_sketch=*std::ranges::find(
            converted.document.sketches,following_sketch_id,&sketcher::Sketch::id);
        std::map<std::string,std::string> endpoint_points;
        for(const auto& dimension:following_sketch.dimensions)
            if(dimension.id==following_sketch.id+":flat-correction:first"||
               dimension.id==following_sketch.id+":flat-correction:last")
                endpoint_points.emplace(dimension.first_point_id,dimension.second_point_id);
        check(endpoint_points.size()==2,
            "Converted Flat outline is not bound to both Bend End vertices");
        const auto joining_segment=std::ranges::find_if(
            following_sketch.segments,[&](const auto& segment) {
                const auto& first_point=endpoint_points.at(
                    following_sketch.id+":flat-attachment:first");
                const auto& last_point=endpoint_points.at(
                    following_sketch.id+":flat-attachment:last");
                return (segment.first_point_id==first_point&&
                        segment.second_point_id==last_point)||
                    (segment.first_point_id==last_point&&
                        segment.second_point_id==first_point);
            });
        check(joining_segment!=following_sketch.segments.end(),
            "Converted Flat endpoints do not move one complete joining edge");
        const auto initial_first=following_sketch.find_point(endpoint_points.at(
            following_sketch.id+":flat-attachment:first"));
        const auto initial_last=following_sketch.find_point(endpoint_points.at(
            following_sketch.id+":flat-attachment:last"));
        const auto first_reference=std::ranges::find(
            following_sketch.external_references,
            following_sketch.id+":flat-attachment:first",
            &sketcher::SketchExternalReference::id);
        const auto last_reference=std::ranges::find(
            following_sketch.external_references,
            following_sketch.id+":flat-attachment:last",
            &sketcher::SketchExternalReference::id);
        check(initial_first&&initial_last&&
                first_reference!=following_sketch.external_references.end()&&
                last_reference!=following_sketch.external_references.end()&&
                first_reference->cached_points.size()==1&&
                last_reference->cached_points.size()==1&&
                std::hypot(initial_first->x-
                        first_reference->cached_points.front()[0],
                    initial_first->y-
                        first_reference->cached_points.front()[1])<1e-7&&
                std::hypot(initial_last->x-
                        last_reference->cached_points.front()[0],
                    initial_last->y-
                        last_reference->cached_points.front()[1])<1e-7&&
                std::abs(initial_last->x-initial_first->x)>1e-6,
            "Converted Flat joining edge does not follow both Bend End vertices");
        const double initial_endpoint_direction=initial_last->x-initial_first->x;
        {
            workspace::Workspace live;
            auto initial=converted.document;initial.body_history.activate(body);
            const auto document_id=initial.document_id;
            live.add_part(initial,converted.calculated);
            auto& session=live.open_part(document_id)->session;
            for(double correction:{1.25,-.5,0.}) {
                const auto before=session.document().serialized();
                const auto feature=*session.document().find_container(*following_flat);
                auto profile=*std::ranges::find(session.document().sketches,
                    following_sketch_id,&sketcher::Sketch::id);
                const auto references=profile.external_references;
                for(const auto suffix:{":first",":last"}) {
                    auto d=*std::ranges::find(profile.dimensions,profile.id+":flat-correction"+suffix,
                        &sketcher::SketchDimension::id);
                    d.value=correction*(std::string_view(suffix)==":first"?1.:-1.);
                    profile.apply_dimension(d);
                }
                check(profile.external_references==references,"Flat correction edited the Bend source");
                check(workspace::commit_flat(live,kernel,document_id,feature,profile),
                    "Converted Flat correction did not commit");
                const auto after=session.document().serialized();
                check(after!=before&&session.calculated_boundaries().back().calculation_errors.empty(),
                    "Converted Flat correction failed material calculation");
                const auto volume=measured_volume(kernel,session.calculated_boundaries().back().body_outputs.at(body));
                auto reopened=document::PartDocument::from_serialized(after);
                const auto cold=workspace::calculate_part_with_resolved_references(kernel,reopened);
                check(cold.back().calculation_errors.empty(),"Corrected Flat failed cold regeneration");
                near(measured_volume(kernel,cold.back().body_outputs.at(body)),volume,.001);
                auto flat_state=reopened;
                auto unbend=document::PartDocument::create_sketch_container();
                unbend.feature_kind=document::FeatureKind::Unbend;unbend.sheet_state.all=true;
                flat_state.insert_history_entry(document::PartHistoryKind::Feature,unbend.id);
                flat_state.history.push_back(unbend);
                const auto flattened=workspace::calculate_part_with_resolved_references(kernel,flat_state,&cold,policy);
                check(flattened.back().calculation_errors.empty(),"Corrected Flat failed Unbend");
                near(measured_volume(kernel,flattened.back().body_outputs.at(body)),volume,.001);
                for(const auto suffix:{":first",":last"}) {
                    const auto& settled=*std::ranges::find(reopened.sketches,profile.id,&sketcher::Sketch::id);
                    const auto d=std::ranges::find(settled.dimensions,profile.id+":flat-correction"+suffix,
                        &sketcher::SketchDimension::id);
                    near(d->value,correction*(std::string_view(suffix)==":first"?1.:-1.));
                }
                check(workspace::step_part_document_history(live,document_id,false)&&session.document().serialized()==before,
                    "Flat correction Undo failed");
                check(workspace::step_part_document_history(live,document_id,true)&&session.document().serialized()==after,
                    "Flat correction Redo failed");
            }
        }
        near(converted.document.find_container(*bend)->bend.radius,
            cylinder->surface->radius-(cylinder->surface->reversed?0:1),.001);
        check(converted.calculated.back().calculation_errors.empty()&&
                converted.calculated.back().body_outputs.at(body)->has_solid(),
            "Thick solid skin conversion produced no solid sheet");
        for(const auto corners:{std::array{1.,0.},std::array{1.,1.},
                std::array{0.,1.},std::array{0.,0.}}) {
            auto cornered=converted.document;
            auto* corner_bend=cornered.find_container(*bend);
            corner_bend->bend.corner=corners;
            const auto cornered_cache=workspace::calculate_part_with_resolved_references(
                kernel,cornered,&converted.calculated,policy);
            const auto cornered_result=cornered_cache.back().body_outputs.at(body).get();
            check(cornered_result.calculation_errors.empty()&&
                    cornered.find_container(*following_flat)->placement.reference_valid,
                "Converted Bend corner closure broke its following Flat");
            const auto shape=kernel::read_calculated_body_shape(cornered_result);
            unsigned solids=0;
            for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
            check(solids==1,
                "Converted Bend corner closure split its following Flat");
            const auto& cornered_sketch=*std::ranges::find(cornered.sketches,
                following_sketch_id,&sketcher::Sketch::id);
            const auto* first_point=cornered_sketch.find_point(endpoint_points.at(
                following_sketch.id+":flat-attachment:first"));
            const auto* last_point=cornered_sketch.find_point(endpoint_points.at(
                following_sketch.id+":flat-attachment:last"));
            check(first_point&&last_point&&
                    (last_point->x-first_point->x)*initial_endpoint_direction>0,
                "Converted Bend corner closure reversed Flat endpoint orientation");
        }
        document::DocumentSession session(
            converted.document,converted.calculated);
        check(!session.body_context_mesh().triangles.empty(),
            "Sheet from Body boundary hid the converted Body context");
        auto reopened=document::PartDocument::from_serialized(
            converted.document.serialized());
        const auto cold=workspace::calculate_part_with_resolved_references(
            kernel,reopened);
        check(cold.back().calculation_errors.empty()&&
                cold.back().body_outputs.at(body)->has_solid(),
            "Thick solid skin conversion failed cold regeneration");
        workspace::Workspace live;
        const auto document_id = reopened.document_id;
        live.add_part(std::move(reopened), cold);
        check(workspace::explode_sheet_from_body(live,kernel,document_id,
                converted.container_id,*bend),
            "Generated Bend branch could not be released before deletion");
        const auto* released_parent=live.open_part(document_id)->session.
            document().find_container(converted.container_id);
        const auto released_branch=workspace::part_history_dependency_closure(
            converted.document,*bend,true);
        check(released_parent&&std::ranges::all_of(
                released_parent->sheet_from_body.child_bindings,
                [&](const auto& binding) {
                    return binding.detached==
                        released_branch.contains(binding.feature_id);
                }),
            "Releasing a generated Bend did not release its dependent children");
        workspace::delete_part_history(live, document_id, kernel, *bend);
        const auto& deleted = live.open_part(document_id)->session;
        check(deleted.document().find_container(converted.container_id) &&
                deleted.document().find_container(converted.created.front()) &&
                !deleted.document().find_container(*bend) &&
                deleted.document().find_container(*following_flat) &&
                deleted.document().removed_reference_states.contains(*following_flat),
            "Deleting a generated Bend did not retain its dependent Flat as invalid");
        QTemporaryDir deletion_fixture("build/sheet-divider-XXXXXX");
        check(deletion_fixture.isValid(), "Cannot isolate Sheet from Body deletion fixture");
        const auto deleted_path = std::filesystem::u8path(deletion_fixture.path().toStdString()) / "deleted-bend.prtz";
        deleted.document().save(deleted_path, deleted.calculated_boundaries());
        const auto loaded = document::PartDocument::load(deleted_path);
        check(!loaded.find_container(*bend) && loaded.find_container(*following_flat) &&
                loaded.removed_reference_states.contains(*following_flat),
            "Native reopening lost the invalid dependent Flat");
        check(workspace::step_part_document_history(live, document_id, false) &&
                deleted.document().find_container(*bend) &&
                !deleted.document().removed_reference_states.contains(*following_flat),
            "Generated Bend deletion Undo did not restore its dependent Flat");
        check(workspace::step_part_document_history(live, document_id, true) &&
                !deleted.document().find_container(*bend) &&
                deleted.document().removed_reference_states.contains(*following_flat),
            "Generated Bend deletion Redo lost the invalid dependent Flat");
        check(workspace::step_part_document_history(live, document_id, false),
            "Cannot restore Bend before deleting its source Flat");
        const auto original_bend = *deleted.document().find_container(*bend);
        const auto original_section = *std::ranges::find(deleted.document().sketches,
            original_bend.bend.sketch_id, &sketcher::Sketch::id);
        const auto check_retained_bend = [&](const auto& document) {
            const auto* feature = document.find_container(*bend);
            check(feature && !feature->placement.reference_valid &&
                    document.removed_reference_states.contains(*bend),
                "Deleting the source Flat did not retain an invalid Bend");
            auto expected = original_bend.placement;
            expected.references.clear();
            expected.reference_valid = false;
            check(feature->placement == expected &&
                    feature->bend.auxiliary_sketches == original_bend.bend.auxiliary_sketches,
                "The invalid Bend lost its last frame or auxiliary Sketches");
            const auto section = std::ranges::find(document.sketches,
                feature->bend.sketch_id, &sketcher::Sketch::id);
            check(section != document.sketches.end() &&
                    section->resolved_origin == original_section.resolved_origin &&
                    section->resolved_x_axis == original_section.resolved_x_axis &&
                    section->resolved_y_axis == original_section.resolved_y_axis &&
                    section->resolved_normal == original_section.resolved_normal &&
                    section->dimensions == original_section.dimensions,
                "The invalid Bend lost its start frame or endpoint dimensions");
        };
        check(workspace::explode_sheet_from_body(live,kernel,document_id,
                converted.container_id,converted.created.front()),
            "Source Flat branch could not be released before independent deletion");
        workspace::delete_part_history(live, document_id, kernel, converted.created.front());
        check_retained_bend(deleted.document());
        const auto bend_path = deleted_path.parent_path() / "missing-bend-source.prtz";
        deleted.document().save(bend_path, deleted.calculated_boundaries());
        auto broken_bend = document::PartDocument::load(bend_path);
        check_retained_bend(broken_bend);
        static_cast<void>(workspace::calculate_part_with_resolved_references(kernel, broken_bend));
        check_retained_bend(broken_bend);
        check(workspace::step_part_document_history(live, document_id, false) &&
                deleted.document().find_container(*bend)->placement == original_bend.placement,
            "Undo did not restore the Bend's valid placement");
        check(workspace::step_part_document_history(live, document_id, true),
            "Source Flat deletion Redo failed");
        check_retained_bend(deleted.document());
    }
    if (include_oblique_corners) {
        // Every rounded edge of a polygonal base is a separate Bend branch.
        // Where two source cylinders meet, their native bends must close with
        // zero gap. The closure calculates the thickness-dependent oblique
        // inner intersection; simply sweeping the full outer edges overlaps.
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Oblique Bend corners");
        auto profile=sketcher::Sketch::create_default();
        constexpr double radius=50;
        std::array<std::array<double,2>,6> points{};
        for(std::size_t i=0;i<points.size();++i) {
            const double angle=2*std::numbers::pi*i/points.size();
            points[i]={radius*std::cos(angle),radius*std::sin(angle)};
        }
        for(std::size_t i=0;i<points.size();++i) {
            const auto& a=points[i];const auto& b=points[(i+1)%points.size()];
            static_cast<void>(profile.add_segment(a[0],a[1],b[0],b[1]));
        }
        auto source=document::PartDocument::create_feature_container(profile.id);
        profile.owner_container_id=source.id;
        source.feature.sides[0].length=40;
        source.feature.sides[0].draft_angle_degrees=20;
        source.feature.sides[1].operation=
            document::FeatureSideOperation::Extrusion;
        source.feature.sides[1].length=40;
        source.feature.sides[1].draft_angle_degrees=20;
        part.insert_history_entry(document::PartHistoryKind::Feature,source.id);
        part.history.push_back(source);part.sketches.push_back(profile);
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        double bottom=INFINITY;
        for(const auto& edge:cache.back().body_outputs.at(body)->mesh.edges)
            for(const auto point:edge.points)bottom=std::min(bottom,point.z);
        std::vector<kernel::EdgeReference> bottom_edges;
        for(const auto& edge:cache.back().body_outputs.at(body)->mesh.edges)
            if(edge.points.size()>=2&&std::ranges::all_of(edge.points,
                    [&](const auto& point){return std::abs(point.z-bottom)<1e-6;}))
                bottom_edges.push_back(edge.reference);
        check(bottom_edges.size()==6,
            "Oblique corner fixture lacks its six base edges");
        auto fillet=document::PartDocument::create_fillet_container(bottom_edges);
        fillet.edge_treatment.routes.clear();
        fillet.edge_treatment.route_end_faces.clear();
        for(const auto& edge:bottom_edges) {
            fillet.edge_treatment.routes.push_back({edge});
            fillet.edge_treatment.route_end_faces.emplace_back();
        }
        fillet.edge_treatment.primary_size=5;
        part.insert_history_entry(document::PartHistoryKind::Feature,fillet.id);
        part.history.push_back(fillet);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;
        cache=workspace::calculate_part_with_resolved_references(
            kernel,part,&cache,policy);
        const auto& faces=cache.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[&](const auto& face) {
            return face.surface&&face.surface->kind==
                    kernel::SurfaceGeometry::Kind::Plane&&
                std::abs(face.surface->origin.z-bottom)<1e-6&&
                std::abs(face.surface->axis.z)>.999999;
        });
        check(seed!=faces.end(),
            "Oblique corner fixture lacks its rounded base face");
        const auto sheet_body=part.body_history.create_body(
            "Converted oblique sheet");
        const auto converted=workspace::prepare_sheet_from_body(
            part,cache,*seed,2,kernel);
        check(converted.created.size()==13&&converted.skipped==0,
            "Oblique polygon skin did not create six Bend branches");
        std::size_t bends=0;
        struct BendEndCurve {
            std::string owner;
            std::string role;
            std::vector<kernel::Vec3> points;
        };
        std::vector<BendEndCurve> end_curves;
        for(const auto& id:converted.created) {
            const auto* feature=converted.document.find_container(id);
            if(feature->feature_kind!=document::FeatureKind::Bend)continue;
            ++bends;
            check(feature->bend.corner==std::array{1.,1.},
                "Converted oblique Bend did not retain zero-gap corner closure");
            const auto sketch=std::ranges::find(
                converted.document.sketches,feature->bend.sketch_id,
                &sketcher::Sketch::id);
            check(sketch!=converted.document.sketches.end(),
                "Converted oblique Bend lost its start Sketch");
            const auto preview=document::bend_preview(*feature,*sketch,
                document::sheet_metal_defaults(converted.document));
            if(std::getenv("ZIMA_CPP_SHEET_CORNER_PROFILE")) {
                const auto extensions=
                    document::bend_profile_extensions(*feature);
                std::cout<<"oblique_bend="<<id<<" extensions="
                    <<extensions[0]<<','<<extensions[1]<<'\n';
            }
            for(const auto& edge:preview.edges)
                for(const auto* role:{"outer-first","outer-last",
                        "inner-first","inner-last"})
                    if(edge.reference.semantic_key.find(role)!=
                            std::string::npos)
                        end_curves.push_back({id,role,edge.points});
        }
        const auto point_distance=[](const auto& a,const auto& b) {
            return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z);
        };
        const auto curve_gap=[&](const auto& a,const auto& b) {
            double result{};
            for(const auto* first:{&a,&b}) {
                const auto* second=first==&a?&b:&a;
                for(const auto& point:*first) {
                    double nearest=INFINITY;
                    for(const auto& other:*second)
                        nearest=std::min(nearest,
                            point_distance(point,other));
                    result=std::max(result,nearest);
                }
            }
            return result;
        };
        for(const auto& curve:end_curves) {
            double nearest=INFINITY;
            for(const auto& other:end_curves)
                if(other.owner!=curve.owner&&
                        other.role.starts_with(
                            curve.role.starts_with("outer")?
                                "outer":"inner"))
                    nearest=std::min(nearest,
                        curve_gap(curve.points,other.points));
            if(curve.role.starts_with("inner"))
                check(nearest<1e-7,
                    "Measured oblique Bend inner endpoints do not close");
            if(std::getenv("ZIMA_CPP_SHEET_CORNER_PROFILE"))
                std::cout<<"oblique_end="<<curve.owner<<':'<<curve.role
                    <<" nearest_gap="<<nearest<<'\n';
        }
        std::size_t attached_flats{},endpoint_bindings{};
        for(const auto& id:converted.created) {
            const auto* feature=converted.document.find_container(id);
            if(!feature||feature->feature_kind!=document::FeatureKind::Flat||
                    !feature->flat.sheet_attachment)continue;
            ++attached_flats;
            const auto sketch=std::ranges::find(converted.document.sketches,
                feature->flat.sketch_id,&sketcher::Sketch::id);
            check(sketch!=converted.document.sketches.end(),
                "Converted oblique Flat lost its profile Sketch");
            check(std::ranges::none_of(sketch->segments,[](const auto& line){
                    return line.construction&&line.visible_in_3d;}),
                "Converted Flat retained a visible construction guide");
            endpoint_bindings+=std::ranges::count_if(sketch->dimensions,
                [&](const auto& dimension) {
                    return dimension.driving&&!dimension.suppressed&&
                        (dimension.id==sketch->id+":flat-correction:first"||
                         dimension.id==sketch->id+":flat-correction:last");
                });
        }
        check(attached_flats==6&&endpoint_bindings==12,
            "Oblique conversion did not bind both Flat endpoints directly");
        check(bends==6&&
                converted.calculated.back().calculation_errors.empty()&&
                converted.calculated.back().body_outputs.at(sheet_body)->has_solid(),
            "Oblique zero-gap Bend corners did not produce one sheet solid");
        auto reopened=document::PartDocument::from_serialized(
            converted.document.serialized());
        const auto cold=workspace::calculate_part_with_resolved_references(
            kernel,reopened);
        check(cold.back().calculation_errors.empty()&&
                cold.back().body_outputs.at(sheet_body)->has_solid(),
            "Oblique zero-gap Bend corners failed cold regeneration");
        for(const auto& removed:{fillet.id,source.id,body}) {
            workspace::Workspace released;
            auto before=converted.document;before.body_history.activate(body);
            const auto document_id=before.document_id;
            released.add_part(before,converted.calculated);
            auto& session=released.open_part(document_id)->session;
            const auto revision=session.revision();
            const double volume=measured_volume(kernel,converted.calculated.back().body_outputs.at(sheet_body));
            workspace::delete_part_history(released,document_id,kernel,removed);
            check(session.revision()==revision+1&&!session.document().find_container(removed)&&
                    !session.document().body_history.find(removed),
                "Source deletion and sheet release did not form one transaction");
            const auto verify_release=[&] {
                const auto* conversion=session.document().find_container(converted.container_id);
                check(conversion&&std::ranges::all_of(conversion->sheet_from_body.child_bindings,
                    [](const auto& binding){return binding.detached;}),"Source deletion did not release the bound sheet");
                near(measured_volume(kernel,session.calculated_boundaries().back().body_outputs.at(sheet_body)),volume,.001);
                auto reopened=document::PartDocument::from_serialized(session.document().serialized());
                auto rebuilt=workspace::calculate_part_with_resolved_references(kernel,reopened);
                near(measured_volume(kernel,rebuilt.back().body_outputs.at(sheet_body)),volume,.001);
            };
            verify_release();
            for(int repeat=0;repeat<2;++repeat) {
                check(workspace::step_part_document_history(released,document_id,false),"Source deletion Undo failed");
                check((session.document().find_container(removed)||session.document().body_history.find(removed))&&std::ranges::none_of(
                    session.document().find_container(converted.container_id)->sheet_from_body.child_bindings,
                    [](const auto& binding){return binding.detached;}),"Undo did not restore source associations");
                check(workspace::step_part_document_history(released,document_id,true),"Source deletion Redo failed");
                verify_release();
            }
        }
        workspace::Workspace deletion_live;
        const auto deletion_document=converted.document.document_id;
        deletion_live.add_part(converted.document,converted.calculated);
        auto deletion_ids=converted.created;
        std::reverse(deletion_ids.begin(),deletion_ids.end());
        if(!converted.container_id.empty())
            deletion_ids.push_back(converted.container_id);
        auto& deletion_session=deletion_live.open_part(
            deletion_document)->session;
        check(workspace::explode_sheet_from_body(deletion_live,kernel,
                deletion_document,converted.container_id,
                converted.created.front()),
            "Oblique generated branch could not be released before batch deletion");
        const auto deletion_revision=deletion_session.revision();
        const auto deletion_started=std::chrono::steady_clock::now();
        workspace::delete_part_history(deletion_live,deletion_document,kernel,
            deletion_ids);
        const auto deletion_ms=std::chrono::duration<double,std::milli>(
            std::chrono::steady_clock::now()-deletion_started).count();
        std::cout<<"Batch sheet-history deletion: "<<deletion_ms<<" ms\n";
        check(deletion_session.revision()==deletion_revision+1&&
                std::ranges::none_of(deletion_ids,[&](const auto& id) {
                    return deletion_session.document().find_container(id)!=nullptr;
                })&&deletion_session.calculated_boundaries().back().
                    calculation_errors.empty()&&
                deletion_session.calculated_boundaries().back().
                    body_outputs.at(body)->has_solid(),
            "Batch deletion did not remove the selected sheet set in one transaction");
        check(deletion_ms<=1000.,
            "Batch deletion of the representative sheet set exceeded one second");
        check(workspace::step_part_document_history(deletion_live,
                    deletion_document,false)&&
                std::ranges::all_of(deletion_ids,[&](const auto& id) {
                    return deletion_session.document().find_container(id)!=nullptr;
                }),
            "Batch sheet deletion Undo did not restore the complete selected set");
        check(workspace::step_part_document_history(deletion_live,
                    deletion_document,true)&&
                std::ranges::none_of(deletion_ids,[&](const auto& id) {
                    return deletion_session.document().find_container(id)!=nullptr;
                }),
            "Batch sheet deletion Redo did not remove the complete selected set");
    }
    {
        // A source profile may carry one real bend radius along its selected
        // skin while its opposite skin remains a sharp two-branch corner.
        // Reconstruct both Flats from that common analytic split and ignore
        // unrelated boundary roundovers instead of following them as Bends.
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Branched solid");
        auto profile=sketcher::Sketch::create_default();
        constexpr double thickness=20;
        const double offset=thickness/std::sqrt(2.);
        const double split=120-thickness*std::sqrt(2.);
        const std::array<std::array<double,2>,6> points{{
            {{0,0}},{{100,0}},{{160,60}},{{160-offset,60+offset}},{{split,20}},{{0,20}}}};
        for(std::size_t i=0;i<points.size();++i) {
            const auto& a=points[i];const auto& b=points[(i+1)%points.size()];
            static_cast<void>(profile.add_segment(a[0],a[1],b[0],b[1]));
        }
        auto source=document::PartDocument::create_extrusion_container(profile.id);
        profile.owner_container_id=source.id;source.extrusion.length_forward=100;
        part.insert_history_entry(document::PartHistoryKind::Feature,source.id);
        part.history.push_back(source);part.sketches.push_back(profile);
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto& source_edges=cache.back().body_outputs.at(body)->mesh.edges;
        const auto bend_edge=std::ranges::find_if(source_edges,[](const auto& edge) {
            if(edge.points.size()<2)return false;
            double low=INFINITY,high=-INFINITY;
            for(const auto point:edge.points) {
                if(std::abs(point.x-100)>1e-5||std::abs(point.y)>1e-5)return false;
                low=std::min(low,point.z);high=std::max(high,point.z);
            }
            return high-low>99;
        });
        check(bend_edge!=source_edges.end(),"Branched solid fixture lacks its bend edge");
        auto fillet=document::PartDocument::create_fillet_container({bend_edge->reference});
        fillet.edge_treatment.primary_size=10;
        part.insert_history_entry(document::PartHistoryKind::Feature,fillet.id);part.history.push_back(fillet);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;
        cache=workspace::calculate_part_with_resolved_references(kernel,part,&cache,policy);
        const auto& faces=cache.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[](const auto& face) {
            return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                std::abs(face.surface->origin.y)<1e-5&&std::abs(face.surface->axis.y)>.999;
        });
        check(seed!=faces.end(),"Branched solid fixture lacks its first skin face");
        const auto before=part.serialized();
        // The source's outer cylinder radius equals the requested material
        // thickness. The native result must preserve the legitimate zero
        // inside radius instead of dropping the Bend and leaving a gap.
        auto converted=workspace::prepare_sheet_from_body(part,cache,*seed,10,kernel);
        check(part.serialized()==before,"Branched source was modified during conversion");
        check(converted.created.size()==3&&converted.skipped==0,
            "Sharp opposite corner did not split into Flat-Bend-Flat");
        check(converted.document.find_container(converted.created[0])->feature_kind==document::FeatureKind::Flat&&
            converted.document.find_container(converted.created[1])->feature_kind==document::FeatureKind::Bend&&
            converted.document.find_container(converted.created[2])->feature_kind==document::FeatureKind::Flat,
            "Branched sheet history is not Flat-Bend-Flat");
        near(converted.document.find_container(converted.created[1])->bend.radius,0,.001);
        const auto output=converted.calculated.back().body_outputs.at(body);
        check(output->calculation_errors.empty()&&output->has_solid(),
            "Branched sheet has a gap between its two Flats");
        auto reopened=document::PartDocument::from_serialized(converted.document.serialized());
        const auto cold=workspace::calculate_part_with_resolved_references(kernel,reopened);
        check(cold.back().calculation_errors.empty()&&cold.back().body_outputs.at(body)->has_solid(),
            "Branched sheet gap appeared after cold regeneration");
        const auto bend_face=std::ranges::find_if(faces,[](const auto& face) {
            return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&
                std::abs(face.surface->radius-10)<1e-5&&std::abs(face.surface->axis.z)>.999;
        });
        check(bend_face!=faces.end(),"Branched solid fixture lacks its cylindrical bend face");
        const auto reverse_seed=std::ranges::find_if(faces,[&](const auto& face) {
            if(!face.surface||face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane||face==*seed)return false;
            return std::ranges::any_of(cache.back().mesh.edges,[&](const auto& edge) {
                return std::ranges::find(edge.edge_treatment_side_references,*bend_face)!=edge.edge_treatment_side_references.end()&&
                    std::ranges::find(edge.edge_treatment_side_references,face)!=edge.edge_treatment_side_references.end();
            });
        });
        check(reverse_seed!=faces.end(),"Branched solid fixture lacks its second skin face");
        const auto reverse=workspace::prepare_sheet_from_body(part,cache,*reverse_seed,10,kernel);
        check(reverse.created.size()==3&&reverse.skipped==0&&
            reverse.calculated.back().body_outputs.at(body)->calculation_errors.empty(),
            "Reverse branch selection did not produce the same gap-free sheet history");
    }
    {
        // A rounded rectangular tube is a closed alternating plane/cylinder
        // skin. An arbitrary missing Bend is not a manufacturing seam: require
        // an explicit RIP instead of silently dropping a returning branch.
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Closed skin");
        auto profile=sketcher::Sketch::create_default();
        const auto rounded_loop=[&](double x,double y,double radius) {
            const double cx=x-radius,cy=y-radius;
            static_cast<void>(profile.add_segment(-cx,-y,cx,-y));
            static_cast<void>(profile.add_arc(cx,-cy,cx,-y,x,-cy));
            static_cast<void>(profile.add_segment(x,-cy,x,cy));
            static_cast<void>(profile.add_arc(cx,cy,x,cy,cx,y));
            static_cast<void>(profile.add_segment(cx,y,-cx,y));
            static_cast<void>(profile.add_arc(-cx,cy,-cx,y,-x,cy));
            static_cast<void>(profile.add_segment(-x,cy,-x,-cy));
            static_cast<void>(profile.add_arc(-cx,-cy,-x,-cy,-cx,-y));
        };
        rounded_loop(50,40,10);rounded_loop(48,38,8);
        auto feature=document::PartDocument::create_extrusion_container(profile.id);
        profile.owner_container_id=feature.id;feature.extrusion.length_forward=20;
        part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        part.history.push_back(feature);part.sketches.push_back(profile);
        const auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto& faces=cache.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[](const auto& face) {
            return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                std::abs(face.surface->axis.z)<1e-7&&face.surface->origin.x>49;
        });
        check(seed!=faces.end(),"Closed sheet fixture has no outer planar seed");
        const auto started=std::chrono::steady_clock::now();
        const auto before=part.serialized();bool rejected=false;
        try { static_cast<void>(workspace::prepare_sheet_from_body(part,cache,*seed,2,kernel)); }
        catch(const std::invalid_argument& error) {
            rejected=std::string_view(error.what())=="Closed sheet branches require an explicit RIP Sketch.";
        }
        check(std::chrono::steady_clock::now()-started<std::chrono::seconds(10),
            "Closed sheet traversal did not terminate promptly");
        check(rejected&&part.serialized()==before,"Closed sheet silently discarded a Bend or modified its source");
        static_cast<void>(body);
    }
    for(const auto direction:{document::ExtrusionDirection::Forward,
            document::ExtrusionDirection::Reverse,document::ExtrusionDirection::Symmetric}) {
        const bool placed=direction!=document::ExtrusionDirection::Forward;
        auto part=document::PartDocument::create_default();const auto source=part.body_history.create_body("Source");
        auto feature=document::PartDocument::create_sketch_container();feature.feature_kind=document::FeatureKind::Flat;
        auto profile=sketcher::Sketch::create_default();profile.owner_container_id=feature.id;feature.flat.sketch_id=profile.id;
        feature.flat.thickness_override=true;feature.flat.thickness=3;feature.flat.direction=direction;
        static_cast<void>(profile.add_segment(0,0,100,0));static_cast<void>(profile.add_segment(100,0,100,80));
        static_cast<void>(profile.add_segment(100,80,0,80));static_cast<void>(profile.add_segment(0,80,0,0));
        for(double y:{20.,50.}) {
            static_cast<void>(profile.add_segment(20,y-5,40,y-5));
            static_cast<void>(profile.add_arc(40,y,40,y-5,40,y+5));
            static_cast<void>(profile.add_segment(40,y+5,20,y+5));
            static_cast<void>(profile.add_arc(20,y,20,y+5,20,y-5));
        }
        static_cast<void>(profile.add_circle(70,40,6));
        part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);part.history.push_back(feature);part.sketches.push_back(profile);
        if(placed) {
            auto body=*part.body_history.find(source);body.scope.placement.x=17;body.scope.placement.y=-23;
            body.scope.placement.rotation_x=body.scope.placement.absolute_rotation_x=27;
            body.scope.placement.rotation_y=body.scope.placement.absolute_rotation_y=-19;
            body.scope.placement.rotation_z=body.scope.placement.absolute_rotation_z=41;part.body_history.update_body(body);
        }
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const double expected=(8000-2*(200+25*std::numbers::pi)-36*std::numbers::pi)*3;
        near(measured_volume(kernel,cache.back().body_outputs.at(source)),expected,.001);
        if(direction==document::ExtrusionDirection::Forward) {
            auto flat_body=cache.back().body_outputs.at(source).get();
            flat_body.mesh.axes.push_back({{50,20,0},{1,0,0},100,{"fixture","sheet-bend-line:from:slot",{}},""});
            const auto clipped=kernel::sheet_flat_contour(flat_body,3,.05);
            check(clipped.bend_axes.size()==2,"Bend axis did not split at the stadium slot");
            double length=0;for(const auto& axis:clipped.bend_axes)length+=std::hypot(axis[1].x-axis[0].x,axis[1].y-axis[0].y);
            near(length,70,1e-5); // 100 mm width minus the 30 mm slot at its centre.
        }
        check(document::profile_status(part.sketches.front())==document::ProfileStatus::Closed,"Slot profile is not editable as a closed profile");
        check(!document::flat_preview(part.history.front(),part.sketches.front(),document::sheet_metal_defaults(part)).edges.empty(),"Multi-slot Flat lacks an edit preview");
        const auto stable_seed=std::ranges::find_if(cache.back().mesh.original_references.triangle_references,[](const auto& face) {
            return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                face.sheet_role==kernel::SheetFaceRole::SideA;
        });
        check(stable_seed!=cache.back().mesh.original_references.triangle_references.end(),"Flat fixture has no stable Side A seed");
        const auto seed=*stable_seed;
        near(workspace::suggest_sheet_thickness(cache.back().mesh,seed),3);
        if(direction==document::ExtrusionDirection::Forward) {
            // OCCT's native STEP writer cannot access the packaged-process
            // redirection used by QTemporaryDir's system default on Windows.
            // Keep this disposable fixture under the repository build tree.
            QTemporaryDir directory(QStringLiteral("build/sheet-exchange-XXXXXX"));check(directory.isValid(),"Cannot create STEP fixture directory");
            const auto path=std::filesystem::u8path(directory.path().toStdString())/"source.step";
            kernel.export_step(std::vector<kernel::PlacedBody>{{cache.back().body_outputs.at(source).get(),{},{}}},path.string());
            auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},path);
            const auto& references=imported.calculated.back().mesh.original_references.triangle_references;
            const auto face=std::ranges::max_element(references,{},[](const auto& f){return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Plane?f.measured_area.value_or(0):0;});
            check(face!=references.end(),"Imported STEP lacks a planar seed");
            auto converted=workspace::prepare_sheet_from_body(imported.document,imported.calculated,*face,2,kernel);
            const auto body=converted.document.body_history.active_body_id();
            near(measured_volume(kernel,converted.calculated.back().body_outputs.at(body)),expected*2/3,.001);
            converted.document.erase_history_object(imported.document.history.front().id);
            auto reopened=document::PartDocument::from_serialized(converted.document.serialized());
            const auto cold=workspace::calculate_part_with_resolved_references(kernel,reopened);
            near(measured_volume(kernel,cold.back().body_outputs.at(body)),expected*2/3,.001);
        }
        {
            const auto original=part.serialized();
            auto same=workspace::prepare_sheet_from_body(part,cache,seed,2,kernel);
            check(part.serialized()==original,"Same-Body conversion changed its input");
            const auto* boundary=same.document.find_container(same.container_id);
            check(boundary&&boundary->feature_kind==
                    document::FeatureKind::SheetFromBody&&
                    boundary->sheet_from_body.generated_features==same.created&&
                    boundary->sheet_from_body.child_bindings.size()==
                        same.created.size()&&
                    boundary->sheet_from_body.child_bindings.front().root&&
                    boundary->sheet_from_body.child_bindings.front().
                        feature_id==same.created.front()&&
                    boundary->sheet_from_body.child_bindings.front().
                        faces.size()>=2&&
                    boundary->sheet_from_body.replaces_body&&
                    boundary->sheet_from_body.source_body_id==source,
                "Same-Body conversion did not persist its history boundary");
            const auto operations = same.document.kernel_operations();
            const auto divider = std::ranges::find(operations, same.container_id,
                &kernel::HistoryOperation::owner_id);
            check(same.created.size() == 1 && divider != operations.end() &&
                    divider->replaces_body && std::next(divider) != operations.end() &&
                    !std::next(divider)->replaces_body,
                "The divider must replace material independently of the first Flat");
            near(measured_volume(kernel,same.calculated.back().body_outputs.at(source)),expected*2/3,.001);
            same.document.history.front().flat.thickness=7;
            same.calculated=workspace::calculate_part_with_resolved_references(kernel,same.document);
            near(measured_volume(kernel,same.calculated.back().body_outputs.at(source)),expected*2/3,.001);
            auto reopened=document::PartDocument::from_serialized(same.document.serialized());
            const auto* current_boundary=same.document.find_container(
                same.container_id);
            const auto* reopened_boundary=reopened.find_container(
                same.container_id);
            check(current_boundary&&reopened_boundary&&
                    reopened_boundary->sheet_from_body.child_bindings==
                        current_boundary->sheet_from_body.child_bindings,
                "Native round trip changed Sheet from Body source bindings");
            auto cold=workspace::calculate_part_with_resolved_references(kernel,reopened);
            near(measured_volume(kernel,cold.back().body_outputs.at(source)),expected*2/3,.001);
            if(direction==document::ExtrusionDirection::Forward) {
                auto linked=same;
                const auto generated_ids=linked.created;
                std::vector<std::string> generated_sketch_ids;
                for(const auto& id:generated_ids) {
                    const auto* child=linked.document.find_container(id);
                    generated_sketch_ids.push_back(
                        child->feature_kind==document::FeatureKind::Flat?
                            child->flat.sketch_id:child->bend.sketch_id);
                }
                const auto source_profile=std::ranges::find(
                    linked.document.sketches,feature.id,
                    &sketcher::Sketch::owner_container_id);
                check(source_profile!=linked.document.sketches.end(),
                    "Associative source Flat lost its owned Sketch");
                for(auto& point:source_profile->points)
                    if(std::abs(point.x-100)<1e-9)point.x=120;
                linked.calculated=
                    workspace::calculate_part_with_resolved_references(
                        kernel,linked.document,&linked.calculated);
                const double first_edit_volume=expected*2/3+20*80*2;
                near(measured_volume(kernel,linked.calculated.back().
                    body_outputs.at(source)),first_edit_volume,.001);
                const auto* linked_parent=linked.document.find_container(
                    linked.container_id);
                check(linked_parent&&
                        linked_parent->sheet_from_body.generated_features==
                            generated_ids&&
                        std::ranges::all_of(linked_parent->sheet_from_body.
                            child_bindings,[](const auto& binding) {
                                return binding.references_valid;
                            }),
                    "Source dimension edit lost Sheet from Body identities or bindings");
                for(std::size_t index=0;index<generated_ids.size();++index) {
                    const auto* child=linked.document.find_container(
                        generated_ids[index]);
                    check(child&&
                            (child->feature_kind==document::FeatureKind::Flat?
                                child->flat.sketch_id:child->bend.sketch_id)==
                                    generated_sketch_ids[index],
                        "Source dimension edit changed a generated Sketch identity");
                }

                auto second_edit=linked.document;
                const auto second_profile=std::ranges::find(
                    second_edit.sketches,feature.id,
                    &sketcher::Sketch::owner_container_id);
                for(auto& point:second_profile->points)
                    if(std::abs(point.x-120)<1e-9)point.x=135;
                auto second_calculated=
                    workspace::calculate_part_with_resolved_references(
                        kernel,second_edit,&linked.calculated);
                const double second_edit_volume=expected*2/3+35*80*2;
                near(measured_volume(kernel,second_calculated.back().
                    body_outputs.at(source)),second_edit_volume,.001);
                const auto settled_definition=second_edit.serialized();
                const auto settled_fingerprint=second_calculated.back().
                    source_fingerprint;
                auto repeated=
                    workspace::calculate_part_with_resolved_references(
                        kernel,second_edit,&second_calculated);
                check(second_edit.serialized()==settled_definition&&
                        repeated.back().source_fingerprint==
                            settled_fingerprint,
                    "Unchanged associative regeneration rewrote the document");

                workspace::Workspace association_live;
                const auto association_id=same.document.document_id;
                association_live.add_part(same.document,same.calculated);
                workspace::commit_part_document(association_live,
                    association_id,linked.document,linked.calculated);
                workspace::commit_part_document(association_live,
                    association_id,second_edit,second_calculated);
                auto& association_session=association_live.open_part(
                    association_id)->session;
                check(workspace::step_part_document_history(
                            association_live,association_id,false),
                    "First associative source edit Undo failed");
                near(measured_volume(kernel,association_session.
                    calculated_boundaries().back().body_outputs.at(source)),
                    first_edit_volume,.001);
                check(workspace::step_part_document_history(
                            association_live,association_id,false),
                    "Second associative source edit Undo failed");
                near(measured_volume(kernel,association_session.
                    calculated_boundaries().back().body_outputs.at(source)),
                    expected*2/3,.001);
                check(workspace::step_part_document_history(
                            association_live,association_id,true)&&
                        workspace::step_part_document_history(
                            association_live,association_id,true),
                    "Associative source edit Redo failed");
                near(measured_volume(kernel,association_session.
                    calculated_boundaries().back().body_outputs.at(source)),
                    second_edit_volume,.001);

                auto linked_reopened=document::PartDocument::from_serialized(
                    second_edit.serialized(second_calculated));
                const auto linked_cold=
                    workspace::calculate_part_with_resolved_references(
                        kernel,linked_reopened);
                near(measured_volume(kernel,linked_cold.back().
                    body_outputs.at(source)),second_edit_volume,.001);
                const auto* cold_parent=linked_reopened.find_container(
                    linked.container_id);
                check(cold_parent&&cold_parent->sheet_from_body.
                        generated_features==generated_ids,
                    "Cold reopen changed associative child identities");

                auto broken=second_edit;
                broken.erase_history_object(feature.id);
                const auto broken_calculated=
                    workspace::calculate_part_with_resolved_references(
                        kernel,broken,&second_calculated);
                near(measured_volume(kernel,broken_calculated.back().
                    body_outputs.at(source)),second_edit_volume,.001);
                const auto* broken_parent=broken.find_container(
                    linked.container_id);
                check(broken_parent&&std::ranges::all_of(
                        broken_parent->sheet_from_body.child_bindings,
                        [](const auto& binding) {
                            return !binding.references_valid;
                        }),
                    "Missing source did not retain and mark last-valid generated sheets");
            }
            {
                workspace::Workspace cascade;
                const auto cascade_id=same.document.document_id;
                cascade.add_part(same.document,same.calculated);
                const auto plan=workspace::plan_history_deletion(
                    same.document,same.container_id);
                check(plan.removed.contains(same.container_id)&&
                        std::ranges::all_of(same.created,[&](const auto& id) {
                            return plan.removed.contains(id);
                        }),
                    "Sheet from Body deletion plan did not include its bound children");
                workspace::delete_part_history(cascade,cascade_id,kernel,
                    same.container_id);
                auto& cascade_session=cascade.open_part(cascade_id)->session;
                check(!cascade_session.document().find_container(
                            same.container_id)&&
                        std::ranges::none_of(same.created,[&](const auto& id) {
                            return cascade_session.document().find_container(id);
                        }),
                    "Deleting Sheet from Body retained a bound generated child");
                check(workspace::step_part_document_history(cascade,
                            cascade_id,false)&&
                        cascade_session.document().find_container(
                            same.container_id)&&
                        std::ranges::all_of(same.created,[&](const auto& id) {
                            return cascade_session.document().find_container(id);
                        }),
                    "Sheet from Body cascade deletion Undo did not restore the group");
                check(workspace::step_part_document_history(cascade,
                            cascade_id,true)&&
                        !cascade_session.document().find_container(
                            same.container_id)&&
                        std::ranges::none_of(same.created,[&](const auto& id) {
                            return cascade_session.document().find_container(id);
                        }),
                    "Sheet from Body cascade deletion Redo retained a child");
            }
            workspace::Workspace live;const auto document_id=reopened.document_id;
            live.add_part(std::move(reopened),std::move(cold));
            auto* session=&live.open_part(document_id)->session;
            check(workspace::explode_sheet_from_body(live,kernel,document_id,
                    same.container_id,same.created.front()),
                "Generated root Flat could not be released before deletion");
            workspace::delete_part_history(live, document_id, kernel, same.created.front());
            check(session->document().find_container(same.container_id) &&
                    !session->document().find_container(same.created.front()) &&
                    !session->calculated_boundaries().back().has_solid() &&
                    session->calculated_boundaries().back().mesh.triangles.empty(),
                "Deleting the first Flat must leave an active divider and empty material");
            check(workspace::step_part_document_history(live, document_id, false) &&
                    session->document().find_container(same.created.front()),
                "Undo did not restore the independent Flat");
            workspace::delete_part_history(live,document_id,kernel,
                same.container_id);
            check(session->document().find_container(same.created.front())&&
                    !session->document().removed_reference_states.contains(
                        same.created.front())&&
                    session->calculated_boundaries().back().
                        calculation_errors.empty(),
                "Deleting the divider invalidated its independent Flat");
            near(measured_volume(kernel,session->calculated_boundaries().back().
                body_outputs.at(source)),expected*(7+2)/3,.001);
            // Removing the divider exposes the original 7 mm sheet and the
            // detached 2 mm sheet. Their containment must not consume either
            // independent root's material or turn them into a single solid.
            const auto detached_shape=kernel::read_calculated_body_shape(
                session->calculated_boundaries().back().body_outputs.at(source).get());
            std::size_t detached_solids=0;
            for(TopExp_Explorer it(detached_shape,TopAbs_SOLID);it.More();it.Next())++detached_solids;
            check(detached_solids==2,"Deleting the divider fused independent contained sheets");
            check(workspace::step_part_document_history(live,document_id,false)&&
                    session->document().find_container(same.container_id),
                "Sheet from Body deletion Undo did not restore the divider");
            near(measured_volume(kernel,session->calculated_boundaries().back().
                body_outputs.at(source)),expected*2/3,.001);
            check(workspace::step_part_document_history(live,document_id,true)&&
                    !session->document().find_container(same.container_id),
                "Sheet from Body deletion Redo retained the divider");
            for(const auto& created:same.created)
                workspace::delete_part_history(live,document_id,kernel,created);
            const auto& restored_output=session->calculated_boundaries().back().
                body_outputs.at(source)->mesh;
            check(!restored_output.triangle_references.empty()&&
                    std::ranges::all_of(
                        restored_output.triangle_references,
                        [](const auto& face){return face.valid();}),
                "Deleting generated sheets retained ownerless current faces");
            const auto& restored_faces=session->calculated_boundaries().back().
                mesh.original_references.triangle_references;
            const auto restored_seed=std::ranges::find_if(
                restored_faces,[&](const auto& face) {
                    return face.owner_id==feature.id&&face.surface&&
                        face.surface->kind==
                            kernel::SurfaceGeometry::Kind::Plane&&
                        face.sheet_role==kernel::SheetFaceRole::SideA;
                });
            check(restored_seed!=restored_faces.end(),
                "Deleting Sheet from Body and every generated sheet lost the original source face");
            const auto reconverted=workspace::prepare_sheet_from_body(
                session->document(),session->calculated_boundaries(),
                *restored_seed,2,kernel);
            check(!reconverted.created.empty()&&
                    reconverted.document.find_container(
                        reconverted.container_id),
                "Sheet from Body cannot run again after its divider and generated sheets were deleted");
        }
        if(direction==document::ExtrusionDirection::Forward) {
            auto inherited=part;
            document::set_sheet_metal_defaults(inherited,{2.5,.5});
            auto follows=workspace::prepare_sheet_from_body(
                inherited,cache,seed,99,kernel,false);
            const auto* boundary=follows.document.find_container(
                follows.container_id);
            check(boundary&&!boundary->sheet_from_body.thickness_override&&
                    std::abs(boundary->sheet_from_body.thickness-2.5)<1e-12,
                "Sheet from Body did not use the Part sheet thickness");
            check(std::ranges::all_of(follows.created,[&](const auto& id) {
                    const auto* feature=follows.document.find_container(id);
                    return feature&&feature->feature_kind==
                            document::FeatureKind::Flat&&
                        !feature->flat.thickness_override;
                }),"Generated sheet features did not inherit Part thickness");
            near(measured_volume(kernel,
                follows.calculated.back().body_outputs.at(source)),
                expected*2.5/3,.001);
            document::set_sheet_metal_defaults(follows.document,{4.,.5});
            follows.calculated=workspace::calculate_part_with_resolved_references(
                kernel,follows.document,&follows.calculated);
            near(measured_volume(kernel,
                follows.calculated.back().body_outputs.at(source)),
                expected*4/3,.001);
        }
        const auto target=part.body_history.create_body("Sheet");
        if(placed) {
            auto body=*part.body_history.find(target);body.scope.placement.x=-30;body.scope.placement.z=17;
            body.scope.placement.rotation_x=body.scope.placement.absolute_rotation_x=-31;
            body.scope.placement.rotation_z=body.scope.placement.absolute_rotation_z=13;part.body_history.update_body(body);
        }
        const auto before=part.serialized();
        auto wrong_order=part;wrong_order.body_history.move_body(target,0);
        bool order_rejected=false;try{static_cast<void>(workspace::prepare_sheet_from_body(wrong_order,cache,seed,3,kernel));}catch(const std::invalid_argument&){order_rejected=true;}
        check(order_rejected,"Conversion accepted a source after its destination");
        auto converted=workspace::prepare_sheet_from_body(part,cache,seed,3,kernel);
        check(part.serialized()==before,"Conversion mutated its input");
        check(converted.created.size()==1&&converted.skipped==0,"Planar conversion created unexpected features");
        const auto* retained_source=converted.document.body_history.find(source);
        const auto* cross_boundary=converted.document.find_container(
            converted.container_id);
        check(cross_boundary&&
                cross_boundary->feature_kind==
                    document::FeatureKind::SheetFromBody&&
                !cross_boundary->sheet_from_body.replaces_body&&
                cross_boundary->sheet_from_body.source_body_id==source&&
                cross_boundary->sheet_from_body.generated_features==
                    converted.created&&
                cross_boundary->sheet_from_body.child_bindings.size()==1&&
                retained_source&&
                retained_source->visible&&!retained_source->suppressed&&
                std::ranges::find(converted.document.body_history.find(
                    target)->dependencies,source)!=
                    converted.document.body_history.find(target)->
                        dependencies.end(),
            "Cross-Body conversion did not retain its associative boundary and source Body");
        const auto& sketch=converted.document.sketches.back();
        check(sketch.bsplines.empty()&&sketch.arcs.size()>=4,"Native slots were replaced with splines");
        check(converted.document.history.back().placement.references.empty()&&sketch.external_references.empty(),"Root sheet retained source references");
        near(measured_volume(kernel,converted.calculated.back().body_outputs.at(target)),expected,.001);
        near(measured_volume(kernel,converted.calculated.back()),expected*2,.001);
        const auto& source_mesh=cache.back().body_outputs.at(source)->mesh;
        const auto& converted_mesh=converted.calculated.back().body_outputs.at(target)->mesh;
        for(const auto& point:source_mesh.points) {
            double error=INFINITY;for(const auto& other:converted_mesh.points)
                error=std::min(error,std::hypot(point.position.x-other.position.x,point.position.y-other.position.y,point.position.z-other.position.z));
            near(error,0,.001);
        }
        auto exported=workspace::prepare_sheet_dxf(converted.document,converted.calculated,kernel);
        check(exported.contour.bsplines.empty(),"Circular DXF contour became splines");
        check(exported.contour.arcs.size()>=4,"DXF lost the slot arcs");near(exported.volume,expected,.001);
        const auto serialized=converted.document.serialized();
        auto reopened=document::PartDocument::from_serialized(serialized);
        const auto recalculated=workspace::calculate_part_with_resolved_references(kernel,reopened);
        near(measured_volume(kernel,recalculated.back().body_outputs.at(target)),expected,.001);
        near(measured_volume(kernel,recalculated.back()),expected*2,.001);
        workspace::Workspace conversion_live;
        const auto conversion_document_id=reopened.document_id;
        conversion_live.add_part(reopened,recalculated);
        check(workspace::explode_sheet_from_body(conversion_live,kernel,
                conversion_document_id,converted.container_id,
                converted.created.front()),
            "Cross-Body root Flat could not be released before deletion");
        workspace::delete_part_history(conversion_live,
            conversion_document_id,kernel,converted.created.front());
        auto& conversion_session=conversion_live.open_part(
            conversion_document_id)->session;
        const auto* unchanged_source=conversion_session.document().
            body_history.find(source);
        check(unchanged_source&&unchanged_source->visible&&
                !unchanged_source->suppressed&&
                !conversion_session.document().find_container(
                    converted.created.front()),
            "Deleting the cross-Body Flat changed its independent source Body");
        near(measured_volume(kernel,
            conversion_session.calculated_boundaries().back()),expected,.001);
        check(workspace::step_part_document_history(conversion_live,
                    conversion_document_id,false)&&
                conversion_session.document().find_container(
                    converted.created.front())&&
                conversion_session.document().body_history.find(source)->visible,
            "Cross-Body Flat deletion Undo did not restore both Bodies");
        near(measured_volume(kernel,
            conversion_session.calculated_boundaries().back()),expected*2,.001);
        check(workspace::set_part_history_suppressed(conversion_live,
                    conversion_document_id,kernel,converted.created.front(),true)&&
                conversion_session.document().body_history.find(source)->visible&&
                !conversion_session.document().body_history.find(source)->suppressed,
            "Suppressing the cross-Body Flat changed its independent source Body");
        near(measured_volume(kernel,
            conversion_session.calculated_boundaries().back()),expected,.001);
        check(workspace::set_part_history_suppressed(conversion_live,
                    conversion_document_id,kernel,converted.created.front(),false)&&
                conversion_session.document().body_history.find(source)->visible&&
                !conversion_session.document().body_history.find(source)->suppressed,
            "Restoring the cross-Body Flat changed its independent source Body");
        near(measured_volume(kernel,
            conversion_session.calculated_boundaries().back()),expected*2,.001);
        auto body_deleted=conversion_session.document();
        body_deleted.erase_history_object(target);
        const auto* body_delete_source=body_deleted.body_history.find(source);
        check(body_delete_source&&body_delete_source->visible&&
                !body_delete_source->suppressed&&
                !body_deleted.body_history.find(target),
            "Deleting the cross-Body target changed its independent source Body");
        const auto body_delete_calculated=
            workspace::calculate_part_with_resolved_references(kernel,body_deleted);
        near(measured_volume(kernel,body_delete_calculated.back()),expected,.001);
        bool rejected=false;try{static_cast<void>(workspace::prepare_sheet_from_body(reopened,recalculated,seed,3,kernel));}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Conversion accepted a non-empty target Body");
    }
    {
        // Imported manufacturing geometry may be thicker than the newly
        // authored sheet.  Recognition uses the measured STEP thickness,
        // while the generated Flat/Bend sequence uses the requested one.
        // The material-side cylinder must still reach both original axial
        // end edges; otherwise a 3 mm STEP reconstructed as 1 mm finishes
        // short of the supplier geometry.
        auto source_part=document::PartDocument::create_default();
        const auto source_body=source_part.body_history.create_body(
            "Three millimetre imported sheet");
        document::set_sheet_metal_defaults(source_part,
            {3.,0.318309886184});
        auto flat=document::PartDocument::create_sketch_container();
        flat.feature_kind=document::FeatureKind::Flat;
        flat.flat.thickness_override=true;
        flat.flat.thickness=3;
        flat.flat.direction=document::ExtrusionDirection::Reverse;
        auto profile=sketcher::Sketch::create_default();
        profile.owner_container_id=flat.id;
        flat.flat.sketch_id=profile.id;
        static_cast<void>(profile.add_rectangle(0,0,80,50));
        source_part.insert_history_entry(
            document::PartHistoryKind::Feature,flat.id);
        source_part.history.push_back(flat);
        source_part.sketches.push_back(profile);
        auto source_cache=workspace::calculate_part_with_resolved_references(
            kernel,source_part);
        const auto joining_edge=std::ranges::find_if(
            source_cache.back().mesh.original_references.edges,
            [](const auto& edge) {
                return kernel::sheet_edge_role(edge)==
                        kernel::SheetEdgeRole::Boundary&&
                    edge.points.size()>=2&&
                    std::ranges::all_of(edge.points,[](auto point) {
                        return std::abs(point.y-50)<1e-6&&
                            std::abs(point.z)<1e-6;
                    });
            });
        check(joining_edge!=source_cache.back().mesh.
                original_references.edges.end(),
            "Three millimetre STEP fixture lacks its Bend edge");
        auto bend=document::PartDocument::create_sketch_container();
        bend.feature_kind=document::FeatureKind::Bend;
        bend.bend.sheet_attachment=true;
        bend.bend.thickness_override=true;
        bend.bend.thickness=3;
        bend.bend.radius=6;
        bend.bend.angle_degrees=90;
        auto section=sketcher::Sketch::create_default();
        section.owner_container_id=bend.id;
        bend.bend.sketch_id=section.id;
        document::initialize_bend_start_profile(section,80);
        bend.placement.references=
            document::bend_sheet_references(*joining_edge);
        source_part.insert_history_entry(
            document::PartHistoryKind::Feature,bend.id);
        source_part.history.push_back(bend);
        source_part.sketches.push_back(section);
        source_cache=workspace::calculate_part_with_resolved_references(
            kernel,source_part,&source_cache);
        auto wall=document::PartDocument::create_sketch_container();
        wall.feature_kind=document::FeatureKind::Flat;
        wall.flat.sheet_attachment=true;
        wall.flat.thickness_override=true;
        wall.flat.thickness=3;
        wall.flat.direction=document::ExtrusionDirection::Reverse;
        auto wall_profile=sketcher::Sketch::create_default();
        wall_profile.owner_container_id=wall.id;
        wall.flat.sketch_id=wall_profile.id;
        bool attached{};
        for(const auto& candidate:
                source_cache.back().mesh.original_references.edges) {
            if(candidate.reference.owner_id!=bend.id)continue;
            if(std::ranges::none_of(
                    candidate.edge_treatment_side_references,
                    [](const auto& face) {
                        return face.semantic_key.starts_with(
                            "sweep:cap:end:");
                    }))
                continue;
            try {
                wall.placement.references=
                    document::flat_sheet_references(candidate);
            } catch(const std::invalid_argument&) {continue;}
            const auto first=candidate.points.front();
            const auto last=candidate.points.back();
            const double width=std::hypot(first.x-last.x,
                first.y-last.y,first.z-last.z);
            static_cast<void>(wall_profile.add_rectangle(0,0,width,30));
            attached=true;
            break;
        }
        check(attached,
            "Three millimetre STEP fixture lacks its continuation edge");
        source_part.insert_history_entry(
            document::PartHistoryKind::Feature,wall.id);
        source_part.history.push_back(wall);
        source_part.sketches.push_back(wall_profile);
        source_cache=workspace::calculate_part_with_resolved_references(
            kernel,source_part,&source_cache);
        check(source_cache.back().calculation_errors.empty()&&
                source_cache.back().body_outputs.at(source_body)->has_solid(),
            "Three millimetre STEP fixture produced no source sheet");

        QTemporaryDir directory(
            QStringLiteral("build/sheet-thickness-step-XXXXXX"));
        check(directory.isValid(),
            "Cannot isolate different-thickness STEP fixture");
        const auto step_path=std::filesystem::u8path(
            directory.path().toStdString())/"three-millimetre-sheet.step";
        kernel.export_step(std::vector<kernel::PlacedBody>{{
                source_cache.back().body_outputs.at(source_body).get(),{},{}}},
            step_path.string());
        auto imported=interchange::import_step_part(
            document::PartDocument::create_default(),{},step_path);
        const auto& imported_faces=imported.calculated.back().mesh.
            original_references.triangle_references;
        const auto seed=std::ranges::max_element(imported_faces,{},
            [](const auto& face) {
                return face.surface&&face.surface->kind==
                        kernel::SurfaceGeometry::Kind::Plane?
                    face.measured_area.value_or(0):0;
            });
        check(seed!=imported_faces.end()&&seed->surface&&
                seed->surface->kind==kernel::SurfaceGeometry::Kind::Plane,
            "Imported three millimetre sheet lacks its planar seed");
        near(workspace::suggest_sheet_thickness(
            imported.calculated.back().mesh,*seed),3,.001);
        const auto converted=workspace::prepare_sheet_from_body(
            imported.document,imported.calculated,*seed,1,kernel);
        check(converted.created.size()==3&&converted.skipped==0&&
                converted.calculated.back().calculation_errors.empty(),
            "Three to one millimetre STEP conversion lost a Flat or Bend");
        const auto* replacement=converted.document.find_container(
            converted.container_id);
        check(replacement&&replacement->sheet_from_body.child_bindings.empty()&&
                !replacement->sheet_from_body.source_face.reference.valid()&&
                replacement->sheet_from_body.included_faces.empty()&&
                replacement->sheet_from_body.rip_sketches.empty()&&
                replacement->sheet_from_body.generated_features==
                    converted.created,
            "Imported STEP conversion became an associative solid conversion");

        const auto same_axis=[](const kernel::SurfaceGeometry& first,
                const kernel::SurfaceGeometry& second) {
            const auto a=kernel::sheet_material::unit(first.axis);
            const auto b=kernel::sheet_material::unit(second.axis);
            const auto delta=kernel::sheet_material::sub(
                first.origin,second.origin);
            const auto across=kernel::sheet_material::cross(delta,a);
            return std::abs(std::abs(
                       kernel::sheet_material::dot(a,b))-1)<1e-7&&
                std::sqrt(kernel::sheet_material::dot(across,across))<1e-5;
        };
        const auto reaches_source_ends=[&](const auto& calculated) {
            const auto active=converted.document.body_history.active_body_id();
            const auto& result_faces=calculated.back().body_outputs.at(active)->
                mesh.original_references.triangle_references;
            for(const auto& source_face:imported_faces) {
                if(!source_face.surface||source_face.surface->kind!=
                        kernel::SurfaceGeometry::Kind::Cylinder)
                    continue;
                for(const auto& result_face:result_faces) {
                    if(!result_face.surface||result_face.surface->kind!=
                            kernel::SurfaceGeometry::Kind::Cylinder)
                        continue;
                    const auto& source_surface=*source_face.surface;
                    const auto& result_surface=*result_face.surface;
                    if(same_axis(source_surface,result_surface)&&
                            std::abs(source_surface.radius-
                                result_surface.radius)<1e-5&&
                            std::abs(source_surface.axial_min-
                                result_surface.axial_min)<1e-5&&
                            std::abs(source_surface.axial_max-
                                result_surface.axial_max)<1e-5)
                        return true;
                }
            }
            return false;
        };
        check(reaches_source_ends(converted.calculated),
            "One millimetre Bend does not reach the original STEP end edges");
        auto reopened=document::PartDocument::from_serialized(
            converted.document.serialized());
        const auto cold=workspace::calculate_part_with_resolved_references(
            kernel,reopened);
        check(cold.back().calculation_errors.empty()&&
                reaches_source_ends(cold),
            "Different-thickness STEP Bend changed after save and reopen");
    }
    {
        // A centred source face should seed the new root Flat at the Part
        // Origin planes, not at an arbitrary OCCT face-frame origin/edge.
        auto part=document::PartDocument::create_default();
        const auto source=part.body_history.create_body("Centred source");
        auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;
        auto profile=sketcher::Sketch::create_default();profile.owner_container_id=flat.id;flat.flat.sketch_id=profile.id;
        flat.flat.thickness_override=true;flat.flat.thickness=2;
        static_cast<void>(profile.add_rectangle(-40,-20,40,20));
        part.insert_history_entry(document::PartHistoryKind::Feature,flat.id);part.history.push_back(flat);part.sketches.push_back(profile);
        const auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto& faces=cache.back().body_outputs.at(source)->mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[](const auto& face) {
            return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                face.sheet_role==kernel::SheetFaceRole::SideA;
        });
        check(seed!=faces.end(),"Centred sheet fixture has no planar face");
        const auto target=part.body_history.create_body("Centred conversion");
        const auto converted=workspace::prepare_sheet_from_body(part,cache,*seed,2,kernel);
        const auto& root=converted.document.sketches.back();
        near(root.resolved_origin.x,0);near(root.resolved_origin.y,0);
        check(std::abs(std::abs(root.resolved_x_axis.x)+std::abs(root.resolved_x_axis.y)-1)<1e-7&&
              std::abs(root.resolved_x_axis.z)<1e-7,
            "Sheet from Body did not align its root X axis with a Part Origin plane");
        check(converted.created.size()==1&&converted.document.body_history.owner(converted.created.front())->scope.id==target,
            "Centred Sheet from Body changed its target ownership");
        const auto reopened=document::PartDocument::from_serialized(converted.document.serialized());
        const auto& persisted=reopened.sketches.back();
        near(persisted.resolved_origin.x,0);near(persisted.resolved_origin.y,0);
        near(persisted.resolved_x_axis.x,root.resolved_x_axis.x);near(persisted.resolved_x_axis.y,root.resolved_x_axis.y);
    }
    bent_conversion_contract(kernel);
    std::cout << "Sheet exchange contracts passed"
              << (include_oblique_corners ? "" : " (excluding oblique corners)") << '\n';
}
void bent_conversion_contract(kernel::OcctKernel& kernel) {
    {
        auto part=document::PartDocument::create_default();const auto source=part.body_history.create_body("Bent source");
        auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;
        auto profile=sketcher::Sketch::create_default();profile.owner_container_id=flat.id;flat.flat.sketch_id=profile.id;
        flat.flat.thickness_override=true;flat.flat.thickness=2;flat.flat.direction=document::ExtrusionDirection::Reverse;
        static_cast<void>(profile.add_segment(0,0,60,0));static_cast<void>(profile.add_segment(60,0,60,40));
        static_cast<void>(profile.add_segment(60,40,0,40));static_cast<void>(profile.add_segment(0,40,0,0));
        part.insert_history_entry(document::PartHistoryKind::Feature,flat.id);part.history.push_back(flat);part.sketches.push_back(profile);
        auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto& edges=cache.back().mesh.original_references.edges;
        const auto edge=std::ranges::find_if(edges,[](const auto& e){return kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&
            std::ranges::all_of(e.points,[](auto p){return std::abs(p.y-40)<1e-6&&std::abs(p.z)<1e-6;});});
        check(edge!=edges.end(),"Bend fixture has no joining edge");
        auto bend=document::PartDocument::create_sketch_container();bend.feature_kind=document::FeatureKind::Bend;
        auto section=sketcher::Sketch::create_default();section.owner_container_id=bend.id;document::initialize_bend_start_profile(section,60);
        bend.bend.sketch_id=section.id;bend.bend.sheet_attachment=true;bend.bend.radius=4;bend.bend.angle_degrees=90;
        bend.placement.references=document::bend_sheet_references(*edge);
        part.insert_history_entry(document::PartHistoryKind::Feature,bend.id);part.history.push_back(bend);part.sketches.push_back(section);
        cache=workspace::calculate_part_with_resolved_references(kernel,part,&cache);
        auto wall=document::PartDocument::create_sketch_container();wall.feature_kind=document::FeatureKind::Flat;
        auto wall_profile=sketcher::Sketch::create_default();wall_profile.owner_container_id=wall.id;wall.flat.sketch_id=wall_profile.id;
        wall.flat.sheet_attachment=true;wall.flat.direction=document::ExtrusionDirection::Reverse;
        double end_width=0;
        for(const auto& candidate:cache.back().mesh.original_references.edges)if(candidate.reference.owner_id==bend.id) {
            if(std::ranges::none_of(candidate.edge_treatment_side_references,[](const auto& face){return face.semantic_key.starts_with("sweep:cap:end:");}))continue;
            try{wall.placement.references=document::flat_sheet_references(candidate);}
            catch(const std::invalid_argument&){continue;}
            const auto a=candidate.points.front(),b=candidate.points.back();end_width=std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);break;
        }
        check(end_width>0,"Bend has no continuation edge");
        static_cast<void>(wall_profile.add_rectangle(0,0,end_width,25));
        part.insert_history_entry(document::PartHistoryKind::Feature,wall.id);part.history.push_back(wall);part.sketches.push_back(wall_profile);
        cache=workspace::calculate_part_with_resolved_references(kernel,part,&cache);
        const auto& faces=cache.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[&](const auto& f){return f.owner_id==flat.id&&f.sheet_role==kernel::SheetFaceRole::SideA;});
        check(seed!=faces.end(),"Bend fixture has no base skin");
        {
            auto invalid=cache;auto input=invalid.back().body_outputs.at(source).get();
            for(auto* list:{&input.mesh.triangle_references,&input.mesh.original_references.triangle_references})
                for(auto& face:*list)if(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder) {
                    auto surface=*face.surface;surface.radius=1;
                    face.surface=std::make_shared<const kernel::SurfaceGeometry>(std::move(surface));
                }
            invalid.back().body_outputs[source]=kernel::BodySnapshot(std::move(input));
            const auto before=part.serialized();bool rejected=false;
            std::size_t invalid_created{};
            try{invalid_created=workspace::prepare_sheet_from_body(
                    part,invalid,*seed,2,kernel).created.size();}
            catch(const std::invalid_argument&){rejected=true;}
            if(!rejected||part.serialized()!=before)
                throw std::runtime_error(
                    "Unsupported branch committed a partial conversion: created="+
                    std::to_string(invalid_created));
        }
        {
            auto same=workspace::prepare_sheet_from_body(part,cache,*seed,2,kernel);
            const auto original_definition=same.document.serialized();
            check(same.created.size()==3&&same.skipped==0,"Same-Body conversion lost a connected wall or bend");
            near(measured_volume(kernel,same.calculated.back().body_outputs.at(source)),
                measured_volume(kernel,cache.back().body_outputs.at(source)),.01);
            auto cold=workspace::calculate_part_with_resolved_references(kernel,same.document);
            if(original_definition!=same.document.serialized()&&std::getenv("ZIMA_EXPERIMENT_SHEET_SKELETON_FIRST")) {
                const auto difference=nlohmann::json::diff(original_definition,same.document.serialized());
                std::ofstream("build/skeleton-cold-difference.json")<<difference.dump(2);
                for(const auto& change:difference)std::cerr<<"cold_change="<<change.at("path")<<'\n';
            }
            check(same.document.serialized()==original_definition,
                "Unchanged cold conversion rewrote its native identities or boundary graph");
            boundary_graph_correction_contract(same,kernel);
            near(measured_volume(kernel,cold.back().body_outputs.at(source)),
                measured_volume(kernel,cache.back().body_outputs.at(source)),.01);
            const auto dxf=workspace::prepare_sheet_dxf(same.document,cold,kernel);
            check(dxf.export_options.bend_axis_ids.size()==1,"Same-Body DXF retained source bend material");
            {
                workspace::Workspace live;
                live.add_part(same.document);
                auto* state=live.open_part(same.document.document_id);
                state->session.update_calculated_boundaries(same.calculated);
                const auto detached_id=same.created.at(1);
                const auto released_branch=
                    workspace::part_history_dependency_closure(
                        same.document,detached_id,true);
                const auto revision=state->session.revision();
                check(workspace::explode_sheet_from_body(live,kernel,
                        same.document.document_id,same.container_id,
                        detached_id)&&state->session.revision()==revision+1,
                    "Partial Sheet from Body explode was not one transaction");
                const auto* partially_exploded=state->session.document().
                    find_container(same.container_id);
                const auto detached=std::ranges::find(
                    partially_exploded->sheet_from_body.child_bindings,
                    detached_id,
                    &document::SheetFromBodyChildBinding::feature_id);
                check(detached!=partially_exploded->sheet_from_body.
                        child_bindings.end()&&detached->detached&&
                        std::ranges::all_of(partially_exploded->
                            sheet_from_body.child_bindings,
                            [&](const auto& binding) {
                                return binding.detached==released_branch.
                                    contains(binding.feature_id);
                            })&&
                        state->session.document().find_container(detached_id),
                    "Partial Sheet from Body explode did not release its complete generated branch");
                near(measured_volume(kernel,state->session.
                    calculated_boundaries().back().body_outputs.at(source)),
                    measured_volume(kernel,same.calculated.back().
                        body_outputs.at(source)),.01);
                const auto no_op_revision=state->session.revision();
                const auto* no_op_cache=state->session.
                    calculated_boundaries().data();
                check(!workspace::explode_sheet_from_body(live,kernel,
                        same.document.document_id,same.container_id,
                        detached_id)&&
                        state->session.revision()==no_op_revision&&
                        state->session.calculated_boundaries().data()==
                            no_op_cache,
                    "Repeated partial explode recalculated or created Undo");
                check(state->session.undo(),
                    "Partial Sheet from Body explode has no Undo");
                const auto* restored=state->session.document().find_container(
                    same.container_id);
                check(restored&&std::ranges::none_of(
                        restored->sheet_from_body.child_bindings,
                        [](const auto& binding){return binding.detached;}),
                    "Undo did not restore the Sheet from Body association");

                const auto all_revision=state->session.revision();
                check(workspace::explode_sheet_from_body(live,kernel,
                        same.document.document_id,same.container_id)&&
                        state->session.revision()!=all_revision,
                    "Complete Sheet from Body explode was not one transaction");
                const auto& exploded=state->session.document();
                const auto* exploded_parent=exploded.find_container(
                    same.container_id);
                check(exploded_parent&&
                        std::ranges::all_of(exploded_parent->sheet_from_body.
                            child_bindings,[](const auto& binding) {
                                return binding.detached;
                            })&&
                        std::ranges::all_of(same.created,[&](const auto& id) {
                            return exploded.find_container(id)!=nullptr;
                        })&&exploded.find_container(flat.id)->suppressed&&
                        exploded.find_container(bend.id)->suppressed&&
                        exploded.find_container(wall.id)->suppressed,
                    "Complete same-Body explode restored source material or lost generated features");
                const auto complete_revision=state->session.revision();
                const auto* complete_cache=state->session.
                    calculated_boundaries().data();
                check(!workspace::explode_sheet_from_body(live,kernel,
                        same.document.document_id,same.container_id)&&
                        state->session.revision()==complete_revision&&
                        state->session.calculated_boundaries().data()==
                            complete_cache,
                    "Repeated complete explode recalculated or created Undo");
                const double exploded_volume=measured_volume(kernel,
                    state->session.calculated_boundaries().back().
                        body_outputs.at(source));
                near(exploded_volume,measured_volume(kernel,
                    same.calculated.back().body_outputs.at(source)),.01);
                auto exploded_reopened=document::PartDocument::
                    from_serialized(exploded.serialized());
                const auto exploded_cold=workspace::
                    calculate_part_with_resolved_references(
                        kernel,exploded_reopened);
                near(measured_volume(kernel,exploded_cold.back().
                        body_outputs.at(source)),exploded_volume,.01);
                check(state->session.undo()&&state->session.document().
                        find_container(same.container_id)&&
                        !state->session.document().find_container(flat.id)->
                            suppressed,
                    "Undo did not restore complete Sheet from Body explode");
            }
        }
        const auto target=part.body_history.create_body("Converted");
        const auto source_bend_face=std::ranges::find_if(faces,[&](const auto& face) {
            return face.owner_id==bend.id&&face.sheet_role==kernel::SheetFaceRole::SideA&&face.surface&&
                face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder;
        });
        check(source_bend_face!=faces.end(),"Bent source has no outer cylindrical sheet face");
        const auto limited=workspace::prepare_sheet_from_body(
            part,cache,*seed,2,kernel,true,{*source_bend_face});
        check(limited.created.size()==3&&
                limited.document.find_container(limited.created.front())->
                    feature_kind==document::FeatureKind::Flat&&
                limited.document.find_container(limited.created[1])->
                    feature_kind==document::FeatureKind::Bend&&
                limited.document.find_container(limited.created.back())->
                    feature_kind==document::FeatureKind::Flat,
            "Included Sheet-from-Body Bend did not retain its complete transition");
        const auto* limited_boundary=limited.document.find_container(
            limited.container_id);
        check(limited_boundary&&limited_boundary->sheet_from_body.
                included_faces.size()==1,
            "Included Sheet-from-Body face was not persisted");
        auto converted=workspace::prepare_sheet_from_body(part,cache,*seed,2,kernel);
        check(converted.created.size()==3&&converted.skipped==0,"Converter failed to follow the cylinder and its next wall");
        const double expected_radius=source_bend_face->surface->radius-
            (source_bend_face->surface->reversed?0:2);
        int flats=0,bends=0;
        for(const auto& owner:converted.created) {
            const auto& item=*converted.document.find_container(owner);
            if(item.feature_kind==document::FeatureKind::Flat)++flats;
            if(item.feature_kind==document::FeatureKind::Bend) {
                ++bends;
                near(item.bend.radius,expected_radius,.001);
                const auto trajectory=sketcher::Sketch::from_serialized(item.bend.auxiliary_sketches[0]);
                check(trajectory.arcs.size()==1&&std::ranges::none_of(trajectory.segments,[](const auto& line){return !line.construction;}),
                    "Sheet from Body must create arc-only Bends with separate Flat walls");
            }
        }
        check(flats==2&&bends==1,"Sheet from Body merged a flat wall into the Bend");
        {
            workspace::Workspace live;
            live.add_part(converted.document);
            auto* state=live.open_part(converted.document.document_id);
            state->session.update_calculated_boundaries(
                converted.calculated);
            check(workspace::explode_sheet_from_body(live,kernel,
                    converted.document.document_id,
                    converted.container_id),
                "Cross-Body Sheet from Body could not be exploded");
            const auto& exploded=state->session.document();
            const auto* exploded_parent=exploded.find_container(
                converted.container_id);
            check(exploded_parent&&
                    std::ranges::all_of(exploded_parent->sheet_from_body.
                        child_bindings,[](const auto& binding) {
                            return binding.detached;
                        })&&
                    !exploded.find_container(flat.id)->suppressed&&
                    !exploded.find_container(bend.id)->suppressed&&
                    !exploded.find_container(wall.id)->suppressed&&
                    std::ranges::all_of(converted.created,
                        [&](const auto& id) {
                            return exploded.find_container(id)!=nullptr;
                        }),
                "Cross-Body explode changed its source or lost generated features");
            near(measured_volume(kernel,state->session.
                    calculated_boundaries().back().body_outputs.at(target)),
                measured_volume(kernel,converted.calculated.back().
                    body_outputs.at(target)),.01);
            check(state->session.undo()&&state->session.document().
                    find_container(converted.container_id),
                "Cross-Body Sheet from Body explode has no Undo");
        }
        {
            // Every generated region remains tied to the native source face,
            // including analytic bend radius changes. Child and Sketch IDs
            // are authored once and must survive repeated source edits.
            auto radius_linked=converted;
            const auto generated_ids=radius_linked.created;
            bool user_corrections{};
            std::map<std::string,std::vector<std::string>> start_identities;
            std::vector<std::string> sketch_ids;
            for(const auto& id:generated_ids) {
                const auto* child=radius_linked.document.find_container(id);
                sketch_ids.push_back(child->feature_kind==
                        document::FeatureKind::Flat?
                    child->flat.sketch_id:child->bend.sketch_id);
            }
            const auto update_source_radius=[&](double radius) {
                auto* source_bend=radius_linked.document.find_container(
                    bend.id);
                check(source_bend&&source_bend->feature_kind==
                        document::FeatureKind::Bend,
                    "Associative radius source Bend is unavailable");
                source_bend->bend.radius=radius;
                const auto source_sketch=std::ranges::find(
                    radius_linked.document.sketches,
                    source_bend->bend.sketch_id,&sketcher::Sketch::id);
                check(source_sketch!=radius_linked.document.sketches.end(),
                    "Associative radius source Sketch is unavailable");
                document::prepare_bend_sketches(*source_bend,
                    *source_sketch,document::sheet_metal_defaults(
                        radius_linked.document));
                radius_linked.calculated=
                    workspace::calculate_part_with_resolved_references(
                        kernel,radius_linked.document,
                        &radius_linked.calculated);
                const auto* parent=radius_linked.document.find_container(
                    radius_linked.container_id);
                check(parent&&parent->sheet_from_body.generated_features==
                        generated_ids&&std::ranges::all_of(
                            parent->sheet_from_body.child_bindings,
                            [](const auto& binding) {
                                return binding.references_valid;
                            }),
                    "Source radius edit lost an associative region");
                bool checked_bend{};
                for(std::size_t index=0;index<generated_ids.size();++index) {
                    const auto* child=radius_linked.document.find_container(
                        generated_ids[index]);
                    check(child&&(child->feature_kind==
                            document::FeatureKind::Flat?
                        child->flat.sketch_id:child->bend.sketch_id)==
                            sketch_ids[index],
                        "Source radius edit changed a generated identity");
                    if(child->feature_kind==document::FeatureKind::Bend) {
                        near(child->bend.radius,radius,.001);
                        check(child->bend.conversion_base_extensions.has_value(),"Converted Bend lost its allowance basis");
                        const auto end=sketcher::Sketch::from_serialized(child->bend.auxiliary_sketches[1]);
                        const auto start=std::ranges::find(radius_linked.document.sketches,
                            child->bend.sketch_id,&sketcher::Sketch::id);
                        std::vector<std::string> identities;
                        for(const auto& point:start->points)identities.push_back(point.id);
                        for(const auto& segment:start->segments)identities.push_back(segment.id);
                        if(start_identities.contains(child->id))
                            check(identities==start_identities.at(child->id),"Source edit changed corrected start topology");
                        else start_identities.emplace(child->id,identities);
                        for(bool last:{false,true}) {
                            const auto dimension=std::ranges::find(end.dimensions,end.id+
                                (last?":difference:last":":difference:first"),&sketcher::SketchDimension::id);
                            near(dimension->value,user_corrections?(last?2.5:1.25):0.,1e-9);
                            const auto* point=end.find_point(end.id+(last?":endpoint:last":":endpoint:first"));
                            const auto* reference=end.find_point(end.id+(last?":reference:last":":reference:first"));
                            near(point->x-reference->x,dimension->value*dimension->solution_side,1e-8);
                            const auto position=std::ranges::find(start->dimensions,start->id+
                                (last?":position:last":":position:first"),&sketcher::SketchDimension::id);
                            const auto support=std::ranges::find(start->external_references,position->first_point_id,
                                &sketcher::SketchExternalReference::id);
                            check(support!=start->external_references.end()&&support->cached_points.size()==1,
                                "Converted first Sketch lost its exact source endpoint");
                            near(position->value,user_corrections?(last?-.75:.5):0.,1e-9);
                            near(start->find_point(position->second_point_id)->x-support->cached_points.front()[0],
                                position->value,1e-8);
                        }
                        checked_bend=true;
                    }
                }
                check(checked_bend,
                    "Source radius edit lost its generated Bend");
                if(!user_corrections)near(measured_volume(kernel,radius_linked.calculated.back().
                        body_outputs.at(target)),
                    measured_volume(kernel,radius_linked.calculated.back().
                        body_outputs.at(source)),.02);
            };
            update_source_radius(6);
            update_source_radius(7);
            const auto radius_settled=radius_linked.document.serialized();
            radius_linked.calculated=
                workspace::calculate_part_with_resolved_references(
                    kernel,radius_linked.document,
                    &radius_linked.calculated);
            check(radius_linked.document.serialized()==radius_settled,
                "Unchanged radius association rewrote the document");
            const auto radius_operations=
                document::solid_state_calculation_operations(
                    radius_linked.document,&radius_linked.calculated);
            const auto radius_fingerprints=
                kernel::history_fingerprints(radius_operations);
            for(std::size_t index=0;
                    index<radius_linked.calculated.size();++index)
                if(radius_linked.calculated[index].source_fingerprint!=
                        radius_fingerprints.at(index+1))
                    throw std::runtime_error(
                        "Radius association returned a stale boundary at "+
                        std::to_string(index)+" owner "+
                        radius_operations.at(index).owner_id);
            auto radius_reopened=document::PartDocument::from_serialized(
                radius_linked.document.serialized(
                    radius_linked.calculated));
            const auto radius_cold=
                workspace::calculate_part_with_resolved_references(
                    kernel,radius_reopened);
            const auto* radius_parent=radius_reopened.find_container(
                radius_linked.container_id);
            check(radius_parent&&radius_parent->sheet_from_body.
                    generated_features==generated_ids&&
                    radius_cold.back().calculation_errors.empty(),
                "Radius-linked Sheet from Body changed after reopen");
            for(const auto& id:generated_ids) {
                auto* child=radius_linked.document.find_container(id);
                if(child->feature_kind!=document::FeatureKind::Bend)continue;
                auto end=sketcher::Sketch::from_serialized(child->bend.auxiliary_sketches[1]);
                check(end.set_dimension_value(end.id+":difference:first",1.25)&&
                    end.set_dimension_value(end.id+":difference:last",2.5),"Cannot edit conversion-relative corrections");
                const auto start=std::ranges::find(radius_linked.document.sketches,child->bend.sketch_id,&sketcher::Sketch::id);
                const auto supports=start->external_references;
                for(bool last:{false,true})for(double value:{.25,-.5,0.,-0.}) {
                    const auto id=start->id+(last?":position:last":":position:first");
                    const auto prior=std::ranges::find(start->dimensions,id,&sketcher::SketchDimension::id);
                    const auto expected=sketcher::dimension_value_from_input(*prior,value,start->plane);
                    check(start->set_dimension_value(id,value),"Converted first Sketch correction rejected");
                    const auto d=std::ranges::find(start->dimensions,id,&sketcher::SketchDimension::id);
                    const auto support=std::ranges::find(start->external_references,d->first_point_id,
                        &sketcher::SketchExternalReference::id);
                    const auto* point=start->find_point(d->second_point_id);
                    near(point->x-support->cached_points.front()[0],expected,1e-8);
                    const auto x=point->x,stored_value=d->value;
                    const auto point_id=point->id;const auto side=d->solution_side;
                    for(int mode:{0,1,2}) {
                        auto dragged=*start;
                        auto& edited=*std::ranges::find(dragged.dimensions,id,&sketcher::SketchDimension::id);
                        edited.locked=mode==1;edited.driving=mode!=2;
                        for(double displacement:{.1,.2,-.1}) {
                            static_cast<void>(dragged.move_point(point_id,x+displacement,3));
                            near(dragged.find_point(point_id)->x,mode==1?x:x+displacement,1e-8);
                            near(dragged.find_point(point_id)->y,0.,1e-8);
                            check(dragged.external_references==supports,"First Sketch drag changed its read-only source");
                        }
                    }
                    check(start->external_references==supports,"First Sketch correction changed its read-only source");
                    const auto reopened=sketcher::Sketch::from_serialized(start->serialized());
                    const auto saved=std::ranges::find(reopened.dimensions,id,&sketcher::SketchDimension::id);
                    check(std::signbit(saved->value)==std::signbit(stored_value)&&saved->solution_side==side,
                        "First Sketch persistence changed the signed correction side");
                }
                for(bool last:{false,true}) {
                    const auto id=start->id+(last?":position:last":":position:first");
                    auto dimension=*std::ranges::find(start->dimensions,id,&sketcher::SketchDimension::id);
                    dimension.value=last?-.75:.5;dimension.solution_side=last?-1:1;
                    start->apply_dimension(std::move(dimension));
                }
                document::accept_bend_sketch(*child,*start,1,end,document::sheet_metal_defaults(radius_linked.document));
            }
            user_corrections=true;
            update_source_radius(8);update_source_radius(6);
            auto corrected_reopened=document::PartDocument::from_serialized(radius_linked.document.serialized());
            const auto corrected_cold=workspace::calculate_part_with_resolved_references(kernel,corrected_reopened);
            check(corrected_cold.back().calculation_errors.empty(),"Corrected conversion failed cold reopen");
            near(measured_volume(kernel,corrected_cold.back().body_outputs.at(target)),
                measured_volume(kernel,radius_linked.calculated.back().body_outputs.at(target)),.001);
        }
        const double folded_volume=measured_volume(kernel,converted.calculated.back().body_outputs.at(target));
        near(folded_volume,measured_volume(kernel,cache.back().body_outputs.at(source)),.01);
        const auto dxf=workspace::prepare_sheet_dxf(converted.document,converted.calculated,kernel);
        check(dxf.export_options.bend_axis_ids.size()==1,"Unfolded sheet lost its bend axis");
        for(const auto& line:dxf.contour.segments)if(dxf.export_options.bend_axis_ids.contains(line.id)) {
            const auto* a=dxf.contour.find_point(line.first_point_id);const auto* b=dxf.contour.find_point(line.second_point_id);
            near(std::hypot(a->x-b->x,a->y-b->y),60,.001);
        }
        near(dxf.volume,folded_volume,.05);
        bool source_delete_rejected{};
        try {
            converted.document.erase_history_object(source);
        } catch(const std::invalid_argument&) {
            source_delete_rejected=true;
        }
        check(source_delete_rejected&&
                converted.document.body_history.find(source),
            "Associative Sheet from Body allowed its source Body to be deleted");
        converted.calculated=workspace::calculate_part_with_resolved_references(
            kernel,converted.document);
        near(measured_volume(kernel,converted.calculated.back().body_outputs.at(target)),folded_volume,.01);
        for(bool unfold:{true,false}) {
            auto state=document::PartDocument::create_sketch_container();state.feature_kind=unfold?document::FeatureKind::Unbend:document::FeatureKind::BendBack;
            converted.document.insert_history_entry(document::PartHistoryKind::Feature,state.id);converted.document.history.push_back(state);
            converted.calculated=workspace::calculate_part_with_resolved_references(kernel,converted.document,&converted.calculated);
            check(converted.calculated.back().calculation_errors.empty(),"Converted Bend failed a sheet-state operation");
            near(measured_volume(kernel,converted.calculated.back().body_outputs.at(target)),folded_volume,.05);
        }
        auto cut=document::PartDocument::create_sketch_container();cut.feature_kind=document::FeatureKind::Extrusion;
        cut.combine_mode=document::CombineMode::Subtract;cut.extrusion.sheet_cut=true;
        cut.extrusion.extent_mode=document::ProfileExtentMode::TwoSides;
        cut.extrusion.end_condition_forward=cut.extrusion.end_condition_reverse=document::EndCondition::ThroughAll;
        auto opening=sketcher::Sketch::create_default();opening.owner_container_id=cut.id;cut.extrusion.sketch_id=opening.id;
        static_cast<void>(opening.add_segment(10,10,15,10));static_cast<void>(opening.add_segment(15,10,15,15));
        static_cast<void>(opening.add_segment(15,15,10,15));static_cast<void>(opening.add_segment(10,15,10,10));
        converted.document.insert_history_entry(document::PartHistoryKind::Feature,cut.id);
        converted.document.history.push_back(cut);converted.document.sketches.push_back(opening);
        converted.calculated=workspace::calculate_part_with_resolved_references(kernel,converted.document,&converted.calculated);
        check(converted.calculated.back().calculation_errors.empty(),"Converted sheet rejected Sheet Cut");
        near(measured_volume(kernel,converted.calculated.back().body_outputs.at(target)),folded_volume-50,.05);
        const auto cut_dxf=workspace::prepare_sheet_dxf(converted.document,converted.calculated,kernel);
        near(cut_dxf.volume,folded_volume-50,.05);
        check(cut_dxf.contour.segments.size()==dxf.contour.segments.size()+4,"DXF omitted the Sheet Cut opening");
    }
}
void boundary_graph_correction_contract(const workspace::SheetBodyConversion& source,
        kernel::OcctKernel& engine,std::vector<std::size_t>* observed_calculations,
        const std::filesystem::path& output) {
    auto part=source.document;
    auto cache=source.calculated;
    const auto original=part.serialized();
    const auto definition=part.find_container(source.container_id)->sheet_from_body;
    check(!definition.boundary_graph.empty()&&!definition.boundary_source_inputs.empty(),
        "Converted branch has no exact boundary/source definition");
    const auto binding=std::ranges::find_if(definition.child_bindings,[](const auto& value){return value.bend;});
    check(binding!=definition.child_bindings.end(),"Boundary edit fixture has no Bend");
    const auto owner=binding->feature_id;
    const auto body=part.body_owner_for_object(owner)->scope.id;
    const auto original_volume=measured_volume(engine,cache.back().body_outputs.at(body));
    for(int stage:{0,1})for(bool last:{false,true})for(double value:{.25,-.5,0.,-0.}) {
        auto* feature=part.find_container(owner);
        auto start=std::ranges::find(part.sketches,feature->bend.sketch_id,&sketcher::Sketch::id);
        auto edit=stage?sketcher::Sketch::from_serialized(feature->bend.auxiliary_sketches[1]):*start;
        const auto key=edit.id+(stage?(last?":difference:last":":difference:first"):
            (last?":position:last":":position:first"));
        check(edit.set_dimension_value(key,value),"Boundary correction could not be edited");
        if(stage)document::accept_bend_sketch(*feature,*start,1,edit,document::sheet_metal_defaults(part));
        else {*start=std::move(edit);document::prepare_bend_sketches(*feature,*start,document::sheet_metal_defaults(part));}
        const auto calculations=kernel::body_calculation_count.load();
        cache=workspace::calculate_part_with_resolved_references(engine,part,&cache);
        check(cache.back().calculation_errors.empty(),"Boundary correction failed material calculation");
        if(kernel::body_calculation_count.load()-calculations>1)
            std::cerr<<"correction_calculations="<<kernel::body_calculation_count.load()-calculations
                <<" stage="<<stage<<" last="<<last<<" value="<<value<<std::endl;
        // The original focused fixture retains its one-call release gate.
        // The new box matrix records nested operand calls separately: its
        // A/B runner compares the same multi-branch fixture and cold caches.
        if(observed_calculations)observed_calculations->push_back(kernel::body_calculation_count.load()-calculations);
        else check(kernel::body_calculation_count.load()-calculations<=1,
                "Independent boundary correction repeated material calculation");
        check(part.find_container(source.container_id)->sheet_from_body==definition,
            "Local correction rebuilt or changed its shared source graph");
        for(const auto& before:source.document.sketches) {
            if(before.owner_container_id==owner)continue;
            const auto current=std::ranges::find(part.sketches,before.id,&sketcher::Sketch::id);
            check(current!=part.sketches.end()&&current->serialized()==before.serialized(),
                "Independent correction changed another authored Sketch");
        }
        feature=part.find_container(owner);
        start=std::ranges::find(part.sketches,feature->bend.sketch_id,&sketcher::Sketch::id);
        const auto resolved=stage?sketcher::Sketch::from_serialized(feature->bend.auxiliary_sketches[1]):*start;
        const auto dimension=std::ranges::find(resolved.dimensions,key,&sketcher::SketchDimension::id);
        check(dimension!=resolved.dimensions.end(),"Correction lost its dimension identity");
        if(stage) {
            const auto* point=resolved.find_point(resolved.id+(last?":endpoint:last":":endpoint:first"));
            const auto* reference=resolved.find_point(resolved.id+(last?":reference:last":":reference:first"));
            near(point->x-reference->x,dimension->value*dimension->solution_side,1e-8);
        } else {
            const auto reference=std::ranges::find(resolved.external_references,dimension->first_point_id,
                &sketcher::SketchExternalReference::id);
            check(reference!=resolved.external_references.end()&&reference->cached_points.size()==1,
                "Boundary correction lost its exact endpoint");
            near(resolved.find_point(dimension->second_point_id)->x-reference->cached_points.front()[0],
                dimension->value,1e-8);
        }
    }
    if(std::abs(measured_volume(engine,cache.back().body_outputs.at(body))-original_volume)>1e-6) {
        std::ofstream("build/correction-before.json")<<original.dump(2);
        std::ofstream("build/correction-after.json")<<part.serialized().dump(2);
        std::ofstream("build/correction-difference.json")<<nlohmann::json::diff(original,part.serialized()).dump(2);
    }
    near(measured_volume(engine,cache.back().body_outputs.at(body)),original_volume,1e-6);
    {
        auto* feature=part.find_container(owner);
        auto start=std::ranges::find(part.sketches,feature->bend.sketch_id,&sketcher::Sketch::id);
        check(start->set_dimension_value(start->id+":position:first",.3),"Corrected release start edit failed");
        auto end=sketcher::Sketch::from_serialized(feature->bend.auxiliary_sketches[1]);
        check(end.set_dimension_value(end.id+":difference:last",.2),"Corrected release end edit failed");
        document::accept_bend_sketch(*feature,*start,1,end,document::sheet_metal_defaults(part));
        cache=workspace::calculate_part_with_resolved_references(engine,part,&cache);
    }
    const auto corrected_volume=measured_volume(engine,cache.back().body_outputs.at(body));
    const auto corrected_unfolded_volume=workspace::prepare_sheet_dxf(part,cache,engine).volume;
    // The focused constant-section fixture has equal folded/unfolded volume.
    // Variable-width corner closures and a non-midplane neutral axis do not
    // imply that equality. The box matrix compares their native developed
    // geometry against its baseline and preserves it through release.
    if(!observed_calculations)near(corrected_unfolded_volume,corrected_volume,.05);
    else std::cout<<"corrected_folded_volume="<<std::setprecision(15)<<corrected_volume
                  <<" corrected_unfolded_volume="<<corrected_unfolded_volume<<std::endl;
    if(observed_calculations) {
        std::filesystem::create_directories(output);
        part.save(output/"box-probe-corrected.prtz",cache);
        auto flat=part;
        auto unbend=document::PartDocument::create_sketch_container();unbend.feature_kind=document::FeatureKind::Unbend;unbend.sheet_state.all=true;
        flat.insert_history_entry(document::PartHistoryKind::Feature,unbend.id);flat.history.push_back(unbend);
        const auto unbent=workspace::calculate_part_with_resolved_references(engine,flat,&cache);
        check(!unbent.empty()&&unbent.back().calculation_errors.empty(),"Box native Unbend failed");
        flat.save(output/"box-probe-unfolded.prtz",unbent);
    }
    QTemporaryDir temporary("build/sheet-boundary-native-XXXXXX");
    check(temporary.isValid(),"Boundary persistence directory is unavailable");
    const auto path=std::filesystem::path(temporary.path().toStdString())/"boundary.prtz";
    part.save(path,cache);
    std::vector<kernel::BodyResult> stored;
    const auto calculations=kernel::body_calculation_count.load();
    auto reopened=document::PartDocument::load(path,&stored);
    check(kernel::body_calculation_count.load()==calculations&&!stored.empty(),
        "Boundary reopen needed a geometry calculation");
    check(reopened.serialized()==part.serialized(),"Boundary native reopen changed the authored definition");
    kernel::OcctKernel fresh;
    const auto regenerated=workspace::calculate_part_with_resolved_references(fresh,reopened);
    near(measured_volume(fresh,regenerated.back().body_outputs.at(body)),corrected_volume,1e-6);
    check(reopened.serialized()==part.serialized(),"Boundary cold reopen changed authored identities");
    workspace::Workspace live;live.add_part(source.document);
    auto* state=live.open_part(part.document_id);state->session.update_calculated_boundaries(source.calculated);
    for(bool change_radius:{false,true}) {
        const auto before=state->session.document().serialized();
        const auto revision=state->session.revision(),calculations=kernel::body_calculation_count.load();
        auto draft=*state->session.document().find_container(owner);
        auto sketch=*std::ranges::find(state->session.document().sketches,draft.bend.sketch_id,&sketcher::Sketch::id);
        if(change_radius)draft.bend.radius+=1;else draft.bend.angle_degrees+=5;
        bool rejected{};
        try {static_cast<void>(workspace::commit_bend(live,engine,part.document_id,std::move(draft),std::move(sketch)));}
        catch(const std::invalid_argument& error) {
            rejected=std::string_view(error.what())=="Detach this Sheet from Body part before editing it independently.";
        }
        check(rejected&&state->session.revision()==revision&&state->session.document().serialized()==before&&
                kernel::body_calculation_count.load()==calculations,
            "Bound source radius/angle edit bypassed the ordinary conversion ownership contract");
    }
    workspace::commit_part_document(live,part.document_id,part,cache);
    check(state->session.undo()&&state->session.document().serialized()==original,
        "Boundary correction Undo did not restore the exact definition");
    check(state->session.redo()&&state->session.document().serialized()==part.serialized(),
        "Boundary correction Redo did not restore the exact definition");
    check(workspace::explode_sheet_from_body(live,engine,part.document_id,source.container_id,owner),
        "Corrected branch could not be released");
    near(measured_volume(engine,state->session.calculated_boundaries().back().body_outputs.at(body)),
        corrected_volume,1e-6);
    check(workspace::explode_sheet_from_body(live,engine,part.document_id,source.container_id),
        "Partial release could not be followed by full release");
    near(measured_volume(engine,state->session.calculated_boundaries().back().body_outputs.at(body)),
        corrected_volume,1e-6);
    near(workspace::prepare_sheet_dxf(state->session.document(),state->session.calculated_boundaries(),engine).volume,
        observed_calculations?corrected_unfolded_volume:corrected_volume,.05);
    {
        auto draft=*state->session.document().find_container(owner);
        auto sketch=*std::ranges::find(state->session.document().sketches,draft.bend.sketch_id,&sketcher::Sketch::id);
        const auto radius=draft.bend.radius+1;draft.bend.radius=radius;
        check(workspace::commit_bend(live,engine,part.document_id,std::move(draft),std::move(sketch)),
            "Released Bend did not allow ordinary radius editing");
        near(state->session.document().find_container(owner)->bend.radius,radius,1e-9);
        check(state->session.calculated_boundaries().back().calculation_errors.empty(),
            "Released radius edit broke an ordinary dependent attachment");
        check(state->session.undo(),"Released radius edit has no Undo");
        near(measured_volume(engine,state->session.calculated_boundaries().back().body_outputs.at(body)),
            corrected_volume,1e-6);
    }
}
}

void boundary_material_edit_contract(zima::document::PartDocument,
    std::vector<zima::kernel::BodyResult>,const std::filesystem::path&);
#include "sheet_boundary_skeleton_contract.inc"
#include "sheet_boundary_defaults_contract.inc"
#include "sheet_source_edit_contract.inc"

int main(int argc,char** argv) {
    try {
        // Fresh committed-source stages have no pre-existing build directory.
        std::filesystem::create_directories("build");
        if(argc==2&&std::string_view(argv[1])=="--boundary-skeleton") {
            boundary_skeleton_box_contract();sheet_source_edit_contract();return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--boundary-skeleton-box") {
            boundary_skeleton_box_contract(argv[2]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--source-edits") {
            sheet_source_edit_contract();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--bend-allowance-probe") {
            bend_allowance_equation_probe();return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--prepare-box-fixtures") {
            prepare_box_fixtures(argv[2]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--ordinary-operand-probe") {
            using Clock=std::chrono::steady_clock;
            kernel::OcctKernel source_engine;
            const auto input=source_engine.evaluate_history({{"stock",test::rectangular_request(160,100,20)}}).back();
            std::vector<kernel::HistoryOperation> operations;
            std::vector<std::string> owners{"stock"};
            std::vector<std::size_t> indices;
            for(int i=0;i<32;++i) {
                test::CircularExtrusion hole{2,20};hole.translation={10.+20*(i%8),10.+25*(i/8),0};
                kernel::FeatureGroupRequest group;group.children.emplace_back(static_cast<kernel::ExtrusionRequest>(hole));
                owners.push_back("hole-"+std::to_string(i));indices.push_back(i+1);
                operations.push_back({owners.back(),group,kernel::BooleanOperation::Subtract});
            }
            std::vector<kernel::BodyResult> serial_tools;
            kernel::BodyResult serial_result;
            for(int repeat=0;repeat<3;++repeat)for(bool parallel:{false,true}) {
                kernel::OcctKernel evaluator;
                const auto start=Clock::now();
                std::vector<kernel::BodyResult> tools(operations.size());
                std::atomic_size_t next{};
                const auto work=[&] {
                    kernel::OcctKernel isolated;
                    kernel::AggregatePropertyScope properties(kernel::AggregatePropertyDemand::Deferred);
                    kernel::FaceMeasurementScope measurements(false);
                    while(true) {
                        const auto i=next.fetch_add(1);if(i>=operations.size())break;
                        tools[i]=isolated.calculate_feature_tool(operations[i],input,{},input,{});
                    }
                };
                if(parallel) {
                    std::vector<std::future<void>> jobs;
                    for(int worker=0;worker<8;++worker)jobs.push_back(std::async(std::launch::async,work));
                    for(auto& job:jobs)job.get();
                } else work();
                const auto prepared=Clock::now();
                auto result=evaluator.calculate_subtract_block(input,tools,indices,owners,1e-7,.1);
                const auto complete=Clock::now();
                std::cout<<std::setprecision(9)<<"operand_probe repeat="<<repeat<<" parallel="<<parallel
                    <<" preparation_seconds="<<std::chrono::duration<double>(prepared-start).count()
                    <<" preparation_and_cut_seconds="<<std::chrono::duration<double>(complete-start).count()<<std::endl;
                evaluator.ensure_body_properties(result);
                near(result.volume,160.*100*20-32*std::numbers::pi*4*20,1e-6);
                if(!parallel){serial_tools=tools;serial_result=result;}
                else {
                    for(std::size_t i=0;i<tools.size();++i)
                        check(document::serialize_viewer_reference_geometry(tools[i].mesh.original_references)==
                              document::serialize_viewer_reference_geometry(serial_tools[i].mesh.original_references),
                              "Parallel preparation changed exact references");
                    check(document::serialize_viewer_reference_geometry(result.mesh.original_references)==
                          document::serialize_viewer_reference_geometry(serial_result.mesh.original_references),
                          "Parallel preparation changed final references");
                    const auto a=kernel::read_calculated_body_shape(result),b=kernel::read_calculated_body_shape(serial_result);
                    for(bool reverse:{false,true}) {
                        BRepAlgoAPI_Cut difference(reverse?b:a,reverse?a:b);
                        check(difference.IsDone(),"Operand probe comparison failed");
                        GProp_GProps properties;BRepGProp::VolumeProperties(difference.Shape(),properties);
                        near(properties.Mass(),0,1e-6);
                    }
                }
            }
            std::cout<<"Ordinary independent operand probe: analytical volume, exact references and two-way difference passed"<<std::endl;
            return 0;
        }
        if(argc==1){contract();return 0;}
        if(argc==2&&std::string_view(argv[1])=="--bent-conversion") {
            zima::kernel::OcctKernel kernel;bent_conversion_contract(kernel);
            std::cout<<"Bent conversion: source updates, independent corrections, persistence, release and sheet states passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--without-oblique-corners") {
            contract(false);
            return 0;
        }
        if(argc<2||argc>5)return 2;
        std::vector<zima::kernel::BodyResult> cache;
        zima::document::PartDocument part;
        try {
            if(std::filesystem::path(argv[1]).extension()==".json") {
                std::ifstream input(argv[1]);
                part=zima::document::PartDocument::from_serialized(nlohmann::json::parse(input));
            } else part=zima::document::PartDocument::load(argv[1],&cache);
        }
        catch(const std::exception&) {
            // Diagnostic fixtures may intentionally carry a stale disposable
            // calculated cache. The authored native model remains the source
            // of truth; rebuild it without accepting that cache.
            cache.clear();part=zima::document::PartDocument::load(argv[1]);
            zima::kernel::OcctKernel regeneration;
            cache=zima::workspace::calculate_part_with_resolved_references(
                regeneration,part);
        }
        if(cache.empty()) {
            zima::kernel::OcctKernel regeneration;
            cache=zima::workspace::calculate_part_with_resolved_references(
                regeneration,part);
        }
        if(argc==3&&(std::string_view(argv[2])=="material-edit-contract"||std::string_view(argv[2])=="material-edit-inherited")) {
            if(std::string_view(argv[2])=="material-edit-inherited")
                for(auto& feature:part.history) {
                    if(feature.feature_kind==document::FeatureKind::SheetFromBody)feature.sheet_from_body.thickness_override=false;
                    if(part.sheet_from_body_child_bound(feature.id)) {
                        if(feature.feature_kind==document::FeatureKind::Bend)feature.bend.thickness_override=false;
                        else if(feature.feature_kind==document::FeatureKind::Flat)feature.flat.thickness_override=false;
                    }
                }
            boundary_material_edit_contract(std::move(part),std::move(cache),
                std::filesystem::path(argv[1]).parent_path()/"material-edit-contract");
            return 0;
        }
        if(argc==3&&std::string_view(argv[2])=="thickness-probe") {
            kernel::OcctKernel engine;
            workspace::Workspace live;const auto id=part.document_id;
            live.add_part(part,cache);
            auto& session=live.open_part(id)->session;
            for(const double thickness:{3.,2.,3.}) {
                auto settings=workspace::file_settings(live,id);
                settings.sheet_metal->thickness_mm=thickness;
                const auto started=std::chrono::steady_clock::now();
                const auto change=workspace::set_file_settings(live,engine,id,settings);
                std::cout<<"requested_thickness="<<thickness<<" calculated="<<change.calculated
                    <<" seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<std::endl;
                const auto& current=session.document();
                for(const auto& parent:current.history)if(parent.feature_kind==document::FeatureKind::SheetFromBody)
                    for(const auto& binding:parent.sheet_from_body.child_bindings)if(!binding.detached) {
                        const auto* child=current.find_container(binding.feature_id);
                        const auto defaults=document::sheet_metal_defaults(current);
                        const double actual=binding.bend?document::resolved_bend_parameters(*child,defaults).thickness:
                            document::flat_thickness(*child,defaults);
                        std::cout<<"child="<<child->name<<" thickness="<<actual<<std::endl;
                        near(actual,thickness,1e-10);
                    }
            }
            return 0;
        }
        if(argc==3&&std::string_view(argv[2])=="overlap-audit") {
            check_independent_overlap(converted_body_shape(part,cache));
            return 0;
        }
        if(argc==3&&std::string_view(argv[2])=="reference-audit") {
            workspace::ReferenceIndex index;
            index.add_geometry(cache.back().mesh.original_references);
            index.add_geometry(part.origin_viewer_mesh().original_references);
            index.add_geometry(part.construction_viewer_mesh().original_references);
            index.add_geometry(part.history_origin_reference_geometry_before({}));
            index.add_geometry(part.body_origin_reference_geometry());
            const auto statuses=workspace::cached_history_placement_reference_status(part,cache);
            for(const auto& feature:part.history) {
                const auto status=statuses.find(feature.id);
                const auto issue=app::feature_reference_issue(feature,part,index,nullptr,
                    status==statuses.end()?nullptr:&status->second);
                if(!issue.empty())std::cout<<"reference_issue="<<feature.name<<" "<<feature.id<<" "<<issue<<std::endl;
            }
            std::ofstream(std::filesystem::path(argv[1]).parent_path()/"reference-audit.json")<<part.serialized().dump(2);
            return 0;
        }
        if(argc==3&&std::string_view(argv[2])=="strict-unfold") {
            part.document_precision["sheet_cut_tolerance"]="0.000001";
            auto unbend=document::PartDocument::create_sketch_container();unbend.feature_kind=document::FeatureKind::Unbend;unbend.sheet_state.all=true;
            part.insert_history_entry(document::PartHistoryKind::Feature,unbend.id);part.history.push_back(unbend);
            kernel::OcctKernel engine;
            cache=workspace::calculate_part_with_resolved_references(engine,part,&cache);
            check(!cache.empty()&&cache.back().calculation_errors.empty(),"Strict Unbend failed");
            part.save(std::filesystem::path(argv[1]).parent_path()/"strict-unfolded.prtz",cache);
            std::cout<<"Strict native Unbend at 1e-6 mm passed"<<std::endl;
            return 0;
        }
        if(argc==3&&std::string_view(argv[2])=="inspect-flat-branches") {
            const auto conversion=std::ranges::find_if(part.history,[](const auto& f){return f.feature_kind==document::FeatureKind::SheetFromBody;});
            check(conversion!=part.history.end(),"Flat branch probe requires a conversion");
            const auto body=part.body_owner_for_object(conversion->id)->scope.id;
            const auto shape=kernel::read_calculated_body_shape(cache.back().body_outputs.at(body));
            std::vector<TopoDS_Shape> solids;
            for(TopExp_Explorer e(shape,TopAbs_SOLID);e.More();e.Next())solids.push_back(e.Current());
            double overlap{};
            for(std::size_t i=0;i<solids.size();++i)for(std::size_t j=i+1;j<solids.size();++j) {
                BRepAlgoAPI_Common common(solids[i],solids[j]);
                check(common.IsDone(),"Branch overlap calculation failed");
                GProp_GProps volume;BRepGProp::VolumeProperties(common.Shape(),volume);
                overlap+=std::abs(volume.Mass());
            }
            std::cout<<std::setprecision(15)<<"branches="<<solids.size()<<" pairwise_overlap_volume="<<overlap<<std::endl;
            return 0;
        }
        if(argc==3&&std::string_view(argv[2])=="convert-box-fixture") {
            double bottom=INFINITY;
            for(const auto& point:cache.back().mesh.vertices)bottom=std::min(bottom,point.z);
            const auto& faces=cache.back().mesh.original_references.triangle_references;
            const auto seed=std::ranges::find_if(faces,[&](const auto& face){return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&std::abs(face.surface->axis.z)>.999999&&std::abs(face.surface->origin.z-bottom)<1e-6;});
            check(seed!=faces.end(),"Box fixture has no planar base");
            kernel::OcctKernel engine;const auto count=kernel::body_calculation_count.load();
            const auto begin=std::chrono::steady_clock::now();
            const auto converted=workspace::prepare_sheet_from_body(part,cache,*seed,2,engine,true,{}, {},diagnostic_preparation());
            const auto end=std::chrono::steady_clock::now();
            std::cout<<"conversion_seconds="<<std::chrono::duration<double>(end-begin).count()<<" body_calculations="<<kernel::body_calculation_count.load()-count<<std::endl;
            converted.document.save(std::filesystem::path(argv[1]).parent_path()/"converted.prtz",converted.calculated);
            std::vector<std::size_t> correction_calculations;
            boundary_graph_correction_contract(converted,engine,&correction_calculations);
            std::cout<<"correction_calculations="<<nlohmann::json(correction_calculations).dump()<<std::endl;
            std::cout<<"Box correction, native persistence, cold regeneration, unfold and release passed"<<std::endl;
            return 0;
        }
        if((argc==4||argc==5)&&std::string_view(argv[2])=="compare-native") {
            std::vector<kernel::BodyResult> other_cache;
            auto other=document::PartDocument::load(argv[3],&other_cache);
            const auto target=[](const document::PartDocument& doc) {
                const auto f=std::ranges::find_if(doc.history,[](const auto& f){return f.feature_kind==document::FeatureKind::SheetFromBody;});
                check(f!=doc.history.end(),"Comparison requires a conversion");
                return doc.body_owner_for_object(f->id)->scope.id;
            };
            const auto body=target(part),other_body=target(other);
            kernel::OcctKernel first_engine,second_engine;
            const auto first_volume=measured_volume(first_engine,cache.back().body_outputs.at(body));
            const auto second_volume=measured_volume(second_engine,other_cache.back().body_outputs.at(other_body));
            std::cout<<std::setprecision(15)<<"baseline_volume="<<first_volume<<" candidate_volume="<<second_volume<<std::endl;
            const auto first_shape=kernel::read_calculated_body_shape(cache.back().body_outputs.at(body));
            const auto second_shape=kernel::read_calculated_body_shape(other_cache.back().body_outputs.at(other_body));
            if(argc==5&&std::string_view(argv[4])=="diagnose") {
                const auto solids=[](const TopoDS_Shape& shape) {
                    std::vector<TopoDS_Shape> result;
                    for(TopExp_Explorer e(shape,TopAbs_SOLID);e.More();e.Next())result.push_back(e.Current());
                    return result;
                };
                const auto first_solids=solids(first_shape),second_solids=solids(second_shape);
                std::cout<<"valid_a="<<BRepCheck_Analyzer(first_shape).IsValid()<<" valid_b="<<BRepCheck_Analyzer(second_shape).IsValid()
                    <<" solids_a="<<first_solids.size()<<" solids_b="<<second_solids.size()<<std::endl;
                for(int which:{0,1,2})for(double fuzzy:{0.,1e-8,1e-7}) {
                    const auto a=which==1?second_shape:first_shape,b=which==0?first_shape:second_shape;
                    NCollection_List<TopoDS_Shape> arguments,tools;arguments.Append(a);tools.Append(b);
                    BRepAlgoAPI_Cut cut;cut.SetArguments(arguments);cut.SetTools(tools);cut.SetFuzzyValue(fuzzy);cut.Build();
                    GProp_GProps properties;if(cut.IsDone())BRepGProp::VolumeProperties(cut.Shape(),properties);
                    std::cout<<"diagnostic_cut="<<which<<" fuzzy="<<fuzzy<<" done="<<cut.IsDone()<<" volume="<<properties.Mass()<<std::endl;
                }
                check(first_solids.size()==second_solids.size(),"Branch solid counts differ");
                std::set<std::size_t> used;
                for(std::size_t index=0;index<first_solids.size();++index) {
                    GProp_GProps first;BRepGProp::VolumeProperties(first_solids[index],first);
                    std::size_t nearest=second_solids.size();double error=INFINITY;
                    for(std::size_t j=0;j<second_solids.size();++j)if(!used.contains(j)) {
                        GProp_GProps second;BRepGProp::VolumeProperties(second_solids[j],second);
                        const double distance=first.CentreOfMass().Distance(second.CentreOfMass());
                        if(distance<error){error=distance;nearest=j;}
                    }
                    check(nearest<second_solids.size(),"No matching diagnostic branch");used.insert(nearest);
                    double delta{};
                    for(bool reverse:{false,true}) {
                        BRepAlgoAPI_Cut cut(reverse?second_solids[nearest]:first_solids[index],reverse?first_solids[index]:second_solids[nearest]);
                        check(cut.IsDone(),"Branch comparison failed");GProp_GProps properties;BRepGProp::VolumeProperties(cut.Shape(),properties);delta+=std::abs(properties.Mass());
                    }
                    std::cout<<"branch="<<index<<" centroid_distance="<<error<<" difference="<<delta<<std::endl;
                    GProp_GProps accurate_a,accurate_b;
                    const auto error_a=BRepGProp::VolumeProperties(first_solids[index],accurate_a,1e-12);
                    const auto error_b=BRepGProp::VolumeProperties(second_solids[nearest],accurate_b,1e-12);
                    double separation{};
                    for(bool reverse:{false,true}) {
                        const auto& from=reverse?second_solids[nearest]:first_solids[index];
                        const auto& to=reverse?first_solids[index]:second_solids[nearest];
                        for(TopExp_Explorer e(from,TopAbs_EDGE);e.More();e.Next()) {
                            BRepAdaptor_Curve curve(TopoDS::Edge(e.Current()));
                            for(int station=0;station<=16;++station) {
                                const auto point=curve.Value(std::lerp(curve.FirstParameter(),curve.LastParameter(),station/16.));
                                BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(point).Vertex(),to);
                                check(distance.IsDone(),"Native boundary distance failed");
                                separation=std::max(separation,distance.Value());
                            }
                        }
                    }
                    std::cout<<"branch_integral_delta="<<accurate_b.Mass()-accurate_a.Mass()<<" gauss_error_a="<<error_a
                        <<" gauss_error_b="<<error_b<<" max_native_edge_sample_distance="<<separation<<std::endl;
                }
                return 0;
            }
            compare_independent_branch_solids(first_shape,second_shape);
            cache=workspace::calculate_part_with_resolved_references(first_engine,part);
            other_cache=workspace::calculate_part_with_resolved_references(second_engine,other);
            near(measured_volume(first_engine,cache.back().body_outputs.at(body)),first_volume,1e-6);
            near(measured_volume(second_engine,other_cache.back().body_outputs.at(other_body)),second_volume,1e-6);
            compare_independent_branch_solids(kernel::read_calculated_body_shape(cache.back().body_outputs.at(body)),
                kernel::read_calculated_body_shape(other_cache.back().body_outputs.at(other_body)));
            std::cout<<"Two-way native difference and cold regeneration passed"<<std::endl;
            return 0;
        }
        if(argc==5&&std::string_view(argv[2])=="trim-copy") {
            const auto retained=static_cast<std::size_t>(std::stoull(argv[3]));
            check(retained<=part.history.size(),
                "Trim-copy cursor exceeds the Part history");
            while(part.history.size()>retained)
                part.erase_history_object(part.history.back().id);
            // The archive may carry intentionally compact lazy boundaries
            // without per-Body outputs.  A trimmed diagnostic fixture must be
            // independently calculated before it is used as a conversion
            // source; resizing that persisted cache can retain an empty Body
            // map and hide the geometry under test.
            zima::kernel::OcctKernel kernel;
            cache=zima::workspace::calculate_part_with_resolved_references(
                kernel,part);
            check(!cache.empty()&&cache.back().calculation_errors.empty(),
                "Trimmed diagnostic source did not regenerate");
            part.save(argv[4],cache);
            std::cout<<"trimmed_features="<<part.history.size()
                <<" output="<<argv[4]<<'\n';
            return 0;
        }
        const std::string_view diagnostic=argc==3?std::string_view(argv[2]):
            std::string_view{};
        if(diagnostic=="boundary-release") {
            const auto parent=std::ranges::find_if(part.history,[](const auto& feature) {
                return feature.feature_kind==document::FeatureKind::SheetFromBody;
            });
            check(parent!=part.history.end(),"Boundary release needs a conversion");
            const auto conversion_id=parent->id;
            workspace::Workspace live;live.add_part(part);
            live.open_part(part.document_id)->session.update_calculated_boundaries(cache);
            kernel::OcctKernel engine;
            check(workspace::explode_sheet_from_body(live,engine,part.document_id,conversion_id),"Boundary release did not commit");
            std::cout<<"Boundary release passed\n";
            return 0;
        }
        if(diagnostic=="boundary-graph") {
            std::filesystem::create_directories("build/sheet-boundary-graph");
            kernel::OcctKernel engine;
            workspace::PartCalculationPolicy policy;policy.publish_complete_history=true;policy.reject_errors=true;
            cache=workspace::calculate_part(engine,part,&cache,policy);
            const auto parent=std::ranges::find_if(part.history,[](const auto& feature) {
                return feature.feature_kind==document::FeatureKind::SheetFromBody;
            });
            check(parent!=part.history.end(),"Boundary experiment needs a conversion");
            const auto conversion_id=parent->id;
            const auto body_id=part.body_owner_for_object(conversion_id)->scope.id;
            const auto volume=measured_volume(engine,cache.back().body_outputs.at(body_id));
            workspace::prepare_sheet_boundary_graph(part,cache,conversion_id);
            std::cout<<"boundary_graph_bytes="<<part.find_container(conversion_id)->sheet_from_body.boundary_graph.size()<<std::endl;
            std::ofstream("build/sheet-boundary-graph/box-boundary-authored.json")<<part.serialized().dump();
            cache=workspace::calculate_part_with_resolved_references(engine,part,&cache,policy);
            check(cache.back().calculation_errors.empty(),"Boundary graph invalidated initial material");
            near(measured_volume(engine,cache.back().body_outputs.at(body_id)),volume,1e-6);
            part.save("build/sheet-boundary-graph/box-boundary.prtz",cache);
            const auto feature=std::ranges::find_if(part.history,[](const auto& row) {
                return row.feature_kind==document::FeatureKind::Bend;
            });
            check(feature!=part.history.end(),"Boundary experiment needs a Bend");
            const auto feature_id=feature->id;
            for(const auto delta:{.25,.5,0.}) {
                auto* current=part.find_container(feature_id);
                auto sketch=std::ranges::find(part.sketches,current->bend.sketch_id,&sketcher::Sketch::id);
                const auto dimension=std::ranges::find(sketch->dimensions,sketch->id+":position:first",&sketcher::SketchDimension::id);
                check(dimension!=sketch->dimensions.end(),"Boundary experiment needs first correction");
                dimension->value=delta;
                const auto solved=sketch->solve().status;
                check(solved!=sketcher::SolveStatus::Conflicting&&solved!=sketcher::SolveStatus::Invalid,"Correction conflict");
                document::prepare_bend_sketches(*current,*sketch,document::sheet_metal_defaults(part));
                const auto start=std::chrono::steady_clock::now();
                cache=workspace::calculate_part_with_resolved_references(engine,part,&cache,policy);
                check(cache.back().calculation_errors.empty(),"Boundary correction failed");
                std::cout<<"correction="<<delta<<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
            }
            const auto base=document::bend_profile_extensions(*part.find_container(feature_id));
            for(const auto delta:{.25,.5,0.}) {
                auto* current=part.find_container(feature_id);
                document::set_bend_profile_extensions(*current,base[0]+delta,base[1]);
                const auto sketch=std::ranges::find(part.sketches,current->bend.sketch_id,&sketcher::Sketch::id);
                document::prepare_bend_sketches(*current,*sketch,document::sheet_metal_defaults(part));
                const auto start=std::chrono::steady_clock::now();
                cache=workspace::calculate_part_with_resolved_references(engine,part,&cache,policy);
                check(cache.back().calculation_errors.empty(),"Boundary end correction failed");
                std::cout<<"end_correction="<<delta<<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
            }
            const auto flat=workspace::prepare_sheet_dxf(part,cache,engine);
            std::cout<<"boundary_graph_unfold_volume="<<flat.volume<<std::endl;
            {
                auto* current=part.find_container(feature_id);
                document::set_bend_profile_extensions(*current,base[0]+.35,base[1]);
                const auto sketch=std::ranges::find(part.sketches,current->bend.sketch_id,&sketcher::Sketch::id);
                document::prepare_bend_sketches(*current,*sketch,document::sheet_metal_defaults(part));
                cache=workspace::calculate_part_with_resolved_references(engine,part,&cache,policy);
                const auto before_release=measured_volume(engine,cache.back().body_outputs.at(body_id));
                kernel::OcctKernel boundary_engine;
                cache=workspace::sheet_from_body_release_inputs(part,boundary_engine);
                check(workspace::release_sheet_from_body_bindings(part,conversion_id,&cache),"Boundary release failed");
                kernel::OcctKernel released;
                const auto result=workspace::calculate_part_with_resolved_references(released,part,nullptr,policy);
                check(result.back().calculation_errors.empty(),"Released boundary graph did not regenerate");
                near(measured_volume(released,result.back().body_outputs.at(body_id)),before_release,1e-6);
                std::cout<<"boundary_graph_release=passed"<<std::endl;
            }
            return 0;
        }
        if(diagnostic=="rebuild-conversion") {
            const auto parent=std::ranges::find_if(part.history,[](const auto& f){
                return f.feature_kind==document::FeatureKind::SheetFromBody;});
            check(parent!=part.history.end(),"Diagnostic has no Sheet from Body");
            const auto definition=parent->sheet_from_body;
            const auto id=parent->id;
            std::vector<kernel::FaceReference> included;
            for(const auto& binding:definition.included_faces)included.push_back(binding.reference);
            kernel::OcctKernel engine;
            cache=workspace::calculate_part_with_resolved_references(engine,part);
            auto selected=definition.source_face.reference;
            for(const auto& boundary:cache) {
                const auto resolve=[&](const auto& faces) {
                    for(const auto& face:faces)if(face.owner_id==selected.owner_id&&
                        face.semantic_key==selected.semantic_key&&face.surface)selected=face;
                };
                resolve(boundary.mesh.triangle_references);
                resolve(boundary.mesh.original_references.triangle_references);
            }
            const auto started=std::chrono::steady_clock::now();
            const auto calculations=kernel::body_calculation_count.load();
            const auto rebuilt=workspace::prepare_edited_sheet_from_body(part,cache,id,
                selected,definition.thickness,engine,
                definition.thickness_override,included,definition.rip_sketches,diagnostic_preparation());
            std::cout<<"conversion_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()
                <<" body_calculations="<<kernel::body_calculation_count.load()-calculations<<std::endl;
            const auto output=std::filesystem::path(argv[1]).parent_path()/"conversion-rebuilt.prtz";
            rebuilt.document.save(output,rebuilt.calculated);
            for(const auto& f:rebuilt.document.history)if(f.feature_kind==document::FeatureKind::Bend) {
                const auto extensions=document::bend_profile_extensions(f);
                std::cout<<f.name<<" extensions="<<extensions[0]<<','<<extensions[1]<<'\n';
            }
            std::cout<<"rebuilt_conversion="<<output<<'\n';return 0;
        }
        if(diagnostic=="bend-corners") {
            const auto defaults=document::sheet_metal_defaults(part);
            for(const auto& feature:part.history) {
                if(feature.feature_kind!=document::FeatureKind::Bend)continue;
                const auto sketch=std::ranges::find(part.sketches,feature.bend.sketch_id,&sketcher::Sketch::id);
                check(sketch!=part.sketches.end(),"Bend diagnostic lost its authored Sketch");
                const auto preview=document::bend_preview(feature,*sketch,defaults);
                const auto material=document::bend_material_definition(feature,*sketch,defaults);
                const auto point=[](auto p){std::cout<<' '<<p.x<<' '<<p.y<<' '<<p.z;};
                std::cout<<"bend "<<feature.name<<" origin";point(material.origin);
                std::cout<<" along";point(material.along);std::cout<<" radial";point(material.radial);
                std::cout<<" tangent";point(material.tangent);std::cout<<'\n';
                for(const auto& edge:preview.edges) {
                    if(edge.reference.semantic_key.find("inner-first")==std::string::npos&&
                       edge.reference.semantic_key.find("inner-last")==std::string::npos)continue;
                    std::cout<<edge.reference.semantic_key;
                    for(const auto index:{std::size_t{0},edge.points.size()/2,edge.points.size()-1})point(edge.points[index]);
                    std::cout<<'\n';
                }
            }
            return 0;
        }
        if(diagnostic=="verify-bend-corners") {
            kernel::OcctKernel engine;
            workspace::PartCalculationPolicy policy;policy.reject_errors=true;
            auto calculated=workspace::calculate_part_with_resolved_references(engine,part,nullptr,policy);
            const auto original=part.serialized();
            struct End {kernel::SheetMaterialDefinition material;std::vector<kernel::Vec3> points;std::string owner;bool outer;};
            const auto distance=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
            const auto verify=[&](const auto& model) {
                std::vector<End> ends;
                for(const auto& f:model.history) {
                    if(f.feature_kind!=document::FeatureKind::Bend)continue;
                    const auto& s=*std::ranges::find(model.sketches,f.bend.sketch_id,&sketcher::Sketch::id);
                    const auto m=document::bend_material_definition(f,s,document::sheet_metal_defaults(model));
                    const auto preview=document::bend_preview(f,s,document::sheet_metal_defaults(model));
                    for(std::size_t end=0;end<2;++end)if(f.bend.corner[end])for(bool outer:{false,true}) {
                        const auto edge=std::ranges::find_if(preview.edges,[&](const auto& e){
                            return e.reference.semantic_key.find(outer?(end?"outer-last":"outer-first"):
                                (end?"inner-last":"inner-first"))!=std::string::npos;});
                        check(edge!=preview.edges.end(),"Closing Bend has no authored corner wire");
                        ends.push_back({m,edge->points,f.id,outer});
                    }
                }
                unsigned pairs{};double residual{};
                for(std::size_t i=0;i<ends.size();++i)for(std::size_t j=i+1;j<ends.size();++j) {
                    const auto& a=ends[i];const auto& b=ends[j];
                    if(a.owner==b.owner||a.outer!=b.outer||distance(a.points.front(),b.points.front())>1e-5||
                        distance(a.points.back(),b.points.back())>1e-5)continue;
                    for(const auto* e:{&a,&b})for(const auto point:e->points) {
                        const auto& other=e==&a?b:a;
                        const auto coordinates=kernel::sheet_material::coordinates(other.material,point);
                        residual=std::max(residual,std::abs(coordinates.depth+(other.outer?0.:other.material.thickness)));
                    }
                    ++pairs;
                }
                check(pairs>0&&residual<1e-6,"Bend corner misses the adjacent analytical cylinder");
                if(const auto* expected=std::getenv("ZIMA_EXPECT_BEND_PAIRS"))
                    check(pairs==std::stoul(expected),"Bend corner verification omitted an expected meeting pair");
                std::cout<<"meeting_pairs="<<pairs<<" cylinder_residual="<<residual<<'\n';
            };
            verify(part);
            // Complete the disabled corner choices only in this isolated test
            // variant; the saved user's definition remains untouched.
            for(auto& f:part.history)if(f.feature_kind==document::FeatureKind::Bend)f.bend.corner={true,true};
            calculated=workspace::calculate_part_with_resolved_references(engine,part,&calculated,policy);
            verify(part);
            const auto path=std::filesystem::path(argv[1]).parent_path()/"POKUS4-corners-verified.prtz";
            part.save(path,calculated);auto reopened=document::PartDocument::load(path);
            check(reopened.serialized()==part.serialized(),"Closing corners changed on native reopen");
            const auto cold=workspace::calculate_part_with_resolved_references(engine,reopened,nullptr,policy);
            verify(reopened);
            check(cold.back().calculation_errors.empty()&&cold.back().has_solid(),"Closing corners lost their cold solid");
            std::cout<<"cold_regeneration=passed output="<<path<<'\n';return 0;
        }
        if(diagnostic=="cache-boundaries") {
            for(std::size_t index=0;index<cache.size();++index) {
                std::cout<<"boundary["<<index<<"] outputs=";
                for(const auto& [body,output]:cache[index].body_outputs)
                    std::cout<<body<<":faces="
                        <<output->mesh.triangle_references.size()<<',';
                std::cout<<'\n';
            }
            return 0;
        }
        if(diagnostic=="flat-overlaps") {
            kernel::OcctKernel engine;
            std::vector<std::pair<std::string,kernel::BodyResult>> flats;
            const auto defaults=document::sheet_metal_defaults(part);
            for(const auto& feature:part.history) {
                if(feature.feature_kind!=document::FeatureKind::Flat)continue;
                const auto sketch=std::ranges::find(part.sketches,
                    feature.flat.sketch_id,&sketcher::Sketch::id);
                check(sketch!=part.sketches.end(),"Flat overlap diagnostic lost its Sketch");
                auto body=engine.evaluate_history({{feature.id,
                    document::flat_request(feature,*sketch,defaults)}}).back();
                engine.ensure_body_properties(body);
                flats.emplace_back(feature.name,std::move(body));
            }
            std::size_t overlaps{};
            for(std::size_t i=0;i<flats.size();++i)for(std::size_t j=i+1;j<flats.size();++j) {
                auto difference=engine.subtract_bodies(flats[i].second,flats[j].second,{},{},1e-7);
                engine.ensure_body_properties(difference);
                const auto overlap=flats[i].second.volume-difference.volume;
                if(overlap>1e-6) {
                    ++overlaps;
                    std::cout<<flats[i].first<<" / "<<flats[j].first<<" overlap_mm3="
                        <<std::setprecision(15)<<overlap<<'\n';
                }
            }
            std::cout<<"flat_overlap_pairs="<<overlaps<<'\n';
            return overlaps?1:0;
        }
        if(diagnostic=="flat-profiles") {
            for(const auto& feature:part.history) {
                if(feature.feature_kind!=document::FeatureKind::Flat)continue;
                const auto sketch=std::ranges::find(part.sketches,
                    feature.flat.sketch_id,&sketcher::Sketch::id);
                if(sketch==part.sketches.end())continue;
                std::cout<<"flat="<<feature.name<<':'<<feature.id<<'\n';
                for(const auto& segment:sketch->segments) {
                    if(segment.construction)continue;
                    const auto* first=sketch->find_point(
                        segment.first_point_id);
                    const auto* last=sketch->find_point(
                        segment.second_point_id);
                    if(!first||!last)continue;
                    const auto a=sketch->world_point(first->x,first->y);
                    const auto b=sketch->world_point(last->x,last->y);
                    std::cout<<"  "<<a.x<<','<<a.y<<','<<a.z<<" -> "
                        <<b.x<<','<<b.y<<','<<b.z<<'\n';
                }
            }
            return 0;
        }
        if(diagnostic=="bend-inner-gaps") {
            struct BendEndCurve {
                std::string owner;
                std::string role;
                std::vector<zima::kernel::Vec3> points;
            };
            std::vector<BendEndCurve> end_curves;
            const auto defaults=zima::document::sheet_metal_defaults(part);
            for(const auto& feature:part.history) {
                if(feature.feature_kind!=zima::document::FeatureKind::Bend)
                    continue;
                const auto sketch=std::ranges::find(part.sketches,
                    feature.bend.sketch_id,&zima::sketcher::Sketch::id);
                check(sketch!=part.sketches.end(),
                    "Diagnostic Bend lost its profile Sketch");
                const auto preview=zima::document::bend_preview(
                    feature,*sketch,defaults);
                for(const auto& edge:preview.edges)
                    for(const auto* role:{"outer-first","outer-last",
                            "inner-first","inner-last"})
                        if(edge.reference.semantic_key.find(role)!=
                                std::string::npos)
                            end_curves.push_back({feature.id,role,edge.points});
            }
            const auto point_distance=[](const auto& a,const auto& b) {
                return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z);
            };
            const auto curve_gap=[&](const auto& a,const auto& b) {
                double result{};
                for(const auto* first:{&a,&b}) {
                    const auto* second=first==&a?&b:&a;
                    for(const auto& point:*first) {
                        double nearest=INFINITY;
                        for(const auto& other:*second)
                            nearest=std::min(nearest,
                                point_distance(point,other));
                        result=std::max(result,nearest);
                    }
                }
                return result;
            };
            for(const auto& curve:end_curves) {
                double nearest=INFINITY;
                double endpoint_nearest=INFINITY;
                double startpoint_nearest=INFINITY;
                std::string nearest_owner;
                for(const auto& other:end_curves)
                    if(other.owner!=curve.owner&&
                            other.role.starts_with(
                                curve.role.starts_with("outer")?
                                    "outer":"inner")) {
                        const double gap=curve_gap(curve.points,other.points);
                        if(gap<nearest) {
                            nearest=gap;
                            nearest_owner=other.owner;
                        }
                        if(!curve.points.empty()&&!other.points.empty())
                            startpoint_nearest=std::min(startpoint_nearest,
                                point_distance(curve.points.front(),
                                    other.points.front()));
                        if(!curve.points.empty()&&!other.points.empty())
                            endpoint_nearest=std::min(endpoint_nearest,
                                point_distance(curve.points.back(),
                                    other.points.back()));
                    }
                std::cout<<"bend_inner="<<curve.owner<<':'<<curve.role
                    <<" nearest="<<nearest
                    <<" startpoint_nearest="<<startpoint_nearest
                    <<" endpoint_nearest="<<endpoint_nearest
                    <<" other="<<nearest_owner<<'\n';
            }
            return 0;
        }
        if(diagnostic=="warm-unbend") {
            zima::kernel::OcctKernel kernel;
            zima::workspace::Workspace live;
            const auto document_id=part.document_id;
            cache=zima::workspace::calculate_part_with_resolved_references(
                kernel,part,&cache);
            live.add_part(part,cache);
            auto feature=zima::document::PartDocument::
                create_sketch_container();
            feature.feature_kind=zima::document::FeatureKind::Unbend;
            feature.name="Unbend performance probe";
            feature.sheet_state.all=true;
            const auto started=std::chrono::steady_clock::now();
            check(zima::workspace::commit_sheet_state(
                    live,kernel,document_id,std::move(feature)),
                "Unbend performance probe did not commit");
            const auto milliseconds=std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-started).count();
            const auto& session=live.open_part(document_id)->session;
            std::cout<<"unbend milliseconds="<<milliseconds
                <<" operations="<<session.document().history.size()
                <<" errors="<<session.calculated_boundaries().back().
                    calculation_errors.size()<<'\n';
            return 0;
        }
        if(diagnostic=="warm-sheet-roundtrip") {
            zima::kernel::OcctKernel kernel;
            zima::workspace::Workspace live;
            const auto document_id=part.document_id;
            cache=zima::workspace::calculate_part_with_resolved_references(
                kernel,part,&cache);
            live.add_part(part,cache);
            std::vector<zima::document::HistoryContainer> authored_bends;
            for(const auto& candidate:part.history)
                if(candidate.feature_kind==zima::document::FeatureKind::Bend)
                    authored_bends.push_back(candidate);
            const auto bend_definition_unchanged=[](const auto* retained,
                    const auto& authored) {
                if(!retained)return false;
                const auto& current=retained->bend;
                const auto& original=authored.bend;
                return retained->id==authored.id&&
                    retained->feature_id==authored.feature_id&&
                    retained->feature_parent_id==authored.feature_parent_id&&
                    retained->feature_kind==authored.feature_kind&&
                    retained->container_origin==authored.container_origin&&
                    current.corner==original.corner&&
                    current.sketch_id==original.sketch_id&&
                    current.sheet_attachment==original.sheet_attachment&&
                    current.radius==original.radius&&
                    current.angle_degrees==original.angle_degrees&&
                    current.thickness==original.thickness&&
                    current.k_factor==original.k_factor&&
                    current.thickness_override==original.thickness_override&&
                    current.k_factor_override==original.k_factor_override&&
                    current.radius_follows_thickness==
                        original.radius_follows_thickness&&
                    zima::document::bend_profile_extensions(*retained)==
                        zima::document::bend_profile_extensions(authored)&&
                    retained->placement.references==
                        authored.placement.references;
            };
            const auto change_state=[&](zima::document::FeatureKind kind,
                    const char* name) {
                auto feature=zima::document::PartDocument::
                    create_sketch_container();
                feature.feature_kind=kind;
                feature.name=name;
                feature.sheet_state.all=true;
                const auto started=std::chrono::steady_clock::now();
                check(zima::workspace::commit_sheet_state(
                        live,kernel,document_id,std::move(feature)),
                    "Sheet-state round trip did not commit");
                return std::chrono::duration<double,std::milli>(
                    std::chrono::steady_clock::now()-started).count();
            };
            const double unbend_ms=change_state(
                zima::document::FeatureKind::Unbend,
                "Unbend round-trip probe");
            const double bend_back_ms=change_state(
                zima::document::FeatureKind::BendBack,
                "Bend Back round-trip probe");
            const auto& session=live.open_part(document_id)->session;
            check(session.calculated_boundaries().back().calculation_errors.
                    empty(),
                "Sheet-state round trip produced a calculation error");
            for(const auto& authored:authored_bends) {
                const auto* retained=session.document().find_container(
                    authored.id);
                check(bend_definition_unchanged(retained,authored),
                    "Sheet-state round trip changed an authored Bend");
            }
            const auto serialized=session.document().serialized(
                session.calculated_boundaries());
            auto reopened=zima::document::PartDocument::from_serialized(
                serialized);
            zima::kernel::OcctKernel cold_kernel;
            const auto cold=zima::workspace::
                calculate_part_with_resolved_references(cold_kernel,reopened);
            check(!cold.empty()&&cold.back().calculation_errors.empty(),
                "Sheet-state round trip failed cold native regeneration");
            for(const auto& authored:authored_bends) {
                const auto* retained=reopened.find_container(authored.id);
                check(bend_definition_unchanged(retained,authored),
                    "Native reopen changed an authored Bend");
            }
            std::cout<<"unbend_ms="<<unbend_ms
                <<" bend_back_ms="<<bend_back_ms
                <<" bends="<<authored_bends.size()
                <<" operations="<<session.document().history.size()
                <<" cold_errors="<<cold.back().calculation_errors.size()
                <<'\n';
            return 0;
        }
        const bool warm_delete=diagnostic.starts_with("warm-delete-name=");
        if(diagnostic.starts_with("delete-name=")||warm_delete) {
            const std::string name(diagnostic.substr(
                warm_delete?17:12));
            const auto feature=std::ranges::find(part.history,name,
                &zima::document::HistoryContainer::name);
            check(feature!=part.history.end(),
                "Requested diagnostic deletion feature is unavailable");
            const auto feature_id=feature->id;
            zima::kernel::OcctKernel kernel;
            zima::workspace::Workspace live;
            const auto document_id=part.document_id;
            if(warm_delete)
                cache=zima::workspace::calculate_part_with_resolved_references(
                    kernel,part,&cache);
            live.add_part(part,cache);
            const auto plan=zima::workspace::plan_history_deletion(
                part,feature_id);
            const auto started=std::chrono::steady_clock::now();
            zima::workspace::delete_part_history(
                live,document_id,kernel,feature_id);
            const auto milliseconds=std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-started).count();
            const auto& session=live.open_part(document_id)->session;
            std::cout<<"delete_name="<<name
                <<" milliseconds="<<milliseconds
                <<" affected="<<plan.affected.size()
                <<" unresolved="<<session.document().removed_reference_states.size()
                <<" errors="<<session.calculated_boundaries().back().calculation_errors.size()
                <<'\n';
            for(const auto& id:plan.affected) {
                const auto* retained=session.document().find_container(id);
                std::cout<<"affected_id="<<id
                    <<" name="<<(retained?retained->name:std::string{"<missing>"})
                    <<'\n';
            }
            return 0;
        }
        std::cout<<"Part "<<part.name<<" features="<<part.history.size()<<" bodies="<<part.body_history.bodies().size()<<" cached="<<cache.size()<<'\n';
        const auto diagnostic_geometry=
            zima::workspace::construction_reference_source_geometry(cache);
        for(std::size_t index=0;index<part.history.size();++index) {
            const auto& feature=part.history[index];
            std::cout<<"history["<<index<<"] kind="<<static_cast<int>(feature.feature_kind)
                <<" name="<<feature.name<<" id="<<feature.id;
            if(feature.feature_kind==zima::document::FeatureKind::Bend) {
                const auto extensions=
                    zima::document::bend_profile_extensions(feature);
                std::cout<<" attached="<<feature.bend.sheet_attachment
                    <<" radius="<<feature.bend.radius
                    <<" angle="<<feature.bend.angle_degrees
                    <<" corner="<<feature.bend.corner[0]<<','
                    <<feature.bend.corner[1]
                    <<" extensions="<<extensions[0]<<','
                    <<extensions[1];
            }
            if(feature.feature_kind==zima::document::FeatureKind::Fillet)
                {std::cout<<" radius="<<feature.edge_treatment.primary_size
                    <<" routes=";
                for(const auto& route:feature.edge_treatment.routes)
                    std::cout<<route.size()<<',';}
            if(feature.feature_kind==zima::document::FeatureKind::Flat)
                std::cout<<" attached="<<feature.flat.sheet_attachment;
            if(!feature.placement.references.empty())
                std::cout<<" source="<<feature.placement.references.front().owner_id<<":"
                    <<feature.placement.references.front().semantic_key;
            if(feature.feature_kind==zima::document::FeatureKind::Bend&&
                    feature.bend.sheet_attachment&&feature.placement.references.size()==3) {
                const auto& source=feature.placement.references.front();
                const auto edge=std::ranges::find_if(diagnostic_geometry.edges,
                    [&](const auto& candidate) {
                        return candidate.reference.owner_id==source.owner_id&&
                            candidate.reference.semantic_key==source.semantic_key&&
                            candidate.reference.instance_path==source.instance_path;
                    });
                const auto& anchor=feature.placement.references[2];
                std::cout<<" anchor="<<anchor.owner_id<<":"<<anchor.semantic_key;
                if(edge!=diagnostic_geometry.edges.end()) {
                    std::cout<<" endpoints=";
                    for(std::size_t endpoint=0;
                            endpoint<edge->edge_treatment_endpoint_references.size();++endpoint) {
                        const auto& reference=edge->edge_treatment_endpoint_references[endpoint];
                        std::cout<<'['<<reference.owner_id<<':'<<reference.semantic_key;
                        if(endpoint<edge->points.size())std::cout<<" @"<<edge->points[endpoint].x
                            <<','<<edge->points[endpoint].y<<','<<edge->points[endpoint].z;
                        std::cout<<']';
                    }
                } else std::cout<<" edge=missing";
            }
            if(feature.feature_kind==zima::document::FeatureKind::Flat&&
                    feature.flat.sheet_attachment&&!feature.placement.references.empty()) {
                const auto& source=feature.placement.references.front();
                const auto edge=std::ranges::find_if(diagnostic_geometry.edges,
                    [&](const auto& candidate) {
                        return candidate.reference.owner_id==source.owner_id&&
                            candidate.reference.semantic_key==source.semantic_key&&
                            candidate.reference.instance_path==source.instance_path;
                    });
                if(edge!=diagnostic_geometry.edges.end()) {
                    std::cout<<" roles=";
                    for(const auto& face:edge->edge_treatment_side_references)
                        std::cout<<static_cast<int>(face.sheet_role)<<',';
                } else std::cout<<" edge=missing";
            }
            std::cout<<'\n';
        }
        if(argc==3&&std::string_view(argv[2]).starts_with("cursor=")) {
            const auto cursor=static_cast<std::size_t>(std::stoull(
                std::string(std::string_view(argv[2]).substr(7))));
            check(cursor<=part.history.size(),"Requested diagnostic history cursor is unavailable");
            for(std::size_t index=cursor;index<part.history.size();++index)
                part.history[index].suppressed=true;
            part.set_history_cursor(cursor);
            zima::kernel::OcctKernel cold;
            const auto calculated=zima::workspace::calculate_part_with_resolved_references(
                cold,part);
            if(!calculated.empty())for(const auto& [owner,error]:
                    calculated.back().calculation_errors) {
                std::cout<<"calculation_error owner="<<owner<<" message="<<error<<'\n';
                const auto* feature=part.find_container(owner);
                if(feature&&feature->feature_kind==zima::document::FeatureKind::Flat) {
                    const auto sketch=std::ranges::find(part.sketches,
                        feature->flat.sketch_id,&zima::sketcher::Sketch::id);
                    if(sketch!=part.sketches.end()) {
                        for(const auto& reference:sketch->external_references)
                            if(reference.id.starts_with(sketch->id+":flat-attachment:"))
                                std::cout<<"  reference="<<reference.id<<" source="
                                    <<reference.source_semantic_key<<" point="
                                    <<(reference.cached_points.empty()?999:reference.cached_points.front()[0])
                                    <<','<<(reference.cached_points.empty()?999:reference.cached_points.front()[1])<<'\n';
                        for(const auto& constraint:sketch->constraints)
                            if(constraint.kind==zima::sketcher::ConstraintKind::PointReference) {
                                const auto* point=sketch->find_point(constraint.first_point_id);
                                std::cout<<"  binding="<<constraint.second_point_id<<" native="
                                    <<constraint.first_point_id<<" point="<<(point?point->x:999)
                                    <<','<<(point?point->y:999)<<'\n';
                            }
                    }
                }
            }
            check(!calculated.empty()&&calculated.back().calculation_errors.empty(),
                "Diagnostic history cursor failed");
            std::cout<<"cursor="<<cursor<<" regeneration=passed\n";
            return 0;
        }
        if(argc>=3) {
            const auto before=part.serialized();zima::kernel::OcctKernel kernel;
            if(std::filesystem::path(argv[2]).extension()==".prtz") {
                std::string_view selector=argc>=4?std::string_view(argv[3]):
                    std::string_view{};
                if(selector.starts_with("history=")) {
                    const auto separator=selector.find(',');
                    check(separator!=std::string_view::npos,
                        "History selector requires a face selector");
                    const auto retained=static_cast<std::size_t>(std::stoull(
                        std::string(selector.substr(8,separator-8))));
                    check(retained<=part.history.size()&&retained<=cache.size(),
                        "Requested source history boundary is unavailable");
                    while(part.history.size()>retained)
                        part.erase_history_object(part.history.back().id);
                    cache.resize(retained);
                    selector=selector.substr(separator+1);
                }
                const bool same_body=selector=="same-body"||
                    selector.starts_with("same-body-face=");
                std::string target;if(same_body)target=part.body_history.order().front();
                else for(const auto& body:part.body_history.bodies())if(body.entries.empty()){target=body.scope.id;break;}
                if(target.empty())target=part.body_history.create_body("Conversion verification");
                if(!target.empty()){part.body_history.move_body(target,part.body_history.order().size()-1);part.body_history.activate(target);}
                const auto& mesh=cache.back().body_outputs.at(part.body_history.order().front())->mesh;
                const auto& seed_faces=mesh.original_references.triangle_references;
                auto first=same_body?std::ranges::find_if(seed_faces,[&](const auto& face){
                    return face.surface&&face.surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane&&
                        face.surface->axis.z<-.99&&!face.surface->reversed&&
                        std::ranges::find(mesh.triangle_references,face)!=
                            mesh.triangle_references.end();
                }):std::ranges::max_element(seed_faces,{},[](const auto& face){return face.surface&&face.surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane?face.measured_area.value_or(0):0;});
                if(selector.starts_with("face=")||
                        selector.starts_with("same-body-face=")) {
                    std::map<std::string,const zima::kernel::FaceReference*> indexed;
                    std::set<std::string> current;
                    for(const auto& face:mesh.triangle_references)
                        current.insert(face.owner_id+":"+face.semantic_key);
                    for(const auto& face:seed_faces) {
                        const auto identity=face.owner_id+":"+face.semantic_key;
                        if(current.contains(identity))indexed.emplace(identity,&face);
                    }
                    const auto separator=selector.find('=');
                    const auto requested=static_cast<std::size_t>(std::stoull(
                        std::string(selector.substr(separator+1))));
                    check(requested<indexed.size(),"Requested diagnostic face is unavailable");
                    const auto selected=std::next(indexed.begin(),static_cast<std::ptrdiff_t>(requested))->second;
                    first=std::ranges::find(seed_faces,*selected);
                }
                check(first!=seed_faces.end(),"Fixture lacks the requested planar branch seed");
                const double thickness=argc==5?std::stod(argv[4]):same_body?
                    zima::document::sheet_metal_defaults(part).thickness_mm.value_or(1.):
                    zima::workspace::suggest_sheet_thickness(mesh,*first);
                std::cout<<"seed="<<first->semantic_key<<" thickness="<<thickness;
                if(first->surface)std::cout<<" kind="<<int(first->surface->kind)
                    <<" p="<<first->surface->origin.x<<','<<first->surface->origin.y<<','<<first->surface->origin.z
                    <<" axis="<<first->surface->axis.x<<','<<first->surface->axis.y<<','<<first->surface->axis.z
                    <<" reversed="<<first->surface->reversed;
                std::cout<<std::endl;
                const auto started=std::chrono::steady_clock::now();
                const auto converted=zima::workspace::prepare_sheet_from_body(part,cache,*first,thickness,kernel);
                converted.document.save(argv[2],converted.calculated);
                std::size_t lines=0,arcs=0,circles=0,splines=0;for(const auto& sketch:converted.document.sketches)if(std::ranges::find(converted.created,sketch.owner_container_id)!=converted.created.end()){lines+=sketch.segments.size();arcs+=sketch.arcs.size();circles+=sketch.circles.size();splines+=sketch.bsplines.size();}
                std::cout<<"Created="<<converted.created.size()<<" skipped="<<converted.skipped<<" lines="<<lines<<" arcs="<<arcs<<" circles="<<circles<<" splines="<<splines
                    <<" seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<std::endl;
                auto reopened=zima::document::PartDocument::load(argv[2]);zima::kernel::OcctKernel cold;
                const auto regenerated=zima::workspace::calculate_part_with_resolved_references(cold,reopened);
                check(regenerated.back().calculation_errors.empty(),"Converted fixture failed cold regeneration");
                const auto volume=measured_volume(kernel,converted.calculated.back().body_outputs.at(target));
                near(measured_volume(cold,regenerated.back().body_outputs.at(target)),volume,.001);
                if(same_body) {
                    reopened.history.front().feature.sides[0].length+=10;
                    const auto independent=zima::workspace::calculate_part_with_resolved_references(cold,reopened);
                    near(measured_volume(cold,independent.back().body_outputs.at(target)),volume,.001);
                }
                std::cout<<std::setprecision(12)<<"source_volume="
                    <<measured_volume(kernel,cache.back().body_outputs.at(part.body_history.order().front()))
                    <<" converted_volume="<<volume<<" cold_regeneration=passed\n";
                return 0;
            }
            const auto result=zima::workspace::prepare_sheet_dxf(part,cache,kernel);
            if(before!=part.serialized())throw std::runtime_error("Sheet DXF changed its input document");
            zima::interchange::export_dxf(argv[2],result.contour,result.export_options);
            std::cout<<"Exported contour lines="<<result.contour.segments.size()<<" arcs="<<result.contour.arcs.size()<<" circles="<<result.contour.circles.size()<<" splines="<<result.contour.bsplines.size()<<" volume="<<result.volume<<'\n';return 0;
        }
        const auto& mesh=cache.back().mesh;
        const auto& packet=mesh;
        const auto face_key=[](const auto& face){return face.owner_id+":"+face.semantic_key;};
        std::map<std::string,zima::kernel::FaceReference> faces;
        for(const auto& face:packet.triangle_references)faces.emplace(face_key(face),face);
        for(const auto& face:packet.original_references.triangle_references)
            if(faces.contains(face_key(face)))faces[face_key(face)]=face;
        std::map<std::string,std::size_t> face_indices;
        std::size_t face_index=0;
        for(const auto& [key,face]:faces) {
            face_indices.emplace(key,face_index);
            std::cout<<"face["<<face_index++<<"] key="<<face.semantic_key;
            if(face.surface){const auto& s=*face.surface;std::cout<<" kind="<<int(s.kind)<<" r="<<s.radius<<" p="<<s.origin.x<<","<<s.origin.y<<","<<s.origin.z<<" axis="<<s.axis.x<<","<<s.axis.y<<","<<s.axis.z<<" reversed="<<s.reversed;}
            if(face.measured_area)std::cout<<" area="<<*face.measured_area;
            std::cout<<'\n';
        }
        std::cout<<"edges="<<packet.edges.size()<<'\n';
        if(std::getenv("ZIMA_CPP_SHEET_FRAGMENT_PROFILE")) {
            std::size_t fragment_index{};
            for(const auto& face:
                    packet.original_references.triangle_references) {
                std::cout<<"fragment["<<fragment_index++<<"] key="
                    <<face.semantic_key;
                if(face.surface) {
                    const auto& s=*face.surface;
                    std::cout<<" kind="<<int(s.kind)
                        <<" r="<<s.radius
                        <<" p="<<s.origin.x<<','<<s.origin.y<<','
                        <<s.origin.z
                        <<" axis="<<s.axis.x<<','<<s.axis.y<<','
                        <<s.axis.z
                        <<" reversed="<<s.reversed;
                }
                std::cout<<'\n';
            }
        }
        std::size_t adjacent=0;for(const auto& edge:mesh.edges)if(!edge.edge_treatment_side_references.empty())++adjacent;
        std::cout<<"body edges="<<mesh.edges.size()<<" with adjacency="<<adjacent<<'\n';
        const auto surface_normal=[](const zima::kernel::FaceReference& face,const zima::kernel::Vec3& at) {
            auto result=face.surface->axis;
            if(face.surface->kind==zima::kernel::SurfaceGeometry::Kind::Cylinder) {
                const auto delta=zima::kernel::sheet_material::sub(at,face.surface->origin);
                result=zima::kernel::sheet_material::unit(zima::kernel::sheet_material::sub(delta,
                    zima::kernel::sheet_material::mul(face.surface->axis,
                        zima::kernel::sheet_material::dot(delta,face.surface->axis))));
            }
            return zima::kernel::sheet_material::mul(result,face.surface->reversed?-1:1);
        };
        std::size_t edge_index=0;
        for(const auto& edge:mesh.edges) {
            if(edge.edge_treatment_side_references.empty())continue;
            std::cout<<"edge["<<edge_index++<<"] faces=";
            for(const auto& face:edge.edge_treatment_side_references) {
                const auto found=face_indices.find(face_key(face));
                if(found!=face_indices.end())std::cout<<found->second<<' ';
                else std::cout<<"? ";
            }
            if(edge.points.size()>=2)std::cout<<" a="<<edge.points.front().x<<','<<edge.points.front().y<<','<<edge.points.front().z
                <<" b="<<edge.points.back().x<<','<<edge.points.back().y<<','<<edge.points.back().z;
            if(edge.points.size()>=2&&edge.edge_treatment_side_references.size()==2&&
                    edge.edge_treatment_side_references[0].surface&&edge.edge_treatment_side_references[1].surface) {
                const auto at=edge.points[edge.points.size()/2];
                std::cout<<" tangent_dot="<<zima::kernel::sheet_material::dot(
                    surface_normal(edge.edge_treatment_side_references[0],at),
                    surface_normal(edge.edge_treatment_side_references[1],at));
            }
            std::cout<<'\n';
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
