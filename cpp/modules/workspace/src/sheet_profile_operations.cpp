#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/workspace/modeling_confirmation.hpp>

#include <zima/document/bend.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/sheet_profile.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/document/profile_targets.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/operation_input.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <ranges>
#include <set>

namespace zima::workspace {
namespace {
using V=kernel::Vec3;

V add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
V mul(V value,double factor){return {value.x*factor,value.y*factor,value.z*factor};}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
V unit(V value) {
    const auto length=std::sqrt(dot(value,value));
    if(!std::isfinite(length)||length<1e-12)
        throw std::invalid_argument("Sheet Profile frame is degenerate.");
    return mul(value,1/length);
}
V direction(const sketcher::Sketch& sketch,const std::array<double,2>& value) {
    return unit(add(mul(sketch.x_axis(),value[0]),mul(sketch.y_axis(),value[1])));
}

void numeric_frame(document::HistoryContainer& feature,sketcher::Sketch& sketch,
        V origin,V x,V y,V z) {
    x=unit(x);y=unit(y);z=unit(z);
    const double ry=std::asin(std::clamp(-x.z,-1.,1.));
    const double rx=std::abs(std::cos(ry))>1e-9?std::atan2(y.z,z.z):0;
    const double rz=std::abs(std::cos(ry))>1e-9?std::atan2(x.y,x.x):
        std::atan2(-y.x,y.y);
    auto& p=feature.placement;p={};p.x=origin.x;p.y=origin.y;p.z=origin.z;
    p.absolute_rotation_x=p.rotation_x=p.rotation_offset_x=
        rx*180/std::numbers::pi;
    p.absolute_rotation_y=p.rotation_y=p.rotation_offset_y=
        ry*180/std::numbers::pi;
    p.absolute_rotation_z=p.rotation_z=p.rotation_offset_z=
        rz*180/std::numbers::pi;
    sketch.plane=sketcher::SketchPlane::XY;sketch.plane_auto=false;
    sketch.plane_reference_owner_id.clear();sketch.plane_offset=0;
    sketch.resolved_origin=origin;sketch.resolved_x_axis=x;
    sketch.resolved_y_axis=y;sketch.resolved_normal=z;
}

double profile_width_side(document::FeatureParameters& width,
        std::size_t index,V origin,V axis,
        const kernel::ViewerReferenceGeometry& geometry) {
    const auto source=width.symmetric?0:index;
    auto& stored=width.sides[source];
    const auto side=width.effective_side(index);
    if(side.operation==document::FeatureSideOperation::None)return 0;
    if(side.operation!=document::FeatureSideOperation::Extrusion)
        throw std::invalid_argument("Sheet Profile width supports only extrusion sides.");
    if(side.extrusion_extent==document::EndCondition::Length)
        return side.length;
    if(side.extrusion_extent!=document::EndCondition::UpTo||
       side.targets.empty())
        throw std::invalid_argument("Select a Sheet Profile width target.");
    const auto sign=width.side_direction_sign(index);
    std::optional<double> distance;
    for(auto& requested:stored.targets) {
        const auto resolved=document::resolve_profile_target(requested,geometry);
        if(!resolved)
            throw std::invalid_argument(
                "An original Sheet Profile width target is unavailable.");
        requested=*resolved;
        const auto hit=document::axis_target_distance(origin,mul(axis,sign),
            requested);
        if(hit&&(!distance||*hit<*distance))distance=hit;
    }
    if(!distance)
        throw std::invalid_argument(
            "No Sheet Profile width target is on the selected side at this station.");
    const double corrected=*distance+side.up_to.length_correction;
    if(!std::isfinite(corrected)||corrected<.001||corrected>1000000)
        throw std::invalid_argument(
            "Sheet Profile width target and correction must define 0.001 to 1000000 mm.");
    return corrected;
}

std::pair<double,double> width_interval(document::SheetProfileParameters& profile,
        V origin,V axis,
        const kernel::ViewerReferenceGeometry& geometry) {
    document::validate_sheet_profile_width(profile);
    auto& width=profile.width;
    axis=unit(axis);
    const double first=profile_width_side(width,0,origin,axis,geometry);
    const double second=width.symmetric?first:
        profile_width_side(width,1,origin,axis,geometry);
    double low=0,high=0;
    if(width.effective_side(0).operation!=
            document::FeatureSideOperation::None) {
        const double end=width.side_direction_sign(0)*first;
        low=std::min(low,end);high=std::max(high,end);
    }
    if(width.effective_side(1).operation!=
            document::FeatureSideOperation::None) {
        const double end=width.side_direction_sign(1)*second;
        low=std::min(low,end);high=std::max(high,end);
    }
    if(high-low<.001)
        throw std::invalid_argument("Sheet Profile width is too small.");
    return {low,high};
}

using FlatEnvelope=std::array<std::vector<std::array<double,2>>,2>;

FlatEnvelope flat_width_envelope(document::SheetProfileParameters& profile,
        V origin,V length_axis,V width_axis,V local_width_axis,double length,
        const kernel::ViewerReferenceGeometry& geometry,V material = {}) {
    std::vector<double> stations{0.,length};
    auto& width=profile.width;
    for(std::size_t side_index=0;side_index<2;++side_index) {
        const auto source=width.symmetric?0:side_index;
        auto& stored=width.sides[source];
        const auto side=width.effective_side(side_index);
        if(side.operation!=document::FeatureSideOperation::Extrusion||
           side.extrusion_extent!=document::EndCondition::UpTo)
            continue;
        struct Line {double start{},end{};};
        std::vector<Line> planes;
        const auto sign=width.side_direction_sign(side_index);
        for(auto& requested:stored.targets) {
            const auto resolved=document::resolve_profile_target(
                requested,geometry);
            if(!resolved)
                throw std::invalid_argument(
                    "An original Sheet Profile width target is unavailable.");
            requested=*resolved;
            if(requested.kind!=document::EndTargetKind::Plane)continue;
            const auto denominator=dot(requested.fallback_normal,
                mul(width_axis,sign));
            if(std::abs(denominator)<1e-10)continue;
            const auto distance=[&](double station) {
                return dot(sub(requested.fallback_origin,
                    add(origin,mul(length_axis,station))),
                    requested.fallback_normal)/denominator+
                    side.up_to.length_correction+
                    std::min(0.,-dot(material,requested.fallback_normal)/denominator);
            };
            planes.push_back({distance(0),distance(length)});
        }
        // Every plane contributes an affine distance along a straight Flat.
        // Pair intersections are therefore the only possible switches of the
        // exact nearest-target envelope. Non-planar faces retain their
        // endpoint chord until an exact analytic face/plane intersection path
        // is available; never infer such a curve from display tessellation.
        for(std::size_t first=0;first<planes.size();++first)
            for(std::size_t second=first+1;second<planes.size();++second) {
                const double a=planes[first].start-planes[second].start;
                const double b=(planes[first].end-planes[first].start)-
                    (planes[second].end-planes[second].start);
                if(std::abs(b)<1e-12)continue;
                const double station=-a*length/b;
                if(station>1e-9&&station<length-1e-9)
                    stations.push_back(station);
            }
    }
    std::ranges::sort(stations);
    stations.erase(std::unique(stations.begin(),stations.end(),
        [&](double first,double second) {
            return std::abs(first-second)<=1e-9*std::max(1.,length);
        }),stations.end());
    FlatEnvelope result;
    for(const double station:stations) {
        const auto station_origin=add(origin,mul(length_axis,station));
        auto interval=width_interval(profile,station_origin,width_axis,
            geometry);
        const auto opposite=width_interval(profile,add(station_origin,material),width_axis,geometry);
        interval.first=std::max(interval.first,opposite.first);
        interval.second=std::min(interval.second,opposite.second);
        const std::array positions{interval.first,interval.second};
        for(std::size_t side=0;side<2;++side) {
            const auto point=add(station_origin,mul(width_axis,positions[side]));
            result[side].push_back({dot(sub(point,origin),local_width_axis),
                station});
        }
    }
    const auto remove_collinear=[](auto& chain) {
        for(std::size_t index=1;index+1<chain.size();) {
            const auto& first=chain[index-1];
            const auto& middle=chain[index];
            const auto& last=chain[index+1];
            const double cross_value=(middle[0]-first[0])*
                    (last[1]-first[1])-
                (middle[1]-first[1])*(last[0]-first[0]);
            const double scale=std::max({1.,std::abs(first[0]),
                std::abs(middle[0]),std::abs(last[0]),
                std::abs(last[1]-first[1])});
            if(std::abs(cross_value)<=1e-9*scale*scale)
                chain.erase(chain.begin()+static_cast<std::ptrdiff_t>(index));
            else ++index;
        }
    };
    remove_collinear(result[0]);remove_collinear(result[1]);
    // A Flat following a Bend can use the opposite local width direction.
    // Keep the envelope ordered in that Flat's authored coordinate frame.
    if(dot(width_axis,local_width_axis)<0)std::swap(result[0],result[1]);
    return result;
}

bool width_uses_up_to(const document::FeatureParameters& width) {
    return std::ranges::any_of(std::views::iota(std::size_t{},std::size_t{2}),
        [&](std::size_t index) {
            const auto side=width.effective_side(index);
            return side.operation==document::FeatureSideOperation::Extrusion&&
                side.extrusion_extent==document::EndCondition::UpTo;
        });
}

void store_length_interval(document::FeatureParameters& width,
        double first,double last) {
    if(last-first<.001)
        throw std::invalid_argument("Sheet Profile width is too small.");
    const auto magnitude=[&](std::size_t side) {
        return width.side_direction_sign(side)>0?last:-first;
    };
    const double side0=magnitude(0),side1=magnitude(1);
    const bool two=side0>=.001&&side1>=.001;
    width.symmetric=two&&std::abs(side0-side1)<=
        1e-9*std::max({1.,side0,side1});
    for(std::size_t index=0;index<2;++index) {
        auto& side=width.sides[index];
        const double length=index?side1:side0;
        side.operation=length>=.001?
            document::FeatureSideOperation::Extrusion:
            document::FeatureSideOperation::None;
        if(length>=.001)side.length=length;
        side.extrusion_extent=document::EndCondition::Length;
        side.targets.clear();side.up_to={};side.draft_angle_degrees=0;
    }
    if(width.symmetric) {
        width.sides[0].length=side0;
        width.sides[1].operation=document::FeatureSideOperation::None;
    }
}

std::pair<double,double> attached_width_interval(
        const document::HistoryContainer& profile,
        const sketcher::Sketch& driver,
        const kernel::ViewerReferenceGeometry& geometry) {
    const auto* edge=document::current_sheet_attachment_edge(
        profile.placement.references,geometry);
    if(!edge||edge->points.size()<2)
        throw std::invalid_argument(
            "Sheet Profile attachment edge has no usable width.");
    const auto axis=unit(driver.normal());
    double first=std::numeric_limits<double>::infinity();
    double last=-std::numeric_limits<double>::infinity();
    for(const auto point:edge->points) {
        const double coordinate=dot(sub(point,driver.resolved_origin),axis);
        first=std::min(first,coordinate);last=std::max(last,coordinate);
    }
    if(!std::isfinite(first)||!std::isfinite(last)||last-first<.001)
        throw std::invalid_argument(
            "Sheet Profile attachment edge is too short.");
    const double tolerance=1e-7*std::max(1.,last-first);
    if(std::abs(first)<=tolerance)first=0;
    if(std::abs(last)<=tolerance)last=0;
    // The persisted endpoint reference owns the Profile origin. A nonzero
    // interval on both sides would mean that the resolved route no longer
    // starts at that endpoint and must not be accepted as a valid attachment.
    if(first!=0&&last!=0)
        throw std::invalid_argument(
            "Sheet Profile origin is not an attachment-edge endpoint.");
    return {first,last};
}

std::optional<std::pair<double,double>> master_width_interval(
        const document::PartDocument& document,
        const document::HistoryContainer& profile) {
    const auto* master=document.find_container(
        profile.sheet_profile.master_feature_id);
    if(!master||(master->feature_kind!=document::FeatureKind::Bend&&
                master->feature_kind!=document::FeatureKind::Flat))
        return std::nullopt;
    const auto sketch_id=master->feature_kind==document::FeatureKind::Bend?
        master->bend.sketch_id:master->flat.sketch_id;
    const auto sketch=std::ranges::find(document.sketches,sketch_id,
        &sketcher::Sketch::id);
    if(sketch==document.sketches.end())return std::nullopt;
    if(master->feature_kind==document::FeatureKind::Flat) {
        const auto* first=sketch->find_point(sketch->id+":profile:point:0");
        const auto* last=sketch->find_point(sketch->id+":profile:point:1");
        if(!first||!last||last->x-first->x<.001)return std::nullopt;
        return std::pair{first->x,last->x};
    }
    const auto segment=std::ranges::find_if(sketch->segments,[](const auto& value) {
        return !value.construction;
    });
    if(segment==sketch->segments.end())return std::nullopt;
    const auto* first=sketch->find_point(segment->first_point_id);
    const auto* last=sketch->find_point(segment->second_point_id);
    if(!first||!last)return std::nullopt;
    const auto source=std::ranges::find(document.sketches,
        profile.sheet_profile.sketch_id,&sketcher::Sketch::id);
    if(source==document.sketches.end())return std::nullopt;
    const auto route=document::sheet_profile_route(*source,
        profile.sheet_profile.start_point_id);
    const auto span=std::ranges::find(route.spans,
        master->sheet_profile_binding.curve_id,
        &document::SheetProfileSpan::curve_id);
    if(span==route.spans.end()||
       span->kind!=document::SheetProfileSpanKind::Bend)return std::nullopt;
    const double map=span->turn_degrees>0?-1.:1.;
    std::array values{first->x*map,last->x*map};
    std::ranges::sort(values);
    if(values[1]-values[0]<.001)return std::nullopt;
    return std::pair{values[0],values[1]};
}

void set_bend_width(sketcher::Sketch& sketch,double first,double last) {
    if(last-first<.001)throw std::invalid_argument("Sheet Profile width is too small.");
    if(sketch.points.empty()&&sketch.segments.empty())
        document::initialize_bend_start_profile(sketch,last-first);
    const auto segment=std::ranges::find_if(sketch.segments,[](const auto& value) {
        return !value.construction;
    });
    if(segment==sketch.segments.end()||
       std::ranges::count_if(sketch.segments,[](const auto& value) {
           return !value.construction;
       })!=1)
        throw std::invalid_argument(
            "Generated Sheet Profile Bend start Sketch was modified.");
    auto* a=sketch.find_point(segment->first_point_id);
    auto* b=sketch.find_point(segment->second_point_id);
    if(!a||!b)throw std::invalid_argument("Sheet Profile Bend width endpoint is missing.");
    a->x=first;a->y=0;b->x=last;b->y=0;
    for(const auto& [suffix,value]:std::array<std::pair<const char*,double>,2>{{
            {":position:first",first},{":position:last",last}}}) {
        const auto dimension=std::ranges::find(sketch.dimensions,
            sketch.id+suffix,&sketcher::SketchDimension::id);
        if(dimension==sketch.dimensions.end())
            throw std::invalid_argument("Sheet Profile Bend width dimension is missing.");
        dimension->value=value;dimension->solution_side=std::signbit(value)?-1:1;
    }
    sketch.validate();
}

std::array<double,2> bend_start_interval(const sketcher::Sketch& sketch) {
    const auto segment=std::ranges::find_if(sketch.segments,
        [](const auto& value){return !value.construction;});
    if(segment==sketch.segments.end())
        throw std::invalid_argument(
            "Generated Sheet Profile Bend start edge is missing.");
    const auto* first=sketch.find_point(segment->first_point_id);
    const auto* last=sketch.find_point(segment->second_point_id);
    if(!first||!last)
        throw std::invalid_argument(
            "Generated Sheet Profile Bend start point is missing.");
    std::array result{first->x,last->x};
    std::ranges::sort(result);
    if(result[1]-result[0]<.001)
        throw std::invalid_argument(
            "Generated Sheet Profile Bend start edge is too short.");
    return result;
}

std::array<double,2> attached_profile_bend_offsets(
        const sketcher::Sketch& sketch) {
    std::array<double,2> result{};
    for(std::size_t index=0;index<result.size();++index) {
        const auto suffix=index?":position:last":":position:first";
        const auto dimension=std::ranges::find(sketch.dimensions,
            sketch.id+suffix,&sketcher::SketchDimension::id);
        if(dimension!=sketch.dimensions.end())
            result[index]=dimension->value;
    }
    return result;
}

void restore_attached_profile_bend_offsets(sketcher::Sketch& sketch,
        const std::array<double,2>& offsets) {
    // The generated first Bend always consumes the complete selected edge.
    // update_bend_sheet_profile() interprets these dimensions as offsets from
    // the two native edge endpoints, not as absolute width coordinates.  A
    // repeated Profile preparation used to write the edge width into one of
    // them through set_bend_width(), moving the Bend by that complete width
    // when Properties was merely reopened. Preserve only their independently
    // authored endpoint offsets across the width refresh.
    for(std::size_t index=0;index<offsets.size();++index) {
        const auto suffix=index?":position:last":":position:first";
        const auto dimension=std::ranges::find(sketch.dimensions,
            sketch.id+suffix,&sketcher::SketchDimension::id);
        if(dimension==sketch.dimensions.end())
            throw std::invalid_argument(
                "Generated Sheet Profile Bend offset dimension is missing.");
        dimension->value=offsets[index];
        dimension->solution_side=std::signbit(dimension->value)?-1:1;
    }
}

std::array<V,2> bend_end_width_edge(const sketcher::Sketch& sketch) {
    const auto segment=std::ranges::find_if(sketch.segments,
        [](const auto& value){return !value.construction;});
    if(segment==sketch.segments.end())
        throw std::invalid_argument(
            "Generated Sheet Profile Bend end edge is missing.");
    const auto* first=sketch.find_point(segment->first_point_id);
    const auto* last=sketch.find_point(segment->second_point_id);
    if(!first||!last)
        throw std::invalid_argument(
            "Generated Sheet Profile Bend end point is missing.");
    const std::array result{
        sketch.world_point(first->x,first->y),
        sketch.world_point(last->x,last->y)};
    if(std::sqrt(dot(sub(result[1],result[0]),sub(result[1],result[0])))<.001)
        throw std::invalid_argument(
            "Generated Sheet Profile Bend end edge is too short.");
    return result;
}

std::array<double,2> project_width_edge(const std::array<V,2>& edge,
        V origin,V axis) {
    std::array result{
        dot(sub(edge[0],origin),axis),
        dot(sub(edge[1],origin),axis)};
    std::ranges::sort(result);
    if(!std::isfinite(result[0])||!std::isfinite(result[1])||
       result[1]-result[0]<.001)
        throw std::invalid_argument(
            "Generated Sheet Profile joining edge is too short.");
    return result;
}

void set_flat_profile(sketcher::Sketch& sketch,double start_first,
        double start_last,double end_first,double end_last,double length,
        bool width_driver) {
    if(start_last-start_first<.001||end_last-end_first<.001||length<.001)
        throw std::invalid_argument("Sheet Profile Flat dimensions are too small.");
    sketch.points.clear();sketch.segments.clear();sketch.circles.clear();
    sketch.arcs.clear();sketch.ellipses.clear();sketch.elliptical_arcs.clear();
    sketch.bsplines.clear();sketch.texts.clear();sketch.symbols.clear();
    sketch.external_references.clear();sketch.constraints.clear();
    sketch.dimensions.clear();sketch.dimension_layouts.clear();
    sketch.corner_radii.clear();sketch.offsets.clear();sketch.curve_trims.clear();
    const std::array<std::pair<double,double>,4> values{{
        {start_first,0},{start_last,0},{end_last,length},{end_first,length}}};
    for(std::size_t index=0;index<values.size();++index) {
        auto point=sketcher::Sketch::create_point(values[index].first,
            values[index].second);
        point.id=sketch.id+":profile:point:"+std::to_string(index);
        sketch.points.push_back(std::move(point));
    }
    for(std::size_t index=0;index<values.size();++index) {
        auto segment=sketcher::Sketch::create_segment(
            sketch.points[index].id,sketch.points[(index+1)%values.size()].id);
        segment.id=sketch.id+":profile:edge:"+std::to_string(index);
        sketch.segments.push_back(std::move(segment));
    }
    const auto stabilize=[&](std::string id,const std::string& role) {
        const auto constraint=std::ranges::find(sketch.constraints,id,
            &sketcher::SketchConstraint::id);
        if(constraint==sketch.constraints.end())
            throw std::logic_error("Generated Flat constraint is missing.");
        constraint->id=sketch.id+role;
    };
    stabilize(sketch.add_point_on_line_constraint(
        sketch.points[0].id,"sketch_axis:x"),
        ":profile:constraint:base:first");
    stabilize(sketch.add_point_on_line_constraint(
        sketch.points[1].id,"sketch_axis:x"),
        ":profile:constraint:base:last");
    const bool tapered=std::abs(start_first-end_first)>1e-10||
        std::abs(start_last-end_last)>1e-10;
    if(!tapered)
        stabilize(sketch.add_point_pair_constraint(sketch.points[1].id,
            sketch.points[2].id,sketcher::ConstraintKind::Vertical),
            ":profile:constraint:right");
    stabilize(sketch.add_point_pair_constraint(sketch.points[2].id,
        sketch.points[3].id,sketcher::ConstraintKind::Horizontal),
        ":profile:constraint:top");
    if(!tapered)
        stabilize(sketch.add_point_pair_constraint(sketch.points[3].id,
            sketch.points[0].id,sketcher::ConstraintKind::Vertical),
            ":profile:constraint:left");
    for(const auto& [index,suffix]:
            std::array<std::pair<std::size_t,const char*>,2>{{
                {0,":position:first"},{1,":position:last"}}}) {
        auto dimension=sketch.create_point_dimension("sketch_origin",
            sketch.points[index].id,sketcher::DimensionKind::DistanceX);
        dimension.id=sketch.id+suffix;dimension.suppressed=!width_driver;
        dimension.placement=std::array{values[index].first,index?8.:-8.};
        sketch.dimensions.push_back(std::move(dimension));
    }
    if(tapered)
        for(const auto& [index,suffix]:
                std::array<std::pair<std::size_t,const char*>,2>{{
                    {3,":position:end:first"},{2,":position:end:last"}}}) {
            auto dimension=sketch.create_point_dimension("sketch_origin",
                sketch.points[index].id,sketcher::DimensionKind::DistanceX);
            dimension.id=sketch.id+suffix;dimension.locked=true;
            dimension.suppressed=true;
            dimension.placement=std::array{values[index].first,index==2?8.:-8.};
            sketch.dimensions.push_back(std::move(dimension));
        }
    auto height=sketch.create_point_dimension(sketch.points[1].id,
        sketch.points[2].id,sketcher::DimensionKind::DistanceY);
    height.id=sketch.id+":profile:length";height.locked=true;
    height.suppressed=true;sketch.dimensions.push_back(std::move(height));
    sketch.validate();
}

void set_flat_envelope_profile(sketcher::Sketch& sketch,
        const FlatEnvelope& envelope) {
    if(envelope[0].size()<2||envelope[1].size()<2||
       std::abs(envelope[0].front()[1]-envelope[1].front()[1])>1e-8||
       std::abs(envelope[0].back()[1]-envelope[1].back()[1])>1e-8)
        throw std::invalid_argument(
            "Sheet Profile Flat target envelope is invalid.");
    sketch.points.clear();sketch.segments.clear();sketch.circles.clear();
    sketch.arcs.clear();sketch.ellipses.clear();sketch.elliptical_arcs.clear();
    sketch.bsplines.clear();sketch.constraints.clear();
    sketch.dimensions.clear();sketch.dimension_layouts.clear();
    sketch.corner_radii.clear();sketch.offsets.clear();sketch.curve_trims.clear();
    std::vector<std::array<double,2>> values;
    values.reserve(envelope[0].size()+envelope[1].size());
    values.push_back(envelope[0].front());
    values.insert(values.end(),envelope[1].begin(),envelope[1].end());
    for(auto item=envelope[0].rbegin();item!=envelope[0].rend()-1;++item)
        values.push_back(*item);
    if(values.size()<4)
        throw std::invalid_argument(
            "Sheet Profile Flat target envelope is too small.");
    for(std::size_t index=0;index<values.size();++index) {
        auto point=sketcher::Sketch::create_point(values[index][0],
            values[index][1]);
        point.id=sketch.id+":profile:point:"+std::to_string(index);
        point.fixed=true;sketch.points.push_back(std::move(point));
    }
    for(std::size_t index=0;index<values.size();++index) {
        auto segment=sketcher::Sketch::create_segment(
            sketch.points[index].id,
            sketch.points[(index+1)%values.size()].id);
        segment.id=sketch.id+":profile:segment:"+std::to_string(index);
        sketch.segments.push_back(std::move(segment));
    }
    sketch.validate();
}

// The Flat's joining edge remains inherited. Its far edge is ordinary native
// Sketch geometry with zero-based X differences from the calculated envelope.
// The reference points are generated; authored dimensions/contacts remain in
// the native Sketch and may replace either initial difference dimension.
std::array<std::string,2> prepare_flat_end_corrections(sketcher::Sketch& sketch,
        const sketcher::Sketch& authored,double length,bool width_driver) {
    std::array<std::string,2> ends;
    double low=std::numeric_limits<double>::infinity(),high=-low;
    for(const auto& point:sketch.points)if(!point.construction&&std::abs(point.y-length)<1e-8) {
        if(point.x<low){low=point.x;ends[0]=point.id;}
        if(point.x>high){high=point.x;ends[1]=point.id;}
    }
    if(ends[0].empty()||ends[1].empty()||ends[0]==ends[1])
        throw std::invalid_argument("Generated Sheet Profile joining edge is too short.");
    const std::string reference_line=sketch.id+":end-reference:line";
    const bool existing=authored.find_point(sketch.id+":end-reference:first")!=nullptr;
    std::erase_if(sketch.constraints,[&](const auto& c){return c.id==sketch.id+":profile:constraint:right"||
        c.id==sketch.id+":profile:constraint:left"||c.id==sketch.id+":profile:constraint:top";});
    std::erase_if(sketch.dimensions,[&](const auto& d){return d.id==sketch.id+":position:end:first"||d.id==sketch.id+":position:end:last";});
    for(auto& point:sketch.points)point.fixed=!width_driver||point.y!=0.;
    for(std::size_t i=0;i<2;++i) {
        const auto suffix=i?":last":":first";
        const auto reference_id=sketch.id+":end-reference"+suffix;
        auto* endpoint=sketch.find_point(ends[i]);
        auto reference=sketcher::Sketch::create_point(endpoint->x,endpoint->y);
        reference.id=reference_id;reference.fixed=true;reference.construction=true;
        endpoint->fixed=false;
        if(existing)if(const auto* old=authored.find_point(ends[i]))endpoint->x=old->x;
        sketch.points.push_back(std::move(reference));
        sketcher::SketchConstraint contact;contact.id=sketch.id+":profile:constraint:end"+suffix;
        // Keep the endpoint on its station without restricting it to the finite
        // nominal width segment. Corrections may extend either end past it.
        contact.kind=sketcher::ConstraintKind::Horizontal;
        contact.first_point_id=reference_id;contact.second_point_id=ends[i];
        sketch.constraints.push_back(std::move(contact));
        if(!existing) {
            auto d=sketch.create_point_dimension(reference_id,ends[i],sketcher::DimensionKind::DistanceX);
            d.id=sketch.id+":difference:end"+suffix;d.value=i?0.:-0.;
            d.placement=std::array{(i?high:low),length+(i?8.:-8.)};sketch.dimensions.push_back(std::move(d));
        }
    }
    auto line=sketcher::Sketch::create_segment(sketch.id+":end-reference:first",sketch.id+":end-reference:last",true);
    line.id=reference_line;sketch.segments.push_back(std::move(line));
    if(existing) {
        const auto generated=[&](const std::string& id){return id.starts_with(sketch.id+":profile:")||
            id.starts_with(sketch.id+":position:")||id.starts_with(sketch.id+":end-reference:");};
        const auto retain=[&](auto& target,const auto& source){for(const auto& item:source)if(!generated(item.id))target.push_back(item);};
        retain(sketch.points,authored.points);retain(sketch.segments,authored.segments);
        retain(sketch.arcs,authored.arcs);retain(sketch.circles,authored.circles);
        retain(sketch.ellipses,authored.ellipses);retain(sketch.elliptical_arcs,authored.elliptical_arcs);
        retain(sketch.bsplines,authored.bsplines);retain(sketch.constraints,authored.constraints);
        retain(sketch.dimensions,authored.dimensions);
        sketch.external_references=authored.external_references;sketch.dimension_layouts=authored.dimension_layouts;
        sketch.texts=authored.texts;sketch.symbols=authored.symbols;sketch.corner_radii=authored.corner_radii;
        sketch.offsets=authored.offsets;sketch.curve_trims=authored.curve_trims;
    }
    for(std::size_t i=0;i<2;++i) {
        const auto suffix=i?":last":":first";
        const auto d=std::ranges::find(sketch.dimensions,sketch.id+":difference:end"+suffix,&sketcher::SketchDimension::id);
        if(d!=sketch.dimensions.end()&&d->driving&&!d->suppressed)
            sketch.find_point(ends[i])->x=sketch.find_point(sketch.id+":end-reference"+suffix)->x+d->value;
    }
    const auto solved=sketch.solve();
    if(solved.status==sketcher::SolveStatus::Conflicting||solved.status==sketcher::SolveStatus::Invalid)
        throw std::invalid_argument("Sheet Profile Flat end constraints cannot be solved.");
    if(sketch.find_point(ends[1])->x-sketch.find_point(ends[0])->x<.001)
        throw std::invalid_argument("Generated Sheet Profile joining edge is too short.");
    sketch.validate();return ends;
}

void hide_generated_bend_dimensions(document::HistoryContainer& feature,
        sketcher::Sketch& start,bool width_driver) {
    for(auto& dimension:start.dimensions)
        if(dimension.id==start.id+":position:first"||
           dimension.id==start.id+":position:last")
            dimension.suppressed=!width_driver;
    for(std::size_t stage=0;stage<feature.bend.auxiliary_sketches.size();
            ++stage) {
        auto& serialized=feature.bend.auxiliary_sketches[stage];
        auto sketch=sketcher::Sketch::from_serialized(serialized);
        // Every generated Bend owns only its end-profile corner corrections.
        // The route/path and start width remain visible solely on the master.
        for(auto& dimension:sketch.dimensions)
            dimension.suppressed=!width_driver&&stage==0;
        serialized=sketch.serialized();
    }
}

std::optional<double> referenced_sheet_thickness(
        const document::HistoryContainer& profile,
        const kernel::ViewerReferenceGeometry& geometry) {
    for(const auto& reference:profile.placement.references) {
        const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& value) {
            return value.reference.owner_id==reference.owner_id&&
                value.reference.semantic_key==reference.semantic_key&&
                value.reference.instance_path==reference.instance_path;
        });
        if(edge==geometry.edges.end())continue;
        for(const auto& side:edge->edge_treatment_side_references)
            if(std::isfinite(side.sheet_thickness)&&side.sheet_thickness>=.001)
                return side.sheet_thickness;
    }
    return std::nullopt;
}

struct Child {
    document::HistoryContainer feature;
    sketcher::Sketch sketch;
};

Child child_for(const document::PartDocument& before,
        const document::HistoryContainer& profile,
        const document::SheetProfileSpan& span,
        const std::map<std::string,const document::HistoryContainer*>& old) {
    Child result;
    if(const auto found=old.find(span.curve_id);found!=old.end()) {
        result.feature=*found->second;
        const auto sketch_id=result.feature.feature_kind==document::FeatureKind::Bend?
            result.feature.bend.sketch_id:result.feature.flat.sketch_id;
        const auto sketch=std::ranges::find(before.sketches,sketch_id,
            &sketcher::Sketch::id);
        if(sketch==before.sketches.end()||sketch->owner_container_id!=result.feature.id)
            throw std::invalid_argument("Sheet Profile child Sketch is missing.");
        result.sketch=*sketch;
    } else {
        result.feature=document::PartDocument::create_sketch_container();
        result.sketch=sketcher::Sketch::create_default();
        result.sketch.owner_container_id=result.feature.id;
        result.feature.name=span.kind==document::SheetProfileSpanKind::Bend?
            "Ohyb":"Tabule";
    }
    result.feature.feature_kind=span.kind==document::SheetProfileSpanKind::Bend?
        document::FeatureKind::Bend:document::FeatureKind::Flat;
    result.feature.combine_mode=document::CombineMode::Add;
    result.feature.suppressed=profile.suppressed;
    result.feature.sheet_profile_binding.parent_id=profile.id;
    result.feature.sheet_profile_binding.curve_id=span.curve_id;
    result.feature.sheet_profile_binding.reversed=span.reversed;
    result.sketch.owner_container_id=result.feature.id;
    result.sketch.name=result.feature.name;
    return result;
}

std::vector<std::size_t> executable_order(std::size_t count,std::size_t bend) {
    std::vector<std::size_t> result;result.reserve(count);result.push_back(bend);
    for(auto index=bend;index>0;--index)result.push_back(index-1);
    for(auto index=bend+1;index<count;++index)result.push_back(index);
    return result;
}

std::array<double,2> rotate2(std::array<double,2> value,double angle) {
    const auto c=std::cos(angle),s=std::sin(angle);
    return {value[0]*c-value[1]*s,value[0]*s+value[1]*c};
}

void transform_route_tail(sketcher::Sketch& driver,
        const document::SheetProfileRoute& route,
        std::array<double,2> old_origin,
        std::array<double,2> new_origin,double rotation) {
    std::set<std::string> point_ids;
    if(!route.spans.empty())point_ids.insert(route.spans.front().end_point_id);
    for(std::size_t index=1;index<route.spans.size();++index) {
        const auto& span=route.spans[index];
        point_ids.insert(span.start_point_id);point_ids.insert(span.end_point_id);
        if(span.kind==document::SheetProfileSpanKind::Bend) {
            const auto arc=std::ranges::find(route.evaluated.arcs,span.curve_id,
                &sketcher::SketchArc::id);
            if(arc!=route.evaluated.arcs.end())
                point_ids.insert(arc->center_point_id);
        }
    }
    for(const auto& id:point_ids) {
        const auto* source=route.evaluated.find_point(id);
        auto* target=driver.find_point(id);
        if(!source||!target)throw std::invalid_argument(
            "Sheet Profile route point is missing during master edit.");
        const auto shifted=rotate2(
            {source->x-old_origin[0],source->y-old_origin[1]},rotation);
        target->x=new_origin[0]+shifted[0];
        target->y=new_origin[1]+shifted[1];
    }
}

void update_master_flat_route(sketcher::Sketch& driver,
        const document::SheetProfileRoute& route,
        const sketcher::Sketch& edited) {
    if(route.spans.empty()||route.spans.front().kind!=
            document::SheetProfileSpanKind::Flat)
        throw std::invalid_argument("Sheet Profile master is not a Flat span.");
    double low=std::numeric_limits<double>::infinity(),high=-low;
    for(const auto& point:edited.points)if(point.id.starts_with(edited.id+":profile:")) {
        low=std::min(low,point.y);high=std::max(high,point.y);
    }
    const double length=high-low;
    if(!std::isfinite(length)||length<.001)
        throw std::invalid_argument(
            "Sheet Profile master Flat length is too small.");
    const auto& span=route.spans.front();
    const std::array new_end{
        span.start[0]+span.start_tangent[0]*length,
        span.start[1]+span.start_tangent[1]*length};
    transform_route_tail(driver,route,span.end,new_end,0);
    auto* end=driver.find_point(span.end_point_id);
    if(!end)throw std::invalid_argument(
        "Sheet Profile master Flat endpoint is missing.");
    end->x=new_end[0];end->y=new_end[1];
}

void update_master_bend_route(sketcher::Sketch& driver,
        const document::SheetProfileRoute& route,
        const document::HistoryContainer& parent,
        const document::HistoryContainer& edited,double thickness) {
    if(route.spans.empty()||route.spans.front().kind!=
            document::SheetProfileSpanKind::Bend)
        throw std::invalid_argument("Sheet Profile master is not a Bend span.");
    const auto& span=route.spans.front();
    const int turn=span.turn_degrees>0?1:-1;
    const double radius=edited.bend.radius+document::profile_inner_offset(
        parent.sheet_profile.material_side,turn,thickness);
    if(!std::isfinite(radius)||radius<.001||
       !std::isfinite(edited.bend.angle_degrees)||
       edited.bend.angle_degrees<=0||edited.bend.angle_degrees>180)
        throw std::invalid_argument(
            "Sheet Profile master Bend radius or angle is invalid.");
    const auto source_arc=std::ranges::find(driver.arcs,span.curve_id,
        &sketcher::SketchArc::id);
    if(source_arc==driver.arcs.end())throw std::invalid_argument(
        "Sheet Profile master Bend arc is missing.");
    // An attached Profile seed owns driving R and angle dimensions.  Editing
    // its real first Bend must update those authoritative values together
    // with the native points; otherwise the next constraint evaluation
    // restores the old route and repeated edits appear as an accumulated
    // displacement.  Unconstrained authored routes keep the coordinate-only
    // path below.
    for(auto& dimension:driver.dimensions) {
        if(!dimension.driving||dimension.suppressed)continue;
        if((dimension.kind==sketcher::DimensionKind::Radius||
                dimension.kind==sketcher::DimensionKind::Diameter)&&
                dimension.geometry_id==span.curve_id) {
            dimension.value=dimension.kind==sketcher::DimensionKind::Diameter?
                2*radius:radius;
        } else if(dimension.kind==sketcher::DimensionKind::AngleThreePoint) {
            const std::set<std::string> references{
                dimension.first_point_id,dimension.second_point_id,
                dimension.geometry_id};
            if(references==std::set<std::string>{source_arc->start_point_id,
                    source_arc->center_point_id,source_arc->end_point_id})
                dimension.value=edited.bend.angle_degrees;
        }
    }
    const double sweep=static_cast<double>(turn)*
        edited.bend.angle_degrees*std::numbers::pi/180.;
    const std::array radial{
        static_cast<double>(turn)*span.start_tangent[1],
        static_cast<double>(-turn)*span.start_tangent[0]};
    const std::array center{
        span.start[0]-radial[0]*radius,
        span.start[1]-radial[1]*radius};
    const auto end_radial=rotate2(radial,sweep);
    const std::array new_end{
        center[0]+end_radial[0]*radius,
        center[1]+end_radial[1]*radius};
    const double old_sweep=span.turn_degrees*std::numbers::pi/180.;
    transform_route_tail(driver,route,span.end,new_end,sweep-old_sweep);
    auto arc=std::ranges::find(driver.arcs,span.curve_id,
        &sketcher::SketchArc::id);
    auto* center_point=driver.find_point(arc->center_point_id);
    if(!center_point)throw std::invalid_argument(
        "Sheet Profile master Bend center is missing.");
    center_point->x=center[0];center_point->y=center[1];arc->radius=radius;
    const auto* raw_start=driver.find_point(arc->start_point_id);
    const auto* raw_end=driver.find_point(arc->end_point_id);
    if(!raw_start||!raw_end)throw std::invalid_argument(
        "Sheet Profile master Bend endpoint is missing.");
    arc->start_angle=std::atan2(raw_start->y-center[1],
        raw_start->x-center[0]);
    arc->end_angle=std::atan2(raw_end->y-center[1],
        raw_end->x-center[0]);
    while(arc->end_angle<=arc->start_angle)
        arc->end_angle+=2*std::numbers::pi;
    if(arc->end_angle-arc->start_angle>std::numbers::pi+1e-8)
        throw std::invalid_argument(
            "Sheet Profile master Bend edit reversed its authored arc.");
}
}

void resolve_sheet_feature_drafts(document::PartDocument& next,
        const std::vector<std::string>& ids,kernel::ViewerReferenceGeometry references) {
    document::PartDocument carrier;
    carrier.document_id=next.document_id;
    carrier.user_parameters=next.user_parameters;
    carrier.physical_parameters=next.physical_parameters;
    carrier.document_units=next.document_units;
    carrier.document_precision=next.document_precision;
    std::set<std::string> boundary_providers;
    for(const auto& id:ids)if(const auto* feature=next.find_container(id)) {
        const document::HistoryContainer* parent{};
        if(next.sheet_from_body_binding_for_child(id,&parent)&&parent&&
                !parent->sheet_from_body.boundary_graph.empty()&&
                boundary_providers.insert(parent->id).second)
            append_reference_geometry(references,document::load_viewer_reference_geometry(
                nlohmann::json::parse(parent->sheet_from_body.boundary_graph)));
        carrier.history.push_back(*feature);
        carrier.history_order.push_back({document::PartHistoryKind::Feature,id});
        for(const auto& sketch:next.sketches)if(sketch.owner_container_id==id)
            carrier.sketches.push_back(sketch);
    }
    carrier.history_cursor=carrier.history_order.size();
    carrier.resolve_constructions(std::move(references));
    for(auto& feature:carrier.history) {
        // Geometric preparation failures belong to the owning definition just
        // like failures during reference settling of the complete document.
        next.reference_errors.erase(feature.id);
        if(const auto error=carrier.reference_errors.find(feature.id);error!=carrier.reference_errors.end())
            next.reference_errors[feature.id]=error->second;
        *next.find_container(feature.id)=std::move(feature);
    }
    for(auto& sketch:carrier.sketches)
        *std::ranges::find(next.sketches,sketch.id,&sketcher::Sketch::id)=std::move(sketch);
}

PreparedSheetProfile prepare_sheet_profile(const document::PartDocument& before,
        document::HistoryContainer profile,sketcher::Sketch driver,
        kernel::ViewerReferenceGeometry references,bool adopt_master_width) {
    const auto* existing=before.find_container(profile.id);
    if(existing) {
        const auto old=std::ranges::find(before.sketches,
            existing->sheet_profile.sketch_id,&sketcher::Sketch::id);
        if(existing->feature_kind!=document::FeatureKind::SheetProfile||
           existing->feature_id!=profile.feature_id||
           existing->feature_parent_id!=profile.feature_parent_id||
           existing->container_origin!=profile.container_origin||
           old==before.sketches.end()||driver.id!=old->id)
            throw std::invalid_argument(
                "Sheet Profile editing must preserve its container and Sketch identities.");
    } else if(profile.id.empty()||profile.feature_id.empty()||
              before.find_container(driver.owner_container_id))
        throw std::invalid_argument("A new Sheet Profile requires new identities.");
    if(profile.feature_kind!=document::FeatureKind::SheetProfile||
       profile.sheet_profile.sketch_id!=driver.id||
       driver.owner_container_id!=profile.id)
        throw std::invalid_argument("Sheet Profile must own its one driving Sketch.");
    document::validate_native_metadata_text(profile.name);
    if(profile.name.empty())throw std::invalid_argument("Specify a Sheet Profile name.");
    document::normalize_container_front_references(profile.placement.references);
    if(!document::valid_profile_side(profile.sheet_profile.material_side,
            profile.sheet_profile.sheet_attachment))
        throw std::invalid_argument("Invalid Sheet Profile material side.");

    // Resolve only the ordinary parent placement before reading the route.
    // This carrier has no kernel operation and cannot publish any scene.
    document::PartDocument carrier;carrier.document_id=before.document_id;
    carrier.history={profile};carrier.sketches={driver};
    append_reference_geometry(references,before.origin_viewer_mesh().original_references);
    append_reference_geometry(references,
        before.construction_viewer_mesh().original_references);
    const auto inherited=referenced_sheet_thickness(profile,references);
    const auto attachment_direction=
        document::bend_attachment_profile_direction(
            profile.placement.references,references);
    if(profile.sheet_profile.sheet_attachment) {
        if(!attachment_direction||!inherited)
            throw std::invalid_argument(
                "Sheet Profile requires a straight sheet boundary with a planar joining face.");
        if(profile.placement.orientation_back||
           profile.placement.orientation_quarter_turns||
           profile.placement.rotation_offset_x!=0||
           profile.placement.rotation_offset_y!=0||
           profile.placement.rotation_offset_z!=0)
            throw std::invalid_argument(
                "Sheet Profile attachment orientation is derived from its sheet edge.");
    }
    carrier.resolve_constructions(references);
    profile=std::move(carrier.history.front());
    driver=std::move(carrier.sketches.front());
    // The attached route is authored as the outer branch. Its positive first
    // turn therefore has material toward the arc centre.
    if(profile.sheet_profile.sheet_attachment)
        profile.sheet_profile.material_side=1;
    auto route=document::sheet_profile_route(driver,
        profile.sheet_profile.start_point_id);
    profile.sheet_profile.start_point_id=route.start_point_id;
    if(route.spans.empty()||
       (profile.sheet_profile.sheet_attachment&&
        route.spans.front().kind!=document::SheetProfileSpanKind::Bend))
        throw std::invalid_argument(
            "An attached Sheet Profile must start with its driving Bend.");
    const std::size_t master_index=0;
    const auto width_axis=unit(driver.normal());

    profile.sheet_profile.width.sketch_id=driver.id;
    const bool endpoint_width=profile.sheet_profile.sheet_attachment&&
        !document::sheet_attachment_at_midpoint(profile.placement.references);
    auto interval=endpoint_width
        ?attached_width_interval(profile,driver,references)
        :width_interval(profile.sheet_profile,driver.resolved_origin,
            width_axis,references);
    const bool width_edited=existing&&
        profile.sheet_profile.width!=existing->sheet_profile.width;
    bool adopted_width=false;
    const auto* existing_master=existing?before.find_container(existing->sheet_profile.master_feature_id):nullptr;
    if(adopt_master_width&&!endpoint_width&&existing&&!width_edited&&
       !(existing_master&&existing_master->sheet_profile_binding.width)&&
       !width_uses_up_to(profile.sheet_profile.width))
        if(const auto authored=master_width_interval(before,*existing)) {
            adopted_width=std::abs(authored->first-interval.first)>1e-9||
                std::abs(authored->second-interval.second)>1e-9;
            if(adopted_width)interval=*authored;
        }
    const auto [width_first,width_last]=interval;
    if(endpoint_width) {
        profile.sheet_profile.width.symmetric=false;
        profile.sheet_profile.width.reversed_sides=width_last<=0;
    }
    if(endpoint_width||adopted_width)
        store_length_interval(profile.sheet_profile.width,
            width_first,width_last);
    const auto defaults=document::sheet_metal_defaults(before);
    if(profile.sheet_profile.sheet_attachment)
        profile.sheet_profile.thickness_override=false;
    const double thickness=profile.sheet_profile.thickness_override?
        profile.sheet_profile.thickness:
        (profile.sheet_profile.sheet_attachment?*inherited:
            inherited.value_or(defaults.thickness_mm.value_or(1.0)));
    profile.sheet_profile.thickness=thickness;
    document::validate_sheet_metal_defaults({thickness,defaults.k_factor});

    std::map<std::string,const document::HistoryContainer*> old_children;
    std::set<std::string> old_ids;
    if(existing) {
        old_ids.insert(existing->id);
        for(const auto& feature:before.history)
            if(feature.sheet_profile_binding.parent_id==existing->id) {
                old_ids.insert(feature.id);
                if(!old_children.emplace(feature.sheet_profile_binding.curve_id,
                        &feature).second)
                    throw std::invalid_argument(
                        "Sheet Profile contains duplicate child bindings.");
            }
    }
    std::vector<Child> logical;logical.reserve(route.spans.size());
    auto route_origin=driver.world_point(
        route.spans.front().start[0],route.spans.front().start[1]);
    bool station_targets=!endpoint_width&&
        width_uses_up_to(profile.sheet_profile.width);
    auto span_profile=profile.sheet_profile;
    auto span_interval=interval;
    const auto nominal_width_edge=[&](V origin) {
        const auto station=station_targets
            ?width_interval(span_profile,origin,width_axis,references)
            :span_interval;
        return std::array<V,2>{
            add(origin,mul(width_axis,station.first)),
            add(origin,mul(width_axis,station.second))};
    };
    auto incoming_width_edge=nominal_width_edge(route_origin);
    std::optional<sketcher::Sketch> previous_bend_end;
    double carried_outer_offset=0.;
    bool previous_own_width=false;
    for(std::size_t index=0;index<route.spans.size();++index) {
        const auto& span=route.spans[index];
        auto child=child_for(before,profile,span,old_children);
        const bool own_width=child.feature.sheet_profile_binding.width.has_value();
        span_profile=profile.sheet_profile;
        if(own_width)span_profile.width=*child.feature.sheet_profile_binding.width;
        station_targets=(!endpoint_width||own_width)&&width_uses_up_to(span_profile.width);
        span_interval=own_width?width_interval(span_profile,route_origin,width_axis,references):interval;
        if(own_width||previous_own_width)incoming_width_edge=nominal_width_edge(route_origin);
        const auto tangent=direction(driver,span.start_tangent);
        const auto left=unit(cross(width_axis,tangent));
        if(span.kind==document::SheetProfileSpanKind::Flat) {
            const bool follows_bend=previous_bend_end.has_value();
            auto flat_origin=route_origin;
            auto flat_x=width_axis;
            auto flat_y=tangent;
            auto flat_normal=left;
            if(previous_bend_end) {
                // A Bend end Sketch is a width/thickness section: X is the
                // joining edge, Y is the sheet normal and its plane normal is
                // the outgoing flange direction.  Convert those roles into
                // the following Flat's width/length/surface-normal frame.
                flat_origin=previous_bend_end->resolved_origin;
                flat_x=previous_bend_end->resolved_x_axis;
                flat_y=previous_bend_end->resolved_normal;
                flat_normal=mul(previous_bend_end->resolved_y_axis,-1);
            }
            const auto local_width=project_width_edge(incoming_width_edge,
                flat_origin,flat_x);
            child.feature.flat.sketch_id=child.sketch.id;
            child.feature.flat.sheet_attachment=false;
            child.feature.flat.thickness_override=true;
            child.feature.flat.thickness=thickness;
            // The Bend end frame already carries the physical material side:
            // +Y points through the sheet while this Flat's normal is -Y.
            // Applying the parent's side again flips the downstream sheet to
            // the opposite side after editing an attached Bend.
            child.feature.flat.direction=follows_bend?
                document::ExtrusionDirection::Reverse:
                profile.sheet_profile.material_side==0?document::ExtrusionDirection::Symmetric:
                profile.sheet_profile.material_side>0?document::ExtrusionDirection::Forward:
                document::ExtrusionDirection::Reverse;
            numeric_frame(child.feature,child.sketch,flat_origin,
                flat_x,flat_y,flat_normal);
            const auto flat_end_origin=add(flat_origin,mul(flat_y,span.length));
            const auto nominal_end=station_targets
                ?nominal_width_edge(flat_end_origin)
                :std::array<V,2>{
                    add(incoming_width_edge[0],mul(flat_y,span.length)),
                    add(incoming_width_edge[1],mul(flat_y,span.length))};
            const auto local_end_width=project_width_edge(nominal_end,
                flat_origin,flat_x);
            const auto authored_flat=child.sketch;
            if(station_targets) {
                const auto extrusion=child.feature.flat.direction;
                const auto first_skin=extrusion==document::ExtrusionDirection::Symmetric
                    ?add(flat_origin,mul(flat_normal,-.5*thickness)):flat_origin;
                auto envelope=flat_width_envelope(span_profile,
                    first_skin,flat_y,width_axis,flat_x,span.length,references,
                    mul(flat_normal,extrusion==document::ExtrusionDirection::Reverse?-thickness:thickness));
                // A preceding Bend owns its two endpoint corrections. Keep
                // that exact shared edge while subsequent envelope stations
                // continue to follow their selected Up-to faces.
                if(index>0) {
                    envelope[0].front()[0]=local_width[0];
                    envelope[1].front()[0]=local_width[1];
                }
                if(envelope[0].size()>2||envelope[1].size()>2)
                    set_flat_envelope_profile(child.sketch,envelope);
                else set_flat_profile(child.sketch,envelope[0].front()[0],
                    envelope[1].front()[0],envelope[0].back()[0],envelope[1].back()[0],
                    span.length,index==master_index);
            } else set_flat_profile(child.sketch,local_width[0],local_width[1],
                local_end_width[0],local_end_width[1],span.length,
                index==master_index);
            const auto end_ids=prepare_flat_end_corrections(child.sketch,authored_flat,span.length,index==master_index);
            if(station_targets)for(std::size_t side=0;side<2;++side) {
                const auto& width=span_profile.width;
                const auto target_side=width.side_direction_sign(0)*dot(width_axis,flat_x)>0
                    ?1-side:side;
                const auto limit=width.effective_side(target_side);
                if(limit.operation!=document::FeatureSideOperation::Extrusion||
                        limit.extrusion_extent!=document::EndCondition::UpTo)continue;
                const auto* reference=child.sketch.find_point(child.sketch.id+(side?":end-reference:last":":end-reference:first"));
                const double delta=child.sketch.find_point(end_ids[side])->x-reference->x;
                if((side?delta:-delta)>1e-7)
                    throw std::invalid_argument("Sheet Profile Flat correction exceeds its target surface.");
            }
            static_cast<void>(document::flat_request(child.feature,child.sketch,defaults));
            route_origin=flat_end_origin;
            for(std::size_t side=0;side<2;++side) {
                const auto* endpoint=child.sketch.find_point(end_ids[side]);
                incoming_width_edge[side]=child.sketch.world_point(endpoint->x,endpoint->y);
            }
            previous_bend_end.reset();
        } else {
            const bool attached_start=
                profile.sheet_profile.sheet_attachment&&index==master_index&&!own_width;
            const int turn=span.turn_degrees>0?1:-1;
            const auto inner_offset=document::profile_inner_offset(
                profile.sheet_profile.material_side,turn,thickness);
            const double inner_radius=span.radius-inner_offset;
            if(inner_radius<-1e-8)
                throw std::invalid_argument(
                    "Sheet Profile thickness exceeds an outer Bend radius.");
            // Signed distance to the outer skin in the local left direction.
            const double outer_offset=turn*(inner_offset-thickness);
            // route_origin already contains the material-side displacement
            // produced by the preceding Bend. Apply only the change needed by
            // this Bend, otherwise consecutive same-side turns accumulate a
            // second sheet-thickness gap at their shared edge.
            const auto outer_start=add(route_origin,mul(left,
                outer_offset-carried_outer_offset));
            const auto inward=mul(left,static_cast<double>(turn));
            const auto along=mul(width_axis,static_cast<double>(-turn));
            child.feature.bend.sketch_id=child.sketch.id;
            child.feature.bend.sheet_attachment=attached_start;
            child.feature.bend.thickness_override=!attached_start;
            child.feature.bend.thickness=thickness;
            child.feature.bend.radius_follows_thickness=false;
            child.feature.bend.radius=std::max(0.,inner_radius);
            child.feature.bend.angle_degrees=std::abs(span.turn_degrees);
            if(index==master_index) {
                child.feature.value_locks.erase("radius");
                child.feature.value_locks.erase("angle");
            } else {
                child.feature.value_locks.insert("radius");
                child.feature.value_locks.insert("angle");
            }
            numeric_frame(child.feature,child.sketch,outer_start,along,inward,tangent);
            if(attached_start) {
                // The first generated Bend is the real edge-attached feature,
                // not a detached numeric copy of the parent's preview frame.
                // Retain the numeric frame for reference-free draft display,
                // then consume exactly the same persisted references and
                // native endpoint update path as the ordinary Bend command.
                child.feature.placement=profile.placement;
                child.sketch.plane_auto=true;
                child.sketch.plane=sketcher::SketchPlane::XY;
                child.sketch.plane_offset=0;
            }
            const auto local_width=project_width_edge(incoming_width_edge,
                outer_start,along);
            const auto offsets=attached_start&&endpoint_width
                ?attached_profile_bend_offsets(child.sketch)
                :std::array<double,2>{};
            set_bend_width(child.sketch,local_width[0],local_width[1]);
            if(attached_start&&endpoint_width)
                restore_attached_profile_bend_offsets(child.sketch,offsets);
            document::prepare_bend_sketches(child.feature,child.sketch,defaults);
            if(attached_start) {
                // Resolve the real edge-attached Bend before constructing any
                // downstream span.  The following Flat must consume the
                // Bend's calculated end frame, not the parent's approximate
                // route frame.
                document::PartDocument bend_carrier;
                bend_carrier.document_id=before.document_id;
                bend_carrier.history={child.feature};
                bend_carrier.sketches={child.sketch};
                bend_carrier.resolve_constructions(references);
                child.feature=std::move(bend_carrier.history.front());
                child.sketch=std::move(bend_carrier.sketches.front());
                // Persist the end frame derived from the real attachment
                // result. Downstream Profile spans consume this exact frame.
                document::prepare_bend_sketches(child.feature,child.sketch,
                    defaults);
            }
            auto nominal_end=sketcher::Sketch::from_serialized(
                child.feature.bend.auxiliary_sketches[1]);
            const auto local_end_width=station_targets
                ?project_width_edge(nominal_width_edge(
                    nominal_end.resolved_origin),nominal_end.resolved_origin,
                    nominal_end.resolved_x_axis)
                :bend_start_interval(child.sketch);
            document::set_bend_end_profile_reference_interval(child.feature,
                local_end_width[0],local_end_width[1]);
            document::prepare_bend_sketches(child.feature,child.sketch,
                defaults);
            hide_generated_bend_dimensions(child.feature,child.sketch,
                index==master_index);
            static_cast<void>(document::bend_request(child.feature,
                child.sketch,defaults));
            previous_bend_end=sketcher::Sketch::from_serialized(
                child.feature.bend.auxiliary_sketches[1]);
            incoming_width_edge=bend_end_width_edge(*previous_bend_end);
            route_origin=previous_bend_end->resolved_origin;
            carried_outer_offset=outer_offset;
        }
        if(own_width)child.feature.sheet_profile_binding.width=span_profile.width;
        previous_own_width=own_width;
        logical.push_back(std::move(child));
    }
    profile.sheet_profile.master_feature_id=logical[master_index].feature.id;

    const auto* owner=existing?before.body_owner_for_object(existing->id):
        before.body_history.find(before.body_history.active_body_id());
    if(!owner)throw std::invalid_argument(
        "Activate an editable Body before creating a Sheet Profile.");
    if(owner->derived_copy)throw std::invalid_argument(
        "A derived Body cannot be edited directly.");
    if(owner->scope.id!=before.body_history.active_body_id())
        throw std::invalid_argument("Activate the Body owning this Sheet Profile.");
    auto graph=before.body_history;auto body=*owner;
    std::size_t insertion=body.cursor;
    if(existing) {
        const auto parent=std::ranges::find(body.entries,existing->id,
            &document::PartHistoryEntry::id);
        if(parent==body.entries.end())
            throw std::invalid_argument("Sheet Profile is missing from Body history.");
        insertion=static_cast<std::size_t>(parent-body.entries.begin());
    }
    std::size_t removed_before{};
    for(std::size_t index=0;index<body.entries.size();++index)
        if(old_ids.contains(body.entries[index].id)&&index<body.cursor)
            ++removed_before;
    std::erase_if(body.entries,[&](const auto& entry) {
        return old_ids.contains(entry.id);
    });
    body.cursor-=std::min(body.cursor,removed_before);
    const auto order=executable_order(logical.size(),master_index);
    std::vector<document::PartHistoryEntry> group{{
        document::PartHistoryKind::Feature,profile.id}};
    for(const auto index:order)group.push_back({
        document::PartHistoryKind::Feature,logical[index].feature.id});
    body.entries.insert(body.entries.begin()+static_cast<std::ptrdiff_t>(insertion),
        group.begin(),group.end());
    if(insertion<=body.cursor)body.cursor+=group.size();
    graph.update_body(std::move(body));

    auto next=before;
    std::erase_if(next.history,[&](const auto& feature) {
        return old_ids.contains(feature.id);
    });
    std::erase_if(next.sketches,[&](const auto& sketch) {
        return old_ids.contains(sketch.owner_container_id);
    });
    next.history.push_back(std::move(profile));next.sketches.push_back(std::move(driver));
    for(const auto index:order) {
        next.history.push_back(logical[index].feature);
        next.sketches.push_back(logical[index].sketch);
    }
    next.set_body_history(std::move(graph));
    // The generated attached Bend must consume the same edge and endpoint
    // packet as its parent before the first cyan preview is published.
    std::vector<std::string> draft_ids;
    for(const auto& entry:group)draft_ids.push_back(entry.id);
    resolve_sheet_feature_drafts(next,draft_ids,std::move(references));
    next.validate_sheet_profiles();
    PreparedSheetProfile result{std::move(next),{}};
    for(const auto& child:logical)result.logical_children.push_back(child.feature.id);
    return result;
}

bool refresh_attached_sheet_profiles_from_source(
        document::PartDocument& current,const std::string& source_container_id,
        const kernel::ViewerReferenceGeometry& references) {
    const auto* source=current.find_container(source_container_id);
    if(!source)return false;
    const std::array source_owners{source->id,source->feature_id,
        source->container_origin.id};
    std::vector<std::string> dependents;
    for(const auto& feature:current.history) {
        if(feature.feature_kind!=document::FeatureKind::SheetProfile||
           !feature.sheet_profile.sheet_attachment||
           !feature.placement.reference_valid)
            continue;
        const auto* owner=current.body_owner_for_object(feature.id);
        if(!owner||owner->scope.id!=current.body_history.active_body_id())
            continue;
        if(std::ranges::any_of(feature.placement.references,
                [&](const auto& reference) {
                    return std::ranges::find(source_owners,
                        reference.owner_id)!=source_owners.end();
                }))
            dependents.push_back(feature.id);
    }
    bool changed=false;
    for(const auto& id:dependents) {
        const auto* profile=current.find_container(id);
        if(!profile||!profile->placement.reference_valid)continue;
        const auto driver=std::ranges::find(current.sketches,
            profile->sheet_profile.sketch_id,&sketcher::Sketch::id);
        if(driver==current.sketches.end())
            throw std::invalid_argument(
                "Attached Sheet Profile driver Sketch is missing.");
        auto prepared=prepare_sheet_profile(current,*profile,*driver,
            references);
        if(prepared.document.serialized()==current.serialized())continue;
        current=std::move(prepared.document);changed=true;
    }
    return changed;
}

bool refresh_sheet_profile_definitions(document::PartDocument& current,
        const kernel::ViewerReferenceGeometry& references,
        const document::HistoryReferenceViews& boundary_views) {
    const document::HistoryReferenceResolver resolver(references,boundary_views);
    std::vector<std::string> profiles;
    for(const auto& feature:current.history)
        if(feature.feature_kind==document::FeatureKind::SheetProfile&&!feature.suppressed)
            profiles.push_back(feature.id);
    bool changed=false;
    for(const auto& id:profiles) {
        const auto* profile=current.find_container(id);
        const auto* body=current.body_owner_for_object(id);
        if(!profile||!body||body->suppressed||body->derived_copy||!profile->placement.reference_valid)continue;
        const auto entry=std::ranges::find(body->entries,id,&document::PartHistoryEntry::id);
        if(entry==body->entries.end()||static_cast<std::size_t>(entry-body->entries.begin())>=body->cursor)continue;
        const auto driver=std::ranges::find(current.sketches,profile->sheet_profile.sketch_id,&sketcher::Sketch::id);
        if(driver==current.sketches.end())continue;
        try {
            auto input=current;auto active=input.body_history;
            const auto original_active=active.active_body_id();
            active.activate(body->scope.id);input.set_body_history(std::move(active));
            // Regeneration consumes the same input boundary as creation and
            // placement. The generated children may already trim this edge
            // out of the final Body; they cannot replace their own source.
            auto local_references=references;resolver.enter(id,local_references);
            auto next=prepare_sheet_profile(input,*profile,*driver,std::move(local_references)).document;
            auto restored=next.body_history;restored.activate(original_active);next.set_body_history(std::move(restored));
            for(const auto& feature:next.history)if(feature.sheet_profile_binding.parent_id==id)
                next.reference_errors.erase(feature.id);
            const bool sketches_changed=next.sketches.size()!=current.sketches.size()||
                std::ranges::any_of(next.sketches,[&](const auto& sketch){
                    const auto old=std::ranges::find(current.sketches,sketch.id,&sketcher::Sketch::id);
                    return old==current.sketches.end()||old->serialized()!=sketch.serialized();
                });
            const bool definitions_changed=next.history.size()!=current.history.size()||
                std::ranges::any_of(next.history,[&](const auto& feature){
                    const auto* old=current.find_container(feature.id);return !old||*old!=feature;
                });
            if(sketches_changed||definitions_changed||next.body_history.bodies()!=current.body_history.bodies()||
                    next.reference_errors!=current.reference_errors) {
                current=std::move(next);changed=true;
            }
        } catch(const std::exception& error) {
            // Retain the last valid frames and all authored corrections for
            // repair; stale generated material must not count as a success.
            for(const auto& feature:current.history)if(feature.sheet_profile_binding.parent_id==id) {
                auto& message=current.reference_errors[feature.id];
                if(message!=error.what()){message=error.what();changed=true;}
            }
        }
    }
    return changed;
}

PreparedSheetProfile prepare_sheet_profile_master_edit(
        const document::PartDocument& before,
        document::HistoryContainer edited,sketcher::Sketch edited_sketch,
        kernel::ViewerReferenceGeometry references) {
    const auto* existing=before.find_container(edited.id);
    if(!existing||existing->sheet_profile_binding.parent_id.empty()||
       existing->feature_kind!=edited.feature_kind||
       (edited.feature_kind!=document::FeatureKind::Flat&&
        edited.feature_kind!=document::FeatureKind::Bend))
        throw std::invalid_argument(
            "Only a generated Sheet Profile Flat or Bend can use master editing.");
    const auto* parent=before.find_container(
        existing->sheet_profile_binding.parent_id);
    if(!parent||parent->feature_kind!=document::FeatureKind::SheetProfile)
        throw std::invalid_argument(
            "Edit this generated feature through its parent Profile Sketch.");
    const bool master=parent->sheet_profile.master_feature_id==existing->id;
    const auto old_sketch=std::ranges::find(before.sketches,
        edited_sketch.id,&sketcher::Sketch::id);
    if(old_sketch==before.sketches.end()||
       old_sketch->owner_container_id!=existing->id||
       edited.feature_id!=existing->feature_id||
       edited.feature_parent_id!=existing->feature_parent_id||
       edited.container_origin!=existing->container_origin)
        throw std::invalid_argument(
            "Sheet Profile master edit must preserve native identities.");

    if(edited.sheet_profile_binding.width!=existing->sheet_profile_binding.width||edited.value_locks!=existing->value_locks) {
        auto allowed=*existing;
        allowed.sheet_profile_binding.width=edited.sheet_profile_binding.width;
        allowed.value_locks=edited.value_locks;
        if(allowed!=edited||edited_sketch.serialized()!=old_sketch->serialized())
            throw std::invalid_argument("Invalid Sheet Profile child binding");
        auto intermediate=before;
        *intermediate.find_container(edited.id)=std::move(edited);
        const auto driver=std::ranges::find(intermediate.sketches,
            parent->sheet_profile.sketch_id,&sketcher::Sketch::id);
        if(driver==intermediate.sketches.end())
            throw std::invalid_argument("Sheet Profile driver Sketch is missing.");
        return prepare_sheet_profile(intermediate,*parent,*driver,std::move(references),false);
    }
    if(!master) {
        edited.placement=existing->placement;
        edited.sheet_profile_binding=existing->sheet_profile_binding;
        auto allowed=*existing;
        const bool flat=existing->feature_kind==document::FeatureKind::Flat;
        if(!flat) {
            allowed.bend.auxiliary_sketches[1]=edited.bend.auxiliary_sketches[1];
            allowed.bend.corner=edited.bend.corner;
        }
        if(edited!=allowed||(!flat&&edited_sketch.serialized()!=old_sketch->serialized()))
            throw std::invalid_argument(
                "A generated Profile Bend permits only its end corrections and corner closure.");
        auto intermediate=before;
        *intermediate.find_container(edited.id)=std::move(edited);
        if(flat)*std::ranges::find(intermediate.sketches,edited_sketch.id,&sketcher::Sketch::id)=std::move(edited_sketch);
        auto* pending_parent=intermediate.find_container(parent->id);
        const auto driver=std::ranges::find(intermediate.sketches,
            pending_parent->sheet_profile.sketch_id,&sketcher::Sketch::id);
        if(driver==intermediate.sketches.end())
            throw std::invalid_argument("Sheet Profile driver Sketch is missing.");
        return prepare_sheet_profile(intermediate,*pending_parent,*driver,
            std::move(references));
    }

    auto intermediate=before;
    // Placement and material direction belong to the parent route. The native
    // master editor contributes its classic width/radius/angle/thickness/K
    // values without detaching the child from that route.
    edited.placement=existing->placement;
    edited.sheet_profile_binding=existing->sheet_profile_binding;
    *intermediate.find_container(edited.id)=edited;
    *std::ranges::find(intermediate.sketches,edited_sketch.id,
        &sketcher::Sketch::id)=edited_sketch;
    auto* pending_parent=intermediate.find_container(parent->id);
    auto driver=std::ranges::find(intermediate.sketches,
        pending_parent->sheet_profile.sketch_id,&sketcher::Sketch::id);
    if(driver==intermediate.sketches.end())throw std::invalid_argument(
        "Sheet Profile driver Sketch is missing.");
    const auto route=document::sheet_profile_route(*driver,
        pending_parent->sheet_profile.start_point_id);
    const double old_thickness=existing->feature_kind==
            document::FeatureKind::Flat
        ?existing->flat.thickness:existing->bend.thickness;
    const double thickness=edited.feature_kind==document::FeatureKind::Flat
        ?edited.flat.thickness:edited.bend.thickness;
    if(!std::isfinite(thickness)||thickness<.001)
        throw std::invalid_argument(
            "Sheet Profile thickness must be at least 0.001 mm.");
    if(std::abs(thickness-old_thickness)>1e-10) {
        pending_parent->sheet_profile.thickness=thickness;
        pending_parent->sheet_profile.thickness_override=true;
    }
    if(edited.feature_kind==document::FeatureKind::Flat)
        update_master_flat_route(*driver,route,edited_sketch);
    else update_master_bend_route(*driver,route,*pending_parent,edited,
        pending_parent->sheet_profile.thickness_override?
            pending_parent->sheet_profile.thickness:old_thickness);
    driver->validate();
    const auto updated=document::sheet_profile_route(*driver,
        pending_parent->sheet_profile.start_point_id);
    if(updated.spans.empty()||updated.spans.front().curve_id!=
            existing->sheet_profile_binding.curve_id)
        throw std::invalid_argument(
            "Sheet Profile constraints prevented the master edit.");
    return prepare_sheet_profile(intermediate,*pending_parent,*driver,
        std::move(references));
}

bool commit_sheet_profile(Workspace& live,const kernel::OcctKernel& kernel,
        const std::string& id,document::HistoryContainer profile,
        sketcher::Sketch driver) {
    auto* state=live.open_part(id);
    if(!state)throw std::invalid_argument("Sheet Profile is available only in a Part.");
    const auto& before=state->session.document();
    const auto existing_driver=std::ranges::find(before.sketches,driver.id,&sketcher::Sketch::id);
    const auto* existing=before.find_container(profile.id);
    const auto* owner=before.body_owner_for_object(profile.id);
    if(existing&&*existing==profile&&existing_driver!=before.sketches.end()&&
       existing_driver->serialized()==driver.serialized()&&owner&&!owner->derived_copy&&
       owner->scope.id==before.body_history.active_body_id())return false;
    auto references=construction_reference_source_geometry(
        state->session.calculated_boundaries());
    if(profile.sheet_profile.sheet_attachment)
        if(const auto* input=calculated_operation_input(state->session,
                before.find_container(profile.id)?profile.id:std::string{}))
            references=document::sheet_attachment_reference_geometry(input->mesh);
    auto prepared=prepare_sheet_profile(before,std::move(profile),
        std::move(driver),std::move(references));
    if(prepared.document.serialized()==before.serialized())return false;
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(kernel,
        prepared.document,&state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(prepared.document),
        std::move(calculated));
    return true;
}

bool commit_sheet_profile_master_edit(Workspace& live,
        const kernel::OcctKernel& kernel,const std::string& id,
        document::HistoryContainer edited,sketcher::Sketch edited_sketch) {
    auto* state=live.open_part(id);
    if(!state)throw std::invalid_argument(
        "Sheet Profile is available only in a Part.");
    const auto& before=state->session.document();
    const auto* existing=before.find_container(edited.id);
    const auto source=std::ranges::find(before.sketches,edited_sketch.id,&sketcher::Sketch::id);
    if(existing&&*existing==edited&&source!=before.sketches.end()&&
            source->serialized()==edited_sketch.serialized())return false;
    auto references=construction_reference_source_geometry(
        state->session.calculated_boundaries());
    if(const auto* parent=before.find_container(edited.sheet_profile_binding.parent_id);
            parent&&parent->sheet_profile.sheet_attachment)
        if(const auto* input=calculated_operation_input(state->session,parent->id))
            references=document::sheet_attachment_reference_geometry(input->mesh);
    PreparedSheetProfile prepared;
    try {
        prepared=prepare_sheet_profile_master_edit(before,edited,edited_sketch,std::move(references));
    } catch(const std::invalid_argument& error) {
        const auto* attempt=ModelingConfirmationAttempt::current();
        const auto* existing=before.find_container(edited.id);
        if(!attempt||!attempt->applies(before)||!existing||
           edited.sheet_profile_binding.parent_id.empty()||
           edited.sheet_profile_binding.width==existing->sheet_profile_binding.width)throw;
        // Keep the last valid generated frames for repair. Only the authored
        // extent changes; the shared confirmation owns failed-result reuse.
        auto allowed=*existing;allowed.sheet_profile_binding.width=edited.sheet_profile_binding.width;
        allowed.value_locks=edited.value_locks;
        if(edited!=allowed)throw;
        prepared.document=before;
        *prepared.document.find_container(edited.id)=std::move(allowed);
        prepared.document.validate_sheet_profiles();
        prepared.document.reference_errors[edited.id]=error.what();
    }
    if(prepared.document.serialized()==before.serialized())return false;
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(kernel,
        prepared.document,&state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(prepared.document),
        std::move(calculated));
    return true;
}

bool explode_sheet_profile(Workspace& live,const kernel::OcctKernel& kernel,
        const std::string& id,const std::string& profile_id) {
    auto* state=live.open_part(id);
    if(!state)throw std::invalid_argument("Sheet Profile is available only in a Part.");
    const auto& before=state->session.document();
    const auto* profile=before.find_container(profile_id);
    if(!profile||profile->feature_kind!=document::FeatureKind::SheetProfile)
        throw std::invalid_argument("Sheet Profile does not exist.");
    const auto* owner=before.body_owner_for_object(profile_id);
    if(!owner||owner->scope.id!=before.body_history.active_body_id())
        throw std::invalid_argument("Activate the Body owning this Sheet Profile.");
    auto next=before;
    for(auto& feature:next.history)
        if(feature.sheet_profile_binding.parent_id==profile_id)
            feature.sheet_profile_binding={};
    std::erase_if(next.history,[&](const auto& feature) {
        return feature.id==profile_id;
    });
    std::erase_if(next.sketches,[&](const auto& sketch) {
        return sketch.owner_container_id==profile_id;
    });
    auto graph=next.body_history;auto body=*graph.find(owner->scope.id);
    const auto row=std::ranges::find(body.entries,profile_id,
        &document::PartHistoryEntry::id);
    if(row==body.entries.end())
        throw std::invalid_argument("Sheet Profile is missing from Body history.");
    const auto index=static_cast<std::size_t>(row-body.entries.begin());
    body.entries.erase(row);if(index<body.cursor)--body.cursor;
    graph.update_body(std::move(body));next.set_body_history(std::move(graph));
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(kernel,next,
        &state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(next),std::move(calculated));
    return true;
}

} // namespace zima::workspace
