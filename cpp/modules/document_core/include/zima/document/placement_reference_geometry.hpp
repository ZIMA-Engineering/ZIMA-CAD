#pragma once
#include <zima/document/placement_types.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string_view>
#include <tuple>

namespace zima::document {
inline std::vector<kernel::PlacementRoutePiece> placement_route_for_reference(
        const ConstructionReference& route,const kernel::ViewerReferenceGeometry& geometry) {
    if (route.semantic_key.starts_with(kernel::placement_route_prefix))
        return kernel::placement_route_pieces(geometry.edges,route.owner_id,route.semantic_key,route.instance_path);
    if (!kernel::is_placement_route_member(route.semantic_key)) return {};
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& value) {
        const auto& ref=value.reference;
        return ref.owner_id==route.owner_id && ref.semantic_key==route.semantic_key &&
            ref.instance_path==route.instance_path && kernel::has_exact_placement_route_geometry(value);
    });
    return edge!=geometry.edges.end() ? std::vector<kernel::PlacementRoutePiece>{{&*edge,false}} :
        std::vector<kernel::PlacementRoutePiece>{};
}

// Entry-scoped, disposable lookup of persisted geometry. The owner must rebuild
// this index when the source changes. Solvers still consume ordinary packets;
// selection retains every matching entity in its original traversal order.
class PlacementReferenceGeometryIndex {
    using Key = std::tuple<std::string_view, std::string_view, std::string_view>;
    using OwnedKey = std::tuple<std::string, std::string, std::string>;
    enum class Kind { Face, Edge, Point, Axis };
    struct Run { std::size_t hash, first, last; Kind kind; };
    struct Entries { std::vector<std::size_t> faces, edges, points, axes; };
    const kernel::ViewerReferenceGeometry* source_;
    // Store positions, never pointers/views into reallocatable source vectors.
    // Appending geometry preserves the existing index snapshot. Replacing or
    // reordering its indexed identities still requires rebuilding, as before.
    std::array<std::size_t,4> source_counts_;
    mutable std::vector<Run> entries_;
    mutable bool entries_ready_{};
    std::optional<std::set<OwnedKey>> requested_keys_;
    mutable std::map<OwnedKey,std::vector<Run>> matches_;
    mutable std::map<OwnedKey,std::vector<std::size_t>> route_edges_;
    template<class R> static Key key(const R& ref) {
        return {ref.instance_path, ref.owner_id, ref.semantic_key};
    }
    static std::size_t hash(const Key& value) {
        std::size_t result=std::hash<std::string_view>{}(std::get<0>(value));
        const auto combine=[&](std::string_view part) {
            result^=std::hash<std::string_view>{}(part)+0x9e3779b9+(result<<6)+(result>>2);
        };
        combine(std::get<1>(value));
        return result;
    }
    Key key(const Run& entry) const {
        switch(entry.kind) {
        case Kind::Face: return key(source_->triangle_references[entry.first]);
        case Kind::Edge: return key(source_->edges[entry.first].reference);
        case Kind::Point: return key(source_->points[entry.first].reference);
        case Kind::Axis: return key(source_->axes[entry.first].reference);
        }
        return {};
    }
    auto equal_hashes(const Key& identity) const {
        if(!entries_ready_)build_entries(nullptr);
        const auto value=hash(identity);
        const auto first=std::lower_bound(entries_.begin(),entries_.end(),value,
            [](const Run& entry,std::size_t hash){return entry.hash<hash;});
        const auto last=std::upper_bound(first,entries_.end(),value,
            [](std::size_t hash,const Run& entry){return hash<entry.hash;});
        return std::pair{first,last};
    }
    const std::vector<Run>& matching(const Key& identity) const {
        const OwnedKey owned(identity);
        auto [cached,created]=matches_.try_emplace(owned);
        if(!created)return cached->second;
        if(requested_keys_&&!requested_keys_->contains(owned))return cached->second;
        const auto [first,last]=equal_hashes(identity);
        for(auto entry=first;entry!=last;++entry) {
            const auto group=key(*entry);
            if(std::get<0>(group)!=std::get<0>(identity)||std::get<1>(group)!=std::get<1>(identity))continue;
            Run run=*entry;
            for(auto i=run.first;i<run.last;) {
                run.first=i;
                if(key(run)!=identity){++i;continue;}
                const auto begin=i++;
                while(i<entry->last) {run.first=i;if(key(run)!=identity)break;++i;}
                cached->second.push_back({entry->hash,begin,i,entry->kind});
            }
        }
        return cached->second;
    }
    bool indexed(const Key& identity) const {
        return !matching(identity).empty();
    }
    const std::vector<std::size_t>& route_edges(const ConstructionReference& ref) const {
        auto [entry,created]=route_edges_.try_emplace(OwnedKey(key(ref)));
        if (created) {
            const auto pieces=placement_route_for_reference(ref,*source_);
            for (const auto& piece:pieces)
                entry->second.push_back(static_cast<std::size_t>(piece.edge-source_->edges.data()));
        }
        return entry->second;
    }
    void build_entries(const std::vector<ConstructionReference>* requested) const {
        const auto& source=*source_;
        entries_.clear();
        using Owner=std::pair<std::string_view,std::string_view>;
        const auto owner=[](const Key& k){return Owner{std::get<0>(k),std::get<1>(k)};};
        std::set<Owner> wanted;
        if(requested)for(const auto& ref:*requested)wanted.insert(owner(key(ref)));
        const auto append=[&](const auto& values,Kind kind,auto reference) {
            const auto count=source_counts_[static_cast<std::size_t>(kind)];
            for(std::size_t first=0;first<count;) {
                const auto identity=key(reference(values[first]));
                auto last=first+1;
                while(last<count&&owner(key(reference(values[last])))==owner(identity))++last;
                if(!requested||wanted.contains(owner(identity)))entries_.push_back({hash(identity),first,last,kind});
                first=last;
            }
        };
        append(source.triangle_references,Kind::Face,[](const auto& ref)->const auto&{return ref;});
        const auto reference=[](const auto& value)->const auto&{return value.reference;};
        append(source.edges,Kind::Edge,reference);
        append(source.points,Kind::Point,reference);
        append(source.axes,Kind::Axis,reference);
        // First prepare only occurrence/owner ranges, not a separate sorted
        // record for every edge and point in the assembly. A requested support
        // then inspects its owner's ranges once and retains exact matching
        // fragments. Hash collisions still require all three identity strings.
        std::sort(entries_.begin(),entries_.end(),[](const Run& a,const Run& b){return a.hash<b.hash;});
        entries_ready_=true;
    }
    PlacementReferenceGeometryIndex(const kernel::ViewerReferenceGeometry& source,
        const std::vector<ConstructionReference>* requested)
        : source_(&source),source_counts_{source.triangle_references.size(),source.edges.size(),
            source.points.size(),source.axes.size()} {
        // An empty selection needs no lookup. Delay the full index until the
        // first actual query, retaining construction-time source bounds even
        // if history preparation appends more geometry before that query.
        // A requested subset is built now, while its caller-owned keys exist.
        if(requested) {
            requested_keys_.emplace();
            for(const auto& ref:*requested)requested_keys_->insert(OwnedKey(key(ref)));
            build_entries(requested);
        }
    }
public:
    explicit PlacementReferenceGeometryIndex(const kernel::ViewerReferenceGeometry& source)
        : PlacementReferenceGeometryIndex(source,nullptr) {}
    PlacementReferenceGeometryIndex(const kernel::ViewerReferenceGeometry& source,
        const std::vector<ConstructionReference>& requested)
        : PlacementReferenceGeometryIndex(source,&requested) {}
    bool contains(const ConstructionReference& ref) const {
        return indexed(key(ref)) || kernel::find_edge_midpoint(*source_,ref).has_value() || (ref.semantic_key.starts_with(kernel::placement_route_prefix) &&
            !route_edges(ref).empty());
    }
    kernel::ViewerReferenceGeometry select(const std::vector<ConstructionReference>& refs) const {
        Entries selected;
        for(const auto& ref:refs) {
            const auto identity=key(ref);
            for(const auto& entry:matching(identity)) {
                const auto append=[&](auto& target){for(auto i=entry.first;i<entry.last;++i)target.push_back(i);};
                switch(entry.kind) {
                case Kind::Face: append(selected.faces);break;
                case Kind::Edge: append(selected.edges);break;
                case Kind::Point: append(selected.points);break;
                case Kind::Axis: append(selected.axes);break;
                }
            }
        }
        for (const auto& ref:refs) {
            if (!ref.semantic_key.starts_with(kernel::placement_route_prefix)) continue;
            const auto& edges=route_edges(ref);
            selected.edges.insert(selected.edges.end(),edges.begin(),edges.end());
        }
        const auto ordered=[](auto& values) {
            std::ranges::sort(values);values.erase(std::unique(values.begin(),values.end()),values.end());
        };
        ordered(selected.faces);ordered(selected.edges);ordered(selected.points);ordered(selected.axes);
        kernel::ViewerReferenceGeometry result;
        // Remap only storage indices. Values, face identities, analytic packets,
        // triangle winding and ordering are copied exactly, including signed zero.
        std::vector<std::uint32_t> vertices;
        for(const auto i:selected.faces) {
            // Some analytic-only construction packets intentionally omit mesh
            // storage. Preserve that established input without inventing it.
            if(i*3+2>=source_->triangles.size())return *source_;
            for(int c=0;c<3;++c) {
                const auto vertex=source_->triangles[i*3+c];
                if(vertex>=source_->vertices.size())return *source_;
                vertices.push_back(vertex);
            }
        }
        ordered(vertices);
        for(const auto i:vertices)result.vertices.push_back(source_->vertices.at(i));
        for(const auto i:selected.faces) {
            result.triangle_references.push_back(source_->triangle_references[i]);
            for(int c=0;c<3;++c)result.triangles.push_back(static_cast<std::uint32_t>(
                std::lower_bound(vertices.begin(),vertices.end(),source_->triangles[i*3+c])-vertices.begin()));
        }
        for(const auto i:selected.edges)result.edges.push_back(source_->edges[i]);
        for(const auto i:selected.points)result.points.push_back(source_->points[i]);
        for(const auto i:selected.axes)result.axes.push_back(source_->axes[i]);
        for(const auto& ref:refs)if(!indexed(key(ref)))
            if(const auto midpoint=kernel::find_edge_midpoint(*source_,ref))
                if(std::ranges::none_of(result.points,[&](const auto& p){return p.reference==midpoint->reference;}))
                    result.points.push_back(*midpoint);
        return result;
    }
};
} // namespace zima::document
