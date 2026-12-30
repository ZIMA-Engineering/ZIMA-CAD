#include "workspace_internal.hpp"
#include "../frame_regeneration.hpp"
#include <zima/ui/operation_activity.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/document/relation_program.hpp>
#include "../assembly_activation_scene.hpp"
#include "../component_insertion_staging.hpp"
#include "../component_file_dialog.hpp"
#include "../component_origin_dialog.hpp"
#include "../file_manager_tab.hpp"
#include "../catalogue_publication.hpp"
#include <zima/workspace/component_copy.hpp>
#include <zima/workspace/family_operations.hpp>
#include "../component_source_file.hpp"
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
    if(properties_dialog_||!active_sketch_id_.empty())return;
    if(!workspace_.open_assembly(workspace_.active_document_id()))return;
    const auto target=workspace_.active_document_id();
    const auto occurrence=workspace_.active_occurrence_path();
    auto* dialog=new ComponentFileDialog(application_settings_,
        QString::fromStdString(document::path_to_utf8(working_directory_)),skeleton_only,this);
    dialog->browser()->native_parameters_requested=[this](const QString& path){return file_manager_native_parameters(path);};
    dialog->browser()->refresh_contents();
    dialog->setAttribute(Qt::WA_DeleteOnClose);properties_dialog_=dialog;
    connect(dialog,&QObject::destroyed,this,[this,dialog]{if(properties_dialog_==dialog)properties_dialog_=nullptr;});
    connect(dialog,&QDialog::accepted,this,[this,dialog,target,occurrence]{
        const auto path=dialog->selected_file();
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
        if(path.isEmpty()||workspace_.active_document_id()!=target||workspace_.active_occurrence_path()!=occurrence)return;
        try {
            insert_component_path(std::filesystem::u8path(path.toStdString()));
        } catch(const std::exception& error) {
            QMessageBox::critical(this,tr("Vložení selhalo"),error.what());
        }
    });
    dialog->show();
}

void AssemblyWorkspaceWindow::choose_component_variant(const std::string& requested,const std::string&) {
    if(properties_dialog_){properties_dialog_->raise();return;}
    const auto* part=workspace_.open_part(requested);
    if(part)insert_component_path(part->path,requested);
    else insert_component(requested);
}

void AssemblyWorkspaceWindow::insert_component_path(const std::filesystem::path& path,const std::string& requested,
        const FileManagerChoice* selection) {
    const auto assembly=workspace_.active_document_id(),occurrence=workspace_.active_occurrence_path();
    if(properties_dialog_||!workspace_.open_assembly(assembly))return;
    const auto source=QString::fromStdU16String(path.u16string());
    const auto working=QString::fromStdU16String(working_directory_.u16string());
    const QFileInfo file(source);
    const bool locked=!path.empty()&&workspace_.part_write_error&&!workspace_.part_write_error(path).empty();
    const auto choice_data=selection?*selection:FileManagerChoice{};
    const auto place=[this,assembly,occurrence,path,requested,working,choice_data](const QString& target,bool copy) {
        const auto current=[&] {
            return workspace_.active_document_id()==assembly&&workspace_.active_occurrence_path()==occurrence&&
                working_directory_==std::filesystem::path(working.toStdU16String())&&!properties_dialog_;
        };
        if(!current())return;
        try {
            const auto selected=target.isEmpty()?path:std::filesystem::path(target.toStdU16String());
            std::string row=choice_data.row.toStdString();
            const auto choose=[&](const document::PartDocument& part) {
                if(!current())return false;
                if(!choice_data.row.isEmpty())return true;
                if(part.family_table.empty())return true;
                const auto table=document::parse_family_table(part.family_table);
                if(table.instances.empty())return true;
                FamilyInstanceDialog picker(QString::fromStdString(part.name),table,row,false,
                    [&](const std::string& selected_row){row=selected_row;},this,&application_settings_);
                picker.set_internal_title(tr("Vložit — vybrat variantu"));
                {
                    QScopedValueRollback guard(properties_dialog_,static_cast<QDialog*>(&picker));
                    if(picker.exec()!=QDialog::Accepted)return false;
                }
                return current();
            };
            std::string id;
            if(copy) {
                if(!file_manager_can_write(application_settings_,working,working)||
                    QFileInfo(target).absoluteDir()!=QDir(working))
                    throw std::invalid_argument(tr("The working directory is read only.").toStdString());
                if(!choice_data.row.isEmpty()||!choice_data.inputs.isEmpty()) {
                    // Materialize the chosen member with its relation inputs, exactly as Open/Copy does.
                    const bool group=QString::fromStdU16String(path.extension().u16string()).compare(".asmz",Qt::CaseInsensitive)==0;
                    const auto file=QFileInfo(target).fileName()+(group?".asmz":"");
                    const auto finalPath=group?QDir(target).filePath(file):target;
                    workspace::CatalogueSelection config{choice_data.document.toStdString(),row,{}};
                    for(auto it=choice_data.inputs.cbegin();it!=choice_data.inputs.cend();++it)
                        config.inputs[it.key().toStdString()]=it.value().toStdString();
                    publish_catalogue_copy(workspace_,path,config,working,target,file,group,[&]{
                        return current()&&file_manager_can_write(application_settings_,working,working);
                    });
                    if(choice_data.copy_published)choice_data.copy_published();
                    const auto member=open_component_source_file(workspace_,std::filesystem::path(finalPath.toStdU16String()));
                    if(current())insert_component(member);
                    return;
                }
                if(!requested.empty())if(const auto* part=workspace_.open_part(requested))
                    row=part->session.document().family.row_id;
                // Resolve in a private snapshot. A copy must not leave the
                // original open or change a protected source, even transiently.
                auto pending=workspace_;
                const auto input=open_component_source_file(pending,path);
                const auto generic=workspace::family_owner(pending,input);
                // Ask before creating a working file. The copy keeps the Family row IDs.
                const auto* source_part=pending.open_part(generic);
                if(!source_part||!choose(source_part->session.document()))return;
                ui::run_background_task([pending=std::move(pending),generic,selected] {
                    workspace::copy_component_part(pending,generic,selected);
                    return true;
                });
                if(!current()){synchronize_instance_files();return;}
                id=open_component_source_file(workspace_,selected);
            } else if(target.isEmpty()&&!requested.empty()) {
                id=workspace::family_owner(workspace_,requested);
                if(const auto* member=workspace_.open_part(requested))
                    row=member->session.document().family.row_id;
                const auto* generic=workspace_.open_part(id);
                if(!generic||!choose(generic->session.document()))return;
            } else {
                id=open_component_source_file(workspace_,selected,choice_data.document.toStdString(),choose);
            }
            if(id.empty()||!current())return;
            if(!row.empty()) {
                const auto table=workspace::family_table(workspace_,id);
                const auto member=std::ranges::find(table.instances,row,&document::FamilyInstance::id);
                if(member==table.instances.end())throw std::invalid_argument(tr("Family variant no longer exists.").toStdString());
                id=workspace::open_family_instance(workspace_,kernel_,id,member->name,false);
            }
            if(current())insert_component(id);
        } catch(const std::exception& error) {
            synchronize_instance_files();
            report_operation_error(tr("Vložení selhalo"),QString::fromUtf8(error.what()));
        }
    };
    if(!selection&&(file.suffix().compare("prtz",Qt::CaseInsensitive)||(!locked&&file.absoluteDir()==QDir(working)))) {
        place({},false);return;
    }
    auto member_name=choice_data.row_name;
    for(auto it=choice_data.inputs.cbegin();it!=choice_data.inputs.cend();++it)
        member_name+="-"+it.key()+"-"+it.value();
    auto* choice=new ComponentOriginDialog(source,working,locked,
        file_manager_can_write(application_settings_,working,working),this,
        member_name,!choice_data.inputs.isEmpty());
    choice->setAttribute(Qt::WA_DeleteOnClose);
    properties_dialog_=choice;
    connect(choice,&QObject::destroyed,this,[this,choice]{if(properties_dialog_==choice)properties_dialog_=nullptr;});
    connect(choice,&QDialog::accepted,this,[this,choice,place] {
        if(properties_dialog_==choice)properties_dialog_=nullptr;
        place(choice->target,choice->copying());
    });
    choice->show();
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
        refresh_scene({},true,{},{},false,/*staging_component=*/true);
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
    // A previous repair may have left another missing source. Don't run a
    // doomed calculation for every unresolved file in the same assembly.
    const auto unavailable=[this,&id](bool known_only) {
        const auto* owner=workspace_.open_assembly(id);
        if(!owner)return false;
        for(const auto& item:owner->session.document().components) {
            if((known_only&&!item.source_missing)||item.suppressed||item.derived_copy||
                    item.source_kind==assembly::ComponentSourceKind::Pattern)continue;
            if(workspace_.find(item.source_document_id)||
                workspace_.find(item.source_document_id.substr(0,item.source_document_id.find(":family:"))))continue;
            std::error_code ec;
            if(!std::filesystem::is_regular_file(owner->path.parent_path()/item.source_path,ec)&&
                (!ec||ec==std::errc::no_such_file_or_directory))return true;
        }
        return false;
    };
    const auto offer_repair=[this] {
        preserve_view_on_refresh_=true;
        refresh_tabs();refresh_scene();show_reference_repair(false);
    };
    try {
        if(unavailable(true)){offer_repair();return;}
        ui::OperationActivity::Scope activity(operation_activity_, tr("Regeneruji sestavu…"));
        // An ordinary root with only component geometry can keep its prepared
        // scene when explicit regeneration produces exactly the same inputs.
        // Never skip the dependency calculation or the normal UI refresh.
        const auto ordinary=[this] {
            return !properties_dialog_&&active_sketch_id_.empty()&&!assembly_cut_rollback_&&!part_rollback_&&
                !derived_copy_assembly_preview_&&!construction_parameter_preview_&&!primitive_origin_preview_mesh_&&
                !section_dialog_&&!active_render_body()&&!active_fem_body()&&!viewer_->rigid_motion_active()&&
                visible_local_origin_ids_.empty()&&construction_dimension_object_id_.empty();
        };
        const auto component_scene=[](const assembly::AssemblyDocument& doc) {
            return !doc.components.empty()&&doc.cuts.empty()&&doc.sketches.empty()&&doc.sketch_containers.empty()&&
                doc.constructions.empty()&&doc.symbol_annotations.empty()&&doc.relations.empty()&&doc.sections.empty()&&
                doc.mechanisms.empty()&&doc.dependencies.empty()&&doc.renders.empty()&&doc.fem_studies.empty()&&
                doc.effective_history_cursor()==doc.complete_history_order().size()&&
                std::ranges::none_of(doc.components,[](const auto& c) {
                    // Subassemblies also own independently refreshed annotations.
                    return c.source_kind!=assembly::ComponentSourceKind::Part||
                        c.derived_copy||c.source_missing||!c.placement_valid;
                });
        };
        using Snapshot=std::shared_ptr<const AssemblyReferenceSnapshot>;
        auto prepared=viewer_->property("preparedAssemblyReferences").value<Snapshot>();
        std::optional<assembly::AssemblyDocument> before;
        if(const auto* root=workspace_.open_assembly(id);root&&ordinary()&&
                current_assembly_reference_scene(workspace_,*viewer_,id)&&has_only_native_assembly_dimensions(*viewer_)&&
                prepared&&prepared->document_id==id&&prepared->source_identity==root->runtime_identity&&
                prepared->generation==root->session.data_generation()&&prepared->publication==viewer_->base_mesh_revision()&&
                component_scene(root->session.document()))
            before=root->session.document();
        regenerate_with_frames(workspace_,kernel_,id,part_calculation_policy(),application_settings_.file_manager);
        refresh_tabs();
        std::function<bool()> retain;
        if(const auto* current=workspace_.open_assembly(id);before&&current&&
                current->runtime_identity==prepared->source_identity&&viewer_->base_mesh_revision()==prepared->publication) {
            const auto& doc=current->session.document();
            if(component_scene(doc)&&doc.dimension_layouts==before->dimension_layouts&&
                    doc.occurrence_snapshot()==before->occurrence_snapshot()&&
                    std::ranges::equal(doc.components,before->components,[](const auto& a,const auto& b) {
                        return a.calculated_source.shares_with(b.calculated_source)&&
                            a.placement_references==b.placement_references&&a.source_path==b.source_path;
                    })) {
                // Reuse only the path inventory. Styles still come from the
                // current sources. Any further refresh invalidates this stamp.
                const auto generation=current->session.data_generation();
                if(appearance_preview_paths_&&appearance_preview_paths_->source==current->runtime_identity&&
                        appearance_preview_paths_->generation==prepared->generation)
                    appearance_preview_paths_->generation=generation;
                retain=[this,ordinary,prepared,generation,id] {
                    const auto* source=workspace_.open_assembly(id);
                    if(!source||source->runtime_identity!=prepared->source_identity||!ordinary()||
                            workspace_.active_document_id()!=id||workspace_.displayed_document_id()!=id||
                            !workspace_.active_occurrence_path().empty()||source->session.data_generation()!=generation||
                            viewer_->base_mesh_revision()!=prepared->publication)return false;
                    if(prepared->generation!=generation) {
                        auto rebound=std::make_shared<AssemblyReferenceSnapshot>(*prepared);
                        rebound->generation=generation;
                        viewer_->setProperty("preparedAssemblyReferences",QVariant::fromValue(Snapshot(std::move(rebound))));
                    }
                    return true;
                };
            }
        }
        // The annotation publisher can transfer the prepared material when it
        // has no other reader. Only the validated callback needs a snapshot.
        prepared.reset();
        preserve_view_on_refresh_ = true;
        refresh_scene({},true,std::move(retain));
    } catch (const std::exception& error) {
        // A file can disappear after opening. Only probe healthy paths on
        // failure, and never replace an authoritative in-memory document.
        if(unavailable(false)){offer_repair();return;}
        if(const auto* relation=dynamic_cast<const document::RelationError*>(&error))
            report_operation_error(tr("Regenerace selhala"),tr("Line %1: %2 %3").arg(relation->line).arg(tr(relation->message.c_str()),QString::fromStdString(relation->detail)));
        else if(const auto message=frame_regeneration_message(error);!message.isEmpty())
            report_operation_error(tr("Regenerace selhala"),message);
        else report_operation_error(tr("Regenerace selhala"), tr(error.what()));
    }
    show_reference_repair(false);
}

} // namespace zima::app
