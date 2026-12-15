#include "workspace_internal.hpp"

#include "../component_translation_control.hpp"
#include "../motion_control_presentation.hpp"

namespace zima::app {
using namespace workspace_detail;

void AssemblyWorkspaceWindow::prepare_component_motion_preview(const assembly::AssemblyDocument& document) {
    end_component_motion_preview();
    component_motion_context_=std::make_shared<assembly::ComponentPlacementContext>(document);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DISABLE_COMPONENT_MOTION")||
            document.document_id!=workspace_.active_document_id()||
            (document.document_id!=workspace_.displayed_document_id()&&
                (!component_drag_document_||workspace_.active_occurrence_path().empty()))||
            !active_sketch_id_.empty()||
            viewer_->rigid_motion_active())return;
    component_motion_base_=document;
    component_motion_publication_=viewer_->base_mesh_revision();
}

bool AssemblyWorkspaceWindow::update_component_motion_preview(const assembly::AssemblyDocument& document,
        kernel::Vec3 grip,std::vector<std::pair<kernel::Vec3,kernel::Vec3>> guides,std::string value_label) {
    if(!component_motion_base_)return false;
    const auto& base=*component_motion_base_;
    const auto& active=workspace_.active_occurrence_path();
    if(base.document_id!=workspace_.active_document_id()||document.document_id!=base.document_id||
            (active.empty()?base.document_id!=workspace_.displayed_document_id():
                !component_drag_document_||component_drag_instance_path_!=
                    assembly::InstancePath::decode(active).child(component_drag_occurrence_id_).encoded())||
            viewer_->base_mesh_revision()!=component_motion_publication_||
            base.components.size()!=document.components.size()) {
        end_component_motion_preview();return false;
    }
    const auto pose=[](const assembly::ComponentPlacement& p) {
        return kernel::RigidTransform{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
    };
    // Only solved occurrence frames may change. Geometry/source/visibility
    // changes must return to the ordinary publication and exact reference path.
    for(std::size_t i=0;i<base.components.size();++i) {
        const auto& a=base.components[i];const auto& b=document.components[i];
        if(a.occurrence_id!=b.occurrence_id||a.source_document_id!=b.source_document_id||
                a.visible!=b.visible||a.suppressed!=b.suppressed||
                !a.calculated_source.shares_with(b.calculated_source)) {
            end_component_motion_preview();return false;
        }
    }
    // The solver and the grip operate in the immediate owner's coordinates.
    // The retained GPU packet is in the displayed top-level frame.
    const auto prefix=assembly::InstancePath::decode(active);
    kernel::RigidTransform parent;
    if(!active.empty()) {
        for(const auto& frame:workspace_.occurrence_placements(workspace_.displayed_document_id(),prefix))
            parent=parent*kernel::RigidTransform{kernel::inertia_frame(frame.rotation_degrees),frame.translation};
        grip=parent.point(grip);
        for(auto& [a,b]:guides){a=parent.point(a);b=parent.point(b);}
    }
    if(component_motion_ids_.empty()) {
        const auto suppressed=base.effectively_suppressed_occurrences();
        std::vector<std::string> paths;
        // Discover visible paths once instead of rescanning every triangle
        // and wire for every component on the first pointer sample.
        std::set<std::string_view> visible;
        std::string_view previous;
        const auto remember=[&](std::string_view path) {
            if(path!=previous&&path.starts_with(active))visible.insert(path);
            previous=path;
        };
        const auto& mesh=viewer_->mesh();
        for(const auto& face:mesh.triangle_references)remember(face.instance_path.get());
        for(const auto& edge:mesh.edges)remember(edge.reference.instance_path.get());
        for(const auto& item:base.components) {
            if(!item.visible||suppressed.contains(item.occurrence_id))continue;
            const auto path=prefix.child(item.occurrence_id).encoded();
            const auto first=visible.lower_bound(path);
            if(first==visible.end()||!first->starts_with(path))continue;
            paths.push_back(path);component_motion_ids_.push_back(item.occurrence_id);
        }
        if(paths.empty()||!viewer_->begin_rigid_motion(std::move(paths))) {
            component_motion_ids_.clear();component_motion_base_.reset();return false;
        }
        viewer_->set_motion_control_callbacks([this]()->std::optional<viewer::MotionControl> {
            if(!component_motion_base_)return {};
            viewer::MotionControl control;control.grip=component_motion_grip_;control.guides=component_motion_guides_;control.value_label=component_motion_value_label_;control.purple_guides=true;return control;
        },{},{},{});
    }
    std::vector<kernel::RigidTransform> poses;poses.reserve(component_motion_ids_.size());
    for(const auto& id:component_motion_ids_) {
        const auto& now=document.find_occurrence(id)->placement;
        const auto& start=base.find_occurrence(id)->placement;
        if(now==start){poses.emplace_back();continue;}
        const auto change=pose(now)*pose(start).inverse();
        poses.push_back(active.empty()?change:parent*change*parent.inverse());
    }
    component_motion_grip_=grip;component_motion_guides_=std::move(guides);
    component_motion_value_label_=std::move(value_label);
    if(viewer_->set_rigid_motion_poses(poses))return true;
    end_component_motion_preview();return false;
}

bool AssemblyWorkspaceWindow::end_component_motion_preview() {
    const bool active=!component_motion_ids_.empty();
    if(active)viewer_->end_rigid_motion();
    component_motion_base_.reset();component_motion_ids_.clear();component_motion_guides_.clear();
    component_motion_value_label_.clear();
    component_motion_context_.reset();
    return active;
}

void AssemblyWorkspaceWindow::set_component_translation_handle(const assembly::AssemblyDocument& document,
        const assembly::PartOccurrence& occurrence,const std::string& instance_path,bool enabled) {
    if(!enabled){viewer_->set_component_origin_handle(std::nullopt);return;}
    const bool dragging=component_drag_document_&&component_drag_occurrence_id_==occurrence.occurrence_id&&
        component_drag_document_id_==document.document_id;
    auto guides=dragging?component_drag_control_guides_:component_translation_guides(document,occurrence);
    const auto prefix=assembly::InstancePath::decode(instance_path).parent().value_or(assembly::InstancePath{});
    if(!prefix.occurrence_ids.empty())for(auto& [a,b]:guides) {
        a=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),prefix,a);
        b=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),prefix,b);
    }
    std::string label;
    for(const auto& row:occurrence.placement_references)if(bounded_translation_row(row)) {
        if(!label.empty())label+=" / ";label+=motion_value_label(*viewer_,row.offset,false);
    }
    if(dragging&&label.empty())label=motion_value_label(*viewer_,std::hypot(
        occurrence.placement.x-component_drag_start_local_origin_.x,
        occurrence.placement.y-component_drag_start_local_origin_.y,
        occurrence.placement.z-component_drag_start_local_origin_.z),false);
    viewer_->set_component_origin_handle(viewer::EdgeKey{occurrence.source_document_id+":origin","origin:point",instance_path},std::move(guides),std::move(label));
}

void AssemblyWorkspaceWindow::set_selected_component_origin(const std::string& instance_path) {
    if (component_placement_dialog_) return;
    selected_component_origin_path_.clear();
    viewer_->set_component_origin_handle(std::nullopt);
    if (properties_dialog_ || instance_path.empty()) return;
    try {
        const auto path=zima::assembly::InstancePath::decode(instance_path);
        const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),path);
        if (!address || address->owner_assembly_document_id!=workspace_.active_document_id() ||
            path.parent().value_or(zima::assembly::InstancePath{}).encoded()!=workspace_.active_occurrence_path()) return;
        const auto* owner=workspace_.open_assembly(address->owner_assembly_document_id);
        const auto* occurrence=owner?owner->session.document().find_occurrence(address->occurrence_id):nullptr;
        if (!occurrence || occurrence->derived_copy || occurrence->source_kind==zima::assembly::ComponentSourceKind::Pattern) return;
        if(!component_translation_control(*occurrence,owner->session.document().component_constraint_state(occurrence->occurrence_id)))return;
        selected_component_origin_path_=instance_path;
        set_component_translation_handle(owner->session.document(),*occurrence,instance_path,true);
    } catch (const std::exception&) { return; }
}

bool AssemblyWorkspaceWindow::begin_component_drag(
    const zima::viewer::ViewerCandidate& candidate,
    const zima::kernel::Vec3& scene_origin,
    const zima::kernel::Vec3& scene_direction) {
    const auto path=component_placement_dialog_?properties_dialog_instance_path_:selected_component_origin_path_;
    if (path.empty() || candidate.instance_path!=path ||
        (properties_dialog_ && !component_placement_dialog_) ||
        placement_reference_drag_document_ || sketch_drag_document_ || assembly_sketch_drag_document_) return false;
    const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(path));
    if (!address) return false;
    auto* assembly=workspace_.open_assembly(address->owner_assembly_document_id);
    if (!assembly) return false;
    const auto* stored=assembly->session.document().find_occurrence(address->occurrence_id);
    if (!stored) return false;
    const auto pending=component_placement_dialog_?component_placement_dialog_->pending_value():*stored;
    const bool origin_handle = candidate.kind == zima::viewer::CandidateKind::Vertex &&
        candidate.owner_id == pending.source_document_id + ":origin" && candidate.semantic_key == "origin:point";
    if (!origin_handle && (!component_placement_dialog_ || candidate.kind != zima::viewer::CandidateKind::Occurrence)) return false;
    if (pending.grounded || pending.derived_copy) return false;
    auto baseline = assembly->session.document();
    auto* occurrence = baseline.find_occurrence(pending.occurrence_id);
    if (!occurrence) return false;
    *occurrence = pending;
    try { assembly::ComponentPlacementContext(baseline).solve(baseline,pending.occurrence_id,false); }
    catch (const std::exception&) { return false; }
    const auto freedom = baseline.component_constraint_state(pending.occurrence_id);
    if (!component_translation_control(*occurrence,freedom,component_placement_dialog_ ? &baseline : nullptr)) return false;
    auto ray_origin = scene_origin, ray_direction = scene_direction;
    const auto prefix = zima::assembly::InstancePath::decode(path)
        .parent().value_or(zima::assembly::InstancePath{});
    if (!prefix.occurrence_ids.empty()) {
        ray_origin = workspace_.occurrence_point_from_scene(workspace_.displayed_document_id(),prefix,scene_origin);
        ray_direction = workspace_.occurrence_direction_from_scene(workspace_.displayed_document_id(),prefix,scene_direction);
    }
    const double ray_length = std::hypot(ray_direction.x,ray_direction.y,ray_direction.z);
    if (ray_length <= 1e-12) return false;
    component_drag_start_local_origin_ = {occurrence->placement.x,occurrence->placement.y,occurrence->placement.z};
    component_drag_document_ = std::move(baseline);
    prepare_component_motion_preview(*component_drag_document_);
    component_drag_control_guides_=component_translation_guides(*component_drag_document_,*component_drag_document_->find_occurrence(pending.occurrence_id));
    // Prepare the exact translation subspace once per gesture. Snapping its
    // orthonormal coordinates keeps oblique sliders on their native axis.
    component_drag_axes_.clear();
    for(const kernel::Vec3 basis:{kernel::Vec3{1,0,0},kernel::Vec3{0,1,0},kernel::Vec3{0,0,1}}) {
        auto axis=component_drag_document_->component_drag_translation(pending.occurrence_id,basis);
        for(const auto& known:component_drag_axes_) {const double amount=axis.x*known.x+axis.y*known.y+axis.z*known.z;axis={axis.x-known.x*amount,axis.y-known.y*amount,axis.z-known.z*amount};}
        const double length=std::hypot(axis.x,axis.y,axis.z);if(length>1e-8)component_drag_axes_.push_back({axis.x/length,axis.y/length,axis.z/length});
    }
    component_drag_preview_.reset();
    component_drag_preview_publication_=viewer_->base_mesh_revision();
    component_drag_document_id_=address->owner_assembly_document_id;
    component_drag_instance_path_=path;
    component_drag_occurrence_id_ = pending.occurrence_id;
    component_drag_plane_point_ = component_drag_start_local_origin_;
    component_drag_plane_normal_ = {ray_direction.x/ray_length,ray_direction.y/ray_length,ray_direction.z/ray_length};
    const zima::kernel::Vec3 delta{component_drag_plane_point_.x-ray_origin.x,
        component_drag_plane_point_.y-ray_origin.y,component_drag_plane_point_.z-ray_origin.z};
    // Use the identical ray/plane equation at press and at subsequent samples.
    // A viewer ray is normalized in float; substituting the double-normalized
    // plane normal here created a tiny nonzero move on returning to that ray.
    const double denominator=ray_direction.x*component_drag_plane_normal_.x+
        ray_direction.y*component_drag_plane_normal_.y+ray_direction.z*component_drag_plane_normal_.z;
    const double t = (delta.x*component_drag_plane_normal_.x + delta.y*component_drag_plane_normal_.y + delta.z*component_drag_plane_normal_.z)/denominator;
    component_drag_start_hit_ = {ray_origin.x+t*ray_direction.x,
        ray_origin.y+t*ray_direction.y,ray_origin.z+t*ray_direction.z};
    discard_component_drag_history_scene();
    if(!component_placement_dialog_ && active_sketch_id_.empty() &&
            construction_dimension_object_id_.empty() &&
            workspace_.active_document_id()==component_drag_document_id_ &&
            workspace_.displayed_document_id()==component_drag_document_id_ &&
            workspace_.active_occurrence_path().empty()) {
        ComponentDragHistoryScene saved;
        saved.document_id=component_drag_document_id_;saved.runtime_identity=assembly->runtime_identity;
        saved.before_revision=assembly->session.revision();saved.generation=assembly->session.data_generation();
        saved.publication=viewer_->base_mesh_revision();
        saved.before_key="component-drag-before:"+saved.document_id;
        saved.after_key="component-drag-after:"+saved.document_id;
        if(viewer_->retain_scene_on_replacement(saved.before_key))component_drag_history_scene_=std::move(saved);
    }
    state_->setText(component_placement_dialog_
        ? tr("Drag within the constraints and limits; OK confirms the position.")
        : tr("Drag within the constraints and limits; release saves the move, Escape cancels it."));
    return true;
}

void AssemblyWorkspaceWindow::update_component_drag(
    const zima::kernel::Vec3& scene_origin,
    const zima::kernel::Vec3& scene_direction) {
    if (!component_drag_document_) return;
    auto ray_origin = scene_origin, direction = scene_direction;
    const auto prefix = zima::assembly::InstancePath::decode(component_drag_instance_path_)
        .parent().value_or(zima::assembly::InstancePath{});
    if (!prefix.occurrence_ids.empty()) {
        ray_origin = workspace_.occurrence_point_from_scene(workspace_.displayed_document_id(),prefix,scene_origin);
        direction = workspace_.occurrence_direction_from_scene(workspace_.displayed_document_id(),prefix,scene_direction);
    }
    const zima::kernel::Vec3 to_plane{component_drag_plane_point_.x-ray_origin.x,
        component_drag_plane_point_.y-ray_origin.y,component_drag_plane_point_.z-ray_origin.z};
    const double denominator = direction.x*component_drag_plane_normal_.x +
        direction.y*component_drag_plane_normal_.y + direction.z*component_drag_plane_normal_.z;
    if (std::abs(denominator)<=1e-12) return;
    const double t=(to_plane.x*component_drag_plane_normal_.x + to_plane.y*component_drag_plane_normal_.y +
        to_plane.z*component_drag_plane_normal_.z)/denominator;
    const zima::kernel::Vec3 delta{ray_origin.x+t*direction.x-component_drag_start_hit_.x,
        ray_origin.y+t*direction.y-component_drag_start_hit_.y,
        ray_origin.z+t*direction.z-component_drag_start_hit_.z};
    kernel::Vec3 allowed{};
    for(const auto& axis:component_drag_axes_) {const auto step=std::round(delta.x*axis.x+delta.y*axis.y+delta.z*axis.z);allowed.x+=axis.x*step;allowed.y+=axis.y*step;allowed.z+=axis.z*step;}
    auto placement = component_drag_document_->find_occurrence(component_drag_occurrence_id_)->placement;
    placement.x += allowed.x; placement.y += allowed.y; placement.z += allowed.z;
    auto preview=*component_drag_document_;
    auto* moved=preview.find_occurrence(component_drag_occurrence_id_);moved->placement=placement;
    try {
        // The same origin grip edits only explicitly bounded, unlocked driving
        // distances. Project the requested displacement onto each exact target
        // normal; the ordinary solver retains the remaining constraints/locks.
        for(auto& row:moved->placement_references)if(bounded_translation_row(row)) {
            const auto target=component_drag_document_->resolve_plane(row.target_reference);
            if(target.status!=assembly::MateStatus::Valid)return;
            const auto n=target.plane.normal;const double length=std::hypot(n.x,n.y,n.z);
            if(length<=1e-12)return;
            row.offset+=std::round((delta.x*n.x+delta.y*n.y+delta.z*n.z)/length);
            if(row.lower_limit)row.offset=std::max(row.offset,*row.lower_limit);
            if(row.upper_limit)row.offset=std::min(row.offset,*row.upper_limit);
        }
        if(component_placement_dialog_) {
            component_placement_dialog_->set_pending_motion(*moved);
        }else {
            if(component_motion_context_&&component_motion_context_->matches(preview))
                component_motion_context_->solve(preview,component_drag_occurrence_id_,false);
            else assembly::ComponentPlacementContext(preview).solve(preview,component_drag_occurrence_id_,false);
            bool translated=false;
            const auto& solved=preview.find_occurrence(component_drag_occurrence_id_)->placement;
            std::string label;for(const auto& row:moved->placement_references)if(bounded_translation_row(row)){if(!label.empty())label+=" / ";label+=motion_value_label(*viewer_,row.offset,false);}
            if(label.empty())label=motion_value_label(*viewer_,std::hypot(solved.x-component_drag_start_local_origin_.x,solved.y-component_drag_start_local_origin_.y,solved.z-component_drag_start_local_origin_.z),false);
            if(update_component_motion_preview(preview,{solved.x,solved.y,solved.z},component_drag_control_guides_,std::move(label))) {
                component_drag_preview_=std::move(preview);return;
            }
            set_component_translation_handle(preview,*moved,component_drag_instance_path_,true);
            const auto& previous_document=component_drag_preview_?*component_drag_preview_:*component_drag_document_;
            if(prefix.occurrence_ids.empty()&&component_drag_history_scene_&&
                    component_drag_preview_publication_==viewer_->base_mesh_revision()&&
                    preview.components.size()==previous_document.components.size()) {
                const auto& previous=previous_document.find_occurrence(component_drag_occurrence_id_)->placement;
                const auto& current=preview.find_occurrence(component_drag_occurrence_id_)->placement;
                auto translated_placement=previous;
                translated_placement.x=current.x;translated_placement.y=current.y;translated_placement.z=current.z;
                const bool single_translation=translated_placement==current&&
                    std::ranges::equal(preview.components,previous_document.components,[&](const auto& a,const auto& b) {
                        return a.occurrence_id==b.occurrence_id&&
                            (a.occurrence_id==component_drag_occurrence_id_||a.placement==b.placement);
                    });
                if(single_translation) {
                    std::array<std::size_t,2> source_tail{};
                    // build_scene places owning-Assembly datums first, then
                    // appends component packets. Preserve even unused source
                    // samples, whose ownership cannot be inferred from faces.
                    if(!preview.components.empty()&&preview.components.back().occurrence_id==component_drag_occurrence_id_&&
                            !preview.owns_component_result(component_drag_occurrence_id_)) {
                        const auto& source=preview.components.back().calculated_source->mesh;
                        source_tail={source.vertices.size(),source.original_references.vertices.size()};
                        if(preview.components.back().source_kind==assembly::ComponentSourceKind::Part) {
                            const auto origin=document::PartDocument{}.origin_viewer_mesh();
                            source_tail[0]+=origin.vertices.size();source_tail[1]+=origin.original_references.vertices.size();
                        }
                    }
                    translated=viewer_->translate_prepared_occurrence(component_drag_instance_path_,
                        {current.x-previous.x,current.y-previous.y,current.z-previous.z},source_tail);
                }
            }
            if(!translated)viewer_->set_mesh(prefix.occurrence_ids.empty()?preview.build_scene():
                workspace_.build_scene_with_assembly_override(workspace_.displayed_document_id(),prefix,preview),false);
            component_drag_preview_publication_=viewer_->base_mesh_revision();
            component_drag_preview_=std::move(preview);
        }
    } catch (const std::exception&) { return; }
}

void AssemblyWorkspaceWindow::end_component_drag() {
    // An open dialog owns OK/Cancel. Without a dialog, release is one undoable
    // placement transaction; intermediate pointer samples never enter history.
    const auto path=component_drag_instance_path_;
    const auto context=component_motion_context_;
    const bool motion_preview=end_component_motion_preview();
    bool committed=false;
    std::optional<std::uint64_t> committed_geometry;
    std::function<bool()> retain_preview;
    if (!component_placement_dialog_ && component_drag_preview_ && component_drag_document_) {
        const auto& start=*component_drag_document_->find_occurrence(component_drag_occurrence_id_);
        const auto& finish=*component_drag_preview_->find_occurrence(component_drag_occurrence_id_);
        if (start.placement!=finish.placement||start.placement_references!=finish.placement_references) {
            if (auto* assembly=workspace_.open_assembly(component_drag_document_id_)) {
                try {
                if(context&&!context->matches(assembly->session.document()))throw std::runtime_error("The document changed while component properties were open.");
                const auto affected=context?context->solve(*component_drag_preview_,component_drag_occurrence_id_):
                    assembly::ComponentPlacementContext(*component_drag_preview_).solve(*component_drag_preview_,component_drag_occurrence_id_);
                const auto previous_generation=assembly->session.data_generation();
                const bool complete_root_preview=affected==1&&!motion_preview&&component_drag_history_scene_&&
                    component_drag_history_scene_->runtime_identity==assembly->runtime_identity&&
                    component_drag_history_scene_->generation==previous_generation&&
                    component_drag_preview_->sketches.empty()&&visible_local_origin_ids_.empty()&&
                    !assembly_cut_rollback_&&!part_rollback_&&!derived_copy_assembly_preview_;
                assembly->session.commit(std::move(*component_drag_preview_));committed=true;
                // Keep the exact one-transaction guard. The subsequent source
                // refresh may initialize appearance metadata without changing
                // the occurrence hierarchy or any immutable geometry packet.
                if(component_drag_history_scene_&&component_drag_history_scene_->generation==previous_generation&&
                        assembly->session.data_generation()==previous_generation+1)
                    committed_geometry=assembly->session.source_geometry_generation();
                if(complete_root_preview) {
                    const auto identity=assembly->runtime_identity;
                    const auto generation=assembly->session.data_generation();
                    const auto publication=viewer_->base_mesh_revision();
                    const auto id=component_drag_document_id_;
                    // The last pointer sample already published this exact
                    // solved document. Refresh normal Tree/commands and source
                    // dependencies, but do not rebuild the same material again.
                    retain_preview=[this,id,identity,generation,publication] {
                        const auto* source=workspace_.open_assembly(id);
                        return source&&source->runtime_identity==identity&&
                            source->session.data_generation()==generation&&
                            workspace_.active_document_id()==id&&workspace_.displayed_document_id()==id&&
                            workspace_.active_occurrence_path().empty()&&!properties_dialog_&&
                            active_sketch_id_.empty()&&viewer_->base_mesh_revision()==publication;
                    };
                    // This transaction changes placement only; the complete
                    // appearance map and its exact occurrence paths are valid.
                    // A subsequent source refresh still invalidates these stamps.
                    if(applied_assembly_appearance_&&applied_assembly_appearance_->displayed==id)
                        for(auto& [runtime,stamp]:applied_assembly_appearance_->sources)
                            if(runtime==identity&&stamp==previous_generation)stamp=generation;
                    if(appearance_preview_paths_&&appearance_preview_paths_->source==identity&&
                            appearance_preview_paths_->generation==previous_generation)
                        appearance_preview_paths_->generation=generation;
                }
                }catch(const std::exception& error){state_->setText(tr(error.what()));}
            }
        }
    }
    component_drag_document_.reset();component_drag_preview_.reset();
    component_drag_occurrence_id_.clear();component_drag_document_id_.clear();component_drag_instance_path_.clear();
    if (committed) {
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain_preview);select_occurrence(path);
        set_selected_component_origin(path);
        if(component_drag_history_scene_) {
            auto& saved=*component_drag_history_scene_;
            const auto* source=workspace_.open_assembly(saved.document_id);
            if(source&&source->runtime_identity==saved.runtime_identity&&
                    committed_geometry&&source->session.source_geometry_generation()==*committed_geometry&&
                    viewer_->has_retained_scene(saved.before_key)) {
                saved.after_revision=source->session.revision();saved.generation=source->session.data_generation();
                saved.publication=viewer_->base_mesh_revision();saved.ready=true;saved.at_after=true;
            } else discard_component_drag_history_scene();
        }
    } else {
        discard_component_drag_history_scene();
        if(component_placement_dialog_) {
            component_motion_context_=context;
            component_placement_dialog_->set_pending_placement(component_placement_dialog_->pending_value().placement);
            component_motion_context_.reset();
        }else if(motion_preview) {
            // Returning to the initial pose, cancellation and a rejected
            // commit restore geometry without fitting the user's camera.
            preserve_view_on_refresh_=true;refresh_scene();
        }
    }
}

void AssemblyWorkspaceWindow::discard_component_drag_history_scene() {
    if(!component_drag_history_scene_)return;
    viewer_->discard_retained_scene(component_drag_history_scene_->before_key);
    viewer_->discard_retained_scene(component_drag_history_scene_->after_key);
    component_drag_history_scene_.reset();
}

bool AssemblyWorkspaceWindow::component_drag_history_scene_matches(bool redo) const {
    if(!component_drag_history_scene_||properties_dialog_||!active_sketch_id_.empty()||
            !construction_dimension_object_id_.empty()||part_rollback_||assembly_cut_rollback_||
            derived_copy_assembly_preview_)return false;
    const auto& saved=*component_drag_history_scene_;
    const auto* source=workspace_.open_assembly(saved.document_id);
    return saved.ready&&saved.at_after!=redo&&source&&source->runtime_identity==saved.runtime_identity&&
        workspace_.active_document_id()==saved.document_id&&workspace_.displayed_document_id()==saved.document_id&&
        workspace_.active_occurrence_path().empty()&&source->session.data_generation()==saved.generation&&
        source->session.revision()==(redo?saved.before_revision:saved.after_revision)&&
        viewer_->base_mesh_revision()==saved.publication&&
        viewer_->has_retained_scene(redo?saved.after_key:saved.before_key);
}

std::function<bool()> AssemblyWorkspaceWindow::restore_component_drag_history_scene(bool redo) {
    if(!component_drag_history_scene_)return {};
    auto expected=*component_drag_history_scene_;
    const auto* source=workspace_.open_assembly(expected.document_id);
    const auto revision=redo?expected.after_revision:expected.before_revision;
    // A history step advances exactly once. Dependency publications or any
    // intervening source edit invalidate reuse instead of displaying stale data.
    if(!source||source->runtime_identity!=expected.runtime_identity||
            source->session.revision()!=revision||source->session.data_generation()!=expected.generation+1) {
        discard_component_drag_history_scene();return {};
    }
    // This exact transaction changes only component placements. Style values
    // and occurrence identities are unchanged. Advance their existing stamps;
    // refresh_scene still checks all source generations after its normal source
    // refresh, so an external geometry/style change takes the ordinary path.
    if(applied_assembly_appearance_&&applied_assembly_appearance_->displayed==expected.document_id)
        for(auto& [identity,generation]:applied_assembly_appearance_->sources)
            if(identity==expected.runtime_identity&&generation==expected.generation)++generation;
    if(appearance_preview_paths_&&appearance_preview_paths_->source==expected.runtime_identity&&
            appearance_preview_paths_->generation==expected.generation)++appearance_preview_paths_->generation;
    const auto geometry=source->session.source_geometry_generation();
    return [this,expected,revision,redo,geometry] {
        const auto* current=workspace_.open_assembly(expected.document_id);
        if(!current||current->runtime_identity!=expected.runtime_identity||
                current->session.revision()!=revision||current->session.source_geometry_generation()!=geometry||
                workspace_.active_document_id()!=expected.document_id||workspace_.displayed_document_id()!=expected.document_id||
                !workspace_.active_occurrence_path().empty()||viewer_->base_mesh_revision()!=expected.publication||
                !viewer_->restore_retained_scene(redo?expected.after_key:expected.before_key,
                    redo?expected.before_key:expected.after_key)) {
            discard_component_drag_history_scene();return false;
        }
        component_drag_history_scene_=expected;
        component_drag_history_scene_->generation=current->session.data_generation();
        component_drag_history_scene_->at_after=redo;
        component_drag_history_scene_->publication=viewer_->base_mesh_revision();
        return true;
    };
}

} // namespace zima::app
