#include <zima/viewer/assembly_shading.hpp>

static void verify_assembly_shading() {
    using namespace zima;
    using Packet=std::shared_ptr<const kernel::ViewerMesh>;
    const auto compose=[](const std::vector<Packet>& packets) {
        kernel::ViewerMesh mesh;mesh.assembly_packets=packets;
        for(const auto& packet:packets) {
            const auto offset=static_cast<std::uint32_t>(mesh.vertices.size());
            mesh.vertices.insert(mesh.vertices.end(),packet->vertices.begin(),packet->vertices.end());
            for(auto index:packet->triangles)mesh.triangles.push_back(offset+index);
            mesh.triangle_references.append_transformed(packet->triangle_references,[](auto&){});
        }
        return mesh;
    };
    std::size_t cases{};
    for(bool reverse:{false,true})for(double scale:{1.,1e-4,1e-7}) {
        std::vector<Packet> packets;
        for(unsigned occurrence=0;occurrence<4;++occurrence) {
            auto packet=std::make_shared<kernel::ViewerMesh>();
            for(unsigned ring=0;ring<2;++ring)for(unsigned j=0;j<24;++j) {
                const double angle=2*std::numbers::pi*j/24;
                packet->vertices.push_back({scale*std::cos(angle),scale*std::sin(angle),scale*ring});
            }
            for(unsigned j=0;j<24;++j) {
                const auto next=(j+1)%24;
                packet->triangles.insert(packet->triangles.end(),{j,next,j+24,next,next+24,j+24});
                kernel::FaceReference face{"same-owner","curved-face",std::to_string(occurrence)};
                packet->triangle_references.append_repeated(2,face);
            }
            if(reverse)for(std::size_t i=0;i<packet->triangles.size();i+=3)std::swap(packet->triangles[i],packet->triangles[i+2]);
            packets.push_back(packet);
        }
        viewer::AssemblyShading cache;
        const auto compare=[&](const auto& mesh) {
            const auto actual=cache.prepare(mesh);
            const auto expected=test::reference_shaded_triangle_vertices(mesh);
            require(actual&&actual->size()==expected.size(),"Assembly shading rejected complete native packets");
            require(std::memcmp(actual->data(),expected.data(),expected.size()*sizeof(float))==0,
                "Assembly shading changed original position/normal bytes");
            ++cases;
        };
        const auto original=compose(packets);compare(original);
        require(cache.built_triangles()==192&&cache.reused_triangles()==0,"Assembly shading did not prepare new leaves");
        compare(original);require(cache.built_triangles()==0&&cache.reused_triangles()==192,"Assembly shading rebuilt unchanged leaves");
        for(int edit=0;edit<5;++edit) {
            auto changed=std::make_shared<kernel::ViewerMesh>(*packets[1]);
            for(auto& point:changed->vertices){point.x+=17.;point.z=point.z*1.5+3;}
            packets[1]=changed;compare(compose(packets));
            require(cache.built_triangles()==48&&cache.reused_triangles()==144,"Changed leaf invalidated unrelated shading or retained stale geometry");
        }
        compare(original);compare(original);
        require(cache.reused_triangles()==192,"Repeated restore did not retain the restored immutable inputs");
        auto stale=original;stale.vertices[0].x+=1;
        require(!cache.prepare(stale),"Stale packet evidence accepted changed coordinates");
        stale=original;stale.triangles[0]=1;
        require(!cache.prepare(stale),"Stale packet evidence accepted changed indices");
        stale=original;stale.triangle_references[0].instance_path="different";
        require(!cache.prepare(stale),"Stale packet evidence accepted changed face identity");
        auto split=std::make_shared<kernel::ViewerMesh>(*packets[0]);
        require(!cache.prepare(compose({packets[0],split})),"One native face split across packets bypassed full smoothing");
        require(!cache.prepare(compose({packets[0],packets[0]})),"Repeated identical packet bypassed full smoothing");
        split->triangle_references[0]={};
        require(!cache.prepare(compose({split})),"Unreferenced crease fan bypassed full smoothing");
        compare(original);
    }
    std::cout<<"Assembly shading: "<<cases<<" byte-exact full/reused/changed/restore cases and stale/split/unreferenced rejection passed\n";
}
