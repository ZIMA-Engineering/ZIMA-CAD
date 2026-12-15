#pragma once
#include <zima/drawing/drawing_document.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <limits>
#include <numbers>
#include <numeric>
#include <set>
#include <string_view>
#include <tuple>
#include "cylinder_measurement.hpp"
#include "face_records.hpp"
#include "projection_profiles.hpp"

namespace zima::drawing::detail {
// All projection consumes persisted display triangles/curves. No kernel calls
// and no triangle index is promoted to a persistent topology identity.
// Adjacent inward directions are opposite at a smooth surface transition.
// Incomplete or degenerate metadata is deliberately treated as a normal edge.
inline bool tangent_boundary(const zima::kernel::ViewerEdge& edge) {
    const auto& sides=edge.edge_treatment_side_directions;
    if(sides.size()!=2 || edge.points.size()<2 || sides[0].size()!=edge.points.size() || sides[1].size()!=edge.points.size())return false;
    for(std::size_t i=0;i<edge.points.size();++i) {
        const auto& a=sides[0][i];const auto& b=sides[1][i];
        const double aa=a.x*a.x+a.y*a.y+a.z*a.z,bb=b.x*b.x+b.y*b.y+b.z*b.z;
        const double dot=a.x*b.x+a.y*b.y+a.z*b.z;
        if(!(aa>1e-20 && bb>1e-20) || !std::isfinite(dot) || dot/std::sqrt(aa*bb)>-1.0+1e-8)return false;
    }
    return true;
}
inline bool coplanar_sheet_attachment(const zima::kernel::ViewerEdge& edge) {
    using namespace zima::kernel;
    const auto& sides=edge.edge_treatment_side_references;
    return sides.size()==2&&sheet_edge_role(edge)==SheetEdgeRole::Junction&&
        !sides[0].sheet_owner.empty()&&!sides[1].sheet_owner.empty()&&
        sides[0].sheet_owner!=sides[1].sheet_owner&&
        sides[0].surface&&sides[1].surface&&
        sides[0].surface->kind==SurfaceGeometry::Kind::Plane&&
        sides[1].surface->kind==SurfaceGeometry::Kind::Plane&&tangent_boundary(edge);
}
struct ProjectionVertex { Point2 p; double z; };
// Certify a single facing side over the whole bounded torus patch. Thin curved
// fillets can have folded display facets even though their exact normals never
// cross the view horizon. Such folds are not physical silhouette edges. A bound
// containing zero requires local surface-normal evaluation instead.
inline int torus_patch_facing(const zima::kernel::SurfaceGeometry& s,zima::kernel::Vec3 depth) {
    using namespace zima::kernel;
    if(s.kind!=SurfaceGeometry::Kind::Torus||!(s.radius>s.minor_radius&&s.minor_radius>0)||
       !std::isfinite(s.u_min)||!std::isfinite(s.u_max)||!std::isfinite(s.v_min)||!std::isfinite(s.v_max)||
       !(s.u_max>s.u_min&&s.v_max>s.v_min))return 0;
    const auto axis=dimension_unit(s.axis),radial=dimension_unit(s.radial);
    if(dimension_dot(axis,axis)<.99||dimension_dot(radial,radial)<.99||std::abs(dimension_dot(axis,radial))>1e-10)return 0;
    const Vec3 lateral{axis.y*radial.z-axis.z*radial.y,axis.z*radial.x-axis.x*radial.z,axis.x*radial.y-axis.y*radial.x};
    const auto range=[](double a,double b,double low,double high) {
        const double amplitude=std::hypot(a,b),period=2*std::numbers::pi;
        if(high-low>=period)return std::pair{-amplitude,amplitude};
        // Reduce the phase before testing the extrema, including wrapped bounds.
        const double begin=std::remainder(low-std::atan2(b,a),period),end=begin+(high-low);
        double lo=amplitude*std::min(std::cos(begin),std::cos(end)),hi=amplitude*std::max(std::cos(begin),std::cos(end));
        for(int k=-2;k<=3;++k)if(const double t=k*std::numbers::pi;t>=begin&&t<=end) {
            const double value=k%2?-amplitude:amplitude;lo=std::min(lo,value);hi=std::max(hi,value);
        }
        return std::pair{lo,hi};
    };
    const auto u=range(dimension_dot(radial,depth),dimension_dot(lateral,depth),s.u_min,s.u_max);
    const auto c=range(1,0,s.v_min,s.v_max),v=range(0,dimension_dot(axis,depth),s.v_min,s.v_max);
    const std::array products{u.first*c.first,u.first*c.second,u.second*c.first,u.second*c.second};
    const double low=*std::ranges::min_element(products)+v.first,high=*std::ranges::max_element(products)+v.second;
    const int facing=low>1e-10?1:high< -1e-10?-1:0;
    return s.reversed?-facing:facing;
}
inline std::optional<bool> torus_triangle_facing(const zima::kernel::SurfaceGeometry& s,
        const std::array<zima::kernel::Vec3,3>& points,zima::kernel::Vec3 depth) {
    using namespace zima::kernel;
    const auto axis=dimension_unit(s.axis),radial=dimension_unit(s.radial),lateral=dimension_cross(axis,radial);
    if(!(s.radius>s.minor_radius&&s.minor_radius>0)||dimension_dot(lateral,lateral)<.99)return {};
    std::array<double,3> u{},v{};
    for(unsigned i=0;i<3;++i) {
        const auto delta=dimension_sub(points[i],s.origin);
        const double x=dimension_dot(delta,radial),y=dimension_dot(delta,lateral),z=dimension_dot(delta,axis);
        const double radius=std::hypot(x,y);
        if(std::abs(std::hypot(radius-s.radius,z)-s.minor_radius)>1e-7*std::max(1.,s.radius))return {};
        u[i]=std::atan2(y,x);v[i]=std::atan2(z,radius-s.radius);
        if(i){u[i]=u[0]+std::remainder(u[i]-u[0],2*std::numbers::pi);v[i]=v[0]+std::remainder(v[i]-v[0],2*std::numbers::pi);}
    }
    if(*std::ranges::max_element(u)-*std::ranges::min_element(u)>=std::numbers::pi||
       *std::ranges::max_element(v)-*std::ranges::min_element(v)>=std::numbers::pi)return {};
    // Evaluate the source surface at the UV centroid. A 3D chord centroid can
    // lie far outside a tiny fillet relative to its radius, reversing its normal.
    const double uc=(u[0]+u[1]+u[2])/3,vc=(v[0]+v[1]+v[2])/3;
    const double facing=(dimension_dot(radial,depth)*std::cos(uc)+dimension_dot(lateral,depth)*std::sin(uc))*std::cos(vc)+dimension_dot(axis,depth)*std::sin(vc);
    return s.reversed?facing<0:facing>0;
}
// Local to one immutable viewer packet. Camera profiles add curves, but do
// not change triangle connectivity, vertex positions or occurrence identity.
// Rank quantized endpoints and scopes in the same order as the boundary map.
// Faces, camera-facing tests and suppression stay private to each projection.
struct ProjectionAdjacency {
    ProjectionProfiles profiles;
    std::once_flag prepared;
    std::vector<std::size_t> by_side;
    std::size_t count{};

    template<class VertexKey,class Scope>
    void prepare(const kernel::ViewerMesh& mesh,VertexKey key,Scope scope) {
        std::call_once(prepared,[&] {
            using Position=decltype(key(kernel::Vec3{}));
            using Owner=decltype(scope(nullptr));
            std::vector<std::size_t> ranks(mesh.vertices.size());
            {
                std::vector<std::pair<Position,std::size_t>> positions;
                positions.reserve(ranks.size());
                for(std::size_t i=0;i<ranks.size();++i)positions.emplace_back(key(mesh.vertices[i]),i);
                std::sort(positions.begin(),positions.end());
                std::size_t rank=0;
                for(std::size_t i=0;i<positions.size();++i) {
                    if(i&&positions[i-1].first!=positions[i].first)++rank;
                    ranks[positions[i].second]=rank;
                }
            }
            const auto& refs=mesh.triangle_references;
            std::map<Owner,std::size_t> scopes;
            scopes.emplace(scope(nullptr),0);
            for(const kernel::FaceReference& face:face_records(refs))scopes.try_emplace(scope(&face));
            std::size_t next=0;
            for(auto& row:scopes)row.second=next++;

            struct Side {std::array<std::size_t,3> key;std::size_t index;};
            std::vector<Side> sides;
            const auto& indices=mesh.triangles;
            sides.reserve(indices.size());
            for(std::size_t i=0;i+2<indices.size();i+=3) {
                if(indices[i]>=ranks.size()||indices[i+1]>=ranks.size()||indices[i+2]>=ranks.size())continue;
                const auto group=scopes.at(scope(i/3<refs.size()?&refs[i/3]:nullptr));
                for(unsigned side=0;side<3;++side) {
                    auto a=ranks[indices[i+side]],b=ranks[indices[i+(side+1)%3]];
                    if(b<a)std::swap(a,b);
                    sides.push_back({{a,b,group},i+side});
                }
            }
            std::sort(sides.begin(),sides.end(),[](const Side& a,const Side& b){return a.key<b.key;});
            by_side.resize(indices.size());
            count=0;
            for(std::size_t i=0;i<sides.size();++i) {
                if(!i||sides[i-1].key!=sides[i].key)++count;
                const auto side=sides[i].index;
                const auto end=side%3==2?side-2:side+1;
                // Retain original direction when the quantized positions coincide.
                by_side[side]=2*(count-1)+(ranks[indices[end]]<ranks[indices[side]]);
            }
        });
    }
};
inline std::vector<ProjectedEdge> project_drawing_edges(
    const zima::kernel::ViewerMesh& mesh,const ProjectionCamera& camera,bool silhouettes=true,bool section_caps=false,bool interactive=false,
        ProjectionAdjacency* adjacency=nullptr) {
    const auto project=[&](const zima::kernel::Vec3& p) {
        const auto dot=[&](const auto& d){return p.x*d.x+p.y*d.y+p.z*d.z;};
        return ProjectionVertex{{dot(camera.horizontal),dot(camera.vertical)},dot(camera.depth)};
    };
    std::vector<ProjectionVertex> vertices;vertices.reserve(mesh.vertices.size());
    double extent=1;
    if(!mesh.vertices.empty()) {
        auto low=mesh.vertices.front(),high=low;
        for(const auto& p:mesh.vertices) {
            vertices.push_back(project(p));
            low.x=std::min(low.x,p.x);low.y=std::min(low.y,p.y);low.z=std::min(low.z,p.z);
            high.x=std::max(high.x,p.x);high.y=std::max(high.y,p.y);high.z=std::max(high.z,p.z);
        }
        extent=std::max({extent,high.x-low.x,high.y-low.y,high.z-low.z});
    }
    const double epsilon=1e-8*extent;
    double coordinate_scale=extent;
    for(const auto& p:vertices)coordinate_scale=std::max({coordinate_scale,std::abs(p.p.x),std::abs(p.p.y)});
    const double roundoff=64*std::numeric_limits<double>::epsilon()*coordinate_scale;
    const auto& source_edges=mesh.edges.empty()?mesh.original_references.edges:mesh.edges;
    std::vector<const zima::kernel::ViewerEdge*> sheet_attachments;
    for(const auto& edge:source_edges)if(coplanar_sheet_attachment(edge)&&edge.points.size()==2)
        sheet_attachments.push_back(&edge);
    const auto is_thread=[](const auto& ref){return ref.semantic_key.starts_with("thread:boundary:")||ref.semantic_key.starts_with("thread:wire:");};
    const auto thread_cylinder_boundary=[](const auto& ref) {
        return ref.semantic_key.starts_with("thread:boundary:root:")||
            ref.semantic_key.starts_with("thread:boundary:nominal:");
    };
    // These indexes live only for this call. The immutable input mesh owns all
    // referenced strings, so millions of triangle-adjacency visits need not
    // allocate another copy of their complete occurrence paths.
    using Owner=std::pair<std::string_view,std::string_view>;
    const auto owner=[](const auto& ref){return Owner{ref.owner_id,ref.instance_path.get()};};
    // Saved display meshes keep analytic surfaces in original references rather
    // than duplicating them on each result triangle and adjacent edge face.
    using FaceKey=std::tuple<std::string_view,std::string_view,std::string_view>;
    const auto face_key=[](const auto& ref){return FaceKey{ref.owner_id,ref.semantic_key,ref.instance_path.get()};};
    std::map<FaceKey,std::vector<const zima::kernel::ViewerEdge*>> diameter_supports;
    for(const auto& edge:mesh.original_references.edges)if(edge.reference.semantic_key.starts_with(cylinder_diameter_prefix))
        for(const auto& face:edge.edge_treatment_side_references)diameter_supports[face_key(face)].push_back(&edge);
    std::set<FaceKey> profile_surfaces;
    for(const auto& edge:source_edges)if(edge.reference.semantic_key.starts_with("drawing-contour:"))
        for(const auto& face:edge.edge_treatment_side_references)profile_surfaces.insert(face_key(face));
    std::map<FaceKey,const zima::kernel::SurfaceGeometry*> surfaces;
    const auto original_faces=detail::face_records(mesh.original_references.triangle_references);
    const auto model_faces=detail::face_records(mesh.triangle_references);
    for(const kernel::FaceReference& ref:original_faces)if(ref.surface)surfaces.try_emplace(face_key(ref),&*ref.surface);
    for(const kernel::FaceReference& ref:model_faces)if(ref.surface)surfaces.try_emplace(face_key(ref),&*ref.surface);
    const auto surface_for=[&](const auto& ref)->const zima::kernel::SurfaceGeometry*{
        if(ref.surface)return &*ref.surface;
        const auto found=surfaces.find(face_key(ref));return found==surfaces.end()?nullptr:found->second;
    };
    struct TorusFacing {int sign{};const zima::kernel::SurfaceGeometry* support{};};
    std::map<FaceKey,TorusFacing> torus_facings;
    const auto remember_facing=[&](const auto& ref) {
        const auto* support=ref.contour_surface?ref.contour_surface.get():ref.surface.get();
        if(support&&support->kind==zima::kernel::SurfaceGeometry::Kind::Torus) {
            const auto [it,inserted]=torus_facings.try_emplace(face_key(ref));
            if(inserted)it->second={torus_patch_facing(*support,camera.depth),support};
        }
    };
    for(const kernel::FaceReference& ref:model_faces)remember_facing(ref);
    for(const auto& edge:mesh.edges)for(const auto& ref:edge.edge_treatment_side_references)remember_facing(ref);
    for(const kernel::FaceReference& ref:original_faces)remember_facing(ref);
    for(const auto& edge:mesh.original_references.edges)for(const auto& ref:edge.edge_treatment_side_references)remember_facing(ref);
    struct EndRing {Point2 center;double radius{},depth{};zima::kernel::EdgeReference source;};
    std::vector<EndRing> end_rings;
    std::set<Owner> axial_threads;
    // Recognize only a complete, planar, camera-normal circular boundary from
    // persisted viewer samples. Never infer topology identities or call OCCT.
    for(const auto& edge:source_edges) {
        const auto& semantic=edge.reference.semantic_key;
        if(!thread_cylinder_boundary(edge.reference)||edge.parameter_seam)continue;
        if(edge.points.size()<9)continue;
        const auto a=project(edge.points.front()),b=project(edge.points[edge.points.size()/3]),c=project(edge.points[2*edge.points.size()/3]);
        const auto last=project(edge.points.back());
        if(std::hypot(last.p.x-a.p.x,last.p.y-a.p.y)>epsilon||std::abs(last.z-a.z)>epsilon)continue;
        const double bx=b.p.x-a.p.x,by=b.p.y-a.p.y,cx=c.p.x-a.p.x,cy=c.p.y-a.p.y;
        const double det=2*(bx*cy-by*cx);if(std::abs(det)<epsilon*epsilon)continue;
        const double bb=bx*bx+by*by,cc=cx*cx+cy*cy;
        const Point2 center{a.p.x+(bb*cy-cc*by)/det,a.p.y+(bx*cc-cx*bb)/det};
        const double radius=std::hypot(a.p.x-center.x,a.p.y-center.y);
        if(radius<=epsilon)continue;
        if(!std::ranges::all_of(edge.points,[&](const auto& p){const auto q=project(p);return std::abs(q.z-a.z)<=epsilon&&std::abs(std::hypot(q.p.x-center.x,q.p.y-center.y)-radius)<=epsilon;}))continue;
        axial_threads.insert(owner(edge.reference));
        auto found=std::ranges::find_if(end_rings,[&](const auto& ring){return owner(ring.source)==owner(edge.reference)&&std::hypot(ring.center.x-center.x,ring.center.y-center.y)<=epsilon;});
        if(found==end_rings.end())end_rings.push_back({center,radius,a.z,edge.reference});
        else if(a.z>found->depth)*found={center,radius,a.z,edge.reference};
    }
    const auto& h=camera.horizontal;const auto& v=camera.vertical;const auto& d=camera.depth;
    const double handedness=(h.y*v.z-h.z*v.y)*d.x+(h.z*v.x-h.x*v.z)*d.y+(h.x*v.y-h.y*v.x)*d.z;
    struct Triangle {std::array<ProjectionVertex,3> v;double determinant;double xmin{},xmax{},ymin{},ymax{};const zima::kernel::FaceReference* source{};std::array<unsigned,3> indices;unsigned rim_sides{};std::array<double,3> clip_tolerances{};};
    std::vector<Triangle> triangles;
    using Key=std::tuple<long long,long long,long long>;
    struct Boundary {std::uint32_t first{},last{};bool front{},back{};int count{};bool thread{};bool axial_surface{true},analytic_profile{true};const zima::kernel::FaceReference* face{};bool same_face{true};};
    std::map<std::tuple<Key,Key,Owner>,Boundary> boundaries;
    std::map<std::tuple<FaceKey,Key,Key>,unsigned> face_edge_counts;
    const auto key=[&](const auto& p){return Key{std::llround(p.x/epsilon),std::llround(p.y/epsilon),std::llround(p.z/epsilon)};};
    // Opposite winding at coincident contacts must not join different
    // occurrences. Thread sheets also keep their own owner scope.
    const auto boundary_owner=[](const kernel::FaceReference* ref) -> Owner {
        if(!ref)return {};
        return {ref->semantic_key.starts_with("thread:surface:")?std::string_view(ref->owner_id):std::string_view{},
                ref->instance_path.get()};
    };
    std::vector<Boundary> indexed;
    if(adjacency) {
        adjacency->prepare(mesh,key,boundary_owner);
        indexed.resize(adjacency->count);
    }
    const kernel::FaceReference* previous_face=nullptr;
    auto certified=torus_facings.end();
    bool analytic=false,axial_surface=false;
    for(std::size_t i=0;i+2<mesh.triangles.size();i+=3) {
        const auto ia=mesh.triangles[i],ib=mesh.triangles[i+1],ic=mesh.triangles[i+2];
        if(ia>=vertices.size()||ib>=vertices.size()||ic>=vertices.size())continue;
        const auto& pa=mesh.vertices[ia];const auto& pb=mesh.vertices[ib];const auto& pc=mesh.vertices[ic];
        const double ux=pb.x-pa.x,uy=pb.y-pa.y,uz=pb.z-pa.z;
        const double vx=pc.x-pa.x,vy=pc.y-pa.y,vz=pc.z-pa.z;
        // OCCT pole fans can contain two coincident vertices. A collapsed
        // 3D triangle has no facing side; counting it as back-facing invents
        // an internal silhouette beside its valid front-facing neighbour.
        // Do not discard genuine edge-on or merely small triangles.
        if(uy*vz-uz*vy==0&&uz*vx-ux*vz==0&&ux*vy-uy*vx==0)continue;
        Triangle t{{vertices[ia],vertices[ib],vertices[ic]},0};
        t.indices={ia,ib,ic};
        const auto& a=t.v[0].p;const auto& b=t.v[1].p;const auto& c=t.v[2].p;
        t.determinant=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        t.xmin=std::min({a.x,b.x,c.x});t.xmax=std::max({a.x,b.x,c.x});
        t.ymin=std::min({a.y,b.y,c.y});t.ymax=std::max({a.y,b.y,c.y});
        const auto* ref=i/3<mesh.triangle_references.size()?&mesh.triangle_references[i/3]:nullptr;
        t.source=ref;
        // Compare projected altitude with a length tolerance. An area-only
        // epsilon squared test admits long, virtually edge-on facets whose
        // ill-conditioned depth interpolation can hide unrelated contours.
        const double area_tolerance=epsilon*std::max({std::hypot(b.x-a.x,b.y-a.y),std::hypot(c.x-b.x,c.y-b.y),std::hypot(a.x-c.x,a.y-c.y)});
        const bool thread=ref&&ref->semantic_key.starts_with("thread:surface:");
        // The packed face table shares a record across consecutive triangles.
        if(ref!=previous_face) {
            previous_face=ref;
            certified=ref?torus_facings.find(face_key(*ref)):torus_facings.end();
            analytic=ref&&profile_surfaces.contains(face_key(*ref));
            // A cone or cylinder along its axis has no visible generator.
            const auto* surface=ref?surface_for(*ref):nullptr;
            axial_surface=surface&&
                (surface->kind==zima::kernel::SurfaceGeometry::Kind::Cone||surface->kind==zima::kernel::SurfaceGeometry::Kind::Cylinder)&&
                std::abs(zima::kernel::dimension_dot(zima::kernel::dimension_unit(surface->axis),camera.depth))>1-1e-9;
        }
        bool front=t.determinant*handedness>area_tolerance;
        if(certified!=torus_facings.end()) {
            if(certified->second.sign)front=certified->second.sign>0;
            else if(const auto exact=torus_triangle_facing(*certified->second.support,{pa,pb,pc},camera.depth))front=*exact;
        }
        // Technological thread surfaces are not solid material and cannot hide
        // the real bore/shaft or other conventional thread lines.
        // Interactive strokes use the depth buffer. Keep facing adjacency for
        // their silhouettes, but do not prepare unused vector occlusion data.
        if(!interactive&&!thread&&std::abs(t.determinant)>area_tolerance) {
            for(int k=0;k<3;++k) {
                const auto& p=t.v[(k+1)%3].p;const auto& q=t.v[(k+2)%3].p;
                t.clip_tolerances[k]=roundoff*std::hypot(q.x-p.x,q.y-p.y)/std::abs(t.determinant);
            }
            triangles.push_back(t);
        }
        if(thread&&axial_threads.contains(owner(*ref)))continue;
        // Section caps use scan-strip triangulation with T-junctions. Their
        // complete rim is already explicit; unmatched internal strip edges
        // must not be promoted to visible silhouettes.
        if(section_caps && (i/3>=mesh.triangle_references.size() || !mesh.triangle_references[i/3].valid()))continue;
        const auto scope=boundary_owner(ref);
        const std::array ids{ia,ib,ic};
        for(int side=0;side<3;++side) {
            auto first=ids[side],last=ids[(side+1)%3];
            Boundary* slot;
            if(adjacency) {
                const auto code=adjacency->by_side[i+side];
                if(code%2)std::swap(first,last);
                slot=&indexed[code/2];
            }else {
                auto ka=key(mesh.vertices[first]),kb=key(mesh.vertices[last]);
                if(kb<ka){std::swap(ka,kb);std::swap(first,last);}
                if(!interactive&&ref)++face_edge_counts[{face_key(*ref),ka,kb}];
                slot=&boundaries[{ka,kb,scope}];
            }
            auto& edge=*slot;
            edge.first=first;edge.last=last;++edge.count;edge.thread=thread;
            if(edge.count==1)edge.face=ref;
            else edge.same_face&=ref&&edge.face&&face_key(*ref)==face_key(*edge.face);
            edge.analytic_profile&=analytic;
            edge.axial_surface&=axial_surface;
            edge.front|=front;
            edge.back|=!front;
        }
    }
    // Cache face-boundary membership once. A spline only needs rim triangles
    // of its adjacent faces, not another scan of every triangle in the model.
    std::map<FaceKey,std::vector<std::size_t>> face_rim_triangles;
    for(std::size_t i=0;i<triangles.size();++i) {
        auto& t=triangles[i];if(!t.source)continue;const auto face=face_key(*t.source);
        for(unsigned side=0;side<3;++side) {
            auto a=key(mesh.vertices[t.indices[side]]),b=key(mesh.vertices[t.indices[(side+1)%3]]);if(b<a)std::swap(a,b);
            const auto found=face_edge_counts.find({face,a,b});
            if(found!=face_edge_counts.end()&&found->second==1)t.rim_sides|=1u<<side;
        }
        if(t.rim_sides)face_rim_triangles[face].push_back(i);
    }
    // Broad-phase index only: the existing exact triangle clipping below still
    // decides visibility. Refining a curved rim must not scan the whole model
    // for every small segment.
    struct Node {double xmin{},xmax{},ymin{},ymax{};std::size_t begin{},end{},left{},right{};};
    std::vector<std::size_t> order(triangles.size());std::iota(order.begin(),order.end(),0);
    std::vector<Node> nodes;nodes.reserve(triangles.size()*2);
    const auto build=[&](auto&& self,std::size_t begin,std::size_t end)->std::size_t {
        const auto index=nodes.size();const auto& first=triangles[order[begin]];
        Node node{first.xmin,first.xmax,first.ymin,first.ymax,begin,end};
        for(auto i=begin+1;i<end;++i){const auto& t=triangles[order[i]];node.xmin=std::min(node.xmin,t.xmin);node.xmax=std::max(node.xmax,t.xmax);node.ymin=std::min(node.ymin,t.ymin);node.ymax=std::max(node.ymax,t.ymax);}
        nodes.push_back(node);
        if(end-begin>8) {
            const bool x=node.xmax-node.xmin>=node.ymax-node.ymin;const auto middle=begin+(end-begin)/2;
            std::nth_element(order.begin()+begin,order.begin()+middle,order.begin()+end,[&](auto a,auto b){const auto& p=triangles[a];const auto& q=triangles[b];return x?p.xmin+p.xmax<q.xmin+q.xmax:p.ymin+p.ymax<q.ymin+q.ymax;});
            nodes[index].left=self(self,begin,middle);nodes[index].right=self(self,middle,end);
        }
        return index;
    };
    if(!triangles.empty())build(build,0,triangles.size());
    const auto candidates=[&](double xmin,double xmax,double ymin,double ymax,std::vector<std::size_t>& found) {
        found.clear();
        xmin-=roundoff;xmax+=roundoff;ymin-=roundoff;ymax+=roundoff;
        const auto visit=[&](auto&& self,std::size_t index)->void {
            const auto& node=nodes[index];
            if(xmax<node.xmin||xmin>node.xmax||ymax<node.ymin||ymin>node.ymax)return;
            if(node.right){self(self,node.left);self(self,node.right);}
            else for(auto i=node.begin;i<node.end;++i){const auto& t=triangles[order[i]];if(!(xmax<t.xmin||xmin>t.xmax||ymax<t.ymin||ymin>t.ymax))found.push_back(order[i]);}
        };
        if(!nodes.empty())visit(visit,0);
    };
    std::vector<ProjectedEdge> result;

    std::vector<zima::kernel::EdgeReference> leadin_edges;
    for(const auto& edge:source_edges) {
        if(edge.points.size()<9||is_thread(edge.reference))continue;
        const auto first=project(edge.points.front()),last=project(edge.points.back());
        if(std::hypot(first.p.x-last.p.x,first.p.y-last.p.y)>epsilon||std::abs(first.z-last.z)>epsilon)continue;
        for(const auto& ring:end_rings){
            if(edge.reference.instance_path!=ring.source.instance_path)continue;
            const double radius=std::hypot(first.p.x-ring.center.x,first.p.y-ring.center.y);
            if(radius<=ring.radius+epsilon)continue;
            const bool circular=std::ranges::all_of(edge.points,[&](const auto& p){const auto q=project(p);return std::abs(q.z-first.z)<epsilon&&std::abs(std::hypot(q.p.x-ring.center.x,q.p.y-ring.center.y)-radius)<epsilon;});
            const bool conical=std::ranges::any_of(edge.edge_treatment_side_references,[&](const auto& face){
                const auto* resolved=surface_for(face);
                if(!resolved||resolved->kind!=zima::kernel::SurfaceGeometry::Kind::Cone)return false;
                const auto& surface=*resolved;const auto center=project(surface.origin);
                const auto alignment=zima::kernel::dimension_dot(surface.axis,camera.depth);
                const auto axial=(ring.depth-center.z)*alignment;
                return std::abs(alignment)>1-1e-8&&std::hypot(center.p.x-ring.center.x,center.p.y-ring.center.y)<epsilon&&
                    axial>=surface.axial_min-epsilon&&axial<=surface.axial_max+epsilon&&
                    std::abs(ring.radius-std::abs(surface.radius+axial*std::tan(surface.semi_angle)))<epsilon;
            });
            if(circular&&conical){leadin_edges.push_back(edge.reference);break;}
        }
    }
    const auto append=[&](const auto& points,const zima::kernel::EdgeReference& source,bool silhouette,bool tangent,bool thread=false,bool symbolic=false,
                          const zima::kernel::ViewerEdge* boundary=nullptr,const std::vector<double>* parameters=nullptr) {
        if(interactive) {
            if(points.size()<2)return;
            ProjectedEdge edge{{},source,false,silhouette,tangent,false,0,thread,std::ranges::find(leadin_edges,source)!=leadin_edges.end()};
            for(const auto& p:points){const auto q=project(p);edge.points.push_back(q.p);edge.vertex_depths.push_back(q.z);}
            result.push_back(std::move(edge));return;
        }
        // A triangulated concave face can extend across its exact curved rim.
        // Exclude only that face's local rim triangle, within the parameter
        // interval bounded by two vertices on this very edge. Remote portions
        // of the same face and every other face remain valid occluders.
        std::vector<std::optional<std::pair<double,double>>> rim_intervals;
        if(boundary&&parameters&&boundary->exact_spline) {
            rim_intervals.resize(triangles.size());
            const auto& curve=*boundary->exact_spline;
            const auto start=zima::kernel::bspline_value(curve,0),end=zima::kernel::bspline_value(curve,1);
            const bool closed=std::hypot(start.x-end.x,start.y-end.y,start.z-end.z)<=epsilon*8;
            auto low=curve.poles.front(),high=low;
            for(const auto& p:curve.poles){low.x=std::min(low.x,p.x);low.y=std::min(low.y,p.y);low.z=std::min(low.z,p.z);high.x=std::max(high.x,p.x);high.y=std::max(high.y,p.y);high.z=std::max(high.z,p.z);}
            std::map<unsigned,std::optional<double>> cache;
            const auto parameter=[&](unsigned index)->std::optional<double> {
                if(auto found=cache.find(index);found!=cache.end())return found->second;
                auto& result=cache[index];const auto& p=mesh.vertices[index];
                if(p.x<low.x-epsilon*8||p.x>high.x+epsilon*8||p.y<low.y-epsilon*8||p.y>high.y+epsilon*8||p.z<low.z-epsilon*8||p.z>high.z+epsilon*8)return result;
                const auto error=[&](double t){const auto q=zima::kernel::bspline_value(curve,t);return std::hypot(q.x-p.x,q.y-p.y,q.z-p.z);};
                int best=0;double nearest=error(0);
                for(int i=1;i<=32;++i)if(const double distance=error(i/32.);distance<nearest){nearest=distance;best=i;}
                double a=std::max(0.,(best-1)/32.),b=std::min(1.,(best+1)/32.);
                for(int iteration=0;iteration<48;++iteration){const double u=(2*a+b)/3,v=(a+2*b)/3;if(error(u)<error(v))b=v;else a=u;}
                const double t=(a+b)/2;if(error(t)<=epsilon*8)result=t;
                return result;
            };
            std::vector<std::size_t> rims;
            for(const auto& face:boundary->edge_treatment_side_references)
                if(const auto found=face_rim_triangles.find(face_key(face));found!=face_rim_triangles.end())rims.insert(rims.end(),found->second.begin(),found->second.end());
            std::sort(rims.begin(),rims.end());rims.erase(std::unique(rims.begin(),rims.end()),rims.end());
            for(const auto i:rims) {
                const auto& triangle=triangles[i];
                std::vector<double> on_rim;
                for(int side=0;side<3;++side) {
                    const auto ia=triangle.indices[side],ib=triangle.indices[(side+1)%3];
                    if(!(triangle.rim_sides&(1u<<side)))continue;
                    const auto a=parameter(ia),b=parameter(ib);if(a&&b){on_rim.push_back(*a);on_rim.push_back(*b);}
                }
                if(on_rim.size()>=2){
                    auto [a,b]=std::minmax_element(on_rim.begin(),on_rim.end());
                    if(closed&&*b-*a>.5){for(auto& t:on_rim)if(t<.5)t+=1;std::tie(a,b)=std::minmax_element(on_rim.begin(),on_rim.end());}
                    if(*b-*a>1e-10)rim_intervals[i]=std::pair{*a,*b};
                }
            }
        }
        std::vector<std::size_t> nearby;
        std::vector<std::pair<double,double>> occluded,merged;
        const auto source_owner=owner(source);
        const bool analytic_boundary=symbolic||axial_threads.contains(source_owner);
        for(std::size_t segment=1;segment<points.size();++segment) {
            // Consecutive refined segments occupy almost the same area. Query
            // the broad phase once per block, then retain the original per-
            // segment bounds test and exact clipping for each candidate.
            if((segment-1)%64==0) {
                const auto first=project(points[segment-1]).p;
                double xmin=first.x,xmax=first.x,ymin=first.y,ymax=first.y;
                const auto end=std::min(points.size(),segment+64);
                for(auto i=segment;i<end;++i) {
                    const auto p=project(points[i]).p;
                    xmin=std::min(xmin,p.x);xmax=std::max(xmax,p.x);ymin=std::min(ymin,p.y);ymax=std::max(ymax,p.y);
                }
                candidates(xmin,xmax,ymin,ymax,nearby);
            }
            const auto a=project(points[segment-1]),b=project(points[segment]);
            if(std::hypot(b.p.x-a.p.x,b.p.y-a.p.y)<=epsilon)continue;
            occluded.clear();
            const double xmin=std::min(a.p.x,b.p.x)-roundoff,xmax=std::max(a.p.x,b.p.x)+roundoff;
            const double ymin=std::min(a.p.y,b.p.y)-roundoff,ymax=std::max(a.p.y,b.p.y)+roundoff;
            for(const auto triangle_index:nearby) {
                const auto& triangle=triangles[triangle_index];
                // Exact, monotone rotational profiles are the support's
                // silhouette. Its own tessellation may protrude across that
                // curve; only other faces may hide this certified contour.
                if(source.semantic_key.starts_with("drawing-contour:")&&boundary&&triangle.source&&
                    std::ranges::any_of(boundary->edge_treatment_side_references,[&](const auto& face){return face==*triangle.source;}))continue;
                if(xmax<triangle.xmin||xmin>triangle.xmax||ymax<triangle.ymin||ymin>triangle.ymax)continue;
                if(const auto interval=rim_intervals.empty()?std::optional<std::pair<double,double>>{}:rim_intervals[triangle_index];interval&&parameters) {
                    const auto [lo,hi]=std::minmax((*parameters)[segment-1],(*parameters)[segment]);
                    if((hi>=interval->first-1e-8&&lo<=interval->second+1e-8)||
                       (interval->second>1&&hi+1>=interval->first-1e-8&&lo+1<=interval->second+1e-8))continue;
                }
                // The analytic arc lies on its own entrance chamfer. Coarse
                // cone facets must not cover that exact boundary. Exempt only
                // the same occurrence's matching persisted conical surface;
                // every other solid remains a normal occluder.
                // The same applies to an axial thread's real bore rim: its
                // sampled polygon must not be occluded by its own cone facets.
                const auto* analytic=analytic_boundary&&triangle.source?surface_for(*triangle.source):nullptr;
                if(analytic&&triangle.source->owner_id==source_owner.first&&triangle.source->instance_path==source_owner.second) {
                    const auto& surface=*analytic;
                    if(surface.kind==zima::kernel::SurfaceGeometry::Kind::Cone) {
                        const auto on_surface=[&](const auto& p){
                            const double x=p.x-surface.origin.x,y=p.y-surface.origin.y,z=p.z-surface.origin.z;
                            const double axial=x*surface.axis.x+y*surface.axis.y+z*surface.axis.z;
                            const double radial=std::sqrt(std::max(0.0,x*x+y*y+z*z-axial*axial));
                            return axial>=surface.axial_min-epsilon&&axial<=surface.axial_max+epsilon&&
                                std::abs(radial-surface.radius-axial*std::tan(surface.semi_angle))<=epsilon;
                        };
                        if(on_surface(points[segment-1])&&on_surface(points[segment]))continue;
                    }
                }
                if(std::max(a.p.x,b.p.x)<triangle.xmin-roundoff || std::min(a.p.x,b.p.x)>triangle.xmax+roundoff ||
                    std::max(a.p.y,b.p.y)<triangle.ymin-roundoff || std::min(a.p.y,b.p.y)>triangle.ymax+roundoff)continue;
                const auto weights=[&](Point2 p) {
                    const auto& v=triangle.v;
                    const double wb=((p.x-v[0].p.x)*(v[2].p.y-v[0].p.y)-(p.y-v[0].p.y)*(v[2].p.x-v[0].p.x))/triangle.determinant;
                    const double wc=((v[1].p.x-v[0].p.x)*(p.y-v[0].p.y)-(v[1].p.y-v[0].p.y)*(p.x-v[0].p.x))/triangle.determinant;
                    return std::array{1-wb-wc,wb,wc};
                };
                const auto wa=weights(a.p),wb=weights(b.p);
                double low=0,high=1;
                const auto clip=[&](double start,double end) {
                    if(start>=0&&end>=0)return true;
                    if(start<0&&end<0)return false;
                    const double t=start/(start-end);
                    if(start<0)low=std::max(low,t);else high=std::min(high,t);
                    return low<high;
                };
                bool intersects=true;
                for(int k=0;k<3;++k) {
                    // Exact curves on a projected face boundary can differ
                    // from its samples by a few floating-point ulps. Convert
                    // the numerical roundoff to barycentric coordinates
                    // so those points do not alternate inside/outside.
                    const double tolerance=triangle.clip_tolerances[k];
                    intersects=intersects&&clip(wa[k]+tolerance,wb[k]+tolerance);
                }
                if(!intersects)continue;
                double za=-a.z-epsilon,zb=-b.z-epsilon;
                for(int k=0;k<3;++k){za+=wa[k]*triangle.v[k].z;zb+=wb[k]*triangle.v[k].z;}
                if(clip(za,zb)&&high-low>1e-10)occluded.push_back({low,high});
            }
            std::sort(occluded.begin(),occluded.end());
            merged.clear();
            for(const auto& interval:occluded) {
                if(!merged.empty()&&interval.first<=merged.back().second+1e-10)merged.back().second=std::max(merged.back().second,interval.second);
                else merged.push_back(interval);
            }
            const auto emit=[&](double start,double end,bool hidden) {
                if(end-start<=1e-10)return;
                const auto at=[&](double t){return Point2{a.p.x+(b.p.x-a.p.x)*t,a.p.y+(b.p.y-a.p.y)*t};};
                const auto first=at(start),last=at(end);
                if(!result.empty()&&result.back().source==source&&result.back().silhouette==silhouette&&result.back().hidden==hidden&&result.back().tangent==tangent&&result.back().thread==thread&&
                    std::hypot(result.back().points.back().x-first.x,result.back().points.back().y-first.y)<=epsilon)
                    result.back().points.push_back(last);
                else result.push_back({{first,last},source,hidden,silhouette,tangent,false,0,thread,std::ranges::find(leadin_edges,source)!=leadin_edges.end()});
            };
            double cursor=0;
            for(const auto& interval:merged){emit(cursor,interval.first,false);emit(interval.first,interval.second,true);cursor=interval.second;}
            emit(cursor,1,false);
        }
    };
    for(const auto& edge:source_edges)if(!edge.parameter_seam&&!edge.construction&&!edge.overlay) {
        // The model shows this boundary to distinguish the two selectable
        // Feature branches. It is not a physical edge in a smooth wall and
        // must be absent from interactive views and precise print/export.
        if((zima::kernel::opposite_feature_side_faces(edge)&&tangent_boundary(edge))||coplanar_sheet_attachment(edge))continue;
        const bool thread=is_thread(edge.reference);
        if(thread&&axial_threads.contains(owner(edge.reference)))continue;
        // Display wires can be substantially coarser than their adjacent face
        // mesh. A chord of a convex fillet then lies inside its own chamfer
        // facets and is incorrectly hidden. Refine the persisted exact curve
        // to the projection depth tolerance; no kernel calculation is needed.
        const bool curved_projection=edge.points.size()>2&&[&]{
            const auto a=project(edge.points.front()).p,b=project(edge.points.back()).p;
            const double dx=b.x-a.x,dy=b.y-a.y,den=dx*dx+dy*dy;
            return std::ranges::any_of(edge.points,[&](const auto& point){const auto p=project(point).p;const double t=den>0?((p.x-a.x)*dx+(p.y-a.y)*dy)/den:0.;return std::hypot(p.x-a.x-t*dx,p.y-a.y-t*dy)>epsilon;});
        }();
        if(!interactive&&curved_projection&&edge.exact_spline&&edge.exact_spline->degree>1) {
            const auto& curve=*edge.exact_spline;
            const auto at=[&](double t){return zima::kernel::bspline_value(curve,t);};
            const auto distance=[](const auto& a,const auto& b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
            std::vector<zima::kernel::Vec3> refined{at(0)};
            std::vector<double> parameters{0};
            const auto subdivide=[&](auto&& self,double lo,double hi,const auto& a,const auto& b,const auto& middle_point,int depth)->void {
                double error=0;
                const auto quarter=at(lo+(hi-lo)*.25),three_quarters=at(lo+(hi-lo)*.75);
                const std::array samples{quarter,middle_point,three_quarters};
                for(int sample=0;sample<3;++sample) {
                    const double f=(sample+1)*.25;
                    const auto& p=samples[sample];
                    const zima::kernel::Vec3 chord{a.x+(b.x-a.x)*f,a.y+(b.y-a.y)*f,a.z+(b.z-a.z)*f};
                    error=std::max(error,distance(p,chord));
                }
                if(error<=epsilon*.25||depth==18){refined.push_back(b);parameters.push_back(hi);return;}
                // Child midpoints are the quarter samples already evaluated
                // above. Keep identical subdivision/error arithmetic and output.
                const double middle=(lo+hi)/2;
                self(self,lo,middle,a,middle_point,quarter,depth+1);self(self,middle,hi,middle_point,b,three_quarters,depth+1);
            };
            for(int part=0;part<16;++part)subdivide(subdivide,part/16.,(part+1)/16.,at(part/16.),at((part+1)/16.),at((part+.5)/16.),0);
            if(!edge.points.empty()&&distance(refined.back(),edge.points.front())<distance(refined.front(),edge.points.front())){std::reverse(refined.begin(),refined.end());std::reverse(parameters.begin(),parameters.end());}
            append(refined,edge.reference,false,thread?false:tangent_boundary(edge),thread,false,&edge,&parameters);
        }else append(edge.points,edge.reference,false,thread?false:tangent_boundary(edge),thread,false,&edge);
    }
    for(const auto& ring:end_rings) {
        std::vector<zima::kernel::Vec3> arc;
        // 280 degrees: both ends extend five degrees past the centre lines,
        // leaving the conventional opening in the upper-right quadrant.
        for(int step=0;step<=100;++step) {
            const double angle=(85.0+280.0*step/100)*std::numbers::pi/180;
            const double x=ring.center.x+ring.radius*std::cos(angle),y=ring.center.y+ring.radius*std::sin(angle);
            arc.push_back({h.x*x+v.x*y+d.x*ring.depth,h.y*x+v.y*y+d.y*ring.depth,h.z*x+v.z*y+d.z*ring.depth});
        }
        append(arc,ring.source,false,false,true,true);
    }
    const auto emit_silhouette=[&](const Boundary& edge) {
        if(edge.axial_surface||edge.analytic_profile||(!(edge.front&&edge.back)&&edge.count!=1))return;
        const auto& start_point=mesh.vertices[edge.first];
        const auto& end_point=mesh.vertices[edge.last];
        const auto scope=boundary_owner(edge.face);
        zima::kernel::EdgeReference reference;
        if(edge.face&&edge.same_face)if(const auto found=diameter_supports.find(face_key(*edge.face));found!=diameter_supports.end()) {
            double nearest=std::numeric_limits<double>::infinity();
            for(const auto* support:found->second) {
                const auto axis=zima::kernel::dimension_unit(zima::kernel::dimension_sub(support->points.back(),support->points.front()));
                const auto direction=zima::kernel::dimension_unit(zima::kernel::dimension_sub(end_point,start_point));
                const auto cross=zima::kernel::dimension_cross(axis,direction);
                // A triangulated, trimmed cylinder can have staggered angular
                // stations at its ends. Its displayed silhouette is then a
                // slanted chord. Same-face front/back adjacency certifies the
                // contour; the analytic generator still owns every measurement.
                // Do not reinterpret unrelated open boundary chords this way.
                if(zima::kernel::dimension_dot(cross,cross)>1e-16&&
                   !(edge.count==2&&edge.front&&edge.back))continue;
                if(std::abs(zima::kernel::dimension_dot(axis,zima::kernel::dimension_sub(end_point,start_point)))<=epsilon)continue;
                const auto delta=zima::kernel::dimension_sub(start_point,support->points.front());
                const auto radial=zima::kernel::dimension_sub(delta,zima::kernel::dimension_scale(axis,zima::kernel::dimension_dot(delta,axis)));
                const double distance=zima::kernel::dimension_dot(radial,radial);
                if(distance<nearest){nearest=distance;reference=support->reference;}
            }
        }
        if(edge.thread)for(const auto& original:source_edges)
            if(is_thread(original.reference)&&owner(original.reference)==scope&&
               thread_cylinder_boundary(original.reference)) {
                // A projected generator belongs to the cylindrical sheet, not
                // to either of its now individually selectable terminal rims.
                reference=original.reference;
                reference.semantic_key.resize(reference.semantic_key.rfind(':'));
                break;
            }
        // The separate native branch caps can also nominate this same joint
        // as a mesh silhouette. Remove only the authored, coplanar attachment
        // intervals; a partially attached rim keeps both free remainders.
        std::vector<std::pair<double,double>> hidden;
        const auto delta=zima::kernel::dimension_sub(end_point,start_point);
        const double length=std::sqrt(zima::kernel::dimension_dot(delta,delta));
        if(length>1e-7)for(const auto* seam:sheet_attachments) {
            if(seam->reference.instance_path!=scope.second)continue;
            const auto axis=zima::kernel::dimension_scale(delta,1/length);
            const auto a=zima::kernel::dimension_sub(seam->points.front(),start_point);
            const auto b=zima::kernel::dimension_sub(seam->points.back(),start_point);
            const auto ca=zima::kernel::dimension_cross(a,axis),cb=zima::kernel::dimension_cross(b,axis);
            if(zima::kernel::dimension_dot(ca,ca)>1e-14||zima::kernel::dimension_dot(cb,cb)>1e-14)continue;
            const double x=zima::kernel::dimension_dot(a,axis)/length,y=zima::kernel::dimension_dot(b,axis)/length;
            const double low=std::max(0.,std::min(x,y)),high=std::min(1.,std::max(x,y));
            if(high>low)hidden.emplace_back(low,high);
        }
        if(hidden.empty()){append(std::array{start_point,end_point},reference,true,false,edge.thread);return;}
        std::ranges::sort(hidden);
        double cursor=0;
        const auto fragment=[&](double first,double last) {
            if((last-first)*length<=1e-7)return;
            append(std::array{zima::kernel::dimension_add(start_point,zima::kernel::dimension_scale(delta,first)),
                zima::kernel::dimension_add(start_point,zima::kernel::dimension_scale(delta,last))},reference,true,false,edge.thread);
        };
        for(const auto& [first,last]:hidden){if(first>cursor)fragment(cursor,first);cursor=std::max(cursor,last);}
        fragment(cursor,1);
    };
    if(silhouettes) {
        for(const auto& pair:boundaries)emit_silhouette(pair.second);
        for(const auto& edge:indexed)emit_silhouette(edge);
    }
    // Retain every visibility transition, but do not persist the much denser
    // depth-classification sampling as the display polyline.
    for(auto& edge:result)if(!interactive&&edge.points.size()>2) {
        const auto& points=edge.points;std::vector<Point2> reduced{points.front()};
        const auto simplify=[&](auto&& self,std::size_t first,std::size_t last)->void {
            const auto a=points[first],b=points[last];const double dx=b.x-a.x,dy=b.y-a.y,den=dx*dx+dy*dy;
            double largest=epsilon*16;std::size_t split=first;
            for(std::size_t i=first+1;i<last;++i){const auto p=points[i];const double t=den>0?std::clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/den,0.,1.):0.;const double distance=std::hypot(p.x-a.x-t*dx,p.y-a.y-t*dy);if(distance>largest){largest=distance;split=i;}}
            if(split==first){reduced.push_back(b);return;}self(self,first,split);self(self,split,last);
        };
        simplify(simplify,0,points.size()-1);edge.points=std::move(reduced);
    }
    return result;
}
} // namespace zima::drawing::detail
