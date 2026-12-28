#include "flexibility_definition_dialog.hpp"
#include "flexibility_diagram.hpp"
#include <zima/document/body_flexibility.hpp>
#include <zima/mechanisms/leaf_deflection.hpp>
#include "resource_icon.hpp"
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QTableWidget>
#include <QHeaderView>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QToolButton>
#include <QLabel>
#include <QSignalBlocker>
#include <QDialogButtonBox>
#include <QPushButton>
#include <algorithm>

namespace zima::app {
namespace {
QTableWidget* reference_table(QWidget* parent,const char* name,int columns) {
    auto* out=new QTableWidget(0,columns,parent);out->setObjectName(name);
    out->verticalHeader()->hide();out->verticalHeader()->setDefaultSectionSize(32);
    out->setSelectionMode(QAbstractItemView::NoSelection);out->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for(int col=0;col<columns;++col){out->setColumnWidth(col,32);out->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);}
    out->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);ui::install_reference_cell_delegate(out);return out;
}
}
FlexibilityDefinitionDialog::FlexibilityDefinitionDialog(document::PartDocument source,document::BodyFlexibilityDefinition value,
        std::function<void(document::BodyFlexibilityDefinition)> commit,QWidget* owner)
    :PropertiesSubWindow(tr("Flexibility properties"),owner),pending(std::move(value)),source_(std::move(source)),commit_(std::move(commit)) {
    setObjectName("flexibilityDefinitionDialog");setAttribute(Qt::WA_DeleteOnClose);
    auto* form=new QFormLayout;form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setFormAlignment(Qt::AlignTop|Qt::AlignLeft);content_layout()->addLayout(form);
    auto* variant=new QLabel(source_.family.row_id.empty()?tr("Výchozí model"):QString::fromStdString(source_.name),this);
    variant->setObjectName("flexibilityVariant");variant->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Varianta"),variant);
    auto* name=new QLineEdit(QString::fromStdString(pending.name),this);name->setObjectName("flexibilityName");form->addRow(tr("Název"),name);
    connect(name,&QLineEdit::textChanged,this,[this](const auto& text){pending.name=text.toStdString();notify();});
    body_=new QComboBox(this);body_->setObjectName("flexibilityBody");body_->addItem(tr("Vyberte…"),QString{});
    for(const auto& body:source_.body_history.bodies())if(body.kind()==document::BodyKind::Material&&!body.suppressed) {
        const auto existing=std::ranges::find(source_.flexibility,body.scope.id,&document::BodyFlexibilityDefinition::body_id);
        if(existing==source_.flexibility.end()||existing->id==pending.id)body_->addItem(QString::fromStdString(body.name),QString::fromStdString(body.scope.id));
    }
    if(!pending.body_id.empty()&&body_->findData(QString::fromStdString(pending.body_id))<0)body_->addItem(tr("Missing flexibility Body"),QString::fromStdString(pending.body_id));
    body_->setCurrentIndex(std::max(0,body_->findData(QString::fromStdString(pending.body_id))));form->addRow(tr("Těleso"),body_);
    connect(body_,&QComboBox::currentIndexChanged,this,[this]{
        pending.body_id=body_->currentData().toString().toStdString();
        pending.regions.clear();inspected_regions_.clear();input_=Input::None;
        if(pending.kind==mechanisms::FlexibilityKind::Hose) {
            pending.fixed_point={};pending.moving_point={};region_row_=0;input_=Input::Region;
        }
        refresh();notify();
    });
    kind_=new QComboBox(this);kind_->setObjectName("flexibilityKind");kind_->addItems({tr("Helical spring"),tr("Leaf spring"),tr("Flat spiral"),tr("Hose or cable")});
    kind_->setCurrentIndex(static_cast<int>(pending.kind));form->addRow(tr("Flexibility type"),kind_);
    content_layout()->addWidget(new FlexibilityDiagram(this));
    connect(kind_,&QComboBox::currentIndexChanged,this,[this](int kind){
        const bool hose=kind==static_cast<int>(mechanisms::FlexibilityKind::Hose);
        if(hose||pending.kind==mechanisms::FlexibilityKind::Hose) {
            pending.regions.clear();pending.fixed_point={};pending.moving_point={};
            inspected_attachments_.clear();inspected_regions_.clear();region_row_=0;
        }
        if(!hose) {pending.minimum_bend_radius=0;pending.bow_bias=.5;}
        else {
            pending.minimum_bend_radius=findChild<QDoubleSpinBox*>("hoseRadius")->value();
            pending.bow_bias=findChild<QDoubleSpinBox*>("hoseBias")->value();
        }
        pending.kind=static_cast<mechanisms::FlexibilityKind>(kind);
        if(kind!=1){pending.bend_plane.reset();inspected_attachments_.erase(2);}
        // Different physical quantities must not reinterpret a previous limit.
        pending.lower.reset();pending.upper.reset();input_=hose?Input::Region:Input::None;refresh();notify();
    });
    auto* settings=new QWidget(this);settings->setObjectName("hoseSettings");
    auto* hose_form=new QFormLayout(settings);hose_form->setContentsMargins(0,0,0,0);
    auto* radius=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,settings);
    radius->setObjectName("hoseRadius");radius->setRange(0,1e9);radius->setValue(pending.minimum_bend_radius);
    auto* bias=new ui::UnitDoubleSpinBox(ui::InputQuantity::Scalar,settings);
    bias->setObjectName("hoseBias");bias->setRange(0,1);bias->setSingleStep(.05);bias->setValue(pending.bow_bias);
    for(auto* spin:{radius,bias})spin->setMaximumWidth(160);
    hose_form->addRow(tr("Minimum bend radius (0 = off)"),radius);
    hose_form->addRow(tr("Bow bias (0–1)"),bias);
    content_layout()->addWidget(settings);
    connect(radius,&QDoubleSpinBox::valueChanged,this,[this](double v){pending.minimum_bend_radius=v;notify();});
    connect(bias,&QDoubleSpinBox::valueChanged,this,[this](double v){pending.bow_bias=v;notify();});
    attachments_=reference_table(this,"flexibilityAttachments",4);content_layout()->addWidget(attachments_);
    connect(attachments_,&QTableWidget::cellClicked,this,[this](int row,int col){if(col==2)arm(row==0?Input::FixedPoint:row==1?Input::MovingPoint:Input::BendPlane);});
    auto* axis_hint=new QLabel(tr("A Helical Sweep compresses and extends perpendicular to its first Sketch."),this);
    axis_hint->setObjectName("flexibilityAxisHint");axis_hint->setWordWrap(true);content_layout()->addWidget(axis_hint);
    auto* limits=new QHBoxLayout;content_layout()->addLayout(limits);
    lower_enabled_=new QCheckBox(tr("Od"),this);upper_enabled_=new QCheckBox(tr("Do"),this);
    lower_enabled_->setObjectName("flexibilityLowerEnabled");upper_enabled_->setObjectName("flexibilityUpperEnabled");
    lower_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);upper_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
    lower_->setObjectName("flexibilityLower");upper_->setObjectName("flexibilityUpper");
    for(auto* spin:{lower_,upper_}){spin->setRange(-1e9,1e9);spin->setMaximumWidth(160);spin->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);}
    limits->addWidget(lower_enabled_);limits->addWidget(lower_);limits->addWidget(upper_enabled_);limits->addWidget(upper_);
    limits->addStretch();
    auto* travel=new QLabel(this);travel->setObjectName("flexibilityLeafTravel");
    content_layout()->addWidget(travel);
    auto* limit_hint=new QLabel(tr("Limits are changes from the original shape. For a helical spring: negative compresses, positive extends. Zero at both limits prevents movement."),this);
    limit_hint->setObjectName("flexibilityLimitHint");
    limit_hint->setWordWrap(true);content_layout()->addWidget(limit_hint);
    const auto update_limits=[this]{
        show_submission_error({});
        pending.lower=lower_enabled_->isChecked()?std::optional(lower_->value()):std::nullopt;
        pending.upper=upper_enabled_->isChecked()?std::optional(upper_->value()):std::nullopt;
        lower_->setEnabled(lower_enabled_->isChecked());upper_->setEnabled(upper_enabled_->isChecked());
        notify();
    };
    connect(lower_enabled_,&QCheckBox::toggled,this,update_limits);connect(upper_enabled_,&QCheckBox::toggled,this,update_limits);
    connect(lower_,&QDoubleSpinBox::valueChanged,this,update_limits);connect(upper_,&QDoubleSpinBox::valueChanged,this,update_limits);
    auto* hint=new QLabel(tr("Select features in this Body. Assign fixed, deforming and moving regions."),this);hint->setObjectName("flexibilityRegionHint");hint->setWordWrap(true);content_layout()->addWidget(hint);
    regions_=reference_table(this,"flexibilityRegions",5);regions_->setMinimumHeight(140);content_layout()->addWidget(regions_,1);
    connect(regions_,&QTableWidget::cellClicked,this,[this](int row,int col){if(col==2)arm(Input::Region,row);});
    try_=new QPushButton(this);try_->setObjectName("tryFlexibilityButton");try_->setAutoDefault(false);try_->setCheckable(true);
    buttons()->addButton(try_,QDialogButtonBox::ActionRole);set_preview_active(false);
    connect(try_,&QPushButton::clicked,this,[this](bool on){
        if(on)end_input();
        if(try_requested)try_requested(on);
    });
    refresh();set_initial_size({700,778});
}
void FlexibilityDefinitionDialog::set_preview_active(bool active) {
    const QSignalBlocker block(try_);try_->setChecked(active);
    try_->setText(active?tr("End preview"):tr("Try"));
    try_->setIcon(resource_icon(active?"dialog-cancel":"mechanism"));
    try_->setToolTip(try_->isEnabled()?tr("Try the pending flexibility without saving. Drag the purple control in View."):
        tr("Open the Part in its own tab to try flexibility."));
}
void FlexibilityDefinitionDialog::set_preview_available(bool available) {
    try_->setEnabled(available);
    set_preview_active(try_->isChecked());
}
QString FlexibilityDefinitionDialog::reference_label(const std::string& owner,const std::string& semantic) const {
    if(owner.empty())return tr("Vyberte…");
    QString name;
    if(owner==source_.document_id+":origin")name=QString::fromStdString(source_.name);
    for(const auto& b:source_.body_history.bodies())if(owner==b.origin().id)name=QString::fromStdString(b.name);
    for(const auto& f:source_.history)if(owner==f.id||owner==f.container_origin.id)name=QString::fromStdString(f.name);
    for(const auto& c:source_.constructions)if(owner==c.id||owner==c.container_origin.id)name=QString::fromStdString(c.name);
    if(name.isEmpty())name=tr("Selected reference");
    if(semantic=="origin:plane:xy")name+=" / XY";else if(semantic=="origin:plane:xz")name+=" / XZ";else if(semantic=="origin:plane:yz")name+=" / YZ";
    return name;
}
void FlexibilityDefinitionDialog::notify(){show_submission_error({});if(changed)changed();}
void FlexibilityDefinitionDialog::arm(Input input,int row){input_=input;region_row_=row;refresh();notify();}
void FlexibilityDefinitionDialog::end_input(){input_=Input::None;inspected_attachments_.clear();inspected_regions_.clear();refresh();notify();}
bool FlexibilityDefinitionDialog::accepts(const viewer::ViewerCandidate& c) const {
    if(!c.instance_path.empty()||c.owner_id.empty()||input_==Input::None)return false;
    if(reference_available) {
        auto support=c;if(input_==Input::BendPlane)support.kind=viewer::CandidateKind::Plane;
        if(!reference_available(support))return false;
    }
    if(input_==Input::FixedPoint||input_==Input::MovingPoint)return c.kind==viewer::CandidateKind::Vertex;
    if(input_==Input::BendPlane)return c.kind==viewer::CandidateKind::Plane||c.kind==viewer::CandidateKind::Face;
    const auto* feature=source_.find_container(c.owner_id);const auto* body=source_.body_history.owner(c.owner_id);
    return feature&&!feature->suppressed&&body&&body->scope.id==pending.body_id&&
        (pending.kind!=mechanisms::FlexibilityKind::Hose||feature->feature_kind==document::FeatureKind::Sweep2D||
         feature->feature_kind==document::FeatureKind::Sweep3D)&&
        (c.kind==viewer::CandidateKind::Container||c.kind==viewer::CandidateKind::Face);
}
void FlexibilityDefinitionDialog::set_reference(const viewer::ViewerCandidate& c) {
    if(!accepts(c))return;
    if(input_==Input::FixedPoint)pending.fixed_point={c.owner_id,c.semantic_key,{}};
    else if(input_==Input::MovingPoint)pending.moving_point={c.owner_id,c.semantic_key,{}};
    else if(input_==Input::BendPlane)pending.bend_plane=kernel::FaceReference{c.owner_id,c.semantic_key,{}};
    else if(pending.kind==mechanisms::FlexibilityKind::Hose) {
        try{document::bind_hose_sweep(source_,pending,c.owner_id);}
        catch(const std::exception&){show_submission_error(tr("Select an open solid sweep with a valid path."));return;}
    }
    else {
        document::FlexibilityRegion region{c.owner_id,{},mechanisms::FlexibilityRole::Deforming};
        if(c.kind==viewer::CandidateKind::Face)region.face=kernel::FaceReference{c.owner_id,c.semantic_key,{}};
        for(std::size_t i=0;i<pending.regions.size();++i)if(i!=static_cast<std::size_t>(region_row_)&&pending.regions[i].feature_id==region.feature_id&&pending.regions[i].face==region.face)return;
        if(region_row_==static_cast<int>(pending.regions.size()))pending.regions.push_back(region);
        else if(region_row_>=0&&region_row_<static_cast<int>(pending.regions.size())){region.role=pending.regions[region_row_].role;pending.regions[region_row_]=region;}
    }
    input_=Input::None;refresh();notify();
}
std::vector<viewer::ViewerCandidate> FlexibilityDefinitionDialog::inspected() const {
    std::vector<viewer::ViewerCandidate> result;
    for(int row:inspected_attachments_) {
        const auto& p=row==0?pending.fixed_point:pending.moving_point;
        if(row<2&&!p.owner_id.empty())result.push_back({viewer::CandidateKind::Vertex,0,0,p.owner_id,p.semantic_key,{}});
        else if(row==2&&pending.bend_plane)result.push_back({viewer::CandidateKind::Plane,0,0,pending.bend_plane->owner_id,pending.bend_plane->semantic_key,{}});
    }
    for(int row:inspected_regions_)if(row>=0&&row<static_cast<int>(pending.regions.size())) {
        const auto& region=pending.regions[row];result.push_back({region.face?viewer::CandidateKind::Face:viewer::CandidateKind::Container,0,0,region.feature_id,region.face?region.face->semantic_key:std::string{},{}});
    }
    if(reference_available)std::erase_if(result,[this](const auto& candidate){return !reference_available(candidate);});
    return result;
}
void FlexibilityDefinitionDialog::show_leaf_travel(double length) {
    auto* travel=findChild<QLabel*>("flexibilityLeafTravel");
    travel->hide();
    if(length<=0||pending.lower.value_or(0)>0||pending.upper.value_or(0)<0)return;
    mechanisms::FlexibilityDefinition d;d.kind=pending.kind;d.length=length;d.lower=pending.lower;d.upper=pending.upper;
    const mechanisms::LeafDeflection bend(d);
    const auto format=[this](double mm){return locale().toString(mm,'f',lower_->display_decimals());};
    travel->setText(tr("End travel ΔL (mm)").append(QStringLiteral("   %1 … %2")).arg(format(bend.lower()),format(bend.upper())));
    travel->show();
}
void FlexibilityDefinitionDialog::refresh() {
    const bool leaf=pending.kind==mechanisms::FlexibilityKind::LeafSpring;
    const bool spiral=pending.kind==mechanisms::FlexibilityKind::SpiralSpring;
    const bool angular=leaf||spiral;
    const bool hose=pending.kind==mechanisms::FlexibilityKind::Hose;
    findChild<QWidget*>("hoseSettings")->setVisible(hose);
    attachments_->setVisible(!hose);
    findChild<QLabel*>("flexibilityRegionHint")->setVisible(!hose);
    regions_->setColumnHidden(4,hose);
    auto* diagram=static_cast<FlexibilityDiagram*>(findChild<QWidget*>("flexibilityDiagram"));
    diagram->set_leaf(leaf);diagram->setVisible(!spiral&&!hose);
    lower_enabled_->setText(angular?tr("Minimum angle φ"):tr("Minimum change ΔL"));
    upper_enabled_->setText(angular?tr("Maximum angle φ"):tr("Maximum change ΔL"));
    findChild<QLabel*>("flexibilityLimitHint")->setText(hose?
        tr("Select the face or Tree item of a 2D or 3D sweep. Each span keeps its length. ΔL moves the last end along its chord. A bias of 0.5 is symmetric."):spiral?
        tr("Select the two ends of the flat spiral. Turn the moving end about the spiral axis. Zero degrees restores the original shape."):leaf?
        tr("Drag the purple control at the moving end perpendicular to the straight leaf in the selected plane. The angle limits determine the available travel."):
        tr("ΔL = 0 is the original length L₀. Negative ΔL compresses; positive ΔL extends. For example, L₀ = 50 mm and ΔL = −10 mm gives a final length of 40 mm."));
    findChild<QLabel*>("flexibilityAxisHint")->setVisible(!angular&&!hose);
    const QSignalBlocker lo(lower_),hi(upper_),le(lower_enabled_),he(upper_enabled_);
    lower_->set_quantity(angular?ui::InputQuantity::Angle:ui::InputQuantity::Length);upper_->set_quantity(angular?ui::InputQuantity::Angle:ui::InputQuantity::Length);
    lower_enabled_->setChecked(pending.lower.has_value());upper_enabled_->setChecked(pending.upper.has_value());
    lower_->setValue(pending.lower.value_or(0));upper_->setValue(pending.upper.value_or(0));lower_->setEnabled(pending.lower.has_value());upper_->setEnabled(pending.upper.has_value());
    attachments_->setRowCount(0);attachments_->setRowCount(leaf?3:2);
    attachments_->setHorizontalHeaderLabels({tr("Č."),QString{},tr("Attachments"),QString{}});
    attachments_->setFixedHeight(attachments_->rowCount()*32+attachments_->horizontalHeader()->height()+4);
    for(int row=0;row<attachments_->rowCount();++row) {
        const auto owner=row<2?(row==0?pending.fixed_point.owner_id:pending.moving_point.owner_id):(pending.bend_plane?pending.bend_plane->owner_id:std::string{});
        const auto semantic=row<2?(row==0?pending.fixed_point.semantic_key:pending.moving_point.semantic_key):(pending.bend_plane?pending.bend_plane->semantic_key:std::string{});
        const auto input=row==0?Input::FixedPoint:row==1?Input::MovingPoint:Input::BendPlane;
        const bool available=!owner.empty()&&(!reference_available||reference_available({row<2?viewer::CandidateKind::Vertex:viewer::CandidateKind::Plane,0,0,owner,semantic,{}}));
        attachments_->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
        // Required references are replaceable, not removable definitions.
        auto* arrow=ui::build_reference_row_indicator([this,input]{arm(input);});ui::set_reference_row_populated(arrow,false);arrow->setToolTip(tr("Replace this attachment."));
        for(auto* child:arrow->findChildren<QWidget*>())child->setToolTip(arrow->toolTip());attachments_->setCellWidget(row,1,arrow);
        auto* field=new ui::ReferenceCellItem;attachments_->setItem(row,2,field);if(!owner.empty())field->set_reference(QString::fromStdString(owner));
        field->setText((row==0?tr("Fixed attachment"):row==1?tr("Moving attachment"):tr("Bend plane"))+" — "+reference_label(owner,semantic));
        field->set_missing(!owner.empty()&&!available);field->set_active_input(input_==input);field->set_inspected(available&&inspected_attachments_.contains(row));
        attachments_->setCellWidget(row,3,ui::centered_cell_widget(ui::build_reference_inspection_button(available,available&&inspected_attachments_.contains(row),[this,row](bool on){if(on)inspected_attachments_.insert(row);else inspected_attachments_.erase(row);refresh();notify();})));
    }
    regions_->setRowCount(0);regions_->setRowCount(hose?1:static_cast<int>(pending.regions.size())+1);
    regions_->setHorizontalHeaderLabels({tr("Č."),QString{},hose?tr("Sweep path"):tr("Region"),QString{},tr("Motion role")});
    int role_width=regions_->horizontalHeader()->fontMetrics().horizontalAdvance(tr("Motion role"))+24;
    for(int row=0;row<regions_->rowCount();++row) {
        const bool filled=row<static_cast<int>(pending.regions.size());regions_->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
        auto* indicator=ui::build_reference_row_indicator([this,row,filled]{
            if(filled){if(pending.kind==mechanisms::FlexibilityKind::Hose){pending.fixed_point={};pending.moving_point={};}pending.regions.erase(pending.regions.begin()+row);inspected_regions_.clear();}
            arm(Input::Region,std::min(row,static_cast<int>(pending.regions.size())));
        });ui::set_reference_row_populated(indicator,filled);indicator->setToolTip(filled?tr("Remove this flexibility region."):tr("Vyberte…"));
        for(auto* child:indicator->findChildren<QWidget*>())child->setToolTip(indicator->toolTip());regions_->setCellWidget(row,1,indicator);
        auto* field=new ui::ReferenceCellItem;regions_->setItem(row,2,field);field->setText(filled?reference_label(pending.regions[row].feature_id,{}):tr("Vyberte…"));
        if(filled){field->set_reference(QString::fromStdString(pending.regions[row].feature_id));field->set_missing(!source_.find_container(pending.regions[row].feature_id));if(pending.regions[row].face)field->setText(field->text()+" / "+tr("Plocha"));}
        field->set_active_input(input_==Input::Region&&region_row_==row);field->set_inspected(inspected_regions_.contains(row));
        regions_->setCellWidget(row,3,ui::centered_cell_widget(ui::build_reference_inspection_button(filled,inspected_regions_.contains(row),[this,row](bool on){if(on)inspected_regions_.insert(row);else inspected_regions_.erase(row);refresh();notify();})));
        if(filled) {
            auto* role=new QComboBox(regions_);role->addItems({tr("Fixed region (rigid)"),tr("Deforming region"),tr("Moving region (rigid)")});role->setCurrentIndex(static_cast<int>(pending.regions[row].role));
            role->setSizeAdjustPolicy(QComboBox::AdjustToContents);role->ensurePolished();role_width=std::max(role_width,role->sizeHint().width()+4);
            role->setToolTip(tr("Fixed: stays at the fixed attachment. Deforming: changes shape. Moving: follows the moving attachment without changing shape."));
            connect(role,&QComboBox::currentIndexChanged,this,[this,row](int index){pending.regions[row].role=static_cast<mechanisms::FlexibilityRole>(index);notify();});regions_->setCellWidget(row,4,role);
        }
    }
    regions_->setColumnWidth(4,role_width);
}
bool FlexibilityDefinitionDialog::submit() {
    if((pending.lower&&*pending.lower>0)||(pending.upper&&*pending.upper<0)) {
        show_submission_error(tr("The lower limit must be zero or negative; the upper limit must be zero or positive."));return false;
    }
    try {commit_(pending);return true;}catch(const std::exception&){show_submission_error(pending.kind==mechanisms::FlexibilityKind::Hose?tr("Check the open sweep, its attachments and the minimum bend radius."):tr("Flexibility could not be prepared. Check the Body, attachments, regions and limits."));return false;}
}
}
