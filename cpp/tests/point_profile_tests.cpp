#include <zima/document/catalogue.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <chrono>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/frame_parts.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/component_set.hpp>
#include <zima/workspace/component_set_edit.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/file_rename_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <zima/document/feature_rotation_axis.hpp>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <cmath>
#include <set>
#include <algorithm>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepClass3d_SolidClassifier.hxx>
#include <numbers>
#include <iostream>

using namespace zima;
namespace {
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
void near(double a,double b){if(!(std::abs(a-b)<1.e-7))throw std::runtime_error(std::to_string(a)+" vs "+std::to_string(b));}
#include "crossing_profile_tests.inc"
#include "frame_parts_tests.inc"
#include "heating_route_tests.inc"
#include "component_set_tests.inc"
void select_component_length(){
    using namespace workspace::component_set;
    const auto a=Option{"A","M10x30",{10,1.5},30.,{10.5,11,12}};
    const auto b=Option{"A","M10x25",{10,1.5},25.,{10.5,11,12}};
    const auto c=Option{"A","M10x40",{10,1.5},40.,{10.5,11,12}};
    const auto d=Option{"B","M10x35",{10,1.25},35.,{10.5,11,12}};
    const std::array series{a,c,b};
    check(select_screw(series,{},11.,25.,1.e-6)==2,"Exact grip length");
    check(select_screw(series,{},10.5,25.01,1.e-6)==0,"Next available screw");
    check(select_screw(series,{},12.,30.01,1.e-6)==1,"Gap between Family rows");
    check(!select_screw(series,{},11.,40.01,1.e-6),"Shorter screw accepted");
    check(!select_screw(series,{},10.,23.,1.e-6),"Unrecognized hole treated as clearance");
    check(!select_screw(std::array{a,b,c,d},{},11.,34.,1.e-6),"Ambiguous clearance");
    check(select_screw(std::array{a,b,c,d},Size{10,1.25},{},34.,1.e-6)==3,"Fine thread lost");
    check(!select_screw(std::array{a,b,c,d},Size{10,1.25},{},36.,1.e-6),"Thread pitch changed");
    check(!select_screw(std::array{a,b,a,c},{},11.,26.,1.e-6),"Ambiguous Family rows");
    check(!select_screw(series,Size{8,1.25},11.,24.,1.e-6),"Mismatched nominal accepted");
}
void curves(const std::filesystem::path& path,bool rotate,bool reverse_axis){
    workspace::Workspace live;
    kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Curves"));part.set_body_history(graph);
    const auto id=part.document_id;live.add_part(part);live.activate(id);
    auto sketch=sketcher::Sketch::create_default();
    auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
    auto& p=feature.feature;
    if(rotate){
        p.axis_segment_id=sketch.add_segment(0,reverse_axis?50.:-50.,0,reverse_axis?-50.:50.,1.e-6,true);
        sketch.segments.back().centerline=true;
    }
    (void)sketch.add_point(50,50,1.e-6,true);
    for(int i=1;i<=4;++i)(void)sketch.add_point(i*10,i*3);
    p.result_type=document::ProfileResultType::Curves;
    p.sides[0].operation=p.sides[1].operation=rotate?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
    p.sides[0].length=35.;p.sides[1].length=12.;
    p.sides[0].angle_degrees=120.;p.sides[1].angle_degrees=30.;
    workspace::commit_profile(live,engine,id,feature,workspace::ProfileEditMode::Create,sketch);
    auto& session=live.open_part(id)->session;
    const auto verify=[&](const auto& doc,bool reversed){
        const auto& c=*doc.find_container(feature.id);
        const auto mesh=doc.feature_result_mesh(c);
        check(mesh.edges.size()==4&&mesh.points.size()==8,"Unexpected number of curves or points");
        check(doc.feature_preview_edges(c,{}).size()==4,"Preview wire missing");
        auto published=doc.construction_viewer_mesh();
        const double sign=reversed?-1.:1.;
        for(int i=0;i<4;++i){
            const auto& edge=mesh.edges[i];
            const auto& source=sketch.points[sketch.points.size()-4+i].id;
            check(edge.reference.semantic_key=="curve:from:"+source,"Lost source ID");
            check(std::ranges::any_of(published.original_references.edges,[&](const auto& e){return e.reference==edge.reference;}),"Curve unavailable to references");
            for(int j:{0,1}){
                const auto& ref=edge.edge_treatment_endpoint_references.at(j);
                check(ref.semantic_key=="point:from:"+kernel::feature_side_parent_key({c.feature_id,j?kernel::FeatureSide::End:kernel::FeatureSide::Start,source}),"Lost logical endpoint");
                check(ref==mesh.points[2*i+j].reference,"Endpoint mismatch");
            }
            const auto follow=document::feature_rotation_axis_source(
                {{},edge.reference.owner_id,edge.reference.semantic_key},published.original_references,1.e-6);
            check(follow.has_value(),"Dependent rotation could not select the curve");
            near(std::abs(rotate?follow->direction.y:follow->direction.z),1.);
            const double r=(i+1)*10.;
            if(rotate){
                near(edge.points.front().z,-sign*.5*r);near(edge.points.back().z,sign*r*std::sqrt(.75));
                near(*edge.measured_length,r*std::numbers::pi*150./180.);
                for(int j=0;j<=60;++j){
                    const auto v=kernel::bspline_value(edge.exact_spline.value(),j/60.);
                    near(std::hypot(v.x,v.z),r);near(v.y,(i+1)*3.);
                }
            }else{
                near(edge.points.front().z,-sign*12.);near(edge.points.back().z,sign*35.);near(*edge.measured_length,47.);
            }
        }
        check(engine.evaluate_history(doc.kernel_operations()).back().calculation_errors.empty(),"Regeneration failed");
    };
    verify(session.document(),false);
    auto edited=*session.document().find_container(feature.id);edited.feature.reversed_sides=true;
    workspace::commit_profile(live,engine,id,edited,workspace::ProfileEditMode::Replace);
    verify(session.document(),true);check(session.undo(),"Undo unavailable");verify(session.document(),false);
    check(session.redo(),"Redo unavailable");verify(session.document(),true);
    session.document().save(path,session.calculated_boundaries());
    auto reopened=document::PartDocument::load(path);verify(reopened,true);
    auto& c=*reopened.find_container(feature.id);
    std::ranges::reverse(reopened.sketches[0].points);
    auto updated=reopened.feature_result_mesh(c);
    check(updated.edges.back().reference==session.document().feature_result_mesh(edited).edges.front().reference,"Identity depends on ordinal");
    if(rotate){
        c.feature.sides[0].rotation_extent=document::FeatureRotationExtent::Full;
        c.feature.sides[1].operation=document::FeatureSideOperation::None;
        const auto circles=reopened.feature_result_mesh(c);
        check(circles.edges.size()==4&&circles.points.empty(),"Full turn has artificial endpoints");
        for(const auto& e:circles.edges)check(e.points.front()==e.points.back(),"Open circle");
        (void)reopened.sketches[0].add_point(0,2);
        check(reopened.feature_result_mesh(c).edges.empty(),"On-axis point produced a fake circle");
    }
}
}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);QTemporaryDir tmp;
    try{
        if(argc==2&&std::string(argv[1])=="--catalogue-stock"){
            catalogue_stock();return 0;
        }
        check(tmp.isValid(),"Temporary directory");
        divided_frames(std::filesystem::path(tmp.path().toStdWString()));
        if(argc==2&&std::string(argv[1])=="--frame-division")return 0;
        for(bool rotate:{false,true})for(bool flip:{false,true})
            curves(std::filesystem::path(tmp.path().toStdWString())/"points.prtz",rotate,flip);
        std::cout<<"Point curves, direction, exact arcs, save, reopen, Undo and Redo passed"<<std::endl;
        select_component_length();
        assembled_sets(std::filesystem::path(tmp.path().toStdWString()));
        route_tee_bores(std::filesystem::path(tmp.path().toStdWString()));
        spline_tube_run(std::filesystem::path(tmp.path().toStdWString()));
        spatial_tube_ends(std::filesystem::path(tmp.path().toStdWString()));
        automatic_flange_set(std::filesystem::path(tmp.path().toStdWString()));
        automatic_elbow(std::filesystem::path(tmp.path().toStdWString()));
        flange_joint(std::filesystem::path(tmp.path().toStdWString()));
        heating_route(std::filesystem::path(tmp.path().toStdWString()));
        member_parts(std::filesystem::path(tmp.path().toStdWString()));
        crossing_limits();
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
