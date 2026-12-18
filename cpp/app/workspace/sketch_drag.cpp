#include "sketch_fillet_helpers.hpp"
#include <zima/sketcher/curve_geometry.hpp>
#include "workspace_internal.hpp"
#include <QElapsedTimer>
#include "../motion_control_presentation.hpp"

namespace zima::app {
using namespace workspace_detail;


bool AssemblyWorkspaceWindow::begin_sketch_point_drag(
    const zima::viewer::ViewerCandidate& candidate,
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (qEnvironmentVariableIsSet("ZIMA_SKETCH_TRACE")) {
        QStringList workspace_selected;
        for (const auto& id : selected_sketch_geometry_ids_) {
            workspace_selected.push_back(QString::fromStdString(id));
        }
        QStringList viewer_selected;
        for (const auto& selected : viewer_->sketch_selection()) {
            viewer_selected.push_back(
                QString::fromStdString(selected.semantic_key));
        }
        qInfo().noquote() << "SKETCH_TRACE|WORKSPACE_DRAG_REQUEST|candidate="
            << QString::fromStdString(candidate.semantic_key)
            << "|workspace_selected=" << workspace_selected.join(',')
            << "|viewer_selected=" << viewer_selected.join(',');
    }
    if (properties_dialog_ != nullptr || sketch_segment_active_ ||
        sketch_rectangle_active_ || sketch_polygon_active_ ||
        sketch_offset_dialog_ || sketch_mirror_active_ || sketch_circle_active_ || sketch_arc_active_ ||
        sketch_ellipse_active_ || sketch_elliptical_arc_active_ ||
        sketch_bspline_active_ ||
        sketch_coincident_active_ || sketch_midpoint_active_ ||
        sketch_symmetric_active_ || sketch_concentric_active_ ||
        sketch_tangent_active_ || sketch_common_tangent_active_ ||
        sketch_segment_pair_active_ || sketch_corner_fillet_active_ ||
        sketch_universal_dimension_active_ ||
        candidate.owner_id != active_sketch_id_) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    constexpr std::string_view corner_handle_prefix{"corner_radius_handle:"};
    if (candidate.kind == zima::viewer::CandidateKind::SketchPoint &&
        candidate.semantic_key.starts_with(corner_handle_prefix)) {
        const auto payload = candidate.semantic_key.substr(
            corner_handle_prefix.size());
        const auto separator = payload.rfind(':');
        const auto radius_id = separator == std::string::npos
            ? std::string{} : payload.substr(0, separator);
        const auto radius = std::find_if(
            sketch->corner_radii.begin(), sketch->corner_radii.end(),
            [&](const auto& value) { return value.id == radius_id; });
        if (radius == sketch->corner_radii.end()) return false;
        if(sweep_profile_sketch_draft_) { section_drag_sketches_={*sweep_profile_sketch_draft_}; }
        else if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
            sketch_drag_document_ = part->session.document();
        } else if (const auto* assembly = workspace_.open_assembly(
                       workspace_.active_document_id())) {
            assembly_sketch_drag_document_ = assembly->session.document();
        } else {
            return false;
        }
        sketch_corner_drag_source_ = *sketch;
        sketch_corner_drag_first_segment_id_ = radius->first_segment_id;
        sketch_corner_drag_second_segment_id_ = radius->second_segment_id;
        sketch_corner_drag_vertex_id_ = radius->vertex_id;
        sketch_drag_point_id_.clear();
        sketch_drag_changed_ = false;
        state_->setText(tr(
            "Radius rohu: tažením bílého tečného bodu změňte nebo skryjte radius."));
        return true;
    }
    const auto viewer_selection = viewer_->sketch_selection();
    std::vector<std::string> selected_segments;
    // Only candidates which are still visibly selected in the View may arm
    // the corner gesture. The workspace mirror can outlive a viewer clear or
    // a Sketch switch; using that stale pair blocked every unrelated point.
    for (const auto& selected : viewer_selection) {
        const auto selected_id=sketch_fillet_candidate_id(sketch,selected);
        if(!selected_id.empty() && std::ranges::find(selected_segments,selected_id)==selected_segments.end())
            selected_segments.push_back(selected_id);
    }
    // Tree/box selection is the persistent application-side truth. During
    // the press that starts a drag, MeshView may already have promoted the
    // shared point to its confirmed candidate and no longer expose both
    // segments through sketch_selection(). Recover the still-selected
    // segment pair before considering an ordinary point/group move.
    for (const auto& selected_id : selected_sketch_geometry_ids_) {
        if (std::ranges::find(selected_segments, selected_id) !=
            selected_segments.end()) continue;
        if (zima::sketcher::fillet_curve_endpoints(*sketch,selected_id)) {
            selected_segments.push_back(selected_id);
        }
    }
    if (selected_segments.size() == 2) {
        const auto first = zima::sketcher::fillet_curve_endpoints(*sketch,selected_segments[0]);
        const auto second = zima::sketcher::fillet_curve_endpoints(*sketch,selected_segments[1]);
        if (first && second) {
            std::string shared_point_id;
            std::string offered_corner_point_id;
            if(const auto junction=zima::sketcher::fillet_curve_junction(*sketch,selected_segments[0],selected_segments[1])) {
                shared_point_id=(*junction)[0];
                for(const auto& point:*junction)if(candidate.semantic_key=="point:"+point)offered_corner_point_id=point;
            }
            const bool pressed_shared_point =
                candidate.kind == zima::viewer::CandidateKind::SketchPoint &&
                !offered_corner_point_id.empty();
            // Selecting the second segment is not the fillet gesture.  Start
            // only on the subsequent press of their shared persisted point;
            // otherwise the Ctrl-selection click itself consumes and clears
            // the just-completed pair before the user can drag the corner.
            if (!shared_point_id.empty() && pressed_shared_point) {
                if (qEnvironmentVariableIsSet("ZIMA_SKETCH_TRACE")) {
                    qInfo().noquote() << "SKETCH_TRACE|BRANCH|CORNER_FILLET|segments="
                        << QString::fromStdString(selected_segments[0]) << ','
                        << QString::fromStdString(selected_segments[1]) << "|point="
                        << QString::fromStdString(shared_point_id);
                }
                if(sweep_profile_sketch_draft_) { section_drag_sketches_={*sweep_profile_sketch_draft_}; }
                else if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
                    sketch_drag_document_ = part->session.document();
                } else if (const auto* assembly = workspace_.open_assembly(
                               workspace_.active_document_id())) {
                    assembly_sketch_drag_document_ = assembly->session.document();
                } else {
                    return false;
                }
                sketch_corner_drag_source_ = *sketch;
                sketch_corner_drag_first_segment_id_ = selected_segments[0];
                sketch_corner_drag_second_segment_id_ = selected_segments[1];
                sketch_corner_drag_vertex_id_ = shared_point_id;
                sketch_drag_point_id_.clear();
                sketch_drag_changed_ = false;
                state_->setText(tr(
                    "Zaoblení rohu: tažením společného bodu určete poloměr."));
                return true;
            }
            // Two selected segments explicitly request the corner-fillet
            // gesture. Never silently fall through to the ordinary point
            // mover when the pressed point is not their common endpoint;
            // that made the whole constrained geometry jump instead of
            // explaining why the fillet could not start.
            state_->setText(tr(
                "Zaoblení rohu: táhněte společným bodem dvou vybraných křivek."));
            return false;
        }
    }
    std::string point_id, geometry_id;
    const auto press = sketch->intersect_ray(origin, direction);
    const bool line = candidate.kind == zima::viewer::CandidateKind::SketchSegment && candidate.semantic_key.starts_with("segment:");
    const bool circle = candidate.kind == zima::viewer::CandidateKind::SketchCurve && candidate.semantic_key.starts_with("circle:");
    const bool ellipse = candidate.kind == zima::viewer::CandidateKind::SketchCurve && candidate.semantic_key.starts_with("ellipse:");
    if (line || circle || ellipse) {
        if (!press) return false;
        geometry_id = candidate.semantic_key.substr(circle ? 7 : 8);
        if (ellipse && std::ranges::find(sketch->ellipses, geometry_id, &zima::sketcher::SketchEllipse::id) == sketch->ellipses.end()) return false;
        if (line && std::ranges::find(sketch->segments, geometry_id, &zima::sketcher::SketchSegment::id) == sketch->segments.end()) return false;
        if (circle && std::ranges::find(sketch->circles, geometry_id, &zima::sketcher::SketchCircle::id) == sketch->circles.end()) return false;
    } else if (candidate.kind == zima::viewer::CandidateKind::SketchPoint && candidate.semantic_key.starts_with("point:")) {
        point_id = candidate.semantic_key.substr(6);
    } else return false;
    const auto* point = point_id.empty() ? nullptr : sketch->find_point(point_id);
    if (geometry_id.empty() && (point == nullptr || point->fixed)) {
        state_->setText(tr("Fixovaný bod nelze táhnout."));
        return false;
    }
    if(sweep_profile_sketch_draft_) { section_drag_sketches_={*sweep_profile_sketch_draft_}; }
    else if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
        sketch_drag_document_ = part->session.document();
    } else if (const auto* assembly =
                   workspace_.open_assembly(workspace_.active_document_id())) {
        assembly_sketch_drag_document_ = assembly->session.document();
    } else {
        return false;
    }
    sketch_drag_point_id_ = point_id;
    sketch_drag_geometry_id_ = geometry_id;
    if (!geometry_id.empty()) {
        sketch_contour_drag_source_ = *sketch;
        sketch_contour_drag_press_ = *press;
    }
    if (qEnvironmentVariableIsSet("ZIMA_SKETCH_TRACE")) {
        qInfo().noquote() << "SKETCH_TRACE|BRANCH|MOVE_POINT|point="
            << QString::fromStdString(point_id)
            << "|selected_segment_count=" << selected_segments.size();
    }
    sketch_drag_changed_ = false;
    return true;
}

void AssemblyWorkspaceWindow::update_sketch_point_drag(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    QElapsedTimer profile_timer;
    profile_timer.start();
    const auto profile_phase = [&](const char* name) {
        if (qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_SKETCH_DRAG")) {
            std::fprintf(stderr, "Sketch drag %s: %.3f ms\n", name,
                profile_timer.nsecsElapsed() / 1e6);
        }
        profile_timer.restart();
    };
    if (!sketch_drag_document_ && !assembly_sketch_drag_document_ && section_drag_sketches_.empty()) return;
    auto& sketches = !section_drag_sketches_.empty() ? section_drag_sketches_ : sketch_drag_document_
        ? sketch_drag_document_->sketches
        : assembly_sketch_drag_document_->sketches;
    const auto current_sketch = std::find_if(
        sketches.begin(), sketches.end(),
        [&](const auto& value) { return value.id == active_sketch_id_; });
    if (current_sketch == sketches.end()) return;
    const auto position = current_sketch->intersect_ray(origin, direction);
    if (!position) return;
    auto next_sketch = std::find_if(sketches.begin(), sketches.end(),
        [&](const auto& value) { return value.id == active_sketch_id_; });
    if (sketch_corner_drag_source_) {
        const auto& source = *sketch_corner_drag_source_;
        const auto* vertex=source.find_point(sketch_corner_drag_vertex_id_);
        if(!vertex)return;
        const auto inward_vector=[&](const std::string& id) {
            const auto ends=zima::sketcher::fillet_curve_endpoints(source,id);
            if(!ends)return std::array{0.,0.};
            const bool start=(*ends)[0]==vertex->id;
            const auto curve=zima::sketcher::sketch_curve_geometry(source,id);
            const double parameter=start?0.:1.;
            const auto p=zima::kernel::bspline_value(curve,parameter);
            const auto q=zima::kernel::bspline_value(curve,1.-parameter);
            const auto n=zima::sketcher::curve_offset_point(curve,parameter,1.);
            const double scale=std::hypot(p.x-q.x,p.y-q.y)*(start?1.:-1.);
            return std::array{scale*(n.y-p.y),-scale*(n.x-p.x)};
        };
        std::array<double,2> first_vector,second_vector;
        try {
            first_vector=inward_vector(sketch_corner_drag_first_segment_id_);
            second_vector=inward_vector(sketch_corner_drag_second_segment_id_);
        } catch(const std::exception&) {
            // An unusable draft tangent must not terminate a mouse gesture or
            // replace the last valid preview.
            return;
        }
        const double first_length = std::hypot(first_vector[0], first_vector[1]);
        const double second_length = std::hypot(second_vector[0], second_vector[1]);
        if (first_length <= 1.0e-12 || second_length <= 1.0e-12) return;
        const std::array first_direction{
            first_vector[0] / first_length, first_vector[1] / first_length};
        const std::array second_direction{
            second_vector[0] / second_length, second_vector[1] / second_length};
        const double cosine = std::clamp(
            first_direction[0] * second_direction[0] +
                first_direction[1] * second_direction[1], -1.0, 1.0);
        const double half_angle_tangent = std::tan(std::acos(cosine) * 0.5);
        if (!std::isfinite(half_angle_tangent) ||
            half_angle_tangent <= 1.0e-12) return;
        const std::array cursor_vector{
            (*position)[0] - vertex->x, (*position)[1] - vertex->y};
        double tangent_distance = std::max(0.0, std::max(
            cursor_vector[0] * first_direction[0] +
                cursor_vector[1] * first_direction[1],
            cursor_vector[0] * second_direction[0] +
                cursor_vector[1] * second_direction[1]));
        // A pointer exactly over the native corner can unproject a few floating
        // point units away from it. Treat only a sub-pixel miss as the explicit
        // sharp-corner intent so a mouse drag can restore an exact zero radius.
        if (tangent_distance <= viewer_->world_tolerance_for_pixels(
                0.05 * viewer_->devicePixelRatioF())) {
            tangent_distance = 0.0;
        }
        const double maximum_radius = std::min(first_length, second_length) *
            half_angle_tangent * (1.0 - 1.0e-6);
        const double radius = std::min(
            tangent_distance * half_angle_tangent, maximum_radius);
        *next_sketch = source;
        const bool had_radius = std::any_of(
            source.corner_radii.begin(), source.corner_radii.end(),
            [&](const auto& value) {
                return value.vertex_id == sketch_corner_drag_vertex_id_ &&
                    ((value.first_segment_id ==
                          sketch_corner_drag_first_segment_id_ &&
                      value.second_segment_id ==
                          sketch_corner_drag_second_segment_id_) ||
                     (value.first_segment_id ==
                          sketch_corner_drag_second_segment_id_ &&
                      value.second_segment_id ==
                          sketch_corner_drag_first_segment_id_));
            });
        try {
            static_cast<void>(next_sketch->add_corner_fillet(
                sketch_corner_drag_first_segment_id_,
                sketch_corner_drag_second_segment_id_, radius));
        } catch (const std::exception& error) {
            state_->setText(QObject::tr(error.what()));
            return;
        }
        sketch_drag_changed_ = radius > 1.0e-9 || had_radius;
        show_sketch_drag_preview(*next_sketch);
        state_->setText(tr("Zaoblení rohu: R %1 mm").arg(radius, 0, 'f', 3));
        return;
    }
    if (next_sketch == sketches.end()) return;
    if (sketch_contour_drag_source_) {
        auto draft = *sketch_contour_drag_source_;
        // Ray unprojection uses the View's floating-point matrices. Treat a
        // hundredth of a pixel as returning to the original gesture, without
        // rounding the geometry or changing the solver's tolerances.
        const double return_tolerance = std::max(1e-9,
            viewer_->world_tolerance_for_pixels(0.01 * viewer_->devicePixelRatioF()));
        bool returned_to_press = std::hypot((*position)[0]-sketch_contour_drag_press_[0],
            (*position)[1]-sketch_contour_drag_press_[1]) <= return_tolerance;
        if (const auto circle = std::ranges::find(draft.circles, sketch_drag_geometry_id_, &zima::sketcher::SketchCircle::id);
            circle != draft.circles.end()) {
            const auto* center = draft.find_point(circle->center_point_id);
            returned_to_press = std::abs(std::hypot((*position)[0]-center->x, (*position)[1]-center->y) -
                std::hypot(sketch_contour_drag_press_[0]-center->x, sketch_contour_drag_press_[1]-center->y)) <= return_tolerance;
        }
        if (!returned_to_press && !draft.drag_contour(sketch_drag_geometry_id_, sketch_contour_drag_press_, *position)) {
            state_->setText(tr("Obrys nelze přesunout mimo vazby nebo absolutní meze."));
            return;
        }
        *next_sketch = std::move(draft);
        sketch_drag_changed_ = next_sketch->points != sketch_contour_drag_source_->points ||
            next_sketch->circles != sketch_contour_drag_source_->circles ||
            next_sketch->ellipses != sketch_contour_drag_source_->ellipses;
        profile_phase("solver");
        show_sketch_drag_preview(*next_sketch);
        profile_phase("view");
        state_->setText(tr("Tažení obrysu: změna se uloží po puštění levého tlačítka."));
        return;
    }
    bool moved = false;
    moved = next_sketch->move_point(
        sketch_drag_point_id_, (*position)[0], (*position)[1]);
    profile_phase("solver");
    if (!moved) {
        state_->setText(tr("Bod nelze přesunout mimo vazby nebo absolutní meze."));
        return;
    }
    sketch_drag_changed_ = true;
    show_sketch_drag_preview(*next_sketch);
    profile_phase("view");
    state_->setText(tr("Tažení bodu: poloha je pouze transientní do puštění LMB."));
}

void AssemblyWorkspaceWindow::end_sketch_point_drag() {
    if (!sketch_drag_document_ && !assembly_sketch_drag_document_ && section_drag_sketches_.empty()) return;
    const bool corner_radius_drag = sketch_corner_drag_source_.has_value();
    const auto dragged_geometry_id = sketch_drag_geometry_id_;
    const bool restore_contour_scene = !dragged_geometry_id.empty() && sketch_drag_overlay_active_;
    const std::string dragged_point_id = sketch_drag_point_id_;
    sketch_drag_point_id_.clear();
    const bool changed = sketch_drag_changed_;
    sketch_drag_changed_ = false;
    if (changed) {
        if(!section_drag_sketches_.empty()) { const auto draft=section_drag_sketches_.front();mutate_active_sketch([&](auto& target){target=draft;}); }
        else if (auto* part = workspace_.open_part(workspace_.active_document_id());
            part != nullptr && sketch_drag_document_) {
            part->session.commit(std::move(*sketch_drag_document_),
                part->session.calculated_boundaries());
        } else if (auto* assembly =
                       workspace_.open_assembly(workspace_.active_document_id());
                   assembly != nullptr && assembly_sketch_drag_document_) {
            assembly->session.commit(std::move(*assembly_sketch_drag_document_));
        }
        preserve_view_on_refresh_ = true;
        refresh_tabs();
    }
    sketch_drag_document_.reset();
    assembly_sketch_drag_document_.reset();
    section_drag_sketches_.clear();
    sketch_drag_geometry_id_.clear();
    sketch_contour_drag_source_.reset();
    sketch_corner_drag_source_.reset();
    sketch_corner_drag_first_segment_id_.clear();
    sketch_corner_drag_second_segment_id_.clear();
    sketch_corner_drag_vertex_id_.clear();
    clear_sketch_drag_preview();
    // A SketchPoint press arms a possible drag before the ordinary selection
    // callback runs. Releasing it without a mouse move is therefore an
    // ordinary one-click selection, not a scene-changing operation. Rebuilding
    // here used to clear the freshly synchronized Tree/View selection and made
    // the point unavailable to the immediately following Delete key.
    if (changed || restore_contour_scene) {
        preserve_view_on_refresh_ = true;
        refresh_scene();
    }
    if (!dragged_point_id.empty() || !dragged_geometry_id.empty()) {
        const auto* sketch = active_sketch();
        const auto selected_id = dragged_geometry_id.empty() ? dragged_point_id : dragged_geometry_id;
        if (sketch != nullptr && (!dragged_geometry_id.empty() || sketch->find_point(dragged_point_id) != nullptr)) {
            clear_selected_sketch_geometry();
            selected_sketch_point_id_ = dragged_point_id;
            selected_sketch_geometry_ids_ = {selected_id};
            {
                // Rebuild selection as one atomic application-side state. The
                // ordinary Tree callback would otherwise clear the point on
                // the intermediate clearSelection() notification.
                const QSignalBlocker tree_signals(tree_);
                tree_->clearSelection();
                QTreeWidgetItemIterator iterator(tree_);
                while (*iterator != nullptr) {
                    auto* item = *iterator;
                    if (item->data(0, Qt::UserRole + 3).toString() ==
                            QStringLiteral("sketch-geometry") &&
                        item->data(0, Qt::UserRole).toString() ==
                            QString::fromStdString(selected_id) &&
                        item->data(0, Qt::UserRole + 4).toString() ==
                            QString::fromStdString(active_sketch_id_)) {
                        item->setSelected(true);
                        tree_->setCurrentItem(item);
                        tree_->scrollToItem(item);
                        break;
                    }
                    ++iterator;
                }
            }
            const bool line = std::ranges::find(sketch->segments, selected_id, &zima::sketcher::SketchSegment::id) != sketch->segments.end();
            const bool ellipse = std::ranges::find(sketch->ellipses, selected_id, &zima::sketcher::SketchEllipse::id) != sketch->ellipses.end();
            viewer_->confirm_reference(active_sketch_id_,
                (dragged_geometry_id.empty() ? "point:" : line ? "segment:" : ellipse ? "ellipse:" : "circle:") + selected_id, {},
                dragged_geometry_id.empty() ? zima::viewer::CandidateKind::SketchPoint :
                line ? zima::viewer::CandidateKind::SketchSegment : zima::viewer::CandidateKind::SketchCurve);
            sketch_fix_point_action_->setEnabled(dragged_geometry_id.empty());
        }
    }
    if (!dragged_geometry_id.empty()) {
        state_->setText(changed ? tr("Změna obrysu byla uložena jako jedna revize.") : tr("Obrys se nezměnil."));
        return;
    }
    state_->setText(changed
        ? corner_radius_drag
            ? tr("Zaoblení rohu bylo uloženo jako jedna revize.")
            : tr("Poloha bodu byla uložena jako jedna revize.")
        : corner_radius_drag
            ? tr("Zaoblení rohu nebylo vytvořeno.")
            : tr("Poloha bodu se nezměnila."));
}

bool AssemblyWorkspaceWindow::begin_placement_reference_drag(
    const zima::viewer::ViewerCandidate& candidate) {
    if (candidate.kind != zima::viewer::CandidateKind::Dimension ||
        !candidate.semantic_key.starts_with("placement-reference:") ||
        candidate.owner_id != workspace_.active_document_id() ||
        candidate.instance_path != workspace_.active_occurrence_path() ||
        (properties_dialog_ && !component_placement_dialog_)) return false;
    auto* assembly = workspace_.open_assembly(candidate.owner_id);
    if (assembly == nullptr) return false;
    const auto key=candidate.semantic_key.ends_with(":handle")
        ?candidate.semantic_key.substr(0,candidate.semantic_key.size()-7):candidate.semantic_key;
    const auto separator = key.rfind(':');
    if (separator == std::string::npos || separator <= 20) return false;
    const std::string occurrence_id =
        key.substr(20, separator - 20);
    std::size_t row_index{};
    try {
        row_index = static_cast<std::size_t>(
            std::stoul(key.substr(separator + 1)));
    } catch (const std::exception&) {
        return false;
    }
    auto input = assembly->session.document();
    auto* occurrence = input.find_occurrence(occurrence_id);
    if (component_placement_dialog_) {
        if (!occurrence ||
            component_placement_dialog_->occurrence_id() != occurrence_id) return false;
        *occurrence = component_placement_dialog_->pending_value();
        try { assembly::ComponentPlacementContext(input).solve(input,occurrence_id,false); }
        catch (const std::exception&) { return false; }
    }
    if (occurrence == nullptr ||
        row_index >= occurrence->placement_references.size()) return false;
    const auto& row = occurrence->placement_references[row_index];
    const bool free_rotation=row.mate_type==assembly::MateKind::AxisCoincident;
    if((row.offset_locked&&!free_rotation) || occurrence->grounded || occurrence->suppressed)return false;
    if(free_rotation&&!input.component_axis_rotation(occurrence_id,row_index,1.))return false;
    if (row.mate_type != zima::assembly::MateKind::PlaneCoincident &&
        row.mate_type != zima::assembly::MateKind::PlaneAngle && !free_rotation) return false;
    zima::kernel::Vec3 reference_point;
    zima::kernel::Vec3 reference_direction;
    if(!free_rotation) {
        const auto target =
            input.resolve_plane(row.target_reference);
        if (target.status != zima::assembly::MateStatus::Valid) return false;
        reference_point = target.plane.point;
        reference_direction = target.plane.normal;
    }
    placement_reference_drag_document_ = std::move(input);
    prepare_component_motion_preview(*placement_reference_drag_document_);
    placement_reference_drag_document_id_ = candidate.owner_id;
    placement_reference_drag_occurrence_id_ = occurrence_id;
    placement_reference_drag_index_ = row_index;
    placement_reference_drag_axis_point_ = reference_point;
    placement_reference_drag_axis_direction_ = reference_direction;
    placement_reference_drag_free_rotation_=free_rotation;
    placement_reference_drag_preview_scale_=1.;
    placement_reference_drag_angular_ =
        row.mate_type == zima::assembly::MateKind::PlaneAngle || free_rotation;
    placement_reference_drag_last_angle_=free_rotation?0.:row.offset;
    if(placement_reference_drag_angular_) {
        if(row.flip)placement_reference_drag_axis_direction_={-reference_direction.x,-reference_direction.y,-reference_direction.z};
        if(!free_rotation)placement_reference_drag_plane_normal_=placement_reference_drag_document_->placement_reference_angle_axis(row);
        if(candidate.geometry_index<viewer_->mesh().dimensions.size())
            placement_reference_drag_plane_normal_=viewer_->mesh().dimensions[candidate.geometry_index].plane_normal;
        if (const auto shown = viewer_->dimension_source(candidate); shown && shown->kind==kernel::ViewerDimensionKind::Angular) {
            placement_reference_drag_last_angle_=shown->value;
            // Use the owning Assembly frame, not the displayed top-level
            // occurrence transform. The radial arm is perpendicular to the
            // reference plane's normal, so it also supplies the zero-angle ray.
            auto origin = shown->witness_first;
            auto end = shown->line_first;
            auto normal = shown->plane_normal;
            // The idle arm has a screen-sized endpoint. Retain its world
            // radius for the transient circle without changing the native
            // zero-angle ray or the placement/drag equations below.
            if(shown->rotation_handle)if(const auto tip=viewer_->dimension_handle_position(candidate,0))
                if(const auto ray=viewer_->ray_at(*tip)) {
                    const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
                    const kernel::Vec3 delta{origin.x-ray->first.x,origin.y-ray->first.y,origin.z-ray->first.z};
                    const double denominator=dot(ray->second,normal),length=std::hypot(end.x-origin.x,end.y-origin.y,end.z-origin.z);
                    if(std::abs(denominator)>1e-12&&length>1e-12) {
                        const double t=dot(delta,normal)/denominator;
                        placement_reference_drag_preview_scale_=std::hypot(ray->first.x+t*ray->second.x-origin.x,
                            ray->first.y+t*ray->second.y-origin.y,ray->first.z+t*ray->second.z-origin.z)/length;
                    }
                }
            if (!candidate.instance_path.empty()) {
                const auto prefix = assembly::InstancePath::decode(candidate.instance_path);
                const auto top = workspace_.displayed_document_id();
                origin = workspace_.occurrence_point_from_scene(top, prefix, origin);
                end = workspace_.occurrence_point_from_scene(top, prefix, end);
                normal = workspace_.occurrence_direction_from_scene(top, prefix, normal);
            }
            placement_reference_drag_axis_point_ = origin;
            placement_reference_drag_axis_direction_ = {
                end.x - origin.x, end.y - origin.y, end.z - origin.z};
            placement_reference_drag_plane_normal_ = normal;
        }
    }
    placement_reference_drag_pointer_angle_=placement_reference_drag_last_angle_;
    placement_reference_drag_start_value_=placement_reference_drag_last_angle_;
    placement_reference_drag_changed_ = false;
    state_->setText(placement_reference_drag_angular_
        ? tr("Tažením měníte úhel reference umístění.")
        : tr("Tažením měníte odsazení reference umístění."));
    return true;
}

void AssemblyWorkspaceWindow::update_placement_reference_drag(
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction) {
    if (!placement_reference_drag_document_) return;
    double value{};
    try {
        value = placement_reference_drag_angular_
            ? zima::assembly::AssemblyDocument::project_angular_drag_value(
                placement_reference_drag_axis_point_,
                placement_reference_drag_axis_direction_,
                placement_reference_drag_plane_normal_,
                ray_origin, ray_direction)
            : zima::assembly::AssemblyDocument::project_linear_drag_value(
                placement_reference_drag_axis_point_,
                placement_reference_drag_axis_direction_,
                ray_origin, ray_direction);
    } catch (const std::invalid_argument&) {
        return;
    }
    auto* occurrence = placement_reference_drag_document_->find_occurrence(
        placement_reference_drag_occurrence_id_);
    if (occurrence == nullptr ||
        placement_reference_drag_index_ >= occurrence->placement_references.size())
        return;
    auto& row = occurrence->placement_references[placement_reference_drag_index_];
    if(placement_reference_drag_angular_) {
        // Raw pointer winding and the accepted stepped value are independent.
        // Sub-degree samples must accumulate, including across +/-180 degrees.
        const double turn=std::remainder(value-placement_reference_drag_pointer_angle_,360.);
        if(std::abs(std::abs(turn)-180.)<1e-10)return;
        placement_reference_drag_pointer_angle_+=turn;
        value=placement_reference_drag_pointer_angle_;
    }
    value=assembly::manual_motion_step(value,placement_reference_drag_start_value_,1.);
    if (!placement_reference_drag_free_rotation_ && row.lower_limit) value = std::max(value, *row.lower_limit);
    if (!placement_reference_drag_free_rotation_ && row.upper_limit) value = std::min(value, *row.upper_limit);
    if (std::abs(value - (placement_reference_drag_free_rotation_?placement_reference_drag_last_angle_:row.offset)) <= 1.0e-9) return;
    const double previous_value = row.offset;
    const auto previous_placement=occurrence->placement;
    if(placement_reference_drag_free_rotation_) {
        const auto rotated=placement_reference_drag_document_->component_axis_rotation(
            placement_reference_drag_occurrence_id_,placement_reference_drag_index_,
            std::remainder(value-placement_reference_drag_last_angle_,360.));
        if(!rotated)return;
        occurrence->placement=*rotated;
    }else row.offset = value;
    try {
        if(component_motion_context_&&component_motion_context_->matches(*placement_reference_drag_document_))
            component_motion_context_->solve(*placement_reference_drag_document_,placement_reference_drag_occurrence_id_,false);
        else assembly::ComponentPlacementContext(*placement_reference_drag_document_).solve(*placement_reference_drag_document_,placement_reference_drag_occurrence_id_,false);
    }
    catch (const std::exception& error) {
        row.offset = previous_value;
        occurrence->placement=previous_placement;
        state_->setText(QObject::tr(error.what()));
        return;
    }
    placement_reference_drag_changed_ = true;
    placement_reference_drag_last_angle_=value;
    auto grip=placement_reference_drag_axis_point_;
    std::vector<std::pair<kernel::Vec3,kernel::Vec3>> guides;
    if(placement_reference_drag_angular_) {
        const auto axis=placement_reference_drag_plane_normal_;
        const auto source_ray=placement_reference_drag_axis_direction_;
        const kernel::Vec3 ray{source_ray.x*placement_reference_drag_preview_scale_,
            source_ray.y*placement_reference_drag_preview_scale_,source_ray.z*placement_reference_drag_preview_scale_};
        const double length=std::hypot(axis.x,axis.y,axis.z);
        if(length>1e-12) {
            const kernel::Vec3 normal{axis.x/length,axis.y/length,axis.z/length};
            const kernel::Vec3 side{normal.y*ray.z-normal.z*ray.y,
                normal.z*ray.x-normal.x*ray.z,normal.x*ray.y-normal.y*ray.x};
            const double angle=value*std::acos(-1.)/180.;
            grip={grip.x+ray.x*std::cos(angle)+side.x*std::sin(angle),
                grip.y+ray.y*std::cos(angle)+side.y*std::sin(angle),
                grip.z+ray.z*std::cos(angle)+side.z*std::sin(angle)};
            const auto radians=[](std::optional<double> v)->std::optional<double>{return v?std::optional{*v*std::numbers::pi/180.}:std::nullopt;};
            guides=viewer::motion_guides(placement_reference_drag_axis_point_,grip,{},normal,true,
                angle,radians(row.lower_limit),radians(row.upper_limit),1.);
        }
    }else {
        const auto axis=placement_reference_drag_axis_direction_;
        const double length=std::hypot(axis.x,axis.y,axis.z);
        if(length>1e-12)grip={grip.x+axis.x*value/length,grip.y+axis.y*value/length,grip.z+axis.z*value/length};
        guides=viewer::motion_guides(placement_reference_drag_axis_point_,grip,axis,{},false,value,row.lower_limit,row.upper_limit,30.);
    }
    if(update_component_motion_preview(*placement_reference_drag_document_,grip,std::move(guides),motion_value_label(*viewer_,value,placement_reference_drag_angular_))) {
        // Only the driven component moves during this gesture. Its followers
        // consume the final exact frame once, on release.
    }else if (placement_reference_drag_document_id_ != workspace_.displayed_document_id() &&
        !workspace_.active_occurrence_path().empty()) {
        viewer_->set_mesh(workspace_.build_scene_with_assembly_override(
            workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(workspace_.active_occurrence_path()),
            *placement_reference_drag_document_), false);
    } else {
        viewer_->set_mesh(placement_reference_drag_document_->build_scene(), false);
    }
    state_->setText(placement_reference_drag_angular_
        ? tr("Úhel reference: %1°").arg(value, 0, 'f', 3)
        : tr("Odsazení reference: %1 mm").arg(value, 0, 'f', 3));
}

void AssemblyWorkspaceWindow::end_placement_reference_drag() {
    if (!placement_reference_drag_document_) return;
    const auto context=component_motion_context_;
    const auto occurrence=placement_reference_drag_occurrence_id_;
    end_component_motion_preview();
    const std::string document_id = placement_reference_drag_document_id_;
    auto result = std::move(*placement_reference_drag_document_);
    const bool changed = placement_reference_drag_changed_;
    const bool free_rotation=placement_reference_drag_free_rotation_;
    placement_reference_drag_document_.reset();
    placement_reference_drag_document_id_.clear();
    placement_reference_drag_occurrence_id_.clear();
    placement_reference_drag_index_ = 0;
    placement_reference_drag_changed_ = false;
    placement_reference_drag_angular_ = false;
    placement_reference_drag_free_rotation_=false;
    if (component_placement_dialog_) {
        // The drag owns a private candidate. Releasing updates the dialog's
        // draft; its followers settle only when OK commits the transaction.
        if(changed&&free_rotation) {
            component_placement_dialog_->set_pending_placement(result.find_occurrence(occurrence)->placement);
        }else if (changed) {
            component_placement_dialog_->set_placement_references(
                result.find_occurrence(occurrence)->placement_references);
        } else {
            component_placement_dialog_->set_pending_placement(
                component_placement_dialog_->pending_value().placement);
        }
        if(pending_component_placement_index_)
            component_placement_dialog_->set_active_reference_cell(
                pending_component_placement_index_,pending_component_placement_component_side_);
        return;
    }
    if (changed) {
        if (auto* assembly = workspace_.open_assembly(document_id)) {
            try {
                if(context&&!context->matches(assembly->session.document()))throw std::runtime_error("The document changed while component properties were open.");
                if(context)context->solve(result,occurrence);
                else assembly::ComponentPlacementContext(result).solve(result,occurrence);
                assembly->session.commit(std::move(result));
            }catch(const std::exception& error){state_->setText(tr(error.what()));}
        }
    }
    refresh_tabs();
    preserve_view_on_refresh_=true;
    refresh_scene();
}

void AssemblyWorkspaceWindow::update_sketch_dimension_drag(
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) {
    if (sketch_drag_dimension_id_.empty() ||
        (!sketch_drag_document_ && !assembly_sketch_drag_document_ && section_drag_sketches_.empty())) return;
    auto& sketches = !section_drag_sketches_.empty() ? section_drag_sketches_ : sketch_drag_document_
        ? sketch_drag_document_->sketches
        : assembly_sketch_drag_document_->sketches;
    const auto sketch = std::find_if(sketches.begin(), sketches.end(),
        [&](const auto& value) { return value.id == active_sketch_id_; });
    if (sketch == sketches.end()) return;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position || !sketch->set_dimension_placement(
            sketch_drag_dimension_id_, (*position)[0], (*position)[1])) return;
    sketch_drag_changed_ = true;
    show_sketch_drag_preview(*sketch);
    state_->setText(tr("Tažení kóty: umístění se uloží po puštění LMB."));
}

void AssemblyWorkspaceWindow::end_sketch_dimension_drag() {
    if (sketch_drag_dimension_id_.empty()) return;
    sketch_drag_dimension_id_.clear();
    const bool changed = sketch_drag_changed_;
    sketch_drag_changed_ = false;
    clear_sketch_drag_preview();
    if (changed) {
        if(!section_drag_sketches_.empty()) { const auto draft=section_drag_sketches_.front();mutate_active_sketch([&](auto& target){target=draft;}); }
        else if (auto* part = workspace_.open_part(workspace_.active_document_id());
            part != nullptr && sketch_drag_document_) {
            part->session.commit(std::move(*sketch_drag_document_),
                part->session.calculated_boundaries());
        } else if (auto* assembly =
                       workspace_.open_assembly(workspace_.active_document_id());
                   assembly != nullptr && assembly_sketch_drag_document_) {
            assembly->session.commit(std::move(*assembly_sketch_drag_document_));
        }
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
    }
    sketch_drag_document_.reset();
    assembly_sketch_drag_document_.reset();
    section_drag_sketches_.clear();
    // A simple click selects a dimension but also passes through this drag
    // gesture path.  Do not rebuild the scene on release when its placement
    // did not change: that rebuild used to discard the just-confirmed cyan
    // selection and return the dimension to its ordinary yellow colour.
}

} // namespace zima::app
