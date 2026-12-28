#include "assembly_workspace_window.hpp"
#include "fem_assembly_dialog.hpp"
#include "fem_condition_dialog.hpp"
#include "fem_source_catalog.hpp"
#include "workspace/workspace_internal.hpp"
#include <zima/workspace/assembly_fem_operations.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/workspace/assembly_fem_welds.hpp>
#include <zima/document/material_library.hpp>
#include "reference_display.hpp"
#include "fem_linear_statics.hpp"
#include <QDirIterator>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

namespace zima::app {
using namespace workspace_detail;
namespace {
#ifdef ZIMA_ENABLE_FEM_MESHER
assembly::FemWeldSelection read_weld_elasticity(const QString& root,const std::string& id,const std::string& material) {
    // Load on explicit selection only. A reopened study is independent of
    // subsequent catalogue edits and the original library directory.
    QDirIterator entries(root.isEmpty()?QStringLiteral("config/materials"):root,
        {"*.matz"},QDir::Files,QDirIterator::Subdirectories);
    QString path;
    while(entries.hasNext()) {
        entries.next();
        if(entries.fileInfo().completeBaseName()==QString::fromStdString(material)) {
            if(!path.isEmpty())throw std::invalid_argument("Multiple material files match this weld.");
            path=entries.filePath();
        }
    }
    if(!path.isEmpty())try {
        const auto data=document::load_material_library(std::filesystem::u8path(path.toStdString()));
        const auto elastic=fem_elastic_material({data.properties,data.units,{}});
        if(std::isfinite(elastic.young_MPa)&&elastic.young_MPa>0&&elastic.poisson>-1&&elastic.poisson<.5)
            return {id,material,elastic.young_MPa,elastic.poisson};
    }catch(const std::exception&){ /* Report one localized, actionable material error. */ }
    throw std::invalid_argument("Check Young's modulus and Poisson's ratio in the weld material.");
}
#endif
}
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
    auto catalog=std::make_shared<FemSourceCatalog>(FemSourceCatalog{sources});
    auto* dialog=new FemAssemblyDialog(initial,[this,edit,catalog](auto value){
        const auto* owner=workspace_.open_assembly(edit.document_id);
        if(!owner)throw std::invalid_argument("The Assembly changed while FEM properties were open.");
        const auto& doc=owner->session.document();
        for(const auto& selected:value.welds) {
            const auto it=std::ranges::find(doc.welds,selected.weld_id,&assembly::Weld::id);
            if(it==doc.welds.end()||!doc.history_visible(it->id)||it->suppressed||!it->calculated()||!it->route)
                throw std::invalid_argument("The selected weld is unavailable. Repair it or clear it in the FEM study.");
            if(it->definition.resistance()!=selected.spot||it->definition.material!=selected.material)
                throw std::invalid_argument("The weld material changed. Select the weld again in FEM properties.");
            workspace::fem_weld_supports(value,*it,catalog->bodies,
                [](const auto& body)->const kernel::BodyResult&{return body.geometry.get();});
        }
        static_cast<void>(workspace::commit_assembly_fem(workspace_,edit,std::move(value)));
        if(!edit.initial){assembly_fem_ids_[edit.document_id]=edit.study_id;document_application_modes_[edit.document_id]=ApplicationMode::Fem;}
    },this);
#ifdef ZIMA_ENABLE_FEM_MESHER
    const auto& doc=workspace_.open_assembly(edit.document_id)->session.document();
    const auto root=application_settings_.resolved_paths.value("Materials");
    unsigned number=0;
    for(const auto& weld:doc.welds) {
        ++number;
        const auto& d=weld.definition;
        std::optional<FemAssemblyDialog::WeldBodies> bodies;
        std::function<QString()> labels;
        if(!weld.suppressed&&weld.calculated()&&weld.route&&doc.history_visible(weld.id)) {
            FemAssemblyDialog::WeldBodies pair{};
            std::array<std::size_t,2> indices{};
            bool valid=true;
            for(unsigned i=0;i<2;++i) {
                const auto& face=d.faces[i];
                for(std::size_t j=0;j<sources.size();++j) {
                    const auto& item=sources[j];
                    if(!workspace::assembly_fem_owns_face(item.source,item.geometry.get(),face))continue;
                    if(!pair[i].body_id.empty()){valid=false;break;}
                    pair[i]=item.source;
                    indices[i]=j;
                }
                if(pair[i].body_id.empty())valid=false;
            }
            if(valid) {
                bodies=pair;
                // Use the owning Body even when the viewer currently shows a
                // result mesh. Reformat the labels on a language change.
                labels=[catalog,indices,faces=d.faces] {
                    QStringList names;
                    for(unsigned i=0;i<2;++i) {
                        const auto& item=catalog->bodies[indices[i]];
                        const kernel::FaceReference ref{faces[i].owner,faces[i].key,item.source.instance_path};
                        names<<QString::fromStdString(item.occurrence_name)+" / "+
                            reference_display_label(ref,item.geometry->mesh.original_references).value_or(tr("Plocha"));
                    }
                    return names.join("  ↔  ");
                };
            }
        }
        dialog->add_weld(weld.id,number,d.kind==assembly::WeldDefinition::Kind::Fillet,std::move(labels),
            d.material,bodies,[root,id=weld.id,material=d.material,spot=d.resistance()]{
                if(spot)return assembly::FemWeldSelection{id,{},0,0,true};
                return read_weld_elasticity(root,id,material);
            },d.is_spot()?d.count:0,d.size,d.kind==assembly::WeldDefinition::Kind::FlareBevel?1:d.kind==assembly::WeldDefinition::Kind::FlareV?2:0,d.is_seam());
    }
    for(const auto& old:initial.welds)
        if(std::ranges::find(doc.welds,old.weld_id,&assembly::Weld::id)==doc.welds.end())
            dialog->add_weld(old.weld_id,0,false,{},old.material,{},{});
#endif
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
        if(active!=was_active)viewer_->set_mesh(active?*offered:*base,
            !properties_dialog_||!properties_dialog_->property("externalAir").toBool());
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
    const bool air=properties_dialog_&&properties_dialog_->property("airBodyInput").toBool();
    const bool active=air||(dialog&&dialog->active_input())||(condition&&condition->assembly_targets()&&condition->assembly_targets()->active_input());
    if(!active||!item||!feature_reference_pick_)return false;
    viewer::ViewerCandidate candidate;candidate.owner_id=item->data(0,Qt::UserRole).toString().toStdString();
    candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
    const auto role=item->data(0,Qt::UserRole+3).toString();
    if(air&&(role=="part-body"||role=="part-body-boolean")&&candidate.instance_path.empty())
        candidate.instance_path=workspace_.active_occurrence_path();
    candidate.kind=role.endsWith("-occurrence")?viewer::CandidateKind::Occurrence:viewer::CandidateKind::Container;
    const auto pick=feature_reference_pick_;pick(candidate);return true;
}
}
