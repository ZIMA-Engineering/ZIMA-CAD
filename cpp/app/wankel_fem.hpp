#pragma once
#include "fem_linear_statics.hpp"
#include "rotor_fem_response.hpp"
#include <zima/document/document_session.hpp>
#include <zima/mechanisms/wankel_chamber.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <cmath>

namespace zima::app {
// Explicit demonstration on the actual first extrusion, before the ring gear.
// A private calculation can complete a deferred packet without publishing it
// into the active Part or altering the mechanism's displayed assembly.
inline kernel::BodyResult wankel_rotor_blank(const document::DocumentSession& source) {
    const auto& doc=source.document();
    if(doc.body_history.bodies().size()!=1||doc.history.empty()||doc.history.front().suppressed)
        throw std::runtime_error("The rotor does not match the Wankel example.");
    const auto& id=doc.body_history.bodies().front().scope.id;
    auto body=source.calculated_body_boundary(id,1);
    if(!body||body->kernel_shape.empty()||body->mesh.triangle_references.empty()) {
        auto packets=source.calculated_boundaries();
        if(packets.empty())throw std::runtime_error("The rotor does not match the Wankel example.");
        kernel::OcctKernel engine;
        (void)workspace::complete_part_history_boundary(engine,doc,packets,1,id,1);
        body=packets.back().body_boundaries.at(id).front();
    }
    if(body->kernel_shape.empty()||!body->calculation_errors.empty())
        throw std::runtime_error("The rotor does not match the Wankel example.");
    return std::move(*body);
}

inline document::FemDefinition wankel_rotor_study(const kernel::BodyResult& body) {
    using Model=mechanisms::WankelChamber;
    document::FemDefinition def;
    def.mesh.maximum_size_mm=8.;
    def.mesh.order=document::FemElementOrder::Linear;
    auto& support=def.conditions.emplace_back();
    support.id="bore";support.name="Bore";
    support.region=document::FemRegionKind::Surface;
    support.placement.reference_valid=true;
    document::FemCondition pressure;
    pressure.id="chamber";pressure.name="Chamber";
    pressure.kind=document::FemConditionKind::Pressure;
    pressure.region=document::FemRegionKind::Surface;
    pressure.placement.reference_valid=true;
    pressure.pressure_MPa=1.;
    const auto add=[](auto& c,const kernel::FaceReference& face) {
        const document::FemRegionReference r{face.owner_id,face.semantic_key,face.instance_path};
        if(std::ranges::find(c.references,r)==c.references.end())c.references.push_back(r);
    };
    for(const auto& face:body.mesh.triangle_references) {
        if(!face.surface||!face.valid())continue;
        const auto& s=*face.surface;
        if(s.kind!=kernel::SurfaceGeometry::Kind::Cylinder||std::abs(std::abs(s.axis.z)-1.)>1.e-12||
           std::abs(s.axial_max-s.axial_min-Model::width)>1.e-7)continue;
        if(std::abs(s.radius-32.)<1.e-7&&std::hypot(s.origin.x,s.origin.y)<1.e-7)add(support,face);
        if(std::abs(s.radius-Model::flank_radius)<1.e-7&&
           std::hypot(s.origin.x+Model::center_offset*.5,s.origin.y+Model::center_offset*std::numbers::sqrt3/2.)<1.e-7)
            add(pressure,face);
    }
    if(support.references.size()!=1||pressure.references.size()!=1)
        throw std::runtime_error("The rotor does not match the Wankel example.");
    def.conditions.push_back(std::move(pressure));
    return def;
}

inline constexpr FemElasticMaterial rotor_example_material{210000.,.30};

inline RotorFemResponse rotor_unit_response(const FemVolumeMesh& mesh,const document::FemDefinition& def) {
    const auto solution=solve_fem_linear_statics(mesh,def,rotor_example_material);
    kernel::Vec3 reaction{};
    for(const auto& r:solution.reaction) {
        reaction.x+=r.x;reaction.y+=r.y;reaction.z+=r.z;
    }
    using Model=mechanisms::WankelChamber;
    const auto force=Model::chord*Model::width;
    if(std::hypot(reaction.x-force*.5,reaction.y-force*std::numbers::sqrt3/2.,reaction.z)>force*1.e-5)
        throw std::runtime_error("The FEM reaction does not balance the chamber pressure.");
    RotorFemResponse result;
    result.displacement_mm=solution.maximum_displacement_mm;
    result.stress_MPa=solution.maximum_von_mises_MPa;
    result.reaction_N=std::hypot(reaction.x,reaction.y,reaction.z);
    result.elements=mesh.tetrahedra.size();
    for(std::size_t i=0;i<mesh.surface_elements.size();++i) {
        RotorFemResponse::Triangle f;
        for(int j=0;j<3;++j)f.points[j]=mesh.surface.vertices.at(mesh.surface.triangles.at(3*i+j));
        if(!std::ranges::all_of(f.points,[](const auto& p){return std::abs(p.z-Model::width/2.)<1.e-7;}))continue;
        f.stress_MPa=solution.element_von_mises_MPa.at(mesh.surface_elements[i]);
        result.front.push_back(f);
    }
    if(result.front.empty()||!(result.stress_MPa>0.)||!(result.displacement_mm>0.))
        throw std::runtime_error("The rotor does not match the Wankel example.");
    return result;
}

inline RotorFemResponse solve_wankel_rotor(const document::DocumentSession& source) {
    const auto body=wankel_rotor_blank(source);
    const auto def=wankel_rotor_study(body);
    return rotor_unit_response(generate_fem_volume_mesh(body,def),def);
}
}
