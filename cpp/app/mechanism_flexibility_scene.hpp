#pragma once
#include <zima/assembly/spatial_motion.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <map>
#include <tuple>

namespace zima::app {
// One contiguous disposable region can contain several flexible Bodies and
// occurrences. Their rigid frames are applied later by the existing GPU palette.
class MechanismFlexibilityScene {
    struct Segment {
        const document::PreparedBodyFlexibility* motion;
        kernel::RigidTransform frame;
        std::string path;
        viewer::MeshView::DeformationRange start;
        std::vector<std::uint32_t> topology;
        std::size_t vertices{},edges{},points{};
    };
    std::vector<Segment> segments_;
    kernel::ViewerMesh region_;
    viewer::MeshView::DeformationRange range_;
    template<class R> static auto key(const R& ref){return std::tuple{ref.owner_id,ref.semantic_key,ref.instance_path};}
public:
    MechanismFlexibilityScene(const assembly::PreparedSpatialMotion& motion,const assembly::AssemblyDocument& doc,
            const kernel::RigidTransform& parent,const assembly::InstancePath& prefix) {
        for(const auto& entry:motion.flexible_occurrences()) {
            const auto* occurrence=doc.find_occurrence(entry.occurrence_id);
            if(!occurrence)throw std::runtime_error("Flexible occurrence disappeared");
            // A hidden member still contributes its input and stops, but owns
            // no displayed material to replace in this private preview.
            if(!occurrence->visible)continue;
            const auto& p=occurrence->placement;
            const kernel::RigidTransform frame{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
            segments_.push_back({entry.motion.get(),parent*frame,prefix.child(entry.occurrence_id).encoded()});
        }
    }
    const kernel::ViewerMesh& region() const{return region_;}
    bool empty() const{return segments_.empty();}
    auto range() const{return range_;}
    kernel::ViewerMesh build(const kernel::ViewerMesh& original) {
        using Key=decltype(key(kernel::FaceReference{}));std::map<Key,std::size_t> faces;
        std::set<Key> edges,points;std::vector<std::size_t> replaced(segments_.size());
        region_={};
        for(std::size_t i=0;i<segments_.size();++i) {
            auto& segment=segments_[i];const auto& nominal=segment.motion->nominal_mesh();
            const auto prefixed=[&](auto ref){ref.instance_path=segment.path+ref.instance_path;return ref;};
            for(const auto& face:nominal.triangle_references) {
                const auto [found,inserted]=faces.emplace(key(prefixed(face)),i);
                if(!inserted&&found->second!=i)throw std::runtime_error("Flexible Bodies share ambiguous native face identities");
            }
            for(const auto& edge:nominal.edges)edges.insert(key(prefixed(edge.reference)));
            for(const auto& point:nominal.points)points.insert(key(prefixed(point.reference)));
            const auto& mesh=segment.motion->mesh();if(!mesh.images.empty())throw std::runtime_error("Unsupported flexible image surface");
            segment.start={region_.vertices.size(),region_.triangle_references.size(),region_.edges.size(),region_.points.size()};
            segment.topology=mesh.triangles;segment.vertices=mesh.vertices.size();segment.edges=mesh.edges.size();segment.points=mesh.points.size();
            region_.vertices.resize(region_.vertices.size()+mesh.vertices.size());
            for(const auto t:mesh.triangles)region_.triangles.push_back(static_cast<std::uint32_t>(segment.start.vertex)+t);
            for(const auto& face:mesh.triangle_references)region_.triangle_references.push_back(prefixed(face));
            for(auto edge:mesh.edges){edge.reference=prefixed(edge.reference);region_.edges.push_back(std::move(edge));}
            for(auto point:mesh.points){point.reference=prefixed(point.reference);region_.points.push_back(std::move(point));}
        }
        if(!update())throw std::runtime_error("Flexible scene changed while preparing");
        auto scene=original;scene.triangles.clear();scene.triangle_references.clear();
        for(std::size_t i=0;i<original.triangle_references.size();++i) {
            if(const auto found=faces.find(key(original.triangle_references[i]));found!=faces.end()){++replaced[found->second];continue;}
            scene.triangle_references.push_back(original.triangle_references[i]);
            scene.triangles.insert(scene.triangles.end(),original.triangles.begin()+3*i,original.triangles.begin()+3*i+3);
        }
        for(std::size_t i=0;i<segments_.size();++i)if(replaced[i]!=segments_[i].motion->nominal_mesh().triangle_references.size())
            throw std::runtime_error("Flexible Body is not independently visible in this occurrence");
        std::erase_if(scene.edges,[&](const auto& e){return edges.contains(key(e.reference));});
        std::erase_if(scene.points,[&](const auto& p){return points.contains(key(p.reference));});
        range_={scene.vertices.size(),scene.triangle_references.size(),scene.edges.size(),scene.points.size()};
        scene.vertices.insert(scene.vertices.end(),region_.vertices.begin(),region_.vertices.end());
        for(const auto t:region_.triangles)scene.triangles.push_back(static_cast<std::uint32_t>(range_.vertex)+t);
        scene.triangle_references.insert(scene.triangle_references.end(),region_.triangle_references.begin(),region_.triangle_references.end());
        scene.edges.insert(scene.edges.end(),region_.edges.begin(),region_.edges.end());scene.points.insert(scene.points.end(),region_.points.begin(),region_.points.end());
        scene.original_references={};scene.dimensions.clear();scene.constraint_markers.clear();return scene;
    }
    bool update() {
        for(const auto& segment:segments_) {
            const auto& source=segment.motion->mesh();
            if(source.vertices.size()!=segment.vertices||source.triangles!=segment.topology||
                    source.edges.size()!=segment.edges||source.points.size()!=segment.points)return false;
            for(std::size_t i=0;i<source.edges.size();++i)if(source.edges[i].points.size()!=region_.edges[segment.start.edge+i].points.size())return false;
        }
        for(const auto& segment:segments_) {
            const auto& source=segment.motion->mesh();
            for(std::size_t i=0;i<source.vertices.size();++i)region_.vertices[segment.start.vertex+i]=segment.frame.point(source.vertices[i]);
            for(std::size_t i=0;i<source.edges.size();++i)for(std::size_t p=0;p<source.edges[i].points.size();++p)
                region_.edges[segment.start.edge+i].points[p]=segment.frame.point(source.edges[i].points[p]);
            for(std::size_t i=0;i<source.points.size();++i)region_.points[segment.start.point+i].position=segment.frame.point(source.points[i].position);
        }
        return true;
    }
};
}
