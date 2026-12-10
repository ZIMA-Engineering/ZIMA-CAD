#include <zima/kernel/planar_pattern_route.hpp>
#include <chrono>
#include <iostream>
#include <numbers>
#include <source_location>
using namespace zima::kernel;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double actual,double expected,double tolerance=1e-7,
        const std::source_location where=std::source_location::current()) {
    if(!std::isfinite(actual)||std::abs(actual-expected)>tolerance)
        throw std::runtime_error("Line "+std::to_string(where.line())+": "+std::to_string(actual)+" != "+std::to_string(expected));
}
void near(Vec3 a,Vec3 b,double tolerance=1e-7){near(a.x,b.x,tolerance);near(a.y,b.y,tolerance);near(a.z,b.z,tolerance);}
template<class F> void rejects(F action){bool rejected=false;try{action();}catch(const std::invalid_argument&){rejected=true;}check(rejected,"Invalid path was accepted");}
ViewerEdge quarter(double a,double b,unsigned turn=0) {
    const double c=std::cos(turn*std::numbers::pi/2),s=std::sin(turn*std::numbers::pi/2);
    const auto rotate=[&](Vec3 p){return Vec3{c*p.x-s*p.y,s*p.x+c*p.y,0};};
    ViewerEdge edge;edge.exact_spline=BSplineGeometry{2,{rotate({a,0,0}),rotate({a,b,0}),rotate({0,b,0})},
        {0,0,0,1,1,1},{1,std::sqrt(.5),1}};
    // Deliberately irrelevant display samples. The exact rational definition
    // must supply all points, lengths and tangents used by the Pattern.
    edge.points={{800,900,700},{-800,600,-700}};
    return edge;
}
void circles() {
    for(double radius:{.1,10.,1000.})for(bool tilted:{false,true})for(bool reverse:{false,true}) {
        std::vector<ViewerEdge> edges;
        for(unsigned i=0;i<4;++i)edges.push_back(quarter(radius,radius,i));
        const double angle=tilted?.713:0,c=std::cos(angle),s=std::sin(angle);
        const auto place=[&](Vec3 p){return Vec3{p.x+123,p.y*c-45,p.y*s+73};};
        const auto vector=[&](Vec3 p){return Vec3{p.x,p.y*c,p.y*s};};
        for(auto& edge:edges)for(auto& p:edge.exact_spline->poles)p=place(p);
        std::vector<PlacementRoutePiece> pieces;for(auto& edge:edges)pieces.push_back({&edge});
        PlanarPatternRoute route(pieces,{0,-s,c},reverse);
        near(route.length(),2*std::numbers::pi*radius,2e-7);check(route.closed(),"Closed seam lost");
        const auto stations=route.stations(40,0,true,0);
        for(unsigned i=0;i<stations.size();++i) {
            const double a=(reverse?-1.:1.)*i*2*std::numbers::pi/stations.size();
            near(stations[i].point,place({radius*std::cos(a),radius*std::sin(a),0}),2e-7);
            near(stations[i].tangent,vector({(reverse?1.:-1.)*std::sin(a),(reverse?-1.:1.)*std::cos(a),0}),2e-7);
        }
        check(!same_route_point(stations.front().point,stations.back().point),"Closed seam duplicates its first occurrence");
        near(route.station(route.length()*3).point,stations.front().point,2e-7);
        const auto shifted=route.stations(7,route.length()*.9,false,route.length()*.13);
        near(shifted.front().point,route.station(route.length()*.9).point);
        rejects([&]{route.stations(3,0,false,route.length()/2);});
    }
}
void open_paths() {
    ViewerEdge line;line.points={{1,2,3},{31,42,3}};
    PlanarPatternRoute direct({{&line}},{0,0,1});near(direct.length(),50);
    const auto stations=direct.stations(6,5,true,0);
    for(unsigned i=0;i<6;++i) {
        const double d=5+9*i;
        near(stations[i].point,{1+.6*d,2+.8*d,3});near(stations[i].tangent,{.6,.8,0});
    }
    PlanarPatternRoute reverse({{&line}},{0,0,1},true);
    near(reverse.station(10).point,{25,34,3});near(reverse.station(10).tangent,{-.6,-.8,0});
    rejects([&]{direct.stations(7,0,false,10);});
    rejects([&]{direct.stations(3,50,true,0);});
    rejects([&]{direct.station(-1);});
    rejects([&]{direct.station(std::numeric_limits<double>::quiet_NaN());});
    auto arc=quarter(10,10);
    PlanarPatternRoute curved({{&arc}},{0,0,1});near(curved.length(),5*std::numbers::pi);
    near(curved.stations(3,0,true,0)[1].point,{10/std::sqrt(2.),10/std::sqrt(2.),0});
    near(curved.stations(3,0,true,0).back().point,{0,10,0});
    ViewerEdge second;second.points={{31,42,3},{1,42,3}};
    PlanarPatternRoute corner({{&line},{&second}},{0,0,1});
    near(corner.station(50).tangent,{-1,0,0});near(corner.station(55).point,{26,42,3});
    second.points[0].x+=.001;
    rejects([&]{PlanarPatternRoute invalid({{&line},{&second}},{0,0,1});});
    rejects([&]{PlanarPatternRoute invalid({{nullptr}},{0,0,1});});
    arc.exact_spline->poles[1].z=.001;
    rejects([&]{PlanarPatternRoute invalid({{&arc}},{0,0,1});});
}
void splines() {
    // Independent analytic arc length of x=t, y=t^2, 0 <= t <= 1.
    ViewerEdge parabola;parabola.points={{0,0,0},{1,1,0}};
    parabola.exact_spline=BSplineGeometry{2,{{0,0,0},{.5,0,0},{1,1,0}},{0,0,0,1,1,1},{1,1,1}};
    const auto length=[](double t){return .5*t*std::sqrt(1+4*t*t)+.25*std::asinh(2*t);};
    PlanarPatternRoute curve({{&parabola}},{0,0,1});near(curve.length(),length(1),1e-9);
    for(unsigned i=0;i<=100;++i) {
        const double target=length(1)*i/100;
        double lo=0,hi=1;for(int j=0;j<60;++j){const double mid=(lo+hi)/2;if(length(mid)<target)lo=mid;else hi=mid;}
        const double t=(lo+hi)/2;const auto point=curve.station(target);
        near(point.point,{t,t*t,0},2e-8);near(point.tangent,{1/std::sqrt(1+4*t*t),2*t/std::sqrt(1+4*t*t),0},2e-8);
    }
    // Repeated endpoint poles: x=t^2 has an exact +X geometric tangent.
    parabola.exact_spline->poles={{0,0,0},{0,0,0},{1,0,0}};
    PlanarPatternRoute endpoint({{&parabola}},{0,0,1});near(endpoint.station(0).tangent,{1,0,0});
    near(endpoint.station(.25).point,{.25,0,0});
    PlanarPatternRoute backward({{&parabola}},{0,0,1},true);near(backward.station(1).tangent,{-1,0,0});

    auto ellipse=quarter(30,8);PlanarPatternRoute elliptic({{&ellipse}},{0,0,1});
    for(unsigned i=1;i<20;++i) {
        const auto station=elliptic.station(elliptic.length()*i/20);
        const double theta=std::atan2(station.point.y/8,station.point.x/30),h=theta/4096;
        const auto speed=[](double t){return std::hypot(30*std::sin(t),8*std::cos(t));};
        double integral=speed(0)+speed(theta);
        for(int k=1;k<4096;++k)integral+=(k%2?4:2)*speed(k*h);
        near(integral*h/3,elliptic.length()*i/20,1e-7);
    }
    const auto start=std::chrono::steady_clock::now();
    const auto batch=elliptic.stations(1000,0,true,0);
    check(batch.size()==1000,"Station batch lost copies");
    std::cout<<"1000 exact ellipse stations: "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms\n";
}
}
int main(){try{circles();open_paths();splines();std::cout<<"Planar Pattern exact route equations passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
