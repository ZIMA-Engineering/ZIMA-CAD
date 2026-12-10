#include <zima/document/worm_gear_geometry.hpp>
#include <chrono>
#include <iostream>

using namespace zima::document::gear_geometry;
using V=std::array<double,3>;
static V sub(V a,V b){for(unsigned i=0;i<3;++i)a[i]-=b[i];return a;}
static V scale(V a,double s){for(auto& x:a)x*=s;return a;}
static double dot(V a,V b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
static V cross3(V a,V b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
static double norm3(V a){return std::sqrt(dot(a,a));}
static V rotate3(V a,double p){return {a[0]*std::cos(p)-a[1]*std::sin(p),a[0]*std::sin(p)+a[1]*std::cos(p),a[2]};}
static V patch_value(const WormSurfacePatch& p,double u,double v){
    const auto basis=[](double t){return std::array{std::pow(1-t,3),3*t*(1-t)*(1-t),3*t*t*(1-t),t*t*t};};
    const auto bu=basis(u),bv=basis(v);V r{};
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)for(unsigned a=0;a<3;++a)r[a]+=bu[i]*bv[j]*p.poles[i][j][a];
    return r;
}
int main(){try{
    unsigned samples=0;double worst_velocity=0,worst_normal=0;
    for(double m:{.1,2.,10.})for(unsigned starts:{1u,2u,4u})for(unsigned teeth:{30u,40u,60u})for(int hand:{-1,1}){
        WormParameters p;p.module=m;p.starts=starts;p.wheel_teeth=teeth;p.hand=hand;
        WormWheelEnvelope g(p);const WormProfile worm(p);
        for(bool root:{false,true})for(unsigned i=0;i<=24;++i){
            const double a=root?pi/2:worm.join,b=root?worm.alpha:m,u=a+(b-a)*i/24;
            const auto q=worm.point(root,u);const double r=norm(q);
            const double z=std::atan2(q.x,q.y)*worm.p;
            const double error=root?std::hypot(r-worm.rc,z-worm.zc)-worm.rho:
                z-(pi*m/4+(r-worm.r)*std::tan(worm.alpha));
            require(std::abs(error)<m*1e-10,"Worm section does not retain its authored axial profile");
        }
        for(int side:{-1,1})for(double w:{-2*m,0.,2*m})for(unsigned branch=0;branch<3;++branch){
            const double a=branch==0?0:branch==1?g.alpha:-m;
            const double b=branch==0?g.zc:branch==1?pi/2:g.join;
            for(unsigned i=1;i<20;++i){
                const double u=a+(b-a)*i/20;const auto q=g.profile(branch,u,side);
                const double theta=pi-std::asin(w/q[0]),x=q[0]*std::cos(theta),y=w;
                const V local_normal{g.p*q[2]*std::sin(theta)-q[0]*q[3]*std::cos(theta),
                    -g.p*q[2]*std::cos(theta)-q[0]*q[3]*std::sin(theta),q[0]*q[2]};
                const double t=(g.E+x-g.r2)*local_normal[2]/local_normal[0],phi=(q[1]+g.p*theta-t)/g.p;
                const V world{g.E+x,-t,y},normal{local_normal[0],-local_normal[2],local_normal[1]};
                const auto worm_velocity=cross3({0,-1,0},{x,-t,y});
                const auto wheel_velocity=cross3({0,0,g.p/g.r2},world);
                const double residual=std::abs(dot(normal,sub(worm_velocity,wheel_velocity)))/norm3(normal);
                require(residual<1e-10*m,"Worm envelope violates actual relative normal velocity");
                worst_velocity=std::max(worst_velocity,residual);
                const auto exact=g.point(branch,u,w,side);require(std::abs(exact[2]-w)<1e-12*m,"Wheel section is not planar");
                const double du=(b-a)*1e-5,dw=m*1e-5;
                const auto normal_fd=cross3(sub(g.point(branch,u+du,w,side),g.point(branch,u-du,w,side)),
                    sub(g.point(branch,u,w+dw,side),g.point(branch,u,w-dw,side)));
                const auto transformed=rotate3(normal,-g.p/g.r2*phi);
                const double error=std::abs(1-std::abs(dot(normal_fd,transformed))/(norm3(normal_fd)*norm3(transformed)));
                require(error<1e-8,"Worm envelope normal disagrees with the generating worm");
                worst_normal=std::max(worst_normal,error);++samples;
            }
        }
    }
    std::cout<<"PASS worm axial profiles and envelope samples="<<samples<<", normal_velocity="<<worst_velocity<<", normal_cosine_error="<<worst_normal<<'\n'<<std::flush;
    for(unsigned iteration=0;iteration<6;++iteration){
        WormParameters p;p.module=iteration<2?.1:iteration<4?2:10;p.starts=iteration%3+1;p.hand=iteration%2?-1:1;
        const auto start=std::chrono::steady_clock::now();WormSurfaceGrid g(p,-2*p.module,2*p.module,std::min(.001,.0005*p.module)*.25);
        unsigned cells=0;double measured=0,ratio=0;
        for(unsigned branch=0;branch<3;++branch)for(std::size_t i=1;i<g.u[branch].size();++i)
        for(std::size_t j=1;j<g.v.size();++j)for(int side:{-1,1}){
            const double a=g.u[branch][i-1],b=g.u[branch][i],c=g.v[j-1],d=g.v[j];
            const auto patch=g.patch(branch,a,b,c,d,side);++cells;
            for(double u:{.13,.37,.71,.89})for(double v:{.17,.43,.67,.91}){
                const auto exact=g.point(branch,a+(b-a)*u,c+(d-c)*v,side);
                const double error=norm3(sub(exact,patch_value(patch,u,v)));
                require(error<=patch.error_bound+1e-10*p.module,"Measured worm surface error exceeds its derivative bound");
                measured=std::max(measured,error);ratio=std::max(ratio,error/patch.error_bound);
            }
        }
        for(int side:{-1,1})for(std::size_t j=1;j<g.v.size();++j)for(unsigned branch=0;branch<2;++branch){
            const auto a=g.patch(branch,g.u[branch][g.u[branch].size()-2],1,g.v[j-1],g.v[j],side);
            const auto b=g.patch(branch+1,0,g.u[branch+1][1],g.v[j-1],g.v[j],side);
            for(unsigned pole=0;pole<4;++pole)require(norm3(sub(a.poles[3][pole],b.poles[0][pole]))<1e-10*p.module,"Worm envelope branches do not share their boundary curve");
        }
        std::cout<<"bounded-wheel,"<<iteration<<", cells="<<cells<<", max_error="<<measured<<", max_bound="<<g.max_bound<<", bound_ratio="<<ratio
            <<", ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n'<<std::flush;
    }
    unsigned rejected=0;try{WormParameters p;p.starts=0;WormProfile invalid(p);}catch(const std::invalid_argument&){++rejected;}
    try{WormSurfaceGrid invalid({},-11,11,.001);}catch(const std::invalid_argument&){++rejected;}
    try{WormParameters p;p.cutter_radius=100;WormWheelEnvelope invalid(p);}catch(const std::invalid_argument&){++rejected;}
    require(rejected==3,"Invalid worm inputs were accepted");
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
