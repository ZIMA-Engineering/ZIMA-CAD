#pragma once
#include "assembly_annotation_split.hpp"
#include <zima/kernel/exact_surface.hpp>

namespace zima::app {
// Reuse only the displayed component material. Local wire/datum definitions and
// references are rebuilt separately; changed native source snapshots, frames,
// visibility or occurrence identity require a normal complete publication.
struct AssemblyAnnotationScene {
    std::shared_ptr<const int> identity;
    std::string document_id;
    std::size_t publication{};
    std::vector<assembly::OccurrenceSnapshot> occurrences;
    std::vector<kernel::BodySnapshot> sources;
    std::vector<DescendantAnnotationSource> descendants;
    std::optional<std::array<std::size_t,6>> material_reference_counts;
};

}
Q_DECLARE_METATYPE(std::shared_ptr<const zima::app::AssemblyAnnotationScene>)

namespace zima::app {
inline bool descendant_annotations_are_separate(const viewer::MeshView& view,const assembly::InstancePath& path) {
    const auto cached=view.property("assemblyAnnotationScene").value<std::shared_ptr<const AssemblyAnnotationScene>>();
    if(!cached||path.occurrence_ids.empty())return false;
    const auto* children=&cached->descendants;
    const DescendantAnnotationSource* selected{};
    for(const auto& id:path.occurrence_ids) {
        const auto node=std::ranges::find(*children,id,&DescendantAnnotationSource::occurrence_id);
        if(node==children->end())return false;
        selected=&*node;children=&node->children;
    }
    return selected&&selected->annotation_free;
}
inline bool current_assembly_annotation_material(const workspace::Workspace& live,
        const viewer::MeshView& view) {
    const auto* source=live.open_assembly(live.displayed_document_id());
    const auto cached=view.property("assemblyAnnotationScene")
        .value<std::shared_ptr<const AssemblyAnnotationScene>>();
    if(!source||!cached||cached->identity!=source->runtime_identity||
            cached->document_id!=live.displayed_document_id()||cached->publication!=view.base_mesh_revision())return false;
    const auto& doc=source->session.document();
    if(!supports_assembly_sketch_layer(doc)||cached->sources.size()!=doc.components.size()||
            cached->occurrences!=doc.occurrence_snapshot())return false;
    return current_descendant_annotation_material(live,cached->descendants,doc,source->path);
}
inline void mark_assembly_annotation_material(const workspace::Workspace& live,viewer::MeshView& view,
        std::optional<std::vector<DescendantAnnotationSource>> separated={}) {
    const auto* source=live.open_assembly(live.displayed_document_id());
    if(!source)return;
    auto next=std::make_shared<AssemblyAnnotationScene>();
    next->identity=source->runtime_identity;next->document_id=live.displayed_document_id();
    next->publication=view.base_mesh_revision();next->occurrences=source->session.document().occurrence_snapshot();
    for(const auto& component:source->session.document().components)next->sources.push_back(component.calculated_source);
    next->descendants=separated?std::move(*separated):capture_descendant_annotation_sources(live,source->session.document(),source->path);
    if(separated) {
        using Snapshot=std::shared_ptr<const AssemblyReferenceSnapshot>;
        auto current=view.property("preparedAssemblyReferences").value<Snapshot>();
        if(current&&current->prepared->nested) {
            if(descendant_reference_packets_separated(next->descendants,*current->prepared->nested)) {
                // Native source identity and internal frames were validated
                // when this packet was reused. Its annotation/material split
                // remains valid, including the exact material prefix lengths.
                capture_descendant_reference_counts(next->descendants,*current->prepared->nested);
                view.setProperty("assemblyNestedAnnotationReuseCount",
                    view.property("assemblyNestedAnnotationReuseCount").toULongLong()+1);
            } else {
                view.setProperty("preparedAssemblyReferences",QVariant{});
                auto snapshot=current.use_count()==1?std::const_pointer_cast<AssemblyReferenceSnapshot>(current):
                    std::make_shared<AssemblyReferenceSnapshot>(*current);
                current.reset();
                auto prepared=snapshot->prepared.use_count()==1?std::const_pointer_cast<AssemblyReferenceSnapshot::Prepared>(snapshot->prepared):
                    std::make_shared<AssemblyReferenceSnapshot::Prepared>(*snapshot->prepared);
                auto nested=prepared->nested.use_count()==1?std::const_pointer_cast<std::vector<AssemblyReferenceSnapshot::Nested>>(prepared->nested):
                    std::make_shared<std::vector<AssemblyReferenceSnapshot::Nested>>(*prepared->nested);
                separate_descendant_reference_packets(live,next->descendants,source->session.document(),source->path,*nested);
                capture_descendant_reference_counts(next->descendants,*nested);
                prepared->nested=std::move(nested);snapshot->prepared=std::move(prepared);
                view.setProperty("preparedAssemblyReferences",QVariant::fromValue(Snapshot{std::move(snapshot)}));
            }
        }
    }
    const auto prepared=view.property("preparedAssemblyReferences").value<std::shared_ptr<const AssemblyReferenceSnapshot>>();
    if(!separated&&prepared&&prepared->prepared->nested)
        capture_descendant_reference_counts(next->descendants,*prepared->prepared->nested);
    if(prepared&&prepared->source_identity==source->runtime_identity&&prepared->document_id==next->document_id&&
            prepared->publication==next->publication&&prepared->generation==source->session.data_generation())
        { const auto& r=prepared->prepared->geometry;
          next->material_reference_counts=std::array<std::size_t,6>{r.vertices.size(),r.triangles.size(),
              r.triangle_references.size(),r.edges.size(),r.points.size(),r.axes.size()}; }
    view.setProperty("assemblyAnnotationScene",QVariant::fromValue(std::shared_ptr<const AssemblyAnnotationScene>{std::move(next)}));
}

inline bool prepare_assembly_annotation_references(const workspace::Workspace& live,viewer::MeshView& view) {
    if(!current_assembly_annotation_material(live,view))return false;
    const auto cached=view.property("assemblyAnnotationScene").value<std::shared_ptr<const AssemblyAnnotationScene>>();
    if(!cached->material_reference_counts)return false;
    const auto* source=live.open_assembly(live.displayed_document_id());
    using Snapshot=std::shared_ptr<const AssemblyReferenceSnapshot>;
    auto previous=view.property("preparedAssemblyReferences").value<Snapshot>();
    if(!previous||previous->source_identity!=source->runtime_identity||
            previous->document_id!=live.displayed_document_id()||previous->publication!=view.base_mesh_revision())return false;
    const auto& counts=*cached->material_reference_counts;
    const auto valid_prefix=[&](const auto& r) {
        return r.vertices.size()>=counts[0]&&r.triangles.size()>=counts[1]&&r.triangle_references.size()>=counts[2]&&
            r.edges.size()>=counts[3]&&r.points.size()>=counts[4]&&r.axes.size()>=counts[5];
    };
    if(!valid_prefix(previous->prepared->geometry)||!valid_prefix(view.mesh().original_references))return false;
    // The oracle alternates exclusive ownership and a retained reader, covering
    // both transfer and copy without treating the copy's time as normal latency.
    Snapshot reader;
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ANNOTATION_REFERENCE_ORACLE")&&
            view.property("assemblyAnnotationReferenceReuseCount").toULongLong()%2)reader=previous;
    view.setProperty("preparedAssemblyReferences",QVariant{});
    std::shared_ptr<AssemblyReferenceSnapshot::Prepared> prepared;
    if(previous.use_count()==1&&previous->prepared.use_count()==1) {
        // All Prepared objects are allocated mutable, then published through
        // const snapshots. Disconnect publication and prove exclusive ownership
        // before consuming one. No retained command/tab snapshot is modified.
        prepared=std::const_pointer_cast<AssemblyReferenceSnapshot::Prepared>(previous->prepared);
        view.setProperty("assemblyAnnotationReferenceMoveCount",view.property("assemblyAnnotationReferenceMoveCount").toULongLong()+1);
    } else {
        prepared=std::make_shared<AssemblyReferenceSnapshot::Prepared>(*previous->prepared);
        view.setProperty("assemblyAnnotationReferenceCopyCount",view.property("assemblyAnnotationReferenceCopyCount").toULongLong()+1);
    }
    previous.reset();
    if(reader&&prepared.get()==reader->prepared.get())throw std::runtime_error("Assembly reference reuse changed a retained reader");
    // Components and their native frames were checked above. Keep the exact
    // transformed material supports and replace the annotation suffix in this
    // root frame. Changed nested annotation packets are updated separately
    // below. No face support is inferred from display tessellation.
    auto& next=prepared->geometry;
    next.vertices.resize(counts[0]);next.triangles.resize(counts[1]);
    // Removing the annotation suffix preserves all packed material records.
    next.triangle_references.truncate(counts[2]);
    next.edges.resize(counts[3]);next.points.resize(counts[4]);next.axes.resize(counts[5]);
    const auto& displayed=view.mesh().original_references;
    // Reserve only buffers that actually receive an annotation suffix. Empty
    // tails after a Part change must not copy millions of material references
    // merely to leave room for a Sketch that has not been authored.
    if(displayed.vertices.size()>counts[0])next.vertices.reserve(counts[0]+256);
    if(displayed.triangles.size()>counts[1])next.triangles.reserve(counts[1]+768);
    if(displayed.triangle_references.size()>counts[2])next.triangle_references.reserve(counts[2]+256);
    if(displayed.edges.size()>counts[3])next.edges.reserve(counts[3]+256);
    if(displayed.points.size()>counts[4])next.points.reserve(counts[4]+256);
    if(displayed.axes.size()>counts[5])next.axes.reserve(counts[5]+128);
    kernel::ViewerMesh suffix;
    auto& r=suffix.original_references;
    r.vertices.assign(displayed.vertices.begin()+counts[0],displayed.vertices.end());
    r.triangles.assign(displayed.triangles.begin()+counts[1],displayed.triangles.end());
    for(auto& index:r.triangles)index-=static_cast<std::uint32_t>(counts[0]);
    r.triangle_references.assign(displayed.triangle_references.begin()+counts[2],displayed.triangle_references.end());
    r.edges.assign(displayed.edges.begin()+counts[3],displayed.edges.end());
    r.points.assign(displayed.points.begin()+counts[4],displayed.points.end());
    r.axes.assign(displayed.axes.begin()+counts[5],displayed.axes.end());
    r=assembly::scene_reference_geometry(source->session.document(),std::move(r));
    kernel::ViewerMesh complete;complete.original_references=std::move(next);
    document::append_component_mesh(complete,suffix);next=std::move(complete.original_references);
    const bool changed_nested=prepared->nested&&std::ranges::any_of(source->session.document().components,[&](const auto& component) {
        if(component.source_kind!=assembly::ComponentSourceKind::Assembly)return false;
        const auto packet=std::ranges::find(*prepared->nested,component.source_document_id,&AssemblyReferenceSnapshot::Nested::document_id);
        return packet!=prepared->nested->end()&&!packet->source.shares_with(component.calculated_source);
    });
    if(changed_nested) {
        auto nested=prepared->nested.use_count()==1
            ?std::const_pointer_cast<std::vector<AssemblyReferenceSnapshot::Nested>>(prepared->nested)
            :std::make_shared<std::vector<AssemblyReferenceSnapshot::Nested>>(*prepared->nested);
        update_descendant_reference_packets(live,cached->descendants,source->session.document(),source->path,*nested);
        prepared->nested=std::move(nested);
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ANNOTATION_REFERENCE_ORACLE")) {
        const auto expected=assembly::scene_reference_geometry(source->session.document(),displayed);
        const auto same_surface=[](const auto& a,const auto& b){return bool(a)==bool(b)&&(!a||*a==*b);};
        const auto face=[&](const auto& a,const auto& b) {
            return a==b&&same_surface(a.surface,b.surface)&&same_surface(a.contour_surface,b.contour_surface)&&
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
        const bool same=next.vertices==expected.vertices&&next.triangles==expected.triangles&&
            std::ranges::equal(next.triangle_references,expected.triangle_references,face)&&
            std::ranges::equal(next.edges,expected.edges,edge)&&
            std::ranges::equal(next.points,expected.points,[](const auto& a,const auto& b){return a.position==b.position&&a.reference==b.reference;})&&
            std::ranges::equal(next.axes,expected.axes,[](const auto& a,const auto& b){return a.point==b.point&&a.direction==b.direction&&a.display_length==b.display_length&&a.reference==b.reference;});
        if(!same)throw std::runtime_error("Retained Assembly annotation references differ from native full preparation");
    }
    auto snapshot=std::make_shared<AssemblyReferenceSnapshot>();
    snapshot->source_identity=source->runtime_identity;snapshot->document_id=live.displayed_document_id();
    snapshot->generation=source->session.data_generation();snapshot->publication=view.base_mesh_revision();
    snapshot->prepared=std::move(prepared);
    view.setProperty("preparedAssemblyReferences",QVariant::fromValue(std::shared_ptr<const AssemblyReferenceSnapshot>{std::move(snapshot)}));
    view.setProperty("assemblyAnnotationReferenceReuseCount",view.property("assemblyAnnotationReferenceReuseCount").toULongLong()+1);
    return true;
}
}
