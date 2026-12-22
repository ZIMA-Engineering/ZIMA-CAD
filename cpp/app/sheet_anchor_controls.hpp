#pragma once

#include "tool_button_style.hpp"
#include <zima/document/bend.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>

namespace zima::app {
namespace sheet_anchor {

enum Position { First, Middle, Last };

template<class Select>
QWidget* make_row(QWidget* parent,const QString& prefix,Select select) {
    auto* row=new QWidget(parent);
    row->setObjectName(prefix+"Anchors");
    auto* layout=new QHBoxLayout(row);
    layout->setContentsMargins(0,0,0,0);
    auto* group=new QButtonGroup(row);
    group->setObjectName(prefix+"AnchorGroup");
    const auto add=[&](Position position,const QString& name,const QString& text) {
        auto* button=new QPushButton(text,row);
        button->setObjectName(prefix+name);
        button->setCheckable(true);
        button->setStyleSheet(command_button_style().replace("QToolButton","QPushButton")
            .replace(":hover:enabled",":hover:enabled:!checked")
            .replace(":pressed:enabled",":pressed:enabled:!checked"));
        group->addButton(button,position);
        layout->addWidget(button,1);
        return button;
    };
    add(First,"FirstEndpoint",QObject::tr("První konec"));
    add(Middle,"Midpoint",QObject::tr("Střed hrany"))->setToolTip(
        QObject::tr("Umístit počátek do středu vybraného úseku hrany a kótovat od středu."));
    add(Last,"OtherEndpoint",QObject::tr("Druhý konec"));
    QObject::connect(group,&QButtonGroup::idClicked,row,select);
    row->hide();
    return row;
}

inline bool matches(const kernel::VertexReference& p,const document::ConstructionReference& ref) {
    return p.owner_id==ref.owner_id&&p.semantic_key==ref.semantic_key&&p.instance_path==ref.instance_path;
}

inline void refresh(QWidget* parent,const QString& prefix,bool attached,
        const std::vector<document::ConstructionReference>& refs,const kernel::ViewerReferenceGeometry& geometry) {
    auto* group=parent->findChild<QButtonGroup*>(prefix+"AnchorGroup");
    if(!group)return;
    const auto* edge=attached&&refs.size()>=3?document::current_sheet_attachment_edge(refs,geometry):nullptr;
    const bool ready=edge&&edge->edge_treatment_endpoint_references.size()==2;
    static_cast<QWidget*>(group->parent())->setVisible(ready);
    if(!ready)return;
    const auto& ends=edge->edge_treatment_endpoint_references;
    if(document::sheet_attachment_at_midpoint(refs))group->button(Middle)->setChecked(true);
    else if(matches(ends.front(),refs[2]))group->button(First)->setChecked(true);
    else if(matches(ends.back(),refs[2]))group->button(Last)->setChecked(true);
    else if(auto* button=group->checkedButton()) {
        group->setExclusive(false);button->setChecked(false);group->setExclusive(true);
    }
}

template<class Dialog>
void select(Dialog& dialog,int position,const std::vector<document::ConstructionReference>& refs,
        const kernel::ViewerReferenceGeometry& geometry) {
    if(refs.size()<3)return;
    const auto* edge=document::current_sheet_attachment_edge(refs,geometry);
    if(!edge||edge->edge_treatment_endpoint_references.size()!=2)return;
    const auto point=position==Middle?kernel::sheet_edge_midpoint_reference(edge->reference):
        edge->edge_treatment_endpoint_references[position==Last?1:0];
    if(matches(point,refs[2]))return;
    dialog.set_reference(2,{point.instance_path,point.owner_id,point.semantic_key},
        position==Middle?QObject::tr("Střed hrany"):QString::fromStdString(point.semantic_key));
}

inline void enable_plane(QWidget* selector,bool enabled) {
    for(auto* button:selector->findChildren<QToolButton*>(QString{},Qt::FindDirectChildrenOnly))
        button->setEnabled(enabled);
    if(auto* view=selector->findChild<QTableWidget*>())view->setEnabled(enabled);
}

} // namespace sheet_anchor
} // namespace zima::app
