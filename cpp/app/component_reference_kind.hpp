#pragma once
#include <zima/assembly/edge_axis.hpp>
#include <zima/viewer/picking.hpp>
#include <map>
#include <set>
#include <tuple>

namespace zima::app {
// Disposable type lookup for the View's current persisted source packet.
// Display triangles intentionally need not duplicate analytic surface data.
class ComponentReferenceKindIndex {
    using Key=std::tuple<std::string,std::string,std::string>;
    std::map<Key,assembly::MateReferenceKind> faces_;
    std::set<Key> planes_,lines_;
public:
    void rebuild(const kernel::ViewerReferenceGeometry& source) {
        faces_.clear();planes_.clear();lines_.clear();
        for(const auto& edge:source.edges)if(assembly::edge_axis(edge)){
            const auto& r=edge.reference;
            lines_.emplace(r.instance_path,r.owner_id,r.semantic_key);
        }
        const kernel::FaceReference* previous{};
        for(const auto& face:source.triangle_references) {
            const auto surface=face.surface?face.surface:face.contour_surface;
            if(!surface)continue;
            if(previous && previous->instance_path==face.instance_path &&
                    previous->owner_id==face.owner_id && previous->semantic_key==face.semantic_key)
                continue;
            faces_.try_emplace(Key{face.instance_path,face.owner_id,face.semantic_key},
                surface->kind==kernel::SurfaceGeometry::Kind::Cylinder
                    ?assembly::MateReferenceKind::CylinderFace
                    :surface->kind==kernel::SurfaceGeometry::Kind::Sphere
                        ?assembly::MateReferenceKind::SphereFace:assembly::MateReferenceKind::Face);
            previous=&face;
            if(surface->kind==kernel::SurfaceGeometry::Kind::Plane)
                planes_.emplace(face.instance_path,face.owner_id,face.semantic_key);
        }
    }
    [[nodiscard]] assembly::MateReferenceKind kind(const viewer::ViewerCandidate& candidate) const {
        if(candidate.kind==viewer::CandidateKind::Vertex||candidate.kind==viewer::CandidateKind::SketchPoint)return assembly::MateReferenceKind::Point;
        if(candidate.kind==viewer::CandidateKind::Axis||candidate.kind==viewer::CandidateKind::Edge||
                candidate.kind==viewer::CandidateKind::SketchSegment)
            return assembly::MateReferenceKind::Axis;
        if(candidate.kind==viewer::CandidateKind::Face)
            if(const auto found=faces_.find({candidate.instance_path,candidate.owner_id,candidate.semantic_key});found!=faces_.end())
                return found->second;
        return assembly::MateReferenceKind::Face;
    }
    [[nodiscard]] bool is_line(const viewer::ViewerCandidate& candidate) const {
        return lines_.contains({candidate.instance_path,candidate.owner_id,candidate.semantic_key});
    }
    [[nodiscard]] bool is_plane(const viewer::ViewerCandidate& candidate) const {
        return planes_.contains({candidate.instance_path,candidate.owner_id,candidate.semantic_key});
    }
};
} // namespace zima::app
