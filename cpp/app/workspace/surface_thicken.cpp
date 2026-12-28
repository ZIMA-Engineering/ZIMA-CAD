#include "workspace_internal.hpp"
#include "../assembly_scene_reference.hpp"
#include "../surface_thicken_dialog.hpp"
#include "../panel_hem_dialog.hpp"
#include <zima/kernel/panel_surface.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/document/metadata.hpp>
#include "../surface_thicken_selection.hpp"
#include <zima/document/boundary_surface.hpp>
#include <zima/workspace/surface_thicken_operations.hpp>
#include <zima/workspace/panel_blank.hpp>
#include <zima/workspace/sketch_properties.hpp>
namespace zima::app {
void AssemblyWorkspaceWindow::show_surface_thicken_properties(const std::string& id,bool sheet_panel,bool blank) {
    if(properties_dialog_)return;
    auto* part=workspace_.open_part(workspace_.active_document_id());if(!part)return;
    try {
        const auto document_id=workspace_.active_document_id();const auto occurrence=resolve_active_occurrence(document_id);
        if(!occurrence)throw std::invalid_argument("Activate the exact Part occurrence first.");
        const auto* stored=part->session.document().find_container(id);auto feature=stored?*stored:document::create_surface_thicken();
        if(stored&&stored->surface_thicken.hem)return show_panel_hem_properties(id);
        if(!stored){
            if(sheet_panel){
                auto& panel=feature.surface_thicken;
                panel.sheet_panel=true;
                panel.side=kernel::SurfaceThicknessSide::Second;
                panel.thickness=document::sheet_metal_defaults(part->session.document()).thickness_mm.value_or(1.);
            }
            feature.name=part->session.document().next_numbered_name(
                (blank?tr("Estimate blank"):sheet_panel?tr("Sheet from Surface"):tr("Zesílit plochu")).toStdString(),feature.id);
        }
        // Creation changes only private reference fields. Keep the actual
        // calculated input while its source and displayed occurrence remain current.
        std::function<bool()> retain_creation_scene;
        const auto& source=part->session.document();
        if(!stored&&active_sketch_id_.empty()&&construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_)&&
                !part_rollback_&&!assembly_cut_rollback_&&!construction_parameter_preview_&&
                visible_local_origin_ids_.empty()&&source.effective_history_cursor()==source.history_order.size()&&
                std::ranges::all_of(source.body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;}))
            retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
        const auto rollback=stored?part_history_rollback_boundary(id):std::optional<document::HistoryRollbackBoundary>{};
        if(stored&&!rollback)throw std::invalid_argument("Regenerate the Part before editing this feature.");
        auto* dialog=new SurfaceThickenDialog(feature,[this,document_id](auto pending){
            static_cast<void>(workspace::commit_surface_thicken(workspace_,kernel_,document_id,std::move(pending)));
        },this,blank);
        if(blank)dialog->estimate=[this,dialog,document_id,path=*occurrence](const auto& pending,bool across,double fraction){
            const auto& input=pending.surface_thicken;
            const auto& faces=viewer_->mesh().triangle_references;
            const auto face=std::ranges::find_if(faces,[&](const auto& f){
                return f.surface_result&&f.instance_path==path&&f.owner_id==input.face.owner_id&&
                    f.semantic_key==input.face.semantic_key;
            });
            if(face==faces.end())throw std::invalid_argument("Select a face with an exact surface and trim loops.");
            // Use Part-local coordinates, including when the edited occurrence is rotated.
            auto surface=face->exact_surface;
            if(!surface||!path.empty()) {
                const auto* body=workspace::calculated_operation_input(workspace_.open_part(document_id)->session);
                if(!body)throw std::invalid_argument("Select a face with an exact surface and trim loops.");
                surface=kernel::resolve_panel_surface(*body,input.face);
            }
            const auto estimate=workspace::blank::estimate(*surface,across,fraction,input.thickness);
            auto sketch=workspace::blank::editable_sketch(estimate);
            auto container=document::PartDocument::create_sketch_container();
            sketch.name=container.name=pending.name;sketch.owner_container_id=container.id;
            static_cast<void>(workspace::commit_part_sketch_properties(workspace_,kernel_,document_id,
                std::move(sketch),container.placement,container));
            dialog->setProperty("blankResult",tr("Estimated blank. Largest change in edge length: %1 %.")
                .arg(QLocale().toString(100.*estimate.max_edge_error,'f',3)));
        };
        properties_dialog_=dialog;properties_dialog_instance_path_=*occurrence;track_tree_edit(dialog);
        if(rollback)part_rollback_=PartRollbackContext{document_id,*occurrence,rollback->history_index,rollback->input_body};
        tree_->setProperty("commandSelectionActive",true);
        dialog->label=[this,document_id,path=*occurrence](auto reference) {
            const auto* owner=workspace_.open_part(document_id)->session.document().find_container(reference.owner_id);
            reference.instance_path=path;
            return QString::fromStdString(owner?owner->name:reference.owner_id)+" / "+
                reference_display_label(reference,viewer_->mesh().original_references).value_or(tr("Plocha"));
        };
        auto offered=std::make_shared<std::set<std::pair<std::string,std::string>>>();
        auto selection=std::make_shared<std::optional<SurfaceThickenSelection>>();
        const auto resolve=[this,dialog,document_id,offered,path=*occurrence](const viewer::ViewerCandidate& candidate)->std::optional<kernel::FaceReference> {
            if(candidate.instance_path!=path||candidate.kind!=viewer::CandidateKind::Face||candidate.geometry!=viewer::CandidateGeometry::OriginalReference)return {};
            kernel::FaceReference reference{candidate.owner_id,candidate.semantic_key,{}};
            const auto& doc=workspace_.open_part(document_id)->session.document();
            if(!document::boundary_surface_support_allowed(doc,dialog->pending.id,reference))return {};
            if(!offered->contains({reference.owner_id,reference.semantic_key}))return {};
            return reference;
        };
        const auto update=[this,dialog,resolve,selection,blank,path=*occurrence] {
            viewer_->set_original_container_selection(true);viewer_->set_original_face_selection(true);
            viewer_->set_selection_contract({viewer::CandidateKind::Face});
            viewer_->set_candidate_filter([dialog,resolve](const auto& candidate){return dialog->active_row()>=0&&resolve(candidate).has_value();},false);
            std::vector<viewer::ViewerCandidate> faces;
            if(dialog->inspected()) {
                const auto& input=dialog->pending.surface_thicken.face;
                if(*selection)for(const auto& reference:blank?std::vector<kernel::FaceReference>{input}:(*selection)->faces(input)) {
                    viewer::ViewerCandidate candidate;
                    candidate.kind=viewer::CandidateKind::Face;candidate.geometry=viewer::CandidateGeometry::OriginalReference;
                    candidate.owner_id=reference.owner_id;candidate.semantic_key=reference.semantic_key;candidate.instance_path=path;faces.push_back(std::move(candidate));
                }
            }
            viewer_->set_inspected_faces(std::move(faces));
        };
        feature_reference_pick_=[this,dialog,resolve](const auto& candidate) {const auto reference=resolve(candidate);if(!reference)return;dialog->set_face(*reference);viewer_->clear_selection();};
        feature_reference_end_=[dialog]{dialog->end_entry();};dialog->changed=update;
        connect(dialog,&QDialog::finished,this,[this,dialog,retain_creation_scene] {
            dialog->changed={};feature_reference_pick_={};feature_reference_end_={};properties_dialog_=nullptr;
            part_rollback_.reset();properties_dialog_instance_path_.clear();viewer_->set_original_container_selection(false);
            viewer_->set_original_face_selection(false);viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->set_inspected_faces({});viewer_->clear_selection();
            tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain_creation_scene);
            if(dialog->property("blankResult").isValid())state_->setText(dialog->property("blankResult").toString());
        });
        preserve_view_on_refresh_=true;refresh_scene({},true,retain_creation_scene);
        for(const auto& face:viewer_->mesh().triangle_references)if(face.instance_path==*occurrence&&face.surface_result)
            offered->emplace(face.owner_id,face.semantic_key);
        selection->emplace(viewer_->mesh(),*occurrence);
        dialog->refresh();dialog->show();update();
    }catch(const std::exception& error){state_->setText(tr(error.what()));}
}
}

namespace zima::app {
void AssemblyWorkspaceWindow::show_panel_hem_properties(const std::string& id) {
    if(properties_dialog_)return;
    const auto document_id=workspace_.active_document_id();
    auto* part=workspace_.open_part(document_id);
    if(!part)return;
    try {
        const auto occurrence=resolve_active_occurrence(document_id);
        if(!occurrence)throw std::invalid_argument("Activate the exact Part occurrence first.");
        const auto& source=part->session.document();
        const auto* stored=source.find_container(id);
        const auto rollback=stored?part_history_rollback_boundary(id):std::optional<document::HistoryRollbackBoundary>{};
        if(stored&&(!rollback||!stored->surface_thicken.hem))
            throw std::invalid_argument("Regenerate the Part before editing this feature.");
        auto feature=stored?*stored:document::create_surface_thicken();
        if(!stored){
            feature.name=source.next_numbered_name(tr("Panel hem").toStdString(),feature.id);
            feature.surface_thicken.hem.emplace();
            feature.surface_thicken.thickness=document::sheet_metal_defaults(source).thickness_mm.value_or(1.);
        }
        // Filter on the current active Body, not historical authored edges or passive context.
        using Key=std::pair<std::string,std::string>;
        auto rims=std::make_shared<std::map<Key,std::set<Key>>>();
        if(const auto* input=workspace::calculated_operation_input(part->session,id))
            for(const auto& e:input->mesh.edges){
                if(!e.reference.valid()||e.parameter_seam||e.edge_treatment_side_references.size()!=2)continue;
                for(const auto& f:e.edge_treatment_side_references)if(f.valid()&&!f.surface_result)
                    (*rims)[{f.owner_id,f.semantic_key}].emplace(e.reference.owner_id,e.reference.semantic_key);
            }
        std::function<bool()> retain;
        if(!stored&&active_sketch_id_.empty()&&construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_)&&
            !part_rollback_&&!assembly_cut_rollback_&&!construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            source.effective_history_cursor()==source.history_order.size()&&
            std::ranges::all_of(source.body_history.bodies(),[](const auto& b){return b.visible&&!b.suppressed;}))
            retain=retain_active_assembly_input(workspace_,*viewer_);
        auto* dialog=new PanelHemDialog(feature,[this,document_id](auto pending){
            static_cast<void>(workspace::commit_surface_thicken(workspace_,kernel_,document_id,std::move(pending)));
        },this);
        properties_dialog_=dialog;properties_dialog_instance_path_=*occurrence;track_tree_edit(dialog);
        if(rollback)part_rollback_=PartRollbackContext{document_id,*occurrence,rollback->history_index,rollback->input_body};
        tree_->setProperty("commandSelectionActive",true);
        dialog->label=[this,dialog,document_id,path=*occurrence](int row){
            const auto describe=[&](auto ref,QString fallback){
                const auto* owner=workspace_.open_part(document_id)->session.document().find_container(ref.owner_id);
                ref.instance_path=path;
                return QString::fromStdString(owner?owner->name:ref.owner_id)+" / "+
                    reference_display_label(ref,viewer_->mesh().original_references).value_or(fallback);
            };
            const auto& input=dialog->pending.surface_thicken;
            return row?describe(input.hem->edge,tr("Hrana")):describe(input.face,tr("Plocha"));
        };
        const auto allowed=[path=*occurrence,rims,dialog](const viewer::ViewerCandidate& c){
            if(c.instance_path!=path||c.geometry!=viewer::CandidateGeometry::Display)return false;
            const Key key{c.owner_id,c.semantic_key};
            if(dialog->active_row()==0)return c.kind==viewer::CandidateKind::Face&&rims->contains(key);
            if(dialog->active_row()!=1||c.kind!=viewer::CandidateKind::Edge)return false;
            const auto& f=dialog->pending.surface_thicken.face;
            const auto found=rims->find({f.owner_id,f.semantic_key});
            return found!=rims->end()&&found->second.contains(key);
        };
        const auto update=[this,dialog,allowed,path=*occurrence]{
            viewer_->set_selection_contract({dialog->active_row()==1?viewer::CandidateKind::Edge:viewer::CandidateKind::Face});
            viewer_->set_candidate_filter(allowed,false);
            std::vector<viewer::ViewerCandidate> faces;
            std::set<viewer::EdgeKey> edges;
            const auto& input=dialog->pending.surface_thicken;
            if(dialog->inspected(0)){
                viewer::ViewerCandidate c;
                c.kind=viewer::CandidateKind::Face;c.geometry=viewer::CandidateGeometry::Display;
                c.owner_id=input.face.owner_id;c.semantic_key=input.face.semantic_key;c.instance_path=path;
                faces.push_back(std::move(c));
            }
            if(dialog->inspected(1)){
                const auto& e=input.hem->edge;
                edges.insert({e.owner_id,e.semantic_key,path});
            }
            viewer_->set_inspected_faces(std::move(faces));
            viewer_->set_constraint_reference_highlights({},std::move(edges));
        };
        feature_reference_pick_=[this,dialog,allowed](const auto& c){
            if(!allowed(c))return;
            if(dialog->active_row()==0)dialog->set_face({c.owner_id,c.semantic_key,{}});
            else dialog->set_edge({c.owner_id,c.semantic_key,{}});
            viewer_->clear_selection();
        };
        feature_reference_end_=[dialog]{dialog->end_entry();};dialog->changed=update;
        connect(dialog,&QDialog::finished,this,[this,dialog,retain]{
            dialog->changed={};feature_reference_pick_={};feature_reference_end_={};properties_dialog_=nullptr;
            part_rollback_.reset();properties_dialog_instance_path_.clear();
            viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->set_inspected_faces({});
            viewer_->set_constraint_reference_highlights({},{});viewer_->clear_selection();
            tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain);
        });
        preserve_view_on_refresh_=true;refresh_scene({},true,retain);
        dialog->refresh();dialog->show();update();
    }catch(const std::exception& e){state_->setText(tr(e.what()));}
}
}
