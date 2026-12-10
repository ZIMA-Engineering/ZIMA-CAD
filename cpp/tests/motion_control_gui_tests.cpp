#include "planar_motion_fixture.hpp"
#include <zima/assembly/planar_motion_input.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <QApplication>
#include <QTemporaryDir>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QPalette>
#include <QImage>
#include <QSurfaceFormat>
#include <iostream>
#include <nlohmann/json.hpp>
using namespace zima;
using namespace zima::assembly;
using namespace zima::test::motion_fixture;
namespace {
void mouse(viewer::MeshView& view,QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons) {
    QMouseEvent event(type,p,view.mapToGlobal(p.toPoint()),button,buttons,Qt::NoModifier);
    QApplication::sendEvent(&view,&event);
}
void run(QApplication& app,const Fixture& f,bool perspective,bool dark) {
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);PlanarMotionInput input(session,motion);
    viewer::MeshView view;view.resize(720,520);view.set_mesh(session.document().build_scene());
    auto palette=view.palette();palette.setColor(QPalette::Window,dark?QColor("#282d32"):QColor("#eef1f3"));
    palette.setColor(QPalette::Text,dark?Qt::white:Qt::black);view.setPalette(palette);
    view.set_view_direction({0,0,1},0,false,0);
    view.set_projection_mode(perspective?viewer::ProjectionMode::Perspective:viewer::ProjectionMode::Orthographic);
    view.fit_points({{-20,-30,-5},{110,90,10}});view.show();app.processEvents();
    unsigned began=0,ended=0,canceled=0,moved=0;std::optional<kernel::Vec3> projection_probe;
    std::vector<std::string> paths;for(const auto& p:motion.poses())paths.push_back(InstancePath{}.child(p.occurrence_id).encoded());
    const auto publish=[&] {
        std::vector<kernel::RigidTransform> poses;for(const auto& p:motion.poses())poses.push_back(p);
        check(view.set_rigid_motion_poses(poses),"View rejected accepted native poses");
    };
    const auto install=[&] {
        if(!view.rigid_motion_active())check(view.begin_rigid_motion(paths),"Could not prepare moving material in View");
        publish();
        view.set_motion_control_callbacks([&]()->std::optional<viewer::MotionControl> {
            const auto h=input.handle(12);if(!h)return {};
            viewer::MotionControl c;c.grip=projection_probe.value_or(h->position);
            c.guides.push_back({h->center,h->position});
            for(int i=0;i<48;++i){const double a=2*pi*i/48,b=2*pi*(i+1)/48;
                c.guides.push_back({{12*std::cos(a),12*std::sin(a),0},{12*std::cos(b),12*std::sin(b),0}});}
            return c;
        },[&](auto o,auto d){const bool ok=input.begin(o,d,12,.001);if(ok)++began;return ok;},
        [&](auto o,auto d){const auto result=input.move(o,d);check(result.status==MotionInputStatus::Moved||result.status==MotionInputStatus::Unchanged||result.status==MotionInputStatus::AtLimit,"View supplied invalid ray");publish();++moved;},
        [&](bool cancel){check(input.finish(cancel),"View could not finish native input");publish();++ended;if(cancel)++canceled;});
    };
    const auto project=[&](kernel::Vec3 p){projection_probe=p;const auto projected=view.motion_control_handle_position();projection_probe.reset();check(projected.has_value(),"Missing projected motion handle");return *projected;};
    const auto target=[&](double angle){return project({12*std::cos(angle),12*std::sin(angle),0});};
    // The production camera uses float matrices. Independently intersect its
    // actual supplied ray with native Z=0 instead of treating a projected
    // double-precision world point as an exact inverse of that float projection.
    const auto ray_angle=[&](QPointF p){const auto r=view.ray_at(p);check(r.has_value(),"Missing camera ray");
        const auto& [o,d]=*r;return std::atan2(o.y-o.z*d.y/d.z,o.x-o.z*d.x/d.z);};
    const auto draw=[&]{app.processEvents();const auto image=view.grabFramebuffer();check(!image.isNull(),"No real View framebuffer");return image;};
    install();draw();const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
    const auto revision=session.revision();const auto serialized=session.document().serialized();const auto calculations=kernel::body_calculation_count.load();
    const auto construction=motion.poses();
    // Click alone does not move or commit, and release is delivered exactly once.
    auto p=*view.motion_control_handle_position();mouse(view,QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
    mouse(view,QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
    check(began==1&&ended==1&&motion.poses()==construction,"Short handle click moved construction");
    for(int pass=0;pass<4;++pass) {
        const auto start=motion.poses();const auto start_input=motion.input();
        p=*view.motion_control_handle_position();const auto press_angle=ray_angle(p);mouse(view,QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        const double angle=-start_input+.55;
        const auto q=target(angle);const double delta=ray_angle(q)-press_angle;
        const double expected=start_input-std::atan2(std::sin(delta),std::cos(delta));
        mouse(view,QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);draw();
        check(std::abs(motion.input()-expected)<1e-10&&motion.poses()!=start,"Real View drag disagrees with camera-ray equations");
        check(std::abs(motion.input()+angle)<1e-4,"View projection error exceeds control tolerance");
        if(pass%2==0) {
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(&view,&escape);
            check(motion.poses()==start&&motion.input()==start_input,"Escape did not restore exact drag-start pose");
        }
        mouse(view,QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);draw();
        check(!input.active(),"Pointer release left active input");
    }
    check(began==5&&ended==5&&canceled==2&&moved==4,"Drag lifecycle duplicated or lost callbacks");
    const auto accepted=motion.poses();
    for(int action=0;action<8;++action) {
        p=*view.motion_control_handle_position();mouse(view,QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        mouse(view,QEvent::MouseMove,target(-motion.input()+.5),Qt::NoButton,Qt::LeftButton);
        if(action==0){QEvent deactivate(QEvent::WindowDeactivate);QApplication::sendEvent(&view,&deactivate);}
        if(action==1){QEvent ungrab(QEvent::UngrabMouse);QApplication::sendEvent(&view,&ungrab);}
        if(action==2){view.hide();view.show();app.processEvents();}
        if(action==3)view.set_motion_control_callbacks({},{},{},{});
        if(action==4)mouse(view,QEvent::MouseMove,p,Qt::NoButton,Qt::NoButton);
        if(action==5)mouse(view,QEvent::MouseButtonDblClick,*view.motion_control_handle_position(),Qt::LeftButton,Qt::LeftButton);
        if(action==6){QWheelEvent wheel(p,view.mapToGlobal(p.toPoint()),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(&view,&wheel);}
        if(action==7)view.set_mesh(session.document().build_scene(),false);
        check(!input.active()&&motion.poses()==accepted,"Interrupted pointer gesture retained partial motion");
        mouse(view,QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
        if(action==3||action==7)install();
    }
    check(canceled==10&&ended==13,"Interrupted gestures were finalized more than once");
    draw();const auto after_replacement=view.property("gpuMeshUploadCount").toULongLong();
    check(after_replacement==uploads,"Unchanged scene replacement did not retain the material upload");
    // Camera navigation stays independent; no helper requires a source upload.
    const auto saved_camera=view.camera_state();auto camera=saved_camera;camera[5]+=14;view.set_camera_state(camera);draw();view.set_camera_state(saved_camera);draw();
    check(view.property("gpuMeshUploadCount").toULongLong()==after_replacement,"Handle input rebuilt the material VBO");
    for(bool next_dark:{false,true,false}) {
        auto next=palette;next.setColor(QPalette::Window,next_dark?QColor("#282d32"):QColor("#eef1f3"));
        next.setColor(QPalette::Text,next_dark?Qt::white:Qt::black);view.setPalette(next);draw();
        check(motion.poses()==accepted&&view.property("gpuMeshUploadCount").toULongLong()==after_replacement,"Live theme change altered motion or rebuilt material");
    }
    view.setPalette(palette);
    check(session.revision()==revision&&session.document().serialized()==serialized&&!session.can_undo()&&kernel::body_calculation_count.load()==calculations,"View input changed native history or calculated material");
    const auto image=draw();const auto screenshot=qEnvironmentVariable("ZIMA_MOTION_CONTROL_CAPTURE");
    if(!screenshot.isEmpty()&&!perspective&&dark)check(image.save(screenshot),"Could not save View control capture");
    view.set_motion_control_callbacks({},{},{},{});check(!view.motion_control_handle_position(),"Retired command left a grip");
    view.end_rigid_motion();draw();check(!view.rigid_motion_active(),"Retired command left moved presentation");
    std::cout<<"View controls: "<<(perspective?"perspective":"orthographic")<<", "<<(dark?"dark":"light")<<", click/drag/release/Escape/interruption/navigation passed\n";
}
}
int main(int argc,char** argv){try{
    QSurfaceFormat format;format.setVersion(3,3);format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(24);QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc,argv);QTemporaryDir directory;check(directory.isValid(),"Missing GUI fixture directory");
    const auto f=fixture(std::filesystem::path(directory.path().toStdString()),1,1,false,false);
    for(bool perspective:{false,true})for(bool dark:{false,true})run(app,f,perspective,dark);
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
