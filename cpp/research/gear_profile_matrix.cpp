// Numerical profile validation, independent of OCCT and display tessellation.
#include <zima/document/gear_geometry.hpp>
#include <chrono>
#include <iostream>
#include <map>
#include <optional>
#include <string>
using namespace zima::document::gear_geometry;
int main(){try{
    std::map<std::string,unsigned> rejected;
    unsigned accepted=0,undercut=0;double worst=0;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned z:{6u,8u,12u,17u,20u,40u,120u})
    for(double alpha:{14.5,20.,25.})for(double x:{-.25,0.,.25,.75})
    for(double beta:{0.,-25.,25.})for(double rho:{0.,.2,.25/(1-std::sin(alpha*pi/180))}){
        Parameters p;p.teeth=z;p.pressure_degrees=alpha;p.shift=x;p.helix_degrees=beta;p.cutter_radius=rho;
        std::optional<Profile> g;
        try{g.emplace(p);}catch(const std::invalid_argument& e){++rejected[e.what()];continue;}
        ++accepted;if(g->undercut)++undercut;
        for(bool root:{true,false}){
            for(const auto& c:root?g->root:g->flank)for(int j=0;j<=31;++j){
                double u=j/31.;const double error=norm(evaluate(c,u)-g->point(root,c.first+(c.last-c.first)*u));
                require(error<=c.error_bound+1e-10*p.module,"Matrix curve exceeds declared error bound");
                worst=std::max(worst,error);
            }
            for(int j=1;j<21;++j){
                const double a=root?-pi/2:g->flank_start,b=root?g->root_end:g->flank_end;
                const Point point=g->point(root,a+(b-a)*j/21);
                for(int k=0;k<=1600;++k)if(g->inside_cutter(point,-pi+2*pi*k/1600,1e-8*p.module)){
                    std::cerr<<"removed_boundary,z="<<z<<",alpha="<<alpha<<",x="<<x<<",beta="<<beta<<",rho="<<rho<<",root="<<root<<",sample="<<j<<'\n';
                    throw std::runtime_error("Accepted boundary is removed by a different cutter position");
                }
            }
        }
        // Length scaling must not alter branch selection or normalized geometry.
        for(double scale:{.1,10.}){
            auto scaled=p;scaled.module*=scale;Profile other(scaled);
            require(g->undercut==other.undercut&&std::abs(g->flank_start-other.flank_start)<1e-10,"Scaling changed root branch");
            for(double u:{0.,.25,.5,.75,1.}){
                const double t=-pi/2+(g->root_end+pi/2)*u;
                require(norm(g->root_point(t)*scale-other.root_point(t))<1e-9*scaled.module,"Root does not scale with module");
            }
        }
    }
    for(const auto& [message,count]:rejected)std::cout<<"rejected,"<<count<<','<<message<<'\n';
    require(accepted>500&&undercut>100,"Profile matrix did not exercise enough usable and undercut cases");
    std::cout<<"PASS profiles="<<accepted<<" undercut="<<undercut<<" sampled_max_error_mm="<<worst<<" elapsed_ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
