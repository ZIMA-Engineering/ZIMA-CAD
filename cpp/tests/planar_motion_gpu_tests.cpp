#include "planar_motion_fixture.hpp"
#include "rigid_scene_gpu_fixture.hpp"
#include <zima/assembly/planar_motion_scene.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <QTemporaryDir>

using namespace zima;
namespace mf=zima::test::motion_fixture;
namespace gpu_test=zima::test::rigid_render;
namespace {
QMatrix4x4 matrix(const kernel::RigidTransform& pose) {
    QMatrix4x4 result;
    for(int row=0;row<3;++row)for(int col=0;col<3;++col)result(row,col)=float(pose.rotation[3*row+col]);
    result(0,3)=float(pose.translation.x);result(1,3)=float(pose.translation.y);result(2,3)=float(pose.translation.z);
    return result;
}
std::size_t changed_pixels(const QImage& a,const QImage& b) {
    std::size_t changed=0;
    for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x) {
        const auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);
        if(std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue())>30)++changed;
    }
    return changed;
}
void verify(const std::filesystem::path& directory,int branch,bool rotated,bool axes) {
    auto fixture=mf::fixture(directory,1,branch,rotated,axes);
    fixture.document.mechanisms[0].joints[0].lower=-2.3;
    fixture.document.mechanisms[0].joints[0].upper=-.2;
    assembly::AssemblySession session(fixture.document);
    const auto serialized=session.document().serialized();const auto calculations=kernel::body_calculation_count.load();
    const kernel::RigidTransform parent{kernel::inertia_frame({11,-15,21}),{20,-10,40}};
    gpu_test::Harness harness;
    QMatrix4x4 projection;projection.ortho(-15.F,105.F,-70.F,70.F,-200.F,200.F);
    harness.projection=projection*matrix((parent*kernel::RigidTransform{fixture.frame,fixture.origin}).inverse());
    const auto started=std::chrono::steady_clock::now();
    assembly::PreparedPlanarMotion motion(session,fixture.document.mechanisms[0].id);
    assembly::PreparedPlanarMotionScene display(session,motion,parent,"3:top");
    viewer::RigidSceneGpuInstances gpu(display.scene());
    harness.render(gpu);
    const auto first_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    const auto initial=harness.target.toImage();const auto uploads=harness.geometry_uploads;
    std::size_t visible_pixels=0;
    for(int y=0;y<initial.height();++y)for(int x=0;x<initial.width();++x)
        if(initial.pixelColor(x,y).blue()>40)++visible_pixels;
    mf::check(visible_pixels>1000,"Native GPU fixture did not show calculated material");
    std::vector<double> timings;
    for(int step=1;step<=48;++step) {
        const double theta=.7+(step<=24?step:48-step)*.06;
        const auto bytes=gpu.upload_bytes();const auto frame_start=std::chrono::steady_clock::now();
        mf::check(motion.move_to(session,-theta).valid()&&display.synchronize(session,motion),"Native GPU motion failed");
        harness.render(gpu);
        timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-frame_start).count());
        mf::check(gpu.upload_bytes()==bytes+3*64&&harness.geometry_uploads==uploads,"Native motion uploaded static matrices or source vertices");
        const auto actual=harness.target.toImage();
        // Independent circle intersection supplies the native placements. Only
        // this correctness oracle rebuilds the ordinary Assembly scene.
        auto expected=fixture.document;const auto poses=mf::oracle(theta,1,branch);
        for(std::size_t i=0;i<poses.size();++i) {
            mf::pose(expected.components[i],mf::add(fixture.origin,kernel::inertia_transform(fixture.frame,{poses[i].origin[0],poses[i].origin[1],0})),
                mf::multiply(fixture.frame,kernel::inertia_frame({0,0,poses[i].angle*180/mf::pi})));
        }
        gpu_test::equivalent(actual,harness.oracle(expected.build_scene(),parent));
        if(step==24)mf::check(changed_pixels(initial,actual)>1000,"Native motion did not change presented material");
        if(step==12&&branch==1&&rotated&&!axes&&!qEnvironmentVariable("ZIMA_NATIVE_MOTION_CAPTURE").isEmpty())
            mf::check(actual.save(qEnvironmentVariable("ZIMA_NATIVE_MOTION_CAPTURE")),"Cannot save native mechanism capture");
        const auto calls=gpu.upload_calls();harness.render(gpu);
        mf::check(gpu.upload_calls()==calls,"Unchanged native frame uploaded pose matrices");
    }
    const auto retained=display.scene().poses();const auto bytes=gpu.upload_bytes();
    mf::check(motion.move_to(session,-2.31).motion.status==mechanisms::MotionStatus::LimitReached,"Native GPU limit was not enforced");
    mf::check(display.synchronize(session,motion)&&display.scene().poses()==retained,"Rejected motion changed the displayed pose");
    harness.render(gpu);gpu_test::equivalent(harness.target.toImage(),initial);
    mf::check(gpu.upload_bytes()==bytes,"Rejected motion uploaded a partial path");
    mf::check(motion.move_to(session,-1.2).valid()&&display.synchronize(session,motion),"Reset setup failed");harness.render(gpu);
    motion.reset();mf::check(display.synchronize(session,motion),"Native GPU Reset failed");harness.render(gpu);
    gpu_test::equivalent(harness.target.toImage(),initial);
    mf::check(session.document().serialized()==serialized&&!session.can_undo()&&session.revision()==0&&kernel::body_calculation_count.load()==calculations,
        "GPU motion altered native history, construction or calculated material");
    std::sort(timings.begin(),timings.end());
    std::cout<<"Native linkage branch="<<branch<<" rotated="<<rotated<<" axes="<<axes<<": 48 independent raster comparisons + limit + Reset passed; "
        <<"first prepared GPU frame="<<first_ms<<" ms; solve/publication/draw/glFinish p50="<<timings[24]<<" ms p95="<<timings[45]<<" ms max="<<timings.back()
        <<" ms, 192 matrix bytes/frame, "<<uploads<<" immutable source buffers (no production UI)\n";
}
}
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    try {
        QTemporaryDir root;mf::check(root.isValid(),"Missing native GPU fixture directory");
        QSurfaceFormat format;format.setVersion(3,3);format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(24);
        QOpenGLContext context;context.setFormat(format);mf::check(context.create(),"OpenGL context unavailable");
        QOffscreenSurface surface;surface.setFormat(context.format());surface.create();mf::check(context.makeCurrent(&surface),"Offscreen OpenGL surface unavailable");
        std::cout<<"Renderer: "<<reinterpret_cast<const char*>(context.extraFunctions()->glGetString(GL_RENDERER))<<'\n';
        std::size_t index=0;
        for(int branch:{-1,1})for(bool rotated:{false,true})for(bool axes:{false,true}) {
            const auto directory=std::filesystem::path(root.path().toStdString())/std::to_string(++index);std::filesystem::create_directories(directory);
            verify(directory,branch,rotated,axes);
        }
        context.doneCurrent();return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
