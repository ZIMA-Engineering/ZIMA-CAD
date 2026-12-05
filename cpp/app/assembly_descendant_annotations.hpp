#pragma once
#include "assembly_scene_reference.hpp"
#include <zima/assembly/scene_composition.hpp>
#include <zima/document/component_source.hpp>

namespace zima::app {
inline bool assembly_point_annotation(const assembly::AssemblyCut& cut) {
    return cut.definition.feature_kind==document::FeatureKind::Feature&&
        cut.definition.feature.type==document::FeatureType::Point&&
        !cut.definition.feature.shows_sketch();
}
inline bool supports_assembly_sketch_layer(const assembly::AssemblyDocument& doc) {
    return std::ranges::all_of(doc.constructions,[](const auto& object) {
            return object.kind==document::ConstructionKind::Point||object.kind==document::ConstructionKind::Axis||
                object.kind==document::ConstructionKind::Curve3D;
        })&&std::ranges::all_of(doc.cuts,assembly_point_annotation)&&doc.symbol_annotations.empty()&&
        doc.effective_history_cursor()==doc.complete_history_order().size()&&
        std::ranges::all_of(doc.components,[](const auto& component) {
            return !component.derived_copy&&component.placement_references.empty();
        })&&std::ranges::all_of(doc.sketch_containers,[](const auto& owner) {
            return owner.feature_kind==document::FeatureKind::Sketch;
        })&&std::ranges::all_of(doc.sketches,[&](const auto& sketch) {
            if(doc.find_sketch_container(sketch.owner_container_id))return true;
            const auto* cut=doc.find_cut(sketch.owner_container_id);
            return cut&&assembly_point_annotation(*cut);
        });
}
inline const document::PartDocument* annotation_part_source(const workspace::Workspace& live,
        const assembly::PartOccurrence& item,const std::filesystem::path& file) {
    if(const auto* opened=live.open_part(item.source_document_id))return &opened->session.document();
    return live.cached_part_source_document(file,item.source_document_id);
}
inline const assembly::AssemblyDocument* annotation_assembly_source(const workspace::Workspace& live,
        const assembly::PartOccurrence& item,const std::filesystem::path& file) {
    if(const auto* opened=live.open_assembly(item.source_document_id))return &opened->session.document();
    return live.cached_assembly_source_document(file,item.source_document_id);
}
inline std::filesystem::path annotation_source_file(const assembly::PartOccurrence& item,
        const std::filesystem::path& parent) {
    return item.source_path.is_relative()?parent.parent_path()/item.source_path:item.source_path;
}
inline std::optional<document::BodyHistory> annotation_part_material_scope(const document::PartDocument& doc) {
    if(doc.body_history.bodies().size()!=1||!doc.constructions.empty()||!doc.symbol_annotations.empty()||
            !std::ranges::all_of(doc.history,[](const auto& feature) {
                return feature.feature_kind==document::FeatureKind::ImportedStep||feature.feature_kind==document::FeatureKind::Sketch;
            }))return {};
    auto body=doc.body_history.bodies().front();
    if(!body.visible||body.suppressed||body.derived_copy||body.scale||body.link||body.kind()!=document::BodyKind::Material||
            body.cursor!=body.entries.size())return {};
    body.entries.clear();body.cursor=0;
    return body;
}
struct DescendantAnnotationSource {
    using MaterialFrame=std::tuple<std::string,document::ContainerOrigin,document::Placement,bool,bool,bool>;
    std::string occurrence_id,document_id;
    kernel::BodySnapshot source;
    bool annotation_free{};
    bool separated_existing{};
    std::optional<document::BodyHistory> part_scope;
    std::vector<MaterialFrame> material_frames;
    std::optional<std::array<std::size_t,6>> reference_counts;
    std::vector<DescendantAnnotationSource> children;
};
inline std::vector<DescendantAnnotationSource::MaterialFrame> annotation_material_frames(const document::PartDocument& doc) {
    std::vector<DescendantAnnotationSource::MaterialFrame> result;
    for(const auto& feature:doc.history)if(feature.feature_kind!=document::FeatureKind::Sketch)
        result.emplace_back(feature.id,feature.container_origin,feature.placement,feature.suppressed,
            feature.origin_point_visible,feature.origin_text_visible);
    return result;
}
inline std::vector<DescendantAnnotationSource> capture_descendant_annotation_sources(const workspace::Workspace& live,
        const assembly::AssemblyDocument& doc,const std::filesystem::path& parent_file,bool separate_existing=false) {
    std::vector<DescendantAnnotationSource> result;result.reserve(doc.components.size());
    for(const auto& item:doc.components) {
        DescendantAnnotationSource node{item.occurrence_id,item.source_document_id,item.calculated_source};
        const auto file=annotation_source_file(item,parent_file);
        if(item.source_kind==assembly::ComponentSourceKind::Part) {
            if(const auto* part=annotation_part_source(live,item,file)) {
                node.part_scope=annotation_part_material_scope(*part);
                node.material_frames=annotation_material_frames(*part);
                node.annotation_free=(separate_existing||part->sketches.empty())&&bool(node.part_scope);
            }
        } else if(item.source_kind==assembly::ComponentSourceKind::Assembly) {
            if(const auto* source=annotation_assembly_source(live,item,file)) {
                node.annotation_free=(separate_existing||(source->sketches.empty()&&source->constructions.empty()))&&supports_assembly_sketch_layer(*source);
                node.children=capture_descendant_annotation_sources(live,*source,file,separate_existing&&node.annotation_free);
            }
        }
        node.separated_existing=separate_existing&&node.annotation_free;
        result.push_back(std::move(node));
    }
    return result;
}
inline bool current_descendant_annotation_material(const workspace::Workspace& live,
        const std::vector<DescendantAnnotationSource>& cached,const assembly::AssemblyDocument& doc,
        const std::filesystem::path& parent_file) {
    if(cached.size()!=doc.components.size())return false;
    for(std::size_t i=0;i<cached.size();++i) {
        const auto& node=cached[i];const auto& item=doc.components[i];
        if(node.occurrence_id!=item.occurrence_id||node.document_id!=item.source_document_id)return false;
        if(node.source.shares_with(item.calculated_source))continue;
        if(!node.annotation_free)return false;
        const auto file=annotation_source_file(item,parent_file);
        if(item.source_kind==assembly::ComponentSourceKind::Part) {
            const auto* part=annotation_part_source(live,item,file);
            if(!part||node.part_scope!=annotation_part_material_scope(*part)||
                    node.material_frames!=annotation_material_frames(*part))return false;
            const auto& before=node.source.scene_independent_data();
            const auto& after=item.calculated_source.scene_independent_data();
            if(before.source_fingerprint.empty()||before.source_fingerprint!=after.source_fingerprint||
                    before.calculation_errors!=after.calculation_errors||before.body_outputs.empty()||
                    before.body_outputs.size()!=after.body_outputs.size())return false;
            for(const auto& [id,body]:before.body_outputs) {
                const auto found=after.body_outputs.find(id);
                if(found==after.body_outputs.end()||!found->second.shares_with(body))return false;
            }
        } else if(item.source_kind==assembly::ComponentSourceKind::Assembly) {
            const auto* source=annotation_assembly_source(live,item,file);
            if(!source||!supports_assembly_sketch_layer(*source)||
                    !current_descendant_annotation_material(live,node.children,*source,file))return false;
        } else return false;
    }
    return true;
}
inline kernel::ViewerMesh part_sketch_annotation_delta(const document::PartDocument& doc) {
    auto mesh=document::component_source(doc,{}).mesh;
    std::unordered_set<std::string> owners;
    for(const auto& sketch:doc.sketches) {
        owners.insert(sketch.id);owners.insert(sketch.owner_container_id);
        if(const auto* feature=doc.find_container(sketch.owner_container_id))owners.insert(feature->container_origin.id);
    }
    const auto unrelated=[&](const auto& item){return !owners.contains(item.reference.owner_id);};
    std::erase_if(mesh.edges,unrelated);std::erase_if(mesh.points,unrelated);std::erase_if(mesh.axes,unrelated);
    std::erase_if(mesh.dimensions,unrelated);std::erase_if(mesh.images,unrelated);std::erase_if(mesh.constraint_markers,unrelated);
    auto& refs=mesh.original_references;
    std::erase_if(refs.edges,unrelated);std::erase_if(refs.points,unrelated);std::erase_if(refs.axes,unrelated);
    kernel::ViewerReferenceGeometry selected;
    std::map<std::uint32_t,std::uint32_t> indices;
    for(std::size_t i=0;i<refs.triangle_references.size();++i)if(owners.contains(refs.triangle_references[i].owner_id)) {
        selected.triangle_references.push_back(refs.triangle_references[i]);
        for(std::size_t j=0;j<3;++j) {
            const auto index=refs.triangles.at(3*i+j);
            const auto [entry,inserted]=indices.emplace(index,static_cast<std::uint32_t>(selected.vertices.size()));
            if(inserted)selected.vertices.push_back(refs.vertices.at(index));
            selected.triangles.push_back(entry->second);
        }
    }
    refs.vertices=std::move(selected.vertices);refs.triangles=std::move(selected.triangles);
    refs.triangle_references=std::move(selected.triangle_references);
    mesh.annotation_frames.clear();return mesh;
}
inline kernel::ViewerMesh descendant_annotation_delta(const workspace::Workspace& live,
        const std::vector<DescendantAnnotationSource>& cached,const assembly::AssemblyDocument& doc,
        const std::filesystem::path& parent_file) {
    kernel::ViewerMesh result;
    const auto suppressed=doc.effectively_suppressed_occurrences();
    for(std::size_t i=0;i<cached.size();++i) {
        const auto& node=cached[i];const auto& item=doc.components[i];
        if(!item.visible||suppressed.contains(item.occurrence_id)||
                (!node.separated_existing&&node.source.shares_with(item.calculated_source)))continue;
        const auto file=annotation_source_file(item,parent_file);
        kernel::ViewerMesh local;
        if(item.source_kind==assembly::ComponentSourceKind::Part) {
            const auto& part=*annotation_part_source(live,item,file);
            if(part.sketches.empty())continue;
            local=part_sketch_annotation_delta(part);
        } else {
            const auto& source=*annotation_assembly_source(live,item,file);
            local=descendant_annotation_delta(live,node.children,source,file);
            if(!source.sketches.empty()||!source.constructions.empty()||!source.cuts.empty())
                document::append_component_mesh(local,source.construction_viewer_mesh());
        }
        assembly::append_occurrence_mesh(result,local,item);
    }
    result.annotation_frames.clear();return result;
}
inline std::array<std::size_t,6> annotation_reference_counts(const kernel::ViewerReferenceGeometry& r) {
    return {r.vertices.size(),r.triangles.size(),r.triangle_references.size(),r.edges.size(),r.points.size(),r.axes.size()};
}
inline void truncate_annotation_references(kernel::ViewerReferenceGeometry& r,const std::array<std::size_t,6>& c) {
    if(r.vertices.size()<c[0]||r.triangles.size()<c[1]||r.triangle_references.size()<c[2]||
            r.edges.size()<c[3]||r.points.size()<c[4]||r.axes.size()<c[5])
        throw std::logic_error("Annotation reference prefix is incomplete");
    r.vertices.resize(c[0]);r.triangles.resize(c[1]);r.triangle_references.resize(c[2]);
    r.edges.resize(c[3]);r.points.resize(c[4]);r.axes.resize(c[5]);
}
inline void capture_descendant_reference_counts(std::vector<DescendantAnnotationSource>& nodes,
        const std::vector<AssemblyReferenceSnapshot::Nested>& packets) {
    for(auto& node:nodes) {
        const auto packet=std::ranges::find_if(packets,[&](const auto& item) {
            return item.document_id==node.document_id&&item.source.shares_with(node.source);
        });
        if(packet!=packets.end())node.reference_counts=node.separated_existing&&packet->material_reference_counts
            ?*packet->material_reference_counts:annotation_reference_counts(packet->geometry);
        capture_descendant_reference_counts(node.children,packets);
    }
}
inline void update_descendant_reference_packets(const workspace::Workspace& live,
        const std::vector<DescendantAnnotationSource>& nodes,const assembly::AssemblyDocument& doc,
        const std::filesystem::path& parent_file,std::vector<AssemblyReferenceSnapshot::Nested>& packets,bool initialize=false) {
    for(std::size_t i=0;i<nodes.size();++i) {
        const auto& node=nodes[i];const auto& item=doc.components[i];
        if(item.source_kind!=assembly::ComponentSourceKind::Assembly||(initialize&&!node.separated_existing))continue;
        const auto packet=std::ranges::find(packets,node.document_id,&AssemblyReferenceSnapshot::Nested::document_id);
        if(packet==packets.end()||(!initialize&&packet->source.shares_with(item.calculated_source)))continue;
        if(!node.reference_counts)throw std::logic_error("Annotation reference source is missing");
        const auto file=annotation_source_file(item,parent_file);
        const auto& source=*annotation_assembly_source(live,item,file);
        auto delta=descendant_annotation_delta(live,node.children,source,file);
        document::append_component_mesh(delta,source.construction_viewer_mesh());
        delta.original_references=assembly::scene_reference_geometry(source,std::move(delta.original_references));
        truncate_annotation_references(packet->geometry,*node.reference_counts);
        kernel::ViewerMesh complete;complete.original_references=std::move(packet->geometry);
        document::append_component_mesh(complete,delta);packet->geometry=std::move(complete.original_references);
        packet->source=item.calculated_source;
        update_descendant_reference_packets(live,node.children,source,file,packets,initialize);
    }
}
}
