#include "assembly_workspace_window.hpp"
#include "shaft_thread_dialog.hpp"
#include "shaft_thread_preview.hpp"
#include "assembly_scene_reference.hpp"
#include <zima/workspace/shaft_thread_operations.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QLabel>
#include <QTreeWidget>
namespace zima::app {
void AssemblyWorkspaceWindow::show_shaft_thread_properties(const std::string& id) {
    if (properties_dialog_) return;
    auto* part=workspace_.open_part(workspace_.active_document_id());
    if (!part || part->session.calculated_boundaries().empty()) return;
    const auto occurrence=resolve_active_occurrence(part->session.document().document_id);
    if (!occurrence) return;
    std::function<bool()> retain_creation_scene;
    if(id.empty()&&active_sketch_id_.empty()&&construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_)&&!part_rollback_&&!assembly_cut_rollback_&&
            !construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;}))
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    auto initial=document::PartDocument::create_shaft_thread_container();
    initial.name=part->session.document().next_numbered_name(
        tr("Závit").toStdString(),initial.id);
    if (!id.empty()) {
        const auto* stored=part->session.document().find_container(id);
        if (!stored || stored->feature_kind!=document::FeatureKind::ShaftThread) return;
        initial=*stored;
        const auto boundary=part_history_rollback_boundary(id);
        if (!boundary) {
            state_->setText(tr("Chybí vypočtený vstup závitu. Regenerujte Part."));return;
        }
        part_rollback_=PartRollbackContext{part->session.document().document_id,*occurrence,boundary->history_index,boundary->input_body};
    } else {
        const auto count=part->session.document().body_operation_count_at_history_cursor();
        if (count==0 || count>part->session.calculated_boundaries().size()) return;
    }
    // Reference packets are compacted into the last boundary. Offer only
    // owners preceding this edit/insertion while displaying the rollback body.
    set_primitive_reference_geometry(workspace::shaft_thread_input_references(*part,id));
    if (id.empty() && std::ranges::none_of(primitive_reference_geometry_.triangle_references,
            [](const auto& reference) { return static_cast<bool>(reference.surface); })) {
        set_primitive_reference_geometry({});part_rollback_.reset();
        state_->setText(tr("Pro výběr ploch závitu chybí uložená geometrie. Nejprve regenerujte Part."));
        return;
    }
    if (!id.empty()) {
        // Fallback is for regeneration and display, never for accepting a
        // missing reference while explicitly repairing feature properties.
        const auto present=[&](const kernel::FaceReference& ref) {
            return std::ranges::any_of(primitive_reference_geometry_.triangle_references,
                [&](const auto& candidate) { return candidate==ref && candidate.surface; });
        };
        auto& p=initial.shaft_thread;
        const auto support=std::ranges::find_if(primitive_reference_geometry_.triangle_references,
            [&](const auto& candidate){return candidate==p.cylinder&&candidate.surface;});
        p.cylinder=support==primitive_reference_geometry_.triangle_references.end()?kernel::FaceReference{}:*support;
        if (!present(p.start)) p.start={};
        if (p.chamfer && !present(*p.chamfer)) p.chamfer.reset();
        if (p.end && !present(*p.end)) p.end.reset();
    }
    const auto document_id=part->session.document().document_id;
    auto* dialog=new ShaftThreadDialog(initial,[this,document_id,editing=!id.empty()](auto feature) {
        try {
            static_cast<void>(workspace::commit_shaft_thread(workspace_,kernel_,document_id,std::move(feature),
                editing?workspace::ShaftThreadEditMode::Replace:workspace::ShaftThreadEditMode::Create));
        }catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
    },this);
    // Thread inputs are faces, not whole Origins. Consume the existing binding
    // guard so generic dialog registration does not recreate the unused button.
    dialog->setProperty("originSelectionBound",true);
    shaft_thread_dialog_=dialog;properties_dialog_=dialog;track_tree_edit(dialog);
    properties_dialog_instance_path_=*occurrence;
    primitive_parameter_owner_id_=initial.id;
    construction_dimension_object_id_=initial.id;

    tree_->setProperty("commandSelectionActive",true);
    dialog->changed=[this,retain_creation_scene] { refresh_shaft_thread_preview(retain_creation_scene); };
    connect(dialog,&QDialog::finished,this,[this,retain_creation_scene] {
        shaft_thread_dialog_=nullptr;properties_dialog_=nullptr;
        properties_dialog_instance_path_.clear();
        parameter_dimension_preview_.reset();primitive_parameter_owner_id_.clear();
        construction_dimension_object_id_.clear();set_primitive_reference_geometry({});
        part_rollback_.reset();
        tree_->setProperty("commandSelectionActive",false);
        viewer_->set_transient_edges({});viewer_->set_transient_dimensions({});
        viewer_->set_constraint_reference_highlights({},{});viewer_->set_feature_preview_owners({});
        viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain_creation_scene);
    });
    dialog->show();refresh_shaft_thread_preview(retain_creation_scene);
}

void AssemblyWorkspaceWindow::refresh_shaft_thread_preview(std::function<bool()> retain_input) {
    if (!shaft_thread_dialog_) return;
    const auto pending=shaft_thread_dialog_->pending();
    parameter_dimension_preview_=pending;
    preserve_view_on_refresh_=true;refresh_scene({},true,retain_input,{},true);
    try {
        auto mesh=shaft_thread_preview(pending,primitive_reference_geometry_);
        if (!properties_dialog_instance_path_.empty()) {
            const auto path=assembly::InstancePath::decode(properties_dialog_instance_path_);
            for (auto& edge : mesh.edges) for (auto& point : edge.points)
                point=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,point);
        }
        viewer_->set_transient_edges(std::move(mesh.edges));
        state_->setText(tr("Závit: zkontrolujte náhled. OK vytvoří plochy závitu."));
    } catch (const std::exception& error) {
        viewer_->set_transient_edges({});state_->setText(QObject::tr(error.what()));
    }
    const int row=shaft_thread_dialog_->active_reference();
    const auto path=properties_dialog_instance_path_;
    std::set<viewer::EdgeKey> highlights;
    for (int i=0;i<4;++i) if (shaft_thread_dialog_->inspected(i)) {
        const auto ref=shaft_thread_dialog_->reference(i);
        if (ref) highlights.insert({ref->owner_id,ref->semantic_key,path});
    }
    viewer_->set_constraint_reference_highlights({},std::move(highlights));
    viewer_->clear_selection();
    viewer_->set_selection_contract(row>=0 ? std::vector{viewer::CandidateKind::Face}
        : std::vector{viewer::CandidateKind::Dimension});
    viewer_->set_candidate_filter([this,row,path,owner=pending.id](const auto& candidate) {
        if (candidate.instance_path!=path) return false;
        if (row<0) return candidate.kind==viewer::CandidateKind::Dimension &&
            candidate.owner_id==owner && candidate.semantic_key.starts_with("parameter:");
        if (candidate.kind!=viewer::CandidateKind::Face) return false;
        const auto found=std::ranges::find_if(primitive_reference_geometry_.triangle_references,[&](const auto& ref) {
            return ref.owner_id==candidate.owner_id && ref.semantic_key==candidate.semantic_key && ref.surface;
        });
        if (found==primitive_reference_geometry_.triangle_references.end()) return false;
        if (row==3) return found->surface->kind==kernel::SurfaceGeometry::Kind::Plane ||
            found->surface->kind==kernel::SurfaceGeometry::Kind::Cylinder ||
            found->surface->kind==kernel::SurfaceGeometry::Kind::Cone;
        const auto wanted=row==0 ? kernel::SurfaceGeometry::Kind::Cylinder
            : row==2 ? kernel::SurfaceGeometry::Kind::Cone : kernel::SurfaceGeometry::Kind::Plane;
        return found->surface->kind==wanted;
    });
}

void AssemblyWorkspaceWindow::accept_shaft_thread_reference(const viewer::ViewerCandidate& candidate) {
    if (!shaft_thread_dialog_ || shaft_thread_dialog_->active_reference()<0 ||
        candidate.instance_path!=properties_dialog_instance_path_) return;
    const auto found=std::ranges::find_if(primitive_reference_geometry_.triangle_references,[&](const auto& ref) {
        return ref.owner_id==candidate.owner_id && ref.semantic_key==candidate.semantic_key && ref.surface;
    });
    if (found==primitive_reference_geometry_.triangle_references.end()) return;
    auto reference=*found;reference.instance_path.clear();
    QString label=QString::fromStdString(reference.semantic_key);
    if (const auto* part=workspace_.open_part(workspace_.active_document_id()))
        if (const auto* owner=part->session.document().find_container(reference.owner_id))
            label=QString::fromStdString(owner->name)+" / "+label;
    shaft_thread_dialog_->set_reference(std::move(reference),label);
}
}
