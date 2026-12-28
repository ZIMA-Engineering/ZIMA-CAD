#include <zima/mechanisms/hose.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::mechanisms {
namespace {
using V=kernel::Vec3;
using Span=kernel::Sweep3DRequest::PathSegment;
V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
V operator*(V a,double b){return {a.x*b,a.y*b,a.z*b};}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double norm(V a){return std::sqrt(dot(a,a));}
V unit(V a) {
    const auto n=norm(a);
    if(!(n>1e-12)||!std::isfinite(n))throw std::invalid_argument("Singular hose direction");
    return a*(1/n);
}
V rotate(V p,V from,V to) {
    const auto axis=cross(from,to);
    const double d=1+dot(from,to);
    if(d<1e-10)throw std::invalid_argument("Indeterminate hose section rotation");
    return p+cross(axis,p)+cross(axis,cross(axis,p))*(1/d);
}
struct Jet { V p,d,dd; };
struct Curve {
    V a,b,c{},u{},v{};
    double angle{};
    std::vector<std::array<V,4>> pieces;
    std::vector<double> knots;
    explicit Curve(const Span& s):a(s.start),b(s.end),pieces(s.bezier_spans) {
        if(s.arc_midpoint) {
            const V x=*s.arc_midpoint-a,y=b-a,n=cross(x,y);
            c=a+(cross(y,n)*dot(x,x)+cross(n,x)*dot(y,y))*(.5/dot(n,n));
            u=a-c;v=cross(unit(n),u);
            angle=std::atan2(dot(b-c,v),dot(b-c,u));
            if(angle<=0)angle+=2*std::numbers::pi;
        }else if(!s.bezier_control_points.empty()) {
            const auto& p=s.bezier_control_points;
            if(p.size()!=4)throw std::invalid_argument("Invalid hose rail");
            pieces.push_back({p[0],p[1],p[2],p[3]});
        }
        // A 2D Sweep may subdivide a single smooth interval adaptively.
        // Recover relative parameter widths from the two control handles
        // at each subdivision before applying the global chord correction.
        if(pieces.size()>1) {
            knots={0.,1.};
            double width=1;
            for(std::size_t i=1;i<pieces.size();++i) {
                const auto& left=pieces[i-1];const auto& right=pieces[i];
                const auto a=left[3]-left[2],b=right[1]-right[0];
                if(dot(unit(a),unit(b))<1-1e-10||norm(left[3]-right[0])>1e-7)
                    throw std::invalid_argument("Discontinuous hose rail");
                width*=norm(b)/norm(a);
                const double next=knots.back()+width;
                if(!std::isfinite(next)||next<=knots.back())throw std::invalid_argument("Singular hose interval");
                knots.push_back(next);
            }
            const double total=knots.back();
            for(auto& value:knots)value/=total;
        }
    }
    double knot(unsigned i)const{return knots.empty()?double(i):knots[i];}
    unsigned piece(double t)const {
        return knots.empty()?0:unsigned(std::upper_bound(knots.begin()+1,knots.end()-1,t)-knots.begin()-1);
    }
    unsigned count()const{return std::max(1u,unsigned(pieces.size()));}
    Jet operator()(double t)const {
        if(angle) {
            const double x=std::cos(angle*t),y=std::sin(angle*t);
            const auto r=u*x+v*y;
            return {c+r,(v*x-u*y)*angle,r*(-angle*angle)};
        }
        if(pieces.empty())return {a+(b-a)*t,b-a,{}};
        const unsigned i=piece(t);
        const double n=1/(knot(i+1)-knot(i));
        const double f=(t-knot(i))*n,g=1-f;
        const auto& p=pieces[i];
        return {p[0]*(g*g*g)+p[1]*(3*g*g*f)+p[2]*(3*g*f*f)+p[3]*(f*f*f),
                ((p[1]-p[0])*(g*g)+(p[2]-p[1])*(2*g*f)+(p[3]-p[2])*(f*f))*(3.*n),
                ((p[2]-p[1]*2+p[0])*g+(p[3]-p[2]*2+p[1])*f)*(6.*n*n)};
    }
};

// The chord and the residual of the authored rail are independent. Cubic
// Hermite corrections impose terminal derivatives. The bias term has zero
// value AND zero derivative at both ends, including shared stations.
struct Shape {
    const Curve* rail;
    double scale{1};
    V displacement{},start{},end{},bow{},skew{};
    Jet operator()(double t)const {
        const auto j=(*rail)(t);
        const V chord=rail->b-rail->a;
        const double u=1-t,w=t*u,h=1-2*t;
        const V shift=chord*(1-scale)+displacement;
        const V f=bow+skew*(2*t-1);
        return {rail->a+(j.p-rail->a)*scale+shift*t+start*(w*u)-end*(w*t)+f*(w*w),
                j.d*scale+shift+start*(u*(1-3*t))+end*(t*(3*t-2))+f*(2*w*h)+skew*(2*w*w),
                j.dd*scale+start*(6*t-4)+end*(6*t-2)+f*(2*h*h-4*w)+skew*(8*w*h)};
    }
};
double gauss(const Shape& s,double a,double b) {
    const double mid=(a+b)/2,h=(b-a)/2;
    const auto pair=[&](double x){return norm(s(mid-h*x).d)+norm(s(mid+h*x).d);};
    return h*(.5688888888888889*norm(s(mid).d)+.4786286704993665*pair(.5384693101056831)+
              .2369268850561891*pair(.906179845938664));
}
double integrate(const Shape& s,double a,double b,double whole,double tol,unsigned depth) {
    const double mid=(a+b)/2,l=gauss(s,a,mid),r=gauss(s,mid,b);
    if(std::abs(l+r-whole)<=tol)return l+r;
    if(!depth)throw std::invalid_argument("Unresolved hose length");
    return integrate(s,a,mid,l,tol/2,depth-1)+integrate(s,mid,b,r,tol/2,depth-1);
}
double length(const Shape& s,double tol) {
    const unsigned n=s.rail->count();
    double sum=0;
    for(unsigned i=0;i<n;++i) {
        const double a=s.rail->knot(i),b=s.rail->knot(i+1);
        sum+=integrate(s,a,b,gauss(s,a,b),tol/n,18);
    }
    return sum;
}
// Test the whole interval, not just vertices. Bound speed below and
// |P' x P''| above using the derivative of the cross product (P' x P''').
// Cubic pieces have constant third derivative and the bow is a quintic.
bool admissible(const Shape& shape,double radius) {
    const auto& rail=*shape.rail;
    if(rail.angle&&shape.scale==1&&norm(shape.displacement)+norm(shape.start)+norm(shape.end)+norm(shape.bow)+norm(shape.skew)==0)return norm(rail.u)>=radius;
    const unsigned n=rail.count();
    for(unsigned i=0;i<n;++i) {
        double third=norm(rail.u)*std::pow(rail.angle,3);
        if(!rail.pieces.empty()) {
            const auto& p=rail.pieces[i];
            const double inv=1/(rail.knot(i+1)-rail.knot(i));
            third=norm(p[3]-p[2]*3+p[1]*3-p[0])*6.*inv*inv*inv;
        }
        const double bound=third*std::abs(shape.scale)+6*norm(shape.start+shape.end)+
            12*norm(shape.bow)+24*norm(shape.skew);
        const auto check=[&](auto&& self,double a,double b,unsigned depth)->bool {
            const auto m=(a+b)/2,h=(b-a)/2;
            const auto j=shape(m);
            const double speed=norm(j.d),omega=norm(cross(j.d,j.dd));
            if(!(speed>1e-10)||omega*radius>speed*speed*speed)return false;
            const double delta=h*(norm(j.dd)+h*bound*.5),lo=speed-delta;
            if(lo>1e-10&&(omega+h*(speed+delta)*bound)*radius<=lo*lo*lo)return true;
            if(!depth)return false;
            return self(self,a,m,depth-1)&&self(self,m,b,depth-1);
        };
        if(!check(check,rail.knot(i),rail.knot(i+1),24))return false;
    }
    return true;
}
struct Rail {
    Curve curve;
    double budget;
    V first_width{},last_width{};
    Rail(const Span& s,double tol):curve(s),budget(length({&curve},tol/32)){}
};
// Reusable material stations. Gaussian length tables only locate sections
// for display; budgets and minimum radius use the analytic curves above.
struct Stations {
    Shape shape;
    std::array<double,65> sums{};
    explicit Stations(Shape s):shape(s) {
        for(unsigned i=1;i<sums.size();++i)sums[i]=sums[i-1]+partial(t(i-1),t(i));
    }
    double partial(double a,double b)const {
        if(shape.rail->knots.empty())return gauss(shape,a,b);
        double total=0;
        for(unsigned i=shape.rail->piece(a);a<b;++i) {
            const auto upper=std::min(b,shape.rail->knot(i+1));
            const auto coarse=gauss(shape,a,upper);
            total+=integrate(shape,a,upper,coarse,1e-9,16);
            a=upper;
        }
        return total;
    }
    double t(unsigned i)const{return double(i)/(sums.size()-1);}
    double fraction(double u)const {
        const auto i=std::min(unsigned(u*(sums.size()-1)),unsigned(sums.size()-2));
        return (sums[i]+partial(t(i),u))/sums.back();
    }
    Jet station(double f,double* parameter=nullptr)const {
        if(parameter)*parameter=std::clamp(f,0.,1.);
        if(f<=0)return shape(0);
        if(f>=1)return shape(1);
        const double target=f*sums.back();
        const auto i=unsigned(std::lower_bound(sums.begin()+1,sums.end(),target)-sums.begin())-1;
        double a=t(i),b=t(i+1),u=a+(b-a)*(target-sums[i])/(sums[i+1]-sums[i]);
        for(unsigned k=0;k<8;++k) {
            const double error=partial(t(i),u)+sums[i]-target;
            if(std::abs(error)<1e-9)break;
            if(error<0)a=u;else b=u;
            const auto next=u-error/norm(shape(u).d);
            u=next>a&&next<b?next:(a+b)/2;
        }
        if(parameter)*parameter=u;
        return shape(u);
    }
};
// Minimal rotations along a rail carry the width direction of a ribbon.
// The length and curvature checks are independent of this display frame.
struct Transport {
    std::array<V,65> tangents{},widths{};
    Transport(const Shape& s,V width) {
        for(unsigned i=0;i<widths.size();++i) {
            const auto t=unit(s(double(i)/(widths.size()-1)).d);
            if(i)width=rotate(width,tangents[i-1],t);
            tangents[i]=t;
            widths[i]=width=unit(width-t*dot(width,t));
        }
    }
    V at(double u,V tangent)const {
        const auto i=unsigned(std::clamp(u,0.,1.)*(widths.size()-1));
        return rotate(widths[i],tangents[i],tangent);
    }
};
V transverse(V axis,V guide) {
    auto side=guide-axis*dot(guide,axis);
    if(norm(side)<1e-8)side=cross(axis,std::abs(axis.z)<.9?V{0,0,1}:V{0,1,0});
    return unit(side);
}
struct Mapping { unsigned span{};double f{};V offset,tangent,width; };
Mapping project(V p,const std::vector<Stations>& route,const std::vector<Transport>& frames) {
    double best=std::numeric_limits<double>::infinity(),u=0;
    unsigned span=0;
    for(unsigned i=0;i<route.size();++i) {
        const auto& r=route[i];
        const auto test=[&](double t){
            const auto d=r.shape(t).p-p;
            if(dot(d,d)<best){best=dot(d,d);span=i;u=t;}
            return dot(d,d);
        };
        const auto& curve=*r.shape.rail;
        if(!curve.angle&&curve.pieces.empty()) {
            const auto d=curve.b-curve.a;
            test(std::clamp(dot(p-curve.a,d)/dot(d,d),0.,1.));
            continue;
        }
        const unsigned n=16*curve.count();
        const auto parameter=[&](unsigned index) {
            if(index==n)return 1.;
            const auto j=index/16;
            return std::lerp(curve.knot(j),curve.knot(j+1),(index%16)/16.);
        };
        double l=test(0),m=test(parameter(1));
        for(unsigned k=1;k<=n;++k) {
            const double next=k==n?std::numeric_limits<double>::infinity():test(parameter(k+1));
            if((m<=l&&m<=next)||(k==1&&l<m)||(k==n&&m<l)) {
                double a=parameter(k-1),b=parameter(std::min(n,k+1));
                double t=(a+b)/2;
                for(unsigned j=0;j<20;++j) {
                    const auto v=r.shape(t);
                    const double g=dot(v.p-p,v.d),h=dot(v.d,v.d)+dot(v.p-p,v.dd);
                    test(t);
                    if(std::abs(g)<1e-11)break;
                    if(g>0)b=t;else a=t;
                    const double candidate=t-g/h;
                    t=h>0&&candidate>a&&candidate<b?candidate:(a+b)/2;
                }
            }
            l=m;m=next;
        }
    }
    const auto& r=route[span];const auto v=r.shape(u);
    const auto tangent=unit(v.d);
    return {span,r.fraction(u),p-v.p,tangent,frames[span].at(u,tangent)};
}
}

kernel::RigidTransform hose_fitting_frame(const FlexibilityDefinition& d,bool last) {
    const auto& segments=d.hose->spans;
    const Curve curve(last?segments.back():segments.front());
    const auto x=unit(curve(last?1:0).d);
    const auto y=transverse(x,d.frame.direction({0,1,0})),z=cross(x,y);
    return {{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},last?curve.b:curve.a};
}

double hose_span_length(const Span& span,double tolerance) {
    if(!span.arc_midpoint&&span.bezier_control_points.empty()&&span.bezier_spans.empty())
        return std::hypot(span.end.x-span.start.x,span.end.y-span.start.y,span.end.z-span.start.z);
    return Rail(span,tolerance).budget;
}
struct PreparedHose::Data {
    FlexibilityDefinition d;
    std::vector<Rail> rails;
    std::vector<Mapping> samples;
    bool hinge{},smooth{};
    double radius;
    explicit Data(const FlexibilityDefinition& definition,const std::vector<FlexibilitySample>& points)
        :d(definition),radius(std::max(0.,d.hose->radius-d.linear_tolerance)) {
        const auto& path=*d.hose;
        if(path.spans.empty()||!(d.linear_tolerance>0)||!(path.radius>=0)||!(path.bias>=0&&path.bias<=1))
            throw std::invalid_argument("Invalid hose path");
        rails.reserve(path.spans.size());
        for(const auto& item:path.spans) {
            if(!rails.empty()&&norm(rails.back().curve.b-item.start)>d.linear_tolerance)
                throw std::invalid_argument("Disconnected hose");
            auto& rail=rails.emplace_back(item,d.linear_tolerance);
            if(!(rail.budget>0)||!admissible({&rail.curve},radius))
                throw std::invalid_argument("Invalid nominal bend radius");
            if(rails.size()>1) {
                const auto& prev=rails[rails.size()-2];
                smooth=dot(unit(prev.curve(1).d),unit(rail.curve(0).d))>1-1e-10;
                if(!smooth&&radius>0)throw std::invalid_argument("Sharp hose junction");
                hinge=smooth&&prev.budget>norm(prev.curve.b-prev.curve.a)+d.linear_tolerance&&!path.lock_start;
            }
        }
        std::vector<Stations> stations;
        std::vector<Transport> frames;
        stations.reserve(rails.size());frames.reserve(rails.size());
        for(auto& r:rails) {
            const auto& s=stations.emplace_back(Shape{&r.curve});
            r.first_width=transverse(unit(r.curve(0).d),d.frame.direction({0,1,0}));
            r.last_width=frames.emplace_back(s.shape,r.first_width).widths.back();
        }
        samples.reserve(points.size());
        for(const auto& sample:points)samples.push_back(project(sample.point,stations,frames));
    }

    // Length is convex in the amplitude (integral of a norm of affine
    // derivatives). On the increasing branch an interval brackets the
    // unique solution continuously connected to the nominal shape.
    template<class Make> bool solve(const Rail& r,Make make,Shape& result)const {
        const double tol=d.linear_tolerance;
        double low=0,high=1;
        auto error=[&](double k){return length(make(k),tol/32)-r.budget;};
        if(error(low)>tol/2)return false;
        while(error(high)<-tol/2) {
            high*=2;
            if(high>65536)return false;
        }
        for(unsigned it=0;it<55;++it) {
            const double mid=it?(low+high)/2:high;
            const auto delta=error(mid);
            if(std::abs(delta)<=tol/2) {
                result=make(mid);
                return admissible(result,radius);
            }
            if(delta>0)high=mid;else low=mid;
        }
        return false;
    }

    using Frame=kernel::RigidTransform;
    // Work in the moving start frame. A common motion of both fittings is
    // then exactly rigid, including a half turn or rotation about the hose.
    struct MotionSpan {
        Frame first,last;
        std::optional<Stations> stations;
        std::optional<Transport> widths;
        double roll{};
        void apply(const Mapping& m,const FlexibilitySample& p,FlexibilitySample& out)const {
            if(!stations||m.f<=0||m.f>=1) {
                const auto& transform=m.f>=1?last:first;
                out.point=transform.point(p.point);
                out.normal=transform.direction(p.normal);
                return;
            }
            double u{};
            const auto v=stations->station(m.f,&u);
            const auto x=unit(v.d),w=widths->at(u,x);
            const auto y=w*std::cos(m.f*roll)+cross(x,w)*std::sin(m.f*roll);
            const auto z=cross(x,y),binormal=cross(m.tangent,m.width);
            const auto map=[&](V a){return x*dot(a,m.tangent)+y*dot(a,m.width)+z*dot(a,binormal);};
            out.point=first.point(v.p+map(m.offset));
            out.normal=first.direction(map(p.normal));
        }
    };
    bool fit(const Rail& r,MotionSpan& span,double& previous)const {
        if(span.first==span.last&&std::abs(previous)<std::numbers::pi){previous=0;return true;}
        const auto& c=r.curve;
        const auto relative=span.first.inverse()*span.last;
        const V delta=relative.point(c.b)-c.b,original=c.b-c.a,chord=original+delta;
        const double distance=norm(chord),tol=d.linear_tolerance;
        if(!std::isfinite(distance)||distance<=tol||distance>r.budget+tol)return false;
        const auto t0=unit(c(0).d),t1=unit(relative.direction(c(1).d));
        Shape shape{&c};
        if(std::abs(distance-r.budget)<=tol/2) {
            if(norm(t0*distance-chord)>tol||norm(t1*distance-chord)>tol)return false;
            shape={&c,0,delta};
        }else {
            const bool straight=r.budget-norm(original)<tol/32;
            const auto axis=unit(chord);
            const auto bend=transverse(axis,r.first_width);
            // The control polygon bounds the zero-bow cubic's excess
            // length by speed * (|t0-axis| + |t1-axis|) / 3. Reserve
            // half the slack for bow, continuously through axial alignment.
            const auto deviations=norm(t0-axis)+norm(t1-axis);
            const auto speed=std::min(distance,1.5*(r.budget-distance)/std::max(1e-14,deviations));
            const auto candidate=[&](double k) {
                // At k=1 a curved rail has its original
                // residual and derivative magnitudes, with the two prescribed
                // directions. The added bow vanishes to first order at both ends.
                Shape s{&c,k,delta};
                const auto shift=chord-original*k;
                s.start=shift*(-1);
                s.end=(relative.direction(c(1).d)-c(1).d)*k-shift;
                if(straight) {
                    const auto h=bend*(4*r.budget*k);
                    s.bow=h;
                    s.skew=h*((d.hose->bias-.5)*2);
                    const double handle=speed+(distance-speed)*k;
                    s.start=t0*handle-c(0).d*k-shift;
                    s.end=t1*handle-c(1).d*k-shift;
                }else {
                    s.skew=bend*(norm(delta)*(d.hose->bias-.5)*8*k);
                }
                return s;
            };
            if(!solve(r,candidate,shape))return false;
        }
        if(dot(unit(shape(0).d),t0)<1-1e-10||dot(unit(shape(1).d),t1)<1-1e-10)return false;
        span.stations.emplace(shape);
        const auto w=span.widths.emplace(shape,r.first_width).widths.back();
        const auto target=relative.direction(r.last_width);
        const auto angle=std::atan2(dot(t1,cross(w,target)),dot(w,target));
        // Re-select the integer turn relative to the accepted pose. Derive
        // the fractional part from the new frame without integrating drift.
        constexpr double turn=2*std::numbers::pi;
        span.roll=angle+turn*std::round((previous-angle)/turn);
        previous=span.roll;
        return true;
    }

    // A free grip can swivel only when both neighbouring rails have slack
    // or when a taut neighbour determines its direction. A prescribed tangent
    // stays in the Part frame. The same rotation is used on both sides.
    Frame grip(std::size_t index,const Frame& first,const Frame& last)const {
        if((index==1&&d.hose->lock_first_grip)||(index+1==rails.size()&&d.hose->lock_start))return {};
        const auto& left=rails[index-1];const auto& right=rails[index];
        const auto center=left.curve.b;
        const auto l=center-left.curve.a,r=right.curve.b-center;
        const auto a=index==1?center-first.point(left.curve.a):l;
        const auto b=index+1==rails.size()?last.point(right.curve.b)-center:r;
        if(a==l&&b==r)return {};
        const auto tangent=unit(left.curve(1).d);
        if(dot(tangent,unit(right.curve(0).d))<1-1e-10)return {};
        const auto tol=d.linear_tolerance;
        V target=tangent+(unit(a)-unit(l)+unit(b)-unit(r))*.5;
        if(left.budget-norm(a)<=tol/2)target=unit(a);
        else if(right.budget-norm(b)<=tol/2)target=unit(b);
        target=unit(target);
        const auto x=rotate({1,0,0},tangent,target),y=rotate({0,1,0},tangent,target),z=cross(x,y);
        return {{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},center-rotate(center,tangent,target)};
    }

    bool spatial(const Frame& first,const Frame& last,const std::vector<FlexibilitySample>& source,
                 std::vector<FlexibilitySample>& out,double& travel,HoseRoll& roll)const {
        const auto n=rails.size();
        const auto& c=rails.back().curve;
        travel=norm(last.point(c.b)-(n==1?first.point(c.a):c.a))-norm(c.b-c.a);
        if((d.lower&&travel<*d.lower-d.linear_tolerance)||(d.upper&&travel>*d.upper+d.linear_tolerance))return false;
        const auto left=n>1?grip(1,first,last):Frame{};
        const auto right=n>2?grip(n-1,first,last):left;
        const auto frame=[&](std::size_t i) {
            if(!i)return first;
            if(i==n)return last;
            if(i==1)return left;
            if(i==n-1)return right;
            return Frame{};
        };
        // At most the two terminal rails and their immediate neighbours move.
        std::array<MotionSpan,4> spans;
        const auto slot=[&](std::size_t i){return i<2?i:4-(n-i);};
        for(std::size_t i=0;i<n;++i) {
            if(i>=2&&i+2<n)continue;
            auto& span=spans[slot(i)];
            span.first=frame(i);span.last=frame(i+1);
            if(!fit(rails[i],span,roll[slot(i)]))return false;
        }
        for(std::size_t i=0;i<source.size();++i) {
            const auto& m=samples[i];
            out[i]=source[i];
            if(source[i].role==FlexibilityRole::Fixed||(m.span>=2&&m.span+2<n))continue;
            spans[slot(m.span)].apply(m,source[i],out[i]);
        }
        return true;
    }

    using Motion=std::array<std::optional<Stations>,2>;
    bool calculate(double value,Motion& moved,kernel::RigidTransform& end)const {
        const auto& r=rails.back();const auto& c=r.curve;
        const double tol=d.linear_tolerance;
        const V axis=unit(c.b-c.a),delta=axis*value,chord=c.b-c.a+delta;
        const double span=norm(chord);
        if(dot(chord,axis)<=tol||span>r.budget+tol)return false;
        const auto& path=*d.hose;
        const V t0=unit(c(0).d),t1=unit(c(1).d);
        const bool pin=path.lock_start||(smooth&&!hinge);
        const bool straight=r.budget-norm(c.b-c.a)<tol/32;
        V bend=d.frame.direction({0,1,0});
        const V sag=c(.5).p-(c.a+c.b)*.5;
        if(norm(sag-axis*dot(sag,axis))>tol/32)bend=unit(sag-axis*dot(sag,axis));
        const auto candidate=[&](double k) {
            Shape s{&c,k,delta};
            if(straight) {
                // Both free ends can pivot. Prescribed ends instead use a
                // double zero, so the variable bow cannot rotate the tangent.
                const V h=bend*(k*r.budget);
                s.start=pin?V{}:h;
                s.end=path.lock_end?V{}:h*(-1);
                if(pin&&path.lock_end)s.bow=h*4;
                s.skew=h*((path.bias-.5)*4);
            }else {
                auto correction=[&](V t) {
                    const V v=chord-(c.b-c.a)*k;
                    return t*dot(t,v)-v;
                };
                if(pin)s.start=correction(t0);
                if(path.lock_end)s.end=correction(t1);
                s.skew=bend*(value*(path.bias-.5)*8);
            }
            return s;
        };
        Shape last{&c};
        if(std::abs(span-r.budget)<=tol/2) {
            if((pin&&norm(t0-axis)*span>tol)||(path.lock_end&&norm(t1-axis)*span>tol))return false;
            last={&c,0,delta};
        }else if(!solve(r,candidate,last))return false;
        const auto start=unit(last(0).d),finish=unit(last(1).d);
        if((pin&&dot(start,t0)<1-1e-10)||(path.lock_end&&dot(finish,t1)<1-1e-10))return false;
        if(hinge) {
            const auto& prev=rails[rails.size()-2];const auto& p=prev.curve;
            Shape before{&p};
            if(!solve(prev,[&](double k){
                Shape s{&p,k};
                const auto base=(p.b-p.a)*(1-k);
                const auto initial=unit(p(0).d);
                s.start=initial*dot(initial,base)-base;
                s.end=start*(k*norm(p(1).d)+dot(start,base))-p(1).d*k-base;
                return s;
            },before)||dot(unit(before(1).d),start)<1-1e-10||dot(unit(before(0).d),unit(p(0).d))<1-1e-10)return false;
            moved[0].emplace(before);
        }
        moved[1].emplace(last);
        end=d.frame;end.translation=c.b+delta;
        const auto x=rotate(end.direction({1,0,0}),t1,finish);
        const auto y=rotate(end.direction({0,1,0}),t1,finish);
        const auto z=cross(x,y);
        end.rotation={x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z};
        return end.valid();
    }
};
PreparedHose::PreparedHose(const FlexibilityDefinition& d,const std::vector<FlexibilitySample>& s)
    :data_(std::make_shared<Data>(d,s)){}
bool PreparedHose::evaluate_ends(const kernel::RigidTransform& first,const kernel::RigidTransform& last,
        const std::vector<FlexibilitySample>& source,std::vector<FlexibilitySample>& out,double& travel,HoseRoll& roll)const {
    try {
        return data_->spatial(first,last,source,out,travel,roll);
    }catch(const std::invalid_argument&){return false;}
}
bool PreparedHose::evaluate(double value,const std::vector<FlexibilitySample>& source,
        std::vector<FlexibilitySample>& out,kernel::RigidTransform& end)const {
    try {
        Data::Motion moved;
        if(!data_->calculate(value,moved,end))return false;
        const auto count=data_->rails.size();
        for(std::size_t i=0;i<source.size();++i) {
            const auto& s=data_->samples[i];
            out[i]=source[i];
            if(s.span+2<count||source[i].role==FlexibilityRole::Fixed)continue;
            const auto& stations=moved[s.span+2-count];
            if(!stations)continue;
            const auto frame=stations->station(s.f);
            const auto tangent=unit(frame.d);
            out[i].point=frame.p+rotate(s.offset,s.tangent,tangent);
            out[i].normal=rotate(source[i].normal,s.tangent,tangent);
        }
        return true;
    }catch(const std::invalid_argument&){return false;}
}
}
