#pragma once
#include <zima/document/part_document.hpp>
#include <zima/kernel/transition_tab.hpp>

namespace zima::document {
// The reference is the authored generator end. Reversing the rotation or
// moving the axis does not change which end the user selected.
struct SheetTabGenerator {
    std::string first,second;
    double extent;
};
inline SheetTabGenerator sheet_tab_generator(const PartDocument& doc,
        const kernel::SheetMaterialDefinition& cylinder) {
    using namespace kernel::sheet_material;
    const auto* parent=doc.find_container(cylinder.owner_id);
    if(!parent||parent->suppressed||parent->feature_kind!=FeatureKind::Revolution||
       !parent->revolution.sheet_metal||cylinder.unfolded||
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
    return {line->first_point_id,line->second_point_id,extent};
}
// Only a boundary of the selected skin and its actual generator cap is
// eligible. Selection and regeneration use exactly the same interval.
struct SheetTabEdge {
    bool second;
    SheetTabRim rim;
};
inline std::optional<SheetTabEdge> sheet_tab_edge(const kernel::ViewerEdge& edge,
        const SheetTabGenerator& generator,const kernel::SheetMaterialDefinition& cylinder) {
    using namespace kernel;
    if(!edge.reference.valid()||sheet_edge_role(edge)!=SheetEdgeRole::Boundary)return std::nullopt;
    const auto& sides=edge.edge_treatment_side_references;
    const int index=sides[0].sheet_role==SheetFaceRole::ThicknessFace?0:1;
    const auto& cap=sides[index];
    const auto& skin=sides[1-index];

    if(skin.sheet_owner!=cylinder.owner_id||
        !skin.surface||skin.surface->kind!=SurfaceGeometry::Kind::Cylinder||
        !cap.surface||cap.surface->kind!=SurfaceGeometry::Kind::Plane)return std::nullopt;
    constexpr double tolerance=1.e-6; // mm
    bool second;
    if(cap.sheet_owner==cylinder.owner_id) {
        second=cap.semantic_key=="generated:thin:closure:from:"+generator.second;
        if(!second&&cap.semantic_key!="generated:thin:closure:from:"+generator.first)return std::nullopt;
    } else {
        // A coplanar cap can merge with an earlier Flat. Require the actual
        // generated rim (or its trimmed descendant) and its exact end plane.
        const std::string prefix=skin.sheet_role==SheetFaceRole::SideA?
            "generated:thin:first:from:":"generated:thin:second:from:";
        const auto from=[&](const std::string& vertex) {
            return edge_reference_matches_or_descends_from(edge.reference,
                {cylinder.owner_id,prefix+vertex,edge.reference.instance_path});
        };
        second=from(generator.second);
        if(!second&&!from(generator.first))return std::nullopt;
        const auto tilt=sheet_material::cross(cap.surface->axis,cylinder.along);
        const auto station=sheet_material::dot(sheet_material::sub(cap.surface->origin,cylinder.origin),cylinder.along);
        if(sheet_material::dot(tilt,tilt)>1.e-18||
           std::abs(station-(second?generator.extent:0.))>tolerance)return std::nullopt;
    }
    const double arc=cylinder.neutral_radius*cylinder.angle;
    const double radius=skin.surface->radius;
    if(!(radius>0.)||!edge.measured_length||edge.points.size()<2)return std::nullopt;
    // Only the two topological vertices delimit a trimmed circle.
    // Check the interval against the exact OCCT length on this skin.
    const auto a=sheet_material::coordinates(cylinder,edge.points.front());
    const auto b=sheet_material::coordinates(cylinder,edge.points.back());
    const double axial=second?generator.extent:0.;
    double lower=std::min(a.length,b.length),upper=std::max(a.length,b.length);
    if(std::abs(a.along-axial)>tolerance||std::abs(b.along-axial)>tolerance||
       lower< -tolerance||upper>arc+tolerance||upper-lower<tolerance||
       std::abs((upper-lower)*radius/cylinder.neutral_radius-*edge.measured_length)>tolerance)return std::nullopt;
    if(lower<tolerance)lower=0.;
    if(upper>arc-tolerance)upper=arc;
    return SheetTabEdge{second,{{edge.reference.owner_id,edge.reference.semantic_key,{}},
        lower-arc*.5,upper-arc*.5,false}};
}
inline std::optional<SheetTabRim> resolve_sheet_tab_rim(const SheetTabParameters& tab,
        const kernel::ViewerMesh& mesh,const SheetTabGenerator& generator,
        const kernel::SheetMaterialDefinition& cylinder) {
    if(!tab.rim||tab.source_id!=cylinder.owner_id)return std::nullopt;
    std::optional<SheetTabRim> found;
    for(const auto& edge:mesh.edges) {
        if(!kernel::edge_reference_matches_or_descends_from(edge.reference,tab.rim->edge))continue;
        const auto candidate=sheet_tab_edge(edge,generator,cylinder);
        if(!candidate||candidate->second!=tab.second_end)continue;
        if(found)return std::nullopt;
        found=candidate->rim;
        found->edge=tab.rim->edge;
    }
    return found;
}
inline double sheet_tab_midpoint(const SheetTabParameters& tab,double arc) {
    return arc*.5+(tab.rim?(tab.rim->lower+tab.rim->upper)*.5:0.);
}
inline kernel::transition_tab::Strip sheet_tab_strip(const PartDocument& doc,
        const SheetTabParameters& tab,const kernel::SheetMaterialDefinition& cylinder) {
    if(cylinder.owner_id!=tab.source_id)throw std::invalid_argument("Select an open cylindrical sheet.");
    const auto extent=sheet_tab_generator(doc,cylinder).extent;
    const double arc=cylinder.neutral_radius*cylinder.angle;
    if(tab.rim&&tab.rim->missing)throw std::invalid_argument("Select a circular edge of an open cylindrical sheet.");
    const double lower=tab.rim?arc*.5+tab.rim->lower:0.;
    const double upper=tab.rim?arc*.5+tab.rim->upper:arc;
    return kernel::transition_tab::at_rim(cylinder,lower,upper,sheet_tab_midpoint(tab,arc)+tab.offset,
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

// A Pattern still transforms the actual native source solid. Supply one
// material frame per enabled occurrence so Unbend can move each attachment
// separately. The sections describe the inlet check and the developed blank.
inline void prepare_sheet_tab_pattern(const PartDocument& doc,kernel::HistoryOperation& operation,
        const std::vector<kernel::HistoryOperation>& preceding) {
    using namespace kernel;
    using namespace kernel::sheet_material;
    const auto& copy=*operation.feature_copy;
    const auto pattern=validated_pattern(copy.pattern);
    const auto regions=regions_before(preceding,preceding.size()).regions;
    FeatureGroupRequest sections;
    std::map<std::pair<std::string,bool>,std::map<double,double>> occupied;
    for(const auto& item:copy.copy_sources) {
        const auto* source=doc.find_container(item.feature_id);
        if(!source||source->feature_kind!=FeatureKind::SheetTab)
            throw std::invalid_argument("Pattern transition tabs separately from other features.");
        const auto& tab=source->sheet_tab;
        const auto cylinder=std::ranges::find(regions,tab.source_id,&SheetMaterialDefinition::owner_id);
        const auto original=std::ranges::find(regions,item.feature_id,&SheetMaterialDefinition::owner_id);
        if(cylinder==regions.end()||original==regions.end()||cylinder->unfolded)
            throw std::invalid_argument("Select an intact cylindrical rim.");
        auto& intervals=occupied[{tab.source_id,tab.second_end}];
        const double arc=cylinder->neutral_radius*cylinder->angle;
        const auto reserve=[&](double centre) {
            const double start=centre-tab.width*.5,end=centre+tab.width*.5;
            const auto next=intervals.lower_bound(start);
            if((next!=intervals.end()&&next->first<end-1.e-7)||
               (next!=intervals.begin()&&std::prev(next)->second>start+1.e-7))
                throw std::invalid_argument("Transition tabs overlap on the circular edge.");
            intervals.emplace_hint(next,start,end);
        };
        reserve(sheet_tab_midpoint(tab,arc)+tab.offset);
        for(unsigned index=1;index<pattern.count;++index) {
            if(!pattern_copy_enabled(pattern,index))continue;
            const auto anchor=pattern_point(original->origin,pattern,index);
            auto placed=tab;
            const double station=coordinates(*cylinder,anchor).length;
            placed.offset=station-sheet_tab_midpoint(tab,arc);
            const auto strip=sheet_tab_strip(doc,placed,*cylinder);
            // Do not project a displaced or tilted instance onto a nearby rim.
            const auto near=[](Vec3 a,Vec3 b,double tolerance) {
                const auto d=sub(a,b);return dot(d,d)<=tolerance*tolerance;
            };
            if(!near(strip.anchor,anchor,1.e-7)||
               !near(strip.outward,pattern_vector(original->radial,pattern,index),1.e-9)||
               !near(strip.rise,pattern_vector(original->tangent,pattern,index),1.e-9))
                throw std::invalid_argument("Align the pattern axis with the cylindrical sheet axis.");
            reserve(station);
            auto material=*original;
            material.owner_id=form_copy_region_id(operation,item.feature_id,index);
            material.feature_owner_id=operation.owner_id;
            material.origin=strip.anchor;material.along=strip.across;
            material.tangent=strip.rise;material.radial=strip.outward;
            operation.sheet_regions.push_back(std::move(material));
            sections.children.emplace_back(transition_tab::solid(strip));
        }
    }
    if(!sections.children.empty())operation.primitive=std::move(sections);
}
}
