#pragma once
#include <zima/workspace/workspace.hpp>

namespace zima::app {
// Small authored wire/annotation packets are already placed in their Body.
// Use the native occurrence resolver for the remaining frame. Material and
// analytic reference packets retain their full established scene path.
inline bool place_occurrence_annotations(const workspace::Workspace& live,
        kernel::ViewerMesh& mesh,const std::string& path) {
    const auto& refs=mesh.original_references;
    if(!mesh.vertices.empty()||!mesh.triangles.empty()||!mesh.triangle_references.empty()||!mesh.annotation_frames.empty()||
            !refs.vertices.empty()||!refs.triangles.empty()||!refs.triangle_references.empty()||
            !refs.edges.empty()||!refs.points.empty()||!refs.axes.empty())return false;
    if(path.empty())return true;
    const auto occurrence=assembly::InstancePath::decode(path);
    const auto point=[&](auto p){return live.occurrence_point_to_scene(live.displayed_document_id(),occurrence,p);};
    const auto direction=[&](auto v){return live.occurrence_direction_to_scene(live.displayed_document_id(),occurrence,v);};
    for(auto& edge:mesh.edges) {
        edge.reference.instance_path=path;
        if(edge.annotation)kernel::transform_annotation(*edge.annotation,point);
        for(auto& p:edge.points)p=point(p);
        if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=point(p);
        for(auto& side:edge.edge_treatment_side_directions)for(auto& v:side)v=direction(v);
        for(auto& ref:edge.edge_treatment_side_references)ref.instance_path=path;
        for(auto& ref:edge.edge_treatment_endpoint_references)ref.instance_path=path;
    }
    for(auto& p:mesh.points){p.reference.instance_path=path;p.position=point(p.position);}
    for(auto& axis:mesh.axes){axis.reference.instance_path=path;axis.point=point(axis.point);axis.direction=direction(axis.direction);}
    for(auto& marker:mesh.constraint_markers){marker.reference.instance_path=path;marker.position=point(marker.position);}
    for(auto& image:mesh.images) {
        image.reference.instance_path=path;
        for(auto& p:image.corners)p=point(p);
        for(auto& p:image.surface_vertices)p=point(p);
    }
    for(auto& dimension:mesh.dimensions) {
        dimension.reference.instance_path=path;
        dimension.witness_first=point(dimension.witness_first);dimension.witness_second=point(dimension.witness_second);
        dimension.line_first=point(dimension.line_first);dimension.line_second=point(dimension.line_second);
        dimension.plane_normal=direction(dimension.plane_normal);
        if(dimension.measurement_direction)dimension.measurement_direction=direction(*dimension.measurement_direction);
        if(dimension.label_position)dimension.label_position=point(*dimension.label_position);
    }
    return true;
}
}
