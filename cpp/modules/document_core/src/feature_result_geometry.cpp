#include <zima/document/part_document.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <zima/document/profile_targets.hpp>
#include <algorithm>

namespace zima::document {
kernel::ViewerMesh point_profile_geometry(const HistoryContainer&,const sketcher::Sketch&);
// Presentation and references are derived from the native work frame. These
// datums never require a body calculation or manufacture a degenerate solid.
zima::kernel::ViewerMesh PartDocument::feature_result_mesh(const HistoryContainer& feature) const {
    using namespace zima::kernel;
    ViewerMesh mesh;
    if(feature.feature_kind!=FeatureKind::Feature || feature.suppressed)return mesh;
    const auto sketch=std::ranges::find(sketches,feature.feature.sketch_id,&sketcher::Sketch::id);
    if(sketch==sketches.end())return mesh;
    if(feature.feature.point_curves())return point_profile_geometry(feature,*sketch);
    const auto origin=sketch->world_point(0,0),normal=sketch->normal();
    const auto along=[&](double length) {return Vec3{origin.x+length*normal.x,
        origin.y+length*normal.y,origin.z+length*normal.z};};
    mesh.points.push_back({origin,{feature.id,"point",{}},feature.name});
    mesh.points.back().display_owner_id=feature.id;
    mesh.original_references.points=mesh.points;
    // Keep the persisted point available to reference-taking commands, while
    // visibility switches affect presentation only, never reference identity.
    // For a Point, the marker is the authored geometry itself.
    mesh.points.back().always_visible=feature.feature.type==FeatureType::Point ||
        feature.feature.show_point;
    if(!feature.feature.show_text)mesh.points.back().label.clear();
    if(feature.feature.type==FeatureType::Axis) {
        const auto extent=[&](std::size_t side)->std::optional<double> {
            const auto settings=feature.feature.effective_side(side);
            if(!settings.axis_enabled)return 0.;
            if(settings.extrusion_extent==EndCondition::Length)return settings.length;
            if(!feature.placement.reference_valid)return std::nullopt;
            const double sign=feature.feature.side_direction_sign(side);
            const Vec3 direction{sign*normal.x,sign*normal.y,sign*normal.z};
            std::optional<double> distance;
            for(const auto& target:settings.targets) {
                const auto hit=axis_target_distance(origin,direction,target);
                if(hit && (!distance || *hit<*distance))distance=hit;
            }
            return distance;
        };
        const auto end=extent(0),start=extent(1);
        if(!end||!start)return mesh; // An incomplete draft has no valid Axis preview.
        const double forward=*end,reverse=*start;
        if(forward==0&&reverse==0)return mesh;
        const double sign=feature.feature.side_direction_sign(0);
        const auto first=along(-sign*reverse),last=along(sign*forward);
        const Vec3 direction{sign*normal.x,sign*normal.y,sign*normal.z};
        ViewerEdge edge;edge.points={first,last};edge.reference={feature.id,"axis",{}};
        edge.display_owner_id=feature.id;edge.construction=edge.overlay=edge.dash_dot=true;
        edge.measured_length=forward+reverse;
        mesh.edges.push_back(edge);mesh.original_references.edges.push_back(std::move(edge));
        mesh.axes.push_back({along(sign*(forward-reverse)*.5),direction,
            forward+reverse,{feature.id,"axis",{}}});
        mesh.original_references.axes.push_back({along(sign*(forward-reverse)*.5),direction,
            forward+reverse,{feature.id,"axis",{}}});
        for(const auto side:{FeatureSide::Start,FeatureSide::End}) {
            const auto parent=feature_side_parent_key({feature.feature_id,side,feature.container_origin.id});
            ViewerPoint point{side==FeatureSide::Start?first:last,
                {feature.id,"point:from:"+parent,{}}};
            point.display_owner_id=feature.id;
            mesh.points.push_back(point);mesh.original_references.points.push_back(std::move(point));
        }
    } else if(feature.feature.type==FeatureType::Plane) {
        // Match the existing screen-constant construction Plane marker.
        constexpr double half=2.5;
        const auto& x=sketch->resolved_x_axis;const auto& y=sketch->resolved_y_axis;
        const auto corner=[&](double a,double b){return Vec3{
            origin.x+a*x.x+b*y.x,origin.y+a*x.y+b*y.y,origin.z+a*x.z+b*y.z};};
        const std::vector<Vec3> corners{corner(-half,-half),corner(half,-half),
            corner(half,half),corner(-half,half)};
        ViewerEdge edge;edge.reference={feature.id,"border",{}};edge.display_owner_id=feature.id;
        edge.points=corners;edge.points.push_back(corners.front());edge.overlay=true;
        mesh.edges.push_back(std::move(edge));
        mesh.original_references.vertices=corners;
        mesh.original_references.triangles={0,1,2,0,2,3};
        FaceReference reference{feature.id,"plane",{}};
        auto surface=std::make_shared<SurfaceGeometry>();
        surface->kind=SurfaceGeometry::Kind::Plane;
        surface->origin=origin;surface->axis=normal;surface->radial=x;
        reference.contour_surface=std::move(surface);
        mesh.original_references.triangle_references.assign(2,reference);
    }
    return mesh;
}
} // namespace zima::document
