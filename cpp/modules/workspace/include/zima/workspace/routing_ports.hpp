#pragma once
#include <zima/document/relation_program.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <optional>

namespace zima::workspace {
// The caller supplies one current, common-frame packet (for assemblies use
// scene_reference_geometry). Never infer a plane or axis from display strokes.
struct PortSupport {
    enum class Kind { Plane, Cylinder, Axis };
    Kind kind;
    kernel::Vec3 origin,direction;
};
struct PortFrame {
    kernel::Vec3 point,outward;
    std::optional<kernel::Vec3> clocking;
};

inline std::optional<PortSupport> port_support(const document::PortReference& reference,
        const kernel::ViewerReferenceGeometry& geometry) {
    using namespace kernel::sheet_material;
    const auto same=[&](const auto& candidate) {
        return candidate.owner_id==reference.owner_id&&candidate.semantic_key==reference.semantic_key&&
            candidate.instance_path==reference.instance_path;
    };
    if(reference.kind=="axis") {
        for(const auto& axis:geometry.axes)if(same(axis.reference)&&dot(axis.direction,axis.direction)>1e-20)
            return PortSupport{PortSupport::Kind::Axis,axis.point,unit(axis.direction)};
    } else if(reference.kind=="face") {
        for(const auto& face:geometry.triangle_references)if(same(face)&&face.surface) {
            const auto& s=*face.surface;
            if(!(dot(s.axis,s.axis)>1e-20))return {};
            if(s.kind==kernel::SurfaceGeometry::Kind::Plane)
                return PortSupport{PortSupport::Kind::Plane,s.origin,mul(unit(s.axis),s.reversed?-1.:1.)};
            if(s.kind==kernel::SurfaceGeometry::Kind::Cylinder&&s.radius>0.)
                return PortSupport{PortSupport::Kind::Cylinder,s.origin,unit(s.axis)};
            return {};
        }
    }
    return {};
}
inline bool port_support_allowed(unsigned row,const PortSupport& support) {
    const bool plane=support.kind==PortSupport::Kind::Plane;
    return row==0?plane:row==1?!plane:row==2;
}
inline std::optional<PortFrame> resolve_routing_port(const document::RoutingPort& port,
        const kernel::ViewerReferenceGeometry& geometry) {
    using namespace kernel::sheet_material;
    const auto seat=port_support(port.references[0],geometry),axis=port_support(port.references[1],geometry);
    if(!seat||!axis||!port_support_allowed(0,*seat)||!port_support_allowed(1,*axis))return {};
    const auto normal=seat->direction;
    const auto tilt=cross(axis->direction,normal);
    if(dot(tilt,tilt)>1e-16)return {};
    const auto distance=dot(sub(seat->origin,axis->origin),normal)/dot(axis->direction,normal);
    PortFrame frame{add(axis->origin,mul(axis->direction,distance)),normal,{}};
    if(!port.references[2].kind.empty()) {
        const auto clock=port_support(port.references[2],geometry);
        if(!clock)return {};
        auto vector=clock->direction;
        // A parallel hole supplies clocking through its projected centre.
        const auto skew=cross(vector,normal);
        if(dot(skew,skew)<1e-16&&clock->kind!=PortSupport::Kind::Plane)
            vector=sub(clock->origin,frame.point);
        vector=sub(vector,mul(normal,dot(vector,normal)));
        if(!(dot(vector,vector)>1e-16))return {};
        frame.clocking=unit(vector);
    }
    return frame;
}
// Only declarations from the chosen component are exported. The owning
// assembly addresses a subassembly as one occurrence, without driving its mates.
inline document::RoutingPort occurrence_port(document::RoutingPort port,const assembly::InstancePath& parent) {
    // Each encoded segment is length-prefixed. Concatenation preserves the
    // exact relative identity even when a missing path is under repair.
    const auto prefix=parent.encoded();
    for(auto& reference:port.references)if(!reference.kind.empty())
        reference.instance_path=prefix+reference.instance_path;
    return port;
}
} // namespace zima::workspace
