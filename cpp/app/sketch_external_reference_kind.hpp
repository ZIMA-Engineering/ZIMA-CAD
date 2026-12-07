#pragma once
#include <zima/viewer/picking.hpp>
#include <zima/sketcher/sketch.hpp>
#include <zima/sketcher/face_curve_reference.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <memory>
#include "construction_reference_candidate_policy.hpp"

namespace zima::app {
inline std::vector<viewer::CandidateKind> sketch_external_reference_candidate_kinds(bool profile,bool intersection=false,bool branches=false) {
    using Kind=viewer::CandidateKind;
    if(intersection)return branches?std::vector{Kind::SketchExternalReference}:std::vector{Kind::Face,Kind::Edge,Kind::SketchSegment,Kind::SketchCurve};
    if(profile)return {Kind::Edge,Kind::Face,Kind::SketchSegment,Kind::SketchCurve};
    return {Kind::Edge,Kind::Face,Kind::Plane,Kind::SketchSegment,Kind::SketchCurve,
        Kind::SketchPoint,Kind::Vertex,Kind::Axis};
}

inline bool sketch_external_reference_has_stable_geometry(
        const viewer::ViewerCandidate& candidate,bool profile,bool intersection=false,
        const kernel::ViewerMesh* mesh=nullptr) {
    if(intersection)return candidate.kind==viewer::CandidateKind::Face?candidate.geometry==viewer::CandidateGeometry::Display:
        (candidate.kind==viewer::CandidateKind::Edge||candidate.kind==viewer::CandidateKind::SketchSegment||candidate.kind==viewer::CandidateKind::SketchCurve)&&
        candidate.geometry==viewer::CandidateGeometry::OriginalReference&&!sketcher::is_face_curve_key(candidate.semantic_key);
    if(profile&&candidate.kind==viewer::CandidateKind::Edge)return
        candidate.geometry==viewer::CandidateGeometry::Display||
        (candidate.geometry==viewer::CandidateGeometry::OriginalReference&&
            sketcher::is_face_curve_key(candidate.semantic_key));
    // Whole planes and cylinders expose analytic supports. Other curved faces
    // retain the explicit Intersection path; never use arbitrary bulk outlines.
    if(candidate.kind==viewer::CandidateKind::Face) {
        if(candidate.geometry!=viewer::CandidateGeometry::Display||!mesh||candidate.geometry_index>=mesh->triangle_references.size())return false;
        const auto& face=mesh->triangle_references[candidate.geometry_index];
        const auto supported=[](const auto& reference) {
            return reference.surface&&
                (reference.surface->kind==kernel::SurfaceGeometry::Kind::Plane||
                 reference.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder);
        };
        // Boolean and derived-copy display fragments need not duplicate their
        // analytic support on every display triangle. The original-reference
        // packet supplies that support through the fragment's encoded parent
        // chain; the clicked descendant itself remains the persisted identity.
        if(supported(face))return true;
        const auto source=placement_reference_source_candidate(candidate);
        const auto reference=std::ranges::find_if(
            mesh->original_references.triangle_references,[&](const auto& value) {
                return value.owner_id==source.owner_id&&
                    value.semantic_key==source.semantic_key&&
                    value.instance_path==source.instance_path&&supported(value);
            });
        return reference!=mesh->original_references.triangle_references.end();
    }
    // Visible reference picking offers the current display fragment, not a
    // duplicate of its untrimmed source wire. Admit that fragment's persisted
    // identity in constant time; prepare_sketch_external_reference still
    // resolves the authored exact support before committing the reference.
    // Profile and Intersection retain their distinct outline semantics.
    if(!profile&&mesh&&candidate.geometry==viewer::CandidateGeometry::Display&&
       placement_reference_candidate_has_stable_geometry(candidate)) {
        const auto matches=[&](const auto& reference) {
            return reference.owner_id==candidate.owner_id&&
                reference.semantic_key==candidate.semantic_key&&
                reference.instance_path==candidate.instance_path;
        };
        using Kind=viewer::CandidateKind;
        if(candidate.kind==Kind::Edge||candidate.kind==Kind::SketchSegment||candidate.kind==Kind::SketchCurve)
            return candidate.geometry_index<mesh->edges.size()&&matches(mesh->edges[candidate.geometry_index].reference);
        if(candidate.kind==Kind::Vertex||candidate.kind==Kind::SketchPoint)
            return candidate.geometry_index<mesh->points.size()&&matches(mesh->points[candidate.geometry_index].reference);
    }
    return candidate.kind!=viewer::CandidateKind::Face&&
        (candidate.geometry==viewer::CandidateGeometry::OriginalReference||
         (candidate.kind==viewer::CandidateKind::Edge&&
          candidate.geometry==viewer::CandidateGeometry::Display&&
          sketcher::is_edge_treatment_body_edge_key(candidate.semantic_key)));
}

// Reuse the native source lookup for the complete entry session. A visible
// result fragment is selectable only if its authored support still exists;
// anonymous operational edges must not start failing later on confirmation.
class SketchExternalReferenceGeometryCheck {
    std::unique_ptr<document::PlacementReferenceGeometryIndex> source_;
    std::size_t generation_{};
public:
    bool operator()(const viewer::ViewerCandidate& candidate,bool profile,bool intersection,
            const kernel::ViewerMesh& mesh,std::size_t generation) {
        if(!sketch_external_reference_has_stable_geometry(candidate,profile,intersection,&mesh))return false;
        using Kind=viewer::CandidateKind;
        if(profile||intersection||candidate.geometry!=viewer::CandidateGeometry::Display||
            (candidate.kind!=Kind::Edge&&candidate.kind!=Kind::SketchSegment&&candidate.kind!=Kind::SketchCurve&&
             candidate.kind!=Kind::Vertex&&candidate.kind!=Kind::SketchPoint)||
            sketcher::is_edge_treatment_body_edge_key(candidate.semantic_key))return true;
        if(!source_||generation_!=generation) {
            source_=std::make_unique<document::PlacementReferenceGeometryIndex>(mesh.original_references);
            generation_=generation;
        }
        return source_->contains({candidate.instance_path,candidate.owner_id,candidate.semantic_key});
    }
};

// The clicked persisted descendant is the modeling reference. Its encoded
// parent chain supplies analytic support only; it never replaces this identity.
inline viewer::ViewerCandidate sketch_external_reference_source_candidate(
        viewer::ViewerCandidate candidate) {
    return candidate;
}

inline std::optional<sketcher::ExternalReferenceKind> sketch_external_reference_kind(
        const viewer::ViewerCandidate& candidate) {
    using Kind=viewer::CandidateKind;
    switch(candidate.kind) {
    case Kind::Edge:case Kind::SketchSegment:case Kind::SketchCurve:
        if(sketcher::is_face_curve_key(candidate.semantic_key))return sketcher::ExternalReferenceKind::Face;
        return sketcher::ExternalReferenceKind::Edge;
    case Kind::Vertex:case Kind::SketchPoint:return sketcher::ExternalReferenceKind::Point;
    case Kind::Axis:return sketcher::ExternalReferenceKind::Axis;
    case Kind::Face:case Kind::Plane:return sketcher::ExternalReferenceKind::Face;
    default:return {};
    }
}
}
