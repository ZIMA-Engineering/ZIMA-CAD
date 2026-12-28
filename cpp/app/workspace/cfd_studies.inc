#include "workspace_internal.hpp"
#include "../simulation_analysis.hpp"
#include "../pipe_study.hpp"
#include "../air_source_placement.hpp"
#include <zima/kernel/stable_id.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QSignalBlocker>
#include <QScopedValueRollback>

namespace zima::app {
using namespace workspace_detail;
namespace {
using Study=document::CfdStudy;
const std::vector<Study>* study_rows(const workspace::Workspace& live,const std::string& id) {
    if(auto* state=live.open_part(id))return &state->session.document().cfd_studies;
    if(auto* state=live.open_assembly(id))return &state->session.document().cfd_studies;
    return nullptr;
}
bool change_study(workspace::Workspace& live,const std::string& owner,const Study& value,bool remove,const assembly::FemStudy* loads=nullptr) {
    auto update=[&](auto& next){
        auto& rows=next.cfd_studies;
        auto found=std::ranges::find(rows,value.id,&Study::id);
        if(remove) {
            if(found==rows.end())return false;
            rows.erase(found);
        } else if(found==rows.end())rows.push_back(value);
        else if(*found==value)return false;
        else *found=value;
        return true;
    };
    if(auto* state=live.open_part(owner)) {
        auto next=state->session.document();
        if(!update(next))return false;
        workspace::commit_part_document_metadata(live,owner,std::move(next));
    } else if(auto* state=live.open_assembly(owner)) {
        auto next=state->session.document();
        if(!update(next)&&!loads)return false;
        if(loads)next.fem_studies.push_back(*loads);
        state->session.commit(std::move(next));
    } else return false;
    return true;
}
// Bind only the named inputs of the three study editors. Never persist labels,
// widget pointers, translated text, viewer packets or transient solver outputs.
bool study_input(const QString& name) {
    return name.startsWith("air")||name.startsWith("tunnel")||name.startsWith("wing");
}
std::string study_choice(const QComboBox& box,int index) {
    const auto name=box.objectName();
    if(name=="airfoilSource"||name=="tunnelSource"||name=="tunnelInletSketch")
        return (box.itemData(index).toString()+"|"+box.itemData(index,Qt::UserRole+1).toString()).toStdString();
    return std::to_string(index);
}
void study_settings(QDialog& dialog, Study& row, bool restore) {
    if(dialog.objectName()=="pipeNetworkDialog"){pipe_settings(dialog,row,restore);return;}
    auto* source_dialog=dynamic_cast<AirSourcePlacement*>(&dialog);
    if(!restore&&source_dialog&&source_dialog->has_frame()) {
        row.settings["tunnelFrame"]=source_dialog->stored_frame();
        const auto inlet=source_dialog->stored_inlet();
        if(inlet.empty())row.settings.erase("tunnelRectangle");
        else row.settings["tunnelRectangle"]=inlet;
    }
    const auto option=[&](QWidget* w){return row.settings.find(w->objectName().toStdString());};
    for(auto* box:dialog.findChildren<QComboBox*>()) {
        const auto key=box->objectName();
        if(!study_input(key))continue;
        const bool source=key=="airfoilSource"||key=="tunnelSource";
        if(!source&&restore&&option(box)==row.settings.end())continue;
        auto& value=source?row.source:row.settings[key.toStdString()];
        if(!restore)value=study_choice(*box,box->currentIndex());
        else {
            int index=0;
            while(index<box->count()&&study_choice(*box,index)!=value)++index;
            if(index==box->count()) {
                box->setCurrentIndex(-1);
                box->setPlaceholderText(QObject::tr("Missing CFD source"));
                box->setToolTip(QObject::tr("Missing CFD source"));
            } else box->setCurrentIndex(index);
        }
    }
    const auto numbers=[&](const auto& controls) {
        for(auto* control:controls) {
            const auto key=control->objectName();
            if(!study_input(key))continue;
            if(!restore)row.settings[key.toStdString()]=QString::number(control->value(),'g',17).toStdString();
            else if(auto it=option(control);it!=row.settings.end()) {
                bool ok=false;
                const auto value=QString::fromStdString(it->second).toDouble(&ok);
                if(ok&&value>=control->minimum()&&value<=control->maximum())
                    control->setValue(static_cast<decltype(control->value())>(value));
            }
        }
    };
    numbers(dialog.findChildren<QDoubleSpinBox*>());
    numbers(dialog.findChildren<QSpinBox*>());
    if(restore&&source_dialog&&source_dialog->has_frame()&&row.settings.contains("tunnelRectangle"))
        source_dialog->set_inlet_sketch(sketcher::Sketch::from_serialized(row.settings.at("tunnelRectangle")));
    for(auto* control:dialog.findChildren<QCheckBox*>()) {
        const auto key=control->objectName();
        if(!study_input(key)||key=="airfoilExistingMesh")continue;
        if(!restore)row.settings[key.toStdString()]=control->isChecked()?"1":"0";
        else if(auto it=option(control);it!=row.settings.end())control->setChecked(it->second=="1");
    }
}
}
void AssemblyWorkspaceWindow::populate_cfd_studies(QTreeWidgetItem* parent,const std::vector<Study>& rows) {
    for(const auto& row:rows) {
        auto* child=new QTreeWidgetItem(parent,{QString::fromStdString(row.name)});
        child->setData(0,Qt::UserRole,QString::fromStdString(row.id));
        child->setData(0,Qt::UserRole+1,parent->data(0,Qt::UserRole+1));
        child->setData(0,Qt::UserRole+2,parent->data(0,Qt::UserRole+2));
        child->setData(0,Qt::UserRole+3,"cfd-study");
        child->setIcon(0,resource_tree_icon("cfd"));
    }
    if(!rows.empty())parent->setExpanded(true);
}
void AssemblyWorkspaceWindow::open_cfd_study(QTreeWidgetItem* item,bool remove) {
    if(!item||!item->parent()||properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
    const auto owner=item->data(0,Qt::UserRole+2).toString().toStdString();
    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
    const auto id=item->data(0,Qt::UserRole).toString().toStdString();
    if(active_application_!=ApplicationMode::Cfd||owner!=workspace_.active_document_id()||
        path!=workspace_.active_occurrence_path())activate_assembly_group(item->parent());
    if(active_application_!=ApplicationMode::Cfd||owner!=workspace_.active_document_id()||
        path!=workspace_.active_occurrence_path())return;
    const auto* rows=study_rows(workspace_,owner);if(!rows)return;
    const auto found=std::ranges::find(*rows,id,&Study::id);
    if(found==rows->end())return;
    if(remove) {
        if(change_study(workspace_,owner,*found,true)){
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        }
        return;
    }
    QScopedValueRollback<std::string> editing(editing_cfd_study_,id);
    const auto* name=found->kind=="pipe1d-v1"?"pipeNetworkAction":found->kind=="profile"?"airfoilFlowAction":found->kind=="wing"?"finiteWingAction":
        found->settings.contains("tunnelFrame")?"externalFlowAction":"windTunnelAction";
    if(auto* action=findChild<QAction*>(name))action->trigger();
}
void AssemblyWorkspaceWindow::bind_cfd_study(QDialog* dialog) {
    const auto owner=workspace_.active_document_id();
    const auto* rows=study_rows(workspace_,owner);if(!rows)return;
    Study row;
    if(!editing_cfd_study_.empty()) {
        auto found=std::ranges::find(*rows,editing_cfd_study_,&Study::id);
        if(found==rows->end())return;
        row=*found;
        study_settings(*dialog,row,true);
    } else {
        row.id=kernel::make_stable_id();
        row.kind=dialog->objectName()=="pipeNetworkDialog"?"pipe1d-v1":dialog->objectName()=="airfoilDialog"?"profile":dialog->objectName()=="finiteWingDialog"?"wing":"tunnel";
        const auto label=row.kind=="pipe1d-v1"?tr("Pipe network (1D)"):row.kind=="profile"?tr("2D study"):(row.kind=="wing"||dialog->property("externalAir").toBool())?tr("3D study"):tr("Wind tunnel");
        int number=0;
        do row.name=(label+QStringLiteral(" %1").arg(++number,2,10,QChar('0'))).toStdString();
        while(std::ranges::find(*rows,row.name,&Study::name)!=rows->end());
    }
    connect(dialog,&QDialog::finished,this,[this,owner,dialog,row](int code) mutable {
        // Publishing the Tree also updates the mode selector. At this
        // point the editor is closed, even before its cleanup slot runs.
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
        if(code!=QDialog::Accepted||owner!=workspace_.active_document_id()||dialog->property("transferToFem").toBool())return;
        for(auto* box:dialog->findChildren<QComboBox*>())
            if(study_input(box->objectName())&&box->currentIndex()<0)return;
        study_settings(*dialog,row,false);
        record_pressure_result(dialog,row);
        if(const auto* loads=pipe_pressure_study(dialog);change_study(workspace_,owner,row,false,loads)) {
            if(loads){preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();return;}
            // The calculation and viewer packet have not changed. Rebuilding
            // the scene here would discard the pressure/velocity field.
            refresh_tabs();
            const auto* rows=study_rows(workspace_,owner);
            const QSignalBlocker guard(tree_);
            for(QTreeWidgetItemIterator it(tree_);rows&&*it;++it) {
                auto* group=*it;
                if(group->data(0,Qt::UserRole+3)!="document-cfd"||
                    group->data(0,Qt::UserRole+2).toString().toStdString()!=owner)continue;
                qDeleteAll(group->takeChildren());
                populate_cfd_studies(group,*rows);
                break;
            }
        }
    });
}
}
