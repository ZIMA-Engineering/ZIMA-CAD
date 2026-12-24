#pragma once
#include <zima/document/body_properties.hpp>
#include <zima/assembly/assembly_measurement.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QVBoxLayout>
namespace zima::app {
class MassPropertiesDialog final : public ui::PropertiesSubWindow {
public:
    using Save=std::function<void(document::BodyProperties)>;
    using Preview=std::function<void(const document::BodyProperties&)>;
    MassPropertiesDialog(document::BodyProperties row,const std::map<std::string,std::string>& units,
        QString scope,Save save,Preview preview,QWidget* parent,
        std::optional<assembly::AssemblyMeasurement> measured={})
        :PropertiesSubWindow(tr("Měření tělesa"),parent),row_(std::move(row)),save_(std::move(save)),preview_(std::move(preview)),assembly_(std::move(measured)) {
        setObjectName("massPropertiesDialog");setAttribute(Qt::WA_DeleteOnClose);set_initial_size({460,430});
        QVariantMap context;for(const auto& [key,value]:units)context.insert(QString::fromStdString(key),QString::fromStdString(value));
        setProperty("zimaDocumentUnits",context);
        length_=document::length_unit_mm(units.at("Length"));mass_=document::mass_unit_kg(units.at("Mass"));
        length_unit_=QString::fromStdString(units.at("Length"));mass_unit_=QString::fromStdString(units.at("Mass"));
        auto* scroll=new QScrollArea(this);scroll->setObjectName("bodyPropertiesScroll");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
        auto* body=new QWidget(scroll);auto* content=new QVBoxLayout(body);content->setContentsMargins(0,0,6,0);
        scroll->setWidget(body);content_layout()->addWidget(scroll);
        auto* form=new QFormLayout;content->addLayout(form);
        if(!assembly_) {name_=new QLineEdit(QString::fromStdString(row_.name));name_->setObjectName("bodyPropertiesName");form->addRow(tr("Název"),name_);}
        auto* location=new QLabel(scope);location->setWordWrap(true);form->addRow(tr("Měřená geometrie"),location);
        result_=new QLabel;result_->setObjectName("bodyPropertiesResults");result_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        result_->setWordWrap(true);content->addWidget(result_);
        auto* axes=new QFormLayout;content->addLayout(axes);
        if(!assembly_||assembly_->inertia_kg_mm2)for(int i=0;i<3;++i) {
            auto* angle=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,this);angle->setObjectName(QString("bodyPropertiesRotation%1").arg(i));
            angle->setRange(-360000,360000);angle->set_display_decimals(6);
            angle->setValue(i==0?row_.rotation_degrees.x:i==1?row_.rotation_degrees.y:row_.rotation_degrees.z);
            axes->addRow(i==0?tr("Natočení os kolem X"):i==1?tr("Natočení os kolem Y"):tr("Natočení os kolem Z"),angle);
            connect(angle,&QDoubleSpinBox::valueChanged,this,[this,i](double value){
                (i==0?row_.rotation_degrees.x:i==1?row_.rotation_degrees.y:row_.rotation_degrees.z)=value;refresh();if(preview_)preview_(current());});
        }
        if(assembly_) {
            content->addStretch();refresh();return;
        }
        auto* show=new QCheckBox(tr("Zobrazit uložené těžiště"));show->setObjectName("bodyPropertiesVisible");show->setChecked(row_.visible);
        content->addWidget(show);connect(show,&QCheckBox::toggled,this,[this](bool on){row_.visible=on;preview_(current());});
        auto* hint=new QLabel(tr("Těžiště je náhled. Uložit přidá měření do historie. OK nebo Zrušit zavře okno bez uložení."));
        hint->setWordWrap(true);content->addWidget(hint);content->addStretch();refresh();
        auto* save_button=new QPushButton(tr("Uložit"),this);save_button->setObjectName("saveBodyProperties");save_button->setAutoDefault(false);
        buttons()->addButton(save_button,QDialogButtonBox::ActionRole);
        connect(save_button,&QPushButton::clicked,this,[this]{
            try{save_(current());setProperty("bodyPropertiesSaved",true);accept();}
            catch(const std::exception& e){result_->setText(QString::fromUtf8(e.what()));}
        });
        connect(name_,&QLineEdit::textChanged,this,[this,save_button]{save_button->setEnabled(!name_->text().trimmed().isEmpty());preview_(current());});
    }
    const auto& assembly_measurement() const {return assembly_;}
    document::BodyProperties current()const{auto row=row_;if(name_)row.name=name_->text().trimmed().toStdString();return row;}
protected:
    bool submit()override {return true;} // Inspection closes without saving; Save is explicit.
private:
    QString number(double x)const {return QString::fromStdString(kernel::dimension_number(x,ui::numeric_decimal_places(this)));}
    std::optional<assembly::AssemblyMeasurement> assembly_;
    void moments(QStringList& lines,const kernel::Matrix3& inertia,double factor) const {
        auto t=kernel::inertia_rotate(inertia,kernel::inertia_frame(row_.rotation_degrees),true);
        lines<<tr("Hmotnostní momenty v osách těžiště (%1):").arg(mass_unit_+QStringLiteral("·")+length_unit_+QStringLiteral("²"));
        lines<<QString("Ixx: %1   Iyy: %2   Izz: %3").arg(number(t[0]*factor),number(t[4]*factor),number(t[8]*factor));
        lines<<QString("Ixy: %1   Ixz: %2   Iyz: %3").arg(number(t[1]*factor),number(t[2]*factor),number(t[5]*factor));
    }
    void refresh() {
        if(assembly_) {
            const auto& data=*assembly_;
            result_->setTextFormat(Qt::PlainText);
            QStringList lines;
            if(data.excluded)lines<<tr("Subtotal only. Excluded components: %1. First excluded: %2.")
                .arg(data.excluded).arg(QString::fromStdString(data.first_excluded));
            if(!data.count) {
                lines<<tr("Assembly measurement is incomplete. Check missing components and regenerate the assembly.");
                result_->setText(lines.join('\n'));return;
            }
            lines<<tr("Measured occurrences: %1").arg(data.count);
            lines<<tr("Objem: %1").arg(number(data.volume/std::pow(length_,3))+" "+length_unit_+QStringLiteral("³"));
            lines<<tr("Sum of surface areas: %1").arg(number(data.area/(length_*length_))+" "+length_unit_+QStringLiteral("²"));
            if(data.complete)lines<<(data.mass_kg?tr("Hmotnost: %1").arg(number(*data.mass_kg/mass_)+" "+mass_unit_):tr("Mass unavailable for one or more components."));
            if(const auto c=data.mass_center?data.mass_center:data.volume_center)
                lines<<(data.mass_center?tr("Těžiště — X: %1; Y: %2; Z: %3"):tr("Volume centroid — X: %1; Y: %2; Z: %3"))
                    .arg(number(c->x/length_)+" "+length_unit_,number(c->y/length_)+" "+length_unit_,number(c->z/length_)+" "+length_unit_);
            if(data.inertia_kg_mm2)moments(lines,*data.inertia_kg_mm2,1./(mass_*length_*length_));
            else if(data.complete)lines<<tr("Mass distribution unavailable. Inertia is not shown.");
            result_->setText(lines.join('\n'));return;
        }
        if(!row_.error.empty()&&!row_.centroid()){result_->setText(tr(row_.error.c_str()));return;}
        if(!row_.centroid()){result_->clear();return;}
        QStringList lines;
        if(!row_.error.empty())lines<<tr(row_.error.c_str());
        lines<<tr("Objem: %1").arg(number(row_.volume/std::pow(length_,3))+" "+length_unit_+QStringLiteral("³"));
        lines<<tr("Povrch: %1").arg(number(row_.area/(length_*length_))+" "+length_unit_+QStringLiteral("²"));
        const auto c=*row_.centroid();
        lines<<(row_.surface_centroid?tr("Plošné těžiště — X: %1; Y: %2; Z: %3"):tr("Těžiště — X: %1; Y: %2; Z: %3")).arg(number(c.x/length_)+" "+length_unit_,number(c.y/length_)+" "+length_unit_,number(c.z/length_)+" "+length_unit_);
        if(row_.surface_centroid) {
            lines<<tr("Hmotnost: nelze určit z otevřené plochy bez tloušťky.");
        }else if(row_.density_kg_mm3) {
            lines<<tr("Hmotnost: %1").arg(number(row_.volume * *row_.density_kg_mm3/mass_)+" "+mass_unit_);
            if(row_.mass_integrals)moments(lines,row_.mass_integrals->inertia,1./(mass_*length_*length_));
            else moments(lines,row_.integrals->inertia,*row_.density_kg_mm3/(mass_*length_*length_));
        }else lines<<tr("Hmotnost: není zadaná hustota materiálu.");
        result_->setText(lines.join('\n'));
    }
    document::BodyProperties row_;Save save_;Preview preview_;QLineEdit* name_{};QLabel* result_{};
    double length_{1},mass_{1};QString length_unit_,mass_unit_;
};
}
