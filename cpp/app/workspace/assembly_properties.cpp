#include "../model_tree.hpp"
#include "workspace_internal.hpp"
#include <zima/assembly/four_bar_closure.hpp>
#include <zima/assembly/gear_alignment.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QLabel>
#include <zima/workspace/component_properties.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/document/part_document.hpp>
#include "../file_dialog.hpp"
#include "../component_file_dialog.hpp"
#include "../assembly_scene_reference.hpp"
#include "../component_translation_control.hpp"
#include "../motion_control_presentation.hpp"

#include <QTreeWidgetItemIterator>
#include <array>
#include <cmath>
#include <iterator>
#include <string_view>

namespace zima::app {
using namespace workspace_detail;

namespace {

// Insert restores its original Undo session before publishing a single
// commit. Its generation can therefore differ from the staged generation.
// Reuse only an uninterrupted chain of exact, translated native previews.
// Recheck all placements, siblings and source packets after the live refresh.
struct InsertPresentation {
    std::shared_ptr<const int> root_identity,owner_identity;
    std::string root_id,owner_id,path;
    std::optional<assembly::AssemblyDocument> parent;
    std::uint64_t publication{},staged_generation{};
    bool accepted{},eligible{};

    static bool simple(const assembly::AssemblyDocument& doc) {
        return doc.sketches.empty()&&doc.constructions.empty()&&doc.cuts.empty()&&
            doc.effective_history_cursor()==doc.complete_history_order().size();
    }
    static bool matches(const assembly::AssemblyDocument& current,
            const assembly::AssemblyDocument& preview,const std::string& changed_child={}) {
        return simple(current)&&current.document_id==preview.document_id&&
            std::ranges::equal(current.components,preview.components,[&](const auto& a,const auto& b) {
                return a.occurrence_id==b.occurrence_id&&a.source_document_id==b.source_document_id&&
                    a.source_kind==b.source_kind&&a.source_missing==b.source_missing&&
                    workspace::component_properties(a)==workspace::component_properties(b)&&
                    (a.occurrence_id==changed_child||a.calculated_source.shares_with(b.calculated_source));
            });
    }
    bool current(const workspace::Workspace& live,const viewer::MeshView& view,
            const assembly::AssemblyDocument& preview) const {
        if(!eligible||!accepted||publication!=view.base_mesh_revision()||
                live.active_occurrence_path()!=path||live.displayed_document_id()!=root_id||
                live.active_document_id()!=owner_id)return false;
        const auto* owner=live.open_assembly(owner_id);
        if(!owner||owner->runtime_identity!=owner_identity||!matches(owner->session.document(),preview))return false;
        if(!parent)return root_id==owner_id;
        const auto* root=live.open_assembly(root_id);
        if(!root||root->runtime_identity!=root_identity)return false;
        const auto& doc=root->session.document();
        const auto child=assembly::InstancePath::decode(path).occurrence_ids.front();
        const auto* occurrence=doc.find_occurrence(child);
        return occurrence&&occurrence->source_document_id==owner_id&&!occurrence->derived_copy&&
            !doc.owns_component_result(child)&&occurrence->nested_snapshot==preview.occurrence_snapshot()&&
            matches(doc,*parent,child);
    }
};

// build_scene emits datums, then visible components in document order.
// Count only siblings *after* the edited branch at each ancestor. This
// identifies even unused samples of the last inserted component without
// inferring any CAD identity from screen geometry.
struct ComponentVertexSpan {
    std::array<std::size_t,2> count{},following{};
};

ComponentVertexSpan insertion_vertex_span(const workspace::Workspace& workspace,
        const assembly::InstancePath& parent,const assembly::AssemblyDocument& preview,
        const std::string& occurrence_id) {
    if(preview.components.empty()||preview.components.back().occurrence_id!=occurrence_id||
            preview.owns_component_result(occurrence_id))return {};
    const auto& inserted=preview.components.back();
    if(!inserted.visible||preview.effectively_suppressed_occurrences().contains(occurrence_id))return {};
    const auto origin=document::PartDocument{}.origin_viewer_mesh();
    const auto accumulate=[&](auto& count,const auto& component) {
        const auto& mesh=component.calculated_source->mesh;
        count[0]+=mesh.vertices.size();
        count[1]+=mesh.original_references.vertices.size();
        if(component.source_kind==assembly::ComponentSourceKind::Part) {
            count[0]+=origin.vertices.size();
            count[1]+=origin.original_references.vertices.size();
        }
    };
    ComponentVertexSpan result;
    accumulate(result.count,inserted);
    auto id=workspace.displayed_document_id();
    for(const auto& step:parent.occurrence_ids) {
        const auto* owner=workspace.open_assembly(id);
        if(!owner)return {};
        const auto& doc=owner->session.document();
        const auto hidden=doc.effectively_suppressed_occurrences();
        auto it=std::ranges::find_if(doc.components,[&](const auto& c){return c.occurrence_id==step;});
        if(it==doc.components.end()||!it->visible||hidden.contains(step)||
                it->source_kind!=assembly::ComponentSourceKind::Assembly||doc.owns_component_result(step))return {};
        id=it->source_document_id;
        for(++it;it!=doc.components.end();++it)
            if(it->visible&&!hidden.contains(it->occurrence_id))accumulate(result.following,*it);
    }
    return id==preview.document_id?result:ComponentVertexSpan{};
}

std::vector<zima::kernel::ViewerDimension> component_placement_dimensions(
        const zima::assembly::PartOccurrence& component,
        const zima::assembly::ComponentConstraintState& state,
        const std::string& instance_path) {
    zima::document::Placement placement;
    placement.x = component.placement.x;
    placement.y = component.placement.y;
    placement.z = component.placement.z;
    placement.rotation_x = component.placement.rotation_x;
    placement.rotation_y = component.placement.rotation_y;
    placement.rotation_z = component.placement.rotation_z;
    placement.absolute_rotation_x = component.placement.rotation_x;
    placement.absolute_rotation_y = component.placement.rotation_y;
    placement.absolute_rotation_z = component.placement.rotation_z;
    auto result = zima::document::container_placement_dimensions(
        component.occurrence_id, placement, {});
    std::erase_if(result, [&](auto& dimension) {
        constexpr std::string_view prefix{"parameter:placement:"};
        if (!dimension.reference.semantic_key.starts_with(prefix)) return true;
        const auto key = std::string_view{dimension.reference.semantic_key}.substr(
            prefix.size());
        const std::array keys{
            std::string_view{"x"}, std::string_view{"y"},
            std::string_view{"z"}, std::string_view{"rotation_x"},
            std::string_view{"rotation_y"}, std::string_view{"rotation_z"}};
        const auto found = std::ranges::find(keys, key);
        if (found == keys.end() || std::abs(dimension.value) <= 1.0e-12)
            return true;
        const auto index = static_cast<std::size_t>(found - keys.begin());
        const auto lock_key = std::string("placement:") + std::string(key);
        const bool locked = component.value_locks.contains(lock_key);
        if (!state.coordinate_free[index] && !locked) return true;
        dimension.reference.instance_path = instance_path;
        dimension.value_lock_key = lock_key;
        dimension.locked = locked;
        return false;
    });
    return result;
}

} // namespace


void AssemblyWorkspaceWindow::select_container(const std::string& container_id) {
    auto* root = model_tree_root(tree_);
    if (root == nullptr) return;
    QTreeWidgetItem* fallback{};
    std::vector<QTreeWidgetItem*> pending{root};
    while (!pending.empty()) {
        auto* item = pending.back();
        pending.pop_back();
        if (item->data(0, Qt::UserRole).toString().toStdString() == container_id) {
            std::string path;
            for(auto* row=item;row&&path.empty();row=row->parent())path=row->data(0,Qt::UserRole+1).toString().toStdString();
            if(path!=workspace_.active_occurrence_path())continue;
            const auto role = item->data(0, Qt::UserRole + 3).toString();
            // A Sketch and its owned Plane intentionally share the Sketch
            // ID in the Tree. View selection of the complete Sketch must
            // synchronize to the Sketch row, not stop on its Plane sibling.
            if (role == QStringLiteral("part-sketch") ||
                role == QStringLiteral("assembly-sketch")) {
                selected_sketch_id_ = container_id;
                tree_->setCurrentItem(item);
                return;
            }
            // A feature and its generated children may intentionally share
            // one owner identity (for example Twisted Sheet's owned Origin).
            // Ordinary View selection belongs to the actual history row,
            // never to whichever child happens to be visited first.
            if (role == QStringLiteral("part-container") ||
                role == QStringLiteral("assembly-sketch-container") ||
                role == QStringLiteral("assembly-cut")) {
                tree_->setCurrentItem(item);
                return;
            }
            if (fallback == nullptr) fallback = item;
        }
        for (int index = 0; index < item->childCount(); ++index) {
            pending.push_back(item->child(index));
        }
    }
    if (fallback != nullptr) tree_->setCurrentItem(fallback);
}

void AssemblyWorkspaceWindow::select_occurrence(const std::string& instance_path,bool additive) {
    auto* root = model_tree_root(tree_);
    if (root == nullptr) return;
    std::vector<QTreeWidgetItem*> pending{root};
    while (!pending.empty()) {
        auto* item = pending.back();
        pending.pop_back();
        if (item->data(0, Qt::UserRole + 1).toString().toStdString() == instance_path) {
            tree_->setCurrentItem(item,0,additive?QItemSelectionModel::Toggle:QItemSelectionModel::ClearAndSelect);
            return;
        }
        for (int index = 0; index < item->childCount(); ++index) {
            pending.push_back(item->child(index));
        }
    }
}

std::vector<std::string> AssemblyWorkspaceWindow::selected_component_paths() const {
    if(properties_dialog_||!active_sketch_id_.empty()||!workspace_.open_assembly(workspace_.active_document_id()))return {};
    std::vector<std::string> result;
    for(auto* item:tree_->selectedItems()) {
        const auto role=item->data(0,Qt::UserRole+3).toString();
        if(role!="part-occurrence"&&role!="assembly-occurrence")continue;
        const auto encoded=item->data(0,Qt::UserRole+1).toString().toStdString();
        const auto path=assembly::InstancePath::decode(encoded);
        const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),path);
        if(!address||address->owner_assembly_document_id!=workspace_.active_document_id()||
                path.parent().value_or(assembly::InstancePath{}).encoded()!=workspace_.active_occurrence_path())return {};
        result.push_back(encoded);
    }
    return result;
}

void AssemblyWorkspaceWindow::choose_component_source_file(const std::string& instance_path) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),assembly::InstancePath::decode(instance_path));
    if(!address||address->owner_assembly_document_id!=workspace_.active_document_id())return;
    const auto* owner=workspace_.open_assembly(address->owner_assembly_document_id);
    const auto* occurrence=owner?owner->session.document().find_occurrence(address->occurrence_id):nullptr;
    if(!occurrence||occurrence->derived_copy)return;
    ui::OperationActivity::Scope loading(operation_activity_,tr("Pracuji…"),nullptr,
        ui::OperationActivity::Presentation::Immediate);
    const auto active_path=workspace_.active_occurrence_path();
    auto* picker=ComponentFileDialog::source_picker(application_settings_,
        QString::fromStdString(document::path_to_utf8(working_directory_)),this,tr("Zdrojový soubor"),
        [this](const QString& path){return file_manager_native_parameters(path);});
    properties_dialog_=picker;
    connect(picker,&QObject::destroyed,this,[this,picker]{if(properties_dialog_==picker)properties_dialog_=nullptr;});
    connect(picker,&QDialog::accepted,this,[this,picker,instance_path,address=*address,active_path]{
        const auto path=picker->selected_file();
        if(properties_dialog_==picker)properties_dialog_=nullptr;
        if(path.isEmpty()||workspace_.active_document_id()!=address.owner_assembly_document_id||
                workspace_.active_occurrence_path()!=active_path)return;
        const auto* owner=workspace_.open_assembly(address.owner_assembly_document_id);
        const auto* current=owner?owner->session.document().find_occurrence(address.occurrence_id):nullptr;
        if(!current)return;
        try {
            if(current->source_missing) {
                // Missing-file repair retains its existing document-identity check.
                workspace::relink_component_source(workspace_,address.owner_assembly_document_id,address.occurrence_id,
                    std::filesystem::u8path(path.toStdString()),[](auto task){run_background_task(std::move(task));});
                refresh_scene();show_component_properties(instance_path);
            }else show_component_properties(instance_path,false,{},path);
        }catch(const std::exception& error){QMessageBox::warning(this,tr("Zdrojový soubor"),tr(error.what()));}
    });
    picker->show();
}

void AssemblyWorkspaceWindow::show_component_properties(
    const std::string& selected_path, bool start_reference_entry,
    std::function<bool()> restore_cancelled_insertion,const QString& pending_source_file) {
    if (properties_dialog_ != nullptr) return;
    std::string instance_path;
    try{instance_path=workspace_.derived_source_path(workspace_.displayed_document_id(),zima::assembly::InstancePath::decode(selected_path)).encoded();}
    catch(const std::exception&){return;}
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
    if (assembly == nullptr) return;
    const auto* occurrence = assembly->session.document().find_occurrence(
        address->occurrence_id);
    if (occurrence == nullptr) return;
    if (occurrence->source_missing) {
        const auto path = open_file(this, tr("Zdrojový soubor"),
            QString::fromStdString(zima::document::path_to_utf8(working_directory_)),
            occurrence->source_kind == zima::assembly::ComponentSourceKind::Assembly
                ? tr("Sestavy ZIMA-CAD (*.asmz)") : tr("Díly ZIMA-CAD (*.prtz)"));
        if (path.isEmpty()) return;
        try {
            zima::workspace::relink_component_source(workspace_, address->owner_assembly_document_id,
                address->occurrence_id, std::filesystem::u8path(path.toStdString()),
                [](auto task) { run_background_task(std::move(task)); });
            refresh_scene();
            show_component_properties(instance_path, start_reference_entry);
        } catch (const std::exception& error) {
            QMessageBox::warning(this, tr("Zdrojový soubor"), tr(error.what()));
        }
        return;
    }
    std::function<bool()> retain_initial_scene;
    const auto reference_scene_prefix=assembly::InstancePath::decode(instance_path)
        .parent().value_or(assembly::InstancePath{});
    if(address->owner_assembly_document_id==workspace_.active_document_id() &&
            reference_scene_prefix.encoded()==workspace_.active_occurrence_path() && active_sketch_id_.empty() &&
            !assembly_cut_rollback_ && !part_rollback_ &&
            (reference_scene_prefix.occurrence_ids.empty() || (start_reference_entry &&
                !construction_parameter_preview_ && visible_local_origin_ids_.empty() &&
                has_only_native_assembly_dimensions(*viewer_)))) {
        // Insertion already published the owner's material in the top-level
        // frame. Initializing reference entry needs only its interactive UI.
        // Track both sessions so a source refresh still invalidates this input.
        retain_initial_scene=retain_active_assembly_input(workspace_,*viewer_);
    }
    std::string generic, initial_variant;
    std::filesystem::path source_file;
    std::vector<std::pair<std::string, std::string>> variants;
    try {
        const auto opened = zima::workspace::open_component_source(workspace_, workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(instance_path));
        generic = opened.document_id.substr(0, opened.document_id.find(":family:"));
        source_file = opened.path;
        if (!workspace_.find(generic))
            static_cast<void>(workspace::insert_native_document(workspace_, workspace::read_native_document(opened.path)));
        if (opened.document_id != generic) initial_variant = opened.document_id.substr(generic.size()+8);
        variants.emplace_back("", tr("Výchozí (nativní)").toStdString());
        for (const auto& row : workspace::family_table(workspace_, generic).instances)
            variants.emplace_back(row.id, row.name);
        // Opening a closed source can reveal newer calculated geometry. Refresh
        // before capturing the dialog's occurrence and immutable label input;
        // otherwise its preview would overwrite that source with the old copy
        // after refresh_scene() has already published the current geometry.
        workspace_.refresh_source_geometry();
        assembly = workspace_.open_assembly(address->owner_assembly_document_id);
        occurrence = assembly->session.document().find_occurrence(address->occurrence_id);
    } catch (const std::exception& error) {
        state_->setText(tr(error.what())); return;
    }
    const auto selected_variant = std::make_shared<std::string>(initial_variant);
    const auto selected_generic = std::make_shared<std::string>(generic);
    const auto selected_file = std::make_shared<std::filesystem::path>(source_file);
    const auto source_replaced = std::make_shared<bool>(false);
    const auto edit = zima::workspace::prepare_component_edit(workspace_,address->owner_assembly_document_id,address->occurrence_id);
    auto replacement=std::make_shared<std::optional<assembly::AssemblyDocument>>();
    auto replacement_labels=std::make_shared<std::optional<kernel::ViewerReferenceGeometry>>();
    auto* dialog = new ComponentPropertiesDialog(
        *occurrence,
        [this,edit,generic,initial_variant,source_file,selected_variant,selected_generic,selected_file,source_replaced](zima::assembly::PartOccurrence committed) {
            const bool same_source = *selected_generic == generic && *selected_variant == initial_variant;
            const bool relocated = *selected_generic == generic && *selected_file != source_file;
            if (same_source && !relocated) {
                static_cast<void>(workspace::commit_component_properties(workspace_,edit,workspace::component_properties(committed)));
                return;
            }
            // Explicit OK: evaluate the chosen family in a private workspace.
            // Publish placement and source together as one undoable transaction.
            auto pending = workspace_;
            if(pending.open_assembly(edit.document_id)->session.revision()!=edit.revision)
                throw std::runtime_error("The document changed while component properties were open.");
            if (relocated)
                workspace::relink_component_source(pending,edit.document_id,edit.occurrence_id,*selected_file);
            if (!pending.find(*selected_generic)) {
                auto prepared = workspace::read_native_document(*selected_file,workspace::native_source_resolver(pending));
                if (prepared.id() != *selected_generic) throw std::runtime_error("The component source file belongs to a different document.");
                static_cast<void>(workspace::insert_native_document(pending,std::move(prepared)));
            }
            std::string source = *selected_generic;
            if (!same_source && !selected_variant->empty()) {
                const auto table = workspace::family_table(pending,*selected_generic);
                const auto row = std::ranges::find(table.instances,*selected_variant,&document::FamilyInstance::id);
                if (row == table.instances.end()) throw std::runtime_error("Family variant no longer exists.");
                source = workspace::open_family_instance(pending,kernel_,*selected_generic,row->name,false);
            }
            if (!same_source)
                static_cast<void>(workspace::replace_component(pending,kernel_,edit.document_id,edit.occurrence_id,source));
            auto updated=workspace::prepare_component_edit(pending,edit.document_id,edit.occurrence_id);
            auto value=workspace::component_properties(committed);
            const auto fix=[&](auto& rows) {
                for(auto& row:rows)for(auto* r:{&row.component_reference,&row.target_reference})
                    if(r->instance_path.occurrence_ids==std::vector<std::string>{edit.occurrence_id}&&
                       r->owner_id==committed.source_document_id+":origin")r->owner_id=source+":origin";
            };
            fix(value.references);
            for(auto& p:value.positions)fix(p.references);
            if(value.name==edit.initial.name)value.name=updated.initial.name;
            static_cast<void>(workspace::commit_component_properties(pending,updated,value));
            auto final_document = pending.open_assembly(edit.document_id)->session.document();
            pending.open_assembly(edit.document_id)->session = workspace_.open_assembly(edit.document_id)->session;
            pending.open_assembly(edit.document_id)->session.commit(std::move(final_document));
            workspace_ = std::move(pending);
            *source_replaced = !same_source;
        }, this);
    dialog->set_variant_choices(variants,initial_variant,[selected_variant](std::string value) { *selected_variant=std::move(value); });
    const auto owner_directory = assembly->path.empty() ? working_directory_ : std::filesystem::absolute(assembly->path).parent_path();
    const auto show_source = [dialog,owner_directory](const std::filesystem::path& path,bool is_assembly) {
        auto shown = path.lexically_relative(owner_directory);
        if (shown.empty()) shown = path;
        dialog->set_source_display(QString::fromStdString(document::path_to_utf8(shown)),
            QString::fromStdString(document::path_to_utf8(path.filename())),is_assembly,assembly::is_skeleton_file(path));
    };
    show_source(source_file,occurrence->source_kind == assembly::ComponentSourceKind::Assembly);
    const auto select_source=[this,dialog,show_source,selected_generic,selected_variant,selected_file,replacement,replacement_labels,edit,instance_path](const QString& path) {
        if (path.isEmpty()) return;
        try {
            const auto file = std::filesystem::absolute(std::filesystem::u8path(path.toStdString())).lexically_normal();
            auto inspection = workspace_;
            auto id = inspection.document_id_for_path(file);
            if (!id) {
                auto prepared=workspace::read_native_document(file,workspace::native_source_resolver(inspection));
                id=prepared.id();
                if (!inspection.find(*id))
                    static_cast<void>(workspace::insert_native_document(inspection,std::move(prepared)));
                else if ((prepared.type()==workspace::NativeDocumentType::Part)!=bool(inspection.open_part(*id)))
                    throw std::runtime_error("The component source file belongs to a different document.");
            }
            const auto root = workspace::family_owner(inspection,*id);
            std::vector<std::pair<std::string,std::string>> choices{{"",tr("Výchozí (nativní)").toStdString()}};
            for (const auto& row : workspace::family_table(inspection,root).instances) choices.emplace_back(row.id,row.name);
            const auto variant=root==*selected_generic?*selected_variant:std::string{};
            auto source=root;
            if(!variant.empty()) {
                const auto row=std::ranges::find(choices,variant,[](const auto& entry){return entry.first;});
                if(row==choices.end())throw std::runtime_error("Family variant no longer exists.");
                source=workspace::open_family_instance(inspection,kernel_,root,row->second,false);
            }
            static_cast<void>(workspace::replace_component(inspection,kernel_,edit.document_id,edit.occurrence_id,source));
            *replacement=inspection.open_assembly(edit.document_id)->session.document();
            replacement_labels->reset();
            *selected_variant=variant;
            *selected_generic = root; *selected_file = file;
            dialog->set_variant_choices(choices,*selected_variant,[selected_variant](std::string value){*selected_variant=std::move(value);});
            show_source(file,inspection.open_assembly(root)!=nullptr);
            const auto appearance=inspection.occurrence_appearance(edit.document_id,
                assembly::InstancePath{}.child(edit.occurrence_id));
            dialog->preview_source(*replacement->value().find_occurrence(edit.occurrence_id));
            // The preview mesh belongs to the draft. Resolve its material groups
            // there too, leaving every other instance and the live document alone.
            update_viewer_body_colors(appearance ? &*appearance : nullptr,instance_path);
        } catch (const std::exception& error) { dialog->set_placement_error(tr(error.what())); }
    };
    dialog->set_source_request_callback([this,dialog,select_source] {
        auto* picker=new ComponentFileDialog(application_settings_,
            QString::fromStdString(document::path_to_utf8(working_directory_)),false,this);
        picker->set_internal_title(tr("Zdrojový soubor"));picker->setObjectName("componentSourceFileDialog");
        picker->setAttribute(Qt::WA_DeleteOnClose);
        picker->browser()->native_parameters_requested=[this](const QString& path){return file_manager_native_parameters(path);};
        picker->browser()->refresh_contents();
        dialog->setEnabled(false);
        connect(picker,&QDialog::finished,dialog,[dialog](int){dialog->setEnabled(true);dialog->raise();});
        connect(picker,&QDialog::accepted,dialog,[picker,select_source]{select_source(picker->selected_file());});
        connect(dialog,&QObject::destroyed,picker,&QWidget::close);
        picker->show();
    });
    dialog->set_default_origin_callback([this, dialog] {
        if (component_placement_dialog_ != dialog) return;
        const auto parent_path = zima::assembly::InstancePath::decode(properties_dialog_instance_path_)
            .parent().value_or(zima::assembly::InstancePath{}).encoded();
        for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
            const auto* item = *it;
            if (item->data(0, Qt::UserRole + 3).toString() == "document-origin" &&
                item->data(0, Qt::UserRole).toString().toStdString() == component_placement_assembly_document_id_ + ":origin" &&
                item->data(0, Qt::UserRole + 1).toString().toStdString() == parent_path) {
                static_cast<void>(accept_component_placement_tree_reference(item));
                return;
            }
        }
    });
    dialog->configure_position_entry(static_cast<bool>(restore_cancelled_insertion),[this] {
        if(pending_component_placement_index_)static_cast<void>(finish_active_reference_selection());
    });
    dialog->set_reference_request_callback(
        [this](std::size_t index, bool component_side) {
            start_component_placement_reference_selection(index, component_side, true);
        });
    dialog->set_reference_highlights_changed_callback(
        [this, dialog, reference_scene_prefix] {
            std::set<zima::viewer::EdgeKey> keys;
            for (const auto& reference : dialog->highlighted_references()) {
                auto path = reference_scene_prefix;
                for (const auto& occurrence_id :
                     reference.instance_path.occurrence_ids) {
                    path = path.child(occurrence_id);
                }
                keys.insert({reference.owner_id, reference.semantic_key,
                    path.encoded()});
            }
            viewer_->set_constraint_reference_highlights({}, std::move(keys));
        });
    dialog->set_reference_measure_callback([this,assembly_id=address->owner_assembly_document_id](const auto& component,const auto& row)->std::optional<double> {
        const auto* assembly=workspace_.open_assembly(assembly_id);if(!assembly)return {};
        auto geometry=assembly->session.document();auto* occurrence=geometry.find_occurrence(component.occurrence_id);if(!occurrence)return {};
        *occurrence=component;
        return geometry.measure_placement_reference(row);
    });
    std::shared_ptr<const kernel::ViewerReferenceGeometry> label_geometry;
    if(retain_initial_scene&&retain_initial_scene()) {
        // The helper validates the owner, path and both generations. Alias
        // its packet so a later View publication cannot invalidate labels.
        if(const auto* references=prepared_active_assembly_references(
                workspace_,*viewer_,address->owner_assembly_document_id)) {
            const auto local=viewer_->property("preparedActiveAssemblyReferences")
                .value<std::shared_ptr<const ActiveAssemblyReferenceSnapshot>>();
            if(local&&references==&local->geometry)label_geometry={local,references};
            else if(const auto root=viewer_->property("preparedAssemblyReferences")
                    .value<std::shared_ptr<const AssemblyReferenceSnapshot>>())
                label_geometry={root,references};
        }
    }
    // A verified rigid preview keeps every label identity and its ordering.
    // Advance the label guard only on that path. Replacements and other
    // scene publications still resolve against the original native input.
    auto label_scene=std::make_shared<std::function<bool()>>(retain_initial_scene);
    dialog->set_reference_label_resolver(
        [this, replacement, replacement_labels, label_scene, label_geometry=std::move(label_geometry),
                source=assembly->session.document(), dialog,
                geometry=std::optional<zima::kernel::ViewerReferenceGeometry>{}](const auto& reference) mutable {
            // Labels enumerate the immutable input's semantic identities, not
            // its preview coordinates. Keep that same prepared input when a
            // placement preview moves; rebuilding material cannot improve it.
            if(assembly::is_tooth_flank_key(reference.semantic_key)) {
                const auto& doc=*replacement?replacement->value():source;
                const auto flank=assembly::resolve_tooth_flank(doc,reference);
                if(!flank)return std::optional<QString>{};
                const auto* part=doc.find_occurrence(reference.instance_path.occurrence_ids.front());
                return std::optional<QString>{QString::fromStdString(part->name)+" / "+
                    (flank->right?tr("Right flank %1"):tr("Left flank %1")).arg(flank->copy+1)};
            }
            if(*replacement) {
                if(!*replacement_labels)*replacement_labels=replacement->value().build_scene().original_references;
                return reference_display_label(reference,**replacement_labels);
            }
            if(label_geometry)return reference_display_label(reference,*label_geometry);
            if(*label_scene && (*label_scene)() && workspace_.active_occurrence_path().empty())
                return reference_display_label(reference,viewer_->mesh().original_references);
            // Empty reference rows need no geometric labels. Preserve the
            // same immutable input as before, but materialize it on first use.
            if(!geometry) {
                geometry=source.build_scene().original_references;
                dialog->setProperty("componentReferenceLabelSceneBuildCount",
                    dialog->property("componentReferenceLabelSceneBuildCount").toUInt()+1);
            }
            return reference_display_label(reference,*geometry);
        });
    component_placement_dialog_ = dialog;
    component_placement_assembly_document_id_ = address->owner_assembly_document_id;
    component_placement_occurrence_id_ = address->occurrence_id;
    viewer_->set_component_origin_handle(zima::viewer::EdgeKey{
        occurrence->source_document_id + ":origin", "origin:point", instance_path});
    properties_dialog_ = dialog;

    properties_dialog_instance_path_ = instance_path;
    viewer_->set_editing_origin_visible(true);
    preserve_view_on_refresh_ = true;
    refresh_scene({},true,retain_initial_scene);
    const auto dimensions_in_overlay=std::make_shared<bool>(false);
    const auto displayed_preview=std::make_shared<assembly::AssemblyDocument>(assembly->session.document());
    auto placement_context=std::make_shared<assembly::ComponentPlacementContext>(assembly->session.document());
    auto preview_input=retain_active_assembly_input(workspace_,*viewer_);
    const auto insertion=std::make_shared<InsertPresentation>();
    if(start_reference_entry&&retain_initial_scene&&retain_initial_scene()&&
            reference_scene_prefix.occurrence_ids.size()<=1&&InsertPresentation::simple(*displayed_preview)&&
            !construction_parameter_preview_&&visible_local_origin_ids_.empty()&&
            construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_)) {
        const auto* top=workspace_.open_assembly(workspace_.displayed_document_id());
        if(top&&InsertPresentation::simple(top->session.document())) {
            insertion->root_id=workspace_.displayed_document_id();insertion->root_identity=top->runtime_identity;
            insertion->staged_generation=top->session.data_generation();
            insertion->owner_id=workspace_.active_document_id();insertion->owner_identity=assembly->runtime_identity;
            insertion->path=workspace_.active_occurrence_path();
            if(!insertion->path.empty())insertion->parent=top->session.document();
            insertion->eligible=true;
            connect(dialog,&QDialog::accepted,this,[insertion]{insertion->accepted=true;});
        }
    }
    auto* gear_status=new QLabel(dialog);
    gear_status->setObjectName("gearAlignmentStatus");
    gear_status->setWordWrap(true);
    gear_status->hide();
    dialog->content_layout()->addWidget(gear_status);
    dialog->set_preview_callback(
        [this, dialog, gear_status, reference_scene_prefix, instance_path, retain_initial_scene, dimensions_in_overlay,
         replacement,displayed_preview,preview_input,insertion,label_scene,placement_context=std::move(placement_context),source_identity=assembly->runtime_identity,
         source_generation=assembly->session.data_generation(),
         assembly_id = address->owner_assembly_document_id,
         occurrence_id = address->occurrence_id](const auto& preview) mutable {
            const auto* assembly = workspace_.open_assembly(assembly_id);
            if (assembly == nullptr) return;
            auto next = *replacement?replacement->value():assembly->session.document();
            auto found = std::find_if(next.components.begin(), next.components.end(),
                [&](const auto& item) {
                    return item.occurrence_id == occurrence_id;
                });
            if (found == next.components.end()) return;
            auto presentation_input=workspace::component_properties(preview);
            const bool current_preview=preview_input && preview_input() &&
                assembly->runtime_identity==source_identity && assembly->session.data_generation()==source_generation &&
                workspace_.active_document_id()==assembly_id && reference_scene_prefix.encoded()==workspace_.active_occurrence_path();
            const auto* previous=current_preview?displayed_preview->find_occurrence(occurrence_id):&*found;
            const auto initial_input=workspace::component_properties(*previous);
            // References and coordinate locks change the constraint definition,
            // not the source geometry. Always solve them below, then compare
            // every resulting occurrence frame before reusing the input scene.
            presentation_input.positions=initial_input.positions;
            presentation_input.active_position_id=initial_input.active_position_id;
            presentation_input.references=initial_input.references;
            presentation_input.value_locks=initial_input.value_locks;
            presentation_input.grounded=initial_input.grounded;
            presentation_input.placement=initial_input.placement;
            const bool unchanged_presentation =
                initial_input==presentation_input &&
                previous->source_document_id==preview.source_document_id &&
                previous->calculated_source.shares_with(preview.calculated_source);
            const bool new_mate=preview.placement_references!=found->placement_references;
            *found = preview;
            gear_status->hide();
            dialog->setProperty("gearMateConflict",false);
            auto* other=dialog->findChild<QPushButton*>("otherLinkagePosition");
            other->hide();
            try {
                // Closing an eligible loop may rotate a second link in the
                // private Assembly copy. All other drafts remain local.
                if(new_mate) {
                    const auto closure=assembly::close_planar_four_bar(next,occurrence_id,other->property("switchBranch").toBool());
                    other->setVisible(closure==assembly::ClosureResult::Two);
                }
                if(!placement_context->matches(next))
                    placement_context=std::make_shared<assembly::ComponentPlacementContext>(next);
                placement_context->solve(next,occurrence_id,false);
                const auto* solved = next.find_occurrence(occurrence_id);
                const auto teeth=std::ranges::find(solved->placement_references,assembly::MateKind::GearTeeth,
                    &assembly::ComponentPlacementReference::mate_type);
                if(teeth!=solved->placement_references.end()) {
                    const auto moving=assembly::resolve_tooth_flank(next,teeth->component_reference);
                    const auto fixed=assembly::resolve_tooth_flank(next,teeth->target_reference);
                    const auto fit=moving&&fixed?assembly::align_tooth_flanks(*fixed,*moving):assembly::ToothFit{};
                    if(!solved->placement_valid||!moving||!fixed||fit.issue!=assembly::ToothFitIssue::None||
                       std::abs(fit.turn_degrees)>1.e-8) {
                        dialog->setProperty("gearMateConflict",true);
                        dialog->set_placement_error(!moving||!fixed?tr("Select an intact involute flank on a cylindrical gear."):
                            fit.issue!=assembly::ToothFitIssue::None?tr(assembly::tooth_fit_error(fit)):
                            tr("Cannot turn this gear. Check grounding, locks and mates."));
                        return;
                    }
                    const auto number=[dialog](double value){return dialog->locale().toString(value,'f',ui::numeric_decimal_places(dialog));};
                    const double length=std::hypot(fit.end.x-fit.start.x,fit.end.y-fit.start.y,fit.end.z-fit.start.z);
                    gear_status->setText(tr("Center distance %1 mm · Backlash %2 mm · Nominal contact length %3 mm")
                        .arg(number(fit.pitch.center_distance),number(std::max(0.,fit.pitch.transverse_backlash)),number(length)));
                    gear_status->show();
                }
                const auto state = next.component_constraint_state(occurrence_id);
                dialog->set_solved_placement(solved->placement, state);
                if(!component_drag_document_)set_component_translation_handle(next,*solved,instance_path,component_translation_control(*solved,state,&next));
                auto dimensions = component_placement_dimensions(
                    *solved, state, instance_path);
                if(component_drag_document_) {
                    std::string label;for(const auto& row:solved->placement_references)if(bounded_translation_row(row)){if(!label.empty())label+=" / ";label+=motion_value_label(*viewer_,row.offset,false);}
                    if(label.empty())label=motion_value_label(*viewer_,std::hypot(solved->placement.x-component_drag_start_local_origin_.x,solved->placement.y-component_drag_start_local_origin_.y,solved->placement.z-component_drag_start_local_origin_.z),false);
                    if(update_component_motion_preview(next,{solved->placement.x,solved->placement.y,solved->placement.z},component_drag_control_guides_,std::move(label)))return;
                    set_component_translation_handle(next,*solved,instance_path,true);
                }
                if (!reference_scene_prefix.occurrence_ids.empty()) {
                    const auto top = workspace_.displayed_document_id();
                    const auto point = [this, &top, &reference_scene_prefix](auto value) {
                        return workspace_.occurrence_point_to_scene(
                            top, reference_scene_prefix, value);
                    };
                    const auto direction = [this, &top, &reference_scene_prefix](auto value) {
                        return workspace_.occurrence_direction_to_scene(
                            top, reference_scene_prefix, value);
                    };
                    for (auto& dimension : dimensions) {
                        dimension.witness_first = point(dimension.witness_first);
                        dimension.witness_second = point(dimension.witness_second);
                        dimension.line_first = point(dimension.line_first);
                        dimension.line_second = point(dimension.line_second);
                        dimension.plane_normal = direction(dimension.plane_normal);
                        if (dimension.measurement_direction)
                            dimension.measurement_direction = direction(
                                *dimension.measurement_direction);
                        if (dimension.label_position)
                            dimension.label_position = point(*dimension.label_position);
                    }
                }
                // Reuse the same verified rigid presentation as purple-point
                // dragging after each solved translation. The native solver
                // above still owns the frame; no constraint is approximated.
                // Nonzero reference annotations/angle handles retain ordinary
                // scene generation, which owns their independent dimensions.
                const bool no_reference_dimensions=std::ranges::all_of(next.components,[](const auto& item) {
                    return std::ranges::all_of(item.placement_references,[](const auto& row) {
                        return row.offset==0.&&row.mate_type!=assembly::MateKind::PlaneAngle;
                    });
                });
                // Zero-offset mates have no authored dimension in the base.
                // Keep unrelated native dimensions in the passive branches.
                const bool no_previous_dimensions=std::ranges::all_of(previous->placement_references,[](const auto& row) {
                    return row.offset==0. && row.mate_type!=assembly::MateKind::PlaneAngle;
                });
                if(current_preview&&unchanged_presentation&&no_reference_dimensions&&no_previous_dimensions&&
                        has_only_native_assembly_dimensions(*viewer_)&&
                        next.components.size()==displayed_preview->components.size()) {
                    const auto& from=previous->placement;const auto& to=solved->placement;
                    auto translated=from;translated.x=to.x;translated.y=to.y;translated.z=to.z;
                    const bool unchanged=std::ranges::equal(next.components,displayed_preview->components,
                        [](const auto& a,const auto& b){return a.occurrence_id==b.occurrence_id&&a.placement==b.placement;});
                    bool reused=unchanged;
                    if(!reused&&translated==to&&std::ranges::equal(next.components,displayed_preview->components,
                            [&](const auto& a,const auto& b){return a.occurrence_id==b.occurrence_id&&
                                (a.occurrence_id==occurrence_id||a.placement==b.placement);})) {
                        const auto span=insertion_vertex_span(workspace_,reference_scene_prefix,next,occurrence_id);
                        kernel::Vec3 delta{to.x-from.x,to.y-from.y,to.z-from.z};
                        if(!reference_scene_prefix.occurrence_ids.empty())
                            delta=workspace_.occurrence_direction_to_scene(workspace_.displayed_document_id(),reference_scene_prefix,delta);
                        reused=viewer_->translate_prepared_occurrence(instance_path,delta,span.count,span.following);
                    }
                    if(reused) {
                        insertion->publication=viewer_->base_mesh_revision();
                        viewer_->set_transient_dimensions(std::move(dimensions));*dimensions_in_overlay=true;
                        *displayed_preview=std::move(next);
                        preview_input=retain_active_assembly_input(workspace_,*viewer_);
                        if(insertion->eligible)*label_scene=preview_input;
                        return;
                    }
                }
                // Solving may move followers as well as this occurrence. Keep
                // the base only if every resulting placement is exactly current.
                // The shared placement solver and its feedback still run.
                insertion->eligible=false;
                if(!current_preview && unchanged_presentation && no_reference_dimensions && no_previous_dimensions &&
                        retain_initial_scene && retain_initial_scene() &&
                        viewer_->mesh().dimensions.empty() &&
                        std::ranges::equal(next.components,assembly->session.document().components,
                            [](const auto& a,const auto& b){return a.placement==b.placement;})) {
                    viewer_->set_transient_dimensions(std::move(dimensions));
                    *dimensions_in_overlay=true;
                    return;
                }
                if(*dimensions_in_overlay) {
                    viewer_->set_transient_dimensions({});
                    *dimensions_in_overlay=false;
                }
                auto scene = reference_scene_prefix.occurrence_ids.empty()
                    ? next.build_scene()
                    : workspace_.build_scene_with_assembly_override(
                        workspace_.displayed_document_id(), reference_scene_prefix, next);
                if(reference_scene_prefix.occurrence_ids.empty())for(const auto& sketch:next.sketches) {
                    const auto* owner=next.find_sketch_container(sketch.owner_container_id);
                    if(!owner||owner->suppressed||sketch.suppressed)continue;
                    auto wire=sketch.viewer_mesh();
                    sketch.filter_hidden_3d_geometry(wire);
                    keep_only_inactive_sketch_profile(wire,owner->id);
                    append_mesh(scene,std::move(wire));
                }
                // Keep the command's temporary coordinates out of the native
                // packet even when passive siblings have mate dimensions.
                const bool overlay_dimensions=std::ranges::all_of(scene.dimensions,[](const auto& dimension) {
                    return dimension.reference.semantic_key.starts_with("placement-reference:");
                });
                if(!overlay_dimensions)scene.dimensions.insert(scene.dimensions.end(),
                    std::make_move_iterator(dimensions.begin()),std::make_move_iterator(dimensions.end()));
                viewer_->set_mesh(std::move(scene), false);
                if(overlay_dimensions){viewer_->set_transient_dimensions(std::move(dimensions));*dimensions_in_overlay=true;}
                *displayed_preview=std::move(next);preview_input=retain_active_assembly_input(workspace_,*viewer_);
            } catch (const std::exception& error) {
                if(*replacement&&!unchanged_presentation) {
                    // Show replacement topology for repair even if an old face is missing.
                    auto scene=reference_scene_prefix.occurrence_ids.empty()?next.build_scene():
                        workspace_.build_scene_with_assembly_override(workspace_.displayed_document_id(),reference_scene_prefix,next);
                    viewer_->set_transient_dimensions({});
                    viewer_->set_mesh(std::move(scene),false);
                    *dimensions_in_overlay=false;
                    insertion->eligible=false;
                }
                dialog->set_placement_error(QObject::tr(error.what()));
            }
        });
    if(!pending_source_file.isEmpty())select_source(pending_source_file);
    connect(dialog, &QObject::destroyed, this, [this, retain_initial_scene, dimensions_in_overlay, restore_cancelled_insertion, insertion, displayed_preview] {
        if(*dimensions_in_overlay)viewer_->set_transient_dimensions({});
        properties_dialog_ = nullptr;
        properties_dialog_instance_path_.clear();
        component_placement_dialog_ = nullptr;
        component_placement_assembly_document_id_.clear();
        component_placement_occurrence_id_.clear();
        pending_component_placement_index_.reset();
        component_placement_auto_advance_ = false;
        tree_->setProperty("commandSelectionActive", false);
        viewer_->set_selection_contract({});
        viewer_->set_candidate_filter({});
        viewer_->clear_selection();
        viewer_->set_constraint_reference_highlights({}, {});
        viewer_->set_editing_origin_visible(false);
        viewer_->set_component_origin_handle(std::nullopt);
        component_drag_document_.reset();component_drag_preview_.reset();
        component_drag_occurrence_id_.clear();component_drag_document_id_.clear();component_drag_instance_path_.clear();
        preserve_view_on_refresh_ = true;
        // The staged root already inventoried every path. Changing only
        // placement cannot change that set. Refresh still reads the styles
        // and any newer source generation invalidates this stamp normally.
        if(!insertion->parent&&appearance_preview_paths_&&
                appearance_preview_paths_->source==insertion->root_identity&&
                appearance_preview_paths_->generation==insertion->staged_generation&&
                insertion->current(workspace_,*viewer_,*displayed_preview))
            appearance_preview_paths_->generation=workspace_.open_assembly(insertion->root_id)->session.data_generation();
        refresh_scene({},true,[this,retain_initial_scene,restore_cancelled_insertion,insertion,displayed_preview] {
            // Insertion Cancel reinstates its original owner session before
            // this handler. Check the original scene after source refresh.
            if(restore_cancelled_insertion && restore_cancelled_insertion())return true;
            if(insertion->current(workspace_,*viewer_,*displayed_preview)) {
                if(insertion->parent)prepare_active_assembly_references(workspace_,*viewer_);
                return true;
            }
            return retain_initial_scene && retain_initial_scene();
        });
    });
    connect(dialog,&QObject::destroyed,this,[this,source_replaced,
            owner=address->owner_assembly_document_id,displayed=workspace_.displayed_document_id(),
            active_path=workspace_.active_occurrence_path()] {
        if(!*source_replaced)return;
        // The shared guide collects only the immediate owning Assembly's
        // unresolved references and opens its existing component editor.
        QTimer::singleShot(0,this,[this,owner,displayed,active_path] {
            if(workspace_.active_document_id()==owner&&workspace_.displayed_document_id()==displayed&&
                    workspace_.active_occurrence_path()==active_path)show_reference_repair(false);
        });
    });
    bind_local_origin_selection(dialog);
    dialog->show();
    if (start_reference_entry)
        start_component_placement_reference_selection(0, true, true);
}

} // namespace zima::app
