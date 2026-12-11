#include <zima/kernel/cnc_herringbone_geometry.hpp>
#include <chrono>
#include <iostream>
#include <stdexcept>
namespace cnc=zima::kernel::gearing::cnc_herringbone;
using zima::kernel::gearing::pi;
using V=cnc::Vector;
void check(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
double dot(V a,V b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
V cross(V a,V b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
double intrusion(const cnc::Envelope& e,V q,double t,int pass){
    q=cnc::rotate_z(q,-e.motion(t,pass).angle);
    return std::min(q[1]-e.tool.root_height,e.tool.radius_at(q[1])-std::hypot(q[0],q[2]-t));
}
void equations(cnc::Parameters p){
    const cnc::Envelope e(p);cnc::ThreePassFloor floor(e);
    double worst_contact=0,worst_intrusion=0,worst_normal=0,worst_mirror=0;unsigned points=0,ridges=0;
    const auto witness=[&](V q,double station,int pass){
        worst_contact=std::max(worst_contact,std::abs(intrusion(e,q,station,pass)));
        const double span=e.tool.radius_at(std::hypot(q[0],q[1]));
        for(unsigned i=0;i<=128;++i){const double t=q[2]-span+2*span*i/128.;
            for(int cutter_pass:{-1,0,1})worst_intrusion=std::max(worst_intrusion,intrusion(e,q,t,cutter_pass));}
        ++points;
    };
    for(unsigned role=0;role<4;++role)for(double u:{.13,.37,.69,.91})for(double factor:{-4.5,-3.,-1.5,0.,1.5,3.,4.5})for(int side:{-1,1}){
        const double z=factor*p.module;const auto a=e.at(role,u,z,side,side);witness(a.point,a.station,side);
        auto b=e.at(role,u,-z,side,side).point;b[2]*=-1;worst_mirror=std::max(worst_mirror,cnc::length(cnc::subtract(a.point,b)));
        const double t=a.station,dt=1e-4*p.module;
        const auto du=cnc::subtract(e.at_station(role,u+1e-5,t,side,side).point,e.at_station(role,u-1e-5,t,side,side).point);
        const auto dv=cnc::subtract(e.at_station(role,u,t+dt,side,side).point,e.at_station(role,u,t-dt,side,side).point);
        const auto n=cross(du,dv);const auto speed=e.motion(t,side);
        const V velocity{-a.point[1]*speed.first,a.point[0]*speed.first,1};
        worst_normal=std::max(worst_normal,std::abs(dot(n,velocity))/(cnc::length(n)*cnc::length(velocity)));
    }
    for(double f:{-.9,-.6,-.3,0.,.3,.6,.9})for(int lower:{-1,0}){
        const double z=p.finishing_half_width*f;const auto join=floor.join(lower,z);
        const auto a=floor.cap(lower,1,join.first,z),b=floor.cap(lower+1,-1,join.second,z);
        check(cnc::length(cnc::subtract(a.point,b.point))<1e-9,"Cutter nose ridge is not the intersection of both real passes");++ridges;
        for(bool second:{false,true})for(double u:{.2,.5,.8}){
            const int pass=lower+(second?1:0),side=second?-1:1;
            const double gamma=u*(second?join.second:join.first);
            const auto v=e.at(0,gamma/(pi/2-std::atan(e.tool.slope)),z,side,pass);witness(v.point,v.station,pass);
        }
    }
    check(worst_contact<2e-8&&worst_intrusion<2e-8&&worst_mirror<2e-8&&worst_normal<2e-6,"Form-tool envelope equations failed");
    std::cout<<"EQUATIONS module="<<p.module<<" teeth="<<p.teeth<<" beta="<<p.helix_degrees<<" points="<<points<<" ridges="<<ridges
        <<" contact="<<worst_contact<<" intrusion="<<worst_intrusion<<" normal="<<worst_normal<<" mirror="<<worst_mirror<<'\n';
}
unsigned pair(cnc::Parameters p,unsigned mate_teeth,bool wrong=false){
    const cnc::Envelope a(p);auto other=p;other.teeth=mate_teeth;other.helix_degrees=-p.helix_degrees;const cnc::Envelope b(other);
    const double center=a.tool.profile.r+b.tool.profile.r;unsigned collisions=0,witnesses=0;
    const auto intervals=[](const cnc::Envelope& e,double r,double z){
        std::array<std::array<double,2>,3> cuts;
        for(int pass=-1;pass<=1;++pass)for(unsigned side=0;side<2;++side){const auto q=e.at_radius(r,z,side?1:-1,pass).point;cuts[pass+1][side]=std::atan2(-q[0],q[1]);}
        return cuts;
    };
    for(double z:{0.,p.transition_half_width*.4,p.transition_half_width,p.finishing_half_width+p.module*1.5})
    for(unsigned owner=0;owner<2;++owner){const auto& source=owner?b:a;const auto& target=owner?a:b;
        for(unsigned i=1;i<=32;++i){const double r=source.tool.profile.rf+(source.tool.profile.ra-source.tool.profile.rf)*i/32.;const auto own=intervals(source,r,z);
            for(unsigned pass=0;pass<3;++pass)for(unsigned side=0;side<2;++side){const double angle=own[pass][side];bool buried=false;
                for(unsigned q=0;q<3;++q)if(q!=pass&&angle>own[q][0]+1e-10&&angle<own[q][1]-1e-10)buried=true;
                if(buried)continue;const V boundary{-r*std::sin(angle),r*std::cos(angle),z};
                for(int phase=-8;phase<=8;++phase){const double roll=2*pi*phase/(16*p.teeth);
                    const std::array turns{-pi/2+roll,pi/2-pi/mate_teeth-roll*double(p.teeth)/mate_teeth+(wrong?.05:0)};
                    auto q=cnc::rotate_z(boundary,turns[owner]);q[0]+=owner?center:-center;q=cnc::rotate_z(q,-turns[1-owner]);
                    const double mr=std::hypot(q[0],q[1]);if(mr>target.tool.profile.ra)continue;++witnesses;
                    if(mr<target.tool.profile.rf){++collisions;continue;}
                    const auto cuts=intervals(target,mr,z);double gap=-1e30;
                    for(const auto& cut:cuts){const double middle=(cut[0]+cut[1])*.5;
                        const double angle=middle+std::remainder(std::atan2(-q[0],q[1])-middle,2*pi/target.tool.profile.parameters.teeth);
                        gap=std::max(gap,mr*std::min(angle-cut[0],cut[1]-angle));}
                    if(gap< -1e-5)++collisions;
                }
            }
        }
    }
    check(witnesses>1000,"Insufficient pair witnesses");
    std::cout<<"PAIR teeth="<<p.teeth<<'/'<<mate_teeth<<" beta="<<p.helix_degrees<<" relief="<<p.finishing_arc
        <<" wrong_phase="<<wrong<<" collisions="<<collisions<<" witnesses="<<witnesses<<'\n';return collisions;
}
int main(){try{
    const auto start=std::chrono::steady_clock::now();
    for(unsigned teeth:{12u,20u,40u,60u})for(double beta:{-25.,25.}){
        cnc::Parameters p;p.teeth=teeth;p.helix_degrees=beta;equations(p);
    }
    for(double module:{1.,4.}){cnc::Parameters p;p.module=module;p.transition_half_width=2.5*module;
        p.finishing_half_width=3.5*module;p.finishing_arc=.15*module;equations(p);check(pair(p,40)==0,"Scaled CNC pair interferes");}
    cnc::Parameters p;check(pair(p,40)==0,"Default CNC pair interferes");check(pair(p,40,true)>0,"Wrong phase escaped collision detection");
    p.teeth=30;check(pair(p,60)==0,"30/60 CNC pair interferes");p.teeth=20;p.helix_degrees=35;
    check(pair(p,40)>0,"Insufficient centre relief escaped collision detection");p.finishing_arc=.5;
    equations(p);check(pair(p,40)==0,"Corrected 35-degree pair interferes");
    std::cout<<"PASS CNC HERRINGBONE MATH elapsed="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
