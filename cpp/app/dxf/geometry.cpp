#include "drawing.hpp"
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/kernel/rational_bezier_spans.hpp>
#include <type_traits>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/sketcher/sketch.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>
#include <QLineF>

namespace zima::app::dxf {
namespace {
constexpr double rad=std::numbers::pi/180.,eps=1.e-8;
QPointF normal(QPointF p){return {-p.y(),p.x()};}
double cross(QPointF a,QPointF b){return QPointF::dotProduct(normal(a),b);}
QPointF polar(double r,double a){return {r*std::cos(a*rad),r*std::sin(a*rad)};}
double angle(QPointF p){return std::atan2(p.y(),p.x())/rad;}
double positive(double a){a=std::fmod(a,360.);return a<0?a+360.:a;}
kernel::BSplineGeometry spline(const Shape& s){
    kernel::BSplineGeometry c;c.degree=s.degree;
    for(auto p:s.points)c.poles.push_back({p.x(),p.y(),0});
    c.weights.assign(s.weights.begin(),s.weights.end());
    if(c.weights.empty())c.weights.assign(c.poles.size(),1.);
    c.knots.assign(s.knots.begin(),s.knots.end());
    if(c.knots.empty()){
        const int n=int(s.points.size())-s.degree;
        for(int i=-s.degree;i<=int(s.points.size());++i)c.knots.push_back(std::clamp(i,0,n)/double(n));
    }
    c.validate();return c;
}
QPointF value(const kernel::BSplineGeometry& c,double t){
    const auto p=kernel::bspline_value(c,t);return {p.x,p.y};
}
}
double length(QPointF p){return std::hypot(p.x(),p.y());}
QColor ink(int i,bool dark,int rgb){
    if(rgb>=0)return QColor::fromRgb(rgb);
    static const char* colors[]={"#808080","#ef4242","#ffdc31","#29da57","#03cce8","#477bff","#ed4de8","#ffffff","#888888","#bbbbbb"};
    if(i==7||i==256)return dark?QColor("#f1f5fb"):QColor("#202730");
    if(i>=0&&i<10)return QColor(colors[i]);
    if(i>=10&&i<250)return QColor::fromHsv((i/10-1)*15,i%2?128:255,255-(i%10/2)*49);
    return QColor::fromHsv(0,0,std::clamp(50+40*(i-250),0,255));
}
QTransform reflected(QPointF a,QPointF b){
    const auto u=(b-a)/length(b-a);
    const double x=2*u.x()*u.x()-1,y=2*u.x()*u.y();
    return {x,y,y,-x,a.x()*(1-x)-a.y()*y,a.y()*(1+x)-a.x()*y};
}
std::optional<Shape> through(QPointF a,QPointF b,QPointF c){
    const auto u=b-a,v=c-a;
    const auto det=2*cross(u,v);
    if(std::abs(det)<1.e-12*std::max(1.,length(u)*length(v)))return {};
    const auto center=a+(normal(u)*QPointF::dotProduct(v,v)-normal(v)*QPointF::dotProduct(u,u))/det;
    Shape s{Kind::Arc,{center}};
    s.radius=length(a-center);s.start=angle((det>0?a:c)-center);
    s.span=positive(angle((det>0?c:a)-center)-s.start);
    if(!(s.span>1e-10&&s.radius>eps&&std::isfinite(s.radius)))return {};
    return s;
}
std::optional<Shape> ellipseFromAxes(QPointF center,QPointF major,QPointF minor,
        std::optional<QPointF> start,std::optional<QPointF> end,bool clockwise){
    auto axis=major-center;
    if(length(axis)<eps)return {};
    const auto perpendicular=normal(axis)/length(axis);
    const auto signedMinor=QPointF::dotProduct(minor-center,perpendicular);
    double b=std::abs(signedMinor);
    if(b<eps)return {};
    if(b>length(axis)){
        b=length(axis);
        axis=perpendicular*signedMinor;
    }
    Shape s{Kind::Ellipse,{center,center+axis}};
    s.radius=b;s.span=360.;
    if(!start&&!end)return s;
    if(!start||!end||length(*start-center)<eps||length(*end-center)<eps)return {};
    const auto param=[&](QPointF p){
        const auto r=p-center;
        return positive(std::atan2(cross(axis,r)/b,QPointF::dotProduct(axis,r)/length(axis))/rad);
    };
    s.start=param(clockwise?*end:*start);
    s.span=positive(param(clockwise?*start:*end)-s.start);
    if(!(s.span>1.e-10&&s.span<360.-1.e-10))return {};
    return s;
}
std::optional<Shape> centeredArc(QPointF center,QPointF start,QPointF end,bool clockwise){
    const auto a=start-center,b=end-center;
    if(length(a)<eps||length(b)<eps)return {};
    Shape s{Kind::Arc,{center}};
    s.radius=length(a);
    s.start=positive(angle(clockwise?b:a));
    s.span=positive(angle(clockwise?a:b)-s.start);
    if(!(s.span>1.e-10&&360.-s.span>1.e-10&&std::isfinite(s.radius)))return {};
    return s;
}
std::optional<double> tangentBulge(const Shape& chain,QPointF end){
    if(chain.points.size()<2)return {};
    const auto i=chain.points.size()-2;
    const auto chord=chain.points.last()-chain.points[i],next=end-chain.points.last();
    if(length(chord)<eps||length(next)<eps)return {};
    // The incoming chord bisects the start and end tangents. DXF stores
    // tan(signed sweep / 4), including clockwise and major arcs.
    const auto tangent=polar(1.,angle(chord)+2*std::atan(chain.bulges.value(i))/rad);
    const auto halfSweep=std::atan2(cross(tangent,next),QPointF::dotProduct(tangent,next));
    const auto b=std::tan(halfSweep*.5);
    if(!std::isfinite(b)||std::abs(std::sin(halfSweep))<1.e-10||std::abs(b)<1.e-12)return {};
    const auto mid=(chain.points.last()+end)*.5-normal(next)*(.5*b);
    if(!through(chain.points.last(),mid,end))return {};
    return b;
}
QPointF Shape::at(double t) const {
    if(kind==Kind::Ellipse){
        const auto u=points[1]-points[0];
        const auto a=(start+t*span)*rad;
        return points[0]+u*std::cos(a)+normal(u)*(radius*std::sin(a)/length(u));
    }
    if(kind==Kind::Circle||kind==Kind::Arc)return points[0]+polar(radius,start+t*(kind==Kind::Arc?span:360));
    if(kind==Kind::Spline)return value(spline(*this),t);
    if(points.size()==1)return points[0];
    return points[0]*(1-t)+points[1]*t;
}
static QPointF dimensionBaseline(QPointF dir){
    return (std::abs(dir.x())<=1.e-12 ? dir.y()<0 : dir.x()<0) ? -dir : dir;
}
static QPointF labelPoint(const Shape& s,QPointF center,QPointF dir,bool basic){
    return center+dir*s.textShift+normal(dimensionBaseline(dir))*s.style.text*s.style.scale*(basic?1.15:.85);
}
bool Shape::interpolate(const QList<QPointF>& fit){
    if(fit.size()<2)return false;
    sketcher::Sketch source;
    auto& curve=source.bsplines.emplace_back();
    curve.id="DXF";curve.interpolating=true;
    for(int i=0;i<fit.size();++i){
        if(i&&length(fit[i]-fit[i-1])<eps)return false;
        const auto key=std::to_string(i);
        source.points.push_back({key,fit[i].x(),fit[i].y()});
        curve.control_point_ids.push_back(key);
    }
    const auto result=sketcher::sketch_curve_geometry(source,curve.id);
    kind=Kind::Spline;degree=int(result.degree);weights.clear();fitPoints=fit;
    points.clear();points.reserve(qsizetype(result.poles.size()));
    for(auto p:result.poles)points.append(QPointF(p.x,p.y));
    knots=QList<double>(result.knots.begin(),result.knots.end());
    return true;
}
QList<QPointF> Shape::grips() const {
    if(kind==Kind::Ellipse){
        const auto u=points[1]-points[0];
        QList<QPointF> handles{points[0],points[1],points[0]+normal(u)*(radius/length(u))};
        if(span<360.)handles<<at(0)<<at(1);
        return handles;
    }
    if(kind==Kind::Circle)return {points[0],at(0),at(.25),at(.5),at(.75)};
    if(kind==Kind::Arc)return {points[0],at(0),at(1),at(.5)};
    if(points.size()==1)return points;
    if(kind==Kind::Dimension){
        const auto [a,b]=dimensionLine(*this);
        if(dimensionKind==DimKind::Angular){
            const auto o=points[3];
            return {o,o+polar(length(a-o),angle(a-o)+dimensionValue(*this)*.5)};
        }
        const auto mid=(a+b)*.5;
        const auto dir=(b-a)/std::max(eps,length(b-a));
        if(dimensionKind!=DimKind::Linear){
            QList<QPointF> handles{mid,labelPoint(*this,mid,dir,kernel::dimension_is_basic(style.label())),b};
            if(dimensionKind==DimKind::Diameter)handles<<a;
            return handles;
        }
        return {at(.5),points[0],points[1],mid,a,b,labelPoint(*this,mid,dir,kernel::dimension_is_basic(style.label()))};
    }
    QPointF center=at(.5);
    if(kind==Kind::Polyline){
        center={};for(const auto p:points)center+=p;
        center/=points.size();
    }
    auto result=fitPoints.isEmpty()?points:fitPoints;
    if(!fitPoints.isEmpty())center=at(.5/(fitPoints.size()-1));
    result.prepend(center);return result;
}
Shape Shape::moved(const QTransform& map) const {
    Shape s=*this;
    for(auto& p:s.points)p=map.map(p);
    for(auto& p:s.fitPoints)p=map.map(p);
    const bool mirror=map.determinant()<0;
    const double factor=std::sqrt(std::abs(map.determinant()));
    if(kind==Kind::Hatch&&hatch){
        auto data=std::make_shared<HatchData>();
        for(const auto& boundary:hatch->loops)data->loops.append(boundary.moved(map));
        s.hatch=data;s.radius*=factor;
        s.start=angle(map.map(points[0]+polar(1,start))-s.points[0]);
    }
    if(kind==Kind::Ellipse){
        s.radius*=factor;
        if(mirror)s.start=positive(-start-span);
    }
    if(kind==Kind::Circle||kind==Kind::Arc){
        s.radius*=factor;
        if(kind==Kind::Arc)s.start=angle(map.map(at(mirror?1:0))-s.points[0]);
    }
    if(kind==Kind::Text||kind==Kind::Block){
        s.radius*=factor;
        s.start=angle(map.map(points[0]+polar(1,start))-s.points[0]);
        if(kind==Kind::Block)s.span*=mirror?-factor:factor;
    }
    if(kind==Kind::Dimension){
        s.textShift*=factor;
        if(mirror&&dimensionKind==DimKind::Angular){
            std::swap(s.points[0],s.points[1]);
            s.arrowFlips=((arrowFlips&1)<<1)|((arrowFlips&2)>>1);
        }
    }
    if(kind==Kind::Dimension&&dimensionAngle){
        const auto v=polar(1,*dimensionAngle);
        s.dimensionAngle=angle({map.m11()*v.x()+map.m21()*v.y(),map.m12()*v.x()+map.m22()*v.y()});
    }
    if(mirror)for(auto& b:s.bulges)b=-b;
    return s;
}
std::optional<Shape> Shape::stretch(int i,QPointF p) const {
    if(!i){auto delta=p-grips()[0];return moved(QTransform::fromTranslate(delta.x(),delta.y()));}
    Shape s=*this;
    if(kind==Kind::Ellipse){
        const auto g=grips();
        if(i==1){
            if(length(p-g[0])<radius)return {};
            s.points[1]=p;
        }else if(i==2){
            const auto v=g[1]-g[0];
            s.radius=std::abs(cross(v,p-g[0]))/length(v);
            if(s.radius<eps||s.radius>length(v))return {};
        }else if((i==3||i==4)&&span<360.){
            const auto changed=ellipseFromAxes(g[0],g[1],g[2],i==3?p:g[3],i==4?p:g[4]);
            if(!changed)return {};
            s.start=changed->start;s.span=changed->span;
        }else return {};
        return s;
    }
    if(!fitPoints.isEmpty()){
        auto fit=fitPoints;
        if(i<1||i>fit.size())return {};
        fit[i-1]=p;if(!s.interpolate(fit))return {};
    }else if(kind==Kind::Dimension){
        const bool diameter=dimensionKind==DimKind::Diameter;
        if((diameter||dimensionKind==DimKind::Radius)&&(i==2||(diameter&&i==3))){
            const auto o=diameter?(points[0]+points[1])*.5:points[0];
            const auto v=i==3?o-p:p-o;
            const auto r=length(points[1]-o),n=length(v);
            if(n<eps||r<eps)return {};
            const auto tip=o+v*(r/n);
            if(length(tip-points[1])<eps)return *this;
            s.points[1]=tip;
            if(diameter)s.points[0]=2*o-tip;
            return s;
        }
        if(dimensionKind!=DimKind::Linear){
            if(i!=1)return {};
            if(dimensionKind==DimKind::Angular){
                const auto o=points[3];
                if(length(p-o)<eps)return {};
                s.points[2]=o+polar(length(p-o),angle(grips()[1]-o));
            }else{
                const auto u=points[1]-points[0];
                s.textShift=QPointF::dotProduct(p-at(.5),u/length(u));
            }
            return s;
        }
        if(i<1||i>6)return {};
        if(i<=2)s.points[i-1]=p;
        const auto [a,b]=dimensionLine(s);
        if(length(b-a)<eps)return {};
        const auto dir=(b-a)/length(b-a);
        if(i==6)s.textShift=QPointF::dotProduct(p-(a+b)*.5,dir);
        else if(i>=3)s.points[2]+=normal(dir)*QPointF::dotProduct(p-a,normal(dir));
    }else if(kind==Kind::Circle){s.radius=length(p-points[0]);if(s.radius<eps)return {};}
    else if(kind==Kind::Arc){
        auto arc=through(i==1?p:at(0),i==3?p:at(.5),i==2?p:at(1));
        if(!arc)return {};
        s.points=arc->points;s.radius=arc->radius;s.start=arc->start;s.span=arc->span;
    }else{
        s.points[i-1]=p;
        for(int j=1;j<s.points.size();++j)if(length(s.points[j]-s.points[j-1])<eps)return {};
    }
    return s;
}
QList<Shape> primitives(const Shape& s){
    if(s.kind!=Kind::Polyline)return {s};
    QList<Shape> out;
    for(int i=0;i<s.points.size()-!s.closed;++i){
        auto a=s.points[i],b=s.points[(i+1)%s.points.size()];
        double bulge=s.bulges.value(i);
        if(length(a-b)<eps)continue;
        Shape part{Kind::Line,{a,b}};
        if(std::abs(bulge)>1.e-12){
            const auto arc=through(a,(a+b)*.5-normal(b-a)*(.5*bulge),b);
            if(arc)part=*arc;
        }
        part.layer=s.layer;part.color=s.color;part.rgb=s.rgb;out.append(part);
    }
    return out;
}
bool canOffset(const Shape& s){
    if(s.kind==Kind::Circle||s.kind==Kind::Arc||s.kind==Kind::Line)return true;
    return s.kind==Kind::Polyline&&s.points.size()>=(s.closed?3:2)&&
        std::all_of(s.bulges.cbegin(),s.bulges.cend(),[](double b){return b==0.;});
}

int offsetSide(const Shape& s,QPointF cursor){
    const auto sign=[](double d){return d>eps?1:d<-eps?-1:0;};
    if(!canOffset(s))return 0;
    if(s.kind==Kind::Circle||s.kind==Kind::Arc)
        return sign(length(cursor-s.points[0])-s.radius);
    const auto& pts=s.points;
    const int count=int(pts.size());
    const bool closed=s.kind==Kind::Polyline&&s.closed;
    double best=std::numeric_limits<double>::infinity(),side=0.,area=0.;
    bool inside=false;
    for(int i=0;i<count-!closed;++i){
        const auto a=pts[i],b=pts[(i+1)%count],edge=b-a;
        const double len=length(edge);
        if(len<=eps)return 0;
        const auto unit=edge/len;
        const auto delta=cursor-a;
        const double distance=length(delta-unit*std::clamp(QPointF::dotProduct(delta,unit),0.,len));
        if(distance<best){best=distance;side=cross(unit,delta);}
        if(closed){
            area+=cross(a-pts.front(),b-pts.front());
            if((a.y()>cursor.y())!=(b.y()>cursor.y())&&
               delta.x()<edge.x()*(delta.y()/edge.y()))inside=!inside;
        }
    }
    if(best<=eps)return 0;
    if(!closed)return sign(side);
    return (inside?1:-1)*((area>0)-(area<0));
}

namespace {
// Reject a self-crossing or pinched chain instead of emitting a cutting
// contour with overlapping segments. Cull disjoint bounds before testing.
bool simpleChain(const QList<QPointF>& points,bool closed){
    struct Edge { int index; QPointF a,b; QRectF box; };
    const int count=int(points.size()),n=count-!closed;
    QList<Edge> edges;
    edges.reserve(n);
    for(int i=0;i<n;++i){
        const auto a=points[i],b=points[(i+1)%count];
        edges.append(Edge{i,a,b,QRectF(a,b).normalized().adjusted(-eps,-eps,eps,eps)});
    }
    std::sort(edges.begin(),edges.end(),[](const Edge& a,const Edge& b){return a.box.left()<b.box.left();});
    const auto separates=[](const Edge& e,const Edge& other){
        const auto u=(e.b-e.a)/length(e.b-e.a);
        const double a=cross(u,other.a-e.a),b=cross(u,other.b-e.a);
        return (a>eps&&b>eps)||(a<-eps&&b<-eps);
    };
    for(int i=0;i<n;++i){
        const auto& a=edges[i];
        for(int j=i+1;j<n&&edges[j].box.left()<=a.box.right();++j){
            const auto& b=edges[j];
            const int gap=std::abs(a.index-b.index);
            if(gap==1||(closed&&gap==n-1)||!a.box.intersects(b.box))continue;
            if(!separates(a,b)&&!separates(b,a))return false;
        }
    }
    return true;
}
}

std::optional<Shape> offsetShape(const Shape& s,double distance){
    if(!canOffset(s)||!std::isfinite(distance)||std::abs(distance)<=eps)return {};
    Shape result=s;
    if(s.kind==Kind::Circle||s.kind==Kind::Arc){
        result.radius+=distance;
        if(!std::isfinite(result.radius)||result.radius<=eps)return {};
        return result;
    }
    const auto& pts=s.points;
    const int count=int(pts.size());
    const bool closed=s.kind==Kind::Polyline&&s.closed;
    const int edges=count-!closed;
    QList<QPointF> normals;
    normals.reserve(edges);
    for(int i=0;i<edges;++i){
        const auto edge=pts[(i+1)%count]-pts[i];
        const double len=length(edge);
        if(len<=eps)return {};
        normals.append(normal(edge/len));
    }
    for(int i=0;i<count;++i){
        // Intersection of the two translated supporting lines. At an open
        // endpoint both normals refer to the same segment.
        const auto a=normals[i?i-1:closed?edges-1:0];
        const auto b=normals[i<edges?i:edges-1];
        const double divisor=1.+QPointF::dotProduct(a,b);
        if(divisor<1.e-12)return {};
        auto p=pts[i]+(a+b)*(distance/divisor);
        if(!std::isfinite(p.x())||!std::isfinite(p.y()))return {};
        result.points[i]=p;
    }
    for(int i=0;i<edges;++i){
        const auto segment=result.points[(i+1)%count]-result.points[i];
        if(cross(segment,normals[i])<=eps)return {};
    }
    if(edges>2&&(!simpleChain(pts,closed)||!simpleChain(result.points,closed)))return {};
    return result;
}

namespace {
struct Junction { QPointF origin,u,v; };
std::optional<Junction> junction(const Shape& a,const Shape& b){
    if(a.kind!=Kind::Line||b.kind!=Kind::Line)return {};
    auto u=a.points[1]-a.points[0],v=b.points[1]-b.points[0];
    if(length(u)<eps||length(v)<eps)return {};
    u/=length(u);v/=length(v);
    const auto det=cross(u,v);
    if(std::abs(det)<1.e-10)return {};
    return Junction{a.points[0]+u*(cross(b.points[0]-a.points[0],v)/det),u,v};
}
}
std::optional<Corner> makeCorner(Shape a,QPointF pickA,Shape b,QPointF pickB,double size,bool round){
    const auto intersection=junction(a,b);
    if(!intersection||!(size>eps&&std::isfinite(size)))return {};
    auto [o,u,v]=*intersection;
    // Keep the side of each supporting line indicated by its own pick.
    const auto orient=[&](QPointF& dir,QPointF p){
        const double t=QPointF::dotProduct(p-o,dir);
        if(t<0)dir=-dir;
        return std::abs(t)>eps;
    };
    if(!orient(u,pickA)||!orient(v,pickB))return {};
    const double theta=std::atan2(std::abs(cross(u,v)),QPointF::dotProduct(u,v));
    const double setback=round?size/std::tan(theta*.5):size;
    const auto trim=[&](Shape& line,QPointF dir){
        const int keep=QPointF::dotProduct(line.points[1]-line.points[0],dir)>0?1:0;
        if(QPointF::dotProduct(line.points[keep]-o,dir)<=setback+eps)return false;
        line.points[1-keep]=o+dir*setback;
        return true;
    };
    if(!trim(a,u)||!trim(b,v))return {};
    const auto x=o+u*setback,y=o+v*setback;
    if(length(y-x)<eps)return {};
    Shape join{Kind::Line,{x,y}};
    if(round){
        const auto center=x+normal(u)*(cross(u,v)>0?size:-size);
        join.kind=Kind::Arc;join.points={center};join.radius=size;
        join.start=angle((cross(u,v)>0?y:x)-center);
        join.span=180.-theta/rad;
        if(std::abs(length(y-center)-size)>eps*std::max(1.,size))return {};
    }
    join.layer=a.layer;join.color=a.color;join.rgb=a.rgb;
    return Corner{a,b,join};
}

std::optional<Shape> angularDimension(const Shape& a,const Shape& b,QPointF place){
    const auto intersection=junction(a,b);
    if(!intersection)return {};
    auto [o,u,v]=*intersection;
    const auto r=place-o;
    if(length(r)<eps)return {};
    // Express the placement vector in the two-line basis to select its sector.
    const double det=cross(u,v);
    if(cross(r,v)/det<0)u=-u;
    if(cross(u,r)/cross(u,v)<0)v=-v;
    const auto witness=[&](const Shape& s,QPointF dir){
        const double p=QPointF::dotProduct(s.points[0]-o,dir),q=QPointF::dotProduct(s.points[1]-o,dir);
        return o+dir*(std::max(p,q)>eps?std::max(p,q):length(r));
    };
    auto x=witness(a,u),y=witness(b,v);
    if(cross(u,v)<0)std::swap(x,y);
    Shape s{Kind::Dimension,{x,y,place,o}};s.dimensionKind=DimKind::Angular;
    return s;
}

std::optional<Shape> radialDimension(const Shape& curve,QPointF place){
    if(curve.kind!=Kind::Arc&&curve.kind!=Kind::Circle)return {};
    const auto o=curve.points[0],v=place-o;
    if(length(v)<eps)return {};
    auto tip=o+v*(curve.radius/length(v));
    if(curve.kind==Kind::Arc&&positive(angle(v)-curve.start)>curve.span)
        tip=length(place-curve.at(0))<length(place-curve.at(1))?curve.at(0):curve.at(1);
    const auto start=curve.kind==Kind::Circle?2*o-tip:o;
    Shape s{Kind::Dimension,{start,tip}};
    s.dimensionKind=curve.kind==Kind::Circle?DimKind::Diameter:DimKind::Radius;
    s.textShift=QPointF::dotProduct(place-(start+tip)*.5,(tip-o)/curve.radius);
    return s;
}

double dimensionValue(const Shape& s){
    const auto [a,b]=dimensionLine(s);
    if(s.dimensionKind!=DimKind::Angular)return length(b-a);
    const auto u=a-s.points[3],v=b-s.points[3];
    return std::atan2(std::abs(cross(u,v)),QPointF::dotProduct(u,v))/rad;
}
std::pair<QPointF,QPointF> dimensionLine(const Shape& s){
    const auto a=s.points[0],b=s.points[1];
    if(s.dimensionKind==DimKind::Radius||s.dimensionKind==DimKind::Diameter)return {a,b};
    const auto place=s.points[2];
    if(s.dimensionKind==DimKind::Angular){
        const auto o=s.points[3];
        const double radius=length(place-o);
        if(length(a-o)<eps||length(b-o)<eps)return {o,o};
        return {o+(a-o)*(radius/length(a-o)),o+(b-o)*(radius/length(b-o))};
    }
    if(!s.dimensionAngle&&length(b-a)<eps)return {a,a};
    const auto axis=s.dimensionAngle?polar(1,*s.dimensionAngle):(b-a)/length(b-a);
    const auto n=normal(axis);
    return {a+n*QPointF::dotProduct(place-a,n),b+n*QPointF::dotProduct(place-b,n)};
}
QList<Shape> arrowHead(const Style& style,QPointF tip,QPointF direction){
    const auto size=style.arrow*style.scale;
    const auto n=normal(direction);
    if(style.end==2){
        const auto half=(direction+n)*size*.5;
        return {Shape{Kind::Line,{tip-half,tip+half}}};
    }
    const auto left=tip+direction*size+n*size*.22,right=tip+direction*size-n*size*.22;
    if(style.end==0)return {Shape{Kind::Triangle,{tip,left,right}}};
    return {Shape{Kind::Line,{tip,left}},Shape{Kind::Line,{tip,right}}};
}
QList<Shape> dimensionParts(const Shape& s){
    QList<Shape> parts;
    const auto [x,y]=dimensionLine(s);
    const auto len=length(y-x);if(len<eps)return {};
    const auto dir=(y-x)/len;
    auto line=[&](QPointF p,QPointF q){if(length(p-q)>eps)parts.append(Shape{Kind::Line,{p,q}});};
    const auto witness=[&](QPointF p,QPointF end){
        const auto v=end-p;
        if(length(v)>eps)line(p,end+v*(.6*s.style.text*s.style.scale/length(v)));
    };
    witness(s.points[0],x);witness(s.points[1],y);
    const double size=s.style.arrow*s.style.scale;
    const bool outside=s.style.end!=2&&len<3.*size;
    const auto flipped=[&](bool first){return outside!=bool(s.arrowFlips&(first?1u:2u));};
    const bool angular=s.dimensionKind==DimKind::Angular;
    Shape arc;
    auto middle=(x+y)*.5;
    if(angular){
        const auto o=s.points[3];
        arc.kind=Kind::Arc;arc.points={o};arc.start=angle(x-o);
        arc.radius=length(x-o);arc.span=dimensionValue(s);
        if(arc.span<1.e-9||arc.span>=180.)return {};
        middle=arc.at(.5);
    }
    const auto baseline=dimensionBaseline(dir);
    const auto up=normal(baseline);
    auto label=s.style.label();
    const double height=s.style.text*s.style.scale;
    const bool basic=kernel::dimension_is_basic(label);
    Shape text{Kind::Text,{labelPoint(s,middle,dir,basic)}};
    kernel::ViewerDimension value;
    value.kind=s.dimensionKind;
    value.value=angular?arc.span:len*s.style.valueScale;
    if(angular&&!label.suffix.starts_with("°"))label.suffix="°"+label.suffix;
    // DXF coordinates are already in drawing units.
    label.value_unit.clear();
    text.name=QString::fromStdString(kernel::dimension_text(value,label));
    text.radius=height;text.start=angle(baseline);
    const auto tail=[&](bool first){
        const double extension=(first?-s.textShift:s.textShift)-len*.5;
        const auto textTail=extension>0?extension+height*(.5+.46*text.name.size()):0.;
        return std::max(s.style.end!=2&&flipped(first)?1.5*size:0.,textTail);
    };
    if(angular)parts.append(arc);
    else line(s.dimensionKind==DimKind::Radius?x:x-dir*tail(true),y+dir*tail(false));
    if(basic){
        const auto half=baseline*(height*(.5+.46*text.name.size())),v=up*(.8*height);
        const auto c=text.points[0];
        line(c-half-v,c+half-v);line(c+half-v,c+half+v);
        line(c+half+v,c-half+v);line(c-half+v,c-half-v);
    }
    for(auto p:{x,y}){
        if(p==x&&s.dimensionKind==DimKind::Radius)continue;
        const auto tangent=angular?normal((p-s.points[3])/arc.radius):dir;
        parts.append(arrowHead(s.style,p,(p==x)!=flipped(p==x)?tangent:-tangent));
    }
    parts.append(text);
    for(auto& p:parts){p.layer=s.layer;p.color=s.color;p.rgb=s.rgb;}
    return parts;
}
#include "hatch_region.inc"
QPainterPath Shape::outline(double scale) const {
    QPainterPath path;
    if(kind==Kind::Hatch)return hatchStrokes(*this);
    if(kind==Kind::Line){path.moveTo(points[0]);path.lineTo(points[1]);}
    if(kind==Kind::Triangle){path.addPolygon(QPolygonF(points));path.closeSubpath();}
    if(kind==Kind::Point){const auto r=2/scale;path.addEllipse(points[0],r,r);}
    if(kind==Kind::Circle)path.addEllipse(points[0],radius,radius);
    if(kind==Kind::Ellipse){
        const auto u=points[1]-points[0];
        const QRectF box(-length(u),-radius,2*length(u),2*radius);
        if(span>=360.)path.addEllipse(box);
        else{path.arcMoveTo(box,-start);path.arcTo(box,-start,-span);}
        QTransform placement;placement.translate(points[0].x(),points[0].y());placement.rotate(angle(u));
        path=placement.map(path);
    }
    if(kind==Kind::Arc){
        QRectF box(points[0]-QPointF(radius,radius),QSizeF(2*radius,2*radius));
        path.arcMoveTo(box,-start);path.arcTo(box,-start,-span);
    }
    if(kind==Kind::Polyline)for(const auto& part:primitives(*this))path.addPath(part.outline(scale));
    if(kind==Kind::Spline){
        // A clamped chain of non-rational cubic Bezier spans maps directly
        // to the painter. Keep the original DXF poles and knots for editing.
        if(degree==3&&weights.empty()&&points.size()>=4&&(points.size()-1)%3==0&&knots.size()==points.size()+4){
            bool bezier=true;
            for(int i=1;i<knots.size();++i){
                const bool next=i>=4&&i<knots.size()-3&&(i-1)%3==0;
                if(next?knots[i]<=knots[i-1]:knots[i]!=knots[i-1]){bezier=false;break;}
            }
            if(bezier){
                path.moveTo(points.first());
                for(int i=1;i+2<points.size();i+=3)path.cubicTo(points[i],points[i+1],points[i+2]);
                return path;
            }
        }
        const auto c=spline(*this);
        path.moveTo(value(c,0));
        // Adaptive display only. File output always uses the native knots and poles.
        const auto draw=[&](auto&& self,double a,double b,QPointF p,QPointF q,int depth)->void{
            auto m=value(c,(a+b)*.5);
            if(depth<12&&(length(m-(p+q)*.5)*scale>.2||
                length(value(c,a*.75+b*.25)-(p*.75+q*.25))*scale>.2)){
                self(self,a,(a+b)*.5,p,m,depth+1);self(self,(a+b)*.5,b,m,q,depth+1);
            }else path.lineTo(q);
        };
        for(unsigned i=c.degree;i<c.poles.size();++i){
            const auto param=[&](double k){return (k-c.knots.front())/(c.knots.back()-c.knots.front());};
            double a=param(c.knots[i]),b=param(c.knots[i+1]);
            if(b>a)draw(draw,a,b,value(c,a),value(c,b),0);
        }
    }
    return path;
}
namespace {
bool roundShape(const Shape& s){return s.kind==Kind::Circle||s.kind==Kind::Arc;}
bool contains(const Shape& s,QPointF p){
    if(s.kind==Kind::Line)return QPointF::dotProduct(p-s.points[0],p-s.points[1])<=eps;
    return s.kind==Kind::Circle||positive(angle(p-s.points[0])-s.start)<=s.span+eps||length(p-s.at(0))<eps;
}
}
// Work in the conic's unit-circle coordinates. In that frame the
// tangent through w touches z where w.z = 1 and |z| = 1.
QList<QPointF> lineContacts(QPointF p,const Shape& curve){
    if((!roundShape(curve)&&curve.kind!=Kind::Ellipse)||curve.radius<eps)return {};
    const auto c=curve.points[0];
    const auto u=curve.kind==Kind::Ellipse?curve.points[1]-c:QPointF(curve.radius,0);
    if(length(u)<eps)return {};
    const auto v=normal(u)*(curve.radius/length(u));
    const QPointF w(QPointF::dotProduct(p-c,u)/QPointF::dotProduct(u,u),
                    QPointF::dotProduct(p-c,v)/QPointF::dotProduct(v,v));
    const auto d2=QPointF::dotProduct(w,w);
    QList<QPointF> result;
    if(d2<=1.)return result;
    for(double side:{-1.,1.}){
        const auto z=(w+normal(w)*(side*std::sqrt(d2-1.)))/d2;
        const auto q=c+u*z.x()+v*z.y();
        if(curve.kind!=Kind::Circle&&positive(angle(z)-curve.start)>curve.span+eps&&length(q-curve.at(0))>eps)continue;
        if(length(q-p)>eps)result<<q;
    }
    return result;
}

QList<std::pair<QPointF,QPointF>> commonContacts(const Shape& a,const Shape& b){
    if(!roundShape(a)||!roundShape(b))return {};
    const auto v=b.points[0]-a.points[0];
    const auto distance=length(v);
    if(distance<=eps)return {};
    const auto axis=v/distance;
    QList<std::pair<QPointF,QPointF>> result;
    for(double sign:{1.,-1.}){
        const auto cosine=(a.radius-sign*b.radius)/distance;
        if(std::abs(cosine)>=1.)continue;
        for(double side:{1.,-1.}){
            const auto n=axis*cosine+normal(axis)*(side*std::sqrt(1.-cosine*cosine));
            const auto p=a.points[0]+n*a.radius,q=b.points[0]+n*(sign*b.radius);
            if(length(q-p)>eps&&contains(a,p)&&contains(b,q))result.append(std::pair{p,q});
        }
    }
    return result;
}

// A fixed centre determines the normal at contact. For an arc's
// last pick the existing radius must agree with the contact as well.
QList<QPointF> radiusContacts(QPointF center,const Shape& curve,double radius){
    QList<QPointF> result;
    const auto add=[&](QPointF q){
        const double r=length(q-center);
        if(r>eps&&(radius<0.||std::abs(r-radius)<=eps)&&contains(curve,q))result<<q;
    };
    if(curve.kind==Kind::Line){
        const auto d=curve.points[1]-curve.points[0];
        if(length(d)>eps)add(curve.points[0]+d*(QPointF::dotProduct(center-curve.points[0],d)/QPointF::dotProduct(d,d)));
    }else if(roundShape(curve)){
        const auto axis=center-curve.points[0];
        if(length(axis)>eps){
            const auto offset=axis*(curve.radius/length(axis));
            add(curve.points[0]+offset);add(curve.points[0]-offset);
        }
    }
    return result;
}

// Centres of arcs tangent to the incoming polyline lie on p + t*n.
// Solve for the signed radius t by equating the distances to the
// junction and the target. Both internal and external contacts count.
QList<QPointF> chainContacts(const Shape& chain,const Shape& target){
    if(chain.points.size()<2)return {};
    const auto i=chain.points.size()-2;
    const auto p=chain.points.last(),chord=p-chain.points[i];
    if(length(chord)<eps)return {};
    const auto n=normal(polar(1.,angle(chord)+2*std::atan(chain.bulges.value(i))/rad));
    QList<QPointF> result;
    for(double side:{-1.,1.}){
        double t;
        if(target.kind==Kind::Line){
            const auto d=target.points[1]-target.points[0];
            if(length(d)<eps)return {};
            const auto m=normal(d)/length(d);
            const auto denom=side-QPointF::dotProduct(n,m);
            if(std::abs(denom)<1.e-12)continue;
            t=QPointF::dotProduct(p-target.points[0],m)/denom;
        }else if(roundShape(target)){
            const auto v=target.points[0]-p;
            const auto denom=QPointF::dotProduct(n,v)+side*target.radius;
            if(std::abs(denom)<eps)continue;
            t=(QPointF::dotProduct(v,v)-target.radius*target.radius)/(2*denom);
        }else return {};
        if(!std::isfinite(t)||std::abs(t)<eps)continue;
        for(auto q:radiusContacts(p+n*t,target,std::abs(t)))
            if(tangentBulge(chain,q))result<<q;
    }
    return result;
}

namespace {
// Homogeneous Bezier spans preserve weights and the source parameter. The
// viewport path is never used to define an intersection or a retained piece.
using Span=kernel::rational::BezierSpan;
using Pole=kernel::rational::H;
QPointF cartesian(const Pole& p){return {p[0]/p[3],p[1]/p[3]};}
template<class T> std::pair<std::vector<T>,std::vector<T>> bisectPoles(std::vector<T> work){
    std::vector<T> left{work.front()},right{work.back()};
    for(auto n=work.size()-1;n>0;--n){
        for(std::size_t i=0;i<n;++i){
            if constexpr(std::is_same_v<T,double>)work[i]=.5*(work[i]+work[i+1]);
            else for(int k=0;k<4;++k)work[i][k]=.5*(work[i][k]+work[i+1][k]);
        }
        left.push_back(work.front());right.push_back(work[n-1]);
    }
    std::reverse(right.begin(),right.end());
    return {std::move(left),std::move(right)};
}
// Isolate roots by sign variations of the Bernstein coefficients. A zero
// polynomial describes shared support, with no discrete cut to offer.
void isolateRoots(const std::vector<double>& c,double a,double b,QList<double>& roots){
    const auto [low,high]=std::minmax_element(c.begin(),c.end());
    if(*low>0||*high<0||*low==*high)return;
    if(c.front()==0)roots<<a;
    if(c.back()==0)roots<<b;
    if(*low==0||*high==0)return;
    const auto m=.5*(a+b);
    if(b-a<1.e-14){roots<<m;return;}
    const auto [l,r]=bisectPoles(c);
    isolateRoots(l,a,m,roots);isolateRoots(r,m,b,roots);
}
std::vector<double> implicitCoefficients(const Span& span,const Shape& boundary){
    const int n=int(span.poles.size())-1;
    const auto center=boundary.points[0];
    if(boundary.kind==Kind::Line){
        const auto axis=boundary.points[1]-center;
        std::vector<double> coefficients;
        for(const auto& p:span.poles)
            coefficients.push_back(cross(axis,QPointF(p[0],p[1])-p[3]*center));
        return coefficients;
    }
    // Products B_i^n B_j^n in the numerator of (X-cx W)^2+(Y-cy W)^2-r^2 W^2.
    const auto binomial=[](int degree){
        std::vector<double> result(degree+1,1.);
        for(int i=1;i<=degree;++i)result[i]=result[i-1]*(degree-i+1)/i;
        return result;
    };
    const auto b=binomial(n),d=binomial(2*n);
    std::vector<double> coefficients(2*n+1);
    for(int i=0;i<=n;++i)for(int j=0;j<=n;++j){
        const auto& p=span.poles[i];const auto& q=span.poles[j];
        const auto u=QPointF(p[0],p[1])-p[3]*center,v=QPointF(q[0],q[1])-q[3]*center;
        coefficients[i+j]+=b[i]*b[j]/d[i+j]*(QPointF::dotProduct(u,v)-boundary.radius*boundary.radius*p[3]*q[3]);
    }
    return coefficients;
}
// Bound both rational spans by their control hulls along the coordinate
// axes and both chord normals. Subdivision keeps the original parameter pair.
bool separated(const Span& a,const Span& b){
    const auto normalOf=[](const Span& s){return normal(cartesian(s.poles.back())-cartesian(s.poles.front()));};
    for(auto dir:{QPointF(1,0),QPointF(0,1),normalOf(a),normalOf(b)}){
        const auto origin=cartesian(a.poles.front());
        const auto extent=[&](const Span& s){
            double lo=std::numeric_limits<double>::infinity(),hi=-lo;
            for(const auto& p:s.poles){
                const double t=QPointF::dotProduct(cartesian(p)-origin,dir);
                lo=std::min(lo,t);hi=std::max(hi,t);
            }
            return std::pair{lo,hi};
        };
        const auto [l,r]=extent(a);const auto [u,v]=extent(b);
        const auto tol=1.e-12*length(dir);
        if(l>v+tol||u>r+tol)return true;
    }
    return false;
}
void splinePair(const Span& a,const Span& b,const kernel::BSplineGeometry& first,
        const kernel::BSplineGeometry& second,QList<double>& hits,int& budget){
    if(--budget<0||separated(a,b))return;
    const double t=.5*(a.first+a.last),u=.5*(b.first+b.last);
    const auto da=a.last-a.first,db=b.last-b.first;
    if(std::max(da,db)<1.e-7){
        double x=t,y=u;
        for(int i=0;i<24;++i){
            const auto diff=value(second,y)-value(first,x);
            const auto v=kernel::bspline_derivative(first,x),w=kernel::bspline_derivative(second,y);
            const QPointF p(v.x,v.y),q(w.x,w.y);
            const double det=cross(p,q);
            if(std::abs(det)<=1.e-14*length(p)*length(q))break;
            const double dx=cross(diff,q)/det,dy=cross(diff,p)/det;
            x+=dx;y+=dy;
            if(x<a.first-1.e-11||x>a.last+1.e-11||y<b.first-1.e-11||y>b.last+1.e-11)return;
            if(std::max(std::abs(dx),std::abs(dy))<1.e-13)break;
        }
        if(length(value(first,x)-value(second,y))<eps)hits<<std::clamp(x,0.,1.);
        return;
    }
    if(da>=db){
        auto [l,r]=bisectPoles(a.poles);
        splinePair({a.first,t,std::move(l)},b,first,second,hits,budget);
        splinePair({t,a.last,std::move(r)},b,first,second,hits,budget);
    }else{
        auto [l,r]=bisectPoles(b.poles);
        splinePair(a,{b.first,u,std::move(l)},first,second,hits,budget);
        splinePair(a,{u,b.last,std::move(r)},first,second,hits,budget);
    }
}
QList<double> splineCrossings(const kernel::BSplineGeometry& curve,const std::vector<Span>& spans,const Shape& cutter){
    QList<double> hits;
    if(cutter.kind==Kind::Spline){
        const auto other=spline(cutter);
        const auto otherSpans=kernel::rational::bezier_spans(other);
        for(const auto& a:spans)for(const auto& b:otherSpans){
            if(a.poles==b.poles||std::equal(a.poles.begin(),a.poles.end(),b.poles.rbegin(),b.poles.rend()))continue;
            // Do not return an arbitrary prefix for overlapping continua.
            int budget=4096;
            QList<double> pair;
            splinePair(a,b,curve,other,pair,budget);
            if(budget>=0)hits.append(pair);
        }
    }else if(cutter.kind==Kind::Line||roundShape(cutter)){
        const auto axis=cutter.kind==Kind::Line?cutter.points[1]-cutter.points[0]:QPointF{};
        const double extent=length(axis);
        if(cutter.kind==Kind::Line&&extent<eps)return {};
        for(const auto& span:spans){
            const auto coeff=implicitCoefficients(span,cutter);
            QList<double> roots;
            isolateRoots(coeff,span.first,span.last,roots);
            for(double t:roots){
                const auto p=value(curve,t),q=p-cutter.points[0];
                if(cutter.kind==Kind::Line){
                    const double along=QPointF::dotProduct(axis,q)/extent;
                    if(along>=-eps&&along<=extent+eps&&std::abs(cross(axis,q))<=extent*eps)hits<<t;
                }else if(std::abs(length(q)-cutter.radius)<eps&&contains(cutter,p))hits<<t;
            }
        }
    }
    std::sort(hits.begin(),hits.end());
    hits.erase(std::unique(hits.begin(),hits.end(),[](double a,double b){return std::abs(a-b)<1.e-10;}),hits.end());
    return hits;
}
}
QList<QPointF> intersections(const Shape& a,const Shape& b){
    QList<QPointF> out;
    if(a.kind==Kind::Spline){
        const auto curve=spline(a);
        for(double t:splineCrossings(curve,kernel::rational::bezier_spans(curve),b))out<<value(curve,t);
        return out;
    }
    if(b.kind==Kind::Spline)return intersections(b,a);
    if((!roundShape(a)&&a.kind!=Kind::Line)||(!roundShape(b)&&b.kind!=Kind::Line))return out;
    if(roundShape(a)&&!roundShape(b))return intersections(b,a);
    const auto p=a.points[0],q=b.points[0],diff=q-p;
    auto hit=[&](QPointF v){if(contains(a,v)&&contains(b,v))out<<v;};
    if(!roundShape(b)){
        const auto u=a.points[1]-p,v=b.points[1]-q;
        double det=cross(u,v);
        if(std::abs(det)>1.e-14*length(u)*length(v))hit(p+u*(cross(diff,v)/det));
    }else{
        QPointF base,axis;double height;
        if(roundShape(a)){
            const double d=length(diff);if(d<eps)return {};
            axis=diff/d;
            const double along=(a.radius*a.radius-b.radius*b.radius+d*d)/(2*d);
            base=p+axis*along;height=a.radius*a.radius-along*along;axis=normal(axis);
        }else{
            axis=(a.points[1]-p)/length(a.points[1]-p);
            base=p+axis*QPointF::dotProduct(diff,axis);
            height=b.radius*b.radius-QPointF::dotProduct(base-q,base-q);
        }
        if(height>=-1.e-12*std::max(1.,b.radius*b.radius)){
            auto step=std::sqrt(std::max(0.,height))*axis;
            hit(base+step);if(length(step)>eps)hit(base-step);
        }
    }
    return out;
}
Shape alignLine(const Shape& source,bool vertical,int anchor){
    auto s=source;
    const auto a=s.points[0],b=s.points[1],delta=b-a;
    if(vertical?delta.x()==0.:delta.y()==0.)return s;
    const auto span=std::copysign(length(delta),vertical?delta.y():delta.x());
    const auto axis=vertical?QPointF(0,span):QPointF(span,0);
    if(anchor==0)s.points[1]=a+axis;
    else if(anchor==2)s.points[0]=b-axis;
    else s.points={(a+b-axis)*.5,(a+b+axis)*.5};
    return s;
}
std::optional<Shape> extendTo(const Shape& source,QPointF pick,const QList<Shape>& boundary){
    if(source.kind==Kind::Polyline){
        if(source.closed||source.points.size()<2)return {};
        const bool start=length(pick-source.points.first())<length(pick-source.points.last());
        const int i=start?0:int(source.points.size())-2;
        Shape segment{Kind::Polyline,{source.points[i],source.points[i+1]}};
        const auto bulge=source.bulges.value(i);
        segment.bulges={bulge};
        const auto parts=primitives(segment);
        if(parts.size()!=1)return {};
        const auto endpoint=start?source.points.first():source.points.last();
        auto extended=extendTo(parts.first(),endpoint,boundary);
        if(!extended)return {};
        auto result=source;
        if(extended->kind==Kind::Arc){
            result.bulges[i]=std::copysign(std::tan(extended->span*rad*.25),bulge);
            result.points[i+!start]=extended->at(start==(bulge>0)?0.:1.);
        }else result.points[i+!start]=extended->points[!start];
        return result;
    }
    const bool arc=source.kind==Kind::Arc;
    if(!arc&&source.kind!=Kind::Line)return {};
    const bool start=length(pick-source.at(0))<length(pick-source.at(1));
    const auto end=source.at(start?0:1);
    auto support=source;
    if(arc)support.kind=Kind::Circle;
    else{
        const auto v=end-source.at(start?1:0);
        if(length(v)<eps)return {};
        double reach=0.;
        for(const auto& edge:boundary)for(auto p:edge.points)
            reach=std::max(reach,length(p-end)+edge.radius);
        support.points={end,end+v*((reach+1.)/length(v))};
    }
    double best=std::numeric_limits<double>::infinity();
    std::optional<Shape> result;
    for(const auto& edge:boundary)for(auto hit:intersections(support,edge)){
        if(length(hit-end)<=eps)continue;
        Shape s=source;
        double distance=length(hit-end);
        if(arc){
            const auto theta=angle(hit-source.points[0]);
            distance=positive(start?source.start-theta:theta-source.start-source.span);
            if(source.span+distance>=360.-1.e-9)continue;
            if(start)s.start=theta;
            s.span+=distance;
        }else s.points[!start]=hit;
        if(distance<best){result=s;best=distance;}
    }
    return result;
}
double trimParameter(const Shape& s,QPointF p){
    if(s.kind==Kind::Spline)return kernel::project_bspline(spline(s),{p.x(),p.y(),0.}).parameter;
    if(roundShape(s)){
        const auto angleOnCurve=positive(angle(p-s.points[0])-s.start);
        if(s.kind==Kind::Circle)return angleOnCurve/360.;
        if(angleOnCurve<=s.span)return angleOnCurve/s.span;
        return length(s.at(0)-p)<length(s.at(1)-p)?0.:1.;
    }
    const auto d=s.points[1]-s.points[0];
    const auto n=QPointF::dotProduct(d,d);
    return n>0?std::clamp(QPointF::dotProduct(d,p-s.points[0])/n,0.,1.):0.;
}
QList<double> trimParameters(const Shape& s,const QList<Shape>& cutters){
    if(!roundShape(s)&&s.kind!=Kind::Line&&s.kind!=Kind::Spline)return {};
    const bool circle=s.kind==Kind::Circle;
    QList<double> cuts;
    if(!circle)cuts<<0.<<1.;
    if(s.kind==Kind::Spline){
        const auto curve=spline(s);
        const auto spans=kernel::rational::bezier_spans(curve);
        for(const auto& cutter:cutters)cuts.append(splineCrossings(curve,spans,cutter));
    }else for(const auto& cutter:cutters)for(auto p:intersections(s,cutter))cuts<<trimParameter(s,p);
    std::sort(cuts.begin(),cuts.end());
    cuts.erase(std::unique(cuts.begin(),cuts.end(),[](double a,double b){return std::abs(a-b)<1.e-10;}),cuts.end());
    if(circle&&cuts.size()>1&&cuts.first()+1.-cuts.last()<1.e-10)cuts.removeLast();
    if(cuts.size()<(circle?2:3))return {};
    if(circle)cuts<<cuts.front()+1.;
    return cuts;
}
Shape trimInterval(const Shape& s,double begin,double end){
    Shape part=s;
    if(roundShape(s)){
        const auto span=s.kind==Kind::Circle?360.:s.span;
        part.kind=Kind::Arc;part.start=positive(s.start+begin*span);
        part.span=(end-begin)*span;
    }else if(s.kind==Kind::Spline){
        // Fit points belong to the whole curve. Refitting either side would
        // change its end conditions. Keep the exact trimmed control net.
        const auto c=sketcher::trim_curve_geometry(spline(s),begin,end);
        part.fitPoints.clear();part.points.clear();
        for(const auto& p:c.poles)part.points<<QPointF(p.x,p.y);
        part.knots=QList<double>(c.knots.begin(),c.knots.end());
        if(!s.weights.empty())part.weights=QList<double>(c.weights.begin(),c.weights.end());
    }else part.points={s.at(begin),s.at(end)};
    return part;
}

bool splitLoop(const Shape& s){
    return s.kind==Kind::Circle||(s.kind==Kind::Ellipse&&s.span==360.)||
           (s.kind==Kind::Polyline&&s.closed);
}
namespace {
double ellipsePick(const Shape& s,QPointF p){
    const auto u=s.points[1]-s.points[0],d=p-s.points[0];
    const double a=length(u),b=s.radius,x=QPointF::dotProduct(d,u)/a,y=cross(u,d)/a;
    // In the first quadrant the normal equation divided by sin(t) cos(t)
    // is monotone. Bracket the closest point without sampling a display path.
    double lo=0.,hi=std::numbers::pi/2;
    for(int k=0;k<56;++k){
        const auto mid=(lo+hi)*.5,c=std::cos(mid),v=std::sin(mid);
        if(a*std::abs(x)*v-b*std::abs(y)*c<(a*a-b*b)*v*c)lo=mid;
        else hi=mid;
    }
    const auto theta=std::atan2(std::copysign(std::sin(hi),y),std::copysign(std::cos(hi),x));
    const auto arc=positive(theta/rad-s.start);
    if(arc<=s.span)return arc/s.span;
    return length(s.at(0)-p)<length(s.at(1)-p)?0.:1.;
}
Shape splitInterval(const Shape& s,double a,double b){
    if(s.kind==Kind::Ellipse){
        auto out=s;out.start=positive(s.start+a*s.span);out.span=(b-a)*s.span;return out;
    }
    if(s.kind!=Kind::Polyline)return trimInterval(s,a,b);
    Shape out=s;out.closed=false;out.points.clear();out.bulges.clear();
    const int n=int(s.points.size());
    const auto parts=primitives(s);
    for(int k=int(a);k<b;++k){
        const int i=k%n;
        const double begin=std::max(0.,a-k),end=std::min(1.,b-k),bulge=s.bulges.value(i);
        const auto at=[&](double t){
            if(t==0.)return s.points[i];
            if(t==1.)return s.points[(i+1)%n];
            return parts[i].at(bulge<0.?1.-t:t);
        };
        if(out.points.empty())out.points<<at(begin);
        out.points<<at(end);
        out.bulges<<(end-begin==1.?bulge:std::tan(std::atan(bulge)*(end-begin)));
    }
    out.bulges<<0.;
    return out;
}
}
std::optional<SplitPick> splitPick(const Shape& s,QPointF p,double tolerance){
    if(s.kind!=Kind::Line&&s.kind!=Kind::Arc&&s.kind!=Kind::Circle&&s.kind!=Kind::Ellipse&&
       s.kind!=Kind::Polyline&&s.kind!=Kind::Spline)return {};
    const auto parts=primitives(s);
    if(s.kind==Kind::Polyline&&parts.size()!=s.points.size()-!s.closed)return {};
    std::optional<SplitPick> result;
    for(int i=0;i<parts.size();++i){
        const auto& edge=parts[i];
        if(edge.kind==Kind::Line&&std::abs(s.bulges.value(i))>1.e-12)return {};
        const double t=edge.kind==Kind::Ellipse?ellipsePick(edge,p):trimParameter(edge,p);
        const auto q=edge.at(t);
        const double distance=length(q-p);
        if(distance<=tolerance){
            double f=s.bulges.value(i)<0.?1.-t:t;
            if(f<1.e-12)f=0.;
            if(1.-f<1.e-12)f=1.;
            result=SplitPick{q,i+f};
            tolerance=distance;
        }
    }
    return result;
}
std::optional<std::pair<Shape,Shape>> splitCurve(const Shape& s,SplitPick first,SplitPick second){
    const bool loop=splitLoop(s);
    const double end=s.kind==Kind::Polyline?double(s.points.size()-!s.closed):1.;
    const double a=loop?first.parameter:0.,b=second.parameter;
    if(loop){
        if(length(first.point-second.point)<=eps)return {};
    }else{
        const auto startPoint=s.kind==Kind::Polyline?s.points.first():s.at(0);
        const auto endPoint=s.kind==Kind::Polyline?s.points.last():s.at(1);
        if(length(second.point-startPoint)<=eps||length(second.point-endPoint)<=eps)return {};
    }
    const double mid=loop&&b<a?b+end:b;
    if(!(mid-a>1.e-10&&a+end-mid>1.e-10))return {};
    return std::pair{splitInterval(s,a,mid),splitInterval(s,mid,a+end)};
}

QTransform Shape::blockTransform(QPointF base) const{
    QTransform map;map.translate(points[0].x(),points[0].y());map.rotate(start);
    map.scale(radius,span);map.translate(-base.x(),-base.y());
    return map;
}
QList<Shape> Drawing::expand(const Shape& shape,bool* complete) const{
    if(complete)*complete=true;
    QList<Shape> out;
    int remaining=50000;
    QSet<QString> ancestors;
    auto visit=[&](auto&& self,const Shape& s,int depth)->void{
        if(depth>12||--remaining<0){if(complete)*complete=false;return;}
        if(s.kind==Kind::Dimension){out.append(dimensionParts(s));return;}
        if(s.kind!=Kind::Block){out.append(s);return;}
        auto it=blocks.constFind(s.name);
        if(it==blocks.cend()||ancestors.contains(s.name)){if(complete)*complete=false;return;}
        if(complete&&(!it->complete||it->members.empty()))*complete=false;
        ancestors.insert(s.name);
        const auto map=s.blockTransform(it->base);
        for(const auto& item:it->members){
            if(remaining<=0){if(complete)*complete=false;break;}
            Shape part=item.moved(map);
            if(!part.attributeTag.isEmpty()){
                part.name=s.attributes.value(part.attributeTag,part.name);
                part.attributeTag.clear();
                if(part.name.isEmpty())continue;
            }
            if(part.layer=="0")part.layer=s.layer;
            if(part.color==0){
                part.color=s.color;part.rgb=s.rgb;
                if(part.color==256&&part.layer!=s.layer){
                    const auto parent=layers.value(s.layer);
                    part.color=parent.color;part.rgb=parent.rgb;
                }
            }
            self(self,part,depth+1);
        }
        ancestors.remove(s.name);
    };
    visit(visit,shape,0);return out;
}
}
