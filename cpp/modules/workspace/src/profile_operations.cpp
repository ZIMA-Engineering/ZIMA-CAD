#include <zima/document/feature_rotation_axis.hpp>
#include <zima/document/relation_program.hpp>
#include <set>
#include <map>
#include <zima/document/unified_profile.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/document/feature_serialization.hpp>
#include <zima/document/feature_up_to.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/linked_sketch_profiles.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/document/bend.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/workspace/history_deletion.hpp>
#include "ordered_up_to_assembly_sources.hpp"
#include <zima/workspace/origin_display_operations.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace zima::workspace {
namespace {
struct SketchReferenceProjectionState {
    std::string id;
    sketcher::SketchPlane plane;
    bool plane_auto;
    double plane_offset;
    kernel::Vec3 origin;
    kernel::Vec3 x_axis;
    kernel::Vec3 y_axis;
    kernel::Vec3 normal;
    std::vector<sketcher::SketchExternalReference> references;
    bool operator==(const SketchReferenceProjectionState&) const = default;
};

std::optional<std::vector<SketchReferenceProjectionState>>
local_sketch_reference_projection_state(const document::PartDocument& document) {
    std::vector<SketchReferenceProjectionState> result;
    bool local=true;
    visit_document_sketches(document,[&](const auto& sketch) {
        for(const auto& reference:sketch.external_references)
            if(reference.source_document_id!=document.document_id ||
                !reference.source_instance_path.empty() ||
                !reference.context_assembly_document_id.empty() ||
                !reference.context_instance_path.empty()) {
                local=false;return false;
            }
        result.push_back({sketch.id,sketch.plane,sketch.plane_auto,sketch.plane_offset,
            sketch.resolved_origin,sketch.resolved_x_axis,
            sketch.resolved_y_axis,sketch.resolved_normal,sketch.external_references});
        return true;
    });
    if(!local)return std::nullopt;
    std::ranges::sort(result,{},&SketchReferenceProjectionState::id);
    return result;
}

// A reflection reverses handedness. Let the ordinary reference resolver own
// the new frame. Only reflect the remaining local coordinates of profiles
// whose placement is entirely defined by this extrusion branch.
bool plain_extrusion(const document::HistoryContainer& c) {
    const auto& f=c.feature;
    return c.feature_kind==document::FeatureKind::Feature&&!c.suppressed&&c.placement.reference_valid&&
        f.type==document::FeatureType::Modeling&&f.result_type==document::ProfileResultType::Solid&&
        f.profile_source==document::ProfileSource::Internal&&!f.linked_sketch&&
        !f.symmetric&&f.profile_plane_offset==0&&f.sides[0].operation==document::FeatureSideOperation::Extrusion&&
        f.sides[0].extrusion_extent==document::EndCondition::Length&&f.sides[0].draft_angle_degrees==0&&
        f.sides[1].operation==document::FeatureSideOperation::None;
}

// Only accept supports already reprojected by the reference resolver. The
// order and extent of its two line points can change as a face turns over.
// Compare the infinite line in the reflected Sketch frame, never mirror the
// read-only source or its cached projection ourselves.
bool follows_projected_faces(const sketcher::Sketch& before,const sketcher::Sketch& after,
        const std::string& document_id,const std::set<std::string>& branch,int sx,int sy) {
    if(before.external_references.size()!=after.external_references.size())return false;
    for(const auto& ref:before.external_references) {
        if(ref.kind!=sketcher::ExternalReferenceKind::Face||!ref.infinite||ref.body_edge||
           ref.source_document_id!=document_id||!branch.contains(ref.source_owner_id)||
           !ref.source_instance_path.empty()||!ref.context_assembly_document_id.empty()||
           !ref.context_instance_path.empty()||sketcher::is_intersection_reference(ref))return false;
        const auto it=std::ranges::find(after.external_references,ref.id,&sketcher::SketchExternalReference::id);
        if(it==after.external_references.end()||it->source_owner_id!=ref.source_owner_id||
           it->source_semantic_key!=ref.source_semantic_key||it->source_document_id!=document_id||
           it->kind!=ref.kind||!it->infinite)return false;
        const auto a=sketcher::external_reference_line(ref),b=sketcher::external_reference_line(*it);
        if(!a||!b)return false;
        const auto& [p,u]=*a;
        const auto& [q,v]=*b;
        const double norm=std::hypot(v[0],v[1]);
        if(std::abs(sx*u[0]*v[1]-sy*u[1]*v[0])>1.e-10*norm*std::hypot(u[0],u[1])||
           std::abs((sx*p[0]-q[0])*v[1]-(sy*p[1]-q[1])*v[0])>1.e-8*norm)return false;
    }
    return true;
}

// A reflected work plane may reverse one local coordinate, both or neither.
// Preserve point IDs (including shared junctions), curve intervals and the
// side of directed constraints. Never solve from a partially reflected profile.
bool reflect_profile_coordinates(sketcher::Sketch& s,const sketcher::Sketch& resolved,int sx,int sy) {
    constexpr double pi=std::numbers::pi;
    const int hand=sx*sy;
    if(s.drawing_template||std::ranges::any_of(s.import_blocks,[](const auto& b){return b.external_profile.has_value();}))return false;
    const auto angle=[&](double a){return std::remainder((sx<0?pi:0.)+hand*a,2*pi);};
    const auto label_angle=[&](double a){return std::remainder((sy<0?180.:0.)+hand*a,360.);};
    const auto xy=[&](auto& p){p[0]*=sx;p[1]*=sy;};
    const auto line_direction=[&](const std::string& id) {
        if(id=="sketch_axis:x")return sx;
        if(id=="sketch_axis:y")return sy;
        const auto ref=std::ranges::find(s.external_references,id,&sketcher::SketchExternalReference::id);
        if(ref==s.external_references.end())return 1;
        const auto other=std::ranges::find(resolved.external_references,id,&sketcher::SketchExternalReference::id);
        const auto u=sketcher::external_reference_line(*ref)->second;
        const auto v=sketcher::external_reference_line(*other)->second;
        return sx*u[0]*v[0]+sy*u[1]*v[1]<0?-1:1;
    };
    using D=sketcher::DimensionKind;
    for(auto& d:s.dimensions) {
        if(d.kind==D::DistanceX)d.value*=sx;
        if(d.kind==D::DistanceY)d.value*=sy;
        if(d.kind==D::DistancePointLine||d.kind==D::DistanceLine)
            d.solution_side*=hand*line_direction(d.geometry_id);
        if(d.kind==D::Angle||d.kind==D::EllipseRotation)
            d.value=std::remainder((sx<0?180.:0.)+hand*d.value,360.);
        if(d.kind==D::AngleBetween&&line_direction(d.geometry_id)!=line_direction(d.second_geometry_id))
            d.angle_sector=1; // Allow the complementary ray of a fixed or reprojected line.
        const double value=sketcher::dimension_display_value(d,resolved.plane);
        if((d.lower_limit&&value<*d.lower_limit)||(d.upper_limit&&value>*d.upper_limit))return false;
        if(d.placement)xy(*d.placement);
    }
    if(sx==1&&sy==1)return true;
    for(auto& p:s.points){p.x*=sx;p.y*=sy;}
    for(auto& arc:s.arcs) {
        // Circular arcs always run CCW. Reverse traversal, never the sweep.
        const double span=arc.end_angle-arc.start_angle;
        arc.start_angle=angle(hand<0?arc.end_angle:arc.start_angle);
        arc.end_angle=arc.start_angle+span;
        if(hand<0)std::swap(arc.start_point_id,arc.end_point_id);
    }
    const auto ellipse=[&](auto& e){
        e.rotation=angle(e.rotation);
        if(hand<0)e.reversed=!e.reversed;
    };
    for(auto& e:s.ellipses)ellipse(e);
    for(auto& e:s.elliptical_arcs)ellipse(e);
    for(auto& corner:s.corner_radii)if(corner.dimension_placement)xy(*corner.dimension_placement);
    const auto negate=[](std::string& expression){
        // Only unwrap a single enclosing pair, never a subexpression.
        if(expression.starts_with("-(")&&expression.ends_with(')')) {
            int depth=1;
            for(std::size_t i=2;i+1<expression.size()&&depth;++i)
                depth+=(expression[i]=='(')-(expression[i]==')');
            if(depth==1) {expression=expression.substr(2,expression.size()-3);return;}
        }
        expression="-("+expression+")";
    };
    for(auto& spline:s.bsplines) {
        for(auto& [id,handle]:spline.handles)xy(handle);
        if(spline.equation) {
            if(sx<0)negate(spline.equation->x);
            if(sy<0)negate(spline.equation->y);
        }
    }
    for(auto& support:s.curve_supports)for(auto& p:support.geometry.poles){p.x*=sx;p.y*=sy;}
    // Offset chains inherit their root's parameterization. Circles have a
    // fixed +X seam and four equal rational spans. Other conics keep their
    // parameterization except for CCW circular arcs.
    const auto root=[&](std::string id) {
        for(std::size_t i=0;i<s.offsets.size();++i) {
            const auto* offset=s.find_offset(id);
            if(!offset)break;
            id=offset->source_id;
        }
        return id;
    };
    const auto circle=[&](const auto& id){return std::ranges::find(s.circles,id,&sketcher::SketchCircle::id)!=s.circles.end();};
    const auto reverse=[&](const auto& id){
        if(id=="__sketch_axis_x__")return sx<0;
        if(id=="__sketch_axis_y__")return sy<0;
        return hand<0&&(circle(id)||std::ranges::find(s.arcs,id,&sketcher::SketchArc::id)!=s.arcs.end());
    };
    const auto parameter=[&](const std::string& id,double t){
        if(sx<0&&circle(id)) {
            const double mapped=.5+hand*t;
            return mapped-std::floor(mapped);
        }
        return reverse(id)?1.-t:t;
    };
    const auto anchor=[&](auto& a){if(a)a->parameter=parameter(root(a->curve_id),a->parameter);};
    for(auto& trim:s.curve_trims){anchor(trim.start_anchor);anchor(trim.end_anchor);}
    for(auto& offset:s.offsets) {
        const auto id=root(offset.source_id);
        if((hand<0)!=reverse(id))offset.flipped=!offset.flipped;
        anchor(offset.start_anchor);anchor(offset.end_anchor);
        if(reverse(id))std::swap(offset.start_anchor,offset.end_anchor);
        const double span=offset.end-offset.start;
        if(span<1.) {
            offset.start=parameter(id,reverse(id)?offset.end:offset.start);
            if(offset.start+span>1.+1.e-12)return false; // Would require two pieces across the seam.
            offset.end=std::min(1.,offset.start+span);
        }
    }
    for(auto& c:s.constraints) {
        if(c.kind==sketcher::ConstraintKind::Tangent&&!c.first_point_id.empty()&&!c.second_point_id.empty()&&
           s.derived_circle_tangent_pair(c.geometry_id,c.second_geometry_id)&&
           (hand<0)!=reverse(root(c.geometry_id)))c.tangent_internal=!c.tangent_internal;
    }
    for(auto& block:s.import_blocks) {
        block.translation_x*=sx;block.translation_y*=sy;block.rotation*=hand;
    }
    for(auto& text:s.texts) {
        text.anchor_x*=sx;text.anchor_y*=sy;text.angle_degrees=label_angle(text.angle_degrees);
        if(hand<0)text.flipped=!text.flipped;
        for(auto& contour:text.contours)for(auto& p:contour)xy(p);
    }
    for(auto& image:s.reference_images) {
        image.x*=sx;image.y*=sy;image.rotation_degrees=label_angle(image.rotation_degrees);
        if(hand<0)image.template_coordinates=!image.template_coordinates;
    }
    for(auto& symbol:s.symbols) {
        symbol.x*=sx;symbol.y*=sy;symbol.angle_degrees=label_angle(symbol.angle_degrees);
    }
    return true;
}

void follow_reversed_extrusion(const document::PartDocument& before,document::PartDocument& next,
        const document::HistoryContainer& root,const kernel::OcctKernel& kernel,
        std::vector<kernel::BodyResult>& calculated,const PartCalculationPolicy& policy) {
    const auto* edited=next.find_container(root.id);
    if(!edited||!plain_extrusion(root)||!plain_extrusion(*edited)||
       root.feature.reversed_sides==edited->feature.reversed_sides)return;
    const auto parent=std::ranges::find(before.sketches,root.feature.sketch_id,&sketcher::Sketch::id);
    if(parent==before.sketches.end())return;
    const auto* body=before.body_owner_for_object(root.id);
    const auto travel=std::abs(edited->feature.sides[0].length-root.feature.sides[0].length);
    const auto n=parent->resolved_normal;
    const auto reflect=[n](kernel::Vec3 v) {
        const double twice=2*(n.x*v.x+n.y*v.y+n.z*v.z);
        return kernel::Vec3{v.x-twice*n.x,v.y-twice*n.y,v.z-twice*n.z};
    };
    const auto sign=[&](kernel::Vec3 old_axis,kernel::Vec3 new_axis) {
        const auto v=reflect(old_axis);
        for(int s:{1,-1})if(std::hypot(v.x-s*new_axis.x,v.y-s*new_axis.y,v.z-s*new_axis.z)<=1e-10)return s;
        return 0;
    };
    std::map<std::string,std::string> assigned;
    if(!before.relations.empty()) {
        try { assigned=document::RelationProgram(before.relations).target_expressions(); }
        catch(const document::RelationError&) { return; }
    }
    std::set<std::string> branch{root.id};
    bool dirty=false;
    const auto settle=[&] {
        if(!dirty)return;
        calculated=calculate_part_with_resolved_references(kernel,next,&calculated,policy);
        dirty=false;
    };
    for(const auto& old:before.history) {
        if(old.id==root.id||!plain_extrusion(old)||old.placement.references.empty()||
           before.body_owner_for_object(old.id)!=body||old.value_locks.contains("direction"))continue;
        bool descendant=false;
        if(!std::ranges::all_of(old.placement.references,[&](const auto& ref) {
            descendant|=ref.owner_id!=root.id;
            return branch.contains(ref.owner_id)&&ref.instance_path.empty()&&!ref.external_source&&
                ref.offset==0&&!ref.use_angle&&!ref.perpendicular_distance&&ref.branch_sources.empty();
        }))continue;
        // A deeper generation must see the final cap and side references
        // of its parent. Independent siblings share the same calculation.
        if(descendant)settle();
        auto* child=next.find_container(old.id);
        if(!child||!plain_extrusion(*child))continue;
        const auto a=std::ranges::find(before.sketches,old.feature.sketch_id,&sketcher::Sketch::id);
        auto b=std::ranges::find(next.sketches,old.feature.sketch_id,&sketcher::Sketch::id);
        if(a==before.sketches.end()||b==next.sketches.end()||a->owner_container_id!=old.id||
           !a->plane_reference_owner_id.empty()||a->plane_offset!=0)continue;
        const auto sx=sign(a->resolved_x_axis,b->resolved_x_axis),sy=sign(a->resolved_y_axis,b->resolved_y_axis);
        const auto sz=sign(a->resolved_normal,b->resolved_normal);
        if(sx*sy*sz!=-1)continue;
        const auto p=parent->resolved_origin;
        const auto r=reflect({a->resolved_origin.x-p.x,a->resolved_origin.y-p.y,a->resolved_origin.z-p.z});
        const auto q=b->resolved_origin;
        const double dx=q.x-p.x-r.x,dy=q.y-p.y-r.y,dz=q.z-p.z-r.z;
        const double delta=dx*n.x+dy*n.y+dz*n.z;
        if(std::hypot(dx-delta*n.x,dy-delta*n.y,dz-delta*n.z)>1e-7||std::abs(delta)>travel+1e-7)continue;
        if(sz<0&&assigned.contains(before.dimension_identifiers.identifier(old.id,"parameter:direction")))continue;
        if(std::ranges::any_of(a->dimensions,[&](const auto& d) {
            return assigned.contains(before.dimension_identifiers.identifier(a->id,"dimension:"+d.id));
        }))continue;
        if(!follows_projected_faces(*a,*b,before.document_id,branch,sx,sy))continue;
        // A projected corner may already have moved during the first solve.
        // Transfer the authored profile as one unit and retain the resolved
        // frame and read-only projections produced by the reference solver.
        auto profile=*a;
        if(!reflect_profile_coordinates(profile,*b,sx,sy))continue;
        profile.plane=b->plane;
        profile.resolved_origin=b->resolved_origin;
        profile.resolved_x_axis=b->resolved_x_axis;
        profile.resolved_y_axis=b->resolved_y_axis;
        profile.resolved_normal=b->resolved_normal;
        profile.external_references=std::move(b->external_references);
        *b=std::move(profile);
        if(sz<0)child->feature.reversed_sides=!old.feature.reversed_sides;
        branch.insert(old.id);
        dirty=true;
    }
    settle();
}

bool last_profile_has_no_reference_consumers(
    const document::PartDocument& document, const std::string& container_id) {
    // This fast path deliberately covers the common independent Part case.
    // Multiple Bodies, body Booleans, saved analysis frames and Sections have
    // additional reference consumers which retain the complete resolver.
    if (document.body_history.bodies().size() != 1 ||
        !document.body_history.booleans().empty() ||
        !document.body_properties.empty() || !document.sections.empty()) {
        return false;
    }
    const auto dependencies = part_history_dependency_graph(document).edges;
    return std::ranges::none_of(dependencies, [&](const auto& edge) {
        return edge.first == container_id && edge.second != container_id;
    });
}
}

void normalize_owned_profile_front_references(
        std::vector<zima::document::ConstructionReference>& references) {
    document::normalize_container_front_references(references);
}

void normalize_owned_profile_front_references(
        document::HistoryContainer& container) {
    // A Point profile has no authored work-plane frame. Its position rows
    // describe only the point intersection; explicit orientation-table rows
    // already carry their own FRONT/TOP roles and need no normalization.
    if (container.feature_kind == document::FeatureKind::Feature &&
            container.feature.type == document::FeatureType::Point) return;
    normalize_owned_profile_front_references(container.placement.references);
}

std::string revolution_axis_segment_id(
    const zima::sketcher::Sketch& sketch,
    const std::string& configured_id) {
    const auto valid_axis = [&](const auto& segment) {
        return segment.construction && segment.centerline;
    };
    if (!configured_id.empty()) {
        const auto configured = std::find_if(
            sketch.segments.begin(), sketch.segments.end(), [&](const auto& segment) {
                return segment.id == configured_id && valid_axis(segment);
            });
        if (configured != sketch.segments.end()) return configured->id;
    }
    std::string result;
    for (const auto& segment : sketch.segments) {
        if (!valid_axis(segment)) continue;
        result = segment.id;
        break;
    }
    if (result.empty()) {
        throw std::runtime_error(
            "Ve skice rotace nakreslete zelenou konstrukční osu.");
    }
    return result;
}

std::string prepare_revolution_axis(zima::sketcher::Sketch& sketch,
        const std::string& configured_id, bool show_in_3d) {
    const auto result=revolution_axis_segment_id(sketch,configured_id);
    if(show_in_3d)sketch.set_geometry_visible_in_3d(result,true);
    return result;
}


namespace {
bool is_profile(document::FeatureKind kind) {
    return kind == document::FeatureKind::Extrusion || kind == document::FeatureKind::Revolution ||
        kind == document::FeatureKind::Feature;
}
}
void validate_profile_definition(const document::HistoryContainer& value) {
    if (value.feature_kind == document::FeatureKind::Feature) {
        try { document::validate_feature_parameters(value.feature); }
        catch (const std::invalid_argument&) {
            throw ProfileOperationError("invalid_arguments", "Invalid Feature definition.");
        }
        if (value.is_surface_result() && value.combine_mode == document::CombineMode::Subtract)
            throw ProfileOperationError("invalid_arguments", "A surface cannot subtract material.");
        if(value.feature.type==document::FeatureType::Projection&&
                ((value.feature.projection.output!=document::ProjectionOutput::Relief&&value.combine_mode!=document::CombineMode::Add)||value.feature.profile_source!=document::ProfileSource::Internal))
            throw ProfileOperationError("invalid_arguments","Projection requires its own planar Sketch and a valid result operation.");
        if(value.feature.type==document::FeatureType::Wrapping&&
                (value.feature.profile_source!=document::ProfileSource::Internal||
                 (value.feature.wrapping.output!=document::WrappingOutput::Relief&&value.combine_mode!=document::CombineMode::Add)))
            throw ProfileOperationError("invalid_arguments","Wrap requires an owned planar Sketch.");
        if(value.feature.planar_surface() &&
                (value.feature.profile_source!=document::ProfileSource::Internal ||
                 value.combine_mode!=document::CombineMode::Add ||
                 !std::isfinite(value.feature.profile_plane_offset)))
            throw ProfileOperationError("invalid_arguments",
                "A planar surface requires an owned profile and a finite plane offset.");
        for (std::size_t i=0; i<2; ++i) {
            const auto& side=value.feature.effective_side(i);
            if(value.feature.type==document::FeatureType::Axis&&!side.axis_enabled)continue;
            if (side.operation==document::FeatureSideOperation::Revolution &&
                side.rotation_extent==document::FeatureRotationExtent::UpTo &&
                (side.targets.empty() || std::ranges::any_of(side.targets,[](const auto& t){return !t.reference.valid();})))
                throw ProfileOperationError("missing_reference", "Select at least one Feature end reference.");
            if (side.operation!=document::FeatureSideOperation::Extrusion) continue;
            if (side.extrusion_extent==document::EndCondition::ThroughAll && value.combine_mode!=document::CombineMode::Subtract)
                throw ProfileOperationError("invalid_arguments", "Through all is available only for a cut.");
            if (side.extrusion_extent==document::EndCondition::UpTo) {
                if (side.targets.empty() || std::ranges::any_of(side.targets,[](const auto& t){return !t.reference.valid();}))
                    throw ProfileOperationError("missing_reference", "Select at least one Feature end reference.");
                if(value.feature.type==document::FeatureType::Axis&&side.targets.size()!=1)
                    throw ProfileOperationError("missing_reference", "Select exactly one extrusion end reference.");
            }
        }
        return;
    }
    if(value.feature_kind==document::FeatureKind::Extrusion&&value.extrusion.sheet_cut_clearance&&!value.extrusion.sheet_cut)
        throw ProfileOperationError("invalid_arguments","Profile clearance is available only for Sheet Cut.");
    if(value.feature_kind==document::FeatureKind::Extrusion&&value.extrusion.sheet_cut&&
        (value.combine_mode!=document::CombineMode::Subtract||value.extrusion.result_type!=document::ProfileResultType::Solid||
         value.extrusion.profile_source!=document::ProfileSource::Internal))
        throw ProfileOperationError("invalid_arguments","Sheet Cut requires an owned closed profile projected through the sheet.");
    if(value.feature_kind==document::FeatureKind::Revolution&&value.revolution.sheet_metal&&
        (value.combine_mode!=document::CombineMode::Add||value.revolution.result_type!=document::ProfileResultType::Thin||
         value.revolution.profile_plane_offset!=0||value.revolution.profile_source!=document::ProfileSource::Internal||
         (value.revolution.sheet_attachment&&(value.revolution.thickness_override||value.revolution.thin_mode!=document::ThinMode::OneSide))))
        throw ProfileOperationError("invalid_arguments","Sheet Revolution requires an additive owned thin profile without plane offset.");
    if (!is_profile(value.feature_kind)) throw ProfileOperationError("wrong_feature", "This container is not an Extrusion or Revolution.");
    const bool extrusion = value.feature_kind == document::FeatureKind::Extrusion;
    if ((extrusion ? value.extrusion.result_type : value.revolution.result_type) == document::ProfileResultType::Surface &&
        value.combine_mode == document::CombineMode::Subtract)
        throw ProfileOperationError("invalid_arguments", "A surface cannot subtract material.");
    const auto number = [](double value, double minimum, double maximum) {
        if (!std::isfinite(value) || value < minimum || value > maximum)
            throw ProfileOperationError("invalid_arguments", "Profile dimension is outside the supported range.");
    };
    number(extrusion ? value.extrusion.profile_plane_offset : value.revolution.profile_plane_offset, -1000000, 1000000);
    number(extrusion ? value.extrusion.thin_thickness : value.revolution.thin_thickness, 0.001, 1000000);
    number(extrusion ? value.extrusion.length_forward : value.revolution.angle_degrees, 0.001, extrusion ? 1000000 : 360);
    number(extrusion ? value.extrusion.length_reverse : value.revolution.angle_reverse, 0.001, extrusion ? 1000000 : 360);
    if (!extrusion) return;
    const auto side = [&](document::EndCondition condition, const auto& targets) {
        if (condition == document::EndCondition::UpTo && (targets.empty() || !targets.front().reference.valid()))
            throw ProfileOperationError("missing_reference", "Select a target point, plane or planar face.");
        if (condition == document::EndCondition::ThroughAll && value.combine_mode != document::CombineMode::Subtract)
            throw ProfileOperationError("invalid_arguments", "Through all is available only for a cut.");
    };
    side(value.extrusion.end_condition_forward, value.extrusion.end_targets_forward);
    if (value.extrusion.extent_mode == document::ProfileExtentMode::TwoSides)
        side(value.extrusion.end_condition_reverse, value.extrusion.end_targets_reverse);
}
document::HistoryContainer profile_from_sketch(const document::PartDocument& part,
    const std::string& sketch_id, document::FeatureKind kind) {
    if (!is_profile(kind)) throw ProfileOperationError("wrong_feature", "This container is not an Extrusion or Revolution.");
    const auto sketch = std::ranges::find(part.sketches, sketch_id, &sketcher::Sketch::id);
    if (sketch == part.sketches.end()) throw ProfileOperationError("sketch_not_found", "The requested Sketch does not exist.");
    const auto* owner = part.find_container(sketch->owner_container_id);
    if (!owner || owner->feature_kind != document::FeatureKind::Sketch)
        throw ProfileOperationError("profile_owned", "Select a standalone Sketch container for conversion to a profile feature.");
    auto value = kind == document::FeatureKind::Feature ? document::PartDocument::create_feature_container(sketch_id)
        : kind == document::FeatureKind::Extrusion ? document::PartDocument::create_extrusion_container(sketch_id)
        : document::PartDocument::create_revolution_container(sketch_id);
    value.id = owner->id; value.feature_parent_id = owner->id; value.container_origin = owner->container_origin;
    value.placement = owner->placement; value.suppressed = owner->suppressed; value.combine_mode = owner->combine_mode;
    if (value.placement.value_locks.erase("profile_offset")) value.value_locks.insert("profile_offset");
    if (kind == document::FeatureKind::Feature) value.feature.profile_plane_offset = sketch->plane_offset;
    else if (kind == document::FeatureKind::Extrusion) value.extrusion.profile_plane_offset = sketch->plane_offset;
    else value.revolution.profile_plane_offset = sketch->plane_offset;
    return value;
}
void commit_profile(Workspace& live, const kernel::OcctKernel& kernel, const std::string& id,
    document::HistoryContainer value, ProfileEditMode mode, const std::optional<sketcher::Sketch>& owned_sketch,
    ProfileFailurePolicy failure_policy) {
    auto phase_start=std::chrono::steady_clock::now();
    const auto phase=[&](const char* name) {
        const auto now=std::chrono::steady_clock::now();
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Profile commit %s: %.3f ms\n",name,
            std::chrono::duration<double,std::milli>(now-phase_start).count());
        phase_start=now;
    };
    auto* state = live.open_part(id);
    if (!state) throw ProfileOperationError("unsupported_document", "Profile operations require an open Part.");
    validate_profile_definition(value);
    const auto& before = state->session.document();
    const auto* existing = before.find_container(value.id);
    const bool upgrading=mode==ProfileEditMode::Replace && existing && document::ordinary_profile(*existing) &&
        value.feature_kind==document::FeatureKind::Feature &&
        value.feature.sketch_id==(existing->feature_kind==document::FeatureKind::Extrusion?
            existing->extrusion.sketch_id:existing->revolution.sketch_id);
    if (mode == ProfileEditMode::Create) {
        if (existing || value.id.empty() || value.feature_id.empty())
            throw ProfileOperationError("identity_changed", "A new container must have a new nonempty identity.");
    } else {
        if (!existing) throw ProfileOperationError("container_not_found", "The requested container does not exist.");
        const bool transform = mode == ProfileEditMode::TransformSketch;
        if (transform ? existing->feature_kind != document::FeatureKind::Sketch : !upgrading && existing->feature_kind != value.feature_kind)
            throw ProfileOperationError("wrong_feature", "The requested profile type does not match the container.");
        if (existing->container_origin != value.container_origin || value.feature_parent_id != existing->id ||
            (!transform && value.feature_id != existing->feature_id) || (transform && (value.feature_id.empty() || value.feature_id == existing->feature_id)))
            throw ProfileOperationError("identity_changed", "Editing must preserve the container identity.");
    }
    const auto* body = existing ? before.body_owner_for_object(value.id) : before.body_history.find(before.body_history.active_body_id());
    if (body && body->derived_copy) throw ProfileOperationError("read_only_body", "A derived Body cannot be edited directly.");
    const bool extrusion = value.feature_kind == document::FeatureKind::Extrusion;
    const bool feature = value.feature_kind == document::FeatureKind::Feature;
    const auto sketch_id = feature ? value.feature.sketch_id : extrusion ? value.extrusion.sketch_id : value.revolution.sketch_id;
    normalize_owned_profile_front_references(value);
    auto next = before;
    if(upgrading)document::unify_profile_metadata(next,*existing);
    if (owned_sketch) {
        if (owned_sketch->id != sketch_id) throw ProfileOperationError("identity_changed", "The profile Sketch identity does not match its feature.");
        const auto found = std::ranges::find(next.sketches, sketch_id, &sketcher::Sketch::id);
        if (found != next.sketches.end() && !found->owner_container_id.empty() && found->owner_container_id != value.id)
            throw ProfileOperationError("profile_owned", "The Sketch already belongs to another container.");
        if (found == next.sketches.end()) next.sketches.push_back(*owned_sketch);
        else *found = *owned_sketch;
    }
    const auto profile = std::ranges::find(next.sketches, sketch_id, &sketcher::Sketch::id);
    if (profile == next.sketches.end()) throw ProfileOperationError("sketch_not_found", "Internal profile Sketch no longer exists");
    if (!profile->owner_container_id.empty() && profile->owner_container_id != value.id)
        throw ProfileOperationError("profile_owned", "The Sketch already belongs to another container.");
    const auto source = feature ? value.feature.profile_source : extrusion ? value.extrusion.profile_source : value.revolution.profile_source;
    if (feature) {
        if(document::feature_requires_sketch_rotation_axis(value.feature)) {
            const bool newly_selected=!existing ||
                existing->feature_kind!=document::FeatureKind::Feature ||
                !document::feature_requires_sketch_rotation_axis(existing->feature) ||
                (existing->feature.effective_side(0).operation!=document::FeatureSideOperation::Revolution &&
                 existing->feature.effective_side(1).operation!=document::FeatureSideOperation::Revolution) ||
                existing->feature.axis_segment_id!=value.feature.axis_segment_id;
            value.feature.axis_segment_id=prepare_revolution_axis(*profile,
                value.feature.axis_segment_id,
                source==document::ProfileSource::Internal&&newly_selected);
        }
    } else if (!extrusion) {
        const bool newly_selected=!existing ||
            existing->feature_kind!=document::FeatureKind::Revolution ||
            existing->revolution.axis_segment_id!=value.revolution.axis_segment_id;
        value.revolution.axis_segment_id=prepare_revolution_axis(*profile,
            value.revolution.axis_segment_id,
            source==document::ProfileSource::Internal&&newly_selected);
    }
    if (source == document::ProfileSource::Internal) {
        profile->owner_container_id = value.id;
        // An attached Sheet Revolution owns the same edge section as Bend.
        // Applying generic FRONT here would turn XY into XZ just for the
        // no-op comparison, then turn it back during sheet resolution.
        if(value.feature_kind==document::FeatureKind::Revolution&&
                value.revolution.sheet_metal&&value.revolution.sheet_attachment) {
            profile->plane_auto=true;profile->plane=sketcher::SketchPlane::XY;
        } else document::apply_automatic_sketch_work_plane(*profile,value.placement.references);
        profile->plane_offset = feature ? value.feature.profile_plane_offset : extrusion ? value.extrusion.profile_plane_offset : value.revolution.profile_plane_offset;
    }
    // Confirming an unchanged definition must keep its current calculation and
    // Undo boundary. The owned Sketch is part of the edit, not just its owner.
    if (mode == ProfileEditMode::Replace && existing && !upgrading) {
        const auto original_profile = std::ranges::find(before.sketches, sketch_id, &sketcher::Sketch::id);
        if (original_profile != before.sketches.end() &&
            original_profile->serialized() == profile->serialized() &&
            (commit_origin_display_only(live,id,value).has_value()||
             commit_rotation_axis_display_only(live,id,value).has_value())) return;
    }
    if(feature&&value.feature.type==document::FeatureType::Projection&&
            value.feature.projection.output==document::ProjectionOutput::Surface&&
            value.feature.projection.regions.empty())
        throw ProfileOperationError("invalid_arguments",
            "Select a retained region on the target face before confirming the projection.");
    const auto container_id = value.id;
    if (existing) *next.find_container(container_id) = std::move(value);
    else {next.insert_history_entry(document::PartHistoryKind::Feature, container_id); next.history.push_back(std::move(value));}
    if(existing)
        static_cast<void>(acknowledge_retained_history_edit(next,container_id));
    if(feature)for(std::size_t side=0;side<2;++side) {
        auto& current=next.find_container(container_id)->feature.sides[side];
        if(current.targets.size()>1&&existing&&existing->feature_kind==document::FeatureKind::Feature) {
            const auto& old=existing->feature.sides[side];
            const auto primary=old.targets.size()==1?std::optional<kernel::FaceReference>{old.targets.front().reference}:old.up_to.primary_cap_source;
            if(primary) {
                if(current.up_to.primary_cap_source&&current.up_to.primary_cap_source!=primary)
                    throw ProfileOperationError("identity_changed","Editing must preserve the container identity.");
                current.up_to.primary_cap_source=primary;
            }
        }
    }
    const auto& previous = state->session.calculated_boundaries();
    if (feature) {
        auto& container=*next.find_container(container_id);
        if(container.feature.type==document::FeatureType::Projection)
            for(auto& target:container.feature.projection.targets)if(target.external_source)
                target=prepare_skeleton_end_target(live,next,container.id,target,&kernel,true);
        if(container.feature.type==document::FeatureType::Wrapping&&container.feature.wrapping.target) {
            auto& target=*container.feature.wrapping.target;
            if(target.external_source)target=prepare_skeleton_end_target(live,next,container.id,target,&kernel,true);
        }
        if(container.feature.type==document::FeatureType::Modeling || container.feature.type==document::FeatureType::Axis)
        for (auto& side:container.feature.sides) {
            const bool limit=((side.operation==document::FeatureSideOperation::Extrusion ||
                (container.feature.type==document::FeatureType::Axis&&side.axis_enabled)) && side.extrusion_extent==document::EndCondition::UpTo) ||
                (side.operation==document::FeatureSideOperation::Revolution && side.rotation_extent==document::FeatureRotationExtent::UpTo);
            if(!limit)continue;
            if (container.feature.symmetric && &side==&container.feature.sides[1]) continue;
            for(std::size_t row=0;row<side.targets.size();++row)try {
                if(side.targets[row].external_source) {
                    if(container.feature.type!=document::FeatureType::Modeling||side.operation!=document::FeatureSideOperation::Extrusion)
                        throw ProfileOperationError("invalid_reference","Invalid Feature definition.");
                    side.targets[row]=prepare_skeleton_end_target(live,next,container.id,side.targets[row],&kernel);
                } else side.targets[row]=prepare_profile_end_target(next,previous,container,side.targets[row]);
            }catch(const std::runtime_error&) {
                if(document::feature_uses_extended_up_to(container.feature))
                    throw kernel::OrderedUpToError(kernel::OrderedUpToFailure::InvalidInput,row,row);
                throw;
            }
        }
    }
    if(extrusion) {
        auto& parameters=next.find_container(container_id)->extrusion;
        const auto prepare=[&](document::EndCondition condition,auto& targets) {
            if(condition!=document::EndCondition::UpTo)return;
            if(targets.size()!=1)throw ProfileOperationError("missing_reference","Select exactly one extrusion end reference.");
            targets.front()=prepare_profile_end_target(next,previous,*next.find_container(container_id),targets.front());
        };
        prepare(parameters.end_condition_forward,parameters.end_targets_forward);
        if(parameters.extent_mode==document::ProfileExtentMode::TwoSides)prepare(parameters.end_condition_reverse,parameters.end_targets_reverse);
    }
    phase("definition and limits");
    const auto before_projection_state=local_sketch_reference_projection_state(before);
    auto next_projection_state=local_sketch_reference_projection_state(next);
    const auto* pending_container=next.find_container(container_id);
    const auto unchanged_profile_frame_definition=[&] {
        if(!existing||!pending_container||
                existing->feature_kind!=pending_container->feature_kind||
                existing->placement!=pending_container->placement)
            return false;
        switch(existing->feature_kind) {
        case document::FeatureKind::Feature:
            return existing->feature.type==pending_container->feature.type&&
                existing->feature.profile_source==pending_container->feature.profile_source&&
                existing->feature.sketch_id==pending_container->feature.sketch_id&&
                existing->feature.profile_plane_offset==pending_container->feature.profile_plane_offset;
        case document::FeatureKind::Extrusion:
            return existing->extrusion.profile_source==pending_container->extrusion.profile_source&&
                existing->extrusion.sketch_id==pending_container->extrusion.sketch_id&&
                existing->extrusion.profile_plane_offset==pending_container->extrusion.profile_plane_offset;
        case document::FeatureKind::Revolution:
            return existing->revolution.profile_source==pending_container->revolution.profile_source&&
                existing->revolution.sketch_id==pending_container->revolution.sketch_id&&
                existing->revolution.profile_plane_offset==pending_container->revolution.profile_plane_offset;
        default:return false;
        }
    };
    const bool frame_unchanged=unchanged_profile_frame_definition();
    const bool reuse_resolved_profile_frame=frame_unchanged&&
        before_projection_state&&next_projection_state&&
        *before_projection_state==*next_projection_state;
    if(!reuse_resolved_profile_frame) {
        kernel::ViewerReferenceGeometry geometry;
        bool attached_input=false;
        if(pending_container->feature_kind==document::FeatureKind::Revolution&&
                pending_container->revolution.sheet_metal&&pending_container->revolution.sheet_attachment)
            if(const auto* input=calculated_operation_input(state->session,existing?container_id:std::string{})) {
                geometry=document::sheet_attachment_reference_geometry(input->mesh);
                attached_input=true;
            }
        if(!attached_input)geometry=construction_reference_source_geometry(previous);
        append_reference_geometry(geometry, next.origin_viewer_mesh().original_references);
        append_reference_geometry(geometry, next.construction_viewer_mesh().original_references);
        if(attached_input)resolve_sheet_feature_drafts(next,{container_id},std::move(geometry));
        else next.resolve_constructions(geometry);
        next_projection_state=local_sketch_reference_projection_state(next);
    }
    if(!next.find_container(container_id)->placement.reference_valid)
        throw ProfileOperationError("invalid_reference", "The proposed feature placement references cannot be resolved.");
    phase("placement preflight");
    auto policy = feature_definition_calculation_policy(before, previous, container_id);
    if(feature&&(next.find_container(container_id)->feature.type==document::FeatureType::Projection||next.find_container(container_id)->feature.type==document::FeatureType::Wrapping))
        policy.reject_errors=true;
    if (existing) {policy.edited_document_id = id; policy.edited_history_limit = before.history_index(container_id);}
    if(existing && policy.edited_history_limit &&
        *policy.edited_history_limit+1==before.history.size()) {
        policy.reuse_unchanged_local_sketch_references=
            before_projection_state&&next_projection_state&&
            *before_projection_state==*next_projection_state;
        policy.reuse_unchanged_reference_resolution=
            reuse_resolved_profile_frame &&
            policy.reuse_unchanged_local_sketch_references &&
            last_profile_has_no_reference_consumers(next, container_id);
        if(policy.reuse_unchanged_reference_resolution)
            policy.unchanged_last_operation_owner=container_id;
    }
    if(feature&&next.find_container(container_id)->feature.type==document::FeatureType::Modeling) {
        const auto& parameters=next.find_container(container_id)->feature;
        for(std::size_t i=0;i<(parameters.symmetric?1u:2u);++i) {
            const auto side=parameters.effective_side(i);
            const bool extended=(side.operation==document::FeatureSideOperation::Extrusion&&side.extrusion_extent==document::EndCondition::UpTo&&
                (side.targets.size()>1||side.up_to.length_correction!=0||
                    (parameters.result_type==document::ProfileResultType::Solid&&side.up_to.from_target_surface)))||
                (side.operation==document::FeatureSideOperation::Revolution&&side.rotation_extent==document::FeatureRotationExtent::UpTo&&
                (side.targets.size()>1||side.up_to.angle_correction_degrees!=0));
            if(extended) {
                policy.reject_errors=true;policy.edited_document_id=id;policy.edited_history_limit=next.history_index(container_id);break;
            }
        }
        // Interactive OK may retain a valid authored definition whose geometry
        // fails. The calculated boundary records that failure and input state;
        // structural/reference validation above still rejects invalid ownership.
        if(failure_policy==ProfileFailurePolicy::KeepDefinition)policy.reject_errors=false;
    }
    refresh_linked_sketch_profiles(live,next,container_id);
    auto calculated = calculate_part_with_resolved_references(kernel, next, &previous, policy);
    if(existing&&frame_unchanged&&existing->feature_kind==document::FeatureKind::Feature&&
       existing->feature.reversed_sides!=next.find_container(container_id)->feature.reversed_sides)
        follow_reversed_extrusion(before,next,*existing,kernel,calculated,policy);
    phase("settled calculation");
    // Settling returns only after Sketch references stop changing. Section
    // placements are finalized at that return boundary, so retain their later
    // refresh; ordinary profiles must not repeat the complete stable pass.
    if(!next.sections.empty()) {
        static_cast<void>(refresh_sketch_external_references(next, calculated));
        phase("section reference refresh");
    }
    commit_part_document(live,id,std::move(next), std::move(calculated));
    phase("native transaction");
}
kernel::HistoryOperation feature_preview_operation(document::PartDocument carrier,
        const document::HistoryContainer& definition) {
    auto* current=carrier.find_container(definition.id);
    if(!current)throw ProfileOperationError("invalid_feature","Invalid Feature definition.");
    *current=definition;
    const auto entry=std::ranges::find(carrier.history_order,definition.id,&document::PartHistoryEntry::id);
    if(entry!=carrier.history_order.end())carrier.history_cursor=static_cast<std::size_t>(entry-carrier.history_order.begin())+1;
    // An unfinished downstream feature must not prevent previewing this
    // earlier definition. Preserve and report an error on the requested item.
    const auto operations=carrier.kernel_operations(true,true);
    const auto found=std::ranges::find(operations,definition.id,&kernel::HistoryOperation::owner_id);
    if(found==operations.end())throw ProfileOperationError("invalid_feature","Invalid Feature definition.");
    if(!found->input_error.empty())throw std::runtime_error(found->input_error);
    auto result=*found;result.body={};return result;
}

kernel::BodySnapshot feature_preview_part_sources(const document::DocumentSession& session,
        const std::string& container_id) {
    const auto& boundaries=session.calculated_boundaries();
    if(boundaries.empty())return {};
    const auto& document=session.document();
    const auto* input=calculated_operation_input(session,container_id);
    if(!input)return boundaries.back();
    if(document.body_history.bodies().empty())return *input;
    const auto* body=container_id.empty()?document.body_history.find(document.body_history.active_body_id()):
        document.body_owner_for_object(container_id);
    if(!body)return boundaries.back();
    // The edited Body must supply its rollback input, not the final result
    // which may already have consumed the selected target face. Other Bodies
    // retain their current immutable data and document placement.
    auto sources=boundaries.back();
    sources.body_boundaries[body->scope.id]=std::vector<kernel::BodyResult>{*input};
    sources.body_outputs[body->scope.id]=*input;
    return sources;
}

std::vector<kernel::OrderedUpToPatch> feature_preview_external_sources(
        const assembly::AssemblyDocument& source,const document::HistoryContainer& definition) {
    kernel::ExtrusionRequest request;request.ordered_end_limit.emplace();
    for(std::size_t side=0;side<(definition.feature.symmetric?1u:2u);++side) {
        const auto end=definition.feature.effective_side(side);
        if(!((end.operation==document::FeatureSideOperation::Extrusion&&end.extrusion_extent==document::EndCondition::UpTo)||
             (end.operation==document::FeatureSideOperation::Revolution&&end.rotation_extent==document::FeatureRotationExtent::UpTo)))continue;
        for(const auto& target:end.targets) {
            if(target.kind==document::EndTargetKind::Point||document::profile_target_is_datum(target.reference))continue;
            kernel::OrderedUpToPatch patch;patch.source_reference=target.reference;
            patch.target.reference=target.reference;patch.target.reference.instance_path.clear();
            request.ordered_end_limit->patches.push_back(std::move(patch));
        }
    }
    std::vector<kernel::HistoryOperation> operations{{definition.id,std::move(request)}};
    detail::attach_ordered_up_to_sources(source,operations);
    return std::get<kernel::ExtrusionRequest>(operations.front().primitive).ordered_end_limit->patches;
}

kernel::BodySnapshot feature_preview_assembly_input(const assembly::AssemblyDocument& source,
        const std::vector<std::string>& targets) {
    kernel::BodyResult result;result.kernel_shape=kernel::kernel_body_compound;
    for(const auto& id:targets) {
        const auto found=std::ranges::find(source.components,id,&assembly::PartOccurrence::occurrence_id);
        if(found==source.components.end()) {
            const auto weld=std::ranges::find(source.welds,id,&assembly::Weld::id);
            if(weld==source.welds.end()||weld->suppressed)continue;
            if(weld->solid) {
                result.kernel_compound_bodies.push_back(id);
                result.body_outputs.emplace(id,*weld->solid);
                result.source_fingerprint+=":"+id+":"+weld->solid->get().source_fingerprint;
            }
            // The through-all extent for a zero-thickness bond is determined
            // by its two real supports, also when only the bond was selected.
            for(const auto& face:weld->definition.faces)
                if(const auto* item=source.find_occurrence(face.occurrence);
                   item&&!item->suppressed&&!result.body_outputs.contains(face.occurrence)) {
                    const auto input=feature_preview_assembly_input(source,{face.occurrence});
                    if(input->kernel_shape.empty())continue;
                    result.kernel_compound_bodies.push_back(face.occurrence);
                    result.body_outputs.emplace(face.occurrence,input);
                    result.source_fingerprint+=input->source_fingerprint;
                }
            continue;
        }
        if(found->suppressed||found->calculated_source->kernel_shape.empty()||result.body_outputs.contains(id))continue;
        // Wrap the immutable source rather than copying its mesh or BRep.
        kernel::BodyResult placed;placed.kernel_shape=kernel::kernel_body_compound;
        placed.kernel_compound_bodies.push_back("source");placed.body_outputs.emplace("source",found->calculated_source);
        const auto& p=found->placement;
        placed.kernel_placements.push_back({{p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z}});
        result.kernel_compound_bodies.push_back(id);result.body_outputs.emplace(id,std::move(placed));
        kernel::HistoryOperation frame;frame.body.id=id;frame.body.translation={p.x,p.y,p.z};
        frame.body.rotation_degrees={p.rotation_x,p.rotation_y,p.rotation_z};
        result.source_fingerprint+=":"+id+":"+found->calculated_source->source_fingerprint+":"+kernel::history_fingerprint({frame},1);
    }
    return result.kernel_compound_bodies.empty()?kernel::BodySnapshot{}:kernel::BodySnapshot{std::move(result)};
}
} // namespace zima::workspace
