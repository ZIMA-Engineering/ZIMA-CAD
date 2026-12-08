#include "planar_motion_fixture.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/transition_edge_display.hpp>
#include <QApplication>
#include <QTemporaryDir>
#include <QSurfaceFormat>
#include <QImage>
#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QBuffer>
#include <iostream>
#include <nlohmann/json.hpp>
using namespace zima;
using namespace zima::assembly;
using namespace zima::test::motion_fixture;
namespace {
kernel::ViewerMesh material(kernel::ViewerMesh mesh) {
    mesh.points.clear();mesh.axes.clear();mesh.dimensions.clear();mesh.constraint_markers.clear();mesh.original_references={};
    std::erase_if(mesh.edges,[](const auto& e){return e.overlay||e.reference.semantic_key.starts_with("origin:");});
    for(auto& edge:mesh.edges)if(kernel::opposite_feature_side_faces(edge))edge.parameter_seam=false;
    std::erase_if(mesh.edges,[](const auto& e){return e.parameter_seam||kernel::smooth_transition_junction(e);});
    return mesh;
}
void equivalent(const QImage& a,const QImage& b) {
    check(!a.isNull()&&a.size()==b.size(),"Missing production framebuffer");
    double sum=0;std::size_t changed=0;
    for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x) {
        const auto p=a.pixel(x,y),q=b.pixel(x,y);
        const int error=std::abs(qRed(p)-qRed(q))+std::abs(qGreen(p)-qGreen(q))+std::abs(qBlue(p)-qBlue(q));
        sum+=error;if(error>30)++changed;
    }
    const double mean=sum/(a.width()*a.height()*3),fraction=double(changed)/(a.width()*a.height());
    if(mean>=.5||fraction>=.002) {
        a.save("build/verification/rigid-motion-actual.png");b.save("build/verification/rigid-motion-expected.png");
        std::cerr<<"Frame error mean="<<mean<<" fraction="<<fraction<<'\n';
        check(false,"Moving production frame differs from independent fresh native scene");
    }
}
std::vector<std::string> paths(const PreparedPlanarMotion& motion) {
    std::vector<std::string> result;for(const auto& p:motion.poses())result.push_back(InstancePath{}.child(p.occurrence_id).encoded());return result;
}
void verify(QApplication& app,const Fixture& f,bool perspective) {
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);
    viewer::MeshView actual,expected;actual.resize(640,480);expected.resize(640,480);
    actual.set_mesh(material(session.document().build_scene()));expected.set_mesh(material(session.document().build_scene()));
    actual.show();expected.show();app.processEvents();
    actual.set_projection_mode(perspective?viewer::ProjectionMode::Perspective:viewer::ProjectionMode::Orthographic);
    actual.fit_all();expected.set_projection_mode(actual.projection_mode());expected.set_camera_state(actual.camera_state());
    actual.grabFramebuffer();expected.grabFramebuffer();
    const auto contract=actual.selection_contract();check(actual.begin_rigid_motion(paths(motion)),"Production motion preparation failed");
    check(actual.selection_contract().empty(),"Manual mode exposes stationary construction picking");
    const auto uploads=actual.property("gpuMeshUploadCount").toULongLong();
    const auto source=session.document().serialized();const auto calculations=kernel::body_calculation_count.load();
    std::vector<double> elapsed;
    std::map<std::string,kernel::SurfaceStyle> styles;const char* colors[]{"#56778d","#ceab46","#689bdf","#d67264"};
    const auto native_paths=paths(motion);
    for(std::size_t i=0;i<4;++i){auto& s=styles[native_paths[i]];s.color=colors[i];s.metallic=i==2?.8:0;s.roughness=i==2?.2:.7;}
    std::size_t frames=0;
    for(bool dark:{false,true,false}) {
        auto palette=actual.palette();palette.setColor(QPalette::Window,dark?QColor("#282d32"):QColor("#eef1f3"));
        palette.setColor(QPalette::Text,dark?Qt::white:Qt::black);actual.setPalette(palette);expected.setPalette(palette);
        for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,viewer::DisplayMode::NoHiddenEdges,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
            actual.set_display_mode(mode);expected.set_display_mode(mode);
            for(int step=0;step<6;++step) {
                // Opacity order changes while the same material VBO remains live.
                styles[native_paths[2]].color=step%2?"#7070a0e8":"#689bdf";
                actual.set_body_surface_styles({},styles);expected.set_body_surface_styles({},styles);
                const double theta=.5+step*.25;QElapsedTimer timer;timer.start();
                check(motion.move_to(session,-theta).valid(),"Native motion solve failed");
                std::vector<kernel::RigidTransform> poses;for(const auto& p:motion.poses())poses.push_back(p);
                check(actual.set_rigid_motion_poses(poses),"Production renderer rejected valid transforms");
                const auto image=actual.grabFramebuffer();elapsed.push_back(timer.nsecsElapsed()/1e6);
                auto oracle_doc=f.document;const auto positions=oracle(theta,1,f.branch);
                for(std::size_t i=0;i<positions.size();++i)
                    pose(oracle_doc.components[i],add(f.origin,kernel::inertia_transform(f.frame,{positions[i].origin[0],positions[i].origin[1],0})),
                        multiply(f.frame,kernel::inertia_frame({0,0,positions[i].angle*180/pi})));
                expected.set_mesh(material(oracle_doc.build_scene()),false);expected.set_camera_state(actual.camera_state());
                equivalent(image,expected.grabFramebuffer());++frames;
                check(actual.property("gpuMeshUploadCount").toULongLong()==uploads,"Motion rebuilt source material buffers");
                const auto bytes=actual.property("rigidMotionMatrixUploadBytes").toULongLong();
                check(actual.set_rigid_motion_poses(poses),"Repeated poses rejected");actual.grabFramebuffer();
                check(actual.property("rigidMotionMatrixUploadBytes").toULongLong()==bytes,"Unchanged poses uploaded matrices again");
                if(frames==23&&!qEnvironmentVariable("ZIMA_RIGID_MOTION_CAPTURE").isEmpty())check(image.save(qEnvironmentVariable("ZIMA_RIGID_MOTION_CAPTURE")),"Motion screenshot save failed");
            }
        }
    }
    auto invalid=std::vector<kernel::RigidTransform>(4);invalid[1].rotation[0]=2;
    const auto before=actual.grabFramebuffer();check(!actual.set_rigid_motion_poses(invalid),"Nonrigid transform accepted");
    equivalent(before,actual.grabFramebuffer());
    check(session.document().serialized()==source&&!session.can_undo()&&kernel::body_calculation_count.load()==calculations,"Presentation modified native construction or calculated geometry");
    actual.end_rigid_motion();check(actual.selection_contract()==contract,"Manual mode did not restore ordinary picking contract");
    expected.set_mesh(material(f.document.build_scene()),false);expected.set_camera_state(actual.camera_state());
    equivalent(actual.grabFramebuffer(),expected.grabFramebuffer());
    check(actual.property("gpuMeshUploadCount").toULongLong()==uploads,"Leaving motion uploaded construction again");
    std::sort(elapsed.begin(),elapsed.end());
    std::cout<<frames<<" production frames, perspective="<<perspective<<", branch="<<f.branch<<", solve/publish/grabFramebuffer p50="<<elapsed[elapsed.size()/2]<<" ms p95="<<elapsed[elapsed.size()*95/100]<<" ms\n";
}
void curved(QApplication& app,const std::filesystem::path& directory) {
    auto part=document::PartDocument::create_default();const auto cylinder=test::circular_feature(part,8,24);
    part.history={cylinder};document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Cylinder"));
    graph.insert({document::PartHistoryKind::Feature,cylinder.id});part.set_body_history(graph);
    kernel::OcctKernel kernel;const auto bodies=kernel.evaluate_history(part.kernel_operations());
    const auto file=directory/"cylinder.prtz";part.save(file,bodies);
    auto document=AssemblyDocument::create_default();
    for(int i=0;i<3;++i) {
        auto item=AssemblyDocument::create_part_occurrence("Repeated cylinder",part.document_id,file,bodies.back());
        item.placement.x=i==0?-12:i==1?12:0;item.placement.y=i==2?26:0;document.components.push_back(item);
    }
    document.synchronize_history();
    std::array<std::string,3> ids;for(int i=0;i<3;++i)ids[i]=InstancePath{}.child(document.components[i].occurrence_id).encoded();
    // Two nested leaves share one moving owning Assembly prefix; the third
    // occurrence reuses the same source but remains passive.
    const std::string prefix="5:group";
    QImage bitmap(8,8,QImage::Format_RGB32);bitmap.fill(QColor("#ff8b18"));
    for(int y=0;y<8;++y)for(int x=0;x<8;++x)if((x+y)%2)bitmap.setPixelColor(x,y,QColor("#3355dd"));
    QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);check(bitmap.save(&buffer,"PNG"),"Decal bitmap failed");
    kernel::ViewerImage decal;decal.reference={"artwork","cap",prefix+ids[0]};decal.data_base64=png.toBase64().toStdString();
    const std::array<kernel::Vec3,4> corners{{{-15,-3,24.001},{-9,-3,24.001},{-9,3,24.001},{-15,3,24.001}}};
    for(int i:{0,1,2,0,2,3}){decal.surface_vertices.push_back(corners[i]);decal.surface_uv.push_back({i==1||i==2?1.:0.,i>=2?1.:0.});}
    const auto scene=[&](const AssemblyDocument& doc,const kernel::RigidTransform& delta) {
        auto mesh=material(doc.build_scene());
        const auto qualify=[&](auto& ref){if(ref.instance_path==ids[0]||ref.instance_path==ids[1])ref.instance_path=prefix+ref.instance_path;};
        for(auto& ref:mesh.triangle_references)qualify(ref);for(auto& edge:mesh.edges)qualify(edge.reference);
        auto artwork=decal;for(auto& p:artwork.surface_vertices)p=delta.point(p);mesh.images.push_back(std::move(artwork));return mesh;
    };
    auto pixels=std::make_shared<kernel::SurfaceImage>();pixels->width=8;pixels->height=8;pixels->digest="motion-checker";
    for(int y=0;y<8;++y)for(int x=0;x<8;++x){const auto c=bitmap.pixelColor(x,y);pixels->rgb.insert(pixels->rgb.end(),{std::uint8_t(c.red()),std::uint8_t(c.green()),std::uint8_t(c.blue())});}
    kernel::SurfaceStyle style;style.color="#aac4da";style.metallic=.6;style.roughness=.3;style.texture.emplace();style.texture->image=pixels;style.texture->size_mm={16,16};
    viewer::MeshView actual,expected;for(auto* view:{&actual,&expected}){view->resize(640,480);view->set_mesh(scene(document,{}));view->show();}
    app.processEvents();actual.fit_all();expected.set_camera_state(actual.camera_state());actual.grabFramebuffer();expected.grabFramebuffer();
    check(!actual.begin_rigid_motion({prefix,prefix+ids[0]})&&!actual.begin_rigid_motion({"invalid"}),"Ambiguous motion paths accepted");
    check(actual.begin_rigid_motion({prefix}),"Nested motion prefix preparation failed");
    const auto uploads=actual.property("gpuMeshUploadCount").toULongLong();
    std::size_t count{};
    for(bool perspective:{false,true})for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,viewer::DisplayMode::NoHiddenEdges,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
        for(auto* view:{&actual,&expected}){view->set_projection_mode(perspective?viewer::ProjectionMode::Perspective:viewer::ProjectionMode::Orthographic);view->set_display_mode(mode);}
        for(int step=0;step<5;++step) {
            const kernel::RigidTransform delta{kernel::inertia_frame({step*14.,step*-11.,step*19.}),{step*3.,step*-2.,step*4.}};
            auto oracle=document;for(int i=0;i<2;++i) {
                const auto& p=document.components[i].placement;
                pose(oracle.components[i],delta.point({p.x,p.y,p.z}),delta.rotation);
            }
            actual.set_body_surface_styles({},{{prefix,style},{ids[2],{"#706ec88f",.5,0}}});
            auto transformed=style;const auto inverse=delta.inverse();
            for(int r=0;r<3;++r){for(int c=0;c<3;++c)transformed.texture->frame[r*4+c]=inverse.rotation[r*3+c];
                transformed.texture->frame[r*4+3]=r==0?inverse.translation.x:r==1?inverse.translation.y:inverse.translation.z;}
            expected.set_body_surface_styles({},{{prefix,transformed},{ids[2],{"#706ec88f",.5,0}}});
            check(actual.set_rigid_motion_poses(std::array{delta}),"Curved rigid motion rejected");
            expected.set_mesh(scene(oracle,delta),false);expected.set_camera_state(actual.camera_state());
            std::cout<<"Curved frame "<<++count<<" projection="<<perspective<<" mode="<<int(mode)<<" step="<<step<<'\n';
            equivalent(actual.grabFramebuffer(),expected.grabFramebuffer());
            check(actual.property("gpuMeshUploadCount").toULongLong()==uploads,"Curved motion rebuilt source geometry");
        }
    }
    actual.end_rigid_motion();
    check(actual.begin_rigid_motion({prefix}),"Motion could not restart");actual.set_mesh(scene(document,{}),false);
    check(!actual.rigid_motion_active(),"Source publication retained stale motion palette");
    std::cout<<count<<" curved production frames: nested/repeated/passive sources, smooth silhouettes, texture, decal and clipping passed\n";
}
}
namespace {
#include "combined_motion_view_tests.inc"
}
int main(int argc,char** argv){try{
    QSurfaceFormat format;format.setVersion(3,3);format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(24);QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc,argv);QTemporaryDir root;check(root.isValid(),"Missing fixture directory");
    combined_motion(app);if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMBINED_MOTION_ONLY"))return 0;
    for(int branch:{-1,1}) {
        const auto dir=std::filesystem::path(root.path().toStdString())/std::to_string(branch);std::filesystem::create_directories(dir);
        const auto f=fixture(dir,1,branch,branch<0,false);for(bool perspective:{false,true})verify(app,f,perspective);
    }
    curved(app,std::filesystem::path(root.path().toStdString()));
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
