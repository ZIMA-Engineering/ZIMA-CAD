#include "../print_workspace.hpp"
#include "sketch_fillet_helpers.hpp"
#include <zima/sketcher/equation_curve.hpp>
#include "model_label.hpp"
#include <zima/workspace/render_operations.hpp>
#include "../assembly_scene_reference.hpp"
#include "../flexibility_motion_controller.hpp"
#include "../wire_fem_workspace.hpp"
#include "../ordinary_occurrence_pick.hpp"
#include "../assembly_activation_scene.hpp"
#include "../assembly_annotation_scene.hpp"
#include "../occurrence_annotation_mesh.hpp"
#include "../retire_reference_geometry.hpp"
#include "../visible_reference_selection.hpp"
#include "../mech_keyway_view_cues.hpp"
#include "../mech_groove_view_cues.hpp"
#include "../mech_spline_view_cues.hpp"
#include "../parameter_value_labels.hpp"
#include "../tree_expansion_state.hpp"
#include "../model_tree.hpp"
#include <zima/document/loft.hpp>
#include <zima/document/feature_parameter_dimensions.hpp>
#include <zima/document/edge_treatment_selection.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/document/pattern_dimensions.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/assembly_scene.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/save_properties.hpp>
#include <zima/workspace/shaft_thread_operations.hpp>
#include <zima/document/holes.hpp>
#include "workspace_internal.hpp"
#include "../document_numeric_display.hpp"
#include "ordinary_selection.hpp"
#include "../feature_view_cues.hpp"
#include "../authored_feature_wire.hpp"
#include "../curve_point_annotations.hpp"
#include <zima/document/helical_geometry.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <zima/document/sheet_form_dimensions.hpp>
#include <zima/document/component_source.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/kernel/surface_shell_identity.hpp>
#include "../sketch_point_pick_priority.hpp"
#include "../surface_wire_visibility.hpp"
#include "../sketch_external_reference_kind.hpp"
#include <zima/ui/operation_activity.hpp>
#include "../surface_trim_dialog.hpp"
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QThreadPool>
#include <QCoreApplication>
#include <QTimer>
#include <cstdio>
#include "../../common/interaction_colors.hpp"

namespace zima::app {
using namespace workspace_detail;

namespace {
// Sketcher temporarily replaces the entire Tree. Keep its detached model
// root local to this widget and this one private profile transaction.
struct SuspendedProfileTree {
    std::vector<std::unique_ptr<QTreeWidgetItem>> roots;
    std::vector<QTreeWidgetItem*> expanded;
    std::function<bool()> current;
    std::string sketch,container;
};


}

void AssemblyWorkspaceWindow::schedule_background_physical_analysis() {
    if(closing_||properties_dialog_||!active_sketch_id_.empty()||part_rollback_||assembly_cut_rollback_)return;
    const auto generation=++background_physical_analysis_schedule_generation_;
    if(background_physical_analysis_scheduled_)return;
    background_physical_analysis_scheduled_=true;
    // Exact integration is intentionally idle work. Resetting this short
    // grace period on every scene publication prevents a just-completed model
    // command from immediately competing with the user's next edit.
    QTimer::singleShot(1500,this,[this,generation] {
        background_physical_analysis_scheduled_=false;
        if(generation!=background_physical_analysis_schedule_generation_) {
            schedule_background_physical_analysis();
            return;
        }
        run_background_physical_analysis();
    });
}

void AssemblyWorkspaceWindow::run_background_physical_analysis() {
    if(closing_||properties_dialog_||!active_sketch_id_.empty()||part_rollback_||assembly_cut_rollback_)return;
    // Explicit operations (especially Save) own a guarded private snapshot.
    // Publishing speculative analysis while their nested event loop runs would
    // change its generation and prevent an otherwise unchanged Save from
    // marking the live document saved. Resume idle analysis after the operation.
    if(operation_activity_&&operation_activity_->active()) {
        schedule_background_physical_analysis();return;
    }
    const auto id=workspace_.active_document_id();
    const auto* part=workspace_.open_part(id);
    if(!part) {
        const auto* assembly=workspace_.open_assembly(id);
        if(!assembly)return;
        bool pending=false;
        try {pending=workspace::save_properties_pending(*assembly,workspace_);}
        catch(const std::exception&) {return;}
        if(!pending)return;
        const auto revision=assembly->session.revision(),generation=assembly->session.data_generation();
        const auto identity=assembly->runtime_identity;
        const auto key="assembly:"+std::to_string(reinterpret_cast<std::uintptr_t>(identity.get()))+":"+
            std::to_string(revision)+":"+std::to_string(generation);
        if(!background_physical_analysis_jobs_.insert(key).second)return;
        auto candidate=assembly->session.document();auto context=workspace_;const auto path=assembly->path;
        QPointer<AssemblyWorkspaceWindow> window(this);
        QThreadPool::globalInstance()->start([
                window,id,key,revision,generation,identity,path,
                candidate=std::move(candidate),context=std::move(context)]() mutable {
            bool changed=false;
            try {changed=workspace::refresh_save_properties(candidate,context,path);}
            catch(const std::exception&) {}
            auto* application=QCoreApplication::instance();
            if(!application)return;
            QMetaObject::invokeMethod(application,[window,id,key,revision,generation,identity,changed,
                    candidate=std::move(candidate)]() mutable {
                if(!window)return;
                window->background_physical_analysis_jobs_.erase(key);
                auto* current=window->workspace_.open_assembly(id);
                if((window->operation_activity_&&window->operation_activity_->active())||
                        !changed||!current||current->runtime_identity!=identity||
                        current->session.revision()!=revision||
                        current->session.data_generation()!=generation) {
                    window->schedule_background_physical_analysis();return;
                }
                current->session.update_source_geometry(std::move(candidate));
                if(window->workspace_.active_document_id()==id||
                        window->workspace_.displayed_document_id()==id) {
                    window->preserve_view_on_refresh_=true;
                    window->refresh_tabs();window->refresh_scene();
                }
            },Qt::QueuedConnection);
        },-1);
        return;
    }
    if(part->session.calculated_boundaries().empty())return;
    const auto& document=part->session.document();
    const auto& calculated=part->session.calculated_boundaries();
    bool pending=!calculated.back().physical_properties_current;
    if(!pending)for(const auto& row:document.body_properties)try {
        if(std::ranges::any_of(document::body_properties_inputs(document,calculated,row),
                [](const auto& input){return !input.body->physical_properties_current;})) {
            pending=true;break;
        }
    }catch(const std::invalid_argument&) {}
    // Historical bodies are materialized only for an explicit cursor move or
    // Properties rollback.  Idle work is reserved for physical analysis; an
    // unsolicited OCCT history replay competes with the user's next command.
    if(!pending)return;
    const auto revision=part->session.revision(),generation=part->session.data_generation();
    const auto identity=part->runtime_identity;
    const auto key="part:"+std::to_string(reinterpret_cast<std::uintptr_t>(identity.get()))+":"+
        std::to_string(revision)+":"+std::to_string(generation);
    if(!background_physical_analysis_jobs_.insert(key).second)return;
    auto candidate=document;auto boundaries=calculated;
    QPointer<AssemblyWorkspaceWindow> window(this);
    QThreadPool::globalInstance()->start([
            window,id,key,revision,generation,identity,
            candidate=std::move(candidate),boundaries=std::move(boundaries)]() mutable {
        bool changed=false;
        try {
            kernel::OcctKernel private_kernel;
            changed=workspace::complete_part_physical_analysis(
                private_kernel,candidate,boundaries,true);
        }catch(const std::exception&) {
            // Save and explicit inspection retain their synchronous error path.
            // Speculative analysis must never disturb the live document.
        }
        auto* application=QCoreApplication::instance();
        if(!application)return;
        QMetaObject::invokeMethod(application,[window,id,key,revision,generation,identity,changed,
                candidate=std::move(candidate),boundaries=std::move(boundaries)]() mutable {
            if(!window)return;
            window->background_physical_analysis_jobs_.erase(key);
            auto* current=window->workspace_.open_part(id);
            if((window->operation_activity_&&window->operation_activity_->active())||
                    !changed||!current||current->runtime_identity!=identity||
                    current->session.revision()!=revision||
                    current->session.data_generation()!=generation) {
                window->schedule_background_physical_analysis();
                return;
            }
            current->session.update_save_analysis(
                std::move(candidate),std::move(boundaries));
            if(window->workspace_.active_document_id()==id||
                    window->workspace_.displayed_document_id()==id) {
                window->preserve_view_on_refresh_=true;
                window->refresh_tabs();window->refresh_scene();
            }
        },Qt::QueuedConnection);
    },-1);
}

void append_sheet_from_body_source_pick_aliases(
        zima::kernel::ViewerMesh& mesh,
        const zima::document::PartDocument& document) {
    auto& geometry=mesh.original_references;
    const auto triangle_count=geometry.triangle_references.size();
    if(triangle_count==0||geometry.triangles.size()<triangle_count*3)return;
    for(const auto& conversion:document.history) {
        if(conversion.feature_kind!=
                zima::document::FeatureKind::SheetFromBody)
            continue;
        for(const auto& binding:
                conversion.sheet_from_body.child_bindings) {
            if(binding.detached)continue;
            std::vector<zima::kernel::FaceReference> sources;
            for(const auto& face:binding.faces)
                // Adjacent faces constrain conversion, but do not own this
                // child's material. Offering them here made a Flat selectable
                // as its neighbouring Fillet even away from the rounded face.
                if(face.role!=zima::document::SheetFromBodyFaceRole::Adjacent&&
                        face.reference.valid()&&
                        std::ranges::find(sources,face.reference)==
                            sources.end())
                    sources.push_back(face.reference);
            if(sources.empty())continue;
            for(std::size_t triangle=0;triangle<triangle_count;++triangle) {
                // Appending several source aliases may reallocate the vector.
                const auto generated=geometry.triangle_references[triangle];
                const auto& owner=generated.display_owner_id.empty()?
                    generated.sheet_owner:generated.display_owner_id;
                if(owner!=binding.feature_id||
                        (generated.sheet_role!=
                            zima::kernel::SheetFaceRole::SideA&&
                         generated.sheet_role!=
                            zima::kernel::SheetFaceRole::SideB))
                    continue;
                for(auto source:sources) {
                    source.instance_path=generated.instance_path;
                    source.sheet_owner=source.owner_id;
                    source.display_owner_id=source.owner_id;
                    source.sheet_role=generated.sheet_role;
                    const auto offset=triangle*3;
                    geometry.triangles.insert(geometry.triangles.end(),{
                        geometry.triangles[offset],
                        geometry.triangles[offset+1],
                        geometry.triangles[offset+2]});
                    geometry.triangle_references.push_back(
                        std::move(source));
                }
            }
        }
    }
}

void append_surface_shell_source_pick_aliases(
        zima::kernel::ViewerMesh& mesh,
        const zima::document::PartDocument& document) {
    auto& geometry=mesh.original_references;
    const auto triangle_count=geometry.triangle_references.size();
    if(triangle_count==0||geometry.triangles.size()<triangle_count*3)return;
    std::set<std::string> extractions;
    for(const auto& feature:document.history)
        if(feature.feature_kind==zima::document::FeatureKind::Shell&&
                !feature.suppressed&&feature.shell.thickness==0.)
            extractions.insert(feature.id);
    if(extractions.empty())return;
    for(std::size_t triangle=0;triangle<triangle_count;++triangle) {
        const auto& generated=geometry.triangle_references[triangle];
        const auto& owner=generated.display_owner_id.empty()?
            generated.owner_id:generated.display_owner_id;
        if(!extractions.contains(owner))continue;
        const auto source=zima::kernel::surface_shell_parent(
            generated.semantic_key);
        if(!source||!document.find_container(source->first))continue;
        auto alias=generated;
        alias.owner_id=source->first;
        alias.semantic_key=source->second;
        alias.display_owner_id=source->first;
        alias.sheet_owner=source->first;
        // Reuse the existing hidden container-pick layer. This is a transient
        // scene alias, not persisted sheet topology; one ordinary side marker
        // makes the exact coincident source face reachable through the visible
        // extracted surface without changing the displayed geometry.
        alias.sheet_role=zima::kernel::SheetFaceRole::SideA;
        alias.surface_result=false;
        const auto offset=triangle*3;
        geometry.triangles.insert(geometry.triangles.end(),{
            geometry.triangles[offset],geometry.triangles[offset+1],
            geometry.triangles[offset+2]});
        geometry.triangle_references.push_back(std::move(alias));
    }
}


void AssemblyWorkspaceWindow::refresh_scene(std::function<zima::kernel::ViewerMesh()> assembly_preview,
                                            bool rebuild_tree,
                                            std::function<bool()> retain_assembly_scene,
                                            std::function<std::optional<zima::kernel::ViewerMesh>()> prepared_assembly_input,
                                            bool retain_parameter_dimensions,
                                            bool staging_component) {
    delete FlexibilityMotionController::find(this);
    if(viewer_&&viewer_->property("tunnelDisplayMode").isValid()) {
        viewer_->set_display_mode(static_cast<viewer::DisplayMode>(viewer_->property("tunnelDisplayMode").toInt()));
        viewer_->setProperty("tunnelDisplayMode",QVariant{});
        if(viewer_->property("tunnelSourceOrigin").toBool()) {
            viewer_->set_transient_context_mesh({});
            viewer_->setProperty("tunnelSourceOrigin",QVariant{});
        }
        viewer_->set_transient_edges({});
        viewer_->set_result_caption({});
        viewer_->set_analysis_mesh_edges(false);
    }
    if(wire_fem_&&WireFemWorkspace::scene(*this))return;
    if(retain_parameter_dimensions)viewer_->set_transient_dimensions({});
    // Reopening the exact command consumes this entry before refreshing.
    // Any other scene transition retires it, including a different tab/View.
    if(prepared_properties_input_) {
        auto cached=std::move(*prepared_properties_input_);
        prepared_properties_input_.reset();
        if(cached.view)cached.view->discard_retained_scene(cached.scene_key);
        retire_reference_geometry(std::move(cached.references));
    }
    if(viewer_)viewer_->set_analysis_mesh_edges(active_fem_body()&&!properties_dialog_&&active_sketch_id_.empty()&&
        show_generated_fem_mesh_&&active_generated_fem_mesh()&&!(show_fem_deformation_&&active_fem_deformation()));
    if(!sketch_intersection_choices_.empty() && (!sketch_external_intersection_active_ ||
            !sketch_intersection_inputs_ || *sketch_intersection_inputs_!=sketch_intersection_inputs())) {
        sketch_intersection_choices_.clear();sketch_intersection_inputs_.reset();
    }
    const auto mark_assembly_reference_scene=[&](const std::shared_ptr<const AssemblyReferenceSnapshot>& previous = {},
            bool native_root_packet=false) {
        if(const auto* root=workspace_.open_assembly(workspace_.displayed_document_id());root &&
                (native_root_packet||(workspace_.active_document_id()==root->session.document().document_id &&
                    workspace_.active_occurrence_path().empty())) && !properties_dialog_ && active_sketch_id_.empty() &&
                !assembly_preview && !assembly_cut_rollback_ && !part_rollback_ && !derived_copy_assembly_preview_ &&
                !construction_parameter_preview_ && !primitive_origin_preview_mesh_) {
            const auto& input=root->session.document();
            // Both a newly prepared scene and a validated retained scene own
            // these exact references. Commands can borrow either publication.
            const bool point_history=std::ranges::all_of(input.constructions,[](const auto& object) {
                return object.kind==document::ConstructionKind::Point&&object.parent_construction_id.empty();
            })&&std::ranges::all_of(input.cuts,[](const auto& cut) {
                return cut.definition.feature_kind==document::FeatureKind::Feature&&
                    cut.definition.feature.type==document::FeatureType::Point;
            });
            // Standalone Points add their exact authored markers in build_scene.
            // Standalone Sketch display adds only its authored wire. Its Origin
            // references already belong to build_scene's construction packet.
            // Additional local-Origin context and history inspections remain
            // excluded below.
            // Point Features retain an owned Sketch as part of their native
            // definition. It is not shown as a Sketch in the ordinary View,
            // so its presence adds no app-only reference overlay.
            const bool authored_sketches=std::ranges::all_of(input.sketch_containers,[](const auto& owner) {
                return owner.feature_kind==document::FeatureKind::Sketch;
            })&&std::ranges::all_of(input.sketches,[&](const auto& sketch) {
                if(const auto* owner=input.find_sketch_container(sketch.owner_container_id))
                    return owner->feature_kind==document::FeatureKind::Sketch;
                const auto* owner=input.find_cut(sketch.owner_container_id);
                return owner&&owner->definition.feature_kind==document::FeatureKind::Feature&&
                    owner->definition.feature.type==document::FeatureType::Point&&
                    !owner->definition.feature.shows_sketch();
            });
            if(point_history && authored_sketches &&
                    visible_local_origin_ids_.empty() && construction_dimension_object_id_.empty() &&
                    input.effective_history_cursor()==input.complete_history_order().size()) {
                viewer_->setProperty("assemblyReferenceSceneDocument",QString::fromStdString(input.document_id));
                viewer_->setProperty("assemblyReferenceSceneGeneration",QVariant::fromValue<qulonglong>(root->session.data_generation()));
                viewer_->setProperty("assemblyReferenceScenePublication",QVariant::fromValue<qulonglong>(viewer_->base_mesh_revision()));
                static_cast<void>(prepared_assembly_reference_geometry(workspace_,*viewer_,input.document_id,previous));
            }
        }
    };
    const auto publish_mesh=[&](zima::kernel::ViewerMesh mesh,bool fit=true,bool native_root_packet=false) {
        const auto previous=viewer_->property("preparedAssemblyReferences")
            .value<std::shared_ptr<const AssemblyReferenceSnapshot>>();
        viewer_->setProperty("assemblyReferenceSceneDocument",QVariant{});
        viewer_->setProperty("preparedAssemblyReferences",QVariant{});
        if(sketch_inspection_in_overlay_) {
            viewer_->set_transient_dimensions({});sketch_inspection_in_overlay_=false;
        }
        if (construction_preview_in_overlay_) {
            // Any real publication supersedes the retained-base Point preview,
            // including source changes that occur while its dialog is open.
            viewer_->set_transient_context_mesh({});
            viewer_->set_transient_dimensions({});
            construction_preview_in_overlay_=false;
        }
        QElapsedTimer publication_timer;publication_timer.start();
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Workspace scene publication\n");
        // Direct Part display does not pass through component_source(). Apply
        // the same read-only presentation association here so cached native
        // transitions are selectable from their visible material faces.
        if(const auto* displayed=workspace_.open_part(workspace_.displayed_document_id()))
            zima::document::associate_compound_sheet_display_owners(
                displayed->session.document(),mesh);
        if(const auto* displayed=workspace_.open_part(
                workspace_.displayed_document_id()))
            append_sheet_from_body_source_pick_aliases(
                mesh,displayed->session.document());
        if(const auto* displayed=workspace_.open_part(
                workspace_.displayed_document_id()))
            append_surface_shell_source_pick_aliases(
                mesh,displayed->session.document());
        if(properties_dialog_&&active_sketch_id_.empty()) {
            std::set<std::string> editing_profiles;
            if(property_owned_sketch_draft_)editing_profiles.insert(property_owned_sketch_draft_->id);
            if(!sketch_properties_preview_id_.empty())editing_profiles.insert(sketch_properties_preview_id_);
            if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
                const auto& document=part->session.document();
                std::string edited=construction_dimension_object_id_;
                if(part_rollback_&&part_rollback_->part_document_id==document.document_id&&part_rollback_->history_limit<document.history.size())
                    edited=document.history[part_rollback_->history_limit].id;
                for(const auto& sketch:document.sketches)if(sketch.id==edited||sketch.owner_container_id==edited)
                    editing_profiles.insert(sketch.id);
            }
            for(auto& edge:mesh.edges)if(edge.construction&&editing_profiles.contains(edge.reference.owner_id)&&
                edge.reference.instance_path==workspace_.active_occurrence_path()&&
                !edge.reference.semantic_key.starts_with("external_"))edge.color=(edge.dash_dot?zima::interaction::sketch_construction:zima::interaction::auxiliary).name().toStdString();
        }
        if(sketch_external_reference_active_&&!sketch_external_intersection_active_)if(const auto* sketch=active_sketch()) {
            // Display triangles persist identity; analytic support data belongs
            // to the original-reference packet. Join that existing data once
            // per scene, never by reconstructing a surface while picking.
            using FaceKey=std::tuple<std::string,std::string,std::string>;
            std::map<FaceKey,std::shared_ptr<const zima::kernel::SurfaceGeometry>> surfaces;
            for(const auto& face:mesh.original_references.triangle_references)
                if(face.surface)surfaces.try_emplace(FaceKey{face.owner_id,face.semantic_key,face.instance_path},face.surface);
            for(auto& face:mesh.triangle_references)if(!face.surface) {
                auto owner=face.owner_id,key=face.semantic_key;
                while(const auto parent=zima::kernel::boolean_face_parent(key)){owner=parent->first;key=parent->second;}
                if(const auto source=surfaces.find({owner,key,face.instance_path});source!=surfaces.end())face.surface=source->second;
            }
            zima::kernel::ViewerMesh basis;
            zima::kernel::ViewerEdge axes;axes.points={sketch->world_point(0,0),sketch->world_point(1,0),sketch->world_point(0,1)};
            basis.edges.push_back(std::move(axes));basis=place_sketch_mesh(*sketch,std::move(basis));
            auto points=basis.edges.front().points;
            if(workspace_.open_assembly(workspace_.displayed_document_id())) {
                const auto path=workspace_.active_occurrence_path();
                if(!path.empty())for(auto& point:points)point=workspace_.occurrence_point_to_scene(
                    workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(path),point);
            }
            const auto sub=[](auto a,auto b){return zima::kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
            auto curves=zima::sketcher::external_face_curve_edges(mesh.original_references,
                points[0],sub(points[1],points[0]),sub(points[2],points[0]));
            mesh.original_references.edges.insert(mesh.original_references.edges.end(),
                std::make_move_iterator(curves.begin()),std::make_move_iterator(curves.end()));
        }
        if(sketch_external_intersection_active_&&!sketch_intersection_choices_.empty()) {
            auto choices=sketch_intersection_choice_mesh();
            mesh.edges.insert(mesh.edges.end(),std::make_move_iterator(choices.edges.begin()),std::make_move_iterator(choices.edges.end()));
            mesh.points.insert(mesh.points.end(),std::make_move_iterator(choices.points.begin()),std::make_move_iterator(choices.points.end()));
        }
        localize_parameter_value_labels(mesh.dimensions,[this](const char* label){return tr(label);});
        viewer_->set_mesh(std::move(mesh),fit,native_root_packet);
        // This temporary publication supplies the actual placement picks.
        // A separate reference snapshot for future commands would describe
        // the uncommitted frame and expire on the first placement change.
        if(!staging_component||!native_root_packet)
            mark_assembly_reference_scene(previous,native_root_packet);
        if(!properties_dialog_&&active_sketch_id_.empty()&&!assembly_preview&&!assembly_cut_rollback_&&
                !part_rollback_&&!derived_copy_assembly_preview_&&!construction_parameter_preview_&&!primitive_origin_preview_mesh_)
            prepare_active_assembly_references(workspace_,*viewer_);
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Workspace scene publish mesh: %.3f ms\n",publication_timer.nsecsElapsed()/1e6);
    };
    QElapsedTimer timer;timer.start();
    const auto phase=[&](const char* name) {
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Workspace scene %s: %.3f ms\n",name,timer.nsecsElapsed()/1e6);
        timer.restart();
    };
    // Whole-Origin entry still resolves each reference synchronously, but
    // publishes the resulting tree/mesh only after the complete selection.
    if (defer_reference_scene_refresh_) {
        // These command previews previously published their override after the
        // deferred refresh returned. Preserve that command-local behavior.
        if (assembly_preview) publish_mesh(assembly_preview());
        return;
    }
    if (!sweep_profile_sketch_draft_ || active_sketch_id_!=sweep_profile_sketch_draft_->id) {
        section_sketch_undo_.clear();section_sketch_redo_.clear();
    }
    std::map<std::pair<std::string,std::string>,std::string> relation_marks;
    const auto add_marks=[&](const auto& doc){
        const auto targets=document::RelationProgram(doc.relations).target_expressions();
        for(const auto& dimension:doc.dimension_parameters()) {
            const auto name=doc.dimension_identifiers.identifier(dimension.owner_id,dimension.semantic_key);
            if(const auto found=targets.find(name);found!=targets.end())relation_marks[{dimension.owner_id,dimension.semantic_key}]=found->second;
        }
    };
    for(const auto& state:workspace_.documents()) {
        if(const auto* part=std::get_if<workspace::PartState>(&state))add_marks(part->session.document());
        else if(const auto* assembly=std::get_if<workspace::AssemblyState>(&state))add_marks(assembly->session.document());
    }
    viewer_->set_dimension_relations(std::move(relation_marks));
    phase("relation display metadata");
    viewer_->set_original_face_selection(false);
    viewer_->set_document_origin(workspace_.displayed_document_id()+":origin");
    phase("reference selection setup");
    // A standalone Part, including Properties and Sketcher, uses its own
    // calculated input/history boundaries. Inactive
    // Assembly tabs have no scene consumer here; update their source sharing
    // when an explicit command requests dependency context.
    // In-place Part editing still displays an Assembly and takes the full path.
    // This traversal updates Assembly occurrence snapshots only. It does not
    // resolve Part/Skeleton references, which remain owned by the Part's
    // existing calculation and command-reference paths.
    const bool standalone_part = workspace_.active_document_id()==workspace_.displayed_document_id() &&
        workspace_.open_part(workspace_.displayed_document_id()) &&
        !assembly_preview && !assembly_cut_rollback_ && !derived_copy_assembly_preview_;
    // Navigation intentionally retains the published Assembly/Drawing while
    // several related sources are edited. Explicit commands and Regenerate
    // still refresh the source geometry they need.
    // A private draft does not publish any source document. The guard checks
    // every open Part and Assembly, including passive nested sources, against
    // the inputs synchronized when Sketcher took over this Tree.
    const QStringList tree_context{QString::fromStdString(workspace_.displayed_document_id()),
        QString::fromStdString(workspace_.active_document_id()),QString::fromStdString(workspace_.active_occurrence_path())};
    const bool context_changed=tree_context!=tree_->property("renderedModelContext").toStringList();
    auto suspended=tree_->property("ownedProfileTree").value<std::shared_ptr<SuspendedProfileTree>>();
    if(suspended && (context_changed || !property_owned_sketch_draft_ ||
            property_owned_sketch_draft_->id!=suspended->sketch ||
            (!active_sketch_id_.empty() && active_sketch_id_!=suspended->sketch))) {
        tree_->setProperty("ownedProfileTree",{});
        suspended.reset();
    }
    const bool returning=rebuild_tree && suspended && active_sketch_id_.empty();
    const bool resume_tree=returning && primitive_reference_dialog_ && retain_assembly_scene &&
        !assembly_preview && !part_rollback_ && !assembly_cut_rollback_ &&
        primitive_parameter_owner_id_==suspended->container && retain_assembly_scene() && suspended->current();
    if(returning)tree_->setProperty("ownedProfileTree",{});
    const bool private_sketch=suspended && !active_sketch_id_.empty() && !assembly_preview &&
        !assembly_cut_rollback_ && !part_rollback_ && retain_sketch_scene_ && retain_sketch_scene_() && suspended->current();
    // The Section draft and its embedded sketch use section_preview_source_.
    // Republishing Assembly snapshots here invalidates the open edit's generation.
    const bool section_draft=section_dialog_&&section_document_id_==workspace_.active_document_id();
    if(!resume_tree&&!private_sketch&&!section_draft&&!standalone_part&&!cached_document_navigation_&&!workspace_.open_drawing(workspace_.displayed_document_id())) {
        viewer_->setProperty("sourceRefreshCount",viewer_->property("sourceRefreshCount").toULongLong()+1);
        // Loading a component for editing can publish fresh dependency metadata
        // without changing a single occurrence or material packet. Keep only
        // the list of paths in that case. Styles still follow data_generation.
        // refresh_source_geometry never adds or removes workspace documents.
        const auto* displayed=workspace_.open_assembly(workspace_.displayed_document_id());
        const bool current_paths=displayed&&appearance_preview_paths_&&
            appearance_preview_paths_->source==displayed->runtime_identity&&
            appearance_preview_paths_->generation==displayed->session.data_generation();
        const auto geometry=current_paths?displayed->session.source_geometry_generation():0;
        workspace_.refresh_source_geometry();
        if(displayed&&!workspace_.active_occurrence_path().empty()) {
            auto inputs=std::make_shared<SynchronizedAssemblyInputs>();
            inputs->top=workspace_.displayed_document_id();
            inputs->active=workspace_.active_occurrence_path();
            inputs->sources=assembly_scene_sources(workspace_);
            viewer_->setProperty("synchronizedAssemblyInputs",QVariant::fromValue(std::move(inputs)));
        } else viewer_->setProperty("synchronizedAssemblyInputs",{});
        if(current_paths&&geometry==displayed->session.source_geometry_generation())
            appearance_preview_paths_->generation=displayed->session.data_generation();
    }
    phase("source geometry refresh");
    if(measure_action_)measure_action_->setEnabled(workspace_.open_part(workspace_.displayed_document_id())||workspace_.open_assembly(workspace_.displayed_document_id()));
    viewer_->set_dimension_layout_editable((!properties_dialog_||!properties_dialog_->isVisible())&&!sketch_universal_dimension_active_,
        [](const auto& reference){return !zima::document::is_sheet_form_internal_dimension(reference.semantic_key);});
    if (auto* dialog=dynamic_cast<SketchPropertiesDialog*>(properties_dialog_); dialog && dialog->isVisible())
        viewer_->set_dimension_layout_editable(true, [this, dialog](const auto& reference) {
            return reference.instance_path==workspace_.active_occurrence_path() &&
                dialog->pending_dimension_layout(reference).has_value();
        });
    update_assembly_dimension_visibility();
    // The ordinary top-level Assembly display can consume the exact scene
    // already assembled for appearance paths during this same refresh.
    std::optional<zima::kernel::ViewerMesh> appearance_scene;
    const auto* appearance_assembly = workspace_.open_assembly(workspace_.displayed_document_id());
    const auto appearance_generation = appearance_assembly ? appearance_assembly->session.data_generation() : 0;
    const bool reuse_appearance_scene = appearance_assembly &&
        !properties_dialog_ && active_sketch_id_.empty() &&
        !assembly_cut_rollback_ && !part_rollback_ && !derived_copy_assembly_preview_ &&
        !construction_parameter_preview_;
    update_viewer_body_colors(nullptr, {}, reuse_appearance_scene ? &appearance_scene : nullptr);
    update_body_color_actions();
    phase("appearance preparation");
    zima::viewer::MeshView::SplineMarkers markers;
    if(!active_sketch_id_.empty())if(const auto* s=active_sketch())for(const auto& curve:s->bsplines) {
        if(s->bspline_properties_read_only(curve.id)||curve.control_point_ids.empty())continue;
        auto& keys=curve.interpolating?markers.fit_points:markers.polygons.emplace_back("bspline:"+curve.id).points;
        for(const auto& point:curve.control_point_ids)keys.push_back("point:"+point);
        if(!curve.closed)for(const auto* end:{&curve.control_point_ids.front(),&curve.control_point_ids.back()})
            if(sketcher::has_circular_spline_tangent(*s,curve.id,*end))
                markers.tangent_contacts.insert("point:"+*end);
        if(!curve.interpolating&&curve.closed)keys.push_back(keys.front());
    }
    viewer_->set_active_sketch_owner(active_sketch_id_,sketch_external_reference_active_||
        pending_construction_reference_index_.has_value()||pending_primitive_reference_index_.has_value(),
        std::move(markers));
    viewer_->set_geometry_editing_presentation(properties_dialog_!=nullptr||!active_sketch_id_.empty(),
        construction_parameter_preview_ && construction_parameter_preview_->kind == document::ConstructionKind::Curve3D
            ? construction_parameter_preview_->id : std::string{}, workspace_.active_occurrence_path());
    QScopedValueRollback refreshing_guard(refreshing_scene_, true);
    set_selected_component_origin({});
    update_document_area_visibility();
    const bool park_tree=rebuild_tree && !suspended && !context_changed &&
        appearance_assembly && appearance_assembly->session.document().measurements.empty() &&
        pending_profile_feature_ && property_owned_sketch_draft_ && !active_sketch_id_.empty() &&
        property_owned_sketch_draft_->id==active_sketch_id_ && retain_sketch_scene_ &&
        !part_rollback_ && !assembly_preview && !assembly_cut_rollback_ &&
        workspace_.open_part(workspace_.active_document_id()) && !workspace_.active_occurrence_path().empty() &&
        model_tree_sections(tree_) &&
        retain_sketch_scene_();
    if(park_tree) {
        auto saved=std::make_shared<SuspendedProfileTree>();
        saved->sketch=active_sketch_id_;
        saved->container=pending_profile_feature_->id;
        saved->current=[this,view=QPointer(viewer_),input=retain_active_assembly_input(workspace_,*viewer_),
                sources=assembly_scene_sources(workspace_),mode=active_application_,origins=visible_local_origin_ids_,
                shown=shown_occurrence_origin_paths_,visible=visible_occurrence_origin_paths_] {
            return view && view==viewer_ && input && input() && mode==active_application_ &&
                origins==visible_local_origin_ids_ && shown==shown_occurrence_origin_paths_ &&
                visible==visible_occurrence_origin_paths_ && sources==assembly_scene_sources(workspace_);
        };
        // update_section_ui owns the root Sections group and reconstructs
        // it from the document and its independent expansion state.
        delete model_tree_sections(tree_);
        for(QTreeWidgetItemIterator it(tree_);*it;++it)
            if((*it)->isExpanded())saved->expanded.push_back(*it);
        while(tree_->topLevelItemCount())saved->roots.emplace_back(tree_->takeTopLevelItem(0));
        tree_->setProperty("ownedProfileTree",QVariant::fromValue(saved));
        phase("suspended profile Tree");
    }
    auto expansion=rebuild_tree&&!context_changed&&!park_tree&&!resume_tree?capture_tree_expansion(tree_):TreeExpansionState{};
    phase("Tree expansion capture");
    const auto restore_expansion=qScopeGuard([this,rebuild_tree,context_changed,expansion=std::move(expansion)]{
        if(!rebuild_tree)return;
        if(!expansion.empty())restore_tree_expansion(tree_,expansion);
        if(context_changed&&!workspace_.active_occurrence_path().empty()) {
            const auto path=QString::fromStdString(workspace_.active_occurrence_path());
            for(QTreeWidgetItemIterator it(tree_);*it;++it) {
                auto* item=*it;
                if(item->data(0,Qt::UserRole+1).toString()!=path ||
                   !item->data(0,Qt::UserRole+3).toString().endsWith("-occurrence"))continue;
                for(auto* row=item;row;row=row->parent())row->setExpanded(true);
                for(int i=0;i<item->childCount();++i) {
                    auto* child=item->child(i);const auto kind=child->data(0,Qt::UserRole+3).toString();
                    if(kind=="part-body"||kind=="assembly-model-group")child->setExpanded(true);
                }
                tree_->scrollToItem(item,QAbstractItemView::EnsureVisible);
                break;
            }
        }
    });
    if (rebuild_tree) {
        tree_->setProperty("renderedModelContext",tree_context);
        tree_->setRootIndex(QModelIndex{});
        tree_->clear();
        tree_->headerItem()->setIcon(0,{});
    }
    phase("previous Tree retirement");
    update_document_kind_button();
    viewer_->set_transient_point_transform({});
    if (const auto* sketch = active_sketch()) {
        if (const auto* body = sketch_body(*sketch)) {
            const auto frame = container_dimension_frame(body->scope.placement);
            viewer_->set_transient_point_transform([frame](const auto& point) {
                return frame.point(point);
            });
        }
    }
    if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
        if (const auto* body = part->session.document().body_history.find(sketch_properties_body_id_)) {
            const auto frame = container_dimension_frame(body->scope.placement);
            viewer_->set_transient_point_transform([frame](const auto& point) { return frame.point(point); });
        }
    }
    int decimal_places = 3;
    setProperty("zimaDocumentUnits",QVariant{});
    if (const auto* active_part =
            workspace_.open_part(workspace_.active_document_id())) {
        decimal_places = document_decimal_places(
            active_part->session.document());
        set_document_numeric_context(*this,active_part->session.document());
    } else if (const auto* active_assembly =
            workspace_.open_assembly(workspace_.active_document_id())) {
        decimal_places = document_decimal_places(
            active_assembly->session.document());
        set_document_numeric_context(*this,active_assembly->session.document());
    }
    setProperty("zimaDocumentDecimalPlaces",decimal_places);
    update_viewer_numeric_context(*viewer_,*this);
    const auto publish_parameter_inspection=[this](const std::string& path) {
        if(!properties_dialog_&&active_sketch_id_.empty())if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
            std::vector<viewer::ThreadPickBand> bands;
            for(const auto& feature:part->session.document().history) {
                if(feature.feature_kind!=document::FeatureKind::ShaftThread||feature.suppressed||feature.shaft_thread.modeled)continue;
                try {
                    const auto request=kernel::resolve_shaft_thread(document::PartDocument::shaft_thread_request(feature));
                    const auto& support=*request.shaft_face;
                    const auto a=request.axis_direction,p=request.origin;
                    const double length=request.start_offset+request.length;
                    const auto end=request.end_plane_origin.value_or(kernel::Vec3{p.x+a.x*length,p.y+a.y*length,p.z+a.z*length});
                    auto n=request.end_plane_origin?request.end_plane_normal:a;
                    if(n.x*a.x+n.y*a.y+n.z*a.z<0.)n={-n.x,-n.y,-n.z};
                    viewer::ThreadPickBand band{feature.id,path,support.owner_id,support.semantic_key,p,a,end,n,
                        support.surface->radius,request.start_offset};
                    if(!path.empty()) {
                        const auto occurrence=assembly::InstancePath::decode(path);
                        const auto& top=workspace_.displayed_document_id();
                        band.origin=workspace_.occurrence_point_to_scene(top,occurrence,p);
                        band.end=workspace_.occurrence_point_to_scene(top,occurrence,end);
                        band.axis=workspace_.occurrence_direction_to_scene(top,occurrence,a);
                        band.normal=workspace_.occurrence_direction_to_scene(top,occurrence,n);
                    }
                    bands.push_back(std::move(band));
                } catch(const std::exception&) { /* Unresolved threads have no selection band. */ }
            }
            viewer_->set_thread_pick_bands(std::move(bands));
        }
        viewer_->set_container_inspection(properties_dialog_==nullptr
            ?construction_dimension_object_id_:std::string{},path);
        refresh_edge_treatment_inspection_nodes();
    };
    const auto hidden_surface_packet_owners = [this](const zima::document::PartDocument& document) {
        const auto limit=part_rollback_&&part_rollback_->part_document_id==document.document_id
            ? part_rollback_->history_limit : document.history.size();
        auto hidden=hidden_surface_wires(document,limit);
        if(!active_sketch_id_.empty())hidden.erase(active_sketch_id_);
        if(properties_dialog_) {
            if(const auto owner=surface_wire_owner(document,construction_dimension_object_id_))hidden.erase(*owner);
            if(auto* trim=dynamic_cast<SurfaceTrimDialog*>(properties_dialog_))
                for(const auto& tool:trim->pending.surface_trim.tools)if(!tool.face)
                    if(const auto owner=surface_wire_owner(document,tool.reference.owner_id))hidden.erase(*owner);
        }
        return surface_wire_packet_owners(document,hidden);
    };
    const auto append_boundary_input_sketches = [this](zima::kernel::ViewerMesh& mesh,
            const zima::document::PartDocument& document) {
        if (!part_rollback_ || part_rollback_->part_document_id != document.document_id ||
            !properties_dialog_ || properties_dialog_->objectName() != "boundarySurfaceDialog") return;
        for (const auto& sketch : document.sketches) {
            if (!sketch_visible_outside_sketcher(document, sketch)) continue;
            const auto owner = std::ranges::find(document.history, sketch.owner_container_id,
                &zima::document::HistoryContainer::id);
            if (owner == document.history.end() ||
                static_cast<std::size_t>(owner - document.history.begin()) >= part_rollback_->history_limit) continue;
            auto profile = sketch_viewer_mesh(sketch);
            remove_sketch_computation_points(profile);
            sketch.filter_hidden_3d_geometry(profile);
            keep_only_inactive_sketch_profile(profile, sketch.owner_container_id);
            append_mesh(mesh, std::move(profile));
        }
    };
    const auto append_curve_radii = [](zima::kernel::ViewerMesh& mesh,
            const zima::document::ConstructionObject* object) {
        if (!object || object->kind != zima::document::ConstructionKind::Curve3D) return;
        const auto radii = zima::document::curve3d_radius_dimensions(*object);
        mesh.dimensions.insert(mesh.dimensions.end(), radii.begin(), radii.end());
    };
    const auto construction_mesh = [this, &append_curve_radii, &hidden_surface_packet_owners](const auto& document, double scene_size,
            const auto& reference_source,bool include_pending_dimensions=false) {
        const auto reference_geometry=[&]() -> const zima::kernel::ViewerReferenceGeometry& {
            if constexpr(requires {reference_source();})return reference_source();
            else return reference_source;
        };
        const auto hidden_wires=[&] {
            if constexpr(requires {document.surface_wire_visibility;})return hidden_surface_packet_owners(document);
            else return std::set<std::string>{};
        }();
        auto mesh = [&] {
            const bool sweep_preview = construction_preview_mesh_ &&
                construction_reference_dialog_ &&
                (construction_reference_dialog_->is_sweep() ||
                 construction_reference_dialog_->property("sweepPathPoint").toBool());
            if (construction_preview_mesh_ && !sweep_preview) return *construction_preview_mesh_;
            if constexpr(requires { document.history; }) {
                std::set<std::string> hidden;
                std::set<std::string> visible;
                for(std::size_t i=0;i<std::min(document.effective_history_cursor(),document.history_order.size());++i)
                    visible.insert(document.history_order[i].id);
                for(std::size_t i=0;i<document.history.size();++i) {
                    const auto& feature=document.history[i];
                    if(feature.id==primitive_parameter_owner_id_ ||
                       (!document.history_order.empty()&&!visible.contains(feature.id)) ||
                       (part_rollback_&&part_rollback_->part_document_id==document.document_id&&i>=part_rollback_->history_limit))
                        hidden.insert(feature.id);
                }
                auto context = document.construction_viewer_mesh({},scene_size,false,hidden);
                // The Sweep draft adds a path and profiles. Its existing
                // visible construction geometry remains available as context.
                if (sweep_preview) {
                    const auto path = construction_reference_dialog_->is_sweep()
                        ? construction_reference_dialog_->construction_id()
                        : construction_reference_dialog_->property("sweepPathOwner").toString().toStdString();
                    std::erase_if(context.edges, [&](const auto& edge) { return edge.display_owner_id == path; });
                    std::erase_if(context.points, [&](const auto& point) { return point.display_owner_id == path; });
                    append_mesh(context, *construction_preview_mesh_);
                }
                return context;
            } else return document.construction_viewer_mesh({},scene_size);
        }();
        if (!active_sketch_id_.empty()) {
            // The active Sketch supplies its complete editable geometry below.
            std::erase_if(mesh.edges, [&](const auto& edge) { return edge.reference.owner_id == active_sketch_id_; });
            std::erase_if(mesh.points, [&](const auto& point) { return point.reference.owner_id == active_sketch_id_; });
        }
        if constexpr (requires { document.history; }) {
            append_reference_geometry(mesh.original_references,
                document.sketch_placement_reference_geometry(primitive_parameter_owner_id_));
            if (body_dialog_preview_ && primitive_reference_dialog_) {
                if (const auto* body = body_dialog_preview_->body_history.find(body_dialog_step_id_)) {
                    append_nonzero_parameter_dimensions(mesh.dimensions,
                        zima::document::container_placement_dimensions(body->scope.id,
                            body->scope.placement, primitive_reference_geometry_));
                }
            }
            if (!body_dialog_preview_) {
                if (const auto* body=document.body_history.find(construction_dimension_object_id_))
                    append_nonzero_parameter_dimensions(mesh.dimensions,
                        zima::document::container_placement_dimensions(body->scope.id,
                            body->scope.placement, reference_geometry()));
            }
            std::unordered_set<std::string> visible_ids;
            for (std::size_t i = 0; i < std::min(document.effective_history_cursor(), document.history_order.size()); ++i)
                visible_ids.insert(document.history_order[i].id);
            for (std::size_t i = 0; i < document.history.size(); ++i) {
                if (part_rollback_ && part_rollback_->part_document_id == document.document_id &&
                    i >= part_rollback_->history_limit) break;
                const auto& feature = document.history[i];
                if(feature.feature_kind==zima::document::FeatureKind::SurfaceIntersection||
                        (feature.feature_kind==zima::document::FeatureKind::Feature&&
                         ((feature.feature.type==zima::document::FeatureType::Projection&&feature.feature.projection.output==zima::document::ProjectionOutput::Curves)||
                          (feature.feature.type==zima::document::FeatureType::Wrapping&&feature.feature.wrapping.output==zima::document::WrappingOutput::Curves)))) {
                    if(feature.suppressed||(!document.history_order.empty()&&!visible_ids.contains(feature.id)))continue;
                    // The derived curves are native calculated reference data.
                    // Later body operations do not consume their display wires.
                    for(const auto& edge:reference_geometry().edges)if(edge.reference.owner_id==feature.id&&
                        std::ranges::none_of(mesh.edges,[&](const auto& shown){return shown.reference==edge.reference;})) {
                        auto shown=edge;shown.display_owner_id=feature.id;
                        if(feature.feature.type==zima::document::FeatureType::Wrapping)shown.overlay=true;
                        mesh.edges.push_back(std::move(shown));
                    }
                    for(const auto& point:reference_geometry().points)if(point.reference.owner_id==feature.id&&
                        std::ranges::none_of(mesh.points,[&](const auto& shown){return shown.reference==point.reference;})) {
                        auto shown=point;shown.display_owner_id=feature.id;
                        if(feature.feature.type==zima::document::FeatureType::Projection)shown.always_visible=true;
                        if(feature.feature.type==zima::document::FeatureType::Wrapping)shown.always_visible=false;
                        mesh.points.push_back(std::move(shown));
                    }
                    continue;
                }
                if(feature.feature_kind==zima::document::FeatureKind::GeneralSurface) {
                    if(feature.suppressed||feature.id==primitive_parameter_owner_id_||(!document.history_order.empty()&&!visible_ids.contains(feature.id)))continue;
                    if(std::ranges::all_of(feature.general_surface.boundaries,[&](const auto& boundary){
                        return hidden_wires.contains(surface_boundary_wire_owner(boundary));
                    }))continue;
                    auto displayed_feature=feature;
                    std::erase_if(displayed_feature.general_surface.boundaries,[&](const auto& boundary){
                        return hidden_wires.contains(surface_boundary_wire_owner(boundary));
                    });
                    if(displayed_feature.general_surface.boundaries.empty())continue;
                    auto definitions=zima::document::general_surface_definition_mesh(displayed_feature);
                    remove_sketch_computation_points(definitions);
                    if(construction_dimension_object_id_!=feature.id)definitions.dimensions.clear();
                    std::erase_if(definitions.edges,[&](const auto& edge){return edge.reference.owner_id==active_sketch_id_;});
                    std::erase_if(definitions.points,[&](const auto& point){return point.reference.owner_id==active_sketch_id_;});
                    if(const auto* body=document.body_owner_for_object(feature.id))definitions=document.place_body_mesh(std::move(definitions),body->scope.id);
                    for(auto& edge:definitions.edges)edge.display_owner_id=feature.id;
                    append_mesh(mesh,std::move(definitions));continue;
                }
                if (feature.feature_kind != zima::document::FeatureKind::Sweep3D ||
                    feature.suppressed || (!document.history_order.empty() && !visible_ids.contains(feature.id))) continue;
                // The live path already supplies pending geometry and annotations.
                if (construction_parameter_preview_ &&
                    construction_parameter_preview_->id == feature.sweep3d.path.id) continue;
                const bool has_solid_centerline = std::ranges::any_of(reference_geometry().edges,
                    [&](const auto& edge) {
                        return edge.reference.owner_id == feature.id &&
                            edge.reference.semantic_key.starts_with("centerline:from:");
                    });
                for (const auto& edge : mesh.original_references.edges) {
                    // A calculated solid displays its persisted axis. The editable
                    // source curve remains available in the feature preview.
                    if (has_solid_centerline || edge.reference.owner_id!=feature.sweep3d.path.entity_id ||
                        !zima::viewer::is_curve3d_edge(edge.reference.semantic_key)) continue;
                    auto shown=edge;shown.display_owner_id=feature.id;
                    mesh.edges.push_back(std::move(shown));
                }
                if (construction_dimension_object_id_ == feature.id) {
                    zima::kernel::ViewerMesh annotations;
                    annotations.dimensions=zima::document::curve3d_radius_dimensions(zima::document::sweep3d_display_path(feature));
                    if(const auto* body=document.body_owner_for_object(feature.id))
                        annotations=document.place_body_mesh(std::move(annotations),body->scope.id);
                    append_mesh(mesh,std::move(annotations));
                }
            }
        }
        const auto* stored_object = document.find_construction(
            construction_dimension_object_id_);
        const bool construction_properties_preview =
            construction_parameter_preview_ &&
                construction_parameter_preview_->id ==
                    construction_dimension_object_id_;
        const auto* object = construction_properties_preview
            ? &*construction_parameter_preview_ : stored_object;
        if (!construction_preview_mesh_) append_curve_radii(mesh, object);
        if(object&&object->kind==document::ConstructionKind::Curve3D&&
                !object->curve_points.empty()&&!properties_dialog_&&active_sketch_id_.empty()) {
            document::PartDocument carrier;
            carrier.constructions.push_back(*object);
            auto geometry=reference_geometry();
            if constexpr(requires {document.body_history;})
                geometry=document.construction_reference_geometry_for(object->curve_points.front().id,std::move(geometry));
            else geometry=carrier.construction_reference_geometry_for(object->curve_points.front().id,std::move(geometry));
            auto annotations=curve_point_annotations(*object,geometry);
            if constexpr(requires {document.body_history;})
                if(const auto* body=document.body_owner_for_object(object->id))
                    annotations=document.place_body_mesh(std::move(annotations),body->scope.id);
            append_mesh(mesh,std::move(annotations));
        }
        const auto append_dimension = [&](const std::string& owner,
                const char* key, const char* label,
                zima::kernel::Vec3 witness_first,
                zima::kernel::Vec3 witness_second,
                zima::kernel::Vec3 offset, double value) {
            if (std::abs(value) <= visible_parameter_dimension_epsilon) return;
            // Keep every non-degenerate linear dimension in one modeling
            // plane.  The measured segment supplies the first in-plane
            // direction; project the preferred offset perpendicular to it so
            // both witness lines are true perpendiculars.  This also gives a
            // stable plane for an arbitrary point-to-point measurement.
            const zima::kernel::Vec3 measured{
                witness_second.x - witness_first.x,
                witness_second.y - witness_first.y,
                witness_second.z - witness_first.z};
            const auto dot = [](const zima::kernel::Vec3& left,
                                 const zima::kernel::Vec3& right) {
                return left.x * right.x + left.y * right.y +
                    left.z * right.z;
            };
            const double measured_squared = dot(measured, measured);
            const double requested_offset_length = std::sqrt(dot(offset, offset));
            if (measured_squared > 1.0e-18 &&
                requested_offset_length > 1.0e-9) {
                const double parallel = dot(offset, measured) / measured_squared;
                offset = {offset.x - measured.x * parallel,
                    offset.y - measured.y * parallel,
                    offset.z - measured.z * parallel};
                double perpendicular_length = std::sqrt(dot(offset, offset));
                if (perpendicular_length <= 1.0e-9) {
                    const std::array basis{
                        zima::kernel::Vec3{1.0, 0.0, 0.0},
                        zima::kernel::Vec3{0.0, 1.0, 0.0},
                        zima::kernel::Vec3{0.0, 0.0, 1.0}};
                    const auto fallback = *std::min_element(
                        basis.begin(), basis.end(), [&](const auto& left,
                            const auto& right) {
                            return std::abs(dot(left, measured)) <
                                std::abs(dot(right, measured));
                        });
                    const double fallback_parallel =
                        dot(fallback, measured) / measured_squared;
                    offset = {fallback.x - measured.x * fallback_parallel,
                        fallback.y - measured.y * fallback_parallel,
                        fallback.z - measured.z * fallback_parallel};
                    perpendicular_length = std::sqrt(dot(offset, offset));
                }
                const double scale = requested_offset_length /
                    perpendicular_length;
                offset = {offset.x * scale, offset.y * scale, offset.z * scale};
            }
            mesh.dimensions.push_back({witness_first, witness_second,
                {witness_first.x + offset.x, witness_first.y + offset.y,
                    witness_first.z + offset.z},
                {witness_second.x + offset.x, witness_second.y + offset.y,
                    witness_second.z + offset.z}, value,
                {owner, std::string("parameter:") + key, {}}, {}});
            if (measured_squared > 1.0e-18) {
                const zima::kernel::Vec3 normal{
                    measured.y * offset.z - measured.z * offset.y,
                    measured.z * offset.x - measured.x * offset.z,
                    measured.x * offset.y - measured.y * offset.x};
                const double normal_length = std::sqrt(dot(normal, normal));
                if (normal_length > 1.0e-9) {
                    mesh.dimensions.back().plane_normal = {
                        normal.x / normal_length,
                        normal.y / normal_length,
                        normal.z / normal_length};
                }
            }
            static_cast<void>(label);
        };
        if (object != nullptr) {
            zima::document::Placement placement;
            placement.x = object->origin.x;
            placement.y = object->origin.y;
            placement.z = object->origin.z;
            placement.rotation_x = object->rotation.x;
            placement.rotation_y = object->rotation.y;
            placement.rotation_z = object->rotation.z;
            placement.absolute_rotation_x = object->absolute_rotation.x;
            placement.absolute_rotation_y = object->absolute_rotation.y;
            placement.absolute_rotation_z = object->absolute_rotation.z;
            placement.rotation_offset_x = object->rotation_offset_x;
            placement.rotation_offset_y = object->rotation_offset_y;
            placement.rotation_offset_z = object->rotation_offset_z;
            placement.orientation_back = object->orientation_back;
            placement.orientation_quarter_turns =
                object->orientation_quarter_turns;
            placement.references = object->references;
            auto dimensions =
                zima::document::container_placement_dimensions(
                    object->id, placement, construction_properties_preview
                        ? construction_reference_geometry_ : reference_geometry());
            if(construction_properties_preview&&general_surface_curve_annotation_placement_) {
                zima::kernel::ViewerMesh annotations;annotations.dimensions=std::move(dimensions);
                annotations=zima::document::general_surface_place_definition_mesh(*general_surface_curve_annotation_placement_,std::move(annotations));
                if constexpr(requires{document.body_history;})
                    if(const auto* body=document.body_owner_for_object(primitive_parameter_owner_id_))annotations=document.place_body_mesh(std::move(annotations),body->scope.id);
                dimensions=std::move(annotations.dimensions);
            }
            append_nonzero_parameter_dimensions(
                mesh.dimensions, std::move(dimensions));
            if (object->kind == zima::document::ConstructionKind::Axis) {
                const auto [first, last] = object->axis_limits();
                const auto start = object->axis_point(first);
                const auto end = object->axis_point(last);
                const bool two_sides = object->axis_extent_mode == zima::document::AxisExtentMode::TwoSides;
                if (!object->axis_ends[0].up_to) append_dimension(object->id, "length", "L = ",
                    two_sides ? object->origin : start, end, {5, 5, 0}, object->display_size);
                if (two_sides && !object->axis_ends[1].up_to) append_dimension(object->id, "reverse_length", "L2 = ",
                    start, object->origin, {5, 5, 0}, object->axis_reverse_length);
            } else if (object->kind ==
                       zima::document::ConstructionKind::Plane) {
                if (std::abs(object->offset) > 1.0e-12) {
                    append_dimension(object->id, "offset", "Odsazení = ",
                        object->origin, object->entity_origin, {5, 5, 0},
                        object->offset);
                }
            }
        }
        if constexpr (requires { document.history; }) {
            const auto stored_container = std::find_if(document.history.begin(),
                document.history.end(), [&](const auto& value) {
                    return value.id == construction_dimension_object_id_;
                });
            const zima::document::HistoryContainer* container =
                parameter_dimension_preview_ &&
                    parameter_dimension_preview_->id ==
                        construction_dimension_object_id_
                ? (primitive_origin_preview_in_overlay_&&!include_pending_dimensions
                    ? nullptr : &*parameter_dimension_preview_)
                : stored_container != document.history.end()
                    ? &*stored_container : nullptr;
            if (container != nullptr) {
                if(!container->sheet_profile_binding.parent_id.empty()&&!primitive_origin_preview_mesh_) {
                    const auto* parent=document.find_container(container->sheet_profile_binding.parent_id);
                    const auto route=parent?std::ranges::find(document.sketches,parent->sheet_profile.sketch_id,
                        &zima::sketcher::Sketch::id):document.sketches.end();
                    if(parent&&route!=document.sketches.end()) {
                        auto extent=*container;extent.feature_kind=zima::document::FeatureKind::Feature;
                        extent.feature=container->sheet_profile_binding.width.value_or(parent->sheet_profile.width);
                        auto display=feature_view_cues(extent,*route).dimensions;
                        if(const auto* body=document.body_owner_for_object(container->id))
                            display=document.place_body_mesh(std::move(display),body->scope.id);
                        mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                    }
                }
                if(container->feature_kind==zima::document::FeatureKind::SheetForm&&active_sketch_id_.empty()&&!properties_dialog_) {
                    zima::kernel::ViewerMesh internal;internal.dimensions=zima::document::sheet_form_internal_dimensions(*container);
                    if(const auto* body=document.body_owner_for_object(container->id))internal=document.place_body_mesh(std::move(internal),body->scope.id);
                    mesh.dimensions.insert(mesh.dimensions.end(),internal.dimensions.begin(),internal.dimensions.end());
                }
                if(active_sketch_id_.empty()&&container->feature_kind!=zima::document::FeatureKind::Loft)zima::document::visit_feature_sketches(*container,[&](const auto& data,std::size_t stage){
                    if(container->feature_kind==zima::document::FeatureKind::Bend&&
                       stage==0&&(container->bend.angle_degrees==0||
                           document.sheet_from_body_child_bound(
                               container->id)))return;
                    const auto sketch=zima::sketcher::Sketch::from_serialized(data);
                    // Properties already publishes these annotations in the
                    // pending Sketch frame. Do not overlay the saved frame.
                    if(primitive_origin_preview_mesh_ && std::ranges::any_of(
                        primitive_origin_preview_mesh_->dimensions,[&](const auto& dimension) {
                            return dimension.reference.owner_id==sketch.id;
                        }))return;
                    auto display=container->feature_kind==zima::document::FeatureKind::Loft
                        ?zima::document::general_surface_display_sketch(*container,container->loft.sketches.at(stage)).viewer_mesh()
                        :container->feature_kind==zima::document::FeatureKind::Bend
                            ?zima::document::bend_offset_dimension_display(sketch).viewer_mesh():sketch.viewer_mesh();
                    if(container->feature_kind==zima::document::FeatureKind::Bend&&stage==1&&!properties_dialog_)
                        for(std::size_t side=0;side<2;++side) {
                            const auto* point=sketch.find_point(sketch.id+(side?":endpoint:last":":endpoint:first"));
                            if(!point)continue;
                            const auto anchor=sketch.world_point(point->x,point->y);
                            zima::kernel::ViewerDimension corner;
                            corner.witness_first=corner.witness_second=corner.line_first=corner.line_second=anchor;
                            corner.value=container->bend.corner[side];
                            corner.reference={container->id,side?"parameter:corner_last":"parameter:corner_first",{}};
                            corner.label_prefix="CC = ";corner.unit_suffix="";corner.label_only=true;
                            corner.display_text_override="CC = "+QLocale().toString(corner.value,'g',6).toStdString();
                            corner.label_position=sketch.world_point(point->x,point->y+(side?12.:-12.));
                            corner.plane_normal=sketch.resolved_normal;
                            display.dimensions.push_back(std::move(corner));
                        }
                    const auto* body=document.body_owner_for_object(container->id);
                    const auto body_id=body?body->scope.id:document.body_history.active_body_id();
                    if(!body_id.empty())display=document.place_body_mesh(std::move(display),body_id);
                    mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                });
                if(active_sketch_id_.empty()&&container->feature_kind==
                        zima::document::FeatureKind::SheetProfile) {
                    const auto route=std::ranges::find(document.sketches,
                        container->sheet_profile.sketch_id,
                        &zima::sketcher::Sketch::id);
                    if(route!=document.sketches.end()) {
                        auto display=route->viewer_mesh();
                        const auto* body=document.body_owner_for_object(
                            container->id);
                        if(body)display=document.place_body_mesh(
                            std::move(display),body->scope.id);
                        std::erase_if(display.edges,[](const auto& edge){return !native_sketch_profile_edge(edge);});
                        for(auto& edge:display.edges) {edge.overlay=true;edge.display_owner_id=container->id;}
                        mesh.edges.insert(mesh.edges.end(),display.edges.begin(),display.edges.end());
                        mesh.dimensions.insert(mesh.dimensions.end(),
                            display.dimensions.begin(),
                            display.dimensions.end());
                    }
                }
                const auto placement_reference_geometry = [&] {
                    if(parameter_dimension_preview_ &&
                            parameter_dimension_preview_->id == container->id)
                        return primitive_reference_geometry_;
                    auto references=reference_geometry();
                    // Closed Properties must measure against the same authored
                    // local Origins as its preview, even when those datums are
                    // hidden. Only supplement this annotation input; do not
                    // resolve placement or publish new picking geometry here.
                    if(std::ranges::any_of(container->placement.references,
                            [](const auto& ref){return ref.semantic_key.starts_with("origin:");})) {
                        const auto origins=document.history_origin_reference_geometry_before(container->id);
                        append_reference_geometry(references,
                            document::PlacementReferenceGeometryIndex(origins,
                                container->placement.references).select(container->placement.references));
                    }
                    return document.construction_reference_geometry_for(
                        container->id,std::move(references));
                }();
                if(active_sketch_id_.empty()&&container->feature_kind==zima::document::FeatureKind::Loft&&!primitive_origin_preview_mesh_) {
                    auto annotations=zima::document::loft_definition_mesh(document,*container,placement_reference_geometry);
                    if(const auto* body=document.body_owner_for_object(container->id))annotations=document.place_body_mesh(std::move(annotations),body->scope.id);
                    mesh.dimensions.insert(mesh.dimensions.end(),annotations.dimensions.begin(),annotations.dimensions.end());
                }
                // A generated Profile Flat/Bend owns a numeric Placement only
                // as the internal 2D-route-to-3D frame.  Its translation and
                // Euler angles are derived, not authored parameters.  Showing
                // them on inspection makes the child look independently
                // editable and obscures the real Profile dimensions.
                const bool invalid_point_preview = parameter_dimension_preview_ &&
                    parameter_dimension_preview_->id == container->id &&
                    container->feature_kind == document::FeatureKind::Feature &&
                    container->feature.type == document::FeatureType::Point &&
                    !container->placement.reference_valid;
                auto placement_dimensions =
                    (invalid_point_preview || container->feature_kind==
                            zima::document::FeatureKind::SheetProfile||
                     !container->sheet_profile_binding.parent_id.empty()||
                     document.sheet_from_body_child_bound(container->id))
                        ? std::vector<zima::kernel::ViewerDimension>{}
                    : container->feature_kind==zima::document::FeatureKind::SheetForm
                        ? zima::document::sheet_form_placement_dimensions(
                            *container,placement_reference_geometry)
                        : zima::document::container_placement_dimensions(
                            container->id, container->placement,
                            placement_reference_geometry);
                {
                    const auto* body = document.body_owner_for_object(container->id);
                    if (!body && parameter_dimension_preview_)
                        body = document.body_history.find(sketch_properties_body_id_.empty()
                            ? document.body_history.active_body_id() : sketch_properties_body_id_);
                    if (body) {
                        zima::kernel::ViewerMesh display;
                        display.dimensions = std::move(placement_dimensions);
                        placement_dimensions = document.place_body_mesh(
                            std::move(display), body->scope.id).dimensions;
                    }
                }
                append_nonzero_parameter_dimensions(
                    mesh.dimensions, std::move(placement_dimensions));
                const auto origin = zima::kernel::Vec3{
                    container->placement.x, container->placement.y,
                    container->placement.z};
                // Feature dimensions are authored only in local coordinates;
                // this shared frame is their sole conversion into View space.
                const auto dimension_frame =
                    container_dimension_frame(container->placement);
                const auto local = [&](double x, double y, double z) {
                    return dimension_frame.point({x, y, z});
                };
                const auto local_vector = [&](zima::kernel::Vec3 value) {
                    return dimension_frame.vector(value);
                };
                const auto linear = [&](const char* key, const char* label,
                        zima::kernel::Vec3 first, zima::kernel::Vec3 second,
                        zima::kernel::Vec3 offset, double value) {
                    append_dimension(container->id, key, label, first, second,
                        local_vector(offset), value);
                };
                const auto radius = [&](const char* key,
                        zima::kernel::Vec3 center, zima::kernel::Vec3 rim,
                        zima::kernel::Vec3 offset, double value) {
                    if (std::abs(value) <=
                            visible_parameter_dimension_epsilon) return;
                    append_dimension(container->id, key, "", center, rim,
                        local_vector(offset), value);
                    mesh.dimensions.back().kind =
                        zima::kernel::ViewerDimensionKind::Radius;
                };
                using zima::document::FeatureKind;
                if (zima::document::has_primitive_parameter_dimensions(container->feature_kind)) {
                    auto display=zima::document::primitive_parameter_dimensions(*container);
                    if (!parameter_dimension_preview_||container->feature_kind==FeatureKind::Loft||container->feature_kind==FeatureKind::MechGear||container->feature_kind==FeatureKind::MechVPulley) {
                        const auto* body=document.body_owner_for_object(container->id);
                        if(!body&&(container->feature_kind==FeatureKind::Loft||container->feature_kind==FeatureKind::MechGear||container->feature_kind==FeatureKind::MechVPulley))
                            body=document.body_history.find(document.body_history.active_body_id());
                        if(body)display=document.place_body_mesh(std::move(display),body->scope.id);
                    }
                    mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                    if (properties_dialog_==nullptr && opening_component_edit_.first==container->id &&
                        !opening_component_edit_.second.empty()) {
                        const auto& component=opening_component_edit_.second;
                        std::erase_if(mesh.dimensions,[&](const auto& dimension) {
                            if (dimension.reference.owner_id!=container->id) return false;
                            const auto& key=dimension.reference.semantic_key;
                            if (component=="bore") return key!="parameter:bore_length" &&
                                key!="parameter:bore_diameter" && key!="measurement:bore_diameter";
                            if (component=="thread") return key!="parameter:thread_length" &&
                                key!="parameter:thread_designation";
                            if (component=="chamfer") return !key.starts_with("parameter:chamfer_");
                            if (component=="tip") return key!="parameter:drill_point_angle";
                            return false;
                        });
                    }
                } else if (container->feature_kind == FeatureKind::HelicalSweep) {
                    try {
                        auto framed=*container;
                        document::PartDocument::reframe_helical_sketches(framed,0);
                        const auto path=document::helical_geometry::path(framed,false);
                        const auto end=kernel::dimension_add(path.origin,kernel::dimension_scale(path.axis,path.pitch));
                        const auto offset=kernel::dimension_scale(path.radial,path.radius+8.);
                        kernel::ViewerMesh display;
                        display.dimensions.push_back({path.origin,end,kernel::dimension_add(path.origin,offset),
                            kernel::dimension_add(end,offset),path.pitch,{container->id,"parameter:pitch",{}}});
                        display.dimensions.back().plane_normal=kernel::dimension_cross(path.axis,path.radial);
                        display.dimensions.back().label_only=true;
                        // A value label has no measured witness direction. Reuse the scalar
                        // annotation contract so the default envelope layout keeps its anchor.
                        display.dimensions.back().witness_first=display.dimensions.back().witness_second=
                            display.dimensions.back().line_first=display.dimensions.back().line_second=path.origin;
                        display.dimensions.back().label_position=kernel::dimension_add(kernel::dimension_add(path.origin,kernel::dimension_scale(path.radial,path.radius+8.+viewer_->world_tolerance_for_pixels(80))),kernel::dimension_scale(path.axis,path.pitch*.5));
                        if(!parameter_dimension_preview_)if(const auto* body=document.body_owner_for_object(container->id))
                            display=document.place_body_mesh(std::move(display),body->scope.id);
                        mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                    }catch(const std::exception&) { /* No axis until the base circle and start point exist. */ }
                } else if (container->feature_kind == FeatureKind::SheetTransition) {
                    const auto& p=container->sheet_transition.end_position;
                    linear("end_x","X = ",local(0,0,0),local(p.x,0,0),{0,-12,0},p.x);
                    linear("end_y","Y = ",local(p.x,0,0),local(p.x,p.y,0),{12,0,0},p.y);
                    linear("end_z","Z = ",local(p.x,p.y,0),local(p.x,p.y,p.z),{12,12,0},p.z);
                } else if (container->feature_kind == FeatureKind::Holes) {
                    const auto sketch=std::ranges::find(document.sketches,container->holes.sketch_id,&zima::sketcher::Sketch::id);
                    if (sketch!=document.sketches.end() && sketch->id!=sketch_properties_preview_id_) {
                        try {
                            auto display=zima::document::holes_preview(*container,*sketch);
                            if (const auto* body=document.body_owner_for_object(container->id))
                                display=document.place_body_mesh(std::move(display),body->scope.id);
                            mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                        } catch (const std::exception&) { /* Invalid drafts have no diameter annotation. */ }
                    }
                } else if (container->feature_kind == FeatureKind::ShaftThread) {
                    try {
                        auto thread_reference_geometry=placement_reference_geometry;
                        // Ordinary double-click inspection has no pending
                        // Properties draft. Reuse the same persisted input
                        // boundary packet as Shaft Thread Properties so the
                        // saved cylinder/start references can resolve both
                        // diameter and length without calculating geometry.
                        if(!parameter_dimension_preview_)
                            if(const auto* part_state=workspace_.open_part(
                                    document.document_id))
                                thread_reference_geometry=
                                    zima::workspace::shaft_thread_input_references(
                                        *part_state,container->id);
                        const auto preview=shaft_thread_preview(
                            *container,thread_reference_geometry);
                        mesh.dimensions.insert(mesh.dimensions.end(),preview.dimensions.begin(),preview.dimensions.end());
                    } catch (const std::exception&) { /* Incomplete reference entry has no dimension. */ }
                } else if (container->feature_kind == FeatureKind::MechSpline) {
                    try {
                        workspace::MechSplineDraft draft;
                        if(parameter_dimension_preview_)draft=workspace::resolve_mech_spline_draft(*container,placement_reference_geometry);
                        else {
                            draft.parent=*container;
                            for(const auto& child:document.history)if(child.mech_spline_binding.parent_id==container->id) {
                                if(child.mech_spline_binding.role=="cut")draft.cut=child;
                                if(child.mech_spline_binding.role=="pattern")draft.pattern=child;
                            }
                            const auto section=std::ranges::find(document.sketches,draft.cut.feature.sketch_id,&sketcher::Sketch::id);
                            if(section==document.sketches.end())throw std::invalid_argument("Spline tool owner is missing");
                            draft.section=*section;
                        }
                        auto display=mech_spline_view_dimensions(draft);
                        if(const auto* body=document.body_owner_for_object(container->id))display=document.place_body_mesh(std::move(display),body->scope.id);
                        else if(parameter_dimension_preview_&&!document.body_history.active_body_id().empty())
                            display=document.place_body_mesh(std::move(display),document.body_history.active_body_id());
                        mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                    }catch(const std::exception&) { /* Incomplete input has no fabricated dimension. */ }
                } else if (container->feature_kind == FeatureKind::MechGroove) {
                    kernel::ViewerMesh display;display.dimensions=mech_groove_view_dimensions(*container);
                    if(const auto* body=document.body_owner_for_object(container->id))display=document.place_body_mesh(std::move(display),body->scope.id);
                    else if(parameter_dimension_preview_&&!document.body_history.active_body_id().empty())
                        display=document.place_body_mesh(std::move(display),document.body_history.active_body_id());
                    mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                } else if (container->feature_kind == FeatureKind::MechKeyway) {
                    try {
                        auto draft=workspace::resolve_mech_keyway_draft(*container,container->id+":preview",placement_reference_geometry);
                        kernel::ViewerMesh display;display.dimensions=mech_keyway_view_dimensions(draft);
                        if(const auto* body=document.body_owner_for_object(container->id))display=document.place_body_mesh(std::move(display),body->scope.id);
                        else if(parameter_dimension_preview_){
                            const auto& body_id=sketch_properties_body_id_.empty()?document.body_history.active_body_id():sketch_properties_body_id_;
                            if(!body_id.empty())display=document.place_body_mesh(std::move(display),body_id);
                        }
                        mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                    }catch(const std::exception&) { /* Incomplete drafts do not publish guessed dimensions. */ }
                } else if (container->feature_kind == FeatureKind::Feature) {
                    if(!primitive_origin_preview_mesh_) {
                        const auto sketch=std::ranges::find(document.sketches,container->feature.sketch_id,&zima::sketcher::Sketch::id);
                        if(sketch!=document.sketches.end()) {
                            std::vector<kernel::ViewerEdge> relief_wire;
                            if(container->feature.type==document::FeatureType::Projection||container->feature.type==document::FeatureType::Wrapping) {
                                if(parameter_dimension_preview_)relief_wire=viewer_->transient_edges();
                                else if(const auto* part=workspace_.open_part(document.document_id))
                                    relief_wire=authored_feature_wire(part->session,container->id,false);
                            }
                            auto display=feature_view_cues(*container,*sketch,relief_wire).dimensions;
                            if(!parameter_dimension_preview_)
                                if(const auto* body=document.body_owner_for_object(container->id))
                                    display=document.place_body_mesh(std::move(display),body->scope.id);
                            mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                        }
                    }
                } else if(container->feature_kind==FeatureKind::SheetProfile&&
                          !container->sheet_profile.sheet_attachment) {
                    if(!primitive_origin_preview_mesh_) {
                        const auto sketch=std::ranges::find(document.sketches,
                            container->sheet_profile.sketch_id,
                            &zima::sketcher::Sketch::id);
                        if(sketch!=document.sketches.end()) {
                            auto extent=*container;
                            extent.feature_kind=FeatureKind::Feature;
                            extent.feature=container->sheet_profile.width;
                            auto display=feature_view_cues(extent,*sketch).dimensions;
                            if(!parameter_dimension_preview_)
                                if(const auto* body=document.body_owner_for_object(
                                        container->id))
                                    display=document.place_body_mesh(
                                        std::move(display),body->scope.id);
                            mesh.dimensions.insert(mesh.dimensions.end(),
                                display.dimensions.begin(),
                                display.dimensions.end());
                        }
                    }
                } else if (container->feature_kind == FeatureKind::Extrusion) {
                    const auto sketch = std::find_if(document.sketches.begin(),
                        document.sketches.end(), [&](const auto& value) {
                            return value.id == container->extrusion.sketch_id;
                        });
                    if (sketch != document.sketches.end()) {
                        zima::kernel::Vec3 local_normal;
                        zima::kernel::Vec3 local_offset;
                        if (sketch->plane == zima::sketcher::SketchPlane::XY) {
                            local_normal = {0,0,1};
                            local_offset = {0,0,
                                container->extrusion.profile_plane_offset};
                        } else if (sketch->plane ==
                                zima::sketcher::SketchPlane::XZ) {
                            local_normal = {0,1,0};
                            local_offset = {0,
                                container->extrusion.profile_plane_offset,0};
                        } else {
                            local_normal = {1,0,0};
                            local_offset = {
                                container->extrusion.profile_plane_offset,0,0};
                        }
                        const auto start = local(
                            local_offset.x, local_offset.y, local_offset.z);
                        if(!primitive_origin_preview_mesh_) {
                            auto display=zima::document::feature_length_dimensions(*container,*sketch);
                            if(!parameter_dimension_preview_)
                                if(const auto* body=document.body_owner_for_object(container->id))
                                    display=document.place_body_mesh(std::move(display),body->scope.id);
                            mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                        }
                        if (extrusion_profile_offset_dimension_value(
                                container->extrusion) && !primitive_origin_preview_mesh_) {
                            const zima::kernel::Vec3 front = sketch->plane ==
                                    zima::sketcher::SketchPlane::YZ
                                ? zima::kernel::Vec3{0,8,0}
                                : zima::kernel::Vec3{8,0,0};
                            linear("profile_offset", "Odsazení = ", origin, start,
                                front, container->extrusion.profile_plane_offset);
                        }
                    }
                } else if (container->feature_kind == FeatureKind::Revolution) {
                    const auto sketch = std::find_if(document.sketches.begin(),
                        document.sketches.end(), [&](const auto& value) {
                            return value.id == container->revolution.sketch_id;
                        });
                    if (sketch != document.sketches.end()) {
                        if (auto frame = revolution_cue_frame(*sketch,
                                container->revolution.axis_segment_id)) {
                            auto axis = frame->axis;
                            if (container->revolution.direction ==
                                    zima::document::ExtrusionDirection::Reverse) {
                                axis = {-axis.x, -axis.y, -axis.z};
                            }
                            const auto& vertex = frame->center;
                            // Keep the readable angular dimension just outside
                            // the purple rotation manipulator. Both arcs stay
                            // in the same operation plane without painting over
                            // one another.
                            constexpr double dimension_radius_scale = 1.28;
                            const zima::kernel::Vec3 radial{
                                frame->radial.x * dimension_radius_scale,
                                frame->radial.y * dimension_radius_scale,
                                frame->radial.z * dimension_radius_scale};
                            const auto ray = zima::kernel::Vec3{
                                vertex.x + radial.x,
                                vertex.y + radial.y,
                                vertex.z + radial.z};
                            const auto perpendicular = zima::kernel::Vec3{
                                axis.y * radial.z - axis.z * radial.y,
                                axis.z * radial.x - axis.x * radial.z,
                                axis.x * radial.y - axis.y * radial.x};
                            const auto append_angle_dimension =
                                [&](double degrees, double sign,
                                    const char* parameter_key) {
                                if (std::abs(degrees) <=
                                        visible_parameter_dimension_epsilon) {
                                    return;
                                }
                                const double signed_angle = degrees * sign;
                                const double angle = signed_angle *
                                    std::numbers::pi / 180.0;
                                const auto other = zima::kernel::Vec3{
                                    vertex.x + radial.x * std::cos(angle) +
                                        perpendicular.x * std::sin(angle),
                                    vertex.y + radial.y * std::cos(angle) +
                                        perpendicular.y * std::sin(angle),
                                    vertex.z + radial.z * std::cos(angle) +
                                        perpendicular.z * std::sin(angle)};
                                mesh.dimensions.push_back({vertex, vertex, ray, other,
                                    degrees,
                                    {container->id, parameter_key, {}},
                                    "", "°"});
                                auto& angle_dimension = mesh.dimensions.back();
                                angle_dimension.kind =
                                    zima::kernel::ViewerDimensionKind::Angular;
                                angle_dimension.plane_normal = axis;
                                angle_dimension.sweep_degrees = signed_angle;
                            };
                            append_angle_dimension(
                                container->revolution.angle_degrees, 1.0,
                                "parameter:angle");
                            if (container->revolution.extent_mode ==
                                    zima::document::ProfileExtentMode::TwoSides) {
                                append_angle_dimension(
                                    container->revolution.angle_reverse, -1.0,
                                    "parameter:length_reverse");
                            } else if (container->revolution.extent_mode ==
                                    zima::document::ProfileExtentMode::Symmetric) {
                                append_angle_dimension(
                                    container->revolution.angle_degrees, -1.0,
                                    "parameter:angle");
                            }
                        }
                        if (std::abs(container->revolution.profile_plane_offset) >
                                1.0e-12 && !primitive_origin_preview_mesh_) {
                            const auto start = sketch->resolved_origin;
                            const auto normal = sketch->resolved_normal;
                            const auto offset = container->revolution.profile_plane_offset;
                            const zima::kernel::Vec3 base{
                                start.x-normal.x*offset, start.y-normal.y*offset,
                                start.z-normal.z*offset};
                            const auto front = sketch->resolved_x_axis;
                            append_dimension(container->id, "profile_offset", "Odsazení = ",
                                base, start, {front.x*8,front.y*8,front.z*8}, offset);
                        }
                    }
                } else if(container->feature_kind==FeatureKind::SurfaceThicken&&container->surface_thicken.hem) {
                    const auto& hem=*container->surface_thicken.hem;
                    const auto* part_state=workspace_.open_part(document.document_id);
                    const auto* input=part_state?workspace::calculated_operation_input(part_state->session,container->id):nullptr;
                    if(input)for(const auto& edge:input->mesh.edges)if(edge.reference==hem.edge&&!edge.points.empty()) {
                        const auto anchor=edge.points[edge.points.size()/2];
                        kernel::ViewerDimension label;
                        label.reference={container->id,"parameter:hem_stage",{}};
                        label.value=hem.stage;label.label_only=true;label.driving=!container->value_locks.contains("hem_stage");label.unit_suffix="";
                        label.witness_first=label.witness_second=label.line_first=label.line_second=anchor;
                        label.label_position=kernel::Vec3{anchor.x+8,anchor.y+8,anchor.z};
                        label.display_text_override="["+std::to_string(hem.stage)+"]";
                        kernel::ViewerMesh display;display.dimensions.push_back(std::move(label));
                        if(const auto* body=document.body_owner_for_object(container->id))
                            display=document.place_body_mesh(std::move(display),body->scope.id);
                        mesh.dimensions.push_back(std::move(display.dimensions.front()));
                        break;
                    }
                } else if (container->feature_kind == FeatureKind::Shell&&container->shell.thickness!=0.) {
                    kernel::ViewerDimension thickness;
                    thickness.reference={container->id,"parameter:thickness",{}};
                    thickness.value=container->shell.thickness;thickness.label_only=true;thickness.unit_suffix="mm";
                    thickness.witness_first=thickness.witness_second=thickness.line_first=thickness.line_second=local(0,0,0);
                    thickness.label_position=local(12,8,0);
                    kernel::ViewerMesh display;display.dimensions.push_back(std::move(thickness));
                    if(const auto* body=document.body_owner_for_object(container->id))display=document.place_body_mesh(std::move(display),body->scope.id);
                    mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                } else if (container->feature_kind == FeatureKind::Fillet ||
                           container->feature_kind == FeatureKind::Chamfer) {
                    // Anchor the inspection dimension to the first selected
                    // operational edge at this feature's real input boundary.
                    // The adjacent-face directions were persisted by the
                    // explicit body calculation, so opening/double-clicking
                    // the feature never invokes OCCT or enumerates topology.
                    const auto* part_state =
                        workspace_.open_part(document.document_id);
                    const auto* input=part_state?zima::workspace::calculated_operation_input(
                        part_state->session,container->id):nullptr;
                    const auto& routes = container->edge_treatment.routes;
                    // The open feature dialog already publishes the correct
                    // transient route dimensions. Do not stack a second
                    // persisted inspection set on top of it.
                    if (!(edge_treatment_dialog_ != nullptr &&
                            edge_treatment_preview_owner_id_ == container->id) &&
                        input != nullptr &&
                        !routes.empty() && !routes.front().empty()) {
                        const auto& input_mesh=input->mesh;
                        std::vector<zima::kernel::ViewerEdge> route_edges;
                        route_edges.reserve(routes.front().size());
                        bool complete = true;
                        for (std::size_t segment=0;
                                segment<routes.front().size();++segment) {
                            auto resolved=zima::document::current_treatment_selection_wire(
                                container->edge_treatment,0,segment,input_mesh);
                            if (resolved.empty()) {
                                complete = false;
                                break;
                            }
                            route_edges.insert(route_edges.end(),
                                std::make_move_iterator(resolved.begin()),
                                std::make_move_iterator(resolved.end()));
                        }
                        // An incomplete route would place R2 at an internal
                        // joint and present a geometrically false dimension.
                        if (complete && !route_edges.empty()) {
                            auto geometry = edge_treatment_preview_wire(
                                {std::move(route_edges)}, container->edge_treatment,
                                container->feature_kind,
                                container->id,&input_mesh);
                            if(const auto* body=document.body_owner_for_object(container->id)) {
                                zima::kernel::ViewerMesh dimensions;dimensions.dimensions=std::move(geometry.dimensions);
                                geometry.dimensions=document.place_body_mesh(std::move(dimensions),body->scope.id).dimensions;
                            }
                            mesh.dimensions.insert(mesh.dimensions.end(),
                                std::make_move_iterator(
                                    geometry.dimensions.begin()),
                                std::make_move_iterator(
                                    geometry.dimensions.end()));
                        }
                    }
                }
            }
        }
        if constexpr (requires { document.cuts; }) {
            const auto cut = std::find_if(document.cuts.begin(),
                document.cuts.end(), [&](const auto& value) {
                    return value.definition.id ==
                        construction_dimension_object_id_;
                });
            if (cut != document.cuts.end()) {
                const auto& definition = cut->definition;
                using zima::document::FeatureKind;
                if(definition.feature_kind==FeatureKind::Feature) {
                    auto placement=zima::document::container_placement_dimensions(definition.id,definition.placement,reference_geometry());
                    append_nonzero_parameter_dimensions(mesh.dimensions,std::move(placement));
                    if(!primitive_origin_preview_mesh_) {
                        const auto sketch=std::ranges::find(document.sketches,definition.feature.sketch_id,&zima::sketcher::Sketch::id);
                        if(sketch!=document.sketches.end()) {
                            auto display=feature_view_cues(definition,*sketch).dimensions;
                            mesh.dimensions.insert(mesh.dimensions.end(),display.dimensions.begin(),display.dimensions.end());
                        }
                    }
                } else if (definition.feature_kind == FeatureKind::Extrusion) {
                    const auto sketch = std::find_if(document.sketches.begin(),
                        document.sketches.end(), [&](const auto& value) {
                            return value.id == definition.extrusion.sketch_id;
                        });
                    if (sketch != document.sketches.end()) {
                        const auto start = sketch->resolved_origin;
                        if (const auto length =
                                extrusion_length_dimension_value(
                                    definition.extrusion, false);
                            !primitive_origin_preview_mesh_ && length) {
                            auto direction = sketch->resolved_normal;
                            if (definition.extrusion.direction ==
                                    zima::document::ExtrusionDirection::Reverse) {
                                direction = {-direction.x, -direction.y,
                                    -direction.z};
                            }
                            const auto end = zima::kernel::Vec3{
                                start.x + direction.x * *length,
                                start.y + direction.y * *length,
                                start.z + direction.z * *length};
                            append_dimension(definition.id, "length_forward", "Délka = ",
                                start, end, {8,8,0},
                                *length);
                        }
                    }
                } else if (definition.feature_kind == FeatureKind::Revolution) {
                    // Assembly cuts share the same editable angular value;
                    // keep its inspection dimension independent of OCCT body
                    // topology just like Part history containers.
                    if (std::abs(definition.revolution.angle_degrees) >
                            visible_parameter_dimension_epsilon) {
                        zima::kernel::ViewerDimension angle{
                            {definition.placement.x, definition.placement.y,
                             definition.placement.z},
                            {definition.placement.x, definition.placement.y,
                             definition.placement.z},
                            {definition.placement.x + 25.0, definition.placement.y,
                             definition.placement.z},
                            {definition.placement.x,
                             definition.placement.y + 25.0,
                             definition.placement.z},
                            definition.revolution.angle_degrees,
                            {definition.id, "parameter:angle", {}}, "", "°"};
                        angle.kind = zima::kernel::ViewerDimensionKind::Angular;
                        angle.sweep_degrees =
                            definition.revolution.angle_degrees;
                        mesh.dimensions.push_back(std::move(angle));
                    }
                } else if (definition.feature_kind == FeatureKind::Fillet ||
                           definition.feature_kind == FeatureKind::Chamfer) {
                    const zima::kernel::Vec3 start{
                        definition.placement.x, definition.placement.y,
                        definition.placement.z};
                    append_dimension(definition.id, "primary",
                        definition.feature_kind == FeatureKind::Fillet
                            ? "Poloměr = " : "Vzdálenost = ",
                        start, {start.x +
                                    definition.edge_treatment.primary_size,
                                start.y, start.z},
                        {0,6,0}, definition.edge_treatment.primary_size);
                }
            }
        }
        if constexpr (requires { document.sketches; }) if(active_sketch_id_.empty()) {
            const auto sketch = std::find_if(document.sketches.begin(),
                document.sketches.end(), [&](const auto& value) {
                    return value.id == construction_dimension_object_id_ ||
                        value.owner_container_id == construction_dimension_object_id_;
                });
            // Sketch Properties already supplies its pending annotations
            // in the placed preview mesh. Do not overlay old stored values.
            if (sketch != document.sketches.end() && sketch->id != sketch_properties_preview_id_) {
                const auto& shown = property_owned_sketch_draft_ && property_owned_sketch_draft_->id == sketch->id
                    ? *property_owned_sketch_draft_ : *sketch;
                auto sketch_mesh = shown.viewer_mesh();
                if constexpr(requires { document.find_container(shown.owner_container_id); })
                    if(const auto* owner=document.find_container(shown.owner_container_id);
                        owner&&owner->feature_kind==zima::document::FeatureKind::Bend)
                        sketch_mesh=zima::document::bend_offset_dimension_display(shown).viewer_mesh();
                if constexpr(requires { document.body_history; })
                    if(const auto* body=document.body_owner_for_object(shown.owner_container_id.empty()?shown.id:shown.owner_container_id))
                        sketch_mesh=document.place_body_mesh(std::move(sketch_mesh),body->scope.id);
                if constexpr(requires { document.find_container(shown.owner_container_id); })
                    if(const auto* owner=document.find_container(shown.owner_container_id);
                            owner&&owner->feature_kind==zima::document::FeatureKind::Feature&&
                            owner->feature.type==zima::document::FeatureType::Wrapping&&!properties_dialog_) {
                        // Inspect the source in its persisted planar frame next
                        // to the wrapped result. This is a read-only display;
                        // it neither enters Sketcher nor changes the definition.
                        shown.filter_hidden_3d_geometry(sketch_mesh);
                        for(auto& edge:sketch_mesh.edges)edge.display_owner_id=owner->id;
                        mesh.edges.insert(mesh.edges.end(),sketch_mesh.edges.begin(),sketch_mesh.edges.end());
                        mesh.images.insert(mesh.images.end(),sketch_mesh.images.begin(),sketch_mesh.images.end());
                    }
                mesh.dimensions.insert(mesh.dimensions.end(),
                    sketch_mesh.dimensions.begin(), sketch_mesh.dimensions.end());
                const auto base = zima::kernel::Vec3{
                    sketch->resolved_origin.x - sketch->resolved_normal.x *
                        sketch->plane_offset,
                    sketch->resolved_origin.y - sketch->resolved_normal.y *
                        sketch->plane_offset,
                    sketch->resolved_origin.z - sketch->resolved_normal.z *
                        sketch->plane_offset};
                // Persisted Sketch inspection uses this generic dimension.
                // An open Sketch/Extrusion/Revolution Properties window
                // publishes its own live plane-aligned offset dimension in
                // primitive_origin_preview_mesh_. Drawing both produced the
                // two identical 5 mm dimensions seen after returning from
                // Sketcher.
                const bool offset_already_shown = std::ranges::any_of(
                    mesh.dimensions, [&](const auto& dimension) {
                        return dimension.reference.owner_id == sketch->owner_container_id &&
                            dimension.reference.semantic_key == "parameter:profile_offset";
                    });
                if (std::abs(sketch->plane_offset) > 1.0e-12 &&
                    !primitive_origin_preview_mesh_ && !offset_already_shown) {
                    // One offset annotation for the owned profile. Its witness
                    // follows the persisted Sketch X axis, so the dimension
                    // lies in the profile's X/normal plane even after rotation.
                    const auto front = sketch->resolved_x_axis;
                    append_dimension(sketch->owner_container_id,
                        "profile_offset", "Odsazení = ", base,
                        sketch->resolved_origin,
                        {front.x * 8.0, front.y * 8.0, front.z * 8.0},
                        sketch->plane_offset);
                }
            }
        }
        const auto append_pattern=[&](const auto& copy){
            const auto dimensions=zima::document::pattern_dimensions(construction_dimension_object_id_,copy);
            mesh.dimensions.insert(mesh.dimensions.end(),dimensions.begin(),dimensions.end());
        };
        if constexpr(requires{document.body_history;}) {
            if(const auto* body=document.body_history.find(construction_dimension_object_id_);body&&body->derived_copy)append_pattern(*body->derived_copy);
            if(const auto* feature=document.find_container(construction_dimension_object_id_);feature&&feature->feature_kind==zima::document::FeatureKind::DerivedCopy)append_pattern(feature->derived_copy);
        } else if(const auto* component=document.find_occurrence(construction_dimension_object_id_);component&&component->derived_copy)append_pattern(*component->derived_copy);
        if (construction_reference_dialog_ && construction_properties_preview)
            construction_reference_dialog_->filter_parameter_dimensions(mesh.dimensions);
        if (sweep_profile_parent_dialog_ && sweep_profile_sketch_draft_ &&
            sweep_profile_sketch_draft_->id == active_sketch_id_) {
            // Station profiles are a Properties preview, not Sketcher
            // geometry. Keep the path as context, but show only the active
            // Sketch's own curves while editing it.
            const auto profile_preview = [](const auto& item) {
                return item.reference.semantic_key.starts_with("curve:profile:") ||
                    item.reference.semantic_key.starts_with("profile-point:");
            };
            std::erase_if(mesh.edges, profile_preview);
            std::erase_if(mesh.points, profile_preview);
            std::erase_if(mesh.constraint_markers, profile_preview);
        }
        filter_surface_wires(mesh,hidden_wires);
        return mesh;
    };
    if (workspace_.size() == 0) {
        workspace_stack_->setCurrentWidget(model_workspace_);
        operation_activity_->set_view(viewer_);
        command_guidance_->set_view(viewer_);
        tree_->setHeaderLabels({QString{}});
        publish_mesh({});
        close_document_action_->setEnabled(false);
        save_action_->setEnabled(false);
        save_as_action_->setEnabled(false);
        regenerate_document_action_->setEnabled(false);
        undo_action_->setEnabled(false);
        redo_action_->setEnabled(false);
        sketch_constraints_action_->setEnabled(false);
        sketch_dimensions_action_->setEnabled(false);
        sketch_text_action_->setEnabled(false);
        symbol_action_->setEnabled(false);
        sketch_external_reference_action_->setEnabled(false);
        sketch_external_profile_action_->setEnabled(false);
        sketch_intersection_reference_action_->setEnabled(false);
        sketch_intersection_profile_action_->setEnabled(false);
        rebuild_application_toolbar();
        update_document_area_visibility();
        return;
    }
    if (auto* drawing =
            workspace_.open_drawing(workspace_.displayed_document_id())) {
        workspace_stack_->setCurrentWidget(drawing_workspace_);
        operation_activity_->set_view(drawing_workspace_->findChild<QWidget*>("drawingCanvas"));
        command_guidance_->set_view(drawing_workspace_->findChild<QWidget*>("drawingCanvas"));
        drawing_workspace_->edit_workspace_document(drawing->document().document_id);
        refresh_drawing_tree();
        active_application_ = ApplicationMode::Drawing;
        insert_action_->setEnabled(false);
        regenerate_action_->setEnabled(false);
        for (auto* action : {thread_action_, holes_action_, shaft_thread_action_, drill_point_action_, construction_point_action_,
                             curve_3d_action_,
                             sweep_3d_action_, helical_curve_action_, helical_sweep_action_, sweep2d_action_, loft_action_,
                             construction_axis_action_, construction_plane_action_,
                             sketch_action_, extrusion_action_, revolution_action_,
                             fillet_action_, chamfer_action_, shell_action_, infill_action_,
                             regenerate_part_action_,
                             sketch_normal_view_action_,
                             sketch_flip_view_action_, sketch_rotate_view_action_,
                             sketch_external_reference_action_,
                             sketch_external_profile_action_, sketch_intersection_reference_action_,
                             sketch_intersection_profile_action_, sketch_point_action_,
                             sketch_construction_action_, sketch_segment_action_,
                             sketch_polyline_action_,
                             sketch_rectangle_action_, sketch_slot_action_, sketch_polygon_action_,
                             sketch_trim_action_,
                             sketch_mirror_action_, sketch_offset_action_,
                             sketch_circle_action_,
                             sketch_arc_action_, sketch_three_point_arc_action_, sketch_ellipse_action_,
                             sketch_elliptical_arc_action_,
                             sketch_bspline_action_,
                             sketch_interpolating_spline_action_, sketch_equation_action_, sketch_text_action_,
                             sketch_constraints_action_,
                             sketch_dimensions_action_, finish_sketch_action_}) {
            action->setEnabled(false);
        }
        save_action_->setEnabled(true);
        save_as_action_->setEnabled(true);
        close_document_action_->setEnabled(true);
        regenerate_document_action_->setEnabled(true);
        undo_action_->setEnabled(drawing->can_undo());
        redo_action_->setEnabled(drawing->can_redo());
        update_application_actions();
        rebuild_application_toolbar();
        return;
    }
    workspace_stack_->setCurrentWidget(model_workspace_);
    operation_activity_->set_view(viewer_);
    command_guidance_->set_view(viewer_);
    // Build the same local input packet for a standalone Part and the
    // exact active occurrence. The Assembly publisher places it once.
    const auto body_dialog_mesh=[&](const auto& calculated) {
        kernel::ViewerMesh display;
        if (!calculated.empty()) for (const auto& id : *body_dialog_context_) {
            const auto found = calculated.back().body_outputs.find(id);
            if (found != calculated.back().body_outputs.end()) append_mesh(display, found->second->mesh);
            else if(calculated.back().body_outputs.empty()&&body_dialog_context_->size()==1)append_mesh(display,calculated.back().mesh);
        }
        // Body placement edits move its complete calculated local packet.
        // Reading the branch cache keeps import, topology and tessellation
        // out of the preview path, including after source STEP deletion.
        if (body_dialog_preview_ && !calculated.empty()) {
            const auto* edited = body_dialog_preview_->body_history.find(body_dialog_step_id_);
            const auto local = calculated.back().body_boundaries.find(body_dialog_step_id_);
            if (edited && !edited->link && local != calculated.back().body_boundaries.end() && !local->second.empty()) {
                auto placed=body_dialog_preview_->place_body_mesh(local->second.back().mesh, body_dialog_step_id_);
                if(body_dialog_context_->empty())display=std::move(placed);
                else append_mesh(display,std::move(placed));
            }
        }
        return display;
    };
    const auto* assembly = workspace_.open_assembly(workspace_.displayed_document_id());
    if (assembly == nullptr) {
        const auto* part = workspace_.open_part(workspace_.displayed_document_id());
        if (part == nullptr) {
            publish_mesh({});
            state_->setText(tr("Není vybrán zobrazovaný dokument."));
            rebuild_application_toolbar();
            return;
        }
        const auto& document = body_dialog_preview_ ? *body_dialog_preview_ : part->session.document();
        if(!part->native_drawing_template&&!document.sketches.empty() && document.sketches.front().drawing_template) {
            const auto& sketch=document.sketches.front();
            if(active_sketch_id_!=sketch.id) {
                active_sketch_id_=sketch.id;
                QTimer::singleShot(0,this,[this]{if(template_sketch())align_active_sketch_view(true);});
            }
        }
        // Keep the complete established source, but only prepare it when a
        // displayed construction/parameter dimension actually consumes it.
        // Ordinary imports and Body drafts use no such source (Body drafts
        // already own their fixed reference-entry packet).
        std::optional<zima::kernel::ViewerReferenceGeometry> construction_dimension_source;
        const auto construction_dimension_geometry=[&]() -> const zima::kernel::ViewerReferenceGeometry& {
            if(!construction_dimension_source) {
                QElapsedTimer source_timer;source_timer.start();
                construction_dimension_source.emplace(
                    part_construction_dimension_geometry(document,part->session.calculated_boundaries()));
                if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                    "Workspace scene requested construction references: %.3f ms\n",source_timer.nsecsElapsed()/1e6);
            }
            return *construction_dimension_source;
        };
        phase("construction references");
        tree_->setHeaderLabels({QString{}});
        const bool active_sweep_profile_sketch = sweep_profile_sketch_draft_ &&
            sweep_profile_sketch_draft_->id == active_sketch_id_;
        if (!active_sketch_id_.empty() &&
            !active_sweep_profile_sketch &&
            std::none_of(document.sketches.begin(), document.sketches.end(),
                [&](const auto& sketch) { return sketch.id == active_sketch_id_; })) {
            active_sketch_id_.clear();
            cancel_sketch_segment();
        }
        if (!selected_sketch_id_.empty() &&
            !(sweep_profile_sketch_draft_ &&
              sweep_profile_sketch_draft_->id == selected_sketch_id_) &&
            std::none_of(
                document.sketches.begin(), document.sketches.end(),
                [&](const auto& sketch) { return sketch.id == selected_sketch_id_; })) {
            selected_sketch_id_.clear();
        }
        if (!active_sketch_id_.empty()) {
            const auto found = std::find_if(document.sketches.begin(),
                document.sketches.end(), [&](const auto& sketch) {
                    return sketch.id == active_sketch_id_;
                });
            if (found != document.sketches.end()) populate_sketch_tree(*found);
            else if (active_sweep_profile_sketch)
                populate_sketch_tree(*sweep_profile_sketch_draft_);
        } else {
            const auto filename=QString::fromStdString(part->path.empty() ? document.name : zima::document::path_to_utf8(part->path.filename()));
            const auto extension=QString::fromStdString(part->path.extension().string()).toLower();
            const bool regular=extension.isEmpty()||extension==".prtz";
            auto* groups=tree_->invisibleRootItem();
            if(regular) {
                groups=new QTreeWidgetItem(tree_,{filename});
                groups->setData(0,Qt::UserRole+3,"model-file");
                groups->setData(0,Qt::UserRole+2,QString::fromStdString(document.document_id));
                groups->setIcon(0,resource_tree_icon(zima::assembly::is_skeleton_file(part->path)?"skeleton":"part"));
                groups->setToolTip(0,part->path.empty()?filename:QString::fromStdString(zima::document::path_to_utf8(part->path)));
                groups->setExpanded(true);
            }
            auto* root=new QTreeWidgetItem(groups,{regular?tr("Díl"):filename});
            root->setToolTip(0,filename);
            root->setIcon(0, resource_tree_icon(extension==".symz"?"symbol":extension==".tblz"?"title-block":extension==".frmz"?"drawing-format":
                zima::assembly::is_skeleton_file(part->path)?"skeleton":"part"));
            root->setData(0, Qt::UserRole, QString::fromStdString(document.document_id));
            root->setData(0, Qt::UserRole + 3, "part-result-body");
            root->setData(0, Qt::UserRole + 2, QString::fromStdString(document.document_id));
            add_part_tree_children(root, body_dialog_preview_ ? *body_dialog_preview_ : document);
            root->setExpanded(true);
            tree_->setRootIndex(QModelIndex{});
        }
        phase("Part tree");
        const bool sketch_placement_active = sketch_point_active_ ||
            sketch_segment_active_ || sketch_rectangle_active_ || sketch_slot_active_ ||
            sketch_polygon_active_ || sketch_circle_active_ ||
            sketch_arc_active_ || sketch_ellipse_active_ ||
            sketch_elliptical_arc_active_ || sketch_bspline_active_;
        // In Sketcher, Selection is one command among the other tools. Its
        // checked state must not disable the picker owned by an active
        // Sketch command (external reference, constraints, dimensions...).
        // Outside Sketcher it remains the ordinary global selection toggle.
        viewer_->set_selection_contract(
            sketch_external_reference_active_
                ? sketch_external_reference_candidate_kinds(sketch_external_profile_active_,sketch_external_intersection_active_,!sketch_intersection_choices_.empty())
            : sketch_rectangle_axis_selecting_
                ? std::vector{zima::viewer::CandidateKind::SketchSegment}
            : sketch_trim_active_
                ? std::vector{zima::viewer::CandidateKind::SketchTrimPiece}
            : sketch_corner_fillet_active_
                ? std::vector{zima::viewer::CandidateKind::SketchSegment, zima::viewer::CandidateKind::SketchCurve}
            : sketch_mirror_active_
                ? sketch_mirror_selecting_sources_
                    ? std::vector{zima::viewer::CandidateKind::SketchSegment,
                                  zima::viewer::CandidateKind::SketchPoint,
                                  zima::viewer::CandidateKind::SketchCurve}
                    : std::vector{zima::viewer::CandidateKind::SketchSegment,
                                  zima::viewer::CandidateKind::SketchAxis}
            : sketch_coincident_active_
                ? pending_point_pair_constraint_kind_ !=
                        zima::sketcher::ConstraintKind::Coincident
                    ? (pending_coincident_point_id_.empty()
                        ? std::vector{zima::viewer::CandidateKind::SketchPoint,
                                      zima::viewer::CandidateKind::SketchSegment}
                        : std::vector{zima::viewer::CandidateKind::SketchPoint})
                    : pending_coincident_point_id_.empty()
                        ? std::vector{zima::viewer::CandidateKind::SketchPoint,
                                      zima::viewer::CandidateKind::SketchAxis,
                                      zima::viewer::CandidateKind::SketchExternalReference}
                        : std::vector{zima::viewer::CandidateKind::SketchPoint,
                                      zima::viewer::CandidateKind::SketchAxis,
                                      zima::viewer::CandidateKind::SketchSegment,
                                      zima::viewer::CandidateKind::SketchCurve,
                                      zima::viewer::CandidateKind::SketchExternalReference}
            : sketch_midpoint_active_
                ? pending_midpoint_point_id_.empty()
                    ? std::vector{zima::viewer::CandidateKind::SketchPoint}
                    : std::vector{zima::viewer::CandidateKind::SketchSegment}
            : sketch_symmetric_active_
                ? pending_symmetric_point_ids_.size() < 2
                    ? std::vector{zima::viewer::CandidateKind::SketchPoint}
                    : std::vector{zima::viewer::CandidateKind::SketchSegment}
            : sketch_concentric_active_
                ? std::vector{zima::viewer::CandidateKind::SketchCurve}
            : sketch_common_tangent_active_
                ? std::vector{zima::viewer::CandidateKind::SketchCurve}
            : sketch_tangent_active_
                ? pending_tangent_geometry_id_.empty()
                    ? std::vector{zima::viewer::CandidateKind::SketchSegment,
                                  zima::viewer::CandidateKind::SketchCurve}
                    : pending_tangent_reference_is_segment_
                        ? std::vector{zima::viewer::CandidateKind::SketchCurve}
                        : pending_tangent_reference_supports_curve_pair_
                            ? std::vector{
                                  zima::viewer::CandidateKind::SketchSegment,
                                  zima::viewer::CandidateKind::SketchCurve}
                        : std::vector{zima::viewer::CandidateKind::SketchSegment}
            : sketch_segment_pair_active_
                ? pending_pair_kind_ == zima::sketcher::ConstraintKind::EqualLength &&
                        pending_pair_geometry_id_.empty()
                    ? std::vector{zima::viewer::CandidateKind::SketchSegment,
                                  zima::viewer::CandidateKind::SketchCurve}
                    : pending_pair_reference_is_circular_
                        ? std::vector{zima::viewer::CandidateKind::SketchCurve}
                        : std::vector{zima::viewer::CandidateKind::SketchSegment}
            : sketch_universal_dimension_active_
                ? std::vector{zima::viewer::CandidateKind::SketchPoint,
                              zima::viewer::CandidateKind::SketchSegment,
                              zima::viewer::CandidateKind::SketchAxis,
                              zima::viewer::CandidateKind::SketchCurve}
            : pending_sketch_dimension_.has_value()
                ? pending_sketch_dimension_->kind ==
                            zima::sketcher::DimensionKind::AngleThreePoint
                    ? std::vector{zima::viewer::CandidateKind::SketchPoint}
                : pending_sketch_dimension_->kind ==
                            zima::sketcher::DimensionKind::Distance &&
                        !pending_sketch_dimension_->geometry_id.empty() &&
                        pending_sketch_dimension_->second_geometry_id.empty()
                    ? std::vector{
                          zima::viewer::CandidateKind::SketchSegment,
                          zima::viewer::CandidateKind::SketchAxis,
                          zima::viewer::CandidateKind::SketchPoint}
                    : std::vector<zima::viewer::CandidateKind>{}
            : sketch_point_dimension_active_
                ? pending_point_dimension_first_id_.empty()
                    ? pending_point_dimension_kind_ ==
                            zima::sketcher::DimensionKind::Distance
                        ? std::vector{
                              zima::viewer::CandidateKind::SketchPoint,
                              zima::viewer::CandidateKind::SketchSegment,
                              zima::viewer::CandidateKind::SketchCurve,
                              zima::viewer::CandidateKind::SketchAxis,
                              zima::viewer::CandidateKind::SketchExternalReference}
                        : std::vector{
                              zima::viewer::CandidateKind::SketchPoint}
                : !pending_point_dimension_second_id_.empty()
                    ? std::vector{
                          zima::viewer::CandidateKind::SketchPoint,
                          zima::viewer::CandidateKind::SketchSegment,
                          zima::viewer::CandidateKind::SketchAxis}
                : (pending_point_dimension_kind_ ==
                        zima::sketcher::DimensionKind::DistancePointLine ||
                   pending_point_dimension_kind_ ==
                        zima::sketcher::DimensionKind::DistanceSymmetric)
                    ? std::vector{zima::viewer::CandidateKind::SketchSegment,
                                  zima::viewer::CandidateKind::SketchAxis,
                                  zima::viewer::CandidateKind::SketchExternalReference}
                : pending_point_dimension_kind_ ==
                        zima::sketcher::DimensionKind::AngleThreePoint
                    ? pending_point_dimension_vertex_id_.empty()
                        ? std::vector{zima::viewer::CandidateKind::SketchPoint}
                        : std::vector{
                              zima::viewer::CandidateKind::SketchPoint,
                              zima::viewer::CandidateKind::SketchSegment,
                              zima::viewer::CandidateKind::SketchAxis}
                : pending_point_dimension_kind_ ==
                        zima::sketcher::DimensionKind::Distance
                    ? std::vector{zima::viewer::CandidateKind::SketchPoint,
                                  zima::viewer::CandidateKind::SketchExternalReference,
                                  zima::viewer::CandidateKind::SketchAxis}
                    : std::vector{zima::viewer::CandidateKind::SketchPoint,
                                  zima::viewer::CandidateKind::SketchExternalReference,
                                  zima::viewer::CandidateKind::SketchAxis}
            : sketch_line_pair_dimension_active_
                ? pending_line_dimension_reference_id_.empty()
                    ? pending_line_dimension_kind_ ==
                            zima::sketcher::DimensionKind::AngleBetween
                        ? std::vector{
                              zima::viewer::CandidateKind::SketchSegment,
                              zima::viewer::CandidateKind::SketchAxis,
                              zima::viewer::CandidateKind::SketchPoint}
                        : std::vector{
                              zima::viewer::CandidateKind::SketchSegment}
                : pending_line_dimension_kind_ ==
                        zima::sketcher::DimensionKind::AngleBetween
                    ? std::vector{zima::viewer::CandidateKind::SketchSegment,
                                  zima::viewer::CandidateKind::SketchAxis}
                    : std::vector{zima::viewer::CandidateKind::SketchSegment}
            : sketch_placement_active
                ? std::vector{zima::viewer::CandidateKind::SketchAxis,
                              zima::viewer::CandidateKind::SketchSegment,
                              zima::viewer::CandidateKind::SketchPoint,
                              zima::viewer::CandidateKind::SketchCurve,
                              zima::viewer::CandidateKind::SketchExternalReference}
            : extrusion_target_dialog_ != nullptr
                ? std::vector{zima::viewer::CandidateKind::Face,
                              zima::viewer::CandidateKind::Plane}
            : pending_construction_reference_index_ ||
                    pending_primitive_reference_index_
                ? placement_reference_candidate_kinds()
            : active_sketch_id_.empty()
                ? ordinary_selection_kinds(static_cast<viewer::SelectionFilter>(selection_filter_combo_->currentIndex()), true)
                : std::vector{zima::viewer::CandidateKind::TemplateImage, zima::viewer::CandidateKind::TemplateRegion,
                              zima::viewer::CandidateKind::SketchSegment,
                              zima::viewer::CandidateKind::SketchPoint,
                              zima::viewer::CandidateKind::SketchAxis,
                              zima::viewer::CandidateKind::Dimension,
                              zima::viewer::CandidateKind::SketchConstraint,
                              zima::viewer::CandidateKind::SketchCurve,
                              zima::viewer::CandidateKind::SketchText,
                          zima::viewer::CandidateKind::Symbol,
                              zima::viewer::CandidateKind::SketchExternalReference});
        viewer_->set_selection_suspended(active_sketch_id_.empty() && !selection_action_->isChecked());
        if (sketch_placement_active&&section_dialog_&&sketch_segment_active_) set_sketch_placement_selection_contract();
        else if (sketch_placement_active) viewer_->set_candidate_priority(sketch_placement_pick_priority);
        else if(sketch_coincident_active_)viewer_->set_candidate_priority(sketch_point_pick_priority);
        else if(!active_sketch_id_.empty()&&!sketch_external_reference_active_)viewer_->set_candidate_priority(sketch_edit_pick_priority);
        if (sketch_external_reference_active_) {
            if(!sketch_external_profile_active_&&!sketch_external_intersection_active_)
                enable_visible_reference_selection(*viewer_);
            const auto source_owners = sketch_external_reference_source_owners(
                document, active_sketch_id_, sketch_reference_draft_body_id(),section_dialog_!=nullptr);
            viewer_->set_candidate_filter(
                [this,source_owners,profile=sketch_external_profile_active_,
                 geometry_check=std::make_shared<SketchExternalReferenceGeometryCheck>()](const auto& candidate) {
                    if(sketch_external_intersection_active_&&!sketch_intersection_choices_.empty())return sketch_intersection_branch_candidate(candidate);
                    const bool stable_geometry = (*geometry_check)(candidate,profile,sketch_external_intersection_active_,viewer_->mesh(),viewer_->base_mesh_revision());
                    const auto source=sketch_external_reference_source_candidate(candidate);
                    return stable_geometry && candidate.instance_path.empty() &&
                        (source_owners.contains(source.owner_id)||is_loft_profile_point_reference(source)||is_owned_sketch_reference(source)) &&
                        sketch_external_reference_kind(candidate).has_value();
                });
        } else if (sketch_coincident_active_) {
            const auto owner_id = active_sketch_id_;
            const auto first_id = pending_coincident_point_id_;
            const auto kind = pending_point_pair_constraint_kind_;
            std::set<std::string> external_lines;
            if(const auto* sketch=active_sketch())
                for(const auto& reference:sketch->external_references)
                    if(!reference.broken&&
                            (reference.infinite||reference.kind==
                                zima::sketcher::ExternalReferenceKind::Axis)&&
                            zima::sketcher::external_reference_line(reference))
                        external_lines.insert(reference.id);
            viewer_->set_candidate_filter(
                [owner_id, first_id, kind,external_lines](const auto& candidate) {
                    if (candidate.owner_id != owner_id) return false;
                    if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchPoint) {
                        return candidate.semantic_key.starts_with("point:") &&
                            candidate.semantic_key.substr(6) != first_id;
                    }
                    if (kind != zima::sketcher::ConstraintKind::Coincident)
                        return first_id.empty() &&
                            candidate.kind == zima::viewer::CandidateKind::SketchSegment &&
                            candidate.semantic_key.starts_with("segment:");
                    if (first_id.empty()) {
                        const auto external_id=
                            sketch_external_reference_id_from_key(
                                candidate.semantic_key);
                        return (candidate.kind ==
                                    zima::viewer::CandidateKind::SketchAxis &&
                                (candidate.semantic_key == "sketch_axis:x" ||
                                 candidate.semantic_key == "sketch_axis:y")) ||
                            (candidate.kind == zima::viewer::CandidateKind::
                                    SketchExternalReference &&
                                (candidate.semantic_key.starts_with(
                                    "external_point:")||
                                 (external_id&&external_lines.contains(
                                    *external_id))));
                    }
                    if ((first_id == "sketch_axis:x" ||
                         first_id == "sketch_axis:y")) {
                        return candidate.kind ==
                                zima::viewer::CandidateKind::SketchPoint &&
                            candidate.semantic_key.starts_with("point:");
                    }
                    if(first_id.starts_with("external_line:"))
                        return candidate.kind==
                                zima::viewer::CandidateKind::SketchSegment&&
                            candidate.semantic_key.starts_with("segment:");
                    return (candidate.kind ==
                                zima::viewer::CandidateKind::SketchAxis &&
                            (candidate.semantic_key == "sketch_axis:x" ||
                             candidate.semantic_key == "sketch_axis:y")) ||
                        (candidate.kind ==
                                zima::viewer::CandidateKind::SketchSegment &&
                            candidate.semantic_key.starts_with("segment:")) ||
                        (candidate.kind ==
                                zima::viewer::CandidateKind::SketchCurve &&
                            (candidate.semantic_key.starts_with("circle:") ||
                             candidate.semantic_key.starts_with("arc:") ||
                             candidate.semantic_key.starts_with("ellipse:") ||
                             candidate.semantic_key.starts_with(
                                 "elliptical_arc:") ||
                             candidate.semantic_key.starts_with("bspline:"))) ||
                        (candidate.kind == zima::viewer::CandidateKind::
                                SketchExternalReference &&
                            (candidate.semantic_key.starts_with("external_point:") ||
                             candidate.semantic_key.starts_with("external_edge:") ||
                             candidate.semantic_key.starts_with("external_axis:") ||
                             candidate.semantic_key.starts_with("external_face:")));
                });
        } else if (sketch_corner_fillet_active_) {
            const auto first_id = pending_corner_fillet_segment_id_;
            viewer_->set_candidate_filter([this, first_id](const auto& candidate) {
                const auto id = sketch_fillet_candidate_id(active_sketch(), candidate);
                return !id.empty() && id != first_id;
            });
        } else if (sketch_rectangle_axis_selecting_) {
            const auto* sketch = active_sketch();
            std::set<std::string> construction_axes;
            if (sketch != nullptr) {
                for (const auto& segment : sketch->segments) {
                    if (segment.construction) construction_axes.insert(segment.id);
                }
            }
            const auto owner_id = active_sketch_id_;
            viewer_->set_candidate_filter(
                [owner_id, construction_axes](const auto& candidate) {
                    return candidate.owner_id == owner_id &&
                        candidate.kind == zima::viewer::CandidateKind::SketchSegment &&
                        candidate.semantic_key.starts_with("segment:") &&
                        construction_axes.contains(candidate.semantic_key.substr(8));
                });
        } else if (sketch_symmetric_active_ &&
                   pending_symmetric_point_ids_.size() == 2) {
            set_sketch_symmetric_axis_contract();
        } else if (sketch_concentric_active_) {
            set_sketch_concentric_contract();
        } else if (sketch_common_tangent_active_) {
            set_sketch_common_tangent_contract();
        } else if (sketch_tangent_active_) {
            set_sketch_tangent_contract();
        } else if (sketch_segment_pair_active_) {
            set_sketch_pair_contract();
        } else if (sketch_universal_dimension_active_) {
            set_sketch_universal_dimension_contract();
        } else if (pending_sketch_dimension_ &&
                   pending_sketch_dimension_->kind ==
                       zima::sketcher::DimensionKind::AngleThreePoint) {
            const auto owner_id = active_sketch_id_;
            const auto first = pending_sketch_dimension_->first_point_id;
            const auto vertex = pending_sketch_dimension_->second_point_id;
            const auto third = pending_sketch_dimension_->geometry_id;
            viewer_->set_candidate_filter(
                [owner_id, first, vertex, third](const auto& candidate) {
                    return candidate.owner_id == owner_id &&
                        candidate.kind ==
                            zima::viewer::CandidateKind::SketchPoint &&
                        candidate.semantic_key.starts_with("point:") &&
                        candidate.semantic_key.substr(6) != first &&
                        candidate.semantic_key.substr(6) != vertex &&
                        candidate.semantic_key.substr(6) != third;
                });
        } else if (pending_sketch_dimension_ &&
                   pending_sketch_dimension_->kind ==
                       zima::sketcher::DimensionKind::Distance &&
                   !pending_sketch_dimension_->geometry_id.empty() &&
                   pending_sketch_dimension_->second_geometry_id.empty()) {
            const auto owner_id = active_sketch_id_;
            const auto first_segment = pending_sketch_dimension_->geometry_id;
            viewer_->set_candidate_filter(
                [owner_id, first_segment](const auto& candidate) {
                    if (candidate.owner_id != owner_id) return false;
                    if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchPoint) {
                        return candidate.semantic_key.starts_with("point:");
                    }
                    if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchSegment &&
                        candidate.semantic_key.starts_with("segment:") &&
                        candidate.semantic_key.substr(8) != first_segment) {
                        return true;
                    }
                    return candidate.kind ==
                            zima::viewer::CandidateKind::SketchAxis &&
                        (candidate.semantic_key == "sketch_axis:x" ||
                         candidate.semantic_key == "sketch_axis:y");
                });
        } else if (sketch_point_dimension_active_) {
            const auto owner_id = active_sketch_id_;
            const auto first_id = pending_point_dimension_first_id_;
            const auto second_id = pending_point_dimension_second_id_;
            const auto vertex_id = pending_point_dimension_vertex_id_;
            const auto kind = pending_point_dimension_kind_;
            viewer_->set_candidate_filter(
                [owner_id, first_id, second_id, vertex_id, kind](const auto& candidate) {
                    if (candidate.owner_id != owner_id) return false;
                    if (!second_id.empty()) {
                        if (candidate.kind ==
                                zima::viewer::CandidateKind::SketchPoint) {
                            return candidate.semantic_key.starts_with("point:") &&
                                candidate.semantic_key.substr(6) != first_id &&
                                candidate.semantic_key.substr(6) != second_id;
                        }
                        return (candidate.kind ==
                                    zima::viewer::CandidateKind::SketchSegment &&
                                candidate.semantic_key.starts_with("segment:")) ||
                            (candidate.kind ==
                                    zima::viewer::CandidateKind::SketchAxis &&
                                (candidate.semantic_key == "sketch_axis:x" ||
                                 candidate.semantic_key == "sketch_axis:y"));
                    }
                    if (first_id.empty()) {
                        if (candidate.kind ==
                                zima::viewer::CandidateKind::SketchPoint) {
                            return candidate.semantic_key.starts_with("point:");
                        }
                        if (kind == zima::sketcher::DimensionKind::Distance &&
                            candidate.kind ==
                                zima::viewer::CandidateKind::SketchAxis) {
                            return candidate.semantic_key == "sketch_axis:x" ||
                                candidate.semantic_key == "sketch_axis:y";
                        }
                        if (kind == zima::sketcher::DimensionKind::Distance &&
                            candidate.kind == zima::viewer::CandidateKind::
                                SketchExternalReference) {
                            return candidate.semantic_key ==
                                "external_point:sketch_origin";
                        }
                        return kind ==
                                zima::sketcher::DimensionKind::Distance &&
                            ((candidate.kind == zima::viewer::CandidateKind::
                                    SketchSegment &&
                              candidate.semantic_key.starts_with("segment:")) ||
                             (candidate.kind == zima::viewer::CandidateKind::
                                    SketchCurve &&
                              (candidate.semantic_key.starts_with("circle:") ||
                               candidate.semantic_key.starts_with("arc:"))));
                    }
                    if (kind == zima::sketcher::DimensionKind::DistancePointLine ||
                        kind == zima::sketcher::DimensionKind::DistanceSymmetric) {
                        return (candidate.kind ==
                                    zima::viewer::CandidateKind::SketchSegment &&
                                candidate.semantic_key.starts_with("segment:")) ||
                            (candidate.kind ==
                                 zima::viewer::CandidateKind::SketchAxis &&
                             (candidate.semantic_key == "sketch_axis:x" ||
                              candidate.semantic_key == "sketch_axis:y")) ||
                            (candidate.kind == zima::viewer::CandidateKind::
                                 SketchExternalReference &&
                             (candidate.semantic_key.starts_with("external_edge:") ||
                              candidate.semantic_key.starts_with("external_axis:")));
                    }
                    if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchPoint &&
                        candidate.semantic_key.starts_with("point:")) {
                        return candidate.semantic_key.substr(6) != first_id &&
                            candidate.semantic_key.substr(6) != vertex_id;
                    }
                    if (kind == zima::sketcher::DimensionKind::AngleThreePoint &&
                        !vertex_id.empty()) {
                        return (candidate.kind ==
                                    zima::viewer::CandidateKind::SketchSegment &&
                                candidate.semantic_key.starts_with("segment:")) ||
                            (candidate.kind ==
                                    zima::viewer::CandidateKind::SketchAxis &&
                                (candidate.semantic_key == "sketch_axis:x" ||
                                 candidate.semantic_key == "sketch_axis:y"));
                    }
                    if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchAxis) {
                        if (kind == zima::sketcher::DimensionKind::Distance) {
                            return first_id != "sketch_origin" &&
                                (candidate.semantic_key == "sketch_axis:x" ||
                                 candidate.semantic_key == "sketch_axis:y");
                        }
                        return (kind == zima::sketcher::DimensionKind::DistanceX &&
                                candidate.semantic_key == "sketch_axis:y") ||
                            (kind == zima::sketcher::DimensionKind::DistanceY &&
                             candidate.semantic_key == "sketch_axis:x");
                    }
                    return candidate.kind == zima::viewer::CandidateKind::
                               SketchExternalReference &&
                        candidate.semantic_key.starts_with("external_point:") &&
                        !(first_id == "sketch_origin" &&
                          candidate.semantic_key ==
                              "external_point:sketch_origin");
                });
        } else if (sketch_line_pair_dimension_active_) {
            const auto owner_id = active_sketch_id_;
            const auto reference_id = pending_line_dimension_reference_id_;
            const auto kind = pending_line_dimension_kind_;
            viewer_->set_candidate_filter(
                [owner_id, reference_id, kind](const auto& candidate) {
                    if (candidate.owner_id != owner_id) return false;
                    if (reference_id.empty() &&
                        kind == zima::sketcher::DimensionKind::AngleBetween &&
                        candidate.kind ==
                            zima::viewer::CandidateKind::SketchPoint) {
                        return candidate.semantic_key.starts_with("point:");
                    }
                    if (candidate.kind ==
                            zima::viewer::CandidateKind::SketchSegment &&
                        candidate.semantic_key.starts_with("segment:")) {
                        return reference_id.empty() ||
                            candidate.semantic_key.substr(8) != reference_id;
                    }
                    return kind == zima::sketcher::DimensionKind::AngleBetween &&
                        candidate.kind == zima::viewer::CandidateKind::SketchAxis &&
                        !reference_id.starts_with("sketch_axis:") &&
                        (candidate.semantic_key == "sketch_axis:x" ||
                         candidate.semantic_key == "sketch_axis:y");
                });
        }
        if (part_rollback_ &&
            part_rollback_->part_document_id == document.document_id) {
            // Body-aware rollback owns its complete context. Do not first
            // copy the input mesh only to discard that large packet immediately.
            auto display = !document.body_history.bodies().empty()
                ? sketch_input_mesh(part->session)
                : part_rollback_->input_body ? part_rollback_->input_body->mesh
                                            : zima::kernel::ViewerMesh{};
            append_boundary_input_sketches(display, document);
            // Sketcher keeps the complete View context visible. Selection
            // tools narrow what can be confirmed through their candidate
            // contracts; presentation itself is never filtered.
            append_mesh(display, active_part_origins(document));
            if(active_sketch_id_.empty())append_mesh(display,document::body_properties_origins(document,tr("Těžiště").toStdString(),
                part_rollback_->history_limit<document.history.size()?document.history[part_rollback_->history_limit].id:std::string{}));
            append_mesh(display, construction_mesh(
                document, 0.0, construction_dimension_geometry));
            // Rollback supplies only the real body input before the edited
            // feature. The owned profile is persisted ZIMA Sketch data and
            // must be added explicitly while its Sketcher is active.
            if (!active_sketch_id_.empty()) {
                const auto active = std::find_if(document.sketches.begin(),
                    document.sketches.end(), [&](const auto& sketch) {
                        return sketch.id == active_sketch_id_;
                    });
                if (active != document.sketches.end()) {
                    append_mesh(display, sketch_viewer_mesh(*active));
                }

                if (sweep_profile_sketch_draft_ &&
                    sweep_profile_sketch_draft_->id == active_sketch_id_ &&
                    std::ranges::find(document.sketches, active_sketch_id_, &zima::sketcher::Sketch::id) == document.sketches.end()) {
                    append_mesh(display,
                        sketch_viewer_mesh(*sweep_profile_sketch_draft_));
                }
            }
            if (primitive_origin_preview_mesh_ && !primitive_origin_preview_in_overlay_) {
                auto preview = *primitive_origin_preview_mesh_;
                auto body_id = sketch_properties_body_id_.empty()
                    ? document.body_history.active_body_id() : sketch_properties_body_id_;
                if (sketch_properties_body_id_.empty() && part_rollback_ && part_rollback_->history_limit < document.history.size()) {
                    if (const auto* owner = document.body_history.owner(document.history[part_rollback_->history_limit].id))
                        body_id = owner->scope.id;
                }
                if (!body_id.empty()) preview = document.place_body_mesh(std::move(preview), body_id);
                append_mesh(display, std::move(preview));
            }
            if (viewer_->reference_visible(
                    zima::viewer::ReferenceVisibility::Origins) &&
                !visible_local_origin_ids_.empty()) {
                append_mesh(display, local_container_context_mesh(
                    document, visible_local_origin_ids_,
                    viewer_->reference_visible(
                        zima::viewer::ReferenceVisibility::Axes),
                    viewer_->reference_visible(
                        zima::viewer::ReferenceVisibility::Planes),
                    parameter_dimension_preview_
                        ? parameter_dimension_preview_->container_origin.id
                        : std::string{}));
            }
            if (!part->native_drawing_template)if (const auto* selected=template_sketch()) display = sketch_viewer_mesh(*selected);
            if(!properties_dialog_&&active_sketch_id_.empty())filter_hidden_body_geometry(display,document);
            phase("display preparation");
            publish_mesh(std::move(display),
                !preserve_view_on_refresh_ && active_sketch_id_.empty());
            phase("viewer publication");
            preserve_view_on_refresh_ = false;
        } else if(PrintWorkspace::active(*this)) {
            publish_mesh(PrintWorkspace::scene(*this),!preserve_view_on_refresh_);
            preserve_view_on_refresh_=false;
        } else if(cam_setup_input_) {
            publish_mesh(*cam_setup_input_,!preserve_view_on_refresh_);preserve_view_on_refresh_=false;
        } else if(active_cam_body()&&!properties_dialog_) {
            publish_mesh(cam_display_mesh(),!preserve_view_on_refresh_);preserve_view_on_refresh_=false;
        } else if(properties_dialog_&&properties_dialog_->objectName()=="femBodyDialog") {
            kernel::ViewerMesh input;
            if(body_dialog_context_&&!part->session.calculated_boundaries().empty()) {
                const auto& sources=part->session.calculated_boundaries().back().body_outputs;
                for(const auto& id:*body_dialog_context_)if(const auto found=sources.find(id);found!=sources.end())append_mesh(input,found->second->mesh);
            }
            publish_mesh(std::move(input),!preserve_view_on_refresh_);
            preserve_view_on_refresh_=false;
        } else if(active_render_body()&&(!properties_dialog_||render_object_preview_)) {
            publish_mesh(render_display_mesh(),!preserve_view_on_refresh_);
            preserve_view_on_refresh_=false;
        } else if(active_fem_body()&&(!properties_dialog_||fem_condition_preview_)) {
            // Analysis displays only its already calculated source. Do not
            // append unrelated Sketches, Body origins or construction helpers.
            publish_mesh(fem_display_mesh(),!preserve_view_on_refresh_);
            if(!properties_dialog_&&active_sketch_id_.empty()) {
                const auto* analysis=show_fem_deformation_?active_fem_deformation():nullptr;
                if(!analysis&&show_generated_fem_mesh_)analysis=active_generated_fem_mesh();
                if(analysis)viewer_->set_result_mesh_range({0,analysis->triangles.size()/3,0,analysis->vertices.size()});
            }
            update_fem_result_presentation();
            preserve_view_on_refresh_=false;
        } else {
            const auto& calculated = part->session.calculated_boundaries();
            const auto feature_count =
                document.body_operation_count_at_history_cursor();
            const auto displayed_count = std::min(feature_count, calculated.size());
            // The final boundary already contains the complete persisted
            // reference packet. Asking DocumentSession for it returned a full
            // BodyResult copy merely to filter nothing, then copied its mesh
            // once more below. Large imported bodies made every preview scene
            // refresh pay both copies.
            std::optional<zima::kernel::BodyResult> filtered_cursor_body;
            const zima::kernel::BodyResult* cursor_body = nullptr;
            const bool needs_cursor_mesh = !body_dialog_context_ || std::ranges::any_of(document.history,
                [](const auto& feature){return feature.feature_kind==zima::document::FeatureKind::Hole;});
            // Body previews assemble their own scene below. Only legacy Hole
            // thread overlays consume this otherwise discarded cursor mesh.
            if (!needs_cursor_mesh) {
                cursor_body = nullptr;
            } else if (!document.body_history.bodies().empty()) {
                filtered_cursor_body.emplace();
                filtered_cursor_body->mesh = part->session.body_context_mesh();
                cursor_body = &*filtered_cursor_body;
            } else if (displayed_count == calculated.size() && !calculated.empty()) {
                cursor_body = &calculated.back();
            } else if (displayed_count > 0) {
                filtered_cursor_body = part->session.calculated_boundary(
                    displayed_count);
                if (filtered_cursor_body) cursor_body = &*filtered_cursor_body;
            }
            // Standalone Thread sheets are already part of the calculated
            // boundary. Only legacy cosmetic threads owned by Hole are
            // appended as lightweight presentation edges here.
            std::vector<zima::kernel::ViewerEdge> cosmetic_threads;
            std::size_t visible_body_features{};
            std::unordered_set<std::string> visible_history_ids;
            const auto history_cursor=document.effective_history_cursor();
            for (std::size_t index=0; index<history_cursor; ++index)
                visible_history_ids.insert(document.history_order[index].id);
            for (const auto& container : document.history) {
                if (!visible_history_ids.contains(container.id)) continue;
                if (container.feature_kind ==
                    zima::document::FeatureKind::Sketch) continue;
                if (visible_body_features++ >= displayed_count) break;
                auto thread = document.hole_thread_edges(container,
                    cursor_body == nullptr ? nullptr : &cursor_body->mesh);
                cosmetic_threads.insert(cosmetic_threads.end(),
                    std::make_move_iterator(thread.begin()),
                    std::make_move_iterator(thread.end()));
            }
            // The filtered context belongs to this refresh; its source
            // consumers above have finished. Transfer it into the display.
            zima::kernel::ViewerMesh display;
            if (!body_dialog_context_) {
                if (filtered_cursor_body) display = std::move(filtered_cursor_body->mesh);
                else if (cursor_body) display = cursor_body->mesh;
            }
            if (body_dialog_context_) display=body_dialog_mesh(calculated);
            // Retire only the base scene's automatic datums. Explicit reference
            // inspection and transient command previews are appended below.
            filter_surface_shell_datums(display,document);
            display.edges.insert(display.edges.end(),
                std::make_move_iterator(cosmetic_threads.begin()),
                std::make_move_iterator(cosmetic_threads.end()));
            const auto hidden_wires=hidden_surface_packet_owners(document);
            for (const auto& sketch : document.sketches) {
                if (sketch.id == sketch_properties_preview_id_) continue;
                if (hidden_wires.contains(sketch.id)) continue;
                if (sketch.id != active_sketch_id_ &&
                    !sketch_visible_outside_sketcher(document, sketch)) continue;
                const auto* displayed_sketch = sketch_trim_active_ &&
                        sketch_trim_preview_ && sketch.id == active_sketch_id_
                    ? &*sketch_trim_preview_ : &sketch;
                auto sketch_mesh = sketch_viewer_mesh(*displayed_sketch);
                if (properties_dialog_ != nullptr && active_sketch_id_.empty()) {
                    remove_sketch_computation_points(sketch_mesh);
                }
                if (!editing_sketch_text_id_.empty() &&
                    sketch.id == active_sketch_id_) {
                    std::erase_if(sketch_mesh.edges, [&](const auto& edge) {
                        const auto text_id = sketch_text_id_from_key(
                            edge.reference.semantic_key);
                        return text_id && *text_id == editing_sketch_text_id_;
                    });
                }
                if (sketch.id != active_sketch_id_) {
                    sketch.filter_hidden_3d_geometry(sketch_mesh);
                    keep_only_inactive_sketch_profile(sketch_mesh,
                        sketch.owner_container_id.empty()
                            ? sketch.id : sketch.owner_container_id);
                }
                append_mesh(display, std::move(sketch_mesh));
            }

            if (sweep_profile_sketch_draft_ &&
                sweep_profile_sketch_draft_->id == active_sketch_id_ &&
                    std::ranges::find(document.sketches, active_sketch_id_, &zima::sketcher::Sketch::id) == document.sketches.end()) {
                append_mesh(display,
                    sketch_viewer_mesh(*sweep_profile_sketch_draft_));
            }
            append_mesh(display, active_part_origins(document));
            if(!part_rollback_&&active_sketch_id_.empty())append_mesh(display,document::body_properties_origins(document,tr("Těžiště").toStdString()));
            append_mesh(display, construction_mesh(
                document, 0.0, construction_dimension_geometry));
            if (primitive_origin_preview_mesh_ && !primitive_origin_preview_in_overlay_) {
                auto preview = *primitive_origin_preview_mesh_;
                auto body_id = sketch_properties_body_id_.empty()
                    ? document.body_history.active_body_id() : sketch_properties_body_id_;
                if (sketch_properties_body_id_.empty() && part_rollback_ && part_rollback_->history_limit < document.history.size()) {
                    if (const auto* owner = document.body_history.owner(document.history[part_rollback_->history_limit].id))
                        body_id = owner->scope.id;
                }
                if (!body_id.empty()) preview = document.place_body_mesh(std::move(preview), body_id);
                append_mesh(display, std::move(preview));
            }
            if (viewer_->reference_visible(
                    zima::viewer::ReferenceVisibility::Origins) &&
                !visible_local_origin_ids_.empty()) {
                append_mesh(display, local_container_context_mesh(
                    document, visible_local_origin_ids_,
                    viewer_->reference_visible(
                        zima::viewer::ReferenceVisibility::Axes),
                    viewer_->reference_visible(
                        zima::viewer::ReferenceVisibility::Planes),
                    parameter_dimension_preview_
                        ? parameter_dimension_preview_->container_origin.id
                        : std::string{}));
            }
            if (sketch_external_reference_active_) {
                const auto source_owners = sketch_external_reference_source_owners(
                    document, active_sketch_id_, sketch_reference_draft_body_id(),section_dialog_!=nullptr);
                for (const auto& axis : display.original_references.axes) {
                    if (axis.reference.instance_path.empty() &&
                        source_owners.contains(axis.reference.owner_id)) {
                        display.axes.push_back(axis);
                    }
                }
            }
            if (!part->native_drawing_template)if (const auto* selected=template_sketch()) display = sketch_viewer_mesh(*selected);
            if(!properties_dialog_&&active_sketch_id_.empty())filter_hidden_body_geometry(display,document);
            phase("display preparation");
            publish_mesh(std::move(display),
                !preserve_view_on_refresh_ && active_sketch_id_.empty());
            phase("viewer publication");
            preserve_view_on_refresh_ = false;
        }
        if (!document.body_history.bodies().empty() && properties_dialog_ == nullptr && active_sketch_id_.empty()) {
            const auto active_body = document.body_history.active_body_id();
            const bool reveal_active = reveals_hidden_active_body(document.body_history);
            std::map<std::string,std::string> owners;
            std::set<std::string> visible_bodies;
            std::set<std::string> surface_shell_sources;
            for (const auto& body : document.body_history.bodies())
            {
                if((body.visible||(reveal_active&&body.scope.id==active_body))&&!body.suppressed)
                    visible_bodies.insert(body.scope.id);
                for (const auto& entry : body.entries) owners.emplace(entry.id, body.scope.id);
            }
            for(const auto& feature:document.history) {
                if(feature.feature_kind!=zima::document::FeatureKind::Shell||
                        feature.suppressed||feature.shell.thickness!=0.||
                        feature.shell.source_body.empty())continue;
                if(const auto* source=document.body_history.find(
                        feature.shell.source_body))
                    for(const auto& entry:source->entries)
                        surface_shell_sources.insert(entry.id);
            }
            // Original-reference packets also contain native child Sketches.
            // Resolve their Body once here, not during every pointer movement.
            for(const auto& sketch:document.sketches)
                if(const auto* body=document.body_owner_for_object(sketch.id))
                    owners.emplace(sketch.id,body->scope.id);
            viewer_->set_candidate_priority([this,
                    converted_sources=converted_sheet_source_owners(document)](const auto& candidate) {
                return active_application_==ApplicationMode::SheetMetal&&
                    candidate.kind==zima::viewer::CandidateKind::Container&&
                    converted_sources.contains(candidate.owner_id)?converted_sources.at(candidate.owner_id):0;
            });
            viewer_->set_candidate_filter([active_body, owners = std::move(owners),
                    visible_bodies=std::move(visible_bodies),
                    surface_shell_sources=std::move(surface_shell_sources)](
                    const auto& candidate) {
                const auto owner = owners.find(candidate.owner_id);
                if(owner==owners.end())return true;
                if(!visible_bodies.contains(owner->second))return false;
                if(active_body.empty()||owner->second==active_body)return true;
                // A zero-thickness Shell in another Body intentionally keeps
                // its exact source-face aliases pickable through the derived
                // surface. Other geometry in an inactive Body remains under
                // the ordinary active-Body selection contract.
                return candidate.kind==zima::viewer::CandidateKind::Container&&
                    surface_shell_sources.contains(candidate.owner_id);
            }, false);
        }
        // set_mesh() intentionally resets stale picking state. Dimension
        // inspection, however, still owns this exact persisted container, so
        // restore its cyan confirmation after the rebuilt scene is installed.
        if (!construction_dimension_object_id_.empty()) {
            if (is_edge_treatment_feature(
                    construction_dimension_object_id_)) {
                viewer_->set_feature_selected_edges({});
                // Inspection reveals the feature dimension but does not
                // select it. The shared dimension colour contract therefore
                // keeps this ordinary, editable dimension yellow; it turns
                // cyan only after an explicit LMB selection.
                viewer_->clear_selection();
            } else {
                // Parameter-dimension inspection must leave the annotations
                // hoverable after any scene rebuild, including an inline
                // value edit made without an open properties dialog.
                // Confirming the owning container here latched a cyan object
                // selection and suppressed all subsequent dimension hover.
                viewer_->clear_selection();
                viewer_->set_feature_selected_edges({});
            }
        }
        state_->setText(tr("Zobrazený Part: %1").arg(QString::fromStdString(document.name)));
        if(part->symbol_definition)state_->setText(tr("Symbol")+": "+QString::fromStdString(document.name));
        insert_action_->setEnabled(false);
        regenerate_action_->setEnabled(false);
        save_action_->setEnabled(true);
        save_as_action_->setEnabled(true);
        close_document_action_->setEnabled(true);
        regenerate_document_action_->setEnabled(true);
    thread_action_->setEnabled(!document.history.empty());
    holes_action_->setEnabled(!document.history.empty());
    shaft_thread_action_->setEnabled(!document.history.empty());
    drill_point_action_->setEnabled(!document.history.empty());
        fillet_action_->setEnabled(!document.history.empty());
        chamfer_action_->setEnabled(!document.history.empty());
        shell_action_->setEnabled(!document.history.empty());
        infill_action_->setEnabled(shell_action_->isEnabled());
        construction_point_action_->setEnabled(true);
        curve_3d_action_->setEnabled(true);
        sweep_3d_action_->setEnabled(true);
        helical_curve_action_->setEnabled(true);
        helical_sweep_action_->setEnabled(true);
        {const auto* body=document.body_history.find(document.body_history.active_body_id());
         loft_action_->setEnabled(body&&!body->derived_copy&&!properties_dialog_&&active_sketch_id_.empty());}
        sweep2d_action_->setEnabled(true);
        construction_axis_action_->setEnabled(true);
        construction_plane_action_->setEnabled(true);
        extrusion_action_->setEnabled(true);
        if(auto* feature=findChild<QAction*>("featurePrototypeAction"))feature->setEnabled(workspace_.open_part(workspace_.active_document_id())!=nullptr);
        for(int i=0;i<6;++i)
            if(auto* shortcut=findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i)))shortcut->setEnabled(true);
        revolution_action_->setEnabled(true);
        sketch_action_->setEnabled(true);
        sketch_normal_view_action_->setEnabled(!active_sketch_id_.empty());
        sketch_flip_view_action_->setEnabled(!active_sketch_id_.empty());
        sketch_rotate_view_action_->setEnabled(!active_sketch_id_.empty());
        sketch_external_reference_action_->setEnabled(!active_sketch_id_.empty()&&!part->symbol_definition);
        sketch_external_profile_action_->setEnabled(!active_sketch_id_.empty()&&!part->symbol_definition);
        sketch_intersection_reference_action_->setEnabled(!active_sketch_id_.empty()&&!part->symbol_definition);
        sketch_intersection_profile_action_->setEnabled(!active_sketch_id_.empty()&&!part->symbol_definition);
        sketch_point_action_->setEnabled(!active_sketch_id_.empty());
        sketch_construction_action_->setEnabled(!active_sketch_id_.empty());
        sketch_segment_action_->setEnabled(!active_sketch_id_.empty());
        sketch_common_tangent_action_->setEnabled(!active_sketch_id_.empty());
        sketch_polyline_action_->setEnabled(!active_sketch_id_.empty());
        sketch_rectangle_action_->setEnabled(!active_sketch_id_.empty());
        sketch_slot_action_->setEnabled(!active_sketch_id_.empty());
        sketch_polygon_action_->setEnabled(!active_sketch_id_.empty());
        sketch_trim_action_->setEnabled(!active_sketch_id_.empty());
        sketch_mirror_action_->setEnabled(
            !active_sketch_id_.empty() && !sketch_mirror_active_);
        sketch_offset_action_->setEnabled(!active_sketch_id_.empty() && !properties_dialog_);
        sketch_circle_action_->setEnabled(!active_sketch_id_.empty());
        sketch_arc_action_->setEnabled(!active_sketch_id_.empty());
        sketch_three_point_arc_action_->setEnabled(!active_sketch_id_.empty());
        sketch_ellipse_action_->setEnabled(!active_sketch_id_.empty());
        sketch_elliptical_arc_action_->setEnabled(!active_sketch_id_.empty());
        sketch_bspline_action_->setEnabled(!active_sketch_id_.empty());
        sketch_interpolating_spline_action_->setEnabled(!active_sketch_id_.empty());
        sketch_equation_action_->setEnabled(!active_sketch_id_.empty());
        sketch_text_action_->setEnabled(!active_sketch_id_.empty());
        symbol_action_->setEnabled(!properties_dialog_&&!part->symbol_definition);
        append_model_symbols_to_tree();
        sketch_constraints_action_->setEnabled(!active_sketch_id_.empty());
        sketch_dimensions_action_->setEnabled(!active_sketch_id_.empty());
        // H/V can constrain a preselected segment, but without a preselection
        // they deliberately start the two-point direction workflow. Keep both
        // commands available for the whole active-Sketch session; gating them
        // on a selected object made that supported workflow unreachable after
        // an ordinary scene refresh.
        sketch_horizontal_action_->setEnabled(!active_sketch_id_.empty());
        sketch_vertical_action_->setEnabled(!active_sketch_id_.empty());
        sketch_coincident_action_->setEnabled(!active_sketch_id_.empty());
        sketch_midpoint_action_->setEnabled(!active_sketch_id_.empty());
        sketch_symmetric_action_->setEnabled(!active_sketch_id_.empty());
        sketch_concentric_action_->setEnabled(!active_sketch_id_.empty());
        sketch_tangent_action_->setEnabled(!active_sketch_id_.empty());
        sketch_parallel_action_->setEnabled(!active_sketch_id_.empty());
        sketch_perpendicular_action_->setEnabled(!active_sketch_id_.empty());
        sketch_equal_length_action_->setEnabled(!active_sketch_id_.empty());
        const bool segment_or_point = !selected_sketch_segment_id_.empty() ||
            !selected_sketch_point_id_.empty();
        // The general dimension tool starts by selecting its first point, so
        // it must remain available even when the sketch has no preselection.
        sketch_dimension_action_->setEnabled(!active_sketch_id_.empty());
        sketch_universal_dimension_action_->setEnabled(
            !active_sketch_id_.empty());
        sketch_dimension_x_action_->setEnabled(segment_or_point);
        sketch_dimension_y_action_->setEnabled(segment_or_point);
        sketch_point_line_dimension_action_->setEnabled(
            !selected_sketch_point_id_.empty());
        sketch_symmetric_dimension_action_->setEnabled(
            !selected_sketch_point_id_.empty());
        sketch_three_point_angle_dimension_action_->setEnabled(
            !selected_sketch_point_id_.empty());
        sketch_angle_dimension_action_->setEnabled(!selected_sketch_segment_id_.empty());
        sketch_radius_dimension_action_->setEnabled(
            !selected_sketch_circle_id_.empty() || !selected_sketch_arc_id_.empty());
        sketch_diameter_dimension_action_->setEnabled(
            !selected_sketch_circle_id_.empty() || !selected_sketch_arc_id_.empty());
        sketch_ellipse_major_dimension_action_->setEnabled(
            !selected_sketch_ellipse_id_.empty());
        sketch_ellipse_minor_dimension_action_->setEnabled(
            !selected_sketch_ellipse_id_.empty());
        sketch_ellipse_rotation_dimension_action_->setEnabled(
            !selected_sketch_ellipse_id_.empty());
        sketch_fix_point_action_->setEnabled(!selected_sketch_point_id_.empty());
        finish_sketch_action_->setEnabled(!active_sketch_id_.empty());
        regenerate_part_action_->setEnabled(true);
        undo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Undo));
        redo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Redo));
        configure_sketch_box_selection(!active_sketch_id_.empty());
        phase("Part actions");
        update_application_actions();
        rebuild_application_toolbar();
        phase("Part toolbar");
        // Mesh publication resets the ordinary picker. These commands own
        // selection in Part just as they do in the Assembly tail below.
        if (edge_treatment_selection_) refresh_edge_treatment_selection_ui();
        if (shell_dialog_ != nullptr) refresh_shell_selection_ui();
        // The Part branch returns before the common Assembly tail below.
        // Re-assert the command-local Up-to contract after every Part scene
        // and toolbar refresh as well; otherwise a preview refresh leaves the
        // field green but clears all Face/Plane hover candidates.
        if (extrusion_target_dialog_ != nullptr) {
            apply_extrusion_target_selection_contract();
        }
        publish_parameter_inspection({});
        update_section_ui();
        phase("Part sections");
        update_measurement_ui();
        phase("Part completion");
        return;
    }
    const auto& document = assembly->session.document();
    const auto active_assembly_display = [this, &append_curve_radii, &appearance_scene, &document, appearance_generation, assembly, &prepared_assembly_input](
            const zima::assembly::AssemblyDocument& original,bool annotations_only=false) {
        const auto& full_source=derived_copy_assembly_preview_&&derived_copy_assembly_preview_->document_id==original.document_id
            ? *derived_copy_assembly_preview_ : original;
        const bool active = workspace_.active_document_id() == full_source.document_id;
        if(active&&active_fem_body()&&(!properties_dialog_||fem_condition_preview_))return fem_display_mesh(annotations_only);
        if(active&&active_render_body()&&(!properties_dialog_||render_object_preview_)) {
            if(!annotations_only)return render_display_mesh();
            kernel::ViewerMesh markers;
            if(const auto* definition=workspace::render_definition(workspace_,full_source.document_id,active_render_id()))
                for(const auto& object:definition->objects)
                    if(!render_object_preview_||render_object_preview_->id!=object.id)append_mesh(markers,render_object_wire(object));
            return markers;
        }
        std::optional<zima::assembly::AssemblyDocument> history_display;
        if(active&&!editing_weld_.empty()) {
            const auto order=full_source.complete_history_order();
            const auto row=std::ranges::find(order,editing_weld_,&assembly::AssemblyDocument::HistoryEntry::id);
            if(row!=order.end())history_display=full_source.history_view_document(std::distance(order.begin(),row));
        } else if(active && assembly_cut_rollback_ && assembly_cut_rollback_->assembly_document_id==full_source.document_id &&
                full_source.find_cut(assembly_cut_rollback_->cut_id)) {
            // A nested active Assembly still uses its own history boundary;
            // the displayed outer Assembly remains passive context.
            history_display=assembly_input_before_feature(full_source,assembly_cut_rollback_->cut_id);
            for(auto& component:history_display->components)
                if(const auto found=assembly_cut_rollback_->input_component_bodies.find(component.occurrence_id);
                        found!=assembly_cut_rollback_->input_component_bodies.end())component.calculated_source=found->second;
        } else if(active&&!assembly_cut_rollback_&&full_source.effective_history_cursor()<full_source.complete_history_order().size())
            history_display=full_source.history_view_document();
        const auto& source=history_display?*history_display:full_source;
        zima::kernel::ViewerMesh mesh;
        if(!annotations_only) {
        if (construction_parameter_preview_ && construction_preview_mesh_ && active &&
            !construction_parameter_preview_->parent_construction_id.empty()) {
            // The nested Point preview already contains the pending parent
            // curve and all construction geometry. Keep the Assembly scene,
            // but replace its construction layer with that resolved preview.
            auto displayed = source;
            displayed.constructions.clear();
            mesh = displayed.build_scene();
            append_mesh(mesh, *construction_preview_mesh_);
        } else if (construction_parameter_preview_ && active) {
            auto displayed = source;
            auto* existing = displayed.find_construction(
                construction_parameter_preview_->id);
            if (existing != nullptr) {
                *existing = *construction_parameter_preview_;
            } else {
                displayed.constructions.push_back(
                    *construction_parameter_preview_);
            }
            mesh = displayed.build_scene();
        } else if (appearance_scene && &source == &document &&
                   assembly->session.data_generation() == appearance_generation) {
            mesh = std::move(*appearance_scene);
            appearance_scene.reset();
        } else {
            // A command may already own the native input it used to prepare
            // references. Validate it after source refresh, consume it once,
            // then apply the ordinary app-owned layers below unchanged.
            auto prepared=active && source.document_id==document.document_id && prepared_assembly_input
                ? prepared_assembly_input() : std::nullopt;
            if(prepared) {
                mesh=std::move(*prepared);
                viewer_->setProperty("preparedAssemblyInputReuseCount",
                    viewer_->property("preparedAssemblyInputReuseCount").toULongLong()+1);
            } else mesh = source.build_scene();
        }
        }
        if (active) {
            if(const auto* component=source.find_occurrence(construction_dimension_object_id_);component&&component->derived_copy) {
                const auto dimensions=zima::document::pattern_dimensions(component->occurrence_id,*component->derived_copy);
                mesh.dimensions.insert(mesh.dimensions.end(),dimensions.begin(),dimensions.end());
            }
            const auto* inspected = construction_parameter_preview_ &&
                construction_parameter_preview_->id == construction_dimension_object_id_
                    ? &*construction_parameter_preview_
                    : source.find_construction(construction_dimension_object_id_);
            append_curve_radii(mesh, inspected);
            if(inspected&&inspected->kind==document::ConstructionKind::Curve3D&&
                    !inspected->curve_points.empty()&&!properties_dialog_&&active_sketch_id_.empty()) {
                const auto geometry=workspace::placement_edit_geometry(workspace_,workspace_.active_document_id(),inspected->curve_points.front().id);
                append_mesh(mesh,curve_point_annotations(*inspected,geometry));
            }
            if (const auto* cut = source.find_cut(construction_dimension_object_id_);
                cut && cut->definition.feature_kind == document::FeatureKind::Feature) {
                const auto& feature = cut->definition;
                const bool invalid_point_preview = parameter_dimension_preview_ &&
                    parameter_dimension_preview_->id == feature.id &&
                    !parameter_dimension_preview_->placement.reference_valid;
                if (feature.feature.type == document::FeatureType::Point && !invalid_point_preview) {
                    append_nonzero_parameter_dimensions(mesh.dimensions,
                        document::container_placement_dimensions(feature.id,
                            feature.placement, mesh.original_references));
                    const auto& placement=feature.placement;
                    if(auto annotation=point_station_annotation(feature.id,{placement.x,placement.y,placement.z},placement.references,placement.reference_valid))
                        mesh.dimensions.push_back(std::move(*annotation));
                } else if (feature.feature.type == document::FeatureType::Axis &&
                    !primitive_origin_preview_mesh_) {
                    const auto sketch = std::ranges::find(source.sketches,
                        feature.feature.sketch_id, &sketcher::Sketch::id);
                    if (sketch != source.sketches.end()) {
                        auto cues = feature_view_cues(feature, *sketch);
                        std::erase_if(cues.dimensions.dimensions, [](const auto& dimension) {
                            return dimension.reference.semantic_key != "parameter:profile_offset";
                        });
                        append_nonzero_parameter_dimensions(mesh.dimensions,
                            std::move(cues.dimensions.dimensions));
                    }
                }
            }
        }
        if (active) for (const auto& sketch : source.sketches) {
            const auto* owner = source.find_sketch_container(sketch.owner_container_id);
            if(!owner)if(const auto* feature=source.find_cut(sketch.owner_container_id);
                    feature&&feature->definition.feature_kind==zima::document::FeatureKind::Feature&&
                    feature->definition.feature.shows_sketch())owner=&feature->definition;
            if (!owner || owner->suppressed || sketch.suppressed || sketch.id == active_sketch_id_ ||
                sketch.id == sketch_properties_preview_id_ ||
                (property_owned_sketch_draft_ && property_owned_sketch_draft_->id == sketch.id)) continue;
            auto wire = sketch.viewer_mesh();
            auto dimensions=std::move(wire.dimensions);
            sketch.filter_hidden_3d_geometry(wire);
            keep_only_inactive_sketch_profile(wire, owner->id);
            if(active_sketch_id_.empty()&&(construction_dimension_object_id_==owner->id||
                    construction_dimension_object_id_==sketch.id))
                wire.dimensions=std::move(dimensions);
            append_mesh(mesh, std::move(wire));
        }
        if (active && !visible_local_origin_ids_.empty()) {
            zima::document::PartDocument carrier;
            carrier.history = source.sketch_containers; carrier.sketches = source.sketches;
            append_mesh(mesh, local_container_context_mesh(carrier, visible_local_origin_ids_,
                viewer_->reference_visible(zima::viewer::ReferenceVisibility::Axes),
                viewer_->reference_visible(zima::viewer::ReferenceVisibility::Planes),
                parameter_dimension_preview_
                    ? parameter_dimension_preview_->container_origin.id
                    : std::string{}));
        }
        if (primitive_origin_preview_mesh_ && !primitive_origin_preview_in_overlay_ && active) {
            append_mesh(mesh, *primitive_origin_preview_mesh_);
        }
        if (active && !active_sketch_id_.empty()) {
            if (const auto* sketch = active_sketch()) {
                const auto* shown = sketch_trim_active_ && sketch_trim_preview_ ? &*sketch_trim_preview_ : sketch;
                append_mesh(mesh, sketch_viewer_mesh(*shown));
            }
        }
        return mesh;
    };
    const auto* active_part =
        workspace_.open_part(workspace_.active_document_id());
    const auto* editing_assembly = workspace_.open_assembly(workspace_.active_document_id());
    const bool active_assembly_sketch = editing_assembly && !active_sketch_id_.empty();
    const auto active_part_occurrence = active_part == nullptr
        ? std::optional<std::string>{}
        : resolve_active_occurrence(active_part->session.document().document_id);
    if (active_part != nullptr && !active_sketch_id_.empty() &&
        !(sweep_profile_sketch_draft_ &&
          sweep_profile_sketch_draft_->id == active_sketch_id_) &&
        std::none_of(active_part->session.document().sketches.begin(),
            active_part->session.document().sketches.end(),
            [&](const auto& sketch) { return sketch.id == active_sketch_id_; })) {
        active_sketch_id_.clear();
        cancel_sketch_segment();
    }
    if (active_part_occurrence && !active_part_occurrence->empty()) {
        const auto top_assembly_id = document.document_id;
        const auto occurrence_path = zima::assembly::InstancePath::decode(
            *active_part_occurrence);
        auto body_frame = container_dimension_frame(zima::document::Placement{});
        if (const auto* sketch = active_sketch())
            if (const auto* body = sketch_body(*sketch))
                body_frame = container_dimension_frame(body->scope.placement);
        if (active_part)
            if (const auto* body = active_part->session.document().body_history.find(sketch_properties_body_id_))
                body_frame = container_dimension_frame(body->scope.placement);
        viewer_->set_transient_point_transform(
            [this, top_assembly_id, occurrence_path, body_frame](const auto& point) {
                return workspace_.occurrence_point_to_scene(
                    top_assembly_id, occurrence_path, body_frame.point(point));
            });
    }
    if ((active_assembly_sketch || ((primitive_origin_preview_in_overlay_ || construction_preview_in_overlay_) &&
            workspace_.open_assembly(workspace_.active_document_id()))) && workspace_.active_document_id() != document.document_id &&
        !workspace_.active_occurrence_path().empty()) {
        const auto top_id = document.document_id;
        const auto path = zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
        viewer_->set_transient_point_transform([this, top_id, path](const auto& point) {
            return workspace_.occurrence_point_to_scene(top_id, path, point);
        });
    }
    const zima::sketcher::Sketch* editing_sketch = nullptr;
    if (!active_sketch_id_.empty()) {
        if (active_part != nullptr) {
            const auto& sketches = active_part->session.document().sketches;
            const auto found = std::find_if(sketches.begin(), sketches.end(),
                [&](const auto& sketch) { return sketch.id == active_sketch_id_; });
            if (found != sketches.end()) editing_sketch = &*found;
        } else if (const auto* active_assembly = workspace_.open_assembly(
                       workspace_.active_document_id())) {
            const auto& sketches = active_assembly->session.document().sketches;
            const auto found = std::find_if(sketches.begin(), sketches.end(),
                [&](const auto& sketch) { return sketch.id == active_sketch_id_; });
            if (found != sketches.end()) editing_sketch = &*found;
        }
    }
    if(sweep_profile_sketch_draft_)editing_sketch=active_sketch();
    if (editing_sketch != nullptr) {
        populate_sketch_tree(*editing_sketch);
    } else if(resume_tree) {
        const QSignalBlocker blocker(tree_);
        tree_->setHeaderLabels({QString{}});
        for(auto& row:suspended->roots)tree_->addTopLevelItem(row.release());
        for(auto* row:suspended->expanded)row->setExpanded(true);
        viewer_->setProperty("ownedProfileTreeRestores",viewer_->property("ownedProfileTreeRestores").toULongLong()+1);
        phase("restored owned profile Tree");
    } else if (rebuild_tree) {
        tree_->setHeaderLabels({QString{}});
        auto* file = new QTreeWidgetItem(tree_, {QString::fromStdString(assembly->path.empty()?document.name:
            zima::document::path_to_utf8(assembly->path.filename()))});
        file->setData(0,Qt::UserRole+3,"model-file");
        file->setData(0,Qt::UserRole+2,QString::fromStdString(document.document_id));
        file->setIcon(0,resource_tree_icon("assembly"));
        file->setToolTip(0,QString::fromStdString(assembly->path.empty()?document.name:zima::document::path_to_utf8(assembly->path)));
        file->setExpanded(true);
        auto* root = new QTreeWidgetItem(file, {tr("Sestava")});
        root->setToolTip(0,QString::fromStdString(assembly->path.empty() ? document.name : zima::document::path_to_utf8(assembly->path.filename())));
        root->setIcon(0, resource_icon("assembly"));
        add_assembly_tree_children(root, document.document_id, {});
        root->setExpanded(true);
        tree_->setRootIndex(QModelIndex{});
    }
    const bool sketch_placement_active = sketch_point_active_ ||
        sketch_segment_active_ || sketch_rectangle_active_ || sketch_slot_active_ ||
        sketch_polygon_active_ || sketch_circle_active_ || sketch_arc_active_ ||
        sketch_ellipse_active_ || sketch_elliptical_arc_active_ ||
        sketch_bspline_active_;
    viewer_->set_selection_contract((active_part != nullptr || active_assembly_sketch) && sketch_trim_active_
            ? std::vector{zima::viewer::CandidateKind::SketchTrimPiece}
        : (active_part != nullptr || active_assembly_sketch) &&
                sketch_external_reference_active_
            ? sketch_external_reference_candidate_kinds(sketch_external_profile_active_,sketch_external_intersection_active_,!sketch_intersection_choices_.empty())
        : sketch_placement_active
            ? std::vector{zima::viewer::CandidateKind::SketchAxis,
                          zima::viewer::CandidateKind::SketchSegment,
                          zima::viewer::CandidateKind::SketchPoint,
                          zima::viewer::CandidateKind::SketchCurve,
                          zima::viewer::CandidateKind::SketchExternalReference}
        : extrusion_target_dialog_ != nullptr
            ? std::vector{zima::viewer::CandidateKind::Face,
                          zima::viewer::CandidateKind::Plane}
        : pending_construction_reference_index_ ||
                pending_primitive_reference_index_
            ? placement_reference_candidate_kinds()
        : (active_part != nullptr && !active_sketch_id_.empty()) ||
                active_assembly_sketch
            ? std::vector{zima::viewer::CandidateKind::SketchSegment,
                          zima::viewer::CandidateKind::SketchPoint,
                          zima::viewer::CandidateKind::Dimension,
                          zima::viewer::CandidateKind::SketchConstraint,
                          zima::viewer::CandidateKind::SketchCurve,
                          zima::viewer::CandidateKind::SketchText,
                          zima::viewer::CandidateKind::Symbol,
                          zima::viewer::CandidateKind::SketchExternalReference}
        : ordinary_selection_kinds(static_cast<viewer::SelectionFilter>(selection_filter_combo_->currentIndex()), active_part != nullptr));
    viewer_->set_selection_suspended(active_sketch_id_.empty() && !selection_action_->isChecked());
    if (sketch_placement_active&&section_dialog_&&sketch_segment_active_) set_sketch_placement_selection_contract();
    else if (sketch_placement_active) viewer_->set_candidate_priority(sketch_placement_pick_priority);
    else if(sketch_coincident_active_)viewer_->set_candidate_priority(sketch_point_pick_priority);
        else if(!active_sketch_id_.empty()&&!sketch_external_reference_active_)viewer_->set_candidate_priority(sketch_edit_pick_priority);
    if(sketch_external_reference_active_&&!sketch_external_profile_active_&&!sketch_external_intersection_active_)
        enable_visible_reference_selection(*viewer_);
    if (active_assembly_sketch && sketch_external_reference_active_) {
        const auto top_assembly_id = document.document_id;
        viewer_->set_candidate_filter([this, top_assembly_id,
                geometry_check=std::make_shared<SketchExternalReferenceGeometryCheck>()](const auto& candidate) {
            if(sketch_external_intersection_active_&&!sketch_intersection_choices_.empty())return sketch_intersection_branch_candidate(candidate);
            const auto& prefix = workspace_.active_occurrence_path();
            if (!prefix.empty() && (!candidate.instance_path.starts_with(prefix) ||
                candidate.instance_path == prefix)) return false;
            if (!(*geometry_check)(candidate,sketch_external_profile_active_,sketch_external_intersection_active_,viewer_->mesh(),viewer_->base_mesh_revision()) ||
                candidate.instance_path.empty()) return false;
            try {
                return workspace_.resolve_occurrence(top_assembly_id,
                    zima::assembly::InstancePath::decode(candidate.instance_path))
                    .has_value();
            } catch (const std::invalid_argument&) {
                return false;
            }
        });
    } else if (active_part != nullptr && sketch_external_reference_active_ &&
        active_part_occurrence && !active_part_occurrence->empty()) {
        const auto allowed_local_owners = sketch_external_reference_source_owners(
            active_part->session.document(), active_sketch_id_, sketch_reference_draft_body_id(),section_dialog_!=nullptr);
        const auto active_document_id = active_part->session.document().document_id;
        const auto top_assembly_id = document.document_id;
        const auto dependent_path = *active_part_occurrence;
        viewer_->set_candidate_filter(
            [this, allowed_local_owners, active_document_id,
             top_assembly_id, dependent_path,geometry_check=std::make_shared<SketchExternalReferenceGeometryCheck>()](const auto& candidate) {
                if(sketch_external_intersection_active_&&!sketch_intersection_choices_.empty())return sketch_intersection_branch_candidate(candidate);
                if (!(*geometry_check)(candidate,sketch_external_profile_active_,sketch_external_intersection_active_,viewer_->mesh(),viewer_->base_mesh_revision()) ||
                    candidate.instance_path.empty()) return false;
                if (candidate.instance_path == dependent_path) {
                    const auto source=sketch_external_reference_source_candidate(candidate);
                    return allowed_local_owners.contains(source.owner_id)||is_loft_profile_point_reference(source)||is_owned_sketch_reference(source);
                }
                try {
                    const auto address = workspace_.resolve_occurrence(
                        top_assembly_id, zima::assembly::InstancePath::decode(
                            candidate.instance_path));
                    return address && address->source_kind ==
                            zima::assembly::ComponentSourceKind::Part &&
                        address->source_document_id != active_document_id;
                } catch (const std::invalid_argument&) {
                    return false;
                }
            });
    } else if (active_part != nullptr && active_part_occurrence &&
        !active_part_occurrence->empty() && active_sketch_id_.empty() &&
        properties_dialog_ == nullptr) {
        // Activating a Part occurrence changes ordinary View selection to
        // that Part's authored history containers while the complete top
        // Assembly remains visible as passive context.  Sheet-state geometry
        // can therefore present its original authored owner without exposing
        // Unbend/Bend Back as selectable modeling features.
        const auto path = *active_part_occurrence;
        viewer_->set_candidate_priority([this,
                converted_sources=converted_sheet_source_owners(
                    active_part->session.document())](const auto& candidate) {
            return active_application_==ApplicationMode::SheetMetal&&
                candidate.kind==zima::viewer::CandidateKind::Container&&
                converted_sources.contains(candidate.owner_id)?converted_sources.at(candidate.owner_id):0;
        });
        viewer_->set_candidate_filter([path](const auto& candidate) {
            return candidate.instance_path == path;
        }, false);
    } else if (active_part == nullptr && active_sketch_id_.empty() &&
        (properties_dialog_ == nullptr ||
         (component_placement_dialog_ && !pending_component_placement_index_))) {
        // While moving a component in Properties, its own body faces must
        // offer the occurrence just as they do in ordinary Assembly selection.
        // The source Part's history containers otherwise preempt that hit.
        const auto path = workspace_.active_occurrence_path();
        viewer_->set_candidate_priority([this](const auto& candidate) {
            return visible_occurrence_pick_priority(candidate,viewer_->mesh());
        });
        viewer_->set_candidate_filter([this, path](const auto& candidate) {
            if (candidate.kind != viewer::CandidateKind::Container) return true;
            const auto* active = workspace_.open_assembly(workspace_.active_document_id());
            if(active&&candidate.instance_path==path&&!properties_dialog_) {
                const auto& doc=active->session.document();
                const auto weld=std::ranges::find(doc.welds,candidate.owner_id,&assembly::Weld::id);
                if(weld!=doc.welds.end())return weld->calculated()&&!weld->suppressed&&doc.history_visible(weld->id);
            }
            if (active && candidate.instance_path==path)
                if (const auto* sketch=active->session.document().find_sketch_container(candidate.owner_id))
                    return !sketch->suppressed;
            const auto* cut = active ? active->session.document().find_cut(candidate.owner_id) : nullptr;
            if(cut&&candidate.instance_path==path&&!cut->definition.suppressed&&
                    cut->definition.feature_kind==document::FeatureKind::Feature&&
                    cut->definition.feature.type==document::FeatureType::Sketch)return true;
            if ((candidate.semantic_key != "point" && candidate.semantic_key != "axis" &&
                 candidate.semantic_key != "plane") ||
                candidate.instance_path != path) return false;
            return cut && cut->definition.feature_kind == document::FeatureKind::Feature &&
                (cut->definition.feature.type == document::FeatureType::Point ||
                 cut->definition.feature.type == document::FeatureType::Axis ||
                 cut->definition.feature.type == document::FeatureType::Plane);
        }, false);
    }
    phase("Assembly Tree and selection");
    const bool fit_assembly_view = !preserve_view_on_refresh_ && active_sketch_id_.empty();
    preserve_view_on_refresh_ = false;
    const auto empty_annotation_layer=[](const kernel::ViewerMesh& mesh) {
        const auto& refs=mesh.original_references;
        return mesh.vertices.empty()&&mesh.triangles.empty()&&mesh.triangle_references.empty()&&
            mesh.edges.empty()&&mesh.points.empty()&&mesh.axes.empty()&&mesh.dimensions.empty()&&
            mesh.constraint_markers.empty()&&mesh.images.empty()&&mesh.annotation_frames.empty()&&
            refs.vertices.empty()&&refs.triangles.empty()&&refs.triangle_references.empty()&&
            refs.edges.empty()&&refs.points.empty()&&refs.axes.empty();
    };
    const auto native_annotation_layer=[&] {
        const auto cached=viewer_->property("assemblyAnnotationScene").value<std::shared_ptr<const AssemblyAnnotationScene>>();
        auto layer=descendant_annotation_delta(workspace_,cached->descendants,document,assembly->path);
        append_mesh(layer,document.construction_viewer_mesh());
        append_mesh(layer,active_assembly_display(document,true));
        phase("Assembly descendant annotation extraction");
        return layer;
    };
    const auto publish_annotation_layer=[&](kernel::ViewerMesh layer) {
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND")) {
            const auto& r=layer.original_references;
            std::fprintf(stderr,"Assembly annotation tail display_edges=%zu reference_vertices=%zu triangles=%zu edges=%zu points=%zu axes=%zu\n",
                layer.edges.size(),r.vertices.size(),r.triangles.size(),r.edges.size(),r.points.size(),r.axes.size());
        }
        if(!viewer_->set_scene_annotation_mesh(std::move(layer)))return false;
        phase("Assembly descendant View update");
        if(fit_assembly_view)viewer_->fit_all();
        if(!prepare_assembly_annotation_references(workspace_,*viewer_))
            viewer_->setProperty("preparedAssemblyReferences",QVariant{});
        phase("Assembly descendant exact-reference update");
        mark_assembly_reference_scene();
        viewer_->setProperty("assemblyDescendantLayerPublicationCount",viewer_->property("assemblyDescendantLayerPublicationCount").toULongLong()+1);
        return true;
    };
    const auto* sketch_reference_geometry=sketch_external_reference_active_
        ? prepared_displayed_assembly_references(workspace_,*viewer_) : nullptr;
    // With no private/editing presentation, a complete material Body already
    // belongs to the refreshed native Assembly packet. Replacing that exact
    // occurrence again duplicates the whole root and loses its reference stamp.
    // Keep unsupported Body/Sketch/inspection contexts on the established path.
    std::optional<kernel::ViewerMesh> published_part_origins;
    if(active_part&&active_part_occurrence&&!active_part_occurrence->empty()&&
            !qEnvironmentVariableIsSet("ZIMA_VERIFY_FORCE_PART_SCENE_OVERRIDE")&&
            !properties_dialog_&&active_sketch_id_.empty()&&!assembly_preview&&!assembly_cut_rollback_&&!part_rollback_&&
            !derived_copy_assembly_preview_&&!construction_parameter_preview_&&!primitive_origin_preview_mesh_&&
            construction_dimension_object_id_.empty()&&visible_local_origin_ids_.empty()&&
            !section_dialog_&&!active_cam_body()&&!active_render_body()&&!active_fem_body()&&
            document.sketches.empty()&&document.sketch_containers.empty()&&document.constructions.empty()&&
            document.cuts.empty()&&document.symbol_annotations.empty()&&
            document.effective_history_cursor()==document.complete_history_order().size()) {
        const auto& part=active_part->session.document();
        const auto path=assembly::InstancePath::decode(*active_part_occurrence);
        if(part.body_properties.empty()&&activation_uses_published_material(workspace_,path)&&part.symbol_annotations.empty()&&
                std::ranges::none_of(part.sketches,[&](const auto& sketch){return sketch_visible_outside_sketcher(part,sketch);})) {
            const auto& body=part.body_history.bodies().front();
            if(body.kind()==document::BodyKind::Material&&!body.derived_copy&&!body.scale&&!body.link) {
                auto origins=active_part_origins(part);
                // Exact Origin geometry is already in the native source. This
                // is the same visual-only carrier used by ordinary activation.
                origins.original_references={};origins.annotation_frames.clear();
                if(place_occurrence_annotations(workspace_,origins,path.encoded()))
                    published_part_origins=std::move(origins);
            }
        }
    }
    const bool part_sketch_input_layer=[&] {
        const bool editing_existing=editing_sketch&&sweep_profile_sketch_draft_&&
            editing_sketch->id==sketch_properties_preview_id_;
        if((!dynamic_cast<SketchPropertiesDialog*>(properties_dialog_)&&!editing_existing)||
                sketch_properties_preview_id_.empty()||!part_rollback_||part_rollback_->instance_path.empty())return false;
        if(workspace_.active_document_id()!=part_rollback_->part_document_id||
                workspace_.active_occurrence_path()!=part_rollback_->instance_path)return false;
        const auto* source=workspace_.open_part(part_rollback_->part_document_id);
        if(!source)return false;
        const auto& input=source->session.document();
        // A terminal ordinary Sketch leaves the material rollback boundary
        // identical to the published source. Earlier Sketches, material owners,
        // hidden Bodies and unsupported source packets use the full input path.
        if(!annotation_part_material_scope(input)||part_rollback_->history_limit+1!=input.history.size()||
                input.history.back().feature_kind!=document::FeatureKind::Sketch)return false;
        const auto sketch=std::ranges::find(input.sketches,sketch_properties_preview_id_,&sketcher::Sketch::id);
        const auto path=assembly::InstancePath::decode(part_rollback_->instance_path);
        return sketch!=input.sketches.end()&&sketch->owner_container_id==input.history.back().id&&
            current_assembly_annotation_material(workspace_,*viewer_)&&
            descendant_annotations_are_separate(*viewer_,path)&&activation_uses_published_material(workspace_,path,true);
    }();
    if(active_assembly_sketch&&sweep_profile_sketch_draft_&&editing_sketch&&
            editing_sketch->id==sketch_properties_preview_id_&&!properties_dialog_&&!assembly_cut_rollback_&&
            !derived_copy_assembly_preview_&&!construction_parameter_preview_&&!section_dialog_&&
            !sketch_external_reference_active_&&!sketch_external_intersection_active_&&
            (!retain_sketch_scene_||!retain_sketch_scene_())&&current_assembly_annotation_material(workspace_,*viewer_)) {
        const auto* source=workspace_.open_assembly(workspace_.active_document_id());
        const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
        if(source&&supports_assembly_sketch_layer(source->session.document())&&
                activation_uses_published_material(workspace_,path,true)) {
            auto layer=native_annotation_layer();
            if(!path.occurrence_ids.empty()) {
                auto local=active_assembly_display(source->session.document(),true);
                const auto placements=workspace_.occurrence_placements(document.document_id,path);
                for(std::size_t depth=placements.size();depth--;) {
                    assembly::PartOccurrence occurrence;occurrence.occurrence_id=path.occurrence_ids[depth];
                    const auto& p=placements[depth];occurrence.placement={p.translation.x,p.translation.y,p.translation.z,
                        p.rotation_degrees.x,p.rotation_degrees.y,p.rotation_degrees.z};
                    kernel::ViewerMesh transformed;assembly::append_occurrence_mesh(transformed,local,occurrence,nullptr,false);
                    local=std::move(transformed);
                }
                append_mesh(layer,std::move(local));
            }
            // Existing Assembly Sketches need the same private input layer as
            // new Sketches. Remove only this occurrence's authored Sketch from
            // the small annotation suffix before installing its draft.
            kernel::ViewerMesh owned;
            for(const auto& id:{editing_sketch->id,editing_sketch->owner_container_id}) {
                kernel::ViewerPoint point;point.reference.owner_id=id;point.reference.instance_path=path.encoded();
                owned.points.push_back(std::move(point));
            }
            remove_assembly_annotations(layer,owned);
            if(publish_annotation_layer(std::move(layer))&&
                    publish_retained_sketch_mesh(active_sketch_id_,sketch_viewer_mesh(*editing_sketch))) {
                retain_sketch_scene_=[this,id=source->session.document().document_id,identity=source->runtime_identity,
                        generation=source->session.data_generation(),top_id=document.document_id,
                        top_identity=assembly->runtime_identity,top_generation=assembly->session.data_generation(),
                        path=path.encoded(),sketch_id=active_sketch_id_,publication=viewer_->base_mesh_revision()] {
                    const auto* source=workspace_.open_assembly(id);const auto* top=workspace_.open_assembly(top_id);
                    return source&&top&&source->runtime_identity==identity&&source->session.data_generation()==generation&&
                        top->runtime_identity==top_identity&&top->session.data_generation()==top_generation&&
                        workspace_.active_document_id()==id&&workspace_.displayed_document_id()==top_id&&
                        workspace_.active_occurrence_path()==path&&active_sketch_id_==sketch_id&&
                        sweep_profile_sketch_draft_&&sweep_profile_sketch_draft_->id==sketch_id&&
                        !assembly_cut_rollback_&&!part_rollback_&&viewer_->base_mesh_revision()==publication;
                };
            }
        }
    }
    const bool retain_sketch_base=retain_sketch_scene_ && !active_sketch_id_.empty() &&
        !assembly_preview && !assembly_cut_rollback_ && (!part_rollback_||part_sketch_input_layer) && !derived_copy_assembly_preview_ &&
        !sketch_external_intersection_active_ &&
        (!sketch_external_reference_active_||sketch_reference_geometry) &&
        retain_sketch_scene_();
    if (retain_sketch_base && active_sketch() &&
            publish_retained_sketch_mesh(active_sketch_id_,sketch_viewer_mesh(*active_sketch()))) {
        // The private editor changes only its own wire suffix. Tree, commands,
        // filters and source-generation checks still use the ordinary path.
        if(sketch_external_reference_active_) {
            const auto* sketch=active_sketch();
            kernel::ViewerMesh basis;kernel::ViewerEdge axes;
            axes.points={sketch->world_point(0,0),sketch->world_point(1,0),sketch->world_point(0,1)};
            basis.edges.push_back(std::move(axes));basis=place_sketch_mesh(*sketch,std::move(basis));
            auto& points=basis.edges.front().points;
            const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
            if(!path.occurrence_ids.empty())for(auto& p:points)p=workspace_.occurrence_point_to_scene(document.document_id,path,p);
            viewer_->set_sketch_reference_edges(sketcher::external_face_curve_edges(*sketch_reference_geometry,
                points[0],kernel::dimension_sub(points[1],points[0]),kernel::dimension_sub(points[2],points[0])));
        }
    } else if (retain_assembly_scene && !assembly_preview && (!assembly_cut_rollback_ || primitive_origin_preview_in_overlay_) &&
            !part_rollback_ && (!derived_copy_assembly_preview_ || primitive_origin_preview_in_overlay_) &&
            active_sketch_id_.empty() &&
            retain_assembly_scene()) {
        // A command may own only a transient overlay over this exact base.
        // Recheck its source generation and publication stamp after source
        // refresh; Tree, selection and the remaining UI still update normally.
        // An existing Pattern or Point Feature can retain its published rollback input
        // when its Origin is also transient. Its command owns that validation;
        // retaining an ordinary final scene does not satisfy its input stamp.
        if(retain_parameter_dimensions&&active_part&&(parameter_dimension_preview_||construction_parameter_preview_)) {
            // Reuse the normal command annotation generator, including native
            // placement, operation dimensions and Body frames. Only the large
            // material publication is retained; dimensions are still current.
            const auto& source=active_part->session.document();
            std::optional<kernel::ViewerReferenceGeometry> dimension_input;
            const auto references=[&]() -> const kernel::ViewerReferenceGeometry& {
                if(construction_parameter_preview_)return construction_reference_geometry_;
                if(!dimension_input)dimension_input=part_construction_dimension_geometry(source,active_part->session.calculated_boundaries());
                return *dimension_input;
            };
            auto annotations=construction_mesh(source,0.,references,true);
            if(primitive_origin_preview_mesh_) {
                kernel::ViewerMesh origins;origins.dimensions=primitive_origin_preview_mesh_->dimensions;
                const auto body_id=sketch_properties_body_id_.empty()?source.body_history.active_body_id():sketch_properties_body_id_;
                if(!body_id.empty())origins=source.place_body_mesh(std::move(origins),body_id);
                annotations.dimensions.insert(annotations.dimensions.end(),origins.dimensions.begin(),origins.dimensions.end());
            }
            localize_parameter_value_labels(annotations.dimensions,[this](const char* label){return tr(label);});
            // These annotations belong to the active Part's command, just as
            // when the complete publisher embeds them in this occurrence.
            // Coordinates alone are insufficient for parameter editing.
            for(auto& dimension:annotations.dimensions)
                dimension.reference.instance_path=workspace_.active_occurrence_path();
            viewer_->set_transient_dimensions(std::move(annotations.dimensions));
        }
        mark_assembly_reference_scene();
    } else if(active_fem_body()&&workspace_.open_assembly(workspace_.active_document_id())&&(!properties_dialog_||fem_condition_preview_)) {
        auto display=fem_display_mesh();
        const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
        if(!path.occurrence_ids.empty())display=workspace::build_scene_with_assembly_override(workspace_,document.document_id,path,
            workspace_.open_assembly(workspace_.active_document_id())->session.document(),&display);
        const auto* analysis=!properties_dialog_&&active_sketch_id_.empty()?
            (show_fem_deformation_?active_fem_deformation():show_generated_fem_mesh_?active_generated_fem_mesh():nullptr):nullptr;
        std::optional<workspace::Workspace::SceneOverrideOffset> offset;
        if(analysis&&!analysis->triangles.empty()) {
            if(path.occurrence_ids.empty())offset=workspace::Workspace::SceneOverrideOffset{};
            else for(std::size_t t=0;t<display.triangle_references.size();++t) {
                const auto& reference=display.triangle_references[t];
                if(reference.owner_id.empty()&&reference.semantic_key.empty()&&reference.instance_path==path.encoded()) {
                    // Composition preserves the local vertex/triangle order.
                    // Derive and verify the contiguous analysis span while
                    // retaining every passive top-level Assembly component.
                    if(display.triangles[t*3]<analysis->triangles.front())break;
                    const auto first=display.triangles[t*3]-analysis->triangles.front();
                    bool ordered=t*3+analysis->triangles.size()<=display.triangles.size();
                    for(std::size_t i=0;ordered&&i<analysis->triangles.size();++i)ordered=display.triangles[t*3+i]==first+analysis->triangles[i];
                    if(ordered)offset=workspace::Workspace::SceneOverrideOffset{first,t};
                    break;
                }
            }
        }
        publish_mesh(std::move(display),fit_assembly_view);
        if(offset)viewer_->set_result_mesh_range({offset->first_triangle,analysis->triangles.size()/3,offset->first_vertex,analysis->vertices.size()});
        update_fem_result_presentation();
    } else if (assembly_preview) {
        // Nested copy/scale commands already own the exact input scene. Build
        // and publish it once instead of discarding a general scene first.
        // These commands previously used set_mesh's default fitting policy.
        publish_mesh(assembly_preview());
    } else if (assembly_cut_rollback_ &&
        assembly_cut_rollback_->assembly_document_id == document.document_id) {
        auto rollback_document = assembly_input_before_feature(document,assembly_cut_rollback_->cut_id);
        for (auto& component : rollback_document.components) {
            const auto found = assembly_cut_rollback_->input_component_bodies.find(
                component.occurrence_id);
            if (found != assembly_cut_rollback_->input_component_bodies.end()) {
                component.calculated_source = found->second;
            }
        }
        auto display=active_assembly_display(rollback_document);
        if(active_assembly_sketch) {
            if(const auto* sketch=active_sketch()) append_mesh(display,sketch_viewer_mesh(*sketch));
        }
        publish_mesh(std::move(display), fit_assembly_view);
    } else if (part_rollback_ && !part_rollback_->instance_path.empty() && !part_sketch_input_layer) {
        const auto* active_part =
            workspace_.open_part(part_rollback_->part_document_id);
        const bool owned_profile=active_part&&!editing_sketch&&
            dynamic_cast<PrimitivePropertiesDialog*>(properties_dialog_)&&property_owned_sketch_draft_&&
            part_rollback_->history_limit<active_part->session.document().history.size()&&
            property_owned_sketch_draft_->owner_container_id==
                active_part->session.document().history[part_rollback_->history_limit].id;
        if(owned_profile&&owned_profile_input_&&owned_profile_input_->restore()) {
            // The profile, its work plane and parameter dimensions use their
            // ordinary transient channels. Only this unchanged rollback packet
            // is restored; normal Tree/selection/source initialization still ran.
        } else if (active_part != nullptr) {
            const auto& input=active_part->session.document();
            const bool sketch_editor=editing_sketch&&input.document_id==workspace_.active_document_id();
            zima::kernel::BodyResult boundary;
            // An input containing only Sketches has no calculated solid. Use
            // the same Body cursor for the profile dialog and its Sketcher.
            if(sketch_editor||((owned_profile||!sketch_properties_preview_id_.empty())&&
                    !input.body_history.bodies().empty()))
                boundary.mesh=sketch_input_mesh(active_part->session);
            else {
                if(part_rollback_->input_body)boundary=*part_rollback_->input_body;
                append_boundary_input_sketches(boundary.mesh,input);
            }
            if(sketch_editor) {
                append_mesh(boundary.mesh,sketch_viewer_mesh(*editing_sketch));
            } else if (!sketch_properties_preview_id_.empty() && primitive_origin_preview_mesh_ &&
                       !primitive_origin_preview_in_overlay_ && workspace_.active_occurrence_path()==part_rollback_->instance_path) {
                // Earlier Sketches use a real rollback packet. Publish their draft
                // in Body coordinates before placing the active occurrence.
                auto preview=*primitive_origin_preview_mesh_;
                if (!sketch_properties_body_id_.empty())
                    preview=active_part->session.document().place_body_mesh(std::move(preview),sketch_properties_body_id_);
                append_mesh(boundary.mesh,std::move(preview));
            }
            publish_mesh(workspace_.build_scene_with_part_override(
                document.document_id,
                zima::assembly::InstancePath::decode(part_rollback_->instance_path),
                std::move(boundary)), fit_assembly_view);
            if(owned_profile) {
                owned_profile_input_.reset();
                auto input=std::make_shared<OwnedProfileInput>();input->view=viewer_;
                input->key=part_rollback_->part_document_id+":owned-profile-input";
                input->publication=viewer_->base_mesh_revision();
                input->source_current=[this,id=part_rollback_->part_document_id,
                        view=QPointer<viewer::MeshView>(viewer_),
                        identity=active_part->runtime_identity,generation=active_part->session.data_generation(),
                        top_id=document.document_id,top_identity=assembly->runtime_identity,
                        top_generation=assembly->session.data_generation(),path=part_rollback_->instance_path,
                        limit=part_rollback_->history_limit,origins=visible_local_origin_ids_,
                        occurrences=visible_occurrence_origin_paths_] {
                    const auto* part=workspace_.open_part(id);const auto* top=workspace_.open_assembly(top_id);
                    return view&&viewer_==view&&part&&top&&part->runtime_identity==identity&&part->session.data_generation()==generation&&
                        top->runtime_identity==top_identity&&top->session.data_generation()==top_generation&&
                        workspace_.active_document_id()==id&&workspace_.displayed_document_id()==top_id&&
                        workspace_.active_occurrence_path()==path&&part_rollback_&&
                        part_rollback_->part_document_id==id&&part_rollback_->instance_path==path&&
                        part_rollback_->history_limit==limit&&visible_local_origin_ids_==origins&&
                        visible_occurrence_origin_paths_==occurrences;
                };
                owned_profile_input_=std::move(input);
            }
        } else {
            auto display = active_assembly_display(document);
            if(section_dialog_&&sweep_profile_sketch_draft_)append_mesh(display,sketch_viewer_mesh(*sweep_profile_sketch_draft_));
            if (workspace_.active_document_id() == document.document_id) {
                for (const auto& sketch : document.sketches) {
                    if (!active_sketch_id_.empty() &&
                        sketch.id != active_sketch_id_) continue;
                    auto mesh = sketch.viewer_mesh();
                    if (properties_dialog_ != nullptr && active_sketch_id_.empty()) {
                        remove_sketch_computation_points(mesh);
                    }
                    if (sketch.id != active_sketch_id_) {
                        sketch.filter_hidden_3d_geometry(mesh);
                        keep_only_inactive_sketch_profile(mesh,
                            sketch.owner_container_id.empty()
                                ? sketch.id : sketch.owner_container_id);
                    }
                    append_mesh(display, std::move(mesh));
                }
            }
            publish_mesh(std::move(display), fit_assembly_view);
        }
        // A Sketch authored through Feature Properties has no separate solid
        // preview. Keep its draft out of the reusable pre-feature input, even
        // on return from Sketcher. The transient channel places Body and occurrence.
        if(owned_profile && primitive_origin_preview_mesh_ && !primitive_origin_preview_in_overlay_) {
            const auto& owner=active_part->session.document().history[part_rollback_->history_limit];
            if(owner.feature_kind==document::FeatureKind::Feature && owner.feature.type==document::FeatureType::Sketch)
                viewer_->set_transient_context_mesh(*primitive_origin_preview_mesh_);
        }
    } else {
        const auto* active_assembly =
            workspace_.open_assembly(workspace_.active_document_id());
        if (active_assembly != nullptr &&
            active_assembly->session.document().document_id != document.document_id &&
            !workspace_.active_occurrence_path().empty()) {
            const auto path=zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
            const bool sketch_properties_layer=dynamic_cast<SketchPropertiesDialog*>(properties_dialog_)&&
                !sketch_properties_preview_id_.empty()&&current_assembly_annotation_material(workspace_,*viewer_);
            const bool ordinary=(!properties_dialog_||sketch_properties_layer)&&active_sketch_id_.empty()&&!assembly_cut_rollback_&&
                !derived_copy_assembly_preview_&&!construction_parameter_preview_&&(!primitive_origin_preview_mesh_||sketch_properties_layer)&&
                construction_dimension_object_id_.empty()&&visible_local_origin_ids_.empty()&&
                !section_dialog_&&!active_render_body()&&activation_uses_published_material(workspace_,path,true);
            auto annotations=ordinary?active_assembly_display(active_assembly->session.document(),true):kernel::ViewerMesh{};
            bool placed=ordinary&&place_occurrence_annotations(workspace_,annotations,path.encoded());
            if(ordinary&&!placed&&sketch_properties_layer&&annotations.vertices.empty()&&annotations.annotation_frames.empty()) {
                // Sketch Properties also carries exact Origin reference planes.
                // Transform this small packet with the ordinary native occurrence
                // path; the wire-only helper deliberately rejects reference faces.
                const auto placements=workspace_.occurrence_placements(document.document_id,path);
                for(std::size_t depth=placements.size();depth--;) {
                    assembly::PartOccurrence occurrence;occurrence.occurrence_id=path.occurrence_ids[depth];
                    const auto& p=placements[depth];
                    occurrence.placement={p.translation.x,p.translation.y,p.translation.z,
                        p.rotation_degrees.x,p.rotation_degrees.y,p.rotation_degrees.z};
                    kernel::ViewerMesh transformed;
                    assembly::append_occurrence_mesh(transformed,annotations,occurrence,nullptr,false);
                    annotations=std::move(transformed);
                }
                placed=true;
            }
            if(placed) {
                // Native source refresh already published this Assembly's
                // current material in the root. Only its active Sketch wires
                // are app-owned; rebuilding each ancestor duplicates that
                // unchanged material and its complete reference packet.
                bool published=false;
                if(current_assembly_annotation_material(workspace_,*viewer_)) {
                    auto layer=native_annotation_layer();append_mesh(layer,annotations);
                    published=publish_annotation_layer(std::move(layer));
                }
                if(!published) {
                    const bool staged_native=staging_component&&appearance_scene&&
                        assembly->session.data_generation()==appearance_generation&&
                        !properties_dialog_&&!sketch_external_reference_active_&&!sketch_external_intersection_active_&&
                        empty_annotation_layer(annotations);
                    auto display=active_assembly_display(document);
                    if(!staged_native)append_mesh(display,std::move(annotations));
                    viewer_->setProperty("assemblyAnnotationReuseCount",viewer_->property("assemblyAnnotationReuseCount").toULongLong()+1);
                    publish_mesh(std::move(display),fit_assembly_view,staged_native);
                }
            } else {
                auto display = active_assembly_display(active_assembly->session.document());
                if(section_dialog_&&sweep_profile_sketch_draft_)append_mesh(display,sketch_viewer_mesh(*sweep_profile_sketch_draft_));
                publish_mesh(workspace::build_scene_with_assembly_override(workspace_,
                    document.document_id,path,active_assembly->session.document(), &display), fit_assembly_view);
            }
        } else if (published_part_origins) {
            publish_mesh(active_assembly_display(document),fit_assembly_view,true);
            viewer_->set_document_origin_context(std::move(*published_part_origins));
            viewer_->setProperty("activePartNativeMaterialPublicationCount",
                viewer_->property("activePartNativeMaterialPublicationCount").toULongLong()+1);
        } else if (active_part_occurrence && !active_part_occurrence->empty()) {
            const auto path=zima::assembly::InstancePath::decode(*active_part_occurrence);
            const bool private_sketch_layer=part_sketch_input_layer&&editing_sketch&&
                !active_sketch_id_.empty()&&!sketch_external_reference_active_&&!sketch_external_intersection_active_;
            const bool sketch_inspection=std::ranges::any_of(active_part->session.document().sketches,[&](const auto& sketch) {
                const auto* owner=active_part->session.document().find_container(sketch.owner_container_id);
                return owner&&owner->feature_kind==document::FeatureKind::Sketch&&
                    (construction_dimension_object_id_==owner->id||construction_dimension_object_id_==sketch.id);
            });
            // A saved centroid owns selectable geometry absent from the published material packet.
            const bool ordinary=active_part->session.document().body_properties.empty()&&(!properties_dialog_||part_sketch_input_layer)&&
                (active_sketch_id_.empty()||part_sketch_input_layer)&&
                !assembly_cut_rollback_&&(!part_rollback_||part_sketch_input_layer)&&
                !derived_copy_assembly_preview_&&!construction_parameter_preview_&&(!primitive_origin_preview_mesh_||part_sketch_input_layer)&&
                (construction_dimension_object_id_.empty()||sketch_inspection)&&visible_local_origin_ids_.empty()&&
                !active_cam_body()&&!active_render_body()&&!active_fem_body()&&
                activation_uses_published_material(workspace_,path,true);
            zima::kernel::BodyResult live_source;
            // The FEM presentation already supplies its complete active Part
            // packet. Do not prepare ordinary Sketch/reference context only to
            // discard it immediately before the occurrence override.
            if(active_fem_body()&&(!properties_dialog_||fem_condition_preview_))
                live_source.mesh=fem_display_mesh();
            else {
                const auto& source=body_dialog_preview_?*body_dialog_preview_:active_part->session.document();
                if(body_dialog_context_)live_source.mesh=body_dialog_mesh(active_part->session.calculated_boundaries());
                else if(!ordinary)live_source.mesh = sketch_input_mesh(active_part->session);
                append_mesh(live_source.mesh, active_part_origins(source));
                if(active_sketch_id_.empty()&&!part_rollback_&&!body_dialog_context_)
                    append_mesh(live_source.mesh,document::body_properties_origins(active_part->session.document(),tr("Těžiště").toStdString()));
                if (!visible_local_origin_ids_.empty()) {
                    append_mesh(live_source.mesh, local_container_context_mesh(
                        active_part->session.document(), visible_local_origin_ids_,
                        viewer_->reference_visible(zima::viewer::ReferenceVisibility::Axes),
                        viewer_->reference_visible(zima::viewer::ReferenceVisibility::Planes),
                        parameter_dimension_preview_
                            ? parameter_dimension_preview_->container_origin.id
                            : std::string{}));
                }
                const auto hidden_wires=hidden_surface_packet_owners(active_part->session.document());
                for (const auto& sketch : active_part->session.document().sketches) {
                    if(private_sketch_layer&&sketch.id==active_sketch_id_)continue;
                    if (sketch.id == sketch_properties_preview_id_&&sketch.id!=active_sketch_id_) continue;
                    if (hidden_wires.contains(sketch.id)) continue;
                    if (sketch.id != active_sketch_id_ &&
                        !sketch_visible_outside_sketcher(
                            active_part->session.document(), sketch)) continue;
                    const auto* displayed_sketch = sketch_trim_active_ &&
                            sketch_trim_preview_ && sketch.id == active_sketch_id_
                        ? &*sketch_trim_preview_ : editing_sketch&&sketch.id==active_sketch_id_
                            ?editing_sketch:&sketch;
                    auto sketch_mesh = sketch_viewer_mesh(*displayed_sketch);
                    if (properties_dialog_ != nullptr && active_sketch_id_.empty()) {
                        remove_sketch_computation_points(sketch_mesh);
                    }
                    if (sketch.id != active_sketch_id_) {
                        auto dimensions=std::move(sketch_mesh.dimensions);
                        sketch.filter_hidden_3d_geometry(sketch_mesh);
                        keep_only_inactive_sketch_profile(sketch_mesh,
                            sketch.owner_container_id.empty()
                                ? sketch.id : sketch.owner_container_id);
                        if(active_sketch_id_.empty()&&(construction_dimension_object_id_==sketch.id||
                                construction_dimension_object_id_==sketch.owner_container_id))
                            sketch_mesh.dimensions=std::move(dimensions);
                    }
                    append_mesh(live_source.mesh, std::move(sketch_mesh));
                }

                if(editing_sketch&&!private_sketch_layer&&std::ranges::none_of(active_part->session.document().sketches,
                    [&](const auto& sketch){return sketch.id==editing_sketch->id;}))
                    append_mesh(live_source.mesh,sketch_viewer_mesh(*editing_sketch));
                append_mesh(live_source.mesh,
                    construction_mesh(active_part->session.document(),
                        zima::document::viewer_mesh_bounds_diagonal(
                            live_source.mesh),
                        part_construction_dimension_geometry(
                            active_part->session.document(),
                            active_part->session.calculated_boundaries())));
                if (primitive_origin_preview_mesh_ && !primitive_origin_preview_in_overlay_) {
                    auto preview = *primitive_origin_preview_mesh_;
                    if (!sketch_properties_body_id_.empty())
                        preview = active_part->session.document().place_body_mesh(
                            std::move(preview), sketch_properties_body_id_);
                    append_mesh(live_source.mesh, std::move(preview));
                }
                if(!properties_dialog_&&active_sketch_id_.empty())
                    filter_hidden_body_geometry(live_source.mesh,active_part->session.document());
                if(active_cam_body()&&!properties_dialog_)live_source.mesh=cam_display_mesh();
                else if(active_render_body()&&(!properties_dialog_||render_object_preview_))live_source.mesh=render_display_mesh();
            }
            auto annotations=ordinary?live_source.mesh:kernel::ViewerMesh{};
            // The refreshed native source already owns the exact material and
            // references. Replace only this active occurrence's idle Sketch
            // presentation and add its editable Body Origin context.
            if(ordinary&&!part_sketch_input_layer) {annotations.original_references={};annotations.annotation_frames.clear();}
            bool placed=ordinary&&place_occurrence_annotations(workspace_,annotations,path.encoded());
            if(ordinary&&!placed&&part_sketch_input_layer&&annotations.vertices.empty()) {
                // Properties carries exact Origin planes as well as wires.
                // Place this small packet with the native occurrence transform.
                const auto placements=workspace_.occurrence_placements(document.document_id,path);
                for(std::size_t depth=placements.size();depth--;) {
                    assembly::PartOccurrence occurrence;occurrence.occurrence_id=path.occurrence_ids[depth];
                    const auto& p=placements[depth];
                    occurrence.placement={p.translation.x,p.translation.y,p.translation.z,
                        p.rotation_degrees.x,p.rotation_degrees.y,p.rotation_degrees.z};
                    kernel::ViewerMesh transformed;
                    assembly::append_occurrence_mesh(transformed,annotations,occurrence,nullptr,false);
                    annotations=std::move(transformed);
                }
                placed=true;
            }
            if(placed) {
                // Existing native Part Sketch wires may belong to the immutable
                // base itself. Only a separate suffix can replace their idle
                // presentation without leaving duplicate old strokes behind.
                const bool layered=current_assembly_annotation_material(workspace_,*viewer_)&&
                    (active_part->session.document().sketches.empty()||descendant_annotations_are_separate(*viewer_,path));
                auto display=layered?native_annotation_layer():active_assembly_display(document);
                std::unordered_set<std::string> sketches;
                for(const auto& sketch:active_part->session.document().sketches)sketches.insert(sketch.id);
                if(part_sketch_input_layer) {
                    std::set<kernel::ObjectEnvelopeKey> owners;
                    for(const auto& sketch:active_part->session.document().sketches) {
                        sketches.insert(sketch.owner_container_id);
                        owners.emplace(sketch.id,*active_part_occurrence);
                        owners.emplace(sketch.owner_container_id,*active_part_occurrence);
                    }
                    document::history_reference_detail::retain(display.original_references,owners,false);
                    std::erase_if(display.annotation_frames,[&](const auto& frame){return owners.contains(frame.first);});
                }
                const auto owned=[&](const auto& item) {
                    return item.reference.instance_path==*active_part_occurrence&&sketches.contains(item.reference.owner_id);
                };
                std::erase_if(display.edges,owned);std::erase_if(display.points,owned);std::erase_if(display.axes,owned);
                std::erase_if(display.dimensions,owned);std::erase_if(display.constraint_markers,owned);std::erase_if(display.images,owned);
                const auto fallback_annotations=layered?annotations:kernel::ViewerMesh{};
                append_mesh(display,std::move(annotations));
                viewer_->setProperty("partAnnotationReuseCount",viewer_->property("partAnnotationReuseCount").toULongLong()+1);
                if(!layered)publish_mesh(std::move(display),fit_assembly_view);
                else if(!publish_annotation_layer(std::move(display))) {
                    // A supported immutable material proof does not authorize
                    // dropping an unsupported presentation layer.
                    auto complete=active_assembly_display(document);
                    std::erase_if(complete.edges,owned);std::erase_if(complete.points,owned);std::erase_if(complete.axes,owned);
                    std::erase_if(complete.dimensions,owned);std::erase_if(complete.constraint_markers,owned);std::erase_if(complete.images,owned);
                    append_mesh(complete,fallback_annotations);publish_mesh(std::move(complete),fit_assembly_view);
                }
                if(private_sketch_layer) {
                    if(publish_retained_sketch_mesh(active_sketch_id_,sketch_viewer_mesh(*editing_sketch))) {
                        // The terminal Sketch has been removed from the native
                        // annotation suffix. Its private editor can now use the
                        // existing draft layer for every point/curve gesture.
                        retain_sketch_scene_=[this,id=workspace_.active_document_id(),
                                identity=active_part->runtime_identity,generation=active_part->session.data_generation(),
                                top_id=document.document_id,top_identity=assembly->runtime_identity,
                                top_generation=assembly->session.data_generation(),path=*active_part_occurrence,
                                sketch_id=active_sketch_id_,limit=part_rollback_->history_limit,
                                publication=viewer_->base_mesh_revision()] {
                            const auto* part=workspace_.open_part(id);const auto* top=workspace_.open_assembly(top_id);
                            return part&&top&&part->runtime_identity==identity&&part->session.data_generation()==generation&&
                                top->runtime_identity==top_identity&&top->session.data_generation()==top_generation&&
                                workspace_.active_document_id()==id&&workspace_.displayed_document_id()==top_id&&
                                workspace_.active_occurrence_path()==path&&active_sketch_id_==sketch_id&&
                                sweep_profile_sketch_draft_&&sweep_profile_sketch_draft_->id==sketch_id&&
                                part_rollback_&&part_rollback_->part_document_id==id&&part_rollback_->instance_path==path&&
                                part_rollback_->history_limit==limit&&viewer_->base_mesh_revision()==publication;
                        };
                    } else {
                        // Unsupported private packets retain the complete,
                        // established rollback presentation.
                        retain_sketch_scene_={};kernel::BodyResult source;
                        source.mesh=sketch_input_mesh(active_part->session);
                        append_mesh(source.mesh,sketch_viewer_mesh(*editing_sketch));
                        publish_mesh(workspace_.build_scene_with_part_override(
                            document.document_id,path,std::move(source)),fit_assembly_view);
                    }
                }
            } else {
                if(ordinary) {
                    auto input=sketch_input_mesh(active_part->session);
                    append_mesh(input,std::move(live_source.mesh));live_source.mesh=std::move(input);
                }
                workspace::Workspace::SceneOverrideOffset offset;
                publish_mesh(workspace_.build_scene_with_part_override(
                    document.document_id,path,std::move(live_source),&offset), fit_assembly_view);
                if(active_fem_body()&&(!properties_dialog_||fem_condition_preview_)) {
                    if(!properties_dialog_&&active_sketch_id_.empty()) {
                        const auto* analysis=show_fem_deformation_?active_fem_deformation():nullptr;
                        if(!analysis&&show_generated_fem_mesh_)analysis=active_generated_fem_mesh();
                        if(analysis)viewer_->set_result_mesh_range({offset.first_triangle,analysis->triangles.size()/3,
                            offset.first_vertex,analysis->vertices.size()});
                    }
                    update_fem_result_presentation();
                }
            }
        } else {
            // Existing root Sketch Properties replaces only its native wire,
            // Origin and dimensions. Reuse the same proven material base and
            // annotation generator as ordinary reference-only Sketch edits.
            const bool sketch_properties_layer=dynamic_cast<SketchPropertiesDialog*>(properties_dialog_)&&
                !sketch_properties_preview_id_.empty()&&current_assembly_annotation_material(workspace_,*viewer_);
            const bool layered=workspace_.active_document_id()==document.document_id&&workspace_.active_occurrence_path().empty()&&
                (!properties_dialog_||sketch_properties_layer)&&active_sketch_id_.empty()&&!derived_copy_assembly_preview_&&
                !construction_parameter_preview_&&(!primitive_origin_preview_mesh_||sketch_properties_layer)&&
                construction_dimension_object_id_.empty()&&visible_local_origin_ids_.empty()&&
                !section_dialog_&&!active_render_body()&&supports_assembly_sketch_layer(document);
            bool published=false;
            if(layered) {
                // Extracting annotations only reads the same native sources.
                // Validate the descendant tree once before this local pass.
                const bool current_material=current_assembly_annotation_material(workspace_,*viewer_);
                auto annotations=current_material?native_annotation_layer():document.construction_viewer_mesh();
                if(!current_material)append_mesh(annotations,active_assembly_display(document,true));
                phase("Assembly authored annotation preparation");
                if(!current_material) {
                    auto material=document;
                    material.sketches.clear();material.sketch_containers.clear();material.constructions.clear();material.cuts.clear();
                    std::erase_if(material.history_order,[](const auto& entry) {
                        return entry.kind!=assembly::AssemblyDocument::HistoryKind::Component;
                    });
                    material.history_cursor=material.history_order.size();
                    auto descendants=capture_descendant_annotation_sources(workspace_,document,assembly->path,true);
                    auto descendant_annotations=descendant_annotation_delta(workspace_,descendants,document,assembly->path);
                    // Appearance path discovery already assembled this exact
                    // generation. With no local annotations, clearing the
                    // annotation definitions above changes no scene input.
                    // Consume that packet once instead of flattening all
                    // component geometry a second time. Descendant annotations
                    // are split by the same native ownership path below.
                    const bool reuse_appearance_material=appearance_scene &&
                        assembly->session.data_generation()==appearance_generation &&
                        document.sketches.empty()&&document.sketch_containers.empty()&&
                        document.constructions.empty()&&document.cuts.empty();
                    auto base=reuse_appearance_material?std::move(*appearance_scene):material.build_scene();
                    if(reuse_appearance_material) {
                        appearance_scene.reset();
                        viewer_->setProperty("appearanceMaterialReuseCount",
                            viewer_->property("appearanceMaterialReuseCount").toULongLong()+1);
                    }
                    // build_scene completed all object bounds for this exact
                    // packet. Splitting off authored annotations or adding a
                    // command overlay requires the regular frame pass.
                    const bool complete_frames=!properties_dialog_&&!sketch_external_reference_active_&&
                        !sketch_external_intersection_active_&&descendant_annotations.vertices.empty()&&
                        descendant_annotations.triangles.empty()&&assembly_annotation_owners(descendant_annotations).empty();
                    if(!complete_frames)remove_assembly_annotations(base,descendant_annotations);
                    publish_mesh(std::move(base),fit_assembly_view,complete_frames);
                    // No replaceable suffix is needed in a transient placement
                    // frame with no authored annotations. The next ordinary
                    // publication still initializes the normal annotation layer.
                    published=staging_component&&complete_frames&&reuse_appearance_material&&
                        empty_annotation_layer(annotations)&&empty_annotation_layer(descendant_annotations);
                    if(!published)mark_assembly_annotation_material(workspace_,*viewer_,std::move(descendants));
                    phase("Assembly annotation material reference split");
                    append_mesh(annotations,std::move(descendant_annotations));
                }
                if(!published&&viewer_->set_scene_annotation_mesh(std::move(annotations))) {
                    phase("Assembly annotation wire/index update");
                    if(fit_assembly_view)viewer_->fit_all();
                    if(!prepare_assembly_annotation_references(workspace_,*viewer_))
                        viewer_->setProperty("preparedAssemblyReferences",QVariant{});
                    mark_assembly_reference_scene();published=true;
                    phase("Assembly annotation exact-reference preparation");
                    viewer_->setProperty("assemblySketchLayerPublicationCount",viewer_->property("assemblySketchLayerPublicationCount").toULongLong()+1);
                }
            }
            if(!published) {
                auto display = active_assembly_display(document);
                if(section_dialog_&&sweep_profile_sketch_draft_)append_mesh(display,sketch_viewer_mesh(*sweep_profile_sketch_draft_));
                publish_mesh(std::move(display), fit_assembly_view);
            }
        }
    }
    phase("Assembly display preparation and publication");
    state_->setText(document.components.empty()
        ? has_insertable_component()
            ? tr("Nová sestava: zvolte Vložit otevřený dokument.")
            : tr("Nová sestava: nejprve vytvořte a vypočtěte Part, potom jej zde vložte.")
        : tr("Zobrazená sestava: %1\nAktivní dokument: %2")
            .arg(QString::fromStdString(document.name),
                 active_part ? model_label(*active_part) : model_label(editing_assembly ? *editing_assembly : *assembly)));
    rebuild_insert_menu();
    // A component may be selected from disk even when no other source
    // document is currently open, matching the Python insertion workflow.
    insert_action_->setEnabled(true);
    regenerate_action_->setEnabled(true);
    save_action_->setEnabled(true);
    save_as_action_->setEnabled(true);
    close_document_action_->setEnabled(true);
    regenerate_document_action_->setEnabled(true);
    shaft_thread_action_->setEnabled(active_part != nullptr && !active_part->session.document().history.empty());
    thread_action_->setEnabled(active_part != nullptr &&
        !active_part->session.document().history.empty());
    holes_action_->setEnabled(active_part != nullptr &&
        !active_part->session.document().history.empty());
    drill_point_action_->setEnabled(active_part != nullptr &&
        !active_part->session.document().history.empty());
    fillet_action_->setEnabled(active_part != nullptr &&
        !active_part->session.document().history.empty());
    chamfer_action_->setEnabled(active_part != nullptr &&
        !active_part->session.document().history.empty());
    shell_action_->setEnabled(active_part != nullptr &&
        !active_part->session.document().history.empty());
    infill_action_->setEnabled(shell_action_->isEnabled());
    const bool supports_constructions = active_part != nullptr ||
        workspace_.open_assembly(workspace_.active_document_id()) != nullptr;
    construction_point_action_->setEnabled(supports_constructions);
    curve_3d_action_->setEnabled(supports_constructions);
    sweep_3d_action_->setEnabled(active_part != nullptr);
    helical_curve_action_->setEnabled(active_part != nullptr);
    helical_sweep_action_->setEnabled(active_part != nullptr);
    {const auto* body=active_part?active_part->session.document().body_history.find(active_part->session.document().body_history.active_body_id()):nullptr;
     loft_action_->setEnabled(body&&!body->derived_copy&&!properties_dialog_&&active_sketch_id_.empty());}
    sweep2d_action_->setEnabled(active_part != nullptr);
    construction_axis_action_->setEnabled(supports_constructions);
    construction_plane_action_->setEnabled(supports_constructions);
    const bool active_assembly_owner =
        workspace_.open_assembly(workspace_.active_document_id()) != nullptr;
    const bool profile_feature_owner = active_part != nullptr || active_assembly_owner;
    extrusion_action_->setEnabled(active_part != nullptr);
    if(auto* feature=findChild<QAction*>("featurePrototypeAction"))feature->setEnabled(profile_feature_owner);
    revolution_action_->setEnabled(active_part != nullptr);
    for(int i=0;i<6;++i)
        if(auto* shortcut=findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i)))
            shortcut->setEnabled(profile_feature_owner&&(i<4||active_part));
    sketch_action_->setEnabled(active_part != nullptr || active_assembly_owner);
    const bool has_active_part_sketch =
        (active_part != nullptr || active_assembly_owner) &&
        !active_sketch_id_.empty();
    sketch_normal_view_action_->setEnabled(has_active_part_sketch);
    sketch_flip_view_action_->setEnabled(has_active_part_sketch);
    sketch_rotate_view_action_->setEnabled(has_active_part_sketch);
    sketch_external_reference_action_->setEnabled(has_active_part_sketch);
    sketch_external_profile_action_->setEnabled(has_active_part_sketch);
    sketch_intersection_reference_action_->setEnabled(has_active_part_sketch);
    sketch_intersection_profile_action_->setEnabled(has_active_part_sketch);
    sketch_point_action_->setEnabled(has_active_part_sketch);
    sketch_construction_action_->setEnabled(has_active_part_sketch);
    sketch_segment_action_->setEnabled(has_active_part_sketch);
    sketch_common_tangent_action_->setEnabled(has_active_part_sketch);
    sketch_polyline_action_->setEnabled(has_active_part_sketch);
    sketch_rectangle_action_->setEnabled(has_active_part_sketch);
    sketch_slot_action_->setEnabled(has_active_part_sketch);
    sketch_polygon_action_->setEnabled(has_active_part_sketch);
    sketch_trim_action_->setEnabled(has_active_part_sketch);
    sketch_mirror_action_->setEnabled(
        has_active_part_sketch && !sketch_mirror_active_);
    sketch_offset_action_->setEnabled(has_active_part_sketch && !properties_dialog_);
    sketch_circle_action_->setEnabled(has_active_part_sketch);
    sketch_arc_action_->setEnabled(has_active_part_sketch);
    sketch_three_point_arc_action_->setEnabled(has_active_part_sketch);
    sketch_ellipse_action_->setEnabled(has_active_part_sketch);
    sketch_elliptical_arc_action_->setEnabled(has_active_part_sketch);
    sketch_bspline_action_->setEnabled(has_active_part_sketch);
    sketch_interpolating_spline_action_->setEnabled(has_active_part_sketch);
    sketch_equation_action_->setEnabled(has_active_part_sketch);
    sketch_text_action_->setEnabled(has_active_part_sketch);
    symbol_action_->setEnabled(!properties_dialog_);
    append_model_symbols_to_tree();
    sketch_constraints_action_->setEnabled(has_active_part_sketch);
    sketch_dimensions_action_->setEnabled(has_active_part_sketch);
    const bool has_segment = has_active_part_sketch &&
        !selected_sketch_segment_id_.empty();
    sketch_horizontal_action_->setEnabled(has_active_part_sketch);
    sketch_vertical_action_->setEnabled(has_active_part_sketch);
    sketch_coincident_action_->setEnabled(has_active_part_sketch);
    sketch_midpoint_action_->setEnabled(has_active_part_sketch);
    sketch_symmetric_action_->setEnabled(has_active_part_sketch);
    sketch_concentric_action_->setEnabled(has_active_part_sketch);
    sketch_tangent_action_->setEnabled(has_active_part_sketch);
    sketch_parallel_action_->setEnabled(has_active_part_sketch);
    sketch_perpendicular_action_->setEnabled(has_active_part_sketch);
    sketch_equal_length_action_->setEnabled(has_active_part_sketch);
    sketch_dimension_action_->setEnabled(has_active_part_sketch);
    sketch_universal_dimension_action_->setEnabled(has_active_part_sketch);
    sketch_dimension_x_action_->setEnabled(has_active_part_sketch);
    sketch_dimension_y_action_->setEnabled(has_active_part_sketch);
    sketch_point_line_dimension_action_->setEnabled(has_active_part_sketch);
    sketch_symmetric_dimension_action_->setEnabled(has_active_part_sketch);
    sketch_three_point_angle_dimension_action_->setEnabled(has_active_part_sketch);
    sketch_angle_dimension_action_->setEnabled(has_active_part_sketch);
    sketch_radius_dimension_action_->setEnabled(has_active_part_sketch &&
        (!selected_sketch_circle_id_.empty() || !selected_sketch_arc_id_.empty()));
    sketch_diameter_dimension_action_->setEnabled(has_active_part_sketch &&
        (!selected_sketch_circle_id_.empty() || !selected_sketch_arc_id_.empty()));
    sketch_ellipse_major_dimension_action_->setEnabled(has_active_part_sketch &&
        !selected_sketch_ellipse_id_.empty());
    sketch_ellipse_minor_dimension_action_->setEnabled(has_active_part_sketch &&
        !selected_sketch_ellipse_id_.empty());
    sketch_ellipse_rotation_dimension_action_->setEnabled(has_active_part_sketch &&
        !selected_sketch_ellipse_id_.empty());
    sketch_fix_point_action_->setEnabled(has_active_part_sketch &&
        !selected_sketch_point_id_.empty());
    finish_sketch_action_->setEnabled(has_active_part_sketch);
    regenerate_part_action_->setEnabled(active_part != nullptr);
    if (active_part != nullptr) {
        undo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Undo));
        redo_action_->setEnabled(workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Redo));
    } else {
        const auto* active_assembly =
            workspace_.open_assembly(workspace_.active_document_id());
        undo_action_->setEnabled(active_assembly != nullptr &&
                                 workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Undo));
        redo_action_->setEnabled(active_assembly != nullptr &&
                                 workspace::can_step_document_history(workspace_,workspace_.active_document_id(),workspace::HistoryDirection::Redo));
    }
    update_application_actions();
    rebuild_application_toolbar();

    if (edge_treatment_selection_) {
        // set_mesh() rebuilds the common candidate stream. Restore the exact
        // active edge command and regenerate its analytical wire from the
        // newly displayed rollback/input body, never from stale final output.
        refresh_edge_treatment_selection_ui();
    }
    if (shell_dialog_ != nullptr) {
        refresh_shell_selection_ui();
    }
    // An Up-to combo change publishes a live extrusion preview immediately.
    // That refresh rebuilds the ordinary Part/Assembly selection contract and
    // set_selection_contract() clears the command-local candidate filter.
    // Restore the active Up-to command last, after every mesh/toolbar refresh,
    // so global Selection state and preview updates can never disable its
    // Face/Plane hover.
    if (extrusion_target_dialog_ != nullptr) {
        apply_extrusion_target_selection_contract();
    }
    if(sketch_universal_dimension_active_&&!active_sketch_id_.empty())
        set_sketch_universal_dimension_contract();
    // Keep inspection visual only: confirming the container here would
    // suppress subsequent dimension hover and inline editing.
    publish_parameter_inspection(
        active_part != nullptr ? resolve_active_occurrence(
            active_part->session.document().document_id).value_or(std::string{}) : std::string{});
    configure_sketch_box_selection(has_active_part_sketch);
    update_section_ui();
    update_measurement_ui();
    update_family_selection();
    schedule_background_physical_analysis();
    inspect_mechanism_selection();
    phase("Assembly actions and inspection");
}

} // namespace zima::app
