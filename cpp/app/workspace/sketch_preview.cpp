#include "workspace_internal.hpp"
#include <zima/sketcher/point_presentation.hpp>
#include <zima/sketcher/three_point_arc.hpp>

namespace zima::app {
using namespace workspace_detail;

namespace {
bool ellipse_axes_reversed(const std::array<double,2>& center,
        const std::array<double,2>& major,const std::array<double,2>& minor) {
    return (major[0]-center[0])*(minor[1]-center[1]) -
        (major[1]-center[1])*(minor[0]-center[0]) < 0;
}

std::optional<std::pair<std::array<double,2>,std::string>> mirrored_end(
        const sketcher::Sketch& sketch,const std::array<double,2>& start,
        const std::array<double,2>& position,double tolerance) {
    struct Axis {std::string id;std::array<double,2> origin,direction;};
    std::vector<Axis> axes{{"sketch_axis:x",{0.,0.},{1.,0.}},{"sketch_axis:y",{0.,0.},{0.,1.}}};
    for(const auto& s:sketch.segments)if(s.construction) {
        const auto* a=sketch.find_point(s.first_point_id);const auto* b=sketch.find_point(s.second_point_id);
        axes.push_back({s.id,{a->x,a->y},{b->x-a->x,b->y-a->y}});
    }
    for(const auto& axis:axes) {
        const auto& a=start;const auto& d=axis.direction;
        const double length_squared=d[0]*d[0]+d[1]*d[1];if(length_squared<1e-18)continue;
        const double t=((a[0]-axis.origin[0])*d[0]+(a[1]-axis.origin[1])*d[1])/length_squared;
        const std::array mirrored{2*(axis.origin[0]+t*d[0])-a[0],2*(axis.origin[1]+t*d[1])-a[1]};
        if(std::hypot(mirrored[0]-a[0],mirrored[1]-a[1])>1e-9&&
           std::hypot(position[0]-mirrored[0],position[1]-mirrored[1])<=tolerance) {
            return std::pair{mirrored,axis.id};
        }
    }
    return std::nullopt;
}
}

AssemblyWorkspaceWindow::SketchSegmentInference AssemblyWorkspaceWindow::inferred_arc_chord(
        const std::array<double,2>& position,const std::string& support,
        std::optional<sketcher::ConstraintKind> snap) const {
    using Kind=sketcher::ConstraintKind;
    SketchSegmentInference result{position,std::nullopt,{}};
    const auto* sketch=active_sketch();
    if(!sketch||!sketch_three_point_arc_||!pending_three_point_arc_[0]||pending_three_point_arc_[1]||
       sketch_skip_candidate_snap_||(snap&&snap!=Kind::PointOnLine)||(!snap&&!support.empty()))return result;
    const auto& start=*pending_three_point_arc_[0];
    const auto line=snap?sketch_line_support_direction(support):std::nullopt;
    if(snap&&!line)return result; // A composite contact already fixes both coordinates.
    const double length=line?std::hypot((*line)[0],(*line)[1]):0.;
    if(line&&length<=1.e-12)return result;
    const double pixel=viewer_->world_tolerance_for_pixels(viewer_->devicePixelRatioF());
    if(automatic_constraint_enabled(Kind::Symmetric)) {
        if(const auto mirror=mirrored_end(*sketch,start,position,3.*pixel)) {
            const auto& p=mirror->first;
            // A mirror already constrains both coordinates. Keep an explicit
            // line contact only if the reflected point lies on that line.
            if(!line||std::abs((p[0]-position[0])*(*line)[1]-(p[1]-position[1])*(*line)[0])<=1.e-8*length) {
                result.position=p;result.kind=Kind::Symmetric;result.symmetry_axis_id=mirror->second;return result;
            }
        }
    }
    const auto dx=std::abs(position[0]-start[0]),dy=std::abs(position[1]-start[1]);
    const bool vertical=dx<dy;
    const auto kind=vertical?Kind::Vertical:Kind::Horizontal;
    if(std::min(dx,dy)>2.*pixel||!automatic_constraint_enabled(kind))return result;
    const int fixed=vertical?0:1,other=1-fixed;
    if(line) {
        // Intersect the actual straight support with the H/V through start.
        // Do not move a near-parallel contact far away from the pointer.
        if(std::abs((*line)[fixed])<=1.e-12*length)return result;
        const double t=(start[fixed]-position[fixed])/(*line)[fixed];
        if(std::abs(t)*length>2.*pixel)return result;
        result.position[other]+=t*(*line)[other];
    }
    result.position[fixed]=start[fixed];result.kind=kind;
    return result;
}

AssemblyWorkspaceWindow::SketchSegmentInference AssemblyWorkspaceWindow::inferred_sketch_slot_center(
    const std::array<double,2>& position,bool snapped) const {
    const auto* sketch=active_sketch();
    if(!sketch||!pending_segment_start_)return {position,std::nullopt,{}};
    if(automatic_constraint_enabled(zima::sketcher::ConstraintKind::Symmetric)) {
        const double tolerance=viewer_->world_tolerance_for_pixels(3.*viewer_->devicePixelRatioF());
        if(const auto mirror=mirrored_end(*sketch,*pending_segment_start_,position,tolerance)) {
            SketchSegmentInference result{mirror->first,std::nullopt,{}};result.symmetry_axis_id=mirror->second;return result;
        }
    }
    if(snapped)return {position,std::nullopt,{}};
    auto result=inferred_sketch_segment_end(position);
    if(result.kind && (*result.kind==zima::sketcher::ConstraintKind::Horizontal||*result.kind==zima::sketcher::ConstraintKind::Vertical))return result;
    // Segment-only inferences (for example midpoint-on-line) cannot constrain
    // a slot centre. They must not hide an available H/V between its centres.
    const double tolerance=viewer_->world_tolerance_for_pixels(2.*viewer_->devicePixelRatioF());
    const double dx=std::abs(position[0]-(*pending_segment_start_)[0]);
    const double dy=std::abs(position[1]-(*pending_segment_start_)[1]);
    const bool horizontal=automatic_constraint_enabled(zima::sketcher::ConstraintKind::Horizontal)&&dy<=tolerance;
    const bool vertical=automatic_constraint_enabled(zima::sketcher::ConstraintKind::Vertical)&&dx<=tolerance;
    if(horizontal||vertical) {
        const bool use_vertical=vertical&&(!horizontal||dx<dy);
        auto aligned=position;aligned[use_vertical?0:1]=(*pending_segment_start_)[use_vertical?0:1];
        return {aligned,use_vertical?zima::sketcher::ConstraintKind::Vertical:zima::sketcher::ConstraintKind::Horizontal,{}};
    }
    return {position,std::nullopt,{}};
}

bool AssemblyWorkspaceWindow::accept_sketch_slot_ray(
    const zima::kernel::Vec3& origin,const zima::kernel::Vec3& direction) {
    if(!sketch_slot_active_)return false;
    const auto* sketch=active_sketch();if(!sketch)return false;
    const auto position=sketch->intersect_ray(origin,direction);if(!position)return true;
    if(!pending_segment_start_) {
        pending_segment_start_=*position;
        pending_segment_start_snap_geometry_id_=std::exchange(pending_sketch_snap_geometry_id_,{});
        pending_segment_start_snap_kind_=std::exchange(pending_sketch_snap_kind_,std::nullopt);
        viewer_->set_transient_points({sketch->world_point((*position)[0],(*position)[1])});
        state_->setText(tr("Drážka skici: určete střed druhého oblouku. Přichycení nabízí H/V mezi středy nebo symetrii vůči ose či konstrukční čáře."));
        return true;
    }
    if(!pending_slot_second_center_) {
        const auto inferred=inferred_sketch_slot_center(*position,pending_sketch_snap_kind_.has_value());
        if(std::hypot(inferred.position[0]-(*pending_segment_start_)[0],inferred.position[1]-(*pending_segment_start_)[1])<=1e-9)return true;
        pending_slot_second_center_=inferred.position;pending_slot_symmetry_axis_id_=inferred.symmetry_axis_id;
        pending_slot_direction_kind_=inferred.kind;pending_slot_reference_point_id_=inferred.reference_point_id;
        pending_slot_second_snap_geometry_id_=std::exchange(pending_sketch_snap_geometry_id_,{});
        pending_slot_second_snap_kind_=std::exchange(pending_sketch_snap_kind_,std::nullopt);
        if(!inferred.symmetry_axis_id.empty()) {
            pending_slot_second_snap_geometry_id_.clear();pending_slot_second_snap_kind_.reset();
        }
        state_->setText(tr("Drážka skici: určete poloměr bodem na boku drážky."));return true;
    }
    const auto first=*pending_segment_start_,second=*pending_slot_second_center_;
    const double dx=second[0]-first[0],dy=second[1]-first[1],length=std::hypot(dx,dy);
    const double radius=std::abs(((*position)[0]-first[0])*dy-((*position)[1]-first[1])*dx)/length;
    if(radius<=1e-9){state_->setText(tr("Drážka musí mít nenulový poloměr."));return true;}
    if(!mutate_active_sketch([&](auto& target) {
        const auto ids=target.add_slot(first[0],first[1],second[0],second[1],radius);
        const auto a=std::ranges::find(target.arcs,ids[0],&zima::sketcher::SketchArc::id);
        const auto b=std::ranges::find(target.arcs,ids[2],&zima::sketcher::SketchArc::id);
        const auto first_id=a->center_point_id,second_id=b->center_point_id;
        const auto snap=[&](const auto& id,const auto& geometry,const auto& kind) {
            if(!kind||geometry.empty())return;
            try {static_cast<void>(apply_sketch_point_snap(target,id,geometry,kind));}
            catch(const zima::sketcher::RedundantConstraint&) {}
        };
        snap(first_id,pending_segment_start_snap_geometry_id_,pending_segment_start_snap_kind_);
        snap(second_id,pending_slot_second_snap_geometry_id_,pending_slot_second_snap_kind_);
        if(!pending_slot_symmetry_axis_id_.empty())static_cast<void>(target.add_symmetric_constraint(first_id,second_id,pending_slot_symmetry_axis_id_));
        else if(pending_slot_direction_kind_)static_cast<void>(target.add_point_pair_constraint(
            pending_slot_reference_point_id_.empty()?first_id:pending_slot_reference_point_id_,second_id,*pending_slot_direction_kind_));
    }))return true;
    pending_segment_start_.reset();pending_slot_second_center_.reset();
    pending_segment_start_snap_geometry_id_.clear();pending_segment_start_snap_kind_.reset();
    pending_slot_second_snap_geometry_id_.clear();pending_slot_second_snap_kind_.reset();
    pending_slot_symmetry_axis_id_.clear();pending_slot_direction_kind_.reset();pending_slot_reference_point_id_.clear();
    clear_completed_sketch_interaction();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    state_->setText(tr("Drážka vytvořena. Určete střed prvního oblouku další drážky."));return true;
}

std::optional<AssemblyWorkspaceWindow::SketchSegmentInference> AssemblyWorkspaceWindow::preview_sketch_slot_ray(
    const zima::kernel::Vec3& origin,const zima::kernel::Vec3& direction,bool snapped) {
    if(!sketch_slot_active_||!pending_segment_start_)return std::nullopt;
    const auto* sketch=active_sketch();if(!sketch)return std::nullopt;
    const auto position=sketch->intersect_ray(origin,direction);if(!position)return std::nullopt;
    const auto first=*pending_segment_start_;
    const auto inferred=pending_slot_second_center_?SketchSegmentInference{*pending_slot_second_center_,std::nullopt,{}}
        :inferred_sketch_slot_center(*position,snapped);
    const auto second=inferred.position;
    const auto markers=[&] {
        viewer_->set_transient_points(pending_slot_second_center_
            ?std::vector{sketch->world_point(first[0],first[1]),sketch->world_point(second[0],second[1])}
            :std::vector{sketch->world_point(first[0],first[1])});
    };
    const double dx=second[0]-first[0],dy=second[1]-first[1],length=std::hypot(dx,dy);
    if(length<=1e-9){viewer_->set_transient_edges({});markers();return std::nullopt;}
    if(!pending_slot_second_center_) {
        viewer_->set_transient_edges({{{sketch->world_point(first[0],first[1]),sketch->world_point(second[0],second[1])},{}}});
        markers();
        if(!inferred.symmetry_axis_id.empty())viewer_->set_transient_labels({{sketch->world_point((first[0]+second[0])*.5,(first[1]+second[1])*.5),"S"}});
        else if(inferred.kind)viewer_->set_transient_labels({{sketch->world_point((first[0]+second[0])*.5,(first[1]+second[1])*.5),
            *inferred.kind==zima::sketcher::ConstraintKind::Horizontal?"H":"V"}});
        return inferred;
    }
    const double radius=std::abs(((*position)[0]-first[0])*dy-((*position)[1]-first[1])*dx)/length;
    if(radius<=1e-9){viewer_->set_transient_edges({});markers();return std::nullopt;}
    const double angle=std::atan2(dy,dx),half_turn=3.141592653589793;
    std::vector<zima::kernel::ViewerEdge> edges(4);
    for(int cap=0;cap<2;++cap) {
        const auto center=cap?second:first;
        for(int i=0;i<=32;++i) {
            const double a=angle+(cap?-.5:.5)*half_turn+half_turn*i/32;
            edges[cap*2].points.push_back(sketch->world_point(center[0]+radius*std::cos(a),center[1]+radius*std::sin(a)));
        }
    }
    edges[1].points={edges[0].points.back(),edges[2].points.front()};
    edges[3].points={edges[2].points.back(),edges[0].points.front()};
    viewer_->set_transient_edges(std::move(edges));
    markers();
    return std::nullopt;
}

void AssemblyWorkspaceWindow::preview_sketch_segment_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_segment_active_ || !pending_segment_start_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) {
        viewer_->set_transient_edges({});
        return;
    }
    if (sketch_polyline_active_ && sketch_polyline_arc_mode_ &&
        !pending_polyline_tangent_geometry_id_.empty()) {
        try {
            auto preview = *sketch;
            const auto endpoint_inference =
                inferred_sketch_segment_end(*position);
            std::optional<SketchCandidateSnap> endpoint_snap;
            if (!sketch_skip_candidate_snap_) {
                if (const auto candidate = viewer_->hovered_candidate()) {
                    endpoint_snap = sketch_candidate_snap_ray(
                        *candidate, origin, direction);
                }
            }
            const bool exact_endpoint = endpoint_snap.has_value() ||
                pending_sketch_snap_kind_.has_value();
            const bool point_alignment = !exact_endpoint &&
                endpoint_inference.kind.has_value() &&
                !endpoint_inference.reference_point_id.empty();
            const auto center_snap = !exact_endpoint && !point_alignment
                ? inferred_sketch_polyline_arc_center_snap(*position)
                : std::nullopt;
            const auto preview_end = exact_endpoint ? *position
                : point_alignment ? endpoint_inference.position
                : center_snap ? center_snap->end : *position;
            const auto start = std::find_if(
                preview.points.begin(), preview.points.end(), [&](const auto& point) {
                    return std::hypot(
                        point.x - (*pending_segment_start_)[0],
                        point.y - (*pending_segment_start_)[1]) <= 1.0e-6;
                });
            if (start == preview.points.end()) {
                viewer_->set_transient_edges({});
                return;
            }
            const auto arc_id = preview.add_tangent_arc(
                start->id, preview_end[0], preview_end[1],
                pending_polyline_tangent_geometry_id_);
            auto mesh = preview.viewer_mesh();
            const auto edge = std::find_if(mesh.edges.begin(), mesh.edges.end(),
                [&](const auto& value) {
                    return value.reference.semantic_key == "arc:" + arc_id;
                });
            if (edge != mesh.edges.end()) {
                auto transient = *edge;
                transient.reference = {};
                viewer_->set_transient_edges({std::move(transient)});
                const auto arc = std::ranges::find_if(
                    preview.arcs, [&](const auto& value) {
                        return value.id == arc_id;
                    });
                if (arc != preview.arcs.end()) {
                    const auto* center = preview.find_point(
                        arc->center_point_id);
                    const auto* start_point = preview.find_point(
                        arc->start_point_id);
                    std::vector<zima::kernel::Vec3> characteristic_points;
                    if (center != nullptr) {
                        characteristic_points.push_back(sketch->world_point(
                            center->x, center->y));
                        if (center_snap) {
                            viewer_->set_transient_labels({{
                                sketch->world_point(center->x, center->y),
                                "M"}});
                        } else if (point_alignment) {
                            viewer_->set_transient_labels({{
                                sketch->world_point(
                                    preview_end[0], preview_end[1]),
                                *endpoint_inference.kind ==
                                        zima::sketcher::ConstraintKind::Horizontal
                                    ? "H" : "V"}});
                        } else {
                            viewer_->set_transient_labels({});
                        }
                    }
                    if (start_point != nullptr) {
                        characteristic_points.push_back(sketch->world_point(
                            start_point->x, start_point->y));
                    }
                    viewer_->set_transient_points(
                        std::move(characteristic_points));
                } else {
                    viewer_->set_transient_points({});
                }
                return;
            }
        } catch (const std::exception&) {
            viewer_->set_transient_edges({});
            viewer_->set_transient_points({});
            return;
        }
    }
    auto inference = inferred_sketch_segment_end(*position);
    const auto offered_equal_reference = inference.equal_length_reference_id;
    const auto offered_start_tangent=inference.tangent_at_start ? inference.tangent_reference_id : std::string{};
    const auto offered_perpendicular_reference =
        inference.perpendicular_reference_id;
    const auto offered_parallel_reference = inference.parallel_reference_id;
    std::optional<SketchCandidateSnap> endpoint_snap;
    if (!sketch_skip_candidate_snap_) {
        if (const auto candidate = viewer_->hovered_candidate()) {
            endpoint_snap = sketch_candidate_snap_ray(
                *candidate, origin, direction);
        }
    }
    if (endpoint_snap || pending_sketch_snap_kind_) {
        // The common picker's endpoint contact owns this position. Match
        // confirmation: midpoint M and other free-end inferences cannot move
        // a C endpoint or survive as labels for constraints we will not save.
        inference.position = *position;
        inference.kind.reset();
        inference.reference_point_id.clear();
        inference.segment_direction.reset();
        inference.equal_length_reference_id.clear();
        inference.symmetry_axis_id.clear();
        inference.tangent_reference_id.clear();
        inference.perpendicular_reference_id.clear();
        inference.parallel_reference_id.clear();
        inference.midpoint_line_reference_id.clear();
        inference.external_point_reference_id.clear();
    }
    if (endpoint_snap && endpoint_snap->relation ==
            zima::sketcher::ConstraintKind::PointOnLine &&
        (endpoint_snap->support_geometry_id == "sketch_axis:x" ||
         endpoint_snap->support_geometry_id == "sketch_axis:y")) {
        // Once the endpoint is offered on a Sketch axis, the preview must
        // apply the same directional-intent rule as confirmation.  Generic
        // point alignment can otherwise find an unrelated point on that
        // axis and advertise C+H/V for a visibly oblique segment even though
        // confirmation correctly commits only the point-on-axis relation.
        const bool vertical =
            endpoint_snap->support_geometry_id == "sketch_axis:x";
        const double direction_error = vertical
            ? std::abs((*position)[0] - (*pending_segment_start_)[0])
            : std::abs((*position)[1] - (*pending_segment_start_)[1]);
        const double intent_tolerance = viewer_->world_tolerance_for_pixels(
            2.0 * viewer_->devicePixelRatioF());
        inference.kind.reset();
        inference.reference_point_id.clear();
        inference.equal_length_reference_id.clear();
        inference.symmetry_axis_id.clear();
        inference.tangent_reference_id.clear();
        inference.perpendicular_reference_id.clear();
        inference.parallel_reference_id.clear();
        inference.midpoint_line_reference_id.clear();
        inference.external_point_reference_id.clear();
        inference.position = *position;
        if (automatic_constraint_enabled(vertical ? zima::sketcher::ConstraintKind::Vertical : zima::sketcher::ConstraintKind::Horizontal) && direction_error <= intent_tolerance) {
            inference.kind = vertical
                ? zima::sketcher::ConstraintKind::Vertical
                : zima::sketcher::ConstraintKind::Horizontal;
            if (vertical) {
                inference.position[0] = (*pending_segment_start_)[0];
            } else {
                inference.position[1] = (*pending_segment_start_)[1];
            }
        }
    }
    if (endpoint_snap && endpoint_snap->relation ==
            zima::sketcher::ConstraintKind::Coincident) {
        // The exact snapped point must not act as an independent H/V guide
        // for itself. Only the vector between the new segment's two endpoints
        // may offer Horizontal/Vertical in this state.
        const double intent_tolerance = viewer_->world_tolerance_for_pixels(
            2.0 * viewer_->devicePixelRatioF());
        const double dx = std::abs((*position)[0] - (*pending_segment_start_)[0]);
        const double dy = std::abs((*position)[1] - (*pending_segment_start_)[1]);
        inference.kind.reset();
        inference.reference_point_id.clear();
        inference.equal_length_reference_id.clear();
        inference.symmetry_axis_id.clear();
        inference.tangent_reference_id.clear();
        inference.perpendicular_reference_id.clear();
        inference.parallel_reference_id.clear();
        inference.midpoint_line_reference_id.clear();
        inference.external_point_reference_id.clear();
        if (automatic_constraint_enabled(zima::sketcher::ConstraintKind::Horizontal) && dy <= intent_tolerance) {
            inference.kind = zima::sketcher::ConstraintKind::Horizontal;
            inference.position = *position;
        } else if (automatic_constraint_enabled(zima::sketcher::ConstraintKind::Vertical) && dx <= intent_tolerance) {
            inference.kind = zima::sketcher::ConstraintKind::Vertical;
            inference.position = *position;
        }
    }
    const auto snap_kind = endpoint_snap ? endpoint_snap->relation : pending_sketch_snap_kind_;
    if (snap_kind == zima::sketcher::ConstraintKind::PointOnLine &&
        !(sketch_polyline_active_ && sketch_polyline_arc_mode_)) {
        if (const auto equal_end = equal_length_axis_endpoint(*sketch,
                *pending_segment_start_, inference.position,
                endpoint_snap ? endpoint_snap->support_geometry_id : pending_sketch_snap_geometry_id_,
                offered_equal_reference)) {
            inference.position = *equal_end;
            inference.equal_length_reference_id = offered_equal_reference;
        }
    }
    const std::string endpoint_snap_geometry = endpoint_snap
        ? endpoint_snap->support_geometry_id
        : pending_sketch_snap_geometry_id_;
    const auto endpoint_snap_kind = endpoint_snap
        ? endpoint_snap->relation : pending_sketch_snap_kind_;
    const auto endpoint_keypoint_curve =
        sketch_keypoint_curve_id(endpoint_snap_geometry);
    const auto endpoint_tangent_curve =
        (endpoint_snap_kind ==
             zima::sketcher::ConstraintKind::PointOnCircle &&
         !endpoint_snap_geometry.empty()) ||
        (endpoint_snap_kind ==
             zima::sketcher::ConstraintKind::Coincident &&
         endpoint_keypoint_curve.has_value())
        ? std::optional<std::string>{endpoint_keypoint_curve
              ? *endpoint_keypoint_curve : endpoint_snap_geometry}
        : std::nullopt;
    const double direction_tolerance = viewer_->world_tolerance_for_pixels(
        2.0 * viewer_->devicePixelRatioF());
    const double tangent_tolerance = viewer_->world_tolerance_for_pixels(
        sketch_tangent_intent_pixels * viewer_->devicePixelRatioF());
    const double cursor_x = (*position)[0] - (*pending_segment_start_)[0];
    const double cursor_y = (*position)[1] - (*pending_segment_start_)[1];
    const auto snapped_line_direction = endpoint_snap_kind ==
            zima::sketcher::ConstraintKind::PointOnLine
        ? infer_snapped_line_endpoint_direction(*pending_segment_start_,
            *position,direction_tolerance,sketch_inference_settings_)
        : std::nullopt;
    const auto line_relation_matches = [&](const std::string& support_id,
            const zima::sketcher::ConstraintKind relation) {
        const auto support = sketch_line_support_direction(support_id);
        if (!support) return false;
        const double support_length = std::hypot(
            (*support)[0], (*support)[1]);
        if (support_length <= 1.0e-12) return false;
        const double error = relation ==
                zima::sketcher::ConstraintKind::Parallel
            ? std::abs(cursor_x * (*support)[1] -
                  cursor_y * (*support)[0]) / support_length
            : std::abs(cursor_x * (*support)[0] +
                  cursor_y * (*support)[1]) / support_length;
        return error <= direction_tolerance;
    };
    const bool line_contact_pair=pending_segment_start_snap_kind_==
            zima::sketcher::ConstraintKind::PointOnLine&&
        endpoint_snap_kind==zima::sketcher::ConstraintKind::PointOnLine&&
        pending_segment_start_snap_geometry_id_.find("||")==std::string::npos&&
        endpoint_snap_geometry.find("||")==std::string::npos;
    const bool keep_offered_line_relation=sketch_endpoint_inference_cycle_||
        line_contact_pair||!offered_equal_reference.empty()||
        (endpoint_snap_kind==zima::sketcher::ConstraintKind::PointOnLine&&
         endpoint_snap_geometry.find("||")==std::string::npos&&
         !offered_parallel_reference.empty());
    // Parallel also consumes the free slide along a single C support. Preserve
    // a relation that the RMB cycle selected, that joins two sliding
    // line contacts, or that forms a combined Equal+direction inference.
    // A merely nearby relation at an already fixed composite intersection is
    // not one of those cases and remains absent.
    if (keep_offered_line_relation &&
        (endpoint_snap || pending_sketch_snap_kind_) &&
        !offered_parallel_reference.empty() &&
        automatic_constraint_enabled(zima::sketcher::ConstraintKind::Parallel) &&
        line_relation_matches(offered_parallel_reference,
            zima::sketcher::ConstraintKind::Parallel)) {
        inference.parallel_reference_id = offered_parallel_reference;
    } else if (keep_offered_line_relation &&
               (endpoint_snap || pending_sketch_snap_kind_) &&
               !offered_perpendicular_reference.empty() &&
               automatic_constraint_enabled(
                   zima::sketcher::ConstraintKind::Perpendicular) &&
               line_relation_matches(offered_perpendicular_reference,
                   zima::sketcher::ConstraintKind::Perpendicular)) {
        inference.perpendicular_reference_id =
            offered_perpendicular_reference;
    }
    bool endpoint_tangent = false;
    if (endpoint_tangent_curve) {
        if (const auto tangent = sketch->curve_tangent_at_point(
                *endpoint_tangent_curve, (*position)[0], (*position)[1])) {
            endpoint_tangent = std::abs(
                cursor_x * (*tangent)[1] - cursor_y * (*tangent)[0]) <=
                tangent_tolerance;
        }
    }
    bool endpoint_perpendicular = endpoint_snap_kind ==
            zima::sketcher::ConstraintKind::PointOnLine &&
        !endpoint_snap_geometry.empty() &&
        endpoint_snap_geometry != "sketch_axis:x" &&
        endpoint_snap_geometry != "sketch_axis:y";
    if (endpoint_perpendicular) {
        if (const auto support = sketch_line_support_direction(
                endpoint_snap_geometry)) {
            const double length = std::hypot((*support)[0], (*support)[1]);
            endpoint_perpendicular = length > 1.0e-12 && std::abs(
                cursor_x * (*support)[0] + cursor_y * (*support)[1]) / length <=
                direction_tolerance;
        } else {
            endpoint_perpendicular = false;
        }
    }
    if (!inference.parallel_reference_id.empty() ||
        !inference.perpendicular_reference_id.empty()) {
        endpoint_perpendicular = false;
    }
    if (!automatic_constraint_enabled(zima::sketcher::ConstraintKind::Tangent)) endpoint_tangent=false;
    if (!automatic_constraint_enabled(zima::sketcher::ConstraintKind::Perpendicular)) endpoint_perpendicular=false;
    if (endpoint_tangent) {
        // TC is exclusive. A single contact must never carry stale H/V,
        // equal-length, parallel, perpendicular, symmetry or midpoint
        // inference from the same cursor neighborhood.
        if (const auto exact = exact_circle_tangent_contact(
                *sketch, *pending_segment_start_,
                *endpoint_tangent_curve, *position)) {
            inference.position = *exact;
        }
        inference.kind.reset();
        inference.reference_point_id.clear();
        inference.equal_length_reference_id.clear();
        inference.symmetry_axis_id.clear();
        inference.perpendicular_reference_id.clear();
        inference.parallel_reference_id.clear();
        inference.midpoint_line_reference_id.clear();
        inference.external_point_reference_id.clear();
        inference.tangent_reference_id = *endpoint_tangent_curve;
        inference.tangent_at_start = false;
    } else if (endpoint_perpendicular) {
        inference.perpendicular_reference_id = endpoint_snap_geometry;
    }
    if (!endpoint_tangent && !endpoint_perpendicular &&
        inference.perpendicular_reference_id.empty() &&
        inference.parallel_reference_id.empty() &&
        endpoint_snap_kind == zima::sketcher::ConstraintKind::PointOnLine) {
        // C fixes support, not the new line's direction. Keep compatible H/V
        // relative to its accepted first point in preview and confirmation.
        inference.kind=snapped_line_direction;
        if(inference.kind)inference.reference_point_id.clear();
    }
    if ((endpoint_snap_kind == zima::sketcher::ConstraintKind::PointOnCircle ||
         endpoint_snap_kind == zima::sketcher::ConstraintKind::PointOnLine) &&
        sketch->circular_radius(endpoint_snap_geometry) && !endpoint_tangent &&
        inference.perpendicular_reference_id.empty() && inference.parallel_reference_id.empty() &&
        !(sketch_polyline_active_ && sketch_polyline_arc_mode_)) {
        inference.kind=infer_snapped_line_endpoint_direction(*pending_segment_start_,
            *position,direction_tolerance,sketch_inference_settings_);
        if(inference.kind) {
            const auto coordinate=*inference.kind==zima::sketcher::ConstraintKind::Horizontal?1u:0u;
            if(const auto contact=circular_coordinate_contact(*sketch,endpoint_snap_geometry,
                    coordinate,(*pending_segment_start_)[coordinate],*position,direction_tolerance)) {
                inference.position=*contact;inference.reference_point_id.clear();
            } else inference.kind.reset();
        }
    }
    const bool snapped_start_tangent=(endpoint_snap || pending_sketch_snap_kind_) &&
        automatic_constraint_enabled(zima::sketcher::ConstraintKind::Tangent) &&
        start_tangent_matches_endpoint(*sketch,offered_start_tangent,*pending_segment_start_,inference.position,tangent_tolerance);
    if(snapped_start_tangent) {
        if(!endpoint_tangent) {inference.tangent_reference_id=offered_start_tangent;inference.tangent_at_start=true;}
        inference.kind.reset();inference.segment_direction.reset();
        inference.perpendicular_reference_id.clear();
        inference.parallel_reference_id.clear();endpoint_perpendicular=false;
    }
    sketch_segment_inference_variant_count_ = inference.variant_count;
    const auto common_supports = endpoint_tangent ? common_tangent_supports(
        *sketch,snapped_start_tangent ? offered_start_tangent : pending_segment_start_snap_geometry_id_,endpoint_snap_geometry,
        *pending_segment_start_,inference.position,tangent_tolerance) : std::nullopt;
    const bool common_contact = common_supports.has_value();
    auto preview_start = *pending_segment_start_;
    if(common_supports)if(const auto contacts=sketch->circle_common_tangent_contacts(
            common_supports->first,*pending_segment_start_,common_supports->second,inference.position)) {
        preview_start=contacts->first;inference.position=contacts->second;
    }
    const auto& preview_position = inference.position;
    const auto active_point = sketch->world_point(
        preview_position[0], preview_position[1]);
    std::vector<zima::kernel::ViewerEdge> preview_edges{{{
        sketch->world_point(preview_start[0], preview_start[1]),
        active_point}, {}}};
    if (sketch_segment_construction_) {
        preview_edges.front().construction = true;
        preview_edges.front().overlay = true;
        preview_edges.front().infinite = true;
        preview_edges.front().dash_dot = true;
    }
    if (!inference.equal_length_reference_id.empty()) {
        const auto reference = std::find_if(
            sketch->segments.begin(), sketch->segments.end(),
            [&](const auto& value) {
                return value.id == inference.equal_length_reference_id;
            });
        if (reference != sketch->segments.end()) {
            const auto* first = sketch->find_point(reference->first_point_id);
            const auto* second = sketch->find_point(reference->second_point_id);
            preview_edges.push_back({{
                sketch->world_point(first->x, first->y),
                sketch->world_point(second->x, second->y)},
                {active_sketch_id_, "inference:reference", {}}});
        }
    }
    if (!inference.tangent_reference_id.empty()) {
        const auto source_mesh = sketch->viewer_mesh();
        const auto curve = std::find_if(
            source_mesh.edges.begin(), source_mesh.edges.end(),
            [&](const auto& value) {
                return value.reference.semantic_key ==
                        "circle:" + inference.tangent_reference_id ||
                    value.reference.semantic_key ==
                        "arc:" + inference.tangent_reference_id ||
                    value.reference.semantic_key ==
                        "ellipse:" + inference.tangent_reference_id ||
                    value.reference.semantic_key ==
                        "elliptical_arc:" + inference.tangent_reference_id ||
                    value.reference.semantic_key ==
                        "bspline:" + inference.tangent_reference_id;
            });
        if (curve != source_mesh.edges.end()) {
            auto reference = *curve;
            reference.reference = {
                active_sketch_id_, "inference:reference", {}};
            preview_edges.push_back(std::move(reference));
        }
    }
    if (!inference.perpendicular_reference_id.empty()) {
        const auto source_mesh = sketch->viewer_mesh();
        const auto support_key = inference.perpendicular_reference_id ==
                "sketch_axis:x" ||
                inference.perpendicular_reference_id == "sketch_axis:y"
            ? inference.perpendicular_reference_id
            : std::any_of(sketch->segments.begin(), sketch->segments.end(),
                  [&](const auto& value) {
                      return value.id == inference.perpendicular_reference_id;
                  })
                ? "segment:" + inference.perpendicular_reference_id
                : "external_edge:" + inference.perpendicular_reference_id;
        if (const auto support = std::find_if(
                source_mesh.edges.begin(), source_mesh.edges.end(),
                [&](const auto& value) {
                    return value.reference.semantic_key == support_key ||
                        value.reference.semantic_key ==
                            "external_axis:" +
                                inference.perpendicular_reference_id;
                }); support != source_mesh.edges.end()) {
            auto reference = *support;
            reference.reference = {
                active_sketch_id_, "inference:reference", {}};
            preview_edges.push_back(std::move(reference));
        } else if (const auto axis = std::find_if(
                source_mesh.axes.begin(), source_mesh.axes.end(),
                [&](const auto& value) {
                    return value.reference.semantic_key == support_key;
                }); axis != source_mesh.axes.end()) {
            const double half = axis->display_length * 0.5;
            preview_edges.push_back({{
                {axis->point.x - axis->direction.x * half,
                 axis->point.y - axis->direction.y * half,
                 axis->point.z - axis->direction.z * half},
                {axis->point.x + axis->direction.x * half,
                 axis->point.y + axis->direction.y * half,
                 axis->point.z + axis->direction.z * half}},
                {active_sketch_id_, "inference:reference", {}}});
        }
    }
    if (!inference.parallel_reference_id.empty()) {
        const auto source_mesh = sketch->viewer_mesh();
        const auto support_key = inference.parallel_reference_id ==
                "sketch_axis:x" ||
                inference.parallel_reference_id == "sketch_axis:y"
            ? inference.parallel_reference_id
            : std::any_of(sketch->segments.begin(), sketch->segments.end(),
                  [&](const auto& value) {
                      return value.id == inference.parallel_reference_id;
                  })
                ? "segment:" + inference.parallel_reference_id
                : "external_edge:" + inference.parallel_reference_id;
        if (const auto support = std::find_if(
                source_mesh.edges.begin(), source_mesh.edges.end(),
                [&](const auto& value) {
                    return value.reference.semantic_key == support_key ||
                        value.reference.semantic_key ==
                            "external_axis:" + inference.parallel_reference_id;
                }); support != source_mesh.edges.end()) {
            auto reference = *support;
            reference.reference = {
                active_sketch_id_, "inference:reference", {}};
            preview_edges.push_back(std::move(reference));
        } else if (const auto axis = std::find_if(
                source_mesh.axes.begin(), source_mesh.axes.end(),
                [&](const auto& value) {
                    return value.reference.semantic_key == support_key;
                }); axis != source_mesh.axes.end()) {
            const double half = axis->display_length * 0.5;
            preview_edges.push_back({{
                {axis->point.x - axis->direction.x * half,
                 axis->point.y - axis->direction.y * half,
                 axis->point.z - axis->direction.z * half},
                {axis->point.x + axis->direction.x * half,
                 axis->point.y + axis->direction.y * half,
                 axis->point.z + axis->direction.z * half}},
                {active_sketch_id_, "inference:reference", {}}});
        }
    }
    if (!inference.midpoint_line_reference_id.empty() || !inference.symmetry_axis_id.empty()) {
        const auto source_mesh = sketch->viewer_mesh();
        const auto& support_id = inference.symmetry_axis_id.empty()
            ? inference.midpoint_line_reference_id : inference.symmetry_axis_id;
        const auto support_key = support_id == "sketch_axis:x" || support_id == "sketch_axis:y"
            ? support_id : "segment:" + support_id;
        if (const auto support = std::find_if(source_mesh.edges.begin(),
                source_mesh.edges.end(), [&](const auto& value) {
                    return value.reference.semantic_key == support_key;
                }); support != source_mesh.edges.end()) {
            auto reference = *support;
            reference.reference = {
                active_sketch_id_, "inference:reference", {}};
            preview_edges.push_back(std::move(reference));
        }
    }
    viewer_->set_transient_edges(std::move(preview_edges));
    // The cursor already draws the moving endpoint.  Keep the transient
    // point marker on the accepted first endpoint instead; drawing another
    // marker at the cursor made a snapped endpoint look like two competing
    // points and left the actual first input visually unmarked.
    viewer_->set_transient_points({sketch->world_point(preview_start[0],preview_start[1])});
    std::string marker;
    const bool endpoint_on_keypoint = endpoint_keypoint_curve.has_value();
    if (endpoint_snap) marker = endpoint_on_keypoint ? "K" :
        endpoint_snap->support_geometry_id.find("||") != std::string::npos ? "CC" : "C";
    if (endpoint_tangent) marker = endpoint_on_keypoint && !common_contact ? "K  T" : "C  T";
    else if (endpoint_perpendicular) marker = "C  ⊥";
    if (marker == "C" && inference.kind ==
            zima::sketcher::ConstraintKind::Horizontal) {
        marker = "C  H";
    } else if (marker == "C" && inference.kind ==
            zima::sketcher::ConstraintKind::Vertical) {
        marker = "C  V";
    } else if (marker.empty() && inference.kind ==
               zima::sketcher::ConstraintKind::Horizontal) {
        marker = "H";
    } else if (marker.empty() && inference.kind ==
               zima::sketcher::ConstraintKind::Vertical) {
        marker = "V";
    }
    if (!inference.symmetry_axis_id.empty()) {
        const double local_dx = preview_position[0] - (*pending_segment_start_)[0];
        const double local_dy = preview_position[1] - (*pending_segment_start_)[1];
        const double marker_tolerance = viewer_->world_tolerance_for_pixels(
            1.5 * viewer_->devicePixelRatioF());
        marker = std::abs(local_dy) <= marker_tolerance ? "S  H"
            : std::abs(local_dx) <= marker_tolerance ? "S  V" : "S  ⊥";
    }
    std::vector<std::pair<zima::kernel::Vec3, std::string>> markers;
    if (!marker.empty()) markers.push_back({active_point, std::move(marker)});
    if (inference.segment_direction) {
        const auto start=sketch->world_point(preview_start[0],preview_start[1]);
        markers.push_back({{(start.x+active_point.x)*.5,(start.y+active_point.y)*.5,(start.z+active_point.z)*.5},
            *inference.segment_direction==zima::sketcher::ConstraintKind::Horizontal?"H":"V"});
    }
    if (common_contact || snapped_start_tangent || (!inference.tangent_reference_id.empty() && !endpoint_tangent)) {
        markers.push_back({sketch->world_point(
            preview_start[0],preview_start[1]), "C  T"});
    }
    if (!inference.perpendicular_reference_id.empty() &&
        !endpoint_perpendicular) {
        markers.push_back({sketch->world_point(
            (*pending_segment_start_)[0], (*pending_segment_start_)[1]),
            "C  ⊥"});
    }
    if (!inference.equal_length_reference_id.empty()) {
        const auto start_point = sketch->world_point(
            (*pending_segment_start_)[0], (*pending_segment_start_)[1]);
        markers.push_back({
            {(start_point.x + active_point.x) * 0.5,
             (start_point.y + active_point.y) * 0.5,
             (start_point.z + active_point.z) * 0.5},
            inference.parallel_reference_id.empty() ? "=" : "=  ∥"});
    }
    if (!inference.parallel_reference_id.empty() &&
        inference.equal_length_reference_id.empty()) {
        const auto start_point = sketch->world_point(
            (*pending_segment_start_)[0], (*pending_segment_start_)[1]);
        markers.push_back({
            {(start_point.x + active_point.x) * 0.5,
             (start_point.y + active_point.y) * 0.5,
            (start_point.z + active_point.z) * 0.5}, "∥"});
    }
    if (!inference.midpoint_line_reference_id.empty()) {
        const auto start_point = sketch->world_point(
            (*pending_segment_start_)[0], (*pending_segment_start_)[1]);
        markers.push_back({
            {(start_point.x + active_point.x) * 0.5,
             (start_point.y + active_point.y) * 0.5,
             (start_point.z + active_point.z) * 0.5}, "M"});
    }
    // Publish the complete inference state on every mouse move, including
    // the empty state. Leaving the previous labels installed made a stale C
    // survive a small cursor movement and appear beside the current C H/C V.
    if(!inference.external_point_reference_id.empty()) {
        const auto reference=std::ranges::find(sketch->external_references,inference.external_point_reference_id,&zima::sketcher::SketchExternalReference::id);
        if(reference!=sketch->external_references.end()) {
            const auto p=reference->cached_points.front();
            markers.push_back({sketch->world_point(p[0],p[1]),inference.external_point_midpoint?"M":"C"});
        }
    }
    viewer_->set_transient_labels(std::move(markers));
}

std::optional<AssemblyWorkspaceWindow::SketchPolylineArcCenterSnap>
AssemblyWorkspaceWindow::inferred_sketch_polyline_arc_center_snap(
    const std::array<double, 2>& end) const {
    if (!automatic_constraint_enabled(zima::sketcher::ConstraintKind::Coincident)) return std::nullopt;
    const auto* sketch = active_sketch();
    if (sketch == nullptr || viewer_ == nullptr || !pending_segment_start_ ||
        pending_polyline_tangent_geometry_id_.empty()) {
        return std::nullopt;
    }
    try {
        auto provisional = *sketch;
        const auto start = std::ranges::find_if(
            provisional.points, [&](const auto& point) {
                return std::hypot(
                    point.x - (*pending_segment_start_)[0],
                    point.y - (*pending_segment_start_)[1]) <= 1.0e-6;
            });
        if (start == provisional.points.end()) return std::nullopt;
        const auto arc_id = provisional.add_tangent_arc(
            start->id, end[0], end[1], pending_polyline_tangent_geometry_id_);
        const auto arc = std::ranges::find_if(
            provisional.arcs, [&](const auto& value) {
                return value.id == arc_id;
            });
        if (arc == provisional.arcs.end()) return std::nullopt;
        const auto* center = provisional.find_point(arc->center_point_id);
        if (center == nullptr) return std::nullopt;
        const double tolerance = viewer_->world_tolerance_for_pixels(
            10.0 * viewer_->devicePixelRatioF());
        std::string axis_id;
        if (std::abs(center->y) <= tolerance) axis_id = "sketch_axis:x";
        if (std::abs(center->x) <= tolerance &&
            (axis_id.empty() || std::abs(center->x) < std::abs(center->y))) {
            axis_id = "sketch_axis:y";
        }
        if (axis_id.empty()) return std::nullopt;

        const double radial_x = center->x - start->x;
        const double radial_y = center->y - start->y;
        const double denominator = axis_id == "sketch_axis:x"
            ? radial_y : radial_x;
        if (std::abs(denominator) <= 1.0e-12) return std::nullopt;
        const double scale = axis_id == "sketch_axis:x"
            ? -start->y / denominator : -start->x / denominator;
        const std::array snapped_center{
            start->x + scale * radial_x,
            start->y + scale * radial_y};
        const double radius = std::hypot(
            snapped_center[0] - start->x,
            snapped_center[1] - start->y);
        const double end_dx = end[0] - snapped_center[0];
        const double end_dy = end[1] - snapped_center[1];
        const double end_length = std::hypot(end_dx, end_dy);
        if (radius <= 1.0e-9 || end_length <= 1.0e-9) return std::nullopt;
        return SketchPolylineArcCenterSnap{{
            snapped_center[0] + radius * end_dx / end_length,
            snapped_center[1] + radius * end_dy / end_length}, axis_id};
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

bool AssemblyWorkspaceWindow::accept_sketch_rectangle_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_rectangle_active_) return false;
    // Axis entry is a candidate-selection step.  Returning true here lets the
    // generic world-click path consume LMB before the offered SketchAxis or
    // construction segment reaches accept_sketch_rectangle_axis().
    if (sketch_rectangle_axis_selecting_) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return true;
    if (!pending_rectangle_corner_) {
        pending_rectangle_corner_ = *position;
        pending_rectangle_corner_snap_geometry_id_ = std::exchange(
            pending_sketch_snap_geometry_id_, {});
        pending_rectangle_corner_snap_kind_ = std::exchange(
            pending_sketch_snap_kind_, std::nullopt);
        state_->setText(tr("Obdélník skici: určete protilehlý roh."));
        return true;
    }
    std::string current_snap_geometry_id;
    std::optional<zima::sketcher::ConstraintKind> current_snap_kind;
    if(!sketch_skip_candidate_snap_)
        if(const auto candidate=viewer_->hovered_candidate())
            if(const auto snap=sketch_candidate_snap_ray(*candidate,origin,direction)) {
                current_snap_geometry_id=snap->support_geometry_id;
                current_snap_kind=snap->relation;
            } else if(candidate->kind==zima::viewer::CandidateKind::SketchExternalReference) {
                // The layout has already projected the preview ray to the
                // offered external support.  Preserve that support identity
                // for rectangle-only inference even when re-running the
                // generic snap resolver against the projected ray does not
                // produce a second snap packet.
                const auto id=sketch_external_reference_id_from_key(candidate->semantic_key);
                const auto reference=id?std::ranges::find(sketch->external_references,*id,
                    &zima::sketcher::SketchExternalReference::id):sketch->external_references.end();
                if(reference!=sketch->external_references.end())
                    if(const auto line=zima::sketcher::external_reference_line(*reference)) {
                        const double length=std::hypot(line->second[0],line->second[1]);
                        const double distance=length>1e-12?std::abs(
                            ((*position)[0]-line->first[0])*line->second[1]-
                            ((*position)[1]-line->first[1])*line->second[0])/length:
                            std::numeric_limits<double>::infinity();
                        if(distance<=viewer_->world_tolerance_for_pixels(2.*viewer_->devicePixelRatioF())) {
                            current_snap_geometry_id=*id;
                            current_snap_kind=zima::sketcher::ConstraintKind::PointOnLine;
                        }
                    }
            }
    const auto midpoint_snap = pending_rectangle_axis_id_.empty()
        ? inferred_sketch_rectangle_midpoint_snap(*position,current_snap_geometry_id,current_snap_kind)
        : std::nullopt;
    const auto confirmed_opposite = midpoint_snap
        ? midpoint_snap->opposite : *position;
    auto opposite_snap_geometry_id = std::exchange(
        pending_sketch_snap_geometry_id_, {});
    auto opposite_snap_kind = std::exchange(
        pending_sketch_snap_kind_, std::nullopt);
    if(!current_snap_geometry_id.empty())opposite_snap_geometry_id=current_snap_geometry_id;
    if(current_snap_kind)opposite_snap_kind=current_snap_kind;
    if (pending_rectangle_axis_id_.empty() &&
        (std::abs(confirmed_opposite[0] - (*pending_rectangle_corner_)[0]) <= 1.0e-9 ||
         std::abs(confirmed_opposite[1] - (*pending_rectangle_corner_)[1]) <= 1.0e-9)) {
        state_->setText(tr("Obdélník musí mít nenulovou šířku i výšku."));
        return true;
    }
    if (!mutate_active_sketch([&](auto& target) {
            if (pending_rectangle_axis_id_.empty()) {
                const auto rectangle_ids = target.add_rectangle(
                    (*pending_rectangle_corner_)[0], (*pending_rectangle_corner_)[1],
                    confirmed_opposite[0], confirmed_opposite[1]);
                const auto first_segment = std::find_if(
                    target.segments.begin(), target.segments.end(),
                    [&](const auto& segment) {
                        return segment.id == rectangle_ids.front();
                    });
                const auto second_segment = std::find_if(
                    target.segments.begin(), target.segments.end(),
                    [&](const auto& segment) {
                        return segment.id == rectangle_ids[1];
                    });
                if (first_segment == target.segments.end() ||
                    second_segment == target.segments.end()) {
                    throw std::runtime_error(
                        "Created Sketch rectangle corners cannot be resolved");
                }
                // Adding a constraint solves transactionally and assigns the
                // solved Sketch back into `target`, invalidating every vector
                // iterator.  Copy both corner IDs before applying the first
                // snap; retaining `second_segment` across that solve caused a
                // use-after-free when a rectangle was snapped to an external
                // reference and could crash immediately or on Sketcher OK.
                const auto first_corner_point_id =
                    first_segment->first_point_id;
                const auto opposite_corner_point_id =
                    second_segment->second_point_id;
                const std::array intermediate_corner_point_ids{
                    first_segment->second_point_id,
                    std::ranges::find(target.segments,rectangle_ids[2],&zima::sketcher::SketchSegment::id)->second_point_id};
                const auto apply_snap = [&](const std::string& point_id,
                        const std::string& geometry_id,
                        const auto& kind) {
                    if (!kind || geometry_id.empty()) return;
                    try {
                        if (*kind == zima::sketcher::ConstraintKind::Coincident ||
                            *kind == zima::sketcher::ConstraintKind::PointOnLine ||
                            *kind==zima::sketcher::ConstraintKind::Horizontal || *kind==zima::sketcher::ConstraintKind::Vertical) {
                            static_cast<void>(apply_sketch_point_snap(
                                target, point_id, geometry_id, kind));
                        } else if (*kind == zima::sketcher::ConstraintKind::Midpoint) {
                            static_cast<void>(target.add_midpoint_constraint(point_id, geometry_id));
                        } else if (*kind ==
                                   zima::sketcher::ConstraintKind::PointOnCircle) {
                            static_cast<void>(target.add_point_on_circle_constraint(
                                point_id, geometry_id));
                        }
                    } catch (const std::invalid_argument&) {
                        // A shared corner may already own the same relation.
                    }
                };
                apply_snap(first_corner_point_id,
                    pending_rectangle_corner_snap_geometry_id_,
                    pending_rectangle_corner_snap_kind_);
                apply_snap(opposite_corner_point_id,
                    opposite_snap_geometry_id, opposite_snap_kind);
                if (midpoint_snap) {
                    for (const auto& constraint : midpoint_snap->constraints) {
                        try {
                            if(constraint.corner_contact) {
                                apply_snap(intermediate_corner_point_ids[constraint.side_index==1?0:1],
                                    constraint.axis_id,std::optional{zima::sketcher::ConstraintKind::Coincident});
                            } else if(constraint.external_point)static_cast<void>(target.add_external_point_segment_constraint(
                                constraint.axis_id,rectangle_ids[constraint.side_index],constraint.midpoint));
                            else {
                                std::array<std::pair<std::string,std::string>,2> pairs;
                                for(std::size_t i=0;i<2;++i) {
                                    const auto& edge_id=rectangle_ids[constraint.side_index+2*i];
                                    const auto edge=std::ranges::find(target.segments,edge_id,&zima::sketcher::SketchSegment::id);
                                    pairs[i]={edge->first_point_id,edge->second_point_id};
                                }
                                for(const auto& pair:pairs) {
                                    static_cast<void>(target.add_symmetric_constraint(pair.first,pair.second,constraint.axis_id));
                                }
                            }
                        } catch(const zima::sketcher::RedundantConstraint&) {}
                    }
                }
            } else {
                static_cast<void>(target.add_oriented_rectangle(
                    (*pending_rectangle_corner_)[0], (*pending_rectangle_corner_)[1],
                    (*position)[0], (*position)[1], pending_rectangle_axis_id_));
            }
        })) return true;
    pending_rectangle_corner_.reset();
    pending_rectangle_corner_snap_geometry_id_.clear();
    pending_rectangle_corner_snap_kind_.reset();
    pending_rectangle_axis_id_.clear();
    clear_completed_sketch_interaction();
    preserve_view_on_refresh_ = true;
    refresh_tabs();
    refresh_scene();
    state_->setText(tr("Obdélník vytvořen. Kliknutím určete první roh dalšího."));
    return true;
}

void AssemblyWorkspaceWindow::preview_sketch_rectangle_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_rectangle_active_ || !pending_rectangle_corner_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return;
    const double x0 = (*pending_rectangle_corner_)[0];
    const double y0 = (*pending_rectangle_corner_)[1];
    std::string current_snap_geometry_id;
    std::optional<zima::sketcher::ConstraintKind> current_snap_kind;
    if(!sketch_skip_candidate_snap_)
        if(const auto candidate=viewer_->hovered_candidate())
            if(const auto snap=sketch_candidate_snap_ray(*candidate,origin,direction)) {
                current_snap_geometry_id=snap->support_geometry_id;
                current_snap_kind=snap->relation;
            } else if(const auto id=sketch_external_reference_id_from_key(candidate->semantic_key)) {
                const auto reference=std::ranges::find(sketch->external_references,*id,
                    &zima::sketcher::SketchExternalReference::id);
                if(reference!=sketch->external_references.end())
                    if(const auto line=zima::sketcher::external_reference_line(*reference)) {
                        const double length=std::hypot(line->second[0],line->second[1]);
                        const double distance=length>1e-12?std::abs(
                            ((*position)[0]-line->first[0])*line->second[1]-
                            ((*position)[1]-line->first[1])*line->second[0])/length:
                            std::numeric_limits<double>::infinity();
                        if(distance<=viewer_->world_tolerance_for_pixels(2.*viewer_->devicePixelRatioF())) {
                            current_snap_geometry_id=*id;
                            current_snap_kind=zima::sketcher::ConstraintKind::PointOnLine;
                        }
                    }
            }
    const auto midpoint_snap = pending_rectangle_axis_id_.empty()
        ? inferred_sketch_rectangle_midpoint_snap(*position,current_snap_geometry_id,current_snap_kind)
        : std::nullopt;
    const auto preview_opposite = midpoint_snap
        ? midpoint_snap->opposite : *position;
    const double x1 = preview_opposite[0];
    const double y1 = preview_opposite[1];
    viewer_->set_transient_labels({});
    if (!pending_rectangle_axis_id_.empty()) {
        double axis_x{};
        double axis_y{};
        double dx{};
        double dy{};
        if (pending_rectangle_axis_id_ == "sketch_axis:x") {
            dx = 1.0;
        } else if (pending_rectangle_axis_id_ == "sketch_axis:y") {
            dy = 1.0;
        } else {
            const auto axis = std::find_if(sketch->segments.begin(),
                sketch->segments.end(), [&](const auto& value) {
                    return value.id == pending_rectangle_axis_id_ &&
                        value.construction;
                });
            if (axis == sketch->segments.end()) return;
            const auto* axis_first = sketch->find_point(axis->first_point_id);
            const auto* axis_second = sketch->find_point(axis->second_point_id);
            if (axis_first == nullptr || axis_second == nullptr) return;
            axis_x = axis_first->x;
            axis_y = axis_first->y;
            dx = axis_second->x - axis_first->x;
            dy = axis_second->y - axis_first->y;
        }
        const double length = std::hypot(dx, dy);
        if (length <= 1.0e-12) return;
        const double ux = dx / length;
        const double uy = dy / length;
        const double along = (x1 - x0) * ux + (y1 - y0) * uy;
        const double projection =
            (x0 - axis_x) * ux + (y0 - axis_y) * uy;
        const double foot_x = axis_x + projection * ux;
        const double foot_y = axis_y + projection * uy;
        const std::array mirrored{2.0 * foot_x - x0, 2.0 * foot_y - y0};
        const std::array far_first{x0 + along * ux, y0 + along * uy};
        const std::array far_mirrored{
            mirrored[0] + along * ux, mirrored[1] + along * uy};
        const auto a = sketch->world_point(x0, y0);
        const auto b = sketch->world_point(far_first[0], far_first[1]);
        const auto c = sketch->world_point(far_mirrored[0], far_mirrored[1]);
        const auto d = sketch->world_point(mirrored[0], mirrored[1]);
        viewer_->set_transient_edges({
            {{a, b}, {}}, {{b, c}, {}}, {{c, d}, {}}, {{d, a}, {}}});
        viewer_->set_transient_points({b, d});
        return;
    }
    const auto a = sketch->world_point(x0, y0);
    const auto b = sketch->world_point(x1, y0);
    const auto c = sketch->world_point(x1, y1);
    const auto d = sketch->world_point(x0, y1);
    std::vector<zima::kernel::ViewerEdge> preview_edges{
        {{a, b}, {}}, {{b, c}, {}}, {{c, d}, {}}, {{d, a}, {}}};
    if (midpoint_snap) {
      for (const auto& constraint : midpoint_snap->constraints) {
        if(constraint.corner_contact)continue;
        if (constraint.axis_id == "sketch_axis:x") {
            preview_edges.push_back({{
                sketch->world_point(std::min(x0, x1) - std::abs(x1 - x0), 0.0),
                sketch->world_point(std::max(x0, x1) + std::abs(x1 - x0), 0.0)},
                {active_sketch_id_, "inference:reference", {}}});
        } else if (constraint.axis_id == "sketch_axis:y") {
            preview_edges.push_back({{
                sketch->world_point(0.0, std::min(y0, y1) - std::abs(y1 - y0)),
                sketch->world_point(0.0, std::max(y0, y1) + std::abs(y1 - y0))},
                {active_sketch_id_, "inference:reference", {}}});
        } else if (const auto axis = std::ranges::find_if(sketch->segments,
                [&](const auto& value) {
                    return value.id == constraint.axis_id;
                }); axis != sketch->segments.end()) {
            const auto* first = sketch->find_point(axis->first_point_id);
            const auto* second = sketch->find_point(axis->second_point_id);
            if (first != nullptr && second != nullptr) {
                preview_edges.push_back({{
                    sketch->world_point(first->x, first->y),
                    sketch->world_point(second->x, second->y)},
                    {active_sketch_id_, "inference:reference", {}}});
            }
        }
      }
    }
    viewer_->set_transient_edges(std::move(preview_edges));
    viewer_->set_transient_points({b, d});
    if (midpoint_snap) {
        std::vector<std::pair<zima::kernel::Vec3, std::string>> labels;
        labels.reserve(midpoint_snap->constraints.size());
        for (const auto& constraint : midpoint_snap->constraints) {
            if(constraint.corner_contact) {
                const auto p=constraint.side_index==1?b:d;
                labels.emplace_back(p,"C");continue;
            }
            if(constraint.external_point) {
                const auto ref=std::ranges::find(sketch->external_references,constraint.axis_id,&zima::sketcher::SketchExternalReference::id);
                if(ref!=sketch->external_references.end()) {
                    const auto p=ref->cached_points.front();
                    labels.emplace_back(sketch->world_point(p[0],p[1]),constraint.midpoint?"M":"C");
                }
                continue;
            }
            const std::array midpoint = constraint.side_index == 0
                ? std::array{(x0 + x1) * 0.5, y0}
                : std::array{x1, (y0 + y1) * 0.5};
            labels.emplace_back(
                sketch->world_point(midpoint[0], midpoint[1]), "S");
        }
        viewer_->set_transient_labels(std::move(labels));
    }
}

std::optional<AssemblyWorkspaceWindow::SketchRectangleMidpointSnap>
AssemblyWorkspaceWindow::inferred_sketch_rectangle_midpoint_snap(
    const std::array<double, 2>& opposite,
    const std::string& current_snap_geometry_id,
    std::optional<zima::sketcher::ConstraintKind> current_snap_kind) const {
    const bool midpoint_enabled=automatic_constraint_enabled(zima::sketcher::ConstraintKind::Midpoint);
    const bool symmetry_enabled=automatic_constraint_enabled(zima::sketcher::ConstraintKind::Symmetric);
    const bool contact_enabled=automatic_constraint_enabled(zima::sketcher::ConstraintKind::Coincident);
    if(!midpoint_enabled&&!contact_enabled&&!symmetry_enabled)return std::nullopt;
    const auto* sketch = active_sketch();
    if (sketch == nullptr || viewer_ == nullptr || !pending_rectangle_corner_) {
        return std::nullopt;
    }
    const auto& first = *pending_rectangle_corner_;
    const auto& second_snap_geometry_id=current_snap_geometry_id.empty()
        ? pending_sketch_snap_geometry_id_ : current_snap_geometry_id;
    const auto second_snap_kind=current_snap_kind
        ? current_snap_kind : pending_sketch_snap_kind_;
    const double tolerance = viewer_->world_tolerance_for_pixels(
        11.0 * viewer_->devicePixelRatioF());
    // A rectangle spanning two parallel straight references may still be
    // centred on the perpendicular Sketch axis.  The two PointOnLine contacts
    // remain independent; symmetry belongs to the rectangle's opposite sides,
    // never to the read-only references themselves.
    std::optional<std::size_t> reference_span_symmetry_coordinate;
    // A second corner on X still has a free x coordinate (similarly for Y).
    // Only mirror that coordinate. Never displace the explicit axis contact.
    const bool axis_contact=second_snap_kind==zima::sketcher::ConstraintKind::PointOnLine&&
        (second_snap_geometry_id=="sketch_axis:x"||second_snap_geometry_id=="sketch_axis:y");
    if(axis_contact)reference_span_symmetry_coordinate=second_snap_geometry_id=="sketch_axis:x"?0u:1u;
    if(pending_rectangle_corner_snap_kind_==zima::sketcher::ConstraintKind::PointOnLine&&
       second_snap_kind==zima::sketcher::ConstraintKind::PointOnLine&&
       !pending_rectangle_corner_snap_geometry_id_.empty()&&
       pending_rectangle_corner_snap_geometry_id_!=second_snap_geometry_id) {
        const auto first_reference=std::ranges::find(sketch->external_references,
            pending_rectangle_corner_snap_geometry_id_,&zima::sketcher::SketchExternalReference::id);
        const auto second_reference=std::ranges::find(sketch->external_references,
            second_snap_geometry_id,&zima::sketcher::SketchExternalReference::id);
        if(first_reference!=sketch->external_references.end()&&second_reference!=sketch->external_references.end()) {
            const auto first_line=zima::sketcher::external_reference_line(*first_reference);
            const auto second_line=zima::sketcher::external_reference_line(*second_reference);
            if(first_line&&second_line) {
                const double first_length=std::hypot(first_line->second[0],first_line->second[1]);
                const double second_length=std::hypot(second_line->second[0],second_line->second[1]);
                if(first_length>1e-12&&second_length>1e-12) {
                    const std::array first_direction{first_line->second[0]/first_length,first_line->second[1]/first_length};
                    const std::array second_direction{second_line->second[0]/second_length,second_line->second[1]/second_length};
                    if(std::abs(first_direction[0]*second_direction[1]-first_direction[1]*second_direction[0])<=1e-8) {
                        if(std::abs(first_direction[1])<=1e-8)reference_span_symmetry_coordinate=0;
                        else if(std::abs(first_direction[0])<=1e-8)reference_span_symmetry_coordinate=1;
                    }
                }
            }
        }
    }
    const bool alignment_snap=second_snap_kind&&
        (*second_snap_kind==zima::sketcher::ConstraintKind::Horizontal||
         *second_snap_kind==zima::sketcher::ConstraintKind::Vertical);
    const bool circular_contact=(second_snap_kind==zima::sketcher::ConstraintKind::PointOnCircle||
        second_snap_kind==zima::sketcher::ConstraintKind::PointOnLine)&&
        sketch->circular_radius(second_snap_geometry_id).has_value();
    if(second_snap_kind&&!alignment_snap&&!reference_span_symmetry_coordinate&&!circular_contact)return std::nullopt;
    if (!sketch_skip_candidate_snap_) {
        if (const auto candidate = viewer_->hovered_candidate()) {
            const auto ray = sketch->normal_ray(opposite[0], opposite[1]);
            if (const auto snap=sketch_candidate_snap_ray(*candidate, ray.first, ray.second);
                snap&&snap->relation!=zima::sketcher::ConstraintKind::Horizontal&&
                snap->relation!=zima::sketcher::ConstraintKind::Vertical&&
                !reference_span_symmetry_coordinate&&!circular_contact) return std::nullopt;
        }
    }
    // Intermediate corners, rather than the pointer, meet a sheet endpoint.
    // C outranks cursor H/V to the same endpoint; the first corner stays fixed.
    if(contact_enabled&&!sketch_skip_candidate_snap_&&!circular_contact&&!axis_contact) {
        std::optional<SketchRectangleMidpointSnap> chosen;double best_distance=tolerance;
        const auto offer=[&](const std::string& id,const std::array<double,2>& p,bool external) {
            for(const std::size_t side:{1u,3u}) {
                auto proposed=opposite;
                if(side==1) {if(std::abs(p[1]-first[1])>1e-7)continue;proposed[0]=p[0];}
                else {if(std::abs(p[0]-first[0])>1e-7)continue;proposed[1]=p[1];}
                const auto distance=std::hypot(proposed[0]-opposite[0],proposed[1]-opposite[1]);
                if(distance>best_distance||std::abs(proposed[0]-first[0])<1e-9||std::abs(proposed[1]-first[1])<1e-9)continue;
                best_distance=distance;chosen=SketchRectangleMidpointSnap{proposed,{{id,side,external,false,true}}};
            }
        };
        if(zima::viewer::matches_selection_filter(
            {zima::viewer::CandidateKind::SketchExternalReference,0,0,active_sketch_id_,"external_point:contact"},viewer_->selection_filter()))
            for(const auto& ref:sketch->external_references)
                if(zima::sketcher::is_external_point_kind(ref.kind)&&!ref.broken&&ref.cached_points.size()==1)
                    offer(ref.id,ref.cached_points.front(),true);
        if(zima::viewer::matches_selection_filter(
            {zima::viewer::CandidateKind::SketchPoint,0,0,active_sketch_id_,"point"},viewer_->selection_filter())) {
            const auto hidden=sketcher::hidden_derived_control_points(*sketch);
            for(const auto& point:sketch->points)
                if(!hidden.contains(point.id))offer(point.id,{point.x,point.y},false);
        }
        if(chosen)return chosen;
    }
    if(second_snap_kind&&!reference_span_symmetry_coordinate&&!circular_contact)return std::nullopt;
    if(!circular_contact&&!axis_contact&&zima::viewer::matches_selection_filter(
        {zima::viewer::CandidateKind::SketchExternalReference,0,0,active_sketch_id_,"external_point:contact"},viewer_->selection_filter())) {
        for(bool midpoint:{true,false}) {
            if(midpoint?!midpoint_enabled:!contact_enabled)continue;
            std::optional<SketchRectangleMidpointSnap> chosen;double best_distance=2*tolerance;
            for(const auto& ref:sketch->external_references) {
                if(!zima::sketcher::is_external_point_kind(ref.kind)||ref.broken||ref.cached_points.size()!=1)continue;
                const auto p=ref.cached_points.front();
                for(std::size_t side=0;side<4;++side) {
                    auto proposed=opposite;
                    if(midpoint) {
                        if(side==0||side==2)proposed[0]=2*p[0]-first[0];
                        else proposed[1]=2*p[1]-first[1];
                    }
                    if(side==1)proposed[0]=p[0];
                    if(side==2)proposed[1]=p[1];
                    const std::array<std::array<double,2>,4> corners{{first,{proposed[0],first[1]},proposed,{first[0],proposed[1]}}};
                    const auto a=corners[side],b=corners[(side+1)%4];
                    const double dx=b[0]-a[0],dy=b[1]-a[1],squared=dx*dx+dy*dy;
                    if(squared<1e-16)continue;
                    const double t=((p[0]-a[0])*dx+(p[1]-a[1])*dy)/squared;
                    if(t<=1e-6||t>=1-1e-6||std::abs((p[0]-a[0])*dy-(p[1]-a[1])*dx)>1e-7*std::sqrt(squared))continue;
                    const double distance=std::hypot(proposed[0]-opposite[0],proposed[1]-opposite[1]);
                    if(distance>best_distance||std::abs(proposed[0]-first[0])<1e-9||std::abs(proposed[1]-first[1])<1e-9)continue;
                    best_distance=distance;chosen=SketchRectangleMidpointSnap{proposed,{{ref.id,side,true,midpoint}}};
                }
            }
            if(chosen)return chosen;
        }
    }
    if(!symmetry_enabled)return std::nullopt;
    struct AxisCandidate {
        std::string axis_id;
        double coordinate{};
        double distance{};
        std::size_t side_index{};
        std::optional<std::array<double,2>> contact;
    };
    std::array<std::optional<AxisCandidate>, 2> best;
    const auto offer = [&](const std::string& axis_id,
            const std::array<double, 2>& axis_origin,
            const std::array<double, 2>& axis_direction) {
        const double length = std::hypot(
            axis_direction[0], axis_direction[1]);
        if (length <= 1.0e-12) return;
        const double ux = axis_direction[0] / length;
        const double uy = axis_direction[1] / length;
        AxisCandidate candidate;
        candidate.axis_id = axis_id;
        double distance{};
        if (std::abs(uy) <= 1.0e-8) {
            const double axis_y = axis_origin[1];
            distance = std::abs((first[1] + opposite[1]) * 0.5 - axis_y);
            candidate.coordinate = 2.0 * axis_y - first[1];
            candidate.side_index = 1;
        } else if (std::abs(ux) <= 1.0e-8) {
            const double axis_x = axis_origin[0];
            distance = std::abs((first[0] + opposite[0]) * 0.5 - axis_x);
            candidate.coordinate = 2.0 * axis_x - first[0];
            candidate.side_index = 0;
        } else {
            return;
        }
        const std::size_t coordinate_index = candidate.side_index == 0 ? 0 : 1;
        if(reference_span_symmetry_coordinate&&coordinate_index!=*reference_span_symmetry_coordinate)return;
        if(circular_contact) {
            candidate.contact=circular_coordinate_contact(*sketch,second_snap_geometry_id,
                coordinate_index,candidate.coordinate,opposite,2.*tolerance);
            if(!candidate.contact)return;
            distance=.5*std::hypot((*candidate.contact)[0]-opposite[0],(*candidate.contact)[1]-opposite[1]);
        }
        candidate.distance = distance;
        if (distance <= tolerance &&
            std::abs(candidate.coordinate - first[coordinate_index]) > 1.0e-9 &&
            (!best[coordinate_index] ||
             distance < best[coordinate_index]->distance - 1.0e-12)) {
            best[coordinate_index] = std::move(candidate);
        }
    };
    offer("sketch_axis:x", {0.0, 0.0}, {1.0, 0.0});
    offer("sketch_axis:y", {0.0, 0.0}, {0.0, 1.0});
    for (const auto& segment : sketch->segments) {
        if (!segment.construction) continue;
        const auto* axis_first = sketch->find_point(segment.first_point_id);
        const auto* axis_second = sketch->find_point(segment.second_point_id);
        if (axis_first == nullptr || axis_second == nullptr) continue;
        offer(segment.id, {axis_first->x, axis_first->y},
            {axis_second->x - axis_first->x,
             axis_second->y - axis_first->y});
    }
    SketchRectangleMidpointSnap result{opposite, {}};
    if(circular_contact) {
        const auto nearest=best[0]&&(!best[1]||best[0]->distance<=best[1]->distance)?0u:1u;
        if(!best[nearest])return std::nullopt;
        result.opposite=*best[nearest]->contact;
    }
    for (std::size_t coordinate = 0; coordinate < best.size(); ++coordinate) {
        if (!best[coordinate]) continue;
        if(circular_contact) {
            if(std::abs(result.opposite[coordinate]-best[coordinate]->coordinate)>1.e-7)continue;
        } else result.opposite[coordinate] = best[coordinate]->coordinate;
        result.constraints.push_back({
            best[coordinate]->axis_id, best[coordinate]->side_index});
    }
    if (result.constraints.empty() ||
        std::abs(result.opposite[0] - first[0]) <= 1.0e-9 ||
        std::abs(result.opposite[1] - first[1]) <= 1.0e-9) {
        return std::nullopt;
    }
    return result;
}

void AssemblyWorkspaceWindow::accept_sketch_rectangle_axis(
    const zima::viewer::ViewerCandidate& candidate) {
    if (!sketch_rectangle_axis_selecting_ ||
        candidate.owner_id != active_sketch_id_ ||
        (candidate.kind != zima::viewer::CandidateKind::SketchSegment &&
         candidate.kind != zima::viewer::CandidateKind::SketchAxis)) return;
    if (candidate.kind == zima::viewer::CandidateKind::SketchAxis) {
        if (candidate.semantic_key != "sketch_axis:x" &&
            candidate.semantic_key != "sketch_axis:y") return;
        pending_rectangle_axis_id_ = candidate.semantic_key;
    } else {
        if (!candidate.semantic_key.starts_with("segment:")) return;
        pending_rectangle_axis_id_ = candidate.semantic_key.substr(8);
    }
    sketch_rectangle_axis_selecting_ = false;
    viewer_->set_candidate_filter({});
    preserve_view_on_refresh_ = true;
    refresh_scene();
    state_->setText(tr(
        "Orientovaný obdélník: určete délku podél vybrané konstrukční osy."));
}

bool AssemblyWorkspaceWindow::accept_sketch_polygon_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_polygon_active_) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return true;
    if (!pending_polygon_center_) {
        pending_polygon_center_ = *position;
        pending_curve_point_snaps_.clear();
        pending_curve_point_snaps_.push_back({std::exchange(pending_sketch_snap_geometry_id_,{}),std::exchange(pending_sketch_snap_kind_,std::nullopt)});
        state_->setText(tr("Pravidelný %1úhelník: určete vrchol na pomocné kružnici.")
            .arg(sketch_polygon_sides_));
        return true;
    }
    const double radius = std::hypot(
        (*position)[0] - (*pending_polygon_center_)[0],
        (*position)[1] - (*pending_polygon_center_)[1]);
    if (radius <= 1.0e-9) {
        state_->setText(tr("Mnohoúhelník musí mít nenulový poloměr."));
        return true;
    }
    try {
        if (!mutate_active_sketch([&](auto& target) {
                const auto polygon=target.add_regular_polygon(
                    (*pending_polygon_center_)[0], (*pending_polygon_center_)[1],
                    (*position)[0], (*position)[1], sketch_polygon_sides_);
                const auto support=std::ranges::find(target.circles,polygon.support_circle_id,&zima::sketcher::SketchCircle::id);
                if(support==target.circles.end())return;
                const auto center_id=support->center_point_id;
                if(!pending_curve_point_snaps_.empty())static_cast<void>(apply_sketch_point_snap(target,center_id,
                    pending_curve_point_snaps_.front().first,pending_curve_point_snaps_.front().second));
                static_cast<void>(apply_sketch_point_snap(target,polygon.vertex_ids.front(),pending_sketch_snap_geometry_id_,pending_sketch_snap_kind_));
            })) return true;
        pending_polygon_center_.reset();
        pending_curve_point_snaps_.clear();
        clear_completed_sketch_interaction();
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
        state_->setText(tr(
            "Pravidelný %1úhelník vytvořen. Kliknutím určete střed dalšího.")
            .arg(sketch_polygon_sides_));
    } catch (const std::exception& error) {
        state_->setText(QObject::tr(error.what()));
    }
    return true;
}

void AssemblyWorkspaceWindow::preview_sketch_polygon_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_polygon_active_ || !pending_polygon_center_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) {
        viewer_->set_transient_edges({});
        return;
    }
    const double dx = (*position)[0] - (*pending_polygon_center_)[0];
    const double dy = (*position)[1] - (*pending_polygon_center_)[1];
    const double radius = std::hypot(dx, dy);
    if (radius <= 1.0e-9) {
        viewer_->set_transient_edges({});
        return;
    }
    const double start_angle = std::atan2(dy, dx);
    constexpr double full_turn = 2.0 * 3.14159265358979323846;
    std::vector<zima::kernel::Vec3> vertices;
    vertices.reserve(sketch_polygon_sides_);
    for (unsigned index = 0; index < sketch_polygon_sides_; ++index) {
        const double angle = start_angle + full_turn *
            static_cast<double>(index) /
            static_cast<double>(sketch_polygon_sides_);
        vertices.push_back(sketch->world_point(
            (*pending_polygon_center_)[0] + radius * std::cos(angle),
            (*pending_polygon_center_)[1] + radius * std::sin(angle)));
    }
    std::vector<zima::kernel::ViewerEdge> preview;
    preview.reserve(sketch_polygon_sides_ + 1);
    for (unsigned index = 0; index < sketch_polygon_sides_; ++index) {
        preview.push_back({{
            vertices[index], vertices[(index + 1) % sketch_polygon_sides_]}, {}});
    }
    zima::kernel::ViewerEdge support_circle;
    constexpr std::size_t samples = 96;
    support_circle.points.reserve(samples + 1);
    for (std::size_t sample = 0; sample <= samples; ++sample) {
        const double angle = full_turn * static_cast<double>(sample) /
            static_cast<double>(samples);
        support_circle.points.push_back(sketch->world_point(
            (*pending_polygon_center_)[0] + radius * std::cos(angle),
            (*pending_polygon_center_)[1] + radius * std::sin(angle)));
    }
    preview.push_back(std::move(support_circle));
    viewer_->set_transient_edges(std::move(preview));
}

bool AssemblyWorkspaceWindow::accept_sketch_circle_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_circle_active_) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return true;
    if (!pending_circle_center_) {
        pending_circle_center_ = *position;
        pending_circle_tangent_inference_.reset();
        pending_curve_point_snaps_.clear();
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(tr("Kružnice skici: určete bod na obvodu."));
        return true;
    }
    pending_curve_point_snaps_.push_back({
        std::exchange(pending_sketch_snap_geometry_id_, {}),
        std::exchange(pending_sketch_snap_kind_, std::nullopt)});
    const auto& rim_snap = pending_curve_point_snaps_.back();
    const auto concentric_equal_radius=[&]() -> std::optional<std::pair<double,std::string>> {
        if((rim_snap.second!=zima::sketcher::ConstraintKind::PointOnCircle&&
            rim_snap.second!=zima::sketcher::ConstraintKind::PointOnLine)||
           !automatic_constraint_enabled(zima::sketcher::ConstraintKind::EqualLength))return {};
        const auto reference=std::ranges::find(sketch->external_references,rim_snap.first,&zima::sketcher::SketchExternalReference::id);
        if(reference==sketch->external_references.end())return {};
        const auto circle=zima::sketcher::external_reference_circle(*reference);
        if(!circle||std::hypot((*circle)[0]-(*pending_circle_center_)[0],(*circle)[1]-(*pending_circle_center_)[1])>1e-8*std::max(1.,(*circle)[2]))return {};
        return std::pair{(*circle)[2],reference->id};
    }();
    const bool has_rim_contact_snap = !rim_snap.first.empty() &&
        rim_snap.second.has_value()&&!concentric_equal_radius;
    double radius = std::hypot(
        (*position)[0] - (*pending_circle_center_)[0],
        (*position)[1] - (*pending_circle_center_)[1]);
    // Equal external circles with an already matching center need only =;
    // an arbitrary rim point would add a redundant contact. Other explicit
    // C or C+T contacts retain precedence over incidental equal radii.
    const auto tangent = concentric_equal_radius?std::optional<SketchCircleTangentInference>{}:pending_circle_tangent_inference_
        ? pending_circle_tangent_inference_
        : inferred_sketch_circle_tangent(*position);
    const auto equal_radius = concentric_equal_radius?concentric_equal_radius:tangent || has_rim_contact_snap
        ? std::optional<std::pair<double, std::string>>{}
        : inferred_sketch_circle_radius(*position);
    if (equal_radius) radius = equal_radius->first;
    else if (tangent) radius = tangent->radius;
    if (radius <= 1.0e-9) {
        state_->setText(tr("Kružnice musí mít nenulový poloměr."));
        return true;
    }
    try {
        if (!mutate_active_sketch([&](auto& target) {
            const auto created = target.add_circle(
                (*pending_circle_center_)[0], (*pending_circle_center_)[1], radius);
            const auto circle = std::ranges::find_if(target.circles,
                [&](const auto& value) { return value.id == created; });
            if (circle == target.circles.end()) return;
            if (!pending_curve_point_snaps_.empty()) {
                apply_sketch_point_snap(target, circle->center_point_id,
                    pending_curve_point_snaps_[0].first,
                    pending_curve_point_snaps_[0].second);
            }
            // A free second click only defines the radius. A native point snap
            // or tangent at an existing endpoint reuses that exact node.
            // Only an independent contact needs a newly created point.
            if (has_rim_contact_snap || tangent) {
                std::array rim_position{(*position)[0], (*position)[1]};
                if (tangent) rim_position = tangent->contact;
                std::string rim_point_id;
                if(has_rim_contact_snap && rim_snap.second==zima::sketcher::ConstraintKind::Coincident &&
                    target.find_point(rim_snap.first))rim_point_id=rim_snap.first;
                if(rim_point_id.empty() && tangent) {
                    const auto line=std::ranges::find(target.segments,tangent->support_id,&zima::sketcher::SketchSegment::id);
                    if(line!=target.segments.end())for(const auto& endpoint:{line->first_point_id,line->second_point_id}) {
                        const auto* point=target.find_point(endpoint);
                        if(std::hypot(point->x-rim_position[0],point->y-rim_position[1])<=1e-6){rim_point_id=endpoint;break;}
                    }
                }
                if(rim_point_id.empty()) {
                    auto rim_point=zima::sketcher::Sketch::create_point(rim_position[0],rim_position[1]);
                    rim_point_id=rim_point.id;target.points.push_back(std::move(rim_point));
                }
                // Tangency is added before the two incidence relations because
                // the incremental solver can otherwise classify it as redundant.
                if (tangent) {
                    static_cast<void>(target.add_tangent_constraint(
                        tangent->support_id, created, rim_point_id));
                }
                static_cast<void>(target.add_point_on_circle_constraint(
                    rim_point_id, created, true));
                const bool tangent_snap_already_owned = tangent &&
                    has_rim_contact_snap &&
                    rim_snap.first == tangent->support_id &&
                    rim_snap.second ==
                        tangent->contact_kind;
                if (has_rim_contact_snap && !tangent_snap_already_owned) {
                    rim_point_id=apply_sketch_point_snap(target, rim_point_id,
                        rim_snap.first, rim_snap.second);
                }
                const bool tangent_support_owns_point=tangent&&(
                    std::ranges::any_of(target.segments,[&](const auto& segment) {
                        return segment.id==tangent->support_id&&
                            (segment.first_point_id==rim_point_id||
                             segment.second_point_id==rim_point_id);
                    })||std::ranges::any_of(target.arcs,[&](const auto& arc) {
                        return arc.id==tangent->support_id&&
                            (arc.start_point_id==rim_point_id||
                             arc.end_point_id==rim_point_id);
                    }));
                if (tangent&&!tangent_support_owns_point) {
                    apply_sketch_point_snap(target, rim_point_id,
                        tangent->support_id,
                        tangent->contact_kind);
                }
            }
            if (equal_radius) {
                static_cast<void>(target.add_equal_radius_constraint(
                    equal_radius->second, created));
            }
        })) return true;
    } catch (const std::exception& error) {
        pending_circle_tangent_inference_.reset();
        if (pending_curve_point_snaps_.size() > 1) {
            pending_curve_point_snaps_.resize(1);
        }
        state_->setText(tr("Kružnici nelze vytvořit: %1")
            .arg(QObject::tr(error.what())));
        return true;
    }
    pending_circle_center_.reset();
    pending_circle_tangent_inference_.reset();
    pending_curve_point_snaps_.clear();
    clear_completed_sketch_interaction();
    preserve_view_on_refresh_ = true;
    refresh_tabs();
    refresh_scene();
    state_->setText(tr("Kružnice vytvořena. Kliknutím určete střed další kružnice."));
    return true;
}

void AssemblyWorkspaceWindow::preview_sketch_circle_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_circle_active_ || !pending_circle_center_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return;
    double radius = std::hypot(
        (*position)[0] - (*pending_circle_center_)[0],
        (*position)[1] - (*pending_circle_center_)[1]);
    const auto tangent = inferred_sketch_circle_tangent(*position);
    pending_circle_tangent_inference_ = tangent;
    const auto equal_radius = tangent
        ? std::optional<std::pair<double, std::string>>{}
        : inferred_sketch_circle_radius(*position);
    if (equal_radius) radius = equal_radius->first;
    else if (tangent) radius = tangent->radius;
    zima::kernel::ViewerEdge preview;
    constexpr std::size_t samples = 96;
    for (std::size_t sample = 0; sample <= samples; ++sample) {
        const double angle = 2.0 * 3.14159265358979323846 *
            static_cast<double>(sample) / static_cast<double>(samples);
        preview.points.push_back(sketch->world_point(
            (*pending_circle_center_)[0] + radius * std::cos(angle),
            (*pending_circle_center_)[1] + radius * std::sin(angle)));
    }
    viewer_->set_transient_edges({std::move(preview)});
    if (tangent) {
        viewer_->set_transient_labels({{sketch->world_point(tangent->contact[0],tangent->contact[1]), "C+T"}});
    } else if (equal_radius) {
        std::array rim_position{
            (*pending_circle_center_)[0] + radius,
            (*pending_circle_center_)[1]};
        const auto rim = sketch->world_point(rim_position[0], rim_position[1]);
        viewer_->set_transient_labels({{rim, "="}});
    } else {
        viewer_->set_transient_labels({});
    }
}

std::optional<std::pair<double, std::string>>
AssemblyWorkspaceWindow::inferred_sketch_circle_radius(
    const std::array<double, 2>& rim_position) const {
    if (!automatic_constraint_enabled(zima::sketcher::ConstraintKind::EqualLength)) return std::nullopt;
    const auto* sketch = active_sketch();
    if (sketch == nullptr || !pending_circle_center_ || viewer_ == nullptr) {
        return std::nullopt;
    }
    const double requested = std::hypot(
        rim_position[0] - (*pending_circle_center_)[0],
        rim_position[1] - (*pending_circle_center_)[1]);
    const double tolerance = viewer_->world_tolerance_for_pixels(
        16.0 * viewer_->devicePixelRatioF());
    std::optional<std::pair<double, std::string>> best;
    double best_difference = tolerance;
    const auto offer = [&](double radius, const std::string& id) {
        const double difference = std::abs(radius - requested);
        if (radius > 1.0e-12 && difference <= best_difference) {
            best_difference = difference;
            best = std::pair{radius, id};
        }
    };
    for (const auto& circle : sketch->circles) offer(circle.radius, circle.id);
    for (const auto& arc : sketch->arcs) offer(arc.radius, arc.id);
    for (const auto& reference : sketch->external_references) {
        if (const auto radius = sketch->circular_radius(reference.id))
            offer(*radius, reference.id);
    }
    return best;
}

std::optional<AssemblyWorkspaceWindow::SketchCircleTangentInference>
AssemblyWorkspaceWindow::inferred_sketch_circle_tangent(
    const std::array<double, 2>& rim_position) const {
    if (!automatic_constraint_enabled(zima::sketcher::ConstraintKind::Tangent)) return std::nullopt;
    const auto* sketch = active_sketch();
    if (sketch == nullptr || !pending_circle_center_ || viewer_ == nullptr) {
        return std::nullopt;
    }
    const double tolerance = viewer_->world_tolerance_for_pixels(
        sketch_circle_tangent_contact_pixels * viewer_->devicePixelRatioF());
    std::optional<SketchCircleTangentInference> best;
    double best_distance = tolerance;
    const auto offer_line = [&](const std::array<double, 2>& first,
            const std::array<double, 2>& second, const std::string& id,
            bool bounded) {
        const double dx = second[0] - first[0];
        const double dy = second[1] - first[1];
        const double length_squared = dx * dx + dy * dy;
        if (length_squared <= 1.0e-18) return;
        double parameter =
            (((*pending_circle_center_)[0] - first[0]) * dx +
             ((*pending_circle_center_)[1] - first[1]) * dy) /
            length_squared;
        if (bounded && (parameter < 0.0 || parameter > 1.0)) return;
        const std::array foot{
            first[0] + parameter * dx, first[1] + parameter * dy};
        const double cursor_distance = std::hypot(
            rim_position[0] - foot[0], rim_position[1] - foot[1]);
        if (cursor_distance > best_distance) return;
        const double radius = std::hypot(
            foot[0] - (*pending_circle_center_)[0],
            foot[1] - (*pending_circle_center_)[1]);
        if (radius <= 1.0e-12) return;
        best_distance = cursor_distance;
        best = SketchCircleTangentInference{radius, id, foot};
    };
    offer_line({0.0, 0.0}, {1.0, 0.0}, "sketch_axis:x", false);
    offer_line({0.0, 0.0}, {0.0, 1.0}, "sketch_axis:y", false);
    for (const auto& line : sketch->segments) {
        const auto* first = sketch->find_point(line.first_point_id);
        const auto* second = sketch->find_point(line.second_point_id);
        if (first == nullptr || second == nullptr) continue;
        offer_line({first->x, first->y}, {second->x, second->y}, line.id,
            true);
    }
    const auto offer_circle=[&](const std::array<double,2>& center,double support_radius,const std::string& id) {
        const double dx=(*pending_circle_center_)[0]-center[0],dy=(*pending_circle_center_)[1]-center[1];
        const double distance=std::hypot(dx,dy);if(distance<=1e-12)return;
        for(const double side:{1.,-1.}) {
            const std::array contact{center[0]+side*support_radius*dx/distance,center[1]+side*support_radius*dy/distance};
            const auto projected=sketch->project_point_to_curve(id,contact[0],contact[1]);
            if(!projected||std::hypot((*projected)[0]-contact[0],(*projected)[1]-contact[1])>1e-7)continue;
            const double cursor_distance=std::hypot(rim_position[0]-contact[0],rim_position[1]-contact[1]);
            const double radius=std::hypot(contact[0]-(*pending_circle_center_)[0],contact[1]-(*pending_circle_center_)[1]);
            if(cursor_distance>best_distance||radius<=1e-12)continue;
            best_distance=cursor_distance;
            best=SketchCircleTangentInference{radius,id,contact,zima::sketcher::ConstraintKind::PointOnCircle};
        }
    };
    for(const auto& circle:sketch->circles)if(const auto* p=sketch->find_point(circle.center_point_id))offer_circle({p->x,p->y},circle.radius,circle.id);
    for(const auto& arc:sketch->arcs)if(const auto* p=sketch->find_point(arc.center_point_id))offer_circle({p->x,p->y},arc.radius,arc.id);
    for(const auto& reference:sketch->external_references)if(!reference.broken)
        if(const auto circle=zima::sketcher::external_reference_circle(reference))offer_circle({(*circle)[0],(*circle)[1]},(*circle)[2],reference.id);
    return best;
}

std::vector<kernel::ViewerPoint> AssemblyWorkspaceWindow::pending_arc_keypoints(
        const kernel::Vec3& origin,const kernel::Vec3& direction) const {
    const auto* sketch=active_sketch();if(!sketch)return {};
    const auto ray=active_part_local_ray(origin,direction);
    const auto cursor=sketch->intersect_ray(ray.first,ray.second);if(!cursor)return {};
    std::optional<SketchPosition> center;
    SketchPosition major{},minor{};
    if(sketch_arc_active_&&pending_arc_center_) {
        center=pending_arc_center_;
        const auto rim=pending_arc_start_.value_or(*cursor);
        const double radius=std::hypot(rim[0]-(*center)[0],rim[1]-(*center)[1]);
        if(radius<=1e-9)return {};
        major={radius,0};minor={0,radius};
    } else if(sketch_elliptical_arc_active_&&pending_elliptical_arc_center_) {
        center=pending_elliptical_arc_center_;
        if(!pending_elliptical_arc_major_) {
            const double radius=std::hypot((*cursor)[0]-(*center)[0],(*cursor)[1]-(*center)[1]);
            if(radius<=1e-9)return {};
            major={radius,0};minor={0,radius};
        } else {
            major={(*pending_elliptical_arc_major_)[0]-(*center)[0],(*pending_elliptical_arc_major_)[1]-(*center)[1]};
            const auto minor_point=pending_elliptical_arc_minor_?pending_elliptical_arc_minor_:
                projected_ellipse_minor(*center,*pending_elliptical_arc_major_,*cursor);
            if(!minor_point)return {};
            minor={(*minor_point)[0]-(*center)[0],(*minor_point)[1]-(*center)[1]};
        }
    } else return {};
    std::vector<kernel::ViewerPoint> points;
    for(int quarter=0;quarter<4;++quarter) {
        // While defining the minor semi-axis only its two ends are valid.
        if(sketch_elliptical_arc_active_&&pending_elliptical_arc_major_&&!pending_elliptical_arc_minor_&&quarter%2==0)continue;
        const auto vector=quarter%2?minor:major;const double sign=quarter<2?1.:-1.;
        const SketchPosition point{(*center)[0]+sign*vector[0],(*center)[1]+sign*vector[1]};
        // Returning to the accepted start is a zero sweep, not an endpoint K.
        const auto start=sketch_arc_active_?pending_arc_start_:pending_elliptical_arc_start_;
        if(start&&std::hypot(point[0]-(*start)[0],point[1]-(*start)[1])<=1e-9)continue;
        auto world=sketch->world_point(point[0],point[1]);
        if(const auto* body=sketch_body(*sketch)) {
            kernel::ViewerMesh mesh;mesh.points.push_back({world,{}});
            world=workspace_.open_part(workspace_.active_document_id())->session.document().place_body_mesh(std::move(mesh),body->scope.id).points.front().position;
        }
        if(!workspace_.active_occurrence_path().empty())world=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),
            assembly::InstancePath::decode(workspace_.active_occurrence_path()),world);
        points.push_back({world,{active_sketch_id_,"sketch_curve_keypoint:preview:"+std::to_string(quarter),properties_dialog_instance_path_}});
    }
    return points;
}

bool AssemblyWorkspaceWindow::accept_sketch_arc_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_arc_active_) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return true;
    if(sketch_three_point_arc_) {
        const auto remember_snap=[&] {pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_,{}),
            std::exchange(pending_sketch_snap_kind_,std::nullopt)});};
        if(!pending_three_point_arc_[0]) {
            pending_three_point_arc_[0]=*position;remember_snap();
            state_->setText(tr("Oblouk třemi body: určete konec."));return true;
        }
        if(!pending_three_point_arc_[1]) {
            const auto chord=inferred_arc_chord(*position,pending_sketch_snap_geometry_id_,pending_sketch_snap_kind_);
            if(std::hypot(chord.position[0]-(*pending_three_point_arc_[0])[0],
                    chord.position[1]-(*pending_three_point_arc_[0])[1])<=1e-9) {
                state_->setText(tr("An arc needs three distinct, non-collinear points."));return true;
            }
            pending_three_point_arc_[1]=chord.position;remember_snap();
            pending_chord_kind_=chord.kind;pending_chord_axis_=chord.symmetry_axis_id;
            state_->setText(tr("Oblouk třemi body: určete průchozí bod."));return true;
        }
        auto snaps=pending_curve_point_snaps_;
        snaps.push_back({std::exchange(pending_sketch_snap_geometry_id_,{}),std::exchange(pending_sketch_snap_kind_,std::nullopt)});
        try {
            if(!mutate_active_sketch([&](auto& target) {
                const auto arc=zima::sketcher::add_three_point_arc(target,*pending_three_point_arc_[0],*pending_three_point_arc_[1],*position);
                std::array ids{arc.start_point_id,arc.end_point_id,arc.through_point_id};
                for(std::size_t i=0;i<ids.size()&&i<snaps.size();++i)
                    ids[i]=apply_sketch_point_snap(target,ids[i],snaps[i].first,snaps[i].second);
                if(pending_chord_kind_)try {
                    if(*pending_chord_kind_==sketcher::ConstraintKind::Symmetric)
                        static_cast<void>(target.add_symmetric_constraint(ids[0],ids[1],pending_chord_axis_));
                    else static_cast<void>(target.add_point_pair_constraint(ids[0],ids[1],*pending_chord_kind_));
                } catch(const sketcher::RedundantConstraint&) {
                    // The two selected supports already imply the chord relation.
                }
            }))return true;
            pending_three_point_arc_={};pending_curve_point_snaps_.clear();
            clear_completed_sketch_interaction();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
            state_->setText(tr("Oblouk vytvořen. Určete začátek dalšího oblouku třemi body."));
        } catch(const std::exception& error) {state_->setText(QObject::tr(error.what()));}
        return true;
    }
    if (!pending_arc_center_) {
        pending_arc_center_ = *position;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(tr("Oblouk skici: určete počáteční bod."));
        return true;
    }
    if (!pending_arc_start_) {
        if (std::hypot((*position)[0] - (*pending_arc_center_)[0],
                       (*position)[1] - (*pending_arc_center_)[1]) <= 1.0e-9) {
            state_->setText(tr("Počáteční bod oblouku nesmí ležet ve středu."));
            return true;
        }
        pending_arc_start_ = *position;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(tr(
            "Oblouk skici: určete koncový bod; RMB přepíná směr."));
        return true;
    }
    if (std::hypot((*position)[0] - (*pending_arc_center_)[0],
                   (*position)[1] - (*pending_arc_center_)[1]) <= 1.0e-9) {
        state_->setText(tr("Koncový bod oblouku nesmí ležet ve středu."));
        return true;
    }
    // The cursor chooses only the terminal angle. The live preview already
    // lies on the circle fixed by center + start; commit that exact projected
    // point as well. Passing the raw cursor position produced an endpoint at
    // a different radius and made an ordinary third LMB click fail model
    // validation unless it happened to land mathematically on the circle.
    const double radius = std::hypot(
        (*pending_arc_start_)[0] - (*pending_arc_center_)[0],
        (*pending_arc_start_)[1] - (*pending_arc_center_)[1]);
    const double end_dx = (*position)[0] - (*pending_arc_center_)[0];
    const double end_dy = (*position)[1] - (*pending_arc_center_)[1];
    const double end_length = std::hypot(end_dx, end_dy);
    const std::array projected_end{
        (*pending_arc_center_)[0] + radius * end_dx / end_length,
        (*pending_arc_center_)[1] + radius * end_dy / end_length};
    // Only the accepted center/start belong to pending input. A failed final
    // click must not leave an endpoint snap behind for the next attempt.
    auto point_snaps = pending_curve_point_snaps_;
    point_snaps.push_back({
        std::exchange(pending_sketch_snap_geometry_id_, {}),
        std::exchange(pending_sketch_snap_kind_, std::nullopt)});
    try {
        if (!mutate_active_sketch([&](auto& target) {
                const auto arc_id = target.add_arc(
                    (*pending_arc_center_)[0], (*pending_arc_center_)[1],
                    (*pending_arc_start_)[0], (*pending_arc_start_)[1],
                    projected_end[0], projected_end[1], false, 1.0e-6,
                    sketch_arc_clockwise_);
                const auto arc = std::ranges::find_if(target.arcs,
                    [&](const auto& value) { return value.id == arc_id; });
                if (arc == target.arcs.end()) return;
                // Circular arcs are stored counterclockwise. add_arc swaps
                // endpoints for clockwise input; bind snaps in click order.
                const std::array point_ids{arc->center_point_id,
                    sketch_arc_clockwise_ ? arc->end_point_id : arc->start_point_id,
                    sketch_arc_clockwise_ ? arc->start_point_id : arc->end_point_id};
                for (std::size_t index = 0;
                     index < point_ids.size() &&
                         index < point_snaps.size(); ++index) {
                    apply_sketch_point_snap(target, point_ids[index],
                        point_snaps[index].first, point_snaps[index].second);
                }
            })) return true;
        pending_arc_center_.reset();
        pending_arc_start_.reset();
        sketch_arc_clockwise_ = false;
        pending_curve_point_snaps_.clear();
        clear_completed_sketch_interaction();
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
        state_->setText(tr("Oblouk vytvořen. Kliknutím určete střed dalšího."));
    } catch (const std::exception& error) {
        state_->setText(QObject::tr(error.what()));
    }
    return true;
}

void AssemblyWorkspaceWindow::preview_sketch_arc_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_arc_active_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return;
    if(sketch_three_point_arc_) {
        if(!pending_three_point_arc_[0])return;
        const auto first=*pending_three_point_arc_[0];
        const auto end=pending_three_point_arc_[1].value_or(*position);
        zima::kernel::ViewerEdge preview;
        preview.points={sketch->world_point(first[0],first[1]),sketch->world_point(end[0],end[1])};
        if(pending_three_point_arc_[1])try {
            const auto arc=zima::sketcher::three_point_arc_geometry(first,end,*position);
            preview.points.clear();
            const double sweep=arc.end_angle-arc.start_angle;
            const auto samples=std::max(2,int(std::ceil(96*sweep/(2*std::acos(-1.)))));
            for(int i=0;i<=samples;++i) {
                const double a=arc.start_angle+sweep*i/samples;
                preview.points.push_back(sketch->world_point(arc.center[0]+arc.radius*std::cos(a),arc.center[1]+arc.radius*std::sin(a)));
            }
            state_->setText(tr("Oblouk třemi body: určete průchozí bod."));
        } catch(const std::exception& error) {state_->setText(QObject::tr(error.what()));}
        viewer_->set_transient_edges({std::move(preview)});
        viewer_->set_transient_points({sketch->world_point(first[0],first[1]),sketch->world_point(end[0],end[1])});
        return;
    }
    if(!pending_arc_center_)return;
    if (!pending_arc_start_) {
        viewer_->set_transient_edges({{{
            sketch->world_point((*pending_arc_center_)[0], (*pending_arc_center_)[1]),
            sketch->world_point((*position)[0], (*position)[1])}, {}}});
        viewer_->set_transient_points({sketch->world_point(
            (*pending_arc_center_)[0], (*pending_arc_center_)[1])});
        return;
    }
    const double radius = std::hypot(
        (*pending_arc_start_)[0] - (*pending_arc_center_)[0],
        (*pending_arc_start_)[1] - (*pending_arc_center_)[1]);
    double start_angle = std::atan2(
        (*pending_arc_start_)[1] - (*pending_arc_center_)[1],
        (*pending_arc_start_)[0] - (*pending_arc_center_)[0]);
    double end_angle = std::atan2(
        (*position)[1] - (*pending_arc_center_)[1],
        (*position)[0] - (*pending_arc_center_)[0]);
    constexpr double full_turn = 2.0 * 3.14159265358979323846;
    if (sketch_arc_clockwise_) std::swap(start_angle, end_angle);
    while (end_angle <= start_angle) end_angle += full_turn;
    const double sweep = end_angle - start_angle;
    const auto samples = std::max<std::size_t>(2,
        static_cast<std::size_t>(std::ceil(96.0 * sweep / full_turn)));
    zima::kernel::ViewerEdge preview;
    for (std::size_t sample = 0; sample <= samples; ++sample) {
        const double angle = start_angle + sweep *
            static_cast<double>(sample) / static_cast<double>(samples);
        preview.points.push_back(sketch->world_point(
            (*pending_arc_center_)[0] + radius * std::cos(angle),
            (*pending_arc_center_)[1] + radius * std::sin(angle)));
    }
    viewer_->set_transient_edges({std::move(preview)});
    viewer_->set_transient_points({
        sketch->world_point(
            (*pending_arc_center_)[0], (*pending_arc_center_)[1]),
        sketch->world_point(
            (*pending_arc_start_)[0], (*pending_arc_start_)[1])});
}

bool AssemblyWorkspaceWindow::accept_sketch_ellipse_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_ellipse_active_) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return true;
    if (!pending_ellipse_center_) {
        pending_ellipse_center_ = *position;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(tr("Elipsa skici: určete konec hlavní poloosy."));
        return true;
    }
    if (!pending_ellipse_major_) {
        if (std::hypot((*position)[0] - (*pending_ellipse_center_)[0],
                       (*position)[1] - (*pending_ellipse_center_)[1]) <= 1.0e-9) {
            state_->setText(tr("Hlavní poloosa elipsy musí mít nenulovou délku."));
            return true;
        }
        pending_ellipse_major_ = *position;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(tr("Elipsa skici: určete délku vedlejší poloosy."));
        return true;
    }
    pending_curve_point_snaps_.push_back({
        std::exchange(pending_sketch_snap_geometry_id_, {}),
        std::exchange(pending_sketch_snap_kind_, std::nullopt)});
    try {
        if (!mutate_active_sketch([&](auto& target) {
                const auto ellipse_id = target.add_ellipse(
                    (*pending_ellipse_center_)[0], (*pending_ellipse_center_)[1],
                    (*pending_ellipse_major_)[0], (*pending_ellipse_major_)[1],
                    (*position)[0], (*position)[1]);
                const auto ellipse = std::ranges::find_if(target.ellipses,
                    [&](const auto& value) { return value.id == ellipse_id; });
                if (ellipse == target.ellipses.end()) return;
                const std::array point_ids{ellipse->center_point_id,
                    ellipse->major_point_id, ellipse->minor_point_id};
                for (std::size_t index = 0;
                     index < point_ids.size() &&
                         index < pending_curve_point_snaps_.size(); ++index) {
                    apply_sketch_point_snap(target, point_ids[index],
                        pending_curve_point_snaps_[index].first,
                        pending_curve_point_snaps_[index].second);
                }
            })) return true;
        pending_ellipse_center_.reset();
        pending_ellipse_major_.reset();
        pending_curve_point_snaps_.clear();
        clear_completed_sketch_interaction();
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
        state_->setText(tr("Elipsa vytvořena. Kliknutím určete střed další elipsy."));
    } catch (const std::exception& error) {
        state_->setText(QObject::tr(error.what()));
    }
    return true;
}

void AssemblyWorkspaceWindow::preview_sketch_ellipse_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_ellipse_active_ || !pending_ellipse_center_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return;
    if (!pending_ellipse_major_) {
        viewer_->set_transient_edges({{{
            sketch->world_point((*pending_ellipse_center_)[0], (*pending_ellipse_center_)[1]),
            sketch->world_point((*position)[0], (*position)[1])}, {}}});
        viewer_->set_transient_points({sketch->world_point(
            (*pending_ellipse_center_)[0], (*pending_ellipse_center_)[1])});
        return;
    }
    const double dx = (*pending_ellipse_major_)[0] - (*pending_ellipse_center_)[0];
    const double dy = (*pending_ellipse_major_)[1] - (*pending_ellipse_center_)[1];
    const double major_radius = std::hypot(dx, dy);
    const double rotation = std::atan2(dy, dx);
    const double minor_radius = std::abs(
        -((*position)[0] - (*pending_ellipse_center_)[0]) * std::sin(rotation) +
         ((*position)[1] - (*pending_ellipse_center_)[1]) * std::cos(rotation));
    if (major_radius <= 1.0e-9 || minor_radius <= 1.0e-9) return;
    zima::kernel::ViewerEdge preview;
    constexpr std::size_t samples = 96;
    preview.points.reserve(samples + 1);
    for (std::size_t sample = 0; sample <= samples; ++sample) {
        const double parameter = 2.0 * 3.14159265358979323846 *
            static_cast<double>(sample) / static_cast<double>(samples);
        const double local_x = major_radius * std::cos(parameter);
        const double local_y = minor_radius * std::sin(parameter);
        preview.points.push_back(sketch->world_point(
            (*pending_ellipse_center_)[0] + local_x * std::cos(rotation) -
                local_y * std::sin(rotation),
            (*pending_ellipse_center_)[1] + local_x * std::sin(rotation) +
                local_y * std::cos(rotation)));
    }
    viewer_->set_transient_edges({std::move(preview)});
    viewer_->set_transient_points({
        sketch->world_point(
            (*pending_ellipse_center_)[0], (*pending_ellipse_center_)[1]),
        sketch->world_point(
            (*pending_ellipse_major_)[0], (*pending_ellipse_major_)[1])});
}

bool AssemblyWorkspaceWindow::accept_sketch_elliptical_arc_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_elliptical_arc_active_) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return true;
    if (!pending_elliptical_arc_center_) {
        pending_elliptical_arc_center_ = *position;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(tr(
            "Eliptický oblouk: určete konec hlavní poloosy."));
        return true;
    }
    if (!pending_elliptical_arc_major_) {
        if (std::hypot(
                (*position)[0] - (*pending_elliptical_arc_center_)[0],
                (*position)[1] - (*pending_elliptical_arc_center_)[1]) <=
            1.0e-9) {
            state_->setText(tr(
                "Hlavní poloosa eliptického oblouku musí mít nenulovou délku."));
            return true;
        }
        pending_elliptical_arc_major_ = *position;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(tr(
            "Eliptický oblouk: určete délku a stranu vedlejší poloosy."));
        return true;
    }
    if (!pending_elliptical_arc_minor_) {
        const bool exact_keypoint =
            pending_sketch_snap_geometry_id_.starts_with("sketch_keypoint:");
        const auto minor = exact_keypoint
            ? std::optional{*position}
            : projected_ellipse_minor(
                *pending_elliptical_arc_center_,
                *pending_elliptical_arc_major_, *position);
        if (!minor) {
            state_->setText(tr(
                "Vedlejší poloosa eliptického oblouku musí mít nenulovou délku."));
            return true;
        }
        pending_elliptical_arc_minor_ = *minor;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        pending_elliptical_arc_reversed_ = ellipse_axes_reversed(
            *pending_elliptical_arc_center_, *pending_elliptical_arc_major_,
            *pending_elliptical_arc_minor_);
        state_->setText(tr(
            "Eliptický oblouk: určete počáteční bod na elipse."));
        return true;
    }
    const auto projected = projected_ellipse_position(
        *pending_elliptical_arc_center_, *pending_elliptical_arc_major_,
        *pending_elliptical_arc_minor_, *position);
    if (!projected) {
        state_->setText(tr(
            "Bod eliptického oblouku nesmí ležet ve středu."));
        return true;
    }
    const bool exact_keypoint =
        pending_sketch_snap_geometry_id_.starts_with("sketch_keypoint:");
    const auto confirmed_position = exact_keypoint
        ? *position : projected->position;
    if (!pending_elliptical_arc_start_) {
        pending_elliptical_arc_start_ = confirmed_position;
        pending_curve_point_snaps_.push_back({
            std::exchange(pending_sketch_snap_geometry_id_, {}),
            std::exchange(pending_sketch_snap_kind_, std::nullopt)});
        state_->setText(pending_elliptical_arc_reversed_
            ? tr("Eliptický oblouk: určete koncový bod ve směru hodinových ručiček; RMB přepíná směr.")
            : tr("Eliptický oblouk: určete koncový bod proti směru hodinových ručiček; RMB přepíná směr."));
        return true;
    }
    if (std::hypot(
            confirmed_position[0] - (*pending_elliptical_arc_start_)[0],
            confirmed_position[1] - (*pending_elliptical_arc_start_)[1]) <=
        1.0e-9) {
        state_->setText(tr(
            "Počáteční a koncový bod eliptického oblouku musí být odlišné."));
        return true;
    }
    auto point_snaps = pending_curve_point_snaps_;
    point_snaps.push_back({
        std::exchange(pending_sketch_snap_geometry_id_, {}),
        std::exchange(pending_sketch_snap_kind_, std::nullopt)});
    // Keep both authored semi-axis points and their references unchanged.
    // A direction change selects the complementary interval in that frame.
    const bool axes_reversed = ellipse_axes_reversed(
        *pending_elliptical_arc_center_, *pending_elliptical_arc_major_,
        *pending_elliptical_arc_minor_);
    const bool swap_ends = axes_reversed != pending_elliptical_arc_reversed_;
    const auto arc_start = swap_ends ? confirmed_position : *pending_elliptical_arc_start_;
    const auto arc_end = swap_ends ? *pending_elliptical_arc_start_ : confirmed_position;
    try {
        if (!mutate_active_sketch([&](auto& target) {
            const auto arc_id = target.add_elliptical_arc(
            (*pending_elliptical_arc_center_)[0],
            (*pending_elliptical_arc_center_)[1],
            (*pending_elliptical_arc_major_)[0],
            (*pending_elliptical_arc_major_)[1],
            (*pending_elliptical_arc_minor_)[0],
            (*pending_elliptical_arc_minor_)[1],
            arc_start[0], arc_start[1], arc_end[0], arc_end[1], axes_reversed);
            const auto arc = std::ranges::find_if(target.elliptical_arcs,
                [&](const auto& value) { return value.id == arc_id; });
            if (arc == target.elliptical_arcs.end()) return;
            const std::array point_ids{arc->center_point_id,
                arc->major_point_id, arc->minor_point_id,
                swap_ends ? arc->end_point_id : arc->start_point_id,
                swap_ends ? arc->start_point_id : arc->end_point_id};
            for (std::size_t index = 0;
                 index < point_ids.size() &&
                     index < point_snaps.size(); ++index) {
                apply_sketch_point_snap(target, point_ids[index],
                    point_snaps[index].first, point_snaps[index].second);
            }
        })) return true;
        pending_elliptical_arc_center_.reset();
        pending_elliptical_arc_major_.reset();
        pending_elliptical_arc_minor_.reset();
        pending_elliptical_arc_start_.reset();
        pending_elliptical_arc_reversed_ = false;
        pending_curve_point_snaps_.clear();
        clear_completed_sketch_interaction();
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
        state_->setText(tr(
            "Eliptický oblouk vytvořen. Kliknutím určete střed dalšího."));
    } catch (const std::exception& error) {
        state_->setText(QObject::tr(error.what()));
    }
    return true;
}

void AssemblyWorkspaceWindow::preview_sketch_elliptical_arc_ray(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (!sketch_elliptical_arc_active_ ||
        !pending_elliptical_arc_center_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto cursor = sketch->intersect_ray(origin, direction);
    if (!cursor) return;
    if (!pending_elliptical_arc_major_) {
        viewer_->set_transient_edges({{{
            sketch->world_point(
                (*pending_elliptical_arc_center_)[0],
                (*pending_elliptical_arc_center_)[1]),
            sketch->world_point((*cursor)[0], (*cursor)[1])}, {}}});
        viewer_->set_transient_points({sketch->world_point(
            (*pending_elliptical_arc_center_)[0],
            (*pending_elliptical_arc_center_)[1])});
        return;
    }
    SketchPosition minor;
    if (pending_elliptical_arc_minor_) {
        minor = *pending_elliptical_arc_minor_;
    } else {
        const auto projected_minor = projected_ellipse_minor(
            *pending_elliptical_arc_center_, *pending_elliptical_arc_major_,
            *cursor);
        if (!projected_minor) {
            viewer_->set_transient_edges({});
            return;
        }
        minor = *projected_minor;
    }
    std::vector<zima::kernel::ViewerEdge> preview;
    zima::kernel::ViewerEdge axes;
    axes.construction = true;
    axes.points = {
        sketch->world_point(
            (*pending_elliptical_arc_center_)[0],
            (*pending_elliptical_arc_center_)[1]),
        sketch->world_point(
            (*pending_elliptical_arc_major_)[0],
            (*pending_elliptical_arc_major_)[1]),
        sketch->world_point(
            (*pending_elliptical_arc_center_)[0],
            (*pending_elliptical_arc_center_)[1]),
        sketch->world_point(minor[0], minor[1])};
    preview.push_back(std::move(axes));
    std::vector<zima::kernel::Vec3> accepted_points{
        sketch->world_point(
            (*pending_elliptical_arc_center_)[0],
            (*pending_elliptical_arc_center_)[1]),
        sketch->world_point(
            (*pending_elliptical_arc_major_)[0],
            (*pending_elliptical_arc_major_)[1])};
    if (pending_elliptical_arc_minor_) {
        accepted_points.push_back(sketch->world_point(minor[0], minor[1]));
    }
    if (pending_elliptical_arc_start_) {
        accepted_points.push_back(sketch->world_point(
            (*pending_elliptical_arc_start_)[0],
            (*pending_elliptical_arc_start_)[1]));
    }
    if (!pending_elliptical_arc_minor_) {
        preview.push_back(ellipse_preview_edge(
            *sketch, *pending_elliptical_arc_center_,
            *pending_elliptical_arc_major_, minor));
        viewer_->set_transient_edges(std::move(preview));
        viewer_->set_transient_points(std::move(accepted_points));
        return;
    }
    const auto projected = projected_ellipse_position(
        *pending_elliptical_arc_center_, *pending_elliptical_arc_major_,
        minor, *cursor);
    if (!projected) {
        viewer_->set_transient_edges(std::move(preview));
        viewer_->set_transient_points(std::move(accepted_points));
        return;
    }
    if (!pending_elliptical_arc_start_) {
        preview.push_back(ellipse_preview_edge(
            *sketch, *pending_elliptical_arc_center_,
            *pending_elliptical_arc_major_, minor));
        zima::kernel::ViewerEdge radial;
        radial.construction = true;
        radial.points = {
            sketch->world_point(
                (*pending_elliptical_arc_center_)[0],
                (*pending_elliptical_arc_center_)[1]),
            sketch->world_point(
                projected->position[0], projected->position[1])};
        preview.push_back(std::move(radial));
        viewer_->set_transient_edges(std::move(preview));
        viewer_->set_transient_points(std::move(accepted_points));
        return;
    }
    const auto start = projected_ellipse_position(
        *pending_elliptical_arc_center_, *pending_elliptical_arc_major_,
        minor, *pending_elliptical_arc_start_);
    if (!start) {
        viewer_->set_transient_edges(std::move(preview));
        return;
    }
    constexpr double full_turn = 2.0 * 3.14159265358979323846;
    double start_parameter = start->parameter;
    double end_parameter = projected->parameter;
    if (pending_elliptical_arc_reversed_ != ellipse_axes_reversed(
            *pending_elliptical_arc_center_, *pending_elliptical_arc_major_, minor))
        std::swap(start_parameter, end_parameter);
    while (end_parameter <= start_parameter) end_parameter += full_turn;
    const double sweep = end_parameter - start_parameter;
    if (sweep >= full_turn - 1.0e-12) {
        viewer_->set_transient_edges(std::move(preview));
        return;
    }
    zima::kernel::ViewerEdge arc;
    const auto samples = std::max<std::size_t>(8,
        static_cast<std::size_t>(std::ceil(192.0 * sweep / full_turn)));
    arc.points.reserve(samples + 1);
    for (std::size_t sample = 0; sample <= samples; ++sample) {
        const double parameter = start_parameter + sweep *
            static_cast<double>(sample) / static_cast<double>(samples);
        arc.points.push_back(sketch->world_point(
            (*pending_elliptical_arc_center_)[0] +
                ((*pending_elliptical_arc_major_)[0] -
                 (*pending_elliptical_arc_center_)[0]) * std::cos(parameter) +
                (minor[0] - (*pending_elliptical_arc_center_)[0]) *
                    std::sin(parameter),
            (*pending_elliptical_arc_center_)[1] +
                ((*pending_elliptical_arc_major_)[1] -
                 (*pending_elliptical_arc_center_)[1]) * std::cos(parameter) +
                (minor[1] - (*pending_elliptical_arc_center_)[1]) *
                    std::sin(parameter)));
    }
    preview.push_back(std::move(arc));
    viewer_->set_transient_edges(std::move(preview));
    viewer_->set_transient_points(std::move(accepted_points));
}

} // namespace zima::app
