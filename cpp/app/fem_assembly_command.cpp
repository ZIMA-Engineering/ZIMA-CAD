#include "assembly_workspace_window.hpp"
#include "fem_assembly_dialog.hpp"
#include "fem_condition_dialog.hpp"
#include "fem_source_catalog.hpp"
#include "workspace/workspace_internal.hpp"
#include <zima/workspace/assembly_fem_operations.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

namespace zima::app {
using namespace workspace_detail;
const assembly::FemStudy* AssemblyWorkspaceWindow::active_assembly_fem_study()const {
    const auto& id=workspace_.active_document_id();const auto* owner=workspace_.open_assembly(id);
    const auto selected=assembly_fem_ids_.find(id);if(!owner||selected==assembly_fem_ids_.end())return nullptr;
    const auto& studies=owner->session.document().fem_studies;
    const auto found=std::ranges::find(studies,selected->second,&assembly::FemStudy::id);
    return found==studies.end()?nullptr:&*found;
}
std::string AssemblyWorkspaceWindow::active_fem_id()const {
    if(const auto* part=workspace_.open_part(workspace_.active_document_id()))return part->session.document().body_history.active_body_id();
    const auto* study=active_assembly_fem_study();return study?study->id:std::string{};
}
const document::FemDefinition* AssemblyWorkspaceWindow::current_fem_definition(std::optional<document::FemDefinition>& converted)const {
    if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
        const auto* body=part->session.document().body_history.find(part->session.document().body_history.active_body_id());
        return body&&body->fem?&*body->fem:nullptr;
    }
    if(const auto* study=active_assembly_fem_study()){converted=assembly::fem_calculation_definition(*study);return &*converted;}
    return nullptr;
}
void AssemblyWorkspaceWindow::activate_assembly_fem(const std::string& id) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    const auto* owner=workspace_.open_assembly(workspace_.active_document_id());if(!owner)return;
    if(std::ranges::find(owner->session.document().fem_studies,id,&assembly::FemStudy::id)==owner->session.document().fem_studies.end())return;
    const bool already=active_fem_body();assembly_fem_ids_[workspace_.active_document_id()]=id;
    update_application_actions();set_active_application(ApplicationMode::Fem);
    if(already){preserve_view_on_refresh_=true;refresh_scene();}
}
void AssemblyWorkspaceWindow::remove_assembly_fem(const std::string& id) {
    if(properties_dialog_)return;
    try {
        const auto edit=workspace::prepare_assembly_fem_edit(workspace_,workspace_.active_document_id(),id);
        if(workspace::remove_assembly_fem(workspace_,edit)) {
            if(assembly_fem_ids_[edit.document_id]==id)assembly_fem_ids_.erase(edit.document_id);
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        }
    }catch(const std::exception& e){state_->setText(tr(e.what()));}
}
void AssemblyWorkspaceWindow::show_assembly_fem_properties(const std::string& id) {
    if(properties_dialog_){properties_dialog_->raise();return;}
    workspace::AssemblyFemEdit edit;std::vector<workspace::AssemblyFemPublishedBody> sources;
    try {
        edit=workspace::prepare_assembly_fem_edit(workspace_,workspace_.active_document_id(),id);
        sources=workspace::assembly_fem_published_bodies(workspace_,edit.document_id);
    }catch(const std::exception& e){state_->setText(tr(e.what()));return;}
    auto initial=edit.initial.value_or(assembly::FemStudy{});initial.id=edit.study_id;
    if(!edit.initial) {
        const auto& studies=workspace_.open_assembly(edit.document_id)->session.document().fem_studies;
        for(unsigned n=1;;++n){initial.name=tr("FEM").toStdString()+" "+std::to_string(n);
            if(std::ranges::none_of(studies,[&](const auto& value){return value.name==initial.name;}))break;}
    }
    auto* dialog=new FemAssemblyDialog(initial,[this,edit](auto value){
        static_cast<void>(workspace::commit_assembly_fem(workspace_,edit,std::move(value)));
        if(!edit.initial){assembly_fem_ids_[edit.document_id]=edit.study_id;document_application_modes_[edit.document_id]=ApplicationMode::Fem;}
    },this);
    auto catalog=std::make_shared<FemSourceCatalog>(FemSourceCatalog{sources});
    dialog->set_catalog([catalog](const auto& value){return catalog->label(value);},[catalog](const auto& value){return catalog->available(value);});
    properties_dialog_=dialog;properties_dialog_instance_path_=workspace_.active_occurrence_path();
    if(id.empty()) {
        dialog->setProperty("creationApplication",static_cast<int>(ApplicationMode::Fem));
        update_application_actions();rebuild_application_toolbar();
    }
    dialog->changed=bind_assembly_fem_source_picker(std::move(sources),[dialog]{return dialog->active_input();},
        [dialog]{return dialog->selecting_whole_part();},[dialog](const auto& value){return dialog->accept_source(value);},
        [dialog]{return dialog->inspected_sources();},[dialog]{dialog->end_input();});
    connect(dialog,&QDialog::finished,this,[this]{
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();feature_reference_pick_={};feature_reference_end_={};
        viewer_->set_transient_edges({});viewer_->set_original_container_selection(false);viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();
        tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });dialog->show();dialog->changed();
}
std::function<void()> AssemblyWorkspaceWindow::bind_assembly_fem_source_picker(
        std::vector<workspace::AssemblyFemPublishedBody> sources,std::function<bool()> active_input,
        std::function<bool()> whole_part,std::function<bool(const assembly::FemSourceSelection&)> accept,
        std::function<std::vector<assembly::FemSourceSelection>()> inspected,std::function<void()> end_input) {
    // One prepared packet supplies selection and inspection for the entire
    // dialog. Opening it does not refresh sources, solve mates or invoke OCCT.
    const auto prefix=workspace_.active_occurrence_path();
    auto base=std::make_shared<kernel::ViewerMesh>(viewer_->mesh());auto offered=std::make_shared<kernel::ViewerMesh>(*base);
    const auto transform=[this,prefix](auto p){return prefix.empty()?p:workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),assembly::InstancePath::decode(prefix),p);};
    const auto full_path=[prefix](const std::string& path){return kernel::ReferencePathPrefix(prefix)(path);};
    // Inactive Parts ordinarily expose only their Origin. This command needs
    // read-only result-Body rows without activating or loading their history.
    const FemSourceCatalog catalog{sources};
    for(const auto& source:sources) {
        const auto path=QString::fromStdString(full_path(source.source.instance_path));
        QTreeWidgetItem* occurrence{};bool existing=false;
        for(QTreeWidgetItemIterator it(tree_);*it;++it)if((*it)->data(0,Qt::UserRole+1).toString()==path) {
            if((*it)->data(0,Qt::UserRole+3).toString()=="part-occurrence")occurrence=*it;
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==source.source.body_id)existing=true;
        }
        if(!occurrence||existing)continue;
        auto* body=new QTreeWidgetItem(occurrence,{source.body_name.empty()?catalog.label(source.source):QString::fromStdString(source.body_name)});
        body->setData(0,Qt::UserRole,QString::fromStdString(source.source.body_id));
        body->setData(0,Qt::UserRole+1,path);
        body->setData(0,Qt::UserRole+2,QString::fromStdString(source.source.source_document_id));
        body->setData(0,Qt::UserRole+3,"assembly-fem-source-body");
        body->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);body->setIcon(0,resource_icon("result-body"));
    }
    for(const auto& item:sources) {
        const auto& mesh=item.geometry->mesh;const auto offset=std::uint32_t(offered->original_references.vertices.size());
        for(auto p:mesh.vertices)offered->original_references.vertices.push_back(transform(p));
        for(auto i:mesh.triangles)offered->original_references.triangles.push_back(offset+i);
        const kernel::FaceReference reference{item.source.body_id,"container:display",full_path(item.source.instance_path)};
        offered->original_references.triangle_references.insert(offered->original_references.triangle_references.end(),mesh.triangles.size()/3,reference);
        for(auto edge:mesh.edges){edge.reference={reference.owner_id,reference.semantic_key,reference.instance_path};edge.display_owner_id=item.source.body_id;for(auto& p:edge.points)p=transform(p);
            if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=transform(p);if(edge.annotation)kernel::transform_annotation(*edge.annotation,transform);
            offered->original_references.edges.push_back(std::move(edge));}
    }
    auto offering=std::make_shared<std::optional<bool>>();
    return [this,sources,base,offered,offering,transform,full_path,active_input,whole_part,accept,inspected,end_input] {
        const bool active=active_input(),was_active=offering->value_or(false);
        if(active!=was_active)viewer_->set_mesh(active?*offered:*base);
        *offering=active;
        const auto resolve=[sources,full_path,whole=whole_part()](const viewer::ViewerCandidate& c)->std::optional<assembly::FemSourceSelection> {
            for(const auto& item:sources)if(full_path(item.source.instance_path)==c.instance_path&&
                    ((c.kind==viewer::CandidateKind::Container&&c.owner_id==item.source.body_id)||(whole&&c.kind==viewer::CandidateKind::Occurrence)))return item.source;
            return {};
        };
        if(active||was_active) {
            viewer_->set_original_container_selection(active);viewer_->set_selection_contract(active?std::vector{viewer::CandidateKind::Container,viewer::CandidateKind::Occurrence}:std::vector<viewer::CandidateKind>{});
            viewer_->set_candidate_filter([active,resolve](const auto& c){return active&&resolve(c).has_value();});tree_->setProperty("commandSelectionActive",active);
            feature_reference_pick_={};if(active)feature_reference_pick_=[this,accept,resolve](const auto& c){if(auto value=resolve(c))if(accept(*value)){viewer_->clear_selection();tree_->clearSelection();}};
            feature_reference_end_=active?end_input:std::function<void()>{};
        }
        std::vector<kernel::ViewerEdge> inspection;
        for(const auto& selected:inspected())for(const auto& item:sources)if(item.source.instance_path==selected.instance_path&&
                item.source.source_document_id==selected.source_document_id&&(selected.body_id.empty()||selected.body_id==item.source.body_id))
            // MeshView applies the active document's transient frame once.
            for(auto edge:item.geometry->mesh.edges){edge.overlay=true;edge.color="#00D1FF";inspection.push_back(std::move(edge));}
        viewer_->set_transient_edges(std::move(inspection));
    };
}
bool AssemblyWorkspaceWindow::accept_assembly_fem_tree_reference(QTreeWidgetItem* item) {
    auto* dialog=dynamic_cast<FemAssemblyDialog*>(properties_dialog_);
    const auto* condition=dynamic_cast<FemConditionDialog*>(properties_dialog_);
    const bool active=(dialog&&dialog->active_input())||(condition&&condition->assembly_targets()&&condition->assembly_targets()->active_input());
    if(!active||!item||!feature_reference_pick_)return false;
    viewer::ViewerCandidate candidate;candidate.owner_id=item->data(0,Qt::UserRole).toString().toStdString();
    candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
    const auto role=item->data(0,Qt::UserRole+3).toString();
    candidate.kind=role.endsWith("-occurrence")?viewer::CandidateKind::Occurrence:viewer::CandidateKind::Container;
    const auto pick=feature_reference_pick_;pick(candidate);return true;
}
}
