#pragma once
#include <zima/document/v_pulley_parameters.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <functional>

namespace zima::app {
class MechVPulleyParameterPanel final:public QWidget {
public:
    std::function<void()> changed;
    explicit MechVPulleyParameterPanel(const document::HistoryContainer& initial,QWidget* parent)
        :QWidget(parent),pending_(initial) {
        setObjectName("mechVPulleyParameters");form_=new QFormLayout(this);form_->setContentsMargins(0,0,0,0);
        auto* profile=new QComboBox(this);profile->setObjectName("pulley_profile");
        profile->addItems({"SPZ","SPA","SPB","SPC"});
        profile->setCurrentIndex(static_cast<int>(initial.mech_v_pulley.profile));add(QT_TR_NOOP("V-belt profile"),profile);
        number(QT_TR_NOOP("Datum diameter"),"pulley_datum_diameter",initial.mech_v_pulley.datum_diameter,.001);
        number(QT_TR_NOOP("Bore diameter (0 = solid)"),"pulley_bore_diameter",initial.mech_v_pulley.bore_diameter,0);
        auto* count=new QSpinBox(this);count->setObjectName("pulley_grooves");count->setRange(1,1000);
        count->setValue(static_cast<int>(initial.mech_v_pulley.grooves));add(QT_TR_NOOP("Number of grooves"),count);
        count->setEnabled(!initial.value_locks.contains("pulley_grooves"));
        connect(count,&QSpinBox::valueChanged,this,[this](int value){
            document::assign_v_pulley_parameter(pending_,"pulley_grooves",value);notify();});
        derived_=new QLabel(this);derived_->setWordWrap(true);derived_->setObjectName("pulleyDerivedDimensions");form_->addRow(derived_);
        error_=new QLabel(this);error_->setWordWrap(true);error_->setObjectName("pulleyDraftError");form_->addRow(error_);
        connect(profile,&QComboBox::currentIndexChanged,this,[this](int value){
            pending_.mech_v_pulley.profile=static_cast<document::v_pulley_geometry::Profile>(value);notify();});
        refresh();
    }
    void apply(document::HistoryContainer& feature)const {feature.mech_v_pulley=pending_.mech_v_pulley;}
    void set_draft_error(const char* key){error_key_=key;refresh();}
    void clear_draft_error(){error_key_.clear();refresh();}
protected:
    void changeEvent(QEvent* event)override {
        QWidget::changeEvent(event);if(event->type()!=QEvent::LanguageChange)return;
        for(const auto& [widget,key]:labels_)static_cast<QLabel*>(form_->labelForField(widget))->setText(tr(key));
        refresh();
    }
private:
    void add(const char* key,QWidget* widget){form_->addRow(tr(key),widget);labels_.emplace_back(widget,key);}
    void number(const char* label,const char* key,double value,double minimum) {
        auto* field=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);field->setObjectName(key);
        field->setRange(minimum,1e6);field->set_display_decimals(ui::numeric_decimal_places(this));field->setValue(value);
        field->setEnabled(!pending_.value_locks.contains(key));add(label,field);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,key](double value){
            document::assign_v_pulley_parameter(pending_,key,value);notify();});
    }
    void notify(){error_key_.clear();refresh();if(changed)changed();}
    void refresh() {
        try {
            const auto d=document::v_pulley_geometry::dimensions(pending_.mech_v_pulley);
            const auto text=[&](double value){return locale().toString(value,'f',ui::numeric_decimal_places(this));};
            auto message=tr("Outer diameter: %1 mm · Width: %2 mm · Groove angle: %3°")
                .arg(text(2*d.outer_radius),text(d.width),text(d.angle_degrees));
            if(!d.meets_catalogue_minimum)message+=QStringLiteral("\n")+tr("Below the recommended datum diameter for this belt profile.");
            derived_->setText(message);
        }catch(const std::exception&){derived_->clear();}
        error_->setText(error_key_.empty()?QString{}:tr(error_key_.c_str()));
    }
    document::HistoryContainer pending_;
    QFormLayout* form_{};QLabel *derived_{},*error_{};
    std::vector<std::pair<QWidget*,const char*>> labels_;
    std::string error_key_;
};
}
