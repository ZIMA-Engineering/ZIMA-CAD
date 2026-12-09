#pragma once
#include "assembly_descendant_annotations.hpp"
#include <zima/document/history_reference_view.hpp>

namespace zima::app {
// Used only while publishing/loading a complete native base. Exact ownership
// separates authored wire/datum annotations; no distance or tessellation test
// classifies material. Native source snapshots are never modified.
inline auto assembly_annotation_owners(const kernel::ViewerMesh& annotations) {
    std::set<kernel::ObjectEnvelopeKey> owners;
    const auto reference=[&](const auto& r){owners.emplace(r.owner_id,r.instance_path);};
    const auto geometry=[&](const auto& mesh) {
        for(const auto& r:mesh.triangle_references)reference(r);
        for(const auto& e:mesh.edges)reference(e.reference);
        for(const auto& p:mesh.points)reference(p.reference);
        for(const auto& a:mesh.axes)reference(a.reference);
    };
    geometry(annotations);geometry(annotations.original_references);
    for(const auto& d:annotations.dimensions)reference(d.reference);
    for(const auto& c:annotations.constraint_markers)reference(c.reference);
    for(const auto& i:annotations.images)reference(i.reference);
    return owners;
}
inline void remove_assembly_annotations(kernel::ViewerReferenceGeometry& geometry,
        const kernel::ViewerMesh& annotations) {
    const auto owners=assembly_annotation_owners(annotations);
    if(!owners.empty())document::history_reference_detail::retain(geometry,owners,false);
}
inline void remove_assembly_annotations(kernel::ViewerMesh& material,const kernel::ViewerMesh& annotations) {
    if(!annotations.vertices.empty()||!annotations.triangles.empty()||!annotations.triangle_references.empty())
        throw std::logic_error("Assembly annotation split cannot remove material geometry");
    const auto owners=assembly_annotation_owners(annotations);
    if(owners.empty())return;
    const auto selected=[&](const auto& item){return owners.contains({item.reference.owner_id,item.reference.instance_path});};
    std::erase_if(material.edges,selected);std::erase_if(material.points,selected);std::erase_if(material.axes,selected);
    std::erase_if(material.dimensions,selected);std::erase_if(material.constraint_markers,selected);std::erase_if(material.images,selected);
    document::history_reference_detail::retain(material.original_references,owners,false);
    auto frames=owners;
    for(const auto& [key,frame]:annotations.annotation_frames)frames.insert(key);
    const auto display_owner=[&](const auto& item) {
        if constexpr(requires{item.display_owner_id;})if(!item.display_owner_id.empty())
            frames.emplace(item.display_owner_id,item.reference.instance_path);
    };
    for(const auto& item:annotations.edges)display_owner(item);
    for(const auto& item:annotations.points)display_owner(item);
    for(const auto& item:annotations.axes)display_owner(item);
    std::erase_if(material.annotation_frames,[&](const auto& frame){return frames.contains(frame.first);});
}
inline void separate_descendant_reference_packets(const workspace::Workspace& live,
        const std::vector<DescendantAnnotationSource>& nodes,const assembly::AssemblyDocument& doc,
        const std::filesystem::path& parent_file,std::vector<AssemblyReferenceSnapshot::Nested>& packets) {
    std::set<std::string> visited;
    const auto visit=[&](const auto& self,const auto& nodes,const auto& doc,const auto& parent_file)->void {
        for(std::size_t i=0;i<nodes.size();++i) {
            const auto& node=nodes[i];const auto& item=doc.components[i];
            if(!node.separated_existing||item.source_kind!=assembly::ComponentSourceKind::Assembly||
                    !visited.insert(item.source_document_id).second)continue;
            const auto packet=std::ranges::find_if(packets,[&](const auto& candidate) {
                return candidate.document_id==node.document_id&&candidate.source.shares_with(node.source);
            });
            // Unchanged native sources retain their already separated packet.
            // Splitting it again copies and scans all material references and
            // then appends the identical annotation suffix a second time.
            if(packet==packets.end()||packet->material_reference_counts)continue;
            const auto file=annotation_source_file(item,parent_file);
            const auto& source=*annotation_assembly_source(live,item,file);
            auto annotations=descendant_annotation_delta(live,node.children,source,file);
            document::append_component_mesh(annotations,source.construction_viewer_mesh());
            remove_assembly_annotations(packet->writable_references(),annotations);
            packet->material_reference_counts=annotation_reference_counts(packet->references());
            annotations.original_references=assembly::scene_reference_geometry(source,std::move(annotations.original_references));
            kernel::ViewerMesh complete;complete.original_references=std::move(packet->writable_references());
            document::append_component_mesh(complete,annotations);packet->writable_references()=std::move(complete.original_references);
            self(self,node.children,source,file);
        }
    };
    visit(visit,nodes,doc,parent_file);
}
inline bool descendant_reference_packets_separated(const std::vector<DescendantAnnotationSource>& nodes,
        const std::vector<AssemblyReferenceSnapshot::Nested>& packets) {
    for(const auto& node:nodes) {
        if(!node.separated_existing)continue;
        const auto packet=std::ranges::find_if(packets,[&](const auto& candidate) {
            return candidate.document_id==node.document_id&&candidate.source.shares_with(node.source);
        });
        if(packet!=packets.end()&&!packet->material_reference_counts)return false;
        if(!descendant_reference_packets_separated(node.children,packets))return false;
    }
    return true;
}
}
