#pragma once
#include "sketch_button_style.hpp"
#include "resource_icon.hpp"
#include "reference_input_field.hpp"
#include "work_plane_selection.hpp"
#include "profile_plane_controls.hpp"
#include <zima/document/part_document.hpp>
#include <zima/document/helical_geometry.hpp>
#include <zima/sketcher/point_presentation.hpp>
#include <zima/document/sketch_placement.hpp>
#include "sweep_placement_dialog.hpp"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <zima/ui/unit_spin_box.hpp>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QHeaderView>
#include <QToolButton>
#include <zima/ui/reference_cell.hpp>
#include <array>
#include <functional>
#include <set>
namespace zima::app {
class HelicalSweepDialog final : public SweepPlacementDialog {
public:
    document::ConstructionReference prepare_reference_candidate(std::size_t index,
            document::ConstructionReference reference)const override {
        if(!entering_whole_origin())
            document::prepare_profile_plane_reference(index,reference,pending.placement.references);
        return reference;
    }
    bool set_reference(std::size_t index,document::ConstructionReference reference,const QString& label)override {
        return SweepPlacementDialog::set_reference(index,prepare_reference_candidate(index,std::move(reference)),label);
    }
    HelicalSweepDialog(document::HistoryContainer initial,std::function<void(document::HistoryContainer)> commit,QWidget* parent)
      : SweepPlacementDialog(tr("Vlastnosti H-tažení"),std::move(initial),parent),commit_(std::move(commit)) {
        setObjectName("helicalSweepDialog");setAttribute(Qt::WA_DeleteOnClose);setMinimumWidth(440);set_initial_size(QSize(540,900));
        auto* form=new QFormLayout;
        auto* mode=new QComboBox(this);
        mode->setObjectName("helicalFeatureMode");
        mode->addItem(resource_icon("helical-curve"),tr("H křivka"));
        mode->addItem(resource_icon("helical-sweep"),tr("H-tažení"));
        mode->setCurrentIndex(pending.helical.curve_only ? 0 : 1);
        form->addRow(tr("Typ prvku"),mode);
        auto* type=new QComboBox(this);type->setObjectName("helicalPathType");
        type->addItems({tr("Helix"),tr("Flat spiral")});
        type->setCurrentIndex(pending.helical.spiral?1:0);
        form->addRow(tr("Trajectory type"),type);
        auto* name=new QLineEdit(QString::fromStdString(pending.name),this);form->addRow(tr("Název"),name);
        connect(name,&QLineEdit::textChanged,this,[this](auto v){pending.name=v.toStdString();});
        content_layout()->addLayout(form);install_placement();
        form=new QFormLayout;
        auto* base_plane=new QComboBox(this);base_plane->setObjectName("helicalBasePlane");
        for(const auto* label:{"XY","XZ","YZ"})base_plane->addItem(label,base_plane->count());
        base_plane->setCurrentIndex(static_cast<int>(sketcher::Sketch::from_serialized(pending.helical.sketches[0]).plane));
        auto* base_selector=compact_work_plane_selector(base_plane,
            [this] {if(request_placement)request_placement(0);});
        form->addRow(tr("Výchozí rovina"),base_selector);
        connect(base_plane,&QComboBox::currentIndexChanged,this,[this](int index){
            auto base=sketcher::Sketch::from_serialized(pending.helical.sketches[0]);
            base.plane=static_cast<sketcher::SketchPlane>(index);
            pending.helical.sketches[0]=base.serialized();notify();
        });
        auto* base_offset=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);base_offset->setObjectName("helicalBaseOffset");
        base_offset->set_display_decimals(ui::numeric_decimal_places(this,4));base_offset->setRange(-1000000,1000000);
        base_offset->setValue(sketcher::Sketch::from_serialized(pending.helical.sketches[0]).plane_offset);
        form->addRow(tr("Odsazení roviny"),base_offset);
        ui::bind_numeric_value_lock(base_offset,"base_offset",pending.value_locks,[this]{notify();});
        connect(base_offset,&QDoubleSpinBox::valueChanged,this,[this](double value){
            auto base=sketcher::Sketch::from_serialized(pending.helical.sketches[0]);base.plane_offset=value;
            pending.helical.sketches[0]=base.serialized();notify();
        });
        const std::array<QString,3> names{tr("1. Základní obrys a počáteční bod…"),tr("2. Radiální vodicí skica…"),tr("3. Skica průřezu…")};
        QPushButton* guide{};QPushButton* section{};
        for(unsigned i=0;i<3;++i){
            auto* button=new QPushButton(names[i],this);
            button->setObjectName(QString("helicalSketch%1").arg(i));
            style_sketch_button(button);
            if(i==0) {
                content_layout()->addWidget(new ProfilePlaneControls(this,"helical",form,
                    base_plane,base_selector,base_offset,button));
                button->setToolTip(names[i]);
                form=new QFormLayout;
            }
            else form->addRow(button);
            if (i==1) guide=button;
            if (i==2) section=button;
            connect(button,&QPushButton::clicked,this,[this,i]{if(edit_sketch)edit_sketch(i);});
        }
        auto* result=new QComboBox(this);result->setObjectName("helicalResultType");
        result->addItems({tr("Těleso"),tr("Tenkostěnný prvek"),tr("Plocha")});
        result->setItemIcon(0,resource_foreground_icon("result-body"));
        result->setItemIcon(1,resource_foreground_icon("shell"));
        result->setItemIcon(2,resource_foreground_icon("surface"));
        result->setCurrentIndex(pending.helical.result_type==document::ProfileResultType::Surface?2:pending.helical.result_type==document::ProfileResultType::Thin?1:0);
        form->addRow(tr("Typ výsledku"),result);
        auto* thickness=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);thickness->setObjectName("helicalThickness");
        thickness->setRange(.001,1000000);
        thickness->setValue(pending.helical.thickness);form->addRow(tr("Tloušťka"),thickness);
        ui::bind_numeric_value_lock(thickness,"thickness",pending.value_locks,[this]{notify();});
        auto* side=new QComboBox(this);side->setObjectName("helicalThinSide");side->addItems({tr("Dovnitř"),tr("Ven"),tr("Symetricky")});
        side->setCurrentIndex(pending.helical.thin_mode==document::ThinMode::OneSide?0:pending.helical.thin_mode==document::ThinMode::OtherSide?1:2);
        side->setToolTip(tr("Symetricky: polovina celkové tloušťky na každou stranu. U otevřené kontury stranu určuje její směr."));
        form->addRow(tr("Strana tloušťky"),side);
        const auto update_thin=[this,form,section,result,thickness,side] {
            const bool sweep=!pending.helical.curve_only;
            const bool thin=sweep && pending.helical.result_type==document::ProfileResultType::Thin;
            form->setRowVisible(section,sweep);
            form->setRowVisible(result,sweep);
            form->setRowVisible(thickness,thin);
            form->setRowVisible(side,thin);
            if(auto* subtract=findChild<QPushButton*>("primitiveSubtractOperation")) {
                auto* add=findChild<QPushButton*>("primitiveAddOperation");
                if (sweep && pending.is_surface_result() && subtract->isChecked()) add->click();
                subtract->setEnabled(sweep && !pending.is_surface_result());
                subtract->setVisible(sweep);
                add->setVisible(sweep);
            }
        };
        connect(mode,&QComboBox::currentIndexChanged,this,[this,name,update_thin](int row) {
            const auto previous=pending.helical.curve_only ? tr("H křivka") : tr("H-tažení");
            pending.helical.curve_only=row==0;
            const auto current=pending.helical.curve_only ? tr("H křivka") : tr("H-tažení");
            if (name->text()==previous || name->text().startsWith(previous+QStringLiteral(" ")))
                name->setText(current+name->text().sliced(previous.size()));
            update_thin();
            notify();
        });
        connect(result,&QComboBox::currentIndexChanged,this,[this,update_thin](int i){
            pending.helical.result_type=i==2?document::ProfileResultType::Surface:i==1?document::ProfileResultType::Thin:document::ProfileResultType::Solid;
            update_thin();notify();});
        connect(thickness,&QDoubleSpinBox::valueChanged,this,[this](double v){pending.helical.thickness=v;notify();});
        connect(side,&QComboBox::currentIndexChanged,this,[this](int i){pending.helical.thin_mode=i==0?document::ThinMode::OneSide:i==1?document::ThinMode::OtherSide:document::ThinMode::Symmetric;notify();});
        update_thin();
        {
            constexpr int row=1; // The base contour comes directly from its Sketch.
            fields_[row]=new ReferenceInputField(this,1);
            fields_[row]->setObjectName("helicalStartPoint");
            form->addRow(tr("Počáteční bod"),fields_[row]);
            fields_[row]->request=[this,row]{arm_reference(row);};
            fields_[row]->clear=[this,row]{reference_id(row).clear();inspected_[row]=false;arm_reference(row);};
            fields_[row]->inspect=[this,row](bool on){inspected_[row]=on;refresh_fields();notify();};
        }
        auto* pitch=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);pitch->setObjectName("helicalPitch");pitch->set_display_decimals(zima::ui::numeric_decimal_places(this,4));pitch->setRange(.0001,1000000);pitch->setValue(pending.helical.pitch);form->addRow(tr("Stoupání"),pitch);
        ui::bind_numeric_value_lock(pitch,"pitch",pending.value_locks,[this]{notify();});
        connect(pitch,&QDoubleSpinBox::valueChanged,this,[this](double p){pending.helical.pitch=p;notify();});
        const auto initial_spiral=pending.helical.spiral.value_or(document::FlatSpiralParameters{});
        auto* turns=new QDoubleSpinBox(this);turns->setObjectName("helicalTurns");
        turns->setDecimals(8);turns->setRange(.000001,1000);turns->setValue(initial_spiral.turns);
        turns->setSingleStep(.25);form->addRow(tr("Number of turns"),turns);
        const auto length=[&](const char* id,const QString& label,double value,double minimum=0.) {
            auto* field=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
            field->setObjectName(id);field->set_display_decimals(ui::numeric_decimal_places(this,4));
            field->setRange(minimum,1000000);field->setValue(value);form->addRow(label,field);
            return field;
        };
        auto* inner=length("spiralInnerLeg",tr("Inner straight end"),initial_spiral.inner_leg);
        auto* outer=length("spiralOuterLeg",tr("Outer straight end"),initial_spiral.outer_leg);
        auto* bend=length("spiralBendRadius",tr("End bend radius"),initial_spiral.bend_radius,.0001);
        const auto show_path=[=,this] {
            const bool flat=type->currentIndex()==1;
            form->setRowVisible(guide,!flat);
            section->setText(flat?tr("2. Skica průřezu…"):names[2]);
            static_cast<QLabel*>(form->labelForField(pitch))->setText(flat?tr("Radial pitch per turn"):tr("Stoupání"));
            form->setRowVisible(turns,flat);
            for(auto* field:{inner,outer,bend})form->setRowVisible(field,flat);
            bend->setEnabled(inner->value()>0||outer->value()>0);
        };
        const auto update_path=[=,this] {
            if(type->currentIndex()==1)
                pending.helical.spiral=document::FlatSpiralParameters{turns->value(),inner->value(),outer->value(),bend->value()};
            else pending.helical.spiral.reset();
            show_path();notify();
        };
        show_path();
        connect(type,&QComboBox::currentIndexChanged,this,update_path);
        connect(turns,&QDoubleSpinBox::valueChanged,this,update_path);
        for(auto* field:{inner,outer,bend})connect(field,&QDoubleSpinBox::valueChanged,this,update_path);
        auto* hand=new QComboBox(this);hand->setObjectName("helicalHandedness");
        hand->addItem(resource_foreground_icon("rotation-clockwise"),tr("Pravý"));
        hand->addItem(resource_foreground_icon("rotation-counterclockwise"),tr("Levý"));
        hand->setCurrentIndex(pending.helical.left_handed?1:0);form->addRow(tr("Směr vinutí"),hand);
        connect(hand,&QComboBox::currentIndexChanged,this,[this](int i){pending.helical.left_handed=i!=0;notify();});
        status_=new QLabel(this);status_->setWordWrap(true);form->addRow(status_);content_layout()->addLayout(form);install_operation_buttons();update_thin();refresh_choices();
    }
    void set_status(const QString& text){
        const auto base=sketcher::Sketch::from_serialized(pending.helical.sketches[0]);
        const auto any=[](const auto& values){return std::ranges::any_of(values,[](const auto& v){return !v.construction;});};
        const bool has_contour=any(base.circles)||any(base.ellipses)||any(base.segments)||any(base.arcs)||any(base.elliptical_arcs)||any(base.bsplines);
        if(pending.helical.spiral&&!single_base_circle(base)) {
            status_->setText(tr("A flat spiral requires a base circle."));return;
        }
        status_->setText(has_contour?text:tr("V první skice nakreslete jeden uzavřený základní obrys a vyberte jeho počáteční bod. Pomocné čáry označte jako konstrukční."));
    }
    void set_sketch(unsigned stage,const sketcher::Sketch& sketch){
        if(stage==1)document::helical_geometry::accept_guide_sketch(pending,sketch);
        else {
            pending.helical.sketches.at(stage)=sketch.serialized();
            // An accepted base edit defines the whole authored contour. A
            // previously automatic circle must not hide an added real curve.
            if(stage==0&&!single_base_circle(sketch)&&std::ranges::any_of(sketch.circles,
                    [&](const auto& c){return c.id==pending.helical.circle_id&&!c.construction;}))
                pending.helical.circle_id.clear();
            // Only accepting an explicit base-Sketch edit may switch away from
            // its removed circular definition. Evaluation never repairs an ID.
            if(stage==0&&!pending.helical.circle_id.empty()&&
                std::ranges::none_of(sketch.circles,[&](const auto& c){return c.id==pending.helical.circle_id&&!c.construction;})) {
                try {const document::helical_geometry::BaseContour contour(sketch);pending.helical.circle_id.clear();}
                catch(const std::exception&){}
            }
        }
        if(stage==0)refresh_choices();notify();
    }
    std::function<void(int)> request_reference;
    int active_reference()const{return active_reference_;}
    bool reference_inspected(int row)const{return inspected_.at(row);}
    const std::string& reference_id(int row)const{return row?pending.helical.start_point_id:pending.helical.circle_id;}
    bool accepts_reference(int row,const std::string& id)const {
        return row==1&&std::ranges::any_of(choices_[row],[&](const auto& choice){return choice.first==id;});
    }
    void arm_reference(int row){if(row!=1)return;active_reference_=row;set_active_reference_index(std::nullopt);refresh_fields();if(request_reference)request_reference(row);}
    bool accept_reference(const std::string& id){
        if(!accepts_reference(active_reference_,id))return false;
        reference_id(active_reference_)=id;active_reference_=-1;refresh_fields();notify();return true;
    }
    void end_reference_entry(){active_reference_=-1;inspected_.fill(false);refresh_fields();}
    void set_active_reference_index(std::optional<std::size_t> index) override {
        if(index)end_reference_entry();
        SweepPlacementDialog::set_active_reference_index(index);
    }
    void set_origin_selection_mode_active(bool active) override {
        if(active)end_reference_entry();
        SweepPlacementDialog::set_origin_selection_mode_active(active);
    }
    void refresh_choices(){
        for(auto& choices:choices_)choices.clear();
        const auto s=sketcher::Sketch::from_serialized(pending.helical.sketches[0]);std::set<std::string> centers;
        const auto unit=ui::document_unit(this,"Length","mm");
        const double scale=document::length_unit_mm(unit.toStdString());
        const auto number=[&](double value){return locale().toString(value/scale,'f',ui::numeric_decimal_places(this));};
        for(const auto& c:s.circles){centers.insert(c.center_point_id);if(!c.construction)choices_[0].emplace_back(c.id,tr("Kružnice %1 — ⌀%2 %3").arg(choices_[0].size()+1).arg(number(2*c.radius),unit));}
        for(const auto& c:s.ellipses)centers.insert(c.center_point_id);
        for(const auto& c:s.arcs)centers.insert(c.center_point_id);
        for(const auto& c:s.elliptical_arcs)centers.insert(c.center_point_id);
        const auto hidden=sketcher::hidden_derived_control_points(s);
        for(const auto& p:s.points)if(!centers.contains(p.id)&&
                (!hidden.contains(p.id)||p.id==reference_id(1)))choices_[1].emplace_back(p.id,tr("Bod %1 [%2; %3] %4").arg(choices_[1].size()+1).arg(number(p.x),number(p.y),unit));
        // Preserve an existing valid identity, including in an authored sketch
        // with helper circles. New input must be one whole contour: a circle
        // beside another authored curve must not silently hide that curve.
        if(pending.helical.circle_id.empty()&&single_base_circle(s))
            pending.helical.circle_id=choices_[0].front().first;
        if(reference_id(1).empty()&&choices_[1].size()==1)reference_id(1)=choices_[1].front().first;
        refresh_fields();
    }

protected:
    bool submit() override {try{document::PartDocument::reframe_helical_sketches(pending);commit_(pending);return true;}catch(const std::exception& e){set_status(tr(e.what()));return false;}}
private:
    static bool single_base_circle(const sketcher::Sketch& s) {
        const auto authored=[](const auto& values){return std::ranges::any_of(values,[](const auto& value){return !value.construction;});};
        return std::ranges::count_if(s.circles,[](const auto& c){return !c.construction;})==1&&
            !authored(s.segments)&&!authored(s.arcs)&&!authored(s.ellipses)&&
            !authored(s.elliptical_arcs)&&!authored(s.bsplines)&&
            std::ranges::none_of(s.texts,[](const auto& text){return text.modeling_geometry;});
    }
    std::function<void(document::HistoryContainer)> commit_;QLabel* status_{};
    std::array<ReferenceInputField*,2> fields_{};
    std::array<std::vector<std::pair<std::string,QString>>,2> choices_;
    std::array<bool,2> inspected_{};int active_reference_{-1};
    std::string& reference_id(int row){return row?pending.helical.start_point_id:pending.helical.circle_id;}
    void refresh_fields(){
        for(int row=0;row<2;++row)if(fields_[row]){
            const auto& id=reference_id(row);
            const auto found=std::ranges::find_if(choices_[row],[&](const auto& choice){return choice.first==id;});
            const auto label=id.empty()?(row?tr("Vyberte bod"):tr("Vyberte kružnici")):
                found==choices_[row].end()?QString::fromStdString(id):found->second;
            fields_[row]->present(QString::fromStdString(id),label,active_reference_==row,inspected_[row]);
            fields_[row]->field()->set_missing(!id.empty()&&found==choices_[row].end());
        }
    }
    void notify(){if(changed)changed();}
};
}
