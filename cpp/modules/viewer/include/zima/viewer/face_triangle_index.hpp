#pragma once
#include <zima/viewer/picking.hpp>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace zima::viewer {
// A cut can shift every later triangle without changing any of its owners.
// Keep membership local to a contiguous occurrence, and resolve positions
// against the current mesh. No geometry or support data is retained here.
class FaceTriangleIndex {
    using Face = std::pair<std::string,std::string>;
    using Indices = std::vector<std::size_t>;
    struct Membership {
        std::map<Face,Indices> indices_by_face;
        // Map keys have stable addresses for the lifetime of this immutable block.
        struct Run { const Face* face; std::size_t end; };
        std::vector<Run> runs;

        Membership(const kernel::FaceReferenceArray& faces,std::size_t first,std::size_t end) {
            for(auto i=first;i<end;) {
                const auto& face=faces[i];
                auto group=indices_by_face.try_emplace({face.owner_id,face.semantic_key}).first;
                do { group->second.push_back(i++-first); }
                while(i<end && (&face==&faces[i] ||
                    (face.owner_id==faces[i].owner_id&&face.semantic_key==faces[i].semantic_key)));
                runs.push_back({&group->first,i-first});
            }
        }
        Membership(const Membership&)=delete;
        bool matches(const kernel::FaceReferenceArray& faces,std::size_t first,std::size_t end) const {
            if(end-first!=runs.back().end)return false;
            auto i=first;
            for(const auto& run:runs) {
                const kernel::FaceReference* previous{};
                for(;i<first+run.end;++i) {
                    const auto& face=faces[i];
                    if(previous==&face)continue;
                    if(run.face->first!=face.owner_id||run.face->second!=face.semantic_key)return false;
                    previous=&face;
                }
            }
            return true;
        }
    };
    struct Block { std::size_t first; std::shared_ptr<const Membership> members; };
    std::map<std::string,std::vector<Block>> paths_;
    std::size_t reused_{};
public:
    void update(const kernel::FaceReferenceArray& faces) {
        decltype(paths_) next;
        reused_=0;
        for(std::size_t first=0;first<faces.size();) {
            const auto& path=faces[first].instance_path;
            auto end=first+1;
            while(end<faces.size()&&(&faces[end]==&faces[end-1]||faces[end].instance_path==path))++end;
            auto& blocks=next[path];
            std::shared_ptr<const Membership> members;
            if(auto found=paths_.find(path);found!=paths_.end()&&blocks.size()<found->second.size()) {
                const auto& prior=found->second[blocks.size()].members;
                if(prior->matches(faces,first,end)) {
                    members=prior;
                    reused_+=end-first;
                }
            }
            if(!members)members=std::make_shared<Membership>(faces,first,end);
            blocks.push_back({first,std::move(members)});
            first=end;
        }
        paths_.swap(next);
    }
    [[nodiscard]] std::size_t reused_triangles() const { return reused_; }
    struct Selection {
        const Indices* local{};
        std::size_t offset{};
        Indices combined;
        std::size_t size() const { return combined.empty()?(local?local->size():0):combined.size(); }
        std::size_t operator[](std::size_t i) const { return combined.empty()?offset+(*local)[i]:combined[i]; }
    };
    [[nodiscard]] Selection lookup(const EdgeKey& key) const {
        Selection result;
        auto path=paths_.find(key.instance_path);
        if(path==paths_.end())return result;
        for(const auto& block:path->second) {
            auto it=block.members->indices_by_face.find({key.owner_id,key.semantic_key});
            if(it==block.members->indices_by_face.end())continue;
            if(!result.local) {
                result.local=&it->second;
                result.offset=block.first;
                continue;
            }
            // A second non-contiguous packet for this exact path and face.
            if(result.combined.empty())for(auto i:*result.local)result.combined.push_back(result.offset+i);
            for(auto i:it->second)result.combined.push_back(block.first+i);
        }
        return result;
    }
};
}
