#include "airfoil_mesh.hpp"
#include <zima/flow/airfoil.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace zima::app {
namespace {
using V=kernel::Vec3;
using Index=std::uint32_t;
using Face=std::array<Index,3>;
using Bary=std::array<double,3>;
V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
V operator*(V a,double x){return {a.x*x,a.y*x,a.z*x};}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double norm(V a){return std::hypot(a.x,a.y,a.z);}
void require(bool ok){if(!ok)throw std::invalid_argument("Incompatible airfoil mesh");}

// Develop the extruded skin in (arc length, span). Carry the parent
// barycentric coordinates through both cuts at a pressure panel's ends.
struct Point {double s,z; Bary l;};
using Polygon=std::vector<Point>;
Polygon clip(const Polygon& poly,double edge,bool above) {
    Polygon out;
    if(poly.empty())return out;
    auto a=poly.back();
    for(auto b:poly) {
        if((a.s<edge&&b.s>edge)||(a.s>edge&&b.s<edge)) {
            const double t=(edge-a.s)/(b.s-a.s);
            Point p{edge,std::lerp(a.z,b.z,t),{}};
            for(unsigned i=0;i<3;++i)p.l[i]=std::lerp(a.l[i],b.l[i],t);
            out.push_back(p);
        }
        if(above?b.s>=edge:b.s<=edge)out.push_back(b);
        a=b;
    }
    return out;
}
double determinant(Point a,Point b,Point c) {
    return (b.s-a.s)*(c.z-a.z)-(b.z-a.z)*(c.s-a.s);
}

// The CFD polyline and the FE interpolation describe slightly different
// surfaces. Replace their moment difference by a self-equilibrated couple
// on this face alone. Keep each force perpendicular to the span.
void correct_moment(V a,V b,V torque,const Face& nodes,std::vector<V>& f) {
    const double d=a.z*a.z+b.z*b.z;
    const V t=a*b.z-b*a.z;
    const double h=t.x*t.x+t.y*t.y;
    require(d>0.&&h>0.);
    const V shear{torque.y/d,-torque.x/d,0.};
    const double twist=torque.z-cross(a*a.z+b*b.z,shear).z;
    const V couple{-t.y*twist/h,t.x*twist/h,0.};
    const V u=shear*a.z+couple*b.z,v=shear*b.z-couple*a.z;
    f[nodes[0]]=f[nodes[0]]-u-v;
    f[nodes[1]]=f[nodes[1]]+u;
    f[nodes[2]]=f[nodes[2]]+v;
}

struct Panel {
    V a,b,traction;
    double start,length,covered{};
};
struct Owner {std::size_t tet;unsigned opposite,count;};
} // namespace

AirfoilMeshLoad map_airfoil_pressure(const FemVolumeMesh& mesh,const document::SectionFrame& frame,
        const flow::AirfoilResult& result,double density,double speed) {
    const auto& [origin,x,y,z]=frame;
    require(std::abs(norm(x)-1.)<1e-9&&std::abs(norm(y)-1.)<1e-9&&std::abs(dot(x,y))<1e-9&&
            norm(cross(x,y)-z)<1e-9&&!mesh.tetrahedra.empty());
    const auto world=[&](V p){return x*p.x+y*p.y+z*p.z;};
    const bool quadratic=mesh.order==document::FemElementOrder::Quadratic;
    require(quadratic||mesh.order==document::FemElementOrder::Linear);
    std::vector<V> points;
    double lo=std::numeric_limits<double>::infinity(),hi=-lo;
    for(auto p:mesh.surface.vertices) {
        const auto d=p-origin;
        require(std::isfinite(norm(d)));
        points.push_back({dot(d,x),dot(d,y),dot(d,z)});
        lo=std::min(lo,points.back().z);
        hi=std::max(hi,points.back().z);
    }
    AirfoilMeshLoad out;
    out.forces_N.resize(points.size());
    out.span_mm=hi-lo;
    out.speed=speed;
    const auto loads=result.skin_loads(density,speed);
    require(!loads.empty());
    const double chord=loads.front().x0*1000.;
    const double eps=std::max(1e-7,1e-9*std::max(chord,out.span_mm));
    require(chord>0.&&out.span_mm>2*eps&&lo<=eps&&hi>=-eps);
    double perimeter=0.,scale=0.;
    V target{},moment{};
    std::vector<Panel> panels;
    for(const auto& l:loads) {
        const V a{l.x0*1000.,l.y0*1000.,0.},b{l.x1*1000.,l.y1*1000.,0.};
        const double length=norm(b-a);
        require(length>0.);
        const V f{l.fx_n_m,l.fy_n_m,0.};
        panels.push_back({a,b,f*(.001/length),perimeter,length});
        perimeter+=length;
        target=target+f*(.001*out.span_mm);
        scale+=norm(f)*(.001*out.span_mm);
        moment.z+=l.mz_nm_m*(.001*out.span_mm);
    }
    moment=moment+cross({0.,0.,(hi+lo)*.0005},target);

    // Locate each skin node once. Allow the chord error of the sampled
    // CFD contour, independently of screen zoom or mesh element size.
    std::vector<double> station(points.size(),-1.);
    const auto locate=[&](Index i) {
        if(station[i]>=0.)return station[i];
        V p=points[i];p.z=0.;
        double best=std::numeric_limits<double>::infinity();
        for(const auto& panel:panels) {
            const V edge=panel.b-panel.a;
            const double u=std::clamp(dot(p-panel.a,edge)/(panel.length*panel.length),0.,1.);
            const V error=p-panel.a-edge*u;
            const double distance=dot(error,error);
            if(distance<best) {
                best=distance;
                station[i]=panel.start+u*panel.length;
            }
        }
        require(std::sqrt(best)<=std::max(eps,.00015*chord));
        return station[i];
    };

    // Identify exterior elements from the solid connectivity, including
    // the true midside nodes of T10 faces. Never integrate display triangles.
    std::map<Face,Owner> owners;
    for(std::size_t i=0;i<mesh.tetrahedra.size();++i) {
        const auto& tet=mesh.tetrahedra[i];
        for(unsigned j=0;j<(quadratic?10u:4u);++j)require(tet[j]<points.size());
        for(unsigned j=0;j<4;++j) {
            Face face{tet[(j+1)%4],tet[(j+2)%4],tet[(j+3)%4]};
            std::sort(face.begin(),face.end());
            auto& owner=owners[face];
            ++owner.count;
            require(face[0]!=face[1]&&face[1]!=face[2]&&owner.count<=2);
            owner.tet=i;owner.opposite=j;
        }
    }
    bool root=false,tip=false;
    for(const auto& [face,owner]:owners) {
        if(owner.count==2)continue;
        const auto& tet=mesh.tetrahedra[owner.tet];
        std::array<Index,6> nodes{face[0],face[1],face[2]};
        const unsigned n=quadratic?6:3;
        constexpr unsigned mid[4][4]={{0,4,6,7},{4,0,5,9},{6,5,0,8},{7,9,8,0}};
        const auto corner=[&](Index id){return std::ranges::find(tet,id)-tet.begin();};
        if(quadratic) {
            for(unsigned k=0;k<3;++k)nodes[3+k]=tet[mid[corner(face[k])][corner(face[(k+1)%3])]];
        }
        const auto cap=[&](double end) {
            for(unsigned j=0;j<n;++j)if(std::abs(points[nodes[j]].z-end)>eps)return false;
            return true;
        };
        if(cap(lo)){root=true;continue;}
        if(cap(hi)){tip=true;continue;}
        // A projected chord across the leading edge can reverse a curved
        // face. Develop the four quadratic subfacets using the actual
        // midside stations. Carry the original parent shape coordinates.
        std::array<Point,6> surface{};
        for(unsigned j=0;j<n;++j) {
            surface[j]={locate(nodes[j]),points[nodes[j]].z,{}};
            if(j<3)surface[j].l[j]=1.;
            else surface[j].l[j-3]=surface[j].l[(j-2)%3]=.5;
        }
        const V p=points[face[0]],a=points[face[1]]-p,b=points[face[2]]-p;
        const auto tangent=[&](Index other) {
            const V chord_vector=points[other]-p;
            if(!quadratic)return chord_vector;
            const auto middle=tet[mid[corner(face[0])][corner(other)]];
            return (points[middle]-p)*4.-chord_vector;
        };
        const double orientation=dot(cross(tangent(face[1]),tangent(face[2])),tangent(tet[owner.opposite]));
        V torque{};
        const auto integrate=[&](Polygon tri) {
            auto [start,end]=std::ranges::minmax(tri,{},&Point::s);
            if(end.s-start.s>perimeter*.5) {
                for(auto& p:tri)if(p.s<perimeter*.5)p.s+=perimeter;
                const auto range=std::ranges::minmax(tri,{},&Point::s);
                start=range.min;end=range.max;
            }
            const double det=determinant(tri[0],tri[1],tri[2]);
            require(det*orientation<0.);
            for(const auto offset:{0.,perimeter}) {
                if(end.s<=offset||start.s>=offset+perimeter)continue;
                auto it=std::ranges::upper_bound(panels,start.s-offset,{},&Panel::start);
                if(it!=panels.begin())--it;
                for(;it!=panels.end()&&it->start+offset<end.s;++it) {
                    auto& panel=*it;
                    const double left=panel.start+offset;
                    const auto poly=clip(clip(tri,left,true),left+panel.length,false);
                    for(std::size_t j=2;j<poly.size();++j) {
                        const std::array<Point,3> sub{poly[0],poly[j-1],poly[j]};
                        const double area=.5*std::abs(determinant(sub[0],sub[1],sub[2]));
                        panel.covered+=area;
                        const V force=panel.traction*(area/3.);
                        // Three-point quadrature integrates quadratic shape
                        // functions exactly on each piece of constant pressure.
                        for(unsigned k=0;k<3;++k) {
                            Bary l{};
                            double s=0.,height=0.;
                            for(unsigned u=0;u<3;++u) {
                                const double w=u==k?2./3.:1./6.;
                                for(unsigned v=0;v<3;++v)l[v]+=w*sub[u].l[v];
                                s+=w*sub[u].s;height+=w*sub[u].z;
                            }
                            V delta=panel.a+(panel.b-panel.a)*((s-left)/panel.length);
                            delta.z=height;
                            for(unsigned v=0;v<n;++v) {
                                const double w=!quadratic?l[v]:v<3?l[v]*(2*l[v]-1):4*l[v-3]*l[(v-2)%3];
                                const Index id=nodes[v];
                                out.forces_N[id]=out.forces_N[id]+force*w;
                                delta=delta-points[id]*w;
                            }
                            torque=torque+cross(delta,force);
                        }
                    }
                }
            }
        };
        if(quadratic) {
            for(unsigned j=0;j<3;++j)integrate({surface[j],surface[3+j],surface[3+(j+2)%3]});
            integrate({surface[3],surface[4],surface[5]});
        } else integrate({surface[0],surface[1],surface[2]});
        correct_moment(a,b,torque,face,out.forces_N);
    }
    require(root&&tip);
    for(const auto& panel:panels)
        require(std::abs(panel.covered-panel.length*out.span_mm)<1e-7*panel.length*out.span_mm);
    for(std::size_t i=0;i<points.size();++i) {
        auto& f=out.forces_N[i];
        out.force_N=out.force_N+f;
        out.moment_Nm=out.moment_Nm+cross(points[i],f)*.001;
        f=world(f);
    }
    const auto tolerance=1e-8*std::max(1.,scale);
    require(norm(out.force_N-target)<tolerance&&norm(out.moment_Nm-moment)<tolerance*std::max(1.,.001*(chord+out.span_mm)));
    out.force_N=world(out.force_N);
    out.moment_Nm=world(out.moment_Nm);
    return out;
}
} // namespace zima::app
