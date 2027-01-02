#include <zima/workspace/component_properties.hpp>
#include "workspace_internal.hpp"
#include "../frame_regeneration.hpp"
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/local_component_copy.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/document/file_path.hpp>
#include "../file_dialog.hpp"
#include "../general_surface_dialog.hpp"
#include "../loft_dialog.hpp"
#include "../sheet_from_body_dialog.hpp"
#include "../assembly_activation_scene.hpp"
#include "../assembly_visibility_action.hpp"
#include "../activation_action.hpp"
#include "../component_source_file.hpp"
#include <zima/workspace/family_operations.hpp>
#include <zima/document/sheet_from_body.hpp>
#include <QDir>
#include <QScopedValueRollback>
#include <QFile>
#include <zima/workspace/native_documents.hpp>

namespace zima::app {
using namespace workspace_detail;

bool AssemblyWorkspaceWindow::enter_property_context(const std::string& id) {
    if(id.empty()||properties_dialog_||!active_sketch_id_.empty())return true;
    const auto part_id=workspace_.active_document_id();
    const auto* part=workspace_.open_part(part_id);
    if(!part)return true;
    const auto context=workspace::property_context(part->session.document(),id);
    if(!context||(context->top==workspace_.displayed_document_id()&&
                 context->occurrence==workspace_.active_occurrence_path()))return true;
    // Missing or conflicting context leaves the local definition available for
    // repair. Never substitute another instance simply because its file matches.
    try {
        const auto path=assembly::InstancePath::decode(context->occurrence);
        const auto matches=[&](const assembly::AssemblyDocument& doc) {
            if(doc.document_id!=context->top||path.occurrence_ids.empty())return false;
            const auto address=workspace::resolve_document_occurrence(doc,path);
            if(!address||address->source_document_id!=part_id)return false;
            const auto* item=doc.find_occurrence(path.occurrence_ids.front());
            if(!item||item->suppressed)return false;
            auto* children=&item->nested_snapshot;
            for(std::size_t i=1;i<path.occurrence_ids.size();++i) {
                const auto found=std::ranges::find(*children,path.occurrence_ids[i],&assembly::OccurrenceSnapshot::occurrence_id);
                if(found==children->end()||found->manually_suppressed||found->dependency_suppressed)return false;
                children=&found->children;
            }
            return true;
        };
        if(auto* top=workspace_.open_assembly(context->top)) {
            if(!matches(top->session.document())||workspace_.derived_source_path(context->top,path)!=path)return true;
            if(context->top!=workspace_.displayed_document_id()){
                remember_document_camera();
                top->background_import_source=false;
                workspace_.activate(context->top);
                workspace_.display_top_level(context->top);
                finish_document_switch(false);
            }
        }else {
            // Only the context ID is persisted. Probe nearby native headers on
            // explicit Properties. Nested snapshots require the source Assembly.
            const auto directory=part->path.parent_path();
            const auto working=working_directory_;
            QString candidate;
            run_background_task([&]{
                QSet<QString> files;
                for(const auto& folder:{directory,directory.parent_path(),working}){
                    if(folder.empty()||folder==folder.root_path())continue;
                    QDir dir(QString::fromStdString(document::path_to_utf8(folder)));
                    for(const auto& file:dir.entryInfoList({"*.asmz"},QDir::Files|QDir::NoSymLinks)){
                        if(files.contains(file.absoluteFilePath()))continue;
                        files.insert(file.absoluteFilePath());
                        QFile input(file.absoluteFilePath());
                        if(!input.open(QIODevice::ReadOnly))continue;
                        const auto key=QByteArray::fromStdString(context->top);
                        bool hit=input.read(8192).contains(key);
                        if(!hit&&input.size()>8192&&input.seek(input.size()-8192))
                            hit=input.read(8192).contains(key);
                        if(!hit)continue;
                        try {
                            auto doc=assembly::AssemblyDocument::load(std::filesystem::u8path(file.absoluteFilePath().toStdString()),{},false);
                            if(doc.document_id!=context->top)continue;
                            // Inspect only the definitions on the requested branch.
                            // The normal Open below owns loading the actual scene.
                            bool valid=true;
                            for(std::size_t depth=0;depth<path.occurrence_ids.size();++depth) {
                                const auto* node=doc.find_occurrence(path.occurrence_ids[depth]);
                                if(!node||node->suppressed){valid=false;break;}
                                if(depth+1==path.occurrence_ids.size()){
                                    valid=node->source_document_id==part_id;
                                    break;
                                }
                                if(node->source_kind!=assembly::ComponentSourceKind::Assembly){valid=false;break;}
                                const auto next_id=node->source_document_id;
                                const auto next=doc.native_source_path.parent_path()/node->source_path;
                                doc=assembly::AssemblyDocument::load(next,{},false);
                                if(doc.document_id!=next_id){valid=false;break;}
                            }
                            if(!valid)continue;
                            if(!candidate.isEmpty()){candidate.clear();return;}
                            candidate=file.absoluteFilePath();
                        }catch(const std::exception&){continue;}
                    }
                }
            });
            if(workspace_.active_document_id()!=part_id)return false;
            if(candidate.isEmpty())return true;
            if(!open_document_path(candidate)||workspace_.displayed_document_id()!=context->top)
                return workspace_.active_document_id()==part_id;
            const auto* loaded=workspace_.open_assembly(context->top);
            if(!loaded||!matches(loaded->session.document())||workspace_.derived_source_path(context->top,path)!=path)return false;
        }
        return activate_occurrence_for_test(context->occurrence)&&workspace_.active_document_id()==part_id;
    }catch(const std::exception&){return workspace_.active_document_id()==part_id;}
}

void AssemblyWorkspaceWindow::show_tree_item_properties(QTreeWidgetItem* item) {
    if(item&&item->data(0,Qt::UserRole+3)=="tolerance-study"){show_tolerance(item->data(0,Qt::UserRole).toString().toStdString());return;}
    if(workspace_.part_read_only(workspace_.active_document_id())) {
        const auto role=item?item->data(0,Qt::UserRole+3).toString():QString{};
        if(!role.startsWith("body-properties")&&role!="document-measurement")return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="assembly-frame") {
        if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&
           item->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path())
            show_frame_layout(item->data(0,Qt::UserRole).toString().toStdString());
        return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="assembly-weld") {
        if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&
           item->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path())
            show_assembly_weld_properties(item->data(0,Qt::UserRole).toString().toStdString());
        return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="assembly-fem") {
        if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&item->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path())
            show_assembly_fem_properties(item->data(0,Qt::UserRole).toString().toStdString());
        return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="assembly-render") {
        if(item->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&
            item->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path())
            show_render_body_properties(item->data(0,Qt::UserRole).toString().toStdString());
        return;
    }
    if(item&&(item->data(0,Qt::UserRole+3)=="assembly-model-group"||
              item->data(0,Qt::UserRole+3)=="assembly-mechanisms-group"))return;
    if(item&&item->data(0,Qt::UserRole+3)=="cam-setup"){show_cam_body_properties(item->data(0,Qt::UserRole).toString().toStdString());return;}
    if(active_cam_body()&&item&&item->data(0,Qt::UserRole+3)!="part-body")return;
    if(item&&item->data(0,Qt::UserRole+3)=="render-object") {
        const auto id=item->data(0,Qt::UserRole).toString().toStdString();
        if(const auto* object=active_render_object(id))show_render_object_properties(object->kind,id);return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="render-sources") {
        show_render_body_properties(item->data(0,Qt::UserRole).toString().toStdString());return;
    }
    if(active_render_body()&&item&&item->data(0,Qt::UserRole+3)!="part-body")return;
    if(item&&item->data(0,Qt::UserRole+3)=="fem-condition") {
        const auto id=item->data(0,Qt::UserRole).toString().toStdString();
        if(const auto* condition=active_fem_condition(id))show_fem_condition_properties(condition->kind,id);return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="fem-source") {
        show_fem_body_properties(item->data(0,Qt::UserRole).toString().toStdString());return;
    }
    if(active_fem_body()&&item&&item->data(0,Qt::UserRole+3)!="part-body")return;
    if(item&&item->data(0,Qt::UserRole+3)=="loft-sketch") {
        const auto stage=item->data(0,Qt::UserRole+6).toUInt();
        show_loft_properties(item->data(0,Qt::UserRole).toString().toStdString());
        if(auto* dialog=dynamic_cast<LoftDialog*>(properties_dialog_))dialog->edit_sketch_properties(stage);
        return;
    }
    if(item&&(item->data(0,Qt::UserRole+3)=="curve3d-point"||item->data(0,Qt::UserRole+3)=="construction-origin")) {
        const bool editing_point=item->data(0,Qt::UserRole+3)=="curve3d-point";
        const auto selected_id=item->data(0,Qt::UserRole).toString().toStdString();
        for(auto* ancestor=item->parent();ancestor;ancestor=ancestor->parent()) {
            if(ancestor->data(0,Qt::UserRole+3)=="loft-sketch") {show_tree_item_properties(ancestor);return;}
            if(ancestor->data(0,Qt::UserRole+3)!="general-surface-boundary")continue;
            const auto stage=ancestor->data(0,Qt::UserRole+6).toUInt();
            show_sweep_properties(zima::document::FeatureKind::GeneralSurface,ancestor->data(0,Qt::UserRole).toString().toStdString());
            if(auto* parent=dynamic_cast<GeneralSurfaceDialog*>(properties_dialog_)) {
                const auto& curve=parent->pending.general_surface.boundaries.at(stage).curve;
                if(!curve){parent->edit_sketch_properties(stage);return;}
                std::optional<std::size_t> point_index;
                if(editing_point) {
                    for(std::size_t i=0;i<curve->curve_points.size();++i)if(curve->curve_points[i].id==selected_id)point_index=i;
                }
                parent->edit_curve(stage);
                if(point_index)if(auto* dialog=dynamic_cast<ConstructionPropertiesDialog*>(properties_dialog_))show_curve_point_properties(dialog,*point_index);
            }
            return;
        }
    }
    if(item&&item->data(0,Qt::UserRole+3)=="general-surface-boundary") {
        const auto stage=item->data(0,Qt::UserRole+6).toUInt();
        show_sweep_properties(zima::document::FeatureKind::GeneralSurface,item->data(0,Qt::UserRole).toString().toStdString());
        if(auto* dialog=dynamic_cast<GeneralSurfaceDialog*>(properties_dialog_)) {
            if(dialog->pending.general_surface.boundaries.at(stage).curve)dialog->edit_curve(stage);else dialog->edit_sketch_properties(stage);
        }
        return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="feature-operation") {
        const int side=item->data(0,Qt::UserRole+5).toInt();
        show_tree_item_properties(item->parent());
        if(properties_dialog_)if(auto* mode=properties_dialog_->findChild<QComboBox*>(QString("featureSideMode%1").arg(side)))mode->setFocus();
        return;
    }
    if(item&&item->data(0,Qt::UserRole+3).toString().startsWith("body-properties")) {
        const auto role=item->data(0,Qt::UserRole+3)=="body-properties-origin"?Qt::UserRole+5:Qt::UserRole;
        show_mass_properties(item->data(0,role).toString().toStdString());return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="document-measurement"){show_measurement(item->data(0,Qt::UserRole).toString().toStdString());return;}
    if(item&&item->data(0,Qt::UserRole+3)=="document-section"){if(section_tree_editable(item))show_section_properties(item->data(0,Qt::UserRole).toString().toStdString());return;}
    if(item && (item->data(0,Qt::UserRole+3).toString()=="sketch-symbol"||item->data(0,Qt::UserRole+3).toString()=="model-symbol")) {
        show_symbol_properties(item->data(0,Qt::UserRole).toString().toStdString());return;
    }
    if(item && item->data(0,Qt::UserRole+3).toString()=="template-image") {
        show_template_image_properties(item->data(0,Qt::UserRole).toString().toStdString());return;
    }
    if(item && item->data(0,Qt::UserRole+3).toString()=="template-repeat-region") {
        show_template_region_properties(item->data(0,Qt::UserRole).toString().toStdString());return;
    }
    if(item&&item->data(0,Qt::UserRole+3).toString()=="part-sweep2d-sketch"){
        const auto stage=item->data(0,Qt::UserRole+6).toUInt();
        show_sweep2d_properties(item->data(0,Qt::UserRole).toString().toStdString());
        if(auto* dialog=dynamic_cast<Sweep2DDialog*>(properties_dialog_))dialog->edit_sketch(stage);
        return;
    }
    if(item&&item->data(0,Qt::UserRole+3)=="construction-origin"){
        if(const auto* part=workspace_.open_part(workspace_.active_document_id()))for(const auto& feature:part->session.document().history)
            if(feature.feature_kind==zima::document::FeatureKind::SheetTransition&&feature.sheet_transition.end_origin_id==item->data(0,Qt::UserRole).toString().toStdString()){
                show_sheet_transition_properties(feature.id);return;
            }
    }
    if(item&&item->data(0,Qt::UserRole+3)=="part-transition-sketch"){
        const auto stage=item->data(0,Qt::UserRole+6).toUInt();
        show_sheet_transition_properties(item->data(0,Qt::UserRole).toString().toStdString());
        if(auto* dialog=dynamic_cast<SweepPlacementDialog*>(properties_dialog_))dialog->edit_sketch(stage);
        return;
    }
    if(item&&item->data(0,Qt::UserRole+3).toString()=="part-helical-sketch"){
        const auto stage=item->data(0,Qt::UserRole+6).toUInt();
        show_helical_sweep_properties(item->data(0,Qt::UserRole).toString().toStdString());
        if(auto* dialog=dynamic_cast<HelicalSweepDialog*>(properties_dialog_))dialog->edit_sketch(stage);
        return;
    }

    if (item == nullptr) return;
    const auto kind = item->data(0, Qt::UserRole + 3).toString();
    const auto id = item->data(0, Qt::UserRole).toString().toStdString();
    if(kind==QStringLiteral("part-container"))
        if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
            const auto& document=part->session.document();
            if(const auto* parent=zima::document::sheet_from_body_rip_owner(document,id)) {
                const auto sketch=std::ranges::find(document.sketches,id,&sketcher::Sketch::owner_container_id);
                const auto selected=std::ranges::find(parent->sheet_from_body.rip_sketches,sketch->id);
                const auto row=static_cast<int>(selected-parent->sheet_from_body.rip_sketches.begin());
                show_sheet_from_body(parent->id);
                if(auto* dialog=dynamic_cast<SheetFromBodyDialog*>(properties_dialog_);dialog&&dialog->edit_rip)dialog->edit_rip(row);
                return;
            }
            if(const auto* container=document.find_container(id);container) {
                if(container->feature_kind==zima::document::FeatureKind::SheetFromBody) {
                    show_sheet_from_body(id);return;
                }
                if(document.sheet_from_body_child_bound(id)||!container->sheet_profile_binding.parent_id.empty())return;
            }
        }
    if(kind=="mirror-source"){show_derived_source(id,true);return;}
    if(kind=="part-occurrence"||kind=="assembly-occurrence") {
        const auto* owner=workspace_.open_assembly(item->data(0,Qt::UserRole+4).toString().toStdString());
        const auto* occurrence=owner?owner->session.document().find_occurrence(id):nullptr;
        if(occurrence&&occurrence->derived_copy&&owner->session.document().document_id==workspace_.active_document_id()) {
            show_derived_copy_properties(id);return;
        }
    }
    if (kind == "part-body") {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* body=part?part->session.document().body_history.find(id):nullptr;
        if(body&&body->cam)show_cam_body_properties(id);
        else if(active_cam_body())return;
        else if(body&&body->render)show_render_body_properties(id);
        else if(active_render_body())return;
        else if(body&&body->fem)show_fem_body_properties(id);
        else if(active_fem_body())return;
        else if(body&&!body->copy_source_id.empty())show_body_scale_properties(id,true);
        else if(body&&body->scale)show_body_scale_properties(id);
        else if(body&&body->derived_copy)show_derived_copy_properties(id);else show_body_properties(id);return;
    }
    if (kind == "part-body-boolean") { show_body_boolean_properties(id); return; }

    const auto instance_path =
        item->data(0, Qt::UserRole + 1).toString().toStdString();
    if (kind == QStringLiteral("part-container") ||
        kind == QStringLiteral("part-hole-component") ||
        kind == QStringLiteral("part-opening-component") ||
        kind == QStringLiteral("part-treatment-component") ||
        kind == QStringLiteral("part-construction") ||
        kind == QStringLiteral("assembly-construction") ||
        kind == QStringLiteral("part-sketch") ||
        kind == QStringLiteral("assembly-sketch") ||
        kind == QStringLiteral("assembly-cut") ||
        kind == QStringLiteral("assembly-sketch-container")) {
        construction_dimension_object_id_ = id;
        // These commands publish their rollback scene and dimensions below.
        // A full-result scene immediately before that is never consumed.
        bool command_preview_follows=false;
        if((kind=="assembly-sketch-container"||kind=="assembly-sketch")&&!properties_dialog_&&active_sketch_id_.empty())
            if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id()))
                command_preview_follows=std::ranges::any_of(assembly->session.document().sketches,[&](const auto& sketch) {
                    return (sketch.id==id||sketch.owner_container_id==id)&&
                        assembly->session.document().find_sketch_container(sketch.owner_container_id);
                });
        if(kind==QStringLiteral("part-container")&&!properties_dialog_&&active_sketch_id_.empty())
            if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
                if(const auto* feature=part->session.document().find_container(id))
                    command_preview_follows=(feature->feature_kind==document::FeatureKind::Sketch||
                        feature->feature_kind==document::FeatureKind::Sweep2D||
                        feature->feature_kind==document::FeatureKind::HelicalSweep||
                        feature->feature_kind==document::FeatureKind::Loft||
                        feature->feature_kind==document::FeatureKind::Sweep3D||
                        feature->feature_kind==document::FeatureKind::Feature||
                        feature->feature_kind==document::FeatureKind::Extrusion||
                        feature->feature_kind==document::FeatureKind::Revolution||
                        feature->feature_kind==document::FeatureKind::BoundarySurface||
                        feature->feature_kind==document::FeatureKind::GeneralSurface||
                        feature->feature_kind==document::FeatureKind::SurfaceSewing||
                        feature->feature_kind==document::FeatureKind::SurfaceThicken||
                        feature->feature_kind==document::FeatureKind::SurfaceTrim||
                        feature->feature_kind==document::FeatureKind::SurfaceIntersection||
                        feature->feature_kind==document::FeatureKind::Fillet||
                        feature->feature_kind==document::FeatureKind::Chamfer||
                        feature->feature_kind==document::FeatureKind::Shell||
                        feature->feature_kind==document::FeatureKind::DrillPoint)&&
                        part->session.document().history_index(id).has_value()&&
                        resolve_active_occurrence(part->session.document().document_id).has_value();
        if(kind==QStringLiteral("part-construction")&&!properties_dialog_&&active_sketch_id_.empty())
            if(const auto* part=workspace_.open_part(workspace_.active_document_id()))
                if(const auto* curve=part->session.document().find_construction(id))
                    command_preview_follows=curve->kind==document::ConstructionKind::Curve3D&&
                        !curve->suppressed&&curve->parent_construction_id.empty();
        if(kind==QStringLiteral("assembly-construction")&&!properties_dialog_&&active_sketch_id_.empty())
            if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id()))
                if(const auto* object=assembly->session.document().find_construction(id))
                    command_preview_follows=object->kind!=document::ConstructionKind::Curve3D&&
                        object->reference_valid&&!object->suppressed&&object->parent_construction_id.empty();
        if(kind==QStringLiteral("assembly-cut")&&!properties_dialog_&&active_sketch_id_.empty())
            if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id()))
                if(const auto* cut=assembly->session.document().find_cut(id))
                    command_preview_follows=cut->definition.feature_kind==document::FeatureKind::Feature&&
                        (!cut->input_component_bodies.empty()||assembly->session.document().components.empty());
        if(!command_preview_follows){preserve_view_on_refresh_ = true;refresh_scene();}
    }
    if (kind == QStringLiteral("part-container") ||
        kind == QStringLiteral("part-hole-component") ||
        kind == QStringLiteral("part-opening-component") ||
        kind == QStringLiteral("part-treatment-component")) {
        const auto* part = workspace_.open_part(workspace_.active_document_id());
        const auto* container = part == nullptr
            ? nullptr : part->session.document().find_container(id);
        if (container != nullptr && container->feature_kind ==
                zima::document::FeatureKind::Sketch) {
            const auto sketch = std::find_if(
                part->session.document().sketches.begin(),
                part->session.document().sketches.end(),
                [&](const auto& value) {
                    return value.owner_container_id == container->id;
                });
            if (sketch != part->session.document().sketches.end()) {
                show_sketch_properties(sketch->id);
            }
        } else if(container&&container->feature_kind==zima::document::FeatureKind::DerivedCopy) {
            show_derived_copy_properties(id);
        } else if (container != nullptr) {
            show_primitive_properties(container->feature_kind, id);
        }
    } else if (kind == QStringLiteral("assembly-sketch-container")) {
        if (const auto* assembly = workspace_.open_assembly(workspace_.active_document_id())) {
            const auto& sketches = assembly->session.document().sketches;
            const auto sketch = std::ranges::find(sketches, id, &zima::sketcher::Sketch::owner_container_id);
            if (sketch != sketches.end()) show_sketch_properties(sketch->id);
        }
    } else if (kind == QStringLiteral("assembly-cut")) {
        const auto* assembly =
            workspace_.open_assembly(workspace_.active_document_id());
        const auto* cut = assembly == nullptr
            ? nullptr : assembly->session.document().find_cut(id);
        if (cut != nullptr) show_primitive_properties(cut->definition.feature_kind, id);
    } else if (kind == QStringLiteral("part-construction") ||
               kind == QStringLiteral("assembly-construction")) {
        const auto* part = workspace_.open_part(workspace_.active_document_id());
        const auto* assembly =
            workspace_.open_assembly(workspace_.active_document_id());
        const auto* object = part != nullptr
            ? part->session.document().find_construction(id)
            : assembly != nullptr
                ? assembly->session.document().find_construction(id) : nullptr;
        if (object != nullptr) show_construction_properties(object->kind, id);
    } else if (kind == QStringLiteral("curve3d-point")) {
        auto* part = workspace_.open_part(workspace_.active_document_id());
        const auto parent_id =
            item->data(0, Qt::UserRole + 4).toString().toStdString();
        const auto* curve = part == nullptr
            ? nullptr : part->session.document().find_construction(parent_id);
        if (curve != nullptr &&
            (curve->kind == zima::document::ConstructionKind::Curve3D)) {
            const auto found = std::find_if(
                curve->curve_points.begin(), curve->curve_points.end(),
                [&id](const auto& point) { return point.id == id; });
            if (found != curve->curve_points.end()) {
                const auto index = static_cast<std::size_t>(
                    std::distance(curve->curve_points.begin(), found));
                show_construction_properties(curve->kind, parent_id);
                if (auto* dialog = dynamic_cast<ConstructionPropertiesDialog*>(
                        properties_dialog_)) {
                    show_curve_point_properties(dialog, index);
                }
            }
        }
    } else if (kind == QStringLiteral("part-sketch") ||
               kind == QStringLiteral("assembly-sketch")) {
        show_sketch_properties(id);
    } else if (kind == QStringLiteral("part-sketch-dimension")) {
        show_sketch_dimension_properties(
            item->data(0, Qt::UserRole + 4).toString().toStdString(), id);
    } else if (!instance_path.empty()) {
        show_component_properties(instance_path);
    }
}

bool AssemblyWorkspaceWindow::activate_occurrence_for_test(const std::string& selected_path) {
    if(properties_dialog_||!active_sketch_id_.empty()) {
        std::fprintf(stderr,"Occurrence activation blocked by an editing session: dialog=%d sketch=%s\n",
            properties_dialog_!=nullptr,active_sketch_id_.c_str());
        return false;
    }
    try {
        ui::OperationActivity::Scope activity(operation_activity_,tr("Activating component…"),nullptr,
            viewer_->mesh().triangles.size()>300000?ui::OperationActivity::Presentation::Immediate:ui::OperationActivity::Presentation::Deferred);
        const bool native_dimensions_only=construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_);
        auto retain=native_dimensions_only&&visible_local_origin_ids_.empty()&&!construction_parameter_preview_
            ?retain_activation_material(workspace_,*viewer_):std::function<bool()>{};
        const auto opened=zima::workspace::activate_component_source(workspace_,workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(selected_path),[](auto task){run_background_task(std::move(task));});
        // Activation needs a writable document, but only an explicit Open
        // promotes a background source to a tab. Leave existing tabs alone.
        if(opened.opened) {
            if(auto* part=workspace_.open_part(opened.document_id))part->background_import_source=true;
            else if(auto* assembly=workspace_.open_assembly(opened.document_id))assembly->background_import_source=true;
        }
        active_sketch_id_.clear();selected_sketch_id_.clear();
        active_application_=workspace_.open_assembly(opened.document_id)?ApplicationMode::Assembly:ApplicationMode::Modeling;
        preserve_view_on_refresh_=true;
        const auto path=opened.source_instance_path;
        if(retain&&!activation_uses_published_material(workspace_,path))retain={};
        refresh_tabs();
        refresh_scene({},true,retain?std::function<bool()>{[this,retain,path] {
            if(!retain()||!activation_uses_published_material(workspace_,path))return false;
            kernel::ViewerMesh origins;
            if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
                if(!part->session.document().body_properties.empty())return false;
                origins=active_part_origins(part->session.document());
                const auto top=workspace_.displayed_document_id();
                const auto transform=[&](auto point){return workspace_.occurrence_point_to_scene(top,path,point);};
                const auto encoded=path.encoded();
                for(auto& edge:origins.edges) {
                    for(auto& point:edge.points)point=transform(point);
                    edge.reference.instance_path=encoded;
                }
                for(auto& point:origins.points){point.position=transform(point.position);point.reference.instance_path=encoded;}
                for(auto& axis:origins.axes) {
                    axis.point=transform(axis.point);
                    axis.direction=workspace_.occurrence_direction_to_scene(top,path,axis.direction);
                    axis.reference.instance_path=encoded;
                }
            }
            viewer_->set_document_origin_context(std::move(origins));
            return true;
        }}:std::function<bool()>{});return true;
    }catch(const std::exception& error){
        std::fprintf(stderr,"Occurrence activation failed for %s: %s\n",selected_path.c_str(),error.what());
        return false;
    }
}

void AssemblyWorkspaceWindow::deactivate_active_occurrence_for_test() {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    // Persisted placement rows from passive components remain in the ordinary
    // packet. The shared visibility filter updates them without new geometry.
    const bool native_dimensions_only=construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_);
    auto retain=native_dimensions_only&&visible_local_origin_ids_.empty()&&!construction_parameter_preview_
        ?retain_activation_material(workspace_,*viewer_):std::function<bool()>{};
    ui::OperationActivity::Scope activity(operation_activity_,tr("Returning to assembly…"),nullptr,
        viewer_->mesh().triangles.size()>300000?ui::OperationActivity::Presentation::Immediate:ui::OperationActivity::Presentation::Deferred);
    const auto inputs=viewer_->property("synchronizedAssemblyInputs").value<std::shared_ptr<SynchronizedAssemblyInputs>>();
    const bool unchanged=retain&&inputs&&inputs->top==workspace_.displayed_document_id()&&
        inputs->active==workspace_.active_occurrence_path()&&inputs->sources==assembly_scene_sources(workspace_);
    if(!zima::workspace::deactivate_component_source(workspace_))return;
    viewer_->setProperty("synchronizedAssemblyInputs",{});
    QScopedValueRollback navigation(cached_document_navigation_,cached_document_navigation_||unchanged);
    active_sketch_id_.clear();selected_sketch_id_.clear();active_application_=ApplicationMode::Assembly;
    preserve_view_on_refresh_=true;
    refresh_tabs();refresh_scene({},true,retain?std::function<bool()>{[this,retain] {
        if(!retain())return false;
        viewer_->set_document_origin_context({});return true;
    }}:std::function<bool()>{});
}

bool AssemblyWorkspaceWindow::open_component_source(const std::string& instance_path) {
    if (properties_dialog_ || !active_sketch_id_.empty()) return false;
    remember_document_camera();
    const auto top = workspace_.displayed_document_id();bool reading=false;
    try {
        const auto opened=zima::workspace::open_component_source(workspace_,top,zima::assembly::InstancePath::decode(instance_path),
            [](auto task){run_background_task(std::move(task));},[this,&reading](const auto& path){
                reading=true;begin_status_operation(tr("Otevírám %1…").arg(QString::fromStdString(zima::document::path_to_utf8(path.filename()))));
            });
        workspace_.activate(opened.document_id);workspace_.display_top_level(opened.document_id);
        viewer_->clear_selection();finish_document_switch(true);
        if(reading)finish_status_operation(tr("Otevřeno: %1").arg(QString::fromStdString(zima::document::path_to_utf8(opened.path.filename()))));
        return true;
    }catch(const std::exception& error) {
        const auto message=tr(error.what());if(reading)finish_status_operation(message,false);else state_->setText(message);
        return false;
    }
}

void AssemblyWorkspaceWindow::add_component_rename_action(QMenu& menu,const std::string& instance_path) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    auto* rename=menu.addAction(resource_icon("rename"),tr("Přejmenovat…"));rename->setObjectName("renameComponentSourceAction");
    connect(rename,&QAction::triggered,this,[this,instance_path]{
        try {
            const auto opened=zima::workspace::open_component_source(workspace_,workspace_.displayed_document_id(),
                zima::assembly::InstancePath::decode(instance_path),[](auto task){run_background_task(std::move(task));});
            refresh_tabs();rename_document_file(opened.document_id);
        }catch(const std::exception& error){state_->setText(tr(error.what()));}
    });
}

bool AssemblyWorkspaceWindow::delete_selected_components() {
    const auto paths=selected_component_paths();
    if(paths.empty())return false;
    if(QMessageBox::question(this,tr("Odstranit objekty"),
            paths.size()==1?tr("Opravdu chcete komponentu ze sestavy odstranit?"):
                tr("Opravdu chcete odstranit všech %1 vybraných objektů?").arg(paths.size()),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return true;
    try {
        ui::OperationActivity::Scope activity(operation_activity_,tr("Odstranit objekty"),nullptr,
            ui::OperationActivity::Presentation::Immediate);
        const auto owner=workspace_.active_document_id();
        const auto* before=workspace_.open_assembly(owner);
        if(!before)return true;
        const auto identity=before->runtime_identity;
        const auto generation=before->session.data_generation();
        std::vector<std::string> ids;
        for(const auto& path:paths)ids.push_back(assembly::InstancePath::decode(path).occurrence_ids.back());
        auto next=run_background_task([sources=workspace_,owner,ids] {
            kernel::OcctKernel kernel;
            return workspace::prepare_component_removal(sources,kernel,owner,ids);
        },viewer_);
        auto* current=workspace_.open_assembly(owner);
        if(!current||current->runtime_identity!=identity||current->session.data_generation()!=generation)
            throw std::runtime_error("The Assembly changed while removing a component. Repeat the operation.");
        current->session.commit(std::move(next));
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    }catch(const std::exception& error){QMessageBox::warning(this,tr("Komponentu nelze odstranit"),tr(error.what()));}
    return true;
}

bool AssemblyWorkspaceWindow::show_empty_assembly_context_menu() {
    if(active_application_!=ApplicationMode::Assembly||properties_dialog_||!active_sketch_id_.empty()||
       !measurement_dialog_.isNull()||!section_dialog_.isNull()||!workspace_.open_assembly(workspace_.active_document_id()))return false;
    const auto owner=workspace_.active_document_id();
    const auto occurrence=workspace_.active_occurrence_path();
    QMenu menu(this);
    menu.setObjectName("assemblyBackgroundMenu");
    auto* paste=menu.addAction(resource_icon("file-copy"),tr("Paste"));
    paste->setObjectName("pasteComponentAction");
    paste->setEnabled(insert_action_->isEnabled()&&copied_component_&&copied_component_->source_id!=owner);
    menu.addAction(insert_action_);
    menu.addSeparator();
    add_assembly_show_all_action(menu,workspace_,workspace_.displayed_document_id(),
        assembly::InstancePath::decode(occurrence),[this] {
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        });
    menu.addAction(fit_view_action_);
    menu.addAction(regenerate_action_);
    if(menu.exec(viewer_->mapToGlobal(viewer_->last_pointer_position()))!=paste||!copied_component_)return true;
    const auto [source,file]=*copied_component_;
    try {
        // Keep the live source authoritative, including unsaved edits. When
        // the source tab has closed, never substitute a different file or
        // silently insert a generic document instead of its Family member.
        if(!workspace_.find(source)) {
            if(file.empty())throw std::invalid_argument("The selected component has no available native source file.");
            const auto parent=source.substr(0,source.find(":family:"));
            if(!workspace_.find(parent))open_component_source_file(workspace_,file,parent);
            if(source!=parent&&!workspace_.find(source)) {
                if(workspace_.open_part(parent)) {
                    std::vector<kernel::BodyResult> cache;
                    auto member=workspace::read_family_part(&workspace_,file,source,cache);
                    workspace_.add_part(std::move(member),std::move(cache),file);
                    workspace_.open_part(source)->background_import_source=true;
                } else {
                    workspace_.add_assembly(workspace::read_family_assembly(&workspace_,file,source),file);
                    workspace_.open_assembly(source)->background_import_source=true;
                }
            }
        }
        if(!properties_dialog_&&active_sketch_id_.empty()&&workspace_.active_document_id()==owner&&
           workspace_.active_occurrence_path()==occurrence)choose_component_variant(source);
    } catch(const std::exception& error) {
        QMessageBox::warning(this,tr("Vložení selhalo"),tr(error.what()));
    }
    return true;
}

void AssemblyWorkspaceWindow::show_component_context_menu(
    const std::string& instance_path, const QPoint& global_position) {
    const auto paths=selected_component_paths();
    if(paths.size()>1&&std::ranges::find(paths,instance_path)!=paths.end()) {
        QMenu menu(this);menu.setObjectName("componentSelectionMenu");
        add_feature_group_action(menu,tree_->currentItem());
        update_body_color_actions();menu.addAction(custom_body_color_action_);
        auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
        remove->setObjectName("removeComponentAction");
        if(menu.exec(global_position)==remove)delete_selected_components();
        return;
    }
    std::optional<zima::workspace::OccurrenceAddress> address;
    try {
        address = workspace_.resolve_occurrence(
            workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(instance_path));
    } catch (const std::invalid_argument&) {
        return;
    }
    if (!address) return;
    auto* assembly = workspace_.open_assembly(address->owner_assembly_document_id);
    if(properties_dialog_!=nullptr)return;
    const auto selected_path=zima::assembly::InstancePath::decode(instance_path);
    const auto select_parent_occurrence = [this, selected_path] {
        auto parent = selected_path;
        if (parent.occurrence_ids.empty()) return;
        parent.occurrence_ids.pop_back();
        select_occurrence(parent.encoded());
        if (parent.occurrence_ids.empty()) viewer_->confirm_result_body();
        else viewer_->confirm_occurrence(parent.encoded());
    };
    const auto selected_parent=selected_path.parent();
    const bool copied_context=selected_parent&&workspace_.derived_source_path(workspace_.displayed_document_id(),*selected_parent)!=*selected_parent;
    const bool is_active_occurrence =
        workspace_.active_document_id() == address->source_document_id &&
        workspace_.active_occurrence_path() == instance_path;
    const auto add_parameters=[&](QMenu& menu) {
        auto* action=menu.addAction(parameters_action_->icon(),tr("Parametry"));
        action->setObjectName("componentParametersAction");
        action->setEnabled(active_sketch_id_.empty());
        connect(action,&QAction::triggered,this,[this,instance_path] {
            if(properties_dialog_||!active_sketch_id_.empty())return;
            try {
                const auto source=zima::workspace::open_component_source(workspace_,workspace_.displayed_document_id(),
                    zima::assembly::InstancePath::decode(instance_path),[](auto task){run_background_task(std::move(task));});
                refresh_tabs();
                edit_parameters_for_document(source.document_id);
            }catch(const std::exception& error){state_->setText(tr(error.what()));}
        });
    };
    const bool source_is_assembly = address->source_kind == assembly::ComponentSourceKind::Assembly;
    const auto add_copy=[&](QMenu& menu) {
        if(address->source_kind==assembly::ComponentSourceKind::Pattern||!active_sketch_id_.empty())return;
        auto* copy=menu.addAction(resource_icon("file-copy"),tr("Copy"));
        copy->setObjectName("copyComponentAction");
        connect(copy,&QAction::triggered,this,[this,selected_path,top=workspace_.displayed_document_id()] {
            try {
                const auto path=workspace_.derived_source_path(top,selected_path);
                const auto original=workspace_.resolve_occurrence(top,path);
                if(!original)return;
                const auto& id=original->source_document_id;
                std::filesystem::path file;
                if(const auto* part=workspace_.open_part(id))file=part->path;
                else if(const auto* group=workspace_.open_assembly(id))file=group->path;
                else if(const auto saved=workspace_.occurrence_source_file(top,path))file=*saved;
                else throw std::invalid_argument("The selected component has no available native source file.");
                copied_component_=CopiedComponent{id,file};
            } catch(const std::exception& error) {
                QMessageBox::warning(this,tr("Copy"),tr(error.what()));
            }
        });
    };
    const auto add_activation=[&](QMenu& menu) {
        const auto icon=address->skeleton?"skeleton":source_is_assembly?"assembly":
            address->source_kind==assembly::ComponentSourceKind::Pattern?"pattern":"part";
        auto* action=add_activation_action(menu,resource_icon(icon),is_active_occurrence);
        action->setObjectName("activateComponentAction");
        action->setEnabled(active_sketch_id_.empty());
        if(is_active_occurrence)action->setToolTip(tr("Zpět do sestavy"));
        return action;
    };
    const auto add_show_all=[&](QMenu& menu) {
        if(!source_is_assembly||copied_context||!active_sketch_id_.empty())return;
        add_assembly_show_all_action(menu,workspace_,workspace_.displayed_document_id(),selected_path,[this] {
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        });
    };
    const auto copy_target=workspace::local_copy_target(workspace_,selected_path,working_directory_);
    const auto add_local_copy=[&](QMenu& menu) {
        const auto icon=resource_icon("local-copy");
        auto* action=menu.addAction(icon,tr("Relink to a local copy"));
        action->setObjectName("localComponentCopyAction");
        action->setEnabled(false);
        if(!copy_target)return action;
        const auto& target=*copy_target;
        const bool ancestor=target.path!=selected_path;
        if(ancestor) {
            action->setToolTip(tr("The part belongs to a linked subassembly. Copy the entire subassembly first."));
            action=menu.addAction(icon,tr("Relink entire subassembly “%1” to a local copy")
                .arg(QString::fromStdString(document::path_to_utf8(target.file.filename())).replace("&","&&")));
            action->setObjectName("localSubassemblyCopyAction");
        }
        const auto parent=target.path.parent().value_or(assembly::InstancePath{});
        const bool active=workspace_.active_document_id()==target.owner&&workspace_.active_occurrence_path()==parent.encoded();
        action->setEnabled(active_sketch_id_.empty()&&(active||ancestor));
        action->setToolTip(!active&&!ancestor?tr("Nejprve aktivujte sestavu, která tuto komponentu vlastní."):
            tr("Copy to %1 and relink all matching occurrences in the owning assembly. The original files stay unchanged.")
                .arg(QDir::toNativeSeparators(QString::fromStdString(document::path_to_utf8(target.directory)))));
        return action;
    };
    const auto make_local=[&] {
        if(!copy_target)return;
        try {
            const auto& target=*copy_target;
            if(workspace::local_copy_target(workspace_,selected_path,working_directory_)!=copy_target)
                throw std::invalid_argument("Invalid component source.");
            // A linked ancestor may itself be active. Leave that editing
            // context before changing the link in its local parent.
            const auto parent=target.path.parent().value_or(assembly::InstancePath{});
            if(workspace_.active_occurrence_path()!=parent.encoded()) {
                if(parent.occurrence_ids.empty())deactivate_active_occurrence_for_test();
                else if(!activate_occurrence_for_test(parent.encoded()))throw std::invalid_argument("Invalid component source.");
            }
            ui::OperationActivity::Scope activity(operation_activity_,tr("Relink to a local copy"),nullptr,
                ui::OperationActivity::Presentation::Immediate);
            const auto path=workspace::copy_and_relink_component(workspace_,target,working_directory_,
                [this](auto task){run_background_task(std::move(task),viewer_);});
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
            state_->setText(tr("Linked to local copy %1").arg(QString::fromStdString(document::path_to_utf8(path.filename()))));
        } catch(const std::filesystem::filesystem_error&) {
            QMessageBox::warning(this,tr("Relink to a local copy"),tr("Cannot copy the files. Check folder permissions and free space."));
        } catch(const std::exception& error) {
            QMessageBox::warning(this,tr("Relink to a local copy"),tr(error.what()));
        }
    };
    if(assembly==nullptr||copied_context) {
        const auto path=selected_path;
        const auto source=workspace_.derived_source_path(workspace_.displayed_document_id(),path);
        // A persisted nested occurrence is still openable when its owning
        // subassembly has not been opened as an editing document.
        QMenu menu(this);
        auto* activate_or_deactivate=(!copied_context && source==path)?add_activation(menu):nullptr;
        auto* open=menu.addAction(resource_icon("open"),tr("Otevřít"));
        open->setObjectName("openComponentSourceAction");
        menu.addSeparator();
        auto* properties=source!=path?menu.addAction(resource_icon("properties"),tr("Vlastnosti zdroje")):nullptr;
        add_parameters(menu);
        auto* locate=menu.addAction(resource_icon("open"),tr("Zdrojový soubor…"));
        locate->setObjectName("componentSourceFileAction");locate->setEnabled(false);
        locate->setToolTip(tr("Nejprve aktivujte sestavu, která tuto komponentu vlastní."));
        auto* local_copy=add_local_copy(menu);
        menu.addSeparator();
        auto* parent=menu.addAction(resource_icon("select-parent"),tr("Vybrat rodiče"));
        parent->setObjectName("selectParentOccurrenceAction");
        add_show_all(menu);
        menu.addSeparator();
        add_copy(menu);
        add_component_rename_action(menu,source.encoded());
        const auto* selected=menu.exec(global_position);
        if(selected==local_copy)make_local();
        else if(selected==open)static_cast<void>(open_component_source(instance_path));
        else if(properties&&selected==properties)show_component_properties(source.encoded());
        else if(selected==parent)select_parent_occurrence();
        else if(activate_or_deactivate&&selected==activate_or_deactivate) {
            if(is_active_occurrence)deactivate_active_occurrence_for_test();
            else if(!activate_occurrence_for_test(instance_path))
                QMessageBox::critical(this,tr("Aktivace selhala"),
                    tr("Zdrojový dokument komponenty se nepodařilo otevřít nebo aktivovat."));
        }
        return;
    }
    const auto* occurrence = assembly->session.document().find_occurrence(
        address->occurrence_id);
    if (occurrence == nullptr) return;
    QMenu menu(this);
    auto* activate_or_deactivate=add_activation(menu);
    auto* open = menu.addAction(resource_icon("open"),tr("Otevřít"));
    open->setObjectName("openComponentSourceAction");
    menu.addSeparator();
    auto* properties = menu.addAction(resource_icon("properties"),tr("Vlastnosti"));
    properties->setObjectName("componentPropertiesAction");
    auto* mirror_properties=occurrence->derived_copy&&address->owner_assembly_document_id==workspace_.active_document_id()
        ? menu.addAction(resource_icon("properties"),occurrence->derived_copy->pattern?tr("Vlastnosti Pole"):tr("Vlastnosti Zrcadla")) : nullptr;
    add_parameters(menu);
    auto* source_file=menu.addAction(resource_icon("open"),tr("Zdrojový soubor…"));
    source_file->setObjectName("componentSourceFileAction");
    auto* local_copy=add_local_copy(menu);
    source_file->setEnabled(!occurrence->derived_copy && address->owner_assembly_document_id==workspace_.active_document_id());
    if(paths.size()==1&&paths.front()==instance_path) {
        update_body_color_actions();menu.addAction(custom_body_color_action_);
    }
    menu.addSeparator();
    QAction* insert_skeleton = nullptr;
    if (is_active_occurrence && source_is_assembly) {
        insert_skeleton = menu.addAction(resource_icon("skeleton"), tr("Vložit Skeleton…"));
        insert_skeleton->setObjectName("insertSkeletonAction");
        const auto* active = workspace_.open_assembly(workspace_.active_document_id());
        insert_skeleton->setEnabled(active && std::ranges::none_of(active->session.document().components,
            [](const auto& value) { return zima::assembly::is_skeleton(value); }));
    }
    auto* edit_skeleton = zima::assembly::is_skeleton(*occurrence) && !is_active_occurrence
        ? menu.addAction(resource_icon("edit"),tr("Upravit")) : nullptr;
    if (edit_skeleton) edit_skeleton->setObjectName("editSkeletonAction");
    auto* create_body=is_active_occurrence && !source_is_assembly && !properties_dialog_
        ? menu.addAction(resource_icon("result-body"),tr("Vytvořit těleso")) : nullptr;
    if(insert_skeleton||edit_skeleton||create_body)menu.addSeparator();
    auto* select_parent = menu.addAction(resource_icon("select-parent"),tr("Vybrat rodiče"));
    select_parent->setObjectName("selectParentOccurrenceAction");
    auto* select_partners=active_application_==ApplicationMode::Mechanisms&&address->owner_assembly_document_id==workspace_.active_document_id()
        ?menu.addAction(resource_icon("assembly"),tr("Select partners")):nullptr;
    if(select_partners){select_partners->setObjectName("selectMechanismPartnersAction");select_partners->setEnabled(!selected_mechanism_id().empty());}
    auto* visibility = menu.addAction(resource_icon(occurrence->visible ? "hide" : "show"), occurrence->visible ? tr("Skrýt") : tr("Zobrazit"));
    add_show_all(menu);
    auto* suppression = menu.addAction(resource_icon(occurrence->suppressed ? "restore" : "suppress"), occurrence->suppressed ? tr("Obnovit") : tr("Potlačit"));
    suppression->setObjectName("componentSuppressionAction");
    auto* grounding = menu.addAction(
        resource_icon(occurrence->grounded ? "release" : "ground"),
        occurrence->grounded ? tr("Uvolnit") : tr("Uzemnit"));
    grounding->setEnabled(!occurrence->derived_copy);
    menu.addSeparator();
    add_copy(menu);
    if(occurrence->derived_copy||occurrence->source_kind==zima::assembly::ComponentSourceKind::Pattern)
        add_object_rename_action(menu,address->owner_assembly_document_id,
            source_is_assembly?"assembly-occurrence":"part-occurrence",address->occurrence_id);
    else add_component_rename_action(menu,instance_path);
    menu.addSeparator();
    auto* remove = menu.addAction(resource_icon("delete"),tr("Odstranit"));
    remove->setObjectName("removeComponentAction");
    const QAction* selected = menu.exec(global_position);
    if(edit_skeleton && selected==edit_skeleton) {
        if(!activate_occurrence_for_test(instance_path))
            QMessageBox::warning(this,tr("Aktivace selhala"),tr("Zdrojový dokument komponenty se nepodařilo otevřít nebo aktivovat."));
        return;
    }
    if(insert_skeleton && selected==insert_skeleton) { insert_component_from_file(true); return; }
    if(selected==local_copy){make_local();return;}
    if(selected==source_file) {
        choose_component_source_file(instance_path);
        return;
    }
    if(selected==open) {
        if(!open_component_source(instance_path)) state_->setText(tr("Zdrojový dokument komponenty nelze otevřít."));
        return;
    }
    if (selected == select_parent) {
        select_parent_occurrence();
        return;
    }
    if(select_partners&&selected==select_partners) {select_occurrence(instance_path);inspect_mechanism_selection(instance_path,true);return;}
    if (selected == activate_or_deactivate) {
        if (is_active_occurrence) {
            deactivate_active_occurrence_for_test();
        } else if (!activate_occurrence_for_test(instance_path)) {
            QMessageBox::critical(this, tr("Aktivace selhala"),
                tr("Zdrojový dokument komponenty se nepodařilo otevřít nebo aktivovat."));
        }
        return;
    }
    if(create_body && selected==create_body) { activate_body({});show_body_properties();return; }
    if(mirror_properties&&selected==mirror_properties){show_derived_copy_properties(address->occurrence_id);return;}
    if (selected == properties) {
        show_component_properties(instance_path);
        return;
    }
    if (selected != visibility && selected != suppression &&
        selected != grounding && selected != remove) return;
    if (selected == remove && QMessageBox::question(
            this, tr("Odstranit komponentu"),
            tr("Opravdu chcete komponentu ze sestavy odstranit?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) !=
        QMessageBox::Yes) return;
    if (selected == remove) {
        try {
            ui::OperationActivity::Scope activity(operation_activity_,tr("Odstranit komponentu"),nullptr,
                ui::OperationActivity::Presentation::Immediate);
            const auto owner=address->owner_assembly_document_id,occurrence=address->occurrence_id;
            const auto* before=workspace_.open_assembly(owner);
            if(!before)return;
            const auto identity=before->runtime_identity;
            const auto generation=before->session.data_generation();
            auto next=run_background_task([sources=workspace_,owner,occurrence]() {
                kernel::OcctKernel kernel;
                return workspace::prepare_component_removal(sources,kernel,owner,occurrence);
            },viewer_);
            auto* current=workspace_.open_assembly(owner);
            if(!current||current->runtime_identity!=identity||current->session.data_generation()!=generation)
                throw std::runtime_error("The Assembly changed while removing a component. Repeat the operation.");
            current->session.commit(std::move(next));
            refresh_tabs();
            refresh_scene();
        }catch(const std::exception& error){QMessageBox::warning(this,tr("Komponentu nelze odstranit"),tr(error.what()));return;}
        return;
    }
    try {
        const auto edit=zima::workspace::prepare_component_edit(workspace_,address->owner_assembly_document_id,address->occurrence_id);
        auto value=edit.initial;
        if(selected==visibility)value.visible=!value.visible;
        if(selected==suppression)value.suppressed=!value.suppressed;
        if(selected==grounding)value.grounded=!value.grounded;
        if(selected!=suppression||!change_frame_suppression(workspace_,kernel_,application_settings_.file_manager,
                edit.document_id,edit.occurrence_id,value.suppressed))
            static_cast<void>(zima::workspace::commit_component_properties(workspace_,edit,value));
    }catch(const std::exception& error){QMessageBox::warning(this,tr("Vlastnosti komponenty"),tr(error.what()));return;}
    // Visibility/suppression/grounding update the existing Assembly view;
    // none requests a new camera fit (including hiding its last component).
    preserve_view_on_refresh_ = true;
    refresh_tabs();
    refresh_scene();
}

} // namespace zima::app
