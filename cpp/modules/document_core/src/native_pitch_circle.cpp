#include <zima/document/native_pitch_circle.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/document/sprocket_geometry.hpp>
#include <zima/document/mech_v_pulley.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::document {
NativePitchResult resolve_native_pitch_circle(const PartDocument& part,const std::string& owner,
        const std::string& key,double tolerance) {
    const auto fail=[](NativePitchIssue issue) {return NativePitchResult{issue,{}};};
    if(!std::isfinite(tolerance)||tolerance<=0)return fail(NativePitchIssue::InvalidGeometry);
    const auto* feature=part.find_container(owner);
    if(!feature)return fail(NativePitchIssue::MissingReference);
    const auto* body=part.body_owner_for_object(owner);
    if(!body)return fail(NativePitchIssue::MissingReference);
    if(body->suppressed||feature->suppressed)return fail(NativePitchIssue::InactiveOwner);
    const auto row=std::ranges::find(body->entries,owner,&PartHistoryEntry::id);
    if(row==body->entries.end()||static_cast<std::size_t>(row-body->entries.begin())>=body->cursor)
        return fail(NativePitchIssue::InactiveOwner);
    if(part.reference_errors.contains(owner)||part.reference_errors.contains(body->scope.id))
        return fail(NativePitchIssue::UnresolvedOwner);
    if(body->derived_copy||body->scale||body->link||body->kind()!=BodyKind::Material)
        return fail(NativePitchIssue::UnsupportedOwner);
    NativePitchCircle result;result.owner_id=owner;result.semantic_key=key;result.body_id=body->scope.id;
    kernel::ViewerMesh datum;
    try {
        if(feature->feature_kind==FeatureKind::MechGear) {
            if(key!=gear_pitch_centerline_key)return fail(NativePitchIssue::MissingReference);
            const auto& p=feature->mech_gear;
            if(p.kind!=gear_geometry::Kind::Sprocket&&p.kind!=gear_geometry::Kind::External&&p.kind!=gear_geometry::Kind::Internal)
                return fail(NativePitchIssue::UnsupportedOwner);
            validate_mech_gear(p);
            result.parameters=static_cast<const gear_geometry::Parameters&>(p);
            result.radius=p.kind==gear_geometry::Kind::Sprocket?sprocket::Profile(p).pitch:
                p.module*p.teeth/(2*std::cos(p.helix_degrees*std::numbers::pi/180));
            const auto width=[&](unsigned side){return feature->feature.sides[side].operation==FeatureSideOperation::None
                ?0.:feature->feature.sides[side].length;};
            result.axial_min=-width(1);result.axial_max=width(0);
            datum=gear_pitch_centerline(*feature);
        }else if(feature->feature_kind==FeatureKind::MechVPulley) {
            constexpr std::string_view prefix="centerline:from:v-pulley:groove:";
            if(!key.starts_with(prefix))return fail(NativePitchIssue::MissingReference);
            const std::string_view suffix(key.data()+prefix.size(),key.size()-prefix.size());
            unsigned index{};
            const auto parsed=std::from_chars(suffix.data(),suffix.data()+suffix.size(),index);
            // Semantic identity is canonical; a spelling alias must not create
            // a second persistent identity for the same groove.
            if(suffix.empty()||(suffix.size()>1&&suffix.front()=='0')||parsed.ec!=std::errc{}||
                    parsed.ptr!=suffix.data()+suffix.size()||index>=feature->mech_v_pulley.grooves)
                return fail(NativePitchIssue::MissingReference);
            const auto& p=feature->mech_v_pulley;const auto d=v_pulley_geometry::dimensions(p);
            const auto& catalogue=v_pulley_geometry::catalogue_row(p.profile);
            const double z=catalogue.edge_distance+index*catalogue.spacing;
            result.parameters=static_cast<const v_pulley_geometry::Parameters&>(p);
            result.radius=d.datum_radius;result.axial_min=-z;result.axial_max=d.width-z;
            datum=v_pulley_pitch_centerlines(*feature,index);
        }else return fail(NativePitchIssue::UnsupportedOwner);
        if(!std::isfinite(result.radius)||result.radius<=0||!std::isfinite(result.axial_min)||
                !std::isfinite(result.axial_max)||result.axial_min>0||result.axial_max<0||
                result.axial_min==result.axial_max)return fail(NativePitchIssue::InvalidGeometry);
        // Consume exactly the same authored rational curve and Body transform
        // as ordinary reference presentation. Display samples are never read.
        datum=part.place_body_mesh(std::move(datum),body->scope.id);
        const auto& refs=datum.original_references;
        if(refs.edges.size()!=1||refs.axes.size()!=1||!refs.edges.front().exact_spline)
            return fail(NativePitchIssue::InvalidGeometry);
        const auto& curve=*refs.edges.front().exact_spline;
        const auto first=kernel::bspline_value(curve,0),opposite=kernel::bspline_value(curve,.5);
        result.center=kernel::dimension_scale(kernel::dimension_add(first,opposite),.5);
        result.axis=refs.axes.front().direction;
        result.radial_x=kernel::dimension_scale(kernel::dimension_sub(first,result.center),1/result.radius);
        result.radial_y=kernel::dimension_cross(result.axis,result.radial_x);
        for(const auto v:{result.center,result.axis,result.radial_x,result.radial_y})
            if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return fail(NativePitchIssue::InvalidGeometry);
        for(const auto v:{result.axis,result.radial_x,result.radial_y})
            if(std::abs(kernel::dimension_dot(v,v)-1)>1e-9)return fail(NativePitchIssue::InvalidGeometry);
        for(double parameter:{.07,.23,.68,.91}) {
            const auto radius=kernel::dimension_sub(kernel::bspline_value(curve,parameter),result.center);
            if(std::abs(std::sqrt(kernel::dimension_dot(radius,radius))-result.radius)>tolerance||
                    std::abs(kernel::dimension_dot(radius,result.axis))>tolerance)
                return fail(NativePitchIssue::InvalidGeometry);
        }
    }catch(const std::invalid_argument&) {return fail(NativePitchIssue::InvalidGeometry);}
    return {NativePitchIssue::None,std::move(result)};
}
}
