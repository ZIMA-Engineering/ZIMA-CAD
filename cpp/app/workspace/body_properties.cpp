#include "../external_placement_entry.hpp"
#include "workspace_internal.hpp"
#include "../tree_expansion_state.hpp"
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/body_link_operations.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/material_library.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/stable_id.hpp>

namespace zima::app {
using namespace workspace_detail;


void AssemblyWorkspaceWindow::finish_body_dialog(QDialog* dialog) {
    properties_dialog_ = dialog;
    properties_dialog_instance_path_=workspace_.active_occurrence_path();
    if (dynamic_cast<PlacementReferenceDialog*>(dialog)) bind_local_origin_selection(dialog);
    connect(dialog, &QDialog::finished, this, [this, dialog] {
        if (properties_dialog_ == dialog) {properties_dialog_ = nullptr;properties_dialog_instance_path_.clear();}
        if (construction_dimension_object_id_ == body_dialog_step_id_)
            construction_dimension_object_id_.clear();
        body_dialog_preview_.reset(); body_dialog_context_.reset(); body_dialog_step_id_.clear();
        refresh_tabs(); preserve_view_on_refresh_ = true; refresh_scene();
    });
    preserve_view_on_refresh_ = true; refresh_scene();
    dialog->show();
}

void AssemblyWorkspaceWindow::activate_first_part_body() {
    auto* part = workspace_.open_part(workspace_.active_document_id());
    if (!part) return;
    const auto& graph = part->session.document().body_history;
    for (const auto& id : graph.order()) {
        const auto* body = graph.find(id);
        if (body && !body->fem && !body->derived_copy && !body->scale && !body->link && !body->suppressed) {
            part->session.activate_body(id);
            return;
        }
    }
}

void AssemblyWorkspaceWindow::activate_body(const std::string& id,bool file_overview) {
    if (properties_dialog_) return;
    auto* part = workspace_.open_part(workspace_.active_document_id());
    if (!part) return;
    // Activation rebuilds the tree, but must not change the user's expansion choices.
    const auto expansion=capture_tree_expansion(tree_);
    const auto owner=workspace_.active_document_id();
    const bool leave_empty_mode=id.empty()&&part->session.document().body_history.active_body_id().empty()&&
        active_application_!=ApplicationMode::Modeling;
    const bool overview_changed=file_overviews_.contains(owner)!=file_overview;
    const auto& graph=part->session.document().body_history;
    const auto* target=graph.find(id);
    const bool setup=target&&target->kind()!=document::BodyKind::Material;
    if(!setup&&active_application_==ApplicationMode::Cfd&&!id.empty()&&id==graph.active_body_id()) {
        set_active_application(ApplicationMode::Modeling);
        return;
    }
    // A protected Part can be inspected like a setup. Changing the visible
    // scope must not attempt a metadata commit or create an Undo entry.
    const auto* previous=graph.find(graph.active_body_id());
    bool changed=id!=graph.active_body_id();
    try {
        if(setup||(id.empty()&&previous&&previous->kind()!=document::BodyKind::Material)||
           workspace_.part_read_only(owner)) {
            if(changed)part->session.activate_body(id);
        } else if(changed)changed=workspace::activate_part_body(workspace_,owner,id);
    } catch(const std::exception& error) {
        state_->setText(QString::fromUtf8(error.what()));
        return;
    }
    if(file_overview)file_overviews_.insert(owner);
    else file_overviews_.erase(owner);
    if(id.empty()||active_application_==ApplicationMode::Cfd)document_application_modes_[owner]=ApplicationMode::Modeling;
    if(changed||leave_empty_mode){
        viewer_->clear_selection();
        preserve_view_on_refresh_ = true; refresh_tabs(); refresh_scene();
        restore_tree_expansion(tree_,expansion);
    }else if(overview_changed) {
        update_application_actions();
        rebuild_application_toolbar();
    }
}

void AssemblyWorkspaceWindow::insert_linked_body(const QString& requested_file) {
    if(properties_dialog_)return;
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    if(!part||!part->session.document().body_history.active_body_id().empty())return;
    const auto file=requested_file.isEmpty()?open_file(this,tr("Insert Body from Part"),
        QString::fromStdString(zima::document::path_to_utf8(working_directory_)),tr("ZIMA-CAD Part (*.prtz)"),application_settings_.translations):requested_file;
    if(file.isEmpty())return;
    try {
        const auto source=workspace::read_body_link_source(workspace_,std::filesystem::u8path(file.toStdString()));
        const auto available=workspace::body_link_source_bodies(source);
        if(available.empty())throw std::invalid_argument("The selected source Body is unavailable.");
        zima::document::BodyHistory body;body.scope.id=zima::kernel::make_stable_id();
        body.name=source.document.name;body.scope.placement=zima::document::body_origin_attachment(part->session.document().document_id);
        body.link=workspace::body_link_from_source(source,available.front(),body.scope.id);
        show_body_properties({},std::move(body));
    }catch(const std::exception& error){state_->setText(tr(error.what()));}
}

void AssemblyWorkspaceWindow::show_body_properties(const std::string& id,std::optional<zima::document::BodyHistory> link_draft) {
    if (properties_dialog_) return;
    const auto document_id = workspace_.active_document_id();
    auto* part = workspace_.open_part(document_id);
    if (!part || workspace_.part_read_only(document_id) ||
        (document_id!=workspace_.displayed_document_id()&&workspace_.active_occurrence_path().empty()))return;
    auto pending = part->session.document();
    if(!id.empty() && !pending.body_history.find(id))return;
    const bool linked=link_draft.has_value()||(!id.empty()&&pending.body_history.find(id)->link.has_value());
    auto edit=linked?workspace::prepare_body_link_edit(pending,id):workspace::prepare_body_edit(pending,id,
        tr("Těleso %1").arg(pending.body_history.bodies().size()+1).toStdString());
    if(link_draft){edit.object_id=link_draft->scope.id;static_cast<void>(edit.pending.create_link(*link_draft));}
    auto graph=edit.pending;
    const auto edited=edit.object_id;
    const auto* source = graph.find(edited);
    if (!source) return;
    pending.set_body_history(graph);
    body_dialog_preview_ = pending;
    body_dialog_step_id_ = edited;
    const auto position = static_cast<std::size_t>(std::distance(graph.order().begin(), std::ranges::find(graph.order(), edited)));
    body_dialog_context_ = graph.available_before(position);
    auto* dialog = new BodyPropertiesDialog(*source, graph.active_body_id() == edited,
        [this, edit,linked](zima::document::BodyHistory value, bool active) {
            try {if(linked)static_cast<void>(workspace::commit_body_link(workspace_,kernel_,edit,std::move(value)));
                else static_cast<void>(workspace::commit_body_edit(workspace_,kernel_,edit,std::move(value),active));}
            catch(const workspace::BodyOperationError& error) {throw std::runtime_error(tr(error.what()).toStdString());}
        }, this, document_decimal_places(part->session.document()));
    if(source->kind()==document::BodyKind::Material&&!source->derived_copy&&!source->scale) {
        dialog->set_material(document::body_material(pending,{}),graph.used_by_boolean(edited),
            [this,dialog]() -> std::optional<document::MaterialData> {
                const auto& settings=application_settings_;
                const auto file=open_file(dialog,settings.text("file.select_material","Vybrat materiál"),
                    settings.resolved_paths.value("Materials"),settings.text("file.filter.material","Materiál ZIMA-CAD (*.matz)"),
                    settings.translations);
                if(file.isEmpty())return {};
                try{return document::load_material_library(std::filesystem::u8path(file.toStdString()));}
                catch(const std::exception& error){state_->setText(tr(error.what()));return {};}
            });
    }
    if(linked) {
        dialog->setObjectName("bodyLinkDialog");
        try {
            auto input=std::make_shared<workspace::BodyLinkSource>(workspace::read_body_link_source(workspace_,source->link->source_path,source->link->document_id));
            auto* form=new QFormLayout;auto* file=new QLineEdit(QString::fromStdString(zima::document::path_to_utf8(input->path)),dialog);
            file->setReadOnly(true);form->addRow(tr("Source Part"),file);
            auto* choices=new QComboBox(dialog);choices->setObjectName("bodyLinkSourceBody");
            for(const auto& candidate:workspace::body_link_source_bodies(*input)) {
                const auto* body=input->document.body_history.find(candidate);const auto* boolean=input->document.body_history.find_boolean(candidate);
                choices->addItem(QString::fromStdString(body?body->name:boolean->name),QString::fromStdString(candidate));
            }
            choices->setCurrentIndex(choices->findData(QString::fromStdString(source->link->body_id)));
            form->addRow(tr("Source Body"),choices);dialog->content_layout()->insertLayout(1,form);
            connect(choices,&QComboBox::currentIndexChanged,dialog,[this,dialog,choices,input,edited](int) {
                try {dialog->set_link_source(workspace::body_link_from_source(*input,choices->currentData().toString().toStdString(),edited));}
                catch(const std::exception& error){state_->setText(tr(error.what()));}
            });
        }catch(const std::exception& error){delete dialog;body_dialog_preview_.reset();body_dialog_context_.reset();body_dialog_step_id_.clear();state_->setText(tr(error.what()));return;}
    }
    set_primitive_reference_geometry(part->session.calculated_boundaries().empty()
        ? zima::kernel::ViewerReferenceGeometry{} : part->session.calculated_boundaries().back().mesh.original_references);
    append_reference_geometry(primitive_reference_geometry_, pending.origin_viewer_mesh().original_references);
    append_reference_geometry(primitive_reference_geometry_, pending.body_origin_reference_geometry());
    append_reference_geometry(primitive_reference_geometry_, pending.history_origin_reference_geometry_before({}));
    append_reference_geometry(primitive_reference_geometry_, pending.construction_viewer_mesh().original_references);
    append_reference_geometry(primitive_reference_geometry_, pending.sketch_placement_reference_geometry());
    dialog->set_forbidden_owner([pending,position](const std::string& id) {
        if (id==pending.document_id+":origin") return false;
        const auto* owner=pending.body_owner_for_object(id);
        if (!owner) return true;
        const auto& order=pending.body_history.order();
        return static_cast<std::size_t>(std::distance(order.begin(),std::ranges::find(order,owner->scope.id)))>=position;
    });
    primitive_reference_dialog_=dialog;
    construction_dimension_object_id_=edited;
    dialog->set_reference_request_callback([this](std::size_t index) { start_primitive_reference_selection(index); });
    dialog->set_reference_highlights_changed_callback([this,dialog] {
        viewer_->set_constraint_reference_highlights({},highlighted_reference_edge_keys(*dialog));
    });
    // Reference inputs remain fixed throughout this Body edit session. Pending
    // placement changes only the previewed Body, never its source references.
    const auto reference_index=std::make_shared<document::PlacementReferenceGeometryIndex>(primitive_reference_geometry_);
    dialog->set_reference_geometry_index(reference_index);
    const auto preview=[this,dialog,edited,reference_index](zima::document::BodyHistory value) {
        if (!body_dialog_preview_) return;
        auto& placement=value.scope.placement;
        const auto placement_geometry=select_placement_entry_geometry(*reference_index,placement.references,
            &*body_dialog_preview_,{});
        zima::kernel::Vec3 base;
        bool oriented=false;
        const bool valid=zima::document::resolve_placement(placement,placement_geometry,&base,&oriented);
        const auto constraint=zima::document::point_constraint_state(placement.references,placement_geometry,
            {placement.x,placement.y,placement.z});
        primitive_translation_dof_=constraint.remaining_dof;
        dialog->set_translation_constraint_state(constraint,{placement.x,placement.y,placement.z});
        dialog->set_rotation_constraint_state(zima::document::orientation_constraint_state(
            placement.references,placement_geometry,true,{placement.x,placement.y,placement.z}));
        dialog->set_orientation_base_rotation(base,oriented);
        dialog->set_resolved_rotation({placement.rotation_x,placement.rotation_y,placement.rotation_z},valid);
        auto graph=body_dialog_preview_->body_history;
        if (value.name.empty()) value.name=graph.find(edited)->name;
        const bool linked=value.link.has_value();
        graph.update_body(std::move(value));if(!linked)graph.activate(edited);
        body_dialog_preview_->set_body_history(std::move(graph));
        const auto active_reference=pending_primitive_reference_index_;
        preserve_view_on_refresh_=true;refresh_scene();
        if (active_reference) start_primitive_reference_selection(*active_reference);
        viewer_->set_constraint_reference_highlights({},highlighted_reference_edge_keys(*dialog));
        if(linked) {
            const auto* body=body_dialog_preview_->body_history.find(edited);
            zima::kernel::ViewerMesh wire;wire.edges=body->link->calculated->mesh.edges;
            wire=body_dialog_preview_->place_body_mesh(std::move(wire),edited);
            for(auto& edge:wire.edges)edge.overlay=true;
            viewer_->set_transient_edges(std::move(wire.edges));
        }
    };
    dialog->set_preview_callback(preview);
    connect(dialog,&QDialog::finished,this,[this,dialog] {
        if (primitive_reference_dialog_!=dialog) return;
        primitive_reference_dialog_=nullptr;set_primitive_reference_geometry({});
        pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
        tree_->setProperty("commandSelectionActive",false);
        viewer_->set_constraint_reference_highlights({},{});
        if(dialog->objectName()=="bodyLinkDialog")viewer_->set_transient_edges({});
    });
    finish_body_dialog(dialog);
    preview(dialog->pending_value());
    const auto first = dialog->first_empty_position_index();
    if (first < 3) start_primitive_reference_selection(first, true);
    else set_primitive_properties_dimension_selection();
}

void AssemblyWorkspaceWindow::show_body_boolean_properties(const std::string& id) {
    if (properties_dialog_) return;
    const auto document_id = workspace_.active_document_id();
    auto* part = workspace_.open_part(document_id);
    if (!part || workspace_.part_read_only(document_id) ||
        (document_id!=workspace_.displayed_document_id()&&workspace_.active_occurrence_path().empty()))return;
    auto pending = part->session.document();
    auto graph = pending.body_history;
    const auto boundary = id.empty() ? graph.insertion_cursor() : static_cast<std::size_t>(
        std::distance(graph.order().begin(), std::ranges::find(graph.order(), id)));
    auto available = graph.boolean_inputs_before(boundary);
    if (available.size() < 2) { state_->setText(tr("Boolean potřebuje dva dostupné výsledky těles.")); return; }
    if(!id.empty() && !pending.body_history.find_boolean(id))return;
    const auto edit=workspace::prepare_body_boolean_edit(pending,id,tr("Boolean").toStdString(),zima::kernel::BodyCombination::Subtract,
        available[0],available[1]);
    graph=edit.pending;
    const auto edited=edit.object_id;
    const auto* initial = graph.find_boolean(edited);
    if (!initial) return;
    std::vector<std::pair<std::string,std::string>> inputs;
    for (const auto& input : available) inputs.emplace_back(input,
        graph.find(input) ? graph.find(input)->name : graph.find_boolean(input)->name);
    pending.set_body_history(graph);
    body_dialog_preview_ = pending; body_dialog_step_id_ = edited; body_dialog_context_ = available;
    auto* dialog = new BodyBooleanPropertiesDialog(*initial, inputs,
        [this, edit](zima::document::BodyBoolean value) {
            try {static_cast<void>(workspace::commit_body_boolean_edit(workspace_,kernel_,edit,std::move(value)));}
            catch(const workspace::BodyOperationError& error) {throw std::runtime_error(tr(error.what()).toStdString());}
        }, this);
    finish_body_dialog(dialog);
}

} // namespace zima::app
