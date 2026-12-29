#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <unordered_map>

namespace zima::kernel::presentation {
// Long trimmed toroidal strips can have interior diagonals crossing the
// entire corner radius even when every boundary chord meets the deflection.
// Bisect only shared interior edges. Adjacent faces retain identical seams.
inline bool rolled_surface(const SurfaceGeometry* s) {
    return s&&s->kind==SurfaceGeometry::Kind::Torus&&s->minor_radius>0&&s->radius>10*s->minor_radius;
}
using Index=std::uint32_t;
inline std::vector<Index> refine_strip(std::vector<Vec3>& nodes,std::span<const Index> input,
        const SurfaceGeometry& s,double tolerance) {
    const auto sub=[](Vec3 a,Vec3 b){return Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto add=[](Vec3 a,Vec3 b){return Vec3{a.x+b.x,a.y+b.y,a.z+b.z};};
    const auto mul=[](Vec3 a,double k){return Vec3{a.x*k,a.y*k,a.z*k};};
    const auto dot=[](Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto norm=[&](Vec3 a){return std::sqrt(dot(a,a));};
    if(std::abs(norm(s.axis)-1)>1.e-9||!(tolerance>0))return {};
    const auto key=[](Index a,Index b){return (std::uint64_t(std::min(a,b))<<32)|std::max(a,b);};
    const auto start=nodes.size();
    std::vector<Index> refined;
    for(int pass=0;pass<12;++pass){
        const std::span<const Index> triangles=pass?std::span<const Index>(refined):input;
        struct Split {Vec3 point;unsigned count{};Index index{};};
        std::unordered_map<std::uint64_t,Split> cuts;
        for(std::size_t i=0;i<triangles.size();i+=3)for(int j=0;j<3;++j){
            const auto a=triangles[i+j],b=triangles[i+(j+1)%3];
            const auto edge=key(a,b);
            if(auto it=cuts.find(edge);it!=cuts.end()){++it->second.count;continue;}
            const auto p=sub(nodes[a],s.origin),q=sub(nodes[b],s.origin);
            const auto mid=mul(add(p,q),.5);
            const double z=dot(mid,s.axis);
            const double sag=std::abs(std::hypot(norm(sub(mid,mul(s.axis,z)))-s.radius,z)-s.minor_radius);
            if(!(sag>.75*tolerance))continue;
            // Average the major and minor angles separately on their unit
            // circles. Projecting the 3D chord midpoint would bias both angles.
            const auto u=dot(p,s.axis),v=dot(q,s.axis);
            const auto r=sub(p,mul(s.axis,u)),t=sub(q,mul(s.axis,v));
            const auto R=norm(r),T=norm(t);
            if(!(R>0&&T>0)||std::abs(std::hypot(R-s.radius,u)-s.minor_radius)>1.e-6||
                    std::abs(std::hypot(T-s.radius,v)-s.minor_radius)>1.e-6)continue;
            const auto radial=add(mul(r,1/R),mul(t,1/T));
            const auto x=R+T-2*s.radius,y=u+v;
            if(norm(radial)<1.e-9||std::hypot(x,y)<1.e-9)continue;
            const double scale=s.minor_radius/std::hypot(x,y);
            const auto point=add(s.origin,add(mul(radial,(s.radius+x*scale)/norm(radial)),mul(s.axis,y*scale)));
            cuts.emplace(edge,Split{point,1});
        }
        std::erase_if(cuts,[](const auto& pair){return pair.second.count!=2;});
        if(cuts.empty())return refined;
        if(nodes.size()+cuts.size()>=std::numeric_limits<Index>::max()||
           nodes.size()-start+cuts.size()>input.size()*8)break;
        std::vector<Index> next;
        next.reserve(triangles.size()+6*cuts.size());
        const auto append_triangle=[&](Index a,Index b,Index c){next.insert(next.end(),{a,b,c});};
        for(std::size_t i=0;i<triangles.size();i+=3){
            const auto* v=triangles.data()+i;
            Index m[3]{};int count=0,last=0,untouched=0;
            for(int j=0;j<3;++j){
                const auto it=cuts.find(key(v[j],v[(j+1)%3]));
                if(it==cuts.end()){untouched=j;continue;}
                auto& cut=it->second;
                if(!cut.index){cut.index=static_cast<Index>(nodes.size());nodes.push_back(cut.point);}
                m[j]=cut.index;last=j;++count;
            }
            if(!count)append_triangle(v[0],v[1],v[2]);
            else if(count==1){
                const auto a=last,b=(a+1)%3,c=(a+2)%3;
                append_triangle(v[a],m[a],v[c]);append_triangle(m[a],v[b],v[c]);
            }else if(count==2){
                const auto a=untouched,b=(a+1)%3,c=(a+2)%3;
                append_triangle(m[b],v[c],m[c]);
                if(norm(sub(nodes[v[a]],nodes[m[b]]))<norm(sub(nodes[v[b]],nodes[m[c]]))){
                    append_triangle(v[a],v[b],m[b]);append_triangle(v[a],m[b],m[c]);
                }else{append_triangle(v[a],v[b],m[c]);append_triangle(v[b],m[b],m[c]);}
            }else{
                for(int j=0;j<3;++j)append_triangle(v[j],m[j],m[(j+2)%3]);
                append_triangle(m[0],m[1],m[2]);
            }
        }
        refined=std::move(next);
    }
    nodes.resize(start);
    return {};
}

inline void refine_rolled_faces(ViewerMesh& mesh,double tolerance) {
    const auto& refs=std::as_const(mesh.triangle_references);
    if(refs.size()*3!=mesh.triangles.size())return;
    std::vector<Index> indices;
    FaceReferenceArray tags;
    for(std::size_t i=0;i<refs.size();){
        const auto& face=refs[i];
        std::size_t end=i+1;
        while(end<refs.size()&&(&refs[end]==&face||SameFaceReferenceRecord{}(refs[end],face)))++end;
        const auto run=std::span<const Index>(mesh.triangles).subspan(i*3,(end-i)*3);
        std::vector<Index> refined;
        if(rolled_surface(face.contour_surface.get()))
            refined=refine_strip(mesh.vertices,run,*face.contour_surface,tolerance);
        if(!refined.empty()&&indices.empty()){
            indices.reserve(mesh.triangles.size());tags.reserve_indexed(refs.size());
            indices.insert(indices.end(),mesh.triangles.begin(),mesh.triangles.begin()+3*i);
            for(std::size_t j=0;j<i;){
                std::size_t k=j+1;while(k<i && &refs[k]==&refs[j])++k;
                tags.append_repeated(k-j,refs[j]);j=k;
            }
        }
        if(!refined.empty()||!indices.empty()){
            const auto chosen=refined.empty()?run:std::span<const Index>(refined);
            indices.insert(indices.end(),chosen.begin(),chosen.end());tags.append_repeated(chosen.size()/3,face);
        }
        i=end;
    }
    if(!indices.empty()){mesh.triangles=std::move(indices);mesh.triangle_references=std::move(tags);}
}
} // namespace zima::kernel::presentation
