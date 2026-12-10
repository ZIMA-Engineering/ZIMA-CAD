#pragma once

#include <zima/viewer/shading.hpp>
#include <zima/viewer/silhouette.hpp>
#include <bit>
#include <cstdint>
#include <set>
#include <string_view>
#include <tuple>

namespace zima::viewer {
// Reuse the normals already owned by a completed retained scene. The suffix
// must have independent smoothing domains; even coincident occurrences are
// independent when their complete face identities differ. No geometric or
// reference approximation, persistent cache, or extra retained buffer is used.
inline std::optional<std::vector<float>> shaded_triangle_vertices_with_prefix(
        const kernel::ViewerMesh& mesh,const kernel::ViewerMesh& previous,
        std::span<const SmoothSilhouetteTriangle> smooth) {
    const auto count=previous.triangles.size()/3;
    if(!count||smooth.empty()||previous.triangles.size()%3||previous.triangles.size()>=mesh.triangles.size()||
            previous.vertices.size()>mesh.vertices.size()||
            !std::equal(previous.triangles.begin(),previous.triangles.end(),mesh.triangles.begin()))return {};
    const auto same_point=[](const auto& a,const auto& b) {
        return std::bit_cast<std::uint64_t>(a.x)==std::bit_cast<std::uint64_t>(b.x)&&
            std::bit_cast<std::uint64_t>(a.y)==std::bit_cast<std::uint64_t>(b.y)&&
            std::bit_cast<std::uint64_t>(a.z)==std::bit_cast<std::uint64_t>(b.z);
    };
    if(!std::equal(previous.vertices.begin(),previous.vertices.end(),mesh.vertices.begin(),same_point))return {};
    using Face=std::tuple<std::string_view,std::string_view,std::string_view>;
    const auto key=[](const auto& face)->Face{return {face.owner_id,face.semantic_key,face.instance_path.get()};};
    std::set<Face> suffix_faces;
    for(std::size_t i=count;i<std::min(mesh.triangle_references.size(),mesh.triangles.size()/3);++i)
        if(mesh.triangle_references[i].valid())suffix_faces.insert(key(mesh.triangle_references[i]));
    const kernel::FaceReference empty_face;
    const auto face_at=[&](const auto& source,std::size_t i)->const kernel::FaceReference& {
        return i<source.triangle_references.size()?source.triangle_references[i]:empty_face;
    };
    const auto valid_triangle=[&](std::size_t i) {
        return mesh.triangles[3*i]<mesh.vertices.size()&&mesh.triangles[3*i+1]<mesh.vertices.size()&&
            mesh.triangles[3*i+2]<mesh.vertices.size();
    };
    // Missing smooth records are ordinary unreferenced facets. Recalculate
    // those together with the suffix, retaining their original vertex-index
    // incidence and order. They cannot influence a referenced face normal.
    kernel::ViewerMesh work;
    std::vector<std::size_t> work_sources;
    std::unordered_map<std::uint32_t,std::uint32_t> work_vertices;
    const auto append_work=[&](std::size_t i) {
        if(!valid_triangle(i))return;
        for(unsigned c=0;c<3;++c) {
            const auto source=mesh.triangles[3*i+c];
            const auto [found,inserted]=work_vertices.emplace(source,static_cast<std::uint32_t>(work.vertices.size()));
            if(inserted)work.vertices.push_back(mesh.vertices[source]);
            work.triangles.push_back(found->second);
        }
        work.triangle_references.push_back(face_at(mesh,i));work_sources.push_back(i);
    };
    const kernel::FaceReference* last{};
    std::size_t cached{};
    for(std::size_t i=0;i<count;++i) {
        const auto& face=face_at(mesh,i);
        if(face!=face_at(previous,i))return {};
        if(!face.valid()){append_work(i);continue;}
        if(!valid_triangle(i))continue;
        if(cached>=smooth.size()||smooth[cached++].source_triangle!=i)return {};
        if(!last||face!=*last) {
            if(suffix_faces.contains(key(face)))return {};
            last=&face;
        }
    }
    if(cached!=smooth.size())return {};
    for(std::size_t i=count;i<mesh.triangles.size()/3;++i)append_work(i);
    const auto calculated=shaded_triangle_vertices(work);
    std::vector<float> result;
    result.reserve(smooth.size()*18+calculated.size());
    std::size_t from_cache{},from_work{};
    while(from_cache<smooth.size()||from_work<work_sources.size()) {
        if(from_work==work_sources.size()||(from_cache<smooth.size()&&
                smooth[from_cache].source_triangle<work_sources[from_work])) {
            const auto& triangle=smooth[from_cache++];
            for(std::size_t corner=0;corner<3;++corner) {
                const auto& p=triangle.points[corner];const auto& n=triangle.normals[corner];
                result.insert(result.end(),{p.x(),p.y(),p.z(),n.x(),n.y(),n.z()});
            }
        } else {
            const auto begin=calculated.begin()+from_work++*18;
            result.insert(result.end(),begin,begin+18);
        }
    }
    return result;
}
} // namespace zima::viewer
