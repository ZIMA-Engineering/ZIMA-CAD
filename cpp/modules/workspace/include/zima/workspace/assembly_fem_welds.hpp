#pragma once
#include <zima/workspace/assembly_fem_sources.hpp>
#include <algorithm>

namespace zima::workspace {
// Match the exact authored binding on the selected final Body. An occurrence
// may contain several Bodies, and the same Part may occur more than once.
inline bool assembly_fem_owns_face(const assembly::FemSourceSelection& source,
        const kernel::BodyResult& body,const assembly::WeldFace& face) {
    if(source.source_document_id!=face.document||
       source.instance_path!=assembly::InstancePath{{face.occurrence}}.encoded()+face.pattern_path)return false;
    const auto owns=[&](auto&& self,const kernel::BodyResult& value)->bool {
        for(const auto& row:value.kernel_faces)
            if(row.reference.owner_id==face.owner&&row.reference.semantic_key==face.key)return true;
        for(const auto& key:value.kernel_compound_bodies) {
            const auto found=value.body_outputs.find(key);
            if(found!=value.body_outputs.end()&&self(self,found->second.get()))return true;
        }
        return false;
    };
    return owns(owns,body);
}

template<class Bodies,class Geometry>
std::array<std::size_t,2> fem_weld_supports(const assembly::FemStudy& study,
        const assembly::Weld& weld,const Bodies& bodies,Geometry geometry) {
    std::array<std::size_t,2> indices{};
    for(unsigned side=0;side<2;++side) {
        const auto& face=weld.definition.faces[side];
        auto& index=indices[side];index=bodies.size();
        for(std::size_t i=0;i<bodies.size();++i) {
            const auto& body=bodies[i];
            if(!std::ranges::any_of(study.sources,[&](const auto& source){
                return source.instance_path==body.source.instance_path&&
                    source.source_document_id==body.source.source_document_id&&
                    (source.body_id.empty()||source.body_id==body.source.body_id);
            }))continue;
            if(!assembly_fem_owns_face(body.source,geometry(body),face))continue;
            if(index!=bodies.size())throw std::invalid_argument("The weld face belongs to multiple FEM Bodies.");
            index=i;
        }
        if(index==bodies.size())throw std::invalid_argument("Include both Bodies supporting the selected weld in the FEM study.");
        const auto& support=bodies[index];
        for(const auto& pair:weld.definition.continuation)
            if(!assembly_fem_owns_face(support.source,geometry(support),pair[side]))
                throw std::invalid_argument("Include both Bodies supporting the selected weld in the FEM study.");
    }
    const auto& a=bodies[indices[0]].source;
    const auto& b=bodies[indices[1]].source;
    for(const auto& bond:study.connections)
        if((bond.first==a&&bond.second==b)||(bond.first==b&&bond.second==a))
            throw std::invalid_argument("Remove the full bonded connection between the welded Bodies.");
    return indices;
}
}
