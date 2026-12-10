#include "workspace_internal.hpp"
#include <zima/document/container_origin_display.hpp>
#include <zima/document/solid_state_reference_views.hpp>
#include <zima/workspace/sweep_operations.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/sheet_transition_operations.hpp>
#include <zima/document/metadata.hpp>
#include "../sheet_transition_dialog.hpp"
#include "../general_surface_dialog.hpp"
#include "../sweep2d_profile_context.hpp"
#include "../sweep2d_station_markers.hpp"
#include "../assembly_scene_reference.hpp"
#include <zima/workspace/general_surface_operations.hpp>
#include <zima/viewer/view_theme.hpp>
#include "../../common/interaction_colors.hpp"

namespace zima::app {
using namespace workspace_detail;

namespace {
void colour_surface_boundary_preview(std::vector<kernel::ViewerEdge>& edges,
        const GeneralSurfaceDialog& dialog,const QPalette& palette) {
    const auto foreground=viewer::view_theme(palette).foreground.name().toStdString();
    for(auto& edge:edges) {
        if(dialog.inspects_boundary_owner(edge.reference.owner_id))
            edge.color=interaction::selected.name().toStdString();
        else if(edge.color.empty())
            edge.color=edge.construction?interaction::axis.name().toStdString():foreground;
    }
}
std::optional<zima::kernel::ViewerPoint> helical_start_marker(zima::document::HistoryContainer container) {
    try {
        zima::document::PartDocument::reframe_helical_sketches(container,0);
        const auto base=zima::sketcher::Sketch::from_serialized(container.helical.sketches[0]);
        if(const auto* point=base.find_point(container.helical.start_point_id))
            return zima::kernel::ViewerPoint{base.world_point(point->x,point->y),
                {container.id,"helical:sketch:base:point:"+point->id,{}}};
    }catch(const std::exception&) { /* An incomplete base has no resolved marker yet. */ }
    return std::nullopt;
}
}

void AssemblyWorkspaceWindow::transform_sketch_container(
    const std::string& container_id,
    zima::document::FeatureKind target_kind) {
    using zima::document::FeatureKind;
    if (properties_dialog_ != nullptr ||
        (target_kind != FeatureKind::Extrusion &&
         target_kind != FeatureKind::Revolution &&
         target_kind != FeatureKind::Feature)) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    if (part == nullptr) return;
    const auto* source = part->session.document().find_container(container_id);
    if (source && source->feature_kind == FeatureKind::Feature &&
        source->feature.type == zima::document::FeatureType::Sketch) {
        show_primitive_properties(FeatureKind::Feature, container_id, false,
            zima::document::FeatureType::Modeling, target_kind == FeatureKind::Revolution,
            target_kind == FeatureKind::Feature);
        return;
    }
    if (source == nullptr || source->feature_kind != FeatureKind::Sketch) return;
    const auto sketch = std::find_if(part->session.document().sketches.begin(),
        part->session.document().sketches.end(), [&](const auto& value) {
            return value.owner_container_id == source->id;
        });
    if (sketch == part->session.document().sketches.end()) return;

    auto draft = zima::workspace::profile_from_sketch(part->session.document(), sketch->id, target_kind);
    if (target_kind == FeatureKind::Feature) {
        draft.name = source->name;
        draft.feature.type = document::FeatureType::Modeling;
        draft.feature.sides[0].operation = document::FeatureSideOperation::Twist;
        draft.feature.sides[1].operation = document::FeatureSideOperation::None;
        draft.feature.symmetric = false;
        draft.feature.result_type = document::ProfileResultType::Solid;
    } else if (target_kind == FeatureKind::Extrusion) {
        draft.extrusion.profile_plane_offset = sketch->plane_offset;
    } else {
        draft.revolution.profile_plane_offset = sketch->plane_offset;
        const auto axis_count = std::count_if(sketch->segments.begin(),
            sketch->segments.end(), [](const auto& segment) {
                return segment.construction && segment.centerline;
            });
        // A missing axis is intentionally allowed at this point:
        // Properties opens first and its SKETCH action is how the user fixes
        // the profile before OK performs strict Revolution validation.
        if (axis_count > 0) {
            draft.revolution.axis_segment_id = revolution_axis_segment_id(
                *sketch, draft.revolution.axis_segment_id);
        }
    }
    pending_profile_transform_original_ = *source;
    pending_profile_feature_ = std::move(draft);
    show_primitive_properties(target_kind, container_id);
    // A failed dialog launch must not leave a hidden armed transform.
    if (properties_dialog_ == nullptr) {
        pending_profile_feature_.reset();
        pending_profile_transform_original_.reset();
    }
}

void AssemblyWorkspaceWindow::show_sweep2d_properties(const std::string& id) {
    show_sweep_properties(zima::document::FeatureKind::Sweep2D,id);
}
void AssemblyWorkspaceWindow::show_helical_sweep_properties(const std::string& id) {
    show_sweep_properties(zima::document::FeatureKind::HelicalSweep,id);
}
void AssemblyWorkspaceWindow::show_sweep_properties(zima::document::FeatureKind kind,const std::string& id,
        bool rectangular,bool helical_curve) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    auto* part=workspace_.open_part(workspace_.active_document_id());if(!part)return;
    const auto occurrence=resolve_active_occurrence(part->session.document().document_id);if(!occurrence)return;
    const bool planar=kind==zima::document::FeatureKind::Sweep2D;
    const bool transition=kind==zima::document::FeatureKind::SheetTransition;
    const bool general=kind==zima::document::FeatureKind::GeneralSurface;
    std::function<bool()> retain_creation_scene;
    if(id.empty()&&construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_)&&!part_rollback_&&!assembly_cut_rollback_&&
            !construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;}))
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    if(transition&&id.empty()&&zima::document::has_sheet_transition(part->session.document())) {
        state_->setText(tr("A Part can contain only one sheet transition."));return;
    }
    auto initial=general?zima::document::create_general_surface():transition?zima::document::create_sheet_transition(rectangular):planar?zima::document::PartDocument::create_sweep2d_container():zima::document::PartDocument::create_helical_sweep_container();
    if (kind==document::FeatureKind::HelicalSweep && helical_curve) {
        initial.helical.curve_only=true;
        initial.name=tr("H křivka").toStdString();
    }
    if(!transition&&!general)initial.sweep_precision.default_tolerance=planar?application_settings_.sweep_precision_defaults.sweep2d:application_settings_.sweep_precision_defaults.helical;
    initial.name=tr(initial.name.c_str()).toStdString();
    if(id.empty())initial.name=part->session.document().next_numbered_name(
        initial.name,initial.id);
    const auto localize_sketch = [](std::string& data) {
        auto sketch=zima::sketcher::Sketch::from_serialized(data);
        sketch.name=QObject::tr(sketch.name.c_str()).toStdString();data=sketch.serialized();
    };
    if (general) { for(auto& boundary:initial.general_surface.boundaries)if(!boundary.curve){localize_sketch(boundary.sketch_serialized);
        boundary.sketch_feature->name=sketcher::Sketch::from_serialized(boundary.sketch_serialized).name;
        boundary.sketch_feature->feature.automatic_name=boundary.sketch_feature->name;} }
    else if (planar) { for (auto& data : initial.sweep2d.sketches()) localize_sketch(data); }
    else if(transition) { for(auto& data:initial.sheet_transition.sketches)localize_sketch(data);const auto defaults=zima::document::sheet_metal_defaults(part->session.document());initial.sheet_transition.thickness=defaults.thickness_mm.value_or(1.);initial.sheet_transition.inside_radius=initial.sheet_transition.thickness;initial.sheet_transition.k_factor=defaults.k_factor; }
    else { for (auto& data : initial.helical.sketches) localize_sketch(data); }
    if(!id.empty()){
        const auto* stored=part->session.document().find_container(id);if(!stored||stored->feature_kind!=kind)return;
        initial=*stored;const auto boundary=part_history_rollback_boundary(id);
        const auto index=part->session.document().history_index(id);
        if(!index)return;
        part_rollback_=PartRollbackContext{part->session.document().document_id,*occurrence,*index,
            boundary ? boundary->input_body : std::nullopt};
    }
    const auto document_id=part->session.document().document_id;
    const auto commit=[this,document_id,transition,general,editing=!id.empty()](auto c){
        if(general){static_cast<void>(zima::workspace::commit_general_surface(workspace_,kernel_,document_id,std::move(c)));return;}
        if(transition){static_cast<void>(zima::workspace::commit_sheet_transition(workspace_,kernel_,document_id,std::move(c)));return;}
        zima::workspace::commit_sweep(workspace_,kernel_,document_id,std::move(c),
            editing?zima::workspace::SweepEditMode::Replace:zima::workspace::SweepEditMode::Create);
    };
    const auto sheet_defaults=transition?zima::document::sheet_metal_defaults(part->session.document()):zima::document::SheetMetalDefaults{};
    SweepPlacementDialog* dialog=general?static_cast<SweepPlacementDialog*>(new GeneralSurfaceDialog(initial,commit,this)):transition?static_cast<SweepPlacementDialog*>(new SheetTransitionDialog(initial,commit,this,sheet_defaults)):planar?static_cast<SweepPlacementDialog*>(new Sweep2DDialog(initial,commit,this)):
        static_cast<SweepPlacementDialog*>(new HelicalSweepDialog(initial,commit,this));
    properties_dialog_=dialog;properties_dialog_instance_path_=*occurrence;
    dialog->setProperty("pointOrderInstancePath",QString::fromStdString(*occurrence));
    primitive_parameter_owner_id_=initial.id;primitive_reference_dialog_=dialog;

    auto geometry=part->session.calculated_boundaries().empty()?zima::kernel::ViewerReferenceGeometry{}:part->session.calculated_boundaries().back().mesh.original_references;
    const auto& source=part->session.document();
    if(!id.empty()&&!part->session.calculated_boundaries().empty())
        geometry=zima::document::solid_state_editor_reference_geometry(
            source,part->session.calculated_boundaries().back(),id,std::move(geometry));
    append_reference_geometry(geometry,source.origin_viewer_mesh().original_references);
    append_reference_geometry(geometry,source.construction_viewer_mesh().original_references);
    append_reference_geometry(geometry,source.history_origin_reference_geometry_before(initial.id));
    append_reference_geometry(geometry,source.sketch_placement_reference_geometry(initial.id));
    const auto* owner_body=source.body_owner_for_object(initial.id);
    const auto body_id=owner_body ? owner_body->scope.id : source.body_history.active_body_id();
    if(!body_id.empty())geometry=source.construction_reference_geometry_for(body_id,std::move(geometry));
    std::set<std::string> excluded{initial.id,initial.feature_id,initial.container_origin.id};
    if(!source.history_order.empty()){
        auto limit=source.effective_history_cursor();
        if(!id.empty())for(std::size_t i=0;i<source.history_order.size();++i)if(source.history_order[i].id==id){limit=i;break;}
        for(std::size_t i=limit;i<source.history_order.size();++i)excluded.insert(source.history_order[i].id);
    }else if(!id.empty())for(std::size_t i=source.history_index(id).value_or(0);i<source.history.size();++i)excluded.insert(source.history[i].id);
    for(const auto& c:source.history)if(excluded.contains(c.id)){excluded.insert(c.feature_id);excluded.insert(c.container_origin.id);}
    for(const auto& c:source.constructions)if(excluded.contains(c.id)){excluded.insert(c.entity_id);excluded.insert(c.container_origin.id);}
    for(auto& ref:geometry.triangle_references)if(excluded.contains(ref.owner_id))ref={};
    std::erase_if(geometry.edges,[&](const auto& e){return excluded.contains(e.reference.owner_id);});
    std::erase_if(geometry.points,[&](const auto& p){return excluded.contains(p.reference.owner_id);});
    std::erase_if(geometry.axes,[&](const auto& a){return excluded.contains(a.reference.owner_id);});
    set_primitive_reference_geometry(geometry);
    // Resolve stored labels only after this editor has its reference universe.
    track_tree_edit(dialog);
    dialog->request_placement=[this,dialog](std::size_t i){
        if(auto* helical=dynamic_cast<HelicalSweepDialog*>(dialog))helical->end_reference_entry();
        feature_reference_pick_={};feature_reference_end_={};
        start_primitive_reference_selection(i);
    };
    if(auto* helical=dynamic_cast<HelicalSweepDialog*>(dialog)) {
        helical->request_reference=[this,helical](int row){
            pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
            helical->clear_reference_highlights();set_local_origin_selection_mode(false);
            feature_reference_end_=[this,helical]{
                feature_reference_pick_={};feature_reference_end_={};helical->end_reference_entry();
                helical->changed();tree_->setProperty("commandSelectionActive",false);set_primitive_properties_dimension_selection();
            };
            feature_reference_pick_=[this,helical,row](const viewer::ViewerCandidate& candidate){
                const std::string prefix=row?"helical:sketch:base:point:":"helical:sketch:base:circle:";
                if(candidate.owner_id!=helical->pending.id||candidate.instance_path!=properties_dialog_instance_path_||!candidate.semantic_key.starts_with(prefix))return;
                if(helical->accept_reference(candidate.semantic_key.substr(prefix.size()))) {
                    feature_reference_pick_={};tree_->setProperty("commandSelectionActive",false);
                    viewer_->clear_selection();set_primitive_properties_dimension_selection();
                }
            };
            helical->changed();viewer_->clear_selection();tree_->setProperty("commandSelectionActive",true);
        };
    }
    if(auto* planar_editor=dynamic_cast<Sweep2DDialog*>(dialog)) {
        const auto path_plane_reference=[this,active_path=*occurrence](
                const viewer::ViewerCandidate& offered)
                ->std::optional<std::pair<document::ConstructionReference,QString>> {
            const auto candidate=placement_reference_source_candidate(offered);
            if((candidate.kind!=viewer::CandidateKind::Plane&&
                    candidate.kind!=viewer::CandidateKind::Face)||
                    candidate.semantic_key.starts_with("origin:plane:")||
                    !placement_reference_candidate_has_stable_geometry(candidate))
                return std::nullopt;
            std::string local_path=candidate.instance_path;
            try {
                auto path=assembly::InstancePath::decode(candidate.instance_path);
                const auto prefix=assembly::InstancePath::decode(active_path);
                if(path!=prefix)return std::nullopt;
                if(!prefix.occurrence_ids.empty()) {
                    path.occurrence_ids.erase(path.occurrence_ids.begin(),
                        path.occurrence_ids.begin()+static_cast<std::ptrdiff_t>(
                            prefix.occurrence_ids.size()));
                    local_path=path.encoded();
                }
            }catch(const std::invalid_argument&) {return std::nullopt;}
            if(!placement_reference_exists(candidate,
                    primitive_reference_geometry_,local_path))return std::nullopt;
            document::ConstructionReference reference{local_path,
                candidate.owner_id,candidate.semantic_key,0.,
                candidate_supports_offset(candidate)};
            if(!document::PartDocument::sweep2d_accepts_path_plane(
                    reference,primitive_reference_geometry_))return std::nullopt;
            const auto label=reference_display_label(kernel::EdgeReference{
                reference.owner_id,reference.semantic_key,reference.instance_path},
                primitive_reference_geometry_).value_or(tr("Rovina"));
            return std::pair{std::move(reference),label};
        };
        const auto end_path_plane_entry=[this,planar_editor] {
            feature_reference_pick_={};feature_reference_end_={};
            planar_editor->end_path_entry();
            tree_->setProperty("commandSelectionActive",false);
            set_primitive_properties_dimension_selection();
        };
        planar_editor->path_entry_ended=end_path_plane_entry;
        planar_editor->request_path_plane=[this,planar_editor,
                path_plane_reference,end_path_plane_entry] {
            feature_reference_pick_={};feature_reference_end_={};
            pending_primitive_reference_index_.reset();
            primitive_reference_auto_advance_=false;
            planar_editor->set_active_reference_index(std::nullopt);
            tree_->setProperty("commandSelectionActive",true);
            viewer_->set_original_face_selection(false);
            viewer_->set_selection_contract({viewer::CandidateKind::Plane,
                viewer::CandidateKind::Face});
            viewer_->set_candidate_filter([path_plane_reference](const auto& candidate) {
                return path_plane_reference(candidate).has_value();
            });
            feature_reference_pick_=[this,planar_editor,path_plane_reference,
                    end_path_plane_entry](const auto& offered) {
                const auto selected=path_plane_reference(offered);
                if(!selected)return;
                viewer_->remember_reference_face(offered);
                planar_editor->set_path_plane(selected->first,selected->second);
                viewer_->clear_selection();
                tree_->setProperty("commandSelectionActive",false);
                end_path_plane_entry();
                state_->setText(tr("Reference zadána."));
            };
            feature_reference_end_=[end_path_plane_entry]{end_path_plane_entry();};
            state_->setText(tr("Vyberte rovinu nebo rovinnou plochu pro skicu dráhy."));
        };
    }
    dialog->changed=[this,dialog,planar,transition,general,geometry,body_id,sheet_defaults,retain_creation_scene]{
        const auto* planar_editor=dynamic_cast<Sweep2DDialog*>(dialog);
        if(!dialog->isVisible()&&!(planar_editor&&planar_editor->point_order_open()))return;
        const bool valid=dialog->resolve_pending_placement(geometry);
        auto& c=dialog->pending;
        if(auto* planar_dialog=dynamic_cast<Sweep2DDialog*>(dialog)) {
            planar_dialog->seed_path_plane({{},c.container_origin.id,"origin:plane:xy"});
        }
        primitive_translation_dof_=zima::document::point_constraint_remaining_dof(c.placement.references,geometry);
        zima::document::PartDocument preview;
        zima::document::ConstructionObject origin;origin.id=c.id;origin.entity_id=c.feature_id;origin.container_origin=c.container_origin;
        origin.kind=zima::document::ConstructionKind::Point;origin.origin={c.placement.x,c.placement.y,c.placement.z};origin.rotation={c.placement.rotation_x,c.placement.rotation_y,c.placement.rotation_z};origin.reference_valid=false;
        if(c.feature_kind==document::FeatureKind::HelicalSweep) {
            document::PartDocument::reframe_helical_sketches(c,0);
            const auto base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
            // Consume the same Plane presentation as ordinary Feature
            // Properties, using the already resolved owned Sketch frame.
            origin.kind=document::ConstructionKind::Plane;
            origin.base_plane=base.plane==sketcher::SketchPlane::XY?document::LocalDatumPlane::XY:
                base.plane==sketcher::SketchPlane::XZ?document::LocalDatumPlane::XZ:document::LocalDatumPlane::YZ;
            origin.direction=base.resolved_normal;origin.entity_origin=base.resolved_origin;
            origin.offset=base.plane_offset;origin.reference_valid=true;
        }
        preview.constructions.push_back(origin);primitive_origin_preview_mesh_=preview.construction_viewer_mesh(c.id);
        if(transition) {
            const auto points=zima::document::sheet_transition_axis_points(c,true);
            primitive_origin_preview_mesh_->points.insert(primitive_origin_preview_mesh_->points.end(),points.begin(),points.end());
        }else primitive_origin_preview_mesh_->points.push_back(zima::document::container_origin_marker(c,true));
        if(!planar&&!transition&&!general) {
            // Use ordinary axis/point presentation, including its brown datum
            // colour, rather than anonymous green transient point markers.
            const auto axis=zima::document::PartDocument::helical_axis_geometry(c,true);
            primitive_origin_preview_mesh_->axes.insert(primitive_origin_preview_mesh_->axes.end(),axis.axes.begin(),axis.axes.end());
            primitive_origin_preview_mesh_->points.insert(primitive_origin_preview_mesh_->points.end(),axis.points.begin(),axis.points.end());
        }
        if(transition)zima::document::reframe_sheet_transition(c);
        if(general)zima::document::reframe_general_surface(c);
        parameter_dimension_preview_=c;construction_dimension_object_id_=c.id;
        viewer_->set_feature_preview_owners({c.feature_id,c.container_origin.id});
        // A new sweep publishes only its authored wire and Origin until OK.
        // Keep the validated input material while refreshing Tree and picking.
        primitive_origin_preview_in_overlay_=retain_creation_scene&&retain_creation_scene();
        preserve_view_on_refresh_=true;refresh_scene({},true,retain_creation_scene,{},true);
        if(primitive_origin_preview_in_overlay_) {
            auto context=*primitive_origin_preview_mesh_;
            if(!body_id.empty())if(const auto* live=workspace_.open_part(workspace_.active_document_id()))
                context=live->session.document().place_body_mesh(std::move(context),body_id);
            viewer_->set_transient_context_mesh(std::move(context));
            ++primitive_retained_preview_generation_;
        }else viewer_->set_transient_context_mesh({});
        auto highlights=highlighted_reference_edge_keys(*dialog);
        if(auto* planar_dialog=dynamic_cast<Sweep2DDialog*>(dialog);planar_dialog&&c.sweep2d.path_plane) {
            const auto& ref=*c.sweep2d.path_plane;
            highlights.insert({ref.owner_id,ref.semantic_key,properties_dialog_instance_path_});
            if(ref.semantic_key=="plane")highlights.insert({ref.owner_id,"border",properties_dialog_instance_path_});
            if(planar_dialog->path_inspected())
                feature_reference_end_=[this,planar_dialog]{feature_reference_pick_={};feature_reference_end_={};planar_dialog->end_path_entry();planar_dialog->changed();};
        }
        viewer_->set_constraint_reference_highlights({},std::move(highlights));
        zima::kernel::ViewerMesh preview_mesh;
        auto& edges=preview_mesh.edges;
        try{
            if(!valid&&!c.placement.references.empty())throw std::runtime_error("Chybí reference umístění kontejneru");
            if(planar)zima::document::PartDocument::resolve_sweep2d_planes(c,geometry);
            if(general) {
                preview_mesh=zima::document::general_surface_definition_mesh(c);
            }
            else if(planar) {
                preview_mesh=zima::document::PartDocument::sweep2d_preview_mesh(c);
                append_sweep2d_station_markers(preview_mesh,c);
            }
            else if(transition)preview_mesh=zima::document::sheet_transition_preview(c,sheet_defaults);
            else edges=zima::document::PartDocument::helical_preview_edges(c);
            dialog->set_status(general?QString{}:transition?tr("Upravte obě skici a polohu druhého počátku. OK vytvoří plech."):c.feature_kind==document::FeatureKind::HelicalSweep && c.helical.curve_only
                    ? tr("Dráha připravena. OK vytvoří křivku.")
                    : tr("Dráha připravena. OK vytvoří těleso."));
        }catch(const std::exception& e){dialog->set_status((transition||general||c.feature_kind==document::FeatureKind::HelicalSweep)?tr(e.what()):QString::fromUtf8(e.what()));}
        auto sketches=(transition||general)?std::vector<zima::kernel::ViewerEdge>{}:planar?zima::document::PartDocument::sweep2d_sketch_edges(c):
            zima::document::PartDocument::helical_sketch_edges(c);
        edges.insert(edges.end(),std::make_move_iterator(sketches.begin()),std::make_move_iterator(sketches.end()));
        if(!planar&&!transition&&!general) {
            if(auto marker=helical_start_marker(c))preview_mesh.points.push_back(std::move(*marker));
        }
        if(!body_id.empty())if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
            preview_mesh=part->session.document().place_body_mesh(std::move(preview_mesh),body_id);
        }
        for(auto& e:edges){e.reference.instance_path=properties_dialog_instance_path_;if(!properties_dialog_instance_path_.empty())for(auto& p:e.points)p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(properties_dialog_instance_path_),p);}
        if(auto* editor=dynamic_cast<GeneralSurfaceDialog*>(dialog)) {
            colour_surface_boundary_preview(edges,*editor,viewer_->palette());
            auto inspected=highlighted_reference_edge_keys(*dialog);
            for(const auto& edge:edges)if(editor->inspects_boundary_owner(edge.reference.owner_id))
                inspected.insert({edge.reference.owner_id,edge.reference.semantic_key,properties_dialog_instance_path_});
            viewer_->set_constraint_reference_highlights({},std::move(inspected));
            if(!pending_primitive_reference_index_&&!local_origin_selection_active_)
                feature_reference_end_=[editor]{editor->end_entry();};
        }
        std::vector<std::pair<zima::kernel::Vec3,std::string>> labels;
        std::vector<zima::kernel::Vec3> points;
        const auto scene_point=[&](zima::kernel::Vec3 point){return properties_dialog_instance_path_.empty()?point:
            workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(properties_dialog_instance_path_),point);};
        for(const auto& marker:preview_mesh.constraint_markers)labels.emplace_back(scene_point(marker.position),
            marker.reference.semantic_key.starts_with("sweep2d:profile-point:")&&marker.label=="1 – začátek"
                ?QObject::tr("1 – začátek").toStdString():marker.label);
        for(const auto& point:preview_mesh.points)points.push_back(scene_point(point.position));
        viewer_->set_transient_edges(std::move(edges));
        // A new edge frame clears its preceding point/label overlays.
        viewer_->set_transient_labels(std::move(labels));
        if(auto* editor=dynamic_cast<GeneralSurfaceDialog*>(dialog)) {
            auto inspected=highlighted_reference_edge_keys(*dialog);
            for(const auto& edge:viewer_->transient_edges())if(editor->inspects_boundary_owner(edge.reference.owner_id))
                inspected.insert({edge.reference.owner_id,edge.reference.semantic_key,properties_dialog_instance_path_});
            for(auto& point:preview_mesh.points) {
                point.position=scene_point(point.position);point.reference.instance_path=properties_dialog_instance_path_;
                if(editor->inspects_boundary_owner(point.reference.owner_id))
                    inspected.insert({point.reference.owner_id,point.reference.semantic_key,properties_dialog_instance_path_});
            }
            viewer_->set_constraint_reference_highlights({},std::move(inspected));
            viewer_->set_transient_model_points(std::move(preview_mesh.points));
        } else if(planar) {
            for(auto& point:preview_mesh.points) {
                point.position=scene_point(point.position);point.reference.instance_path=properties_dialog_instance_path_;
            }
            viewer_->set_transient_model_points(std::move(preview_mesh.points));
        } else viewer_->set_transient_points(std::move(points));
        if(auto* helical=dynamic_cast<HelicalSweepDialog*>(dialog);helical&&
                (helical->active_reference()>=0||helical->reference_inspected(0)||helical->reference_inspected(1))) {
            // Reuse authored native Sketch references; never infer circle or point
            // identity from the preview tessellation or calculate material here.
            const auto base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
            kernel::ViewerMesh inputs;inputs.original_references=base.placement_reference_geometry();
            auto remap=[&](auto& reference){reference.owner_id=c.id;reference.semantic_key="helical:sketch:base:"+reference.semantic_key;};
            for(auto& edge:inputs.original_references.edges)remap(edge.reference);
            for(auto& point:inputs.original_references.points)remap(point.reference);
            inputs.original_references.vertices.clear();inputs.original_references.triangles.clear();
            inputs.original_references.triangle_references.clear();inputs.original_references.axes.clear();
            inputs.points=inputs.original_references.points;
            std::erase_if(inputs.points,[&](const auto& point){
                constexpr std::string_view prefix="helical:sketch:base:point:";
                return !point.reference.semantic_key.starts_with(prefix)||!helical->accepts_reference(1,point.reference.semantic_key.substr(prefix.size()));
            });
            if(!body_id.empty())if(const auto* live=workspace_.open_part(workspace_.active_document_id()))
                inputs=live->session.document().place_body_mesh(std::move(inputs),body_id);
            const auto display_points=inputs.points;
            if(!viewer_->set_command_reference_mesh(std::move(inputs),properties_dialog_instance_path_))
                throw std::logic_error("Helical native reference packet is not supported");
            auto markers=display_points;
            for(auto& point:markers){point.position=scene_point(point.position);point.reference.instance_path=properties_dialog_instance_path_;}
            viewer_->set_transient_model_points(std::move(markers));
            auto inspected=highlighted_reference_edge_keys(*dialog);
            for(int row=0;row<2;++row)if(helical->reference_inspected(row)) {
                const auto& id=std::as_const(*helical).reference_id(row);
                inspected.insert({c.id,std::string(row?"helical:sketch:base:point:":"helical:sketch:base:circle:")+id,properties_dialog_instance_path_});
            }
            viewer_->set_constraint_reference_highlights({},std::move(inspected));
            // Every preview publication may reset View selection. Restore the
            // command's native input filter after publishing its current packet.
            if(const int row=helical->active_reference();row>=0) {
                viewer_->set_original_face_selection(false);
                viewer_->set_visible_reference_selection(true,false);
                viewer_->set_selection_contract(row?std::vector{viewer::CandidateKind::Vertex,viewer::CandidateKind::SketchPoint}:
                    std::vector{viewer::CandidateKind::Edge,viewer::CandidateKind::SketchCurve});
                viewer_->set_candidate_filter([this,helical,row](const auto& candidate){
                    const std::string prefix=row?"helical:sketch:base:point:":"helical:sketch:base:circle:";
                    return candidate.owner_id==helical->pending.id&&candidate.instance_path==properties_dialog_instance_path_&&
                        candidate.semantic_key.starts_with(prefix)&&helical->accepts_reference(row,candidate.semantic_key.substr(prefix.size()));
                });
            }
            if(!pending_primitive_reference_index_)feature_reference_end_=[this,helical]{
                feature_reference_pick_={};feature_reference_end_={};helical->end_reference_entry();helical->changed();
                tree_->setProperty("commandSelectionActive",false);set_primitive_properties_dimension_selection();
            };
        }
        if(!pending_primitive_reference_index_&&!feature_reference_pick_&&!local_origin_selection_active_)set_primitive_properties_dimension_selection();
    };
    dialog->edit_sketch=[this,dialog,planar,transition,general,geometry,body_id,retain_creation_scene](unsigned stage){
        if(general) {
            if(auto* editor=dynamic_cast<GeneralSurfaceDialog*>(dialog))show_general_surface_sketch_properties(editor,stage);
            return;
        }
        try{
            QString frame_warning;
            auto framed=dialog->pending;
            try {
                if(general)zima::document::reframe_general_surface(framed);
                else if(planar)zima::document::PartDocument::resolve_sweep2d_planes(framed,geometry);
                else if(transition)zima::document::reframe_sheet_transition(framed);
                else zima::document::PartDocument::reframe_helical_sketches(framed,stage);
                dialog->pending=std::move(framed);
            } catch(const std::exception& error) {
                if(!planar&&!transition&&!general&&stage==2&&
                    zima::sketcher::Sketch::from_serialized(dialog->pending.helical.sketches[2]).plane_reference_owner_id!=dialog->pending.id+":helical:section") {
                    // A new section has no last valid frame to retain. Opening
                    // it at the default Origin would author the profile in an
                    // unrelated plane. Existing resolved sections remain editable.
                    dialog->set_status(QObject::tr(error.what()));return;
                }
                frame_warning=tr("Skica používá uloženou rovinu; závislost není dořešená: %1").arg(QObject::tr(error.what()));
            }
            zima::kernel::ViewerMesh profile_context;
            if(planar&&stage>0)try {
                profile_context=sweep2d_profile_context(dialog->pending,stage);
            }catch(const std::exception&) {
                // A broken route must still allow repair in the last valid
                // owned Sketch frame. Context is presentation, not validation.
            }
            sweep_profile_sketch_draft_=zima::sketcher::Sketch::from_serialized(general?dialog->pending.general_surface.boundaries.at(stage).sketch_serialized:transition?dialog->pending.sheet_transition.sketches.at(stage):planar?dialog->pending.sweep2d.sketch_data(stage):dialog->pending.helical.sketches.at(stage));
            retain_sketch_scene_=retain_creation_scene ? std::function<bool()>{[this,retain_creation_scene,id=sweep_profile_sketch_draft_->id] {
                return active_sketch_id_==id&&retain_creation_scene();
            }} : std::function<bool()>{};
            embedded_sketch_finished_=[this,dialog,stage,retain_creation_scene](auto s){
                viewer_->clear_editing_sketch_mesh();retain_sketch_scene_={};
                viewer_->set_read_only_profile_context({});
                helical_sketch_context_.reset();
                properties_dialog_=dialog;primitive_reference_dialog_=dialog;dialog->set_sketch(stage,s);dialog->show();dialog->raise();
                preserve_view_on_refresh_=true;
                if(!retain_creation_scene||!retain_creation_scene())refresh_scene();
                dialog->changed();
            };
            feature_reference_pick_={};pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;dialog->set_active_reference_index(std::nullopt);dialog->clear_reference_highlights();
            set_local_origin_selection_mode(false);local_origin_selection_dialog_=nullptr;primitive_reference_dialog_=nullptr;
            viewer_->set_constraint_reference_highlights({},{});primitive_origin_preview_mesh_.reset();parameter_dimension_preview_.reset();
            primitive_origin_preview_in_overlay_=false;
            viewer_->set_transient_context_mesh({});viewer_->set_transient_dimensions({});
            dialog->hide();properties_dialog_=nullptr;viewer_->set_transient_edges({});viewer_->set_transient_labels({});viewer_->set_transient_points({});
            active_sketch_id_=sweep_profile_sketch_draft_->id;selected_sketch_id_=active_sketch_id_;
            if(general) {
                helical_sketch_context_=zima::document::general_surface_definition_mesh(dialog->pending);
                auto& context=*helical_sketch_context_;
                std::erase_if(context.edges,[&](const auto& edge){return edge.reference.owner_id==active_sketch_id_;});
                std::erase_if(context.points,[&](const auto& point){return point.reference.owner_id==active_sketch_id_;});
            } else if(!planar&&!transition) {
                helical_sketch_context_=zima::document::PartDocument::helical_axis_geometry(dialog->pending,true);
                auto& context=*helical_sketch_context_;
                context.edges=zima::document::PartDocument::helical_sketch_edges(dialog->pending);
                if(stage!=0)if(auto marker=helical_start_marker(dialog->pending))context.points.push_back(std::move(*marker));
                const std::array<std::string,3> roles{"base:","radial:","section:"};
                std::erase_if(context.edges,[&](const auto& edge){return edge.reference.semantic_key.starts_with("helical:sketch:"+roles[stage]);});
                try {
                    auto path=zima::document::PartDocument::helical_preview_edges(dialog->pending);
                    context.edges.insert(context.edges.end(),std::make_move_iterator(path.begin()),std::make_move_iterator(path.end()));
                }catch(const std::exception&) { /* Keep existing sketches of an incomplete path. */ }
            }
            clear_selected_sketch_geometry();viewer_->clear_selection();tree_->clearSelection();
            preserve_view_on_refresh_=true;refresh_scene();align_active_sketch_view();
            if(planar&&stage>0) {
                auto guide=std::move(profile_context);
                if(!body_id.empty())if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
                    guide=part->session.document().place_body_mesh(std::move(guide),body_id);
                }
                if(!properties_dialog_instance_path_.empty()) {
                    const auto transform=[&](auto point){return workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(properties_dialog_instance_path_),point);};
                    for(auto& edge:guide.edges)for(auto& point:edge.points)point=transform(point);
                    for(auto& point:guide.points)point.position=transform(point.position);
                }
                viewer_->set_read_only_profile_context(std::move(guide));
            }
            state_->setText(frame_warning.isEmpty() ? tr("Nakreslete geometrii a potom zvolte Dokončit skicu.") : frame_warning);
        }catch(const std::exception& e){dialog->set_status(QString::fromUtf8(e.what()));}
    };
    if(auto* editor=dynamic_cast<GeneralSurfaceDialog*>(dialog)) {
        editor->edit_curve=[this,editor](unsigned stage){show_general_surface_curve_properties(editor,stage);};
        editor->edit_sketch_properties=[this,editor](unsigned stage){show_general_surface_sketch_properties(editor,stage);};
        editor->inspection_changed=[this,editor,body_id] {
            if(!editor->isVisible())return;
            auto mesh=zima::document::general_surface_definition_mesh(editor->pending);
            colour_surface_boundary_preview(mesh.edges,*editor,viewer_->palette());
            if(!body_id.empty())if(const auto* part=workspace_.open_part(workspace_.active_document_id()))mesh=part->session.document().place_body_mesh(std::move(mesh),body_id);
            auto highlights=highlighted_reference_edge_keys(*editor);
            const auto scene_point=[&](zima::kernel::Vec3 point){return properties_dialog_instance_path_.empty()?point:
                workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(properties_dialog_instance_path_),point);};
            for(auto& edge:mesh.edges) {
                edge.reference.instance_path=properties_dialog_instance_path_;
                for(auto& point:edge.points)point=scene_point(point);
                if(editor->inspects_boundary_owner(edge.reference.owner_id))
                    highlights.insert({edge.reference.owner_id,edge.reference.semantic_key,properties_dialog_instance_path_});
            }
            for(auto& point:mesh.points) {
                point.position=scene_point(point.position);point.reference.instance_path=properties_dialog_instance_path_;
                if(editor->inspects_boundary_owner(point.reference.owner_id))
                    highlights.insert({point.reference.owner_id,point.reference.semantic_key,properties_dialog_instance_path_});
            }
            std::vector<std::pair<zima::kernel::Vec3,std::string>> labels;
            for(const auto& marker:mesh.constraint_markers)labels.emplace_back(scene_point(marker.position),marker.label);
            viewer_->set_constraint_reference_highlights({},std::move(highlights));viewer_->set_transient_edges(std::move(mesh.edges));
            viewer_->set_transient_model_points(std::move(mesh.points));viewer_->set_transient_labels(std::move(labels));
        };
    }
    connect(dialog,&QDialog::finished,this,[this,retain_creation_scene]{
        viewer_->set_read_only_profile_context({});
        helical_sketch_context_.reset();
        feature_reference_pick_={};feature_reference_end_={};pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
        local_origin_selection_dialog_=nullptr;local_origin_selection_active_=false;visible_local_origin_ids_.clear();visible_occurrence_origin_paths_.clear();selectable_local_origin_container_ids_.clear();suspended_primitive_reference_index_.reset();suspended_construction_reference_index_.reset();
        primitive_reference_dialog_=nullptr;set_primitive_reference_geometry({});primitive_origin_preview_mesh_.reset();parameter_dimension_preview_.reset();construction_dimension_object_id_.clear();
        primitive_origin_preview_in_overlay_=false;
        viewer_->set_transient_context_mesh({});viewer_->set_transient_dimensions({});
        viewer_->set_constraint_reference_highlights({},{});viewer_->set_feature_preview_owners({});
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();primitive_parameter_owner_id_.clear();
        part_rollback_.reset();viewer_->set_transient_edges({});viewer_->set_transient_labels({});viewer_->set_transient_points({});viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();
        tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain_creation_scene);
    });
    // The visible Sweep preview immediately publishes the complete rollback
    // scene, dimensions and origins. Do not build the same scene beforehand.
    dialog->show();dialog->changed();
    if(id.empty())start_primitive_reference_selection(0,true);
}

void AssemblyWorkspaceWindow::show_sweep3d_properties(
    const std::string& container_id, bool start_as_curve) {
    if (properties_dialog_ != nullptr) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    if (part == nullptr) return;
    const auto* edited = container_id.empty() || start_as_curve
        ? nullptr : part->session.document().find_container(container_id);
    const auto* edited_curve = start_as_curve && !container_id.empty()
        ? part->session.document().find_construction(container_id) : nullptr;
    if (start_as_curve && !container_id.empty() &&
        (!edited_curve || edited_curve->kind != document::ConstructionKind::Curve3D ||
         !edited_curve->parent_construction_id.empty() || edited_curve->suppressed)) return;
    if (!start_as_curve && !container_id.empty() &&
        (edited == nullptr || edited->feature_kind !=
            zima::document::FeatureKind::Sweep3D)) return;
    const bool edit_mode = edited != nullptr;
    std::function<bool()> retain_curve_input;
    if(container_id.empty()&&active_sketch_id_.empty()&&
            construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_)&&!part_rollback_&&!assembly_cut_rollback_&&
            !construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;}))
        retain_curve_input=retain_active_assembly_input(workspace_,*viewer_);
    auto initial = edit_mode ? *edited
        : zima::document::PartDocument::create_sweep3d_container();
    if (!edit_mode) {
        initial.sweep_precision.default_tolerance=application_settings_.sweep_precision_defaults.sweep3d;
        initial.name=tr(initial.name.c_str()).toStdString();
        initial.name=part->session.document().next_numbered_name(
            initial.name,initial.id);
        initial.sweep3d.path.name=tr(initial.sweep3d.path.name.c_str()).toStdString();
    }
    const std::string document_id = part->session.document().document_id;
    if (start_as_curve) {
        auto path = edited_curve ? *edited_curve :
            document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
        initial.name = edited_curve ? path.name : part->session.document().next_numbered_name(
            tr("3D křivka").toStdString(),path.id);
        if (edited_curve) initial.placement = workspace::read_placement(workspace_,document_id,path.id).placement;
        document::PartDocument::set_sweep3d_owned_path(initial, std::move(path));
    }
    const int decimal_places = document_decimal_places(part->session.document());
    const bool allow_subtract = !part->session.document().history.empty() &&
        !(edit_mode && part->session.document().history.front().id == initial.id);

    auto* dialog = new ConstructionPropertiesDialog(initial, edit_mode || edited_curve,
        allow_subtract,
        [this, document_id, edit_mode, converting_curve = edited_curve != nullptr](
                zima::document::HistoryContainer committed) {
            if (converting_curve) {
                workspace::convert_curve_to_sweep(workspace_,kernel_,document_id,std::move(committed));
                return;
            }
            zima::workspace::commit_sweep(workspace_,kernel_,document_id,std::move(committed),
                edit_mode?zima::workspace::SweepEditMode::Replace:zima::workspace::SweepEditMode::Create);
        }, this, decimal_places);
    dialog->enable_curve_and_sweep_modes(start_as_curve,
        [this, document_id, container_id, edit_mode, replacing_curve = edited_curve != nullptr](document::ConstructionObject path) {
            if (edit_mode) {
                workspace::convert_sweep_to_curve(workspace_,kernel_,document_id,container_id,std::move(path));
                return;
            }
            if (replacing_curve) {
                const auto* state = workspace_.open_part(document_id);
                if (!state) return;
                if (const auto* previous = state->session.document().find_construction(path.id)) {
                    path.entity_origin = previous->entity_origin;
                    path.reference_valid = previous->reference_valid;
                    if (path == *previous) return;
                }
            }
            static_cast<void>(workspace::commit_construction(workspace_,document_id,std::move(path),
                replacing_curve ? workspace::ConstructionEditMode::Replace : workspace::ConstructionEditMode::Create));
        });

    dialog->set_reference_request_callback(
        [this](std::size_t index) {
            start_construction_reference_selection(index);
        });
    dialog->set_curve_point_edit_request_callback(
        [this, dialog](std::optional<std::size_t> index) {
            show_curve_point_properties(dialog, index);
        });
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
    });
    dialog->set_sweep_profile_edit_request_callback(
        [this, dialog](std::size_t profile_index) {
            show_sweep_profile_sketch(dialog, profile_index);
        });
    dialog->set_reference_highlights_changed_callback([this, dialog] {
        viewer_->set_constraint_reference_highlights(
            {}, highlighted_reference_edge_keys(*dialog));
    });
    dialog->setProperty("pointOrderInstancePath",QString::fromStdString(workspace_.active_occurrence_path()));
    construction_reference_dialog_ = dialog;
    properties_dialog_ = dialog;

    // The initial preview callback publishes the scene synchronously. Install
    // rollback first so it publishes the real input once, without an interim
    // full-history scene followed by a second rollback rebuild.
    auto rollback_id = edit_mode ? container_id : std::string{};
    if (edited_curve) {
        const auto& document = part->session.document();
        const auto* body = document.body_history.owner(container_id);
        const auto& entries = body ? body->entries : document.history_order;
        const auto cursor = body ? body->cursor : document.effective_history_cursor();
        const auto end = entries.begin() + std::min(cursor, entries.size());
        const auto curve = std::find_if(entries.begin(), end, [&](const auto& entry) {
            return entry.id == container_id;
        });
        if (curve != end) {
            const auto after = std::find_if(std::next(curve), end, [&](const auto& entry) {
                return document.find_container(entry.id) != nullptr;
            });
            if (after != end) rollback_id = after->id;
        }
    }
    if (!rollback_id.empty()) {
        const auto boundary = edit_mode ? part_history_rollback_boundary(rollback_id)
                                       : part->session.rollback_boundary(rollback_id);
        if (boundary) {
            part_rollback_ = PartRollbackContext{document_id,
                workspace_.active_occurrence_path(), boundary->history_index,
                boundary->input_body};
        }
    }

    dialog->set_preview_callback(
        [this, document_id, dialog, retain_curve_input](zima::document::ConstructionObject preview) {
            auto* source = workspace_.open_part(document_id);
            if (source == nullptr) return;
            auto pending = dialog->pending_sweep_value();
            auto next = source->session.document();
            if (auto* existing = next.find_container(pending.id)) {
                *existing = pending;
            } else if (next.find_construction(pending.sweep3d.path.id)) {
                workspace::replace_curve_with_sweep_draft(next, pending);
            } else {
                next.insert_history_entry(zima::document::PartHistoryKind::Feature, pending.id);
                next.history.push_back(pending);
            }
            const auto& calculated = source->session.calculated_boundaries();
            auto reference_geometry =
                construction_reference_source_geometry(calculated);
            const auto boundary_views=calculated.empty()?zima::document::HistoryReferenceViews{}:
                zima::document::solid_state_reference_views(next,calculated.back(),reference_geometry);
            next.resolve_constructions(reference_geometry,boundary_views);
            const auto* resolved = next.find_container(pending.id);
            if (resolved == nullptr) return;

            if(!calculated.empty())reference_geometry=zima::document::solid_state_editor_reference_geometry(
                next,calculated.back(),pending.id,std::move(reference_geometry));

            auto display_path = zima::document::sweep3d_display_path(*resolved);
            construction_preview_mesh_ = zima::document::sweep3d_preview_mesh(*resolved,dialog->sweep_mode());
            for(auto& marker:construction_preview_mesh_->constraint_markers)
                if(marker.reference.semantic_key.starts_with("profile-point:")&&marker.label=="1 – začátek")
                    marker.label=QObject::tr("1 – začátek").toStdString();
            construction_preview_mesh_->points.push_back(zima::document::container_origin_marker(*resolved,true));
            if (dialog->sweep_mode()) zima::document::visit_feature_sketches(*resolved,[&](const auto& data,std::size_t){
                const auto display=zima::sketcher::Sketch::from_serialized(data).viewer_mesh();
                construction_preview_mesh_->dimensions.insert(construction_preview_mesh_->dimensions.end(),display.dimensions.begin(),display.dimensions.end());
            });
            if(const auto* body=next.body_owner_for_object(pending.id))
                construction_preview_mesh_=next.place_body_mesh(std::move(*construction_preview_mesh_),body->scope.id);
            construction_parameter_preview_ = display_path;
            append_reference_geometry(reference_geometry,
                next.origin_viewer_mesh().original_references);
            append_reference_geometry(reference_geometry,
                next.construction_viewer_mesh().original_references);
            append_reference_geometry(reference_geometry,
                next.history_origin_reference_geometry_before(pending.id));
            reference_geometry = next.construction_reference_geometry_for(
                pending.id, std::move(reference_geometry));
            auto placement_for_dialog = resolved->placement;
            zima::kernel::Vec3 placement_base_rotation{
                placement_for_dialog.absolute_rotation_x,
                placement_for_dialog.absolute_rotation_y,
                placement_for_dialog.absolute_rotation_z};
            bool orientation_from_reference = false;
            const bool placement_valid = zima::document::resolve_placement(
                placement_for_dialog, reference_geometry,
                &placement_base_rotation, &orientation_from_reference);
            construction_reference_geometry_ = std::move(reference_geometry);

            const auto constraint_state =
                zima::document::point_constraint_state(
                    preview.references, construction_reference_geometry_, display_path.origin);
            construction_translation_dof_ = constraint_state.remaining_dof;
            dialog->set_translation_constraint_state(
                constraint_state, display_path.origin);
            const auto rotation_state =
                zima::document::orientation_constraint_state(
                    preview.references, construction_reference_geometry_, true,
                    display_path.origin);
            construction_rotation_dof_ = rotation_state.remaining_dof;
            dialog->set_rotation_constraint_state(rotation_state);
            dialog->set_orientation_base_rotation(
                placement_base_rotation, orientation_from_reference);
            dialog->set_resolved_rotation(
                {placement_for_dialog.rotation_x,
                 placement_for_dialog.rotation_y,
                 placement_for_dialog.rotation_z},
                placement_valid);

            std::set<std::string> preview_owners{
                resolved->id, display_path.id, display_path.entity_id,
                display_path.container_origin.id};
            for (const auto& point : display_path.curve_points) {
                preview_owners.insert(point.id);
                preview_owners.insert(point.entity_id);
                preview_owners.insert(point.container_origin.id);
            }
            viewer_->set_feature_preview_owners(preview_owners);
            preserve_view_on_refresh_ = true;
            construction_preview_in_overlay_=retain_curve_input&&retain_curve_input();
            refresh_scene({},true,construction_preview_in_overlay_?retain_curve_input:std::function<bool()>{});
            if(construction_preview_in_overlay_&&retain_curve_input()) {
                viewer_->set_transient_context_mesh(*construction_preview_mesh_);
                viewer_->set_transient_dimensions(construction_preview_mesh_->dimensions);
            }
            if (!pending_construction_reference_index_) {
                tree_->setProperty("commandSelectionActive", false);
                set_construction_properties_dimension_selection();
            }
        });

    // set_preview_callback initializes the Sweep reference geometry.
    track_tree_edit(dialog);

    viewer_->set_editing_origin_visible(true);
    connect(dialog, &QObject::destroyed, this, [this, dialog, retain_curve_input] {
        if (properties_dialog_ == dialog) properties_dialog_ = nullptr;
        if (construction_reference_dialog_ == dialog)
            construction_reference_dialog_ = nullptr;
        if (curve_axis_dialog_ == dialog) curve_axis_dialog_ = nullptr;
        construction_dimension_object_id_.clear();
        pending_curve_axis_index_.reset();
        pending_construction_reference_index_.reset();
        construction_reference_auto_advance_ = false;
        construction_preview_mesh_.reset();
        if(construction_preview_in_overlay_) {
            viewer_->set_transient_context_mesh({});viewer_->set_transient_dimensions({});
            construction_preview_in_overlay_=false;
        }
        construction_parameter_preview_.reset();
        construction_reference_geometry_ = {};
        part_rollback_.reset();
        tree_->setProperty("commandSelectionActive", false);
        viewer_->set_transient_edges({});
        viewer_->set_feature_preview_owners({});
        viewer_->set_editing_origin_visible(false);
        viewer_->set_candidate_filter({});
        viewer_->set_selection_contract({});
        viewer_->clear_selection();
        viewer_->set_constraint_reference_highlights({}, {});
        refresh_tabs();
        preserve_view_on_refresh_ = true;
        refresh_scene({},true,retain_curve_input);
    });
    dialog->show();
    const auto first = dialog->first_empty_position_index();
    if (first < 3) {
        start_construction_reference_selection(first, true);
    } else {
        tree_->setProperty("commandSelectionActive", false);
        set_construction_properties_dimension_selection();
    }
}

} // namespace zima::app
