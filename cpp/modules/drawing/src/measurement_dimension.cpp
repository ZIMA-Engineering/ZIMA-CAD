#include <zima/drawing/drawing_payload.hpp>
#include <charconv>
#include <bit>
#include <zima/drawing/dimension_text.hpp>
#include <zima/drawing/view_breaks.hpp>
#include <mutex>
#include <set>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <numbers>
#include <sstream>
#include <tuple>
#include <type_traits>
#include <zima/document/dimension_layout_json.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/drawing/model_annotations.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/boolean_face_ancestry.hpp>
#include "cylinder_measurement.hpp"
#include "face_records.hpp"
#include "projection_profiles.hpp"
#include "measurement_geometry_json.hpp"
namespace zima::drawing {
namespace {
constexpr double pi = std::numbers::pi;
constexpr std::string_view axis_cross_prefix="drawing:axis-cross:";
kernel::EdgeReference axis_cross_reference(kernel::EdgeReference source,AxisCrossStroke stroke) {
    source.semantic_key=std::string(axis_cross_prefix)+(stroke==AxisCrossStroke::Horizontal?"h:":"v:")+
        std::to_string(source.semantic_key.size())+":"+source.semantic_key;
    return source;
}
std::optional<std::pair<kernel::EdgeReference,AxisCrossStroke>> axis_cross_parent(const kernel::EdgeReference& ref) {
    std::string_view text=ref.semantic_key;
    if(!text.starts_with(axis_cross_prefix))return {};
    text.remove_prefix(axis_cross_prefix.size());
    if(!text.starts_with("h:")&&!text.starts_with("v:"))return {};
    const auto stroke=text.front()=='h'?AxisCrossStroke::Horizontal:AxisCrossStroke::Vertical;
    text.remove_prefix(2);const auto separator=text.find(':');
    if(separator==std::string_view::npos||separator==0)return {};
    std::size_t size{};const auto parsed=std::from_chars(text.data(),text.data()+separator,size);
    if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+separator||size==0)return {};
    text.remove_prefix(separator+1);if(text.size()!=size)return {};
    auto parent=ref;parent.semantic_key=std::string(text);return std::pair{parent,stroke};
}
Point2 add(Point2 a, Point2 b) { return {a.x + b.x, a.y + b.y}; }
Point2 sub(Point2 a, Point2 b) { return {a.x - b.x, a.y - b.y}; }
Point2 mul(Point2 a, double t) { return {a.x * t, a.y * t}; }
double dot(Point2 a, Point2 b) { return a.x * b.x + a.y * b.y; }
double cross(Point2 a, Point2 b) { return a.x * b.y - a.y * b.x; }
double length(Point2 a) { return std::hypot(a.x, a.y); }
Point2 unit(Point2 a) {
    const auto l = length(a);
    return l > 1e-12 ? mul(a, 1 / l) : Point2{};
}
Point2 perp(Point2 a) { return {-a.y, a.x}; }
// A circular edge may have a straight support in this view without becoming
// a native line. Preserve its points, parameters and original circle identity.
std::optional<std::pair<Point2, Point2>> straight_support(const ProjectedMeasurementCurve* c) {
    if(!c||c->points.size()<2)return {};
    if(c->line&&length(sub(c->points.back(),c->points.front()))>1e-9)
        return std::pair{c->points.front(),c->points.back()};
    if(!c->center)return {};
    const auto axis=length(c->cosine_axis)>=length(c->sine_axis)?c->cosine_axis:c->sine_axis;
    const double size=length(axis);
    if(size<=1e-9||std::abs(cross(c->cosine_axis,c->sine_axis))>1e-10*size*size)return {};
    const auto u=unit(axis);
    double low=std::numeric_limits<double>::infinity(),high=-std::numeric_limits<double>::infinity();
    for(const auto p:c->points){const double t=dot(sub(p,*c->center),u);low=std::min(low,t);high=std::max(high,t);}
    const double a=dot(c->cosine_axis,u),b=dot(c->sine_axis,u),phase=std::atan2(b,a);
    for(int turn=-4;turn<=4;++turn) {
        const double angle=phase+pi*turn;
        if(angle>=std::min(0.,c->sweep)-1e-12&&angle<=std::max(0.,c->sweep)+1e-12) {
            const double t=a*std::cos(angle)+b*std::sin(angle);
            low=std::min(low,t);high=std::max(high,t);
        }
    }
    if(high-low<=1e-9)return {};
    return std::pair{add(*c->center,mul(u,low)),add(*c->center,mul(u,high))};
}
Point2 straight_direction(const ProjectedMeasurementCurve* c) {
    const auto support=straight_support(c);
    return support?unit(sub(support->second,support->first)):Point2{};
}
bool parallel_dimension_supports(const ProjectedMeasurementCurve* a,const ProjectedMeasurementCurve* b,int decimals,double minimum_tolerance=0.) {
    // Imported plates can differ by a few microradians (the reported pair is
    // 0.000136522 degrees). Treat deviations below one angular display increment
    // consistently in automatic type selection, entry
    // and linear validation. This classifies supports; it never rounds points,
    // directions or measured values. Explicit angular dimensions stay exact.
    const double tolerance=std::max(minimum_tolerance,std::sin(std::pow(10.,-std::clamp(decimals,0,12))*std::numbers::pi/180.));
    return std::abs(cross(straight_direction(a),straight_direction(b)))<tolerance;
}
Point2 project(kernel::Vec3 p, const ProjectionCamera &c) {
    return {kernel::dimension_dot(p, c.horizontal), kernel::dimension_dot(p, c.vertical)};
}
bool finite(Point2 p) { return std::isfinite(p.x) && std::isfinite(p.y); }
// Boolean split edges and inherited vertices retain explicit parent identity. A fillet,
// intersection, mirror or sweep child is not interchangeable with its parent.
std::optional<kernel::EdgeReference> inherited_parent(const kernel::EdgeReference& ref,bool point=false) {
    const std::string_view key=ref.semantic_key;
    if(!key.starts_with("boolean:"))return {};
    const auto role_end=key.find(':',8);
    const std::string_view marker=point?":vertex:from:":":split-edge:from:";
    if(role_end==key.npos||key.substr(role_end,marker.size())!=marker)return {};
    std::size_t offset=role_end+marker.size();
    const auto read=[&](auto& value) {
        const auto end=key.find(':',offset);if(end==key.npos)return false;
        std::size_t count{};const auto parsed=std::from_chars(key.data()+offset,key.data()+end,count);
        if(parsed.ec!=std::errc{}||parsed.ptr!=key.data()+end||count>key.size()-end-1)return false;
        value=key.substr(end+1,count);offset=end+1+count;return true;
    };
    kernel::EdgeReference parent;
    if(!read(parent.owner_id)||!read(parent.semantic_key)||!read(parent.instance_path)||
        !parent.valid()||!key.substr(offset).starts_with(point?":at:":":between:"))return {};
    // Body identities are authored locally; projection adds the exact occurrence.
    if(parent.instance_path.empty())parent.instance_path=ref.instance_path;
    if(parent.instance_path!=ref.instance_path)return {};
    return parent;
}
bool inherited_edge(const kernel::EdgeReference& child,const kernel::EdgeReference& parent) {
    auto current=child;
    for(unsigned depth=0;depth<64;++depth) {
        if(current==parent)return true;
        const auto next=inherited_parent(current);if(!next)return false;current=*next;
    }
    return false;
}
auto key(const kernel::EdgeReference &r) { return std::tuple{r.owner_id, r.semantic_key, r.instance_path}; }
std::optional<kernel::EdgeReference> opposite_contour(const kernel::EdgeReference& ref) {
    std::string_view text=ref.semantic_key;
    const std::string_view prefix=text.starts_with(detail::cylinder_diameter_prefix)?detail::cylinder_diameter_prefix:"drawing-contour:";
    if(!text.starts_with(prefix))return {};
    text.remove_prefix(prefix.size());const auto separator=text.find(':');
    if(separator==text.npos)return {};
    std::size_t size{};const auto parsed=std::from_chars(text.data(),text.data()+separator,size);
    if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+separator||size==0)return {};
    text.remove_prefix(separator+1);if(size>text.size())return {};
    const auto side=text.substr(size);
    if(side!=":side:1"&&side!=":side:-1")return {};
    auto result=ref;result.semantic_key.resize(ref.semantic_key.size()-side.size());
    result.semantic_key+=side==":side:1"?":side:-1":":side:1";
    return result;
}
std::optional<Point2> cylinder_diameter_offset(const MeasurementCurve& first,
    const MeasurementCurve& second,const ProjectionCamera& camera) {
    // These references are emitted only for exact rotational surface contours.
    // Parallel, separated 3D generators of the same face certify a cylinder;
    // cone generators converge and torus contours are curved. Never infer a
    // diameter from arbitrary parallel drawing lines or triangle silhouettes.
    if(!first.line||!second.line||first.points.size()<2||second.points.size()<2)return {};
    const auto a=kernel::dimension_unit(kernel::dimension_sub(first.points.back(),first.points.front()));
    const auto b=kernel::dimension_unit(kernel::dimension_sub(second.points.back(),second.points.front()));
    const auto cross=kernel::dimension_cross(a,b);
    if(kernel::dimension_dot(a,a)<.5||kernel::dimension_dot(b,b)<.5||kernel::dimension_dot(cross,cross)>1e-24)return {};
    const auto delta=kernel::dimension_sub(second.points.front(),first.points.front());
    const auto offset=kernel::dimension_sub(delta,kernel::dimension_scale(a,kernel::dimension_dot(delta,a)));
    const double diameter=std::sqrt(kernel::dimension_dot(offset,offset));
    if(diameter<1e-9||length(project(a,camera))<1e-9||
        std::abs(kernel::dimension_dot(offset,camera.depth))>diameter*1e-10)return {};
    return project(offset,camera);
}
bool circular_projection(const MeasurementCircle& circle,const ProjectionCamera& camera) {
    return std::abs(kernel::dimension_dot(circle.normal,camera.depth))>1-1e-7;
}
std::optional<MeasurementCircle> circle_geometry(const std::vector<kernel::Vec3> &points) {
    if (points.size() < 5)
        return {};
    const auto a = points.front();
    auto b = a, c = a;
    double distance = 0, area = 0;
    for (auto p : points) {
        const auto v = kernel::dimension_sub(p, a);
        const auto d = kernel::dimension_dot(v, v);
        if (d > distance) {
            distance = d;
            b = p;
        }
    }
    const auto u = kernel::dimension_sub(b, a);
    for (auto p : points) {
        auto n = kernel::dimension_cross(u, kernel::dimension_sub(p, a));
        const auto d = kernel::dimension_dot(n, n);
        if (d > area) {
            area = d;
            c = p;
        }
    }
    if (area < 1e-16 * distance * distance || distance < 1e-18)
        return {};
    const auto v = kernel::dimension_sub(c, a), n = kernel::dimension_cross(u, v);
    const auto center = kernel::dimension_add(
        a, kernel::dimension_scale(
               kernel::dimension_add(
                   kernel::dimension_scale(kernel::dimension_cross(v, n), kernel::dimension_dot(u, u)),
                   kernel::dimension_scale(kernel::dimension_cross(n, u), kernel::dimension_dot(v, v))),
               1 / (2 * area)));
    const auto normal = kernel::dimension_unit(n), radial = kernel::dimension_sub(a, center);
    const auto radius = std::sqrt(kernel::dimension_dot(radial, radial));
    const double tolerance = std::max(1e-7, radius * 1e-7);
    for (auto p : points) {
        const auto delta = kernel::dimension_sub(p, center);
        if (std::abs(kernel::dimension_dot(delta, normal)) > tolerance ||
            std::abs(std::sqrt(kernel::dimension_dot(delta, delta)) - radius) > tolerance)
            return {};
    }
    return MeasurementCircle{center, normal, kernel::dimension_unit(radial), radius};
}
Point2 point_at(const ProjectedMeasurementCurve &c, double t) {
    if (c.points.empty())
        return {};
    if (c.points.size() == 1)
        return c.points[0];
    if (c.center && std::abs(c.sweep) > 1e-12)
        return add(*c.center,
                   add(mul(c.cosine_axis, std::cos(t * c.sweep)), mul(c.sine_axis, std::sin(t * c.sweep))));
    if (c.parameters.size() == c.points.size()) {
        for (std::size_t i = 1; i < c.parameters.size(); ++i)
            if (t <= c.parameters[i] || i + 1 == c.parameters.size()) {
                const auto span = c.parameters[i] - c.parameters[i - 1];
                return add(c.points[i - 1], mul(sub(c.points[i], c.points[i - 1]),
                                                span > 1e-15 ? (t - c.parameters[i - 1]) / span : 0.));
            }
    }
    std::vector<double> spans;
    double total = 0;
    for (std::size_t i = 1; i < c.points.size(); ++i) {
        total += length(sub(c.points[i], c.points[i - 1]));
        spans.push_back(total);
    }
    if (total < 1e-12)
        return c.points.front();
    const auto target = std::clamp(t, 0., 1.) * total;
    for (std::size_t i = 0; i < spans.size(); ++i)
        if (target <= spans[i] || i + 1 == spans.size()) {
            const auto previous = i ? spans[i - 1] : 0.;
            const auto value =
                add(c.points[i], mul(sub(c.points[i + 1], c.points[i]),
                                     (target - previous) / std::max(1e-15, spans[i] - previous)));
            if (c.circular && c.center)
                return add(*c.center, mul(unit(sub(value, *c.center)), length(c.cosine_axis)));
            return value;
        }
    return c.points.back();
}
double parameter_at(const ProjectedMeasurementCurve &c, Point2 point) {
    if(c.center&&!c.line&&straight_support(&c)&&std::abs(c.sweep)>1e-12) {
        const auto u=straight_direction(&c);
        const double a=dot(c.cosine_axis,u),b=dot(c.sine_axis,u);
        const double phase=std::atan2(b,a),angle=std::acos(std::clamp(dot(sub(point,*c.center),u)/std::hypot(a,b),-1.,1.));
        double best=std::numeric_limits<double>::infinity(),parameter=0;
        for(const double sign:{1.,-1.})for(int turn=-2;turn<=2;++turn) {
            const double t=std::clamp((phase+sign*angle+2*pi*turn)/c.sweep,0.,1.);
            const double distance=length(sub(point_at(c,t),point));
            if(distance<best){best=distance;parameter=t;}
        }
        return parameter;
    }
    double total = 0, best = std::numeric_limits<double>::infinity(), result = 0, passed = 0;
    for (std::size_t i = 1; i < c.points.size(); ++i)
        total += length(sub(c.points[i], c.points[i - 1]));
    for (std::size_t i = 1; i < c.points.size(); ++i) {
        const auto v = sub(c.points[i], c.points[i - 1]);
        const double l = length(v);
        if (l < 1e-12)
            continue;
        const double t = std::clamp(dot(sub(point, c.points[i - 1]), v) / (l * l), 0., 1.);
        const double distance = length(sub(point, add(c.points[i - 1], mul(v, t))));
        if (distance < best) {
            best = distance;
            result = c.parameters.size() == c.points.size()
                         ? c.parameters[i - 1] + t * (c.parameters[i] - c.parameters[i - 1])
                         : (passed + t * l) / std::max(1e-12, total);
        }
        passed += l;
    }
    return result;
}
double contact_parameter(const ProjectedMeasurementCurve& c,Point2 point) {
    // A true projected circle has an exact radial closest point. Interpolating
    // its displayed chords first introduces a cursor-dependent angular error.
    // Keep noncircular and foreshortened curves on their established path.
    if(!c.circular||!c.center||std::abs(c.sweep)<1e-12)return parameter_at(c,point);
    const double a=dot(c.cosine_axis,c.cosine_axis),b=dot(c.sine_axis,c.sine_axis);
    if(a<=1e-18||std::abs(a-b)>1e-12*std::max(a,b)||
        std::abs(dot(c.cosine_axis,c.sine_axis))>1e-12*std::max(a,b))return parameter_at(c,point);
    const auto delta=sub(point,*c.center);if(dot(delta,delta)<=1e-24)return parameter_at(c,point);
    const double angle=std::atan2(dot(delta,c.sine_axis)/b,dot(delta,c.cosine_axis)/a);
    double best=std::numeric_limits<double>::infinity(),parameter=0;
    for(int turn=-2;turn<=2;++turn) {
        const double t=std::clamp((angle+2*pi*turn)/c.sweep,0.,1.);
        const auto difference=sub(point_at(c,t),point);const double distance=dot(difference,difference);
        if(distance<best){best=distance;parameter=t;}
    }
    return parameter;
}
bool on_arc(const ProjectedMeasurementCurve &c, Point2 p) {
    if(!c.line)if(const auto support=straight_support(&c)) {
        const auto u=straight_direction(&c);const auto delta=sub(p,support->first);
        return std::abs(cross(delta,u))<1e-7&&dot(delta,u)>=-1e-7&&dot(sub(p,support->second),u)<=1e-7;
    }
    if (!c.center || c.points.size() < 3)
        return true;
    const double det = cross(c.cosine_axis, c.sine_axis);
    if (std::abs(det) < 1e-16)
        return false;
    const auto angle = [&](Point2 q) {
        const auto d = sub(q, *c.center);
        return std::atan2(cross(c.cosine_axis, d) / det, cross(d, c.sine_axis) / det);
    };
    const double wanted = angle(p);
    double accumulated = 0, previous = angle(c.points[0]);
    const double start = previous;
    for (std::size_t i = 1; i < c.points.size(); ++i) {
        double next = angle(c.points[i]), delta = std::remainder(next - previous, 2 * pi);
        accumulated += delta;
        previous = next;
    }
    if (std::abs(accumulated) > 2 * pi - 1e-5)
        return true;
    double relative = std::remainder(wanted - start, 2 * pi);
    if (accumulated > 0 && relative < -1e-7)
        relative += 2 * pi;
    if (accumulated < 0 && relative > 1e-7)
        relative -= 2 * pi;
    return accumulated >= 0 ? relative >= -1e-6 && relative <= accumulated + 1e-6
                            : relative <= 1e-6 && relative >= accumulated - 1e-6;
}
std::optional<Point2> conic_coordinates(const ProjectedMeasurementCurve &c, Point2 p) {
    if (!c.center)
        return {};
    const auto v = sub(p, *c.center);
    const auto det = cross(c.cosine_axis, c.sine_axis);
    if (std::abs(det) < 1e-15)
        return {};
    return Point2{cross(v, c.sine_axis) / det, cross(c.cosine_axis, v) / det};
}

// Split a degree <= 4 polynomial into monotone intervals at the roots of
// its derivative. This also retains double roots (tangent conic contacts).
std::vector<double> polynomial_roots(std::vector<double> coefficients) {
    std::vector<double> roots;
    double scale = 0;
    for (auto c : coefficients)
        scale = std::max(scale, std::abs(c));
    if (scale == 0)
        return roots;
    while (coefficients.size() > 1 && std::abs(coefficients.back()) < scale * 1e-13)
        coefficients.pop_back();
    if (coefficients.size() < 2)
        return roots;
    if (coefficients.size() == 2)
        return {-coefficients[0] / coefficients[1]};
    const auto value = [&](double x) {
        double sum = 0;
        for (auto i = coefficients.rbegin(); i != coefficients.rend(); ++i)
            sum = sum * x + *i;
        return sum;
    };
    std::vector<double> derivative;
    for (std::size_t i = 1; i < coefficients.size(); ++i)
        derivative.push_back(i * coefficients[i]);
    auto extrema = polynomial_roots(derivative);
    double bound = 1;
    for (std::size_t i = 0; i + 1 < coefficients.size(); ++i)
        bound = std::max(bound, 1 + std::abs(coefficients[i] / coefficients.back()));
    std::vector<double> cuts{-bound};
    for (auto x : extrema)
        if (x > -bound && x < bound)
            cuts.push_back(x);
    cuts.push_back(bound);
    std::ranges::sort(cuts);
    const auto append = [&](double x) {
        if (std::ranges::none_of(
                roots, [&](double p) { return std::abs(p - x) < 1e-9 * std::max(1., std::abs(x)); }))
            roots.push_back(x);
    };
    for (auto x : cuts)
        if (std::abs(value(x)) < scale * 1e-10)
            append(x);
    for (std::size_t i = 1; i < cuts.size(); ++i) {
        double low = cuts[i - 1], high = cuts[i], left = value(low), right = value(high);
        if ((left < 0) == (right < 0))
            continue;
        for (int step = 0; step < 90; ++step) {
            const double middle = low + (high - low) * .5, m = value(middle);
            if ((m < 0) == (left < 0)) {
                low = middle;
                left = m;
            } else
                high = middle;
        }
        append((low + high) * .5);
    }
    std::ranges::sort(roots);
    return roots;
}
// Keys borrow only from the prepared curves and the immutable measurement
// packet retained by PickPreparation. A lookup can use a temporary ancestor.
struct PickKey {
    std::string_view owner, semantic, path;
    explicit PickKey(const kernel::EdgeReference& ref)
        : owner(ref.owner_id), semantic(ref.semantic_key), path(ref.instance_path.get()) {}
    bool operator==(const PickKey&) const = default;
};
struct PickHash {
    std::size_t operator()(const PickKey& key) const {
        const std::hash<std::string_view> hash;
        return (hash(key.owner)*31+hash(key.semantic))*31+hash(key.path);
    }
    std::size_t operator()(const DimensionAttachment& a) const {
        return (*this)(PickKey(a.reference))*31+std::hash<double>{}(a.parameter)+static_cast<unsigned>(a.kind);
    }
};
struct PickSource {
    const ProjectedMeasurementCurve* curve{};
    const MeasurementPoint* point{};
    bool displayed{};
    std::vector<const ProjectedEdge*> edges;
};
using PickSources=std::unordered_map<PickKey,PickSource,PickHash>;

const MeasurementPoint* find_point(const DrawingView& view,const kernel::EdgeReference& ref,const PickSources* sources) {
    if(sources) {
        const auto found=sources->find(PickKey(ref));
        return found==sources->end()?nullptr:found->second.point;
    }
    const auto& points=view.measurement_geometry->points;
    const auto found=std::ranges::find(points,ref,&MeasurementPoint::source);
    return found==points.end()?nullptr:&*found;
}
const ProjectedMeasurementCurve *find_curve(const std::vector<ProjectedMeasurementCurve> &curves,
                                            const kernel::EdgeReference &ref, const PickSources* sources=nullptr) {
    if(sources) {
        const auto found=sources->find(PickKey(ref));
        return found==sources->end()?nullptr:found->second.curve;
    }
    const auto i = std::ranges::find(curves, ref, &ProjectedMeasurementCurve::source);
    return i == curves.end() ? nullptr : &*i;
}
std::optional<Point2> resolve(const DrawingView &view, const std::vector<ProjectedMeasurementCurve> &curves,
                              const DimensionAttachment &a, Point2 direction, const PickSources* sources=nullptr) {
    if (!a.reference.valid())
        return {};
    if (a.kind == DimensionAttachmentKind::Point) {
        const auto* p=find_point(view,a.reference,sources);
        return p ? std::optional(project(p->position,view.camera)) : std::nullopt;
    }
    const auto *curve = find_curve(curves, a.reference, sources);
    if (!curve || curve->points.empty())
        return {};
    switch (a.kind) {
    case DimensionAttachmentKind::CurvePoint:
        return point_at(*curve, a.parameter);
    case DimensionAttachmentKind::Line:
        if (straight_support(curve))
            return point_at(*curve, a.parameter);
        return {};
    case DimensionAttachmentKind::Center:
        return curve->center;
    case DimensionAttachmentKind::Tangent: {
        if (!curve->center)
            return {};
        const double x = dot(curve->cosine_axis, direction), y = dot(curve->sine_axis, direction),
                     norm = std::hypot(x, y);
        if (norm < 1e-10)
            return {};
        auto p = add(*curve->center,
                     mul(add(mul(curve->cosine_axis, x / norm), mul(curve->sine_axis, y / norm)), a.side));
        return on_arc(*curve, p) ? std::optional(p) : std::nullopt;
    }
    case DimensionAttachmentKind::Intersection: {
        const auto *other = find_curve(curves, a.other_reference, sources);
        if (!other)
            return {};
        auto points = dimension_intersections(*curve, *other);
        if (points.empty())
            return {};
        const auto selected = std::ranges::min_element(points, [&](const auto &x, const auto &y) {
            return std::abs(x.second - a.parameter) < std::abs(y.second - a.parameter);
        });
        return selected->first;
    }
    default:
        return {};
    }
}
} // namespace
std::optional<AxisCrossStroke> measurement_axis_cross_stroke(const kernel::EdgeReference& ref) {
    const auto parent=axis_cross_parent(ref);return parent?std::optional{parent->second}:std::nullopt;
}
std::optional<std::pair<Point2,Point2>> measurement_line_support(const ProjectedMeasurementCurve& curve) {
    return straight_support(&curve);
}
namespace {
// Resolution already knows the authored references. Project just these
// supports from the complete measurement packet, even when occluded.
// The picker still needs the entire ordered candidate set.
struct MeasurementSupports {
    std::set<decltype(key(kernel::EdgeReference{})),std::less<>> references;
    void add(const kernel::EdgeReference& ref) {
        if(!ref.valid())return;
        references.insert(key(ref));
        if(const auto opposite=opposite_contour(ref))references.insert(key(*opposite));
        if(const auto parent=axis_cross_parent(ref))references.insert(key(parent->first));
    }
    void add(const DimensionAttachment& attachment) {
        add(attachment.reference);
        add(attachment.other_reference);
    }
    bool contains(const kernel::EdgeReference& ref) const {
        return references.contains(std::tie(ref.owner_id,ref.semantic_key,ref.instance_path));
    }
};
std::vector<ProjectedMeasurementCurve> project_measurement_curves(const DrawingView&,const MeasurementSupports*);
std::vector<ProjectedMeasurementCurve> dimension_curves(const DrawingView& view,const DrawingDimension& dimension) {
    MeasurementSupports supports;
    for(const auto& attachment:dimension.attachments)supports.add(attachment);
    supports.add(dimension.parallel_reference);
    if(dimension.symmetry_axis)supports.add(*dimension.symmetry_axis);
    return project_measurement_curves(view,&supports);
}
} // namespace
DrawingDimensionKind automatic_dimension_kind(const DrawingView& view,const DimensionAttachment& first,
                                               const DimensionAttachment* second,int decimal_places) {
    MeasurementSupports supports;
    supports.add(first);
    if(second)supports.add(*second);
    const auto curves=project_measurement_curves(view,&supports);
    const auto* a=find_curve(curves,first.reference);
    if(!second&&first.kind==DimensionAttachmentKind::CurvePoint&&a&&a->circular&&!straight_support(a))
        return std::abs(a->sweep)>=2*pi-1e-7?DrawingDimensionKind::Diameter:DrawingDimensionKind::Radius;
    if(second&&first.kind==DimensionAttachmentKind::Line&&second->kind==DimensionAttachmentKind::Line) {
        const auto* b=find_curve(curves,second->reference);
        if(straight_support(a)&&straight_support(b)&&!parallel_dimension_supports(a,b,decimal_places))
            return DrawingDimensionKind::Angular;
    }
    return DrawingDimensionKind::Linear;
}
std::shared_ptr<const MeasurementGeometry> share_measurement_geometry(MeasurementGeometry data) {
    static std::mutex mutex;
    static std::vector<std::weak_ptr<const MeasurementGeometry>> shared;
    const std::lock_guard lock(mutex);
    std::erase_if(shared,[](const auto& item){return item.expired();});
    for(const auto& item:shared)if(const auto value=item.lock();value&&*value==data)return value;
    auto value=std::make_shared<const MeasurementGeometry>(std::move(data));
    shared.push_back(value);
    return value;
}

kernel::ViewerMesh drawing_profile_mesh(const kernel::ViewerMesh& mesh,const ProjectionCamera& camera) {
    detail::ProjectionProfiles inputs;
    return detail::profile_mesh(mesh,camera,inputs);
}

kernel::ViewerMesh detail::profile_mesh(const kernel::ViewerMesh& mesh,const ProjectionCamera& camera,
                                        ProjectionProfiles& inputs) {
    const auto started=std::chrono::steady_clock::now();
    const auto stamp=[&](const char* stage) {
        if(std::getenv("ZIMA_DRAWING_PROFILE_NATIVE"))
            std::fprintf(stderr,"drawing profiles %s %.3f ms\n",stage,
                std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    };
    auto result=mesh;
    stamp("copy");
    // An edge-on circular rim must reach its analytic extrema even when its
    // display samples miss the quarter turns. Otherwise adjacent exact cone
    // generators stop at the true rim while the sampled rim leaves a gap.
    const auto complete_circle=[&](kernel::ViewerEdge& edge) {
        if(edge.parameter_seam||edge.construction||edge.overlay||edge.points.size()<5)return;
        const auto circle=circle_geometry(edge.points);
        if(!circle||std::abs(kernel::dimension_dot(circle->normal,camera.depth))>1e-9)return;
        const auto axis=kernel::dimension_unit(kernel::dimension_cross(circle->normal,camera.depth));
        const auto y=kernel::dimension_cross(circle->normal,circle->radial);
        const auto angle=[&](kernel::Vec3 p){const auto d=kernel::dimension_sub(p,circle->center);return std::atan2(kernel::dimension_dot(d,y),kernel::dimension_dot(d,circle->radial));};
        const auto original=edge.points;edge.points.clear();
        auto directions=edge.edge_treatment_side_directions;
        for(auto& side:edge.edge_treatment_side_directions)if(side.size()==original.size())side.clear();
        for(std::size_t i=0;i<original.size();++i) {
            if(i) {
                const double start=angle(original[i-1]),span=std::remainder(angle(original[i])-start,2*pi);
                std::vector<std::pair<double,kernel::Vec3>> additions;
                for(const int sign:{-1,1}) {
                    const auto p=kernel::dimension_add(circle->center,kernel::dimension_scale(axis,sign*circle->radius));
                    const double offset=std::remainder(angle(p)-start,2*pi),t=std::abs(span)>1e-12?offset/span:-1;
                    if(t>1e-10&&t<1-1e-10)additions.emplace_back(t,p);
                }
                std::ranges::sort(additions,{},&std::pair<double,kernel::Vec3>::first);
                for(const auto& [t,p]:additions) {
                    edge.points.push_back(p);
                    for(std::size_t side=0;side<directions.size();++side)if(directions[side].size()==original.size())
                        edge.edge_treatment_side_directions[side].push_back(kernel::dimension_add(kernel::dimension_scale(directions[side][i-1],1-t),kernel::dimension_scale(directions[side][i],t)));
                }
            }
            edge.points.push_back(original[i]);
            for(std::size_t side=0;side<directions.size();++side)if(directions[side].size()==original.size())edge.edge_treatment_side_directions[side].push_back(directions[side][i]);
        }
    };
    for(auto& edge:result.edges)complete_circle(edge);
    for(auto& edge:result.original_references.edges)complete_circle(edge);
    stamp("circular extrema");
    using FaceKey=ProjectionProfiles::FaceKey;
    const auto face_key=[](const auto& face){return FaceKey{face.owner_id,face.semantic_key,face.instance_path};};
    std::call_once(inputs.prepared,[&] {
        auto& surfaces=inputs.surfaces;
        auto& boundaries=inputs.boundaries;
        surfaces.clear();boundaries.clear();
        const auto original_faces=detail::face_records(mesh.original_references.triangle_references);
        inputs.faces=detail::face_records(mesh.triangle_references);
        const auto& model_faces=inputs.faces;
        for(const kernel::FaceReference& face:original_faces)if(face.surface)surfaces.try_emplace(face_key(face),face.surface);
        for(const kernel::FaceReference& face:model_faces)if(face.surface)surfaces[face_key(face)]=face.surface;
        // A calculated face support can also be owned by its exact boundary
        // adjacency. Native drawing packets retain that analytic metadata even
        // when the display triangles share a compact face-reference table.
        for(const auto* edges:{&mesh.original_references.edges,&mesh.edges})
            for(const auto& edge:*edges)for(const auto& face:edge.edge_treatment_side_references)
                if(face.surface)surfaces.try_emplace(face_key(face),face.surface);
        for(const kernel::FaceReference& face:original_faces)if(face.contour_surface)surfaces[face_key(face)]=face.contour_surface;
        for(const auto& edge:mesh.original_references.edges)for(const auto& face:edge.edge_treatment_side_references)
            if(face.contour_surface)surfaces[face_key(face)]=face.contour_surface;
        for(const kernel::FaceReference& face:model_faces)if(face.contour_surface)surfaces[face_key(face)]=face.contour_surface;
        for(const auto& edge:mesh.edges)for(const auto& face:edge.edge_treatment_side_references)
            if(face.contour_surface)surfaces[face_key(face)]=face.contour_surface;
        stamp("surface map");
        const auto inherit_surface=[&](const auto& face) {
            auto current=face_key(face);
            for(unsigned depth=0;depth<64&&!surfaces.contains(face_key(face));++depth) {
                const auto parent=kernel::boolean_face_parent(std::get<1>(current));if(!parent)break;
                current={parent->first,parent->second,face.instance_path};
                if(const auto source=surfaces.find(current);source!=surfaces.end())surfaces.emplace(face_key(face),source->second);
            }
        };
        // Exact Boolean fragments retain their native supporting surface through
        // explicit persisted ancestry. The contour still belongs to the fragment.
        for(const kernel::FaceReference& face:model_faces)inherit_surface(face);
        for(const auto& edge:mesh.edges)for(const auto& face:edge.edge_treatment_side_references)inherit_surface(face);
        for(const auto& edge:mesh.edges)if(!edge.parameter_seam)
            for(const auto& face:edge.edge_treatment_side_references)boundaries[face_key(face)].push_back(&edge);
        std::set<FaceKey> seen;
        std::erase_if(inputs.faces,[&](const kernel::FaceReference& face){
            const kernel::EdgeReference reference{face.owner_id,face.semantic_key,face.instance_path};
            return !reference.valid()||!seen.insert(key(reference)).second||!surfaces.contains(face_key(face));
        });
    });
    const auto& surfaces=inputs.surfaces;
    const auto& boundaries=inputs.boundaries;
    stamp("surface ancestry and boundaries");
    // A clipped cone needs only its own native face samples. Retain their
    // original order and exact identity, including the occurrence path, rather
    // than scanning every triangle of the Assembly for each trimming plane.
    std::optional<std::map<FaceKey,std::vector<std::size_t>>> face_triangles;
    const auto triangles_for=[&](const auto& face)->const std::vector<std::size_t>& {
        if(!face_triangles) {
            face_triangles.emplace();
            const auto& faces=mesh.triangle_references;
            for(std::size_t i=0;i<faces.size();) {
                const auto& record=faces[i];
                auto& indices=(*face_triangles)[face_key(record)];
                do {indices.push_back(i++);} while(i<faces.size() && &faces[i]==&record);
            }
        }
        return face_triangles->at(face_key(face));
    };
    for(const kernel::FaceReference& face:inputs.faces) {
        const kernel::EdgeReference reference{face.owner_id,face.semantic_key,face.instance_path};
        const auto& surface=*surfaces.at(face_key(face));
        const auto adjacent_edges=[&]() -> const std::vector<const kernel::ViewerEdge*>& {
            static const std::vector<const kernel::ViewerEdge*> empty;
            const auto found=boundaries.find(face_key(face));
            return found==boundaries.end()?empty:found->second;
        };
        const bool torus=surface.kind==kernel::SurfaceGeometry::Kind::Torus;
        const bool cylinder=surface.kind==kernel::SurfaceGeometry::Kind::Cylinder;
        if(!torus&&!cylinder&&surface.kind!=kernel::SurfaceGeometry::Kind::Cone)continue;
        // Meridian contours are circular only when the rotational axis lies
        // in the drawing plane. Cylinder generators remain exact straight
        // lines in every non-axial view, including oblique shaft views.
        const double alignment=std::abs(kernel::dimension_dot(surface.axis,camera.depth));
        if(cylinder?kernel::dimension_dot(kernel::dimension_cross(surface.axis,camera.depth),
            kernel::dimension_cross(surface.axis,camera.depth))<=1e-24:alignment>1e-9)continue;
        if(cylinder&&surface.radius>1e-9&&surface.axial_max-surface.axial_min>1e-9) {
            // A trimmed cylinder may not have two complete circular rims.
            // Preserve its exact line supports for diameter and linear dimensions;
            // these are not display edges or selectable endpoints. The projection
            // binds only actual silhouette fragments of this same analytic face.
            const auto transverse=kernel::dimension_unit(kernel::dimension_cross(surface.axis,camera.depth));
            for(const int side:{1,-1}) {
                kernel::ViewerEdge support;support.reference=detail::cylinder_diameter_reference(face,side);
                support.edge_treatment_side_references={face};
                for(const double t:{surface.axial_min,surface.axial_max})support.points.push_back(kernel::dimension_add(surface.origin,
                    kernel::dimension_add(kernel::dimension_scale(transverse,side*surface.radius),kernel::dimension_scale(surface.axis,t))));
                result.original_references.edges.push_back(std::move(support));
            }
        }
        const double slope=surface.kind==kernel::SurfaceGeometry::Kind::Cone?std::tan(surface.semi_angle):0.;
        if(torus&&(!surface.complete_profile||surface.radius<=surface.minor_radius||
            std::floor((surface.v_min+pi/2+1e-9)/pi)!=std::floor((surface.v_max+pi/2-1e-9)/pi)))continue;
        std::vector<std::pair<kernel::Vec3,kernel::Vec3>> clipping_planes;
        std::optional<double> cone_angle_origin;
        double cone_angle_min=0,cone_angle_max=0;
        double profile_min=surface.axial_min,profile_max=surface.axial_max;
        if(!torus) {
            // Only a complete rotational band bounded by its two exact circular
            // rims is rectangular in parameter space. Reject cut/holed bands.
            std::set<decltype(key(reference))> seen_edges;unsigned rings=0;bool complete=true;
            std::vector<double> rim_positions;
            for(const auto* pointer:adjacent_edges()) {
                const auto& edge=*pointer;
                if(!edge.reference.valid()){complete=false;continue;}
                if(!seen_edges.insert(key(edge.reference)).second)continue;
                const auto circle=circle_geometry(edge.points);
                if(!circle||kernel::dimension_dot(kernel::dimension_sub(edge.points.front(),edge.points.back()),kernel::dimension_sub(edge.points.front(),edge.points.back()))>1e-14||
                    std::abs(kernel::dimension_dot(circle->normal,surface.axis))<1-1e-9)complete=false;
                if(circle) {
                    const auto delta=kernel::dimension_sub(circle->center,surface.origin);
                    const double axial=kernel::dimension_dot(delta,surface.axis);
                    const auto off=kernel::dimension_sub(delta,kernel::dimension_scale(surface.axis,axial));
                    if(kernel::dimension_dot(off,off)>1e-14||std::abs(circle->radius-surface.radius-axial*slope)>1e-7)complete=false;
                    rim_positions.push_back(axial);
                }
                ++rings;
            }
            if(complete&&rings==2&&rim_positions.size()==2) {
                // The current circular trimming rims own the finite band.
                // A support inherited from the pre-Fillet cylinder can retain
                // its original axial range, including after native reopening.
                profile_min=std::min(rim_positions[0],rim_positions[1]);
                profile_max=std::max(rim_positions[0],rim_positions[1]);
                complete=profile_max-profile_min>1e-9;
            }
            if(!complete||rings!=2) {
                // A convex planar trim (for example a hexagonal bolt head)
                // clips the exact cone generators with exact native planes.
                // Tessellation certifies the retained half-space only; it never
                // supplies the contour positions or approximates the angle.
                bool certified=!adjacent_edges().empty();
                for(const auto* boundary:adjacent_edges()) {
                    std::optional<std::pair<kernel::Vec3,kernel::Vec3>> plane;
                    for(const auto& adjacent:boundary->edge_treatment_side_references) {
                        if(face_key(adjacent)==face_key(face))continue;
                        const auto it=surfaces.find(face_key(adjacent));
                        const auto support=adjacent.surface?adjacent.surface:(it==surfaces.end()?nullptr:it->second);
                        if(support&&support->kind==kernel::SurfaceGeometry::Kind::Plane)
                            plane=std::pair{support->origin,support->axis};
                    }
                    if(!plane)if(const auto circle=circle_geometry(boundary->points))
                        if(std::abs(kernel::dimension_dot(circle->normal,surface.axis))>1-1e-9)
                            plane=std::pair{circle->center,surface.axis};
                    if(!plane&&boundary->points.size()>=2) {
                        const auto delta=kernel::dimension_sub(boundary->points.back(),boundary->points.front());
                        const auto radial=kernel::dimension_sub(boundary->points.front(),surface.origin);
                        const auto normal=kernel::dimension_unit(kernel::dimension_cross(surface.axis,radial));
                        if(kernel::dimension_dot(delta,delta)>1e-18&&kernel::dimension_dot(normal,normal)>.5&&std::abs(kernel::dimension_dot(delta,normal))<1e-9&&
                           std::ranges::all_of(boundary->points,[&](auto p){
                               const auto cross=kernel::dimension_cross(delta,kernel::dimension_sub(p,boundary->points.front()));
                               return kernel::dimension_dot(cross,cross)<1e-16*std::max(1.,kernel::dimension_dot(delta,delta));
                           }))plane=std::pair{surface.origin,normal};
                    }
                    if(!plane){certified=false;break;}
                    double low=0,high=0;
                    for(const auto i:triangles_for(face)) {
                        kernel::Vec3 center{};
                        for(unsigned corner=0;corner<3;++corner)center=kernel::dimension_add(center,mesh.vertices[mesh.triangles[i*3+corner]]);
                        center=kernel::dimension_scale(center,1./3);
                        // Classify face interiors. Tessellated boundary vertices
                        // can straddle their exact native trimming plane.
                        const double value=kernel::dimension_dot(kernel::dimension_sub(center,plane->first),plane->second);
                        low=std::min(low,value);high=std::max(high,value);
                    }
                    if((low < -1e-7&&high > 1e-7)||(low>=-1e-7&&high<=1e-7)){certified=false;break;}
                    if(high<=1e-7)plane->second=kernel::dimension_scale(plane->second,-1);
                    clipping_planes.push_back(*plane);
                }
                if(!certified)continue;
                const auto y=kernel::dimension_cross(surface.axis,surface.radial);
                for(const auto i:triangles_for(face))
                    for(unsigned corner=0;corner<3;++corner) {
                        const auto delta=kernel::dimension_sub(mesh.vertices[mesh.triangles[i*3+corner]],surface.origin);
                        const double angle=std::atan2(kernel::dimension_dot(delta,y),kernel::dimension_dot(delta,surface.radial));
                        if(!cone_angle_origin)cone_angle_origin=angle;
                        const double relative=std::remainder(angle-*cone_angle_origin,2*pi);
                        cone_angle_min=std::min(cone_angle_min,relative);cone_angle_max=std::max(cone_angle_max,relative);
                    }
                // A planar trim can intersect opposite rotational sectors.
                // Certify the fragment's local angular sector before emitting a
                // generator; the exact planes still determine both endpoints.
                if(!cone_angle_origin||cone_angle_max-cone_angle_min>=pi-1e-9)continue;
            }
        }
        const auto transverse=kernel::dimension_unit(kernel::dimension_cross(surface.axis,camera.depth));
        for(const int side:{1,-1}) {
            const auto radial=kernel::dimension_scale(transverse,side);
            if(cone_angle_origin) {
                const auto y=kernel::dimension_cross(surface.axis,surface.radial);
                const double angle=std::atan2(kernel::dimension_dot(radial,y),kernel::dimension_dot(radial,surface.radial));
                const double relative=std::remainder(angle-*cone_angle_origin,2*pi);
                if(relative<cone_angle_min-1e-9||relative>cone_angle_max+1e-9)continue;
            }
            kernel::ViewerEdge edge;
            edge.reference={face.owner_id,"drawing-contour:"+std::to_string(face.semantic_key.size())+":"+face.semantic_key+":side:"+std::to_string(side),face.instance_path};
            edge.edge_treatment_side_references={face};
            if(torus) {
                const auto center=kernel::dimension_add(surface.origin,kernel::dimension_scale(radial,surface.radius));
                const auto at=[&](double t,double weight=1.) {
                    return kernel::dimension_add(center,kernel::dimension_scale(kernel::dimension_add(
                        kernel::dimension_scale(radial,std::cos(t)),kernel::dimension_scale(surface.axis,std::sin(t))),surface.minor_radius/weight));
                };
                const auto span=surface.v_max-surface.v_min;
                const int pieces=std::max(1,static_cast<int>(std::ceil(span/(pi/2))));
                kernel::BSplineGeometry spline;spline.degree=2;spline.knots={0,0,0};
                spline.poles.push_back(at(surface.v_min));spline.weights.push_back(1);
                for(int i=0;i<pieces;++i) {
                    const double start=surface.v_min+span*i/pieces,end=surface.v_min+span*(i+1)/pieces,weight=std::cos((end-start)/2);
                    spline.poles.push_back(at((start+end)/2,weight));spline.weights.push_back(weight);
                    spline.poles.push_back(at(end));spline.weights.push_back(1);
                    if(i+1<pieces){spline.knots.push_back(i+1);spline.knots.push_back(i+1);}
                }
                spline.knots.insert(spline.knots.end(),3,pieces);spline.validate();edge.exact_spline=spline;
                const int samples=std::max(8,static_cast<int>(std::ceil(span*64/pi)));
                for(int i=0;i<=samples;++i)edge.points.push_back(at(surface.v_min+span*i/samples));
            }else {
                const auto start=kernel::dimension_add(surface.origin,kernel::dimension_scale(radial,surface.radius));
                const auto direction=kernel::dimension_add(surface.axis,kernel::dimension_scale(radial,slope));
                double low=profile_min,high=profile_max;
                for(const auto& [origin,normal]:clipping_planes) {
                    const double value=kernel::dimension_dot(kernel::dimension_sub(start,origin),normal);
                    const double rate=kernel::dimension_dot(direction,normal);
                    if(std::abs(rate)<1e-12){if(value < -1e-9){high=low;break;}continue;}
                    const double limit=-value/rate;
                    if(rate>0)low=std::max(low,limit);else high=std::min(high,limit);
                }
                if(high-low<=1e-9)continue;
                for(const double station:{low,high})edge.points.push_back(kernel::dimension_add(start,kernel::dimension_scale(direction,station)));
            }
            result.edges.push_back(std::move(edge));
        }
    }
    stamp("contours");
    return result;
}

void capture_measurement_geometry(DrawingView &view, const kernel::ViewerMesh &mesh) {
    MeasurementGeometry data;
    std::set<std::tuple<std::string, std::string, std::string>> seen;
    data.curves.reserve(std::max(mesh.original_references.edges.size(),mesh.edges.size()));
    for (const auto* edges : {&mesh.original_references.edges,&mesh.edges}) for (const auto &edge : *edges) {
        if (!edge.reference.valid() || edge.parameter_seam || edge.construction || edge.overlay ||
            edge.points.size() < 2)
            continue;
        if (!seen.insert(key(edge.reference)).second)
            continue;
        MeasurementCurve c;
        c.source = edge.reference;
        c.points = edge.points;
        c.circle = circle_geometry(c.points);
        const auto start = c.points.front(), axis = kernel::dimension_sub(c.points.back(), start);
        const double size = std::sqrt(kernel::dimension_dot(axis, axis));
        c.line =
            size > 1e-9 && std::ranges::all_of(c.points, [&](auto p) {
                auto cross = kernel::dimension_cross(axis, kernel::dimension_sub(p, start));
                return std::sqrt(kernel::dimension_dot(cross, cross)) <= size * std::max(1e-7, size * 1e-8);
            });
        data.curves.push_back(std::move(c));
    }
    seen.clear();
    for (const auto *points : {&mesh.original_references.points, &mesh.points})
        for (const auto &p : *points) {
            kernel::EdgeReference r{p.reference.owner_id, p.reference.semantic_key,
                                    p.reference.instance_path};
            if (r.valid() && seen.insert(key(r)).second)
                data.points.push_back({r, p.position});
        }
    view.measurement_geometry=share_measurement_geometry(std::move(data));
}
std::vector<ProjectedMeasurementCurve> projected_measurement_curves(const DrawingView &view) {
    return project_measurement_curves(view,nullptr);
}
namespace {
// A drag evaluates the same small set of supports repeatedly. Keep only
// indices into the last immutable packet on this thread. Never cache the
// projection itself: camera, annotations and dimension values can change.
std::vector<std::size_t> matching_curves(const std::shared_ptr<const MeasurementGeometry>& packet,
                                          const MeasurementSupports& supports) {
    struct Index {
        std::weak_ptr<const MeasurementGeometry> input;
        std::vector<std::size_t> indices;
    };
    thread_local Index index;
    const auto reference=[&](std::size_t i) {
        const auto& ref=packet->curves[i].source;
        return std::tie(ref.owner_id,ref.semantic_key,ref.instance_path);
    };
    if(index.input.lock()!=packet) {
        Index fresh;
        fresh.input=packet;
        fresh.indices.resize(packet->curves.size());
        for(std::size_t i=0;i<fresh.indices.size();++i)fresh.indices[i]=i;
        std::sort(fresh.indices.begin(),fresh.indices.end(),[&](auto a,auto b){return reference(a)<reference(b);});
        index=std::move(fresh);
    }
    std::vector<std::size_t> result;
    for(const auto& ref:supports.references) {
        auto i=std::lower_bound(index.indices.begin(),index.indices.end(),ref,
            [&](auto j,const auto& key){return reference(j)<key;});
        for(;i!=index.indices.end()&&reference(*i)==ref;++i)result.push_back(*i);
    }
    std::ranges::sort(result); // Resolve coincident sources in original document order.
    return result;
}
std::vector<ProjectedMeasurementCurve> project_measurement_curves(const DrawingView& view,const MeasurementSupports* supports) {
    std::vector<ProjectedMeasurementCurve> result;
    const auto& curves=view.measurement_geometry->curves;
    const bool indexed=supports&&curves.size()>=256;
    const auto indices=indexed?matching_curves(view.measurement_geometry,*supports):std::vector<std::size_t>{};
    const auto each_curve=[&](auto visit) {
        if(indexed) {
            for(auto i:indices)visit(curves[i]);
        } else for(const auto& curve:curves)if(!supports||supports->contains(curve.source))visit(curve);
    };
    std::map<decltype(key(kernel::EdgeReference{})),const MeasurementCurve*> contours;
    each_curve([&](const MeasurementCurve& curve) {
        if(curve.line&&(curve.source.semantic_key.starts_with("drawing-contour:")||
                        curve.source.semantic_key.starts_with(detail::cylinder_diameter_prefix)))
            contours.emplace(key(curve.source),&curve);
    });
    each_curve([&](const MeasurementCurve& curve) {
        ProjectedMeasurementCurve c;
        c.source = curve.source;
        c.line = curve.line;
        if(curve.line)if(const auto opposite=opposite_contour(curve.source))
            if(const auto found=contours.find(key(*opposite));found!=contours.end())
                c.diameter_offset=cylinder_diameter_offset(curve,*found->second,view.camera);
        double total = 0;
        c.parameters.push_back(0);
        for (std::size_t i = 0; i < curve.points.size(); ++i) {
            c.points.push_back(project(curve.points[i], view.camera));
            if (i) {
                const auto delta = kernel::dimension_sub(curve.points[i], curve.points[i - 1]);
                total += std::sqrt(kernel::dimension_dot(delta, delta));
                c.parameters.push_back(total);
            }
        }
        if (total > 1e-12)
            for (auto &t : c.parameters)
                t /= total;
        if (curve.circle) {
            const auto &circle = *curve.circle;
            c.center = project(circle.center, view.camera);
            const auto side = kernel::dimension_cross(circle.normal, circle.radial);
            double previous = 0;
            for (auto p : curve.points) {
                const auto delta = kernel::dimension_sub(p, circle.center);
                const double angle = std::atan2(kernel::dimension_dot(delta, side),
                                                kernel::dimension_dot(delta, circle.radial));
                c.sweep += std::remainder(angle - previous, 2 * pi);
                previous = angle;
            }
            c.cosine_axis = mul(project(circle.radial, view.camera), circle.radius);
            c.sine_axis = mul(project(kernel::dimension_cross(circle.normal, circle.radial), view.camera),
                              circle.radius);
            c.circular = circular_projection(circle,view.camera);
        }
        result.push_back(std::move(c));
    });

    for (const auto &item : view.model_annotations) {
        if(supports&&!supports->contains({item.source.owner_id,item.source.semantic_id,item.source.instance_path}))continue;
        if(circular_axis_annotation(item)&&!item.unresolved) {
            const auto& d=*item.model_dimension;
            ProjectedMeasurementCurve c;c.source={item.source.owner_id,item.source.semantic_id,item.source.instance_path};
            if(find_curve(result,c.source))continue;
            const auto u=kernel::dimension_unit(kernel::dimension_sub(d.witness_second,d.witness_first));
            const auto v=kernel::dimension_unit(kernel::dimension_cross(d.plane_normal,u));
            c.axis=true;c.center=project(d.witness_first,view.camera);c.sweep=2*pi;
            c.cosine_axis=mul(project(u,view.camera),d.value/2);
            c.sine_axis=mul(project(v,view.camera),d.value/2);
            c.circular=std::abs(kernel::dimension_dot(kernel::dimension_unit(d.plane_normal),view.camera.depth))>1-1e-7;
            const auto displayed=axis_annotation_geometry(view,item);
            if(displayed.curves.empty())continue;c.points=displayed.curves.front();
            for(std::size_t i=0;i<c.points.size();++i)c.parameters.push_back(double(i)/(c.points.size()-1));
            result.push_back(std::move(c));continue;
        }
        const auto axis=pitch_line_annotation(item)?pitch_line_endpoints(view,item):item.model_axis;
        if (origin_annotation(item.source) || item.kind != ModelAnnotationKind::Axis || !axis || item.unresolved)
            continue;
        ProjectedMeasurementCurve c;
        c.source = {item.source.owner_id, item.source.semantic_id, item.source.instance_path};
        if (!c.source.valid() || find_curve(result, c.source))
            continue;
        c.axis = true;
        c.points = {project((*axis)[0], view.camera),
                    project((*axis)[1], view.camera)};
        c.parameters = {0, 1};
        c.center = mul(add(c.points.front(), c.points.back()), .5);
        const auto displayed=axis_annotation_geometry(view,item);
        const bool cross=displayed.curves.size()==4;
        c.line = !cross&&length(sub(c.points.back(), c.points.front())) > 1e-9;
        result.push_back(std::move(c));
        if(cross)for(const auto stroke:{AxisCrossStroke::Horizontal,AxisCrossStroke::Vertical}) {
            const std::size_t first=stroke==AxisCrossStroke::Horizontal?0:2;
            ProjectedMeasurementCurve arm;
            arm.source=axis_cross_reference({item.source.owner_id,item.source.semantic_id,item.source.instance_path},stroke);
            arm.axis=true;arm.line=true;arm.center=displayed.center;
            arm.points={displayed.curves[first].back(),displayed.curves[first+1].back()};
            arm.parameters={0,1};result.push_back(std::move(arm));
        }
    }
    return result;
}
template<class Edges,class Annotations>
std::vector<std::vector<Point2>> reference_geometry(
    const DrawingView &view, const kernel::EdgeReference &ref,
    const Edges& edges,const Annotations& annotations) {
    const auto value=[](const auto& entry)->const auto& {
        if constexpr(std::is_pointer_v<std::decay_t<decltype(entry)>>)return *entry;
        else return entry;
    };
    std::vector<std::vector<Point2>> result;
    if (!ref.valid())
        return result;
    for (const auto &entry : edges) {const auto& edge=value(entry);
        if (inherited_edge(edge.source, ref) && !edge.hatch && (!edge.silhouette||edge.thread||ref.semantic_key.starts_with(detail::cylinder_diameter_prefix)) && drawing_edge_visible(view, edge))
            result.push_back(edge.points);
    }
    for (const auto &entry : annotations) {const auto& item=value(entry);
        if (!origin_annotation(item.source) && item.kind == ModelAnnotationKind::Axis && (item.model_axis||circular_axis_annotation(item)||pitch_line_annotation(item)) && item.visible && !item.unresolved &&
            kernel::EdgeReference{item.source.owner_id, item.source.semantic_id, item.source.instance_path} == ref)
            for (auto &curve : axis_annotation_geometry(view, item).curves)
                result.push_back(std::move(curve));
    }
    if(const auto parent=axis_cross_parent(ref))for(const auto& entry:annotations) {const auto& item=value(entry);
        if(origin_annotation(item.source)||item.kind!=ModelAnnotationKind::Axis||!item.model_axis||!item.visible||item.unresolved||
            kernel::EdgeReference{item.source.owner_id,item.source.semantic_id,item.source.instance_path}!=parent->first)continue;
        auto geometry=axis_annotation_geometry(view,item);
        if(geometry.curves.size()!=4)continue;
        const std::size_t first=parent->second==AxisCrossStroke::Horizontal?0:2;
        result.push_back(std::move(geometry.curves[first]));result.push_back(std::move(geometry.curves[first+1]));
    }
    std::vector<std::vector<Point2>> clipped;
    for(const auto& line:result)for(auto fragment:break_fragments(view,line))clipped.push_back(std::move(fragment));
    return clipped;
}
} // namespace
std::vector<std::pair<Point2, double>> dimension_intersections(const ProjectedMeasurementCurve &a,
                                                               const ProjectedMeasurementCurve &b) {
    std::vector<std::pair<Point2, double>> result;
    if (a.points.size() < 2 || b.points.size() < 2 || a.source == b.source)
        return result;
    const auto as=straight_support(&a),bs=straight_support(&b);
    if((!a.line&&as)||(!b.line&&bs)) {
        auto first=a,second=b;
        const auto flatten=[](auto& curve,const auto& support) {
            if(curve.line||!support)return;
            curve.points={support->first,support->second};curve.parameters={0,1};curve.center.reset();curve.line=true;curve.circular=false;
        };
        flatten(first,as);flatten(second,bs);
        for(const auto& [point,parameter]:dimension_intersections(first,second))
            if(on_arc(a,point)&&on_arc(b,point))result.push_back({point,a.line?parameter:parameter_at(a,point)});
        return result;
    }
    const auto add_point = [&](Point2 p) {
        if (!finite(p) || !on_arc(a, p) || !on_arc(b, p))
            return;
        if (std::ranges::none_of(result,
                                 [&](const auto &other) { return length(sub(other.first, p)) < 1e-7; })) {
            const auto delta = sub(a.points.back(), a.points.front());
            const auto parameter = a.line && dot(delta, delta) > 1e-18
                                       ? dot(sub(p, a.points.front()), delta) / dot(delta, delta)
                                       : parameter_at(a, p);
            result.push_back({p, parameter});
        }
    };
    if (a.line && b.line) {
        const auto u = sub(a.points.back(), a.points.front()), v = sub(b.points.back(), b.points.front());
        const auto det = cross(u, v);
        if (std::abs(det) > 1e-10 * length(u) * length(v))
            add_point(add(a.points.front(), mul(u, cross(sub(b.points.front(), a.points.front()), v) / det)));
    } else if ((a.line && b.center) || (b.line && a.center)) {
        const auto &line = a.line ? a : b;
        const auto &conic = a.line ? b : a;
        auto origin = conic_coordinates(conic, line.points.front()),
             end = conic_coordinates(conic, line.points.back());
        if (origin && end) {
            const auto v = sub(*end, *origin);
            const double A = dot(v, v), B = 2 * dot(*origin, v), C = dot(*origin, *origin) - 1,
                         disc = B * B - 4 * A * C;
            if (A > 1e-18 && disc >= -1e-10)
                for (double sign : {-1., 1.})
                    add_point(
                        add(line.points.front(), mul(sub(line.points.back(), line.points.front()),
                                                     (-B + sign * std::sqrt(std::max(0., disc))) / (2 * A))));
        }
    } else if (a.circular && b.circular && a.center && b.center) {
        const auto delta = sub(*b.center, *a.center);
        const double distance = length(delta), r1 = length(a.cosine_axis), r2 = length(b.cosine_axis);
        if (distance > 1e-12 && distance <= r1 + r2 + 1e-9 && distance >= std::abs(r1 - r2) - 1e-9) {
            const auto axis = mul(delta, 1 / distance);
            const double x = (r1 * r1 - r2 * r2 + distance * distance) / (2 * distance);
            const double h = std::sqrt(std::max(0., r1 * r1 - x * x));
            const auto midpoint = add(*a.center, mul(axis, x));
            add_point(add(midpoint, mul(perp(axis), h)));
            add_point(sub(midpoint, mul(perp(axis), h)));
        }
    } else if (a.center && b.center) {
        const auto center = conic_coordinates(b, *a.center);
        const auto cos_point = conic_coordinates(b, add(*a.center, a.cosine_axis)),
                   sin_point = conic_coordinates(b, add(*a.center, a.sine_axis));
        if (center && cos_point && sin_point) {
            const auto u = sub(*cos_point, *center), v = sub(*sin_point, *center);
            const double A = dot(u, u), B = 2 * dot(u, v), C = dot(v, v), D = 2 * dot(*center, u),
                         E = 2 * dot(*center, v), F = dot(*center, *center) - 1;
            const auto at = [&](double t) {
                return add(*a.center, add(mul(a.cosine_axis, std::cos(t)), mul(a.sine_axis, std::sin(t))));
            };
            const auto accept = [&](double t) {
                const auto p = at(t);
                const auto q = conic_coordinates(b, p);
                if (q && std::abs(dot(*q, *q) - 1) < 1e-7)
                    add_point(p);
            };
            // tan(t/2) makes the conic equation a quartic.
            const std::vector<double> coefficients{A + D + F, 2 * (B + E), -2 * A + 4 * C + 2 * F,
                                                   2 * (E - B), A - D + F};
            if (std::ranges::any_of(coefficients, [](double c) { return std::abs(c) > 1e-12; })) {
                for (auto root : polynomial_roots(coefficients))
                    accept(2 * std::atan(root));
                accept(pi);
            } // The half-angle coordinate is infinite here.
        }
    } else {
        for (std::size_t i = 1; i < a.points.size(); ++i)
            for (std::size_t j = 1; j < b.points.size(); ++j) {
                const auto u = sub(a.points[i], a.points[i - 1]), v = sub(b.points[j], b.points[j - 1]);
                const double det = cross(u, v);
                if (std::abs(det) < 1e-14)
                    continue;
                const auto delta = sub(b.points[j - 1], a.points[i - 1]);
                const double t = cross(delta, v) / det, s = cross(delta, u) / det;
                if (t >= -1e-10 && t <= 1 + 1e-10 && s >= -1e-10 && s <= 1 + 1e-10)
                    add_point(add(a.points[i - 1], mul(u, t)));
            }
    }
    std::ranges::sort(result, {}, &std::pair<Point2, double>::second);
    return result;
}
std::optional<Point2> resolve_dimension_attachment(const DrawingView &view,
                                                   const DimensionAttachment &attachment, Point2 direction) {
    MeasurementSupports supports;
    supports.add(attachment);
    return resolve(view,project_measurement_curves(view,&supports),attachment,direction);
}

DrawingDimension make_drawing_dimension(std::string view, DrawingDimensionKind kind) {
    DrawingDimension d;
    d.id = kernel::make_stable_id();
    d.view_id = std::move(view);
    d.kind = kind;
    d.style.suffix=kind==DrawingDimensionKind::Angular?"°":"";
    d.attachments.resize(kind == DrawingDimensionKind::Radius || kind == DrawingDimensionKind::Diameter ? 1
                                                                                                        : 2);
    resize_dimension_segments(d);
    return d;
}
void resize_dimension_segments(DrawingDimension &d) {
    const auto size = d.kind == DrawingDimensionKind::Radius || d.kind == DrawingDimensionKind::Diameter ? 1
                      : d.attachments.empty() ? 0
                                              : d.attachments.size() - 1;
    while (d.segments.size() < size) {
        DrawingDimensionSegment s;
        s.id = kernel::make_stable_id();
        d.segments.push_back(std::move(s));
    }
    d.segments.resize(size);
}
void extend_dimension_chain(DrawingDimension &d, bool at_first, DimensionAttachment a) {
    if(d.symmetry_axis)throw std::invalid_argument("Neplatná výkresová kóta.");
    if (d.kind != DrawingDimensionKind::Linear && d.kind != DrawingDimensionKind::Chain)
        throw std::invalid_argument("Řetězec lze rozšířit z lineární kóty.");
    d.kind = DrawingDimensionKind::Chain;
    if(d.chain_datum_only) {
        d.attachments={d.attachments[d.anchor_attachment],std::move(a)};
        d.anchor_attachment=0;d.chain_datum_only=false;
        auto layout=d.segments.front().layout;layout.text_along=0;layout.text_outward=0;
        d.segments={{kernel::make_stable_id(),layout}};
        return;
    }
    DrawingDimensionSegment segment;
    segment.id = kernel::make_stable_id();
    if (!d.segments.empty())
        segment.layout = at_first ? d.segments.front().layout : d.segments.back().layout;
    if (at_first) {
        ++d.anchor_attachment;
        d.attachments.insert(d.attachments.begin(), std::move(a));
        d.segments.insert(d.segments.begin(), std::move(segment));
    } else {
        d.attachments.push_back(std::move(a));
        d.segments.push_back(std::move(segment));
    }
}
void validate_drawing_dimension(const DrawingDimension &d) {
    if(d.symmetry_axis&&((d.kind!=DrawingDimensionKind::Linear&&d.kind!=DrawingDimensionKind::Angular)||
        d.direction!=DimensionDirection::Automatic))
        throw std::invalid_argument("Neplatná výkresová kóta.");
    static_cast<void>(kernel::dimension_annotation_scale(d.style.value_unit,d.kind==DrawingDimensionKind::Angular?kernel::ViewerDimensionKind::Angular:kernel::ViewerDimensionKind::Linear));
    if(d.chain_direction&&(!std::isfinite(d.chain_direction->x)||!std::isfinite(d.chain_direction->y)||length(*d.chain_direction)<1e-9))
        throw std::invalid_argument("Neplatná výkresová kóta.");
    const bool radial = d.kind == DrawingDimensionKind::Radius || d.kind == DrawingDimensionKind::Diameter;
    if (d.id.empty() || d.view_id.empty() || int(d.kind) < 0 || int(d.kind) > 4 || int(d.direction) < 0 ||
        int(d.direction) > 3 ||
        d.attachments.size() != (radial                                   ? 1
                                 : (d.kind == DrawingDimensionKind::Linear || d.kind == DrawingDimensionKind::Angular) ? 2
                                                                          : d.attachments.size()) ||
        (!radial && (d.attachments.size() < 2 || d.anchor_attachment + 1 >= d.attachments.size())) ||
        d.attachments.size() > 4096 || d.segments.size() != (radial ? 1 : d.attachments.size() - 1) ||
        d.style.decimals < 0 || d.style.decimals > 12)
        throw std::invalid_argument("Neplatná výkresová kóta.");
    std::set<std::string> ids;
    for (const auto &s : d.segments) {
        if (s.id.empty() || !ids.insert(s.id).second)
            throw std::invalid_argument("Neplatná identita úseku kóty.");
        kernel::validate_dimension_layout(s.layout);
        std::set<std::string> edit_ids;
        for(const auto& edit:s.witness_edits) {
            if(edit.id.empty()||!edit_ids.insert(edit.id).second||int(edit.kind)<0||int(edit.kind)>1||edit.side<0||edit.side>1||
                !std::isfinite(edit.first)||!std::isfinite(edit.last)||!std::isfinite(edit.offset)||
                edit.first<=0||edit.last>=1||edit.last-edit.first<1e-5)
                throw std::invalid_argument("Neplatná výkresová kóta.");
            for(const auto& other:s.witness_edits)if(other.id!=edit.id&&other.side==edit.side&&edit.first<other.last&&other.first<edit.last)
                throw std::invalid_argument("Neplatná výkresová kóta.");
        }
    }
    for (const auto &a : d.attachments)
        if (int(a.kind) < 0 || int(a.kind) > 5 || !std::isfinite(a.parameter) ||
            (a.kind != DimensionAttachmentKind::Intersection && (a.parameter < 0 || a.parameter > 1)) ||
            (a.side != 1 && a.side != -1))
            throw std::invalid_argument("Neplatná vazba kóty.");
    if (d.style.tolerance_mode != "" && d.style.tolerance_mode != "basic" && d.style.tolerance_mode != "symmetric" &&
        d.style.tolerance_mode != "single_deviation" && d.style.tolerance_mode != "deviations")
        throw std::invalid_argument("Neplatná tolerance kóty.");
}

namespace {
bool same_pick_number(double a,double b) {return std::bit_cast<std::uint64_t>(a)==std::bit_cast<std::uint64_t>(b);}
bool same_pick_vector(kernel::Vec3 a,kernel::Vec3 b) {
    return same_pick_number(a.x,b.x)&&same_pick_number(a.y,b.y)&&same_pick_number(a.z,b.z);
}
bool same_pick_edges(const std::vector<ProjectedEdge>& a,const std::vector<ProjectedEdge>& b) {
    if(a!=b)return false;
    for(std::size_t i=0;i<a.size();++i) {
        for(std::size_t j=0;j<a[i].points.size();++j)
            if(!same_pick_number(a[i].points[j].x,b[i].points[j].x)||!same_pick_number(a[i].points[j].y,b[i].points[j].y))return false;
        for(std::size_t j=0;j<a[i].vertex_depths.size();++j)
            if(!same_pick_number(a[i].vertex_depths[j],b[i].vertex_depths[j]))return false;
    }
    return true;
}
struct PickBounds {
    double min_x{std::numeric_limits<double>::infinity()}, min_y{min_x};
    double max_x{-min_x}, max_y{-min_x};
    void include(Point2 p) {
        min_x=std::min(min_x,p.x);min_y=std::min(min_y,p.y);
        max_x=std::max(max_x,p.x);max_y=std::max(max_y,p.y);
    }
    void include(const PickBounds& b) {include(Point2{b.min_x,b.min_y});include(Point2{b.max_x,b.max_y});}
    bool near(Point2 p,double t) const {
        return p.x+t>=min_x&&p.x-t<=max_x&&p.y+t>=min_y&&p.y-t<=max_y;
    }
};
// A triangle goes into at most four cells at the finest suitable level.
// Only the exact depth test can reject a contact. The grid only skips
// triangles whose expanded bounds cannot contain the tested position.
struct PickDepth {
    using Cell=std::vector<std::size_t>;
    std::vector<std::vector<Cell>> levels;
    PickBounds extent;
    int side=1;
    int cell(double value,double low,double high) const {
        if(!(high>low)||!std::isfinite(value))return 0;
        return static_cast<int>(std::clamp((value-low)/(high-low)*side,0.,double(side-1)));
    }
    explicit PickDepth(const DrawingView& view) {
        if(!view.output_source || view.display_style==DisplayStyle::HiddenEdges)return;
        const auto& triangles=view.projected_triangles;
        if(triangles.size()<128)return;
        for(const auto& triangle:triangles)for(auto p:triangle.points)extent.include(p);
        while(side<512&&std::size_t(side*side)*8<triangles.size())side*=2;
        for(int n=side;n;n/=2)levels.emplace_back(n*n);
        for(std::size_t i=0;i<triangles.size();++i) {
            const auto& points=triangles[i].points;
            if(std::abs(cross(sub(points[1],points[0]),sub(points[2],points[0])))<1e-12)continue;
            PickBounds box;for(auto p:points)box.include(p);
            int x0=cell(box.min_x-1e-7,extent.min_x,extent.max_x),x1=cell(box.max_x+1e-7,extent.min_x,extent.max_x);
            int y0=cell(box.min_y-1e-7,extent.min_y,extent.max_y),y1=cell(box.max_y+1e-7,extent.min_y,extent.max_y);
            int n=side;
            for(auto& grid:levels) {
                if(x1-x0<=1&&y1-y0<=1) {
                    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)grid[y*n+x].push_back(i);
                    break;
                }
                n/=2;x0/=2;x1/=2;y0/=2;y1/=2;
            }
        }
    }
    template<class Test>
    bool occluded(const DrawingView& view,Point2 p,const Test& test) const {
        if(levels.empty())return std::ranges::any_of(view.projected_triangles,test);
        int x=cell(p.x,extent.min_x,extent.max_x),y=cell(p.y,extent.min_y,extent.max_y),n=side;
        for(const auto& grid:levels) {
            for(auto i:grid[y*n+x])if(test(view.projected_triangles[i]))return true;
            x/=2;y/=2;n/=2;
        }
        return false;
    }
};
// A projected silhouette can coincide with a real smooth edge of a rounded
// tube. Use it as visibility evidence only. Both ends must match, including
// depth when available. The authored curve still owns the contact and its ID.
struct CoincidentOutlines {
    struct Segment {Point2 a,b;double za,zb;bool depth;};
    std::multimap<double,Segment> segments;
    static constexpr double epsilon=1.e-7;
    static Segment segment(const ProjectedEdge& e,std::size_t i) {
        const bool z=e.vertex_depths.size()==e.points.size();
        return {e.points[i-1],e.points[i],z?e.vertex_depths[i-1]:0.,z?e.vertex_depths[i]:0.,z};
    }
    static double index(const Segment& s){return (s.a.x+s.b.x)*.5+(s.a.y+s.b.y)*.25;}
    void collect(const DrawingView& view){
        for(const auto& e:view.projected_edges)if(e.silhouette&&!e.hatch&&!e.thread&&drawing_edge_visible(view,e))
            for(std::size_t i=1;i<e.points.size();++i){
                const auto s=segment(e,i);segments.emplace(index(s),s);
            }
    }
    bool matches(const Segment& s)const{
        const auto x=index(s);
        for(auto it=segments.lower_bound(x-2*epsilon);it!=segments.end()&&it->first<=x+2*epsilon;++it){
            const auto& t=it->second;
            if(t.depth!=s.depth)continue;
            if(length(sub(s.a,t.a))<=epsilon&&length(sub(s.b,t.b))<=epsilon&&
               std::abs(s.za-t.za)<=epsilon&&std::abs(s.zb-t.zb)<=epsilon)return true;
            if(length(sub(s.a,t.b))<=epsilon&&length(sub(s.b,t.a))<=epsilon&&
               std::abs(s.za-t.zb)<=epsilon&&std::abs(s.zb-t.za)<=epsilon)return true;
        }
        return false;
    }
    void append(const DrawingView& view,const ProjectedEdge& e,std::vector<std::vector<Point2>>& out)const{
        if(!e.tangent||e.hidden||e.hatch||e.silhouette||!e.source.valid()||drawing_edge_visible(view,e))return;
        std::vector<Point2> run;
        const auto finish=[&]{
            if(run.empty())return;
            for(auto& line:break_fragments(view,run))out.push_back(std::move(line));
            run.clear();
        };
        for(std::size_t i=1;i<e.points.size();++i){
            if(!matches(segment(e,i))){finish();continue;}
            if(run.empty())run.push_back(e.points[i-1]);
            run.push_back(e.points[i]);
        }
        finish();
    }
};
struct PickPreparation {
    bool balloon_contacts{};
    DrawingView input;
    std::vector<ProjectedMeasurementCurve> curves;
    PickSources sources;
    PickDepth depth;
    std::vector<std::pair<double,const MeasurementPoint*>> points_by_x;
    std::vector<std::vector<std::vector<Point2>>> fragments;
    std::vector<bool> displayed;
    struct Node {PickBounds bounds;std::size_t begin{},end{};int left{-1},right{-1};};
    std::vector<PickBounds> bounds;
    std::vector<std::size_t> order;
    std::vector<Node> nodes;
    bool matches(const DrawingView& view) const {
        if(input.measurement_geometry!=view.measurement_geometry||
            (view.display_style!=DisplayStyle::HiddenEdges&&
             (bool(input.output_source)!=bool(view.output_source)||
              (view.output_source&&!input.projected_triangles.shares_with(view.projected_triangles))))||
            !same_pick_vector(input.camera.horizontal,view.camera.horizontal)||
            !same_pick_vector(input.camera.vertical,view.camera.vertical)||
            !same_pick_vector(input.camera.depth,view.camera.depth)||
            (!input.projected_edges.shares_with(view.projected_edges)&&
             !same_pick_edges(input.projected_edges,view.projected_edges))||input.model_annotations!=view.model_annotations||
            input.breaks!=view.breaks||!same_pick_number(input.scale,view.scale)||input.display_style!=view.display_style||
            input.tangent_edge_style!=view.tangent_edge_style||input.show_thread_leadins!=view.show_thread_leadins)return false;
        for(std::size_t i=0;i<input.model_annotations.size();++i)if(const auto& axis=input.model_annotations[i].model_axis)
            for(std::size_t j=0;j<2;++j)if(!same_pick_vector((*axis)[j],(*view.model_annotations[i].model_axis)[j]))return false;
        for(std::size_t i=0;i<input.breaks.size();++i)
            if(!same_pick_number(input.breaks[i].start,view.breaks[i].start)||
               !same_pick_number(input.breaks[i].length,view.breaks[i].length)||
               !same_pick_number(input.breaks[i].gap,view.breaks[i].gap))return false;
        return true;
    }
    int build(std::size_t begin,std::size_t end) {
        const int index=int(nodes.size());nodes.push_back({{},begin,end});
        PickBounds box;for(auto i=begin;i<end;++i)box.include(bounds[order[i]]);
        nodes[index].bounds=box;
        if(end-begin>8) {
            const bool x=box.max_x-box.min_x>=box.max_y-box.min_y;const auto middle=begin+(end-begin)/2;
            std::nth_element(order.begin()+begin,order.begin()+middle,order.begin()+end,[&](auto a,auto b){
                return x?bounds[a].min_x+bounds[a].max_x<bounds[b].min_x+bounds[b].max_x:
                    bounds[a].min_y+bounds[a].max_y<bounds[b].min_y+bounds[b].max_y;
            });
            const int left=build(begin,middle),right=build(middle,end);
            nodes[index].left=left;nodes[index].right=right;
        }
        return index;
    }
    void query(int index,Point2 p,double tolerance,std::vector<std::size_t>& found) const {
        const auto& node=nodes[index];if(!node.bounds.near(p,tolerance))return;
        if(node.left>=0){query(node.left,p,tolerance,found);query(node.right,p,tolerance,found);}
        else for(auto i=node.begin;i<node.end;++i)if(bounds[order[i]].near(p,tolerance))found.push_back(order[i]);
    }
    const MeasurementPoint* coincident(const kernel::EdgeReference& ref,Point2 p) const {
        const auto x=[](const auto& entry){return entry.first;};
        auto it=std::ranges::lower_bound(points_by_x,p.x-1e-7,{},x);
        const MeasurementPoint* first=nullptr;
        for(;it!=points_by_x.end()&&it->first<=p.x+1e-7;++it) {
            const auto* point=it->second;
            if((!first||point<first)&&point->source.owner_id==ref.owner_id&&point->source.instance_path==ref.instance_path&&
               length(sub(p,project(point->position,input.camera)))<1e-7)first=point;
        }
        return first; // Preserve the original point order for coincident projections.
    }
    PickPreparation(const PickPreparation&)=delete;
    PickPreparation& operator=(const PickPreparation&)=delete;
    explicit PickPreparation(const DrawingView& view,bool balloons=false):balloon_contacts(balloons),input(view),curves(projected_measurement_curves(view)),depth(view) {
        CoincidentOutlines outlines;
        if(view.tangent_edge_style==TangentEdgeStyle::Hidden&&
           (balloons||std::ranges::any_of(curves,&ProjectedMeasurementCurve::circular)))
            outlines.collect(input);
        const auto& points=input.measurement_geometry->points;
        sources.reserve(curves.size()+points.size());
        for(const auto& curve:curves)sources.try_emplace(PickKey(curve.source),PickSource{&curve,nullptr,false,{}});
        points_by_x.reserve(points.size());
        for(const auto& point:points) {
            auto& record=sources[PickKey(point.source)];
            if(!record.point)record.point=&point;
            points_by_x.emplace_back(project(point.position,input.camera).x,&point);
        }
        std::ranges::sort(points_by_x,{},[](const auto& entry){return entry.first;});
        using Identity=decltype(key(kernel::EdgeReference{}));
        std::map<Identity,std::vector<const ModelAnnotation*>> source_axes;
        // Index the exact inputs once. Each source list retains View order,
        // including Boolean ancestry, independent occurrences and axis crosses.
        // The common fragment/visibility/clipping implementation remains the
        // authority; only its candidate traversal is narrowed here.
        for(const auto& edge:input.projected_edges) {
            if(auto direct=sources.find(PickKey(edge.source));direct!=sources.end()) {
                direct->second.displayed=true;
                direct->second.edges.push_back(&edge);
            }
            auto ancestor=inherited_parent(edge.source);
            if(!ancestor)continue;
            std::set<Identity> visited{key(edge.source)};
            for(unsigned depth=1;depth<64&&ancestor&&visited.insert(key(*ancestor)).second;++depth) {
                if(auto found=sources.find(PickKey(*ancestor));found!=sources.end())found->second.edges.push_back(&edge);
                ancestor=inherited_parent(*ancestor);
            }
        }
        for(const auto& item:view.model_annotations)if(item.kind==ModelAnnotationKind::Axis) {
            const kernel::EdgeReference source{item.source.owner_id,item.source.semantic_id,item.source.instance_path};
            source_axes[key(source)].push_back(&item);
            for(const auto stroke:{AxisCrossStroke::Horizontal,AxisCrossStroke::Vertical})
                source_axes[key(axis_cross_reference(source,stroke))].push_back(&item);
        }
        const std::vector<const ModelAnnotation*> no_axes;
        displayed.reserve(curves.size());fragments.reserve(curves.size());
        bounds.reserve(curves.size());order.reserve(curves.size());
        for(const auto& curve:curves) {
            const auto& group=sources.at(PickKey(curve.source));
            const auto axes=source_axes.empty()?source_axes.end():source_axes.find(key(curve.source));
            displayed.push_back(curve.axis||group.displayed);
            fragments.push_back(reference_geometry(view,curve.source,group.edges,
                axes==source_axes.end()?no_axes:axes->second));
            if((balloons||curve.circular)&&!outlines.segments.empty())
                for(const auto* edge:group.edges)outlines.append(input,*edge,fragments.back());
            PickBounds box;
            for(const auto& fragment:fragments.back())for(auto p:fragment)box.include(p);
            for(auto p:curve.points)box.include(p);
            if(curve.center) {
                // Include the analytic ellipse, its centre and characteristic
                // points, not just its sampled/displayed fragments.
                const Point2 extent{std::hypot(curve.cosine_axis.x,curve.sine_axis.x),
                                    std::hypot(curve.cosine_axis.y,curve.sine_axis.y)};
                box.include(sub(*curve.center,extent));box.include(add(*curve.center,extent));
            }
            bounds.push_back(box);
            if(std::isfinite(box.min_x)&&std::isfinite(box.min_y)&&std::isfinite(box.max_x)&&std::isfinite(box.max_y))
                order.push_back(bounds.size()-1);
        }
        if(!order.empty())build(0,order.size());
    }
};
std::vector<MeasurementCandidate> measurement_candidates_impl(const DrawingView &view, Point2 cursor,
                                                         double tolerance,
                                                         const MeasurementPickRequest &request,
                                                         const PickPreparation* prepared) {
    std::vector<MeasurementCandidate> offered;
    const auto local_curves = prepared ? std::vector<ProjectedMeasurementCurve>{} : projected_measurement_curves(view);
    const auto& curves = prepared ? prepared->curves : local_curves;
    const auto distance_to = [&](Point2 p, Point2 a, Point2 b) {
        const auto delta = sub(b, a);
        const double size = dot(delta, delta);
        return length(
            sub(p, add(a, mul(delta, size > 1e-18 ? std::clamp(dot(sub(p, a), delta) / size, 0., 1.) : 0.))));
    };
    const auto* sources=prepared?&prepared->sources:nullptr;
    std::unordered_set<DimensionAttachment,PickHash> seen;
    const auto add_candidate = [&](DimensionAttachment a, Point2 point, double distance, bool point_target=false) {
        if (distance > tolerance || break_hidden(view,point))
            return;
        // Interactive strokes carry depth instead of pre-split visibility.
        // A whole line is picked at the cursor, even when its persisted witness
        // anchor is covered. Point targets still test their exact contact.
        // Never prepare a vector view on hover. Hidden-edge mode allows either layer.
        if(view.output_source&&view.display_style!=DisplayStyle::HiddenEdges) {
            const bool whole_line=a.kind==DimensionAttachmentKind::Line;
            const Point2 hit=whole_line?cursor:point;
            std::optional<double> depth;Point2 tested=hit;double closest=std::numeric_limits<double>::infinity();
            if(const auto* stored=find_point(view,a.reference,sources))depth=kernel::dimension_dot(stored->position,view.camera.depth);
            const auto edge_depth=[&](const ProjectedEdge& edge) {
                if(!(edge.source==a.reference)||edge.vertex_depths.size()!=edge.points.size())return;
                for(std::size_t i=1;i<edge.points.size();++i) {
                    const auto start=edge.points[i-1],delta=sub(edge.points[i],start);const double den=dot(delta,delta);
                    const double t=den>0?std::clamp(dot(sub(hit,start),delta)/den,0.,1.):0.;const auto p=add(start,mul(delta,t));const double d=length(sub(hit,p));
                    const double z=edge.vertex_depths[i-1]+(edge.vertex_depths[i]-edge.vertex_depths[i-1])*t;
                    // An edge-on circular rim projects both halves onto the
                    // same support. Its visible front half owns that screen hit.
                    const bool same_hit=whole_line&&depth&&length(sub(p,tested))<1e-9;
                    if(same_hit?z>*depth:d<closest){closest=d;tested=p;depth=z;}
                }
            };
            if(!depth) {
                if(sources) {
                    const auto found=sources->find(PickKey(a.reference));
                    if(found!=sources->end())for(const auto* edge:found->second.edges)edge_depth(*edge);
                } else for(const auto& edge:view.projected_edges)edge_depth(edge);
            }
            const auto occludes=[&](const ProjectedTriangle& triangle) {
                if(triangle.source.get().semantic_key.starts_with("thread:surface:"))return false;
                const auto p=triangle.points[0],u=sub(triangle.points[1],p),v=sub(triangle.points[2],p),q=sub(tested,p);
                const double det=cross(u,v);if(std::abs(det)<1e-12)return false;
                const double b=cross(q,v)/det,c=cross(u,q)/det;
                if(b<0||c<0||b+c>1)return false;
                const double z=(1-b-c)*triangle.vertex_depths[0]+b*triangle.vertex_depths[1]+c*triangle.vertex_depths[2];
                return z>*depth+1e-6;
            };
            if(depth&&(prepared?prepared->depth.occluded(view,tested,occludes):
                       std::ranges::any_of(view.projected_triangles,occludes)))return;
        }
        // Canonicalize only proven inherited geometry and only when resolving
        // the new attachment preserves the exact offered contact. Both symbols
        // and dimensions consume this same candidate, including RMB cycling.
        if(a.kind==DimensionAttachmentKind::Point) {
            const auto* source=find_point(view,a.reference,sources);
            auto current=a.reference;
            if(source)for(unsigned depth=0;depth<64;++depth) {
                const auto parent=inherited_parent(current,true);if(!parent)break;current=*parent;
                const auto* original=find_point(view,current,sources);
                // Ancestry establishes identity; 3D coincidence checks that the
                // inherited point was not displaced (projection alone is unsafe).
                if(original) {
                    const auto delta=kernel::dimension_sub(original->position,source->position);
                    if(kernel::dimension_dot(delta,delta)<1e-14)a.reference=current;
                }
            }
        } else {
            auto canonical=a;
            const auto prefer_parent=[&](kernel::EdgeReference& reference,bool primary) {
                auto current=reference;
                for(unsigned depth=0;depth<64;++depth) {
                    const auto parent=inherited_parent(current);if(!parent)break;current=*parent;
                    if(const auto* curve=find_curve(curves,current,sources)) {
                        reference=current;
                        if(primary&&(a.kind==DimensionAttachmentKind::CurvePoint||a.kind==DimensionAttachmentKind::Line||a.kind==DimensionAttachmentKind::Intersection))
                            canonical.parameter=parameter_at(*curve,point);
                    }
                }
            };
            prefer_parent(canonical.reference,true);
            prefer_parent(canonical.other_reference,false);
            if(canonical!=a) {
                const auto before=resolve(view,curves,a,request.tangent_direction,sources);
                const auto after=resolve(view,curves,canonical,request.tangent_direction,sources);
                if(before&&after&&length(sub(*before,*after))<1e-7)a=std::move(canonical);
            }
        }
        if (prepared ? !seen.insert(a).second : std::ranges::any_of(offered, [&](const auto &c) { return c.attachment == a; }))
            return;
        point_target=point_target||a.kind==DimensionAttachmentKind::Point||
            a.kind==DimensionAttachmentKind::Center||a.kind==DimensionAttachmentKind::Intersection;
        offered.push_back({std::move(a), point, distance, point_target});
    };
    const auto *parallel = find_curve(curves, request.parallel_line,sources);
    const auto *first_intersection=request.intersection_first.valid()?find_curve(curves,request.intersection_first,sources):nullptr;
    std::vector<std::size_t> nearby;
    // Intersections can lie on extensions of finite line fragments. Keep the
    // original full search for that mode rather than bounding those extensions.
    if(prepared&&!request.intersection_first.valid()) {
        if(!prepared->nodes.empty())prepared->query(0,cursor,tolerance/.75+1e-7,nearby);
        std::ranges::sort(nearby); // Preserve original order and stable RMB cycling.
    } else for(std::size_t i=0;i<curves.size();++i)nearby.push_back(i);
    for (const auto index : nearby) {
        const auto& curve=curves[index];
        const bool cylinder_support=curve.source.semantic_key.starts_with(detail::cylinder_diameter_prefix);
        if(cylinder_support&&!request.balloon_contacts&&!(request.circles_only&&request.cylinder_diameters)&&
            (request.circles_only||request.intersection_first.valid()||
             !(request.lines_only||request.mode<0||request.mode==int(DimensionAttachmentKind::Line))))continue;
        const bool cross_stroke=measurement_axis_cross_stroke(curve.source).has_value();
        // Offer the displayed child geometry, then canonicalize its reference.
        // Do not offer the removed endpoints/midpoint of an untrimmed parent.
        if(prepared ? !prepared->displayed[index] :
           (!curve.axis&&std::ranges::none_of(view.projected_edges,[&](const auto& edge){return edge.source==curve.source;})))continue;
        if (request.lines_only && !straight_support(&curve))
            continue;
        const bool thread=curve.source.semantic_key.starts_with("thread:boundary:");
        if (request.circles_only && !(request.cylinder_diameters&&curve.diameter_offset) &&
            (!curve.center || (!curve.circular&&!thread)))
            continue;
        double distance = std::numeric_limits<double>::infinity();
        const auto local_fragments = prepared ? std::vector<std::vector<Point2>>{} : measurement_reference_geometry(view, curve.source);
        const auto& fragments = prepared ? prepared->fragments[index] : local_fragments;
        for (const auto &fragment : fragments)
            for (std::size_t i = 1; i < fragment.size(); ++i)
                distance = std::min(distance, distance_to(cursor, fragment[i - 1], fragment[i]));
        if (fragments.empty())
            continue;
        DimensionAttachment a;
        a.reference = curve.source;
        const auto cursor_parameter = curve.circular && (request.circles_only || request.automatic_dimension)
            ? contact_parameter(curve,cursor) : parameter_at(curve,cursor);
        a.parameter = cursor_parameter;
        if (curve.axis && !curve.line &&
            (request.intersection_first.valid() || request.mode == int(DimensionAttachmentKind::Intersection)))
            continue;
        if (request.intersection_first.valid()) {
            const auto *first = first_intersection;
            if (!first || first->source == curve.source)
                continue;
            for (const auto &[point, parameter] : dimension_intersections(*first, curve)) {
                a.kind = DimensionAttachmentKind::Intersection;
                a.reference = first->source;
                a.other_reference = curve.source;
                a.parameter = parameter;
                add_candidate(a, point,
                              std::min(distance, length(sub(cursor, point))) +
                                  .01 * std::min(tolerance, length(sub(cursor, point))));
            }
            continue;
        }
        if (request.circles_only) {
            a.kind = DimensionAttachmentKind::CurvePoint;
            add_candidate(a, point_at(curve, a.parameter), distance);
            continue;
        }
        const auto mode = request.mode;
        if (mode == int(DimensionAttachmentKind::Center)) {
            if (curve.center&&!cross_stroke) {
                a.kind = DimensionAttachmentKind::Center;
                add_candidate(a, *curve.center, std::min(distance, length(sub(cursor, *curve.center))));
            }
            continue;
        }
        if (mode == int(DimensionAttachmentKind::Tangent)) {
            if (curve.center)
                for (int side : {1, -1}) {
                    a.kind = DimensionAttachmentKind::Tangent;
                    a.side = side;
                    if (auto p =
                            resolve(view, curves, a,
                                    request.tangent_origin ? unit(sub(*curve.center, *request.tangent_origin))
                                                           : request.tangent_direction,sources))
                        add_candidate(a, *p,
                                      std::min(distance, length(sub(cursor, *p))) +
                                          .01 * std::min(tolerance, length(sub(cursor, *p))));
                }
            continue;
        }
        if (mode == int(DimensionAttachmentKind::Intersection) || request.lines_only) {
            a.kind = DimensionAttachmentKind::Line;
            add_candidate(a, point_at(curve, a.parameter), distance);
            continue;
        }
        // A circular datum has the same exact contacts and automatic diameter
        // behavior as a physical circle. Point mode still selects its centre;
        // straight axes and end-on crosses keep their established contract.
        if (curve.axis && !cross_stroke && (std::abs(curve.sweep)<1e-12||mode==int(DimensionAttachmentKind::Point)) && (mode < 0 || mode == int(DimensionAttachmentKind::Point))) {
            a.kind = DimensionAttachmentKind::Center;
            a.parameter = .5;
            const double center_distance = length(sub(cursor, *curve.center));
            add_candidate(a, *curve.center, (curve.line||mode<0 ? center_distance : std::min(distance, center_distance)) * .75);
            if (mode == int(DimensionAttachmentKind::Point) || !curve.line)
                continue;
        }
        // Section supports can span disconnected intervals of one planar face.
        // Their tessellation nodes and overall midpoint are not source vertices.
        if (!curve.axis && !cylinder_support && !curve.source.semantic_key.starts_with("drawing-section-line:") && (mode < 0 || mode == int(DimensionAttachmentKind::Point) ||
            mode == int(DimensionAttachmentKind::CurvePoint))) {
            std::vector<double> parameters{0.,.5,1.};
            if(!curve.line)if(const auto support=straight_support(&curve))
                parameters={parameter_at(curve,support->first),parameter_at(curve,mul(add(support->first,support->second),.5)),parameter_at(curve,support->second)};
            if(!straight_support(&curve)) {
                parameters=length(sub(curve.points.front(),curve.points.back()))<1e-7?std::vector<double>{}:std::vector<double>{0.,1.};
            }
            for (double parameter : parameters) {
                a.kind = DimensionAttachmentKind::CurvePoint;
                a.parameter = parameter;
                const auto point = point_at(curve, parameter);
                const auto distance_to_point=length(sub(cursor,point))*.75;
                if(distance_to_point>tolerance)continue;
                if(prepared) {
                    if(const auto* stored=prepared->coincident(curve.source,point)) {
                        a.kind=DimensionAttachmentKind::Point;
                        a.reference=stored->source;
                    }
                } else for (const auto &stored : view.measurement_geometry->points)
                    if (stored.source.owner_id == curve.source.owner_id &&
                        stored.source.instance_path == curve.source.instance_path &&
                        length(sub(point, project(stored.position, view.camera))) < 1e-7) {
                        a.kind = DimensionAttachmentKind::Point;
                        a.reference = stored.source;
                        break;
                    }
                add_candidate(a, point, distance_to_point, true);
                a.reference = curve.source;
            }
        }
        if (mode == int(DimensionAttachmentKind::Point))
            continue;
        if(request.automatic_dimension&&curve.circular&&curve.center&&!straight_support(&curve)) {
            // Endpoint snapping above probes both arc ends on this attachment.
            // A radial contact belongs at the cursor on the original arc.
            a.parameter=cursor_parameter;
            a.kind=DimensionAttachmentKind::CurvePoint;
            add_candidate(a,point_at(curve,a.parameter),distance);
            continue;
        }
        if(mode<0&&curve.center&&!straight_support(&curve)) {
            for(const int side:{1,-1}) {
                a.kind=DimensionAttachmentKind::Tangent;a.side=side;
                if(const auto p=resolve(view,curves,a,request.tangent_origin?unit(sub(*curve.center,*request.tangent_origin)):request.tangent_direction,sources))
                    add_candidate(a,*p,std::min(distance,length(sub(cursor,*p)))+.01*tolerance);
            }
            continue;
        }
        a.parameter = cursor_parameter;
        if(request.curve_contacts&&(!cylinder_support||request.balloon_contacts)) {
            a.parameter=contact_parameter(curve,cursor);
            a.kind=DimensionAttachmentKind::CurvePoint;
            add_candidate(a,point_at(curve,a.parameter),distance);
        }
        if (straight_support(&curve) && (mode == int(DimensionAttachmentKind::Line) || mode < 0)) {
            if (parallel && !parallel_dimension_supports(parallel,&curve,request.decimal_places,1e-7))
                continue;
            a.kind = DimensionAttachmentKind::Line;
            const auto support=*straight_support(&curve);
            if(!cylinder_support)a.parameter = curve.line?.5:parameter_at(curve,mul(add(support.first,support.second),.5));
            add_candidate(a, point_at(curve, a.parameter), distance + .05 * tolerance);
        }
    }
    std::stable_sort(offered.begin(), offered.end(), measurement_candidate_precedes);
    return offered;
}
} // namespace
std::vector<std::vector<Point2>> measurement_reference_geometry(
    const DrawingView &view, const kernel::EdgeReference &ref) {
    auto result=reference_geometry(view,ref,view.projected_edges,view.model_annotations);
    if(!view.measurement_geometry||view.tangent_edge_style!=TangentEdgeStyle::Hidden||!ref.valid())
        return result;
    // The projected silhouette is only evidence that this portion of the
    // hidden tangent arc is on the outline. Never fit a circle to its chords.
    const auto& curves=view.measurement_geometry->curves;
    const auto curve=std::ranges::find(curves,ref,&MeasurementCurve::source);
    if(curve==curves.end()||!curve->circle||!circular_projection(*curve->circle,view.camera))return result;
    std::optional<CoincidentOutlines> outlines;
    for(const auto& edge:view.projected_edges)if(edge.tangent&&inherited_edge(edge.source,ref)) {
        if(!outlines)outlines.emplace().collect(view);
        outlines->append(view,edge,result);
    }
    return result;
}
struct MeasurementPicker::Data : PickPreparation {
    using PickPreparation::PickPreparation;
};
void MeasurementPicker::prepare(const DrawingView& view,bool balloons) {
    if(!data_||data_->balloon_contacts!=balloons||!data_->matches(view))data_=std::make_shared<Data>(view,balloons);
}
std::vector<std::vector<Point2>> MeasurementPicker::contact_geometry(
        const DrawingView& view,const kernel::EdgeReference& ref,bool balloons) {
    prepare(view,balloons);
    const auto found=data_->sources.find(PickKey(ref));
    if(found==data_->sources.end()||!found->second.curve) {
        if(balloons)return {};
        return measurement_reference_geometry(view,ref);
    }
    return data_->fragments[found->second.curve-data_->curves.data()];
}
std::vector<MeasurementCandidate> MeasurementPicker::candidates(const DrawingView& view,Point2 cursor,
                                                               double tolerance,const MeasurementPickRequest& request) {
    prepare(view,request.balloon_contacts);
    return measurement_candidates_impl(view,cursor,tolerance,request,data_.get());
}
std::vector<MeasurementCandidate> measurement_candidates(const DrawingView& view,Point2 cursor,
                                                        double tolerance,const MeasurementPickRequest& request) {
    if(request.balloon_contacts)return MeasurementPicker{}.candidates(view,cursor,tolerance,request);
    return measurement_candidates_impl(view,cursor,tolerance,request,nullptr);
}
bool measurement_candidate_precedes(const MeasurementCandidate& a,const MeasurementCandidate& b) {
    if(a.point_target!=b.point_target)return a.point_target;
    return a.distance<b.distance;
}
namespace {
bool symmetric_supports(const std::vector<ProjectedMeasurementCurve>& curves,const DrawingDimension& d) {
    if(!d.symmetry_axis||d.attachments.size()!=2)return false;
    const auto* axis=find_curve(curves,*d.symmetry_axis);
    const auto* first=find_curve(curves,d.attachments[0].reference);
    const auto* second=find_curve(curves,d.attachments[1].reference);
    const auto a=straight_support(axis),f=straight_support(first),s=straight_support(second);
    if(!a||!axis->axis||!f||!s||first->source==second->source||first->source==axis->source||second->source==axis->source||
        d.attachments[0].kind!=DimensionAttachmentKind::Line||d.attachments[1].kind!=DimensionAttachmentKind::Line)return false;
    const auto u=unit(sub(a->second,a->first)),n=perp(u),v=unit(sub(s->second,s->first));
    const auto reflect=[&](Point2 p){return sub(p,mul(n,2*dot(p,n)));};
    const auto reflected_direction=reflect(unit(sub(f->second,f->first)));
    const auto reflected_point=add(a->first,reflect(sub(f->first,a->first)));
    const double tolerance=1e-7+1e-10*std::max(length(sub(f->second,f->first)),length(sub(s->second,s->first)));
    if(std::abs(cross(reflected_direction,v))>1e-9||std::abs(cross(sub(reflected_point,s->first),v))>tolerance)return false;
    if(d.kind==DrawingDimensionKind::Angular)
        return dot(mul(reflected_direction,d.attachments[0].side),mul(v,d.attachments[1].side))>1-1e-9;
    return d.kind==DrawingDimensionKind::Linear&&std::abs(cross(u,v))<1e-9&&
        std::abs(dot(sub(f->first,a->first),n))>tolerance;
}
}
bool dimension_ends_on_axis(const DrawingView& view,const DrawingDimension& d) {
    if(d.symmetry_axis||d.attachments.size()!=2||
        (d.kind!=DrawingDimensionKind::Linear&&d.kind!=DrawingDimensionKind::Angular)||
        d.attachments[0].kind!=DimensionAttachmentKind::Line||d.attachments[1].kind!=DimensionAttachmentKind::Line)return false;
    const auto curves=dimension_curves(view,d);
    const auto* axis=find_curve(curves,d.attachments[1].reference);
    const auto* first=find_curve(curves,d.attachments[0].reference);
    return axis&&axis->axis&&straight_support(axis)&&straight_support(first)&&!first->axis;
}
std::optional<DrawingDimension> make_symmetric_dimension(const DrawingView& view,const DrawingDimension& half,
                                                         const DimensionAttachment& opposite) {
    if(!dimension_ends_on_axis(view,half)||opposite.kind!=DimensionAttachmentKind::Line)return {};
    auto full=half;full.symmetry_axis=half.attachments[1].reference;full.attachments[1]=opposite;
    full.kind=automatic_dimension_kind(view,full.attachments[0],&full.attachments[1],full.style.decimals);
    full.direction=DimensionDirection::Automatic;full.parallel_reference={};
    const auto curves=dimension_curves(view,full);
    if(full.kind==DrawingDimensionKind::Angular&&!symmetric_supports(curves,full))full.attachments[1].side*=-1;
    if(!symmetric_supports(curves,full))return {};
    for(auto& segment:full.segments){segment.layout={};segment.last_presentation.reset();segment.last_angular_leaders=false;}
    return full;
}
DimensionEvaluation evaluate_drawing_dimension(const DrawingView &view, const DrawingDimension &d) {
    DimensionEvaluation result;
    result.resolved_attachments.resize(d.attachments.size(), false);
    const auto missing = [&](const char *message) {
        result.state = MeasurementState::Unresolved;
        result.message = message;
        result.presentations.clear();
        result.cached_segment_indices.clear();
        for (std::size_t i = 0; i < d.segments.size(); ++i)
            if (d.segments[i].last_presentation) {
                result.presentations.push_back(*d.segments[i].last_presentation);
                result.cached_segment_indices.push_back(i);
                result.angular_leaders.push_back(d.segments[i].last_angular_leaders);
            }
        return result;
    };
    if(!view.explosion_id.empty()) {
        // Preserve the assembled measurement and layouts without displaying
        // or overwriting them with the presentation spacing.
        result.state=MeasurementState::Hidden;
        result.message="Dimensions require an assembled view.";
        return result;
    }
    if (d.view_id != view.id || d.attachments.empty())
        return missing("Vyberte geometrické vazby kóty.");
    if(std::ranges::any_of(d.attachments,[&](const auto& a){return a.reference.semantic_key.starts_with(detail::cylinder_diameter_prefix)&&
        d.kind!=DrawingDimensionKind::Diameter&& !((d.kind==DrawingDimensionKind::Linear||d.kind==DrawingDimensionKind::Chain||d.kind==DrawingDimensionKind::Angular)&&a.kind==DimensionAttachmentKind::Line);}))
        return missing("Vyberte geometrické vazby kóty.");
    const auto curves=dimension_curves(view,d);
    if(!view.breaks.empty())for(std::size_t i=0;i<d.attachments.size();++i) {
        if(d.chain_datum_only&&d.chain_direction&&i!=d.anchor_attachment)continue;
        if(auto p=resolve(view,curves,d.attachments[i],{1,0});p&&break_hidden(view,*p)) {
            result.state=MeasurementState::Hidden;result.message="Reference kóty je skrytá přerušením pohledu.";return result;
        }
    }
    if(d.symmetry_axis) {
        result.direction_resolved=symmetric_supports(curves,d);
        if(!result.direction_resolved)return missing("The selected outlines are not symmetric about the axis, or a reference is missing.");
    }
    auto datum_direction=d.chain_direction;
    if(d.chain_datum_only&&d.attachments.size()>1&&d.attachments[1].reference.valid()) {
        if(d.direction==DimensionDirection::Horizontal)datum_direction=Point2{1,0};
        if(d.direction==DimensionDirection::Vertical)datum_direction=Point2{0,1};
    }
    if(d.kind==DrawingDimensionKind::Chain&&d.chain_datum_only&&!datum_direction&&d.attachments[d.anchor_attachment].kind==DimensionAttachmentKind::Line) {
        const auto* edge=find_curve(curves,d.attachments[d.anchor_attachment].reference);
        if(straight_support(edge).has_value()) {
            datum_direction=d.direction==DimensionDirection::Horizontal?Point2{1,0}:d.direction==DimensionDirection::Vertical?Point2{0,1}:perp(straight_direction(edge));
            if(d.direction==DimensionDirection::Parallel) {
                const auto* parallel=find_curve(curves,d.parallel_reference);
                if(!straight_support(parallel))return missing("Chybí platná úsečka pro rovnoběžnost.");
                datum_direction=straight_direction(parallel);
            }
        }
    }
    if(d.kind==DrawingDimensionKind::Chain&&d.chain_datum_only&&datum_direction&&!d.segments.empty()) {
        const auto direction=unit(*datum_direction),outward=perp(direction);
        const auto datum=resolve(view,curves,d.attachments[d.anchor_attachment],direction);
        if(!datum)return missing("Některá vazba není dostupná. Vyberte její náhradu.");
        kernel::ViewerDimension value;
        const auto point=add(*datum,mul(outward,8/view.scale+d.segments.front().layout.line_offset));
        value.witness_first={datum->x,datum->y,0};value.witness_second=value.witness_first;
        value.line_first={point.x,point.y,0};value.line_second={point.x+direction.x,point.y+direction.y,0};
        value.label_position=value.line_first;
        result.presentations={value};result.resolved_attachments.assign(d.attachments.size(),true);
        result.state=MeasurementState::Resolved;return result;
    }
    const bool radial = d.kind == DrawingDimensionKind::Radius || d.kind == DrawingDimensionKind::Diameter;
    if (radial) {
        const auto *curve = find_curve(curves, d.attachments[0].reference);
        if(curve&&curve->diameter_offset&&d.kind==DrawingDimensionKind::Diameter&&!d.segments.empty()) {
            auto a=point_at(*curve,d.attachments[0].parameter),b=add(a,*curve->diameter_offset);
            if(break_hidden(view,b)) {
                result.state=MeasurementState::Hidden;result.message="Reference kóty je skrytá přerušením pohledu.";return result;
            }
            auto direction=unit(sub(b,a));
            if((std::abs(direction.x)>=std::abs(direction.y)?direction.x:direction.y)<0) {
                std::swap(a,b);direction=mul(direction,-1);
            }
            const auto outward=perp(direction);const auto& layout=d.segments[0].layout;
            const auto shift=mul(outward,8/view.scale+layout.line_offset);
            const auto start=add(a,shift),end=add(b,shift);
            const auto label=add(mul(add(start,end),.5),add(mul(direction,layout.text_along),mul(outward,layout.text_outward)));
            kernel::ViewerDimension value;value.kind=kernel::ViewerDimensionKind::Linear;
            value.witness_first={a.x,a.y,0};value.witness_second={b.x,b.y,0};
            value.line_first={start.x,start.y,0};value.line_second={end.x,end.y,0};
            value.label_position=kernel::Vec3{label.x,label.y,0};
            value.measurement_direction={direction.x,direction.y,0};
            value.value=length(*curve->diameter_offset);value.label_prefix="⌀";value.driving=false;
            value.arrows_reversed=layout.arrows_reversed;
            result.resolved_attachments[0]=true;result.presentations={value};
            result.state=MeasurementState::Resolved;return result;
        }
        if(d.attachments[0].reference.semantic_key.starts_with(detail::cylinder_diameter_prefix))
            return missing("Některá vazba není dostupná. Vyberte její náhradu.");
        if (!curve || !curve->center || d.segments.empty())
            return missing("Vyberte kružnici nebo kruhový oblouk.");
        result.resolved_attachments[0] = true;
        const bool thread=curve->source.semantic_key.starts_with("thread:boundary:")&&d.kind==DrawingDimensionKind::Diameter;
        if (!curve->circular&&!thread) {
            result.state = MeasurementState::Hidden;
            result.message = "R/⌀ je skrytá v nekruhovém průmětu.";
            return result;
        }
        const auto original=std::ranges::find(view.measurement_geometry->curves,curve->source,&MeasurementCurve::source);
        const double radius = thread&&original!=view.measurement_geometry->curves.end()&&original->circle
            ? original->circle->radius : length(curve->cosine_axis);
        if (radius < 1e-9)
            return missing("Kružnice má nulový poloměr.");
        auto rim = point_at(*curve, d.attachments[0].parameter);
        auto direction = unit(sub(rim, *curve->center));
        if (length(direction) < .5)
            direction = unit(curve->cosine_axis);
        if(length(direction)<.5)direction=unit(curve->sine_axis);
        kernel::ViewerDimension value;
        value.kind = d.kind == DrawingDimensionKind::Radius ? kernel::ViewerDimensionKind::Radius
                                                            : kernel::ViewerDimensionKind::Diameter;
        value.witness_first = {curve->center->x, curve->center->y, 0};
        value.witness_second = {curve->center->x + direction.x * radius,
                                curve->center->y + direction.y * radius, 0};
        value.line_first = value.witness_first;
        value.line_second = value.witness_second;
        value.value = radial && d.kind == DrawingDimensionKind::Diameter ? radius * 2 : radius;
        value.label_prefix = d.kind == DrawingDimensionKind::Radius ? "R" : "⌀";
        value.driving = false;
        value.label_position =
            kernel::dimension_add(value.witness_first, {direction.x * (radius + 8 / view.scale),
                                                        direction.y * (radius + 8 / view.scale), 0});
        value = kernel::layout_dimension(value, {}, d.segments[0].layout);
        if(d.kind==DrawingDimensionKind::Radius&& !on_arc(*curve,{value.witness_second.x,value.witness_second.y})) {
            // A radial leader may pass through the centre to reach an arc on
            // the opposite side. Never attach it to the untrimmed circle.
            const Point2 center=*curve->center;
            const Point2 wanted{value.witness_second.x,value.witness_second.y};
            auto rim=sub(mul(center,2),wanted);
            if(!on_arc(*curve,rim)) {
                const auto first=point_at(*curve,0),last=point_at(*curve,1);
                rim=length(sub(first,wanted))<=length(sub(last,wanted))?first:last;
            }
            value.witness_second={rim.x,rim.y,0};value.line_second=value.witness_second;
            const auto before=unit(sub(wanted,center)),after=unit(sub(rim,center));
            const double distance=dot(sub({value.label_position->x,value.label_position->y},center),after);
            auto layout=d.segments[0].layout;
            layout.radius_rotation_degrees+=std::atan2(cross(before,after),dot(before,after))*180/pi;
            layout.text_along=distance-radius-8/view.scale;layout.text_outward=0;
            result.normalized_radius_layout=layout;
            value.label_position=kernel::Vec3{center.x+after.x*distance,center.y+after.y*distance,0};
        }
        if(thread&&original!=view.measurement_geometry->curves.end()&&original->thread) {
            value.display_text_override=original->thread->text;value.value=original->thread->nominal_diameter;
        }
        if(thread)for(const auto& annotation:view.model_annotations)
            if(annotation.source.owner_id==curve->source.owner_id&&annotation.source.instance_path==curve->source.instance_path&&
               annotation.source.semantic_id=="parameter:thread_designation"&&annotation.model_dimension) {
                value.display_text_override=annotation.model_dimension->display_text_override;break;
            }
        result.presentations = {value};
        result.state = MeasurementState::Resolved;
        return result;
    }
    if(d.kind==DrawingDimensionKind::Angular) {
        if(d.attachments.size()!=2||d.segments.size()!=1)return missing("Vyberte dvě přímé hrany pro úhlovou kótu.");
        const auto* first=find_curve(curves,d.attachments[0].reference);
        const auto* second=find_curve(curves,d.attachments[1].reference);
        const auto valid=[](const auto* curve){return straight_support(curve).has_value();};
        result.resolved_attachments={valid(first),valid(second)};
        if(!valid(first)||!valid(second)||d.attachments[0].kind!=DimensionAttachmentKind::Line||d.attachments[1].kind!=DimensionAttachmentKind::Line)
            return missing("Chybí přímá hrana úhlové kóty. Vyberte její náhradu.");
        if(first->source==second->source)return missing("Vyberte dvě různé přímé hrany.");
        const auto support1=*straight_support(first),support2=*straight_support(second);
        const auto u=unit(sub(support1.second,support1.first)),v=unit(sub(support2.second,support2.first));
        const auto ray1=mul(u,d.attachments[0].side),ray2=mul(v,d.attachments[1].side);
        const auto p1=point_at(*first,d.attachments[0].parameter),p2=point_at(*second,d.attachments[1].parameter);
        const auto middle=mul(add(p1,p2),.5);const double determinant=cross(u,v);
        const double sweep=std::atan2(cross(ray1,ray2),dot(ray1,ray2))*180/pi;
        Point2 center=middle;bool leaders=std::abs(determinant)<1e-9;
        if(!leaders) {
            center=add(p1,mul(u,cross(sub(p2,p1),v)/determinant));
            const double extent=std::max({length(sub(support1.second,support1.first)),length(sub(support2.second,support2.first)),length(sub(p2,p1)),1/view.scale});
            leaders=length(sub(center,middle))>10*extent+100/view.scale;
        }
        kernel::ViewerDimension value;value.kind=kernel::ViewerDimensionKind::Angular;value.value=std::abs(sweep);value.sweep_degrees=sweep;value.unit_suffix="°";value.driving=false;
        const auto& layout=d.segments[0].layout;
        if(leaders) {
            value.witness_first={p1.x,p1.y,0};value.witness_second={p2.x,p2.y,0};
            value.line_first={p1.x+ray1.x,p1.y+ray1.y,0};value.line_second={p2.x+ray2.x,p2.y+ray2.y,0};
            const auto label=add(middle,add(mul(ray1,layout.text_along),mul(perp(ray1),8/view.scale+layout.text_outward+layout.line_offset)));
            value.label_position=kernel::Vec3{label.x,label.y,0};value.arrows_reversed=layout.arrows_reversed;
        }else{
            const double radius=std::max(8/view.scale,std::min(length(sub(p1,center)),length(sub(p2,center)))*.6);
            value.witness_first={center.x,center.y,0};value.witness_second=value.witness_first;
            value.line_first={center.x+ray1.x*radius,center.y+ray1.y*radius,0};value.line_second={center.x+ray2.x*radius,center.y+ray2.y*radius,0};
            const double half=sweep*pi/360;const auto bisector=add(mul(ray1,std::cos(half)),mul(perp(ray1),std::sin(half)));
            value.label_position=kernel::Vec3{center.x+bisector.x*radius,center.y+bisector.y*radius,0};
            value=kernel::layout_dimension(value,{},layout);
        }
        result.presentations={value};result.angular_leaders={leaders};result.state=MeasurementState::Resolved;return result;
    }
    if (d.attachments.size() < 2 || d.segments.size() + 1 != d.attachments.size())
        return missing("Doplňte konce kóty.");
    const auto anchor = d.anchor_attachment;
    Point2 direction{1, 0};
    if (d.direction == DimensionDirection::Vertical)
        direction = {0, 1};
    else if (d.direction == DimensionDirection::Parallel) {
        const auto *curve = find_curve(curves, d.parallel_reference);
        result.direction_resolved =
            straight_support(curve).has_value();
        if (!result.direction_resolved)
            return missing("Chybí platná úsečka pro rovnoběžnost.");
        direction = straight_direction(curve);
    } else if (d.direction == DimensionDirection::Automatic &&
               (d.attachments[anchor].kind == DimensionAttachmentKind::Line||d.attachments[anchor+1].kind==DimensionAttachmentKind::Line)) {
        const auto& reference=d.attachments[anchor].kind==DimensionAttachmentKind::Line?d.attachments[anchor]:d.attachments[anchor+1];
        const auto *curve = find_curve(curves, reference.reference);
        if (!straight_support(curve))
            return missing("První úsečka není v pohledu dostupná.");
        direction = perp(straight_direction(curve));
    } else if (d.direction == DimensionDirection::Automatic) {
        const auto preliminary = [&](const auto &a) -> std::optional<Point2> {
            if (a.kind == DimensionAttachmentKind::Tangent) {
                const auto *c = find_curve(curves, a.reference);
                return c ? c->center : std::nullopt;
            }
            return resolve(view, curves, a, {1, 0});
        };
        const auto a = preliminary(d.attachments[anchor]), b = preliminary(d.attachments[anchor + 1]);
        if (a && b && length(sub(*b, *a)) > 1e-9)
            direction = unit(sub(*b, *a));
    }
    if(d.kind==DrawingDimensionKind::Chain&&d.direction==DimensionDirection::Automatic&&d.chain_direction)
        direction=unit(*d.chain_direction);
    std::vector<Point2> points;
    for (std::size_t i = 0; i < d.attachments.size(); ++i) {
        const auto p = resolve(view, curves, d.attachments[i], direction);
        result.resolved_attachments[i] = p.has_value();
        points.push_back(p.value_or(Point2{}));
    }
    if (std::ranges::any_of(result.resolved_attachments, [](bool ok) { return !ok; }))
        return missing("Některá vazba není dostupná. Vyberte její náhradu.");
    if (d.attachments[anchor].kind == DimensionAttachmentKind::Line) {
        const auto *first = find_curve(curves, d.attachments[anchor].reference);
        for (std::size_t i = 0; i < d.attachments.size(); ++i)
            if (d.attachments[i].kind == DimensionAttachmentKind::Line) {
                const auto *next = find_curve(curves, d.attachments[i].reference);
                // Retain the established numerical acceptance of existing
                // explicit linear dimensions, even at very fine text precision.
                if (!parallel_dimension_supports(first,next,d.style.decimals,1e-7)) {
                    result.resolved_attachments[i] = false;
                    return missing("Druhá úsečka musí být rovnoběžná s první.");
                }
            }
    }
    const auto outward = perp(direction);
    const double base = dot(points[anchor], outward) + 8 / view.scale;
    bool visible = false;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const auto &layout = d.segments[i].layout;
        const bool chain = d.kind == DrawingDimensionKind::Chain;
        const auto a = points[chain ? anchor : i], b = points[chain ? (i < anchor ? i : i + 1) : i + 1];
        const auto line_point = [&](Point2 p) {
            return add(mul(direction, dot(p, direction)), mul(outward, base + (chain ? d.segments[anchor].layout.line_offset : layout.line_offset)));
        };
        const auto start = line_point(a), end = line_point(b);
        const auto middle = d.symmetry_axis?add(mul(start,.75),mul(end,.25)):mul(add(start,end),.5);
        const auto text =
            chain ? add(end,mul(outward,layout.text_outward)) :
            add(middle, add(mul(direction, layout.text_along), mul(outward, layout.text_outward)));
        kernel::ViewerDimension value;
        value.witness_first = {a.x, a.y, 0};
        value.witness_second = {b.x, b.y, 0};
        value.line_first = {start.x, start.y, 0};
        value.line_second = {end.x, end.y, 0};
        value.label_position = kernel::Vec3{text.x, text.y, 0};
        value.value = std::abs(dot(sub(b, a), direction));
        value.arrows_reversed = layout.arrows_reversed;
        value.driving = false;
        visible |= value.value > 1e-9;
        result.presentations.push_back(value);
    }
    result.state = visible ? MeasurementState::Resolved : MeasurementState::Hidden;
    return result;
}
void refresh_drawing_dimension(const DrawingView &view, DrawingDimension &d) {
    const auto result = evaluate_drawing_dimension(view, d);
    if (result.state != MeasurementState::Resolved)
        return;
    if(result.normalized_radius_layout)d.segments.front().layout=*result.normalized_radius_layout;
    for (std::size_t i = 0; i < d.segments.size(); ++i) {
        d.segments[i].last_presentation = result.presentations[i];
        d.segments[i].last_angular_leaders=i<result.angular_leaders.size()&&result.angular_leaders[i];
    }
}
std::optional<std::pair<double,double>> detail::PaperLayout::extent(Point2 direction) {
    // All parallel dimensions on a view share one pass over its geometry.
    const auto key=std::pair{direction.x,direction.y};
    if(const auto found=extents_.find(key);found!=extents_.end())return found->second;
    double low=std::numeric_limits<double>::infinity(),high=-low;
    const auto include=[&](Point2 p){
        const double t=dot(mul(break_map(view_,p),view_.scale),direction);
        low=std::min(low,t);high=std::max(high,t);
    };
    for(const auto& edge:view_.projected_edges)if(!edge.hatch)for(auto p:edge.points)include(p);
    for(const auto& triangle:view_.projected_triangles)for(auto p:triangle.points)include(p);
    if(!std::isfinite(low)||!std::isfinite(high))return std::nullopt;
    return extents_.emplace(key,std::pair{low,high}).first->second;
}
namespace {
struct PaperLine {Point2 line,outward;};
std::optional<PaperLine> paper_line(const DrawingView& view,const DrawingDimension& d,std::size_t index) {
    if((d.kind!=DrawingDimensionKind::Linear&&d.kind!=DrawingDimensionKind::Chain)||
       d.chain_datum_only||view.scale<=0||index>=d.segments.size())return std::nullopt;
    const auto current=evaluate_drawing_dimension(view,d);
    if(current.state!=MeasurementState::Resolved||index>=current.presentations.size())return std::nullopt;
    auto probe=d;for(auto& segment:probe.segments)segment.layout.line_offset+=1;
    const auto shifted=evaluate_drawing_dimension(view,probe);
    if(shifted.state!=MeasurementState::Resolved||index>=shifted.presentations.size())return std::nullopt;
    const auto& a=current.presentations[index].line_first;
    const auto& b=shifted.presentations[index].line_first;
    const auto outward=unit({b.x-a.x,b.y-a.y});
    if(length(outward)<0.5)return std::nullopt;
    return PaperLine{{a.x,a.y},outward};
}
}
std::optional<detail::PaperClearance> detail::PaperLayout::capture(const DrawingDimension& d) {
    // A chain uses one shared spine.
    for(std::size_t i=0;i<d.segments.size();++i) {
        const auto anchor=paper_line(view_,d,i);if(!anchor)return std::nullopt;
        const auto bounds=extent(anchor->outward);if(!bounds)return std::nullopt;
        const double position=dot(mul(break_map(view_,anchor->line),view_.scale),anchor->outward);
        if(position<bounds->first-1e-7)return PaperClearance{i,anchor->outward,position-bounds->first};
        if(position>bounds->second+1e-7)return PaperClearance{i,anchor->outward,position-bounds->second};
    }
    return std::nullopt; // Internal dimensions stay attached to their witnesses.
}
void detail::PaperLayout::restore(DrawingDimension& d,const PaperClearance& saved) {
    const auto anchor=paper_line(view_,d,saved.segment);
    if(!anchor||dot(saved.outward,anchor->outward)<1-1e-8)return;
    const auto bounds=extent(anchor->outward);if(!bounds)return;
    const auto target=(saved.gap<0?bounds->first:bounds->second)+saved.gap;
    const auto line=mul(break_map(view_,anchor->line),view_.scale);
    const auto delta=target-dot(line,anchor->outward);
    if(std::abs(delta)<1e-10)return;
    const auto requested=break_map(view_,mul(add(line,mul(anchor->outward,delta)),1/view_.scale),true);
    drag_drawing_dimension(view_,d,saved.segment,2,sub(requested,anchor->line));
}
void retain_drawing_dimension_clearance(const DrawingView& before,const DrawingView& after,DrawingDimension& d) {
    if(before.camera!=after.camera)return;
    if(const auto clearance=detail::PaperLayout(before).capture(d))
        detail::PaperLayout(after).restore(d,*clearance);
}
bool erase_dimension_branch(const DrawingView& view, DrawingDimension& d, const std::string& id) {
    if(d.kind!=DrawingDimensionKind::Chain||d.chain_datum_only)return false;
    const auto found=std::ranges::find(d.segments,id,&DrawingDimensionSegment::id);
    if(found==d.segments.end())return false;
    const auto index=std::size_t(found-d.segments.begin());
    const auto evaluated=evaluate_drawing_dimension(view,d);
    if(!d.chain_direction&&evaluated.state==MeasurementState::Resolved) {
        // Freeze the established measuring axis before removing its first target.
        auto probe=d;for(auto& s:probe.segments)s.layout.line_offset+=1;
        const auto moved=evaluate_drawing_dimension(view,probe);
        const auto& a=evaluated.presentations.front();const auto& b=moved.presentations.front();
        d.chain_direction=Point2{b.line_first.y-a.line_first.y,a.line_first.x-b.line_first.x};
    }
    if(d.segments.size()==1) {
        d.chain_datum_only=true;d.segments.front().id=kernel::make_stable_id();
        d.segments.front().layout.text_along=0;d.segments.front().layout.text_outward=0;
        refresh_drawing_dimension(view,d);return true;
    }
    const auto datum=d.attachments[d.anchor_attachment];
    std::vector<DimensionAttachment> attachments{datum};
    for(std::size_t i=0;i<d.segments.size();++i)if(i!=index)
        attachments.push_back(d.attachments[i<d.anchor_attachment?i:i+1]);
    d.attachments=std::move(attachments);d.anchor_attachment=0;
    d.segments.erase(d.segments.begin()+index);
    if(!d.segments.empty())refresh_drawing_dimension(view,d);
    return true;
}
std::string drawing_dimension_text(const DrawingDimension &d, const kernel::ViewerDimension &value,
                                   bool unresolved) {
    // An unresolved Drawing dimension retains its last measured text; the
    // canvas displays it in red until its original reference is repaired.
    static_cast<void>(unresolved);
    auto style=sheet_dimension_style(d.style);
    if(style.text_override.empty()&&!value.display_text_override.empty())style.text_override=value.display_text_override;
    if(d.kind==DrawingDimensionKind::Diameter&&value.kind==kernel::ViewerDimensionKind::Linear) {
        auto nominal=value;nominal.kind=kernel::ViewerDimensionKind::Diameter;
        return sheet_dimension_text(nominal,style);
    }
    return sheet_dimension_text(value,style);
}
void drag_drawing_dimension(const DrawingView &view, DrawingDimension &d, std::size_t index, int handle,
                            Point2 delta) {
    const auto result = evaluate_drawing_dimension(view, d);
    if (result.state != MeasurementState::Resolved || index >= result.presentations.size())
        return;
    const auto &source = result.presentations[index];
    if(d.kind==DrawingDimensionKind::Chain) {
        // Recover the signed layout basis even for a target before the datum.
        auto probe=d;for(auto& s:probe.segments)s.layout.line_offset+=1;
        const auto moved=evaluate_drawing_dimension(view,probe).presentations[index];
        const Point2 outward{moved.line_first.x-source.line_first.x,moved.line_first.y-source.line_first.y};
        if(handle==0)d.segments[index].layout.text_outward+=dot(delta,outward);
        else for(auto& segment:d.segments)segment.layout.line_offset+=dot(delta,outward);
        refresh_drawing_dimension(view,d);return;
    }
    if(d.kind==DrawingDimensionKind::Angular) {
        auto& layout=d.segments[index].layout;
        const auto direction=unit({source.line_first.x-source.witness_first.x,source.line_first.y-source.witness_first.y});
        if(!result.angular_leaders.empty()&&result.angular_leaders[index]) {
            layout.text_along+=dot(delta,direction);layout.text_outward+=dot(delta,perp(direction));
        }else{
            layout=kernel::dragged_dimension_layout(source,{},layout,handle,dot(delta,direction),dot(delta,perp(direction)),true);
        }
        refresh_drawing_dimension(view,d);return;
    }
    const bool radial = source.kind == kernel::ViewerDimensionKind::Radius ||
                        source.kind == kernel::ViewerDimensionKind::Diameter;
    const auto a = radial ? source.witness_first : source.line_first,
               b = radial ? source.witness_second : source.line_second;
    auto direction = unit({b.x - a.x, b.y - a.y});
    // The layout basis is independent of the measuring direction's sign.
    if (!radial) {
        const auto copy = [&] {
            auto v = d;
            v.segments[index].layout.text_along += 1;
            return evaluate_drawing_dimension(view, v).presentations[index];
        }();
        direction = {copy.label_position->x - source.label_position->x,
                     copy.label_position->y - source.label_position->y};
    }
    auto &layout = d.segments[index].layout;
    if (radial) {
        layout = kernel::dragged_dimension_layout(source, {}, layout, handle, dot(delta, direction),
                                                  dot(delta, perp(direction)));
    } else {
        if (d.kind == DrawingDimensionKind::Chain) {
            for (auto& segment : d.segments) segment.layout.line_offset += dot(delta, perp(direction));
        } else layout.line_offset += dot(delta, perp(direction));
        if (handle == 0)
            layout.text_along += dot(delta, direction);
        if(d.symmetry_axis) {
            // Keep the label on the displayed half. It may move outside the
            // first witness, but must not be stranded past the clipped end.
            const auto next=evaluate_drawing_dimension(view,d).presentations[index];
            const Point2 normal=unit({next.line_second.x-next.line_first.x,next.line_second.y-next.line_first.y});
            const Point2 center{(next.line_first.x+next.line_second.x)*.5,(next.line_first.y+next.line_second.y)*.5};
            const double excess=dot(sub({next.label_position->x,next.label_position->y},center),normal)+2/view.scale;
            if(excess>0)layout.text_along-=excess/dot(direction,normal);
        }
    }
    refresh_drawing_dimension(view, d);
}
void place_drawing_dimension(const DrawingView &view, DrawingDimension &d, std::size_t segment,
                             Point2 point) {
    if(d.kind==DrawingDimensionKind::Angular&&segment<d.segments.size()) {
        auto result=evaluate_drawing_dimension(view,d);
        if(result.state!=MeasurementState::Resolved)return;
        if(!result.angular_leaders[0]) {
            const auto curves=dimension_curves(view,d);const auto* first=find_curve(curves,d.attachments[0].reference);const auto* second=find_curve(curves,d.attachments[1].reference);
            const auto center=result.presentations[0].witness_first;const auto requested=sub(point,{center.x,center.y});
            if(length(requested)>1e-9) {
                const auto support1=*straight_support(first),support2=*straight_support(second);
                const auto u=unit(sub(support1.second,support1.first)),v=unit(sub(support2.second,support2.first));
                bool chosen=false;
                for(int a:{1,-1})for(int b:{1,-1})if(!chosen) {
                    if(d.symmetry_axis&&a*d.attachments[0].side!=b*d.attachments[1].side)continue;
                    const auto r1=mul(u,a),r2=mul(v,b);const double sweep=std::atan2(cross(r1,r2),dot(r1,r2)),t=std::atan2(cross(r1,requested),dot(r1,requested));
                    if((sweep>=0?t>=-1e-9&&t<=sweep+1e-9:t<=1e-9&&t>=sweep-1e-9)){d.attachments[0].side=a;d.attachments[1].side=b;chosen=true;}
                }
                result=evaluate_drawing_dimension(view,d);const auto& shown=result.presentations[0];
                const double radius=std::hypot(shown.line_first.x-center.x,shown.line_first.y-center.y);
                d.segments[segment].layout.line_offset+=std::max(.1/view.scale,length(requested))-radius;
                d.segments[segment].layout.text_along=0;d.segments[segment].layout.text_outward=0;
                refresh_drawing_dimension(view,d);return;
            }
        }
    }
    const auto result = evaluate_drawing_dimension(view, d);
    if (result.state != MeasurementState::Resolved || segment >= result.presentations.size())
        return;
    const auto label = result.presentations[segment].label_position.value();
    if(d.kind==DrawingDimensionKind::Chain) {
        // Placement sets the common spine. Later text drags only slide along
        // their witness; they never displace a branch from its measured point.
        drag_drawing_dimension(view,d,segment,2,{point.x-label.x,point.y-label.y});
        if(d.chain_datum_only&&!d.chain_direction) {
            auto probe=d;for(auto& s:probe.segments)s.layout.line_offset+=1;
            const auto current=evaluate_drawing_dimension(view,d).presentations[segment];
            const auto shifted=evaluate_drawing_dimension(view,probe).presentations[segment];
            d.chain_direction=Point2{shifted.line_first.y-current.line_first.y,current.line_first.x-shifted.line_first.x};
            refresh_drawing_dimension(view,d);
        }
        return;
    }
    drag_drawing_dimension(view, d, segment, 0, {point.x - label.x, point.y - label.y});
}

namespace {
using nlohmann::json;
json ref_json(const kernel::EdgeReference &r) {
    return {{"owner", r.owner_id}, {"key", r.semantic_key}, {"instance_path", r.instance_path}};
}
kernel::EdgeReference ref_from(const json &j) { return {j.at("owner"), j.at("key"), j.at("instance_path")}; }
} // namespace
std::string serialize_drawing_dimensions(const std::vector<DrawingDimension> &dimensions) {
    auto rows = json::array();
    std::set<std::string> ids;
    for (const auto &d : dimensions) {
        validate_drawing_dimension(d);
        if (!ids.insert(d.id).second)
            throw std::invalid_argument("Duplicate drawing dimension");
        json j{{"id", d.id},
               {"view_id", d.view_id},
               {"anchor_attachment", d.anchor_attachment},
               {"kind", int(d.kind)},
               {"direction", int(d.direction)},
               {"parallel_reference", ref_json(d.parallel_reference)},
               {"style", document::dimension_text_style_json(d.style)}};
        if(d.chain_direction)j["chain_direction"]={d.chain_direction->x,d.chain_direction->y};
        if(d.symmetry_axis)j["symmetry_axis"]=ref_json(*d.symmetry_axis);
        if(d.chain_datum_only)j["chain_datum_only"]=true;
        if(!d.chain_group.empty())j["chain_group"]=d.chain_group;
        j["attachments"] = json::array();
        for (const auto &a : d.attachments)
            j["attachments"].push_back({{"kind", int(a.kind)},
                                        {"reference", ref_json(a.reference)},
                                        {"other_reference", ref_json(a.other_reference)},
                                        {"parameter", a.parameter},
                                        {"side", a.side}});
        j["segments"] = json::array();
        for (const auto &s : d.segments) {
            j["segments"].push_back(
                {{"id", s.id},
                 {"layout", document::dimension_layout_json(s.layout)},
                 {"angular_leaders",s.last_angular_leaders},
                 {"last_presentation", s.last_presentation
                                           ? document::dimension_geometry_json(*s.last_presentation)
                                           : json(nullptr)}});
            auto edits=json::array();
            for(const auto& e:s.witness_edits)edits.push_back({{"id",e.id},{"kind",int(e.kind)},{"side",e.side},{"first",e.first},{"last",e.last},{"offset",e.offset}});
            j["segments"].back()["witness_edits"]=std::move(edits);
        }
        rows.push_back(std::move(j));
    }
    return rows.dump();
}
std::vector<DrawingDimension> deserialize_drawing_dimensions(const std::string &text) {
    std::vector<DrawingDimension> result;
    std::set<std::string> ids;
    for (const auto &j : json::parse(text)) {
        DrawingDimension d;
        d.anchor_attachment = j.at("anchor_attachment");
        d.id = j.at("id");
        d.view_id = j.at("view_id");
        d.kind = DrawingDimensionKind(j.at("kind").get<int>());
        d.direction = DimensionDirection(j.at("direction").get<int>());
        d.parallel_reference = ref_from(j.at("parallel_reference"));
        if(j.contains("symmetry_axis"))d.symmetry_axis=ref_from(j.at("symmetry_axis"));
        if(j.contains("chain_direction"))d.chain_direction=Point2{j.at("chain_direction").at(0),j.at("chain_direction").at(1)};
        d.chain_datum_only=j.value("chain_datum_only",false);
        d.chain_group=j.value("chain_group",std::string{});
        d.style = document::dimension_text_style_from_json(j.at("style"));
        for (const auto &a : j.at("attachments"))
            d.attachments.push_back({DimensionAttachmentKind(a.at("kind").get<int>()),
                                     ref_from(a.at("reference")), ref_from(a.at("other_reference")),
                                     a.at("parameter"), a.at("side")});
        for (const auto &s : j.at("segments")) {
            DrawingDimensionSegment segment;
            segment.id = s.at("id");
            segment.layout = document::dimension_layout_from_json(s.at("layout"));
            segment.last_angular_leaders=s.value("angular_leaders",false);
            for(const auto& e:s.value("witness_edits",json::array()))
                segment.witness_edits.push_back({e.at("id"),WitnessEditKind(e.at("kind").get<int>()),e.at("side"),e.at("first"),e.at("last"),e.at("offset")});
            if (!s.at("last_presentation").is_null())
                segment.last_presentation = document::dimension_geometry_from_json(s.at("last_presentation"));
            d.segments.push_back(std::move(segment));
        }
        validate_drawing_dimension(d);
        if (!ids.insert(d.id).second)
            throw std::invalid_argument("Duplicate drawing dimension");
        result.push_back(std::move(d));
    }
    return result;
}
nlohmann::json detail::measurement_json(const MeasurementCurve &c) {
    json curve{
        {"source", ref_json(c.source)}, {"line", c.line}, {"points", json::array()}, {"circle", nullptr}};
    if(c.thread)curve["thread"]={{"designation",c.thread->text},{"nominal_diameter",c.thread->nominal_diameter}};
    for (auto p : c.points)
        curve["points"].push_back(document::dimension_vec_json(p));
    if (c.circle)
        curve["circle"] = {{"center", document::dimension_vec_json(c.circle->center)},
                           {"normal", document::dimension_vec_json(c.circle->normal)},
                           {"radial", document::dimension_vec_json(c.circle->radial)},
                           {"radius", c.circle->radius}};
    return curve;
}
nlohmann::json detail::measurement_json(const MeasurementPoint &p) {
    return {{"source", ref_json(p.source)}, {"position", document::dimension_vec_json(p.position)}};
}
std::string serialize_measurement_geometry(const DrawingView &view) {
    json j{{"curves", json::array()}, {"points", json::array()}};
    for(const auto& curve:view.measurement_geometry->curves)j["curves"].push_back(detail::measurement_json(curve));
    for(const auto& point:view.measurement_geometry->points)j["points"].push_back(detail::measurement_json(point));
    return j.dump();
}
void deserialize_measurement_geometry(DrawingView &view, const std::string &text) {
    detail::read_measurement_json(view,json::parse(text));
}
void detail::read_measurement_json(DrawingView &view,const nlohmann::json& j) {
    MeasurementGeometry data;
    std::set<std::tuple<std::string, std::string, std::string>> keys;
    for (const auto &c : j.at("curves")) {
        MeasurementCurve curve;
        curve.source = ref_from(c.at("source"));
        curve.line = c.at("line");
        if(c.contains("thread")) {
            const auto& saved=c.at("thread");curve.thread=ThreadDesignation{saved.at("designation"),saved.at("nominal_diameter")};
            if(curve.thread->text.empty()||!std::isfinite(curve.thread->nominal_diameter)||curve.thread->nominal_diameter<=0)
                throw std::invalid_argument("Invalid thread measuring metadata");
        }
        if (!curve.source.valid() || !keys.insert(key(curve.source)).second)
            throw std::invalid_argument("Invalid measuring curve identity");
        for (const auto &p : c.at("points"))
            curve.points.push_back(document::dimension_vec_from_json(p));
        if (!c.at("circle").is_null()) {
            const auto &a = c.at("circle");
            curve.circle =
                MeasurementCircle{document::dimension_vec_from_json(a.at("center")),
                                  document::dimension_vec_from_json(a.at("normal")),
                                  document::dimension_vec_from_json(a.at("radial")), a.at("radius")};
            if (!std::isfinite(curve.circle->radius) || curve.circle->radius <= 0 ||
                std::abs(kernel::dimension_dot(curve.circle->normal, curve.circle->normal) - 1) > 1e-6 ||
                std::abs(kernel::dimension_dot(curve.circle->radial, curve.circle->radial) - 1) > 1e-6 ||
                std::abs(kernel::dimension_dot(curve.circle->normal, curve.circle->radial)) > 1e-6)
                throw std::invalid_argument("Invalid measuring circle");
            for (auto p : curve.points) {
                const auto delta = kernel::dimension_sub(p, curve.circle->center);
                const double tolerance = std::max(1e-7, curve.circle->radius * 1e-7);
                if (std::abs(kernel::dimension_dot(delta, curve.circle->normal)) > tolerance ||
                    std::abs(std::sqrt(kernel::dimension_dot(delta, delta)) - curve.circle->radius) >
                        tolerance)
                    throw std::invalid_argument("Measuring circle does not match its source");
            }
        }
        if (curve.points.size() < 2)
            throw std::invalid_argument("Invalid measuring curve");
        data.curves.push_back(std::move(curve));
    }
    keys.clear();
    for (const auto &p : j.at("points")) {
        MeasurementPoint point{ref_from(p.at("source")), document::dimension_vec_from_json(p.at("position"))};
        if (!point.source.valid() || !keys.insert(key(point.source)).second)
            throw std::invalid_argument("Invalid measuring point identity");
        data.points.push_back(std::move(point));
    }
    view.measurement_geometry=share_measurement_geometry(std::move(data));
}
} // namespace zima::drawing
