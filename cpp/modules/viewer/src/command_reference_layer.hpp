#pragma once

#include <zima/viewer/picking.hpp>
#include <array>
#include <limits>
#include <map>

namespace zima::viewer {
// A command owns these exact, already resolved references. Only their small
// picking packet changes with a draft or camera scale; the material BVHs and
// GPU publication retain their original lifetime. Indices address an appended
// suffix so existing confirmation, inspection and reference policies share
// the same OriginalReference contract.
struct CommandReferenceLayer {
    std::array<std::size_t,6> prefix{}; // vertices, indices, faces, edges, points, axes
    kernel::ViewerMesh source, display, picking;
    std::optional<PickingIndex> index;
    std::optional<PickingMetadata> metadata;
    double scale=std::numeric_limits<double>::quiet_NaN();
    // Ordinary scene datums have no implicit displayed copy. Only a visible
    // plane border supplies the normal screen-constant plane hit target.
    bool reference_only{};
    std::set<EdgeKey> visible_plane_borders;

    void truncate(kernel::ViewerReferenceGeometry& base) const {
        base.vertices.resize(prefix[0]);base.triangles.resize(prefix[1]);
        base.triangle_references.truncate(prefix[2]);base.edges.resize(prefix[3]);
        base.points.resize(prefix[4]);base.axes.resize(prefix[5]);
    }
    void append(kernel::ViewerReferenceGeometry& base) {
        prefix={base.vertices.size(),base.triangles.size(),base.triangle_references.size(),
            base.edges.size(),base.points.size(),base.axes.size()};
        base.vertices.insert(base.vertices.end(),source.vertices.begin(),source.vertices.end());
        for(const auto i:source.triangles)base.triangles.push_back(static_cast<std::uint32_t>(prefix[0]+i));
        // Appending or retiring this small layer does not edit the existing
        // material records. Keep their packed storage, including an empty tail.
        if(!source.triangle_references.empty())base.triangle_references.append_transformed(
            source.triangle_references,[](auto&){});
        base.edges.insert(base.edges.end(),source.edges.begin(),source.edges.end());
        base.points.insert(base.points.end(),source.points.begin(),source.points.end());
        base.axes.insert(base.axes.end(),source.axes.begin(),source.axes.end());
    }
    void rescale(double value) {
        if(scale==value)return;
        scale=value;picking=source;
        display=source;display.vertices.clear();display.triangles.clear();display.triangle_references.clear();
        if(reference_only) {
            display={};
            std::erase_if(picking.edges,[&](const auto& edge) {
                return edge.reference.semantic_key.starts_with("origin:plane:")&&
                    !visible_plane_borders.contains(edge_key(edge.reference));
            });
        }
        std::map<EdgeKey,kernel::Vec3> centers;
        const auto scaled=[value](kernel::Vec3 p,kernel::Vec3 center) {
            return kernel::Vec3{center.x+(p.x-center.x)*value,
                center.y+(p.y-center.y)*value,center.z+(p.z-center.z)*value};
        };
        for(auto& edge:picking.edges)if((edge.reference.semantic_key.starts_with("origin:plane:")||
                edge.reference.semantic_key=="border")&&edge.points.size()>=4) {
            const auto count=edge.points.size()>4?edge.points.size()-1:edge.points.size();
            kernel::Vec3 center;
            for(std::size_t i=0;i<count;++i) {
                center.x+=edge.points[i].x;center.y+=edge.points[i].y;center.z+=edge.points[i].z;
            }
            center={center.x/count,center.y/count,center.z/count};
            auto identity=edge_key(edge.reference);
            if(identity.semantic_key=="border")identity.semantic_key="plane";
            centers.emplace(std::move(identity),center);
            for(auto& p:edge.points)p=scaled(p,center);
        }
        // The native Origin quad and its displayed border have the same
        // authored corners. Recompute from the source each time, never from
        // a preceding zoom, and leave the exact source/support data unchanged.
        for(std::size_t i=0;i<picking.triangle_references.size();++i) {
            const auto& ref=picking.triangle_references[i];
            const auto center=centers.find({ref.owner_id,ref.semantic_key,ref.instance_path});
            if(center==centers.end())continue;
            for(std::size_t corner=0;corner<3;++corner) {
                const auto vertex=picking.triangles.at(3*i+corner);
                picking.vertices.at(vertex)=scaled(source.vertices.at(vertex),center->second);
            }
        }
        for(auto& axis:picking.axes)if(axis.reference.semantic_key.starts_with("origin:axis:"))axis.display_length*=value;
        index.emplace(picking);
        metadata.emplace(display,picking,nullptr,&*index);
    }
    [[nodiscard]] std::vector<ViewerCandidate> candidates(kernel::Vec3 origin,kernel::Vec3 direction,double tolerance,
            bool original_containers=false,bool original_faces=true,const PickingMetadata* context=nullptr,
            const ReferencePickQuery* query=nullptr) const {
        auto result=ordered_viewer_candidates(display,picking,origin,direction,tolerance,false,original_containers,original_faces,
            nullptr,&*index,{},&*metadata,context,query);
        std::erase_if(result,[&](const auto& candidate) {
            return candidate.kind!=CandidateKind::Vertex&&candidate.kind!=CandidateKind::Axis&&
                candidate.kind!=CandidateKind::Edge&&candidate.kind!=CandidateKind::Plane&&
                !(reference_only&&(candidate.kind==CandidateKind::Container||candidate.kind==CandidateKind::Face));
        });
        for(auto& candidate:result) {
            candidate.geometry=CandidateGeometry::OriginalReference;
            const bool point=candidate.kind==CandidateKind::Vertex||
                (candidate.kind==CandidateKind::Container&&(candidate.marker_derived||candidate.semantic_key=="point"||candidate.semantic_key=="solid"));
            const bool axis=candidate.kind==CandidateKind::Axis||
                (candidate.kind==CandidateKind::Container&&candidate.semantic_key=="axis");
            const bool face=candidate.kind==CandidateKind::Face;
            // Filtering invisible plane borders changes local edge slots.
            // Remap by exact identity to the unchanged native source packet.
            if(reference_only&&!point&&!axis&&!face&&candidate.geometry_index<picking.edges.size()) {
                const auto& edge=picking.edges[candidate.geometry_index];
                const auto found=std::ranges::find(source.edges,edge.reference,&kernel::ViewerEdge::reference);
                if(found!=source.edges.end())candidate.geometry_index=static_cast<std::size_t>(found-source.edges.begin());
            }
            candidate.geometry_index+=point?prefix[4]:axis?prefix[5]:face?prefix[2]:prefix[3];
        }
        // Display/reference copies offer the same authored support. Keep the
        // first exact identity once in this command-owned layer.
        std::set<std::tuple<CandidateKind,std::string,std::string,std::string>> seen;
        std::erase_if(result,[&](const auto& candidate) {
            return !seen.emplace(candidate.kind,candidate.owner_id,candidate.semantic_key,candidate.instance_path).second;
        });
        return result;
    }
};
}
