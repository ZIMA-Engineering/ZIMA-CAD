#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace zima::workspace::pipe {
// SI throughout. Potential is total gauge pressure plus the hydrostatic head in Pa.
// Flow is signed in the authored direction. Positive boundary flow enters the net.
struct Fluid {
    double density=998.2,viscosity=.001002;
    bool air{};
};
struct Boundary {
    enum Kind { Junction, Pressure, Flow, Velocity, Atmosphere } kind{};
    double value{};
};
struct Node {
    double elevation{};
    Boundary condition;
};
struct Edge {
    std::size_t a,b;
    double length,bore,roughness,zeta{},kv{};
    double area() const {return std::numbers::pi*.25*bore*bore;}
};
struct Network {std::vector<Node> nodes;std::vector<Edge> edges;};
struct Result {
    std::vector<double> total,flow;
    unsigned iterations{};
};
enum class Error { Geometry, Boundary, Properties, Characteristic, AirRange, Convergence };
inline double loss(const Edge& e,Fluid f,double q){
    const double v=q/e.area(),re=f.density*std::abs(v)*e.bore/f.viscosity;
    double drop=e.zeta*.5*f.density*v*std::abs(v);
    if(e.kv>0.){
        const auto water=3600.*q/e.kv;
        drop+=1.e5*(f.density/1000.)*water*std::abs(water);
    }
    if(!e.length)return drop;
    // Churchill (1977), Darcy convention. Use the low-Re analytic limit
    // directly near zero, including the derivative at a stagnant branch.
    if(re<100.)return drop+32.*f.viscosity*e.length*v/(e.bore*e.bore);
    const auto a=2.457*std::log(1./(std::pow(7./re,.9)+.27*e.roughness/e.bore));
    const auto factor=8.*std::pow(std::pow(8./re,12)+
        std::pow(std::pow(a,16)+std::pow(37530./re,16),-1.5),1./12.);
    return drop+.5*f.density*v*std::abs(v)*factor*e.length/e.bore;
}

inline Result solve(const Network& net,Fluid fluid){
    const auto n=net.nodes.size(),m=net.edges.size();
    if(!m||!n)throw Error::Geometry;
    if(!(fluid.density>0.&&fluid.viscosity>0.)||!std::isfinite(fluid.density+fluid.viscosity))
        throw Error::Properties;
    using Array=std::vector<double>;
    Result result{Array(n),Array(m)};
    auto& h=result.total;auto& q=result.flow;
    Array demand(n),area(n),head(n),rhs(n),diagonal(n),delta(n),prev(m),conductance(m),base(m);
    std::vector<unsigned> degree(n);
    std::vector<std::size_t> roots(n);
    std::iota(roots.begin(),roots.end(),0);
    const auto root=[&](auto i){while(i!=roots[i]){roots[i]=roots[roots[i]];i=roots[i];}return i;};
    for(const auto& e:net.edges){
        if(e.a>=n||e.b>=n||e.a==e.b||!(e.bore>0.&&e.roughness>=0.&&e.roughness<e.bore&&
           e.length>=0.&&e.zeta>=0.&&e.kv>=0.)||!std::isfinite(e.length+e.bore+e.zeta+e.kv)||
           !(e.length+e.zeta+e.kv>0.))throw Error::Geometry;
        if(fluid.air&&e.kv>0.)throw Error::Characteristic;
        for(auto i:{e.a,e.b}){++degree[i];area[i]=e.area();}
        roots[root(e.a)]=root(e.b);
    }
    const auto fixed=[&](auto i){const auto k=net.nodes[i].condition.kind;return k==Boundary::Pressure||k==Boundary::Atmosphere;};
    std::vector<bool> reference(n);
    for(std::size_t i=0;i<n;++i){
        const auto [z,bc]=net.nodes[i];
        if(!degree[i]||!std::isfinite(z+bc.value)||
           (degree[i]==1&&bc.kind==Boundary::Junction)||(degree[i]>1&&bc.kind==Boundary::Velocity))throw Error::Boundary;
        head[i]=fluid.density*9.80665*z;
        if(bc.kind==Boundary::Atmosphere&&(bc.value!=0.||degree[i]!=1))throw Error::Boundary;
        if(fixed(i)){h[i]=bc.value+head[i];reference[root(i)]=true;}
        else if(bc.kind==Boundary::Flow)demand[i]=bc.value;
        else if(bc.kind==Boundary::Velocity)demand[i]=bc.value*area[i];
    }
    for(std::size_t i=0;i<n;++i)if(!reference[root(i)])throw Error::Boundary;
    // An open end discharges with zero static gauge pressure. On inflow it
    // draws from a large, still reservoir at atmospheric total pressure.
    const auto drop=[&](const Edge& e,double flow){
        const auto downstream=flow>0.?e.b:e.a;
        const double v=flow/e.area();
        return loss(e,fluid,flow)+(net.nodes[downstream].condition.kind==Boundary::Atmosphere?
            .5*fluid.density*v*std::abs(v):0.);
    };
    // Newton's flow equations reduced to a weighted nodal Laplacian.
    // The matrix never materialises. Jacobi-preconditioned CG handles cycles.
    Array residual(n),direction(n),product(n),pre(n);
    const auto dot=[](const auto& a,const auto& b){return std::inner_product(a.begin(),a.end(),b.begin(),0.);};
    for(unsigned iteration=1;iteration<=100;++iteration){
        rhs=demand;
        std::ranges::fill(diagonal,0.);
        std::ranges::fill(delta,0.);
        for(std::size_t j=0;j<m;++j){
            const auto& e=net.edges[j];
            const double dq=std::max(1.e-7*e.area(),1.e-6*std::abs(q[j]));
            const double slope=(drop(e,q[j]+dq)-drop(e,q[j]-dq))/(2*dq);
            const auto c=conductance[j]=1./std::max(slope,.0001/e.area());
            base[j]=q[j]+c*(h[e.a]-h[e.b]-drop(e,q[j]));
            diagonal[e.a]+=c;diagonal[e.b]+=c;
            rhs[e.a]-=base[j];rhs[e.b]+=base[j];
        }
        for(std::size_t i=0;i<n;++i){
            residual[i]=fixed(i)?0.:rhs[i];
            direction[i]=pre[i]=residual[i]/diagonal[i];
        }
        double norm=dot(residual,pre);
        const auto tolerance=std::max(1.e-30,norm*1.e-26);
        for(std::size_t k=0;k<2*n+8&&norm>tolerance;++k){
            std::ranges::fill(product,0.);
            for(std::size_t j=0;j<m;++j){
                const auto& e=net.edges[j];
                const auto d=conductance[j]*(direction[e.a]-direction[e.b]);
                product[e.a]+=d;product[e.b]-=d;
            }
            const auto scale=norm/dot(direction,product);
            for(std::size_t i=0;i<n;++i)if(!fixed(i)){
                delta[i]+=scale*direction[i];
                residual[i]-=scale*product[i];pre[i]=residual[i]/diagonal[i];
            }
            const auto next=dot(residual,pre);
            for(std::size_t i=0;i<n;++i)direction[i]=pre[i]+(next/norm)*direction[i];
            norm=next;
        }
        if(!std::isfinite(norm))throw Error::Convergence;
        for(std::size_t i=0;i<n;++i)h[i]+=delta[i];
        rhs=demand;
        bool done=true;
        for(std::size_t j=0;j<m;++j){
            const auto& e=net.edges[j];
            const double next=base[j]+conductance[j]*(delta[e.a]-delta[e.b]);
            if(!std::isfinite(next))throw Error::Convergence;
            prev[j]=q[j];q[j]=next;
            rhs[e.a]-=next;rhs[e.b]+=next;
            const auto mismatch=h[e.a]-h[e.b]-drop(e,next);
            if(!(std::abs(mismatch)<1.e-6+1.e-10*std::abs(h[e.a]-h[e.b]))||
               std::abs(next-prev[j])>1.e-8*e.area()+1.e-9*std::abs(next))done=false;
        }
        for(std::size_t i=0;i<n;++i)if(!fixed(i)&&!(std::abs(rhs[i])<1.e-11))done=false;
        if(!done)continue;
        for(std::size_t i=0;i<n;++i)h[i]-=head[i];
        for(std::size_t j=0;j<m;++j){
            const auto& e=net.edges[j];
            const auto downstream=q[j]>0.?e.b:e.a;
            const auto v=q[j]/e.area();
            if(net.nodes[downstream].condition.kind==Boundary::Atmosphere)
                h[downstream]=.5*fluid.density*v*v;
        }
        if(fluid.air)for(std::size_t j=0;j<m;++j){
            const auto& e=net.edges[j];const double speed=std::abs(q[j])/e.area();
            for(auto i:{e.a,e.b})if(speed>=.3*343.||std::abs(h[i]-.5*fluid.density*speed*speed)>5066.25)
                throw Error::AirRange;
        }
        result.iterations=iteration;
        return result;
    }
    throw Error::Convergence;
}
} // namespace zima::workspace::pipe
