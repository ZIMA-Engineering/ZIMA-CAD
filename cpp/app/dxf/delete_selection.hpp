#pragma once
#include "drawing.hpp"
#include <zima/ui/reference_cell.hpp>
#include <QHeaderView>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <algorithm>
#include <functional>

namespace zima::app::dxf {
// Keep the selected identities, but only allocate row controls for the
// visible part of a potentially very large window selection.
class DeleteSelection final:public QTableWidget {
    QList<int> ids;
    QMap<int,int> visibleRows;
    const Drawing& drawing;
    bool syncing=false;
    static QString description(const dxf::Shape& s){
        switch(s.kind){
        case Kind::Point:return tr("Bod");
        case Kind::Line:return tr("Úsečka");
        case Kind::Circle:return tr("Kružnice");
        case Kind::Arc:return tr("Oblouk");
        case Kind::Polyline:return tr("Lomená čára");
        case Kind::Spline:return tr("B-spline");
        case Kind::Block:return s.name;
        case Kind::Dimension:return tr("Kóta");
        case Kind::Text:return tr("Text");
        case Kind::Triangle:return tr("Trojúhelník");
        case Kind::Hatch:return tr("Hatch");
        case Kind::Ellipse:return tr("Elipsa");
        }
        return {};
    }
    void populate(){
        if(syncing)return;
        syncing=true;
        const int first=std::max(0,rowAt(0));
        const int end=std::min(rowCount(),first+2+viewport()->height()/verticalHeader()->defaultSectionSize());
        for(auto it=visibleRows.begin();it!=visibleRows.end();){
            const int row=it.key();
            if(row>=first&&row<end&&ids[row]==it.value()){++it;continue;}
            if(row<rowCount()){
                removeCellWidget(row,1);removeCellWidget(row,4);
                for(int col:{0,2,3})delete takeItem(row,col);
            }
            it=visibleRows.erase(it);
        }
        for(int row=first;row<end;++row){
            if(visibleRows.contains(row))continue;
            const int id=ids[row];
            const auto found=drawing.shapes.constFind(id);
            if(found==drawing.shapes.cend())continue;
            visibleRows.insert(row,id);
            const auto& shape=*found;
            setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
            auto* remove=ui::build_reference_row_indicator([this,id]{if(exclude)exclude(id);});
            ui::set_reference_row_populated(remove,true);
            remove->findChild<QPushButton*>()->setToolTip(tr("Remove from the list and keep in the drawing"));
            setCellWidget(row,1,remove);
            setItem(row,2,new QTableWidgetItem(description(shape)));
            item(row,2)->setToolTip(item(row,2)->text());
            auto* ref=new ui::ReferenceCellItem;
            const auto text=shape.layer+"   #"+QString::number(id);
            ref->set_reference(text);ref->setText(text);ref->set_inspected(inspected.contains(id));
            setItem(row,3,ref);
            auto* eye=ui::build_reference_inspection_button(true,inspected.contains(id),[this,row,id](bool on){
                if(visibleRows.value(row,-1)!=id)return;
                if(on)inspected.insert(id);else inspected.remove(id);
                static_cast<ui::ReferenceCellItem*>(item(row,3))->set_inspected(on);
                if(inspect)inspect();
            });
            setCellWidget(row,4,ui::centered_cell_widget(eye));
        }
        syncing=false;
    }
    void scrollContentsBy(int x,int y)override{QTableWidget::scrollContentsBy(x,y);populate();}
    void resizeEvent(QResizeEvent* e)override{QTableWidget::resizeEvent(e);populate();}
public:
    QSet<int> inspected;
    std::function<void(int)> exclude;
    std::function<void()> inspect;
    explicit DeleteSelection(const Drawing& source):QTableWidget(0,5),drawing(source){
        setObjectName("dxfDeleteSelection");
        horizontalHeader()->hide();verticalHeader()->hide();
        verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        verticalHeader()->setDefaultSectionSize(34);
        setSelectionMode(NoSelection);setEditTriggers(NoEditTriggers);
        horizontalHeader()->setMinimumSectionSize(22);
        setColumnWidth(0,26);setColumnWidth(1,38);setColumnWidth(2,136);setColumnWidth(4,38);
        horizontalHeader()->setSectionResizeMode(3,QHeaderView::Stretch);
        ui::install_reference_cell_delegate(this);
        setMinimumHeight(6*verticalHeader()->defaultSectionSize()+2*frameWidth());
    }
    QSize sizeHint()const override{
        return {QTableWidget::sizeHint().width(),minimumHeight()};
    }
    void sync(const QSet<int>& selection){
        inspected.intersect(selection);
        QSet<int> added=selection;
        ids.removeIf([&](int id){return !added.remove(id);});
        auto tail=added.values();
        std::sort(tail.begin(),tail.end());
        ids.append(tail);
        syncing=true;
        setRowCount(int(ids.size()));
        // Keep short lists compact without measuring thousands of cells.
        setColumnWidth(0,std::max(26,fontMetrics().horizontalAdvance(QString::number(rowCount()))+10));
        syncing=false;
        populate();
        if(!tail.isEmpty())scrollToBottom();
    }
};
}
