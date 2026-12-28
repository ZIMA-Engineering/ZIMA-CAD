#include "route_span.hpp"
#include <iostream>
#include <numbers>
#include <source_location>

namespace {
using zima::research::RouteSpan;
void check(bool value,std::source_location where=std::source_location::current()) {
    if(!value)throw std::runtime_error("Route span verification failed at line "+std::to_string(where.line()));
}
void verify() {
    const gp_Pnt a(10,-20,35);
    constexpr double length=150;
    for(const auto chord:{gp_Vec(1,0,0),gp_Vec(2,-3,6).Normalized()})
    for(double bias:{.15,.5,.75})
    for(double span:{60.,130.,149.999,150.})
    for(double twist:{0.,std::numbers::pi,-2*std::numbers::pi}) {
        const auto b=a.Translated(chord*span);
        const auto route=RouteSpan::solve(a,b,{0,1,0},length,bias);
        check(route&&route->taut()==(span==length));
        auto previous=route->at(0,twist);
        check(previous.center.Distance(a)<1.e-9);
        // Independent chord sum for verification only.
        double measured=0;
        constexpr int count=20000;
        for(int i=1;i<=count;++i) {
            auto current=route->at(double(i)/count,twist);
            measured+=previous.center.Distance(current.center);
            check(current.station>previous.station);
            if(i%100==0) {
                check(std::abs(current.width.Dot(current.tangent))<1.e-12);
                for(int lane=0;lane<3;++lane)
                    check(std::abs(current.lane(4.*lane-6.).Distance(current.lane(4.*lane-2.))-4.)<1.e-10);
            }
            previous=current;
        }
        check(previous.center.Distance(b)<1.e-9 && std::abs(previous.station-length)<1.e-8);
        check(std::abs(measured-length)<5.e-6);
        check(std::abs(route->at(0,twist).width.Dot(previous.width)-std::cos(twist))<1.e-10);
    }
    auto pose=RouteSpan::solve(a,a.Translated({150,0,0}),{0,-1,0},length,.5);
    const auto rejected=RouteSpan::solve(a,a.Translated({150.01,0,0}),{0,-1,0},length,.5);
    check(!rejected&&pose&&pose->taut());
    check(RouteSpan::solve(a,a.Translated({135,0,0}),{0,-1,0},length,.5).has_value());
}
}
int main() {
    try {verify();std::cout<<"72 biased span, tautness, twist and four-lane cases passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
