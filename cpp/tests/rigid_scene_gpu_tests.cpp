#include <zima/viewer/rigid_scene_gpu.hpp>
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
namespace {
using kernel::Vec3;
using kernel::RigidTransform;
void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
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
std::vector<float> vertices(const kernel::ViewerMesh& mesh,const RigidTransform& pose={}) {
    std::vector<float> out;
    for(std::size_t t=0;t<mesh.triangles.size();t+=3) {
        const auto a=mesh.vertices[mesh.triangles[t]],b=mesh.vertices[mesh.triangles[t+1]],c=mesh.vertices[mesh.triangles[t+2]];
        const Vec3 u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
        Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        const double length=std::hypot(n.x,n.y,n.z);n=pose.direction({n.x/length,n.y/length,n.z/length});
        for(auto p:{a,b,c}) {p=pose.point(p);out.insert(out.end(),{float(p.x),float(p.y),float(p.z),float(n.x),float(n.y),float(n.z)});}
    }
    return out;
}
// Limited prototype harness. Production material/depth/silhouette/selection
// integration stays in MeshView; this verifies matrix upload and raster math.
struct Harness {
    QOpenGLExtraFunctions* gl;
    QOpenGLShaderProgram shader;
    QOpenGLVertexArrayObject vao;
    QOpenGLFramebufferObject target{640,480,QOpenGLFramebufferObject::CombinedDepthStencil};
    struct Geometry {QOpenGLBuffer buffer{QOpenGLBuffer::VertexBuffer};GLsizei count{};};
    std::map<const viewer::RigidSceneGeometry*,std::unique_ptr<Geometry>> geometry_buffers;
    std::size_t geometry_uploads{};
    Harness():gl(QOpenGLContext::currentContext()->extraFunctions()) {
        check(target.isValid(),"Missing real OpenGL framebuffer");check(vao.create(),"Missing vertex array");vao.bind();
        check(shader.addShaderFromSourceCode(QOpenGLShader::Vertex,R"GLSL(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in mat4 pose;
uniform mat4 viewProjection;
uniform int instances;
out vec3 worldNormal;
void main(){mat4 m=mat4(1);if(instances!=0)m=pose;gl_Position=viewProjection*m*vec4(position,1);worldNormal=mat3(m)*normal;}
)GLSL"),"Vertex shader compilation failed");
        check(shader.addShaderFromSourceCode(QOpenGLShader::Fragment,R"GLSL(#version 330 core
in vec3 worldNormal;out vec4 color;
void main(){float light=.2+.8*abs(dot(normalize(worldNormal),normalize(vec3(.2,.3,1))));color=vec4(vec3(.15,.6,.8)*light,1);}
)GLSL"),"Fragment shader compilation failed");
        check(shader.link(),"Shader link failed");
    }
    void start(float extent) {
        target.bind();vao.bind();shader.bind();gl->glViewport(0,0,640,480);
        gl->glClearColor(.04F,.05F,.06F,1);gl->glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        gl->glEnable(GL_DEPTH_TEST);gl->glDepthFunc(GL_LEQUAL);gl->glDisable(GL_CULL_FACE);gl->glDisable(GL_BLEND);
        QMatrix4x4 camera;camera.ortho(-extent*.1F,extent*1.1F,-extent*.1F,extent*1.1F,-100.F,100.F);
        shader.setUniformValue("viewProjection",camera);
    }
    void attributes(QOpenGLBuffer& buffer) {
        buffer.bind();shader.enableAttributeArray(0);shader.setAttributeBuffer(0,GL_FLOAT,0,3,6*sizeof(float));
        shader.enableAttributeArray(1);shader.setAttributeBuffer(1,GL_FLOAT,3*sizeof(float),3,6*sizeof(float));
    }
    void render(viewer::RigidSceneGpuInstances& gpu,float extent=30) {
        start(extent);gpu.synchronize();shader.setUniformValue("instances",1);
        for(std::size_t batch=0;batch<gpu.batch_count();++batch) {
            const auto* source=&gpu.geometry(batch);auto& cached=geometry_buffers[source];
            if(!cached) {
                cached=std::make_unique<Geometry>();cached->buffer.create();cached->buffer.bind();
                const auto data=vertices(source->mesh());cached->count=GLsizei(data.size()/6);
                cached->buffer.allocate(data.data(),int(data.size()*sizeof(float)));++geometry_uploads;
            }
            attributes(cached->buffer);gpu.bind(batch,2);
            gl->glDrawArraysInstanced(GL_TRIANGLES,0,cached->count,GLsizei(gpu.instance_count(batch)));gpu.release(2);
        }
        gl->glFinish();check(gl->glGetError()==GL_NO_ERROR,"OpenGL instance drawing failed");
    }
    QImage oracle(const viewer::RigidScene& scene) {
        std::vector<float> data;
        for(std::size_t i=0;i<scene.instances().size();++i) {
            const auto part=vertices(scene.instances()[i].geometry->mesh(),scene.poses()[i]);data.insert(data.end(),part.begin(),part.end());
        }
        start(30);shader.setUniformValue("instances",0);QOpenGLBuffer buffer(QOpenGLBuffer::VertexBuffer);buffer.create();buffer.bind();buffer.allocate(data.data(),int(data.size()*sizeof(float)));attributes(buffer);
        gl->glDrawArrays(GL_TRIANGLES,0,GLsizei(data.size()/6));gl->glFinish();return target.toImage();
    }
};
void equivalent(const QImage& a,const QImage& b) {
    check(a.size()==b.size()&&!a.isNull(),"Framebuffer comparison unavailable");
    double difference=0;std::size_t mismatched=0;
    for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x) {
        const auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);
        const int error=std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue());
        difference+=error;if(error>30)++mismatched;
    }
    check(difference/(a.width()*a.height()*3)<.5&&mismatched<double(a.width()*a.height())*.002,"Instanced positions, occlusion or normals differ from CPU raster oracle");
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
