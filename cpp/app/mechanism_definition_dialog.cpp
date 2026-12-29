#include "mechanism_definition_dialog.hpp"
#include <zima/assembly/mechanism_point_attachment.hpp>
#include <zima/kernel/placement_route.hpp>
#include <set>
#include "resource_icon.hpp"
#include <zima/assembly/native_pitch_reference.hpp>
#include <zima/assembly/pitch_transmission_geometry.hpp>
#include <zima/document/mech_gear.hpp>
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
    :PropertiesSubWindow(tr("Mechanism properties"),owner),pending(std::move(value)),source_(std::move(source)),commit_(std::move(commit)) {
    // This private copy resolves authored supports, including hidden members.
    // Only the mechanism definition is ever committed by this dialog.
    for(auto& component:source_.components)component.visible=true;
    setObjectName("mechanismDefinitionDialog");setAttribute(Qt::WA_DeleteOnClose);
    auto* form=new QFormLayout;content_layout()->addLayout(form);
    auto* name=new QLineEdit(QString::fromStdString(pending.name),this);name->setObjectName("mechanismName");form->addRow(tr("Název"),name);
    connect(name,&QLineEdit::textChanged,this,[this](const auto& text){pending.name=text.toStdString();});
    mode_=new QComboBox(this);mode_->setObjectName("mechanismKinematics");mode_->addItems({tr("Planar motion"),tr("Spatial motion")});
    mode_->setCurrentIndex(pending.kinematics==MechanismKinematics::Spatial?1:0);form->addRow(tr("Motion type"),mode_);
    connect(mode_,&QComboBox::currentIndexChanged,this,[this](int index){
        pending.kinematics=index?MechanismKinematics::Spatial:MechanismKinematics::Planar;
        input_=Input::None;inspect_plane_=false;refresh();notify();
    });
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
    for(const auto kind:{MechanismJointKind::Revolute,MechanismJointKind::Prismatic,MechanismJointKind::Fixed}) {
        auto* add=new QPushButton(resource_icon("new"),kind==MechanismJointKind::Revolute?tr("Add revolute joint"):kind==MechanismJointKind::Prismatic?tr("Add sliding joint"):tr("Fix parts together"),this);
        add->setObjectName(kind==MechanismJointKind::Revolute?"addRevoluteJoint":kind==MechanismJointKind::Prismatic?"addPrismaticJoint":"addFixedJoint");connection_row->addWidget(add);
        connect(add,&QPushButton::clicked,this,[this,kind]{add_joint(kind);});
    }
    auto* remove=new QPushButton(resource_icon("delete"),tr("Remove joint"),this);remove->setObjectName("removeMechanismJoint");connection_row->addWidget(remove);
    connect(remove,&QPushButton::clicked,this,[this]{remove_joint();});
    connect(joint_,&QComboBox::currentIndexChanged,this,[this]{selected_joint_=joint_->currentData().toString().toStdString();input_=Input::None;inspected_supports_.clear();refresh_joint();notify();});
    supports_=table(this,"mechanismSupports",4,2);content_layout()->addWidget(supports_);
    connect(supports_,&QTableWidget::cellClicked,this,[this](int row,int col){if(col==2)if(const auto* j=selected_joint();j&&j->references)arm(row==0?Input::FirstSupport:Input::SecondSupport);});
    coordinate_=new QComboBox(this);coordinate_->setObjectName("mechanismCoordinate");
    auto* coordinate_form=new QFormLayout;content_layout()->addLayout(coordinate_form);coordinate_form->addRow(tr("Construction coordinate"),coordinate_);
    connect(coordinate_,&QComboBox::currentIndexChanged,this,[this]{if(auto* j=selected_joint()) {
        const auto data=coordinate_->currentData().toMap();j->coordinate_reference.reset();
        if(!data.isEmpty()) {
            j->coordinate_reference=PlacementReferenceBinding{data.value("occurrence").toString().toStdString(),data.value("row").toString().toStdString()};
            std::erase(pending.released_placement_references,*j->coordinate_reference);j->lower.reset();j->upper.reset();
        }
        refresh();notify();
    }});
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
    connect(drive_,&QComboBox::currentIndexChanged,this,[this]{pending.driven_joint_id=drive_->currentData().toString().toStdString();refresh_motor();});
    motor_speed_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,this);motor_speed_->setObjectName("mechanismMotorSpeed");
    motor_speed_->setRange(-1e9,1e9);drive_form->addRow(tr("Motor speed"),motor_speed_);
    auto* motor_help=new QLabel(tr("Signed speed follows the joint direction."),this);motor_help->setWordWrap(true);drive_form->addRow(motor_help);
    motor_controls_={drive_,drive_form->labelForField(drive_),motor_speed_,drive_form->labelForField(motor_speed_),motor_help};
    connect(motor_speed_,&QDoubleSpinBox::valueChanged,this,[this](double value){
        const auto joint=std::ranges::find(pending.joints,pending.driven_joint_id,&MechanismJoint::id);
        if(joint!=pending.joints.end())pending.drive_speed=value/(joint->kind==MechanismJointKind::Revolute?degrees:1.);
    });
    auto* coupling_actions=new QHBoxLayout;content_layout()->addLayout(coupling_actions);
    for(const auto kind:{MechanismCouplingKind::RotationRatio,MechanismCouplingKind::Screw}) {
        auto* add=new QPushButton(resource_icon("new"),kind==MechanismCouplingKind::Screw?tr("Add screw coupling"):tr("Add rotation ratio"),this);
        add->setObjectName(kind==MechanismCouplingKind::Screw?"addScrewCoupling":"addRotationCoupling");coupling_actions->addWidget(add);
        connect(add,&QPushButton::clicked,this,[this,kind]{MechanismCoupling c;c.kind=kind;pending.couplings.push_back(c);refresh_couplings();notify();});
    }
    couplings_=table(this,"mechanismCouplings",6,1);couplings_->setColumnWidth(0,165);couplings_->setColumnWidth(2,155);couplings_->setColumnWidth(3,110);couplings_->setColumnWidth(4,110);content_layout()->addWidget(couplings_);
    auto* guide=new QWidget(this);guide->setObjectName("mechanismFollower");
    auto* pair=new QFormLayout(guide);pair->setContentsMargins(0,0,0,0);
    auto* point=new QComboBox(guide);point->setObjectName("followerPoint");
    auto* path=new QComboBox(guide);path->setObjectName("followerPath");
    auto* carrier=new QComboBox(guide);carrier->setObjectName("followerCarrier");
    auto* point_source=new QComboBox(guide);point_source->setObjectName("followerPointSource");
    auto* path_source=new QComboBox(guide);path_source->setObjectName("followerPathSource");
    auto* contact=new QComboBox(guide);contact->setObjectName("followerContact");
    contact->addItem(tr("Point follower"),int(FollowerContact::Point));
    contact->addItem(tr("Roller follower"),int(FollowerContact::Roller));
    contact->addItem(tr("Flat follower"),int(FollowerContact::Flat));
    auto* radius=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,guide);
    radius->setObjectName("followerRollerRadius");radius->setRange(0.00000001,1e9);
    radius->setValue(5.);
    auto* hint=new QLabel(guide);hint->setWordWrap(true);
    pair->addRow(tr("Follower type"),contact);
    pair->addRow(tr("Roller radius"),radius);
    pair->addRow(hint);
    pair->addRow(tr("Point source"),point_source);
    pair->addRow(tr("Manipulation point"),point);
    pair->addRow(tr("Path source"),path_source);
    pair->addRow(tr("Path geometry"),path);
    pair->addRow(tr("Path moves with"),carrier);
    for(auto* box:{point_source,path_source})box->addItem(QString::fromStdString(source_.name),QString{});
    carrier->addItem(tr("Fixed in Assembly"),QString{});
    for(const auto& member:pending.components) {
        const auto& id=member.occurrence_id;
        const auto* part=source_.find_occurrence(id);
        const auto label=member_label(id),key=QString::fromStdString(id);
        if(!member.grounded)carrier->addItem(label,key);
        if(!part||part->source_kind!=ComponentSourceKind::Part||part->suppressed)continue;
        if(!member.grounded)point_source->addItem(label,key);
        path_source->addItem(label,key);
        if(member.grounded)carrier->addItem(label,key);
    }
    const auto select=[](QComboBox* box,const std::string& id) {
        const auto key=QString::fromStdString(id);
        if(box->findData(key)<0)box->addItem(tr("Unresolved connection"),key);
        box->setCurrentIndex(box->findData(key));
    };
    if(pending.follower) {
        const auto& f=*pending.follower;
        contact->setCurrentIndex(contact->findData(int(f.contact)));
        if(f.contact==FollowerContact::Roller)radius->setValue(f.roller_radius);
        select(point_source,f.point_occurrence_id);
        if(!f.path_document_id.empty())select(path_source,f.carrier_id);
        select(carrier,f.carrier_id);
    }
    refresh_follower(true,true);
    refresh_follower(false,true);
    const auto enable=[=] {
        const auto kind=static_cast<FollowerContact>(contact->currentData().toInt());
        pair->setRowVisible(radius,kind==FollowerContact::Roller);
        pair->setRowVisible(hint,kind!=FollowerContact::Point);
        hint->setText(kind==FollowerContact::Roller?tr("Select the roller centre."):
            tr("Select a point on the flat face perpendicular to the slide axis."));
        path_source->setEnabled(point->currentIndex()>0);
        path->setEnabled(point->currentIndex()>0);
        carrier->setEnabled(point->currentIndex()>0&&path->currentIndex()>0&&!path_source->currentIndex());
    };
    enable();
    const auto changed=[=,this] {
        enable();
        if(point->currentIndex()<=0)pending.follower.reset();
        else pending.follower=MechanismFollower{point->currentData().toString().toStdString(),path->currentData().toString().toStdString(),
            path->currentData(Qt::UserRole+1).toString().toStdString(),carrier->currentData().toString().toStdString(),
            point_source->currentData().toString().toStdString(),point->currentData(Qt::UserRole+3).toString().toStdString(),
            path->currentData(Qt::UserRole+3).toString().toStdString(),
            static_cast<FollowerContact>(contact->currentData().toInt()),
            contact->currentData().toInt()==int(FollowerContact::Roller)?radius->value():0.};
        if(command_==AuthoringCommand::Follower)input_=pending.follower?Input::Guide:Input::None;
        status_->clear();notify();
    };
    connect(contact,&QComboBox::currentIndexChanged,this,changed);
    connect(radius,&QDoubleSpinBox::valueChanged,this,changed);
    connect(point,&QComboBox::currentIndexChanged,this,changed);
    connect(carrier,&QComboBox::currentIndexChanged,this,changed);
    connect(point_source,&QComboBox::currentIndexChanged,this,[this,changed] {refresh_follower(true,false);changed();});
    const auto set_carrier=[=] {
        QSignalBlocker block(carrier);
        const auto owner=path_source->currentIndex()?path_source->currentData():path->currentData(Qt::UserRole+2);
        carrier->setCurrentIndex(std::max(0,carrier->findData(owner)));
        changed();
    };
    connect(path_source,&QComboBox::currentIndexChanged,this,[this,set_carrier]{refresh_follower(false,false);set_carrier();});
    connect(path,&QComboBox::currentIndexChanged,this,set_carrier);
    content_layout()->addWidget(guide);
    auto* flexible=new QPushButton(resource_icon("new"),tr("Add flexible input"),this);flexible->setObjectName("addFlexibleInput");content_layout()->addWidget(flexible);
    connect(flexible,&QPushButton::clicked,this,[this]{add_flexibility();});
    flexibility_=table(this,"mechanismFlexibleInputs",7,1);flexibility_->setColumnWidth(0,160);flexibility_->setColumnWidth(2,160);flexibility_->setColumnWidth(3,100);flexibility_->setColumnWidth(4,148);flexibility_->setColumnWidth(5,148);content_layout()->addWidget(flexibility_);
    auto* explanation=new QLabel(tr("Changes apply only to this mechanism. Prepare motion explicitly after confirming the definition."),this);explanation->setWordWrap(true);content_layout()->addWidget(explanation);
    status_=new QLabel(this);status_->setObjectName("mechanismDefinitionStatus");status_->setWordWrap(true);content_layout()->addWidget(status_);
    // Keep creation and Properties on the same editor/commit path. The ordinary
    // commands expose only their own inputs; the definition editor retains the
    // complete mechanism management controls.
    joint_controls_={supports_,coordinate_,coordinate_form->labelForField(coordinate_),lower_enabled_,lower_,upper_enabled_,upper_};
    const auto collect=[&](auto&& self,QLayout* layout)->void {
        for(int i=0;i<layout->count();++i) {
            auto* item=layout->itemAt(i);
            if(auto* widget=item->widget();widget&&widget!=status_&&widget!=members_&&widget!=joint_&&
                    std::ranges::find(joint_controls_,widget)==joint_controls_.end())overview_controls_.push_back(widget);
            if(auto* child=item->layout())self(self,child);
        }
    };
    collect(collect,content_layout());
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
    if(command_==AuthoringCommand::Fixed&&r.semantic_key=="origin:point")return name;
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
    const auto path=InstancePath{{id}}.encoded();
    if(pending.follower&&(pending.follower->carrier_id==id||pending.follower->point_occurrence_id==id))return true;
    return std::ranges::any_of(pending.couplings,[&](const auto& c){
            return c.pitch_transmission&&(c.pitch_transmission->first.reference.instance_path.get()==path||
                c.pitch_transmission->second.reference.instance_path.get()==path);})||
        (pending.plane_reference&&uses(*pending.plane_reference))||
        std::ranges::any_of(pending.flexibility,[&](const auto& b){
            return b.occurrence_id==id||(b.hose_ends&&(b.hose_ends->first_occurrence==id||b.hose_ends->last_occurrence==id));
        })||
        std::ranges::any_of(pending.released_placement_references,binding_uses)||
        std::ranges::any_of(pending.joints,[&](const auto& j){return (j.placement_reference&&binding_uses(*j.placement_reference))||(j.coordinate_reference&&binding_uses(*j.coordinate_reference))||
            (j.references&&(uses(j.references->first)||uses(j.references->second)));});
}
MechanismJoint* MechanismDefinitionDialog::selected_joint(){const auto it=std::ranges::find(pending.joints,selected_joint_,&MechanismJoint::id);return it==pending.joints.end()?nullptr:&*it;}
const MechanismJoint* MechanismDefinitionDialog::selected_joint() const {const auto it=std::ranges::find(pending.joints,selected_joint_,&MechanismJoint::id);return it==pending.joints.end()?nullptr:&*it;}
void MechanismDefinitionDialog::notify(){if(changed)changed();}
void MechanismDefinitionDialog::select_joint(const std::string& id) {
    const auto index=joint_->findData(QString::fromStdString(id));if(index>=0)joint_->setCurrentIndex(index);
}
void MechanismDefinitionDialog::select_member(const std::string& id) {
    const auto found=std::ranges::find(pending.components,id,&MechanismComponent::occurrence_id);
    if(found==pending.components.end())return;
    member_row_=static_cast<int>(found-pending.components.begin());
    members_->setCurrentCell(member_row_,2);members_->scrollToItem(members_->item(member_row_,2));
}
void MechanismDefinitionDialog::begin_command(AuthoringCommand command,const std::vector<std::string>& selected) {
    command_=command;initial_members_=pending.components;
    if(command==AuthoringCommand::GearPair) {
        gear_pair_.pitch_transmission.emplace();
        guided_supports_=ground_member_=false;input_=Input::Member;member_row_=0;
        refresh_command();
        if(selected.size()<=2)for(const auto& id:selected)if(accepts_member(id))select_gear(id);
        return;
    }
    if(command==AuthoringCommand::Motor||command==AuthoringCommand::Follower) {
        input_=command==AuthoringCommand::Follower&&pending.follower?Input::Guide:Input::None;
        guided_supports_=ground_member_=false;refresh_motor();refresh_command();
        set_initial_size({580,300});return;
    }
    if(command==AuthoringCommand::Ground) {
        ground_member_=true;arm(Input::Member,int(pending.components.size()));
        status_->setText(tr("Select the component to fix to the Assembly."));
        if(selected.size()==1)set_member(selected.front());
        refresh_command();return;
    }
    guided_supports_=true;
    add_joint(command==AuthoringCommand::Fixed?MechanismJointKind::Fixed:
        command==AuthoringCommand::Prismatic?MechanismJointKind::Prismatic:MechanismJointKind::Revolute);
    command_joints_.push_back(selected_joint_);
    if(command==AuthoringCommand::Fixed&&!selected.empty()) {
        set_partner(selected.front());
        for(std::size_t i=1;i<selected.size();++i) {
            if(i>1){add_joint(MechanismJointKind::Fixed);command_joints_.push_back(selected_joint_);set_partner(selected.front());}
            set_partner(selected[i]);
        }
    }
    status_->setText(command==AuthoringCommand::Fixed?
        tr("Select the base component, then the component to connect to it."):
        tr("Select the first joint axis, then the second. Components are added automatically."));
    if(input_==Input::None)status_->clear();
    refresh();
}
void MechanismDefinitionDialog::edit_joint(const std::string& id) {
    select_joint(id);const auto* joint=selected_joint();if(!joint||joint->id!=id)return;
    command_=joint->kind==MechanismJointKind::Fixed?AuthoringCommand::Fixed:
        joint->kind==MechanismJointKind::Prismatic?AuthoringCommand::Prismatic:AuthoringCommand::Revolute;
    command_joints_={id};guided_supports_=true;input_=Input::None;refresh();
}
void MechanismDefinitionDialog::edit_anchor(const std::string& id) {
    if(std::ranges::none_of(pending.components,[&](const auto& member){return member.occurrence_id==id&&member.grounded;}))return;
    command_=AuthoringCommand::Ground;initial_members_=pending.components;ground_target_=id;edited_anchor_=id;ground_member_=true;input_=Input::None;refresh();
}
void MechanismDefinitionDialog::arm(Input input,int row){status_->clear();input_=input;member_row_=row;refresh();notify();}
void MechanismDefinitionDialog::end_input(){input_=Input::None;ground_member_=command_==AuthoringCommand::Ground;guided_supports_=command_&& !ground_member_&&command_!=AuthoringCommand::Motor&&command_!=AuthoringCommand::Follower&&command_!=AuthoringCommand::GearPair;inspected_members_.clear();inspected_supports_.clear();inspect_plane_=false;refresh();notify();}
bool MechanismDefinitionDialog::accepts_member(const std::string& id) const {
    if(command_==AuthoringCommand::GearPair) {
        const auto* component=source_.find_occurrence(id);
        if(!component||component->source_kind!=ComponentSourceKind::Part||component->derived_copy||
                source_.owns_component_result(id)||std::ranges::find(pending.components,id,&MechanismComponent::occurrence_id)==pending.components.end())return false;
        const auto& pitch=*gear_pair_.pitch_transmission;
        if((member_row_?pitch.first:pitch.second).reference.instance_path.get()==InstancePath{{id}}.encoded())return false;
    }
    const auto* c=source_.find_occurrence(id);return input_==Input::Member&&c&&!c->source_missing&&!source_.effectively_suppressed_occurrences().contains(id);
}
bool MechanismDefinitionDialog::accepts_partner(const std::string& id) const {
    const auto* joint=selected_joint();const auto* part=source_.find_occurrence(id);
    return joint&&joint->kind==MechanismJointKind::Fixed&&joint->references&&
        (input_==Input::FirstSupport||input_==Input::SecondSupport)&&part&&!part->source_missing&&
        !source_.effectively_suppressed_occurrences().contains(id)&&
        (guided_supports_||std::ranges::any_of(pending.components,[&](const auto& member){return member.occurrence_id==id;}))&&
        (!guided_supports_||[&]{const auto& other=input_==Input::FirstSupport?joint->references->second:joint->references->first;
            return other.instance_path.occurrence_ids.empty()||other.instance_path.occurrence_ids.front()!=id;}());
}
void MechanismDefinitionDialog::set_partner(const std::string& id) {
    if(!accepts_partner(id))return;
    const auto* part=source_.find_occurrence(id);
    set_reference({MateReferenceKind::Point,InstancePath{}.child(id),part->source_document_id+":origin","origin:point"});
}
void MechanismDefinitionDialog::set_member(const std::string& id) {
    if(!accepts_member(id))return;
    if(command_==AuthoringCommand::GearPair){select_gear(id);return;}
    if(ground_member_) {
        if(command_==AuthoringCommand::Ground) {
            pending.components=initial_members_;ground_target_=id;inspected_members_.clear();
            if(!edited_anchor_.empty()&&edited_anchor_!=id)if(auto previous=std::ranges::find(pending.components,edited_anchor_,&MechanismComponent::occurrence_id);previous!=pending.components.end())previous->grounded=false;
        }
        auto found=std::ranges::find(pending.components,id,&MechanismComponent::occurrence_id);
        if(found==pending.components.end())pending.components.push_back({id,true,false});
        else {found->grounded=true;found->release_grounding=false;}
        ground_member_=command_==AuthoringCommand::Ground;input_=Input::None;status_->clear();refresh();notify();return;
    }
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
    if(!r.instance_path.occurrence_ids.empty()&&!std::ranges::any_of(pending.components,[&](const auto& c){return c.occurrence_id==r.instance_path.occurrence_ids.front();})) {
        const auto* part=source_.find_occurrence(r.instance_path.occurrence_ids.front());
        if(!guided_supports_||!part||part->source_missing||source_.effectively_suppressed_occurrences().contains(part->occurrence_id))return false;
    }
    if(input_==Input::Plane)return r.kind==MateReferenceKind::Face&&source_.resolve_plane(r).status==MateStatus::Valid;
    const auto* j=selected_joint();if(!j||!j->references||(input_!=Input::FirstSupport&&input_!=Input::SecondSupport))return false;
    if(guided_supports_) {
        const auto& other=input_==Input::FirstSupport?j->references->second:j->references->first;
        if(populated(other)&&!r.instance_path.occurrence_ids.empty()&&!other.instance_path.occurrence_ids.empty()&&
                r.instance_path.occurrence_ids.front()==other.instance_path.occurrence_ids.front())return false;
    }
    if(is_axis_reference(r.kind))return j->kind!=MechanismJointKind::Fixed&&source_.resolve_axis(r).status==MateStatus::Valid;
    return (j->kind==MechanismJointKind::Fixed||(j->kind==MechanismJointKind::Revolute&&pending.kinematics==MechanismKinematics::Planar))&&is_point_reference(r.kind)&&source_.resolve_point(r).status==MateStatus::Valid;
}
void MechanismDefinitionDialog::set_reference(MateReference r) {
    if(!accepts_reference(r))return;
    if(guided_supports_&&(input_==Input::FirstSupport||input_==Input::SecondSupport)&&!r.instance_path.occurrence_ids.empty()) {
        const auto& id=r.instance_path.occurrence_ids.front();
        if(std::ranges::none_of(pending.components,[&](const auto& member){return member.occurrence_id==id;}))
            pending.components.push_back({id,source_.find_occurrence(id)->grounded,false});
    }
    status_->clear();
    if(input_==Input::Plane) {
        const auto p=source_.resolve_plane(r).plane;auto n=p.normal;const double length=std::hypot(n.x,n.y,n.z);if(length<1e-12)return;
        n={n.x/length,n.y/length,n.z/length};kernel::Vec3 x=std::abs(n.x)<.8?kernel::Vec3{1,0,0}:kernel::Vec3{0,1,0};
        const double dot=x.x*n.x+x.y*n.y+x.z*n.z;x={x.x-dot*n.x,x.y-dot*n.y,x.z-dot*n.z};const double norm=std::hypot(x.x,x.y,x.z);x={x.x/norm,x.y/norm,x.z/norm};
        pending.origin=p.point;pending.x_axis=x;pending.y_axis={n.y*x.z-n.z*x.y,n.z*x.x-n.x*x.z,n.x*x.y-n.y*x.x};pending.plane_reference=std::move(r);
        QSignalBlocker block(plane_);plane_->setCurrentIndex(3);input_=Input::None;
    }else {auto& refs=*selected_joint()->references;const bool first=input_==Input::FirstSupport;
        if(first)refs.first=std::move(r);else refs.second=std::move(r);
        input_=guided_supports_&&first&&!populated(refs.second)?Input::SecondSupport:Input::None;}
    refresh();notify();
}
void MechanismDefinitionDialog::add_joint(MechanismJointKind kind) {
    status_->clear();
    MechanismJoint joint;joint.kind=kind;joint.name=(kind==MechanismJointKind::Revolute?tr("Revolute joint"):kind==MechanismJointKind::Prismatic?tr("Sliding joint"):tr("Rigid connection")).toStdString()+" "+std::to_string(pending.joints.size()+1);
    joint.references.emplace();selected_joint_=joint.id;pending.joints.push_back(std::move(joint));input_=Input::FirstSupport;inspected_supports_.clear();refresh();notify();
}
void MechanismDefinitionDialog::remove_joint() {
    if(std::ranges::any_of(pending.couplings,[&](const auto& c){return c.first_joint==selected_joint_||c.second_joint==selected_joint_;})||
            std::ranges::any_of(pending.flexibility,[&](const auto& b){return b.joint_id==selected_joint_;})) {
        status_->setText(tr("Remove the joint's motion coupling first."));return;
    }
    if(std::ranges::any_of(pending.branches,[&](const auto& b){return std::ranges::any_of(b.points,[&](const auto& p){return p.joint_id==selected_joint_;});})) {
        status_->setText(tr("This joint defines a solution branch and cannot be removed here."));return;
    }
    status_->clear();const auto id=selected_joint_;std::erase_if(pending.joints,[&](const auto& j){return j.id==id;});
    if(pending.driven_joint_id==id)pending.driven_joint_id.clear();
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
    if(command_==AuthoringCommand::GearPair){refresh_gears();return;}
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
    const bool spatial=pending.kinematics==MechanismKinematics::Spatial;plane_->setEnabled(!spatial);
    findChild<QPushButton*>("addFixedJoint")->setEnabled(spatial);
    plane_table_->setVisible(!spatial&&plane_->currentIndex()==3);plane_table_->setHorizontalHeaderLabels({"#",{},tr("Motion plane"),{}});rows(plane_table_,1);
    plane_table_->setItem(0,0,new QTableWidgetItem("1"));auto* arrow=ui::build_reference_row_indicator([this]{arm(Input::Plane);});ui::set_reference_row_populated(arrow,false);plane_table_->setCellWidget(0,1,arrow);
    auto* plane_field=new ui::ReferenceCellItem;plane_table_->setItem(0,2,plane_field);plane_field->setText(pending.plane_reference?reference_label(*pending.plane_reference):tr("Vyberte…"));if(pending.plane_reference)plane_field->set_reference(QString::fromStdString(pending.plane_reference->owner_id));plane_field->set_active_input(input_==Input::Plane);plane_field->set_inspected(inspect_plane_);
    const bool valid_plane=pending.plane_reference&&reference_is_available(*pending.plane_reference);
    plane_field->set_missing(pending.plane_reference&&!valid_plane);
    plane_table_->setCellWidget(0,3,ui::centered_cell_widget(ui::build_reference_inspection_button(valid_plane,inspect_plane_,[this](bool on){inspect_plane_=on;refresh();notify();})));
    std::vector<PlacementReferenceBinding> bindings;for(const auto& c:pending.components)if(const auto* source=source_.find_occurrence(c.occurrence_id))for(const auto& r:source->placement_references)if(r.mate_type!=MateKind::GearTeeth)bindings.push_back({c.occurrence_id,r.id});
    const auto retain_binding=[&](const auto& b){if(std::ranges::find(bindings,b)==bindings.end())bindings.push_back(b);};
    for(const auto& j:pending.joints){if(j.placement_reference)retain_binding(*j.placement_reference);if(j.coordinate_reference)retain_binding(*j.coordinate_reference);}
    for(const auto& b:pending.released_placement_references)retain_binding(b);
    adopted_->setHorizontalHeaderLabels({tr("Assembly placement constraint"),tr("Use in mechanism"),{}});rows(adopted_,int(bindings.size()));
    for(int row=0;row<int(bindings.size());++row) {
        const auto b=bindings[row];const auto* source=source_.find_placement_reference(b);
        adopted_->setItem(row,0,new QTableWidgetItem(source?reference_label(source->component_reference)+" → "+reference_label(source->target_reference):tr("Missing assembly placement constraint")));
        auto* choice=new QComboBox(this);choice->addItem(source?tr("Keep construction constraint"):tr("Remove unresolved connection"),0);
        if(source&&!source->lower_limit&&!source->upper_limit&&source->offset==0) {
            if((!spatial&&source->mate_type==MateKind::PointCoincident&&!assembly::point_support_pair(source->component_reference.kind,source->target_reference.kind))||source->mate_type==MateKind::AxisCoincident)choice->addItem(tr("Revolute joint"),1);
            if(source->mate_type==MateKind::AxisCoincident)choice->addItem(tr("Sliding joint"),2);
        }
        if(source&&!source->lower_limit&&!source->upper_limit)choice->addItem(tr("Release for this mechanism"),3);
        int policy=std::ranges::find(pending.released_placement_references,b)!=pending.released_placement_references.end()?3:0;
        if(const auto it=std::ranges::find_if(pending.joints,[&](const auto& j){return j.placement_reference==b;});it!=pending.joints.end())policy=it->kind==MechanismJointKind::Revolute?1:2;
        if(std::ranges::any_of(pending.joints,[&](const auto& j){return j.coordinate_reference==b;})) {choice->addItem(tr("Construction coordinate"),4);policy=4;choice->setEnabled(false);}
        if(choice->findData(policy)<0)choice->addItem(tr("Unresolved connection"),policy);
        choice->setCurrentIndex(choice->findData(policy));choice->setProperty("rowId",QString::fromStdString(b.row_id));adopted_->setCellWidget(row,1,choice);
        if(source&&(source->lower_limit||source->upper_limit))choice->setToolTip(tr("The motion coordinate retains its Assembly limits."));
        connect(choice,&QComboBox::currentIndexChanged,this,[this,choice,b]{set_row_policy(b,choice->currentData().toInt());});
    }
    {QSignalBlocker a(joint_),b(drive_);joint_->clear();drive_->clear();drive_->addItem(tr("Select a driven joint"),QString{});
        for(const auto& j:pending.joints){const auto name=QString::fromStdString(j.name.empty()?j.id:j.name);joint_->addItem(name,QString::fromStdString(j.id));if(j.kind!=MechanismJointKind::Fixed)drive_->addItem(name,QString::fromStdString(j.id));}
        if(selected_joint_.empty()&&!pending.joints.empty())selected_joint_=pending.joints.front().id;joint_->setCurrentIndex(joint_->findData(QString::fromStdString(selected_joint_)));
        drive_->setCurrentIndex(std::max(0,drive_->findData(QString::fromStdString(pending.driven_joint_id))));}
    refresh_joint();
    refresh_motor();
    refresh_couplings();
    refresh_flexibility();
    refresh_command();
}
void MechanismDefinitionDialog::refresh_command() {
    if(!command_)return;
    for(auto* control:overview_controls_)control->hide();
    if(*command_==AuthoringCommand::GearPair) {
        set_internal_title(tr("Gear pair"));joint_->hide();
        for(auto* control:joint_controls_)control->hide();
        members_->show();members_->setColumnWidth(4,195);members_->setColumnWidth(5,100);
        refresh_gears();set_initial_size({660,252});return;
    }
    if(*command_==AuthoringCommand::Follower) {
        set_internal_title(tr("Point on path"));members_->hide();joint_->hide();
        for(auto* control:joint_controls_)control->hide();
        findChild<QWidget*>("mechanismFollower")->show();
        return;
    }
    if(*command_==AuthoringCommand::Motor) {
        set_internal_title(tr("Motor properties"));members_->hide();joint_->hide();
        for(auto* control:joint_controls_)control->hide();
        for(auto* control:motor_controls_)control->show();
        return;
    }
    const bool ground=*command_==AuthoringCommand::Ground;
    const bool movable=!ground&&*command_!=AuthoringCommand::Fixed;
    set_internal_title(ground?tr("Fix to Assembly"):*command_==AuthoringCommand::Fixed?tr("Fix parts together"):
        *command_==AuthoringCommand::Revolute?tr("Add revolute joint"):tr("Add sliding joint"));
    for(auto* control:joint_controls_)control->setVisible(movable||(!ground&&control==supports_));
    members_->setVisible(ground);joint_->setVisible(command_joints_.size()>1);
    // Batch rigid connections can be reviewed one by one without exposing or
    // changing unrelated joints in the mechanism.
    if(command_joints_.size()>1) {
        QSignalBlocker block(joint_);joint_->clear();
        for(const auto& id:command_joints_)if(const auto found=std::ranges::find(pending.joints,id,&MechanismJoint::id);found!=pending.joints.end()) {
            const auto label=found->references?reference_label(found->references->first)+" → "+reference_label(found->references->second):QString::fromStdString(found->name);
            joint_->addItem(label,QString::fromStdString(id));
        }
        joint_->setCurrentIndex(joint_->findData(QString::fromStdString(selected_joint_)));
    }
    if(ground) {
        members_->setColumnHidden(4,true);members_->setColumnHidden(5,true);rows(members_,1);
        members_->setItem(0,0,new QTableWidgetItem("1"));
        auto* arrow=ui::build_reference_row_indicator([this]{arm(Input::Member);});ui::set_reference_row_populated(arrow,false);
        members_->setCellWidget(0,1,arrow);
        auto* field=new ui::ReferenceCellItem;members_->setItem(0,2,field);
        field->setText(ground_target_.empty()?tr("Vyberte…"):member_label(ground_target_));
        if(!ground_target_.empty())field->set_reference(QString::fromStdString(ground_target_));
        field->set_active_input(input_==Input::Member);field->set_inspected(inspected_members_.contains(ground_target_));
        members_->setCellWidget(0,3,ui::centered_cell_widget(ui::build_reference_inspection_button(!ground_target_.empty(),inspected_members_.contains(ground_target_),[this](bool on){
            inspected_members_.clear();if(on)inspected_members_.insert(ground_target_);refresh();notify();
        })));
    }
    set_initial_size({600,ground?210:movable?340:260});
}
#include "mechanism_flexibility_definition.inc"
int MechanismDefinitionDialog::guide_row(const std::string& occurrence,const std::string& owner,const std::string& key) const {
    if(input_!=Input::Guide||occurrence!=guide_occurrence_)return -1;
    const auto it=guide_rows_.find({owner,kernel::is_placement_route_member(key)?kernel::placement_route_key(key):key});
    return it==guide_rows_.end()?-1:it->second;
}
void MechanismDefinitionDialog::select_guide(int row,const std::string& key) {
    auto* box=findChild<QComboBox*>("followerPath");
    if(input_!=Input::Guide||row<=0||row>=box->count())return;
    if(!box->itemData(row,Qt::UserRole+1).toString().isEmpty()) {
        const auto route=kernel::is_placement_route_member(key)?kernel::placement_route_key(key):key;
        box->setItemData(row,QString::fromStdString(route),Qt::UserRole+1);
        if(row==box->currentIndex()&&pending.follower) {
            pending.follower->sketch_entity_id=route;notify();return;
        }
    }
    box->setCurrentIndex(row);
}
// Resolve only the chosen immediate Part. Opening an unrelated joint must
// never scan the native history of every occurrence in a large assembly.
void MechanismDefinitionDialog::refresh_follower(bool points,bool restore) {
    auto* box=findChild<QComboBox*>(points?"followerPoint":"followerPath");
    const auto id=findChild<QComboBox*>(points?"followerPointSource":"followerPathSource")->currentData().toString().toStdString();
    if(!points) {guide_occurrence_=id;guide_rows_.clear();}
    const auto* part=!id.empty()&&pitch_source_?pitch_source_(id):nullptr;
    const auto* occurrence=id.empty()?nullptr:source_.find_occurrence(id);
    const auto* saved=restore&&pending.follower?&*pending.follower:nullptr;
    const QSignalBlocker block(box);
    box->clear();
    box->addItem(points?tr("No follower"):tr("Select a sketch curve or 3D curve"));
    const auto add=[&](QString label,const std::string& object,const std::string& key,const std::string& member) {
        const auto row=box->count();
        box->addItem(label,QString::fromStdString(object));
        box->setItemData(row,QString::fromStdString(key),Qt::UserRole+1);
        box->setItemData(row,QString::fromStdString(member),Qt::UserRole+2);
        box->setItemData(row,QString::fromStdString(part?part->document_id:std::string{}),Qt::UserRole+3);
        if(saved&&(points?saved->point_id==object:saved->curve_id==object&&saved->sketch_entity_id==key))
            box->setCurrentIndex(row);
    };
    const auto suggested=[&](const auto& refs) {
        std::string member;
        for(const auto& ref:refs) {
            const auto path=InstancePath::decode(ref.instance_path);
            if(path.occurrence_ids.empty()||(!member.empty()&&member!=path.occurrence_ids.front()))return std::string{};
            member=path.occurrence_ids.front();
        }
        return member;
    };
    if(id.empty()||(part&&occurrence&&part->document_id==occurrence->source_document_id&&
            (!saved||part->document_id==(points?saved->point_document_id:saved->path_document_id)))) {
        for(const auto& item:part?part->constructions:source_.constructions) {
            if(item.suppressed||!item.reference_valid)continue;
            if(points&&item.kind==document::ConstructionKind::Point&&(part||mechanism_contains_point(pending,item)))
                add(QString::fromStdString(item.name),item.id,{},part?id:*mechanism_point_occurrence(item));
            if(!points&&item.kind==document::ConstructionKind::Curve3D) {
                guide_rows_[{item.entity_id,kernel::placement_route_key("curve:segment:")}]=box->count();
                add(QString::fromStdString(item.name),item.id,{},part?id:suggested(item.references));
            }
        }
        if(points&&part)for(const auto& item:part->history)
            if(item.feature_kind==document::FeatureKind::Feature&&item.feature.type==document::FeatureType::Point&&
                    !item.suppressed&&item.placement.reference_valid)
                add(QString::fromStdString(item.name),item.id,{},id);
        if(!points)for(const auto& sketch:part?part->sketches:source_.sketches) {
            const auto* owner=part?part->find_container(sketch.owner_container_id):source_.find_sketch_container(sketch.owner_container_id);
            if(sketch.suppressed||!owner||owner->suppressed||!owner->placement.reference_valid)continue;
            kernel::ViewerReferenceGeometry geometry;
            try {geometry=sketch.placement_reference_geometry();}catch(const std::exception&){continue;}
            std::set<std::string> seen;
            int number=0;
            for(const auto& edge:geometry.edges) {
                const auto& member=edge.reference.semantic_key;
                if(!kernel::is_placement_route_member(member)||seen.contains(member))continue;
                auto key=kernel::placement_route_key(member);
                const auto pieces=kernel::placement_route_pieces(geometry.edges,sketch.id,key,{});
                if(pieces.empty())continue;
                for(const auto& piece:pieces) {
                    auto name=piece.edge->reference.semantic_key;
                    if(name.starts_with(kernel::placement_evaluated_prefix))name.erase(0,kernel::placement_evaluated_prefix.size());
                    seen.insert(name);
                    guide_rows_[{sketch.id,kernel::placement_route_key(name)}]=box->count();
                    if(saved&&saved->curve_id==sketch.id&&saved->sketch_entity_id==kernel::placement_route_key(name))
                        key=saved->sketch_entity_id;
                }
                add(QString::fromStdString(sketch.name)+" / "+tr("Celá dráha")+" "+QString::number(++number),
                    sketch.id,key,part?id:suggested(owner->placement.references));
            }
        }
    }
    if(saved&&!box->currentIndex()) {
        box->addItem(tr("Unresolved connection"),QString::fromStdString(points?saved->point_id:saved->curve_id));
        box->setCurrentIndex(box->count()-1);
        box->setItemData(box->currentIndex(),QString::fromStdString(points?"":saved->sketch_entity_id),Qt::UserRole+1);
    }
}
void MechanismDefinitionDialog::set_pitch_source(PitchSource provider) {
    pitch_source_=std::move(provider);
    if(pending.follower) {
        if(!pending.follower->point_document_id.empty())refresh_follower(true,true);
        if(!pending.follower->path_document_id.empty())refresh_follower(false,true);
    }
    if(std::ranges::any_of(pending.couplings,[](const auto& c){return c.pitch_transmission.has_value();}))
        refresh_couplings();
}

#include "mechanism_gear_pair.inc"
QString MechanismDefinitionDialog::pitch_ratio(const MechanismCoupling& coupling,double& ratio,MechanismCoupling* inferred) const {
    const auto& pitch=*coupling.pitch_transmission;
    if(!inferred&&(coupling.first_joint.empty()||coupling.second_joint.empty()||coupling.first_joint==coupling.second_joint))
        return tr("Select two different revolute joints.");
    std::array<document::NativePitchCircle,2> circles;
    for(int side=0;side<2;++side) {
        const auto& support=side?pitch.second:pitch.first;
        if(!support.reference.valid()||!pitch_source_)return tr("Select both pitch circles.");
        const auto id=InstancePath::decode(support.reference.instance_path.get());
        const auto* part=id.occurrence_ids.size()==1?pitch_source_(id.occurrence_ids.front()):nullptr;
        if(!part||part->document_id!=support.source_document_id)return tr("Unresolved connection");
        auto resolved=resolve_occurrence_pitch_circle(source_,*part,support.reference);
        if(!resolved.value)return tr("Unresolved connection");
        circles[side]=std::move(resolved.value->circle);
    }
    const auto geometry=inspect_pitch_transmission(pitch.kind,circles[0],circles[1]);
    if(pitch.kind==MechanismPitchTransmissionKind::RollerChain&&geometry.issue!=PitchTransmissionIssue::None)
        return tr("Check chain size, sprocket spacing, parallel axes and pitch planes.");
    switch(geometry.issue) {
    case PitchTransmissionIssue::None:
        ratio=geometry.same_axis_rate_ratio;
        if(pitch.kind==MechanismPitchTransmissionKind::ParallelGears) {
            const auto match=match_gear_joints(source_,pending,pitch,circles);
            if(!match||(!inferred&&(match->first!=coupling.first_joint||match->second!=coupling.second_joint)))
                return tr("Check the two revolute joints and their common carrier.");
            if(inferred){inferred->first_joint=match->first;inferred->second_joint=match->second;}
            if(match->reverse_relative_rate)ratio=-ratio;
        }
        return {};
    case PitchTransmissionIssue::NonparallelAxes:return tr("The wheel axes must be parallel.");
    case PitchTransmissionIssue::NoncoplanarGrooves:return tr("Select grooves in the same plane.");
    case PitchTransmissionIssue::ProfileMismatch:return tr("The belt profiles must match.");
    case PitchTransmissionIssue::InvalidSpacing:return tr("Check the pulley center distance.");
    default:return tr("Check the gear profiles, center distance and axial overlap.");
    }
}

QWidget* MechanismDefinitionDialog::pitch_partner(int row,bool second,QComboBox* joint) {
    const auto& pitch=*pending.couplings[row].pitch_transmission;
    const auto& support=second?pitch.second:pitch.first;
    const bool chain=pitch.kind==MechanismPitchTransmissionKind::RollerChain;
    const bool gear=chain||pitch.kind==MechanismPitchTransmissionKind::ParallelGears;
    auto* box=new QWidget(couplings_);
    auto* layout=new QVBoxLayout(box);layout->setContentsMargins(0,0,0,0);layout->setSpacing(1);layout->addWidget(joint);
    auto* member=new QComboBox(box);member->setObjectName("pitchMember");layout->addWidget(member);
    member->addItem(tr("Component"),QString{});
    // Append grounded gears after the ordinary choices to preserve existing row order.
    for(bool fixed:{false,true})for(const auto& item:pending.components) {
        if(item.grounded!=fixed||(fixed&&pitch.kind!=MechanismPitchTransmissionKind::ParallelGears))continue;
        const auto* part=source_.find_occurrence(item.occurrence_id);
        if(part&&part->source_kind==ComponentSourceKind::Part&&!part->derived_copy&&!source_.owns_component_result(item.occurrence_id))
            member->addItem(member_label(item.occurrence_id),QString::fromStdString(InstancePath{{item.occurrence_id}}.encoded()));
    }
    const auto selected=QString::fromStdString(support.reference.instance_path.get());
    if(member->findData(selected)<0)member->addItem(tr("Unresolved connection"),selected);
    member->setCurrentIndex(member->findData(selected));
    connect(member,&QComboBox::currentIndexChanged,this,[this,row,second,member]{
        auto& current=*pending.couplings[row].pitch_transmission;
        auto& target=second?current.second:current.first;
        target={};target.reference.instance_path=member->currentData().toString().toStdString();
        status_->clear();refresh_couplings();notify();
    });
    auto* feature=new QComboBox(box);feature->setObjectName("pitchFeature");layout->addWidget(feature);
    feature->addItem(gear?tr("Pitch circle"):tr("Pulley groove"));
    std::vector<MechanismPitchSupport> choices(1);
    choices.front().reference.instance_path=support.reference.instance_path;
    if(!selected.isEmpty()&&pitch_source_) {
        const auto path=InstancePath::decode(support.reference.instance_path.get());
        if(const auto* part=pitch_source_(path.occurrence_ids.front())) {
            for(const auto& owner:part->history) {
                if(owner.suppressed||owner.feature_kind!=(gear?document::FeatureKind::MechGear:document::FeatureKind::MechVPulley))continue;
                if(chain&&owner.mech_gear.kind!=document::gear_geometry::Kind::Sprocket)continue;
                if(gear&&!chain&&owner.mech_gear.kind!=document::gear_geometry::Kind::External&&
                    owner.mech_gear.kind!=document::gear_geometry::Kind::Internal)continue;
                for(unsigned i=0;i<(gear?1u:owner.mech_v_pulley.grooves);++i) {
                    const auto key=gear?std::string(document::gear_pitch_centerline_key):"centerline:from:v-pulley:groove:"+std::to_string(i);
                    choices.push_back({part->document_id,{owner.id,key,path.encoded()}});
                    auto name=QString::fromStdString(owner.name);
                    if(!gear)name+=QStringLiteral(" / %1").arg(i+1);
                    feature->addItem(name);
                    if(support==choices.back())feature->setCurrentIndex(feature->count()-1);
                }
            }
        }
    }
    if(!feature->currentIndex()&&support.reference.valid()) {
        choices.push_back(support);feature->addItem(tr("Unresolved connection"));feature->setCurrentIndex(feature->count()-1);
    }
    feature->setEnabled(!selected.isEmpty());
    connect(feature,&QComboBox::currentIndexChanged,this,[this,row,second,choices=std::move(choices)](int index){
        if(index<0)return;
        auto& current=*pending.couplings[row].pitch_transmission;
        (second?current.second:current.first)=choices.at(index);
        if(current.kind==MechanismPitchTransmissionKind::ParallelGears) {
            auto& c=pending.couplings[row];double ratio{};
            (void)pitch_ratio(c,ratio,&c);
        }
        status_->clear();refresh_couplings();notify();
    });
    return box;
}
void MechanismDefinitionDialog::refresh_couplings() {
    const bool spatial=pending.kinematics==MechanismKinematics::Spatial;
    findChild<QPushButton*>("addRotationCoupling")->setEnabled(spatial);findChild<QPushButton*>("addScrewCoupling")->setEnabled(spatial);
    findChild<QWidget*>("mechanismFollower")->setVisible(spatial&&!command_);
    couplings_->setVisible(spatial&&!pending.couplings.empty());
    couplings_->setHorizontalHeaderLabels({tr("Motion coupling"),tr("First joint"),tr("Second joint"),tr("Ratio / lead"),tr("Handedness"),{}});rows(couplings_,int(pending.couplings.size()),3);
    for(int row=0;row<int(pending.couplings.size());++row) {
        const auto& c=pending.couplings[row];const bool screw=c.kind==MechanismCouplingKind::Screw;
        if(screw)couplings_->setItem(row,0,new QTableWidgetItem(tr("Screw coupling")));
        else {
            auto* type=new QComboBox(this);type->setObjectName("rotationCouplingKind");
            type->addItems({tr("Rotation ratio"),tr("Gear pair"),tr("Open V-belt"),tr("Crossed V-belt"),tr("Roller chain")});
            type->setCurrentIndex(c.pitch_transmission?1+int(c.pitch_transmission->kind):0);
            couplings_->setCellWidget(row,0,type);
            connect(type,&QComboBox::currentIndexChanged,this,[this,row](int index){
                auto& item=pending.couplings[row];
                if(index==0)item.pitch_transmission.reset();
                else {
                    const auto kind=MechanismPitchTransmissionKind(index-1);
                    const auto belt=[](auto k){return k==MechanismPitchTransmissionKind::OpenVBelt||k==MechanismPitchTransmissionKind::CrossedVBelt;};
                    if(!item.pitch_transmission||!(belt(item.pitch_transmission->kind)&&belt(kind)))
                        item.pitch_transmission.emplace();
                    item.pitch_transmission->kind=kind;
                }
                status_->clear();refresh_couplings();notify();
            });
        }
        if(c.pitch_transmission)couplings_->setRowHeight(row,98);
        for(int side=0;side<2;++side) {
            auto* choice=new QComboBox(this);choice->addItem(tr("Vyberte…"),QString{});
            for(const auto& joint:pending.joints)if(joint.kind==(screw&&side?MechanismJointKind::Prismatic:MechanismJointKind::Revolute))
                choice->addItem(QString::fromStdString(joint.name.empty()?joint.id:joint.name),QString::fromStdString(joint.id));
            const auto& id=side?c.second_joint:c.first_joint;
            if(!id.empty()&&choice->findData(QString::fromStdString(id))<0)choice->addItem(tr("Unresolved connection"),QString::fromStdString(id));
            choice->setCurrentIndex(std::max(0,choice->findData(QString::fromStdString(id))));couplings_->setCellWidget(row,side+1,c.pitch_transmission?pitch_partner(row,side!=0,choice):choice);
            connect(choice,&QComboBox::currentIndexChanged,this,[this,row,side,choice]{(side?pending.couplings[row].second_joint:pending.couplings[row].first_joint)=choice->currentData().toString().toStdString();
                if(pending.couplings[row].pitch_transmission){status_->clear();refresh_couplings();notify();}});
        }
        if(c.pitch_transmission) {
            double ratio{};const auto error=pitch_ratio(c,ratio);
            auto* value=new QLabel(error.isEmpty()?QLocale().toString(ratio,'g',9):QStringLiteral("—"),this);
            value->setObjectName("pitchRatio");value->setAlignment(Qt::AlignCenter);
            value->setToolTip(error.isEmpty()?tr("Speed ratio for equally oriented axes. Joint directions are resolved when preparing motion."):error);
            couplings_->setCellWidget(row,3,value);
        } else {
        auto* value=new ui::UnitDoubleSpinBox(screw?ui::InputQuantity::Length:ui::InputQuantity::Scalar,this);
        value->set_display_decimals(8);value->setRange(screw?1e-8:-1e9,1e9);value->setValue(c.value);
        value->setToolTip(screw?tr("Lead per revolution; a multi-start thread uses pitch multiplied by starts."):tr("Signed angular rate of the second joint divided by the first."));
        couplings_->setCellWidget(row,3,value);connect(value,&QDoubleSpinBox::valueChanged,this,[this,row](double v){pending.couplings[row].value=v;});
        auto* hand=new QComboBox(this);hand->addItem(tr("Right-handed"),1);hand->addItem(tr("Left-handed"),-1);hand->setCurrentIndex(c.handedness==1?0:1);hand->setEnabled(screw);
        couplings_->setCellWidget(row,4,hand);connect(hand,&QComboBox::currentIndexChanged,this,[this,row,hand]{pending.couplings[row].handedness=hand->currentData().toInt();});
        }
        auto* remove=ui::build_reference_row_indicator([this,row]{pending.couplings.erase(pending.couplings.begin()+row);refresh_couplings();notify();});
        ui::set_reference_row_populated(remove,true);remove->setToolTip(tr("Remove this motion coupling."));couplings_->setCellWidget(row,5,remove);
    }
    const auto count=std::ranges::count_if(pending.couplings,[](const auto& c){return c.pitch_transmission.has_value();});
    if(count)couplings_->setFixedHeight(couplings_->horizontalHeader()->height()+4+std::min(196,int(pending.couplings.size()*32+count*66)));
}
void MechanismDefinitionDialog::refresh_joint() {
    const auto* j=selected_joint();supports_->setHorizontalHeaderLabels({"#",{},command_==AuthoringCommand::Fixed?tr("Component"):tr("Joint support"),{}});rows(supports_,j?2:0);
    std::optional<MechanismReferencePair> pair=j?j->references:std::nullopt;
    if(j&&j->placement_reference)if(const auto* r=source_.find_placement_reference(*j->placement_reference))pair={{r->component_reference,r->target_reference}};
    {QSignalBlocker block(coordinate_);coordinate_->clear();coordinate_->addItem(tr("Independent coordinate"),QVariantMap{});
        coordinate_->setEnabled(j&&j->kind!=MechanismJointKind::Fixed&&pending.kinematics==MechanismKinematics::Spatial);
        std::set<std::string> partners;
        if(pair)for(const auto* support:{&pair->first,&pair->second})if(!support->instance_path.occurrence_ids.empty())partners.insert(support->instance_path.occurrence_ids.front());
        if(j)for(const auto& id:partners) {
            if(std::ranges::any_of(pending.components,[&](const auto& member){return member.occurrence_id==id&&member.grounded;}))continue;
            if(const auto* part=source_.find_occurrence(id))for(const auto& row:part->placement_references) {
                const PlacementReferenceBinding binding{id,row.id};
                if(row.offset_locked||row.mate_type!=(j->kind==MechanismJointKind::Revolute?MateKind::PlaneAngle:MateKind::PlaneCoincident)||
                    std::ranges::any_of(pending.joints,[&](const auto& other){return other.id!=j->id&&other.coordinate_reference==binding;}))continue;
                coordinate_->addItem(reference_label(row.component_reference)+" → "+reference_label(row.target_reference),QVariantMap{{"occurrence",QString::fromStdString(id)},{"row",QString::fromStdString(row.id)}});
                if(j->coordinate_reference==binding)coordinate_->setCurrentIndex(coordinate_->count()-1);
            }
        }
        if(j&&j->coordinate_reference&&coordinate_->currentIndex()==0) {
            const auto& b=*j->coordinate_reference;coordinate_->addItem(tr("Missing assembly placement constraint"),QVariantMap{{"occurrence",QString::fromStdString(b.occurrence_id)},{"row",QString::fromStdString(b.row_id)}});coordinate_->setCurrentIndex(coordinate_->count()-1);
        }
    }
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
    const auto* inherited=j&&j->coordinate_reference?source_.find_placement_reference(*j->coordinate_reference):nullptr;
    const bool editable=j&&j->kind!=MechanismJointKind::Fixed&&!j->coordinate_reference;
    lower_enabled_->setEnabled(editable);upper_enabled_->setEnabled(editable);
    lower_enabled_->setChecked(inherited?inherited->lower_limit.has_value():j&&j->lower);upper_enabled_->setChecked(inherited?inherited->upper_limit.has_value():j&&j->upper);
    lower_->setValue(inherited?inherited->lower_limit.value_or(0):j?j->lower.value_or(0)*factor:0);upper_->setValue(inherited?inherited->upper_limit.value_or(0):j?j->upper.value_or(0)*factor:0);
    lower_->setEnabled(editable&&j->lower.has_value());upper_->setEnabled(editable&&j->upper.has_value());
    findChild<QPushButton*>("removeMechanismJoint")->setEnabled(j);
}
void MechanismDefinitionDialog::refresh_motor() {
    const auto joint=std::ranges::find(pending.joints,pending.driven_joint_id,&MechanismJoint::id);
    const bool supported=joint!=pending.joints.end()&&(joint->kind==MechanismJointKind::Revolute||joint->kind==MechanismJointKind::Prismatic);
    const bool angular=joint==pending.joints.end()||joint->kind==MechanismJointKind::Revolute;
    const QSignalBlocker blocked(motor_speed_);
    motor_speed_->set_quantity(angular?ui::InputQuantity::Angle:ui::InputQuantity::Length);
    motor_speed_->setSuffix(motor_speed_->suffix()+QStringLiteral("/s"));
    motor_speed_->setValue(pending.drive_speed*(angular?degrees:1.));motor_speed_->setEnabled(supported);
}
bool MechanismDefinitionDialog::submit() {
    if(command_==AuthoringCommand::GearPair) {
        auto candidate=gear_pair_;bool replace=false;
        const auto error=gear_candidate(candidate,replace);
        if(!error.isEmpty()){status_->setText(error);return false;}
        auto next=pending;
        auto found=std::ranges::find(next.couplings,candidate.id,&MechanismCoupling::id);
        if(found==next.couplings.end())next.couplings.push_back(candidate);
        else *found=candidate;
        try {if(next!=pending)commit_(next);pending=std::move(next);return true;}
        catch(const std::exception&){status_->setText(tr("The mechanism definition is incomplete or inconsistent."));return false;}
    }
    if(pending.follower&&(!command_||command_==AuthoringCommand::Follower)) {
        const auto* point=findChild<QComboBox*>("followerPoint");
        const auto* path=findChild<QComboBox*>("followerPath");
        const auto member=point->currentData(Qt::UserRole+2).toString().toStdString();
        const auto& carrier=pending.follower->carrier_id;
        if(pending.follower->contact!=FollowerContact::Point&&carrier.empty()) {
            status_->setText(tr("Select a closed planar profile on a carrier. Place the follower in contact before preparing motion."));return false;
        }
        if(member.empty()||!path->currentData(Qt::UserRole+3).isValid()||member==carrier||
                std::ranges::none_of(pending.components,[&](const auto& c){return c.occurrence_id==member&&!c.grounded;})||
                (!carrier.empty()&&std::ranges::none_of(pending.components,[&](const auto& c){return c.occurrence_id==carrier;}))) {
            status_->setText(tr("Choose a moving point and a path on a different member or fixed in the assembly."));return false;
        }
    }
    if(command_==AuthoringCommand::Motor&&!pending.driven_joint_id.empty()) {
        const auto joint=std::ranges::find(pending.joints,pending.driven_joint_id,&MechanismJoint::id);
        if(joint==pending.joints.end()||(joint->kind!=MechanismJointKind::Revolute&&joint->kind!=MechanismJointKind::Prismatic)) {
            status_->setText(tr("Choose a revolute or sliding joint for the motor."));return false;
        }
        if(!std::isfinite(pending.drive_speed)||pending.drive_speed==0) {
            status_->setText(tr("Enter a non-zero motor speed."));return false;
        }
    }
    if(command_==AuthoringCommand::Ground&&ground_target_.empty()){status_->setText(tr("Select the component to fix to the Assembly."));return false;}
    if(pending.kinematics==MechanismKinematics::Planar&&plane_->currentIndex()==3&&!pending.plane_reference){status_->setText(tr("Select the motion plane."));return false;}
    if(QString::fromStdString(pending.name).trimmed().isEmpty()){status_->setText(tr("Specify a nonempty object name."));return false;}
    if(pending.components.empty()){status_->setText(tr("Select at least one mechanism member."));return false;}
    for(const auto& j:pending.joints)if((j.references&&(!populated(j.references->first)||!populated(j.references->second)))||(j.lower&&j.upper&&*j.lower>*j.upper)){status_->setText(tr("Complete both joint supports and check the limits."));return false;}
    for(auto& c:pending.couplings)if(c.pitch_transmission) {
        const auto error=pitch_ratio(c,c.value);
        if(!error.isEmpty()){status_->setText(error);return false;}
    }
    for(const auto& b:pending.flexibility)if(b.hose_ends&&
        (b.hose_ends->first_occurrence.empty()||b.hose_ends->last_occurrence.empty())) {
        status_->setText(tr("Select both hose fittings."));return false;
    }
    try {commit_(pending);return true;}catch(const std::exception& e){
        status_->setText(std::string_view(e.what())=="The editing context changed. Reopen mechanism properties."?
            tr("The editing context changed. Reopen mechanism properties."):tr("The mechanism definition is incomplete or inconsistent."));return false;
    }
}
}
