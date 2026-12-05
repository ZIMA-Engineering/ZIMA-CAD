#include <zima/kernel/geometry_kernel.hpp>
#include <atomic>
#include <array>
#include <iostream>
#include <thread>

namespace {
void require(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
}
int main() {
    using namespace zima::kernel;
    try {
        BodyResult source;
        source.volume=12.;source.surface_area=34.;source.solid_present=true;
        source.source_fingerprint="current native source";
        source.mesh.vertices={{1.,2.,3.},{4.,5.,6.},{7.,8.,9.}};
        source.mesh.triangles={0,1,2};
        source.mesh.triangle_references.push_back({"feature","face","/occurrence"});
        source.mesh.original_references.vertices=source.mesh.vertices;
        source.mesh.original_references.triangles=source.mesh.triangles;
        source.mesh.original_references.triangle_references=source.mesh.triangle_references;
        const BodySnapshot eager{source};
        const auto immutable=std::make_shared<const ViewerMesh>(source.mesh);
        std::atomic<int> preparations{};
        auto pending=BodySnapshot::deferred_scene(source,[immutable,&preparations] {
            ++preparations;return *immutable;
        });
        auto retained=pending;
        require(pending.shares_with(retained)&&!pending.shares_with(eager),"Deferred snapshot identity changed on copy");
        require(preparations==0&&pending.scene_independent_data().volume==12.&&
            pending.scene_independent_data().surface_area==34.&&pending.scene_independent_data().has_solid()&&
            pending.scene_independent_data().source_fingerprint==source.source_fingerprint,
            "Metadata read materialized a scene or changed physical data");
        // Independent simultaneous consumers publish exactly one immutable
        // result; each ordinary access form must expose the same full packet.
        std::array<const BodyResult*,8> addresses{};
        std::vector<std::jthread> readers;
        for(std::size_t i=0;i<addresses.size();++i)readers.emplace_back([&,i,copy=retained] {
            addresses[i]=&copy.get();
        });
        readers.clear();
        require(preparations==1,"Concurrent readers prepared multiple scenes");
        for(const auto* value:addresses)require(value==&pending.get(),"Concurrent readers received different results");
        require(&static_cast<const BodyResult&>(retained)==&pending.get()&&retained.operator->()==&pending.get(),
            "A BodySnapshot access path omitted deferred geometry");
        require(retained->mesh.vertices==source.mesh.vertices&&retained->mesh.triangles==source.mesh.triangles&&
            retained->mesh.triangle_references==source.mesh.triangle_references&&
            retained->mesh.original_references.triangle_references==source.mesh.original_references.triangle_references,
            "Deferred scene changed exact coordinates, winding or reference identity");
        // Replacement and retained Undo-like copies must not change any old
        // reader, even when both snapshots originated in the same source.
        auto changed=source;changed.mesh.vertices.front().x=99.;
        pending=BodySnapshot{changed};
        require(retained->mesh.vertices.front().x==1.&&!pending.shares_with(retained),"Replacement mutated a retained snapshot");
        std::atomic<int> attempts{};
        auto retry=BodySnapshot::deferred_scene(source,[&] {
            if(++attempts==1)throw std::runtime_error("Expected preparation failure");
            return *immutable;
        });
        bool failed=false;
        try { static_cast<void>(retry.get()); } catch(const std::runtime_error&) { failed=true; }
        require(failed&&attempts==1&&retry.scene_independent_data().volume==12.,"Failed preparation published incomplete geometry");
        require(retry->mesh.vertices==source.mesh.vertices&&attempts==2,"Failed scene preparation could not retry");
        require(retry->mesh.vertices==source.mesh.vertices&&attempts==2,"Successful retry did not retain its result");
        std::atomic<int> child_calls{},parent_calls{};
        auto child=BodySnapshot::deferred_scene(source,[&] {++child_calls;return *immutable;});
        BodyResult aggregate;aggregate.volume=source.volume;aggregate.body_outputs.emplace("leaf",child);
        auto parent=BodySnapshot::deferred_scene(std::move(aggregate),[child,&parent_calls] {
            ++parent_calls;return child->mesh;
        });
        require(parent.scene_independent_data().body_outputs.at("leaf").shares_with(child)&&
            child_calls==0&&parent_calls==0,"Dependency traversal flattened deferred scenes");
        require(parent->mesh.vertices==source.mesh.vertices&&child_calls==1&&parent_calls==1,
            "Nested deferred source lost current child geometry");
        require(!eager.composed_scene_local_references()&&!retained.composed_scene_local_references(),
            "Ordinary or generic deferred packets gained unproven composition identity");
        int compositions=0;
        auto composed=BodySnapshot::composed_scene(source,[&]{++compositions;return *immutable;},
            viewer_mesh_topology(*immutable),source.mesh.original_references);
        require(composed.composed_scene_local_references()&&compositions==0&&
            composed.composed_scene_local_references()->vertices==source.mesh.original_references.vertices,
            "Reading local composition references flattened the scene");
        auto replacement=BodySnapshot{composed.get()};
        require(compositions==1&&!replacement.composed_scene_local_references(),
            "Replacing a composed packet retained an invalid child/local decomposition proof");
        std::cout<<"Body snapshots: eager/deferred metadata, concurrent readers, replacement, failure retry and nested sources passed\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
