#include "workspace_internal.hpp"
#include "../assembly_scene_reference.hpp"
#include <zima/workspace/model_dimension_layout_operations.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <QSignalBlocker>
#include "../component_properties_dialog.hpp"
#include "../document_tools_dialogs.hpp"
#include <QToolButton>
#include <QMenu>

namespace zima::app {
using namespace workspace_detail;


void AssemblyWorkspaceWindow::commit_dimension_layout(const zima::kernel::EdgeReference& reference,zima::kernel::DimensionLayout layout) {
    if(reference.semantic_key.starts_with("form:internal:"))return;
    if (reference.instance_path==workspace_.active_occurrence_path())
        if (auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(properties_dialog_))
            if (dialog->set_pending_dimension_layout(reference,layout)) {
                viewer_->confirm_reference(reference.owner_id,reference.semantic_key,reference.instance_path,zima::viewer::CandidateKind::Dimension);
                return;
            }
    if (reference.instance_path==workspace_.active_occurrence_path())
        if (auto* dialog=dynamic_cast<SketchPropertiesDialog*>(properties_dialog_))
            if (dialog->set_pending_dimension_layout(reference,layout)) {
                viewer_->confirm_reference(reference.owner_id,reference.semantic_key,reference.instance_path,zima::viewer::CandidateKind::Dimension);
                return;
            }
    if(reference.instance_path!=workspace_.active_occurrence_path()||(!part_element_context_menu_enabled(reference.owner_id)&&reference.owner_id!=active_sketch_id_))throw std::invalid_argument("Dimension is outside the active editing occurrence");
    if(const auto* sketch=active_sketch();sketch && reference.owner_id==sketch->id) {
        if(mutate_active_sketch([&](auto& pending){zima::kernel::store_dimension_layout(pending.dimension_layouts,reference,layout);})) {
            preserve_view_on_refresh_=true;refresh_scene();refresh_tabs();
            viewer_->confirm_reference(reference.owner_id,reference.semantic_key,reference.instance_path,zima::viewer::CandidateKind::Dimension);
        }
        return;
    }
    const auto id=workspace_.active_document_id();
    if(workspace::set_model_dimension_layout(workspace_,id,reference,std::move(layout))) {
        preserve_view_on_refresh_=true;refresh_scene();refresh_tabs();
        viewer_->confirm_reference(reference.owner_id,reference.semantic_key,reference.instance_path,zima::viewer::CandidateKind::Dimension);
    }
}
void AssemblyWorkspaceWindow::show_dimension_layout_properties(const zima::viewer::ViewerCandidate& candidate) {
    if(candidate.semantic_key.starts_with("form:internal:"))return;
    if(properties_dialog_)return;
    const auto source=viewer_->dimension_source(candidate);if(!source)return;
    if(source->reference.instance_path!=workspace_.active_occurrence_path())return;
    if(candidate.semantic_key.starts_with("dimension:")) {
        const auto dimension_id=candidate.semantic_key.substr(10);
        const std::vector<zima::sketcher::Sketch>* sketches=nullptr;
        if(const auto* part=workspace_.open_part(workspace_.active_document_id()))sketches=&part->session.document().sketches;
        else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id()))sketches=&assembly->session.document().sketches;
        if(sketches)for(const auto& sketch:*sketches)if(std::ranges::any_of(sketch.dimensions,[&](const auto& d){return d.id==dimension_id;})){
            show_sketch_dimension_properties(sketch.id,dimension_id);return;
        }
    }
    auto initial=workspace::default_model_dimension_layout();
    const auto id=workspace_.active_document_id();
    const std::vector<zima::kernel::DimensionLayoutEntry>* entries=nullptr;
    if(const auto* part=workspace_.open_part(id))entries=&part->session.document().dimension_layouts;
    else if(const auto* assembly=workspace_.open_assembly(id))entries=&assembly->session.document().dimension_layouts;
    if(entries)if(const auto* value=zima::kernel::find_dimension_layout(*entries,source->reference))initial=*value;
    auto* dialog=new DimensionPropertiesDialog(*source,initial,[this,id,reference=source->reference](auto layout){if(workspace_.active_document_id()!=id)throw std::runtime_error("Active dimension document changed");commit_dimension_layout(reference,layout);},this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);properties_dialog_=dialog;viewer_->set_dimension_layout_editable(false);
    connect(dialog,&QObject::destroyed,this,[this,dialog]{if(properties_dialog_==dialog)properties_dialog_=nullptr;viewer_->set_dimension_layout_editable(!sketch_universal_dimension_active_&&!sweep_profile_sketch_draft_,[](const auto& ref){return !ref.semantic_key.starts_with("form:internal:");});});
    dialog->show();
}

void AssemblyWorkspaceWindow::update_assembly_dimension_visibility() {
    if(!viewer_)return;
    const auto wanted=properties_dialog_&&!properties_dialog_instance_path_.empty()?properties_dialog_instance_path_:assembly_dimension_path_;
    const auto owner=workspace_.active_document_id();
    const auto component=component_placement_dialog_?component_placement_occurrence_id_:std::string{};
    // A double click only inspects the occurrence. Opening either editor
    // remains an explicit action. Neither menu selection commits a change.
    if(auto* old=viewer_->findChild<QToolButton*>("inspectedPosition",Qt::FindDirectChildrenOnly)) {
        old->hide();
        old->setObjectName({});
        old->deleteLater();
    }
    if(!properties_dialog_&&!wanted.empty()) {
        auto path=assembly::InstancePath::decode(wanted);
        const auto* state=workspace_.open_assembly(owner);
        if(state&&!path.occurrence_ids.empty()) {
            const auto id=path.occurrence_ids.back();
            path.occurrence_ids.pop_back();
            const auto* item=state->session.document().find_occurrence(id);
            if(item&&path.encoded()==workspace_.active_occurrence_path()&&!item->derived_copy&&
               item->source_kind!=assembly::ComponentSourceKind::Pattern) {
                auto* button=new QToolButton(viewer_);
                button->setObjectName("inspectedPosition");
                button->setPopupMode(QToolButton::InstantPopup);
                button->setToolButtonStyle(Qt::ToolButtonTextOnly);
                const auto caption=QString::fromStdString(item->name)+"  |  "+
                    ComponentPropertiesDialog::position_status(*item);
                button->setText(button->fontMetrics().elidedText(caption,Qt::ElideMiddle,
                    std::max(100,viewer_->width()-70)).replace("&","&&"));
                button->setToolTip(caption);
                auto* menu=new QMenu(button);
                button->setMenu(menu);
                const auto edit=[this,wanted,owner](const std::string& position) {
                    if(properties_dialog_||owner!=workspace_.active_document_id()||wanted!=assembly_dimension_path_)return;
                    show_component_properties(wanted);
                    if(component_placement_dialog_&&!position.empty())component_placement_dialog_->select_position(position);
                };
                for(const auto& position:item->positions) {
                    auto* action=menu->addAction(QString::fromStdString(position.name).replace("&","&&"));
                    action->setCheckable(true);
                    action->setChecked(position.id==item->active_position_id);
                    connect(action,&QAction::triggered,this,[edit,key=position.id]{edit(key);});
                }
                if(!item->positions.empty())menu->addSeparator();
                menu->addAction(tr("Umístění komponenty"),this,[edit]{edit({});});
                if(!item->positions.empty())menu->addAction(tr("Add position to Family Table"),this,[this,id,wanted,owner]{
                    if(properties_dialog_||owner!=workspace_.active_document_id()||wanted!=assembly_dimension_path_)return;
                    edit_family_table();
                    if(auto* family=dynamic_cast<FamilyTableDialog*>(properties_dialog_))family->add_position_column(id);
                });
                button->adjustSize();
                button->move(12,65);
                button->show();
                button->raise();
            }
        }
    }
    viewer_->set_dimension_visibility_filter([wanted,owner,component](const auto& dimension){
        const auto key=dimension.rotation_handle&&dimension.reference.semantic_key.ends_with(":handle")
            ?dimension.reference.semantic_key.substr(0,dimension.reference.semantic_key.size()-7):dimension.reference.semantic_key;
        if(!key.starts_with("placement-reference:"))return component.empty()||
            (key.starts_with("parameter:placement:")&&dimension.reference.owner_id==component&&dimension.reference.instance_path==wanted);
        if(wanted.empty()||dimension.reference.owner_id!=owner)return false;
        const auto end=key.rfind(':');if(end<=20)return false;
        auto path=dimension.reference.instance_path.empty()?zima::assembly::InstancePath{}:zima::assembly::InstancePath::decode(dimension.reference.instance_path);
        return path.child(key.substr(20,end-20)).encoded()==wanted;
    });
}
bool AssemblyWorkspaceWindow::finish_parameter_dimensions(bool refresh_presentation) {
    if (properties_dialog_ || !active_sketch_id_.empty() ||
        (construction_dimension_object_id_.empty()&&assembly_dimension_path_.empty())) return false;
    const bool geometry_changes = !construction_dimension_object_id_.empty()&&!sketch_inspection_in_overlay_;
    if(sketch_inspection_in_overlay_) {
        viewer_->set_transient_dimensions({});viewer_->set_container_inspection({},{});
        sketch_inspection_in_overlay_=false;
    }
    construction_dimension_object_id_.clear();
    assembly_dimension_path_.clear();update_assembly_dimension_visibility();
    opening_component_edit_ = {};
    viewer_->clear_selection();
    if (geometry_changes&&refresh_presentation) {
        preserve_view_on_refresh_ = true;
        refresh_scene();
    } else {
        // Assembly placement dimensions already exist in the scene; their
        // visibility filter above retires the inspection without rebuilding it.
        tree_->clearSelection();
        tree_->setCurrentItem(nullptr);
        set_selected_component_origin({});
    }
    return true;
}

bool AssemblyWorkspaceWindow::show_pattern_occurrence_dimensions(const std::string& path) {
    const auto* assembly=workspace_.open_assembly(workspace_.active_document_id());
    if(!assembly||path.empty())return false;
    const auto picked=assembly::InstancePath::decode(path);
    const auto prefix=workspace_.active_occurrence_path().empty()?assembly::InstancePath{}:
        assembly::InstancePath::decode(workspace_.active_occurrence_path());
    if(picked.occurrence_ids.size()<=prefix.occurrence_ids.size()||
        !std::equal(prefix.occurrence_ids.begin(),prefix.occurrence_ids.end(),picked.occurrence_ids.begin()))return false;
    const auto& owner=picked.occurrence_ids[prefix.occurrence_ids.size()];
    const auto* component=assembly->session.document().find_occurrence(owner);
    if(!component||!component->derived_copy||!component->derived_copy->pattern)return false;
    assembly_dimension_path_.clear();
    show_parameter_dimensions(owner);
    return true;
}

void AssemblyWorkspaceWindow::show_parameter_dimensions(
    const std::string& owner_id, const std::string& component) {
    if (owner_id.empty()) return;
    const auto* active_part=workspace_.open_part(
        workspace_.active_document_id());
    if(active_part) {
        const auto& part=active_part->session.document();
        const auto definition=std::ranges::find(part.flexibility,owner_id,&document::BodyFlexibilityDefinition::id);
        if(definition!=part.flexibility.end()) {
            const auto path=workspace_.active_occurrence_path();
            const bool angular=definition->kind!=mechanisms::FlexibilityKind::HelicalSpring&&definition->kind!=mechanisms::FlexibilityKind::Hose;
            std::vector<kernel::ViewerDimension> dimensions;
            for(bool lower:{true,false}) {
                const auto& value=lower?definition->lower:definition->upper;if(!value)continue;
                kernel::ViewerDimension d;
                d.reference={owner_id,lower?"parameter:flexibility_lower":"parameter:flexibility_upper",path};
                d.value=*value;d.label_only=true;
                d.kind=angular?kernel::ViewerDimensionKind::Angular:kernel::ViewerDimensionKind::Linear;
                d.unit_suffix=angular?"°":"mm";
                d.label_prefix=(angular?std::string("φ "):std::string("ΔL "))+(lower?"min = ":"max = ");
                const auto position=definition->last_frame.point({definition->nominal_length,
                    definition->nominal_length*(lower?.15:.35),0});
                d.witness_first=d.witness_second=d.line_first=d.line_second=position;d.label_position=position;
                dimensions.push_back(std::move(d));
            }
            viewer_->set_transient_point_transform(path.empty()?std::function<kernel::Vec3(const kernel::Vec3&)>{}:
                std::function<kernel::Vec3(const kernel::Vec3&)>{[this,id=workspace_.displayed_document_id(),occurrence=assembly::InstancePath::decode(path)](const auto& p) {
                    return workspace_.occurrence_point_to_scene(id,occurrence,p);
                }});
            viewer_->set_transient_dimensions(std::move(dimensions));
            viewer_->set_dimension_layout_editable(false);
            return;
        }
    }
    const auto* active_feature=active_part?
        active_part->session.document().find_container(owner_id):nullptr;
    if(active_feature&&!active_feature->mechanics_binding().parent_id.empty()){
        show_parameter_dimensions(active_feature->mechanics_binding().parent_id,component);return;
    }
    std::function<bool()> retain_inspection_scene;
    const auto* active_assembly=workspace_.open_assembly(workspace_.active_document_id());
    const auto* sketch_container=active_part?active_feature:
        active_assembly?active_assembly->session.document().find_sketch_container(owner_id):nullptr;
    if(!sketch_container&&active_assembly)
        if(const auto* feature=active_assembly->session.document().find_cut(owner_id);
                feature&&feature->definition.feature_kind==document::FeatureKind::Feature&&
                feature->definition.feature.type==document::FeatureType::Sketch)
            sketch_container=&feature->definition;
    if(component.empty()&&!properties_dialog_&&active_sketch_id_.empty()&&
            !part_rollback_&&!assembly_cut_rollback_&&!derived_copy_assembly_preview_&&
            has_only_native_assembly_dimensions(*viewer_)&&sketch_container&&!sketch_container->suppressed&&
            (sketch_container->feature_kind==document::FeatureKind::Sketch||
                (active_assembly&&sketch_container->feature_kind==document::FeatureKind::Feature&&
                    sketch_container->feature.type==document::FeatureType::Sketch)))
        retain_inspection_scene=retain_active_assembly_input(workspace_,*viewer_);
    construction_dimension_object_id_ = owner_id;
    opening_component_edit_={owner_id,component};
    preserve_view_on_refresh_ = true;
    if(!properties_dialog_&&active_sketch_id_.empty()&&
            workspace_.open_assembly(workspace_.displayed_document_id())&&
            tree_->topLevelItemCount()>0) {
        // Parameter inspection changes the scene but leaves the assembly's
        // occurrence rows intact while a Tree double-click is being handled.
        const QSignalBlocker selection_signals(tree_);
        refresh_scene({},false,retain_inspection_scene);
        if(component.empty())select_container(owner_id);
    } else if(component.empty()&&!properties_dialog_&&active_sketch_id_.empty()) {
        // Rebuilding the Tree is not a new user selection. Keep the requested
        // inspector while replacing its rows, then restore the matching row.
        // Re-confirming the View would obstruct dimension hover and editing.
        const QSignalBlocker selection_signals(tree_);
        refresh_scene();
        select_container(owner_id);
    } else refresh_scene();
    if(retain_inspection_scene&&retain_inspection_scene()) {
        const auto& sketches=active_part?active_part->session.document().sketches:active_assembly->session.document().sketches;
        const auto sketch=std::ranges::find(sketches,owner_id,&sketcher::Sketch::owner_container_id);
        if(sketch!=sketches.end()&&!sketch->suppressed) {
            auto dimensions=place_sketch_mesh(*sketch,sketch->viewer_mesh()).dimensions;
            const auto path=workspace_.active_occurrence_path();
            for(auto& dimension:dimensions)dimension.reference.instance_path=path;
            // These dimensions already include the owning Body placement.
            // Only the occurrence frame remains, including a nested Assembly.
            viewer_->set_transient_point_transform(path.empty()?std::function<kernel::Vec3(const kernel::Vec3&)>{}:
                std::function<kernel::Vec3(const kernel::Vec3&)>{[this,id=workspace_.displayed_document_id(),occurrence=assembly::InstancePath::decode(path)](const auto& p) {
                    return workspace_.occurrence_point_to_scene(id,occurrence,p);
                }});
            viewer_->set_transient_dimensions(std::move(dimensions));
            sketch_inspection_in_overlay_=true;
        }
    }
    update_body_color_actions();
    if (!component.empty()) {
        for (QTreeWidgetItemIterator i(tree_);*i;++i) {
            if ((*i)->data(0,Qt::UserRole+3).toString()=="part-opening-component" &&
                (*i)->data(0,Qt::UserRole).toString().toStdString()==owner_id &&
                (*i)->data(0,Qt::UserRole+5).toString().toStdString()==component) {
                tree_->setCurrentItem(*i);
                break;
            }
        }
    }
    const auto* part=active_part;
    const auto* feature=active_feature;
    state_->setText(feature&&feature->feature_kind==document::FeatureKind::SheetForm
        ?tr("Driving FORM dimensions edit only this insertion. Reference dimensions are read-only.")
        :tr("Parametrické kóty jsou zobrazené. Dvojklikem na kótu upravíte hodnotu."));
}

bool AssemblyWorkspaceWindow::is_edge_treatment_feature(
    const std::string& owner_id) const {
    const auto* part = workspace_.open_part(workspace_.active_document_id());
    const auto* container = part == nullptr
        ? nullptr : part->session.document().find_container(owner_id);
    return container != nullptr &&
        (container->feature_kind == zima::document::FeatureKind::Fillet ||
         container->feature_kind == zima::document::FeatureKind::Chamfer);
}


} // namespace zima::app
