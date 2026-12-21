#include <zima/flow/airfoil.hpp>
#include <zima/flow/finite_wing.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace zima::flow {
namespace {
using V=Velocity;
constexpr double pi=std::numbers::pi;
V operator+(V a,V b){ return {a.x+b.x,a.y+b.y}; }
V operator-(V a,V b){ return {a.x-b.x,a.y-b.y}; }
V operator*(V a,double b){ return {a.x*b,a.y*b}; }
V left(V a){ return {-a.y,a.x}; }
double dot(V a,V b){ return a.x*b.x+a.y*b.y; }
void require(bool ok) {
    if(!ok) throw std::invalid_argument("Invalid airfoil geometry or panel system");
}

// Partial pivoting with both freestream right hand sides.
void eliminate(std::vector<std::vector<double>>& a,std::vector<V>& b) {
    const auto n=b.size();
    for(std::size_t k=0;k<n;++k) {
        auto pivot=k;
        for(auto i=k+1;i<n;++i)
            if(std::abs(a[i][k])>std::abs(a[pivot][k]))pivot=i;
        require(std::abs(a[pivot][k])>1.e-12);
        std::swap(a[k],a[pivot]);
        std::swap(b[k],b[pivot]);
        for(auto i=k+1;i<n;++i) {
            const auto factor=a[i][k]/a[k][k];
            for(auto j=k+1;j<n;++j)a[i][j]-=factor*a[k][j];
            b[i]=b[i]-b[k]*factor;
        }
    }
    for(auto i=n;i-->0;) {
        for(auto j=i+1;j<n;++j)b[i]=b[i]-b[j]*a[i][j];
        b[i]=b[i]*(1./a[i][i]);
        require(std::isfinite(b[i].speed()));
    }
}
} // namespace

double Velocity::speed() const { return std::hypot(x,y); }
Velocity Basis::at(V w) const { return along*w.x+across*w.y; }

double Airfoil::height(double x,bool upper) const {
    auto it=std::lower_bound(stations.begin()+1,stations.end()-1,x,
        [](auto s,double x){return s.x<x;});
    const auto& a=it[-1];
    const auto& b=*it;
    const auto t=std::clamp((x-a.x)/(b.x-a.x),0.,1.);
    return upper?std::lerp(a.upper,b.upper,t):std::lerp(a.lower,b.lower,t);
}

std::array<V,2> PanelFlow::Panel::vortices(V p,bool self) const {
    // Integrate the uniform sheet and its first moment in panel coordinates.
    // The local normal points left. Use the exterior (right) limit on the panel.
    const V d=p-start;
    const double x=dot(d,tangent)/length,y=dot(d,left(tangent))/length;
    const double u=self?0.:.25/pi*std::log((x*x+y*y)/((x-1)*(x-1)+y*y));
    const double v=self?-.5:.5/pi*std::atan2(y,x*(x-1)+y*y);
    const V total=left(tangent)*u-tangent*v;
    const V end=left(tangent)*(x*u+y*v-.5/pi)-tangent*(x*v-y*u);
    return {total-end,end};
}

PanelFlow::PanelFlow(Airfoil foil):profile_(std::move(foil)) {
    const auto& s=profile_.stations;
    require(std::isfinite(profile_.chord_m)&&profile_.chord_m>0&&s.size()>=17&&s.size()<=321);
    const auto m=s.size()-1,n=2*m;
    require(s.front().x==0&&s.back().x==1&&s.front().upper==0&&s.front().lower==0
        &&s.back().upper==0&&s.back().lower==0);
    for(std::size_t i=1;i<=m;++i) {
        require(s[i].x-s[i-1].x>1.e-10);
        if(i<m)require(s[i].upper>s[i].lower&&std::abs(s[i].upper)<.5&&std::abs(s[i].lower)<.5);
    }
    const auto vertex=[&](std::size_t j) {
        const auto& p=s[j<=m?m-j:j-m];
        return V{p.x,j<=m?p.upper:p.lower};
    };
    for(std::size_t i=0;i<n;++i) {
        const V p=vertex(i),q=vertex(i+1),t=(q-p)*(1./(q-p).speed());
        panels_.push_back({p,t,{t.y,-t.x},(p+q)*.5,(q-p).speed()});
    }
    // A round or blunt end has no Kutta corner.
    require(dot(panels_.front().tangent,panels_.back().tangent)<0.);
    std::vector a(n+1,std::vector<double>(n+1));
    strengths_.resize(n+1);
    std::vector<V> influence(n*(n+1));
    for(std::size_t i=0;i<n;++i) {
        const auto& p=panels_[i];
        auto* row=influence.data()+i*(n+1);
        for(std::size_t j=0;j<n;++j) {
            const auto v=panels_[j].vortices(p.center,i==j);
            row[j]=row[j]+v[0];
            row[j+1]=row[j+1]+v[1];
        }
        // Zero normal velocity at all midpoints. The two independent
        // strengths at the trailing edge cancel (Kutta condition).
        for(std::size_t j=0;j<=n;++j)a[i][j]=dot(row[j],p.normal);
        strengths_[i]=p.normal*(-1.);
    }
    a[n][0]=a[n][n]=1.;
    eliminate(a,strengths_);
    for(std::size_t i=0;i<n;++i) {
        Basis b{{1,0},{0,1}};
        for(std::size_t j=0;j<=n;++j) {
            const auto v=influence[i*(n+1)+j];
            b.along=b.along+v*strengths_[j].x;
            b.across=b.across+v*strengths_[j].y;
        }
        surface_.push_back(b);
    }
}

Basis PanelFlow::exterior(double x,double y) const {
    Basis b{{1,0},{0,1}};
    for(std::size_t j=0;j<panels_.size();++j) {
        const auto v=panels_[j].vortices({x,y});
        b.along=b.along+v[0]*strengths_[j].x+v[1]*strengths_[j+1].x;
        b.across=b.across+v[0]*strengths_[j].y+v[1]*strengths_[j+1].y;
    }
    return b;
}

AirfoilResult PanelFlow::solve(double degrees) const {
    require(std::isfinite(degrees)&&std::abs(degrees)<=15.);
    AirfoilResult r;
    r.outline_m.reserve(panels_.size());
    r.tangential.reserve(panels_.size());
    r.wind={std::cos(degrees*pi/180.),std::sin(degrees*pi/180.)};
    for(std::size_t i=0;i<panels_.size();++i) {
        const auto& p=panels_[i];
        const auto v=surface_[i].at(r.wind);
        r.normal_residual=std::max(r.normal_residual,std::abs(dot(v,p.normal)));
        r.outline_m.push_back({p.start.x*profile_.chord_m,p.start.y*profile_.chord_m});
        r.tangential.push_back(dot(v,p.tangent));
        r.cl-=v.cp()*dot(p.normal,left(r.wind))*p.length;
        r.circulation_cl-=dot(strengths_[i]+strengths_[i+1],r.wind)*p.length;
    }
    require(std::isfinite(r.cl)&&r.normal_residual<1.e-8);
    return r;
}

std::vector<SkinLoad> AirfoilResult::skin_loads(double density,double speed) const {
    const double dynamic=.5*density*speed*speed;
    require(density>0&&speed>0&&std::isfinite(dynamic));
    require(!outline_m.empty()&&outline_m.size()==tangential.size());
    std::vector<SkinLoad> loads;
    loads.reserve(outline_m.size());
    for(std::size_t i=0;i<outline_m.size();++i) {
        const auto [x,y]=outline_m[i];
        const auto [u,v]=outline_m[(i+1)%outline_m.size()];
        const double pressure=dynamic*(1.-tangential[i]*tangential[i]);
        // The contour runs counterclockwise. Integrating -p*n ds on this
        // linear segment gives the resultant at its midpoint, or half at
        // each end for a matching linear finite element.
        const double fx=pressure*(y-v),fy=pressure*(u-x);
        const double mz=.5*((x+u)*fy-(y+v)*fx);
        require(std::isfinite(fx)&&std::isfinite(fy)&&std::isfinite(mz));
        loads.push_back({x,y,u,v,pressure,fx,fy,mz});
    }
    return loads;
}

double AirfoilResult::lift_per_m(double density,double speed,double chord_m) const {
    require(density>0&&speed>0&&chord_m>0&&std::isfinite(density*speed*speed*chord_m));
    return .5*density*speed*speed*chord_m*cl;
}

FiniteWing::FiniteWing(const PanelFlow& section,double span,Planform plan,double degrees,unsigned modes)
    :span_(span),incidence_deg_(degrees) {
    require(span>0.&&std::isfinite(span)&&std::abs(degrees)<=15.&&modes>=2&&modes<=96);
    require(plan==Planform::Rectangular||plan==Planform::Elliptic);
    const auto chord=section.profile().chord_m;
    const bool elliptic=plan==Planform::Elliptic;
    area_=span*chord*(elliptic?pi/4.:1.);
    const double aspect=span*span/area_;
    require(area_>0.&&std::isfinite(area_)&&aspect>0.&&std::isfinite(aspect));

    // The section circulation is linear in the incident velocity vector.
    // Recover both basis coefficients and linearize at zero lift.
    const auto pos=section.solve(1.).circulation_cl,neg=section.solve(-1.).circulation_cl;
    const double x=(pos+neg)/(2.*std::cos(pi/180.)),y=(pos-neg)/(2.*std::sin(pi/180.));
    const double slope=std::hypot(x,y),zero=std::atan2(-x,y);
    require(y>0.&&std::isfinite(slope));

    // Span coordinate = b cos(theta)/2. Odd harmonics enforce bilateral
    // symmetry. The two RHS components represent incidence and camber.
    std::vector<std::vector<double>> a(modes,std::vector<double>(modes));
    std::vector<V> rhs(modes,{degrees*pi/180.,-zero});
    for(unsigned i=0;i<modes;++i) {
        const double theta=(i+1)*pi/(2*modes),s=std::sin(theta);
        const double c=elliptic?chord*s:chord;
        for(unsigned j=0;j<modes;++j) {
            const unsigned n=2*j+1;
            a[i][j]=(4.*span/(slope*c)+n/s)*std::sin(n*theta);
        }
    }
    eliminate(a,rhs);
    odd_.reserve(modes);
    for(const auto r:rhs) {
        const double value=r.x+r.y;
        cdi_+=(2*odd_.size()+1)*value*value;
        odd_.push_back(value);
    }
    cl_=pi*aspect*odd_.front();
    cdi_*=pi*aspect;
    require(std::isfinite(cl_)&&std::isfinite(cdi_));
}

double FiniteWing::mean_circulation(double z0,double z1) const {
    require(z0>=-.5*span_&&z0<z1&&z1<=.5*span_);
    const auto a=std::acos(2.*z1/span_),b=std::acos(2.*z0/span_);
    // z = b_span cos(theta)/2. Integrate each Fourier mode against
    // sin(theta) so that the strip sum preserves the analytic lift.
    const auto integral=[&](unsigned k) {
        return k?(std::sin(k*b)-std::sin(k*a))/k:b-a;
    };
    double sum=0.;
    for(unsigned j=0;j<odd_.size();++j)
        sum+=odd_[j]*(integral(2*j)-integral(2*j+2));
    return .5*span_*span_*sum/(z1-z0);
}

WingStation FiniteWing::at(double position,double density,double speed) const {
    const double eta=std::abs(position)/(.5*span_);
    require(eta<=1.&&density>0.&&speed>0.&&std::isfinite(density*speed*speed));
    const double theta=std::acos(eta),s=std::sin(theta);
    double sum=0.,induced=0.;
    for(std::size_t j=0;j<odd_.size();++j) {
        const double n=2.*j+1.,wave=std::sin(n*theta);
        sum+=odd_[j]*wave;
        induced+=n*odd_[j]*(s>0.?wave/s:n);
    }
    const double lift=2.*density*speed*speed*span_*sum;
    require(std::isfinite(lift)&&std::isfinite(induced));
    return {lift,induced};
}

std::vector<WingSlice> FiniteWing::slices(const PanelFlow& section,unsigned intervals) const {
    require(intervals>=2&&intervals<=1024);
    std::vector<WingSlice> slices;
    slices.reserve(intervals+1);
    for(unsigned i=0;i<=intervals;++i) {
        const double eta=std::sin((double(i)/intervals-.5)*pi);
        const auto angle=at(.5*span_*eta,1.,1.).induced_angle_rad*180./pi;
        slices.push_back({eta,angle,section.solve(incidence_deg_-angle).tangential});
    }
    return slices;
}
} // namespace zima::flow
