#include <zima/viewer/rigid_scene.hpp>
#include <set>
#include <stdexcept>

namespace zima::viewer {
namespace {
using kernel::Vec3;
bool finite(Vec3 p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
const kernel::ViewerMesh& required_mesh(const std::shared_ptr<const kernel::ViewerMesh>& mesh) {
    if(!mesh)throw std::invalid_argument("Rigid scene requires an immutable source publication");
    return *mesh;
}
bool valid_ray(Vec3 origin,Vec3 direction) {
    const double squared=direction.x*direction.x+direction.y*direction.y+direction.z*direction.z;
    return finite(origin)&&finite(direction)&&std::isfinite(squared)&&squared>1e-18;
}
bool valid_path(std::string_view path) {
    // Same native length-prefixed encoding; no dependence from View to Assembly.
    while(!path.empty()) {
        const auto colon=path.find(':');if(colon==std::string_view::npos||colon==0)return false;
        std::size_t size=0;
        for(std::size_t i=0;i<colon;++i) {
            const auto c=path[i];if(c<'0'||c>'9'||size>path.size()/10)return false;
            size=size*10+std::size_t(c-'0');
        }
        path.remove_prefix(colon+1);if(size==0||size>path.size())return false;
        path.remove_prefix(size);
    }
    return true;
}
template<class Candidate,class Query>
std::vector<RigidSceneHit<Candidate>> query(const RigidScene& scene,Vec3 origin,Vec3 direction,Query&& pick) {
    std::vector<RigidSceneHit<Candidate>> result;
    if(!valid_ray(origin,direction))return result;
    for(std::size_t i=0;i<scene.instances().size();++i) {
        const auto& item=scene.instances()[i];const auto& pose=scene.poses()[i];
        auto hits=pick(*item.geometry,pose.inverse_point(origin),pose.inverse_direction(direction),item.instance_path);
        for(auto& hit:hits) {
            result.push_back({i,std::move(hit)});
        }
    }
    // Strict ordering first, then numerical depth ties in stable scene order.
    std::stable_sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.candidate.distance<b.candidate.distance;});
    const double ray_length=std::hypot(direction.x,direction.y,direction.z);
    const double scale=std::max({1.,std::abs(origin.x),std::abs(origin.y),std::abs(origin.z)});
    for(std::size_t first=0;first<result.size();) {
        const double distance=result[first].candidate.distance;
        const double tie=std::max(1e-9/ray_length,64*std::numeric_limits<double>::epsilon()*(scale/ray_length+std::abs(distance)));
        auto end=first+1;while(end<result.size()&&result[end].candidate.distance<=distance+tie)++end;
        std::stable_sort(result.begin()+first,result.begin()+end,[](const auto& a,const auto& b){return a.instance<b.instance;});
        first=end;
    }
    return result;
}
template<class Candidates> Candidates prefixed(Candidates hits,const std::string& prefix) {
    for(auto& hit:hits)hit.reference.instance_path=prefix+hit.reference.instance_path;
    return hits;
}
} // namespace

RigidSceneGeometry::RigidSceneGeometry(std::shared_ptr<const kernel::ViewerMesh> mesh)
    :mesh_(std::move(mesh)),index_(required_mesh(mesh_)) {
    for(auto vertex:mesh_->triangles) {
        if(vertex>=mesh_->vertices.size()||!finite(mesh_->vertices[vertex]))throw std::invalid_argument("Invalid rigid scene triangle");
        bounds_.include(mesh_->vertices[vertex]);
    }
    if(mesh_->triangles.size()%3||mesh_->triangle_references.size()!=mesh_->triangles.size()/3)
        throw std::invalid_argument("Incomplete rigid scene triangle identities");
    for(const auto& edge:mesh_->edges)if(!edge.construction&&!edge.overlay&&!edge.parameter_seam)
        for(auto p:edge.points)bounds_.include(p);
    const auto paths=[](const auto& values,const auto& reference) {
        for(const auto& value:values)if(!valid_path(reference(value).instance_path))throw std::invalid_argument("Invalid rigid source occurrence path");
    };
    paths(mesh_->triangle_references,[](const auto& v)->const auto&{return v;});
    paths(mesh_->edges,[](const auto& v)->const auto&{return v.reference;});
    paths(mesh_->points,[](const auto& v)->const auto&{return v.reference;});
    paths(mesh_->axes,[](const auto& v)->const auto&{return v.reference;});
}
RigidScene::RigidScene(std::vector<RigidSceneInstance> instances):instances_(std::move(instances)) {
    std::set<std::string> paths;poses_.reserve(instances_.size());
    for(const auto& instance:instances_) {
        if(!instance.geometry||!instance.construction.valid()||!valid_path(instance.instance_path)||!paths.insert(instance.instance_path).second)
            throw std::invalid_argument("Invalid rigid scene instance");
        poses_.push_back(instance.construction);
    }
}
bool RigidScene::set_poses(std::span<const kernel::RigidTransform> poses) {
    if(poses.size()!=poses_.size()||std::ranges::any_of(poses,[](const auto& p){return !p.valid();}))return false;
    if(std::equal(poses.begin(),poses.end(),poses_.begin()))return true;
    std::copy(poses.begin(),poses.end(),poses_.begin());++revision_;return true;
}
void RigidScene::reset() {
    bool changed=false;for(std::size_t i=0;i<poses_.size();++i)if(poses_[i]!=instances_[i].construction) {
        poses_[i]=instances_[i].construction;changed=true;
    }
    if(changed)++revision_;
}
kernel::ModelEnvelope RigidScene::bounds() const {
    kernel::ModelEnvelope result;
    for(std::size_t i=0;i<instances_.size();++i) {
        const auto& b=instances_[i].geometry->bounds();if(!b.valid)continue;
        for(unsigned corner=0;corner<8;++corner)result.include(poses_[i].point(b.world({
            corner&1?b.maximum.x:b.minimum.x,corner&2?b.maximum.y:b.minimum.y,corner&4?b.maximum.z:b.minimum.z})));
    }
    return result;
}
std::vector<RigidSceneHit<PickCandidate>> RigidScene::faces(Vec3 origin,Vec3 direction) const {
    return query<PickCandidate>(*this,origin,direction,[](const auto& geometry,Vec3 p,Vec3 d,const std::string& prefix) {
        return ordered_ray_candidates(geometry.mesh(),p,d,true,&geometry.index(),prefix);
    });
}
std::vector<RigidSceneHit<EdgePickCandidate>> RigidScene::edges(Vec3 origin,Vec3 direction,double tolerance) const {
    if(!std::isfinite(tolerance)||tolerance<0)return {};
    return query<EdgePickCandidate>(*this,origin,direction,[&](const auto& geometry,Vec3 p,Vec3 d,const std::string& prefix) {
        return prefixed(ordered_edge_candidates(geometry.mesh(),p,d,tolerance,&geometry.index()),prefix);
    });
}
std::vector<RigidSceneHit<VertexPickCandidate>> RigidScene::points(Vec3 origin,Vec3 direction,double tolerance) const {
    if(!std::isfinite(tolerance)||tolerance<0)return {};
    return query<VertexPickCandidate>(*this,origin,direction,[&](const auto& geometry,Vec3 p,Vec3 d,const std::string& prefix) {
        return prefixed(ordered_vertex_candidates(geometry.mesh(),p,d,tolerance),prefix);
    });
}
std::vector<RigidSceneHit<AxisPickCandidate>> RigidScene::axes(Vec3 origin,Vec3 direction,double tolerance) const {
    if(!std::isfinite(tolerance)||tolerance<0)return {};
    return query<AxisPickCandidate>(*this,origin,direction,[&](const auto& geometry,Vec3 p,Vec3 d,const std::string& prefix) {
        return prefixed(ordered_axis_candidates(geometry.mesh(),p,d,tolerance),prefix);
    });
}
} // namespace zima::viewer
