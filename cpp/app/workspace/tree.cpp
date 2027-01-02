#include "../fem_condition_labels.hpp"
#include "../mechanism_point_attachment.hpp"
#include "../boundary_surface_dialog.hpp"
#include "../surface_sewing_dialog.hpp"
#include "../surface_thicken_dialog.hpp"
#include "../surface_intersection_dialog.hpp"
#include "../surface_trim_dialog.hpp"
#include "workspace_internal.hpp"
#include <QTreeWidgetItemIterator>
#include "../sketch_geometry_roles.hpp"
#include <zima/workspace/fem_condition_operations.hpp>
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/sketcher/point_presentation.hpp>
#include <zima/document/sheet_profile.hpp>
#include <zima/document/sheet_from_body.hpp>
#include "../sketch_external_reference_selection.hpp"
#include "../symbol_labels.hpp"
#include <zima/workspace/symbol_operations.hpp>
#include "../sheet_state_dialog.hpp"
#include "../solid_state_dialog.hpp"
#include "../part_reference_index.hpp"
#include <zima/document/history_cursor_scope.hpp>
#include "../surface_wire_visibility.hpp"
#include <zima/sketcher/external_curve_center.hpp>
#include "../tree_visibility.hpp"
#include "../history_tree_widget.hpp"

namespace zima::app {
using namespace workspace_detail;


void AssemblyWorkspaceWindow::configure_sketch_box_selection(
    bool sketch_available) {
    const bool drawing_tool_active = sketch_point_active_ ||
        sketch_segment_active_ || sketch_rectangle_active_ ||
        sketch_polygon_active_ || sketch_trim_active_ ||
        sketch_text_active_ ||
        sketch_external_reference_active_ || sketch_circle_active_ ||
        sketch_offset_dialog_ || sketch_mirror_active_ || sketch_arc_active_ || sketch_ellipse_active_ ||
        sketch_elliptical_arc_active_ || sketch_bspline_active_ ||
        sketch_coincident_active_ || sketch_midpoint_active_ ||
        sketch_symmetric_active_ || sketch_concentric_active_ ||
        sketch_tangent_active_ || sketch_common_tangent_active_ ||
        sketch_segment_pair_active_ ||
        sketch_point_dimension_active_ || sketch_universal_dimension_active_ ||
        pending_sketch_dimension_.has_value() ||
        sketch_line_pair_dimension_active_ ||
        sketch_corner_fillet_active_;
    viewer_->set_sketch_box_selection(
        sketch_available && !drawing_tool_active,
        [this](std::vector<zima::viewer::ViewerCandidate> candidates,
               bool additive) {
            const QSignalBlocker tree_signals(tree_);
            if (!additive) {
                clear_selected_sketch_geometry();
                tree_->clearSelection();
            }
            for (const auto& candidate : candidates) {
                if (candidate.owner_id != active_sketch_id_) continue;
                std::optional<std::string> selected_id;
                if (candidate.kind ==
                        zima::viewer::CandidateKind::SketchExternalReference) {
                    if (const auto reference_id =
                            sketch_external_reference_selection_id_from_key(
                                candidate.semantic_key)) {
                        selected_id = std::string(zima::sketcher::external_center_source(*reference_id).value_or(*reference_id));
                    }
                } else {
                    const auto separator = candidate.semantic_key.find(':');
                    if (separator != std::string::npos) {
                        selected_id = candidate.semantic_key.substr(separator + 1);
                    }
                }
                if (!selected_id) continue;
                if (!additive ||
                    !selected_sketch_geometry_ids_.erase(*selected_id)) {
                    selected_sketch_geometry_ids_.insert(*selected_id);
                }
            }
            QTreeWidgetItemIterator iterator(tree_);
            while (*iterator != nullptr) {
                auto* item = *iterator;
                const auto role = item->data(0, Qt::UserRole + 3).toString();
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                if (role == QStringLiteral("sketch-geometry") ||
                    role == QStringLiteral("sketch-external-reference")) {
                    item->setSelected(
                        selected_sketch_geometry_ids_.contains(id));
                }
                ++iterator;
            }
            state_->setText(candidates.empty()
                ? tr("Výběrový obdélník neobsahuje žádnou geometrii skici.")
                : tr("Výběrovým obdélníkem bylo vybráno %1 objektů.")
                      .arg(selected_sketch_geometry_ids_.size()));
        });
}

void AssemblyWorkspaceWindow::populate_sketch_tree(
    const zima::sketcher::Sketch& source) {
    const auto& sketch = sketch_trim_active_ && sketch_trim_preview_ && source.id == active_sketch_id_
        ? *sketch_trim_preview_ : source.id == active_sketch_id_ && active_sketch()
            ? *active_sketch() : source;
    tree_->setHeaderLabels({tr("SKETCHER")});
    tree_->headerItem()->setIcon(0, resource_icon("sketch"));
    if(sketch.drawing_template) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        tree_->setHeaderLabels({QString::fromStdString(part->path.empty()?part->session.document().name:document::path_to_utf8(part->path.filename()))});
        tree_->headerItem()->setIcon(0,resource_icon(sketch.drawing_template->kind=="title_block"?"title-block":"drawing-format"));
        for(const auto& region:sketch.drawing_template->repeat_regions) {
            auto* item=new QTreeWidgetItem(tree_,{tr("Oblast kusovníku")});item->setIcon(0,resource_icon("bom-region"));
            item->setData(0,Qt::UserRole,QString::fromStdString(region.id));item->setData(0,Qt::UserRole+3,"template-repeat-region");
            item->setSelected(selected_template_region_==region.id);
        }
        for(const auto& image:sketch.drawing_template->images) {
            auto* item=new QTreeWidgetItem(tree_,{tr("Obrázek — %1").arg(QString::fromStdString(image.name))});item->setIcon(0,resource_icon("template-image"));
            item->setData(0,Qt::UserRole,QString::fromStdString(image.id));item->setData(0,Qt::UserRole+3,"template-image");
            item->setSelected(selected_template_image_==image.id);
        }
    }
    for(const auto& image:sketch.reference_images) {
        auto* item=new QTreeWidgetItem(tree_,{tr("Obrázek — %1").arg(QString::fromStdString(image.name))});item->setIcon(0,resource_icon("template-image"));
        item->setData(0,Qt::UserRole,QString::fromStdString(image.id));item->setData(0,Qt::UserRole+3,"template-image");
        item->setSelected(selected_template_image_==image.id);
    }
    for(const auto& symbol:sketch.symbols) {
        auto* item=new QTreeWidgetItem(tree_,{tr("Symbol")});item->setIcon(0,resource_icon("symbol"));
        item->setData(0,Qt::UserRole,QString::fromStdString(symbol.id));item->setData(0,Qt::UserRole+3,"sketch-symbol");
        item->setSelected(selected_symbol_==symbol.id);
    }
    auto* origin = new QTreeWidgetItem(tree_, {
        tr("Počátek kontejneru — %1").arg(QString::fromStdString(sketch.name))});
    origin->setIcon(0, resource_icon("origin-feature"));
    origin->setFlags(Qt::ItemIsEnabled);
    const std::array origin_children{
        std::pair{QObject::tr("Lokální počátek"), "point"},
        std::pair{QStringLiteral("X"), "axis"},
        std::pair{QStringLiteral("Y"), "axis"},
        std::pair{QStringLiteral("Z"), "axis"},
        std::pair{QStringLiteral("XY"), "plane"},
        std::pair{QStringLiteral("YZ"), "plane"},
        std::pair{QStringLiteral("XZ"), "plane"}};
    for (std::size_t index = 0; index < origin_children.size(); ++index) {
        const auto& [label, icon] = origin_children[index];
        auto* child = new QTreeWidgetItem(origin, {label});
        child->setIcon(0, resource_icon(icon));
        const QString semantic_key = index == 0
            ? QStringLiteral("external_point:sketch_origin")
            : index == 1 ? QStringLiteral("sketch_axis:x")
            : index == 2 ? QStringLiteral("sketch_axis:y") : QString{};
        if (!semantic_key.isEmpty()) {
            child->setData(0, Qt::UserRole, semantic_key);
            child->setData(0, Qt::UserRole + 3,
                QStringLiteral("sketch-origin-reference"));
            child->setData(0, Qt::UserRole + 4,
                QString::fromStdString(sketch.id));
        } else {
            child->setFlags(Qt::ItemIsEnabled);
        }
    }
    origin->setExpanded(true);

    if (!sketch.external_references.empty()) {
        auto* references = new QTreeWidgetItem(tree_, {tr("Reference")});
        references->setIcon(0, resource_icon("sketch-reference"));
        references->setFlags(Qt::ItemIsEnabled);
        const auto source_display_name = [this](
                const zima::sketcher::SketchExternalReference& reference) {
            QString document_name;
            QString owner_name;
            if (const auto* part = workspace_.open_part(
                    reference.source_document_id)) {
                document_name = QString::fromStdString(
                    part->session.document().name);
                if (const auto* container = part->session.document().find_container(
                        reference.source_owner_id)) {
                    owner_name = QString::fromStdString(container->name);
                } else if (const auto* construction =
                               part->session.document().find_construction(
                                   reference.source_owner_id)) {
                    owner_name = QString::fromStdString(construction->name);
                }
            } else if (const auto* assembly = workspace_.open_assembly(
                           reference.source_document_id)) {
                document_name = QString::fromStdString(
                    assembly->session.document().name);
                if (const auto* construction =
                        assembly->session.document().find_construction(
                            reference.source_owner_id)) {
                    owner_name = QString::fromStdString(construction->name);
                }
            }
            if (document_name.isEmpty()) {
                return QString::fromStdString(reference.source_owner_id);
            }
            return owner_name.isEmpty() || owner_name == document_name
                ? document_name
                : tr("%1 — %2").arg(document_name, owner_name);
        };
        for (const auto& reference : sketch.external_references) {
            const QString kind = reference.curve_intersection?tr("intersection point"):reference.intersection
                ? sketcher::is_external_point_kind(reference.kind)?tr("bod průsečnice"):tr("průsečnice")
                : reference.kind ==
                    zima::sketcher::ExternalReferenceKind::Face ? tr("plocha")
                : reference.kind == zima::sketcher::ExternalReferenceKind::Edge
                    ? tr("hrana")
                : reference.kind == zima::sketcher::ExternalReferenceKind::Axis
                    ? tr("osa") : tr("bod");
            auto* item = new QTreeWidgetItem(references, {
                source_display_name(reference) +
                QStringLiteral(" · ") + kind +
                (reference.broken ? tr(" — přerušená") : QString{})});
            item->setIcon(0, resource_icon("sketch-reference"));
            item->setData(0, Qt::UserRole, QString::fromStdString(reference.id));
            item->setData(0, Qt::UserRole + 3, "sketch-external-reference");
            item->setData(0, Qt::UserRole + 4, QString::fromStdString(sketch.id));
            item->setSelected(reference.id == selected_sketch_external_reference_id_);
        }
        references->setExpanded(true);
    }

    auto* geometry = new QTreeWidgetItem(tree_, {tr("Geometrie")});
    geometry->setIcon(0, resource_icon("sketch"));
    geometry->setFlags(Qt::ItemIsEnabled);
    auto* constraints = new QTreeWidgetItem(tree_, {tr("Vazby")});
    constraints->setIcon(0, resource_tree_icon("sketch-constraints"));
    constraints->setFlags(Qt::ItemIsEnabled);
    auto* dimensions = new QTreeWidgetItem(tree_, {tr("Kóty")});
    dimensions->setIcon(0, resource_tree_icon("sketch-dimensions"));
    dimensions->setFlags(Qt::ItemIsEnabled);
    const auto geometry_item = [&](const std::string& id, const QString& label,
                                   const QString& icon) {
        auto* item = new QTreeWidgetItem(geometry, {label});
        item->setIcon(0, resource_icon(icon));
        item->setData(0, Qt::UserRole, QString::fromStdString(id));
        item->setData(0, Qt::UserRole + 3, "sketch-geometry");
        item->setData(0, Qt::UserRole + 4, QString::fromStdString(sketch.id));
        return item;
    };
    const auto indexed_geometry_label = [&](const QString& kind, int index,
                                            bool construction,bool centerline=false) {
        const auto indexed = kind + QStringLiteral("%1").arg(
            index, 3, 10, QLatin1Char('0'));
        return construction
            ? sketch_geometry_role_label(centerline?SketchGeometryRole::Centerline:SketchGeometryRole::Construction)+QStringLiteral(" · ")+indexed
            : indexed;
    };
    int point_index = 0;
    std::unordered_map<std::string, QString> point_labels;
    const auto hidden_poles=sketcher::hidden_derived_control_points(sketch);
    for (const auto& point : sketch.points) {
        if(hidden_poles.contains(point.id))continue;
        const QString label = indexed_geometry_label(
            tr("Bod"), ++point_index, point.construction,point.centerline);
        point_labels.emplace(point.id, label);
        auto* item = geometry_item(point.id, label, "point");
        item->setSelected(point.id == selected_sketch_point_id_);
    }
    int segment_index = 0;
    for (const auto& segment : sketch.segments) {
        const int index = ++segment_index;
        const QString segment_label = segment.centerline
            ? sketch_geometry_role_label(SketchGeometryRole::Centerline)+QStringLiteral("%1").arg(
                index, 3, 10, QLatin1Char('0'))
            : indexed_geometry_label(tr("Úsečka"), index,
                segment.construction);
        auto* item = geometry_item(segment.id,
            segment_label,
            "sketch");
        item->setSelected(segment.id == selected_sketch_segment_id_);
        const auto append_endpoint = [&](const std::string& point_id,
                                         const QString& role) {
            const auto label = point_labels.find(point_id);
            auto* endpoint = new QTreeWidgetItem(item, {
                tr("%1 — %2").arg(role,
                    label == point_labels.end()
                        ? tr("Chybějící bod") : label->second)});
            endpoint->setIcon(0, resource_icon("point"));
            endpoint->setData(
                0, Qt::UserRole, QString::fromStdString(point_id));
            endpoint->setData(0, Qt::UserRole + 3, "sketch-geometry");
            endpoint->setData(
                0, Qt::UserRole + 4, QString::fromStdString(sketch.id));
        };
        append_endpoint(segment.first_point_id, tr("Počáteční bod"));
        append_endpoint(segment.second_point_id, tr("Koncový bod"));
    }
    int circle_index = 0;
    for (const auto& circle : sketch.circles) {
        auto* item = geometry_item(circle.id,
            indexed_geometry_label(tr("Kružnice"), ++circle_index,
                circle.construction,circle.centerline), "sketch");
        item->setSelected(circle.id == selected_sketch_circle_id_);
    }
    int arc_index = 0;
    for (const auto& arc : sketch.arcs) geometry_item(arc.id,
        indexed_geometry_label(tr("Oblouk"), ++arc_index, arc.construction,arc.centerline), "sketch")
            ->setSelected(arc.id == selected_sketch_arc_id_);
    int ellipse_index = 0;
    for (const auto& ellipse : sketch.ellipses) geometry_item(ellipse.id,
        indexed_geometry_label(tr("Elipsa"), ++ellipse_index,
            ellipse.construction,ellipse.centerline), "sketch")
            ->setSelected(ellipse.id == selected_sketch_ellipse_id_);
    int elliptical_arc_index = 0;
    for (const auto& arc : sketch.elliptical_arcs) geometry_item(arc.id,
        indexed_geometry_label(tr("Eliptický oblouk"),
            ++elliptical_arc_index, arc.construction,arc.centerline), "sketch")
            ->setSelected(arc.id == selected_sketch_elliptical_arc_id_);
    int spline_index = 0;
    for (const auto& spline : sketch.bsplines) geometry_item(spline.id,
        indexed_geometry_label(sketch.find_offset(spline.id) ? (sketch.find_offset(spline.id)->broken?tr("Offset — neplatný"):tr("Offset")) : spline.interpolating
                ? tr("Interpolační spline") : tr("B-spline"), ++spline_index,
            spline.construction,spline.centerline), "sketch")
            ->setSelected(spline.id == selected_sketch_bspline_id_);
    int text_index = 0;
    for (const auto& text : sketch.texts) geometry_item(text.id,
        tr("Text%1").arg(++text_index, 3, 10, QLatin1Char('0')), "sketch")
            ->setSelected(text.id == selected_sketch_text_id_);
    int constraint_index = 0;
    for (const auto& constraint : sketch.constraints) {
        auto* item = new QTreeWidgetItem(constraints, {
            sketch_constraint_label(sketch.id==active_sketch_id_?sketch_view_constraint_kind(constraint.kind):constraint.kind) +
            QStringLiteral("%1").arg(++constraint_index, 3, 10, QLatin1Char('0'))});
        item->setIcon(0, sketch_constraint_tree_icon(sketch.id==active_sketch_id_?sketch_view_constraint_kind(constraint.kind):constraint.kind));
        item->setData(0, Qt::UserRole, QString::fromStdString(constraint.id));
        item->setData(0, Qt::UserRole + 3, "part-sketch-constraint");
        item->setData(0, Qt::UserRole + 4, QString::fromStdString(sketch.id));
    }
    int dimension_index = 0;
    for (const auto& dimension : sketch.dimensions) {
        auto* item = new QTreeWidgetItem(dimensions, {
            sketch_dimension_label(dimension,sketch.plane) + QStringLiteral(" · %1")
                .arg(++dimension_index, 3, 10, QLatin1Char('0'))});
        item->setIcon(0, resource_tree_icon("sketch-dimensions"));
        item->setData(0, Qt::UserRole, QString::fromStdString(dimension.id));
        item->setData(0, Qt::UserRole + 3, "part-sketch-dimension");
        item->setData(0, Qt::UserRole + 4, QString::fromStdString(sketch.id));
    }
    for (const auto& corner : sketch.corner_radii) {
        if (corner.suppressed || corner.radius <= 1.0e-9 || !corner.dimension_visible) continue;
        sketcher::SketchDimension display;
        display.kind = sketcher::DimensionKind::Radius;
        display.value = corner.radius;
        auto* item = new QTreeWidgetItem(dimensions, {
            sketch_dimension_label(display,sketch.plane) + QStringLiteral(" · %1")
                .arg(++dimension_index, 3, 10, QLatin1Char('0'))});
        item->setIcon(0, resource_tree_icon("sketch-dimensions"));
        item->setData(0, Qt::UserRole, QString::fromStdString(corner.id));
        item->setData(0, Qt::UserRole + 3, "part-sketch-dimension");
        item->setData(0, Qt::UserRole + 4, QString::fromStdString(sketch.id));
    }
    geometry->setExpanded(true);
    constraints->setExpanded(true);
    dimensions->setExpanded(true);
}

bool AssemblyWorkspaceWindow::part_history_insertion_allowed() const {
    // A hidden parent dialog still owns the transaction during Point/Sketch
    // editing. Do not restore history insertion until that whole command ends.
    return !active_fem_body() && !active_render_body() && !active_cam_body() && !properties_dialog_ && !tree_edit_dialog_ && !pending_profile_feature_ &&
        active_sketch_id_.empty();
}

void AssemblyWorkspaceWindow::track_tree_edit(QDialog* dialog) {
    bind_local_origin_selection(dialog);
    // Keep the outer transaction while its Point/Sketch sub-editor is open.
    if (tree_edit_dialog_ || !dialog) return;
    tree_edit_dialog_ = dialog;
    tree_edit_document_id_ = workspace_.active_document_id();
    connect(dialog, &QDialog::finished, this, [this, dialog] {
        if (tree_edit_dialog_ != dialog) return;
        tree_edit_dialog_.clear();
        tree_edit_document_id_.clear();
        tree_edit_sketch_container_.reset();
        // The command's normal cleanup restores the committed Tree and View.
    });
    QTimer::singleShot(0, this, [this] {
        if (!tree_edit_dialog_) return;
        // Project only the Tree. A full scene refresh here would erase the
        // reference picker installed by the command after opening Properties.
        const QSignalBlocker blocked(tree_);
        QTreeWidgetItemIterator rows(tree_);
        while (*rows) {
            auto* row = *rows++;
            if (row->data(0, Qt::UserRole + 3).toString() == "document-origin" &&
                row->data(0, Qt::UserRole).toString().toStdString() == tree_edit_document_id_ + ":origin" &&
                row->data(0, Qt::UserRole + 1).toString().toStdString() == workspace_.active_occurrence_path()) {
                const bool assembly = workspace_.open_assembly(tree_edit_document_id_) != nullptr;
                add_pending_tree_item(row->parent(), tree_edit_document_id_,
                    zima::assembly::InstancePath::decode(workspace_.active_occurrence_path()), assembly);
                if (!assembly) {
                    // Editing another body's row must also retire the active
                    // body's marker, even when the command needed no rebuild.
                    // Insertion markers belong to this Part or its Bodies.
                    // Scanning every passive component on Sketch return can
                    // otherwise cost more than restoring the whole model Tree.
                    const auto retire=[](QTreeWidgetItem* parent) {
                        for(int i=parent->childCount()-1;i>=0;--i) {
                            const auto role=parent->child(i)->data(0,Qt::UserRole+3).toString();
                            if(role=="part-insert-here" || role=="part-body-insert-here")
                                delete parent->takeChild(i);
                        }
                    };
                    auto* part=row->parent();
                    retire(part);
                    for(int i=0;i<part->childCount();++i)
                        if(part->child(i)->data(0,Qt::UserRole+3)=="part-body")retire(part->child(i));
                }
                return;
            }
        }
    });
}

void AssemblyWorkspaceWindow::add_pending_tree_item(QTreeWidgetItem* parent,
    const std::string& document_id,
    const zima::assembly::InstancePath& instance_path, bool assembly) {
    if (document_id != workspace_.active_document_id() ||
        instance_path.encoded() != workspace_.active_occurrence_path()) return;
    std::optional<zima::document::HistoryContainer> feature;
    std::optional<zima::document::ConstructionObject> construction;
    std::optional<zima::sketcher::Sketch> pending_sketch;
    if (tree_edit_dialog_ && tree_edit_document_id_ == document_id) {
        if (auto* dialog = dynamic_cast<PrimitivePropertiesDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending_value();
        else if (auto* dialog = dynamic_cast<SweepPlacementDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending;
        else if (auto* dialog = dynamic_cast<ShaftThreadDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending();
        else if (auto* dialog = dynamic_cast<BoundarySurfaceDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending;
        else if (auto* dialog = dynamic_cast<SurfaceThickenDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending;
        else if (auto* dialog = dynamic_cast<SurfaceSewingDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending;
        else if (auto* dialog = dynamic_cast<SurfaceTrimDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending;
        else if (auto* dialog = dynamic_cast<SurfaceIntersectionDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending;
        else if (auto* dialog = dynamic_cast<SheetStateDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending_value();
        else if (auto* dialog = dynamic_cast<SolidStateDialog*>(tree_edit_dialog_.data()))
            feature = dialog->pending_container();
        else if (auto* dialog = dynamic_cast<SketchPropertiesDialog*>(tree_edit_dialog_.data())) {
            auto value = dialog->pending_value();
            pending_sketch = std::move(value.first);
            feature = tree_edit_sketch_container_;
            if (feature) { feature->name = pending_sketch->name; feature->placement = value.second; }
        }
        else if (auto* dialog = dynamic_cast<ConstructionPropertiesDialog*>(tree_edit_dialog_.data())) {
            if (dialog->sweep_mode()) feature = dialog->pending_sweep_value();
            else {
                construction = dialog->pending_value();
                if (dialog->is_sweep()) construction->parent_construction_id.clear();
            }
        }
    } else if (pending_profile_feature_) {
        feature = *pending_profile_feature_;
    }
    if (!feature && !construction && !pending_sketch) return;
    auto* path = feature && feature->feature_kind == zima::document::FeatureKind::Sweep3D
        ? &feature->sweep3d.path : construction ? &*construction : nullptr;
    // A nested Point is still pending in its own dialog until its OK.
    if (path && construction_parameter_preview_ &&
        construction_parameter_preview_->parent_construction_id == path->id) {
        const auto& point = *construction_parameter_preview_;
        const auto found = std::ranges::find(path->curve_points, point.id,
            &zima::document::ConstructionObject::id);
        if (found == path->curve_points.end()) path->curve_points.push_back(point);
        else *found = point;
    }
    const auto& id = feature ? feature->id : construction ? construction->id : pending_sketch->id;
    const auto& name = feature ? feature->name : construction ? construction->name : pending_sketch->name;
    // A full rebuild groups draft rows into bodies after this projection.
    // The deferred dialog update sees that grouped tree and must update the
    // same body row, rather than append a second draft at document level.
    if (!assembly) if (const auto* part = workspace_.open_part(document_id)) {
        const auto& graph = part->session.document().body_history;
        const auto* owner = graph.owner(id);
        const auto& body_id = owner ? owner->scope.id : sketch_properties_body_id_.empty()
            ? graph.active_body_id() : sketch_properties_body_id_;
        for (int index = 0; index < parent->childCount(); ++index) {
            auto* body = parent->child(index);
            if (body->data(0, Qt::UserRole + 3).toString() == "part-body" &&
                body->data(0, Qt::UserRole).toString().toStdString() == body_id) {
                parent = body;
                break;
            }
        }
    }
    QTreeWidgetItem* row = nullptr;
    int insertion = parent->childCount();
    for (int i = parent->childCount() - 1; i >= 0; --i) {
        auto* child = parent->child(i);
        const auto role = child->data(0, Qt::UserRole + 3).toString();
        if (role == "part-insert-here" || role == "assembly-insert-here") {
            insertion = i;
            delete parent->takeChild(i);
        } else if (child->data(0, Qt::UserRole).toString().toStdString() == id) {
            row = child;
        }
    }
    if (!row) {
        row = new QTreeWidgetItem;
        parent->insertChild(std::min(insertion, parent->childCount()), row);
    } else {
        qDeleteAll(row->takeChildren());
    }
    row->setText(0, QString::fromStdString(name));
    row->setData(0, Qt::UserRole, QString::fromStdString(id));
    row->setData(0, Qt::UserRole + 1, QString::fromStdString(instance_path.encoded()));
    row->setData(0, Qt::UserRole + 3, feature
        ? (assembly ? (feature->feature_kind == zima::document::FeatureKind::Sketch ? "assembly-sketch-container" : "assembly-cut") : "part-container")
        : construction ? (assembly ? "assembly-construction" : "part-construction")
        : (assembly ? "assembly-sketch" : "part-sketch"));
    row->setData(0, Qt::UserRole + 12, true);
    const bool assembly_input_edit=assembly && assembly_cut_rollback_ &&
        assembly_cut_rollback_->assembly_document_id==document_id && assembly_cut_rollback_->cut_id==id &&
        instance_path.encoded()==workspace_.active_occurrence_path();
    row->setBackground(0, QBrush(QColor(assembly_input_edit?"#00C8F0":"#4DD811")));
    row->setForeground(0, QBrush(QColor("#102027")));
    auto font = row->font(0);
    font.setBold(true);
    font.setItalic(false);
    font.setStrikeOut(false);
    row->setFont(0, font);
    if (feature) {
        row->setIcon(0, resource_tree_icon(feature_icon_name(*feature),feature->is_surface_result()));
        const zima::sketcher::Sketch* sketch = nullptr;
        const zima::kernel::ViewerReferenceGeometry* calculated_references=nullptr;
        const auto find_sketch = [&](const auto& document) {
            const auto found = std::ranges::find(document.sketches, id,
                &zima::sketcher::Sketch::owner_container_id);
            if (found != document.sketches.end()) sketch = &*found;
        };
        if (const auto* part = workspace_.open_part(document_id)) {
            find_sketch(part->session.document());
            if(!part->session.calculated_boundaries().empty())
                calculated_references=&part->session.calculated_boundaries().back().mesh.original_references;
        }
        else if (const auto* source = workspace_.open_assembly(document_id)) find_sketch(source->session.document());
        if (pending_sketch) sketch = &*pending_sketch;
        add_history_container_tree_children(row, *feature, instance_path, sketch, assembly,calculated_references);
    } else if (construction) {
        row->setIcon(0, resource_icon(construction->kind == zima::document::ConstructionKind::Curve3D
            ? "sketch-3d" : construction->kind == zima::document::ConstructionKind::Point
                ? "point" : construction->kind == zima::document::ConstructionKind::Axis ? "axis" : "plane"));
        add_construction_tree_children(row, *construction, instance_path);
    } else {
        row->setIcon(0, resource_icon("sketch"));
    }
}

// Wrap the already ordered rows. Their identities, occurrence paths and
// command data stay on the original items, including while editing a member.
static void display_feature_groups(QTreeWidgetItem* parent,const std::vector<document::FeatureGroup>& groups,
                                   const std::string& owner,const std::string& path,bool in_part) {
    if(groups.empty())return;
    std::map<std::string,QTreeWidgetItem*> rows;
    const auto index=[&](auto&& self,QTreeWidgetItem* branch)->void{
        for(int i=0;i<branch->childCount();++i){
            auto* row=branch->child(i);
            const auto role=row->data(0,Qt::UserRole+3).toString();
            if(role=="part-insert-here"||role=="part-body-insert-here"||role=="assembly-insert-here")continue;
            rows.emplace(row->data(0,Qt::UserRole).toString().toStdString(),row);
            if(in_part&&role=="part-body")self(self,row);
        }
    };
    index(index,parent);
    for(const auto& group:groups){
        const auto start=rows.find(group.members.front());
        if(start==rows.end())continue;
        auto* branch=start->second->parent();
        const int first=branch->indexOfChild(start->second);
        if(first<0||first+int(group.members.size())>branch->childCount())continue;
        bool contiguous=true;
        for(int i=0;i<int(group.members.size());++i)
            if(branch->child(first+i)->data(0,Qt::UserRole).toString().toStdString()!=group.members[i])contiguous=false;
        if(!contiguous)continue; // e.g. a transient rollback cursor inside the group
        auto* folder=new QTreeWidgetItem(QStringList{QObject::tr("Skupina %1").arg(group.number,2,10,QChar('0'))});
        folder->setData(0,Qt::UserRole,QString::fromStdString(group.id));
        folder->setData(0,Qt::UserRole+1,QString::fromStdString(path));
        folder->setData(0,Qt::UserRole+2,QString::fromStdString(owner));
        folder->setData(0,Qt::UserRole+3,"feature-group");
        folder->setIcon(0,resource_tree_icon("web-folder"));
        branch->insertChild(first,folder);
        for(std::size_t i=0;i<group.members.size();++i){
            auto* member=branch->child(first+1);
            const bool expanded=member->isExpanded();
            folder->addChild(branch->takeChild(first+1));
            member->setExpanded(expanded);
        }
        folder->setExpanded(true);
    }
}

void AssemblyWorkspaceWindow::add_part_tree_children(
    QTreeWidgetItem* parent,
    const zima::document::PartDocument& document) {
    // A brand-new Extrusion/Revolution and its Sketch stay in the pending
    // Properties transaction. Project the draft into the Tree exactly once.
    // Existing containers being edited remain visible at the rollback boundary.
    const std::string pending_creation_id =
        pending_profile_feature_ && !pending_profile_transform_original_
        ? pending_profile_feature_->id : std::string{};
    const auto construction_path = workspace_.active_occurrence_path().empty()
        ? zima::assembly::InstancePath{}
        : zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
    const auto deferred=document::history_cursor_deferred_objects(document);
    const auto prefix=document::history_cursor_reference_document(document);
    const auto& reference_document=prefix?*prefix:document;
    auto references=part_reference_index(reference_document);
    std::map<std::string,zima::workspace::HistoryReferenceStatus> history_reference_status;
    if (const auto* part=workspace_.open_part(document.document_id)) {
        const auto& boundaries=part->session.calculated_boundaries();
        if (!boundaries.empty()) references.add_geometry(boundaries.back().mesh.original_references);
        history_reference_status=zima::workspace::cached_history_placement_reference_status(reference_document,boundaries);
    }
    add_origin_tree_item(parent, document.document_id, false, construction_path);
    for (std::size_t index = 0; index < document.history.size(); ++index) {
        const auto& container = document.history[index];
        if (!pending_creation_id.empty() &&
            container.id == pending_creation_id) continue;
        auto* item = new QTreeWidgetItem(parent,
            {QString::fromStdString(container.name) +
             (container.suppressed ? tr(" [potlačeno]") : QString{})});
        item->setData(0, Qt::UserRole, QString::fromStdString(container.id));
        item->setData(0, Qt::UserRole + 1,
            QString::fromStdString(construction_path.encoded()));
        item->setData(0, Qt::UserRole + 3, "part-container");
        item->setIcon(0, resource_tree_icon(container.feature_kind==zima::document::FeatureKind::Thread &&
            !container.thread.enabled ? QStringLiteral("hole") : feature_icon_name(container),container.is_surface_result()));
        const auto owned_sketch = std::find_if(document.sketches.begin(),
            document.sketches.end(), [&](const auto& sketch) {
                return sketch.owner_container_id == container.id;
            });
        const auto* part=workspace_.open_part(document.document_id);
        const auto* calculated_references=part&&!part->session.calculated_boundaries().empty()
            ? &part->session.calculated_boundaries().back().mesh.original_references : nullptr;
        add_history_container_tree_children(item, container, construction_path,
            owned_sketch == document.sketches.end() ? nullptr : &*owned_sketch,false,calculated_references);
        // Edge treatments inspect their current bounded wires. Placement checks
        // use the cached identity-only history status above, so they retain the
        // correct input boundary without copying a rollback mesh or calculating.
        const bool needs_input_geometry =
            container.feature_kind == zima::document::FeatureKind::Fillet ||
            container.feature_kind == zima::document::FeatureKind::Chamfer;
        const auto boundary=part && needs_input_geometry && !deferred.contains(container.id)
            ? part->session.rollback_boundary(container.id) : std::nullopt;
        const auto history_status=history_reference_status.find(container.id);
        const auto issue=deferred.contains(container.id)?std::string{}:feature_reference_issue(container,reference_document,references,
            boundary && boundary->input_body ? &boundary->input_body->mesh : nullptr,
            history_status==history_reference_status.end()?nullptr:&history_status->second);
        tree_reference_state_.apply(item,document.document_id,container.id,issue);
        for (int child=0;child<item->childCount();++child) {
            auto* row=item->child(child);
            if (row->data(0,Qt::UserRole+3).toString()=="part-container-entity" || row->data(0,Qt::UserRole+3)=="feature-operation")
                tree_reference_state_.apply(row,document.document_id,container.id,issue);
        }
        if (!deferred.contains(container.id) && part && !part->session.calculated_boundaries().empty()) {
            const auto& errors = part->session.calculated_boundaries().back().calculation_errors;
            if (const auto failure = errors.find(container.id); failure != errors.end()) {
                item->setText(0, item->text(0) + tr(" [nevypočítáno]"));
                item->setToolTip(0, tr(failure->second.c_str()));
                item->setData(0,reference_issue_role,item->toolTip(0));
                item->setForeground(0, QBrush(QColor(210, 75, 65)));
            }
        }
        if (container.suppressed) {
            item->setForeground(0, QBrush(QColor(125, 125, 125)));
            auto font = item->font(0);
            font.setItalic(true);
            font.setStrikeOut(true);
            item->setFont(0, font);
        }
        // Double-click inspection is a transient edit entry for a retained,
        // self-contained feature. Its stored frame remains authoritative even
        // after the placement source was deleted, so do not keep painting the
        // actively inspected row red. No authored state is changed here: if
        // inspection ends without an edit, the ordinary missing-reference
        // presentation returns on the next scene refresh.
        if (!container.suppressed &&
                construction_dimension_object_id_ == container.id &&
                document.removed_reference_states.contains(container.id))
            item->setForeground(0, QBrush{});
        if (part_rollback_ &&
            part_rollback_->part_document_id == document.document_id) {
            if (index == part_rollback_->history_limit) {
                item->setBackground(0, QBrush(QColor("#4DD811"))); item->setForeground(0, QBrush(QColor("#102027")));
                QFont font = item->font(0);
                font.setBold(true);
                item->setFont(0, font);
            } else if (index > part_rollback_->history_limit) {
                item->setForeground(0, QBrush(QColor(125, 125, 125)));
            }
        }
    }
    for (const auto& sketch : document.sketches) {
        if (!sketch.owner_container_id.empty()) continue;
        auto* item = new QTreeWidgetItem(
            parent, {QString::fromStdString(sketch.name) +
                (sketch.suppressed ? tr(" [potlačeno]") : QString{})});
        item->setData(0, Qt::UserRole, QString::fromStdString(sketch.id));
        item->setData(0, Qt::UserRole + 1,
            QString::fromStdString(construction_path.encoded()));
        item->setData(0, Qt::UserRole + 3, "part-sketch");
        tree_reference_state_.apply(item,document.document_id,sketch.id,
            deferred.contains(sketch.id)?std::string{}:sketch_reference_issue(sketch,reference_document));
        item->setSelected(sketch.id == selected_sketch_id_);
        if (sketch.suppressed) {
            auto font = item->font(0);
            font.setItalic(true);
            font.setStrikeOut(true);
            item->setFont(0, font);
            item->setForeground(0, QBrush(QColor(128, 128, 128)));
        }
        for (const auto& constraint : sketch.constraints) {
            auto* child = new QTreeWidgetItem(
                item, {sketch_constraint_label(sketch.id==active_sketch_id_?sketch_view_constraint_kind(constraint.kind):constraint.kind)});
            child->setIcon(0, sketch_constraint_tree_icon(sketch.id==active_sketch_id_?sketch_view_constraint_kind(constraint.kind):constraint.kind));
            child->setData(0, Qt::UserRole,
                QString::fromStdString(constraint.id));
            child->setData(0, Qt::UserRole + 3, "part-sketch-constraint");
            child->setData(0, Qt::UserRole + 4,
                QString::fromStdString(sketch.id));
        }
        for (const auto& dimension : sketch.dimensions) {
            auto* child = new QTreeWidgetItem(
                item, {sketch_dimension_label(dimension,sketch.plane)});
            child->setData(
                0, Qt::UserRole, QString::fromStdString(dimension.id));
            child->setData(0, Qt::UserRole + 3, "part-sketch-dimension");
            child->setData(
                0, Qt::UserRole + 4, QString::fromStdString(sketch.id));
        }
        item->setExpanded(true);
    }
    for (const auto& object : document.constructions) {
        auto* item = new QTreeWidgetItem(
            parent, {QString::fromStdString(object.name) +
                (object.suppressed ? tr(" [potlačeno]") : QString{})});
        item->setData(0, Qt::UserRole, QString::fromStdString(object.id));
        item->setData(0, Qt::UserRole + 1,
            QString::fromStdString(construction_path.encoded()));
        item->setData(0, Qt::UserRole + 3, "part-construction");
        if (object.suppressed) {
            auto font = item->font(0);
            font.setItalic(true);
            font.setStrikeOut(true);
            item->setFont(0, font);
            item->setForeground(0, QBrush(QColor(128, 128, 128)));
        }
        item->setIcon(0, resource_icon(
            object.kind == zima::document::ConstructionKind::Point ? "point"
                : object.kind == zima::document::ConstructionKind::Curve3D
                    ? "sketch-3d"
                : object.kind == zima::document::ConstructionKind::Axis
                    ? "axis" : "plane"));
        add_construction_tree_children(item, object, construction_path);
        tree_reference_state_.apply(item,document.document_id,object.id,
            deferred.contains(object.id)?std::string{}:construction_reference_issue(object,references));
        for (int i=0;i<item->childCount();++i) {
            auto* row=item->child(i);
            if (!deferred.contains(object.id) && row->data(0,Qt::UserRole+3).toString()=="curve3d-point") {
                if (const auto* point=document.find_construction(row->data(0,Qt::UserRole).toString().toStdString()))
                    tree_reference_state_.apply(row,document.document_id,point->id,construction_reference_issue(*point,references));
            }
        }
    }
    for (int i = 0; i < parent->childCount(); ++i) {
        auto* row = parent->child(i);
        const auto object_id = row->data(0, Qt::UserRole).toString().toStdString();
        if(deferred.contains(object_id)) {
            const auto shade=[](auto&& self,QTreeWidgetItem* item)->void {
                item->setForeground(0,QBrush(QColor(125,125,125)));
                for(int child=0;child<item->childCount();++child)self(self,item->child(child));
            };
            shade(shade,row);
            continue;
        }
        const bool actively_inspecting_retained_container =
            construction_dimension_object_id_ == object_id;
        if (!actively_inspecting_retained_container &&
            document.removed_reference_states.contains(object_id)) {
            row->setForeground(0, QBrush(QColor(210, 75, 65)));
            row->setToolTip(0, tr("A source reference was deleted. Select replacement references in Properties."));
        }
    }
    if (!document.history_order.empty()) {
        std::map<std::string, QTreeWidgetItem*> items_by_id;
        for (int index = parent->childCount() - 1; index >= 1; --index) {
            auto* child = parent->child(index);
            const auto role = child->data(0, Qt::UserRole + 3).toString();
            if (role != QStringLiteral("part-container") &&
                role != QStringLiteral("part-sketch") &&
                role != QStringLiteral("part-construction")) continue;
            child = parent->takeChild(index);
            items_by_id.emplace(
                child->data(0, Qt::UserRole).toString().toStdString(), child);
        }
        int insertion = 1;
        for (const auto& entry : document.history_order) {
            const auto found = items_by_id.find(entry.id);
            if (found == items_by_id.end()) continue;
            parent->insertChild(insertion++, found->second);
            items_by_id.erase(found);
        }
        for (const auto& [id, item] : items_by_id) {
            static_cast<void>(id);
            parent->insertChild(insertion++, item);
        }
    }
    std::size_t displayed_cursor = document.effective_history_cursor();
    if (!pending_creation_id.empty() && !document.history_order.empty()) {
        const auto pending = std::find_if(document.history_order.begin(),
            document.history_order.end(), [&](const auto& entry) {
                return entry.kind == zima::document::PartHistoryKind::Feature &&
                    entry.id == pending_creation_id;
            });
        if (pending != document.history_order.end() &&
            static_cast<std::size_t>(std::distance(
                document.history_order.begin(), pending)) < displayed_cursor) {
            --displayed_cursor;
        }
    }
    if (part_rollback_ &&
        part_rollback_->part_document_id == document.document_id &&
        part_rollback_->history_limit < document.history.size()) {
        const auto& edited_id =
            document.history[part_rollback_->history_limit].id;
        const auto edited = std::find_if(document.history_order.begin(),
            document.history_order.end(), [&](const auto& entry) {
                return entry.kind == zima::document::PartHistoryKind::Feature &&
                    entry.id == edited_id;
            });
        if (edited != document.history_order.end()) {
            displayed_cursor = static_cast<std::size_t>(
                std::distance(document.history_order.begin(), edited));
        }
    }
    const int cursor_position = 1 + static_cast<int>(displayed_cursor);
    if (document.body_history.bodies().empty()) {
        auto* body = new QTreeWidgetItem({tr("Těleso")});
        body->setIcon(0, resource_icon("result-body"));
        body->setData(0, Qt::UserRole, QString::fromStdString(document.document_id));
        body->setData(0, Qt::UserRole + 3, "part-result-body");
        parent->insertChild(std::min(cursor_position, parent->childCount()), body);
        if (part_history_insertion_allowed()) {
            auto* insert_here = new QTreeWidgetItem({tr("← Vložit zde")});
            insert_here->setData(0, Qt::UserRole + 3, "part-insert-here");
            auto font = insert_here->font(0);
            font.setBold(true);
            insert_here->setFont(0, font);
            insert_here->setForeground(0, QBrush(QColor("#00D1FF")));
            parent->insertChild(std::min(cursor_position + 1, parent->childCount()), insert_here);
        }
    }
    add_pending_tree_item(parent, document.document_id, construction_path, false);
    std::map<std::string,QTreeWidgetItem*> flexibility_owners;
    if (!document.body_history.bodies().empty()) {
        std::map<std::string,QTreeWidgetItem*> entries;
        QTreeWidgetItem* pending_entry = nullptr;
        for (int index = parent->childCount() - 1; index >= 0; --index) {
            auto* row = parent->child(index);
            const auto id = row->data(0, Qt::UserRole).toString().toStdString();
            if (document.body_history.owner(id)) entries.emplace(id, parent->takeChild(index));
            else if (row->data(0, Qt::UserRole + 12).toBool()) pending_entry = parent->takeChild(index);
        }
        const auto& graph = document.body_history;
        const auto make_cursor = [](QTreeWidgetItem* owner, const char* kind, const std::string& id) {
            auto* row = new QTreeWidgetItem(owner, {QObject::tr("← Vložit zde")});
            row->setData(0, Qt::UserRole, QString::fromStdString(id));
            row->setData(0, Qt::UserRole + 3, kind);
            row->setForeground(0, QBrush(QColor("#00D1FF"))); return row;
        };
        auto active_position = std::ranges::find(graph.order(),body_dialog_step_id_);
        if(active_position==graph.order().end())
            active_position=std::ranges::find(graph.order(),graph.active_body_id());
        const auto shade_downstream = [&](QTreeWidgetItem* item, std::size_t index) {
            if (active_position == graph.order().end() || index <= static_cast<std::size_t>(active_position - graph.order().begin())) return;
            const auto shade = [&](auto&& self, QTreeWidgetItem* child) -> void {
                child->setForeground(0, QBrush(QColor(125, 125, 125)));
                child->setToolTip(0, tr("Následuje za aktivním tělesem. Zpět do dílu obnoví celý výsledek."));
                for (int i = 0; i < child->childCount(); ++i) self(self, child->child(i));
            };
            shade(shade, item);
        };
        for (std::size_t index = 0; index <= graph.order().size(); ++index) {
            if (index == graph.insertion_cursor() && graph.active_body_id().empty() && part_history_insertion_allowed())
                make_cursor(parent, "part-body-insert-here", {});
            if (index == graph.order().size()) break;
            const auto& id = graph.order()[index];
            const auto* definition = graph.find(id);
            const bool suppressed=definition?definition->suppressed:graph.find_boolean(id)->suppressed;
            auto* row = new QTreeWidgetItem(parent, {QString::fromStdString(
                definition ? definition->name : graph.find_boolean(id)->name)+(suppressed?tr(" [potlačeno]"):QString{})});
            row->setIcon(0, definition&&definition->derived_copy ?
                resource_tree_icon(definition->derived_copy->pattern?"pattern":"mirror") :
                resource_tree_icon(definition&&definition->fem?"fem":definition&&definition->cam?"cam":
                    definition&&!definition->copy_source_id.empty()?"file-copy":definition&&definition->scale?"scale":"result-body"));
            row->setData(0, Qt::UserRole, QString::fromStdString(id));
            row->setData(0, Qt::UserRole + 3, definition ? "part-body" : "part-body-boolean");
            row->setData(0, Qt::UserRole + 1,QString::fromStdString(construction_path.encoded()));
            tree_reference_state_.apply(row,document.document_id,id,
                definition ? placement_reference_issue(definition->scope.placement,references) : std::string{});
            if(const auto* state=workspace_.open_part(document.document_id);state&&!state->session.calculated_boundaries().empty()) {
                const auto& errors=state->session.calculated_boundaries().back().calculation_errors;
                if(const auto error=errors.find(id);error!=errors.end()) {
                    row->setData(0,reference_issue_role,tr(error->second.c_str()));
                    row->setToolTip(0,row->data(0,reference_issue_role).toString());
                }
            }
            if(suppressed) {
                row->setForeground(0,QBrush(QColor(125,125,125)));
                auto font=row->font(0);font.setItalic(true);font.setStrikeOut(true);row->setFont(0,font);
            }
            if (id == graph.active_body_id() || id == body_dialog_step_id_) {
                row->setBackground(0, QBrush(QColor("#4DD811"))); row->setForeground(0, QBrush(QColor("#102027")));
                auto font = row->font(0); font.setBold(true); row->setFont(0, font);
            }
            if (!definition) { shade_downstream(row, index); continue; }
            if(definition->cam) {
                const auto add=[&](const QString& text){auto* item=new QTreeWidgetItem(row,{text});item->setData(0,Qt::UserRole,QString::fromStdString(id));item->setData(0,Qt::UserRole+3,"cam-setup");};
                const auto name=[&](const std::string& source){const auto* body=graph.find(source);const auto* operation=graph.find_boolean(source);return QString::fromStdString(body?body->name:operation?operation->name:source);};
                add(tr("Stock")+": "+name(definition->cam->stock_id));add(tr("Target Body")+": "+name(definition->cam->target_id));
                for(const auto& fixture:definition->cam->fixture_ids)add(tr("Fixture")+": "+name(fixture));
                add(tr("Machine")+": "+QString::fromStdString(definition->cam->machine.name));
                if(!definition->cam->work_frame.reference_valid)row->setForeground(0,QBrush(QColor("#FF5E52")));
                row->setExpanded(true);shade_downstream(row,index);continue;
            }
            if(definition->render) {
                row->setIcon(0,resource_icon("render"));
                const auto render_sources=graph.render_sources(id);
                if(!render_sources.empty())if(const auto frame=workspace::material_source_frame_owner(graph,render_sources.front());!frame.empty()) {
                    auto* source_origin=add_origin_tree_item(row,frame,false,construction_path);
                    source_origin->setIcon(0,resource_icon("origin"));source_origin->setText(0,tr("Počátek tělesa"));
                }
                auto* sources=new QTreeWidgetItem(row,{definition->render->visible_bodies?tr("Visible Bodies"):tr("Selected Bodies")});
                sources->setData(0,Qt::UserRole,QString::fromStdString(id));sources->setData(0,Qt::UserRole+3,"render-sources");
                if(graph.render_source_state(id)!=document::RenderSourceState::Available) {
                    sources->setForeground(0,QBrush(QColor("#FF5E52")));sources->setToolTip(0,tr("The Render source is missing or suppressed."));
                }
                const auto add_object=[&](const auto& object) {
                    auto* item=new QTreeWidgetItem(row,{QString::fromStdString(object.name)});
                    item->setData(0,Qt::UserRole,QString::fromStdString(object.id));item->setData(0,Qt::UserRole+3,"render-object");
                    item->setIcon(0,resource_icon(object.kind==document::RenderObjectKind::Camera?"view-perspective":"point"));
                    if(!object.placement.reference_valid)item->setForeground(0,QBrush(QColor("#FF5E52")));
                    if(render_object_preview_&&object.id==render_object_preview_->id)item->setBackground(0,QBrush(QColor("#00BDE8")));
                };
                for(const auto& object:definition->render->objects)add_object(object);
                if(id==graph.active_body_id()&&render_object_preview_&&std::ranges::none_of(definition->render->objects,[&](const auto& o){return o.id==render_object_preview_->id;}))add_object(*render_object_preview_);
                row->setExpanded(true);shade_downstream(row,index);continue;
            }
            if(definition->fem) {
                const auto& source_id=definition->fem->source_id;
                const auto* source=graph.find(source_id);const auto* operation=graph.find_boolean(source_id);
                auto* link=new QTreeWidgetItem(row,{tr("Zdroj: %1").arg(QString::fromStdString(source?source->name:operation?operation->name:source_id))});
                link->setData(0,Qt::UserRole,QString::fromStdString(id));link->setData(0,Qt::UserRole+3,"fem-source");
                if(const auto frame=workspace::fem_source_frame_owner(graph,id);!frame.empty()) {
                    auto* source_origin=add_origin_tree_item(row,frame,false,construction_path);
                    source_origin->setIcon(0,resource_icon("origin"));source_origin->setText(0,tr("Počátek tělesa"));
                }
                const auto add_condition=[&](const auto& condition) {
                    auto* item=new QTreeWidgetItem(row,{QString::fromStdString(condition.name)});
                    item->setData(0,Qt::UserRole,QString::fromStdString(condition.id));item->setData(0,Qt::UserRole+3,"fem-condition");
                    item->setIcon(0,resource_icon(fem_condition_icon(condition.kind)));
                    if(!condition.calculation_error.empty()) {
                        item->setForeground(0,QBrush(QColor("#FF5E52")));
                        item->setToolTip(0,tr(condition.calculation_error.c_str()));
                    }
                    if(fem_condition_preview_&&condition.id==fem_condition_preview_->id)item->setBackground(0,QBrush(QColor("#00BDE8")));
                };
                for(const auto& condition:definition->fem->conditions)add_condition(condition);
                if(id==graph.active_body_id()&&fem_condition_preview_&&std::ranges::none_of(definition->fem->conditions,[&](const auto& c){return c.id==fem_condition_preview_->id;}))add_condition(*fem_condition_preview_);
                if(graph.fem_source_state(id)!=document::FemSourceState::Available) {
                    link->setToolTip(0,tr("The FEM source is missing or suppressed."));link->setForeground(0,QBrush(QColor("#FF5E52")));
                }
                row->setExpanded(true);shade_downstream(row,index);continue;
            }
            if(!document.flexibility.empty())flexibility_owners.emplace(id,row);
            if(definition->scale) {
                shade_downstream(row,index);continue;
            }
            auto* origin = add_origin_tree_item(row, id, false, construction_path);
            origin->setIcon(0, resource_icon("origin"));
            origin->setText(0, definition->derived_copy ? (definition->derived_copy->pattern?tr("Počátek Pole"):tr("Počátek Zrcadla")) : tr("Počátek tělesa"));
            if(definition->link) {shade_downstream(row,index);continue;}
            if(definition->derived_copy) {
                for(const auto& source_id:definition->derived_copy->source_ids) {
                    const auto* source=graph.find(source_id);
                    const auto* feature=document.find_container(source_id);
                    auto* link=new QTreeWidgetItem(row,{tr("Zdroj: %1").arg(
                        QString::fromStdString(source?source->name:
                            feature?feature->name:source_id))});
                    link->setData(0,Qt::UserRole,QString::fromStdString(id));
                    link->setData(0,Qt::UserRole+3,"mirror-source");
                    link->setData(0,Qt::UserRole+5,
                        QString::fromStdString(source_id));
                }
            }
            std::size_t entry_boundary{};
            for (const auto& entry : definition->entries) {
                ++entry_boundary;
                const auto found = entries.find(entry.id);
                if (found != entries.end()) {
                    found->second->setData(0,history_cursor_end_role,
                        QVariant::fromValue(static_cast<qulonglong>(entry_boundary)));
                    row->addChild(found->second); entries.erase(found);
                }
            }
            const auto& pending_body = sketch_properties_body_id_.empty()
                ? graph.active_body_id() : sketch_properties_body_id_;
            if (pending_entry && id == pending_body) {
                row->insertChild(std::min(static_cast<int>(definition->cursor)+1, row->childCount()), pending_entry);
                pending_entry = nullptr;
            }
            if (id == graph.active_body_id() && part_history_insertion_allowed()) {
                auto* cursor = make_cursor(row, "part-insert-here", id);
                row->removeChild(cursor);
                row->insertChild(static_cast<int>(definition->cursor)+1, cursor);
            }
            shade_downstream(row, index);
            row->setExpanded(true);
        }
        for (const auto& [id, row] : entries) parent->addChild(row);
        if (pending_entry) parent->addChild(pending_entry);
    }
    // Insert metadata only after placing the history cursor and pending entries.
    // Keep definitions with a missing owner accessible for repair under the Part.
    int orphan_position=parent->child(0)&&parent->child(0)->data(0,Qt::UserRole+3)=="document-origin"?1:0;
    for(const auto& definition:document.flexibility) {
        auto* row=new QTreeWidgetItem(QStringList{QString::fromStdString(definition.name)});
        if(const auto found=flexibility_owners.find(definition.body_id);found!=flexibility_owners.end()) {
            auto* owner=found->second;
            const bool has_origin=owner->child(0)&&owner->child(0)->data(0,Qt::UserRole+3)=="document-origin";
            owner->insertChild(has_origin?1:0,row);
            row->setToolTip(0,owner->text(0));
        }else parent->insertChild(orphan_position++,row);
        row->setData(0,Qt::UserRole,QString::fromStdString(definition.id));
        row->setData(0,Qt::UserRole+1,QString::fromStdString(construction_path.encoded()));
        row->setData(0,Qt::UserRole+2,QString::fromStdString(document.document_id));
        row->setData(0,Qt::UserRole+3,"part-flexibility-definition");
        row->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
        row->setIcon(0,resource_tree_icon("mech"));
        if(const auto error=document.reference_errors.find(definition.id);error!=document.reference_errors.end()) {
            row->setForeground(0,QColor(Qt::red));row->setToolTip(0,tr(error->second.c_str()));
        }
    }
    // Profile children remain ordinary executable Flat/Bend containers, but
    // their authored route is one logical Tree group. Group only the
    // presentation here; history ownership and calculation order stay in the
    // Part document and Undo transaction.
    const auto find_history_row=[&](const std::string& id) {
        QTreeWidgetItemIterator rows(parent);
        while(*rows) {
            auto* row=*rows++;
            if(row->data(0,Qt::UserRole+3).toString()=="part-container"&&
               row->data(0,Qt::UserRole).toString().toStdString()==id)
                return row;
        }
        return static_cast<QTreeWidgetItem*>(nullptr);
    };
    for(const auto& profile:document.history) {
        if(profile.block||zima::document::is_mechanics_compound(profile.feature_kind)) {
            auto* group=find_history_row(profile.id);if(!group)continue;
            for(const auto& child:document.history)if(profile.block?
                    std::ranges::find(profile.block->members,child.id)!=profile.block->members.end():
                    child.mechanics_binding().parent_id==profile.id){
                auto* row=find_history_row(child.id);if(!row||!row->parent())continue;
                row->parent()->takeChild(row->parent()->indexOfChild(row));group->addChild(row);
                if(row->data(0,history_cursor_end_role).isValid())group->setData(0,history_cursor_end_role,
                    std::max(group->data(0,history_cursor_end_role).toULongLong(),row->data(0,history_cursor_end_role).toULongLong()));
            }
            group->setExpanded(false);continue;
        }
        if(profile.feature_kind!=zima::document::FeatureKind::SheetProfile)
            continue;
        auto* profile_row=find_history_row(profile.id);
        const auto source=std::ranges::find(document.sketches,
            profile.sheet_profile.sketch_id,&zima::sketcher::Sketch::id);
        if(!profile_row||source==document.sketches.end())continue;
        const auto route=zima::document::sheet_profile_route(*source,
            profile.sheet_profile.start_point_id);
        for(const auto& span:route.spans) {
            const auto child=std::ranges::find_if(document.history,
                [&](const auto& value) {
                    return value.sheet_profile_binding.parent_id==profile.id&&
                        value.sheet_profile_binding.curve_id==span.curve_id;
                });
            if(child==document.history.end())continue;
            auto* child_row=find_history_row(child->id);
            if(!child_row||child_row==profile_row||!child_row->parent())continue;
            child_row->parent()->takeChild(
                child_row->parent()->indexOfChild(child_row));
            profile_row->addChild(child_row);
            if(child_row->data(0,history_cursor_end_role).isValid())
                profile_row->setData(0,history_cursor_end_role,
                std::max(profile_row->data(0,history_cursor_end_role).toULongLong(),
                    child_row->data(0,history_cursor_end_role).toULongLong()));
        }
        profile_row->setExpanded(true);
    }
    // Associative Sheet-from-Body children remain ordinary native Flats and
    // Bends in calculation history. Present only the still-bound children
    // under their conversion owner; detached children stay at Body level.
    for(const auto& conversion:document.history) {
        if(conversion.feature_kind!=
                zima::document::FeatureKind::SheetFromBody)
            continue;
        auto* conversion_row=find_history_row(conversion.id);
        if(!conversion_row)continue;
        for(const auto& id:conversion.sheet_from_body.rip_sketches) {
            if(document::sheet_from_body_rip_owner(document,id)!=&conversion)continue;
            const auto sketch=std::ranges::find(document.sketches,id,&sketcher::Sketch::id);
            auto* row=sketch==document.sketches.end()?nullptr:find_history_row(sketch->owner_container_id);
            if(!row||!row->parent())continue;
            row->parent()->takeChild(row->parent()->indexOfChild(row));conversion_row->addChild(row);
        }
        for(const auto& id:conversion.sheet_from_body.generated_features) {
            const auto binding=std::ranges::find(
                conversion.sheet_from_body.child_bindings,id,
                &zima::document::SheetFromBodyChildBinding::feature_id);
            if(binding==conversion.sheet_from_body.child_bindings.end()||
                    binding->detached)
                continue;
            auto* child_row=find_history_row(id);
            if(!child_row||child_row==conversion_row||!child_row->parent())
                continue;
            child_row->parent()->takeChild(
                child_row->parent()->indexOfChild(child_row));
            conversion_row->addChild(child_row);
            if(child_row->data(0,history_cursor_end_role).isValid())
                conversion_row->setData(0,history_cursor_end_role,
                std::max(conversion_row->data(0,history_cursor_end_role).toULongLong(),
                    child_row->data(0,history_cursor_end_role).toULongLong()));
        }
        conversion_row->setExpanded(true);
    }
    const auto hidden_wires=hidden_surface_wires(document);
    const auto shade_wires=[&](auto&& self,QTreeWidgetItem* row)->void {
        const auto role=row->data(0,Qt::UserRole+3).toString();
        const auto id=row->data(0,Qt::UserRole).toString().toStdString();
        bool hidden=false;
        if(role=="part-body") {
            if(const auto* body=document.body_history.find(id))hidden=!body->visible;
        }else if(role=="document-origin") {
            const auto path=row->data(0,Qt::UserRole+1).toString().toStdString();
            if(!path.empty()&&workspace_.open_assembly(workspace_.displayed_document_id()))
                hidden=!(shown_occurrence_origin_paths_.contains(path)||visible_occurrence_origin_paths_.contains(path)||
                    (component_placement_dialog_&&properties_dialog_instance_path_==path)||
                    (workspace_.active_occurrence_path()==path&&visible_local_origin_ids_.contains(id)));
        }else if(role=="general-surface-boundary") {
            const auto* feature=document.find_container(id);const auto index=row->data(0,Qt::UserRole+6).toUInt();
            if(feature&&index<feature->general_surface.boundaries.size())
                hidden=hidden_wires.contains(surface_boundary_wire_owner(feature->general_surface.boundaries[index]));
        }else if(role=="part-container") {
            if(const auto owner=surface_wire_container_owner(document,id))hidden=hidden_wires.contains(*owner);
        }else if(role=="part-sketch"||role=="part-construction") {
            if(const auto owner=surface_wire_owner(document,id))hidden=hidden_wires.contains(*owner);
        }
        if(hidden)shade_hidden_tree_geometry(row);
        else for(int i=0;i<row->childCount();++i)self(self,row->child(i));
    };
    for(int i=0;i<parent->childCount();++i)shade_wires(shade_wires,parent->child(i));
    display_feature_groups(parent,document.feature_groups,document.document_id,construction_path.encoded(),true);
}

QTreeWidgetItem* AssemblyWorkspaceWindow::add_assembly_tree_groups(QTreeWidgetItem* parent,
        const std::string& assembly_document_id,const zima::assembly::InstancePath& parent_path) {
    // Presentation groups keep the real occurrence path and source ownership.
    // Only the displayed file has independent tool rows. Nested assemblies
    // retain their occurrence as the common owner of tools and history.
    const bool top=parent_path.occurrence_ids.empty();
    const auto group=[&](const char* role,const QString& label,const char* icon,QTreeWidgetItem* folder=nullptr) {
        auto* item=new QTreeWidgetItem(QStringList{label});
        if(folder)folder->addChild(item);
        else if(top)parent->parent()->insertChild(parent->parent()->indexOfChild(parent),item);
        else parent->addChild(item);
        item->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
        item->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
        item->setData(0,Qt::UserRole+3,role);
        item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
        item->setIcon(0,resource_tree_icon(icon));
        return item;
    };
    auto* renders=group("document-renders",tr("Renders"),"render");
    if(const auto* assembly=workspace_.open_assembly(assembly_document_id)) {
        for(const auto& scene:assembly->session.document().renders) {
            auto* row=new QTreeWidgetItem(renders,{QString::fromStdString(scene.name)});
            row->setData(0,Qt::UserRole,QString::fromStdString(scene.id));
            row->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
            row->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
            row->setData(0,Qt::UserRole+3,"assembly-render");row->setIcon(0,resource_icon("render"));
            const bool active=assembly_document_id==workspace_.active_document_id()&&parent_path.encoded()==workspace_.active_occurrence_path()&&
                active_render_body()&&active_render_id()==scene.id;
            if(active)row->setBackground(0,QBrush(QColor("#4AD000")));
            for(const auto& object:scene.definition.objects) {
                auto* item=new QTreeWidgetItem(row,{QString::fromStdString(object.name)});
                item->setData(0,Qt::UserRole,QString::fromStdString(object.id));
                item->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
                item->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
                item->setData(0,Qt::UserRole+3,active?"render-object":"inactive-render-object");
                item->setIcon(0,resource_icon(object.kind==document::RenderObjectKind::Camera?"view-perspective":"point"));
            }
            row->setExpanded(active);
        }
    }
    renders->setExpanded(true);
    auto* simulations=group("document-simulations",tr("Simulations"),"simulations");
    auto* mechanisms=group("assembly-mechanisms-group",tr("Mechanisms"),"mech",simulations);
    auto* fem=group("assembly-fem-group",tr("FEM"),"fem",simulations);
    if(const auto* owner=workspace_.open_assembly(assembly_document_id))for(const auto& study:owner->session.document().fem_studies) {
        auto* row=new QTreeWidgetItem(fem,{QString::fromStdString(study.name)});
        row->setData(0,Qt::UserRole,QString::fromStdString(study.id));
        row->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
        row->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
        row->setData(0,Qt::UserRole+3,"assembly-fem");row->setIcon(0,resource_tree_icon("fem"));
        const bool active=assembly_document_id==workspace_.active_document_id()&&parent_path.encoded()==workspace_.active_occurrence_path()&&active_fem_body()&&active_fem_id()==study.id;
        if(active)row->setBackground(0,QBrush(QColor("#4AD000")));
        for(const auto& condition:study.conditions) {
            auto* item=new QTreeWidgetItem(row,{QString::fromStdString(condition.definition.name)});
            item->setData(0,Qt::UserRole,QString::fromStdString(condition.definition.id));
            for(int key:{Qt::UserRole+1,Qt::UserRole+2})item->setData(0,key,row->data(0,key));
            item->setData(0,Qt::UserRole+3,active?"fem-condition":"inactive-fem-condition");item->setIcon(0,resource_icon(fem_condition_icon(condition.definition.kind)));
            if(!condition.definition.calculation_error.empty()){item->setForeground(0,QBrush(QColor("#FF5E52")));item->setToolTip(0,tr(condition.definition.calculation_error.c_str()));}
            if(fem_condition_preview_&&condition.definition.id==fem_condition_preview_->id)item->setBackground(0,QBrush(QColor("#00BDE8")));
        }
        row->setExpanded(active);
    }
    fem->setExpanded(true);
    auto* cfd_group=group("document-cfd",tr("CFD"),"cfd",simulations);
    if(const auto* owner=workspace_.open_assembly(assembly_document_id))
        populate_cfd_studies(cfd_group,owner->session.document().cfd_studies);
    if(parent_path.encoded().empty())append_explosion_rows(simulations);
    auto* analysis=group("simulation-analysis",tr("Analysis"),"simulations",simulations);
    group("pressure-loads",tr("Combined pressure loads"),"cfd",analysis);
    mechanisms->setToolTip(0,tr("Manual mechanism control"));
    if(const auto* owner=workspace_.open_assembly(assembly_document_id))for(const auto& mechanism:owner->session.document().mechanisms) {
        auto* row=new QTreeWidgetItem(mechanisms,{QString::fromStdString(mechanism.name)});
        row->setData(0,Qt::UserRole,QString::fromStdString(mechanism.id));
        row->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
        row->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
        row->setData(0,Qt::UserRole+3,"mechanism-definition");row->setIcon(0,resource_tree_icon("mechanism"));
        if(!mechanism.driven_joint_id.empty()) {
            auto* item=new QTreeWidgetItem(row,{tr("Motor")});
            item->setData(0,Qt::UserRole,QString::fromStdString(mechanism.driven_joint_id));
            for(int key:{Qt::UserRole+1,Qt::UserRole+2})item->setData(0,key,row->data(0,key));
            item->setData(0,Qt::UserRole+3,"mechanism-motor");
            item->setData(0,Qt::UserRole+4,QString::fromStdString(mechanism.id));
            item->setIcon(0,resource_tree_icon("mechanism-motor"));item->setToolTip(0,tr("Motor properties"));
        }
        for(const auto& member:mechanism.components)if(member.grounded) {
            const auto* component=owner->session.document().find_occurrence(member.occurrence_id);
            auto* item=new QTreeWidgetItem(row,{tr("Fix to Assembly")+QStringLiteral(" — ")+QString::fromStdString(component?component->name:member.occurrence_id)});
            item->setData(0,Qt::UserRole,QString::fromStdString(member.occurrence_id));
            item->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
            item->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
            item->setData(0,Qt::UserRole+3,"mechanism-anchor");
            item->setData(0,Qt::UserRole+4,QString::fromStdString(mechanism.id));
            item->setIcon(0,resource_tree_icon("mechanism-ground"));item->setToolTip(0,tr("Fix to Assembly"));
        }
        for(const auto& joint:mechanism.joints) {
            const auto type=joint.kind==assembly::MechanismJointKind::Spherical?tr("Spherical joint"):joint.kind==assembly::MechanismJointKind::Cylindrical?tr("Cylindrical joint"):
                joint.kind==assembly::MechanismJointKind::Revolute?tr("Revolute joint"):joint.kind==assembly::MechanismJointKind::Prismatic?tr("Sliding joint"):tr("Rigid connection");
            auto* item=new QTreeWidgetItem(row,{joint.name.empty()?type:QString::fromStdString(joint.name)});
            item->setData(0,Qt::UserRole,QString::fromStdString(joint.id));
            item->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
            item->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
            item->setData(0,Qt::UserRole+3,"mechanism-joint");
            item->setData(0,Qt::UserRole+4,QString::fromStdString(mechanism.id));
            item->setData(0,Qt::UserRole+5,joint.placement_reference.has_value());
            item->setIcon(0,resource_icon(joint.kind==assembly::MechanismJointKind::Spherical?"mechanism-spherical":joint.kind==assembly::MechanismJointKind::Revolute?"rotation-clockwise":joint.kind==assembly::MechanismJointKind::Prismatic||joint.kind==assembly::MechanismJointKind::Cylindrical?"axis":"assembly"));
            item->setToolTip(0,type);
            if(joint.placement_reference&&!owner->session.document().find_placement_reference(*joint.placement_reference)) {
                item->setForeground(0,QColor("#E45454"));item->setToolTip(0,tr("A mechanism reference is missing. Repair it before preparing motion."));
            }
        }
    }
    // Grips are native Points, presented beneath every mechanism using their
    // moving member. This does not prepare motion or create a second Point.
    if(const auto* owner=workspace_.open_assembly(assembly_document_id);
       owner&&assembly_document_id==workspace_.active_document_id()) {
        std::optional<AssemblyTreeReferenceIndex> references;
        for(int i=0;i<mechanisms->childCount();++i) {
            auto* row=mechanisms->child(i);
            const auto id=row->data(0,Qt::UserRole).toString().toStdString();
            const auto definition=std::ranges::find(owner->session.document().mechanisms,id,&assembly::PlanarMechanismDefinition::id);
            if(definition==owner->session.document().mechanisms.end())continue;
            for(const auto& point:owner->session.document().constructions)if(mechanism_contains_point(*definition,point)) {
                if(!references)references.emplace(owner->session.document());
                auto* item=new QTreeWidgetItem(row,{QString::fromStdString(point.name)});
                item->setData(0,Qt::UserRole,QString::fromStdString(point.id));
                for(int role:{Qt::UserRole+1,Qt::UserRole+2})item->setData(0,role,row->data(0,role));
                item->setData(0,Qt::UserRole+3,"assembly-construction");
                item->setData(0,Qt::UserRole+4,QString::fromStdString(id));
                item->setIcon(0,resource_icon("point"));
                add_construction_tree_children(item,point,parent_path);
                tree_reference_state_.apply(item,assembly_document_id,point.id,construction_reference_issue(point,*references));
                if(point.suppressed)item->setForeground(0,QBrush(QColor(125,125,125)));
            }
        }
    }
    if(top) {
        parent->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
        parent->setData(0,Qt::UserRole+3,"assembly-model-group");
        parent->setData(0,model_group_start_role,true);
    } else parent=group("assembly-model-group",tr("Sestava"),"assembly");
    if(!top||assembly_document_id==workspace_.active_document_id())
        add_origin_tree_item(parent,assembly_document_id,true,parent_path);
    if(!top) {
        auto* sections=group("document-sections",tr("Řezy"),"sections");
        sections->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        if(section_tree_expanded_[section_tree_key(sections)]) {
            populate_section_tree_group(sections);sections->setExpanded(true);
        }
    }
    parent->setExpanded(true);
    return parent;
}

void AssemblyWorkspaceWindow::add_assembly_tree_children(
    QTreeWidgetItem* parent,
    const std::string& assembly_document_id,
    const zima::assembly::InstancePath& parent_path,
    bool ancestor_suppressed) {
    const auto* assembly = workspace_.open_assembly(assembly_document_id);
    if (assembly == nullptr) return;
    parent=add_assembly_tree_groups(parent,assembly_document_id,parent_path);
    std::optional<AssemblyTreeReferenceIndex> reference_index;
    const auto references=[&]() -> const AssemblyTreeReferenceIndex& {
        if(!reference_index)reference_index.emplace(assembly->session.document());
        return *reference_index;
    };
    if (assembly_document_id == workspace_.active_document_id()) {
        for (const auto& container : assembly->session.document().sketch_containers) {
            auto* item = new QTreeWidgetItem(parent, {QString::fromStdString(container.name)});
            item->setData(0, Qt::UserRole, QString::fromStdString(container.id));
            item->setData(0, Qt::UserRole + 1, QString::fromStdString(parent_path.encoded()));
            item->setData(0, Qt::UserRole + 3, "assembly-sketch-container");
            item->setIcon(0, resource_tree_icon(feature_icon_name(container),container.is_surface_result()));
            const auto& sketches = assembly->session.document().sketches;
            const auto sketch = std::ranges::find(sketches, container.id, &zima::sketcher::Sketch::owner_container_id);
            add_history_container_tree_children(item, container, parent_path,
                sketch == sketches.end() ? nullptr : &*sketch, true);
            tree_reference_state_.apply(item, assembly_document_id, container.id,
                feature_reference_issue(container, assembly->session.document(), references()));
        }
        for (std::size_t cut_index = 0;
             cut_index < assembly->session.document().cuts.size(); ++cut_index) {
            const auto& cut = assembly->session.document().cuts[cut_index];
            auto* item = new QTreeWidgetItem(
                parent, {QString::fromStdString(cut.definition.name) +
                    (cut.definition.suppressed
                        ? tr(" [potlačeno]") : QString{})});
            item->setData(0, Qt::UserRole,
                QString::fromStdString(cut.definition.id));
            item->setData(0, Qt::UserRole + 1, QString::fromStdString(parent_path.encoded()));
            item->setData(0, Qt::UserRole + 3, "assembly-cut");
            item->setIcon(0, resource_tree_icon(
                feature_icon_name(cut.definition)));
            const auto owned_sketch = std::find_if(
                assembly->session.document().sketches.begin(),
                assembly->session.document().sketches.end(),
                [&](const auto& sketch) {
                    return sketch.owner_container_id == cut.definition.id;
                });
            add_history_container_tree_children(item, cut.definition, parent_path,
                owned_sketch == assembly->session.document().sketches.end()
                    ? nullptr : &*owned_sketch, true);
            tree_reference_state_.apply(item,assembly_document_id,cut.definition.id,
                feature_reference_issue(cut.definition,assembly->session.document(),references()));
            if(const auto failure=cut.reference_result->calculation_errors.find(cut.definition.id);
                    failure!=cut.reference_result->calculation_errors.end()) {
                item->setText(0,item->text(0)+tr(" [nevypočítáno]"));
                item->setToolTip(0,tr(failure->second.c_str()));item->setForeground(0,QBrush(QColor(210,75,65)));
                item->setData(0,reference_issue_role,item->toolTip(0));
            }
            for(const auto& component:assembly->session.document().components) {
                const auto& errors=component.calculated_source.get().calculation_errors;
                if(const auto failure=errors.find(cut.definition.id);failure!=errors.end()) {
                    item->setText(0,item->text(0)+tr(" [nevypočítáno]"));
                    item->setToolTip(0,tr(failure->second.c_str()));
                    item->setData(0,reference_issue_role,item->toolTip(0));
                    item->setForeground(0,QBrush(QColor(210,75,65)));break;
                }
            }
            if (cut.definition.suppressed) {
                item->setForeground(0, QBrush(QColor(125, 125, 125)));
            }
        }
        int weld_index=0;
        for(const auto& weld:assembly->session.document().welds) {
            auto text=tr("Weld %1").arg(++weld_index)+QStringLiteral(" · ")+(weld.definition.is_seam()?tr("Resistance seam weld"):weld.definition.is_spot()?tr("Resistance spot weld"):QString::fromStdString(weld.definition.material));
            if(weld.suppressed)text+=tr(" [potlačeno]");
            else if(!weld.calculated())text+=tr(" [nevypočítáno]");
            else if(weld.definition.is_seam())text+=QStringLiteral(" · %1 mm").arg(QLocale().toString(weld.definition.size));
            else if(weld.definition.is_spot())text+=QStringLiteral(" · %1 × Ø%2 mm").arg(weld.definition.count).arg(QLocale().toString(weld.definition.size));
            else text+=QStringLiteral(" · %1 g").arg(QLocale().toString(weld.mass_kg()*1000,'g',6));
            auto* item=new QTreeWidgetItem(parent,{text});
            item->setData(0,Qt::UserRole,QString::fromStdString(weld.id));
            item->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
            item->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
            item->setData(0,Qt::UserRole+3,"assembly-weld");
            item->setIcon(0,resource_tree_icon("fillet"));
            if(weld.suppressed)item->setForeground(0,QBrush(QColor(125,125,125)));
            else if(!weld.calculated())item->setForeground(0,QBrush(QColor(210,75,65)));

        }
        for (const auto& object : assembly->session.document().constructions) {
            if(std::ranges::any_of(assembly->session.document().mechanisms,
                [&](const auto& mechanism){return mechanism_contains_point(mechanism,object);}))continue;
            auto* item = new QTreeWidgetItem(
                parent, {QString::fromStdString(object.name)});
            item->setData(0, Qt::UserRole, QString::fromStdString(object.id));
            item->setData(0, Qt::UserRole + 1,
                QString::fromStdString(parent_path.encoded()));
            item->setData(0, Qt::UserRole + 3, "assembly-construction");
            item->setIcon(0, resource_icon(
                object.kind == zima::document::ConstructionKind::Point ? "point"
                    : object.kind == zima::document::ConstructionKind::Curve3D
                        ? "sketch-3d"
                    : object.kind == zima::document::ConstructionKind::Axis
                        ? "axis" : "plane"));
            add_construction_tree_children(item, object, parent_path);
            tree_reference_state_.apply(item,assembly_document_id,object.id,construction_reference_issue(object,references()));
        }
    }
    add_snapshot_tree_children(
        parent, assembly->session.document().occurrence_snapshot(),
        assembly_document_id, parent_path, ancestor_suppressed);
    const auto history=assembly->session.document().complete_history_order();
    const auto cursor=assembly->session.document().effective_history_cursor();
    const auto edited=!editing_weld_.empty()&&assembly_document_id==workspace_.active_document_id()&&
            parent_path.encoded()==workspace_.active_occurrence_path()
        ? std::ranges::find(history,editing_weld_,&zima::assembly::AssemblyDocument::HistoryEntry::id)
        : assembly_cut_rollback_ && assembly_cut_rollback_->assembly_document_id==assembly_document_id &&
            assembly_document_id==workspace_.active_document_id() && parent_path.encoded()==workspace_.active_occurrence_path()
        ? std::ranges::find(history,assembly_cut_rollback_->cut_id,&zima::assembly::AssemblyDocument::HistoryEntry::id) : history.end();
    const auto rollback_cursor=static_cast<std::size_t>(edited-history.begin());
    std::map<std::string,QTreeWidgetItem*> rows;
    for(int i=0;i<parent->childCount();++i) {
        auto* row=parent->child(i);rows.emplace(row->data(0,Qt::UserRole).toString().toStdString(),row);
    }
    std::vector<QTreeWidgetItem*> ordered;
    std::size_t marker_position=0;
    for(std::size_t i=0;i<history.size();++i)if(const auto row=rows.find(history[i].id);row!=rows.end()) {
        parent->takeChild(parent->indexOfChild(row->second));ordered.push_back(row->second);
        if(i<cursor)++marker_position;
        if(edited!=history.end() && i==rollback_cursor) {
            row->second->setBackground(0,QBrush(QColor("#00C8F0")));
            row->second->setForeground(0,QBrush(QColor("#102027")));
            auto font=row->second->font(0);font.setBold(true);row->second->setFont(0,font);
        } else if(i>=cursor || (edited!=history.end() && i>rollback_cursor)) {
            row->second->setForeground(0,QBrush(QColor(125,125,125)));
            auto font=row->second->font(0);font.setItalic(true);row->second->setFont(0,font);
        }
    }
    const auto first=parent->childCount();
    for(std::size_t i=0;i<ordered.size();++i)parent->insertChild(first+static_cast<int>(i),ordered[i]);
    if (assembly_document_id == workspace_.active_document_id() &&
        parent_path.encoded()==workspace_.active_occurrence_path()&&part_history_insertion_allowed()) {
        auto* insert_here = new QTreeWidgetItem({tr("← Vložit zde")});
        insert_here->setData(0, Qt::UserRole + 3, "assembly-insert-here");
        insert_here->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
        parent->insertChild(first+static_cast<int>(marker_position),insert_here);
        auto font = insert_here->font(0);
        font.setBold(true);
        insert_here->setFont(0, font);
        insert_here->setForeground(0, QBrush(QColor("#00D1FF")));
    }
    // Keep the real occurrence rows and their exact paths. Group only after
    // history ordering so rollback shading and the insertion cursor stay intact.
    int frame_index=0;
    for(const auto& frame:assembly->session.document().frames) {
        auto* group=new QTreeWidgetItem(QStringList{(frame.route?tr("Route %1"):tr("Frame structure %1")).arg(++frame_index)});
        group->setData(0,Qt::UserRole,QString::fromStdString(frame.id));
        group->setData(0,Qt::UserRole+1,QString::fromStdString(parent_path.encoded()));
        group->setData(0,Qt::UserRole+2,QString::fromStdString(assembly_document_id));
        group->setData(0,Qt::UserRole+3,"assembly-frame");
        group->setIcon(0,resource_tree_icon("frame-layout"));
        if(frame.unresolved){
            group->setForeground(0,QBrush(QColor("#FF5E52")));
            group->setToolTip(0,tr("Cannot create frame parts. Check the sections, cuts and output folder."));
        }
        int position=first;
        bool expand=false;
        for(const auto& member:frame.positions) {
            const auto found=rows.find(member.occurrence);
            if(found==rows.end())continue;
            auto* child=found->second;
            if(child->parent()!=parent||child->data(0,Qt::UserRole+3)!="part-occurrence")continue;
            const auto index=parent->indexOfChild(child);
            position=group->childCount()?std::min(position,index):index;
            expand|=child->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path();
            auto* target=group;
            if(!member.master.empty()){
                const auto source=rows.find(member.master);
                if(source!=rows.end()&&source->second->parent()==group){
                    target=source->second;
                    child->setText(0,child->text(0)+" · "+tr("Copy of profile %1").arg(
                        int(std::ranges::find(frame.positions,member.master, &assembly::FramePosition::occurrence)-frame.positions.begin())+1,2,10,QChar('0')));
                }
            }
            target->addChild(parent->takeChild(index));
            if(target!=group)target->setExpanded(true);
        }
        parent->insertChild(position,group);
        group->setExpanded(expand);
    }
    display_feature_groups(parent,assembly->session.document().feature_groups,assembly_document_id,parent_path.encoded(),false);
    if (assembly_document_id == workspace_.active_document_id())
        add_pending_tree_item(parent, assembly_document_id, parent_path, true);

}

void AssemblyWorkspaceWindow::add_snapshot_tree_children(
    QTreeWidgetItem* parent,
    const std::vector<zima::assembly::OccurrenceSnapshot>& snapshots,
    const std::string& owner_assembly_document_id,
    const zima::assembly::InstancePath& parent_path,
    bool ancestor_suppressed) {
    const auto* owner=workspace_.open_assembly(owner_assembly_document_id);
    std::optional<AssemblyTreeReferenceIndex> references;
    // Occurrence identity belongs to this immediate Assembly. A source
    // document can occur many times with different placement diagnostics.
    std::unordered_map<std::string_view,const assembly::PartOccurrence*> occurrences;
    if(owner) {
        const auto& components=owner->session.document().components;
        occurrences.reserve(components.size());
        for(const auto& occurrence:components)
            occurrences.try_emplace(occurrence.occurrence_id,&occurrence);
    }
    for (const auto& component : snapshots) {
        const bool suppressed = ancestor_suppressed ||
            component.manually_suppressed || component.dependency_suppressed;
        QString label = QString::fromStdString(component.name);
        if (component.derived_source_id.empty() && !component.pattern_group &&
            component.source_document_id.find(":family:") != std::string::npos && !component.source_name.empty()) {
            const auto file = std::filesystem::u8path(component.name);
            label = QString::fromStdString(component.source_name);
            const auto extension = QString::fromStdString(document::path_to_utf8(file.extension()));
            if (!label.endsWith(extension, Qt::CaseInsensitive)) label += extension;
        }
        if(component.source_missing)label+=tr(" [chybí zdrojový soubor]");
        if (component.manually_suppressed) label += tr(" [potlačeno]");
        else if (suppressed) {
            label += tr(" [potlačeno závislostí]");
        }
        if (component.grounded && component.derived_source_id.empty()) label += tr(" [uzemněno]");
        auto* item = new QTreeWidgetItem(parent, {label});
        item->setIcon(0, resource_tree_icon(component.source_kind == zima::assembly::ComponentSourceKind::Assembly
            ? "assembly" : zima::assembly::is_skeleton(component) ? "skeleton" : "part"));
        if (zima::assembly::is_skeleton(component)) {
            parent->takeChild(parent->indexOfChild(item));
            int position=0;
            for(const auto* role:{"document-origin","document-sections"})
                if(parent->child(position)&&parent->child(position)->data(0,Qt::UserRole+3)==role)++position;
            parent->insertChild(position,item);
        }
        const auto path = parent_path.child(component.occurrence_id);
        const auto encoded_path=path.encoded();
        if(!component.derived_source_id.empty()) {
            item->setIcon(0,resource_tree_icon(component.pattern_group?"pattern":"mirror"));
            auto* origin=add_origin_tree_item(item,component.occurrence_id,false,parent_path);
            origin->setIcon(0, resource_icon("origin-feature"));
            origin->setText(0,component.pattern_group?tr("Počátek Pole"):tr("Počátek Zrcadla"));
        }
        item->setData(0, Qt::UserRole, QString::fromStdString(component.occurrence_id));
        item->setData(0, Qt::UserRole + 1, QString::fromStdString(encoded_path));
        item->setData(0, Qt::UserRole + 2,
                      QString::fromStdString(component.source_document_id));
        item->setData(0, Qt::UserRole + 3,
            component.source_kind != zima::assembly::ComponentSourceKind::Part
                ? "assembly-occurrence" : "part-occurrence");
        item->setData(0, Qt::UserRole + 4,
                      QString::fromStdString(owner_assembly_document_id));
        if (const auto found=occurrences.find(component.occurrence_id);found!=occurrences.end()) {
            const auto* occurrence=found->second;
            // An unreferenced occurrence has no reference lookup to perform.
            // Keep the empty status update so previous Tree diagnostics clear.
            if(!occurrence->placement_references.empty()&&!references)
                references.emplace(owner->session.document());
            tree_reference_state_.apply(item,owner_assembly_document_id,component.occurrence_id,
                references?occurrence_reference_issue(*occurrence,*references):std::string{});
        }
        if(!component.placement_valid)
            tree_reference_state_.apply(item,owner_assembly_document_id,component.occurrence_id,"placement");
        if(component.source_missing) {
            item->setData(0,reference_document_role,QString::fromStdString(owner_assembly_document_id));
            item->setData(0,reference_object_role,QString::fromStdString(component.occurrence_id));
            const auto issue=tr("Zdrojový soubor nebyl nalezen. Použijte příkaz Zdrojový soubor… v kontextovém menu komponenty.");
            item->setData(0,reference_issue_role,issue);item->setToolTip(0,issue);
        }
        const bool active_occurrence =
            encoded_path == workspace_.active_occurrence_path() &&
            component.source_document_id == workspace_.active_document_id();
        if ((part_rollback_ && encoded_path == part_rollback_->instance_path) ||
            (component.occurrence_id==primitive_parameter_owner_id_&&owner_assembly_document_id==workspace_.active_document_id()) || active_occurrence) {
            item->setBackground(0, QBrush(QColor("#4DD811"))); item->setForeground(0, QBrush(QColor("#102027")));
            QFont font = item->font(0);
            font.setBold(true);
            item->setFont(0, font);
        } else if (suppressed || !component.visible) {
            item->setForeground(0, QBrush(QColor(125, 125, 125)));
        }
        if (component.source_missing) item->setForeground(0, QBrush(QColor("#d94a4a")));
        if (component.invalid_imported_geometry) {
            item->setText(0, item->text(0) + tr(" [invalid geometry]"));
            const auto issue=tr("Invalid STEP geometry was imported by request. Some faces may not be displayed; physical properties are unavailable.");
            const auto previous=item->toolTip(0);
            item->setToolTip(0,previous.isEmpty()?issue:previous+QStringLiteral("\n")+issue);
            if(!suppressed&&component.visible)
                item->setForeground(0,QBrush(QColor(210,75,65)));
        }
        if (component.source_kind != zima::assembly::ComponentSourceKind::Part) {
            const auto* active_source = active_occurrence
                ? workspace_.open_assembly(component.source_document_id) : nullptr;
            if (active_source != nullptr) {
                add_assembly_tree_children(item, component.source_document_id, path,
                    suppressed);
            } else {
                auto* model=add_assembly_tree_groups(item,component.source_document_id,path);
                if(!suppressed&&!component.source_missing&&component.derived_source_id.empty()) {
                    auto* history=new QTreeWidgetItem(model,{tr("Operace")});
                    history->setIcon(0,resource_tree_icon("assembly"));
                    history->setData(0,Qt::UserRole+1,QString::fromStdString(encoded_path));
                    history->setData(0,Qt::UserRole+2,QString::fromStdString(component.source_document_id));
                    history->setData(0,Qt::UserRole+3,"occurrence-operations");
                    history->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
                }
                add_snapshot_tree_children(
                    model, component.children, component.source_document_id, path,
                    suppressed);
            }
            item->setExpanded(true);
        } else if (active_occurrence) {
            const auto* active_part = workspace_.open_part(component.source_document_id);
            if (active_part != nullptr) {
                add_part_tree_children(item, body_dialog_preview_?*body_dialog_preview_:active_part->session.document());
                item->setExpanded(true);
            }
        } else {
            add_origin_tree_item(item, component.source_document_id, false, path);
            if(!suppressed&&!component.source_missing&&component.derived_source_id.empty())
                item->setData(0,Qt::UserRole+31,true);
        }
        auto* origin_parent=item;
        for(int i=0;i<item->childCount();++i)
            if(item->child(i)->data(0,Qt::UserRole+3)=="assembly-model-group")origin_parent=item->child(i);
        for(int i=0;i<origin_parent->childCount();++i) {
            auto* origin=origin_parent->child(i);
            if(origin->data(0,Qt::UserRole+3)=="document-origin"&&
                origin->data(0,Qt::UserRole).toString().toStdString()==component.source_document_id+":origin"&&
                !(shown_occurrence_origin_paths_.contains(encoded_path)||visible_occurrence_origin_paths_.contains(encoded_path)||
                  (component_placement_dialog_&&properties_dialog_instance_path_==encoded_path)||
                  (workspace_.active_occurrence_path()==encoded_path&&visible_local_origin_ids_.contains(component.source_document_id+":origin"))))
                shade_hidden_tree_geometry(origin);
        }
        if(!component.visible)shade_hidden_tree_geometry(item);
    }
}

// Passive history is built only by an explicit expansion. Neither cached nor
// file-backed definitions are installed as writable workspace documents.
void AssemblyWorkspaceWindow::populate_occurrence_history(QTreeWidgetItem* item) {
    if(refreshing_scene_||!item)return;
    const auto role=item->data(0,Qt::UserRole+3);
    const bool part=role=="part-occurrence";
    if(part?!item->data(0,Qt::UserRole+31).toBool():role!="occurrence-operations"||item->childCount())return;
    const auto encoded=item->data(0,Qt::UserRole+1).toString();
    const auto owner=item->data(0,Qt::UserRole+2).toString();
    const auto id=owner.toStdString();
    const auto path=assembly::InstancePath::decode(encoded.toStdString());
    QTreeWidgetItem pending;
    const auto add=[&](QTreeWidgetItem* parent,const std::string& key,QString name,const char* kind,QIcon icon) {
        auto* row=new QTreeWidgetItem(parent,{name});
        row->setData(0,Qt::UserRole,QString::fromStdString(key));
        row->setData(0,Qt::UserRole+3,kind);row->setIcon(0,icon);
        return row;
    };
    const auto feature=[&](auto* parent,const document::HistoryContainer& c,const auto& sketches,const char* kind) {
        auto* row=add(parent,c.id,QString::fromStdString(c.name)+(c.suppressed?tr(" [potlačeno]"):QString{}),
            kind,resource_tree_icon(feature_icon_name(c),c.is_surface_result()));
        const auto it=std::ranges::find(sketches,c.id,&sketcher::Sketch::owner_container_id);
        add_history_container_tree_children(row,c,path,it==sketches.end()?nullptr:&*it,!part);
    };
    const auto construction=[&](auto* parent,const auto& c) {
        auto* row=add(parent,c.id,QString::fromStdString(c.name),part?"part-construction":"assembly-construction",
            resource_icon(c.kind==document::ConstructionKind::Point?"point":c.kind==document::ConstructionKind::Axis?"axis":
                c.kind==document::ConstructionKind::Plane?"plane":"curve3d"));
        add_construction_tree_children(row,c,path);
    };
    try {
        const auto file=[&]{return workspace_.occurrence_source_file(workspace_.displayed_document_id(),path);};
        if(part) {
            const auto* opened=workspace_.open_part(id);
            const auto* source=opened?&opened->session.document():nullptr;
            std::optional<document::PartDocument> local;
            if(!source) {
                const auto f=file();if(!f)return;
                source=workspace_.cached_part_source_document(*f,id);
                if(!source)source=&local.emplace(document::PartDocument::load(*f));
            }
            if(source->document_id!=id)return;
            const auto& graph=source->body_history;
            std::map<std::string,QTreeWidgetItem*> rows;
            for(const auto& c:source->history)feature(&pending,c,source->sketches,"part-container");
            for(const auto& c:source->constructions)construction(&pending,c);
            for(const auto& s:source->sketches)if(s.owner_container_id.empty())
                add(&pending,s.id,QString::fromStdString(s.name),"part-sketch",resource_icon("sketch"));
            for(int i=0;i<pending.childCount();++i) {
                auto* row=pending.child(i);rows[row->data(0,Qt::UserRole).toString().toStdString()]=row;
            }
            for(const auto& key:graph.order()) {
                if(const auto* body=graph.find(key)) {
                    auto* row=add(&pending,key,QString::fromStdString(body->name),"part-body",resource_tree_icon("result-body"));
                    for(const auto& entry:body->entries)if(const auto it=rows.find(entry.id);it!=rows.end())
                        row->addChild(pending.takeChild(pending.indexOfChild(it->second)));
                    if(body->suppressed||!body->visible)shade_hidden_tree_geometry(row);
                }else if(const auto* op=graph.find_boolean(key))
                    add(&pending,key,QString::fromStdString(op->name),"part-body-boolean",resource_tree_icon("result-body"));
            }
        }else {
            const auto* opened=workspace_.open_assembly(id);
            const auto* source=opened?&opened->session.document():nullptr;
            std::optional<assembly::AssemblyDocument> local;
            if(!source){
                const auto f=file();if(!f)return;
                source=workspace_.cached_assembly_source_document(*f,id);
                if(!source)source=&local.emplace(assembly::AssemblyDocument::load(*f,{},false));
            }
            if(source->document_id!=id)return;
            for(const auto& c:source->sketch_containers)feature(&pending,c,source->sketches,"assembly-sketch-container");
            for(const auto& c:source->cuts)feature(&pending,c.definition,source->sketches,"assembly-cut");
            for(const auto& c:source->constructions)construction(&pending,c);
            int n=0;
            for(const auto& f:source->frames)add(&pending,f.id,(f.route?tr("Route %1"):tr("Frame structure %1")).arg(++n),"assembly-frame",resource_tree_icon("frame-layout"));
            n=0;
            for(const auto& w:source->welds)add(&pending,w.id,tr("Weld %1").arg(++n),"assembly-weld",resource_tree_icon("fillet"));
        }
    }catch(const std::exception& e){state_->setText(tr(e.what()));return;}
    // Keep passive identities distinct from command/pick roles, including
    // descendants created by the shared feature and construction helpers.
    const auto mark=[&](auto&& self,QTreeWidgetItem* parent)->void {
        for(int i=0;i<parent->childCount();++i){
            auto* row=parent->child(i);
            row->setData(0,Qt::UserRole+1,encoded);row->setData(0,Qt::UserRole+2,owner);
            row->setData(0,Qt::UserRole+3,"passive-"+row->data(0,Qt::UserRole+3).toString());
            row->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
            self(self,row);
        }
    };
    mark(mark,&pending);
    item->addChildren(pending.takeChildren());
    if(part)item->setData(0,Qt::UserRole+31,false);
    else item->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicatorWhenChildless);
}

void AssemblyWorkspaceWindow::edit_occurrence_history(QTreeWidgetItem* item) {
    if(!item||properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
    const auto owner=item->data(0,Qt::UserRole+2).toString().toStdString();
    const auto id=item->data(0,Qt::UserRole).toString();
    const auto role=item->data(0,Qt::UserRole+3).toString().mid(8);
    // Activation may have resolved a dissolved frame copy to its original.
    // Look up the same feature in the writable occurrence after the rebuild.
    if(!activate_occurrence_for_test(path)||workspace_.active_document_id()!=owner||
       workspace_.part_read_only(owner))return;
    const auto active_path=workspace_.active_occurrence_path();
    if(active_path.empty())return;
    if(const auto* source=workspace_.open_part(owner);source&&role!="part-body"&&role!="part-body-boolean") {
        const auto& doc=source->session.document();
        if(const auto* body=doc.body_owner_for_object(id.toStdString());body&&body->scope.id!=doc.body_history.active_body_id()){
            if(body->suppressed)return;
            const auto body_id=body->scope.id;activate_body(body_id);
            if(workspace_.open_part(owner)->session.document().body_history.active_body_id()!=body_id)return;
        }
    }
    QTreeWidgetItem* target=nullptr;
    for(QTreeWidgetItemIterator it(tree_);*it;++it) {
        auto* row=*it;
        if(row->data(0,Qt::UserRole+3)!=role||row->data(0,Qt::UserRole)!=id)continue;
        auto* parent=row;
        while(parent&&parent->data(0,Qt::UserRole+1).toString().isEmpty())parent=parent->parent();
        if(!parent||parent->data(0,Qt::UserRole+1).toString().toStdString()!=active_path)continue;
        target=row;
        break;
    }
    // Opening the editor rebuilds the Tree and reparents Skeleton rows.
    // No Qt iterator may remain registered during that operation.
    if(target)show_tree_item_properties(target);
}

} // namespace zima::app
