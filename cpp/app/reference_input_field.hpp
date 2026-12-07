#pragma once

#include <zima/ui/reference_cell.hpp>
#include <QHeaderView>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QToolButton>

namespace zima::app {
// Compact form-row presentation of the shared reference-entry controls.
// The command owns selection, inspection and the meaning of removal.
class ReferenceInputField final : public QTableWidget {
public:
    std::function<void()> request, clear;
    std::function<void(bool)> inspect;
    explicit ReferenceInputField(QWidget* parent,int number=1):QTableWidget(1,4,parent) {
        horizontalHeader()->hide();verticalHeader()->hide();
        setSelectionMode(QAbstractItemView::NoSelection);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        for(int column:{0,1,3}){horizontalHeader()->setSectionResizeMode(column,QHeaderView::Fixed);setColumnWidth(column,column==0?30:34);}
        horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        auto* order=new QTableWidgetItem(QString::number(number));order->setTextAlignment(Qt::AlignCenter);setItem(0,0,order);
        indicator_=ui::build_reference_row_indicator([this]{if(clear)clear();});
        indicator_->findChild<QPushButton*>()->setToolTip(tr("Vymazat referenci"));
        setCellWidget(0,1,ui::centered_cell_widget(indicator_));
        item_=new ui::ReferenceCellItem;setItem(0,2,item_);ui::install_reference_cell_delegate(this);
        eye_=ui::build_reference_inspection_button(false,false,[this](bool on){if(inspect)inspect(on);});
        setCellWidget(0,3,ui::centered_cell_widget(eye_));
        setRowHeight(0,34);setFixedHeight(34+2*frameWidth());
        connect(this,&QTableWidget::cellClicked,this,[this](int,int column){if(column==2&&request)request();});
    }
    void present(const QString& identity,const QString& label,bool active,bool inspected=false) {
        if(identity.isEmpty())item_->clear_reference();else item_->set_reference(identity);
        item_->setText(label);item_->setToolTip(label);item_->set_active_input(active);item_->set_inspected(inspected);
        // A required replaceable field has no remove action.
        indicator_->setVisible(identity.isEmpty()||bool(clear));
        ui::set_reference_row_populated(indicator_,!identity.isEmpty()&&bool(clear));
        const QSignalBlocker blocked(eye_);eye_->setVisible(bool(inspect));eye_->setEnabled(!identity.isEmpty());eye_->setChecked(inspected);
        viewport()->update();
    }
    ui::ReferenceCellItem* field()const{return item_;}
private:
    QWidget* indicator_{};ui::ReferenceCellItem* item_{};QToolButton* eye_{};
};
}
