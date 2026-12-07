#include "manual_mechanism_dialog.hpp"
#include "resource_icon.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <algorithm>
#include <numbers>
#include <set>

namespace zima::app {
namespace {
using kernel::Vec3;
Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 scale(Vec3 a,double b){return {a.x*b,a.y*b,a.z*b};}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
QString preparation_error(assembly::MotionPreparationIssue issue) {
    using I=assembly::MotionPreparationIssue;
    switch(issue) {
    case I::MissingDefinition:return QObject::tr("The mechanism definition is no longer available.");
    case I::MissingComponent:return QObject::tr("A mechanism component is missing or unavailable.");
    case I::MissingReference:return QObject::tr("A mechanism reference is missing. Repair it before preparing motion.");
    case I::UnsupportedReference:return QObject::tr("This reference is not supported by planar motion.");
    case I::InvalidFrame:return QObject::tr("The mechanism plane or component orientation is invalid.");
    case I::InvalidGrounding:return QObject::tr("Check the fixed and moving members of the mechanism.");
    case I::UnreleasedConstraint:return QObject::tr("An Assembly constraint prevents motion. Review its use in this mechanism.");
    case I::BranchMismatch:return QObject::tr("The construction position does not match the mechanism branch.");
    case I::InvalidDefinition:return QObject::tr("The mechanism definition is incomplete or inconsistent.");
    }
    return {};
}
}
ManualMechanismDialog::ManualMechanismDialog(QWidget* owner,viewer::MeshView* view,
        const assembly::AssemblySession& session,assembly::InstancePath prefix,
        kernel::RigidTransform parent,std::function<bool()> current)
    :PropertiesSubWindow(tr("Manual mechanism control"),owner),view_(view),session_(&session),
      prefix_(std::move(prefix)),parent_(parent),current_(std::move(current)) {
    setObjectName("manualMechanismDialog");setAttribute(Qt::WA_DeleteOnClose);
    auto* label=new QLabel(tr("Mechanism"),this);content_layout()->addWidget(label);
    choice_=new QComboBox(this);choice_->setObjectName("manualMechanismChoice");
    for(const auto& item:session.document().mechanisms)
        choice_->addItem(resource_icon("mech"),QString::fromStdString(item.name.empty()?item.id:item.name),QString::fromStdString(item.id));
    content_layout()->addWidget(choice_);
    auto* actions=new QHBoxLayout;
    prepare_=new QPushButton(resource_icon("regenerate"),tr("Prepare motion"),this);prepare_->setObjectName("prepareMechanismMotion");
    reset_=new QPushButton(resource_icon("undo"),tr("Construction position"),this);reset_->setObjectName("resetMechanismMotion");
    actions->addWidget(prepare_);actions->addWidget(reset_);content_layout()->addLayout(actions);
    status_=new QLabel(this);status_->setObjectName("manualMechanismStatus");status_->setWordWrap(true);status_->setMinimumWidth(300);
    content_layout()->addWidget(status_);
    auto* explanation=new QLabel(tr("Drag the purple control in View. Motion is temporary; closing this window restores the construction position."),this);
    explanation->setWordWrap(true);content_layout()->addWidget(explanation);
    prepare_->setEnabled(choice_->count()>0);reset_->setEnabled(false);
    status_->setText(choice_->count()?tr("Choose a mechanism and press Prepare motion."):tr("No mechanism is defined in this Assembly."));
    connect(prepare_,&QPushButton::clicked,this,[this]{prepare();});
    connect(reset_,&QPushButton::clicked,this,[this]{reset();});
    connect(choice_,&QComboBox::currentIndexChanged,this,[this]{retire();status_->setText(tr("Choose a mechanism and press Prepare motion."));});
    // A published source/scene can change independently of this window. Never
    // reprepare implicitly or retain callbacks into a replaced Assembly session.
    auto* timer=new QTimer(this);timer->setInterval(150);
    connect(timer,&QTimer::timeout,this,[this]{if(motion_&&(!this->current()||!view_->rigid_motion_active()))source_changed();});timer->start();
    set_initial_size(QSize(440,340));
}
ManualMechanismDialog::~ManualMechanismDialog(){retire();}
void ManualMechanismDialog::done(int result){retire();PropertiesSubWindow::done(result);}
bool ManualMechanismDialog::current() const {
    return view_&&current_()&&(!motion_||motion_->source_current(*session_));
}
void ManualMechanismDialog::retire() {
    if(view_&&motion_) {
        // Stop callbacks before destroying their controller; cancellation may
        // publish its exact checkpoint while the native source still exists.
        view_->set_motion_control_callbacks({},{},{},{});
        view_->end_rigid_motion();
    }
    input_.reset();motion_.reset();visible_.clear();reset_->setEnabled(false);
}
void ManualMechanismDialog::source_changed() {
    retire();status_->setText(current_()?tr("The source or View changed. Prepare motion again."):
        tr("The editing context changed. Close this window and start manual control again."));
    prepare_->setEnabled(view_&&current_()&&choice_->count()>0);
}
bool ManualMechanismDialog::publish() {
    if(!current()||!view_->rigid_motion_active())return false;
    std::vector<kernel::RigidTransform> poses;poses.reserve(visible_.size());
    const auto inverse=parent_.inverse();
    for(auto i:visible_)poses.push_back(parent_*motion_->poses()[i]*inverse);
    return view_->set_rigid_motion_poses(poses);
}
void ManualMechanismDialog::prepare() {
    retire();if(!current()||choice_->currentIndex()<0){source_changed();return;}
    try {
        motion_=std::make_unique<assembly::PreparedPlanarMotion>(*session_,choice_->currentData().toString().toStdString());
        const auto& definition=motion_->definition();const auto& drive=definition.joints[definition.driven_joint];
        if(!definition.bodies[drive.first.body].grounded&&!definition.bodies[drive.second.body].grounded) {
            retire();status_->setText(tr("Manual control currently requires a drive with one fixed support."));return;
        }
        input_=std::make_unique<assembly::PlanarMotionInput>(*session_,*motion_,parent_);
        std::vector<std::string> paths;
        const auto& mesh=view_->mesh();
        // Index visible native paths once, rather than scan every triangle for
        // every member. A subassembly prefix covers its visible descendants.
        std::set<std::string,std::less<>> visible_paths;
        for(const auto& r:mesh.triangle_references)visible_paths.insert(r.instance_path);
        for(const auto& e:mesh.edges)if(!e.overlay&&!e.construction&&!e.points.empty())visible_paths.insert(e.reference.instance_path);
        for(const auto& image:mesh.images)if(!image.surface_vertices.empty())visible_paths.insert(image.reference.instance_path);
        for(std::size_t i=0;i<motion_->poses().size();++i) {
            const auto path=prefix_.child(motion_->poses()[i].occurrence_id).encoded();
            const auto found=visible_paths.lower_bound(path);
            if(found!=visible_paths.end()&&found->starts_with(path)){visible_.push_back(i);paths.push_back(path);}
        }
        // Scale only the interaction guide, never the mathematical model.
        double min_x=0,max_x=0,min_y=0,max_y=0;bool first=true;
        for(const auto& joint:motion_->definition().joints)for(const auto anchor:{joint.first,joint.second}) {
            const auto p=motion_->planar_poses()[anchor.body].point(anchor.local);
            if(first){min_x=max_x=p[0];min_y=max_y=p[1];first=false;}
            min_x=std::min(min_x,p[0]);max_x=std::max(max_x,p[0]);min_y=std::min(min_y,p[1]);max_y=std::max(max_y,p[1]);
        }
        radius_=std::max(1e-6,.15*std::hypot(max_x-min_x,max_y-min_y));
        if(!view_->begin_rigid_motion(std::move(paths))||!publish()) {
            retire();status_->setText(tr("Motion cannot be displayed in the current View. Show the mechanism components and leave other editing commands."));return;
        }
        install_controls();reset_->setEnabled(true);
        status_->setText(tr("Ready. Drag the purple control in View."));
    }catch(const assembly::MotionPreparationError& e) {
        retire();status_->setText(preparation_error(e.issue)+(e.identity.empty()?QString{}:QStringLiteral("\n")+QString::fromStdString(e.identity)));
    }catch(const std::exception&) {
        retire();status_->setText(tr("The mechanism could not be prepared. Check its definition and references."));
    }
}
void ManualMechanismDialog::reset() {
    if(!current()||!motion_||!view_->rigid_motion_active()){source_changed();return;}
    view_->set_motion_control_callbacks({},{},{},{});motion_->reset();
    if(!publish()){source_changed();return;}
    install_controls();status_->setText(tr("Ready. Drag the purple control in View."));
}
void ManualMechanismDialog::install_controls() {
    view_->set_motion_control_callbacks([this]()->std::optional<viewer::MotionControl> {
        if(!current())return {};
        const auto h=input_->handle(radius_);if(!h)return {};
        viewer::MotionControl control;control.grip=h->position;
        if(h->angular) {
            control.guides.push_back({h->center,h->position});const auto side=cross(h->normal,h->direction);
            for(int i=0;i<64;++i) {
                const auto point=[&](int n){const double a=2*std::numbers::pi*n/64;
                    return add(h->center,add(scale(h->direction,radius_*std::cos(a)),scale(side,radius_*std::sin(a))));};
                control.guides.push_back({point(i),point(i+1)});
            }
        }else control.guides.push_back({add(h->position,scale(h->direction,-radius_)),add(h->position,scale(h->direction,radius_))});
        return control;
    },[this](auto o,auto d){return current()&&input_->begin(o,d,radius_,radius_*1e-6);},
    [this](auto o,auto d){
        if(!current())return;
        const auto result=input_->move(o,d);static_cast<void>(publish());
        using S=assembly::MotionInputStatus;
        if(result.status==S::AtLimit)status_->setText(tr("The drive limit has been reached."));
        else if(result.status==S::Rejected)status_->setText(tr("This position is not reachable. The last valid position is retained."));
        else if(result.status==S::InvalidRay)status_->setText(tr("Change the viewing direction to move this control."));
        else status_->setText(tr("Ready. Drag the purple control in View."));
    },[this](bool cancel){if(current()&&input_&&input_->active()){static_cast<void>(input_->finish(cancel));static_cast<void>(publish());}});
}
}
