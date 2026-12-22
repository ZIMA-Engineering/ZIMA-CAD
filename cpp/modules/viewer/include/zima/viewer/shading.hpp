#pragma once

#include <zima/kernel/geometry_kernel.hpp>
#include <QVector3D>
#include <algorithm>
#include <array>
#include <span>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

namespace zima::viewer {
// Render-only data derived from the persisted mesh; no kernel calculation.
inline std::vector<float> shaded_triangle_vertices(const kernel::ViewerMesh& mesh) {
    // Build crease-aware vertex normals.  Corners at the same geometric
    // position are smoothed only when their triangle normals describe the
    // same continuous surface.  This keeps Box edges sharp while Sphere and
    // Cylinder side faces shade continuously instead of exposing every OCCT
    // tessellation triangle.
    using NormalPointKey = std::array<long long, 3>;
    const auto normal_point_key = [](const zima::kernel::Vec3& point) {
        constexpr double scale = 1.0e7;
        return NormalPointKey{std::llround(point.x * scale),
            std::llround(point.y * scale), std::llround(point.z * scale)};
    };
    const std::size_t triangle_count = mesh.triangles.size() / 3;
    std::vector<QVector3D> triangle_normals(triangle_count);
    struct NormalPointHash {
        std::size_t operator()(const NormalPointKey& point) const noexcept {
            std::size_t value{};
            for (const auto coordinate : point)
                value ^= std::hash<long long>{}(coordinate) + 0x9e3779b9U +
                    (value << 6) + (value >> 2);
            return value;
        }
    };
    // This index is only queried by position, never iterated. Keep each
    // adjacency list in original triangle order so normal sums stay identical.
    std::unordered_map<NormalPointKey, std::size_t, NormalPointHash> triangles_at_point;
    triangles_at_point.reserve(std::min(mesh.vertices.size(), mesh.triangles.size()));
    // Count each valid corner first, then store all adjacency lists in one
    // contiguous allocation. Prefix ranges and original corner insertion order
    // preserve the exact weighted sums without one growing vector per point.
    std::vector<std::size_t> group_counts;
    group_counts.reserve(std::min(mesh.vertices.size(), mesh.triangles.size()));
    const auto unassigned=static_cast<std::size_t>(-1);
    // Unused and invalid-triangle vertices retain the previous lazy lookup:
    // do not round their coordinates or assign a smoothing group.
    std::vector<std::size_t> point_groups(mesh.vertices.size(),unassigned);
    for (std::size_t triangle=0;triangle<triangle_count;++triangle) {
        const auto a=mesh.triangles[triangle*3],b=mesh.triangles[triangle*3+1],c=mesh.triangles[triangle*3+2];
        if(a>=mesh.vertices.size()||b>=mesh.vertices.size()||c>=mesh.vertices.size())continue;
        for(const auto index:{a,b,c}) {
            auto& group=point_groups[index];
            if(group==unassigned) {
                const auto [found,inserted]=triangles_at_point.emplace(normal_point_key(mesh.vertices[index]),group_counts.size());
                if(inserted)group_counts.push_back(0);
                group=found->second;
            }
            ++group_counts[group];
        }
    }
    std::vector<std::size_t> offsets(group_counts.size()+1);
    for(std::size_t group=0;group<group_counts.size();++group)offsets[group+1]=offsets[group]+group_counts[group];
    std::vector<std::pair<std::size_t,float>> adjacency(offsets.back());
    auto cursor=offsets;
    for (std::size_t triangle=0;triangle<triangle_count;++triangle) {
        const auto a=mesh.triangles[triangle*3],b=mesh.triangles[triangle*3+1],c=mesh.triangles[triangle*3+2];
        if(a>=mesh.vertices.size()||b>=mesh.vertices.size()||c>=mesh.vertices.size())continue;
        const auto& pa=mesh.vertices[a];const auto& pb=mesh.vertices[b];const auto& pc=mesh.vertices[c];
        QVector3D normal=QVector3D::crossProduct(
            QVector3D(pb.x-pa.x,pb.y-pa.y,pb.z-pa.z),
            QVector3D(pc.x-pa.x,pc.y-pa.y,pc.z-pa.z));
        if(normal.lengthSquared()>1.0e-12F)normal.normalize();
        triangle_normals[triangle]=normal;
        const std::array indices{a,b,c};
        for(std::size_t corner=0;corner<indices.size();++corner) {
            const auto index=indices[corner];const auto& point=mesh.vertices[index];
            const auto& next=mesh.vertices[indices[(corner+1)%3]];
            const auto& previous=mesh.vertices[indices[(corner+2)%3]];
            const QVector3D u(next.x-point.x,next.y-point.y,next.z-point.z);
            const QVector3D v(previous.x-point.x,previous.y-point.y,previous.z-point.z);
            const float angle=std::atan2(QVector3D::crossProduct(u,v).length(),QVector3D::dotProduct(u,v));
            adjacency[cursor[point_groups[index]]++]={triangle,angle};
        }
    }
    std::vector<float> vertex_data;
    vertex_data.reserve(mesh.triangles.size() * 6);
    // A referenced face uses the same hemisphere and ordered weighted fan at
    // every corner in this geometric-position group. Reuse its normalized
    // result only inside this upload and for the exact face/occurrence identity.
    // Unreferenced crease normals and degenerate fallbacks remain per triangle.
    struct SharedNormal {
        const kernel::FaceReference* face{};
        QVector3D normal;
        std::size_t split_vertex{static_cast<std::size_t>(-1)};
    };
    std::vector<SharedNormal> shared_normals;
    if(std::ranges::any_of(mesh.triangle_references,[](const auto& face){return face.valid();}))
        shared_normals.resize(group_counts.size());
    constexpr float smooth_crease_cosine = 0.75F;
    const auto same_face=[](const kernel::FaceReference& a,const kernel::FaceReference& b) {
        return &a==&b||a==b;
    };
    for (std::size_t triangle = 0; triangle < triangle_count; ++triangle) {
        const std::size_t offset = triangle * 3;
        const auto a = mesh.triangles[offset];
        const auto b = mesh.triangles[offset + 1];
        const auto c = mesh.triangles[offset + 2];
        if (a < mesh.vertices.size() && b < mesh.vertices.size() &&
            c < mesh.vertices.size()) {
            for (const auto index : {a, b, c}) {
                const auto& point = mesh.vertices[index];
                const auto adjacent_triangles=std::span(adjacency).subspan(offsets[point_groups[index]],group_counts[point_groups[index]]);
                const QVector3D face_normal = triangle_normals[triangle];
                const bool referenced = triangle < mesh.triangle_references.size() &&
                    mesh.triangle_references[triangle].valid();
                if(referenced) {
                    const auto& shared=shared_normals[point_groups[index]];
                    if(shared.face&&(shared.split_vertex==unassigned||shared.split_vertex==index)&&
                       same_face(*shared.face,mesh.triangle_references[triangle])) {
                        vertex_data.insert(vertex_data.end(), {
                            static_cast<float>(point.x), static_cast<float>(point.y),
                            static_cast<float>(point.z), shared.normal.x(), shared.normal.y(), shared.normal.z()});
                        continue;
                    }
                }
                auto orientation_normal=face_normal;
                bool shared_orientation=false;
                if(referenced) {
                    // Use one hemisphere for this whole same-face vertex fan.
                    // A triangle-local angular cutoff gives shared vertices
                    // different normals on coarsely triangulated small radii.
                    for(const auto& [adjacent_triangle,angle]:adjacent_triangles) {
                        if(adjacent_triangle<mesh.triangle_references.size()&&
                           same_face(mesh.triangle_references[triangle],mesh.triangle_references[adjacent_triangle])&&
                           triangle_normals[adjacent_triangle].lengthSquared()>1.0e-12F) {
                            orientation_normal=triangle_normals[adjacent_triangle];shared_orientation=true;break;
                        }
                    }
                }
                // A single closed face can join two opposite skins at a cusp.
                // OCCT gives each UV side its own vertex. Keep their normals
                // separate even in old packets which hid the edge as a seam.
                const auto owns_corner=[&](std::size_t t) {
                    return mesh.triangles[3*t]==index||mesh.triangles[3*t+1]==index||mesh.triangles[3*t+2]==index;
                };
                bool split=false;
                if(referenced&&shared_orientation) {
                    for(const auto& [t,angle]:adjacent_triangles) {
                        if(t==triangle||t>=mesh.triangle_references.size()||
                           QVector3D::dotProduct(face_normal,triangle_normals[t])>=-smooth_crease_cosine||
                           owns_corner(t)||!same_face(mesh.triangle_references[triangle],mesh.triangle_references[t]))continue;
                        // A reversed triangle on a smooth surface also has
                        // an opposed normal, but traverses its common edge
                        // in the same direction. Only separate consistently
                        // wound fans on the two sides of a duplicated edge.
                        const auto neighbors=[&](std::size_t tri) {
                            for(unsigned i=0;i<3;++i)
                                if(point_groups[mesh.triangles[3*tri+i]]==point_groups[index])
                                    return std::pair{point_groups[mesh.triangles[3*tri+(i+1)%3]],
                                                     point_groups[mesh.triangles[3*tri+(i+2)%3]]};
                            return std::pair{unassigned,unassigned};
                        };
                        const auto [next,prev]=neighbors(t);
                        for(const auto& [other,weight]:adjacent_triangles) {
                            if(!owns_corner(other)||other>=mesh.triangle_references.size()||
                               !same_face(mesh.triangle_references[triangle],mesh.triangle_references[other])||
                               QVector3D::dotProduct(triangle_normals[t],triangle_normals[other])>=-smooth_crease_cosine)continue;
                            const auto [out,in]=neighbors(other);
                            if(next==in||prev==out){split=true;break;}
                        }
                        if(split){orientation_normal=face_normal;break;}
                    }
                }
                QVector3D normal;
                for (const auto& [adjacent_triangle,corner_angle] : adjacent_triangles) {
                    if(split&&!owns_corner(adjacent_triangle))continue;
                    // Referenced meshes can duplicate seam vertices, so match
                    // the persisted face and exact occurrence at this position.
                    // Result bodies have no selectable face references; their
                    // per-face vertex indices already delimit shading domains.
                    if (adjacent_triangle != triangle) {
                        const bool adjacent_referenced = adjacent_triangle < mesh.triangle_references.size() &&
                            mesh.triangle_references[adjacent_triangle].valid();
                        if (referenced != adjacent_referenced) continue;
                        if (referenced) {
                            if (!same_face(mesh.triangle_references[triangle],
                                  mesh.triangle_references[adjacent_triangle])) continue;
                        } else {
                            const auto adjacent_offset = adjacent_triangle * 3;
                            if (mesh.triangles[adjacent_offset] != index &&
                                mesh.triangles[adjacent_offset + 1] != index &&
                                mesh.triangles[adjacent_offset + 2] != index) continue;
                        }
                    }
                    auto adjacent = triangle_normals[adjacent_triangle];
                    const float alignment = QVector3D::dotProduct(
                        orientation_normal, adjacent);
                    if (!referenced && std::abs(alignment) < smooth_crease_cosine) continue;
                    // Mirrored/reversed tessellation is not a geometric
                    // crease. Align its hemisphere before averaging.
                    if (alignment < 0.0F) adjacent = -adjacent;
                    // A subdivided fan must not gain influence just because
                    // it contains more triangles around this vertex.
                    normal += adjacent*corner_angle;
                }
                if (normal.lengthSquared() > 1.0e-12F) {
                    normal.normalize();
                    // A fan of tiny triangles can exceed the sum threshold
                    // while each individual triangle still uses its own
                    // fallback hemisphere. Such normals are not shareable.
                    if(referenced&&shared_orientation)shared_normals[point_groups[index]]={&mesh.triangle_references[triangle],normal,split?index:unassigned};
                }
                else normal = face_normal;
                vertex_data.insert(vertex_data.end(), {
                    static_cast<float>(point.x), static_cast<float>(point.y),
                    static_cast<float>(point.z), normal.x(), normal.y(), normal.z()});
            }
        }
    }

    return vertex_data;
}
} // namespace zima::viewer
