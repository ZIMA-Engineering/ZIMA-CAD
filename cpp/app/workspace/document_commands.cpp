#include <zima/drawing/measurement_dimension.hpp>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include "../drawing_annotation_layout.hpp"
#include "workspace_internal.hpp"
#include "family_table_access.hpp"
#include "../document_numeric_display.hpp"
#include "../body_properties_display.hpp"
#include "../symbol_family_dialog.hpp"
#include <zima/workspace/symbol_operations.hpp>
#include <zima/workspace/metadata_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/sheet_state_operations.hpp>
#include <zima/workspace/sheet_exchange_operations.hpp>
#include <zima/workspace/export_operations.hpp>
#include <zima/interchange/dxf.hpp>
#include <zima/workspace/operation_input.hpp>
#include "../sheet_state_dialog.hpp"
#include "../sheet_tab_dialog.hpp"
#include "../sheet_tab_selection.hpp"
#include "../sheet_transition_dialog.hpp"
#include <zima/workspace/sheet_transition_operations.hpp>
#include "../sheet_state_selection.hpp"
#include "../sheet_from_body_dialog.hpp"
#include <zima/document/sketch_placement.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/solid_state_operations.hpp>
#include "../solid_state_dialog.hpp"
#include "../solid_state_selection.hpp"
#include "../assembly_scene_reference.hpp"
#include "../routing_port_panel.hpp"
#include "../reference_display.hpp"

namespace zima::app {
using namespace workspace_detail;

void AssemblyWorkspaceWindow::show_sheet_from_body(const std::string& container_id) {
    if(properties_dialog_)return;
    const auto document_id=workspace_.active_document_id();
    const auto* part=workspace_.open_part(document_id);if(!part)return;
    std::function<bool()> retain_creation_scene;
    if(container_id.empty()&&active_sketch_id_.empty()&&construction_dimension_object_id_.empty()&&
            has_only_native_assembly_dimensions(*viewer_)&&!part_rollback_&&!assembly_cut_rollback_&&
            !construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;}))
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    try {
        const auto rollback=container_id.empty()?std::optional<document::HistoryRollbackBoundary>{}:
            part_history_rollback_boundary(container_id);
        if(!container_id.empty()&&!rollback)
            throw std::invalid_argument("Regenerate the Part before editing this feature.");
        const auto& source=part->session.document();
        const auto* stored=source.find_container(container_id);
        auto initial=stored?std::optional{stored->sheet_from_body}:std::nullopt;
        if(initial&&!initial->child_bindings.empty()&&
                std::ranges::all_of(initial->child_bindings,[](const auto& child){return child.detached;})) {
            initial->source_face={};initial->included_faces.clear();initial->rip_sketches.clear();
        }
        const auto* target=source.body_history.find(source.body_history.active_body_id());
        if(!target||target->derived_copy)throw std::invalid_argument("Sheet from Body requires an editable active Body.");
        const auto path=resolve_active_occurrence(document_id);if(!path)throw std::invalid_argument("Activate the exact Part occurrence first.");
        auto geometry=workspace::construction_reference_source_geometry(part->session.calculated_boundaries());
        const bool replaces_body=initial?initial->replaces_body:std::ranges::any_of(target->entries,[&](const auto& entry) {
            const auto* feature=source.find_container(entry.id);
            return feature&&feature->feature_kind!=document::FeatureKind::Sketch&&
                !(feature->feature_kind==document::FeatureKind::Feature&&feature->feature.type==document::FeatureType::Sketch);
        });
        std::set<std::pair<std::string,std::string>> current_faces;
        if(!part->session.calculated_boundaries().empty())
            for(const auto& [body,output]:part->session.calculated_boundaries().back().body_outputs)
                if(output->calculation_errors.empty())for(const auto& face:output->mesh.triangle_references)
                    current_faces.emplace(face.owner_id,face.semantic_key);
        if(rollback&&replaces_body) {
            current_faces.clear();geometry={};
            if(rollback->input_body) {
                geometry=workspace::construction_reference_source_geometry({*rollback->input_body});
                for(const auto& face:rollback->input_body->mesh.triangle_references)
                    current_faces.emplace(face.owner_id,face.semantic_key);
            }
        }
        const auto& order=source.body_history.order();const auto target_position=std::ranges::find(order,target->scope.id);
        auto offered=std::make_shared<std::map<std::pair<std::string,std::string>,kernel::FaceReference>>();
        auto offered_root=std::make_shared<std::set<std::pair<std::string,std::string>>>();
        for(const auto& face:geometry.triangle_references) {
            const auto* owner=source.body_owner_for_object(face.owner_id);
            if(!owner||!owner->visible||!current_faces.contains({face.owner_id,face.semantic_key})||
                    !(!replaces_body?std::ranges::find(order,owner->scope.id)<target_position:owner->scope.id==target->scope.id)||
                    !face.instance_path.empty()||!face.surface||
                    (face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane&&
                     face.surface->kind!=kernel::SurfaceGeometry::Kind::Cylinder))continue;
            offered->emplace(std::pair{face.owner_id,face.semantic_key},face);
            if(face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)
                offered_root->emplace(face.owner_id,face.semantic_key);
        }
        // A RIP input is one complete, independently editable ordinary Sketch.
        // Index both its displayed Sketch identity and its owning history
        // container, because the viewer packet may expose either identity.
        using RipCandidate=std::tuple<std::string,QString,std::string>;
        auto offered_rips=std::make_shared<std::map<std::string,RipCandidate>>();
        const auto has_ordinary_geometry=[](const auto& sketch) {
            const auto ordinary=[](const auto& values) {
                return std::ranges::any_of(values,[](const auto& value){return !value.construction;});
            };
            return ordinary(sketch.segments)||ordinary(sketch.circles)||ordinary(sketch.arcs)||
                ordinary(sketch.ellipses)||ordinary(sketch.elliptical_arcs)||ordinary(sketch.bsplines);
        };
        for(const auto& sketch:source.sketches) {
            const auto* feature=source.find_container(sketch.owner_container_id);
            const auto* owner=source.body_owner_for_object(sketch.owner_container_id);
            if(sketch.suppressed||!feature||feature->suppressed||
                    !owner||!owner->visible||!has_ordinary_geometry(sketch)||
                    !(!replaces_body?std::ranges::find(order,owner->scope.id)<target_position:
                        owner->scope.id==target->scope.id&&
                        std::ranges::find(target->entries,feature->id,&document::PartHistoryEntry::id)<
                            target->entries.begin()+static_cast<std::ptrdiff_t>(target->cursor)))continue;
            const RipCandidate candidate{sketch.id,QString::fromStdString(sketch.name),owner->scope.id};
            offered_rips->emplace(sketch.id,candidate);
            // A standalone Sketch row identifies its single Sketch. Other
            // feature rows may own several profiles: require the exact child.
            if(feature->feature_kind==document::FeatureKind::Sketch||
                    (feature->feature_kind==document::FeatureKind::Feature&&
                     feature->feature.type==document::FeatureType::Sketch))
                offered_rips->emplace(feature->id,candidate);
        }
        const auto pending_marker=stored?*stored:document::PartDocument::create_sheet_from_body_container();
        auto* dialog=new SheetFromBodyDialog(document::sheet_metal_defaults(source).thickness_mm.value_or(1.),
            [this,document_id,container_id,initial,pending_marker](auto face,double thickness,
                    bool thickness_override,auto included_faces,auto rip_sketches,auto rip_drafts) {
                auto* state=workspace_.open_part(document_id);if(!state)throw std::invalid_argument("Sheet from Body requires a calculated source body.");
                auto staged=state->session.document();
                const bool changed_rips=workspace::stage_sheet_from_body_rips(staged,container_id,rip_sketches,rip_drafts);
                const auto same_face=[](const auto& first,const auto& second) {
                    return first.owner_id==second.owner_id&&first.semantic_key==second.semantic_key&&
                        first.instance_path==second.instance_path;
                };
                if(!changed_rips&&initial&&initial->thickness==thickness&&initial->thickness_override==thickness_override&&
                        initial->rip_sketches==rip_sketches&&
                        (face?same_face(*face,initial->source_face.reference):!initial->source_face.reference.valid())&&
                        included_faces.size()==initial->included_faces.size()&&
                        std::equal(included_faces.begin(),included_faces.end(),initial->included_faces.begin(),
                            [&](const auto& value,const auto& binding){return same_face(value,binding.reference);}))return;
                workspace::SheetBodyConversion result;
                begin_status_operation(tr("Vytvářím plech z tělesa…"));
                try {
                    try {run_background_task([source=staged,cache=state->session.calculated_boundaries(),container_id,face,thickness,thickness_override,included_faces,rip_sketches,&result]{
                        kernel::OcctKernel kernel;
                        if(!container_id.empty()) {
                            result=workspace::prepare_edited_sheet_from_body(source,cache,container_id,
                                face,thickness,kernel,thickness_override,std::move(included_faces),std::move(rip_sketches));
                            return;
                        }
                        if(!face) {
                            result=workspace::prepare_sheet_from_body_boundary(
                                source,cache,thickness,kernel,thickness_override);
                            return;
                        }
                        result=workspace::prepare_sheet_from_body(
                            source,cache,*face,thickness,kernel,
                            thickness_override,std::move(included_faces),
                            std::move(rip_sketches));
                    });}catch(const std::exception& error) {
                        auto* attempt=workspace::ModelingConfirmationAttempt::current();
                        if(!face||!attempt||!attempt->applies(staged))throw;
                        workspace::stage_unresolved_sheet_from_body(staged,pending_marker,*face,
                            thickness,thickness_override,included_faces,rip_sketches);
                        result.container_id=pending_marker.id;result.created.clear();result.skipped=0;
                        const std::string message=error.what();
                        workspace::PartCalculationPolicy policy;policy.reject_errors=false;
                        result.calculated=attempt->calculate(staged,policy,[&](auto& candidate,const auto& recovery) {
                            std::vector<kernel::BodyResult> calculated;
                            run_background_task([&] {
                                kernel::OcctKernel kernel;
                                calculated=workspace::calculate_part_with_resolved_references(kernel,candidate,
                                    &state->session.calculated_boundaries(),recovery);
                            });
                            if(calculated.empty())throw std::runtime_error(message);
                            const auto* conversion=candidate.find_container(result.container_id);
                            if(conversion&&(conversion->sheet_from_body.child_bindings.empty()||
                                    std::ranges::any_of(conversion->sheet_from_body.child_bindings,[](const auto& binding) {
                                        return !binding.detached&&!binding.references_valid;
                                    })))
                                calculated.back().calculation_errors[result.container_id]=message;
                            return calculated;
                        });
                        result.document=std::move(staged);
                    }
                    if(auto* conversion=result.document.find_container(
                            result.container_id))
                        if(container_id.empty())conversion->name=result.document.next_numbered_name(
                            tr("Plech z tělesa").toStdString(),
                            conversion->id);
                    for(auto& feature:result.document.history)if(std::ranges::find(result.created,feature.id)!=result.created.end()) {
                        feature.name=result.document.next_numbered_name(
                            (feature.feature_kind==document::FeatureKind::Flat?tr("Tabule"):tr("Ohyb")).toStdString(),feature.id);
                        for(auto& sketch:result.document.sketches)if(sketch.owner_container_id==feature.id)sketch.name=feature.name;
                    }
                    workspace::commit_part_document(workspace_,document_id,std::move(result.document),std::move(result.calculated));
                    if(workspace::confirmed_unresolved_modeling_definition(result.container_id))
                        finish_status_operation(tr("Definition saved as unresolved."),false);
                    else finish_status_operation(tr("Vytvořeno prvků plechu: %1. Přeskočeno ploch: %2.").arg(result.created.size()).arg(result.skipped));
                }catch(...){finish_status_operation(tr("Převod tělesa na plech se nezdařil."),false);throw;}
            },this);
        if(initial) {
            dialog->rip_editor=*stored;
            const auto resolved=[&](const kernel::FaceReference& face) {
                const auto found=offered->find({face.owner_id,face.semantic_key});
                return found==offered->end()?face:found->second;
            };
            std::vector<kernel::FaceReference> included;
            for(const auto& binding:initial->included_faces)included.push_back(resolved(binding.reference));
            std::vector<std::pair<std::string,QString>> rips;
            for(const auto& id:initial->rip_sketches) {
                const auto sketch=std::ranges::find(source.sketches,id,&sketcher::Sketch::id);
                rips.emplace_back(id,sketch==source.sketches.end()?tr("Skica"):QString::fromStdString(sketch->name));
                if(sketch!=source.sketches.end())if(const auto* feature=source.find_container(sketch->owner_container_id))
                    if(feature->feature_kind==document::FeatureKind::Feature&&feature->feature.type==document::FeatureType::Sketch)
                        dialog->rip_editor.general_surface.boundaries.push_back({sketch->serialized(),std::nullopt,*feature,dialog->rip_editor.id});
            }
            dialog->initialize(initial->source_face.reference.valid()?std::optional{resolved(initial->source_face.reference)}:
                std::nullopt,initial->thickness,initial->thickness_override,included,rips);
        }
        // RIPs are ordinary Body-local Sketch definitions in calculation
        // order. Their editor's parent datum is the Body, never the later
        // conversion marker (which would create a forward reference).
        dialog->rip_editor.id=target->scope.id;
        dialog->rip_editor.feature_id=target->scope.id;
        dialog->rip_editor.container_origin=target->origin();
        dialog->rip_editor.placement={};
        properties_dialog_=dialog;properties_dialog_instance_path_=*path;track_tree_edit(dialog);
        if(rollback)part_rollback_=PartRollbackContext{document_id,*path,rollback->history_index,rollback->input_body};
        const auto candidate_face=[this,offered,offered_root,dialog,document_id,path=*path](const viewer::ViewerCandidate& candidate)->std::optional<kernel::FaceReference> {
            if(candidate.kind!=viewer::CandidateKind::Face||candidate.instance_path!=path)return {};
            const auto key=std::pair{candidate.owner_id,candidate.semantic_key};
            const auto found=offered->find(key);if(found==offered->end())return {};
            if(dialog->entry_kind()==SheetFromBodyDialog::EntryKind::SourceFace)
                return offered_root->contains(key)?std::optional{found->second}:std::nullopt;
            if(dialog->entry_kind()!=SheetFromBodyDialog::EntryKind::IncludedFace||!dialog->selected())return {};
            const auto* state=workspace_.open_part(document_id);
            if(!state)return {};
            const auto& document=state->session.document();
            return document.body_owner_for_object(found->second.owner_id)==
                document.body_owner_for_object(dialog->selected()->owner_id)?std::optional{found->second}:std::nullopt;
        };
        const auto candidate_rip=[this,offered_rips,dialog,document_id,path=*path](const viewer::ViewerCandidate& candidate)->std::optional<RipCandidate> {
            if((candidate.kind!=viewer::CandidateKind::SketchSegment&&candidate.kind!=viewer::CandidateKind::SketchCurve&&
                    candidate.kind!=viewer::CandidateKind::Container)||
                    candidate.instance_path!=path||!dialog->selected())return {};
            const auto found=offered_rips->find(candidate.owner_id);if(found==offered_rips->end())return {};
            const auto* state=workspace_.open_part(document_id);if(!state)return {};
            const auto& document=state->session.document();
            const auto* source_body=document.body_owner_for_object(dialog->selected()->owner_id);
            return source_body&&source_body->scope.id==std::get<2>(found->second)?std::optional{found->second}:std::nullopt;
        };
        dialog->changed=[this,dialog,candidate_face,candidate_rip,document_id,path=*path] {
            if(!dialog->isVisible())return;
            viewer_->set_original_face_selection(dialog->face_entry());
            viewer_->set_selection_contract(dialog->face_entry()?std::vector<viewer::CandidateKind>{viewer::CandidateKind::Face}:
                dialog->rip_entry()?std::vector<viewer::CandidateKind>{viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve,viewer::CandidateKind::Container}:
                std::vector<viewer::CandidateKind>{});
            viewer_->set_candidate_filter([dialog,candidate_face,candidate_rip](const auto& candidate){return dialog->active()&&
                (dialog->face_entry()?candidate_face(candidate).has_value():dialog->rip_entry()&&candidate_rip(candidate).has_value());},false);
            std::set<viewer::EdgeKey> highlights;for(const auto& face:dialog->inspected_faces())
                highlights.insert({face.owner_id,face.semantic_key,path});
            std::set<std::string> rip_owners;
            if(const auto* state=workspace_.open_part(document_id))for(const auto& id:dialog->inspected_rips()) {
                rip_owners.insert(id);
                const auto sketch=std::ranges::find(state->session.document().sketches,id,&sketcher::Sketch::id);
                if(sketch!=state->session.document().sketches.end())rip_owners.insert(sketch->owner_container_id);
            }
            viewer_->set_constraint_reference_highlights(std::move(rip_owners),std::move(highlights));
            auto draft=dialog->rip_editor;
            const auto inspected=dialog->inspected_rips();
            std::erase_if(draft.general_surface.boundaries,[&](const auto& value) {
                return !value.sketch_feature||std::ranges::find(inspected,value.sketch_feature->feature.sketch_id)==inspected.end();
            });
            auto preview=document::general_surface_definition_mesh(draft);
            if(const auto* part=workspace_.open_part(document_id))
                preview=part->session.document().place_body_mesh(std::move(preview),part->session.document().body_history.active_body_id());
            for(auto& edge:preview.edges) {
                edge.reference.instance_path=path;
                if(!path.empty())for(auto& point:edge.points)point=workspace_.occurrence_point_to_scene(
                    workspace_.displayed_document_id(),assembly::InstancePath::decode(path),point);
            }
            viewer_->set_transient_edges(std::move(preview.edges));
            tree_->setProperty("commandSelectionActive",dialog->active());
        };
        feature_reference_pick_=[this,dialog,candidate_face,candidate_rip,document_id](const auto& candidate) {
            if(!dialog->active())return;
            if(dialog->face_entry()) {
                const auto face=candidate_face(candidate);if(!face)return;double thickness=0;
                if(const auto* part=workspace_.open_part(document_id);part&&!part->session.calculated_boundaries().empty())
                    thickness=workspace::suggest_sheet_thickness(workspace_,document_id,part->session.calculated_boundaries().back().mesh,*face);
                dialog->set_face_reference(*face,thickness);
            } else if(dialog->rip_entry()) {
                const auto rip=candidate_rip(candidate);if(!rip)return;
                dialog->set_rip_reference(std::get<0>(*rip),std::get<1>(*rip));
            }
            viewer_->clear_selection();
        };
        feature_reference_end_=[dialog]{dialog->end_entry();};
        dialog->edit_rip=[this,dialog,document_id,geometry](int row) {
            try {
            if(!dialog->selected()){state_->setText(tr("Select a calculated planar source face."));return;}
            auto& drafts=dialog->rip_editor.general_surface.boundaries;
            const auto id=dialog->rip_id(row);
            auto found=std::ranges::find_if(drafts,[&](const auto& draft) {
                return draft.sketch_feature&&draft.sketch_feature->feature.sketch_id==id;
            });
            const bool created=found==drafts.end();
            if(found==drafts.end()) {
                auto draft=document::create_general_surface_sketch(dialog->rip_editor);
                auto& feature=*draft.sketch_feature;
                feature.name=tr("RIP Sketch %1").arg(drafts.size()+1).toStdString();
                auto sketch=sketcher::Sketch::from_serialized(draft.sketch_serialized);
                sketch.name=feature.name;sketch.plane_auto=true;
                // A RIP has its own authored support. The conversion source
                // face does not select the new Sketch's plane for the user.
                feature.placement.references.clear();
                draft.sketch_serialized=sketch.serialized();
                const auto* part=workspace_.open_part(document_id);if(!part)return;
                auto local=sketcher::Sketch::create_default();local.owner_container_id=part->session.document().body_history.active_body_id();
                document::resolve_general_surface_sketch(draft,
                    part->session.document().sketch_reference_geometry_for(local,geometry));
                const auto label=QString::fromStdString(feature.name);
                drafts.push_back(std::move(draft));found=std::prev(drafts.end());
                dialog->assign_rip(row,sketch.id,label);
            }
            const auto stage=static_cast<unsigned>(found-drafts.begin());
            const auto pick=feature_reference_pick_;const auto end=feature_reference_end_;
            if(const auto* part=workspace_.open_part(document_id)) {
                auto local=sketcher::Sketch::create_default();local.owner_container_id=part->session.document().body_history.active_body_id();
                set_primitive_reference_geometry(part->session.document().sketch_reference_geometry_for(local,geometry));
            }
            QPointer<SheetFromBodyDialog> guard(dialog);
            const auto draft_id=found->sketch_feature->feature.sketch_id;
            show_owned_sketch_properties(dialog,dialog->rip_editor,stage,
                [guard]{if(guard)guard->refresh_rip_drafts();},
                [this,guard,pick,end,created,draft_id,row]{if(guard){
                    auto& drafts=guard->rip_editor.general_surface.boundaries;
                    const auto draft=std::ranges::find_if(drafts,[&](const auto& value) {
                        return value.sketch_feature&&value.sketch_feature->feature.sketch_id==draft_id;
                    });
                    if(created&&draft!=drafts.end()) {
                        const auto sketch=sketcher::Sketch::from_serialized(draft->sketch_serialized);
                        if(sketch.points.empty()) {drafts.erase(draft);guard->assign_rip(row,{},{});}
                    }
                    feature_reference_pick_=pick;feature_reference_end_=end;guard->changed();
                }});
            if(created)start_primitive_reference_selection(0,true);
            }catch(const std::exception& error){dialog->show_submission_error(tr(error.what()));}
        };
        connect(dialog,&QDialog::finished,this,[this,dialog,retain_creation_scene] {
            dialog->changed={};feature_reference_pick_={};feature_reference_end_={};properties_dialog_=nullptr;properties_dialog_instance_path_.clear();
            // An owned RIP editor can leave its plane in the shared preview
            // carrier. Its lifetime ends with the conversion command.
            primitive_origin_preview_mesh_.reset();parameter_dimension_preview_.reset();
            primitive_parameter_owner_id_.clear();
            part_rollback_.reset();
            viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->set_original_face_selection(false);
            viewer_->set_constraint_reference_highlights({},{});viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
            viewer_->set_transient_edges({});
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain_creation_scene);
        });
        preserve_view_on_refresh_=true;refresh_scene({},true,retain_creation_scene);dialog->show();dialog->changed();
    }catch(const std::exception& error){state_->setText(tr(error.what()));}
}

void AssemblyWorkspaceWindow::export_sheet_dxf() {
    if(properties_dialog_)return;
    const auto* part=workspace_.open_part(workspace_.active_document_id());if(!part)return;
    try {
        if(part->path.empty())throw std::invalid_argument("Save the Part before exporting sheet DXF.");
        const auto folder=QDir::fromNativeSeparators(application_settings_.drawing_dxf_directory);
        if(folder.trimmed().isEmpty()||QDir::isAbsolutePath(folder)||folder.contains(':'))
            throw std::invalid_argument("The DXF folder must be relative to the Part file.");
        const auto directory=std::filesystem::absolute(part->path).parent_path()/std::filesystem::path(folder.toStdWString());
        const auto target=directory/std::filesystem::path(part->path.stem().wstring()+L".dxf");
        begin_status_operation(tr("Exportuji rozvin plechu do DXF…"));
        run_background_task([document=part->session.document(),cache=part->session.calculated_boundaries(),directory,target] {
            kernel::OcctKernel kernel;
            const auto prepared=workspace::prepare_sheet_dxf(document,cache,kernel);
            std::filesystem::create_directories(directory);
            workspace::write_export_file(target,true,[&](const auto& file){interchange::export_dxf(file,prepared.contour,prepared.export_options);});
        });
        finish_status_operation(tr("Export uložen: %1").arg(QString::fromStdWString(target.wstring())));
    }catch(const std::exception& error){finish_status_operation(tr(error.what()),false);}
}

void AssemblyWorkspaceWindow::show_sheet_transition_properties(const std::string& container_id,bool rectangular) {
    show_sweep_properties(document::FeatureKind::SheetTransition,container_id,rectangular);
}

void AssemblyWorkspaceWindow::show_sheet_tab_properties(const std::string& container_id) {
    if(properties_dialog_)return;
    auto* part=workspace_.open_part(workspace_.active_document_id());if(!part)return;
    std::function<bool()> retain_creation_scene;
    if(container_id.empty()&&active_sketch_id_.empty()&&construction_dimension_object_id_.empty()&&
            has_only_native_assembly_dimensions(*viewer_)&&!part_rollback_&&!assembly_cut_rollback_&&
            !construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;}))
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    try {
        const auto document_id=workspace_.active_document_id();
        const auto occurrence=resolve_active_occurrence(document_id);
        if(!occurrence)throw std::invalid_argument("Activate the exact Part occurrence first.");
        const auto* input=workspace::calculated_operation_input(part->session,container_id);
        if(!input)throw std::invalid_argument("Sheet state requires a calculated input body.");
        const auto* stored=part->session.document().find_container(container_id);
        auto feature=stored?*stored:document::PartDocument::create_sketch_container();
        feature.feature_kind=document::FeatureKind::SheetTab;
        if(!stored)feature.name=part->session.document().next_numbered_name(tr("Transition tab").toStdString(),feature.id);
        std::map<std::string,QString> available;
        std::map<std::string,kernel::SheetMaterialDefinition> cylinders;
        const auto& doc=part->session.document();
        for(const auto& region:workspace::sheet_state_regions(doc,container_id)) {
            const auto* source=doc.find_container(region.owner_id);
            if(!source||source->feature_kind!=document::FeatureKind::Revolution||!source->revolution.sheet_metal||
               region.unfolded||region.kind!=kernel::SheetMaterialDefinition::Kind::Cylinder||
               region.angle>=2*std::numbers::pi-1e-7)continue;
            available.emplace(region.owner_id,QString::fromStdString(source->name));
            cylinders.emplace(region.owner_id,region);
        }
        if(!stored&&available.empty())throw std::invalid_argument("Select an open cylindrical sheet.");
        const auto selection=std::make_shared<SheetTabSelection>(doc,input->mesh,cylinders);
        if(!stored)if(const auto picked=viewer_->confirmed_candidate();picked&&picked->instance_path==*occurrence)
            if(const auto* rim=selection->resolve(*picked)) {
                feature.sheet_tab.source_id=rim->source;
                feature.sheet_tab.second_end=rim->second;
                feature.sheet_tab.rim=rim->binding;
                feature.sheet_tab.offset=0.;
            }
        const auto rollback=stored?part_history_rollback_boundary(container_id):std::optional<document::HistoryRollbackBoundary>{};
        if(stored&&!rollback)throw std::invalid_argument("Regenerate the Part before editing this feature.");
        auto* dialog=new SheetTabDialog(feature,available,[this,document_id](auto pending){
            static_cast<void>(workspace::commit_sheet_tab(workspace_,kernel_,document_id,std::move(pending)));
        },this);
        properties_dialog_=dialog;properties_dialog_instance_path_=*occurrence;track_tree_edit(dialog);
        if(rollback)part_rollback_=PartRollbackContext{document_id,*occurrence,rollback->history_index,rollback->input_body};
        tree_->setProperty("commandSelectionActive",true);
        const auto update=[this,dialog,selection,path=*occurrence,cylinders=std::move(cylinders),document_id] {
            viewer_->set_original_container_selection(false);
            viewer_->set_result_face_selection(true);
            viewer_->set_selection_contract({viewer::CandidateKind::Edge});
            viewer_->set_candidate_filter([dialog,selection,path](const auto& candidate){return dialog->selecting()&&
                candidate.instance_path==path&&selection->resolve(candidate);},false);
            const auto& draft=dialog->definition();
            viewer_->set_feature_selected_edges(dialog->inspecting()?selection->wire(draft.sheet_tab,path):std::set<viewer::EdgeKey>{});
            std::vector<kernel::ViewerEdge> edges;
            auto* current=workspace_.open_part(document_id);
            const auto entry=cylinders.find(draft.sheet_tab.source_id);
            if(current&&entry!=cylinders.end())try {
                const auto& doc=current->session.document();
                const auto strip=document::sheet_tab_strip(doc,draft.sheet_tab,entry->second);
                auto stroke=[&](auto curve){
                    auto& edge=edges.emplace_back();
                    edge.reference.owner_id=draft.id;edge.reference.instance_path=path;
                    edge.reference.semantic_key="tab:preview:"+std::to_string(edges.size());
                    for(unsigned i=0;i<=24;++i) {
                        auto point=curve(double(i)/24.);
                        if(!path.empty())point=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),
                            assembly::InstancePath::decode(path),point);
                        edge.points.push_back(point);
                    }
                };
                for(int sign:{-1,1})for(int face:{-1,1}) {
                    stroke([&](double t){return strip.point(sign*.5*strip.width,t*strip.height,face*.5*strip.thickness);});
                    stroke([&](double t){return strip.point((t-.5)*strip.width,sign>0?strip.height:0.,face*.5*strip.thickness);});
                    stroke([&](double t){return strip.point(sign*.5*strip.width,face>0?strip.height:0.,(t-.5)*strip.thickness);});
                }
            }catch(const std::invalid_argument&){edges.clear();}
            viewer_->set_transient_edges(std::move(edges));
        };
        feature_reference_pick_=[this,dialog,selection,path=*occurrence](const auto& candidate) {
            if(!dialog->selecting()||candidate.instance_path!=path||
                !viewer::matches_selection_filter(candidate,viewer_->selection_filter()))return;
            const auto* rim=selection->resolve(candidate);
            if(!rim)return;
            dialog->select_rim(rim->source,rim->second,rim->binding);
            viewer_->clear_selection();
        };
        feature_reference_end_=[dialog]{dialog->end_entry();};
        dialog->selection_changed=update;
        connect(dialog,&QDialog::finished,this,[this,dialog,retain_creation_scene] {
            viewer_->set_transient_edges({});dialog->selection_changed={};feature_reference_pick_={};feature_reference_end_={};properties_dialog_=nullptr;
            part_rollback_.reset();properties_dialog_instance_path_.clear();
            viewer_->set_original_container_selection(false);viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
            viewer_->set_result_face_selection(false);viewer_->set_feature_selected_edges({});viewer_->clear_selection();
            tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain_creation_scene);
        });
        preserve_view_on_refresh_=true;refresh_scene({},true,retain_creation_scene);dialog->show();update();
    }catch(const std::exception& error){state_->setText(tr(error.what()));}
}


void AssemblyWorkspaceWindow::show_sheet_state_properties(bool unfold,const std::string& container_id) {
    if(properties_dialog_)return;
    auto* part=workspace_.open_part(workspace_.active_document_id());if(!part)return;
    std::function<bool()> retain_creation_scene;
    if(container_id.empty()&&active_sketch_id_.empty()&&construction_dimension_object_id_.empty()&&
            has_only_native_assembly_dimensions(*viewer_)&&!part_rollback_&&!assembly_cut_rollback_&&
            !construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;}))
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    try {
        const auto document_id=workspace_.active_document_id();
        const auto occurrence=resolve_active_occurrence(document_id);
        if(!occurrence)throw std::invalid_argument("Activate the exact Part occurrence first.");
        const auto* input=workspace::calculated_operation_input(part->session,container_id);
        if(!input)throw std::invalid_argument("Sheet state requires a calculated input body.");
        const auto* stored=part->session.document().find_container(container_id);
        auto feature=stored?*stored:document::PartDocument::create_sketch_container();
        feature.feature_kind=unfold?document::FeatureKind::Unbend:document::FeatureKind::BendBack;
        if(!stored)feature.name=part->session.document().next_numbered_name(
            (unfold?tr("Rozvinout"):tr("Ohnout zpět")).toStdString(),feature.id);
        std::map<std::string,QString> available;
        std::map<std::string,std::string> feature_owners;
        for(const auto& region:workspace::sheet_state_regions(part->session.document(),container_id)) {
            if(!region.feature_owner_id.empty())feature_owners.emplace(region.owner_id,region.feature_owner_id);
            if(kernel::sheet_material::eligible(region,unfold))
                if(const auto* source=part->session.document().find_container(region.feature_owner_id.empty()?region.owner_id:region.feature_owner_id))available.emplace(region.feature_owner_id.empty()?region.owner_id:region.feature_owner_id,QString::fromStdString(source->name));
        }
        const auto rollback=stored?part_history_rollback_boundary(container_id):std::optional<document::HistoryRollbackBoundary>{};
        if(stored&&!rollback)throw std::invalid_argument("Regenerate the Part before editing this feature.");
        auto* dialog=new SheetStateDialog(feature,available,[this,document_id](auto pending){
            static_cast<void>(workspace::commit_sheet_state(workspace_,kernel_,document_id,std::move(pending)));
        },this);
        properties_dialog_=dialog;properties_dialog_instance_path_=*occurrence;track_tree_edit(dialog);
        if(rollback)part_rollback_=PartRollbackContext{document_id,*occurrence,rollback->history_index,rollback->input_body};
        tree_->setProperty("commandSelectionActive",true);
        const auto selection=std::make_shared<SheetStateSelection>(input->mesh,feature_owners);
        const auto update=[this,dialog,selection,path=*occurrence] {
            viewer_->set_original_container_selection(false);
            viewer_->set_result_face_selection(true);
            viewer_->set_selection_contract({viewer::CandidateKind::Container,viewer::CandidateKind::Face,viewer::CandidateKind::Edge});
            viewer_->set_candidate_filter([dialog,selection,path](const auto& candidate){return dialog->selecting()&&
                candidate.instance_path==path&&dialog->available(selection->resolve(candidate));},false);
            viewer_->set_feature_selected_edges(selection->wire(dialog->highlighted(),path));
        };
        feature_reference_pick_=[this,dialog,selection,path=*occurrence](const auto& candidate) {
            if(!dialog->selecting()||candidate.instance_path!=path||
                !viewer::matches_selection_filter(candidate,viewer_->selection_filter()))return;
            auto region=selection->resolve(candidate);
            // Tree rows address source features directly; View candidates
            // have already passed the calculated-input candidate filter.
            if(region.empty()&&candidate.kind==viewer::CandidateKind::Container&&dialog->available(candidate.owner_id))region=candidate.owner_id;
            if(!dialog->available(region))return;
            dialog->toggle(region);viewer_->clear_selection();
        };
        feature_reference_end_=[dialog]{dialog->end_entry();};
        dialog->selection_changed=update;
        connect(dialog,&QDialog::finished,this,[this,dialog,retain_creation_scene] {
            dialog->selection_changed={};feature_reference_pick_={};feature_reference_end_={};properties_dialog_=nullptr;
            part_rollback_.reset();properties_dialog_instance_path_.clear();
            viewer_->set_original_container_selection(false);viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
            viewer_->set_result_face_selection(false);viewer_->set_feature_selected_edges({});viewer_->clear_selection();
            tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene({},true,retain_creation_scene);
        });
        preserve_view_on_refresh_=true;refresh_scene({},true,retain_creation_scene);dialog->show();update();
    }catch(const std::exception& error){state_->setText(tr(error.what()));}
}


void AssemblyWorkspaceWindow::show_solid_state_properties(bool restore,const std::string& container_id) {
    if(properties_dialog_)return;
    const auto document_id=workspace_.active_document_id();
    auto* part=workspace_.open_part(document_id);if(!part)return;
    try {
        const auto occurrence=resolve_active_occurrence(document_id);
        if(!occurrence)throw std::invalid_argument("Activate the exact Part occurrence first.");
        const auto* input=workspace::calculated_operation_input(part->session,container_id);
        if(!input)throw std::invalid_argument("Solid state requires a calculated input body.");
        const auto* stored=part->session.document().find_container(container_id);
        auto feature=stored?*stored:document::PartDocument::create_solid_state_container(restore);
        if(!stored)feature.name=part->session.document().next_numbered_name(
            (restore?tr("Restore shape"):tr("Straighten")).toStdString(),feature.id);
        const auto sources=workspace::solid_state_sources(part->session.document(),restore,container_id);
        std::map<std::string,QString> available;
        for(const auto& owner:sources)if(const auto* source=part->session.document().find_container(owner))
            available.emplace(owner,QString::fromStdString(source->name));
        const auto rollback=stored?part_history_rollback_boundary(container_id):std::optional<document::HistoryRollbackBoundary>{};
        if(stored&&!rollback)throw std::invalid_argument("Regenerate the Part before editing this feature.");
        SolidStateEdit initial{feature.name,restore,feature.solid_state.all,feature.solid_state.coefficient,feature.solid_state.owners};
        auto* dialog=new SolidStateDialog(initial,available,[this,document_id,feature](auto value)mutable {
            auto pending=feature;pending.name=std::move(value.name);
            pending.solid_state={value.all,value.coefficient,std::move(value.owners)};
            static_cast<void>(workspace::commit_solid_state(workspace_,kernel_,document_id,std::move(pending)));
        },this);
        dialog->bind_container(feature);
        properties_dialog_=dialog;properties_dialog_instance_path_=*occurrence;track_tree_edit(dialog);
        if(rollback)part_rollback_=PartRollbackContext{document_id,*occurrence,rollback->history_index,rollback->input_body};
        const auto selection=std::make_shared<SolidStateSelection>(input->mesh,std::set<std::string>(sources.begin(),sources.end()));
        const auto update=[this,dialog,selection,path=*occurrence] {
            viewer_->set_original_container_selection(false);
            viewer_->set_result_face_selection(true);
            viewer_->set_selection_contract({viewer::CandidateKind::Container,viewer::CandidateKind::Face,viewer::CandidateKind::Edge});
            viewer_->set_candidate_filter([dialog,selection,path](const auto& candidate){
                return dialog->selecting()&&candidate.instance_path==path&&dialog->available(selection->resolve(candidate));
            },false);
            viewer_->set_feature_selected_edges(selection->wire(dialog->highlighted(),path));
            tree_->setProperty("commandSelectionActive",dialog->selecting());
        };
        feature_reference_pick_=[this,dialog,selection,path=*occurrence](const auto& candidate) {
            if(!dialog->selecting()||candidate.instance_path!=path||
                !viewer::matches_selection_filter(candidate,viewer_->selection_filter()))return;
            const auto source=selection->resolve(candidate);if(!dialog->available(source))return;
            dialog->set_source(source);viewer_->clear_selection();
        };
        feature_reference_end_=[dialog]{dialog->end_entry();};
        dialog->selection_changed=update;
        connect(dialog,&QDialog::finished,this,[this,dialog] {
            dialog->selection_changed={};feature_reference_pick_={};feature_reference_end_={};properties_dialog_=nullptr;
            part_rollback_.reset();properties_dialog_instance_path_.clear();
            viewer_->set_original_container_selection(false);viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
            viewer_->set_result_face_selection(false);viewer_->set_feature_selected_edges({});viewer_->clear_selection();
            tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        });
        preserve_view_on_refresh_=true;refresh_scene();dialog->show();update();
    }catch(const std::exception& error){state_->setText(tr(error.what()));}
}

void AssemblyWorkspaceWindow::regenerate_active_document() {
    if(workspace_.open_drawing(workspace_.displayed_document_id())!=nullptr) {
        if(auto* action=drawing_workspace_->findChild<QAction*>("regenerateDrawingViewAction");action&&action->isEnabled())action->trigger();
    } else if(workspace_.open_part(workspace_.active_document_id())!=nullptr) {
        regenerate_active_part();
    } else if(workspace_.open_assembly(workspace_.displayed_document_id())!=nullptr) {
        regenerate_assembly();
    }
}

void AssemblyWorkspaceWindow::refresh_drawing_tree() {
    if (!drawing_workspace_ || !workspace_.open_drawing(workspace_.displayed_document_id())) return;
    const auto& document=drawing_workspace_->document_for_test();
    const auto* state=workspace_.open_drawing(document.document_id); if (!state) return;
    const QSignalBlocker blocker(tree_);
    tree_->clear(); tree_->setHeaderLabels({QString{}});
    auto* root=new QTreeWidgetItem(tree_,{QString::fromStdString(state->path.empty()?document.name:zima::document::path_to_utf8(state->path.filename()))});
    root->setToolTip(0,state->path.empty()?root->text(0):QString::fromStdString(zima::document::path_to_utf8(state->path)));
    root->setIcon(0,resource_tree_icon("drawing"));
    root->setData(0,Qt::UserRole,QString::fromStdString(document.document_id));
    root->setData(0,Qt::UserRole+3,"drawing-document");
    const auto entity=[](QTreeWidgetItem* parent,const QString& label,const std::string& id,const char* icon) {
        auto* child=new QTreeWidgetItem(parent,{label});
        child->setData(0,Qt::UserRole,QString::fromStdString(id));
        child->setData(0,Qt::UserRole+3,"drawing-entity");
        child->setIcon(0,resource_tree_icon(icon));
    };
    for(const auto& sheet:document.sheets) {
        auto* sheet_item=new QTreeWidgetItem(root,{QString::fromStdString(sheet.name)});
        sheet_item->setIcon(0,resource_tree_icon("drawing-sheet"));
        sheet_item->setData(0,Qt::UserRole,QString::fromStdString(sheet.id));
        sheet_item->setData(0,Qt::UserRole+3,"drawing-sheet");
        for(const auto& symbol:sheet.symbol_annotations)entity(sheet_item,QString::fromStdString(symbols::Definition::from_serialized(symbol.symbol.definition).name),"drawing-symbol:"+symbol.symbol.id,"symbol");
        for(const auto& view:sheet.views) {
            auto* item=new QTreeWidgetItem(sheet_item,{QString::fromStdString(view.name)});
            item->setIcon(0,resource_tree_icon("drawing-view"));
            item->setData(0,Qt::UserRole,QString::fromStdString(view.id));
            item->setData(0,Qt::UserRole+3,"drawing-view");
            if(view.show_caption)entity(item,QString::fromStdString(view.name),"drawing-caption:"+view.id,"text");
            if(view.show_section_label&&view.section_snapshot&&!view.section_id.empty())
                entity(item,QString::fromStdString(view.section_snapshot->name),"drawing-section-label:"+view.id,"text");
            for(const auto& marker:view.section_markers)
                entity(item,QString::fromStdString(marker.name),"drawing-section-end:"+view.id+":"+marker.id,"section");
            for(const auto kind:{drawing::ModelAnnotationKind::Dimension,drawing::ModelAnnotationKind::Axis,drawing::ModelAnnotationKind::Construction,drawing::ModelAnnotationKind::Symbol}) {
                QTreeWidgetItem* group=nullptr;
                for(const auto& annotation:view.model_annotations) {
                    if(annotation.kind!=kind||!annotation.visible)continue;
                    if(!group){group=new QTreeWidgetItem(item,{kind==drawing::ModelAnnotationKind::Dimension?tr("Kóty"):kind==drawing::ModelAnnotationKind::Axis?tr("Osy"):kind==drawing::ModelAnnotationKind::Symbol?tr("Symboly"):tr("Konstrukční geometrie")});group->setIcon(0,resource_tree_icon(kind==drawing::ModelAnnotationKind::Dimension?"drawing-dimension":kind==drawing::ModelAnnotationKind::Axis?"axis":kind==drawing::ModelAnnotationKind::Symbol?"symbol":"sketch"));}
                    const auto key=model_annotation_key(annotation.source);
                    auto label=QString::fromStdString(annotation.text);
                    if(annotation.model_symbol)label=QString::fromStdString(symbols::Definition::from_serialized(annotation.model_symbol->symbol.definition).name);
                    if(label.isEmpty())label=QString::fromStdString(annotation.source.semantic_id);
                    if(drawing::break_annotation_hidden(view,annotation))label+=tr(" — skryto přerušením");
                    auto* child=new QTreeWidgetItem(group,{label});
                    child->setData(0,Qt::UserRole,QString::fromStdString(view.id+":"+key));
                    child->setData(0,Qt::UserRole+3,"drawing-annotation");
                    child->setData(0,Qt::UserRole+4,QString::fromStdString(view.id));
                    child->setData(0,Qt::UserRole+5,QString::fromStdString(key));
                    child->setToolTip(0,QString::fromStdString(annotation.source.owner_id+" / "+annotation.source.semantic_id));
                    child->setIcon(0,resource_tree_icon(kind==drawing::ModelAnnotationKind::Dimension?"drawing-dimension":kind==drawing::ModelAnnotationKind::Axis?"axis":kind==drawing::ModelAnnotationKind::Symbol?"symbol":"sketch"));
                }
                if(kind==drawing::ModelAnnotationKind::Dimension)for(const auto& dimension:sheet.dimensions) {
                    if(dimension.view_id!=view.id)continue;
                    if(!group){group=new QTreeWidgetItem(item,{tr("Kóty")});group->setIcon(0,resource_tree_icon("drawing-dimension"));}
                    auto label=QString::fromStdString(document.dimension_identifiers.identifier(document.document_id,"dimension:"+dimension.id));
                    if(label.isEmpty())label=tr("Měřená kóta");
                    const auto evaluation=drawing::evaluate_drawing_dimension(view,dimension);
                    if(evaluation.state==drawing::MeasurementState::Hidden&&!view.breaks.empty())label+=tr(" — skryto přerušením");
                    auto* child=new QTreeWidgetItem(group,{label});
                    child->setData(0,Qt::UserRole,QString::fromStdString("drawing-dimension:"+dimension.id));
                    child->setData(0,Qt::UserRole+3,"drawing-dimension");
                    child->setData(0,Qt::UserRole+4,QString::fromStdString(view.id));
                    child->setData(0,Qt::UserRole+5,QString::fromStdString(dimension.id));
                    child->setIcon(0,resource_tree_icon("drawing-dimension"));
                    if(dimension.kind==drawing::DrawingDimensionKind::Chain&&dimension.chain_group.empty()&&!dimension.chain_datum_only)for(std::size_t i=0;i<dimension.segments.size();++i) {
                        const auto& segment=dimension.segments[i];
                        auto text=QString::number(i+1);
                        if(segment.last_presentation)text+=" — "+QString::fromStdString(drawing::drawing_dimension_text(dimension,*segment.last_presentation,false));
                        auto* branch=new QTreeWidgetItem(child,{text});
                        branch->setData(0,Qt::UserRole,QString::fromStdString("drawing-dimension:"+dimension.id+":branch:"+segment.id));
                        branch->setData(0,Qt::UserRole+3,"drawing-dimension");
                        branch->setData(0,Qt::UserRole+4,QString::fromStdString(view.id));
                        branch->setData(0,Qt::UserRole+5,QString::fromStdString(dimension.id));
                        branch->setIcon(0,resource_tree_icon("drawing-dimension"));
                    }
                }
            }
            item->setExpanded(true);
        }
        for(const auto& text:sheet.texts)
            entity(sheet_item,QString::fromStdString(text.presentation.text),"text:"+text.id,"text");
        for(const auto& balloon:sheet.balloons)if(balloon.visible)
            entity(sheet_item,tr("Pozice")+" "+QString::number(balloon.item_number),"drawing-balloon:"+balloon.id,"drawing-balloon");
        sheet_item->setExpanded(true);
    }
    root->setExpanded(true); tree_->setRootIndex(QModelIndex{});
}

void AssemblyWorkspaceWindow::edit_document_parameters() {
    edit_parameters_for_document(workspace_.active_document_id());
}

void AssemblyWorkspaceWindow::edit_parameters_for_document(std::string active_id) {
    if (properties_dialog_ != nullptr) {
        properties_dialog_->raise();
        return;
    }
    if (const auto* drawing = workspace_.open_drawing(active_id)) {
        const auto source_id = drawing->document().source_document_id;
        auto source_path = drawing->document().source_path;
        if (source_path.is_relative() && !drawing->path.empty())
            source_path = drawing->path.parent_path() / source_path;
        active_id = source_id;
        try {
            if (!workspace_.find(active_id) && !source_path.empty()) {
                if (const auto open = workspace_.document_id_for_path(source_path)) active_id = *open;
                else if (source_path.extension() == ".prtz") {
                    std::vector<zima::kernel::BodyResult> cache;
                    auto source = zima::document::PartDocument::load(source_path, &cache);
                    if (!source_id.empty() && source.document_id != source_id)
                        throw std::runtime_error("Zdroj výkresu patří jinému dokumentu.");
                    active_id = source.document_id;
                    workspace_.add_part(std::move(source), std::move(cache), source_path);
                } else if (source_path.extension() == ".asmz") {
                    auto source = zima::assembly::AssemblyDocument::load(source_path);
                    if (!source_id.empty() && source.document_id != source_id)
                        throw std::runtime_error("Zdroj výkresu patří jinému dokumentu.");
                    active_id = source.document_id;
                    workspace_.add_assembly(std::move(source), source_path);
                }
                refresh_tabs();
            }
            if (!workspace_.find(active_id))
                throw std::runtime_error("Nejprve zvolte zdrojový díl nebo sestavu ve vlastnostech pohledu.");
        } catch (const std::exception& error) {
            QMessageBox::warning(this, tr("Parametry zdroje výkresu"), error.what());
            return;
        }
    }
    if(!workspace_.open_part(active_id) && !workspace_.open_assembly(active_id))return;
    auto data=zima::workspace::user_parameters(workspace_,active_id);
    auto* dialog = new UserParametersDialog(std::move(data),
        application_settings_.language, [this, active_id](UserParameterData values) {
            static_cast<void>(zima::workspace::set_user_parameters(workspace_,active_id,std::move(values)));
            refresh_tabs();
        }, application_settings_, this,workspace_.open_part(active_id)!=nullptr);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    properties_dialog_ = dialog;
    connect(dialog, &QObject::destroyed, this, [this, dialog] {
        if (properties_dialog_ == dialog) properties_dialog_ = nullptr;
    });
    dialog->show();
}

void AssemblyWorkspaceWindow::edit_material() {
    if (properties_dialog_ != nullptr) { properties_dialog_->raise(); return; }
    const auto id = workspace_.active_document_id();
    if(!workspace_.open_part(id))return;
    auto material=zima::workspace::material_data(workspace_,id);DocumentToolData data;
    data.physical_parameters=std::move(material.properties);data.physical_parameter_units=std::move(material.units);data.descriptions=std::move(material.descriptions);
    auto accepted = [this, id](DocumentToolData values) {
        static_cast<void>(zima::workspace::set_material_data(workspace_,id,{std::move(values.physical_parameters),std::move(values.physical_parameter_units),std::move(values.descriptions)}));
        refresh_tabs();
    };
    auto* dialog = new MaterialDialog(std::move(data), std::move(accepted), application_settings_, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    properties_dialog_ = dialog;
    connect(dialog, &QObject::destroyed, this, [this, dialog] { if (properties_dialog_ == dialog) properties_dialog_ = nullptr; });
    dialog->show();
}

void AssemblyWorkspaceWindow::edit_relations() {
    if (properties_dialog_ != nullptr) { properties_dialog_->raise(); return; }
    const auto id = workspace_.active_document_id();
    if(!workspace_.open_part(id) && !workspace_.open_assembly(id))return;
    auto data=zima::workspace::model_relations(workspace_,id);
    auto* dialog = new RelationsDialog(std::move(data.parameters), std::move(data.relations),
        [this, id](auto next_relations) {
            static_cast<void>(zima::workspace::set_model_relations(workspace_,id,std::move(next_relations)));
            refresh_tabs();
            preserve_view_on_refresh_=true;refresh_scene();
        }, application_settings_, this);
    dialog->guidance_changed=[this](const QString& message){state_->setText(message);};
    const auto catalog=[&](const auto& doc){
        dialog->set_relation_inputs(workspace::relation_inputs(doc,{}));
        const auto definitions=workspace::relation_dimensions(doc);auto dimensions=doc.dimension_parameters();
        std::erase_if(dimensions,[&](const auto& d){return !definitions.contains(doc.dimension_identifiers.identifier(d.owner_id,d.semantic_key));});
        std::map<std::string,std::string> values;
        for(const auto& [name,d]:definitions)values[name]=document::relation_value_text(d.input.value,viewer_->dimension_decimal_places());
        dialog->set_dimension_catalog(std::move(dimensions),doc.dimension_identifiers,values);
    };
    if(const auto* part=workspace_.open_part(id))catalog(part->session.document());
    else if(const auto* assembly=workspace_.open_assembly(id))catalog(assembly->session.document());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setProperty("relationsDocument",QString::fromStdString(id));
    // Build the insert menu only on demand. An open source wins over the
    // hydrated snapshot. Inspecting Relations never opens a dependency.
    auto* components=dialog->findChild<QPushButton*>("relationComponents");
    components->show();
    auto* menu=components->menu();
    connect(menu,&QMenu::aboutToShow,dialog,[this,id,menu,dialog] {
        menu->clear();
        auto* editor=dialog->findChild<QPlainTextEdit*>("relationsEditor");
        const auto append=[=](QMenu* parent,QString label,std::string statement) {
            auto* action=parent->addAction(label);
            action->setToolTip(QString::fromStdString(statement));
            connect(action,&QAction::triggered,dialog,[=] {
                dialog->end_entry();
                auto cursor=editor->textCursor();cursor.movePosition(QTextCursor::End);
                cursor.insertText((cursor.atBlockStart()?QString{}:QStringLiteral("\n"))+
                    QString::fromStdString(statement)+QStringLiteral("\n"));
                editor->setTextCursor(cursor);editor->setFocus();
            });
        };
        const auto* part=workspace_.open_part(id);
        const auto* owner=workspace_.open_assembly(id);
        if(!part&&!owner)return;
        const auto inputs=part?workspace::relation_inputs(part->session.document(),{}):
            workspace::relation_inputs(owner->session.document(),{});
        std::set<std::string> names;
        static const QRegularExpression identifier(QStringLiteral("^(?!d[0-9]+$)[A-Za-z_][A-Za-z0-9_]*$"));
        for(const auto& [key,field]:inputs)if(field.writable&&!field.calculated&&
                std::holds_alternative<double>(field.value.data)&&identifier.match(QString::fromStdString(key)).hasMatch()) {
            names.insert(key);
            auto* row=menu->addMenu(QString::fromStdString(key));
            append(row,tr("Expose angle"),"input("+key+", angle)");
            append(row,tr("Expose length"),"input("+key+", length)");
        }
        if(owner) {
            try {
                for(const auto& [key,value]:document::RelationProgram(editor->toPlainText().toStdString()).target_expressions())
                    if(key!="color"&&identifier.match(QString::fromStdString(key)).hasMatch())names.insert(key);
            } catch(const document::RelationError&) {} // Keep editing an incomplete line.
            if(!menu->isEmpty())menu->addSeparator();
            for(const auto& c:owner->session.document().components) {
                if(c.suppressed||c.derived_copy||c.source_missing||c.source_kind==assembly::ComponentSourceKind::Pattern)continue;
                const auto& child=c.source_document_id;
                const auto path=(owner->path.parent_path()/c.source_path).lexically_normal();
                const std::string* source=nullptr;
                if(const auto* p=workspace_.open_part(child))source=&p->session.document().relations;
                else if(const auto* a=workspace_.open_assembly(child))source=&a->session.document().relations;
                else if(const auto* p=workspace_.cached_part_source_document(path,child))source=&p->relations;
                else if(const auto* a=workspace_.cached_assembly_source_document(path,child))source=&a->relations;
                if(!source||source->empty())continue;
                try {
                    const document::RelationProgram program(*source);
                    for(const auto& link:program.component_relations())if(link.occurrence.empty()&&!names.empty()) {
                        auto* row=menu->addMenu(QString::fromStdString(c.name+" / "+link.input+"  ["+c.occurrence_id.substr(c.occurrence_id.size()>8?c.occurrence_id.size()-8:0)+"]"));
                        for(const auto& name:names)append(row,QString::fromStdString(name),
                            "drive("+document::quote_relation_text(c.occurrence_id)+", "+link.input+
                            (link.units[1]?", angle, ":", length, ")+name+")");
                    }
                } catch(const document::RelationError&) {} // The source must be repaired in its own editor.
            }
        }
        if(menu->isEmpty())menu->addAction(tr("Create a numeric parameter first."))->setEnabled(false);
    });
    dialog->setProperty("relationsOccurrence",QString::fromStdString(workspace_.active_occurrence_path()));
    const auto parent=assembly::InstancePath::decode(workspace_.active_occurrence_path());
    const auto geometry=[this]() -> const kernel::ViewerReferenceGeometry* {
        if(workspace_.open_assembly(workspace_.displayed_document_id()))
            return prepared_displayed_assembly_references(workspace_,*viewer_);
        return &viewer_->mesh().original_references;
    };
    dialog->port_panel()->lookup=[parent,geometry](const document::PortReference& ref)->std::optional<workspace::PortSupport> {
        const auto* packet=geometry();if(!packet)return {};
        document::RoutingPort local;local.references[0]=ref;
        return workspace::port_support(workspace::occurrence_port(local,parent).references[0],*packet);
    };
    dialog->port_panel()->label=[parent,geometry](const document::PortReference& local) {
        if(const auto* packet=geometry()) {
            auto ref=local;ref.instance_path=parent.encoded()+local.instance_path;
            if(auto text=reference_display_label(ref,*packet))return *text;
        }
        return QString::fromStdString(local.semantic_key);
    };
    dialog->port_panel()->valid=[parent,geometry](const document::RoutingPort& port) {
        const auto* packet=geometry();
        return packet&&workspace::resolve_routing_port(workspace::occurrence_port(port,parent),*packet).has_value();
    };
    dialog->entry_changed=[this]{update_relation_selection();};
    const auto previous_dimensions=construction_dimension_object_id_;
    properties_dialog_ = dialog;
    connect(dialog, &QObject::destroyed, this, [this, dialog,previous_dimensions] {
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
        construction_dimension_object_id_=previous_dimensions;viewer_->set_candidate_filter({});viewer_->set_candidate_priority({});
        viewer_->set_inspected_faces({});viewer_->set_constraint_reference_highlights({},{});
        viewer_->set_original_container_selection(false);viewer_->clear_selection();preserve_view_on_refresh_=true;refresh_scene();
        state_->setText(tr("Připraveno."));
    });
    dialog->show();update_relation_selection();
}

namespace {
std::optional<document::PortReference> port_candidate(const viewer::ViewerCandidate& candidate,
        const assembly::InstancePath& parent,bool assembly_owner) {
    if(candidate.kind!=viewer::CandidateKind::Axis&&candidate.kind!=viewer::CandidateKind::Face)return {};
    auto path=assembly::InstancePath::decode(candidate.instance_path);
    if(path.occurrence_ids.size()<parent.occurrence_ids.size()||
       !std::equal(parent.occurrence_ids.begin(),parent.occurrence_ids.end(),path.occurrence_ids.begin()))return {};
    path.occurrence_ids.erase(path.occurrence_ids.begin(),path.occurrence_ids.begin()+parent.occurrence_ids.size());
    if(!assembly_owner&&!path.occurrence_ids.empty())return {};
    return document::PortReference{candidate.kind==viewer::CandidateKind::Axis?"axis":"face",
        candidate.owner_id,candidate.semantic_key,path.encoded()};
}
}
void AssemblyWorkspaceWindow::update_relation_selection() {
    auto* dialog=dynamic_cast<RelationsDialog*>(properties_dialog_);if(!dialog)return;
    const auto prefix=dialog->property("relationsOccurrence").toString().toStdString();
    const auto* panel=dialog->port_panel();
    viewer_->set_inspected_faces({});viewer_->set_constraint_reference_highlights({},{});
    if(!panel->isHidden()) {
        const auto parent=assembly::InstancePath::decode(prefix);
        const bool assembly_owner=workspace_.open_assembly(workspace_.active_document_id())!=nullptr;
        viewer_->set_original_container_selection(false);
        viewer_->set_selection_contract({viewer::CandidateKind::Face,viewer::CandidateKind::Axis});
        viewer_->set_candidate_filter([panel,parent,assembly_owner](const auto& candidate) {
            if(panel->active_row()<0)return false;
            const auto ref=port_candidate(candidate,parent,assembly_owner);
            const auto support=ref?panel->lookup(*ref):std::nullopt;
            return support&&workspace::port_support_allowed(panel->active_row(),*support);
        },false);
        viewer_->set_candidate_priority({});viewer_->clear_selection();
        std::vector<viewer::ViewerCandidate> faces;
        std::set<viewer::EdgeKey> axes;
        for(const auto& selected:panel->inspected()) {
            document::RoutingPort port;port.references[0]=selected;
            const auto ref=workspace::occurrence_port(port,parent).references[0];
            if(ref.kind=="axis")axes.insert({ref.owner_id,ref.semantic_key,ref.instance_path});
            else faces.push_back({viewer::CandidateKind::Face,0,0,ref.owner_id,ref.semantic_key,
                ref.instance_path,viewer::CandidateGeometry::OriginalReference});
        }
        viewer_->set_inspected_faces(std::move(faces));viewer_->set_constraint_reference_highlights({},std::move(axes));
        return;
    }
    std::set<std::pair<std::string,std::string>> dimensions;
    std::set<std::string> patterns;
    const auto collect=[&](const auto& doc){for(const auto& [name,d]:workspace::relation_dimensions(doc))dimensions.emplace(d.binding.owner_id,d.binding.semantic_key);};
    if(const auto* part=workspace_.open_part(workspace_.active_document_id()))collect(part->session.document());
    else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
        collect(assembly->session.document());
        for(const auto& c:assembly->session.document().components)if(c.derived_copy&&c.derived_copy->pattern)patterns.insert(c.occurrence_id);
    }
    viewer_->set_original_container_selection(workspace_.open_part(dialog->property("relationsDocument").toString().toStdString())!=nullptr);
    viewer_->set_selection_contract({viewer::CandidateKind::Dimension,viewer::CandidateKind::Container,viewer::CandidateKind::Occurrence});
    viewer_->set_candidate_filter([dialog,prefix,dimensions,patterns](const auto& candidate){
        if(!dialog->entering_dimension())return false;
        if(candidate.kind==viewer::CandidateKind::Occurrence) {
            const auto parent=assembly::InstancePath::decode(prefix),path=assembly::InstancePath::decode(candidate.instance_path);
            return path.occurrence_ids.size()>parent.occurrence_ids.size()&&std::equal(parent.occurrence_ids.begin(),parent.occurrence_ids.end(),path.occurrence_ids.begin())&&
                (path.occurrence_ids.size()==parent.occurrence_ids.size()+1||patterns.contains(path.occurrence_ids[parent.occurrence_ids.size()]));
        }
        return candidate.instance_path==prefix&&(candidate.kind==viewer::CandidateKind::Container||
            (candidate.kind==viewer::CandidateKind::Dimension&&dimensions.contains({candidate.owner_id,candidate.semantic_key})));
    },false);
    viewer_->set_candidate_priority([](const auto& candidate){return candidate.kind==viewer::CandidateKind::Dimension?0:1;});
    viewer_->set_dimension_layout_editable(false);viewer_->clear_selection();
}
bool AssemblyWorkspaceWindow::accept_relation_dimension(const viewer::ViewerCandidate& candidate) {
    auto* dialog=dynamic_cast<RelationsDialog*>(properties_dialog_);if(!dialog)return false;
    if(dialog->port_panel()->active_row()>=0) {
        const auto parent=assembly::InstancePath::decode(dialog->property("relationsOccurrence").toString().toStdString());
        if(const auto ref=port_candidate(candidate,parent,workspace_.open_assembly(workspace_.active_document_id())!=nullptr))
            dialog->port_panel()->pick(*ref);
        return true;
    }
    if(!dialog->entering_dimension())return true;
    if(const auto filter=viewer_->candidate_filter();filter&&!filter(candidate))return true;
    if(candidate.kind!=viewer::CandidateKind::Dimension) {
        if(candidate.kind==viewer::CandidateKind::Occurrence&&show_pattern_occurrence_dimensions(candidate.instance_path)){update_relation_selection();return true;}
        auto owner=candidate.owner_id;
        if(candidate.kind==viewer::CandidateKind::Occurrence)owner=assembly::InstancePath::decode(candidate.instance_path).occurrence_ids.back();
        viewer_->set_reference_visibility(viewer::ReferenceVisibility::Dimensions,true);
        show_parameter_dimensions(owner);update_relation_selection();return true;
    }
    const auto identifier=dimension_identifier(candidate.owner_id,candidate.semantic_key);
    const auto insert=[&](const auto& doc) {
        const auto definitions=workspace::relation_dimensions(doc);
        if(const auto value=definitions.find(identifier.toStdString());value!=definitions.end())
            dialog->insert_dimension(identifier,QString::fromStdString(document::relation_value_text(value->second.input.value,viewer_->dimension_decimal_places())));
    };
    if(const auto* part=workspace_.open_part(workspace_.active_document_id()))insert(part->session.document());
    else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id()))insert(assembly->session.document());
    return true;
}

static auto family_dialog_references(const workspace::Workspace& live,const std::string& id) {
    auto refs=workspace::family_references(live,id);
    const auto label_groups=[&](const auto& doc){
        for(auto& ref:refs)if(ref.binding.kind=="group"){
            const auto it=std::ranges::find(doc.feature_groups,ref.binding.owner_id,&document::FeatureGroup::id);
            if(it!=doc.feature_groups.end())ref.owner_name=ref.name=QObject::tr("Skupina %1").arg(it->number,2,10,QChar('0')).toStdString();
        }
    };
    if(const auto* part=live.open_part(id))label_groups(part->session.document());
    if(const auto* state=live.open_assembly(id)){
        label_groups(state->session.document());
        const auto& welds=state->session.document().welds;
        for(auto& ref:refs)if(ref.binding.kind=="feature"){
            const auto it=std::ranges::find(welds,ref.binding.owner_id,&assembly::Weld::id);
            if(it!=welds.end())ref.owner_name=ref.name=QObject::tr("Weld %1").arg(int(it-welds.begin())+1).toStdString();
        }
        const auto& frames=state->session.document().frames;
        for(auto& ref:refs)if(ref.binding.kind=="frame"){
            const auto it=std::ranges::find(frames,ref.binding.owner_id,&assembly::FrameDefinition::id);
            if(it!=frames.end())ref.owner_name=ref.name=QObject::tr("Frame structure %1").arg(int(it-frames.begin())+1).toStdString();
        }
    }
    return refs;
}

void AssemblyWorkspaceWindow::edit_family_table() {
    edit_family_table_for_document(workspace_.active_document_id());
}

void AssemblyWorkspaceWindow::create_unbend_family_variant(const std::string& unbend) {
    if(properties_dialog_){properties_dialog_->raise();return;}
    const auto id=workspace_.active_document_id();
    const auto* part=workspace_.open_part(id);if(!part)return;
    const auto& doc=part->session.document();
    const auto base=!doc.family.parent_id.empty()||part->path.empty()
        ? QString::fromStdString(doc.name) : QString::fromUtf8(part->path.stem().u8string().c_str());
    try {
        auto draft=workspace::prepare_unbend_family_table(workspace_,id,unbend,
            (base+application_settings_.sheet_flat_variant_suffix).toStdString());
        edit_family_table_for_document(id,std::move(draft));
    } catch(const std::exception& error){state_->setText(tr(error.what()));}
}

void AssemblyWorkspaceWindow::edit_family_table_for_document(std::string document_id,
        std::optional<document::FamilyTable> draft) {
    if(is_part_family_member(workspace_,document_id))return;
    if (properties_dialog_ != nullptr) { properties_dialog_->raise(); return; }
    if(workspace::is_symbol_document(workspace_,document_id)) {
        auto* dialog=new SymbolFamilyDialog(workspace::edited_symbol_definition(workspace_,document_id),
            [this,document_id](auto definition){workspace::store_symbol_definition(workspace_,document_id,definition);},this);
        properties_dialog_=dialog;
        connect(dialog,&QDialog::finished,this,[this,dialog]{
            if(properties_dialog_==dialog)properties_dialog_=nullptr;
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        });
        dialog->show();return;
    }
    const auto active_owner=workspace::family_owner(workspace_,workspace_.active_document_id());
    const auto id = workspace::family_owner(workspace_,document_id); DocumentToolData data; QString name;
    if (const auto* part = workspace_.open_part(id)) { const auto& d = part->session.document(); name = QString::fromStdString(d.name); data.family_table = d.family_table; }
    else if (const auto* assembly = workspace_.open_assembly(id)) { const auto& d = assembly->session.document(); name = QString::fromStdString(d.name); data.family_table = d.family_table; }
    else return;
    if(draft)data.family_table=document::serialize_family_table(*draft);
    auto* dialog = new FamilyTableDialog(name, std::move(data), [this, id](DocumentToolData values) {
        static_cast<void>(zima::workspace::set_family_table(workspace_,id,zima::document::parse_family_table(values.family_table)));
        refresh_tabs();
    }, application_settings_, this, workspace_.part_read_only(id));
    dialog->setProperty("familyDocumentId",QString::fromStdString(id));
    dialog->setProperty("familyInstancePath",QString::fromStdString(
        id==active_owner ? workspace_.active_occurrence_path() : std::string{}));
    dialog->set_references(family_dialog_references(workspace_,id));
    const auto* part_doc=workspace_.open_part(id);
    const auto* assembly_doc=workspace_.open_assembly(id);
    if((part_doc&&!part_doc->session.document().feature_groups.empty())||
       (assembly_doc&&(!assembly_doc->session.document().feature_groups.empty()||!assembly_doc->session.document().welds.empty())))
        if(auto* hint=dialog->findChild<QLabel*>("familyEntryHint")){
            hint->setWordWrap(true);
            hint->setText(tr("Select an item in the tree. No suppresses the entire group. Yes keeps individual settings."));
        }
    dialog->setAttribute(Qt::WA_DeleteOnClose);properties_dialog_=dialog;
    const auto previous_dimensions=construction_dimension_object_id_;
    const auto previous_visibility=viewer_->reference_visible(viewer::ReferenceVisibility::Dimensions);
    dialog->entry_changed=[this]{update_family_selection();};
    dialog->open_instance=[this,id](const std::string& name){
        // Finish the properties transaction before switching the displayed tab.
        QTimer::singleShot(0,this,[this,id,name]{try {
            static_cast<void>(workspace::open_family_instance(workspace_,kernel_,id,name));
            refresh_tabs();refresh_scene();viewer_->fit_all();
        }catch(const std::exception& e){QMessageBox::warning(this,tr("Family Table"),tr(e.what()));}});
    };
    tree_->setProperty("commandSelectionActive",true);
    connect(dialog,&QDialog::finished,this,[this,dialog,previous_dimensions,previous_visibility]{
        dialog->entry_changed={};properties_dialog_=nullptr;
        if(dialog->property("flexibilityDimensionsShown").toBool()) {
            viewer_->set_transient_dimensions({});viewer_->set_transient_point_transform({});
        }
        construction_dimension_object_id_=previous_dimensions;
        viewer_->set_reference_visibility(viewer::ReferenceVisibility::Dimensions,previous_visibility);
        viewer_->set_original_container_selection(false);viewer_->set_candidate_priority({});viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
        viewer_->set_constraint_reference_highlights({},{});viewer_->clear_selection();
        tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    dialog->show();update_family_selection();
    if(draft&&!draft->instances.empty())dialog->select_instance(draft->instances.back().name);
}

namespace {
void clear_position_pick(QWidget* view){
    if(auto* button=view->findChild<QToolButton*>("familyPositionPick",Qt::FindDirectChildrenOnly)){
        button->hide();
        button->setObjectName({});
        button->deleteLater();
    }
}
}
void AssemblyWorkspaceWindow::update_family_selection() {
    clear_position_pick(viewer_);
    auto* dialog=dynamic_cast<FamilyTableDialog*>(properties_dialog_);if(!dialog)return;
    const auto document_id=dialog->property("familyDocumentId").toString().toStdString();
    const auto prefix=dialog->property("familyInstancePath").toString().toStdString();
    const auto references=workspace::family_references(workspace_,document_id);
    const bool part=workspace_.open_part(document_id);
    viewer_->set_original_container_selection(part);
    viewer_->set_selection_contract({viewer::CandidateKind::Dimension,viewer::CandidateKind::Container,viewer::CandidateKind::Occurrence});
    viewer_->set_candidate_filter([dialog,references,prefix,part](const auto& candidate){
        if(dialog->active_column()<0)return false;
        auto owner=candidate.owner_id;
        if(candidate.kind==viewer::CandidateKind::Occurrence) {
            const auto parent=assembly::InstancePath::decode(prefix),path=assembly::InstancePath::decode(candidate.instance_path);
            if(path.occurrence_ids.size()!=parent.occurrence_ids.size()+1 || !std::equal(parent.occurrence_ids.begin(),parent.occurrence_ids.end(),path.occurrence_ids.begin()))return false;
            owner=path.occurrence_ids.back();
        } else if(candidate.instance_path!=prefix)return false;
        return std::ranges::any_of(references,[&](const auto& r){return r.binding.owner_id==owner &&
            (candidate.kind==viewer::CandidateKind::Dimension ? r.binding.kind=="dimension"&&r.binding.semantic_key==candidate.semantic_key :
                r.binding.kind!="dimension"||r.binding.semantic_key.starts_with("parameter:flexibility_"));});
    },false);
    viewer_->set_candidate_priority([](const auto& c){return c.kind==viewer::CandidateKind::Dimension?0:1;});
    viewer_->set_dimension_layout_editable(false);
    std::set<viewer::EdgeKey> highlights;
    const auto mesh=workspace_.authoritative_viewer_mesh(document_id);
    std::vector<document::FamilyColumn> inspected;
    for(const auto& binding:dialog->inspected_references()){
        if(binding.kind!="group"){inspected.push_back(binding);continue;}
        const auto append=[&](const auto& doc){
            const auto group=std::ranges::find(doc.feature_groups,binding.owner_id,&document::FeatureGroup::id);
            if(group==doc.feature_groups.end())return;
            for(const auto& id:group->members)for(const auto& ref:references)
                if(ref.binding.owner_id==id&&ref.binding.kind!="dimension"&&ref.binding.kind!="position")
                    inspected.push_back(ref.binding);
        };
        if(const auto* state=workspace_.open_part(document_id))append(state->session.document());
        if(const auto* state=workspace_.open_assembly(document_id))append(state->session.document());
    }
    for(const auto& binding:inspected) {
        if(binding.kind=="dimension")highlights.insert({binding.owner_id,binding.semantic_key,prefix});
        else if(!part&&binding.kind=="feature"){
            const auto owner="assembly-weld:"+binding.owner_id;
            for(const auto& edge:mesh.edges)if(edge.reference.owner_id==owner&&edge.reference.instance_path.empty())
                highlights.insert({owner,edge.reference.semantic_key,prefix});
            for(const auto& edge:mesh.original_references.edges)if(edge.reference.owner_id==binding.owner_id)
                highlights.insert({edge.reference.owner_id,edge.reference.semantic_key,prefix});
        }
        else if(binding.kind=="frame"){
            const auto* state=workspace_.open_assembly(document_id);
            if(!state)continue;
            const auto& frames=state->session.document().frames;
            const auto it=std::ranges::find(frames,binding.owner_id,&assembly::FrameDefinition::id);
            if(it==frames.end())continue;
            std::map<std::string,std::string> paths;
            const auto parent=assembly::InstancePath::decode(prefix);
            for(const auto& p:it->positions)
                paths.emplace(assembly::InstancePath{}.child(p.occurrence).encoded(),parent.child(p.occurrence).encoded());
            for(const auto& edge:mesh.edges)if(auto path=paths.find(edge.reference.instance_path);path!=paths.end())
                highlights.insert({edge.reference.owner_id,edge.reference.semantic_key,path->second});
        } else if(binding.kind=="component"||binding.kind=="position") {
            const auto path=assembly::InstancePath::decode(prefix).child(binding.owner_id).encoded();
            for(const auto& edge:mesh.edges)if(edge.reference.instance_path==assembly::InstancePath{}.child(binding.owner_id).encoded())highlights.insert({edge.reference.owner_id,edge.reference.semantic_key,path});
        } else for(const auto& edge:mesh.original_references.edges) {
            bool match=edge.reference.owner_id==binding.owner_id;
            if(binding.kind=="body")if(const auto* state=workspace_.open_part(document_id))
                if(const auto* owner=state->session.document().body_history.owner(edge.reference.owner_id))match=owner->scope.id==binding.owner_id;
            if(match)highlights.insert({edge.reference.owner_id,edge.reference.semantic_key,prefix});
        }
    }
    viewer_->set_constraint_reference_highlights({},std::move(highlights));
}
bool AssemblyWorkspaceWindow::accept_family_reference(const viewer::ViewerCandidate& candidate,bool dimensions) {
    auto* dialog=dynamic_cast<FamilyTableDialog*>(properties_dialog_);if(!dialog)return false;
    if(dialog->active_column()<0)return true;
    if(const auto filter=viewer_->candidate_filter();filter&&!filter(candidate))return true;
    auto owner=candidate.owner_id;
    if(candidate.kind==viewer::CandidateKind::Occurrence){
        const auto path=assembly::InstancePath::decode(candidate.instance_path);
        if(path.occurrence_ids.empty())return true;
        owner=path.occurrence_ids.back();
        if(dimensions){
            clear_position_pick(viewer_);
            const auto doc=dialog->property("familyDocumentId").toString().toStdString();
            const auto* state=workspace_.open_assembly(doc);
            const auto* item=state?state->session.document().find_occurrence(owner):nullptr;
            if(!item||item->positions.empty())return true;
            const auto refs=workspace::family_references(workspace_,doc);
            for(const auto& ref:refs)if(ref.binding.kind=="position"&&ref.binding.owner_id==owner){
                auto* pick=new QToolButton(viewer_);
                pick->setObjectName("familyPositionPick");
                const auto caption=QString::fromStdString(item->name)+"  |  "+ComponentPropertiesDialog::position_status(*item);
                pick->setText(QString(caption).replace("&","&&"));
                pick->setToolTip(tr("Add position to Family Table"));
                pick->adjustSize();pick->move(12,65);pick->show();pick->raise();
                connect(pick,&QToolButton::clicked,dialog,[dialog,ref,column=dialog->active_column()]{
                    if(dialog->active_column()==column)dialog->choose_reference(ref);
                });
                connect(dialog,&QDialog::finished,pick,[pick]{pick->hide();pick->deleteLater();});
                break;
            }
            return true;
        }
    }
    if(candidate.kind==viewer::CandidateKind::Container)if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
        if(std::ranges::any_of(part->session.document().flexibility,[&](const auto& definition){return definition.id==owner;})) {
            viewer_->set_reference_visibility(viewer::ReferenceVisibility::Dimensions,true);
            dialog->setProperty("flexibilityDimensionsShown",true);
            show_parameter_dimensions(owner);update_family_selection();return true;
        }
    if(dimensions&&candidate.kind==viewer::CandidateKind::Container) {
        viewer_->set_reference_visibility(viewer::ReferenceVisibility::Dimensions,true);show_parameter_dimensions(owner);update_family_selection();return true;
    }
    const auto document_id=dialog->property("familyDocumentId").toString().toStdString();
    const auto references=family_dialog_references(workspace_,document_id);
    for(const auto& r:references)if(r.binding.owner_id==owner &&
        (candidate.kind==viewer::CandidateKind::Dimension?r.binding.kind=="dimension"&&r.binding.semantic_key==candidate.semantic_key:r.binding.kind!="dimension"&&r.binding.kind!="position")) {
        dialog->choose_reference(r);
        {
            const QSignalBlocker blocker(tree_);tree_->clearSelection();
            for(QTreeWidgetItemIterator item(tree_);*item;++item)
                if((*item)->data(0,Qt::UserRole).toString().toStdString()==owner &&
                    (*item)->data(0,Qt::UserRole+1).toString().toStdString()==candidate.instance_path) {
                    tree_->setCurrentItem(*item);break;
                }
        }
        viewer_->confirm_reference(candidate.owner_id,candidate.semantic_key,candidate.instance_path,candidate.kind);
        return true;
    }
    return true;
}

void AssemblyWorkspaceWindow::show_manufacturing_tolerance(){
    edit_file_settings(false);
    if(auto* settings=dynamic_cast<FileSettingsDialog*>(properties_dialog_))settings->show_tolerance_page();
}

void AssemblyWorkspaceWindow::edit_file_settings(bool sheet_metal) {
    if (properties_dialog_ != nullptr) {
        if(sheet_metal)if(auto* settings=dynamic_cast<FileSettingsDialog*>(properties_dialog_))settings->show_sheet_metal_page();
        properties_dialog_->raise(); return;
    }
    const auto id = workspace_.active_document_id(); DocumentToolData data;
    if (const auto* part = workspace_.open_part(id)) { const auto& d = part->session.document(); data.units = d.document_units; data.precision = d.document_precision;data.sheet_metal=zima::document::sheet_metal_defaults(d);data.manufacturing=d.manufacturing_tolerance; }
    else if (const auto* assembly = workspace_.open_assembly(id)) { const auto& d = assembly->session.document(); data.units = d.document_units; data.precision = d.document_precision; data.manufacturing=d.manufacturing_tolerance; }
    else return;
    auto* dialog = new FileSettingsDialog(std::move(data), [this, id](DocumentToolData values) {
        const auto change=zima::workspace::set_file_settings(workspace_,kernel_,id,{std::move(values.units),std::move(values.precision),values.sheet_metal,values.manufacturing});
        if(change.calculated){preserve_view_on_refresh_=true;refresh_scene();}
        if (const auto* part=workspace_.open_part(id)) set_document_numeric_context(*this,part->session.document());
        else if (const auto* assembly=workspace_.open_assembly(id)) set_document_numeric_context(*this,assembly->session.document());
        if(viewer_)update_viewer_numeric_context(*viewer_,*this);
        if(const auto* part=workspace_.open_part(workspace_.displayed_document_id()))
            refresh_body_properties_tooltips(*tree_,part->session.document(),document_decimal_places(part->session.document()));
        refresh_tabs();
    }, application_settings_, this);
    if(sheet_metal)dialog->show_sheet_metal_page();
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    properties_dialog_ = dialog;
    update_application_actions();
    rebuild_application_toolbar();
    connect(dialog, &QObject::destroyed, this, [this, dialog] {
        if (properties_dialog_ == dialog) properties_dialog_ = nullptr;
        update_application_actions();
        rebuild_application_toolbar();
    });
    dialog->show();
}

} // namespace zima::app
