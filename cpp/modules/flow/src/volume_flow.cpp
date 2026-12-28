#include <zima/flow/volume_flow.hpp>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <numeric>
#include <numbers>
#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace zima::flow {
namespace {
Vec3 operator+(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 operator-(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 operator*(Vec3 a,double f){return {a.x*f,a.y*f,a.z*f};}
double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double norm(Vec3 a){return std::sqrt(dot(a,a));}
void require(bool ok){if(!ok)throw std::runtime_error("Invalid air mesh or unconverged potential");}
using Index=std::uint32_t;
struct Hash {
    std::size_t operator()(const AirFace& f) const noexcept {
        return f[0]*73856093u ^ f[1]*19349663u ^ f[2]*83492791u;
    }
};
enum class Patch { Interior, Inlet, Outlet, Wall, Body };
struct Face {
    AirFace nodes;
    Vec3 area;
    Index cell;
    bool shared{};
    Patch patch=Patch::Interior;
};
struct Cell {
    Tetra faces;
    std::array<Vec3,4> area;
    double volume;
};
struct Row {
    double diag{};
    std::array<double,6> value;
    std::array<Index,6> column;
    int count{};
    void add(Index j,double k) {
        require(count<6);
        value[count]=k;column[count++]=j;
    }
};
using Field=std::vector<double>;
double product(const Field& x,const Field& y) {
    return std::inner_product(x.begin(),x.end(),y.begin(),0.);
}

// Symmetric Gauss-Seidel preconditioned CG. Each face has at most three
// neighbours per adjacent tetrahedron. Store the lower triangle only.
Field solve(const std::vector<Row>& rows,const Field& b,VolumeFlow& out,const Iteration& report) {
    const auto n=rows.size();
    Field x(n),r=b,d(n),q(n),z(n);
    const double b2=product(b,b);
    if(b2==0.)return x;
    const auto multiply=[&](const Field& v) {
        for(Index i=0;i<n;++i) {
            const auto& row=rows[i];
            double t=row.diag*v[i];
            for(int j=0;j<row.count;++j) {
                t+=row.value[j]*v[row.column[j]];
                q[row.column[j]]+=row.value[j]*v[i];
            }
            q[i]=t;
        }
    };
    Field inverse(n);
    for(Index i=0;i<n;++i) {
        require(rows[i].diag>0.);
        inverse[i]=1./rows[i].diag;
    }
    const auto precondition=[&] {
        for(Index i=0;i<n;++i) {
            const auto& row=rows[i];
            double t=r[i];
            for(int j=0;j<row.count;++j)t-=row.value[j]*z[row.column[j]];
            z[i]=t*inverse[i];
        }
        for(Index i=Index(n);i-->0;) {
            const auto& row=rows[i];
            for(int j=0;j<row.count;++j)
                z[row.column[j]]-=row.value[j]*z[i]*inverse[row.column[j]];
        }
    };
    precondition();d=z;
    double rho=product(r,z);
    for(unsigned iter=1;iter<=6000;++iter) {
        multiply(d);
        const auto denom=product(q,d);
        require(denom>0.&&rho>0.);
        const auto step=rho/denom;
        double r2=0.;
        for(Index i=0;i<n;++i) {
            x[i]+=step*d[i];r[i]-=step*q[i];r2+=r[i]*r[i];
        }
        if(report&&(iter==1||iter%8==0))report(iter,std::sqrt(r2/b2));
        if(r2<=b2*1.e-14) {
            multiply(x);
            for(Index i=0;i<n;++i)r[i]=b[i]-q[i];
            out.residual=std::sqrt(product(r,r)/b2);
            out.iterations=iter;
            require(out.residual<=1.1e-7);
            return x;
        }
        precondition();
        const auto next=product(r,z);
        const double beta=next/rho;
        for(Index i=0;i<n;++i)d[i]=z[i]+beta*d[i];
        rho=next;
    }
    throw std::runtime_error("Air potential iteration limit");
}
}

namespace {
// Unit-speed horseshoes, positive circulation points towards -Z.
// The bound line lies inside the wing. Shed only the difference between
// neighbouring strips, first to the trailing edge, then downstream.
struct Vortex {
    Vec3 a,d;
    double strength,length2,core2;
    Vec3 at(Vec3 p) const {
        const auto r=p-a,c=cross(d,r);
        const auto scale=std::max(dot(c,c),core2*length2);
        // Rankine core, including the endpoints of each finite segment.
        if(length2==0.)return {}; // zero-length segment
        const auto direction=[&](Vec3 v){return dot(d,v)/std::max(norm(v),1.e-12);};
        const auto factor=direction(r)-(semi_infinite?-1.:direction(r-d));
        return c*(strength*factor/scale);
    }
    bool semi_infinite;
};
std::vector<Vortex> filaments(const WingWake& wing,Vec3 wind) {
    std::vector<Vortex> lines;
    const auto n=wing.gamma_mm.size();
    require(n>0&&wing.span_mm>0.&&wing.area_m2>0.&&std::isfinite(wing.cl));
    const auto core=.02*(wing.tail_mm.x-wing.quarter_mm.x)/.75;
    require(core>0.&&std::abs(wind.z)<1.e-10&&wind.x>0.);
    const auto add=[&](Vec3 a,Vec3 d,double gamma,double radius,bool infinite=false) {
        require(std::isfinite(gamma));
        if(gamma!=0.)lines.push_back({a,d,gamma/(4.*std::numbers::pi),dot(d,d),radius*radius,infinite});
    };
    double previous=0.;
    for(std::size_t i=0;i<=n;++i) {
        const auto gamma=i<n?wing.gamma_mm[i]:0.;
        const Vec3 offset{0.,0.,wing.span_mm*(double(i)/n-.5)};
        const auto q=wing.quarter_mm+offset,t=wing.tail_mm+offset;
        if(i<n)add(q+Vec3{0.,0.,wing.span_mm/n},{0.,0.,-wing.span_mm/n},gamma,core*.25);
        add(q,t-q,gamma-previous,core);
        add(t,wind,gamma-previous,core,true);
        previous=gamma;
    }
    return lines;
}
}

VolumeFlow solve_air(const AirMesh& mesh,const TunnelBox& box,const Iteration& report,const WingWake* wake) {
    VolumeFlow out;
    require(!mesh.cells.empty()&&mesh.cells.size()<=700000&&box.volume_mm3()>0.);
    std::vector<Vec3> local;
    const auto l=box.low,h=box.high;
    const double tol=std::max(1.e-6,norm(h-l)*1.e-10);
    for(auto p:mesh.nodes_mm) {
        const auto v=box.local(p);
        require(v.x>=l.x-tol&&v.y>=l.y-tol&&v.z>=l.z-tol&&v.x<=h.x+tol&&v.y<=h.y+tol&&v.z<=h.z+tol);
        local.push_back(v);
    }
    const Index end=std::numeric_limits<Index>::max();
    out.neighbours.resize(mesh.cells.size(),Tetra{end,end,end,end});
    std::vector<Cell> cells(mesh.cells.size());
    std::vector<Face> faces;
    faces.reserve(2*mesh.cells.size()+100);
    {
        std::unordered_map<AirFace,Index,Hash> index;
        index.reserve(2*mesh.cells.size());
        for(Index c=0;c<cells.size();++c) {
            auto& cell=cells[c];
            const auto& t=mesh.cells[c];
            const auto p=[&](Index j) {return mesh.nodes_mm.at(t[j]);};
            cell.volume=dot(cross(p(1)-p(0),p(2)-p(0)),p(3)-p(0))/6.;
            require(cell.volume>0.&&std::isfinite(cell.volume));
            out.air_mm3+=cell.volume;
            for(Index i=0;i<4;++i) {
                AirFace tri{t[(i+1)%4],t[(i+2)%4],t[(i+3)%4]};
                if(i%2)std::swap(tri[1],tri[2]);
                const auto a=mesh.nodes_mm[tri[0]];
                const auto area=cross(mesh.nodes_mm[tri[1]]-a,mesh.nodes_mm[tri[2]]-a)*.5;
                auto key=tri;
                std::sort(key.begin(),key.end());
                const auto [it,added]=index.emplace(key,Index(faces.size()));
                if(added)faces.push_back({tri,area,c});
                else {
                    auto& face=faces[it->second];
                    require(!face.shared&&dot(face.area,area)<0.);
                    const auto& original=cells[face.cell].faces;
                    const auto opposite=std::find(original.begin(),original.end(),it->second);
                    require(opposite!=original.end()&&face.cell!=c);
                    out.neighbours[face.cell][opposite-original.begin()]=c;
                    out.neighbours[c][i]=face.cell;
                    face.shared=true;
                }
                cell.area[i]=area;
                cell.faces[i]=it->second;
            }
        }
    }
    const double section=(h.y-l.y)*(h.z-l.z)*(box.circular?std::numbers::pi/4.:1.);
    const auto centre=(l+h)*.5;
    const auto on_wall=[&](const Face& f) {
        if(!box.circular)return false;
        for(auto i:f.nodes) {
            const auto v=local[i]-centre;
            if(std::abs(std::hypot(v.y,v.z)-.5*(h.y-l.y))>tol)return false;
        }
        return true;
    };
    double inlet=0.,outlet=0.,walls=0.,wall_volume=0.;
    for(auto& f:faces)if(!f.shared) {
        const auto on=[&](double Vec3::*axis,double value) {
            for(auto i:f.nodes)if(std::abs(local[i].*axis-value)>tol)return false;
            return true;
        };
        if(on(&Vec3::x,l.x)){f.patch=Patch::Inlet;inlet-=dot(f.area,box.x);}
        else if(on(&Vec3::x,h.x)){f.patch=Patch::Outlet;outlet+=dot(f.area,box.x);}
        else if(box.circular?on_wall(f):
                (on(&Vec3::y,l.y)||on(&Vec3::y,h.y)||on(&Vec3::z,l.z)||on(&Vec3::z,h.z))) {
            f.patch=Patch::Wall;walls+=norm(f.area);
            if(box.clipped)wall_volume+=dot(local[f.nodes[0]]-centre,box.local(f.area))/3.;
        } else {
            f.patch=Patch::Body;out.skin.push_back({f.nodes,f.cell});
            // Integrate the obstacle independently of the polygonal cylinder wall.
            out.material_mm3-=dot(mesh.nodes_mm[f.nodes[0]]-box.world(centre),f.area)/3.;
        }
    }
    if(box.circular) {
        // The linear mesh inscribes both circular caps. Reject a coarse or
        // incomplete boundary before solving. Flux is checked on the actual mesh.
        const auto side=std::numbers::pi*(h.y-l.y)*(h.x-l.x);
        require(std::abs(inlet-section)<.01*section&&std::abs(outlet-section)<.01*section&&
                std::abs(walls-side)<.01*side);
    } else if(box.clipped) {
        // Side walls are no longer complete rectangles. Close the skin
        // integral with the missing wall patches, never loading artificial caps.
        const double full=2.*(h.x-l.x)*(h.y-l.y+h.z-l.z);
        require(std::abs(inlet-section)<1.e-7*section&&std::abs(outlet-section)<1.e-7*section&&
                walls>0.&&walls<=full*(1.+1.e-7));
        const auto volume=box.volume_mm3();
        out.material_mm3+=2.*volume/3.-wall_volume;
        require(out.material_mm3>0.&&std::abs(out.air_mm3+out.material_mm3-volume)<1.e-7*volume);
    } else require(std::abs(inlet-section)<1.e-7*section&&std::abs(outlet-section)<1.e-7*section&&
                   std::abs(walls-2.*(h.x-l.x)*(h.y-l.y+h.z-l.z))<1.e-7*walls);
    // Crouzeix-Raviart P1 unknowns are face mean perturbation potentials.
    // grad(1-3 lambda_i) = outward area vector / V. Interior rows enforce
    // normal flux continuity. Zero perturbation potential on the outlet.
    std::vector<Row> rows(faces.size());
    Field rhs(faces.size());
    for(Index i=0;i<faces.size();++i) {
        const auto& f=faces[i];
        if(f.patch==Patch::Outlet)rows[i].diag=1.;
        if(f.patch==Patch::Body||f.patch==Patch::Wall)rhs[i]=-dot(f.area,box.x);
    }
    for(const auto& t:cells)for(int i=0;i<4;++i) {
        const auto a=t.faces[i];
        if(faces[a].patch==Patch::Outlet)continue;
        rows[a].diag+=dot(t.area[i],t.area[i])/t.volume;
        for(int j=0;j<4;++j) {
            const auto b=t.faces[j];
            if(b<a&&faces[b].patch!=Patch::Outlet)rows[a].add(b,dot(t.area[i],t.area[j])/t.volume);
        }
    }
    if(wake) {
        require(!out.skin.empty());
        const auto vortices=filaments(*wake,box.x);
        out.lift=WingLift{wake->area_m2,wake->cl,0.};
        out.velocity.resize(cells.size());
        for(Index c=0;c<cells.size();++c) {
            if(report&&c%8192==0)report(0,1.);
            Vec3 centre{};
            for(auto i:mesh.cells[c])centre=centre+mesh.nodes_mm[i]*.25;
            auto& induced=out.velocity[c];
            for(const auto& vortex:vortices)induced=induced+vortex.at(centre);
            // Project the combined field onto the original conservative
            // flux constraints, including every interior velocity jump.
            const auto& t=cells[c];
            for(int i=0;i<4;++i)if(faces[t.faces[i]].patch!=Patch::Outlet)
                rhs[t.faces[i]]-=dot(t.area[i],induced);
        }
    }
    auto phi=solve(rows,rhs,out,report);
    out.velocity.resize(cells.size());
    for(Index c=0;c<cells.size();++c) {
        const auto& t=cells[c];
        Vec3 v{};
        for(int i=0;i<4;++i)v=v+t.area[i]*phi[t.faces[i]];
        v=box.x+out.velocity[c]+v*(1./t.volume);
        require(std::isfinite(dot(v,v)));
        out.velocity[c]=v;
    }
    for(Index c=0;c<cells.size();++c)for(int i=0;i<4;++i) {
        const auto& f=faces[cells[c].faces[i]];
        if(f.patch==Patch::Body&&out.lift) {
            // Outward normals of the fluid point into the solid.
            const auto v=out.velocity[c];
            out.lift->pressure_cl+=(1.-dot(v,v))*dot(f.area,Vec3{-box.x.y,box.x.x,0.})*1.e-6/out.lift->area_m2;
        }
        double error=dot(f.area,out.velocity[c]);
        if(f.shared)error-=dot(f.area,out.velocity[f.cell]);
        else if(f.patch==Patch::Outlet){out.outlet_m2+=error*1.e-6;continue;}
        else if(f.patch==Patch::Inlet){out.inlet.push_back({f.nodes,c});out.inlet_m2-=error*1.e-6;error-=dot(f.area,box.x);}
        out.max_flux_error_mm2=std::max(out.max_flux_error_mm2,std::abs(error));
    }
    require(out.inlet_m2>0.&&std::abs(out.outlet_m2-out.inlet_m2)<1.e-6*out.inlet_m2);
    return out;
}

double relative_pressure(Vec3 v,double speed,double density) {
    return .5*density*speed*speed*(1.-dot(v,v));
}

PressureLoad pressure_load(const AirMesh& mesh,const VolumeFlow& field,double speed,double density,Vec3 ref) {
    PressureLoad load{};
    for(const auto& face:field.skin) {
        const auto a=mesh.nodes_mm.at(face.nodes[0]),b=mesh.nodes_mm.at(face.nodes[1]),c=mesh.nodes_mm.at(face.nodes[2]);
        const auto area=cross(b-a,c-a)*.5e-6;
        const auto force=area*relative_pressure(field.velocity.at(face.cell),speed,density);
        load.force_n=load.force_n+force;
        load.moment_nm=load.moment_nm+cross(((a-ref)+(b-ref)+(c-ref))*(1./3000.),force);
    }
    return load;
}

std::vector<AirPath> streamlines(const AirMesh& mesh,const VolumeFlow& flow,const TunnelBox& box,unsigned count) {
    require(count>0&&count<=25&&mesh.cells.size()==flow.neighbours.size()&&flow.velocity.size()==mesh.cells.size());
    const auto end=std::numeric_limits<Index>::max();
    const auto diagonal=norm(box.high-box.low);
    const double eps=diagonal*1.e-11;
    std::vector<AirPath> paths;
    // Each face velocity has continuous normal flux. Walking across actual
    // tetrahedron faces avoids any interpolation through a thin solid wall.
    for(unsigned row=0;row<count;++row)for(unsigned col=0;col<count;++col) {
        // Stay off symmetry planes and shared seed edges.
        const double u=(row+.487)/count,v=(col+.513)/count;
        const auto seed=box.world({box.low.x,std::lerp(box.low.y,box.high.y,u),std::lerp(box.low.z,box.high.z,v)});
        Index cell=end;
        for(const auto& f:flow.inlet) {
            const auto a=mesh.nodes_mm[f.nodes[0]],b=mesh.nodes_mm[f.nodes[1]],c=mesh.nodes_mm[f.nodes[2]];
            const auto inside=[&](Vec3 p,Vec3 q){return dot(cross(q-p,seed-p),box.x)<=eps*norm(q-p);};
            if(inside(a,b)&&inside(b,c)&&inside(c,a)){cell=f.cell;break;}
        }
        AirPath path;
        Vec3 p=seed;
        Index previous=end;
        double length=0.;
        for(int pass=0;cell!=end&&pass<4096&&length<4.*diagonal;++pass) {
            const auto& t=mesh.cells[cell];
            const auto velocity=flow.velocity[cell];
            const double speed=norm(velocity);
            if(!(speed>1.e-10))break;
            const auto direction=velocity*(1./speed);
            double distance=std::numeric_limits<double>::infinity();
            Index next=end;
            for(unsigned k=0;k<4;++k) {
                const auto adjacent=flow.neighbours[cell][k];
                if(previous!=end&&adjacent==previous)continue;
                const auto a=mesh.nodes_mm[t[(k+1)%4]];
                auto n=cross(mesh.nodes_mm[t[(k+2)%4]]-a,mesh.nodes_mm[t[(k+3)%4]]-a);
                if(k%2)n=n*(-1.);
                const double outward=dot(n,direction);
                if(outward<=1.e-11*norm(n))continue;
                const double step=dot(n,a-p)/outward;
                if(step>=-eps&&step<distance){distance=std::max(0.,step);next=adjacent;}
            }
            if(!std::isfinite(distance))break;
            if(distance>eps) {
                if(path.points_mm.empty())path.points_mm.push_back(p);
                p=p+direction*distance;
                path.points_mm.push_back(p);
                path.cells.push_back(cell);
                length+=distance;
            }
            previous=cell;
            cell=next;
        }
        if(!path.cells.empty())paths.push_back(std::move(path));
    }
    return paths;
}

RotationField rotation_field(const AirMesh& mesh,const VolumeFlow& field) {
    const auto n=mesh.cells.size();
    require(n==field.velocity.size()&&n==field.neighbours.size());
    const double missing=std::numeric_limits<double>::quiet_NaN();
    RotationField result;
    result.curl_s.assign(n,{missing,missing,missing});
    result.node_q.resize(mesh.nodes_mm.size());
    Field weights(mesh.nodes_mm.size());
    std::vector<Vec3> centers;
    centers.reserve(n);
    for(const auto& t:mesh.cells) {
        Vec3 p{};
        for(auto v:t)p=p+mesh.nodes_mm.at(v);
        centers.push_back(p*.25);
    }
    // Fit velocity differences to cell-centre displacements in metres.
    // Two face-adjacent rings keep the stencil within the fluid domain.
    for(Index i=0;i<n;++i) {
        std::array<Index,21> stencil{i};
        unsigned count=1;
        for(unsigned ring=0,first=0;ring<2;++ring) {
            const unsigned last=count;
            for(;first<last;++first)for(Index j:field.neighbours[stencil[first]]) {
                if(j==std::numeric_limits<Index>::max())continue;
                require(j<n);
                if(std::find(stencil.begin(),stencil.begin()+count,j)==stencil.begin()+count)
                    stencil[count++]=j;
            }
        }
        Vec3 rows[3]{},rhs[3]{};
        for(unsigned k=1;k<count;++k) {
            const auto j=stencil[k];
            const auto d=(centers[j]-centers[i])*.001;
            const auto dv=field.velocity[j]-field.velocity[i];
            const double dd=dot(d,d);
            if(!(dd>0))continue;
            const auto u=d*(1/dd);
            rows[0]=rows[0]+u*d.x;rows[1]=rows[1]+u*d.y;rows[2]=rows[2]+u*d.z;
            rhs[0]=rhs[0]+u*dv.x;rhs[1]=rhs[1]+u*dv.y;rhs[2]=rhs[2]+u*dv.z;
        }
        const Vec3 a=cross(rows[1],rows[2]),b=cross(rows[2],rows[0]),c=cross(rows[0],rows[1]);
        const auto det=dot(rows[0],a),trace=rows[0].x+rows[1].y+rows[2].z;
        if(!(det>1.e-12*trace*trace*trace))continue;
        const auto gradient=[&](Vec3 r){return Vec3{dot(a,r)/det,dot(b,r)/det,dot(c,r)/det};};
        const auto x=gradient(rhs[0]),y=gradient(rhs[1]),z=gradient(rhs[2]);
        const double q=x.x*y.y+x.x*z.z+y.y*z.z-x.y*y.x-x.z*z.x-y.z*z.y;
        result.curl_s[i]={z.y-y.z,x.z-z.x,y.x-x.y};
        const auto& t=mesh.cells[i];const auto& p=mesh.nodes_mm;
        const auto v=std::abs(dot(p[t[1]]-p[t[0]],cross(p[t[2]]-p[t[0]],p[t[3]]-p[t[0]])));
        for(auto node:t){result.node_q[node]+=v*q;weights[node]+=v;}
    }
    for(std::size_t i=0;i<weights.size();++i)
        result.node_q[i]=weights[i]>0?result.node_q[i]/weights[i]:missing;
    return result;
}

AirSlice cut_air(const AirMesh& mesh,Vec3 normal,double offset) {
    require(std::isfinite(offset)&&std::abs(norm(normal)-1.)<1.e-9);
    Field distances;
    distances.reserve(mesh.nodes_mm.size());
    for(const auto p:mesh.nodes_mm) {
        const double d=dot(p,normal)-offset;
        require(std::isfinite(d));
        distances.push_back(d);
    }
    return isosurface(mesh,distances,0.);
}

AirSlice isosurface(const AirMesh& mesh,std::span<const double> values,double threshold) {
    require(values.size()==mesh.nodes_mm.size()&&std::isfinite(threshold));
    AirSlice out;
    for(Index owner=0;owner<mesh.cells.size();++owner) {
        // Count a coincident internal face only on the positive side.
        Tetra below{},above{};
        unsigned lo=0,hi=0;
        for(auto i:mesh.cells[owner]) {
            require(i<values.size());
            if(!std::isfinite(values[i]))break;
            if(values[i]<=threshold)below[lo++]=i;
            else above[hi++]=i;
        }
        if(!lo||!hi||lo+hi!=4)continue;
        const auto normal=mesh.nodes_mm[above[0]]-mesh.nodes_mm[below[0]];
        const auto edge=[&](Index i,Index j) {
            if(values[i]==threshold)return mesh.nodes_mm[i];
            const auto t=(threshold-values[i])/(values[j]-values[i]);
            return mesh.nodes_mm[i]*(1.-t)+mesh.nodes_mm[j]*t;
        };
        const auto add=[&](Vec3 a,Vec3 b,Vec3 c) {
            const double area=dot(cross(b-a,c-a),normal);
            if(area==0.)return;
            if(area<0.)std::swap(b,c);
            const auto first=Index(out.vertices.size());
            out.vertices.insert(out.vertices.end(),{a,b,c});
            out.triangles.insert(out.triangles.end(),{first,first+1,first+2});
            out.owners.push_back(owner);
        };
        if(lo==2) {
            const auto a=edge(below[0],above[0]),b=edge(below[0],above[1]);
            const auto c=edge(below[1],above[1]),d=edge(below[1],above[0]);
            add(a,b,c);add(a,c,d);
        } else if(lo==1) {
            add(edge(below[0],above[0]),edge(below[0],above[1]),edge(below[0],above[2]));
        } else {
            add(edge(below[0],above[0]),edge(below[1],above[0]),edge(below[2],above[0]));
        }
    }
    return out;
}

void write_air_vtu(std::ostream& out,const AirMesh& mesh,const VolumeFlow& field,double speed,double density) {
    require(!mesh.cells.empty()&&field.velocity.size()==mesh.cells.size()&&
            speed>0.&&density>0.&&std::isfinite(speed*speed*density));
    out.imbue(std::locale::classic());
    out<<std::setprecision(std::numeric_limits<double>::max_digits10)
       <<"<?xml version=\"1.0\"?>\n<VTKFile type=\"UnstructuredGrid\" version=\"0.1\" byte_order=\"LittleEndian\">\n"
       <<"<UnstructuredGrid><Piece NumberOfPoints=\""<<mesh.nodes_mm.size()<<"\" NumberOfCells=\""
       <<mesh.cells.size()<<"\">\n<Points><DataArray type=\"Float64\" Name=\"Position_mm\" NumberOfComponents=\"3\" format=\"ascii\">\n";
    for(auto p:mesh.nodes_mm)out<<p.x<<' '<<p.y<<' '<<p.z<<'\n';
    out<<"</DataArray></Points>\n<Cells><DataArray type=\"Int32\" Name=\"connectivity\" format=\"ascii\">\n";
    for(auto t:mesh.cells)out<<t[0]<<' '<<t[1]<<' '<<t[2]<<' '<<t[3]<<'\n';
    out<<"</DataArray><DataArray type=\"Int32\" Name=\"offsets\" format=\"ascii\">\n";
    for(std::size_t i=1;i<=mesh.cells.size();++i)out<<4*i<<' ';
    out<<"\n</DataArray><DataArray type=\"UInt8\" Name=\"types\" format=\"ascii\">\n";
    for(std::size_t i=0;i<mesh.cells.size();++i)out<<"10 ";
    out<<"\n</DataArray></Cells>\n<CellData Scalars=\"Speed_m_s\" Vectors=\"Velocity_m_s\">\n"
       <<"<DataArray type=\"Float64\" Name=\"Velocity_m_s\" NumberOfComponents=\"3\" format=\"ascii\">\n";
    for(auto v:field.velocity)out<<speed*v.x<<' '<<speed*v.y<<' '<<speed*v.z<<'\n';
    out<<"</DataArray><DataArray type=\"Float64\" Name=\"Speed_m_s\" format=\"ascii\">\n";
    for(auto v:field.velocity)out<<speed*norm(v)<<'\n';
    out<<"</DataArray><DataArray type=\"Float64\" Name=\"RelativePressure_Pa\" format=\"ascii\">\n";
    for(auto v:field.velocity)out<<relative_pressure(v,speed,density)<<'\n';
    out<<"</DataArray><DataArray type=\"Float64\" Name=\"Cp\" format=\"ascii\">\n";
    for(auto v:field.velocity)out<<1.-dot(v,v)<<'\n';
    out<<"</DataArray></CellData>\n</Piece></UnstructuredGrid></VTKFile>\n";
    if(!out)throw std::runtime_error("VTU write failed");
}
} // namespace zima::flow
