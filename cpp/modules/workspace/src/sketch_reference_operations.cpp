#include <zima/workspace/sketch_reference_operations.hpp>
#include <zima/workspace/reference_sources.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/sketcher/face_curve_reference.hpp>
#include <map>
#include <set>
#include <tuple>
#include <string_view>
#include <cmath>

namespace zima::workspace {
bool persistent_sketch_reference_source(const Workspace& live,const std::string& doc,
    const sketcher::SketchExternalReference& reference) {
    if(!live.open_part(doc)||reference.source_document_id.empty()||reference.source_document_id==doc)return true;
    if(!reference.context_assembly_document_id.empty()) {
        const auto address=live.resolve_occurrence(reference.context_assembly_document_id,
            assembly::InstancePath::decode(reference.source_instance_path));
        if(!address||address->source_document_id!=reference.source_document_id)
            throw SketchOperationError("invalid_reference_source","External reference source must be an exact Part occurrence");
        return address->skeleton;
    }
    const auto* source=live.open_part(reference.source_document_id);
    if(!source)throw SketchOperationError("invalid_reference_source","External reference source must be an exact Part occurrence");
    return assembly::is_skeleton_file(source->path);
}

std::vector<std::string> new_temporary_sketch_reference_ids(const Workspace& live,const std::string& doc,
    const std::vector<sketcher::SketchExternalReference>& before,const sketcher::Sketch& pending) {
    if(!live.open_part(doc))return {};
    const auto binding=[](const auto& r){return std::tie(r.kind,r.body_edge,r.source_document_id,r.source_owner_id,
        r.source_semantic_key,r.source_instance_path,r.context_assembly_document_id,r.context_instance_path,
        r.intersection,r.curve_intersection);};
    std::vector<std::string> retired;
    std::map<std::string_view,const sketcher::SketchExternalReference*> previous;
    for(const auto& reference:before)previous.emplace(reference.id,&reference);
    for(const auto& reference:pending.external_references) {
        const auto existing=previous.find(reference.id);
        if(existing!=previous.end()&&binding(*existing->second)==binding(reference))continue;
        if(!persistent_sketch_reference_source(live,doc,reference))retired.push_back(reference.id);
    }
    return retired;
}
std::size_t retire_temporary_sketch_references(const Workspace& live,const std::string& doc,
    const sketcher::Sketch& before,sketcher::Sketch& pending) {
    const auto retired=new_temporary_sketch_reference_ids(live,doc,before.external_references,pending);
    if(!retired.empty())pending.retire_external_references(retired);
    return retired.size();
}

kernel::ViewerReferenceGeometry part_sketch_body_reference_geometry(
    const document::DocumentSession& session,const sketcher::Sketch& sketch,const std::string& draft_body_id) {
    const auto& document=session.document();
    auto context=document.body_history;
    auto boundary_id=sketch.owner_container_id;
    for(const auto& parent:document.history)if((parent.feature_kind==document::FeatureKind::GeneralSurface||parent.feature_kind==document::FeatureKind::Loft))
        for(const auto& boundary:parent.feature_kind==document::FeatureKind::Loft?parent.loft.sketches:parent.general_surface.boundaries)
            if(boundary.sketch_feature&&boundary.sketch_feature->id==boundary_id)boundary_id=parent.id;
    if(const auto* owner=context.owner(boundary_id)) {
        context.activate(owner->scope.id);
        context.set_history_cursor(owner->scope.id,context.rollback_before(boundary_id).entry_count);
    } else if(!draft_body_id.empty()) context.activate(draft_body_id);
    kernel::ViewerReferenceGeometry result;
    if(!context.bodies().empty()) result.edges=session.body_context_mesh(&context).edges;
    else if(const auto boundary=session.rollback_boundary(boundary_id);boundary&&boundary->input_body)
        result.edges=boundary->input_body->mesh.edges;
    else if(!session.calculated_boundaries().empty()) result.edges=session.calculated_boundaries().back().mesh.edges;
    return !draft_body_id.empty()&&!document.body_owner_for_object(sketch.owner_container_id)
        ? document.construction_reference_geometry_for(draft_body_id,std::move(result))
        : document.sketch_reference_geometry_for(sketch,std::move(result));
}

kernel::ViewerReferenceGeometry assembly_sketch_body_reference_geometry(
    const assembly::AssemblyDocument& document,const sketcher::Sketch& sketch) {
    auto input=document;
    const auto cut=std::ranges::find_if(document.cuts,[&](const auto& value) {
        return value.definition.id==sketch.owner_container_id;
    });
    if(cut!=document.cuts.end())for(auto& component:input.components) {
        const auto found=cut->input_component_bodies.find(component.occurrence_id);
        component.calculated_source=found!=cut->input_component_bodies.end()?found->second:kernel::BodySnapshot{};
    }
    kernel::ViewerReferenceGeometry result;result.edges=input.build_scene().edges;return result;
}

kernel::ViewerReferenceGeometry context_sketch_body_reference_geometry(const Workspace& live,
    const std::string& top,const assembly::InstancePath& dependent,const std::string& source_document) {
    kernel::ViewerReferenceGeometry source,result;
    source.edges=live.authoritative_viewer_mesh(top).edges;
    ReferenceFrame frame;
    frame.point=[&](auto p){return live.occurrence_point_from_scene(top,dependent,p);};
    frame.direction=[&](auto p){return live.occurrence_direction_from_scene(top,dependent,p);};
    append_original_reference_geometry(result,source,frame,[&](auto,const auto&,const auto&,const auto& path) {
        const auto address=live.resolve_occurrence(top,assembly::InstancePath::decode(path));
        return address&&address->source_document_id==source_document;
    });
    return result;
}

void populate_external_reference_cache(
    const zima::sketcher::Sketch& sketch,
    zima::sketcher::SketchExternalReference& reference,
    const zima::kernel::ViewerReferenceGeometry& source) {
    const auto matches = [&](const auto& candidate) {
        return candidate.owner_id == reference.source_owner_id &&
            candidate.semantic_key == reference.source_semantic_key &&
            candidate.instance_path == reference.source_instance_path;
    };
    const auto unique=[&](const auto& values) {
        if(std::ranges::count_if(values,[&](const auto& value){return matches(value.reference);})>1)
            throw std::invalid_argument("Persisted source reference is ambiguous");
    };
    if(sketcher::is_external_edge_point_kind(reference.kind)&&sketcher::is_face_curve_key(reference.source_semantic_key)) {
        const auto paths=sketch.external_face_reference_paths(source,
            {reference.source_owner_id,reference.source_semantic_key,reference.source_instance_path});
        if(!paths||paths->size()!=1||paths->front().size()!=2)
            throw std::runtime_error("Source face cannot be projected into the Sketch plane");
        auto source=reference;source.broken=false;source.cached_points=paths->front();source.cached_paths.clear();
        const auto point=sketcher::external_edge_point_position(source,reference.kind);
        if(!point)throw std::runtime_error("Source face cannot be projected into the Sketch plane");
        reference.cached_points={*point};
        reference.cached_paths.clear();reference.exact_spline.reset();reference.infinite=false;reference.broken=false;return;
    }
    if(reference.kind==sketcher::ExternalReferenceKind::Edge || sketcher::is_external_edge_point_kind(reference.kind))unique(source.edges);
    if(reference.kind==sketcher::ExternalReferenceKind::Point)unique(source.points);
    if(reference.kind==sketcher::ExternalReferenceKind::Axis||reference.kind==sketcher::ExternalReferenceKind::AxisPoint)unique(source.axes);
    if (reference.kind == zima::sketcher::ExternalReferenceKind::Edge || sketcher::is_external_edge_point_kind(reference.kind)) {
        const auto edge = std::find_if(source.edges.begin(), source.edges.end(),
            [&](const auto& candidate) { return matches(candidate.reference); });
        if (edge == source.edges.end()) {
            throw std::runtime_error("Persisted source edge geometry is unavailable");
        }
        if (sketcher::is_external_edge_point_kind(reference.kind)) {
            if(edge->points.size()<2)throw std::runtime_error("Source edge has no endpoints");
            auto projected=reference;projected.broken=false;projected.cached_paths.clear();projected.cached_points.clear();
            for(const auto& p:edge->points)projected.cached_points.push_back(sketch.local_point(p));
            projected.exact_spline=sketch.project_external_spline(*edge);
            const auto point=sketcher::external_edge_point_position(projected,reference.kind);
            if(!point)throw std::runtime_error("Persisted source edge geometry is unavailable");
            reference.cached_points={*point};
            reference.exact_spline.reset();
            reference.broken=false;
            return;
        }
        reference.exact_spline=sketch.project_external_spline(*edge);
        for (const auto& point : edge->points) {
            const auto local = sketch.local_point(point);
            if (reference.cached_points.empty() || std::hypot(
                    local[0] - reference.cached_points.back()[0],
                    local[1] - reference.cached_points.back()[1]) > 1.0e-9) {
                reference.cached_points.push_back(local);
            }
        }
    } else if (reference.kind == zima::sketcher::ExternalReferenceKind::Point) {
        const auto point = std::find_if(source.points.begin(), source.points.end(),
            [&](const auto& candidate) { return matches(candidate.reference); });
        if (point == source.points.end()) {
            throw std::runtime_error("Persisted source point geometry is unavailable");
        }
        reference.cached_points.push_back(sketch.local_point(point->position));
    } else if (reference.kind == zima::sketcher::ExternalReferenceKind::Axis || reference.kind == zima::sketcher::ExternalReferenceKind::AxisPoint) {
        const auto axis = std::find_if(source.axes.begin(), source.axes.end(),
            [&](const auto& candidate) { return matches(candidate.reference); });
        if (axis == source.axes.end()) {
            throw std::runtime_error("Persisted source axis geometry is unavailable");
        }
        const auto point=sketch.project_external_axis_point(*axis);
        if(point)reference.kind=sketcher::ExternalReferenceKind::AxisPoint;
        const auto projected = reference.kind==sketcher::ExternalReferenceKind::AxisPoint ? point : sketch.project_external_axis(*axis);
        if (!projected) {
            throw std::runtime_error(
                "Source axis cannot be projected into the Sketch plane");
        }
        reference.cached_points = *projected;
        reference.infinite = reference.kind==sketcher::ExternalReferenceKind::Axis;
    } else {
        if(sketch.cache_external_cylinder_support(reference,source))return;
        const auto projected = sketch.external_face_reference_paths(source,
            {reference.source_owner_id, reference.source_semantic_key,
             reference.source_instance_path});
        if (!projected) throw std::runtime_error("Source face cannot be projected into the Sketch plane");
        reference.cached_paths = *projected;
        reference.cached_points.clear();
        reference.infinite = false;
        if(const auto line=sketcher::external_reference_line(reference);line&&!sketcher::is_face_curve_key(reference.source_semantic_key)) {
            reference.cached_points={line->first,{line->first[0]+line->second[0],line->first[1]+line->second[1]}};
            reference.cached_paths.clear();reference.infinite=true;
        }
    }
    reference.broken = false;
}

namespace {
using Kind=sketcher::ExternalReferenceKind;
using Reference=sketcher::SketchExternalReference;
Kind source_kind(Kind kind,const std::string& key) {
    if(sketcher::is_face_curve_key(key))return Kind::Face;
    return sketcher::is_external_edge_point_kind(kind)?Kind::Edge:kind==Kind::AxisPoint?Kind::Axis:kind;
}
using Key=std::tuple<Kind,std::string,std::string,std::string>;
// Copy only selected original geometry, not a complete Part or Assembly mesh.
kernel::ViewerReferenceGeometry collect(const Workspace& live,const std::string& doc,
    const sketcher::Sketch& sketch,const std::vector<Reference>& wanted,
    const std::string& draft_body_id = {}) {
    std::set<Key> keys;
    for(const auto& r:wanted)keys.emplace(source_kind(r.kind,r.source_semantic_key),r.source_owner_id,
        sketcher::face_curve_source_key(r.source_semantic_key),r.source_instance_path);
    kernel::ViewerReferenceGeometry result;
    if(keys.empty())return result;
    visit_original_references(live,doc,[&](const auto& source,const ReferenceFrame& frame) {
        try {
            append_original_reference_geometry(result,source,frame,[&](OriginalReferenceKind kind,
                const std::string& owner,const std::string& key,const std::string& path) {
                const auto sketch_kind=kind==OriginalReferenceKind::Face?Kind::Face:kind==OriginalReferenceKind::Edge?Kind::Edge:
                    kind==OriginalReferenceKind::Point?Kind::Point:Kind::Axis;
                return keys.contains({sketch_kind,owner,key,path});
            });
        }catch(const ReferenceQueryError& error){throw SketchOperationError(error.code,error.what());}
        return true;
    });
    if(live.open_assembly(doc)) {
        const ReferenceFrame frame;
        append_display_face_reference_geometry(result,live.authoritative_viewer_mesh(doc),frame,
            [&](OriginalReferenceKind kind,const std::string& owner,
                const std::string& key,const std::string& path) {
                return kind==OriginalReferenceKind::Face&&keys.contains({Kind::Face,owner,key,path});
            });
    }
    if(const auto* part=live.open_part(doc)) {
        const auto& document=part->session.document();
        const auto missing_display_face=std::ranges::any_of(keys,[&](const auto& wanted) {
            if(std::get<0>(wanted)!=Kind::Face)return false;
            return std::ranges::none_of(result.triangle_references,[&](const auto& face) {
                return std::tuple{Kind::Face,face.owner_id,face.semantic_key,face.instance_path}==wanted;
            });
        });
        if(missing_display_face&&!part->session.calculated_boundaries().empty()) {
            const ReferenceFrame frame;
            append_display_face_reference_geometry(result,live.authoritative_viewer_mesh(doc),frame,
                [&](OriginalReferenceKind kind,const std::string& owner,
                    const std::string& key,const std::string& path) {
                    return kind==OriginalReferenceKind::Face&&keys.contains({Kind::Face,owner,key,path});
                });
        }
        if(!draft_body_id.empty() && !document.body_owner_for_object(sketch.owner_container_id))
            return document.construction_reference_geometry_for(draft_body_id,std::move(result));
        return document.sketch_reference_geometry_for(sketch,std::move(result));
    }
    return result;
}
std::optional<std::string> source_document(const Workspace& live,const std::string& doc,
    const sketcher::Sketch& sketch,const Reference& reference,const std::set<std::string>* allowed=nullptr,
    const std::string& draft_body_id = {}, bool draft_section = false) {
    if(const auto* part=live.open_part(doc)) {
        if(!reference.source_instance_path.empty() || !(allowed?allowed->contains(reference.source_owner_id):sketch_external_reference_source_owners(part->session.document(),sketch.id,draft_body_id,draft_section).contains(reference.source_owner_id)))return std::nullopt;
        return doc;
    }
    if(live.open_assembly(doc) && !reference.source_instance_path.empty()) {
        const auto address=live.resolve_occurrence(doc,assembly::InstancePath::decode(reference.source_instance_path));
        if(address)return address->source_document_id;
    }
    return std::nullopt;
}
}
namespace {
sketcher::SketchExternalReference prepare_reference(const Workspace& live,
    const std::string& doc,const sketcher::Sketch& sketch,Kind kind,const std::string& owner,
    const std::string& key,const std::string& path,const std::string& draft_body_id,bool draft_section,bool body_edge,bool project) {
    auto reference=sketcher::Sketch::create_external_reference(kind);
    reference.body_edge=body_edge;
    reference.source_owner_id=owner;reference.source_semantic_key=key;reference.source_instance_path=path;
    if(const auto* part=live.open_part(doc);part&&!path.empty()) {
        reference.context_assembly_document_id=live.displayed_document_id();
        reference.context_instance_path=live.active_occurrence_path();
        require_sketch_reference_context(live,doc,reference);
        if(path==reference.context_instance_path) {
            // Picking the edited occurrence itself is the ordinary earlier
            // feature contract; no cross-document edge or scene path persists.
            return prepare_reference(live,doc,sketch,kind,owner,key,{},draft_body_id,draft_section,body_edge,project);
        }
        const auto source=live.resolve_occurrence(reference.context_assembly_document_id,assembly::InstancePath::decode(path));
        if(!source||source->source_kind!=assembly::ComponentSourceKind::Part)
            throw SketchOperationError("invalid_reference_source","External reference source must be an exact Part occurrence");
        reference.source_document_id=source->source_document_id;
        const auto compatible=[&](const auto& current) {
            for(const auto& existing:current.external_references)if(!existing.context_assembly_document_id.empty()&&
                (existing.context_assembly_document_id!=reference.context_assembly_document_id||existing.context_instance_path!=reference.context_instance_path))
                throw SketchOperationError("context_reference","Part already owns external references from another occurrence context");
            return true;
        };
        visit_document_sketches(part->session.document(),compatible);compatible(sketch);
        require_acyclic_document_dependency(live,doc,reference.source_document_id);
        if(!project)return reference;
        auto geometry=body_edge ? context_sketch_body_reference_geometry(live,reference.context_assembly_document_id,
            assembly::InstancePath::decode(reference.context_instance_path),reference.source_document_id)
            : context_original_reference_geometry(live,reference.context_assembly_document_id,
            assembly::InstancePath::decode(reference.context_instance_path),reference.source_document_id,
            [&](OriginalReferenceKind candidate,const auto& candidate_owner,const auto& candidate_key,const auto& candidate_path) {
                const auto requested=source_kind(kind,key)==Kind::Face?OriginalReferenceKind::Face:source_kind(kind,key)==Kind::Edge?OriginalReferenceKind::Edge:
                    kind==Kind::Point?OriginalReferenceKind::Point:OriginalReferenceKind::Axis;
                return candidate==requested&&candidate_owner==owner&&candidate_key==
                    sketcher::face_curve_source_key(key)&&candidate_path==path;
            });
        if(!body_edge&&source_kind(kind,key)==Kind::Face)
            append_context_display_face_reference_geometry(geometry,live,
                reference.context_assembly_document_id,
                assembly::InstancePath::decode(reference.context_instance_path),
                [&](OriginalReferenceKind candidate,const auto& candidate_owner,
                    const auto& candidate_key,const auto& candidate_path) {
                    return candidate==OriginalReferenceKind::Face&&
                        candidate_owner==owner&&candidate_key==
                        sketcher::face_curve_source_key(key)&&candidate_path==path;
                });
        geometry=!draft_body_id.empty() && !part->session.document().body_owner_for_object(sketch.owner_container_id)
            ? part->session.document().construction_reference_geometry_for(draft_body_id,std::move(geometry))
            : part->session.document().sketch_reference_geometry_for(sketch,std::move(geometry));
        populate_external_reference_cache(sketch,reference,geometry);return reference;
    }
    const auto source=source_document(live,doc,sketch,reference,nullptr,draft_body_id,draft_section);
    if(!source)throw SketchOperationError("invalid_reference_source","The reference must identify an earlier Part object or an exact Assembly occurrence.");
    reference.source_document_id=*source;
    if(!project)return reference;
    auto geometry=collect(live,doc,sketch,{reference},draft_body_id);
    if(body_edge) {
        if(const auto* part=live.open_part(doc))geometry=part_sketch_body_reference_geometry(part->session,sketch,draft_body_id);
        else if(const auto* assembly=live.open_assembly(doc))geometry=assembly_sketch_body_reference_geometry(assembly->session.document(),sketch);
    }
    populate_external_reference_cache(sketch,reference,geometry);
    return reference;
}
}
sketcher::SketchExternalReference prepare_sketch_external_reference(const Workspace& live,
    const std::string& doc,const sketcher::Sketch& sketch,Kind kind,const std::string& owner,
    const std::string& key,const std::string& path,const std::string& draft_body_id,bool draft_section,bool body_edge) {
    return prepare_reference(live,doc,sketch,kind,owner,key,path,draft_body_id,draft_section,body_edge,true);
}
sketcher::SketchExternalReference prepare_sketch_intersection_source(const Workspace& live,
    const std::string& doc,const sketcher::Sketch& sketch,const kernel::FaceReference& original,
    const std::string& draft_body_id,bool draft_section) {
    return prepare_reference(live,doc,sketch,Kind::Face,original.owner_id,original.semantic_key,
        original.instance_path,draft_body_id,draft_section,false,false);
}
sketcher::SketchExternalReference prepare_sketch_curve_intersection_source(const Workspace& live,
    const std::string& doc,const sketcher::Sketch& sketch,const kernel::EdgeReference& original,
    const std::string& draft_body_id,bool draft_section) {
    return prepare_reference(live,doc,sketch,Kind::Edge,original.owner_id,original.semantic_key,
        original.instance_path,draft_body_id,draft_section,false,false);
}

void require_sketch_reference_context(const Workspace& live,const std::string& doc,const Reference& reference) {
    if(reference.context_assembly_document_id.empty())return;
    if(!live.open_part(doc)||live.active_document_id()!=doc||live.displayed_document_id()!=reference.context_assembly_document_id||
        live.active_occurrence_path()!=reference.context_instance_path)
        throw SketchOperationError("context_reference","Activate the exact Part occurrence that owns this external reference.");
    const auto address=live.resolve_occurrence(reference.context_assembly_document_id,
        assembly::InstancePath::decode(reference.context_instance_path));
    if(!address||address->source_kind!=assembly::ComponentSourceKind::Part||address->source_document_id!=doc)
        throw SketchOperationError("context_reference","Activate the exact Part occurrence that owns this external reference.");
}
bool refresh_sketch_reference_snapshot(const Workspace& live,const std::string& doc,sketcher::Sketch& sketch,
    bool remove_unresolvable_after_frame_change,const std::string& draft_body_id) {
    std::set<std::string> documents;std::vector<Reference> wanted;
    using Context=std::tuple<std::string,std::string,std::string>;
    std::map<Context,std::vector<Reference>> contexts;
    std::optional<std::set<std::string>> allowed;
    if(const auto* part=live.open_part(doc))allowed=sketch_external_reference_source_owners(part->session.document(),sketch.id,draft_body_id);
    for(const auto& reference:sketch.external_references) {
        if(!reference.context_assembly_document_id.empty()) {
            require_sketch_reference_context(live,doc,reference);
            contexts[{reference.context_assembly_document_id,reference.context_instance_path,reference.source_document_id}].push_back(reference);
            continue;
        }
        documents.insert(reference.source_document_id);
        const auto source=source_document(live,doc,sketch,reference,allowed?&*allowed:nullptr,draft_body_id);
        if(source && *source==reference.source_document_id)wanted.push_back(reference);
    }
    const auto geometry=collect(live,doc,sketch,wanted,draft_body_id);bool changed=false;
    std::set<std::string> present_axes;
    const auto remember_present_axes=[&](const auto& references,const auto& sources) {
        if(!remove_unresolvable_after_frame_change)return;
        for(const auto& reference:references)
            if(reference.kind==sketcher::ExternalReferenceKind::AxisPoint&&
                std::ranges::count_if(sources.axes,[&](const auto& axis) {
                    return axis.reference.owner_id==reference.source_owner_id&&
                        axis.reference.semantic_key==reference.source_semantic_key&&
                        axis.reference.instance_path==reference.source_instance_path;
                })==1)present_axes.insert(reference.id);
    };
    remember_present_axes(wanted,geometry);
    kernel::ViewerReferenceGeometry body_geometry;
    if(std::ranges::any_of(wanted,[](const auto& r){return r.body_edge;})) {
        if(const auto* part=live.open_part(doc))body_geometry=part_sketch_body_reference_geometry(part->session,sketch,draft_body_id);
        else if(const auto* assembly=live.open_assembly(doc))body_geometry=assembly_sketch_body_reference_geometry(assembly->session.document(),sketch);
    }
    for(const auto& source:documents)changed=sketch.refresh_external_references(source,geometry,false,&body_geometry,remove_unresolvable_after_frame_change)||changed;
    for(const auto& [context,references]:contexts) {
        const auto& [top,dependent,source]=context;std::set<Key> keys;
        for(const auto& reference:references) {
            const auto address=live.resolve_occurrence(top,assembly::InstancePath::decode(reference.source_instance_path));
            if(address&&address->source_kind==assembly::ComponentSourceKind::Part&&address->source_document_id==source)
                keys.emplace(source_kind(reference.kind,reference.source_semantic_key),reference.source_owner_id,
                    sketcher::face_curve_source_key(reference.source_semantic_key),reference.source_instance_path);
        }
        kernel::ViewerReferenceGeometry current;
        if(!keys.empty())try {
            current=context_original_reference_geometry(live,top,assembly::InstancePath::decode(dependent),source,
                [&](OriginalReferenceKind kind,const auto& owner,const auto& key,const auto& path) {
                    const auto sketch_kind=kind==OriginalReferenceKind::Face?Kind::Face:kind==OriginalReferenceKind::Edge?Kind::Edge:
                        kind==OriginalReferenceKind::Point?Kind::Point:Kind::Axis;
                    return keys.contains({sketch_kind,owner,key,path});
                });
            append_context_display_face_reference_geometry(current,live,top,
                assembly::InstancePath::decode(dependent),
                [&](OriginalReferenceKind kind,const auto& owner,
                    const auto& key,const auto& path) {
                    return kind==OriginalReferenceKind::Face&&
                        keys.contains({Kind::Face,owner,key,path});
                });
        }catch(const ReferenceQueryError& error) {
            // An unavailable/replaced native source is a broken persisted
            // reference, not permission to select another source or erase it.
            if(std::string_view(error.code)!="source_unavailable"&&std::string_view(error.code)!="dependency_identity")
                throw SketchOperationError(error.code,error.what());
        }
        current=live.open_part(doc)->session.document().sketch_reference_geometry_for(sketch,std::move(current));
        remember_present_axes(references,current);
        kernel::ViewerReferenceGeometry body;
        if(std::ranges::any_of(references,[](const auto& r){return r.body_edge;})) {
            body=context_sketch_body_reference_geometry(live,top,assembly::InstancePath::decode(dependent),source);
            body=live.open_part(doc)->session.document().sketch_reference_geometry_for(sketch,std::move(body));
        }
        changed=sketch.refresh_external_references(source,current,false,&body,remove_unresolvable_after_frame_change)||changed;
    }
    if(remove_unresolvable_after_frame_change) {
        // An unused perpendicular-axis point ceases to exist after deliberate
        // tilting. Keeping that broken helper suppresses Sketch::solve(), even
        // for unrelated valid projected-point contacts. Retire only unused
        // helpers; authored dimensions/constraints retain their repairable link.
        const auto used=[&](const std::string& id) {
            for(const auto& c:sketch.constraints)
                if(c.first_point_id==id||c.second_point_id==id||c.geometry_id==id||c.second_geometry_id==id)return true;
            for(const auto& d:sketch.dimensions)
                if(d.first_point_id==id||d.second_point_id==id||d.geometry_id==id||d.second_geometry_id==id||d.third_geometry_id==id)return true;
            return std::ranges::any_of(sketch.import_blocks,[&](const auto& block){return block.source_path=="external-reference:"+id;});
        };
        const auto unused_broken_axis=[&](const auto& reference) {
            return reference.kind==sketcher::ExternalReferenceKind::AxisPoint&&reference.broken&&
                present_axes.contains(reference.id)&&!used(reference.id);
        };
        if(std::ranges::any_of(sketch.external_references,unused_broken_axis)) {
            auto trial=sketch;std::erase_if(trial.external_references,unused_broken_axis);
            trial.validate();const auto result=trial.solve();
            if(result.status!=sketcher::SolveStatus::Invalid&&result.status!=sketcher::SolveStatus::Conflicting) {
                sketch=std::move(trial);changed=true;
            }
        }
    }
    return changed;
}
}
