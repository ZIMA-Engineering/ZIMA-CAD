#pragma once
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/document/fem_presentation.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/kernel/fem_region_validation.hpp>
#include <algorithm>

namespace zima::workspace::fem_condition_detail {
// Shared Part/Assembly validation; the caller owns source/target resolution and
// the ordinary failed-confirmation transaction. The placement solver is reused.
inline void validate_on_source(document::FemCondition& value,const document::FemCondition* old,
        const kernel::BodySnapshot& source,kernel::ViewerReferenceGeometry geometry,
        const std::string& document_id,bool target_changed=false) {
    const auto target_kind=value.projected_sketch?document::FemRegionKind::Surface:value.region;
    for(const auto& r:value.references)if(!document::fem_region_reference_available(r,target_kind,source->mesh)) {
        const bool retained=!target_changed&&old&&old->region==value.region&&
            old->projected_sketch.has_value()==value.projected_sketch.has_value()&&std::ranges::find(old->references,r)!=old->references.end();
        if(!retained)throw std::invalid_argument("The condition geometry is unavailable on the FEM source.");
    }
    append_analysis_placement_inputs(document_id,value.placement.references,geometry);
    auto resolved=value.placement;
    if(document::resolve_placement(resolved,geometry))value.placement=std::move(resolved);
    else {if(!old)throw std::invalid_argument("The condition placement is unresolved.");value.placement=old->placement;value.placement.references=resolved.references;value.placement.reference_valid=false;}
    if(value.placement.reference_valid) {
        document::resolve_fem_condition_sketch_plane(value,geometry);
        document::refresh_fem_condition_sketch(value,document_id,source->mesh);
    }
    document::refresh_fem_cylindrical_region(value,source->mesh);
    if(value.kind==document::FemConditionKind::Moment&&value.moment_frame==document::FemMomentFrame::Cylinder&&
            !document::fem_cylindrical_support(value,source->mesh))
        throw std::invalid_argument("Select cylindrical faces for the moment axis.");
    if(value.radial_support&&!document::fem_cylindrical_support(value,source->mesh))
        throw std::invalid_argument("Radial support requires cylindrical body faces.");
    if(value.cylindrical_region) {
        const auto& c=*value.cylindrical_region;
        if(!c.reference_valid)throw std::invalid_argument("Select coaxial cylindrical body faces.");
        if(target_changed||!old||old->cylindrical_region!=value.cylindrical_region||old->references!=value.references||
                old->placement!=value.placement||!old->calculation_error.empty()) {
            std::vector<kernel::FaceReference> refs;
            for(const auto& r:value.references)refs.push_back({r.owner_id,r.semantic_key,r.instance_path});
            kernel::validate_cylindrical_mesh_region(source.get(),refs,c.origin,c.axis,c.radius,c.length_mm,c.reversed);
        }
    }
    if(value.projected_sketch&&value.placement.reference_valid&&
            (target_changed||!old||old->projected_sketch!=value.projected_sketch||old->region!=value.region||
             old->references!=value.references||old->placement!=value.placement||!old->calculation_error.empty())) {
        std::vector<kernel::FaceReference> references;
        for(const auto& ref:value.references)
            references.push_back({ref.owner_id,ref.semantic_key,ref.instance_path});
        if(value.projected_sketch->project_to_body)
            value.projected_sketch->surface_region_keys=kernel::validate_projected_mesh_region(
                source.get(),document::fem_condition_projection_request(value),references,
                value.projected_sketch->surface_seeds,value.projected_sketch->surface_region_keys);
        else kernel::validate_planar_mesh_region(source.get(),document::fem_condition_planar_request(value));
    }
}
}
