#include <zima/document/helical_base_curve.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>

namespace zima::document::helical_geometry {
namespace {
using V=kernel::Vec3;
constexpr double incidence=1e-7;
constexpr const char* invalid="Základní skica musí obsahovat jeden uzavřený obrys bez větvení.";
double distance(V a,V b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
V unit(V a){const double n=std::hypot(a.x,a.y,a.z);if(!(n>1e-12))throw std::runtime_error(invalid);return {a.x/n,a.y/n,a.z/n};}
// Adaptive integration is split at every native knot. Error is bounded in
// model units, independently of the material/display approximation setting.
double integral(const std::function<double(double)>& f,double a,double b,double tolerance=1e-10) {
    if(b<=a)return 0.;
    const auto refine=[&](auto&& self,double a,double b,double fa,double fm,double fb,double estimate,double eps,int depth)->double {
        const double m=(a+b)*.5,fl=f((a+m)*.5),fr=f((m+b)*.5);
        const double l=(m-a)*(fa+4*fl+fm)/6,r=(b-m)*(fm+4*fr+fb)/6,error=l+r-estimate;
        if(!std::isfinite(error))throw std::runtime_error("Nelze vyhodnotit základní obrys v požadované přesnosti.");
        if(std::abs(error)<=15*eps)return l+r+error/15;
        if(depth==0)throw std::runtime_error("Nelze vyhodnotit základní obrys v požadované přesnosti.");
        return self(self,a,m,fa,fl,fm,l,eps*.5,depth-1)+self(self,m,b,fm,fr,fb,r,eps*.5,depth-1);
    };
    const double fa=f(std::nextafter(a,b)),fm=f((a+b)*.5),fb=f(std::nextafter(b,a));
    return refine(refine,a,b,fa,fm,fb,(b-a)*(fa+4*fm+fb)/6,tolerance,20);
}
struct Piece {
    kernel::BSplineGeometry curve;
    // Fine integration brackets accelerate inversion; they do not define its
    // geometry. Every returned point is evaluated on the native rational curve.
    std::vector<double> parameters{0.},stations{0.};
    double length{};
    double speed(double u)const {const auto d=kernel::bspline_derivative(curve,u);return std::hypot(d.x,d.y,d.z);}
    double arc(double a,double b)const{return integral([&](double u){return speed(u);},a,b);}
    double station(double u)const {
        const auto i=std::min(parameters.size()-2,static_cast<std::size_t>(std::upper_bound(parameters.begin(),parameters.end(),u)-parameters.begin()-1));
        return stations[i]+arc(parameters[i],u);
    }
    double parameter(double s)const {
        if(s<=0)return 0.;if(s>=length)return 1.;
        const auto i=static_cast<std::size_t>(std::upper_bound(stations.begin(),stations.end(),s)-stations.begin()-1);
        const double a=parameters[i],b=parameters[i+1],target=s-stations[i];
        double lo=a,hi=b,u=std::lerp(a,b,target/(stations[i+1]-stations[i]));
        for(int iteration=0;iteration<40;++iteration) {
            const double error=arc(a,u)-target;
            if(std::abs(error)<1e-9)return u;
            if(error<0)lo=u;else hi=u;
            const double next=u-error/speed(u);
            u=std::isfinite(next)&&next>lo&&next<hi?next:(lo+hi)*.5;
        }
        throw std::runtime_error("Nelze vyhodnotit základní obrys v požadované přesnosti.");
    }
};
std::vector<double> knots(const kernel::BSplineGeometry& c) {
    std::vector<double> result{0.};
    const double a=c.knots[c.degree],span=c.knots[c.poles.size()]-a;
    for(std::size_t i=c.degree+1;i<=c.poles.size();++i) {
        const double u=(c.knots[i]-a)/span;
        if(u>result.back())result.push_back(u);
    }
    return result;
}
void reverse(kernel::BSplineGeometry& c){std::reverse(c.poles.begin(),c.poles.end());kernel::reverse_bspline_parameters(c.knots,c.weights);}
}
struct BaseContour::Data {
    std::vector<Piece> pieces;
    std::vector<double> starts,boundaries;
    V center;
    double total{};
};
BaseContour::BaseContour(const sketcher::Sketch& source) {
    const auto s=source.evaluated_profile_sketch();
    std::vector<kernel::BSplineGeometry> available;
    const auto collect=[&](const auto& values){for(const auto& v:values)if(!v.construction)available.push_back(sketcher::sketch_curve_geometry(s,v.id));};
    try {
        collect(s.segments);collect(s.arcs);collect(s.circles);collect(s.ellipses);collect(s.elliptical_arcs);collect(s.bsplines);
        for(const auto& c:available)c.validate();
    }catch(const std::exception&){throw std::runtime_error(invalid);}
    if(available.empty()||std::ranges::any_of(s.texts,[](const auto& text){return text.modeling_geometry;}))throw std::runtime_error(invalid);
    std::vector<kernel::BSplineGeometry> ordered{std::move(available.front())};available.erase(available.begin());
    while(!available.empty()) {
        const auto endpoint=kernel::bspline_value(ordered.back(),1);
        if(distance(endpoint,kernel::bspline_value(ordered.front(),0))<incidence)throw std::runtime_error(invalid);
        auto found=available.end();bool reversed=false;
        for(auto it=available.begin();it!=available.end();++it) {
            const bool a=distance(endpoint,kernel::bspline_value(*it,0))<incidence,b=distance(endpoint,kernel::bspline_value(*it,1))<incidence;
            if(a||b){if(a==b||found!=available.end())throw std::runtime_error(invalid);found=it;reversed=b;}
        }
        if(found==available.end())throw std::runtime_error(invalid);
        if(reversed)reverse(*found);ordered.push_back(std::move(*found));available.erase(found);
    }
    if(distance(kernel::bspline_value(ordered.front(),0),kernel::bspline_value(ordered.back(),1))>=incidence)throw std::runtime_error(invalid);
    // Green's theorem on exact curves determines the center and canonical CCW
    // traversal, independently of authoring/storage order and the start point.
    const auto anchor=kernel::bspline_value(ordered.front(),0);
    double area2=0,mx=0,my=0;
    for(const auto& c:ordered) {
        const auto breaks=knots(c);
        for(std::size_t i=1;i<breaks.size();++i)for(int moment=0;moment<3;++moment) {
            const auto f=[&](double u){auto p=kernel::bspline_value(c,u);const auto d=kernel::bspline_derivative(c,u);p.x-=anchor.x;p.y-=anchor.y;
                return moment==0?p.x*d.y-p.y*d.x:moment==1?p.x*p.x*d.y:-p.y*p.y*d.x;};
            // Moments scale cubically. Relative integration tolerance is measured
            // from each knot span, with an absolute floor for symmetric moments.
            const double a=breaks[i-1],b=breaks[i],scale=std::max({1.,std::abs(f((a+b)*.5)),std::abs(f(std::lerp(a,b,.25))),std::abs(f(std::lerp(a,b,.75)))});
            const double value=integral(f,a,b,1e-11*scale);
            (moment==0?area2:moment==1?mx:my)+=value;
        }
    }
    if(!std::isfinite(area2)||std::abs(area2)<1e-12)throw std::runtime_error(invalid);
    auto data=std::make_shared<Data>();data->center={anchor.x+mx/area2,anchor.y+my/area2,0};
    if(area2<0){std::reverse(ordered.begin(),ordered.end());for(auto& c:ordered)reverse(c);}
    for(auto& c:ordered) {
        Piece piece;piece.curve=std::move(c);const auto breaks=knots(piece.curve);
        data->starts.push_back(data->total);
        for(std::size_t i=1;i<breaks.size();++i) {
            data->boundaries.push_back(data->total+piece.length);
            for(int j=1;j<=16;++j) {
                const double u=std::lerp(breaks[i-1],breaks[i],j/16.);
                piece.length+=piece.arc(piece.parameters.back(),u);
                piece.parameters.push_back(u);piece.stations.push_back(piece.length);
            }
        }
        if(!(piece.length>incidence))throw std::runtime_error(invalid);
        data->total+=piece.length;data->pieces.push_back(std::move(piece));
    }
    // A tangent-continuous orbit gives one section frame at every station,
    // including the seam. This covers native corner fillets and closed splines.
    for(std::size_t i=0;i<data->pieces.size();++i) {
        const auto& c=data->pieces[i].curve;const auto breaks=knots(c);
        const auto check=[&](V a,V b){a=unit(a);b=unit(b);if(a.x*b.x+a.y*b.y+a.z*b.z<1-1e-7)throw std::runtime_error("Úseky základního obrysu musí navazovat tečně.");};
        check(kernel::bspline_derivative(c,1),kernel::bspline_derivative(data->pieces[(i+1)%data->pieces.size()].curve,0));
        for(std::size_t j=1;j+1<breaks.size();++j)check(kernel::bspline_derivative(c,std::nextafter(breaks[j],0.)),kernel::bspline_derivative(c,breaks[j]));
    }
    data_=std::move(data);
}
kernel::Vec3 BaseContour::center()const{return data_->center;}
double BaseContour::length()const{return data_->total;}
const std::vector<double>& BaseContour::boundaries()const{return data_->boundaries;}
double BaseContour::station(V point)const {
    std::optional<double> found;
    for(std::size_t i=0;i<data_->pieces.size();++i) {
        const auto& p=data_->pieces[i];const auto projection=kernel::project_bspline(p.curve,point);
        if(projection.squared_distance>incidence*incidence)continue;
        double value=data_->starts[i]+p.station(projection.parameter);
        if(value>=data_->total-1e-8)value=0;
        if(found&&std::abs(*found-value)>incidence)throw std::runtime_error("Počáteční bod musí jednoznačně ležet na základním obrysu.");
        found=value;
    }
    if(!found)throw std::runtime_error("Počáteční bod musí jednoznačně ležet na základním obrysu.");
    return *found;
}
std::pair<V,V> BaseContour::at(double station)const {
    station=std::fmod(station,data_->total);if(station<0)station+=data_->total;
    const auto i=static_cast<std::size_t>(std::upper_bound(data_->starts.begin(),data_->starts.end(),station)-data_->starts.begin()-1);
    const auto& piece=data_->pieces[i];const double u=piece.parameter(station-data_->starts[i]);
    return {kernel::bspline_value(piece.curve,u),unit(kernel::bspline_derivative(piece.curve,u))};
}
}
