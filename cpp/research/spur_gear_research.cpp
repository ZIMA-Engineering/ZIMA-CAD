// Standalone numerical research, not a product command or a manufacturing validator.
// Build/run instructions and limitations: doc/SPUR_GEAR_RESEARCH.md.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
constexpr double pi=std::numbers::pi, alpha=20*pi/180;
struct P { double x,y; P operator+(P b)const{return {x+b.x,y+b.y};}
    P operator-(P b)const{return {x-b.x,y-b.y};} P operator*(double k)const{return {x*k,y*k};} };
double norm(P p){return std::hypot(p.x,p.y);}
double cross(P a,P b){return a.x*b.y-a.y*b.x;}
P rotate(P p,double a){return {p.x*std::cos(a)-p.y*std::sin(a),p.x*std::sin(a)+p.y*std::cos(a)};}
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
double inv(double a){return std::tan(a)-a;}
double inverse_inv(double value){double lo=0,hi=pi/2-1e-8;for(int i=0;i<100;++i){double mid=(lo+hi)/2;if(inv(mid)<value)lo=mid;else hi=mid;}return (lo+hi)/2;}
double shift_sum(double m,int z1,int z2,double a){
    double c=m*(z1+z2)*std::cos(alpha)/(2*a);require(c>0&&c<=1,"No real working pressure angle");
    return (z1+z2)*(inv(std::acos(c))-inv(alpha))/(2*std::tan(alpha));
}
double thickness(double m,int z,double x,double radius){
    double rb=m*z*std::cos(alpha)/2;
    return 2*radius*(pi/(2*z)+2*x*std::tan(alpha)/z+inv(alpha)-inv(std::acos(rb/radius)));
}
double undercut_limit(int z){return 1-z*std::pow(std::sin(alpha),2)/2;}

// Analytical rack envelope in gear coordinates. The rack is above the gear;
// its reference line is at r+x*m and translates by -r*phi as the gear rotates.
// A rounded cutter corner is parameterized by theta from -pi/2 to -alpha.
void verify_root(double m,int z,double x){
    const double r=m*z/2,h=1.25*m,rho=.25*m/(1-std::sin(alpha));
    const double vc=-h+rho,vt=vc-rho*std::sin(alpha);
    const double uc=pi*m/4+vt*std::tan(alpha)-rho*std::cos(alpha);
    const auto sample=[&](double theta){
        double u=uc+rho*std::cos(theta),v=vc+rho*std::sin(theta);
        double du=-rho*std::sin(theta),dv=rho*std::cos(theta);
        double phi=(u+(dv/du)*(m*x+v))/r;
        P q={u-r*phi,r+m*x+v};
        P relative_velocity={m*x+v,-u+r*phi};
        require(std::abs(cross({du,dv},relative_velocity))<1e-10*m*m,"Rack envelope Jacobian residual");
        P point=rotate(q,-phi),center=rotate({uc-r*phi,r+m*x+vc},-phi);
        require(std::abs(norm(point-center)-rho)<1e-10*m,"Cutter radius residual");
        return point;
    };
    for(int i=0;i<=1000;++i)sample(-pi/2+(pi/2-alpha)*i/1000);
    require(std::abs(norm(sample(-pi/2))-(r+m*x-h))<1e-10*m,"Wrong root circle");
    double u=pi*m/4+vt*std::tan(alpha),phi=(u+(m*x+vt)/std::tan(alpha))/r;
    P line_end=rotate({u-r*phi,r+m*x+vt},-phi);
    require(norm(line_end-sample(-alpha))<1e-10*m,"Root/flank endpoint mismatch");
    double q=r*std::sin(alpha)+(m*x+vt)/std::sin(alpha);
    require(q>=0,"Fixture needs undercut branch trimming, outside this prototype");
    require(std::abs(norm(line_end)-std::hypot(r*std::cos(alpha),q))<1e-10*m,"Wrong form radius");
    // Check the generated flank's angular gap against the independently written
    // involute tooth-thickness equation, including the profile-shift phase.
    for(int i=0;i<=10;++i){
        double sample_v=vt+(m-vt)*i/10,sample_u=pi*m/4+sample_v*std::tan(alpha);
        double roll=(sample_u+(m*x+sample_v)/std::tan(alpha))/r;
        P point=rotate({sample_u-r*roll,r+m*x+sample_v},-roll);
        double radius=norm(point),gap_half_angle=std::atan2(point.x,point.y);
        double generated_width=2*pi*radius/z-2*radius*gap_half_angle;
        require(std::abs(generated_width-thickness(m,z,x,radius))<1e-9*m,"Generated tooth thickness mismatch");
    }
}

// A bounded research case: standard rounded rack, m=2, x=0. This is not
// the general envelope arrangement/trimming algorithm required by the product.
void verify_undercut(int z){
    const double m=2,r=m*z/2,rb=r*std::cos(alpha),h=1.25*m;
    const double rho=.25*m/(1-std::sin(alpha)),vc=-h+rho,vt=-m;
    const double uc=pi*m/4+vt*std::tan(alpha)-rho*std::cos(alpha);
    const auto arc=[&](double theta){
        double u=uc+rho*std::cos(theta),v=vc+rho*std::sin(theta);
        double phi=(u-v/std::tan(theta))/r;
        return rotate({u-r*phi,r+v},-phi);
    };
    const auto flank=[&](double v){
        double u=pi*m/4+v*std::tan(alpha),phi=(u+v/std::tan(alpha))/r;
        return rotate({u-r*phi,r+v},-phi);
    };
    const auto positive_flank_v=[&](P p){
        double q=std::sqrt(std::max(0.,norm(p)*norm(p)-rb*rb));
        return (q-r*std::sin(alpha))*std::sin(alpha);
    };
    // Locate the base-circle crossing, then intersect the root envelope with
    // the positive involute branch at the same radius. This bracket is specific
    // to these fixtures, not an assumption about arbitrary cutter geometries.
    double lo=-pi/2,hi=-alpha;
    require(norm(arc(lo))<rb&&norm(arc(hi))>rb,"Missing undercut fixture bracket");
    for(int i=0;i<80;++i){double mid=(lo+hi)/2;if(norm(arc(mid))<rb)lo=mid;else hi=mid;}
    lo=hi;hi=-alpha;
    const auto residual=[&](double theta){P p=arc(theta);return cross(p,flank(positive_flank_v(p)));};
    require(residual(lo)>0&&residual(hi)<0,"Missing root/involute intersection bracket");
    for(int i=0;i<80;++i){double mid=(lo+hi)/2;if(residual(mid)>0)lo=mid;else hi=mid;}
    const double join=(lo+hi)/2,v_join=positive_flank_v(arc(join));
    require(norm(arc(join)-flank(v_join))<1e-9*m,"Undercut branch intersection mismatch");
    const double q_join=std::sqrt(norm(arc(join))*norm(arc(join))-rb*rb);
    require(q_join>0&&v_join>vt,"Undercut must remove a positive involute interval");

    // Independent, sampled cutter-sweep oracle, using inverse rigid motion and
    // membership in the full periodic rack. It does not use the envelope equation.
    // Sampling is evidence for these fixtures, not a proof of complete trimming.
    const auto removed=[&](P p){
        for(int i=0;i<=24000;++i){
            double phi=-pi+2*pi*i/24000;P rack=rotate(p,phi);
            double v=rack.y-r;
            if(v < -h)continue;
            double half=v<vt?uc+std::sqrt(std::max(0.,rho*rho-(v-vc)*(v-vc))):pi*m/4+v*std::tan(alpha);
            double u=std::remainder(rack.x+r*phi,pi*m);
            if(half-std::abs(u)>1e-8*m)return true;
        }
        return false;
    };
    for(int i=0;i<=20;++i){
        require(!removed(arc(-pi/2+(join+pi/2)*i/20)),"Retained root is inside swept cutter");
        double q_tip=std::sqrt(std::pow(r+m,2)-rb*rb);
        double v_tip=(q_tip-r*std::sin(alpha))*std::sin(alpha);
        require(!removed(flank(v_join+(v_tip-v_join)*i/20)),"Retained involute is inside swept cutter");
    }
    // Very slight undercut (z=17) is smaller than this sweep sampling can resolve.
    if(z<=15){
        require(removed(arc((join-alpha)/2)),"Discarded root branch was not cut away");
        double v_base=-r*std::pow(std::sin(alpha),2);
        require(removed(flank((v_base+v_join)/2)),"Discarded involute was not cut away");
    }
    std::cout<<"undercut,"<<z<<','<<undercut_limit(z)<<','<<rb<<','<<norm(arc(join))<<','<<q_join/rb<<'\n';
}

P involute(double rb,double t){return {rb*(std::cos(t)+t*std::sin(t)),rb*(std::sin(t)-t*std::cos(t))};}
P derivative(double rb,double t){return {rb*t*std::cos(t),rb*t*std::sin(t)};}
struct Segment{double a,b,bound;std::array<P,4> p;};
std::vector<Segment> approximate(double rb,double end,double tolerance){
    std::vector<Segment> result;
    const auto split=[&](auto&& self,double a,double b)->void{
        const double dt=b-a;
        // Coordinate-wise cubic Hermite remainder, combined conservatively in 2D.
        // |C''''(t)| = rb*sqrt(9+t*t), max on this positive interval at b.
        const double bound=std::sqrt(2.)*rb*std::sqrt(9+b*b)*std::pow(dt,4)/384;
        if(bound>tolerance){double mid=(a+b)/2;self(self,a,mid);self(self,mid,b);return;}
        auto pa=involute(rb,a),pb=involute(rb,b);
        result.push_back({a,b,bound,{pa,pa+derivative(rb,a)*(dt/3),pb-derivative(rb,b)*(dt/3),pb}});
    };
    split(split,0,end);return result;
}
P evaluate(const Segment& s,double u){auto p=s.p;for(int n=3;n>0;--n)for(int i=0;i<n;++i)p[i]=p[i]*(1-u)+p[i+1]*u;return p[0];}
volatile double checksum=0;
}

int main(){try{
    std::cout<<std::setprecision(12);
    // KG prints 0.2557 after rounded intermediate values; direct evaluation is
    // 0.255772352674. Compare to the precision of that published value.
    require(std::abs(shift_sum(2,20,60,80.5)-.2557)<1e-4,"KG published worked example mismatch");
    require(std::abs(std::acos(80*std::cos(alpha)/80.5)*180/pi-20.955894)<1e-6,"KG working angle mismatch");
    std::cout<<"pair,z1,z2,m,a,x1,x2,alpha_w_deg,dw1,dw2,da1,df1,tip_arc_mm,contact_ratio,clearance_1,clearance_2,form_diameter_1,active_start_diameter_1\n";
    for(int z:{14,15}){
        const double m=2,a=55.3,x=shift_sum(m,z,40,a),aw=std::acos(m*(z+40)*std::cos(alpha)/(2*a));
        const double rw1=a*z/(z+40),rw2=a*40/(z+40),rb1=m*z*std::cos(alpha)/2,rb2=40*std::cos(alpha);
        const double k=z==14?.05:0,ra1=m*(z/2.+1+x-k),rf1=m*(z/2.-1.25+x),ra2=42,rf2=37.5;
        double q1=std::sqrt(ra1*ra1-rb1*rb1),q2=std::sqrt(ra2*ra2-rb2*rb2),span=a*std::sin(aw);
        double qf1=m*z/2*std::sin(alpha)+(m*x-m)/std::sin(alpha),qf2=40*std::sin(alpha)-m/std::sin(alpha);
        require(std::abs(inverse_inv(inv(alpha)+2*x*std::tan(alpha)/(z+40))-aw)<1e-12,"Independent pressure angle inversion mismatch");
        require(std::abs(thickness(m,z,x,rw1)+thickness(m,40,0,rw2)-2*pi*a/(z+40))<1e-10,"Zero-backlash tooth thickness mismatch");
        // Backlash is independent of radial profile shift. Keep the mate and x
        // fixed and allocate a reference-circle tooth thickness reduction to
        // the pinion only. This scalar check does not simulate that new cutter.
        const double j=.05,scale=std::cos(alpha)/std::cos(aw),delta_s1=j/scale;
        require(std::abs(2*pi*a/(z+40)-(thickness(m,z,x,rw1)-scale*delta_s1+thickness(m,40,0,rw2))-j)<1e-10,"Backlash thickness allocation mismatch");
        require(x>undercut_limit(z)&&span-q2>qf1&&span-q1>qf2,"Undercut or active involute start violation");
        require(a-ra2-rf1>0&&a-ra1-rf2>0&&thickness(m,z,x,ra1)>.2*m,"Tip clearance or chosen top-land screen failed");
        verify_root(m,z,x);verify_root(m,40,0);
        std::cout<<"pair,"<<z<<",40,"<<m<<','<<a<<','<<x<<",0,"<<aw*180/pi<<','<<2*rw1<<','<<2*rw2<<','<<2*ra1<<','<<2*rf1<<','<<thickness(m,z,x,ra1)<<','<<(q1+q2-span)/(pi*m*std::cos(alpha))<<','<<a-ra2-rf1<<','<<a-ra1-rf2<<','<<2*std::hypot(rb1,qf1)<<','<<2*std::hypot(rb1,span-q2)<<'\n';
    }
    std::cout<<"undercut,z,x_min,base_radius_mm,trimmed_form_radius_mm,lost_involute_roll\n";
    for(int z:{8,12,14,15,17})verify_undercut(z);
    std::cout<<"flank,m,z,x,tolerance_mm,segments,bound_mm,sampled_error_mm,min_us,median_us,max_us\n";
    for(auto fixture:{std::array<double,3>{2,14,shift_sum(2,14,40,55.3)},{2,15,shift_sum(2,15,40,55.3)},{2,40,0},{.5,12,.4},{5,100,0},{20,200,0}}){
        auto [m,zd,x]=fixture;int z=int(zd);double rb=m*z*std::cos(alpha)/2,ra=m*(z/2.+1+x),end=std::sqrt(ra*ra/(rb*rb)-1);
        // Tolerance sweep for research evidence only. The user's final decision
        // is ONE product accuracy policy, not three selectable quality modes.
        // The last value allocates one quarter of the proposed 0.001 mm total
        // error budget to curve fitting, also scaled down for small modules.
        for(double absolute:{.02,.005,.001,.00025}){
            double tolerance=std::min(absolute,absolute*m/2),error=0,bound=0;
            auto curve=approximate(rb,end,tolerance);
            for(const auto& s:curve){bound=std::max(bound,s.bound);for(int j=0;j<=400;++j){double u=j/400.;error=std::max(error,norm(evaluate(s,u)-involute(rb,s.a+(s.b-s.a)*u)));}}
            require(error<=bound+1e-10&&bound<=tolerance,"Involute error bound failed");
            std::vector<double> times;
            for(int batch=0;batch<32;++batch){auto start=std::chrono::steady_clock::now();double consume=0;
                for(int repeat=0;repeat<2000;++repeat){auto value=approximate(rb,end,tolerance);consume+=value.size();for(const auto& segment:value)for(P p:segment.p)consume+=p.x+p.y;}
                checksum=consume;double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/2000;
                if(batch)times.push_back(us);
            }
            std::sort(times.begin(),times.end());
            std::cout<<"flank,"<<m<<','<<z<<','<<x<<','<<tolerance<<','<<curve.size()<<','<<bound<<','<<error<<','<<times.front()<<','<<times[times.size()/2]<<','<<times.back()<<'\n';
        }
    }
    std::cout<<"PASS: pair/backlash algebra, rack envelope residuals, five undercut fixtures with sampled sweep checks, and bounded involute approximation. No full-solid or full-cycle pair collision test.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
