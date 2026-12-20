// Exact rigid-chain Jacobian, with constant-ratio coordinates condensed into
// their existing input groups. No display mesh or native placement is changed.
MotionResult TransmissionMechanism::move_point(std::size_t body,Vec3 local,
        Vec3 target,std::optional<Vec3> ray) {
    return move_target(body,local,target,ray,{});
}
MotionResult TransmissionMechanism::move_frame(std::size_t body,const kernel::RigidTransform& local,
        const kernel::RigidTransform& target,std::optional<Vec3> ray) {
    if(!local.valid()||!target.valid())return {MotionStatus::InvalidInput};
    const auto rotation=(target*local.inverse()).rotation;
    return move_target(body,local.translation,target.translation,ray,rotation);
}
namespace {
// Principal SO(3) logarithm, using a normalized quaternion to retain accuracy
// both near zero and at pi. Matrix trace/acos alone loses small rotations.
Vec3 frame_rotation_error(const std::array<double,9>& target,const std::array<double,9>& current) {
    double r[3][3]{};
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)r[i][j]+=target[3*i+k]*current[3*j+k];
    double q[4]{};const double trace=r[0][0]+r[1][1]+r[2][2];
    if(trace>0) {
        const double s=2*std::sqrt(std::max(0.,trace+1));q[0]=s/4;
        q[1]=(r[2][1]-r[1][2])/s;q[2]=(r[0][2]-r[2][0])/s;q[3]=(r[1][0]-r[0][1])/s;
    }else {
        int i=0;if(r[1][1]>r[i][i])i=1;if(r[2][2]>r[i][i])i=2;
        const int j=(i+1)%3,k=(i+2)%3;const double s=2*std::sqrt(std::max(0.,1+r[i][i]-r[j][j]-r[k][k]));
        q[i+1]=s/4;q[0]=(r[k][j]-r[j][k])/s;q[j+1]=(r[i][j]+r[j][i])/s;q[k+1]=(r[i][k]+r[k][i])/s;
    }
    if(q[0]<0)for(auto& x:q)x=-x;
    const Vec3 v{q[1],q[2],q[3]};const double n=length(v);
    return n<1e-15?scale(v,2):scale(v,2*std::atan2(n,q[0])/n);
}
}
MotionResult TransmissionMechanism::move_target(std::size_t body,Vec3 local,Vec3 target,
        std::optional<Vec3> ray,std::optional<std::array<double,9>> rotation) {
    MotionResult result;
    if(body>=poses_.size()||!finite(local)||!finite(target)||(ray&&(!finite(*ray)||length(*ray)<1e-12))) {
        result.status=MotionStatus::InvalidInput;return result;
    }
    if(ray)*ray=scale(*ray,1/length(*ray));
    const auto transverse=[&](Vec3 v){return ray?sub(v,scale(*ray,dot(v,*ray))):v;};
    const auto error=[&]{return transverse(sub(target,poses_[body].point(local)));};
    static_cast<void>(capture_pose(*point_start_));
    const double tolerance=definition_.position_tolerance;
    const int equations=rotation?6:3;
    // Balance metres/radians in the least-squares metric without relaxing either
    // independent acceptance tolerance. This scale is fixed for this request.
    double angular_scale=1.;
    if(rotation)for(auto link=body;incoming_[link]<definition_.joints.size();) {
        const auto& joint=definition_.joints[incoming_[link]];link=joint.parent;
        angular_scale=std::max(angular_scale,length(sub(poses_[body].point(local),poses_[joint.parent].point(joint.point))));
    }
    const auto angle_error=[&]{return rotation?frame_rotation_error(*rotation,poses_[body].rotation):Vec3{};};
    const auto metric=[&]{const auto p=error(),a=angle_error();return dot(p,p)+angular_scale*angular_scale*dot(a,a);};
    for(unsigned iteration=0;iteration<64;++iteration) {
        const auto residual=error();const double distance=length(residual);
        const auto angular=angle_error();const auto weighted=scale(angular,angular_scale);
        const double initial_metric=dot(residual,residual)+dot(weighted,weighted);
        result.iterations=iteration;result.position_error=distance;result.angle_error=length(angular);
        if(distance<=tolerance&&result.angle_error<=definition_.angle_tolerance&&(!ray||dot(sub(poses_[body].point(local),target),*ray)>=0))return result;
        if(!std::isfinite(distance))break;
        if(spherical_&&!spherical_rates())break;
        std::fill(point_jacobian_.begin(),point_jacobian_.end(),Vec3{});
        std::fill(angular_jacobian_.begin(),angular_jacobian_.end(),Vec3{});
        const auto position=poses_[body].point(local);
        for(auto link=body;incoming_[link]<definition_.joints.size();) {
            const auto index=incoming_[link];const auto& joint=definition_.joints[index];link=joint.parent;
            if(joint.fixed)continue;
            const auto axis=poses_[joint.parent].direction(joint.direction);
            auto derivative=joint.kind==JointKind::Revolute?
                cross(axis,sub(position,poses_[joint.parent].point(joint.point))):axis;
            const auto group=input_groups_[index];derivative=scale(transverse(derivative),rates_[index]/rates_[group]);
            auto& column=point_jacobian_[group];column={column.x+derivative.x,column.y+derivative.y,column.z+derivative.z};
            if(rotation&&joint.kind==JointKind::Revolute) {
                const auto a=scale(axis,angular_scale*rates_[index]/rates_[group]);auto& c=angular_jacobian_[group];
                c={c.x+a.x,c.y+a.y,c.z+a.z};
            }
        }
        double system[6][7]{};double trace=0;
        for(std::size_t i=0;i<point_jacobian_.size();++i) {
            auto& column=point_jacobian_[i];auto& angular_column=angular_jacobian_[i];
            const auto gradient=dot(column,residual)+dot(angular_column,weighted);const auto& stop=limits_[i];
            if((stop.lower&&coordinates_[i]<=*stop.lower+definition_.angle_tolerance&&gradient<0)||
               (stop.upper&&coordinates_[i]>=*stop.upper-definition_.angle_tolerance&&gradient>0)){column={};angular_column={};}
            const double values[]{column.x,column.y,column.z,angular_column.x,angular_column.y,angular_column.z};
            for(int r=0;r<equations;++r)for(int c=0;c<equations;++c)system[r][c]+=values[r]*values[c];
            trace+=dot(column,column)+dot(angular_column,angular_column);
        }
        if(trace<1e-24||!std::isfinite(trace))break;
        // Damping keeps the inverse defined at rank loss without selecting a
        // different branch. The accepted pose is the only continuation seed.
        const double damping=std::max(1e-18,trace*1e-8);
        for(int i=0;i<equations;++i)system[i][i]+=damping;
        const double residuals[]{residual.x,residual.y,residual.z,weighted.x,weighted.y,weighted.z};
        for(int i=0;i<equations;++i)system[i][equations]=residuals[i];
        bool solved=true;
        for(int c=0;c<equations;++c) {
            int pivot=c;for(int r=c+1;r<equations;++r)if(std::abs(system[r][c])>std::abs(system[pivot][c]))pivot=r;
            if(std::abs(system[pivot][c])<1e-30){solved=false;break;}
            for(int j=c;j<=equations;++j)std::swap(system[c][j],system[pivot][j]);
            const double diagonal=system[c][c];for(int j=c;j<=equations;++j)system[c][j]/=diagonal;
            for(int r=0;r<equations;++r)if(r!=c){const double factor=system[r][c];for(int j=c;j<=equations;++j)system[r][j]-=factor*system[c][j];}
        }
        if(!solved)break;
        const Vec3 multiplier{system[0][equations],system[1][equations],system[2][equations]};
        const Vec3 angular_multiplier=rotation?Vec3{system[3][equations],system[4][equations],system[5][equations]}:Vec3{};
        double step_scale=1.;
        for(std::size_t i=0;i<point_steps_.size();++i) {
            point_steps_[i]=dot(point_jacobian_[i],multiplier)+dot(angular_jacobian_[i],angular_multiplier);
            if(definition_.joints[i].kind==JointKind::Revolute&&std::abs(point_steps_[i])>.15)
                step_scale=std::min(step_scale,.15/std::abs(point_steps_[i]));
        }
        static_cast<void>(capture_pose(*point_iteration_));bool improved=false;
        for(int attempt=0;attempt<12;++attempt,step_scale*=.5) {
            static_cast<void>(restore_pose(*point_iteration_));bool valid=true;
            for(std::size_t i=0;i<point_steps_.size();++i)if(point_steps_[i]!=0) {
                double requested=coordinates_[i]+point_steps_[i]*step_scale;
                if(limits_[i].lower)requested=std::max(requested,*limits_[i].lower);
                if(limits_[i].upper)requested=std::min(requested,*limits_[i].upper);
                if(!move_joint(i,requested).valid()){valid=false;break;}
            }
            if(valid&&metric()<initial_metric){improved=true;++result.steps;break;}
        }
        if(!improved)break;
    }
    static_cast<void>(restore_pose(*point_start_));result.status=MotionStatus::NoConvergence;return result;
}
