#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/sweep_operations.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/solid_state_reference_views.hpp>
#include "workspace_internal.hpp"
#include "../parameter_value_labels.hpp"
#include "../retire_reference_geometry.hpp"
#include "../assembly_scene_reference.hpp"
#include <QScopedValueRollback>
#include "../construction_constraint_inputs.hpp"
#include <zima/assembly/scene_reference_geometry.hpp>
#include <zima/kernel/exact_surface.hpp>
#include <QElapsedTimer>
#include <cstdio>

namespace zima::app {
using namespace workspace_detail;

struct ConstructionReferencePrefix {
    std::array<std::size_t,6> counts{};
    std::array<const void*,6> storage{};
    kernel::Vec3 origin,rotation;
    static auto sizes(const kernel::ViewerReferenceGeometry& g) {
        return std::array<std::size_t,6>{g.vertices.size(),g.triangles.size(),g.triangle_references.size(),g.edges.size(),g.points.size(),g.axes.size()};
    }
    static auto data(const kernel::ViewerReferenceGeometry& g) {
        return std::array<const void*,6>{g.vertices.data(),g.triangles.data(),g.triangle_references.storage_identity(),g.edges.data(),g.points.data(),g.axes.data()};
    }
    bool matches(const kernel::ViewerReferenceGeometry& g) const {
        if(storage!=data(g))return false;
        const auto current=sizes(g);
        for(std::size_t i=0;i<counts.size();++i)if(current[i]<counts[i])return false;
        return true;
    }
    void truncate(kernel::ViewerReferenceGeometry& g) const {
        g.vertices.resize(counts[0]);g.triangles.resize(counts[1]);g.triangle_references.resize(counts[2]);
        g.edges.resize(counts[3]);g.points.resize(counts[4]);g.axes.resize(counts[5]);
    }
};
struct CurvePointReferenceCache {
    kernel::ViewerReferenceGeometry geometry;
    std::optional<ConstructionReferencePrefix> prefix;
    std::function<bool()> current;
    ~CurvePointReferenceCache() { retire_reference_geometry(std::move(geometry)); }
};
}
Q_DECLARE_METATYPE(std::shared_ptr<zima::app::CurvePointReferenceCache>)
namespace zima::app {
namespace {
kernel::ViewerReferenceGeometry construction_draft_inputs(
        const document::ConstructionObject& object,const kernel::ViewerReferenceGeometry& geometry) {
    std::vector<document::ConstructionReference> references;
    append_construction_constraint_references(references,object);
    if(references.empty())return {};
    return document::PlacementReferenceGeometryIndex(geometry,references).select(references);
}
}

void AssemblyWorkspaceWindow::show_construction_properties(
    zima::document::ConstructionKind kind, std::string object_id) {
    if(!enter_property_context(object_id))return;
    if (properties_dialog_ != nullptr) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
    if (part == nullptr && assembly == nullptr) return;
    if (part && kind == zima::document::ConstructionKind::Curve3D) {
        show_sweep3d_properties(object_id, true);
        return;
    }
    const auto* edited = object_id.empty() ? nullptr : part != nullptr
        ? part->session.document().find_construction(object_id)
        : assembly->session.document().find_construction(object_id);
    if (!object_id.empty() && (edited == nullptr || edited->kind != kind)) return;
    const bool edit_mode = edited != nullptr;
    std::function<bool()> retain_creation_scene;
    const bool complete_input=assembly
        ? assembly->session.document().effective_history_cursor()==assembly->session.document().complete_history_order().size()
        : part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;});
    if ((!edit_mode || (assembly&&kind==document::ConstructionKind::Point&&
                edited->parent_construction_id.empty()&&!edited->suppressed&&
                current_assembly_reference_scene(workspace_,*viewer_,workspace_.active_document_id()))) &&
            complete_input && active_sketch_id_.empty() && visible_local_origin_ids_.empty() &&
            // Tree Properties sets the requested ID before opening the dialog.
            // That pending selection is not an inspection on the stamped input.
            (construction_dimension_object_id_.empty() || (edit_mode && assembly &&
                kind==document::ConstructionKind::Point && construction_dimension_object_id_==object_id)) &&
            has_only_native_assembly_dimensions(*viewer_) && !assembly_cut_rollback_ && !part_rollback_ &&
            !construction_parameter_preview_) {
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    }
    auto initial = edit_mode ? *edited
        : zima::document::PartDocument::create_construction(kind);
    if (!edit_mode) {
        const auto prefix = kind == zima::document::ConstructionKind::Point ? tr("Bod")
            : kind == zima::document::ConstructionKind::Curve3D ? tr("3D křivka")
            : kind == zima::document::ConstructionKind::Axis ? tr("Osa") : tr("Rovina");
        initial.name = part != nullptr
            ? part->session.document().next_numbered_name(prefix.toStdString(),initial.id)
            : assembly->session.document().feature_document().next_numbered_name(
                prefix.toStdString(),initial.id);
    }
    const std::string document_id = workspace_.active_document_id();
    const int decimal_places = part != nullptr
        ? document_decimal_places(part->session.document())
        : document_decimal_places(assembly->session.document());
    auto* dialog = new ConstructionPropertiesDialog(
        initial, edit_mode,
        [this, document_id, edit_mode](zima::document::ConstructionObject committed) {
            static_cast<void>(workspace::commit_construction(workspace_, document_id,
                std::move(committed), edit_mode ? workspace::ConstructionEditMode::Replace
                                                : workspace::ConstructionEditMode::Create));
        }, this, decimal_places);
    const auto axis_candidate = [this,dialog,document_id](const zima::viewer::ViewerCandidate& candidate)
        -> std::optional<zima::document::ConstructionReference> {
        using Kind=zima::viewer::CandidateKind;
        if(candidate.kind!=Kind::Face && candidate.kind!=Kind::Plane && candidate.kind!=Kind::Vertex)return {};
        if(!placement_reference_candidate_has_stable_geometry(candidate))return {};
        auto local_path=candidate.instance_path;
        try {
            auto path=zima::assembly::InstancePath::decode(local_path);
            const auto prefix=zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
            if(path.occurrence_ids.size()<prefix.occurrence_ids.size() ||
                !std::equal(prefix.occurrence_ids.begin(),prefix.occurrence_ids.end(),path.occurrence_ids.begin()))return {};
            path.occurrence_ids.erase(path.occurrence_ids.begin(),path.occurrence_ids.begin()+prefix.occurrence_ids.size());
            local_path=path.encoded();
        }catch(const std::invalid_argument&){return {};}
        if(const auto* part=workspace_.open_part(document_id)) {
            if(!local_path.empty())return {};
            const auto& doc=part->session.document();
            const auto edited=std::ranges::find(doc.history_order,dialog->construction_id(),&zima::document::PartHistoryEntry::id);
            if(edited!=doc.history_order.end())for(auto it=edited;it!=doc.history_order.end();++it)
                if(const auto* feature=doc.find_container(it->id);feature &&
                    (candidate.owner_id==feature->id||candidate.owner_id==feature->feature_id||candidate.owner_id==feature->container_origin.id))return {};
        }
        if(!placement_reference_exists(candidate,construction_reference_geometry_,local_path))return {};
        const auto value=dialog->pending_value();
        if(candidate.owner_id==value.entity_id || candidate.owner_id==value.container_origin.id)return {};
        // Do not offer later construction geometry as an upstream end target.
        const auto allowed=[&](const auto& doc) {
            bool after=false;
            for(const auto& object:doc.constructions) {
                after=after||object.id==value.id;
                if(after && (candidate.owner_id==object.entity_id||candidate.owner_id==object.container_origin.id))return false;
            }
            return true;
        };
        if(local_path.empty()) {
            if(const auto* part=workspace_.open_part(document_id);part&&!allowed(part->session.document()))return {};
            if(const auto* assembly=workspace_.open_assembly(document_id);assembly&&!allowed(assembly->session.document()))return {};
        }
        return zima::document::ConstructionReference{local_path,candidate.owner_id,candidate.semantic_key};
    };
    const auto axis_selection = [this,dialog,axis_candidate] {
        if(!dialog->active_axis_target()) {
            feature_reference_pick_={};feature_reference_end_={};
            viewer_->set_original_face_selection(false);
            if(!pending_construction_reference_index_)set_construction_properties_dimension_selection();
            return;
        }
        pending_construction_reference_index_.reset();construction_reference_auto_advance_=false;
        tree_->setProperty("commandSelectionActive",true);
        viewer_->set_original_face_selection(true);
        viewer_->set_selection_contract({zima::viewer::CandidateKind::Face,zima::viewer::CandidateKind::Plane,zima::viewer::CandidateKind::Vertex});
        viewer_->set_candidate_filter([axis_candidate](const auto& candidate){return axis_candidate(candidate).has_value();});
        feature_reference_pick_=[this,dialog,axis_candidate](const auto& candidate){
            if(const auto ref=axis_candidate(candidate)){dialog->set_axis_target(*ref);viewer_->clear_selection();}
        };
        feature_reference_end_=[dialog]{dialog->end_axis_target_entry();};
    };
    if(kind==zima::document::ConstructionKind::Axis)dialog->axis_target_changed=axis_selection;
    dialog->set_reference_request_callback(
        [this](std::size_t index) { start_construction_reference_selection(index); });
    if (kind == zima::document::ConstructionKind::Curve3D) {
        dialog->set_curve_point_edit_request_callback(
            [this, dialog](std::optional<std::size_t> index) {
                show_curve_point_properties(dialog, index);
            });
    }
    if (kind == zima::document::ConstructionKind::Curve3D) {
        dialog->set_curve_axis_request_callback(
            [this, dialog](std::size_t index) {
                start_curve_axis_selection(dialog, index);
            });
        dialog->set_curve_axis_cycle_callback([this, dialog] {
            if (curve_axis_dialog_ != dialog) return;
            pending_curve_axis_index_.reset();
            curve_axis_dialog_ = nullptr;
            viewer_->clear_selection();
            set_construction_properties_dimension_selection();
            state_->setText(tr(
                "Nastavení směru bodu 3D křivky bylo změněno."));
        });
    }

    dialog->set_reference_highlights_changed_callback([this, dialog] {
        viewer_->set_constraint_reference_highlights(
            {}, highlighted_reference_edge_keys(*dialog));
    });
    construction_reference_dialog_ = dialog;
    auto plane_drag_baseline = std::make_shared<double>(initial.offset);
    auto plane_drag_back = std::make_shared<bool>(initial.orientation_back);
    if (kind == zima::document::ConstructionKind::Plane) {
        viewer_->set_extent_manipulator_callbacks(
            [dialog, plane_drag_baseline, plane_drag_back](const std::string&) {
                *plane_drag_baseline = dialog->plane_offset();
                *plane_drag_back = dialog->orientation_back();
            },
            [dialog, plane_drag_baseline, plane_drag_back](const std::string& key,
                    double coordinate) {
                if (key == "plane_offset") {
                    const double signed_offset =
                        *plane_drag_baseline + coordinate;
                    dialog->set_plane_offset_and_orientation(
                        std::abs(signed_offset),
                        signed_offset < 0.0
                            ? !*plane_drag_back : *plane_drag_back);
                }
            }, [] {});
    }
    // A Point draft (and its cancellation) consumes the same published
    // Assembly as tab navigation. Refreshing dependencies here can replace
    // the input on the very first preview after opening a document. Only
    // borrow a stamped root packet. OK or a new publication invalidates it.
    const auto refresh_construction=[this,kind,document_id](const std::function<bool()>& retain,bool overlay) {
        const bool published_point=kind==document::ConstructionKind::Point && retain && retain() &&
            current_assembly_reference_scene(workspace_,*viewer_,document_id);
        QScopedValueRollback guard(cached_document_navigation_,cached_document_navigation_||published_point);
        refresh_scene({},true,retain,{},overlay);
    };
    dialog->set_preview_callback(
        [this, document_id, edit_mode, initial, dialog, axis_selection, retain_creation_scene, refresh_construction,
                point_references_ready=false,parent_prefix=std::optional<ConstructionReferencePrefix>{}](zima::document::ConstructionObject preview) mutable {
            QElapsedTimer preview_timer;preview_timer.start();
            const std::set<std::string> preview_owners{
                preview.entity_id, preview.container_origin.id};
            zima::kernel::ViewerMesh mesh;
            zima::kernel::ViewerReferenceGeometry reference_geometry;
            zima::kernel::Vec3 resolved_origin = preview.origin;
            zima::kernel::Vec3 resolved_entity_origin = preview.entity_origin;
            zima::kernel::Vec3 resolved_direction = preview.direction;
            zima::kernel::Vec3 resolved_rotation = preview.rotation_base;
            zima::kernel::Vec3 resolved_final_rotation = preview.rotation;
            bool resolved_reference_valid = preview.reference_valid;
            bool resolved_orientation_inherited =
                preview.orientation_inherited_from_reference;
            // An unchanged existing Point has the same exact input and output.
            // Any edit uses the established full preview path, including its
            // dependent references and downstream construction resolution.
            const bool unchanged_point=!edit_mode||preview==initial;
            // Curve children require the complete construction resolver. A
            // new Curve can consume the already resolved upstream packet, but
            // must reacquire it after a child editor used the shared local
            // reference field for that child's coordinate system.
            const bool new_curve=!edit_mode&&preview.kind==document::ConstructionKind::Curve3D;
            const bool reusable_reference_draft=preview.kind!=document::ConstructionKind::Curve3D;
            const bool reuse_point_references=point_references_ready &&
                unchanged_point && retain_creation_scene && retain_creation_scene() &&
                reusable_reference_draft && preview.parent_construction_id.empty();
            const auto* published_references=(!point_references_ready||new_curve) &&
                unchanged_point && retain_creation_scene && retain_creation_scene() &&
                workspace_.open_assembly(document_id)
                ? prepared_active_assembly_references(workspace_,*viewer_,document_id):nullptr;
            const bool reuse_published_references=published_references!=nullptr;
            const bool retain_parent_references=new_curve&&reuse_published_references&&parent_prefix&&
                parent_prefix->matches(construction_reference_geometry_);
            std::optional<kernel::ViewerReferenceGeometry> placement_geometry;
            if(reuse_point_references) {
                // This draft has no authored child geometry to resolve. All
                // mathematical inputs are its exact placement supports.
                if(preview.references.empty())placement_geometry.emplace();
                else placement_geometry=document::PlacementReferenceGeometryIndex(
                    construction_reference_geometry_,preview.references).select(preview.references);
            }
            if(new_curve&&reuse_published_references)
                placement_geometry=construction_draft_inputs(preview,*published_references);
            if (reuse_point_references || reuse_published_references) {
                // This new Point is after every stored input. Its own edits
                // cannot change the already resolved, private upstream packet.
                // Use the ordinary single-object solver; no placement math or
                // reference selection rules are specialized here.
                if(reuse_published_references&&!retain_parent_references)
                    reference_geometry=*published_references;
                if(new_curve&&reuse_published_references) {
                    document::PartDocument carrier;
                    carrier.document_id=document_id;carrier.constructions.push_back(preview);
                    carrier.resolve_constructions(*placement_geometry);
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_DRAFT_ORACLE")) {
                        auto complete=workspace_.open_assembly(document_id)->session.document();
                        complete.constructions.push_back(preview);complete.resolve_constructions();
                        if(*complete.find_construction(preview.id)!=carrier.constructions.front()) {
                            viewer_->setProperty("curveDraftOracleFailure",true);
                            throw std::runtime_error("Retained Curve inputs differ from complete Assembly resolution");
                        }
                        viewer_->setProperty("curveDraftOracleComparisonCount",viewer_->property("curveDraftOracleComparisonCount").toULongLong()+1);
                    }
                    preview=std::move(carrier.constructions.front());
                }else static_cast<void>(document::resolve_construction(preview,
                    reuse_published_references?*published_references:*placement_geometry));
                resolved_origin=preview.origin;resolved_entity_origin=preview.entity_origin;
                resolved_direction=preview.direction;resolved_rotation=preview.rotation_base;
                resolved_final_rotation=preview.rotation;resolved_reference_valid=preview.reference_valid;
                resolved_orientation_inherited=preview.orientation_inherited_from_reference;
                construction_parameter_preview_=preview;
            } else if (const auto* source = workspace_.open_part(document_id)) {
                auto next = source->session.document();
                if (edit_mode) {
                    if (auto* target = next.find_construction(preview.id)) {
                        *target = preview;
                    }
                } else {
                    next.insert_history_entry(zima::document::PartHistoryKind::Construction, preview.id);
                    next.constructions.push_back(preview);
                }
                const auto& calculated = source->session.calculated_boundaries();
                reference_geometry =
                    construction_reference_source_geometry(calculated);
                next.resolve_constructions(reference_geometry);
                if (const auto* resolved = next.find_construction(preview.id)) {
                    resolved_origin = resolved->origin;
                    resolved_entity_origin = resolved->entity_origin;
                    resolved_direction = resolved->direction;
                    resolved_rotation = resolved->rotation_base;
                    resolved_final_rotation = resolved->rotation;
                    resolved_reference_valid = resolved->reference_valid;
                    resolved_orientation_inherited =
                        resolved->orientation_inherited_from_reference;
                    construction_parameter_preview_ = *resolved;
                }
                {
                    // Origin's own on-screen size (document and container
                    // alike) is now a fixed constant independent of the
                    // scene/model size -- see kDocumentOriginPlaneSize's
                    // comment in part_document.cpp. `construction_viewer_mesh`
                    // still accepts a scene_size parameter for source
                    // compatibility, but it is unused; pass 0.0.
                    mesh = next.construction_viewer_mesh(preview.id);
                }
                append_reference_geometry(reference_geometry,
                    next.origin_viewer_mesh().original_references);
                append_reference_geometry(reference_geometry,
                    next.construction_viewer_mesh().original_references);
                append_reference_geometry(reference_geometry,
                    next.history_origin_reference_geometry_before(preview.id));
                append_reference_geometry(reference_geometry,
                    next.sketch_placement_reference_geometry(preview.id));
                reference_geometry = next.construction_reference_geometry_for(
                    preview.id, std::move(reference_geometry));
            } else if (const auto* source = workspace_.open_assembly(document_id)) {
                auto next = source->session.document();
                if (edit_mode) {
                    if (auto* target = next.find_construction(preview.id)) {
                        *target = preview;
                    }
                } else {
                    next.constructions.push_back(preview);
                }
                next.resolve_constructions();
                if (const auto* resolved = next.find_construction(preview.id)) {
                    resolved_origin = resolved->origin;
                    resolved_entity_origin = resolved->entity_origin;
                    resolved_direction = resolved->direction;
                    resolved_rotation = resolved->rotation_base;
                    resolved_final_rotation = resolved->rotation;
                    resolved_reference_valid = resolved->reference_valid;
                    resolved_orientation_inherited =
                        resolved->orientation_inherited_from_reference;
                    construction_parameter_preview_ = *resolved;
                }
                mesh = next.construction_viewer_mesh(preview.id);
                reference_geometry = next.build_drawing_scene().original_references;
            }
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Construction preview resolve and references: %.3f ms\n",preview_timer.nsecsElapsed()/1e6);
            preview_timer.restart();
            if (!reuse_point_references&&!retain_parent_references) {
                point_references_ready=retain_creation_scene && retain_creation_scene() &&
                    reusable_reference_draft && preview.parent_construction_id.empty();
                if(point_references_ready && !reuse_published_references) {
                    const auto own=[&](const auto& reference) {
                        return reference.instance_path.empty() &&
                            (reference.owner_id==preview.id || preview_owners.contains(reference.owner_id));
                    };
                    for(auto& face:reference_geometry.triangle_references)if(own(face))face={};
                    std::erase_if(reference_geometry.edges,[&](const auto& item){return own(item.reference);});
                    std::erase_if(reference_geometry.points,[&](const auto& item){return own(item.reference);});
                    std::erase_if(reference_geometry.axes,[&](const auto& item){return own(item.reference);});
                }
                construction_reference_geometry_ = std::move(reference_geometry);
            }
            if(new_curve&&reuse_published_references)parent_prefix=ConstructionReferencePrefix{
                ConstructionReferencePrefix::sizes(construction_reference_geometry_),ConstructionReferencePrefix::data(construction_reference_geometry_)};
            else parent_prefix.reset();
            const ScopedConstructionConstraintInputs widget_inputs(dialog,
                new_curve&&reuse_published_references&&placement_geometry?&*placement_geometry:nullptr);
            if (construction_reference_dialog_ != nullptr) {
                const auto& constraint_geometry=placement_geometry?*placement_geometry:construction_reference_geometry_;
                const auto constraint_state =
                    zima::document::point_constraint_state(
                        preview.references, constraint_geometry, resolved_origin);
                construction_translation_dof_ = constraint_state.remaining_dof;
                construction_reference_dialog_->set_translation_constraint_state(
                    constraint_state, resolved_origin);
                auto rotation_state =
                    zima::document::orientation_constraint_state(
                        preview.references, constraint_geometry, true,
                        resolved_origin);
                if (construction_shortcut_satisfied(
                        preview.kind, preview.references, constraint_geometry)) {
                    rotation_state.remaining_dof = 0;
                    rotation_state.constrained_axes = {true, true, true};
                }
                if (resolved_orientation_inherited) {
                    rotation_state.remaining_dof = 0;
                    rotation_state.constrained_axes = {true, true, true};
                }
                construction_rotation_dof_ = rotation_state.remaining_dof;
                construction_reference_dialog_->set_rotation_constraint_state(
                    rotation_state);
                const bool has_orientation_references = std::any_of(
                    preview.references.begin(), preview.references.end(),
                    [](const auto& reference) {
                        return reference.orientation_drives_rotation;
                    }) || resolved_orientation_inherited;
                construction_reference_dialog_->set_orientation_base_rotation(
                    has_orientation_references
                        ? resolved_rotation : preview.absolute_rotation,
                    has_orientation_references);
                construction_reference_dialog_->set_resolved_rotation(
                    resolved_final_rotation, resolved_reference_valid);
                construction_reference_dialog_->set_orientation_inherited_from_reference(
                    resolved_orientation_inherited);
            }
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Construction preview constraint widgets: %.3f ms\n",preview_timer.nsecsElapsed()/1e6);
            preview_timer.restart();
            const bool overlay = unchanged_point && retain_creation_scene && retain_creation_scene() &&
                construction_parameter_preview_ && construction_parameter_preview_->parent_construction_id.empty();
            if (overlay) {
                // Only this new reference object belongs to the draft. Existing construction
                // geometry and all exact selection inputs remain in the base scene.
                document::PartDocument carrier;
                carrier.document_id=document_id;
                carrier.constructions.push_back(*construction_parameter_preview_);
                mesh=carrier.construction_viewer_mesh(preview.id);
                if(const auto* part=workspace_.open_part(document_id)) {
                    const auto& document=part->session.document();
                    const auto* body=document.body_owner_for_object(preview.id);
                    const auto body_id=body?body->scope.id:document.body_history.active_body_id();
                    if(!body_id.empty())mesh=document.place_body_mesh(std::move(mesh),body_id);
                }
                if(edit_mode) {
                    // Its unchanged marker already belongs to the retained base.
                    // Preview ownership supplies the same highlight there.
                    mesh.points.clear();mesh.original_references.points.clear();
                }
            }
            construction_preview_mesh_ = std::move(mesh);
            construction_dimension_object_id_ = preview.id;
            viewer_->set_feature_preview_owners(preview_owners);
            viewer_->set_transient_edges({});
            preserve_view_on_refresh_ = true;
            if (!overlay && construction_preview_in_overlay_) {
                viewer_->set_transient_context_mesh({});
                viewer_->set_transient_dimensions({});
            }
            construction_preview_in_overlay_=overlay;
            refresh_construction(overlay?retain_creation_scene:std::function<bool()>{},overlay);
            if (overlay && retain_creation_scene()) {
                auto context=*construction_preview_mesh_;
                // refresh_scene uses the ordinary annotation generator for
                // placement/parameter dimensions as well as native wire cues.
                // The construction mesh alone does not contain those values.
                if(!workspace_.open_part(document_id)) {
                    auto dimensions=std::move(context.dimensions);
                    localize_parameter_value_labels(dimensions,[this](const char* label){return tr(label);});
                    viewer_->set_transient_dimensions(std::move(dimensions));
                }
                context.dimensions.clear();
                viewer_->set_transient_context_mesh(std::move(context));
                if(preview.kind==document::ConstructionKind::Curve3D&&
                        !viewer_->set_command_reference_mesh(*construction_preview_mesh_,workspace_.active_occurrence_path())) {
                    construction_preview_in_overlay_=false;
                    viewer_->set_transient_context_mesh({});refresh_scene();
                }
            }
            if(!overlay&&workspace_.open_assembly(document_id)&&preview.kind==document::ConstructionKind::Point) {
                // Assembly's full scene owns the point marker. Consume the
                // shared editing generator for its auxiliary frame as well,
                // including after replacement/numeric edits end scene reuse.
                auto frame=*construction_preview_mesh_;
                frame.vertices.clear();frame.triangles.clear();frame.points.clear();frame.dimensions.clear();
                frame.original_references={};
                std::erase_if(frame.edges,[&](const auto& edge){return edge.reference.owner_id!=preview.container_origin.id||!edge.reference.semantic_key.starts_with("origin:plane:");});
                std::erase_if(frame.axes,[&](const auto& axis){return axis.reference.owner_id!=preview.container_origin.id;});
                viewer_->set_transient_context_mesh(std::move(frame));
            }
            if (dialog->active_axis_target()) axis_selection();
            else if (!pending_construction_reference_index_) {
                tree_->setProperty("commandSelectionActive", false);
                set_construction_properties_dimension_selection();
            }
            if (preview.kind == zima::document::ConstructionKind::Plane) {
                viewer_->set_extent_manipulator(zima::viewer::ExtentManipulator{
                    "plane_offset", {}, resolved_entity_origin,
                    resolved_direction, 0.0, true, true});
            }
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Construction preview presentation: %.3f ms\n",preview_timer.nsecsElapsed()/1e6);
        });
    viewer_->set_editing_origin_visible(true);
    properties_dialog_ = dialog;
    track_tree_edit(dialog);

    connect(dialog, &QObject::destroyed, this, [this, retain_creation_scene, refresh_construction] {
        feature_reference_pick_={};feature_reference_end_={};
        viewer_->set_original_face_selection(false);
        properties_dialog_ = nullptr;
        construction_reference_dialog_ = nullptr;
        curve_axis_dialog_ = nullptr;
        pending_curve_axis_index_.reset();
        construction_dimension_object_id_.clear();
        construction_preview_mesh_.reset();
        viewer_->set_transient_context_mesh({});
        if (construction_preview_in_overlay_) {
            viewer_->set_transient_context_mesh({});
            viewer_->set_transient_dimensions({});
            construction_preview_in_overlay_=false;
        }
        construction_parameter_preview_.reset();
        auto retired_references=std::exchange(construction_reference_geometry_,{});
        pending_construction_reference_index_.reset();
        construction_reference_auto_advance_ = false;
        tree_->setProperty("commandSelectionActive", false);
        construction_translation_dof_ = 3;
        construction_rotation_dof_ = 3;
        viewer_->set_transient_edges({});
        viewer_->set_extent_manipulator(std::nullopt);
        viewer_->set_extent_manipulator_callbacks({}, {}, {});
        viewer_->set_feature_preview_owners({});
        viewer_->set_editing_origin_visible(false);
        // A construction command installs its own persisted-reference filter.
        // Returning to ordinary Part selection must also remove that filter;
        // restoring only CandidateKind::Container leaves every basic history
        // container unpickable in the View.
        viewer_->set_candidate_filter({});
        viewer_->clear_selection();
        viewer_->set_constraint_reference_highlights({}, {});
        refresh_tabs();
        // Closing the dialog (OK or Cancel) must not re-fit/zoom the camera
        // to the just-committed (or reverted) construction geometry -- an
        // Axis/Plane's real display-size extent is typically much larger
        // than the small Origin preview shown while the dialog was open,
        // and an un-preserved refresh_scene() here would re-fit the camera
        // to it, making the Origin (and everything else) appear to shrink
        // the instant the dialog closes. See the identical guard right
        // before every other refresh_scene() call in this dialog's
        // callbacks above.
        preserve_view_on_refresh_ = true;
        refresh_construction(retain_creation_scene,false);
        retire_reference_geometry(std::move(retired_references));
    });
    dialog->show();
    const auto first = dialog->first_empty_position_index();
    if (first < 3) {
        start_construction_reference_selection(first, true);
    } else {
        tree_->setProperty("commandSelectionActive", false);
        viewer_->clear_selection();
        set_construction_properties_dimension_selection();
    }
}

void AssemblyWorkspaceWindow::start_curve_axis_selection(
    ConstructionPropertiesDialog* curve_dialog, std::size_t point_index) {
    if (curve_dialog == nullptr || properties_dialog_ != curve_dialog) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
    const auto curve = curve_dialog->pending_value();
    if ((part == nullptr && assembly == nullptr) ||
        point_index >= curve.curve_points.size()) return;
    const auto& point = curve.curve_points[point_index];

    // One green reference field owns the common Viewer picker at a time.
    // The Curve dialog may still have its automatic placement row armed when
    // the user clicks a Point's direction-axis field. Leaving that pending
    // row alive makes the next nested Point Properties dialog compete with
    // this axis picker for the same LMB confirmation.
    pending_construction_reference_index_.reset();
    construction_reference_auto_advance_ = false;
    curve_dialog->set_active_reference_index(std::nullopt);

    zima::document::PartDocument next;
    zima::kernel::ViewerReferenceGeometry reference_geometry;
    if (part != nullptr) {
        next = part->session.document();
        reference_geometry = construction_reference_source_geometry(
            part->session.calculated_boundaries());
    } else {
        auto source = assembly->session.document();
        next.document_id = source.document_id;
        next.name = source.name;
        next.constructions = source.constructions;
        source.constructions.clear();
        reference_geometry = source.build_drawing_scene().original_references;
    }
    std::optional<zima::document::HistoryContainer> surface;
    if(general_surface_curve_preview_) {
        surface=general_surface_curve_preview_(curve);
        if(auto* target=next.find_container(surface->id))*target=*surface;
        else {next.insert_history_entry(zima::document::PartHistoryKind::Feature,surface->id);next.history.push_back(*surface);}
    } else if (auto* target = next.find_construction(curve.id)) {
        *target = curve;
    } else {
        next.constructions.push_back(curve);
    }
    if(surface&&!part->session.calculated_boundaries().empty()) {
        const auto views=zima::document::solid_state_reference_views(next,part->session.calculated_boundaries().back(),reference_geometry);
        next.resolve_constructions(std::move(reference_geometry),views);
    }else next.resolve_constructions(std::move(reference_geometry));
    if(surface) {
        const auto* resolved=next.find_container(surface->id);if(!resolved)return;
        zima::document::PartDocument carrier;
        for(const auto& boundary:resolved->general_surface.boundaries)if(boundary.curve&&boundary.curve->id==curve.id)
            carrier.constructions.push_back(zima::document::general_surface_display_curve(*resolved,*boundary.curve));
        construction_preview_mesh_=carrier.construction_viewer_mesh(point.id);
        if(const auto* body=next.body_owner_for_object(surface->id))
            construction_preview_mesh_=next.place_body_mesh(std::move(*construction_preview_mesh_),body->scope.id);
    } else construction_preview_mesh_ = next.construction_viewer_mesh(point.id);
    construction_dimension_object_id_ = point.id;
    curve_axis_dialog_ = curve_dialog;
    pending_curve_axis_index_ = point_index;
    curve_dialog->set_curve_axis_active(point_index);
    viewer_->set_feature_preview_owners(
        {point.entity_id, point.container_origin.id, curve.entity_id});
    preserve_view_on_refresh_ = true;
    refresh_scene();
    viewer_->clear_selection();
    viewer_->set_selection_contract({zima::viewer::CandidateKind::Axis});
    const std::string origin_id = point.container_origin.id;
    viewer_->set_candidate_filter([origin_id](const auto& candidate) {
        return candidate.kind == zima::viewer::CandidateKind::Axis &&
            candidate.geometry ==
                zima::viewer::CandidateGeometry::OriginalReference &&
            candidate.owner_id == origin_id &&
            candidate.semantic_key.starts_with("origin:axis:");
    });
    state_->setText(tr(
        "3D křivka: vyberte osu lokálního počátku bodu. "
        "Pravým tlačítkem v políčku lze směr obrátit."));
}

void AssemblyWorkspaceWindow::accept_curve_axis_reference(
    const zima::viewer::ViewerCandidate& candidate) {
    if (curve_axis_dialog_ == nullptr || !pending_curve_axis_index_) return;
    if (candidate.kind != zima::viewer::CandidateKind::Axis ||
        !candidate.semantic_key.starts_with("origin:axis:")) return;
    using zima::document::Curve3DTangentMode;
    const auto axis = candidate.semantic_key.substr(
        std::string("origin:axis:").size());
    const auto tangent = axis == "x" ? Curve3DTangentMode::PositiveX
        : axis == "y" ? Curve3DTangentMode::PositiveY
        : axis == "z" ? Curve3DTangentMode::PositiveZ
        : Curve3DTangentMode::Automatic;
    if (tangent == Curve3DTangentMode::Automatic) return;
    auto* dialog = curve_axis_dialog_;
    const auto index = *pending_curve_axis_index_;
    pending_curve_axis_index_.reset();
    curve_axis_dialog_ = nullptr;
    dialog->set_curve_axis_active(std::nullopt);
    dialog->set_curve_point_tangent(index, tangent);
    viewer_->clear_selection();
    set_construction_properties_dimension_selection();
    state_->setText(tr("Osa směru bodu 3D křivky byla nastavena."));
}


void AssemblyWorkspaceWindow::show_sweep_profile_sketch(
    ConstructionPropertiesDialog* sweep_dialog,
    std::size_t profile_index) {
    if (sweep_dialog == nullptr || properties_dialog_ != sweep_dialog ||
        sweep_profile_sketch_draft_) return;
    auto pending = sweep_dialog->pending_sweep_value();
    if (pending.feature_kind != zima::document::FeatureKind::Sweep3D ||
        profile_index >= pending.sweep3d.profiles.size()) return;
    try {
        auto sketch = zima::sketcher::Sketch::from_serialized(
            pending.sweep3d.profiles[profile_index].sketch_serialized);
        sketch.owner_container_id = pending.id;
        sketch.validate();
        sweep_profile_sketch_draft_ = std::move(sketch);
    } catch (const std::exception& exception) {
        state_->setText(tr("Profilovou skicu Sweep/Loftu nelze otevřít: %1")
            .arg(QString::fromUtf8(exception.what())));
        return;
    }
    sweep_profile_parent_dialog_ = sweep_dialog;
    sweep_profile_sketch_index_ = profile_index;
    sweep_dialog->hide();
    properties_dialog_ = nullptr;
    construction_reference_dialog_ = nullptr;
    active_sketch_id_ = sweep_profile_sketch_draft_->id;
    selected_sketch_id_ = active_sketch_id_;
    clear_selected_sketch_geometry();
    viewer_->clear_selection();
    tree_->clearSelection();
    preserve_view_on_refresh_ = true;
    refresh_scene();
    align_active_sketch_view();
    state_->setText(tr(
        "Profil Sweep/Loftu: nakreslete uzavřený obrys a zvolte Dokončit skicu."));
}

void AssemblyWorkspaceWindow::show_curve_point_properties(
    ConstructionPropertiesDialog* curve_dialog,
    std::optional<std::size_t> point_index) {
    if (curve_dialog == nullptr || properties_dialog_ != curve_dialog) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
    if (part == nullptr && assembly == nullptr) return;

    // A child Point edits the same private Curve draft. Its full native
    // resolver still owns reference frames; only the unchanged material
    // presentation can be retained across the nested dialog.
    const auto retain_curve_scene=construction_preview_in_overlay_&&!general_surface_curve_preview_
        ?retain_active_assembly_input(workspace_,*viewer_):std::function<bool()>{};
    const auto curve_value = curve_dialog->pending_value();
    const auto* existing = point_index
        ? curve_dialog->curve_point(*point_index) : nullptr;
    if (point_index && existing == nullptr) return;
    auto initial = existing != nullptr ? *existing
        : zima::document::create_owned_point(curve_value.id);
    initial.parent_construction_id = curve_value.id;
    const std::size_t slot = point_index.value_or(curve_value.curve_points.size());
    if (existing == nullptr) {
        initial.curve_tangent =
            zima::document::Curve3DTangentMode::PositiveX;
        initial.curve_tangent_enabled = false;
        initial.name = tr("Bod %1").arg(slot + 1, 3, 10,
            QLatin1Char('0')).toStdString();
    }

    const std::string document_id = workspace_.active_document_id();
    const int decimal_places = part != nullptr
        ? document_decimal_places(part->session.document())
        : document_decimal_places(assembly->session.document());
    auto committed = std::make_shared<bool>(false);
    QPointer<ConstructionPropertiesDialog> parent_guard(curve_dialog);
    auto* point_dialog = new ConstructionPropertiesDialog(
        initial, existing != nullptr,
        [parent_guard, slot, committed](
                zima::document::ConstructionObject point) {
            if (parent_guard == nullptr) return;
            parent_guard->set_curve_point(slot, std::move(point), false);
            *committed = true;
        }, this, decimal_places);
    point_dialog->setProperty("sweepPathPoint", curve_dialog->is_sweep());
    if (curve_dialog->is_sweep())
        point_dialog->setProperty("sweepPathOwner", QString::fromStdString(curve_dialog->construction_id()));

    set_local_origin_selection_mode(false);
    curve_dialog->hide();
    properties_dialog_ = point_dialog;
    construction_reference_dialog_ = point_dialog;
    point_dialog->set_reference_request_callback(
        [this](std::size_t index) {
            start_construction_reference_selection(index);
        });
    point_dialog->set_reference_highlights_changed_callback(
        [this, point_dialog] {
            viewer_->set_constraint_reference_highlights(
                {}, highlighted_reference_edge_keys(*point_dialog));
        });
    // The parent and child own different frames of the same upstream packet.
    // Move the parent's packet aside while the child is active and restore it
    // before resuming the parent, without copying that immutable input again.
    const auto parent_references=assembly&&retain_curve_scene&&retain_curve_scene()&&
            !assembly->session.document().find_construction(curve_value.id)
        ?std::make_shared<kernel::ViewerReferenceGeometry>(std::exchange(construction_reference_geometry_,{}))
        :std::shared_ptr<kernel::ViewerReferenceGeometry>{};
    // Successive children share the same parent frame and immutable upstream
    // publication. Keep the converted prefix with the parent dialog, including
    // through Cancel; each preview replaces the private child/history suffix.
    std::shared_ptr<CurvePointReferenceCache> child_references;
    if(parent_references) {
        child_references=curve_dialog->property("curvePointReferenceCache")
            .value<std::shared_ptr<CurvePointReferenceCache>>();
        if(!child_references) {
            child_references=std::make_shared<CurvePointReferenceCache>();
            curve_dialog->setProperty("curvePointReferenceCache",QVariant::fromValue(child_references));
        }
        if(child_references->current&&child_references->current()&&child_references->prefix&&
                child_references->prefix->matches(child_references->geometry))
            construction_reference_geometry_=std::move(child_references->geometry);
        else {
            retire_reference_geometry(std::exchange(child_references->geometry,{}));
            child_references->prefix.reset();
        }
        child_references->current=retain_curve_scene;
    }
    point_dialog->set_preview_callback(
        [this, document_id, parent_guard, slot, retain_curve_scene, child_references, new_point = existing == nullptr,
                reference_prefix=child_references?child_references->prefix:std::optional<ConstructionReferencePrefix>{}](
                zima::document::ConstructionObject preview) mutable {
            if (parent_guard == nullptr) return;
            auto* source_part = workspace_.open_part(document_id);
            auto* source_assembly = workspace_.open_assembly(document_id);
            if (source_part == nullptr && source_assembly == nullptr) return;

            auto curve_preview = parent_guard->pending_value();
            preview.parent_construction_id = curve_preview.id;
            if (slot < curve_preview.curve_points.size()) {
                curve_preview.curve_points[slot] = preview;
            } else if (slot == curve_preview.curve_points.size()) {
                curve_preview.curve_points.push_back(preview);
            } else {
                return;
            }

            zima::document::PartDocument next;
            zima::kernel::ViewerReferenceGeometry reference_geometry;
            const kernel::ViewerReferenceGeometry* retained_source_references=nullptr;
            bool retained_curve_references=false;
            const bool part_document = source_part != nullptr;
            if (part_document) {
                next = source_part->session.document();
                reference_geometry = construction_reference_source_geometry(
                    source_part->session.calculated_boundaries());
            } else {
                const auto& source = source_assembly->session.document();
                next.document_id = source.document_id;
                next.name = source.name;
                next.constructions = source.constructions;
                if(const auto* prepared=retain_curve_scene&&retain_curve_scene()&&!source.find_construction(curve_preview.id)
                        ?prepared_active_assembly_references(workspace_,*viewer_,document_id):nullptr)
                {
                    retained_source_references=prepared;retained_curve_references=true;
                    // This is a new private Curve after all stored inputs.
                    // Their current geometry is already in the validated
                    // packet; resolve only the pending Curve and its children.
                    next.constructions.clear();
                }
                else {
                    auto input=source;input.constructions.clear();
                    reference_geometry=input.build_drawing_scene().original_references;
                }
            }
            std::optional<zima::document::HistoryContainer> surface;
            if(general_surface_curve_preview_) {
                surface=general_surface_curve_preview_(curve_preview);
                if(auto* target=next.find_container(surface->id))*target=*surface;
                else {next.insert_history_entry(zima::document::PartHistoryKind::Feature,surface->id);next.history.push_back(*surface);}
            } else if (parent_guard->is_sweep()) {
                auto sweep = parent_guard->pending_sweep_value();
                sweep.sweep3d.path.curve_points = curve_preview.curve_points;
                if (auto* target = next.find_container(sweep.id)) *target = sweep;
                else if (next.find_construction(sweep.sweep3d.path.id))
                    workspace::replace_curve_with_sweep_draft(next, std::move(sweep));
                else {
                    next.insert_history_entry(zima::document::PartHistoryKind::Feature, sweep.id);
                    next.history.push_back(sweep);
                }
            } else if (auto* target = next.find_construction(curve_preview.id)) {
                *target = curve_preview;
            } else {
                if (part_document) next.insert_history_entry(zima::document::PartHistoryKind::Construction, curve_preview.id);
                next.constructions.push_back(curve_preview);
            }
            if(surface&&!source_part->session.calculated_boundaries().empty()) {
                const auto& calculated=source_part->session.calculated_boundaries().back();
                const auto views=zima::document::solid_state_reference_views(next,calculated,reference_geometry);
                next.resolve_constructions(reference_geometry,views);
                reference_geometry=zima::document::solid_state_editor_reference_geometry(next,calculated,surface->id,std::move(reference_geometry));
            }else {
                std::optional<document::PartDocument> oracle;
                if(retained_curve_references&&qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_DRAFT_ORACLE")) {
                    oracle=next;oracle->constructions=source_assembly->session.document().constructions;
                    oracle->constructions.push_back(curve_preview);
                }
                next.resolve_constructions(retained_curve_references
                    ?construction_draft_inputs(curve_preview,*retained_source_references):reference_geometry);
                if(oracle) {
                    auto input=source_assembly->session.document();input.constructions.clear();
                    oracle->resolve_constructions(input.build_drawing_scene().original_references);
                    if(*oracle->find_construction(curve_preview.id)!=*next.find_construction(curve_preview.id)) {
                        viewer_->setProperty("curveDraftOracleFailure",true);
                        throw std::runtime_error("Retained Curve point inputs differ from complete Assembly resolution");
                    }
                    viewer_->setProperty("curveDraftOracleComparisonCount",viewer_->property("curveDraftOracleComparisonCount").toULongLong()+1);
                }
            }
            // The path carrier is presentation data, not a second container
            // inserted into the persisted Body ownership graph.
            std::optional<zima::document::PartDocument> sweep_carrier;
            std::string sweep_body;
            if (parent_guard->is_sweep()) {
                const auto* sweep = next.find_container(parent_guard->pending_sweep_value().id);
                if (!sweep) return;
                if (const auto* owner=next.body_owner_for_object(sweep->id)) sweep_body=owner->scope.id;
                sweep_carrier=sweep_body.empty() ? next : next.body_document(sweep_body);
                sweep_carrier->constructions.push_back(zima::document::sweep3d_display_path(*sweep));
            }
            if(surface) {
                const auto* feature=next.find_container(surface->id);if(!feature)return;
                if(const auto* owner=next.body_owner_for_object(surface->id))sweep_body=owner->scope.id;
                sweep_carrier=sweep_body.empty()?next:next.body_document(sweep_body);
                for(const auto& boundary:feature->general_surface.boundaries)if(boundary.curve&&boundary.curve->id==curve_preview.id)
                    sweep_carrier->constructions.push_back(zima::document::general_surface_display_curve(*feature,*boundary.curve));
            }
            const auto& point_document=sweep_carrier ? *sweep_carrier : next;
            const auto* resolved = point_document.find_construction(preview.id);
            if (resolved == nullptr) return;
            curve_point_reference_from_document_={};
            if(const auto* parent=point_document.find_construction(curve_preview.id)) {
                document::Placement body_frame,curve_frame;
                const auto* body=sweep_body.empty()?next.body_owner_for_object(parent_guard->construction_id()):next.body_history.find(sweep_body);
                if(body)
                    body_frame=body->scope.placement;
                curve_frame.x=parent->origin.x;curve_frame.y=parent->origin.y;curve_frame.z=parent->origin.z;
                curve_frame.rotation_x=parent->rotation.x;curve_frame.rotation_y=parent->rotation.y;
                curve_frame.rotation_z=parent->rotation.z;
                curve_point_reference_from_document_=[body_frame,curve_frame](kernel::Vec3 point) {
                    return container_dimension_frame(curve_frame).inverse_point(
                        container_dimension_frame(body_frame).inverse_point(point));
                };
            }
            if(surface)if(const auto* parent=point_document.find_construction(curve_preview.id)) {
                zima::document::Placement frame;
                frame.x=parent->origin.x;frame.y=parent->origin.y;frame.z=parent->origin.z;
                frame.rotation_x=parent->rotation.x;frame.rotation_y=parent->rotation.y;frame.rotation_z=parent->rotation.z;
                general_surface_curve_annotation_placement_=std::move(frame);
            }

            construction_parameter_preview_ = *resolved;
            if (new_point && preview.references.empty()) {
                // Resolve the draft for reference entry, but do not connect
                // its default position to the route before its first reference.
                auto display = point_document;
                construction_preview_mesh_ = zima::kernel::ViewerMesh{};
                if (auto* curve = display.find_construction(curve_preview.id)) {
                    std::erase_if(curve->curve_points, [&](const auto& point) { return point.id == preview.id; });
                    construction_parameter_preview_ = *curve;
                    construction_preview_mesh_ = display.construction_viewer_mesh(curve->id);
                }
            } else construction_preview_mesh_ = point_document.construction_viewer_mesh(preview.id);
            if(surface) {
                // A Point editor replaces the construction layer with its
                // pending curve. Keep the other owned Surface boundaries as
                // passive context, without publishing the active curve twice.
                auto context=*next.find_container(surface->id);
                std::erase_if(context.general_surface.boundaries,[&](const auto& boundary){
                    return boundary.curve&&boundary.curve->id==curve_preview.id;
                });
                append_mesh(*construction_preview_mesh_,zima::document::general_surface_definition_mesh(context));
            }
            if (!sweep_body.empty())
                construction_preview_mesh_=next.place_body_mesh(std::move(*construction_preview_mesh_),sweep_body);
            const auto* reference_parent=point_document.find_construction(curve_preview.id);
            const bool reuse_reference_prefix=retained_curve_references&&!sweep_carrier&&reference_parent&&reference_prefix&&
                reference_prefix->origin==reference_parent->origin&&reference_prefix->rotation==reference_parent->rotation&&
                reference_prefix->matches(construction_reference_geometry_);
            if (part_document) {
                append_reference_geometry(reference_geometry,
                    next.origin_viewer_mesh().original_references);
            }
            append_reference_geometry(reference_geometry,
                next.history_origin_reference_geometry_before(surface?surface->id:""));
            append_reference_geometry(reference_geometry,
                next.sketch_placement_reference_geometry(preview.id));
            append_reference_geometry(reference_geometry,
                next.construction_viewer_mesh().original_references);
            if(retained_curve_references&&!reuse_reference_prefix) {
                // Allocate the complete upstream-plus-draft packet once. A
                // copy followed by a tiny append otherwise relocates every
                // large vector immediately before its native frame conversion.
                auto suffix=std::exchange(reference_geometry,{});
                const auto reserve=[](auto& target,const auto& source,const auto& tail) {
                    target.reserve(source.size()+tail.size());
                };
                const auto& source=*retained_source_references;
                reserve(reference_geometry.vertices,source.vertices,suffix.vertices);
                reserve(reference_geometry.triangles,source.triangles,suffix.triangles);
                reserve(reference_geometry.triangle_references,source.triangle_references,suffix.triangle_references);
                reserve(reference_geometry.edges,source.edges,suffix.edges);
                reserve(reference_geometry.points,source.points,suffix.points);
                reserve(reference_geometry.axes,source.axes,suffix.axes);
                reference_geometry=source;
                append_reference_geometry(reference_geometry,std::move(suffix));
            }
            if (sweep_carrier) {
                if (!sweep_body.empty()) reference_geometry=next.construction_reference_geometry_for(
                    sweep_body,std::move(reference_geometry));
                construction_reference_geometry_=sweep_carrier->construction_reference_geometry_for(
                    preview.id,std::move(reference_geometry));
            } else {
                auto local=next.construction_reference_geometry_for(preview.id,std::move(reference_geometry));
                if(reuse_reference_prefix) {
                    reference_prefix->truncate(construction_reference_geometry_);
                    append_reference_geometry(construction_reference_geometry_,local);
                    viewer_->setProperty("curvePointReferenceReuseCount",viewer_->property("curvePointReferenceReuseCount").toULongLong()+1);
                }else construction_reference_geometry_=std::move(local);
            }
            if(retained_curve_references&&!sweep_carrier&&reference_parent)reference_prefix=ConstructionReferencePrefix{
                ConstructionReferencePrefix::sizes(*retained_source_references),ConstructionReferencePrefix::data(construction_reference_geometry_),
                reference_parent->origin,reference_parent->rotation};
            else reference_prefix.reset();
            if(child_references)child_references->prefix=reference_prefix;
            if(retained_curve_references&&!sweep_carrier&&qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_DRAFT_ORACLE")) {
                auto expected=*retained_source_references;
                append_reference_geometry(expected,next.history_origin_reference_geometry_before(""));
                append_reference_geometry(expected,next.sketch_placement_reference_geometry(preview.id));
                append_reference_geometry(expected,next.construction_viewer_mesh().original_references);
                expected=next.construction_reference_geometry_for(preview.id,std::move(expected));
                const auto& actual=construction_reference_geometry_;
                const auto surface=[](const auto& a,const auto& b){return bool(a)==bool(b)&&(!a||*a==*b);};
                const auto face=[&](const auto& a,const auto& b){return a==b&&surface(a.surface,b.surface)&&
                    surface(a.contour_surface,b.contour_surface)&&kernel::same_exact_surface(a.exact_surface,b.exact_surface);};
                const auto edge=[&](const auto& a,const auto& b){return a.reference==b.reference&&a.points==b.points&&a.exact_spline==b.exact_spline&&
                    a.edge_treatment_side_directions==b.edge_treatment_side_directions&&a.edge_treatment_endpoint_references==b.edge_treatment_endpoint_references&&
                    std::ranges::equal(a.edge_treatment_side_references,b.edge_treatment_side_references,face);};
                if(actual.vertices!=expected.vertices||actual.triangles!=expected.triangles||
                        !std::ranges::equal(actual.triangle_references,expected.triangle_references,face)||
                        !std::ranges::equal(actual.edges,expected.edges,edge)||
                        !std::ranges::equal(actual.points,expected.points,[](const auto& a,const auto& b){return a.position==b.position&&a.reference==b.reference;})||
                        !std::ranges::equal(actual.axes,expected.axes,[](const auto& a,const auto& b){return a.point==b.point&&a.direction==b.direction&&a.display_length==b.display_length&&a.reference==b.reference;})) {
                    viewer_->setProperty("curveDraftOracleFailure",true);
                    throw std::runtime_error("Retained Curve Point prefix differs from complete exact frame conversion");
                }
                viewer_->setProperty("curveDraftOracleComparisonCount",viewer_->property("curveDraftOracleComparisonCount").toULongLong()+1);
            }

            const auto constraint_state =
                zima::document::point_constraint_state(
                    preview.references, construction_reference_geometry_, resolved->origin);
            construction_translation_dof_ = constraint_state.remaining_dof;
            if (construction_reference_dialog_ != nullptr) {
                construction_reference_dialog_->set_translation_constraint_state(
                    constraint_state, resolved->origin);
                const bool inherited =
                    resolved->orientation_inherited_from_reference;
                auto rotation_state =
                    zima::document::orientation_constraint_state(
                        preview.references, construction_reference_geometry_, true,
                        resolved->origin);
                if (inherited) {
                    rotation_state.remaining_dof = 0;
                    rotation_state.constrained_axes = {true, true, true};
                }
                construction_rotation_dof_ = rotation_state.remaining_dof;
                construction_reference_dialog_->set_rotation_constraint_state(
                    rotation_state);
                const bool has_orientation_references = std::any_of(
                    preview.references.begin(), preview.references.end(),
                    [](const auto& reference) {
                        return reference.orientation_drives_rotation;
                    }) || inherited;
                construction_reference_dialog_->set_orientation_base_rotation(
                    has_orientation_references
                        ? resolved->rotation_base
                        : resolved->absolute_rotation,
                    has_orientation_references);
                construction_reference_dialog_->set_resolved_rotation(
                    resolved->rotation, resolved->reference_valid);
                construction_reference_dialog_->
                    set_orientation_inherited_from_reference(inherited);
            }
            construction_dimension_object_id_ = preview.id;
            viewer_->set_feature_preview_owners(
                {preview.entity_id, preview.container_origin.id,
                 curve_preview.entity_id});
            viewer_->set_transient_edges({});
            preserve_view_on_refresh_ = true;
            if(general_surface_curve_preview_&&construction_reference_dialog_&&!construction_reference_dialog_->isVisible())return;
            construction_preview_in_overlay_=retain_curve_scene&&retain_curve_scene();
            refresh_scene({},true,construction_preview_in_overlay_?retain_curve_scene:std::function<bool()>{});
            if(construction_preview_in_overlay_&&retain_curve_scene()) {
                viewer_->set_transient_context_mesh(*construction_preview_mesh_);
                viewer_->set_transient_dimensions(construction_preview_mesh_->dimensions);
                if(!viewer_->set_command_reference_mesh(*construction_preview_mesh_,workspace_.active_occurrence_path())) {
                    construction_preview_in_overlay_=false;
                    viewer_->set_transient_context_mesh({});refresh_scene();
                }
            }
            if (!pending_construction_reference_index_) {
                tree_->setProperty("commandSelectionActive", false);
                set_construction_properties_dimension_selection();
            }
        });

    connect(point_dialog, &QObject::destroyed, this,
        [this, parent_guard, committed, parent_references, child_references] {
            curve_point_reference_from_document_={};
            pending_construction_reference_index_.reset();
            construction_reference_auto_advance_ = false;
            viewer_->set_constraint_reference_highlights({}, {});
            viewer_->set_feature_preview_owners({});
            viewer_->set_candidate_filter({});
            viewer_->clear_selection();
            tree_->setProperty("commandSelectionActive", false);
            if (parent_guard == nullptr) {
                properties_dialog_ = nullptr;
                construction_reference_dialog_ = nullptr;
                construction_preview_mesh_.reset();
                construction_parameter_preview_.reset();
                construction_reference_geometry_ = {};
                preserve_view_on_refresh_ = true;
                refresh_scene();
                return;
            }
            properties_dialog_ = parent_guard;
            construction_reference_dialog_ = parent_guard;
            if(parent_references) {
                auto child=std::exchange(construction_reference_geometry_,std::move(*parent_references));
                if(child_references)child_references->geometry=std::move(child);
                else retire_reference_geometry(std::move(child));
            }
            parent_guard->show();
            parent_guard->raise();
            parent_guard->activateWindow();
            parent_guard->refresh_preview();
            static_cast<void>(committed);
        });

    // The initial preview above establishes this child's reference geometry.
    // Bind labels only now: before switching dialogs the shared resolver would
    // read the unrelated primitive geometry and mark every stored row missing.
    bind_local_origin_selection(point_dialog);
    point_dialog->show();
    // The initial callback has prepared reference state without publishing an
    // unused scene. Editable annotations can now follow the visible fields.
    if(general_surface_curve_preview_){preserve_view_on_refresh_=true;refresh_scene();}
    const auto first = point_dialog->first_empty_position_index();
    if (first < 3) {
        start_construction_reference_selection(first, true);
    } else {
        set_construction_properties_dimension_selection();
    }
}

} // namespace zima::app
