#pragma once
#include "symbol_properties_dialog.hpp"
#include <zima/symbols/placement.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QHeaderView>
#include <QTableWidget>
#include <QToolButton>
#include <QPushButton>

namespace zima::app {
// The definition/variant editor is shared with Sketch insertion. This panel
// adds annotation attachment only; it never edits container placement.
class SymbolAttachmentDialog final : public SymbolDialog {
public:
    std::function<void()> changed;
    SymbolAttachmentDialog(symbols::Placement value,std::function<void(symbols::Placement)> commit,QWidget* parent,bool sheet=false)
        :SymbolDialog(value.symbol,{},[this,commit=std::move(commit)](auto instance){
            auto value=placement_;value.symbol=std::move(instance);value.validate();commit(std::move(value));
        },parent,sheet),placement_(std::move(value)),sheet_(sheet) {
        setObjectName("symbolAttachmentDialog");
        auto* panel=new QWidget(this);auto* form=new QFormLayout(panel);form->setContentsMargins(0,0,0,0);
        table_=new QTableWidget(1,3,panel);table_->setObjectName("symbolReference");
        table_->setHorizontalHeaderLabels({QString(),tr("Reference symbolu"),QString()});
        table_->setSelectionMode(QAbstractItemView::NoSelection);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->verticalHeader()->show();table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
        for(int column:{0,2}){table_->horizontalHeader()->setSectionResizeMode(column,QHeaderView::Fixed);table_->setColumnWidth(column,32);}
        table_->setFixedHeight(65);ui::install_reference_cell_delegate(table_);
        indicator_=ui::build_reference_row_indicator([this]{if(!attachment_editable_)return;placement_.reference.reset();placement_.paper_tangent.reset();placement_.paper_extension_start.reset();placement_.unresolved=false;active_=true;inspected_=false;refresh();notify();});
        table_->setCellWidget(0,0,indicator_);field_=new ui::ReferenceCellItem;table_->setItem(0,1,field_);
        eye_=ui::build_reference_inspection_button(false,false,[this](bool on){inspected_=on;refresh();notify();});
        table_->setCellWidget(0,2,ui::centered_cell_widget(eye_));form->addRow(table_);
        connect(table_,&QTableWidget::cellClicked,this,[this](int,int column){if(column==1&&attachment_editable_){active_=true;refresh();notify();}});
        leader_=new QCheckBox(tr("Odkazová čára"),panel);leader_->setObjectName("symbolLeader");leader_->setChecked(placement_.leader);
        form->addRow(leader_);connect(leader_,&QCheckBox::toggled,this,[this](bool on){placement_.leader=on;if(on&&placement_.symbol.x==0&&placement_.symbol.y==0&&placement_.leader_bends.empty())set_anchor(15,5);else notify();});
        auto* ending=new QComboBox(panel);ending->setObjectName("symbolLeaderEnding");
        ending->addItems({tr("Šipka"),tr("Trojúhelník"),tr("Tečka")});
        ending->setCurrentIndex(static_cast<int>(placement_.leader_ending));form->addRow(tr("Zakončení odkazu"),ending);
        ending->setEnabled(placement_.leader);connect(leader_,&QCheckBox::toggled,ending,&QWidget::setEnabled);
        connect(ending,&QComboBox::currentIndexChanged,this,[this](int index){placement_.leader_ending=static_cast<symbols::LeaderEnding>(index);refresh_perpendicular();notify();});
        {
            perpendicular_=new QCheckBox(tr("Odkaz kolmý k entitě"),panel);perpendicular_->setObjectName("symbolPerpendicularLeader");
            refresh_perpendicular();form->addRow(perpendicular_);
            connect(perpendicular_,&QCheckBox::toggled,this,[this](bool on){placement_.perpendicular_leader=on;notify();});
        }
        shelf_mode_=new QComboBox(panel);shelf_mode_->setObjectName("symbolShelfMode");
        shelf_mode_->addItems({tr("Pod symbolem"),tr("K uchopovacímu bodu")});shelf_mode_->setCurrentIndex(placement_.short_shelf?1:0);
        form->addRow(tr("Police odkazu"),shelf_mode_);
        shelf_length_=coordinate_input(ui::InputQuantity::Length,panel,sheet_);shelf_length_->setObjectName("symbolShelfLength");shelf_length_->setRange(.1,1000000);shelf_length_->setValue(placement_.shelf_length);
        form->addRow(tr("Délka police"),shelf_length_);shelf_length_->setEnabled(placement_.short_shelf);
        connect(shelf_mode_,&QComboBox::currentIndexChanged,this,[this](int i){placement_.short_shelf=i==1;shelf_length_->setEnabled(i==1);notify();});
        connect(shelf_length_,&QDoubleSpinBox::valueChanged,this,[this](double v){placement_.shelf_length=v;notify();});
        const auto definition=symbols::Definition::from_serialized(placement_.symbol.definition);
        if(definition.frame_layout||definition.reference_line_layout) {
            // Framed tolerances and welds have their own reference line.
            // They do not offer a separate roughness-symbol shelf.
            placement_.short_shelf=false;
            const QSignalBlocker blocked(shelf_mode_);shelf_mode_->setCurrentIndex(0);
            form->labelForField(shelf_mode_)->hide();shelf_mode_->hide();
            if(definition.reference_line_layout){form->labelForField(shelf_length_)->hide();shelf_length_->hide();}
            else shelf_length_->setEnabled(true);
        }
        if(definition.reference_line_layout) {
            around_=new QCheckBox(tr("Svar dokola"),panel);around_->setObjectName("symbolWeldAllAround");
            around_->setChecked(placement_.weld_all_around);around_->setEnabled(placement_.leader);form->addRow(around_);
            connect(leader_,&QCheckBox::toggled,around_,&QWidget::setEnabled);
            connect(around_,&QCheckBox::toggled,this,[this](bool on){placement_.weld_all_around=on;notify();});
        }
        auto* origin_panel=new QWidget(this);auto* origin_form=new QFormLayout(origin_panel);origin_form->setContentsMargins(0,0,0,0);
        editor_layout()->insertWidget(editor_layout()->count()-1,origin_panel);
        const std::array labels{tr("Počátek X"),tr("Počátek Y"),tr("Počátek Z")};
        for(std::size_t i=0;i<3;++i){origin_[i]=coordinate_input(ui::InputQuantity::Length,origin_panel,sheet_);origin_[i]->setObjectName(QString("symbolOrigin%1").arg(i));
            origin_[i]->setRange(-1000000,1000000);origin_form->addRow(labels[i],origin_[i]);
            connect(origin_[i],&QDoubleSpinBox::valueChanged,this,[this]{placement_.frame.origin={origin_[0]->value(),origin_[1]->value(),origin_[2]->value()};notify();});}
        if(sheet_){origin_form->labelForField(origin_[2])->hide();origin_[2]->hide();}
        unresolved_=new QLabel(tr("Reference není dostupná. Symbol zachovává poslední polohu."),panel);unresolved_->setWordWrap(true);form->addRow(unresolved_);
        editor_layout()->insertWidget(0,panel);active_=!placement_.reference;refresh();
        set_preview_callback([this](const auto& instance){
            placement_.symbol=instance;
            if(around_) {
                const bool spot=symbols::is_interface_spot(symbol_definition(),instance.variant);
                around_->setVisible(!spot);
                placement_.weld_all_around=!spot&&around_->isChecked();
            }
            notify();
        });
    }
    const symbols::Placement& pending_placement()const{return placement_;}
    void set_spatial_anchor(kernel::Vec3 value){placement_.offset_z=value.z;set_anchor(value.x,value.y);}
    void set_shelf_anchor(kernel::Vec3 value,double length){const QSignalBlocker blocked(shelf_length_);placement_.shelf_length=length;shelf_length_->setValue(length);set_spatial_anchor(value);}
    void begin_entry(){active_=true;refresh();notify();}
    bool active()const{return active_;}
    bool inspected()const{return inspected_;}
    void set_attachment_editable(bool editable){attachment_editable_=editable;if(!editable)active_=false;refresh();}
    void set_model_owned_presentation() {
        model_owned_=true;set_attachment_editable(false);set_source_owned_presentation();
        table_->hide();origin_[0]->parentWidget()->hide();perpendicular_->hide();refresh();
    }
    void end_entry(){active_=inspected_=false;refresh();notify();}
    void set_planar_placement(symbols::Placement value){placement_=std::move(value);active_=false;refresh();notify();}
    void set_surface(const kernel::FaceReference& face,const std::string& document,kernel::Vec3 contact) {
        symbols::attach_to_surface(placement_,face,document,contact,placement_.reference&&placement_.reference->reversed);
        active_=false;refresh();notify();
    }
private:
    bool submit() override {
        if(sheet_&&!model_owned_&&(!placement_.reference||placement_.unresolved))return false;
        return SymbolDialog::submit();
    }
    symbols::Placement placement_;bool active_{},inspected_{},sheet_{},attachment_editable_{true},model_owned_{};
    QTableWidget* table_{};ui::ReferenceCellItem* field_{};QWidget* indicator_{};QToolButton* eye_{};
    QComboBox* shelf_mode_{};QDoubleSpinBox* shelf_length_{};
    QCheckBox* leader_{},*perpendicular_{},*around_{};QLabel* unresolved_{};std::array<QDoubleSpinBox*,3> origin_{};
    void notify(){if(changed)changed();}
    void refresh_perpendicular(){
        const bool triangle=placement_.leader_ending==symbols::LeaderEnding::Triangle;
        if(triangle)placement_.perpendicular_leader=true;
        const QSignalBlocker blocked(perpendicular_);perpendicular_->setChecked(placement_.perpendicular_leader);perpendicular_->setEnabled(!triangle);
    }
    void refresh(){
        refresh_perpendicular();
        const auto identity=placement_.reference?QString::fromStdString(placement_.reference->semantic_key):QString{};
        field_->setText(identity.isEmpty()?tr("Vyberte plochu, hranu nebo bod."):(tr("Reference symbolu")));field_->setToolTip(identity);
        if(identity.isEmpty())field_->clear_reference();else field_->set_reference(identity);
        field_->set_active_input(active_);field_->set_inspected(inspected_);ui::set_reference_row_populated(indicator_,placement_.reference.has_value());
        indicator_->setVisible(attachment_editable_);
        eye_->setEnabled(placement_.reference.has_value());eye_->setChecked(inspected_);table_->viewport()->update();
        const auto& p=placement_.frame.origin;const std::array values{p.x,p.y,p.z};
        for(std::size_t i=0;i<3;++i){const QSignalBlocker blocked(origin_[i]);origin_[i]->setValue(values[i]);origin_[i]->setEnabled(!placement_.reference);}
        unresolved_->setVisible(placement_.unresolved);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(model_owned_||!sheet_||(placement_.reference&&!placement_.unresolved));
    }
};
}
