#include <zima/kernel/hypoid_gear_geometry.hpp>
#include <zima/kernel/face_milled_gear_domain.hpp>
#include <chrono>
#include <iostream>

using namespace zima::kernel::gearing;
namespace {
using V=std::array<double,3>;
V sub(V a,V b){for(unsigned i=0;i<3;++i)a[i]-=b[i];return a;}
V scale(V a,double s){for(auto& x:a)x*=s;return a;}
double dot(V a,V b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
V cross(V a,V b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
double length(V a){return std::sqrt(dot(a,a));}
V rotated(V a,double angle){return {a[0]*std::cos(angle)-a[1]*std::sin(angle),
    a[0]*std::sin(angle)+a[1]*std::cos(angle),a[2]};}
V local(const HypoidPitch& p,unsigned member,V a){return {
    dot(p.frame[member][0],a),dot(p.frame[member][1],a),dot(p.frame[member][2],a)};}
V world(const HypoidPitch& p,unsigned member,V a){V result{};
    for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)
        result[col]+=p.frame[member][row][col]*a[row];return result;}
struct PitchFixture{double cutter,module,delta1,delta2,beta2,R1,R2;};
// Independently solved common-cutter cases in HYPOID_GEAR_RESEARCH.md and its
// Python research fixture; these values are not calculated by this test.
constexpr std::array fixtures{
    PitchFixture{76.2,2.968945886789569,13.662519922905435,74.01241631174652,33.03995066104437,74.35487342888621,176.83991953861164},
    PitchFixture{95.25,2.96179995294723,9.582348260813305,78.77123688014517,33.251382275231634,105.2506068588696,173.31773050762033},
    PitchFixture{114.3,2.9604292416437894,6.876076145932831,81.9322159959124,33.29180248255112,146.27542677482631,171.69935548423786},
    PitchFixture{133.35,2.9610981597522397,4.942819527099725,84.1942059307359,33.272082526148594,203.29713300191756,170.87651374900784},
    PitchFixture{152.4,2.9625106327855804,3.4900595715395015,85.89682353350194,33.23040827141994,287.87904957628837,170.43686076281512},
    PitchFixture{177.8,2.9647180753310494,2.0330079944046258,87.60740884700179,33.165186044028225,494.3674077804208,170.148329079867}};
struct ContactFixture{int side;double phase,height,theta;};
#include "hypoid_contact_fixture.inc"
V patch_value(const SurfacePatch& patch,double u,double v){
    std::array<V,4> rows{};
    for(unsigned row=0;row<4;++row){
        auto curve=patch.poles[row];
        for(unsigned size=3;size>0;--size)for(unsigned j=0;j<size;++j)for(unsigned axis=0;axis<3;++axis)
            curve[j][axis]=(1-v)*curve[j][axis]+v*curve[j+1][axis];
        rows[row]=curve[0];
    }
    for(unsigned size=3;size>0;--size)for(unsigned i=0;i<size;++i)for(unsigned axis=0;axis<3;++axis)
        rows[i][axis]=(1-u)*rows[i][axis]+u*rows[i+1][axis];
    return rows[0];
}
void verify_finite_domains(){
    std::size_t cases{},samples{};double residual{};
    const auto start=std::chrono::steady_clock::now();
    for(bool bevel:{false,true})for(unsigned member=0;member<2;++member)
    for(const auto widths:std::array<std::array<double,2>,4>{{{.5,.5},{2.5,2.5},{0,5},{6,12}}}){
        HypoidParameters p;
        if(bevel){p.spiral_bevel=true;p.offset=0;p.module=2;p.pinion_teeth=20;p.wheel_teeth=40;
            p.pinion_spiral_degrees=35;p.cutter_radius=50;p.cutter_point_width=1.5;}
        const FaceMilledGearDomain d(p,member,widths[0],widths[1]);
        const auto& pitch=d.envelope.pitch;
        if(bevel){
            require(std::abs(dot(pitch.axis[0],pitch.axis[1]))<1e-12&&length(sub(pitch.apex[0],pitch.apex[1]))<1e-12,
                "Spiral bevel axes lost their common perpendicular intersection");
            require(std::abs(pitch.delta1+pitch.delta2-pi/2)<1e-12&&std::abs(pitch.R1-pitch.R2)<1e-12,
                "Spiral bevel pitch cones do not share their cone distance");
            require(std::abs(std::tan(pitch.delta1)-double(p.pinion_teeth)/p.wheel_teeth)<1e-12&&
                std::abs(2*pitch.rm1*std::cos(pitch.beta1)/p.pinion_teeth-p.module)<1e-12&&
                std::abs(2*pitch.rm2*std::cos(pitch.beta2)/p.wheel_teeth-p.module)<1e-12,
                "Spiral bevel normal pitch differs between members");
        }
        for(unsigned branch=0;branch<3;++branch)for(int side:{-1,1})for(unsigned i=0;i<=24;++i){
            const double t=double(i)/24;
            require(d.along(d.point(branch,t,d.theta_low,side))<d.low&&
                d.along(d.point(branch,t,d.theta_high,side))>d.high,"Generating domain ends inside authored face width");
            for(double s:{d.low,(d.low+d.high)*.5,d.high}){
                const double theta=d.theta_at(branch,t,side,s);
                const auto q=d.point(branch,t,theta,side);
                const double r=std::hypot(q[0],q[1]);
                const double error=std::abs(r*std::sin(d.delta)+q[2]*std::cos(d.delta)-d.radius-s);
                require(error<1e-8*p.module,"Finite generated edge left its normal-section boundary");
                residual=std::max(residual,error);++samples;
            }
        }
        ++cases;
    }
    std::cout<<"face-milled finite domains="<<cases<<" boundary samples="<<samples<<" worst equation residual="<<residual
        <<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
void verify_surfaces(){
    for(unsigned member=0;member<2;++member){
        const auto started=std::chrono::steady_clock::now();
        HypoidParameters p;const double theta=HypoidPitch(p).beta2-pi/2;
        HypoidSurfaceGrid grid(p,member,theta-.025,theta+.025,.0005*p.module);
        std::size_t cells{},samples{},seams{};double measured{},ratio{},seam_error{};
        for(unsigned branch=0;branch<3;++branch)for(std::size_t i=1;i<grid.u[branch].size();++i)
        for(std::size_t j=1;j<grid.v.size();++j)for(int side:{-1,1}){
            const double a=grid.u[branch][i-1],b=grid.u[branch][i],c=grid.v[j-1],d=grid.v[j];
            const auto patch=grid.patch(branch,a,b,c,d,side);++cells;
            require(std::isfinite(patch.error_bound)&&patch.error_bound<=grid.tolerance,
                "Hypoid patch exceeds its requested approximation budget");
            for(double u:{0.,.13,.37,.71,.89,1.})for(double v:{0.,.17,.43,.67,.91,1.}){
                const double error=length(sub(grid.point(branch,a+(b-a)*u,c+(d-c)*v,side),patch_value(patch,u,v)));
                require(error<=patch.error_bound+1e-10*p.module,"Hypoid surface exceeds its derivative bound");
                measured=std::max(measured,error);ratio=std::max(ratio,error/patch.error_bound);++samples;
            }
        }
        for(int side:{-1,1})for(std::size_t j=1;j<grid.v.size();++j)for(unsigned branch=0;branch<2;++branch){
            const auto left=grid.patch(branch,grid.u[branch][grid.u[branch].size()-2],1,grid.v[j-1],grid.v[j],side);
            const auto right=grid.patch(branch+1,0,grid.u[branch+1][1],grid.v[j-1],grid.v[j],side);
            for(unsigned pole=0;pole<4;++pole){const double error=length(sub(left.poles[3][pole],right.poles[0][pole]));
                require(error<1e-10*p.module,"Hypoid branches do not share their boundary curve");
                seam_error=std::max(seam_error,error);++seams;
            }
        }
        std::cout<<"bounded-hypoid member="<<member<<" cells="<<cells<<" samples="<<samples<<" seams="<<seams
            <<" error="<<measured<<" bound="<<grid.max_bound<<" ratio="<<ratio<<" seam error="<<seam_error
            <<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
    }
    bool rejected{};try{
        static_cast<void>(hypoid_detail::angle(detail::Interval(-.01,.01),detail::Interval(-1,-.999),0));
    }catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Hypoid patch accepted a discontinuous rolling branch");
}
}
int main(){try{
    const auto started=std::chrono::steady_clock::now();
    std::size_t pitches{},samples{},interval_checks{},joins{},negative_cases{},bounded_samples{};
    double worst_velocity{},worst_normal{},worst_derivative{},worst_pitch{};
    for(const auto& f:fixtures)for(double size:{.01,1.,100.}){
        HypoidParameters parameters;parameters.module=f.module*size;
        parameters.offset*=size;parameters.cutter_radius=f.cutter*size;
        parameters.cutter_point_width*=size;
        const HypoidPitch p(parameters);
        const double angular=std::max({std::abs(p.delta1-f.delta1*pi/180),
            std::abs(p.delta2-f.delta2*pi/180),std::abs(p.beta2-f.beta2*pi/180)});
        worst_pitch=std::max(worst_pitch,angular);
        require(angular<2e-10&&std::abs(p.R1/size-f.R1)<2e-7&&std::abs(p.R2/size-f.R2)<2e-7,
            "Native hypoid pitch disagrees with independent fixture");
        require(std::abs(dot(p.axis[0],p.axis[1]))<1e-12,
            "Hypoid axes are not perpendicular");
        const auto axis_cross=cross(p.axis[0],p.axis[1]);
        require(std::abs(std::abs(dot(sub(p.apex[0],p.apex[1]),axis_cross))/length(axis_cross)-parameters.offset)<1e-9*size,
            "Hypoid axes lost the authored shortest distance");
        require(std::abs(2*p.rm1*std::cos(p.beta1)/parameters.pinion_teeth-parameters.module)<1e-9*size&&
            std::abs(2*p.rm2*std::cos(p.beta2)/parameters.wheel_teeth-parameters.module)<1e-9*size,
            "Hypoid members have different normal circular pitches");
        require(p.ratio[0]<0&&p.ratio[1]>0&&
            std::abs(p.ratio[0]/p.ratio[1]+double(parameters.wheel_teeth)/parameters.pinion_teeth)<1e-12,
            "Hypoid pinion rolling ratio lost its negative sign or tooth-count ratio");
        for(unsigned member=0;member<2;++member){
            for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b)
                require(std::abs(dot(p.frame[member][a],p.frame[member][b])-(a==b?1.:0.))<1e-12,
                    "Hypoid member frame is not orthonormal");
            require(dot(cross(p.frame[member][0],p.frame[member][1]),p.frame[member][2])>1-1e-12,
                "Hypoid member frame changed handedness");
            const HypoidEnvelope envelope(parameters,member);
            for(double angle_offset:{-.05,0.,.05}){
                const double theta=p.beta2-pi/2+angle_offset;
                require(length(sub(envelope.point(0,0.,theta,-1),envelope.point(0,0.,theta,1)))<1e-9*size,
                    "Hypoid floor sides do not share their authored center seam");
                for(int side:{-1,1}){
                    const double foot=std::abs(envelope.foot[side<0?0:1]-parameters.cutter_radius);
                    require(length(sub(envelope.point(0,foot,theta,side),envelope.point(1,pi/2,theta,side)))<1e-9*size&&
                        length(sub(envelope.point(1,envelope.alpha,theta,side),envelope.point(2,envelope.join_height,theta,side)))<1e-9*size,
                        "Hypoid floor/corner/flank boundaries are disconnected");
                    ++joins;
                }
            }
            for(int side:{-1,1})for(unsigned branch=0;branch<3;++branch){
                const double start=branch==0?0:branch==1?envelope.alpha:envelope.join_height;
                const double end=branch==0?std::abs(envelope.foot[side<0?0:1]-parameters.cutter_radius):
                    branch==1?pi/2:envelope.outer_height;
                const double midpoint=(start+end)/2,half_width=std::abs(end-start)*.03,theta0=p.beta2-pi/2;
                const auto patch=surface_patch([&](auto u,auto theta){return envelope.point(branch,u,theta,side);},
                    midpoint-half_width,midpoint+half_width,theta0-.002,theta0+.002);
                require(std::isfinite(patch.error_bound),"Hypoid scaled surface bound is not finite");
                for(double u:{.13,.37,.71,.89})for(double v:{.17,.43,.67,.91}){
                    const auto exact=envelope.point(branch,midpoint+half_width*(2*u-1),theta0+.002*(2*v-1),side);
                    require(length(sub(exact,patch_value(patch,u,v)))<=patch.error_bound+1e-10*parameters.module,
                        "Scaled hypoid surface exceeds its derivative bound");++bounded_samples;
                }
                for(double fraction:{.15,.5,.85})for(double angle_offset:{-.05,0.,.05}){
                    const double u=start+(end-start)*fraction,theta=p.beta2-pi/2+angle_offset;
                    const auto [q,n]=envelope.cutter(branch,u,theta,side);
                    const double phase=envelope.phase(q,n,side);
                    const auto world=rotated(q,phase),normal=rotated(n,phase);
                    // Direct physical velocities, independent of the algebraic
                    // A/B/D coefficients used by the production root equation.
                    const auto relative=sub(cross({0,0,1},world),
                        scale(cross(p.axis[member],sub(world,p.apex[member])),p.ratio[member]));
                    const double residual=std::abs(dot(relative,normal))/length(normal)/parameters.module;
                    require(std::isfinite(residual)&&residual<1e-9,"Hypoid envelope violates normal velocity");
                    worst_velocity=std::max(worst_velocity,residual);
                    const auto normal_local=rotated(local(p,member,normal),-p.ratio[member]*phase);
                    const double h=std::abs(end-start)*1e-5,ht=1e-6;
                    const auto du=scale(sub(envelope.point(branch,u+h,theta,side),envelope.point(branch,u-h,theta,side)),.5/h);
                    const auto dv=scale(sub(envelope.point(branch,u,theta+ht,side),envelope.point(branch,u,theta-ht,side)),.5/ht);
                    const auto normal_fd=cross(du,dv);
                    const double normal_error=length(cross(normal_fd,normal_local))/(length(normal_fd)*length(normal_local));
                    require(std::isfinite(normal_error)&&normal_error<2e-6,"Hypoid generated normal disagrees with finite differences");
                    worst_normal=std::max(worst_normal,normal_error);
                    using J=detail::Jet<double>;
                    const auto jet=envelope.point(branch,J::variable(u),J(theta),side);
                    const auto theta_jet=envelope.point(branch,J(u),J::variable(theta),side);
                    for(unsigned axis=0;axis<3;++axis){
                        const double error=std::max(std::abs(jet[axis].c[1]-du[axis])/(1+std::abs(du[axis])),
                            std::abs(theta_jet[axis].c[1]-dv[axis])/(1+std::abs(dv[axis])));
                        require(std::isfinite(error)&&error<3e-6,"Hypoid analytic first derivative disagrees with finite differences");
                        worst_derivative=std::max(worst_derivative,error);
                    }
                    using I=detail::Interval;using IJ=detail::Jet<I>;
                    const auto bounds=envelope.point(branch,IJ::variable(I{u-h,u+h}),IJ(theta),side);
                    for(double offset:{-h,0.,h}){
                        const auto exact=envelope.point(branch,J::variable(u+offset),J(theta),side);
                        for(unsigned axis=0;axis<3;++axis)for(unsigned order=0;order<5;++order){
                            const auto bound=bounds[axis].c[order];const double value=exact[axis].c[order];
                            require(std::isfinite(value)&&value>=bound.lo&&value<=bound.hi,
                                "Hypoid interval derivatives do not enclose sampled derivatives");
                            ++interval_checks;
                        }
                    }
                    ++samples;
                }
            }
        }
        ++pitches;
    }
    for(unsigned invalid=0;invalid<12;++invalid){
        HypoidParameters p;
        switch(invalid){
        case 0:p.module=0;break;
        case 1:p.offset=0;break;
        case 2:p.cutter_radius=-1;break;
        case 3:p.pinion_teeth=1;break;
        case 4:p.wheel_teeth=1001;break;
        case 5:p.pinion_spiral_degrees=90;break;
        case 6:p.pressure_degrees=0;break;
        case 7:p.working_depth_factor=0;break;
        case 8:p.wheel_addendum_factor=1;break;
        case 9:p.cutter_corner_factor=-.1;break;
        case 10:p.cutter_point_width=0;break;
        default:p.offset=std::numeric_limits<double>::quiet_NaN();break;
        }
        bool rejected{};try{static_cast<void>(HypoidPitch(p));}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Invalid hypoid input was accepted");++negative_cases;
    }
    std::size_t working_contacts{};
    double worst_contact{},worst_contact_normal{};
    const std::array members{HypoidEnvelope(HypoidParameters{},0),HypoidEnvelope(HypoidParameters{},1)};
    for(const auto& contact:contact_fixtures){
        std::array<V,2> points,normals;V wrong_pinion{};
        for(unsigned member=0;member<2;++member){
            const auto& envelope=members[member];const auto& p=envelope.pitch;
            const auto [q,n]=envelope.cutter(2,contact.height,contact.theta,contact.side);
            const auto phase=envelope.phase(q,n,contact.side);
            require(std::abs(phase-contact.phase)<1e-10,"Hypoid envelope changed the independently selected contact branch");
            const auto position=envelope.point(2,contact.height,contact.theta,contact.side);
            points[member]=world(p,member,rotated(position,p.ratio[member]*contact.phase));
            for(unsigned axis=0;axis<3;++axis)points[member][axis]+=p.apex[member][axis];
            const auto normal_local=rotated(local(p,member,rotated(n,phase)),-p.ratio[member]*phase);
            normals[member]=world(p,member,rotated(normal_local,p.ratio[member]*contact.phase));
            if(member==0){
                wrong_pinion=world(p,member,rotated(position,p.ratio[member]*contact.phase+.001));
                for(unsigned axis=0;axis<3;++axis)wrong_pinion[axis]+=p.apex[member][axis];
            }
        }
        const double position_error=length(sub(points[0],points[1]));
        const double normal_error=length(cross(normals[0],normals[1]))/(length(normals[0])*length(normals[1]));
        require(position_error<1e-8&&normal_error<1e-9,"Hypoid members do not share the predicted contact position and normal");
        require(length(sub(wrong_pinion,points[1]))>1e-4,"Hypoid contact check accepted a deliberately wrong pinion phase");
        worst_contact=std::max(worst_contact,position_error);worst_contact_normal=std::max(worst_contact_normal,normal_error);
        if(contact.height>=members[0].join_height&&contact.height<=members[0].pitch.addendum[0]&&
           contact.height>=-members[1].pitch.addendum[1]&&contact.height<=members[1].join_height)++working_contacts;
    }
    std::cout<<"Hypoid pitch cases="<<pitches<<" surface samples="<<samples<<" interval checks="<<interval_checks
        <<" joined boundaries="<<joins<<" invalid inputs="<<negative_cases
        <<" worst pitch radians="<<worst_pitch<<" velocity/module="<<worst_velocity
        <<" normal sine="<<worst_normal<<" derivative relative="<<worst_derivative
        <<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<'\n';
    std::cout<<"Hypoid paired contacts="<<contact_fixtures.size()<<" within both working heights="<<working_contacts
        <<" worst position mm="<<worst_contact<<" normal sine="<<worst_contact_normal
        <<" wrong-phase controls="<<contact_fixtures.size()<<" scaled surface samples="<<bounded_samples<<std::endl;
    verify_finite_domains();
    verify_surfaces();
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
