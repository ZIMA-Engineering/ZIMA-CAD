#include <zima/document/part_document.hpp>
#include <zima/document/feature_parameter_dimensions.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <zima/workspace/flat_operations.hpp>
#include <zima/workspace/primitive_operations.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/sheet_state_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/workspace.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool value,const char* message) { if(!value)throw std::runtime_error(message); }
double analyzed_volume(const kernel::OcctKernel& kernel,kernel::BodyResult body) {
    kernel.ensure_body_properties(body);
    return body.volume;
}
double distance(kernel::Vec3 a,kernel::Vec3 b) {
    return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z);
}
kernel::Vec3 unit(kernel::Vec3 value) {
    const double length=std::hypot(std::hypot(value.x,value.y),value.z);
    check(length>1e-12,"Cannot normalize a zero-length test vector");
    return {value.x/length,value.y/length,value.z/length};
}
double dot(kernel::Vec3 a,kernel::Vec3 b) {
    return a.x*b.x+a.y*b.y+a.z*b.z;
}
void verify_join(const document::PartDocument& part,const document::HistoryContainer& feature,
        const kernel::ViewerReferenceGeometry& geometry) {
    const auto preview=part.primitive_preview_edges(feature);
    const auto start=std::ranges::find_if(preview,[](const auto& edge){return edge.reference.semantic_key=="preview:twist:start";});
    check(start!=preview.end(),"Missing twist joining outline");
    const auto& face=feature.placement.references.at(1);
    using namespace kernel::sheet_material;
    for(const auto point:start->points) {
        bool inside=false;
        for(std::size_t i=0;i<geometry.triangle_references.size();++i) {
            const auto& r=geometry.triangle_references[i];
            if(r.owner_id!=face.owner_id||r.semantic_key!=face.semantic_key||r.instance_path!=face.instance_path)continue;
            const auto a=geometry.vertices[geometry.triangles[3*i]],b=geometry.vertices[geometry.triangles[3*i+1]],c=geometry.vertices[geometry.triangles[3*i+2]];
            const auto v0=sub(b,a),v1=sub(c,a),v2=sub(point,a);
            const double d00=::dot(v0,v0),d01=::dot(v0,v1),d11=::dot(v1,v1),denom=d00*d11-d01*d01;
            if(denom<1e-14)continue;
            const double u=(d11*::dot(v2,v0)-d01*::dot(v2,v1))/denom;
            const double v=(d00*::dot(v2,v1)-d01*::dot(v2,v0))/denom;
            inside=inside||(u>=-1e-7&&v>=-1e-7&&u+v<=1+1e-7&&
                distance(point,add(a,add(mul(v0,u),mul(v1,v))))<1e-7);
        }
        check(inside,"Twisted Sheet starts outside the joining thickness face");
    }
}
void verify_chain() {
    kernel::OcctKernel kernel;workspace::Workspace live;
    auto part=document::PartDocument::create_default();const auto id=part.document_id;live.add_part(part);
    auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;
    auto outline=sketcher::Sketch::create_default();outline.owner_container_id=flat.id;flat.flat.sketch_id=outline.id;
    flat.flat.thickness=1;flat.flat.thickness_override=true;static_cast<void>(outline.add_rectangle(0,0,40,30));
    check(workspace::commit_flat(live,kernel,id,flat,outline),"Cannot create chain source");
    auto* state=live.open_part(id);
    std::string parent=flat.id,end_key;
    for(int depth=0;depth<4;++depth) {
        const auto geometry=state->session.calculated_boundaries().back().mesh.original_references;
        const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e) {
            return e.reference.owner_id==parent&&kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&
                e.measured_length&&std::abs(*e.measured_length-40)<1e-6&&
                (end_key.empty()||e.reference.semantic_key.find(end_key)!=std::string::npos);
        });
        check(edge!=geometry.edges.end(),"Chain has no continuation boundary");
        for(const bool last:{false,true}) {
            std::cout<<"Twist chain depth="<<depth<<" last="<<last<<std::endl;
            auto candidate=state->session.document();
            auto twist=document::PartDocument::create_twisted_sheet_container();twist.twisted_sheet.sheet_attachment=true;
            twist.twisted_sheet.length=30;twist.twisted_sheet.angle_degrees=45;
            twist.placement.references=document::bend_sheet_references(*edge,edge->edge_treatment_endpoint_references[last?1:0]);
            candidate.insert_history_entry(document::PartHistoryKind::Feature,twist.id);candidate.history.push_back(twist);
            candidate.resolve_constructions(geometry);
            verify_join(candidate,*candidate.find_container(twist.id),geometry);
            const auto formed=workspace::calculate_part_with_resolved_references(kernel,candidate);
            check(formed.back().calculation_errors.empty(),"Chained twist failed calculation");
            auto unbend=document::PartDocument::create_sketch_container();unbend.feature_kind=document::FeatureKind::Unbend;
            candidate.insert_history_entry(document::PartHistoryKind::Feature,unbend.id);candidate.history.push_back(unbend);
            auto unfolded=workspace::calculate_part_with_resolved_references(kernel,candidate);
            check(unfolded.back().calculation_errors.empty(),"Chained twist cannot unfold");
            std::vector<kernel::BodyResult> restored;
            candidate=document::PartDocument::from_serialized(candidate.serialized(unfolded),&restored);
            auto back=document::PartDocument::create_sketch_container();back.feature_kind=document::FeatureKind::BendBack;
            candidate.insert_history_entry(document::PartHistoryKind::Feature,back.id);candidate.history.push_back(back);
            const auto folded=workspace::calculate_part_with_resolved_references(kernel,candidate);
            check(folded.back().calculation_errors.empty()&&std::abs(
                analyzed_volume(kernel,folded.back())-analyzed_volume(kernel,formed.back()))<.05,
                "Chained twist Bend Back changed formed material after persistence");
        }
        if(depth==3)break;
        auto bend=document::PartDocument::create_sketch_container();bend.feature_kind=document::FeatureKind::Bend;
        auto profile=sketcher::Sketch::create_default();profile.owner_container_id=bend.id;
        document::initialize_bend_start_profile(profile,40);bend.bend.sketch_id=profile.id;
        bend.bend.sheet_attachment=true;bend.bend.angle_degrees=30;bend.bend.radius=5;bend.bend.radius_follows_thickness=false;
        bend.placement.references=document::bend_sheet_references(*edge);
        check(workspace::commit_bend(live,kernel,id,bend,profile),"Cannot attach next sheet profile");
        const auto* saved=state->session.document().find_container(bend.id);
        const auto path=sketcher::Sketch::from_serialized(saved->bend.auxiliary_sketches[0]);
        end_key=path.arcs.back().end_point_id;parent=bend.id;
    }
}
void verify_flat_axis_transport(bool reverse=false,const std::filesystem::path& output={},
        bool last_endpoint=false,bool opposite_skin=false) {
    kernel::OcctKernel kernel;workspace::Workspace live;
    auto part=document::PartDocument::create_default();
    if(part.body_history.bodies().empty())static_cast<void>(part.body_history.create_body("Sheet axis transport"));
    const auto id=part.document_id;live.add_part(part);
    auto twist=document::PartDocument::create_twisted_sheet_container();
    twist.twisted_sheet.width=40;twist.twisted_sheet.thickness=2;twist.twisted_sheet.length=60;twist.twisted_sheet.angle_degrees=90;
    twist.twisted_sheet.reverse=reverse;
    check(workspace::commit_primitive(live,kernel,id,twist,workspace::PrimitiveEditMode::Create),"Cannot create axis transport twist");
    auto* state=live.open_part(id);
    const auto geometry=state->session.calculated_boundaries().back().mesh.original_references;
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e) {
        return e.reference.owner_id==twist.id&&kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&
            e.reference.semantic_key.find("twist:path:end")!=std::string::npos&&e.measured_length&&std::abs(*e.measured_length-40)<1e-6&&
            std::ranges::any_of(e.edge_treatment_side_references,[&](const auto& face) {
                return face.sheet_role==(opposite_skin?kernel::SheetFaceRole::SideB:kernel::SheetFaceRole::SideA);
            });
    });
    check(edge!=geometry.edges.end(),"Axis transport twist has no end boundary");
    auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;flat.flat.sheet_attachment=true;
    flat.placement.references=document::flat_sheet_references(*edge,
        edge->edge_treatment_endpoint_references[last_endpoint?1:0]);
    auto outline=sketcher::Sketch::create_default();outline.owner_container_id=flat.id;flat.flat.sketch_id=outline.id;
    // Seed exactly as the GUI does, from resolved attachment endpoints. A
    // manually drawn 0..40 rectangle can lie beside a -40..0 joining edge.
    auto draft=state->session.document();draft.insert_history_entry(document::PartHistoryKind::Feature,flat.id);
    draft.history.push_back(flat);draft.sketches.push_back(outline);
    draft.resolve_constructions(geometry);flat=*draft.find_container(flat.id);outline=draft.sketches.back();
    check(workspace::initialize_attached_flat_profile(outline),"Cannot seed the attached tab from its actual endpoints");
    const auto a=outline.local_point(edge->points.front()),b=outline.local_point(edge->points.back());
    static_cast<void>(outline.add_circle((a[0]+b[0])*.5,a[1]+25,4));
    check(workspace::commit_flat(live,kernel,id,flat,outline),"Cannot create attached tab with a circular hole");
    const auto formed=state->session.calculated_boundaries().back();
    const auto verify_connected=[](const kernel::BodyResult& result) {
        const auto shape=kernel::read_calculated_body_shape(result);
        std::size_t solids{};for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
        check(solids==1,"Twisted Sheet and its attached tab are disconnected");
        check(BRepCheck_Analyzer(shape).IsValid(),"Twisted Sheet/tab joint is not valid manifold material");
    };
    verify_connected(formed);
    std::vector<kernel::ViewerAxis> authored;
    for(const auto& axis:formed.mesh.axes)if(axis.reference.owner_id==flat.id)authored.push_back(axis);
    check(!authored.empty(),"Attached tab has no profile axis");
    int step=0;
    for(bool restore:{false,true,false,true}) {
        auto operation=document::PartDocument::create_sketch_container();
        operation.feature_kind=restore?document::FeatureKind::BendBack:document::FeatureKind::Unbend;
        check(workspace::commit_sheet_state(live,kernel,id,operation),"Axis transport sheet state did not commit");
        int verification=0;
        const auto verify=[&](const kernel::BodyResult& result) {
        ++verification;
        check(result.calculation_errors.empty(),"Axis transport state has calculation errors");
        verify_connected(result);
        // Independently calculated hole cylinders define the physical current
        // axis. A rigid tab's axis must remain coaxial with its actual hole.
        std::vector<std::pair<kernel::Vec3,kernel::Vec3>> cylinders;
        const auto shape=kernel::read_calculated_body_shape(result);
        for(TopExp_Explorer faces(shape,TopAbs_FACE);faces.More();faces.Next()) {
            const BRepAdaptor_Surface surface(TopoDS::Face(faces.Current()));
            if(surface.GetType()!=GeomAbs_Cylinder||std::abs(surface.Cylinder().Radius()-4)>1e-6)continue;
            const auto cylinder=surface.Cylinder();const auto p=cylinder.Location();const auto n=cylinder.Axis().Direction();
            cylinders.push_back({{p.X(),p.Y(),p.Z()},{n.X(),n.Y(),n.Z()}});
        }
        if(cylinders.empty())throw std::runtime_error("Developed tab has no exact hole cylinder: state="+std::to_string(step)+", check="+std::to_string(verification)+", faces="+std::to_string(result.mesh.triangle_references.size()));
        bool matched=false;std::size_t endpoint_count{};
        for(const auto& axis:result.mesh.axes) {
            if(axis.reference.owner_id!=flat.id&&axis.reference.owner_id!=operation.id)continue;
            for(const auto& [origin,direction]:cylinders) {
                const auto delta=kernel::sheet_material::sub(axis.point,origin);
                const bool coaxial=std::abs(dot(unit(axis.direction),unit(direction)))>1.-1e-8&&
                    distance(kernel::sheet_material::cross(delta,unit(direction)),{})<1e-7;
                matched|=coaxial;
                if(coaxial) {
                    for(const auto& point:result.mesh.points)
                        if(point.reference.owner_id==axis.reference.owner_id&&kernel::axis_endpoint_parent_key(point.reference.semantic_key)==axis.reference.semantic_key) {
                            check(distance(kernel::sheet_material::cross(kernel::sheet_material::sub(point.position,origin),unit(direction)),{})<1e-7,
                                "Sheet tab axis endpoint stayed in the previous material state");++endpoint_count;
                        }
                    break;
                }
            }
        }
        check(matched,"Tab axis did not move with its actual hole during Unbend/Bend Back");
        check(endpoint_count>=2,"Sheet tab current axis has no two pickable endpoint references");
        for(const auto& original:authored) {
            const auto found=std::ranges::find(result.mesh.original_references.axes,original.reference,&kernel::ViewerAxis::reference);
            check(found!=result.mesh.original_references.axes.end()&&distance(found->point,original.point)<1e-7&&distance(found->direction,original.direction)<1e-7,
                "Sheet state overwrote an authored axis");
        }
        };
        verify(state->session.calculated_boundaries().back());
        check(workspace::step_part_document_history(live,id,false)&&workspace::step_part_document_history(live,id,true),"Tab axis state Undo/Redo failed");
        verify(state->session.calculated_boundaries().back());
        std::vector<kernel::BodyResult> cache;
        auto loaded=document::PartDocument::from_serialized(state->session.document().serialized(state->session.calculated_boundaries()),&cache);
        verify(cache.back());kernel::OcctKernel cold;
        verify(workspace::calculate_part_with_resolved_references(cold,loaded).back());
        if(!output.empty()) {
            std::filesystem::create_directories(output);
            state->session.document().save(output/(std::string(reverse?"left-":"right-")+std::to_string(step)+".prtz"),state->session.calculated_boundaries());
        }
        ++step;
    }
    std::cout<<"Twisted Sheet attached tab reverse="<<reverse<<" last="<<last_endpoint<<" opposite="<<opposite_skin
        <<": connected manifold material and coaxial axis/endpoints through four states, Undo/Redo and cold native reopen\n";
}
kernel::Vec3 rotated(kernel::Vec3 value,kernel::Vec3 degrees) {
    constexpr double radians=std::numbers::pi/180.0;
    const double cx=std::cos(degrees.x*radians),sx=std::sin(degrees.x*radians);
    const double cy=std::cos(degrees.y*radians),sy=std::sin(degrees.y*radians);
    const double cz=std::cos(degrees.z*radians),sz=std::sin(degrees.z*radians);
    value={value.x,value.y*cx-value.z*sx,value.y*sx+value.z*cx};
    value={value.x*cy+value.z*sy,value.y,-value.x*sy+value.z*cy};
    return {value.x*cz-value.y*sz,value.x*sz+value.y*cz,value.z};
}
void verify() {
    kernel::OcctKernel kernel;
    workspace::Workspace live;
    auto document=document::PartDocument::create_default();
    document.name="twisted-sheet";
    const auto id=document.document_id;
    live.add_part(std::move(document));
    auto feature=document::PartDocument::create_twisted_sheet_container();
    feature.twisted_sheet.width=40;
    feature.twisted_sheet.length=80;
    feature.twisted_sheet.thickness=2;
    feature.twisted_sheet.angle_degrees=90;
    feature.twisted_sheet.developed_length_correction=2.5;
    const auto owner=feature.id;
    check(workspace::commit_primitive(live,kernel,id,feature,
        workspace::PrimitiveEditMode::Create),"Twisted Sheet was not committed");
    auto* state=live.open_part(id);
    check(state!=nullptr&&!state->session.calculated_boundaries().empty(),
        "Twisted Sheet has no calculated body");
    const auto& body=state->session.calculated_boundaries().back();
    const double body_volume=analyzed_volume(kernel,body);
    check(body.calculation_errors.empty()&&body_volume>6200&&body_volume<6600,
        "Twisted Sheet volume is outside its geometric tolerance");
    bool side_a=false,side_b=false,boundary=false,end_edge=false;
    for(const auto& face:body.mesh.original_references.triangle_references) {
        if(face.owner_id!=owner)continue;
        side_a|=face.sheet_role==kernel::SheetFaceRole::SideA;
        side_b|=face.sheet_role==kernel::SheetFaceRole::SideB;
    }
    for(const auto& edge:body.mesh.original_references.edges) {
        if(edge.reference.owner_id!=owner)continue;
        boundary|=kernel::sheet_edge_role(edge)==kernel::SheetEdgeRole::Boundary;
        end_edge|=edge.reference.semantic_key.find("twist:path:end")!=std::string::npos;
    }
    check(side_a&&side_b&&boundary,"Twisted Sheet lost sheet face/edge roles");
    check(end_edge,"Twisted Sheet has no stable selectable end edge");
    check(kernel::sheet_material::twist_progress_derivative(0)==0&&
        kernel::sheet_material::twist_progress_derivative(1)==0&&
        kernel::sheet_material::twist_progress_derivative(.5)>1,
        "Twisted Sheet lost its clamped-end transition law");
    bool smooth_rail=false;
    for(const auto& edge:body.mesh.original_references.edges) {
        if(edge.reference.owner_id!=owner||
            edge.reference.semantic_key.find("twist:point:")==std::string::npos||
            !edge.exact_spline)continue;
        const auto start=kernel::bspline_derivative(*edge.exact_spline,0);
        const auto end=kernel::bspline_derivative(*edge.exact_spline,1);
        const auto axial=[](const auto& value) {
            return std::abs(value.z)/std::hypot(std::hypot(value.x,value.y),value.z);
        };
        smooth_rail=axial(start)>.999&&axial(end)>.999;
        if(smooth_rail)break;
    }
    check(smooth_rail,
        "Twisted Sheet longitudinal spline is not tangent to its end clamps");

    auto uncorrected=feature.twisted_sheet;
    uncorrected.developed_length_correction=0;
    const double developed=document::twisted_sheet_developed_length(feature.twisted_sheet);
    check(std::abs(developed-document::twisted_sheet_developed_length(uncorrected)-2.5)<1e-9,
        "Twisted Sheet manufacturing correction was not added to its development");
    auto operations=state->session.document().kernel_operations();
    kernel::HistoryOperation unbend;
    unbend.owner_id="twist-unbend";unbend.primitive=kernel::SheetStateRequest{};
    operations.push_back(unbend);
    const auto unfolded=kernel.evaluate_history(operations).back();
    check(unfolded.calculation_errors.empty(),"Twisted Sheet did not unfold");
    double first=INFINITY,last=-INFINITY;
    for(const auto& point:unfolded.mesh.points) {
        first=std::min(first,point.position.z);last=std::max(last,point.position.z);
    }
    check(std::abs((last-first)-developed)<0.05,
        "Twisted Sheet flat geometry ignored its corrected developed length");

    auto cut_operations=operations;
    kernel::HistoryOperation cut;
    cut.owner_id="twist-flat-cut";cut.operation=kernel::BooleanOperation::Subtract;
    kernel::ExtrusionRequest cut_request;
    cut_request.sheet_cut=true;cut_request.sheet_cut_tolerance=.05;
    cut_request.extent=kernel::ExtrusionRequest::Extent::ThroughAll;
    cut_request.through_all_forward=true;cut_request.through_all_reverse=true;
    cut_request.direction={0,1,0};
    cut_request.profile_region_id="twist-cut-region";
    cut_request.outer_boundary_id="twist-cut-boundary";
    cut_request.outer_edge_source_ids={"cut:a","cut:b","cut:c","cut:d"};
    cut_request.outer_vertex_source_ids={"cut:p0","cut:p1","cut:p2","cut:p3"};
    cut_request.outer_profile=kernel::ExtrusionRequest::PolygonProfile{{
        {-5,0,30},{5,0,30},{5,0,40},{-5,0,40}}};
    cut.primitive=cut_request;
    auto formed_cut_operations=state->session.document().kernel_operations();
    formed_cut_operations.push_back(cut);
    const auto formed_cut=kernel.evaluate_history(formed_cut_operations).back();
    check(formed_cut.calculation_errors.empty()&&analyzed_volume(kernel,formed_cut)<body_volume&&
        std::ranges::any_of(formed_cut.sheet_cuts,[](const auto& region) {
            return region.surface_type=="twist";
        }),"Sheet Cut did not cut the formed Twisted Sheet spline surface");
    const auto persisted_formed_cut=document::load_body_result(
        document::serialize_body_result(formed_cut));
    check(std::ranges::any_of(persisted_formed_cut.sheet_cuts,
        [](const auto& region) {
            return region.surface_type=="twist"&&!region.source.surface;
        }),"Native viewer packet lost the Twisted Sheet cut domain");
    cut_operations.push_back(cut);
    const auto cut_flat=kernel.evaluate_history(cut_operations).back();
    check(cut_flat.calculation_errors.empty()&&analyzed_volume(kernel,cut_flat)<analyzed_volume(kernel,unfolded),
        "Sheet Cut did not cut the unfolded Twisted Sheet");
    kernel::HistoryOperation cut_back;
    cut_back.owner_id="twist-cut-back";
    cut_back.primitive=kernel::SheetStateRequest{false,true,{}};
    cut_operations.push_back(cut_back);
    const auto cut_formed=kernel.evaluate_history(cut_operations).back();
    check(cut_formed.calculation_errors.empty()&&analyzed_volume(kernel,cut_formed)<body_volume,
        "Bend Back did not carry the flat Sheet Cut into Twisted Sheet geometry");
    kernel::HistoryOperation back;
    back.owner_id="twist-back";back.primitive=kernel::SheetStateRequest{false,true,{}};
    operations.push_back(back);
    const auto restored=kernel.evaluate_history(operations).back();
    check(restored.calculation_errors.empty()&&std::abs(analyzed_volume(kernel,restored)-body_volume)<0.05,
        "Bend Back did not restore the original Twisted Sheet");
    for(const auto& point:body.mesh.points) {
        double distance=INFINITY;
        for(const auto& candidate:restored.mesh.points)
            distance=std::min(distance,std::hypot(point.position.x-candidate.position.x,
                point.position.y-candidate.position.y,point.position.z-candidate.position.z));
        check(distance<1e-8,"Bend Back accumulated error in Twisted Sheet geometry");
    }

    const auto directory=std::filesystem::temp_directory_path()/
        ("zima-twisted-sheet-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(directory);
    const auto path=directory/"twisted-sheet.prtz";
    state->session.document().save(path);
    const auto loaded=document::PartDocument::load(path);
    check(loaded.history.size()==1&&
        loaded.history.front().feature_kind==document::FeatureKind::TwistedSheet&&
        loaded.history.front().twisted_sheet==feature.twisted_sheet,
        "Twisted Sheet persistence changed its parameters");
    std::filesystem::remove_all(directory);

    auto attached_document=document::PartDocument::create_default();
    attached_document.name="attached-twisted-sheet";
    const auto attached_id=attached_document.document_id;
    workspace::Workspace attached_live;
    attached_live.add_part(std::move(attached_document));
    auto flat=document::PartDocument::create_sketch_container();
    flat.feature_kind=document::FeatureKind::Flat;
    flat.name="Flat";flat.flat.thickness=2;flat.flat.thickness_override=true;
    auto outline=sketcher::Sketch::create_default();
    outline.owner_container_id=flat.id;flat.flat.sketch_id=outline.id;
    static_cast<void>(outline.add_rectangle(0,0,40,30));
    check(workspace::commit_flat(attached_live,kernel,attached_id,flat,outline),
        "Flat source for Twisted Sheet was not committed");
    auto* attached_state=attached_live.open_part(attached_id);
    const auto source_geometry=attached_state->session.calculated_boundaries().back().mesh.original_references;
    const auto edge=std::ranges::find_if(source_geometry.edges,[](const auto& value) {
        return kernel::sheet_edge_role(value)==kernel::SheetEdgeRole::Boundary&&
            value.measured_length&&std::abs(*value.measured_length-40)<1e-6;
    });
    check(edge!=source_geometry.edges.end(),"Flat has no eligible long boundary edge");
    auto attached_feature=document::PartDocument::create_twisted_sheet_container();
    attached_feature.twisted_sheet.sheet_attachment=true;
    attached_feature.twisted_sheet.width=*edge->measured_length;
    attached_feature.twisted_sheet.thickness=
        edge->edge_treatment_side_references.front().sheet_thickness;
    attached_feature.twisted_sheet.length=50;
    attached_feature.twisted_sheet.angle_degrees=45;
    attached_feature.placement.references=document::bend_sheet_references(*edge);
    {
        auto centered=attached_state->session.document();
        auto strip=attached_feature;
        strip.placement.references=document::bend_sheet_references(*edge,
            kernel::sheet_edge_midpoint_reference(edge->reference));
        centered.insert_history_entry(document::PartHistoryKind::Feature,strip.id);
        centered.history.push_back(strip);
        for(double width:{40.,20.,32.}) {
            centered.history.back().twisted_sheet.width=width;
            const auto formed=workspace::calculate_part_with_resolved_references(kernel,centered);
            const auto& placed=centered.history.back();
            check(placed.placement.reference_valid,"Midpoint twist lost the support during regeneration");
            check(document::sheet_attachment_at_midpoint(placed.placement.references),"Midpoint reference changed");
            check(placed.twisted_sheet.width==width,"Midpoint width was overwritten during regeneration");
            const auto wires=centered.primitive_preview_edges(placed);
            const auto first=std::ranges::find_if(wires,[](const auto& e){return e.reference.semantic_key=="preview:twist:start";});
            check(first!=wires.end()&&first->points.size()==5,"Missing centered twist preview");
            const auto& a=first->points[0];const auto& b=first->points[1];
            using namespace kernel::sheet_material;
            check(distance(mul(add(a,b),.5),mul(add(edge->points.front(),edge->points.back()),.5))<1e-7&&
                std::abs(distance(a,b)-width)<1e-7,"Twist width is not centered on the selected edge");
            check(!formed.empty()&&formed.back().calculation_errors.empty(),"Midpoint twist failed to calculate");
            check(analyzed_volume(kernel,formed.back())>40.*30.*2.,"Midpoint twist did not add material");
        }
        std::filesystem::create_directories(directory);
        centered.save(path);
        auto opened=document::PartDocument::load(path);
        const auto rebuilt=workspace::calculate_part_with_resolved_references(kernel,opened);
        check(!rebuilt.empty()&&rebuilt.back().calculation_errors.empty()&&opened.history.back().placement.reference_valid,
            "Reopened centered twist did not regenerate");
        check(opened.history.back().twisted_sheet.width==32.&&
            document::sheet_attachment_at_midpoint(opened.history.back().placement.references),
            "Reopen lost midpoint width or the anchor");
        std::filesystem::remove(path);
        std::filesystem::remove(directory);
    }
    check(workspace::commit_primitive(attached_live,kernel,attached_id,
        attached_feature,workspace::PrimitiveEditMode::Create),
        "Attached Twisted Sheet was not committed");
    const auto& attached_body=attached_state->session.calculated_boundaries().back();
    const double attached_body_volume=analyzed_volume(kernel,attached_body);
    check(attached_body.calculation_errors.empty()&&attached_body_volume>0,
        "Attached Twisted Sheet failed to fuse with its source sheet");
    const auto saved_feature=attached_state->session.document().find_container(attached_feature.id);
    check(saved_feature&&saved_feature->twisted_sheet.sheet_attachment&&
        saved_feature->placement.references.size()==3,
        "Attached Twisted Sheet lost its derived edge placement");
    const auto preview=attached_state->session.document().primitive_preview_edges(*saved_feature);
    const auto start_outline=std::ranges::find_if(preview,[](const auto& value) {
        return value.reference.semantic_key=="preview:twist:start";
    });
    check(start_outline!=preview.end()&&start_outline->points.size()==5,
        "Attached Twisted Sheet has no complete cyan start outline");
    // The first broad edge of the new sheet must be the selected source edge
    // itself.  This catches a valid-volume solid that is nevertheless built
    // in the wrong local plane or starts beside/perpendicular to its parent.
    const auto endpoint_distance=[&](const auto& source_point) {
        return std::min(distance(source_point,start_outline->points[0]),
            distance(source_point,start_outline->points[1]));
    };
    check(endpoint_distance(edge->points.front())<1e-7&&
        endpoint_distance(edge->points.back())<1e-7,
        "Attached Twisted Sheet cyan wire does not start on the selected edge");
    check(distance(start_outline->points.front(),edge->points.front())<1e-7,
        "Attached Twisted Sheet does not start at its selected endpoint");
    const auto source_direction=unit({edge->points.back().x-edge->points.front().x,
        edge->points.back().y-edge->points.front().y,
        edge->points.back().z-edge->points.front().z});
    const auto preview_width=unit({start_outline->points[1].x-start_outline->points[0].x,
        start_outline->points[1].y-start_outline->points[0].y,
        start_outline->points[1].z-start_outline->points[0].z});
    check(std::abs(std::abs(dot(source_direction,preview_width))-1)<1e-8,
        "Attached Twisted Sheet width is not parallel to the selected edge");
    const kernel::Vec3 preview_thickness{
        start_outline->points[4-1].x-start_outline->points[0].x,
        start_outline->points[4-1].y-start_outline->points[0].y,
        start_outline->points[4-1].z-start_outline->points[0].z};
    check(std::abs(dot(source_direction,unit(preview_thickness)))<1e-8&&
        std::abs(distance(start_outline->points[0],start_outline->points[3])-
            saved_feature->twisted_sheet.thickness)<1e-7,
        "Attached Twisted Sheet thickness is not normal to its selected edge");
    const auto placed_y=unit(rotated({0,1,0},
        {saved_feature->placement.rotation_x,saved_feature->placement.rotation_y,
         saved_feature->placement.rotation_z}));
    check(std::abs(std::abs(dot(source_direction,placed_y))-1)<1e-8,
        "Attached Twisted Sheet container axis is not aligned with its selected edge");
    auto alternate_document=attached_state->session.document();
    auto* alternate=alternate_document.find_container(attached_feature.id);
    check(alternate!=nullptr&&edge->edge_treatment_endpoint_references.size()==2,
        "Attached Twisted Sheet cannot test its alternate endpoint");
    alternate->placement.references=document::bend_sheet_references(
        *edge,edge->edge_treatment_endpoint_references.back());
    alternate->placement.references[2].flip=true;
    alternate_document.resolve_constructions(source_geometry);
    const auto alternate_preview=alternate_document.primitive_preview_edges(*alternate);
    const auto alternate_start=std::ranges::find_if(alternate_preview,[](const auto& value) {
        return value.reference.semantic_key=="preview:twist:start";
    });
    check(alternate_start!=alternate_preview.end()&&alternate_start->points.size()==5&&
        distance(alternate_start->points.front(),edge->points.back())<1e-7,
        "Changing the Twisted Sheet endpoint did not move its origin to that endpoint");
    const auto alternate_width=unit({
        alternate_start->points[1].x-alternate_start->points[0].x,
        alternate_start->points[1].y-alternate_start->points[0].y,
        alternate_start->points[1].z-alternate_start->points[0].z});
    check(std::abs(std::abs(dot(source_direction,alternate_width))-1)<1e-8&&
        dot(preview_width,alternate_width)<-.999999,
        "Changing the Twisted Sheet endpoint did not reverse width along the same edge");
    auto attached_operations=attached_state->session.document().kernel_operations();
    kernel::HistoryOperation attached_unbend;
    attached_unbend.owner_id="attached-twist-unbend";
    attached_unbend.primitive=kernel::SheetStateRequest{};
    attached_operations.push_back(attached_unbend);
    const auto attached_flat=kernel.evaluate_history(attached_operations).back();
    check(attached_flat.calculation_errors.empty()&&analyzed_volume(kernel,attached_flat)>0,
        "Attached Twisted Sheet did not unfold with its parent sheet");
    kernel::HistoryOperation attached_back;
    attached_back.owner_id="attached-twist-back";
    attached_back.primitive=kernel::SheetStateRequest{false,true,{}};
    attached_operations.push_back(attached_back);
    const auto attached_restored=kernel.evaluate_history(attached_operations).back();
    check(attached_restored.calculation_errors.empty()&&
        std::abs(analyzed_volume(kernel,attached_restored)-attached_body_volume)<0.05,
        "Attached Twisted Sheet did not return to its authored formed body");
}
void verify_parameter_annotations() {
    document::PartDocument part;
    for(bool attached:{false,true})for(bool flipped:{false,true})for(int side:{-1,1})for(bool reverse:{false,true})
    for(double angle:{30.,90.,270.,450.}) {
        auto feature=document::PartDocument::create_twisted_sheet_container();auto& p=feature.twisted_sheet;
        p.sheet_attachment=attached;p.attachment_material_side=side;p.width=40;p.thickness=3;p.length=75;p.angle_degrees=angle;p.reverse=reverse;
        feature.placement.references.resize(3);feature.placement.references[2].flip=flipped;
        feature.placement.x=19;feature.placement.y=-12;feature.placement.z=7;
        feature.placement.rotation_x=13;feature.placement.rotation_y=71;feature.placement.rotation_z=-21;
        const auto before=feature;const auto display=document::primitive_parameter_dimensions(feature);
        check(feature==before&&display.dimensions.size()==3,"Twisted Sheet annotation mutated the source or omitted a parameter");
        const auto wire=part.primitive_preview_edges(feature);
        const auto first=std::ranges::find_if(wire,[](const auto& e){return e.reference.semantic_key=="preview:twist:start";});
        const auto last=std::ranges::find_if(wire,[](const auto& e){return e.reference.semantic_key=="preview:twist:end";});
        check(first!=wire.end()&&last!=wire.end(),"Twist annotation fixture has no section outlines");
        const auto center=[](const auto& edge){return kernel::dimension_scale(kernel::dimension_add(edge.points[0],edge.points[2]),.5);};
        const auto& length=display.dimensions[0];const auto& angular=display.dimensions[1];const auto& direction=display.dimensions[2];
        check(distance(length.witness_first,center(*first))<1e-7&&distance(length.witness_second,center(*last))<1e-7&&std::abs(length.value-p.length)<1e-10,
            "Twisted Sheet length does not measure the placed centre trajectory");
        const auto a=unit(kernel::dimension_sub(angular.line_first,angular.witness_first));
        const auto b=unit(kernel::dimension_sub(angular.line_second,angular.witness_first));
        const double measured=std::atan2(dot(kernel::dimension_cross(a,b),angular.plane_normal),dot(a,b));
        check(std::abs(std::sin(measured)-std::sin(angle*std::numbers::pi/180))<1e-7&&
              std::abs(std::cos(measured)-std::cos(angle*std::numbers::pi/180))<1e-7&&angular.value==angle&&angular.sweep_degrees==angle,
            "Twisted Sheet angular annotation has incorrect rays or handedness");
        check(direction.label_only&&direction.value==(reverse?1.:0.)&&direction.display_text_override==(reverse?"L":"R"),"Twist direction annotation does not match its native value");
    }
    std::cout<<"Twisted Sheet annotations: 64 placed free/attached, side, endpoint, direction and angle combinations passed\n";
}
}
int main(int argc,char** argv) {
    try {
        if(argc>=2&&std::string(argv[1])=="--axis-transport") {
            const std::filesystem::path output=argc>2?argv[2]:"";
            for(bool reverse:{false,true})for(bool last:{false,true})for(bool opposite:{false,true})
                verify_flat_axis_transport(reverse,(!last&&!opposite)?output:std::filesystem::path{},last,opposite);
            return 0;
        }
        if(argc==2&&std::string(argv[1])=="--dimensions") {verify_parameter_annotations();return 0;}
        if(argc!=2||std::string(argv[1])!="--fixture") {verify();verify_chain();}
        kernel::OcctKernel kernel;
        auto part=document::PartDocument::load("cpp/tests/fixtures/sheet/profile-side-twist.prtz");
        const auto parameter_value=[&](std::string_view name) {
            const auto found=part.user_parameter_values.find(
                std::string(name));
            if(found==part.user_parameter_values.end())
                return std::string("<missing>");
            const auto value=found->second.find("");
            return value==found->second.end()?std::string("<missing>"):
                value->second;
        };
        if(part.user_parameter_values.size()!=12||
                !part.user_parameter_values.contains("mass")||
                !part.user_parameter_values.at("mass").contains("")||
                part.user_parameter_values.at("mass").at("")!="0.076"||
                !part.user_parameter_values.contains("material")||
                !part.user_parameter_values.at("material").contains("")||
                part.user_parameter_values.at("material").at("")!="S235JR")
            throw std::runtime_error(
                "Profile-side fixture lost its authored parameter values (count="+
                std::to_string(part.user_parameter_values.size())+
                ", mass="+parameter_value("mass")+
                ", material="+parameter_value("material")+")");
        std::cout<<"Profile-side fixture: calculate current attachments"<<std::endl;
        auto formed=workspace::calculate_part_with_resolved_references(kernel,part);
        check(formed.back().calculation_errors.empty(),"Profile-side fixture cannot calculate");
        check(std::ranges::all_of(part.history,[](const auto& feature){return feature.placement.reference_valid;}),
            "Profile-side fixture retained an unresolved input-boundary attachment");
        const auto twist=std::ranges::find_if(part.history,[](const auto& f){return f.feature_kind==document::FeatureKind::TwistedSheet;});
        check(part.history.size()==4&&std::ranges::none_of(part.history,[](const auto& f){return f.suppressed;}),
            "Profile-side fixture lost an active source feature");
        check(twist!=part.history.end()&&twist->twisted_sheet.attachment_material_side==1&&
            twist->placement.references.at(2).flip,
            "Profile-side fixture lost the directed Flat attachment");
        // Inspect the exact input boundary. A joined thickness face can retain
        // an earlier owner's identity while extending beyond its creation face.
        // Authored/final reference geometry is not the joining region here.
        static_cast<void>(workspace::complete_part_history_boundary(
            kernel,part,formed,2,{},0));
        static_cast<void>(workspace::complete_part_history_boundary(
            kernel,part,formed,3,{},0));
        const auto source_geometry=document::sheet_attachment_reference_geometry(formed[2].mesh);
        verify_join(part,*twist,source_geometry);
        const auto* continuation=part.find_container(twist->placement.references.front().owner_id);
        check(continuation&&continuation->feature_kind==document::FeatureKind::Flat&&continuation->flat.sheet_attachment&&
            std::abs(continuation->flat.thickness-1)<1e-9&&
            continuation->placement.references.front().owner_id=="01a0b9cea24a7c489f4558625b5eb778",
            "Profile-side continuation lost its Bend attachment or thickness");
        // Ordinary regeneration intentionally publishes only the final Body.
        // This assertion inspects two earlier states, so request those exact
        // prefixes through the same on-demand history path used by the editor.
        const double continuation_after=formed.size()==4?analyzed_volume(kernel,formed[2]):0.;
        const double continuation_before=formed.size()==4?analyzed_volume(kernel,formed[1]):0.;
        const double continuation_volume=continuation_after-continuation_before;
        if(formed.size()!=4||std::abs(continuation_volume-89.44373321533203*20)>=1e-6)
            throw std::runtime_error("Profile-side continuation changed the original straight wall material: expected "+
                std::to_string(89.44373321533203*20)+", got "+std::to_string(continuation_volume)+
                " (after="+std::to_string(continuation_after)+", before="+
                std::to_string(continuation_before)+")");
        check(std::abs(twist->twisted_sheet.width-20)<1e-9&&std::abs(twist->twisted_sheet.length-100)<1e-9&&
            std::abs(twist->twisted_sheet.thickness-1)<1e-9&&std::abs(twist->twisted_sheet.angle_degrees-90)<1e-9&&
            !twist->twisted_sheet.reverse,
            "Profile-side fixture changed its authored twist dimensions or direction");
        // The new Flat boundary runs opposite to the former Bend trajectory.
        // Its derived side and endpoint flags change together. Verify the actual
        // material against the original authored frame, not just a sign flag.
        auto authored=*twist;authored.twisted_sheet.attachment_material_side=-1;
        authored.placement.x=-89.44373321533203;authored.placement.y=2;authored.placement.z=2;
        authored.placement.rotation_x=90;authored.placement.rotation_y=0;authored.placement.rotation_z=-90;
        authored.placement.references.at(2).flip=false;
        const auto original_outline=part.primitive_preview_edges(authored);
        const auto outline=part.primitive_preview_edges(*twist);
        check(outline.size()==original_outline.size(),"Rebuilt twist changed its outline count");
        for(std::size_t i=0;i<outline.size();++i) {
            check(outline[i].points.size()==original_outline[i].points.size(),"Rebuilt twist changed its outline samples");
            for(std::size_t j=0;j<outline[i].points.size();++j)
                check(distance(outline[i].points[j],original_outline[i].points[j])<1e-7,
                    "Rebuilt twist changed the original physical material side or twist");
        }
        // Keep explicit opposite-side coverage on the continuation's other
        // surface, through both selectable endpoint identities.
        const auto opposite=std::ranges::find_if(source_geometry.edges,[&](const auto& edge) {
            return edge.reference.owner_id==continuation->id&&kernel::sheet_edge_role(edge)==kernel::SheetEdgeRole::Boundary&&
                edge.points.size()>=2&&distance(edge.points.front(),{-89.44373321533203,1,22})<1e-7&&
                distance(edge.points.back(),{-89.44373321533203,1,2})<1e-7;
        });
        check(opposite!=source_geometry.edges.end(),"Rebuilt continuation lost its opposite surface boundary");
        for(const auto& endpoint:opposite->edge_treatment_endpoint_references) {
            std::cout<<"Profile-side fixture: opposite endpoint "<<endpoint.semantic_key<<std::endl;
            auto other=part;const auto twist_id=twist->id;
            other.find_container(twist_id)->placement.references=document::bend_sheet_references(*opposite,endpoint);
            auto calculated=workspace::calculate_part_with_resolved_references(kernel,other);
            check(calculated.back().calculation_errors.empty(),"Opposite-side fixture attachment cannot calculate");
            check(other.find_container(twist_id)->twisted_sheet.attachment_material_side==-1,
                "Opposite-side fixture attachment lost its negative material side");
            verify_join(other,*other.find_container(twist_id),source_geometry);
            const auto saved=*other.find_container(twist_id);
            other=document::PartDocument::from_serialized(other.serialized(calculated));
            calculated=workspace::calculate_part_with_resolved_references(kernel,other);
            check(calculated.back().calculation_errors.empty()&&*other.find_container(twist_id)==saved,
                "Opposite-side fixture attachment changed after native persistence and regeneration");
        }
        workspace::Workspace live;const auto id=part.document_id;live.add_part(part,formed);
        part=live.open_part(id)->session.document();
        auto unfold=document::PartDocument::create_sketch_container();unfold.feature_kind=document::FeatureKind::Unbend;
        check(workspace::commit_sheet_state(live,kernel,id,unfold),"Fixture Unbend did not commit");
        const auto flat=live.open_part(id)->session.calculated_boundaries();
        const auto flat_document=live.open_part(id)->session.document();
        // Undo intentionally retains allocated dimension numbers for stable IDs.
        part.dimension_identifiers.retain(flat_document.dimension_identifiers);
        check(workspace::step_part_document_history(live,id,false)&&live.open_part(id)->session.document().serialized()==part.serialized(),
            "Fixture Unbend Undo changed source definitions");
        check(workspace::step_part_document_history(live,id,true)&&live.open_part(id)->session.document().serialized()==flat_document.serialized(),
            "Fixture Unbend Redo changed source definitions");
        part=flat_document;
        check(flat.back().calculation_errors.empty(),"Profile-side twist cannot unfold");
        part=document::PartDocument::from_serialized(part.serialized(flat));
        auto back=document::PartDocument::create_sketch_container();back.feature_kind=document::FeatureKind::BendBack;
        workspace::Workspace reopened;reopened.add_part(part,flat);
        part=reopened.open_part(id)->session.document();
        check(workspace::commit_sheet_state(reopened,kernel,id,back),"Fixture Bend Back did not commit");
        const auto folded=reopened.open_part(id)->session.calculated_boundaries();
        const auto folded_document=reopened.open_part(id)->session.document();
        part.dimension_identifiers.retain(folded_document.dimension_identifiers);
        check(workspace::step_part_document_history(reopened,id,false)&&reopened.open_part(id)->session.document().serialized()==part.serialized(),
            "Fixture Bend Back Undo changed source definitions");
        check(workspace::step_part_document_history(reopened,id,true)&&reopened.open_part(id)->session.document().serialized()==folded_document.serialized(),
            "Fixture Bend Back Redo changed source definitions");
        check(folded.back().calculation_errors.empty()&&std::abs(
            analyzed_volume(kernel,folded.back())-analyzed_volume(kernel,formed.back()))<.05,
            "Profile-side twist did not fold back after persistence");
        std::cout<<"Twisted Sheet geometry, chained attachment, sides, unfolding and persistence passed\n";return 0;
    } catch(const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
}
