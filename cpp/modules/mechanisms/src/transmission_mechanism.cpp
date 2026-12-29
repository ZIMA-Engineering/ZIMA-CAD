#include <zima/mechanisms/transmission_mechanism.hpp>
#include <algorithm>
#include <limits>
#include <numbers>
#include <unordered_set>

namespace zima::mechanisms {
namespace {
using kernel::Vec3;
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 scale(Vec3 a,double s){return {a.x*s,a.y*s,a.z*s};}
double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double length(Vec3 a){return std::hypot(a.x,a.y,a.z);}
bool finite(Vec3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
void require(bool valid,const char* message){if(!valid)throw std::invalid_argument(message);}
bool same_rate(double a,double b){return std::abs(a-b)<=1e-12*std::max(std::abs(a),std::abs(b));}
bool precise(double value,double tolerance) {
    return std::isfinite(value)&&std::abs(std::nextafter(value,std::numeric_limits<double>::infinity())-value)<=tolerance/8;
}
kernel::RigidTransform displacement(const TransmissionJoint& joint,double delta) {
    if(joint.kind==JointKind::Prismatic)return {{1,0,0,0,1,0,0,0,1},scale(joint.direction,delta)};
    const auto u=joint.direction;const double c=std::cos(delta),s=std::sin(delta),v=2*std::sin(delta/2)*std::sin(delta/2);
    kernel::RigidTransform result{{c+u.x*u.x*v,u.x*u.y*v-u.z*s,u.x*u.z*v+u.y*s,
        u.y*u.x*v+u.z*s,c+u.y*u.y*v,u.y*u.z*v-u.x*s,
        u.z*u.x*v-u.y*s,u.z*u.y*v+u.x*s,c+u.z*u.z*v},{}};
    // p - R*p written without cancellation in 1-c for small rotations.
    result.translation=sub(scale(sub(joint.point,scale(u,dot(u,joint.point))),v),scale(cross(u,joint.point),s));
    return result;
}
}

#include "spherical_four_bar.inc"

TransmissionMechanism::TransmissionMechanism(TransmissionDefinition definition) : definition_(std::move(definition)) {
    auto& d=definition_;
    require(!d.bodies.empty()&&!d.joints.empty()&&d.driven_joint<d.joints.size()&&
        std::isfinite(d.position_tolerance)&&d.position_tolerance>0&&std::isfinite(d.angle_tolerance)&&d.angle_tolerance>0,
        "Invalid transmission topology or tolerances");
    require(!d.joints[d.driven_joint].fixed,"A fixed attachment cannot drive motion");
    std::unordered_set<std::string> ids;
    std::vector<bool> reached;std::vector<std::optional<std::size_t>> incoming(d.bodies.size());
    for(const auto& body:d.bodies) {
        require(!body.id.empty()&&ids.insert(body.id).second&&body.construction.valid(),"Invalid transmission body identity or frame");
        poses_.push_back(body.construction);reached.push_back(body.grounded);
    }
    ids.clear();
    unsigned closures=0;
    for(std::size_t i=0;i<d.joints.size();++i) {
        auto& j=d.joints[i];
        require(!j.id.empty()&&ids.insert(j.id).second&&j.parent<d.bodies.size()&&j.child<d.bodies.size()&&j.parent!=j.child&&
            (j.kind==JointKind::Revolute||j.kind==JointKind::Prismatic)&&finite(j.point)&&finite(j.direction)&&
            std::isfinite(j.construction_coordinate)&&(!j.lower||std::isfinite(*j.lower))&&(!j.upper||std::isfinite(*j.upper))&&
            (!j.lower||!j.upper||*j.lower<=*j.upper),"Invalid transmission joint identity, axis or limits");
        require(!d.bodies[j.child].grounded,"A grounded body cannot have a parent joint");
        if(incoming[j.child]){
            require(!j.fixed&&!d.joints[*incoming[j.child]].fixed&&++closures==1,"Unsupported support loop");
        }
        const double size=length(j.direction);require(std::isfinite(size)&&size>0,"Invalid transmission axis direction");
        j.direction=scale(j.direction,1/size);
        require(finite(j.direction)&&std::abs(length(j.direction)-1)<=1e-12,"Unrepresentable transmission axis direction");
        require(precise(j.construction_coordinate,j.kind==JointKind::Revolute?d.angle_tolerance:d.position_tolerance),
            "Construction coordinate cannot retain the requested transmission precision");
        require((!j.lower||j.construction_coordinate>=*j.lower)&&(!j.upper||j.construction_coordinate<=*j.upper),"Construction violates a transmission limit");
        incoming[j.child]=i;coordinates_.push_back(j.construction_coordinate);
        relative_.push_back(poses_[j.parent].inverse()*poses_[j.child]);
    }
    // Preparation only. No traversal, discovery or allocation is repeated while dragging.
    for(std::size_t pass=0;pass<d.bodies.size();++pass)for(std::size_t i=0;i<d.joints.size();++i) {
        const auto& j=d.joints[i];if(reached[j.parent]&&!reached[j.child]){order_.push_back(i);reached[j.child]=true;}
    }
    require(order_.size()+closures==d.joints.size()&&std::ranges::all_of(reached,[](bool r){return r;}),"Transmission has a free body or a closed support loop");
    if(closures)prepare_spherical();
    ids.clear();
    for(const auto& c:d.couplings) {
        require(!c.id.empty()&&ids.insert(c.id).second&&c.first<d.joints.size()&&c.second<d.joints.size()&&c.first!=c.second&&
            std::isfinite(c.value)&&c.value!=0,"Invalid transmission coupling identity or value");
        const auto& a=d.joints[c.first];const auto& b=d.joints[c.second];
        require(!a.fixed&&!b.fixed,"A fixed attachment cannot participate in a transmission ratio");
        double rate=c.value;
        if(c.kind==TransmissionCouplingKind::Screw) {
            require(a.kind==JointKind::Revolute&&b.kind==JointKind::Prismatic&&c.value>0&&(c.handedness==1||c.handedness==-1),
                "A screw relation requires a rotary bearing, a linear guide, positive lead and explicit handedness");
            require(a.parent==b.parent||(d.bodies[a.parent].grounded&&d.bodies[b.parent].grounded),"Screw supports require one rigid carrier");
            const auto u=poses_[a.parent].direction(a.direction),v=poses_[b.parent].direction(b.direction);
            const auto offset=sub(poses_[b.parent].point(b.point),poses_[a.parent].point(a.point));
            require(length(cross(u,v))<=d.angle_tolerance&&length(cross(u,offset))<=d.position_tolerance,"Screw support axes are not coaxial");
            rate=c.handedness*c.value/(2*std::numbers::pi)*(dot(u,v)<0?-1:1);
        }else {
            require(c.kind==TransmissionCouplingKind::RotationRatio&&a.kind==JointKind::Revolute&&b.kind==JointKind::Revolute,
                "A rotation ratio requires two rotary bearings");
        }
        require(std::isfinite(rate)&&rate!=0&&std::isfinite(1/rate),"Unrepresentable transmission ratio");
        coupling_rates_.push_back(rate);
    }
    rates_.assign(d.joints.size(),std::numeric_limits<double>::quiet_NaN());
    input_groups_.assign(d.joints.size(),d.joints.size());
    const auto prepare_group=[&](std::size_t seed) {
        rates_[seed]=1;input_groups_[seed]=seed;
        for(std::size_t pass=0;pass<d.joints.size();++pass)for(std::size_t i=0;i<d.couplings.size();++i) {
            const auto& c=d.couplings[i];auto& a=rates_[c.first];auto& b=rates_[c.second];const double rate=coupling_rates_[i];
            if(input_groups_[c.first]!=seed&&input_groups_[c.second]!=seed)continue;
            if(std::isnan(a)){a=b/rate;input_groups_[c.first]=seed;}
            else if(std::isnan(b)){b=a*rate;input_groups_[c.second]=seed;}
            require(std::isfinite(a)&&std::isfinite(b)&&a!=0&&b!=0&&same_rate(b,a*rate),"Conflicting or unrepresentable transmission ratios");
        }
    };
    prepare_group(d.driven_joint);
    for(std::size_t i=0;i<d.joints.size();++i)if(std::isnan(rates_[i])) {
        if(d.joints[i].fixed){rates_[i]=0;continue;}
        if(spherical_){input_groups_[i]=d.driven_joint;continue;}
        require(d.independent_inputs,"Transmission has more than one independent coordinate");
        prepare_group(i);
    }
    limits_.resize(d.joints.size());
    for(std::size_t input=0;input<d.joints.size();++input) {
        if(d.joints[input].fixed)continue;
        if(spherical_){limits_[input]={d.joints[input].lower,d.joints[input].upper};continue;}
        auto& limits=limits_[input];
        for(std::size_t other=0;other<d.joints.size();++other) {
            if(input_groups_[other]!=input_groups_[input])continue;
            const auto& j=d.joints[other];const double rate=rates_[input]/rates_[other];
            const auto retain=[&](std::optional<double> stop,bool lower) {
                if(!stop)return;
                const double value=input==other?*stop:std::fma(rate,*stop-j.construction_coordinate,d.joints[input].construction_coordinate);
                // An infinite mapped stop is beyond representable motion. The
                // evaluator still checks original equations and precision.
                if(!std::isfinite(value))return;
                if(rate<0)lower=!lower;
                auto& bound=lower?limits.lower:limits.upper;
                bound=bound?std::optional(lower?std::max(*bound,value):std::min(*bound,value)):std::optional(value);
            };
            retain(j.lower,true);retain(j.upper,false);
        }
    }
    trial_poses_=poses_;trial_coordinates_=coordinates_;
    incoming_.assign(d.bodies.size(),d.joints.size());
    for(auto i:order_)incoming_[d.joints[i].child]=i;
    point_jacobian_.resize(d.joints.size());angular_jacobian_.resize(d.joints.size());point_steps_.resize(d.joints.size());
    point_start_.emplace(capture_pose());point_iteration_.emplace(capture_pose());
}

MotionResult TransmissionMechanism::move_to(double input) {
    return move_joint(definition_.driven_joint,input);
}
MotionResult TransmissionMechanism::move_joint(std::size_t input_joint,double input) {
    MotionResult result;
    const auto& d=definition_;
    if(input_joint>=d.joints.size()||d.joints[input_joint].fixed||!std::isfinite(input)) {
        result.status=MotionStatus::InvalidInput;return result;
    }
    if(input==coordinate(input_joint))return result;
    if(spherical_)return move_spherical(input_joint,input);
    const double input_delta=input-d.joints[input_joint].construction_coordinate;
    for(std::size_t i=0;i<d.joints.size();++i) {
        if(input_groups_[i]!=input_groups_[input_joint]){trial_coordinates_[i]=coordinates_[i];continue;}
        const auto& j=d.joints[i];const double tolerance=j.kind==JointKind::Revolute?d.angle_tolerance:d.position_tolerance;
        const double rate=rates_[i]/rates_[input_joint];
        double value=i==input_joint?input:std::fma(rate,input_delta,j.construction_coordinate);
        if(!std::isfinite(rate)||!precise(value,tolerance)||!precise(input_delta*rate,tolerance)){result.status=MotionStatus::InputTooLarge;return result;}
        if((j.lower&&value<*j.lower-tolerance)||(j.upper&&value>*j.upper+tolerance)){result.status=MotionStatus::LimitReached;return result;}
        // A rounding-scale discrepancy at a coupled stop must not publish a
        // value outside that authored stop. Residuals are still checked below.
        if(j.lower)value=std::max(value,*j.lower);
        if(j.upper)value=std::min(value,*j.upper);
        trial_coordinates_[i]=value;
    }
    // Check the original coupling equations, including every redundant cycle,
    // rather than accepting a propagated ratio without a residual check.
    for(std::size_t i=0;i<d.couplings.size();++i) {
        const auto& c=d.couplings[i];const auto& a=d.joints[c.first];const auto& b=d.joints[c.second];
        const double error=std::abs(std::fma(-coupling_rates_[i],trial_coordinates_[c.first]-a.construction_coordinate,
            trial_coordinates_[c.second]-b.construction_coordinate));
        const bool angular=b.kind==JointKind::Revolute;
        (angular?result.angle_error:result.position_error)=std::max(angular?result.angle_error:result.position_error,error);
        if(error>(angular?d.angle_tolerance:d.position_tolerance)){result.status=MotionStatus::NoConvergence;return result;}
    }
    for(std::size_t i=0;i<d.bodies.size();++i)trial_poses_[i]=d.bodies[i].construction;
    for(auto i:order_) {
        const auto& j=d.joints[i];const double delta=trial_coordinates_[i]-j.construction_coordinate;
        trial_poses_[j.child]=delta==0&&trial_poses_[j.parent]==d.bodies[j.parent].construction
            ?d.bodies[j.child].construction:trial_poses_[j.parent]*displacement(j,delta)*relative_[i];
        if(!trial_poses_[j.child].valid()){result.status=MotionStatus::InputTooLarge;return result;}
    }
    if(!d.contacts_satisfied(poses_,trial_poses_))return {MotionStatus::LimitReached};
    coordinates_.swap(trial_coordinates_);poses_.swap(trial_poses_);result.steps=1;return result;
}

#include "transmission_point_motion.inc"

void TransmissionMechanism::reset() {
    for(std::size_t i=0;i<poses_.size();++i)poses_[i]=definition_.bodies[i].construction;
    for(std::size_t i=0;i<coordinates_.size();++i)coordinates_[i]=definition_.joints[i].construction_coordinate;
}
bool TransmissionMechanism::capture_pose(PoseCheckpoint& saved) const {
    if(saved.owner_!=this||saved.poses_.size()!=poses_.size()||saved.coordinates_.size()!=coordinates_.size())return false;
    std::copy(poses_.begin(),poses_.end(),saved.poses_.begin());
    std::copy(coordinates_.begin(),coordinates_.end(),saved.coordinates_.begin());return true;
}
bool TransmissionMechanism::restore_pose(const PoseCheckpoint& saved) {
    if(saved.owner_!=this||saved.poses_.size()!=poses_.size()||saved.coordinates_.size()!=coordinates_.size())return false;
    poses_=saved.poses_;coordinates_=saved.coordinates_;return true;
}

} // namespace zima::mechanisms
