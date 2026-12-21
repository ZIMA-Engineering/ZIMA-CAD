#include "airfoil_fem.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zima::app {
namespace {
using kernel::Vec3;
using Index=std::uint32_t;
using Triangle=std::array<Index,3>;

struct Column {
    Index center;
    unsigned count;
    Index at(unsigned j,bool upper) const {return upper?center+j:center-j;}
};

// Triangulate outwards from the mean line on each side. The two halves
// share the mean line and the collapsed sharp ends. Mirrored connectivity
// keeps a symmetric pressure case symmetric even on the coarsest grid.
struct Section {
    std::vector<Vec3> nodes;
    std::vector<Column> columns;
    std::vector<Triangle> triangles;

    Section(const std::vector<flow::SkinLoad>& loads,unsigned half_layers) {
        const auto n=loads.size()/2;
        double thick=0.;
        for(std::size_t i=1;i<n;++i)
            thick=std::max(thick,loads[n-i].y0-loads[n+i].y0);
        if(!(thick>0.))throw std::invalid_argument("Invalid airfoil section");
        columns.push_back({0,0});
        nodes.push_back({0.,0.,0.});
        for(std::size_t i=1;i<n;++i) {
            const auto& lo=loads[n+i];
            const auto& hi=loads[n-i];
            const auto count=std::max(1u,unsigned(std::lround(half_layers*(hi.y0-lo.y0)/thick)));
            columns.push_back({Index(nodes.size())+count,count});
            for(unsigned j=0;j<=2*count;++j)
                nodes.push_back({lo.x0*1000.,std::lerp(lo.y0,hi.y0,double(j)/(2*count))*1000.,0.});
        }
        columns.push_back({Index(nodes.size()),0});
        nodes.push_back({loads.front().x0*1000.,0.,0.});
        for(std::size_t i=0;i<n;++i)for(bool upper:{false,true}) {
            const auto a=columns[i],b=columns[i+1];
            unsigned j=0,k=0;
            while(j<a.count||k<b.count) {
                const auto p=a.at(j,upper),q=b.at(k,upper);
                // The diagonal is identical for both halves. Within each
                // column, number corners from centre out for the prism split.
                if(k==b.count||(j<a.count&&(j+1)*b.count<(k+1)*a.count))
                    triangles.push_back({p,a.at(++j,upper),q});
                else triangles.push_back({p,q,b.at(++k,upper)});
            }
        }
    }
};

void accumulate(Vec3& f,Vec3& m,Vec3 point_mm,Vec3 load) {
    f.x+=load.x;f.y+=load.y;f.z+=load.z;
    m.x+=(point_mm.y*load.z-point_mm.z*load.y)*.001;
    m.y+=(point_mm.z*load.x-point_mm.x*load.z)*.001;
    m.z+=(point_mm.x*load.y-point_mm.y*load.x)*.001;
}
double norm(Vec3 v){return std::hypot(v.x,v.y,v.z);}
double imbalance(Vec3 a,Vec3 b){return norm({a.x+b.x,a.y+b.y,a.z+b.z});}
} // namespace

AirfoilFemResult solve_airfoil_fem(const flow::AirfoilResult& flow,double density,double speed,
        double span_mm,FemElasticMaterial material,unsigned steps,unsigned half_layers,const FemProgressCallback& report) {
    if(!(span_mm>0.&&std::isfinite(span_mm))||steps<1||steps>64||half_layers<1||half_layers>6)
        throw std::invalid_argument("Invalid airfoil mesh controls");
    const auto loads=flow.skin_loads(density,speed);
    const Section section(loads,half_layers);
    const auto stride=Index(section.nodes.size());
    const auto n=loads.size()/2;
    AirfoilFemResult result;
    result.nodes_per_section=stride;
    FemVolumeMesh mesh;
    document::FemDefinition def;
    mesh.order=def.mesh.order=document::FemElementOrder::Linear;
    auto& vertices=mesh.surface.vertices;
    vertices.reserve((steps+1)*stride);
    mesh.tetrahedra.reserve(section.triangles.size()*3*steps);
    for(unsigned k=0;k<=steps;++k) {
        for(auto p:section.nodes) {
            p.z=span_mm*k/steps;
            vertices.push_back(p);
        }
        if(!k)continue;
        // Split every prism by the same diagonal on shared faces. Enforce
        // positive signed volumes for downstream tetrahedral mesh readers.
        for(auto [i,j,l]:section.triangles) {
            const auto& p=vertices[i];const auto& q=vertices[j];const auto& r=vertices[l];
            const bool flip=(q.x-p.x)*(r.y-p.y)<(q.y-p.y)*(r.x-p.x);
            const auto a=(k-1)*stride+i,b=(k-1)*stride+j,c=(k-1)*stride+l;
            const auto tet=[&](Index x,Index y,Index z,Index w) {
                if(flip)std::swap(y,z);
                mesh.tetrahedra.push_back({x,y,z,w});
            };
            tet(a,b,c,c+stride);
            tet(a,b,c+stride,b+stride);
            tet(a,a+stride,b+stride,c+stride);
        }
    }
    document::FemCondition root;
    root.id="root";
    root.region=document::FemRegionKind::Surface;
    root.placement.reference_valid=true;
    auto& clamp=mesh.condition_regions[root.id];
    clamp.kind=root.region;
    for(Index i=0;i<stride;++i)clamp.nodes.push_back(i);
    def.conditions.push_back(root);

    result.loads_N.resize(vertices.size());
    double scale=0.;
    const double span=span_mm*.001;
    for(std::size_t i=0;i<loads.size();++i) {
        const auto& load=loads[i];
        document::FemCondition p;
        p.id="panel-"+std::to_string(i);
        p.kind=document::FemConditionKind::Pressure;
        p.region=document::FemRegionKind::Surface;
        p.placement.reference_valid=true;
        p.pressure_MPa=std::abs(load.pressure_pa)*1.e-6;
        p.pressure_reversed=load.pressure_pa<0.;
        auto& skin=mesh.condition_regions[p.id];
        skin.kind=p.region;
        const auto col=i<n?n-1-i:i-n;
        const auto left=section.columns[col],right=section.columns[col+1];
        const Vec3 f{span*load.fx_n_m,span*load.fy_n_m,0.};
        scale+=norm(f);
        result.force_N.x+=f.x;result.force_N.y+=f.y;
        result.moment_Nm.z+=span*load.mz_nm_m;
        // Every strip has 2*steps equal triangles. Record the equivalent
        // linear nodal forces separately from the solver's normal integration.
        const auto face=[&](Index a,Index b,Index c) {
            skin.elements.push_back({a,b,c});
            for(auto id:{a,b,c}) {
                result.loads_N[id].x+=f.x/(6.*steps);
                result.loads_N[id].y+=f.y/(6.*steps);
            }
        };
        for(unsigned k=0;k<steps;++k) {
            const auto a=k*stride+left.at(left.count,i<n),b=k*stride+right.at(right.count,i<n);
            face(a,b,b+stride);
            face(a,a+stride,b+stride);
        }
        def.conditions.push_back(std::move(p));
    }
    result.moment_Nm.x=-.5*span*result.force_N.y;
    result.moment_Nm.y= .5*span*result.force_N.x;
    result.solution=solve_fem_linear_statics(mesh,def,material,report);
    for(std::size_t i=0;i<stride;++i)
        accumulate(result.reaction_N,result.reaction_moment_Nm,vertices[i],result.solution.reaction[i]);
    const double tolerance=1.e-6*scale;
    const auto force_error=imbalance(result.reaction_N,result.force_N);
    const auto moment_error=imbalance(result.reaction_moment_Nm,result.moment_Nm);
    if(!(force_error<=tolerance&&moment_error<=tolerance*std::max(span,loads.front().x0)))
        throw std::runtime_error("Airfoil equilibrium check failed");
    result.nodes_mm=std::move(vertices);
    result.tetrahedra=std::move(mesh.tetrahedra);
    return result;
}
} // namespace zima::app
