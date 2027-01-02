#include "print_view.hpp"
#include <zima/assembly/machine_motion.hpp>
#include <array>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QMatrix4x4>
#include <algorithm>
#include <cmath>

namespace zima::app {
using namespace cam::printing;
namespace {
QMatrix4x4 matrix(const kernel::RigidTransform& frame){
    QMatrix4x4 result;
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)result(i,j)=float(frame.rotation[3*i+j]);
    const auto& t=frame.translation;
    result.setColumn(3,QVector4D(float(t.x),float(t.y),float(t.z),1));
    return result;
}
// The road buffer never changes during playback. gl_InstanceID selects a
// segment and a uniform truncates just the last segment under the nozzle.
constexpr auto vertex=R"(
#version 330 core
layout(location=0) in vec4 ends;
layout(location=1) in vec4 params;
layout(location=2) in vec3 modelPosition;
uniform mat4 projection,model;
uniform vec3 origin,extent,tint;
uniform int lastRoad;
uniform float fraction,shiftY;
out vec3 world,base;
const int corners[36]=int[36](
  0,1,3, 0,3,2, 4,6,7, 4,7,5, 0,4,5, 0,5,1,
  2,3,7, 2,7,6, 0,2,6, 0,6,4, 1,5,7, 1,7,3);
void main(){
    if(lastRoad==-2){
        world=(model*vec4(modelPosition,1.)).xyz;
        base=tint;
        gl_Position=projection*vec4(world,1.);
        return;
    }
    int k=corners[gl_VertexID];
    vec3 p=vec3(k&1,(k>>1)&1,(k>>2)&1);
    if(lastRoad<0){
        world=origin+extent*p;
        base=tint;
    }else{
        vec2 d=ends.zw;
        vec2 axis=d/max(length(d),0.000001);
        float f=gl_InstanceID==lastRoad?fraction:1.;
        vec2 xy=ends.xy+p.x*f*d+vec2(-axis.y,axis.x)*(p.y-.5)*params.z;
        xy+=axis*(p.x-.5)*min(params.z*.72,length(d)*f);
        world=vec3(xy.x,xy.y+shiftY,params.x+(p.z-1.)*params.y);
        base=params.w>=3.5?vec3(1.,.61,.21):tint;
        if(params.w>4.5)base=vec3(1.,.8,.4);
        base*=.97+.03*cos(params.x*12.);
    }
    gl_Position=projection*vec4(world,1.);
}
)";
constexpr auto fragment=R"(
#version 330 core
in vec3 world,base;
out vec4 color;
void main(){
    vec3 n=normalize(cross(dFdx(world),dFdy(world)));
    float light=.49+.46*max(dot(n,normalize(vec3(-.4,-.6,1.))),0.)+.12*abs(n.z);
    color=vec4(base*light,1.);
}
)";
}

PrintView::PrintView(QWidget* parent):QOpenGLWidget(parent){
    auto f=format();
    f.setVersion(3,3);f.setProfile(QSurfaceFormat::CoreProfile);
    f.setDepthBufferSize(24);f.setSamples(4);setFormat(f);
    setObjectName("printPreview");
    setMinimumSize(360,270);
}
PrintView::~PrintView(){
    if(context())disconnect(context(),nullptr,this,nullptr);
    cleanup();
}
void PrintView::cleanup(){
    if(!program_)return;
    makeCurrent();
    glDeleteBuffers(1,&buffer_);glDeleteVertexArrays(1,&vao_);
    glDeleteBuffers(1,&vertices_);glDeleteBuffers(1,&indices_);
    glDeleteVertexArrays(1,&model_vao_);
    model_vao_=vertices_=indices_=0;
    batches_.clear();
    vao_=buffer_=0;
    program_.reset();
    doneCurrent();
}
void PrintView::initializeGL(){
    initializeOpenGLFunctions();
    connect(context(),&QOpenGLContext::aboutToBeDestroyed,this,&PrintView::cleanup,Qt::DirectConnection);
    auto shader=std::make_unique<QOpenGLShaderProgram>();
    if(!shader->addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)||
       !shader->addShaderFromSourceCode(QOpenGLShader::Fragment,fragment)||!shader->link())return;
    program_=std::move(shader);
    glGenVertexArrays(1,&vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1,&buffer_);glBindBuffer(GL_ARRAY_BUFFER,buffer_);
    for(GLuint i=0;i<2;++i){
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,sizeof(RoadInstance),
            reinterpret_cast<void*>(std::uintptr_t(4*i*sizeof(float))));
        glVertexAttribDivisor(i,1);
    }
    glBindVertexArray(0);
    dirty_=true;
}
void PrintView::set_job(std::shared_ptr<const Job> job){
    job_=std::move(job);
    sample_={};sample_.tip=job_?start_position(job_->settings.volume):print_start;dirty_=true;update();
}
void PrintView::set_machine(std::shared_ptr<assembly::MachineMotion> motion){
    motion_=std::move(motion);
    if(motion_)from_machine_=matrix(motion_->work().inverse());
    batches_.clear();
    update();
}
bool PrintView::seek(const Sample& sample){
    if(motion_){
        try {
            if(!motion_->move({sample.tip.x-job_->settings.volume.x*.5,sample.tip.y-job_->settings.volume.y*.5,sample.tip.z}))return false;
        }catch(const std::exception&){return false;}
    }
    sample_=sample;update();
    return true;
}
void PrintView::upload_machine(){
    if(!model_vao_){
        glGenVertexArrays(1,&model_vao_);
        glGenBuffers(1,&vertices_);
        glGenBuffers(1,&indices_);
    }
    glBindVertexArray(model_vao_);
    using Vertex=std::array<float,3>;
    std::vector<Vertex> vertices;
    std::vector<GLuint> indices;
    for(const auto& item:motion_->members()){
        const auto& mesh=item.geometry.get().mesh;
        auto color=QColor(QString::fromStdString(item.color));
        if(!color.isValid())color=QColor("#B9C2CC");
        batches_.push_back({GLsizei(mesh.triangles.size()),indices.size(),
            QVector3D(color.redF(),color.greenF(),color.blueF())});
        const auto offset=GLuint(vertices.size());
        for(const auto& p:mesh.vertices)vertices.push_back({float(p.x),float(p.y),float(p.z)});
        for(auto index:mesh.triangles)indices.push_back(index+offset);
    }
    glBindBuffer(GL_ARRAY_BUFFER,vertices_);
    glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(vertices.size()*sizeof(Vertex)),vertices.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,indices_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,GLsizeiptr(indices.size()*sizeof(GLuint)),indices.data(),GL_STATIC_DRAW);
}
void PrintView::show_machine(bool on){machine_=on;zoom_=1;update();}
void PrintView::paintGL(){
    glClearColor(.068f,.099f,.144f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    if(!program_)return;
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao_);
    if(dirty_){
        glBindBuffer(GL_ARRAY_BUFFER,buffer_);
        std::vector<RoadInstance> data(job_?job_->timeline.road_count():1);
        if(job_)job_->timeline.write_instances(data);
        glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(data.size()*sizeof(RoadInstance)),data.data(),GL_STATIC_DRAW);
        dirty_=false;
    }
    const auto pose=zc_print_01_pose(job_?sample_.tip:print_start,56.);
    const auto volume=job_?job_->settings.volume:print_volume;
    const bool actual=machine_&&motion_;
    const float dy=machine_&&!actual?float(pose.plate_origin.y):0.f;
    float half=actual?330.f:125.f,center=actual?100.f:54.f;
    if(!machine_&&job_){
        const auto size=job_->size;
        half=float(.61*std::hypot(size.x,size.y,size.z));center=float(size.z*.5);
    }
    const float aspect=float(width())/std::max(1,height());
    half/=zoom_*std::min(aspect,1.f);
    QMatrix4x4 projection;
    projection.ortho(-half*aspect,half*aspect,-half,half,-600.f,600.f);
    projection.rotate(-pitch_,1,0,0);
    projection.rotate(yaw_,0,0,1);
    if(actual)projection.translate(0,0,-center);
    else projection.translate(-volume.x*.5,-volume.y*.5,-center);
    auto& shader=*program_;
    shader.bind();
    shader.setUniformValue("projection",projection);
    shader.setUniformValue("lastRoad",-1);
    shader.setUniformValue("shiftY",dy);
    const auto block=[&](float x,float y,float z,float dx,float sy,float dz,QVector3D color){
        shader.setUniformValue("origin",QVector3D(x,y,z));
        shader.setUniformValue("extent",QVector3D(dx,sy,dz));
        shader.setUniformValue("tint",color);
        glDrawArraysInstanced(GL_TRIANGLES,0,36,1);
    };
    const QVector3D frame(.30f,.39f,.49f),steel(.65f,.73f,.81f),blue(.1f,.66f,.94f),
        bed(.22f,.30f,.38f),lines(.32f,.42f,.52f),gold(1,.70f,.23f);
    if(actual){
        if(batches_.empty())upload_machine();
        glBindVertexArray(model_vao_);
        shader.setUniformValue("lastRoad",-2);
        const auto members=motion_->members();
        for(std::size_t i=0;i<batches_.size();++i){
            const auto& batch=batches_[i];
            shader.setUniformValue("model",from_machine_*matrix(members[i].pose));
            shader.setUniformValue("tint",batch.tint);
            glDrawElements(GL_TRIANGLES,batch.count,GL_UNSIGNED_INT,reinterpret_cast<void*>(batch.offset*sizeof(GLuint)));
        }
        glBindVertexArray(vao_);
        // The entire deposit stays attached to the current work frame.
        auto roads=projection*from_machine_*matrix(motion_->work());
        roads.translate(-volume.x*.5,-volume.y*.5,0);
        shader.setUniformValue("projection",roads);
    }else if(machine_||!job_){
        block(-12,-19,-17,185,150,6,frame);
        for(float x:{16.f,139.f})block(x,-23,-11,5,158,6,steel);
        block(0,dy,-5,160,112,5,bed);
        for(int i=1;i<16;++i)block(i*10.f,dy,0,.14f,112,.01f,lines);
        for(int i=1;i<12;++i)block(0,dy+i*10.f,0,160,.14f,.01f,lines);
        block(0,dy-.1f,-4,160,.2f,1.1f,blue);
        for(float x:{-10.f,163.f}){
            block(x,63,-11,8,13,146,frame);
            block(x+3,62.4f,1,2,.6f,129,steel);
        }
        block(-10,63,135,181,13,6,frame);
        const float x=float(pose.tip.x),z=float(pose.tip.z);
        block(-10,57,z+16,181,6,9,steel);
        block(-10,56.9f,z+18,181,.1f,2,frame);
        block(x-7,44,z+9,14,13,18,blue);
        block(x-5,43.8f,z+12,10,.2f,10,frame);
        block(x-4,52,z+4,8,8,5,steel);
        block(x-1.6f,54.4f,z+1,3.2f,3.2f,3,gold);
        block(x-.4f,55.6f,z,.8f,.8f,1,gold);
    }
    if(job_&&sample_.draw.count){
        shader.setUniformValue("tint",QVector3D(color_.redF(),color_.greenF(),color_.blueF()));
        shader.setUniformValue("lastRoad",int(sample_.draw.count-1));
        shader.setUniformValue("fraction",float(sample_.draw.last_fraction));
        glDrawArraysInstanced(GL_TRIANGLES,0,36,GLsizei(sample_.draw.count));
    }
    shader.release();glBindVertexArray(0);
}
void PrintView::mousePressEvent(QMouseEvent* e){last_=e->position();}
void PrintView::mouseMoveEvent(QMouseEvent* e){
    if(!(e->buttons()&Qt::LeftButton))return;
    auto d=e->position()-last_;last_=e->position();
    yaw_+=float(.4*d.x());pitch_=std::clamp(pitch_+float(.4*d.y()),0.f,175.f);update();
}
void PrintView::wheelEvent(QWheelEvent* e){
    zoom_=std::clamp(zoom_*std::pow(1.13f,e->angleDelta().y()/120.f),.4f,15.f);update();
    e->accept();
}
} // namespace zima::app
