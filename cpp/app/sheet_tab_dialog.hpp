#pragma once
#include "sheet_anchor_controls.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/document/sheet_tab.hpp>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QLabel>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {
class SheetTabDialog final : public ui::PropertiesSubWindow {
    document::HistoryContainer feature_;
    std::map<std::string,QString> names_;
    QTableWidget* table_{};
    QLineEdit* name_{};
    QDoubleSpinBox* offset_{};
    QCheckBox* end_{};
    QButtonGroup* anchors_{};
    // Keep the native midpoint offset. At either end the full strip must
    // fit inside the surviving neutral arc, including after a width edit.
    double travel() const {
        const auto& t=feature_.sheet_tab;
        return t.rim ? (t.rim->upper-t.rim->lower-t.width)*.5 : 0.;
    }
    void sync_anchors() {
        const auto& tab=feature_.sheet_tab;
        const double limit=travel();
        const bool bound=tab.rim&&!tab.rim->missing&&names_.contains(tab.source_id);
        static_cast<QWidget*>(anchors_->parent())->setVisible(bound);
        if(!bound)return;
        const bool fits=limit>1.e-9&&limit<=offset_->maximum();
        anchors_->button(sheet_anchor::First)->setEnabled(fits);
        anchors_->button(sheet_anchor::Last)->setEnabled(fits);
        // Custom offsets use the midpoint as their datum, including on reopen.
        const auto anchor=fits&&std::abs(tab.offset+limit)<1.e-9?sheet_anchor::First:
            fits&&std::abs(tab.offset-limit)<1.e-9?sheet_anchor::Last:sheet_anchor::Middle;
        anchors_->button(anchor)->setChecked(true);
    }
    void align(int position) {
        const double limit=std::max(0.,travel());
        set_offset(position==sheet_anchor::First?-limit:position==sheet_anchor::Last?limit:0.);
        sync_anchors();
    }
    bool entering_{},inspect_{};
    std::function<void(document::HistoryContainer)> commit_;
    bool submit() override {
        if(feature_.sheet_tab.source_id.empty())return false;
        auto pending=feature_;
        pending.name=name_->text().trimmed().toStdString();
        commit_(std::move(pending));
        return true;
    }
    void set_offset(double value) {
        const QSignalBlocker block(offset_);
        offset_->setValue(value);
        feature_.sheet_tab.offset=value;
    }
    void refresh() {
        const auto& id=feature_.sheet_tab.source_id;
        const bool present=available(id)&&(!feature_.sheet_tab.rim||!feature_.sheet_tab.rim->missing);
        sync_anchors();
        end_->setVisible(present&&!feature_.sheet_tab.rim);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(!id.empty());
        end_->setEnabled(present);offset_->setEnabled(present);
        auto* arrow=ui::build_reference_row_indicator([this]{
            feature_.sheet_tab.source_id.clear();
            feature_.sheet_tab.rim.reset();
            inspect_=false;entering_=true;
            set_offset(0.);refresh();
        });
        ui::set_reference_row_populated(arrow,!id.empty());
        table_->setCellWidget(0,0,ui::centered_cell_widget(arrow));
        const auto label=present?names_.at(id)+QStringLiteral(" · ")+
            (feature_.sheet_tab.second_end?tr("Second axial end"):tr("First axial end")):
            tr("Select a circular edge of an open cylindrical sheet.");
        auto* field=new ui::ReferenceCellItem(label);
        if(!id.empty())field->set_reference(QString::fromStdString(id));
        if(!id.empty()&&!present)field->set_missing(true);
        field->set_active_input(entering_);field->set_inspected(inspect_&&present);
        table_->setItem(0,1,field);
        auto* eye=ui::build_reference_inspection_button(present,inspect_&&present,[this](bool on){inspect_=on;refresh();});
        table_->setCellWidget(0,2,ui::centered_cell_widget(eye));
        if(selection_changed)selection_changed();
    }
public:
    std::function<void()> selection_changed;
    SheetTabDialog(document::HistoryContainer feature,std::map<std::string,QString> names,
            std::function<void(document::HistoryContainer)> commit,QWidget* owner)
        :PropertiesSubWindow(tr("Transition tab"),owner),feature_(std::move(feature)),
          names_(std::move(names)),commit_(std::move(commit)) {
        setAttribute(Qt::WA_DeleteOnClose);setObjectName("sheetTabDialog");setProperty("originSelectionBound",true);
        auto* form=new QFormLayout;
        name_=new QLineEdit(QString::fromStdString(feature_.name),this);
        name_->setObjectName("sheetTabName");form->addRow(tr("Název"),name_);
        table_=new QTableWidget(1,3,this);table_->setObjectName("sheetTabSource");
        table_->setHorizontalHeaderLabels({QString{},tr("Circular edge"),QString{}});
        table_->setColumnWidth(0,32);table_->setColumnWidth(2,32);
        table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
        table_->setSelectionMode(QAbstractItemView::NoSelection);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        ui::install_reference_cell_delegate(table_);
        table_->verticalHeader()->show();table_->verticalHeader()->setDefaultSectionSize(34);
        table_->setFixedHeight(table_->horizontalHeader()->sizeHint().height()+40);form->addRow(table_);
        connect(table_,&QTableWidget::cellClicked,this,[this](int,int column){if(column==1){entering_=true;refresh();}});
        auto* row=sheet_anchor::make_row(this,"sheetTab",[this](int position){
            const auto previous=feature_.sheet_tab.offset;
            align(position);
            if(previous!=feature_.sheet_tab.offset&&selection_changed)selection_changed();
        });
        anchors_=row->findChild<QButtonGroup*>();
        anchors_->button(sheet_anchor::Middle)->setToolTip(tr("Střed hrany"));
        form->addRow(row);
        auto& tab=feature_.sheet_tab;
        const auto number=[&](const char* key,const QString& text,double& value,double minimum) {
            auto* control=new QDoubleSpinBox(this);control->setObjectName(key);
            control->setRange(minimum,1000000.);control->setDecimals(6);
            control->setValue(value);control->setKeyboardTracking(false);form->addRow(text,control);
            connect(control,&QDoubleSpinBox::valueChanged,this,[this,&value](double v){
                value=v;
                const auto& tab=feature_.sheet_tab;
                const int position=anchors_->checkedId();
                if(&value==&tab.width&&tab.rim&&!tab.rim->missing&&
                    (position==sheet_anchor::First||position==sheet_anchor::Last))align(position);
                else sync_anchors();
                if(selection_changed)selection_changed();
            });
            return control;
        };
        offset_=number("sheetTabOffset",tr("Offset from arc midpoint"),tab.offset,-1000000.);
        number("sheetTabWidth",tr("Width on neutral arc"),tab.width,.000001);
        number("sheetTabHeight",tr("Výška"),tab.height,.000001);
        end_=new QCheckBox(tr("Second axial end"),this);
        end_->setObjectName("sheetTabEnd");end_->setChecked(tab.second_end);form->addRow(end_);
        connect(end_,&QCheckBox::toggled,this,[this](bool on){feature_.sheet_tab.second_end=on;refresh();});
        auto* info=new QLabel(tr("The flat blank is approximate. Forming stretches the sides."),this);
        info->setWordWrap(true);form->addRow(info);
        content_layout()->addLayout(form);set_initial_size({480,410});
        entering_=!available(tab.source_id);refresh();
    }
    const document::HistoryContainer& definition()const{return feature_;}
    bool selecting()const{return entering_;}
    void end_entry(){entering_=false;refresh();}
    bool available(const std::string& id)const{return names_.contains(id);}
    void select_rim(const std::string& id,bool second,const document::SheetTabRim& binding) {
        if(!entering_||!available(id))return;
        feature_.sheet_tab.source_id=id;
        feature_.sheet_tab.second_end=second;
        const QSignalBlocker block(end_);
        end_->setChecked(second);
        feature_.sheet_tab.rim=binding;
        set_offset(0.);
        entering_=false;inspect_=false;refresh();
    }
    bool inspecting()const{return inspect_;}
};
}
