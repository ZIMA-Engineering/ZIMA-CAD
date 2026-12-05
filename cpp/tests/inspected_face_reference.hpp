#pragma once
#include <zima/kernel/boolean_face_ancestry.hpp>
#include <zima/viewer/picking.hpp>
#include <algorithm>

// Frozen pre-optimization inspection oracle, independent of production lookup.
namespace zima::test {
using namespace viewer;
inline std::vector<ViewerCandidate> inspected_face_candidates_reference(
    const kernel::ViewerMesh& mesh,const std::set<EdgeKey>& references,
    const std::vector<ViewerCandidate>& confirmed_faces) {
    // Confirmation only chooses a fragment of a requested reference. Without
    // references there is nothing to inspect, even if an old choice remains.
    // Avoid visiting every displayed/original triangle on ordinary tab return.
    if(references.empty())return {};
    const auto identity=[](const auto& face) {return EdgeKey{face.owner_id,face.semantic_key,face.instance_path};};
    const auto source_identity=[&](const auto& face) {
        auto key=identity(face);
        while(const auto parent=kernel::boolean_face_parent(key.semantic_key)) {
            key.owner_id=parent->first;key.semantic_key=parent->second;
        }
        return key;
    };
    std::vector<ViewerCandidate> result;
    std::set<EdgeKey> found,displayed_sources;
    const auto append=[&](const auto& geometry,CandidateGeometry kind) {
        for(std::size_t i=0;i<geometry.triangle_references.size();++i) {
            const auto& face=geometry.triangle_references[i];
            const auto key=identity(face),source=source_identity(face);
            if(i*3+2>=geometry.triangles.size()||face.semantic_key=="plane"||
                face.semantic_key.starts_with("origin:plane:"))continue;
            const auto requested=references.contains(key)?key:source;
            if(!references.contains(requested))continue;
            if(kind==CandidateGeometry::OriginalReference&&displayed_sources.contains(requested))continue;
            if(kind==CandidateGeometry::Display) {
                displayed_sources.insert(requested);
                // An in-session click keeps the exact fragment. Reopening
                // inspection uses all currently visible descendants of the source.
                const auto choice=std::ranges::find_if(confirmed_faces,[&](const auto& candidate) {
                    return source_identity(candidate)==requested&&std::ranges::any_of(mesh.triangle_references,
                        [&](const auto& current){return identity(current)==identity(candidate);});
                });
                if(choice!=confirmed_faces.end()&&identity(*choice)!=key)continue;
            }
            if(!found.insert(key).second)continue;
            result.push_back({CandidateKind::Face,0,i,face.owner_id,face.semantic_key,face.instance_path,kind});
        }
    };
    append(mesh,CandidateGeometry::Display);
    append(mesh.original_references,CandidateGeometry::OriginalReference);
    return result;
}

}
