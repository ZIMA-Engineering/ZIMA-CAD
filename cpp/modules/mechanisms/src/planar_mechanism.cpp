#include <zima/mechanisms/planar_mechanism.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <unordered_set>

namespace zima::mechanisms {
namespace {
Point2 rotate(Point2 p, double a) {
    const double c=std::cos(a), s=std::sin(a);
    return {c*p[0]-s*p[1], s*p[0]+c*p[1]};
}
Point2 minus(Point2 a, Point2 b) { return {a[0]-b[0], a[1]-b[1]}; }
Point2 perpendicular(Point2 p) { return {-p[1],p[0]}; }
double dot(Point2 a, Point2 b) { return a[0]*b[0]+a[1]*b[1]; }
double cross(Point2 a, Point2 b) { return a[0]*b[1]-a[1]*b[0]; }
double length(Point2 p) { return std::hypot(p[0],p[1]); }
bool finite(Point2 p) { return std::isfinite(p[0])&&std::isfinite(p[1]); }
double norm2(const std::vector<double>& values) {
    return std::inner_product(values.begin(),values.end(),values.begin(),0.);
}

// Column-pivoted Householder QR: avoids normal equations and their squared
// condition number. The small dense system is private to this prepared motion.
bool solve_qr(std::vector<double>& a, std::vector<double>& b,
        std::size_t m, std::size_t n, std::vector<double>& solution,
        std::vector<std::size_t>& permutation, std::vector<double>& v) {
    if(m<n||n==0)return false;
    permutation.resize(n);std::iota(permutation.begin(),permutation.end(),0);
    v.resize(m);solution.assign(n,0.);
    double reference=0.;
    for(std::size_t k=0;k<n;++k) {
        std::size_t pivot=k;double largest=0.;
        for(std::size_t j=k;j<n;++j) {
            double column=0.;for(std::size_t i=k;i<m;++i)column=std::hypot(column,a[i*n+j]);
            if(column>largest){largest=column;pivot=j;}
        }
        if(k==0)reference=largest;
        if(!std::isfinite(largest)||largest<=reference*1e-11)return false;
        if(pivot!=k){for(std::size_t i=0;i<m;++i)std::swap(a[i*n+k],a[i*n+pivot]);std::swap(permutation[k],permutation[pivot]);}
        const double alpha=-std::copysign(largest,a[k*n+k]);
        double square=0.;
        for(std::size_t i=k;i<m;++i){v[i]=a[i*n+k]-(i==k?alpha:0.);square+=v[i]*v[i];}
        for(std::size_t j=k+1;j<n;++j) {
            double d=0.;for(std::size_t i=k;i<m;++i)d+=v[i]*a[i*n+j];
            d*=2./square;for(std::size_t i=k;i<m;++i)a[i*n+j]-=d*v[i];
        }
        double d=0.;for(std::size_t i=k;i<m;++i)d+=v[i]*b[i];
        d*=2./square;for(std::size_t i=k;i<m;++i)b[i]-=d*v[i];
        a[k*n+k]=alpha;for(std::size_t i=k+1;i<m;++i)a[i*n+k]=0.;
    }
    // Back substitution in pivot order, then restore semantic coordinate order.
    v.assign(n,0.);
    for(std::size_t i=n;i-->0;) {
        double value=b[i];for(std::size_t j=i+1;j<n;++j)value-=a[i*n+j]*v[j];
        v[i]=value/a[i*n+i];
        if(!std::isfinite(v[i]))return false;
    }
    for(std::size_t i=0;i<n;++i)solution[permutation[i]]=v[i];
    return true;
}
}

Point2 PlanarPose::point(Point2 local) const {
    const auto p=rotate(local,angle);return {origin[0]+p[0],origin[1]+p[1]};
}

PlanarMechanism::PlanarMechanism(PlanarDefinition definition) : definition_(std::move(definition)) {
    const auto& d=definition_;
    if(d.bodies.empty()||d.joints.empty()||d.driven_joint>=d.joints.size()||
       !std::isfinite(d.length_scale)||d.length_scale<=0||
       !std::isfinite(d.position_tolerance)||d.position_tolerance<=0||
       !std::isfinite(d.angle_tolerance)||d.angle_tolerance<=0)
        throw std::invalid_argument("Invalid planar mechanism normalization or topology");
    std::unordered_set<std::string> ids;
    std::vector<bool> reached(d.bodies.size());
    for(std::size_t i=0;i<d.bodies.size();++i) {
        const auto& body=d.bodies[i];
        if(body.id.empty()||!ids.insert(body.id).second||!finite(body.construction.origin)||!std::isfinite(body.construction.angle))
            throw std::invalid_argument("Invalid planar body identity or construction pose");
        columns_.push_back(body.grounded?-1:static_cast<int>(variables_));
        if(!body.grounded)variables_+=3;
        reached[i]=body.grounded;poses_.push_back(body.construction);
    }
    const auto valid_point=[&](const BodyPoint& p){return p.body<d.bodies.size()&&finite(p.local);};
    ids.clear();
    for(auto& joint:definition_.joints) {
        if(joint.id.empty()||!ids.insert(joint.id).second||!valid_point(joint.first)||!valid_point(joint.second)||joint.first.body==joint.second.body||
           (joint.kind!=JointKind::Revolute&&joint.kind!=JointKind::Prismatic)||
           !std::isfinite(joint.relative_angle)||(joint.lower&&!std::isfinite(*joint.lower))||
           (joint.upper&&!std::isfinite(*joint.upper))||(joint.lower&&joint.upper&&*joint.lower>*joint.upper))
            throw std::invalid_argument("Invalid planar joint identity, anchors or limits");
        if(joint.kind==JointKind::Prismatic) {
            const auto size=length(joint.axis);
            if(!finite(joint.axis)||!std::isfinite(size)||size<=0)throw std::invalid_argument("Invalid slider axis");
            joint.axis[0]/=size;joint.axis[1]/=size;
        }
    }
    for(const auto& c:d.contacts) {
        if(!valid_point(c.anchor)||!valid_point(c.point)||c.anchor.body==c.point.body||
                std::ranges::any_of(c.normals,[](Point2 n){return !finite(n)||std::abs(length(n)-1.)>1.e-9;}))
            throw std::invalid_argument("Invalid planar point support");
    }
    const auto connect=[&](std::size_t a,std::size_t b){if(reached[a]||reached[b])reached[a]=reached[b]=true;};
    for(std::size_t pass=0;pass<d.bodies.size();++pass) {
        for(const auto& j:d.joints)connect(j.first.body,j.second.body);
        for(const auto& c:d.contacts)if(!c.normals.empty())connect(c.anchor.body,c.point.body);
    }
    if(std::ranges::any_of(reached,[](bool r){return !r;}))throw std::invalid_argument("Mechanism must be connected to ground");
    for(const auto& branch:d.branches) {
        if(!valid_point(branch.first)||!valid_point(branch.second)||!valid_point(branch.third))throw std::invalid_argument("Invalid branch anchors");
        const auto a=poses_[branch.first.body].point(branch.first.local);
        const auto b=poses_[branch.second.body].point(branch.second.local);
        const auto c=poses_[branch.third.body].point(branch.third.local);
        branch_sides_.push_back(cross(minus(b,a),minus(c,a))>0?1:-1);
    }
    input_=coordinate(d.driven_joint);
    evaluate(poses_,input_,evaluation_);
    if(admissible(poses_)!=MotionStatus::Valid||evaluation_.position_error>d.position_tolerance||evaluation_.angle_error>d.angle_tolerance)
        throw std::invalid_argument("Construction pose violates mechanism equations, limits or branch");
    qr_=evaluation_.jacobian;rhs_=evaluation_.residual;
    if(!solve_qr(qr_,rhs_,rhs_.size(),variables_,correction_,permutation_,reflector_))
        throw std::invalid_argument("Driven construction pose is singular or underconstrained");
}

double PlanarMechanism::coordinate(const std::vector<PlanarPose>& poses, std::size_t index) const {
    const auto& j=definition_.joints.at(index);
    const auto& a=poses[j.first.body];const auto& b=poses[j.second.body];
    if(j.kind==JointKind::Revolute)return b.angle-a.angle;
    return dot(rotate(j.axis,a.angle),minus(b.point(j.second.local),a.point(j.first.local)));
}
double PlanarMechanism::coordinate(std::size_t joint) const {return coordinate(poses_,joint);}

void PlanarMechanism::evaluate(const std::vector<PlanarPose>& poses,double input,Evaluation& out) const {
    const auto& d=definition_;auto rows=d.joints.size()*2+1;
    for(const auto& c:d.contacts)rows+=c.normals.size();
    out.residual.assign(rows,0.);out.jacobian.assign(rows*variables_,0.);
    out.position_error=out.angle_error=0.;
    const auto entry=[&](std::size_t row,std::size_t body,Point2 translation,double rotation) {
        const int col=columns_[body];if(col<0)return;
        out.jacobian[row*variables_+col]+=translation[0];
        out.jacobian[row*variables_+col+1]+=translation[1];
        out.jacobian[row*variables_+col+2]+=rotation;
    };
    const auto position=[&](std::size_t row,double value) {out.residual[row]=value/d.length_scale;out.position_error=std::max(out.position_error,std::abs(value));};
    const auto angle=[&](std::size_t row,double value) {out.residual[row]=value;out.angle_error=std::max(out.angle_error,std::abs(value));};
    for(std::size_t index=0;index<d.joints.size();++index) {
        const auto& j=d.joints[index];const auto first=j.first.body,second=j.second.body;
        const auto& a=poses[first];const auto& b=poses[second];
        const auto delta=minus(b.point(j.second.local),a.point(j.first.local));
        const auto da=perpendicular(rotate(j.first.local,a.angle)),db=perpendicular(rotate(j.second.local,b.angle));
        const auto axial=[&](std::size_t row,Point2 direction,double target) {
            position(row,dot(direction,delta)-target);
            entry(row,first,{-direction[0],-direction[1]},(dot(perpendicular(direction),delta)-dot(direction,da))/d.length_scale);
            entry(row,second,direction,dot(direction,db)/d.length_scale);
        };
        if(j.kind==JointKind::Revolute) {
            out.position_error=std::max(out.position_error,length(delta));
            for(std::size_t k=0;k<2;++k) {
                position(2*index+k,delta[k]);Point2 unit{};unit[k]=1;
                entry(2*index+k,first,{-unit[0],-unit[1]},-da[k]/d.length_scale);
                entry(2*index+k,second,unit,db[k]/d.length_scale);
            }
        }else {
            axial(2*index,perpendicular(rotate(j.axis,a.angle)),0.);
            angle(2*index+1,b.angle-a.angle-j.relative_angle);
            entry(2*index+1,first,{},-1);entry(2*index+1,second,{},1);
        }
        if(index==d.driven_joint) {
            const auto row=rows-1;
            if(j.kind==JointKind::Revolute) {
                angle(row,b.angle-a.angle-input);entry(row,first,{},-1);entry(row,second,{},1);
            }else axial(row,rotate(j.axis,a.angle),input);
        }
    }
    auto row=d.joints.size()*2;
    for(const auto& contact:d.contacts) {
        const auto first=contact.anchor.body,second=contact.point.body;
        const auto& a=poses[first];const auto& b=poses[second];
        const auto delta=minus(b.point(contact.point.local),a.point(contact.anchor.local));
        const auto da=perpendicular(rotate(contact.anchor.local,a.angle));
        const auto db=perpendicular(rotate(contact.point.local,b.angle));
        for(auto n:contact.normals) {
            n=rotate(n,a.angle);
            position(row,dot(n,delta));
            entry(row,first,{-n[0],-n[1]},(dot(perpendicular(n),delta)-dot(n,da))/d.length_scale);
            entry(row,second,n,dot(n,db)/d.length_scale);
            ++row;
        }
    }
}

MotionStatus PlanarMechanism::admissible(const std::vector<PlanarPose>& poses) const {
    for(const auto& c:definition_.contacts)if(c.within_trim) {
        const auto& a=poses[c.anchor.body];
        const auto delta=minus(poses[c.point.body].point(c.point.local),a.point(c.anchor.local));
        if(!c.within_trim(rotate(delta,-a.angle)))return MotionStatus::LimitReached;
    }
    for(const auto& p:poses)if(!finite(p.origin)||!std::isfinite(p.angle))return MotionStatus::InvalidInput;
    for(std::size_t i=0;i<definition_.joints.size();++i) {
        const auto& j=definition_.joints[i];const auto value=coordinate(poses,i);
        const double tolerance=j.kind==JointKind::Revolute?definition_.angle_tolerance:definition_.position_tolerance;
        if((j.lower&&value<*j.lower-tolerance)||(j.upper&&value>*j.upper+tolerance))return MotionStatus::LimitReached;
    }
    for(std::size_t i=0;i<definition_.branches.size();++i) {
        const auto& branch=definition_.branches[i];
        const auto a=poses[branch.first.body].point(branch.first.local);
        const auto ab=minus(poses[branch.second.body].point(branch.second.local),a);
        const auto ac=minus(poses[branch.third.body].point(branch.third.local),a);
        const double size=length(ab)*length(ac);
        if(!std::isfinite(size)||size==0||branch_sides_[i]*cross(ab,ac)<=size*1e-10)return MotionStatus::BranchBoundary;
    }
    return MotionStatus::Valid;
}

MotionResult PlanarMechanism::step(std::vector<PlanarPose>& poses,double target) {
    MotionResult result;
    for(std::size_t iteration=0;iteration<40;++iteration) {
        ++result.iterations;evaluate(poses,target,evaluation_);
        result.position_error=evaluation_.position_error;result.angle_error=evaluation_.angle_error;
        qr_=evaluation_.jacobian;rhs_=evaluation_.residual;for(auto& r:rhs_)r=-r;
        if(!solve_qr(qr_,rhs_,rhs_.size(),variables_,correction_,permutation_,reflector_)) {result.status=MotionStatus::Singular;return result;}
        // Leave a numerical margin for the independent, unscaled checks (and
        // coupled link coordinates), rather than stopping at the tolerance edge.
        if(result.position_error<=definition_.position_tolerance*.1&&result.angle_error<=definition_.angle_tolerance*.1) {
            result.status=admissible(poses);return result;
        }
        double step_size=1.;
        for(std::size_t i=0;i<correction_.size();i+=3) {
            const double move=std::hypot(correction_[i],correction_[i+1]);
            if(move>.25)step_size=std::min(step_size,.25/move);
            if(std::abs(correction_[i+2])>.25)step_size=std::min(step_size,.25/std::abs(correction_[i+2]));
        }
        bool improved=false;
        for(int backtrack=0;backtrack<16;++backtrack,step_size*=.5) {
            auto candidate=poses;
            for(std::size_t i=0;i<candidate.size();++i)if(columns_[i]>=0) {
                const auto c=columns_[i];candidate[i].origin[0]+=step_size*correction_[c]*definition_.length_scale;
                candidate[i].origin[1]+=step_size*correction_[c+1]*definition_.length_scale;
                candidate[i].angle+=step_size*correction_[c+2];
            }
            evaluate(candidate,target,trial_evaluation_);
            if(norm2(trial_evaluation_.residual)<norm2(evaluation_.residual)) {
                // Never use a different loop branch as a Newton shortcut.
                const auto state=admissible(candidate);
                if(state==MotionStatus::BranchBoundary)continue;
                poses=std::move(candidate);improved=true;break;
            }
        }
        if(!improved){result.status=MotionStatus::NoConvergence;return result;}
    }
    result.status=MotionStatus::NoConvergence;return result;
}

MotionResult PlanarMechanism::move_to(double target) {
    MotionResult result;
    if(!std::isfinite(target)){result.status=MotionStatus::InvalidInput;return result;}
    const auto& joint=definition_.joints[definition_.driven_joint];
    if((joint.lower&&target<*joint.lower)||(joint.upper&&target>*joint.upper)) {result.status=MotionStatus::LimitReached;return result;}
    if(target==input_)return result;
    const double maximum_step=joint.kind==JointKind::Revolute?.04:definition_.length_scale*.02;
    const double count=std::ceil(std::abs(target-input_)/maximum_step);
    if(!std::isfinite(count)||count>10000){result.status=MotionStatus::InputTooLarge;return result;}
    const auto steps=std::max<std::size_t>(1,static_cast<std::size_t>(count));
    auto candidate=poses_;
    for(std::size_t i=1;i<=steps;++i) {
        auto current=step(candidate,i==steps?target:input_+(target-input_)*static_cast<double>(i)/steps);
        result.iterations+=current.iterations;result.steps=i;
        result.position_error=current.position_error;result.angle_error=current.angle_error;
        if(!current.valid()){result.status=current.status;return result;}
    }
    poses_=std::move(candidate);input_=target;return result;
}

bool PlanarMechanism::restore_pose(const PoseCheckpoint& saved) {
    if(saved.owner_!=this)return false;
    poses_=saved.poses_;input_=saved.input_;return true;
}
void PlanarMechanism::reset() {
    for(std::size_t i=0;i<poses_.size();++i)poses_[i]=definition_.bodies[i].construction;
    input_=coordinate(definition_.driven_joint);
}
} // namespace zima::mechanisms
