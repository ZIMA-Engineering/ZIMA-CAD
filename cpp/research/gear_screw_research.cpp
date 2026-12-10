// Headless experiment, not yet a production helical-solid implementation.
// Test a bounded cubic screw-motion approximation independently against sin/cos.
#include <zima/document/gear_geometry.hpp>
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
using namespace zima::document::gear_geometry;
namespace {
Cubic turn_piece(Point point,double first,double last){
    const auto a=rotate(point,first),b=rotate(point,last);
    const double h=last-first;
    return {first,last,0,{a,a+Point{-a.y,a.x}*(h/3),
        b-Point{-b.y,b.x}*(h/3),b}};
}
}
int main(){try{
    const auto start=std::chrono::steady_clock::now();
    unsigned accepted=0,rejected=0,sections=0;std::size_t samples=0;
    double maximum_error=0,maximum_ratio=0;
    for(unsigned teeth:{8u,14u,20u,40u})for(double beta:{-40.,-25.,-15.,0.,15.,25.,40.})
    for(double shift:{0.,.5}){
        Parameters p;p.teeth=teeth;p.helix_degrees=beta;p.shift=shift;
        std::optional<Profile> profile;
        try{profile.emplace(p);}catch(const std::invalid_argument& error){
            ++rejected;std::cout<<"profile_rejected z="<<teeth<<" beta="<<beta<<" x="<<shift<<" reason="<<error.what()<<'\n';continue;
        }
        ++accepted;const auto& g=*profile;
        // Positive rational profile weights preserve the convex-hull radius
        // bound. This experiment exercises the already bounded cubic roots and
        // flanks; solid topology, rational arcs and OCCT integration remain open.
        double radius_bound=g.ra;
        for(const auto* curves:{&g.root,&g.flank})for(const auto& curve:*curves)
            for(const auto point:curve.poles)radius_bound=std::max(radius_bound,norm(point));
        const double tolerance=g.error_budget;
        const double maximum_step=std::pow(384*tolerance/radius_bound,.25);
        for(double width:{-40.,-10.,-3.,3.,10.,40.}){
            const double turn=width*std::tan(g.beta)/g.r;
            const unsigned count=std::max(1u,static_cast<unsigned>(std::ceil(std::abs(turn)/maximum_step)));
            sections+=count;
            const double bound=radius_bound*std::pow(turn/count,4)/384;
            require(bound<=tolerance*(1+1e-12),"Screw subdivision exceeded its error budget");
            for(const auto* curves:{&g.root,&g.flank})for(const auto& curve:*curves)
            for(double u:{0.,.173,.5,.913,1.}){
                const auto point=evaluate(curve,u);
                for(unsigned segment=0;segment<count;++segment){
                    const double a=turn*segment/count,b=turn*(segment+1)/count;
                    const auto piece=turn_piece(point,a,b);
                    for(unsigned j=0;j<=16;++j){const double v=j/16.;
                        const double error=norm(evaluate(piece,v)-rotate(point,a+(b-a)*v));
                        const double rounding=256*std::numeric_limits<double>::epsilon()*radius_bound;
                        require(error<=bound+rounding,"Screw approximation violated the fourth-derivative bound");
                        maximum_error=std::max(maximum_error,error);
                        if(bound>rounding)maximum_ratio=std::max(maximum_ratio,error/bound);
                        ++samples;
                    }
                }
            }
        }
    }
    require(accepted>0,"No valid helical profiles were exercised");
    std::cout<<std::setprecision(12)<<"PASS bounded screw-motion experiment accepted="<<accepted<<" rejected="<<rejected
        <<" segments="<<sections<<" samples="<<samples<<" maximum_error_mm="<<maximum_error
        <<" maximum_bound_ratio="<<maximum_ratio<<" elapsed_ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
