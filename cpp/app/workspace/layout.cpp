#include "../print_workspace.hpp"
#include "../model_tree.hpp"
#include <zima/ui/numeric_value_lock.hpp>
#include <zima/viewer/feature_ownership.hpp>
#include <zima/document/trajectory_point_release.hpp>
#include <zima/document/fem_presentation.hpp>
#include <zima/document/sheet_from_body.hpp>
#include <zima/workspace/sweep_point_operations.hpp>
#include <zima/workspace/assembly_cut_operations.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/workspace/assembly_history_operations.hpp>
#include <zima/workspace/opening_component_operations.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/edge_treatment_operations.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include "workspace_internal.hpp"
#include "family_table_access.hpp"
#include "status_operation_progress_bar.hpp"
#include "../wire_fem_workspace.hpp"
#include "../figures/part_figure.hpp"
#include <zima/document/figure_source.hpp>
#include "../cad_rain.hpp"
#include "../flexibility_motion_controller.hpp"
#include "../sketch_confirmation_controls.hpp"
#include "../feedback_header.hpp"
#include "../assembly_visibility_action.hpp"
#include "../activation_action.hpp"
#include <zima/ui/operation_elapsed.hpp>
#include "../work_plane_selection.hpp"
#include <zima/workspace/sheet_exchange_operations.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/workspace/sheet_transform_operations.hpp>
#include <zima/workspace/import_face_edit.hpp>
#include "../imported_face_editor.hpp"
#include <zima/workspace/mech_keyway_operations.hpp>
#include <zima/workspace/mech_v_pulley_operations.hpp>
#include "../sketch_external_reference_selection.hpp"
#include "tool_button_style.hpp"
#include "application_mode_selector.hpp"
#include "../document_kind_button_style.hpp"
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/sheet_state_operations.hpp>
#include <zima/document/general_surface.hpp>
#include "../tree_visibility.hpp"
#include "../mechanism_motion_controller.hpp"
#include "../authored_feature_wire.hpp"
#include <zima/ui/operation_activity.hpp>
#include <QShortcut>
#include <zima/sketcher/external_curve_center.hpp>
#include <zima/sketcher/equation_curve.hpp>

namespace zima::app {
using namespace workspace_detail;

namespace {

class EmptyWorkspaceBackground final : public QWidget {
public:
    EmptyWorkspaceBackground(QWidget* parent, std::function<bool()> empty)
        : QWidget(parent), empty_(std::move(empty)),
          wordmark_(application_wordmark(QColor("#808080"), true)) {}

protected:
    void paintEvent(QPaintEvent* event) override {
        QWidget::paintEvent(event);
        if (!empty_() || wordmark_.isNull()) return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.setOpacity(0.18);
        QSizeF size = wordmark_.size();
        size.scale(QSizeF(width() * 0.82, std::min(height() * 0.23, 180.0)), Qt::KeepAspectRatio);
        painter.drawImage(QRectF(QPointF((width() - size.width()) / 2,
                                         (height() - size.height()) / 2), size), wordmark_);
    }

private:
    std::function<bool()> empty_;
    QImage wordmark_;
};

class DocumentTabBar final : public QTabBar {
public:
    using QTabBar::QTabBar;
    std::function<void(QString,QPoint)> detach;
protected:
    void mousePressEvent(QMouseEvent* event) override {
        pressed_=event->button()==Qt::LeftButton?tabData(tabAt(event->pos())).toString():QString{};
        start_=event->globalPosition().toPoint();
        previous_=tabData(currentIndex()).toString();
        QTabBar::mousePressEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        const auto id=std::exchange(pressed_,QString{});
        const auto global=event->globalPosition().toPoint();
        const bool outside=!rect().adjusted(-12,-24,12,24).contains(event->pos());
        QTabBar::mouseReleaseEvent(event);
        if(id.isEmpty()||!outside||!detach||event->button()!=Qt::LeftButton||
                (global-start_).manhattanLength()<QApplication::startDragDistance())return;
        if(!previous_.isEmpty()&&id!=previous_)
            for(int i=0;i<count();++i)if(tabData(i).toString()==previous_){setCurrentIndex(i);break;}
        detach(id,global);
    }
private:
    QPoint start_;
    QString pressed_,previous_;
protected:
    void tabLayoutChange() override {
        QTabBar::tabLayoutChange();
        // Native tab styles reserve their own trailing padding in addition
        // to our slot margin. Measure the visible button against the tab,
        // giving it the same inset on the top, bottom and right.
        for(int index=0;index<count();++index) {
            auto* slot=tabButton(index,QTabBar::RightSide);
            auto* close=slot?slot->findChild<QPushButton*>("documentTabCloseButton"):nullptr;
            if(!close)continue;
            const auto tab=tabRect(index);
            const int inset=std::max(0,(tab.height()-close->height())/2);
            slot->move(tab.right()+1-inset-slot->width()+2,tab.top()+inset);
        }
    }
};

std::string sheet_profile_interaction_owner(
        const zima::document::PartDocument& document,
        const std::string& owner_id) {
    auto resolved_owner=owner_id;
    if(!document.find_container(resolved_owner)) {
        const auto sketch=std::ranges::find(document.sketches,owner_id,
            &zima::sketcher::Sketch::id);
        if(sketch!=document.sketches.end()&&
           document.find_container(sketch->owner_container_id))
            resolved_owner=sketch->owner_container_id;
    }
    const auto* child=document.find_container(resolved_owner);
    if(child&&!child->mechanics_binding().parent_id.empty())return child->mechanics_binding().parent_id;
    return resolved_owner;
}

} // namespace



void AssemblyWorkspaceWindow::create_layout() {
    auto* central = new EmptyWorkspaceBackground(this, [this] { return workspace_.size() == 0; });
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* documents=new DocumentTabBar(central);
    tabs_=documents;
    documents->detach=[this](const auto& id,const QPoint& at){detach_document(id,at);};
    tabs_->setObjectName("documentTabs");
    tabs_->setTabsClosable(false); // Explicit styled buttons below, independent of native tab-close painting.
    tabs_->setMovable(false);
    tabs_->setExpanding(false);
    tabs_->setUsesScrollButtons(true);
    tabs_->setIconSize(QSize(18, 18));
    document_splitter_ = new QSplitter(Qt::Horizontal, central);
    document_splitter_->setObjectName("documentSplitter");
    auto* history_tree = new zima::app::HistoryTreeWidget(document_splitter_);
    tree_ = history_tree;
    history_tree->reorder_enabled = [this](QTreeWidgetItem* item) { return tree_item_reorder_enabled(item); };
    history_tree->reorder_requested = [this](QTreeWidgetItem* item,const QString& before,bool commit) {
        return reorder_tree_item(item,before,commit);
    };
    history_tree->body_cursor_moved = [this](const QString& owner, std::size_t cursor) {
        auto* part = workspace_.open_part(workspace_.active_document_id());
        if (!part || !part_history_insertion_allowed()) return;
        if(!owner.isEmpty()) {
            const auto* body=part->session.document().body_history.find(owner.toStdString());
            if(!body || body->scope.id!=part->session.document().body_history.active_body_id())return;
        }
        workspace::HistoryCursorChange change;
        ui::OperationActivity::Scope activity(operation_activity_,tr("Pracuji…"));
        try {change=workspace::set_body_history_cursor(
            workspace_,kernel_,workspace_.active_document_id(),cursor,
            owner.toStdString());}
        catch(const std::exception& error) {
            report_operation_error(tr("Regenerace selhala"),tr(error.what()));return;
        }
        if(!change.changed)return;
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    };
    history_tree->history_cursor_moved = [this](std::size_t cursor) {
        auto* part = workspace_.open_part(workspace_.active_document_id());
        if (part == nullptr || !part_history_insertion_allowed()) return;
        workspace::HistoryCursorChange change;
        ui::OperationActivity::Scope activity(operation_activity_,tr("Pracuji…"));
        try {change=workspace::set_part_history_cursor(
            workspace_,workspace_.active_document_id(),kernel_,cursor);}
        catch(const std::exception& error) {
            report_operation_error(tr("Regenerace selhala"),tr(error.what()));return;
        }
        if (!change.changed) return;
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
    };
    history_tree->assembly_cursor_moved=[this](std::size_t cursor) {
        if(!part_history_insertion_allowed()||!workspace_.open_assembly(workspace_.active_document_id()))return;
        if(!workspace::set_assembly_history_cursor(workspace_,workspace_.active_document_id(),cursor))return;
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    };
    tree_->setObjectName("documentTree");
    auto tree_font = tree_->font();
    tree_font.setPixelSize(11);
    tree_->setFont(tree_font);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree_->setColumnCount(1);
    tree_->setItemDelegate(new ReferenceTreeDelegate(tree_));
    // Square icons retain their natural size; mixed Features use two slots.
    const int tree_icon_size=tree_->style()->pixelMetric(QStyle::PM_SmallIconSize,nullptr,tree_);
    tree_->setIconSize(QSize(2*tree_icon_size,tree_icon_size));
    tree_->setHeaderLabels({QString{}});
    tree_->setMinimumWidth(280);
    tree_->header()->setMinimumHeight(38);
    auto* document_tools=new QWidget(tree_->header());
    document_tools->setObjectName("treeDocumentTools");
    auto* document_tools_layout=new QHBoxLayout(document_tools);
    document_tools_layout->setContentsMargins(0,0,0,0);document_tools_layout->setSpacing(2);
    for(auto* action:{file_settings_action_,material_action_,parameters_action_,family_table_action_,relations_action_}) {
        auto* button=new QToolButton(document_tools);button->setDefaultAction(action);
        button->setObjectName("tree"+action->objectName());button->setAutoRaise(true);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);button->setIconSize(QSize(20,20));
        button->setFixedSize(30,32);button->setStyleSheet(command_button_style());
        document_tools_layout->addWidget(button);
    }
    document_tools->setGeometry(4,3,158,32);
    // Shared navigation follows the displayed Part, Assembly or Drawing.
    document_kind_button_ = new QToolButton(tree_->header());
    document_kind_button_->setObjectName("documentKindButton");
    document_kind_button_->setAutoRaise(true);
    document_kind_button_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    document_kind_button_->setStyleSheet(document_kind_button_style(QApplication::palette()));
    connect(document_kind_button_, &QToolButton::clicked, this,
        [this] { navigate_document_kind(); });
    tree_->setMouseTracking(true);
    viewer_ = new zima::viewer::MeshView;
    viewer_->set_container_selection_parent_provider([this](const auto& candidate)->std::optional<viewer::ContainerSelectionGroup> {
        if(properties_dialog_||!active_sketch_id_.empty())return {};
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        if(!part||candidate.instance_path!=workspace_.active_occurrence_path())return {};
        const auto& document=part->session.document();
        const auto owner=sheet_profile_interaction_owner(document,candidate.owner_id);
        const auto* child=document.find_container(owner);
        if(!child||child->sheet_profile_binding.parent_id.empty())return {};
        const auto* parent=document.find_container(child->sheet_profile_binding.parent_id);
        if(!parent||parent->suppressed||parent->feature_kind!=document::FeatureKind::SheetProfile)return {};
        return viewer::ContainerSelectionGroup{parent->id,child->id};
    });
    viewer_->set_sketch_hv_changed_callback([this]{refresh_sketch_hv_labels();});
    viewer_->set_container_preview_provider([this](const std::string& owner,const std::string& path) {
        // Whole-figure selection has only an occurrence identity. The
        // display packet already contains its complete Assembly transform.
        if(owner.empty()&&!path.empty())return figurePreviewWire(viewer_->mesh(),owner,path);
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        std::vector<zima::kernel::ViewerEdge> wire;
        try {
            if(const auto* object=active_render_object(owner))wire=render_object_wire(*object).edges;
            else if(const auto* condition=active_fem_condition(owner))wire=document::fem_condition_presentation(*condition,part->session.body_context_mesh()).edges;
            else if(part) {
                const auto* feature=part->session.document().find_container(owner);
                const auto& selection_owner=feature&&!feature->mechanics_binding().parent_id.empty()
                    ?feature->mechanics_binding().parent_id:owner;
                if (feature && feature->feature_kind==document::FeatureKind::ImportedStep &&
                    feature->imported_step.topology.empty() && document::figure::embedded(feature->imported_step.source_path)) {
                    // The View packet already includes both Body and occurrence placement.
                    return figurePreviewWire(viewer_->mesh(),owner,path);
                }
                wire=authored_feature_wire(part->session,selection_owner);
            }
            else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
                const auto& doc=assembly->session.document();
                if(const auto weld=std::ranges::find(doc.welds,owner,&zima::assembly::Weld::id);
                    weld!=doc.welds.end()&&doc.history_visible(owner)&&!weld->suppressed)
                    wire=workspace::weld_preview(*weld);
                else if(const auto* cut=doc.find_cut(owner);cut&&!cut->definition.suppressed) {
                    wire=cut->preview_wire;
                    std::erase_if(wire,[&](const auto& edge){return !zima::document::feature_material_wire_edge(cut->definition,edge);});
                }
            }
        }
        catch(const std::exception& error) {
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_FEATURE_PREVIEW"))
                std::fprintf(stderr,"Selection preview failed: %s\n",error.what());
            return wire;
        }
        if(!path.empty()) {
            const auto occurrence=zima::assembly::InstancePath::decode(path);
            for(auto& edge:wire)for(auto& point:edge.points)
                point=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),occurrence,point);
        }
        return wire;
    },[this](const std::string& owner,const std::string&) {
        if(active_render_object(owner)||active_fem_condition(owner))return true;
        if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
            if(const auto* body=part->session.document().body_history.find(owner);body&&body->derived_copy)return true;
            if(std::ranges::any_of(part->session.document().sketches,[&](const auto& sketch){return sketch.id==owner;}))return true;
            if(const auto* feature=part->session.document().find_container(owner)) {
                if (feature->feature_kind == document::FeatureKind::Feature &&
                    (feature->feature.type == document::FeatureType::Axis ||
                     feature->feature.type == document::FeatureType::Plane)) return false;
                if(authored_sketch_profile(*feature)||feature->feature_kind==document::FeatureKind::Feature||
                    feature->feature_kind==document::FeatureKind::DerivedCopy||feature->feature_kind==document::FeatureKind::Loft||
                    feature->feature_kind==document::FeatureKind::Flat||feature->feature_kind==document::FeatureKind::Bend||
                    feature->feature_kind==document::FeatureKind::LineBend||
                    feature->feature_kind==document::FeatureKind::SheetProfile||
                    feature->feature_kind==document::FeatureKind::MechKeyway||
                    feature->feature_kind==document::FeatureKind::MechVPulley||
                    feature->feature_kind==document::FeatureKind::MechGroove||
                    feature->feature_kind==document::FeatureKind::MechSpline||
                    feature->feature_kind==document::FeatureKind::MechGear||
                    feature->feature_kind==document::FeatureKind::SheetTransition||feature->feature_kind==document::FeatureKind::SheetTab||
                    feature->feature_kind==document::FeatureKind::Fillet||
                    feature->feature_kind==document::FeatureKind::Chamfer)return true;
            }
        }
        if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
            const auto& welds=assembly->session.document().welds;
            if(std::ranges::find(welds,owner,&zima::assembly::Weld::id)!=welds.end())return true;
            if(const auto* cut=assembly->session.document().find_cut(owner))
                return cut->definition.feature_kind != document::FeatureKind::Feature ||
                    (cut->definition.feature.type != document::FeatureType::Axis &&
                     cut->definition.feature.type != document::FeatureType::Plane);
        }
        return false;
    });
    viewer_->set_preserve_screen_position_on_resize(true);
    initialize_symbol_handles();
    viewer_->setObjectName("modelViewer");
    operation_activity_ = new ui::OperationActivity(this, viewer_);
    cad_rain_ = new CadRain(this,operation_activity_,[this]() -> QWidget* {
        if(properties_dialog_ || tree_edit_dialog_ || section_dialog_ || !active_sketch_id_.empty())return nullptr;
        if(active_preview_)return active_preview_->findChild<QWidget*>("dxfCanvas");
        if(active_browser_ || active_file_manager_ || active_render_page_ || !workspace_.size())return nullptr;
        return operation_activity_->view();
    });
    cad_rain_->configure(application_settings_.cad_rain,std::chrono::minutes(application_settings_.cad_rain_minutes));
    auto calculation_execution = std::make_shared<std::unique_ptr<workspace::CalculationExecutionScope>>();
    operation_activity_->started = [this,calculation_execution] {
        *calculation_execution = std::make_unique<workspace::CalculationExecutionScope>(
            [this](auto task) { run_background_task(std::move(task), viewer_); });
    };
    operation_activity_->finished = [calculation_execution] { calculation_execution->reset(); };
    auto confirmations=std::make_shared<std::map<QWidget*,std::shared_ptr<workspace::ModelingConfirmation>>>();
    operation_activity_->submit_properties=[this,confirmations](QWidget* widget,const auto& submit) {
        auto* dialog=dynamic_cast<ui::PropertiesSubWindow*>(widget);
        if(!dialog||widget!=properties_dialog_||
                (!workspace_.open_part(workspace_.active_document_id())&&
                 !workspace_.open_assembly(workspace_.active_document_id())))return submit();
        auto [entry,inserted]=confirmations->try_emplace(widget,std::make_shared<workspace::ModelingConfirmation>());
        if(inserted)connect(widget,&QObject::destroyed,this,[confirmations,widget]{confirmations->erase(widget);});
        const auto confirmation=entry->second;
        workspace::ModelingConfirmationAttempt attempt(*confirmation,workspace_,workspace_.active_document_id());
        bool accepted{};
        try {accepted=submit();}
        catch(...) {if(!attempt.failed()){confirmation->clear();throw;}}
        if(attempt.failed()) {
            dialog->show_submission_error(tr("Calculation failed: %1\nPress OK again to save this unchanged definition as unresolved, or Cancel to discard it.")
                .arg(tr(confirmation->failure().c_str())));
            return false;
        }
        confirmation->clear();
        return accepted;
    };
    viewer_->set_origin_visibility_filter([this](const auto& reference) {
        // Visibility is read-only. Mutable lookup would install a new session
        // edit interceptor for every axis, point and plane in every frame.
        if (reference.instance_path.empty() ||
            !std::as_const(workspace_).open_assembly(workspace_.displayed_document_id())) return true;
        if (component_placement_dialog_ &&
            reference.instance_path == properties_dialog_instance_path_) return true;
        if (visible_occurrence_origin_paths_.contains(reference.instance_path) ||
            shown_occurrence_origin_paths_.contains(reference.instance_path) ||
            (reference.instance_path == workspace_.active_occurrence_path() &&
             visible_local_origin_ids_.contains(reference.owner_id))) return true;
        return false;
    },[this] {
        return !component_placement_dialog_ && visible_occurrence_origin_paths_.empty() &&
            shown_occurrence_origin_paths_.empty() && visible_local_origin_ids_.empty() &&
            std::as_const(workspace_).open_assembly(workspace_.displayed_document_id())!=nullptr;
    });
    viewer_->set_selection_contract({zima::viewer::CandidateKind::Dimension,
                                     zima::viewer::CandidateKind::Occurrence});
    viewer_->set_confirmation_callback([this](const auto& candidate) {
        if(WireFemWorkspace::confirm(*this,candidate,false))return;
        if(!properties_dialog_&&active_render_object(candidate.owner_id)){select_render_object(candidate.owner_id,false);return;}
        if(!properties_dialog_&&active_fem_condition(candidate.owner_id)){select_fem_condition(candidate.owner_id,false);return;}
        if(accept_relation_dimension(candidate))return;
        if(accept_family_reference(candidate))return;
        if(accept_tolerance(candidate)||accept_measurement(candidate))return;
        if(section_confirmation(candidate))return;
        if (!properties_dialog_ && candidate.kind==zima::viewer::CandidateKind::Vertex &&
            candidate.semantic_key=="origin:point" && candidate.instance_path==selected_component_origin_path_) return;
        // The purple origin is a drag control, not a replacement reference.
        if (component_placement_dialog_ && candidate.kind == zima::viewer::CandidateKind::Vertex &&
            candidate.semantic_key == "origin:point" && candidate.instance_path == properties_dialog_instance_path_ &&
            candidate.owner_id == component_placement_dialog_->pending_value().source_document_id + ":origin") return;
        if (local_origin_selection_active_) {
            toggle_local_origin_visibility(candidate);
            return;
        }
        if (auto* color_dialog = dynamic_cast<AppearanceDialog*>(properties_dialog_);
            color_dialog != nullptr) {
            color_dialog->select_face(candidate);
            return;
        }

        if(accept_placement_branch(candidate))return;
        if (curve_axis_dialog_ != nullptr && pending_curve_axis_index_) {
            accept_curve_axis_reference(candidate);
            return;
        }
        if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
            candidate.semantic_key.starts_with("parameter:")) {
            construction_dimension_object_id_ = candidate.owner_id;
            state_->setText(tr(
                "Kóta parametru byla vybrána. Dvojklik otevře editaci hodnoty."));
            return;
        }
        if (construction_reference_dialog_ != nullptr &&
            pending_construction_reference_index_) {
            accept_construction_reference(candidate, true);
            return;
        }
        if (component_placement_dialog_ != nullptr &&
            pending_component_placement_index_) {
            accept_component_placement_reference(candidate);
            return;
        }
        if (feature_reference_pick_) {auto pick=feature_reference_pick_;pick(candidate);return;}
        if (shaft_thread_dialog_ != nullptr && shaft_thread_dialog_->active_reference()>=0) {
            accept_shaft_thread_reference(candidate);return;
        }
        if (extrusion_target_dialog_ != nullptr) {
            accept_extrusion_target(candidate);
            return;
        }
        if(sheet_profile_target_dialog_!=nullptr) {
            accept_sheet_profile_target(candidate);
            return;
        }
        if (primitive_reference_dialog_ != nullptr &&
            pending_primitive_reference_index_) {
            accept_primitive_reference(candidate,true);
            return;
        }
        if (shell_face_selection_active_) {
            accept_shell_face(candidate);
            return;
        }
        if (drill_point_face_selection_active_) {
            accept_drill_point_face(candidate);
            return;
        }
        if (edge_treatment_selection_) {
            accept_edge_treatment(candidate);
            return;
        }
        if (normal_view_selection_active_) {
            accept_normal_view_reference(candidate);
            return;
        }
        if (orientation_dialog_ != nullptr) {
            accept_orientation_reference(candidate);
            return;
        }
        if (sketch_external_reference_active_) {
            accept_sketch_external_reference(candidate);
            return;
        }
        if (sketch_rectangle_axis_selecting_) {
            accept_sketch_rectangle_axis(candidate);
            return;
        }
        if (sketch_corner_fillet_active_) {
            accept_sketch_corner_fillet_segment(candidate);
            return;
        }
        if (sketch_coincident_active_) {
            accept_sketch_coincident_point(candidate);
            return;
        }
        if (sketch_midpoint_active_) {
            accept_sketch_midpoint_selection(candidate);
            return;
        }
        if (sketch_symmetric_active_) {
            accept_sketch_symmetric_selection(candidate);
            return;
        }
        if (sketch_concentric_active_) {
            accept_sketch_concentric_selection(candidate);
            return;
        }
        if (sketch_tangent_active_) {
            accept_sketch_tangent_selection(candidate);
            return;
        }
        if (sketch_common_tangent_active_) {
            accept_sketch_common_tangent_selection(candidate);
            return;
        }
        if (sketch_segment_pair_active_) {
            accept_sketch_segment_pair(candidate);
            return;
        }
        if (sketch_universal_dimension_active_) {
            accept_sketch_universal_dimension(candidate);
            return;
        }
        if (pending_sketch_dimension_ &&
            ((pending_sketch_dimension_->kind ==
                    zima::sketcher::DimensionKind::Distance &&
              !pending_sketch_dimension_->geometry_id.empty() &&
              pending_sketch_dimension_->second_geometry_id.empty()) ||
             pending_sketch_dimension_->kind ==
                    zima::sketcher::DimensionKind::AngleThreePoint)) {
            // A first segment is still only a provisional length dimension.
            // A second line candidate must reach the unified dimension state
            // machine so it can replace that preview with an angular one.
            accept_sketch_point_dimension(candidate);
            return;
        }
        if (sketch_point_dimension_active_) {
            accept_sketch_point_dimension(candidate);
            return;
        }
        if (sketch_line_pair_dimension_active_) {
            accept_sketch_line_pair_dimension(candidate);
            return;
        }
        if (sketch_offset_dialog_) {
            if(candidate.owner_id==active_sketch_id_ && sketch_offset_dialog_->entering_reference()) {
                for(const std::string prefix:{"segment:","circle:","arc:","ellipse:","elliptical_arc:","bspline:"})
                    if(candidate.semantic_key.starts_with(prefix)) {sketch_offset_dialog_->set_source(candidate.semantic_key.substr(prefix.size()));break;}
            }
            return;
        }
        if (sketch_mirror_active_) {
            if (sketch_mirror_selecting_sources_) {
                accept_sketch_mirror_source(candidate);
            } else {
                accept_sketch_mirror_axis(candidate);
            }
            return;
        }
        // Ordinary confirmation owns exactly one current candidate. Clear
        // every geometry-specific latch before interpreting the new one;
        // otherwise selecting a Dimension/Constraint after a Segment left
        // the old Segment active even though the Tree showed the relation.
        // That stale latch also kept commands such as Horizontal and Length
        // enabled and could apply them to geometry that was no longer the
        // confirmed viewer candidate.
        if(candidate.kind==zima::viewer::CandidateKind::Symbol && (candidate.owner_id==active_sketch_id_||
            (active_sketch_id_.empty()&&candidate.instance_path==workspace_.active_occurrence_path()))) {
            select_symbol(candidate.semantic_key.substr(7));return;
        }
        if(candidate.kind==zima::viewer::CandidateKind::TemplateImage && candidate.owner_id==active_sketch_id_) {
            select_template_image(candidate.semantic_key.substr(15));return;
        }
        if(candidate.kind==zima::viewer::CandidateKind::TemplateRegion && candidate.owner_id==active_sketch_id_) {
            select_template_region(candidate.semantic_key.substr(14));return;
        }
        const bool additive_sketch_selection =
            QApplication::keyboardModifiers().testFlag(Qt::ControlModifier) &&
            candidate.owner_id == active_sketch_id_ &&
            (candidate.kind == zima::viewer::CandidateKind::SketchSegment ||
             candidate.kind == zima::viewer::CandidateKind::SketchCurve ||
             candidate.kind == zima::viewer::CandidateKind::SketchText ||
             candidate.kind == zima::viewer::CandidateKind::SketchPoint ||
             candidate.kind ==
                 zima::viewer::CandidateKind::SketchExternalReference);
        const auto previous_sketch_selection = selected_sketch_geometry_ids_;
        clear_selected_sketch_geometry();
        if (additive_sketch_selection) {
            selected_sketch_geometry_ids_ = previous_sketch_selection;
        }
        if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
            candidate.owner_id == active_sketch_id_ &&
            (candidate.semantic_key.starts_with("dimension:") ||
             candidate.semantic_key.starts_with("corner_dimension:"))) {
            const auto dimension_id = QString::fromStdString(
                candidate.semantic_key.substr(
                    candidate.semantic_key.starts_with("dimension:") ? 10 : 17));
            const auto semantic_key = candidate.semantic_key;
            tree_->clearSelection();
            QTreeWidgetItemIterator iterator(tree_);
            while (*iterator != nullptr) {
                auto* item = *iterator;
                if (item->data(0, Qt::UserRole + 3).toString() ==
                        QStringLiteral("part-sketch-dimension") &&
                    item->data(0, Qt::UserRole).toString() == dimension_id) {
                    item->setSelected(true);
                    tree_->setCurrentItem(item);
                    tree_->scrollToItem(item);
                    break;
                }
                ++iterator;
            }
            // Selecting the Tree item emits itemSelectionChanged and normally
            // restores this candidate through synchronize_tree_selection().
            // Keep the View selection deterministic even when the item was
            // already current and Qt therefore emits no selection signal.
            viewer_->confirm_reference(active_sketch_id_,
                semantic_key, candidate.instance_path,
                zima::viewer::CandidateKind::Dimension);
            state_->setText(tr("Vybrána kóta skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchConstraint &&
            candidate.owner_id == active_sketch_id_ &&
            candidate.semantic_key.starts_with("constraint:")) {
            const auto constraint_id = QString::fromStdString(
                candidate.semantic_key.substr(11));
            tree_->clearSelection();
            QTreeWidgetItemIterator iterator(tree_);
            while (*iterator != nullptr) {
                auto* item = *iterator;
                if (item->data(0, Qt::UserRole + 3).toString() ==
                        QStringLiteral("part-sketch-constraint") &&
                    item->data(0, Qt::UserRole).toString() == constraint_id) {
                    item->setSelected(true);
                    tree_->setCurrentItem(item);
                    tree_->scrollToItem(item);
                    break;
                }
                ++iterator;
            }
            viewer_->confirm_reference(active_sketch_id_,
                "constraint:" + constraint_id.toStdString(), candidate.instance_path,
                zima::viewer::CandidateKind::SketchConstraint);
            state_->setText(tr("Vybrána vazba skici."));
        } else if (candidate.kind ==
                       zima::viewer::CandidateKind::SketchConstraint &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("fixed:")) {
            selected_sketch_point_id_ = candidate.semantic_key.substr(6);
            tree_->clearSelection();
            QTreeWidgetItemIterator iterator(tree_);
            while (*iterator != nullptr) {
                auto* item = *iterator;
                if (item->data(0, Qt::UserRole + 3).toString() ==
                        QStringLiteral("sketch-geometry") &&
                    item->data(0, Qt::UserRole).toString() ==
                        QString::fromStdString(selected_sketch_point_id_)) {
                    item->setSelected(true);
                    tree_->setCurrentItem(item);
                    tree_->scrollToItem(item);
                    break;
                }
                ++iterator;
            }
            sketch_fix_point_action_->setEnabled(true);
            state_->setText(tr("Vybrán fixovaný bod skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::Occurrence) {
            select_occurrence(candidate.instance_path,viewer_->confirmation_modifiers().testFlag(Qt::ControlModifier));
        } else if (candidate.kind == zima::viewer::CandidateKind::Container ||
                (!properties_dialog_&&active_sketch_id_.empty()&&
                 candidate.instance_path==workspace_.active_occurrence_path()&&
                 workspace_.open_part(workspace_.active_document_id())&&
                 (candidate.kind==viewer::CandidateKind::Face||candidate.kind==viewer::CandidateKind::Edge||
                  candidate.kind==viewer::CandidateKind::Vertex))) {
            // Original profile references retain their authored Sketch ID.
            // Ordinary View selection belongs to its modeling feature; direct
            // Tree-child selection and command reference entry keep that ID.
            auto owner_id=candidate.owner_id;
            // A type filter removes the whole-container offer, not the
            // ordinary View/Tree ownership contract. Resolve the same authored
            // owner used by the unfiltered picker before selecting its row.
            if(candidate.kind==viewer::CandidateKind::Face) {
                kernel::FaceReference face{candidate.owner_id,candidate.semantic_key,candidate.instance_path};
                if(candidate.geometry==viewer::CandidateGeometry::Display&&
                        candidate.geometry_index<viewer_->mesh().triangle_references.size())
                    face=viewer_->mesh().triangle_references[candidate.geometry_index];
                owner_id=viewer::visible_face_owner(face);
            } else if(candidate.kind==viewer::CandidateKind::Edge) {
                if(const auto edge=viewer_->candidate_edge(candidate);edge&&!edge->display_owner_id.empty())
                    owner_id=edge->display_owner_id;
            } else if(candidate.kind==viewer::CandidateKind::Vertex) {
                if(const auto point=viewer_->candidate_point(candidate);point&&!point->display_owner_id.empty())
                    owner_id=point->display_owner_id;
            }
            if(active_sketch_id_.empty()) {
                if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
                    const auto& document=part->session.document();
                    const auto sketch=std::ranges::find(document.sketches,owner_id,&sketcher::Sketch::id);
                    if(sketch!=document.sketches.end())if(const auto* owner=document.find_container(sketch->owner_container_id);
                        owner&&(owner->feature_kind==document::FeatureKind::Sketch||
                            (owner->feature_kind==document::FeatureKind::Feature&&owner->feature.uses_sketch())))
                        owner_id=owner->id;
                    owner_id=sheet_profile_interaction_owner(document,owner_id);
                } else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
                    const auto& document=assembly->session.document();
                    const auto sketch=std::ranges::find(document.sketches,owner_id,&sketcher::Sketch::id);
                    if(sketch!=document.sketches.end())if(const auto* cut=document.find_cut(sketch->owner_container_id))
                        owner_id=cut->definition.id;
                }
            }
            if(candidate.kind==viewer::CandidateKind::Container)select_container(owner_id);
            else {
                // Synchronize the owning row without replacing an explicitly
                // filtered face/edge/point by the whole feature. Commands may
                // consume that exact confirmed support as their preselection.
                const QSignalBlocker tree_signals(tree_);
                select_container(owner_id);
                if(tree_->currentItem())tree_->scrollToItem(tree_->currentItem());
            }
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchSegment &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("segment:")) {
            selected_sketch_segment_id_ = candidate.semantic_key.substr(8);
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_.clear();
            selected_sketch_point_id_.clear();
            sketch_horizontal_action_->setEnabled(true);
            sketch_vertical_action_->setEnabled(true);
            sketch_dimension_action_->setEnabled(true);
            sketch_dimension_x_action_->setEnabled(true);
            sketch_dimension_y_action_->setEnabled(true);
            sketch_angle_dimension_action_->setEnabled(true);
            sketch_fix_point_action_->setEnabled(false);
            state_->setText(tr("Vybrána úsečka skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchCurve &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("circle:")) {
            selected_sketch_circle_id_ = candidate.semantic_key.substr(7);
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_.clear();
            selected_sketch_segment_id_.clear();
            selected_sketch_point_id_.clear();
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(true);
            sketch_dimension_x_action_->setEnabled(false);
            sketch_dimension_y_action_->setEnabled(false);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_fix_point_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(true);
            sketch_diameter_dimension_action_->setEnabled(true);
            state_->setText(tr("Vybrána kružnice skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchCurve &&
                   candidate.owner_id == active_sketch_id_ &&
                   (candidate.semantic_key.starts_with("arc:") ||
                    candidate.semantic_key.starts_with("corner_radius:"))) {
            selected_sketch_segment_id_.clear();
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_ = candidate.semantic_key.substr(
                candidate.semantic_key.starts_with("arc:") ? 4 : 14);
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_.clear();
            selected_sketch_point_id_.clear();
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(true);
            sketch_dimension_x_action_->setEnabled(false);
            sketch_dimension_y_action_->setEnabled(false);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_fix_point_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(true);
            sketch_diameter_dimension_action_->setEnabled(true);
            state_->setText(tr("Vybrán oblouk skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchCurve &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("ellipse:")) {
            selected_sketch_segment_id_.clear();
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_ = candidate.semantic_key.substr(8);
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_.clear();
            selected_sketch_point_id_.clear();
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(true);
            sketch_dimension_x_action_->setEnabled(false);
            sketch_dimension_y_action_->setEnabled(false);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(false);
            sketch_diameter_dimension_action_->setEnabled(false);
            sketch_ellipse_major_dimension_action_->setEnabled(true);
            sketch_ellipse_minor_dimension_action_->setEnabled(true);
            sketch_ellipse_rotation_dimension_action_->setEnabled(true);
            sketch_fix_point_action_->setEnabled(false);
            state_->setText(tr("Vybrána elipsa skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchCurve &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("elliptical_arc:")) {
            selected_sketch_segment_id_.clear();
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_ = candidate.semantic_key.substr(15);
            selected_sketch_bspline_id_.clear();
            selected_sketch_point_id_.clear();
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(false);
            sketch_dimension_x_action_->setEnabled(false);
            sketch_dimension_y_action_->setEnabled(false);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(false);
            sketch_diameter_dimension_action_->setEnabled(false);
            sketch_ellipse_major_dimension_action_->setEnabled(false);
            sketch_ellipse_minor_dimension_action_->setEnabled(false);
            sketch_ellipse_rotation_dimension_action_->setEnabled(false);
            sketch_fix_point_action_->setEnabled(false);
            state_->setText(tr("Vybrán eliptický oblouk skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchCurve &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("bspline:")) {
            selected_sketch_segment_id_.clear();
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_ = candidate.semantic_key.substr(8);
            selected_sketch_point_id_.clear();
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(false);
            sketch_dimension_x_action_->setEnabled(false);
            sketch_dimension_y_action_->setEnabled(false);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(false);
            sketch_diameter_dimension_action_->setEnabled(false);
            sketch_fix_point_action_->setEnabled(false);
            state_->setText(tr("Vybrána B-spline skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchText &&
                   candidate.owner_id == active_sketch_id_) {
            const auto text_id = sketch_text_id_from_key(candidate.semantic_key);
            if (!text_id) return;
            selected_sketch_segment_id_.clear();
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_.clear();
            selected_sketch_point_id_.clear();
            selected_sketch_text_id_ = *text_id;
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(false);
            sketch_dimension_x_action_->setEnabled(false);
            sketch_dimension_y_action_->setEnabled(false);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(false);
            sketch_diameter_dimension_action_->setEnabled(false);
            sketch_fix_point_action_->setEnabled(false);
            state_->setText(tr("Vybrán text skici."));
        } else if (candidate.kind ==
                       zima::viewer::CandidateKind::SketchExternalReference &&
                   candidate.owner_id == active_sketch_id_) {
            auto reference_id = sketch_external_reference_selection_id_from_key(
                candidate.semantic_key);
            if(reference_id)if(const auto source=zima::sketcher::external_center_source(*reference_id))reference_id=std::string(*source);
            if (!reference_id) return;
            selected_sketch_segment_id_.clear();
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_.clear();
            selected_sketch_text_id_.clear();
            selected_sketch_point_id_.clear();
            selected_sketch_external_reference_id_ = *reference_id;
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(false);
            sketch_dimension_x_action_->setEnabled(false);
            sketch_dimension_y_action_->setEnabled(false);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(false);
            sketch_diameter_dimension_action_->setEnabled(false);
            sketch_fix_point_action_->setEnabled(false);
            state_->setText(tr("Vybrána externí reference skici."));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchPoint &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("point:")) {
            selected_sketch_point_id_ = candidate.semantic_key.substr(6);
            selected_sketch_segment_id_.clear();
            selected_sketch_circle_id_.clear();
            selected_sketch_arc_id_.clear();
            selected_sketch_ellipse_id_.clear();
            selected_sketch_elliptical_arc_id_.clear();
            selected_sketch_bspline_id_.clear();
            sketch_horizontal_action_->setEnabled(false);
            sketch_vertical_action_->setEnabled(false);
            sketch_dimension_action_->setEnabled(true);
            sketch_dimension_x_action_->setEnabled(true);
            sketch_dimension_y_action_->setEnabled(true);
            sketch_angle_dimension_action_->setEnabled(false);
            sketch_radius_dimension_action_->setEnabled(false);
            sketch_diameter_dimension_action_->setEnabled(false);
            sketch_fix_point_action_->setEnabled(true);
            state_->setText(tr("Vybrán bod skici."));
        }
        if (candidate.owner_id == active_sketch_id_ &&
            (candidate.kind == zima::viewer::CandidateKind::SketchSegment ||
             candidate.kind == zima::viewer::CandidateKind::SketchCurve ||
             candidate.kind == zima::viewer::CandidateKind::SketchText ||
             candidate.kind == zima::viewer::CandidateKind::SketchPoint ||
             candidate.kind ==
                 zima::viewer::CandidateKind::SketchExternalReference)) {
            const std::string selected_id =
                !selected_sketch_segment_id_.empty() ? selected_sketch_segment_id_
                : !selected_sketch_circle_id_.empty() ? selected_sketch_circle_id_
                : !selected_sketch_arc_id_.empty() ? selected_sketch_arc_id_
                : !selected_sketch_ellipse_id_.empty() ? selected_sketch_ellipse_id_
                : !selected_sketch_elliptical_arc_id_.empty()
                    ? selected_sketch_elliptical_arc_id_
                : !selected_sketch_bspline_id_.empty() ? selected_sketch_bspline_id_
                : !selected_sketch_text_id_.empty() ? selected_sketch_text_id_
                : !selected_sketch_external_reference_id_.empty()
                    ? selected_sketch_external_reference_id_
                : selected_sketch_point_id_;
            if (!selected_id.empty()) {
                // View confirmation already owns this selection. Do not let the
                // intermediate empty Tree state erase it or its geometry IDs.
                const QSignalBlocker tree_signals(tree_);
                if (additive_sketch_selection) {
                    if (!selected_sketch_geometry_ids_.erase(selected_id)) {
                        selected_sketch_geometry_ids_.insert(selected_id);
                    }
                } else {
                    selected_sketch_geometry_ids_ = {selected_id};
                    tree_->clearSelection();
                }
                QTreeWidgetItemIterator iterator(tree_);
                while (*iterator != nullptr) {
                    auto* item = *iterator;
                    const auto role = item->data(0, Qt::UserRole + 3).toString();
                    if ((role == QStringLiteral("sketch-geometry") ||
                         role == QStringLiteral("sketch-external-reference")) &&
                        item->data(0, Qt::UserRole).toString() ==
                            QString::fromStdString(selected_id)) {
                        item->setSelected(
                            selected_sketch_geometry_ids_.contains(selected_id));
                        tree_->setCurrentItem(item);
                        tree_->scrollToItem(item);
                        break;
                    }
                    ++iterator;
                }
            }
        }
        const bool sketch_tools_available = !active_sketch_id_.empty();
        for (auto* action : {
                 sketch_horizontal_action_, sketch_vertical_action_,
                 sketch_universal_dimension_action_, sketch_dimension_action_,
                 sketch_dimension_x_action_,
                 sketch_dimension_y_action_, sketch_point_line_dimension_action_,
                 sketch_symmetric_dimension_action_,
                 sketch_three_point_angle_dimension_action_,
                 sketch_angle_dimension_action_}) {
            action->setEnabled(sketch_tools_available);
        }
        sketch_trim_action_->setEnabled(!active_sketch_id_.empty());
        sketch_mirror_action_->setEnabled(
            !active_sketch_id_.empty() && !sketch_mirror_active_);
        sketch_offset_action_->setEnabled(!active_sketch_id_.empty() && !properties_dialog_);
    });
    viewer_->set_empty_confirmation_callback([this] {
        if(WireFemWorkspace::clear_selection(*this))return;
        if(mass_properties_dialog_){viewer_->confirm_origin(mass_properties_dialog_->property("centroidOriginId").toString().toStdString(),properties_dialog_instance_path_);return;}
        if(!tolerance_dialog_.isNull()||measurement_dialog_){tree_->clearSelection();return;}
        assembly_dimension_path_.clear();update_assembly_dimension_visibility();
        clear_selected_sketch_geometry();
        viewer_->set_feature_selected_edges({});
        tree_->clearSelection();
        tree_->setCurrentItem(nullptr);
        if (properties_dialog_ == nullptr &&
            !construction_dimension_object_id_.empty()) {
            construction_dimension_object_id_.clear();
            preserve_view_on_refresh_ = true;
            refresh_scene();
        }
    });
    viewer_->set_dimension_lock_query([this](const auto& reference){return parameter_value_locked(reference.owner_id,reference.semantic_key);});
    viewer_->set_object_frame_provider([this](const zima::kernel::ViewerMesh& mesh,bool complete_native_frames){
        const auto prepare=[&](bool reuse_native) {
        std::map<zima::kernel::ObjectEnvelopeKey,zima::kernel::ModelEnvelope> frames;
        std::set<zima::kernel::ObjectEnvelopeKey> changed_frames;
        bool completed=false;
        const auto id=workspace_.active_document_id();
        // A complete, unmodified native root has no active Part frame aliases,
        // including while a nested Assembly is writable.
        if(reuse_native&&workspace_.open_assembly(id))
            return mesh.annotation_frames;
        if(const auto* part=workspace_.open_part(id)) {
            completed=workspace_.active_occurrence_path().empty();
            frames=completed?zima::document::part_annotation_envelopes(part->session.document(),mesh,&changed_frames):zima::document::part_annotation_frames(part->session.document());
        }
        if(!workspace_.active_occurrence_path().empty()) {
            const auto path=zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
            std::map<zima::kernel::ObjectEnvelopeKey,zima::kernel::ModelEnvelope> placed;
            for(const auto& [key,value]:frames){auto frame=value;const auto point=[&](auto p){return workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,p);};const auto origin=point(frame.origin);for(auto& axis:frame.axes)axis=zima::kernel::dimension_sub(point(zima::kernel::dimension_add(frame.origin,axis)),origin);frame.origin=origin;placed[{key.first,workspace_.active_occurrence_path()}]=frame;}frames=std::move(placed);
        }
        if(!workspace_.active_occurrence_path().empty())if(const auto* part=workspace_.open_part(id)){
            if(reuse_native) {
                // The native publisher has just evaluated these exact samples.
                // Passive native frames keep their completed bounds. Always
                // reset authored active frames, even with identical axes: the
                // native bounds may include a rotated source envelope or Body
                // accumulation that this active-document path replaces.
                auto native=mesh.annotation_frames;
                std::set<kernel::ObjectEnvelopeKey> changed;
                for(const auto& [key,frame]:frames) {
                    native[key]=frame;changed.insert(key);
                }
                frames=zima::kernel::object_envelopes(mesh,std::move(native),&changed);
            } else frames=zima::kernel::object_envelopes(mesh,std::move(frames));
            completed=true;
            const auto alias=[&](const std::string& source,const std::string& owner){const auto found=frames.find({source,workspace_.active_occurrence_path()});if(found!=frames.end()&&found->second.valid){frames[{owner,workspace_.active_occurrence_path()}]=found->second;changed_frames.insert({owner,workspace_.active_occurrence_path()});}};
            for(const auto& c:part->session.document().history)alias(c.feature_id,c.id);
            for(const auto& c:part->session.document().constructions)alias(c.entity_id,c.id);
        }
        return zima::kernel::object_envelopes(mesh,std::move(frames),completed?&changed_frames:nullptr);
        };
        const bool reuse=complete_native_frames&&!qEnvironmentVariableIsSet("ZIMA_DISABLE_NATIVE_FRAME_REUSE");
        auto actual=prepare(reuse);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_OBJECT_ENVELOPE_PUBLICATION")) {
            const auto expected=zima::kernel::object_envelopes(mesh,prepare(false));
            if(actual!=expected)throw std::runtime_error("Completed object envelopes differ from full repeated preparation");
        }
        return actual;
    },true);
    for(QWidget* target:{static_cast<QWidget*>(tree_),static_cast<QWidget*>(viewer_)}) {
        auto* copy=new QShortcut(QKeySequence::Copy,target);
        copy->setObjectName("copyOpeningShortcut");copy->setContext(Qt::WidgetShortcut);
        connect(copy,&QShortcut::activated,this,[this,target] {
            copy_selected_opening(target==viewer_);
        });
        auto* paste=new QShortcut(QKeySequence::Paste,target);
        paste->setObjectName("pasteOpeningShortcut");paste->setContext(Qt::WidgetShortcut);
        connect(paste,&QShortcut::activated,this,&AssemblyWorkspaceWindow::paste_copied_opening);
    }
    viewer_->set_dimension_layout_resolver([this](const auto& reference)->std::optional<zima::kernel::DimensionLayout>{
        if (reference.instance_path==workspace_.active_occurrence_path())
            if (const auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(properties_dialog_))
                if (const auto layout=dialog->pending_dimension_layout(reference)) return layout;
        if (reference.instance_path==workspace_.active_occurrence_path())
            if (const auto* dialog=dynamic_cast<SketchPropertiesDialog*>(properties_dialog_))
                if (const auto layout=dialog->pending_dimension_layout(reference)) return layout;
        if(reference.owner_id==active_sketch_id_ &&
           ((!universal_corner_radius_dimension_id_.empty() && reference.semantic_key=="corner_dimension:"+universal_corner_radius_dimension_id_) ||
            (!pending_corner_radius_dimension_id_.empty() && reference.semantic_key=="corner_dimension:"+pending_corner_radius_dimension_id_)))
            return universal_dimension_layout_;
        if(const auto* sketch=active_sketch();sketch && reference.owner_id==sketch->id)
            if(const auto* layout=zima::kernel::find_dimension_layout(sketch->dimension_layouts,reference))return *layout;
        for(const auto& state:workspace_.documents()) {
            const std::vector<zima::kernel::DimensionLayoutEntry>* entries=nullptr;
            if(const auto* part=std::get_if<zima::workspace::PartState>(&state))entries=&part->session.document().dimension_layouts;
            if(const auto* assembly=std::get_if<zima::workspace::AssemblyState>(&state))entries=&assembly->session.document().dimension_layouts;
            const std::vector<zima::sketcher::Sketch>* sketches=nullptr;
            if(const auto* part=std::get_if<zima::workspace::PartState>(&state))sketches=&part->session.document().sketches;
            if(const auto* assembly=std::get_if<zima::workspace::AssemblyState>(&state))sketches=&assembly->session.document().sketches;
            if(sketches)for(const auto& sketch:*sketches)if(const auto* layout=zima::kernel::find_dimension_layout(sketch.dimension_layouts,reference))return *layout;
            if(entries)if(const auto* layout=zima::kernel::find_dimension_layout(*entries,reference))return *layout;
        }
        // Bend's endpoint annotations already have a deliberate outside-arc
        // witness offset. The ordinary whole-object envelope would replace it,
        // including for a zero-length coordinate dimension. Explicit user
        // layouts above retain precedence.
        const auto key="dimension:"+reference.owner_id;
        const bool start_offset=reference.semantic_key==key+":position:first"||reference.semantic_key==key+":position:last";
        const bool end_offset=reference.semantic_key==key+":difference:first"||reference.semantic_key==key+":difference:last";
        // A new Bend's end sketch exists only in the live preview. Preserve
        // its outside-arc witnesses just as for the saved end sketch below.
        if(end_offset && primitive_origin_preview_mesh_ &&
           reference.instance_path==workspace_.active_occurrence_path() &&
           std::ranges::any_of(primitive_origin_preview_mesh_->dimensions,[&](const auto& dimension) {
               return dimension.reference.owner_id==reference.owner_id &&
                      dimension.reference.semantic_key==reference.semantic_key;
           }))return zima::kernel::DimensionLayout{};
        if(start_offset||end_offset)for(const auto& state:workspace_.documents())
            if(const auto* part=std::get_if<zima::workspace::PartState>(&state)) {
                const auto& document=part->session.document();
                if(start_offset)for(const auto& sketch:document.sketches)if(sketch.id==reference.owner_id)
                    if(const auto* owner=document.find_container(sketch.owner_container_id);
                        owner&&owner->feature_kind==zima::document::FeatureKind::Bend)return zima::kernel::DimensionLayout{};
                if(end_offset)for(const auto& feature:document.history)
                    if(feature.feature_kind==zima::document::FeatureKind::Bend&&!feature.bend.auxiliary_sketches[1].empty()&&
                        zima::sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[1]).id==reference.owner_id)
                        return zima::kernel::DimensionLayout{};
            }
        if(active_sketch_id_.empty())return zima::kernel::DimensionLayout{0,8.0,0,0};
        return {};
    });
    viewer_->set_dimension_layout_commit([this](const auto& reference,auto layout){commit_dimension_layout(reference,layout);});
    viewer_->set_context_menu_callback(
        [this](const auto& candidate, const QPoint& global_position) {
            if(!properties_dialog_)if(const auto* object=active_render_object(candidate.owner_id)) {
                const auto id=object->id;const auto kind=object->kind;QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                QAction* view=nullptr;if(kind==document::RenderObjectKind::Camera){view=menu.addAction(resource_icon("view-perspective"),tr("View from camera"));view->setObjectName("renderViewFromCameraAction");}
                const auto* selected=menu.exec(global_position);if(selected==properties)show_render_object_properties(kind,id);else if(selected==remove)remove_render_object(id);
                else if(view&&selected==view)if(const auto* camera=active_render_object(id))view_from_render_camera(*camera);return;
            }
            if(!properties_dialog_)if(const auto* condition=active_fem_condition(candidate.owner_id)) {
                const auto id=condition->id;const auto kind=condition->kind;QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected=menu.exec(global_position);if(selected==properties)show_fem_condition_properties(kind,id);else if(selected==remove)remove_fem_condition(id);return;
            }
            if(section_dialog_&&section_dialog_->isVisible())return;
            std::string context_owner_id=candidate.owner_id;
            if(candidate.kind==zima::viewer::CandidateKind::Container)
                if(const auto* part=workspace_.open_part(
                        workspace_.active_document_id()))
                    context_owner_id=sheet_profile_interaction_owner(
                        part->session.document(),context_owner_id);
            if (candidate.kind==viewer::CandidateKind::Dimension&&
                workspace_.part_read_only(workspace_.active_document_id()))return;
            if (!part_element_context_menu_enabled(context_owner_id)) return;
            if(candidate.kind==zima::viewer::CandidateKind::Symbol && !properties_dialog_) {
                const auto id=candidate.semantic_key.substr(7);QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                if(active_sketch_id_.empty())if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
                    remove->setEnabled(!workspace::mech_keyway_symbol_owner(part->session.document(),id));
                if(candidate.owner_id==active_sketch_id_)if(auto* explode=findChild<QAction*>("explodeSketchSymbolAction")) {
                    explode->setText(tr("Rozložit symbol"));explode->setData(QString::fromStdString(id));menu.insertAction(remove,explode);
                }
                const auto* chosen=menu.exec(global_position);if(chosen==properties)show_symbol_properties(id);else if(chosen==remove)remove_symbol(id);return;
            }
            if(candidate.kind==zima::viewer::CandidateKind::TemplateImage && !properties_dialog_) {
                const auto id=candidate.semantic_key.substr(15);QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* chosen=menu.exec(global_position);if(chosen==properties)show_template_image_properties(id);else if(chosen==remove)remove_template_image(id);return;
            }
            if(candidate.kind==zima::viewer::CandidateKind::TemplateRegion && !properties_dialog_) {
                const auto id=candidate.semantic_key.substr(14);QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* chosen=menu.exec(global_position);if(chosen==properties)show_template_region_properties(id);else if(chosen==remove)remove_template_region(id);return;
            }
            if (edge_treatment_selection_ || shell_face_selection_active_ ||
                drill_point_face_selection_active_ ||
                extrusion_target_dialog_ != nullptr ||
                sketch_external_reference_active_ || sketch_trim_active_ ||
                sketch_offset_dialog_ || sketch_mirror_active_ || sketch_coincident_active_ ||
                sketch_midpoint_active_ || sketch_symmetric_active_ ||
                sketch_concentric_active_ || sketch_tangent_active_ ||
                sketch_common_tangent_active_ ||
                sketch_segment_pair_active_ || sketch_point_dimension_active_ ||
                sketch_universal_dimension_active_) return;
            if(candidate.kind==zima::viewer::CandidateKind::Dimension && !properties_dialog_ && active_sketch_id_.empty()) {
                QMenu menu(this);auto* presentation=menu.addAction(resource_icon("properties"),tr("Vlastnosti kóty…"));
                presentation->setObjectName("dimensionLayoutPropertiesAction");
                auto* value=menu.addAction(resource_icon("edit"),tr("Upravit hodnotu…"));
                auto* lock=menu.addAction(zima::ui::value_lock_icon(!parameter_value_locked(candidate.owner_id,candidate.semantic_key).value_or(false)),parameter_value_locked(candidate.owner_id,candidate.semantic_key).value_or(false)?tr("Odemknout hodnotu"):tr("Zamknout hodnotu"));
                const auto* chosen=menu.exec(global_position);
                if(chosen==presentation)show_dimension_layout_properties(candidate);
                else if(chosen==value)edit_dimension_inline(candidate);
                else if(chosen==lock)toggle_parameter_value_lock(candidate.owner_id,candidate.semantic_key);
                return;
            }
            if(candidate.kind==zima::viewer::CandidateKind::Dimension && candidate.semantic_key.starts_with("placement-reference:")) {
                QMenu menu(this);auto* lock=menu.addAction(zima::ui::value_lock_icon(!parameter_value_locked(candidate.owner_id,candidate.semantic_key).value_or(false)),parameter_value_locked(candidate.owner_id,candidate.semantic_key).value_or(false)?tr("Odemknout hodnotu"):tr("Zamknout hodnotu"));
                if(menu.exec(global_position)==lock)toggle_parameter_value_lock(candidate.owner_id,candidate.semantic_key);return;
            }
            if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
                candidate.semantic_key.starts_with("dimension:")) {
                const auto dimension_id = candidate.semantic_key.substr(10);
                const auto* sketch = active_sketch();
                const auto existing = sketch == nullptr
                    ? std::vector<zima::sketcher::SketchDimension>::const_iterator{}
                    : std::find_if(sketch->dimensions.begin(), sketch->dimensions.end(),
                        [&](const auto& value) { return value.id == dimension_id; });
                if (sketch == nullptr || existing == sketch->dimensions.end()) return;
                const bool locked = existing->locked;
                QMenu menu(this);
                auto* lock = menu.addAction(zima::ui::value_lock_icon(!locked),
                    locked ? tr("Odemknout rozměr") : tr("Zamknout rozměr"));
                lock->setEnabled(existing->driving);
                menu.addSeparator();
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                menu.addSeparator();
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* chosen = menu.exec(global_position);
                if (chosen == lock) {
                    if (mutate_active_sketch([&](auto& target) {
                            const auto found = std::find_if(
                                target.dimensions.begin(), target.dimensions.end(),
                                [&](const auto& value) {
                                    return value.id == dimension_id;
                                });
                            if (found != target.dimensions.end()) {
                                found->locked = !locked;
                            }
                        })) {
                        preserve_view_on_refresh_ = true;
                        refresh_tabs();
                        refresh_scene();
                    }
                } else if (chosen == properties) {
                    show_sketch_dimension_properties(
                        candidate.owner_id, dimension_id);
                } else if (chosen == remove) {
                    remove_sketch_relation(
                        candidate.owner_id, dimension_id, true);
                }
                return;
            }
            if ((candidate.kind == zima::viewer::CandidateKind::SketchPoint ||
                 candidate.kind == zima::viewer::CandidateKind::SketchSegment ||
                 candidate.kind == zima::viewer::CandidateKind::SketchCurve) &&
                candidate.owner_id == active_sketch_id_) {
                const auto separator = candidate.semantic_key.find(':');
                if (separator == std::string::npos) return;
                const auto geometry_id = candidate.semantic_key.substr(separator + 1);
                const auto* sketch = active_sketch();
                if (sketch == nullptr) return;
                std::optional<bool> construction;
                const auto point = std::find_if(sketch->points.begin(), sketch->points.end(),
                    [&](const auto& value) { return value.id == geometry_id; });
                if (point != sketch->points.end()) construction = point->construction;
                const auto inspect = [&](const auto& values) {
                    const auto found = std::find_if(values.begin(), values.end(),
                        [&](const auto& value) { return value.id == geometry_id; });
                    if (found != values.end()) construction = found->construction;
                };
                inspect(sketch->segments); inspect(sketch->circles);
                inspect(sketch->arcs); inspect(sketch->ellipses);
                inspect(sketch->elliptical_arcs); inspect(sketch->bsplines);
                if (!construction) return;
                QMenu menu(this);
                auto* properties=candidate.semantic_key.starts_with("bspline:")?menu.addAction(resource_icon("properties"),tr("Vlastnosti…")):nullptr;
                if(point!=sketch->points.end()) {
                    std::vector<std::string> curves;
                    for(const auto& spline:sketch->bsplines) {
                        if(spline.interpolating&&!sketch->bspline_properties_read_only(spline.id)&&
                           std::ranges::find(spline.control_point_ids,geometry_id)!=spline.control_point_ids.end())
                            curves.push_back(spline.id);
                    }
                    int index=0;
                    for(const auto& id:curves) {
                        auto label=tr("Edit tangent");
                        if(curves.size()>1)label+=QStringLiteral(" (%1)").arg(++index);
                        auto* tangent=menu.addAction(resource_icon("sketch-spline"),label);
                        tangent->setObjectName("editSplineTangentAction");
                        tangent->setEnabled(!sketcher::has_circular_spline_tangent(*sketch,id,geometry_id));
                        connect(tangent,&QAction::triggered,this,[this,id,geometry_id]{edit_spline_handle(id,geometry_id);});
                    }
                }
                append_sketch_geometry_role_actions(menu,*sketch,geometry_id);
                if(properties)properties->setEnabled(menu.property("sketchRoleSelectionCount").toInt()<=1);
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* chosen = menu.exec(global_position);
                if(properties && chosen==properties) {
                    show_sketch_bspline_properties(active_sketch_id_,geometry_id);
                } else if (chosen == remove) {
                    if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchPoint) {
                        selected_sketch_point_id_ = geometry_id;
                    } else if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchSegment) {
                        selected_sketch_segment_id_ = geometry_id;
                    } else if (candidate.semantic_key.starts_with("circle:")) {
                        selected_sketch_circle_id_ = geometry_id;
                    } else if (candidate.semantic_key.starts_with("arc:")) {
                        selected_sketch_arc_id_ = geometry_id;
                    } else if (candidate.semantic_key.starts_with("ellipse:")) {
                        selected_sketch_ellipse_id_ = geometry_id;
                    } else if (candidate.semantic_key.starts_with("elliptical_arc:")) {
                        selected_sketch_elliptical_arc_id_ = geometry_id;
                    } else if (candidate.semantic_key.starts_with("bspline:")) {
                        selected_sketch_bspline_id_ = geometry_id;
                    }
                    static_cast<void>(delete_selected_sketch_geometry());
                }
                return;
            }
            if (candidate.kind ==
                    zima::viewer::CandidateKind::SketchExternalReference &&
                candidate.owner_id == active_sketch_id_) {
                auto reference_id = sketch_external_reference_selection_id_from_key(
                    candidate.semantic_key);
                if(reference_id)if(const auto source=zima::sketcher::external_center_source(*reference_id))reference_id=std::string(*source);
                if (!reference_id) return;
                selected_sketch_external_reference_id_ = *reference_id;
                QMenu menu(this);
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                if (menu.exec(global_position) == remove) {
                    static_cast<void>(delete_selected_sketch_geometry());
                }
                return;
            }
            if (candidate.kind == zima::viewer::CandidateKind::SketchText &&
                candidate.owner_id == active_sketch_id_) {
                const auto text_id = sketch_text_id_from_key(candidate.semantic_key);
                if (!text_id) return;
                selected_sketch_text_id_ = *text_id;
                QMenu menu(this);
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti"));
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* chosen = menu.exec(global_position);
                if (chosen == properties) {
                    show_sketch_text_properties(active_sketch_id_, *text_id);
                } else if (chosen == remove) {
                    static_cast<void>(delete_selected_sketch_geometry());
                }
                return;
            }
            if (candidate.kind ==
                    zima::viewer::CandidateKind::SketchConstraint &&
                candidate.owner_id == active_sketch_id_) {
                if (candidate.semantic_key.starts_with("constraint:")) {
                    QMenu menu(this);
                    auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit vazbu"));
                    if (menu.exec(global_position) == remove) {
                        remove_sketch_relation(active_sketch_id_,
                            candidate.semantic_key.substr(11), false);
                    }
                    return;
                }
                if (candidate.semantic_key.starts_with("fixed:")) {
                    const auto point_id = candidate.semantic_key.substr(6);
                    QMenu menu(this);
                    auto* release = menu.addAction(tr("Uvolnit bod"));
                    if (menu.exec(global_position) == release) {
                        try {
                            if (mutate_active_sketch([&](auto& sketch) {
                                    sketch.set_point_fixed(point_id, false);
                                })) {
                                preserve_view_on_refresh_ = true;
                                refresh_tabs();
                                refresh_scene();
                            }
                        } catch (const std::exception& error) {
                            state_->setText(QObject::tr(error.what()));
                        }
                    }
                    return;
                }
            }
            const auto find_container_item = [this, &candidate](const std::string& owner_id) {
                QTreeWidgetItemIterator iterator(tree_);
                while (*iterator != nullptr) {
                    auto* item = *iterator;
                    const auto role = item->data(0, Qt::UserRole + 3).toString();
                    if (item->data(0, Qt::UserRole).toString() ==
                            QString::fromStdString(owner_id) &&
                        item->data(0, Qt::UserRole + 1).toString().toStdString() == candidate.instance_path &&
                        (role == QStringLiteral("part-container") ||
                         role == QStringLiteral("part-body") ||
                         role == QStringLiteral("part-body-boolean") ||
                         role == QStringLiteral("part-construction") ||
                         role == QStringLiteral("assembly-construction") ||
                         role == QStringLiteral("part-sketch") ||
                         role == QStringLiteral("assembly-sketch") ||
                         role == QStringLiteral("assembly-weld") || role == QStringLiteral("assembly-cut") || role == QStringLiteral("assembly-sketch-container"))) {
                        return item;
                    }
                    ++iterator;
                }
                return static_cast<QTreeWidgetItem*>(nullptr);
            };
            if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
                candidate.semantic_key.starts_with("parameter:")) {
                QMenu menu(this);
                const auto locked=parameter_value_locked(candidate.owner_id,candidate.semantic_key);
                QAction* lock=locked?menu.addAction(zima::ui::value_lock_icon(!*locked),*locked?tr("Odemknout hodnotu"):tr("Zamknout hodnotu")):nullptr;
                auto* edit = menu.addAction(resource_icon("edit"),tr("Upravit hodnotu"));edit->setEnabled(!locked.value_or(false));
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti"));
                const auto* selected = menu.exec(global_position);
                if(lock && selected==lock){toggle_parameter_value_lock(candidate.owner_id,candidate.semantic_key);return;}
                if (selected != edit && selected != properties) return;
                if (selected == edit) {
                    edit_dimension_inline(candidate);
                    return;
                }
                if (auto* item = find_container_item(candidate.owner_id)) {
                    construction_dimension_object_id_ = candidate.owner_id;
                    show_tree_item_properties(item);
                }
                return;
            }
            if (candidate.kind == zima::viewer::CandidateKind::Container) {
                auto* item = find_container_item(context_owner_id);
                if (item == nullptr) return;
                // A confirmed View target is one exact object, even if an
                // unrelated Tree multi-selection was previously active.
                tree_->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect);
                if(tree_context_menu_)tree_context_menu_(item,
                    tree_->viewport()->mapFromGlobal(global_position));
                return;
            }
            if (candidate.kind != zima::viewer::CandidateKind::Occurrence) return;
            show_component_context_menu(candidate.instance_path, global_position);
    });
    viewer_->set_world_click_callback([this](const auto& origin, const auto& direction) {
        if(measurement_dialog_)return false;
        if(symbol_anchor_) {
            if(const auto* sketch=active_sketch())if(const auto point=sketch->intersect_ray(origin,direction))symbol_anchor_((*point)[0],(*point)[1]);
            return true;
        }
        if(template_region_ray(origin,direction,true))return true;
        auto [local_origin, local_direction] =
            active_part_local_ray(origin, direction);
        if (const auto alignment=sketch_point_alignment(local_origin,local_direction)) {
            std::tie(local_origin,local_direction)=active_sketch()->normal_ray(alignment->position[0],alignment->position[1]);
            pending_sketch_snap_geometry_id_=alignment->point_id;
            pending_sketch_snap_kind_=alignment->kind;
        }
        if (sketch_common_tangent_active_) {
            const auto* sketch = active_sketch();
            sketch_pointer_position_ = sketch == nullptr
                ? std::nullopt
                : sketch->intersect_ray(local_origin, local_direction);
        }
        if (accept_sketch_universal_dimension_ray(
                local_origin, local_direction)) return true;
        if (accept_sketch_dimension_placement_ray(
                local_origin, local_direction)) return true;
        if (template_image_ray(local_origin, local_direction)) return true;
        if (accept_sketch_text_ray(local_origin, local_direction)) return true;
        if (accept_sketch_point_ray(local_origin, local_direction)) return true;
        if (accept_sketch_segment_ray(local_origin, local_direction)) return true;
        if (accept_sketch_rectangle_ray(local_origin, local_direction)) return true;
        if (accept_sketch_slot_ray(local_origin, local_direction)) return true;
        if (accept_sketch_polygon_ray(local_origin, local_direction)) return true;
        if (accept_sketch_circle_ray(local_origin, local_direction)) return true;
        if (accept_sketch_arc_ray(local_origin, local_direction)) return true;
        if (accept_sketch_ellipse_ray(local_origin, local_direction)) return true;
        if (accept_sketch_elliptical_arc_ray(local_origin, local_direction)) return true;
        return accept_sketch_bspline_ray(local_origin, local_direction);
    });
    viewer_->set_world_pointer_callback([this](const auto& origin, const auto& direction) {
        if(measurement_dialog_)return;
        if(template_region_ray(origin,direction,false))return;
        if(feature_reference_pick_&&properties_dialog_&&properties_dialog_->objectName()=="mechanismDefinitionDialog") {
            const auto& offered=viewer_->offered_candidate();
            state_->setText(offered?mechanism_reference_hover_label(*offered):tr("Vyberte…"));
        }else if ((pending_primitive_reference_index_ ||
                pending_construction_reference_index_ || pending_component_placement_index_) &&
            viewer_->offered_candidate()) {
            const auto label = placement_reference_hover_label(
                *viewer_->offered_candidate());
            if (!label.isEmpty()) state_->setText(label);
        } else if(pending_component_placement_index_) {
            state_->setText(pending_component_placement_component_side_
                ?tr("Vyberte referenci na tomto dílu."):tr("Vyberte cílovou referenci."));
        }
        // Hover identifies only the exact edge under the cursor. The complete
        // logical treatment route becomes cyan only after confirmation; do
        // not add a second, weaker route-wide hover overlay.
        if (edge_treatment_selection_) {
            viewer_->set_feature_hover_edges({});
            edge_treatment_hover_seed_.reset();
        } else {
            edge_treatment_hover_seed_.reset();

        }
        const auto pointer=viewer_->last_pointer_position();
        const std::array pointer_position{pointer.x(),pointer.y()};
        const bool pointer_moved=!sketch_inference_pointer_position_||
            *sketch_inference_pointer_position_!=pointer_position;
        // RMB inference selection belongs to the current cursor location.
        // Mouse release and a programmatic preview refresh at that same pixel
        // must not discard it; an actual pointer move deliberately does.
        if (!sketch_inference_cycle_refresh_&&pointer_moved) {
            sketch_segment_inference_cycle_ = 0;
            sketch_skip_candidate_snap_ = false;
            sketch_endpoint_inference_cycle_ = false;
        }
        sketch_inference_pointer_position_=pointer_position;
        sketch_inference_cycle_refresh_ = false;
        auto [local_origin, local_direction] =
            active_part_local_ray(origin, direction);
        if (sketch_common_tangent_active_) {
            const auto* sketch = active_sketch();
            sketch_pointer_position_ = sketch == nullptr
                ? std::nullopt
                : sketch->intersect_ray(local_origin, local_direction);
        }
        std::optional<SketchCandidateSnap> cursor_snap;
        if (sketch_universal_dimension_active_ &&
            (universal_pending_dimension_ ||
             !universal_corner_radius_dimension_id_.empty())) {
            if (const auto* sketch = active_sketch()) {
                const auto cursor = sketch->intersect_ray(
                    local_origin, local_direction);
                const bool changed = cursor != universal_dimension_cursor_;
                universal_dimension_cursor_ = cursor;
                if (changed) {
                    preserve_view_on_refresh_ = true;
                    refresh_scene();
                }
            }
        }
        if (pending_sketch_dimension_ || !pending_corner_radius_dimension_id_.empty() ||
            (sketch_point_dimension_active_ &&
             !pending_point_dimension_second_id_.empty())) {
            if (const auto* sketch = active_sketch()) {
                const auto cursor =
                    sketch->intersect_ray(local_origin, local_direction);
                const bool changed = cursor.has_value() !=
                        pending_point_dimension_cursor_.has_value() ||
                    (cursor && pending_point_dimension_cursor_ &&
                     (std::abs((*cursor)[0] -
                                   (*pending_point_dimension_cursor_)[0]) > 1.0e-9 ||
                      std::abs((*cursor)[1] -
                                   (*pending_point_dimension_cursor_)[1]) > 1.0e-9));
                pending_point_dimension_cursor_ = cursor;
                if (changed) {
                    preserve_view_on_refresh_ = true;
                    refresh_scene();
                }
            }
        }
        if (!sketch_skip_candidate_snap_) {
            if (const auto candidate = viewer_->hovered_candidate()) {
            if (const auto snapped = sketch_candidate_snap_ray(
                    *candidate, local_origin, local_direction)) {
                cursor_snap = *snapped;
                local_origin = snapped->origin;
                local_direction = snapped->direction;
            }
            }
        }
        if (!cursor_snap) if (const auto alignment=sketch_point_alignment(local_origin,local_direction)) {
            std::tie(local_origin,local_direction)=active_sketch()->normal_ray(alignment->position[0],alignment->position[1]);
            cursor_snap=SketchCandidateSnap{local_origin,local_direction,alignment->point_id,alignment->kind};
        }
        viewer_->set_sketch_relation_highlights({});
        preview_sketch_segment_ray(local_origin, local_direction);
        preview_sketch_rectangle_ray(local_origin, local_direction);
        const auto slot_inference=preview_sketch_slot_ray(local_origin,local_direction,cursor_snap.has_value());
        if(slot_inference&&!slot_inference->symmetry_axis_id.empty())cursor_snap.reset();
        preview_sketch_polygon_ray(local_origin, local_direction);
        preview_sketch_circle_ray(local_origin, local_direction);
        std::optional<SketchSegmentInference> chord;
        if(sketch_three_point_arc_&&pending_three_point_arc_[0]&&!pending_three_point_arc_[1]) {
            if(const auto* active=active_sketch())if(const auto p=active->intersect_ray(local_origin,local_direction)) {
                chord=inferred_arc_chord(*p,cursor_snap?cursor_snap->support_geometry_id:std::string{},
                    cursor_snap?cursor_snap->relation:std::nullopt);
                if(chord->kind)std::tie(local_origin,local_direction)=active->normal_ray(chord->position[0],chord->position[1]);
            }
        }
        preview_sketch_arc_ray(local_origin, local_direction);
        preview_sketch_ellipse_ray(local_origin, local_direction);
        preview_sketch_elliptical_arc_ray(local_origin, local_direction);
        preview_sketch_bspline_ray(local_origin, local_direction);
        const bool placement_tool = sketch_point_active_ || sketch_segment_active_ ||
            sketch_rectangle_active_ || sketch_slot_active_ || sketch_polygon_active_ ||
            sketch_circle_active_ || sketch_arc_active_ ||
            sketch_ellipse_active_ || sketch_elliptical_arc_active_ ||
            sketch_bspline_active_ || bool(template_image_anchor_);
        if (!placement_tool) {
            viewer_->set_sketch_cursor(std::nullopt);
    viewer_->set_sketch_relation_highlights({});
            return;
        }
        const auto* sketch = active_sketch();
        auto cursor = sketch == nullptr ? std::optional<std::array<double, 2>>{}
                                        : sketch->intersect_ray(
                                              local_origin, local_direction);
        bool related = cursor_snap.has_value();
        std::set<std::string> relation_support_ids;
        if (cursor_snap) {
            const auto& support=cursor_snap->support_geometry_id;
            const auto separator=support.find("||");
            if(separator==std::string::npos)relation_support_ids.insert(support);
            else {
                relation_support_ids.insert(support.substr(0,separator));
                relation_support_ids.insert(support.substr(separator+2));
            }
        }

        std::string label;
        if(cursor_snap&&cursor_snap->support_geometry_id=="sketch_preview_keypoint")label="K";
        else if (cursor_snap && cursor_snap->relation) {
            if (cursor_snap->support_geometry_id.starts_with("sketch_keypoint:")) {
                label = "K";
            } else {
                switch (*cursor_snap->relation) {
                case zima::sketcher::ConstraintKind::Coincident:
                    // Native points merge; external points retain a binding.
                    label = std::ranges::any_of(sketch->external_references, [&](const auto& reference) {
                        return reference.id == cursor_snap->support_geometry_id && !reference.broken &&
                            zima::sketcher::is_external_point_kind(reference.kind);
                    }) ? "C" : "";
                    break;
                case zima::sketcher::ConstraintKind::Midpoint:
                case zima::sketcher::ConstraintKind::MidpointOnLine:
                    label = "M";
                    break;
                case zima::sketcher::ConstraintKind::PointOnCircle:
                    label = "C";
                    break;
                case zima::sketcher::ConstraintKind::PointOnLine:
                    label = cursor_snap->support_geometry_id.find("||") != std::string::npos ? "CC" : "C";
                    break;
                case zima::sketcher::ConstraintKind::Horizontal: label="H";break;
                case zima::sketcher::ConstraintKind::Vertical: label="V";break;
                default: label = "K"; break;
                }
            }
        }
        if(chord&&chord->kind) {
            related=true;
            if(!chord->symmetry_axis_id.empty())relation_support_ids.insert(chord->symmetry_axis_id);
            label+=*chord->kind==sketcher::ConstraintKind::Symmetric?"S":
                *chord->kind==sketcher::ConstraintKind::Horizontal?"H":"V";
        }
        if (cursor && sketch_segment_active_ && pending_segment_start_ &&
            !cursor_snap) {
            const auto inference = inferred_sketch_segment_end(*cursor);
            *cursor = inference.position;
            for (const auto& id : {inference.reference_point_id,inference.equal_length_reference_id,
                    inference.symmetry_axis_id,inference.tangent_reference_id,inference.perpendicular_reference_id,
                    inference.parallel_reference_id,inference.midpoint_line_reference_id})
                if (!id.empty()) relation_support_ids.insert(id);

            related = inference.kind.has_value() ||
                !inference.reference_point_id.empty() ||
                !inference.equal_length_reference_id.empty() ||
                !inference.symmetry_axis_id.empty() ||
                !inference.tangent_reference_id.empty() ||
                !inference.perpendicular_reference_id.empty() ||
                !inference.parallel_reference_id.empty() ||
                !inference.midpoint_line_reference_id.empty();
            if (inference.kind == zima::sketcher::ConstraintKind::Horizontal)
                label = "H";
            else if (inference.kind == zima::sketcher::ConstraintKind::Vertical)
                label = "V";
            else if (!inference.midpoint_line_reference_id.empty()) label = "M";
            // Other segment inferences draw their own marker at the actual
            // relation anchor in preview_sketch_segment_ray().  K is reserved
            // exclusively for a real characteristic-point candidate and must
            // never be used as a generic fallback for T, perpendicular,
            // parallel, equal-length or symmetry inference.
            else label.clear();
        }
        if(cursor&&slot_inference&&!cursor_snap) {
            // The preview publishes its actual local endpoint; do not recover
            // it from transformed display edges or calculate inference twice.
            *cursor=slot_inference->position;
            related=slot_inference->kind.has_value()||!slot_inference->symmetry_axis_id.empty();
            // The preview owns the H/V/S marker at its centre line.
            label.clear();
        }
        if (cursor && sketch_arc_active_ && pending_arc_center_ &&
            pending_arc_start_) {
            const double radius = std::hypot(
                (*pending_arc_start_)[0] - (*pending_arc_center_)[0],
                (*pending_arc_start_)[1] - (*pending_arc_center_)[1]);
            const double dx = (*cursor)[0] - (*pending_arc_center_)[0];
            const double dy = (*cursor)[1] - (*pending_arc_center_)[1];
            const double length = std::hypot(dx, dy);
            if (radius > 1.0e-12 && length > 1.0e-12) {
                *cursor = {
                    (*pending_arc_center_)[0] + radius * dx / length,
                    (*pending_arc_center_)[1] + radius * dy / length};
            }
        }
        if (cursor && sketch_ellipse_active_ && pending_ellipse_center_ &&
            pending_ellipse_major_) {
            if (const auto minor = projected_ellipse_minor(
                    *pending_ellipse_center_, *pending_ellipse_major_,
                    *cursor)) {
                *cursor = *minor;
            }
        }
        if (cursor && sketch_elliptical_arc_active_ &&
            pending_elliptical_arc_center_ && pending_elliptical_arc_major_ &&
            !pending_elliptical_arc_minor_ &&
            !(cursor_snap && cursor_snap->support_geometry_id.starts_with(
                "sketch_keypoint:"))) {
            if (const auto minor = projected_ellipse_minor(
                    *pending_elliptical_arc_center_,
                    *pending_elliptical_arc_major_, *cursor)) {
                *cursor = *minor;
            }
        }
        if (cursor && sketch_elliptical_arc_active_ &&
            pending_elliptical_arc_center_ && pending_elliptical_arc_major_ &&
            pending_elliptical_arc_minor_ &&
            !(cursor_snap && cursor_snap->support_geometry_id.starts_with(
                "sketch_keypoint:"))) {
            if (const auto projected = projected_ellipse_position(
                    *pending_elliptical_arc_center_,
                    *pending_elliptical_arc_major_,
                    *pending_elliptical_arc_minor_, *cursor)) {
                *cursor = projected->position;
            }
        }
        if (cursor && sketch_circle_active_ && pending_circle_center_) {
            const auto tangent = inferred_sketch_circle_tangent(*cursor);
            if (tangent) {
                // TC is a geometric snap, not only an annotation: show the
                // cursor at the exact perpendicular contact that is also used
                // by preview and commit. Do not concatenate lower-priority C
                // or equal-radius inference labels into the contact marker.
                *cursor = tangent->contact;
                label = "C T";
                related = true;
                relation_support_ids.insert(tangent->support_id);
            } else if (const auto equal=inferred_sketch_circle_radius(*cursor)) {
                relation_support_ids.insert(equal->second);
            }
        }
        if(cursor&&sketch_rectangle_active_&&pending_rectangle_corner_&&pending_rectangle_axis_id_.empty()) {
            if(const auto snap=inferred_sketch_rectangle_midpoint_snap(*cursor);
                snap&&std::ranges::any_of(snap->constraints,[](const auto& c){return c.corner_contact;})) {
                *cursor=snap->opposite;label.clear();related=true;
                for(const auto& c:snap->constraints)if(c.corner_contact)relation_support_ids.insert(c.axis_id);
            }
        }
        if(cursor&&sketch_segment_active_&&pending_segment_start_&&
           !(sketch_polyline_active_&&sketch_polyline_arc_mode_)) {
            const auto& preview=viewer_->transient_edges();
            if(!preview.empty()&&preview.front().points.size()==2)
                if(const auto endpoint=sketch->intersect_ray(preview.front().points.back(),local_direction)) {
                    // The segment preview already resolved the exact contact
                    // and publishes its complete C/T/H/V marker. A second
                    // cursor C at the raw curve projection creates two apparent
                    // states while the segment is held at its tangent contact.
                    *cursor=*endpoint;label.clear();
                }
        }
        const std::vector<std::string> support_keys(relation_support_ids.begin(),relation_support_ids.end());
        for (const auto& support : support_keys) {
            if (const auto curve=sketch_keypoint_curve_id(support)) relation_support_ids.insert(*curve);
            const auto separator=support.find("||");
            if (separator!=std::string::npos) {
                relation_support_ids.insert(support.substr(0,separator));
                relation_support_ids.insert(support.substr(separator+2));
            }
        }
        std::set<zima::viewer::EdgeKey> relation_keys;
        const auto add_reference=[&](const auto& ref) {
            if (ref.owner_id!=active_sketch_id_) return;
            for (const auto& id : relation_support_ids)
                if (ref.semantic_key==id || ref.semantic_key.ends_with(":"+id))
                    relation_keys.insert({ref.owner_id,ref.semantic_key,ref.instance_path});
        };
        for (const auto& edge : viewer_->mesh().edges) add_reference(edge.reference);
        for (const auto& point : viewer_->mesh().points) add_reference(point.reference);
        for (const auto& axis : viewer_->mesh().axes) add_reference(axis.reference);
        viewer_->set_sketch_relation_highlights(std::move(relation_keys));
        viewer_->set_sketch_cursor(
            cursor && sketch ? std::optional{sketch->world_point((*cursor)[0], (*cursor)[1])}
                             : std::nullopt,
            related, std::move(label));
    });
    viewer_->set_command_gesture_callbacks(
        [this](const auto& candidate, const auto& origin, const auto& direction) {
            const auto [local_origin, local_direction] =
                active_part_local_ray(origin, direction);
            if (!sketch_trim_active_ && !sketch_skip_candidate_snap_ && candidate &&
                accept_sketch_external_snap(
                    *candidate, local_origin, local_direction)) return true;
            return begin_sketch_trim_gesture(
                candidate, local_origin, local_direction);
        },
        [this](const auto& origin, const auto& direction) {
            const auto [local_origin, local_direction] =
                active_part_local_ray(origin, direction);
            update_sketch_trim_gesture(local_origin, local_direction);
        },
        [this] { end_sketch_trim_gesture(); });
    viewer_->set_short_middle_click_callback([this] {
        if(WireFemWorkspace::stop_pick(*this))return true;
        if(orientation_dialog_){orientation_dialog_->end_entry();viewer_->clear_selection();return true;}
        if(auto* relations=dynamic_cast<RelationsDialog*>(properties_dialog_)){relations->end_entry();viewer_->clear_selection();return true;}
        if(auto* family=dynamic_cast<FamilyTableDialog*>(properties_dialog_)){family->end_entry();viewer_->clear_selection();return true;}
        if(sketch_offset_dialog_){sketch_offset_dialog_->end_entry();return true;}
        if(end_tolerance_entry())return true;
        if(measurement_dialog_){measurement_dialog_->end_entry();return true;}
        if(auto* dialog=dynamic_cast<AppearanceDialog*>(properties_dialog_)){dialog->end_entry();viewer_->clear_selection();return true;}
        if(template_region_picking_){cancel_sketch_segment();preserve_view_on_refresh_=true;refresh_scene();return true;}
        if(sketch_external_reference_active_&&sketch_external_intersection_active_)
            return cancel_current_sketch_step(false);
        if (finish_active_reference_selection()) return true;
        if (finish_parameter_dimensions()) return true;
        // Sketch geometry is confirmed exclusively by LMB.  Consume every
        // short MMB click while Sketcher is active so it can never fall back
        // to world_click_callback() and place a point of any drawing tool.
        // MMB drag remains view navigation and MMB double-click is handled
        // separately below as the universal return-to-Selection gesture.
        if (!active_sketch_id_.empty()) {
            return true;
        }
        return false;
    });
    viewer_->set_double_middle_click_callback(
        [this] {
            if (finish_parameter_dimensions() || finish_current_sketch_tool()) return true;
            if (properties_dialog_ || tree_->property("commandSelectionActive").toBool()) return false;
            tree_->clearSelection();
            viewer_->set_feature_selected_edges({});
            viewer_->clear_selection();
            return true;
        });
    viewer_->set_dimension_placement_cycle_callback([this] {
        const bool universal=sketch_universal_dimension_active_ && universal_dimension_cursor_ &&
            (universal_pending_dimension_ || !universal_corner_radius_dimension_id_.empty());
        const bool ordinary=pending_point_dimension_cursor_ &&
            (pending_sketch_dimension_ || !pending_corner_radius_dimension_id_.empty() ||
             (sketch_point_dimension_active_ && !pending_point_dimension_second_id_.empty()));
        if(!universal && !ordinary)return false;
        const auto kind = !universal_corner_radius_dimension_id_.empty() || !pending_corner_radius_dimension_id_.empty() ||
            (pending_sketch_dimension_ && pending_sketch_dimension_->kind==zima::sketcher::DimensionKind::Radius) ||
            (universal_pending_dimension_ && universal_pending_dimension_->kind==zima::sketcher::DimensionKind::Radius)
            ? zima::kernel::ViewerDimensionKind::Radius : zima::kernel::ViewerDimensionKind::Linear;
        zima::kernel::cycle_dimension_presentation(universal_dimension_layout_,kind);
        preserve_view_on_refresh_=true;refresh_scene();return true;
    });
    viewer_->set_empty_right_click_callback([this] {
        return cancel_current_sketch_step(true)||show_empty_assembly_context_menu();
    });
    viewer_->set_single_candidate_right_click_callback({});
    viewer_->set_candidate_right_click_callback(
        [this](const auto& candidate, std::size_t candidate_index,
               std::size_t candidate_count) {
            // Once the first Rectangle corner is confirmed, RMB changes the
            // command state to orientation-axis entry.  This must outrank the
            // shared overlapping-candidate cycle: the corner itself, an axis
            // or another snap candidate is commonly still under the pointer.
            // Empty-space RMB reaches the same state through the callback
            // above, so both pointer locations retain one interaction.
            if(sketch_rectangle_active_&&pending_rectangle_corner_&&
               pending_rectangle_axis_id_.empty())
                return cancel_current_sketch_step(true);
            if (!sketch_segment_active_ || sketch_polyline_active_ ||
                !pending_segment_start_) return false;
            if (!sketch_endpoint_inference_cycle_) {
                // Let MeshView advance through every overlapping geometry
                // candidate first. After the last one, cycle the compatible
                // inference variants while retaining that exact endpoint C.
                if (candidate_index + 1 < candidate_count) return false;
                sketch_endpoint_inference_cycle_ = true;
                sketch_segment_inference_cycle_ =
                    sketch_segment_inference_variant_count_ > 1 ? 1 : 0;
            } else {
                if (sketch_segment_inference_cycle_ + 1 >=
                        sketch_segment_inference_variant_count_) {
                    sketch_endpoint_inference_cycle_ = false;
                    sketch_segment_inference_cycle_ = 0;
                    viewer_->reset_candidate_cycle();
                } else {
                    ++sketch_segment_inference_cycle_;
                }
            }
            sketch_inference_cycle_refresh_ = true;
            static_cast<void>(viewer_->refresh_current_pointer_preview());
            state_->setText(tr(
                "Úsečka: RMB přepnulo další geometrický nebo inferenční kandidát."));
            return true;
        });
    // A rig's editable handles are its joints. Keep ordinary single selection,
    // command reference entry and dimension inspection for other objects intact.
    const auto figure_for = [](const document::PartDocument& doc, const std::string& id) {
        const auto* feature = doc.find_container(id);
        return feature && feature->feature_kind==document::FeatureKind::ImportedStep &&
            document::figure::embedded(feature->imported_step.source_path) ? feature : nullptr;
    };
    const auto can_pose = [](const document::PartDocument& doc, const document::HistoryContainer& feature) {
        const auto* body = doc.body_owner_for_object(feature.id);
        return body && body->visible && !body->derived_copy && !body->suppressed && !feature.suppressed &&
            body->scope.id==doc.body_history.active_body_id() && feature.placement.reference_valid &&
            feature.combine_mode!=document::CombineMode::Subtract;
    };
    const auto pose_figure = [this,figure_for,can_pose](const std::string& owner, const std::string& path, bool reset=false) {
        const auto* part = workspace_.open_part(workspace_.active_document_id());
        if (!part) return false;
        const auto& doc = part->session.document();
        const auto* feature = figure_for(doc,owner);
        if (!feature) return false;
        if (properties_dialog_ || tree_edit_dialog_ || !active_sketch_id_.empty() || pending_profile_feature_ ||
            path!=workspace_.active_occurrence_path() || !can_pose(doc,*feature)) return true;
        editPartFigure(this,viewer_,properties_dialog_,workspace_,{},feature->id,[this]{
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        },reset);
        return true;
    };
    viewer_->set_double_confirmation_callback([this,pose_figure](const auto& candidate) {
        if(WireFemWorkspace::confirm(*this,candidate,true))return;
        if(!properties_dialog_&&active_application_==ApplicationMode::Mechanisms) {
            inspect_mechanism_selection(candidate.instance_path);return;
        }
        if(!properties_dialog_)if(const auto* object=active_render_object(candidate.owner_id)) {
            if(candidate.semantic_key.starts_with("render:parameter:"))show_render_object_properties(object->kind,object->id);
            else select_render_object(candidate.owner_id,true);return;
        }
        if(!properties_dialog_)if(const auto* condition=active_fem_condition(candidate.owner_id)) {
            if(candidate.semantic_key.starts_with("fem:parameter:"))show_fem_condition_properties(condition->kind,condition->id);
            else select_fem_condition(condition->id,true);return;
        }
        if(sketch_universal_dimension_active_&&candidate.kind==zima::viewer::CandidateKind::SketchCurve&&
           candidate.owner_id==active_sketch_id_&&candidate.semantic_key.starts_with("arc:")) {
            accept_sketch_universal_dimension(candidate);return;
        }
        if(candidate.kind==zima::viewer::CandidateKind::Dimension&&candidate.semantic_key.starts_with("form:internal:")) {
            edit_dimension_inline(candidate);return;
        }
        if(accept_relation_dimension(candidate))return;
        if(accept_family_reference(candidate,true))return;
        if(measurement_dialog_)return;
        if(candidate.kind==zima::viewer::CandidateKind::Symbol && (candidate.owner_id==active_sketch_id_||
            (active_sketch_id_.empty()&&candidate.instance_path==workspace_.active_occurrence_path()))) {
            show_symbol_properties(candidate.semantic_key.substr(7));return;
        }
        if(candidate.kind==zima::viewer::CandidateKind::TemplateImage && candidate.owner_id==active_sketch_id_) {
            show_template_image_properties(candidate.semantic_key.substr(15));return;
        }
        if(candidate.kind==zima::viewer::CandidateKind::TemplateRegion && candidate.owner_id==active_sketch_id_) {
            show_template_region_properties(candidate.semantic_key.substr(14));return;
        }
        if (sketch_tangent_active_) {
            accept_sketch_tangent_selection(candidate);
            return;
        }
        if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
            candidate.semantic_key.starts_with("parameter:")) {
            edit_dimension_inline(candidate);
        } else if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
            (candidate.semantic_key.starts_with("dimension:") ||
             candidate.semantic_key.starts_with("corner_dimension:"))) {
            edit_dimension_inline(candidate);
        } else if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
                   candidate.semantic_key.starts_with("placement-reference:") &&
                   workspace_.open_assembly(candidate.owner_id) != nullptr) {
            edit_dimension_inline(candidate);
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchCurve &&
                   candidate.owner_id == active_sketch_id_ &&
                   candidate.semantic_key.starts_with("bspline:")) {
            show_sketch_bspline_properties(
                active_sketch_id_, candidate.semantic_key.substr(8));
        } else if (candidate.kind == zima::viewer::CandidateKind::SketchText &&
                   candidate.owner_id == active_sketch_id_) {
            if (const auto text_id = sketch_text_id_from_key(candidate.semantic_key)) {
                show_sketch_text_properties(active_sketch_id_, *text_id);
            }
        } else if (candidate.kind == zima::viewer::CandidateKind::Occurrence) {
            if(!properties_dialog_){
                if(show_pattern_occurrence_dimensions(candidate.instance_path))return;
                assembly_dimension_path_=workspace_.derived_source_path(workspace_.displayed_document_id(),
                    zima::assembly::InstancePath::decode(candidate.instance_path)).encoded();
                update_assembly_dimension_visibility();
            }
        } else if (candidate.kind == zima::viewer::CandidateKind::Container) {
            const auto* part=workspace_.open_part(workspace_.active_document_id());
            const auto owner_id=part?sheet_profile_interaction_owner(
                part->session.document(),candidate.owner_id):candidate.owner_id;
            const auto* body=part?part->session.document().body_history.find(owner_id):nullptr;
            if (pose_figure(owner_id,candidate.instance_path)) return;
            const auto* copy_feature=part?part->session.document().find_container(owner_id):nullptr;
            if((body&&body->derived_copy&&body->derived_copy->pattern)||
               (copy_feature&&copy_feature->feature_kind==zima::document::FeatureKind::DerivedCopy&&copy_feature->derived_copy.pattern))
                show_parameter_dimensions(owner_id);
            else if((body&&body->derived_copy)||(copy_feature&&copy_feature->feature_kind==zima::document::FeatureKind::DerivedCopy))
                show_derived_source(owner_id,false);
            else {
                // Dimensions and the blue inspection wire both belong to
                // the authored definition, including in an unfolded state.
                show_parameter_dimensions(owner_id);
            }
        } else if (candidate.kind == zima::viewer::CandidateKind::Vertex) {
            const auto show_point_dimensions = [&](const auto& document) {
                const auto found = std::find_if(document.constructions.begin(),
                    document.constructions.end(), [&](const auto& object) {
                        return object.kind == zima::document::ConstructionKind::Point &&
                            object.container_origin.id == candidate.owner_id;
                    });
                if (found == document.constructions.end()) return false;
                construction_dimension_object_id_ = found->id;
                preserve_view_on_refresh_ = true;
                refresh_scene();
                return true;
            };
            if (const auto* part = workspace_.open_part(
                    workspace_.active_document_id())) {
                static_cast<void>(show_point_dimensions(part->session.document()));
            } else if (const auto* assembly = workspace_.open_assembly(
                           workspace_.active_document_id())) {
                static_cast<void>(show_point_dimensions(assembly->session.document()));
            }
        }
    });
    viewer_->set_candidate_drag_callbacks(
        [this](const auto& candidate, const auto& origin, const auto& direction) {
            if (begin_placement_reference_drag(candidate) ||
                begin_component_drag(candidate, origin, direction)) return true;
            const auto [local_origin, local_direction] = active_part_local_ray(origin, direction);
            return begin_sketch_point_drag(candidate, local_origin, local_direction);
        },
        [this](const auto& origin, const auto& direction) {
            if (placement_reference_drag_document_) {
                const auto [local_origin, local_direction] =
                    active_assembly_local_ray(origin, direction);
                update_placement_reference_drag(local_origin, local_direction);
            } else if (component_drag_document_) {
                update_component_drag(origin, direction);
            } else {
                const auto [local_origin, local_direction] =
                    active_part_local_ray(origin, direction);
                if (!sketch_drag_dimension_id_.empty()) {
                    update_sketch_dimension_drag(local_origin, local_direction);
                } else {
                    update_sketch_point_drag(local_origin, local_direction);
                }
            }
        },
        [this] {
            if (placement_reference_drag_document_) end_placement_reference_drag();
            else if (component_drag_document_) end_component_drag();
            else if (!sketch_drag_dimension_id_.empty()) end_sketch_dimension_drag();
            else end_sketch_point_drag();
        });
    model_workspace_ = viewer_;
    model_workspace_->setObjectName("modelWorkspace");
    workspace_stack_ = new QStackedWidget;
    workspace_stack_->setObjectName("workspaceStack");
    workspace_stack_->addWidget(model_workspace_);
    drawing_workspace_ = new DrawingWindow(&workspace_, false);
    drawing_workspace_->set_view_defaults(application_settings_);
    drawing_workspace_->set_formats_directory(application_settings_.resolved_paths.value("Formats"));
    drawing_workspace_->set_document_changed_handler([this] { refresh_drawing_tree();refresh_tabs();update_document_kind_button();if(const auto* state=workspace_.open_drawing(workspace_.displayed_document_id())){undo_action_->setEnabled(state->can_undo());redo_action_->setEnabled(state->can_redo());} });
    drawing_workspace_->set_properties_handler([this](QDialog* dialog) {
        properties_dialog_=dialog;
        if(dialog)connect(dialog,&QObject::destroyed,this,[this,dialog] {
            if(properties_dialog_==dialog)properties_dialog_=nullptr;
        });
    });
    drawing_workspace_->set_selection_handler([this](const std::vector<std::string>& ids) {
        if (!workspace_.open_drawing(workspace_.displayed_document_id())) return;
        update_document_kind_button();
        const QSignalBlocker blocker(tree_);
        tree_->clearSelection(); tree_->setCurrentItem(nullptr);
        for(QTreeWidgetItemIterator it(tree_); *it; ++it)
            if (std::ranges::find(ids,(*it)->data(0,Qt::UserRole).toString().toStdString())!=ids.end()) {
                if(!tree_->currentItem())tree_->setCurrentItem(*it,0,QItemSelectionModel::NoUpdate);
                (*it)->setSelected(true);
            }
    });
    drawing_workspace_->setObjectName("drawingWorkspace");
    drawing_workspace_->setWindowFlags(Qt::Widget);
    drawing_workspace_->menuBar()->hide();
    if (auto* drawing_toolbar =
            drawing_workspace_->findChild<QToolBar*>("drawingToolbar")) {
        drawing_toolbar->hide();
    }
    workspace_stack_->addWidget(drawing_workspace_);

    auto* view_strip=new QWidget;
    view_strip->setObjectName("viewToolbarStrip");
    auto* view_strip_layout=new QHBoxLayout(view_strip);
    view_strip_layout->setContentsMargins(0,0,0,0);
    view_strip_layout->setSpacing(0);
    view_strip_layout->addWidget(view_toolbar_,1);
    application_mode_selector_=new QWidget(view_strip);
    auto* mode_layout=application_mode_layout(application_mode_selector_);
    const auto mode_button=[&](ApplicationMode mode,const char* name) {
        auto* button=new QToolButton(application_mode_selector_);
        button->setDefaultAction(application_actions_[
            static_cast<std::size_t>(mode)]);
        button->setObjectName(QString::fromLatin1(name));
        add_application_mode_button(mode_layout,button);
        return button;
    };
    modeling_mode_button_=mode_button(
        ApplicationMode::Modeling,"modelingModeButton");
    assembly_mode_button_=mode_button(
        ApplicationMode::Assembly,"assemblyModeButton");
    mechanisms_mode_button_=mode_button(
        ApplicationMode::Mechanisms,"mechanismsModeButton");
    surface_mode_button_=mode_button(
        ApplicationMode::Surface,"surfaceModeButton");
    sheet_metal_mode_button_=mode_button(
        ApplicationMode::SheetMetal,"sheetMetalModeButton");
    mech_mode_button_=mode_button(ApplicationMode::Mech,"mechModeButton");
    cam_mode_button_=mode_button(ApplicationMode::Cam,"camModeButton");
    simulations_mode_button_=mode_button(ApplicationMode::Simulations,"simulationsModeButton");
    fem_mode_button_=mode_button(ApplicationMode::Fem,"femModeButton");
    cfd_mode_button_=mode_button(ApplicationMode::Cfd,"cfdModeButton");
    render_mode_button_=mode_button(ApplicationMode::Render,"renderModeButton");
    application_mode_selector_->hide();
    view_strip_layout->addWidget(
        application_mode_selector_,0,Qt::AlignRight|Qt::AlignVCenter);
    auto* workspace_panel = new QWidget(document_splitter_);
    auto* workspace_layout = new QGridLayout(workspace_panel);
    workspace_layout->setContentsMargins(0, 0, 0, 0);
    workspace_layout->setSpacing(0);
    workspace_layout->addWidget(view_strip,0,0,1,2);
    workspace_layout->addWidget(workspace_stack_,1,0);
    workspace_layout->addWidget(tools_toolbar_,1,1);
    workspace_layout->setColumnStretch(0,1);
    document_splitter_->addWidget(tree_);
    document_splitter_->addWidget(workspace_panel);
    document_splitter_->setStretchFactor(0, 0);
    document_splitter_->setStretchFactor(1, 1);
    document_splitter_->setSizes({280, 920});

    layout->addWidget(tabs_);
    layout->addWidget(document_splitter_, 1);
    browser_stack_=new QStackedWidget(central);
    browser_stack_->setObjectName("browserStack");browser_stack_->hide();
    layout->addWidget(browser_stack_,1);
    preview_stack_=new QStackedWidget(central);preview_stack_->setObjectName("modelPreviewStack");preview_stack_->hide();layout->addWidget(preview_stack_,1);
    file_manager_stack_=new QStackedWidget(central);
    file_manager_stack_->setObjectName("fileManagerStack");file_manager_stack_->hide();
    layout->addWidget(file_manager_stack_,1);
    render_stack_=new QStackedWidget(central);render_stack_->setObjectName("renderStack");
    render_stack_->hide();layout->addWidget(render_stack_,1);
    setCentralWidget(central);
    command_guidance_ = new CommandGuidance(viewer_);
    command_guidance_->set_guidance_enabled(application_settings_.vladimir);
    layout->insertWidget(1, new FeedbackHeader(central, command_guidance_));
    sketch_confirmation_ = new SketchConfirmationControls(tree_, viewer_, finish_sketch_action_,
        cancel_sketch_action_, command_guidance_, this);
    state_ = new CommandStatusLabel(this);
    state_->setObjectName("workspaceState");
    const auto idle_guidance=[this] {
        return workspace_.size()==0 && !active_browser_ && !active_file_manager_ && !active_preview_ && !active_render_page_
            ? tr("Set your working directory. Then choose New File, Open File or File Manager.")
            : tr("You can select an object or start a command.");
    };
    state_->message_changed = [this,idle_guidance](const QString& message) {
        if (operation_activity_->active()) { command_guidance_->set_message({}); return; }
        command_guidance_->set_message(message == tr("Připraveno.")
            ? idle_guidance() : message, message != tr("Připraveno."));
    };
    operation_activity_->started = [start=operation_activity_->started,
            guidance=QPointer<CommandGuidance>(command_guidance_)] {
        if (start) start();
        if (guidance) guidance->set_message({});
    };
    operation_activity_->finished = [idle_guidance,finish=operation_activity_->finished,
            guidance=QPointer<CommandGuidance>(command_guidance_),
            state=QPointer<CommandStatusLabel>(state_)] {
        if (finish) finish();
        if (!guidance || !state) return;
        const auto message=state->text();
        const bool ready=message==QObject::tr("Připraveno.");
        guidance->set_message(ready ? idle_guidance() : message, !ready);
    };
    // Progress visibility and changing status text must not resize the canvas.
    const int status_height=std::max(20,state_->fontMetrics().height());
    state_->setFixedHeight(status_height);
    state_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    state_->setText(tr("Připraveno."));
    state_->hide(); // Retain the shared publisher, with Vladimír as its presentation.
    statusBar()->hide();
    drawing_workspace_->set_status_handler([this](const QString& message) {
        if (workspace_stack_->currentWidget() == drawing_workspace_)
            state_->setText(message);
    });
    operation_progress_ = new StatusOperationProgressBar(this);
    operation_progress_->setObjectName("fileOperationProgress");
    operation_progress_->setMinimumWidth(360);
    operation_progress_->setMaximumWidth(620);
    operation_progress_->setFixedHeight(status_height);
    auto progress_policy=operation_progress_->sizePolicy();
    progress_policy.setRetainSizeWhenHidden(true);
    operation_progress_->setSizePolicy(progress_policy);
    operation_progress_->setTextVisible(true);
    operation_progress_->hide();
    auto* elapsed_timer=new QTimer(operation_progress_);
    elapsed_timer->setObjectName("operationElapsedTimer");
    elapsed_timer->setInterval(250);
    connect(elapsed_timer,&QTimer::timeout,this,[this] {
        if(!status_activity_token_||!operation_activity_->active())return;
        auto text=ui::operation_elapsed_text(operation_progress_->property("operationMessage").toString(),
            ui::operation_elapsed_milliseconds(*operation_activity_));
        if(operation_progress_->maximum()>0)text+=QStringLiteral(" — %p%");
        if(operation_progress_->format()!=text)operation_progress_->setFormat(text);
    });
    connect(tabs_, &QTabBar::tabCloseRequested, this,
        [this](int index) { if(!close_browser(index)&&!close_file_manager(index)&&!close_model_preview(index))close_document(index); });
    connect(tabs_, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0) return;
        const auto tab_id=tabs_->tabData(index).toString();
        if(tabs_->property("importAlerts").toMap().contains(tab_id))QTimer::singleShot(0,this,[this,tab_id]{
            if(tabs_->tabData(tabs_->currentIndex()).toString()!=tab_id)return;
            auto alerts=tabs_->property("importAlerts").toMap();const auto message=alerts.take(tab_id).toString();
            if(message.isEmpty())return;
            tabs_->setProperty("importAlerts",alerts);
            tabs_->setTabTextColor(tabs_->currentIndex(),{});tabs_->setTabToolTip(tabs_->currentIndex(),{});
            QMessageBox::information(this,tr("Nastavení importu"),message);
        });
        if(tab_id.startsWith("web:")){select_browser(tab_id);return;}
        if(tab_id.startsWith("files:")){select_file_manager(tab_id);return;}
        if(tab_id.startsWith("preview:")){select_model_preview(tab_id);return;}
        if(tab_id.startsWith("render:")){select_render_tab(tab_id);return;}
        const bool from_render=active_render_page_!=nullptr;active_render_page_=nullptr;
        if(from_render&&tab_id.toStdString()==workspace_.displayed_document_id()&&
           (!viewer_->property("preImportPublication").isValid()||
            viewer_->property("preImportPublication").toULongLong()!=viewer_->base_mesh_revision())) {
            update_document_area_visibility();rebuild_application_toolbar();return;
        }
        active_browser_=nullptr;
        active_file_manager_=nullptr;active_preview_=nullptr;
        if(browser_stack_)browser_stack_->hide();
        if(file_manager_stack_)file_manager_stack_->hide();
        if((!tolerance_dialog_.isNull()||explosion_dialog_)&&properties_dialog_)properties_dialog_->reject();
        if(measurement_dialog_)measurement_dialog_->reject();
        if(section_dialog_){QSignalBlocker block(tabs_);for(int i=0;i<tabs_->count();++i)if(tabs_->tabData(i).toString().toStdString()==workspace_.displayed_document_id())tabs_->setCurrentIndex(i);return;}
        remember_document_camera();
        const std::string id = tabs_->tabData(index).toString().toStdString();
        workspace_.activate(id);
        workspace_.display_top_level(id);
        active_sketch_id_.clear();
        selected_sketch_id_.clear();
        selected_sketch_segment_id_.clear();
        selected_sketch_circle_id_.clear();
        selected_sketch_arc_id_.clear();
        selected_sketch_ellipse_id_.clear();
        selected_sketch_elliptical_arc_id_.clear();
        selected_sketch_bspline_id_.clear();
        selected_sketch_text_id_.clear();
        selected_sketch_point_id_.clear();
        cancel_sketch_segment();
        refresh_document_display();
    });
    const auto section_expansion=[this](QTreeWidgetItem* item,bool expanded) {
        if(item->data(0,Qt::UserRole+3)=="document-sections") {
            section_tree_expanded_[section_tree_key(item)]=expanded;
            if(expanded)populate_section_tree_group(item);
        }
    };
    connect(tree_,&QTreeWidget::itemExpanded,this,[this,section_expansion](auto* item){section_expansion(item,true);populate_occurrence_history(item);});
    connect(tree_,&QTreeWidget::itemCollapsed,this,[section_expansion](auto* item){section_expansion(item,false);});
    const auto synchronize_tree_selection = [this](bool component_reference_click = false) {
            if(auto* item=tree_->currentItem();item&&item->data(0,Qt::UserRole+3).toString().startsWith("passive-"))return;
            if(WireFemWorkspace::active(*this))return;
            if(!tolerance_dialog_.isNull()||measurement_dialog_||mass_properties_dialog_)return;
            if(mass_properties_origin_inspected_){mass_properties_origin_inspected_=false;viewer_->set_editing_origin_visible(false);}
            if(auto* item=tree_->currentItem();item&&item->isSelected()&&!pending_primitive_reference_index_&&!pending_construction_reference_index_&&item->data(0,Qt::UserRole+3).toString().startsWith("body-properties")){
                const bool origin=item->data(0,Qt::UserRole+3)=="body-properties-origin";
                const auto id=item->data(0,origin?Qt::UserRole+5:Qt::UserRole).toString().toStdString()+":origin";
                viewer_->clear_selection();
                const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                if(std::ranges::any_of(viewer_->mesh().points,[&](const auto& p){
                        return p.reference.owner_id==id&&p.reference.instance_path==path;})){
                    mass_properties_origin_inspected_=true;viewer_->set_editing_origin_visible(true);viewer_->confirm_origin(id,path);
                }
                return;
            }
            if(auto* item=tree_->currentItem();item&&item->data(0,Qt::UserRole+3)=="tolerance-study"){
                viewer_->clear_selection();state_->setText(item->toolTip(0));return;
            }
            if(auto* item=tree_->currentItem();item&&item->data(0,Qt::UserRole+3)=="document-measurement"){
                viewer_->clear_selection();return;
            }
            if(auto* item=tree_->currentItem();item&&item->data(0,Qt::UserRole+3).toString().startsWith("document-section")){
                construction_dimension_object_id_.clear();
                viewer_->set_feature_selected_edges({});
                viewer_->set_constraint_reference_highlights({},{});
                if(!refreshing_scene_){assembly_dimension_path_.clear();update_assembly_dimension_visibility();}
                viewer_->clear_selection();
                if(item->data(0,Qt::UserRole+3)=="document-section"&&section_tree_editable(item)&&!properties_dialog_&&active_sketch_id_.empty())
                    viewer_->confirm_reference(item->data(0,Qt::UserRole).toString().toStdString(),{},item->data(0,Qt::UserRole+1).toString().toStdString(),viewer::CandidateKind::Container);
                return;
            }
            if (workspace_.open_drawing(workspace_.displayed_document_id())) {
                const auto items=tree_->selectedItems();
                std::vector<std::string> ids;
                for(auto* item:items)ids.push_back(item->data(0,Qt::UserRole).toString().toStdString());
                auto* current=tree_->currentItem();
                drawing_workspace_->select_tree_entities(ids,current&&current->isSelected()?current->data(0,Qt::UserRole).toString().toStdString():std::string{});
                return;
            }
            // A Tree click also emits itemSelectionChanged. Component entry
            // advances to the next empty field, so consume only itemClicked.
            if (local_origin_selection_active_ ||
                (component_placement_dialog_ && !component_reference_click)) return;
            if (!component_drag_document_) set_selected_component_origin({});
            const auto selected_items = tree_->selectedItems();
            if (selected_items.empty()) {
                if (!refreshing_scene_ && !properties_dialog_ && active_sketch_id_.empty()) {
                    // Retire the displayed inspection together with its owner.
                    // Clearing only the owner left parameter strokes in the
                    // scene which MMB could no longer finish after a no-op edit.
                    if (finish_parameter_dimensions()) return;
                    assembly_dimension_path_.clear();update_assembly_dimension_visibility();
                }
                clear_selected_sketch_geometry();
                viewer_->set_feature_selected_edges({});
                viewer_->clear_selection();
                return;
            }
            auto* item = tree_->currentItem();
            if (item == nullptr || !selected_items.contains(item)) {
                item = selected_items.front();
            }
            if((item->data(0,Qt::UserRole+3)=="part-flexibility-definition"||
                item->data(0,Qt::UserRole+3)=="assembly-weld"||
                item->data(0,Qt::UserRole+3)=="feature-group"||
                item->data(0,Qt::UserRole+3)=="assembly-frame")&&dynamic_cast<FamilyTableDialog*>(properties_dialog_)) {
                viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Container;
                candidate.owner_id=item->data(0,Qt::UserRole).toString().toStdString();
                candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
                accept_family_reference(candidate);return;
            }
            if(item->data(0,Qt::UserRole+3)=="feature-group"){
                viewer_->clear_selection();return;
            }
            if(item->data(0,Qt::UserRole+3)=="assembly-model-group"||
               item->data(0,Qt::UserRole+3)=="assembly-mechanisms-group"||
               item->data(0,Qt::UserRole+3)=="mechanism-definition"||
               item->data(0,Qt::UserRole+3)=="mechanism-joint"||
               item->data(0,Qt::UserRole+3)=="mechanism-motor"||
               item->data(0,Qt::UserRole+3)=="mechanism-anchor"||
               item->data(0,Qt::UserRole+3)=="document-renders"||
               item->data(0,Qt::UserRole+3)=="simulation-analysis"||
               item->data(0,Qt::UserRole+3)=="pressure-loads"||
               item->data(0,Qt::UserRole+3)=="document-simulations"||
               item->data(0,Qt::UserRole+3)=="document-cfd"||
               item->data(0,Qt::UserRole+3)=="part-fem-group"||
               item->data(0,Qt::UserRole+3)=="part-cam-group"||
               item->data(0,Qt::UserRole+3)=="part-flexibility-definition"||
               item->data(0,Qt::UserRole+3)=="assembly-render"||
               item->data(0,Qt::UserRole+3)=="assembly-fem-group"||
               item->data(0,Qt::UserRole+3)=="assembly-fem"||
               item->data(0,Qt::UserRole+3)=="inactive-fem-condition"||
               item->data(0,Qt::UserRole+3)=="inactive-render-object") {
                // A presentation group is neither an occurrence nor a reference.
                if(!properties_dialog_&&active_sketch_id_.empty())viewer_->clear_selection();
                inspect_mechanism_selection();
                return;
            }
            if(item->data(0,Qt::UserRole+3)=="render-object"){select_render_object(item->data(0,Qt::UserRole).toString().toStdString(),false);return;}
            if(item->data(0,Qt::UserRole+3)=="fem-condition") {
                // This two-row command advances on itemClicked only. A single
                // mouse gesture also emits selectionChanged and must not fill
                // both references with the same point.
                if(properties_dialog_&&properties_dialog_->objectName()=="femDistanceDialog")return;
                select_fem_condition(item->data(0,Qt::UserRole).toString().toStdString(),false);return;
            }
            if(item->data(0,Qt::UserRole+3).toString()=="model-symbol") {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();selected_symbol_=id;
                viewer_->confirm_reference(id,"symbol:"+id,workspace_.active_occurrence_path(),zima::viewer::CandidateKind::Symbol);return;
            }
            if(item->data(0,Qt::UserRole+3).toString()=="sketch-symbol") {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();selected_symbol_=id;
                viewer_->confirm_reference(active_sketch_id_,"symbol:"+id,{},zima::viewer::CandidateKind::Symbol);return;
            }
            if(item->data(0,Qt::UserRole+3).toString()=="template-image") {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();selected_template_image_=id;
                viewer_->confirm_reference(active_sketch_id_,"template_image:"+id,{},zima::viewer::CandidateKind::TemplateImage);return;
            }
            if(item->data(0,Qt::UserRole+3).toString()=="template-repeat-region") {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();selected_template_region_=id;
                viewer_->confirm_reference(active_sketch_id_,"repeat_region:"+id,{},zima::viewer::CandidateKind::TemplateRegion);return;
            }
            if (item->parent() == nullptr && item->data(0, Qt::UserRole + 3).toString() != "part-result-body") {
                if(!refreshing_scene_){assembly_dimension_path_.clear();update_assembly_dimension_visibility();}
                viewer_->clear_selection(); return;
            }
            if(dynamic_cast<FamilyTableDialog*>(properties_dialog_)) {
                zima::viewer::ViewerCandidate candidate;
                candidate.owner_id=item->data(0,Qt::UserRole).toString().toStdString();
                candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
                candidate.kind=workspace_.open_part(workspace_.active_document_id())?zima::viewer::CandidateKind::Container:zima::viewer::CandidateKind::Occurrence;
                if(accept_relation_dimension(candidate))return;
                if(accept_family_reference(candidate))return;
            }
            if(properties_dialog_&&properties_dialog_->objectName()=="mechanismDefinitionDialog"&&feature_reference_pick_) {
                const auto role=item->data(0,Qt::UserRole+3).toString();viewer::ViewerCandidate candidate;
                if(role.endsWith("-occurrence"))candidate.kind=viewer::CandidateKind::Occurrence;
                else if(role=="origin-reference") {
                    candidate.semantic_key=item->data(0,Qt::UserRole+5).toString().toStdString();
                    candidate.kind=candidate.semantic_key.starts_with("origin:axis:")?viewer::CandidateKind::Axis:
                        candidate.semantic_key.starts_with("origin:plane:")?viewer::CandidateKind::Plane:viewer::CandidateKind::Vertex;
                    candidate.geometry=viewer::CandidateGeometry::OriginalReference;
                }else return;
                candidate.owner_id=item->data(0,item->data(0,Qt::UserRole+6).isValid()?Qt::UserRole+6:Qt::UserRole).toString().toStdString();
                candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
                const auto filter=viewer_->candidate_filter();if(filter&&filter(candidate)){const auto pick=feature_reference_pick_;pick(candidate);}return;
            }
            if(properties_dialog_&&properties_dialog_->objectName()=="flexibilityDefinitionDialog"&&feature_reference_pick_) {
                const auto role=item->data(0,Qt::UserRole+3).toString();viewer::ViewerCandidate candidate;
                candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
                candidate.owner_id=item->data(0,Qt::UserRole).toString().toStdString();
                if(role=="part-container"||role=="part-container-entity") {
                    candidate.kind=viewer::CandidateKind::Container;if(role=="part-container-entity")candidate.owner_id=item->data(0,Qt::UserRole+6).toString().toStdString();
                }else if(role=="origin-reference") {
                    candidate.semantic_key=item->data(0,Qt::UserRole+5).toString().toStdString();
                    candidate.owner_id=item->data(0,item->data(0,Qt::UserRole+6).isValid()?Qt::UserRole+6:Qt::UserRole).toString().toStdString();
                    candidate.kind=candidate.semantic_key.starts_with("origin:plane:")?viewer::CandidateKind::Plane:viewer::CandidateKind::Vertex;
                    candidate.geometry=viewer::CandidateGeometry::OriginalReference;
                }else if(role=="part-construction") {
                    const auto* part=workspace_.open_part(workspace_.active_document_id());if(!part)return;
                    const auto point=std::ranges::find(part->session.document().constructions,candidate.owner_id,&document::ConstructionObject::id);
                    if(point==part->session.document().constructions.end()||point->kind!=document::ConstructionKind::Point)return;
                    candidate.owner_id=point->container_origin.id;candidate.semantic_key="point";candidate.kind=viewer::CandidateKind::Vertex;
                }else return;
                const auto filter=viewer_->candidate_filter();if(filter&&filter(candidate)){const auto pick=feature_reference_pick_;pick(candidate);}return;
            }
                if(accept_cam_tree_reference(item)||accept_render_tree_reference(item)||accept_fem_tree_reference(item)||accept_body_scale_tree_reference(item)||accept_derived_copy_tree_reference(item))return;
            if(properties_dialog_&&(properties_dialog_->objectName()=="sheetStateDialog"||properties_dialog_->objectName()=="solidStateDialog"||properties_dialog_->objectName()=="boundarySurfaceDialog"||properties_dialog_->objectName()=="sheetFromBodyDialog")&&feature_reference_pick_) {
                const auto role=item->data(0,Qt::UserRole+3).toString();
                const bool boundary=properties_dialog_->objectName()=="boundarySurfaceDialog";
                const bool rip=properties_dialog_->objectName()=="sheetFromBodyDialog";
                if(role!="part-container"&&role!="part-container-entity"&&!(boundary&&role=="part-construction")&&!((boundary||rip)&&role=="part-sketch"))return;
                zima::viewer::ViewerCandidate candidate;
                candidate.kind=zima::viewer::CandidateKind::Container;
                candidate.owner_id=item->data(0,role=="part-container-entity"?Qt::UserRole+6:Qt::UserRole).toString().toStdString();
                if(boundary&&role=="part-sketch") {
                    const auto* part=workspace_.open_part(workspace_.active_document_id());
                    if(!part)return;
                    const auto& sketches=part->session.document().sketches;
                    const auto sketch=std::ranges::find(sketches,candidate.owner_id,&sketcher::Sketch::id);
                    if(sketch==sketches.end())return;
                    candidate.owner_id=sketch->owner_container_id;
                }
                // Active Part container rows inherit their occurrence from
                // the enclosing component row; entity rows carry it directly.
                for(auto* row=item;row&&candidate.instance_path.empty();row=row->parent())
                    candidate.instance_path=row->data(0,Qt::UserRole+1).toString().toStdString();
                auto pick=feature_reference_pick_;pick(candidate);return;
            }
            if(properties_dialog_&&feature_reference_pick_&&item->data(0,Qt::UserRole+3).toString()=="origin-reference") {
                bool work_plane_entry=false;
                for(auto* widget:properties_dialog_->findChildren<QWidget*>())
                    if(auto* selector=dynamic_cast<WorkPlaneSelector*>(widget);selector&&selector->entry_active){work_plane_entry=true;break;}
                if(work_plane_entry) {
                    viewer::ViewerCandidate candidate;
                    candidate.geometry=viewer::CandidateGeometry::OriginalReference;
                    candidate.kind=viewer::CandidateKind::Plane;
                    candidate.owner_id=item->data(0,item->data(0,Qt::UserRole+6).isValid()?Qt::UserRole+6:Qt::UserRole).toString().toStdString();
                    candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
                    candidate.semantic_key=item->data(0,Qt::UserRole+5).toString().toStdString();
                    const auto filter=viewer_->candidate_filter();
                    if(candidate.semantic_key.starts_with("origin:plane:")&&filter&&filter(candidate)) {
                        const auto pick=feature_reference_pick_;pick(candidate);
                    }
                    return;
                }
            }
            if (construction_reference_dialog_ != nullptr &&
                pending_construction_reference_index_) {
                if (!accept_construction_tree_reference(item)) {
                    state_->setText(tr(
                        "Tato položka stromu není platná reference pro zvolenou konstrukci."));
                }
                return;
            }
            if (primitive_reference_dialog_ != nullptr &&
                pending_primitive_reference_index_) {
                if (!accept_primitive_tree_reference(item)) {
                    state_->setText(tr(
                        "Tato položka stromu není platná reference pro umístění kontejneru."));
                }
                return;
            }
            if (component_placement_dialog_ != nullptr) {
                if (accept_component_placement_tree_reference(item)) return;
                if (pending_component_placement_index_) {
                    state_->setText(tr(
                        "Tato položka stromu není platná reference pro umístění komponenty."));
                    return;
                }
            }
            // Tree and View share one confirmed-selection state. Switching
            // to any ordinary Tree item must release the previous Sketch
            // geometry latch before the new item is synchronized below.
            clear_selected_sketch_geometry();
            viewer_->set_feature_selected_edges({});
            if (item->data(0, Qt::UserRole + 3).toString() ==
                    "part-sketch-dimension" ||
                item->data(0, Qt::UserRole + 3).toString() ==
                    "part-sketch-constraint") {
                const auto role = item->data(0, Qt::UserRole + 3).toString();
                const auto relation_id =
                    item->data(0, Qt::UserRole).toString().toStdString();
                const auto sketch_id =
                    item->data(0, Qt::UserRole + 4).toString().toStdString();
                const bool dimension = role == QStringLiteral(
                    "part-sketch-dimension");
                const auto* sketch = active_sketch();
                const bool corner_dimension = dimension && sketch && std::ranges::any_of(
                    sketch->corner_radii, [&](const auto& corner) { return corner.id == relation_id; });
                viewer_->confirm_reference(sketch_id,
                    (corner_dimension ? "corner_dimension:" : dimension ? "dimension:" : "constraint:") + relation_id,
                    sketch_id==active_sketch_id_ ? workspace_.active_occurrence_path()
                        : item->data(0,Qt::UserRole+1).toString().toStdString(),
                    dimension ? zima::viewer::CandidateKind::Dimension
                              : zima::viewer::CandidateKind::SketchConstraint);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() ==
                    "sketch-origin-reference") {
                const auto sketch_id =
                    item->data(0, Qt::UserRole + 4).toString().toStdString();
                const auto semantic_key =
                    item->data(0, Qt::UserRole).toString().toStdString();
                if (sketch_id != active_sketch_id_) return;
                const auto kind = semantic_key.starts_with("sketch_axis:")
                    ? zima::viewer::CandidateKind::SketchAxis
                    : zima::viewer::CandidateKind::SketchExternalReference;
                viewer_->confirm_reference(sketch_id, semantic_key, workspace_.active_occurrence_path(), kind);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() ==
                    "sketch-geometry" ||
                item->data(0, Qt::UserRole + 3).toString() ==
                    "sketch-external-reference") {
                const auto geometry_id =
                    item->data(0, Qt::UserRole).toString().toStdString();
                const auto sketch_id =
                    item->data(0, Qt::UserRole + 4).toString().toStdString();
                const auto* sketch = active_sketch();
                if (sketch == nullptr || sketch->id != sketch_id) return;
                selected_sketch_segment_id_.clear();
                selected_sketch_circle_id_.clear();
                selected_sketch_arc_id_.clear();
                selected_sketch_ellipse_id_.clear();
                selected_sketch_elliptical_arc_id_.clear();
                selected_sketch_bspline_id_.clear();
                selected_sketch_text_id_.clear();
                selected_sketch_external_reference_id_.clear();
                selected_sketch_point_id_.clear();
                zima::viewer::CandidateKind candidate_kind{};
                std::string semantic_key;
                if (std::any_of(sketch->points.begin(), sketch->points.end(),
                        [&](const auto& value) { return value.id == geometry_id; })) {
                    selected_sketch_point_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchPoint;
                    semantic_key = "point:" + geometry_id;
                } else if (std::any_of(sketch->segments.begin(), sketch->segments.end(),
                               [&](const auto& value) { return value.id == geometry_id; })) {
                    selected_sketch_segment_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchSegment;
                    semantic_key = "segment:" + geometry_id;
                } else if (std::any_of(sketch->circles.begin(), sketch->circles.end(),
                               [&](const auto& value) { return value.id == geometry_id; })) {
                    selected_sketch_circle_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchCurve;
                    semantic_key = "circle:" + geometry_id;
                } else if (std::any_of(sketch->arcs.begin(), sketch->arcs.end(),
                               [&](const auto& value) { return value.id == geometry_id; })) {
                    selected_sketch_arc_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchCurve;
                    semantic_key = "arc:" + geometry_id;
                } else if (std::any_of(sketch->ellipses.begin(), sketch->ellipses.end(),
                               [&](const auto& value) { return value.id == geometry_id; })) {
                    selected_sketch_ellipse_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchCurve;
                    semantic_key = "ellipse:" + geometry_id;
                } else if (std::any_of(sketch->elliptical_arcs.begin(),
                               sketch->elliptical_arcs.end(), [&](const auto& value) {
                                   return value.id == geometry_id;
                               })) {
                    selected_sketch_elliptical_arc_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchCurve;
                    semantic_key = "elliptical_arc:" + geometry_id;
                } else if (std::any_of(sketch->bsplines.begin(), sketch->bsplines.end(),
                               [&](const auto& value) { return value.id == geometry_id; })) {
                    selected_sketch_bspline_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchCurve;
                    semantic_key = "bspline:" + geometry_id;
                } else if (std::any_of(sketch->texts.begin(), sketch->texts.end(),
                               [&](const auto& value) { return value.id == geometry_id; })) {
                    selected_sketch_text_id_ = geometry_id;
                    candidate_kind = zima::viewer::CandidateKind::SketchText;
                    semantic_key = "text:" + geometry_id;
                } else {
                    const auto reference = std::find_if(sketch->external_references.begin(),
                        sketch->external_references.end(), [&](const auto& value) {
                            return value.id == geometry_id;
                        });
                    if (reference == sketch->external_references.end()) return;
                    selected_sketch_external_reference_id_ = geometry_id;
                    candidate_kind =
                        zima::viewer::CandidateKind::SketchExternalReference;
                    semantic_key = zima::sketcher::is_external_point_kind(reference->kind)
                        ? "external_point:" + geometry_id
                        : reference->kind ==
                                zima::sketcher::ExternalReferenceKind::Axis
                            ? "external_axis:" + geometry_id
                            : reference->kind ==
                                    zima::sketcher::ExternalReferenceKind::Face
                                ? "external_face:" + geometry_id
                                : "external_edge:" + geometry_id;
                    if (reference->broken) semantic_key += ":broken";
                }
                viewer_->confirm_reference(sketch_id, semantic_key, workspace_.active_occurrence_path(), candidate_kind);
                // `confirm_reference()` deliberately does not re-enter the
                // View confirmation callback. Keep Tree-originated selection
                // context actions in the same state explicitly.
                sketch_radius_dimension_action_->setEnabled(
                    !selected_sketch_circle_id_.empty() ||
                    !selected_sketch_arc_id_.empty());
                sketch_diameter_dimension_action_->setEnabled(
                    !selected_sketch_circle_id_.empty() ||
                    !selected_sketch_arc_id_.empty());
                const bool ellipse_selected =
                    !selected_sketch_ellipse_id_.empty();
                sketch_ellipse_major_dimension_action_->setEnabled(
                    ellipse_selected);
                sketch_ellipse_minor_dimension_action_->setEnabled(
                    ellipse_selected);
                sketch_ellipse_rotation_dimension_action_->setEnabled(
                    ellipse_selected);
                sketch_fix_point_action_->setEnabled(
                    !selected_sketch_point_id_.empty());
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() == "assembly-sketch-container") {
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
                if (!assembly) return;
                const auto& sketches = assembly->session.document().sketches;
                const auto sketch = std::ranges::find(sketches, id, &zima::sketcher::Sketch::owner_container_id);
                if (sketch == sketches.end()) return;
                selected_sketch_id_ = sketch->id;
                const auto path = item->data(0, Qt::UserRole + 1).toString().toStdString();
                viewer_->confirm_reference(id, {}, path,
                    zima::viewer::CandidateKind::Container);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() == "general-surface-boundary" || item->data(0,Qt::UserRole+3)=="loft-sketch") {
                const auto* part = workspace_.open_part(workspace_.active_document_id());
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* feature = part ? part->session.document().find_container(id) : nullptr;
                const auto index = item->data(0, Qt::UserRole + 6).toUInt();
                if(!feature)return;
                const auto& boundaries=feature->feature_kind==document::FeatureKind::Loft?feature->loft.sketches:feature->general_surface.boundaries;
                if(index>=boundaries.size())return;
                const auto& boundary=boundaries[index];
                const auto owner = boundary.curve ? boundary.curve->entity_id :
                    zima::sketcher::Sketch::from_serialized(boundary.sketch_serialized).id;
                const auto path = item->data(0, Qt::UserRole + 1).toString().toStdString();
                // Reuse the already displayed definition in its Body/occurrence frame.
                // The row retains its outer feature ID for the existing Properties route.
                std::vector<zima::kernel::ViewerEdge> wire;
                for (const auto& edge : viewer_->mesh().edges)
                    if (edge.reference.owner_id == owner && edge.reference.instance_path == path)
                        wire.push_back(edge);
                if(wire.empty()) {
                    auto definition=*feature;definition.general_surface.boundaries={boundary};definition.feature_kind=document::FeatureKind::GeneralSurface;definition.loft={};
                    auto mesh=document::general_surface_definition_mesh(definition);
                    if(const auto* body=part->session.document().body_owner_for_object(id))
                        mesh=part->session.document().place_body_mesh(std::move(mesh),body->scope.id);
                    for(auto& edge:mesh.edges)if(edge.reference.owner_id==owner) {
                        edge.reference.instance_path=path;
                        if(!path.empty())for(auto& point:edge.points)point=workspace_.occurrence_point_to_scene(
                            workspace_.displayed_document_id(),assembly::InstancePath::decode(path),point);
                        wire.push_back(std::move(edge));
                    }
                }
                viewer_->confirm_container_component_wire(id, "general-surface-boundary:" + owner,
                    std::move(wire), path);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() == "part-sketch" ||
                item->data(0, Qt::UserRole + 3).toString() == "assembly-sketch") {
                selected_sketch_id_ =
                    item->data(0, Qt::UserRole).toString().toStdString();
                std::string path;
                for (auto* row = item; row && path.empty(); row = row->parent())
                    path = row->data(0, Qt::UserRole + 1).toString().toStdString();
                viewer_->confirm_reference(selected_sketch_id_, {}, path,
                    zima::viewer::CandidateKind::Container);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() == "part-construction" ||
                item->data(0, Qt::UserRole + 3).toString() == "assembly-construction") {
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* part = workspace_.open_part(workspace_.active_document_id());
                const auto* assembly =
                    workspace_.open_assembly(workspace_.active_document_id());
                const auto* object = part != nullptr
                    ? part->session.document().find_construction(id)
                    : assembly != nullptr
                        ? assembly->session.document().find_construction(id) : nullptr;
                if (object == nullptr) return;
                const auto path = item->data(0, Qt::UserRole + 1)
                    .toString().toStdString();
                viewer_->confirm_reference(object->id, {}, path,
                    zima::viewer::CandidateKind::Container);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() ==
                    "origin-reference") {
                const auto semantic = item->data(0, Qt::UserRole + 5)
                    .toString().toStdString();
                const auto owner = item->data(0, Qt::UserRole + 6).isValid()
                    ? item->data(0, Qt::UserRole + 6).toString().toStdString()
                    : item->data(0, Qt::UserRole).toString().toStdString();
                viewer_->confirm_reference(owner, semantic,
                    item->data(0, Qt::UserRole + 1).toString().toStdString(),
                    (semantic == "origin:point" || semantic == "point")
                        ? zima::viewer::CandidateKind::Vertex
                        : semantic.starts_with("origin:axis:") ||
                              semantic.starts_with("axis:") || semantic.starts_with("centerline:from:")
                            ? zima::viewer::CandidateKind::Axis
                            : zima::viewer::CandidateKind::Plane);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() == "document-origin" ||
                item->data(0, Qt::UserRole + 3).toString() == "construction-origin") {
                viewer_->confirm_origin(
                    item->data(0, Qt::UserRole).toString().toStdString(),
                    item->data(0, Qt::UserRole + 1).toString().toStdString());
                return;
            }
            if (item->data(0,Qt::UserRole+3).toString()=="part-treatment-component") {
                const auto* part=workspace_.open_part(workspace_.active_document_id());
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                const auto* container=part ? part->session.document().find_container(id) : nullptr;
                const auto boundary=part ? part_history_rollback_boundary(id) : std::nullopt;
                if (!container || !boundary || !boundary->input_body) return;
                const auto route=static_cast<std::size_t>(item->data(0,Qt::UserRole+6).toInt());
                const int segment=item->data(0,Qt::UserRole+7).toInt();
                auto wire=zima::document::treatment_selection_wire(container->edge_treatment,route,
                    segment<0 ? std::nullopt : std::optional<std::size_t>{segment},boundary->input_body->mesh);
                const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                if (!path.empty()) {
                    zima::kernel::BodyResult override_body;
                    override_body.mesh.edges=std::move(wire);
                    const auto scene=workspace_.build_scene_with_part_override(
                        workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(path),
                        std::move(override_body));
                    wire.clear();
                    for (const auto& edge : scene.edges)
                        if (edge.reference.instance_path==path) wire.push_back(edge);
                }
                viewer_->set_feature_selected_edge_indices({});
                viewer_->confirm_container_component_wire(id,
                    item->data(0,Qt::UserRole+5).toString().toStdString(),std::move(wire),path);
                return;
            }
            if(item->data(0,Qt::UserRole+3).toString()=="part-sweep2d-sketch"){
                auto* part=workspace_.open_part(workspace_.active_document_id());
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                const auto* feature=part?part->session.document().find_container(id):nullptr;if(!feature)return;
                try{auto c=*feature;zima::document::PartDocument::reframe_sweep2d_sketches(c);const auto stage=item->data(0,Qt::UserRole+6).toUInt();
                    auto mesh=zima::sketcher::Sketch::from_serialized(c.sweep2d.sketch_data(stage)).viewer_mesh();
                    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                    if(!path.empty())for(auto& e:mesh.edges)for(auto& p:e.points)p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(path),p);
                    viewer_->confirm_container_component_wire(id,"sweep2d-sketch:"+std::to_string(stage),std::move(mesh.edges),path);
                }catch(const std::exception& e){state_->setText(QString::fromUtf8(e.what()));}return;
            }
            if(item->data(0,Qt::UserRole+3).toString()=="part-helical-sketch"){
                auto* part=workspace_.open_part(workspace_.active_document_id());
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                const auto* feature=part?part->session.document().find_container(id):nullptr;if(!feature)return;
                try{auto c=*feature;zima::document::PartDocument::reframe_helical_sketches(c);const auto stage=item->data(0,Qt::UserRole+6).toUInt();
                    auto mesh=zima::sketcher::Sketch::from_serialized(c.helical.sketches.at(stage)).viewer_mesh();
                    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                    if(!path.empty())for(auto& e:mesh.edges)for(auto& p:e.points)p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(path),p);
                    viewer_->confirm_container_component_wire(id,"helical-sketch:"+std::to_string(stage),std::move(mesh.edges),path);
                }catch(const std::exception& e){state_->setText(QString::fromUtf8(e.what()));}return;
            }
            if (item->data(0,Qt::UserRole+3).toString()=="part-opening-component") {
                const auto* part=workspace_.open_part(workspace_.active_document_id());
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                const auto* opening=part ? part->session.document().find_container(id) : nullptr;
                if (!opening) return;
                const auto role=item->data(0,Qt::UserRole+5).toString().toStdString();
                const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                viewer_->set_feature_selected_edge_indices({});
                viewer_->confirm_container_component(id,role,
                    opening_component_edges(*opening,role,viewer_->mesh(),path),path);
                return;
            }
            if (item->data(0, Qt::UserRole + 3).toString() == "part-container" ||
                item->data(0, Qt::UserRole + 3).toString() == "assembly-weld" ||
                item->data(0, Qt::UserRole + 3).toString() == "assembly-cut" ||
                item->data(0, Qt::UserRole + 3).toString() ==
                    "part-hole-component") {
                const auto owner_id =
                    item->data(0, Qt::UserRole).toString().toStdString();
                std::string path;
                for(auto* row=item;row&&path.empty();row=row->parent())path=row->data(0,Qt::UserRole+1).toString().toStdString();
                if(path.empty())viewer_->confirm_container(owner_id);
                else viewer_->confirm_reference(owner_id,{},path,zima::viewer::CandidateKind::Container);
            } else if (item->data(0, Qt::UserRole + 3).toString() == "part-body" ||
                       item->data(0, Qt::UserRole + 3).toString() == "part-body-boolean") {
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* part = workspace_.open_part(workspace_.active_document_id());
                if(part)if(const auto* body=part->session.document().body_history.find(id);body&&body->derived_copy) {
                    viewer_->confirm_reference(id,{},workspace_.active_occurrence_path(),viewer::CandidateKind::Container);
                    return;
                }
                if (part && !part->session.calculated_boundaries().empty()) {
                    const auto& cache = part->session.calculated_boundaries().back();
                    const auto& outputs = item->data(0, Qt::UserRole + 3).toString() == "part-body"
                        ? cache.body_inputs : cache.body_outputs;
                    const auto found = outputs.find(id);
                    if (found != outputs.end()) viewer_->confirm_container_component_wire(id, "body", found->second->mesh.edges, {});
                    else viewer_->clear_selection();
                } else viewer_->clear_selection();
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                           "part-result-body") {
                const auto* part = workspace_.open_part(workspace_.active_document_id());
                if (part && !part->session.document().body_history.bodies().empty() &&
                    !part->session.calculated_boundaries().empty())
                    viewer_->confirm_container_component_wire(part->session.document().document_id,
                        "document-result", part->session.calculated_boundaries().back().mesh.edges, {});
                else viewer_->confirm_result_body();
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                           "part-container-entity" || item->data(0,Qt::UserRole+3)=="feature-operation") {
                viewer_->confirm_container(
                    item->data(0, Qt::UserRole + 6).toString().toStdString());
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                           "construction-entity") {
                const auto semantic = item->data(0, Qt::UserRole + 5)
                    .toString().toStdString();
                viewer_->confirm_reference(
                    item->data(0, Qt::UserRole).toString().toStdString(), semantic,
                    item->data(0, Qt::UserRole + 1).toString().toStdString(),
                    semantic == "axis" ? zima::viewer::CandidateKind::Axis
                                       : zima::viewer::CandidateKind::Plane);
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                           "part-construction" ||
                       item->data(0, Qt::UserRole + 3).toString() ==
                           "assembly-construction") {
                return;
            } else {
                const auto path=item->data(0, Qt::UserRole + 1).toString().toStdString();
                if(!properties_dialog_&&!refreshing_scene_){assembly_dimension_path_.clear();update_assembly_dimension_visibility();}
                viewer_->confirm_occurrence(path);
                inspect_mechanism_selection(path);
                if(!properties_dialog_&&active_sketch_id_.empty()&&selected_items.size()>1) {
                    std::set<std::string> paths;
                    for(auto* row:selected_items) {
                        const auto value=row->data(0,Qt::UserRole+1).toString().toStdString();
                        if(value.empty())continue;
                        const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),assembly::InstancePath::decode(value));
                        if(address&&address->owner_assembly_document_id==workspace_.active_document_id())paths.insert(value);
                    }
                    std::set<viewer::EdgeKey> edges;
                    for(const auto& edge:viewer_->mesh().edges)if(!edge.construction&&!edge.parameter_seam)
                        for(const auto& selected:paths)if(edge.reference.instance_path.starts_with(selected)) {
                            edges.insert({edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path});break;
                        }
                    viewer_->set_feature_selected_edges(std::move(edges));
                }
                set_selected_component_origin(selected_items.size()==1?path:std::string{});
            }
        };
    connect(tree_, &QTreeWidget::itemSelectionChanged, this,
        [synchronize_tree_selection] { synchronize_tree_selection(); });
    connect(tree_, &QTreeWidget::itemSelectionChanged, this,
        &AssemblyWorkspaceWindow::update_body_color_actions);
    connect(tree_, &QTreeWidget::itemClicked, this,
        [this, synchronize_tree_selection](QTreeWidgetItem* item, int) {
            if(WireFemWorkspace::tree(*this,item,false))return;
            if(properties_dialog_&&properties_dialog_->objectName()=="mechanismDefinitionDialog") {synchronize_tree_selection();return;}
            if(item&&(accept_fem_distance_tree_reference(item)||accept_cam_tree_reference(item)||accept_render_tree_reference(item)||accept_fem_tree_reference(item)||accept_body_scale_tree_reference(item)))return;
            if (extrusion_target_dialog_ && item) {
                // Tree confirmation normally changes presentation only. An
                // active Up To field must also consume that exact candidate,
                // including a repeated click on an already selected plane.
                synchronize_tree_selection();
                if (const auto candidate=viewer_->confirmed_candidate())
                    accept_extrusion_target(*candidate);
                return;
            }
            if (local_origin_selection_active_ && item) {
                auto id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto role=item->data(0,Qt::UserRole+3).toString();
                if(role=="general-surface-boundary"||role=="loft-sketch")
                    for(int i=0;i<item->childCount();++i)
                        if(item->child(i)->data(0,Qt::UserRole+3)=="construction-origin") {
                            id=item->child(i)->data(0,Qt::UserRole).toString().toStdString();break;
                        }
                if (id.ends_with(":origin")) id.resize(id.size() - 7);
                zima::viewer::ViewerCandidate candidate;
                candidate.owner_id = id;
                candidate.instance_path = item->data(0, Qt::UserRole + 1).toString().toStdString();
                const auto kind = item->data(0, Qt::UserRole + 3).toString();
                if (!candidate.instance_path.empty() && (kind.endsWith("-occurrence") ||
                    (kind == "document-origin" && !selectable_local_origin_container_ids_.contains(id))))
                    candidate.kind = zima::viewer::CandidateKind::Occurrence;
                toggle_local_origin_visibility(candidate);
                return;
            }
            if (component_placement_dialog_) {
                synchronize_tree_selection(true);
                return;
            }
            // An Origin can already be selected when reference entry starts.
            // Such a click emits no itemSelectionChanged, but it must still
            // use the ordinary whole-Origin placement shortcut. A successful
            // earlier selection handler either rebuilt the Tree or finished
            // entry, so this does not start another placement transaction.
            if (item && ((primitive_reference_dialog_ && pending_primitive_reference_index_) ||
                        (construction_reference_dialog_ && pending_construction_reference_index_)) &&
                (item->data(0, Qt::UserRole + 3) == "document-origin" ||
                 item->data(0, Qt::UserRole + 3) == "construction-origin")) {
                synchronize_tree_selection();
                return;
            }
            if (item != nullptr &&
                item->data(0, Qt::UserRole + 3).toString() ==
                    QStringLiteral("assembly-insert-here")) {
                rebuild_insert_menu();
                insert_menu_->popup(QCursor::pos());
                return;
            }
            if (construction_reference_dialog_ != nullptr ||
                pending_construction_reference_index_ ||
                primitive_reference_dialog_ != nullptr ||
                pending_primitive_reference_index_ ||
                extrusion_target_dialog_ != nullptr ||
                edge_treatment_selection_ || shell_face_selection_active_ ||
                drill_point_face_selection_active_ ||
                sketch_external_reference_active_ || sketch_trim_active_ ||
                sketch_offset_dialog_ || sketch_mirror_active_ || sketch_coincident_active_ ||
                sketch_midpoint_active_ || sketch_symmetric_active_ ||
                sketch_concentric_active_ || sketch_tangent_active_ ||
                sketch_common_tangent_active_ ||
                sketch_segment_pair_active_ || sketch_point_dimension_active_ ||
                sketch_universal_dimension_active_) return;
            synchronize_tree_selection();
        });
    connect(tree_, &QTreeWidget::itemDoubleClicked, this,
        [this, synchronize_tree_selection, pose_figure](QTreeWidgetItem* item,int) {
            if(WireFemWorkspace::tree(*this,item,true))return;
            if(!item||properties_dialog_||tree_edit_dialog_||!active_sketch_id_.empty()||
                pending_profile_feature_||tree_->property("commandSelectionActive").toBool())return;
            const auto role=item->data(0,Qt::UserRole+3).toString();
            auto owner=item->data(0,Qt::UserRole).toString().toStdString();
            const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
            if(role=="simulation-analysis"||role=="pressure-loads") {
                if(section_dialog_)return;
                const auto doc=item->data(0,Qt::UserRole+2).toString().toStdString();
                if(workspace_.active_document_id()!=doc||workspace_.active_occurrence_path()!=path)
                    activate_assembly_group(role=="simulation-analysis"?item->parent():item->parent()->parent());
                if(workspace_.active_document_id()==doc&&workspace_.active_occurrence_path()==path)
                    findChild<QAction*>("combinedPressureAction")->trigger();
                return;
            }
            if(role=="exploded-view"){show_explosion(item->data(0,Qt::UserRole).toString().toStdString());return;}
            if(role=="document-simulations"){activate_assembly_group(item);return;}
            if(role=="part-body"&&!section_dialog_&&path.empty()&&
               workspace_.active_document_id()==workspace_.displayed_document_id()) {
                if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
                    if(const auto* body=part->session.document().body_history.find(owner);
                       body&&!body->suppressed&&!body->derived_copy&&!body->scale&&!body->link) {
                        activate_body(owner);return;
                    }
            }
            if((role=="model-file"||role=="part-result-body")&&!section_dialog_) {
                if(workspace_.open_part(workspace_.displayed_document_id()))activate_body({},role=="model-file");
                else if(role=="model-file")activate_assembly_group(item);
                return;
            }
            if(!section_dialog_&&(role=="part-fem-group"||role=="part-cam-group"||role=="document-renders"||role=="assembly-fem-group")) {
                activate_assembly_group(item);
                return;
            }
            if(role.startsWith("document-section")&&!section_tree_editable(item))return;
            if(role=="part-flexibility-definition") {
                if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id())show_flexibility_properties(owner);
                return;
            }
            if(role=="mechanism-definition"||role=="mechanism-joint"||role=="mechanism-anchor"||role=="mechanism-motor") {
                if(item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                    item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                const auto id=item->data(0,role=="mechanism-definition"?Qt::UserRole:Qt::UserRole+4);
                const auto joint=role=="mechanism-joint"?item->data(0,Qt::UserRole).toString():QString{};
                activate_mechanism(id.toString().toStdString());
                if(role=="mechanism-definition")return;
                if(role=="mechanism-motor") {
                    if(auto* action=findChild<QAction*>("defineMechanismMotorAction"))action->trigger();
                    return;
                }
                const auto* prepared_motion=MechanismMotionController::find(this);
                if(role=="mechanism-definition"||item->data(0,Qt::UserRole+5).toBool()||
                    (role=="mechanism-joint"&&prepared_motion&&prepared_motion->active())) {
                    if(auto* motion=mechanism_controller(id.toString().toStdString());motion&&!motion->active())
                        if(auto* action=findChild<QAction*>("prepareMechanismAction")){action->setData(id);action->trigger();}
                    if(auto* motion=MechanismMotionController::find(this);motion&&!joint.isEmpty())motion->inspect_joint(joint.toStdString(),true);
                    return;
                }
                if(auto* action=findChild<QAction*>("defineMechanismAction")){action->setData(id);action->setProperty("mechanismJoint",joint);action->setProperty("mechanismMember",role=="mechanism-anchor"?item->data(0,Qt::UserRole):QVariant{});action->trigger();}return;
            }
            if(role=="print-study"||role=="print-simulation"||role=="print-plate"||role=="print-supports"||role=="print-filament"){
                if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id())
                    PrintWorkspace::activate(*this,owner,role);
                return;
            }
            if(role=="press-brake-study"){
                if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id())
                    PrintWorkspace::brake(*this,owner);
                return;
            }
            if(role=="cfd-study") {open_cfd_study(item);return;}
            if(role=="document-cfd"||role=="assembly-model-group"||role=="assembly-mechanisms-group") {
                activate_assembly_group(item);return;
            }
            if(active_application_==ApplicationMode::Mechanisms&&role.endsWith("-occurrence")) {inspect_mechanism_selection(path);return;}
            if(role=="assembly-render") {
                if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&path==workspace_.active_occurrence_path())
                    activate_assembly_render(owner);
                return;
            }
            if(role=="assembly-fem") {
                if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&path==workspace_.active_occurrence_path())activate_assembly_fem(owner);
                return;
            }
            if(role=="model-symbol"){show_model_symbol_properties(owner);return;}
            if(role=="render-object"){select_render_object(owner,true);return;}
            if(role=="fem-condition"){select_fem_condition(owner,true);return;}
            const auto component=role=="part-opening-component"?item->data(0,Qt::UserRole+5).toString().toStdString():std::string{};
            if(role=="part-container-entity")owner=item->data(0,Qt::UserRole+6).toString().toStdString();
            if(const auto* part=workspace_.open_part(
                    workspace_.active_document_id())) {
                const auto interaction_owner=sheet_profile_interaction_owner(
                    part->session.document(),owner);
                if(interaction_owner!=owner) {
                    owner=interaction_owner;
                    select_container(owner);
                }
            }
            synchronize_tree_selection();
            if(role.endsWith("-occurrence")&&!path.empty()) {
                if(show_pattern_occurrence_dimensions(path))return;
                assembly_dimension_path_=path;update_assembly_dimension_visibility();return;
            }
            if(role=="part-container"||role=="part-container-entity"||role=="feature-operation"||role=="part-opening-component"||
                role=="part-body"||role=="part-construction"||role=="assembly-construction"||
                role=="assembly-cut"||role=="assembly-sketch-container"||role=="part-sketch"||
                role=="assembly-sketch"||role=="document-section") {
                if ((role=="part-container" || role=="part-container-entity") && pose_figure(owner,path)) return;
                show_parameter_dimensions(owner,component);
                // refresh_scene owns the authored Part-feature wire. Retain
                // the existing explicit inspection path for other Tree roles.
                const auto* part=workspace_.open_part(workspace_.active_document_id());
                if(!part||!part->session.document().find_container(owner))
                    viewer_->set_container_inspection(owner,path);
            }
        });
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    tree_context_menu_ =
        [this, synchronize_tree_selection, figure_for, can_pose, pose_figure](QTreeWidgetItem* item,const QPoint& position) {
            if(item&&item->data(0,Qt::UserRole+3)=="feature-group"){
                QMenu menu(this);
                add_feature_group_action(menu,item);
                if(!menu.isEmpty())menu.exec(tree_->viewport()->mapToGlobal(position));
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3).toString().startsWith("passive-")){
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty()||WireFemWorkspace::active(*this))return;
                const auto kind=item->data(0,Qt::UserRole+3).toString().mid(8);
                const bool body=kind=="part-body";
                if(!body&&kind!="part-body-boolean"&&kind!="part-container"&&kind!="part-construction"&&kind!="part-sketch"&&
                   kind!="assembly-frame"&&kind!="assembly-weld"&&kind!="assembly-sketch-container"&&
                   kind!="assembly-sketch"&&kind!="assembly-cut"&&kind!="assembly-construction")return;
                QMenu menu(this);
                auto* edit=menu.addAction(resource_icon(body?"properties":"edit"),body?tr("Vlastnosti…"):tr("Upravit"));
                edit->setObjectName("editOccurrenceHistory");
                if(exec_tree_menu(menu,item,position)==edit)edit_occurrence_history(item);
                return;
            }
            const auto group_activation=[&](QMenu& menu) {
                const auto role=item->data(0,Qt::UserRole+3).toString();
                const bool current=item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&
                    item->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path();
                const bool active=current&&(
                    (role=="document-simulations"&&active_application_==ApplicationMode::Simulations)||
                    (role=="document-renders"&&active_application_==ApplicationMode::Render&&!active_render_body())||
                    (role=="document-cfd"&&active_application_==ApplicationMode::Cfd)||
                    (role=="part-cam-group"&&active_application_==ApplicationMode::Cam&&!active_cam_body())||
                    ((role=="part-fem-group"||role=="assembly-fem-group")&&active_application_==ApplicationMode::Fem&&
                        !active_fem_body()&&!WireFemWorkspace::active(*this)));
                auto* action=add_activation_action(menu,item->icon(0),active);
                action->setObjectName("activateToolGroupAction");
                return action;
            };
            if(item&&(item->data(0,Qt::UserRole+3)=="simulation-analysis"||item->data(0,Qt::UserRole+3)=="pressure-loads")) {
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                QMenu menu(this);
                auto* activate=add_activation_action(menu,item->icon(0),false);
                if(exec_tree_menu(menu,item,position)==activate)tree_->itemDoubleClicked(item,0);
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="document-simulations") {
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                QMenu menu(this);
                auto* activate=group_activation(menu);
                if(exec_tree_menu(menu,item,position)==activate)activate_assembly_group(item);
                return;
            }
            const bool file_menu=item&&item->data(0,Qt::UserRole+3)=="model-file";
            if(file_menu) {
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                item=model_tree_root(tree_);
                if(!item)return;
            }
            if(WireFemWorkspace::study_menu(*this,item,position))return;
            if(WireFemWorkspace::active(*this)){
                if(!item||properties_dialog_)return;
                const auto role=item->data(0,Qt::UserRole+3);
                if(role=="part-fem-group"||role=="assembly-fem-group"){
                    QMenu menu(this);
                    auto* create=menu.addAction(resource_icon("fem"),tr("Create member FEM"));
                    if(exec_tree_menu(menu,item,position)==create)WireFemWorkspace::start(*this);
                }else if(role=="wire-fem"){
                    QMenu menu(this);
                    auto* edit=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                    if(exec_tree_menu(menu,item,position)==edit)WireFemWorkspace::tree(*this,item,true);
                }
                return;
            }
            if (construction_reference_dialog_ != nullptr ||
                pending_construction_reference_index_ ||
                primitive_reference_dialog_ != nullptr ||
                pending_primitive_reference_index_) return;
            if(item && workspace_.open_assembly(workspace_.displayed_document_id())) {
                const auto role=item->data(0,Qt::UserRole+3).toString();
                const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                if((role=="document-origin" || role=="origin-reference") && !path.empty()) {
                    const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(path));
                    const auto* owner=address?workspace_.open_assembly(address->owner_assembly_document_id):nullptr;
                    const auto* occurrence=owner?owner->session.document().find_occurrence(address->occurrence_id):nullptr;
                    if(!occurrence || item->data(0,Qt::UserRole).toString().toStdString()!=occurrence->source_document_id+":origin")return;
                    const bool required=component_placement_dialog_ && properties_dialog_instance_path_==path;
                    const bool visible=required || shown_occurrence_origin_paths_.contains(path) || visible_occurrence_origin_paths_.contains(path);
                    QMenu menu(this);menu.setObjectName("occurrenceOriginMenu");
                    auto* visibility=menu.addAction(resource_icon("origin"),visible?tr("Skrýt počátek"):tr("Zobrazit počátek"));
                    visibility->setObjectName("occurrenceOriginVisibilityAction");
                    visibility->setEnabled(!required);
                    if(menu.exec(tree_->viewport()->mapToGlobal(position))==visibility) {
                        if(visible){shown_occurrence_origin_paths_.erase(path);visible_occurrence_origin_paths_.erase(path);}
                        else shown_occurrence_origin_paths_.insert(path);
                        shade_hidden_tree_geometry(item,visible);
                        viewer_->clear_selection();tree_->clearSelection();viewer_->update();
                    }
                    return;
                }
            }
            if(explosion_menu(item,position)||tolerance_menu(item,position)||measurement_context_menu(item,position)||section_context_menu(item,position))return;
            if(item&&item->data(0,Qt::UserRole+3)=="assembly-construction"&&item->parent()&&
               item->parent()->data(0,Qt::UserRole+3)=="mechanism-definition") {
                if(properties_dialog_||!active_sketch_id_.empty()||
                    item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                    item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                const auto* owner=workspace_.open_assembly(workspace_.active_document_id());
                const auto* point=owner?owner->session.document().find_construction(id):nullptr;
                if(!point||point->kind!=document::ConstructionKind::Point)return;
                QMenu menu(this);menu.setObjectName("mechanismGripMenu");
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));remove->setObjectName("deleteMechanismGripAction");
                const auto* selected=exec_tree_menu(menu,item,position);
                if(selected==properties) {
                    if(auto* motion=MechanismMotionController::find(this))motion->retire();
                    show_construction_properties(document::ConstructionKind::Point,id);
                }else if(selected==remove)delete_part_object(id,QStringLiteral("assembly-construction"),false);
                return;
            }
            if(item&&(item->data(0,Qt::UserRole+3)=="mechanism-definition"||item->data(0,Qt::UserRole+3)=="mechanism-joint"||item->data(0,Qt::UserRole+3)=="mechanism-anchor"||item->data(0,Qt::UserRole+3)=="mechanism-motor")) {
                if(properties_dialog_||!active_sketch_id_.empty()||
                    item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                    item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                const bool joint=item->data(0,Qt::UserRole+3)=="mechanism-joint";
                const bool anchor=item->data(0,Qt::UserRole+3)=="mechanism-anchor";
                const bool motor=item->data(0,Qt::UserRole+3)=="mechanism-motor";
                const auto member_id=anchor?item->data(0,Qt::UserRole).toString():QString{};
                const auto id=item->data(0,(joint||anchor||motor)?Qt::UserRole+4:Qt::UserRole).toString();
                const auto joint_id=joint?item->data(0,Qt::UserRole).toString():QString{};
                const bool inferred=item->data(0,Qt::UserRole+5).toBool();
                QMenu menu(this);menu.setObjectName("mechanismDefinitionMenu");
                auto* activate=(!joint&&!anchor&&!motor)?add_activation_action(menu,item->icon(0),
                    active_application_==ApplicationMode::Mechanisms&&selected_mechanism_id()==id.toStdString()):nullptr;
                if(activate)activate->setObjectName("activateMechanismAction");
                auto* properties=menu.addAction(resource_icon("properties"),motor?tr("Motor properties"):(inferred||(!joint&&!anchor))?tr("Evaluate constraints"):tr("Vlastnosti…"));
                properties->setObjectName("editMechanismDefinitionAction");
                auto* remove=(joint||anchor||motor)?nullptr:menu.addAction(resource_icon("delete"),tr("Odstranit"));if(remove)remove->setObjectName("removeMechanismDefinitionAction");
                const auto* selected=exec_tree_menu(menu,item,position);
                if(activate&&selected==activate)activate_mechanism(id.toStdString());
                else if(selected==properties) {
                    activate_mechanism(id.toStdString());
                    if(motor) {
                        if(auto* action=findChild<QAction*>("defineMechanismMotorAction"))action->trigger();
                        return;
                    }
                    if(inferred||(!joint&&!anchor)) {
                        if(auto* action=findChild<QAction*>("prepareMechanismAction")){action->setData(id);action->trigger();}
                        if(auto* motion=MechanismMotionController::find(this);motion&&inferred)motion->inspect_joint(joint_id.toStdString(),true);
                        return;
                    }
                    if(auto* action=findChild<QAction*>("defineMechanismAction")){action->setData(id);action->setProperty("mechanismJoint",joint_id);action->setProperty("mechanismMember",member_id);action->trigger();}
                }else if(remove&&selected==remove) {
                    if(auto* owner=workspace_.open_assembly(workspace_.active_document_id())) {
                        auto next=owner->session.document();
                        if(std::erase_if(next.mechanisms,[&](const auto& m){return m.id==id.toStdString();}))owner->session.commit(std::move(next));
                        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                    }
                }
                return;
            }
            if(item&&(item->data(0,Qt::UserRole+3)=="print-study"||item->data(0,Qt::UserRole+3)=="print-simulation")){
                const auto role=item->data(0,Qt::UserRole+3).toString();
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty()||
                    item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id())return;
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                QMenu menu(this);
                auto* activate=menu.addAction(tr("Aktivovat"));
                menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                if(auto* selected=exec_tree_menu(menu,item,position)){
                    if(selected==activate)PrintWorkspace::activate(*this,id,role);
                    else if(role=="print-simulation")PrintWorkspace::simulation(*this,id,selected==remove);
                    else PrintWorkspace::edit(*this,id,selected==remove);
                }
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="press-brake-study"){
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty()||
                   item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id())return;
                const auto study=item->data(0,Qt::UserRole).toString().toStdString();
                QMenu menu(this);
                menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                if(auto* chosen=exec_tree_menu(menu,item,position))show_press_brake(study,chosen==remove);
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="cfd-study") {
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                QMenu menu(this);
                auto* edit=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                if(auto* chosen=exec_tree_menu(menu,item,position))open_cfd_study(item,chosen==remove);
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="document-cfd") {
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                const auto owner=item->data(0,Qt::UserRole+2).toString().toStdString();
                const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                const auto current=[&] {
                    return owner==workspace_.active_document_id()&&path==workspace_.active_occurrence_path()&&
                           active_application_==ApplicationMode::Cfd;
                };
                QMenu menu(this);
                group_activation(menu);
                // Activate the exact branch before dispatching its existing command.
                QMap<QAction*,QAction*> commands;
                for(const auto* name:{"airfoilFlowAction","externalFlowAction","pipeNetworkAction"})
                    if(auto* action=findChild<QAction*>(name)) {
                        if(action->objectName()=="pipeNetworkAction"&&!workspace_.open_assembly(owner))continue;
                        auto* entry=menu.addAction(action->icon(),action->text());
                        entry->setObjectName(action->objectName());
                        entry->setEnabled(action->isEnabled());
                        commands.insert(entry,action);
                    }
                auto* selected=exec_tree_menu(menu,item,position);
                if(!selected)return;
                if(!current())activate_assembly_group(item);
                if(current())if(auto* action=commands.value(selected))action->trigger();
                return;
            }
            if(item&&((item->parent()&&item->data(0,Qt::UserRole+3)=="assembly-model-group"&&item!=model_tree_root(tree_))||
                      item->data(0,Qt::UserRole+3)=="assembly-mechanisms-group")) {
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                const bool mechanisms=item->data(0,Qt::UserRole+3)=="assembly-mechanisms-group";
                const bool active=item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&
                    item->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path()&&
                    active_application_==(mechanisms?ApplicationMode::Mechanisms:ApplicationMode::Assembly);
                QMenu menu(this);menu.setObjectName("assemblyGroupMenu");
                auto* activate=add_activation_action(menu,item->icon(0),active&&(!mechanisms||selected_mechanism_id().empty()));
                if(activate)activate->setObjectName("activateAssemblyGroupAction");
                auto* create=mechanisms?menu.addAction(resource_icon("new"),tr("Create mechanism")):nullptr;
                if(create)create->setObjectName("createMechanismFromGroupAction");
                const auto* selected=exec_tree_menu(menu,item,position);
                if(activate&&selected==activate)activate_assembly_group(item);
                else if(create&&selected==create) {
                    // Activation can rebuild the Tree. Never fall through to the
                    // previous owner when switching to this occurrence failed.
                    const auto owner=item->data(0,Qt::UserRole+2).toString().toStdString();
                    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
                    activate_assembly_group(item);
                    if(active_application_!=ApplicationMode::Mechanisms||workspace_.active_document_id()!=owner||
                        workspace_.active_occurrence_path()!=path)return;
                    if(auto* action=findChild<QAction*>("createMechanismAction"))action->trigger();
                }
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="part-flexibility-definition") {
                if(properties_dialog_||!active_sketch_id_.empty()||item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id())return;
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                QMenu menu(this);menu.setObjectName("flexibilityGroupMenu");
                auto* edit=menu.addAction(resource_icon("properties"),tr("Flexibility properties"));
                edit->setObjectName("defineFlexibilityAction");
                auto* preview=menu.addAction(resource_icon("mech"),tr("Preview flexibility"));
                preview->setObjectName("previewFlexibilityAction");
                preview->setEnabled(workspace_.active_document_id()==workspace_.displayed_document_id());
                auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected=exec_tree_menu(menu,item,position);
                if(selected==edit)show_flexibility_properties(id);
                else if(selected==preview)show_flexibility_preview(id);
                else if(selected==remove)if(auto* part=workspace_.open_part(workspace_.active_document_id())) {
                    delete FlexibilityMotionController::find(this);
                    auto next=part->session.document();std::erase_if(next.flexibility,[&](const auto& value){return value.id==id;});
                    next.reference_errors.erase(id);
                    part->session.commit_metadata(std::move(next));refresh_tabs();refresh_scene();
                }
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="assembly-frame") {
                if(properties_dialog_||!active_sketch_id_.empty()||item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                        item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* dissolve=menu.addAction(resource_icon("dxf-explode"),tr("Dissolve frame"));
                menu.addSeparator();
                auto* remove=menu.addAction(resource_icon("delete"),tr("Delete"));
                remove->setObjectName("deleteFrameAction");
                const auto owner=workspace_.active_document_id(),path=workspace_.active_occurrence_path();
                const auto* selected=exec_tree_menu(menu,item,position);
                if(owner!=workspace_.active_document_id()||path!=workspace_.active_occurrence_path())return;
                if(selected==properties)show_frame_layout(id);
                else if(selected==dissolve)dissolve_frame(id);
                else if(selected==remove&&QMessageBox::question(this,tr("Delete"),
                        tr("Delete this frame and its members from the assembly? The source sketches and part files will be kept."),
                        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){
                    if(owner!=workspace_.active_document_id()||path!=workspace_.active_occurrence_path()||
                            properties_dialog_||!active_sketch_id_.empty())return;
                    const auto* state=workspace_.open_assembly(owner);
                    if(!state)return;
                    const auto& doc=state->session.document();
                    const auto frame=std::ranges::find(doc.frames,id,&assembly::FrameDefinition::id);
                    if(frame==doc.frames.end())return;
                    // A shared Part can also occur outside this frame. Only
                    // the frame's own occurrence IDs participate in removal.
                    std::vector<std::string> ids;
                    for(const auto& p:frame->positions)if(doc.find_occurrence(p.occurrence))ids.push_back(p.occurrence);
                    const auto identity=state->runtime_identity;
                    const auto generation=state->session.data_generation();
                    try{
                        ui::OperationActivity::Scope activity(operation_activity_,tr("Odstranit objekty"),nullptr,
                            ui::OperationActivity::Presentation::Immediate);
                        auto next=run_background_task([sources=workspace_,owner,ids,id]{
                            kernel::OcctKernel kernel;
                            auto draft=ids.empty()?sources.open_assembly(owner)->session.document():
                                workspace::prepare_component_removal(sources,kernel,owner,ids);
                            std::erase_if(draft.frames,[&](const auto& f){return f.id==id;});
                            return draft;
                        },viewer_);
                        auto* current=workspace_.open_assembly(owner);
                        if(!current||current->runtime_identity!=identity||current->session.data_generation()!=generation)
                            throw std::runtime_error("The Assembly changed while removing a component. Repeat the operation.");
                        current->session.commit(std::move(next));
                        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                    }catch(const std::exception& error){
                        QMessageBox::warning(this,tr("Komponentu nelze odstranit"),tr(error.what()));
                    }
                }
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="assembly-weld") {
                if(properties_dialog_||!active_sketch_id_.empty()||item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                        item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                auto* state=workspace_.open_assembly(workspace_.active_document_id());
                if(!state)return;
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                auto next=state->session.document();
                const auto weld=std::ranges::find(next.welds,id,&assembly::Weld::id);
                if(weld==next.welds.end())return;
                QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                properties->setEnabled(!weld->suppressed);
                auto* toggle=menu.addAction(resource_icon(weld->suppressed?"restore":"suppress"),weld->suppressed?tr("Obnovit"):tr("Potlačit"));
                toggle->setObjectName("weldSuppressionAction");
                auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected=exec_tree_menu(menu,item,position);
                if(selected==properties){show_assembly_weld_properties(id);return;}
                if(selected==remove)next.welds.erase(weld);
                else if(selected==toggle) {
                    if(weld->suppressed) {
                        weld->suppressed=false;
                        try{workspace::calculate_weld(next,*weld);}
                        catch(const std::exception& e){state_->setText(tr(e.what()));return;}
                    }else {weld->suppressed=true;weld->invalidate();}
                }else return;
                next.synchronize_history();
                state->session.commit(std::move(next));
                preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                return;
            }
            if(item&&(item->data(0,Qt::UserRole+3)=="assembly-fem"||item->data(0,Qt::UserRole+3)=="assembly-fem-group")) {
                if(properties_dialog_||!active_sketch_id_.empty()||item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                        item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                QMenu menu(this);const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                if(item->data(0,Qt::UserRole+3)=="assembly-fem-group") {
                    auto* activate=group_activation(menu);
                    auto* create=menu.addAction(resource_icon("fem"),tr("Create solid FEM"));
                    create->setObjectName("createFemFromGroupAction");
                    auto* truss=menu.addAction(resource_icon("fem"),tr("Create member FEM"));
                    auto* selected=exec_tree_menu(menu,item,position);
                    if(selected==activate)activate_assembly_group(item);
                    else if(selected==create)show_assembly_fem_properties();
                    else if(selected==truss)WireFemWorkspace::start(*this);
                }else {
                    auto* activate=add_activation_action(menu,item->icon(0),active_fem_body()&&active_fem_id()==id);
                    auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                    auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));const auto* selected=exec_tree_menu(menu,item,position);
                    if(selected==activate)activate_assembly_fem(id);else if(selected==properties)show_assembly_fem_properties(id);else if(selected==remove)remove_assembly_fem(id);
                }
                return;
            }
            if(item&&(item->data(0,Qt::UserRole+3)=="part-fem-group"||item->data(0,Qt::UserRole+3)=="part-cam-group")) {
                if(properties_dialog_||section_dialog_||!active_sketch_id_.empty()||
                    workspace_.active_document_id()!=workspace_.displayed_document_id())return;
                const bool cam=item->data(0,Qt::UserRole+3)=="part-cam-group";
                QMenu menu(this);
                auto* activate=group_activation(menu);
                auto* create=menu.addAction(resource_icon(cam?"cam":"fem"),cam?tr("Create CAM"):tr("Create solid FEM"));
                create->setObjectName(cam?"createCamFromGroupAction":"createFemFromGroupAction");
                auto* brake=cam?menu.addAction(resource_icon("press-brake"),tr("Create press brake study")):nullptr;
                if(brake){
                    brake->setObjectName("createBrakeFromGroupAction");
                    brake->setEnabled(!tree_edit_dialog_&&!workspace_.part_read_only(workspace_.active_document_id()));
                }
                auto* truss=cam?nullptr:menu.addAction(resource_icon("fem"),tr("Create member FEM"));
                auto* selected=exec_tree_menu(menu,item,position);
                if(selected==activate)activate_assembly_group(item);
                else if(brake&&selected==brake)show_press_brake();
                else if(truss && selected==truss)WireFemWorkspace::start(*this);
                else if(selected==create) {
                    activate_body({});
                    if(cam)show_cam_body_properties();else show_fem_body_properties();
                }
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="document-renders") {
                if(properties_dialog_||!active_sketch_id_.empty())return;
                const bool assembly=workspace_.open_assembly(workspace_.active_document_id())!=nullptr;
                if(assembly&&(item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                    item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path()))return;
                if(!assembly&&workspace_.active_document_id()!=workspace_.displayed_document_id())return;
                QMenu menu(this);
                auto* activate=group_activation(menu);
                auto* create=menu.addAction(resource_icon("render"),tr("Create Render"));
                create->setObjectName("createRenderFromGroupAction");
                auto* selected=exec_tree_menu(menu,item,position);
                if(selected==activate)activate_assembly_group(item);
                else if(selected==create){if(!assembly)activate_body({});show_render_body_properties();}
                return;
            }
            if(item&&item->data(0,Qt::UserRole+3)=="assembly-render") {
                if(properties_dialog_||!active_sketch_id_.empty()||
                    item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
                    item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                QMenu menu(this);
                auto* activate=add_activation_action(menu,item->icon(0),active_render_body()&&active_render_id()==id);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* gallery=menu.addAction(resource_icon("template-image"),tr("Render gallery"));
                auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected=exec_tree_menu(menu,item,position);
                if(selected==activate)activate_assembly_render(id);
                else if(selected==properties)show_render_body_properties(id);
                else if(selected==gallery){activate_assembly_render(id);show_render_result();}
                else if(selected==remove)remove_assembly_render(id);
                return;
            }
            if(item&&workspace_.open_drawing(workspace_.displayed_document_id())&&
                item->data(0,Qt::UserRole+3).toString()!="drawing-document") {
                if(properties_dialog_)return;
                if(!item->isSelected())tree_->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect);
                synchronize_tree_selection();
                QMenu menu(this);menu.setObjectName("drawingTreeSelectionMenu");
                add_tree_rename_action(menu,item);
                drawing_workspace_->populate_selection_menu(menu);
                if(!menu.isEmpty())menu.exec(tree_->viewport()->mapToGlobal(position));
                return;
            }
            if (!tree_item_context_menu_enabled(item)) {
                const auto& owner=workspace_.active_document_id();
                if(workspace_.part_read_only(owner)) {
                    // The ordinary Body menu contains write operations. Offer
                    // just navigation for the active read-only occurrence.
                    if(!item||properties_dialog_||!active_sketch_id_.empty()||
                       item->data(0,Qt::UserRole+3)!="part-body"||
                       item->data(0,Qt::UserRole+1).toString().toStdString()!=workspace_.active_occurrence_path())return;
                    const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                    const auto& graph=workspace_.open_part(owner)->session.document().body_history;
                    const auto* body=graph.find(id);
                    if(!body||body->suppressed||body->derived_copy||body->scale||body->link)return;
                    QMenu menu(this);menu.setObjectName("partActivationMenu");
                    auto* activate=add_activation_action(menu,item->icon(0),graph.active_body_id()==id);
                    activate->setObjectName("activateBodyAction");
                    if(menu.exec(tree_->viewport()->mapToGlobal(position))==activate)activate_body(id);
                    return;
                }
                QMenu menu(this);add_tree_rename_action(menu,item);
                if(!menu.isEmpty())menu.exec(tree_->viewport()->mapToGlobal(position));
                return;
            }
            if (item->data(0,Qt::UserRole+3)=="assembly-model-group" && item==model_tree_root(tree_) &&
                    active_sketch_id_.empty() && workspace_.open_assembly(workspace_.displayed_document_id()) && !properties_dialog_) {
                QMenu menu(this);menu.setObjectName("assemblyGroupMenu");
                const bool active=workspace_.active_occurrence_path().empty()&&
                    workspace_.active_document_id()==workspace_.displayed_document_id()&&active_application_==ApplicationMode::Assembly&&
                    file_menu==file_overviews_.contains(workspace_.displayed_document_id());
                auto* activate=add_activation_action(menu,item->icon(0),active);
                activate->setObjectName("activateTopAssemblyAction");
                add_assembly_show_all_action(menu,workspace_,workspace_.displayed_document_id(),{},[this] {
                    preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                });
                auto* insert = menu.addAction(resource_icon("skeleton"), tr("Vložit Skeleton…"));
                insert->setObjectName("insertSkeletonAction");
                const auto* owner = workspace_.open_assembly(workspace_.active_document_id());
                insert->setEnabled(owner && workspace_.active_occurrence_path().empty() &&
                    std::ranges::none_of(owner->session.document().components, [](const auto& value) { return zima::assembly::is_skeleton(value); }));
                auto* parameters = menu.addAction(resource_icon("parameters"), tr("Parametry…"));
                parameters->setObjectName("treeDocumentParametersAction");
                auto* family = menu.addAction(resource_icon("family-table"), family_table_action_->text());
                family->setObjectName("treeFamilyTableAction");
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == activate) {
                    if(!workspace_.active_occurrence_path().empty())deactivate_active_occurrence_for_test();
                    set_active_application(ApplicationMode::Assembly,file_menu);
                }
                else if (selected == insert) insert_component_from_file(true);
                else if (selected == parameters) edit_parameters_for_document(workspace_.displayed_document_id());
                else if (selected == family) edit_family_table_for_document(workspace_.displayed_document_id());
                return;
            }
            const auto step_kind = item->data(0, Qt::UserRole + 3).toString();
            if(step_kind=="fem-condition"&&!properties_dialog_) {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();if(!active_fem_condition(id))return;QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                properties->setObjectName("femConditionPropertiesAction");remove->setObjectName("femConditionRemoveAction");
                const auto* selected=exec_tree_menu(menu,item,position);if(selected==properties)show_tree_item_properties(item);else if(selected==remove)remove_fem_condition(id);return;
            }
            if(step_kind=="cam-setup") {
                if(properties_dialog_)return;QMenu menu(this);auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                properties->setObjectName("camSetupPropertiesAction");if(exec_tree_menu(menu,item,position)==properties)show_tree_item_properties(item);return;
            }
            if(step_kind=="render-object") {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();if(!active_render_object(id)||properties_dialog_)return;QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                QAction* view=nullptr;if(active_render_object(id)->kind==document::RenderObjectKind::Camera){view=menu.addAction(resource_icon("view-perspective"),tr("View from camera"));view->setObjectName("renderViewFromCameraAction");}
                const auto* selected=exec_tree_menu(menu,item,position);if(selected==properties)show_tree_item_properties(item);else if(selected==remove)remove_render_object(id);
                else if(view&&selected==view)if(const auto* camera=active_render_object(id))view_from_render_camera(*camera);return;
            }
            if((active_fem_body()||active_render_body()||active_cam_body())&&step_kind!="part-body"&&step_kind!="part-result-body"&&step_kind!="part-body-boolean")return;
            if(step_kind=="feature-operation") {
                if(properties_dialog_)return;
                QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                properties->setObjectName("featureOperationPropertiesAction");
                if(exec_tree_menu(menu,item,position)==properties)show_tree_item_properties(item);
                return;
            }
            if(step_kind=="template-image"&&!properties_dialog_) {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                properties->setObjectName("templateImagePropertiesAction");remove->setObjectName("templateImageRemoveAction");
                const auto* chosen=exec_tree_menu(menu,item,position);
                if(chosen==properties)show_template_image_properties(id);else if(chosen==remove)remove_template_image(id);return;
            }
            if((step_kind=="sketch-symbol"||step_kind=="model-symbol")&&!properties_dialog_) {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                if(step_kind=="model-symbol")if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
                    remove->setEnabled(!workspace::mech_keyway_symbol_owner(part->session.document(),id));
                if(step_kind=="sketch-symbol")if(auto* explode=findChild<QAction*>("explodeSketchSymbolAction")) {
                    explode->setText(tr("Rozložit symbol"));explode->setData(QString::fromStdString(id));menu.insertAction(remove,explode);
                }
                const auto* chosen=menu.exec(tree_->viewport()->mapToGlobal(position));
                if(chosen==properties)show_symbol_properties(id);else if(chosen==remove)remove_symbol(id);return;
            }
            if(step_kind=="template-repeat-region"&&!properties_dialog_) {
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();QMenu menu(this);
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
                properties->setObjectName("templateRegionPropertiesAction");remove->setObjectName("templateRegionRemoveAction");
                const auto* chosen=exec_tree_menu(menu,item,position);
                if(chosen==properties)show_template_region_properties(id);else if(chosen==remove)remove_template_region(id);return;
            }
            if (step_kind == "part-result-body" && item==model_tree_root(tree_)) {
                if (properties_dialog_ || !active_sketch_id_.empty() ||
                    workspace_.open_part(workspace_.displayed_document_id()) == nullptr) return;
                QMenu menu(this);
                menu.setObjectName("partActivationMenu");
                const auto* link_target=workspace_.open_part(workspace_.active_document_id());
                const bool body_list=link_target&&active_application_==ApplicationMode::Modeling&&link_target->session.document().body_history.active_body_id().empty();
                const bool active=body_list&&(file_menu==file_overviews_.contains(workspace_.displayed_document_id()));
                auto* activate = add_activation_action(menu,item->icon(0),active);
                activate->setObjectName("activatePartAction");
                if(workspace_.part_read_only(workspace_.displayed_document_id())) {
                    auto* family=link_target&&!link_target->session.document().family_table.empty()&&
                        !is_part_family_member(workspace_,workspace_.displayed_document_id())
                        ?menu.addAction(resource_icon("family-table"),family_table_action_->text()):nullptr;
                    if(family)family->setObjectName("treeFamilyTableAction");
                    const auto selected=menu.exec(tree_->viewport()->mapToGlobal(position));
                    if(selected==activate)activate_body({},file_menu);
                    else if(family&&selected==family)edit_family_table_for_document(workspace_.displayed_document_id());
                    return;
                }
                auto* create_body = menu.addAction(resource_icon("result-body"), tr("Vytvořit těleso"));
                create_body->setObjectName("createBodyFromPartAction");
                auto* insert_body=menu.addAction(resource_icon("insert-component"),tr("Insert Body from Part…"));
                insert_body->setObjectName("insertLinkedBodyAction");
                insert_body->setEnabled(body_list&&workspace_.active_document_id()==workspace_.displayed_document_id());
                auto* parameters = menu.addAction(resource_icon("parameters"), tr("Parametry…"));
                parameters->setObjectName("treeDocumentParametersAction");
                auto* family = menu.addAction(resource_icon("family-table"), family_table_action_->text());
                family->setObjectName("treeFamilyTableAction");
                family->setEnabled(!is_part_family_member(workspace_,workspace_.displayed_document_id()));
                auto* manufacturing=menu.addAction(resource_icon("tolerance-analysis"),tr("Manufacturing tolerances"));
                manufacturing->setEnabled(workspace_.active_document_id()==workspace_.displayed_document_id());
                const auto selected=exec_tree_menu(menu,item,position);
                if(selected==manufacturing)show_manufacturing_tolerance();
                else if (selected==parameters) edit_parameters_for_document(workspace_.displayed_document_id());
                else if (selected==family) edit_family_table_for_document(workspace_.displayed_document_id());
                else if (selected==activate) activate_body({},file_menu);
                else if (selected==create_body) { activate_body({});show_body_properties(); }
                else if (selected==insert_body) insert_linked_body();
                return;
            }
            if (step_kind=="drawing-sheet") {
                QMenu menu(this);
                exec_tree_menu(menu,item,position);return;
            }
            if (step_kind=="drawing-view") {
                if (properties_dialog_) return;
                drawing_workspace_->select_view(item->data(0,Qt::UserRole).toString().toStdString());
                QMenu menu(this);
                for(const auto* id:{"editDrawingViewAction","projectDrawingViewAction","deleteDrawingViewAction"})
                    menu.addAction(drawing_workspace_->findChild<QAction*>(id));
                exec_tree_menu(menu,item,position);
                return;
            }
            if (item->parent() == nullptr) {
                if (properties_dialog_) return;
                QMenu menu(this);
                auto* parameters = menu.addAction(resource_icon("parameters"), tr("Parametry…"));
                parameters->setObjectName("treeDocumentParametersAction");
                QAction* family{};
                if(workspace_.open_part(workspace_.displayed_document_id()) ||
                   workspace_.open_assembly(workspace_.displayed_document_id())) {
                    family=menu.addAction(resource_icon("family-table"),family_table_action_->text());
                    family->setObjectName("treeFamilyTableAction");
                    family->setEnabled(!is_part_family_member(workspace_,workspace_.displayed_document_id()));
                }
                QAction* manufacturing{};
                if(workspace_.open_assembly(workspace_.displayed_document_id())) {
                    manufacturing=menu.addAction(resource_icon("tolerance-analysis"),tr("Manufacturing tolerances"));
                    manufacturing->setEnabled(workspace_.active_document_id()==workspace_.displayed_document_id());
                }
                const auto* selected=exec_tree_menu(menu,item,position);
                if (manufacturing&&selected==manufacturing)show_manufacturing_tolerance();
                else if (selected == parameters)
                    edit_parameters_for_document(workspace_.displayed_document_id());
                else if(selected==family)
                    edit_family_table_for_document(workspace_.displayed_document_id());
                return;
            }
            if (step_kind == "part-body" || step_kind == "part-body-boolean") {
                if (properties_dialog_) return;
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* part = workspace_.open_part(workspace_.active_document_id());
                if (!part) return;
                QMenu menu(this);
                menu.setObjectName("partActivationMenu");
                auto* edit = menu.addAction(resource_icon("properties"),tr("Vlastnosti"));
                const auto* body=part->session.document().body_history.find(id);
                edit->setEnabled((!active_fem_body()&&!active_render_body()&&!active_cam_body())||(body&&(body->fem||body->render||body->cam)));
                auto* flexibility=body&&body->kind()==document::BodyKind::Material&&!body->suppressed
                    ?menu.addAction(resource_tree_icon("mech"),tr("Flexibility properties")):nullptr;
                if(flexibility)flexibility->setObjectName("bodyFlexibilityPropertiesAction");
                auto* dimensions=body && body->copy_source_id.empty() && !body->fem && !body->render && !body->cam && !body->derived_copy && !body->scale && !active_fem_body() && !active_render_body() && !active_cam_body() ? menu.addAction(resource_icon("select"),tr("Edit")) : nullptr;
                if(dimensions)dimensions->setObjectName("editBodyDimensionsAction");
                auto* source_properties=body&&body->derived_copy ? menu.addAction(resource_icon("properties"),tr("Vlastnosti zdroje")) : nullptr;
                auto* visibility=body ? menu.addAction(resource_icon(body->visible ? "hide" : "show"), body->visible ? tr("Skrýt") : tr("Zobrazit")) : nullptr;
                if(visibility)visibility->setObjectName("bodyVisibilityAction");
                const bool suppressed=body?body->suppressed:part->session.document().body_history.find_boolean(id)->suppressed;
                auto* suppression=menu.addAction(resource_icon(suppressed?"restore":"suppress"),suppressed?tr("Obnovit"):tr("Potlačit"));
                suppression->setObjectName("bodySuppressionAction");
                suppression->setEnabled(part->session.document().body_history.active_body_id()!=id);
                QAction* activate = step_kind == "part-body" && !(body&&(body->derived_copy||body->scale||body->link))
                    ? add_activation_action(menu,item->icon(0),active_application_!=ApplicationMode::Cfd&&part->session.document().body_history.active_body_id()==id) : nullptr;
                if (activate) {
                    menu.insertAction(menu.actions().front(),activate);
                    activate->setObjectName("activateBodyAction");
                    activate->setEnabled(!suppressed);
                }
                auto* remove=part->session.document().body_history.active_body_id().empty()?menu.addAction(resource_icon("delete"),tr("Odstranit")):nullptr;
                if(remove)remove->setObjectName("deleteBodyAction");
                const auto selected = exec_tree_menu(menu,item,position);
                if(remove&&selected==remove)delete_part_object(id,QStringLiteral("part-body"));
                else if(selected==suppression) {
                    try {static_cast<void>(workspace::set_part_body_suppressed(workspace_,kernel_,workspace_.active_document_id(),id,!suppressed));}
                    catch(const std::exception& error){state_->setText(tr(error.what()));}
                    preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                }
                else if (selected == edit) show_tree_item_properties(item);
                else if(flexibility&&selected==flexibility)show_flexibility_properties(id);
                else if(dimensions&&selected==dimensions)show_parameter_dimensions(id);
                else if(visibility&&selected==visibility) {
                    const auto* current=workspace_.open_part(workspace_.active_document_id());
                    static_cast<void>(zima::workspace::set_part_body_visibility(workspace_,workspace_.active_document_id(),
                        id,!current->session.document().body_history.find(id)->visible));
                    preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                }
                else if (source_properties && selected == source_properties) show_derived_source(id,true);
                else if (activate && selected == activate) activate_body(id);
                return;
            }
            const auto add_release_points = [this](QMenu& menu, const document::ConstructionObject& curve) {
                auto* action = menu.addAction(tr("Uvolnit body"));
                action->setObjectName("releaseTrajectoryPointsAction");
                action->setToolTip(tr("Odpojí vnější vazby bodů dráhy a zachová jejich polohu a orientaci."));
                menu.setToolTipsVisible(true);
                action->setEnabled(document::curve_has_external_point_references(curve));
                return action;
            };
            const auto release_points = [this](const std::string& id) {
                try {
                    if (workspace::release_trajectory_points(workspace_, kernel_,
                            workspace_.active_document_id(), id)) {
                        preserve_view_on_refresh_ = true;
                        refresh_tabs();
                        refresh_scene();
                    }
                } catch (const std::exception& error) {
                    state_->setText(tr(error.what()));
                }
            };
            const auto delete_tree_selection = [this, item] {
                struct Target { std::string id; QString kind; };
                std::vector<Target> targets;
                const auto append = [&](QTreeWidgetItem* selected_item) {
                    if (!tree_item_context_menu_enabled(selected_item)) return;
                    const auto tree_kind = selected_item->data(
                        0, Qt::UserRole + 3).toString();
                    QString delete_kind;
                    if (tree_kind == QStringLiteral("part-container"))
                        delete_kind = QStringLiteral("container");
                    else if (tree_kind == QStringLiteral("part-construction") ||
                             tree_kind == QStringLiteral("assembly-construction") ||
                             tree_kind == QStringLiteral("assembly-cut") ||
                             tree_kind == QStringLiteral("assembly-sketch") ||
                             tree_kind == QStringLiteral("assembly-sketch-container"))
                        delete_kind = tree_kind;
                    else if (tree_kind == QStringLiteral("part-sketch"))
                        delete_kind = QStringLiteral("sketch");
                    else return;
                    const auto id = selected_item->data(
                        0, Qt::UserRole).toString().toStdString();
                    if (id.empty() || std::any_of(targets.begin(), targets.end(),
                            [&](const auto& target) {
                                return target.id == id && target.kind == delete_kind;
                            })) return;
                    targets.push_back({id, delete_kind});
                };
                for (auto* selected_item : tree_->selectedItems()) append(selected_item);
                if (targets.empty()) append(item);
                if (targets.empty()) return;
                if (targets.size() == 1) {
                    delete_part_object(targets.front().id, targets.front().kind);
                    return;
                }
                if (QMessageBox::question(this, tr("Odstranit objekty"),
                        targets.size() == 1
                            ? tr("Opravdu chcete vybraný objekt odstranit?")
                            : tr("Opravdu chcete odstranit všech %1 vybraných objektů?")
                                  .arg(targets.size()),
                        QMessageBox::Yes | QMessageBox::No,
                        QMessageBox::No) != QMessageBox::Yes) return;
                // Tree order is history order. Delete downstream objects
                // first so a selected dependent does not block deletion of
                // its also-selected source.
                std::reverse(targets.begin(), targets.end());
                if (workspace_.open_part(workspace_.active_document_id()) &&
                        std::ranges::all_of(targets, [](const auto& target) {
                            return target.kind == QStringLiteral("container");
                        })) {
                    try {
                        std::vector<std::string> ids;
                        ids.reserve(targets.size());
                        for (const auto& target : targets) ids.push_back(target.id);
                        workspace::delete_part_history(workspace_,
                            workspace_.active_document_id(), kernel_, ids);
                        for (const auto& id : ids) {
                            if (active_sketch_id_ == id) active_sketch_id_.clear();
                            if (selected_sketch_id_ == id) selected_sketch_id_.clear();
                        }
                        refresh_tabs();
                        preserve_view_on_refresh_ = true;
                        refresh_scene();
                    } catch (const std::exception& error) {
                        QMessageBox::warning(this, tr("Objekt nelze odstranit"),
                            tr(error.what()));
                    }
                    return;
                }
                for (const auto& target : targets) {
                    delete_part_object(target.id, target.kind, false);
                }
            };
            const auto edit_import=[this](const std::string& id,const std::string& instance) {
                const auto doc=workspace_.active_document_id();
                const auto* part=workspace_.open_part(doc);
                if(!part||properties_dialog_||!active_sketch_id_.empty()||workspace_.active_occurrence_path()!=instance)return;
                const auto revision=part->session.revision();
                auto* dialog=new ImportedFaceEditor(viewer_,id,instance,
                    [this,doc,id,instance,revision](const auto& keys) {
                        auto* current=workspace_.open_part(doc);
                        return current&&workspace_.active_document_id()==doc&&workspace_.active_occurrence_path()==instance&&
                            current->session.revision()==revision&&
                            workspace::delete_imported_faces(workspace_,kernel_,doc,id,keys);
                    });
                properties_dialog_=dialog;
                connect(dialog,&QDialog::finished,this,[this,dialog] {
                    if(properties_dialog_==dialog)properties_dialog_=nullptr;
                    preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();rebuild_application_toolbar();
                });
                dialog->show();dialog->raise();rebuild_application_toolbar();viewer_->setFocus();
            };
            const auto add_feature_actions = [this,figure_for,can_pose](QMenu& menu, const document::PartDocument& doc,
                                                                     const document::HistoryContainer& feature) {
                const bool figure = figure_for(doc,feature.id)!=nullptr;
                auto* edit = menu.addAction(resource_icon(figure?"select":"edit"),tr("Upravit"));
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                edit->setObjectName("editHistoryObject");
                properties->setObjectName("historyObjectProperties");
                auto* reset = figure ? menu.addAction(resource_icon("restore"),tr("Reset pose")) : nullptr;
                if (reset) {
                    reset->setObjectName("resetPartFigure");
                    edit->setEnabled(can_pose(doc,feature));
                    reset->setEnabled(edit->isEnabled());
                } else if(feature.feature_kind==document::FeatureKind::ImportedStep) {
                    const auto* body=doc.body_owner_for_object(feature.id);
                    edit->setObjectName("editImportedFaces");edit->setText(tr("Edit geometry…"));
                    edit->setToolTip(tr("Edit imported faces"));
                    edit->setEnabled(!properties_dialog_&&active_sketch_id_.empty()&&body&&!body->derived_copy&&
                        !body->suppressed&&!feature.suppressed&&body->scope.id==doc.body_history.active_body_id()&&
                        feature.combine_mode!=document::CombineMode::Subtract&&feature.imported_step.frozen_brep);
                }
                return std::tuple{edit,properties,reset};
            };
            if (item->data(0,Qt::UserRole+3).toString()=="part-treatment-component") {
                if (properties_dialog_!=nullptr) return;
                auto* part=workspace_.open_part(workspace_.active_document_id());
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                const auto* container=part ? part->session.document().find_container(id) : nullptr;
                if (!container) return;
                const auto route=static_cast<std::size_t>(item->data(0,Qt::UserRole+6).toInt());
                const int segment=item->data(0,Qt::UserRole+7).toInt();
                const auto member=segment<0 ? std::nullopt : std::optional<std::size_t>{segment};
                const auto kind=container->feature_kind;
                tree_->setCurrentItem(item);
                synchronize_tree_selection();
                QMenu menu(this);
                menu.setObjectName("treatmentComponentMenu");
                auto* edit=menu.addAction(tr("Edit"));
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* remove=menu.addAction(resource_icon("delete"),tr("Delete"));
                remove->setObjectName("deleteTreatmentComponent");
                const auto* selected=exec_tree_menu(menu,item,position);
                if (selected==edit) show_parameter_dimensions(id);
                else if (selected==properties) show_primitive_properties(kind,id);
                else if (selected==remove) {
                    try {
                        std::optional<zima::kernel::EdgeReference> edge;
                        if(member) {
                            if(route>=container->edge_treatment.routes.size()||*member>=container->edge_treatment.routes[route].size())
                                throw std::runtime_error("The edge must identify one member of the selected route.");
                            edge=container->edge_treatment.routes[route][*member];
                        }
                        static_cast<void>(zima::workspace::remove_edge_treatment_selection(workspace_,kernel_,
                            part->session.document().document_id,id,route,edge));
                        viewer_->clear_selection();
                        preserve_view_on_refresh_=true;
                        refresh_tabs();refresh_scene();
                        const auto& boundaries=part->session.calculated_boundaries();
                        if(!boundaries.empty()&&!boundaries.back().calculation_errors.empty())
                            state_->setText(tr("History changed; some dependent features could not be calculated."));
                    } catch (const std::exception& error) {
                        QMessageBox::warning(this,tr("Trasu nelze změnit"),tr(error.what()));
                    }
                }
            } else if(item->data(0,Qt::UserRole+3).toString()=="general-surface-boundary"||item->data(0,Qt::UserRole+3)=="loft-sketch") {
                if(properties_dialog_)return;
                QMenu menu(this);auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                if(exec_tree_menu(menu,item,position)==properties)show_tree_item_properties(item);
            } else if(item->data(0,Qt::UserRole+3).toString()=="part-helical-sketch" || item->data(0,Qt::UserRole+3).toString()=="part-sweep2d-sketch") {
                if(properties_dialog_)return;QMenu menu(this);auto* edit=menu.addAction(tr("Edit"));
                if(exec_tree_menu(menu,item,position)==edit)show_tree_item_properties(item);
            } else if (item->data(0,Qt::UserRole+3).toString()=="part-opening-component") {
                if (properties_dialog_ != nullptr) return;
                const auto id=item->data(0,Qt::UserRole).toString().toStdString();
                const auto role=item->data(0,Qt::UserRole+5).toString().toStdString();
                auto* part=workspace_.open_part(workspace_.active_document_id());
                if (!part || !part->session.document().find_container(id)) return;
                tree_->setCurrentItem(item);
                synchronize_tree_selection();
                QMenu menu(this);
                menu.setObjectName("openingComponentMenu");
                auto* edit=menu.addAction(tr("Edit"));
                edit->setObjectName("editOpeningComponent");
                auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                QAction* remove=nullptr;
                if (role!="bore") {
                    remove=menu.addAction(resource_icon("delete"),tr("Delete"));
                    remove->setObjectName("deleteOpeningComponent");
                }
                const auto* selected=exec_tree_menu(menu,item,position);
                if (selected==edit) show_parameter_dimensions(id,role);
                else if (selected==properties) show_primitive_properties(zima::document::FeatureKind::Thread,id);
                else if (remove && selected==remove) {
                    try {
                        if(!workspace::remove_opening_component(workspace_,kernel_,workspace_.active_document_id(),id,role))return;
                        viewer_->clear_selection();
                        preserve_view_on_refresh_=true;
                        refresh_tabs();
                        refresh_scene();
                    } catch (const std::exception& error) {
                        QMessageBox::critical(this,tr("Změna otvoru selhala"),error.what());
                    }
                }
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                    "part-hole-component") {
                if(properties_dialog_!=nullptr)return;
                const auto id = item->data(
                    0, Qt::UserRole).toString().toStdString();
                const auto role = item->data(0, Qt::UserRole + 5).toString();
                auto* part = workspace_.open_part(
                    workspace_.active_document_id());
                const auto* container = part == nullptr
                    ? nullptr : part->session.document().find_container(id);
                if (container == nullptr || container->feature_kind !=
                        zima::document::FeatureKind::Hole) return;
                QMenu menu(this);
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                QAction* remove_thread = role == QStringLiteral("thread")
                    ? menu.addAction(resource_icon("delete"),tr("Odstranit závit")) : nullptr;
                if(remove_thread)remove_thread->setObjectName("deleteHoleThread");
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == properties) {
                    show_primitive_properties(
                        zima::document::FeatureKind::Hole, id);
                } else if (remove_thread != nullptr &&
                           selected == remove_thread) {
                    try {
                        if(!workspace::remove_opening_component(workspace_,kernel_,workspace_.active_document_id(),id,"thread"))return;
                        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                    } catch(const std::exception& error) {
                        QMessageBox::critical(this,tr("Změna otvoru selhala"),tr(error.what()));
                    }
                }
            } else if (item->data(0, Qt::UserRole + 3).toString() == "assembly-cut") {
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                auto* assembly =
                    workspace_.open_assembly(workspace_.active_document_id());
                const auto* cut = assembly == nullptr
                    ? nullptr : assembly->session.document().find_cut(id);
                if (cut == nullptr) return;
                QMenu menu(this);
                menu.setObjectName("assemblyCutHistoryMenu");
                auto* edit = menu.addAction(resource_icon("edit"),tr("Upravit"));
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* suppress = menu.addAction(resource_icon(cut->definition.suppressed ? "restore" : "suppress"), cut->definition.suppressed ? tr("Obnovit") : tr("Potlačit"));
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                suppress->setObjectName("assemblyCutSuppressAction");
                remove->setObjectName("assemblyCutRemoveAction");
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == edit) {
                    show_parameter_dimensions(id);
                } else if (selected == properties) {
                    show_primitive_properties(cut->definition.feature_kind, id);
                } else if (selected == suppress) {
                    try {
                        workspace::set_assembly_cut_suppressed(workspace_,kernel_,workspace_.active_document_id(),id,!cut->definition.suppressed);
                        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                    } catch (const std::exception& error) {state_->setText(tr(error.what()));}
                } else if (selected == remove) {
                    delete_tree_selection();
                }
            } else if (item->data(0,Qt::UserRole+3)=="part-container-entity") {
                const auto doc=workspace_.active_document_id();
                const auto id=item->data(0,Qt::UserRole+6).toString().toStdString();
                const auto instance=workspace_.active_occurrence_path();
                const auto* part=workspace_.open_part(doc);
                const auto* feature=part?part->session.document().find_container(id):nullptr;
                if(!feature||feature->feature_kind!=document::FeatureKind::ImportedStep||
                    properties_dialog_||!active_sketch_id_.empty()||
                    item->data(0,Qt::UserRole+1).toString().toStdString()!=instance)return;
                QMenu menu(this);menu.setObjectName("importGeometryMenu");
                if (figure_for(part->session.document(),id)) {
                    const auto [edit,properties,reset] = add_feature_actions(menu,part->session.document(),*feature);
                    const auto* selected = exec_tree_menu(menu,item,position);
                    if (selected==properties) show_primitive_properties(document::FeatureKind::ImportedStep,id);
                    else if (selected==edit || selected==reset) pose_figure(id,instance,selected==reset);
                    return;
                }
                const auto [edit,properties,reset]=add_feature_actions(menu,part->session.document(),*feature);
                const auto* selected=exec_tree_menu(menu,item,position);
                if(selected==edit)edit_import(id,instance);
                else if(selected==properties)show_primitive_properties(document::FeatureKind::ImportedStep,id);
            } else if (item->data(0, Qt::UserRole + 3).toString() == "part-container") {
                const std::string id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* part = workspace_.open_part(workspace_.active_document_id());
                const auto* container = part == nullptr
                    ? nullptr : part->session.document().find_container(id);
                if (container == nullptr) return;
                QMenu menu(this);
                menu.setObjectName("partHistoryMenu");
                auto* release = container->feature_kind == document::FeatureKind::Sweep3D
                    ? add_release_points(menu, container->sweep3d.path) : nullptr;
                const bool from_helical_curve = container->helical.curve_only;
                auto* convert_helical = container->feature_kind == document::FeatureKind::HelicalSweep
                    ? menu.addAction(from_helical_curve ? tr("Převést na H tažení") : tr("Převést na H křivku"))
                    : nullptr;
                if (convert_helical) convert_helical->setObjectName("convertHelicalTrajectoryAction");
                const auto [edit,properties,reset_pose] = add_feature_actions(menu,part->session.document(),*container);
                auto* transform_import = !reset_pose && container->feature_kind == document::FeatureKind::ImportedStep
                    ? menu.addAction(resource_icon("origin"), tr("Transform to origin")) : nullptr;
                if (transform_import) {
                    transform_import->setObjectName("transformImportedToOriginAction");
                    transform_import->setToolTip(tr("Keep the geometry in place and reset its placement relative to the Body origin."));
                }
                auto* flat_variant=container->feature_kind==document::FeatureKind::Unbend&&
                    !is_part_family_member(workspace_,workspace_.active_document_id())
                    ? menu.addAction(resource_icon("family-table"),tr("Vytvořit rozvinutou variantu…")) : nullptr;
                if(flat_variant)flat_variant->setObjectName("createUnbendFamilyVariantAction");
                const zima::document::HistoryContainer*
                    sheet_from_body_owner{};
                const auto* sheet_from_body_binding=
                    part->session.document().
                        sheet_from_body_binding_for_child(
                            id,&sheet_from_body_owner);
                const bool bound_sheet_flat=sheet_from_body_binding&&
                    container->feature_kind==
                        zima::document::FeatureKind::Flat;
                const bool bound_sheet_bend=sheet_from_body_binding&&
                    container->feature_kind==
                        zima::document::FeatureKind::Bend;
                const bool command_boundary=container->feature_kind==
                    zima::document::FeatureKind::SheetFromBody;
                const auto* rip_owner=document::sheet_from_body_rip_owner(part->session.document(),id);
                if (bound_sheet_flat) edit->setEnabled(false);
                properties->setEnabled(!bound_sheet_flat&&!bound_sheet_bend&&container->sheet_profile_binding.parent_id.empty());
                if(command_boundary)properties->setText(tr("Sheet from Body Properties…"));
                QAction* transform_sheet{};
                if(!sheet_from_body_binding&&container->sheet_profile_binding.parent_id.empty()&&
                        (container->feature_kind==document::FeatureKind::Bend||
                         (container->feature_kind==document::FeatureKind::Revolution&&container->revolution.sheet_metal))) {
                    auto* transform=menu.addMenu(tr("Transform to…"));
                    const bool bend=container->feature_kind==document::FeatureKind::Bend;
                    transform_sheet=transform->addAction(resource_icon(bend?"sheet-revolve":"bend"),tr(bend?"Rotační plech":"Ohyb"));
                    transform_sheet->setObjectName("transformSheetFeatureAction");
                }
                if(std::ranges::any_of(
                        zima::workspace::sheet_state_regions(part->session.document()),
                        [&](const auto& region) {
                            return (region.owner_id==id||region.feature_owner_id==id)&&region.unfolded;
                        })) edit->setEnabled(false);
                QAction* transform_extrusion{};
                QAction* transform_revolution{};
                QAction* transform_twist{};
                if (!rip_owner&&(container->feature_kind == zima::document::FeatureKind::Sketch ||
                    (container->feature_kind == zima::document::FeatureKind::Feature &&
                     container->feature.type == zima::document::FeatureType::Sketch))) {
                    menu.addSeparator();
                    transform_extrusion = menu.addAction(
                        resource_icon("protrusion"), tr("Tažení"));
                    transform_revolution = menu.addAction(
                        resource_icon("revolve"), tr("Rotace"));
                    transform_twist = menu.addAction(
                        resource_icon("sheet-twist"), tr("Krut"));
                    transform_twist->setObjectName("sketchTwistAction");
                    menu.addSeparator();
                }
                QAction* explode_profile{};
                QAction* explode_mech{};
                if(container->feature_kind==document::FeatureKind::MechKeyway){
                    explode_mech=menu.addAction(resource_icon("keyway"),tr("Rozložit vše"));
                    explode_mech->setObjectName("explodeMechKeywayAction");
                }else if(container->feature_kind==document::FeatureKind::MechVPulley){
                    explode_mech=menu.addAction(resource_icon("v-pulley"),tr("Rozložit vše"));
                    explode_mech->setObjectName("explodeMechVPulleyAction");
                }
                QAction* explode_block{};
                if(container->block) {
                    explode_block=menu.addAction(resource_icon("part-block"),tr("Explode block"));
                    explode_block->setObjectName("explodePartBlockAction");
                }
                QAction* explode_sheet_from_body_all{};
                QAction* explode_sheet_from_body_part{};
                std::string sheet_from_body_parent;
                if(container->feature_kind==
                        zima::document::FeatureKind::SheetProfile) {
                    explode_profile=menu.addAction(
                        resource_icon("sheet-profile"),tr("Rozložit Profil"));
                    explode_profile->setObjectName("explodeSheetProfileAction");
                } else if(container->feature_kind==
                        zima::document::FeatureKind::SheetFromBody) {
                    sheet_from_body_parent=id;
                    explode_sheet_from_body_all=menu.addAction(
                        resource_icon("sheet-profile"),tr("Rozložit vše"));
                    explode_sheet_from_body_all->setObjectName(
                        "explodeSheetFromBodyAllAction");
                    explode_sheet_from_body_all->setEnabled(
                        std::ranges::any_of(
                            container->sheet_from_body.child_bindings,
                            [](const auto& binding) {
                                return !binding.detached;
                            }));
                } else if(rip_owner) {
                    sheet_from_body_parent=rip_owner->id;
                    explode_sheet_from_body_all=menu.addAction(resource_icon("sheet-profile"),tr("Rozložit vše"));
                    explode_sheet_from_body_all->setObjectName("explodeSheetFromBodyAllAction");
                } else {
                    if(sheet_from_body_owner)
                        sheet_from_body_parent=sheet_from_body_owner->id;
                    if(!sheet_from_body_parent.empty()) {
                        explode_sheet_from_body_part=menu.addAction(
                            resource_icon("sheet-profile"),
                            tr("Rozložit část"));
                        explode_sheet_from_body_part->setObjectName(
                            "explodeSheetFromBodyPartAction");
                    }
                }
                auto* suppress = menu.addAction(resource_icon(container->suppressed ? "restore" : "suppress"), container->suppressed ? tr("Obnovit") : tr("Potlačit"));
                suppress->setObjectName("suppressHistoryObject");
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                remove->setObjectName("deleteHistoryObject");
                suppress->setEnabled(!sheet_from_body_binding&&
                    !command_boundary&&!rip_owner&&container->mechanics_binding().parent_id.empty());
                remove->setEnabled(!sheet_from_body_binding&&!rip_owner&&container->mechanics_binding().parent_id.empty());
                const auto* selected = exec_tree_menu(menu,item,position);
                if(!selected)return;
                if (reset_pose && (selected==edit || selected==reset_pose)) {
                    pose_figure(id,item->data(0,Qt::UserRole+1).toString().toStdString(),selected==reset_pose);
                } else if(selected==edit&&container->feature_kind==document::FeatureKind::ImportedStep) {
                    edit_import(id,item->data(0,Qt::UserRole+1).toString().toStdString());
                } else if (selected == edit) {
                    if(command_boundary||rip_owner)show_tree_item_properties(item);
                    else if(!container->sheet_profile_binding.parent_id.empty()) {
                        show_parameter_dimensions(id);
                        if(container->feature_kind==document::FeatureKind::Bend)
                            show_sketch_properties(container->bend.sketch_id,false,true);
                        else show_sketch_properties(container->flat.sketch_id,false,false,true);
                    }
                    else show_parameter_dimensions(id);
                } else if (selected == properties) {
                    if(!container->mechanics_binding().parent_id.empty())
                        show_primitive_properties(!container->mech_gear_binding.parent_id.empty()?document::FeatureKind::MechGear:container->mech_spline_binding.parent_id.empty()?document::FeatureKind::MechKeyway:document::FeatureKind::MechSpline,container->mechanics_binding().parent_id);
                    else if(command_boundary||rip_owner)show_tree_item_properties(item);
                    else if (container->feature_kind ==
                            zima::document::FeatureKind::Sketch) {
                        const auto sketch = std::find_if(
                            part->session.document().sketches.begin(),
                            part->session.document().sketches.end(),
                            [&](const auto& value) {
                                return value.owner_container_id == container->id;
                            });
                        if (sketch != part->session.document().sketches.end()) {
                            show_sketch_properties(sketch->id);
                        }
                    } else {
                        show_primitive_properties(container->feature_kind, id);
                    }
                } else if (flat_variant && selected == flat_variant) {
                    create_unbend_family_variant(id);
                } else if (transform_import && selected == transform_import) {
                    try {
                        ui::OperationActivity::Scope activity(operation_activity_, tr("Transform to origin"));
                        if (workspace::transform_imported_feature_to_origin(workspace_,kernel_,workspace_.active_document_id(),id)) {
                            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                        }
                    } catch(const std::exception& error) {state_->setText(tr(error.what()));}
                } else if (transform_sheet && selected == transform_sheet) {
                    try {
                        static_cast<void>(workspace::transform_sheet_feature(workspace_,kernel_,workspace_.active_document_id(),id));
                        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                    } catch(const std::exception& error) {state_->setText(tr(error.what()));}
                } else if (release && selected == release) {
                    release_points(id);
                } else if (convert_helical && selected == convert_helical) {
                    show_tree_item_properties(item);
                    if (properties_dialog_)
                        if (auto* mode = properties_dialog_->findChild<QComboBox*>("helicalFeatureMode"))
                            mode->setCurrentIndex(from_helical_curve ? 1 : 0);
                } else if (selected == transform_extrusion) {
                    transform_sketch_container(
                        id, zima::document::FeatureKind::Extrusion);
                } else if (selected == transform_revolution) {
                    transform_sketch_container(
                        id, zima::document::FeatureKind::Revolution);
                } else if (transform_twist && selected == transform_twist) {
                    transform_sketch_container(
                        id, zima::document::FeatureKind::Feature);
                } else if(explode_block&&selected==explode_block) {
                    explode_part_block(id);
                } else if(explode_mech&&selected==explode_mech) {
                    try {
                        if(container->feature_kind==document::FeatureKind::MechVPulley)
                            static_cast<void>(workspace::explode_mech_v_pulley(workspace_,kernel_,workspace_.active_document_id(),id));
                        else static_cast<void>(workspace::explode_mech_keyway(workspace_,workspace_.active_document_id(),id));
                        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
                    }catch(const std::exception& error){state_->setText(tr(error.what()));}
                } else if(selected==explode_profile) {
                    try {
                        static_cast<void>(workspace::explode_sheet_profile(
                            workspace_,kernel_,workspace_.active_document_id(),id));
                        preserve_view_on_refresh_=true;
                        refresh_tabs();refresh_scene();
                    } catch(const std::exception& error) {
                        state_->setText(tr(error.what()));
                    }
                } else if(selected==explode_sheet_from_body_all||
                        selected==explode_sheet_from_body_part) {
                    try {
                        static_cast<void>(workspace::explode_sheet_from_body(
                            workspace_,kernel_,workspace_.active_document_id(),
                            sheet_from_body_parent,
                            selected==explode_sheet_from_body_part?
                                std::optional<std::string>{id}:std::nullopt));
                        preserve_view_on_refresh_=true;
                        refresh_tabs();refresh_scene();
                    } catch(const std::exception& error) {
                        state_->setText(tr(error.what()));
                    }
                } else if (selected == suppress) {
                    toggle_part_container_suppressed(id);
                } else if (selected == remove) {
                    delete_tree_selection();
                }
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                           "part-construction" ||
                       item->data(0, Qt::UserRole + 3).toString() ==
                           "assembly-construction") {
                const std::string id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* part = workspace_.open_part(workspace_.active_document_id());
                const auto* assembly =
                    workspace_.open_assembly(workspace_.active_document_id());
                const auto* object = part != nullptr
                    ? part->session.document().find_construction(id)
                    : assembly != nullptr
                        ? assembly->session.document().find_construction(id) : nullptr;
                if (object == nullptr) return;
                QMenu menu(this);
                auto* release = object->kind == document::ConstructionKind::Curve3D
                    ? add_release_points(menu, *object) : nullptr;
                auto* edit = menu.addAction(resource_icon("edit"),tr("Upravit"));
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                QAction* suppress{};
                QAction* convert_sweep{};
                if (part && object->kind == document::ConstructionKind::Curve3D &&
                    object->parent_construction_id.empty() && !object->suppressed) {
                    convert_sweep = menu.addAction(resource_icon("sweep"), tr("3D tažení"));
                    convert_sweep->setObjectName("curve3DSweepAction");
                }
                if (part != nullptr) {
                    suppress = menu.addAction(resource_icon(object->suppressed ? "restore" : "suppress"), object->suppressed ? tr("Obnovit") : tr("Potlačit"));
                }
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == edit) {
                    show_parameter_dimensions(id);
                } else if (selected == properties) {
                    show_construction_properties(object->kind, id);
                } else if (convert_sweep && selected == convert_sweep) {
                    show_sweep3d_properties(id, true);
                    if (properties_dialog_)
                        if (auto* mode = properties_dialog_->findChild<QComboBox*>("trajectoryFeatureType"))
                            mode->setCurrentIndex(1);
                } else if (release && selected == release) {
                    release_points(id);
                } else if (selected == suppress) {
                    toggle_part_container_suppressed(id);
                } else if (selected == remove) {
                    delete_tree_selection();
                }
            } else if (item->data(0, Qt::UserRole + 3).toString() == "assembly-sketch-container") {
                QMenu menu(this);
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == properties) show_tree_item_properties(item);
                else if (selected == remove) delete_tree_selection();
            } else if (item->data(0, Qt::UserRole + 3).toString() == "part-sketch" ||
                       item->data(0, Qt::UserRole + 3).toString() == "assembly-sketch") {
                const auto id = item->data(0, Qt::UserRole).toString().toStdString();
                const auto* active_part =
                    workspace_.open_part(workspace_.active_document_id());
                const zima::sketcher::Sketch* part_sketch{};
                if (active_part != nullptr) {
                    const auto found = std::find_if(
                        active_part->session.document().sketches.begin(),
                        active_part->session.document().sketches.end(),
                        [&](const auto& value) { return value.id == id; });
                    if (found != active_part->session.document().sketches.end()) {
                        part_sketch = &*found;
                    }
                }
                QMenu menu(this);
                auto* edit = menu.addAction(resource_icon("edit"),tr("Upravit"));
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                QAction* suppress{};
                if (part_sketch != nullptr) {
                    suppress = menu.addAction(resource_icon(part_sketch->suppressed ? "restore" : "suppress"), part_sketch->suppressed ? tr("Obnovit") : tr("Potlačit"));
                }
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == edit) show_parameter_dimensions(id);
                else if (selected == properties) show_sketch_properties(id);
                else if (selected == suppress) toggle_part_container_suppressed(id);
                else if (selected == remove) {
                    delete_tree_selection();
                }
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                           "sketch-geometry" ||
                       item->data(0, Qt::UserRole + 3).toString() ==
                           "sketch-external-reference") {
                const auto sketch_id =
                    item->data(0, Qt::UserRole + 4).toString().toStdString();
                const auto geometry_id =
                    item->data(0, Qt::UserRole).toString().toStdString();
                if (sketch_id != active_sketch_id_) return;
                const auto* sketch = active_sketch();
                if (sketch == nullptr) return;
                if(!item->isSelected()||tree_->selectedItems().size()<=1)clear_selected_sketch_geometry();
                std::optional<bool> construction;
                bool text_geometry = false;
                bool bspline_geometry = false;
                bool external_reference = false;
                const auto point = std::find_if(sketch->points.begin(), sketch->points.end(),
                    [&](const auto& value) { return value.id == geometry_id; });
                if (point != sketch->points.end()) {
                    construction = point->construction;
                    selected_sketch_point_id_ = geometry_id;
                }
                const auto inspect = [&](const auto& values, std::string& selected) {
                    const auto found = std::find_if(values.begin(), values.end(),
                        [&](const auto& value) { return value.id == geometry_id; });
                    if (found != values.end()) {
                        construction = found->construction;
                        selected = geometry_id;
                        return true;
                    }
                    return false;
                };
                if (!construction) {
                    static_cast<void>(inspect(sketch->segments, selected_sketch_segment_id_));
                    static_cast<void>(inspect(sketch->circles, selected_sketch_circle_id_));
                    static_cast<void>(inspect(sketch->arcs, selected_sketch_arc_id_));
                    static_cast<void>(inspect(sketch->ellipses, selected_sketch_ellipse_id_));
                    static_cast<void>(inspect(
                        sketch->elliptical_arcs, selected_sketch_elliptical_arc_id_));
                    bspline_geometry = inspect(sketch->bsplines, selected_sketch_bspline_id_);
                }
                if (!construction) {
                    text_geometry = std::any_of(sketch->texts.begin(), sketch->texts.end(),
                        [&](const auto& value) { return value.id == geometry_id; });
                    if (text_geometry) selected_sketch_text_id_ = geometry_id;
                    external_reference = std::any_of(
                        sketch->external_references.begin(), sketch->external_references.end(),
                        [&](const auto& value) { return value.id == geometry_id; });
                    if (external_reference) {
                        selected_sketch_external_reference_id_ = geometry_id;
                    }
                }
                if (!construction && !text_geometry && !external_reference) return;
                QMenu menu(this);
                QAction* properties{};
                if (text_geometry || bspline_geometry) {
                    properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                    properties->setObjectName("sketchGeometryPropertiesAction");
                }
                if (construction) append_sketch_geometry_role_actions(menu,*sketch,geometry_id);
                if(properties)properties->setEnabled(menu.property("sketchRoleSelectionCount").toInt()<=1);
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == properties && text_geometry) {
                    show_sketch_text_properties(sketch_id, geometry_id);
                } else if (selected == properties && bspline_geometry) {
                    show_sketch_bspline_properties(sketch_id, geometry_id);
                } else if (selected == remove) {
                    static_cast<void>(delete_selected_sketch_geometry());
                }
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                       "part-sketch-dimension") {
                const auto sketch_id =
                    item->data(0, Qt::UserRole + 4).toString().toStdString();
                const auto dimension_id =
                    item->data(0, Qt::UserRole).toString().toStdString();
                QMenu menu(this);
                auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                const auto* selected = exec_tree_menu(menu,item,position);
                if (selected == properties) {
                    show_sketch_dimension_properties(sketch_id, dimension_id);
                } else if (selected == remove) {
                    remove_sketch_relation(sketch_id, dimension_id, true);
                }
            } else if (item->data(0, Qt::UserRole + 3).toString() ==
                       "part-sketch-constraint") {
                const auto sketch_id =
                    item->data(0, Qt::UserRole + 4).toString().toStdString();
                const auto constraint_id =
                    item->data(0, Qt::UserRole).toString().toStdString();
                QMenu menu(this);
                auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
                if (exec_tree_menu(menu,item,position) == remove) {
                    remove_sketch_relation(sketch_id, constraint_id, false);
                }
            } else {
                show_component_context_menu(
                    item->data(0, Qt::UserRole + 1).toString().toStdString(),
                    tree_->viewport()->mapToGlobal(position));
            }
        };
    connect(tree_, &QTreeWidget::customContextMenuRequested, this,
        [this](const QPoint& position) { tree_context_menu_(tree_->itemAt(position),position); });
}

} // namespace zima::app
