#include <zima/workspace/inserted_stock.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/sheet_revolution_direction.hpp>
#include <zima/workspace/part_block.hpp>
#include <zima/document/centre_holes.hpp>
#include <QDir>
#include "../parameter_value_labels.hpp"
#include <zima/document/sprocket_geometry.hpp>
#include "../feature_axis_input.hpp"
#include <zima/document/unified_profile.hpp>
#include "../profile_sketch_binding.hpp"
#include "../retire_reference_geometry.hpp"
#include <zima/document/placement_reference_geometry.hpp>
#include <QScopedValueRollback>
#include "../assembly_scene_reference.hpp"
#include "../external_placement_entry.hpp"
#include "../construction_constraint_inputs.hpp"
#include <zima/assembly/scene_reference_geometry.hpp>
#include <zima/workspace/imported_feature_operations.hpp>
#include <zima/document/solid_state_reference_views.hpp>
#include <zima/workspace/hole_operations.hpp>
#include <zima/workspace/mech_keyway_operations.hpp>
#include <zima/workspace/mech_groove_operations.hpp>
#include <zima/workspace/mech_v_pulley_operations.hpp>
#include <zima/workspace/mech_spline_operations.hpp>
#include <zima/workspace/mech_gear_operations.hpp>
#include "../mech_gear_parameter_panel.hpp"
#include "../mech_spline_parameter_panel.hpp"
#include "../mech_keyway_parameter_panel.hpp"
#include "../mech_groove_parameter_panel.hpp"
#include "../mech_v_pulley_parameter_panel.hpp"
#include "../feature_naming.hpp"
#include "workspace_internal.hpp"
#include <zima/document/sketch_placement.hpp>
#include <zima/document/container_origin_display.hpp>
#include "../feature_view_cues.hpp"
#include "sheet_cut_wire_preview.hpp"
#include "../feature_exact_preview.hpp"
#include <zima/document/profile_targets.hpp>
#include "../authored_feature_wire.hpp"
#include "../figures/part_figure.hpp"
#include <zima/document/figure_source.hpp>
#include <zima/document/feature_material_wire.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/document/feature_up_to.hpp>
#include <zima/workspace/primitive_operations.hpp>
#include <zima/workspace/opening_operations.hpp>
#include <zima/workspace/opening_copy.hpp>
#include <zima/workspace/drill_point_operations.hpp>
#include <zima/workspace/shell_operations.hpp>
#include <zima/workspace/edge_treatment_operations.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/sheet_state.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <zima/workspace/sheet_form_operations.hpp>
#include <QElapsedTimer>
#include <QPointer>
#include <QScopeGuard>
#include <cstdio>

namespace zima::app {
using namespace workspace_detail;

namespace {
// A private profile may prepare its hidden controls while Sketcher is open.
// Preview, reference entry and commit are bound only at the actual return.
struct PreparedProfileControls {
    document::HistoryContainer initial;
    QPointer<PrimitivePropertiesDialog> dialog;
    std::shared_ptr<PrimitivePropertiesDialog::CommitCallback> commit;
    ~PreparedProfileControls() { if(dialog)dialog->deleteLater(); }
};
}


void AssemblyWorkspaceWindow::show_primitive_properties(
    zima::document::FeatureKind feature_kind,
    std::string container_id, bool sheet_metal,
    std::optional<zima::document::FeatureType> feature_preset, bool rotation_preset, bool twist_preset, bool wrap_relief_preset, bool projection_relief_preset, bool planar_surface_preset, bool internal_gear_preset, bool bevel_gear_preset, bool worm_preset, bool worm_wheel_preset, bool herringbone_preset, bool internal_helical_preset, bool rack_preset,
    std::optional<zima::document::gear_geometry::Kind> gear_kind_preset, document::SplineFamily spline_preset, bool straight_relief_preset) {
    if(!enter_property_context(container_id))return;
    if(workspace_.part_read_only(workspace_.active_document_id()))return;
    QElapsedTimer profile_timer;profile_timer.start();
    const bool profile_command=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND");
    if(!container_id.empty())if(const auto* opened=workspace_.open_part(workspace_.active_document_id()))
        if(const auto* group=workspace::block_owner(opened->session.document(),container_id)) {
            show_primitive_properties(document::FeatureKind::Block,group->id);return;
        }
    const auto profile_phase=[&](const char* phase) {
        if(profile_command)std::fprintf(stderr,"Profile command %s: %.3f ms\n",phase,profile_timer.nsecsElapsed()/1e6);
        profile_timer.restart();
    };
    if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
        if(const auto* child=part->session.document().find_container(container_id);child&&!child->mechanics_binding().parent_id.empty()) {
            show_primitive_properties(part->session.document().find_container(child->mechanics_binding().parent_id)->feature_kind,child->mechanics_binding().parent_id);return;
        }
    if(feature_kind==zima::document::FeatureKind::Loft){show_loft_properties(container_id);return;}
    if(feature_kind==zima::document::FeatureKind::BoundarySurface){show_boundary_surface_properties(container_id);return;}
    if(feature_kind==zima::document::FeatureKind::SurfaceThicken){show_surface_thicken_properties(container_id);return;}
    if(feature_kind==zima::document::FeatureKind::SurfaceSewing){show_surface_sewing_properties(container_id);return;}
    if(feature_kind==zima::document::FeatureKind::SurfaceTrim){show_surface_trim_properties(container_id);return;}
    if(feature_kind==zima::document::FeatureKind::SurfaceIntersection){show_surface_intersection_properties(container_id);return;}
    if(feature_kind==zima::document::FeatureKind::GeneralSurface){show_sweep_properties(feature_kind,container_id);return;}
    if(feature_kind==zima::document::FeatureKind::DerivedCopy) {
        show_derived_copy_properties(container_id);return;
    }
    if(feature_kind==document::FeatureKind::SheetTab){show_sheet_tab_properties(container_id);return;}
    if(feature_kind==zima::document::FeatureKind::SheetTransition){show_sheet_transition_properties(container_id);return;}
    if(zima::document::is_sheet_state(feature_kind)) {
        show_sheet_state_properties(feature_kind==zima::document::FeatureKind::Unbend,container_id);return;
    }
    if(zima::document::is_solid_state(feature_kind)) {
        show_solid_state_properties(feature_kind==zima::document::FeatureKind::RestoreShape,container_id);return;
    }
    const auto edit_generated_profile_span=[&](const auto* part,
            const zima::document::HistoryContainer* feature) {
        if(!part||!feature||feature->sheet_profile_binding.parent_id.empty())
            return false;
        const auto* parent=part->session.document().find_container(
            feature->sheet_profile_binding.parent_id);
        if(!parent||parent->feature_kind!=
                zima::document::FeatureKind::SheetProfile)
            return false;
        if(parent->sheet_profile.master_feature_id==feature->id)return false;
        // Generated Bends and Flats own their native endpoint corrections.
        if(feature->feature_kind==zima::document::FeatureKind::Bend||
                feature->feature_kind==zima::document::FeatureKind::Flat)
            return false;
        selected_sketch_segment_id_.clear();selected_sketch_arc_id_.clear();
        if(feature->feature_kind==zima::document::FeatureKind::Bend)
            selected_sketch_arc_id_=feature->sheet_profile_binding.curve_id;
        else selected_sketch_segment_id_=feature->sheet_profile_binding.curve_id;
        show_sketch_properties(parent->sheet_profile.sketch_id,
            false,false,false,true);
        QTimer::singleShot(0,this,[this] {
            if(auto* dialog=dynamic_cast<SketchPropertiesDialog*>(
                    properties_dialog_))
                if(auto* button=dialog->findChild<QPushButton*>(
                        "sketchOpenButton"))button->click();
        });
        return true;
    };
    if (feature_kind == zima::document::FeatureKind::Flat) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* feature=part?part->session.document().find_container(container_id):nullptr;
        if(edit_generated_profile_span(part,feature))return;
        show_sketch_properties(feature?feature->flat.sketch_id:std::string{},false,false,true);return;
    }
    if (feature_kind == zima::document::FeatureKind::Bend) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* feature=part?part->session.document().find_container(container_id):nullptr;
        if(edit_generated_profile_span(part,feature))return;
        show_sketch_properties(feature?feature->bend.sketch_id:std::string{},false,true);return;
    }
    if(feature_kind==zima::document::FeatureKind::LineBend) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* feature=part?
            part->session.document().find_container(container_id):nullptr;
        show_sketch_properties(feature?feature->line_bend.sketch_id:
            std::string{},false,false,false,false,true);
        return;
    }
    if (feature_kind == zima::document::FeatureKind::SheetProfile) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* feature=part?
            part->session.document().find_container(container_id):nullptr;
        show_sketch_properties(feature?feature->sheet_profile.sketch_id:
            std::string{},false,false,false,true);
        return;
    }
    if (feature_kind == zima::document::FeatureKind::Holes) {
        const auto* part = workspace_.open_part(workspace_.active_document_id());
        const auto* feature = part ? part->session.document().find_container(container_id) : nullptr;
        if (feature) show_sketch_properties(feature->holes.sketch_id, true);
        return;
    }
    if (feature_kind == zima::document::FeatureKind::ShaftThread) {
        show_shaft_thread_properties(container_id);return;
    }
    if (feature_kind == zima::document::FeatureKind::Sweep2D) {show_sweep2d_properties(container_id);return;}
    if (feature_kind == zima::document::FeatureKind::HelicalSweep) {
        show_helical_sweep_properties(container_id);return;
    }
    if (feature_kind == zima::document::FeatureKind::Sweep3D) {
        show_sweep3d_properties(container_id);
        return;
    }
    if (properties_dialog_ != nullptr) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
    if(sheet_metal&&!part)return;
    if (part == nullptr && assembly == nullptr) return;
    // Sketch is a HistoryContainer kind, but it is not a primitive body.
    // Keep this guard at the common entry point as well as in Tree dispatch,
    // so no caller sends a standalone Sketch to a solid Properties editor.
    if (feature_kind == zima::document::FeatureKind::Sketch) {
        if (part == nullptr) return;
        const auto sketch = std::find_if(
            part->session.document().sketches.begin(),
            part->session.document().sketches.end(), [&](const auto& value) {
                return value.owner_container_id == container_id;
            });
        if (sketch != part->session.document().sketches.end()) {
            show_sketch_properties(sketch->id);
        }
        return;
    }
    // A resumed sheet draft already owns its flags. Never offer the legacy
    // profile editor as another way to create a normal material feature.
    if(part&&container_id.empty()&&!sheet_metal&&
       (feature_kind==document::FeatureKind::Extrusion||feature_kind==document::FeatureKind::Revolution)&&
       !(pending_profile_feature_&&pending_profile_feature_->feature_kind==feature_kind&&
         !document::ordinary_profile(*pending_profile_feature_))) {
        rotation_preset=feature_kind==document::FeatureKind::Revolution;
        feature_kind=document::FeatureKind::Feature;
        feature_preset=document::FeatureType::Modeling;
    }
    const bool assembly_cut = assembly != nullptr;
    std::function<bool()> retain_creation_scene;
    const bool complete_input=assembly
        ? assembly->session.document().effective_history_cursor()==assembly->session.document().complete_history_order().size()
        : part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;});
    const bool retainable_profile_creation=feature_kind==document::FeatureKind::Feature||feature_kind==document::FeatureKind::Infill||
        feature_kind==document::FeatureKind::ImportedStep||feature_kind==document::FeatureKind::Block||feature_kind==document::FeatureKind::SheetForm||feature_kind==document::FeatureKind::TwistedSheet||
        (feature_kind==document::FeatureKind::Extrusion||feature_kind==document::FeatureKind::Revolution||
            feature_kind==document::FeatureKind::Thread||feature_kind==document::FeatureKind::DrillPoint||
            feature_kind==document::FeatureKind::MechVPulley||feature_kind==document::FeatureKind::MechKeyway||feature_kind==document::FeatureKind::MechGroove||
            feature_kind==document::FeatureKind::MechSpline||feature_kind==document::FeatureKind::MechGear);
    // Native Assembly placement dimensions are part of the unchanged source
    // packet, including hidden rows from passive subassemblies. Their existing
    // visibility filter owns inspection; they do not make a new profile's input
    // an editing preview. Actual feature inspection still needs its normal scene.
    const bool native_dimensions_only=construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_);
    if(container_id.empty() && retainable_profile_creation && complete_input &&
            active_sketch_id_.empty() && visible_local_origin_ids_.empty() &&
            native_dimensions_only && !assembly_cut_rollback_ && !part_rollback_ &&
            !construction_parameter_preview_) {
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    }
    if(profile_command)std::fprintf(stderr,
        "Profile creation input retained=%d valid=%d new=%d supported=%d complete=%d sketch=%d origins=%zu dimensions=%zu rollback=%d construction_preview=%d active=%s\n",
        bool(retain_creation_scene),retain_creation_scene&&retain_creation_scene(),container_id.empty(),
        retainable_profile_creation,complete_input,!active_sketch_id_.empty(),visible_local_origin_ids_.size(),
        viewer_->mesh().dimensions.size(),bool(assembly_cut_rollback_)||bool(part_rollback_),
        bool(construction_parameter_preview_),workspace_.active_document_id().c_str());
    if(profile_command)for(const auto& dimension:viewer_->mesh().dimensions)
        std::fprintf(stderr,"Profile input dimension owner=%s key=%s path=%s\n",dimension.reference.owner_id.c_str(),
            dimension.reference.semantic_key.c_str(),dimension.reference.instance_path.c_str());
    const auto reference_curve_preset=[&] {return feature_preset&&
        (*feature_preset==document::FeatureType::Projection||*feature_preset==document::FeatureType::Wrapping)&&
        !wrap_relief_preset&&!projection_relief_preset;};
    const bool linear_cut=feature_kind==document::FeatureKind::Feature&&
        feature_preset==document::FeatureType::Modeling&&!rotation_preset&&!twist_preset;
    if(assembly_cut&&container_id.empty()&&!linear_cut) {
        if(feature_kind!=zima::document::FeatureKind::Feature||
                (feature_preset&&*feature_preset>=zima::document::FeatureType::Modeling&&!reference_curve_preset()))return;
        if(!feature_preset)feature_preset=zima::document::FeatureType::Point;
    }
    if(assembly_cut&&!linear_cut&&feature_preset&&*feature_preset>=zima::document::FeatureType::Modeling&&!reference_curve_preset())return;
    if (assembly_cut && feature_kind != zima::document::FeatureKind::Extrusion &&
        feature_kind != zima::document::FeatureKind::Revolution && feature_kind!=zima::document::FeatureKind::Feature) return;
    std::string source_sketch_id;
    // A new owned profile reopens without a committed container ID. Its
    // pending feature still owns the Sketch just edited in the Sketcher.
    const auto profile_owner = container_id.empty() &&
            pending_profile_feature_ && pending_profile_feature_->feature_kind == feature_kind
        ? pending_profile_feature_->id : container_id;
    if (!property_owned_sketch_draft_ ||
        property_owned_sketch_draft_->owner_container_id != profile_owner) {
        property_owned_sketch_draft_.reset();
        property_owned_feature_draft_.reset();
    }
    const bool resuming_profile = container_id.empty() &&
        pending_profile_feature_ &&
        pending_profile_feature_->feature_kind == feature_kind &&
        property_owned_sketch_draft_ &&
        property_owned_sketch_draft_->owner_container_id == pending_profile_feature_->id;
    if (container_id.empty() &&
        ((feature_kind == zima::document::FeatureKind::Extrusion ||
         feature_kind == zima::document::FeatureKind::Revolution || feature_kind == zima::document::FeatureKind::Feature))) {
        if (resuming_profile) {
            source_sketch_id = property_owned_sketch_draft_->id;
        } else {
            if (assembly_cut && !selected_sketch_id_.empty()) {
                const auto selected = std::find_if(
                    assembly->session.document().sketches.begin(),
                    assembly->session.document().sketches.end(),
                    [&](const auto& sketch) {
                        return sketch.id == selected_sketch_id_ &&
                            assembly->session.document().find_sketch_container(sketch.owner_container_id) != nullptr;
                    });
                if (selected != assembly->session.document().sketches.end()) {
                    property_owned_sketch_draft_ = *selected;
                }
            }
            if (!property_owned_sketch_draft_) {
                property_owned_sketch_draft_ = zima::sketcher::Sketch::create_default();
                property_owned_sketch_draft_->name = tr("Skica").toStdString();
            }
            source_sketch_id = property_owned_sketch_draft_->id;
        }
    }
    const auto* edited_cut = assembly_cut && !container_id.empty()
        ? assembly->session.document().find_cut(container_id) : nullptr;
    const auto* edited = assembly_cut
        ? (edited_cut == nullptr ? nullptr : &edited_cut->definition)
        : container_id.empty() ? nullptr
                               : part->session.document().find_container(container_id);
    // Only the private Properties draft is upgraded on entry. Comparing
    // against this same draft keeps unchanged OK and Cancel transaction-free.
    std::optional<document::HistoryContainer> unified;
    if(!assembly_cut&&edited&&document::ordinary_profile(*edited)&&
       (feature_kind==edited->feature_kind||feature_kind==document::FeatureKind::Feature)) {
        unified=*edited;
        document::unify_profile(*unified);
        edited=&*unified;
        feature_kind=document::FeatureKind::Feature;
    }
    const bool transforming_profile =
        edited != nullptr && edited->feature_kind ==
            zima::document::FeatureKind::Sketch &&
        pending_profile_feature_ &&
        pending_profile_transform_original_ &&
        pending_profile_feature_->id == container_id &&
        pending_profile_feature_->feature_kind == feature_kind &&
        pending_profile_transform_original_->id == container_id;
    if (!container_id.empty() &&
        (edited == nullptr ||
         (edited->feature_kind != feature_kind && !transforming_profile))) return;
    const bool edit_mode = edited != nullptr;
    const bool pending_profile_edit = edit_mode && pending_profile_feature_ &&
        pending_profile_feature_->id == container_id;
    const bool profile_feature =
        (feature_kind == zima::document::FeatureKind::Extrusion ||
        feature_kind == zima::document::FeatureKind::Revolution || feature_kind == zima::document::FeatureKind::Feature);
    // The import has no analytical primitive wire. Keep its persisted source
    // edges in feature-local coordinates before entering history rollback.
    // Previewing a placement must never reread STEP or invoke OCCT.
    std::vector<zima::kernel::ViewerEdge> imported_preview_edges;
    if (edit_mode && part && feature_kind == zima::document::FeatureKind::ImportedStep) {
        const auto& cache = part->session.calculated_boundaries();
        if (!cache.empty()) {
            const auto* source = &cache.back();
            if (const auto* owner = part->session.document().body_owner_for_object(edited->id)) {
                const auto local = cache.back().body_boundaries.find(owner->scope.id);
                if (local != cache.back().body_boundaries.end() && !local->second.empty())
                    source = &local->second.back();
            }
            const auto frame = container_dimension_frame(edited->placement);
            if (edited->imported_step.topology.empty() && document::figure::embedded(edited->imported_step.source_path)) {
                imported_preview_edges = figurePreviewWire(source->mesh,edited->id);
            } else {
                for (const auto& edge : source->mesh.original_references.edges)
                    if (edge.reference.owner_id == edited->id) imported_preview_edges.push_back(edge);
            }
            for (auto& edge : imported_preview_edges)
                for (auto& point : edge.points) point = frame.inverse_point(point);
        }
    }
    std::optional<std::size_t> assembly_cut_index;
    if (edit_mode && assembly_cut) {
        const auto& cuts = assembly->session.document().cuts;
        const auto found = std::find_if(cuts.begin(), cuts.end(), [&](const auto& cut) {
            return cut.definition.id == container_id;
        });
        if (found == cuts.end() || (found->input_component_bodies.empty()&&!assembly->session.document().components.empty())) {
            QMessageBox::warning(this, tr("Chybí vypočtený vstup"),
                tr("Řez nelze editovat bez uložené geometrie jeho vstupu. "
                   "Nejprve explicitně regenerujte sestavu."));
            return;
        }
        assembly_cut_index = static_cast<std::size_t>(
            std::distance(cuts.begin(), found));
    }
    std::optional<std::string> rollback_occurrence;
    const auto rollback_boundary = edit_mode && !assembly_cut
        ? part_history_rollback_boundary(container_id)
        : std::optional<zima::document::HistoryRollbackBoundary>{};
    if (edit_mode && !assembly_cut) {
        if (!rollback_boundary) {
            QMessageBox::warning(this, tr("Chybí vypočtený vstup"),
                tr("Prvek nelze editovat bez uložené geometrie jeho vstupu. "
                   "Nejprve explicitně regenerujte Part."));
            return;
        }
        rollback_occurrence = resolve_active_occurrence(
            part->session.document().document_id);
        if (!rollback_occurrence) {
            QMessageBox::warning(
                this, tr("Nejednoznačný výskyt"),
                tr("Nejprve aktivujte přesný výskyt Partu ve stromu sestavy."));
            return;
        }
    }
    if (!edit_mode && (feature_kind == zima::document::FeatureKind::Fillet ||
                       feature_kind == zima::document::FeatureKind::Chamfer ||
                       feature_kind == zima::document::FeatureKind::Shell)) return;
    std::shared_ptr<workspace::StockSelection> stock;
    if(!edit_mode&&feature_kind==document::FeatureKind::ImportedStep) {
        if(!part||part->session.document().body_history.active_body_id().empty())return;
        const auto file=open_file(this,tr("Insert into Body…"),
            QString::fromStdString(document::path_to_utf8(working_directory_)),
            tr("ZIMA-CAD Part or Assembly (*.prtz *.asmz)"),application_settings_.translations);
        if(file.isEmpty())return;
        try {
            stock=std::make_shared<workspace::StockSelection>(
                workspace::stock_choices(workspace_,std::filesystem::u8path(file.toStdString())));
        } catch(const std::exception& e){state_->setText(tr(e.what()));return;}
    }
    auto initial = (resuming_profile || pending_profile_edit)
        ? *pending_profile_feature_
        : edit_mode ? *edited
        : stock ? document::PartDocument::create_imported_step_container(stock->file,{},document::path_to_utf8(stock->file.stem()))
        : feature_kind == document::FeatureKind::Infill
            ? document::PartDocument::create_shell_container()
        : feature_kind == zima::document::FeatureKind::MechKeyway
            ? zima::workspace::create_mech_keyway()
        : feature_kind == zima::document::FeatureKind::MechVPulley
            ? zima::document::create_mech_v_pulley()
        : feature_kind == zima::document::FeatureKind::MechGroove
            ? zima::document::create_mech_groove()
        : feature_kind == zima::document::FeatureKind::MechSpline
            ? zima::workspace::create_mech_spline()
        : feature_kind == zima::document::FeatureKind::MechGear
            ? zima::workspace::create_mech_gear()
        : feature_kind == zima::document::FeatureKind::Block
            ? zima::workspace::create_part_block()
        : feature_kind == zima::document::FeatureKind::SheetForm
            ? zima::document::create_sheet_form()
        : feature_kind == zima::document::FeatureKind::Hole
            ? zima::document::PartDocument::create_hole_container()
        : feature_kind == zima::document::FeatureKind::Thread
            ? opening_paste_seed_ ? zima::workspace::copy_opening_settings(*opening_paste_seed_)
                : zima::document::PartDocument::create_thread_container()
        : feature_kind == zima::document::FeatureKind::DrillPoint
            ? zima::document::PartDocument::create_drill_point_container()
        : feature_kind == zima::document::FeatureKind::TwistedSheet
            ? zima::document::PartDocument::create_twisted_sheet_container()
        : feature_kind == zima::document::FeatureKind::Feature
            ? zima::document::PartDocument::create_feature_container(source_sketch_id)
        : feature_kind == zima::document::FeatureKind::Extrusion
            ? zima::document::PartDocument::create_extrusion_container(source_sketch_id)
        : zima::document::PartDocument::create_revolution_container(source_sketch_id);
    if(feature_kind==document::FeatureKind::Infill&&!edit_mode){
        initial.feature_kind=feature_kind;
        initial.name=tr("Internal infill").toStdString();
    }
    if(feature_kind==document::FeatureKind::MechGroove&&!edit_mode&&straight_relief_preset) {
        const auto type=document::GrooveProfile::ReliefE;
        initial.mech_groove.set_relief(type,document::relief_sizes(type).front());
        initial.name=tr("Straight undercut E").toStdString();
    }
    if(feature_kind==zima::document::FeatureKind::MechKeyway&&!edit_mode)
        initial.mech_keyway.table_id="din6885-1-maedler";
    if(feature_kind==zima::document::FeatureKind::MechGear&&!edit_mode) {
        initial.name=tr(rack_preset?"Straight gear rack":internal_helical_preset?"Internal helical gear":herringbone_preset?"Herringbone gear":worm_wheel_preset?"Worm wheel":worm_preset?"Cylindrical worm":bevel_gear_preset?"Straight bevel gear":internal_gear_preset?"Internal cylindrical gear":"Cylindrical gear").toStdString();
        if(rack_preset)initial.mech_gear.kind=document::gear_geometry::Kind::Rack;
        if(herringbone_preset) {
            initial.mech_gear.kind=document::gear_geometry::Kind::Herringbone;
            initial.mech_gear.helix_degrees=25;
            initial.feature.sides[0].length=10;
            initial.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
            initial.feature.sides[1].length=10;
        }
        if(worm_preset) {
            initial.mech_gear.kind=document::gear_geometry::Kind::Worm;initial.mech_gear.cutter_radius=.25;
            initial.feature.sides[0].length=6;
            initial.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;initial.feature.sides[1].length=6;
        }
        if(worm_wheel_preset) {
            initial.mech_gear.kind=document::gear_geometry::Kind::WormWheel;initial.mech_gear.teeth=40;
            initial.mech_gear.cutter_radius=.25;initial.feature.sides[0].length=4;
            initial.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;initial.feature.sides[1].length=4;
        }
        if(bevel_gear_preset) {
            initial.mech_gear.kind=document::gear_geometry::Kind::Bevel;
            initial.feature.sides[0].operation=document::FeatureSideOperation::None;
            initial.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;initial.feature.sides[1].length=10;
        }
        if(internal_gear_preset||internal_helical_preset) {
            initial.mech_gear.kind=internal_helical_preset?document::gear_geometry::Kind::InternalHelical:document::gear_geometry::Kind::Internal;
            initial.mech_gear.teeth=60;
            if(internal_helical_preset)initial.mech_gear.helix_degrees=25;
        }
        if(gear_kind_preset==document::gear_geometry::Kind::Sprocket) {
            initial.name=tr("Roller chain sprocket").toStdString();
            initial.mech_gear.kind=document::gear_geometry::Kind::Sprocket;
            const auto& row=document::sprocket::chain(initial.mech_gear.chain_size);
            document::assign_gear_parameter(initial,"gear_width",document::sprocket::nominal_width(row));
        }
        if(gear_kind_preset&&document::gear_geometry::is_face_milled(*gear_kind_preset)) {
            const bool bevel=*gear_kind_preset==document::gear_geometry::Kind::SpiralBevel;
            initial.name=bevel?tr("Spiral bevel gear").toStdString():tr("Hypoid gear").toStdString();
            auto& g=initial.mech_gear;g.kind=*gear_kind_preset;
            g.module=bevel?2:2.96179995294723;g.teeth=bevel?20:5;g.mating_teeth=bevel?40:96;
            g.helix_degrees=bevel?35:65;g.cutter_depth=1.75;g.cutter_radius=.38;
            g.face_mill_offset=bevel?0:90;g.face_mill_radius=bevel?50:95.25;g.face_mill_point_width=bevel?1.5:2.1;
            for(auto& side:initial.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=2.5;}
        }
    }
    if(feature_kind==zima::document::FeatureKind::MechSpline&&!edit_mode) {
        auto& p=initial.mech_spline;
        switch(spline_preset) {
        case document::SplineFamily::Straight:
            initial.name=tr("Straight-sided spline").toStdString();
            p.catalogue="light";p.row="6x26x30x6";break;
        case document::SplineFamily::Fine:
            initial.name=tr("Fine spline").toStdString();
            p.catalogue="fine";p.row="30x35";break;
        case document::SplineFamily::Involute:
            initial.name=tr("Involute spline").toStdString();
            p.catalogue="involute";p.row="30x2x13";break;
        }
        document::select_spline_size(p);
    }
    if(!edit_mode&&feature_kind==document::FeatureKind::Thread&&sender()&&
            sender()->objectName()=="mechCentreHoleAction") {
        initial.name=tr("Centre hole").toStdString();
        document::set_centre_hole(initial,document::centre_holes[5]);
    }
    std::shared_ptr<workspace::BodyLinkSource> block_source;
    if(feature_kind==document::FeatureKind::Block) {
        if(!part)return;
        if(!edit_mode) {
            const auto directory=QDir(application_settings_.resolved_paths.value("Forms")).absoluteFilePath("../../03-BLOCKS");
            const auto file=open_file(this,tr("Insert block…"),QDir::cleanPath(directory),
                tr("ZIMA-CAD Part (*.prtz)"),application_settings_.translations);
            if(file.isEmpty())return;
            try {
                block_source=std::make_shared<workspace::BodyLinkSource>(workspace::read_body_link_source(
                    workspace_,std::filesystem::u8path(file.toStdString())));
                workspace::select_block_source(initial,*block_source);
                initial.name=QFileInfo(file).completeBaseName().toStdString();
                if(!block_source->calculated.empty()) {
                    auto& local=block_source->calculated.back().body_boundaries;
                    auto found=local.find(initial.block->source_body);
                    if(found!=local.end()&&!found->second.empty())
                        imported_preview_edges=found->second.back().mesh.original_references.edges;
                    else if(block_source->document.body_history.bodies().size()==1)
                        imported_preview_edges=block_source->calculated.back().mesh.original_references.edges;
                }
            }catch(const std::exception& e){state_->setText(tr(e.what()));return;}
        } else if(initial.block&&!part->session.calculated_boundaries().empty()) {
            const auto frame=container_dimension_frame(initial.placement);
            const auto& final_body=part->session.calculated_boundaries().back();
            const auto* mesh=&final_body.mesh;
            if(auto* body=part->session.document().body_owner_for_object(initial.id)) {
                const auto local=final_body.body_boundaries.find(body->scope.id);
                if(local!=final_body.body_boundaries.end()&&!local->second.empty())mesh=&local->second.back().mesh;
            }
            for(const auto& edge:mesh->original_references.edges)
                if(std::ranges::find(initial.block->members,edge.reference.owner_id)!=initial.block->members.end()) {
                    auto& draft=imported_preview_edges.emplace_back(edge);
                    for(auto& point:draft.points)point=frame.inverse_point(point);
                }
        }
    }
    if(feature_kind==zima::document::FeatureKind::SheetForm&&!edit_mode) {
        initial.name=tr("Form").toStdString();
        const auto* body=part->session.document().body_history.find(part->session.document().body_history.active_body_id());
        if(!body||body->derived_copy||body->suppressed)return;
        const auto file=open_file(this,tr("Insert Form"),application_settings_.resolved_paths.value("Forms"),
            tr("ZIMA-CAD Part (*.prtz)"),application_settings_.translations);
        if(file.isEmpty())return;
        try {
            initial.sheet_form=zima::document::copy_sheet_form_definition(
                zima::document::read_sheet_form_definition(std::filesystem::u8path(file.toStdString())));
            static_cast<void>(zima::document::sheet_form_preview_edges(initial.sheet_form));
        }catch(const std::exception& failure){state_->setText(tr(failure.what()));return;}
    }
    const bool sketch_type_shortcut = edit_mode && feature_preset == zima::document::FeatureType::Modeling &&
        initial.feature_kind == zima::document::FeatureKind::Feature &&
        initial.feature.type == zima::document::FeatureType::Sketch;
    if ((!edit_mode || sketch_type_shortcut) && !resuming_profile && !pending_profile_edit && feature_preset &&
        feature_kind==zima::document::FeatureKind::Feature) {
        initial.feature.type=*feature_preset;
        if(*feature_preset==zima::document::FeatureType::Wrapping&&wrap_relief_preset)
            initial.feature.wrapping.output=zima::document::WrappingOutput::Relief;
        if(*feature_preset==zima::document::FeatureType::Projection&&projection_relief_preset) {
            initial.feature.projection.output=zima::document::ProjectionOutput::Relief;
            initial.feature.projection.relief_direction=zima::document::ProjectionReliefDirection::Projection;
        }
        if(rotation_preset)for(auto& side:initial.feature.sides)
            side.operation=zima::document::FeatureSideOperation::Revolution;
        if(twist_preset) {
            initial.feature.sides[0].operation=zima::document::FeatureSideOperation::Twist;
            initial.feature.sides[1].operation=zima::document::FeatureSideOperation::None;
            initial.feature.symmetric=false;initial.feature.result_type=zima::document::ProfileResultType::Solid;
            if(!sketch_type_shortcut) {
                initial.name=tr("Krut").toStdString();initial.feature.automatic_name=initial.name;
            }
        }
        if(sketch_type_shortcut && !rotation_preset && !twist_preset)
            initial.feature.sides[0].operation=zima::document::FeatureSideOperation::Extrusion;
        if(planar_surface_preset) {
            initial.feature.result_type=zima::document::ProfileResultType::Surface;
            for(auto& side:initial.feature.sides)side.operation=zima::document::FeatureSideOperation::None;
        }
        if(sketch_type_shortcut && initial.name==initial.feature.automatic_name) {
            initial.name=next_feature_name(part?part->session.document():assembly->session.document().feature_document(),initial.feature.type,initial.id);
            initial.feature.automatic_name=initial.name;
        }
    }
    if (!edit_mode && !resuming_profile) {
        if(assembly_cut)initial.combine_mode=zima::assembly::is_reference_curve_feature(initial)?document::CombineMode::Add:document::CombineMode::Subtract;
        if(!stock)initial.name = tr(initial.name.c_str()).toStdString();
        for (auto* data : {&initial.hole.sketch_serialized, &initial.hole.chamfer_sketch_serialized,
                           &initial.hole.tip_sketch_serialized}) {
            if (data->empty()) continue;
            auto sketch = zima::sketcher::Sketch::from_serialized(*data);
            sketch.name = tr(sketch.name.c_str()).toStdString();
            *data = sketch.serialized();
        }
    }
    if(feature_kind==zima::document::FeatureKind::Feature && !edit_mode &&
        !resuming_profile && !pending_profile_edit) {
        const auto& name_document=part?part->session.document():assembly->session.document().feature_document();
        if(initial.feature.type==zima::document::FeatureType::Projection)
            initial.name=name_document.next_numbered_name(tr(initial.feature.projection.output==zima::document::ProjectionOutput::Relief?
                "Project relief":assembly_cut?"Project curve":"Project sketch").toStdString(),initial.id);
        else if(initial.feature.type==zima::document::FeatureType::Wrapping)
            initial.name=name_document.next_numbered_name(tr(initial.feature.wrapping.output==zima::document::WrappingOutput::Relief?
                "Wrap relief":assembly_cut?"Wrap curve":"Wrap sketch").toStdString(),initial.id);
        else if(initial.feature.planar_surface())
            initial.name=name_document.next_numbered_name(tr("Plocha").toStdString(),initial.id);
        else initial.name=next_feature_name(name_document,initial.feature.type,initial.id);
        initial.feature.automatic_name=initial.name;
    }
    if (feature_kind == zima::document::FeatureKind::DrillPoint && part != nullptr) {
        const zima::kernel::BodyResult* input_body = nullptr;
        if (rollback_boundary && rollback_boundary->input_body) {
            input_body = &*rollback_boundary->input_body;
        } else if (!part->session.calculated_boundaries().empty()) {
            input_body = &part->session.calculated_boundaries().back();
        }
        if (input_body != nullptr) {
            const auto& available =
                input_body->mesh.original_references.triangle_references;
            std::erase_if(initial.drill_point.bottom_faces,
                [&](const auto& face) {
                    return std::ranges::none_of(available,
                        [&](const auto& candidate) {
                            return candidate.owner_id == face.owner_id &&
                                candidate.semantic_key == face.semantic_key;
                        });
                });
        }
    }
    if (assembly_cut && !edit_mode && !resuming_profile && property_owned_sketch_draft_ &&
        assembly->session.document().find_sketch_container(property_owned_sketch_draft_->owner_container_id))
        initial = workspace::profile_from_sketch(assembly->session.document(), source_sketch_id, feature_kind);
    if (property_owned_sketch_draft_) {
        property_owned_sketch_draft_->owner_container_id = initial.id;
        // The transient owned Sketch and its profile feature must share one
        // identity before Sketcher is ever opened.  Relying on the later
        // Sketcher commit to repair this association made the first
        // Properties preview unable to find its plane; offset plane and
        // dimensions then appeared only after returning from Sketcher.
        if (feature_kind == zima::document::FeatureKind::Extrusion) {
            property_owned_sketch_draft_->id = initial.extrusion.sketch_id;
        } else if (feature_kind == zima::document::FeatureKind::Revolution) {
            property_owned_sketch_draft_->id = initial.revolution.sketch_id;
        }
    }
    if(sheet_metal&&feature_kind==zima::document::FeatureKind::Revolution&&!edit_mode&&!resuming_profile&&property_owned_sketch_draft_) {
        zima::document::initialize_sheet_revolution(initial,*property_owned_sketch_draft_,zima::document::sheet_metal_defaults(part->session.document()));
        initial.name=tr("Rotační plech").toStdString();property_owned_sketch_draft_->name=initial.name;
    }
    if(sheet_metal&&feature_kind==zima::document::FeatureKind::Extrusion&&!edit_mode&&!resuming_profile) {
        document::initialize_sheet_cut(initial);
        initial.name=tr("Řez plechem").toStdString();
        if(property_owned_sketch_draft_)property_owned_sketch_draft_->name=initial.name;
    }
    if(feature_kind==zima::document::FeatureKind::TwistedSheet&&!edit_mode) {
        initial.name=tr("Kroucený plech").toStdString();
        initial.twisted_sheet.thickness=
            zima::document::sheet_metal_defaults(part->session.document()).thickness_mm.value_or(1);
    }
    if(!edit_mode&&!resuming_profile&&!pending_profile_edit&&
       feature_kind!=zima::document::FeatureKind::Feature) {
        const auto automatic_prefix=initial.name;
        initial.name=part
            ? part->session.document().next_numbered_name(automatic_prefix,initial.id)
            : assembly->session.document().feature_document().next_numbered_name(
                automatic_prefix,initial.id);
        if(property_owned_sketch_draft_&&
           property_owned_sketch_draft_->name==automatic_prefix)
            property_owned_sketch_draft_->name=initial.name;
    }
    if(initial.revolution.sheet_metal&&!initial.revolution.sheet_attachment&&!initial.revolution.thickness_override)
        initial.revolution.thin_thickness=zima::document::sheet_metal_defaults(part->session.document()).thickness_mm.value_or(1);
    if (!edit_mode && ((feature_kind == zima::document::FeatureKind::Extrusion ||
                       feature_kind == zima::document::FeatureKind::Revolution || feature_kind == zima::document::FeatureKind::Feature))) {
        const auto source = zima::document::ProfileSource::Internal;
        if (feature_kind == zima::document::FeatureKind::Feature) {
            if(!initial.feature.linked_sketch)initial.feature.profile_source=source;
        } else if (feature_kind == zima::document::FeatureKind::Extrusion) {
            initial.extrusion.profile_source = source;
        } else {
            initial.revolution.profile_source = source;
        }
    }
    if (part != nullptr &&
        ((feature_kind == zima::document::FeatureKind::Extrusion ||
         feature_kind == zima::document::FeatureKind::Revolution || feature_kind == zima::document::FeatureKind::Feature))) {
        const auto profile_source = initial.feature_kind == zima::document::FeatureKind::Feature ? initial.feature.profile_source : feature_kind ==
                zima::document::FeatureKind::Extrusion
            ? initial.extrusion.profile_source : initial.revolution.profile_source;
        const auto& sketch_id = initial.feature_kind == zima::document::FeatureKind::Feature ? initial.feature.sketch_id : feature_kind ==
                zima::document::FeatureKind::Extrusion
            ? initial.extrusion.sketch_id : initial.revolution.sketch_id;
        const auto source = std::find_if(part->session.document().sketches.begin(),
            part->session.document().sketches.end(), [&](const auto& sketch) {
                return sketch.id == sketch_id;
            });
        if ((profile_source == zima::document::ProfileSource::Internal || initial.feature.linked_sketch) &&
            source != part->session.document().sketches.end()) {
            if (feature_kind == zima::document::FeatureKind::Feature) {
                initial.feature.profile_plane_offset=source->plane_offset;
            } else if (feature_kind == zima::document::FeatureKind::Extrusion) {
                initial.extrusion.profile_plane_offset = source->plane_offset;
            } else {
                initial.revolution.profile_plane_offset = source->plane_offset;
                const auto axis_count = std::count_if(
                    source->segments.begin(), source->segments.end(),
                    [](const auto& segment) {
                        return segment.construction && segment.centerline;
                    });
                if (axis_count > 0) {
                    initial.revolution.axis_segment_id =
                        revolution_axis_segment_id(
                            *source, initial.revolution.axis_segment_id);
                }
            }
        }
    }
    // Returning from the embedded editor resumes the same property draft.
    // Reading the saved feature here would discard pending references,
    // FRONT/BACK, quarter turns and extent parameters.
    if (property_owned_feature_draft_ &&
        property_owned_feature_draft_->id == initial.id) {
        initial = *property_owned_feature_draft_;
    }
    if (feature_kind == zima::document::FeatureKind::Revolution &&
        property_owned_sketch_draft_ &&
        std::count_if(property_owned_sketch_draft_->segments.begin(),
            property_owned_sketch_draft_->segments.end(), [](const auto& segment) {
                return segment.construction && segment.centerline;
            }) > 0) {
        initial.revolution.axis_segment_id = revolution_axis_segment_id(
            *property_owned_sketch_draft_, initial.revolution.axis_segment_id);
    }
    if (profile_feature && !property_owned_sketch_draft_) {
        const auto internal = initial.feature_kind == zima::document::FeatureKind::Feature ? initial.feature.profile_source : feature_kind == zima::document::FeatureKind::Extrusion
            ? initial.extrusion.profile_source : initial.revolution.profile_source;
        const auto& id = initial.feature_kind == zima::document::FeatureKind::Feature ? initial.feature.sketch_id : feature_kind == zima::document::FeatureKind::Extrusion
            ? initial.extrusion.sketch_id : initial.revolution.sketch_id;
        const auto& sketches = assembly_cut ? assembly->session.document().sketches
                                            : part->session.document().sketches;
        const auto source = std::ranges::find(sketches, id, &zima::sketcher::Sketch::id);
        if ((internal == zima::document::ProfileSource::Internal || initial.feature.linked_sketch) && source != sketches.end())
            property_owned_sketch_draft_ = *source;
    }
    // A valid cut tool may precede material or miss it. Calculation validates
    // its Sketch and tool; absence of intersecting material is a valid no-op.
    const bool allow_subtract = true;
    const std::string owner_id = assembly_cut
        ? assembly->session.document().document_id
        : part->session.document().document_id;
    std::vector<PrimitivePropertiesDialog::AssemblyTarget> assembly_targets;
    std::vector<std::string> selected_targets;
    if (assembly_cut) {
        for (const auto& component : assembly->session.document().components) {
            if (zima::assembly::is_skeleton(component) || component.suppressed || component.derived_copy || component.source_kind !=
                    zima::assembly::ComponentSourceKind::Part) continue;
            assembly_targets.emplace_back(component.occurrence_id, component.name);
            if (!edit_mode) selected_targets.push_back(component.occurrence_id);
        }
        const auto& welds=assembly->session.document().welds;
        for(std::size_t n=0;n<welds.size();++n) {
            const auto& weld=welds[n];
            if(weld.suppressed||weld.definition.is_seam()||weld.interface_only)continue;
            assembly_targets.emplace_back(weld.id,tr("Weld %1").arg(n+1).toStdString());
            if(!edit_mode)selected_targets.push_back(weld.id);
        }
        if (edited_cut != nullptr) selected_targets = edited_cut->target_occurrence_ids;
    }
    auto dialog_slot=std::make_shared<PrimitivePropertiesDialog*>(nullptr);
    const auto retain_point_input_key=std::make_shared<std::string>();
    const auto restore_edit_scene=assembly_cut_index
        ?retain_assembly_command_scene(workspace_,*viewer_,workspace_.active_document_id(),
            [retain_point_input_key]{return *retain_point_input_key;})
        :std::function<bool()>{};
    PrimitivePropertiesDialog::CommitCallback commit_profile =
        [this, owner_id, edit_mode, assembly_cut, container_id,dialog_slot,block_source,stock](
            zima::document::HistoryContainer committed,
            std::vector<std::string> target_occurrences) mutable {
            // The work-plane combo is the final authority at OK. Preview
            // normally keeps the owned Sketch draft synchronized, but the
            // last switch back to AUTO must also survive an immediately
            // following confirmation.
            if(property_owned_sketch_draft_&&*dialog_slot)
                if(const auto selection=(*dialog_slot)->profile_plane_selection()) {
                    property_owned_sketch_draft_->plane=selection->first;
                    property_owned_sketch_draft_->plane_auto=selection->second;
                }
            if (committed.feature_kind ==
                    zima::document::FeatureKind::Extrusion ||
                committed.feature_kind ==
                    zima::document::FeatureKind::Revolution ||
                committed.feature_kind ==
                    zima::document::FeatureKind::Hole) {
                normalize_owned_profile_front_references(
                    committed.placement.references);
            }
            if (assembly_cut) {
                const auto committed_cut_id = committed.id;
                const auto* state = workspace_.open_assembly(owner_id);
                const auto mode = edit_mode ? workspace::ProfileEditMode::Replace
                    : state && state->session.document().find_sketch_container(committed.id)
                        ? workspace::ProfileEditMode::TransformSketch : workspace::ProfileEditMode::Create;
                try {
                    auto* project=(*dialog_slot)->findChild<QCheckBox*>("projectAssemblyCut");
                    zima::workspace::commit_assembly_profile(workspace_, kernel_, owner_id,
                        std::move(committed), std::move(target_occurrences),
                        mode,
                        property_owned_sketch_draft_,project&&!project->isHidden()&&project->isChecked());
                } catch(const zima::kernel::OrderedUpToError&) {
                    throw;
                } catch (const std::exception& error) {
                    throw std::runtime_error(tr(error.what()).toStdString());
                }
                if (pending_profile_feature_ &&
                    pending_profile_feature_->id == committed_cut_id) {
                    pending_profile_feature_.reset();
                }
                return;
            }
            if(stock) {
                const auto* selected=(*dialog_slot)->findChild<QComboBox*>("stockSourceChoice");
                try {
                    static_cast<void>(workspace::insert_stock(workspace_,kernel_,owner_id,*stock,
                        selected->currentData().toString().toStdString(),std::move(committed)));
                } catch(const std::exception& e){throw std::runtime_error(tr(e.what()).toStdString());}
                return;
            }
            if(committed.feature_kind==document::FeatureKind::Block) {
                static_cast<void>(workspace::commit_part_block(workspace_,kernel_,owner_id,std::move(committed),block_source.get()));
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::MechVPulley) {
                try {static_cast<void>(zima::workspace::commit_mech_v_pulley(workspace_,kernel_,owner_id,std::move(committed)));}
                catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::MechGroove) {
                try {static_cast<void>(zima::workspace::commit_mech_groove(workspace_,kernel_,owner_id,std::move(committed)));}
                catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::MechSpline) {
                try {static_cast<void>(zima::workspace::commit_mech_spline(workspace_,kernel_,owner_id,std::move(committed)));}
                catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::MechGear) {
                try {static_cast<void>(zima::workspace::commit_mech_gear(workspace_,kernel_,owner_id,std::move(committed),
                    {tr("Gear blank").toStdString(),tr("Tooth space").toStdString(),tr("Pole").toStdString()}));}
                catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::MechKeyway) {
                try {
                    auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(properties_dialog_);
                    const auto symbols=dialog&&dialog->mech_keyway_panel()?std::optional(dialog->mech_keyway_panel()->pending_annotations()):std::nullopt;
                    static_cast<void>(zima::workspace::commit_mech_keyway(workspace_,kernel_,owner_id,std::move(committed),symbols));
                }
                catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::Hole) {
                try {
                    static_cast<void>(zima::workspace::commit_hole(workspace_,kernel_,owner_id,std::move(committed),
                        edit_mode?zima::workspace::HoleEditMode::Replace:zima::workspace::HoleEditMode::Create));
                } catch (const std::exception& error) { throw std::runtime_error(tr(error.what()).toStdString()); }
                return;
            }
            if (zima::workspace::primitive_definition(committed.feature_kind)) {
                try {
                    static_cast<void>(zima::workspace::commit_primitive(workspace_, kernel_, owner_id,
                        std::move(committed), edit_mode ? zima::workspace::PrimitiveEditMode::Replace
                                                        : zima::workspace::PrimitiveEditMode::Create));
                } catch (const zima::workspace::PrimitiveOperationError& error) {
                    throw std::runtime_error(tr(error.what()).toStdString());
                }
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::Extrusion ||
                committed.feature_kind == zima::document::FeatureKind::Revolution ||
                committed.feature_kind == zima::document::FeatureKind::Feature) {
                const auto* source = workspace_.open_part(owner_id);
                const auto* old = source ? source->session.document().find_container(committed.id) : nullptr;
                const auto mode = !edit_mode ? zima::workspace::ProfileEditMode::Create
                    : old && old->feature_kind == zima::document::FeatureKind::Sketch
                        ? zima::workspace::ProfileEditMode::TransformSketch : zima::workspace::ProfileEditMode::Replace;
                const bool completes_pending = pending_profile_feature_ && pending_profile_feature_->id == committed.id;
                try {
                    zima::workspace::commit_profile(workspace_, kernel_, owner_id, std::move(committed), mode,
                        property_owned_sketch_draft_,zima::workspace::ProfileFailurePolicy::KeepDefinition);
                } catch(const zima::kernel::OrderedUpToError&) {
                    throw;
                } catch (const std::exception& error) {
                    throw std::runtime_error(tr(error.what()).toStdString());
                }
                if (completes_pending) {
                    pending_profile_feature_.reset();
                    pending_profile_transform_original_.reset();
                }
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::Thread) {
                try {
                    static_cast<void>(zima::workspace::commit_opening(workspace_,kernel_,owner_id,std::move(committed),
                        edit_mode?zima::workspace::OpeningEditMode::Replace:zima::workspace::OpeningEditMode::Create));
                } catch (const std::exception& error) { throw std::runtime_error(tr(error.what()).toStdString()); }
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::Fillet || committed.feature_kind == zima::document::FeatureKind::Chamfer) {
                try {
                    static_cast<void>(zima::workspace::commit_edge_treatment(workspace_,kernel_,owner_id,std::move(committed),
                        edit_mode?zima::workspace::EdgeTreatmentEditMode::Replace:zima::workspace::EdgeTreatmentEditMode::Create,
                        edge_treatment_dialog_->dimension_layouts()));
                } catch(const zima::workspace::EdgeTreatmentOperationError& error) {
                    throw std::runtime_error(tr(error.what()).toStdString());
                } catch (const std::exception& error) { throw std::runtime_error(tr(error.what()).toStdString()); }
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::Shell||committed.feature_kind==document::FeatureKind::Infill) {
                try {
                    static_cast<void>(zima::workspace::commit_shell(workspace_,kernel_,owner_id,std::move(committed),
                        edit_mode?zima::workspace::ShellEditMode::Replace:zima::workspace::ShellEditMode::Create));
                } catch (const std::exception& error) { throw std::runtime_error(tr(error.what()).toStdString()); }
                return;
            }
            if (committed.feature_kind == zima::document::FeatureKind::DrillPoint) {
                try {
                    static_cast<void>(zima::workspace::commit_drill_point(workspace_,kernel_,owner_id,std::move(committed),
                        edit_mode?zima::workspace::DrillPointEditMode::Replace:zima::workspace::DrillPointEditMode::Create));
                } catch (const std::exception& error) { throw std::runtime_error(tr(error.what()).toStdString()); }
                return;
            }
            if(committed.feature_kind==zima::document::FeatureKind::SheetForm) {
                try {static_cast<void>(zima::workspace::commit_sheet_form(workspace_,kernel_,owner_id,std::move(committed)));}
                catch(const std::exception& failure){throw std::runtime_error(tr(failure.what()).toStdString());}
                return;
            }
            try {
                static_cast<void>(zima::workspace::commit_imported_feature(
                    workspace_, kernel_, owner_id, std::move(committed)));
            } catch (const std::exception& error) {
                throw std::runtime_error(tr(error.what()).toStdString());
            }
        };
    PrimitivePropertiesDialog* dialog=nullptr;
    if(resuming_profile && !edit_mode && !assembly_cut && retain_creation_scene && retain_creation_scene()) {
        const auto controls=tree_->property("returningProfileControls").value<std::shared_ptr<PreparedProfileControls>>();
        if(controls && controls->dialog && controls->initial==initial) {
            dialog=controls->dialog.data();
            controls->dialog.clear();
            *controls->commit=std::move(commit_profile);
        }
    }
    if(!dialog)dialog=new PrimitivePropertiesDialog(
        initial, edit_mode, (allow_subtract||initial.extrusion.sheet_cut)&&!initial.revolution.sheet_metal,
        std::move(commit_profile),this,std::move(assembly_targets),std::move(selected_targets),assembly_cut);
    *dialog_slot=dialog;
    if(edited_cut)if(auto* project=dialog->findChild<QCheckBox*>("projectAssemblyCut"))
        project->setChecked(edited_cut->project_to_parts);
    if(stock||initial.imported_step.weldment)dialog->set_internal_title(tr("Insert into Body…"));
    if(stock) {
        auto* options=new QComboBox(dialog);
        options->setObjectName("stockSourceChoice");
        options->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        options->setMinimumContentsLength(25);
        for(const auto& item:stock->choices)
            options->addItem(QString::fromStdString(item.label),QString::fromStdString(item.id));
        auto* row=new QFormLayout;
        row->addRow(tr("Source Body or weldment"),options);
        dialog->content_layout()->insertLayout(1,row);
    }
    if(feature_kind==document::FeatureKind::Feature)
        bind_profile_sketch_input(dialog,workspace_,viewer_,state_,property_owned_sketch_draft_,owner_id,workspace_.active_occurrence_path());
    if(feature_kind==zima::document::FeatureKind::SheetForm) {
        const auto& document=part->session.document();
        const auto* body=document.body_owner_for_object(initial.id);
        if(!body)body=document.body_history.find(document.body_history.active_body_id());
        dialog->set_sheet_form_body_origin(body->origin().id);
        dialog->set_sheet_form_definition_request([this,dialog]{
            const auto file=open_file(this,tr("Replace Form definition"),application_settings_.resolved_paths.value("Forms"),
                tr("ZIMA-CAD Part (*.prtz)"),application_settings_.translations);
            if(file.isEmpty())return;
            try {dialog->replace_sheet_form_definition(zima::document::copy_sheet_form_definition(
                zima::document::read_sheet_form_definition(std::filesystem::u8path(file.toStdString()))));}
            catch(const std::exception& failure){state_->setText(tr(failure.what()));}
        });
    }
    if (profile_feature && property_owned_sketch_draft_) {
        dialog->set_profile_sketch_status(*property_owned_sketch_draft_);
        dialog->set_profile_plane_selection(*property_owned_sketch_draft_, [this](auto plane, bool automatic) {
            if (!property_owned_sketch_draft_) return;
            property_owned_sketch_draft_->plane = plane;
            property_owned_sketch_draft_->plane_auto = automatic;
        });
    }
    if(feature_kind==zima::document::FeatureKind::Feature) {
        dialog->set_feature_name_provider([this,owner_id,initial,dialog](zima::document::FeatureType type) {
            const bool wrapping=type==zima::document::FeatureType::Wrapping;
            const bool projection=type==zima::document::FeatureType::Projection;
            const bool surface=dialog->pending_value().feature.planar_surface();
            const bool relief=(wrapping&&dialog->pending_value().feature.wrapping.output==zima::document::WrappingOutput::Relief)||
                (projection&&dialog->pending_value().feature.projection.output==zima::document::ProjectionOutput::Relief);
            const bool same_output=(!wrapping||relief==(initial.feature.wrapping.output==zima::document::WrappingOutput::Relief))&&
                (!projection||relief==(initial.feature.projection.output==zima::document::ProjectionOutput::Relief));
            if(type==initial.feature.type && same_output && surface==initial.feature.planar_surface() && initial.name==initial.feature.automatic_name)
                return initial.name;
            const auto next_name=[&](const zima::document::PartDocument& document) {
                return surface?document.next_numbered_name(tr("Plocha").toStdString(),initial.id):
                    wrapping?document.next_numbered_name(tr(relief?"Wrap relief":"Wrap sketch").toStdString(),initial.id):
                    projection?document.next_numbered_name(tr(relief?"Project relief":"Project sketch").toStdString(),initial.id):
                    next_feature_name(document,type,initial.id);
            };
            const auto* current=workspace_.open_part(owner_id);
            if(current)return next_name(current->session.document());
            if(const auto* assembly=workspace_.open_assembly(owner_id))
                return next_name(assembly->session.document().feature_document());
            return initial.name;
        });
    }
    primitive_parameter_owner_id_ = initial.id;
    profile_phase("dialog setup");
    // An ordinary unchanged Properties OK is a true no-op.  An owned profile
    // is stored separately from its container, however, so returning from the
    // embedded Sketcher may leave unchanged numeric fields with a pending
    // Sketch edit.  Compare that draft with the live definition instead of
    // forcing every Extrusion/Revolution OK through OCCT.
    bool pending_profile_definition = pending_profile_edit;
    if (edit_mode && profile_feature) {
        pending_profile_definition = initial != *edited;
        if (!pending_profile_definition && property_owned_sketch_draft_) {
            const auto& sketches = assembly_cut
                ? assembly->session.document().sketches
                : part->session.document().sketches;
            const auto saved = std::ranges::find(sketches,
                property_owned_sketch_draft_->id,
                &zima::sketcher::Sketch::id);
            pending_profile_definition = saved == sketches.end() ||
                saved->serialized() != property_owned_sketch_draft_->serialized();
        }
    }
    dialog->set_commit_required(pending_profile_definition);
    std::function<zima::document::HistoryContainer(
        const zima::document::HistoryContainer&)> placement_preview;
    const auto prepare_owned_profile_preview = [this](
            zima::document::PartDocument& preview_document,
            const zima::document::HistoryContainer& preview, bool resolve_now = true) {
        const bool extrusion = preview.feature_kind ==
            zima::document::FeatureKind::Extrusion;
        const auto profile_source = preview.feature_kind == zima::document::FeatureKind::Feature ? preview.feature.profile_source : extrusion ? preview.extrusion.profile_source
                                              : preview.revolution.profile_source;
        if (profile_source != zima::document::ProfileSource::Internal) return;
        if(!preview_document.body_history.bodies().empty()){
            const auto* body=preview_document.body_owner_for_object(preview.id);
            const auto body_id=body?body->scope.id:preview_document.body_history.active_body_id();
            // The command's reference packet and pending placement are already
            // Body-local. Resolve this carrier in that same frame; resolving
            // the full Part would re-solve passive Bodies with local inputs and
            // apply the active Body transform again before scene publication.
            if(!body_id.empty())preview_document=preview_document.body_document(body_id);
        }
        const auto& sketch_id = preview.feature_kind == zima::document::FeatureKind::Feature ? preview.feature.sketch_id : extrusion ? preview.extrusion.sketch_id
                                          : preview.revolution.sketch_id;
        // A newly authored profile belongs to the pending container, which is
        // deliberately absent from the committed Body history. body_document()
        // excludes it with the other unregistered objects; restore this exact
        // command draft after extracting the local Body, before resolving it.
        if(property_owned_sketch_draft_ && property_owned_sketch_draft_->id==sketch_id) {
            const auto draft=std::ranges::find(preview_document.sketches,sketch_id,&zima::sketcher::Sketch::id);
            if(draft==preview_document.sketches.end())preview_document.sketches.push_back(*property_owned_sketch_draft_);
            else *draft=*property_owned_sketch_draft_;
        }
        auto sketch = std::find_if(preview_document.sketches.begin(),
            preview_document.sketches.end(), [&](const auto& value) {
                return value.id == sketch_id;
            });
        if (sketch == preview_document.sketches.end()) {
            // Before the first planar placement reference exists there is no
            // user-defined profile plane to present. Creating a default
            // Sketch here used to paint an unrelated XY plane in world space
            // immediately after starting Extrusion/Revolution.
            const bool has_planar_reference = std::any_of(
                preview.placement.references.begin(),
                preview.placement.references.end(), [](const auto& reference) {
                    return !reference.orientation_only &&
                        reference.supports_offset && !reference.perpendicular_distance &&
                        !reference.owner_id.empty();
                });
            if (!has_planar_reference) return;
            // Once the support plane is known, the offset plane and operation
            // dimensions must already work before entering Sketcher even if
            // the empty owned Sketch has not yet been inserted into this
            // transient document.
            auto empty_profile = zima::sketcher::Sketch::create_default();
            empty_profile.id = sketch_id;
            empty_profile.owner_container_id = preview.id;
            preview_document.sketches.push_back(std::move(empty_profile));
            sketch = std::prev(preview_document.sketches.end());
        }
        sketch->owner_container_id = preview.id;
        zima::document::apply_automatic_sketch_work_plane(*sketch,
            preview.placement.references, primitive_reference_geometry_);
        const double next_offset = preview.feature_kind == zima::document::FeatureKind::Feature ? preview.feature.profile_plane_offset : extrusion
            ? preview.extrusion.profile_plane_offset
            : preview.revolution.profile_plane_offset;
        const double offset_delta = next_offset - sketch->plane_offset;
        sketch->resolved_origin.x += sketch->resolved_normal.x * offset_delta;
        sketch->resolved_origin.y += sketch->resolved_normal.y * offset_delta;
        sketch->resolved_origin.z += sketch->resolved_normal.z * offset_delta;
        sketch->plane_offset = next_offset;
        const auto owner = std::find_if(preview_document.history.begin(),
            preview_document.history.end(), [&](const auto& value) {
                return value.id == preview.id;
            });
        if (owner == preview_document.history.end()) {
            // Body-local resolution visits registered history entries only.
            // Register a new preview in the transient document as well.
            preview_document.insert_history_entry(
                zima::document::PartHistoryKind::Feature, preview.id);
            preview_document.history.push_back(preview);
        } else {
            *owner = preview;
        }
        if(resolve_now)preview_document.resolve_constructions(primitive_reference_geometry_);
        // The document resolver is the sole authority for the owned work
        // plane. Reconstructing this frame again from the container's Euler
        // fields made referenced/quarter-rotated profiles consume a second,
        // different interpretation of the same placement and shifted the
        // preview away from the calculated solid.
    };
    const auto make_profile_preview_document=[this,edit_mode,retain_creation_scene](
            const document::PartDocument& source,const document::HistoryContainer& preview) {
        const bool extrusion=preview.feature_kind==document::FeatureKind::Extrusion&&!preview.extrusion.sheet_cut;
        const bool revolution=preview.feature_kind==document::FeatureKind::Revolution&&!preview.revolution.sheet_metal;
        const auto& id=extrusion?preview.extrusion.sketch_id:preview.revolution.sketch_id;
        const auto kind=extrusion?preview.extrusion.profile_source:preview.revolution.profile_source;
        if(edit_mode||(!extrusion&&!revolution)||kind!=document::ProfileSource::Internal||
                !retain_creation_scene||!retain_creation_scene()||!property_owned_sketch_draft_||
                property_owned_sketch_draft_->id!=id||property_owned_sketch_draft_->owner_container_id!=preview.id||
                !property_owned_sketch_draft_->external_references.empty()||
                !property_owned_sketch_draft_->plane_reference_owner_id.empty())return source;
        // A new private profile has no previous history to edit. Its exact
        // placement supports already belong to the command's Body-local input.
        // Keep authored metadata, but do not copy/resolve unrelated material.
        document::PartDocument carrier;
        carrier.document_id=source.document_id;carrier.name=source.name;
        carrier.document_units=source.document_units;carrier.document_precision=source.document_precision;
        carrier.dimension_identifiers=source.dimension_identifiers;carrier.dimension_layouts=source.dimension_layouts;
        carrier.user_parameters=source.user_parameters;carrier.user_parameter_order=source.user_parameter_order;
        carrier.user_parameter_labels=source.user_parameter_labels;carrier.user_parameter_values=source.user_parameter_values;
        carrier.relations=source.relations;
        carrier.sketches.push_back(*property_owned_sketch_draft_);
        return carrier;
    };
    std::function<bool()> current_point_input;
    if(assembly && assembly_cut_index && initial.feature_kind==document::FeatureKind::Feature &&
            initial.feature.type==document::FeatureType::Point &&
            workspace_.active_document_id()==workspace_.displayed_document_id() &&
            workspace_.active_occurrence_path().empty() && active_sketch_id_.empty() &&
            !part_rollback_ && !derived_copy_assembly_preview_) {
        current_point_input=[this,owner_id,container_id,index=*assembly_cut_index,
                identity=assembly->runtime_identity,generation=assembly->session.data_generation()] {
            const auto* source=workspace_.open_assembly(owner_id);
            return source && source->runtime_identity==identity && source->session.data_generation()==generation &&
                workspace_.active_document_id()==owner_id && workspace_.displayed_document_id()==owner_id &&
                workspace_.active_occurrence_path().empty() && active_sketch_id_.empty() &&
                !part_rollback_ && !derived_copy_assembly_preview_ && assembly_cut_rollback_ &&
                assembly_cut_rollback_->assembly_document_id==owner_id &&
                assembly_cut_rollback_->cut_id==container_id && assembly_cut_rollback_->cut_index==index;
        };
    }
    const auto prepared_point_input=std::make_shared<std::optional<zima::kernel::ViewerMesh>>();
    const auto take_prepared_point_input=[prepared_point_input,current_point_input]() -> std::optional<zima::kernel::ViewerMesh> {
        if(current_point_input && current_point_input())
            return std::exchange(*prepared_point_input,std::nullopt);
        prepared_point_input->reset();
        return std::nullopt;
    };
    const auto empty_reference_sketch=[](const sketcher::Sketch& sketch) {
        return sketch.points.empty() && sketch.segments.empty() && sketch.circles.empty() && sketch.arcs.empty() &&
            sketch.ellipses.empty() && sketch.elliptical_arcs.empty() && sketch.bsplines.empty() &&
            sketch.import_blocks.empty() && sketch.curve_supports.empty() && sketch.curve_trims.empty() &&
            sketch.offsets.empty() && sketch.texts.empty() && sketch.symbols.empty() &&
            sketch.external_references.empty() && sketch.constraints.empty() && sketch.dimensions.empty() &&
            sketch.corner_radii.empty() && sketch.reference_images.empty() && !sketch.drawing_template;
    };
    const bool prepare_point_native_input=[&] {
        if(!current_point_input || initial.feature.profile_source!=document::ProfileSource::Internal ||
                !property_owned_sketch_draft_ || property_owned_sketch_draft_->id!=initial.feature.sketch_id ||
                !empty_reference_sketch(*property_owned_sketch_draft_))return false;
        const auto& sketches=assembly->session.document().sketches;
        const auto saved=std::ranges::find(sketches,initial.feature.sketch_id,&sketcher::Sketch::id);
        return saved!=sketches.end() && empty_reference_sketch(*saved);
    }();
    const auto reused_point_input=std::make_shared<std::optional<PreparedPropertiesInput>>();
    if(prepared_properties_input_) {
        auto& cached=*prepared_properties_input_;
        if(cached.kind==PreparedPropertiesInput::Kind::PointFeature&&
                prepare_point_native_input&&restore_edit_scene&&cached.container_id==container_id&&
                cached.view==viewer_&&cached.normal_scene_current()&&viewer_->has_retained_scene(cached.scene_key))
            *reused_point_input=std::move(prepared_properties_input_);
        else {
            if(cached.view)cached.view->discard_retained_scene(cached.scene_key);
            retire_reference_geometry(std::move(cached.references));
        }
        prepared_properties_input_.reset();
    }
    const auto restore_point_input=[this,reused_point_input,current_point_input,owner_id] {
        if(!*reused_point_input||!current_point_input||!current_point_input()||
                !(*reused_point_input)->presentation_current())return false;
        if(!viewer_->restore_retained_scene((*reused_point_input)->scene_key,owner_id+":properties"))return false;
        viewer_->setProperty("pointPropertiesInputRestoreCount",
            viewer_->property("pointPropertiesInputRestoreCount").toULongLong()+1);
        return true;
    };
    const auto targetless_surface_profile=[](const document::HistoryContainer& value) {
        return value.feature_kind==document::FeatureKind::Feature &&
            ((value.feature.type==document::FeatureType::Projection && value.feature.projection.targets.empty() &&
              value.feature.projection.direction!=document::ProjectionDirection::Reference) ||
             (value.feature.type==document::FeatureType::Wrapping && !value.feature.wrapping.target));
    };
    const auto update_owned_profile_context_preview = [this,dialog,owner_id,retain_creation_scene,current_point_input,empty_reference_sketch,targetless_surface_profile](
            zima::document::PartDocument& preview_document,
            const zima::document::HistoryContainer& preview,
            bool resolve_now = true) {
        const bool extrusion = preview.feature_kind ==
            zima::document::FeatureKind::Extrusion;
        const auto sketch_id = preview.feature_kind == zima::document::FeatureKind::Feature ? preview.feature.sketch_id : extrusion ? preview.extrusion.sketch_id
                                          : preview.revolution.sketch_id;
        auto sketch = std::find_if(preview_document.sketches.begin(),
            preview_document.sketches.end(), [&](const auto& value) {
                return value.id == sketch_id;
            });
        if (sketch == preview_document.sketches.end()) return;
        auto plane = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Plane);
        plane.id = preview.id;
        plane.entity_id = preview.feature_id;
        plane.entity_parent_id = preview.id;
        plane.container_origin = preview.container_origin;
        plane.name = tr("Rovina").toStdString();
        plane.origin = {preview.placement.x, preview.placement.y,
                        preview.placement.z};
        plane.rotation = {preview.placement.rotation_x,
                          preview.placement.rotation_y,
                          preview.placement.rotation_z};
        plane.absolute_rotation = {preview.placement.absolute_rotation_x,
                                   preview.placement.absolute_rotation_y,
                                   preview.placement.absolute_rotation_z};
        plane.orientation_back = preview.placement.orientation_back;
        plane.orientation_quarter_turns =
            preview.placement.orientation_quarter_turns;
        plane.base_plane = sketch->plane == zima::sketcher::SketchPlane::XY
            ? zima::document::LocalDatumPlane::XY
            : sketch->plane == zima::sketcher::SketchPlane::XZ
                ? zima::document::LocalDatumPlane::XZ
                : zima::document::LocalDatumPlane::YZ;
        plane.offset = sketch->plane_offset;
        plane.reference_valid = true;
        preview_document.constructions.push_back(plane);
        if(resolve_now) {
            // A reference Feature's work-plane carrier consumes only its
            // placement and preceding construction supports when the private
            // Sketch has no external or legacy plane inputs. Preserve the existing resolver, but do
            // not copy a complete Assembly packet into this tiny private Part.
            // Authored profiles and other history retain the full input.
            const bool ordinary_profile=
                (preview.feature_kind==document::FeatureKind::Extrusion&&!preview.extrusion.sheet_cut&&
                 preview.extrusion.profile_source==document::ProfileSource::Internal)||
                (preview.feature_kind==document::FeatureKind::Revolution&&!preview.revolution.sheet_metal&&
                 preview.revolution.profile_source==document::ProfileSource::Internal);
            const bool empty_reference_profile=((retain_creation_scene && retain_creation_scene()) ||
                (current_point_input && current_point_input())) &&
                ((ordinary_profile&&sketch->external_references.empty()&&sketch->plane_reference_owner_id.empty()) ||
                (preview.feature_kind==document::FeatureKind::Feature &&
                (preview.feature.type==document::FeatureType::Point ||
                 preview.feature.type==document::FeatureType::Axis ||
                 preview.feature.type==document::FeatureType::Plane ||
                 (preview.feature.type==document::FeatureType::Sketch&&sketch->plane_reference_owner_id.empty()) ||
                 ((preview.feature.type==document::FeatureType::Projection ||
                   preview.feature.type==document::FeatureType::Wrapping) &&
                  preview.feature.profile_source==document::ProfileSource::Internal && sketch->plane_reference_owner_id.empty())))) &&
                preview_document.history.size()==1 &&
                preview_document.sketches.size()==1 &&
                (ordinary_profile || empty_reference_sketch(*sketch) ||
                 (preview.feature.type==document::FeatureType::Sketch&&
                  preview.feature.profile_source==document::ProfileSource::Internal&&
                  sketch->external_references.empty()&&sketch->plane_reference_owner_id.empty()));
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_FEATURE_PREVIEW"))
                std::fprintf(stderr,"Feature work-plane isolation eligible=%d history=%zu constructions=%zu sketches=%zu empty=%d current_point=%d\n",
                    empty_reference_profile,preview_document.history.size(),preview_document.constructions.size(),
                    preview_document.sketches.size(),empty_reference_sketch(*sketch),current_point_input&&current_point_input());
            if(empty_reference_profile) {
                auto requested=preview.placement.references;
                for(const auto& construction:preview_document.constructions)
                    append_construction_constraint_references(requested,construction);
                kernel::ViewerReferenceGeometry references;
                if(!requested.empty())
                    references=document::PlacementReferenceGeometryIndex(primitive_placement_geometry(),
                        requested).select(requested);
                std::optional<document::PartDocument> oracle;
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_WORK_PLANE_ORACLE")) {
                    oracle=preview_document;oracle->resolve_constructions(primitive_reference_geometry_);
                }
                preview_document.resolve_constructions(std::move(references));
                if(oracle) {
                    const bool equal=preview_document.history==oracle->history&&
                        preview_document.constructions==oracle->constructions&&
                        preview_document.reference_errors==oracle->reference_errors&&
                        preview_document.sketches.front().serialized()==oracle->sketches.front().serialized();
                    viewer_->setProperty("featureWorkPlaneOracleComparisons",
                        viewer_->property("featureWorkPlaneOracleComparisons").toULongLong()+1);
                    if(!equal) {
                        viewer_->setProperty("featureWorkPlaneOracleFailure",true);
                        throw std::runtime_error("Selected work-plane supports differ from the complete native input");
                    }
                }
            } else preview_document.resolve_constructions(primitive_reference_geometry_);
        }
        // Body resolution replaces the document, including the Sketch vector.
        sketch = std::find_if(preview_document.sketches.begin(), preview_document.sketches.end(),
            [&](const auto& value) { return value.id == sketch_id; });
        if (sketch == preview_document.sketches.end()) return;
        // The temporary Body carrier is not a source document. Keep attachment
        // references owned by the real Part when returning its resolved draft
        // to Sketcher or comparing an unchanged Properties confirmation.
        if(preview.feature_kind==document::FeatureKind::Revolution&&
                preview.revolution.sheet_metal&&preview.revolution.sheet_attachment)
            for(auto& reference:sketch->external_references)
                if(reference.id.starts_with(sketch_id+":attachment:")&&
                        reference.source_document_id==preview_document.document_id)
                    reference.source_document_id=owner_id;
        if (property_owned_sketch_draft_ &&
            property_owned_sketch_draft_->id == sketch_id) {
            // The preview document already contains the current local draft.
            // Reproject its immutable sources when the destination frame changes,
            // then return the whole resolved Sketch to the embedded editor.
            auto& draft = *property_owned_sketch_draft_;
            const bool frame_changed = draft.resolved_origin != sketch->resolved_origin ||
                draft.resolved_x_axis != sketch->resolved_x_axis ||
                draft.resolved_y_axis != sketch->resolved_y_axis ||
                draft.resolved_normal != sketch->resolved_normal;
            if (frame_changed && !sketch->external_references.empty()) {
                // body_document() gives its local carrier the Body ID. Source
                // queries still belong to the real open Part, not that carrier.
                const auto* source_part=workspace_.open_part(owner_id);
                const auto* profile_body=source_part
                    ?source_part->session.document().body_owner_for_object(preview.id):nullptr;
                static_cast<void>(workspace::refresh_sketch_reference_snapshot(workspace_,
                    owner_id,*sketch,true,profile_body?profile_body->scope.id:sketch_properties_body_id_));
                draft = *sketch;
            } else {
                // Preserve the established local-draft ownership for profiles
                // without a reference reprojection, including attached sheets.
                if(preview.revolution.sheet_metal&&preview.revolution.sheet_attachment)draft=*sketch;
                draft.plane = sketch->plane;
                draft.plane_offset = sketch->plane_offset;
                draft.resolved_origin = sketch->resolved_origin;
                draft.resolved_x_axis = sketch->resolved_x_axis;
                draft.resolved_y_axis = sketch->resolved_y_axis;
                draft.resolved_normal = sketch->resolved_normal;
            }
        }
        dialog->set_profile_sketch_status(*sketch);
        // Extrusion/Revolution use the owned Sketch's resolved work plane,
        // which may differ from the generic container frame (notably for a
        // manually entered triad of built-in Origin planes).  The cyan
        // offset-plane preview must be built from that final Sketch frame,
        // otherwise only the highlighted source FRONT plane is visible and
        // FRONT/BACK, quarter-turn and profile offset appear to do nothing.
        auto& resolved_plane = preview_document.constructions.back();
        const auto axes = zima::document::sketch_container_frame_axes(*sketch);
        const auto resolved_rotation = euler_degrees_from_frame_columns(
            axes[0], axes[1], axes[2]);
        resolved_plane.base_plane = sketch->plane == zima::sketcher::SketchPlane::XY
            ? zima::document::LocalDatumPlane::XY : sketch->plane == zima::sketcher::SketchPlane::XZ
            ? zima::document::LocalDatumPlane::XZ : zima::document::LocalDatumPlane::YZ;
        resolved_plane.rotation = resolved_rotation;
        resolved_plane.absolute_rotation = resolved_rotation;
        resolved_plane.direction = sketch->resolved_normal;
        resolved_plane.entity_origin = sketch->resolved_origin;
        resolved_plane.origin = {
            sketch->resolved_origin.x -
                sketch->resolved_normal.x * sketch->plane_offset,
            sketch->resolved_origin.y -
                sketch->resolved_normal.y * sketch->plane_offset,
            sketch->resolved_origin.z -
                sketch->resolved_normal.z * sketch->plane_offset};
        // This Plane is a display carrier derived from the owned Sketch, not
        // an independently constrained model object. resolve_constructions()
        // therefore (correctly for persisted constructions) marks its empty
        // reference set unresolved. Restore validity only for this transient
        // carrier so construction_viewer_mesh() emits the actual offset plane
        // instead of stopping after the editing Origin frame.
        resolved_plane.reference_valid = true;
        if (preview.feature_kind == zima::document::FeatureKind::Feature) {
            primitive_origin_preview_mesh_=
                preview_document.feature_result_mesh(preview);
            // Modeling/Sketch/Plane already publish the live container Origin
            // below. Forcing their result point visible as well leaves the
            // former support-plane point beside the moved Origin after a
            // second placement reference or offset edit. Point and Axis are
            // the only types whose result point is itself authored geometry.
            if(preview.feature.type==zima::document::FeatureType::Point ||
               preview.feature.type==zima::document::FeatureType::Axis) {
                const auto point=std::ranges::find_if(
                    primitive_origin_preview_mesh_->points,[&](const auto& item) {
                        return item.reference.owner_id==preview.id&&
                            item.reference.semantic_key=="point";
                    });
                if(point!=primitive_origin_preview_mesh_->points.end()) {
                    point->always_visible=true;point->label=preview.name;
                } else {
                    // Axis interpretation of a cylindrical face has no planar
                    // owned Sketch carrier. Its editing Origin is still real
                    // transient context and must not disappear merely because
                    // the persisted Point/Text switches are no longer exposed.
                    primitive_origin_preview_mesh_->points.push_back(
                        zima::document::container_origin_marker(preview,true));
                }
            }
            else
                std::erase_if(primitive_origin_preview_mesh_->points,[&](const auto& point) {
                    return point.reference.owner_id==preview.id&&
                        point.reference.semantic_key=="point";
                });
            zima::document::PartDocument carrier;
            if(preview.feature.type==zima::document::FeatureType::Axis) {
                // Axis has no work plane, but retains the full editable Origin.
                resolved_plane.kind=zima::document::ConstructionKind::Point;
                resolved_plane.reference_valid=false;
                resolved_plane.origin={preview.placement.x,preview.placement.y,preview.placement.z};
                resolved_plane.rotation={preview.placement.rotation_x,preview.placement.rotation_y,preview.placement.rotation_z};
                resolved_plane.absolute_rotation=resolved_plane.rotation;
            }
            carrier.constructions.push_back(resolved_plane);
            append_mesh(*primitive_origin_preview_mesh_,carrier.construction_viewer_mesh(plane.id));
            if(preview.feature.type!=zima::document::FeatureType::Point &&
               preview.feature.type!=zima::document::FeatureType::Axis) {
                const auto origin_marker=std::ranges::find_if(
                    primitive_origin_preview_mesh_->points,[&](const auto& point) {
                        return point.always_visible&&
                            point.reference.owner_id==preview.container_origin.id&&
                            point.reference.semantic_key=="point";
                    });
                if(origin_marker!=primitive_origin_preview_mesh_->points.end())
                    origin_marker->label=preview.name;
            }
            if(preview.feature.uses_sketch()&&preview.feature.type!=zima::document::FeatureType::Projection&&
                    !(preview.feature.type==zima::document::FeatureType::Modeling&&
                      preview.feature.result_type==zima::document::ProfileResultType::Thin)) {
                // Rollback hides saved output; show the pending owned geometry.
                // Thin solids already show both physical wall boundaries in
                // their operation wire. Their source profile is not a third
                // wall boundary; it remains visible in the Sketch editor.
                auto profile_mesh=sketch->viewer_mesh();
                sketch->filter_hidden_3d_geometry(profile_mesh);
                keep_only_inactive_sketch_profile(profile_mesh,preview.id);
                // Wrapping needs both the authored planar profile and its
                // mapped result while positioning, even behind the target.
                if(preview.feature.type==zima::document::FeatureType::Wrapping)
                    for(auto& edge:profile_mesh.edges) {edge.overlay=true;edge.color="#00D1FF";}
                append_mesh(*primitive_origin_preview_mesh_,std::move(profile_mesh));
            }
        } else primitive_origin_preview_mesh_=preview_document.construction_viewer_mesh(plane.id);
        // The temporary Plane publishes its own generic offset dimension.
        // Feature Properties rebuild the operation dimensions below from the
        // feature policy; retaining both sources painted the same value twice.
        primitive_origin_preview_mesh_->dimensions.clear();
        const double profile_offset = preview.feature_kind == zima::document::FeatureKind::Feature ? preview.feature.profile_plane_offset : extrusion
            ? preview.extrusion.profile_plane_offset
            : preview.revolution.profile_plane_offset;
        const auto start = sketch->resolved_origin;
        const auto normal = sketch->resolved_normal;
        const auto base = zima::kernel::Vec3{
            start.x - normal.x * profile_offset,
            start.y - normal.y * profile_offset,
            start.z - normal.z * profile_offset};
        const auto front = sketch->resolved_x_axis;
        constexpr double witness_length = 8.0;
        const auto append_dimension = [&](const zima::kernel::Vec3& first,
                                           const zima::kernel::Vec3& second,
                                           double value,
                                           std::string key,
                                           double witness_sign) {
            const zima::kernel::Vec3 witness{
                front.x * witness_length * witness_sign,
                front.y * witness_length * witness_sign,
                front.z * witness_length * witness_sign};
            zima::kernel::ViewerDimension dimension{
                first, second,
                {first.x + witness.x, first.y + witness.y,
                 first.z + witness.z},
                {second.x + witness.x, second.y + witness.y,
                 second.z + witness.z},
                value, {preview.id, std::move(key), {}}, {}};
            const zima::kernel::Vec3 direction{
                second.x - first.x, second.y - first.y,
                second.z - first.z};
            dimension.plane_normal = {
                direction.y * front.z - direction.z * front.y,
                direction.z * front.x - direction.x * front.z,
                direction.x * front.y - direction.y * front.x};
            primitive_origin_preview_mesh_->dimensions.push_back(
                std::move(dimension));
        };
        const bool display_profile_offset = extrusion
            ? extrusion_profile_offset_dimension_value(
                  preview.extrusion).has_value()
            : std::abs(profile_offset) > 1.0e-12;
        if (display_profile_offset) {
            append_dimension(base, start, profile_offset,
                "parameter:profile_offset", 1.0);
        }
        if (extrusion) {
            zima::kernel::Vec3 direction = normal;
            if (preview.extrusion.direction ==
                    zima::document::ExtrusionDirection::Reverse) {
                direction = {-direction.x, -direction.y, -direction.z};
            }
            const auto along = [&](double distance) {
                return zima::kernel::Vec3{
                    start.x + direction.x * distance,
                    start.y + direction.y * distance,
                    start.z + direction.z * distance};
            };
            if (const auto length = extrusion_length_dimension_value(
                    preview.extrusion, false)) {
                append_dimension(start,
                    along(*length), *length,
                    "parameter:length_forward", -1.0);
            }
            if (const auto length = extrusion_length_dimension_value(
                    preview.extrusion, true)) {
                append_dimension(start,
                    along(-*length), *length,
                    preview.extrusion.extent_mode ==
                            zima::document::ProfileExtentMode::Symmetric
                        ? "parameter:length_forward"
                        : "parameter:length_reverse", -1.0);
            }
        }
        if(preview.feature_kind==zima::document::FeatureKind::Feature) {
            auto cues=feature_view_cues(preview,*sketch,viewer_->transient_edges());
            primitive_origin_preview_mesh_->dimensions=std::move(cues.dimensions.dimensions);
            viewer_->set_extent_manipulators(std::move(cues.handles));
            viewer_->set_operation_direction_indicators(std::move(cues.directions));
        }
        viewer_->set_feature_preview_owners({plane.entity_id});
    };
    struct ExtentDragBaseline {
        double offset{};
        double length{};
        double reverse_length{};
        bool reversed{};
        zima::document::ProfileExtentMode extent_mode{
            zima::document::ProfileExtentMode::OneSide};
        zima::sketcher::SketchPlane profile_plane{
            zima::sketcher::SketchPlane::XY};
    };
    auto extent_drag_baseline = std::make_shared<ExtentDragBaseline>();
    const auto publish_extrusion_extent = [this, extent_drag_baseline](
            const zima::document::PartDocument& preview_document,
            const zima::document::HistoryContainer& preview) {
        const auto sketch = std::find_if(preview_document.sketches.begin(),
            preview_document.sketches.end(), [&](const auto& value) {
                return value.id == preview.extrusion.sketch_id;
            });
        if (sketch == preview_document.sketches.end()) {
            viewer_->set_extent_manipulator(std::nullopt);
            return;
        }
        extent_drag_baseline->profile_plane = sketch->plane;
        auto direction = sketch->resolved_normal;
        if (preview.extrusion.direction ==
                zima::document::ExtrusionDirection::Reverse) {
            direction = {-direction.x, -direction.y, -direction.z};
        }
        const bool editable_length = extrusion_length_dimension_value(
            preview.extrusion, false).has_value();
        const bool second_side = preview.extrusion.extent_mode !=
            zima::document::ProfileExtentMode::OneSide;
        const bool editable_reverse = extrusion_length_dimension_value(
            preview.extrusion, true).has_value();
        std::vector<zima::viewer::ExtentManipulator> manipulators;
        // Up-to and Through-all have no editable numeric length.  They show
        // only the direction arrow; a fixed endpoint would look like a
        // draggable length handle and would compete with the profile-offset
        // point at the same origin.
        if (editable_length) {
            manipulators.push_back({"profile_start", "length_forward",
                sketch->resolved_origin, direction,
                preview.extrusion.length_forward, false});
        }
        if (second_side) {
            const zima::kernel::Vec3 reverse_direction{
                -direction.x, -direction.y, -direction.z};
            if (editable_reverse) {
                manipulators.push_back({"profile_start",
                    preview.extrusion.extent_mode ==
                            zima::document::ProfileExtentMode::Symmetric
                        ? "length_forward" : "length_reverse",
                    sketch->resolved_origin, reverse_direction,
                    preview.extrusion.extent_mode ==
                            zima::document::ProfileExtentMode::Symmetric
                        ? preview.extrusion.length_forward
                        : preview.extrusion.length_reverse,
                    false});
            }
        }
        viewer_->set_extent_manipulators(std::move(manipulators));
        std::vector<zima::viewer::OperationDirectionIndicator> indicators;
        if (!editable_length) indicators.push_back(
            {sketch->resolved_origin, direction, {}, 0.0, false});
        if (second_side && !editable_reverse) indicators.push_back(
            {sketch->resolved_origin,
             {-direction.x, -direction.y, -direction.z}, {}, 0.0, false});
        viewer_->set_operation_direction_indicators(std::move(indicators));
    };
    const auto publish_revolution_direction = [this](
            const zima::document::PartDocument& preview_document,
            const zima::document::HistoryContainer& preview) {
        const auto sketch = std::find_if(preview_document.sketches.begin(),
            preview_document.sketches.end(), [&](const auto& value) {
                return value.id == preview.revolution.sketch_id;
            });
        if (sketch == preview_document.sketches.end()) {
            viewer_->set_operation_direction_indicator(std::nullopt);
            return;
        }
        auto frame = revolution_cue_frame(
            *sketch, preview.revolution.axis_segment_id);
        if (!frame) {
            viewer_->set_operation_direction_indicator(std::nullopt);
            viewer_->set_extent_manipulator(std::nullopt);
            return;
        }
        auto axis = frame->axis;
        if (preview.revolution.direction ==
                zima::document::ExtrusionDirection::Reverse) {
            axis = {-axis.x, -axis.y, -axis.z};
        }
        const auto radial = frame->radial;
        const zima::kernel::Vec3 tangent{
            axis.y * radial.z - axis.z * radial.y,
            axis.z * radial.x - axis.x * radial.z,
            axis.x * radial.y - axis.y * radial.x};
        std::vector<zima::viewer::OperationDirectionIndicator> indicators;
        std::vector<zima::viewer::ExtentManipulator> handles;
        const auto append_side = [&](double degrees, const char* key, double sign) {
            const double signed_degrees = degrees * sign;
            indicators.push_back({frame->center, axis, radial,
                signed_degrees, true});
            const double radians = signed_degrees *
                std::numbers::pi / 180.0;
            const zima::kernel::Vec3 endpoint{
                frame->center.x + radial.x * std::cos(radians) +
                    tangent.x * std::sin(radians),
                frame->center.y + radial.y * std::cos(radians) +
                    tangent.y * std::sin(radians),
                frame->center.z + radial.z * std::cos(radians) +
                    tangent.z * std::sin(radians)};
            zima::kernel::Vec3 endpoint_tangent{
                -radial.x * std::sin(radians) +
                    tangent.x * std::cos(radians),
                -radial.y * std::sin(radians) +
                    tangent.y * std::cos(radians),
                -radial.z * std::sin(radians) +
                    tangent.z * std::cos(radians)};
            endpoint_tangent = {endpoint_tangent.x * sign,
                endpoint_tangent.y * sign, endpoint_tangent.z * sign};
            handles.push_back({key, {}, endpoint, endpoint_tangent, 0.0, true});
        };
        append_side(preview.revolution.angle_degrees,
            "revolution_angle_forward", 1.0);
        if (preview.revolution.extent_mode ==
                zima::document::ProfileExtentMode::TwoSides) {
            append_side(preview.revolution.angle_reverse,
                "revolution_angle_reverse", -1.0);
        } else if (preview.revolution.extent_mode ==
                zima::document::ProfileExtentMode::Symmetric) {
            append_side(preview.revolution.angle_degrees,
                "revolution_angle_symmetric", -1.0);
        }
        viewer_->set_operation_direction_indicators(std::move(indicators));
        viewer_->set_extent_manipulators(std::move(handles));
    };
    // A private Sketch cannot change its Part's preceding history. Reuse
    // only the unaugmented, Body-local packet from this same creation.
    // External bindings and changes to the source/view take the full path.
    auto returned_references=std::exchange(owned_sketch_references_,std::nullopt);
    const bool retain_local_references=part && retain_creation_scene &&
        feature_kind==document::FeatureKind::Feature &&
        std::ranges::none_of(initial.placement.references,
            [](const auto& reference){return bool(reference.external_source);});
    const bool reuse_local_references=returned_references && retain_local_references &&
        resuming_profile && returned_references->container_id==initial.id &&
        returned_references->view==viewer_ && returned_references->source_current();
    if(returned_references && !reuse_local_references)
        retire_reference_geometry(std::move(returned_references->geometry));
    if (supports_placement_reference_picking(feature_kind)) {
        // Universal container placement: Part features and Assembly cuts use
        // the same persisted reference rows and the same DOF solver.
        zima::kernel::ViewerReferenceGeometry reference_geometry;
        if(reuse_local_references) {
            reference_geometry=std::move(returned_references->geometry);
            profile_phase("retained Part references");
        } else if (part != nullptr) {
            const auto& calculated = part->session.calculated_boundaries();
            if(dialog->is_sheet_revolution()) {
                // Sheet attachments consume the current boundary, joining
                // skins and exact endpoint/midpoint datums, as Bend does.
                // Original-only feature packets omit the midpoint entry.
                const auto* rollback_input=edit_mode&&part_rollback_&&
                        part_rollback_->part_document_id==part->session.document().document_id&&
                        part_rollback_->input_body?&*part_rollback_->input_body:nullptr;
                if(const auto* input=rollback_input?rollback_input:
                        workspace::calculated_operation_input(part->session,edit_mode?initial.id:std::string{}))
                    reference_geometry=document::sheet_attachment_reference_geometry(input->mesh);
            } else reference_geometry = construction_reference_source_geometry(calculated);
            const auto& document = part->session.document();
            if(!calculated.empty())reference_geometry=zima::document::solid_state_editor_reference_geometry(
                document,calculated.back(),initial.id,std::move(reference_geometry));
            append_reference_geometry(reference_geometry,
                document.sketch_placement_reference_geometry(initial.id));
            append_reference_geometry(reference_geometry,
                document.origin_viewer_mesh().original_references);
            append_reference_geometry(reference_geometry,
                document.construction_viewer_mesh().original_references);
            append_reference_geometry(reference_geometry,
                document.history_origin_reference_geometry_before(initial.id));
            std::set<std::string> preceding_container_ids;
            for (const auto& container : document.history) {
                if (container.id == initial.id) break;
                preceding_container_ids.insert(container.container_origin.id);
            }
            append_reference_geometry(reference_geometry,
                local_container_context_mesh(document, preceding_container_ids,
                    false, true).original_references);
            const auto* body = document.body_owner_for_object(initial.id);
            const auto body_id = body ? body->scope.id : document.body_history.active_body_id();
            if (!body_id.empty()) reference_geometry = document.construction_reference_geometry_for(
                body_id, std::move(reference_geometry));
            // Returning from an owned Sketch recreates Properties. Its pending
            // external bindings still own their exact source packets, which
            // are absent from this Part's calculated geometry. Restore those
            // inputs in the same Body frame used during reference entry.
            append_placement_entry_geometry(reference_geometry,
                initial.placement.references, &document, body_id);
        } else if(*reused_point_input) {
            reference_geometry=std::move((*reused_point_input)->references);
            profile_phase("Assembly retained Point references");
        } else {
            auto document = assembly->session.document();
            profile_phase("Assembly definition copy");
            if(assembly_cut_index) {
                document=assembly_input_before_feature(document,initial.id);
            }
            auto datums=document.origin_viewer_mesh().original_references;
            append_reference_geometry(datums,document.construction_viewer_mesh().original_references);
            profile_phase("Assembly datum preparation");
            const auto* published=!assembly_cut_index?prepared_active_assembly_references(workspace_,*viewer_,owner_id):nullptr;
            if(published) {
                // Follow the existing Derived Copy packet path: copy the
                // published prefix once with room for its small datum suffix.
                // Appending Origin rows must not relocate the whole scene.
                const auto& prepared=*published;
                reference_geometry.vertices.reserve(prepared.vertices.size()+datums.vertices.size());
                reference_geometry.triangles.reserve(prepared.triangles.size()+datums.triangles.size());
                reference_geometry.triangle_references.reserve(prepared.triangle_references.size()+datums.triangle_references.size());
                reference_geometry.edges.reserve(prepared.edges.size()+datums.edges.size());
                reference_geometry.points.reserve(prepared.points.size()+datums.points.size());
                reference_geometry.axes.reserve(prepared.axes.size()+datums.axes.size());
                reference_geometry.vertices=prepared.vertices;
                reference_geometry.triangles=prepared.triangles;
                reference_geometry.triangle_references=prepared.triangle_references;
                reference_geometry.edges=prepared.edges;
                reference_geometry.points=prepared.points;
                reference_geometry.axes=prepared.axes;
                profile_phase("Assembly reference packet copy");
            } else if(prepare_point_native_input) {
                // Match the exact input bodies used by the first publication.
                // Keep its native display packet before adding app-owned
                // Sketch/Origin/inspection layers in refresh_scene().
                for(auto& component:document.components)
                    if(const auto found=edited_cut->input_component_bodies.find(component.occurrence_id);
                            found!=edited_cut->input_component_bodies.end())component.calculated_source=found->second;
                *prepared_point_input=document.build_scene();
                reference_geometry=assembly::scene_reference_geometry(document,(*prepared_point_input)->original_references);
            } else reference_geometry=document.build_drawing_scene().original_references;
            append_reference_geometry(reference_geometry,std::move(datums));
            profile_phase("Assembly reference datums");
        }
        // Ordinary Extrusion never consumes the sheet attachment packet.
        // Retain its common placement inputs once, without a second full STEP copy.
        set_primitive_reference_geometry(std::move(reference_geometry));
        if (feature_kind != zima::document::FeatureKind::Extrusion) {
            if((assembly || retain_local_references) && feature_kind==document::FeatureKind::Feature)
                dialog->borrow_sheet_reference_geometry(primitive_reference_geometry_);
            else dialog->set_sheet_reference_geometry(primitive_reference_geometry_);
        }
        if(feature_kind==zima::document::FeatureKind::SheetForm)dialog->set_sheet_form_draft_resolver([this,owner_id](auto& feature) {
            const auto* owner=workspace_.open_part(owner_id);if(!owner)return false;
            return zima::workspace::resolve_sheet_form_draft(owner->session,feature);
        });
        if(part)dialog->set_sheet_default_thickness(zima::document::sheet_metal_defaults(part->session.document()).thickness_mm.value_or(1));
        dialog->set_reference_request_callback(
            [this,dialog](std::size_t index) {
                if((dialog->mech_keyway_panel()||dialog->pending_value().feature.type==zima::document::FeatureType::Projection||dialog->pending_value().feature.type==zima::document::FeatureType::Wrapping)&&feature_reference_end_){auto finish=feature_reference_end_;finish();}
                start_primitive_reference_selection(index,dialog->mech_keyway_panel()!=nullptr);
            });
        dialog->set_reference_highlights_changed_callback([this, dialog] {
            viewer_->set_constraint_reference_highlights(
                {}, highlighted_reference_edge_keys(*dialog));
        });
        primitive_reference_dialog_ = dialog;
        profile_phase("reference setup");
        // Opening edits (including View dimensions) keep the user's camera.
        const bool fit_new_basic_preview = !edit_mode &&
            feature_kind != document::FeatureKind::Infill &&
            feature_kind != zima::document::FeatureKind::MechKeyway &&
            feature_kind != zima::document::FeatureKind::MechVPulley &&
            feature_kind != zima::document::FeatureKind::MechGroove &&
            feature_kind != zima::document::FeatureKind::MechSpline &&
            feature_kind != zima::document::FeatureKind::TwistedSheet &&
            feature_kind != zima::document::FeatureKind::SheetForm &&
            feature_kind != zima::document::FeatureKind::Thread &&
            feature_kind != zima::document::FeatureKind::Extrusion &&
            feature_kind != zima::document::FeatureKind::Revolution &&
            feature_kind != zima::document::FeatureKind::Feature &&
            feature_kind != zima::document::FeatureKind::Fillet &&
            feature_kind != zima::document::FeatureKind::Chamfer;
        const bool defer_profile_scene_refresh =
            (feature_kind == zima::document::FeatureKind::Extrusion ||
            feature_kind == zima::document::FeatureKind::Revolution || feature_kind == zima::document::FeatureKind::Feature);
        const auto spline_draft=std::make_shared<workspace::MechSplineDraft>();
        const auto spline_generation=[this,owner_id] {
            const auto* owner=workspace_.open_part(owner_id);
            return owner?std::to_string(reinterpret_cast<std::uintptr_t>(owner->runtime_identity.get()))+":"+
                std::to_string(owner->session.data_generation()):std::string{};
        };
        const auto publish_spline=[this,dialog,owner_id,spline_draft](std::vector<kernel::ViewerEdge> wire) {
            if(properties_dialog_!=dialog)return;
            if(const auto* owner=workspace_.open_part(owner_id)) {
                const auto& doc=owner->session.document();
                const auto* body=doc.body_owner_for_object(spline_draft->parent.id);
                const auto body_id=body?body->scope.id:doc.body_history.active_body_id();
                if(!body_id.empty()){kernel::ViewerMesh mesh;mesh.edges=std::move(wire);wire=doc.place_body_mesh(std::move(mesh),body_id).edges;}
            }
            viewer_->set_transient_edges(std::move(wire));
        };
        FeatureExactPreview* spline_exact=nullptr;
        if(feature_kind==document::FeatureKind::MechSpline)
            spline_exact=new FeatureExactPreview(dialog,
                [spline_draft,publish_spline](auto wire){publish_spline(workspace::pattern_mech_spline_preview_edges(*spline_draft,wire));},
                [this,dialog](const QString& text){if(properties_dialog_==dialog)state_->setText(text);},spline_generation);
        placement_preview = [this, dialog, owner_id, fit_new_basic_preview, edit_mode, stock, imported_preview_edges,
                             defer_profile_scene_refresh,spline_draft,spline_exact,spline_generation,publish_spline,initial,retain_creation_scene](
                const zima::document::HistoryContainer& preview)
                -> zima::document::HistoryContainer {
            if (primitive_reference_dialog_ == nullptr) return preview;
            if (!edit_mode && preview.feature_kind ==
                    zima::document::FeatureKind::TwistedSheet &&
                preview.placement.references.empty()) {
                viewer_->set_transient_edges({});
                primitive_origin_preview_mesh_.reset();
                primitive_origin_preview_in_overlay_ = false;
                viewer_->set_transient_context_mesh({});
                viewer_->set_transient_dimensions({});
                parameter_dimension_preview_.reset();
                viewer_->set_feature_preview_owners({});
                preserve_view_on_refresh_ = true;
                refresh_scene({},true,retain_creation_scene);
                return preview;
            }
            auto resolved_preview = preview;
            auto& placement = resolved_preview.placement;
            // Creation and later Properties editing must resolve the same
            // reference set. OK normalizes a Thread's Axis + Plane rows and
            // a Hole's FRONT/TOP rows before committing. Doing that only at
            // commit time can resolve a different frame and put the final
            // opening on the opposite side from its cyan preview.
            if (resolved_preview.feature_kind ==
                    zima::document::FeatureKind::Thread ||
                resolved_preview.feature_kind ==
                    zima::document::FeatureKind::Hole) {
                normalize_owned_profile_front_references(
                    placement.references);
            }
            if (defer_profile_scene_refresh)
                normalize_owned_profile_front_references(resolved_preview);
            zima::kernel::Vec3 base_rotation;
            bool orientation_from_reference = false;
            const bool point=resolved_preview.feature_kind==zima::document::FeatureKind::Feature &&
                resolved_preview.feature.type==zima::document::FeatureType::Point;
            // These datum previews consume only the exact selected supports.
            // Rebuild this small selection from the current command packet on
            // every callback, so source replacement cannot leave a stale index.
            std::optional<zima::kernel::ViewerReferenceGeometry> placement_subset;
            if((resolved_preview.feature_kind==document::FeatureKind::Extrusion&&!resolved_preview.extrusion.sheet_cut)||
                    (resolved_preview.feature_kind==document::FeatureKind::Revolution&&!resolved_preview.revolution.sheet_metal)||
                    (resolved_preview.feature_kind==document::FeatureKind::Feature &&
                    (point || resolved_preview.feature.type==document::FeatureType::Axis ||
                     resolved_preview.feature.type==document::FeatureType::Plane ||
                     resolved_preview.feature.type==document::FeatureType::Sketch))) {
                placement_subset.emplace();
                if(!placement.references.empty())
                    *placement_subset=document::PlacementReferenceGeometryIndex(
                        primitive_placement_geometry(),placement.references).select(placement.references);
            }
            const auto& placement_geometry=placement_subset?*placement_subset:primitive_reference_geometry_;
            bool placement_valid = resolved_preview.feature_kind==zima::document::FeatureKind::SheetForm
                ? zima::document::resolve_sheet_form_feature_placement(resolved_preview.sheet_form,placement,primitive_reference_geometry_,&base_rotation,&orientation_from_reference)
                : (point ? zima::document::resolve_point_placement : zima::document::resolve_placement)(
                placement, placement_geometry, &base_rotation,
                &orientation_from_reference);
            if(resolved_preview.feature_kind==zima::document::FeatureKind::SheetForm&&
                resolved_preview.sheet_form.support.valid()) {
                // Match FORM confirmation's native Body-local frame, including
                // the reference normal's exact orientation at Euler singularities.
                // This is transient reference solving from cached packets only.
                {
                    placement_valid=dialog->resolve_sheet_form_draft(resolved_preview);
                    base_rotation={placement.absolute_rotation_x,placement.absolute_rotation_y,placement.absolute_rotation_z};
                }
            }
            auto effective_references=placement.references;
            if(point) {
                const auto derived=zima::document::point_circle_plane_offsets(effective_references,placement_geometry);
                for(std::size_t i=0;i<derived.size();++i)if(derived[i])effective_references[i].offset=*derived[i];
            }
            const auto constraint_state = resolved_preview.feature_kind==zima::document::FeatureKind::SheetForm&&placement_valid
                ? zima::document::PointConstraintState{0,{true,true,true}}
                : zima::document::point_constraint_state(
                    effective_references, placement_geometry, {placement.x,placement.y,placement.z});
            primitive_translation_dof_ = constraint_state.remaining_dof;
            primitive_reference_dialog_->set_translation_constraint_state(
                constraint_state,
                {placement.x, placement.y, placement.z});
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
            zima::document::PartDocument preview_geometry;
            if(dialog->resolve_rotation_axis_preview) {
                dialog->resolve_rotation_axis_preview(resolved_preview);
                for(std::size_t side=0;side<2;++side)
                    if(auto* input=dialog->rotation_axis_input(side))
                        input->update_resolved(resolved_preview.feature.sides[side].rotation_axis);
            }
            std::optional<zima::kernel::ViewerAxis> opening_preview_axis;
            const zima::kernel::ViewerMesh* through_all_input = nullptr;
            if (resolved_preview.feature_kind ==
                    zima::document::FeatureKind::Hole &&
                resolved_preview.hole.bore_end_condition ==
                    zima::document::EndCondition::ThroughAll) {
                if (part_rollback_ && part_rollback_->input_body) {
                    through_all_input = &part_rollback_->input_body->mesh;
                } else if (const auto* active_part = workspace_.open_part(
                               workspace_.active_document_id());
                           active_part != nullptr &&
                           !active_part->session.calculated_boundaries().empty()) {
                    through_all_input =
                        &active_part->session.calculated_boundaries().back().mesh;
                }
            }
            if (resolved_preview.feature_kind ==
                    zima::document::FeatureKind::Thread) {
                const zima::kernel::ViewerMesh* body = nullptr;
                if (part_rollback_ && part_rollback_->input_body) {
                    body = &part_rollback_->input_body->mesh;
                } else if (const auto* active_part = workspace_.open_part(
                        workspace_.active_document_id()); active_part != nullptr &&
                    !active_part->session.calculated_boundaries().empty()) {
                    body = &active_part->session.calculated_boundaries().back().mesh;
                }
                viewer_->set_transient_edges(
                    preview_geometry.thread_edges(resolved_preview, body, &opening_preview_axis));
            } else if (resolved_preview.feature_kind == zima::document::FeatureKind::MechGear) {
                try {
                    const auto draft=workspace::resolve_mech_gear_draft(resolved_preview,primitive_reference_geometry_);
                    resolved_preview=draft.parent;
                    kernel::ViewerMesh mesh;mesh.edges=workspace::mech_gear_preview_edges(draft);
                    if(const auto* owner=workspace_.open_part(owner_id)) {
                        const auto& doc=owner->session.document();const auto* body=doc.body_owner_for_object(draft.parent.id);
                        const auto body_id=body?body->scope.id:doc.body_history.active_body_id();
                        if(!body_id.empty())mesh=doc.place_body_mesh(std::move(mesh),body_id);
                    }
                    viewer_->set_transient_edges(std::move(mesh.edges));dialog->mech_gear_panel()->set_draft_error("");
                }catch(const std::exception& error){viewer_->set_transient_edges({});dialog->mech_gear_panel()->set_draft_error(error.what());}
            } else if (resolved_preview.feature_kind == zima::document::FeatureKind::MechSpline) {
                try {
                    auto* panel=dialog->mech_spline_panel();
                    bool cylinder_support=false;
                    for(const auto& reference:resolved_preview.placement.references)if(reference.use_axis&&!reference.orientation_only) {
                        const auto face=std::ranges::find_if(primitive_reference_geometry_.triangle_references,[&](const auto& candidate){return
                            candidate.owner_id==reference.owner_id&&candidate.semantic_key==reference.semantic_key&&candidate.instance_path==reference.instance_path;});
                        if(face!=primitive_reference_geometry_.triangle_references.end()&&face->surface&&!face->surface_result&&
                                face->surface->kind==kernel::SurfaceGeometry::Kind::Cylinder) {
                            cylinder_support=true;
                            panel->set_support(reference.owner_id+":"+reference.semantic_key+":"+reference.instance_path,
                                2.*face->surface->radius,face->surface->reversed);
                            resolved_preview.mech_spline=panel->parameters();break;
                        }
                    }
                    if(!cylinder_support)panel->clear_support();
                    panel->set_side_derived(cylinder_support);
                    if(panel->unmatched_support())throw std::invalid_argument(
                        "No nominal spline size matches the selected cylinder. Choose another series or Custom.");
                    const auto draft=workspace::resolve_mech_spline_draft(resolved_preview,primitive_reference_geometry_);
                    *spline_draft=draft;
                    resolved_preview=draft.parent;
                    dialog->mech_spline_panel()->update_derived(resolved_preview.mech_spline);
                    if(document::feature_up_to_requires_exact_preview(draft.cut.feature)) {
                        const auto* owner=workspace_.open_part(owner_id);
                        if(!owner)throw std::invalid_argument("Spline requires an editable Part Body");
                        const auto& doc=owner->session.document();const auto* original=doc.find_container(draft.parent.id);
                        // Datum end limits belong to the native Part/Body.
                        // Keep that reference universe in the ordinary preview
                        // carrier, as confirmation does; an isolated Sketch
                        // cannot resolve a Body-Origin or construction plane.
                        auto carrier=workspace::prepare_mech_spline(doc,draft.parent,primitive_reference_geometry_);
                        FeatureExactPreview::Job job;job.operation=workspace::feature_preview_operation(std::move(carrier),draft.cut);
                        job.source_generation=spline_generation();job.references=workspace::feature_preview_part_sources(owner->session,original?original->id:std::string{});
                        if(const auto* input=workspace::calculated_operation_input(owner->session,original?original->id:std::string{}))job.input=*input;
                        const auto* body=doc.body_owner_for_object(draft.parent.id);
                        if(!body)body=doc.body_history.find(doc.body_history.active_body_id());
                        if(body)job.frame={{body->scope.placement.x,body->scope.placement.y,body->scope.placement.z},
                            {body->scope.placement.rotation_x,body->scope.placement.rotation_y,body->scope.placement.rotation_z}};
                        const bool unchanged=original&&preview.mech_spline==initial.mech_spline&&preview.feature==initial.feature&&preview.placement==initial.placement;
                        std::optional<FeatureExactPreview::Wire> stored;
                        if(unchanged) {
                            auto wire=authored_feature_wire(owner->session,draft.cut.id,false);
                            if(!wire.empty())stored=std::move(wire);
                        }
                        spline_exact->request(std::move(job),std::move(stored),!unchanged);
                    }else {
                        spline_exact->clear();
                        const auto* owner=workspace_.open_part(owner_id);
                        const bool datum_limit=std::ranges::any_of(draft.cut.feature.sides,[](const auto& side) {
                            return std::ranges::any_of(side.targets,[](const auto& target) {
                                return document::profile_target_is_datum(target.reference);
                            });
                        });
                        // Creation also needs the new child's Body ownership
                        // when resolving a datum into the local tool frame.
                        std::optional<document::PartDocument> carrier;
                        if(owner&&datum_limit)carrier=workspace::prepare_mech_spline(
                            owner->session.document(),draft.parent,primitive_reference_geometry_);
                        publish_spline(workspace::mech_spline_preview_edges(draft,carrier?&*carrier:
                            owner?&owner->session.document():nullptr));
                    }
                }catch(const std::exception& error){
                    spline_exact->clear();
                    viewer_->set_transient_edges({});dialog->mech_spline_panel()->set_draft_error(error.what());
                }
            } else if (resolved_preview.feature_kind == zima::document::FeatureKind::MechVPulley) {
                try {
                    resolved_preview=document::resolve_mech_v_pulley_draft(resolved_preview,primitive_reference_geometry_);
                    viewer_->set_transient_edges(document::mech_v_pulley_preview_edges(resolved_preview));
                    dialog->mech_v_pulley_panel()->clear_draft_error();
                }catch(const std::exception& error){
                    viewer_->set_transient_edges({});dialog->mech_v_pulley_panel()->set_draft_error(error.what());
                }
            } else if (resolved_preview.feature_kind == zima::document::FeatureKind::MechGroove) {
                try {
                    resolved_preview=document::resolve_mech_groove_draft(resolved_preview,primitive_reference_geometry_);
                    dialog->mech_groove_panel()->update_derived(resolved_preview.mech_groove);
                    viewer_->set_transient_edges(document::mech_groove_preview_edges(resolved_preview));
                }catch(const std::exception& error){
                    viewer_->set_transient_edges({});
                    // A new support can invalidate the authored catalogue.
                    // Still refresh its exact material side so the repair menu
                    // offers the new support's standards, retaining the draft.
                    try {
                        const auto support=document::mech_groove_support(resolved_preview,primitive_reference_geometry_);
                        auto parameters=resolved_preview.mech_groove;
                        parameters.support=support;
                        parameters.support_diameter=2*support.surface->radius;
                        parameters.internal=support.surface->reversed;
                        dialog->mech_groove_panel()->update_derived(parameters);
                    }catch(const std::exception&){}
                    dialog->mech_groove_panel()->set_draft_error(error.what());
                }
            } else if (resolved_preview.feature_kind == zima::document::FeatureKind::MechKeyway) {
                try {
                    auto draft=workspace::resolve_mech_keyway_draft(resolved_preview,resolved_preview.id+":preview",primitive_reference_geometry_);
                    resolved_preview=draft.parent;
                    const auto face=std::ranges::find(primitive_reference_geometry_.triangle_references,resolved_preview.mech_keyway.support);
                    dialog->mech_keyway_panel()->update_derived(resolved_preview.mech_keyway,
                        face!=primitive_reference_geometry_.triangle_references.end()&&face->surface&&face->surface->kind==kernel::SurfaceGeometry::Kind::Cone,2*draft.frame.radius);
                    viewer_->set_transient_edges(workspace::mech_keyway_preview_edges(draft));
                }catch(const std::exception& error){
                    viewer_->set_transient_edges({});state_->setText(tr(error.what()));
                    dialog->mech_keyway_panel()->set_draft_error(error.what());
                }
            } else if (resolved_preview.feature_kind == zima::document::FeatureKind::SheetForm) {
                auto edges=dialog->sheet_form_preview();
                const auto frame=container_dimension_frame(placement);
                for(auto& edge:edges)for(auto& point:edge.points)point=frame.point(point);
                viewer_->set_transient_edges(std::move(edges));
            } else if (resolved_preview.feature_kind == zima::document::FeatureKind::ImportedStep || resolved_preview.feature_kind == document::FeatureKind::Block) {
                auto edges = imported_preview_edges;
                if(stock) {
                    const auto* options=dialog->findChild<QComboBox*>("stockSourceChoice");
                    if(options&&options->currentIndex()>=0)
                        edges=stock->choices.at(options->currentIndex()).preview;
                }
                const auto frame = container_dimension_frame(placement);
                for (auto& edge : edges)
                    for (auto& point : edge.points) point = frame.point(point);
                viewer_->set_transient_edges(std::move(edges));
            } else {
                viewer_->set_transient_edges(through_all_input != nullptr
                    ? preview_geometry.primitive_preview_edges(
                          resolved_preview, *through_all_input)
                    : preview_geometry.primitive_preview_edges(resolved_preview));
            }
            // Basic solids are only an analytical cyan wire until OK. Their
            // local Container Origin is nevertheless real editing context:
            // standard-colour axes/planes plus a cyan origin point, all
            // resolved from the same live placement as the wire preview.
            zima::document::ConstructionObject origin_preview;
            origin_preview.id = resolved_preview.id;
            origin_preview.entity_id = resolved_preview.feature_id;
            origin_preview.container_origin = resolved_preview.container_origin;
            origin_preview.kind = (defer_profile_scene_refresh ||
                resolved_preview.feature_kind == document::FeatureKind::Infill ||
                resolved_preview.feature_kind == zima::document::FeatureKind::MechVPulley ||
                resolved_preview.feature_kind == zima::document::FeatureKind::MechGroove ||
                resolved_preview.feature_kind == zima::document::FeatureKind::MechSpline ||
                resolved_preview.feature_kind == zima::document::FeatureKind::MechGear ||
                resolved_preview.feature_kind == zima::document::FeatureKind::MechKeyway)
                ? zima::document::ConstructionKind::Point
                : zima::document::ConstructionKind::Axis;
            origin_preview.origin = {placement.x, placement.y, placement.z};
            origin_preview.rotation = {placement.rotation_x,
                placement.rotation_y, placement.rotation_z};
            origin_preview.reference_valid = false;
            if(resolved_preview.feature_kind==zima::document::FeatureKind::TwistedSheet)
                origin_preview.direction=zima::document::construction_direction_from_local_axis("z",
                    origin_preview.rotation);
            if(resolved_preview.feature_kind==zima::document::FeatureKind::SheetForm)
                origin_preview.direction=zima::document::construction_direction_from_local_axis("y",
                    {placement.rotation_x,placement.rotation_y,placement.rotation_z});
            preview_geometry.constructions.push_back(std::move(origin_preview));
            if(resolved_preview.feature_kind==zima::document::FeatureKind::MechGear)
                preview_geometry.history.push_back(resolved_preview);
            primitive_origin_preview_mesh_ =
                preview_geometry.construction_viewer_mesh(resolved_preview.id);
            if(resolved_preview.feature_kind==zima::document::FeatureKind::SheetForm) {
                primitive_origin_preview_mesh_->points.clear();
                primitive_origin_preview_mesh_->original_references.points.clear();
                for(auto* axes:{&primitive_origin_preview_mesh_->axes,
                               &primitive_origin_preview_mesh_->original_references.axes})
                    if(zima::document::stored_sheet_form_definition(resolved_preview.sheet_form).corner())
                        std::erase_if(*axes,[&](const auto& axis){return axis.reference.owner_id==resolved_preview.id&&axis.reference.semantic_key=="axis";});
                    else for(auto& axis:*axes)axis.display_length=10.;
            }
            if(zima::document::has_origin_display_controls(resolved_preview.feature_kind))
                primitive_origin_preview_mesh_->points.push_back(zima::document::container_origin_marker(resolved_preview,true));
            if (resolved_preview.feature_kind == zima::document::FeatureKind::TwistedSheet) {
                // The operation axis passes through the strip centre, while
                // the placed Origin remains at the selected attachment point.
                const auto& wire=viewer_->transient_edges();
                const auto start=std::ranges::find_if(wire,[](const auto& edge) {
                    return edge.reference.semantic_key=="preview:twist:start";
                });
                if(start!=wire.end()&&start->points.size()==5) {
                    const auto a=start->points[0],b=start->points[2];
                    const zima::kernel::Vec3 center{(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2};
                    for(auto* axes:{&primitive_origin_preview_mesh_->axes,
                                   &primitive_origin_preview_mesh_->original_references.axes})
                        for(auto& axis:*axes)if(axis.reference.owner_id==resolved_preview.feature_id&&
                            axis.reference.semantic_key=="axis")axis.point=center;
                }
            }
            if (resolved_preview.feature_kind == zima::document::FeatureKind::Thread) {
                const auto placeholder_axis = [&](const auto& axis) {
                    return axis.reference.owner_id == resolved_preview.feature_id &&
                        axis.reference.semantic_key == "axis";
                };
                std::erase_if(primitive_origin_preview_mesh_->axes, placeholder_axis);
                std::erase_if(primitive_origin_preview_mesh_->original_references.axes,
                    placeholder_axis);
                if (opening_preview_axis)
                    primitive_origin_preview_mesh_->axes.push_back(*opening_preview_axis);
            }
            parameter_dimension_preview_ = resolved_preview;
            construction_dimension_object_id_ = resolved_preview.id;
            viewer_->set_feature_preview_owners({
                resolved_preview.feature_id,
                resolved_preview.container_origin.id});
            // Extrusion/Revolution continue by rebuilding their owned Sketch
            // plane, operation dimensions, manipulator and wire. Publishing
            // this placement-only intermediate state made the dimensions
            // disappear for one frame on every drag update. Their outer
            // preview callback performs the single atomic scene refresh once
            // all of those pieces are ready.
            if (!defer_profile_scene_refresh) {
                primitive_origin_preview_in_overlay_=retain_creation_scene&&retain_creation_scene();
                preserve_view_on_refresh_ = true;
                refresh_scene({},true,retain_creation_scene,{},static_cast<bool>(retain_creation_scene));
                if(primitive_origin_preview_in_overlay_) {
                    auto context=primitive_origin_preview_mesh_.value_or(kernel::ViewerMesh{});
                    if(const auto* source=workspace_.open_part(owner_id)) {
                        const auto body_id=source->session.document().body_history.active_body_id();
                        if(!body_id.empty())context=source->session.document().place_body_mesh(std::move(context),body_id);
                    }
                    viewer_->set_transient_context_mesh(std::move(context));
                    ++primitive_retained_preview_generation_;
                }else if(retain_creation_scene)viewer_->set_transient_context_mesh({});
                if (!pending_primitive_reference_index_ &&
                    extrusion_target_dialog_ == nullptr) {
                    set_primitive_properties_dimension_selection();
                }
                if (fit_new_basic_preview) viewer_->fit_all();
            }
            return resolved_preview;
        };
        // Install the placement preview for operations without a profile.
        // Extrusion/Revolution below merge
        // this with their own transient-edge preview into one callback.
        if (feature_kind != zima::document::FeatureKind::Extrusion &&
            feature_kind != zima::document::FeatureKind::MechKeyway &&
            feature_kind != zima::document::FeatureKind::MechSpline &&
            feature_kind != zima::document::FeatureKind::Revolution &&
            feature_kind != zima::document::FeatureKind::Feature) {
            dialog->set_preview_callback(placement_preview);
            if(stock)connect(dialog->findChild<QComboBox*>("stockSourceChoice"),&QComboBox::currentIndexChanged,
                             dialog,[dialog]{dialog->refresh_sketch_preview();});
        }
    }
    // An edited Part profile needs its rollback input before the first
    // synchronous preview. Publish that scene once, after dialog setup.
    // Install the owner and rollback context before an exact Feature publishes
    // its stored opening wire. Sheet cuts retain their separate input setup.
    const bool defer_profile_preview = (rollback_boundary.has_value() &&
        (feature_kind == zima::document::FeatureKind::Feature ||
         feature_kind == zima::document::FeatureKind::Revolution ||
         (feature_kind == zima::document::FeatureKind::Extrusion && !initial.extrusion.sheet_cut))) ||
        (assembly_cut_index.has_value()&&feature_kind==zima::document::FeatureKind::Feature);
    const auto profile_scene_signature =
        std::make_shared<std::optional<std::vector<double>>>();
    const auto profile_scene_name=std::make_shared<std::string>();
    const auto retained_point_input=std::make_shared<std::function<bool()>>();
    const auto retained_creation_preview=std::make_shared<std::function<bool()>>();
    const auto publish_profile_preview_scene =
        [this, profile_scene_signature, profile_scene_name, defer_profile_preview,
         edit_mode, retain_creation_scene, current_point_input, retained_point_input, retained_creation_preview, take_prepared_point_input, restore_point_input,empty_reference_sketch](
            const zima::document::PartDocument* preview_document,
            const zima::document::HistoryContainer& preview,
            bool lightweight_context) {
        if(!lightweight_context&&!edit_mode&&retain_creation_scene&&retain_creation_scene()&&
                (preview.feature_kind==document::FeatureKind::Extrusion||preview.feature_kind==document::FeatureKind::Revolution||
                 (preview.feature_kind==document::FeatureKind::Feature&&
                  (preview.feature.type==document::FeatureType::Sketch ||
                   (preview.feature.uses_sketch() && preview.feature.profile_source==document::ProfileSource::Internal &&
                    workspace_.open_part(workspace_.active_document_id()) && property_owned_sketch_draft_ &&
                    property_owned_sketch_draft_->owner_container_id==preview.id &&
                    property_owned_sketch_draft_->id==preview.feature.sketch_id))))) {
            const auto& sketch_id=preview.feature_kind==document::FeatureKind::Feature?preview.feature.sketch_id:
                preview.feature_kind==document::FeatureKind::Extrusion?preview.extrusion.sketch_id:preview.revolution.sketch_id;
            const sketcher::Sketch* profile=nullptr;
            if(preview_document) {
                const auto found=std::ranges::find(preview_document->sketches,sketch_id,&sketcher::Sketch::id);
                if(found!=preview_document->sketches.end())profile=&*found;
            }else if(property_owned_sketch_draft_&&property_owned_sketch_draft_->id==sketch_id)
                profile=&*property_owned_sketch_draft_;
            else if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
                const auto& sketches=part->session.document().sketches;
                const auto found=std::ranges::find(sketches,sketch_id,&sketcher::Sketch::id);
                if(found!=sketches.end())profile=&*found;
            }
            // A newly authored private profile changes the operation wire,
            // work plane and dimensions, all prepared above in their existing
            // channels. It adds no material and replaces no published Sketch.
            // An adopted source Sketch still needs the ordinary scene path.
            lightweight_context=!profile||empty_reference_sketch(*profile);
            if(!lightweight_context&&property_owned_sketch_draft_&&
                    property_owned_sketch_draft_->id==sketch_id&&profile->owner_container_id==preview.id) {
                if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
                    lightweight_context=std::ranges::none_of(part->session.document().sketches,
                        [&](const auto& saved){return saved.id==sketch_id;});
                else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id()))
                    lightweight_context=std::ranges::none_of(assembly->session.document().sketches,
                        [&](const auto& saved){return saved.id==sketch_id;});
            }
        }
        primitive_origin_preview_in_overlay_ = lightweight_context;
        std::vector<zima::kernel::ViewerDimension> live_dimensions;
        if (primitive_origin_preview_mesh_) {
            live_dimensions =
                std::move(primitive_origin_preview_mesh_->dimensions);
            primitive_origin_preview_mesh_->dimensions.clear();
        }
        const bool invalid_point = preview.feature_kind == document::FeatureKind::Feature &&
            preview.feature.type == document::FeatureType::Point && !preview.placement.reference_valid;
        // Assembly Projection/Wrap drafts have no Part construction layer to
        // supply placement dimensions after the retained scene is invalidated.
        // Their command overlay owns those dimensions in both publication paths.
        const bool assembly_curve_preview=preview.feature_kind==document::FeatureKind::Feature&&
            (preview.feature.type==document::FeatureType::Projection||preview.feature.type==document::FeatureType::Wrapping)&&
            workspace_.open_assembly(workspace_.active_document_id());
        if ((lightweight_context || assembly_curve_preview) && !invalid_point)
            append_nonzero_parameter_dimensions(live_dimensions,
                zima::document::container_placement_dimensions(
                    preview.id, preview.placement, primitive_placement_geometry()));
        localize_parameter_value_labels(live_dimensions,[this](const char* label){return tr(label);});
        // Dimension layout consumes the published scene bounds. An edited
        // Point may need to restore its rollback input below; laying out its
        // angles before that publication uses obsolete bounds.
        const bool point_dimensions_after_scene=lightweight_context&&static_cast<bool>(current_point_input);
        if(!point_dimensions_after_scene)viewer_->set_transient_dimensions(std::move(live_dimensions));

        const auto& placement = preview.placement;
        std::vector<double> signature{
            lightweight_context ? 1.0 : 0.0,
            invalid_point ? 1.0 : 0.0,
            placement.x, placement.y, placement.z,
            placement.rotation_x, placement.rotation_y, placement.rotation_z,
            placement.absolute_rotation_x, placement.absolute_rotation_y,
            placement.absolute_rotation_z,
            placement.orientation_back ? 1.0 : 0.0,
            static_cast<double>(placement.orientation_quarter_turns)};
        if (preview.feature_kind ==
                zima::document::FeatureKind::Extrusion) {
            signature.push_back(preview.extrusion.profile_plane_offset);
            signature.push_back(extrusion_length_dimension_value(
                preview.extrusion, false).has_value() ? 1.0 : 0.0);
            signature.push_back(extrusion_length_dimension_value(
                preview.extrusion, true).has_value() ? 1.0 : 0.0);
        } else if (preview.feature_kind==zima::document::FeatureKind::Feature) {
            signature.push_back(preview.feature.profile_plane_offset);
            signature.push_back(static_cast<double>(preview.feature.type));
            if(preview.feature.type==zima::document::FeatureType::Axis) {
                signature.push_back(preview.feature.effective_side(0).length);
                signature.push_back(preview.feature.effective_side(1).length);
                signature.push_back(primitive_origin_preview_mesh_?static_cast<double>(primitive_origin_preview_mesh_->axes.size()):0.);
                if(primitive_origin_preview_mesh_)for(const auto& axis:primitive_origin_preview_mesh_->axes)
                    for(double value:{axis.point.x,axis.point.y,axis.point.z,axis.direction.x,axis.direction.y,axis.direction.z,axis.display_length})
                        signature.push_back(value);
            }
        } else {
            signature.push_back(preview.revolution.profile_plane_offset);
        }
        if (preview_document != nullptr) {
            const auto& sketch_id = preview.feature_kind == zima::document::FeatureKind::Feature ? preview.feature.sketch_id : preview.feature_kind ==
                    zima::document::FeatureKind::Extrusion
                ? preview.extrusion.sketch_id : preview.revolution.sketch_id;
            const auto sketch = std::find_if(
                preview_document->sketches.begin(),
                preview_document->sketches.end(), [&](const auto& value) {
                    return value.id == sketch_id;
                });
            if (sketch != preview_document->sketches.end()) {
                for (const auto& value : {
                        sketch->resolved_origin, sketch->resolved_normal,
                        sketch->resolved_x_axis, sketch->resolved_y_axis}) {
                    signature.insert(signature.end(),
                        {value.x, value.y, value.z});
                }
            }
        }
        if (*profile_scene_signature &&
            **profile_scene_signature == signature && *profile_scene_name==preview.name &&
            (!lightweight_context || !current_point_input ||
             (*retained_point_input && (*retained_point_input)()))) {
            if(lightweight_context && retain_creation_scene && retain_creation_scene())
                ++primitive_retained_preview_generation_;
            if(lightweight_context && *retained_point_input && (*retained_point_input)())
                ++primitive_retained_preview_generation_;
            if(point_dimensions_after_scene)viewer_->set_transient_dimensions(std::move(live_dimensions));
            return;
        }
        const bool first_scene = !*profile_scene_signature;
        bool retain_point_tree=lightweight_context && current_point_input &&
            *profile_scene_name==preview.name && *retained_point_input && (*retained_point_input)();
        if(retain_point_tree) {
            // Keep the normal authoritative source handoff. Only a still-current
            // private Point input with unchanged Tree labels/context can omit
            // rebuilding the identical Tree and command presentation below.
            viewer_->setProperty("sourceRefreshCount",viewer_->property("sourceRefreshCount").toULongLong()+1);
            workspace_.refresh_source_geometry();
            retain_point_tree=(*retained_point_input)();
        }
        bool retain_creation_tree=lightweight_context && !first_scene &&
            *profile_scene_name==preview.name && *retained_creation_preview && (*retained_creation_preview)();
        if(retain_creation_tree) {
            viewer_->setProperty("sourceRefreshCount",viewer_->property("sourceRefreshCount").toULongLong()+1);
            workspace_.refresh_source_geometry();
            retain_creation_tree=(*retained_creation_preview)();
        }
        *profile_scene_signature = std::move(signature);
        *profile_scene_name=preview.name;
        if(lightweight_context) {
            if((retain_creation_scene || current_point_input) && !retain_point_tree && !retain_creation_tree) {
                preserve_view_on_refresh_=true;
                const auto retain_input=[retained_point_input,restore_point_input] {
                    return (*retained_point_input&&(*retained_point_input)())||restore_point_input();
                };
                refresh_scene({},true,retain_creation_scene?retain_creation_scene:retain_input,
                    take_prepared_point_input);
            }
            if(retain_creation_scene && retain_creation_scene()) {
                // Once creation has initialized the Tree and input contract,
                // later placement drafts change only this command's overlays.
                // Source, publication, inspection and Origin visibility changes
                // still require the normal context initialization above.
                *retained_creation_preview=[this,retain_creation_scene,
                        origins=visible_local_origin_ids_,occurrences=visible_occurrence_origin_paths_,
                        inspection=construction_dimension_object_id_] {
                    return retain_creation_scene() && visible_local_origin_ids_==origins &&
                        visible_occurrence_origin_paths_==occurrences && construction_dimension_object_id_==inspection;
                };
            } else *retained_creation_preview={};
            if(current_point_input) {
                if(!current_point_input()) {
                    // A source refresh invalidated the prepared input. Restore
                    // the ordinary complete preview rather than reusing it.
                    *retained_point_input={};primitive_origin_preview_in_overlay_=false;
                    viewer_->set_transient_context_mesh({});
                    preserve_view_on_refresh_=true;refresh_scene();
                    if(point_dimensions_after_scene)viewer_->set_transient_dimensions(std::move(live_dimensions));
                    if(!pending_primitive_reference_index_ && extrusion_target_dialog_==nullptr)
                        set_primitive_properties_dimension_selection();
                    return;
                }
                // The first refresh must publish the actual rollback input.
                // Only subsequent previews may retain that exact publication.
                *retained_point_input=[this,current_point_input,publication=viewer_->base_mesh_revision(),
                        origins=visible_local_origin_ids_,occurrences=visible_occurrence_origin_paths_,
                        inspection=construction_dimension_object_id_] {
                    return current_point_input() && viewer_->base_mesh_revision()==publication &&
                        visible_local_origin_ids_==origins && visible_occurrence_origin_paths_==occurrences &&
                        construction_dimension_object_id_==inspection;
                };
            }
            // A new private profile adds its authored wire and work-plane context.
            // Creation retains the ordinary scene; an edited Assembly Point
            // retains its separately published, validated rollback input.
            viewer_->set_transient_context_mesh(
                primitive_origin_preview_mesh_.value_or(
                    zima::kernel::ViewerMesh{}));
            if(point_dimensions_after_scene)viewer_->set_transient_dimensions(std::move(live_dimensions));
            if(retain_creation_scene && retain_creation_scene())
                ++primitive_retained_preview_generation_;
            if(*retained_point_input && (*retained_point_input)()) {
                ++primitive_retained_preview_generation_;
                if(!pending_primitive_reference_index_ && extrusion_target_dialog_==nullptr)
                    set_primitive_properties_dimension_selection();
            }
            return;
        }
        viewer_->set_transient_context_mesh({});
        // The base body and static work-plane frame change only when the
        // placement/profile frame changes. Length/angle edits update the
        // transient wire, manipulators and live dimensions without sending
        // the complete STEP mesh through set_mesh()/upload_mesh().
        // Opening Properties is an inspection/edit transition and must retain
        // the user's exact camera. A newly created profile may still perform
        // its established one-time initial fit.
        preserve_view_on_refresh_ = edit_mode ||
            !(defer_profile_preview && first_scene);
        refresh_scene();
        if (!pending_primitive_reference_index_ &&
            extrusion_target_dialog_ == nullptr) {
            set_primitive_properties_dimension_selection();
        }
    };
    const auto extrusion_needs_input_bounds = [](
            const zima::document::HistoryContainer& preview) {
        const auto& parameters = preview.extrusion;
        return parameters.extent ==
                zima::document::ExtrusionExtent::ThroughAll ||
            parameters.end_condition_forward ==
                zima::document::EndCondition::ThroughAll ||
            (parameters.extent_mode !=
                    zima::document::ProfileExtentMode::OneSide &&
             parameters.extent_mode !=
                    zima::document::ProfileExtentMode::Symmetric &&
             parameters.end_condition_reverse ==
                    zima::document::EndCondition::ThroughAll);
    };
    if (feature_kind == zima::document::FeatureKind::Extrusion ||
        feature_kind == zima::document::FeatureKind::Feature ||
        feature_kind == zima::document::FeatureKind::MechSpline ||
        feature_kind == zima::document::FeatureKind::Thread) {
        dialog->set_extrusion_target_request([this, dialog, assembly_cut] {
            // Placement auto-arms its next empty row, but Up-to is a
            // separate selection command with a different reference owner.
            // Exactly one of those commands may consume the next LMB click.
            pending_primitive_reference_index_.reset();
            primitive_reference_auto_advance_ = false;
            dialog->set_active_reference_index(std::nullopt);
            extrusion_target_dialog_ = dialog;
            extrusion_target_assembly_cut_ = assembly_cut;
            tree_->setProperty("commandSelectionActive", true);
            viewer_->clear_selection();
            apply_extrusion_target_selection_contract();
            state_->setText(dialog->allows_point_end_target()?tr("Vyberte bod, rovinu nebo původní plochu podle zvoleného typu cíle."):tr("Vyberte cílovou rovinnou plochu ve view."));
        });
        dialog->set_extrusion_target_cancel([this] {
            if (extrusion_target_dialog_ != nullptr)
                finish_extrusion_target_selection();
        });
    }
    std::function<void(const zima::document::HistoryContainer&)> deferred_profile_preview;
    if(feature_kind==zima::document::FeatureKind::MechKeyway||
       feature_kind==zima::document::FeatureKind::MechSpline)
        deferred_profile_preview=placement_preview;
    const auto install_profile_preview = [&](std::function<void(const zima::document::HistoryContainer&)> callback) {
        auto batched_callback = [this, dialog, callback=std::move(callback)](
                const zima::document::HistoryContainer& pending) {
            // Whole-Origin entry validates and assigns its three ordered
            // planes synchronously.  Only their completed frame has a View
            // consumer; rebuilding the pending Part and profile after every
            // intermediate row made one button press scale with model size.
            if (defer_reference_scene_refresh_) return;
            dialog->setProperty("primitivePreviewCalculations",
                dialog->property("primitivePreviewCalculations").toULongLong()+1);
            callback(pending);
        };
        if (defer_profile_preview) deferred_profile_preview = std::move(batched_callback);
        else dialog->set_preview_callback(std::move(batched_callback));
    };
    if (feature_kind == zima::document::FeatureKind::Feature) {
        if(part) {
            const auto& document=part->session.document();
            const auto* body=document.body_owner_for_object(initial.id);
            if(!body)body=document.body_history.find(document.body_history.active_body_id());
            // Feature cues are Body-local, just like the owned Sketch and
            // work-plane carrier. Install their presentation mapping before
            // the first synchronous preview, without publishing another scene.
            sketch_properties_body_id_=body?body->scope.id:std::string{};
            const auto frame=container_dimension_frame(body?body->scope.placement:zima::document::Placement{});
            const auto top_id=workspace_.displayed_document_id();
            const auto path=zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
            viewer_->set_transient_point_transform([this,frame,top_id,path](const auto& point) {
                const auto placed=frame.point(point);
                return path.occurrence_ids.empty()?placed:workspace_.occurrence_point_to_scene(top_id,path,placed);
            });
        }
        const auto source_generation=[this,owner_id]() {
            if(const auto* owner=workspace_.open_part(owner_id))
                return std::to_string(reinterpret_cast<std::uintptr_t>(owner->runtime_identity.get()))+":"+std::to_string(owner->session.data_generation());
            std::string key;
            if(const auto* owner=workspace_.open_assembly(owner_id)) {
                key=std::to_string(reinterpret_cast<std::uintptr_t>(owner->runtime_identity.get()))+":"+std::to_string(owner->session.data_generation());
                for(const auto& component:owner->session.document().components)
                    key+=":"+component.occurrence_id+":"+component.calculated_source->source_fingerprint;
            }
            return key;
        };
        auto* exact_preview=new FeatureExactPreview(dialog,
            [this,dialog](auto wire){if(properties_dialog_==dialog)viewer_->set_transient_edges(std::move(wire));},
            [this,dialog](const QString& text){if(properties_dialog_==dialog) {
                if(auto* label=dialog->template findChild<QLabel*>("featureUpToDraftNotice"))label->setText(text);
                state_->setText(text);
            }},source_generation);
        const auto assembly_input=std::make_shared<std::optional<zima::kernel::ViewerMesh>>();
        const auto assembly_input_generation=std::make_shared<std::string>();
        struct PreviewSources {
            std::string generation;
            zima::kernel::BodySnapshot references,input;
        };
        const auto preview_sources=std::make_shared<std::optional<PreviewSources>>();
        install_profile_preview([this,owner_id,placement_preview,prepare_owned_profile_preview,extent_drag_baseline,
                update_owned_profile_context_preview,publish_profile_preview_scene,assembly_input,assembly_input_generation,assembly_cut_index,
                exact_preview,source_generation,preview_sources,dialog,retain_creation_scene,current_point_input,empty_reference_sketch,targetless_surface_profile](const auto& pending) {
            QElapsedTimer preview_timer;preview_timer.start();
            const auto preview_phase=[&](const char* name) {
                if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_FEATURE_PREVIEW"))
                    std::fprintf(stderr,"Feature preview %s: %.3f ms\n",name,
                        preview_timer.nsecsElapsed()/1e6);
                preview_timer.restart();
            };
            std::optional<kernel::ViewerReferenceGeometry> point_supports;
            std::optional<QScopedValueRollback<decltype(primitive_confirmation_geometry_)>> borrowed_supports;
            if(!primitive_confirmation_geometry_ && current_point_input && current_point_input() &&
                    pending.feature.type==document::FeatureType::Point &&
                    pending.feature.profile_source==document::ProfileSource::Internal &&
                    property_owned_sketch_draft_ && property_owned_sketch_draft_->id==pending.feature.sketch_id &&
                    empty_reference_sketch(*property_owned_sketch_draft_)) {
                // Numeric/dialog edits need the same exact supports throughout
                // this synchronous preview. Mouse confirmation already supplies
                // that packet. Reuse it for placement, the empty owned frame and
                // dimensions, then restore the complete source before returning.
                point_supports.emplace();
                if(!pending.placement.references.empty())
                    *point_supports=document::PlacementReferenceGeometryIndex(primitive_placement_geometry(),
                        pending.placement.references).select(pending.placement.references);
                borrowed_supports.emplace(primitive_confirmation_geometry_,&*point_supports);
            }
            preview_phase("selected supports");
            const auto preview=placement_preview?placement_preview(pending):pending;
            preview_phase("placement");
            try {
                const auto* owner=workspace_.open_part(owner_id);
                const auto* assembly_owner=workspace_.open_assembly(owner_id);
                if(!owner&&!assembly_owner)return;
                const auto* original=owner?owner->session.document().find_container(pending.id):
                    assembly_owner->session.document().find_cut(pending.id)?&assembly_owner->session.document().find_cut(pending.id)->definition:nullptr;
                // A new Feature has no committed history state to edit.  Its
                // placement and owned Sketch resolve entirely from the command
                // reference packet; copying the complete Part (and then its
                // active Body again) made opening an empty command scale with
                // every preceding feature.  Keep edits on the established full
                // carrier, but give creation only the definitions it consumes.
                zima::document::PartDocument document;
                if(owner&&original==nullptr) {
                    document.document_id=owner->session.document().document_id;
                    document.name=owner->session.document().name;
                } else if(assembly_owner && original && current_point_input && current_point_input() &&
                        preview.feature.type==document::FeatureType::Point && property_owned_sketch_draft_ &&
                        preview.feature.profile_source==document::ProfileSource::Internal &&
                        original->feature.profile_source==document::ProfileSource::Internal &&
                        property_owned_sketch_draft_->id==preview.feature.sketch_id &&
                        empty_reference_sketch(*property_owned_sketch_draft_)) {
                    // This Point's empty work plane has no local authored
                    // dependencies. Keep its saved definition/frame for the
                    // unchanged comparison and resolve edits against the exact
                    // placement supports, without resolving unrelated history.
                    const auto& source=assembly_owner->session.document();
                    const auto saved=std::ranges::find(source.sketches,preview.feature.sketch_id,&sketcher::Sketch::id);
                    if(saved!=source.sketches.end() && empty_reference_sketch(*saved)) {
                        document.document_id=source.document_id;document.name=source.name;
                        document.user_parameters=source.user_parameters;document.user_parameter_order=source.user_parameter_order;
                        document.user_parameter_labels=source.user_parameter_labels;document.user_parameter_values=source.user_parameter_values;
                        document.relations=source.relations;
                        document.document_units=source.document_units;document.document_precision=source.document_precision;
                        document.dimension_identifiers=source.dimension_identifiers;document.dimension_layouts=source.dimension_layouts;
                        document.history.push_back(*original);
                        document.insert_history_entry(document::PartHistoryKind::Feature,original->id);
                        document.sketches.push_back(*saved);
                    } else document=source.feature_document();
                } else document=owner?owner->session.document():
                    assembly_owner->session.document().feature_document();
                preview_phase("carrier");
                bool unchanged=original&&pending==*original;
                bool frame_unchanged=original&&
                    original->feature_kind==zima::document::FeatureKind::Feature&&
                    original->placement==preview.placement&&
                    original->feature.profile_source==preview.feature.profile_source&&
                    original->feature.sketch_id==preview.feature.sketch_id&&
                    original->feature.profile_plane_offset==preview.feature.profile_plane_offset;
                if(property_owned_sketch_draft_) {
                    const auto saved=std::ranges::find(document.sketches,property_owned_sketch_draft_->id,&zima::sketcher::Sketch::id);
                    if (unchanged)
                        unchanged=saved!=document.sketches.end()&&saved->serialized()==property_owned_sketch_draft_->serialized();
                    frame_unchanged = frame_unchanged && saved != document.sketches.end() &&
                        saved->plane == property_owned_sketch_draft_->plane &&
                        saved->plane_auto == property_owned_sketch_draft_->plane_auto;
                    if (saved == document.sketches.end()) document.sketches.push_back(*property_owned_sketch_draft_);
                    else *saved = *property_owned_sketch_draft_;
                }
                const auto targets=dialog->selected_assembly_targets();
                if(unchanged&&assembly_owner)unchanged=targets==assembly_owner->session.document().find_cut(pending.id)->target_occurrence_ids;
                preview_phase("draft");
                // Register the pending profile and its display plane first,
                // then resolve their common reference inputs once below.
                prepare_owned_profile_preview(document,preview,false);
                preview_phase("prepare profile");
                auto profile=std::ranges::find(document.sketches,preview.feature.sketch_id,&zima::sketcher::Sketch::id);
                if(profile!=document.sketches.end())extent_drag_baseline->profile_plane=profile->plane;
                // Length, thickness and operation changes do not move the
                // already resolved owned Sketch. Reuse that exact persisted
                // frame; placement/profile-frame edits still run the complete
                // resolver before publishing their preview.
                update_owned_profile_context_preview(document,preview,!frame_unchanged);
                // Resolving a Body can replace the Sketch vector. Cues and
                // publication must consume the resolved profile, not an old iterator.
                profile=std::ranges::find(document.sketches,preview.feature.sketch_id,&zima::sketcher::Sketch::id);
                preview_phase("resolve context");
                const bool native_wire=zima::document::feature_up_to_requires_exact_preview(preview.feature,
                    profile==document.sketches.end()?std::nullopt:std::optional{profile->normal()});
                const zima::kernel::ViewerMesh* input=nullptr;
                if(part_rollback_ && part_rollback_->part_document_id==owner_id && part_rollback_->input_body)
                    input=&part_rollback_->input_body->mesh;
                else if(owner&&!owner->session.calculated_boundaries().empty())
                    input=&owner->session.calculated_boundaries().back().mesh;
                else if(assembly_owner && !targetless_surface_profile(preview) &&
                        (preview.feature.type==document::FeatureType::Modeling ||
                         preview.feature.type==document::FeatureType::Projection ||
                         preview.feature.type==document::FeatureType::Wrapping) &&
                        !native_wire) {
                    if(!assembly_cut_index && retain_creation_scene && retain_creation_scene() &&
                            current_assembly_reference_scene(workspace_,*viewer_,owner_id)) {
                        // This root creation consumes the already published
                        // current material packet. Private annotations do not
                        // change its faces, native adjacency or source identity.
                        input=&viewer_->mesh();
                    } else {
                    const auto generation=source_generation();
                    if(!*assembly_input || *assembly_input_generation!=generation) {
                        // A targetless Projection/Wrap consumes only its owned
                        // profile/frame. Prepare material when a native target
                        // or a reference projection direction actually needs it.
                        auto source=assembly_owner->session.document();
                        if(assembly_cut_index) {
                            source=assembly_input_before_feature(source,preview.id);
                        }
                        *assembly_input=source.build_scene();
                        *assembly_input_generation=generation;
                    }
                    input=&**assembly_input;
                    }
                }
                try {
                    if(native_wire) {
                        FeatureExactPreview::Job job;
                        job.operation=zima::workspace::feature_preview_operation(document,preview);
                        job.source_generation=source_generation();
                        std::optional<FeatureExactPreview::Wire> existing;
                        if(owner) {
                            const auto& source=owner->session.document();
                            const auto& calculated=owner->session.calculated_boundaries();
                            // Retain one immutable source packet per generation,
                            // rather than copying the model on each numeric edit.
                            if(!*preview_sources||(**preview_sources).generation!=job.source_generation) {
                                PreviewSources captured;captured.generation=job.source_generation;
                                captured.references=zima::workspace::feature_preview_part_sources(owner->session,
                                    source.find_container(preview.id)?preview.id:std::string{});
                                if(const auto* before=zima::workspace::calculated_operation_input(owner->session,
                                        source.find_container(preview.id)?preview.id:std::string{}))captured.input=*before;
                                *preview_sources=std::move(captured);
                            }
                            job.references=(**preview_sources).references;job.input=(**preview_sources).input;
                            const auto* body=source.body_owner_for_object(preview.id);
                            if(!body)body=source.body_history.find(source.body_history.active_body_id());
                            if(body)job.frame={{body->scope.placement.x,body->scope.placement.y,body->scope.placement.z},
                                {body->scope.placement.rotation_x,body->scope.placement.rotation_y,body->scope.placement.rotation_z}};
                            if(unchanged&&!calculated.empty()&&
                                    !calculated.back().calculation_errors.contains(preview.id)) {
                                const auto* boundaries=&calculated;
                                if(body)if(const auto found=calculated.back().body_boundaries.find(body->scope.id);
                                        found!=calculated.back().body_boundaries.end())boundaries=&found->second.get();
                                FeatureExactPreview::Wire cached;
                                for(const auto& boundary:*boundaries) {
                                    for(const auto& edge:boundary.mesh.original_references.edges)
                                        if(zima::document::feature_material_wire_edge(preview,edge))cached.push_back(edge);
                                    if(!cached.empty())break;
                                }
                                if(!cached.empty())existing=std::move(cached);
                            }
                        } else {
                            auto source=assembly_owner->session.document();
                            if(unchanged) {
                                if(const auto* cut=source.find_cut(preview.id);cut&&!cut->preview_wire.empty()) {
                                    existing=cut->preview_wire;
                                    std::erase_if(*existing,[&](const auto& edge){return !zima::document::feature_material_wire_edge(preview,edge);});
                                }
                            }
                            if(assembly_cut_index) {
                                source=assembly_input_before_feature(source,preview.id);
                            }
                            job.external_sources=zima::workspace::feature_preview_external_sources(source,preview);
                            job.input=zima::workspace::feature_preview_assembly_input(source,targets);
                        }
                        exact_preview->request(std::move(job),std::move(existing),!unchanged);
                    } else {
                    exact_preview->clear();
                    // Keep native end targets in their containing Part reference universe;
                    // the command carrier holds only this Body and its pending Sketch.
                    const auto* references=owner?&owner->session.document():nullptr;
                    const zima::kernel::ViewerMesh empty_input;
                    if(preview.feature.type==zima::document::FeatureType::Projection) {
                        bool incomplete=false;
                        auto mesh=document.projection_preview_mesh(preview,input?*input:empty_input,references,&incomplete);
                        if(incomplete&&!preview.feature.projection.targets.empty())state_->setText(tr("Projection preview is incomplete. Check the Sketch plane and target faces."));
                        else if(state_->text()==tr("Projection preview is incomplete. Check the Sketch plane and target faces."))state_->clear();
                        viewer_->set_transient_edges(std::move(mesh.edges));
                        viewer_->set_transient_model_points(std::move(mesh.points));
                    }else if(preview.feature.type==zima::document::FeatureType::Wrapping) {
                        auto mesh=document.wrapping_preview_mesh(preview,input?*input:empty_input,references,true);
                        viewer_->set_transient_edges(std::move(mesh.edges));
                        if(primitive_origin_preview_mesh_)primitive_origin_preview_mesh_->images=std::move(mesh.images);
                    }else viewer_->set_transient_edges(document.feature_preview_edges(preview,input?*input:empty_input,references));
                    }
                    preview_phase("wire");
                } catch(const std::exception& error) {
                    exact_preview->clear();
                    // An empty or unfinished profile cannot supply a body wire,
                    // but its resolved work plane is valid editing context.
                    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_FEATURE_PREVIEW"))
                        std::fprintf(stderr,"Feature wire failed: %s\n",error.what());
                    viewer_->set_transient_edges({});
                    state_->setText(tr(error.what()));
                }
                // Relief witnesses depend on the newly generated offset wire.
                // The earlier frame update still sees the previous draft wire.
                if(primitive_origin_preview_mesh_&&profile!=document.sketches.end()&&
                        (preview.feature.type==document::FeatureType::Projection||
                         preview.feature.type==document::FeatureType::Wrapping))
                    primitive_origin_preview_mesh_->dimensions=feature_view_cues(
                        preview,*profile,viewer_->transient_edges()).dimensions.dimensions;
                const bool lightweight_context=(((owner||(retain_creation_scene&&retain_creation_scene()))&&original==nullptr)||
                    (preview.feature.type==document::FeatureType::Point&&current_point_input&&current_point_input()))&&
                    profile!=document.sketches.end()&&
                    profile->points.empty()&&profile->segments.empty()&&
                    profile->circles.empty()&&profile->arcs.empty()&&
                    profile->ellipses.empty()&&profile->elliptical_arcs.empty()&&
                    profile->bsplines.empty()&&profile->import_blocks.empty()&&
                    profile->offsets.empty()&&profile->texts.empty()&&
                    profile->symbols.empty()&&profile->external_references.empty();
                publish_profile_preview_scene(&document,preview,
                    lightweight_context);
                preview_phase("publish");
            } catch(const std::exception& error) {
                exact_preview->clear();
                if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_FEATURE_PREVIEW"))
                    std::fprintf(stderr,"Feature preview failed: %s\n",error.what());
                viewer_->set_transient_edges({});publish_profile_preview_scene(nullptr,preview,false);
                state_->setText(tr(error.what()));
            }
        });
    }
    if (feature_kind == zima::document::FeatureKind::Extrusion) {
        auto cut_wire_preview=std::make_shared<SheetCutWirePreview>();
        std::shared_ptr<const zima::kernel::ViewerMesh> cut_preview_input;
        if(part&&initial.extrusion.sheet_cut)
            *cut_wire_preview=cached_sheet_cut_wire(part->session,initial.id);
        if(part&&initial.extrusion.sheet_cut) {
            // Sheet Cut consumes only the active Body's persisted local input.
            // The document mesh may contain other Bodies and their placements;
            // the common transient renderer applies our Body placement once.
            auto mesh=std::make_shared<zima::kernel::ViewerMesh>();
            const auto& document=part->session.document();
            const auto* preview_body=document.body_owner_for_object(initial.id);
            if(!preview_body)preview_body=document.body_history.find(document.body_history.active_body_id());
            // Consume the same existing Body presentation context as Flat and
            // Sheet Profile. refresh_scene installs its local-to-scene mapping
            // before the first transient prism/rim submission (also in Assembly).
            sketch_properties_body_id_=preview_body?preview_body->scope.id:std::string{};
            if(rollback_boundary) {
                if(rollback_boundary->input_body)*mesh=rollback_boundary->input_body->mesh;
            } else {
                const auto* body=document.body_history.find(document.body_history.active_body_id());
                if(body) {
                    std::size_t count{};
                    for(std::size_t i=0;i<std::min(body->cursor,body->entries.size());++i) {
                        const auto& entry=body->entries[i];
                        const auto* container=entry.kind==zima::document::PartHistoryKind::Feature?document.find_container(entry.id):nullptr;
                        if(container&&container->feature_kind!=zima::document::FeatureKind::Sketch)++count;
                    }
                    if(auto input=part->session.calculated_body_boundary(body->scope.id,count))
                        *mesh=std::move(input->mesh);
                }
            }
            cut_preview_input=std::move(mesh);
            preserve_view_on_refresh_=true;
            refresh_scene({},true,retain_creation_scene);
        }
        install_profile_preview([this, owner_id, assembly_cut,
                                      cut_wire_preview,cut_preview_input,
                                      placement_preview,
                                      make_profile_preview_document,
                                      prepare_owned_profile_preview,
                                      update_owned_profile_context_preview,
                                      publish_extrusion_extent,
                                      publish_profile_preview_scene,
                                      extrusion_needs_input_bounds](
                                          const auto& preview) {
            const auto resolved_preview = placement_preview
                ? placement_preview(preview) : preview;
            try {
                if (assembly_cut) {
                    const auto* owner = workspace_.open_assembly(owner_id);
                    if (owner == nullptr) return;
                    zima::document::PartDocument preview_document;
                    preview_document.sketches = owner->session.document().sketches;
                    if (property_owned_sketch_draft_) {
                        const auto found = std::ranges::find(preview_document.sketches,
                            property_owned_sketch_draft_->id, &zima::sketcher::Sketch::id);
                        if (found == preview_document.sketches.end()) preview_document.sketches.push_back(*property_owned_sketch_draft_);
                        else *found = *property_owned_sketch_draft_;
                    }
                    prepare_owned_profile_preview(
                        preview_document, resolved_preview);
                    update_owned_profile_context_preview(
                        preview_document, resolved_preview);
                    publish_extrusion_extent(
                        preview_document, resolved_preview);
                    if (extrusion_needs_input_bounds(resolved_preview)) {
                        auto input_document = owner->session.document();
                        if (assembly_cut_rollback_ &&
                            assembly_cut_rollback_->assembly_document_id ==
                                input_document.document_id) {
                            for (auto& component : input_document.components) {
                                const auto found =
                                    assembly_cut_rollback_->
                                        input_component_bodies.find(
                                            component.occurrence_id);
                                if (found != assembly_cut_rollback_->
                                        input_component_bodies.end()) {
                                    component.calculated_source = found->second;
                                }
                            }
                        }
                        const auto input_scene = input_document.build_scene();
                        viewer_->set_transient_edges(
                            preview_document.extrusion_preview_edges(
                                resolved_preview, input_scene));
                    } else {
                        viewer_->set_transient_edges(
                            preview_document.extrusion_preview_edges(
                                resolved_preview));
                    }
                    publish_profile_preview_scene(
                        &preview_document, resolved_preview, false);
                } else {
                    const auto* owner = workspace_.open_part(owner_id);
                    if (owner == nullptr) return;
                    auto preview_document = make_profile_preview_document(owner->session.document(),resolved_preview);
                    if (property_owned_sketch_draft_) {
                        const auto found = std::ranges::find(preview_document.sketches,
                            property_owned_sketch_draft_->id, &zima::sketcher::Sketch::id);
                        if (found == preview_document.sketches.end()) preview_document.sketches.push_back(*property_owned_sketch_draft_);
                        else *found = *property_owned_sketch_draft_;
                    }
                    // The work-plane context immediately below resolves the
                    // whole transient document, including this owned Sketch.
                    // Register both first and resolve their common inputs once.
                    prepare_owned_profile_preview(
                        preview_document, resolved_preview, false);
                    update_owned_profile_context_preview(
                        preview_document, resolved_preview);
                    publish_extrusion_extent(
                        preview_document, resolved_preview);
                    std::vector<zima::kernel::ViewerEdge> profile_wire;
                    const zima::kernel::ViewerMesh* input_mesh = nullptr;
                    if(cut_preview_input)input_mesh=cut_preview_input.get();
                    else if (part_rollback_ &&
                        part_rollback_->part_document_id == owner_id &&
                        part_rollback_->input_body) {
                        input_mesh = &part_rollback_->input_body->mesh;
                    } else {
                        const auto& boundaries =
                            owner->session.calculated_boundaries();
                        if (!boundaries.empty()) {
                            input_mesh = &boundaries.back().mesh;
                        }
                    }
                    if (extrusion_needs_input_bounds(resolved_preview)) {
                        profile_wire=input_mesh == nullptr
                            ? preview_document.extrusion_preview_edges(
                                resolved_preview,1000,0,0,&owner->session.document())
                            : preview_document.extrusion_preview_edges(
                                resolved_preview, *input_mesh,0,&owner->session.document());
                    } else {
                        profile_wire=preview_document.extrusion_preview_edges(resolved_preview,1000,0,0,&owner->session.document());
                    }
                    const auto profile=std::ranges::find(preview_document.sketches,resolved_preview.extrusion.sketch_id,
                        &zima::sketcher::Sketch::id);
                    if(profile!=preview_document.sketches.end())
                        cut_wire_preview->append_estimate_or_current(resolved_preview,*profile,input_mesh,
                            owner->session.data_generation(),profile_wire);
                    viewer_->set_transient_edges(std::move(profile_wire));
                    publish_profile_preview_scene(
                        &preview_document, resolved_preview, false);
                }
                state_->setText(resolved_preview.extrusion.sheet_cut
                    ? tr("Azurový drát zobrazuje rozsah řezu a orientační hranice v plechu. Výsledné těleso se vypočítá až po OK.")
                    : tr("Azurový drát zobrazuje náhled vytažení."));
            } catch (const std::exception& error) {
                // An empty/incomplete owned Sketch prevents only the body
                // wire calculation. The already prepared placement plane,
                // profile offset/extent dimensions and manipulators remain
                // valid editing context and must still replace the previous
                // frame. Skipping this refresh was why a new Extrusion did
                // not react until after returning from Sketcher.
                viewer_->set_transient_edges({});
                publish_profile_preview_scene(nullptr, resolved_preview, false);
                state_->setText(QObject::tr(error.what()));
            }
        });
    } else if (feature_kind == zima::document::FeatureKind::Revolution) {
        install_profile_preview([this, owner_id, assembly_cut,
                                      placement_preview,
                                      make_profile_preview_document,
                                      prepare_owned_profile_preview,
                                      update_owned_profile_context_preview,
                                      publish_revolution_direction,
                                      publish_profile_preview_scene](
                                          const auto& preview) {
            const auto resolved_preview = placement_preview
                ? placement_preview(preview) : preview;
            try {
                if (assembly_cut) {
                    const auto* owner = workspace_.open_assembly(owner_id);
                    if (owner == nullptr) return;
                    zima::document::PartDocument preview_document;
                    preview_document.sketches = owner->session.document().sketches;
                    if (property_owned_sketch_draft_) {
                        const auto found = std::ranges::find(preview_document.sketches,
                            property_owned_sketch_draft_->id, &zima::sketcher::Sketch::id);
                        if (found == preview_document.sketches.end()) preview_document.sketches.push_back(*property_owned_sketch_draft_);
                        else *found = *property_owned_sketch_draft_;
                    }
                    prepare_owned_profile_preview(
                        preview_document, resolved_preview);
                    update_owned_profile_context_preview(
                        preview_document, resolved_preview);
                    publish_revolution_direction(
                        preview_document, resolved_preview);
                    viewer_->set_transient_edges(
                        preview_document.revolution_preview_edges(
                            resolved_preview));
                    publish_profile_preview_scene(
                        &preview_document, resolved_preview, false);
                } else {
                    const auto* owner = workspace_.open_part(owner_id);
                    if (owner == nullptr) return;
                    auto preview_document = make_profile_preview_document(owner->session.document(),resolved_preview);
                    if (property_owned_sketch_draft_) {
                        const auto found = std::ranges::find(preview_document.sketches,
                            property_owned_sketch_draft_->id, &zima::sketcher::Sketch::id);
                        if (found == preview_document.sketches.end()) preview_document.sketches.push_back(*property_owned_sketch_draft_);
                        else *found = *property_owned_sketch_draft_;
                    }
                    prepare_owned_profile_preview(
                        preview_document, resolved_preview, false);
                    update_owned_profile_context_preview(
                        preview_document, resolved_preview);
                    publish_revolution_direction(
                        preview_document, resolved_preview);
                    viewer_->set_transient_edges(
                        preview_document.revolution_preview_edges(
                            resolved_preview));
                    publish_profile_preview_scene(
                        &preview_document, resolved_preview, false);
                }
                state_->setText(tr("Azurový drát zobrazuje náhled rotace."));
            } catch (const std::exception& error) {
                // Revolution has the same partial-preview contract as
                // Extrusion: a missing closed profile/axis may suppress the
                // operation wire, never its live work plane and dimensions.
                viewer_->set_transient_edges({});
                publish_profile_preview_scene(nullptr, resolved_preview, false);
                state_->setText(QObject::tr(error.what()));
            }
        });
    }
    if ((feature_kind == zima::document::FeatureKind::Extrusion ||
        feature_kind == zima::document::FeatureKind::Revolution || feature_kind == zima::document::FeatureKind::Feature)) {
        dialog->set_edit_sketch_callback(
            [this, dialog, owner_id, edit_mode, pending_profile_edit, assembly_cut,retain_creation_scene](
                zima::document::HistoryContainer pending_feature) {
            const bool extrusion = pending_feature.feature_kind ==
                zima::document::FeatureKind::Extrusion;
            const std::string sketch_id = pending_feature.feature_kind == zima::document::FeatureKind::Feature ? pending_feature.feature.sketch_id : extrusion
                ? pending_feature.extrusion.sketch_id
                : pending_feature.revolution.sketch_id;
            if (!edit_mode) {
                if (!property_owned_sketch_draft_) return;
                auto draft_container =
                    zima::document::PartDocument::create_sketch_container();
                draft_container.id = pending_feature.id;
                draft_container.feature_id = pending_feature.feature_id;
                draft_container.feature_parent_id = pending_feature.id;
                draft_container.container_origin = pending_feature.container_origin;
                draft_container.name = pending_feature.name;
                draft_container.placement = pending_feature.placement;
                // Sheet Revolution resolves its profile from the sheet edge and
                // material side. A generic Sketch carrier loses that policy and
                // opens Sketcher in a different plane from the rotation preview.
                if (!extrusion && pending_feature.revolution.sheet_metal)
                    draft_container = pending_feature;
                auto draft_sketch = *property_owned_sketch_draft_;
                draft_sketch.owner_container_id = draft_container.id;
                zima::document::apply_automatic_sketch_work_plane(draft_sketch,
                    pending_feature.placement.references,
                    primitive_reference_geometry_);
                draft_sketch.plane_offset = pending_feature.feature_kind == zima::document::FeatureKind::Feature ? pending_feature.feature.profile_plane_offset : extrusion
                    ? pending_feature.extrusion.profile_plane_offset
                    : pending_feature.revolution.profile_plane_offset;
                if (!assembly_cut) {
                    auto* target_part = workspace_.open_part(owner_id);
                    if (target_part == nullptr) return;
                    auto next = target_part->session.document();
                    if (std::none_of(next.sketches.begin(), next.sketches.end(),
                            [&](const auto& sketch) {
                                return sketch.id == draft_sketch.id;
                            })) {
                        next.sketches.push_back(std::move(draft_sketch));
                        next.insert_history_entry(
                            zima::document::PartHistoryKind::Feature,
                            draft_container.id);
                        next.history.push_back(std::move(draft_container));
                    }
                    // Resolve the owned Sketch frame before activating Sketcher.
                    const auto& calculated = target_part->session.calculated_boundaries();
                    auto reference_geometry =
                        construction_reference_source_geometry(calculated);
                    append_reference_geometry(reference_geometry,
                        next.origin_viewer_mesh().original_references);
                    append_reference_geometry(reference_geometry,
                        next.construction_viewer_mesh().original_references);
                    next.resolve_constructions(reference_geometry);
                    // Entering Sketcher is not a document commit. Keep the
                    // resolved frame in the draft; Family Table must never
                    // receive this incomplete profile or evaluate its body.
                    const auto resolved = std::ranges::find(next.sketches,
                        sketch_id, &zima::sketcher::Sketch::id);
                    if (resolved != next.sketches.end())
                        property_owned_sketch_draft_ = *resolved;
                } else {
                    auto* target_assembly = workspace_.open_assembly(owner_id);
                    if (target_assembly == nullptr) return;
                    auto next = target_assembly->session.document().feature_document();
                    if (std::none_of(next.sketches.begin(), next.sketches.end(),
                            [&](const auto& sketch) {
                                return sketch.id == draft_sketch.id;
                            })) {
                        next.sketches.push_back(std::move(draft_sketch));
                        next.history.push_back(std::move(draft_container));
                    }
                    // Entering a native reference Sketch consumes the same
                    // exact placement supports as its Properties preview. Keep
                    // the complete carrier and resolver, but omit unrelated
                    // component geometry when no other definition consumes it.
                    const bool local_sketch=pending_feature.feature_kind==document::FeatureKind::Feature&&
                        pending_feature.feature.type==document::FeatureType::Sketch&&
                        retain_creation_scene&&retain_creation_scene()&&next.constructions.empty()&&
                        std::ranges::all_of(next.history,[](const auto& feature) {
                            return (feature.feature_kind==document::FeatureKind::Sketch||
                                (feature.feature_kind==document::FeatureKind::Feature&&
                                 feature.feature.profile_source==document::ProfileSource::Internal&&
                                 (feature.feature.type==document::FeatureType::Sketch||feature.feature.type==document::FeatureType::Point)))&&
                                std::ranges::all_of(feature.placement.references,[](const auto& reference) {
                                    return reference.branch_sources.empty()&&!reference.perpendicular_distance;
                                });
                        })&&std::ranges::all_of(next.sketches,[](const auto& sketch) {
                            return sketch.external_references.empty()&&sketch.plane_reference_owner_id.empty();
                        });
                    if(local_sketch) {
                        std::vector<document::ConstructionReference> requested;
                        for(const auto& feature:next.history)
                            requested.insert(requested.end(),feature.placement.references.begin(),feature.placement.references.end());
                        kernel::ViewerReferenceGeometry selected;
                        if(!requested.empty())selected=document::PlacementReferenceGeometryIndex(
                            primitive_reference_geometry_,requested).select(requested);
                        std::optional<document::PartDocument> oracle;
                        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_WORK_PLANE_ORACLE")) {
                            oracle=next;oracle->resolve_constructions(primitive_reference_geometry_);
                        }
                        next.resolve_constructions(std::move(selected));
                        if(oracle) {
                            viewer_->setProperty("featureWorkPlaneOracleComparisons",
                                viewer_->property("featureWorkPlaneOracleComparisons").toULongLong()+1);
                            if(next.history!=oracle->history||next.reference_errors!=oracle->reference_errors||
                                    !std::ranges::equal(next.sketches,oracle->sketches,[](const auto& a,const auto& b) {
                                        return a.serialized()==b.serialized();
                                    })) {
                                viewer_->setProperty("featureWorkPlaneOracleFailure",true);
                                throw std::runtime_error("Sketch entry supports differ from the complete native input");
                            }
                        }
                    } else next.resolve_constructions(primitive_reference_geometry_);
                    const auto resolved=std::ranges::find(next.sketches,sketch_id,&zima::sketcher::Sketch::id);
                    if(resolved!=next.sketches.end())property_owned_sketch_draft_=*resolved;
                }
            }
            // A standalone Sketch transformed into its first Extrusion/
            // Revolution already exists in History, so edit_mode is true.
            // It is nevertheless still the same pending profile transaction:
            // preserve every live field (length/end condition/direction and
            // placement orientation) before entering Sketcher, exactly like
            // a brand-new owned profile.
            property_owned_feature_draft_ = pending_feature;
            if (!edit_mode || pending_profile_edit) {
                pending_profile_feature_ = std::move(pending_feature);
            }
            if (property_owned_sketch_draft_) {
                sweep_profile_sketch_draft_ = *property_owned_sketch_draft_;
                std::shared_ptr<PreparedProfileControls> controls;
                if(!edit_mode && !assembly_cut && retain_creation_scene && retain_creation_scene() &&
                        pending_profile_feature_ && pending_profile_feature_->feature_kind==document::FeatureKind::Feature &&
                        pending_profile_feature_->feature.type==document::FeatureType::Modeling &&
                        pending_profile_feature_->feature.profile_source==document::ProfileSource::Internal) {
                    controls=std::make_shared<PreparedProfileControls>();
                    controls->initial=*pending_profile_feature_;
                    QTimer::singleShot(350,this,[this,weak=std::weak_ptr{controls},sketch_id,retain_creation_scene] {
                        const auto next=weak.lock();
                        if(!next || active_sketch_id_!=sketch_id || !retain_creation_scene() ||
                                !pending_profile_feature_ || *pending_profile_feature_!=next->initial)return;
                        next->commit=std::make_shared<PrimitivePropertiesDialog::CommitCallback>();
                        next->dialog=new PrimitivePropertiesDialog(next->initial,false,!next->initial.revolution.sheet_metal,
                            [commit=next->commit](document::HistoryContainer value,std::vector<std::string> targets) {
                                if(*commit)(*commit)(std::move(value),std::move(targets));
                            },this);
                        next->dialog->ensurePolished();
                    });
                }
                const int start_side=document::attached_revolution_side(*property_owned_feature_draft_,*property_owned_sketch_draft_);
                embedded_sketch_finished_ = [this, sketch_id,controls,start_side](zima::sketcher::Sketch sketch) {
                    if(property_owned_feature_draft_&&document::preserve_attached_revolution_direction(
                            *property_owned_feature_draft_,start_side,sketch)&&pending_profile_feature_&&
                            pending_profile_feature_->id==property_owned_feature_draft_->id)
                        pending_profile_feature_->revolution.direction=property_owned_feature_draft_->revolution.direction;
                    property_owned_sketch_draft_ = std::move(sketch);
                    if(controls)tree_->setProperty("returningProfileControls",QVariant::fromValue(controls));
                    const auto reset=qScopeGuard([&] {
                        if(controls)tree_->setProperty("returningProfileControls",{});
                    });
                    // Reuse the normal return-to-feature transition, keeping
                    // geometry in the pending draft until the feature's OK.
                    active_sketch_id_ = sketch_id;
                    finish_active_sketch();
                };
            }
            active_sketch_id_ = sketch_id;
            selected_sketch_id_ = active_sketch_id_;
            if(edit_mode&&!assembly_cut&&owned_profile_input_)
                static_cast<void>(owned_profile_input_->retain());
            retain_sketch_scene_=retain_creation_scene ? std::function<bool()>{[this,retain_creation_scene,sketch_id] {
                return active_sketch_id_==sketch_id&&retain_creation_scene();
            }} : std::function<bool()>{};
            clear_selected_sketch_geometry();
            tree_->clearSelection();
            viewer_->clear_selection();
            // The closing Properties handler publishes the complete Sketch
            // interaction after removing its parameter overlays. The unchanged
            // creation input needs no intermediate material publication.
            if(!retain_sketch_scene_||!retain_sketch_scene_()||dialog->property("retainForSketchEditing").toBool())refresh_scene();
            // Entering the owned profile from Extrusion/Revolution follows
            // the same camera contract as the standalone SKETCH button. Run
            // it after the feature dialog has finished closing; its teardown
            // refreshes the scene once more and used to leave the camera in
            // the previous 3D view instead of looking along the sketch-plane
            // normal.
            QTimer::singleShot(0, this, [this, sketch_id] {
                if (active_sketch_id_ == sketch_id) align_active_sketch_view();
            });
        });
    }
    if(feature_kind==zima::document::FeatureKind::Feature) {
        auto baseline=std::make_shared<zima::document::FeatureParameters>();
        viewer_->set_extent_manipulator_callbacks(
            [dialog,baseline](const std::string&){*baseline=dialog->pending_value().feature;},
            [dialog,baseline,extent_drag_baseline](const std::string& key,double coordinate) {
                if(key.starts_with("feature_profile_start")) {
                    // Each side's handle points outward; recover the same
                    // authored offset through the resolved Sketch normal.
                    const double delta=coordinate*baseline->side_direction_sign(key.ends_with("1")?1:0);
                    dialog->set_inline_parameter_value("profile_offset",baseline->profile_plane_offset+
                        zima::sketcher::plane_offset_delta_for_normal_displacement(extent_drag_baseline->profile_plane,delta));
                } else if(key=="side0_length"||key=="side1_length") {
                    dialog->set_feature_length_from_drag(key=="side0_length"?0:1,coordinate,baseline->reversed_sides);
                } else if(key=="side0_angle"||key=="side1_angle") {
                    const auto side=key=="side0_angle"?0:1;
                    dialog->set_feature_angle_from_drag(side,baseline->sides[side].angle_degrees+
                        coordinate/25.*180./std::numbers::pi,baseline->reversed_sides);
                }
            },[]{});
    } else if (feature_kind == zima::document::FeatureKind::Extrusion) {
        viewer_->set_extent_manipulator_callbacks(
            [dialog, extent_drag_baseline](const std::string&) {
                extent_drag_baseline->offset = dialog->profile_plane_offset();
                extent_drag_baseline->length = dialog->forward_extent_length();
                extent_drag_baseline->reverse_length =
                    dialog->reverse_extent_length();
                extent_drag_baseline->extent_mode =
                    dialog->profile_extent_mode();
                extent_drag_baseline->reversed = dialog->extrusion_direction_reversed();
            },
            [dialog, extent_drag_baseline](const std::string& key, double coordinate) {
                if (key == "profile_start") {
                    // The purple start point owns the profile-plane offset,
                    // not the extrusion length.  Moving it must translate the
                    // start plane in the dragged screen/world direction while
                    // preserving the entered length; changing both values made
                    // the line appear to react against the pointer.  The end
                    // point remains the independent length manipulator.
                    const double normal_displacement =
                        extent_drag_baseline->reversed ? -coordinate : coordinate;
                    dialog->set_profile_offset_and_forward_length(
                        extent_drag_baseline->offset +
                            zima::sketcher::
                                plane_offset_delta_for_normal_displacement(
                                    extent_drag_baseline->profile_plane,
                                    normal_displacement),
                        extent_drag_baseline->length);
                } else if (key == "length_forward") {
                    if (extent_drag_baseline->extent_mode ==
                            zima::document::ProfileExtentMode::Symmetric) {
                        dialog->set_forward_extent_length(std::abs(coordinate));
                        return;
                    }
                    dialog->set_forward_extent_and_direction(
                        std::abs(coordinate),
                        coordinate < 0.0
                            ? !extent_drag_baseline->reversed
                            : extent_drag_baseline->reversed);
                } else if (key == "length_reverse") {
                    dialog->set_reverse_extent_and_direction(
                        std::abs(coordinate),
                        coordinate < 0.0
                            ? !extent_drag_baseline->reversed
                            : extent_drag_baseline->reversed);
                }
            }, [] {});
    } else if (feature_kind == zima::document::FeatureKind::Revolution) {
        viewer_->set_extent_manipulator_callbacks(
            [dialog, extent_drag_baseline](const std::string&) {
                extent_drag_baseline->length =
                    dialog->forward_extent_length();
                extent_drag_baseline->reverse_length =
                    dialog->reverse_extent_length();
                extent_drag_baseline->extent_mode =
                    dialog->profile_extent_mode();
                extent_drag_baseline->reversed =
                    dialog->extrusion_direction_reversed();
            },
            [dialog, extent_drag_baseline](const std::string& key,
                    double coordinate) {
                if (!key.starts_with("revolution_angle_")) return;
                constexpr double cue_radius = 25.0;
                const double delta_degrees = coordinate / cue_radius *
                    180.0 / std::numbers::pi;
                if (key == "revolution_angle_reverse") {
                    const double signed_magnitude =
                        extent_drag_baseline->reverse_length + delta_degrees;
                    dialog->set_reverse_extent_and_direction(
                        std::clamp(std::abs(signed_magnitude), 0.001,
                            360.0 - extent_drag_baseline->length),
                        signed_magnitude < 0.0
                            ? !extent_drag_baseline->reversed
                            : extent_drag_baseline->reversed);
                    return;
                }
                const double signed_magnitude =
                    extent_drag_baseline->length + delta_degrees;
                const double maximum = extent_drag_baseline->extent_mode ==
                        zima::document::ProfileExtentMode::TwoSides
                    ? 360.0 - extent_drag_baseline->reverse_length
                    : extent_drag_baseline->extent_mode ==
                            zima::document::ProfileExtentMode::Symmetric
                        ? 180.0 : 360.0;
                dialog->set_forward_extent_and_direction(
                    std::clamp(std::abs(signed_magnitude), 0.001, maximum),
                    signed_magnitude < 0.0
                        ? !extent_drag_baseline->reversed
                        : extent_drag_baseline->reversed);
            }, [] {});
    }
    if(opening_paste_seed_)dialog->preserve_opening_direction();
    properties_dialog_ = dialog;
    track_tree_edit(dialog);

    const std::string dialog_container_id = initial.id;
    if (!assembly_cut &&
        feature_kind == zima::document::FeatureKind::DrillPoint) {
        drill_point_dialog_ = dialog;
        pending_drill_point_faces_ = initial.drill_point.bottom_faces;
        drill_point_face_selection_active_ = true;
        dialog->set_drill_point_face_callbacks(
            [this](std::size_t index) { remove_drill_point_face(index); },
            [this] {
                drill_point_face_selection_active_ = true;
                refresh_drill_point_selection_ui();
                state_->setText(tr(
                    "Vyberte kruhová dna otvorů pro vrtací špičky."));
            });
        refresh_drill_point_selection_ui();
    }
    if (edit_mode && !assembly_cut &&
        (feature_kind == zima::document::FeatureKind::Fillet ||
         feature_kind == zima::document::FeatureKind::Chamfer)) {
        edge_treatment_selection_ = feature_kind;
        edge_treatment_preview_parameters_ = initial.edge_treatment;
        edge_treatment_preview_owner_id_ = initial.id;
        edge_treatment_hover_seed_.reset();
        viewer_->set_feature_hover_edges({});
        edge_treatment_dialog_ = dialog;
        if (const auto* part = workspace_.open_part(owner_id))
            dialog->set_dimension_layouts(part->session.document().dimension_layouts);
        pending_edge_treatment_edges_ =
            initial.edge_treatment.flattened_edges();
        pending_edge_treatment_groups_ = initial.edge_treatment.routes;
        pending_edge_treatment_seeds_.clear();
        for (const auto& route : pending_edge_treatment_groups_) {
            if (!route.empty()) pending_edge_treatment_seeds_.push_back(route.front());
        }
        dialog->set_edge_groups(pending_edge_treatment_groups_);
        dialog->set_edge_group_callbacks(
            [this](std::size_t group, std::optional<std::size_t> member) {
                remove_edge_treatment_member(group, member);
            },
            [this](std::size_t group) { restore_edge_treatment_route(group); });
        dialog->set_preview_callback([this](const auto& preview) {
            edge_treatment_preview_parameters_ = preview.edge_treatment;
            refresh_edge_treatment_preview();
        });
        refresh_edge_treatment_selection_ui();
    }
    if (edit_mode && !assembly_cut &&
        feature_kind == zima::document::FeatureKind::Shell) {
        shell_dialog_ = dialog;
        pending_shell_faces_ = initial.shell.selected_faces;
        shell_face_selection_active_ = true;
        dialog->set_shell_face_callbacks(
            [this](std::size_t index) { remove_shell_face(index); },
            [this] {
                shell_dialog_->set_shell_source_selection_active(false);
                shell_face_selection_active_ = true;
                refresh_shell_selection_ui();
                state_->setText(shell_dialog_->pending_value().shell.thickness==0.?tr("Vyberte plochy k ponechání. MMB výběr ukončí."):
                    tr("Vyberte plochy, které má Shell otevřít."));
            });
        configure_shell_source_entry(dialog);
        refresh_shell_selection_ui();
    }
    connect(dialog, &QDialog::rejected, this, [this, dialog_container_id] {
        if (!pending_profile_feature_ ||
            pending_profile_feature_->id != dialog_container_id) return;
        if (pending_profile_transform_original_ &&
            pending_profile_transform_original_->id == dialog_container_id) {
            // Conversion and its owned Sketch stayed in the Properties draft.
            pending_profile_feature_.reset();
            pending_profile_transform_original_.reset();
            return;
        }
        // Part and Assembly owned profiles stay transient until OK.
        pending_profile_feature_.reset();
    });
    if (assembly_cut_index) {
        assembly_cut_rollback_ = AssemblyCutRollbackContext{
            assembly->session.document().document_id, container_id,
            *assembly_cut_index, edited_cut->input_component_bodies};
        if (!deferred_profile_preview) {
            preserve_view_on_refresh_ = true;
            refresh_scene();
        }
    }
    if (rollback_boundary) {
        part_rollback_ = PartRollbackContext{
            part->session.document().document_id, *rollback_occurrence,
            rollback_boundary->history_index, rollback_boundary->input_body};
        if (!deferred_profile_preview) {
            preserve_view_on_refresh_ = true;
            refresh_scene();
        }
    }
    if (deferred_profile_preview)
        dialog->set_preview_callback(std::move(deferred_profile_preview));
    profile_phase("preview setup");
    connect(dialog, &QObject::destroyed, this, [this, dialog_container_id,profile_command,retain_creation_scene,restore_edit_scene,
            retain_local_references,reference_generation=primitive_reference_geometry_generation_,
            owner_id,prepare_point_native_input,current_point_input,retained_point_input,retain_point_input_key,
            body_preview_context=(feature_kind==zima::document::FeatureKind::Extrusion&&initial.extrusion.sheet_cut)||
                (feature_kind==zima::document::FeatureKind::Feature&&part!=nullptr)] {
        QElapsedTimer closing_timer;closing_timer.start();
        // SKETCH is a transition into the profile sub-editor, not the end of
        // the container edit session. Keep the rollback input alive while
        // that exact owned Sketch is active; otherwise the teardown refresh
        // replaces the correct pre-feature/wire context with the calculated
        // final solid inside Sketcher.
        bool entering_owned_profile_sketch = property_owned_sketch_draft_ &&
            property_owned_sketch_draft_->id == active_sketch_id_ &&
            property_owned_sketch_draft_->owner_container_id == dialog_container_id;
        if (!entering_owned_profile_sketch && !active_sketch_id_.empty()) {
            if (const auto* active_part = workspace_.open_part(
                    workspace_.active_document_id())) {
                entering_owned_profile_sketch = std::any_of(
                    active_part->session.document().sketches.begin(),
                    active_part->session.document().sketches.end(),
                    [&](const auto& sketch) {
                        return sketch.id == active_sketch_id_ &&
                            sketch.owner_container_id == dialog_container_id;
                    });
            } else if (const auto* active_assembly = workspace_.open_assembly(
                           workspace_.active_document_id())) {
                entering_owned_profile_sketch = std::any_of(
                    active_assembly->session.document().sketches.begin(),
                    active_assembly->session.document().sketches.end(),
                    [&](const auto& sketch) {
                        return sketch.id == active_sketch_id_ &&
                            sketch.owner_container_id == dialog_container_id;
                    });
            }
        }
        if (!entering_owned_profile_sketch) {
            property_owned_sketch_draft_.reset();
            property_owned_feature_draft_.reset();
        }
        const bool keep_point_input=!entering_owned_profile_sketch&&prepare_point_native_input&&
            restore_edit_scene&&current_point_input&&current_point_input()&&
            *retained_point_input&&(*retained_point_input)();
        const auto input_presentation_current=[this,origins=visible_local_origin_ids_,
                occurrences=visible_occurrence_origin_paths_,inspection=construction_dimension_object_id_] {
            return visible_local_origin_ids_==origins&&visible_occurrence_origin_paths_==occurrences&&
                construction_dimension_object_id_==inspection;
        };
        if(keep_point_input)*retain_point_input_key=owner_id+":point-input:"+dialog_container_id;
        if(body_preview_context)sketch_properties_body_id_.clear();
        properties_dialog_ = nullptr;
        edge_treatment_dialog_ = nullptr;
        edge_treatment_selection_.reset();
        edge_treatment_hover_seed_.reset();
        pending_edge_treatment_edges_.clear();
        pending_edge_treatment_groups_.clear();
        pending_edge_treatment_seeds_.clear();
        edge_treatment_preview_owner_id_.clear();
        shell_dialog_ = nullptr;
        shell_face_selection_active_ = false;
        pending_shell_faces_.clear();
        drill_point_dialog_ = nullptr;
        drill_point_face_selection_active_ = false;
        pending_drill_point_faces_.clear();
        extrusion_target_dialog_ = nullptr;
        extrusion_target_assembly_cut_ = false;
        primitive_reference_dialog_ = nullptr;
        pending_primitive_reference_index_.reset();
        primitive_reference_auto_advance_ = false;
        const bool keep_local_references=entering_owned_profile_sketch &&
            retain_local_references && retain_creation_scene() &&
            reference_generation==primitive_reference_geometry_generation_;
        auto retired_references=std::move(primitive_reference_geometry_);set_primitive_reference_geometry({});
        primitive_origin_preview_mesh_.reset();
        primitive_origin_preview_in_overlay_ = false;
        parameter_dimension_preview_.reset();
        primitive_parameter_owner_id_.clear();
        // Parameter/placement dimensions belong to the feature-properties
        // interaction. In particular, SKETCH transitions into a different
        // editor whose view must contain only Sketch constraints/dimensions.
        construction_dimension_object_id_.clear();
        primitive_translation_dof_ = 3;
        tree_->setProperty("commandSelectionActive", false);
        viewer_->set_transient_edges({});
        viewer_->set_transient_context_mesh({});
        viewer_->set_transient_dimensions({});
        viewer_->set_extent_manipulator(std::nullopt);
        viewer_->set_operation_direction_indicator(std::nullopt);
        viewer_->set_extent_manipulator_callbacks({}, {}, {});
        viewer_->set_feature_preview_owners({});
        viewer_->set_candidate_filter({});
        viewer_->set_candidate_priority({});
        viewer_->set_constraint_reference_highlights({}, {});
        viewer_->set_inspected_faces({});
        viewer_->set_edge_treatment_selection_edges({});
        viewer_->set_feature_hover_edges({});
        if (!entering_owned_profile_sketch) {
            owned_profile_input_.reset();
            part_rollback_.reset();
            assembly_cut_rollback_.reset();
        }
        refresh_tabs();
        if(profile_command)std::fprintf(stderr,"Profile command close cleanup: %.3f ms\n",closing_timer.nsecsElapsed()/1e6);
        closing_timer.restart();
        // See the identical guard in show_construction_properties()'s
        // destroyed handler: closing this dialog must not re-fit/zoom the
        // camera to the just-committed (or reverted) feature geometry.
        preserve_view_on_refresh_ = true;
        refresh_scene({},true,restore_edit_scene?restore_edit_scene:retain_creation_scene);
        if(keep_point_input&&viewer_->has_retained_scene(*retain_point_input_key)&&
                current_assembly_reference_scene(workspace_,*viewer_,owner_id)) {
            const auto* source=workspace_.open_assembly(owner_id);
            const auto normal_scene_current=[this,owner_id,identity=source->runtime_identity,
                    generation=source->session.data_generation(),publication=viewer_->base_mesh_revision(),
                    origins=visible_local_origin_ids_,occurrences=visible_occurrence_origin_paths_] {
                const auto* source=workspace_.open_assembly(owner_id);
                return source&&source->runtime_identity==identity&&source->session.data_generation()==generation&&
                    current_assembly_reference_scene(workspace_,*viewer_,owner_id)&&
                    viewer_->base_mesh_revision()==publication&&visible_local_origin_ids_==origins&&
                    visible_occurrence_origin_paths_==occurrences;
            };
            prepared_properties_input_=PreparedPropertiesInput{dialog_container_id,
                *retain_point_input_key,viewer_,normal_scene_current,input_presentation_current,std::move(retired_references)};
        }
        if(profile_command)std::fprintf(stderr,"Profile command close scene: %.3f ms\n",closing_timer.nsecsElapsed()/1e6);
        if (entering_owned_profile_sketch) {
            clear_selected_sketch_geometry();
            tree_->clearSelection();
            viewer_->clear_selection();
        }
        if(keep_local_references && retain_creation_scene())
            owned_sketch_references_=OwnedSketchReferences{dialog_container_id,viewer_,
                retain_creation_scene,std::move(retired_references)};
        else retire_reference_geometry(std::move(retired_references));
    });
    dialog->show();
    profile_phase("dialog show");
    if(feature_kind==zima::document::FeatureKind::Feature)install_projection_properties(dialog,owner_id);
    profile_phase("projection controls");
    if(feature_kind==zima::document::FeatureKind::Feature)install_wrapping_properties(dialog,owner_id);
    profile_phase("wrapping controls");
    if(feature_kind==zima::document::FeatureKind::MechKeyway)install_mech_keyway_properties(dialog,owner_id);
    // Properties is not a picking command by itself. Keep all model hover
    // disabled until the user explicitly requests one placement/Up-to
    // reference field; that command installs its own exact selection
    // contract and returns here after one confirmed pick.
    if(dialog->mech_keyway_panel()&&!edit_mode) {
        dialog->mech_keyway_panel()->begin_entry(0);
    } else if (drill_point_dialog_ != nullptr) {
        refresh_drill_point_selection_ui();
    } else if (shell_dialog_ != nullptr) {
        refresh_shell_selection_ui();
    } else if (edge_treatment_selection_) {
        refresh_edge_treatment_selection_ui();
    } else if (supports_placement_reference_picking(feature_kind) &&
               primitive_reference_dialog_ != nullptr) {
        const auto first = primitive_reference_dialog_->first_empty_position_index();
        if (first < 3)
            start_primitive_reference_selection(first, true);
    } else {
        set_primitive_properties_dimension_selection();
    }
    profile_phase("selection setup");
}

} // namespace zima::app

void zima::app::AssemblyWorkspaceWindow::explode_part_block(const std::string& id) {
    if(workspace::explode_part_block(workspace_,workspace_.active_document_id(),id)) {
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    }
}
