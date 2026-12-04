#include <zima/document/pattern_path.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/kernel/planar_pattern_route.hpp>

namespace zima::document {
kernel::ViewerReferenceGeometry pattern_sketch_reference_geometry(const sketcher::Sketch& sketch) {
    auto result=sketch.placement_reference_geometry();
    result.axes.push_back({sketch.world_point(0,0),sketch.x_axis(),100,{sketch.id,"sketch_axis:x",{}}});
    result.axes.push_back({sketch.world_point(0,0),sketch.y_axis(),100,{sketch.id,"sketch_axis:y",{}}});
    return result;
}
sketcher::Sketch reframe_pattern_path_sketch(DerivedCopyParameters& copy,const std::string& id,
        const Placement& placement,const kernel::ViewerReferenceGeometry& geometry) {
    auto sketch=sketcher::Sketch::from_serialized(copy.path_sketch);
    sketch.owner_container_id=id;
    HistoryContainer carrier;
    carrier.id=id;carrier.container_origin=create_container_origin(id);carrier.placement=placement;
    carrier.sweep2d.path_plane=copy.path_plane;
    if(!carrier.sweep2d.path_plane) {
        apply_automatic_sketch_work_plane(sketch,placement.references,geometry);
        const auto key=sketch.plane==sketcher::SketchPlane::XY?"origin:plane:xy":
            sketch.plane==sketcher::SketchPlane::YZ?"origin:plane:yz":"origin:plane:xz";
        carrier.sweep2d.path_plane=ConstructionReference{{},carrier.container_origin.id,key,sketch.plane_offset};
    }
    carrier.sweep2d.path_sketch=sketch.serialized();
    PartDocument::resolve_sweep2d_planes(carrier,geometry);
    sketch=sketcher::Sketch::from_serialized(carrier.sweep2d.path_sketch);
    sketch.plane_reference_owner_id=id+":pattern:path";
    copy.path_sketch=sketch.serialized();
    // A missing plane definition means automatic work-plane selection. Keep
    // that authored choice so later placement edits can update the normal.
    return sketch;
}

void resolve_pattern_path(DerivedCopyParameters& copy,const std::string& id,
        const Placement& placement,const kernel::ViewerReferenceGeometry& geometry) {
    if(!copy.pattern||!copy.pattern->path)return;
    try {
        auto next=*copy.pattern;
        if(geometry.edges.empty()&&geometry.axes.empty()&&geometry.triangle_references.empty()&&
                !next.path->stations.empty()) {
            if(!copy.reference_valid)throw std::invalid_argument("Select a connected planar Sketch path.");
            static_cast<void>(kernel::validated_pattern(next));return;
        }
        kernel::ViewerReferenceGeometry owned;
        const auto* edges=&geometry.edges;
        kernel::Vec3 normal;
        if(!copy.path_sketch.empty()) {
            const auto sketch=reframe_pattern_path_sketch(copy,id,placement,geometry);
            owned=pattern_sketch_reference_geometry(sketch);edges=&owned.edges;normal=sketch.normal();
            if(copy.reference.owner_id.empty()) {
                const auto edge=std::ranges::find_if(*edges,[](const auto& e){return !e.construction&&
                    kernel::is_placement_route_member(e.reference.semantic_key)&&kernel::has_exact_placement_route_geometry(e);});
                if(edge==edges->end())throw std::invalid_argument("Select a connected planar Sketch path.");
                copy.reference={{},sketch.id,kernel::placement_route_key(edge->reference.semantic_key)};
            }
            if(copy.reference.owner_id!=sketch.id||!copy.reference.instance_path.empty())
                throw std::invalid_argument("Select a connected planar Sketch path.");
        }else {
            // Kernel-operation construction consumes the previously resolved
            // definition. Regeneration supplies actual reference geometry.
            if(geometry.edges.empty()&&geometry.axes.empty()&&geometry.triangle_references.empty()) {
                if(!copy.reference_valid)throw std::invalid_argument("Select a connected planar Sketch path.");
                static_cast<void>(kernel::validated_pattern(next));return;
            }
            std::optional<kernel::Vec3> x,y;
            for(const auto& axis:geometry.axes) {
                const auto& r=axis.reference;
                if(r.owner_id!=copy.reference.owner_id||r.instance_path!=copy.reference.instance_path)continue;
                if(r.semantic_key=="sketch_axis:x")x=axis.direction;
                if(r.semantic_key=="sketch_axis:y")y=axis.direction;
            }
            if(!x||!y)throw std::invalid_argument("Select a connected planar Sketch path.");
            normal={x->y*y->z-x->z*y->y,x->z*y->x-x->x*y->z,x->x*y->y-x->y*y->x};
        }
        if(copy.reference.semantic_key=="placement-route:3d")
            throw std::invalid_argument("Select a connected planar Sketch path.");
        auto pieces=kernel::placement_route_pieces(*edges,copy.reference.owner_id,
            copy.reference.semantic_key,copy.reference.instance_path);
        const kernel::PlanarPatternRoute route(std::move(pieces),normal,next.path->reversed);
        next.path->stations=route.stations(next.count,next.path->start,next.path->full_path,next.path->spacing);
        next.axis=route.normal();next.origin=next.path->stations.front().point;
        next=kernel::validated_pattern(std::move(next));
        copy.pattern=std::move(next);copy.reference_valid=true;
    }catch(...) {copy.reference_valid=false;throw;}
}
}
