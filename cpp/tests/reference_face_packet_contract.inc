#include <zima/viewer/reference_face_packet.hpp>
#include <bit>

static void verify_reference_face_packet() {
    using namespace zima;
    for(bool indexed:{false,true})for(bool omit_local:{false,true})
    for(std::size_t prefix:{0U,1U,7U,18U,100U})for(bool changed:{false,true}) {
        kernel::ViewerReferenceGeometry source;
        source.vertices={{-0.,0,0},{8,0,0},{0,6,0},{1000,2000,3000}};
        for(unsigned i=0;i<18;++i) {
            source.triangles.insert(source.triangles.end(),{0,1,2});
            kernel::FaceReference face{"owner","wall",i%2?"nested/occurrence":""};
            if(i%6==0)face.semantic_key="plane";
            if(i%6==1)face.semantic_key="plane:end";
            if(i%6==2)face.semantic_key="origin:plane:xy";
            face.measured_area=24.+i;face.display_owner_id="authored";
            face.surface=std::make_shared<const kernel::SurfaceGeometry>();
            face.sheet_thickness=i%3;face.surface_result=i%2;
            source.triangle_references.push_back(face);
        }
        if(indexed)source.triangle_references.compact();
        if(changed) {
            source.vertices[0]={-37,12,8};
            source.triangle_references[5].instance_path="different/occurrence";
        }
        kernel::ViewerMesh expected,actual;
        const auto count=std::min(prefix,source.triangle_references.size());
        for(std::size_t i=0;i<count;++i) {
            const auto& ref=std::as_const(source.triangle_references)[i];
            if((omit_local&&ref.instance_path.empty())||ref.semantic_key=="plane"||
                    ref.semantic_key=="plane:end"||ref.semantic_key.starts_with("origin:plane:"))continue;
            for(unsigned corner=0;corner<3;++corner) {
                expected.triangles.push_back(static_cast<std::uint32_t>(expected.vertices.size()));
                expected.vertices.push_back(source.vertices[source.triangles[i*3+corner]]);
            }
            expected.triangle_references.push_back(ref);
        }
        viewer::prepare_reference_face_packet(actual,source,prefix,omit_local,3);
        // Appending zoom-scaled helper faces must keep static records packed.
        const kernel::FaceReference helper{"origin","origin:plane:xy","helper/occurrence"};
        actual.triangle_references.append_repeated(2,helper);
        require(actual.triangle_references.indexed(),"Reference helper expanded static face records");
        require(actual.triangles.size()==expected.triangles.size(),"Reference filtering changed triangle order/count");
        for(std::size_t i=0;i<expected.triangle_references.size();++i)
            require(kernel::SameFaceReferenceRecord{}(std::as_const(actual.triangle_references)[i],
                std::as_const(expected.triangle_references)[i]),"Reference filtering changed exact supports or metadata");
        for(std::size_t i=0;i<expected.triangles.size();++i) {
            const auto a=actual.vertices[actual.triangles[i]],b=expected.vertices[expected.triangles[i]];
            require(std::bit_cast<std::uint64_t>(a.x)==std::bit_cast<std::uint64_t>(b.x)&&
                std::bit_cast<std::uint64_t>(a.y)==std::bit_cast<std::uint64_t>(b.y)&&
                std::bit_cast<std::uint64_t>(a.z)==std::bit_cast<std::uint64_t>(b.z),"Reference filtering changed exact triangle coordinates");
        }
        source.vertices[0]={999,999,999};source.triangle_references.clear();
        if(!expected.triangles.empty())require(actual.vertices[actual.triangles[0]].x==expected.vertices[0].x,
            "Reference picker coordinates alias mutable source");
    }
    std::cout<<"Reference face packet: 40 indexed/flat, prefix, local/occurrence and changed-source cases passed\n";
}
