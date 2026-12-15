#pragma once
#include <zima/kernel/geometry_kernel.hpp>

namespace zima::viewer {
// Copy the eligible solid faces of the persisted reference packet. Keep its
// indexed coordinates and complete immutable face records; the picker does not
// need three private vertices and three string copies for each triangle.
// Screen-sized helpers are appended separately after this static prefix.
inline void prepare_reference_face_packet(kernel::ViewerMesh& target,
        const kernel::ViewerReferenceGeometry& source,std::size_t face_count,
        bool omit_local_faces,std::size_t helper_count) {
    face_count=std::min({face_count,source.triangle_references.size(),source.triangles.size()/3});
    target.vertices.reserve(source.vertices.size()+helper_count*4);
    target.vertices.assign(source.vertices.begin(),source.vertices.end());
    target.triangles.clear();target.triangles.reserve(face_count*3+helper_count*6);
    target.triangle_references.clear();target.triangle_references.reserve_indexed(face_count+helper_count*2);
    const kernel::FaceReference* run=nullptr;
    std::size_t run_size{};
    const auto flush=[&] {
        if(run_size)target.triangle_references.append_repeated(run_size,*run);
        run_size=0;
    };
    for(std::size_t triangle=0;triangle<face_count;++triangle) {
        const auto& reference=source.triangle_references[triangle];
        if((omit_local_faces&&reference.instance_path.empty())||
                reference.semantic_key.starts_with("origin:plane:")||
                reference.semantic_key=="plane"||reference.semantic_key=="plane:end")continue;
        target.triangles.insert(target.triangles.end(),source.triangles.begin()+triangle*3,
            source.triangles.begin()+triangle*3+3);
        if(run!=&reference&&(!run||!kernel::SameFaceReferenceRecord{}(*run,reference))) {
            flush();run=&reference;
        }
        ++run_size;
    }
    flush();
}
} // namespace zima::viewer
