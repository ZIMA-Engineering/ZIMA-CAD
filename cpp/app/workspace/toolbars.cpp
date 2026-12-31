#include "../model_tree.hpp"
#include "../print_command.hpp"
#include <QTabBar>
#include "../screw_flight_dialog.hpp"
#include <QSaveFile>
#include "../fem_condition_labels.hpp"
#include "../wire_fem_workspace.hpp"
#include "../imported_face_editor.hpp"
#include "workspace_internal.hpp"
#include "family_table_access.hpp"
#include "../tree_expansion_state.hpp"
#include "../motion_program_dialog.hpp"
#include "../sketch_confirmation_controls.hpp"
#include "../dxf/editor.hpp"
#include "../figures/figure_tab.hpp"
#include <zima/workspace/shell_operations.hpp>
#include <zima/document/sheet_transition.hpp>
#include <zima/workspace/solid_state_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/mechanism_part_sources.hpp>
#include "../command_button_paint.hpp"
#include "../documentation.hpp"
#include "../pdf_preview_tab.hpp"
#include "../mechanism_motion_controller.hpp"
#include "../mechanism_player.hpp"
#include "../flexibility_motion_controller.hpp"
#include "../flexibility_definition_dialog.hpp"
#include "../mechanism_definition_dialog.hpp"
#include "../component_reference_kind.hpp"
#include <QScopeGuard>

namespace zima::app {
using namespace workspace_detail;

namespace {


} // namespace

#include "../mechanism_inspection.inc"

void AssemblyWorkspaceWindow::update_document_area_visibility() {
    refresh_named_view_choices();
    const bool web=active_browser_!=nullptr;
    const bool files=active_file_manager_!=nullptr;const bool preview=active_preview_!=nullptr;
    const bool render=active_render_page_!=nullptr;
    const bool has_document = workspace_.size() != 0 && !web && !files && !preview && !render;
    if(!has_document&&document_splitter_&&document_splitter_->isVisible())
        remember_document_camera();
    if(render_stack_)render_stack_->setVisible(render);
    if (tabs_ != nullptr) tabs_->setVisible(workspace_.size()!=0||!browser_tabs_.empty()||!file_manager_tabs_.empty()||!preview_tabs_.empty());
    auto* dxf=dynamic_cast<DxfEditor*>(active_preview_.data());
    auto* figure=dynamic_cast<FigureTab*>(active_preview_.data());
    if(preview_stack_)preview_stack_->setVisible(preview);
    if(browser_stack_)browser_stack_->setVisible(web);
    if(file_manager_stack_)file_manager_stack_->setVisible(files);
    if (document_splitter_ != nullptr) document_splitter_->setVisible(has_document);
    if (command_guidance_) {
        const bool pdf = dynamic_cast<PdfPreviewTab*>(active_preview_.data()) != nullptr;
        command_guidance_->set_context_visible(!web && !files && !pdf && !dxf && !figure);
        QWidget* feedback_view = web ? static_cast<QWidget*>(browser_stack_)
            : files ? static_cast<QWidget*>(file_manager_stack_)
            : preview ? static_cast<QWidget*>(preview_stack_)
            : render ? static_cast<QWidget*>(render_stack_) : centralWidget();
        if (has_document) {
            feedback_view = workspace_.open_drawing(workspace_.displayed_document_id())
                ? drawing_workspace_->findChild<QWidget*>("drawingCanvas") : viewer_;
        }
        // An empty workspace is itself a canvas. A fixed-height header would
        // be vertically centred when every expanding page in the layout hides.
        const bool page_controls = web || files || preview || render;
        command_guidance_->set_view(has_document || !page_controls ? feedback_view
            : centralWidget()->findChild<QWidget*>("workspaceFeedbackHeader"));
        operation_activity_->set_view(feedback_view);
        if(!has_document&&!page_controls&&!operation_activity_->active())
            command_guidance_->set_message(tr("Set your working directory. Then choose New File, Open File or File Manager."),false);
    }
    if (centralWidget() != nullptr) centralWidget()->update();
    const bool writable=has_document&&!workspace_.part_read_only(workspace_.active_document_id());
    save_action_->setEnabled(writable||render);
    save_as_action_->setEnabled(has_document||render);
    close_document_action_->setEnabled(has_document||web||files||preview||render);
    regenerate_document_action_->setVisible(has_document);
    regenerate_document_action_->setEnabled(writable);
    refresh_file_manager_action_->setVisible(files);
    refresh_file_manager_action_->setEnabled(files);
    fit_view_action_->setEnabled(has_document);
    selection_action_->setEnabled(has_document);
    selection_filter_combo_->setEnabled(has_document &&
        !workspace_.open_drawing(workspace_.active_document_id()));
    import_action_->setEnabled(writable);
    export_action_->setEnabled(has_document||render);
    parameters_action_->setEnabled(writable);
    const bool has_editable_model = has_document &&
        (workspace_.open_part(workspace_.active_document_id()) != nullptr ||
         workspace_.open_assembly(workspace_.active_document_id()) != nullptr);
    material_action_->setEnabled(writable&&workspace_.open_part(workspace_.active_document_id()) != nullptr);
    relations_action_->setEnabled(writable&&has_editable_model);
    family_table_action_->setEnabled(has_editable_model&&!is_part_family_member(workspace_,workspace_.active_document_id()));
    file_settings_action_->setEnabled(writable&&has_editable_model);
    standard_views_menu_->menuAction()->setEnabled(has_document);
    for (auto* action : {wire_action_, hidden_edges_action_, no_hidden_edges_action_,
                         shaded_edges_action_, shaded_action_,
                         orthographic_camera_action_, perspective_camera_action_,
                         fly_camera_action_, show_origins_action_, show_points_action_,
                         show_axes_action_, show_planes_action_, show_surfaces_action_, show_sketches_action_, show_dimensions_action_, show_symbols_action_}) {
        action->setEnabled(has_document);
    }
    update_application_actions();
    if(command_insert_menu_)command_insert_menu_->setEnabled(writable);
    if(undo_action_)undo_action_->setEnabled((has_document||render)&&undo_action_->isEnabled());
    if(redo_action_)redo_action_->setEnabled((has_document||render)&&redo_action_->isEnabled());
    if(render)if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
        undo_action_->setEnabled(part->session.can_undo());redo_action_->setEnabled(part->session.can_redo());
    }else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
        undo_action_->setEnabled(assembly->session.can_undo());redo_action_->setEnabled(assembly->session.can_redo());
    }
    if(section_action_&&(web||files||preview||render))section_action_->setEnabled(false);
    if(measure_action_&&(web||files||preview||render))measure_action_->setEnabled(false);
    refresh_delete_file_actions();
    if(preview)for(auto* action:{rename_document_action_,delete_current_file_action_})action->setEnabled(false);
    if(figure){
        const bool rigged=!figure->model().joints().empty();
        save_action_->setEnabled(rigged);save_as_action_->setEnabled(rigged);fit_view_action_->setEnabled(true);
        undo_action_->setEnabled(figure->canUndo());redo_action_->setEnabled(figure->canRedo());
    }
    if(dxf){
        save_action_->setEnabled(true);save_as_action_->setEnabled(true);fit_view_action_->setEnabled(true);
        undo_action_->setEnabled(dxf->canUndo());redo_action_->setEnabled(dxf->canRedo());
    }
    if (!has_document && state_ != nullptr) state_->setText(tr("Připraveno."));
}

void AssemblyWorkspaceWindow::update_application_actions() {
    if(section_action_)section_action_->setText(tr("Create section"));
    if(section_action_)section_action_->setEnabled((workspace_.active_document_id()==workspace_.displayed_document_id()||workspace_.open_assembly(workspace_.active_document_id()))&&!workspace_.open_drawing(workspace_.displayed_document_id())&&!properties_dialog_&&active_sketch_id_.empty()&&!template_sketch());
    for (auto* action : application_actions_) action->setEnabled(false);
    if(application_mode_selector_)application_mode_selector_->hide();
    if (workspace_.size() == 0 || active_browser_ || active_file_manager_ || active_preview_ || active_render_page_) return;
    const auto owner=workspace_.active_document_id();
    const auto saved=document_application_modes_.find(owner);
    active_application_=saved==document_application_modes_.end()
        ? (workspace_.open_assembly(owner)?ApplicationMode::Assembly:ApplicationMode::Modeling) : saved->second;
    const auto* part_owner=workspace_.open_part(owner);
    const bool standalone=part_owner&&owner==workspace_.displayed_document_id();
    auto* simulations=application_actions_[static_cast<std::size_t>(ApplicationMode::Simulations)];
    simulations->setText(tr("Simulations"));
    // CFD uses geometry from the current Body, but its navigation belongs
    // to the document. Preserve the active input for sections and studies.
    const bool part_cfd=standalone&&active_application_==ApplicationMode::Cfd;
    const bool body_modes=standalone&&(part_cfd||part_owner->session.document().body_history.active_body_id().empty()||
        active_fem_body()||active_render_body()||active_cam_body());
    auto* modeling=application_actions_[static_cast<std::size_t>(ApplicationMode::Modeling)];
    simulations->setEnabled(body_modes||workspace_.open_assembly(owner));
    modeling->setText(body_modes?tr("Díl"):tr("Modelování"));
    if(modeling->property("bodyModes").toBool()!=body_modes) {
        modeling->setProperty("bodyModes",body_modes);
        modeling->setIcon(body_modes?resource_tree_icon("part"):resource_icon("part"));
    }
    if (workspace_.open_drawing(workspace_.displayed_document_id()) != nullptr) {
        application_actions_[static_cast<std::size_t>(ApplicationMode::Drawing)]
            ->setEnabled(true);
        active_application_ = ApplicationMode::Drawing;
    } else if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
        const bool active_body = !part->session.document().body_history.active_body_id().empty();
        const bool fem=active_fem_body(),render=active_render_body(),cam=active_cam_body();
        modeling->setEnabled(body_modes||(!fem&&!render&&!cam));
        application_actions_[static_cast<std::size_t>(ApplicationMode::Fem)]->setEnabled(body_modes||fem);
        application_actions_[static_cast<std::size_t>(ApplicationMode::Render)]->setEnabled(body_modes||render);
        application_actions_[static_cast<std::size_t>(ApplicationMode::Cam)]->setEnabled(body_modes||cam);
        application_actions_[static_cast<std::size_t>(ApplicationMode::Cfd)]->setEnabled(standalone);
        if(cam)active_application_=ApplicationMode::Cam;
        else if(render)active_application_=ApplicationMode::Render;
        else if(fem)active_application_=ApplicationMode::Fem;
        else if (active_body&&!part_cfd) {
            const auto* body=part->session.document().body_history.find(part->session.document().body_history.active_body_id());
            application_actions_[static_cast<std::size_t>(ApplicationMode::Mech)]->setEnabled(body&&!body->derived_copy&&!body->suppressed);
            application_actions_[static_cast<std::size_t>(ApplicationMode::SheetMetal)]
                ->setEnabled(true);
            application_actions_[static_cast<std::size_t>(ApplicationMode::Surface)]
                ->setEnabled(true);
        }
        if(body_modes&&active_body&&!part_cfd)
            part_mode_bodies_[{owner,active_application_}]=part->session.document().body_history.active_body_id();
        if (!application_actions_[static_cast<std::size_t>(active_application_)]
                 ->isEnabled()) {
            active_application_ = ApplicationMode::Modeling;
        }
    } else if (workspace_.open_assembly(workspace_.active_document_id()) != nullptr) {
        application_actions_[static_cast<std::size_t>(ApplicationMode::Assembly)]
            ->setEnabled(true);
        application_actions_[static_cast<std::size_t>(ApplicationMode::Mechanisms)]
            ->setEnabled(true);
        application_actions_[static_cast<std::size_t>(ApplicationMode::Render)]->setEnabled(true);
        application_actions_[static_cast<std::size_t>(ApplicationMode::Fem)]->setEnabled(true);
        application_actions_[static_cast<std::size_t>(ApplicationMode::Cfd)]->setEnabled(true);
        if(active_application_!=ApplicationMode::Mechanisms&&active_application_!=ApplicationMode::Render&&
           active_application_!=ApplicationMode::Fem&&active_application_!=ApplicationMode::Cfd&&active_application_!=ApplicationMode::Simulations)
            active_application_ = ApplicationMode::Assembly;
    }
    // Creation previews its workspace without persisting a switch on Cancel.
    if(properties_dialog_) {
        const auto mode=properties_dialog_->property("creationApplication");
        if(mode.isValid())active_application_=static_cast<ApplicationMode>(mode.toInt());
    }
    application_actions_[static_cast<std::size_t>(active_application_)]->setChecked(true);
    const bool assembly_context=workspace_.open_assembly(owner)!=nullptr;
    const bool overview=file_overviews_.contains(owner)&&owner==workspace_.displayed_document_id()&&
        ((standalone&&active_application_==ApplicationMode::Modeling&&
          part_owner->session.document().body_history.active_body_id().empty())||
         (assembly_context&&active_application_==ApplicationMode::Assembly));
    const bool focused=active_application_==ApplicationMode::Mechanisms||active_application_==ApplicationMode::Simulations||active_application_==ApplicationMode::Render||active_application_==ApplicationMode::Fem||
        active_application_==ApplicationMode::Cam||active_application_==ApplicationMode::Cfd;
    const bool model_group=(assembly_context||standalone)&&!overview;
    if(applications_menu_&&!file_tool_actions_.isEmpty()&&
        applications_menu_->actions().contains(file_tool_actions_.first())==model_group) {
        if(model_group)for(auto* action:file_tool_actions_)applications_menu_->removeAction(action);
        else applications_menu_->addActions(file_tool_actions_);
    }
    if(application_mode_selector_) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const bool part_context=part&&!part_cfd&&
            !part->session.document().body_history.active_body_id().empty();
        const bool fem=active_fem_body(),render=active_render_body(),cam=active_cam_body();
        if(modeling_mode_button_)
            modeling_mode_button_->setVisible(!focused&&(body_modes||part_context));
        simulations_mode_button_->setVisible(overview||active_application_==ApplicationMode::Simulations);
        fem_mode_button_->setVisible(active_application_==ApplicationMode::Fem);
        cfd_mode_button_->setVisible(active_application_==ApplicationMode::Cfd);
        if(render_mode_button_)render_mode_button_->setVisible(overview||active_application_==ApplicationMode::Render);
        if(cam_mode_button_)cam_mode_button_->setVisible((standalone&&overview)||active_application_==ApplicationMode::Cam);
        if(assembly_mode_button_)assembly_mode_button_->setVisible(assembly_context&&!focused);
        if(mechanisms_mode_button_)mechanisms_mode_button_->setVisible(assembly_context&&active_application_==ApplicationMode::Mechanisms);
        if(sheet_metal_mode_button_)
            sheet_metal_mode_button_->setVisible(part_context&&!fem&&!render&&!cam);
        if(surface_mode_button_)
            surface_mode_button_->setVisible(part_context&&!fem&&!render&&!cam);
        if(mech_mode_button_)mech_mode_button_->setVisible(part_context&&!fem&&!render&&!cam);
        application_mode_selector_->setVisible(
            (part_context||body_modes||assembly_context)&&
            !workspace_.open_drawing(workspace_.displayed_document_id()));
    }
    if(properties_dialog_ || !active_sketch_id_.empty() || section_dialog_)
        for(auto* action:application_actions_)action->setEnabled(false);
    update_assembly_group_states();
}

void AssemblyWorkspaceWindow::set_active_application(ApplicationMode mode,bool file_overview) {
    const bool was_render=active_render_body();
    const bool was_fem=active_fem_body();
    const auto index = static_cast<std::size_t>(mode);
    if (index >= application_actions_.size() ||
        !application_actions_[index]->isEnabled()) {
        update_application_actions();
        return;
    }
    if(wire_fem_&&mode!=ApplicationMode::Fem)WireFemWorkspace::leave(*this,true);
    const auto owner=workspace_.active_document_id();
    if(mode==ApplicationMode::Assembly&&owner==workspace_.displayed_document_id()) {
        if(file_overview)file_overviews_.insert(owner);
        else file_overviews_.erase(owner);
    }
    if(auto* part=workspace_.open_part(owner);part&&owner==workspace_.displayed_document_id()) {
        if(mode==ApplicationMode::Modeling)file_overviews_.erase(owner);
        const auto& graph=part->session.document().body_history;
        const auto* current=graph.find(graph.active_body_id());
        if(!current||current->kind()!=document::BodyKind::Material||
           (active_application_==ApplicationMode::Cfd&&mode!=ApplicationMode::Modeling&&mode!=ApplicationMode::Cfd)) {
            // Navigation uses the session's active Body only. Do not commit history,
            // manufacture a setup, or pick a deleted or suppressed definition.
            std::string target;
            if(mode!=ApplicationMode::Modeling&&mode!=ApplicationMode::Cfd&&mode!=ApplicationMode::Simulations) {
                const auto kind=mode==ApplicationMode::Fem?document::BodyKind::Fem:
                    mode==ApplicationMode::Render?document::BodyKind::Render:document::BodyKind::Cam;
                const auto usable=[kind](const auto& b){return b.kind()==kind&&!b.suppressed;};
                const auto last=part_mode_bodies_.find({owner,mode});
                const auto* body=last==part_mode_bodies_.end()?nullptr:graph.find(last->second);
                if(body&&usable(*body))target=body->scope.id;
                else for(const auto& candidate:graph.bodies())if(usable(candidate)){target=candidate.scope.id;break;}
            }
            document_application_modes_[owner]=mode;
            if(graph.active_body_id()!=target) {
                const auto expansion=capture_tree_expansion(tree_);
                part->session.activate_body(target);
                viewer_->clear_selection();preserve_view_on_refresh_=true;
                refresh_tabs();refresh_scene();restore_tree_expansion(tree_,expansion);
                return;
            }
        }
    }
    if(active_application_==ApplicationMode::Mechanisms&&mode!=ApplicationMode::Mechanisms&&viewer_)
        viewer_->set_feature_selected_edges({});
    active_application_ = mode;
    document_application_modes_[workspace_.active_document_id()]=mode;
    if(workspace_.open_assembly(owner)||workspace_.open_part(owner))update_application_actions();
    else application_actions_[index]->setChecked(true);
    rebuild_application_toolbar();
    update_assembly_group_states();
    inspect_mechanism_selection();
    // Ordinary priorities read the active workspace. Retire an unconfirmed
    // hover/cycling list while preserving an existing View/Tree selection.
    if(viewer_&&!viewer_->confirmed_candidate())viewer_->set_candidate_filter(viewer_->candidate_filter(),
        viewer_->advances_selection_on_hover());
    if(viewer_&&mode!=ApplicationMode::Cfd&&viewer_->property("tunnelDisplayMode").isValid()) {
        refresh_scene();
    } else if(workspace_.open_assembly(workspace_.active_document_id())&&(was_render!=active_render_body()||was_fem!=active_fem_body())) {
        preserve_view_on_refresh_=true;refresh_scene();
    }
}

void AssemblyWorkspaceWindow::activate_assembly_group(QTreeWidgetItem* item) {
    if(!item||properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
    const auto role=item->data(0,Qt::UserRole+3).toString();
    const bool fem=role=="part-fem-group"||role=="assembly-fem-group";
    const bool render=role=="document-renders",cam=role=="part-cam-group";
    const bool simulations=role=="document-simulations";
    if(!fem&&!render&&!cam&&!simulations&&role!="model-file"&&role!="assembly-model-group"&&role!="assembly-mechanisms-group"&&role!="document-cfd")return;
    if(simulations)item->setExpanded(true);
    // Activation can rebuild the Tree, so retain values rather than its item.
    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
    const auto owner=item->data(0,Qt::UserRole+2).toString().toStdString();
    if(workspace_.active_document_id()!=owner||workspace_.active_occurrence_path()!=path) {
        if(path.empty())deactivate_active_occurrence_for_test();
        else if(!activate_occurrence_for_test(path))return;
    }
    if(workspace_.active_document_id()!=owner||workspace_.active_occurrence_path()!=path)return;
    if(fem||render||cam||simulations) {
        const auto mode=simulations?ApplicationMode::Simulations:fem?ApplicationMode::Fem:render?ApplicationMode::Render:ApplicationMode::Cam;
        // A folder is the creation level, even when it contains definitions.
        // The file's mode buttons can still resume the last usable definition.
        if(wire_fem_)WireFemWorkspace::leave(*this,true);
        if(workspace_.open_assembly(owner)&&!active_fem_body()&&!active_render_body()&&
           !(render&&assembly_render_ids_.contains(owner))&&!(fem&&assembly_fem_ids_.contains(owner))) {
            set_active_application(mode);return;
        }
        const auto expansion=capture_tree_expansion(tree_);
        if(auto* part=workspace_.open_part(owner)) {
            if(owner!=workspace_.displayed_document_id())return;
            part->session.activate_body({});
        } else if(render)assembly_render_ids_.erase(owner);
        else if(fem)assembly_fem_ids_.erase(owner);
        file_overviews_.erase(owner);
        document_application_modes_[owner]=mode;
        viewer_->clear_selection();preserve_view_on_refresh_=true;
        refresh_tabs();refresh_scene();restore_tree_expansion(tree_,expansion);
        return;
    }
    set_active_application(role=="document-cfd"?ApplicationMode::Cfd:
        role=="assembly-mechanisms-group"?ApplicationMode::Mechanisms:ApplicationMode::Assembly,role=="model-file");
}

void AssemblyWorkspaceWindow::update_assembly_group_states() {
    if(!tree_)return;
    const QSignalBlocker block(tree_);
    const auto owner=QString::fromStdString(workspace_.active_document_id());
    const auto path=QString::fromStdString(workspace_.active_occurrence_path());
    const auto highlight=[](QTreeWidgetItem* item,bool active) {
        item->setBackground(0,active?QBrush(QColor("#4DD811")):QBrush{});
        item->setForeground(0,active?QBrush(QColor("#102027")):QBrush{});
        auto font=item->font(0);font.setBold(active);item->setFont(0,font);
    };
    if(const auto* part=workspace_.open_part(workspace_.displayed_document_id())) {
        auto* groups=model_tree_groups(tree_);
        const bool overview=groups!=tree_->invisibleRootItem()&&file_overviews_.contains(workspace_.active_document_id());
        const bool body_list=active_application_==ApplicationMode::Modeling&&
            part->session.document().body_history.active_body_id().empty()&&!properties_dialog_;
        if(groups!=tree_->invisibleRootItem())highlight(groups,body_list&&overview);
        for(int i=0;i<groups->childCount();++i) {
            auto* item=groups->child(i);
            const auto role=item->data(0,Qt::UserRole+3).toString();
            if(role=="part-result-body") {
                highlight(item,body_list&&!overview);
                const auto& graph=part->session.document().body_history;
                const auto* input=graph.find(graph.active_body_id());
                if(!properties_dialog_&&input&&input->kind()==document::BodyKind::Material) {
                    const auto id=QString::fromStdString(graph.active_body_id());
                    for(int j=0;j<item->childCount();++j) {
                        auto* row=item->child(j);
                        if(row->data(0,Qt::UserRole+3)=="part-body"&&row->data(0,Qt::UserRole)==id) {
                            highlight(row,active_application_!=ApplicationMode::Cfd);
                            break;
                        }
                    }
                }
            }
            else if(role=="document-simulations") {
                highlight(item,active_application_==ApplicationMode::Simulations);
                for(int j=0;j<item->childCount();++j) {
                    auto* child=item->child(j);
                    const bool fem=child->data(0,Qt::UserRole+3)=="part-fem-group";
                    highlight(child,fem?active_application_==ApplicationMode::Fem&&!active_fem_body()&&
                        !WireFemWorkspace::active(*this):child->data(0,Qt::UserRole+3)=="document-cfd"&&active_application_==ApplicationMode::Cfd);
                }
            }
            else if(role=="part-cam-group")highlight(item,active_application_==ApplicationMode::Cam&&!active_cam_body());
            else if(role=="document-renders")highlight(item,active_application_==ApplicationMode::Render&&!active_render_body());
        }
        return;
    }
    const bool overview=path.isEmpty()&&file_overviews_.contains(workspace_.active_document_id());
    const auto mechanism=QString::fromStdString(selected_mechanism_id());
    for(QTreeWidgetItemIterator it(tree_);*it;++it) {
        auto* item=*it;
        const auto role=item->data(0,Qt::UserRole+3).toString();
        ApplicationMode mode;
        if(role=="assembly-model-group"||role=="model-file")mode=ApplicationMode::Assembly;
        else if(role=="assembly-mechanisms-group"||role=="mechanism-definition")mode=ApplicationMode::Mechanisms;
        else if(role=="document-simulations")mode=ApplicationMode::Simulations;
        else if(role=="document-cfd")mode=ApplicationMode::Cfd;
        else if(role=="assembly-fem-group")mode=ApplicationMode::Fem;
        else if(role=="document-renders"&&item->data(0,Qt::UserRole+2).isValid())mode=ApplicationMode::Render;
        else continue;
        // A mode is active even before its first definition exists.
        const bool active=active_application_==mode&&item->data(0,Qt::UserRole+2).toString()==owner&&
            item->data(0,Qt::UserRole+1).toString()==path&&
            (mode!=ApplicationMode::Assembly||overview==(role=="model-file"))&&
            (role!="document-renders"||!active_render_body())&&
            (role!="assembly-fem-group"||(!active_fem_body()&&!WireFemWorkspace::active(*this)))&&
            (role!="assembly-mechanisms-group"||mechanism.isEmpty())&&
            (role!="mechanism-definition"||item->data(0,Qt::UserRole).toString()==mechanism);
        highlight(item,active);
    }
}

void AssemblyWorkspaceWindow::rebuild_application_toolbar() {
    if(auto* motion=FlexibilityMotionController::find(this);motion&&!motion->current())delete motion;
    if(auto* motion=MechanismMotionController::find(this);motion&&!motion->current())delete motion;
    const auto* confirmation_part = workspace_.open_part(workspace_.active_document_id());
    if (sketch_confirmation_) sketch_confirmation_->set_editing(
        !active_sketch_id_.empty() && !active_browser_ && !active_file_manager_ &&
        !active_preview_ && !active_render_page_ &&
        (!template_sketch() || (confirmation_part && confirmation_part->native_drawing_template)),
        application_settings_.sketch_view_confirmation);
    if (tools_toolbar_ == nullptr) return;
    if(fem_results_menu_) {
        fem_results_menu_->setTitle(tr("Results"));
        const bool available=active_fem_body()&&!properties_dialog_&&active_sketch_id_.empty()&&active_fem_deformation();
        const bool thermal=fem_thermal_analysis();
        const bool mechanical=!thermal||fem_expansion_analysis();
        fem_results_menu_->setEnabled(available);
        for(auto* action:fem_results_menu_->actions())action->setEnabled(available);
        auto* displacement=fem_results_menu_->findChild<QAction*>("femDisplacementResultAction");
        auto* stress=fem_results_menu_->findChild<QAction*>("femStressResultAction");
        auto* temperature=fem_results_menu_->findChild<QAction*>("femTemperatureResultAction");
        temperature->setText(tr("Temperature [°C]"));temperature->setVisible(thermal);
        temperature->setChecked(available&&show_fem_deformation_&&fem_result_quantity_==FemResultQuantity::Temperature);
        displacement->setVisible(mechanical);stress->setVisible(mechanical);
        for(const auto* name:{"femOriginalAction","femDeformationSettingsAction"})
            fem_results_menu_->findChild<QAction*>(name)->setVisible(mechanical);
        displacement->setText(tr("Displacement [mm]"));stress->setText(tr("Von Mises stress [MPa]"));
        stress->setToolTip(tr("Volume-averaged stress in each element, without nodal smoothing."));
        displacement->setChecked(available&&show_fem_deformation_&&fem_result_quantity_==FemResultQuantity::Displacement);
        stress->setChecked(available&&show_fem_deformation_&&fem_result_quantity_==FemResultQuantity::VonMises);
        if(!available||!show_fem_deformation_||!mechanical)set_fem_animation(false);
        const auto result_action=[&](const char* name,const QString& label,bool checked) {
            auto* action=fem_results_menu_->findChild<QAction*>(name);action->setText(label);action->setChecked(checked);return action;
        };
        result_action("femOriginalAction",tr("Transparent original"),fem_show_original_);
        result_action("femExtremaAction",tr("Show minimum / maximum"),fem_show_extrema_);
        result_action("femProbeAction",tr("Probe results"),fem_probe_enabled_)->setToolTip(
            fem_result_quantity_==FemResultQuantity::Temperature?tr("Click the displayed mesh to read the nearest surface node temperature."):
            tr("Click the displayed mesh to read the nearest surface node displacement or the owning element's average stress."));
        fem_results_menu_->findChild<QAction*>("femDeformationSettingsAction")->setText(tr("Deformation player"));
    }
    if(fem_mesh_menu_) {
        fem_mesh_menu_->setTitle(tr("Mesh"));
        const bool fem_active=active_fem_body()&&!active_browser_&&!active_file_manager_&&!active_preview_&&
            !workspace_.open_drawing(workspace_.displayed_document_id());
        fem_mesh_menu_->menuAction()->setVisible(fem_active);
        fem_mesh_menu_->setEnabled(fem_active&&!properties_dialog_);
        for(auto* action:fem_mesh_menu_->actions())action->setEnabled(fem_active&&!properties_dialog_);
        fem_mesh_menu_->findChild<QAction*>("femMeshSettingsAction")->setText(tr("Mesh settings"));
        if(auto* generate=fem_mesh_menu_->findChild<QAction*>("femGenerateMeshAction"))generate->setText(tr("Generate mesh"));
        if(auto* show=fem_mesh_menu_->findChild<QAction*>("femShowMeshAction")) {
            show->setText(tr("Show mesh"));
            const bool available=fem_active&&active_generated_fem_mesh();
            show->setEnabled(available&&!properties_dialog_);
            show->setChecked(available&&show_generated_fem_mesh_&&
                !(show_fem_deformation_&&active_fem_deformation()));
        }
        if(fem_solution_menu_) {
            fem_solution_menu_->setTitle(tr("Calculation"));
            fem_solution_menu_->menuAction()->setVisible(fem_active);
            fem_solution_menu_->setEnabled(fem_active&&!properties_dialog_);
            for(auto* action:fem_solution_menu_->actions())action->setEnabled(fem_active&&!properties_dialog_);
            const bool linear_part=fem_active&&workspace_.active_occurrence_path().empty()&&
                workspace_.open_part(workspace_.active_document_id())&&fem_analysis_kind()==document::FemAnalysisKind::LinearElasticStatic;
            const bool transfer=linear_part&&part_fem_mesh_current(active_fem_id());
            const auto pressure=transfer?fem_airfoil_label():QString{};
            auto* attach=fem_solution_menu_->findChild<QAction*>("femAirfoilAction");
            attach->setText(tr("CFD → FEM"));
            attach->setVisible(linear_part);
            attach->setEnabled(transfer&&!properties_dialog_);
            attach->setToolTip(transfer?tr("CFD → FEM"):tr("Generate the FEM mesh before solving."));
            auto* remove=fem_solution_menu_->findChild<QAction*>("femClearAirfoilAction");
            remove->setText(tr("Remove CFD pressure"));
            remove->setVisible(!pressure.isEmpty());
            remove->setEnabled(!pressure.isEmpty()&&!properties_dialog_);
            auto* statics=fem_solution_menu_->findChild<QAction*>("femLinearStaticsAction");
            statics->setText(
                fem_analysis_kind()==document::FemAnalysisKind::ThermalMechanical?tr("Thermal-mechanical analysis"):
                fem_thermal_analysis()?tr("Steady-state thermal analysis"):tr("Linear statics")+(pressure.isEmpty()?QString{}:QStringLiteral(" + CFD")));
            statics->setToolTip(pressure.isEmpty()?statics->text():statics->text()+" · "+pressure);
            if(!pressure.isEmpty())attach->setToolTip(pressure);
            auto* show=fem_solution_menu_->findChild<QAction*>("femShowDeformationAction");
            show->setText(fem_thermal_analysis()?tr("Show temperatures"):tr("Show deformation"));
            const bool available=fem_active&&active_fem_deformation();
            show->setEnabled(available&&!properties_dialog_);
            show->setChecked(available&&show_fem_deformation_);
        }
    }
    if(command_insert_menu_){command_insert_menu_->clear();command_insert_menu_->setEnabled(workspace_.size()!=0);}
    // The same actions serve the Part overview, active Body and Assembly.
    const bool body_commands=confirmation_part&&active_application_==ApplicationMode::Modeling&&
        confirmation_part->session.document().body_history.active_body_id().empty();
    if(mirror_action_)mirror_action_->setText(body_commands?tr("Mirror bodies"):tr("Zrcadlo"));
    if(pattern_action_)pattern_action_->setText(body_commands?tr("Body pattern"):tr("Pole"));
    // Rebuilding must publish one complete layout. A queued width correction
    // exposed the temporary narrow toolbar between clear() and the next event
    // turn, moving the right-hand commands (and the model viewport).
    const bool toolbar_updates=tools_toolbar_->updatesEnabled();
    tools_toolbar_->setUpdatesEnabled(false);
    const auto finish_toolbar=qScopeGuard([this,toolbar_updates] {
        int width=146;
        std::vector<QToolButton*> buttons;
        for(auto* action:tools_toolbar_->actions())
            if(auto* button=qobject_cast<QToolButton*>(tools_toolbar_->widgetForAction(action))) {
                width=std::max(width,button->sizeHint().width());buttons.push_back(button);
            }
        // The text beside the icon is clipped at fractional scaling for
        // long translated member FEM actions. Reserve both style margins.
        if(WireFemWorkspace::active(*this))width+=12;
        for(auto* button:buttons)button->setFixedWidth(width);
        if(auto* layout=tools_toolbar_->layout()) {layout->invalidate();layout->activate();}
        tools_toolbar_->setUpdatesEnabled(toolbar_updates);
    });
    tools_toolbar_->clear();
    if(auto* create=findChild<QAction*>("createMechanismAction"))create->setEnabled(false);
    if(active_render_page_)return;
    if(confirmation_part&&workspace_.part_read_only(workspace_.active_document_id())) {
        tools_toolbar_->addWidget(new QLabel(application_settings_.text("Read only","Read only"),tools_toolbar_));
        tools_toolbar_->addAction(selection_action_);
        if(!is_part_family_member(workspace_,workspace_.active_document_id())&&
           !confirmation_part->session.document().family_table.empty())tools_toolbar_->addAction(family_table_action_);
        for(auto* action:{save_action_,regenerate_document_action_,import_action_,parameters_action_,
                         material_action_,relations_action_,file_settings_action_,undo_action_,redo_action_})
            if(action)action->setEnabled(false);
        if(command_insert_menu_)command_insert_menu_->setEnabled(false);
        return;
    }
    if(active_sketch_id_.empty())sketch_edit_initial_.reset();
    else if(!sketch_edit_initial_||sketch_edit_initial_->id!=active_sketch_id_)
        if(const auto* sketch=active_sketch())sketch_edit_initial_=*sketch;
    if(cancel_sketch_action_)cancel_sketch_action_->setEnabled(!properties_dialog_&&sketch_edit_initial_&&sweep_profile_sketch_draft_);
    const bool drawing =
        workspace_.open_drawing(workspace_.displayed_document_id()) != nullptr;
    auto* import_editor=dynamic_cast<ImportedFaceEditor*>(properties_dialog_);
    const QString heading_text = import_editor?import_editor->windowTitle():drawing ? tr("Výkres")
        : active_application_ == ApplicationMode::Cam ? tr("CAM")
        : !active_sketch_id_.empty() ? tr("Skica")
        : active_application_ == ApplicationMode::Render ? tr("Render")
        : active_application_ == ApplicationMode::Simulations ? tr("Simulations")
        : active_application_ == ApplicationMode::Fem ? tr("FEM")
        : active_application_ == ApplicationMode::Cfd ? tr("CFD")
        : active_application_ == ApplicationMode::Modeling ? (application_actions_[0]->property("bodyModes").toBool()?tr("Bodies"):application_actions_[0]->text())
        : active_application_ == ApplicationMode::Assembly ? tr("Sestava")
        : active_application_ == ApplicationMode::Mechanisms ? tr("Mechanisms")
        : active_application_ == ApplicationMode::SheetMetal ? application_actions_[static_cast<std::size_t>(ApplicationMode::SheetMetal)]->text()
        : active_application_ == ApplicationMode::Surface ? tr("Plochy")
        : active_application_ == ApplicationMode::Mech ? tr("MECH")
        : active_application_ == ApplicationMode::Piping ? tr("Potrubí")
        : tr("Výkres");
    {
        auto* heading = new QLabel(heading_text, tools_toolbar_);
        if(import_editor){heading->setWordWrap(true);heading->setMaximumWidth(170);}
        heading->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        heading->setFont(tree_->font());
        heading->setStyleSheet(QStringLiteral("font-weight:600; padding:3px;"));
        tools_toolbar_->addWidget(heading);
    }
    const auto add_group_separator = [this] {
        tools_toolbar_->addSeparator();
        if(command_insert_menu_&&!command_insert_menu_->actions().empty())command_insert_menu_->addSeparator();
    };
    const auto add_command = [this,import_editor](QAction* action,bool insert=true) {
        if (action == nullptr) return;
        tools_toolbar_->addAction(action);
        if(command_insert_menu_&&insert&&action!=selection_action_&&action->objectName()!="drawingSelectionAction")command_insert_menu_->addAction(action);
        if (auto* button=qobject_cast<QToolButton*>(tools_toolbar_->widgetForAction(action))) {
            new LeftAlignedCommandLabel(button);
            button->setObjectName("applicationCommandButton");
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                [this, button, action](const QPoint& position) {
                    QMenu menu(this);
                    menu.setObjectName("commandGuideMenu");
                    const auto guideAction=action->property("guideAction").toString();
                    const auto url = documentation::guide_url(application_settings_,guideAction.isEmpty()?action->objectName():guideAction);
                    auto* guide = menu.addAction(application_settings_.text("menu.help.guide", "Show guide"));
                    guide->setObjectName("showCommandGuideAction");
                    guide->setEnabled(!url.isEmpty());
                    bool selected=false;
                    connect(guide, &QAction::triggered, &menu, [&selected] { selected=true; });
                    menu.exec(button->mapToGlobal(position));
                    // Opening a utility tab rebuilds this toolbar. Retire the
                    // context menu before its originating button is destroyed.
                    if(selected)QTimer::singleShot(0,this,[this,url]{open_browser(url);});
                });
            button->setProperty("zimaCommandAccent", action == sketch_action_);
            button->setProperty("zimaCommandActive",action->property("zimaCommandActive"));
            if(!import_editor&&!action->property("zimaActiveFeedbackInstalled").toBool()) {
                action->setProperty("zimaActiveFeedbackInstalled",true);
                connect(action,&QAction::triggered,this,[this,action] {
                    auto* dialog=properties_dialog_;
                    if(!dialog || !dialog->isVisible())return;
                    const auto mark=[action=QPointer<QAction>(action)](bool active) {
                        if(!action)return;
                        action->setProperty("zimaCommandActive",active);
                        for(auto* object:action->associatedObjects())
                            if(auto* button=qobject_cast<QToolButton*>(object)) {
                                button->setProperty("zimaCommandActive",active);
                                button->style()->unpolish(button);button->style()->polish(button);button->update();
                            }
                    };
                    mark(true);
                    connect(dialog,&QDialog::finished,this,[mark]{mark(false);});
                });
            }
            if (action->menu() != nullptr) {
                button->setPopupMode(QToolButton::InstantPopup);
            }
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            button->setMinimumWidth(146);
        }
    };
    if (workspace_.size() == 0) return;
    if(import_editor) {
        for(auto* action:import_editor->commands())add_command(action,false);
        tools_toolbar_->addSeparator();
        auto* status=new QLabel(tools_toolbar_);
        status->setWordWrap(true);status->setMaximumWidth(165);
        status->setAlignment(Qt::AlignLeft|Qt::AlignTop);
        status->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Expanding);
        tools_toolbar_->addWidget(status);import_editor->bind_status(status);
        return;
    }
    if(auto* motion=FlexibilityMotionController::find(this);motion&&motion->active()) {
        auto* reset=findChild<QAction*>("resetFlexibilityAction");
        if(!reset) {
            reset=new QAction(resource_icon("undo"),tr("Construction position"),this);reset->setObjectName("resetFlexibilityAction");
            connect(reset,&QAction::triggered,this,[this]{if(auto* motion=FlexibilityMotionController::find(this))motion->reset();});
        }
        auto* finish=findChild<QAction*>("finishFlexibilityAction");
        if(!finish) {
            finish=new QAction(resource_icon("dialog-cancel"),tr("End preview"),this);finish->setObjectName("finishFlexibilityAction");
            connect(finish,&QAction::triggered,this,[this]{
                delete FlexibilityMotionController::find(this);
                if(auto* dialog=dynamic_cast<FlexibilityDefinitionDialog*>(properties_dialog_))dialog->set_preview_active(false);
                update_application_actions();rebuild_application_toolbar();
            });
        }
        reset->setText(tr("Construction position"));finish->setText(tr("End preview"));add_command(reset,false);add_command(finish,false);return;
    }
    // Creation shortcuts stay in Insert on the document overview. Only the
    // corresponding workspace also needs the command in its right panel.
    const auto add_creation=[&](QAction* action,bool file_tool=true) {
        if(file_tool&&active_application_==ApplicationMode::Assembly&&action!=section_action_&&
           (!workspace_.active_occurrence_path().empty()||!file_overviews_.contains(workspace_.active_document_id())))return;
        if(active_application_==ApplicationMode::Modeling&&action!=section_action_&&
           !file_overviews_.contains(workspace_.active_document_id()))return;
        if(active_application_==ApplicationMode::Assembly||active_application_==ApplicationMode::Modeling) {
            if(command_insert_menu_&&action)command_insert_menu_->addAction(action);
        } else add_command(action);
    };
    const auto add_create_mechanism=[&] {
        auto* create=findChild<QAction*>("createMechanismAction");
        if(!create) {
            create=new QAction(resource_icon("new"),tr("Create mechanism"),this);
            create->setObjectName("createMechanismAction");
            connect(create,&QAction::triggered,this,[this] {
                if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                if(active_application_==ApplicationMode::Assembly)set_active_application(ApplicationMode::Mechanisms);
                if(active_application_!=ApplicationMode::Mechanisms)return;
                auto* owner=workspace_.open_assembly(workspace_.active_document_id());if(!owner)return;
                auto next=owner->session.document();assembly::PlanarMechanismDefinition definition;
                definition.name=tr("Mechanism %1").arg(next.mechanisms.size()+1).toStdString();
                definition.kinematics=assembly::MechanismKinematics::Spatial;
                const auto id=definition.id;next.mechanisms.push_back(std::move(definition));
                owner->session.commit(std::move(next));
                preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();activate_mechanism(id);
            });
        }
        create->setText(tr("Create mechanism"));
        create->setEnabled(workspace_.open_assembly(workspace_.active_document_id())&&
            !properties_dialog_&&!tree_edit_dialog_&&!section_dialog_&&active_sketch_id_.empty());
        add_creation(create,false);
    };
    auto* wire_action=findChild<QAction*>("wireFemCreateAction");
    if(!wire_action){
        wire_action=new QAction(resource_icon("fem"),tr("Create member FEM"),this);
        wire_action->setObjectName("wireFemCreateAction");
        connect(wire_action,&QAction::triggered,this,[this]{WireFemWorkspace::start(*this);});
    }
    wire_action->setEnabled(false);
    wire_action->setText(tr("Create member FEM"));
    wire_action->setToolTip(tr("Truss or frame from sketches…"));
    const auto add_wire=[&]{
        wire_action->setEnabled(!properties_dialog_&&active_sketch_id_.empty()&&
            workspace_.active_document_id()==workspace_.displayed_document_id());
        add_creation(wire_action);
    };
    const auto add_create_fem=[&] {
        if(!create_fem_action_) {
            create_fem_action_=new QAction(resource_icon("fem"),tr("Create solid FEM"),this);
            create_fem_action_->setObjectName("createFemAction");
            connect(create_fem_action_,&QAction::triggered,this,[this]{show_fem_body_properties();});
        }
        create_fem_action_->setText(tr("Create solid FEM"));
        create_fem_action_->setEnabled(!properties_dialog_&&active_sketch_id_.empty());add_creation(create_fem_action_);add_wire();
    };
    const auto add_create_render=[&] {
        if(!create_render_action_) {
            create_render_action_=new QAction(resource_icon("render"),tr("Create Render"),this);
            create_render_action_->setObjectName("createRenderAction");
            connect(create_render_action_,&QAction::triggered,this,[this]{show_render_body_properties();});
        }
        create_render_action_->setText(tr("Create Render"));
        create_render_action_->setEnabled(!properties_dialog_&&active_sketch_id_.empty());add_creation(create_render_action_);
    };
    const auto add_create_cam=[&] {
        if(!create_cam_action_) {
            create_cam_action_=new QAction(resource_icon("cam"),tr("Create CAM"),this);
            create_cam_action_->setObjectName("createCamAction");
            connect(create_cam_action_,&QAction::triggered,this,[this]{show_cam_body_properties();});
        }
        create_cam_action_->setText(tr("Create CAM"));
        create_cam_action_->setEnabled(!properties_dialog_&&active_sketch_id_.empty());
        add_creation(create_cam_action_);
    };
    // Empty modes expose creation without synthesizing a study, render or setup.
    const bool empty_cam=active_application_==ApplicationMode::Cam&&!active_cam_body();
    const bool empty_fem=active_application_==ApplicationMode::Fem&&!active_fem_body();
    const bool empty_render=active_application_==ApplicationMode::Render&&!active_render_body();
    const bool cfd=active_application_==ApplicationMode::Cfd && active_sketch_id_.empty();
    const bool other_analysis=(active_fem_body()||active_render_body()||active_cam_body()||
        empty_fem||empty_render||empty_cam||active_application_==ApplicationMode::Simulations)&&active_sketch_id_.empty();
    // CFD can share the active material Body. Temporarily hide CAD actions
    // (including their shortcuts) without losing their individual enabled
    // states or rebuilding the scene on return to Modeling.
    if(cfd||other_analysis||tools_toolbar_->property("cfdScope").toBool()) {
        const auto set_scope=[&](QAction* action) {
            if(!action)return;
            if(cfd && action->isVisible()) {
                action->setProperty("hiddenForCfd",true);
                action->setVisible(false);
            } else if(!cfd && action->property("hiddenForCfd").toBool()) {
                action->setProperty("hiddenForCfd",QVariant{});
                action->setVisible(true);
            }
            if(other_analysis)action->setEnabled(false);
        };
        tools_toolbar_->setProperty("cfdScope",cfd);
        for(auto* action:{sketch_action_,extrusion_action_,revolution_action_,construction_point_action_,construction_axis_action_,construction_plane_action_,
            curve_3d_action_,sweep2d_action_,sweep_3d_action_,helical_curve_action_,helical_sweep_action_,loft_action_,fillet_action_,chamfer_action_,shell_action_,infill_action_,
            thread_action_,holes_action_,shaft_thread_action_,drill_point_action_,mirror_action_,pattern_action_,body_copy_action_,body_scale_action_,symbol_action_,create_body_action_,create_fem_action_,create_render_action_,create_cam_action_,body_boolean_action_})set_scope(action);
        for(const auto* name:{"featurePrototypeAction","surfaceFeatureAction","insertStockAction","insertPartBlockAction","modelTwistAction","straightenAction","restoreShapeAction","generalSurfaceAction", "boundarySurfaceAction","surfaceSewingAction","surfaceIntersectionAction","sheetFromBodyAction","sheetFromSurfaceAction","panelBlankAction","sheetHemAction","flatAction","bendAction","lineBendAction","sheetProfileAction"})
            if(auto* action=findChild<QAction*>(name))set_scope(action);
        for(int i=0;i<6;++i)if(auto* action=findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i)))set_scope(action);
    }
    if(cfd||other_analysis) {
        if(active_application_==ApplicationMode::Simulations) {
            add_command(selection_action_);
            if(workspace_.open_assembly(workspace_.active_document_id())) {
                auto* explosion=findChild<QAction*>("createExplosionAction");
                explosion->setText(tr("Create exploded view"));
                explosion->setEnabled(!properties_dialog_&&workspace_.active_document_id()==workspace_.displayed_document_id());
                add_command(explosion);
                add_command(application_actions_[static_cast<std::size_t>(ApplicationMode::Mechanisms)]);
            }
            for(auto mode:{ApplicationMode::Fem,ApplicationMode::Cfd})
                add_command(application_actions_[static_cast<std::size_t>(mode)]);
            add_group_separator();
            auto* analysis=findChild<QAction*>("combinedPressureAction");
            analysis->setText(tr("Combined pressure loads"));analysis->setEnabled(!properties_dialog_);
            add_command(analysis);
            return;
        }
        if(cfd) {
            add_command(selection_action_);
            add_command(findChild<QAction*>("airfoilFlowAction"));
            add_command(findChild<QAction*>("externalFlowAction"));
            if(workspace_.open_assembly(workspace_.active_document_id())){
                auto* pipes=findChild<QAction*>("pipeNetworkAction");
                pipes->setText(tr("Pipe network (1D)"));add_command(pipes);
            }
            return;
        }
        if(WireFemWorkspace::active(*this)){
            add_command(selection_action_);
            WireFemWorkspace::toolbar(*this,[&](QAction* action){add_command(action);});
            return;
        }
        if(empty_fem||empty_render||empty_cam) {
            add_command(selection_action_);
            if(empty_cam){
                add_create_cam();
                auto* brake=findChild<QAction*>("createBrakeAction");
                if(!brake){
                    brake=new QAction(resource_icon("press-brake"),QString(),this);
                    brake->setObjectName("createBrakeAction");
                    connect(brake,&QAction::triggered,this,[this]{show_press_brake();});
                }
                brake->setText(tr("Create press brake study"));
                brake->setEnabled(!properties_dialog_&&!tree_edit_dialog_&&!section_dialog_&&
                    workspace_.active_document_id()==workspace_.displayed_document_id()&&
                    workspace_.open_part(workspace_.active_document_id()));
                add_command(brake);
                auto* print=findChild<QAction*>("createPrintAction");
                if(!print){
                    print=new QAction(resource_icon("infill"),QString(),this);
                    print->setObjectName("createPrintAction");
                    connect(print,&QAction::triggered,this,[this]{
                        const auto owner=workspace_.active_document_id();
                        const auto* part=workspace_.open_part(owner);
                        if(!part||owner!=workspace_.displayed_document_id()||properties_dialog_||
                            tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
                        auto current=[this,owner,identity=part->runtime_identity,
                                generation=part->session.data_generation(),revision=part->session.revision()]{
                            const auto* source=workspace_.open_part(owner);
                            return source&&owner==workspace_.active_document_id()&&owner==workspace_.displayed_document_id()&&
                                source->runtime_identity==identity&&source->session.revision()==revision&&
                                source->session.data_generation()==generation;
                        };
                        auto* dialog=create_print_dialog(this,part->session,std::move(current));
                        const auto enabled=tabs_->isEnabled();
                        tabs_->setEnabled(false);
                        properties_dialog_=dialog;
                        rebuild_application_toolbar();
                        connect(dialog,&QDialog::finished,this,[this,enabled]{
                            tabs_->setEnabled(enabled);
                            properties_dialog_=nullptr;
                            rebuild_application_toolbar();
                        });
                        dialog->show();
                    });
                }
                print->setText(tr("3D printing"));
                print->setEnabled(brake->isEnabled());
                add_command(print);
            }
            else if(empty_fem)add_create_fem();
            else add_create_render();
            return;
        }
        if(active_cam_body()) {
            if(!properties_dialog_)viewer_->set_candidate_filter([](const auto&){return false;});
            add_command(selection_action_);
            auto* setup=new QAction(resource_icon("properties"),tr("CAM setup properties"),tools_toolbar_);setup->setObjectName("camBodyPropertiesAction");
            setup->setEnabled(!properties_dialog_&&workspace_.active_document_id()==workspace_.displayed_document_id());
            connect(setup,&QAction::triggered,this,[this]{const auto* part=workspace_.open_part(workspace_.active_document_id());if(part)show_cam_body_properties(part->session.document().body_history.active_body_id());});add_command(setup);
            auto* calculate=new QAction(resource_icon("regenerate"),tr("Calculate CAM"),tools_toolbar_);calculate->setObjectName("camCalculateAction");calculate->setEnabled(setup->isEnabled());
            connect(calculate,&QAction::triggered,this,&AssemblyWorkspaceWindow::calculate_cam_body);add_command(calculate);
            auto* program=new QAction(resource_icon("properties"),tr("Generic NC program"),tools_toolbar_);program->setObjectName("camNcAction");program->setEnabled(setup->isEnabled());
            connect(program,&QAction::triggered,this,&AssemblyWorkspaceWindow::show_cam_nc);add_command(program);
            return;
        }
        if(active_render_body()) {
            if(!properties_dialog_)viewer_->set_candidate_filter([this](const auto& c){return active_render_object(c.owner_id)!=nullptr;});
            add_command(selection_action_);
            for(const auto kind:{document::RenderObjectKind::Camera,document::RenderObjectKind::PointLight,document::RenderObjectKind::Sun,document::RenderObjectKind::SpotLight}) {
                const auto key=kind==document::RenderObjectKind::Camera?"Camera":kind==document::RenderObjectKind::Sun?"Sun":kind==document::RenderObjectKind::SpotLight?"SpotLight":"PointLight";
                auto* action=new QAction(resource_icon(kind==document::RenderObjectKind::Camera?"view-perspective":"point"),
                    kind==document::RenderObjectKind::Camera?tr("Camera"):kind==document::RenderObjectKind::Sun?tr("Sun"):kind==document::RenderObjectKind::SpotLight?tr("Spotlight"):tr("Light"),tools_toolbar_);
                action->setObjectName(QString("render%1Action").arg(key));action->setEnabled(!properties_dialog_);
                connect(action,&QAction::triggered,this,[this,kind]{show_render_object_properties(kind);});add_command(action);
            }
            auto* settings=new QAction(resource_icon("properties"),tr("Render Body properties"),tools_toolbar_);settings->setObjectName("renderBodyPropertiesAction");
            if(workspace_.open_assembly(workspace_.active_document_id()))settings->setText(tr("Render properties"));
            settings->setEnabled(!properties_dialog_);connect(settings,&QAction::triggered,this,[this]{show_render_body_properties(active_render_id());});add_command(settings);
            add_group_separator();
            auto* render=new QAction(resource_icon("template-image"),tr("Render image"),tools_toolbar_);render->setObjectName("renderImageAction");render->setEnabled(!properties_dialog_);
            connect(render,&QAction::triggered,this,[this]{start_render();});add_command(render);
            auto* result=new QAction(resource_icon("template-image"),tr("Render gallery"),tools_toolbar_);result->setObjectName("renderShowResultAction");
            result->setEnabled(!properties_dialog_&&render_gallery_available());connect(result,&QAction::triggered,this,[this]{show_render_result();});add_command(result);
            return;
        }
        if(!properties_dialog_)viewer_->set_candidate_filter([this](const auto& c){return active_fem_condition(c.owner_id)!=nullptr;});
        add_wire();
        add_command(selection_action_);
        auto* edit=new QAction(resource_icon("properties"),tr("FEM Body properties"),tools_toolbar_);edit->setObjectName("femBodyPropertiesAction");
        if(workspace_.open_assembly(workspace_.active_document_id()))edit->setText(tr("Assembly FEM properties"));
        edit->setEnabled(!properties_dialog_);connect(edit,&QAction::triggered,this,[this]{
            show_fem_body_properties(active_fem_id());});add_command(edit);
        for(auto kind:{document::FemConditionKind::Constraint,document::FemConditionKind::Force,document::FemConditionKind::Moment,document::FemConditionKind::Pressure,document::FemConditionKind::HeatSource,document::FemConditionKind::MeasurementPoint,document::FemConditionKind::MeasurementDistance}) {
            if(!document::fem_measurement(kind)&&!document::fem_condition_applies_to_analysis(kind,
                    fem_analysis_kind(),fem_expansion_analysis()))continue;
            const auto name=fem_condition_name(kind);
            const auto key=kind==document::FemConditionKind::Moment?"Moment":kind==document::FemConditionKind::MeasurementDistance?"MeasurementDistance":kind==document::FemConditionKind::MeasurementPoint?"MeasurementPoint":kind==document::FemConditionKind::HeatSource?"HeatSource":kind==document::FemConditionKind::Force?"Force":kind==document::FemConditionKind::Pressure?"Pressure":"Constraint";
            const auto icon=fem_condition_icon(kind);
            auto* action=new QAction(resource_icon(icon),name,tools_toolbar_);action->setObjectName(QString("fem%1Action").arg(key));
            action->setEnabled(!properties_dialog_);connect(action,&QAction::triggered,this,[this,kind]{show_fem_condition_properties(kind);});add_command(action);
        }
        add_group_separator();
        for(auto* action:fem_mesh_menu_->actions())add_command(action,false);
        if(fem_solution_menu_) {
            add_group_separator();
            for(auto* action:fem_solution_menu_->actions())add_command(action,false);
        }
        if(fem_results_menu_) {
            add_group_separator();
            for(auto* action:fem_results_menu_->actions()) {
                if(action->isSeparator())add_group_separator();
                else add_command(action,false);
            }
        }
        return;
    }
    if (drawing) {
        if (auto* drawing_toolbar =
                drawing_workspace_->findChild<QToolBar*>("drawingToolbar")) {
            for (auto* action : drawing_toolbar->actions()) {
                if (action->isSeparator()) tools_toolbar_->addSeparator();
                else {
                    if (action->objectName() == "drawingSelectionAction") {
                        action->setIcon(resource_icon("select"));
                    } else if (action->objectName() == "insertDrawingViewAction") {
                        action->setIcon(resource_icon("drawing"));
                    } else if (action->objectName() == "drawingDimensionAction") {
                        action->setIcon(resource_icon("drawing-dimension"));
                    }
                    const bool quick_export=action->objectName()=="drawingQuickExportPdfAction"||action->objectName()=="drawingQuickExportDxfAction";
                    add_command(action,!quick_export);
                }
            }
        }
        return;
    }

    const bool editing_nested_document =
        workspace_.open_assembly(workspace_.displayed_document_id()) != nullptr &&
        workspace_.active_document_id() != workspace_.displayed_document_id();
    if (editing_nested_document && active_sketch_id_.empty()) {
        auto* return_action = new QAction(
            resource_icon("assembly"), tr("Zpět do sestavy"), tools_toolbar_);
        return_action->setObjectName("returnToAssemblyAction");
        return_action->setEnabled(!properties_dialog_&&active_sketch_id_.empty());
        connect(return_action, &QAction::triggered, this, [this] {
            deactivate_active_occurrence_for_test();
        });
        add_command(return_action,false);
        tools_toolbar_->addSeparator();
    }

    if (!active_sketch_id_.empty()) {
        if(symbol_document_sketch()) {
            family_table_action_->setEnabled(!properties_dialog_);
            add_command(family_table_action_,false);
        }
        if(const auto* sketch=template_sketch();sketch&&sketch->drawing_template->kind=="title_block") {
            if(!template_region_action_) {
                template_region_action_=new QAction(resource_icon("bom-region"),tr("Oblast kusovníku"),this);
                template_region_action_->setObjectName("templateRepeatRegionAction");
                connect(template_region_action_,&QAction::triggered,this,[this]{start_template_region();});
            }
            add_command(template_region_action_);add_group_separator();
        }
        if(!template_image_action_) {
            template_image_action_=new QAction(resource_icon("template-image"),tr("Obrázek"),this);
            template_image_action_->setObjectName("templateImageAction");
            connect(template_image_action_,&QAction::triggered,this,[this]{start_template_image();});
        }
        if(!tools_toolbar_->actions().back()->isSeparator())add_group_separator();
        add_command(sketch_normal_view_action_,false);
        add_command(sketch_flip_view_action_,false);
        add_command(sketch_rotate_view_action_,false);
        add_command(selection_action_);
        add_command(sketch_external_reference_action_);
        add_command(sketch_external_profile_action_);
        add_command(sketch_intersection_reference_action_);
        add_command(sketch_intersection_profile_action_);
        tools_toolbar_->addSeparator();
        for (auto* action : {sketch_point_action_, sketch_construction_action_,
                             sketch_segment_action_, sketch_common_tangent_action_,
                             sketch_polyline_action_,
                             sketch_rectangle_action_, sketch_slot_action_, sketch_polygon_action_,
                             sketch_circle_action_, sketch_arc_action_, sketch_three_point_arc_action_,
                             sketch_ellipse_action_, sketch_elliptical_arc_action_,
                             sketch_bspline_action_,
                             sketch_interpolating_spline_action_,sketch_equation_action_}) {
            add_command(action);
            if(action==sketch_polygon_action_)add_group_separator();
        }
        add_group_separator();
        add_command(sketch_trim_action_);
        add_command(sketch_curve_fillet_action_);
        add_command(sketch_mirror_action_);
        add_command(sketch_offset_action_);
        add_group_separator();
        add_command(sketch_constraints_action_);
        add_group_separator();
        add_command(sketch_universal_dimension_action_);
        add_group_separator();
        auto* dxf=findChild<QAction*>("sketchDxfAction");
        if(!dxf) {
            dxf=new QAction(resource_icon("export-dxf"),tr("DXF"),this);
            dxf->setObjectName("sketchDxfAction");
            connect(dxf,&QAction::triggered,this,[this]{import_sketch_dxf_block();});
        }
        dxf->setEnabled(!properties_dialog_);
        add_command(dxf);
        add_command(sketch_text_action_);
        add_command(symbol_action_);
        add_command(template_image_action_);
        add_group_separator();
        auto* check = findChild<QAction*>("sketchCheckAction");
        if (!check) {
            check = new QAction(resource_icon("properties"), QString{}, this);
            check->setObjectName("sketchCheckAction");
            connect(check, &QAction::triggered, this, [this] { show_sketch_check(); });
        }
        check->setText(tr("Sketch check"));
        check->setEnabled(!properties_dialog_);
        add_command(check);
        add_group_separator();
        return;
    }

    const auto add_symbol_group = [&] {
        if (tools_toolbar_->actions().empty() || !tools_toolbar_->actions().back()->isSeparator())
            add_group_separator();
        add_command(symbol_action_);
    };
    if (active_application_ == ApplicationMode::Modeling) {
        const auto* modeling_part=workspace_.open_part(workspace_.active_document_id());
        const bool active_body=modeling_part&&!modeling_part->session.document().body_history.active_body_id().empty();
        mirror_action_->setEnabled(!properties_dialog_);
        pattern_action_->setEnabled(!properties_dialog_);
        body_copy_action_->setEnabled(false);
        body_scale_action_->setEnabled(modeling_part&&!properties_dialog_&&!active_body);
        if (modeling_part) {
            if (!create_body_action_) {
                create_body_action_ = new QAction(resource_icon("result-body"), tr("Vytvořit těleso"), this);
                create_body_action_->setObjectName("createBodyAction");
                connect(create_body_action_, &QAction::triggered, this, [this] { show_body_properties(); });
                body_boolean_action_ = new QAction(resource_icon("result-body"), tr("Boolean"), this);
                body_boolean_action_->setObjectName("bodyBooleanAction");
                connect(body_boolean_action_, &QAction::triggered, this, [this] { show_body_boolean_properties(); });
            }
            const auto& graph = modeling_part->session.document().body_history;
            create_body_action_->setEnabled(!properties_dialog_ && graph.active_body_id().empty());
            if(active_body)for(auto* action:{create_fem_action_,create_cam_action_,create_render_action_})
                if(action)action->setEnabled(false);
            auto* boolean = body_boolean_action_;
            boolean->setEnabled(!properties_dialog_ && graph.active_body_id().empty() &&
                graph.boolean_inputs_before(graph.insertion_cursor()).size() >= 2);
            boolean->setToolTip(tr("Součet, rozdíl nebo průnik dvou dostupných výsledků těles před místem vložení."));
            if (!active_body) {
                add_command(selection_action_);
                if(workspace_.active_document_id()==workspace_.displayed_document_id()){
                    add_creation(section_action_);
                    add_create_fem();
                    add_create_render();
                    add_create_cam();
                }
                // A hidden feature shortcut must not implicitly reactivate a
                // Body when the user has explicitly returned to the Body list.
                if(!graph.bodies().empty()&&active_sketch_id_.empty()){
                    for(auto* action:{sketch_action_,extrusion_action_,revolution_action_,construction_point_action_,
                        construction_axis_action_,construction_plane_action_,curve_3d_action_,sweep2d_action_,
                        sweep_3d_action_,helical_curve_action_,helical_sweep_action_,loft_action_,fillet_action_,
                        chamfer_action_,shell_action_,infill_action_,thread_action_,holes_action_,shaft_thread_action_,drill_point_action_})
                        if(action)action->setEnabled(false);
                    if(auto* action=findChild<QAction*>("featurePrototypeAction"))action->setEnabled(false);
                    for(int i=0;i<6;++i)if(auto* action=findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i)))
                        action->setEnabled(false);
                }
                add_group_separator();
                add_command(create_body_action_);
                body_copy_action_->setEnabled(!properties_dialog_&&!graph.available_before(graph.insertion_cursor()).empty());
                add_command(body_copy_action_);
                add_command(mirror_action_);
                add_command(pattern_action_);
                add_command(body_scale_action_);
                add_command(boolean);
                return;
            }
        }
        if(!modeling_part){add_command(mirror_action_);add_command(pattern_action_);}
        add_command(selection_action_);
        if(command_insert_menu_)
            if(auto* feature=findChild<QAction*>("featurePrototypeAction"))command_insert_menu_->addAction(feature);
        add_group_separator();
        const auto* boundary_body=modeling_part?modeling_part->session.document().body_history.find(modeling_part->session.document().body_history.active_body_id()):nullptr;
        QAction* stock=nullptr;
        QAction* block=nullptr;
        if(boundary_body) {
            stock=findChild<QAction*>("insertStockAction");
            if(!stock) {
                stock=new QAction(resource_icon("insert-component"),tr("Insert into Body…"),this);
                stock->setObjectName("insertStockAction");
                connect(stock,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::ImportedStep);});
            }
            stock->setEnabled(!boundary_body->derived_copy&&!boundary_body->link&&!boundary_body->scale&&
                !boundary_body->fem&&!boundary_body->suppressed&&!properties_dialog_&&
                !workspace_.part_read_only(workspace_.active_document_id()));
            if(command_insert_menu_)command_insert_menu_->addAction(stock);
            block=findChild<QAction*>("insertPartBlockAction");
            if(!block) {
                block=new QAction(resource_icon("part-block"),tr("Insert block…"),this);
                block->setObjectName("insertPartBlockAction");
                connect(block,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::Block);});
            }
            block->setEnabled(!boundary_body->derived_copy&&!boundary_body->suppressed&&!properties_dialog_);
            if(command_insert_menu_)command_insert_menu_->addAction(block);
        }
        auto* twist=findChild<QAction*>("modelTwistAction");
        if(!twist) {
            twist=new QAction(resource_icon("sheet-twist"),tr("Krut"),this);
            twist->setObjectName("modelTwistAction");
            connect(twist,&QAction::triggered,this,[this]{show_primitive_properties(
                zima::document::FeatureKind::Feature,{},false,zima::document::FeatureType::Modeling,false,true);});
        }
        twist->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);
        QAction* projection=nullptr;
        if(active_body) {
            projection=findChild<QAction*>("projectionAction");
            if(!projection) {
                projection=new QAction(resource_icon("projection"),QString{},this);
                projection->setObjectName("projectionAction");
                connect(projection,&QAction::triggered,this,[this] {
                    if(properties_dialog_||!active_sketch_id_.empty()||active_application_!=ApplicationMode::Modeling)return;
                    show_primitive_properties(document::FeatureKind::Feature,{},false,document::FeatureType::Projection);
                });
            }
            projection->setText(tr("Project sketch"));
            projection->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);
        }
        for(int i=0;i<6;++i) {
            if(auto* shortcut=findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i)))add_command(shortcut);
        }
        add_command(twist);
        if(projection)add_command(projection);
        auto* projection_relief=findChild<QAction*>("projectionReliefAction");
        if(!projection_relief) {
            projection_relief=new QAction(resource_icon("projection"),QString{},this);
            projection_relief->setObjectName("projectionReliefAction");
            connect(projection_relief,&QAction::triggered,this,[this] {
                show_primitive_properties(document::FeatureKind::Feature,{},false,document::FeatureType::Projection,false,false,false,true);
            });
        }
        projection_relief->setText(tr("Project relief"));
        projection_relief->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);
        add_command(projection_relief);
        for(bool relief:{false,true}) {
            const auto name=relief?"wrapReliefAction":"wrapSketchAction";
            auto* action=findChild<QAction*>(name);
            if(!action) {
                action=new QAction(resource_icon("wrap"),QString{},this);action->setObjectName(name);
                connect(action,&QAction::triggered,this,[this,relief] {
                    show_primitive_properties(document::FeatureKind::Feature,{},false,document::FeatureType::Wrapping,false,false,relief);
                });
            }
            action->setText(relief?tr("Wrap relief"):tr("Wrap sketch"));
            action->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);
            add_command(action);
        }
        auto* surface=findChild<QAction*>("surfaceFeatureAction");
        if(!surface) {
            surface=new QAction(resource_icon("boundary-surface"),QString{},this);
            surface->setObjectName("surfaceFeatureAction");
            connect(surface,&QAction::triggered,this,[this] {
                show_primitive_properties(document::FeatureKind::Feature,{},false,
                    document::FeatureType::Modeling,false,false,false,false,true);
            });
        }
        surface->setText(tr("Plocha"));
        surface->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);
        add_command(surface);
        add_group_separator();
        add_command(sweep2d_action_);
        add_command(curve_3d_action_);
        add_command(sweep_3d_action_);
        add_command(helical_curve_action_);
        add_command(helical_sweep_action_);
        add_command(loft_action_);
        for(bool restore:{false,true}) {
            const auto name=restore?"restoreShapeAction":"straightenAction";
            auto* action=findChild<QAction*>(name);
            if(!action) {
                action=new QAction(resource_icon(restore?"restore-shape":"straighten"),restore?tr("Restore shape"):tr("Straighten"),this);
                action->setObjectName(name);connect(action,&QAction::triggered,this,[this,restore]{show_solid_state_properties(restore);});
            }
            action->setEnabled(modeling_part&&boundary_body&&!boundary_body->derived_copy&&!properties_dialog_&&
                !workspace::solid_state_sources(modeling_part->session.document(),restore).empty());
            add_command(action);
        }
        add_group_separator();
        add_command(fillet_action_);
        add_command(chamfer_action_);
        add_command(shell_action_);
        add_command(infill_action_);
        add_group_separator();
        add_command(thread_action_);
        add_command(holes_action_);
        add_command(shaft_thread_action_);
        add_command(drill_point_action_);
        if (active_body) {
            add_group_separator();
            add_command(mirror_action_);
            add_command(pattern_action_);
        }
        add_command(stock,false);
        add_symbol_group();
        add_command(block,false);
        return;
    }
    if (active_application_ == ApplicationMode::Mech) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* body=part?part->session.document().body_history.find(part->session.document().body_history.active_body_id()):nullptr;
        add_command(selection_action_);add_group_separator();
        auto* centre=findChild<QAction*>("mechCentreHoleAction");
        if(!centre) {
            centre=new QAction(resource_icon("centre-hole"),tr("Centre hole"),this);
            centre->setObjectName("mechCentreHoleAction");
            centre->setToolTip(tr("Centre hole · select the shaft axis and end face"));
            connect(centre,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::Thread);});
        }
        centre->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);
        add_command(centre);
        auto* keyway=findChild<QAction*>("mechKeywayAction");
        if(!keyway){keyway=new QAction(resource_icon("keyway"),tr("Drážka pro pero"),this);
            keyway->setObjectName("mechKeywayAction");connect(keyway,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::MechKeyway);});}
        keyway->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(keyway);
        auto* groove=findChild<QAction*>("mechGrooveAction");
        if(!groove){groove=new QAction(resource_icon("groove"),tr("Groove"),this);
            groove->setObjectName("mechGrooveAction");connect(groove,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::MechGroove);});}
        groove->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(groove);
        auto* straight=findChild<QAction*>("mechStraightReliefAction");
        if(!straight){
            straight=new QAction(resource_icon("groove"),tr("Straight undercut E"),this);
            straight->setObjectName("mechStraightReliefAction");
            connect(straight,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGroove,{},false,{},false,false,false,false,
                    false,false,false,false,false,false,false,false,{},document::SplineFamily::Straight,true);
            });
        }
        straight->setText(tr("Straight undercut E"));
        straight->setEnabled(groove->isEnabled());add_command(straight);
        const auto add_spline=[&](const char* name,const QString& label,document::SplineFamily family){
            auto* action=findChild<QAction*>(name);
            if(!action) {
                action=new QAction(resource_icon("mech-spline"),label,this);
                action->setObjectName(name);
                connect(action,&QAction::triggered,this,[this,family]{
                    show_primitive_properties(document::FeatureKind::MechSpline,{},false,{},false,false,false,false,
                        false,false,false,false,false,false,false,false,{},family);
                });
            }
            action->setText(label);
            action->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);
            add_command(action);
        };
        add_spline("mechSplineAction",tr("Straight-sided spline"),document::SplineFamily::Straight);
        add_spline("mechFineSplineAction",tr("Fine spline"),document::SplineFamily::Fine);
        add_spline("mechInvoluteSplineAction",tr("Involute spline"),document::SplineFamily::Involute);
        auto* pulley=findChild<QAction*>("mechVPulleyAction");
        if(!pulley){pulley=new QAction(resource_icon("v-pulley"),tr("V-belt pulley"),this);
            pulley->setObjectName("mechVPulleyAction");connect(pulley,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::MechVPulley);});}
        pulley->setText(tr("V-belt pulley"));
        pulley->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(pulley);
        auto* gear=findChild<QAction*>("mechGearAction");
        if(!gear){gear=new QAction(resource_icon("mech"),tr("Cylindrical gear"),this);
            gear->setObjectName("mechGearAction");connect(gear,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::MechGear);});}
        gear->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(gear);
        auto* herringbone=findChild<QAction*>("mechHerringboneGearAction");
        if(!herringbone){herringbone=new QAction(resource_icon("mech"),tr("Herringbone gear"),this);
            herringbone->setObjectName("mechHerringboneGearAction");connect(herringbone,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGear,{},false,{},false,false,false,false,false,false,false,false,false,true);});}
        herringbone->setText(tr("Herringbone gear"));
        herringbone->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(herringbone);
        auto* internal_gear=findChild<QAction*>("mechInternalGearAction");
        if(!internal_gear){internal_gear=new QAction(resource_icon("mech"),tr("Internal cylindrical gear"),this);
            internal_gear->setObjectName("mechInternalGearAction");connect(internal_gear,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGear,{},false,{},false,false,false,false,false,true);});}
        internal_gear->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(internal_gear);
        auto* internal_helical=findChild<QAction*>("mechInternalHelicalGearAction");
        if(!internal_helical){internal_helical=new QAction(resource_icon("mech"),tr("Internal helical gear"),this);
            internal_helical->setObjectName("mechInternalHelicalGearAction");connect(internal_helical,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGear,{},false,{},false,false,false,false,false,false,false,false,false,false,true);});}
        internal_helical->setText(tr("Internal helical gear"));
        internal_helical->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(internal_helical);
        auto* rack=findChild<QAction*>("mechRackGearAction");
        if(!rack){rack=new QAction(resource_icon("mech"),tr("Straight gear rack"),this);
            rack->setObjectName("mechRackGearAction");connect(rack,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGear,{},false,{},false,false,false,false,false,false,false,false,false,false,false,true);});}
        rack->setText(tr("Straight gear rack"));
        rack->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(rack);
        auto* bevel_gear=findChild<QAction*>("mechBevelGearAction");
        if(!bevel_gear){bevel_gear=new QAction(resource_icon("mech"),tr("Straight bevel gear"),this);
            bevel_gear->setObjectName("mechBevelGearAction");connect(bevel_gear,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGear,{},false,{},false,false,false,false,false,false,true);});}
        bevel_gear->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(bevel_gear);
        for(const auto kind:{document::gear_geometry::Kind::SpiralBevel,document::gear_geometry::Kind::Hypoid,
                             document::gear_geometry::Kind::Sprocket}) {
            const bool sprocket=kind==document::gear_geometry::Kind::Sprocket;
            const bool bevel=kind==document::gear_geometry::Kind::SpiralBevel;
            const char* name=sprocket?"mechSprocketAction":bevel?"mechSpiralBevelGearAction":"mechHypoidGearAction";
            const auto title=sprocket?tr("Roller chain sprocket"):bevel?tr("Spiral bevel gear"):tr("Hypoid gear");
            auto* action=findChild<QAction*>(name);
            if(!action){action=new QAction(resource_icon("mech"),title,this);action->setObjectName(name);
                connect(action,&QAction::triggered,this,[this,kind]{show_primitive_properties(document::FeatureKind::MechGear,
                    {},false,{},false,false,false,false,false,false,false,false,false,false,false,false,kind);});}
            action->setText(title);action->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(action);
        }
        auto* worm=findChild<QAction*>("mechWormAction");
        if(!worm){worm=new QAction(resource_icon("mech"),tr("Cylindrical worm"),this);
            worm->setObjectName("mechWormAction");connect(worm,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGear,{},false,{},false,false,false,false,false,false,false,true);});}
        worm->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(worm);
        auto* wheel=findChild<QAction*>("mechWormWheelAction");
        if(!wheel){wheel=new QAction(resource_icon("mech"),tr("Worm wheel"),this);
            wheel->setObjectName("mechWormWheelAction");connect(wheel,&QAction::triggered,this,[this]{
                show_primitive_properties(document::FeatureKind::MechGear,{},false,{},false,false,false,false,false,false,false,false,true);});}
        wheel->setEnabled(body&&!body->derived_copy&&!body->suppressed&&!properties_dialog_);add_command(wheel);
        add_group_separator();add_command(mirror_action_);add_command(pattern_action_);add_symbol_group();return;
    }
    if (active_application_ == ApplicationMode::Surface) {
        const auto* modeling_part=workspace_.open_part(
            workspace_.active_document_id());
        const auto* boundary_body=modeling_part?
            modeling_part->session.document().body_history.find(
                modeling_part->session.document().body_history.active_body_id()):nullptr;
        add_command(selection_action_);
        add_group_separator();
        auto* general=findChild<QAction*>("generalSurfaceAction");
        if(!general){general=new QAction(resource_icon("boundary-surface"),tr("Obecná plocha"),this);
            general->setObjectName("generalSurfaceAction");connect(general,&QAction::triggered,this,[this]{show_sweep_properties(zima::document::FeatureKind::GeneralSurface,{});});}
        general->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);add_command(general);
        auto* boundary=findChild<QAction*>("boundarySurfaceAction");
        if(!boundary){boundary=new QAction(resource_icon("boundary-surface"),tr("Zaplnit plochu"),this);
            boundary->setObjectName("boundarySurfaceAction");connect(boundary,&QAction::triggered,this,[this]{show_boundary_surface_properties();});}
        boundary->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);add_command(boundary);
        auto* sewing=findChild<QAction*>("surfaceSewingAction");
        if(!sewing){sewing=new QAction(resource_icon("surface-sewing"),tr("Sešít plochy"),this);
            sewing->setObjectName("surfaceSewingAction");connect(sewing,&QAction::triggered,this,[this]{show_surface_sewing_properties();});}
        sewing->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);add_command(sewing);
        auto* intersection=findChild<QAction*>("surfaceIntersectionAction");
        if(!intersection){intersection=new QAction(resource_icon("sketch-3d"),tr("Průsečík ploch"),this);
            intersection->setObjectName("surfaceIntersectionAction");connect(intersection,&QAction::triggered,this,[this]{show_surface_intersection_properties();});}
        intersection->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);add_command(intersection);
        auto* trim=findChild<QAction*>("surfaceTrimAction");
        if(!trim){trim=new QAction(resource_icon("boundary-surface"),tr("Oříznout plochu"),this);
            trim->setObjectName("surfaceTrimAction");connect(trim,&QAction::triggered,this,[this]{show_surface_trim_properties();});}
        trim->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);add_command(trim);
        auto* skin=findChild<QAction*>("surfaceFromSolidAction");
        if(!skin){skin=new QAction(resource_icon("surface-from-solid"),tr("Plochy z tělesa"),this);
            skin->setObjectName("surfaceFromSolidAction");connect(skin,&QAction::triggered,this,[this]{start_shell(true);});}
        const auto* skin_input=modeling_part?zima::workspace::calculated_operation_input(modeling_part->session,{}):nullptr;
        bool skin_source=skin_input&&skin_input->has_solid();
        if(modeling_part&&!skin_source)for(const auto& body:modeling_part->session.document().body_history.bodies())try {
            if(zima::workspace::shell_source_input(*modeling_part,{},body.scope.id)){skin_source=true;break;}
        }catch(const std::exception&){}
        skin->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_&&skin_source);
        add_command(skin);
        auto* thicken=findChild<QAction*>("surfaceThickenAction");
        if(!thicken){thicken=new QAction(resource_icon("surface-thicken"),tr("Zesílit plochu"),this);
            thicken->setObjectName("surfaceThickenAction");connect(thicken,&QAction::triggered,this,[this]{show_surface_thicken_properties();});}
        thicken->setEnabled(boundary_body&&!boundary_body->derived_copy&&!properties_dialog_);add_command(thicken);
        add_group_separator();
        add_command(fillet_action_);
        add_command(chamfer_action_);
        if (boundary_body) {
            add_group_separator();
            add_command(mirror_action_);
            add_command(pattern_action_);
        }
        add_symbol_group();
        return;
    }
    if (active_application_ == ApplicationMode::Mechanisms) {
        add_command(selection_action_);
        add_create_mechanism();
        auto* prepare=findChild<QAction*>("prepareMechanismAction");
        if(!prepare) {
            prepare=new QAction(resource_icon("regenerate"),tr("Evaluate constraints"),this);
            prepare->setObjectName("prepareMechanismAction");
            connect(prepare,&QAction::triggered,this,[this]{
                if(properties_dialog_||!active_sketch_id_.empty()||active_application_!=ApplicationMode::Mechanisms)return;
                auto* action=findChild<QAction*>("prepareMechanismAction");
                const auto explicit_id=action->data().toString().toStdString();action->setData({});
                if(!explicit_id.empty())activate_mechanism(explicit_id);
                const auto mechanism=explicit_id.empty()?selected_mechanism_id():explicit_id;
                auto* motion=mechanism_controller(mechanism);
                if(!motion) {
                    const auto* owner=workspace_.open_assembly(workspace_.active_document_id());
                    const auto text=!owner||owner->session.document().mechanisms.empty()?tr("No mechanism is defined in this Assembly."):tr("Select a mechanism in the Tree, then evaluate constraints.");
                    state_->setText(text);command_guidance_->set_message(text,false);return;
                }
                {QSignalBlocker block(selection_action_);selection_action_->setChecked(true);}
                viewer_->clear_selection();motion->set_part_sources(workspace_);motion->prepare();
                if(motion->active()&&!motion->derived_joints().empty())if(auto* owner=workspace_.open_assembly(workspace_.active_document_id())) {
                    auto next=owner->session.document();auto found=std::ranges::find(next.mechanisms,mechanism,&assembly::PlanarMechanismDefinition::id);
                    const auto evaluated=motion->evaluated_definition();
                    if(found!=next.mechanisms.end()&&*found!=evaluated) {
                        *found=evaluated;delete motion;owner->session.commit(std::move(next));refresh_tabs();
                        motion=mechanism_controller(mechanism);if(motion){motion->set_part_sources(workspace_);motion->prepare();}
                    }
                }
                refresh_mechanism_motion_tree();
            });
        }
        const auto* owner=workspace_.open_assembly(workspace_.active_document_id());
        prepare->setText(tr("Evaluate constraints"));
        prepare->setEnabled(!properties_dialog_&&active_sketch_id_.empty()&&owner&&!selected_mechanism_id().empty());
        add_command(prepare);
        auto* grip=findChild<QAction*>("createManipulationPointAction");
        if(!grip) {
            grip=new QAction(resource_icon("point"),tr("Manipulation point"),this);grip->setObjectName("createManipulationPointAction");
            connect(grip,&QAction::triggered,this,[this]{
                if(selected_mechanism_id().empty())return;
                if(auto* motion=MechanismMotionController::find(this))motion->retire();
                show_construction_properties(document::ConstructionKind::Point);
            });
        }
        grip->setText(tr("Manipulation point"));grip->setToolTip(tr("Create a Point attached to one arm, then evaluate constraints to use it as a drag handle."));
        grip->setEnabled(!properties_dialog_&&owner&&!selected_mechanism_id().empty());add_command(grip);
        auto* reset=findChild<QAction*>("resetMechanismAction");
        if(!reset) {
            reset=new QAction(resource_icon("undo"),tr("Construction position"),this);reset->setObjectName("resetMechanismAction");
            connect(reset,&QAction::triggered,this,[this]{if(auto* motion=MechanismMotionController::find(this))motion->reset();});
        }
        reset->setText(tr("Construction position"));const auto* motion=MechanismMotionController::find(this);
        reset->setEnabled(motion&&motion->active()&&!properties_dialog_);add_command(reset);
        auto* trace=findChild<QAction*>("traceMechanismPointAction");
        if(!trace) {
            trace=new QAction(resource_icon("point"),tr("Trace point"),this);trace->setObjectName("traceMechanismPointAction");
            connect(trace,&QAction::triggered,this,[this]{
                auto* motion=MechanismMotionController::find(this);
                auto* row=tree_->currentItem();
                const auto point=row&&row->data(0,Qt::UserRole+3)=="assembly-construction"?
                    row->data(0,Qt::UserRole).toString().toStdString():std::string{};
                if(motion&&motion->begin_trace(point))
                    command_guidance_->set_message(tr("Move the mechanism, then save the green path as a 3D curve."),false);
                else command_guidance_->set_message(tr("Select a point attached to a moving member."),false);
            });
        }
        trace->setText(tr("Trace point"));trace->setEnabled(motion&&motion->active()&&!properties_dialog_);
        add_command(trace);
        auto* save_path=findChild<QAction*>("saveMechanismPathAction");
        if(!save_path) {
            save_path=new QAction(curve_3d_action_->icon(),tr("Save path as 3D curve"),this);save_path->setObjectName("saveMechanismPathAction");
            connect(save_path,&QAction::triggered,this,[this]{
                auto* motion=MechanismMotionController::find(this);
                auto* owner=workspace_.open_assembly(workspace_.active_document_id());
                if(!owner||!motion||!motion->current()||!motion->active()||properties_dialog_)return;
                if(motion->trace().size()<2) {
                    command_guidance_->set_message(tr("Record at least two different positions."),false);return;
                }
                motion->pause_motor();
                try {
                    auto next=owner->session.document();
                    auto curve=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
                    curve.name=tr("Motion path %1").arg(next.constructions.size()+1).toStdString();
                    curve.curve_type=document::Curve3DType::Polyline;
                    for(const auto& position:motion->trace()) {
                        auto point=document::create_owned_point(curve.id);point.origin=position;
                        curve.curve_points.push_back(std::move(point));
                    }
                    static_cast<void>(document::curve3d_route(curve));
                    next.constructions.push_back(std::move(curve));next.synchronize_history();
                    owner->session.commit(std::move(next));
                }catch(const std::exception&) {
                    command_guidance_->set_message(tr("Cannot create the motion path."),false);return;
                }
                motion->retire();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
            });
        }
        save_path->setText(tr("Save path as 3D curve"));
        save_path->setEnabled(motion&&motion->active()&&!properties_dialog_);add_command(save_path);
        auto* edit_program=findChild<QAction*>("editMotionProgram");
        if(!edit_program) {
            edit_program=new QAction(resource_icon("properties"),{},this);
            edit_program->setObjectName("editMotionProgram");
            connect(edit_program,&QAction::triggered,this,[this] {
                const auto owner_id=workspace_.active_document_id(),id=selected_mechanism_id();
                const auto* source=workspace_.open_assembly(owner_id);
                if(!source||properties_dialog_)return;
                const auto& doc=source->session.document();
                const auto it=std::ranges::find(doc.mechanisms,id,&assembly::PlanarMechanismDefinition::id);
                if(it==doc.mechanisms.end()||it->kinematics!=assembly::MechanismKinematics::Spatial)return;
                if(auto* control=MechanismMotionController::find(this))control->pause_motor();
                auto* editor=make_motion_program_dialog(this,doc,*it,
                    [this,owner_id,id,revision=source->session.revision(),prefix=workspace_.active_occurrence_path()](auto program){
                        auto* owner=workspace_.open_assembly(owner_id);
                        if(!owner||workspace_.active_document_id()!=owner_id||workspace_.active_occurrence_path()!=prefix||
                           owner->session.revision()!=revision)throw std::runtime_error("The editing context changed. Reopen mechanism properties.");
                        const auto& definitions=owner->session.document().mechanisms;
                        const auto row=std::ranges::find(definitions,id,&assembly::PlanarMechanismDefinition::id);
                        if(row==definitions.end())throw std::runtime_error("Invalid native mechanism definition");
                        if(row->program==program)return;
                        auto next=owner->session.document();
                        next.mechanisms.at(row-definitions.begin()).program=std::move(program);
                        next.validate_mechanisms();
                        if(auto* control=MechanismMotionController::find(this))control->retire();
                        owner->session.commit(std::move(next));
                        refresh_tabs();
                    });
                properties_dialog_=editor;
                connect(editor,&QDialog::finished,this,[this,editor]{
                    if(properties_dialog_==editor)properties_dialog_=nullptr;
                    refresh_mechanism_motion_tree();update_application_actions();rebuild_application_toolbar();
                });
                update_application_actions();rebuild_application_toolbar();editor->show();
            });
        }
        const auto program_id=selected_mechanism_id();
        const assembly::PlanarMechanismDefinition* programmable=nullptr;
        if(owner&&!properties_dialog_&&active_sketch_id_.empty())
            for(const auto& m:owner->session.document().mechanisms)
                if(m.id==program_id&&m.kinematics==assembly::MechanismKinematics::Spatial)programmable=&m;
        edit_program->setText(tr("Motion program"));edit_program->setEnabled(programmable!=nullptr);add_command(edit_program);
        auto* player=findChild<QAction*>("mechanismPlayerAction");
        if(!player) {
            player=new QAction(resource_icon("media-play"),{},this);player->setObjectName("mechanismPlayerAction");
            connect(player,&QAction::triggered,this,[this] {
                const auto id=selected_mechanism_id();
                const auto* source=workspace_.open_assembly(workspace_.active_document_id());
                if(!source||properties_dialog_||id.empty())return;
                const auto& definitions=source->session.document().mechanisms;
                const auto it=std::ranges::find(definitions,id,&assembly::PlanarMechanismDefinition::id);
                if(it==definitions.end())return;
                auto* control=mechanism_controller(id);if(!control)return;
                control->set_part_sources(workspace_);
                if(!control->active())control->prepare();
                if(!control->active())return;
                const bool program=it->program&&it->kinematics==assembly::MechanismKinematics::Spatial;
                const bool motor=!it->driven_joint_id.empty();
                if(!motor&&!program) {
                    command_guidance_->set_message(tr("Select a driven joint in Motor properties."),false);return;
                }
                auto suggested=source->path;
                if(suggested.empty())suggested=working_directory_/std::filesystem::u8path(source->session.document().name);
                auto* dialog=new MechanismPlayer(this,*control,motor,program,suggested,application_settings_.translations);
                properties_dialog_=dialog;
                connect(dialog,&QDialog::finished,this,[this,dialog]{
                    if(properties_dialog_==dialog)properties_dialog_=nullptr;
                    refresh_mechanism_motion_tree();update_application_actions();rebuild_application_toolbar();
                });
                update_application_actions();rebuild_application_toolbar();dialog->show();dialog->anchor(viewer_);
            });
        }
        player->setText(tr("Player"));
        player->setEnabled(!properties_dialog_&&active_sketch_id_.empty()&&owner&&!program_id.empty());
#include "../mechanism_definition_command.inc"
        add_group_separator();
        add_command(player);
        return;
    }
    if (active_application_ == ApplicationMode::Assembly) {
        // Empty FEM and Render workspaces disable shared CAD shortcuts without
        // replacing the scene. Restore only Assembly reference authoring here.
        const bool can_create=workspace_.open_assembly(workspace_.active_document_id())&&
            !properties_dialog_&&active_sketch_id_.empty();
        for(auto* action:{construction_point_action_,construction_axis_action_,construction_plane_action_,
                          sketch_action_,curve_3d_action_,symbol_action_})
            action->setEnabled(can_create);
        if(auto* feature=findChild<QAction*>("featurePrototypeAction"))feature->setEnabled(can_create);
        for(int i=0;i<4;++i)
            if(auto* shortcut=findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i)))
                shortcut->setEnabled(can_create);
        add_command(selection_action_);
        add_creation(section_action_);
        add_create_mechanism();
        add_create_fem();
        add_create_render();
        add_group_separator();
        auto* create=findChild<QAction*>("createComponentAction");
        if(!create) {
            create=new QAction(resource_icon("new"),tr("Vytvořit komponentu"),this);
            create->setObjectName("createComponentAction");
            connect(create,&QAction::triggered,this,&AssemblyWorkspaceWindow::create_component);
        }
        create->setEnabled(can_create);
        add_command(create);
        add_command(insert_action_);
        if(!weld_action_) {
            weld_action_=new QAction(resource_icon("fillet"),tr("Weld…"),this);
            weld_action_->setObjectName("assemblyWeldAction");
            connect(weld_action_,&QAction::triggered,this,[this]{show_assembly_weld_properties();});
        }
        weld_action_->setText(tr("Weld…"));
        weld_action_->setEnabled(can_create);
        add_command(weld_action_);
        auto* frame_layout=findChild<QAction*>("frameLayoutAction");
        if(!frame_layout){
            frame_layout=new QAction(resource_icon("frame-layout"),QString{},this);
            frame_layout->setObjectName("frameLayoutAction");
            connect(frame_layout,&QAction::triggered,this,[this]{show_frame_layout();});
        }
        frame_layout->setText(tr("Frame structure"));
        frame_layout->setEnabled(can_create&&section_dialog_.isNull());
        add_command(frame_layout);
        for(bool copy:{false,true}){
            const auto key=copy?"copyComponentSetAction":"insertComponentSetAction";
            auto* command=findChild<QAction*>(key);
            if(!command){
                command=new QAction(copy?resource_icon("pattern"):frame_layout->icon(),QString{},this);
                command->setObjectName(key);
                connect(command,&QAction::triggered,this,[this,copy]{show_component_set(copy);});
            }
            command->setText(copy?tr("Copy set"):tr("Insert set"));
            command->setEnabled(frame_layout->isEnabled());
            add_command(command);
        }
        auto* route=findChild<QAction*>("routeLayoutAction");
        if(!route){
            route=new QAction(curve_3d_action_->icon(),QString{},this);
            route->setObjectName("routeLayoutAction");
            connect(route,&QAction::triggered,this,[this]{show_frame_layout({},true);});
        }
        route->setText(tr("Route"));
        route->setEnabled(frame_layout->isEnabled());
        add_command(route);
        add_group_separator();
        auto* collisions=findChild<QAction*>("assemblyCollisionAction");
        if(!collisions) {
            collisions=new QAction(resource_icon("result-body"),tr("Collision detection"),this);
            collisions->setObjectName("assemblyCollisionAction");
            connect(collisions,&QAction::triggered,this,&AssemblyWorkspaceWindow::show_assembly_collisions);
        }
        collisions->setText(tr("Collision detection"));
        collisions->setEnabled(can_create&&section_dialog_.isNull());
        add_command(collisions,false);
        if(command_insert_menu_)
            if(auto* feature=findChild<QAction*>("featurePrototypeAction"))command_insert_menu_->addAction(feature);
        for(int i=0;i<4;++i)
            if(auto* shortcut=findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i)))add_command(shortcut);
        add_command(curve_3d_action_);
        for(bool wrap:{false,true}) {
            const auto name=wrap?"assemblyWrapCurveAction":"assemblyProjectCurveAction";
            auto* action=findChild<QAction*>(name);
            if(!action) {
                action=new QAction(resource_icon(wrap?"wrap":"projection"),QString{},this);action->setObjectName(name);
                connect(action,&QAction::triggered,this,[this,wrap] {
                    show_primitive_properties(document::FeatureKind::Feature,{},false,
                        wrap?document::FeatureType::Wrapping:document::FeatureType::Projection);
                });
            }
            action->setText(tr(wrap?"Wrap curve":"Project curve"));action->setEnabled(!properties_dialog_);add_command(action);
        }
        tools_toolbar_->addSeparator();
        mirror_action_->setEnabled(!properties_dialog_);add_command(mirror_action_);
        pattern_action_->setEnabled(!properties_dialog_);add_command(pattern_action_);
        add_symbol_group();
        return;
    }
    if(active_application_==ApplicationMode::SheetMetal) {
        add_command(selection_action_);
        if(workspace_.open_part(workspace_.active_document_id())) {
            auto* properties=findChild<QAction*>("sheetMetalPropertiesAction");
            if(!properties) {
                properties=new QAction(resource_icon("settings"),tr("Vlastnosti plechu…"),this);
                properties->setObjectName("sheetMetalPropertiesAction");
                connect(properties,&QAction::triggered,this,[this]{edit_file_settings(true);});
            }
            properties->setEnabled(!properties_dialog_ || properties_dialog_->objectName()=="fileSettingsDialog");
            add_command(properties,false);add_group_separator();
            auto* convert=findChild<QAction*>("sheetFromBodyAction");
            if(!convert){convert=new QAction(resource_icon("sheet-from-body"),tr("Plech z tělesa"),this);convert->setObjectName("sheetFromBodyAction");
                connect(convert,&QAction::triggered,this,[this]{show_sheet_from_body();});}
            const auto& part=workspace_.open_part(workspace_.active_document_id())->session.document();
            const auto* body=part.body_history.find(part.body_history.active_body_id());
            convert->setEnabled(!properties_dialog_&&body&&!body->derived_copy);add_command(convert);
            auto* panel=findChild<QAction*>("sheetFromSurfaceAction");
            if(!panel){
                panel=new QAction(resource_icon("surface-thicken"),tr("Sheet from Surface"),this);
                panel->setObjectName("sheetFromSurfaceAction");
                connect(panel,&QAction::triggered,this,[this]{show_surface_thicken_properties({},true);});
            }
            panel->setEnabled(!properties_dialog_&&body&&!body->derived_copy);add_command(panel);
            auto* blank=findChild<QAction*>("panelBlankAction");
            if(!blank){
                blank=new QAction(resource_icon("flat"),tr("Estimate blank"),this);
                blank->setObjectName("panelBlankAction");
                connect(blank,&QAction::triggered,this,[this]{show_surface_thicken_properties({},true,true);});
            }
            blank->setEnabled(!properties_dialog_&&body&&!body->derived_copy);add_command(blank);
            auto* hem=findChild<QAction*>("sheetHemAction");
            if(!hem){
                hem=new QAction(resource_icon("bend"),tr("Panel hem"),this);
                hem->setObjectName("sheetHemAction");
                connect(hem,&QAction::triggered,this,[this]{show_panel_hem_properties();});
            }
            hem->setEnabled(!properties_dialog_&&body&&!body->derived_copy);add_command(hem);
            auto* flat=findChild<QAction*>("flatAction");
            if(!flat) {
                flat=new QAction(resource_icon("flat"),tr("Tabule"),this);flat->setObjectName("flatAction");
                connect(flat,&QAction::triggered,this,[this]{show_sketch_properties({},false,false,true);});
            }
            flat->setEnabled(!properties_dialog_);add_command(flat);
            auto* bend=findChild<QAction*>("bendAction");
            if(!bend) {
                bend=new QAction(resource_icon("bend"),tr("Ohyb"),this);bend->setObjectName("bendAction");
                connect(bend,&QAction::triggered,this,[this]{show_sketch_properties({},false,true);});
            }
            bend->setEnabled(!properties_dialog_);add_command(bend);
            auto* line_bend=findChild<QAction*>("lineBendAction");
            if(!line_bend) {
                line_bend=new QAction(resource_icon("line-bend"),
                    tr("Ohyb podle čáry"),this);
                line_bend->setObjectName("lineBendAction");
                connect(line_bend,&QAction::triggered,this,[this] {
                    show_sketch_properties({},false,false,false,false,true);
                });
            }
            line_bend->setEnabled(!properties_dialog_);add_command(line_bend);
            auto* profile=findChild<QAction*>("sheetProfileAction");
            if(!profile) {
                profile=new QAction(resource_icon("sheet-profile"),tr("Profil"),this);
                profile->setObjectName("sheetProfileAction");
                connect(profile,&QAction::triggered,this,[this] {
                    show_sketch_properties({},false,false,false,true);
                });
            }
            profile->setEnabled(!properties_dialog_);add_command(profile);
            auto* rotation=findChild<QAction*>("sheetRevolutionAction");
            if(!rotation) {
                rotation=new QAction(resource_icon("sheet-revolve"),tr("Rotační plech"),this);rotation->setObjectName("sheetRevolutionAction");
                connect(rotation,&QAction::triggered,this,[this]{show_primitive_properties(zima::document::FeatureKind::Revolution,{},true);});
            }
            rotation->setEnabled(!properties_dialog_);add_command(rotation);
            auto* twist=findChild<QAction*>("twistedSheetAction");
            if(!twist) {
                twist=new QAction(resource_icon("sheet-twist"),tr("Kroucený plech"),this);
                twist->setObjectName("twistedSheetAction");
                connect(twist,&QAction::triggered,this,[this]{
                    show_primitive_properties(zima::document::FeatureKind::TwistedSheet,{},true);});
            }
            twist->setEnabled(!properties_dialog_);add_command(twist);
            auto* flight=findChild<QAction*>("screwFlightAction");
            if(!flight) {
                flight=new QAction(resource_icon("sheet-twist"),tr("Screw flight"),this);
                flight->setObjectName("screwFlightAction");
                connect(flight,&QAction::triggered,this,[this] {
                    const auto* source=workspace_.open_part(workspace_.active_document_id());
                    if(!source||properties_dialog_)return;
                    const auto initial=workspace::flight_inputs(source->session.document());
                    int suffix=1;
                    QString stem;
                    const auto used=[this](const QString& name) {
                        const auto file=working_directory_/std::filesystem::u8path(name.toStdString());
                        return std::filesystem::exists(file)||workspace_.document_id_for_path(file).has_value();
                    };
                    do {
                        stem=application_settings_.document_naming.normalize(QStringLiteral("Flight-%1").arg(suffix++));
                    } while(suffix<10000&&(used(stem+".prtz")||used(stem+".dxf")));
                    auto* dialog=new ScrewFlightDialog(initial,stem,this);
                    properties_dialog_=dialog;
                    auto created=std::make_shared<std::string>();
                    auto dxf=std::make_shared<QString>();
                    dialog->generate=[this,created,dxf,used](const auto& p,int output,QString input)->QString {
                        const auto stem=application_settings_.document_naming.normalize(input);
                        if(input.isEmpty()||stem.isEmpty()||stem=="."||stem==".."||stem.contains('/')||
                           stem.contains(QChar(92))||stem.contains(':'))return tr("Zadejte název souboru.");
                        const auto name=stem+(output==2?".dxf":".prtz");
                        const auto path=working_directory_/std::filesystem::u8path(name.toStdString());
                        try {
                            if(used(name))return tr("Soubor %1 již existuje nebo je otevřený.").arg(name);
                            if(output==2) {
                                const auto text=workspace::flight_dxf(p);
                                const auto file=QString::fromStdString(document::path_to_utf8(path));
                                QSaveFile target(file);
                                if(!target.open(QIODevice::WriteOnly)||target.write(text.data(),qint64(text.size()))!=qint64(text.size())||
                                   !target.commit())return tr("Cannot save the DXF cutting path.");
                                *dxf=file;return {};
                            }
                            auto prepared=workspace::prepare_new_native_document(workspace::NativeDocumentType::Part,
                                stem.toStdString(),path,native_template_settings(application_settings_),{{"Length","mm"},{"Angle","deg"}});
                            auto next=*prepared.part_definition();
                            workspace::generate_flight(next,p,output==1,tr("Screw flight").toStdString());
                            auto calc=workspace::calculate_part(kernel_,next);
                            if(calc.empty()||!calc.back().calculation_errors.empty())return tr("Invalid screw flight dimensions or cut.");
                            remember_document_camera();
                            *created=workspace::insert_native_document(workspace_,std::move(prepared));
                            workspace_.open_part(*created)->session.commit(std::move(next),std::move(calc));
                            return {};
                        } catch(const std::exception&) {
                            return tr("Invalid screw flight dimensions or cut.");
                        }
                    };
                    connect(dialog,&QDialog::finished,this,[this,dialog,created,dxf](int) {
                        if(properties_dialog_==dialog)properties_dialog_=nullptr;
                        if(!created->empty()) {
                            workspace_.activate(*created);workspace_.display_top_level(*created);
                            document_application_modes_[*created]=active_application_=ApplicationMode::SheetMetal;
                            finish_document_switch(false,true);
                        } else {
                            update_application_actions();rebuild_application_toolbar();
                            if(!dxf->isEmpty())open_dxf_tab(*dxf);
                        }
                    });
                    update_application_actions();dialog->show();
                });
            }
            flight->setText(tr("Screw flight"));
            const auto& file=workspace_.open_part(workspace_.active_document_id())->path;
            flight->setEnabled(!properties_dialog_&&body&&!body->derived_copy&&!body->suppressed&&
                workspace_.active_document_id()==workspace_.displayed_document_id()&&
                (file.empty()||QString::fromStdString(file.extension().string()).compare(".prtz",Qt::CaseInsensitive)==0));
            add_command(flight);
            auto* form=findChild<QAction*>("sheetFormAction");
            if(!form){form=new QAction(resource_icon("sheet-form"),tr("Form"),this);
                form->setObjectName("sheetFormAction");
                connect(form,&QAction::triggered,this,[this]{show_primitive_properties(zima::document::FeatureKind::SheetForm,{},true);});}
            form->setEnabled(!properties_dialog_&&body&&!body->derived_copy&&!body->suppressed);add_command(form);
            auto* transition=findChild<QAction*>("sheetTransitionAction");
            if(!transition){transition=new QAction(resource_icon("sheet-transition"),tr("Přechod plechu"),this);transition->setObjectName("sheetTransitionAction");connect(transition,&QAction::triggered,this,[this]{show_sheet_transition_properties();});}
            const bool transition_available=!properties_dialog_ && !zima::document::has_sheet_transition(
                workspace_.open_part(workspace_.active_document_id())->session.document());
            transition->setEnabled(transition_available);add_command(transition);
            auto* rectangular=findChild<QAction*>("rectangularSheetTransitionAction");
            if(!rectangular){rectangular=new QAction(resource_icon("sheet-transition-rectangular"),tr("Obdélníkový přechod plechu"),this);rectangular->setObjectName("rectangularSheetTransitionAction");connect(rectangular,&QAction::triggered,this,[this]{show_sheet_transition_properties({},true);});}
            rectangular->setEnabled(transition_available);add_command(rectangular);
            auto* tab=findChild<QAction*>("sheetTabAction");
            if(!tab) {
                tab=new QAction(resource_icon("sheet-transition-tab"),tr("Transition tab"),this);
                tab->setObjectName("sheetTabAction");
                connect(tab,&QAction::triggered,this,[this]{show_sheet_tab_properties();});
            }
            tab->setEnabled(!properties_dialog_);add_command(tab);add_group_separator();
            auto* cut=findChild<QAction*>("sheetCutAction");
            if(!cut) {
                cut=new QAction(resource_icon("sheet-cut"),tr("Řez plechem"),this);cut->setObjectName("sheetCutAction");
                connect(cut,&QAction::triggered,this,[this]{show_primitive_properties(zima::document::FeatureKind::Extrusion,{},true);});
            }
            cut->setEnabled(!properties_dialog_);add_command(cut);add_group_separator();
            for(const bool unfold:{true,false}) {
                const char* object=unfold?"unbendAction":"bendBackAction";
                auto* action=findChild<QAction*>(object);
                if(!action) {
                    action=new QAction(resource_icon(unfold?"unbend":"bend-back"),unfold?tr("Rozvinout"):tr("Ohnout zpět"),this);
                    action->setObjectName(object);connect(action,&QAction::triggered,this,[this,unfold]{show_sheet_state_properties(unfold);});
                }
                action->setEnabled(!properties_dialog_);add_command(action);
                if(!unfold)add_group_separator();
            }
            auto* dxf=findChild<QAction*>("sheetDxfAction");
            if(!dxf){dxf=new QAction(resource_icon("export-dxf"),tr("DXF"),this);dxf->setObjectName("sheetDxfAction");
                connect(dxf,&QAction::triggered,this,[this]{export_sheet_dxf();});}
            dxf->setEnabled(!properties_dialog_);add_command(dxf);
            add_group_separator();
            mirror_action_->setEnabled(!properties_dialog_);add_command(mirror_action_);
            pattern_action_->setEnabled(!properties_dialog_);add_command(pattern_action_);
            add_symbol_group();
            return;
        }
    }
    auto* placeholder = new QAction(
        active_application_ == ApplicationMode::SheetMetal
            ? tr("Příkazy plechu – připravuje se")
        : active_application_ == ApplicationMode::Surface
            ? tr("Příkazy ploch – připravuje se")
            : tr("Příkazy potrubí – připravuje se"), tools_toolbar_);
    placeholder->setEnabled(false);
    add_command(placeholder);
    add_symbol_group();
}

void AssemblyWorkspaceWindow::sync_sketch_tool_action_checks() {
    const auto set_checked = [](QAction* action, bool checked) {
        if (action == nullptr) return;
        const QSignalBlocker blocker(action);
        action->setChecked(checked);
    };
    set_checked(sketch_point_action_, sketch_point_active_);
    set_checked(sketch_construction_action_,
        sketch_segment_active_ && sketch_segment_construction_);
    set_checked(sketch_segment_action_, sketch_segment_active_ &&
        !sketch_segment_construction_ && !sketch_polyline_active_);
    set_checked(sketch_polyline_action_,
        sketch_segment_active_ && sketch_polyline_active_);
    set_checked(sketch_rectangle_action_, sketch_rectangle_active_);
    set_checked(sketch_slot_action_, sketch_slot_active_);
    set_checked(sketch_polygon_action_, sketch_polygon_active_);
    set_checked(sketch_circle_action_, sketch_circle_active_);
    set_checked(sketch_arc_action_, sketch_arc_active_&&!sketch_three_point_arc_);
    set_checked(sketch_three_point_arc_action_, sketch_arc_active_&&sketch_three_point_arc_);
    set_checked(sketch_ellipse_action_, sketch_ellipse_active_);
    set_checked(sketch_elliptical_arc_action_,
        sketch_elliptical_arc_active_);
    set_checked(sketch_bspline_action_,
        sketch_bspline_active_ && !sketch_bspline_interpolating_);
    set_checked(sketch_interpolating_spline_action_,
        sketch_bspline_active_ && sketch_bspline_interpolating_);
    set_checked(sketch_trim_action_, sketch_trim_active_);
    set_checked(sketch_curve_fillet_action_, sketch_corner_fillet_active_ && sketch_curve_fillet_materialized_);
    set_checked(sketch_universal_dimension_action_,
        sketch_universal_dimension_active_);
    set_checked(selection_action_, !sketch_command_active());
}
bool AssemblyWorkspaceWindow::sketch_command_active() const {
    return sketch_point_active_ || sketch_segment_active_ ||
        sketch_rectangle_active_ || sketch_polygon_active_ ||
        sketch_circle_active_ || sketch_arc_active_ || sketch_ellipse_active_ ||
        sketch_elliptical_arc_active_ || sketch_bspline_active_ ||
        sketch_external_reference_active_ || sketch_trim_active_ ||
        sketch_corner_fillet_active_ || sketch_offset_dialog_ || sketch_mirror_active_ ||
        sketch_coincident_active_ || sketch_midpoint_active_ ||
        sketch_symmetric_active_ || sketch_concentric_active_ ||
        sketch_tangent_active_ || sketch_common_tangent_active_ ||
        sketch_segment_pair_active_ || sketch_point_dimension_active_ ||
        sketch_universal_dimension_active_ ||
        sketch_line_pair_dimension_active_ || pending_sketch_dimension_.has_value();
}

} // namespace zima::app
