#include "../tests/profile_solid_fixture.hpp"
#include <zima/document/loft.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <QApplication>
#include <QThread>
#include <fstream>
#include <iostream>
#include <chrono>
namespace d=zima::document;namespace k=zima::kernel;namespace w=zima::workspace;namespace s=zima::sketcher;
namespace fs=std::filesystem;
void require(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
d::PartDocument part() {
    auto p=d::PartDocument::create_default();p.history.clear();p.sketches.clear();p.constructions.clear();p.history_order.clear();
    p.appearance.body={"#5B9DAE",.33,.55};return p;
}
void body(d::PartDocument& p) {
    d::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Example"));
    for(const auto& f:p.history)graph.insert({d::PartHistoryKind::Feature,f.id});p.set_body_history(graph);
}
double measure(const std::vector<k::BodyResult>& rows) {
    if(!rows.empty())for(const auto& [id,error]:rows.back().calculation_errors)std::cerr<<"Example error "<<id<<": "<<error<<'\n';
    require(!rows.empty()&&rows.back().calculation_errors.empty(),"Example calculation failed");
    const auto shape=k::read_calculated_body_shape(rows.back());require(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Invalid example geometry");
    GProp_GProps props;
    if(TopExp_Explorer(shape,TopAbs_SOLID).More())BRepGProp::VolumeProperties(shape,props);
    else BRepGProp::SurfaceProperties(shape,props);
    require(props.Mass()>0,"Nonpositive example volume or surface area");return props.Mass();
}
void capture(const fs::path& path,const d::PartDocument& p,const k::BodyResult& result) {
    zima::viewer::MeshView view;view.setAttribute(Qt::WA_DontShowOnScreen);view.resize(1000,800);
    view.set_mesh(result.mesh);view.set_body_surface_styles(p.appearance.body,{},{});
    view.set_standard_view(zima::viewer::StandardView::Isometric);view.set_display_mode(zima::viewer::DisplayMode::Shaded);
    if(path.stem()=="CUBES-FILLETS") {
        view.set_view_direction({-1,1,-.7});
        view.set_display_mode(zima::viewer::DisplayMode::ShadedWithEdges);
    }
    for(auto visibility:{zima::viewer::ReferenceVisibility::Origins,zima::viewer::ReferenceVisibility::Points,
        zima::viewer::ReferenceVisibility::Axes,zima::viewer::ReferenceVisibility::Planes,
        zima::viewer::ReferenceVisibility::Sketches,zima::viewer::ReferenceVisibility::Dimensions})view.set_reference_visibility(visibility,false);
    double framing=1.3;
    for(const auto& feature:p.history)if(feature.feature_kind==d::FeatureKind::GeneralSurface) {
        view.set_view_direction({1,-1,-.35});
        view.set_reference_visibility(zima::viewer::ReferenceVisibility::Sketches,true);
        view.set_transient_context_mesh(d::general_surface_definition_mesh(feature));
        framing=.75;
    }
    view.show();QApplication::processEvents();
    for(int n=0;n<36;++n){QApplication::processEvents();QThread::msleep(25);}
    auto bounds=std::vector<k::Vec3>(result.mesh.vertices.begin(),result.mesh.vertices.end());
    k::Vec3 center;for(const auto& v:bounds){center.x+=v.x;center.y+=v.y;center.z+=v.z;}
    center.x/=bounds.size();center.y/=bounds.size();center.z/=bounds.size();
    for(auto& v:bounds)v={center.x+framing*(v.x-center.x),center.y+framing*(v.y-center.y),center.z+framing*(v.z-center.z)};
    view.fit_points(bounds);
    for(int n=0;n<6;++n){QApplication::processEvents();QThread::msleep(25);}
    auto image=path;image.replace_extension(".png");
    require(view.grabFramebuffer().save(QString::fromStdWString(image.wstring())),"Hidden native example preview failed");
}
void verify_edit(const d::PartDocument& p,const std::vector<k::BodyResult>& cached,k::OcctKernel& kernel) {
    d::DocumentSession session(p,cached);auto edit=p;auto& feature=edit.history.back();
    if(feature.feature_kind==d::FeatureKind::Fillet||feature.feature_kind==d::FeatureKind::Chamfer)feature.edge_treatment.primary_size+=1;
    else if(feature.feature_kind==d::FeatureKind::Sweep2D) {
        auto& profile=feature.sweep2d.profiles.front();auto sketch=s::Sketch::from_serialized(profile.sketch_serialized);
        sketch.circles.front().radius+=1;profile.sketch_serialized=sketch.serialized();
    }else if(feature.feature_kind==d::FeatureKind::Loft) {
        auto& profile=feature.loft.sketches.back();auto sketch=s::Sketch::from_serialized(profile.sketch_serialized);
        sketch.circles.front().radius+=2;profile.sketch_serialized=sketch.serialized();
    }else if(feature.feature_kind==d::FeatureKind::GeneralSurface) {
        for(auto& definition:feature.general_surface.boundaries)if(definition.guide) {
            auto sketch=s::Sketch::from_serialized(definition.sketch_serialized);
            const auto middle=sketch.bsplines.front().control_point_ids[1];
            for(auto& point:sketch.points)if(point.id==middle)point.y*=1.2;
            definition.sketch_serialized=sketch.serialized();
        }
    }else if(feature.feature_kind==d::FeatureKind::Feature)feature.feature.sides[0].length+=5;
    else feature.extrusion.length_forward+=5;
    auto changed=w::calculate_part_with_resolved_references(kernel,edit,&cached);
    require(std::abs(measure(changed)-measure(cached))>1,"Example edit did not change its geometry");
    session.commit(edit,changed);require(session.undo()&&session.document().history==p.history,"Example Undo failed");
    require(std::abs(measure(session.calculated_boundaries())-measure(cached))<1e-7,"Example Undo did not restore geometry");
    require(session.redo()&&session.document().history==edit.history,"Example Redo failed");
    std::vector<k::BodyResult> reopened;auto result=d::PartDocument::from_serialized(edit.serialized(changed),&reopened);
    require(result.history==edit.history&&std::abs(measure(reopened)-measure(changed))<1e-7,"Edited example did not reopen");
}
void write(d::PartDocument p,const fs::path& file,k::OcctKernel& kernel) {
    body(p);auto calculated=w::calculate_part_with_resolved_references(kernel,p);const auto expected=measure(calculated);
    fs::create_directories(file.parent_path());p.save(file,calculated);
    std::vector<k::BodyResult> cached;auto loaded=d::PartDocument::load(file,&cached);
    require(loaded.history==p.history,"Example history changed on reopen");
    require(std::abs(measure(cached)-expected)<expected*1e-8,"Example cache changed on reopen");
    const auto start=std::chrono::steady_clock::now();auto fresh=w::calculate_part_with_resolved_references(kernel,loaded);
    require(std::abs(measure(fresh)-expected)<expected*1e-7,"Cold example regeneration differs");
    verify_edit(loaded,cached,kernel);
    std::cout<<file.filename().string()<<": measure="<<expected<<", cold="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s\n";
}
void author_network(const fs::path& directory,k::OcctKernel& kernel) {
    auto p=part();auto feature=d::create_general_surface();feature.name="Bowl - ellipse and two crossing guides";
    feature.general_surface.boundaries.resize(1);
    auto& perimeter=feature.general_surface.boundaries.front();auto sketch=s::Sketch::from_serialized(perimeter.sketch_serialized);
    static_cast<void>(sketch.add_ellipse(0,0,50,0,0,40));perimeter.sketch_serialized=sketch.serialized();
    for(unsigned i=0;i<2;++i) {
        auto guide=d::create_general_surface_sketch(feature);guide.guide=true;auto curve=s::Sketch::from_serialized(guide.sketch_serialized);
        const double half=i?40:50;static_cast<void>(curve.add_bspline({{-half,0},{0,-30},{half,0}},2));
        guide.sketch_serialized=curve.serialized();auto& placement=guide.sketch_feature->placement;
        placement.rotation_x=placement.absolute_rotation_x=90;placement.rotation_z=placement.absolute_rotation_z=i*90.;
        feature.general_surface.boundaries.push_back(std::move(guide));
    }
    d::reframe_general_surface(feature);p.history={feature};write(p,directory/"09-curve-network-bowl.prtz",kernel);
}
void author(const fs::path& directory,k::OcctKernel& kernel) {
    for(int variant=0;variant<3;++variant) {
        auto p=part();auto feature=zima::test::rectangular_feature(p,{60,40,30});
        feature.name=variant==0?"Extrusion - one side 30":variant==1?"Extrusion - symmetric 15 + 15":"Extrusion - two sides 10 + 25";
        feature.extrusion.extent_mode=variant==0?d::ProfileExtentMode::OneSide:variant==1?d::ProfileExtentMode::Symmetric:d::ProfileExtentMode::TwoSides;
        feature.extrusion.length_forward=variant==0?30:variant==1?15:10;feature.extrusion.length_reverse=25;
        p.history={feature};write(p,directory/("0"+std::to_string(variant+1)+"-extrusion.prtz"),kernel);
    }
    for(int variant=0;variant<3;++variant) {
        auto p=part();auto base=zima::test::rectangular_feature(p,{80,40,30});base.name="Base - symmetric extrusion";p.history={base};
        const auto calculated=w::calculate_part_with_resolved_references(kernel,p);
        const auto& edges=calculated.back().mesh.edges;
        const auto edge=std::ranges::find_if(edges,[](const auto& e){return e.points.size()>=2&&
            std::abs(e.points.front().x-40)<1e-7&&std::abs(e.points.back().x-40)<1e-7&&
            std::abs(e.points.front().y-20)<1e-7&&std::abs(e.points.back().y-20)<1e-7&&
            std::abs(e.points.front().z-e.points.back().z)>29;});
        require(edge!=edges.end(),"Example treatment edge missing");
        auto treatment=variant==2?d::PartDocument::create_chamfer_container({edge->reference}):d::PartDocument::create_fillet_container({edge->reference});
        treatment.name=variant==0?"Fillet - constant R6":variant==1?"Fillet - linear R3 to R8":"Chamfer - two distances 4 and 8";
        treatment.edge_treatment.primary_size=variant==0?6:variant==1?3:4;treatment.edge_treatment.secondary_size=8;
        require(!edge->edge_treatment_endpoint_references.empty(),"Example edge has no persisted endpoint");
        treatment.edge_treatment.route_start_vertices={edge->edge_treatment_endpoint_references.front()};
        if(variant==1)treatment.edge_treatment.fillet_mode=d::EdgeTreatmentParameters::FilletMode::Linear;
        if(variant==2)treatment.edge_treatment.chamfer_mode=d::EdgeTreatmentParameters::ChamferMode::TwoDistances;
        p.history.push_back(treatment);write(p,directory/("0"+std::to_string(variant+4)+"-edge-treatment.prtz"),kernel);
    }
    {
        auto p=part();auto sweep=d::PartDocument::create_sweep2d_container();sweep.name="Sweep - circular section on a curved path";
        auto path=s::Sketch::from_serialized(sweep.sweep2d.path_sketch);
        static_cast<void>(path.add_segment(0,0,0,40));static_cast<void>(path.add_arc(30,40,0,40,30,70,false,1e-6,true));
        static_cast<void>(path.add_segment(30,70,70,70));sweep.sweep2d.path_sketch=path.serialized();d::PartDocument::reframe_sweep2d_sketches(sweep);
        const auto station=d::PartDocument::sweep2d_route(sweep).stations.front();
        const auto index=d::PartDocument::ensure_sweep2d_profile(sweep,station.point_id,station.incoming);
        auto profile=s::Sketch::from_serialized(sweep.sweep2d.profiles[index].sketch_serialized);
        static_cast<void>(profile.add_circle(0,0,6));sweep.sweep2d.profiles[index].sketch_serialized=profile.serialized();
        p.history={sweep};write(p,directory/"07-curved-sweep.prtz",kernel);
    }
    {
        auto p=part();auto blend=d::create_loft();blend.name="Blend - three changing sections";blend.loft.profiles.clear();blend.loft.sketches.clear();
        for(int i=0;i<3;++i) {
            auto owned=d::create_loft_sketch(blend);auto sketch=s::Sketch::from_serialized(owned.sketch_serialized);sketch.plane_auto=false;
            static_cast<void>(sketch.add_circle(0,0,i==1?12:20));owned.sketch_feature->placement.z=i*35.;
            for(auto& reference:owned.sketch_feature->placement.references)if(reference.semantic_key=="origin:plane:xy")reference.offset=i*35.;
            owned.sketch_serialized=sketch.serialized();blend.loft.profiles.push_back(owned.sketch_feature->id);blend.loft.sketches.push_back(std::move(owned));
        }
        d::resolve_loft_sketches(blend,{});p.history={blend};write(p,directory/"08-three-section-blend.prtz",kernel);
    }
    author_network(directory,kernel);
}
int main(int argc,char** argv) {
    QApplication application(argc,argv);std::cout.setf(std::ios::unitbuf);
    try {require(argc==2||argc==3,"Usage: zima_create_command_examples DIRECTORY [--verify|--capture|--network]");
        const fs::path directory=fs::absolute(argv[1]);k::OcctKernel kernel;
        if(argc==2)author(directory,kernel);
        else if(std::string(argv[2])=="--network")author_network(directory,kernel);
        else for(const auto& entry:fs::directory_iterator(directory))if(entry.path().extension()==".prtz") {
            std::vector<k::BodyResult> cache;auto p=d::PartDocument::load(entry.path(),&cache);const auto expected=measure(cache);
            auto current=w::calculate_part_with_resolved_references(kernel,p);require(std::abs(measure(current)-expected)<expected*1e-7,"Shipped example differs on regeneration");
            verify_edit(p,current,kernel);
            if(std::string(argv[2])=="--capture")capture(entry.path(),p,current.back());
            std::cout<<"Verified "<<entry.path().filename().string()<<'\n';
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
