#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/document/sheet_tab.hpp>
#include <QCheckBox>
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
    bool entering_{},inspect_{};
    std::function<void(document::HistoryContainer)> commit_;
    bool submit() override {
        auto pending=feature_;
        pending.name=name_->text().trimmed().toStdString();
        commit_(std::move(pending));
        return true;
    }
    void refresh() {
        const auto& id=feature_.sheet_tab.source_id;
        const bool present=available(id);
        auto* arrow=ui::build_reference_row_indicator([this]{entering_=true;refresh();});
        ui::set_reference_row_populated(arrow,false);
        table_->setCellWidget(0,0,ui::centered_cell_widget(arrow));
        auto* field=new ui::ReferenceCellItem(present?names_.at(id):tr("Select an open cylindrical sheet."));
        field->set_reference(QString::fromStdString(id));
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
        table_->setHorizontalHeaderLabels({QString{},tr("Rotační plech"),QString{}});
        table_->setColumnWidth(0,32);table_->setColumnWidth(2,32);
        table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
        table_->setSelectionMode(QAbstractItemView::NoSelection);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        ui::install_reference_cell_delegate(table_);
        table_->verticalHeader()->show();table_->verticalHeader()->setDefaultSectionSize(34);
        table_->setFixedHeight(table_->horizontalHeader()->sizeHint().height()+40);form->addRow(table_);
        connect(table_,&QTableWidget::cellClicked,this,[this](int,int column){if(column==1){entering_=true;refresh();}});
        auto& tab=feature_.sheet_tab;
        const auto number=[&](const char* key,const QString& text,double& value,double minimum) {
            auto* control=new QDoubleSpinBox(this);control->setObjectName(key);
            control->setRange(minimum,1000000.);control->setDecimals(6);
            control->setValue(value);control->setKeyboardTracking(false);form->addRow(text,control);
            connect(control,&QDoubleSpinBox::valueChanged,this,[this,&value](double v){value=v;if(selection_changed)selection_changed();});
        };
        number("sheetTabOffset",tr("Offset from arc midpoint"),tab.offset,-1000000.);
        number("sheetTabWidth",tr("Width on neutral arc"),tab.width,.000001);
        number("sheetTabHeight",tr("Výška"),tab.height,.000001);
        auto* end=new QCheckBox(tr("Second axial end"),this);
        end->setObjectName("sheetTabEnd");end->setChecked(tab.second_end);form->addRow(end);
        connect(end,&QCheckBox::toggled,this,[this](bool on){feature_.sheet_tab.second_end=on;if(selection_changed)selection_changed();});
        auto* info=new QLabel(tr("The flat blank is approximate. Forming stretches the sides."),this);
        info->setWordWrap(true);form->addRow(info);
        content_layout()->addLayout(form);set_initial_size({440,372});
        entering_=!available(tab.source_id);refresh();
    }
    const document::HistoryContainer& definition()const{return feature_;}
    bool selecting()const{return entering_;}
    void end_entry(){entering_=false;refresh();}
    bool available(const std::string& id)const{return names_.contains(id);}
    void toggle(const std::string& id) {
        if(!entering_||!available(id))return;
        feature_.sheet_tab.source_id=id;entering_=false;inspect_=false;refresh();
    }
    std::vector<std::string> highlighted()const {
        return inspect_?std::vector<std::string>{feature_.sheet_tab.source_id}:std::vector<std::string>{};
    }
};
}
