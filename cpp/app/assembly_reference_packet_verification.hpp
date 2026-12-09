#pragma once
#include "assembly_scene_reference.hpp"
#include <zima/kernel/exact_surface.hpp>

namespace zima::app {
inline void verify_assembly_reference_packets(const workspace::Workspace& live,const viewer::MeshView& view) {
    const auto cached=view.property("preparedAssemblyReferences").value<std::shared_ptr<const AssemblyReferenceSnapshot>>();
    const auto check=[](bool ok){if(!ok)throw std::runtime_error("Incremental Assembly exact-reference packet differs from full native preparation");};
    check(bool(cached));
    const auto same_value=[](const auto& a,const auto& b){return bool(a)==bool(b)&&(!a||*a==*b);};
    const auto face=[&](const auto& a,const auto& b) {
        return a==b&&same_value(a.surface,b.surface)&&same_value(a.contour_surface,b.contour_surface)&&
            kernel::same_exact_surface(a.exact_surface,b.exact_surface)&&a.measured_area==b.measured_area&&
            a.sheet_role==b.sheet_role&&a.sheet_thickness==b.sheet_thickness&&a.sheet_owner==b.sheet_owner&&
            a.surface_result==b.surface_result&&a.display_owner_id==b.display_owner_id;
    };
    const auto edge=[&](const auto& a,const auto& b) {
        return a.reference==b.reference&&a.points==b.points&&a.exact_spline==b.exact_spline&&
            a.measured_length==b.measured_length&&a.edge_treatment_side_directions==b.edge_treatment_side_directions&&
            std::ranges::equal(a.edge_treatment_side_references,b.edge_treatment_side_references,face)&&
            a.edge_treatment_endpoint_references==b.edge_treatment_endpoint_references;
    };
    const auto equivalent=[&](const auto& a,const auto& b) {
        check(a.vertices==b.vertices&&a.triangles==b.triangles&&std::ranges::equal(a.triangle_references,b.triangle_references,face)&&
            std::ranges::equal(a.edges,b.edges,edge)&&std::ranges::equal(a.points,b.points,[](const auto& x,const auto& y){return x.position==y.position&&x.reference==y.reference;})&&
            std::ranges::equal(a.axes,b.axes,[](const auto& x,const auto& y){return x.point==y.point&&x.direction==y.direction&&x.display_length==y.display_length&&x.reference==y.reference;}));
    };
    const auto* root=live.open_assembly(cached->document_id);
    check(root&&cached->generation==root->session.data_generation()&&cached->publication==view.base_mesh_revision());
    equivalent(cached->prepared->geometry,assembly::scene_reference_geometry(root->session.document(),view.mesh().original_references));
    std::map<std::string,const assembly::AssemblyDocument*> sources;
    const auto collect=[&](const auto& self,const auto& parent,const std::filesystem::path& file)->void {
        for(const auto& item:parent.components) {
            if(item.source_kind!=assembly::ComponentSourceKind::Assembly||item.source_missing||sources.contains(item.source_document_id))continue;
            auto path=item.source_path;if(path.is_relative())path=file.parent_path()/path;
            const auto* opened=live.open_assembly(item.source_document_id);
            const auto* doc=opened?&opened->session.document():live.cached_assembly_source_document(path,item.source_document_id);
            check(doc);sources.emplace(item.source_document_id,doc);self(self,*doc,path);
        }
    };
    collect(collect,root->session.document(),root->path);
    for(const auto& packet:*cached->prepared->nested) {
        check(sources.contains(packet.document_id));
        equivalent(packet.references(),assembly::scene_reference_geometry(*sources.at(packet.document_id),packet.source->mesh.original_references));
    }
}
}
