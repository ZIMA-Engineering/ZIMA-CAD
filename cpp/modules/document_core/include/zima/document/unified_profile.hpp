#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <memory>

namespace zima::document {

inline void initialize_sheet_cut(HistoryContainer& c) {
    c.extrusion.sheet_cut=true;
    c.combine_mode=CombineMode::Subtract;
    c.extrusion.result_type=ProfileResultType::Solid;
}

inline bool ordinary_profile(const HistoryContainer& c) {
    return (c.feature_kind==FeatureKind::Extrusion&&!c.extrusion.sheet_cut) ||
           (c.feature_kind==FeatureKind::Revolution&&!c.revolution.sheet_metal);
}

// Convert a private draft. Keep owner, feature, Sketch and origin identities,
// placement, appearance and combine mode. Sheet commands have their own payload.
inline void unify_profile(HistoryContainer& c) {
    if(!ordinary_profile(c))return;
    FeatureParameters f;
    const auto common=[&](const auto& p,FeatureSideOperation op) {
        f.sketch_id=p.sketch_id;
        f.profile_source=p.profile_source;
        f.profile_plane_offset=p.profile_plane_offset;
        f.result_type=p.result_type;
        f.thin_mode=p.thin_mode;
        f.thin_thickness=p.thin_thickness;
        f.origin_centerline=p.origin_centerline;
        f.centroid_centerline=p.centroid_centerline;
        f.individual_centroid_centerlines=p.individual_centroid_centerlines;
        f.reversed_sides=p.direction==ExtrusionDirection::Reverse;
        f.symmetric=p.extent_mode==ProfileExtentMode::Symmetric;
        f.sides[0].operation=op;
        if(p.extent_mode==ProfileExtentMode::TwoSides)f.sides[1].operation=op;
    };
    auto& end=f.sides[0];
    auto& start=f.sides[1];
    if(c.feature_kind==FeatureKind::Extrusion) {
        const auto& p=c.extrusion;
        common(p,FeatureSideOperation::Extrusion);
        end.length=p.length_forward;
        start.length=p.length_reverse;
        end.extrusion_extent=p.end_condition_forward;
        start.extrusion_extent=p.end_condition_reverse;
        end.targets=p.end_targets_forward;
        start.targets=p.end_targets_reverse;
        // The earliest profiles stored a single total height and one limit.
        if(p.extent!=ExtrusionExtent::Blind ||
            (p.height!=10. && p.length_forward==10. && p.extent_mode==ProfileExtentMode::OneSide &&
             p.end_condition_forward==EndCondition::Length && p.end_targets_forward.empty())) {
            end.length=p.height;
            f.symmetric=false;
            start.operation=FeatureSideOperation::None;
            end.extrusion_extent=p.extent==ExtrusionExtent::ThroughAll?EndCondition::ThroughAll:
                p.extent==ExtrusionExtent::Blind?EndCondition::Length:EndCondition::UpTo;
            if(end.extrusion_extent==EndCondition::UpTo) {
                end.targets.resize(1);
                auto& target=end.targets.front();
                target.kind=p.extent==ExtrusionExtent::UpToPlane?EndTargetKind::Plane:EndTargetKind::Face;
                target.reference=p.target_face;
                target.fallback_origin=p.target_plane_origin;
                target.fallback_normal=p.target_plane_normal;
                target.fallback_triangles=p.target_surface_triangles;
            }
        }
        if(p.direction==ExtrusionDirection::Symmetric) {
            end.length=(end.length+(f.symmetric?end.length:start.operation==FeatureSideOperation::None?0.:start.length))*.5;
            f.symmetric=true;
        }
        if(c.value_locks.erase("length_forward"))c.value_locks.insert("side0_length");
        if(c.value_locks.erase("length_reverse"))c.value_locks.insert("side1_length");
        c.extrusion={};
    } else {
        const auto& p=c.revolution;
        common(p,FeatureSideOperation::Revolution);
        f.axis_segment_id=p.axis_segment_id;
        end.angle_degrees=p.angle_degrees;
        start.angle_degrees=p.angle_reverse;
        if(c.value_locks.erase("angle"))c.value_locks.insert("side0_angle");
        if(c.value_locks.erase("length_reverse"))c.value_locks.insert("side1_angle");
        c.revolution={};
    }
    c.feature=std::move(f);
    c.feature_kind=FeatureKind::Feature;
}

// Remap keyed consumers only in the candidate document. The original remains
// untouched through Cancel, failed preparation and Undo.
inline void unify_profile_metadata(PartDocument& part,const HistoryContainer& old) {
    const bool linear=old.feature_kind==FeatureKind::Extrusion;
    const auto update=[&](auto& entry) {
        if(entry.owner_id!=old.id)return false;
        auto& key=entry.semantic_key;
        if(key==(linear?"parameter:length_forward":"parameter:angle"))
            key=linear?"parameter:side0_length":"parameter:side0_angle";
        else if(key=="parameter:length_reverse")
            key=linear?"parameter:side1_length":"parameter:side1_angle";
        else return false;
        return true;
    };
    for(auto& layout:part.dimension_layouts)update(layout);
    if(part.family_table.find(old.id)!=std::string::npos) {
        auto table=parse_family_table(part.family_table);
        bool changed=false;
        for(auto& [name,binding]:table.bindings)
            if(binding.kind=="dimension"&&update(binding))changed=true;
        if(changed)part.family_table=serialize_family_table(table);
    }
}
// Converted profiles retain the original length/angle slot allocation.
// Their existing faces and edges predate side-qualified Feature references.
// Use their original single operand while the two sides can still describe
// it exactly. Mixed operations, drafts and advanced limits need the full
// Feature evaluator and its ordinary reference-loss handling.
inline std::unique_ptr<HistoryContainer> original_profile_operand(
        const HistoryContainer& c,const DimensionIdentifiers& ids) {
    if(c.feature_kind!=FeatureKind::Feature||c.feature.type!=FeatureType::Modeling||
       c.feature.linked_sketch)return {};
    const auto& f=c.feature;
    const auto& end=f.sides[0];
    const auto& start=f.sides[f.symmetric?0:1];
    const bool linear=end.operation==FeatureSideOperation::Extrusion;
    if((!linear&&end.operation!=FeatureSideOperation::Revolution)||
       (start.operation!=FeatureSideOperation::None&&start.operation!=end.operation)||
       ids.identifier(c.id,linear?"parameter:length_forward":"parameter:angle").empty())return {};
    for(const auto* side:{&end,&start}) {
        if(side->operation==FeatureSideOperation::None)continue;
        if(!side->up_to.neutral()||side->targets.size()>1||side->draft_angle_degrees!=0||
           (!linear&&(side->rotation_axis||side->rotation_extent==FeatureRotationExtent::UpTo)))return {};
    }
    auto operand=std::make_unique<HistoryContainer>(c);
    const auto profile=[&](auto& p) {
        p.sketch_id=f.sketch_id;
        p.profile_source=f.profile_source;
        p.profile_plane_offset=f.profile_plane_offset;
        p.origin_centerline=f.origin_centerline;
        p.centroid_centerline=f.centroid_centerline;
        p.individual_centroid_centerlines=f.individual_centroid_centerlines;
        p.result_type=f.result_type;
        p.thin_mode=f.thin_mode;
        p.thin_thickness=f.thin_thickness;
        p.direction=f.reversed_sides?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
        p.extent_mode=f.symmetric?ProfileExtentMode::Symmetric:
            start.operation==FeatureSideOperation::None?ProfileExtentMode::OneSide:ProfileExtentMode::TwoSides;
    };
    if(linear) {
        operand->feature_kind=FeatureKind::Extrusion;
        auto& p=operand->extrusion;
        profile(p);
        p.length_forward=end.length;p.length_reverse=start.length;
        p.end_condition_forward=end.extrusion_extent;
        p.end_condition_reverse=start.extrusion_extent;
        p.end_targets_forward=end.targets;p.end_targets_reverse=start.targets;
    } else {
        operand->feature_kind=FeatureKind::Revolution;
        auto& p=operand->revolution;
        profile(p);
        p.axis_segment_id=f.axis_segment_id;
        p.angle_degrees=end.rotation_extent==FeatureRotationExtent::Full?360.:end.angle_degrees;
        p.angle_reverse=start.rotation_extent==FeatureRotationExtent::Full?360.:start.angle_degrees;
    }
    return operand;
}
} // namespace zima::document
