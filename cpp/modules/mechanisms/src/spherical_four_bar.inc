// A spherical linkage has four revolute axes through one fixed point.
// Keep the authored joint order for handles, limits and persistence. Work
// with a cyclic index only inside this solver.
namespace {
using Pose=kernel::RigidTransform;
Vec3 plus(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 normalized(Vec3 a){return scale(a,1./length(a));}
Pose axis_pair(Vec3 x,Vec3 next){
    const auto z=normalized(cross(x,next)),y=cross(z,x);
    return {{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},{}};
}
double triple(Vec3 a,Vec3 b,Vec3 c){return dot(cross(a,b),c);}
}

void TransmissionMechanism::prepare_spherical(){
    const auto& d=definition_;
    constexpr auto bad="Expected a grounded spherical four-bar";
    require(d.couplings.empty(),bad);
    SphericalLoop s;
    std::size_t n=0,ground=d.bodies.size();
    for(const auto& j:d.joints)if(!j.fixed){
        require(j.kind==JointKind::Revolute&&++n<=4,bad);
        if(d.bodies[j.parent].grounded){
            require(ground==d.bodies.size()||ground==j.parent,bad);
            ground=j.parent;
        }
    }
    require(n==4&&ground<d.bodies.size(),bad);
    auto link=ground;
    std::array<Vec3,4> p;
    for(int k=0;k<4;++k){
        for(int i=0;i<k;++i)require(s.link[i]!=link,bad);
        s.link[k]=link;
        std::size_t selected=d.joints.size();
        for(std::size_t i=0;i<d.joints.size();++i){
            const auto& j=d.joints[i];
            if(j.fixed||(k&&i==s.joint[k-1])||(j.parent!=link&&j.child!=link))continue;
            if(selected==d.joints.size())selected=i;
            else require(k==0,bad);
        }
        require(selected<d.joints.size(),bad);
        const auto& j=d.joints[selected];
        s.joint[k]=selected;
        p[k]=poses_[j.parent].point(j.point);
        s.axis[k]=normalized(poses_[j.parent].direction(j.direction));
        link=j.parent==link?j.child:j.parent;
    }
    require(link==ground,bad);
    // Use the best conditioned pair, then check every original line.
    double best=0;
    for(int i=0;i<4;++i){
        require(length(cross(s.axis[i],s.axis[(i+1)%4]))>d.angle_tolerance,bad);
        for(int j=0;j<i;++j){
            const auto w=cross(s.axis[i],s.axis[j]);
            if(const auto q=dot(w,w);q>best){
                best=q;
                s.center=plus(p[i],scale(s.axis[i],dot(cross(sub(p[j],p[i]),s.axis[j]),w)/q));
            }
        }
    }
    for(int k=0;k<4;++k){
        require(length(cross(sub(s.center,p[k]),s.axis[k]))<=d.position_tolerance,bad);
        if(s.joint[k]==d.driven_joint)
            require(std::abs(triple(s.axis[(k+1)%4],s.axis[(k+2)%4],s.axis[(k+3)%4]))>d.angle_tolerance,
                    "Singular spherical drive at construction");
    }
    spherical_=s;
}

// The null vector of the three angular closure equations consists of the
// alternating 3x3 minors. Account for reversed bearings in the tree walk.
bool TransmissionMechanism::spherical_rates(){
    const auto& s=*spherical_;
    std::array<Vec3,4> axes;
    for(int k=0;k<4;++k){
        const auto& j=definition_.joints[s.joint[k]];
        axes[k]=scale(poses_[j.parent].direction(j.direction),j.parent==s.link[k]?1.:-1.);
    }
    for(int k=0;k<4;++k)
        rates_[s.joint[k]]=(k%2?-1.:1.)*triple(axes[(k+1)%4],axes[(k+2)%4],axes[(k+3)%4]);
    return std::abs(rates_[definition_.driven_joint])>definition_.angle_tolerance;
}

MotionResult TransmissionMechanism::move_spherical(std::size_t driver,double input){
    const auto& d=definition_;
    const auto& s=*spherical_;
    const auto& motor=d.joints[driver];
    const auto tol=d.angle_tolerance;
    const auto travel=input-coordinates_[driver];
    if(!precise(input,tol)||!precise(input-motor.construction_coordinate,tol)||std::abs(travel)>256*std::numbers::pi)
        return {MotionStatus::InputTooLarge};
    const int start=int(std::find(s.joint.begin(),s.joint.end(),driver)-s.joint.begin());
    if(start>=4)return {MotionStatus::InvalidInput};
    const int step=motor.parent==s.link[start]?1:3;
    const auto index=[&](int k){return (start+step*k)%4;};
    const auto live=[&](int k){
        const auto& j=d.joints[s.joint[index(k)]];
        return poses_[j.parent].direction(j.direction);
    };
    // Temporarily hold the driving joint's parent fixed. The outgoing axis
    // B rotates about A. The missing axis C is the intersection of two
    // small circles about B and D. Preserve the accepted signed solution.
    const auto a=s.axis[start],b=s.axis[index(1)],c=s.axis[index(2)],v=s.axis[index(3)];
    const double sign=triple(live(1),live(3),live(2));
    if(std::abs(sign)<=tol)return {MotionStatus::Singular};
    const double u=dot(b,c),w=dot(v,c),limit=length(cross(b,c))*length(cross(v,c));
    const auto feasible=[&](double k){return std::abs(k-u*w)<limit;};
    // Check interior extrema of B(t).D too. A large motor step may cross
    // an inaccessible interval and end at a second feasible configuration.
    const double base=dot(a,b)*dot(a,v),cosine=dot(b,v)-base,sine=triple(a,b,v);
    const double phase=std::atan2(sine,cosine),amplitude=std::hypot(cosine,sine);
    const double end=input-motor.construction_coordinate;
    const double begin=coordinates_[driver]-motor.construction_coordinate;
    const auto lo=std::min(begin,end),hi=std::max(begin,end);
    constexpr double pi=std::numbers::pi;
    for(int k=0;k<2;++k){
        const double t=phase+k*pi;
        if(t+2*pi*std::ceil((lo-t)/(2*pi))<=hi&&!feasible(base+(k?-amplitude:amplitude)))
            return {MotionStatus::BranchBoundary};
    }
    const int count=std::max(1,int(std::ceil(std::abs(travel)/(.025*pi))));
    auto axis=s.axis;
    MotionResult result;
    trial_coordinates_=coordinates_;
    trial_poses_=poses_;
    TransmissionJoint turn;turn.direction=a;
    for(int substep=1;substep<=count;++substep){
        const double angle=std::lerp(coordinates_[driver],input,double(substep)/count);
        const auto next=displacement(turn,angle-motor.construction_coordinate).direction(b);
        const auto normal=cross(next,v);
        const double sn=length(normal),k=dot(next,v);
        if(sn<=tol||!feasible(k))return {MotionStatus::BranchBoundary};
        const auto z=scale(normal,1/sn),y=cross(z,next);
        const double along=(w-u*k)/sn,height2=1-u*u-along*along;
        if(!(height2>tol*tol))return {MotionStatus::Singular};
        axis[index(1)]=next;
        axis[index(2)]=plus(plus(scale(next,u),scale(y,along)),scale(z,std::copysign(std::sqrt(height2),sign)));
        std::array<Pose,4> delta;
        for(int i=0;i<4;++i){
            const int j=(i+3)%4;
            delta[i]=axis_pair(axis[j],axis[i])*axis_pair(s.axis[j],s.axis[i]).inverse();
        }
        const auto back=delta[0].inverse();
        for(int i=1;i<4;++i){
            auto rotation=back*delta[i];
            rotation.translation=sub(s.center,rotation.direction(s.center));
            trial_poses_[s.link[i]]=rotation*d.bodies[s.link[i]].construction;
        }
        for(const auto i:order_)if(d.joints[i].fixed){
            const auto& j=d.joints[i];
            trial_poses_[j.child]=trial_poses_[j.parent]*relative_[i];
        }
        for(const auto i:s.joint){
            const auto& j=d.joints[i];
            const auto& parent=trial_poses_[j.parent];
            const auto& child=trial_poses_[j.child];
            // Relative angular change, expressed in the original parent.
            const auto rel=parent.inverse()*child*relative_[i].inverse();
            const auto& r=rel.rotation;
            const Vec3 skew{r[7]-r[5],r[2]-r[6],r[3]-r[1]};
            const double raw=std::atan2(dot(skew,j.direction),r[0]+r[4]+r[8]-1);
            const double last=trial_coordinates_[i];
            const double q=i==driver?angle:last+std::remainder(raw-(last-j.construction_coordinate),2*pi);
            if(!precise(q,tol)||!child.valid())return {MotionStatus::NoConvergence};
            if((j.lower&&q<*j.lower-tol)||(j.upper&&q>*j.upper+tol))return {MotionStatus::LimitReached};
            trial_coordinates_[i]=j.lower&&q<*j.lower?*j.lower:j.upper&&q>*j.upper?*j.upper:q;
            const auto expected=displacement(j,trial_coordinates_[i]-j.construction_coordinate);
            const double error=length(sub(rel.translation,expected.translation));
            result.position_error=std::max(result.position_error,error);
            for(int t=0;t<9;++t)result.angle_error=std::max(result.angle_error,std::abs(r[t]-expected.rotation[t]));
            if(!finite(rel.translation)||result.position_error>d.position_tolerance||result.angle_error>tol)
                return {MotionStatus::NoConvergence};
        }
        if(!d.contacts_satisfied(poses_,trial_poses_))return {MotionStatus::LimitReached};
    }
    coordinates_.swap(trial_coordinates_);poses_.swap(trial_poses_);result.steps=count;
    return result;
}
