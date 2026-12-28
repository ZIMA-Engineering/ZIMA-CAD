#include "mechanism_motion_controller.hpp"
#include <zima/mechanisms/hose.hpp>
#include <zima/assembly/motion_program.hpp>
#include "mechanism_point_attachment.hpp"
#include "mechanism_flexibility_scene.hpp"
#include "resource_icon.hpp"
#include "motion_control_presentation.hpp"
#include <zima/workspace/mechanism_part_sources.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QTimer>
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
    case I::UnsupportedReference:return QObject::tr("This reference is not supported by this mechanism.");
    case I::InvalidFrame:return QObject::tr("The mechanism frame or component orientation is invalid.");
    case I::InvalidGrounding:return QObject::tr("Check the fixed and moving members of the mechanism.");
    case I::UnreleasedConstraint:return QObject::tr("An Assembly constraint prevents motion. Review its use in this mechanism.");
    case I::BranchMismatch:return QObject::tr("The construction position does not match the mechanism branch.");
    case I::InvalidDefinition:return QObject::tr("The mechanism definition is incomplete or inconsistent.");
    }
    return {};
}
}
MechanismMotionController::MechanismMotionController(QObject* owner,viewer::MeshView* view,
        const assembly::AssemblySession& session,assembly::InstancePath prefix,
        kernel::RigidTransform parent,std::string mechanism,std::function<bool()> current,
        std::function<void(const QString&)> feedback)
    :QObject(owner),view_(view),session_(&session),prefix_(std::move(prefix)),parent_(parent),
      current_(std::move(current)),feedback_(std::move(feedback)),mechanism_id_(std::move(mechanism)) {
    setObjectName("mechanismMotionController");
    auto* timer=new QTimer(this);timer->setInterval(150);
    connect(timer,&QTimer::timeout,this,[this]{
        if(has_motion()&&(!this->current()||!view_->rigid_motion_active()||(sources_&&!sources_->current(true))))source_changed();
        else if(inspection_published_&&!this->current())retire();
    });timer->start();
    motor_timer_=new QTimer(this);motor_timer_->setTimerType(Qt::PreciseTimer);motor_timer_->setInterval(16);
    connect(motor_timer_,&QTimer::timeout,this,[this]{
        if(playback_tick_) {playback_tick_(double(motor_clock_.nsecsElapsed())*1e-9);return;}
        if(program_running())static_cast<void>(advance_program(program_resume_time_+double(motor_clock_.nsecsElapsed())*1e-9));
        else if(motor_running_)static_cast<void>(advance_motor(double(motor_clock_.nsecsElapsed())*1e-9));
    });
}
MechanismMotionController::~MechanismMotionController(){retire();}
MechanismMotionController* MechanismMotionController::find(QObject* owner) {
    return dynamic_cast<MechanismMotionController*>(owner->findChild<QObject*>("mechanismMotionController",Qt::FindDirectChildrenOnly));
}
bool MechanismMotionController::active() const {return has_motion()&&current()&&view_->rigid_motion_active();}
std::optional<double> MechanismMotionController::joint_coordinate(const std::string& id) const {
    if(!active())return {};
    const auto coordinate=[&](const auto& motion)->std::optional<double> {
        const auto& joints=motion.definition().joints;
        const auto found=std::ranges::find(joints,id,[](const auto& joint){return joint.id;});
        if(found==joints.end())return {};
        return motion.coordinate(std::size_t(found-joints.begin()));
    };
    return spatial_?coordinate(*spatial_):coordinate(*motion_);
}
void MechanismMotionController::set_status(const QString& text) {status_=text;if(feedback_)feedback_(text);}
bool MechanismMotionController::current() const {
    return view_&&current_()&&(!sources_||sources_->current())&&(!motion_||motion_->source_current(*session_))&&(!spatial_||spatial_->source_current(*session_))&&
        (!publication_||view_->base_mesh_revision()==publication_);
}
void MechanismMotionController::retire() {
    trace_.clear();trace_pose_.reset();
    stop_motor();
    if(view_&&std::ranges::any_of(view_->transient_screen_icons(),[&](const auto& icon){return icon.reference.owner_id==mechanism_id_;}))
        view_->set_transient_screen_icons({});
    if(view_&&inspection_published_&&std::ranges::any_of(view_->transient_edges(),[&](const auto& edge){return edge.reference.owner_id==mechanism_id_;}))
        view_->set_transient_edges({});
    inspection_published_=false;
    grips_.clear();joint_controls_.clear();selected_grip_.reset();show_lever_=false;
    if(view_&&has_motion()) {
        // Stop callbacks before destroying their controller; cancellation may
        // publish its exact checkpoint while the native source still exists.
        view_->set_motion_control_callbacks({},{},{},{});
        view_->end_rigid_motion();
        view_->set_transient_edges({});
        if(flexibility_scene_&&publication_&&view_->base_mesh_revision()==publication_)view_->set_mesh(std::move(original_),false);
    }
    input_.reset();spatial_input_.reset();flexibility_scene_.reset();published_pose_.reset();motion_.reset();spatial_.reset();sources_.reset();original_={};publication_=0;visible_.clear();display_poses_.clear();
}
void MechanismMotionController::source_changed() {
    retire();set_status(tr("The source or View changed. Prepare motion again."));
}
bool MechanismMotionController::begin_trace(const std::string& id) {
    if(!active()||!current()||input_active())return false;
    const auto& doc=session_->document();
    const auto* point=doc.find_construction(id);
    if(!point&&selected_grip_&&*selected_grip_<grips_.size())
        point=doc.find_construction(grips_[*selected_grip_].id);
    if(!point||point->suppressed||!point->reference_valid)return false;
    const auto occurrence=mechanism_point_occurrence(*point);
    if(!occurrence)return false;
    const auto pose=std::ranges::find(poses(),*occurrence,&assembly::OccurrenceMotionPose::occurrence_id);
    if(pose==poses().end())return false;
    const auto mechanism=std::ranges::find(doc.mechanisms,mechanism_id_,&assembly::PlanarMechanismDefinition::id);
    if(mechanism==doc.mechanisms.end()||std::ranges::any_of(mechanism->components,[&](const auto& m){
        return m.occurrence_id==*occurrence&&m.grounded;
    }))return false;
    trace_pose_=std::size_t(pose-poses().begin());
    trace_origin_=point->origin;
    trace_.clear();sample_trace();publish_joints();
    return true;
}
void MechanismMotionController::sample_trace() {
    if(!trace_pose_)return;
    const auto p=poses()[*trace_pose_].point(trace_origin_);
    if(!trace_.empty()&&std::hypot(p.x-trace_.back().x,p.y-trace_.back().y,p.z-trace_.back().z)<=1e-7)return;
    if(trace_.size()==4096) {
        trace_pose_.reset();set_status(tr("Path full. Save the 3D curve."));return;
    }
    trace_.push_back(p);
}
bool MechanismMotionController::publish() {
    if(!current()||!view_->rigid_motion_active())return false;
    try {
    if(flexibility_scene_) {
        bool updated=flexibility_scene_->update()&&view_->set_deformed_region(flexibility_scene_->region());
        if(!updated) {
            auto scene=flexibility_scene_->build(original_);
            updated=view_->replace_deformation_scene(std::move(scene),flexibility_scene_->range(),flexibility_scene_->region());
            publication_=view_->base_mesh_revision();
        }
        if(!updated)return false;
    }
    display_poses_.clear();const auto inverse=parent_.inverse();
    for(auto i:visible_)display_poses_.push_back(parent_*poses()[i]*inverse);
    if(!view_->set_rigid_motion_poses(display_poses_))return false;
    sample_trace();
    if(published_pose_)static_cast<void>(spatial_->capture_pose(*published_pose_));
    publish_joints();return true;
    }catch(const std::exception&){return false;}
}
void MechanismMotionController::prepare() {
    retire();if(!current()){source_changed();return;}
    const auto& definitions=session_->document().mechanisms;
    const auto native=std::ranges::find(definitions,mechanism_id_,&assembly::PlanarMechanismDefinition::id);
    try {
        if(native==definitions.end())throw assembly::MotionPreparationError(assembly::MotionPreparationIssue::MissingDefinition,mechanism_id_);
        if(native->kinematics==assembly::MechanismKinematics::Spatial) {
            std::vector<assembly::FlexibleMotionSource> resolved;
            std::vector<assembly::PitchMotionSource> pitch_sources;
            assembly::FollowerSources follower_sources;
            const auto* guide=native->follower?&*native->follower:nullptr;
            if((guide&&(!guide->point_document_id.empty()||!guide->path_document_id.empty()))||
                    !native->flexibility.empty()||std::ranges::any_of(native->couplings,[](const auto& c){return c.pitch_transmission.has_value();})) {
                if(!workspace_)throw assembly::MotionPreparationError(assembly::MotionPreparationIssue::MissingReference,mechanism_id_);
                sources_=std::make_unique<workspace::MechanismPartSources>(*workspace_);
                const auto load_part=[&](const std::string& id) {
                    const auto* occurrence=session_->document().find_occurrence(id);
                    if(!occurrence)throw assembly::MotionPreparationError(assembly::MotionPreparationIssue::MissingComponent,id);
                    return &sources_->get(*occurrence);
                };
                if(guide&&!guide->point_document_id.empty())follower_sources.point=load_part(guide->point_occurrence_id);
                if(guide&&!guide->path_document_id.empty())follower_sources.path=load_part(guide->carrier_id);
                for(const auto& binding:native->flexibility) {
                    const auto* occurrence=session_->document().find_occurrence(binding.occurrence_id);
                    if(!occurrence)throw assembly::MotionPreparationError(assembly::MotionPreparationIssue::MissingComponent,binding.occurrence_id);
                    resolved.push_back({binding,&sources_->get(*occurrence)});
                }
                for(const auto& coupling:native->couplings)if(coupling.pitch_transmission)for(bool second:{false,true}) {
                    const auto& support=second?coupling.pitch_transmission->second:coupling.pitch_transmission->first;
                    const auto path=assembly::InstancePath::decode(support.reference.instance_path.get());
                    const auto* occurrence=path.occurrence_ids.size()==1?session_->document().find_occurrence(path.occurrence_ids.front()):nullptr;
                    if(!occurrence||occurrence->source_document_id!=support.source_document_id)
                        throw assembly::MotionPreparationError(assembly::MotionPreparationIssue::MissingReference,coupling.id);
                    pitch_sources.push_back({coupling.id,second,&sources_->get(*occurrence)});
                }
            }
            const bool infer=native->couplings.empty()&&native->flexibility.empty()&&std::ranges::any_of(session_->document().components,
                [](const auto& part){return !part.placement_references.empty();});
            spatial_=std::make_unique<assembly::PreparedSpatialMotion>(*session_,mechanism_id_,resolved,infer,pitch_sources,follower_sources);
            if(!resolved.empty())published_pose_.emplace(spatial_->capture_pose());
            spatial_input_=std::make_unique<assembly::SpatialMotionInput>(*session_,*spatial_,parent_);
            spatial_input_->set_increments(1.,std::numbers::pi/180.);
            prepare_grips();
        }else {
            motion_=std::make_unique<assembly::PreparedPlanarMotion>(*session_,mechanism_id_);
            const auto& definition=motion_->definition();const auto& drive=definition.joints[definition.driven_joint];
            if(!definition.bodies[drive.first.body].grounded&&!definition.bodies[drive.second.body].grounded) {
                retire();set_status(tr("Manual control currently requires a drive with one fixed support."));return;
            }
            input_=std::make_unique<assembly::PlanarMotionInput>(*session_,*motion_,parent_);
            input_->set_increments(1.,std::numbers::pi/180.);
        }
        if(spatial_&&!spatial_->flexible_occurrences().empty()) {
            flexibility_scene_=std::make_unique<MechanismFlexibilityScene>(*spatial_,session_->document(),parent_,prefix_);
            if(flexibility_scene_->empty())flexibility_scene_.reset();
            else {
                original_=view_->mesh();auto scene=flexibility_scene_->build(original_);view_->set_mesh(std::move(scene),false);publication_=view_->base_mesh_revision();
                if(!view_->begin_deformation(flexibility_scene_->range(),flexibility_scene_->region()))throw std::runtime_error("Cannot prepare flexible mechanism presentation");
            }
        }
        std::vector<std::string> paths;
        const auto& mesh=view_->mesh();
        // Index visible native paths once, rather than scan every triangle for
        // every member. A subassembly prefix covers its visible descendants.
        std::set<std::string,std::less<>> visible_paths;
        for(const auto& r:mesh.triangle_references)visible_paths.insert(r.instance_path);
        for(const auto& e:mesh.edges)if(!e.overlay&&!e.construction&&!e.points.empty())visible_paths.insert(e.reference.instance_path);
        for(const auto& image:mesh.images)if(!image.surface_vertices.empty())visible_paths.insert(image.reference.instance_path);
        for(std::size_t i=0;i<poses().size();++i) {
            const auto path=prefix_.child(poses()[i].occurrence_id).encoded();
            const auto found=visible_paths.lower_bound(path);
            if(found!=visible_paths.end()&&found->starts_with(path)){visible_.push_back(i);paths.push_back(path);}
        }
        // Scale only the interaction guide, never the mathematical model.
        double min_x=0,max_x=0,min_y=0,max_y=0;bool first=true;
        if(motion_)for(const auto& joint:motion_->definition().joints)for(const auto anchor:{joint.first,joint.second}) {
            const auto p=motion_->planar_poses()[anchor.body].point(anchor.local);
            if(first){min_x=max_x=p[0];min_y=max_y=p[1];first=false;}
            min_x=std::min(min_x,p[0]);max_x=std::max(max_x,p[0]);min_y=std::min(min_y,p[1]);max_y=std::max(max_y,p[1]);
        }
        radius_=std::max(1e-6,.15*std::hypot(max_x-min_x,max_y-min_y));
        if(spatial_) {
            kernel::Vec3 low{},high{};bool first_point=true;
            for(const auto& joint:spatial_->definition().joints) {
                const auto p=spatial_->body_poses()[joint.parent].point(joint.point);
                if(first_point){low=high=p;first_point=false;}
                low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
                high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
            }
            radius_=std::max(1.,.15*std::hypot(high.x-low.x,high.y-low.y,high.z-low.z));
        }
        display_poses_.reserve(visible_.size());
        if(!view_->begin_rigid_motion(std::move(paths))||!publish()) {
            retire();set_status(tr("Motion cannot be displayed in the current View. Show the mechanism components and leave other editing commands."));return;
        }
        install_controls();
        set_status(selected_grip_?tr("Ready. Drag the diamond to move; drag X, Y or Z to rotate the end."):tr("Ready. Drag an azure point on the green skeleton."));
    }catch(const assembly::MotionPreparationError& e) {
        if(e.issue==assembly::MotionPreparationIssue::InvalidFrame&&native!=definitions.end()&&
           native->follower&&e.identity==native->follower->point_id) {
            const bool cam=native->follower->contact!=assembly::FollowerContact::Point;
            retire();set_status(cam?tr("Select a closed planar profile on a carrier. Place the follower in contact before preparing motion."):
                tr("The point must lie on the selected path in the construction position."));return;
        }
        retire();set_status(preparation_error(e.issue)+(e.identity.empty()?QString{}:QStringLiteral("\n")+QString::fromStdString(e.identity)));
    }catch(const std::exception&) {
        retire();set_status(tr("The mechanism could not be prepared. Check its definition and references."));
    }
}
void MechanismMotionController::reset() {
    stop_motor();trace_.clear();
    if(!current()||!has_motion()||!view_->rigid_motion_active()){source_changed();return;}
    view_->set_motion_control_callbacks({},{},{},{});if(spatial_)spatial_->reset();else motion_->reset();
    if(!publish()){source_changed();return;}
    install_controls();set_status(selected_grip_?tr("Ready. Drag the diamond to move; drag X, Y or Z to rotate the end."):tr("Ready. Drag an azure point on the green skeleton."));
}
void MechanismMotionController::stop_motor() {
    program_.reset();
    motor_running_=false;
    if(motor_timer_)motor_timer_->stop();
    motor_clock_.invalidate();
}
void MechanismMotionController::pause_motor() {
    if(!motor_running_)return;
    if(program_) {
        motor_timer_->stop();motor_running_=false;set_status(tr("Program paused."));return;
    }
    stop_motor();set_status(tr("Motor paused."));
}
bool MechanismMotionController::configure_program() {
    if(input_active())return false;
    if(!active())prepare();
    if(!active()||!spatial_)return false;
    if(!program_) {
        stop_motor();
        const auto& definitions=session_->document().mechanisms;
        const auto found=std::ranges::find(definitions,mechanism_id_,&assembly::PlanarMechanismDefinition::id);
        if(found==definitions.end()||!found->program)return false;
        try {
            program_=std::make_unique<assembly::MotionProgramPlayer>(*session_,*spatial_,*found->program);
        } catch(const std::exception&) {
            set_status(tr("Check the program targets, path and timing."));return false;
        }
        motor_elapsed_=0.;
        if(!publish()){source_changed();return false;}
    }
    return true;
}
bool MechanismMotionController::start_program() {
    if(!configure_program())return false;
    program_resume_time_=motor_elapsed_;
    motor_running_=true;
    motor_clock_.start();
    motor_timer_->start();
    set_status(tr("Program running."));
    return true;
}

bool MechanismMotionController::advance_program(double seconds) {
    return program_running()&&position_program(seconds);
}
bool MechanismMotionController::position_program(double seconds) {
    if(!program_)return false;
    if(!active()){source_changed();return false;}
    bool ok=false;
    try {ok=program_->advance(seconds);}catch(const std::exception&){}
    if(!publish()){source_changed();return false;}
    if(!ok) {
        const auto step=program_->step()+1;
        stop_motor();
        auto message=tr("Program stopped at step %1. The requested pose is unreachable.").arg(step);
        if(spatial_&&spatial_->hose_blocked())message+=" "+tr("Hose motion stopped. Check the length, bend radius and fitting directions.");
        set_status(message);
        return false;
    }
    motor_elapsed_=seconds;
    if(program_->finished()){stop_motor();set_status(tr("Program complete."));}
    return true;
}

bool MechanismMotionController::configure_motor() {
    stop_motor();
    if(!active())prepare();
    if(!active())return false;
    const auto& definitions=session_->document().mechanisms;
    const auto found=std::ranges::find(definitions,mechanism_id_,&assembly::PlanarMechanismDefinition::id);
    if(found==definitions.end()||found->driven_joint_id.empty()) {
        set_status(tr("Select a driven joint in Motor properties."));return false;
    }
    const auto joint=std::ranges::find(found->joints,found->driven_joint_id,&assembly::MechanismJoint::id);
    if(joint==found->joints.end()||(joint->kind!=assembly::MechanismJointKind::Revolute&&joint->kind!=assembly::MechanismJointKind::Prismatic)) {
        set_status(tr("Choose a revolute or sliding joint for the motor."));return false;
    }
    if(!std::isfinite(found->drive_speed)||found->drive_speed==0) {
        set_status(tr("Enter a non-zero motor speed."));return false;
    }
    if(input_active())finish_input(false);
    if(spatial_) {
        const auto& joints=spatial_->definition().joints;
        const auto prepared=std::ranges::find(joints,joint->id,&mechanisms::TransmissionJoint::id);
        if(prepared==joints.end()||prepared->fixed) {
            set_status(tr("Choose a revolute or sliding joint for the motor."));return false;
        }
        motor_joint_=std::size_t(prepared-joints.begin());
        motor_origin_=spatial_->coordinate(motor_joint_);motor_limits_=spatial_->limits(motor_joint_);
    }else {
        const auto& definition=motion_->definition();motor_joint_=definition.driven_joint;
        const auto& prepared=definition.joints[motor_joint_];
        if(prepared.id!=joint->id) {source_changed();return false;}
        motor_origin_=motion_->input();motor_limits_={prepared.lower,prepared.upper};
    }
    motor_speed_=found->drive_speed;motor_elapsed_=0.;
    return true;
}
bool MechanismMotionController::start_motor() {
    if(!configure_motor())return false;
    motor_running_=true;
    motor_clock_.start();motor_timer_->start();set_status(tr("Motor running."));return true;
}
bool MechanismMotionController::advance_motor(double elapsed_seconds) {
    if(!motor_running_||program_)return false;
    if(!active()){source_changed();return false;}
    if(!std::isfinite(elapsed_seconds)||elapsed_seconds<motor_elapsed_) {
        stop_motor();set_status(tr("The motor time or coordinate is invalid."));return false;
    }
    return position_motor(elapsed_seconds);
}
bool MechanismMotionController::position_motor(double elapsed_seconds) {
    if(!active()){source_changed();return false;}
    const double requested=std::fma(motor_speed_,elapsed_seconds,motor_origin_);
    if(!std::isfinite(requested)) {
        stop_motor();set_status(tr("The motor time or coordinate is invalid."));return false;
    }
    double target=requested;bool limit=false;
    if(motor_speed_>0&&motor_limits_.upper&&target>=*motor_limits_.upper){target=*motor_limits_.upper;limit=true;}
    if(motor_speed_<0&&motor_limits_.lower&&target<=*motor_limits_.lower){target=*motor_limits_.lower;limit=true;}
    const auto result=spatial_?spatial_->move_joint(*session_,motor_joint_,target):motion_->move_to(*session_,target);
    if(!result.valid()) {
        stop_motor();
        if(result.source_changed){source_changed();return false;}
        set_status(spatial_&&spatial_->hose_blocked()?tr("Hose motion stopped. Check the length, bend radius and fitting directions."):
            result.motion.status==mechanisms::MotionStatus::LimitReached?
            tr("The drive limit has been reached."):
            tr("This position or orientation is not reachable. The last valid pose is retained."));
        return false;
    }
    motor_elapsed_=elapsed_seconds;
    if(!publish()){source_changed();return false;}
    if(limit) {
        const bool taut=spatial_&&std::ranges::any_of(spatial_->flexible_occurrences(),[&](const auto& entry) {
            const auto& d=entry.motion->definition();
            return entry.joint==motor_joint_&&motor_speed_*entry.factor>0&&d.hose&&
                std::abs(entry.motion->coordinate()-d.hose->taut_travel)<=d.linear_tolerance;
        });
        stop_motor();
        set_status(taut?tr("The hose or cable is taut. Further extension is blocked."):
                        tr("The drive limit has been reached."));
    }
    return true;
}
void MechanismMotionController::inspect_joint(const std::string& id,bool lever) {
    // Qt emits the confirming click after the double-click inspection. Keep
    // the same joint's inspection until selection changes; that final release
    // must not immediately hide the lever it just exposed.
    show_lever_=lever||(!id.empty()&&id==selected_joint_&&show_lever_);
    selected_joint_=id;selected_members_.clear();selected_connections_.clear();
    if(active()) {
        if(spatial_input_) {
            if(input_active())finish_input(false);
            const auto& joints=spatial_->definition().joints;const auto found=std::ranges::find(joints,id,&mechanisms::TransmissionJoint::id);
            if(found!=joints.end()&&spatial_input_->select_joint(std::size_t(found-joints.begin())))install_controls();
        }
    }
    publish_joints();
}
void MechanismMotionController::inspect_members(std::set<std::string> members,std::set<std::string> connections) {
    selected_members_=std::move(members);selected_connections_=std::move(connections);selected_joint_.clear();
    publish_joints();
}
void MechanismMotionController::append_fixed_symbols(std::vector<kernel::ViewerEdge>& edges,std::vector<viewer::TransientScreenIcon>& anchors) {
    const auto& document=session_->document();
    const auto found=std::ranges::find(document.mechanisms,mechanism_id_,&assembly::PlanarMechanismDefinition::id);
    if(found==document.mechanisms.end())return;
    const auto suppressed=document.effectively_suppressed_occurrences();
    const auto frame=[&](const std::string& id)->std::optional<kernel::RigidTransform> {
        const auto* part=document.find_occurrence(id);
        if(!part||!part->visible||part->source_missing||suppressed.contains(id))return {};
        const auto& p=part->placement;
        kernel::RigidTransform construction{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
        if(has_motion())for(const auto& pose:poses())if(pose.occurrence_id==id)return parent_*pose*construction;
        return parent_*construction;
    };
    const double size=has_motion()?std::max(radius_*.13,.5):3.;
    const auto stroke=[&](const kernel::RigidTransform& at,const std::string& key,bool selected,std::initializer_list<Vec3> points) {
        kernel::ViewerEdge edge;edge.overlay=true;
        edge.color=selected?"#00D1FF":"#8ACF6A";
        edge.reference.owner_id=mechanism_id_;edge.reference.semantic_key=key;edge.reference.instance_path=prefix_.encoded();
        for(auto point:points)edge.points.push_back(at.point(scale(point,size)));
        edges.push_back(std::move(edge));
    };
    // Grounding is a screen-sized status mark, independent of model scale,
    // camera orientation, joint selection and the motion guide radius.
    for(const auto& member:found->components)if(member.grounded)if(const auto at=frame(member.occurrence_id)) {
        anchors.push_back({at->translation,{mechanism_id_,"mechanism-anchor:"+member.occurrence_id,prefix_.encoded()},
            resource_icon("mechanism-ground"),{24,24}});
    }
    for(const auto& joint:found->joints)if(joint.kind==assembly::MechanismJointKind::Fixed&&joint.references) {
        const auto& first=joint.references->first.instance_path.occurrence_ids;
        const auto& second=joint.references->second.instance_path.occurrence_ids;
        if(first.size()!=1||second.size()!=1)continue;
        const auto a=frame(first.front()),b=frame(second.front());if(!a||!b)continue;
        auto at=*a;at.translation=scale(add(a->translation,b->translation),.5);
        const auto key="mechanism-joint:"+joint.id;const bool selected=joint.id==selected_joint_||selected_connections_.contains(joint.id);
        stroke(at,key,selected,{{-1,-.5,0},{0,-.5,0},{0,.5,0},{-1,.5,0},{-1,-.5,0}});
        stroke(at,key,selected,{{0,-.5,0},{1,-.5,0},{1,.5,0},{0,.5,0}});
    }
}
void MechanismMotionController::publish_joints() {
    if(!current())return;
    std::vector<kernel::ViewerEdge> edges;
    std::vector<viewer::TransientScreenIcon> icons;
    append_fixed_symbols(edges,icons);inspection_published_=true;
    if(spatial_) {
        const auto frame=parent_*spatial_->guide_frame();
        for(const auto& stroke:spatial_->guide_strokes()) {
            kernel::ViewerEdge path;path.overlay=true;path.color="#46DE65";
            path.reference={mechanism_id_,"mechanism-guide",prefix_.encoded()};
            path.points.reserve(stroke.size());
            for(const auto& p:stroke)path.points.push_back(frame.point(p));
            edges.push_back(std::move(path));
        }
    }
    if(trace_.size()>1) {
        kernel::ViewerEdge path;path.overlay=true;path.color="#46DE65";
        path.reference={mechanism_id_,"mechanism-trace",prefix_.encoded()};
        path.points.reserve(trace_.size());
        for(auto point:trace_)path.points.push_back(parent_.point(point));
        edges.push_back(std::move(path));
    }
    const auto& authored=session_->document().mechanisms;
    const auto mechanism=std::ranges::find(authored,mechanism_id_,&assembly::PlanarMechanismDefinition::id);
    const auto motor=[&](const std::string& id,Vec3 center) {
        if(mechanism!=authored.end()&&mechanism->driven_joint_id==id)
            icons.push_back({center,{mechanism_id_,"mechanism-motor:"+id,prefix_.encoded()},resource_icon("mechanism-motor"),{24,24},{28,0}});
    };
    if(!active()) {
        // Definition inspection is independent of motion preparation. Resolve
        // the saved supports from current native references, without a solve.
        const auto& document=session_->document();
        const auto suppressed=document.effectively_suppressed_occurrences();
        const auto definition=std::ranges::find(document.mechanisms,mechanism_id_,&assembly::PlanarMechanismDefinition::id);
        if(definition!=document.mechanisms.end())for(const auto& joint:definition->joints) {
            if(joint.kind==assembly::MechanismJointKind::Fixed)continue;
            auto pair=joint.references;
            if(joint.placement_reference) {
                const auto* row=document.find_placement_reference(*joint.placement_reference);
                if(!row)continue;
                pair=assembly::MechanismReferencePair{row->component_reference,row->target_reference};
            }
            if(!pair)continue;
            Vec3 center{},normal{};bool available=true;
            for(const auto& support:{pair->first,pair->second}) {
                if(!support.instance_path.occurrence_ids.empty()) {
                    const auto* part=document.find_occurrence(support.instance_path.occurrence_ids.front());
                    if(!part||!part->visible||part->source_missing||suppressed.contains(part->occurrence_id)){available=false;break;}
                }
                if(assembly::is_axis_reference(support.kind)) {
                    const auto axis=document.resolve_axis(support);
                    if(axis.status!=assembly::MateStatus::Valid){available=false;break;}
                    center=axis.axis.point;normal=axis.axis.direction;
                }else if(definition->kinematics==assembly::MechanismKinematics::Planar&&assembly::is_point_reference(support.kind)) {
                    const auto point=document.resolve_point(support);
                    if(point.status!=assembly::MateStatus::Valid){available=false;break;}
                    center=point.point;normal=cross(definition->x_axis,definition->y_axis);
                    if(definition->plane_reference) {
                        const auto plane=document.resolve_plane(*definition->plane_reference);
                        if(plane.status!=assembly::MateStatus::Valid){available=false;break;}
                        normal=plane.plane.normal;
                    }
                }else {available=false;break;}
            }
            const double length=std::hypot(normal.x,normal.y,normal.z);
            if(!available||!std::isfinite(length)||length<1e-12)continue;
            center=parent_.point(center);normal=parent_.direction(scale(normal,1./length));
            motor(joint.id,center);
            auto u=cross(normal,std::abs(normal.z)<.9?Vec3{0,0,1}:Vec3{0,1,0});u=scale(u,1./std::hypot(u.x,u.y,u.z));
            const auto v=cross(normal,u);const double size=std::max(1e-6,view_->world_tolerance_for_pixels(12));
            kernel::ViewerEdge symbol;symbol.overlay=true;symbol.color=joint.id==selected_joint_?"#00D1FF":"#8ACF6A";
            symbol.reference={mechanism_id_,"mechanism-joint:"+joint.id,prefix_.encoded()};
            if(joint.kind==assembly::MechanismJointKind::Revolute)for(int i=0;i<=32;++i) {
                const double angle=2*std::numbers::pi*i/32;
                symbol.points.push_back(add(center,add(scale(u,size*std::cos(angle)),scale(v,size*std::sin(angle)))));
            }else for(const auto p:{std::array{-1.,-.5},std::array{1.,-.5},std::array{1.,.5},std::array{-1.,.5},std::array{-1.,-.5}})
                symbol.points.push_back(add(center,add(scale(normal,size*p[0]),scale(u,size*p[1]))));
            edges.push_back(symbol);
            symbol.points={add(center,scale(normal,-size*1.5)),add(center,scale(normal,size*1.5))};edges.push_back(std::move(symbol));
        }
        view_->set_transient_screen_icons(std::move(icons));view_->set_transient_edges(std::move(edges));return;
    }
    if(spatial_) {
        const double size=radius_*.13;
        const auto& definition=spatial_->definition();
        for(const auto& joint:definition.joints) {
            auto start=spatial_->body_poses()[joint.parent].translation;
            const auto upstream=std::ranges::find(definition.joints,joint.parent,&mechanisms::TransmissionJoint::child);
            if(upstream!=definition.joints.end())start=spatial_->body_poses()[upstream->parent].point(upstream->point);
            kernel::ViewerEdge link;link.overlay=true;link.color="#8ACF6A";
            link.reference={mechanism_id_,"mechanism-link:"+joint.id,prefix_.encoded()};
            link.points={parent_.point(start),parent_.point(spatial_->body_poses()[joint.parent].point(joint.point))};
            edges.push_back(std::move(link));
        }
        for(std::size_t index=0;index<spatial_->definition().joints.size();++index) {
            const auto& joint=spatial_->definition().joints[index];
            if(joint.fixed)continue;
            const auto& derived=spatial_->derived_joints();
            const auto group=std::ranges::find(derived,index,&assembly::DerivedMotionJoint::control_joint);
            if(!derived.empty()&&group==derived.end())continue;
            const bool spherical=group!=derived.end()&&group->kind==assembly::DerivedJointKind::Spherical;
            const auto pose=parent_*spatial_->body_poses()[joint.parent];const auto center=pose.point(joint.point),normal=pose.direction(joint.direction);
            motor(joint.id,center);
            auto u=cross(normal,std::abs(normal.z)<.9?Vec3{0,0,1}:Vec3{0,1,0});u=scale(u,1/std::hypot(u.x,u.y,u.z));const auto v=cross(normal,u);
            kernel::ViewerEdge edge;edge.overlay=true;edge.color=joint.id==selected_joint_?"#00D1FF":"#8ACF6A";
            edge.reference.owner_id=mechanism_id_;edge.reference.semantic_key="mechanism-joint:"+joint.id;
            if(!joint.fixed&&joint.kind==mechanisms::JointKind::Revolute)for(int i=0;i<=32;++i) {
                const double a=2*std::numbers::pi*i/32;edge.points.push_back(add(center,add(scale(u,size*std::cos(a)),scale(v,size*std::sin(a)))));
            }else edge.points={add(center,scale(normal,-size)),add(center,scale(normal,size))};
            edges.push_back(std::move(edge));
            if(spherical)for(const auto axis:{u,v}) {
                kernel::ViewerEdge ring;ring.overlay=true;ring.color="#8ACF6A";ring.reference={mechanism_id_,"mechanism-joint:"+joint.id,prefix_.encoded()};
                const auto side=cross(normal,axis);
                for(int i=0;i<=32;++i){const double a=2*std::numbers::pi*i/32;ring.points.push_back(add(center,add(scale(normal,size*std::cos(a)),scale(side,size*std::sin(a)))));}
                edges.push_back(std::move(ring));
            }
        }
        for(const auto& grip:grips_)if(grip.attached) {
            const auto incoming=std::ranges::find(definition.joints,grip.body,&mechanisms::TransmissionJoint::child);
            if(incoming==definition.joints.end())continue;
            kernel::ViewerEdge link;link.overlay=true;link.color="#8ACF6A";link.reference={mechanism_id_,"mechanism-link:"+grip.id,prefix_.encoded()};
            link.points={parent_.point(spatial_->body_poses()[incoming->parent].point(incoming->point)),parent_.point(spatial_->body_poses()[grip.body].point(grip.local))};edges.push_back(std::move(link));
        }
        view_->set_transient_screen_icons(std::move(icons));view_->set_transient_edges(std::move(edges));return;
    }
    const auto frame=parent_*motion_->plane_frame();const double size=radius_*.13;
    const auto& definition=motion_->definition();
    const auto point=[&](mechanisms::BodyPoint a){return motion_->planar_poses()[a.body].point(a.local);};
    for(const auto& joint:definition.joints) {
        const auto center=point(joint.first);kernel::ViewerEdge edge;
        edge.overlay=true;edge.color=joint.id==selected_joint_?"#00D1FF":"#8ACF6A";
        edge.reference.owner_id=mechanism_id_;edge.reference.semantic_key="mechanism-joint:"+joint.id;
        const auto vertex=[&](double x,double y){return frame.point({center[0]+x,center[1]+y,0});};
        motor(joint.id,vertex(0,0));
        if(joint.kind==mechanisms::JointKind::Revolute) {
            for(int i=0;i<=32;++i){const double a=2*std::numbers::pi*i/32;edge.points.push_back(vertex(size*std::cos(a),size*std::sin(a)));}
        }else {
            const double a=motion_->planar_poses()[joint.first.body].angle;
            const double dx=std::cos(a)*joint.axis[0]-std::sin(a)*joint.axis[1];
            const double dy=std::sin(a)*joint.axis[0]+std::cos(a)*joint.axis[1];
            for(auto p:{mechanisms::Point2{-2,-1},{2,-1},{2,1},{-2,1},{-2,-1}})
                edge.points.push_back(vertex(size*(p[0]*dx-p[1]*dy),size*(p[0]*dy+p[1]*dx)));
        }
        edges.push_back(std::move(edge));
    }
    view_->set_transient_screen_icons(std::move(icons));view_->set_transient_edges(std::move(edges));
}
namespace {
// Only the angular overlays have a screen size. Slider limits, physical grips
// and skeleton anchors continue to use their native world coordinates.
constexpr double lever_pixels=84.;
constexpr double joint_pixels=56.;
constexpr double orientation_pixels(std::size_t axis){return 68.+16.*axis;}
std::optional<assembly::MotionInputHandle> ring_handle(const viewer::MeshView& view,
        std::optional<assembly::MotionInputHandle> h,double pixels) {
    if(!h||!h->angular)return h;
    const auto radius=view.world_length_for_pixels_at(h->center,pixels);
    if(!(radius>0.))return h; // Preserve node indices for off-camera joints.
    h->position=add(h->center,scale(h->direction,radius));
    return h;
}
}
std::optional<assembly::MotionInputHandle> MechanismMotionController::handle() const {
    return ring_handle(*view_,spatial_input_?spatial_input_->handle(radius_):input_->handle(radius_),lever_pixels);
}
bool MechanismMotionController::begin_input(Vec3 o,Vec3 d) {
    const auto h=handle();if(!h)return false;
    const double r=h->angular?view_->world_length_for_pixels_at(h->center,lever_pixels):radius_;
    return spatial_input_?spatial_input_->begin(o,d,r,r*1e-6):input_->begin(o,d,r,r*1e-6);
}
void MechanismMotionController::install_controls() {
    view_->set_motion_control_callbacks([this]()->std::optional<viewer::MotionControl> {
        if(!current())return {};
        const auto h=handle();if(!h)return {};
        viewer::MotionControl control;present_motion_handle(control,*h,*view_,radius_);
        // Reversing the fixed support reverses the displayed guide, but the
        // number must still match the authored mechanism coordinate.
        if(motion_)control.value_label=motion_value_label(*view_,
            h->angular?motion_->input()*180./std::numbers::pi:motion_->input(),h->angular);
        control.azure_grips=true;control.purple_guides=true;
        control.show_lever=!spatial_||show_lever_;
        if(spatial_)for(const auto& grip:grips_)control.nodes.push_back({parent_.point(spatial_->body_poses()[grip.body].point(grip.local)),grip.attached});
        if(spatial_&&selected_grip_&&*selected_grip_<grips_.size()) {
            const auto frame=*grip_frame(*selected_grip_);
            const std::array<kernel::Vec3,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
            for(std::size_t axis=0;axis<3;++axis) {
                const double size=view_->world_length_for_pixels_at(frame.translation,orientation_pixels(axis));
                const auto u=frame.direction(axes[(axis+1)%3]),v=cross(frame.direction(axes[axis]),u);
                const auto at=[&](int n){const double a=2*std::numbers::pi*n/64;
                    return add(frame.translation,add(scale(u,size*std::cos(a)),scale(v,size*std::sin(a))));};
                for(int n=0;n<64;++n)control.orientation_guides.push_back({at(n),at(n+1)});
                control.nodes.push_back({at(0),false,std::string(1,"XYZ"[axis])});
            }
        }
        if(spatial_)control.center_grip=h->center;
        // Joint controls are lightweight overlays using prepared exact frames.
        // Keep Point and endpoint-orientation indices stable before these nodes.
        for(std::size_t index=0;index<joint_controls_.size();++index)if(const auto joint=joint_handle(index)) {
            const auto guides=viewer::motion_guides(joint->center,joint->position,joint->direction,joint->normal,
                joint->angular,joint->value,joint->lower,joint->upper,radius_);
            control.joint_guides.insert(control.joint_guides.end(),guides.begin(),guides.end());
            control.nodes.push_back({joint->position,false,joint_controls_[index].frame_axis?std::string{}:
                motion_value_label(*view_,joint->value*180./std::numbers::pi,true),true});
        }
        return control;
    },[this](auto o,auto d){
        if(program_)stop_motor();else pause_motor();
        trace_checkpoint_=trace_.size();
        const bool started=current()&&begin_input(o,d);
        if(started)publish_joints();return started;
    },
    [this](auto o,auto d){
        if(!current())return;
        const auto result=move_input(o,d);
        if(!publish()) {
            if(published_pose_&&spatial_->restore_pose(*session_,*published_pose_)&&publish())
                set_status(tr("This position or orientation is not reachable. The last valid pose is retained."));
            else source_changed();
            return;
        }
        using S=assembly::MotionInputStatus;
        if(result.status==S::AtLimit)set_status(tr("The drive limit has been reached."));
        else if(result.status==S::Rejected&&spatial_&&spatial_->hose_blocked())set_status(tr("Hose motion stopped. Check the length, bend radius and fitting directions."));
        else if(result.status==S::Rejected)set_status(tr("This position or orientation is not reachable. The last valid pose is retained."));
        else if(result.status==S::InvalidRay)set_status(tr("Change the viewing direction to move this control."));
        else set_status(selected_grip_?tr("Ready. Drag the diamond to move; drag X, Y or Z to rotate the end."):tr("Ready. Drag an azure point on the green skeleton."));
    },[this](bool cancel){if(current()&&input_active()){
        if(cancel&&trace_.size()>trace_checkpoint_)trace_.resize(trace_checkpoint_);
        finish_input(cancel);static_cast<void>(publish());}},
    [this](auto o,auto d){if(program_)stop_motor();else pause_motor();trace_checkpoint_=trace_.size();return current()&&spatial_input_&&spatial_input_->begin_center(o,d);},
    [this](std::size_t index,auto o,auto d){
        if(program_)stop_motor();else pause_motor();
        trace_checkpoint_=trace_.size();
        if(!current()||!spatial_input_)return false;
        show_lever_=false;
        if(index>=grips_.size()) {
            const auto orientation_count=selected_grip_?3u:0u;
            if(index<grips_.size()+orientation_count) {
                const auto& grip=grips_[*selected_grip_];const auto axis=index-grips_.size();
                const auto frame=grip_frame(*selected_grip_);if(!frame)return false;
                const auto r=view_->world_length_for_pixels_at(frame->translation,orientation_pixels(axis));
                return spatial_input_->begin_frame_rotation(grip.body,{grip.rotation,grip.local},axis,o,d,r);
            }
            const auto joint_index=index-grips_.size()-orientation_count;
            if(joint_index>=joint_controls_.size())return false;
            const auto& control=joint_controls_[joint_index];
            const auto h=joint_handle(joint_index);if(!h)return false;
            const auto r=view_->world_length_for_pixels_at(h->center,joint_pixels);
            if(control.frame_axis)return spatial_input_->begin_frame_rotation(control.body,control.local,*control.frame_axis,o,d,r);
            return spatial_input_->select_joint(control.joint)&&spatial_input_->begin(o,d,r,r*1e-6);
        }
        const auto& grip=grips_[index];selected_grip_=grip.attached?std::optional{index}:std::nullopt;
        return spatial_input_->begin_point(grip.body,grip.local);
    });
}
std::optional<kernel::RigidTransform> MechanismMotionController::grip_frame(std::size_t index) const {
    if(!current()||!spatial_||index>=grips_.size())return {};
    const auto& grip=grips_[index];
    return parent_*spatial_->body_poses()[grip.body]*kernel::RigidTransform{grip.rotation,grip.local};
}
std::optional<assembly::MotionInputHandle> MechanismMotionController::joint_handle(std::size_t index) const {
    if(!current()||!spatial_input_||index>=joint_controls_.size())return {};
    const auto& control=joint_controls_[index];
    if(!control.frame_axis)return ring_handle(*view_,spatial_input_->handle(control.joint,radius_),joint_pixels);
    const auto frame=parent_*spatial_->body_poses()[control.body]*control.local;
    const std::array<Vec3,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
    assembly::MotionInputHandle h;h.angular=true;h.center=frame.translation;
    h.normal=frame.direction(axes[*control.frame_axis]);h.direction=frame.direction(axes[(*control.frame_axis+1)%3]);
    return ring_handle(*view_,h,joint_pixels);
}
void MechanismMotionController::prepare_grips() {
    const auto& d=spatial_->definition();const auto& derived=spatial_->derived_joints();
    for(std::size_t index=0;index<d.joints.size();++index) {
        const auto& j=d.joints[index];if(j.fixed)continue;
        if(!derived.empty()&&std::ranges::none_of(derived,[&](const auto& group){return group.control_joint==index;}))continue;
        grips_.push_back({j.id,{},j.child,d.bodies[j.child].construction.inverse().point(d.bodies[j.parent].construction.point(j.point)),false});
        const auto group=std::ranges::find(derived,index,&assembly::DerivedMotionJoint::control_joint);
        if(group!=derived.end()&&group->kind==assembly::DerivedJointKind::Spherical) {
            const auto& first=d.joints[group->coordinates.front()];
            const kernel::RigidTransform anchor{d.bodies[first.parent].construction.rotation,
                d.bodies[first.parent].construction.point(first.point)};
            const auto local=d.bodies[j.child].construction.inverse()*anchor;
            // Two body-fixed perpendicular rings control tilt without reducing
            // the native spherical joint's three rotational degrees of freedom.
            for(std::size_t axis=0;axis<2;++axis)joint_controls_.push_back({index,j.child,axis,local});
        }else if(j.kind==mechanisms::JointKind::Revolute)joint_controls_.push_back({index,j.child,{},{}});
    }
    if(const auto point=spatial_->guide_point()) {
        const auto& [body,local]=*point;
        const auto existing=std::ranges::find_if(grips_,[&](const auto& g){return g.body==body&&g.local==local;});
        if(existing!=grips_.end())existing->attached=true;
        else grips_.push_back({mechanism_id_+":guide",{},body,local,true});
    }
    for(const auto& item:spatial_->flexible_occurrences())if(item.ends) {
        const auto& ends=*item.ends;
        for(bool last:{false,true}) {
            const auto body=last?ends.last:ends.first;
            if(d.bodies[body].grounded)continue;
            const auto fitting=mechanisms::hose_fitting_frame(item.motion->definition(),last);
            const auto local=d.bodies[body].construction.inverse()*d.bodies[ends.hose].construction*fitting;
            Grip grip{item.occurrence_id+":"+item.input_id+(last?":end":":start"),
                      (last?tr("Hose end"):tr("Hose start")).toStdString(),body,local.translation,true,local.rotation};
            const auto existing=std::ranges::find_if(grips_,[&](const auto& g){
                const auto p=local.translation;
                return g.body==body&&!g.attached&&std::hypot(g.local.x-p.x,g.local.y-p.y,g.local.z-p.z)<1e-8;
            });
            if(existing==grips_.end())grips_.push_back(std::move(grip));
            else *existing=std::move(grip);
        }
    }
    // Ordinary native Points attached to one moving occurrence are direct
    // manipulation grips. Their existing reference/placement persistence owns
    // identity, repair and Undo; the mechanism stores no second point model.
    for(const auto& point:session_->document().constructions) {
        if(point.kind!=document::ConstructionKind::Point||point.suppressed||!point.reference_valid||point.references.empty())continue;
        const auto occurrence=mechanism_point_occurrence(point);if(!occurrence)continue;
        const auto body=std::ranges::find(d.bodies,*occurrence,&mechanisms::TransmissionBody::id);
        if(body!=d.bodies.end()&&!body->grounded) {
            const auto local=body->construction.inverse()*kernel::RigidTransform{kernel::inertia_frame(point.rotation),point.origin};
            grips_.push_back({point.id,point.name,std::size_t(body-d.bodies.begin()),local.translation,true,local.rotation});selected_grip_=grips_.size()-1;
        }
    }
}
}
