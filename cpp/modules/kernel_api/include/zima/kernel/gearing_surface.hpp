#pragma once
#include <zima/kernel/gearing_math.hpp>

namespace zima::kernel::gearing {
// Tensor cubic Hermite bounds shared by generated tooth surfaces. For H_u/H_v
// the endpoint value/derivative interpolation operators,
// F-H_u H_v F=(F-H_u F)+H_u(F-H_v F). Endpoint value weights sum to one;
// absolute derivative weights sum to at most h_u/4. Fourth-order Taylor
// coefficients are derivatives / 24. The evaluator must retain one smooth
// solution branch throughout the complete parameter rectangle.
struct SurfaceBounds {double u{},v{},total{};};
struct SurfacePatch {
    std::array<std::array<std::array<double,3>,4>,4> poles{};
    double error_bound{};
};

template<class Evaluate>
SurfaceBounds surface_bounds(const Evaluate& point,double a,double b,double c,double d){
    using I=detail::Interval;using J=detail::Jet<I>;using JJ=detail::Jet<J>;
    J inner_u;inner_u.c[0]=I(a,b);const JJ x=JJ::variable(inner_u);
    JJ y;y.c[0]=J::variable(I(c,d));
    const auto result=point(x,y);
    const auto magnitude=[&](unsigned i,unsigned j){double sq=0;for(const auto& coordinate:result){const auto m=detail::magnitude(coordinate.c[i].c[j]);sq+=m*m;}return detail::up(std::sqrt(sq));};
    const double hu=b-a,hv=d-c,eu=std::pow(hu,4)*magnitude(4,0)/16,ev=std::pow(hv,4)*magnitude(0,4)/16;
    const double uv=std::pow(hv,4)*hu*magnitude(1,4)/64,vu=std::pow(hu,4)*hv*magnitude(4,1)/64;
    return {detail::up(eu+vu),detail::up(ev+uv),detail::up(eu+ev+std::min(uv,vu))};
}

template<class Evaluate>
SurfacePatch surface_patch(const Evaluate& point,double a,double b,double c,double d){
    using J=detail::Jet<double>;using JJ=detail::Jet<J>;SurfacePatch patch;
    const double hu=(b-a)/3,hv=(d-c)/3;
    for(unsigned i=0;i<2;++i)for(unsigned j=0;j<2;++j){
        const JJ x=JJ::variable(J(i?b:a));JJ y;y.c[0]=J::variable(j?d:c);
        const auto q=point(x,y);const auto row=i?3u:0u,col=j?3u:0u;
        const auto inner_row=i?2u:1u,inner_col=j?2u:1u;
        const double du=i?-hu:hu,dv=j?-hv:hv;
        for(unsigned axis=0;axis<3;++axis){const auto& f=q[axis];
            patch.poles[row][col][axis]=f.c[0].c[0];
            patch.poles[inner_row][col][axis]=f.c[0].c[0]+du*f.c[1].c[0];
            patch.poles[row][inner_col][axis]=f.c[0].c[0]+dv*f.c[0].c[1];
            patch.poles[inner_row][inner_col][axis]=f.c[0].c[0]+du*f.c[1].c[0]+dv*f.c[0].c[1]+du*dv*f.c[1].c[1];
        }
    }
    patch.error_bound=surface_bounds(point,a,b,c,d).total;return patch;
}
}
