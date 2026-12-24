#include "fem_mesh_domains.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace zima::app {
namespace {
[[noreturn]] void invalid(){throw std::runtime_error("The FEM generator returned an invalid mesh.");}
using Face=std::array<std::uint32_t,3>;
using Edge=std::array<std::uint32_t,2>;
using kernel::Vec3;
Vec3 delta(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
double scalar(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 normal_of(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double magnitude(Vec3 a){return std::sqrt(scalar(a,a));}
struct ContactPatch {
    assembly::WeldStrip strip;
    Vec3 normal;
    double length,width,area,covered{};
    explicit ContactPatch(const assembly::WeldStrip& value):strip(value),
            normal(normal_of(value.along,value.across)),length(magnitude(value.along)),
            width(magnitude(value.across)),area(magnitude(normal)) {
        if(!std::isfinite(area)||area<=0||std::abs(scalar(value.along,value.across))>1e-8*area)invalid();
    }
    // Both strip vectors have physical length. Scale dot products so the
    // tolerance stays in mm, even for long, narrow welds.
    bool contains(Vec3 p)const {
        constexpr double tolerance=1e-7;
        const auto d=delta(p,strip.start);
        const double s=scalar(d,strip.along)/length,t=scalar(d,strip.across)/width;
        return std::abs(scalar(d,normal))<=tolerance*area&&s>=-tolerance&&s<=length+tolerance&&
            t>=-tolerance&&t<=width+tolerance;
    }
};
template<class T>T ordered(T key){std::ranges::sort(key);return key;}
struct Hash {
    template<std::size_t N>std::size_t operator()(const std::array<std::uint32_t,N>& key)const {
        std::size_t value=0;for(auto item:key)value^=std::hash<std::uint32_t>{}(item)+0x9e3779b9+(value<<6)+(value>>2);return value;
    }
};
struct FaceOwners {std::array<std::size_t,2> cells{};unsigned count{};};
constexpr unsigned edges[6][2]={{0,1},{1,2},{2,0},{0,3},{2,3},{1,3}};
Face face(const std::array<std::uint32_t,10>& cell,unsigned opposite) {
    Face result{};unsigned j=0;for(unsigned i=0;i<4;++i)if(i!=opposite)result[j++]=cell[i];return result;
}
std::uint32_t midpoint(const std::array<std::uint32_t,10>& cell,std::uint32_t a,std::uint32_t b) {
    for(unsigned i=0;i<6;++i)if(std::minmax(a,b)==std::minmax(cell[edges[i][0]],cell[edges[i][1]]))return cell[4+i];
    invalid();
}
std::array<std::uint32_t,6> surface_element(const std::array<std::uint32_t,10>& cell,Face corners,bool quadratic) {
    std::array<std::uint32_t,6> result{corners[0],corners[1],corners[2]};
    if(quadratic)for(unsigned i=0;i<3;++i)result[3+i]=midpoint(cell,corners[i],corners[(i+1)%3]);
    return result;
}
}

FemVolumeMesh partition_fem_mesh_domains(const FemVolumeMesh& mesh,const FemMeshDomains& domains) {
    if(mesh.tetrahedra.empty()||domains.element_regions.size()!=mesh.tetrahedra.size()||domains.region_bodies.empty())invalid();
    const bool quadratic=mesh.order==document::FemElementOrder::Quadratic;
    if(!quadratic&&mesh.order!=document::FemElementOrder::Linear)invalid();
    const unsigned cell_size=quadratic?10:4,face_size=quadratic?6:3;
    std::unordered_map<Face,FaceOwners,Hash> faces;
    faces.reserve(mesh.tetrahedra.size()*2);
    std::unordered_map<Edge,std::vector<std::size_t>,Hash> requested_edges;
    for(const auto& [id,region]:mesh.condition_regions)if(region.kind==document::FemRegionKind::Curve)
        for(const auto& element:region.elements)requested_edges.try_emplace(ordered(Edge{element[0],element[1]}));
    struct Copy {std::uint32_t original;std::size_t parent;};
    std::vector<Copy> copies;
    std::vector<std::unordered_map<std::uint32_t,std::size_t>> region_nodes(domains.region_bodies.size());
    const auto index_faces=[&](const auto& cells) {
        faces.clear();
        for(std::size_t i=0;i<cells.size();++i)for(unsigned opposite=0;opposite<4;++opposite) {
            auto& owners=faces[ordered(face(cells[i],opposite))];
            if(owners.count==2)invalid();owners.cells[owners.count++]=i;
        }
    };
    index_faces(mesh.tetrahedra);
    for(std::size_t i=0;i<mesh.tetrahedra.size();++i) {
        const auto region=domains.element_regions[i];if(region>=region_nodes.size())invalid();
        const auto& cell=mesh.tetrahedra[i];
        for(unsigned j=0;j<cell_size;++j) {
            const auto node=cell[j];if(node>=mesh.surface.vertices.size())invalid();
            if(!region_nodes[region].contains(node)) {
                region_nodes[region].emplace(node,copies.size());copies.push_back({node,copies.size()});
            }
        }
        for(const auto& edge:edges)if(auto found=requested_edges.find(ordered(Edge{cell[edge[0]],cell[edge[1]]}));found!=requested_edges.end()) {
            auto& regions=found->second;
            if(std::ranges::find(regions,region)==regions.end())regions.push_back(region);
        }
    }
    const auto root=[&](std::size_t index) {
        auto current=index;while(copies[current].parent!=current)current=copies[current].parent;
        while(copies[index].parent!=index){const auto parent=copies[index].parent;copies[index].parent=current;index=parent;}
        return current;
    };
    const auto join=[&](std::size_t a,std::size_t b) {
        a=root(a);b=root(b);if(a!=b)copies[std::max(a,b)].parent=std::min(a,b);
    };
    std::map<std::array<std::size_t,2>,bool> bonds;
    for(auto pair:domains.bonded_bodies) {
        pair=ordered(pair);
        if(pair[0]==pair[1]||std::ranges::find(domains.region_bodies,pair[0])==domains.region_bodies.end()||
                std::ranges::find(domains.region_bodies,pair[1])==domains.region_bodies.end()||!bonds.emplace(pair,false).second)invalid();
    }
    std::map<std::array<std::size_t,2>,std::vector<ContactPatch>> contacts;
    for(const auto& weld:domains.weld_interfaces) {
        const auto pair=ordered(std::array{weld.support,weld.deposit});
        if(weld.support==weld.deposit||bonds.contains(pair))invalid();
        contacts[pair].emplace_back(weld.strip);
    }
    std::size_t connected_spot_faces=0;
    std::vector<std::pair<Face,std::array<std::size_t,2>>> joined;
    for(const auto& [key,owners]:faces)if(owners.count==2) {
        const auto a=domains.element_regions[owners.cells[0]],b=domains.element_regions[owners.cells[1]];
        if(a==b)continue;
        const auto pair=ordered(std::array{domains.region_bodies[a],domains.region_bodies[b]});
        const bool local=domains.local_material&&
            (*domains.local_material==pair[0]||*domains.local_material==pair[1]);
        const auto bond=bonds.find(pair);
        const auto contact=contacts.find(pair);
        const auto spot=domains.spot_faces.find(key);
        if(spot!=domains.spot_faces.end()) {
            if(ordered(spot->second)!=pair||pair[0]==pair[1]||bond!=bonds.end()||contact!=contacts.end())invalid();
            ++connected_spot_faces;
        }else if(!local&&bond==bonds.end()&&contact==contacts.end())continue;
        const auto first=surface_element(mesh.tetrahedra[owners.cells[0]],key,quadratic);
        const auto second=surface_element(mesh.tetrahedra[owners.cells[1]],key,quadratic);
        if(first!=second)invalid();
        if(contact!=contacts.end()) {
            const auto& points=mesh.surface.vertices;
            auto& patches=contact->second;
            const auto patch=std::ranges::find_if(patches,[&](const auto& candidate){
                for(unsigned i=0;i<face_size;++i)if(!candidate.contains(points[first[i]]))return false;
                return true;
            });
            if(patch==patches.end())continue;
            const auto p=points[first[0]];
            patch->covered+=.5*magnitude(normal_of(delta(points[first[1]],p),delta(points[first[2]],p)));
        }
        for(unsigned i=0;i<face_size;++i)join(region_nodes[a].at(first[i]),region_nodes[b].at(first[i]));
        if(bond!=bonds.end())bond->second=true;
        else if(!local)joined.emplace_back(key,owners.cells);
    }
    if(connected_spot_faces!=domains.spot_faces.size())
        throw std::runtime_error("The FEM mesh does not cover both contact faces of every weld segment.");
    for(const auto& [pair,patches]:contacts)for(const auto& patch:patches)
        if(!(patch.covered>0)||std::abs(patch.covered-patch.area)>1e-7*patch.area)
            throw std::runtime_error("The FEM mesh does not cover both contact faces of every weld segment.");
    for(const auto& [pair,found]:bonds)if(!found)
        throw std::runtime_error("The bonded FEM Bodies have no common surface.");
    FemVolumeMesh result;result.order=mesh.order;result.tetrahedra=mesh.tetrahedra;
    std::vector<std::uint32_t> final_nodes(copies.size(),std::numeric_limits<std::uint32_t>::max());
    for(std::size_t i=0;i<copies.size();++i) {
        const auto parent=root(i);
        if(final_nodes[parent]==std::numeric_limits<std::uint32_t>::max()) {
            if(result.surface.vertices.size()>=std::numeric_limits<std::uint32_t>::max())invalid();
            final_nodes[parent]=static_cast<std::uint32_t>(result.surface.vertices.size());
            result.surface.vertices.push_back(mesh.surface.vertices[copies[parent].original]);
        }
        final_nodes[i]=final_nodes[parent];
    }
    const auto node=[&](std::size_t region,std::uint32_t original) {
        const auto found=region_nodes[region].find(original);if(found==region_nodes[region].end())invalid();
        return final_nodes[root(found->second)];
    };
    for(std::size_t i=0;i<result.tetrahedra.size();++i)for(unsigned j=0;j<cell_size;++j)
        result.tetrahedra[i][j]=node(domains.element_regions[i],mesh.tetrahedra[i][j]);
    std::ranges::sort(joined);
    for(const auto& [original,cells]:joined) {
        const auto region=domains.element_regions[cells[0]];
        const Face corners{node(region,original[0]),node(region,original[1]),node(region,original[2])};
        const auto e=surface_element(result.tetrahedra[cells[0]],corners,quadratic);
        if(quadratic) {
            for(const auto& f:{Face{e[0],e[3],e[5]},Face{e[3],e[1],e[4]},Face{e[5],e[4],e[2]},Face{e[3],e[4],e[5]}})
                result.weld_faces.push_back({f,cells});
        }else result.weld_faces.push_back({corners,cells});
    }
    for(const auto& [id,raw]:mesh.condition_regions) {
        const auto targets=domains.condition_bodies.find(id);
        if(targets==domains.condition_bodies.end()||targets->second.empty())invalid();
        const auto selected=[&](std::size_t region) {
            return std::ranges::find(targets->second,domains.region_bodies[region])!=targets->second.end();
        };
        FemMeshConditionRegion group{raw.kind,{},{},raw.cylinder};
        const unsigned size=raw.kind==document::FemRegionKind::Point?1:raw.kind==document::FemRegionKind::Curve?(quadratic?3:2):face_size;
        for(const auto& element:raw.elements) {
            std::map<std::size_t,std::size_t> supports;
            if(raw.kind==document::FemRegionKind::Surface) {
                const auto found=faces.find(ordered(Face{element[0],element[1],element[2]}));
                if(found==faces.end())invalid();
                for(unsigned i=0;i<found->second.count;++i) {
                    const auto cell=found->second.cells[i],region=domains.element_regions[cell];
                    if(selected(region)) {
                        const auto [it,inserted]=supports.try_emplace(region,cell);
                        // Internal partitions in one original solid have no
                        // unique material-side normal. Planar authored loads
                        // retain their explicit normal; ordinary pressure
                        // must fail the solver's owner validation.
                        if(!inserted&&it->second!=cell)it->second=std::numeric_limits<std::size_t>::max();
                    }
                }
            } else if(raw.kind==document::FemRegionKind::Curve) {
                const auto found=requested_edges.find(ordered(Edge{element[0],element[1]}));if(found==requested_edges.end())invalid();
                for(auto region:found->second)if(selected(region))supports.try_emplace(region,0);
            } else if(raw.kind==document::FemRegionKind::Point) {
                for(std::size_t region=0;region<region_nodes.size();++region)
                    if(selected(region)&&region_nodes[region].contains(element[0]))supports.try_emplace(region,0);
            } else invalid();
            if(supports.empty())throw std::runtime_error("The condition geometry is unavailable on the FEM source.");
            for(const auto& [region,owner]:supports) {
                std::array<std::uint32_t,6> remapped{};
                for(unsigned i=0;i<size;++i){remapped[i]=node(region,element[i]);group.nodes.push_back(remapped[i]);}
                group.elements.push_back(remapped);
                if(raw.kind==document::FemRegionKind::Surface)group.surface_owners.push_back(owner);
            }
        }
        if(group.elements.empty())throw std::runtime_error("The condition geometry is unavailable on the FEM source.");
        std::ranges::sort(group.nodes);group.nodes.erase(std::unique(group.nodes.begin(),group.nodes.end()),group.nodes.end());
        result.condition_regions.emplace(id,std::move(group));
    }
    index_faces(result.tetrahedra);
    std::set<Edge> drawn_edges;
    // Iterate cells and local faces, not a hash table, for deterministic display.
    for(std::size_t owner=0;owner<result.tetrahedra.size();++owner)for(unsigned opposite=0;opposite<4;++opposite) {
        const auto& cell=result.tetrahedra[owner];auto corners=face(cell,opposite);
        if(faces.at(ordered(corners)).count!=1)continue;
        const auto p=result.surface.vertices[corners[0]],q=result.surface.vertices[corners[1]],r=result.surface.vertices[corners[2]],s=result.surface.vertices[cell[opposite]];
        const kernel::Vec3 a{q.x-p.x,q.y-p.y,q.z-p.z},b{r.x-p.x,r.y-p.y,r.z-p.z};
        const kernel::Vec3 normal{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        const double direction=normal.x*(s.x-p.x)+normal.y*(s.y-p.y)+normal.z*(s.z-p.z);
        if(!std::isfinite(direction)||direction==0)invalid();
        if(direction>0)std::swap(corners[1],corners[2]);
        const auto e=surface_element(cell,corners,quadratic);
        if(quadratic)result.surface.triangles.insert(result.surface.triangles.end(),{e[0],e[3],e[5],e[3],e[1],e[4],e[5],e[4],e[2],e[3],e[4],e[5]});
        else result.surface.triangles.insert(result.surface.triangles.end(),corners.begin(),corners.end());
        result.surface_elements.insert(result.surface_elements.end(),quadratic?4:1,owner);
        for(unsigned i=0;i<3;++i)if(drawn_edges.insert(ordered(Edge{e[i],e[(i+1)%3]})).second) {
            kernel::ViewerEdge edge;edge.points.push_back(result.surface.vertices[e[i]]);
            if(quadratic)edge.points.push_back(result.surface.vertices[e[3+i]]);
            edge.points.push_back(result.surface.vertices[e[(i+1)%3]]);result.surface.edges.push_back(std::move(edge));
        }
    }
    if(result.surface.triangles.empty())invalid();
    return result;
}
}
