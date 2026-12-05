#include "profile_solid_fixture.hpp"
#include <zima/document/part_document.hpp>
#include <zima/document/profile_targets.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/ordered_up_to_diagnostic.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <set>
#include <cstdlib>
#include <filesystem>
using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double actual,double expected){if(!std::isfinite(actual)||std::abs(actual-expected)>1e-5)throw std::runtime_error("Expected "+std::to_string(expected)+", got "+std::to_string(actual));}
document::PartDocument profile_document() {
    auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_circle(0,0,5));
    auto feature=document::PartDocument::create_extrusion_container(sketch.id);sketch.owner_container_id=feature.id;
    auto part=document::PartDocument::create_default();part.history={feature};part.sketches={sketch};
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Limits"));graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
    return part;
}
std::vector<kernel::HistoryOperation> profile(){return profile_document().kernel_operations();}
kernel::ExtrusionRequest& extrusion(std::vector<kernel::HistoryOperation>& operations) {
    for(auto& operation:operations)if(auto* request=std::get_if<kernel::ExtrusionRequest>(&operation.primitive);request && operation.owner_id!="test-stock")return *request;
    throw std::runtime_error("Missing fixture extrusion");
}
std::set<std::string> faces(const kernel::BodyResult& body){std::set<std::string> result;for(const auto& ref:body.mesh.original_references.triangle_references)result.insert(ref.semantic_key);return result;}
#include "extrusion_native_point_limits.inc"
void limits(const kernel::OcctKernel& kernel) {
    auto operations=profile();auto& request=extrusion(operations);
    request.start_offset=-2;request.direction={0,0,12};
    request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
    request.target_face={"upper-datum","plane",{}};request.target_is_datum=true;
    request.target_plane_origin={0,0,7};request.target_plane_normal={-.2,0,1};
    request.reverse_limit=kernel::ExtrusionLimit{true,{"lower-datum","plane",{}},true,{0,0,-3},{.1,0,1},{}};
    auto body=kernel.evaluate_history(operations).back();near(body.volume,250*std::numbers::pi);
    const auto original=faces(body);check(original.size()==3,"Clipping lost original cap or side identities");
    const auto fingerprint=body.source_fingerprint;
    request.reverse_limit->origin.z=-4;
    body=kernel.evaluate_history(operations).back();near(body.volume,275*std::numbers::pi);
    check(body.source_fingerprint!=fingerprint,"Changing the second end did not invalidate cache");check(faces(body)==original,"Changing the second end changed source identities");
    request.extent=kernel::ExtrusionRequest::Extent::Blind;
    body=kernel.evaluate_history(operations).back();near(body.volume,350*std::numbers::pi);
    request.wall=kernel::ProfileWall{-.5,.5,{}};
    body=kernel.evaluate_history(operations).back();near(body.volume,140*std::numbers::pi);
    request.wall.reset();request.reverse_limit->origin.z=3;bool rejected=false;
    try{static_cast<void>(kernel.evaluate_history(operations));}catch(const std::exception&){rejected=true;}
    check(rejected,"Reverse end on the wrong side was accepted");
    request.reverse_limit.reset();request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
    request.target_plane_origin={0,0,2};request.target_plane_normal={-.8,0,1};rejected=false;
    try{static_cast<void>(kernel.evaluate_history(operations));}catch(const std::exception&){rejected=true;}
    check(rejected,"Inclined plane crossing a circle away from its seam was accepted");
}
void cuts(const kernel::OcctKernel& kernel) {
    auto operations=profile();
    zima::test::ProfilePrism stock;stock.length=20;stock.width=20;stock.height=20;stock.translation={-10,-10,-10};
    const auto iterator=std::ranges::find_if(operations,[](const auto& op){return std::holds_alternative<kernel::ExtrusionRequest>(op.primitive);});
    check(iterator!=operations.end(),"Missing cut fixture");
    const auto inserted=operations.insert(iterator,{"test-stock",stock,kernel::BooleanOperation::Add});
    inserted->body=std::next(inserted)->body;
    std::next(inserted)->operation=kernel::BooleanOperation::Subtract;
    auto& request=extrusion(operations);request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
    request.target_face={"cut-end-datum","plane",{}};request.target_is_datum=true;request.target_plane_origin={0,0,7};
    request.through_all_forward=false;request.through_all_reverse=true;
    auto body=kernel.evaluate_history(operations).back();near(body.volume,8000-425*std::numbers::pi);
    request.through_all_forward=true;request.through_all_reverse=false;request.extent=kernel::ExtrusionRequest::Extent::ThroughAll;
    request.reverse_limit=kernel::ExtrusionLimit{true,{"cut-start-datum","plane",{}},true,{0,0,-3},{0,0,1},{}};
    body=kernel.evaluate_history(operations).back();near(body.volume,8000-325*std::numbers::pi);
    // Query the persisted original bottom face rather than inventing an OCCT index.
    const auto packet=body.mesh.original_references;
    const auto face=std::ranges::find_if(packet.triangle_references,[](const auto& ref){return ref.owner_id=="test-stock" && ref.surface && ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane && std::abs(ref.surface->origin.z+10)<1e-8 && std::abs(ref.surface->axis.z)>.9;});
    check(face!=packet.triangle_references.end(),"Missing original stock bottom plane");
    request.reverse_limit->reference=*face;request.reverse_limit->datum=false;
    request.reverse_limit->origin={0,0,-200}; // An old numerical snapshot must not drive the current original plane.
    request.extent=kernel::ExtrusionRequest::Extent::Blind;
    body=kernel.evaluate_history(operations).back();near(body.volume,8000-500*std::numbers::pi);
    request.reverse_limit->planar=false;
    request.reverse_limit->triangles.clear();
    for(std::size_t i=0;i<packet.triangle_references.size();++i)if(packet.triangle_references[i]==*face)
        for(std::size_t j=0;j<3;++j)request.reverse_limit->triangles.push_back(packet.vertices[packet.triangles[i*3+j]]);
    body=kernel.evaluate_history(operations).back();near(body.volume,8000-500*std::numbers::pi);
    stock.translation.z=-8;operations.front().primitive=static_cast<kernel::ExtrusionRequest>(stock);
    body=kernel.evaluate_history(operations).back();near(body.volume,8000-450*std::numbers::pi);
    double minimum=1e100;
    const auto& references=body.mesh.original_references;
    for(std::size_t i=0;i<references.triangle_references.size();++i)if(references.triangle_references[i].owner_id!= "test-stock")
        for(std::size_t j=0;j<3;++j)minimum=std::min(minimum,references.vertices[references.triangles[i*3+j]].z);
    near(minimum,-8); // Changing the source must also replace the derived original-face mesh.
    request.reverse_limit->reference.semantic_key="missing-native-face";bool rejected=false;
    try{static_cast<void>(kernel.evaluate_history(operations));}catch(const std::exception&){rejected=true;}
    check(rejected,"Missing original reverse surface was accepted");
}

void native_limits(const kernel::OcctKernel& kernel) {
    auto part=profile_document();
    auto upper=document::PartDocument::create_construction(document::ConstructionKind::Plane);
    auto lower=document::PartDocument::create_construction(document::ConstructionKind::Plane);
    upper.base_plane=lower.base_plane=document::LocalDatumPlane::XY;upper.offset=7;lower.offset=-3;
    part.constructions={upper,lower};document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Native limits"));
    graph.insert({document::PartHistoryKind::Construction,upper.id});graph.insert({document::PartHistoryKind::Construction,lower.id});
    graph.insert({document::PartHistoryKind::Feature,part.history.front().id});part.set_body_history(graph);
    auto& p=part.history.front().extrusion;p.extent_mode=document::ProfileExtentMode::TwoSides;
    p.end_condition_forward=p.end_condition_reverse=document::EndCondition::UpTo;
    p.end_targets_forward={{document::EndTargetKind::Plane,{upper.entity_id,"plane",{}},"Upper",{0,0,400},{0,0,1},{}}};
    p.end_targets_reverse={{document::EndTargetKind::Plane,{lower.entity_id,"plane",{}},"Lower",{0,0,-400},{0,0,1},{}}};
    const auto calculate=[&](double expected,double low,double high) {
        auto resolved=part;resolved.resolve_constructions();const auto body=kernel.evaluate_history(resolved.kernel_operations()).back();near(body.volume,expected);
        const auto preview=resolved.extrusion_preview_edges(resolved.history.front());kernel::ModelEnvelope bounds;
        for(const auto& edge:preview)for(const auto& point:edge.points)bounds.include(point);
        check(bounds.valid,"Native target preview is empty");near(bounds.minimum.z,low);near(bounds.maximum.z,high);
    };
    calculate(250*std::numbers::pi,-3,7);
    part.constructions.front().offset=9;calculate(300*std::numbers::pi,-3,9);
    p.extent_mode=document::ProfileExtentMode::Symmetric;calculate(450*std::numbers::pi,-9,9);
    p.result_type=document::ProfileResultType::Thin;p.thin_mode=document::ThinMode::Symmetric;p.thin_thickness=1;
    calculate(180*std::numbers::pi,-9,9);
    p.direction=document::ExtrusionDirection::Reverse;part.constructions.front().offset=-9;calculate(180*std::numbers::pi,-9,9);
    p.end_targets_reverse.front().reference.owner_id="missing-plane";
    calculate(180*std::numbers::pi,-9,9); // Symmetry does not evaluate the unused reverse reference.
    p.extent_mode=document::ProfileExtentMode::TwoSides;
    bool rejected=false;try{auto resolved=part;resolved.resolve_constructions();static_cast<void>(resolved.kernel_operations());}catch(const std::exception&){rejected=true;}
    check(rejected,"Native missing datum end reference was accepted");
}

void coarse_target_classification() {
    kernel::ViewerReferenceGeometry packet;
    packet.vertices={{0,0,5},{1,0,5},{0,1,5}};packet.triangles={0,1,2};
    packet.triangle_references={{"source","original-face",{}}};
    document::ExtrusionParameters::EndTarget requested;requested.reference=packet.triangle_references.front();
    const auto curved=document::resolve_profile_target(requested,packet);
    check(curved && curved->kind==document::EndTargetKind::Face && curved->fallback_triangles.size()==3,
        "A coarse original face was guessed to be planar from its rendering");
    auto support=std::make_shared<kernel::SurfaceGeometry>();support->origin={0,0,5};
    packet.triangle_references.front().surface=support;
    const auto plane=document::resolve_profile_target(requested,packet);
    check(plane && plane->kind==document::EndTargetKind::Plane && plane->fallback_triangles.empty(),"Persisted analytic plane was not resolved");
    requested.reference.semantic_key="plane";packet.triangle_references={requested.reference};
    check(document::resolve_profile_target(requested,packet)->kind==document::EndTargetKind::Plane,"Native datum plane requires no OCCT metadata");
}
void analytic_target_plane() {
    for(unsigned orientation=0;orientation<3;++orientation)for(bool reverse:{false,true})for(double side:{-1.,1.}) {
        kernel::ViewerReferenceGeometry packet;auto support=std::make_shared<kernel::SurfaceGeometry>();
        const std::array<kernel::Vec3,3> normals{{{1,0,0},{0,1,0},{1./3,2./3,2./3}}};
        const auto n=normals[orientation];support->axis=n;support->reversed=reverse;
        support->origin={5*side*n.x,5*side*n.y,5*side*n.z};
        // Coarse, shifted, nearly degenerate display data deliberately differs
        // from the exact authored support, which must define the cap.
        packet.vertices={{101,202,303},{102,202,303},{101,202+1e-14,303+1e-14}};
        packet.triangles={0,1,2};packet.triangle_references={{"source","analytic-plane",{}}};
        packet.triangle_references.front().surface=support;
        document::ExtrusionParameters::EndTarget requested;requested.reference=packet.triangle_references.front();
        const auto target=document::resolve_profile_target(requested,packet);
        check(target&&target->kind==document::EndTargetKind::Plane&&target->fallback_triangles.empty(),"Exact plane depended on a display triangle");
        const auto p=target->fallback_origin,a=target->fallback_normal;const double sign=reverse?-1.:1.;
        check(std::hypot(p.x-support->origin.x,p.y-support->origin.y,p.z-support->origin.z)<1e-12&&
            std::hypot(a.x-sign*n.x,a.y-sign*n.y,a.z-sign*n.z)<1e-12,"Exact target plane lost its frame or orientation");
        const auto distance=document::axis_target_distance({}, {side*n.x,side*n.y,side*n.z},*target);
        check(distance&&std::abs(*distance-5)<1e-12,"Exact target distance changed with display tessellation");
        auto conflicting=std::make_shared<kernel::SurfaceGeometry>(*support);conflicting->origin.x+=n.x;
        conflicting->origin.y+=n.y;conflicting->origin.z+=n.z;
        packet.triangles.insert(packet.triangles.end(),{0,1,2});packet.triangle_references.push_back(packet.triangle_references.front());
        packet.triangle_references.back().surface=conflicting;
        bool rejected=false;try{static_cast<void>(document::resolve_profile_target(requested,packet));}catch(const std::runtime_error&){rejected=true;}
        check(rejected,"Conflicting exact planes with one reference identity were accepted");
    }
}
void original_body_targets(const kernel::OcctKernel& kernel) {
    zima::test::ProfilePrism stock;stock.length=stock.width=stock.height=20;stock.translation={-10,-10,0};
    kernel::HistoryOperation source{"original-stock",stock,kernel::BooleanOperation::Add};source.body.id="source-body";
    const auto source_packet=kernel.evaluate_history({source}).back().mesh.original_references;
    const auto top=std::ranges::find_if(source_packet.triangle_references,[](const auto& ref) {
        return ref.surface && ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane && std::abs(ref.surface->origin.z-20)<1e-8 && std::abs(ref.surface->axis.z)>.9;
    });check(top!=source_packet.triangle_references.end(),"Missing original source top");
    auto profile_ops=profile();
    auto feature=*std::ranges::find_if(profile_ops,[](const auto& op){return std::holds_alternative<kernel::ExtrusionRequest>(op.primitive);});
    auto& request=std::get<kernel::ExtrusionRequest>(feature.primitive);
    request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;request.target_face=*top;request.target_is_datum=false;
    request.target_plane_origin={0,0,400};request.target_plane_normal={0,0,1};
    feature.body.id="profile-body";feature.body.translation={5,0,0};feature.body.rotation_degrees={0,90,0};
    source.body.translation={10,0,0};source.body.rotation_degrees={0,90,0};
    std::vector<kernel::HistoryOperation> operations{source,feature};
    auto calculated=kernel.evaluate_history(operations);near(calculated.back().volume,8000+625*std::numbers::pi);
    const auto first_key=calculated.back().body_boundaries.at("profile-body").back().source_fingerprint;
    operations.front().body.translation.x=12;
    calculated=kernel.evaluate_history_incremental(operations,calculated);near(calculated.back().volume,8000+675*std::numbers::pi);
    check(first_key!=calculated.back().body_boundaries.at("profile-body").back().source_fingerprint,"Source body placement reused an obsolete dependent result");
    operations.back().body.translation.x=7;
    calculated=kernel.evaluate_history_incremental(operations,calculated);near(calculated.back().volume,8000+625*std::numbers::pi);
    // A new process has only persisted boundaries, not the live original-face chain.
    kernel::OcctKernel cold;
    std::get<kernel::ExtrusionRequest>(operations.front().primitive).direction.z=22;
    calculated=cold.evaluate_history_incremental(operations,calculated);near(calculated.back().volume,8800+675*std::numbers::pi);
    operations.front().suppressed=true;bool rejected=false;
    try{static_cast<void>(cold.evaluate_history_incremental(operations,calculated));}catch(const std::exception&){rejected=true;}
    check(rejected,"A suppressed source reused an old original target");

    // Removing the visible top of a stock does not remove its original face.
    source.body={};feature.body={};
    zima::test::ProfilePrism trim=stock;trim.translation.z=10;
    kernel::HistoryOperation cut{"top-removal",trim,kernel::BooleanOperation::Subtract};
    operations={source,cut,feature};
    calculated=kernel.evaluate_history(operations);near(calculated.back().volume,4000+250*std::numbers::pi);
    trim.translation.z=8;operations[1].primitive=static_cast<kernel::ExtrusionRequest>(trim);
    calculated=kernel.evaluate_history_incremental(operations,calculated);near(calculated.back().volume,3200+300*std::numbers::pi);
    check(std::ranges::any_of(calculated.back().mesh.original_references.triangle_references,[&](const auto& ref){return ref==*top;}),"Original stock reference disappeared after a cut");
}

void curved_body_target(const kernel::OcctKernel& kernel) {
    zima::test::SphericalRevolution sphere;sphere.radius=20;sphere.translation={0,0,30};
    kernel::HistoryOperation source{"sphere-target",sphere,kernel::BooleanOperation::Add};source.body.id="sphere-body";source.body.translation={0,0,10};
    const auto packet=kernel.evaluate_history({source}).back().mesh.original_references;
    auto profile_ops=profile();auto feature=*std::ranges::find_if(profile_ops,[](const auto& op){return std::holds_alternative<kernel::ExtrusionRequest>(op.primitive);});
    feature.body.id="curved-profile-body";feature.body.translation={0,0,5};
    auto& request=std::get<kernel::ExtrusionRequest>(feature.primitive);request.extent=kernel::ExtrusionRequest::Extent::UpToSurface;
    request.centerlines.origin_enabled=request.centerlines.centroid_enabled=true;
    request.target_face=packet.triangle_references.front();request.target_is_datum=false;
    for(std::size_t i=0;i<packet.triangle_references.size();++i)if(packet.triangle_references[i]==request.target_face)
        for(std::size_t j=0;j<3;++j){auto point=packet.vertices[packet.triangles[i*3+j]];point.z-=5;request.target_surface_triangles.push_back(point);}
    const double sphere_volume=4.0/3*std::numbers::pi*8000;
    const double profile_volume=25*std::numbers::pi*35-2*std::numbers::pi/3*(8000-std::pow(375,1.5));
    auto body=kernel.evaluate_history({source,feature}).back();near(body.volume,sphere_volume+profile_volume);
    std::set<std::string> automatic_endpoints;
    for(const auto& point:body.mesh.original_references.points) {
        if(point.reference.owner_id!=feature.owner_id||point.reference.semantic_key.find("from:centerline:from:")==std::string::npos)continue;
        if(point.reference.semantic_key.starts_with("profile:path-point:end:")) {
            near(point.position.z,20);automatic_endpoints.insert(point.reference.semantic_key);
        }
        if(point.reference.semantic_key.starts_with("profile:path-point:start:")) {
            near(point.position.z,5);automatic_endpoints.insert(point.reference.semantic_key);
        }
    }
    check(automatic_endpoints.size()==4,"Curved limit lost automatic origin/centroid endpoints");
    request.symmetric_limit=true;
    body=kernel.evaluate_history({source,feature}).back();near(body.volume,sphere_volume+2*profile_volume);
    check(faces(body).size()==4,"Curved extrusion lost the original sphere, two caps or profile side");
    const auto& original=body.mesh.original_references;std::set<std::string> caps;
    for(std::size_t i=0;i<original.triangle_references.size();++i) {
        const auto& ref=original.triangle_references[i];if(ref.owner_id!=feature.owner_id)continue;
        const bool end=ref.semantic_key.starts_with("end:from:"),start=ref.semantic_key.starts_with("start:from:");
        if(!end&&!start)continue;
        caps.insert(ref.semantic_key);
        for(std::size_t j=0;j<3;++j) {
            const auto point=original.vertices[original.triangles[i*3+j]];
            near(std::hypot(point.x,point.y,point.z-(end?40:-30)),20);
        }
    }
    check(caps.size()==2,"Mirrored sphere limits lost a cap identity");
}

void zero_corner_limits(const kernel::OcctKernel& kernel) {
    auto part=document::PartDocument::load("cpp/tests/fixtures/sketch/form-edge-limits.prtz");part.history.front().feature.type=document::FeatureType::Modeling;part.resolve_constructions();
    for(int mode=0;mode<5;++mode) {
        auto variant=part;
        auto& definition=variant.history.front().feature;
        if(mode>=1&&mode<=3){definition.result_type=document::ProfileResultType::Thin;definition.thin_thickness=.5;definition.thin_mode=static_cast<document::ThinMode>(mode-1);}
        if(mode==4) {
            // The user's open contour is valid for Surface/Thin. A Solid
            // requires a closed region: this triangle has a whole top edge
            // on both Origin limits, not only one zero-length contact.
            auto closed=sketcher::Sketch::create_default();closed.id=variant.sketches.front().id;closed.owner_container_id=variant.history.front().id;
            static_cast<void>(closed.add_segment(-5,0,5,0));static_cast<void>(closed.add_segment(5,0,0,-8));static_cast<void>(closed.add_segment(0,-8,-5,0));
            variant.sketches={closed};definition.result_type=document::ProfileResultType::Solid;variant.resolve_constructions();
        }
        {

            const auto unchanged=variant.serialized();
            const auto preview=variant.feature_preview_edges(variant.history.front(),{});
            check(!preview.empty(),"Zero-corner cyan preview is empty");
            bool corner{};
            for(const auto& edge:preview)for(const auto& p:edge.points){check(p.y<=1e-6&&p.z<=1e-6,"Zero-corner cyan preview crossed a target plane");corner|=std::abs(p.y)<1e-6&&std::abs(p.z)<1e-6;}
            check(corner,"Zero-corner cyan preview lost the zero-length contact");
            check(variant.serialized()==unchanged,"Cyan preview changed persisted document data");
            const auto reopened=document::PartDocument::from_serialized(unchanged);
            const auto repeated=reopened.feature_preview_edges(reopened.history.front(),{});
            check(repeated.size()==preview.size(),"Native reopen changed cyan preview");
            for(std::size_t i=0;i<preview.size();++i){check(repeated[i].reference==preview[i].reference&&repeated[i].points.size()==preview[i].points.size(),"Native reopen changed preview identities");for(std::size_t j=0;j<preview[i].points.size();++j){near(repeated[i].points[j].x,preview[i].points[j].x);near(repeated[i].points[j].y,preview[i].points[j].y);near(repeated[i].points[j].z,preview[i].points[j].z);}}
        }
        auto operations=variant.kernel_operations();
        const auto body=kernel.evaluate_history(operations).back();
        check(mode==0?body.volume==0&&body.surface_area>1:body.volume>1,"Zero-corner limit produced empty geometry");
        for(const auto& p:body.mesh.vertices)check(p.y<=1e-6&&p.z<=1e-6,"Zero-corner extrusion crossed a target plane");
    }
    std::cout<<"FORM-EDGE zero-corner Surface, three Thin modes, closed Solid and native cyan previews passed\n";
}



void mirrored_rounded_thin(const kernel::OcctKernel& kernel) {
    for(const bool rounded:{false,true})for(const bool mirrored:{false,true})for(const bool reverse_normal:{false,true})
    for(const auto offsets:{std::pair{0.,3.},std::pair{-3.,0.},std::pair{-1.5,1.5}}) {
        kernel::ExtrusionRequest r;r.direction={reverse_normal?-12.:12.,0,0};
        r.wall=kernel::ProfileWall{offsets.first,offsets.second,{}};
        const auto point=[&](double x,double y){return kernel::Vec3{0,(mirrored?-1:1)*(700+x),y};};
        kernel::ExtrusionRequest::CurvedProfile profile;
        const auto line=[&](double a,double b,double c,double d){profile.curves.push_back(kernel::ExtrusionRequest::LineCurve{point(a,b),point(c,d)});};
        const auto arc=[&](double a,double b,double c,double d,double e,double f){profile.curves.push_back(kernel::ExtrusionRequest::ArcCurve{point(a,b),point(c,d),point(e,f)});};
        const double t=6/std::sqrt(2.);
        line(6,0,54,0);arc(54,0,54+t,6-t,60,6);line(60,6,60,24);arc(60,24,54+t,24+t,54,30);
        line(54,30,6,30);arc(6,30,6-t,24+t,0,24);line(0,24,0,6);arc(0,6,6-t,6-t,6,0);
        if(rounded)r.outer_profile=profile;
        else r.outer_profile=kernel::ExtrusionRequest::PolygonProfile{{point(0,0),point(60,0),point(60,30),point(0,30)}};
        r.profile_region_id="rounded";r.outer_boundary_id="loop";
        for(int i=0;i<(rounded?8:4);++i){r.outer_edge_source_ids.push_back("curve-"+std::to_string(i));r.outer_vertex_source_ids.push_back("point-"+std::to_string(i));}
        const auto body=kernel.evaluate_history({{"rounded",r,kernel::BooleanOperation::Add}}).back();
        const auto area=[&](double offset){return (60-2*offset)*(30-2*offset)-(rounded?(4-std::numbers::pi)*std::pow(6-offset,2):0.);};
        near(body.volume,std::abs(area(offsets.first)-area(offsets.second))*12);
        check(body.calculation_errors.empty(),"Mirrored rounded Thin failed");
        double low_y=1e100,high_y=-1e100,low_z=1e100,high_z=-1e100;
        for(const auto& p:body.mesh.vertices){low_y=std::min(low_y,std::abs(p.y));high_y=std::max(high_y,std::abs(p.y));low_z=std::min(low_z,p.z);high_z=std::max(high_z,p.z);}
        near(low_y,700+offsets.first);near(high_y,760-offsets.first);
        near(low_z,offsets.first);near(high_z,30-offsets.first);
        kernel::Sweep3DRequest sweep;sweep.thin=true;
        sweep.thin_first=offsets.first;sweep.thin_second=offsets.second;
        sweep.path_points={{0,0,0},r.direction};sweep.path_point_ids={"start","end"};
        sweep.path_segments.push_back({"guide",{0,0,0},r.direction});
        kernel::Sweep3DRequest::Section section;section.profile_id="section";section.point_id="start";
        section.profile_normal={reverse_normal?-1.:1.,0,0};
        section.profile.region_id=r.profile_region_id;section.profile.outer_boundary_id=r.outer_boundary_id;
        section.profile.outer_profile=r.outer_profile;section.profile.outer_edge_source_ids=r.outer_edge_source_ids;
        section.profile.outer_vertex_source_ids=r.outer_vertex_source_ids;sweep.sections={section};
        auto swept=kernel.evaluate_history({{"rounded-sweep",sweep,kernel::BooleanOperation::Add}}).back();
        kernel.ensure_body_properties(swept);
        near(swept.volume,std::abs(area(offsets.first)-area(offsets.second))*12);
        check(swept.calculation_errors.empty(),"Dependent rounded Thin Sweep failed");
    }
    std::cout<<"Rounded/polygon Thin Extrusion and Sweep: both windings, directions, all three thickness sides, analytical volume and actual extrusion material bounds passed\n";
}

void collapsed_rounded_thin(const kernel::OcctKernel& kernel) {
    for(const bool mirrored:{false,true})for(const bool reverse_normal:{false,true}) {
        kernel::ExtrusionRequest request;request.direction={reverse_normal?-10.:10.,0,0};
        request.wall=kernel::ProfileWall{0.,5.,{}};
        const auto point=[&](double x,double y){return kernel::Vec3{0,(mirrored?-1:1)*(700+x),y};};
        kernel::ExtrusionRequest::CurvedProfile profile;
        const auto line=[&](double a,double b,double c,double d){profile.curves.push_back(kernel::ExtrusionRequest::LineCurve{point(a,b),point(c,d)});};
        const auto arc=[&](double a,double b,double c,double d,double e,double f){profile.curves.push_back(kernel::ExtrusionRequest::ArcCurve{point(a,b),point(c,d),point(e,f)});};
        const double t=5/std::sqrt(2.);
        line(5,0,45,0);arc(45,0,45+t,5-t,50,5);line(50,5,50,45);arc(50,45,45+t,45+t,45,50);
        line(45,50,5,50);arc(5,50,5-t,45+t,0,45);line(0,45,0,5);arc(0,5,5-t,5-t,5,0);
        request.outer_profile=profile;request.profile_region_id="collapse-region";request.outer_boundary_id="collapse-loop";
        for(int i=0;i<8;++i){request.outer_edge_source_ids.push_back("curve-"+std::to_string(i));request.outer_vertex_source_ids.push_back("point-"+std::to_string(i));}

        const auto body=kernel.evaluate_history({{"collapsed-rounded",request,kernel::BooleanOperation::Add}}).back();
        const double outer_area=2500-(4-std::numbers::pi)*25;
        const double inner_area=40*40;
        near(body.volume,(outer_area-inner_area)*10);
        check(body.calculation_errors.empty(),"Exact-radius Thin offset failed");
        const auto original_faces=faces(body);
        const auto repeated=kernel.evaluate_history({{"collapsed-rounded",request,kernel::BooleanOperation::Add}}).back();
        check(faces(repeated)==original_faces,"Exact-radius Thin offset changed stable face identities");

        kernel::Sweep3DRequest sweep;sweep.thin=true;sweep.thin_first=0.;sweep.thin_second=5.;
        sweep.path_points={{0,0,0},request.direction};sweep.path_point_ids={"start","end"};
        sweep.path_segments.push_back({"guide",{0,0,0},request.direction});
        kernel::Sweep3DRequest::Section section;section.profile_id="section";section.point_id="start";
        section.profile_normal={reverse_normal?-1.:1.,0,0};section.profile.region_id=request.profile_region_id;
        section.profile.outer_boundary_id=request.outer_boundary_id;section.profile.outer_profile=request.outer_profile;
        section.profile.outer_edge_source_ids=request.outer_edge_source_ids;section.profile.outer_vertex_source_ids=request.outer_vertex_source_ids;
        sweep.sections={section};
        auto swept=kernel.evaluate_history({{"collapsed-rounded-sweep",sweep,kernel::BooleanOperation::Add}}).back();
        kernel.ensure_body_properties(swept);near(swept.volume,(outer_area-inner_area)*10);
        check(swept.calculation_errors.empty(),"Dependent exact-radius Thin Sweep failed");

        request.wall->second_offset=5.01;
        const auto beyond_radius=kernel.evaluate_history({{"beyond-collapsed-rounded",request,kernel::BooleanOperation::Add}}).back();
        check(beyond_radius.volume>0&&beyond_radius.calculation_errors.empty(),"Valid Thin offset beyond the corner radius failed");
        request.wall->second_offset=25.01;
        bool rejected=false;try{static_cast<void>(kernel.evaluate_history({{"closed-rounded",request,kernel::BooleanOperation::Add}}));}catch(const std::exception&){rejected=true;}
        check(rejected,"Thin offset beyond the profile inradius was accepted");
    }
    std::cout<<"Exact-radius Thin corner collapse: both windings and directions, Extrusion/Sweep volume, stable identities, continued valid offset and inradius rejection passed\n";
}

void split_cylinder_limits(const kernel::OcctKernel& kernel) {
    for(int mode=0;mode<3;++mode)for(double radius:{10.,12.})for(double side:{-1.,1.}) {
        auto part=document::PartDocument::create_default();
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;static_cast<void>(sketch.add_circle(0,0,radius));
        auto source=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=source.id;
        source.feature.symmetric=mode==1;source.feature.sides[0].length=20;
        if(mode==2){source.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;source.feature.sides[1].length=30;}
        part.history={source};part.sketches={sketch};
        document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Cylinder"));
        graph.insert({document::PartHistoryKind::Feature,source.id});part.set_body_history(graph);part.resolve_constructions();
        auto operations=part.kernel_operations();const auto stock=kernel.evaluate_history(operations).back();
        const auto& packet=stock.mesh.original_references;
        kernel::FaceReference target;
        for(std::size_t i=0;i<packet.triangle_references.size();++i) {
            const auto& face=packet.triangle_references[i];
            if(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder){target=face;break;}
        }
        check(target.valid(),"Split cylinder fixture has no requested half");
        kernel::ExtrusionRequest request;request.outer_profile=kernel::ExtrusionRequest::PolygonProfile{
            {{-2,side*20,-5},{2,side*20,-5},{2,side*20,5},{-2,side*20,5}}};
        request.direction={0,-side*20,0};request.extent=kernel::ExtrusionRequest::Extent::UpToSurface;
        request.target_face=target;request.target_is_datum=false;
        request.profile_region_id="cross-seam";request.outer_boundary_id="rim";
        request.outer_edge_source_ids={"a","b","c","d"};request.outer_vertex_source_ids={"p","q","r","s"};
        // Keep the actual selected half's display packet: the exact supporting
        // surface, rather than these triangles, must determine both ends.
        for(std::size_t i=0;i<packet.triangle_references.size();++i)if(packet.triangle_references[i]==target)
            for(std::size_t j=0;j<3;++j)request.target_surface_triangles.push_back(packet.vertices[packet.triangles[i*3+j]]);
        const auto z=std::ranges::minmax(request.target_surface_triangles,{},&kernel::Vec3::z);
        check(z.min.z>=-1e-8||z.max.z<=1e-8,"Cylinder fixture does not exercise a one-sided trimmed support");
        for(double correction:{0.,-2.,1.25}) {
        auto corrected=request;
        if(correction!=0) {
            corrected.extent=kernel::ExtrusionRequest::Extent::Blind;
            corrected.ordered_end_limit.emplace();corrected.ordered_end_limit->path_correction=correction;
            kernel::OrderedUpToPatch patch;patch.source_reference=target;
            patch.target={false,target,false,{},{},request.target_surface_triangles};
            corrected.ordered_end_limit->patches={patch};
        }
        kernel::FeatureGroupRequest preview_group;preview_group.children.push_back(corrected);
        const auto preview=kernel.calculate_feature_preview({"cross-seam",preview_group},stock);
        check(!preview.empty(),"Cylindrical limit produced no exact preview");
        bool contact=false,start=false;
        for(const auto& edge:preview) {
            check(edge.reference.owner_id=="cross-seam"&&!edge.parameter_seam,
                "Cylindrical preview contains stock edges or a parameter seam");
            for(const auto p:edge.points) {
                check(p.x>=-2-1e-6&&p.x<=2+1e-6&&p.z>=-5-1e-6&&p.z<=5+1e-6,
                    "Cylindrical preview exceeds its authored profile");
                const bool on_start=std::abs(p.y-side*20)<1e-5;
                const double y=p.y+side*correction;
                const bool on_contact=std::abs(p.x*p.x+y*y-radius*radius)<1e-5&&y*side>0;
                check(on_start||on_contact,"Preview endpoint misses the independent cylinder equation");
                start|=on_start;contact|=on_contact;
            }
        }
        check(start&&contact,"Cylindrical preview omits a start or contact boundary");
        kernel::HistoryOperation dependent{"cross-seam",corrected,kernel::BooleanOperation::Add};dependent.body.id="dependent";
        operations.push_back(dependent);
        const auto result=kernel.evaluate_history(operations).back();
        const double integral=2*std::sqrt(radius*radius-4)+radius*radius*std::asin(2/radius);
        near(result.volume,stock.volume+10*(80-integral)+40*correction);
        check(result.calculation_errors.empty(),"Extrusion across the cylinder split failed");
        const auto repeated=kernel.evaluate_history(operations).back();
        near(repeated.volume,result.volume);check(faces(repeated)==faces(result),"Cylinder limit changed face identities");
        operations.pop_back();
        }
    }
    std::cout<<"Cylinder limits: one-sided, symmetric and unequal two-sided source; both contact sides, radius edits, positive/negative corrections, exact preview equations, analytical volume and stable identities passed\n";
}

void supplied_extrusion(const kernel::OcctKernel& kernel,const char* source) {
    const auto part=document::PartDocument::load(std::filesystem::u8path(source));
    const auto unchanged=part.serialized();
    const auto result=kernel.evaluate_history(part.kernel_operations());
    check(!result.empty()&&result.back().calculation_errors.empty()&&result.back().volume>0,"Supplied extrusion failed regeneration");
    check(part.serialized()==unchanged,"Supplied extrusion evaluation changed authored data");
    const auto copy=std::filesystem::temp_directory_path()/("zima-extrusion-"+document::PartDocument::create_default().document_id+".prtz");
    part.save(copy,result);std::vector<kernel::BodyResult> saved;
    const auto reopened=document::PartDocument::load(copy,&saved);
    const auto cold=kernel.evaluate_history(reopened.kernel_operations());
    near(saved.back().volume,result.back().volume);near(cold.back().volume,result.back().volume);
    check(cold.back().calculation_errors.empty(),"Supplied extrusion failed after native reopen");
    check(faces(cold.back())==faces(result.back()),"Supplied extrusion changed face identities after reopen");
    check(reopened.history==part.history,"Supplied extrusion round trip changed history");
    std::filesystem::remove(copy);
    std::cout<<"Supplied extrusion document: unchanged authored history, regeneration, save/reopen, cold volume and face identities passed; volume="<<result.back().volume<<std::endl;
}

}
int main(int argc,char**){try{kernel::OcctKernel kernel;if(const auto* source=std::getenv("ZIMA_VERIFY_EXTRUSION_FILE")){supplied_extrusion(kernel,source);return 0;}if(std::getenv("ZIMA_VERIFY_NATIVE_POINT_LIMITS_ONLY")){native_point_limits(kernel);return 0;}if(argc>1){zero_corner_limits(kernel);return 0;}native_point_limits(kernel);split_cylinder_limits(kernel);mirrored_rounded_thin(kernel);collapsed_rounded_thin(kernel);limits(kernel);cuts(kernel);native_limits(kernel);coarse_target_classification();analytic_target_plane();original_body_targets(kernel);curved_body_target(kernel);zero_corner_limits(kernel);std::cout<<"Independent extrusion limits, inclined planes, Thin, identity and cache passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
