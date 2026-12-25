#pragma once
#include <cmath>
#include <limits>
#include <numbers>
#include <set>
#include <span>
#include <iomanip>
#include <sstream>
#include <locale>
#include <string_view>
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::kernel {
// A basic (theoretically exact) dimension is mutually exclusive with deviations.
inline bool dimension_is_basic(const DimensionTextStyle& style) {
    return style.tolerance_mode == "basic";
}
inline bool dimension_is_basic(const ViewerDimension& dimension) {
    return dimension.source_text_style && dimension_is_basic(*dimension.source_text_style);
}
inline std::string dimension_unit_text(const std::string& suffix) {
    const auto first=suffix.find_first_not_of(" \t");
    return first!=std::string::npos && suffix.compare(first,2,"mm")==0
        ? suffix.substr(first) : suffix;
}
inline DimensionTextStyle dimension_text_style(const ViewerDimension& d) {
    if(d.source_text_style)return *d.source_text_style;
    DimensionTextStyle style;style.prefix=d.label_prefix;style.suffix=d.unit_suffix;style.text_override=d.display_text_override;
    if(d.kind==ViewerDimensionKind::Radius && style.prefix.starts_with("R"))style.prefix.erase(0,1);
    if(d.kind==ViewerDimensionKind::Diameter && style.prefix.starts_with("⌀"))style.prefix.erase(0,std::string("⌀").size());
    return style;
}
inline std::string dimension_decimal_text(std::string text) {
    std::replace(text.begin(), text.end(), '.', ',');
    return text;
}
inline bool dimension_annotation_unit_valid(const std::string& unit) {
    return unit.empty()||unit=="mm"||unit=="cm"||unit=="m"||unit=="in"||unit=="deg"||unit=="rad";
}
inline double dimension_annotation_scale(const std::string& unit,ViewerDimensionKind kind) {
    if(unit.empty())return 1.;
    if(kind==ViewerDimensionKind::Angular) {
        if(unit=="deg")return 1.;
        if(unit=="rad")return 180./std::numbers::pi;
    } else {
        if(unit=="mm")return 1.;
        if(unit=="cm")return 10.;
        if(unit=="m")return 1000.;
        if(unit=="in")return 25.4;
    }
    throw std::invalid_argument("Invalid dimension annotation units");
}
inline std::string dimension_number(double value, int decimals,bool keep_trailing_zeros=false) {
    std::ostringstream number;
    number.imbue(std::locale::classic());
    number << std::fixed << std::setprecision(std::clamp(decimals, 0, 12)) << value;
    auto result = number.str();
    if (!keep_trailing_zeros && result.find('.') != std::string::npos) {
        while (result.ends_with('0')) result.pop_back();
        if (result.ends_with('.')) result.pop_back();
    }
    if (result.starts_with('-') && result.find_first_not_of("-0.")==std::string::npos)result.erase(0,1);
    return dimension_decimal_text(std::move(result));
}
inline std::string dimension_signed_deviation(std::string value,char default_sign) {
    if(value.starts_with('+')||value.starts_with('-'))return value;
    return default_sign+value;
}
inline std::string dimension_text(const ViewerDimension& d,const DimensionTextStyle& style,bool inch_drawing=false) {
    if(!style.text_override.empty())return style.text_override;
    const auto numeric=[&](std::string value) {
        value=dimension_decimal_text(std::move(value));
        if(inch_drawing&&style.value_unit=="in") {
            std::replace(value.begin(),value.end(),',','.');
            if(value.starts_with("0."))value.erase(0,1);
            else if(value.starts_with("-0.")||value.starts_with("+0."))value.erase(1,1);
        }
        return value;
    };
    std::ostringstream text;text<<style.prefix<<(d.kind==ViewerDimensionKind::Radius?"R":d.kind==ViewerDimensionKind::Diameter?"⌀":"")
        <<numeric(dimension_number(d.value/dimension_annotation_scale(style.value_unit,d.kind),style.decimals,style.keep_trailing_zeros))<<dimension_unit_text(style.suffix);
    if(style.tolerance_mode=="symmetric")text<<" ±"<<numeric(style.symmetric_tolerance);
    if(style.tolerance_mode=="single_deviation")text<<" "<<numeric(style.single_tolerance);
    if(style.tolerance_mode=="deviations")text<<" "<<dimension_signed_deviation(numeric(style.upper_tolerance),'+')
        <<" /"<<dimension_signed_deviation(numeric(style.lower_tolerance),'-');
    return text.str();
}
inline ModelEnvelope model_envelope(const ViewerMesh &mesh) {
    ModelEnvelope bounds;
    // Visit shared indices once, in first-use order. Unreferenced vertices
    // and invalid indices remain excluded from the visible bounds.
    std::vector<unsigned char> used(mesh.triangles.size()>mesh.vertices.size()?mesh.vertices.size():0);
    for (auto index : mesh.triangles)
        if (index < mesh.vertices.size()&&(used.empty()||!used[index])) {
            bounds.include(mesh.vertices[index]);
            if(!used.empty())used[index]=1;
        }
    for (const auto &edge : mesh.edges)
        if (!edge.construction && !edge.annotation && !edge.reference.semantic_key.starts_with("origin:"))
            for (auto point : edge.points)
                bounds.include(point);
    return bounds;
}
// The supplied packets must be disjoint, ordered parts of this exact
// publication. Resolve geometry before display-only axes across all packets.
inline void include_object_samples(std::map<ObjectEnvelopeKey,ModelEnvelope>& result,
        std::span<const ViewerMesh* const> packets,
        const std::set<ObjectEnvelopeKey>* changed_frames=nullptr) {
    // Consecutive samples usually belong to one occurrence. Map insertions
    // preserve these pointers; reuse only the lookup, never calculated bounds.
    std::string_view last_owner,last_path;
    bool have_last=false;
    ModelEnvelope *last_bounds = nullptr;
    const auto bounds_for = [&](const auto &ref) -> ModelEnvelope* {
        if (!ref.valid()) return nullptr;
        if (!have_last || last_owner != ref.owner_id || last_path != ref.instance_path) {
            last_owner=ref.owner_id;last_path=ref.instance_path;have_last=true;
            const ObjectEnvelopeKey key{ref.owner_id,ref.instance_path};
            last_bounds=changed_frames&&!changed_frames->contains(key)?nullptr:&result.try_emplace(key).first->second;
        }
        return last_bounds;
    };
    const auto add = [&](const auto &ref, Vec3 point) {
        if (auto* bounds=bounds_for(ref)) bounds->include(point);
    };
    const auto triangles = [&](const auto &packet) {
        if (packet.triangles.empty() || packet.triangle_references.empty()) return;
        // Each indexed vertex contributes once to the same owner/occurrence.
        // Map nodes keep stable addresses; a different owner replaces the slot.
        // Retain first-visit order, invalid-index handling and exact frame math.
        std::vector<const ModelEnvelope*> included(
            packet.triangles.size()>packet.vertices.size()?packet.vertices.size():0);
        bool skip=false;
        const FaceReference* previous=nullptr;
        ModelEnvelope* bounds=nullptr;
        for (std::size_t first=0; first<packet.triangles.size(); first+=3) {
            if (first/3>=packet.triangle_references.size()) break;
            const auto& ref=packet.triangle_references[first/3];
            // Packed face records repeat across triangles. A passive record
            // cannot contribute any samples to an active frame update.
            if(previous!=&ref) {
                previous=&ref;
                bounds=nullptr;
                skip=false;
            }
            if(skip)continue;
            for (std::size_t corner=first; corner<std::min(first+3,packet.triangles.size()); ++corner) {
                const auto index=packet.triangles[corner];
                if (index>=packet.vertices.size()) continue;
                if(!bounds) {
                    bounds=bounds_for(ref);
                    if(!bounds) {skip=true;break;}
                }
                if (included.empty() || included[index]!=bounds) {
                    bounds->include(packet.vertices[index]);
                    if (!included.empty()) included[index]=bounds;
                }
            }
        }
    };
    for(const auto* mesh:packets)triangles(*mesh);
    for(const auto* mesh:packets)triangles(mesh->original_references);
    for(bool original:{false,true})for(const auto* mesh:packets)
        for (const auto &edge : original?mesh->original_references.edges:mesh->edges)
            if (!edge.points.empty())
                if (auto* bounds=bounds_for(edge.reference))
                    for (auto point : edge.points) bounds->include(point);
    for(bool original:{false,true})for(const auto* mesh:packets)
        for(const auto& point:original?mesh->original_references.points:mesh->points)
            add(point.reference,point.position);
    // A display axis must not inflate its owner's geometric envelope.
    // Only axis-only objects without geometry derive bounds from display span.
    std::set<ObjectEnvelopeKey> geometric_frames;
    for(const auto& [key,frame]:result)if(frame.valid)geometric_frames.insert(key);
    for(bool original:{false,true})for(const auto* mesh:packets)
        for(const auto& axis:original?mesh->original_references.axes:mesh->axes) {
            if(geometric_frames.contains({axis.reference.owner_id,axis.reference.instance_path}))continue;
            const double length = std::hypot(axis.direction.x, axis.direction.y, axis.direction.z);
            if (length > 1e-12)
                for (double sign : {-1., 1.})
                    add(axis.reference, {axis.point.x + sign * axis.direction.x *
                                                            axis.display_length / (2 * length),
                                         axis.point.y + sign * axis.direction.y *
                                                            axis.display_length / (2 * length),
                                         axis.point.z + sign * axis.direction.z *
                                                            axis.display_length / (2 * length)});
        }
}
inline std::map<ObjectEnvelopeKey, ModelEnvelope>
object_envelopes(const ViewerMesh &mesh, std::map<ObjectEnvelopeKey, ModelEnvelope> result = {},
                 const std::set<ObjectEnvelopeKey>* changed_frames = nullptr) {
    // A caller may extend a completed result for this exact, unchanged mesh
    // after changing only named frames (for example feature/container aliases).
    // Reinclude those owners in their new frames, preserving the ordinary
    // sample order and axis-only rule. This is operation-local evidence, not
    // a cache that can survive a geometry edit.
    if(changed_frames && changed_frames->empty())return result;
    for (const auto &[key, frame] : mesh.annotation_frames)
        result.try_emplace(key, frame);
    if ((!changed_frames || changed_frames->contains({})) &&
            (!result.contains({}) || !result.at({}).valid))
        result[{}] = model_envelope(mesh);
    include_object_samples(result,std::array{&mesh},changed_frames);
    return result;
}
// Consume resolved Euler placement (X, then Y, then Z); this does not resolve
// references or change the shared placement contract.
inline ModelEnvelope annotation_frame(Vec3 origin, Vec3 degrees) {
    const auto rotate = [&](Vec3 p) {
        const auto x = degrees.x * std::numbers::pi / 180, y = degrees.y * std::numbers::pi / 180,
                   z = degrees.z * std::numbers::pi / 180;
        p = {p.x, p.y * std::cos(x) - p.z * std::sin(x), p.y * std::sin(x) + p.z * std::cos(x)};
        p = {p.x * std::cos(y) + p.z * std::sin(y), p.y, -p.x * std::sin(y) + p.z * std::cos(y)};
        return Vec3{p.x * std::cos(z) - p.y * std::sin(z), p.x * std::sin(z) + p.y * std::cos(z),
                    p.z};
    };
    ModelEnvelope frame;
    frame.origin = origin;
    frame.axes = {rotate({1, 0, 0}), rotate({0, 1, 0}), rotate({0, 0, 1})};
    return frame;
}
inline ModelEnvelope composed_annotation_frame(const ModelEnvelope &parent, ModelEnvelope child) {
    const auto zero = parent.origin;
    child.origin = parent.world(child.origin);
    for (auto &axis : child.axes) {
        const auto p = parent.world(axis);
        axis = {p.x - zero.x, p.y - zero.y, p.z - zero.z};
    }
    return child;
}
// Stored separately from measuring/driving data. Plane rotation is about the
// measured direction, so it never changes the measured length.
struct DimensionLayout {
    int plane_quarter_turns{};
    std::optional<double> envelope_offset;
    double text_along{}, text_outward{};
    bool arrows_reversed{};
    double line_offset{};
    bool radius_center_line_hidden{};
    std::optional<DimensionTextStyle> text_style;
    double radius_rotation_degrees{};
    bool operator==(const DimensionLayout &) const = default;
};
inline void cycle_dimension_presentation(DimensionLayout &layout, ViewerDimensionKind kind) {
    if (kind != ViewerDimensionKind::Radius) {
        layout.arrows_reversed = !layout.arrows_reversed;
    } else if (layout.radius_center_line_hidden) {
        layout.radius_center_line_hidden = false;
        layout.arrows_reversed = false;
    } else if (layout.arrows_reversed) {
        layout.radius_center_line_hidden = true;
    } else {
        layout.arrows_reversed = true;
    }
}
struct DimensionLayoutEntry {
    std::string owner_id, semantic_key;
    DimensionLayout layout;
    bool operator==(const DimensionLayoutEntry &) const = default;
};
inline Vec3 dimension_add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 dimension_sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 dimension_scale(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dimension_dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 dimension_cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 dimension_unit(Vec3 a) {
    const auto n = std::sqrt(dimension_dot(a, a));
    return n > 1e-12 ? dimension_scale(a, 1 / n) : Vec3{};
}
inline void validate_dimension_layout(const DimensionLayout &layout) {
    if (layout.plane_quarter_turns < 0 || layout.plane_quarter_turns > 3 ||
        (layout.envelope_offset &&
         (!std::isfinite(*layout.envelope_offset) || *layout.envelope_offset < 0)) ||
        !std::isfinite(layout.text_along) || !std::isfinite(layout.text_outward) || !std::isfinite(layout.line_offset) || !std::isfinite(layout.radius_rotation_degrees))
        throw std::invalid_argument("Invalid dimension presentation");
}
inline Vec3 dimension_measurement_direction(const ViewerDimension& d) {
    if(d.kind==ViewerDimensionKind::Linear && d.measurement_direction)
        return dimension_unit(*d.measurement_direction);
    return dimension_unit(dimension_sub(d.kind==ViewerDimensionKind::Angular?d.line_first:d.witness_second,d.witness_first));
}
inline ViewerDimension layout_dimension(ViewerDimension d, const ModelEnvelope &bounds,
                                        const DimensionLayout &layout) {
    validate_dimension_layout(layout);
    if(layout.text_style){d.display_text_override=dimension_text(d,*layout.text_style);d.source_text_style=layout.text_style;}
    d.arrows_reversed = layout.arrows_reversed;
    d.radius_center_line_hidden = layout.radius_center_line_hidden;
    auto normal = dimension_unit(d.plane_normal);
    const bool angular = d.kind == ViewerDimensionKind::Angular;
    const auto direction = dimension_measurement_direction(d);
    auto outward = dimension_unit(dimension_cross(normal, direction));
    if (dimension_dot(direction, direction) < .5 || dimension_dot(outward, outward) < .5)
        return d;
    if (angular && layout.plane_quarter_turns)
        throw std::invalid_argument("Angular dimension plane is defined by its measured rays");
    const bool radial=d.kind==ViewerDimensionKind::Radius || d.kind==ViewerDimensionKind::Diameter;
    if(radial) {
        const auto radius=std::sqrt(dimension_dot(dimension_sub(d.witness_second,d.witness_first),dimension_sub(d.witness_second,d.witness_first)));
        const double rotation=layout.radius_rotation_degrees*std::numbers::pi/180.;
        const auto ray=dimension_add(dimension_scale(direction,std::cos(rotation)),dimension_scale(outward,std::sin(rotation)));
        const auto side=dimension_cross(normal,ray);
        double default_distance=d.label_position?dimension_dot(dimension_sub(*d.label_position,d.witness_first),direction):radius+8;
        if(layout.envelope_offset&&bounds.valid){
            double support=radius;
            for(auto corner:bounds.corners())support=std::max(support,dimension_dot(dimension_sub(corner,d.witness_first),ray));
            default_distance=support+*layout.envelope_offset;
        }
        d.witness_second=dimension_add(d.witness_first,dimension_scale(ray,radius));
        d.line_first=d.witness_first;d.line_second=d.witness_second;d.plane_normal=normal;
        d.label_position=dimension_add(d.witness_first,dimension_add(dimension_scale(ray,default_distance+layout.text_along),dimension_scale(side,layout.text_outward)));
        return d;
    }
    const double angle = layout.plane_quarter_turns * std::numbers::pi / 2;
    const auto rotate = [&](Vec3 p) {
        const auto v = dimension_sub(p, d.witness_first);
        return dimension_add(
            d.witness_first,
            dimension_add(
                dimension_scale(direction, dimension_dot(v, direction)),
                dimension_add(
                    dimension_scale(outward, dimension_dot(v, outward) * std::cos(angle) -
                                                 dimension_dot(v, normal) * std::sin(angle)),
                    dimension_scale(normal, dimension_dot(v, outward) * std::sin(angle) +
                                                dimension_dot(v, normal) * std::cos(angle)))));
    };
    d.line_first = rotate(d.line_first);
    d.line_second = rotate(d.line_second);
    if (d.label_position)
        d.label_position = rotate(*d.label_position);
    outward = dimension_unit(dimension_add(dimension_scale(outward, std::cos(angle)),
                                           dimension_scale(normal, std::sin(angle))));
    d.plane_normal = dimension_unit(dimension_cross(direction, outward));
    if (layout.envelope_offset && bounds.valid) {
        if (angular) {
            double radius = 0;
            for (auto corner : bounds.corners()) {
                auto v = dimension_sub(corner, d.witness_first);
                v = dimension_sub(v, dimension_scale(normal, dimension_dot(v, normal)));
                radius = std::max(radius, std::sqrt(dimension_dot(v, v)));
            }
            radius += *layout.envelope_offset;
            d.line_first = dimension_add(d.witness_first, dimension_scale(direction, radius));
            d.line_second = dimension_add(
                d.witness_first,
                dimension_scale(dimension_unit(dimension_sub(d.line_second, d.witness_first)),
                                radius));
            const auto theta = d.sweep_degrees * std::numbers::pi / 360;
            d.label_position = dimension_add(
                d.witness_first,
                dimension_scale(dimension_add(dimension_scale(direction, std::cos(theta)),
                                              dimension_scale(outward, std::sin(theta))),
                                radius + 2.0));
        } else {
            double support = -std::numeric_limits<double>::infinity();
            for (auto corner : bounds.corners())
                support = std::max(support, dimension_dot(corner, outward));
            support += *layout.envelope_offset;
            d.line_first = dimension_add(
                d.witness_first,
                dimension_scale(outward, support - dimension_dot(d.witness_first, outward)));
            d.line_second = dimension_add(
                d.witness_second,
                dimension_scale(outward, support - dimension_dot(d.witness_second, outward)));
            d.label_position =
                dimension_add(dimension_scale(dimension_add(d.line_first, d.line_second), .5),
                              dimension_scale(outward, 2.0));
        }
    }
    if (layout.line_offset) {
        if (angular) {
            const auto old=dimension_sub(d.line_first,d.witness_first);
            const auto radius=std::sqrt(dimension_dot(old,old));
            if(radius>1e-9){const double ratio=std::max(.1,radius+layout.line_offset)/radius;
                d.line_first=dimension_add(d.witness_first,dimension_scale(old,ratio));
                d.line_second=dimension_add(d.witness_first,dimension_scale(dimension_sub(d.line_second,d.witness_first),ratio));
                if(d.label_position)d.label_position=dimension_add(d.witness_first,dimension_scale(dimension_sub(*d.label_position,d.witness_first),ratio));}
        } else {
            const auto move=dimension_scale(outward,layout.line_offset);
            d.line_first=dimension_add(d.line_first,move);d.line_second=dimension_add(d.line_second,move);
            if(d.label_position)d.label_position=dimension_add(*d.label_position,move);
            else d.label_position=dimension_scale(dimension_add(d.line_first,d.line_second),.5);
        }
    }
    if (layout.text_along || layout.text_outward)
        d.label_position =
            dimension_add(d.label_position.value_or(
                              dimension_scale(dimension_add(d.line_first, d.line_second), .5)),
                          dimension_add(dimension_scale(direction, layout.text_along),
                                        dimension_scale(outward, layout.text_outward)));
    if (radial && d.label_position) {
        const auto delta = dimension_sub(*d.label_position, d.witness_first);
        d.label_position = dimension_sub(*d.label_position,
            dimension_scale(d.plane_normal, dimension_dot(delta, d.plane_normal)));
    }
    return d;
}
inline DimensionLayout dragged_dimension_layout(const ViewerDimension &shown,
                                                const ModelEnvelope &bounds,
                                                DimensionLayout initial, int handle, double along,
                                                double outward, bool circular_angular = false,
                                                std::optional<Vec3> text_grip = std::nullopt) {
    if (shown.kind == ViewerDimensionKind::Radius || shown.kind == ViewerDimensionKind::Diameter) {
        if(handle==0){
            // Use the rendered grip as the interaction root. The text and rim
            // share one bearing; the measured circle radius never changes.
            const auto u=dimension_measurement_direction(shown);
            const auto v=dimension_unit(dimension_cross(shown.plane_normal,u));
            const auto old=dimension_sub(shown.label_position.value_or(shown.witness_second),shown.witness_first);
            const auto grip=dimension_sub(text_grip.value_or(shown.label_position.value_or(shown.witness_second)),shown.witness_first);
            const double x=dimension_dot(grip,u)+along,y=dimension_dot(grip,v)+outward;
            const double sign=dimension_dot(grip,u)<0?-1.:1.;
            const double distance=sign*std::hypot(x,y);
            if(std::abs(distance)<1e-9)return initial;
            const double rotation=std::atan2(sign*y,sign*x);
            initial.radius_rotation_degrees+=rotation*180/std::numbers::pi;
            double base=dimension_dot(old,u)-initial.text_along;
            if(initial.envelope_offset&&bounds.valid){
                const auto ray=dimension_add(dimension_scale(u,std::cos(rotation)),dimension_scale(v,std::sin(rotation)));
                base=std::sqrt(dimension_dot(dimension_sub(shown.witness_second,shown.witness_first),dimension_sub(shown.witness_second,shown.witness_first)));
                for(auto corner:bounds.corners())base=std::max(base,dimension_dot(dimension_sub(corner,shown.witness_first),ray));
                base+=*initial.envelope_offset;
            }
            initial.text_along=distance-base;initial.text_outward=0;
            return initial;
        }
        const auto radius_vector=dimension_sub(shown.witness_second,shown.witness_first);
        const double radius=std::sqrt(dimension_dot(radius_vector,radius_vector));
        const double side=shown.kind==ViewerDimensionKind::Diameter&&handle==1?-1.:1.;
        if(std::hypot(radius+side*along,outward)>1e-9)
            initial.radius_rotation_degrees+=std::atan2(side*outward,radius+side*along)*180/std::numbers::pi;
        return initial;
    }
    if(circular_angular&&shown.kind==ViewerDimensionKind::Angular){
        const auto u=dimension_measurement_direction(shown);
        const auto v=dimension_unit(dimension_cross(shown.plane_normal,u));
        const auto old_radius=dimension_sub(shown.line_first,shown.witness_first);
        const double radius=std::sqrt(dimension_dot(old_radius,old_radius));
        if(radius<1e-9)return initial;
        const auto default_label=dimension_scale(dimension_add(shown.line_first,shown.line_second),.5);
        const auto label=dimension_sub(shown.label_position.value_or(default_label),shown.witness_first);
        const auto grip=dimension_sub(handle==0?text_grip.value_or(shown.label_position.value_or(default_label)):
            handle==2?shown.line_second:shown.line_first,shown.witness_first);
        const auto target=dimension_add(grip,dimension_add(dimension_scale(u,along),dimension_scale(v,outward)));
        const double target_radius=std::sqrt(dimension_dot(target,target));
        if(target_radius<1e-9)return initial;
        double next=std::max(.1,target_radius);
        if(initial.envelope_offset&&bounds.valid){
            double support=0;
            for(auto corner:bounds.corners()){
                auto p=dimension_sub(corner,shown.witness_first);
                p=dimension_sub(p,dimension_scale(shown.plane_normal,dimension_dot(p,shown.plane_normal)));
                support=std::max(support,std::sqrt(dimension_dot(p,p)));
            }
            initial.envelope_offset=std::max(0.,next-support-initial.line_offset);
            next=support+*initial.envelope_offset+initial.line_offset;
        }else initial.line_offset+=next-radius;
        const double ratio=next/radius;
        auto base=dimension_scale(dimension_sub(label,dimension_add(dimension_scale(u,initial.text_along),dimension_scale(v,initial.text_outward))),ratio);
        if(initial.envelope_offset&&bounds.valid){
            // Envelope placement rebuilds its automatic label with a fixed
            // model-space gap before applying line_offset and text offsets.
            const double raw_radius=next-initial.line_offset;
            if(raw_radius>1e-9){
                const double theta=shown.sweep_degrees*std::numbers::pi/360.;
                base=dimension_scale(dimension_add(dimension_scale(u,std::cos(theta)),dimension_scale(v,std::sin(theta))),
                    (raw_radius+2)*next/raw_radius);
            }
        }
        const auto wanted=handle==0?dimension_scale(dimension_unit(target),next):dimension_scale(label,ratio);
        const auto offset=dimension_sub(wanted,base);
        initial.text_along=dimension_dot(offset,u);initial.text_outward=dimension_dot(offset,v);
        return initial;
    }
    if (handle == 0) {
        auto moved = dragged_dimension_layout(shown, bounds, initial, 1, 0, outward);
        moved.text_along += along;
        return moved;
    }
    if (!initial.envelope_offset || !bounds.valid) {
        initial.line_offset += outward;
        return initial;
    }
    const bool angular = shown.kind == ViewerDimensionKind::Angular;
    const auto direction = dimension_measurement_direction(shown);
    const auto normal = dimension_unit(shown.plane_normal),
               side = dimension_unit(dimension_cross(normal, direction));
    double support = angular ? 0 : -std::numeric_limits<double>::infinity();
    for (auto corner : bounds.corners()) {
        if (angular) {
            auto r = dimension_sub(corner, shown.witness_first);
            r = dimension_sub(r, dimension_scale(normal, dimension_dot(r, normal)));
            support = std::max(support, std::sqrt(dimension_dot(r, r)));
        } else
            support = std::max(support, dimension_dot(corner, side));
    }
    double requested = dimension_dot(shown.line_first, side) + outward;
    if (angular) {
        auto r =
            dimension_sub(handle == 2 ? shown.line_second : shown.line_first, shown.witness_first);
        requested =
            std::hypot(dimension_dot(r, direction) + along, dimension_dot(r, side) + outward);
    }
    initial.envelope_offset = std::max(0., requested - support);
    return initial;
}
inline const DimensionLayout *
find_dimension_layout(const std::vector<DimensionLayoutEntry> &entries,
                      const EdgeReference &reference) {
    for (const auto &entry : entries)
        if (entry.owner_id == reference.owner_id && entry.semantic_key == reference.semantic_key)
            return &entry.layout;
    return nullptr;
}
inline void store_dimension_layout(std::vector<DimensionLayoutEntry> &entries,
                                   const EdgeReference &reference, DimensionLayout layout) {
    validate_dimension_layout(layout);
    for (auto &entry : entries)
        if (entry.owner_id == reference.owner_id && entry.semantic_key == reference.semantic_key) {
            entry.layout = layout;
            return;
        }
    entries.push_back({reference.owner_id, reference.semantic_key, layout});
}
} // namespace zima::kernel
