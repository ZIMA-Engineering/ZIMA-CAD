#pragma once
#include "work_plane_selection.hpp"
#include <QEvent>

namespace zima::app {
// Feature-only extension of the existing View field. Plane presets and input
// dispatch remain owned by WorkPlaneSelector; FEM/Holes controls stay unchanged.
class ProfileSketchInput final : public QObject {
public:
    std::function<void()> clear;
    std::function<void(bool)> inspect;
    explicit ProfileSketchInput(WorkPlaneSelector* selector):QObject(selector),selector_(selector) {
        view_=selector->findChild<QTableWidget*>(selector->combo->objectName()+"View");
        QObject::disconnect(view_,&QTableWidget::cellClicked,selector,nullptr);
        view_->clearContents();view_->setColumnCount(4);
        view_->horizontalHeader()->setMinimumSectionSize(0);
        view_->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        view_->setColumnWidth(0,24);view_->setColumnWidth(1,28);view_->setColumnWidth(3,32);
        view_->verticalHeader()->setMinimumSectionSize(34);view_->verticalHeader()->setDefaultSectionSize(34);
        view_->setRowHeight(0,34);view_->setFixedHeight(34+2*view_->frameWidth());
        view_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        view_->setItem(0,0,new QTableWidgetItem("1"));
        indicator_=ui::build_reference_row_indicator([this]{if(clear)clear();});
        view_->setCellWidget(0,1,indicator_);
        field_=new ui::ReferenceCellItem;view_->setItem(0,2,field_);
        eye_=ui::build_reference_inspection_button(false,false,[this](bool on){
            field_->set_inspected(on);view_->viewport()->update();if(inspect)inspect(on);
        });
        view_->setCellWidget(0,3,ui::centered_cell_widget(eye_));
        connect(view_,&QTableWidget::cellClicked,this,[this](int,int column){
            if((column==2||(column==1&&!populated_))&&selector_->request)selector_->request();
        });
        selector_->installEventFilter(this);set_source({},false);
    }
    void set_source(const QString& label,bool missing) {
        populated_=!label.isEmpty();label_=label;
        if(populated_)field_->set_reference(label);else field_->clear_reference();
        field_->set_missing(missing);ui::set_reference_row_populated(indicator_,populated_);
        const QSignalBlocker blocker(eye_);eye_->setChecked(false);eye_->setEnabled(populated_&&!missing);
        field_->set_inspected(false);retranslate();view_->viewport()->update();
    }
    void end_inspection() {
        if(!eye_->isChecked())return;eye_->setChecked(false);
    }
    WorkPlaneSelector* selector()const{return selector_;}
private:
    WorkPlaneSelector* selector_{};QTableWidget* view_{};
    QWidget* indicator_{};ui::ReferenceCellItem* field_{};QToolButton* eye_{};
    bool populated_{};QString label_;
    void retranslate() {
        field_->setText(populated_?label_:tr("Ve View…"));
        view_->setToolTip(tr("Select a plane or a source Sketch in the View."));
        indicator_->findChild<QPushButton*>()->setToolTip(tr("Remove the source Sketch assignment."));
    }
    bool eventFilter(QObject* object,QEvent* event)override {
        if(event->type()==QEvent::LanguageChange)retranslate();
        return QObject::eventFilter(object,event);
    }
};
}
