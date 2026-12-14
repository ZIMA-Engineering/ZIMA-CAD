#pragma once
#include "drawing.hpp"
#include "../dimension_properties_fields.hpp"
#include <QRegularExpression>
#include <QCheckBox>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QHeaderView>
#include <QToolButton>
#include <zima/ui/reference_cell.hpp>

namespace zima::app::dxf {
class DimensionDialog final : public ui::PropertiesSubWindow {
    DimensionTextFields* fields{};
    QComboBox *ends{},*style{};
    QDoubleSpinBox *height{},*arrow{},*scale{},*factor{};
    Style initial;
    QMap<QString,Style> choices;
    std::function<bool(Style)> commit;
    QVBoxLayout* column{};
    bool create;
    void applyStyle(const Style& s){
        initial=s;
        height->setValue(s.text);arrow->setValue(s.arrow);ends->setCurrentIndex(s.end);
        scale->setValue(s.scale);factor->setValue(s.valueScale);
        delete fields;
        fields=new DimensionTextFields(s.label(),this,true,false,false,true);
        column->insertWidget(0,fields);
        if(create){
            fields->findChild<QLineEdit*>("sketchDimensionDisplayText")->clear();
            fields->findChild<QLineEdit*>("sketchDimensionDisplayText")->setEnabled(false);
        }
    }
public:
    DimensionDialog(QWidget* owner,const Style& s,const QMap<QString,Style>& options,
                    bool createStyle,double measured,std::function<bool(Style)> accept)
        :PropertiesSubWindow(createStyle?tr("Dimension style"):tr("Vlastnosti kóty"),owner),
         choices(options),commit(std::move(accept)),create(createStyle){
        setObjectName("dxfDimensionDialog");
        set_initial_size({580,590});
        setAttribute(Qt::WA_DeleteOnClose);
        auto* form=new QFormLayout;
        content_layout()->addLayout(form);
        style=new QComboBox;
        style->setObjectName("dxfStyleName");style->addItems(choices.keys());style->setEditable(create);
        style->setCurrentText(s.name);
        form->addRow(create?tr("New style name"):tr("Dimension style"),style);
        if(create){style->setEditText({});style->lineEdit()->setMaxLength(80);}
        else form->addRow(tr("Měřená hodnota: %1%2").arg(measured,0,'g',12).arg(QString()),new QLabel);
        auto* tabs=new QTabWidget;
        content_layout()->addWidget(tabs);
        auto* value=new QWidget;column=new QVBoxLayout(value);column->addStretch();
        tabs->addTab(value,tr("Hodnota a tolerance"));
        auto* appearance=new QWidget;
        auto* layout=new QFormLayout(appearance);
        tabs->addTab(appearance,tr("Dimension style"));
        const auto size=[&](QString id,QString title){
            auto* box=new QDoubleSpinBox;box->setObjectName(id);
            box->setDecimals(8);box->setRange(.00000001,1.e8);box->setSingleStep(.5);
            layout->addRow(title,box);return box;
        };
        scale=size("dxfStyleScale",tr("Style scale"));
        factor=size("dxfValueScale",tr("Value scale"));
        height=size("dxfDimHeight",tr("Text height"));
        arrow=size("dxfDimArrow",tr("Arrow size"));
        ends=new QComboBox;ends->addItems({tr("Filled arrow"),tr("Open arrow"),tr("Tick")});
        layout->addRow(tr("Dimension ends"),ends);
        applyStyle(s);
        if(create)tabs->setCurrentIndex(1);
        connect(style,&QComboBox::activated,this,[this]{applyStyle(choices.value(style->currentText(),initial));});
    }
    bool submit() override {
        auto result=initial;
        if(create){
            result.name=style->currentText().trimmed();
            if(result.name.isEmpty()||choices.keys().contains(result.name,Qt::CaseInsensitive)||
               result.name.contains(QRegularExpression(R"([<>/\\":;?*|=,\x00-\x1f])"))){
                show_submission_error(tr("Enter a unique style name."));return false;
            }
        }
        auto label=fields->value();
        if(QString::fromStdString(label.text_override+label.prefix+label.suffix+label.symmetric_tolerance+
            label.single_tolerance+label.upper_tolerance+label.lower_tolerance).size()>210){
            show_submission_error(tr("Dimension text is too long."));return false;
        }
        if(label!=initial.label()){
            result.precision=label.decimals;
            result.annotation=std::make_shared<kernel::DimensionTextStyle>(label);
        }
        const auto exact=[](QDoubleSpinBox* box,double original){
            return std::abs(original-box->value())<=5.e-9?original:box->value();
        };
        result.text=exact(height,initial.text);result.arrow=exact(arrow,initial.arrow);
        result.end=ends->currentIndex();result.scale=exact(scale,initial.scale);
        result.valueScale=exact(factor,initial.valueScale);
        return commit(result);
    }
};

class CommandNumber final : public QDoubleSpinBox {
    QString textFromValue(double value) const override {
        auto text=QDoubleSpinBox::textFromValue(value);
        if(text.contains(locale().decimalPoint())){
            while(text.endsWith('0'))text.chop(1);
            if(text.endsWith(locale().decimalPoint()))text.chop(locale().decimalPoint().size());
        }
        return text;
    }
};
class CommandDialog final : public ui::PropertiesSubWindow {
    QFormLayout* form;
    QTableWidget* references;
    QMap<int,int> indices;
    QMap<int,QToolButton*> eyes;
public:
    enum Input { None=-1,Selection,Base,End };
    Input active=None;
    std::function<void(Input,bool)> arm;
    std::function<void()> inspect;
    std::optional<QPointF> first,last;
    bool inspecting(Input key)const{return eyes.contains(key)&&eyes[key]->isChecked();}
    void addInput(Input key,const QString& name){
        const int row=references->rowCount();indices[key]=row;
        references->insertRow(row);references->setRowHeight(row,34);
        references->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
        auto* indicator=ui::build_reference_row_indicator([this,key]{if(arm)arm(key,true);});
        references->setCellWidget(row,1,indicator);
        references->setItem(row,2,new QTableWidgetItem(name));
        references->setItem(row,3,new ui::ReferenceCellItem);
        auto* eye=ui::build_reference_inspection_button(false,false,[this,key](bool on){
            static_cast<ui::ReferenceCellItem*>(references->item(indices[key],3))->set_inspected(on);
            if(inspect)inspect();
        });
        eyes[key]=eye;references->setCellWidget(row,4,ui::centered_cell_widget(eye));
        references->setFixedHeight(references->verticalHeader()->length()+4);
    }
    void reference(Input key,const QString& value){
        if(!indices.contains(key))return;
        const int row=indices[key];
        auto* item=static_cast<ui::ReferenceCellItem*>(references->item(row,3));
        if(value.isEmpty()){item->clear_reference();eyes[key]->setChecked(false);}
        else item->set_reference(value);
        item->setText(value.isEmpty()?tr("Vybrat referenci"):value);
        item->set_active_input(key==active);
        ui::set_reference_row_populated(references->cellWidget(row,1),!value.isEmpty());
        eyes[key]->setEnabled(!value.isEmpty());
    }
    std::function<QString()> confirm;
    std::function<void(QDoubleSpinBox*)> changed;
    QDoubleSpinBox *x{},*y{},*endX{},*endY{},*angle{},*distance{},*diameter{},*factor{};
    QSpinBox *columns{},*rows{},*item{};
    QComboBox* pattern{};
    void addPattern(const QComboBox* source){
        pattern=new QComboBox;pattern->setObjectName("dxfHatchPattern");
        for(int i=0;i<source->count();++i)pattern->addItem(source->itemText(i));
        pattern->setCurrentIndex(source->currentIndex());
        form->addRow(tr("Hatch style"),pattern);
        connect(pattern,&QComboBox::currentIndexChanged,this,[this]{if(changed)changed(nullptr);});
    }
    QCheckBox* keep{};
    CommandDialog(QWidget* owner,const QString& title,const QString& id)
        :PropertiesSubWindow(title,owner){
        setAttribute(Qt::WA_DeleteOnClose);setObjectName(id);set_initial_size({406,160});
        references=new QTableWidget(0,5);references->setObjectName("dxfCommandReferences");
        references->horizontalHeader()->hide();references->verticalHeader()->hide();
        references->setSelectionMode(QAbstractItemView::NoSelection);
        references->setEditTriggers(QAbstractItemView::NoEditTriggers);
        references->horizontalHeader()->setMinimumSectionSize(22);
        references->setColumnWidth(0,26);references->setColumnWidth(1,38);references->setColumnWidth(4,38);
        references->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
        references->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Stretch);
        ui::install_reference_cell_delegate(references);
        connect(references,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(arm&&(column==2||column==3))arm(Input(indices.key(row)),false);
        });
        content_layout()->addWidget(references);
        form=new QFormLayout;
        content_layout()->addLayout(form);
    }
    QDoubleSpinBox* number(QString id,QString title,double low=-1.e10,double initial=0.){
        auto* box=new CommandNumber;box->setObjectName(id);box->setDecimals(8);
        box->setRange(low,1.e10);box->setValue(initial);box->setKeyboardTracking(false);
        form->addRow(title,box);
        connect(box,&QDoubleSpinBox::valueChanged,this,[this,box]{if(changed)changed(box);});
        return box;
    }
    QSpinBox* count(QString id,QString title,int initial){
        auto* box=new QSpinBox;box->setObjectName(id);box->setRange(1,100);box->setValue(initial);
        form->addRow(title,box);
        connect(box,&QSpinBox::valueChanged,this,[this]{if(changed)changed(nullptr);});
        return box;
    }
    void originals(bool checked){
        keep=new QCheckBox(tr("Keep originals"));keep->setChecked(checked);keep->setObjectName("dxfKeep");
        form->addRow(keep);
        connect(keep,&QCheckBox::toggled,this,[this]{if(changed)changed(nullptr);});
    }
    static void display(QDoubleSpinBox* box,double value){
        if(!box)return;
        const QSignalBlocker guard(box);box->setValue(value);
    }
    bool submit() override {
        if(!confirm)return false;
        const auto error=confirm();
        if(!error.isEmpty()){show_submission_error(error);return false;}
        return true;
    }
};
}
