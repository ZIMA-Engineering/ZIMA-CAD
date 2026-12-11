#pragma once
#include <zima/kernel/worm_gear_geometry.hpp>
#include <zima/kernel/hypoid_gear_parameters.hpp>

// Common-cutter generation of a perpendicular-axis, uniform-depth hypoid pair.
// Independent equations and finite source-coordinate checks are recorded in
// doc/HYPOID_GEAR_RESEARCH.md. No displayed tessellation defines these surfaces.
namespace zima::kernel::gearing {
namespace hypoid_detail {
template<class S> using V=std::array<S,3>;
template<class S> V<S> cross(const V<S>& a,const V<S>& b){
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
template<class S> S dot(const V<S>& a,const V<S>& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
template<class S> V<S> rotate(S angle,const V<S>& p){
    using detail::sin;using detail::cos;const auto s=sin(angle),c=cos(angle);
    return {c*p[0]-s*p[1],s*p[0]+c*p[1],p[2]};
}
inline double center(double v){return v;}
inline double center(detail::Interval v){return (v.lo+v.hi)/2;}
template<class T> double center(const detail::Jet<T>& v){return center(v.c[0]);}
inline detail::Interval range(double v){return {v,v};}
inline detail::Interval range(detail::Interval v){return v;}
template<class T> detail::Interval range(const detail::Jet<T>& v){return range(v.c[0]);}
inline double atan(double v){return std::atan(v);}
inline detail::Interval atan(detail::Interval v){
    constexpr double guard=8*std::numeric_limits<double>::epsilon();
    return {detail::down(std::atan(v.lo)-guard),detail::up(std::atan(v.hi)+guard)};
}
template<class T> detail::Jet<T> atan(const detail::Jet<T>& v){
    using J=detail::Jet<T>;J d;
    for(unsigned i=0;i<4;++i)d.c[i]=T(i+1)*v.c[i+1];
    d=d/(J(1)+v*v);J result;result.c[0]=atan(v.c[0]);
    for(unsigned i=1;i<5;++i)result.c[i]=d.c[i-1]/T(i);
    return result;
}
// Recenter the angle for derivative/interval evaluation. The selected lift
// remains within pi of the pitch-region root, independent of atan2's cut.
template<class S> S angle(S sine,S cosine,double reference){
    const double at=reference+std::remainder(std::atan2(center(sine),center(cosine))-reference,2*pi);
    const double s=std::sin(at),c=std::cos(at);
    const auto result=S(at)+atan((sine*S(c)-cosine*S(s))/(cosine*S(c)+sine*S(s)));
    const auto interval=range(result);
    require(std::isfinite(interval.lo)&&std::isfinite(interval.hi)&&
        interval.lo>reference-pi&&interval.hi<reference+pi,
        "Hypoid surface interval crosses the selected rolling branch");
    return result;
}
}

struct HypoidPitch {
    HypoidParameters parameters;
    double eta{},xi{},delta1{},delta2{},beta1{},beta2{},beta12{},rm1{},rm2{},R1{},R2{};
    std::array<double,2> addendum{},dedendum{},ratio{};
    std::array<hypoid_detail::V<double>,2> axis{},apex{};
    std::array<std::array<hypoid_detail::V<double>,3>,2> frame{};
    hypoid_detail::V<double> cutter_center{};
    explicit HypoidPitch(HypoidParameters input):parameters(input){
        const auto& p=parameters;
        for(double value:{p.module,p.offset,p.cutter_radius,p.pinion_spiral_degrees,p.pressure_degrees,
                p.working_depth_factor,p.wheel_addendum_factor,p.clearance_factor,p.cutter_point_width,p.cutter_corner_factor})
            require(std::isfinite(value),"Hypoid parameters must be finite");
        require(p.module>1e-6&&(p.spiral_bevel?p.offset==0:p.offset>0)&&p.cutter_radius>0&&p.pinion_teeth>=2&&p.pinion_teeth<=1000&&
            p.wheel_teeth>=2&&p.wheel_teeth<=1000&&p.pinion_spiral_degrees>0&&p.pinion_spiral_degrees<90&&
            p.pressure_degrees>0&&p.pressure_degrees<90&&p.working_depth_factor>0&&
            p.wheel_addendum_factor>0&&p.wheel_addendum_factor<1&&p.clearance_factor>=0&&
            p.cutter_point_width>0&&p.cutter_corner_factor>=0,"Invalid hypoid gear or generating cutter parameters");
        beta1=p.pinion_spiral_degrees*pi/180;
        if(p.spiral_bevel) {
            // Perpendicular, intersecting axes. Equal normal pitch and a common
            // spiral angle give one pitch apex and equal cone distances.
            delta1=std::atan(double(p.pinion_teeth)/p.wheel_teeth);delta2=pi/2-delta1;
            beta2=beta1;beta12=0;
            rm1=p.module*p.pinion_teeth/(2*std::cos(beta1));rm2=p.module*p.wheel_teeth/(2*std::cos(beta1));
            R1=rm1/std::sin(delta1);R2=rm2/std::sin(delta2);
        } else {
        // Solve in module units: uniform scaling leaves the angular solution
        // and branch selection unchanged. No rounded published setting is used.
        const double wanted_rm1=p.pinion_teeth/(2*std::cos(beta1));
        const auto geometry=[&](double e,double x){
            require(e>0&&e<pi/2&&x>0&&x<pi/2,"Hypoid pitch branch is unresolved");
            const double d1=std::atan(std::sin(e)/std::tan(x)),d2=std::atan(std::sin(x)/std::tan(e));
            const double b12=std::acos(std::cos(e)*std::cos(x)),b2=beta1-b12;
            const double r2=p.wheel_teeth/(2*std::cos(b2));
            const double r1=(p.offset/p.module-r2*std::sin(x))/std::sin(e);
            require(r1>0&&r2>0,"Hypoid pitch branch is unresolved");
            const double q1=std::tan(beta1)*std::cos(d1)/r1+std::tan(b2)*std::cos(d2)/r2;
            const double q2=std::sin(d1)/(r1*std::cos(beta1))-std::sin(d2)/(r2*std::cos(b2));
            const double a=(r2/std::sin(d2)*std::sin(b2)-r1/std::sin(d1)*std::sin(beta1))/
                (r1/std::cos(d1)+r2/std::cos(d2));
            const double radius=(std::tan(beta1)-std::tan(b2))/(q2-q1*a);
            require(std::isfinite(radius),"Hypoid pitch branch is unresolved");
            return std::array{r1,r2,d1,d2,b12,b2,radius};
        };
        const auto residual=[&](const std::array<double,2>& x){
            const auto v=geometry(x[0],x[1]);
            return std::array{v[0]-wanted_rm1,std::abs(v[6])-p.cutter_radius/p.module};
        };
        std::vector<std::array<double,2>> solutions;
        for(double e:{2.,5.,10.,20.,35.})for(double x:{5.,15.,30.,45.,65.}) {
            std::array<double,2> q{e*pi/180,x*pi/180};
            try {
                for(unsigned iteration=0;iteration<60;++iteration){
                    const auto f=residual(q);const double norm=std::hypot(f[0],f[1]);
                    if(norm<1e-10){
                        if(std::ranges::none_of(solutions,[&](auto s){return std::hypot(s[0]-q[0],s[1]-q[1])<1e-7;}))solutions.push_back(q);
                        break;
                    }
                    std::array<std::array<double,2>,2> j;constexpr double h=1e-6;
                    for(unsigned axis=0;axis<2;++axis){auto a=q,b=q;a[axis]-=h;b[axis]+=h;
                        const auto fa=residual(a),fb=residual(b);for(unsigned row=0;row<2;++row)j[row][axis]=(fb[row]-fa[row])/(2*h);}
                    const double determinant=j[0][0]*j[1][1]-j[0][1]*j[1][0];
                    require(std::isfinite(determinant)&&determinant!=0,"Hypoid pitch branch is unresolved");
                    const std::array step{(-f[0]*j[1][1]+f[1]*j[0][1])/determinant,
                        (-f[1]*j[0][0]+f[0]*j[1][0])/determinant};
                    bool accepted=false;
                    for(unsigned backtrack=0;backtrack<25;++backtrack){
                        const double factor=std::ldexp(1.,-int(backtrack));
                        const std::array candidate{q[0]+factor*step[0],q[1]+factor*step[1]};
                        try{const auto next=residual(candidate);if(std::hypot(next[0],next[1])<norm){q=candidate;accepted=true;break;}}
                        catch(const std::invalid_argument&){}
                    }
                    if(!accepted)break;
                }
            }catch(const std::invalid_argument&){}
        }
        require(solutions.size()==1,"Hypoid pitch geometry has no unique solution");
        eta=solutions[0][0];xi=solutions[0][1];const auto v=geometry(eta,xi);
        rm1=v[0]*p.module;rm2=v[1]*p.module;delta1=v[2];delta2=v[3];beta12=v[4];beta2=v[5];
        R1=rm1/std::sin(delta1);R2=rm2/std::sin(delta2);
        }
        const double depth=p.working_depth_factor*p.module;
        addendum={depth*(1-p.wheel_addendum_factor),depth*p.wheel_addendum_factor};
        dedendum={p.clearance_factor*depth+addendum[1],p.clearance_factor*depth+addendum[0]};
        const hypoid_detail::V<double> x1{std::cos(beta12),-std::sin(beta12),0},x2{1,0,0};
        axis[0]={std::cos(delta1)*x1[0],std::cos(delta1)*x1[1],-std::sin(delta1)};
        axis[1]={std::cos(delta2),0,std::sin(delta2)};
        apex[0]={R2-R1*x1[0],-R1*x1[1],0};apex[1]={0,0,0};
        ratio={-static_cast<double>(p.wheel_teeth)/(double(p.pinion_teeth)*std::sin(delta2)),1/std::sin(delta2)};
        for(unsigned member=0;member<2;++member){
            const auto& x=member?x2:x1;const double d=member?delta2:delta1;
            for(unsigned i=0;i<3;++i)frame[member][0][i]=(x[i]-axis[member][i]*std::cos(d))/std::sin(d);
            frame[member][1]=hypoid_detail::cross(axis[member],frame[member][0]);frame[member][2]=axis[member];
        }
        cutter_center={R2-p.cutter_radius*std::sin(beta2),p.cutter_radius*std::cos(beta2),0};
    }
};

struct HypoidEnvelope {
    HypoidPitch pitch;
    unsigned member{}; // 0 pinion, 1 wheel
    double alpha{},rho{},foot[2]{},join_height{},outer_height{};
    std::array<int,2> branch_sign{};std::array<double,2> phase_reference{};
    explicit HypoidEnvelope(HypoidParameters parameters,unsigned selected):pitch(parameters),member(selected){
        require(member<2,"Invalid hypoid gear member");
        alpha=parameters.pressure_degrees*pi/180;rho=parameters.module*parameters.cutter_corner_factor;
        const double h=pitch.dedendum[member],shift=rho*(1/std::cos(alpha)-std::tan(alpha));
        for(int side:{-1,1}){
            const auto i=side<0?0:1;
            foot[i]=parameters.cutter_radius+side*(member?parameters.cutter_point_width/2-shift:
                parameters.cutter_point_width/2+(pitch.dedendum[0]+pitch.dedendum[1])*std::tan(alpha)+shift);
            const double theta=pitch.beta2-pi/2;
            const auto [q,n]=cutter(2,0.,theta,side);const auto abc=coefficients(q,n);
            require(std::isfinite(abc[2])&&std::hypot(abc[0],abc[1])>std::abs(abc[2]),
                "Hypoid generating cutter has no regular pitch contact");
            const double angle=std::atan2(abc[1],abc[0]),opening=std::acos(-abc[2]/std::hypot(abc[0],abc[1]));
            const double positive=std::remainder(angle+opening,2*pi),negative=std::remainder(angle-opening,2*pi);
            branch_sign[i]=std::abs(positive)<std::abs(negative)?1:-1;
            phase_reference[i]=branch_sign[i]>0?positive:negative;
        }
        require(foot[0]>0&&foot[0]<parameters.cutter_radius&&foot[1]>parameters.cutter_radius,
            "Invalid hypoid gear or generating cutter parameters");
        join_height=(member?1:-1)*(h-rho+rho*std::sin(alpha));
        outer_height=(member?-1:1)*(pitch.addendum[member]+parameters.module);
    }
    // Branch 0: cutter floor radius; 1: circular corner angle; 2: common-plane
    // height on the straight cutter flank. Theta is the cutter azimuth.
    template<class S> std::pair<hypoid_detail::V<S>,hypoid_detail::V<S>> cutter(unsigned branch,S u,S theta,int side)const{
        using detail::sin;using detail::cos;
        const auto& p=pitch.parameters;const unsigned i=side<0?0:1;
        S r,z,nr,nz;
        if(branch==0){r=S(p.cutter_radius)+S(side)*u;z=S((member?1:-1)*pitch.dedendum[member]);nr=S(0);nz=S(side);}
        else if(branch==1){
            r=S(foot[i])+S((member?1:-1)*side*rho)*cos(u);
            z=S((member?1:-1)*(pitch.dedendum[member]-rho))+S((member?1:-1)*rho)*sin(u);
            nr=cos(u);nz=S(side)*sin(u);
        } else {
            r=S(p.cutter_radius+side*(p.cutter_point_width/2+pitch.dedendum[1]*std::tan(alpha)))-S(side*std::tan(alpha))*u;
            z=u;nr=S(1);nz=S(side*std::tan(alpha));
        }
        return {{{S(pitch.cutter_center[0])+r*cos(theta),S(pitch.cutter_center[1])+r*sin(theta),z}},
            {{nr*cos(theta),nr*sin(theta),nz}}};
    }
    template<class S> std::array<S,3> coefficients(const hypoid_detail::V<S>& q,const hypoid_detail::V<S>& n)const{
        const auto h=hypoid_detail::cross(q,n);const auto& w=pitch.axis[member];
        const auto v=hypoid_detail::cross(w,pitch.apex[member]);const double k=pitch.ratio[member];
        return {S(k)*(-S(w[0])*h[0]-S(w[1])*h[1]+S(v[0])*n[0]+S(v[1])*n[1]),
            S(k)*(-S(w[1])*h[0]+S(w[0])*h[1]+S(v[1])*n[0]-S(v[0])*n[1]),
            S(1-k*w[2])*h[2]+S(k*v[2])*n[2]};
    }
    template<class S> S phase(const hypoid_detail::V<S>& q,const hypoid_detail::V<S>& n,int side)const{
        using worm_detail::sqrt;const auto c=coefficients(q,n);const unsigned i=side<0?0:1;
        const auto radius=c[0]*c[0]+c[1]*c[1],a=-c[2]/radius;
        const auto discriminant=radius-c[2]*c[2];const auto interval=hypoid_detail::range(discriminant);
        require(std::isfinite(interval.lo)&&std::isfinite(interval.hi)&&interval.lo>0,
            "Hypoid surface interval crosses a contact singularity");
        const auto b=S(branch_sign[i])*sqrt(discriminant)/radius;
        return hypoid_detail::angle(a*c[1]+b*c[0],a*c[0]-b*c[1],phase_reference[i]);
    }
    template<class S> hypoid_detail::V<S> point(unsigned branch,S u,S theta,int side)const{
        const auto [q,n]=cutter(branch,u,theta,side);const auto psi=phase(q,n,side);
        auto common=hypoid_detail::rotate(psi,q);
        for(unsigned i=0;i<3;++i)common[i]=common[i]-S(pitch.apex[member][i]);
        hypoid_detail::V<S> local{};
        for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)local[row]=local[row]+S(pitch.frame[member][row][col])*common[col];
        return hypoid_detail::rotate(-S(pitch.ratio[member])*psi,local);
    }
};

// Rectangular generating domains, not yet trimmed gear blanks. One theta grid
// is shared by both flanks and all cutter branches so adjoining patches have
// the same boundary subdivision. The normalized first parameter follows the
// floor, circular corner and straight flank in that order.
struct HypoidSurfaceGrid {
    HypoidEnvelope envelope;
    std::array<std::vector<double>,3> u{{{0,1},{0,1},{0,1}}};
    std::vector<double> v;
    double tolerance{},max_bound{};
    explicit HypoidSurfaceGrid(HypoidParameters p,unsigned member,double low,double high,double budget)
        :envelope(p,member),v{low,high},tolerance(budget){
        require(std::isfinite(low)&&std::isfinite(high)&&std::isfinite(budget)&&high>low&&budget>0,
            "Invalid hypoid surface interval");
        for(unsigned iteration=0;;++iteration){
            require(iteration<30,"Hypoid surface precision could not be reached");
            std::array<std::vector<double>,3> split_u;std::vector<double> split_v;max_bound=0;
            for(unsigned branch=0;branch<3;++branch)for(std::size_t i=1;i<u[branch].size();++i)
            for(std::size_t j=1;j<v.size();++j)for(int side:{-1,1}){
                const double a=u[branch][i-1],b=u[branch][i],c=v[j-1],d=v[j];SurfaceBounds e;
                try{e=bounds(branch,a,b,c,d,side);}catch(const std::invalid_argument&){e={INFINITY,INFINITY,INFINITY};}
                if(!std::isfinite(e.u)||!std::isfinite(e.v)||!std::isfinite(e.total))e={INFINITY,INFINITY,INFINITY};
                if(e.total>tolerance){
                    if(e.u>=e.v)split_u[branch].push_back((a+b)/2);
                    if(e.v>=e.u)split_v.push_back((c+d)/2);
                }else max_bound=std::max(max_bound,e.total);
            }
            if(split_v.empty()&&std::ranges::all_of(split_u,[](const auto& a){return a.empty();}))break;
            const auto merge=[](auto& target,const auto& added){target.insert(target.end(),added.begin(),added.end());std::ranges::sort(target);target.erase(std::unique(target.begin(),target.end()),target.end());};
            merge(v,split_v);for(unsigned branch=0;branch<3;++branch)merge(u[branch],split_u[branch]);
            std::size_t cells=0;for(const auto& branch:u)cells+=(branch.size()-1)*(v.size()-1);
            require(cells<=100000,"Hypoid surface subdivision exceeds capacity");
        }
    }
    template<class S> std::array<S,3> point(unsigned branch,S t,S theta,int side)const{
        const auto& g=envelope;const unsigned flank=side<0?0:1;
        const double a=branch==0?0:branch==1?pi/2:g.join_height;
        const double b=branch==0?side*(g.foot[flank]-g.pitch.parameters.cutter_radius):branch==1?g.alpha:g.outer_height;
        return g.point(branch,S(a)+S(b-a)*t,theta,side);
    }
    SurfaceBounds bounds(unsigned branch,double a,double b,double c,double d,int side)const{
        return surface_bounds([&](auto x,auto y){return point(branch,x,y,side);},a,b,c,d);
    }
    SurfacePatch patch(unsigned branch,double a,double b,double c,double d,int side)const{
        return surface_patch([&](auto x,auto y){return point(branch,x,y,side);},a,b,c,d);
    }
};
}
