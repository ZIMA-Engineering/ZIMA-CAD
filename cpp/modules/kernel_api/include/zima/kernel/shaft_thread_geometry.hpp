#pragma once
#include "geometry_kernel.hpp"
#include <cmath>
#include <stdexcept>
namespace zima::kernel {
inline ThreadSurfaceRequest resolve_shaft_thread(ThreadSurfaceRequest value) {
    const auto dot=[](Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto sub=[](Vec3 a,Vec3 b){return Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto add=[](Vec3 a,Vec3 b,double k){return Vec3{a.x+k*b.x,a.y+k*b.y,a.z+k*b.z};};
    if (!value.shaft_face || !value.shaft_face->surface ||
        value.shaft_face->surface->kind!=SurfaceGeometry::Kind::Cylinder ||
        !value.shaft_start.surface || value.shaft_start.surface->kind!=SurfaceGeometry::Kind::Plane)
        throw std::runtime_error("Select a cylindrical face and a planar start face.");
    const auto& cylinder=*value.shaft_face->surface;
    const bool internal=cylinder.reversed;
    value.side=internal?ThreadSurfaceRequest::Side::Internal:ThreadSurfaceRequest::Side::External;
    if (internal) {
        value.root_radius=cylinder.radius;
        if (!std::isfinite(value.nominal_radius)||value.nominal_radius<=cylinder.radius+1.e-9)
            throw std::runtime_error("The nominal thread diameter must exceed the bore diameter.");
    } else value.nominal_radius=cylinder.radius;
    const double sheet_radius=internal?value.nominal_radius:value.root_radius;
    const auto& start=*value.shaft_start.surface;
    const double divisor=dot(cylinder.axis,start.axis);
    if (std::abs(divisor)<1e-8) throw std::runtime_error("Počáteční plocha neprotíná osu závitu.");
    const double start_parameter=dot(sub(start.origin,cylinder.origin),start.axis)/divisor;
    value.origin=add(cylinder.origin,cylinder.axis,start_parameter);
    const double sign=(cylinder.axial_min+cylinder.axial_max)*0.5>=start_parameter ? 1.0 : -1.0;
    value.axis_direction={sign*cylinder.axis.x,sign*cylinder.axis.y,sign*cylinder.axis.z};
    value.radial_direction=cylinder.radial;
    const double extent=std::max(sign*(cylinder.axial_min-start_parameter),sign*(cylinder.axial_max-start_parameter));
    double begin=std::max(0.0,std::min(sign*(cylinder.axial_min-start_parameter),sign*(cylinder.axial_max-start_parameter)));
    if (!(value.root_radius>0) || !std::isfinite(value.root_radius))
        throw std::runtime_error("Patní průměr musí být kladný.");
    const bool outside_shaft=!internal&&value.root_radius>=cylinder.radius-1e-9;
    const auto misses_chamfer=[&](const SurfaceGeometry& cone) {
        const double a=cone.radius+cone.axial_min*std::tan(cone.semi_angle);
        const double b=cone.radius+cone.axial_max*std::tan(cone.semi_angle);
        return internal ? sheet_radius<std::max(a,b)-1e-7 : sheet_radius>std::min(a,b)+1e-7;
    };
    if (value.shaft_chamfer) {
        if (!value.shaft_chamfer->surface || value.shaft_chamfer->surface->kind!=SurfaceGeometry::Kind::Cone)
            throw std::runtime_error("Vstupní sražení musí být kuželová plocha.");
        const auto& cone=*value.shaft_chamfer->surface;
        if (std::abs(std::abs(dot(cone.axis,cylinder.axis))-1)>1e-7)
            throw std::runtime_error("The chamfer must be coaxial with the thread.");
        const auto delta=sub(cone.origin,cylinder.origin);
        const auto radial=sub(delta,add({},cylinder.axis,dot(delta,cylinder.axis)));
        if (dot(radial,radial)>1e-10 || std::abs(std::tan(cone.semi_angle))<1e-9)
            throw std::runtime_error("The chamfer must be coaxial with the thread.");
        const double axial=(sheet_radius-cone.radius)/std::tan(cone.semi_angle);
        if (outside_shaft) {
            begin=0; // Preserve an independently sized thread even outside material.
        } else if (axial<cone.axial_min-1e-6 || axial>cone.axial_max+1e-6) {
            if (misses_chamfer(cone))
                throw std::runtime_error("The thread surface does not intersect the selected chamfer.");
            begin=0; // The technical sheet stays in material up to the start face.
        } else begin=std::max(0.0,dot(sub(add(cone.origin,cone.axis,axial),value.origin),value.axis_direction));
    }
    double end=value.shaft_through_all ? extent : value.length;
    double allowed_extent=extent;
    value.end_plane_origin.reset();
    if (value.shaft_end) {
        if (!value.shaft_end->surface)
            throw std::runtime_error("Chybí geometrie koncové plochy závitu.");
        const auto& target=*value.shaft_end->surface;
        if (target.kind==SurfaceGeometry::Kind::Plane) {
            const double denominator=dot(target.axis,value.axis_direction);
            if (std::abs(denominator)<1e-8) throw std::runtime_error("Koncová plocha neprotíná osu závitu.");
            end=dot(sub(target.origin,value.origin),target.axis)/denominator;
            value.end_plane_origin=target.origin;value.end_plane_normal=target.axis;
        } else {
            const double alignment=dot(target.axis,value.axis_direction);
            const auto delta=sub(target.origin,value.origin);
            const auto radial=sub(delta,add({},value.axis_direction,dot(delta,value.axis_direction)));
            if (std::abs(std::abs(alignment)-1)>1e-7 || dot(radial,radial)>1e-10)
                throw std::runtime_error("The end cylinder or chamfer must be coaxial with the thread.");
            const auto station=[&](double axial) {
                return dot(sub(add(target.origin,target.axis,axial),value.origin),value.axis_direction);
            };
            if (target.kind==SurfaceGeometry::Kind::Cylinder) {
                end=std::max(station(target.axial_min),station(target.axial_max));
            } else if (target.kind==SurfaceGeometry::Kind::Cone) {
                const double slope=std::tan(target.semi_angle);
                if (!std::isfinite(slope) || (internal?-1.:1.)*slope*alignment>=-1e-9)
                    throw std::runtime_error("Select the end chamfer in the thread direction.");
                const double axial=(sheet_radius-target.radius)/slope;
                if (outside_shaft) {
                    end=std::max(station(target.axial_min),station(target.axial_max));
                } else if (axial<target.axial_min-1e-6 || axial>target.axial_max+1e-6) {
                    if (misses_chamfer(target))
                        throw std::runtime_error("The thread surface does not intersect the selected end chamfer.");
                    // A shallow chamfer leaves the technical sheet in material.
                    end=std::max(station(target.axial_min),station(target.axial_max));
                } else end=station(axial);
                // The root extends into the chamfer beyond the end of the
                // nominal cylinder. Permit only an adjoining end chamfer.
                if (end>extent+1e-6) {
                    const double join=station((cylinder.radius-target.radius)/slope);
                    if (std::abs(join-extent)>1e-5)
                        throw std::runtime_error("The end chamfer does not meet the selected cylinder.");
                    allowed_extent=end;
                }
            } else throw std::runtime_error("Pro Až k vyberte rovinu, válec nebo sražení.");
            value.end_plane_origin=add(value.origin,value.axis_direction,end);
            value.end_plane_normal=value.axis_direction;
        }
    }
    if (!std::isfinite(end) || end<=begin+1e-7 || end>allowed_extent+1e-6)
        throw std::runtime_error("The thread must fit within the selected cylindrical section.");
    const double runout=value.shaft_runout && !value.shaft_end && !value.shaft_through_all
        ? std::min(value.runout_end,std::max(0.0,extent-end)) : 0.0;
    value.start_offset=begin;value.length=end+runout-begin;
    value.runout_start=0;value.runout_end=runout;
    return value;
}
}
