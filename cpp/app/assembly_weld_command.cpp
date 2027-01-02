#include "workspace/workspace_internal.hpp"
#include "document_tools_dialogs.hpp"
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <QTreeWidgetItemIterator>
#include "reference_display.hpp"
#include "sheet_anchor_controls.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/symbols/definition.hpp>
#include <zima/symbols/placement.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/assembly/weld_support.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/document/material_library.hpp>
#include <zima/document/physical_properties.hpp>
#include <QElapsedTimer>
#include <QMouseEvent>
#include "../tests/profile_solid_fixture.hpp"
#include <zima/document/component_source.hpp>
#include <iostream>
#include <numbers>
#include "application_settings.hpp"
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QSettings>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QDirIterator>
#include <QFormLayout>
#include <QHeaderView>
#include <QTableWidget>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {
namespace {
using assembly::Weld;
using assembly::WeldDefinition;
using assembly::WeldFace;
using LimitMode=assembly::WeldLimit::Mode;
using Kind=WeldDefinition::Kind;
symbols::Placement weld_symbol(const QString& root,const Weld* weld=nullptr) {
    const auto file=QDir(root).filePath("welding/ZE-WELDING-ISO2553.symz");
    const auto definition=symbols::Definition::load(std::filesystem::path(file.toStdU16String()));
    symbols::Placement placement;
    auto& symbol=placement.symbol;
    symbol.id=kernel::make_stable_id();
    symbol.definition=definition.serialized();
    symbol.variant=definition.default_variant;
    placement.leader_ending=definition.leader_ending;
    placement.leader=definition.frame_layout.has_value()||definition.reference_line_layout.has_value();
    if(placement.leader){symbol.x=15;symbol.y=8;}
    placement.perpendicular_leader=true;
    if(weld) {
        const auto& d=weld->definition;
        const auto mm=[](double n){
            auto s=QString::number(n,'f',6);
            while(s.endsWith('0'))s.chop(1);
            if(s.endsWith('.'))s.chop(1);
            return s.toStdString();
        };
        symbol.use_cad_variant=false;
        placement.weld_all_around=weld->calculated()&&d.full&&weld->route&&weld->route->closed;
        if(d.is_seam()) {
            symbol.variant="SEAM/interface";
            symbol.text_values["Seam width"]=mm(d.size);
            symbol.text_values["Seam length"]=weld->calculated()&&weld->route?mm(weld->route->span):"";
        }else if(d.is_spot()){
            symbol.variant="SPOT/interface";
            symbol.text_values["Spot diameter"]=mm(d.size);
            symbol.text_values["Spot series"]=d.count>1?std::to_string(d.count)+" ("+mm(d.pitch)+")":"";
        } else {
            const bool fillet=d.kind==Kind::Fillet;
            const std::string kind=fillet?"FILLET":d.kind==Kind::FlareBevel?"FLARE-BEVEL":
                d.kind==Kind::FlareV?"FLARE-V":d.kind==Kind::SingleV?"V-BUTT":
                d.kind==Kind::SingleBevel?"BEVEL-BUTT":"SQUARE-BUTT";
            const auto contour=d.crown<0?"concave":d.crown>0?"convex":"flat";
            const bool both=(fillet||d.kind==Kind::SingleBevel)&&weld->route&&
                d.continuation.size()==1&&workspace::weld_both_sides(*weld->route);
            const std::string side=both?"/both_sides":"/arrow_side";
            symbol.variant=kind+"/"+contour+side;
            // A custom library can still contain the original family.
            if(!definition.variants.contains(symbol.variant))symbol.variant=kind+side;
            symbol.text_values["Arrow size"]=d.to_rim&&(d.kind==Kind::Butt||(!both&&!d.continuation.empty()))?
                "":(fillet?"a":"s")+mm(d.size);
            symbol.text_values["Arrow length"]=d.full?"":d.count==1?mm(d.length):
                std::to_string(d.count)+" x "+mm(d.length)+" ("+mm(d.pitch-d.length)+")";
            if(both){symbol.text_values["Other size"]=d.to_rim?"s"+mm(weld->route->following.front().limit):
                    symbol.text_values["Arrow size"];
                symbol.text_values["Other length"]=symbol.text_values["Arrow length"];}
        }
        if(!definition.variants.contains(symbol.variant))throw std::invalid_argument("Invalid weld definition.");
    }
    return placement;
}

class WeldDialog final : public ui::PropertiesSubWindow {
public:
    Weld pending;
    workspace::ModelingConfirmation confirmation;
    std::function<void()> changed,commit;
    QComboBox* representation{};
    std::function<QString(const WeldFace&)> label;
    int active{-1};
    std::vector<unsigned char> inspected{0,0};
    std::function<void()> perimeter;
    QPushButton* add_pair{};
    QPushButton* around{};
    QComboBox* ends{};
    QCheckBox* rim{};
    QDoubleSpinBox* size_field{};
    QCheckBox* full_run{};
    QComboBox* kind{};
    QCheckBox* limits{};
    std::array<QCheckBox*,2> trim{};
    WeldFace empty;
    bool entering_limit()const{return active>=rows();}
    int total_rows()const{return rows()+(limits->isChecked()?2:0);}
    int rows()const{return 2+2*int(pending.definition.continuation.size());}
    WeldFace& ref_at(int i) {
        auto& d=pending.definition;
        if(i>=rows()){
            auto& limit=d.end_faces.at(i-rows());
            return limit?static_cast<WeldFace&>(*limit):empty;
        }
        return i<2?d.faces.at(i):d.continuation.at(i/2-1)[i%2];
    }
    void rebuild_pairs() {
        faces_->setRowCount(2);
        inspected.resize(2);triangle_hint.resize(2);arrows_.resize(2);eyes_.resize(2);
        faces_->setRowCount(total_rows());
        for(int i=2;i<total_rows();++i) {
            inspected.push_back(0);triangle_hint.push_back(0);
            faces_->setRowHeight(i,34);
            faces_->setItem(i,0,new QTableWidgetItem(QString::number(i>=rows()?i+1:i/2+1)));
            auto* control=ui::build_reference_row_indicator([this,i] {
                auto& d=pending.definition;
                if(i>=rows()) {
                    d.end_faces[i-rows()].reset();inspected[i]=false;active=i;refresh();return;
                }
                d.continuation.erase(d.continuation.begin()+i/2-1);d.pointed.clear();
                active=-1;rebuild_pairs();refresh();
            });
            control->findChild<QPushButton*>()->setToolTip(i>=rows()?tr("Clear the weld limit."):tr("Remove this weld segment."));
            arrows_.push_back(control);
            faces_->setCellWidget(i,1,ui::centered_cell_widget(control));
            faces_->setItem(i,2,new ui::ReferenceCellItem);
            auto* eye=ui::build_reference_inspection_button(false,false,[this,i](bool on){inspected[i]=on;refresh();});
            eyes_.push_back(eye);
            faces_->setCellWidget(i,3,ui::centered_cell_widget(eye));
            if(i<rows()&&(pending.definition.is_flare()||pending.definition.kind==Kind::SingleBevel)&&i%2==0)faces_->setRowHidden(i,true);
        }
        const bool bounded=limits->isChecked();
        if(full_run)full_run->setEnabled(!bounded&&(pending.definition.kind==Kind::Fillet||
            (rows()==2&&(pending.definition.kind!=Kind::Butt||!pending.definition.to_rim))));
        if(kind)kind->setEnabled(rows()==2&&!bounded);
        if(ends)ends->setEnabled(!bounded);
    }
    std::vector<std::size_t> triangle_hint{0,0};
    std::array<std::optional<workspace::WeldEdgeInput>,2> edge_inputs;
    QCheckBox* allow_edges{};
    bool accepts_edges() const {
        return active<2&&pending.definition.kind==Kind::Fillet&&allow_edges->isChecked();
    }
    QCheckBox* add_symbol{};
    QLabel* spacing{};

    bool inspect_path{};
    std::function<void()> update_path;
    WeldDialog(Weld initial,const QString& root,QWidget* parent,bool creating=false,const assembly::AssemblyDocument* model=nullptr)
        :PropertiesSubWindow(creating?tr("Weld…"):tr("3D weld…"),parent),pending(std::move(initial)) {
        setObjectName("assemblyWeldDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        setProperty("originSelectionBound",true);
        auto& d=pending.definition;
        auto* form=new QFormLayout;
        content_layout()->addLayout(form);
        if(creating) {
            representation=new QComboBox(this);
            representation->setObjectName("weldRepresentation");
            representation->addItems({tr("3D weld"),tr("Weld symbol (ISO 2553)…")});
            form->addRow(tr("Weld representation"),representation);
        }
        auto* type=new QComboBox(this);
        type->setObjectName("weldKind");kind=type;
        type->addItems({tr("Fillet weld"),tr("Square butt weld"),tr("Resistance spot weld"),
                        tr("Flare bevel weld"),tr("Flare V weld"),
                        tr("Tupý V svar"),tr("Tupý půl-V svar"),tr("Resistance seam weld")});
        type->setCurrentIndex(static_cast<int>(d.kind));
        form->addRow(tr("Typ"),type);
        auto* hint=new QLabel(this);
        hint->setWordWrap(true);
        form->addRow(hint);
        allow_edges=new QCheckBox(tr("Allow straight edge selection"),this);
        allow_edges->setObjectName("weldAllowEdges");
        allow_edges->setToolTip(tr("You can also select a straight edge and the mating face."));
        form->addRow(allow_edges);
        faces_=new QTableWidget(2,4,this);
        faces_->setObjectName("weldFaces");
        faces_->setHorizontalHeaderLabels({tr("Č."),{},tr("Plocha"),{}});
        faces_->verticalHeader()->hide();
        faces_->setSelectionMode(QAbstractItemView::NoSelection);
        faces_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        ui::install_reference_cell_delegate(faces_);
        for(int col:{0,1,3}){
            faces_->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);
            faces_->setColumnWidth(col,34);
        }
        faces_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        for(int i=0;i<2;++i) {
            faces_->setRowHeight(i,34);
            faces_->setItem(i,0,new QTableWidgetItem(QString::number(i+1)));
            arrows_[i]=ui::build_reference_row_indicator([this,i]{clear_face(i);});
            faces_->setCellWidget(i,1,ui::centered_cell_widget(arrows_[i]));
            faces_->setItem(i,2,new ui::ReferenceCellItem);
            if(d.faces[i].key.empty()&&active<0)active=i;
            eyes_[i]=ui::build_reference_inspection_button(false,false,[this,i](bool on){
                inspected[i]=on;refresh();
            });
            faces_->setCellWidget(i,3,ui::centered_cell_widget(eyes_[i]));
        }
        connect(faces_,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(column==2){active=row;refresh();}
        });
        connect(allow_edges,&QCheckBox::toggled,this,[this](bool on) {
            faces_->horizontalHeaderItem(2)->setText(on?tr("Face or edge"):tr("Plocha"));
            // Until the other support is picked an edge only proposes a
            // possible face. Do not retain it as an explicit face selection.
            if(!on)for(int row=0;row<2;++row)if(edge_inputs[row]) {
                clear_face(row);
                return;
            }
            notify();
        });
        faces_->setMinimumHeight(faces_->horizontalHeader()->sizeHint().height()+2*faces_->frameWidth()+68);
        faces_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        content_layout()->addWidget(faces_,1);
        auto* options=new QHBoxLayout;
        add_pair=new QPushButton(ui::reference_arrow_icon(Qt::RightArrow),tr("Add segment"),this);
        add_pair->setObjectName("weldAddPair");
        around=new QPushButton(tr("Around perimeter"),this);around->setObjectName("weldPerimeter");
        limits=new QCheckBox(tr("Weld limits"),this);
        limits->setObjectName("weldLimitFaces");limits->setChecked(d.limited());
        options->addWidget(add_pair);options->addWidget(around);options->addWidget(limits);options->addStretch();
        connect(limits,&QCheckBox::toggled,this,[this](bool on) {
            auto& def=pending.definition;
            if(!on)def.end_faces={};
            if(active>=2)active=-1;
            rebuild_pairs();
            if(on&&!def.faces[0].key.empty()&&!def.faces[1].key.empty()) {
                active=rows();faces_->scrollToBottom();
            }
            refresh();
        });
        content_layout()->addLayout(options);
        auto* trims=new QHBoxLayout;
        for(int i=0;i<2;++i) {
            trim[i]=new QCheckBox(i?tr("Trim end to face"):tr("Trim start to face"),this);
            trim[i]->setObjectName(i?"weldTrimEnd":"weldTrimStart");
            trim[i]->setToolTip(tr("Clear to cut perpendicular to the weld at the intersection with the plane."));
            trim[i]->hide();trims->addWidget(trim[i]);
            connect(trim[i],&QCheckBox::toggled,this,[this,i](bool on) {
                auto& ref=pending.definition.end_faces[i];
                if(ref&&ref->planar()){ref->mode=on?LimitMode::TrimToPlane:LimitMode::PlaneStation;refresh();}
            });
        }
        trims->addStretch();content_layout()->addLayout(trims);
        connect(around,&QPushButton::clicked,this,[this]{if(perimeter)perimeter();});
        connect(add_pair,&QPushButton::clicked,this,[this] {
            auto& def=pending.definition;
            auto next=def.faces;next[1]={};
            def.continuation.push_back(std::move(next));
            rebuild_pairs();active=rows()-1;
            if(def.is_flare()||def.kind==Kind::SingleBevel)full_run->setChecked(true);
            faces_->scrollToBottom();refresh();
        });
        form=new QFormLayout;content_layout()->addLayout(form);
        auto* rail=new QTableWidget(1,4,this);
        rail->setObjectName("weldPath");rail->verticalHeader()->hide();
        rail->setHorizontalHeaderLabels({tr("Č."),{},tr("Seam path"),{}});
        rail->setEditTriggers(QAbstractItemView::NoEditTriggers);
        rail->setSelectionMode(QAbstractItemView::NoSelection);
        ui::install_reference_cell_delegate(rail);
        for(int col:{0,1,3}){rail->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);rail->setColumnWidth(col,34);}
        rail->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        rail->setRowHeight(0,34);rail->setFixedHeight(rail->horizontalHeader()->sizeHint().height()+40);
        rail->setItem(0,0,new QTableWidgetItem("1"));
        auto* field=new ui::ReferenceCellItem;rail->setItem(0,2,field);
        auto* eye=ui::build_reference_inspection_button(false,false,[this,field](bool on){
            inspect_path=on;field->set_inspected(on);notify();
        });
        rail->setCellWidget(0,3,ui::centered_cell_widget(eye));
        form->addRow(rail);
        auto* paths=new QMenu(rail);paths->setObjectName("seamPaths");
        if(model) {
            for(const auto& entry:model->complete_history_order()) {
                if(entry.id==pending.id)break;
                if(entry.kind!=assembly::AssemblyDocument::HistoryKind::Sketch||!model->history_visible(entry.id))continue;
                const auto* container=model->find_sketch_container(entry.id);
                if(!container||container->suppressed||!container->placement.reference_valid)continue;
                for(const auto& item:model->sketches)if(item.owner_container_id==entry.id)
                    paths->addAction(QString::fromStdString(item.name))->setData(QString::fromStdString(item.id));
            }
        }
        auto* arrow=ui::build_reference_row_indicator([this]{
            pending.definition.seam_sketch.clear();inspect_path=false;update_path();notify();
        });
        rail->setCellWidget(0,1,ui::centered_cell_widget(arrow));
        update_path=[this,paths,field,arrow,eye] {
            auto& id=pending.definition.seam_sketch;
            field->clear_reference();field->setText(tr("Vyberte…"));
            if(!id.empty()){
                field->set_reference(QString::fromStdString(id));
                field->setText(QString::fromStdString(id));field->set_missing(true);
                for(auto* a:paths->actions())if(a->data().toString().toStdString()==id){
                    field->set_missing(false);field->setText(a->text());break;
                }
            }
            ui::set_reference_row_populated(arrow,!id.empty());
            eye->setEnabled(!id.empty()&&!field->text().isEmpty()&&field->text()!=QString::fromStdString(id));
            const QSignalBlocker block(eye);eye->setChecked(inspect_path);field->set_inspected(inspect_path);
        };
        connect(paths,&QMenu::triggered,this,[this](QAction* selected) {
            pending.definition.seam_sketch=selected->data().toString().toStdString();
            inspect_path=false;update_path();notify();
        });
        connect(paths,&QMenu::aboutToHide,this,[field]{field->set_active_input(false);});
        connect(rail,&QTableWidget::cellClicked,this,[this,paths,field,rail](int,int col) {
            if(col!=2)return;
            active=-1;refresh();
            if(paths->isEmpty()){status->setText(tr("Create a sketch in the contact plane before the weld."));return;}
            field->set_active_input(true);paths->popup(rail->viewport()->mapToGlobal(rail->visualItemRect(field).bottomLeft()));
        });
        update_path();
        ends=new QComboBox(this);ends->setObjectName("weldEndMode");
        ends->addItems({tr("Depth strip"),tr("Face intersection"),tr("Transition between ends")});
        ends->setCurrentIndex(d.kind==Kind::Butt&&d.to_rim?(d.blend?2:1):0);
        form->addRow(tr("End treatment"),ends);
        rim=new QCheckBox(tr("Fill to rim"),this);rim->setObjectName("weldRim");
        rim->setChecked(creating||((d.is_flare()||d.is_groove())&&d.to_rim));form->addRow(rim);
        auto* materials=new QComboBox(this);
        materials->setObjectName("weldMaterial");
        const auto saved=d.material;
        const double saved_density=d.density_kg_m3;
        if(!saved.empty())materials->addItem(QString::fromStdString(saved));
        QDirIterator entries(root.isEmpty()?QStringLiteral("config/materials"):root,
                              {"*.matz"},QDir::Files,QDirIterator::Subdirectories);
        QMap<QString,QString> names;
        while(entries.hasNext()) {
            entries.next();
            names.insert(entries.fileInfo().completeBaseName(),entries.filePath());
        }
        for(auto it=names.cbegin();it!=names.cend();++it)
            if(it.key()!=QString::fromStdString(saved))materials->addItem(it.key(),it.value());
        if(saved.empty()&&materials->findText("S235JR")>=0)materials->setCurrentText("S235JR");
        form->addRow(tr("Material"),materials);
        auto* density=new QLabel(this);
        form->addRow(tr("Density"),density);
        const auto select_material=[this,materials,density,saved,saved_density] {
            auto& def=pending.definition;
            def.material=materials->currentText().toStdString();
            def.density_kg_m3=0;
            if(def.material==saved)def.density_kg_m3=saved_density;
            else try {
                const auto data=document::load_material_library(std::filesystem::u8path(materials->currentData().toString().toStdString()));
                struct Parameters {
                    const std::map<std::string,std::string>& physical_parameters;
                    const std::map<std::string,std::string>& physical_parameter_units;
                };
                def.density_kg_m3=document::material_density_kg_mm3(Parameters{data.properties,data.units}).value_or(0.)*1e9;
            }catch(const std::exception&){ /* Invalid library entries cannot be accepted. */ }
            density->setText(def.density_kg_m3>0?QLocale().toString(def.density_kg_m3,'g',9)+" kg/m³":
                             tr("Choose a weld material with a positive density."));
        };
        select_material();
        connect(materials,&QComboBox::currentIndexChanged,this,select_material);
        auto length=[this,form](const char* name,QLabel* caption,double& value,double minimum) {
            auto* field=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
            field->setObjectName(name);field->setRange(minimum,1e9);field->setValue(value);
            form->addRow(caption,field);
            connect(field,&QDoubleSpinBox::valueChanged,this,[this,&value](double v){value=v;notify();});
            return field;
        };
        auto* size=new QLabel(this);
        size_field=length("weldSize",size,d.size,1e-6);
        auto* contour=new QComboBox(this);
        contour->setObjectName("weldContour");
        contour->addItems({tr("Flat weld face"),tr("Convex weld face"),tr("Concave weld face")});
        contour->setCurrentIndex(d.crown<0?2:d.crown>0?1:0);
        form->addRow(tr("Weld face contour"),contour);
        auto* crown=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
        crown->setObjectName("weldCrown");
        crown->setRange(0.001,1e9);
        crown->setValue(d.crown==0?.5:std::abs(d.crown));
        form->addRow(tr("Arc height"),crown);
        const auto cap=[this,form,contour,crown] {
            auto& def=pending.definition;
            const int index=contour->currentIndex();
            form->setRowVisible(crown,!def.resistance()&&index!=0);
            def.crown=index==0?0.:index==1?crown->value():-crown->value();
            notify();
        };
        connect(contour,&QComboBox::currentIndexChanged,this,cap);
        connect(crown,&QDoubleSpinBox::valueChanged,this,cap);
        auto* opposite=new QCheckBox(tr("Fill from the other side"),this);
        opposite->setChecked(d.opposite);
        form->addRow(QString(),opposite);
        connect(opposite,&QCheckBox::toggled,this,[this](bool on){pending.definition.opposite=on;notify();});
        auto* x=length("spotCentreX",new QLabel(tr("Row centre X"),this),d.spot_x,-1e9);
        auto* y=length("spotCentreY",new QLabel(tr("Row centre Y"),this),d.spot_y,-1e9);
        auto* angle=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,this);
        angle->setObjectName("spotAngle");angle->setRange(-360.,360.);angle->setValue(d.spot_angle);
        form->addRow(tr("Row angle"),angle);
        connect(angle,&QDoubleSpinBox::valueChanged,this,[this](double v){pending.definition.spot_angle=v;notify();});
        auto* full=new QCheckBox(tr("Full length"),this);
        full_run=full;full->setObjectName("weldFull");full->setChecked(d.full);
        form->addRow(QString(),full);
        auto* anchors=sheet_anchor::make_row(this,"weld",[this](int position){
            auto& def=pending.definition;
            def.reverse=position==sheet_anchor::Last;
            def.centred=position==sheet_anchor::Middle;
            notify();
        });
        auto* group=anchors->findChild<QButtonGroup*>("weldAnchorGroup");
        group->button(sheet_anchor::Middle)->setToolTip(tr("Centre the entire weld run on the joint."));
        group->button(d.centred?sheet_anchor::Middle:d.reverse?sheet_anchor::Last:sheet_anchor::First)->setChecked(true);
        form->addRow(anchors);
        auto* offset=length("weldOffset",new QLabel(tr("Start offset"),this),d.offset,0);
        auto* segment=length("weldLength",new QLabel(tr("Segment length"),this),d.length,1e-6);
        auto* count=new QSpinBox(this);
        count->setObjectName("weldCount");count->setRange(1,1000);count->setValue(d.count);
        form->addRow(tr("Počet"),count);
        auto* pitch=length("weldPitch",new QLabel(tr("Pitch"),this),d.pitch,1e-6);
        spacing=new QLabel(this);spacing->setObjectName("weldSpacing");spacing->setWordWrap(true);
        form->addRow(spacing);
        add_symbol=new QCheckBox(tr("Place an ISO 2553 symbol after OK"),this);
        add_symbol->setObjectName("weldAddSymbol");
        form->addRow(add_symbol);
        const auto repeat=[=,this] {
            auto& def=pending.definition;
            const bool spot=def.is_spot();
            def.full=def.is_seam()||(!spot&&full->isChecked());def.count=def.is_seam()?1:count->value();
            for(QWidget* control:std::array<QWidget*,3>{anchors,offset,segment})
                form->setRowVisible(control,!spot&&!def.full);
            form->setRowVisible(spacing,!spot&&!def.full);
            form->setRowVisible(count,!def.full);
            form->setRowVisible(angle,spot&&def.count>1);
            limits->setVisible(!def.resistance()&&def.full&&!(def.kind==Kind::Butt&&def.to_rim));
            form->setRowVisible(pitch,!def.full&&def.count>1);notify();
        };
        const auto set_kind=[=,this](int i) {
            auto& def=pending.definition;
            def.kind=static_cast<Kind>(i);
            if(def.is_groove())opposite->setChecked(false);
            const bool whole=i==1&&ends->currentIndex()!=0;
            def.blend=whole&&ends->currentIndex()==2;
            def.to_rim=whole||((def.is_flare()||def.is_groove())&&rim->isChecked());
            if(whole){full->setChecked(true);contour->setCurrentIndex(0);}
            form->setRowVisible(ends,i==1);
            form->setRowVisible(rim,def.is_flare()||def.is_groove());
            form->setRowVisible(size_field,!def.to_rim);
            full->setEnabled(!limits->isChecked()&&(i==0||(rows()==2&&!whole)));
            add_pair->setVisible(i==0||i==3||i==6);around->setVisible(i==0);
            const bool spot=def.is_spot();
            const bool seam=def.is_seam();
            form->setRowVisible(rail,seam);
            if(seam&&!def.continuation.empty()) {
                def.continuation.clear();def.pointed.clear();active=-1;rebuild_pairs();
            }
            size->setText(seam?tr("Seam width"):spot?tr("Spot weld diameter"):i?tr("Fill depth"):tr("Throat a"));
            hint->setText(seam?tr("Select two touching sheet faces and a sketch in their contact plane. The seam extends half its width to each side."):spot?tr("Select two touching sheet faces. The row centre is offset from the centre of their overlap in the first sheet's frame."):
                i==3?tr("Select the flat end face first, then the outside radius of the other part."):
                i==4?tr("Select two outside radii with parallel axes."):
                i==5?tr("Select the two bevel faces of the V groove."):
                i==6?tr("Select the straight end first, then the bevel face."):
                whole?tr("Select two opposing parallel end faces."):i?tr("Select opposite parallel faces with a positive root gap."):
                  tr("Select two faces meeting along a line or a circular arc."));
            for(QWidget* field:std::array<QWidget*,4>{materials,density,contour,full})
                form->setRowVisible(field,!def.resistance());
            form->setRowVisible(crown,!def.resistance()&&contour->currentIndex()!=0);
            form->setRowVisible(opposite,(i==1&&!whole)||def.is_flare());
            form->setRowVisible(x,spot);form->setRowVisible(y,spot);
            if(i!=0)allow_edges->setChecked(false);
            allow_edges->setVisible(i==0);
            form->setRowVisible(contour,!def.resistance()&&!whole);
            form->setRowVisible(full,!def.resistance()&&!whole);
            if(def.resistance()){def.material.clear();def.density_kg_m3=0;}
            if(!def.resistance()&&def.material.empty())select_material();
            repeat();
            if(changed)refresh();
        };
        rebuild_pairs();
        set_kind(type->currentIndex());
        connect(ends,&QComboBox::currentIndexChanged,this,[type,set_kind](int){set_kind(type->currentIndex());});
        connect(rim,&QCheckBox::toggled,this,[type,set_kind](bool){set_kind(type->currentIndex());});
        connect(type,&QComboBox::currentIndexChanged,this,set_kind);
        connect(full,&QCheckBox::toggled,this,repeat);
        connect(count,&QSpinBox::valueChanged,this,repeat);repeat();
        status=new QLabel(this);status->setWordWrap(true);status->setObjectName("weldStatus");
        content_layout()->addWidget(status);
        set_initial_size({650,840});
    }
    void select(const assembly::AssemblyDocument& doc,WeldFace face,std::optional<workspace::WeldEdgeInput> edge,
                LimitMode mode=LimitMode::TrimToPlane) {
        if(entering_limit()) {
            auto& target=pending.definition.end_faces[active-rows()];
            if(target&&target->mode==LimitMode::PlaneStation&&mode==LimitMode::TrimToPlane)mode=target->mode;
            target.emplace(face,mode);
            inspected[active]=true;active=-1;refresh();return;
        }
        if(active<0||face.same_part(ref_at(active^1)))return;
        if(active>=2) {
            if(!face.same_part(ref_at(active%2)))return;
            ref_at(active)=std::move(face);inspected[active]=true;
            active=ref_at(active^1).key.empty()?(active^1):-1;
            refresh();return;
        }
        auto& def=pending.definition;
        auto trial=def;
        auto inputs=edge_inputs;inputs[active]=std::move(edge);
        trial.faces[active]=std::move(face);
        if((inputs[0]||inputs[1])&&!trial.faces[1-active].key.empty()) {
            // Resolve adjacent planar sides against the exact, finite joint.
            // Never use the first face in the renderer as a tie breaker.
            std::optional<WeldDefinition> chosen;
            const auto choices=[&](unsigned i){return inputs[i]?inputs[i]->faces:std::vector{trial.faces[i]};};
            const auto first=choices(0),second=choices(1);
            for(const auto& a:first)for(const auto& b:second){
                trial.faces={a,b};
                try{
                    const auto route=workspace::weld_guide(doc,trial);
                    if((inputs[0]&&!workspace::weld_edge_matches(*inputs[0],route,trial,0))||
                       (inputs[1]&&!workspace::weld_edge_matches(*inputs[1],route,trial,1)))continue;
                    if(chosen){status->setText(tr("Select the two faces to specify the weld side."));return;}
                    chosen=trial;
                }catch(const workspace::WeldCalculationError&){}
            }
            if(!chosen){status->setText(tr("The faces do not define a single straight weld path."));return;}
            trial=*chosen;inputs={};
        }
        def.faces=std::move(trial.faces);edge_inputs=std::move(inputs);
        if((def.is_flare()||def.kind==Kind::SingleBevel)&&active==0)for(auto& pair:def.continuation)pair[0]=def.faces[0];
        inspected[active]=true;
        active=pending.definition.faces[1-active].key.empty()?1-active:-1;
        refresh();
    }
    void refresh() {
        bool complete=true;
        for(int i=0;i<2;++i) {
            const auto& target=pending.definition.end_faces[i];
            const QSignalBlocker block(trim[i]);
            trim[i]->setVisible(target&&target->planar());
            trim[i]->setChecked(target&&target->mode==LimitMode::TrimToPlane);
        }
        for(int i=0;i<total_rows();++i) {
            const auto& ref=ref_at(i);
            if(i<rows()&&ref.key.empty())complete=false;
            const bool exists=!ref.key.empty();
            auto* cell=static_cast<ui::ReferenceCellItem*>(faces_->item(i,2));
            if(exists){cell->set_reference(QString::fromStdString(ref.occurrence+":"+ref.pattern_path+":"+ref.owner+":"+ref.key));cell->setText(label(ref));}
            else {
                cell->clear_reference();
                cell->setText(!pending.definition.is_flare()?tr("Vyberte plochu…"):
                    i==0&&pending.definition.kind==Kind::FlareBevel?tr("Select end face…"):tr("Select outside radius…"));
            }
            if(i>=rows()) {
                const auto prompt=i==rows()?tr("Start limit"):tr("End limit");
                const auto& limit=pending.definition.end_faces[i-rows()];
                auto text=tr("Select a face, edge or vertex…");
                if(limit) {
                    text=cell->text();
                    if(!limit->planar())text=text.section(" / ",0,0)+" / "+
                        (limit->mode==LimitMode::Edge?tr("Hrana"):tr("Vrchol"));
                }
                cell->setText(prompt+"  ·  "+text);
                cell->setToolTip(cell->text());
            }
            cell->set_active_input(i==active);cell->set_inspected(inspected[i]);
            // An added segment must remain removable even while its
            // radius is pending and its inherited plane row is hidden.
            ui::set_reference_row_populated(arrows_[i],exists||(i>=2&&i<rows()&&(pending.definition.is_flare()||pending.definition.kind==Kind::SingleBevel)));
            const QSignalBlocker block(eyes_[i]);
            eyes_[i]->setEnabled(exists);eyes_[i]->setChecked(inspected[i]);
        }
        add_pair->setEnabled(complete&&rows()<(pending.definition.kind==Kind::SingleBevel?4:2000));
        around->setEnabled(complete&&!limits->isChecked());
        faces_->viewport()->update();notify();
    }
    QLabel* status{};
private:
    void clear_face(int row) {
        pending.definition.faces[row]={};
        edge_inputs[row].reset();
        inspected[row]=false;
        active=row;
        refresh();
    }
    void notify(){if(changed)changed();}
    bool submit() override {
        try {
            const auto& d=pending.definition;
            if(d.faces[0].key.empty()||d.faces[1].key.empty())throw std::invalid_argument(d.is_flare()?
                "Select the specified flat or rounded faces in order.":"Select one planar face on each of two different parts.");
            if(d.is_seam()&&d.seam_sketch.empty())throw std::invalid_argument("Select one continuous unbranched path of lines or circular arcs in the contact plane.");
            if(!d.resistance()&&d.density_kg_m3<=0)throw std::invalid_argument("Choose a weld material with a positive density.");
            for(const auto& pair:d.continuation)
                for(unsigned i=0;i<2;++i)if(pair[i].key.empty()||!pair[i].same_part(d.faces[i]))
                    throw std::invalid_argument("Select consecutive weld faces without gaps or branches.");
            commit();return true;
        }catch(const std::exception& e){status->setText(tr(e.what()));return false;}
    }
    QTableWidget* faces_{};
    std::vector<QWidget*> arrows_{nullptr,nullptr};
    std::vector<QToolButton*> eyes_{nullptr,nullptr};
};
}

void AssemblyWorkspaceWindow::show_assembly_weld_properties(const std::string& id) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    const auto doc_id=workspace_.active_document_id();
    auto* state=workspace_.open_assembly(doc_id);
    if(!state)return;
    const auto& doc=state->session.document();
    const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
    Weld w;
    if(id.empty())w.id=kernel::make_stable_id();
    else {
        const auto old=std::ranges::find(doc.welds,id,&Weld::id);
        if(old==doc.welds.end()||old->suppressed||!doc.history_visible(id))return;
        w=*old;
    }
    auto* dialog=new WeldDialog(w,application_settings_.resolved_paths.value("Materials"),this,id.empty(),&doc);
    if(dialog->representation)connect(dialog->representation,&QComboBox::currentIndexChanged,dialog,[this,dialog](int index){
        if(!index)return;
        // A symbol has its own existing attachment and variant editor. Opening
        // it must leave no partial deposit or intermediate Undo transaction.
        symbols::Placement placement;
        try {
            placement=weld_symbol(application_settings_.resolved_paths.value("Symbols"));
        }catch(const std::exception&){
            dialog->representation->setCurrentIndex(0);
            dialog->status->setText(tr("Symbol nelze načíst. Zkontrolujte jeho definici."));return;
        }
        dialog->reject();
        show_model_symbol_properties({},std::move(placement));
    });
    editing_weld_=id;
    properties_dialog_=dialog;properties_dialog_instance_path_=path.encoded();track_tree_edit(dialog);
    tree_->setProperty("commandSelectionActive",true);
    dialog->label=[this,doc_id,path](const WeldFace& ref) {
        const auto* part=workspace_.open_assembly(doc_id)->session.document().find_occurrence(ref.occurrence);
        const kernel::FaceReference face{ref.owner,ref.key,path.child(ref.occurrence).encoded()+ref.pattern_path};
        const auto* member=part?assembly::weld_pattern_member(*part,ref.pattern_path):nullptr;
        return QString::fromStdString(member?member->name:part?part->name:ref.occurrence)+" / "+
            reference_display_label(face,viewer_->mesh().original_references).value_or(tr("Plocha"));
    };
    dialog->commit=[this,doc_id,path,dialog,id] {
        auto* current=workspace_.open_assembly(doc_id);
        if(!current||workspace_.active_document_id()!=doc_id||workspace_.active_occurrence_path()!=path.encoded())
            throw std::invalid_argument("Select one planar face on each of two different parts.");
        auto candidate=current->session.document();
        auto pending=dialog->pending;
        pending.invalidate();
        if(!pending.definition.is_seam())pending.definition.seam_sketch.clear();
        if(pending.definition.resistance()) {
            auto& d=pending.definition;
            d.centred=d.reverse=d.opposite=false;d.offset=d.crown=0;d.length=40;
            if(d.is_seam()){d.spot_x=d.spot_y=d.spot_angle=0;d.pitch=70;}
        }else pending.definition.spot_x=pending.definition.spot_y=pending.definition.spot_angle=0;
        if(id.empty()) {
            candidate.welds.push_back(pending);
            candidate.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Weld,pending.id);
        } else {
            auto old=std::ranges::find(candidate.welds,id,&Weld::id);
            if(old==candidate.welds.end())throw std::invalid_argument("Invalid weld definition.");
            if(old->calculated()) {
                if(old->definition==pending.definition)return;
                auto material_edit=old->definition;
                material_edit.material=pending.definition.material;
                material_edit.density_kg_m3=pending.definition.density_kg_m3;
                if(material_edit==pending.definition) {
                    // The deposit geometry and its support references are unchanged.
                    old->definition=std::move(material_edit);
                    current->session.commit(std::move(candidate));
                    return;
                }
            }
            *old=pending;
        }
        candidate.synchronize_history();
        workspace::ModelingConfirmationAttempt attempt(dialog->confirmation,workspace_,doc_id);
        attempt.calculate(candidate,[&](auto& input,bool){
            auto& target=*std::ranges::find(input.welds,pending.id,&Weld::id);
            workspace::calculate_weld(input,target);
        });
        current->session.commit(std::move(candidate));
    };
    const auto reference=[this,path,doc_id,dialog](const viewer::ViewerCandidate& c)->std::optional<WeldFace>{
        const bool edge=c.kind==viewer::CandidateKind::Edge&&dialog->accepts_edges();
        const bool limit=dialog->entering_limit()&&(c.kind==viewer::CandidateKind::Vertex||c.kind==viewer::CandidateKind::Edge);
        if(dialog->active<0||(!edge&&!limit&&c.kind!=viewer::CandidateKind::Face)||c.geometry!=viewer::CandidateGeometry::Display||
           c.owner_id.empty()||c.semantic_key.empty()||c.instance_path.empty())return {};
        auto full=assembly::InstancePath::decode(c.instance_path);
        auto& ids=full.occurrence_ids;
        const auto n=path.occurrence_ids.size();
        if(ids.size()<=n||!std::equal(path.occurrence_ids.begin(),path.occurrence_ids.end(),ids.begin()))return {};
        const auto* part=workspace_.open_assembly(doc_id)->session.document().find_occurrence(ids[n]);
        if(!part||assembly::is_skeleton(*part))return {};
        ids.erase(ids.begin(),ids.begin()+n+1);
        WeldFace f{part->occurrence_id,part->source_document_id,c.owner_id,c.semantic_key,full.encoded()};
        if(!ids.empty()) {
            const auto* member=assembly::weld_pattern_member(*part,f.pattern_path);
            if(!member)return {};
            f.document=member->source_document_id;
        } else if(part->source_kind!=assembly::ComponentSourceKind::Part)return {};
        if(dialog->entering_limit())return f;
        if(f.same_part(dialog->ref_at(dialog->active^1))||
           (dialog->rows()>2&&!f.same_part(dialog->ref_at(dialog->active<2?dialog->active+2:dialog->active%2))))return {};
        return f;
    };
    dialog->perimeter=[this,dialog,doc_id] {
        try {
            auto& d=dialog->pending.definition;
            const auto run=workspace::weld_perimeter(workspace_.open_assembly(doc_id)->session.document(),d);
            d.continuation=run.continuation;dialog->active=-1;
            dialog->rebuild_pairs();dialog->refresh();
        }catch(const std::exception& e){dialog->status->setText(tr(e.what()));}
    };
    dialog->changed=[this,dialog,reference,path,doc_id,guide=w.route,previous=w.definition,
                     resolve=!w.calculated(),reason=QString{}]() mutable {
        using Pick=viewer::CandidateKind;
        if(dialog->entering_limit())viewer_->set_selection_contract({Pick::Vertex,Pick::Edge,Pick::Face});
        else if(dialog->accepts_edges())viewer_->set_selection_contract({Pick::Edge,Pick::Face});
        else {
            viewer_->set_selection_contract({Pick::Face});
            // Only displayed faces are eligible. Use the indexed ray query
            // and keep the full depth cycle for covered references.
            if(viewer_->display_mode()!=viewer::DisplayMode::Wire)
                viewer_->set_visible_reference_selection(true);
        }
        viewer_->set_candidate_filter([reference](const auto& c){return reference(c).has_value();},false);
        const auto& d=dialog->pending.definition;
        std::vector<viewer::ViewerCandidate> selected;
        std::vector<kernel::ViewerEdge> inspected_edges;
        std::vector<kernel::Vec3> inspected_points;
        const auto& faces=viewer_->mesh().triangle_references;
        for(int i=0;i<dialog->total_rows();++i)if(dialog->inspected[i]) {
            const auto& f=dialog->ref_at(i);
            const auto instance=path.child(f.occurrence).encoded()+f.pattern_path;
            const auto matches=[&](const auto& ref){
                return ref.instance_path==instance&&ref.owner_id==f.owner&&ref.semantic_key==f.key;
            };
            if(i>=dialog->rows()) {
                const auto& ref=d.end_faces[i-dialog->rows()];
                if(!ref)continue;
                if(ref->mode==LimitMode::Vertex) {
                    for(const auto& v:viewer_->mesh().points)if(matches(v.reference))inspected_points.push_back(v.position);
                    continue;
                }
                if(ref->mode==LimitMode::Edge) {
                    for(const auto& e:viewer_->mesh().edges)if(matches(e.reference))inspected_edges.push_back(e);
                    continue;
                }
            }
            auto& index=dialog->triangle_hint[i];
            if(index>=faces.size()||!matches(faces[index])) {
                const auto hit=std::ranges::find_if(faces,matches);
                if(hit==faces.end())continue;
                index=std::distance(faces.begin(),hit);
            }
            viewer::ViewerCandidate c;
            c.kind=viewer::CandidateKind::Face;c.owner_id=f.owner;c.semantic_key=f.key;c.instance_path=instance;
            c.geometry_index=index;selected.push_back(std::move(c));
        }
        viewer_->set_inspected_faces(std::move(selected));
        if(resolve||(d.is_seam()&&(d.seam_sketch!=previous.seam_sketch||d.size!=previous.size))||previous.end_faces!=d.end_faces||previous.faces!=d.faces||previous.kind!=d.kind||previous.continuation!=d.continuation||
           previous.to_rim!=d.to_rim||previous.blend!=d.blend||(d.is_flare()&&previous.opposite!=d.opposite)) {
            resolve=false;previous=d;guide.reset();reason.clear();
            if(!d.faces[0].key.empty()&&!d.faces[1].key.empty()) {
                try{guide=workspace::weld_guide(workspace_.open_assembly(doc_id)->session.document(),d);}
                catch(const std::exception& e){reason=tr(e.what());}
            }
        }
        auto message=reason;
        if(guide&&(d.is_flare()||d.is_groove()||guide->radii[1]>0||(d.kind==Kind::Butt&&d.to_rim))) {
            const auto report=[&](const assembly::WeldRoute& segment) {
                QString info=tr("Root gap: %1 mm").arg(QLocale().toString(segment.gap,'f',3));
                if((d.is_flare()||d.is_groove())&&d.to_rim)info+="  "+tr("Depth: %1 mm").arg(QLocale().toString(segment.limit,'f',3));
                return info;
            };
            message=report(*guide);
            if(d.kind==Kind::SingleBevel&&workspace::weld_both_sides(*guide))message=tr("Both sides")+"  "+message;
            for(const auto& leg:guide->following)message+="  ·  "+report(leg);
        }
        if(guide&&guide->closed)message=tr("Closed weld path");
        if(guide&&d.kind==Kind::Fillet&&!guide->following.empty()&&!guide->closed)message=workspace::weld_both_sides(*guide)?tr("Both sides")+(message.isEmpty()?QString{}:"  "+message):tr("Open weld path");
        if(guide&&d.limited())message+="  "+tr("Run: %1 of %2 mm").arg(
            QLocale().toString(workspace::weld_path_length(*guide),'f',3),QLocale().toString(guide->span,'f',3));
        if(!d.is_spot()&&!d.full){
            const double span=guide?workspace::weld_path_length(*guide):0.;
            const auto mm=[](double n){return QLocale().toString(n,'f',3);};
            auto* field=dialog->findChild<QDoubleSpinBox*>("weldOffset");
            const QSignalBlocker block(field);
            field->setEnabled(!d.centred);
            field->setValue(d.centred&&guide?std::max(0.,d.start_offset(span)):d.offset);
            QStringList lengths;
            if(d.count>1)lengths<<tr("Gap between segments: %1 mm").arg(mm(d.pitch-d.length));
            if(guide)lengths<<tr("Run: %1 of %2 mm").arg(mm(d.run_length()),mm(span));
            dialog->spacing->setText(lengths.join("   ·   "));
            if(d.count>1&&d.pitch<=d.length+1e-7)
                message=tr("Enter a positive length. For separate welds the pitch must exceed the length.");
            else if(guide&&(d.start_offset(span)<-1e-7||d.start_offset(span)+d.run_length()>span+1e-7||(guide->closed&&d.count>1&&span-d.run_length()<=1e-7)))
                message=tr("The weld run and offset exceed the available length.");
        }
        dialog->status->setText(message);
        auto preview=dialog->pending;preview.route=guide;
        auto edges=workspace::weld_preview(preview);
        if(d.is_seam()&&dialog->inspect_path) {
            const auto& sketches=workspace_.open_assembly(doc_id)->session.document().sketches;
            const auto item=std::ranges::find(sketches,d.seam_sketch,&sketcher::Sketch::id);
            if(item!=sketches.end())for(auto& edge:item->viewer_mesh().edges)edges.push_back(std::move(edge));
        }
        if(!path.occurrence_ids.empty())for(auto& edge:edges)for(auto& p:edge.points)
            p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,p);
        for(auto& edge:inspected_edges)edges.push_back(std::move(edge));
        viewer_->set_transient_points(std::move(inspected_points));
        viewer_->set_transient_edges(std::move(edges));
        std::vector<viewer::InteractiveLabel> labels;
        if(guide&&d.kind==Kind::Fillet&&!workspace::weld_both_sides(*guide)) {
            for(unsigned i=0;i<guide->following.size()+unsigned(guide->closed);++i) {
                const auto& before=i?guide->following[i-1]:*guide;
                const auto& after=i<guide->following.size()?guide->following[i]:*guide;
                if(before.angle>0||after.angle>0||before.tangent==after.tangent)continue;
                auto p=workspace::weld_end(before);
                if(!path.occurrence_ids.empty())p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,p);
                labels.push_back({p,std::to_string(i+1),std::to_string(i),true});
            }
        }
        viewer_->set_interactive_labels(std::move(labels),[dialog](const std::string& key,const QPoint& pos) {
            const auto i=static_cast<unsigned>(std::stoul(key));
            auto& modes=dialog->pending.definition.pointed;
            const bool sharp=std::ranges::find(modes,i)!=modes.end();
            QMenu menu(dialog);menu.setObjectName("weldCornerMenu");
            auto* arc=menu.addAction(tr("Zaoblení"));auto* point=menu.addAction(tr("Špička"));
            arc->setCheckable(true);point->setCheckable(true);arc->setChecked(!sharp);point->setChecked(sharp);
            const auto* choice=menu.exec(pos);
            if(choice&&sharp!=(choice==point)) {
                if(sharp)std::erase(modes,i);else modes.push_back(i);
                dialog->refresh();
            }
            return true;
        });
    };
    feature_reference_pick_=[this,reference,dialog,doc_id](const viewer::ViewerCandidate& c) {
        const auto face=reference(c);
        if(!face)return;
        const auto& input=workspace_.open_assembly(doc_id)->session.document();
        if(dialog->entering_limit()) {
            dialog->triangle_hint[dialog->active]=c.geometry_index;
            dialog->select(input,*face,{},c.kind==viewer::CandidateKind::Edge?LimitMode::Edge:
                c.kind==viewer::CandidateKind::Vertex?LimitMode::Vertex:LimitMode::TrimToPlane);
        } else if(c.kind==viewer::CandidateKind::Edge) {
            const auto edge=viewer_->candidate_edge(c);
            if(!edge)return;
            try{
                auto sides=workspace::weld_edge_input(input,*face,*edge);
                auto first=sides.faces.front();
                dialog->select(input,std::move(first),std::move(sides));
            }catch(const std::exception&){
                dialog->status->setText(tr("Select a straight edge adjoining a planar face."));
            }
        } else {
            dialog->triangle_hint[dialog->active]=c.geometry_index;
            dialog->select(input,*face,{});
        }
        viewer_->clear_selection();
    };
    feature_reference_end_=[dialog]{dialog->active=-1;std::ranges::fill(dialog->inspected,0);dialog->refresh();};
    connect(dialog,&QDialog::finished,this,[this,dialog,doc_id](int result) {
        dialog->changed={};feature_reference_pick_={};feature_reference_end_={};
        editing_weld_.clear();properties_dialog_=nullptr;properties_dialog_instance_path_.clear();
        viewer_->set_interactive_labels({});viewer_->set_transient_edges({});viewer_->set_transient_points({});viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
        viewer_->set_inspected_faces({});viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        if(result==QDialog::Accepted&&dialog->add_symbol->isChecked()&&workspace_.active_document_id()==doc_id){
            const auto& welds=workspace_.open_assembly(doc_id)->session.document().welds;
            const auto saved=std::ranges::find(welds,dialog->pending.id,&Weld::id);
            if(saved!=welds.end()&&saved->calculated())try{
                show_model_symbol_properties({},weld_symbol(application_settings_.resolved_paths.value("Symbols"),&*saved));
            }catch(const std::exception&){
                report_operation_error(tr("Weld…"),tr("Symbol nelze načíst. Zkontrolujte jeho definici."));
            }
        }
    });
    preserve_view_on_refresh_=true;
    if(!id.empty())refresh_scene();
    dialog->refresh();dialog->show();
}

int verify_assembly_weld(QApplication& app,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) try {
    const auto check=[](bool ok,const std::string& msg){if(!ok)throw std::runtime_error(msg);};
    const auto flush=[&]{app.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);app.processEvents();};
    const auto original_settings=ApplicationSettings::load();
    const auto restore=qScopeGuard([&]{apply_application_translations(app,original_settings);});
    QTemporaryDir languages;
    check(languages.isValid(),"No temporary language directory");
    for(const auto* language:{"en","de","fr","ru","it","pl","cs"}) {
        QSettings cfg(languages.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",language);
        cfg.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));cfg.sync();
        const auto settings=ApplicationSettings::load(languages.path());
        apply_application_translations(app,settings);
        WeldDialog probe({},window.application_settings_.resolved_paths.value("Materials"),&window);
        auto* kinds=probe.findChild<QComboBox*>("weldKind");
        check(kinds&&kinds->itemText(0)==settings.qt_translations.value("Fillet weld")&&
            kinds->itemText(2)==settings.qt_translations.value("Resistance spot weld")&&
            kinds->itemText(7)==settings.qt_translations.value("Resistance seam weld")&&
            kinds->itemText(1)==settings.qt_translations.value("Square butt weld"),"Missing localized weld types");
        check(probe.allow_edges->text()==settings.qt_translations.value("Allow straight edge selection"),
              "Missing localized weld selection mode");
        auto* shape=probe.findChild<QComboBox*>("weldContour");
        check(kinds->itemText(3)==settings.qt_translations.value("Flare bevel weld")&&
            kinds->itemText(4)==settings.qt_translations.value("Flare V weld")&&
            kinds->itemText(5)==settings.qt_translations.value("Tupý V svar")&&
            kinds->itemText(6)==settings.qt_translations.value("Tupý půl-V svar")&&shape&&
            shape->itemText(2)==settings.qt_translations.value("Concave weld face"),"Untranslated weld contour");
        probe.allow_edges->click();
        check(probe.findChild<QTableWidget*>("weldFaces")->horizontalHeaderItem(2)->text()==
              settings.qt_translations.value("Face or edge"),"Missing localized weld reference header");
    }
    // Optional real-model benchmark. Selection must only use immediate
    // occurrences in the active Assembly, even in a deeply nested scene.
    const auto fixture=qEnvironmentVariable("ZIMA_VERIFY_WELD_ASSEMBLY");
    if(!fixture.isEmpty()) {
        window.resize(1800,1100);window.show();
        check(window.open_document_path(fixture),"Cannot open weld benchmark");flush();
        const auto active=qEnvironmentVariable("ZIMA_VERIFY_COMMAND_INSTANCE_PATH").toStdString();
        if(!active.empty())check(window.activate_occurrence_for_test(active),"Cannot activate weld owner");
        auto* view=window.viewer_;view->fit_all();flush();
        const auto* owner=window.workspace_.open_assembly(window.workspace_.active_document_id());
        check(owner&&window.weld_action_->isEnabled(),"Missing weld action");
        const auto revision=owner->session.revision();
        window.weld_action_->trigger();flush();
        auto* dialog=dynamic_cast<WeldDialog*>(window.properties_dialog_);
        check(dialog&&!dialog->accepts_edges(),"Wrong reference mode");
        QElapsedTimer clock;
        for(int row=0;row<2;++row) {
            std::optional<QPointF> hit;
            clock.start();int samples=0;
            for(int y=1;y<28&&!hit;++y)for(int x=1;x<40&&!hit;++x) {
                const QPointF p(view->width()*x/40.,view->height()*y/28.);
                const auto candidates=view->selection_candidates_at(p);++samples;
                for(const auto& item:candidates) {
                    const auto path=assembly::InstancePath::decode(item.instance_path);
                    const auto parent=assembly::InstancePath::decode(active);
                    const auto n=parent.occurrence_ids.size();
                    const auto& ids=path.occurrence_ids;
                    check(item.kind==viewer::CandidateKind::Face&&ids.size()>n&&
                          std::equal(parent.occurrence_ids.begin(),parent.occurrence_ids.end(),ids.begin()),"Ineligible weld reference");
                    const auto* part=owner->session.document().find_occurrence(ids[n]);
                    auto suffix=path;
                    suffix.occurrence_ids.erase(suffix.occurrence_ids.begin(),suffix.occurrence_ids.begin()+n+1);
                    check(part&&assembly::weld_source(owner->session.document(),*part,suffix.encoded()),"Unknown weld member");
                    hit=p;break;
                }
            }
            check(bool(hit),"No weld face in fixture");
            std::cout<<"Weld probes="<<samples<<" mean ms="<<clock.nsecsElapsed()/1.e6/samples;
            const auto send=[&](QEvent::Type type,Qt::MouseButton button) {
                QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,
                    type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            clock.restart();send(QEvent::MouseMove,Qt::NoButton);
            std::cout<<" hover ms="<<clock.nsecsElapsed()/1.e6;
            clock.restart();send(QEvent::MouseButtonPress,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton);
            std::cout<<" select ms="<<clock.nsecsElapsed()/1.e6<<std::endl;
            check(!dialog->pending.definition.faces[row].key.empty(),"Missing pending face");
        }
        dialog->reject();flush();
        check(owner->session.revision()==revision,"Weld benchmark changed its source");
        return 0;
    }
    auto model=assembly::AssemblyDocument::create_default();
    kernel::OcctKernel kernel;
    const auto add=[&](std::string name,kernel::Vec3 size,double z) {
        auto part=document::PartDocument::create_default();
        part.physical_parameters["MASS_DENSITY"]="7850";part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
        part.physical_parameters["YOUNG_MODULUS"]="210000";part.physical_parameter_units["YOUNG_MODULUS"]="MPa";
        part.physical_parameters["POISSON_RATIO"]="0.3";
        part.history={test::rectangular_feature(part,size)};
        document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("B-01"));graph.insert({document::PartHistoryKind::Feature,part.history.back().id});
        graph.activate({});part.set_body_history(graph);
        auto geometry=kernel.evaluate_history(part.kernel_operations());
        const auto file=directory/(name+".prtz");part.save(file,geometry);
        auto item=assembly::AssemblyDocument::create_part_occurrence(name,part.document_id,file,document::component_source(part,geometry));
        item.placement.z=z;item.grounded=true;model.components.push_back(item);
    };
    add("WELD-PLATE",{300,80,10},-5);add("WELD-RIB",{300,10,40},20);
    const auto file=directory/"WELD-TEST.asmz";
    model.save(file);
    window.resize(1500,1000);window.show();
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(file))),"Cannot open weld assembly");flush();
    auto& session=window.workspace_.open_assembly(model.document_id)->session;
    const auto before=window.viewer_->mesh().triangles.size();
    check(window.weld_action_&&window.weld_action_->isEnabled(),"No weld action");
    window.weld_action_->trigger();flush();
    auto current=[&]{return dynamic_cast<WeldDialog*>(window.properties_dialog_);};
    auto* dialog=current();check(dialog&&dialog->representation,"No properties");
    const auto initial_revision=session.revision();
    dialog->representation->setCurrentIndex(1);flush();
    check(window.properties_dialog_&&window.properties_dialog_->objectName()=="symbolAttachmentDialog",
          "Weld symbol did not open the ISO variant editor");
    window.properties_dialog_->reject();flush();
    check(session.revision()==initial_revision&&!session.can_undo()&&session.document().symbol_annotations.empty(),
          "Cancelled symbol left an authored change");
    check(session.document().welds.empty(),"Symbol created a deposit");
    window.weld_action_->trigger();flush();
    dialog=current();check(dialog,"Cannot reopen after symbol");
    const auto select=[&](int row,bool spot=false,bool edge=false,int target=-1,double coordinate=5.){
        const auto& part=model.components.at(target<0?row:target);
        auto path=assembly::InstancePath{{part.occurrence_id}}.encoded();
        if(part.derived_copy)path+=assembly::InstancePath{{part.nested_snapshot.at(0).occurrence_id}}.encoded();
        auto* view=window.viewer_;view->fit_all();flush();
        const auto& mesh=view->mesh();
        std::set<std::pair<std::string,std::string>> supports;
        for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
            const auto& ref=mesh.triangle_references[i];
            if(ref.instance_path!=path)continue;
            bool planar=true;
            for(unsigned j=0;j<3;++j) {
                const auto& p=mesh.vertices[mesh.triangles[3*i+j]];
                if(row>=2?std::abs(p.x-coordinate)>1e-6:(row==0||spot)?std::abs(p.z)>1e-6:std::abs(p.y-coordinate)>1e-6)planar=false;
                if(row==1&&!spot&&p.y*mesh.vertices[mesh.triangles[3*i]].y<0)planar=false;
            }
            if(planar)supports.emplace(ref.owner_id,ref.semantic_key);
        }
        check(!supports.empty(),"No test face on occurrence "+path+" of "+std::to_string(mesh.triangle_references.size())+" triangles");
        const auto wanted=[&](const auto& c){
            if(edge){
                if(c.kind!=viewer::CandidateKind::Edge||c.instance_path!=path)return false;
                const auto e=view->candidate_edge(c);
                return e&&e->points.size()>=2&&std::ranges::all_of(e->points,[](const auto& p){
                    return std::abs(p.y-5)<1e-6&&std::abs(p.z)<1e-6;
                });
            }
            return c.kind==viewer::CandidateKind::Face&&c.instance_path==path&&supports.contains({c.owner_id,c.semantic_key});
        };
        std::optional<QPointF> hit;
        for(int y=4;y<view->height()&&!hit;y+=10)for(int x=4;x<view->width()&&!hit;x+=10)
            for(const auto& c:view->selection_candidates_at(QPointF(x,y)))if(wanted(c)){hit=QPointF(x,y);break;}
        check(hit.has_value(),"No face pick candidate for row "+std::to_string(row));
        auto send=[&](QEvent::Type type,Qt::MouseButton button) {
            QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,
                              type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        send(QEvent::MouseMove,Qt::NoButton);
        for(auto n=view->selection_candidates_at(*hit).size();n>0;--n) {
            if(view->offered_candidate()&&wanted(*view->offered_candidate()))break;
            send(QEvent::MouseButtonPress,Qt::RightButton);send(QEvent::MouseButtonRelease,Qt::RightButton);
        }
        send(QEvent::MouseButtonPress,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton);
        check(!dialog->ref_at(row).key.empty(),"Face not selected");
    };
    auto* kind=dialog->findChild<QComboBox*>("weldKind");
    check(!dialog->accepts_edges()&&dialog->allow_edges->isVisible(),"Fillet weld must start in face mode");
    kind->setCurrentIndex(1);flush();
    check(!dialog->accepts_edges()&&!dialog->allow_edges->isVisible(),"Butt weld permits edge input");
    for(int index:{3,4}) {
        kind->setCurrentIndex(index);flush();
        check(dialog->pending.definition.is_flare()&&!dialog->allow_edges->isVisible(),"Flare weld accepts edges");
    }
    for(int index:{5,6}) {
        kind->setCurrentIndex(index);flush();
        check(dialog->pending.definition.is_groove()&&!dialog->allow_edges->isVisible()&&
              dialog->rim->isVisible()&&dialog->rim->isChecked(),"Bevel input mode lost");
        const auto symbol=weld_symbol(window.application_settings_.resolved_paths.value("Symbols"),&dialog->pending);
        check(symbol.symbol.variant.starts_with(index==5?"V-BUTT/":"BEVEL-BUTT/"),"Wrong bevel symbol");
    }
    kind->setCurrentIndex(0);flush();
    select(0);select(1);
    const auto picked=dialog->pending.definition.faces;
    auto* contour=dialog->findChild<QComboBox*>("weldContour");
    auto* height=dialog->findChild<QDoubleSpinBox*>("weldCrown");
    for(int index:{2,1,0}) {
        contour->setCurrentIndex(index);flush();
        const auto& pending=dialog->pending.definition;
        check((index!=0)==height->isVisible()&&pending.crown==(index==0?0.:index==1?.5:-.5)&&
              pending.faces==picked&&session.revision()==initial_revision,"Contour selection damaged pending weld");
    }
    auto* faces=dialog->findChild<QTableWidget*>("weldFaces");
    check(faces&&dialog->active==-1,"Unexpected face entry state");
    auto* eye=faces->cellWidget(0,3)->findChild<QToolButton*>();
    check(eye&&eye->isEnabled()&&eye->isChecked(),"Face inspection not enabled");
    eye->click();flush();
    check(!dialog->inspected[0]&&dialog->inspected[1]&&dialog->active==-1&&
        dialog->pending.definition.faces==picked,"Inspection changed the selection");
    faces->cellClicked(0,2);flush();
    check(dialog->active==0,"Reference field did not arm replacement");
    select(0);
    check(dialog->active==-1&&dialog->pending.definition.faces==picked,"Replacement changed the other support");
    const auto clear_reference=[&](int row) {
        const auto other=dialog->pending.definition.faces[1-row];
        auto* remove=faces->cellWidget(row,1)->findChild<QPushButton*>();
        check(remove&&remove->isVisible(),"Missing weld reference clear button");
        remove->click();flush();
        check(!remove->isVisible()&&dialog->active==row&&!dialog->inspected[row]&&
              !dialog->edge_inputs[row]&&dialog->pending.definition.faces[row].key.empty()&&
              dialog->pending.definition.faces[1-row]==other&&faces->rowCount()==2,
              "Clearing a weld reference did not rearm just its own row");
    };
    clear_reference(0);
    check(!eye->isEnabled()&&!eye->isChecked()&&dialog->inspected[1],"Clearing did not reset inspection independently");
    select(0);
    dialog->allow_edges->click();flush();
    check(dialog->accepts_edges(),"Cannot enable fillet edge input");
    clear_reference(1);
    select(1,false,true);
    check(dialog->active==-1&&dialog->pending.definition.faces==picked,"Edge did not resolve to the original support pair");
    auto ok=[&]{
        auto* d=current();check(d,"Dialog closed unexpectedly");
        d->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    };
    dialog->findChild<QCheckBox*>("weldFull")->setChecked(false);
    dialog->findChild<QSpinBox*>("weldCount")->setValue(4);
    dialog->findChild<QDoubleSpinBox*>("weldOffset")->setValue(25);
    auto* material=dialog->findChild<QComboBox*>("weldMaterial");
    check(material->findText("S235JR")>=0,"Missing steel material");material->setCurrentText("S235JR");
    const auto output=qEnvironmentVariable("ZIMA_WELD_TEST_OUTPUT");
    flush();
    if(!output.isEmpty())dialog->grab().save(output+"/weld-dialog.png");
    ok();
    if(current())throw std::runtime_error("Creation failed "+current()->status->text().toStdString());
    check(session.document().welds.size()==1&&session.document().welds[0].solid.has_value(),"No calculated deposit");
    const auto id=session.document().welds.front().id;
    const auto& weld=session.document().welds.front();
    check(std::abs(weld.solid->get().volume-2560.)<1e-6&&std::abs(weld.mass_kg()-.020096)<1e-7,"Wrong volume or mass");
    const auto count=window.viewer_->mesh().triangles.size();
    check(count>before,"Weld hidden from display "+std::to_string(count)+" vs "+std::to_string(before));
    if(!output.isEmpty())window.grab().save(output+"/weld-result.png");
    const auto pick_deposit=[&](const Weld& target) {
        auto* view=window.viewer_;view->fit_all();flush();
        const auto revision=window.workspace_.open_assembly(model.document_id)->session.revision();
        const auto wanted=[&](const auto& c){return c.kind==viewer::CandidateKind::Container&&c.owner_id==target.id;};
        std::optional<QPointF> hit;
        for(int y=3;y<view->height()&&!hit;y+=6)for(int x=3;x<view->width()&&!hit;x+=6)
            if(std::ranges::any_of(view->selection_candidates_at({double(x),double(y)}),wanted))
                hit=QPointF(x,y);
        check(hit.has_value(),"No ordinary Weld candidate");
        const auto send=[&](QEvent::Type type,Qt::MouseButton button){
            QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,
                              type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        send(QEvent::MouseMove,Qt::NoButton);
        for(auto n=view->selection_candidates_at(*hit).size();n>0;--n){
            if(view->offered_candidate()&&wanted(*view->offered_candidate()))break;
            send(QEvent::MouseButtonPress,Qt::RightButton);send(QEvent::MouseButtonRelease,Qt::RightButton);
        }
        send(QEvent::MouseButtonPress,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton);
        auto* item=window.tree_->currentItem();
        check(item&&item->data(0,Qt::UserRole+3)=="assembly-weld"&&item->data(0,Qt::UserRole).toString().toStdString()==target.id,
              "Weld selection did not synchronize the Tree");
        view->clear_selection();
        window.tree_->scrollToItem(item);flush();
        const auto point=window.tree_->visualItemRect(item).center();
        auto* scene=window.tree_->viewport();
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
            QMouseEvent click(type,point,scene->mapToGlobal(point),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(scene,&click);flush();
        }
        check(view->confirmed_candidate()&&wanted(*view->confirmed_candidate())&&!window.properties_dialog_&&
              revision==window.workspace_.open_assembly(model.document_id)->session.revision(),"Tree did not select the Weld without editing");
    };
    pick_deposit(weld);
    const auto iso=weld_symbol(window.application_settings_.resolved_paths.value("Symbols"),&weld);
    check(iso.symbol.variant=="FILLET/flat/arrow_side"&&iso.symbol.text_values.at("Arrow size")=="a4"&&
          iso.symbol.text_values.at("Arrow length")=="4 x 40 (30)","Weld symbol parameters lost");
    const auto saved=directory/"WELD-SAVED.asmz";
    session.document().save(saved);
    if(!output.isEmpty()) {
        const auto example=std::filesystem::u8path(output.toStdString())/"WELD-EXAMPLE";
        check(std::filesystem::create_directories(example),"Use an unused output folder for the weld example");
        for(const auto& part:model.components)
            std::filesystem::copy_file(part.source_path,example/part.source_path.filename(),std::filesystem::copy_options::skip_existing);
        auto copy=session.document();
        for(auto& part:copy.components)part.source_path=example/part.source_path.filename();
        copy.save(example/"WELD-EXAMPLE.asmz");
        const auto opened=assembly::AssemblyDocument::load(example/"WELD-EXAMPLE.asmz");
        check(opened.welds.front().solid.has_value(),"Portable weld example has unresolved references");
    }
    const auto loaded=assembly::AssemblyDocument::load(saved);
    check(std::abs(loaded.welds.at(0).mass_kg()-.020096)<1e-7,"Native readback lost weld mass");
    auto regenerated=window.workspace_;
    workspace::regenerate_assembly(regenerated,kernel,model.document_id);
    const auto& rebuilt=regenerated.open_assembly(model.document_id)->session.document();
    check(std::abs(rebuilt.welds.at(0).mass_kg()-.020096)<1e-7,"Explicit regeneration lost the weld");
    const auto original_solid=*session.document().welds.front().solid;
    window.show_assembly_weld_properties(id);flush();
    check(current(),"Cannot edit weld material");
    auto* library=current()->findChild<QComboBox*>("weldMaterial");
    library->setCurrentText("EN_AW-6082_T6");
    const double density=current()->pending.definition.density_kg_m3;
    check(density>2500&&density<3000,"Weld material did not load aluminium density");
    ok();
    const auto& changed=session.document().welds.at(0);
    check(!current()&&changed.solid&&changed.solid->shares_with(original_solid)&&
        std::abs(changed.mass_kg()-2560.*density*1e-9)<1e-10,"Material edit lost geometry or mass");
    check(session.undo()&&std::abs(session.document().welds.front().mass_kg()-.020096)<1e-7,
          "Material change was not a single undo step");
    window.refresh_scene();flush();
    const auto generation=session.data_generation();
    window.show_assembly_weld_properties(id);flush();
    check(current()&&window.viewer_->mesh().triangles.size()==before,"Edit did not roll back");
    ok();
    check(!current()&&session.data_generation()==generation,"Unchanged OK modified the assembly");
    window.show_assembly_weld_properties(id);flush();
    dialog=current();
    dialog->findChild<QSpinBox*>("weldCount")->setValue(2);
    dialog->findChild<QDoubleSpinBox*>("weldLength")->setValue(10.);
    dialog->findChild<QDoubleSpinBox*>("weldPitch")->setValue(10.);
    check(!dialog->status->text().isEmpty(),"Zero gap not reported");
    ok();check(current()&&session.data_generation()==generation,"Nonpositive gap accepted");
    dialog->findChild<QDoubleSpinBox*>("weldPitch")->setValue(20.);
    dialog->findChild<QPushButton*>("weldOtherEndpoint")->click();
    check(dialog->pending.definition.reverse&&!dialog->pending.definition.centred,"Wrong endpoint");
    dialog->findChild<QPushButton*>("weldMidpoint")->click();
    check(dialog->spacing->isVisible()&&dialog->status->text().isEmpty()&&
          !dialog->findChild<QDoubleSpinBox*>("weldOffset")->isEnabled(),"Centred controls lost");
    dialog->findChild<QCheckBox*>("weldAddSymbol")->click();
    ok();check(window.properties_dialog_&&window.properties_dialog_->objectName()=="symbolAttachmentDialog",
          "A confirmed 3D weld did not offer symbol placement");
    window.properties_dialog_->reject();flush();
    check(session.document().welds.front().definition.centred&&session.document().symbol_annotations.empty()&&
          std::abs(session.document().welds.front().definition.offset-135.)<1e-7&&session.undo()&&
          session.document().welds.front().definition==loaded.welds.front().definition,"Symbol Cancel or Undo lost the row");
    window.refresh_scene();flush();
    const auto generation_after_undo=session.data_generation();
    window.show_assembly_weld_properties(id);flush();
    current()->findChild<QDoubleSpinBox*>("weldSize")->setValue(200);
    ok();check(current()&&session.data_generation()==generation_after_undo,"Failed OK committed");
    current()->reject();flush();
    check(session.data_generation()==generation_after_undo&&window.viewer_->mesh().triangles.size()==count,"Cancel lost geometry");
    window.show_assembly_weld_properties(id);flush();
    current()->findChild<QDoubleSpinBox*>("weldSize")->setValue(200);
    ok();check(current(),"Expected first failed OK");
    current()->findChild<QDoubleSpinBox*>("weldSize")->setValue(201);
    ok();check(current(),"Changed inputs should require a new acknowledgement");
    ok();check(!current()&&!session.document().welds.front().solid,"Failed retry did not retain unresolved definition");
    check(session.undo()&&session.document().welds.front().solid&&session.redo()&&!session.document().welds.front().solid,
          "Undo/redo did not restore calculation state");
    check(session.undo()&&session.undo()&&session.document().welds.empty(),"Extra undo transaction");
#ifdef ZIMA_ENABLE_FEM_MESHER
    check(session.redo(),"Cannot restore weld for FEM study");
    window.refresh_scene();flush();
    window.fem_mode_button_->click();flush();
    const auto pick_weld=[&](const std::string& study_id) {
        window.show_assembly_fem_properties(study_id);flush();
        auto* editor=window.properties_dialog_;
        check(editor&&editor->objectName()=="femAssemblyDialog","No Assembly FEM dialog");
        auto* box=editor->findChild<QCheckBox*>("femWeldSelection");
        check(box&&box->isEnabled()&&box->text().contains("S235JR"),"Weld not available to the FEM study");
        const auto* detail=box->parentWidget()->findChild<QLabel*>();
        check(detail&&detail->text().contains(QObject::tr("Plocha %1").arg(6))&&
              detail->text().contains(QObject::tr("Plocha %1").arg(3)),"Weld support face labels lost");
        return box;
    };
    auto* choice=pick_weld({});
    check(!choice->isChecked(),"FEM included weld without consent");
    choice->click();flush();
    check(choice->isChecked(),"Cannot select weld");
    if(!output.isEmpty())window.properties_dialog_->grab().save(output+"/fem-weld-dialog.png");
    window.properties_dialog_->reject();flush();
    check(session.document().fem_studies.empty(),"Cancelled selection changed the Assembly");
    pick_weld({})->click();flush();
    const auto accept_study=[&] {
        auto* editor=window.properties_dialog_;
        editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        if(window.properties_dialog_)throw std::runtime_error(editor->findChild<QLabel*>("femStudyStatus")->text().toStdString());
    };
    accept_study();
    const auto study=session.document().fem_studies.at(0);
    check(study.welds.size()==1&&study.welds.front().weld_id==id&&study.sources.size()==2&&
        study.connections.empty()&&std::abs(study.welds.front().young_MPa-210000.)<1e-6&&
        std::abs(study.welds.front().poisson-.3)<1e-8,"FEM weld input lost support or material");
    choice=pick_weld(study.id);
    check(choice->isChecked(),"Missing retained selection");
    const auto revision=session.revision();accept_study();
    check(session.revision()==revision,"Unchanged FEM weld created a transaction");
    session.document().save(saved);
    check(assembly::AssemblyDocument::load(saved).fem_studies.at(0)==study,"Saved FEM weld changed");
    // Load the rib through the four fillet segments, without a direct bond
    // between the plate and the rib. Keep this calculation on a test copy.
    auto example=session.document();
    auto& analysis=example.fem_studies.front();
    const auto sources=workspace::read_assembly_fem_sources(window.workspace_,model.document_id,study);
    const auto cap=[](const auto& data,unsigned index,double z) {
        const auto& mesh=data.bodies.at(index).placed->mesh;
        for(std::size_t t=0;t<mesh.triangle_references.size();++t) {
            bool match=true;
            for(unsigned i=0;i<3;++i)match&=std::abs(mesh.vertices[mesh.triangles[t*3+i]].z-z)<1e-7;
            if(!match)continue;
            const auto& ref=mesh.triangle_references[t];
            return document::FemRegionReference{ref.owner_id,ref.semantic_key,ref.instance_path};
        }
        throw std::runtime_error("Missing FEM weld example cap");
    };
    document::FemCondition base;base.id=kernel::make_stable_id();base.name="Base";
    base.region=document::FemRegionKind::Surface;base.references={cap(sources,0,-10)};
    document::FemCondition pressure;pressure.id=kernel::make_stable_id();pressure.name="1 MPa";
    pressure.kind=document::FemConditionKind::Pressure;pressure.pressure_MPa=1;
    pressure.region=document::FemRegionKind::Surface;pressure.references={cap(sources,1,40)};
    analysis.conditions={{base,{study.sources.at(0)}},{pressure,{study.sources.at(1)}}};
    analysis.mesh.maximum_size_mm=12.;analysis.mesh.order=document::FemElementOrder::Linear;
    session.commit(example);window.refresh_scene();flush();
    const auto calculation_revision=session.revision();
    window.generate_fem_mesh();flush();
    check(window.active_generated_fem_mesh(),"Weld meshing failed: "+window.state_->text().toStdString());
    window.solve_fem_statics();flush();
    check(window.active_fem_deformation()&&session.revision()==calculation_revision,
          "Weld solve failed: "+window.state_->text().toStdString());
    if(!output.isEmpty()) {
        const auto folder=std::filesystem::u8path(output.toStdString())/"WELD-EXAMPLE";
        for(auto& part:example.components)part.source_path=folder/part.source_path.filename();
        example.save(folder/"WELD-FEM.asmz");
        const auto reopened=assembly::AssemblyDocument::load(folder/"WELD-FEM.asmz");
        check(reopened.fem_studies.at(0)==analysis&&reopened.welds.front().solid,"Portable FEM example lost weld");
    }
    check(session.undo(),"Cannot undo example conditions");window.refresh_scene();flush();
    pick_weld(study.id)->click();flush();accept_study();
    check(session.document().fem_studies.front().welds.empty()&&session.document().fem_studies.front().sources.size()==2&&
        session.undo()&&session.document().fem_studies.front()==study&&session.redo()&&
        session.document().fem_studies.front().welds.empty(),"Clearing or restoring the weld changed FEM sources");

    // Two 2 mm sheets with a 40 x 40 mm lap. Pick the actual hidden
    // interface faces, then solve through four spots only.
    model=assembly::AssemblyDocument::create_default();
    add("SPOT-LOWER",{120,40,2},-1);add("SPOT-UPPER",{120,40,2},1);
    model.components[0].placement.x=-40;model.components[1].placement.x=40;
    auto seam_path=sketcher::Sketch::create_default();seam_path.plane=sketcher::SketchPlane::XY;seam_path.refresh_default_frame();
    static_cast<void>(seam_path.add_segment(-12,0,12,0));model.insert_sketch(seam_path);
    const auto spot_file=directory/"SPOT-TEST.asmz";
    model.save(spot_file);
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(spot_file))),"Cannot open sheet pair");flush();
    auto& lap=window.workspace_.open_assembly(model.document_id)->session;
    window.weld_action_->trigger();flush();
    dialog=current();check(dialog&&dialog->representation,"No seam creation properties");
    dialog->kind->setCurrentIndex(int(Kind::Seam));flush();
    select(0,true);select(1,true);
    auto* create_paths=dialog->findChild<QMenu*>("seamPaths");
    check(create_paths&&create_paths->actions().size()==1,"No unique seam path on creation");
    create_paths->actions().first()->trigger();flush();
    dialog->findChild<QDoubleSpinBox*>("weldSize")->setValue(4.);flush();
    ok();
    check(!current()&&lap.document().welds.size()==1&&lap.document().welds.front().calculated()&&
          lap.document().welds.front().definition.seam_sketch==seam_path.id&&
          lap.document().welds.front().mass_kg()==0,"Direct seam creation failed");
    check(lap.undo()&&lap.document().welds.empty()&&lap.redo()&&lap.document().welds.front().calculated()&&
          lap.undo(),"Seam creation Undo/Redo");
    window.refresh_scene();flush();
    window.weld_action_->trigger();flush();
    dialog=current();check(dialog,"No spot properties");
    dialog->findChild<QComboBox*>("weldKind")->setCurrentIndex(2);flush();
    check(!dialog->accepts_edges()&&!dialog->allow_edges->isVisible(),"Spot weld permits edge input");
    select(0,true);select(1,true);
    dialog->findChild<QSpinBox*>("weldCount")->setValue(4);
    dialog->findChild<QDoubleSpinBox*>("weldPitch")->setValue(10.);
    dialog->findChild<QDoubleSpinBox*>("spotAngle")->setValue(90.);
    dialog->findChild<QDoubleSpinBox*>("weldSize")->setValue(5.);flush();
    check(!dialog->findChild<QComboBox*>("weldMaterial")->isVisible()&&
          dialog->findChild<QDoubleSpinBox*>("spotAngle")->isVisible(),"Wrong spot properties");
    if(!output.isEmpty())dialog->grab().save(output+"/spot-dialog.png");
    ok();
    if(current())throw std::runtime_error("Spot confirmation: "+current()->status->text().toStdString());
    const auto spot=lap.document().welds.at(0);
    check(spot.spots&&spot.spots->size()==4&&!spot.solid&&spot.mass_kg()==0,"Spots added material");
    for(unsigned i=0;i<4;++i) {
        const auto p=spot.spots->at(i).centre;
        check(std::abs(p.x)<1e-7&&std::abs(p.y+15.-10*i)<1e-7&&std::abs(p.z)<1e-7,"Spot centres moved");
    }
    pick_deposit(spot);
    check(weld_symbol(window.application_settings_.resolved_paths.value("Symbols"),&spot).symbol.text_values.at("Spot series")=="4 (10)","Spot series lost");
    const auto stamp=lap.revision();
    window.show_assembly_weld_properties(spot.id);flush();ok();
    check(!current()&&lap.revision()==stamp,"Unchanged spots created a transaction");
    window.show_assembly_weld_properties(spot.id);flush();
    current()->findChild<QDoubleSpinBox*>("spotCentreX")->setValue(30.);
    ok();check(current(),"Invalid spot accepted");
    current()->reject();flush();
    check(lap.revision()==stamp&&lap.undo()&&lap.document().welds.empty()&&lap.redo()&&
        lap.document().welds.front().spots,"Spot Cancel/Undo/Redo failed");
    window.refresh_scene();flush();window.fem_mode_button_->click();flush();
    window.show_assembly_fem_properties({});flush();
    check(window.properties_dialog_,"No FEM spot properties");
    auto* select_spot=window.properties_dialog_->findChild<QCheckBox*>("femWeldSelection");
    check(select_spot&&select_spot->isEnabled()&&!select_spot->isChecked(),"Unavailable FEM spot");
    select_spot->click();flush();
    if(!output.isEmpty())window.properties_dialog_->grab().save(output+"/spot-fem.png");
    accept_study();
    auto pair=lap.document();
    auto& fem=pair.fem_studies.at(0);
    check(fem.sources.size()==2&&fem.welds.size()==1&&fem.welds[0].spot&&fem.connections.empty(),"Spot bond not stored");
    const auto sheets=workspace::read_assembly_fem_sources(window.workspace_,model.document_id,fem);
    base.references={cap(sheets,0,-2)};pressure.references={cap(sheets,1,2)};
    pressure.name="0.01 MPa";pressure.pressure_MPa=.01;
    fem.conditions={{base,{fem.sources[0]}},{pressure,{fem.sources[1]}}};
    fem.mesh.maximum_size_mm=6;fem.mesh.order=document::FemElementOrder::Linear;
    lap.commit(pair);window.refresh_scene();flush();
    window.generate_fem_mesh();flush();
    check(window.active_generated_fem_mesh(),"Spot mesh failed: "+window.state_->text().toStdString());
    window.solve_fem_statics();flush();
    check(window.active_fem_deformation(),"Spot analysis failed: "+window.state_->text().toStdString());
    if(!output.isEmpty()) {
        window.grab().save(output+"/spot-result.png");
        const auto folder=std::filesystem::u8path(output.toStdString())/"SPOT-EXAMPLE";
        std::filesystem::create_directories(folder);
        for(auto& part:pair.components) {
            const auto dest=folder/part.source_path.filename();
            std::filesystem::copy_file(part.source_path,dest);
            part.source_path=dest;
        }
        pair.save(folder/"SPOT-FEM.asmz");
    }
    pair.save(spot_file);
    const auto roundtrip=assembly::AssemblyDocument::load(spot_file);
    check(roundtrip.fem_studies.at(0)==fem&&roundtrip.welds.at(0).spots&&
          roundtrip.welds.at(0).spots->size()==4,"Lost FEM spot references on reopen");
    auto rebuilt_spots=window.workspace_;
    workspace::regenerate_assembly(rebuilt_spots,kernel,model.document_id);
    const auto& restored=rebuilt_spots.open_assembly(model.document_id)->session.document();
    check(restored.welds.at(0).spots&&restored.fem_studies.at(0)==fem,"Regeneration lost spot contacts");
    // Repeat the lap solve with a single native Sketch bond. No filler
    // element, disc approximation or contact of the entire lap is allowed.
    window.show_assembly_weld_properties(spot.id);flush();
    dialog=current();check(dialog,"Cannot replace spot row with seam");
    dialog->kind->setCurrentIndex(int(Kind::Seam));flush();
    auto* paths=dialog->findChild<QMenu*>("seamPaths");
    check(paths&&!paths->actions().isEmpty(),"Seam sketch not offered");
    paths->actions().first()->trigger();flush();
    dialog->findChild<QDoubleSpinBox*>("weldSize")->setValue(4.);
    check(dialog->pending.definition.seam_sketch==seam_path.id&&
          !dialog->findChild<QComboBox*>("weldMaterial")->isVisible(),"Wrong seam editor");
    if(!output.isEmpty())dialog->grab().save(output+"/seam-dialog.png");
    ok();if(current())throw std::runtime_error("Seam confirmation: "+current()->status->text().toStdString());
    const auto seam=lap.document().welds.front();
    check(seam.definition.is_seam()&&seam.calculated()&&seam.interface_only&&!seam.solid&&!seam.spots&&seam.mass_kg()==0,
          "Seam contact missing or added filler");
    const auto mark=weld_symbol(window.application_settings_.resolved_paths.value("Symbols"),&seam);
    check(mark.symbol.variant=="SEAM/interface"&&mark.symbol.text_values.at("Seam length")=="24","Seam symbol or length");
    const auto version=lap.revision();
    window.show_assembly_weld_properties(seam.id);flush();ok();
    check(!current()&&lap.revision()==version,"Unchanged seam created a transaction");
    check(lap.undo()&&lap.document().welds.front().spots&&lap.redo()&&lap.document().welds.front().definition==seam.definition,
          "Seam Undo/Redo");
    window.refresh_scene();flush();
    const auto approved=workspace::read_assembly_fem_sources(window.workspace_,model.document_id,lap.document().fem_studies.at(0));
    check(approved.welds.at(0).patches.size()==1&&approved.welds.at(0).interface_only&&
          std::abs(approved.welds.at(0).patches[0].area-96-4*std::numbers::pi)<1e-6,"Wrong seam area in FEM");
    window.generate_fem_mesh();flush();
    check(window.active_generated_fem_mesh(),"Seam mesh failed: "+window.state_->text().toStdString());
    window.solve_fem_statics();flush();
    check(window.active_fem_deformation(),"Seam analysis failed: "+window.state_->text().toStdString());
    if(!output.isEmpty()) {
        window.grab().save(output+"/seam-result.png");
        const auto folder=std::filesystem::u8path(output.toStdString())/"SEAM-EXAMPLE";
        std::filesystem::create_directories(folder);
        auto example=lap.document();
        for(auto& part:example.components) {
            const auto dest=folder/part.source_path.filename();
            std::filesystem::copy_file(part.source_path,dest);
            part.source_path=dest;
        }
        example.save(folder/"SEAM-FEM.asmz");
        auto loaded=assembly::AssemblyDocument::load(folder/"SEAM-FEM.asmz");
        workspace::regenerate_welds(loaded);
        check(loaded.welds.front().calculated()&&loaded.fem_studies==example.fem_studies,"Portable seam lost FEM study");
    }
    auto saved_seam=lap.document();saved_seam.save(directory/"SEAM-TEST.asmz");
    auto reread=assembly::AssemblyDocument::load(directory/"SEAM-TEST.asmz");
    workspace::regenerate_welds(reread);
    check(reread.welds.front().calculated()&&reread.welds.front().definition==seam.definition,"Lost seam after reopen");
    const auto seam_revision=lap.revision();
    for(const auto* language:{"en","de","fr","ru","es","pt","zh","ja","ar","fa","he","tr","hi","it","pl","cs"}) {
        QSettings cfg(languages.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",language);cfg.sync();
        const auto settings=ApplicationSettings::load(languages.path());
        apply_application_translations(app,settings);
        window.show_assembly_weld_properties(seam.id);flush();
        auto* edit=current();
        check(edit&&edit->kind->currentText()==settings.qt_translations.value("Resistance seam weld"),
              "Seam editor language");
        if(!output.isEmpty())edit->grab().save(output+"/seam-"+language+".png");
        edit->findChild<QDoubleSpinBox*>("weldSize")->setValue(5.);
        edit->reject();flush();
        check(!current()&&lap.revision()==seam_revision&&lap.document().welds.front().definition==seam.definition,
              "Seam Cancel changed width");
    }
#endif
    model=assembly::AssemblyDocument::create_default();
    add("WELD-PLATE2",{300,80,10},-5);add("WELD-RIB2",{300,10,40},20);
    add("WELD-STOP",{200,30,30},80);
    auto pattern=assembly::AssemblyDocument::create_part_occurrence("Pattern",model.components[1].source_document_id,{},{});
    pattern.derived_copy=document::DerivedCopyParameters{{model.components[1].occurrence_id},{{},pattern.occurrence_id+":origin","origin:axis:z"}};
    auto& line=pattern.derived_copy->pattern.emplace().linear[0];line.local_axis=1;line.count=2;line.spacing=20;
    model.components.push_back(pattern);model.synchronize_history();model.calculate_derived_copies(kernel);
    const auto bounded_file=directory/"WELD-LIMITS.asmz";
    model.save(bounded_file);
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(bounded_file))),"Cannot open limit fixture");flush();
    auto& bounded=window.workspace_.open_assembly(model.document_id)->session;
    window.weld_action_->trigger();flush();dialog=current();check(dialog,"No limit dialog");
    select(0);select(1,false,false,3,25.);
    check(!dialog->ref_at(1).pattern_path.empty(),"Pattern path dropped at pick");
    const bool forwards=workspace::weld_guide(bounded.document(),dialog->pending.definition).tangent.x>0;
    dialog->limits->click();flush();
    auto* cells=dialog->findChild<QTableWidget*>("weldFaces");
    check(cells->rowCount()==4&&dialog->active==2,"Limit entry did not start");
    select(2,false,false,2,forwards?-100.:100.);
    cells->cellClicked(3,2);select(3,false,false,2,forwards?100.:-100.);
    dialog->findChild<QComboBox*>("weldMaterial")->setCurrentText("S235JR");
    auto* clear=cells->cellWidget(3,1)->findChild<QPushButton*>();
    clear->click();flush();
    check(!dialog->inspected[3]&&dialog->active==3&&dialog->ref_at(3).key.empty()&&!dialog->ref_at(2).key.empty(),"Clear changed another limit");
    select(3,false,false,2,forwards?100.:-100.);
    ok();
    check(!current()&&bounded.document().welds.size()==1,"Limited pattern weld rejected");
    const auto limited=bounded.document().welds.front();
    check(limited.calculated()&&std::abs(workspace::weld_path_length(*limited.route)-200.)<1e-6,"Incorrect trimmed run");
    const auto rev=bounded.revision();
    window.show_assembly_weld_properties(limited.id);flush();dialog=current();
    check(dialog&&dialog->limits->isChecked()&&dialog->total_rows()==4,"Cannot inspect limits");
    check(dialog->trim[0]->isVisible()&&dialog->trim[1]->isVisible(),"Missing plane clipping controls");
    dialog->trim[1]->click();flush();
    check(dialog->pending.definition.end_faces[1]->mode==LimitMode::PlaneStation&&
          dialog->pending.definition.end_faces[0]->mode==LimitMode::TrimToPlane,"Plane switches not independent");
    dialog->limits->click();dialog->reject();flush();
    check(rev==bounded.revision()&&bounded.document().welds.front().definition==limited.definition,"Cancel changed weld limits");
    window.show_assembly_weld_properties(limited.id);flush();ok();
    check(!current()&&rev==bounded.revision(),"Unchanged weld limits created history");
    const auto stop_path=assembly::InstancePath{{model.components[2].occurrence_id}}.encoded();
    const auto stop_pick=[&](int side,bool vertex) {
        auto* table=dialog->findChild<QTableWidget*>("weldFaces");
        table->cellClicked(2+side,2);
        const auto x=(forwards==(side==0))?-100.:100.;
        const auto offer=[&](const auto& reference,std::size_t index) {
            viewer::ViewerCandidate hit;
            hit.kind=vertex?viewer::CandidateKind::Vertex:viewer::CandidateKind::Edge;
            hit.geometry_index=index;hit.owner_id=reference.owner_id;
            hit.semantic_key=reference.semantic_key;hit.instance_path=stop_path;
            window.feature_reference_pick_(hit);flush();
            check(dialog->active<0&&dialog->inspected[2+side]&&!dialog->trim[side]->isVisible(),"Limit replacement");
        };
        const auto& mesh=window.viewer_->mesh();
        if(vertex) {
            for(std::size_t i=0;i<mesh.points.size();++i) {
                const auto& v=mesh.points[i];
                if(v.reference.valid()&&v.reference.instance_path==stop_path&&std::abs(v.position.x-x)<1e-7)
                    return offer(v.reference,i);
            }
        } else {
            for(std::size_t i=0;i<mesh.edges.size();++i) {
                const auto& e=mesh.edges[i];
                if(e.reference.valid()&&e.reference.instance_path==stop_path&&e.points.size()>1&&
                   std::abs(e.points.front().x-x)<1e-7&&std::abs(e.points.back().x-x)<1e-7)return offer(e.reference,i);
            }
        }
        throw std::runtime_error("Missing native vertex or edge on the limiting Part");
    };
    for(const auto* language:{"en","de","fr","ru","es","pt","zh","ja","ar","fa","he","tr","hi","it","pl","cs"}) {
        QSettings cfg(languages.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",language);cfg.sync();
        const auto settings=ApplicationSettings::load(languages.path());apply_application_translations(app,settings);
        window.show_assembly_weld_properties(limited.id);flush();dialog=current();
        check(dialog&&dialog->limits->text()==settings.qt_translations.value("Weld limits")&&
            dialog->trim[0]->text()==settings.qt_translations.value("Trim start to face"),"Untranslated weld limits");
        dialog->resize(dialog->width()+50,dialog->height()+120);flush();
        if(!output.isEmpty())dialog->grab().save(output+"/weld-limits-"+language+".png");
        dialog->reject();flush();
    }
    window.show_assembly_weld_properties(limited.id);flush();dialog=current();
    stop_pick(0,true);stop_pick(1,false);
    ok();
    check(!current()&&bounded.document().welds.front().calculated()&&
          bounded.document().welds.front().definition.end_faces[0]->mode==LimitMode::Vertex&&
          bounded.document().welds.front().definition.end_faces[1]->mode==LimitMode::Edge,"Mixed weld limits rejected");
    auto both=limited;both.definition.continuation.resize(1);both.definition.kind=Kind::SingleBevel;
    both.definition.to_rim=true;both.definition.size=4;
    assembly::WeldRoute front{{0,0,0},{1,0,0},{0,0,1},{0,1,0},20};
    front.slopes[1]=1;front.limit=4;
    auto back=front;back.start.y=-2;back.second.y=-1;back.limit=3;
    front.following.push_back(back);both.route=front;
    const auto mark_both=weld_symbol(window.application_settings_.resolved_paths.value("Symbols"),&both).symbol;
    check(mark_both.variant.ends_with("/both_sides")&&mark_both.text_values.at("Other size")=="s3","Missing double bevel symbol");
    const auto pick_row=[&](const std::string& id,Qt::KeyboardModifiers mods=Qt::NoModifier){
        QTreeWidgetItem* row=nullptr;
        for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
        check(row,"Missing grouped Tree row");
        window.tree_->scrollToItem(row);flush();
        const auto pos=window.tree_->visualItemRect(row).center();
        auto* area=window.tree_->viewport();
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
            QMouseEvent click(type,pos,area->mapToGlobal(pos),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,mods);
            QApplication::sendEvent(area,&click);flush();
        }
        return row;
    };
    const auto parent=model.document_id;
    const auto first_component=model.components.at(0).occurrence_id;
    const auto second_component=model.components.at(1).occurrence_id;
    const auto weld_id=bounded.document().welds.front().id;
    pick_row(first_component);
    auto* third_row=pick_row(model.components.at(2).occurrence_id,Qt::ControlModifier);
    QMenu invalid;
    window.add_feature_group_action(invalid,third_row);
    check(invalid.isEmpty(),"Nonconsecutive rows accepted");
    pick_row(first_component);
    auto* second_row=pick_row(second_component,Qt::ControlModifier);
    QMenu group_menu;
    window.add_feature_group_action(group_menu,second_row);
    auto* make_group=group_menu.findChild<QAction*>("groupFeatures");
    check(make_group,"Ctrl-selected components did not offer grouping");
    make_group->trigger();flush();
    const auto group=bounded.document().feature_groups.at(0);
    auto* folder=pick_row(group.id);
    check(group.members==std::vector<std::string>{first_component,second_component}&&folder->childCount()==2,
          "Group changed component order");
    QMenu unpack;
    window.add_feature_group_action(unpack,folder);
    auto* split=unpack.findChild<QAction*>("ungroupFeatures");
    check(split&&split->isEnabled(),"Missing ungroup action");
    split->trigger();flush();
    check(bounded.document().feature_groups.empty()&&bounded.undo()&&
        bounded.document().feature_groups.front()==group,"Ungroup Undo failed");
    window.refresh_tabs();window.refresh_scene();flush();
    document::FamilyTable modes;modes.instances={{"On",{}},{"Off",{}}};
    window.edit_family_table_for_document(parent,modes);flush();
    auto* family=dynamic_cast<FamilyTableDialog*>(window.properties_dialog_);
    check(family,"Family dialog unavailable for a weld");
    auto* grid=family->findChild<QTableWidget*>("familyTableTable");
    window.tree_->clearSelection();flush();pick_row(weld_id);
    check(grid&&grid->columnCount()==6&&grid->item(0,4),"Missing weld presence column");
    for(int row:{1,2}) {
        auto* choice=qobject_cast<QComboBox*>(grid->cellWidget(row,4));
        check(choice&&choice->count()==3,"Missing weld presence choices");
        choice->setCurrentIndex(choice->findData(row==1?"yes":"no"));
    }
    family->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    const auto table=workspace::family_table(window.workspace_,parent);
    check(table.bindings.size()==1&&table.bindings.begin()->second==document::FamilyColumn{"feature",weld_id,{}},
          "Family table did not save weld identity");
    const auto grouped_path=directory/"WELD-GROUP.asmz";
    bounded.document().save(grouped_path);
    check(assembly::AssemblyDocument::load(grouped_path).feature_groups.at(0)==group,"Group lost on native reload");
    for(const auto& name:{"Off","On"}) {
        const auto key=workspace::open_family_instance(window.workspace_,window.kernel_,parent,name,false);
        const auto& deposit=window.workspace_.open_assembly(key)->session.document().welds.at(0);
        check(deposit.id==weld_id&&deposit.suppressed==(std::string(name)=="Off")&&
              deposit.calculated()!=deposit.suppressed,"Family weld presence lost");
    }
    std::cout<<"Assembly weld UI passed\n";return 0;
} catch(const std::exception& e){std::cerr<<"Assembly weld UI failed: "<<e.what()<<'\n';return 1;}
}
