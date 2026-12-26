#include "workspace_internal.hpp"
#include "../sketch_tangent_dialog.hpp"
#include <zima/sketcher/equation_curve.hpp>
#include "../bending_tools_editor.hpp"
#include <zima/document/sketch_placement.hpp>
#include <zima/document/sheet_from_body.hpp>
#include "../sheet_from_body_dialog.hpp"
#include <zima/workspace/symbol_operations.hpp>
#include <QJsonArray>
#include <QJsonDocument>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/sketch_properties.hpp>
#include <zima/workspace/holes_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/document/holes.hpp>
#include <zima/document/bend.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/document/line_bend.hpp>
#include <zima/workspace/line_bend_operations.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/container_origin_display.hpp>
#include <zima/workspace/flat_operations.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include "../feature_view_cues.hpp"
#include "../parameter_value_labels.hpp"
#include "../assembly_scene_reference.hpp"
#include <zima/assembly/scene_reference_geometry.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <cmath>
#include <numbers>

namespace zima::app {
using namespace workspace_detail;


void AssemblyWorkspaceWindow::show_sketch_properties(std::string sketch_id,
        bool holes_mode, bool bend_mode, bool flat_mode,
        bool sheet_profile_mode, bool line_bend_mode) {
    if(!enter_property_context(sketch_id))return;
    if (properties_dialog_ != nullptr) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
    if (part == nullptr && assembly == nullptr) return;
    if ((holes_mode || bend_mode || flat_mode || sheet_profile_mode ||
            line_bend_mode) && !part)
        return;
    const auto& sketches = part != nullptr
        ? part->session.document().sketches : assembly->session.document().sketches;
    const auto found = std::find_if(sketches.begin(), sketches.end(),
        [&](const auto& sketch) { return sketch.id == sketch_id; });
    const bool edit_mode = found != sketches.end();
    if (!sketch_id.empty() && !edit_mode) return;
    // The new Properties session owns the next required scene. Retire a
    // previous inspector now without publishing an unused intermediate scene
    // or letting its dimensions reappear when this dialog is cancelled.
    static_cast<void>(finish_parameter_dimensions(false));
    std::function<bool()> retain_creation_scene;
    const auto* displayed_assembly=workspace_.open_assembly(workspace_.displayed_document_id());
    const bool complete_input=assembly
        ? assembly->session.document().effective_history_cursor()==assembly->session.document().complete_history_order().size()
        : part && part->session.document().effective_history_cursor()==part->session.document().history_order.size() &&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;});
    if (displayed_assembly && !edit_mode && complete_input &&
            active_sketch_id_.empty() &&
            construction_dimension_object_id_.empty() && has_only_native_assembly_dimensions(*viewer_) &&
            !assembly_cut_rollback_ && !part_rollback_ &&
            !construction_parameter_preview_ && visible_local_origin_ids_.empty()) {
        retain_creation_scene=[this,id=workspace_.active_document_id(),
                identity=part?part->runtime_identity:assembly->runtime_identity,
                generation=part?part->session.data_generation():assembly->session.data_generation(),
                top_id=workspace_.displayed_document_id(),top_identity=displayed_assembly->runtime_identity,
                top_generation=displayed_assembly->session.data_generation(),path=workspace_.active_occurrence_path(),
                publication=viewer_->base_mesh_revision()] {
            const auto* source_part=workspace_.open_part(id);
            const auto* source_assembly=workspace_.open_assembly(id);
            const auto* top=workspace_.open_assembly(top_id);
            const bool source_current=source_part
                ? source_part->runtime_identity==identity&&source_part->session.data_generation()==generation
                : source_assembly&&source_assembly->runtime_identity==identity&&source_assembly->session.data_generation()==generation;
            return source_current && top && top->runtime_identity==top_identity && top->session.data_generation()==top_generation &&
                workspace_.active_document_id()==id && workspace_.displayed_document_id()==top_id &&
                workspace_.active_occurrence_path()==path &&
                (active_sketch_id_.empty() || (sweep_profile_sketch_draft_ &&
                    active_sketch_id_==sweep_profile_sketch_draft_->id)) &&
                viewer_->base_mesh_revision()==publication;
        };
    }
    if(part&&edit_mode)if(const auto* owner=part->session.document().find_container(found->owner_container_id);
            owner&&!owner->mechanics_binding().parent_id.empty()){
        show_primitive_properties(part->session.document().find_container(owner->mechanics_binding().parent_id)->feature_kind,owner->mechanics_binding().parent_id);
        return;
    }
    if(part)if(const auto* parent=document::sheet_from_body_rip_owner(part->session.document(),sketch_id)) {
        const auto row=static_cast<int>(std::ranges::find(parent->sheet_from_body.rip_sketches,sketch_id)-
            parent->sheet_from_body.rip_sketches.begin());
        show_sheet_from_body(parent->id);
        if(auto* dialog=dynamic_cast<SheetFromBodyDialog*>(properties_dialog_);dialog&&dialog->edit_rip)dialog->edit_rip(row);
        return;
    }
    if(edit_mode && !holes_mode && !bend_mode && !flat_mode &&
       !sheet_profile_mode && !line_bend_mode) {
        const auto* owner=part ? part->session.document().find_container(found->owner_container_id)
            : assembly->session.document().find_sketch_container(found->owner_container_id);
        if(!owner && assembly)if(const auto* cut=assembly->session.document().find_cut(found->owner_container_id))owner=&cut->definition;
        if(owner && (owner->feature_kind==zima::document::FeatureKind::Feature ||
            owner->feature_kind==zima::document::FeatureKind::Extrusion || owner->feature_kind==zima::document::FeatureKind::Revolution)) {
            const auto kind=owner->feature_kind;const auto id=owner->id;
            show_primitive_properties(kind,id);
            if(properties_dialog_)if(auto* button=properties_dialog_->findChild<QPushButton*>(
                kind==zima::document::FeatureKind::Feature?"featureSketchButton":"primitiveOwnSketchButton"))button->click();
            return;
        }
    }
    auto initial = edit_mode ? *found : zima::sketcher::Sketch::create_default();
    std::optional<zima::document::HistoryContainer> new_sketch_container;
    if (!edit_mode) {
        new_sketch_container = zima::document::PartDocument::create_sketch_container();
        initial.owner_container_id = new_sketch_container->id;
        initial.name = part != nullptr
            ? part->session.document().next_numbered_name(
                tr("Skica").toStdString(),new_sketch_container->id)
            : assembly->session.document().feature_document().next_numbered_name(
                tr("Skica").toStdString(),new_sketch_container->id);
        new_sketch_container->name = initial.name;
    }
    std::shared_ptr<zima::document::HistoryContainer> sketch_feature;
    if (part) {
        const auto* owner = part->session.document().find_container(initial.owner_container_id);
        holes_mode = holes_mode || (owner && owner->feature_kind == zima::document::FeatureKind::Holes);
        bend_mode = bend_mode || (owner && owner->feature_kind == zima::document::FeatureKind::Bend);
        line_bend_mode=line_bend_mode||
            (owner&&owner->feature_kind==zima::document::FeatureKind::LineBend);
        flat_mode = flat_mode || (owner && owner->feature_kind == zima::document::FeatureKind::Flat);
        sheet_profile_mode = sheet_profile_mode ||
            (owner && owner->feature_kind ==
                zima::document::FeatureKind::SheetProfile);
        if (holes_mode) {
            if (owner && owner->feature_kind != zima::document::FeatureKind::Sketch &&
                owner->feature_kind != zima::document::FeatureKind::Holes) return;
            auto value = owner ? (owner->feature_kind == zima::document::FeatureKind::Holes ? *owner
                : workspace::holes_from_sketch(part->session.document(), initial.id)) : *new_sketch_container;
            if (!owner) {
                value.feature_kind = zima::document::FeatureKind::Holes;
                value.combine_mode = zima::document::CombineMode::Subtract;
                value.name = part->session.document().next_numbered_name(
                    tr("Otvory").toStdString(), value.id);
                value.holes.sketch_id = initial.id;
            }
            initial.name = value.name;
            sketch_feature = std::make_shared<zima::document::HistoryContainer>(std::move(value));
        } else if (flat_mode) {
            if(owner && owner->feature_kind!=zima::document::FeatureKind::Flat)return;
            auto value=owner?*owner:*new_sketch_container;
            if(!owner) {
                value.feature_kind=zima::document::FeatureKind::Flat;
                value.name=part->session.document().next_numbered_name(tr("Tabule").toStdString(),value.id);
                value.flat.sketch_id=initial.id;
                value.flat.thickness=zima::document::sheet_metal_defaults(part->session.document()).thickness_mm.value_or(1);
            }
            initial.name=value.name;sketch_feature=std::make_shared<zima::document::HistoryContainer>(std::move(value));
        } else if (bend_mode) {
            if(owner && owner->feature_kind!=zima::document::FeatureKind::Bend)return;
            auto value=owner?*owner:*new_sketch_container;
            if(!owner) {
                value.feature_kind=zima::document::FeatureKind::Bend;
                value.name=part->session.document().next_numbered_name(tr("Ohyb").toStdString(),value.id);
                value.bend.sketch_id=initial.id;
                const auto defaults=zima::document::sheet_metal_defaults(part->session.document());
                value.bend.thickness=defaults.thickness_mm.value_or(1);value.bend.k_factor=defaults.k_factor;
                value.bend.radius_follows_thickness=true;
                if(defaults.tooling&&document::bending_tool_matches(*defaults.tooling,value.bend.thickness,0,value.bend.angle_degrees,false)) {
                    value.bend.tooling=defaults.tooling;value.bend.radius=defaults.tooling->inside_radius_mm;
                    value.bend.radius_follows_thickness=false;value.bend.k_factor=defaults.tooling->k_factor;value.bend.k_factor_override=true;
                }
                zima::document::initialize_bend_start_profile(initial,40);
            }
            const auto defaults=zima::document::sheet_metal_defaults(part->session.document());
            if(value.sheet_profile_binding.parent_id.empty())
                zima::document::prepare_bend_sketches(value,initial,defaults);
            initial.name=value.name;sketch_feature=std::make_shared<zima::document::HistoryContainer>(std::move(value));
        } else if(line_bend_mode) {
            if(owner&&owner->feature_kind!=
                    zima::document::FeatureKind::LineBend)return;
            auto value=owner?*owner:*new_sketch_container;
            if(!owner) {
                value.feature_kind=zima::document::FeatureKind::LineBend;
                value.name=part->session.document().next_numbered_name(
                    tr("Ohyb podle čáry").toStdString(),value.id);
                value.line_bend.sketch_id=initial.id;
                const auto defaults=zima::document::sheet_metal_defaults(
                    part->session.document());
                value.line_bend.thickness=
                    defaults.thickness_mm.value_or(1);
                value.line_bend.k_factor=defaults.k_factor;
                value.line_bend.radius=
                    defaults.thickness_mm.value_or(1);
                if(defaults.tooling&&document::bending_tool_matches(*defaults.tooling,value.line_bend.thickness,0,value.line_bend.angle_degrees,false)) {
                    value.line_bend.tooling=defaults.tooling;value.line_bend.radius=defaults.tooling->inside_radius_mm;
                    value.line_bend.k_factor=defaults.tooling->k_factor;value.line_bend.k_factor_override=true;
                }
            }
            initial.name=value.name;
            sketch_feature=std::make_shared<
                zima::document::HistoryContainer>(std::move(value));
        } else if (sheet_profile_mode) {
            if(owner&&owner->feature_kind!=
                    zima::document::FeatureKind::SheetProfile)return;
            auto value=owner?*owner:
                zima::document::PartDocument::create_sheet_profile_container(
                    initial.id);
            if(!owner) {
                value.name=part->session.document().next_numbered_name(
                    tr("Profil").toStdString(),value.id);
                value.sheet_profile.thickness=
                    zima::document::sheet_metal_defaults(
                        part->session.document()).thickness_mm.value_or(1);
            }
            initial.owner_container_id=value.id;
            initial.name=value.name;
            sketch_feature=std::make_shared<
                zima::document::HistoryContainer>(std::move(value));
        }
        if(sketch_feature&&owner&&!owner->sheet_profile_binding.parent_id.empty()) {
            initial=*found;
            *sketch_feature=*owner;
        }
        if(sketch_feature || (edit_mode && owner)) {
            const auto occurrence = resolve_active_occurrence(part->session.document().document_id);
            if (!occurrence) {state_->setText(tr("Nejprve aktivujte přesný výskyt Partu."));return;}
            properties_dialog_instance_path_ = *occurrence;
            if (owner) {
                const auto rollback = part_history_rollback_boundary(owner->id);
                // A first feature has a valid rollback boundary with no input solid.
                if (!rollback) {
                    state_->setText(tr("Nejprve regenerujte Part, aby byl dostupný vstup upravovaného prvku."));return;
                }
                part_rollback_ = PartRollbackContext{part->session.document().document_id,
                    *occurrence, rollback->history_index, rollback->input_body};
            }
        }
    }
    auto prepared_sketch = std::make_shared<zima::sketcher::Sketch>(initial);
    SketchPropertiesDialog::PreviewCallback initial_preview;
    zima::document::Placement initial_placement;
    if (part != nullptr) {
        const auto& history = part->session.document().history;
        const auto owner_container = std::find_if(history.begin(), history.end(),
            [&](const auto& container) {
                return container.id == initial.owner_container_id;
            });
        if (owner_container != history.end()) {
            initial_placement = workspace::sketch_properties_placement(*owner_container);
        }
    } else if (assembly != nullptr) {
        if (const auto* cut = assembly->session.document().find_cut(
                initial.owner_container_id)) {
            initial_placement = workspace::sketch_properties_placement(cut->definition);
        } else if (const auto* container = assembly->session.document().find_sketch_container(initial.owner_container_id)) {
            initial_placement = container->placement;
        } else if (pending_profile_feature_ &&
                   pending_profile_feature_->id == initial.owner_container_id) {
            initial_placement = workspace::sketch_properties_placement(*pending_profile_feature_);
        }
    }
    if (!edit_mode && new_sketch_container) {
        initial_placement = new_sketch_container->placement;
    }
    const auto& constructions = part != nullptr
        ? part->session.document().constructions : assembly->session.document().constructions;
    std::vector<SketchPropertiesDialog::PlaneOption> plane_options;
    for (const auto& object : constructions) {
        if (object.kind != zima::document::ConstructionKind::Plane) continue;
        plane_options.push_back(SketchPropertiesDialog::PlaneOption{
            object.entity_id, QString::fromStdString(object.name)});
    }
    const std::string owner_id = workspace_.active_document_id();
    auto diameter_layout = std::make_shared<std::optional<zima::kernel::DimensionLayout>>();
    if (holes_mode && sketch_feature) if (const auto* layout = zima::kernel::find_dimension_layout(
            part->session.document().dimension_layouts, {sketch_feature->id,"parameter:diameter",{}}))
        *diameter_layout = *layout;
    auto* dialog = new SketchPropertiesDialog(
        initial, initial_placement, edit_mode, std::move(plane_options),
        [this, owner_id, edit_mode, new_sketch_container, sketch_feature, diameter_layout, initial](
            zima::sketcher::Sketch committed,
            zima::document::Placement committed_placement,
            bool enter_sketch) {
            const auto selected_id = committed.id;
            const bool first_empty_entry = enter_sketch && !edit_mode &&
                new_sketch_container.has_value() && !sketch_feature &&
                completely_empty_sketch(committed);
            if (sketch_feature) {
                auto value = *sketch_feature;
                if(!value.sheet_profile_binding.parent_id.empty()) {
                    // This editor owns only the child extent. Its hidden
                    // generic Sketch/placement controls must not rewrite the
                    // generated route frame or the child's authored Sketch.
                    static_cast<void>(workspace::commit_sheet_profile_master_edit(
                        workspace_,kernel_,owner_id,std::move(value),initial));
                    selected_sketch_id_=selected_id;
                    return;
                }
                value.name = committed.name; value.placement = std::move(committed_placement);
                if(value.feature_kind==zima::document::FeatureKind::Flat)
                    static_cast<void>(workspace::commit_flat(workspace_,kernel_,owner_id,std::move(value),std::move(committed)));
                else if(value.feature_kind==zima::document::FeatureKind::Bend)
                    static_cast<void>(workspace::commit_bend(workspace_,kernel_,owner_id,std::move(value),std::move(committed)));
                else if(value.feature_kind==zima::document::FeatureKind::LineBend)
                    static_cast<void>(workspace::commit_line_bend(workspace_,
                        kernel_,owner_id,std::move(value),
                        std::move(committed)));
                else if(value.feature_kind==zima::document::FeatureKind::SheetProfile)
                    static_cast<void>(workspace::commit_sheet_profile(
                        workspace_,kernel_,owner_id,std::move(value),
                        std::move(committed)));
                else static_cast<void>(workspace::commit_holes(workspace_, kernel_, owner_id,
                    std::move(value), std::move(committed), *diameter_layout));
            } else {
                static_cast<void>(workspace::commit_sketch_properties(workspace_, kernel_, owner_id,
                    std::move(committed), std::move(committed_placement), new_sketch_container));
            }
            if (enter_sketch) {
                active_sketch_id_ = selected_id;
                if (first_empty_entry)
                    first_empty_sketch_entry_id_ = selected_id;
                clear_selected_sketch_geometry();
                tree_->clearSelection();
                viewer_->clear_selection();
            }
            selected_sketch_id_ = selected_id;
        }, this);
    dialog->set_reference_document_id(owner_id);
    if(!sketch_feature)dialog->set_pending_sketch_editor([this,dialog,prepared_sketch,edit_mode,retain_creation_scene] {
        // Ordinary Sketches use the same transient editor as owned profiles.
        // Returning with OK updates only Properties; Cancel can retain the
        // exact entry Sketch without replaying or rewriting document history.
        sweep_profile_sketch_draft_=*prepared_sketch;
        retain_sketch_scene_=retain_creation_scene ? std::function<bool()>{[this,retain_creation_scene,id=prepared_sketch->id] {
            return active_sketch_id_==id && retain_creation_scene();
        }} : std::function<bool()>{};
        section_sketch_undo_.clear();section_sketch_redo_.clear();
        embedded_sketch_finished_=[this,guard=QPointer<SketchPropertiesDialog>(dialog)](auto sketch) {
            if(!guard)return;
            viewer_->clear_editing_sketch_mesh();retain_sketch_scene_={};
            properties_dialog_=guard;primitive_reference_dialog_=guard;
            guard->set_pending_sketch(std::move(sketch));guard->show();guard->raise();
        };
        pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
        dialog->set_active_reference_index(std::nullopt);dialog->clear_reference_highlights();
        set_local_origin_selection_mode(false);local_origin_selection_dialog_=nullptr;
        primitive_reference_dialog_=nullptr;viewer_->set_constraint_reference_highlights({},{});
        viewer_->set_feature_preview_owners({});viewer_->set_extent_manipulator(std::nullopt);
        viewer_->set_operation_direction_indicators({});viewer_->set_transient_edges({});
        primitive_origin_preview_mesh_.reset();parameter_dimension_preview_.reset();
        primitive_origin_preview_in_overlay_=false;
        viewer_->set_transient_context_mesh({});viewer_->set_transient_dimensions({});
        dialog->hide();properties_dialog_=nullptr;
        active_sketch_id_=sweep_profile_sketch_draft_->id;selected_sketch_id_=active_sketch_id_;
        if(!edit_mode&&completely_empty_sketch(*sweep_profile_sketch_draft_))first_empty_sketch_entry_id_=active_sketch_id_;
        clear_selected_sketch_geometry();viewer_->clear_selection();tree_->clearSelection();
        preserve_view_on_refresh_=true;refresh_scene();
        align_active_sketch_view(workspace_.open_assembly(workspace_.displayed_document_id())==nullptr);
    });
    if (sketch_feature) {
        const auto edit_owned_sketch=[this, dialog, prepared_sketch,sketch_feature,owner_id,retain_creation_scene](std::optional<std::size_t> stage) {
                const auto* source=workspace_.open_part(owner_id);
                const auto defaults=source?zima::document::sheet_metal_defaults(source->session.document()):zima::document::SheetMetalDefaults{};
                // Enter the owned Sketch in the exact frame currently shown
                // by Properties.  current_values() intentionally returns the
                // authored Sketch definition, while the preview callback has
                // already resolved that definition against the live placement
                // references. Preserve that calculated frame when copying the
                // latest authored values into the embedded editor.
                const auto resolved_origin=prepared_sketch->resolved_origin;
                const auto resolved_x_axis=prepared_sketch->resolved_x_axis;
                const auto resolved_y_axis=prepared_sketch->resolved_y_axis;
                const auto resolved_normal=prepared_sketch->resolved_normal;
                auto pending=dialog->pending_value();
                *prepared_sketch=std::move(pending.first);
                sketch_feature->placement=std::move(pending.second);
                prepared_sketch->resolved_origin=resolved_origin;
                prepared_sketch->resolved_x_axis=resolved_x_axis;
                prepared_sketch->resolved_y_axis=resolved_y_axis;
                prepared_sketch->resolved_normal=resolved_normal;
                if(stage) {
                    try {
                        auto next=*sketch_feature;
                        zima::document::prepare_bend_sketches(next,*prepared_sketch,defaults);
                        *sketch_feature=std::move(next);
                    } catch(const std::exception& error) {
                        state_->setText(QObject::tr(error.what()));
                        // An existing pending Sketch remains editable even
                        // when it cannot yet produce a valid Bend.
                        if(sketch_feature->bend.auxiliary_sketches.at(*stage).empty())return;
                    }
                    sweep_profile_sketch_draft_=zima::sketcher::Sketch::from_serialized(sketch_feature->bend.auxiliary_sketches.at(*stage));
                } else sweep_profile_sketch_draft_ = *prepared_sketch;
                using Finish=std::function<void(zima::sketcher::Sketch)>;
                auto finish=std::make_shared<Finish>();
                *finish=[this,dialog,prepared_sketch,sketch_feature,stage,defaults,retain_creation_scene](auto sketch) {
                    QString sketch_error;
                    if(stage) {
                        try {
                            auto next=*sketch_feature;
                            zima::document::accept_bend_sketch(next,*prepared_sketch,*stage,sketch,defaults);
                            *sketch_feature=std::move(next);
                        } catch(const std::exception& error) {
                            // Preserve the draft in Properties, where the user
                            // can repair it or Cancel. Validation must never
                            // trap an editor whose owning dialog is hidden.
                            sketch_feature->bend.auxiliary_sketches.at(*stage)=sketch.serialized();
                            sketch_error=QObject::tr(error.what());
                        }
                    }
                    viewer_->clear_editing_sketch_mesh();retain_sketch_scene_={};
                    properties_dialog_ = dialog; primitive_reference_dialog_ = dialog;
                    dialog->show(); dialog->raise();
                    // Restore the command input scene first. Publishing the
                    // updated owned-Sketch preview before this refresh used to
                    // erase the cyan result immediately after leaving Sketcher.
                    preserve_view_on_refresh_ = true; refresh_scene({},true,retain_creation_scene);
                    if(stage)dialog->set_pending_bend_parameters(
                        sketch_feature->bend);
                    else dialog->set_pending_sketch(std::move(sketch));
                    if(!sketch_error.isEmpty()) {
                        dialog->set_sketch_error(sketch_error);
                        state_->setText(sketch_error);
                    }
                };
                embedded_sketch_finished_=[finish](auto value){(*finish)(std::move(value));};
                pending_primitive_reference_index_.reset(); primitive_reference_auto_advance_ = false;
                dialog->set_active_reference_index(std::nullopt); dialog->clear_reference_highlights();
                set_local_origin_selection_mode(false); local_origin_selection_dialog_ = nullptr;
                primitive_reference_dialog_ = nullptr;
                viewer_->set_constraint_reference_highlights({}, {});
                viewer_->set_feature_preview_owners({});
                viewer_->set_extent_manipulator(std::nullopt);
                viewer_->set_operation_direction_indicators({});
                viewer_->set_transient_edges({});
                primitive_origin_preview_mesh_.reset(); parameter_dimension_preview_.reset();
                primitive_origin_preview_in_overlay_=false;
                viewer_->set_transient_context_mesh({});viewer_->set_transient_dimensions({});
                dialog->hide(); properties_dialog_ = nullptr;
                active_sketch_id_ = sweep_profile_sketch_draft_->id; selected_sketch_id_ = active_sketch_id_;
                retain_sketch_scene_=retain_creation_scene ? std::function<bool()>{[this,retain_creation_scene,id=active_sketch_id_] {
                    return active_sketch_id_==id && retain_creation_scene();
                }} : std::function<bool()>{};
                clear_selected_sketch_geometry(); viewer_->clear_selection(); tree_->clearSelection();
                preserve_view_on_refresh_ = true; refresh_scene(); align_active_sketch_view();
            };
        const bool child_extent=!sketch_feature->sheet_profile_binding.parent_id.empty();
        if(child_extent) {
            const auto* parent=part->session.document().find_container(sketch_feature->sheet_profile_binding.parent_id);
            if(!parent)return;
            auto parameters=parent->sheet_profile;
            parameters.sheet_attachment=false;
            parameters.width=sketch_feature->sheet_profile_binding.width.value_or(parameters.width);
            const auto original_width=sketch_feature->sheet_profile_binding.width;
            const auto inherited_width=parameters.width;
            dialog->set_sheet_profile_mode(parameters,zima::document::sheet_metal_defaults(part->session.document()),
                sketch_feature->value_locks,[sketch_feature,original_width,inherited_width](auto value) {
                    sketch_feature->sheet_profile_binding.width=value.width==inherited_width?original_width:
                        std::optional<zima::document::FeatureParameters>(std::move(value.width));
                },[]{});
            dialog->set_sheet_profile_child_extent_only();
            const auto route=std::ranges::find(part->session.document().sketches,parent->sheet_profile.sketch_id,
                &zima::sketcher::Sketch::id);
            if(route==part->session.document().sketches.end())return;
            auto frame=std::make_shared<zima::sketcher::Sketch>(*route);
            dialog->set_sheet_profile_target_request([this,dialog,frame] {
                pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
                dialog->set_active_reference_index(std::nullopt);
                sheet_profile_target_dialog_=dialog;sheet_profile_target_frame_=frame;
                tree_->setProperty("commandSelectionActive",true);viewer_->clear_selection();
                apply_sheet_profile_target_selection_contract();
                state_->setText(tr("Vyberte bod, rovinu nebo rovinnou plochu."));
            });
            dialog->set_sheet_profile_target_cancel([this,dialog] {
                if(sheet_profile_target_dialog_==dialog)finish_sheet_profile_target_selection();
            });
        } else if(flat_mode) {
            dialog->set_flat_mode(sketch_feature->flat,zima::document::sheet_metal_defaults(part->session.document()),
                sketch_feature->value_locks,[sketch_feature](auto p){sketch_feature->flat=std::move(p);},
                [edit_owned_sketch]{edit_owned_sketch(std::nullopt);});
            if(!sketch_feature->sheet_profile_binding.parent_id.empty()) {
                const auto* parent=part->session.document().find_container(sketch_feature->sheet_profile_binding.parent_id);
                if(parent&&parent->sheet_profile.master_feature_id!=sketch_feature->id)
                    dialog->set_profile_flat_correction_only();
            }
        } else if(bend_mode) {
            const auto defaults=zima::document::sheet_metal_defaults(part->session.document());
            zima::document::BendingCatalogue catalogue;
            try {catalogue=read_bending_catalogue(application_settings_.resolved_paths.value("Bending"));}
            catch(const std::exception&){dialog->show_submission_error(tr("Cannot read the bending catalogue."));}
            dialog->set_bend_mode(sketch_feature->bend,defaults,
            sketch_feature->value_locks,[sketch_feature](auto p){sketch_feature->bend=std::move(p);},
            [edit_owned_sketch]{edit_owned_sketch(std::nullopt);},[edit_owned_sketch](auto stage){edit_owned_sketch(stage);},
            std::move(catalogue),application_settings_.language,
            part->session.document().sheet_from_body_child_bound(sketch_feature->id));
            if(!sketch_feature->sheet_profile_binding.parent_id.empty()) {
                const auto* parent=part->session.document().find_container(
                    sketch_feature->sheet_profile_binding.parent_id);
                if(parent&&parent->feature_kind==
                        zima::document::FeatureKind::SheetProfile&&
                   parent->sheet_profile.master_feature_id!=sketch_feature->id)
                    dialog->set_profile_bend_correction_only();
            }
            dialog->bend_sketch_mutator=[dialog,sketch_feature,prepared_sketch,defaults](const auto& id,const auto& mutation) {
                auto next=*sketch_feature;zima::document::prepare_bend_sketches(next,*prepared_sketch,defaults);
                for(std::size_t stage=0;stage<2;++stage) {
                    auto sketch=zima::sketcher::Sketch::from_serialized(next.bend.auxiliary_sketches[stage]);
                    if(sketch.id!=id)continue;mutation(sketch);
                    zima::document::accept_bend_sketch(next,*prepared_sketch,stage,std::move(sketch),defaults);
                    *sketch_feature=std::move(next);dialog->set_pending_bend_parameters(sketch_feature->bend);return true;
                }
                return false;
            };
        } else if(line_bend_mode) {
            zima::document::BendingCatalogue catalogue;
            try {catalogue=read_bending_catalogue(application_settings_.resolved_paths.value("Bending"));}
            catch(const std::exception&){dialog->show_submission_error(tr("Cannot read the bending catalogue."));}
            dialog->set_line_bend_mode(sketch_feature->line_bend,
                zima::document::sheet_metal_defaults(
                    part->session.document()),
                sketch_feature->value_locks,
                [sketch_feature](auto value) {
                    sketch_feature->line_bend=std::move(value);
                },[edit_owned_sketch]{edit_owned_sketch(std::nullopt);},
                std::move(catalogue),application_settings_.language);
        } else if(sheet_profile_mode) {
            dialog->set_sheet_profile_mode(sketch_feature->sheet_profile,
                zima::document::sheet_metal_defaults(part->session.document()),
                sketch_feature->value_locks,
                [sketch_feature](auto value) {
                    sketch_feature->sheet_profile=std::move(value);
                },[edit_owned_sketch]{edit_owned_sketch(std::nullopt);});
            dialog->set_sheet_profile_target_request(
                [this,dialog,prepared_sketch] {
                    pending_primitive_reference_index_.reset();
                    primitive_reference_auto_advance_=false;
                    dialog->set_active_reference_index(std::nullopt);
                    sheet_profile_target_dialog_=dialog;
                    sheet_profile_target_frame_=prepared_sketch;
                    tree_->setProperty("commandSelectionActive",true);
                    viewer_->clear_selection();
                    apply_sheet_profile_target_selection_contract();
                    state_->setText(tr(
                        "Vyberte bod, rovinu nebo rovinnou plochu."));
                });
            dialog->set_sheet_profile_target_cancel([this,dialog] {
                if(sheet_profile_target_dialog_==dialog)
                    finish_sheet_profile_target_selection();
            });
        } else dialog->set_holes_mode(sketch_feature->holes.diameter,sketch_feature->value_locks,
            [sketch_feature](double diameter){sketch_feature->holes.diameter=diameter;},[edit_owned_sketch]{edit_owned_sketch(std::nullopt);},
            *diameter_layout,[diameter_layout](auto layout){*diameter_layout=std::move(layout);});
    }
    {
        zima::kernel::ViewerReferenceGeometry reference_geometry;
        if (part != nullptr) {
            const auto* rollback_input=edit_mode&&part_rollback_&&
                    part_rollback_->part_document_id==part->session.document().document_id&&
                    part_rollback_->input_body
                ?&*part_rollback_->input_body:nullptr;
            if (const auto* input = rollback_input?rollback_input:
                    zima::workspace::calculated_operation_input(part->session,
                        edit_mode?initial.owner_container_id:std::string{}))
                reference_geometry = dialog->is_sheet_edge_feature()
                    ? zima::document::sheet_attachment_reference_geometry(input->mesh)
                    : input->mesh.original_references;
            const auto& document = part->session.document();
            append_reference_geometry(reference_geometry,
                document.sketch_placement_reference_geometry(initial.owner_container_id));
            const auto* body = document.body_owner_for_object(initial.owner_container_id.empty()
                ? initial.id : initial.owner_container_id);
            if (!body && new_sketch_container)
                body = document.body_history.find(document.body_history.active_body_id());
            sketch_properties_body_id_ = body ? body->scope.id : std::string{};
            append_reference_geometry(reference_geometry,
                document.origin_viewer_mesh().original_references);
            append_reference_geometry(reference_geometry, document.body_origin_reference_geometry());
            append_reference_geometry(reference_geometry,
                document.construction_viewer_mesh().original_references);
            append_reference_geometry(reference_geometry,
                document.history_origin_reference_geometry_before(
                    initial.owner_container_id));
            if (body) reference_geometry = document.construction_reference_geometry_for(
                body->scope.id, std::move(reference_geometry));
        } else {
            const auto& document = assembly->session.document();
            auto datums=document.origin_viewer_mesh().original_references;
            append_reference_geometry(datums,document.construction_viewer_mesh().original_references);
            // Existing Assembly Sketch Properties consumes the same native
            // source references as creation. A matching published generation
            // already contains that complete, occurrence-local input.
            const auto* published=prepared_active_assembly_references(workspace_,*viewer_,owner_id);
            if (published) {
                const auto& prepared=*published;
                // Reserve the small datum suffix before copying the large
                // source packet, as in the other Assembly feature commands.
                reference_geometry.vertices.reserve(prepared.vertices.size()+datums.vertices.size());
                reference_geometry.triangles.reserve(prepared.triangles.size()+datums.triangles.size());
                reference_geometry.triangle_references.reserve(prepared.triangle_references.size()+datums.triangle_references.size());
                reference_geometry.edges.reserve(prepared.edges.size()+datums.edges.size());
                reference_geometry.points.reserve(prepared.points.size()+datums.points.size());
                reference_geometry.axes.reserve(prepared.axes.size()+datums.axes.size());
                reference_geometry.vertices=prepared.vertices;reference_geometry.triangles=prepared.triangles;
                reference_geometry.triangle_references=prepared.triangle_references;
                reference_geometry.edges=prepared.edges;reference_geometry.points=prepared.points;reference_geometry.axes=prepared.axes;
            }else reference_geometry = document.build_drawing_scene().original_references;
            append_reference_geometry(reference_geometry,std::move(datums));
        }
        set_primitive_reference_geometry(std::move(reference_geometry));
        primitive_reference_dialog_ = dialog;
        primitive_parameter_owner_id_ = initial.owner_container_id.empty() ? initial.id : initial.owner_container_id;
        dialog->borrow_reference_geometry(primitive_reference_geometry_);
        dialog->set_reference_request_callback(
            [this](std::size_t index) {
                start_primitive_reference_selection(index);
            });
        dialog->set_reference_highlights_changed_callback([this, dialog] {
            viewer_->set_constraint_reference_highlights(
                {}, highlighted_reference_edge_keys(*dialog));
        });
        struct SketchOffsetDragState {
            double current_offset{};
            double baseline_offset{};
            zima::sketcher::SketchPlane plane{
                zima::sketcher::SketchPlane::XY};
            bool sheet_profile_reversed{};
            bool baseline_sheet_profile_reversed{};
        };
        auto sketch_offset_drag = std::make_shared<SketchOffsetDragState>();
        viewer_->set_extent_manipulator_callbacks(
            [sketch_offset_drag](const std::string&) {
                sketch_offset_drag->baseline_offset =
                    sketch_offset_drag->current_offset;
                sketch_offset_drag->baseline_sheet_profile_reversed =
                    sketch_offset_drag->sheet_profile_reversed;
            },
            [dialog, sketch_offset_drag](const std::string& key,
                    double coordinate) {
                if (key == "sketch_plane_offset") {
                    const double delta = zima::sketcher::
                        plane_offset_delta_for_normal_displacement(
                            sketch_offset_drag->plane, coordinate);
                    static_cast<void>(dialog->set_inline_parameter_value(
                        "profile_offset",
                        sketch_offset_drag->baseline_offset + delta));
                    return;
                }
                if(key!="side0_length"&&key!="side1_length")return;
                static_cast<void>(dialog->set_sheet_profile_signed_length(
                    key=="side0_length"?0u:1u,coordinate,
                    sketch_offset_drag->baseline_sheet_profile_reversed));
            }, [] {});
        const auto sheet_defaults=part?zima::document::sheet_metal_defaults(part->session.document()):zima::document::SheetMetalDefaults{};
        auto flat_profile_seeded=std::make_shared<bool>(false);
        initial_preview=[this, dialog, part, edit_mode, retain_creation_scene,
                flat_profile_seeded, owner_id, sketch_offset_drag,
                prepared_sketch, sketch_feature, sheet_defaults, initial](
                const zima::sketcher::Sketch& sketch,
                const zima::document::Placement& pending_placement) {
            std::optional<kernel::ViewerReferenceGeometry> placement_subset;
            if (!sketch_feature) placement_subset=document::PlacementReferenceGeometryIndex(
                primitive_placement_geometry(),pending_placement.references).select(pending_placement.references);
            const auto& placement_geometry=placement_subset?*placement_subset:primitive_placement_geometry();
            auto placement = pending_placement;
            // Consume the dialog's complete FRONT/TOP contract, just as the
            // committed document does. A preview-only first-plane override
            // used to discard TOP, release RY and rotate the prepared Sketch
            // when Properties was refreshed after returning from Sketcher.
            zima::kernel::Vec3 base_rotation;
            bool orientation_from_reference = false;
            const bool placement_valid = zima::document::resolve_placement(
                placement, placement_geometry, &base_rotation,
                &orientation_from_reference);
            const auto state = zima::document::point_constraint_state(
                placement.references, placement_geometry, {placement.x,placement.y,placement.z});
            primitive_translation_dof_ = state.remaining_dof;
            if (primitive_reference_dialog_ != nullptr) {
                primitive_reference_dialog_->set_translation_constraint_state(
                    state, {placement.x, placement.y, placement.z});
                primitive_reference_dialog_->set_rotation_constraint_state(
                    zima::document::orientation_constraint_state(
                        placement.references, placement_geometry, true,
                        {placement.x, placement.y, placement.z}));
                primitive_reference_dialog_->set_orientation_base_rotation(
                    base_rotation, orientation_from_reference);
                primitive_reference_dialog_->set_resolved_rotation(
                    {placement.rotation_x, placement.rotation_y,
                     placement.rotation_z},
                    placement_valid);
            }
            // Preview the Sketch in the final container frame. Placement
            // FRONT/BACK and ROTATE are modeling-frame controls here, so the
            // white Sketch wire must follow them live just like an owned
            // Extrusion/Revolution profile does.
            const auto& geometric_placement = placement;

            auto plane = zima::document::PartDocument::create_construction(
                zima::document::ConstructionKind::Plane);
            if (!sketch.owner_container_id.empty()) {
                plane.id = sketch.owner_container_id;
                plane.entity_id = plane.id + ":entity";
                plane.entity_parent_id = plane.id;
                plane.container_origin =
                    zima::document::create_container_origin(plane.id);
            }
            plane.name = sketch.name;
            plane.origin = {geometric_placement.x, geometric_placement.y,
                            geometric_placement.z};
            plane.rotation = {geometric_placement.rotation_x,
                geometric_placement.rotation_y, geometric_placement.rotation_z};
            plane.absolute_rotation = {geometric_placement.absolute_rotation_x,
                geometric_placement.absolute_rotation_y,
                geometric_placement.absolute_rotation_z};
            plane.orientation_back = false;
            plane.orientation_quarter_turns = 0;
            plane.base_plane = sketch.plane == zima::sketcher::SketchPlane::XY
                ? zima::document::LocalDatumPlane::XY
                : sketch.plane == zima::sketcher::SketchPlane::XZ
                    ? zima::document::LocalDatumPlane::XZ
                    : zima::document::LocalDatumPlane::YZ;
            plane.offset = sketch.plane_offset;
            plane.reference_valid = true;
            zima::document::PartDocument preview_document;
            preview_document.document_id=owner_id;
            preview_document.constructions.push_back(plane);
            if (!sketch.owner_container_id.empty()) {
                auto preview_container =
                    sketch_feature && (sketch_feature->feature_kind == zima::document::FeatureKind::Bend||
                        sketch_feature->feature_kind == zima::document::FeatureKind::LineBend||
                        sketch_feature->feature_kind == zima::document::FeatureKind::Flat||
                        sketch_feature->feature_kind == zima::document::FeatureKind::SheetProfile)
                    ? *sketch_feature : zima::document::PartDocument::create_sketch_container();
                preview_container.id = sketch.owner_container_id;
                preview_container.placement = geometric_placement;
                preview_document.history.push_back(std::move(preview_container));
            }
            preview_document.sketches.push_back(sketch);
            preview_document.resolve_constructions(placement_geometry);
            auto& resolved_sketch = preview_document.sketches.front();
            // The dialog's already-resolved placement is authoritative for
            // the live preview. A second solve inside preview_document may
            // use a different transient reference set and must not move the
            // visible local Origin away from the X/Y/Z values shown to the
            // user.
            resolved_sketch.resolved_origin = {
                geometric_placement.x + resolved_sketch.resolved_normal.x *
                    resolved_sketch.plane_offset,
                geometric_placement.y + resolved_sketch.resolved_normal.y *
                    resolved_sketch.plane_offset,
                geometric_placement.z + resolved_sketch.resolved_normal.z *
                    resolved_sketch.plane_offset};
            static_cast<void>(resolved_sketch.refresh_external_references({},primitive_reference_geometry_,true));
            if(!edit_mode&&!*flat_profile_seeded&&sketch_feature&&sketch_feature->feature_kind==zima::document::FeatureKind::Flat&&
                sketch_feature->flat.sheet_attachment&&placement_valid&&
                workspace::initialize_attached_flat_profile(resolved_sketch)) {
                // Store only the transient draft. Its next ordinary preview
                // consumes the seeded profile; no calculation or Undo entry.
                *flat_profile_seeded=true;dialog->set_pending_sketch(resolved_sketch);return;
            }
            *prepared_sketch = resolved_sketch;
            // The embedded editor opens before OK. Keep its display Origin in
            // the same resolved frame as the draft, without touching history.
            if (!sketch_feature && tree_edit_dialog_ == dialog && tree_edit_sketch_container_ &&
                tree_edit_sketch_container_->id == sketch.owner_container_id)
                tree_edit_sketch_container_->placement = geometric_placement;
            // A Bend draft has no meaningful wire until its attachment frame
            // is defined. Two independent manual references can fix rotation
            // while leaving the station along the edge available for editing.
            if(sketch_feature&&sketch_feature->feature_kind==zima::document::FeatureKind::Bend&&
                (!placement_valid||placement.references.size()<2||
                 zima::document::orientation_constraint_state(placement.references,
                     primitive_reference_geometry_,true,{placement.x,placement.y,placement.z}).remaining_dof!=0)) {
                primitive_origin_preview_mesh_.reset();
                primitive_origin_preview_in_overlay_=false;
                viewer_->set_transient_context_mesh({});viewer_->set_transient_dimensions({});
                viewer_->set_transient_edges({});
                viewer_->set_extent_manipulator(std::nullopt);
                viewer_->set_feature_preview_owners({});
                preserve_view_on_refresh_=true;
                refresh_scene({},true,retain_creation_scene);
                return;
            }
            // The cyan rectangle represents the actual (possibly offset)
            // Sketch work plane, including an explicitly selected local plane.
            // Build this display-only Plane from the resolved Sketch frame so the rectangle,
            // offset point and the plane opened by SKETCH are identical.
            auto& resolved_plane = preview_document.constructions.front();
            const auto axes = zima::document::sketch_container_frame_axes(resolved_sketch);
            const auto resolved_rotation = euler_degrees_from_frame_columns(
                axes[0], axes[1], axes[2]);
            resolved_plane.base_plane = resolved_sketch.plane == zima::sketcher::SketchPlane::XY
                ? zima::document::LocalDatumPlane::XY : resolved_sketch.plane == zima::sketcher::SketchPlane::XZ
                ? zima::document::LocalDatumPlane::XZ : zima::document::LocalDatumPlane::YZ;
            resolved_plane.rotation = resolved_rotation;
            resolved_plane.absolute_rotation = resolved_rotation;
            resolved_plane.direction = resolved_sketch.resolved_normal;
            resolved_plane.entity_origin = resolved_sketch.resolved_origin;
            resolved_plane.origin = {
                resolved_sketch.resolved_origin.x -
                    resolved_sketch.resolved_normal.x * resolved_sketch.plane_offset,
                resolved_sketch.resolved_origin.y -
                    resolved_sketch.resolved_normal.y * resolved_sketch.plane_offset,
                resolved_sketch.resolved_origin.z -
                    resolved_sketch.resolved_normal.z * resolved_sketch.plane_offset};
            resolved_plane.reference_valid = true;
            primitive_origin_preview_mesh_ =
                preview_document.construction_viewer_mesh(plane.id);
            if(sketch_feature) {
                auto marker=zima::document::container_origin_marker(*sketch_feature,true);
                marker.position=resolved_sketch.resolved_origin;
                auto& points=primitive_origin_preview_mesh_->points;
                const auto existing=std::ranges::find_if(points,[&](const auto& point) {
                    return point.reference.owner_id==marker.reference.owner_id &&
                        point.reference.semantic_key==marker.reference.semantic_key;
                });
                if(existing==points.end())points.push_back(std::move(marker));
                else *existing=std::move(marker);
            }
            // Placement dimensions belong to the Sketch Properties
            // interaction and must therefore be present even for a brand-new
            // Sketch whose owning container is not in the real document yet.
            // Keeping them in this transient mesh also gives the SKETCH
            // transition a clean boundary: destroying the properties dialog
            // removes the complete parameter preview before Sketcher opens.
            if (!sketch.owner_container_id.empty()) {
                auto placement_dimensions =
                    zima::document::container_placement_dimensions(
                        sketch.owner_container_id, geometric_placement,
                        placement_geometry);
                append_nonzero_parameter_dimensions(
                    primitive_origin_preview_mesh_->dimensions,
                    std::move(placement_dimensions));
            }
            sketch_offset_drag->current_offset =
                resolved_sketch.plane_offset;
            sketch_offset_drag->plane = resolved_sketch.plane;
            const zima::viewer::ExtentManipulator offset_manipulator{
                "sketch_plane_offset", {}, resolved_sketch.resolved_origin,
                resolved_sketch.resolved_normal, 0.0, true, true};
            if (std::abs(resolved_sketch.plane_offset) > 1.0e-12) {
                const auto start = resolved_sketch.resolved_origin;
                const auto normal = resolved_sketch.resolved_normal;
                const auto base = zima::kernel::Vec3{
                    start.x - normal.x * resolved_sketch.plane_offset,
                    start.y - normal.y * resolved_sketch.plane_offset,
                    start.z - normal.z * resolved_sketch.plane_offset};
                const auto front = resolved_sketch.resolved_x_axis;
                constexpr double witness_length = 8.0;
                zima::kernel::ViewerDimension offset_dimension{
                    base, start,
                    {base.x + front.x * witness_length,
                     base.y + front.y * witness_length,
                     base.z + front.z * witness_length},
                    {start.x + front.x * witness_length,
                     start.y + front.y * witness_length,
                     start.z + front.z * witness_length},
                    resolved_sketch.plane_offset,
                    {sketch.owner_container_id,
                     "parameter:profile_offset", {}}, {}};
                offset_dimension.plane_normal = {
                    normal.y * front.z - normal.z * front.y,
                    normal.z * front.x - normal.x * front.z,
                    normal.x * front.y - normal.y * front.x};
                primitive_origin_preview_mesh_->dimensions.push_back(
                    std::move(offset_dimension));
            }
            // A standalone Sketch container remains visible while its
            // Properties window is open. Only suppress Sketcher's infinite
            // working X/Y cross here; removing the complete viewer_mesh()
            // also removed the actual white sketch curves. Extrusion and
            // Revolution own separate internal sketches and continue to
            // control their normal-view visibility through their history
            // container contract.
            auto sketch_preview = preview_document.sketches.front().viewer_mesh();
            sketch_preview.axes.clear();
            remove_sketch_computation_points(sketch_preview);
            append_mesh(*primitive_origin_preview_mesh_, std::move(sketch_preview));
            sketch_properties_preview_id_ = sketch.id;
            viewer_->set_feature_preview_owners(
                {plane.entity_id, sketch.id});
            zima::kernel::ViewerMesh drilling_preview;
            std::optional<FeatureViewCues> sheet_profile_cues;
            if (sketch_feature) {
                try {
                    drilling_preview = sketch_feature->feature_kind==zima::document::FeatureKind::SheetProfile
                        ?[&] {
                            zima::kernel::ViewerMesh result;
                            const auto* source=workspace_.open_part(owner_id);
                            if(!source)throw std::invalid_argument(
                                "Sheet Profile preview requires an open Part.");
                            auto profile=*sketch_feature;
                            profile.placement=geometric_placement;
                            const auto prepared=workspace::prepare_sheet_profile(
                                source->session.document(),std::move(profile),
                                resolved_sketch,primitive_reference_geometry_);
                            const auto defaults=zima::document::sheet_metal_defaults(
                                prepared.document);
                            for(const auto& id:prepared.logical_children) {
                                const auto* child=prepared.document.find_container(id);
                                if(!child)throw std::logic_error(
                                    "Sheet Profile preview child is missing.");
                                const auto& sketch_id=child->feature_kind==
                                        zima::document::FeatureKind::Bend
                                    ?child->bend.sketch_id:child->flat.sketch_id;
                                const auto child_sketch=std::ranges::find(
                                    prepared.document.sketches,sketch_id,
                                    &zima::sketcher::Sketch::id);
                                if(child_sketch==prepared.document.sketches.end())
                                    throw std::logic_error(
                                        "Sheet Profile preview Sketch is missing.");
                                append_mesh(result,child->feature_kind==
                                        zima::document::FeatureKind::Bend
                                    ?zima::document::bend_preview(
                                        *child,*child_sketch,defaults)
                                    :zima::document::flat_preview(
                                        *child,*child_sketch,defaults));
                            }
                            return result;
                        }()
                        :!sketch_feature->sheet_profile_binding.parent_id.empty()
                        ?[&] {
                            const auto prepared=workspace::prepare_sheet_profile_master_edit(part->session.document(),
                                *sketch_feature,initial,primitive_reference_geometry_);
                            const auto* child=prepared.document.find_container(sketch_feature->id);
                            const auto& sketch_id=child->feature_kind==zima::document::FeatureKind::Bend
                                ?child->bend.sketch_id:child->flat.sketch_id;
                            const auto child_sketch=std::ranges::find(prepared.document.sketches,sketch_id,&zima::sketcher::Sketch::id);
                            return child->feature_kind==zima::document::FeatureKind::Bend
                                ?zima::document::bend_preview(*child,*child_sketch,sheet_defaults)
                                :zima::document::flat_preview(*child,*child_sketch,sheet_defaults);
                        }()
                        :sketch_feature->feature_kind==zima::document::FeatureKind::Flat
                        ?zima::document::flat_preview(*sketch_feature,resolved_sketch,sheet_defaults)
                        :sketch_feature->feature_kind==zima::document::FeatureKind::Bend
                        ?zima::document::bend_preview(*sketch_feature,resolved_sketch,sheet_defaults)
                        :sketch_feature->feature_kind==zima::document::FeatureKind::LineBend
                        ?[&] {
                            const auto* input=part?
                                zima::workspace::calculated_operation_input(
                                    part->session,edit_mode?
                                        sketch_feature->id:std::string{}):
                                nullptr;
                            if(!input)return zima::kernel::ViewerMesh{};
                            // A new Line Bend receives its persisted segment
                            // identity only when OK commits the feature.  The
                            // live preview must nevertheless follow the one
                            // ordinary segment currently authored in its
                            // draft Sketch (and a replacement segment while
                            // editing), without mutating the stored draft.
                            auto preview_feature=*sketch_feature;
                            const auto segment=std::ranges::find_if(
                                resolved_sketch.segments,[](const auto& value) {
                                    return !value.construction;
                                });
                            if(segment!=resolved_sketch.segments.end())
                                preview_feature.line_bend.segment_id=segment->id;
                            return zima::document::line_bend_preview(
                                preview_feature,resolved_sketch,sheet_defaults,
                                input->mesh);
                        }()
                        :sketch_feature->feature_kind==zima::document::FeatureKind::Holes
                        ?zima::document::holes_preview(*sketch_feature, resolved_sketch)
                        :zima::kernel::ViewerMesh{};
                    primitive_origin_preview_mesh_->axes.insert(
                        primitive_origin_preview_mesh_->axes.end(),
                        drilling_preview.axes.begin(), drilling_preview.axes.end());
                    primitive_origin_preview_mesh_->dimensions.insert(
                        primitive_origin_preview_mesh_->dimensions.end(),
                        drilling_preview.dimensions.begin(), drilling_preview.dimensions.end());
                } catch (const std::exception&) {
                    // Empty or incomplete drafts have no drilling preview.
                    // OK retains the normal feature validation and message.
                }
            }
            if(sketch_feature&&sketch_feature->feature_kind==
                    zima::document::FeatureKind::SheetProfile&&
                    (!sketch_feature->sheet_profile.sheet_attachment||
                     zima::document::sheet_attachment_at_midpoint(sketch_feature->placement.references))) {
                auto extent=*sketch_feature;
                extent.feature_kind=zima::document::FeatureKind::Feature;
                extent.feature=sketch_feature->sheet_profile.width;
                sheet_profile_cues=feature_view_cues(extent,resolved_sketch);
                primitive_origin_preview_mesh_->dimensions.insert(
                    primitive_origin_preview_mesh_->dimensions.end(),
                    sheet_profile_cues->dimensions.dimensions.begin(),
                    sheet_profile_cues->dimensions.dimensions.end());
            }
            preserve_view_on_refresh_ = true;
            primitive_origin_preview_in_overlay_=retain_creation_scene && retain_creation_scene();
            if (!primitive_origin_preview_in_overlay_) viewer_->set_transient_context_mesh({});
            refresh_scene({},true,retain_creation_scene);
            if (primitive_origin_preview_in_overlay_ && retain_creation_scene && retain_creation_scene()) {
                viewer_->set_transient_context_mesh(primitive_origin_preview_mesh_.value_or(kernel::ViewerMesh{}));
                if (primitive_origin_preview_mesh_) {
                    auto dimensions=primitive_origin_preview_mesh_->dimensions;
                    localize_parameter_value_labels(dimensions,[this](const char* label){return tr(label);});
                    for(auto& dimension:dimensions)
                        dimension.reference.instance_path=workspace_.active_occurrence_path();
                    viewer_->set_transient_dimensions(std::move(dimensions));
                }
                // Complete the same retained-preview handshake as other
                // placement consumers. Reference confirmation must not publish
                // the unchanged Assembly again after this synchronous preview.
                ++primitive_retained_preview_generation_;
            }
            if (sketch_feature) viewer_->set_transient_edges(std::move(drilling_preview.edges));
            if(sheet_profile_cues) {
                sketch_offset_drag->sheet_profile_reversed=
                    sketch_feature->sheet_profile.width.reversed_sides;
                viewer_->set_extent_manipulators(
                    std::move(sheet_profile_cues->handles));
                viewer_->set_operation_direction_indicators(
                    std::move(sheet_profile_cues->directions));
            } else if(sketch_feature&&(sketch_feature->feature_kind==zima::document::FeatureKind::Flat||
                sketch_feature->feature_kind==zima::document::FeatureKind::Bend||
                sketch_feature->feature_kind==zima::document::FeatureKind::LineBend||
                sketch_feature->feature_kind==zima::document::FeatureKind::SheetProfile))
                {viewer_->set_extent_manipulator(std::nullopt);
                 viewer_->set_operation_direction_indicators({});}
            else {viewer_->set_extent_manipulator(offset_manipulator);
                  viewer_->set_operation_direction_indicators({});}
            if (!pending_primitive_reference_index_) {
                set_primitive_properties_dimension_selection();
            }
        };
    }
    properties_dialog_ = dialog;
    track_tree_edit(dialog);
    if (tree_edit_dialog_ == dialog) {
        tree_edit_sketch_container_ = sketch_feature?std::optional{*sketch_feature}:new_sketch_container;
        if (!tree_edit_sketch_container_ && part) {
            if (const auto* owner = part->session.document().find_container(dialog->pending_value().first.owner_container_id))
                tree_edit_sketch_container_ = *owner;
        }
        if (!tree_edit_sketch_container_ && assembly) {
            if (const auto* owner = assembly->session.document().find_sketch_container(dialog->pending_value().first.owner_container_id))
                tree_edit_sketch_container_ = *owner;
        }
    }

    connect(dialog, &QObject::destroyed, this, [this, sketch_feature, retain_creation_scene] {
        viewer_->clear_editing_sketch_mesh();retain_sketch_scene_={};
        if (primitive_origin_preview_in_overlay_) {
            viewer_->set_transient_context_mesh({});viewer_->set_transient_dimensions({});
            primitive_origin_preview_in_overlay_=false;
        }
        // An ordinary Sketch keeps its input boundary during Sketcher entry.
        // Cancel/OK without entry retires it just like other Properties edits.
        if (sketch_feature || active_sketch_id_.empty()) {
            part_rollback_.reset();
            properties_dialog_instance_path_.clear();
        }
        if (sketch_feature) {
            sweep_profile_sketch_draft_.reset(); embedded_sketch_finished_ = {};
            // Retire this feature's editing dimensions before rebuilding the
            // normal scene, otherwise its saved auxiliary Sketches add them
            // back immediately after the preview is removed.
            construction_dimension_object_id_.clear();
            parameter_dimension_preview_.reset();
            viewer_->set_transient_dimensions({});
        }
        properties_dialog_ = nullptr;
        sheet_profile_target_dialog_=nullptr;
        sheet_profile_target_frame_.reset();
        primitive_reference_dialog_ = nullptr;
        primitive_parameter_owner_id_.clear();
        pending_primitive_reference_index_.reset();
        primitive_reference_auto_advance_ = false;
        set_primitive_reference_geometry({});
        primitive_translation_dof_ = 3;
        tree_->setProperty("commandSelectionActive", false);
        viewer_->set_candidate_filter({});
        viewer_->set_selection_contract({});
        viewer_->set_constraint_reference_highlights({}, {});
        viewer_->set_feature_preview_owners({});
        viewer_->set_transient_edges({});
        viewer_->set_extent_manipulator(std::nullopt);
        viewer_->set_operation_direction_indicators({});
        viewer_->set_extent_manipulator_callbacks({}, {}, {});
        primitive_origin_preview_mesh_.reset();
        sketch_properties_preview_id_.clear();
        sketch_properties_body_id_.clear();
        refresh_tabs();
        preserve_view_on_refresh_=true;
        refresh_scene({},true,retain_creation_scene);
        if (!active_sketch_id_.empty()) {
            // The final dialog-teardown refresh can restore the cyan
            // Container confirmation which opened Properties. Clear after
            // that refresh so Sketcher always starts with bare geometry.
            clear_selected_sketch_geometry();
            tree_->clearSelection();
            viewer_->clear_selection();
            // Entering a component Sketch keeps the Assembly's zoom and pan.
            // Standalone Part entry still fits its editing subject; the
            // explicit normal-view action remains available for a fresh fit.
            const bool fit_part_view=
                workspace_.open_assembly(workspace_.displayed_document_id())==nullptr;
            const auto entered_sketch_id=active_sketch_id_;
            align_active_sketch_view(fit_part_view);
            if(fit_part_view)QTimer::singleShot(0,this,
                [this,entered_sketch_id] {
                    // Removing the internal Properties subwindow can resize
                    // the document view after the immediate fit above. Refit
                    // once the layout is settled so the Sketch origin remains
                    // centered and monitor-scale entry remains exact.
                    if(active_sketch_id_==entered_sketch_id)
                        align_active_sketch_view();
                });
        }
    });
    dialog->show();
    preserve_view_on_refresh_ = true;
    // Install the first preview only after the dialog and Tree edit context
    // are complete. Its refresh initializes the whole command once; publishing
    // it earlier required a second identical source/UI refresh here.
    if(initial_preview)dialog->set_preview_callback(std::move(initial_preview));
    else refresh_scene({},true,retain_creation_scene);
    const auto first = dialog->first_empty_position_index();
    if (first < 3) {
        start_primitive_reference_selection(first, true);
    } else {
        set_primitive_properties_dimension_selection();
    }
}

void AssemblyWorkspaceWindow::show_sketch_equation(const std::string& id) {
    const auto* sketch=active_sketch();
    if(properties_dialog_||!sketch||sketch_bspline_active_)return;
    auto initial=wankel_equation();
    if(!id.empty()) {
        auto it=std::ranges::find(sketch->bsplines,id,&sketcher::SketchBSpline::id);
        if(it==sketch->bsplines.end()||!it->equation)return;
        initial=*it->equation;
    }
    auto* dialog=new EquationCurveDialog(this,initial,[this,id,initial,owner=sketch->id](const auto& value) {
        if(!id.empty()&&initial==value)return;
        if(owner!=active_sketch_id_||!mutate_active_sketch([&](auto& pending) {
            sketcher::set_equation(pending,id,value);
        }))throw std::runtime_error("Sketch no longer exists");
    },false,application_settings_.translations,application_settings_.resolved_paths.value("SketchEquations"));
    properties_dialog_=dialog;
    connect(dialog,&QObject::destroyed,this,[this] {
        properties_dialog_=nullptr;
        preserve_view_on_refresh_=true;
        refresh_tabs();
        refresh_scene();
    });
    dialog->show();
}

void AssemblyWorkspaceWindow::edit_spline_handle(const std::string& id,const std::string& point) {
    const auto* s=active_sketch();
    if(properties_dialog_||!s||sketch_bspline_active_||s->bspline_properties_read_only(id))return;
    auto it=std::ranges::find(s->bsplines,id,&sketcher::SketchBSpline::id);
    if(it==s->bsplines.end()||!it->interpolating||
        std::ranges::find(it->control_point_ids,point)==it->control_point_ids.end())return;
    if(sketcher::has_circular_spline_tangent(*s,id,point))return;
    auto* dialog=new SketchTangentDialog(this,*s,*it,point,[this,id,point,owner=s->id](auto handle) {
        if(owner!=active_sketch_id_||!mutate_active_sketch([&](auto& pending) {
            sketcher::set_spline_handle(pending,id,point,handle);
        }))throw std::runtime_error("Sketch no longer exists");
    },*viewer_,[this](auto o,auto d){return active_part_local_ray(o,d);});
    properties_dialog_=dialog;
    connect(dialog,&QObject::destroyed,this,[this] {
        properties_dialog_=nullptr;
        preserve_view_on_refresh_=true;
        refresh_tabs();
        refresh_scene();
    });
    dialog->show();
}

void AssemblyWorkspaceWindow::show_sketch_bspline_properties(
    const std::string& sketch_id, const std::string& bspline_id) {
    if (properties_dialog_ != nullptr || sketch_bspline_active_) return;
    if(const auto* sketch=active_sketch();sketch && sketch->find_offset(bspline_id)){show_sketch_offset_properties(bspline_id);return;}
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const auto spline = std::find_if(sketch->bsplines.begin(), sketch->bsplines.end(),
        [&](const auto& value) { return value.id == bspline_id; });
    if (spline == sketch->bsplines.end()) return;
    if (spline->equation) {show_sketch_equation(bspline_id);return;}
    std::vector<std::array<double, 2>> points;
    points.reserve(spline->control_point_ids.size());
    for (const auto& point_id : spline->control_point_ids) {
        const auto* point = sketch->find_point(point_id);
        if (point == nullptr) return;
        points.push_back({point->x, point->y});
    }
    auto* dialog = new SketchBSplinePropertiesDialog(
        spline->degree, spline->closed, std::move(points),
        [this, sketch_id, bspline_id](
            unsigned degree, bool closed,
            const std::vector<std::array<double, 2>>& values) {
            if (active_sketch_id_ != sketch_id ||
                !mutate_active_sketch([&](auto& target_sketch) {
                    target_sketch.edit_bspline_properties(bspline_id, degree, closed, values);
                })) throw std::runtime_error("Sketch no longer exists");
        }, this);
    if (!spline->knots.empty()) {
        dialog->set_exact_geometry(sketch->bspline_properties_read_only(bspline_id));
    }
    dialog->set_preview(*sketch,*spline);
    if(!spline->interpolating)viewer_->set_editing_control_polygon("bspline:"+bspline_id);
    properties_dialog_ = dialog;
    connect(dialog, &QObject::destroyed, this, [this] {
        viewer_->set_editing_control_polygon({});
        properties_dialog_ = nullptr;
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
    });
    dialog->show();
}

void AssemblyWorkspaceWindow::show_sketch_text_properties(
    const std::string& sketch_id, const std::string& text_id) {
    if (properties_dialog_ != nullptr || sketch_id.empty() ||
        sketch_id != active_sketch_id_) return;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;

    const bool edit_mode = !text_id.empty();
    zima::sketcher::SketchText initial;
    std::optional<std::array<double, 2>> anchor;
    if (edit_mode) {
        const auto text = std::find_if(sketch->texts.begin(), sketch->texts.end(),
            [&](const auto& value) { return value.id == text_id; });
        if (text == sketch->texts.end()) return;
        initial = *text;
        anchor = std::array{text->anchor_x, text->anchor_y};
    } else {
        initial = zima::sketcher::Sketch::create_text();
        if(sketch->drawing_template){initial.flipped=true;initial.height=2.5;initial.modeling_geometry=false;}
        if(symbol_document_sketch()){initial.height=2.5;initial.modeling_geometry=false;initial.color=zima::sketcher::SketchTextColor::White;}
    }

    cancel_sketch_segment();
    sketch_text_active_ = true;
    set_sketch_placement_selection_contract();
    editing_sketch_text_id_ = text_id;
    selected_sketch_segment_id_.clear();
    selected_sketch_circle_id_.clear();
    selected_sketch_arc_id_.clear();
    selected_sketch_ellipse_id_.clear();
    selected_sketch_elliptical_arc_id_.clear();
    selected_sketch_bspline_id_.clear();
    selected_sketch_text_id_.clear();
    selected_sketch_point_id_.clear();
    selected_sketch_external_reference_id_.clear();
    selected_sketch_geometry_ids_.clear();
    selected_sketch_text_id_ = text_id;

    auto action_settings=sketch->drawing_template && sketch->drawing_template->kind=="title_block"
        ? std::optional{sketch->drawing_template->sections.contains("TextAction."+initial.id)?sketch->drawing_template->sections.at("TextAction."+initial.id):std::map<std::string,std::string>{}}
        : std::nullopt;
    if(symbol_document_sketch()) {
        action_settings=std::map<std::string,std::string>{};
        const auto definition=workspace::edited_symbol_definition(workspace_,workspace_.active_document_id());
        for(const auto& [key,field]:definition.fields)if(field.sketch_id==sketch_id&&field.text_id==initial.id) {
            QJsonArray choices;for(const auto& choice:field.choices)choices.append(QString::fromStdString(choice));
            *action_settings={{"kind",field.choices.empty()?"none":"list"},
                {"choices",QJsonDocument(choices).toJson(QJsonDocument::Compact).toStdString()},
                {"allow_custom",field.allow_custom?"yes":"no"}};
        }
    }
    auto* dialog = new SketchTextPropertiesDialog(
        std::move(initial), anchor,
        [this, sketch_id](
            const std::optional<zima::sketcher::SketchText>& preview) {
            if (!preview) {
                viewer_->set_transient_edges({});
                return;
            }
            const auto* target_sketch = active_sketch();
            if (target_sketch == nullptr || target_sketch->id != sketch_id) return;
            viewer_->set_transient_edges(
                sketch_text_preview_edges(*target_sketch, *preview));
        },
        [this, sketch_id, edit_mode](
            zima::sketcher::SketchText committed) {
            const std::string committed_id = committed.id;
            const auto field_action=sketch_text_dialog_->field_action();
            if(symbol_document_sketch()) {
                if(active_sketch_id_!=sketch_id)throw std::runtime_error("Sketch no longer exists");
                const auto id=workspace_.active_document_id();
                auto definition=workspace::edited_symbol_definition(workspace_,id);
                auto& target=*std::ranges::find(definition.sketches,sketch_id,&sketcher::Sketch::id);
                auto field=std::ranges::find_if(definition.fields,[&](const auto& item){return item.second.sketch_id==sketch_id&&item.second.text_id==committed_id;});
                if(!field_action.empty()||field!=definition.fields.end()) {
                    if(field==definition.fields.end()) {
                        auto key=committed.value.empty()?committed.id:committed.value;const auto base=key;int n=2;
                        while(definition.fields.contains(key))key=base+" "+std::to_string(n++);
                        field=definition.fields.emplace(key,symbols::TextField{sketch_id,committed_id,{},true}).first;
                    }
                    auto& settings=field->second;settings.choices.clear();settings.allow_custom=true;
                    if(!field_action.empty()) {
                        for(const auto& choice:QJsonDocument::fromJson(QByteArray::fromStdString(field_action.at("choices"))).array())settings.choices.push_back(choice.toString().toStdString());
                        settings.allow_custom=field_action.at("allow_custom")=="yes";
                    }
                    if(!settings.allow_custom&&std::ranges::find(settings.choices,committed.value)==settings.choices.end())
                        throw std::runtime_error(tr("Výchozí text musí být jednou z povolených možností.").toStdString());
                    for(auto& [key,row]:definition.variants)if(row.text_values.contains(field->first)&&!settings.allow_custom&&
                        std::ranges::find(settings.choices,row.text_values.at(field->first))==settings.choices.end())
                        throw std::runtime_error(tr("Seznam musí obsahovat také hodnoty použité ve variantách.").toStdString());
                }
                if(edit_mode)target.update_text(std::move(committed));else target.add_text(std::move(committed));
                workspace::store_symbol_definition(workspace_,id,definition);selected_sketch_text_id_=committed_id;return;
            }
            if (active_sketch_id_ != sketch_id ||
                !mutate_active_sketch([&](auto& target_sketch) {
                    if(target_sketch.drawing_template) {
                        const auto key="TextAction."+committed_id;
                        if(field_action.empty())target_sketch.drawing_template->sections.erase(key);
                        else target_sketch.drawing_template->sections[key]=field_action;
                    }
                    if (edit_mode) target_sketch.update_text(std::move(committed));
                    else target_sketch.add_text(std::move(committed));
                })) throw std::runtime_error("Sketch no longer exists");
            selected_sketch_text_id_ = committed_id;
            state_->setText(edit_mode
                ? tr("Text skici byl upraven jako jedna revize.")
                : tr("Text skici byl vytvořen jako jedna revize."));
        }, this, true, false,
        action_settings,symbol_document_sketch()!=nullptr,sketch->drawing_template.has_value());
    properties_dialog_ = dialog;
    sketch_text_dialog_ = dialog;
    connect(dialog, &QObject::destroyed, this, [this, dialog] {
        if (properties_dialog_ == dialog) properties_dialog_ = nullptr;
        if (sketch_text_dialog_ == dialog) sketch_text_dialog_ = nullptr;
        sketch_text_active_ = false;
        editing_sketch_text_id_.clear();
        clear_completed_sketch_interaction();
        preserve_view_on_refresh_ = true;
        refresh_tabs();
        refresh_scene();
    });
    preserve_view_on_refresh_ = true;
    refresh_scene();
    dialog->show();
    state_->setText(edit_mode
        ? tr("Upravte text; OK změnu uloží a Cancel obnoví původní stav.")
        : tr("Text skici: klikněte na polohu, potom potvrďte OK."));
}

} // namespace zima::app
