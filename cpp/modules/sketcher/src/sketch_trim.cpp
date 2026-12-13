#include <zima/sketcher/sketch_trim.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/kernel/stable_id.hpp>
#include "exact_spline_coincidence.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace zima::sketcher {
namespace {

using Point2 = std::array<double, 2>;

enum class SampledKind {
    Segment, Circle, Arc, Ellipse, EllipticalArc, BSpline, Auxiliary
};

struct SampledCurve {
    std::string geometry_id;
    SampledKind kind{SampledKind::Auxiliary};
    std::vector<Point2> points;
    std::vector<double> parameters;
    bool closed{};
    bool trimmable{};
    bool creates_trim_points{true};
    std::optional<zima::kernel::BSplineGeometry> exact_reference;
};

Point2 exact_geometry_point(
    const Sketch& sketch, const SampledCurve& sampled,
    double parameter);

Point2 local_point(const Sketch& sketch, const zima::kernel::Vec3& point) {
    return sketch.local_point(point);
}

std::vector<SampledCurve> sample_curves(const Sketch& sketch) {
    const auto is_imported = [&](const std::string& geometry_id) {
        return std::any_of(sketch.import_blocks.begin(), sketch.import_blocks.end(),
            [&](const auto& block) {
                return !block.source_path.starts_with("external-reference:") && std::find(block.geometry_ids.begin(), block.geometry_ids.end(),
                                 geometry_id) != block.geometry_ids.end();
            });
    };
    double model_extent = 20.0;
    for (const auto& point : sketch.points) {
        model_extent = std::max(
            model_extent, 20.0 * std::max(std::abs(point.x), std::abs(point.y)));
    }
    std::vector<SampledCurve> result;
    result.reserve(sketch.segments.size() + sketch.circles.size() +
        sketch.arcs.size() + sketch.ellipses.size() +
        sketch.elliptical_arcs.size() + sketch.bsplines.size());
    for (const auto& segment : sketch.segments) {
        const auto* first = sketch.find_point(segment.first_point_id);
        const auto* second = sketch.find_point(segment.second_point_id);
        Point2 start{first->x, first->y};
        Point2 end{second->x, second->y};
        if (segment.construction) {
            const double dx = end[0] - start[0];
            const double dy = end[1] - start[1];
            const double length = std::hypot(dx, dy);
            const Point2 middle{
                (start[0] + end[0]) * 0.5, (start[1] + end[1]) * 0.5};
            start = {middle[0] - dx * model_extent / length,
                     middle[1] - dy * model_extent / length};
            end = {middle[0] + dx * model_extent / length,
                   middle[1] + dy * model_extent / length};
        }
        result.push_back({segment.id, SampledKind::Segment,
            {start, end}, {0.0, 1.0}, false,
            !segment.construction && !is_imported(segment.id), true});
    }
    constexpr std::size_t circle_samples = 128;
    for (const auto& circle : sketch.circles) {
        const auto* center = sketch.find_point(circle.center_point_id);
        SampledCurve curve{circle.id, SampledKind::Circle};
        curve.closed = true;
        curve.trimmable = !circle.construction && !is_imported(circle.id);
        curve.points.reserve(circle_samples + 1);
        curve.parameters.reserve(circle_samples + 1);
        for (std::size_t index = 0; index <= circle_samples; ++index) {
            const double parameter = static_cast<double>(index) / circle_samples;
            const double angle = 2.0 * 3.14159265358979323846 * parameter;
            curve.points.push_back({
                center->x + circle.radius * std::cos(angle),
                center->y + circle.radius * std::sin(angle)});
            curve.parameters.push_back(parameter);
        }
        result.push_back(std::move(curve));
    }
    for (const auto& arc : sketch.arcs) {
        SampledCurve curve{arc.id, SampledKind::Arc};
        curve.trimmable = !arc.construction && !is_imported(arc.id);
        const double sweep = arc.end_angle - arc.start_angle;
        const auto samples = std::max<std::size_t>(8,
            static_cast<std::size_t>(std::ceil(
                128.0 * sweep / (2.0 * 3.14159265358979323846))));
        const auto* center = sketch.find_point(arc.center_point_id);
        curve.points.reserve(samples + 1);
        curve.parameters.reserve(samples + 1);
        for (std::size_t index = 0; index <= samples; ++index) {
            const double parameter = static_cast<double>(index) / samples;
            const double angle = arc.start_angle + sweep * parameter;
            curve.points.push_back({
                center->x + arc.radius * std::cos(angle),
                center->y + arc.radius * std::sin(angle)});
            curve.parameters.push_back(parameter);
        }
        result.push_back(std::move(curve));
    }
    for (const auto& ellipse : sketch.ellipses) {
        const auto* center = sketch.find_point(ellipse.center_point_id);
        const double orientation = ellipse.reversed ? -1.0 : 1.0;
        SampledCurve curve{ellipse.id, SampledKind::Ellipse};
        curve.closed = true;
        curve.trimmable = !ellipse.construction && !is_imported(ellipse.id);
        constexpr std::size_t samples = 192;
        curve.points.reserve(samples + 1);
        curve.parameters.reserve(samples + 1);
        for (std::size_t index = 0; index <= samples; ++index) {
            const double parameter = static_cast<double>(index) / samples;
            const double angle = 2.0 * 3.14159265358979323846 * parameter;
            const double local_x = ellipse.major_radius * std::cos(angle);
            const double local_y = ellipse.minor_radius * std::sin(angle);
            curve.points.push_back({
                center->x + local_x * std::cos(ellipse.rotation) -
                    orientation * local_y * std::sin(ellipse.rotation),
                center->y + local_x * std::sin(ellipse.rotation) +
                    orientation * local_y * std::cos(ellipse.rotation)});
            curve.parameters.push_back(parameter);
        }
        result.push_back(std::move(curve));
    }
    for (const auto& arc : sketch.elliptical_arcs) {
        const auto* center = sketch.find_point(arc.center_point_id);
        const double orientation = arc.reversed ? -1.0 : 1.0;
        SampledCurve curve{arc.id, SampledKind::EllipticalArc};
        curve.trimmable = !arc.construction && !is_imported(arc.id);
        const double sweep = arc.end_parameter - arc.start_parameter;
        const auto samples = std::max<std::size_t>(8,
            static_cast<std::size_t>(std::ceil(
                192.0 * sweep / (2.0 * 3.14159265358979323846))));
        curve.points.reserve(samples + 1);
        curve.parameters.reserve(samples + 1);
        for (std::size_t index = 0; index <= samples; ++index) {
            const double parameter = static_cast<double>(index) / samples;
            const double angle = arc.start_parameter + sweep * parameter;
            const double local_x = arc.major_radius * std::cos(angle);
            const double local_y = arc.minor_radius * std::sin(angle);
            curve.points.push_back({
                center->x + local_x * std::cos(arc.rotation) -
                    orientation * local_y * std::sin(arc.rotation),
                center->y + local_x * std::sin(arc.rotation) +
                    orientation * local_y * std::cos(arc.rotation)});
            curve.parameters.push_back(parameter);
        }
        result.push_back(std::move(curve));
    }
    const auto viewer = sketch.viewer_mesh();
    for (const auto& spline : sketch.bsplines) {
        const auto edge = std::find_if(viewer.edges.begin(), viewer.edges.end(),
            [&](const auto& value) {
                return value.reference.semantic_key == "bspline:" + spline.id;
            });
        if (edge == viewer.edges.end() || edge->points.size() < 2) continue;
        SampledCurve curve{spline.id, SampledKind::BSpline};
        curve.closed = spline.closed || (!spline.knots.empty() && std::hypot(edge->points.front().x-edge->points.back().x,edge->points.front().y-edge->points.back().y)<1e-10 && std::abs(edge->points.front().z-edge->points.back().z)<1e-10);
        // Exact associative spline trimming is implemented separately from sampled reconstruction.
        curve.trimmable = !spline.construction && !is_imported(spline.id);
        curve.points.reserve(edge->points.size());
        curve.parameters.reserve(edge->points.size());
        for (std::size_t index = 0; index < edge->points.size(); ++index) {
            curve.points.push_back(local_point(sketch, edge->points[index]));
            curve.parameters.push_back(static_cast<double>(index) /
                static_cast<double>(edge->points.size() - 1));
        }
        result.push_back(std::move(curve));
    }
    for(auto& curve:result)if(curve.kind!=SampledKind::BSpline &&
        (sketch.find_offset(curve.geometry_id) || std::ranges::any_of(sketch.offsets,[&](const auto& c){return c.source_id==curve.geometry_id;}) ||
         std::ranges::any_of(sketch.import_blocks,[&](const auto& b){return b.source_path.starts_with("external-reference:")&&std::ranges::find(b.geometry_ids,curve.geometry_id)!=b.geometry_ids.end();}))) {
        const auto exact=sketch_curve_geometry(sketch,curve.geometry_id);curve.kind=SampledKind::BSpline;curve.points.clear();curve.parameters.clear();
        for(unsigned i=0;i<=256;++i){const double t=i/256.;const auto p=kernel::bspline_value(exact,t);curve.points.push_back({p.x,p.y});curve.parameters.push_back(t);}
    }
    // References are read-only cutters, never editable trim pieces. Use their
    // exact curve for intersection refinement rather than display chords.
    for(const auto& curve:result)for(const auto& point:curve.points)
        model_extent=std::max(model_extent,2*std::max(std::abs(point[0]),std::abs(point[1])));
    for(const auto& reference:sketch.external_references) {
        if(reference.broken)continue;
        const auto line=external_reference_line(reference);
        const auto circle=external_reference_circle(reference);
        if(!line&&!circle)continue;
        SampledCurve curve{reference.id,SampledKind::Auxiliary};
        if(line&&reference.infinite) {
            const auto& [origin,direction]=*line;
            const double length=std::hypot(direction[0],direction[1]);
            const double extent=model_extent+2*std::hypot(origin[0],origin[1]);
            curve.points={{origin[0]-extent*direction[0]/length,origin[1]-extent*direction[1]/length},
                          {origin[0]+extent*direction[0]/length,origin[1]+extent*direction[1]/length}};
            curve.parameters={0.,1.};
        } else if(reference.exact_spline) {
            curve.exact_reference=reference.exact_spline;
            for(unsigned i=0;i<=128;++i) {
                const double t=i/128.;const auto p=kernel::bspline_value(*curve.exact_reference,t);
                curve.points.push_back({p.x,p.y});curve.parameters.push_back(t);
            }
            curve.closed=std::hypot(curve.points.front()[0]-curve.points.back()[0],
                curve.points.front()[1]-curve.points.back()[1])<1e-10*std::max(1.,circle?(*circle)[2]:1.);
        } else if(line) {
            const auto& points=reference.cached_points.empty()?reference.cached_paths.front():reference.cached_points;
            curve.points={points.front(),points.back()};curve.parameters={0.,1.};
        } else continue;
        result.push_back(std::move(curve));
    }
    return result;
}

std::optional<std::array<double, 2>> segment_intersection(
    const Point2& a, const Point2& b, const Point2& c, const Point2& d) {
    const Point2 ab{b[0] - a[0], b[1] - a[1]};
    const Point2 cd{d[0] - c[0], d[1] - c[1]};
    const double denominator = ab[0] * cd[1] - ab[1] * cd[0];
    if (std::abs(denominator) <= 1.0e-12) return std::nullopt;
    const Point2 offset{c[0] - a[0], c[1] - a[1]};
    const double first =
        (offset[0] * cd[1] - offset[1] * cd[0]) / denominator;
    const double second =
        (offset[0] * ab[1] - offset[1] * ab[0]) / denominator;
    if (first < -1.0e-9 || first > 1.0 + 1.0e-9 ||
        second < -1.0e-9 || second > 1.0 + 1.0e-9) return std::nullopt;
    return std::array{
        std::clamp(first, 0.0, 1.0), std::clamp(second, 0.0, 1.0)};
}

std::vector<std::array<double, 2>> curve_intersections(
    const Sketch& sketch, const SampledCurve& first,
    const SampledCurve& second) {
    std::vector<std::array<double, 2>> result;
    // Coincidence is a support, not hundreds of crossings between two
    // differently sampled copies of the same circle.
    if(sketch.coincident_circular_support(first.geometry_id,second.geometry_id)||
        detail::coincident_exact_spline_support(sketch,first.geometry_id,second.geometry_id))return result;
    const auto parameter_distance=[](double a,double b,bool closed) {
        const double direct=std::abs(a-b);
        return closed?std::min(direct,std::abs(1.-direct)):direct;
    };
    const auto append_unique=[&](double first_parameter,double second_parameter) {
        if(std::none_of(result.begin(),result.end(),[&](const auto& old) {
            return parameter_distance(old[0],first_parameter,first.closed)<1.e-5&&
                parameter_distance(old[1],second_parameter,second.closed)<1.e-5;
        }))result.push_back({first_parameter,second_parameter});
    };
    const auto circular_parameter=[&](const SampledCurve& curve,
            const Point2& point)->std::optional<double> {
        constexpr double turn=2.*3.14159265358979323846;
        if(curve.kind==SampledKind::Circle) {
            const auto value=std::ranges::find(
                sketch.circles,curve.geometry_id,&SketchCircle::id);
            if(value==sketch.circles.end())return std::nullopt;
            const auto* center=sketch.find_point(value->center_point_id);
            double angle=std::atan2(point[1]-center->y,point[0]-center->x);
            if(angle<0)angle+=turn;
            const double parameter=angle/turn;
            return parameter>=1.?0.:parameter;
        }
        if(curve.kind==SampledKind::Arc) {
            const auto value=std::ranges::find(
                sketch.arcs,curve.geometry_id,&SketchArc::id);
            if(value==sketch.arcs.end())return std::nullopt;
            const auto* center=sketch.find_point(value->center_point_id);
            double angle=std::atan2(point[1]-center->y,point[0]-center->x);
            while(angle<value->start_angle-1.e-10)angle+=turn;
            while(angle>value->end_angle&&angle-turn>=value->start_angle)
                angle-=turn;
            const double sweep=value->end_angle-value->start_angle;
            if(sweep<=1.e-12||angle<value->start_angle-1.e-10||
                    angle>value->end_angle+1.e-10)return std::nullopt;
            return std::clamp((angle-value->start_angle)/sweep,0.,1.);
        }
        return std::nullopt;
    };
    const auto native_round=[](const SampledCurve& curve) {
        return curve.kind==SampledKind::Circle||curve.kind==SampledKind::Arc;
    };
    if(native_round(first)&&native_round(second)) {
        // After the first trim the remaining arc can end exactly on the
        // other circle, outside its inscribed chords. Intersect the actual
        // supports and then clip both roots to the surviving arc domains.
        const auto support=[&](const SampledCurve& curve) {
            const auto geometry=[&](const auto& value) {
                const auto* center=sketch.find_point(value.center_point_id);
                return std::array<double,3>{center->x,center->y,value.radius};
            };
            if(curve.kind==SampledKind::Circle)
                return geometry(*std::ranges::find(sketch.circles,curve.geometry_id,&SketchCircle::id));
            return geometry(*std::ranges::find(sketch.arcs,curve.geometry_id,&SketchArc::id));
        };
        const auto [x,y,r]=support(first);
        const auto [u,v,s]=support(second);
        const double d=std::hypot(u-x,v-y);
        const double sum=r+s,difference=std::abs(r-s);
        if(d==0.||d>sum||d<difference)return result;
        const double dx=(u-x)/d,dy=(v-y)/d;
        const double along=.5*(d+(r-s)*sum/d);
        // Factored chord height avoids subtracting nearly equal squares.
        const double height=.5*std::sqrt((sum-d)*(sum+d)*(d-difference)*(d+difference))/d;
        for(double h:{height,-height}) {
            const Point2 point{x+along*dx-h*dy,y+along*dy+h*dx};
            const auto a=circular_parameter(first,point);
            const auto b=circular_parameter(second,point);
            if(a&&b)result.push_back({*a,*b});
            if(height==0.)break;
        }
        return result;
    }
    const auto append_exact_segment_circular=[&](const SampledCurve& segment,
            const SampledCurve& circular,bool segment_is_first) {
        if(segment.kind!=SampledKind::Segment||
                (circular.kind!=SampledKind::Circle&&
                 circular.kind!=SampledKind::Arc))return;
        const Point2 direction{segment.points.back()[0]-segment.points.front()[0],
            segment.points.back()[1]-segment.points.front()[1]};
        const double squared=direction[0]*direction[0]+direction[1]*direction[1];
        if(squared<=1.e-24)return;
        // A sampled circle chord lies inside its exact support, so it can miss
        // a tangent segment completely.  Use the native analytic query for
        // segment/circle and segment/arc contacts; mirrored endpoint contacts
        // are real trim boundaries even without a copied C constraint.
        for(const auto& point:sketch.curve_line_intersections(
                circular.geometry_id,segment.points.front(),direction,false)) {
            const double raw_line_parameter=
                ((point[0]-segment.points.front()[0])*direction[0]+
                 (point[1]-segment.points.front()[1])*direction[1])/squared;
            // The Sketch solver validates linear equations at 1e-8 mm.  A C
            // endpoint can therefore finish infinitesimally beyond 0/1 after
            // a radius edit even though its persisted equation is satisfied.
            // Query the infinite analytical line and apply that same absolute
            // endpoint residual locally; the global intersection tolerance and
            // display sampling remain unchanged.
            const double parameter_tolerance=1.e-8/std::sqrt(squared);
            if(raw_line_parameter < -parameter_tolerance ||
               raw_line_parameter > 1.+parameter_tolerance)continue;
            const double line_parameter=std::clamp(raw_line_parameter,0.,1.);
            const auto curve_parameter=circular_parameter(circular,point);
            if(!curve_parameter)continue;
            if(segment_is_first)append_unique(line_parameter,*curve_parameter);
            else append_unique(*curve_parameter,line_parameter);
        }
    };
    append_exact_segment_circular(first,second,true);
    append_exact_segment_circular(second,first,false);
    for (std::size_t first_index = 0;
         first_index + 1 < first.points.size(); ++first_index) {
        for (std::size_t second_index = 0;
             second_index + 1 < second.points.size(); ++second_index) {
            const auto hit = segment_intersection(
                first.points[first_index], first.points[first_index + 1],
                second.points[second_index], second.points[second_index + 1]);
            if (!hit) continue;
            double first_parameter = first.parameters[first_index] + (*hit)[0] *
                (first.parameters[first_index + 1] - first.parameters[first_index]);
            double second_parameter = second.parameters[second_index] + (*hit)[1] *
                (second.parameters[second_index + 1] - second.parameters[second_index]);
            const auto normalize_parameter = [](double value, bool closed) {
                if (closed) {
                    value -= std::floor(value);
                    return value;
                }
                return std::clamp(value, 0.0, 1.0);
            };
            first_parameter = normalize_parameter(first_parameter, first.closed);
            second_parameter = normalize_parameter(second_parameter, second.closed);
            const auto derivative = [&](const SampledCurve& curve, double parameter) {
                constexpr double step = 1.0e-6;
                const double before_parameter = curve.closed
                    ? parameter - step : std::max(0.0, parameter - step);
                const double after_parameter = curve.closed
                    ? parameter + step : std::min(1.0, parameter + step);
                const auto before = exact_geometry_point(
                    sketch, curve, before_parameter);
                const auto after = exact_geometry_point(
                    sketch, curve, after_parameter);
                const double span = after_parameter - before_parameter;
                return Point2{
                    (after[0] - before[0]) / span,
                    (after[1] - before[1]) / span};
            };
            for (unsigned iteration = 0; iteration < 12; ++iteration) {
                const auto first_point = exact_geometry_point(
                    sketch, first, first_parameter);
                const auto second_point = exact_geometry_point(
                    sketch, second, second_parameter);
                const Point2 residual{
                    first_point[0] - second_point[0],
                    first_point[1] - second_point[1]};
                if (std::hypot(residual[0], residual[1]) <= 1.0e-10) break;
                const auto first_derivative = derivative(first, first_parameter);
                const auto second_derivative = derivative(second, second_parameter);
                const double a = first_derivative[0];
                const double b = -second_derivative[0];
                const double c = first_derivative[1];
                const double d = -second_derivative[1];
                const double determinant = a * d - b * c;
                if (std::abs(determinant) <= 1.0e-14) break;
                const double first_step = std::clamp(
                    ((-residual[0]) * d - b * (-residual[1])) / determinant,
                    -0.05, 0.05);
                const double second_step = std::clamp(
                    (a * (-residual[1]) - (-residual[0]) * c) / determinant,
                    -0.05, 0.05);
                first_parameter = normalize_parameter(
                    first_parameter + first_step, first.closed);
                second_parameter = normalize_parameter(
                    second_parameter + second_step, second.closed);
            }
            const auto refined_first = exact_geometry_point(
                sketch, first, first_parameter);
            const auto refined_second = exact_geometry_point(
                sketch, second, second_parameter);
            const double coordinate_scale = std::max({
                1.0, std::abs(refined_first[0]), std::abs(refined_first[1]),
                std::abs(refined_second[0]), std::abs(refined_second[1])});
            if (std::hypot(
                    refined_first[0] - refined_second[0],
                    refined_first[1] - refined_second[1]) >
                1.0e-8 * coordinate_scale) {
                continue;
            }
            append_unique(first_parameter,second_parameter);
        }
    }
    return result;
}

Point2 curve_point(const SampledCurve& curve, double parameter) {
    if (curve.closed && (parameter < 0.0 || parameter > 1.0)) {
        parameter -= std::floor(parameter);
    }
    parameter = std::clamp(parameter, 0.0, 1.0);
    const auto upper = std::upper_bound(
        curve.parameters.begin(), curve.parameters.end(), parameter);
    const std::size_t second = upper == curve.parameters.end()
        ? curve.parameters.size() - 1
        : static_cast<std::size_t>(upper - curve.parameters.begin());
    const std::size_t first = second == 0 ? 0 : second - 1;
    if (first == second) return curve.points[first];
    const double denominator = curve.parameters[second] - curve.parameters[first];
    const double fraction = denominator <= 1.0e-15 ? 0.0
        : (parameter - curve.parameters[first]) / denominator;
    return {
        curve.points[first][0] + fraction *
            (curve.points[second][0] - curve.points[first][0]),
        curve.points[first][1] + fraction *
            (curve.points[second][1] - curve.points[first][1])};
}

std::vector<Point2> sample_interval(
    const SampledCurve& curve, double start, double end,
    std::size_t minimum_points = 3) {
    const double span = end - start;
    const auto segments = std::max<std::size_t>(minimum_points - 1,
        static_cast<std::size_t>(std::ceil(
            span * static_cast<double>(curve.points.size() - 1))));
    std::vector<Point2> result;
    result.reserve(segments + 1);
    for (std::size_t index = 0; index <= segments; ++index) {
        result.push_back(curve_point(
            curve, start + span * static_cast<double>(index) / segments));
    }
    return result;
}

double point_segment_distance(
    const Point2& point, const Point2& first, const Point2& second) {
    const double dx = second[0] - first[0];
    const double dy = second[1] - first[1];
    const double denominator = dx * dx + dy * dy;
    const double factor = denominator <= 1.0e-20 ? 0.0 : std::clamp(
        ((point[0] - first[0]) * dx + (point[1] - first[1]) * dy) /
            denominator,
        0.0, 1.0);
    return std::hypot(
        point[0] - first[0] - factor * dx,
        point[1] - first[1] - factor * dy);
}

double nearest_curve_parameter(
    const SampledCurve& curve, const Point2& point) {
    double best_distance = std::numeric_limits<double>::infinity();
    double best_parameter{};
    for (std::size_t index = 1; index < curve.points.size(); ++index) {
        const auto& first = curve.points[index - 1];
        const auto& second = curve.points[index];
        const double dx = second[0] - first[0];
        const double dy = second[1] - first[1];
        const double denominator = dx * dx + dy * dy;
        const double factor = denominator <= 1.0e-20 ? 0.0 : std::clamp(
            ((point[0] - first[0]) * dx +
             (point[1] - first[1]) * dy) / denominator,
            0.0, 1.0);
        const Point2 closest{
            first[0] + factor * dx, first[1] + factor * dy};
        const double distance = std::hypot(
            point[0] - closest[0], point[1] - closest[1]);
        if (distance < best_distance) {
            best_distance = distance;
            best_parameter = curve.parameters[index - 1] + factor *
                (curve.parameters[index] - curve.parameters[index - 1]);
        }
    }
    return best_parameter;
}

struct PersistedCurveContact {
    std::string geometry_id;
    std::string point_id;
    double parameter{};
};

std::optional<std::string> keypoint_curve_id(const SketchConstraint& constraint) {
    constexpr std::string_view prefix{"sketch_keypoint:"};
    if (constraint.kind != ConstraintKind::PointReference ||
        !constraint.second_point_id.starts_with(prefix)) return std::nullopt;
    const auto first = constraint.second_point_id.find(':', prefix.size());
    const auto last = constraint.second_point_id.rfind(':');
    if (first == std::string::npos || first == last) return std::nullopt;
    return constraint.second_point_id.substr(first + 1, last - first - 1);
}

double persisted_contact_parameter(
    const Sketch& sketch, const SampledCurve& curve, const SketchPoint& point) {
    constexpr double turn = 2.0 * 3.14159265358979323846;
    if (curve.kind == SampledKind::Circle) {
        const auto circle = std::find_if(sketch.circles.begin(), sketch.circles.end(),
            [&](const auto& value) { return value.id == curve.geometry_id; });
        const auto* center = sketch.find_point(circle->center_point_id);
        double angle = std::atan2(point.y - center->y, point.x - center->x);
        if (angle < 0.0) angle += turn;
        return angle / turn;
    }
    if (curve.kind == SampledKind::Arc) {
        const auto arc = std::find_if(sketch.arcs.begin(), sketch.arcs.end(),
            [&](const auto& value) { return value.id == curve.geometry_id; });
        const auto* center = sketch.find_point(arc->center_point_id);
        double angle = std::atan2(point.y - center->y, point.x - center->x);
        while (angle < arc->start_angle) angle += turn;
        while (angle > arc->end_angle && angle - turn >= arc->start_angle) {
            angle -= turn;
        }
        const double sweep = arc->end_angle - arc->start_angle;
        if (sweep > 1.0e-12) {
            return std::clamp((angle - arc->start_angle) / sweep, 0.0, 1.0);
        }
    }
    const double sampled=nearest_curve_parameter(curve, {point.x, point.y});
    if(curve.kind!=SampledKind::BSpline)return sampled;
    // The display polyline only selects a neighbourhood. A persisted contact
    // must be located on the exact rational support, especially at tangency.
    const auto exact=sketch_curve_geometry(sketch,curve.geometry_id);
    const auto error=[&](double t) {
        const auto p=kernel::bspline_value(exact,t);
        return std::hypot(p.x-point.x,p.y-point.y);
    };
    const double span=2./std::max<std::size_t>(1,curve.points.size()-1);
    double low=std::max(0.,sampled-span),high=std::min(1.,sampled+span);
    for(unsigned i=0;i<70;++i) {
        const double a=low+(high-low)/3,b=high-(high-low)/3;
        if(error(a)<error(b))high=b;else low=a;
    }
    double best=(low+high)/2;
    for(const double endpoint:{0.,1.})if(error(endpoint)<error(best))best=endpoint;
    return best;
}

std::vector<PersistedCurveContact> persisted_curve_contacts(
    const Sketch& sketch, const std::vector<SampledCurve>& curves) {
    std::vector<PersistedCurveContact> result;
    for (const auto& constraint : sketch.constraints) {
        const auto keypoint_owner = keypoint_curve_id(constraint);
        if (constraint.suppressed ||
            (constraint.kind != ConstraintKind::PointOnLine &&
             constraint.kind != ConstraintKind::PointOnCircle && !keypoint_owner)) {
            continue;
        }
        const auto* point = sketch.find_point(constraint.first_point_id);
        if(point==nullptr)continue;
        const auto owner=keypoint_owner.value_or(constraint.geometry_id);
        for(const auto& curve:curves) {
            const bool direct=curve.geometry_id==owner;
            const bool projected=!direct && std::ranges::any_of(sketch.import_blocks,[&](const auto& block) {
                return block.source_path=="external-reference:"+owner &&
                    std::ranges::find(block.geometry_ids,curve.geometry_id)!=block.geometry_ids.end();
            });
            // A native circle/arc can retain the same support as a reference
            // through center K and equal radius, without being an imported
            // profile. Its persisted contacts also delimit the editable copy.
            // Keep the original point and reference owners; coincidence here
            // only supplies trim boundaries, never a new dependency or C.
            const bool coincident=!direct && !projected && curve.trimmable &&
                sketch.coincident_circular_support(owner,curve.geometry_id);
            if(!direct && !projected && !coincident)continue;
            // Persisted C contacts are exact ZIMA topology. In particular, a
            // common tangent supplies the exact circle contact used by both C and
            // T. Deriving an Arc boundary from the sampled display polyline moves
            // it slightly past that contact; the resulting closed two-circle/two-
            // tangent loop is inconsistent and the global solver then rejects
            // dragging even unrelated points.
            const double parameter = persisted_contact_parameter(
                sketch, curve, *point);
            if(projected || coincident) {
                const auto p=exact_geometry_point(sketch,curve,parameter);
                if(std::hypot(p[0]-point->x,p[1]-point->y)>1e-8)continue;
            }
            if (std::none_of(result.begin(), result.end(), [&](const auto& old) {
                    return old.geometry_id == curve.geometry_id &&
                        old.point_id == point->id;
                })) {
                result.push_back({curve.geometry_id, point->id, parameter});
            }
        }
    }
    return result;
}

Point2 exact_geometry_point(
    const Sketch& sketch, const SampledCurve& sampled,
    double parameter) {
    if (sampled.closed && (parameter < 0.0 || parameter > 1.0)) {
        parameter -= std::floor(parameter);
    }
    parameter = std::clamp(parameter, 0.0, 1.0);
    if(sampled.exact_reference) {
        const auto p=kernel::bspline_value(*sampled.exact_reference,parameter);
        return {p.x,p.y};
    }
    if (sampled.kind == SampledKind::Segment) {
        return curve_point(sampled, parameter);
    }
    if (sampled.kind == SampledKind::Circle) {
        const auto circle = std::find_if(
            sketch.circles.begin(), sketch.circles.end(),
            [&](const auto& value) { return value.id == sampled.geometry_id; });
        const auto* center = sketch.find_point(circle->center_point_id);
        const double angle = 2.0 * 3.14159265358979323846 * parameter;
        return {center->x + circle->radius * std::cos(angle),
                center->y + circle->radius * std::sin(angle)};
    }
    if (sampled.kind == SampledKind::Arc) {
        const auto arc = std::find_if(
            sketch.arcs.begin(), sketch.arcs.end(),
            [&](const auto& value) { return value.id == sampled.geometry_id; });
        const auto* center = sketch.find_point(arc->center_point_id);
        const double angle = arc->start_angle +
            parameter * (arc->end_angle - arc->start_angle);
        return {center->x + arc->radius * std::cos(angle),
                center->y + arc->radius * std::sin(angle)};
    }
    if (sampled.kind == SampledKind::Ellipse) {
        const auto ellipse = std::find_if(
            sketch.ellipses.begin(), sketch.ellipses.end(),
            [&](const auto& value) { return value.id == sampled.geometry_id; });
        const auto* center = sketch.find_point(ellipse->center_point_id);
        const double angle = 2.0 * 3.14159265358979323846 * parameter;
        const double orientation = ellipse->reversed ? -1.0 : 1.0;
        const double local_x = ellipse->major_radius * std::cos(angle);
        const double local_y = ellipse->minor_radius * std::sin(angle);
        return {
            center->x + local_x * std::cos(ellipse->rotation) -
                orientation * local_y * std::sin(ellipse->rotation),
            center->y + local_x * std::sin(ellipse->rotation) +
                orientation * local_y * std::cos(ellipse->rotation)};
    }
    if (sampled.kind == SampledKind::EllipticalArc) {
        const auto arc = std::find_if(
            sketch.elliptical_arcs.begin(), sketch.elliptical_arcs.end(),
            [&](const auto& value) { return value.id == sampled.geometry_id; });
        const auto* center = sketch.find_point(arc->center_point_id);
        const double angle = arc->start_parameter +
            parameter * (arc->end_parameter - arc->start_parameter);
        const double orientation = arc->reversed ? -1.0 : 1.0;
        const double local_x = arc->major_radius * std::cos(angle);
        const double local_y = arc->minor_radius * std::sin(angle);
        return {
            center->x + local_x * std::cos(arc->rotation) -
                orientation * local_y * std::sin(arc->rotation),
            center->y + local_x * std::sin(arc->rotation) +
                orientation * local_y * std::cos(arc->rotation)};
    }
    if(sampled.kind==SampledKind::BSpline) {
        const auto p=kernel::bspline_value(sketch_curve_geometry(sketch,sampled.geometry_id),parameter);
        return {p.x,p.y};
    }
    return curve_point(sampled, parameter);
}

template <typename Values>
void rename_geometry(Values& values, const std::string& from, const std::string& to) {
    const auto found = std::find_if(values.begin(), values.end(),
        [&](const auto& value) { return value.id == from; });
    if (found == values.end()) throw std::runtime_error("Trim output geometry is missing");
    found->id = to;
}

bool geometry_owns_point(
    const Sketch& sketch, const std::string& geometry_id,
    const std::string& point_id) {
    if (const auto item = std::ranges::find_if(sketch.segments,
            [&](const auto& value) { return value.id == geometry_id; });
        item != sketch.segments.end()) {
        return item->first_point_id == point_id ||
            item->second_point_id == point_id;
    }
    if (const auto item = std::ranges::find_if(sketch.circles,
            [&](const auto& value) { return value.id == geometry_id; });
        item != sketch.circles.end()) {
        return item->center_point_id == point_id;
    }
    if (const auto item = std::ranges::find_if(sketch.arcs,
            [&](const auto& value) { return value.id == geometry_id; });
        item != sketch.arcs.end()) {
        return item->center_point_id == point_id ||
            item->start_point_id == point_id || item->end_point_id == point_id;
    }
    if (const auto item = std::ranges::find_if(sketch.ellipses,
            [&](const auto& value) { return value.id == geometry_id; });
        item != sketch.ellipses.end()) {
        return item->center_point_id == point_id ||
            item->major_point_id == point_id || item->minor_point_id == point_id;
    }
    if (const auto item = std::ranges::find_if(sketch.elliptical_arcs,
            [&](const auto& value) { return value.id == geometry_id; });
        item != sketch.elliptical_arcs.end()) {
        return item->center_point_id == point_id ||
            item->major_point_id == point_id || item->minor_point_id == point_id ||
            item->start_point_id == point_id || item->end_point_id == point_id;
    }
    if (const auto item = std::ranges::find_if(sketch.bsplines,
            [&](const auto& value) { return value.id == geometry_id; });
        item != sketch.bsplines.end()) {
        return std::ranges::find(item->control_point_ids, point_id) !=
            item->control_point_ids.end();
    }
    return false;
}

}  // namespace

std::vector<SketchTrimPiece> sketch_trim_topology(
    const Sketch& sketch, bool include_base_axes) {
    sketch.validate();
    auto curves = sample_curves(sketch);
    if (include_base_axes) {
        double extent = 2.0;
        for (const auto& curve : curves) {
            for (const auto& point : curve.points) {
                extent = std::max(extent,
                    2.0 * std::max(std::abs(point[0]), std::abs(point[1])));
            }
        }
        curves.push_back({"__sketch_axis_x__", SampledKind::Auxiliary,
            {{-extent, 0.0}, {extent, 0.0}}, {0.0, 1.0}, false, false, true});
        curves.push_back({"__sketch_axis_y__", SampledKind::Auxiliary,
            {{0.0, -extent}, {0.0, extent}}, {0.0, 1.0}, false, false, true});
    }
    std::map<std::string, std::vector<double>> cuts;
    for (const auto& curve : curves) cuts[curve.geometry_id] = {};
    for (std::size_t first_index = 0; first_index < curves.size(); ++first_index) {
        for (std::size_t second_index = first_index + 1;
             second_index < curves.size(); ++second_index) {
            const auto& first = curves[first_index];
            const auto& second = curves[second_index];
            if (!first.creates_trim_points || !second.creates_trim_points) continue;
            const auto persisted_tangent_contact = [&]()
                -> const SketchConstraint* {
                if(sketch.circular_radius(first.geometry_id)&&sketch.circular_radius(second.geometry_id)) {
                    const auto same_support=[&](const std::string& a,const std::string& b) {
                        return a==b||sketch.coincident_circular_support(a,b);
                    };
                    const auto tangent=std::ranges::find_if(sketch.constraints,[&](const auto& t) {
                        if(t.suppressed||t.kind!=ConstraintKind::Tangent||!sketch.find_point(t.first_point_id))return false;
                        if(!((same_support(t.geometry_id,first.geometry_id)&&same_support(t.second_geometry_id,second.geometry_id))||
                             (same_support(t.geometry_id,second.geometry_id)&&same_support(t.second_geometry_id,first.geometry_id))))return false;
                        for(const auto& id:{t.geometry_id,t.second_geometry_id})
                            if(!geometry_owns_point(sketch,id,t.first_point_id)&&
                               !std::ranges::any_of(sketch.constraints,[&](const auto& c){return !c.suppressed&&c.kind==ConstraintKind::PointOnCircle&&c.geometry_id==id&&c.first_point_id==t.first_point_id;}))return false;
                        // A contact on a coincident finite Arc must lie on its
                        // surviving domain. Reuse that exact contact instead
                        // of accepting two numerical roots beside a tangency.
                        const auto* point=sketch.find_point(t.first_point_id);
                        for(const auto* curve:{&first,&second})if(curve->trimmable) {
                            const auto p=exact_geometry_point(sketch,*curve,persisted_contact_parameter(sketch,*curve,*point));
                            if(std::hypot(p[0]-point->x,p[1]-point->y)>1e-8)return false;
                        }
                        return true;
                    });
                    if(tangent!=sketch.constraints.end())return &*tangent;
                }
                const SampledCurve* segment = nullptr;
                const SampledCurve* circular = nullptr;
                if (first.kind == SampledKind::Segment &&
                    (second.kind == SampledKind::Circle ||
                     second.kind == SampledKind::Arc)) {
                    segment = &first;
                    circular = &second;
                } else if (second.kind == SampledKind::Segment &&
                    (first.kind == SampledKind::Circle ||
                     first.kind == SampledKind::Arc)) {
                    segment = &second;
                    circular = &first;
                } else {
                    return nullptr;
                }
                const auto tangent = std::ranges::find_if(
                    sketch.constraints, [&](const auto& constraint) {
                        if (constraint.suppressed ||
                            constraint.kind != ConstraintKind::Tangent ||
                            constraint.first_point_id.empty()) return false;
                        const bool owns_pair =
                            (constraint.geometry_id == segment->geometry_id &&
                             constraint.second_geometry_id == circular->geometry_id) ||
                            (constraint.geometry_id == circular->geometry_id &&
                             constraint.second_geometry_id == segment->geometry_id);
                        if (!owns_pair || !geometry_owns_point(sketch,
                                segment->geometry_id,
                                constraint.first_point_id)) return false;
                        return geometry_owns_point(sketch,
                                   circular->geometry_id,
                                   constraint.first_point_id) ||
                            std::ranges::any_of(sketch.constraints,
                                [&](const auto& contact) {
                                    return !contact.suppressed &&
                                        contact.kind == ConstraintKind::PointOnCircle &&
                                        contact.first_point_id ==
                                            constraint.first_point_id &&
                                        contact.geometry_id == circular->geometry_id;
                                });
                    });
                return tangent == sketch.constraints.end()
                    ? nullptr : &*tangent;
            }();
            if (persisted_tangent_contact != nullptr) {
                // C+T (or an Arc endpoint plus T) is persisted topology: one
                // shared native point.  A nearly singular quadratic can report
                // two roots around that point after valid solver edits.  Use
                // the stored contact on both supports instead of manufacturing
                // a microscopic Trim interval and two coincident endpoints.
                const auto* point = sketch.find_point(
                    persisted_tangent_contact->first_point_id);
                cuts[first.geometry_id].push_back(
                    persisted_contact_parameter(sketch, first, *point));
                cuts[second.geometry_id].push_back(
                    persisted_contact_parameter(sketch, second, *point));
                continue;
            }
            for (const auto& hit : curve_intersections(sketch, first, second)) {
                cuts[first.geometry_id].push_back(hit[0]);
                cuts[second.geometry_id].push_back(hit[1]);
            }
        }
    }
    // A persisted point-on-curve relation is an exact topological boundary
    // even when no second curve crosses it. In particular, tangential or
    // deliberately attached points must split trim topology just as they do
    // in the Python Sketcher; sampled polyline intersections alone cannot
    // reliably recover such contacts.
    for (const auto& contact : persisted_curve_contacts(sketch, curves)) {
        cuts[contact.geometry_id].push_back(contact.parameter);
    }
    std::vector<SketchTrimPiece> pieces;
    for (const auto& curve : curves) {
        if (!curve.trimmable) continue;
        std::vector<double> parameters;
        for (const double value : cuts[curve.geometry_id]) {
            const double normalized = value;
            if (std::none_of(parameters.begin(), parameters.end(), [&](double old) {
                    return std::abs(old - normalized) <= 1.0e-10;
                })) {
                parameters.push_back(normalized);
            }
        }
        std::sort(parameters.begin(), parameters.end());
        std::vector<std::array<double, 2>> intervals;
        if (curve.closed) {
            if (parameters.size() < 2) {
                intervals.push_back({0.0, 1.0});
            } else {
                for (std::size_t index = 1; index < parameters.size(); ++index) {
                    intervals.push_back({parameters[index - 1], parameters[index]});
                }
                intervals.push_back({parameters.back(), parameters.front() + 1.0});
            }
        } else {
            parameters.push_back(0.0);
            parameters.push_back(1.0);
            std::sort(parameters.begin(), parameters.end());
            parameters.erase(std::unique(parameters.begin(), parameters.end(),
                [](double first, double second) {
                    return std::abs(first - second) <= 1.0e-10;
                }), parameters.end());
            for (std::size_t index = 1; index < parameters.size(); ++index) {
                intervals.push_back({parameters[index - 1], parameters[index]});
            }
        }
        for (const auto& interval : intervals) {
            if (interval[1] - interval[0] <= 1.0e-7) continue;
            pieces.push_back({curve.geometry_id, interval[0], interval[1],
                sample_interval(curve, interval[0], interval[1]), curve.closed, include_base_axes});
        }
    }
    return pieces;
}

std::optional<SketchTrimPiece> nearest_sketch_trim_piece(
    const std::vector<SketchTrimPiece>& pieces,
    const Point2& position, double tolerance) {
    if (!std::isfinite(position[0]) || !std::isfinite(position[1]) ||
        !std::isfinite(tolerance) || tolerance < 0.0) return std::nullopt;
    std::optional<std::pair<double, SketchTrimPiece>> best;
    for (const auto& piece : pieces) {
        for (std::size_t index = 1; index < piece.points.size(); ++index) {
            const double distance = point_segment_distance(
                position, piece.points[index - 1], piece.points[index]);
            if (distance <= tolerance && (!best || distance < best->first)) {
                best = std::pair{distance, piece};
            }
        }
    }
    return best ? std::optional{best->second} : std::nullopt;
}

std::vector<SketchTrimPiece> sketch_trim_pieces_crossed_by_path(
    const std::vector<SketchTrimPiece>& pieces,
    const std::vector<Point2>& path, double tolerance) {
    if (path.size() < 2) {
        const auto piece = path.empty() ? std::nullopt
            : nearest_sketch_trim_piece(pieces, path.front(), tolerance);
        return piece ? std::vector{*piece} : std::vector<SketchTrimPiece>{};
    }
    std::vector<SketchTrimPiece> selected;
    for (const auto& piece : pieces) {
        bool crossed = false;
        for (std::size_t piece_index = 1;
             piece_index < piece.points.size() && !crossed; ++piece_index) {
            for (std::size_t path_index = 1; path_index < path.size(); ++path_index) {
                if (segment_intersection(
                        piece.points[piece_index - 1], piece.points[piece_index],
                        path[path_index - 1], path[path_index])) {
                    crossed = true;
                    break;
                }
            }
        }
        if (crossed) selected.push_back(piece);
    }
    return selected;
}

SketchTrimResult apply_sketch_trim(
    Sketch& sketch, const std::vector<SketchTrimPiece>& removed,
    double snap_tolerance) {
    if (!std::isfinite(snap_tolerance) || snap_tolerance < 0.0) {
        throw std::invalid_argument("Sketch trim snap tolerance is invalid");
    }
    SketchTrimResult result;
    if (removed.empty()) return result;
    const auto topology_with_axes = sketch_trim_topology(sketch, true);
    const auto topology_without_axes = sketch_trim_topology(sketch, false);
    const auto is_current_piece = [&](const SketchTrimPiece& piece) {
        const auto matches = [&](const SketchTrimPiece& current) {
            return current.geometry_id == piece.geometry_id &&
                std::abs(current.start - piece.start) <= 1.0e-8 &&
                std::abs(current.end - piece.end) <= 1.0e-8 &&
                current.closed == piece.closed;
        };
        return std::any_of(topology_with_axes.begin(), topology_with_axes.end(), matches) ||
            std::any_of(topology_without_axes.begin(), topology_without_axes.end(), matches);
    };
    const auto curves = sample_curves(sketch);
    const auto persisted_contacts = persisted_curve_contacts(sketch, curves);
    std::map<std::string, const SampledCurve*> curve_by_id;
    for (const auto& curve : curves) curve_by_id[curve.geometry_id] = &curve;
    std::map<std::string, std::vector<std::array<double, 2>>> removed_by_id;
    for (const auto& piece : removed) {
        if (!std::isfinite(piece.start) || !std::isfinite(piece.end) ||
            piece.end <= piece.start || !curve_by_id.contains(piece.geometry_id) ||
            !curve_by_id.at(piece.geometry_id)->trimmable ||
            !is_current_piece(piece)) {
            throw std::invalid_argument("Sketch trim piece is invalid or stale");
        }
        if (std::any_of(removed_by_id[piece.geometry_id].begin(),
                removed_by_id[piece.geometry_id].end(), [&](const auto& old) {
                    return std::abs(old[0] - piece.start) <= 1.0e-8 &&
                        std::abs(old[1] - piece.end) <= 1.0e-8;
                })) {
            throw std::invalid_argument("Sketch trim piece is duplicated");
        }
        if (std::any_of(sketch.import_blocks.begin(), sketch.import_blocks.end(),
                [&](const auto& block) {
                    return !block.source_path.starts_with("external-reference:") && std::find(block.geometry_ids.begin(), block.geometry_ids.end(),
                                     piece.geometry_id) != block.geometry_ids.end();
                })) {
            throw std::invalid_argument(
                "Imported Sketch block geometry cannot be trimmed separately");
        }
        removed_by_id[piece.geometry_id].push_back({piece.start, piece.end});
    }

    auto next = sketch;
    std::map<std::string, std::vector<std::array<double, 2>>> survivor_domains;
    std::map<std::string, std::string> replaced_endpoints;
    for (const auto& [geometry_id, removed_intervals] : removed_by_id) {
        const auto& curve = *curve_by_id.at(geometry_id);
        std::vector<std::array<double, 2>> domains{{0.0, 1.0}};
        for (const auto& interval : removed_intervals) {
            std::vector<std::array<double, 2>> normalized;
            if (interval[1] > 1.0) {
                normalized.push_back({interval[0], 1.0});
                normalized.push_back({0.0, interval[1] - 1.0});
            } else {
                normalized.push_back(interval);
            }
            for (const auto& cut : normalized) {
                std::vector<std::array<double, 2>> revised;
                for (const auto& domain : domains) {
                    if (cut[1] <= domain[0] + 1.0e-8 ||
                        cut[0] >= domain[1] - 1.0e-8) {
                        revised.push_back(domain);
                        continue;
                    }
                    if (cut[0] > domain[0] + 1.0e-8) {
                        revised.push_back({domain[0], cut[0]});
                    }
                    if (cut[1] < domain[1] - 1.0e-8) {
                        revised.push_back({cut[1], domain[1]});
                    }
                }
                domains = std::move(revised);
            }
        }
        if (curve.closed && domains.size() >= 2 &&
            domains.front()[0] <= 1.0e-8 &&
            domains.back()[1] >= 1.0 - 1.0e-8) {
            const std::array<double, 2> wrapped{
                domains.back()[0], domains.front()[1] + 1.0};
            domains.erase(domains.begin());
            domains.pop_back();
            domains.insert(domains.begin(), wrapped);
        }

        const bool dependent=next.find_offset(geometry_id) ||
            std::ranges::any_of(next.curve_trims,[&](const auto& c){return c.id==geometry_id;}) ||
            std::ranges::any_of(next.offsets,[&](const auto& c){return c.source_id==geometry_id;}) ||
            curve.kind==SampledKind::BSpline ||
            std::ranges::any_of(next.import_blocks,[&](const auto& b){return b.source_path.starts_with("external-reference:")&&std::ranges::find(b.geometry_ids,geometry_id)!=b.geometry_ids.end();});
        if(dependent) {
            std::vector<std::array<double,2>> normalized;
            for(const auto& d:domains)if(d[1]>1){normalized.push_back({d[0],1});normalized.push_back({0,d[1]-1});}else normalized.push_back(d);
            result.geometry_mapping.emplace(geometry_id,next.retain_curve_intervals(geometry_id,normalized));
            survivor_domains.emplace(geometry_id,normalized);
            continue;
        }
        std::vector<ConstraintKind> reusable_segment_constraints;
        if (curve.kind == SampledKind::Segment) {
            for (const auto& constraint : next.constraints) {
                if (!constraint.suppressed && constraint.geometry_id == geometry_id &&
                    (constraint.kind == ConstraintKind::Horizontal ||
                     constraint.kind == ConstraintKind::Vertical)) {
                    reusable_segment_constraints.push_back(constraint.kind);
                }
            }
        }
        Point2 center{};
        Point2 major_point{};
        Point2 minor_point{};
        double radius{};
        double major_radius{};
        double minor_radius{};
        double rotation{};
        bool reversed{};
        bool construction{};
        unsigned spline_degree{3};
        bool spline_closed{};
        std::vector<std::string> source_point_ids;
        if (curve.kind == SampledKind::Circle) {
            const auto source = std::find_if(next.circles.begin(), next.circles.end(),
                [&](const auto& value) { return value.id == geometry_id; });
            const auto* source_center = next.find_point(source->center_point_id);
            center = {source_center->x, source_center->y};
            radius = source->radius;
            construction = source->construction;
            source_point_ids = {source->center_point_id};
        } else if (curve.kind == SampledKind::Arc) {
            const auto source = std::find_if(next.arcs.begin(), next.arcs.end(),
                [&](const auto& value) { return value.id == geometry_id; });
            const auto* source_center = next.find_point(source->center_point_id);
            center = {source_center->x, source_center->y};
            radius = source->radius;
            construction = source->construction;
            source_point_ids = {source->center_point_id, source->start_point_id,
                                source->end_point_id};
        } else if (curve.kind == SampledKind::Segment) {
            const auto source = std::find_if(next.segments.begin(), next.segments.end(),
                [&](const auto& value) { return value.id == geometry_id; });
            construction = source->construction;
            source_point_ids = {source->first_point_id, source->second_point_id};
        } else if (curve.kind == SampledKind::Ellipse) {
            const auto source = std::find_if(next.ellipses.begin(), next.ellipses.end(),
                [&](const auto& value) { return value.id == geometry_id; });
            const auto* source_center = next.find_point(source->center_point_id);
            const auto* source_major = next.find_point(source->major_point_id);
            const auto* source_minor = next.find_point(source->minor_point_id);
            center = {source_center->x, source_center->y};
            major_point = {source_major->x, source_major->y};
            minor_point = {source_minor->x, source_minor->y};
            major_radius = source->major_radius;
            minor_radius = source->minor_radius;
            rotation = source->rotation;
            reversed = source->reversed;
            construction = source->construction;
            source_point_ids = {source->center_point_id, source->major_point_id,
                                source->minor_point_id};
        } else if (curve.kind == SampledKind::EllipticalArc) {
            const auto source = std::find_if(
                next.elliptical_arcs.begin(), next.elliptical_arcs.end(),
                [&](const auto& value) { return value.id == geometry_id; });
            const auto* source_center = next.find_point(source->center_point_id);
            const auto* source_major = next.find_point(source->major_point_id);
            const auto* source_minor = next.find_point(source->minor_point_id);
            center = {source_center->x, source_center->y};
            major_point = {source_major->x, source_major->y};
            minor_point = {source_minor->x, source_minor->y};
            major_radius = source->major_radius;
            minor_radius = source->minor_radius;
            rotation = source->rotation;
            reversed = source->reversed;
            construction = source->construction;
            source_point_ids = {
                source->center_point_id, source->major_point_id,
                source->minor_point_id, source->start_point_id,
                source->end_point_id};
        } else if (curve.kind == SampledKind::BSpline) {
            const auto source = std::find_if(next.bsplines.begin(), next.bsplines.end(),
                [&](const auto& value) { return value.id == geometry_id; });
            construction = source->construction;
            spline_degree = source->degree;
            spline_closed = source->closed;
            source_point_ids = source->control_point_ids;
        }
        next.remove_geometry(geometry_id);
        const auto restore_source_point = [&](const std::string& point_id) {
            if (point_id.empty() || next.find_point(point_id) != nullptr) return;
            const auto* source_point = sketch.find_point(point_id);
            if (source_point == nullptr) {
                throw std::runtime_error("Trim source point is missing");
            }
            next.points.push_back(*source_point);
        };
        // Keep the stable identity of every persisted point-on-curve contact
        // that becomes a survivor boundary. The reconstruction helpers then
        // snap the new Segment/Arc endpoint to this already restored point.
        for (const auto& contact : persisted_contacts) {
            if (contact.geometry_id != geometry_id) continue;
            const bool survivor_boundary = std::any_of(
                domains.begin(), domains.end(), [&](const auto& domain) {
                    const auto cyclic_distance = [&](double boundary) {
                        double distance = std::abs(boundary - contact.parameter);
                        if (curve.closed) {
                            distance = std::min(distance,
                                std::abs(distance - 1.0));
                        }
                        return distance;
                    };
                    return cyclic_distance(domain[0]) <= 1.0e-6 ||
                        cyclic_distance(domain[1]) <= 1.0e-6;
                });
            if (survivor_boundary) restore_source_point(contact.point_id);
        }
        const bool keeps_start = std::any_of(domains.begin(), domains.end(),
            [](const auto& domain) { return domain[0] <= 1.0e-8; });
        const bool keeps_end = std::any_of(domains.begin(), domains.end(),
            [](const auto& domain) { return domain[1] >= 1.0 - 1.0e-8 &&
                                            domain[1] <= 1.0 + 1.0e-8; });
        if (!domains.empty()) {
            if (curve.kind == SampledKind::Circle || curve.kind == SampledKind::Arc ||
                curve.kind == SampledKind::Ellipse ||
                curve.kind == SampledKind::EllipticalArc) {
                restore_source_point(source_point_ids.front());
            }
            if (curve.kind == SampledKind::Ellipse ||
                curve.kind == SampledKind::EllipticalArc) {
                restore_source_point(source_point_ids[1]);
                restore_source_point(source_point_ids[2]);
            }
            if (curve.kind == SampledKind::Segment) {
                if (keeps_start) restore_source_point(source_point_ids[0]);
                if (keeps_end) restore_source_point(source_point_ids[1]);
            } else if (curve.kind == SampledKind::Arc) {
                if (keeps_start) restore_source_point(source_point_ids[1]);
                if (keeps_end) restore_source_point(source_point_ids[2]);
            } else if (curve.kind == SampledKind::EllipticalArc) {
                if (keeps_start) restore_source_point(source_point_ids[3]);
                if (keeps_end) restore_source_point(source_point_ids[4]);
            } else if (curve.kind == SampledKind::BSpline && !spline_closed) {
                if (keeps_start) restore_source_point(source_point_ids.front());
                if (keeps_end) restore_source_point(source_point_ids.back());
            }
        }
        std::vector<std::string> generated;
        for (std::size_t survivor_index = 0;
             survivor_index < domains.size(); ++survivor_index) {
            const auto domain = domains[survivor_index];
            std::string new_id;
            if (curve.kind == SampledKind::Segment) {
                const auto first = exact_geometry_point(sketch, curve, domain[0]);
                const auto second = exact_geometry_point(sketch, curve, domain[1]);
                new_id = next.add_segment(
                    first[0], first[1], second[0], second[1],
                    snap_tolerance, construction);
            } else if (curve.kind == SampledKind::Circle ||
                       curve.kind == SampledKind::Arc) {
                const auto first = exact_geometry_point(sketch, curve, domain[0]);
                const auto second = exact_geometry_point(sketch, curve, domain[1]);
                new_id = next.add_arc(
                    center[0], center[1], first[0], first[1],
                    second[0], second[1], construction, snap_tolerance);
                const auto created = std::find_if(next.arcs.begin(), next.arcs.end(),
                    [&](const auto& value) { return value.id == new_id; });
                created->radius = radius;
            } else if (curve.kind == SampledKind::Ellipse ||
                       curve.kind == SampledKind::EllipticalArc) {
                const auto first = exact_geometry_point(sketch, curve, domain[0]);
                const auto second = exact_geometry_point(sketch, curve, domain[1]);
                new_id = next.add_elliptical_arc(
                    center[0], center[1], major_point[0], major_point[1],
                    minor_point[0], minor_point[1], first[0], first[1],
                    second[0], second[1], reversed, construction, snap_tolerance);
                const auto created = std::find_if(
                    next.elliptical_arcs.begin(), next.elliptical_arcs.end(),
                    [&](const auto& value) { return value.id == new_id; });
                created->major_radius = major_radius;
                created->minor_radius = minor_radius;
                created->rotation = rotation;
            } else if (curve.kind == SampledKind::BSpline) {
                const std::size_t minimum = static_cast<std::size_t>(spline_degree) + 1;
                auto controls = sample_interval(curve, domain[0], domain[1], minimum);
                const unsigned degree = std::min<unsigned>(
                    spline_degree, static_cast<unsigned>(controls.size() - 1));
                new_id = next.add_bspline(
                    controls, degree, false, construction, snap_tolerance);
            } else {
                throw std::runtime_error("Sketch trim reconstruction is unsupported");
            }
            const std::string stable_id = survivor_index == 0 ? geometry_id : new_id;
            if (survivor_index == 0) {
                if (curve.kind == SampledKind::Segment) {
                    rename_geometry(next.segments, new_id, stable_id);
                } else if (curve.kind == SampledKind::Circle ||
                           curve.kind == SampledKind::Arc) {
                    rename_geometry(next.arcs, new_id, stable_id);
                } else if (curve.kind == SampledKind::Ellipse ||
                           curve.kind == SampledKind::EllipticalArc) {
                    rename_geometry(next.elliptical_arcs, new_id, stable_id);
                } else {
                    rename_geometry(next.bsplines, new_id, stable_id);
                }
            }
            generated.push_back(stable_id);
        }
        const auto remember_replaced_endpoint = [&](const std::string& old_id,
                const std::string& replacement_id) {
            if (old_id.empty() || replacement_id.empty() || next.find_point(old_id)) return;
            const auto [found,inserted]=replaced_endpoints.emplace(old_id,replacement_id);
            if(!inserted&&found->second!=replacement_id)found->second.clear();
        };
        if (!generated.empty() && curve.kind==SampledKind::Segment) {
            const auto first=std::ranges::find(
                next.segments,generated.front(),&SketchSegment::id);
            const auto last=std::ranges::find(
                next.segments,generated.back(),&SketchSegment::id);
            if(!keeps_start)remember_replaced_endpoint(
                source_point_ids[0],first->first_point_id);
            if(!keeps_end)remember_replaced_endpoint(
                source_point_ids[1],last->second_point_id);
        }
        for (const auto& generated_id : generated) {
            if (curve.kind != SampledKind::Segment) break;
            for (const auto kind : reusable_segment_constraints) {
                static_cast<void>(next.add_segment_constraint(generated_id, kind));
            }
        }
        survivor_domains.emplace(geometry_id, domains);
        result.geometry_mapping.emplace(geometry_id, std::move(generated));
    }
    // Restore relations only after all curves have been rebuilt. A gesture
    // can split both owners of one tangent; restoring per curve loses the
    // first owner's remapping when the second owner is removed.
    for (auto constraint : sketch.constraints) {
        // The generated source-radius driver belongs to the native analytic
        // profile. Exact retained supports own this dependency after Trim;
        // restoring EqualRadius against a NURBS survivor is invalid.
        if(constraint.kind==ConstraintKind::EqualRadius && std::ranges::any_of(sketch.import_blocks,[&](const auto& block) {
            if(!block.external_profile || block.external_profile->kind==ExternalProfileKind::SourceCurve)return false;
            const auto derived=[&](const std::string& curve,const std::string& source) {
                return block.source_path=="external-reference:"+source && removed_by_id.contains(curve) &&
                    std::ranges::find(block.geometry_ids,curve)!=block.geometry_ids.end() &&
                    std::ranges::any_of(next.curve_supports,[&](const auto& support){return support.id==curve;});
            };
            return derived(constraint.geometry_id,constraint.second_geometry_id)||derived(constraint.second_geometry_id,constraint.geometry_id);
        }))continue;
        const auto keypoint_owner = keypoint_curve_id(constraint);
        const bool trimmed = removed_by_id.contains(constraint.geometry_id) ||
            removed_by_id.contains(constraint.second_geometry_id);
        const bool contact = constraint.kind == ConstraintKind::PointOnCircle ||
            constraint.kind == ConstraintKind::PointOnLine || constraint.kind == ConstraintKind::Tangent ||
            keypoint_owner.has_value();
        const bool shape_relation = constraint.kind == ConstraintKind::EqualRadius ||
            constraint.kind == ConstraintKind::Concentric || constraint.kind == ConstraintKind::Parallel ||
            constraint.kind == ConstraintKind::Perpendicular;
        if (trimmed && !contact && !shape_relation) continue;
        // Point constraints (including the origin anchor) may have been
        // pruned with a temporarily removed endpoint/center. Restore them
        // only when that exact persisted point survived reconstruction.
        const auto point_survives = [&](const std::string& id) {
            return id.empty() || !sketch.find_point(id) || next.find_point(id);
        };
        bool point_direction_valid=true;
        if(constraint.kind==ConstraintKind::Horizontal||constraint.kind==ConstraintKind::Vertical) {
            auto first=constraint.first_point_id,second=constraint.second_point_id;
            const auto replace=[&](std::string& id) {
                if(id.empty()||next.find_point(id))return false;
                if(const auto replacement=replaced_endpoints.find(id);
                    replacement!=replaced_endpoints.end()&&!replacement->second.empty()) {
                    id=replacement->second;return true;
                }
                return false;
            };
            const bool replaced_first=replace(first);
            const bool replaced_second=replace(second);
            const bool replaced=replaced_first||replaced_second;
            if(replaced) {
                const auto* a=next.find_point(first);const auto* b=next.find_point(second);
                point_direction_valid=a&&b&&std::abs(constraint.kind==ConstraintKind::Horizontal?
                    a->y-b->y:a->x-b->x)<=1e-7;
                if(point_direction_valid) {
                    constraint.first_point_id=std::move(first);
                    constraint.second_point_id=std::move(second);
                }
            }
        }
        bool valid = point_direction_valid&&point_survives(constraint.first_point_id) &&
            point_survives(constraint.second_point_id);
        const auto remap = [&](std::string& id, const std::string& other_id) {
            if (!removed_by_id.contains(id)) return true;
            const auto& generated = result.geometry_mapping.at(id);
            const auto& domains = survivor_domains.at(id);
            if (generated.empty()) return false;
            const auto& curve = *curve_by_id.at(id);
            const SketchPoint* point = sketch.find_point(constraint.first_point_id);
            if (constraint.kind == ConstraintKind::Tangent && !point) {
                // Native shared endpoints do not need a separate C/K row.
                for (const auto& candidate : sketch.points) {
                    if (geometry_owns_point(sketch, id, candidate.id) &&
                        geometry_owns_point(sketch, other_id, candidate.id)) {
                        const auto parameter = persisted_contact_parameter(sketch, curve, candidate);
                        const auto on_curve = exact_geometry_point(sketch, curve, parameter);
                        if (std::hypot(candidate.x-on_curve[0], candidate.y-on_curve[1]) < 1.0e-6) {
                            point = &candidate; break;
                        }
                    }
                }
                if (!point) for (const auto& persisted : persisted_contacts) {
                    if (persisted.geometry_id == id && geometry_owns_point(sketch, other_id, persisted.point_id)) {
                        point = sketch.find_point(persisted.point_id); break;
                    }
                }
            }
            if (contact && point) {
                const auto parameter = persisted_contact_parameter(sketch, curve, *point);
                for (std::size_t i=0; i<domains.size(); ++i) {
                    for (double candidate : {parameter, parameter+1.0, parameter-1.0}) {
                        if (!curve.closed && candidate != parameter) continue;
                        if (candidate >= domains[i][0]-1.0e-6 && candidate <= domains[i][1]+1.0e-6) {
                            id=generated[i]; return true;
                        }
                    }
                }
                return false;
            }
            if (generated.size()!=1 && !shape_relation) return false;
            id=generated.front(); return true;
        };
        const auto first_owner = constraint.geometry_id;
        const auto second_owner = constraint.second_geometry_id;
        const auto parallel_survivors = [&](const std::string& id) {
            if (constraint.kind != ConstraintKind::Parallel ||
                !removed_by_id.contains(id)) {
                return std::vector<std::string>{id};
            }
            return result.geometry_mapping.at(id);
        };
        const auto parallel_first = parallel_survivors(first_owner);
        const auto parallel_second = parallel_survivors(second_owner);
        valid = valid && remap(constraint.geometry_id, second_owner) &&
            remap(constraint.second_geometry_id, first_owner);
        if (valid && keypoint_owner && removed_by_id.contains(*keypoint_owner)) {
            auto owner = *keypoint_owner;
            valid = remap(owner, {});
            if (valid) {
                // C+K already owns an independent contact. Retain that C's
                // identity rather than converting K into a duplicate C row.
                const bool retained_contact=std::ranges::any_of(sketch.constraints,[&](const auto& c) {
                    return !c.suppressed&&c.kind==ConstraintKind::PointOnCircle&&
                        c.first_point_id==constraint.first_point_id&&c.geometry_id==*keypoint_owner;
                });
                if(retained_contact)valid=false;
                // The source K support is replaced by the retained curve.
                // Persist C to that survivor; when its endpoint is already
                // the same native point, the topology below owns C directly.
                constraint.kind = ConstraintKind::PointOnCircle;
                constraint.geometry_id = owner;
                constraint.second_point_id.clear();
            }
        }
        std::erase_if(next.constraints, [&](const auto& value) { return value.id==constraint.id; });
        if (valid) {
            // Every straight survivor still represents the authored support.
            // Keep a minimal connected Parallel graph instead of constraining
            // only the first piece after a middle Trim split.
            if (constraint.kind == ConstraintKind::Parallel) {
                const auto relation = constraint;
                for (std::size_t i = 1; i < parallel_first.size(); ++i) {
                    auto copy = relation;
                    copy.id = kernel::make_stable_id();
                    copy.geometry_id = parallel_first[i];
                    copy.second_geometry_id = parallel_second.front();
                    next.constraints.push_back(std::move(copy));
                }
                for (std::size_t i = 1; i < parallel_second.size(); ++i) {
                    auto copy = relation;
                    copy.id = kernel::make_stable_id();
                    copy.geometry_id = parallel_first.front();
                    copy.second_geometry_id = parallel_second[i];
                    next.constraints.push_back(std::move(copy));
                }
            }
            next.constraints.push_back(std::move(constraint));
        }
    }
    // Native pieces of one circular support retain one authored radius. The
    // first survivor keeps the source identity; the other survivors share its
    // real center point and an explicit, editable EqualRadius relation.
    for(const auto& [source,survivors]:result.geometry_mapping) {
        if(survivors.empty())continue;
        const auto kind=curve_by_id.at(source)->kind;
        if(kind!=SampledKind::Circle&&kind!=SampledKind::Arc)continue;
        if(std::ranges::any_of(survivors,[&](const auto& id){return std::ranges::none_of(next.arcs,[&](const auto& arc){return arc.id==id;});}))continue;
        for(std::size_t i=1;i<survivors.size();++i) {
            SketchConstraint equal;equal.id=kernel::make_stable_id();equal.kind=ConstraintKind::EqualRadius;
            equal.geometry_id=survivors.front();equal.second_geometry_id=survivors[i];next.constraints.push_back(std::move(equal));
        }
        // remove_geometry() prunes its dimensions while the source is absent.
        // R/D still describes the same surviving support, including its lock,
        // reference role, label placement and persistent dimension identity.
        for(auto dimension:sketch.dimensions)if(dimension.geometry_id==source&&
            (dimension.kind==DimensionKind::Radius||dimension.kind==DimensionKind::Diameter)&&
            std::ranges::none_of(next.dimensions,[&](const auto& current){return current.id==dimension.id;})) {
            dimension.geometry_id=survivors.front();next.dimensions.push_back(std::move(dimension));
        }
    }
    // Native external profiles retain the source-edge C on every survivor.
    // Original endpoint C is restored above only if that endpoint survived.
    for (const auto& [source_id, survivors] : result.geometry_mapping) {
        const auto source=std::ranges::find(sketch.segments,source_id,&SketchSegment::id);
        if(source==sketch.segments.end())continue;
        std::vector<std::string> supports;
        for(const auto& c:sketch.constraints) {
            if(c.suppressed || c.kind!=ConstraintKind::PointOnLine || c.first_point_id!=source->first_point_id)continue;
            const auto external=std::ranges::find(sketch.external_references,c.geometry_id,&SketchExternalReference::id);
            if(external==sketch.external_references.end() || external->kind!=ExternalReferenceKind::Edge)continue;
            if(std::ranges::any_of(sketch.constraints,[&](const auto& other) {
                return !other.suppressed && other.kind==ConstraintKind::PointOnLine &&
                    other.first_point_id==source->second_point_id && other.geometry_id==c.geometry_id;
            }))supports.push_back(c.geometry_id);
        }
        for(const auto& survivor:survivors) {
            const auto segment=std::ranges::find(next.segments,survivor,&SketchSegment::id);
            if(segment==next.segments.end())continue;
            const std::array endpoints{segment->first_point_id,segment->second_point_id};
            for(const auto& point:endpoints)for(const auto& support:supports) {
                if(std::ranges::none_of(next.constraints,[&](const auto& c) {
                    return !c.suppressed && c.kind==ConstraintKind::PointOnLine &&
                        c.first_point_id==point && c.geometry_id==support;
                }))static_cast<void>(next.add_point_on_line_constraint(point,support));
            }
        }
    }
    // A survivor boundary at a persisted contact must own that exact point.
    // Coordinate snapping can otherwise choose an earlier nearby endpoint
    // and leave the restored T/C/C on a second, coincident native point.
    // Reuse the normal topology merge to retain all incident geometry and
    // relations; never merge unrelated points merely because they are close.
    for (const auto& contact : persisted_contacts) {
        const auto mapping=result.geometry_mapping.find(contact.geometry_id);
        if(mapping==result.geometry_mapping.end() || !next.find_point(contact.point_id))continue;
        const auto& domains=survivor_domains.at(contact.geometry_id);
        for(std::size_t i=0;i<mapping->second.size();++i) {
            const auto& survivor=mapping->second[i];
            std::array<std::string,2> endpoints;
            if(const auto segment=std::ranges::find(next.segments,survivor,&SketchSegment::id);segment!=next.segments.end())
                endpoints={segment->first_point_id,segment->second_point_id};
            else if(const auto arc=std::ranges::find(next.arcs,survivor,&SketchArc::id);arc!=next.arcs.end())
                endpoints={arc->start_point_id,arc->end_point_id};
            else if(const auto arc=std::ranges::find(next.elliptical_arcs,survivor,&SketchEllipticalArc::id);arc!=next.elliptical_arcs.end())
                endpoints={arc->start_point_id,arc->end_point_id};
            else continue;
            for(std::size_t side=0;side<2;++side) {
                double distance=std::abs(domains[i][side]-contact.parameter);
                if(curve_by_id.at(contact.geometry_id)->closed)distance=std::min(distance,std::abs(distance-1.));
                if(distance>1e-8 || endpoints[side]==contact.point_id)continue;
                const auto* endpoint=next.find_point(endpoints[side]);const auto* point=next.find_point(contact.point_id);
                if(!endpoint || !point || std::hypot(endpoint->x-point->x,endpoint->y-point->y)>snap_tolerance)continue;
                static_cast<void>(next.merge_points(contact.point_id,endpoints[side]));
            }
        }
    }
    // A restored contact becomes pure topology when the reconstructed
    // survivor owns that exact point as an endpoint/control point. Keep the
    // one shared native point and remove only the now-redundant C equation;
    // tangent and other geometric relations remain persisted.
    std::erase_if(next.constraints, [&](const auto& constraint) {
        return (constraint.kind == ConstraintKind::PointOnCircle ||
                constraint.kind == ConstraintKind::PointOnLine) &&
            geometry_owns_point(
                next, constraint.geometry_id, constraint.first_point_id);
    });
    // Base axes participate in trim topology. A newly cut endpoint at an
    // axis intersection must retain that incidence after reconstruction.
    for(const auto& [source,survivors]:result.geometry_mapping)for(const auto& id:survivors) {
        const bool includes_axes=std::ranges::any_of(removed,[&](const auto& piece){return piece.geometry_id==source&&piece.includes_base_axes;});
        std::vector<std::string> endpoints;
        if(const auto s=std::ranges::find(next.segments,id,&SketchSegment::id);s!=next.segments.end())
            endpoints={s->first_point_id,s->second_point_id};
        if(const auto a=std::ranges::find(next.arcs,id,&SketchArc::id);a!=next.arcs.end())
            endpoints={a->start_point_id,a->end_point_id};
        for(const auto& point:endpoints) {
            if(geometry_owns_point(sketch,source,point))continue;
            const auto* position=next.find_point(point);
            for(const auto& reference:next.external_references) {
                if(reference.broken)continue;
                const auto line=external_reference_line(reference);
                const auto circle=external_reference_circle(reference);
                if(!line&&!circle)continue;
                const auto boundary=curve_by_id.find(reference.id);
                if(boundary==curve_by_id.end())continue;
                // Test against the exact finite domain used for the cut;
                // another branch of a supporting circle is not a contact.
                bool on_boundary=false;
                for(const auto& hit:curve_intersections(sketch,*curve_by_id.at(source),*boundary->second)) {
                    const auto p=exact_geometry_point(sketch,*boundary->second,hit[1]);
                    if(std::hypot(position->x-p[0],position->y-p[1])<=snap_tolerance){on_boundary=true;break;}
                }
                if(!on_boundary)continue;
                const auto kind=line?ConstraintKind::PointOnLine:ConstraintKind::PointOnCircle;
                if(std::ranges::any_of(next.constraints,[&](const auto& c){return !c.suppressed&&
                    c.kind==kind&&c.first_point_id==point&&c.geometry_id==reference.id;}))continue;
                SketchConstraint incidence;incidence.id=kernel::make_stable_id();
                incidence.kind=kind;incidence.first_point_id=point;incidence.geometry_id=reference.id;
                next.constraints.push_back(std::move(incidence));
            }
            if(!includes_axes)continue;
            for(const std::string axis:{"sketch_axis:x","sketch_axis:y"}) {
                const auto* p=next.find_point(point);
                if(std::abs(axis=="sketch_axis:x"?p->y:p->x)>snap_tolerance)continue;
                if(std::ranges::any_of(next.constraints,[&](const auto& c){return !c.suppressed&&
                    c.kind==ConstraintKind::PointOnLine&&c.first_point_id==point&&c.geometry_id==axis;}))continue;
                SketchConstraint incidence;incidence.id=kernel::make_stable_id();
                incidence.kind=ConstraintKind::PointOnLine;incidence.first_point_id=point;incidence.geometry_id=axis;
                next.constraints.push_back(std::move(incidence));
            }
        }
    }
    next.validate();
    sketch = std::move(next);
    return result;
}

}  // namespace zima::sketcher
