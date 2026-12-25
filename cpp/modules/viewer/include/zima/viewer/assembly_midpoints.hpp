#pragma once
#include <zima/kernel/assembly_packet_jobs.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <numeric>
#include <ranges>

namespace zima::viewer {
// The first key of the ordinary midpoint order is the source owner. Keep
// every occurrence and every possible fragment of that owner together, in
// source order, so the existing ambiguity and duplicate rules apply intact.
inline std::vector<kernel::ViewerPoint> assembly_midpoints(
        const kernel::ViewerReferenceGeometry& geometry) {
    struct Group {
        std::vector<const kernel::ViewerEdge*> edges;
        std::vector<const kernel::ViewerPoint*> existing;
        std::vector<kernel::ViewerPoint> generated;
    };
    std::map<std::string_view,Group> owners;
    Group* group=nullptr;
    std::string_view previous;
    for(const auto& edge:geometry.edges) {
        const auto& id=edge.reference.owner_id;
        if(!group||previous!=id) {
            previous=id;
            group=&owners[id];
        }
        group->edges.push_back(&edge);
    }
    for(const auto& point:geometry.points) {
        if(!point.reference.semantic_key.starts_with(kernel::edge_midpoint_prefix))continue;
        if(auto item=owners.find(point.reference.owner_id);item!=owners.end())
            item->second.existing.push_back(&point);
    }
    std::vector<Group*> groups;
    groups.reserve(owners.size());
    for(auto& entry:owners)groups.push_back(&entry.second);
    std::vector<std::size_t> jobs(groups.size());
    std::iota(jobs.begin(),jobs.end(),0);
    kernel::detail::prepare_assembly_packets(jobs,true,[&](std::size_t index) {
        auto& current=*groups[index];
        const auto dereference=[](const auto* item)->const auto& {return *item;};
        auto source_edges=current.edges|std::views::transform(dereference);
        auto source_points=current.existing|std::views::transform(dereference);
        struct Packet {decltype(source_edges)& edges;decltype(source_points)& points;};
        current.generated=kernel::prepared_edge_midpoints(Packet{source_edges,source_points});
    });
    std::size_t count{};
    for(auto* item:groups)count+=item->generated.size();
    std::vector<kernel::ViewerPoint> result;
    result.reserve(count);
    for(auto* item:groups)std::ranges::move(item->generated,std::back_inserter(result));
    return result;
}
}
