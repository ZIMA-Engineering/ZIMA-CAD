#include "workspace_internal.hpp"
#include "../reference_repair_dialog.hpp"
#include "../component_file_dialog.hpp"
#include <zima/workspace/assembly_cut_operations.hpp>
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/component_properties.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include "../appearance_history_scene.hpp"
#include <zima/ui/operation_activity.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/workspace/opening_copy.hpp>
#include <QClipboard>
#include <QMimeData>
#include <QTreeWidgetItemIterator>
#include <QElapsedTimer>
#include <cstdio>

namespace zima::app {
using namespace workspace_detail;

void AssemblyWorkspaceWindow::copy_selected_opening(const bool from_view) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    opening_clipboard_.reset();
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    if(!part)return;
    std::string id;
    if(from_view) {
        const auto candidate=viewer_->confirmed_candidate();
        if(!candidate||candidate->instance_path!=workspace_.active_occurrence_path())return;
        id=candidate->owner_id;
    } else {
        const auto selected=tree_->selectedItems();
        if(selected.size()!=1||!tree_item_context_menu_enabled(selected.front()))return;
        id=selected.front()->data(0,Qt::UserRole).toString().toStdString();
    }
    const auto* source=part->session.document().find_container(id);
    if(!source||source->feature_kind!=zima::document::FeatureKind::Thread||!part_element_context_menu_enabled(id))return;
    opening_clipboard_=zima::workspace::copy_opening_settings(*source);
    const auto token=opening_clipboard_->id;
    // QTreeWidget may perform its ordinary Copy handling after the shortcut
    // callback and replace the clipboard. Publish our private payload after
    // the key event finishes so Tree and View use the same stable contract.
    QTimer::singleShot(0,this,[this,token] {
        if(!opening_clipboard_||opening_clipboard_->id!=token)return;
        auto* mime=new QMimeData;
        mime->setData("application/x-zima-opening-settings-token",QByteArray::fromStdString(token));
        mime->setData("application/json",QByteArray::fromStdString(
            "{\"application\":\"ZIMA-CAD\",\"type\":\"opening-settings\",\"token\":\""+token+"\"}"));
        QApplication::clipboard()->setMimeData(mime);
    });
    state_->setText(tr("Nastavení otvoru zkopírováno."));
}

void AssemblyWorkspaceWindow::paste_copied_opening() {
    if(properties_dialog_||!active_sketch_id_.empty()||!opening_clipboard_||!thread_action_->isEnabled())return;
    if(!workspace_.open_part(workspace_.active_document_id()))return;
    const auto* mime=QApplication::clipboard()->mimeData();
    if(!mime||mime->data("application/x-zima-opening-settings-token")!=QByteArray::fromStdString(opening_clipboard_->id))return;
    opening_paste_seed_=*opening_clipboard_;
    show_primitive_properties(zima::document::FeatureKind::Thread);
    opening_paste_seed_.reset();
}


void AssemblyWorkspaceWindow::keyPressEvent(QKeyEvent* event) {
    if(event->key()==Qt::Key_Delete&&!properties_dialog_&&active_sketch_id_.empty()&&
            (tree_->hasFocus()||viewer_->hasFocus())&&delete_selected_components()) {
        event->accept();return;
    }
    if (event->key() == Qt::Key_Escape && sketch_contour_drag_source_) {
        sketch_drag_changed_ = false;
        end_sketch_point_drag();
        event->accept();
        return;
    }
    if(event->key()==Qt::Key_Delete && tree_->hasFocus() && !properties_dialog_ &&
       workspace_.open_drawing(workspace_.displayed_document_id())) {
        drawing_workspace_->erase_selected_entities();event->accept();return;
    }
    if (event->key() == Qt::Key_Escape && placement_reference_drag_document_) {
        end_component_motion_preview();
        placement_reference_drag_document_.reset();
        placement_reference_drag_document_id_.clear();
        placement_reference_drag_occurrence_id_.clear();
        placement_reference_drag_index_ = 0;
        placement_reference_drag_changed_ = false;
        placement_reference_drag_angular_ = false;
        preserve_view_on_refresh_ = true;
        if (component_placement_dialog_) {
            component_placement_dialog_->set_pending_placement(
                component_placement_dialog_->pending_value().placement);
        } else {
            refresh_scene();
        }
        state_->setText(tr("Tažení reference umístění bylo zrušeno beze změny."));
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && component_drag_document_) {
        const auto initial = *component_drag_document_->find_occurrence(component_drag_occurrence_id_);
        const auto path=component_drag_instance_path_;
        component_drag_preview_.reset();
        end_component_drag();
        if (component_placement_dialog_) component_placement_dialog_->set_pending_motion(initial);
        else { preserve_view_on_refresh_=true;refresh_scene();select_occurrence(path);set_selected_component_origin(path); }
        state_->setText(tr("Tažení komponenty bylo zrušeno beze změny."));
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && edge_treatment_selection_) {
        if (edge_treatment_dialog_ != nullptr) {
            edge_treatment_dialog_->reject();
            event->accept();
            return;
        }
        edge_treatment_selection_.reset();
        edge_treatment_hover_seed_.reset();
        pending_edge_treatment_edges_.clear();
        pending_edge_treatment_groups_.clear();
        pending_edge_treatment_seeds_.clear();
        edge_treatment_preview_owner_id_.clear();
        viewer_->set_feature_hover_edges({});
        preserve_view_on_refresh_ = true;
        refresh_scene();
        state_->setText(tr("Zaoblení nebo sražení zrušeno."));
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && shell_dialog_ != nullptr) {
        shell_dialog_->reject();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && extrusion_target_dialog_ != nullptr) {
        finish_extrusion_target_selection();
        state_->setText(tr("Výběr cílové plochy vytažení byl zrušen."));
        event->accept();
        return;
    }
    if(event->key()==Qt::Key_Escape&&sheet_profile_target_dialog_!=nullptr) {
        finish_sheet_profile_target_selection();
        state_->setText(tr("Výběr cíle šířky profilu byl zrušen."));
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Delete && delete_selected_sketch_geometry()) {
        event->accept();
        return;
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
        viewer_->hasFocus() && viewer_->confirm_current_pointer()) {
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape &&
        (sketch_external_reference_active_ || sketch_point_active_ ||
         sketch_segment_active_ ||
         sketch_rectangle_active_ || sketch_polygon_active_ || sketch_trim_active_ ||
         sketch_circle_active_ ||
         sketch_offset_dialog_ || sketch_mirror_active_ || sketch_arc_active_ || sketch_ellipse_active_ ||
         sketch_elliptical_arc_active_ ||
         sketch_bspline_active_ ||
         sketch_coincident_active_ || sketch_midpoint_active_ ||
         sketch_symmetric_active_ || sketch_concentric_active_ ||
         sketch_tangent_active_ || sketch_common_tangent_active_ ||
         sketch_segment_pair_active_ || sketch_point_dimension_active_ ||
         sketch_universal_dimension_active_ ||
         sketch_line_pair_dimension_active_ || pending_sketch_dimension_ ||
         sketch_corner_fillet_active_)) {
        if (cancel_current_sketch_step()) {
            event->accept();
            return;
        }
    }
    if (event->key() == Qt::Key_Escape) {
        // Idle mode (no active command consumed Escape above): mirror the
        // ordinary empty-View-space click contract and clear the confirmed
        // View+Tree selection together.
        viewer_->clear_selection();
        tree_->clearSelection();
        tree_->setCurrentItem(nullptr);
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

std::optional<std::string> AssemblyWorkspaceWindow::resolve_active_occurrence(
    const std::string& part_document_id) const {
    const auto* assembly = workspace_.open_assembly(workspace_.displayed_document_id());
    if (assembly == nullptr) return std::string{};
    // The displayed Assembly is the root occurrence, not one of its material
    // leaves. Its reference commands need the empty root path. Reconstructing
    // all leaf geometry cannot discover that path and is unnecessary here.
    if (part_document_id == workspace_.displayed_document_id() &&
            workspace_.active_document_id() == part_document_id &&
            workspace_.active_occurrence_path().empty()) return std::string{};
    if (!workspace_.active_occurrence_path().empty()) {
        try {
            const auto address = workspace_.resolve_occurrence(
                workspace_.displayed_document_id(),
                zima::assembly::InstancePath::decode(workspace_.active_occurrence_path()));
            // Reference commands also belong to an active subassembly. Its
            // exact activation path is authoritative, just as a Part's path.
            // Searching material triangles cannot discover an Assembly node.
            if (address && address->source_document_id == part_document_id &&
                (address->source_kind == zima::assembly::ComponentSourceKind::Part ||
                 address->source_kind == zima::assembly::ComponentSourceKind::Assembly)) {
                return workspace_.active_occurrence_path();
            }
        } catch (const std::invalid_argument&) {
            return std::nullopt;
        }
    }
    std::optional<std::string> only;
    std::set<std::string> paths;
    for (const auto& reference : assembly->session.document()
             .build_scene().original_references.triangle_references) {
        paths.insert(reference.instance_path);
    }
    for (const auto& path : paths) {
        const auto address = workspace_.resolve_occurrence(
            workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(path));
        if (!address || address->source_document_id != part_document_id) continue;
        if (only) return std::nullopt;
        only = path;
    }
    return only;
}

std::pair<zima::kernel::Vec3, zima::kernel::Vec3>
AssemblyWorkspaceWindow::active_part_local_ray(
    const zima::kernel::Vec3& origin,
    const zima::kernel::Vec3& direction) const {
    auto local_origin = origin;
    auto local_direction = direction;
    const auto* part = workspace_.open_part(workspace_.active_document_id());
    const auto* assembly = workspace_.open_assembly(workspace_.displayed_document_id());
    if (!part) return active_assembly_local_ray(origin, direction);
    if (assembly) {
        const auto occurrence = resolve_active_occurrence(part->session.document().document_id);
        if (!occurrence || occurrence->empty()) return {origin, direction};
        const auto path = zima::assembly::InstancePath::decode(*occurrence);
        local_origin = workspace_.occurrence_point_from_scene(
            assembly->session.document().document_id, path, origin);
        local_direction = workspace_.occurrence_direction_from_scene(
            assembly->session.document().document_id, path, direction);
    }
    if (const auto* sketch = active_sketch()) {
        if (const auto* body = sketch_body(*sketch)) {
            const auto frame = container_dimension_frame(body->scope.placement);
            local_origin = frame.inverse_point(local_origin);
            local_direction = frame.inverse_vector(local_direction);
        }
    }
    return {local_origin, local_direction};
}

std::pair<zima::kernel::Vec3, zima::kernel::Vec3>
AssemblyWorkspaceWindow::active_assembly_local_ray(
    const zima::kernel::Vec3& origin,
    const zima::kernel::Vec3& direction) const {
    const auto* active = workspace_.open_assembly(workspace_.active_document_id());
    const auto* displayed =
        workspace_.open_assembly(workspace_.displayed_document_id());
    if (active == nullptr || displayed == nullptr ||
        active->session.document().document_id ==
            displayed->session.document().document_id ||
        workspace_.active_occurrence_path().empty()) return {origin, direction};
    const auto path = zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
    return {
        workspace_.occurrence_point_from_scene(
            displayed->session.document().document_id, path, origin),
        workspace_.occurrence_direction_from_scene(
            displayed->session.document().document_id, path, direction),
    };
}

void AssemblyWorkspaceWindow::show_reference_repair(bool report_empty) {
    if(properties_dialog_||!active_sketch_id_.empty()||active_browser_||active_file_manager_||active_preview_||active_render_page_)return;
    const auto document=workspace_.active_document_id();
    const auto displayed=workspace_.displayed_document_id();
    const auto occurrence=workspace_.active_occurrence_path();
    const auto runtime=[this,document]() -> std::shared_ptr<const int> {
        if(const auto* part=workspace_.open_part(document))return part->runtime_identity;
        if(const auto* assembly=workspace_.open_assembly(document))return assembly->runtime_identity;
        return {};
    };
    const auto identity=runtime();if(!identity)return;
    const auto current=[this,document,displayed,occurrence,runtime,identity] {
        return !active_browser_&&!active_file_manager_&&!active_preview_&&!active_render_page_ &&
            workspace_.displayed_document_id()==displayed && workspace_.active_document_id()==document &&
            workspace_.active_occurrence_path()==occurrence && runtime()==identity;
    };
    const auto collect=[this,document,occurrence,current] {
        std::vector<ReferenceRepairItem> result;
        if(!current())return result;
        const auto* part=workspace_.open_part(document);
        const auto* owner=workspace_.open_assembly(document);
        std::unordered_map<std::string,const assembly::PartOccurrence*> components;
        std::set<std::pair<QString,QString>> seen;
        for(QTreeWidgetItemIterator it(tree_);*it;++it) {
            auto* item=*it;
            const auto issue=item->data(0,reference_issue_role).toString();
            if(issue.isEmpty()||item->data(0,reference_document_role).toString().toStdString()!=document)continue;
            // Owned subrows are repaired through their existing owning editor.
            // The same failed support must not produce several repair steps.
            for(auto* parent=item->parent();parent;parent=parent->parent()) {
                if(parent->data(0,Qt::UserRole+3)=="part-body")break;
                if(parent->data(0,reference_document_role)==item->data(0,reference_document_role))item=parent;
            }
            const auto object=item->data(0,reference_object_role).toString();
            const auto path=item->data(0,Qt::UserRole+1).toString();
            const auto kind=item->data(0,Qt::UserRole+3).toString();
            const bool component=kind=="part-occurrence"||kind=="assembly-occurrence";
            auto owner_path=path.toStdString();
            if(component) {
                const auto parent=assembly::InstancePath::decode(owner_path).parent();
                owner_path=parent?parent->encoded():std::string{};
            }
            if(owner_path!=occurrence||object.isEmpty()||!seen.emplace(object,path).second)continue;
            ReferenceRepairItem problem{object,path,kind,item->text(0),issue,item->icon(0),tree_->indexFromItem(item)};
            const auto id=object.toStdString();
            if(component&&owner) {
                if(components.empty())for(const auto& entry:owner->session.document().components)
                    components.emplace(entry.occurrence_id,&entry);
                const auto found=components.find(id);
                if(found==components.end())continue;
                const auto& entry=*found->second;
                if(entry.suppressed||entry.derived_copy||entry.source_kind==assembly::ComponentSourceKind::Pattern)continue;
                problem.suppression=RepairSuppression::Component;
                if(entry.source_missing) {
                    problem.missing_source=true;
                    const auto file=owner->path.parent_path()/entry.source_path;
                    problem.issue=tr("Chybí zdrojový soubor.\n%1").arg(QString::fromStdString(zima::document::path_to_utf8(file)));
                }
            } else if(part) {
                const auto& doc=part->session.document();
                if(const auto* body=doc.body_history.find(id)) {
                    if(body->suppressed)continue;
                    if(doc.body_history.active_body_id()!=id)problem.suppression=RepairSuppression::Body;
                } else if(doc.find_container(id)||doc.find_construction(id)||
                        std::ranges::any_of(doc.sketches,[&](const auto& s){return s.id==id&&s.owner_container_id.empty();})) {
                    if(const auto* body=doc.body_owner_for_object(id);body&&body->suppressed)continue;
                    if(workspace::part_history_suppressed(doc,id))continue;
                    if(!doc.sheet_from_body_child_bound(id))problem.suppression=RepairSuppression::History;
                }
            } else if(owner) {
                if(const auto* cut=owner->session.document().find_cut(id)) {
                    if(cut->definition.suppressed)continue;
                    problem.suppression=RepairSuppression::Cut;
                }
            }
            result.push_back(std::move(problem));
        }
        std::stable_partition(result.begin(),result.end(),[](const auto& item){return item.missing_source;});
        return result;
    };
    auto issues=collect();
    if(issues.empty()){
        if(report_empty)state_->setText(tr("Žádné nevyřešené prvky."));
        return;
    }
    auto* dialog=new ReferenceRepairDialog(this,!report_empty);
    const QPointer<ReferenceRepairDialog> guide(dialog);
    const auto find=[this,document,current](const ReferenceRepairItem& target) -> QTreeWidgetItem* {
        if(!current())return nullptr;
        if(target.index.isValid())return tree_->itemFromIndex(target.index);
        for(QTreeWidgetItemIterator it(tree_);*it;++it) {
            auto* item=*it;
            if(item->data(0,reference_document_role).toString().toStdString()==document &&
                item->data(0,reference_object_role).toString()==target.object &&
                item->data(0,Qt::UserRole+1).toString()==target.path &&
                item->data(0,Qt::UserRole+3).toString()==target.kind)return item;
        }
        return nullptr;
    };
    dialog->select_item=[this,guide,find,current](const ReferenceRepairItem& target) {
        if(!guide)return;
        if(!current()){guide->reject();return;}
        if(auto* item=find(target)) {
            const QSignalBlocker block(tree_);
            guide->step_cursor.show_before(tree_,item);
            tree_->clearSelection();item->setSelected(true);tree_->setCurrentItem(item);
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree_->scrollToItem(item);
        }
    };
    auto* return_to_guide=new QTimer(dialog);
    return_to_guide->setInterval(100);
    const auto revision=[this,document]() {
        if(const auto* part=workspace_.open_part(document))return part->session.revision();
        return workspace_.open_assembly(document)->session.revision();
    };
    auto pending=std::make_shared<std::optional<decltype(revision())>>();
    const auto resume=[this,guide,current,collect,return_to_guide,revision,pending] {
        if(!guide)return;
        if(!current()){guide->reject();return;}
        if(properties_dialog_||!active_sketch_id_.empty())return;
        return_to_guide->stop();
        if(*pending&&**pending!=revision()) {
            pending->reset();
            guide->reject();
            // Wait for the owner's Properties teardown before publishing a
            // new calculation. Cancel and unchanged OK never reach this path.
            QTimer::singleShot(0,this,[this,current] {
                if(current()&&!properties_dialog_&&active_sketch_id_.empty())regenerate_active_document();
            });
            return;
        }
        pending->reset();
        properties_dialog_=guide;
        guide->set_items(collect());guide->show();guide->raise();
    };
    // Owned Sketch editors can destroy and recreate their parent Properties.
    // Observe only the end of that editing session, without rebuilding a scene
    // or inspecting geometry while its editor is active.
    connect(return_to_guide,&QTimer::timeout,dialog,resume);
    dialog->edit_item=[this,guide,document,current,find,resume,return_to_guide,revision,pending,report_empty]
            (const ReferenceRepairItem& target,RepairAction action) {
        if(!guide)return;
        if(!current()){guide->reject();return;}
        guide->show_submission_error({});
        guide->step_cursor.clear(tree_);
        guide->hide();
        if(properties_dialog_==guide)properties_dialog_=nullptr;
        try {
            const auto id=target.object.toStdString();
            if(const auto* part=workspace_.open_part(document);part&&target.suppression!=RepairSuppression::Body)
                if(const auto* body=part->session.document().body_owner_for_object(id))
                    if(body->scope.id!=part->session.document().body_history.active_body_id())activate_body(body->scope.id);
            if(!report_empty||action!=RepairAction::Properties)*pending=revision();
            if(action==RepairAction::Suppress) {
                switch(target.suppression) {
                case RepairSuppression::Component: {
                    const auto edit=workspace::prepare_component_edit(workspace_,document,id);
                    auto value=edit.initial;value.suppressed=true;
                    static_cast<void>(workspace::commit_component_properties(workspace_,edit,value));
                    break;
                }
                case RepairSuppression::History:
                    static_cast<void>(workspace::set_part_history_suppressed(workspace_,document,kernel_,id,true));break;
                case RepairSuppression::Body:
                    static_cast<void>(workspace::set_part_body_suppressed(workspace_,kernel_,document,id,true));break;
                case RepairSuppression::Cut:
                    workspace::set_assembly_cut_suppressed(workspace_,kernel_,document,id,true);break;
                case RepairSuppression::None:break;
                }
            } else if(action==RepairAction::Locate||action==RepairAction::Replace) {
                const auto* owner=workspace_.open_assembly(document);
                const auto generation=owner->session.data_generation();
                const auto directory=owner->path.empty()?working_directory_:owner->path.parent_path();
                auto* picker=ComponentFileDialog::source_picker(application_settings_,
                    QString::fromStdString(zima::document::path_to_utf8(directory)),this,
                    action==RepairAction::Locate?tr("Najít původní soubor…"):tr("Nahradit komponentu…"),
                    [this](const QString& path){return file_manager_native_parameters(path);});
                properties_dialog_=picker;
                connect(picker,&QObject::destroyed,this,[this,picker]{if(properties_dialog_==picker)properties_dialog_=nullptr;});
                connect(picker,&QDialog::accepted,guide,[this,guide,picker,current,document,generation,id,action,pending] {
                    if(!current()||properties_dialog_!=picker)return;
                    if(workspace_.open_assembly(document)->session.data_generation()!=generation) {
                        pending->reset();
                        guide->show_submission_error(tr("The document changed while component properties were open."));
                        return;
                    }
                    try {
                        const auto file=std::filesystem::u8path(picker->selected_file().toStdString());
                        ui::OperationActivity::Scope loading(operation_activity_,tr("Pracuji…"));
                        if(action==RepairAction::Locate)
                            workspace::relink_component_source(workspace_,document,id,file,
                                [](auto task){run_background_task(std::move(task));});
                        else workspace::replace_missing_component_source(workspace_,kernel_,document,id,file);
                    } catch(const std::exception& error) {
                        pending->reset();
                        guide->show_submission_error(tr(error.what()));
                    }
                });
                picker->show();
            } else if(auto* item=find(target))show_tree_item_properties(item);
        } catch(const std::exception& error) {
            guide->show_submission_error(tr(error.what()));
        }
        if(auto* editor=properties_dialog_;editor&&editor!=guide) {
            // Existing editor teardown clears properties_dialog_ on destruction,
            // after finished(). Resume only after that cleanup has run.
            connect(editor,&QObject::destroyed,guide,[guide,resume,return_to_guide] {
                if(guide) {
                    return_to_guide->start();
                    QTimer::singleShot(0,guide,resume);
                }
            });
        } else {
            // The ordinary missing-source picker can be cancelled before an
            // editor exists. Resume without inventing a submission failure or
            // replacing a more specific exception reported above.
            return_to_guide->start();
            resume();
        }
    };
    connect(dialog,&QDialog::finished,this,[this,guide](int) {
        if(guide)guide->step_cursor.clear(tree_);
        if(properties_dialog_==guide)properties_dialog_=nullptr;
    });
    const auto check_context=[guide,current] {
        if(guide)QTimer::singleShot(0,guide,[guide,current] {
            if(guide&&!current())guide->reject();
        });
    };
    connect(tabs_,&QTabBar::currentChanged,dialog,[check_context](int){check_context();});
    // Opening/closing a document may replace the Tree with tab signals blocked.
    connect(tree_->model(),&QAbstractItemModel::modelReset,dialog,check_context);
    properties_dialog_=dialog;dialog->set_items(std::move(issues));dialog->show();
}

void AssemblyWorkspaceWindow::regenerate_active_part() {
    auto* part = workspace_.open_part(workspace_.active_document_id());
    if (part == nullptr || properties_dialog_ != nullptr) return;
    try {
        ui::OperationActivity::Scope activity(operation_activity_, tr("Regeneruji Part…"));
        const bool references_changed = workspace::regenerate_part(
            workspace_, kernel_, workspace_.active_document_id(),
            part_calculation_policy()).references_changed;
        refresh_tabs();
        preserve_view_on_refresh_ = true;
        refresh_scene();
        const auto& results = part->session.calculated_boundaries();
        state_->setText(!results.empty() && !results.back().calculation_errors.empty()
            ? tr("Regenerace zachovala platnou geometrii. Nevypočítané prvky jsou označeny ve stromu.")
            : references_changed
                ? tr("Part byl regenerován a externí reference skic byly obnoveny.")
                : tr("Part byl regenerován."));
    } catch (const std::exception& error) {
        if(const auto* relation=dynamic_cast<const document::RelationError*>(&error))
            report_operation_error(tr("Regenerace Partu selhala"),tr("Line %1: %2 %3").arg(relation->line).arg(tr(relation->message.c_str()),QString::fromStdString(relation->detail)));
        else report_operation_error(tr("Regenerace Partu selhala"), tr(error.what()));
    }
    show_reference_repair(false);
}

void AssemblyWorkspaceWindow::undo() {
    if (properties_dialog_ != nullptr) return;
    if(section_sketch_history(false))return;
    QElapsedTimer preparation_timer;preparation_timer.start();
    cancel_sketch_segment();
    const bool retain_drag=component_drag_history_scene_matches(false);
    const auto retain_appearance=retain_appearance_history_scene(workspace_,*viewer_,false);
    if(!retain_drag)discard_component_drag_history_scene();
    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
        "Workspace Undo preparation: %.3f ms\n",preparation_timer.nsecsElapsed()/1e6);
    QElapsedTimer timer;timer.start();
    try {
        if (workspace::step_document_history(workspace_, workspace_.active_document_id(),
                workspace::HistoryDirection::Undo)) {
            const auto inspected_sketch=sketch_inspection_in_overlay_&&workspace_.open_assembly(workspace_.active_document_id())
                ?construction_dimension_object_id_:std::string{};
            if(!inspected_sketch.empty())static_cast<void>(finish_parameter_dimensions(false));
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Workspace Undo history/dependencies: %.3f ms\n",timer.nsecsElapsed()/1e6);
            timer.restart();
            if(retain_appearance&&retain_appearance()) {
                update_viewer_body_colors();
                undo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Undo));
                redo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Redo));
                update_body_color_actions();
            } else {
                if(workspace_.open_assembly(workspace_.displayed_document_id()))preserve_view_on_refresh_=true;
                refresh_scene({},true,retain_drag?restore_component_drag_history_scene(false):std::function<bool()>{});
            }
            if(!inspected_sketch.empty())show_parameter_dimensions(inspected_sketch);
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Workspace Undo scene: %.3f ms\n",timer.nsecsElapsed()/1e6);
        }
        timer.restart();refresh_tabs();
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Workspace Undo tabs: %.3f ms\n",timer.nsecsElapsed()/1e6);
    } catch (const std::exception& error) {
        report_operation_error(tr("Zpět"), tr(error.what()));
    }
}

void AssemblyWorkspaceWindow::redo() {
    if (properties_dialog_ != nullptr) return;
    if(section_sketch_history(true))return;
    QElapsedTimer preparation_timer;preparation_timer.start();
    cancel_sketch_segment();
    const bool retain_drag=component_drag_history_scene_matches(true);
    const auto retain_appearance=retain_appearance_history_scene(workspace_,*viewer_,true);
    if(!retain_drag)discard_component_drag_history_scene();
    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
        "Workspace Redo preparation: %.3f ms\n",preparation_timer.nsecsElapsed()/1e6);
    QElapsedTimer timer;timer.start();
    try {
        if (workspace::step_document_history(workspace_, workspace_.active_document_id(),
                workspace::HistoryDirection::Redo)) {
            const auto inspected_sketch=sketch_inspection_in_overlay_&&workspace_.open_assembly(workspace_.active_document_id())
                ?construction_dimension_object_id_:std::string{};
            if(!inspected_sketch.empty())static_cast<void>(finish_parameter_dimensions(false));
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Workspace Redo history/dependencies: %.3f ms\n",timer.nsecsElapsed()/1e6);
            timer.restart();
            if(retain_appearance&&retain_appearance()) {
                update_viewer_body_colors();
                undo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Undo));
                redo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Redo));
                update_body_color_actions();
            } else {
                if(workspace_.open_assembly(workspace_.displayed_document_id()))preserve_view_on_refresh_=true;
                refresh_scene({},true,retain_drag?restore_component_drag_history_scene(true):std::function<bool()>{});
            }
            if(!inspected_sketch.empty())show_parameter_dimensions(inspected_sketch);
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Workspace Redo scene: %.3f ms\n",timer.nsecsElapsed()/1e6);
        }
        timer.restart();refresh_tabs();
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Workspace Redo tabs: %.3f ms\n",timer.nsecsElapsed()/1e6);
    } catch (const std::exception& error) {
        report_operation_error(tr("Znovu"), tr(error.what()));
    }
}

} // namespace zima::app
