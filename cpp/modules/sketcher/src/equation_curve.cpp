#include <zima/sketcher/equation_curve.hpp>
#include <zima/document/relation_program.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <numeric>
#include <limits>
#include <zima/document/relation_function.hpp>

namespace zima::sketcher {
namespace {
using Point=kernel::Vec3;
using namespace zima::document;
constexpr unsigned degree=9;
constexpr double tolerance=1.e-8;
constexpr std::size_t max_poles=2048;
using Span=std::array<Point,degree+1>;

[[noreturn]] void invalid() {
    throw std::invalid_argument("Invalid curve equation or parameter range.");
}

double scalar(const RelationValue& v) {
    const auto* x=std::get_if<double>(&v.data);
    if(!x||!std::isfinite(*x)||v.units!=std::array<int,3>{})invalid();
    return *x;
}

// Invert the small Bernstein collocation matrix once, at fixed Chebyshev
// extrema. Every span interpolates both ends, including shared boundaries.
double node(unsigned i) {
    return .5*(1.-std::cos(std::numbers::pi*i/degree));
}
auto inverse() {
    std::array<std::array<double,2*(degree+1)>,degree+1> a{};
    for(unsigned i=0;i<=degree;++i) {
        const double t=node(i);
        double factor=1.;
        for(unsigned j=0;j<=degree;++j) {
            a[i][j]=factor*std::pow(t,j)*std::pow(1.-t,degree-j);
            factor*=double(degree-j)/(j+1);
        }
        a[i][degree+1+i]=1.;
    }
    for(unsigned i=0;i<=degree;++i) {
        unsigned pivot=i;
        for(unsigned j=i+1;j<=degree;++j)
            if(std::abs(a[j][i])>std::abs(a[pivot][i]))pivot=j;
        std::swap(a[i],a[pivot]);
        const double diagonal=a[i][i];
        for(auto& x:a[i])x/=diagonal;
        for(unsigned j=0;j<=degree;++j)if(j!=i) {
            const double factor=a[j][i];
            for(unsigned k=0;k<a[i].size();++k)a[j][k]-=factor*a[i][k];
        }
    }
    return a;
}
Point at(Span p,double t) {
    for(unsigned n=degree;n>0;--n)for(unsigned j=0;j<n;++j)
        p[j]={std::lerp(p[j].x,p[j+1].x,t),std::lerp(p[j].y,p[j+1].y,t),0};
    return p[0];
}
double distance(Point a,Point b) {return std::hypot(a.x-b.x,a.y-b.y);}
}

kernel::BSplineGeometry legacy_equation_geometry(const CurveEquation& equation) {
    for(const auto* field:{&equation.x,&equation.y,&equation.start,&equation.end})
        if(field->empty()||field->size()>512||field->find_first_of("\r\n#")!=std::string::npos)invalid();
    if(equation.parameters.size()>2048)invalid();
    const RelationProgram constants(equation.parameters+"\ncurve_start = "+equation.start+
        "\ncurve_end = "+equation.end);
    const auto values=constants.evaluate({},12);
    const double a=scalar(values.at("curve_start")),b=scalar(values.at("curve_end"));
    if(a==b||!std::isfinite(b-a))invalid();
    RelationInputs inputs;
    for(const auto& [name,value]:values) {
        if(name=="t")invalid();
        scalar(value);
        inputs[name].value=value;
    }
    const RelationProgram xy("curve_x = "+equation.x+"\ncurve_y = "+equation.y);
    auto& t=inputs["t"].value;
    const auto point=[&](double u) {
        t.data=std::lerp(a,b,u);
        const auto result=xy.evaluate(inputs,12);
        return Point{scalar(result.at("curve_x")),scalar(result.at("curve_y")),0};
    };
    static const auto inv=inverse();
    kernel::BSplineGeometry result;
    result.degree=degree;
    result.knots.assign(degree+1,0.);
    result.poles.push_back(point(0.));
    const auto append=[&](auto&& self,double left,double right,int depth)->void {
        if(depth>18||result.poles.size()+degree>max_poles)invalid();
        Span samples{},poles{};
        for(unsigned i=0;i<=degree;++i)samples[i]=point(std::lerp(left,right,node(i)));
        for(unsigned i=0;i<=degree;++i)for(unsigned j=0;j<=degree;++j) {
            const auto weight=inv[i][degree+1+j];
            poles[i].x+=weight*samples[j].x;
            poles[i].y+=weight*samples[j].y;
        }
        // Check a disjoint, nonuniform grid against the authored functions.
        // Never fit the screen polyline or silently accept exhausted subdivision.
        for(int i=0;i<23;++i) {
            const double f=(i+.3819660112501051)/23.;
            if(!(distance(point(std::lerp(left,right,f)),at(poles,f))<=tolerance*.4)) {
                const double mid=(left+right)*.5;
                self(self,left,mid,depth+1);
                self(self,mid,right,depth+1);
                return;
            }
        }
        result.poles.insert(result.poles.end(),poles.begin()+1,poles.end());
        result.knots.insert(result.knots.end(),degree,right);
    };
    append(append,0.,1.,0);
    result.knots.push_back(1.);
    // Inserting the last copy of an interior knot blends the two adjacent
    // handles. Invert that insertion where the fitted spans agree. The
    // resulting C1 knots let Thin evaluate the offset normal at each join.
    // Preserve a genuine corner or cusp instead of smoothing it away.
    const std::size_t count=(result.poles.size()-1)/degree;
    const bool closed=distance(result.poles.front(),result.poles.back())<=1.e-10;
    if(closed)result.poles.back()=result.poles.front();
    for(std::size_t n=count;n>0;--n) {
        const auto i=n*degree;
        const auto j=n==count?0:i;
        if(!j&&!closed)continue;
        const auto l=result.poles[i-1],r=result.poles[j+1],q=result.poles[j];
        const double left=result.knots[i+1]-result.knots[i-degree+1];
        const double right=result.knots[j+degree+1]-result.knots[j+1];
        const auto f=left/(left+right);
        const Point blend{std::lerp(l.x,r.x,f),std::lerp(l.y,r.y,f),0.};
        if(distance(blend,q)>tolerance*.25||distance(l,r)<=tolerance)continue;
        if(j) {
            result.poles.erase(result.poles.begin()+i);
            result.knots.erase(result.knots.begin()+i+1);
        } else {
            // Match the derivatives across the clamped seam as well.
            for(auto index:{i-1,j+1}){
                result.poles[index].x+=q.x-blend.x;
                result.poles[index].y+=q.y-blend.y;
            }
        }
    }
    result.weights.assign(result.poles.size(),1.);
    if(std::ranges::all_of(result.poles,[&](Point p){return distance(p,result.poles.front())<=tolerance;}))
        invalid();
    result.validate();
    return result;
}

// The basis and its QR factorization depend on the degree and sample grid only.
// Refitting a span needs four dot products per coordinate.
namespace {
constexpr int fit_count=14;
constexpr auto epsilon=std::numeric_limits<double>::epsilon();
Point add(Point a,Point b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Point delta(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Point scale(Point a,double k){return {a.x*k,a.y*k,a.z*k};}
Point blend(Point a,Point b,double k){return add(a,scale(delta(b,a),k));}
double norm(Point p){return std::hypot(p.x,p.y,p.z);}

struct HermiteFit {
    using Column=std::array<double,fit_count>;
    Column nodes{};
    std::array<Column,degree+1> basis{};
    std::array<Column,4> transform{};
    HermiteFit() {
        for(int i=0;i<fit_count;++i) {
            const double x=nodes[i]=.5*(1-std::cos(std::numbers::pi*(i+.5)/fit_count));
            double f=1;
            for(unsigned j=0;j<=degree;++j) {
                basis[j][i]=f*std::pow(x,j)*std::pow(1-x,degree-j);
                f*=double(degree-j)/(j+1);
            }
        }
        // Modified Gram-Schmidt with reorthogonalization, then solve R M = Q^T.
        std::array<std::array<double,4>,4> r{};
        for(int j=0;j<4;++j) {
            auto& v=transform[j];
            v=basis[j+3];
            for(int pass=0;pass<2;++pass)for(int k=0;k<j;++k) {
                const auto& q=transform[k];
                const auto factor=std::inner_product(q.begin(),q.end(),v.begin(),0.);
                r[k][j]+=factor;
                for(int i=0;i<fit_count;++i)v[i]-=factor*q[i];
            }
            r[j][j]=std::sqrt(std::inner_product(v.begin(),v.end(),v.begin(),0.));
            for(auto& x:v)x/=r[j][j];
        }
        for(int j=3;j>=0;--j)for(int i=0;i<fit_count;++i) {
            for(int k=j+1;k<4;++k)transform[j][i]-=r[j][k]*transform[k][i];
            transform[j][i]/=r[j][j];
        }
    }
};

struct Sample {
    Point p,d,dd;
    double rate;
    bool branch;
    double step;
};
struct Interval {
    double a,b;
    Sample left,right;
    Span poles{};
    int depth{};
    double width()const{return b-a;}
};

[[noreturn]] void inaccurate(){
    throw std::invalid_argument("Cannot approximate the equation to 1e-8 mm. Check the parameter range and singularities.");
}

int continuity(const Sample& l,const Sample& r) {
    // Scale round-off separately for each derivative. A stationary point can
    // be parametrically C2 even if the geometric tangent is undefined there.
    const auto same=[](Point a,Point b){
        return norm(delta(a,b))<=128*epsilon*std::max({1.,norm(a),norm(b)});
    };
    if(!same(l.d,r.d))return 0;
    return same(l.dd,r.dd)?2:1;
}

void fit_ends(Interval& s) {
    const auto end=[&](const Sample& e,int i,int dir) {
        const double h=dir*s.width();
        s.poles[i]=e.p;
        s.poles[i+dir]=add(e.p,scale(e.d,h/9));
        s.poles[i+2*dir]=add(e.p,add(scale(e.d,2*h/9),scale(e.dd,h*h/72)));
    };
    end(s.left,0,1);
    end(s.right,9,-1);
}

template<class Evaluate>
bool fit(Interval& s,Evaluate& eval) {
    static const HermiteFit matrix;
    const auto width=s.width();
    if(std::max(s.left.rate,s.right.rate)*width>8)return false;
    fit_ends(s);
    std::array<Point,4> interior{};
    for(int i=0;i<fit_count;++i) {
        const auto v=eval(std::lerp(s.a,s.b,matrix.nodes[i]),1);
        if(v.rate*width>8)return false;
        // Subtract the origin before applying the fixed linear operator.
        auto residual=delta(v.p,s.left.p);
        for(int j:{1,2,7,8,9})
            residual=delta(residual,scale(delta(s.poles[j],s.left.p),matrix.basis[j][i]));
        for(int j=0;j<4;++j)interior[j]=add(interior[j],scale(residual,matrix.transform[j][i]));
    }
    for(int j=0;j<4;++j)s.poles[j+3]=add(s.left.p,interior[j]);
    for(int i=0;i<23;++i) {
        const double f=(i+.3819660112501051)/23.;
        const auto v=eval(std::lerp(s.a,s.b,f),1);
        if(v.rate*width>8||!(norm(delta(v.p,at(s.poles,f)))<=tolerance*.4))return false;
    }
    return true;
}

// Remove at most two copies of each join. The last two Boehm insertions
// produce B=(1-f)A+fX, D=(1-f)X+fE, C=(1-f)B+fD. Recover X from
// the better-conditioned equation, then actually reinsert and check both.
kernel::BSplineGeometry assemble(const std::vector<Interval>& spans) {
    kernel::BSplineGeometry c;
    c.degree=degree;
    c.knots.assign(degree+1,0.);
    c.poles.assign(spans.front().poles.begin(),spans.front().poles.end());
    for(std::size_t i=1;i<spans.size();++i) {
        const auto& l=spans[i-1];
        const auto& r=spans[i];
        const auto level=continuity(l.right,r.left);
        if(level>0)c.poles.pop_back();
        if(level==2) {
            const auto f=l.width()/(l.width()+r.width());
            c.poles.back()=f>=.5?blend(l.poles[7],l.poles[8],1/f)
                                :blend(r.poles[2],r.poles[1],1/(1-f));
        }
        c.knots.insert(c.knots.end(),degree-level,r.a);
        c.poles.insert(c.poles.end(),r.poles.begin()+(level==2?2:1),r.poles.end());
    }
    c.knots.insert(c.knots.end(),degree+1,1.);
    c.weights.assign(c.poles.size(),1.);
    if(c.poles.size()>max_poles||
       std::ranges::all_of(c.poles,[&](Point p){return norm(delta(p,c.poles.front()))<=tolerance;}))
        inaccurate();
    c.validate();
    return c;
}

std::vector<Span> reinsert(const kernel::BSplineGeometry& c) {
    auto poles=c.poles;
    for(std::size_t j=c.knots.size()-degree-1;j>degree+1;) {
        const auto end=j;
        while(c.knots[j-1]==c.knots[end-1])--j;
        const auto copies=end-j;
        const auto i=j-1;
        const auto f=(c.knots[j]-c.knots[j-1])/(c.knots[end]-c.knots[j-1]);
        if(copies==7) {
            const auto x=poles[i-1];
            poles[i-1]=blend(poles[i-2],x,f);
            const auto right=blend(x,poles[i],f);
            poles.insert(poles.begin()+i,right);
        }
        if(copies<=8) {
            const auto center=blend(poles[i-1],poles[i],f);
            poles.insert(poles.begin()+i,center);
        }
    }
    std::vector<Span> result((poles.size()-1)/degree);
    for(std::size_t i=0;i<result.size();++i)
        std::copy_n(poles.begin()+degree*i,degree+1,result[i].begin());
    return result;
}

bool check_end(const Span& p,int i,int dir,const Sample& e,double h) {
    const auto a=delta(p[i+dir],p[i]),b=delta(p[i+2*dir],p[i+dir]);
    const double noise=epsilon*std::max({1.,norm(p[i]),norm(p[i+dir]),norm(p[i+2*dir])});
    return norm(delta(p[i],e.p))<=tolerance*.1&&
        norm(delta(scale(a,9*dir/h),e.d))<=128*noise/h+256*epsilon*norm(e.d)&&
        norm(delta(scale(delta(b,a),72/(h*h)),e.dd))<=2048*noise/(h*h)+512*epsilon*norm(e.dd);
}
}

kernel::BSplineGeometry equation_geometry(const CurveEquation& equation) {
    for(const auto* field:{&equation.x,&equation.y,&equation.start,&equation.end})
        if(field->empty()||field->size()>512||field->find_first_of("\r\n#")!=std::string::npos)invalid();
    if(equation.parameters.size()>2048)invalid();
    const RelationProgram constants(equation.parameters+"\ncurve_start = "+equation.start+
        "\ncurve_end = "+equation.end);
    const auto values=constants.evaluate({},12);
    const double a=scalar(values.at("curve_start")),b=scalar(values.at("curve_end"));
    if(a==b||!std::isfinite(b-a))invalid();
    RelationInputs inputs;
    for(const auto& [name,value]:values) {
        if(name=="t")invalid();
        scalar(value);
        inputs[name].value=value;
    }
    const RelationProgram xy("curve_x = "+equation.x+"\ncurve_y = "+equation.y);
    inputs["t"].value.data=a;
    RelationFunction function(xy,inputs,"t",{"curve_x","curve_y"});
    const double range=b-a;
    const auto evaluate=[&](double u,int side) {
        std::array<RelationJet,2> result;
        const auto info=function.evaluate(std::lerp(a,b,u),result,range<0?-side:side);
        const auto& x=result[0];
        const auto& y=result[1];
        Sample v{{x.value,y.value,0},scale({x.first,y.first,0},range),
                 scale({x.second,y.second,0},range*range),std::abs(range)*info.max_phase_rate,info.on_branch,info.branch_step/range};
        if(!std::isfinite(norm(v.d))||!std::isfinite(norm(v.dd)))inaccurate();
        return v;
    };
    auto start=evaluate(0,1),finish=evaluate(1,-1);
    if(distance(start.p,finish.p)<=1.e-10) {
        finish.p=start.p;
        const auto level=continuity(start,finish);
        if(level>=1)finish.d=start.d;
        if(level==2)finish.dd=start.dd;
    }
    std::vector<Interval> spans;
    const auto append=[&](auto&& self,Interval s,int depth)->void {
        if(depth>18||spans.size()*7+10>max_poles)inaccurate();
        // A non-dyadic corner cannot be separated by midpoint refinement
        // alone. Use a branch candidate only after confirming the actual tie.
        for(double origin:{s.a,s.b}) {
            const auto step=origin==s.a?s.left.step:s.right.step;
            const auto knot=origin+step;
            if(!(knot>s.a+epsilon&&knot<s.b-epsilon))continue;
            const auto right=evaluate(knot,1);
            if(!right.branch)continue;
            const auto left=evaluate(knot,-1);
            if(continuity(left,right)==2)continue;
            self(self,{s.a,knot,s.left,left},depth+1);
            self(self,{knot,s.b,right,s.right},depth+1);
            return;
        }
        if(fit(s,evaluate)) {
            s.depth=depth;
            spans.push_back(s);
            return;
        }
        const auto mid=std::midpoint(s.a,s.b);
        const auto r=evaluate(mid,1),l=r.branch?evaluate(mid,-1):r;
        self(self,{s.a,mid,s.left,l},depth+1);
        self(self,{mid,s.b,r,s.right},depth+1);
    };
    append(append,{0,1,start,finish},0);
    const auto verified=[&](const auto& c,const Interval& s,const Span& p) {
        for(unsigned j=0;j<=degree;++j)
            if(!(norm(delta(s.poles[j],p[j]))<=tolerance*.1))inaccurate();
        if(!check_end(p,0,1,s.left,s.width())||!check_end(p,9,-1,s.right,s.width()))inaccurate();
        // Nonuniform extra grid, evaluated on the assembled spline itself.
        for(int j=1;j<=27;++j) {
            const auto u=std::lerp(s.a,s.b,.5*(1-std::cos(std::numbers::pi*j/28)));
            const auto v=evaluate(u,1);
            if(!(norm(delta(v.p,kernel::bspline_value(c,u)))<=tolerance)||v.rate*s.width()>8)return false;
        }
        return true;
    };
    for(;;) {
        auto c=assemble(spans);
        const auto check=reinsert(c);
        if(check.size()!=spans.size())inaccurate();
        bool refined=false;
        for(std::size_t i=spans.size();i-->0;) {
            const auto s=spans[i];
            if(verified(c,s,check[i]))continue;
            // A late validation miss still refines only the offending span.
            const auto mid=std::midpoint(s.a,s.b);
            const auto r=evaluate(mid,1),l=r.branch?evaluate(mid,-1):r;
            spans.erase(spans.begin()+i);
            const auto end=spans.size();
            append(append,{s.a,mid,s.left,l},s.depth+1);
            append(append,{mid,s.b,r,s.right},s.depth+1);
            std::rotate(spans.begin()+i,spans.begin()+end,spans.end());
            refined=true;
        }
        if(!refined)return c;
    }
}
// Version 37 stores the fitted poles as well as the editable expression.
// Existing interpolation records keep their exact points, knots and identities.
// Only an equation edit opts an old record into the Hermite fit.
bool matches_equation(const Sketch& sketch,const SketchBSpline& curve) {
    const auto matches=[&](auto generate,double limit) {
        try {
            const auto exact=generate(*curve.equation);
            if(exact.degree!=curve.degree||exact.knots!=curve.knots||exact.weights!=curve.weights||
               exact.poles.size()!=curve.control_point_ids.size()||
               (exact.poles.front()==exact.poles.back())!=curve.closed)return false;
            for(std::size_t j=0;j<exact.poles.size();++j) {
                const auto* p=sketch.find_point(curve.control_point_ids[j]);
                if(!p||!(std::hypot(p->x-exact.poles[j].x,p->y-exact.poles[j].y)<=limit))return false;
            }
            return true;
        } catch(const std::invalid_argument&) {return false;}
    };
    if(matches(equation_geometry,1.e-9))return true;
    for(std::size_t i=degree+1;i+degree+1<curve.knots.size();) {
        auto j=i+1;
        while(j<curve.knots.size()&&curve.knots[j]==curve.knots[i])++j;
        if(j-i<8)return false;
        i=j;
    }
    return matches(legacy_equation_geometry,1.e-7);
}


std::string set_equation(Sketch& target,const std::string& id,const CurveEquation& equation) {
    auto next=target;
    auto& curves=next.bsplines;
    if(id.empty()) {
        auto& curve=curves.emplace_back();
        curve.id=Sketch::create_point(0.,0.).id;
    }
    auto it=id.empty()?curves.end()-1:std::ranges::find(curves,id,&SketchBSpline::id);
    if(it==curves.end()||(!id.empty()&&!it->equation))invalid();
    if(it->equation==equation)return id;
    const auto c=equation_geometry(equation);
    const bool closed=c.poles.front()==c.poles.back();
    const auto old=it->control_point_ids;
    if(!old.empty()&&it->closed!=closed) {
        // Splitting or merging existing shared endpoints would change incidence.
        throw std::invalid_argument("The equation must preserve the open or closed contour.");
    }
    it->degree=c.degree;
    it->closed=closed;
    it->knots=c.knots;
    it->weights=c.weights;
    it->equation=equation;
    it->control_point_ids.clear();
    std::set<std::string> unused(old.begin(),old.end());
    for(std::size_t i=0;i<c.poles.size();++i) {
        const auto p=c.poles[i];
        const bool last=i+1==c.poles.size();
        if(last&&closed) {
            it->control_point_ids.push_back(it->control_point_ids.front());
            continue;
        }
        if(!old.empty()&&(last||i+1<old.size())) {
            const auto& key=last?old.back():old[i];
            auto* stored=next.find_point(key);
            if(!stored)invalid();
            stored->x=p.x;stored->y=p.y;
            unused.erase(key);
            it->control_point_ids.push_back(key);
        } else {
            auto created=Sketch::create_point(p.x,p.y);
            it->control_point_ids.push_back(created.id);
            next.points.push_back(std::move(created));
        }
    }
    std::erase_if(next.points,[&](const auto& p){return unused.contains(p.id);});
    const auto result=it->id;
    next.validate();
    if(!next.constraints.empty()||!next.dimensions.empty()) {
        const auto solved=next.solve();
        if(solved.status==SolveStatus::Invalid||solved.status==SolveStatus::Conflicting)invalid();
    } else if(std::ranges::any_of(next.offsets,[&](const auto& offset){return offset.source_id==result;})) {
        // solve() normally refreshes the installed offset poles. An
        // unconstrained equation can have dependents without a solver pass.
        next.refresh_curve_dependencies();
        next.validate();
    }
    target=std::move(next);
    return result;
}

void set_spline_handle(Sketch& target,const std::string& id,const std::string& point,
        const std::optional<std::array<double,2>>& handle) {
    auto next=target;
    auto it=std::ranges::find(next.bsplines,id,&SketchBSpline::id);
    if(it==next.bsplines.end()||!it->interpolating||next.bspline_properties_read_only(id)||
       std::ranges::find(it->control_point_ids,point)==it->control_point_ids.end())
        throw std::invalid_argument("Sketch B-spline control points are invalid");
    if(has_circular_spline_tangent(next,id,point))
        throw std::invalid_argument("Spline properties conflict with the Sketch constraints.");
    if(handle)it->handles[point]=*handle;
    else it->handles.erase(point);
    next.validate();
    const auto solved=next.solve();
    if(solved.status==SolveStatus::Invalid||solved.status==SolveStatus::Conflicting)
        throw std::invalid_argument("Spline properties conflict with the Sketch constraints.");
    target=std::move(next);
}
}
