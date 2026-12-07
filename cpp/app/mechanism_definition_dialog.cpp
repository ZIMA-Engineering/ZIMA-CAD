#include "mechanism_definition_dialog.hpp"
#include "resource_icon.hpp"
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QTableWidget>
#include <QHeaderView>
#include <QComboBox>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QSignalBlocker>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::app {
using namespace assembly;
namespace {
constexpr double degrees=180/std::numbers::pi;
QTableWidget* table(QWidget* parent,const char* name,int columns,int stretch) {
    auto* out=new QTableWidget(0,columns,parent);out->setObjectName(name);
    out->verticalHeader()->hide();out->verticalHeader()->setDefaultSectionSize(32);
    out->setSelectionMode(QAbstractItemView::NoSelection);out->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for(int col=0;col<columns;++col) {out->setColumnWidth(col,32);out->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);}
    out->horizontalHeader()->setSectionResizeMode(stretch,QHeaderView::Stretch);
    ui::install_reference_cell_delegate(out);return out;
}
void rows(QTableWidget* table,int count,int maximum=4) {
    table->setRowCount(0);table->setRowCount(count);
    table->setFixedHeight(std::min(maximum,std::max(1,count))*32+table->horizontalHeader()->height()+4);
}
bool populated(const MateReference& r){return !r.owner_id.empty()&&!r.semantic_key.empty();}
}
MechanismDefinitionDialog::MechanismDefinitionDialog(AssemblyDocument source,PlanarMechanismDefinition value,
        std::function<void(PlanarMechanismDefinition)> commit,QWidget* owner)
    :PropertiesSubWindow(tr("Planar mechanism properties"),owner),pending(std::move(value)),source_(std::move(source)),commit_(std::move(commit)) {
    setObjectName("mechanismDefinitionDialog");setAttribute(Qt::WA_DeleteOnClose);
    auto* form=new QFormLayout;content_layout()->addLayout(form);
    auto* name=new QLineEdit(QString::fromStdString(pending.name),this);name->setObjectName("mechanismName");form->addRow(tr("Název"),name);
    connect(name,&QLineEdit::textChanged,this,[this](const auto& text){pending.name=text.toStdString();});
    plane_=new QComboBox(this);plane_->setObjectName("mechanismPlane");
    plane_->addItems({"XY","XZ","YZ",tr("Selected plane")});
    int preset=3;
    if(!pending.plane_reference&&pending.origin==kernel::Vec3{}) {
        if(pending.x_axis==kernel::Vec3{1,0,0}&&pending.y_axis==kernel::Vec3{0,1,0})preset=0;
        else if(pending.x_axis==kernel::Vec3{1,0,0}&&pending.y_axis==kernel::Vec3{0,0,1})preset=1;
        else if(pending.x_axis==kernel::Vec3{0,1,0}&&pending.y_axis==kernel::Vec3{0,0,1})preset=2;
    }
    const auto stored_origin=pending.origin,stored_x=pending.x_axis,stored_y=pending.y_axis;
    if(preset==3&&!pending.plane_reference){plane_->addItem(tr("Stored plane"));preset=4;}
    plane_->setCurrentIndex(preset);form->addRow(tr("Motion plane"),plane_);
    plane_table_=table(this,"mechanismPlaneReference",4,2);content_layout()->addWidget(plane_table_);
    connect(plane_,&QComboBox::currentIndexChanged,this,[this,stored_origin,stored_x,stored_y](int index){
        if(index<3){pending.plane_reference.reset();pending.origin={};pending.x_axis=index==2?kernel::Vec3{0,1,0}:kernel::Vec3{1,0,0};pending.y_axis=index==0?kernel::Vec3{0,1,0}:kernel::Vec3{0,0,1};input_=Input::None;}
        else if(index==3)input_=Input::Plane;
        else {pending.plane_reference.reset();pending.origin=stored_origin;pending.x_axis=stored_x;pending.y_axis=stored_y;input_=Input::None;}
        status_->clear();inspect_plane_=false;refresh();notify();
    });
    connect(plane_table_,&QTableWidget::cellClicked,this,[this](int,int col){if(col==2)arm(Input::Plane);});
    members_=table(this,"mechanismMembers",6,2);content_layout()->addWidget(members_);
    members_->setColumnWidth(4,90);members_->setColumnWidth(5,150);
    connect(members_,&QTableWidget::cellClicked,this,[this](int row,int col){if(col==2)arm(Input::Member,row);});
    adopted_=table(this,"mechanismAdoptedRows",3,0);adopted_->setColumnWidth(1,205);content_layout()->addWidget(adopted_);
    auto* connection_row=new QHBoxLayout;content_layout()->addLayout(connection_row);
    joint_=new QComboBox(this);joint_->setObjectName("mechanismJoint");connection_row->addWidget(joint_,1);
    for(const auto kind:{MechanismJointKind::Revolute,MechanismJointKind::Prismatic}) {
        auto* add=new QPushButton(resource_icon("new"),kind==MechanismJointKind::Revolute?tr("Add revolute joint"):tr("Add sliding joint"),this);
        add->setObjectName(kind==MechanismJointKind::Revolute?"addRevoluteJoint":"addPrismaticJoint");connection_row->addWidget(add);
        connect(add,&QPushButton::clicked,this,[this,kind]{add_joint(kind);});
    }
    auto* remove=new QPushButton(resource_icon("delete"),tr("Remove joint"),this);remove->setObjectName("removeMechanismJoint");connection_row->addWidget(remove);
    connect(remove,&QPushButton::clicked,this,[this]{remove_joint();});
    connect(joint_,&QComboBox::currentIndexChanged,this,[this]{selected_joint_=joint_->currentData().toString().toStdString();input_=Input::None;inspected_supports_.clear();refresh_joint();notify();});
    supports_=table(this,"mechanismSupports",4,2);content_layout()->addWidget(supports_);
    connect(supports_,&QTableWidget::cellClicked,this,[this](int row,int col){if(col==2)if(const auto* j=selected_joint();j&&j->references)arm(row==0?Input::FirstSupport:Input::SecondSupport);});
    auto* limits=new QHBoxLayout;content_layout()->addLayout(limits);
    lower_enabled_=new QCheckBox(tr("Lower limit"),this);upper_enabled_=new QCheckBox(tr("Upper limit"),this);
    lower_enabled_->setObjectName("mechanismLowerEnabled");upper_enabled_->setObjectName("mechanismUpperEnabled");
    lower_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,this);upper_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,this);
    lower_->setObjectName("mechanismLower");upper_->setObjectName("mechanismUpper");
    for(auto* spin:{lower_,upper_}) {spin->set_display_decimals(6);spin->setRange(-1e9,1e9);}
    limits->addWidget(lower_enabled_);limits->addWidget(lower_);limits->addWidget(upper_enabled_);limits->addWidget(upper_);
    const auto limit_changed=[this] {
        if(auto* j=selected_joint()) {const double factor=j->kind==MechanismJointKind::Revolute?degrees:1.;
            j->lower=lower_enabled_->isChecked()?std::optional(lower_->value()/factor):std::nullopt;
            j->upper=upper_enabled_->isChecked()?std::optional(upper_->value()/factor):std::nullopt;}
        lower_->setEnabled(selected_joint()&&lower_enabled_->isChecked());upper_->setEnabled(selected_joint()&&upper_enabled_->isChecked());
    };
    connect(lower_enabled_,&QCheckBox::toggled,this,limit_changed);connect(upper_enabled_,&QCheckBox::toggled,this,limit_changed);
    connect(lower_,&QDoubleSpinBox::valueChanged,this,limit_changed);connect(upper_,&QDoubleSpinBox::valueChanged,this,limit_changed);
    drive_=new QComboBox(this);drive_->setObjectName("mechanismDrive");auto* drive_form=new QFormLayout;content_layout()->addLayout(drive_form);drive_form->addRow(tr("Driven joint"),drive_);
    connect(drive_,&QComboBox::currentIndexChanged,this,[this]{pending.driven_joint_id=drive_->currentData().toString().toStdString();});
    auto* explanation=new QLabel(tr("Changes apply only to this mechanism. Prepare motion explicitly after confirming the definition."),this);explanation->setWordWrap(true);content_layout()->addWidget(explanation);
    status_=new QLabel(this);status_->setObjectName("mechanismDefinitionStatus");status_->setWordWrap(true);content_layout()->addWidget(status_);
    if(!pending.joints.empty())selected_joint_=pending.joints.front().id;
    if(pending.components.empty())input_=Input::Member;
    refresh();set_initial_size({760,760});
}
QString MechanismDefinitionDialog::member_label(const std::string& id) const {
    const auto* c=source_.find_occurrence(id);return QString::fromStdString(c?c->name:id);
}
QString MechanismDefinitionDialog::reference_label(const MateReference& r) const {
    if(!populated(r))return tr("Vyberte…");
    const auto name=r.instance_path.occurrence_ids.empty()?QString::fromStdString(source_.name):member_label(r.instance_path.occurrence_ids.front());
    const auto kind=is_axis_reference(r.kind)?tr("Osa"):is_point_reference(r.kind)?tr("Bod"):tr("Rovina");
    return name+" / "+kind;
}
bool MechanismDefinitionDialog::reference_is_available(const MateReference& r) const {
    if(!populated(r))return false;
    if(is_axis_reference(r.kind))return source_.resolve_axis(r).status==MateStatus::Valid;
    if(is_point_reference(r.kind))return source_.resolve_point(r).status==MateStatus::Valid;
    return r.kind==MateReferenceKind::Face&&source_.resolve_plane(r).status==MateStatus::Valid;
}
bool MechanismDefinitionDialog::member_is_used(const std::string& id) const {
    const auto uses=[&](const MateReference& r){return !r.instance_path.occurrence_ids.empty()&&r.instance_path.occurrence_ids.front()==id;};
    const auto binding_uses=[&](const PlacementReferenceBinding& b){
        const auto* row=source_.find_placement_reference(b);
        return b.occurrence_id==id||(row&&(uses(row->component_reference)||uses(row->target_reference)));
    };
    return (pending.plane_reference&&uses(*pending.plane_reference))||
        std::ranges::any_of(pending.released_placement_references,binding_uses)||
        std::ranges::any_of(pending.joints,[&](const auto& j){return (j.placement_reference&&binding_uses(*j.placement_reference))||
            (j.references&&(uses(j.references->first)||uses(j.references->second)));});
}
MechanismJoint* MechanismDefinitionDialog::selected_joint(){const auto it=std::ranges::find(pending.joints,selected_joint_,&MechanismJoint::id);return it==pending.joints.end()?nullptr:&*it;}
const MechanismJoint* MechanismDefinitionDialog::selected_joint() const {const auto it=std::ranges::find(pending.joints,selected_joint_,&MechanismJoint::id);return it==pending.joints.end()?nullptr:&*it;}
void MechanismDefinitionDialog::notify(){if(changed)changed();}
void MechanismDefinitionDialog::arm(Input input,int row){status_->clear();input_=input;member_row_=row;refresh();notify();}
void MechanismDefinitionDialog::end_input(){input_=Input::None;inspected_members_.clear();inspected_supports_.clear();inspect_plane_=false;refresh();notify();}
bool MechanismDefinitionDialog::accepts_member(const std::string& id) const {
    const auto* c=source_.find_occurrence(id);return input_==Input::Member&&c&&!c->source_missing&&!source_.effectively_suppressed_occurrences().contains(id);
}
void MechanismDefinitionDialog::set_member(const std::string& id) {
    if(!accepts_member(id))return;
    if(std::ranges::any_of(pending.components,[&](const auto& c){return c.occurrence_id==id;})) {status_->setText(tr("This component is already in the mechanism."));return;}
    if(member_row_<int(pending.components.size())) {
        const auto old=pending.components[member_row_].occurrence_id;
        if(member_is_used(old)) {status_->setText(tr("Remove or restore this member's mechanism connections first."));return;}
        inspected_members_.erase(old);pending.components[member_row_]={id,source_.find_occurrence(id)->grounded,false};
    }else pending.components.push_back({id,source_.find_occurrence(id)->grounded,false});
    input_=Input::None;status_->clear();refresh();notify();
}
bool MechanismDefinitionDialog::accepts_reference(const MateReference& r) const {
    if(!populated(r))return false;
    if(!r.instance_path.occurrence_ids.empty()&&!std::ranges::any_of(pending.components,[&](const auto& c){return c.occurrence_id==r.instance_path.occurrence_ids.front();}))return false;
    if(input_==Input::Plane)return r.kind==MateReferenceKind::Face&&source_.resolve_plane(r).status==MateStatus::Valid;
    const auto* j=selected_joint();if(!j||!j->references||(input_!=Input::FirstSupport&&input_!=Input::SecondSupport))return false;
    if(is_axis_reference(r.kind))return source_.resolve_axis(r).status==MateStatus::Valid;
    return j->kind==MechanismJointKind::Revolute&&is_point_reference(r.kind)&&source_.resolve_point(r).status==MateStatus::Valid;
}
void MechanismDefinitionDialog::set_reference(MateReference r) {
    if(!accepts_reference(r))return;
    status_->clear();
    if(input_==Input::Plane) {
        const auto p=source_.resolve_plane(r).plane;auto n=p.normal;const double length=std::hypot(n.x,n.y,n.z);if(length<1e-12)return;
        n={n.x/length,n.y/length,n.z/length};kernel::Vec3 x=std::abs(n.x)<.8?kernel::Vec3{1,0,0}:kernel::Vec3{0,1,0};
        const double dot=x.x*n.x+x.y*n.y+x.z*n.z;x={x.x-dot*n.x,x.y-dot*n.y,x.z-dot*n.z};const double norm=std::hypot(x.x,x.y,x.z);x={x.x/norm,x.y/norm,x.z/norm};
        pending.origin=p.point;pending.x_axis=x;pending.y_axis={n.y*x.z-n.z*x.y,n.z*x.x-n.x*x.z,n.x*x.y-n.y*x.x};pending.plane_reference=std::move(r);
        QSignalBlocker block(plane_);plane_->setCurrentIndex(3);input_=Input::None;
    }else {auto& refs=*selected_joint()->references;if(input_==Input::FirstSupport)refs.first=std::move(r);else refs.second=std::move(r);input_=Input::None;}
    refresh();notify();
}
void MechanismDefinitionDialog::add_joint(MechanismJointKind kind) {
    status_->clear();
    MechanismJoint joint;joint.kind=kind;joint.name=(kind==MechanismJointKind::Revolute?tr("Revolute joint"):tr("Sliding joint")).toStdString()+" "+std::to_string(pending.joints.size()+1);
    joint.references.emplace();selected_joint_=joint.id;pending.joints.push_back(std::move(joint));input_=Input::FirstSupport;inspected_supports_.clear();refresh();notify();
}
void MechanismDefinitionDialog::remove_joint() {
    if(std::ranges::any_of(pending.branches,[&](const auto& b){return std::ranges::any_of(b.points,[&](const auto& p){return p.joint_id==selected_joint_;});})) {
        status_->setText(tr("This joint defines a solution branch and cannot be removed here."));return;
    }
    status_->clear();const auto id=selected_joint_;std::erase_if(pending.joints,[&](const auto& j){return j.id==id;});
    selected_joint_.clear();input_=Input::None;inspected_supports_.clear();refresh();notify();
}
void MechanismDefinitionDialog::set_row_policy(const PlacementReferenceBinding& binding,int policy) {
    const auto found=std::ranges::find_if(pending.joints,[&](const auto& j){return j.placement_reference==binding;});
    std::string id;
    if(found!=pending.joints.end())id=found->id;
    if(policy==1||policy==2) {
        const auto kind=policy==1?MechanismJointKind::Revolute:MechanismJointKind::Prismatic;
        if(found==pending.joints.end()) {MechanismJoint j;j.name=member_label(binding.occurrence_id).toStdString()+" / "+(policy==1?tr("Revolute joint"):tr("Sliding joint")).toStdString();j.placement_reference=binding;j.kind=kind;selected_joint_=j.id;pending.joints.push_back(std::move(j));}
        else if(found->kind!=kind) {
            status_->setText(tr("Remove the existing joint before changing its type."));refresh();return;
        }
    }else if(!id.empty()) {selected_joint_=id;remove_joint();if(std::ranges::any_of(pending.joints,[&](const auto& j){return j.id==id;})) {refresh();return;}}
    std::erase(pending.released_placement_references,binding);if(policy==3)pending.released_placement_references.push_back(binding);
    status_->clear();
    refresh();notify();
}
std::vector<MateReference> MechanismDefinitionDialog::inspected_references() const {
    std::vector<MateReference> refs;if(inspect_plane_&&pending.plane_reference)refs.push_back(*pending.plane_reference);
    if(const auto* j=selected_joint()) {
        std::optional<MechanismReferencePair> pair=j->references;
        if(j->placement_reference)if(const auto* row=source_.find_placement_reference(*j->placement_reference))pair={{row->component_reference,row->target_reference}};
        if(pair)for(int side:inspected_supports_) {const auto& r=side?pair->second:pair->first;if(populated(r))refs.push_back(r);}
    }return refs;
}
void MechanismDefinitionDialog::refresh() {
    members_->setHorizontalHeaderLabels({"#",{},tr("Component"),{},tr("Fixed"),tr("Release grounding")});
    rows(members_,int(pending.components.size()+1));
    for(int row=0;row<=int(pending.components.size());++row) {
        const bool filled=row<int(pending.components.size());const auto id=filled?pending.components[row].occurrence_id:std::string{};
        members_->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
        auto* remove=ui::build_reference_row_indicator([this,row,filled,id]{
            if(!filled){arm(Input::Member,row);return;}
            if(member_is_used(id)) {status_->setText(tr("Remove or restore this member's mechanism connections first."));return;}
            pending.components.erase(pending.components.begin()+row);inspected_members_.erase(id);arm(Input::Member,int(pending.components.size()));
        });ui::set_reference_row_populated(remove,filled);remove->setToolTip(filled?tr("Remove this member from the mechanism."):tr("Vyberte…"));members_->setCellWidget(row,1,remove);
        auto* field=new ui::ReferenceCellItem;members_->setItem(row,2,field);if(filled){field->set_reference(QString::fromStdString(id));field->setText(member_label(id));field->set_missing(!source_.find_occurrence(id));}else field->setText(tr("Vyberte…"));
        field->set_active_input(input_==Input::Member&&member_row_==row);field->set_inspected(inspected_members_.contains(id));
        auto* eye=ui::build_reference_inspection_button(filled&&source_.find_occurrence(id),inspected_members_.contains(id),[this,id](bool on){if(on)inspected_members_.insert(id);else inspected_members_.erase(id);refresh();notify();});members_->setCellWidget(row,3,ui::centered_cell_widget(eye));
        if(filled) {
            auto* fixed=new QCheckBox(this);fixed->setChecked(pending.components[row].grounded);members_->setCellWidget(row,4,ui::centered_cell_widget(fixed));
            connect(fixed,&QCheckBox::toggled,this,[this,row](bool on){pending.components[row].grounded=on;if(on)pending.components[row].release_grounding=false;refresh();notify();});
            auto* release=new QCheckBox(this);release->setChecked(pending.components[row].release_grounding);const auto* c=source_.find_occurrence(id);release->setEnabled(c&&c->grounded&&!pending.components[row].grounded);members_->setCellWidget(row,5,ui::centered_cell_widget(release));
            connect(release,&QCheckBox::toggled,this,[this,row](bool on){pending.components[row].release_grounding=on;});
        }
    }
    plane_table_->setVisible(plane_->currentIndex()==3);plane_table_->setHorizontalHeaderLabels({"#",{},tr("Motion plane"),{}});rows(plane_table_,1);
    plane_table_->setItem(0,0,new QTableWidgetItem("1"));auto* arrow=ui::build_reference_row_indicator([this]{arm(Input::Plane);});ui::set_reference_row_populated(arrow,false);plane_table_->setCellWidget(0,1,arrow);
    auto* plane_field=new ui::ReferenceCellItem;plane_table_->setItem(0,2,plane_field);plane_field->setText(pending.plane_reference?reference_label(*pending.plane_reference):tr("Vyberte…"));if(pending.plane_reference)plane_field->set_reference(QString::fromStdString(pending.plane_reference->owner_id));plane_field->set_active_input(input_==Input::Plane);plane_field->set_inspected(inspect_plane_);
    const bool valid_plane=pending.plane_reference&&reference_is_available(*pending.plane_reference);
    plane_field->set_missing(pending.plane_reference&&!valid_plane);
    plane_table_->setCellWidget(0,3,ui::centered_cell_widget(ui::build_reference_inspection_button(valid_plane,inspect_plane_,[this](bool on){inspect_plane_=on;refresh();notify();})));
    std::vector<PlacementReferenceBinding> bindings;for(const auto& c:pending.components)if(const auto* source=source_.find_occurrence(c.occurrence_id))for(const auto& r:source->placement_references)bindings.push_back({c.occurrence_id,r.id});
    const auto retain_binding=[&](const auto& b){if(std::ranges::find(bindings,b)==bindings.end())bindings.push_back(b);};
    for(const auto& j:pending.joints)if(j.placement_reference)retain_binding(*j.placement_reference);
    for(const auto& b:pending.released_placement_references)retain_binding(b);
    adopted_->setHorizontalHeaderLabels({tr("Assembly placement constraint"),tr("Use in mechanism"),{}});rows(adopted_,int(bindings.size()));
    for(int row=0;row<int(bindings.size());++row) {
        const auto b=bindings[row];const auto* source=source_.find_placement_reference(b);
        adopted_->setItem(row,0,new QTableWidgetItem(source?reference_label(source->component_reference)+" → "+reference_label(source->target_reference):tr("Missing assembly placement constraint")));
        auto* choice=new QComboBox(this);choice->addItem(source?tr("Keep construction constraint"):tr("Remove unresolved connection"),0);
        if(source&&!source->lower_limit&&!source->upper_limit&&source->offset==0) {
            if(source->mate_type==MateKind::PointCoincident||source->mate_type==MateKind::AxisCoincident)choice->addItem(tr("Revolute joint"),1);
            if(source->mate_type==MateKind::AxisCoincident)choice->addItem(tr("Sliding joint"),2);
        }
        if(source&&!source->lower_limit&&!source->upper_limit)choice->addItem(tr("Release for this mechanism"),3);
        int policy=std::ranges::find(pending.released_placement_references,b)!=pending.released_placement_references.end()?3:0;
        if(const auto it=std::ranges::find_if(pending.joints,[&](const auto& j){return j.placement_reference==b;});it!=pending.joints.end())policy=it->kind==MechanismJointKind::Revolute?1:2;
        if(choice->findData(policy)<0)choice->addItem(tr("Unresolved connection"),policy);
        choice->setCurrentIndex(choice->findData(policy));choice->setProperty("rowId",QString::fromStdString(b.row_id));adopted_->setCellWidget(row,1,choice);
        if(source&&(source->lower_limit||source->upper_limit))choice->setToolTip(tr("Assembly limits are retained. This constraint cannot yet be adopted or released."));
        connect(choice,&QComboBox::currentIndexChanged,this,[this,choice,b]{set_row_policy(b,choice->currentData().toInt());});
    }
    {QSignalBlocker a(joint_),b(drive_);joint_->clear();drive_->clear();drive_->addItem(tr("Select a driven joint"),QString{});
        for(const auto& j:pending.joints){const auto name=QString::fromStdString(j.name.empty()?j.id:j.name);joint_->addItem(name,QString::fromStdString(j.id));drive_->addItem(name,QString::fromStdString(j.id));}
        if(selected_joint_.empty()&&!pending.joints.empty())selected_joint_=pending.joints.front().id;joint_->setCurrentIndex(joint_->findData(QString::fromStdString(selected_joint_)));
        drive_->setCurrentIndex(std::max(0,drive_->findData(QString::fromStdString(pending.driven_joint_id))));}
    refresh_joint();
}
void MechanismDefinitionDialog::refresh_joint() {
    const auto* j=selected_joint();supports_->setHorizontalHeaderLabels({"#",{},tr("Joint support"),{}});rows(supports_,j?2:0);
    std::optional<MechanismReferencePair> pair=j?j->references:std::nullopt;
    if(j&&j->placement_reference)if(const auto* r=source_.find_placement_reference(*j->placement_reference))pair={{r->component_reference,r->target_reference}};
    for(int row=0;j&&row<2;++row) {
        const auto r=pair?(row?pair->second:pair->first):MateReference{};const bool filled=populated(r),editable=j->references.has_value();
        supports_->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
        if(editable) {auto* indicator=ui::build_reference_row_indicator([this,row,filled]{if(auto* joint=selected_joint();joint&&joint->references){if(filled)(row?joint->references->second:joint->references->first)={};inspected_supports_.erase(row);arm(row?Input::SecondSupport:Input::FirstSupport);}});ui::set_reference_row_populated(indicator,filled);indicator->setToolTip(filled?tr("Clear this joint support."):tr("Vyberte…"));supports_->setCellWidget(row,1,indicator);}
        auto* field=new ui::ReferenceCellItem;supports_->setItem(row,2,field);field->setText(reference_label(r));if(filled)field->set_reference(QString::fromStdString(r.owner_id));field->set_active_input(editable&&input_==(row?Input::SecondSupport:Input::FirstSupport));field->set_inspected(inspected_supports_.contains(row));
        const bool available=reference_is_available(r);field->set_missing(filled&&!available);field->setToolTip(QString::fromStdString(r.semantic_key));
        supports_->setCellWidget(row,3,ui::centered_cell_widget(ui::build_reference_inspection_button(available,inspected_supports_.contains(row),[this,row](bool on){if(on)inspected_supports_.insert(row);else inspected_supports_.erase(row);refresh_joint();notify();})));
    }
    QSignalBlocker a(lower_enabled_),b(upper_enabled_),c(lower_),d(upper_);
    const auto quantity=j&&j->kind==MechanismJointKind::Prismatic?ui::InputQuantity::Length:ui::InputQuantity::Angle;
    lower_->set_quantity(quantity);upper_->set_quantity(quantity);const double factor=quantity==ui::InputQuantity::Angle?degrees:1.;
    lower_enabled_->setEnabled(j);upper_enabled_->setEnabled(j);lower_enabled_->setChecked(j&&j->lower);upper_enabled_->setChecked(j&&j->upper);
    lower_->setValue(j?j->lower.value_or(0)*factor:0);upper_->setValue(j?j->upper.value_or(0)*factor:0);
    lower_->setEnabled(j&&j->lower.has_value());upper_->setEnabled(j&&j->upper.has_value());
    findChild<QPushButton*>("removeMechanismJoint")->setEnabled(j);
}
bool MechanismDefinitionDialog::submit() {
    if(plane_->currentIndex()==3&&!pending.plane_reference){status_->setText(tr("Select the motion plane."));return false;}
    if(QString::fromStdString(pending.name).trimmed().isEmpty()){status_->setText(tr("Specify a nonempty object name."));return false;}
    if(pending.components.size()<2||!std::ranges::any_of(pending.components,[](const auto& c){return c.grounded;})||
        std::ranges::none_of(pending.joints,[&](const auto& j){return j.id==pending.driven_joint_id;})) {status_->setText(tr("Select at least two members, one fixed member and a driven joint."));return false;}
    for(const auto& j:pending.joints)if((j.references&&(!populated(j.references->first)||!populated(j.references->second)))||(j.lower&&j.upper&&*j.lower>*j.upper)){status_->setText(tr("Complete both joint supports and check the limits."));return false;}
    try {commit_(pending);return true;}catch(const std::exception& e){
        status_->setText(std::string_view(e.what())=="The editing context changed. Reopen mechanism properties."?
            tr("The editing context changed. Reopen mechanism properties."):tr("The mechanism definition is incomplete or inconsistent."));return false;
    }
}
}
