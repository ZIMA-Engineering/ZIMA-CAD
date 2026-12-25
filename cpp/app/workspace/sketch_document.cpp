#include <zima/workspace/assembly_scene.hpp>
#include <zima/assembly/scene_composition.hpp>
#include "workspace_internal.hpp"
#include "sketch_check_dialog.hpp"
#include <QElapsedTimer>
#include <zima/document/bend.hpp>
#include "../sketch_point_pick_priority.hpp"
#include "../occurrence_annotation_mesh.hpp"
#include "../surface_wire_visibility.hpp"
#include "../sketch_external_reference_kind.hpp"
#include "../assembly_scene_reference.hpp"
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/sketch_reference_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <cstdio>

namespace zima::app {
using namespace workspace_detail;


void AssemblyWorkspaceWindow::set_sketch_external_reference_mode(bool enabled) {
    const bool was_active = sketch_external_reference_active_;
    const bool requested_profile_mode = sketch_external_profile_active_;
    const bool requested_intersection_mode=sketch_external_intersection_active_;
    if (enabled) {
        if (properties_dialog_ != nullptr || active_sketch_id_.empty()) {
            enabled = false;
        } else if (active_sketch() == nullptr) enabled = false;
    }
    if (enabled) {
        cancel_sketch_segment();
        sketch_external_profile_active_ = requested_profile_mode;
        sketch_external_intersection_active_=requested_intersection_mode;
        sketch_external_reference_active_ = true;
        selected_sketch_segment_id_.clear();
        selected_sketch_circle_id_.clear();
        selected_sketch_arc_id_.clear();
        selected_sketch_ellipse_id_.clear();
        selected_sketch_elliptical_arc_id_.clear();
        selected_sketch_bspline_id_.clear();
        selected_sketch_text_id_.clear();
        selected_sketch_external_reference_id_.clear();
        selected_sketch_point_id_.clear();
        selection_action_->setChecked(true);
        viewer_->clear_selection();
    } else {
        sketch_external_reference_active_ = false;
        selected_sketch_external_reference_id_.clear();
    }
    {
        const QSignalBlocker blocker(sketch_external_reference_action_);
        sketch_external_reference_action_->setChecked(
            enabled && !sketch_external_profile_active_&&!sketch_external_intersection_active_);
    }
    {
        const QSignalBlocker blocker(sketch_external_profile_action_);
        sketch_external_profile_action_->setChecked(
            enabled && sketch_external_profile_active_&&!sketch_external_intersection_active_);
    }
    for(auto* action:{sketch_intersection_reference_action_,sketch_intersection_profile_action_}) {
        const QSignalBlocker blocker(action);
        action->setChecked(enabled&&sketch_external_intersection_active_&&
            (action==sketch_intersection_profile_action_)==sketch_external_profile_active_);
    }
    if (!enabled) {sketch_external_profile_active_ = false;sketch_external_intersection_active_=false;
        sketch_intersection_choices_.clear();sketch_intersection_inputs_.reset();}
    if (enabled || was_active) {
        preserve_view_on_refresh_ = true;
        refresh_scene();
        state_->setText(enabled
            ? sketch_external_intersection_active_
                ? tr("Intersection: select a source face or curve.")
                : sketch_external_profile_active_
                ? tr("Reference → obrys: vyberte hranu, kruhovou plochu nebo obrysovou křivku.")
                : tr("Reference: vyberte hranu, obrysovou křivku, vrchol, osu "
                     "nebo rovinu. Pravým tlačítkem lze přepínat kandidáty.")
            : tr("Režim referencí byl ukončen."));
    }
}

void AssemblyWorkspaceWindow::accept_sketch_external_reference(
    const zima::viewer::ViewerCandidate& candidate) {
    if(sketch_external_reference_active_&&sketch_external_intersection_active_){accept_sketch_intersection_reference(candidate);return;}
    const auto kind=sketch_external_reference_kind(candidate);
    if (!sketch_external_reference_active_ ||
        (sketch_external_profile_active_ &&
         candidate.kind != zima::viewer::CandidateKind::Edge&&
         candidate.kind != zima::viewer::CandidateKind::SketchSegment&&
         candidate.kind != zima::viewer::CandidateKind::SketchCurve&&
         candidate.kind != zima::viewer::CandidateKind::Face) ||
        !sketch_external_reference_has_stable_geometry(candidate,sketch_external_profile_active_,false,&viewer_->mesh()) ||
        !kind) return;
    try {
        const auto* active=active_sketch();if(!active)return;
        const auto owner=workspace_.active_document_id();auto pending=*active;
        const auto source=sketch_external_reference_source_candidate(candidate);
        auto path=candidate.instance_path;
        if(workspace_.open_assembly(owner)&&owner!=workspace_.displayed_document_id()) {
            const auto& prefix=workspace_.active_occurrence_path();
            if(prefix.empty()||!path.starts_with(prefix))throw std::invalid_argument(
                "External reference requires an exact component occurrence");
            path.erase(0,prefix.size());
        }
        const bool body_edge=candidate.kind==viewer::CandidateKind::Edge&&
            !sketcher::is_face_curve_key(source.semantic_key)&&
            (sketch_external_profile_active_||
             (candidate.geometry==viewer::CandidateGeometry::Display&&
              sketcher::is_edge_treatment_body_edge_key(source.semantic_key)));
        auto reference=[&] {
            if(is_owned_sketch_reference(source)) {
                auto reference=sketcher::Sketch::create_external_reference(*kind);
                reference.source_document_id=owner;reference.source_owner_id=source.owner_id;
                reference.source_semantic_key=source.semantic_key;
                workspace::populate_external_reference_cache(pending,reference,owned_sketch_reference_geometry_);
                return reference;
            }
            if(is_loft_profile_point_reference(source)) {
                // Only real points of preceding owned profiles are published
                // by this command-local draft context. Use the ordinary exact
                // projection and persisted reference representation.
                auto point=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
                point.source_document_id=owner;point.source_owner_id=source.owner_id;point.source_semantic_key=source.semantic_key;
                workspace::populate_external_reference_cache(pending,point,loft_profile_reference_geometry_);
                return point;
            }
            return workspace::prepare_sketch_external_reference(workspace_,owner,pending,*kind,
                source.owner_id,source.semantic_key,path,sketch_reference_draft_body_id(),section_dialog_!=nullptr,body_edge);
        }();
        if(candidate.kind==viewer::CandidateKind::Face&&!reference.infinite&&
           !(reference.exact_spline&&sketcher::external_reference_circle(reference)))
            throw std::runtime_error("Source face cannot be projected into the Sketch plane");
        const auto reference_id=reference.id;
        const auto reference_kind=reference.kind;
        pending.add_external_reference(std::move(reference));
        // A finite face-outline candidate is persisted as a Face reference so
        // its source-side identity survives refresh, but it still owns the
        // same two usable endpoints as an ordinary projected edge.
        if(reference_kind==sketcher::ExternalReferenceKind::Edge||
           (reference_kind==sketcher::ExternalReferenceKind::Face&&
            sketcher::is_face_curve_key(source.semantic_key)))
            static_cast<void>(pending.add_external_edge_endpoints(reference_id));
        if(sketch_external_profile_active_)static_cast<void>(pending.add_external_profile_geometry(reference_id));
        // Drafts are local to the parent dialog. Only its final Part commit
        // publishes the derived Assembly dependency together with the Sketch.
        if(!mutate_active_sketch([&](auto& target){target=std::move(pending);}))return;
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        state_->setText(tr("Reference byla uložena. Vyberte další zdroj."));
    }catch(const std::exception& error) {
        state_->setText(tr("Referenci nelze vytvořit: %1").arg(QObject::tr(error.what())));
    }
}

AssemblyWorkspaceWindow::SketchIntersectionInputs AssemblyWorkspaceWindow::sketch_intersection_inputs() const {
    SketchIntersectionInputs result;result.document=workspace_.active_document_id();result.occurrence=workspace_.active_occurrence_path();
    if(const auto* sketch=active_sketch())result.sketch=sketch->serialized();
    for(const auto& state:workspace_.documents()) {
        if(const auto* part=std::get_if<workspace::PartState>(&state))result.generations.emplace_back(part->runtime_identity,part->session.data_generation());
        else if(const auto* assembly=std::get_if<workspace::AssemblyState>(&state))result.generations.emplace_back(assembly->runtime_identity,assembly->session.data_generation());
    }
    return result;
}
bool AssemblyWorkspaceWindow::sketch_intersection_branch_candidate(const zima::viewer::ViewerCandidate& candidate) const {
    if(candidate.kind!=viewer::CandidateKind::SketchExternalReference||candidate.owner_id!=active_sketch_id_)return false;
    return std::ranges::any_of(sketch_intersection_choices_,[&](const auto& branch) {
        return candidate.semantic_key==(sketcher::is_external_point_kind(branch.kind)?"external_point:":"external_edge:")+branch.id;
    });
}
kernel::ViewerMesh AssemblyWorkspaceWindow::sketch_intersection_choice_mesh() const {
    const auto* active=active_sketch();if(!active||sketch_intersection_choices_.empty())return {};
    auto sketch=sketcher::Sketch::create_default();sketch.id=active->id;sketch.owner_container_id=active->owner_container_id;
    sketch.plane=active->plane;sketch.plane_offset=active->plane_offset;sketch.plane_reference_owner_id=active->plane_reference_owner_id;
    sketch.resolved_origin=active->resolved_origin;sketch.resolved_x_axis=active->resolved_x_axis;
    sketch.resolved_y_axis=active->resolved_y_axis;sketch.resolved_normal=active->resolved_normal;
    sketch.external_references=sketch_intersection_choices_;
    auto mesh=place_sketch_mesh(*active,sketch.viewer_mesh());
    std::erase_if(mesh.edges,[](const auto& edge){return !edge.reference.semantic_key.starts_with("external_edge:");});
    std::erase_if(mesh.points,[&](const auto& point){return !std::ranges::any_of(sketch_intersection_choices_,[&](const auto& branch) {
        return point.reference.semantic_key=="external_point:"+branch.id;
    });});
    const auto path=workspace_.active_occurrence_path();
    const bool context=workspace_.open_assembly(workspace_.displayed_document_id())&&!path.empty();
    const auto occurrence=assembly::InstancePath::decode(path);
    for(auto& edge:mesh.edges) {
        edge.reference.instance_path=path;
        if(context)for(auto& point:edge.points)point=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),occurrence,point);
    }
    for(auto& point:mesh.points) {
        point.reference.instance_path=path;
        if(context)point.position=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),occurrence,point.position);
    }
    return mesh;
}
void AssemblyWorkspaceWindow::accept_sketch_intersection_reference(const viewer::ViewerCandidate& candidate) {
    try {
        const auto* active=active_sketch();if(!active)return;
        if(!sketch_intersection_choices_.empty()) {
            if(!sketch_intersection_inputs_||*sketch_intersection_inputs_!=sketch_intersection_inputs()) {
                sketch_intersection_choices_.clear();sketch_intersection_inputs_.reset();preserve_view_on_refresh_=true;refresh_scene();
                state_->setText(tr("The intersection source changed. Select it again."));return;
            }
            if(!sketch_intersection_branch_candidate(candidate))return;
            const auto found=std::ranges::find_if(sketch_intersection_choices_,[&](const auto& branch) {
                return candidate.semantic_key==(sketcher::is_external_point_kind(branch.kind)?"external_point:":"external_edge:")+branch.id;
            });
            auto pending=*active;const auto branch=*found;
            pending.add_external_reference(branch);
            if(sketch_external_profile_active_) {
                if(sketcher::is_external_point_kind(branch.kind)) {
                    const auto& p=branch.cached_points.front();auto point=sketcher::Sketch::create_point(p[0],p[1]);
                    const auto id=point.id;pending.points.push_back(std::move(point));
                    static_cast<void>(pending.add_point_reference_constraint(id,branch.id));
                } else static_cast<void>(pending.add_external_profile_geometry(branch.id));
            }
            if(!mutate_active_sketch([&](auto& target){target=std::move(pending);}))return;
            std::erase_if(sketch_intersection_choices_,[&](const auto& value){return value.id==branch.id;});sketch_intersection_inputs_=sketch_intersection_inputs();
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
            auto message=sketch_intersection_choices_.empty()?tr("Intersection reference saved. Select another face or curve."):
                tr("Select another intersection branch. Short middle click returns to source selection.");
            state_->setText(message);return;
        }
        if(!sketch_external_reference_has_stable_geometry(candidate,false,true))return;
        const auto source=candidate.kind==viewer::CandidateKind::Face?sketch_external_reference_source_candidate(candidate):candidate;
        auto path=candidate.instance_path;
        const auto owner=workspace_.active_document_id();
        if(workspace_.open_assembly(owner)&&owner!=workspace_.displayed_document_id()) {
            const auto& prefix=workspace_.active_occurrence_path();
            if(prefix.empty()||!path.starts_with(prefix))return;path.erase(0,prefix.size());
        }
        if(candidate.kind==viewer::CandidateKind::Face)sketch_intersection_choices_=workspace::prepare_sketch_intersection_branches(workspace_,kernel_,owner,*active,
            {candidate.owner_id,candidate.semantic_key,path},{source.owner_id,source.semantic_key,path},
            sketch_reference_draft_body_id(),section_dialog_!=nullptr);
        else if(is_owned_sketch_reference(source)&&owned_sketch_reference_parent_) {
            const auto* part=workspace_.open_part(owner);if(!part)return;
            sketch_intersection_choices_=workspace::prepare_owned_sketch_curve_intersection_branches(
                part->session.document(),*owned_sketch_reference_parent_,*active,
                {source.owner_id,source.semantic_key,{}},sketch_reference_draft_body_id());
        } else sketch_intersection_choices_=workspace::prepare_sketch_curve_intersection_branches(workspace_,owner,*active,
            {candidate.owner_id,candidate.semantic_key,path},sketch_reference_draft_body_id(),section_dialog_!=nullptr);
        if(sketch_intersection_choices_.empty()){state_->setText(tr("The selected source does not intersect the Sketch plane."));return;}
        sketch_intersection_inputs_=sketch_intersection_inputs();
        if(sketch_intersection_choices_.size()==1) {
            const auto& branch=sketch_intersection_choices_.front();auto pick=candidate;
            pick.kind=viewer::CandidateKind::SketchExternalReference;pick.owner_id=active_sketch_id_;
            pick.semantic_key=(sketcher::is_external_point_kind(branch.kind)?"external_point:":"external_edge:")+branch.id;
            accept_sketch_intersection_reference(pick);return;
        }
        preserve_view_on_refresh_=true;refresh_scene();
        state_->setText(tr("Select an intersection branch. Short middle click returns to source selection."));
    }catch(const workspace::SketchOperationError& error) {
        std::fprintf(stderr,"Sketch intersection reference: %s\n",error.what());
        state_->setText(std::string_view(error.code)=="non_unique_intersection"?tr(error.what()):
            tr("Cannot create the intersection reference. Its source or branch is unavailable."));
    }catch(const std::exception& error) {
        std::fprintf(stderr,"Sketch intersection reference: %s\n",error.what());
        state_->setText(tr("Cannot create the intersection reference. Its source or branch is unavailable."));
    }
}

void AssemblyWorkspaceWindow::align_active_sketch_view(bool fit_view) {
    const auto* part = workspace_.open_part(workspace_.active_document_id());
    const auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
    if (viewer_ == nullptr || (part == nullptr && assembly == nullptr) ||
        active_sketch_id_.empty()) return;
    // Owned, pending Sweep sketches are edited through the same active-sketch
    // accessor as ordinary document sketches, before they enter history.
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return;
    const bool first_part_sketch=[&] {
        if(part==nullptr||sketch->drawing_template)return false;
        const auto& sketches=part->session.document().sketches;
        const auto first=std::ranges::find_if(sketches,[](const auto& value) {
            return !value.drawing_template;
        });
        // A newly created first Sketch is still a command-owned draft and is
        // not in the document vector until its Properties session finishes.
        return (first!=sketches.end()&&first->id==sketch->id)||
            (first==sketches.end()&&first_empty_sketch_entry_id_==sketch->id);
    }();
    // `plane` is only the local XY/XZ/YZ choice. Once the container has
    // placement/orientation references, the real sketch plane can point in
    // any world direction; using the enum here caused Sketcher to claim a
    // normal view while retaining the oblique view shown in 03.png.
    zima::kernel::Vec3 direction = sketch->resolved_normal;
    const double direction_length = std::sqrt(direction.x * direction.x +
        direction.y * direction.y + direction.z * direction.z);
    if (direction_length <= 1.0e-12) {
        direction = sketch->plane == zima::sketcher::SketchPlane::XY
            ? zima::kernel::Vec3{0.0, 0.0, 1.0}
            : sketch->plane == zima::sketcher::SketchPlane::XZ
                ? zima::kernel::Vec3{0.0, 1.0, 0.0}
                : zima::kernel::Vec3{1.0, 0.0, 0.0};
    }
    // The model frame already contains placement FRONT/BACK, in-plane
    // ROTATE and angular corrections.  Use its resolved X axis to derive the
    // camera roll instead of replaying those Placement flags a second time.
    // Keep the resolved modeling frame; the viewing side is camera-only.
    zima::kernel::Vec3 screen_x = sketch->resolved_x_axis;
    // Explicit XZ retains its modeling normal +Y and local Y=-Z. View its
    // other side so X is right and Z is up, without changing stored geometry,
    // offset sides or extrusion direction. XY/YZ retain local +Y upward.
    // Drawing templates retain their established right-anchored presentation.
    const bool xz_world_view=!sketch->drawing_template && !sketch->plane_auto &&
        sketch->plane==zima::sketcher::SketchPlane::XZ;
    if((!sketch->drawing_template||symbol_document_sketch())&&!xz_world_view)
        direction={-direction.x,-direction.y,-direction.z};
    if (sketch_view_state_id_ != active_sketch_id_) {
        sketch_view_state_id_ = active_sketch_id_;
        // Sketcher controls are relative camera overrides. The initial view
        // itself comes entirely from the persisted model frame above.
        const auto owner=workspace::family_owner(workspace_,workspace_.active_document_id());
        const auto* owner_part=workspace_.open_part(owner);
        const auto* owner_assembly=workspace_.open_assembly(owner);
        const auto& saved=owner_part?owner_part->session.document().sketch_views:
            owner_assembly?owner_assembly->session.document().sketch_views:
            part?part->session.document().sketch_views:assembly->session.document().sketch_views;
        auto view=zima::document::SketchViewState{};
        if(const auto found=saved.find(active_sketch_id_);found!=saved.end())view=found->second;
        if(const auto pending=sketch_view_states_.find(active_sketch_id_);
            pending!=sketch_view_states_.end())view=pending->second;
        sketch_view_back_ = view.back;
        sketch_view_quarter_turns_ = view.sector;
    }
    if (sketch_view_back_) direction = {-direction.x, -direction.y, -direction.z};
    if (const auto* body = sketch_body(*sketch)) {
        const auto frame = container_dimension_frame(body->scope.placement);
        direction = frame.vector(direction);
        screen_x = frame.vector(screen_x);
    }
    if (part != nullptr &&
        workspace_.open_assembly(workspace_.displayed_document_id()) != nullptr) {
        const auto occurrence = resolve_active_occurrence(
            part->session.document().document_id);
        if (!occurrence || occurrence->empty()) return;
        direction = workspace_.occurrence_direction_to_scene(
            workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(*occurrence), direction);
        screen_x = workspace_.occurrence_direction_to_scene(
            workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(*occurrence), screen_x);
    }
    if (assembly != nullptr && workspace_.active_document_id() != workspace_.displayed_document_id() &&
        !workspace_.active_occurrence_path().empty()) {
        const auto path = zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
        direction = workspace_.occurrence_direction_to_scene(workspace_.displayed_document_id(), path, direction);
        screen_x = workspace_.occurrence_direction_to_scene(workspace_.displayed_document_id(), path, screen_x);
    }
    const double frame_roll = camera_roll_for_direction(
        direction, screen_x, 0.0);
    const bool assembly_context=workspace_.open_assembly(workspace_.displayed_document_id())!=nullptr;
    // Own the entry transition here: a profile dialog can request alignment
    // before its deferred close publishes the new active Sketch to the View.
    viewer_->set_view_direction(direction, static_cast<float>(
        frame_roll + sketch_view_quarter_turns_ * 90.0 + (sketch->drawing_template ? 180.0 : 0.0)),assembly_context&&!fit_view);
    if(fit_view) {
        // Fit the actual editing subject, not helper Origins or a distant
        // passive body. A genuinely empty Sketch starts at monitor-based
        // metric scale around its own origin.
        auto display=place_sketch_mesh(*sketch,sketch->viewer_mesh());
        std::vector<zima::kernel::Vec3> points;
        for(const auto& edge:display.edges)if(!edge.infinite&&edge.reference.owner_id==sketch->id)
            points.insert(points.end(),edge.points.begin(),edge.points.end());
        for(const auto& point:display.points)if(point.reference.owner_id==sketch->id&&!point.reference.semantic_key.starts_with("external_point:"))points.push_back(point.position);
        const bool genuinely_empty=completely_empty_sketch(*sketch);
        if(genuinely_empty)points.clear();
        if(assembly_context) {
            const auto path=part?resolve_active_occurrence(part->session.document().document_id).value_or(std::string{}):workspace_.active_occurrence_path();
            if(!path.empty())for(auto& point:points)point=workspace_.occurrence_point_to_scene(
                workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(path),point);
        }
        if(first_part_sketch) {
            // A designer's first ordinary Part Sketch starts approximately
            // 1:1 on the current monitor, including after save/reopen and when
            // it already contains geometry. A single center point selects the
            // established DPI-based metric scale; existing points only center
            // the subject and never shrink it back to Fit All.
            auto center=sketch->world_point(0.,0.);
            if(!points.empty()) {
                auto low=points.front(),high=points.front();
                for(const auto& point:points) {
                    low.x=std::min(low.x,point.x);low.y=std::min(low.y,point.y);low.z=std::min(low.z,point.z);
                    high.x=std::max(high.x,point.x);high.y=std::max(high.y,point.y);high.z=std::max(high.z,point.z);
                }
                center={(low.x+high.x)*.5,(low.y+high.y)*.5,(low.z+high.z)*.5};
            }
            if(assembly_context&&points.empty()) {
                const auto path=part?resolve_active_occurrence(
                    part->session.document().document_id).value_or(
                        std::string{}):workspace_.active_occurrence_path();
                if(!path.empty())center=workspace_.occurrence_point_to_scene(
                    workspace_.displayed_document_id(),
                    zima::assembly::InstancePath::decode(path),center);
            }
            viewer_->fit_points({center});
        } else if(points.empty()) {
            // Empty Sketches have no extent to fit. Start every one at the
            // established monitor-based metric scale around its own origin;
            // fitting the preceding body or an artificial +/-250 mm work area
            // made the first dimensions arbitrary and often unusably small.
            auto center=sketch->world_point(0.,0.);
            if(assembly_context) {
                const auto path=part?resolve_active_occurrence(
                    part->session.document().document_id).
                        value_or(std::string{}):
                    workspace_.active_occurrence_path();
                if(!path.empty())center=workspace_.occurrence_point_to_scene(
                    workspace_.displayed_document_id(),
                    zima::assembly::InstancePath::decode(path),center);
            }
            viewer_->fit_points({center});
        } else viewer_->fit_points(points);
    }
    state_->setText(tr("Pohled je kolmý k rovině aktivní skici."));
}

void AssemblyWorkspaceWindow::flip_active_sketch_view() {
    if (active_sketch_id_.empty()) return;
    // Initialize the camera-only state from the active sketch before changing it.
    if (sketch_view_state_id_ != active_sketch_id_) align_active_sketch_view(false);
    sketch_view_back_ = !sketch_view_back_;
    remember_active_sketch_view();
    align_active_sketch_view(false);
    state_->setText(tr("Pohled na aktivní skicu byl převrácen."));
}

void AssemblyWorkspaceWindow::rotate_active_sketch_view() {
    if (active_sketch_id_.empty()) return;
    // Rotation is deliberately a view operation; it never changes the sketch plane.
    if (sketch_view_state_id_ != active_sketch_id_) align_active_sketch_view(false);
    sketch_view_quarter_turns_ = (sketch_view_quarter_turns_ + 1) % 4;
    remember_active_sketch_view();
    align_active_sketch_view(false);
    state_->setText(tr("Pohled na aktivní skicu byl otočen o 90°."));
}

void AssemblyWorkspaceWindow::remember_active_sketch_view() {
    const auto view=zima::document::SketchViewState{
        sketch_view_back_,sketch_view_quarter_turns_};
    sketch_view_states_[active_sketch_id_]=view;
    // Embedded/new profiles are still cancellable drafts. Their presentation
    // joins the native document only once its owning profile has been accepted.
    const auto* sketch=active_sketch();
    if(!sketch||sweep_profile_sketch_draft_)return;
    const auto owner=workspace::family_owner(workspace_,workspace_.active_document_id());
    if(auto* part=workspace_.open_part(workspace_.active_document_id())) {
        if(part->session.document().find_container(sketch->owner_container_id))
            if(auto* saved=workspace_.open_part(owner))saved->session.remember_sketch_view(sketch->id,view);
    } else if(auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
        if(assembly->session.document().find_cut(sketch->owner_container_id)||
            assembly->session.document().find_sketch_container(sketch->owner_container_id))
            if(auto* saved=workspace_.open_assembly(owner))saved->session.remember_sketch_view(sketch->id,view);
    }
    refresh_tabs();
}

void AssemblyWorkspaceWindow::persist_sketch_views() {
    const auto id=workspace_.active_document_id();
    const auto owner=workspace::family_owner(workspace_,id);
    auto* part=workspace_.open_part(owner);
    auto* assembly=workspace_.open_assembly(owner);
    if(!part&&!assembly)return;
    workspace::visit_document_sketches(workspace_,id,[&](const auto& sketch) {
        if(const auto found=sketch_view_states_.find(sketch.id);found!=sketch_view_states_.end()) {
            if(part)part->session.remember_sketch_view(sketch.id,found->second);
            else assembly->session.remember_sketch_view(sketch.id,found->second);
        }
        return true;
    });
}

const zima::sketcher::Sketch* AssemblyWorkspaceWindow::active_sketch() const {
    if (active_sketch_id_.empty()) return nullptr;
    if (sweep_profile_sketch_draft_ &&
        sweep_profile_sketch_draft_->id == active_sketch_id_) {
        return &*sweep_profile_sketch_draft_;
    }

    const std::vector<zima::sketcher::Sketch>* sketches{};
    if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
        sketches = &part->session.document().sketches;
    } else if (const auto* assembly =
                   workspace_.open_assembly(workspace_.active_document_id())) {
        sketches = &assembly->session.document().sketches;
    }
    if (sketches == nullptr) return nullptr;
    const auto found = std::find_if(sketches->begin(), sketches->end(),
        [&](const auto& sketch) { return sketch.id == active_sketch_id_; });
    return found == sketches->end() ? nullptr : &*found;
}

std::string AssemblyWorkspaceWindow::sketch_reference_draft_body_id() const {
    if (sweep_profile_sketch_draft_ && sweep_profile_sketch_draft_->id == active_sketch_id_)
        if (const auto* body = sketch_body(*sweep_profile_sketch_draft_)) return body->scope.id;
    return {};
}

const zima::document::BodyHistory* AssemblyWorkspaceWindow::sketch_body(
    const zima::sketcher::Sketch& sketch) const {
    if(section_dialog_&&sweep_profile_sketch_draft_&&sweep_profile_sketch_draft_->id==sketch.id)return nullptr;
    const auto* part = workspace_.open_part(workspace_.active_document_id());
    if (!part) return nullptr;
    const auto& document = part->session.document();
    if (const auto* body = document.body_owner_for_object(sketch.id)) return body;
    if (const auto* body = document.body_owner_for_object(sketch.owner_container_id)) return body;
    if (sweep_profile_sketch_draft_ && sweep_profile_sketch_draft_->id == sketch.id)
        return document.body_history.find(document.body_history.active_body_id());
    return nullptr;
}

zima::kernel::ViewerMesh AssemblyWorkspaceWindow::place_sketch_mesh(
    const zima::sketcher::Sketch& sketch, zima::kernel::ViewerMesh mesh) const {
    if(helical_sketch_context_&&sketch.id==active_sketch_id_)
        append_mesh(mesh,*helical_sketch_context_);
    if (const auto* body = sketch_body(sketch))
        return workspace_.open_part(workspace_.active_document_id())->session.document()
            .place_body_mesh(std::move(mesh), body->scope.id);
    return mesh;
}

zima::kernel::ViewerMesh AssemblyWorkspaceWindow::sketch_input_mesh(
    const zima::document::DocumentSession& session) const {
    const auto& document = session.document();
    if (!document.body_history.bodies().empty()) {
        auto context = document.body_history;
        if (part_rollback_ && part_rollback_->part_document_id == document.document_id &&
            part_rollback_->history_limit < document.history.size()) {
            const auto& edited = document.history[part_rollback_->history_limit];
            if (const auto* owner = context.owner(edited.id)) {
                context.activate(owner->scope.id);
                context.set_history_cursor(owner->scope.id, context.rollback_before(edited.id).entry_count);
            }
        }
        auto mesh=session.body_context_mesh(&context);
        filter_surface_shell_datums(mesh,document,&context);
        if(part_rollback_&&part_rollback_->part_document_id==document.document_id) {
            // Sketch-only inputs have no calculated solid packet. Retain
            // preceding visible profiles of the active Body as well as passive
            // Bodies, including grip previews. The rollback cursor excludes
            // downstream profiles; reference entry still owns eligibility.
            for(const auto& sketch:document.sketches) {
                const auto* body=context.owner(sketch.owner_container_id);
                if(!body||sketch.id==active_sketch_id_||!sketch_visible_outside_sketcher(document,sketch))continue;
                if(body->scope.id==context.active_body_id()) {
                    const auto entry=std::ranges::find(body->entries,sketch.owner_container_id,
                        &zima::document::PartHistoryEntry::id);
                    if(entry==body->entries.end()||static_cast<std::size_t>(entry-body->entries.begin())>=body->cursor)continue;
                }
                auto profile=sketch_viewer_mesh(sketch);
                remove_sketch_computation_points(profile);
                sketch.filter_hidden_3d_geometry(profile);
                keep_only_inactive_sketch_profile(profile,sketch.owner_container_id);
                // The display wire alone has no persisted analytic supports.
                // Supply the authored points and curves only during reference
                // entry, before the enclosing occurrence transform is applied.
                if(sketch_external_reference_active_)
                    profile.original_references=document.sketch_reference_geometry_for(
                        sketch,sketch.placement_reference_geometry());
                append_mesh(mesh,std::move(profile));
            }
        }
        return mesh;
    }
    if (part_rollback_ && part_rollback_->part_document_id == document.document_id)
        return part_rollback_->input_body ? part_rollback_->input_body->mesh : zima::kernel::ViewerMesh{};
    const auto count = document.body_operation_count_at_history_cursor();
    const auto& calculated = session.calculated_boundaries();
    return count && count <= calculated.size() ? calculated[count-1].mesh : zima::kernel::ViewerMesh{};
}

bool AssemblyWorkspaceWindow::publish_retained_sketch_mesh(const std::string& owner,
        zima::kernel::ViewerMesh mesh) {
    const auto path=workspace_.active_occurrence_path();
    const auto& refs=mesh.original_references;
    if(refs.vertices.empty()&&refs.edges.empty()&&refs.points.empty()&&refs.axes.empty()) {
        if(!place_occurrence_annotations(workspace_,mesh,path))return false;
    } else if(!path.empty()) {
        // Owned profiles also carry exact sibling and datum references. Their
        // small packet uses the ordinary occurrence transform, including all
        // analytical supports; the material scene remains untouched.
        const auto occurrence_path=assembly::InstancePath::decode(path);
        const auto placements=workspace_.occurrence_placements(workspace_.displayed_document_id(),occurrence_path);
        for(std::size_t depth=placements.size();depth--;) {
            assembly::PartOccurrence occurrence;occurrence.occurrence_id=occurrence_path.occurrence_ids.at(depth);
            const auto& p=placements[depth];occurrence.placement={p.translation.x,p.translation.y,p.translation.z,
                p.rotation_degrees.x,p.rotation_degrees.y,p.rotation_degrees.z};
            kernel::ViewerMesh transformed;assembly::append_occurrence_mesh(transformed,mesh,occurrence,nullptr,false);
            mesh=std::move(transformed);
        }
    }
    std::vector<std::string> context_owners;
    if(helical_sketch_context_&&owner==active_sketch_id_) {
        const auto collect=[&](const auto& items) {
            for(const auto& item:items)if(!item.reference.owner_id.empty()&&item.reference.owner_id!=owner)
                context_owners.push_back(item.reference.owner_id);
        };
        collect(helical_sketch_context_->edges);collect(helical_sketch_context_->points);
        collect(helical_sketch_context_->axes);collect(helical_sketch_context_->dimensions);
        collect(helical_sketch_context_->constraint_markers);collect(helical_sketch_context_->images);
        const auto& references=helical_sketch_context_->original_references;
        collect(references.edges);collect(references.points);collect(references.axes);
        for(const auto& face:references.triangle_references)
            if(!face.owner_id.empty()&&face.owner_id!=owner)context_owners.push_back(face.owner_id);
    }
    return viewer_->set_editing_sketch_mesh(owner,std::move(mesh),path,std::move(context_owners));
}

void AssemblyWorkspaceWindow::show_sketch_drag_preview(const zima::sketcher::Sketch& sketch) {
    if(retain_sketch_scene_&&retain_sketch_scene_()&&
            !sketch_external_reference_active_&&!sketch_external_intersection_active_&&
            publish_retained_sketch_mesh(sketch.id,place_sketch_mesh(sketch,sketch.viewer_mesh(false)))) {
        sketch_drag_overlay_active_=true;
        return;
    }
    // Properties drafts live in section_drag_sketches_ even for Assembly
    // Sketches. Build the same input scene once at drag start as for a
    // stationary preview. Subsequent mouse moves update only the overlay.
    const auto assembly_preview=[&](const assembly::AssemblyDocument& document,bool include_sketch) {
        auto source=document;
        if(assembly_cut_rollback_&&assembly_cut_rollback_->assembly_document_id==source.document_id) {
            for(auto& component:source.components)
                if(const auto found=assembly_cut_rollback_->input_component_bodies.find(component.occurrence_id);
                        found!=assembly_cut_rollback_->input_component_bodies.end())
                    component.calculated_source=found->second;
            source.cuts.resize(assembly_cut_rollback_->cut_index);
        } else if(source.effective_history_cursor()<source.complete_history_order().size())
            source=source.history_view_document();
        auto display=source.build_scene();
        if(include_sketch)append_mesh(display,sketch.viewer_mesh());
        if(source.document_id!=workspace_.displayed_document_id()&&!workspace_.active_occurrence_path().empty())
            display=workspace::build_scene_with_assembly_override(workspace_,workspace_.displayed_document_id(),
                assembly::InstancePath::decode(workspace_.active_occurrence_path()),source,&display);
        return display;
    };
    const bool interactive_drag = sketch_drag_document_ ||
        assembly_sketch_drag_document_ || !section_drag_sketches_.empty();
    if (interactive_drag) {
        QElapsedTimer timer;
        timer.start();
        const auto phase = [&](const char* name) {
            if (qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_SKETCH_DRAG")) {
                std::fprintf(stderr, "Sketch drag preview %s: %.3f ms\n",
                    name, timer.nsecsElapsed() / 1e6);
            }
            timer.restart();
        };
        if (!sketch_drag_overlay_active_) {
            zima::kernel::ViewerMesh base;
            if (section_dialog_ && sweep_profile_sketch_draft_) {
                base = section_display_scene(section_preview_source_,section_document_id_);
            } else if (const auto* part =
                           workspace_.open_part(workspace_.active_document_id())) {
                base = sketch_input_mesh(part->session);
                if (workspace_.open_assembly(workspace_.displayed_document_id())) {
                    const auto occurrence = resolve_active_occurrence(
                        part->session.document().document_id);
                    if (!occurrence || occurrence->empty()) return;
                    zima::kernel::BodyResult source;
                    source.mesh = std::move(base);
                    base = workspace_.build_scene_with_part_override(
                        workspace_.displayed_document_id(),
                        zima::assembly::InstancePath::decode(*occurrence),
                        std::move(source));
                }
            } else if (assembly_sketch_drag_document_) {
                base = assembly_sketch_drag_document_->build_scene();
                if (workspace_.active_document_id() !=
                        workspace_.displayed_document_id() &&
                    !workspace_.active_occurrence_path().empty()) {
                    base = workspace::build_scene_with_assembly_override(
                        workspace_, workspace_.displayed_document_id(),
                        zima::assembly::InstancePath::decode(
                            workspace_.active_occurrence_path()),
                        *assembly_sketch_drag_document_, &base);
                }
            } else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
                base=assembly_preview(assembly->session.document(),false);
            } else return;
            phase("base scene");
            viewer_->set_mesh(std::move(base), false);
            sketch_drag_overlay_active_ = true;
            phase("publish base");
        }
        // MeshView's transient transform already maps Sketch-local geometry
        // through its Body placement and active Assembly occurrence.  Feeding
        // raw Sketch coordinates here avoids applying either transform twice.
        auto overlay = sketch.viewer_mesh(false);
        auto dimensions = overlay.dimensions;
        phase("sketch mesh");
        viewer_->set_transient_context_mesh(std::move(overlay));
        viewer_->set_transient_dimensions(std::move(dimensions));
        phase("publish overlay");
        return;
    }
    zima::kernel::ViewerMesh display;
    if(section_dialog_&&sweep_profile_sketch_draft_){display=section_preview_source_;append_mesh(display,sketch.viewer_mesh());display=section_display_scene(std::move(display),section_document_id_);}
    else if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
        display = sketch_input_mesh(part->session);
        append_mesh(display, place_sketch_mesh(sketch, sketch.viewer_mesh()));
        if (workspace_.open_assembly(workspace_.displayed_document_id())) {
            const auto occurrence = resolve_active_occurrence(part->session.document().document_id);
            if (!occurrence || occurrence->empty()) return;
            zima::kernel::BodyResult source;
            source.mesh = std::move(display);
            display = workspace_.build_scene_with_part_override(workspace_.displayed_document_id(),
                zima::assembly::InstancePath::decode(*occurrence), std::move(source));
        }
    } else if (assembly_sketch_drag_document_) {
        display = assembly_sketch_drag_document_->build_scene();
        append_mesh(display, sketch.viewer_mesh());
        if (workspace_.active_document_id() != workspace_.displayed_document_id() &&
            !workspace_.active_occurrence_path().empty()) {
            display = workspace::build_scene_with_assembly_override(workspace_, workspace_.displayed_document_id(),
                zima::assembly::InstancePath::decode(workspace_.active_occurrence_path()),
                *assembly_sketch_drag_document_, &display);
        }
    } else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
        display=assembly_preview(assembly->session.document(),true);
    }
    viewer_->set_mesh(std::move(display), false);
}

void AssemblyWorkspaceWindow::clear_sketch_drag_preview() {
    if (!sketch_drag_overlay_active_) return;
    viewer_->set_transient_context_mesh({});
    viewer_->set_transient_dimensions({});
    sketch_drag_overlay_active_ = false;
    if(retain_sketch_scene_&&retain_sketch_scene_())if(const auto* sketch=active_sketch())
        static_cast<void>(publish_retained_sketch_mesh(sketch->id,sketch_viewer_mesh(*sketch)));
}

zima::kernel::ViewerMesh AssemblyWorkspaceWindow::sketch_viewer_mesh(
    const zima::sketcher::Sketch& source) const {
    const auto pending_presentation = [&](zima::kernel::ViewerMesh mesh, const std::string& key) {
        for(auto& dimension:mesh.dimensions) if(dimension.reference.semantic_key==key) {
            dimension.arrows_reversed=universal_dimension_layout_.arrows_reversed;
            dimension.radius_center_line_hidden=universal_dimension_layout_.radius_center_line_hidden;
        }
        return mesh;
    };
    const auto& sketch = source.id == active_sketch_id_ && active_sketch()
        ? *active_sketch() : source;
    // Every Sketcher host (rollback, embedded profiles, templates and
    // Assemblies) displays and picks the same pending trim topology.
    if (sketch_trim_active_ && sketch_trim_preview_ && sketch.id == active_sketch_id_) {
        const auto& preview = *sketch_trim_preview_;
        auto mesh = preview.viewer_mesh();
        std::set<std::string> geometry_ids;
        for (const auto& piece : sketch_trim_topology_) geometry_ids.insert(piece.geometry_id);
        std::erase_if(mesh.edges, [&](const auto& edge) {
            const auto separator = edge.reference.semantic_key.find(':');
            return separator != std::string::npos &&
                geometry_ids.contains(edge.reference.semantic_key.substr(separator + 1));
        });
        for (std::size_t i = 0; i < sketch_trim_topology_.size(); ++i) {
            zima::kernel::ViewerEdge edge;
            edge.reference = {preview.id, "trim_piece:" + std::to_string(i), {}};
            edge.overlay = true;
            for (const auto& point : sketch_trim_topology_[i].points)
                edge.points.push_back(preview.world_point(point[0], point[1]));
            mesh.edges.push_back(std::move(edge));
        }
        return place_sketch_mesh(preview, std::move(mesh));
    }
    try {
        if (sketch.id == active_sketch_id_ &&
            !universal_corner_radius_dimension_id_.empty() &&
            universal_dimension_cursor_) {
            auto preview = sketch;
            const auto radius = std::ranges::find_if(preview.corner_radii,
                [&](const auto& value) {
                    return value.id == universal_corner_radius_dimension_id_;
                });
            if (radius != preview.corner_radii.end()) {
                radius->dimension_visible = true;
                radius->dimension_placement = *universal_dimension_cursor_;
            }
            return place_sketch_mesh(sketch, pending_presentation(preview.viewer_mesh(),"corner_dimension:"+universal_corner_radius_dimension_id_));
        }
        if (sketch.id == active_sketch_id_ && universal_pending_dimension_ &&
            universal_dimension_cursor_) {
            auto preview = sketch;
            auto dimension = *universal_pending_dimension_;
            if (universal_dimension_references_.size() >= 2 &&
                universal_dimension_references_[0].kind ==
                    UniversalDimensionReferenceKind::Point &&
                universal_dimension_references_[1].kind ==
                    UniversalDimensionReferenceKind::Point &&
                dimension.kind == zima::sketcher::DimensionKind::Distance) {
                const auto first = sketch_point_reference_position(sketch,
                    universal_dimension_references_[0].id);
                const auto second = sketch_point_reference_position(sketch,
                    universal_dimension_references_[1].id);
                if (first && second) {
                    const auto kind = zima::sketcher::classify_linear_dimension(
                        *first, *second, *universal_dimension_cursor_);
                    dimension = sketch.create_point_dimension(
                        universal_dimension_references_[0].id,
                        universal_dimension_references_[1].id, kind);
                }
            }
            dimension.placement = *universal_dimension_cursor_;
            const auto key="dimension:"+dimension.id;
            preview.dimensions.push_back(std::move(dimension));
            return place_sketch_mesh(sketch, pending_presentation(preview.viewer_mesh(),key));
        }
    } catch (const std::exception&) {
        // A rejected transient dimension must leave the valid authored
        // Sketch visible, rather than escape from a mouse-move callback.
        return place_sketch_mesh(sketch,sketch.viewer_mesh());
    }
    if (sketch.id != active_sketch_id_ || !pending_point_dimension_cursor_) {
        if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
            if(const auto* owner=part->session.document().find_container(sketch.owner_container_id);
                owner&&owner->feature_kind==zima::document::FeatureKind::Bend)
                return place_sketch_mesh(sketch,zima::document::bend_offset_dimension_display(sketch).viewer_mesh());
        return place_sketch_mesh(sketch, sketch.viewer_mesh());
    }
    auto preview = sketch;
    try {
        if (!pending_corner_radius_dimension_id_.empty()) {
            const auto radius = std::find_if(preview.corner_radii.begin(),
                preview.corner_radii.end(), [&](const auto& value) {
                    return value.id == pending_corner_radius_dimension_id_;
                });
            if (radius != preview.corner_radii.end()) {
                radius->dimension_visible = true;
                radius->dimension_placement = *pending_point_dimension_cursor_;
            }
        } else if (pending_sketch_dimension_) {
            auto dimension = *pending_sketch_dimension_;
            dimension.placement = *pending_point_dimension_cursor_;
            preview.dimensions.push_back(std::move(dimension));
        } else if (sketch_point_dimension_active_ &&
                   !pending_point_dimension_first_id_.empty() &&
                   !pending_point_dimension_second_id_.empty()) {
            auto kind = zima::sketcher::DimensionKind::Distance;
            const auto first = sketch_point_reference_position(sketch,
                pending_point_dimension_first_id_);
            const auto second = sketch_point_reference_position(sketch,
                pending_point_dimension_second_id_);
            if (first && second) {
                kind = zima::sketcher::classify_linear_dimension(
                    *first, *second, *pending_point_dimension_cursor_);
            }
            auto dimension = sketch.create_point_dimension(
                pending_point_dimension_first_id_,
                pending_point_dimension_second_id_, kind);
            dimension.placement = *pending_point_dimension_cursor_;
            preview.dimensions.push_back(std::move(dimension));
        }
        auto mesh=preview.viewer_mesh();
        for(auto& d:mesh.dimensions) {
            const bool pending_corner=d.reference.semantic_key=="corner_dimension:"+pending_corner_radius_dimension_id_;
            const bool pending_new=d.reference.semantic_key.starts_with("dimension:") &&
                std::ranges::none_of(sketch.dimensions,[&](const auto& old){return "dimension:"+old.id==d.reference.semantic_key;});
            if(pending_corner||pending_new) {
                d.arrows_reversed=universal_dimension_layout_.arrows_reversed;
                d.radius_center_line_hidden=universal_dimension_layout_.radius_center_line_hidden;
            }
        }
        return place_sketch_mesh(sketch,std::move(mesh));
    } catch (const std::exception&) {
        // Publication belongs to the same transient transaction as creation.
        return place_sketch_mesh(sketch,sketch.viewer_mesh());
    }
}

bool AssemblyWorkspaceWindow::try_sketch_relation(SketchRelationEdit edit, const std::string& dimension_id) {
    try {
        return mutate_active_sketch(edit);
    } catch (const std::exception&) {
        // This path is restricted to explicit relation requests. Drawing,
        // snapping, trimming and dragging retain their own rejection behavior.
        if (show_sketch_check(std::move(edit), dimension_id)) return false;
        throw;
    }
}

bool AssemblyWorkspaceWindow::show_sketch_check(SketchRelationEdit edit, const std::string& dimension_id) {
    if (properties_dialog_ || active_sketch_id_.empty()) return false;
    if (auto* open = findChild<QDialog*>("sketchCheckDialog"); open && open->isVisible()) {
        open->raise();
        return false;
    }
    // A direct command switch finishes the private trim draft. Inspect its result.
    if (!edit && sketch_trim_active_) cancel_sketch_segment();
    const auto* source = active_sketch();
    if (!source) return false;
    try {
        sketcher::SketchCheck check(*source, std::move(edit), dimension_id);
        if (check.pending && check.conflict.empty()) return false;
        const auto initial = source->serialized();
        const auto owner = workspace_.active_document_id();
        const auto id = active_sketch_id_;
        const auto layout = universal_dimension_layout_;
        cancel_sketch_segment();
        auto* dialog = new SketchCheckDialog(this, viewer_, std::move(check),
            [this](auto kind) { return sketch_constraint_label(sketch_view_constraint_kind(kind)); },
            [this, owner, id, initial, layout, dimension_id](const auto& result) {
                const auto* current = active_sketch();
                if (workspace_.active_document_id() != owner || id != active_sketch_id_ ||
                    !current || current->serialized() != initial) return false;
                if (!mutate_active_sketch([&](auto& target) {
                    target = result;
                    if (!dimension_id.empty()) kernel::store_dimension_layout(
                        target.dimension_layouts, {id, "dimension:" + dimension_id, {}}, layout);
                })) return false;
                refresh_tabs();
                return true;
            });
        // The previous tool has ended. Restore ordinary picking, drag priority
        // and box selection after the inspector removes its private filter,
        // including Cancel and unchanged OK (neither commits a sketch).
        connect(dialog,&QDialog::finished,this,[this,owner,id] {
            if (workspace_.active_document_id()!=owner || active_sketch_id_!=id) return;
            preserve_view_on_refresh_=true;
            refresh_scene();
        });
        dialog->show();
        dialog->raise();
        return true;
    } catch (const std::exception& error) {
        state_->setText(QObject::tr(error.what()));
        return false;
    }
}

bool AssemblyWorkspaceWindow::mutate_active_sketch(
    const std::function<void(zima::sketcher::Sketch&)>& mutation) {
    if (active_sketch_id_.empty()) return false;
    const auto apply = [&](auto& pending) {
        std::set<std::string> old;
        for(const auto& d:pending.dimensions)old.insert(d.id);
        mutation(pending);
        if(sketch_universal_dimension_active_ || pending_sketch_dimension_ ||
           !pending_corner_radius_dimension_id_.empty() || sketch_point_dimension_active_) {
            for(const auto& d:pending.dimensions)if(!old.contains(d.id))
                zima::kernel::store_dimension_layout(pending.dimension_layouts,
                    {pending.id,"dimension:"+d.id,{}},universal_dimension_layout_);
            const auto corner=!universal_corner_radius_dimension_id_.empty()?universal_corner_radius_dimension_id_:pending_corner_radius_dimension_id_;
            if(!corner.empty())zima::kernel::store_dimension_layout(pending.dimension_layouts,
                {pending.id,"corner_dimension:"+corner,{}},universal_dimension_layout_);
        }
    };
    if (sweep_profile_sketch_draft_ &&
        sweep_profile_sketch_draft_->id == active_sketch_id_) {
        auto next = *sweep_profile_sketch_draft_;
        workspace::apply_sketch_geometry(next,apply);
        // All embedded profiles remain transient until their owner's OK, and
        // share the existing draft-only Sketch history with section profiles.
        section_sketch_undo_.push_back(*sweep_profile_sketch_draft_);section_sketch_redo_.clear();
        sweep_profile_sketch_draft_ = std::move(next);
        return true;
    }

    if (workspace_.open_part(workspace_.active_document_id()) || workspace_.open_assembly(workspace_.active_document_id())) {
        try {
            static_cast<void>(workspace::mutate_document_sketch(workspace_,workspace_.active_document_id(),active_sketch_id_,apply));
            return true;
        } catch(const workspace::SketchOperationError& error) {
            if(std::string_view(error.code)=="sketch_not_found")return false;
            throw;
        }
    }
    return false;
}

bool AssemblyWorkspaceWindow::accept_sketch_text_ray(
    const zima::kernel::Vec3& origin,
    const zima::kernel::Vec3& direction) {
    if (!sketch_text_active_ || sketch_text_dialog_ == nullptr ||
        !editing_sketch_text_id_.empty()) return false;
    const auto* sketch = active_sketch();
    if (sketch == nullptr) return false;
    const auto position = sketch->intersect_ray(origin, direction);
    if (!position) return true;
    sketch_text_dialog_->set_anchor((*position)[0], (*position)[1]);
    state_->setText(tr("Poloha textu určena. Upravte parametry a potvrďte OK."));
    return true;
}

void AssemblyWorkspaceWindow::cancel_active_sketch() {
    if(properties_dialog_||!sketch_edit_initial_||!sweep_profile_sketch_draft_||
            active_sketch_id_!=sketch_edit_initial_->id)return;
    cancel_sketch_segment();
    sweep_profile_sketch_draft_=*sketch_edit_initial_;
    section_sketch_undo_.clear();section_sketch_redo_.clear();
    finish_active_sketch();
}
void AssemblyWorkspaceWindow::finish_active_sketch() {
    if (active_sketch_id_.empty() || properties_dialog_ != nullptr) return;
    // Flush a pending trim before validating or copying an embedded Sketch.
    if (sketch_trim_active_ && !finish_sketch_trim()) return;
    // Keep exact external bindings in the private draft. The parent's atomic
    // commit validates dependencies and publishes the owning Assembly summary.
    sketch_edit_initial_.reset();
    if (sweep_profile_sketch_draft_ && embedded_sketch_finished_) {
        // Returning to Properties must also allow an incomplete Section draft,
        // so its owning dialog can be cancelled. OK validates the final cut.
        auto sketch=*sweep_profile_sketch_draft_;
        auto finished=std::move(embedded_sketch_finished_);
        cancel_sketch_segment();first_empty_sketch_entry_id_.clear();
        active_sketch_id_.clear();clear_selected_sketch_geometry();
        viewer_->clear_selection();sweep_profile_sketch_draft_.reset();
        finished(std::move(sketch));return;
    }
    if (sweep_profile_sketch_draft_ &&
        sweep_profile_sketch_draft_->id == active_sketch_id_ &&
        sweep_profile_parent_dialog_ != nullptr &&
        sweep_profile_sketch_index_) {
        auto sketch = *sweep_profile_sketch_draft_;
        auto* parent = sweep_profile_parent_dialog_;
        const auto profile_index = *sweep_profile_sketch_index_;
        cancel_sketch_segment();
        first_empty_sketch_entry_id_.clear();
        active_sketch_id_.clear();
        clear_selected_sketch_geometry();
        viewer_->clear_selection();
        sweep_profile_sketch_draft_.reset();
        sweep_profile_parent_dialog_ = nullptr;
        sweep_profile_sketch_index_.reset();
        properties_dialog_ = parent;
        construction_reference_dialog_ = parent;
        parent->set_sweep_profile_sketch(profile_index, sketch);
        parent->show();
        parent->raise();
        parent->activateWindow();
        preserve_view_on_refresh_ = true;
        refresh_scene();
        state_->setText(tr(
            "Skica byla uložena do návrhu Sweep/Loftu. Potvrďte celý "
            "kontejner tlačítkem OK."));
        return;
    }

    const std::string finished_sketch_id = active_sketch_id_;
    std::string return_container_id;
    std::optional<zima::document::FeatureKind> return_feature_kind;
    if(pending_profile_feature_&&property_owned_sketch_draft_&&
            property_owned_sketch_draft_->id==finished_sketch_id) {
        return_container_id=pending_profile_feature_->id;
        return_feature_kind=pending_profile_feature_->feature_kind;
    }
    if (auto* part = workspace_.open_part(workspace_.active_document_id())) {
        const auto sketch = std::find_if(part->session.document().sketches.begin(),
            part->session.document().sketches.end(), [&](const auto& value) {
                return value.id == finished_sketch_id;
            });
        if (sketch != part->session.document().sketches.end()) {
            return_container_id = sketch->owner_container_id;
            if (const auto* owner = part->session.document().find_container(
                    return_container_id)) {
                return_feature_kind = pending_profile_feature_ && pending_profile_feature_->id == return_container_id
                    ? pending_profile_feature_->feature_kind : owner->feature_kind;
            }
        }
    } else if (auto* assembly = workspace_.open_assembly(
                   workspace_.active_document_id())) {
        const auto sketch = std::find_if(assembly->session.document().sketches.begin(),
            assembly->session.document().sketches.end(), [&](const auto& value) {
                return value.id == finished_sketch_id;
            });
        if (sketch != assembly->session.document().sketches.end()) {
            return_container_id = sketch->owner_container_id;
            if (pending_profile_feature_ &&
                pending_profile_feature_->id == return_container_id) {
                return_feature_kind = pending_profile_feature_->feature_kind;
            } else if (const auto* cut =
                           assembly->session.document().find_cut(return_container_id)) {
                return_feature_kind = cut->definition.feature_kind;
            } else if (assembly->session.document().find_sketch_container(return_container_id)) {
                return_feature_kind = zima::document::FeatureKind::Sketch;
            }
        }
    }
    // The creation editor owns an unchanged material base. Retire only its
    // private Sketch layer before returning to the parent's ordinary preview.
    // Actual rollback/source changes fail the existing generation guard.
    auto retain_input=retain_sketch_scene_&&retain_sketch_scene_()
        ? retain_active_assembly_input(workspace_,*viewer_) : std::function<bool()>{};
    if(retain_sketch_scene_) {
        viewer_->clear_editing_sketch_mesh();retain_sketch_scene_={};
    }
    selected_sketch_id_ = active_sketch_id_;
    cancel_sketch_segment();
    first_empty_sketch_entry_id_.clear();
    active_sketch_id_.clear();
    selected_sketch_segment_id_.clear();
    selected_sketch_circle_id_.clear();
    selected_sketch_arc_id_.clear();
    selected_sketch_ellipse_id_.clear();
    selected_sketch_elliptical_arc_id_.clear();
    selected_sketch_bspline_id_.clear();
    selected_sketch_text_id_.clear();
    selected_sketch_point_id_.clear();
    viewer_->clear_selection();
    preserve_view_on_refresh_ = true;
    // A private owned-profile draft returns straight to Properties, which
    // initializes the Tree, selection and preview from this same retained
    // input. Do not initialize that identical Assembly context twice. Existing
    // history/rollback editors and invalidated inputs keep their normal path.
    const auto* returning_part=workspace_.open_part(workspace_.active_document_id());
    const bool parent_publishes_input=retain_input && retain_input() && returning_part &&
        !workspace_.active_occurrence_path().empty() && pending_profile_feature_ &&
        property_owned_sketch_draft_ && !return_container_id.empty() &&
        !returning_part->session.document().find_container(return_container_id) &&
        (return_feature_kind==document::FeatureKind::Extrusion ||
            return_feature_kind==document::FeatureKind::Revolution ||
            return_feature_kind==document::FeatureKind::Feature) &&
        visible_local_origin_ids_.empty() && construction_dimension_object_id_.empty() &&
        has_only_native_assembly_dimensions(*viewer_) &&
        !part_rollback_ && !construction_parameter_preview_;
    const bool parent_restores_rollback=returning_part&&property_owned_sketch_draft_&&
        property_owned_sketch_draft_->owner_container_id==return_container_id&&
        (return_feature_kind==document::FeatureKind::Extrusion ||
            return_feature_kind==document::FeatureKind::Revolution ||
            return_feature_kind==document::FeatureKind::Feature)&&
        owned_profile_input_&&owned_profile_input_->source_current()&&
        viewer_->has_retained_scene(owned_profile_input_->key);
    if(!parent_publishes_input&&!parent_restores_rollback)
        refresh_scene({},true,std::move(retain_input));
    state_->setText(tr("Skica dokončena. Návrat do vlastností kontejneru."));
    if (return_feature_kind && !return_container_id.empty()) {
        const auto reopen=[this, finished_sketch_id, return_container_id,
             feature_kind = *return_feature_kind] {
                if (feature_kind == zima::document::FeatureKind::Sketch) {
                    show_sketch_properties(finished_sketch_id);
                } else if (feature_kind ==
                               zima::document::FeatureKind::Extrusion ||
                           feature_kind ==
                               zima::document::FeatureKind::Revolution || feature_kind == zima::document::FeatureKind::Feature) {
                    const auto* assembly = workspace_.open_assembly(
                        workspace_.active_document_id());
                    const auto* part = workspace_.open_part(workspace_.active_document_id());
                    if ((assembly != nullptr &&
                         assembly->session.document().find_cut(return_container_id) == nullptr) ||
                        (part != nullptr &&
                         part->session.document().find_container(return_container_id) == nullptr)) {
                        show_primitive_properties(feature_kind);
                    } else {
                        show_primitive_properties(feature_kind, return_container_id);
                    }
                }
            };
        // A private creation has already left Sketcher and has no retiring
        // dialog. Install its preview before the next queued viewport paint.
        if(parent_publishes_input)reopen();
        else QTimer::singleShot(0,this,reopen);
    }
}

void AssemblyWorkspaceWindow::set_sketch_placement_selection_contract() {
    if (viewer_ == nullptr) return;
    using Kind=viewer::CandidateKind;
    std::vector kinds{Kind::SketchAxis,Kind::SketchSegment,Kind::SketchPoint,Kind::SketchCurve,Kind::SketchExternalReference};
    const bool section_line=section_dialog_&&sketch_segment_active_&&workspace_.open_part(section_document_id_)&&
        workspace_.displayed_document_id()==section_document_id_;
    if(section_line)kinds.push_back(Kind::Vertex);
    viewer_->set_selection_contract(std::move(kinds));
    if(section_line) {
        viewer_->set_candidate_filter([this](const auto& candidate) {
            return candidate.kind!=viewer::CandidateKind::Vertex||
                   sketch_candidate_snap_ray(candidate,{},{}).has_value();
        });
    }
    viewer_->set_candidate_priority(sketch_placement_pick_priority);
}

} // namespace zima::app
