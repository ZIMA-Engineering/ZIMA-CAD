#include "assembly_workspace_window.hpp"
#include "flexibility_definition_dialog.hpp"
#include "flexibility_motion_controller.hpp"
#include "feedback_header.hpp"
#include "construction_reference_candidate_policy.hpp"
#include <zima/document/body_flexibility.hpp>
#include <zima/workspace/flexibility_operations.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QTreeWidget>
#include <QLabel>
#include <algorithm>

namespace zima::app {
void AssemblyWorkspaceWindow::show_flexibility_preview(const std::string& id) {
    if(properties_dialog_||!active_sketch_id_.empty()||workspace_.active_document_id()!=workspace_.displayed_document_id())return;
    delete FlexibilityMotionController::find(this);
    const auto owner=workspace_.active_document_id();const auto* part=workspace_.open_part(owner);if(!part)return;
    const auto identity=part->runtime_identity;const auto mode=active_application_;
    auto* controller=new FlexibilityMotionController(this,viewer_,part->session,id,[this,owner,identity,mode] {
        const auto* part=workspace_.open_part(owner);
        return part&&part->runtime_identity==identity&&workspace_.active_document_id()==owner&&workspace_.displayed_document_id()==owner&&
            active_application_==mode&&!properties_dialog_&&active_sketch_id_.empty()&&!active_browser_&&!active_file_manager_&&!active_preview_&&!active_render_page_;
    },[this](const QString& text){state_->setText(text);command_guidance_->set_message(text,false);});
    viewer_->clear_selection();controller->prepare();rebuild_application_toolbar();
}
void AssemblyWorkspaceWindow::show_flexibility_properties(const std::string& id) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    delete FlexibilityMotionController::find(this);
    const auto owner_id=workspace_.active_document_id(),top_id=workspace_.displayed_document_id(),prefix=workspace_.active_occurrence_path();
    const auto* part=workspace_.open_part(owner_id);if(!part)return;
    const auto identity=part->runtime_identity;const auto generation=part->session.data_generation();
    const auto& source=part->session.document();document::BodyFlexibilityDefinition value;
    // A Body context action targets the clicked Body without changing activation.
    if(const auto found=std::ranges::find(source.flexibility,id,&document::BodyFlexibilityDefinition::id);found!=source.flexibility.end()) {
        value=*found;
    }else {
        if(!id.empty()&&!source.body_history.find(id))return;
        value.name=tr("Flexibility").toStdString();value.body_id=id.empty()?source.body_history.active_body_id():id;
        const auto existing=std::ranges::find(source.flexibility,value.body_id,&document::BodyFlexibilityDefinition::body_id);
        if(existing!=source.flexibility.end())value=*existing;
    }
    const auto current=[this,owner_id,top_id,prefix,identity,generation] {
        const auto* source=workspace_.open_part(owner_id);
        return source&&source->runtime_identity==identity&&source->session.data_generation()==generation&&
            workspace_.active_document_id()==owner_id&&workspace_.displayed_document_id()==top_id&&workspace_.active_occurrence_path()==prefix;
    };
    auto* dialog=new FlexibilityDefinitionDialog(source,value,[this,owner_id,current](auto next) {
        if(!current())throw std::runtime_error("Flexibility editing context changed");
        delete FlexibilityMotionController::find(this);
        static_cast<void>(workspace::commit_flexibility(workspace_,owner_id,std::move(next)));
    },this);
    // Index exact planar supports once for this private editing generation.
    // Curved display facets must never masquerade as an authored bend plane.
    std::set<viewer::EdgeKey> planes,points;
    const auto collect_planes=[&](const kernel::ViewerReferenceGeometry& geometry) {
        for(const auto& point:geometry.points)if(point.reference.instance_path.empty())
            points.emplace(point.reference.owner_id,point.reference.semantic_key,std::string{});
        for(const auto& edge:geometry.edges)if(const auto point=kernel::edge_midpoint(edge);point&&point->reference.instance_path.empty())
            points.emplace(point->reference.owner_id,point->reference.semantic_key,std::string{});
        for(const auto& face:geometry.triangle_references) {
            const auto& surface=face.contour_surface?face.contour_surface:face.surface;
            if(surface&&surface->kind==kernel::SurfaceGeometry::Kind::Plane&&face.instance_path.empty())
                planes.emplace(face.owner_id,face.semantic_key,std::string{});
        }
    };
    collect_planes(source.origin_viewer_mesh().original_references);collect_planes(source.body_origin_reference_geometry());
    collect_planes(source.history_origin_reference_geometry_before({}));collect_planes(source.construction_viewer_mesh().original_references);
    if(!part->session.calculated_boundaries().empty()) {
        const auto& final=part->session.calculated_boundaries().back();collect_planes(final.mesh.original_references);
        for(const auto& [body,output]:final.body_outputs)collect_planes(output->mesh.original_references);
    }
    dialog->reference_available=[this,owner_id,current,planes=std::move(planes),points=std::move(points)](const auto& candidate) {
        if(!current())return false;
        if(!document::flexibility_reference_source_available(workspace_.open_part(owner_id)->session.document(),candidate.owner_id))return false;
        const viewer::EdgeKey key{candidate.owner_id,candidate.semantic_key,{}};
        if(candidate.kind==viewer::CandidateKind::Vertex)return points.contains(key);
        return candidate.kind!=viewer::CandidateKind::Plane||planes.contains(key);
    };
    dialog->refresh_references();
    properties_dialog_=dialog;properties_dialog_instance_path_=prefix;
    const auto local=[prefix,dialog](viewer::ViewerCandidate candidate) {
        // Final faces are intentional region selections. Attachment entry uses
        // the ordinary authored-reference ancestry without altering the solver.
        if(dialog->active_input()!=FlexibilityDefinitionDialog::Input::Region)candidate=placement_reference_source_candidate(std::move(candidate));
        if(candidate.instance_path!=prefix)return std::optional<viewer::ViewerCandidate>{};
        candidate.instance_path.clear();return std::optional(std::move(candidate));
    };
    // The edit generation is immutable. Resolve the span only when an
    // attachment changes, never for each change of a numeric limit.
    using SpanKey=std::tuple<std::string,kernel::VertexReference,kernel::VertexReference,kernel::FaceReference>;
    dialog->changed=[this,dialog,current,prefix,local,owner_id,key=std::optional<SpanKey>{},length=0.]() mutable {
        // A draft change or reference-entry action ends the disposable test
        // before restoring exact nominal geometry for picking/inspection.
        const bool testing=FlexibilityMotionController::find(this)!=nullptr;
        delete FlexibilityMotionController::find(this);dialog->set_preview_active(false);
        if(testing)rebuild_application_toolbar();
        const auto& d=dialog->pending;
        const bool leaf=d.kind==mechanisms::FlexibilityKind::LeafSpring&&d.bend_plane&&
            !d.fixed_point.owner_id.empty()&&!d.moving_point.owner_id.empty()&&current();
        if(leaf) {
            const SpanKey next{d.body_id,d.fixed_point,d.moving_point,*d.bend_plane};
            if(key!=next) {
                key=next;
                try{length=document::resolve_body_flexibility_frame(workspace_.open_part(owner_id)->session,d).length;}
                catch(const document::FlexibilityPreparationError&){length=0;}
            }
        }
        dialog->show_leaf_travel(leaf?length:0.);
        const bool active=dialog->active_input()!=FlexibilityDefinitionDialog::Input::None;
        const bool region=dialog->active_input()==FlexibilityDefinitionDialog::Input::Region;
        viewer_->clear_selection();viewer_->set_visible_reference_selection(active&&!region,active&&!region);
        // View entry selects the actual final face, including a trimmed face.
        // Whole-feature entry remains available explicitly through the Tree.
        viewer_->set_result_face_selection(region);
        viewer_->set_selection_contract(region?std::vector{viewer::CandidateKind::Face}:
            std::vector{viewer::CandidateKind::Vertex,viewer::CandidateKind::Plane,viewer::CandidateKind::Face});
        viewer_->set_candidate_filter([current,local,dialog,active](const auto& candidate){
            if(!active||!current())return false;const auto c=local(candidate);return c&&dialog->accepts(*c);
        });
        feature_reference_pick_=[dialog,current,local](const auto& candidate){if(current())if(const auto c=local(candidate))dialog->set_reference(*c);};
        feature_reference_end_=[dialog]{dialog->end_input();};tree_->setProperty("commandSelectionActive",active);
        std::set<viewer::EdgeKey> references;std::vector<kernel::ViewerEdge> inspection;
        for(const auto& candidate:dialog->inspected()) {
            if(candidate.kind==viewer::CandidateKind::Container) {
                for(auto edge:viewer_->mesh().edges)if(edge.reference.instance_path==prefix&&
                        (edge.reference.owner_id==candidate.owner_id||edge.display_owner_id==candidate.owner_id)) {
                    edge.overlay=true;edge.color="#00D1FF";inspection.push_back(std::move(edge));
                }
            }else references.emplace(candidate.owner_id,candidate.semantic_key,prefix);
        }
        viewer_->set_transient_edges(std::move(inspection));viewer_->set_constraint_reference_highlights({},std::move(references));
    };
    dialog->set_preview_available(owner_id==top_id);
    dialog->try_requested=[this,dialog,current,owner_id,top_id](bool on) {
        delete FlexibilityMotionController::find(this);dialog->set_preview_active(false);
        if(on&&current()&&owner_id==top_id) {
            const auto* part=workspace_.open_part(owner_id);
            auto* controller=new FlexibilityMotionController(this,viewer_,part->session,dialog->pending.id,
                [this,dialog,current]{return current()&&properties_dialog_==dialog&&active_sketch_id_.empty()&&
                    !active_browser_&&!active_file_manager_&&!active_preview_&&!active_render_page_;},
                [this,dialog](const QString& text){
                    state_->setText(text);command_guidance_->set_message(text,false);
                    const auto* motion=FlexibilityMotionController::find(this);
                    const bool active=motion&&motion->active();dialog->set_preview_active(active);
                    dialog->show_submission_error(active?QString{}:text);
                },dialog->pending);
            viewer_->clear_selection();controller->prepare();
            dialog->set_preview_active(controller->active());
        }
        rebuild_application_toolbar();
    };
    connect(dialog,&QDialog::finished,this,[this] {
        delete FlexibilityMotionController::find(this);
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();feature_reference_pick_={};feature_reference_end_={};
        viewer_->set_transient_edges({});viewer_->set_constraint_reference_highlights({},{});viewer_->set_visible_reference_selection(false,false);
        viewer_->set_result_face_selection(false);
        viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    update_application_actions();rebuild_application_toolbar();dialog->show();dialog->changed();
}
}
