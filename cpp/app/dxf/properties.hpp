#pragma once
#include "drawing.hpp"
#include "../dimension_properties_fields.hpp"
#include <QRegularExpression>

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

class RotateDialog final : public ui::PropertiesSubWindow {
    QDoubleSpinBox* angle{};
    std::function<void(double)> commit;
public:
    RotateDialog(QWidget* owner,std::function<void(double)> preview,std::function<void(double)> accept)
        :PropertiesSubWindow(tr("Otočit"),owner),commit(std::move(accept)){
        setAttribute(Qt::WA_DeleteOnClose);setObjectName("dxfRotationDialog");set_initial_size({365,155});
        auto* form=new QFormLayout;content_layout()->addLayout(form);
        angle=new QDoubleSpinBox;angle->setObjectName("dxfAngle");angle->setDecimals(6);
        angle->setRange(-360000.,360000.);angle->setSuffix("°");angle->setSingleStep(15);
        form->addRow(tr("Úhel"),angle);
        connect(angle,&QDoubleSpinBox::valueChanged,this,std::move(preview));
        angle->setFocus();angle->selectAll();
    }
    bool submit() override { commit(angle->value());return true; }
};
}
