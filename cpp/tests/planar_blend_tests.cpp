#include <zima/kernel/planar_blend.hpp>
#include <iostream>
#include <limits>
#include <numbers>

namespace {
using namespace zima::kernel;
void check(bool ok){if(!ok)throw std::runtime_error("Planar blend test failed");}
Vec3 diff(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
double norm(Vec3 v){return std::hypot(v.x,v.y,v.z);}
Vec3 mul(Vec3 a,double f){return {a.x*f,a.y*f,a.z*f};}
Vec3 evaluate(std::vector<Vec3> p,double u){
    for(auto count=p.size();count>1;--count)for(std::size_t i=0;i<count-1;++i)
        p[i]=diff(p[i],mul(diff(p[i],p[i+1]),u));
    return p.front();
}
std::vector<Vec3> derivative(std::vector<Vec3> p){
    for(std::size_t i=0;i+1<p.size();++i)p[i]=mul(diff(p[i+1],p[i]),double(p.size()-1));
    p.pop_back();
    return p;
}
void verify_end(std::vector<Vec3> row,Vec3 rail,unsigned order){
    check(row.front()==rail);
    const auto tangent=mul(rail,-double(row.size()-1)/order);
    for(unsigned i=1;i<=order;++i){
        row=derivative(row);
        check(norm(diff(row.front(),i==1?tangent:Vec3{}))<1e-8);
    }
    const auto next=derivative(row).front();
    check(std::abs(next.x*rail.y-next.y*rail.x)>1.e-6);
}
}

int main(){
    using namespace zima::kernel;
    const Vec3 origin{1.e9,-2.e9,75}, span{0,0,45}, a{9.25,0,0};
    for(double deg:{-155.,-90.,-22.,15.,60.,90.,135.,175.}){
        const auto angle=deg*std::numbers::pi/180.;
        const Vec3 b{5.6*std::cos(angle),5.6*std::sin(angle),0};
        for(unsigned p=1;p<=4;++p)for(unsigned q=1;q<=4;++q){
            const auto strip=planar_blend(origin,span,a,b,p,q,1e-7,1e-9);
            check(strip.origin==origin&&strip.span==span&&strip.section.size()==p+q+1);
            auto poles=strip.section;
            verify_end(poles,a,p);
            std::ranges::reverse(poles);
            verify_end(poles,b,q);
            check(poles==planar_blend(origin,span,b,a,q,p,1e-7,1e-9).section);
            const auto d=derivative(poles);
            for(int i=0;i<=100;++i){
                const auto t=evaluate(d,i/100.);
                check(norm(t)>1e-6&&t.z==0);
            }
        }
    }
    const auto fails=[&](Vec3 b,unsigned p=4){
        try{(void)planar_blend(origin,span,a,b,p,4,1e-7,1e-9);}
        catch(const std::invalid_argument&){return true;}
        return false;
    };
    check(fails({})&&fails(a)&&fails({-1,0,0})&&fails({0,1,1})&&fails({0,1,0},0)&&
          fails({0,1,0},5)&&fails({0,std::numeric_limits<double>::quiet_NaN(),0}));
    std::cout<<"128 bilateral contact cases passed\n";
}
