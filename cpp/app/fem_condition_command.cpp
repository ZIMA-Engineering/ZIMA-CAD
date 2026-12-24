#include "assembly_workspace_window.hpp"
#include "fem_condition_dialog.hpp"
#include "fem_source_catalog.hpp"
#include <zima/document/component_source.hpp>
#include "fem_distance_dialog.hpp"
#include "confirmed_face_hit.hpp"
#include "reference_display.hpp"
#include "workspace/workspace_internal.hpp"
#include <zima/workspace/fem_condition_operations.hpp>
#include <zima/workspace/assembly_fem_operations.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/document/fem_presentation.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/kernel/stable_id.hpp>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QSignalBlocker>
#include <QPointer>

namespace zima::app {
using namespace workspace_detail;
const document::FemCondition* AssemblyWorkspaceWindow::active_fem_condition(const std::string& id)const {
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    if(const auto* study=active_assembly_fem_study()) {
        const auto found=std::ranges::find(study->conditions,id,[](const auto& item){return item.definition.id;});
        return found==study->conditions.end()?nullptr:&found->definition;
    }
    return part?workspace::find_fem_condition(part->session.document(),part->session.document().body_history.active_body_id(),id):nullptr;
}

kernel::ViewerMesh AssemblyWorkspaceWindow::fem_display_mesh(bool annotations_only)const {
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    std::optional<document::FemDefinition> converted;const auto* definition=current_fem_definition(converted);if(!definition)return {};
    kernel::ViewerMesh result;
    if(part)result=part->session.body_context_mesh();
    else if(const auto* study=active_assembly_fem_study()) {
        std::vector<kernel::BodySnapshot> bodies;
        for(const auto& item:workspace::assembly_fem_published_bodies(workspace_,workspace_.active_document_id()))
            if(std::ranges::any_of(study->sources,[&](const auto& selected){return selected.instance_path==item.source.instance_path&&selected.source_document_id==item.source.source_document_id&&(selected.body_id.empty()||selected.body_id==item.source.body_id);}))bodies.push_back(item.geometry);
        result=workspace::assembly_fem_aggregate(bodies).mesh;
        const auto& owner=workspace_.open_assembly(workspace_.active_document_id())->session.document();
        for(const auto& selected:study->welds) {
            const auto weld=std::ranges::find(owner.welds,selected.weld_id,&assembly::Weld::id);
            if(weld==owner.welds.end()||weld->suppressed||!weld->calculated()||!owner.history_visible(weld->id))continue;
            if(weld->spots) {
                for(auto& edge:assembly::spot_wires(*weld->spots,weld->id))result.edges.push_back(std::move(edge));
                continue;
            }
            if(!weld->solid)continue;
            auto metal=weld->solid->get().mesh;
            metal.triangle_references.assign(metal.triangles.size()/3,
                kernel::FaceReference{"assembly-weld:"+weld->id,{},{}});
            append_mesh(result,std::move(metal));
        }
    }
    const bool inspect_results=!properties_dialog_&&active_sketch_id_.empty();
    const auto* mesh=show_fem_deformation_&&inspect_results?active_fem_deformation():nullptr;
    if(!mesh&&show_generated_fem_mesh_&&inspect_results)mesh=active_generated_fem_mesh();
    kernel::ViewerMesh source_mesh;
    if(mesh) {
        source_mesh=std::move(result);
        result=*mesh;
        // Analysis triangles are presentation, not authored CAD faces. Keep
        // the Assembly packet aligned with empty, non-reference identities;
        // occurrence publication adds only their owning instance path.
        if(result.triangle_references.empty())
            result.triangle_references.resize(result.triangles.size()/3);
    }
    if(annotations_only){if(!mesh)source_mesh=std::move(result);result={};}
    const auto& source=mesh||annotations_only?source_mesh:result;
    for(const auto& condition:definition->conditions) {
        if(fem_condition_preview_&&fem_condition_preview_->id==condition.id)continue;
        const bool measurement=document::fem_measurement(condition.kind);
        if(!measurement&&!document::fem_condition_applies_to_analysis(condition.kind,definition->analysis,document::fem_thermal_expansion(*definition))&&
                fem_inspected_condition_!=condition.id)continue;
        auto presentation=document::fem_condition_presentation(condition,source);
        if(measurement&&mesh&&show_fem_deformation_&&active_fem_deformation())
            presentation.constraint_markers.clear(); // The result marker owns the name and measured values.
        append_mesh(result,std::move(presentation));
    }
    if(!active_sketch_id_.empty()&&sweep_profile_sketch_draft_)
        append_mesh(result,sketch_viewer_mesh(*sweep_profile_sketch_draft_));
    if(fem_condition_preview_) {
        if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id()))append_mesh(result,assembly->session.document().origin_viewer_mesh());
        if(part) {
        const auto& doc=part->session.document();append_mesh(result,doc.origin_viewer_mesh());
        auto origins=doc.body_origin_reference_geometry();
        kernel::ViewerMesh frame;frame.original_references=std::move(origins);
        // The shared Origin picker reveals only the frames explicitly requested.
        append_mesh(frame,local_origin_display_mesh(frame.original_references,visible_local_origin_ids_));append_mesh(result,std::move(frame));
        }
    }
    if(const auto* condition=active_fem_condition(fem_inspected_condition_);condition&&!condition->distance&&construction_dimension_object_id_==condition->id&&!properties_dialog_) {
        const auto& p=condition->placement;
        for(int i=0;i<3;++i) {
            kernel::ViewerDimension dimension;dimension.label_only=true;
            dimension.reference={condition->id,"fem:parameter:"+std::string(1,char('x'+i)),{}};
            dimension.value=i==0?p.x:i==1?p.y:p.z;dimension.label_prefix=std::string(1,char('X'+i))+" = ";
            dimension.witness_first=dimension.witness_second=dimension.line_first=dimension.line_second={p.x,p.y,p.z};
            dimension.label_position=kernel::Vec3{p.x,p.y+5*(i+1),p.z};result.dimensions.push_back(std::move(dimension));
        }
    }
    return result;
}

void AssemblyWorkspaceWindow::select_fem_condition(const std::string& id,bool inspect) {
    if(!active_fem_condition(id)||properties_dialog_)return;
    if(inspect){fem_inspected_condition_=id;show_parameter_dimensions(id);}
    const QSignalBlocker blocked(tree_);
    for(QTreeWidgetItemIterator it(tree_);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="fem-condition"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==id){tree_->clearSelection();tree_->setCurrentItem(*it);(*it)->setSelected(true);break;}
    if(!inspect)viewer_->confirm_reference(id,{},workspace_.active_occurrence_path(),viewer::CandidateKind::Container);
}

void AssemblyWorkspaceWindow::remove_fem_condition(const std::string& id) {
    if(properties_dialog_||!active_fem_condition(id))return;
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    try{
        if(part){const auto& doc=part->session.document();static_cast<void>(workspace::erase_fem_condition(workspace_,workspace::prepare_fem_edit(doc,doc.body_history.active_body_id()),id));}
        else static_cast<void>(workspace::erase_assembly_fem_condition(workspace_,workspace::prepare_assembly_fem_edit(workspace_,workspace_.active_document_id(),active_fem_id()),id));
        if(fem_inspected_condition_==id)fem_inspected_condition_.clear();if(construction_dimension_object_id_==id)construction_dimension_object_id_.clear();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();}
    catch(const std::exception& e){state_->setText(tr(e.what()));}
}

void AssemblyWorkspaceWindow::show_fem_condition_properties(document::FemConditionKind kind,const std::string& id) {
    if(kind==document::FemConditionKind::MeasurementDistance){show_fem_distance_properties(id);return;}
    if(properties_dialog_||!active_fem_body())return;
    const auto document_id=workspace_.active_document_id();const auto* part=workspace_.open_part(document_id);
    std::optional<document::FemDefinition> converted;const auto* definition=current_fem_definition(converted);if(!definition)return;
    auto source=std::make_shared<kernel::BodySnapshot>();workspace::BodyGraphEdit edit;
    std::optional<workspace::AssemblyFemEdit> assembly_edit;
    auto targets=std::make_shared<std::vector<assembly::FemSourceSelection>>();
    auto catalog=std::make_shared<FemSourceCatalog>();
    try {
        if(part) {
            const auto body_id=active_fem_id();*source=workspace::read_fem_source(part->session,body_id);
            edit=workspace::prepare_fem_edit(part->session.document(),body_id);set_primitive_reference_geometry(workspace::fem_placement_geometry(part->session,body_id));
        }else {
            assembly_edit=workspace::prepare_assembly_fem_edit(workspace_,document_id,active_fem_id());
            const auto& study=*assembly_edit->initial;
            catalog->bodies=workspace::assembly_fem_published_bodies(workspace_,document_id);
            std::erase_if(catalog->bodies,[&](const auto& item){return std::ranges::none_of(study.sources,[&](const auto& selected){return FemSourceCatalog::includes(selected,item.source);});});
            if(id.empty()&&kind!=document::FemConditionKind::MeasurementPoint)for(const auto& item:catalog->bodies)targets->push_back(item.source);
            else for(const auto& item:study.conditions)if(item.definition.id==id)*targets=item.targets;
        }
    }catch(const std::exception& e){state_->setText(tr(e.what()));return;}
    const auto refresh_domain=[this,source,catalog,targets,document_id] {
        *source=catalog->selected(*targets);auto mesh=source->get().mesh;
        document::append_component_mesh(mesh,workspace_.open_assembly(document_id)->session.document().origin_viewer_mesh());
        auto geometry=mesh.original_references;
        if(geometry.triangle_references.empty()){geometry.vertices=mesh.vertices;geometry.triangles=mesh.triangles;geometry.triangle_references=mesh.triangle_references;}
        set_primitive_reference_geometry(std::move(geometry));
    };
    if(assembly_edit)refresh_domain();
    document::FemCondition initial;
    if(!id.empty()){const auto* found=active_fem_condition(id);if(!found)return;initial=*found;}
    else {
        initial.id=kernel::make_stable_id();initial.kind=kind;initial.region=(kind==document::FemConditionKind::Pressure||kind==document::FemConditionKind::HeatSource||kind==document::FemConditionKind::Moment)?document::FemRegionKind::Surface:document::FemRegionKind::Point;
        for(unsigned n=1;;++n){initial.name=fem_condition_name(kind).toStdString()+" "+std::to_string(n);
            if(std::ranges::none_of(definition->conditions,[&](const auto& c){return c.name==initial.name;}))break;}
    }
    auto* dialog=new FemConditionDialog(initial,[this,edit,assembly_edit,targets](auto value){
        if(assembly_edit)static_cast<void>(workspace::commit_assembly_fem_condition(workspace_,*assembly_edit,{std::move(value),*targets}));
        else static_cast<void>(workspace::commit_fem_condition(workspace_,edit,std::move(value)));},this,
        fem_analysis_kind()==document::FemAnalysisKind::SteadyStateThermal,assembly_edit?document::FemReferenceScope::Assembly:document::FemReferenceScope::Part);
    auto* target_table=assembly_edit?dialog->set_assembly_targets(*targets):nullptr;
    if(target_table){target_table->label=[catalog](const auto& value){return catalog->label(value);};target_table->available=[catalog](const auto& value){return catalog->available(value);};target_table->refresh();}
    auto source_picker=std::make_shared<std::function<void()>>();
    properties_dialog_=dialog;primitive_reference_dialog_=dialog;primitive_parameter_owner_id_=initial.id;
    construction_dimension_object_id_=initial.id;fem_condition_preview_=initial;fem_inspected_condition_.clear();
    dialog->work_plane_geometry=[this]() -> const kernel::ViewerReferenceGeometry& {return primitive_reference_geometry_;};
    dialog->reference_label=[this,catalog](const auto& r){
        const auto* part=workspace_.open_part(workspace_.active_document_id());const auto* owner=part?part->session.document().find_container(r.owner_id):nullptr;
        if(!part)for(const auto& item:catalog->bodies)if(item.source.instance_path==r.instance_path) {
            const auto matches=[&](const auto& ref){return ref.owner_id==r.owner_id&&ref.semantic_key==r.semantic_key&&ref.instance_path==r.instance_path;};
            const auto contains=[&](const auto& mesh){return std::ranges::any_of(mesh.triangle_references,matches)||
                std::ranges::any_of(mesh.edges,[&](const auto& edge){return matches(edge.reference);})||
                std::ranges::any_of(mesh.points,[&](const auto& point){return matches(point.reference);});};
            if(contains(item.geometry->mesh)||contains(item.geometry->mesh.original_references))
                return catalog->label(item.source)+" / "+reference_display_label(r,primitive_reference_geometry_).value_or(tr("Unavailable source"));
        }
        if(!part)return tr("Unavailable source");
        return QString::fromStdString(owner?owner->name:r.owner_id)+" / "+reference_display_label(r,primitive_reference_geometry_).value_or(QString::fromStdString(r.semantic_key));
    };dialog->refresh_references();
    const auto update_highlights=[this,dialog] {
        auto keys=highlighted_reference_edge_keys(*dialog);const auto value=dialog->pending_value();
        kernel::ReferencePathPrefix prefix(workspace_.active_occurrence_path());
        for(auto row:dialog->inspected_geometry())if(row<value.references.size()){const auto& r=value.references[row];keys.insert({r.owner_id,r.semantic_key,prefix(r.instance_path)});}
        viewer_->set_feature_preview_owners(value.projected_sketch?
            std::set<std::string>{value.id+":work-plane:entity"}:std::set<std::string>{});
        viewer_->set_constraint_reference_highlights({},std::move(keys));
    };
    dialog->set_reference_highlights_changed_callback(update_highlights);
    auto updating=std::make_shared<bool>(false);
    auto carrier=std::make_shared<document::PartDocument>(document::PartDocument::create_default());carrier->document_id=initial.id;
    auto graph=document::BodyHistoryGraph{};const auto frame_id=graph.create_body("frame");carrier->set_body_history(graph);
    const auto origin_template=carrier->origin_viewer_mesh();
    dialog->changed=[this,dialog,source,updating,update_highlights,carrier,frame_id,origin_template] {
        if(*updating)return;const QScopedValueRollback guard(*updating,true);
        auto value=dialog->pending_value();auto& p=value.placement;kernel::Vec3 base;bool oriented=false;
        const auto geometry=document::PlacementReferenceGeometryIndex(primitive_reference_geometry_).select(p.references);
        const bool valid=document::resolve_placement(p,geometry,&base,&oriented);
        const auto constraint=document::point_constraint_state(p.references,geometry,{p.x,p.y,p.z});primitive_translation_dof_=constraint.remaining_dof;
        dialog->set_translation_constraint_state(constraint,{p.x,p.y,p.z});
        dialog->set_rotation_constraint_state(document::orientation_constraint_state(p.references,geometry,true,{p.x,p.y,p.z}));
        dialog->set_orientation_base_rotation(base,oriented);dialog->set_resolved_rotation({p.rotation_x,p.rotation_y,p.rotation_z},valid);
        document::refresh_fem_cylindrical_region(value,source->get().mesh);
        dialog->set_cylindrical_support_available(document::fem_cylindrical_support(value,source->get().mesh).has_value());
        fem_condition_preview_=value;auto preview=document::fem_condition_presentation(value,source->get().mesh,10,true);
        if(value.projected_sketch) {
            // Use the same native Plane wire as Feature Properties, at the
            // resolved Sketch frame (including its offset and placement).
            const auto sketch=document::fem_condition_sketch(value);
            auto plane=document::PartDocument::create_construction(document::ConstructionKind::Plane);
            plane.id=value.id+":work-plane";plane.entity_id=plane.id+":entity";
            plane.base_plane=sketch.plane==sketcher::SketchPlane::XY?document::LocalDatumPlane::XY:
                sketch.plane==sketcher::SketchPlane::XZ?document::LocalDatumPlane::XZ:document::LocalDatumPlane::YZ;
            const auto axes=document::sketch_container_frame_axes(sketch);
            plane.rotation=euler_degrees_from_frame_columns(axes[0],axes[1],axes[2]);
            plane.entity_origin=sketch.resolved_origin;plane.reference_valid=true;
            document::PartDocument plane_carrier;plane_carrier.constructions.push_back(std::move(plane));
            auto wire=plane_carrier.construction_viewer_mesh();
            // This is only a work-plane preview, not a new selectable datum.
            wire.points.clear();wire.dimensions.clear();wire.original_references={};
            append_mesh(preview,std::move(wire));
        }
        // Reuse the native Origin presentation, with the analysis container's
        // frame; no material feature or extra CAD calculation is created.
        auto frame=*carrier->body_history.find(frame_id);frame.scope.placement=p;carrier->body_history.update_body(frame);
        append_mesh(preview,carrier->place_body_mesh(origin_template,frame_id));
        viewer_->set_transient_context_mesh(std::move(preview));update_highlights();
    };
    const auto end_geometry=[this,dialog,target_table,source_picker]{
        if(target_table&&target_table->active_input()){target_table->end_input();if(*source_picker)(*source_picker)();}
        const bool picking=dialog->active_input()||bool(feature_reference_end_);
        dialog->end_input();feature_reference_pick_={};feature_reference_end_={};
        if(picking){tree_->setProperty("commandSelectionActive",false);viewer_->set_original_container_selection(false);viewer_->set_selection_contract({});viewer_->set_candidate_filter({});viewer_->clear_selection();}
    };
    dialog->stop_geometry=end_geometry;
    dialog->edit_sketch=[this,dialog,end_geometry](sketcher::Sketch) {
        end_geometry();
        static_cast<void>(finish_active_reference_selection());
        const auto value=fem_condition_preview_.value_or(dialog->pending_value());
        sweep_profile_sketch_draft_=document::fem_condition_sketch(value);
        section_sketch_undo_.clear();section_sketch_redo_.clear();
        active_sketch_id_=sweep_profile_sketch_draft_->id;
        selected_sketch_id_=active_sketch_id_;
        const QPointer<FemConditionDialog> guard(dialog);
        embedded_sketch_finished_=[this,guard](auto sketch) {
            if(!guard)return;
            properties_dialog_=guard;
            primitive_reference_dialog_=guard;
            guard->set_owned_sketch(std::move(sketch));
            guard->show();guard->raise();
            preserve_view_on_refresh_=true;refresh_scene();
        };
        primitive_reference_dialog_=nullptr;
        properties_dialog_=nullptr;
        dialog->hide();
        viewer_->set_transient_context_mesh({});
        viewer_->set_feature_preview_owners({});
        viewer_->clear_selection();clear_selected_sketch_geometry();
        preserve_view_on_refresh_=true;refresh_scene();align_active_sketch_view();
    };
    dialog->request_geometry=[this,dialog,source,end_geometry,target_table,source_picker](std::size_t row) {
        if(target_table&&target_table->active_input()){target_table->end_input();if(*source_picker)(*source_picker)();}
        if(pending_primitive_reference_index_){pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;dialog->set_active_reference_index(std::nullopt);}
        const auto value=dialog->pending_value();
        const auto region=value.projected_sketch?document::FemRegionKind::Surface:value.region;
        using Key=std::tuple<std::string,std::string,std::string>;
        auto available=std::make_shared<std::map<Key,document::FemRegionReference>>();
        kernel::ReferencePathPrefix prefix(workspace_.active_occurrence_path());
        const auto add=[&](const auto& reference){available->emplace(Key{reference.owner_id,reference.semantic_key,prefix(reference.instance_path)},
            document::FemRegionReference{reference.owner_id,reference.semantic_key,reference.instance_path});};
        const auto collect=[&](const auto& mesh) {
            if(region==document::FemRegionKind::Point)for(const auto& point:mesh.points)add(point.reference);
            if(region==document::FemRegionKind::Curve)for(const auto& edge:mesh.edges)if(!edge.points.empty())add(edge.reference);
            if(region==document::FemRegionKind::Surface)for(const auto& face:mesh.triangle_references)add(face);
        };
        collect(source->get().mesh);
        if(!value.cylindrical_region&&!value.radial_support)collect(source->get().mesh.original_references);
        else for(auto it=available->begin();it!=available->end();) {
            auto candidate=value;
            if(row<candidate.references.size())candidate.references.erase(candidate.references.begin()+row);
            candidate.references.push_back(it->second);
            if(!document::fem_cylindrical_support(candidate,source->get().mesh))it=available->erase(it);
            else ++it;
        }
        const auto allowed=[available,region](const viewer::ViewerCandidate& c){
            const auto kind=region==document::FemRegionKind::Point?viewer::CandidateKind::Vertex:region==document::FemRegionKind::Curve?viewer::CandidateKind::Edge:viewer::CandidateKind::Face;
            return (c.kind==kind||(region==document::FemRegionKind::Curve&&c.kind==viewer::CandidateKind::SketchCurve))&&
                available->contains({c.owner_id,c.semantic_key,c.instance_path});
        };
        viewer_->set_selection_contract({region==document::FemRegionKind::Point?viewer::CandidateKind::Vertex:region==document::FemRegionKind::Curve?viewer::CandidateKind::Edge:viewer::CandidateKind::Face});
        viewer_->set_candidate_filter(allowed);tree_->setProperty("commandSelectionActive",true);
        feature_reference_end_=end_geometry;
        feature_reference_pick_=[this,dialog,row,allowed,end_geometry,available](const auto& candidate){
            if(!allowed(candidate))return;
            document::FemRegionReference r=available->at({candidate.owner_id,candidate.semantic_key,candidate.instance_path});
            const auto pending=dialog->pending_value();std::optional<kernel::Vec3> seed;
            if(pending.projected_sketch&&pending.region==document::FemRegionKind::Surface) {
                const auto ray=viewer_->ray_at(viewer_->last_pointer_position());if(!ray)return;
                seed=confirmed_face_hit(viewer_->candidate_face_triangles(candidate),ray->first,ray->second);
                if(!seed)return;
                const auto path=workspace_.active_occurrence_path();
                if(!path.empty())seed=workspace_.occurrence_point_from_scene(workspace_.displayed_document_id(),
                    assembly::InstancePath::decode(path),*seed);
            }
            end_geometry();dialog->set_geometry(row,std::move(r),seed);
        };
    };
    dialog->set_reference_request_callback([this,end_geometry](std::size_t row){end_geometry();start_primitive_reference_selection(row);});
    connect(dialog,&QDialog::finished,this,[this,dialog] {
        if(properties_dialog_!=dialog)return;
        properties_dialog_=nullptr;primitive_reference_dialog_=nullptr;set_primitive_reference_geometry({});primitive_parameter_owner_id_.clear();construction_dimension_object_id_.clear();
        pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;feature_reference_pick_={};feature_reference_end_={};fem_condition_preview_.reset();
        viewer_->set_transient_context_mesh({});viewer_->set_transient_edges({});viewer_->set_original_container_selection(false);viewer_->set_feature_preview_owners({});viewer_->set_constraint_reference_highlights({},{});viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();
        tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    bind_local_origin_selection(dialog);preserve_view_on_refresh_=true;refresh_scene();
    if(target_table) {
        *source_picker=bind_assembly_fem_source_picker(catalog->bodies,[target_table]{return target_table->active_input();},
            [target_table]{return target_table->whole_part();},[target_table](const auto& value){return target_table->accept(value);},
            [target_table]{return target_table->inspected();},[target_table]{target_table->end_input(true);if(target_table->changed)target_table->changed();});
        target_table->armed=[this,dialog,end_geometry]{end_geometry();pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;dialog->set_active_reference_index(std::nullopt);};
        target_table->changed=[target_table,targets,refresh_domain,source_picker,dialog]{
            if(*targets!=target_table->values()){*targets=target_table->values();refresh_domain();}
            (*source_picker)();dialog->changed();};
    }
    dialog->show();dialog->changed();
    if(target_table&&targets->empty())target_table->arm(0);
    else if(dialog->accepts_target_faces()&&initial.references.empty())dialog->arm(0);
    else {
        const auto first=dialog->first_empty_position_index();
        if(first<3)start_primitive_reference_selection(first,true);
        else set_primitive_properties_dimension_selection();
    }
}
bool AssemblyWorkspaceWindow::accept_fem_distance_tree_reference(QTreeWidgetItem* item) {
    auto* dialog=dynamic_cast<FemDistanceDialog*>(properties_dialog_);
    if(!dialog||!item||item->data(0,Qt::UserRole+3)!="fem-condition")return false;
    dialog->accept_point(item->data(0,Qt::UserRole).toString().toStdString());return true;
}

void AssemblyWorkspaceWindow::show_fem_distance_properties(const std::string& id) {
    if(properties_dialog_||!active_fem_body())return;
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    std::optional<document::FemDefinition> converted;const auto* definition=current_fem_definition(converted);if(!definition)return;
    std::optional<workspace::BodyGraphEdit> edit;std::optional<workspace::AssemblyFemEdit> assembly_edit;
    if(part)edit=workspace::prepare_fem_edit(part->session.document(),active_fem_id());
    else assembly_edit=workspace::prepare_assembly_fem_edit(workspace_,workspace_.active_document_id(),active_fem_id());
    document::FemCondition initial;
    if(!id.empty()){const auto* found=active_fem_condition(id);if(!found||!found->distance)return;initial=*found;}
    else {
        initial.id=kernel::make_stable_id();initial.kind=document::FemConditionKind::MeasurementDistance;initial.distance.emplace();
        for(unsigned n=1;;++n){initial.name=fem_condition_name(initial.kind).toStdString()+" "+std::to_string(n);
            if(std::ranges::none_of(definition->conditions,[&](const auto& c){return c.name==initial.name;}))break;}
    }
    auto* dialog=new FemDistanceDialog(initial,*definition,[this,edit,assembly_edit](auto value){
        if(assembly_edit)static_cast<void>(workspace::commit_assembly_fem_condition(workspace_,*assembly_edit,{std::move(value),{}}));
        else static_cast<void>(workspace::commit_fem_condition(workspace_,*edit,std::move(value)));},this);
    properties_dialog_=dialog;fem_condition_preview_=initial;fem_inspected_condition_.clear();construction_dimension_object_id_.clear();
    dialog->changed=[this,dialog] {
        fem_condition_preview_=dialog->pending;
        auto preview=document::fem_condition_presentation(dialog->pending,{});
        for(unsigned i=0;i<2;++i)if(dialog->inspected(i))if(const auto* source=dialog->point(dialog->pending.distance->point_ids[i])) {
            auto visible=*source;visible.visible=true;auto wire=document::fem_condition_presentation(visible,{});
            for(auto& edge:wire.edges)edge.color="#00D1FF";
            append_mesh(preview,std::move(wire));
        }
        viewer_->set_transient_context_mesh(std::move(preview));
        const bool active=dialog->active_input();tree_->setProperty("commandSelectionActive",active);
        viewer_->set_selection_contract({viewer::CandidateKind::Container});
        viewer_->set_candidate_filter([this,dialog,active](const auto& c){return active&&c.instance_path==workspace_.active_occurrence_path()&&dialog->point(c.owner_id);});
        feature_reference_pick_=[dialog](const auto& c){dialog->accept_point(c.owner_id);};
        feature_reference_end_=[this,dialog]{feature_reference_pick_={};feature_reference_end_={};dialog->end_input();};
    };
    connect(dialog,&QDialog::finished,this,[this,dialog] {
        if(properties_dialog_!=dialog)return;
        properties_dialog_=nullptr;fem_condition_preview_.reset();feature_reference_pick_={};feature_reference_end_={};
        viewer_->set_transient_context_mesh({});viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();
        tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    preserve_view_on_refresh_=true;refresh_scene();dialog->show();dialog->changed();
    if(initial.distance->point_ids[0].empty())dialog->arm(0);
}
} // namespace zima::app
