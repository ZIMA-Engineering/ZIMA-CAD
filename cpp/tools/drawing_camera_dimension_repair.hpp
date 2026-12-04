#pragma once

#include <zima/drawing/measurement_dimension.hpp>
#include <zima/document/dimension_layout_json.hpp>
#include <nlohmann/json.hpp>
#include <array>
#include <cmath>
#include <stdexcept>

// Explicit factory authoring only. No document loader or runtime migration
// consumes this code. Transport presentation in the repaired paper basis while
// keeping the same native measurement and attachment branch.
namespace factory_camera_repair {
using namespace zima;
struct PaperMap {
    std::array<double,4> matrix;
    double determinant;
    PaperMap(const drawing::DrawingView& old,const drawing::DrawingView& current) {
        const auto dot=kernel::dimension_dot;
        matrix={dot(current.camera.horizontal,old.camera.horizontal),dot(current.camera.horizontal,old.camera.vertical),
            dot(current.camera.vertical,old.camera.horizontal),dot(current.camera.vertical,old.camera.vertical)};
        determinant=matrix[0]*matrix[3]-matrix[1]*matrix[2];
        if(std::abs(std::abs(determinant)-1)>1e-8||old.scale!=current.scale)
            throw std::runtime_error("Factory dimension camera repair changed its projection plane or scale");
    }
    kernel::Vec3 operator()(kernel::Vec3 p)const {
        return {matrix[0]*p.x+matrix[1]*p.y,matrix[2]*p.x+matrix[3]*p.y,p.z};
    }
    kernel::ViewerDimension operator()(kernel::ViewerDimension p)const {
        p.witness_first=(*this)(p.witness_first);p.witness_second=(*this)(p.witness_second);
        p.line_first=(*this)(p.line_first);p.line_second=(*this)(p.line_second);
        if(p.label_position)p.label_position=(*this)(*p.label_position);
        if(p.measurement_direction)p.measurement_direction=(*this)(*p.measurement_direction);
        p.sweep_degrees*=determinant;return p;
    }
};
inline double distance(kernel::Vec3 a,kernel::Vec3 b) {
    return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
}
inline void verify_presentation(const kernel::ViewerDimension& expected,const kernel::ViewerDimension& actual,
        const std::string& id) {
    if(expected.kind!=actual.kind||std::abs(expected.value-actual.value)>1e-6||
        std::abs(expected.sweep_degrees-actual.sweep_degrees)>1e-6||
        expected.arrows_reversed!=actual.arrows_reversed||
        expected.radius_center_line_hidden!=actual.radius_center_line_hidden||
        expected.label_prefix!=actual.label_prefix||expected.unit_suffix!=actual.unit_suffix||
        expected.display_text_override!=actual.display_text_override||
        distance(expected.witness_first,actual.witness_first)>1e-6||distance(expected.witness_second,actual.witness_second)>1e-6||
        distance(expected.line_first,actual.line_first)>1e-6||distance(expected.line_second,actual.line_second)>1e-6||
        bool(expected.label_position)!=bool(actual.label_position)||
        (expected.label_position&&distance(*expected.label_position,*actual.label_position)>1e-6))
        throw std::runtime_error("Factory camera repair changed the dimension's physical supports or paper layout: "+id);
}
inline nlohmann::json transport_dimension(const drawing::DrawingView& old_view,const drawing::DrawingView& new_view,
        const drawing::DrawingDimension& old,drawing::DrawingDimension& current) {
    const PaperMap map(old_view,new_view);
    const auto original=drawing::evaluate_drawing_dimension(old_view,old);
    nlohmann::json evidence{{"id",old.id},{"matrix",map.matrix},
        {"before",nlohmann::json::parse(drawing::serialize_drawing_dimensions({old})).front()},
        {"before_presentations",nlohmann::json::array()},{"expected_presentations",nlohmann::json::array()}};
    if(original.state!=drawing::MeasurementState::Resolved) {
        // A broken definition retains its explicit last presentation; no new
        // measurement is inferred while repairing the view's camera.
        for(auto& segment:current.segments)if(segment.last_presentation)segment.last_presentation=map(*segment.last_presentation);
    } else {
        if(original.normalized_radius_layout)current.segments.front().layout=*original.normalized_radius_layout;
        if(current.direction==drawing::DimensionDirection::Horizontal||current.direction==drawing::DimensionDirection::Vertical) {
            const auto mapped=map(current.direction==drawing::DimensionDirection::Horizontal?kernel::Vec3{1,0,0}:kernel::Vec3{0,1,0});
            if(std::abs(mapped.x)>1-1e-8)current.direction=drawing::DimensionDirection::Horizontal;
            else if(std::abs(mapped.y)>1-1e-8)current.direction=drawing::DimensionDirection::Vertical;
            else throw std::runtime_error("Factory camera repair requires a non-axis-aligned dimension direction");
        }
        if(current.chain_direction) {
            const auto p=map(kernel::Vec3{current.chain_direction->x,current.chain_direction->y,0});
            current.chain_direction=drawing::Point2{p.x,p.y};
        }
        for(auto& segment:current.segments) {
            if(segment.layout.plane_quarter_turns)throw std::runtime_error("Review rotated factory dimension planes separately");
            segment.layout.radius_rotation_degrees*=map.determinant;
            for(auto& edit:segment.witness_edits)edit.offset*=map.determinant;
        }
        const auto evaluate=[&](const auto& dimension) {
            auto result=drawing::evaluate_drawing_dimension(new_view,dimension);
            if(result.state!=original.state||result.presentations.size()!=original.presentations.size())
                throw std::runtime_error("Factory camera repair lost a dimension during layout transport: "+old.id);
            return result;
        };
        // The layout fields are affine offsets. Probe their actual public
        // evaluator, solve those offsets, then independently compare every
        // witness, dimension line, label, value and angular branch with R*p.
        for(std::size_t i=0;i<original.presentations.size();++i) {
            const auto wanted=map(original.presentations[i]);
            evidence["before_presentations"].push_back(document::dimension_geometry_json(original.presentations[i]));
            evidence["expected_presentations"].push_back(document::dimension_geometry_json(wanted));
            auto shown=evaluate(current).presentations[i];
            if(distance(wanted.line_first,shown.line_first)>1e-8) {
                auto probe=current;
                if(current.kind==drawing::DrawingDimensionKind::Chain)for(auto& segment:probe.segments)segment.layout.line_offset+=1;
                else probe.segments[i].layout.line_offset+=1;
                const auto shifted=evaluate(probe).presentations[i];
                const auto delta=kernel::dimension_sub(wanted.line_first,shown.line_first);
                const auto axis=kernel::dimension_sub(shifted.line_first,shown.line_first);
                const auto squared=kernel::dimension_dot(axis,axis);
                if(squared<1e-16)throw std::runtime_error("Factory dimension line cannot be transported: "+old.id);
                const auto offset=kernel::dimension_dot(delta,axis)/squared;
                if(current.kind==drawing::DrawingDimensionKind::Chain)for(auto& segment:current.segments)segment.layout.line_offset+=offset;
                else current.segments[i].layout.line_offset+=offset;
            }
            shown=evaluate(current).presentations[i];
            if(wanted.label_position&&shown.label_position) {
                auto along=current,outward=current;
                along.segments[i].layout.text_along+=1;outward.segments[i].layout.text_outward+=1;
                const auto a=kernel::dimension_sub(*evaluate(along).presentations[i].label_position,*shown.label_position);
                const auto b=kernel::dimension_sub(*evaluate(outward).presentations[i].label_position,*shown.label_position);
                const auto delta=kernel::dimension_sub(*wanted.label_position,*shown.label_position);
                const auto aa=kernel::dimension_dot(a,a),ab=kernel::dimension_dot(a,b),bb=kernel::dimension_dot(b,b);
                const auto da=kernel::dimension_dot(delta,a),db=kernel::dimension_dot(delta,b),det=aa*bb-ab*ab;
                if(det>1e-16) {
                    current.segments[i].layout.text_along+=(da*bb-db*ab)/det;
                    current.segments[i].layout.text_outward+=(db*aa-da*ab)/det;
                }else if(bb>1e-16)current.segments[i].layout.text_outward+=db/bb;
                else if(aa>1e-16)current.segments[i].layout.text_along+=da/aa;
            }
            verify_presentation(wanted,evaluate(current).presentations[i],old.id);
        }
        drawing::refresh_drawing_dimension(new_view,current);
        const auto final=evaluate(current);
        for(std::size_t i=0;i<original.presentations.size();++i)
            verify_presentation(map(original.presentations[i]),final.presentations[i],old.id);
    }
    evidence["after"]=nlohmann::json::parse(drawing::serialize_drawing_dimensions({current})).front();
    return evidence;
}
}
