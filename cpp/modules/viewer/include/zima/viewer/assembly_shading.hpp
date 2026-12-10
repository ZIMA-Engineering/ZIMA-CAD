#pragma once
#include <zima/viewer/shading.hpp>
#include <bit>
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
        decltype(prepared_) next;
        std::vector<float> result;result.reserve(mesh.triangles.size()*6);
        for(const auto& packet:mesh.assembly_packets) {
            if(packet->triangles.empty())continue;
            const auto prior=prepared_.find(packet.get());
            auto data=prior==prepared_.end()?std::make_shared<const std::vector<float>>(shaded_triangle_vertices(*packet)):
                prior->second.vertices;
            if(prior==prepared_.end())built_+=packet->triangles.size()/3;
            else reused_+=packet->triangles.size()/3;
            result.insert(result.end(),data->begin(),data->end());
            next.emplace(packet.get(),Prepared{packet,std::move(data)});
        }
        prepared_=std::move(next);
        return result;
    }
};
} // namespace zima::viewer
