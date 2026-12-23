#pragma once
#include <zima/ui/decimal_spin_box.hpp>
#include "symbol_labels.hpp"
#include <zima/assembly/weld_layout.hpp>
#include <zima/symbols/definition.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/numeric_value_lock.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>

namespace zima::app {
class SymbolDialog:public ui::PropertiesSubWindow {
public:
    using Instance=sketcher::SymbolInstance;
    SymbolDialog(Instance value,std::function<void(const Instance&)> preview,std::function<void(Instance)> commit,QWidget* parent,bool sheet=false)
        :PropertiesSubWindow(tr("Vlastnosti symbolu"),parent),value_(std::move(value)),definition_(symbols::Definition::from_serialized(value_.definition)),preview_(std::move(preview)),commit_(std::move(commit)) {
        setObjectName("symbolPropertiesDialog");setAttribute(Qt::WA_DeleteOnClose);
        if(definition_.id.starts_with("dxf:"))setWindowTitle(tr("DXF"));
        if(definition_.id=="ze:general-surface-texture:iso21920")
            empty_variant_added_=definition_.variants.try_emplace("empty").second;
        setProperty("expandBottomTable",true);
        auto* scroll=new QScrollArea(this);scroll->setObjectName("symbolPropertiesScroll");
        scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
        auto* editor=new QWidget(scroll);editor_layout_=new QVBoxLayout(editor);editor_layout_->setContentsMargins(0,0,0,0);
        editor_layout_->setSizeConstraint(QLayout::SetMinAndMaxSize);scroll->setWidget(editor);content_layout()->addWidget(scroll,1);
        auto* form=new QFormLayout;presentation_form_=form;editor_layout_->addLayout(form);
        editor_layout_->addStretch();
        form->addRow(tr("Symbol"),new QLabel(QString::fromStdString(definition_.name),this));
        variant_=new QComboBox(this);variant_->setObjectName("symbolVariant");
        auto initial=value_.variant.empty()?definition_.default_variant:value_.variant;
        // Only the extended factory family has independent contour variants.
        // Old embedded or user-authored definitions keep their original rows.
        if(definition_.id=="ze:welding:iso2553:family"&&definition_.variants.contains("FILLET/flat/arrow_side")) {
            contour_=new QComboBox(this);
            contour_->setObjectName("symbolWeldContour");
            contour_->addItem(tr("Unspecified"),QString{});
            contour_->addItem(tr("Flat weld face"),"flat");
            contour_->addItem(tr("Convex weld face"),"convex");
            contour_->addItem(tr("Concave weld face"),"concave");
            const auto part=initial.find('/'),last=initial.rfind('/');
            if(part!=last) {
                contour_->setCurrentIndex(contour_->findData(QString::fromStdString(initial.substr(part+1,last-part-1))));
                initial.erase(part,last-part);
            }
        }
        for(const auto& [key,row]:definition_.variants) {
            if(contour_&&key.find('/')!=key.rfind('/'))continue;
            variant_->addItem(variant_label(key),QString::fromStdString(key));
        }
        variant_->setCurrentIndex(variant_->findData(QString::fromStdString(initial)));
        form->addRow(tr("Varianta"),variant_);
        if(contour_) {
            form->addRow(tr("Weld face contour"),contour_);
            connect(contour_,&QComboBox::currentIndexChanged,this,[this]{update_preview();});
        }
        if(definition_.id.starts_with("ze:geometric-tolerance:")) {
            datum_hint_=new QLabel(tr("Tolerance tvaru nepoužívají základny. Pro ostatní typy zadejte základny níže v pořadí priority."),this);
            datum_hint_->setWordWrap(true);datum_hint_->setObjectName("symbolDatumHint");form->addRow(datum_hint_);
        }
        automatic_=new QCheckBox(tr("Podle nastavení výkresu"),this);automatic_->setObjectName("symbolCadVariant");
        automatic_->setChecked(value_.use_cad_variant);automatic_->setVisible(!definition_.variant_source.empty());form->addRow({},automatic_);
        variant_->setEnabled(!automatic_->isChecked());
        std::vector<std::string> field_order;
        for(const auto* key:{"Tolerance","Primary datum","Secondary datum","Tertiary datum"})if(definition_.fields.contains(key))field_order.emplace_back(key);
        for(const auto& [key,field]:definition_.fields)if(std::ranges::find(field_order,key)==field_order.end())field_order.push_back(key);
        for(const auto& key:field_order) {
            const auto& field=definition_.fields.at(key);
            auto* input=new QComboBox(this);input->setEditable(field.allow_custom);input->setObjectName(QString::fromStdString("symbolField:"+key));
            for(const auto& choice:field.choices)input->addItem(QString::fromStdString(choice));
            const auto row=definition_.variants.at(variant_->currentData().toString().toStdString());
            const auto text=value_.text_values.contains(key)?value_.text_values.at(key):row.text_values.contains(key)?row.text_values.at(key):std::string{};
            input->setCurrentText(QString::fromStdString(text));fields_[key]=input;
            if(value_.text_values.contains(key))overrides_.insert(key);
            auto* row_widget=new QWidget(this);auto* layout=new QHBoxLayout(row_widget);layout->setContentsMargins(0,0,0,0);layout->addWidget(input,1);field_rows_[key]=row_widget;form->addRow(field_label(key),row_widget);field_labels_[key]=form->labelForField(row_widget);
            connect(input,&QComboBox::currentTextChanged,this,[this,key]{overrides_.insert(key);update_preview();});
        }
        const std::array labels{tr("X"),tr("Y"),tr("Úhel"),tr("Měřítko")};
        const std::array values{value_.x,value_.y,value_.angle_degrees,value_.scale};
        for(std::size_t i=0;i<4;++i) {
            values_[i]=i==3?new ui::DecimalDoubleSpinBox(this):coordinate_input(i==2?ui::InputQuantity::Angle:ui::InputQuantity::Length,this,sheet);values_[i]->setObjectName(QString("symbolPlacement%1").arg(i));
            values_[i]->setRange(i==3?0.01:-100000,100000);if(i==3)values_[i]->setDecimals(ui::numeric_decimal_places(parent));values_[i]->setValue(values[i]);
            form->addRow(labels[i],values_[i]);connect(values_[i],&QDoubleSpinBox::valueChanged,this,[this]{update_preview();});
        }
        connect(variant_,&QComboBox::currentIndexChanged,this,[this]{update_preview();});
        connect(automatic_,&QCheckBox::toggled,this,[this](bool on){variant_->setEnabled(!on);update_preview();});
        update_preview();
    }
    void set_anchor(double x,double y) {const QSignalBlocker a(values_[0]),b(values_[1]);values_[0]->setValue(x);values_[1]->setValue(y);update_preview();}
    void set_preview_callback(std::function<void(const Instance&)> callback) {preview_=std::move(callback);update_preview();}
    // Only insertion into a standalone Assembly Sketch can create model-size
    // geometry. Editing an existing annotation must retain its identity.
    void enable_weld_layout(std::function<void(const assembly::WeldSketchRow&,bool)> callback) {
        if(definition_.id!="ze:welding:iso2553:family"||!definition_.reference_line_layout)return;
        layout_action_=std::move(callback);
        // The longest variant and the widest field caption belong to different
        // rows. Let the selector shrink when the diameter fields are shown.
        variant_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        variant_->setMinimumContentsLength(12);
        variant_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        spot_circles_=new QCheckBox(tr("Insert dimensionable circles in the sketch"),this);
        spot_circles_->setObjectName("spotWeldCircles");
        spot_circles_->setChecked(true);
        presentation_form_->insertRow(2,spot_circles_);
        connect(spot_circles_,&QCheckBox::toggled,this,[this]{update_preview();});
        seam_lines_=new QCheckBox(tr("Insert dimensionable weld segments in the sketch"),this);
        seam_lines_->setObjectName("weldSegments");
        presentation_form_->insertRow(3,seam_lines_);
        seam_panel_=new QWidget(this);
        auto* form=new QFormLayout(seam_panel_);form->setContentsMargins(0,0,0,0);
        seam_count_=new QSpinBox(seam_panel_);seam_count_->setObjectName("weldSegmentCount");
        seam_count_->setRange(1,1000);seam_count_->setValue(3);
        form->addRow(tr("Number of segments"),seam_count_);
        seam_length_=coordinate_input(ui::InputQuantity::Length,seam_panel_,false);
        seam_pitch_=coordinate_input(ui::InputQuantity::Length,seam_panel_,false);
        seam_length_->setObjectName("weldSegmentLength");seam_pitch_->setObjectName("weldSegmentPitch");
        for(auto* field:{seam_length_,seam_pitch_})field->setRange(0,1000000);
        seam_length_->setValue(40);seam_pitch_->setValue(70);
        form->addRow(tr("Weld segment length"),seam_length_);
        form->addRow(tr("Pitch between starts"),seam_pitch_);
        presentation_form_->insertRow(4,seam_panel_);
        connect(seam_lines_,&QCheckBox::toggled,this,[this]{update_preview();});
        connect(seam_count_,&QSpinBox::valueChanged,this,[this]{update_preview();});
        for(auto* field:{seam_length_,seam_pitch_})
            connect(field,&QDoubleSpinBox::valueChanged,this,[this]{update_preview();});
        update_preview();
    }
    void set_source_owned_presentation() {
        for(auto* field:std::array<QWidget*,6>{variant_,automatic_,values_[0],values_[1],values_[2],values_[3]}) {
            field->hide();if(auto* label=presentation_form_->labelForField(field))label->hide();
        }
        for(const auto& [key,row]:field_rows_){row->hide();if(field_labels_[key])field_labels_[key]->hide();}
    }
protected:
    // Model symbols use authoring units; sheet annotation positions remain paper mm/degrees.
    static QDoubleSpinBox* coordinate_input(ui::InputQuantity quantity,QWidget* parent,bool sheet) {
        if(!sheet) {
            auto* field=new ui::UnitDoubleSpinBox(quantity,parent);
            field->set_display_decimals(ui::numeric_decimal_places(parent));return field;
        }
        auto* field=new ui::DecimalDoubleSpinBox(parent);field->setDecimals(ui::numeric_decimal_places(parent));
        field->setSuffix(quantity==ui::InputQuantity::Angle?QString::fromUtf8(" °"):QStringLiteral(" mm"));
        return field;
    }
    void showEvent(QShowEvent* event) override {
        for(auto* widget:findChildren<QWidget*>())widget->ensurePolished();
        editor_layout_->activate();
        auto* scroll=findChild<QScrollArea*>("symbolPropertiesScroll");
        const auto content=editor_layout_->sizeHint().expandedTo(editor_layout_->minimumSize());
        const auto chrome=sizeHint()-scroll->sizeHint();
        const int frame=2*scroll->frameWidth();
        // Use the complete form rather than QScrollArea's capped size hint.
        // The shared window helper bounds it to the owner; scrolling remains
        // available when the owner's viewport cannot contain the whole form.
        // The layout choices become visible after switching from a fillet to a
        // spot or an intermittent run. Reserve room for the localized fields.
        const auto initial=spot_circles_?QSize(600,415):QSize(420,360);
        set_initial_size((content+chrome+QSize(frame,frame)).expandedTo(initial));
        ui::PropertiesSubWindow::showEvent(event);
    }
    QVBoxLayout* editor_layout()const{return editor_layout_;}
    const symbols::Definition& symbol_definition()const{return definition_;}
    bool submit() override {
        auto value=pending();value.validate();
        if(definition_.id.starts_with("ze:geometric-tolerance:")) {
            auto tolerance=fields_.at("Tolerance")->currentText().trimmed();tolerance.replace(',', '.');bool numeric=false;
            const double number=tolerance.toDouble(&numeric);
            if(!numeric||!std::isfinite(number)||number<=0)throw std::invalid_argument(tr("Tolerance musí být kladné číslo.").toStdString());
            value.text_values["Tolerance"]=tolerance.toStdString();
            const auto& selected=definition_.variants.at(value.variant);
            if(fields_.contains("Primary datum")&&std::ranges::find(selected.sketches,definition_.fields.at("Primary datum").sketch_id)!=selected.sketches.end()) {
                bool gap=false;std::set<QString> datums;
                for(const auto* key:{"Primary datum","Secondary datum","Tertiary datum"}) {
                    const auto datum=fields_.at(key)->currentText().trimmed().toUpper();
                    if(datum.isEmpty())gap=true;
                    else if(gap||!QRegularExpression("^[A-Z]+(?:-[A-Z]+)*$").match(datum).hasMatch()||!datums.insert(datum).second)
                        throw std::invalid_argument(tr("Základny zadejte v pořadí bez mezer, velkými písmeny.").toStdString());
                    value.text_values[key]=datum.toStdString();
                }
                const bool profile=definition_.id.ends_with("LINE-PROFILE")||definition_.id.ends_with("SURFACE-PROFILE")||value.variant.starts_with("LINE-PROFILE/")||value.variant.starts_with("SURFACE-PROFILE/");
                if(!profile&&value.text_values["Primary datum"].empty())throw std::invalid_argument(tr("Tato tolerance vyžaduje primární základnu.").toStdString());
            }
        }
        if(use_seam_layout(value.variant)) {
            const auto row=seam_input(value);
            if(!row.valid())throw std::invalid_argument(tr("Enter a positive length. For separate welds the pitch must exceed the length.").toStdString());
            layout_action_(row,true);
            return true;
        }
        if(has_spot_fields(value.variant)) {
            const auto input=spot_input(value);
            if(input.row.size<=0)
                throw std::invalid_argument(tr("Enter a positive spot weld diameter.").toStdString());
            if(!input.row.count)
                throw std::invalid_argument(tr("For one spot leave the series blank. For multiple spots enter count and pitch, e.g. 3 (30).").toStdString());
            if(spot_circles_&&spot_circles_->isChecked()) {
                if(!input.row.valid())throw std::invalid_argument(tr("Use up to 1000 circles with a pitch at least as large as the diameter.").toStdString());
                layout_action_(input.row,true);
                return true;
            }
            if(value.text_values.contains("Spot diameter"))value.text_values["Spot diameter"]=input.diameter.toStdString();
            if(value.text_values.contains("Spot series"))value.text_values["Spot series"]=input.series.toStdString();
        } else if(definition_.reference_line_layout) {
            for(const std::string key:{"Arrow size","Other size"}) {
                if(!definition_.fields.contains(key))continue;
                const auto& field=definition_.fields.at(key);
                const auto& row=definition_.variants.at(value.variant);
                if(std::ranges::find(row.sketches,field.sketch_id)==row.sketches.end()||std::ranges::find(row.hidden_texts,key)!=row.hidden_texts.end())continue;
                auto size=fields_.at(key)->currentText().trimmed();size.replace(',', '.');
                const auto match=QRegularExpression("^[asz]?([0-9]+(?:[.][0-9]+)?)$").match(size);
                if(!match.hasMatch()||match.captured(1).toDouble()<=0)
                    throw std::invalid_argument(tr("Rozměr svaru musí být kladné číslo s volitelnou značkou a, z nebo s.").toStdString());
                value.text_values[key]=size.toStdString();
            }
        }
        commit_(std::move(value));return true;
    }
private:
    QCheckBox* spot_circles_{},*seam_lines_{};
    QSpinBox* seam_count_{};
    QDoubleSpinBox* seam_length_{},*seam_pitch_{};
    QWidget* seam_panel_{};
    std::function<void(const assembly::WeldSketchRow&,bool)> layout_action_;
    bool seam_variant(const std::string& variant) const {
        return seam_lines_&&(variant.starts_with("FILLET/")||variant.starts_with("SQUARE-BUTT/")||
            variant.starts_with("V-BUTT/")||variant.starts_with("BEVEL-BUTT/")||
            variant.starts_with("FLARE-BEVEL/")||variant.starts_with("FLARE-V/"));
    }
    bool use_seam_layout(const std::string& variant) const {
        return seam_variant(variant)&&seam_lines_->isChecked();
    }
    assembly::WeldSketchRow seam_input(const Instance& value) const {
        return {value.x,value.y,value.angle_degrees,seam_length_->value(),seam_pitch_->value(),
            static_cast<unsigned>(seam_count_->value()),assembly::WeldSketchRow::Kind::Segments};
    }
    bool has_spot_fields(const std::string& variant) const {
        return symbols::is_interface_spot(definition_,variant)&&fields_.contains("Spot diameter")&&fields_.contains("Spot series");
    }
    struct SpotInput {assembly::WeldSketchRow row;QString diameter,series;};
    SpotInput spot_input(const Instance& value) const {
        auto diameter=fields_.at("Spot diameter")->currentText().trimmed().replace(',', '.');
        auto series=fields_.at("Spot series")->currentText().trimmed().replace(',', '.');
        static const QRegularExpression positive("^[0-9]+(?:[.][0-9]+)?$");
        const double size=diameter.toDouble();
        assembly::WeldSketchRow row{value.x,value.y,value.angle_degrees};
        if(positive.match(diameter).hasMatch()&&size>0&&std::isfinite(size))row.size=size;
        if(!series.isEmpty()) {
            static const QRegularExpression pattern(R"(^([1-9][0-9]*)\s*\(([0-9]+(?:[.][0-9]+)?)\)$)");
            const auto match=pattern.match(series);
            row.count=match.captured(1).toUInt();
            row.pitch=match.captured(2).toDouble();
            if(!match.hasMatch()||row.count<2||!std::isfinite(row.pitch)||row.pitch<=0)row.count=0;
            else series=match.captured(1)+" ("+match.captured(2)+")";
        }
        return {row,diameter,series};
    }
    QFormLayout* presentation_form_{};
    QString field_label(const std::string& key) const { return symbol_field_name(definition_,key); }
    QString variant_label(const std::string& key) const {
        if(key.find('/')!=std::string::npos)return symbol_variant_name(definition_,key);
        if(definition_.reference_line_layout&&(key=="other_side"||key=="arrow_side"))return key=="other_side"?tr("ISO 2553 A — opačná strana"):tr("ISO 2553 A — strana šipky");
        if(definition_.id=="ze:annotation:text"&&key=="text")return tr("Text");
        if(definition_.id.starts_with("ze:geometric-tolerance:")&&key=="default")return tr("Geometrická tolerance");
        if(definition_.id=="ze:general-edges:iso13715") {
            const auto scope=key.substr(0,key.find('_'));
            if((scope!="general"&&scope!="external"&&scope!="internal"&&scope!="all")||
                (key!=scope&&key!=scope+"_exception"&&key!=scope+"_exceptions"))return QString::fromStdString(key);
            auto label=scope=="general"?tr("Vnější a vnitřní hrany"):scope=="external"?tr("Vnější hrany"):scope=="internal"?tr("Vnitřní hrany"):tr("Všechny hrany");
            if(key.ends_with("_exceptions"))return tr("%1 — více výjimek").arg(label);
            if(key.ends_with("_exception"))return tr("%1 — jedna výjimka").arg(label);
            return label;
        }
        if(is_surface_texture(definition_))return symbol_variant_name(definition_,key);
        return QString::fromStdString(key);
    }
    Instance pending() const {
        auto value=value_;value.variant=selected_variant();value.use_cad_variant=automatic_->isChecked();
        // An inserted symbol owns its definition. Add the optional blank row
        // only when that choice is committed, preserving unchanged OK/Cancel.
        if(empty_variant_added_&&value.variant=="empty")value.definition=definition_.serialized();
        value.x=values_[0]->value();value.y=values_[1]->value();value.angle_degrees=values_[2]->value();value.scale=values_[3]->value();
        value.text_values.clear();for(const auto& [key,input]:fields_)if(overrides_.contains(key))value.text_values[key]=input->currentText().toStdString();return value;
    }
    QComboBox* contour_{};
    std::string selected_variant() const {
        auto key=variant_->currentData().toString().toStdString();
        if(contour_&&contour_->currentIndex()>0&&!symbols::is_interface_spot(definition_,key)) {
            const auto offset=key.find('/');
            if(offset!=std::string::npos) {
                const auto full=key.substr(0,offset)+"/"+contour_->currentData().toString().toStdString()+key.substr(offset);
                if(definition_.variants.contains(full))return full;
            }
        }
        return key;
    }
    void update_preview(){
        if(definition_.id=="ze:welding:iso2553:family")show_submission_error({});
        const auto key_variant=selected_variant();
        if(contour_)presentation_form_->setRowVisible(contour_,!symbols::is_interface_spot(definition_,key_variant));
        const auto& row=definition_.variants.at(key_variant);
        const bool segments=use_seam_layout(key_variant);
        if(datum_hint_)datum_hint_->setVisible(!definition_.fields.contains("Primary datum")||std::ranges::find(row.sketches,definition_.fields.at("Primary datum").sketch_id)==row.sketches.end());
        for(const auto& [key,input]:fields_) {
            const auto& field=definition_.fields.at(key);
            const bool visible=!segments&&std::ranges::find(row.sketches,field.sketch_id)!=row.sketches.end()&&std::ranges::find(row.hidden_texts,key)==row.hidden_texts.end();
            field_rows_.at(key)->setVisible(visible);if(field_labels_.at(key))field_labels_.at(key)->setVisible(visible);
        }
        for(const auto& [key,input]:fields_)if(!overrides_.contains(key)) {
            const auto& field=definition_.fields.at(key);const auto& sketch=*std::ranges::find(definition_.sketches,field.sketch_id,&sketcher::Sketch::id);
            const auto& text=*std::ranges::find(sketch.texts,field.text_id,&sketcher::SketchText::id);
            const QSignalBlocker blocked(input);input->setCurrentText(QString::fromStdString(row.text_values.contains(key)?row.text_values.at(key):text.value));
        }
        if(spot_circles_) {
            const auto value=pending();
            const bool spot=has_spot_fields(value.variant);
            const bool circles=spot&&spot_circles_->isChecked();
            spot_circles_->setVisible(spot);
            seam_lines_->setVisible(seam_variant(key_variant));
            seam_panel_->setVisible(segments);
            seam_pitch_->setEnabled(seam_count_->value()>1);
            values_[3]->setVisible(!circles&&!segments);
            presentation_form_->labelForField(values_[3])->setVisible(!circles&&!segments);
            if(circles||segments) {
                layout_action_(circles?spot_input(value).row:seam_input(value),false);
                return;
            }
        }
        if(preview_)preview_(pending());
    }
    Instance value_;symbols::Definition definition_;std::function<void(const Instance&)> preview_;std::function<void(Instance)> commit_;
    QVBoxLayout* editor_layout_{};
    bool empty_variant_added_{};
    QLabel* datum_hint_{};
    QComboBox* variant_{};QCheckBox* automatic_{};std::array<QDoubleSpinBox*,4> values_{};std::map<std::string,QComboBox*> fields_;std::set<std::string> overrides_;std::map<std::string,QWidget*> field_rows_,field_labels_;
};
}
