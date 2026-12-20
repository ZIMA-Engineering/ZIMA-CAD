#pragma once
#include "assembly_scene_reference.hpp"
#include <zima/assembly/scene_composition.hpp>
#include <zima/document/component_source.hpp>
#include <zima/kernel/exact_surface.hpp>

namespace zima::app {
inline bool assembly_reference_annotation(const assembly::AssemblyCut& cut) {
    return cut.definition.feature_kind==document::FeatureKind::Feature&&
        ((cut.definition.feature.type==document::FeatureType::Point&&!cut.definition.feature.shows_sketch())||
         cut.definition.feature.type==document::FeatureType::Sketch);
}
inline bool supports_assembly_sketch_layer(const assembly::AssemblyDocument& doc) {
    // This cache records component material only. Weld solids belong to the Assembly.
    return doc.welds.empty()&&std::ranges::all_of(doc.constructions,[](const auto& object) {
            return object.kind==document::ConstructionKind::Point||object.kind==document::ConstructionKind::Axis||
                object.kind==document::ConstructionKind::Curve3D;
        })&&std::ranges::all_of(doc.cuts,assembly_reference_annotation)&&doc.symbol_annotations.empty()&&
        doc.effective_history_cursor()==doc.complete_history_order().size()&&
        std::ranges::all_of(doc.components,[](const auto& component) {
            return !component.derived_copy&&component.placement_references.empty();
        })&&std::ranges::all_of(doc.sketch_containers,[](const auto& owner) {
            return owner.feature_kind==document::FeatureKind::Sketch;
        })&&std::ranges::all_of(doc.sketches,[&](const auto& sketch) {
            if(doc.find_sketch_container(sketch.owner_container_id))return true;
            const auto* cut=doc.find_cut(sketch.owner_container_id);
            return cut&&assembly_reference_annotation(*cut);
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
inline bool part_sketch_annotation(const document::HistoryContainer& feature) {
    return feature.feature_kind==document::FeatureKind::Sketch||
        (feature.feature_kind==document::FeatureKind::Feature&&feature.feature.type==document::FeatureType::Sketch);
}
inline std::optional<document::BodyHistory> annotation_part_material_scope(const document::PartDocument& doc) {
    if(doc.body_history.bodies().size()!=1||!doc.constructions.empty()||!doc.symbol_annotations.empty()||
            !std::ranges::all_of(doc.history,[](const auto& feature) {
                return feature.feature_kind==document::FeatureKind::ImportedStep||part_sketch_annotation(feature);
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
    for(const auto& feature:doc.history)if(!part_sketch_annotation(feature))
        result.emplace_back(feature.id,feature.container_origin,feature.placement,feature.suppressed,
            feature.origin_point_visible,feature.origin_text_visible);
    return result;
}
template<class Reference> bool same_annotation_material_reference(const Reference& a,const Reference& b) {
    if(a!=b)return false;
    if constexpr(requires{a.display_owner_id;})if(a.display_owner_id!=b.display_owner_id)return false;
    if constexpr(requires{a.surface;}) {
        const auto same_value=[](const auto& x,const auto& y){return x==y||(x&&y&&*x==*y);};
        return same_value(a.surface,b.surface)&&same_value(a.contour_surface,b.contour_surface)&&
            kernel::same_exact_surface(a.exact_surface,b.exact_surface)&&
            same_value(a.continuation_group,b.continuation_group)&&a.surface_result==b.surface_result&&
            a.sheet_role==b.sheet_role&&a.sheet_thickness==b.sheet_thickness&&a.sheet_owner==b.sheet_owner;
    }
    return true;
}
inline bool retained_annotation_material(const kernel::BodySnapshot& before,const kernel::BodySnapshot& after) {
    if(before.shares_with(after))return true;
    const auto& a=before.get();const auto& b=after.get();
    // Appended reference-only history may own a new packet while retaining the
    // exact immutable solid and bindings. Display tessellation must also match;
    // changing import/display precision is not an annotation-only edit.
    const auto same_bindings=[](const auto& x,const auto& y) {
        return x.shares_with(y)||(x.size()==y.size()&&std::equal(x.begin(),x.end(),y.begin(),[](const auto& p,const auto& q) {
            return p.locator==q.locator&&same_annotation_material_reference(p.reference,q.reference);
        }));
    };
    return !a.kernel_shape.empty()&&a.kernel_shape.shares_with(b.kernel_shape)&&
        a.kernel_placements==b.kernel_placements&&same_bindings(a.kernel_faces,b.kernel_faces)&&
        same_bindings(a.kernel_edges,b.kernel_edges)&&same_bindings(a.kernel_vertices,b.kernel_vertices)&&
        a.calculation_errors==b.calculation_errors&&a.mesh.vertices==b.mesh.vertices&&
        a.mesh.triangles==b.mesh.triangles&&a.mesh.triangle_references.size()==b.mesh.triangle_references.size()&&
        std::equal(a.mesh.triangle_references.begin(),a.mesh.triangle_references.end(),b.mesh.triangle_references.begin(),
            same_annotation_material_reference<kernel::FaceReference>);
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
        const bool unchanged_source=node.source.shares_with(item.calculated_source);
        // A split scene still reads its source to restore the annotation layer.
        // Closing that source may retire its native cache without changing the
        // published material packet. Fall back to the complete native scene
        // when that source (or a split descendant) is no longer available.
        if(unchanged_source&&!node.separated_existing)continue;
        if(!node.annotation_free)return false;
        const auto file=annotation_source_file(item,parent_file);
        if(item.source_kind==assembly::ComponentSourceKind::Part) {
            const auto* part=annotation_part_source(live,item,file);
            if(!part)return false;
            if(unchanged_source)continue;
            if(node.part_scope!=annotation_part_material_scope(*part)||
                    node.material_frames!=annotation_material_frames(*part))return false;
            const auto& before=node.source.scene_independent_data();
            const auto& after=item.calculated_source.scene_independent_data();
            if(before.calculation_errors!=after.calculation_errors||before.body_outputs.empty()||
                    before.body_outputs.size()!=after.body_outputs.size())return false;
            for(const auto& [id,body]:before.body_outputs) {
                const auto found=after.body_outputs.find(id);
                if(found==after.body_outputs.end()||!retained_annotation_material(body,found->second)) {
                    if(found!=after.body_outputs.end()&&qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ANNOTATION_REFERENCE_ORACLE")) {
                        const auto& a=body.get();const auto& b=found->second.get();
                        std::fprintf(stderr,"Part annotation material proof: shape=%d placements=%d faces=%d edges=%d points=%d vertices=%d triangles=%d identities=%d sizes=%zu/%zu\n",
                            a.kernel_shape.shares_with(b.kernel_shape),a.kernel_placements==b.kernel_placements,
                            a.kernel_faces.shares_with(b.kernel_faces),a.kernel_edges.shares_with(b.kernel_edges),
                            a.kernel_vertices.shares_with(b.kernel_vertices),a.mesh.vertices==b.mesh.vertices,
                            a.mesh.triangles==b.mesh.triangles,a.mesh.triangle_references==b.mesh.triangle_references,
                            a.mesh.vertices.size(),b.mesh.vertices.size());
                    }
                    return false;
                }
            }
        } else if(item.source_kind==assembly::ComponentSourceKind::Assembly) {
            const auto* source=annotation_assembly_source(live,item,file);
            if(!source||!supports_assembly_sketch_layer(*source)||
                    !current_descendant_annotation_material(live,node.children,*source,file))return false;
        } else return false;
    }
    return true;
}
inline kernel::ViewerMesh part_sketch_annotation_delta(const document::PartDocument& doc,
        const kernel::BodySnapshot& source) {
    const bool calculated_sketch=std::ranges::any_of(doc.history,[](const auto& feature) {
        return feature.feature_kind==document::FeatureKind::Feature&&feature.feature.type==document::FeatureType::Sketch;
    });
    // Feature Sketch references are already present in its native calculated
    // packet. Consume those exact authored identities instead of generating a
    // second reference representation for the annotation layer.
    std::optional<kernel::BodyResult> authored;
    if(!calculated_sketch)authored=document::component_source(doc,{});
    const auto& input=calculated_sketch?source.get().mesh:authored->mesh;
    kernel::ViewerMesh mesh;
    std::unordered_set<std::string> owners;
    for(const auto& sketch:doc.sketches) {
        owners.insert(sketch.id);owners.insert(sketch.owner_container_id);
        if(const auto* feature=doc.find_container(sketch.owner_container_id))owners.insert(feature->container_origin.id);
    }
    // Read the calculated packet without copying its material or expanding its
    // packed face records. Copy only authored Sketch objects, in source order.
    const auto select=[&](auto& target,const auto& values) {
        std::copy_if(values.begin(),values.end(),std::back_inserter(target),
            [&](const auto& item){return owners.contains(item.reference.owner_id);});
    };
    select(mesh.edges,input.edges);select(mesh.points,input.points);select(mesh.axes,input.axes);
    select(mesh.dimensions,input.dimensions);select(mesh.images,input.images);select(mesh.constraint_markers,input.constraint_markers);
    const auto& refs=input.original_references;
    kernel::ViewerReferenceGeometry selected;
    select(selected.edges,refs.edges);select(selected.points,refs.points);select(selected.axes,refs.axes);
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
    mesh.original_references=std::move(selected);
    for(const auto& [key,frame]:input.annotation_frames)
        if(owners.contains(key.first))mesh.annotation_frames.emplace(key,frame);
    mesh.assembly_packets=input.assembly_packets;
    return mesh;
}
// Repeated occurrences consume the same native Part annotation packet. This
// reuse lives only inside one synchronous publication: documents cannot change
// between these reads, and a different calculated snapshot has a separate entry.
struct DescendantAnnotationPass {
    struct Part {
        const document::PartDocument* document;
        kernel::BodySnapshot source;
        kernel::ViewerMesh annotations;
    };
    std::vector<Part> parts;
    std::size_t reused{};
    const kernel::ViewerMesh& part(const document::PartDocument& doc,const kernel::BodySnapshot& source) {
        const auto found=std::ranges::find_if(parts,[&](const auto& entry) {
            return entry.document==&doc&&entry.source.shares_with(source);
        });
        if(found!=parts.end()){++reused;return found->annotations;}
        parts.push_back({&doc,source,part_sketch_annotation_delta(doc,source)});
        return parts.back().annotations;
    }
};
inline kernel::ViewerMesh descendant_annotation_delta(const workspace::Workspace& live,
        const std::vector<DescendantAnnotationSource>& cached,const assembly::AssemblyDocument& doc,
        const std::filesystem::path& parent_file,DescendantAnnotationPass& pass) {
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
            local=pass.part(part,item.calculated_source);
        } else {
            const auto& source=*annotation_assembly_source(live,item,file);
            local=descendant_annotation_delta(live,node.children,source,file,pass);
            if(!source.sketches.empty()||!source.constructions.empty()||!source.cuts.empty()) {
                auto authored=source.construction_viewer_mesh();
                document::append_component_mesh(local,authored);
                local.annotation_frames.merge(authored.annotation_frames);
            }
        }
        assembly::append_occurrence_mesh(result,local,item);
        // A small annotation packet cannot replace the complete component's
        // aggregate envelope. Only its authored object frames belong here.
        const auto path=assembly::InstancePath{}.child(item.occurrence_id).encoded();
        for(const auto& owner:{std::string{},item.occurrence_id,item.source_document_id})
            result.annotation_frames.erase({owner,path});
    }
    return result;
}
inline kernel::ViewerMesh descendant_annotation_delta(const workspace::Workspace& live,
        const std::vector<DescendantAnnotationSource>& cached,const assembly::AssemblyDocument& doc,
        const std::filesystem::path& parent_file) {
    DescendantAnnotationPass pass;
    auto result=descendant_annotation_delta(live,cached,doc,parent_file,pass);
    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))
        std::fprintf(stderr,"Assembly annotation Part extraction built=%zu reused=%zu\n",pass.parts.size(),pass.reused);
    return result;
}
inline std::array<std::size_t,6> annotation_reference_counts(const kernel::ViewerReferenceGeometry& r) {
    return {r.vertices.size(),r.triangles.size(),r.triangle_references.size(),r.edges.size(),r.points.size(),r.axes.size()};
}
inline void truncate_annotation_references(kernel::ViewerReferenceGeometry& r,const std::array<std::size_t,6>& c) {
    if(r.vertices.size()<c[0]||r.triangles.size()<c[1]||r.triangle_references.size()<c[2]||
            r.edges.size()<c[3]||r.points.size()<c[4]||r.axes.size()<c[5])
        throw std::logic_error("Annotation reference prefix is incomplete");
    r.vertices.resize(c[0]);r.triangles.resize(c[1]);r.triangle_references.truncate(c[2]);
    r.edges.resize(c[3]);r.points.resize(c[4]);r.axes.resize(c[5]);
}
inline void capture_descendant_reference_counts(std::vector<DescendantAnnotationSource>& nodes,
        const std::vector<AssemblyReferenceSnapshot::Nested>& packets) {
    for(auto& node:nodes) {
        const auto packet=std::ranges::find_if(packets,[&](const auto& item) {
            return item.document_id==node.document_id&&item.source.shares_with(node.source);
        });
        if(packet!=packets.end())node.reference_counts=node.separated_existing&&packet->material_reference_counts
            ?*packet->material_reference_counts:annotation_reference_counts(packet->references());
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
        truncate_annotation_references(packet->writable_references(),*node.reference_counts);
        kernel::ViewerMesh complete;complete.original_references=std::move(packet->writable_references());
        document::append_component_mesh(complete,delta);packet->writable_references()=std::move(complete.original_references);
        packet->source=item.calculated_source;
        update_descendant_reference_packets(live,node.children,source,file,packets,initialize);
    }
}
}
