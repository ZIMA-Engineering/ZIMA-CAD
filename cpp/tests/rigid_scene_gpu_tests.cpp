#include "rigid_scene_gpu_fixture.hpp"
#include <QApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QMatrix4x4>
#include <QImage>
#include <chrono>
#include <iostream>
#include <map>

using namespace zima;
using namespace zima::test::rigid_render;
namespace {
using kernel::Vec3;
using kernel::RigidTransform;
std::shared_ptr<const viewer::RigidSceneGeometry> geometry(unsigned subdivisions=1) {
    auto mesh=std::make_shared<kernel::ViewerMesh>();mesh->vertices={{-3,-2,0},{3,-2,0},{0,2,0},{0,0,4}};
    mesh->triangles={0,2,1,0,1,3,1,2,3,2,0,3};
    for(unsigned i=0;i<4;++i)mesh->triangle_references.push_back({"body",std::to_string(i),{}});
    if(subdivisions>1) {
        auto dense=std::make_shared<kernel::ViewerMesh>();
        for(unsigned t=0;t<4;++t) {
            const auto a=mesh->vertices[mesh->triangles[t*3]],b=mesh->vertices[mesh->triangles[t*3+1]],c=mesh->vertices[mesh->triangles[t*3+2]];
            const auto point=[&](unsigned i,unsigned j) {const double u=double(i)/subdivisions,v=double(j)/subdivisions;return Vec3{a.x+(b.x-a.x)*u+(c.x-a.x)*v,a.y+(b.y-a.y)*u+(c.y-a.y)*v,a.z+(b.z-a.z)*u+(c.z-a.z)*v};};
            const auto triangle=[&](Vec3 p,Vec3 q,Vec3 r) {const auto start=std::uint32_t(dense->vertices.size());dense->vertices.insert(dense->vertices.end(),{p,q,r});dense->triangles.insert(dense->triangles.end(),{start,start+1,start+2});dense->triangle_references.push_back(mesh->triangle_references[t]);};
            for(unsigned i=0;i<subdivisions;++i)for(unsigned j=0;j<subdivisions-i;++j) {
                triangle(point(i,j),point(i+1,j),point(i,j+1));
                if(i+j+1<subdivisions)triangle(point(i+1,j),point(i+1,j+1),point(i,j+1));
            }
        }
        mesh=std::move(dense);
    }
    return std::make_shared<const viewer::RigidSceneGeometry>(std::move(mesh));
}
void verify(Harness& harness) {
    const auto source=geometry(),other=geometry();
    viewer::RigidScene scene({{"1:a",source,{}},{"1:b",other,{{1,0,0,0,1,0,0,0,1},{12,8,2}}},{"1:c",source,{{1,0,0,0,1,0,0,0,1},{7,12,0}}}});
    viewer::RigidSceneGpuInstances gpu(scene);check(gpu.batch_count()==2&&gpu.instance_count(0)==2&&gpu.instance_count(1)==1,"Repeated source geometry not grouped");
    const auto initial_uploads=harness.geometry_uploads;harness.render(gpu);
    check(harness.geometry_uploads==initial_uploads+2,"Source buffers not shared");
    for(int step=1;step<=24;++step) {
        auto poses=scene.poses();poses[0]={kernel::inertia_frame({step*11.,step*7.,step*13.}),{8,8,3}};
        const auto bytes=gpu.upload_bytes();check(scene.set_poses(poses),"GPU fixture pose rejected");
        bool stale=false;try{gpu.bind(0,2);}catch(const std::logic_error&){stale=true;}check(stale,"Stale GPU pose accepted for draw");
        harness.render(gpu);const auto actual=harness.target.toImage();equivalent(actual,harness.oracle(scene));
        if(step==24&&!qEnvironmentVariable("ZIMA_RIGID_CAPTURE").isEmpty())check(actual.save(qEnvironmentVariable("ZIMA_RIGID_CAPTURE")),"Cannot save native prototype capture");
        check(gpu.upload_bytes()==bytes+64,"Motion uploaded more than the changed instance matrix");
        const auto calls=gpu.upload_calls();harness.render(gpu);check(gpu.upload_calls()==calls,"Unchanged repaint uploaded poses");
        check(harness.geometry_uploads==initial_uploads+2,"Motion uploaded source vertices");
    }
    scene.reset();harness.render(gpu);equivalent(harness.target.toImage(),harness.oracle(scene));
    std::cout<<"GPU rigid instances: 24 rotated frames and Reset match CPU raster oracle, shared geometry, transformed normals/depth, stale-pose rejection and 64 bytes per changed pose passed\n";
}
void benchmark(Harness& harness,unsigned subdivisions) {
    const auto source=geometry(subdivisions);
    for(const std::size_t count:{100,1000,10000})for(const std::size_t moving:{5,20,100}) {
        std::vector<viewer::RigidSceneInstance> instances;
        for(std::size_t i=0;i<count;++i) {const auto id=std::to_string(i);instances.push_back({std::to_string(id.size())+":"+id,source,{{1,0,0,0,1,0,0,0,1},{double(i%100)*8,double(i/100)*8,0}}});}
        const auto prepare_start=std::chrono::steady_clock::now();
        viewer::RigidScene scene(std::move(instances));viewer::RigidSceneGpuInstances gpu(scene);
        auto poses=scene.poses();std::vector<double> timings;constexpr float extent=800.F;
        harness.render(gpu,extent);const auto geometry_uploads=harness.geometry_uploads,bytes=gpu.upload_bytes();
        const auto prepare_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-prepare_start).count();
        for(int frame=1;frame<=60;++frame) {
            const auto start=std::chrono::steady_clock::now();
            for(std::size_t i=0;i<moving;++i)poses[i*count/moving].rotation=kernel::inertia_frame({0,frame*2.,frame*3.});
            check(scene.set_poses(poses),"Benchmark motion rejected");harness.render(gpu,extent);
            timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        }
        std::sort(timings.begin(),timings.end());
        check(harness.geometry_uploads==geometry_uploads&&gpu.upload_bytes()==bytes+60*moving*64,"Benchmark rebuilt geometry or uploaded static poses");
        std::cout<<count<<" instances / "<<moving<<" scattered moving / "<<source->mesh().triangles.size()/3<<" triangles each, first prepared frame="<<prepare_ms<<" ms; 60 GPU-completed frames p50="<<timings[30]<<" ms p95="<<timings[57]<<" ms max="<<timings.back()<<" ms; "<<moving*64<<" pose bytes/frame, one instanced draw (prototype only)\n";
    }
}
}
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    try {
        QSurfaceFormat format;format.setVersion(3,3);format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(24);
        QOpenGLContext context;context.setFormat(format);check(context.create(),"OpenGL context unavailable");
        QOffscreenSurface surface;surface.setFormat(context.format());surface.create();check(context.makeCurrent(&surface),"Offscreen OpenGL surface unavailable");
        {Harness harness;std::cout<<"Renderer: "<<reinterpret_cast<const char*>(harness.gl->glGetString(GL_RENDERER))<<'\n';verify(harness);harness.geometry_buffers.clear();benchmark(harness,1);harness.geometry_buffers.clear();benchmark(harness,16);}
        context.doneCurrent();return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
