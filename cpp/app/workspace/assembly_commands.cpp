#include "workspace_internal.hpp"
#include <zima/ui/operation_activity.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/document/relation_program.hpp>
#include "../assembly_activation_scene.hpp"
#include "../component_insertion_staging.hpp"
#include <QElapsedTimer>
#include <QQuaternion>
#include <QThreadPool>
#include <cstdio>

namespace zima::app {
using namespace workspace_detail;


bool AssemblyWorkspaceWindow::has_insertable_component() const {
    const std::string owner_id = workspace_.active_document_id();
    if (workspace_.open_assembly(owner_id) == nullptr) return false;
    for (const auto& state : workspace_.documents()) {
        const bool available = std::visit([&](const auto& item) {
            using State = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<State, zima::workspace::PartState>) {
                return item.session.document().document_id != owner_id &&workspace::part_source_is_insertable(item);
            } else if constexpr (
                std::is_same_v<State, zima::workspace::AssemblyState>) {
                return item.session.document().document_id != owner_id;
            }
            return false;
        }, state);
        if (available) return true;
    }
    return false;
}

void AssemblyWorkspaceWindow::rebuild_insert_menu() {
    insert_menu_->clear();
    const std::string owner_id = workspace_.active_document_id();
    if (workspace_.open_assembly(owner_id) == nullptr) return;
    auto* choose_file = insert_menu_->addAction(tr("Vybrat soubor…"));
    choose_file->setObjectName("insertComponentFromFileAction");
    connect(choose_file, &QAction::triggered, this,
        [this] { insert_component_from_file(); });
    auto* skeleton = insert_menu_->addAction(resource_icon("skeleton"), tr("Vložit Skeleton…"));
    skeleton->setObjectName("insertSkeletonAction");
    skeleton->setEnabled(std::ranges::none_of(workspace_.open_assembly(owner_id)->session.document().components,
        [](const auto& value) { return zima::assembly::is_skeleton(value); }));
    connect(skeleton, &QAction::triggered, this, [this] { insert_component_from_file(true); });
    insert_menu_->addSeparator();
    for (const auto& state : workspace_.documents()) {
        std::visit([&](const auto& item) {
            using State = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<State, zima::workspace::PartState>) {
                const auto& document = item.session.document();
                if (document.document_id == owner_id) return;
                const bool calculated = workspace::part_source_is_insertable(item);
                auto* action = insert_menu_->addAction(
                    QString::fromStdString(document.name) +
                    (calculated ? tr(" — Part") : tr(" — Part (není vypočtený)")));
                action->setObjectName("insertSourceAction");
                action->setEnabled(calculated);
                if (!calculated) {
                    action->setToolTip(tr(
                        "Part musí obsahovat alespoň jeden potvrzený a vypočtený prvek."));
                }
                connect(action, &QAction::triggered, this,
                    [this, id = document.document_id] { choose_component_variant(id); });
            } else if constexpr (
                std::is_same_v<State, zima::workspace::AssemblyState>) {
                const auto& document = item.session.document();
                if (document.document_id == owner_id) return;
                auto* action = insert_menu_->addAction(
                    QString::fromStdString(document.name) + tr(" — sestava"));
                action->setObjectName("insertSourceAction");
                connect(action, &QAction::triggered, this,
                    [this, id = document.document_id] { choose_component_variant(id); });
            }
        }, state);
    }
}

void AssemblyWorkspaceWindow::insert_component_from_file(bool skeleton_only) {
    const QString path = open_file(this, tr("Vložit komponentu"),
        QString::fromStdString(working_directory_.string()),
        skeleton_only ? tr("Skeleton (*_skeleton.prtz)") : tr("Komponenty ZIMA-CAD (*.prtz *.asmz)"),
        application_settings_.translations);
    if (path.isEmpty()) return;
    const auto source_path = std::filesystem::u8path(path.toStdString());
    if (skeleton_only && !zima::assembly::is_skeleton_file(source_path)) {
        QMessageBox::warning(this, tr("Skeleton"), tr("Název souboru musí končit na _skeleton.prtz."));
        return;
    }
    try {
        std::string source_id;
        if (const auto open_id = workspace_.document_id_for_path(source_path)) {
            source_id = *open_id;
        } else if (path.endsWith(".prtz", Qt::CaseInsensitive)) {
            std::vector<zima::kernel::BodyResult> calculated;
            auto source = zima::document::PartDocument::load(
                source_path, &calculated);
            source_id = source.document_id;
            workspace_.add_part(std::move(source), std::move(calculated), source_path);
        } else if (path.endsWith(".asmz", Qt::CaseInsensitive)) {
            auto source = zima::assembly::AssemblyDocument::load(source_path);
            source_id = source.document_id;
            workspace_.add_assembly(std::move(source), source_path);
        } else {
            throw std::runtime_error("Komponenta musí být Part nebo sestava.");
        }
        choose_component_variant(source_id);
    } catch (const std::exception& error) {
        QMessageBox::critical(this, tr("Vložení selhalo"), error.what());
    }
}

void AssemblyWorkspaceWindow::choose_component_variant(const std::string& requested,const std::string&) {
    if(properties_dialog_){properties_dialog_->raise();return;}
    insert_component(requested);
}

void AssemblyWorkspaceWindow::insert_component(
    const std::string& source_document_id, bool activate_after) {
    const std::string assembly_id = workspace_.active_document_id();
    if (workspace_.open_assembly(assembly_id) == nullptr) return;
    const auto original_session = workspace_.open_assembly(assembly_id)->session;
    const auto original_appearance_paths = appearance_preview_paths_;
    const auto original_camera=viewer_->camera_state();
    const auto original_viewport=viewer_->camera_viewport_anchor();
    const auto existing_bounds=original_session.document().components.empty()
        ? kernel::ModelEnvelope{} : kernel::model_envelope(viewer_->mesh());
    std::optional<std::array<float,11>> staging_camera;
    std::vector<kernel::Vec3> staging_bounds;
    std::function<bool()> restore_cancelled_insertion;
    const auto scene_key="component-insertion-before:"+assembly_id;
    if(workspace_.displayed_document_id()==assembly_id && workspace_.active_occurrence_path().empty() &&
            active_sketch_id_.empty() && !assembly_cut_rollback_ && !part_rollback_) {
        const auto ordinary=retain_activation_material(workspace_,*viewer_);
        if(ordinary && ordinary() && viewer_->retain_scene_on_replacement(scene_key)) {
            restore_cancelled_insertion=[this,assembly_id,scene_key,
                    references=viewer_->property("preparedAssemblyReferences").value<std::shared_ptr<const AssemblyReferenceSnapshot>>(),
                    identity=workspace_.open_assembly(assembly_id)->runtime_identity,
                    generation=original_session.data_generation(),revision=original_session.revision()] {
                QElapsedTimer timer;timer.start();
                const auto phase=[&](const char* name) {
                    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))
                        std::fprintf(stderr,"Insertion restore %s: %.3f ms\n",name,timer.nsecsElapsed()/1e6);
                    timer.restart();
                };
                const auto* current=workspace_.open_assembly(assembly_id);
                const bool valid=current && current->runtime_identity==identity &&
                    current->session.data_generation()==generation && current->session.revision()==revision &&
                    workspace_.displayed_document_id()==assembly_id && workspace_.active_document_id()==assembly_id &&
                    workspace_.active_occurrence_path().empty() && active_sketch_id_.empty();
                const bool restored=valid && viewer_->restore_retained_scene(scene_key);
                phase("native packet and GPU");
                if(restored && references) {
                    // This is the same complete source generation and native
                    // packet. Rebind its immutable exact-reference preparation
                    // to the restored publication instead of copying it again.
                    auto retired=viewer_->property("preparedAssemblyReferences")
                        .value<std::shared_ptr<const AssemblyReferenceSnapshot>>();
                    auto rebound=std::make_shared<AssemblyReferenceSnapshot>(*references);
                    rebound->publication=viewer_->base_mesh_revision();
                    viewer_->setProperty("preparedAssemblyReferences",QVariant::fromValue(
                        std::shared_ptr<const AssemblyReferenceSnapshot>(std::move(rebound))));
                    // The retired packet owns only immutable native geometry.
                    // No callback borrows it after the dialog is destroyed;
                    // releasing its large vectors need not block the GUI.
                    if(retired && retired->prepared!=references->prepared) {
                        const auto& geometry=retired->prepared->geometry;
                        if(geometry.triangle_references.size()+geometry.edges.size()+geometry.points.size()>65536)
                            QThreadPool::globalInstance()->start([retired=std::move(retired)] {});
                    }
                }
                phase("exact references");
                viewer_->discard_retained_scene(scene_key);
                phase("discard");
                return restored;
            };
        }
    }
    try {
        const auto occurrence_id=zima::workspace::insert_component(workspace_,assembly_id,source_document_id);
        auto* owner=workspace_.open_assembly(assembly_id);
        const auto* inserted=owner->session.document().find_occurrence(occurrence_id);
        // Fly navigation owns an independent camera position. Preserve its
        // existing insertion behavior instead of replacing that free view.
        if(!assembly::is_skeleton(*inserted)&&!viewer_->fly_navigation_enabled()) {
            const auto prefix=assembly::InstancePath::decode(workspace_.active_occurrence_path());
            const auto to_scene=[&](kernel::Vec3 point) {
                return prefix.occurrence_ids.empty()?point:
                    workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),prefix,point);
            };
            const auto from_scene=[&](kernel::Vec3 point) {
                return prefix.occurrence_ids.empty()?point:
                    workspace_.occurrence_point_from_scene(workspace_.displayed_document_id(),prefix,point);
            };
            const auto rotation=QQuaternion(original_camera[0],original_camera[1],original_camera[2],original_camera[3]).normalized().conjugated();
            std::array<kernel::Vec3,3> axes;
            for(unsigned i=0;i<3;++i) {
                const auto axis=rotation.rotatedVector(QVector3D(i==0,i==1,i==2));
                axes[i]={axis.x(),axis.y(),axis.z()};
            }
            const auto source_bounds=kernel::model_envelope(inserted->calculated_source->mesh);
            if(const auto position=component_staging_translation(existing_bounds,source_bounds,axes,
                    viewer_->world_tolerance_for_pixels(24),to_scene,from_scene)) {
                auto staged=owner->session.document();auto& placement=staged.find_occurrence(occurrence_id)->placement;
                placement.x=position->x;placement.y=position->y;placement.z=position->z;
                owner->session.commit(std::move(staged));
                staging_camera=original_camera;
                for(const auto point:existing_bounds.corners())staging_bounds.push_back(point);
                for(auto point:source_bounds.corners()) {
                    point.x+=position->x;point.y+=position->y;point.z+=position->z;
                    staging_bounds.push_back(to_scene(point));
                }
                if(viewer_->projection_mode()==viewer::ProjectionMode::Perspective) {
                    kernel::ModelEnvelope old_view,new_view,all_view;
                    old_view.axes=new_view.axes=all_view.axes=axes;
                    for(std::size_t i=0;i<staging_bounds.size();++i) {
                        (i<8?old_view:new_view).include(staging_bounds[i]);all_view.include(staging_bounds[i]);
                    }
                    // Put the perspective optical axis inside the gap. Then
                    // old and inserted material occupy opposite screen half
                    // planes even when their depths differ. Symmetric framing
                    // bounds keep that center while fitting every real corner.
                    const auto center=all_view.world({std::midpoint(old_view.minimum.x,new_view.maximum.x),
                        std::midpoint(all_view.minimum.y,all_view.maximum.y),
                        std::midpoint(all_view.minimum.z,all_view.maximum.z)});
                    const auto count=staging_bounds.size();
                    for(std::size_t i=0;i<count;++i) {
                        const auto point=staging_bounds[i];
                        staging_bounds.push_back({2*center.x-point.x,2*center.y-point.y,2*center.z-point.z});
                    }
                }
            }
            // The first component keeps its local Origin. Frame its material
            // through the same reversible camera path, without fitting a new
            // permanent navigation center when the empty input is retained.
            if(staging_bounds.empty()&&source_bounds.valid) {
                for(const auto point:source_bounds.corners())staging_bounds.push_back(to_scene(point));
                staging_camera=original_camera;
            }
        }
        workspace_.activate(assembly_id);
        refresh_tabs();
        if(staging_camera||viewer_->fly_navigation_enabled())preserve_view_on_refresh_=true;
        refresh_scene();
        if(staging_camera) {
            viewer_->fit_points(staging_bounds,true);
            if(viewer_->projection_mode()==viewer::ProjectionMode::Perspective) {
                auto camera=viewer_->camera_state();
                camera[4]/=std::cos(viewer_->camera_field_of_view()*std::numbers::pi/360.);
                viewer_->set_camera_state(camera);
            }
            staging_camera=viewer_->camera_state();
        }
        const auto path=(workspace_.active_occurrence_path().empty()?zima::assembly::InstancePath{}:
            zima::assembly::InstancePath::decode(workspace_.active_occurrence_path())).child(occurrence_id).encoded();
        viewer_->confirm_occurrence(path);
        show_component_properties(path, true, restore_cancelled_insertion);
        if (auto* dialog = component_placement_dialog_) {
            connect(dialog, &QDialog::finished, this, [this, dialog, assembly_id, original_session, original_appearance_paths, original_camera, original_viewport, staging_camera, path, activate_after](int result) {
                auto* state = workspace_.open_assembly(assembly_id);
                if (!state) return;
                auto final_document = state->session.document();
                state->session = original_session;
                if (result == QDialog::Accepted) state->session.commit(std::move(final_document));
                else if(original_appearance_paths && original_appearance_paths->source==state->runtime_identity &&
                        original_appearance_paths->generation==state->session.data_generation())
                    // Reuse only the original occurrence-path inventory. Styles
                    // are rebuilt normally; source refresh invalidates this
                    // inventory if any dependency changed during the dialog.
                    appearance_preview_paths_=original_appearance_paths;
                // Undo only the automatic framing on Cancel. User navigation
                // during reference entry remains authoritative.
                if(result!=QDialog::Accepted&&staging_camera&&viewer_->camera_state()==*staging_camera) {
                    viewer_->set_camera_state(original_camera);
                    viewer_->set_camera_viewport_anchor(original_viewport);
                }
                preserve_view_on_refresh_ = true;
                refresh_tabs();
                // The component Properties destruction handler clears command
                // selection and publishes this final owner state. Publishing
                // here first rebuilt the same complete scene twice on OK/Cancel.
                if(result==QDialog::Accepted && activate_after)
                    connect(dialog,&QObject::destroyed,this,[this,path] {
                        QTimer::singleShot(0,this,[this,path] { static_cast<void>(activate_occurrence_for_test(path)); });
                    });
            });
        } else {
            workspace_.open_assembly(assembly_id)->session = original_session;
            if(staging_camera&&viewer_->camera_state()==*staging_camera) {
                viewer_->set_camera_state(original_camera);viewer_->set_camera_viewport_anchor(original_viewport);
            }
            refresh_scene({},true,restore_cancelled_insertion);
            viewer_->discard_retained_scene(scene_key);
        }
    } catch (const std::exception& error) {
        workspace_.open_assembly(assembly_id)->session = original_session;
        if(staging_camera&&viewer_->camera_state()==*staging_camera) {
            viewer_->set_camera_state(original_camera);viewer_->set_camera_viewport_anchor(original_viewport);
        }
        viewer_->discard_retained_scene(scene_key);
        QMessageBox::critical(this, tr("Vložení selhalo"), error.what());
    }
}

void AssemblyWorkspaceWindow::regenerate_assembly() {
    const std::string id = workspace_.active_document_id();
    try {
        ui::OperationActivity::Scope activity(operation_activity_, tr("Regeneruji sestavu…"));
        workspace::regenerate_assembly(workspace_, kernel_, id, part_calculation_policy());
        refresh_tabs();
        preserve_view_on_refresh_ = true;
        refresh_scene();
    } catch (const std::exception& error) {
        if(const auto* relation=dynamic_cast<const document::RelationError*>(&error))
            report_operation_error(tr("Regenerace selhala"),tr("Line %1: %2 %3").arg(relation->line).arg(tr(relation->message.c_str()),QString::fromStdString(relation->detail)));
        else report_operation_error(tr("Regenerace selhala"), tr(error.what()));
    }
    show_reference_repair(false);
}

} // namespace zima::app
