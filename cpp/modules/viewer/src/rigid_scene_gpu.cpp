#include <zima/viewer/rigid_scene_gpu.hpp>
#include <QOpenGLBuffer>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <map>
#include <stdexcept>

namespace zima::viewer {
struct RigidSceneGpuInstances::Impl {
    const RigidScene& scene;
    QOpenGLContext* context{QOpenGLContext::currentContext()};
    struct Batch {
        std::shared_ptr<const RigidSceneGeometry> geometry;
        std::vector<std::size_t> instances;
        QOpenGLBuffer buffer{QOpenGLBuffer::VertexBuffer};
        std::vector<std::array<float,16>> matrices;
    };
    std::vector<std::unique_ptr<Batch>> batches;
    std::vector<kernel::RigidTransform> poses;
    std::uint64_t revision{};
    std::size_t bytes{},calls{};
    GLint maximum_attributes{};
    explicit Impl(const RigidScene& source):scene(source),poses(source.poses()),revision(source.revision()) {}
    QOpenGLExtraFunctions* functions() const {
        if(!context||context!=QOpenGLContext::currentContext())throw std::logic_error("Rigid instances require their owning OpenGL context");
        return context->extraFunctions();
    }
    static std::array<float,16> matrix(const kernel::RigidTransform& p) {
        const auto& r=p.rotation;return {float(r[0]),float(r[3]),float(r[6]),0,
            float(r[1]),float(r[4]),float(r[7]),0,float(r[2]),float(r[5]),float(r[8]),0,
            float(p.translation.x),float(p.translation.y),float(p.translation.z),1};
    }
};
RigidSceneGpuInstances::RigidSceneGpuInstances(const RigidScene& source):impl_(std::make_unique<Impl>(source)) {
    impl_->functions()->glGetIntegerv(GL_MAX_VERTEX_ATTRIBS,&impl_->maximum_attributes);
    std::map<const RigidSceneGeometry*,std::size_t> groups;
    for(std::size_t i=0;i<source.instances().size();++i) {
        const auto& instance=source.instances()[i];
        auto [entry,inserted]=groups.try_emplace(instance.geometry.get(),impl_->batches.size());
        if(inserted) {auto b=std::make_unique<Impl::Batch>();b->geometry=instance.geometry;impl_->batches.push_back(std::move(b));}
        auto& batch=*impl_->batches[entry->second];batch.instances.push_back(i);batch.matrices.push_back(Impl::matrix(source.poses()[i]));
    }
    for(auto& batch:impl_->batches) {
        if(batch->matrices.size()>std::size_t(std::numeric_limits<int>::max())/sizeof(batch->matrices[0]))throw std::length_error("Rigid instance buffer exceeds OpenGL buffer range");
        if(!batch->buffer.create()||!batch->buffer.bind())throw std::runtime_error("Cannot create rigid instance buffer");
        batch->buffer.setUsagePattern(QOpenGLBuffer::DynamicDraw);
        const auto bytes=batch->matrices.size()*sizeof(batch->matrices[0]);
        batch->buffer.allocate(batch->matrices.data(),int(bytes));batch->buffer.release();
        impl_->bytes+=bytes;++impl_->calls;
    }
}
RigidSceneGpuInstances::~RigidSceneGpuInstances()=default;
void RigidSceneGpuInstances::synchronize() {
    static_cast<void>(impl_->functions());
    if(impl_->revision==impl_->scene.revision())return;
    const auto& poses=impl_->scene.poses();
    for(auto& batch:impl_->batches) {
        std::size_t begin=batch->instances.size();
        const auto flush=[&](std::size_t end) {
            if(begin==batch->instances.size())return;
            const auto bytes=(end-begin)*sizeof(batch->matrices[0]);
            batch->buffer.bind();batch->buffer.write(int(begin*sizeof(batch->matrices[0])),batch->matrices.data()+begin,int(bytes));batch->buffer.release();
            impl_->bytes+=bytes;++impl_->calls;begin=batch->instances.size();
        };
        for(std::size_t slot=0;slot<batch->instances.size();++slot) {
            const auto i=batch->instances[slot];
            if(poses[i]==impl_->poses[i]) {flush(slot);continue;}
            const auto value=Impl::matrix(poses[i]);impl_->poses[i]=poses[i];
            // Sub-float changes still update exact picking, but need no upload.
            if(value==batch->matrices[slot]){flush(slot);continue;}
            if(begin==batch->instances.size())begin=slot;batch->matrices[slot]=value;
        }
        flush(batch->instances.size());
    }
    impl_->revision=impl_->scene.revision();
}
std::size_t RigidSceneGpuInstances::batch_count() const{return impl_->batches.size();}
const RigidSceneGeometry& RigidSceneGpuInstances::geometry(std::size_t batch) const{return *impl_->batches.at(batch)->geometry;}
std::size_t RigidSceneGpuInstances::instance_count(std::size_t batch) const{return impl_->batches.at(batch)->instances.size();}
void RigidSceneGpuInstances::bind(std::size_t batch,unsigned attribute) {
    auto* gl=impl_->functions();
    if(impl_->revision!=impl_->scene.revision())throw std::logic_error("Rigid instance matrices are stale");
    const auto maximum=unsigned(impl_->maximum_attributes);
    if(attribute>maximum||maximum-attribute<4)throw std::out_of_range("Rigid matrix attributes exceed OpenGL limits");
    impl_->batches.at(batch)->buffer.bind();
    for(unsigned column=0;column<4;++column) {
        gl->glEnableVertexAttribArray(attribute+column);
        gl->glVertexAttribPointer(attribute+column,4,GL_FLOAT,GL_FALSE,16*sizeof(float),reinterpret_cast<const void*>(column*4*sizeof(float)));
        gl->glVertexAttribDivisor(attribute+column,1);
    }
}
void RigidSceneGpuInstances::release(unsigned attribute) {
    auto* gl=impl_->functions();
    for(unsigned column=0;column<4;++column){gl->glDisableVertexAttribArray(attribute+column);gl->glVertexAttribDivisor(attribute+column,0);}
    QOpenGLBuffer::release(QOpenGLBuffer::VertexBuffer);
}
std::size_t RigidSceneGpuInstances::upload_bytes() const{return impl_->bytes;}
std::size_t RigidSceneGpuInstances::upload_calls() const{return impl_->calls;}
} // namespace zima::viewer
