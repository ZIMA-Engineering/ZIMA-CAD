#pragma once
// Shared analytic gear arithmetic; no document or OCCT dependency.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace zima::kernel::gearing {
inline constexpr double pi=std::numbers::pi;
struct Point {
    double x{},y{};
    Point operator+(Point b)const{return {x+b.x,y+b.y};}
    Point operator-(Point b)const{return {x-b.x,y-b.y};}
    Point operator*(double s)const{return {x*s,y*s};}
};
inline double norm(Point p){return std::hypot(p.x,p.y);}
inline double cross(Point a,Point b){return a.x*b.y-a.y*b.x;}
inline Point rotate(Point p,double a){return {p.x*std::cos(a)-p.y*std::sin(a),p.x*std::sin(a)+p.y*std::cos(a)};}
inline double involute(double a){return std::tan(a)-a;}
inline void require(bool b,const char* message){if(!b)throw std::invalid_argument(message);}

namespace detail {
// Outward-rounded interval arithmetic for the Hermite derivative bound.
struct Interval {
    double lo{},hi{};
    Interval()=default;
    Interval(double v):lo(v),hi(v){}
    Interval(double a,double b):lo(a),hi(b){}
};
inline double down(double x){return std::nextafter(x,-std::numeric_limits<double>::infinity());}
inline double up(double x){return std::nextafter(x,std::numeric_limits<double>::infinity());}
inline Interval operator+(Interval a,Interval b){return {down(a.lo+b.lo),up(a.hi+b.hi)};}
inline Interval operator-(Interval a,Interval b){return {down(a.lo-b.hi),up(a.hi-b.lo)};}
inline Interval operator-(Interval a){return {-a.hi,-a.lo};}
inline Interval operator*(Interval a,Interval b){
    const std::array v{a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi};
    return {down(*std::min_element(v.begin(),v.end())),up(*std::max_element(v.begin(),v.end()))};
}
inline Interval operator/(Interval a,Interval b){
    require(b.lo>0||b.hi<0,"Gear curve interval crosses a singularity");
    return a*Interval{down(1/b.hi),up(1/b.lo)};
}
inline Interval sin(Interval a){
    if(a.hi-a.lo>=2*pi)return {-1,1};
    double lo=std::min(std::sin(a.lo),std::sin(a.hi)),hi=std::max(std::sin(a.lo),std::sin(a.hi));
    if(std::ceil((a.lo-pi/2)/(2*pi))<=std::floor((a.hi-pi/2)/(2*pi)))hi=1;
    if(std::ceil((a.lo+pi/2)/(2*pi))<=std::floor((a.hi+pi/2)/(2*pi)))lo=-1;
    // Include a conservative libm rounding guard. This is not a formal proof
    // that every platform's transcendental implementation is correctly rounded.
    constexpr double guard=8*std::numeric_limits<double>::epsilon();
    return {down(lo-guard),up(hi+guard)};
}
inline Interval cos(Interval a){return sin(a+Interval(pi/2));}
inline double sin(double a){return std::sin(a);}
inline double cos(double a){return std::cos(a);}
inline double magnitude(Interval a){return std::max(std::abs(a.lo),std::abs(a.hi));}

// Taylor coefficients through derivative order four. Evaluating with interval
// coefficient zero bounds derivatives across an entire parameter interval.
template<class T> struct Jet {
    std::array<T,5> c{};
    Jet()=default;
    Jet(double v){c[0]=T(v);}
    static Jet variable(T v){Jet j;j.c[0]=v;j.c[1]=T(1);return j;}
};
template<class T> Jet<T> operator+(Jet<T> a,const Jet<T>& b){for(int i=0;i<5;++i)a.c[i]=a.c[i]+b.c[i];return a;}
template<class T> Jet<T> operator-(Jet<T> a,const Jet<T>& b){for(int i=0;i<5;++i)a.c[i]=a.c[i]-b.c[i];return a;}
template<class T> Jet<T> operator-(Jet<T> a){for(auto& x:a.c)x=-x;return a;}
template<class T> Jet<T> operator*(const Jet<T>& a,const Jet<T>& b){Jet<T> r;for(int n=0;n<5;++n)for(int k=0;k<=n;++k)r.c[n]=r.c[n]+a.c[k]*b.c[n-k];return r;}
template<class T> Jet<T> operator/(const Jet<T>& a,const Jet<T>& b){
    Jet<T> r;
    for(int n=0;n<5;++n){T v=a.c[n];for(int k=1;k<=n;++k)v=v-b.c[k]*r.c[n-k];r.c[n]=v/b.c[0];}return r;
}
template<class T> std::pair<Jet<T>,Jet<T>> sincos(const Jet<T>& a){
    Jet<T> s,c;s.c[0]=sin(a.c[0]);c.c[0]=cos(a.c[0]);
    for(int n=1;n<5;++n){
        for(int k=1;k<=n;++k){s.c[n]=s.c[n]+T(k)*a.c[k]*c.c[n-k];c.c[n]=c.c[n]-T(k)*a.c[k]*s.c[n-k];}
        s.c[n]=s.c[n]/T(n);c.c[n]=c.c[n]/T(n);
    }return {s,c};
}
template<class T> Jet<T> sin(const Jet<T>& x);
template<class T> Jet<T> cos(const Jet<T>& x);
template<class T> Jet<T> sin(const Jet<T>& x){return sincos(x).first;}
template<class T> Jet<T> cos(const Jet<T>& x){return sincos(x).second;}
}

struct Cubic { double first{},last{},error_bound{};std::array<Point,4> poles; };
inline Point evaluate(const Cubic& c,double t){auto p=c.poles;for(int n=3;n>0;--n)for(int i=0;i<n;++i)p[i]=p[i]*(1-t)+p[i+1]*t;return p[0];}

}
