#pragma once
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
#include <optional>


namespace zima::test::rigid_render {
using kernel::Vec3;
using kernel::RigidTransform;
inline void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
inline std::vector<float> vertices(const kernel::ViewerMesh& mesh,const RigidTransform& pose={}) {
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
    std::optional<QMatrix4x4> projection;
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
        shader.setUniformValue("viewProjection",projection.value_or(camera));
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
    QImage oracle(const kernel::ViewerMesh& mesh,const RigidTransform& pose={}) {
        const auto data=vertices(mesh,pose);
        start(30);shader.setUniformValue("instances",0);
        QOpenGLBuffer buffer(QOpenGLBuffer::VertexBuffer);buffer.create();buffer.bind();
        buffer.allocate(data.data(),int(data.size()*sizeof(float)));attributes(buffer);
        gl->glDrawArrays(GL_TRIANGLES,0,GLsizei(data.size()/6));gl->glFinish();return target.toImage();
    }
};
inline void equivalent(const QImage& a,const QImage& b) {
    check(a.size()==b.size()&&!a.isNull(),"Framebuffer comparison unavailable");
    double difference=0;std::size_t mismatched=0;
    for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x) {
        const auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);
        const int error=std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue());
        difference+=error;if(error>30)++mismatched;
    }
    check(difference/(a.width()*a.height()*3)<.5&&mismatched<double(a.width()*a.height())*.002,"Instanced positions, occlusion or normals differ from CPU raster oracle");
}
} // namespace zima::test::rigid_render
