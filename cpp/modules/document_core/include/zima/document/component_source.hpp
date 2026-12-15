#pragma once
#include <zima/document/object_annotation_frames.hpp>
#include <algorithm>
#include <unordered_set>
namespace zima::document {
inline void associate_compound_sheet_display_owners(
        const PartDocument& document, kernel::ViewerMesh& mesh) {
    std::vector<std::pair<std::string,std::string>> owners;
    for(const auto& feature:document.history) {
        if(feature.suppressed||feature.feature_kind!=FeatureKind::SheetTransition)continue;
        owners.emplace_back(feature.id+":panel:",feature.id);
        owners.emplace_back(feature.id+":bend:",feature.id);
    }
    if(owners.empty())return;
    const auto assign=[&](auto& faces) {
        for(auto& face:faces) {
            if(!face.display_owner_id.empty()||face.sheet_owner.empty())continue;
            const auto owner=std::ranges::find_if(owners,[&](const auto& entry) {
                return face.sheet_owner.starts_with(entry.first);
            });
            if(owner!=owners.end())face.display_owner_id=owner->second;
        }
    };
    assign(mesh.triangle_references);
    assign(mesh.original_references.triangle_references);
}

inline kernel::Appearance component_appearance(const PartDocument& doc) {
    auto appearance=doc.appearance;appearance.body.color=doc.body_color;
    std::unordered_set<std::string> authored_faces;
    for(const auto& group:appearance.groups)
        for(const auto& face:group.faces)authored_faces.insert(face);
    // Imported face keys are unique. Preserve authored precedence and append
    // missing groups in map order without rescanning previously appended ones.
    for(const auto& [key,color]:doc.face_colors)
        if(!authored_faces.contains(key))
            appearance.groups.push_back({"face-"+key,"Plochy "+std::to_string(appearance.groups.size()+1),{},kernel::SurfaceStyle{color,.55,0},{key}});
    appearance.owner_bodies.clear();
    for(const auto& feature:doc.history)if(const auto* body=doc.body_history.owner(feature.id))appearance.owner_bodies[feature.id]=body->scope.id;
    for(const auto& body:doc.body_history.bodies())if(body.derived_copy||body.scale||body.link)appearance.owner_bodies[body.scope.id]=body.scope.id;
    return appearance;
}
inline void append_component_mesh(zima::kernel::ViewerMesh& target,
                 const zima::kernel::ViewerMesh& source) {
    target.points.insert(target.points.end(), source.points.begin(), source.points.end());
    target.axes.insert(target.axes.end(), source.axes.begin(), source.axes.end());
    target.edges.insert(target.edges.end(), source.edges.begin(), source.edges.end());
    target.constraint_markers.insert(target.constraint_markers.end(),
        source.constraint_markers.begin(), source.constraint_markers.end());
    auto& references = target.original_references;
    references.edges.insert(references.edges.end(), source.original_references.edges.begin(), source.original_references.edges.end());
    references.points.insert(references.points.end(), source.original_references.points.begin(), source.original_references.points.end());
    references.axes.insert(references.axes.end(), source.original_references.axes.begin(), source.original_references.axes.end());
    const auto offset = static_cast<std::uint32_t>(references.vertices.size());
    references.vertices.insert(references.vertices.end(),
        source.original_references.vertices.begin(),
        source.original_references.vertices.end());
    for (const auto index : source.original_references.triangles) {
        references.triangles.push_back(offset + index);
    }
    // Appending an annotation must not expand every immutable material face,
    // including when the annotation has no faces. Preserve complete records.
    if(!source.original_references.triangle_references.empty())
        references.triangle_references.append_transformed(
            source.original_references.triangle_references,[](auto&){});
}

inline zima::kernel::BodyResult component_source(const PartDocument& document, const std::vector<kernel::BodyResult>& calculated) {
    auto result = calculated.empty() ? zima::kernel::BodyResult{}
        : calculated.back();
    // Compound transitions persist exact panel/bend material-region identity
    // in sheet_owner. Ordinary selection belongs to their one authored
    // history Container, including when opening an older cached result whose
    // FaceReference predates this presentation association.
    associate_compound_sheet_display_owners(document,result.mesh);

    for (const auto& sketch : document.sketches) {
        if (sketch.suppressed) continue;
        const auto owner = std::ranges::find(document.history, sketch.owner_container_id,
            &zima::document::HistoryContainer::id);
        const bool feature_sketch = owner != document.history.end() &&
            owner->feature_kind == FeatureKind::Feature && owner->feature.shows_sketch();
        if (owner != document.history.end() && (owner->suppressed ||
            (owner->feature_kind != FeatureKind::Sketch && !feature_sketch))) continue;
        if (feature_sketch) {
            if (const auto* body = document.body_owner_for_object(owner->id)) {
                if (!body->visible || body->suppressed) continue;
                const auto row = std::ranges::find(body->entries,owner->id,&PartHistoryEntry::id);
                if (row == body->entries.end() || (body->scope.id == document.body_history.active_body_id() &&
                        static_cast<std::size_t>(row-body->entries.begin()) >= body->cursor)) continue;
            }
        }
        auto mesh = sketch.viewer_mesh();
        // A Feature already publishes its exact Sketch supports below via
        // sketch_placement_reference_geometry(). Add only the idle presentation.
        if (feature_sketch) {
            mesh.original_references = {};
            mesh.dimensions.clear();
        }
        sketch.filter_hidden_3d_geometry(mesh);
        // A component publishes the idle Sketch profile, not Sketcher tools.
        // Keep the original-reference packet intact for mates and future edits.
        std::erase_if(mesh.edges, [](const auto& edge) {
            const auto& key = edge.reference.semantic_key;
            return (edge.construction && !edge.dash_dot) || !(key.starts_with("segment:") ||
                key.starts_with("circle:") || key.starts_with("arc:") ||
                key.starts_with("corner_radius:") || key.starts_with("ellipse:") ||
                key.starts_with("elliptical_arc:") || key.starts_with("bspline:") ||
                key.starts_with("text:"));
        });
        for (auto& edge : mesh.edges)
            edge.display_owner_id = sketch.owner_container_id.empty()
                ? sketch.id : sketch.owner_container_id;
        std::erase_if(mesh.points, [](const auto& point) {
            // filter_hidden_3d_geometry already removed hidden auxiliary
            // points. Keep visible centerline endpoints with their real role.
            return (!point.reference.semantic_key.starts_with("point:") &&
                 point.reference.semantic_key != "external_point:sketch_origin");
        });
        for (auto& point : mesh.points)
            if (point.reference.semantic_key == "external_point:sketch_origin") {
                point.reference.semantic_key = "sketch:origin-marker";
                point.always_visible = false;
            }
        mesh.axes.clear();
        mesh.constraint_markers.clear();
        if (const auto* body = document.body_owner_for_object(sketch.id)) {
            if (!body->visible || body->suppressed) continue;
            mesh = document.place_body_mesh(std::move(mesh),body->scope.id);
        }
        append_component_mesh(result.mesh,mesh);
    }
    append_component_mesh(result.mesh, document.construction_viewer_mesh());
    zima::kernel::ViewerMesh sketch_references;
    sketch_references.original_references=document.sketch_placement_reference_geometry();
    append_component_mesh(result.mesh,sketch_references);
    // Publish the persisted datum frames in the component snapshot when it
    // is explicitly inserted or regenerated. Display visibility stays local
    // to the editing View; mate resolution uses this reference packet.
    zima::kernel::ViewerMesh origins;
    origins.original_references = document.body_origin_reference_geometry();
    append_component_mesh(result.mesh, origins);
    origins.original_references = document.history_origin_reference_geometry_before({});
    append_component_mesh(result.mesh, origins);
    result.mesh.annotation_frames=zima::document::part_annotation_envelopes(document,result.mesh);
    return result;
}

}
