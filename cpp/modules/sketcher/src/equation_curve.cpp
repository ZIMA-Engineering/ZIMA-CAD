#include <zima/sketcher/equation_curve.hpp>
#include <zima/document/relation_program.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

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
