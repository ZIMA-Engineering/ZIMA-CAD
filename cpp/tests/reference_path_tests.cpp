#include <zima/kernel/reference_path.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/kernel/exact_surface.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <unordered_set>
#include <vector>

using zima::kernel::ReferencePath;
using zima::kernel::ReferencePathPrefix;
static void check(bool ok,const char* message) { if(!ok)throw std::runtime_error(message); }
#include "indexed_reference_storage_contract.inc"
int main() {
    try {
        indexed_reference_storage_contract();
        const std::array<std::string,8> values{"", "/a", "/a/b", "/a/b/", "/a/bb",
            "/a/b/c/d/e/f/g/h/i/j/k/l/m", std::string("/a\0b",4), "/nested/\xC5\xBElu\xC5\xA5"};
        std::vector<ReferencePath> paths;
        for(const auto& text:values) {
            ReferencePath path(text),copy=path;
            check(path.shares_with(copy)&&path==text&&text==path,"Path copy lost exact identity");
            check(std::string(path)==text&&std::string_view(path)==std::string_view(text),"Path conversion changed bytes");
            check(nlohmann::json(path).is_string()&&nlohmann::json(path).get<std::string>()==text,"Path JSON is not the original string");
            const auto loaded=nlohmann::json::parse(nlohmann::json(path).dump()).get<ReferencePath>();
            check(loaded==path&&std::hash<ReferencePath>{}(loaded)==std::hash<ReferencePath>{}(path),"JSON roundtrip changed identity/hash");
            path=ReferencePath("/replacement");check(copy==text,"Path assignment modified its copied value");
            path.clear();check(path.empty()&&copy==text,"Path clear modified another handle");
            auto moved=std::move(copy);check(moved==text&&copy.empty(),"Path move did not retain value");
            paths.push_back(std::move(moved));
        }
        auto sorted=paths;std::ranges::sort(sorted);
        auto expected=std::vector<std::string>(values.begin(),values.end());std::ranges::sort(expected);
        for(std::size_t i=0;i<expected.size();++i)check(sorted[i]==expected[i],"Path lexical ordering changed");
        check(std::unordered_set<ReferencePath>(paths.begin(),paths.end()).size()==values.size(),"Distinct paths were merged");
        std::vector<ReferencePath> prefixed;
        {
            ReferencePathPrefix prefix("/root/");
            for(int pass=0;pass<3;++pass)for(const auto& path:paths)prefixed.push_back(prefix(path));
            for(std::size_t i=0;i<paths.size();++i) {
                check(prefixed[i]=="/root/"+values[i],"Prefix changed the concatenation contract");
                check(prefixed[i].shares_with(prefixed[i+paths.size()]),"Repeated suffix failed to share storage");
            }
        }
        for(std::size_t i=0;i<prefixed.size();++i)
            check(prefixed[i]=="/root/"+values[i%values.size()],"Prefix value did not outlive its temporary pool");
        const auto first=prefixed.front();prefixed.front()=ReferencePath("/new");
        check(first=="/root/"&&prefixed[paths.size()]==first,"Replacing one occurrence changed another");
        // Concurrent immutable readers own their handles; one thread replacing
        // its private copy must not affect another publication or Undo snapshot.
        std::array<bool,4> good{true,true,true,true};std::vector<std::thread> threads;
        for(std::size_t n=0;n<good.size();++n)threads.emplace_back([&,n,copy=paths]() mutable {
            for(int pass=0;pass<1000;++pass)for(std::size_t i=0;i<copy.size();++i) {
                auto local=copy[i];local=ReferencePath("/changed/"+std::to_string(pass));
                good[n]=good[n]&&copy[i]==values[i]&&local.starts_with("/changed/");
            }
        });
        for(auto& thread:threads)thread.join();
        check(std::ranges::all_of(good,[](bool ok){return ok;}),"Concurrent copies affected immutable paths");
        zima::kernel::FaceReference face{"0123456789abcdef0123456789abcdef","surface:trimmed:17","32:occurrence"};
        std::vector<zima::kernel::FaceReference> triangles(2048,face);
        const auto identity=nlohmann::json::array({face.owner_id,face.semantic_key,face.instance_path});
        check(identity==nlohmann::json::array({"0123456789abcdef0123456789abcdef","surface:trimmed:17","32:occurrence"}),
            "Face identity no longer serializes to the exact original strings");
        face.owner_id="another-owner";face.semantic_key="another-surface";face.instance_path="another-occurrence";
        for(const auto& tag:triangles) {
            check(tag!=face&&tag.instance_path.shares_with(triangles.front().instance_path),
                "Face tag copy lost immutable occurrence sharing");
            check(nlohmann::json::array({tag.owner_id,tag.semantic_key,tag.instance_path})==identity,
                "Replacing a face identity changed another triangle or snapshot");
        }
        auto different=triangles.front();different.owner_id="owner:other";
        check(different!=triangles.front(),"Different face owners were merged");
        different=triangles.front();different.semantic_key="surface:trimmed:18";
        check(different!=triangles.front(),"Different face semantic keys were merged");
        std::cout<<"Reference paths: exact bytes, JSON strings, lexical order, source lifetime, prefix sharing, replacement and concurrent snapshots passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
