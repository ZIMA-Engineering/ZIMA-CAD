#pragma once
#include "drawing.hpp"
#include "../resource_icon.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QTableWidget>
#include <cmath>
#include <functional>

namespace zima::app::dxf {

// The DXF has individual, editable INSERTs. A table consists only of adjoining
// rows of the same definition in its local coordinate frame.
struct AttributeGroup {
    QList<int> ids;
    QPointF step;
    bool rows()const{return !step.isNull();}
};

inline AttributeGroup attributeGroup(const Drawing& drawing,int id){
    AttributeGroup group{{id}};
    const auto& base=*drawing.shapes.constFind(id);
    if(!base.name.startsWith("ZE-BOM-")||!base.attributes.contains("ITEM"))return group;
    const auto def=drawing.blocks.constFind(base.name);
    if(def==drawing.blocks.cend())return group;
    double height=0.;
    for(const auto& part:def->members)if(part.kind==Kind::Line)
        for(auto point:part.points)height=std::max(height,point.y()-def->base.y());
    if(height<1.e-8)return group;
    const auto map=base.blockTransform(def->base);
    group.step=map.map(def->base+QPointF(0,height))-base.points.first();
    if(length(group.step)<1.e-7)return {{id}};
    QMap<int,int> matches;
    for(auto it=drawing.shapes.cbegin();it!=drawing.shapes.cend();++it){
        if(it->kind!=Kind::Block||it->name!=base.name||it->layer!=base.layer||it->radius!=base.radius||
            it->span!=base.span||it->start!=base.start||it->attributes.keys()!=base.attributes.keys())continue;
        const auto delta=it->points.first()-base.points.first();
        const auto index=std::round(QPointF::dotProduct(delta,group.step)/QPointF::dotProduct(group.step,group.step));
        if(std::abs(index)>drawing.shapes.size()||length(delta-index*group.step)>1.e-6)continue;
        if(matches.contains(int(index)))matches[int(index)]=-1;
        else matches.insert(int(index),it.key());
    }
    // A coincident duplicate has no unambiguous owner. Edit it in isolation.
    if(matches.value(0,-1)!=id)return {{id}};
    for(int k=-1;matches.value(k,-1)>=0;--k)group.ids.prepend(matches.value(k));
    for(int k=1;matches.value(k,-1)>=0;++k)group.ids.append(matches.value(k));
    return group;
}

class AttributeDialog final : public ui::PropertiesSubWindow {
    using Values=QMap<QString,QString>;
    using Save=std::function<bool(const QList<Values>&)>;
    Save save;
    QTableWidget* grid;
    bool rows;
    QStringList tags;
    QPushButton *up{},*down{};
    void append(const Values& values){
        const int row=grid->rowCount();grid->insertRow(row);
        for(int i=0;i<tags.size();++i)grid->setItem(row,i,new QTableWidgetItem(values.value(tags[i])));
    }
    void buttonsState(){
        up->setEnabled(grid->currentRow()>0);
        down->setEnabled(grid->currentRow()>=0&&grid->currentRow()+1<grid->rowCount());
    }
    void moveRow(int by){
        const int from=grid->currentRow(),to=from+by;
        if(from<0||to<0||to>=grid->rowCount())return;
        for(int c=0;c<grid->columnCount();++c){
            auto* item=grid->takeItem(from,c);
            grid->setItem(from,c,grid->takeItem(to,c));grid->setItem(to,c,item);
        }
        grid->setCurrentCell(to,0);buttonsState();
    }
public:
    AttributeDialog(QWidget* owner,const Drawing& drawing,const AttributeGroup& group,int selected,Save callback)
        :PropertiesSubWindow(group.rows()?tr("Bill of materials"):
            drawing.shapes.value(selected).name.startsWith("ZE-TITLE-")?tr("Title block"):tr("Vlastnosti"),owner),
          save(std::move(callback)),rows(group.rows()){
        setObjectName("dxfAttributeDialog");
        setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        set_initial_size(rows?QSize(950,410):QSize(500,475));
        const QMap<QString,QString> labels{
            {"NAME",tr("Název")},{"NUMBER",tr("Drawing number")},{"DRAWN_BY",tr("Drawn by")},
            {"DATE",tr("Date")},{"APPROVED_BY",tr("Approved by")},{"FORMAT",tr("Formát")},
            {"SCALE",tr("Scale")},{"MASS",tr("Mass")},{"QTY",tr("Quantity")},
            {"STOCK",tr("Stock")},{"MATERIAL",tr("Material")},{"ITEM",tr("Item number")}
        };
        const auto& instance=*drawing.shapes.constFind(selected);
        const auto values=instance.attributes;
        for(const auto& key:QStringList{"ITEM","NAME","NUMBER","STOCK","MATERIAL","MASS","QTY",
                                        "SCALE","FORMAT","DRAWN_BY","DATE","APPROVED_BY"})
            if(values.contains(key))tags<<key;
        for(const auto& key:values.keys())if(!tags.contains(key))tags<<key;
        grid=new QTableWidget;grid->setObjectName("dxfAttributes");
        grid->setSelectionMode(QAbstractItemView::SingleSelection);
        grid->setEditTriggers(QAbstractItemView::DoubleClicked|QAbstractItemView::SelectedClicked|
            QAbstractItemView::EditKeyPressed|QAbstractItemView::AnyKeyPressed);
        grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        grid->verticalHeader()->setDefaultSectionSize(34);
        content_layout()->addWidget(grid,1);
        auto* header=grid->horizontalHeader();
        if(!rows){
            grid->setColumnCount(2);grid->setRowCount(int(tags.size()));
            grid->setHorizontalHeaderLabels({tr("Položka"),tr("Hodnota")});
            header->setSectionResizeMode(0,QHeaderView::ResizeToContents);
            header->setSectionResizeMode(1,QHeaderView::Stretch);
            for(int i=0;i<tags.size();++i){
                auto* key=new QTableWidgetItem(labels.value(tags[i],tags[i]));
                key->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
                key->setData(Qt::UserRole,tags[i]);grid->setItem(i,0,key);
                grid->setItem(i,1,new QTableWidgetItem(values.value(tags[i])));
            }
            grid->setCurrentCell(0,1);return;
        }
        grid->setSelectionBehavior(QAbstractItemView::SelectRows);
        grid->setColumnCount(int(tags.size()));
        for(int i=0;i<tags.size();++i){
            auto* item=new QTableWidgetItem(labels.value(tags[i],tags[i]));
            item->setData(Qt::UserRole,tags[i]);grid->setHorizontalHeaderItem(i,item);
            header->resizeSection(i,std::max(header->fontMetrics().horizontalAdvance(item->text())+20,
                tags[i]=="NAME"||tags[i]=="NUMBER"?165:95));
        }
        header->setStretchLastSection(true);
        for(const int id:group.ids)append(drawing.shapes.value(id).attributes);
        auto* bar=new QHBoxLayout;content_layout()->addLayout(bar);
        auto button=[&](QString id,QString icon,QString text,auto action){
            auto* b=new QPushButton(resource_icon(icon),text);
            b->setObjectName(id);b->setAutoDefault(false);bar->addWidget(b);
            connect(b,&QPushButton::clicked,this,action);return b;
        };
        button("dxfAddRow","new",tr("Add row"),[this]{
            append({});grid->setCurrentCell(grid->rowCount()-1,0);buttonsState();
        });
        button("dxfRemoveRow","delete",tr("Remove row"),[this]{
            const int row=grid->currentRow();if(row<0)return;
            grid->removeRow(row);
            if(!grid->rowCount())append({});
            grid->setCurrentCell(std::min(row,grid->rowCount()-1),0);buttonsState();
        });
        bar->addStretch();
        up=button("dxfRowUp","arrow-up",tr("Nahoru"),[this]{moveRow(-1);});
        down=button("dxfRowDown","arrow-down",tr("Dolů"),[this]{moveRow(1);});
        up->setIcon(ui::reference_arrow_icon(Qt::UpArrow));
        down->setIcon(ui::reference_arrow_icon(Qt::DownArrow));
        connect(grid,&QTableWidget::currentCellChanged,this,[this]{buttonsState();});
        grid->setCurrentCell(int(group.ids.indexOf(selected)),0);buttonsState();
    }
    bool submit()override{
        grid->setFocus();
        QList<Values> result;
        for(int r=0;r<(rows?grid->rowCount():1);++r){
            Values record;
            for(int i=0;i<tags.size();++i){
                const auto value=grid->item(rows?r:i,rows?i:1)->text().trimmed();
                if(value.size()>240||value.contains('\n')||value.contains('\r')||value.contains(QChar::Null)){
                    show_submission_error(tr("Use one line of up to 240 characters per field."));return false;
                }
                record.insert(tags[i],value);
            }
            result.append(record);
        }
        return save(result);
    }
};
}
