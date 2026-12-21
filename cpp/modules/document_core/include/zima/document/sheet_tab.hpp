#pragma once
#include <zima/document/part_document.hpp>
#include <zima/kernel/transition_tab.hpp>

namespace zima::document {
// The reference is the authored generator end. Reversing the rotation or
// moving the axis does not change which end the user selected.
inline kernel::transition_tab::Strip sheet_tab_strip(const PartDocument& doc,
        const SheetTabParameters& tab,const kernel::SheetMaterialDefinition& cylinder) {
    using namespace kernel::sheet_material;
    const auto* parent=doc.find_container(tab.source_id);
    if(!parent||parent->suppressed||parent->feature_kind!=FeatureKind::Revolution||
       !parent->revolution.sheet_metal||cylinder.owner_id!=tab.source_id||cylinder.unfolded||
       cylinder.kind!=kernel::SheetMaterialDefinition::Kind::Cylinder||
       cylinder.angle>=2*std::numbers::pi-1e-7)
        throw std::invalid_argument("Select an open cylindrical sheet.");
    const auto sketch=std::ranges::find(doc.sketches,parent->revolution.sketch_id,&sketcher::Sketch::id);
    if(sketch==doc.sketches.end())throw std::invalid_argument("Select an open cylindrical sheet.");
    const auto line=std::ranges::find_if(sketch->segments,[](const auto& s){return !s.construction;});
    if(line==sketch->segments.end())throw std::invalid_argument("Select an open cylindrical sheet.");
    const auto* a=sketch->find_point(line->first_point_id);
    const auto* b=sketch->find_point(line->second_point_id);
    if(!a||!b)throw std::invalid_argument("Select an open cylindrical sheet.");
    const auto span=sub(sketch->world_point(b->x,b->y),sketch->world_point(a->x,a->y));
    const auto extent=dot(span,cylinder.along);
    if(std::abs(extent)<1.e-7||std::abs(std::abs(extent)-std::sqrt(dot(span,span)))>1.e-6)
        throw std::invalid_argument("Select an open cylindrical sheet.");
    const double arc=cylinder.neutral_radius*cylinder.angle;
    return kernel::transition_tab::at_rim(cylinder,0.,arc,arc*.5+tab.offset,
        tab.second_end?extent:0.,tab.second_end==(extent>0.),tab.width,tab.height);
}
inline kernel::HistoryOperation sheet_tab_operation(const PartDocument& doc,const HistoryContainer& tab,
        const std::vector<kernel::HistoryOperation>& preceding,double tolerance,double deflection) {
    using namespace kernel;
    HistoryOperation op{tab.id,Sweep3DRequest{},BooleanOperation::Add,tab.suppressed,tolerance,deflection};
    if(tab.suppressed)return op;
    try {
        const auto regions=sheet_material::regions_before(preceding,preceding.size()).regions;
        const auto it=std::ranges::find(regions,tab.sheet_tab.source_id,&SheetMaterialDefinition::owner_id);
        if(it==regions.end()||doc.body_owner_for_object(it->owner_id)!=doc.body_owner_for_object(tab.id))
            throw std::invalid_argument("Select an open cylindrical sheet.");
        const auto strip=sheet_tab_strip(doc,tab.sheet_tab,*it);
        op.primitive=transition_tab::solid(strip);
        // Sheet sweep skins carry outer/inner ancestry like an ordinary Bend.
        op.sheet_operation=SheetOperation::Bend;
        op.sheet_thickness=strip.thickness;
        // The attachment is a rigid tangent frame. The formed/flat contribution
        // changes with the cylinder. Bends on the straight edge follow this frame.
        auto& m=op.sheet_material.emplace();
        m.owner_id=tab.id;m.parent_owner_id=it->owner_id;
        m.origin=strip.anchor;m.along=strip.across;m.tangent=strip.rise;m.radial=strip.outward;
        m.thickness=strip.thickness;
        m.curved_source_id="tab:inlet";
    } catch(const std::invalid_argument& error){op.input_error=error.what();}
    return op;
}
}
