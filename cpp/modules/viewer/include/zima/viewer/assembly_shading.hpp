#pragma once
#include <zima/viewer/shading.hpp>
#include <zima/kernel/assembly_packet_jobs.hpp>
#include <bit>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <tuple>

namespace zima::viewer {
// Reuse only independently shaded immutable Assembly leaves. Composition is
// evidence to validate, never an alternative mathematical or display model:
// edited/filtered/rollback packets must match the actual View before reuse.
class AssemblyShading {
    struct Prepared {
        std::shared_ptr<const kernel::ViewerMesh> source;
        std::shared_ptr<const std::vector<float>> vertices;
    };
    std::unordered_map<const kernel::ViewerMesh*,Prepared> prepared_;
    using Face=std::tuple<std::string_view,std::string_view,std::string_view>;
    struct Hash {
        std::size_t operator()(const Face& face) const {
            auto result=std::hash<std::string_view>{}(std::get<0>(face));
            for(const auto part:{std::get<1>(face),std::get<2>(face)})
                result^=std::hash<std::string_view>{}(part)+0x9e3779b9+(result<<6)+(result>>2);
            return result;
        }
    };
    std::size_t reused_{},built_{};
public:
    [[nodiscard]] std::size_t reused_triangles() const {return reused_;}
    [[nodiscard]] std::size_t built_triangles() const {return built_;}
    [[nodiscard]] std::optional<std::vector<float>> prepare(const kernel::ViewerMesh& mesh) {
        reused_=built_=0;
        const auto fallback=[&]() ->std::optional<std::vector<float>> {prepared_.clear();return {};};
        if(mesh.assembly_packets.empty()||mesh.triangles.size()%3)return fallback();
        std::size_t vertices{},triangles{},packet_index{};
        std::unordered_map<Face,std::size_t,Hash> face_packets;
        const auto same_point=[](const auto& a,const auto& b) {
            return std::bit_cast<std::uint64_t>(a.x)==std::bit_cast<std::uint64_t>(b.x)&&
                std::bit_cast<std::uint64_t>(a.y)==std::bit_cast<std::uint64_t>(b.y)&&
                std::bit_cast<std::uint64_t>(a.z)==std::bit_cast<std::uint64_t>(b.z);
        };
        for(const auto& packet:mesh.assembly_packets) {
            if(!packet||packet->triangles.size()%3||vertices>mesh.vertices.size()||triangles>mesh.triangles.size()||
                    packet->vertices.size()>mesh.vertices.size()-vertices||
                    packet->triangles.size()>mesh.triangles.size()-triangles||
                    packet->triangle_references.size()<packet->triangles.size()/3)return fallback();
            if(!std::equal(packet->vertices.begin(),packet->vertices.end(),mesh.vertices.begin()+vertices,same_point))return fallback();
            for(std::size_t i=0;i<packet->triangles.size();++i)
                if(packet->triangles[i]>=packet->vertices.size()||mesh.triangles[triangles+i]!=vertices+packet->triangles[i])return fallback();
            const kernel::FaceReference* previous{};
            for(std::size_t i=0;i<packet->triangles.size()/3;++i) {
                const auto& face=packet->triangle_references[i];
                if(!face.valid()||triangles/3+i>=mesh.triangle_references.size()||
                        face!=mesh.triangle_references[triangles/3+i])return fallback();
                if(!previous||face!=*previous) {
                    const auto [it,inserted]=face_packets.emplace(Face{face.owner_id,face.semantic_key,face.instance_path},packet_index);
                    // Same-face vertex fans may cross packet boundaries. Keep
                    // the complete ordinary solver for that unsupported split.
                    if(!inserted&&it->second!=packet_index)return fallback();
                }
                previous=&face;
            }
            vertices+=packet->vertices.size();triangles+=packet->triangles.size();++packet_index;
        }
        if(vertices!=mesh.vertices.size()||triangles!=mesh.triangles.size())return fallback();
        // Validation above excludes faces shared across packets. Each missing
        // packet can therefore use the ordinary solver in isolation, preserving
        // the original triangle order within every normal sum.
        std::vector<Prepared> ordered;
        ordered.reserve(mesh.assembly_packets.size());
        std::vector<std::size_t> missing;
        for(const auto& packet:mesh.assembly_packets) {
            if(packet->triangles.empty())continue;
            const auto prior=prepared_.find(packet.get());
            if(prior!=prepared_.end()) {
                ordered.push_back(prior->second);
                reused_+=packet->triangles.size()/3;
            } else {
                missing.push_back(ordered.size());
                ordered.push_back({packet,{}});
                built_+=packet->triangles.size()/3;
            }
        }
        const bool parallel=!std::getenv("ZIMA_SERIAL_VIEWER_PREPARATION")&&
            (std::getenv("ZIMA_FORCE_VIEWER_PREPARATION_THREADS")||
                (built_>=131072&&missing.size()>=8&&std::thread::hardware_concurrency()>=4));
        kernel::detail::prepare_assembly_packets(missing,parallel,[&](std::size_t i) {
            auto& leaf=ordered[i];
            leaf.vertices=std::make_shared<const std::vector<float>>(shaded_triangle_vertices(*leaf.source));
        });
        decltype(prepared_) next;
        next.reserve(ordered.size());
        std::vector<float> result;result.reserve(mesh.triangles.size()*6);
        for(auto& leaf:ordered) {
            result.insert(result.end(),leaf.vertices->begin(),leaf.vertices->end());
            const auto* key=leaf.source.get();
            next.emplace(key,std::move(leaf));
        }
        prepared_=std::move(next);
        return result;
    }
};
} // namespace zima::viewer
