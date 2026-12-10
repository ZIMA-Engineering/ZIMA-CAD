#include <zima/sketcher/curve_axis.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <iostream>
#include <chrono>

using namespace zima;
using namespace zima::kernel;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
double distance(Vec3 a,Vec3 b){const auto d=dimension_sub(a,b);return std::hypot(d.x,d.y,d.z);}
void circle_matrix() {
    unsigned count{};
    const auto start=std::chrono::steady_clock::now();
    for(double radius:{1.,40.,10000.})for(double angle:{.05,.5,1.8,3.8,5.9,2*std::numbers::pi})
    for(const auto& frame:std::array<std::pair<Vec3,Vec3>,4>{{{{1,0,0},{0,1,0}},{{1,0,0},{0,0,1}},
        {{0,1,0},{0,0,1}},{{.6,.8,0},{-.48,.36,.8}}}})
    for(Vec3 origin:std::array<Vec3,2>{{{0,0,0},{1000,-1700,2900}}})for(bool reverse:{false,true}) {
        auto curve=sketcher::circular_curve_geometry({3,-7,0},radius,.17,.17+angle);
        if(reverse)std::ranges::reverse(curve.poles);
        const auto [x,y]=frame;const auto expected=dimension_add(origin,dimension_add(dimension_scale(x,3),dimension_scale(y,-7)));
        for(auto& pole:curve.poles)pole=dimension_add(origin,dimension_add(dimension_scale(x,pole.x),dimension_scale(y,pole.y)));
        const auto before=curve;const auto axis=sketcher::certified_curve_axis(curve,1e-8);
        if(!axis||!axis->circular) {
            std::cerr<<"Missing circle: radius "<<radius<<", sweep "<<angle<<", reverse "<<reverse<<'\n';
            throw std::runtime_error("Circular support did not produce its exact axis");
        }
        check(distance(axis->point,expected)<1e-7,"Circular axis missed its authored centre");
        check(std::abs(axis->radius-radius)<1e-7,"Circular axis changed its radius");
        const auto normal=dimension_cross(x,y);
        check(std::abs(dimension_dot(axis->direction,normal))>1.-1e-10,"Circular axis is not normal to its source plane");
        for(unsigned sample=0;sample<=32;++sample) {
            const auto delta=dimension_sub(bspline_value(curve,sample/32.),axis->point);
            check(std::abs(dimension_dot(delta,axis->direction))<1e-8,"Axis is not perpendicular to the exact curve plane");
            check(std::abs(std::hypot(delta.x,delta.y,delta.z)-radius)<1e-7,"Curve does not satisfy the exact radial equation");
        }
        check(curve==before,"Axis lookup mutated its native source");++count;
    }
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::cout<<"Exact circular axis matrix: "<<count<<" curves and independent equations in "<<elapsed<<" ms\n";
}
void reject_noncircular() {
    auto circle=sketcher::circular_curve_geometry({0,0,0},20,0,2*std::numbers::pi);
    auto ellipse=circle;for(auto& pole:ellipse.poles)pole.x*=1.001;
    check(!sketcher::certified_curve_axis(ellipse,.001),"Ellipse was treated as a circle");
    auto warped=circle;warped.poles[3].z=.01;
    check(!sketcher::certified_curve_axis(warped,1e-8),"Nonplanar curve was treated as a circle");
    auto weighted=circle;weighted.weights[3]*=1.001;
    check(!sketcher::certified_curve_axis(weighted,1e-8),"Noncircular rational curve was treated as a circle");
    BSplineGeometry line;line.degree=1;line.knots={0,0,.5,1,1};line.weights={1,2,1};line.poles={{1,2,3},{3,6,9},{5,10,15}};
    const auto axis=sketcher::certified_curve_axis(line,1e-8);
    check(axis&&!axis->circular&&distance(axis->point,line.poles.front())<1e-12,"Straight exact support did not yield its line");
    line.poles[1].x+=1e-4;
    check(!sketcher::certified_curve_axis(line,.001),"Bent curve was flattened to an axis by modelling tolerance");
    check(!sketcher::certified_curve_axis(circle,0),"Invalid tolerance was accepted");
}
}
int main(){try{circle_matrix();reject_noncircular();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
