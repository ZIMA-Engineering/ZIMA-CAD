#include <zima/document/part_document.hpp>
#include <zima/document/sheet_profile.hpp>
#include <zima/document/viewer_packet_json.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>

namespace zima::document {

void PartDocument::validate_sheet_from_body() const {
    std::set<std::string> owned_rip_sketches;
    for(const auto& conversion:history) {
        if(conversion.feature_kind!=FeatureKind::SheetFromBody)continue;
        const auto& definition=conversion.sheet_from_body;
        if(!definition.boundary_graph.empty()) {
            const auto graph=load_viewer_reference_geometry(nlohmann::json::parse(definition.boundary_graph));
            const auto valid=[&](const auto& reference) {
                return reference.owner_id==conversion.id&&reference.instance_path.empty()&&
                    reference.semantic_key.starts_with("generated:sheet-boundary:");
            };
            if(std::ranges::any_of(graph.triangle_references,[&](const auto& reference){return !valid(reference);})||
                    std::ranges::any_of(graph.edges,[&](const auto& edge){return !valid(edge.reference);})||
                    std::ranges::any_of(graph.points,[&](const auto& point){return !valid(point.reference);})||
                    std::ranges::any_of(graph.axes,[&](const auto& axis){return !valid(axis.reference);}))
                throw std::invalid_argument("Invalid Sheet from Body definition");
        }
        if(definition.source_body_id.empty()||
           !std::isfinite(definition.thickness)||
           definition.thickness<.001||definition.thickness>1000000||
           conversion.combine_mode!=CombineMode::Add||
           conversion.placement!=Placement{})
            throw std::invalid_argument(
                "Invalid Sheet from Body conversion marker");
        const auto* owner=body_owner_for_object(conversion.id);
        if(!owner)throw std::invalid_argument(
            "Sheet from Body must remain in one Body");
        const auto* source_body=body_history.find(definition.source_body_id);
        const bool pending=definition.child_bindings.empty()&&definition.source_face.reference.valid();
        const bool has_bound_children=pending||std::ranges::any_of(definition.child_bindings,
            [](const auto& binding){return !binding.detached;});
        if((!source_body&&has_bound_children)||(source_body&&
                (definition.replaces_body?source_body!=owner:
                    source_body==owner)))
            throw std::invalid_argument(
                "Invalid Sheet from Body source boundary");
        if(!definition.replaces_body&&source_body) {
            const auto& bodies=body_history.order();
            if(std::ranges::find(bodies,source_body->scope.id)>=
                    std::ranges::find(bodies,owner->scope.id))
                throw std::invalid_argument(
                    "Sheet from Body source Body must precede its target Body");
        }
        const auto boundary=std::ranges::find(owner->entries,conversion.id,
            &PartHistoryEntry::id);
        if(boundary==owner->entries.end())throw std::invalid_argument(
            "Sheet from Body is missing from Body history");
        std::set<std::string> generated(definition.generated_features.begin(),
            definition.generated_features.end());
        if(generated.size()!=definition.generated_features.size()||
                (!definition.child_bindings.empty()&&
                 definition.child_bindings.size()!=generated.size()))
            throw std::invalid_argument(
                "Sheet from Body must bind every generated feature once");
        std::set<std::string> bound_features;
        std::set<std::string> regions;
        std::size_t roots{};
        const auto boundary_order=std::ranges::find(history_order,
            conversion.id,&PartHistoryEntry::id);
        const auto before_boundary=[&](const std::string& id) {
            const auto entry=std::ranges::find(history_order,id,
                &PartHistoryEntry::id);
            return boundary_order!=history_order.end()&&
                entry!=history_order.end()&&entry<boundary_order;
        };
        const auto valid_source_owner=[&](const auto& reference,
                bool resolved) {
            if(!reference.valid()||!reference.instance_path.empty())
                return false;
            if(!resolved)return true;
            if(!definition.rip_sketches.empty()&&
                    reference.owner_id=="sheet-from-body:rip-analysis:"+
                        definition.source_body_id)
                return true;
            return body_owner_for_object(reference.owner_id)==source_body&&
                before_boundary(reference.owner_id);
        };
        const auto valid_face_definition=[&](
                const SheetFromBodyFaceBinding& face) {
            const auto& surface=face.last_valid_surface;
            const auto finite=[](kernel::Vec3 value) {
                return std::isfinite(value.x)&&std::isfinite(value.y)&&
                    std::isfinite(value.z);
            };
            return valid_source_owner(face.reference,has_bound_children)&&
                (face.side==1||face.side==-1)&&
                finite(surface.origin)&&finite(surface.axis)&&
                finite(surface.radial)&&
                surface.axis.x*surface.axis.x+
                    surface.axis.y*surface.axis.y+
                    surface.axis.z*surface.axis.z>1e-24&&
                std::isfinite(surface.radius)&&surface.radius>=0&&
                std::isfinite(surface.axial_min)&&
                std::isfinite(surface.axial_max)&&
                (surface.kind==kernel::SurfaceGeometry::Kind::Plane||
                 surface.kind==kernel::SurfaceGeometry::Kind::Cylinder);
        };
        const bool associative=pending||!definition.child_bindings.empty();
        if(associative) {
            if(!valid_face_definition(definition.source_face))
                throw std::invalid_argument(
                    "Invalid Sheet from Body root source face");
            std::set<std::tuple<std::string,std::string,std::string>>
                included_face_ids;
            for(const auto& face:definition.included_faces)
                if(!valid_face_definition(face)||
                        !included_face_ids.emplace(face.reference.owner_id,
                            face.reference.semantic_key,
                            face.reference.instance_path).second||
                        face.reference==definition.source_face.reference)
                    throw std::invalid_argument(
                        "Invalid Sheet from Body included source face");
            std::set<std::string> rip_ids;
            for(const auto& id:definition.rip_sketches) {
                const auto sketch=std::ranges::find(sketches,id,
                    &sketcher::Sketch::id);
                const auto* sketch_owner=sketch==sketches.end()?nullptr:
                    body_owner_for_object(sketch->owner_container_id);
                const auto* sketch_feature=sketch==sketches.end()?nullptr:find_container(sketch->owner_container_id);
                const bool owned=has_bound_children&&sketch_owner==owner&&sketch_feature&&
                    (sketch_feature->feature_kind==FeatureKind::Sketch||
                     (sketch_feature->feature_kind==FeatureKind::Feature&&sketch_feature->feature.type==FeatureType::Sketch));
                if(id.empty()||!rip_ids.insert(id).second||
                        (owned&&!owned_rip_sketches.insert(id).second)||
                        (has_bound_children&&(sketch==sketches.end()||sketch->suppressed||
                         (sketch_owner!=source_body&&sketch_owner!=owner)||
                         !before_boundary(sketch->owner_container_id))))
                    throw std::invalid_argument(
                        "Invalid Sheet from Body RIP Sketch reference");
            }
        } else if(definition.source_face.reference.valid()||
                !definition.included_faces.empty()||
                !definition.rip_sketches.empty()) {
            throw std::invalid_argument(
                "A non-associative Sheet from Body marker cannot own source bindings");
        }
        for(const auto& binding:definition.child_bindings) {
            if(binding.feature_id.empty()||binding.region_id.empty()||
                    !generated.contains(binding.feature_id)||
                    !bound_features.insert(binding.feature_id).second||
                    !regions.insert(binding.region_id).second||
                    binding.faces.empty())
                throw std::invalid_argument(
                    "Invalid Sheet from Body child binding");
            const auto* child=find_container(binding.feature_id);
            if(!child||body_owner_for_object(child->id)!=owner||
                    (binding.bend?child->feature_kind!=FeatureKind::Bend:
                        child->feature_kind!=FeatureKind::Flat))
                throw std::invalid_argument(
                    "Sheet from Body child kind or ownership is invalid: "+
                    binding.feature_id+" expected "+
                    (binding.bend?"Bend":"Flat")+" actual "+
                    (child?std::to_string(static_cast<int>(
                        child->feature_kind)):"missing"));
            if(binding.bend&&child->bend.conversion_base_extensions.has_value()==binding.detached)
                throw std::invalid_argument("Sheet from Body Bend correction basis is missing or inconsistent.");
            const auto child_entry=std::ranges::find(owner->entries,
                child->id,&PartHistoryEntry::id);
            if(child_entry==owner->entries.end()||child_entry<=boundary)
                throw std::invalid_argument(
                    "Sheet from Body child must follow its conversion");
            if(!binding.detached&&!binding.parent_feature_id.empty()) {
                const auto parent=std::ranges::find(owner->entries,binding.parent_feature_id,&PartHistoryEntry::id);
                if(parent==owner->entries.end()||parent<=boundary||parent>=child_entry||
                        !generated.contains(binding.parent_feature_id))
                    throw std::invalid_argument("Invalid Sheet from Body child binding");
            }
            if(!definition.boundary_graph.empty()&&!binding.detached&&!binding.root&&
                    (binding.parent_feature_id.empty()||binding.ordinary_attachment.size()!=3))
                throw std::invalid_argument("Invalid Sheet from Body child binding");
            if(binding.root)++roots;
            std::set<std::tuple<std::string,std::string,std::string,
                int,int,double,double,double,double,double,double,double,
                double,double,double,double,double,bool>> faces;
            for(const auto& face:binding.faces) {
                const auto& surface=face.last_valid_surface;
                const auto finite=[](kernel::Vec3 value) {
                    return std::isfinite(value.x)&&std::isfinite(value.y)&&
                        std::isfinite(value.z);
                };
                if(!valid_source_owner(face.reference,
                        binding.references_valid&&!binding.detached)||
                        (face.side!=1&&face.side!=-1)||
                        !finite(surface.origin)||!finite(surface.axis)||
                        !finite(surface.radial)||
                        surface.axis.x*surface.axis.x+
                            surface.axis.y*surface.axis.y+
                            surface.axis.z*surface.axis.z<=1e-24||
                        !std::isfinite(surface.radius)||surface.radius<0||
                        !std::isfinite(surface.axial_min)||
                        !std::isfinite(surface.axial_max)||
                        (surface.kind!=kernel::SurfaceGeometry::Kind::Plane&&
                         surface.kind!=
                            kernel::SurfaceGeometry::Kind::Cylinder)||
                        !faces.emplace(face.reference.owner_id,
                            face.reference.semantic_key,
                            face.reference.instance_path,
                            static_cast<int>(face.role),
                            static_cast<int>(surface.kind),
                            surface.origin.x,surface.origin.y,
                            surface.origin.z,surface.axis.x,surface.axis.y,
                            surface.axis.z,surface.radial.x,
                            surface.radial.y,surface.radial.z,
                            surface.radius,surface.axial_min,
                            surface.axial_max,
                            surface.reversed).second)
                    throw std::invalid_argument(
                        "Invalid Sheet from Body source face binding");
            }
            std::set<std::tuple<std::string,std::string,std::string>> edges;
            for(const auto& edge:binding.edges) {
                if(!valid_source_owner(edge.reference,
                        binding.references_valid&&!binding.detached)||
                        (edge.direction!=1&&edge.direction!=-1)||
                        !edges.emplace(edge.reference.owner_id,
                            edge.reference.semantic_key,
                            edge.reference.instance_path).second)
                    throw std::invalid_argument(
                        "Invalid Sheet from Body source edge binding");
                for(const auto point:edge.last_valid_endpoints)
                    if(!std::isfinite(point.x)||!std::isfinite(point.y)||
                            !std::isfinite(point.z))
                        throw std::invalid_argument(
                            "Invalid Sheet from Body source edge position");
            }
        }
        if(!definition.child_bindings.empty()&&
                (roots<1||
                 (definition.rip_sketches.empty()&&roots!=1)||
                 !definition.child_bindings.front().root||
                 definition.child_bindings.front().feature_id!=
                    definition.generated_features.front()))
            throw std::invalid_argument(
                "Sheet from Body must retain its root source regions");
    }
}

void PartDocument::validate_sheet_profiles() const {
    std::map<std::string,std::vector<const HistoryContainer*>> children;
    for(const auto& feature:history) {
        const auto& binding=feature.sheet_profile_binding;
        if(binding.parent_id.empty()) {
            if(!binding.curve_id.empty()||binding.reversed||binding.width)
                throw std::invalid_argument(
                    "Incomplete Sheet Profile child binding");
            continue;
        }
        const auto* parent=find_container(binding.parent_id);
        if(!parent||parent->feature_kind!=FeatureKind::SheetProfile||
           binding.curve_id.empty()||
           (feature.feature_kind!=FeatureKind::Flat&&
            feature.feature_kind!=FeatureKind::Bend))
            throw std::invalid_argument("Invalid Sheet Profile child binding");
        if(body_owner_for_object(parent->id)!=body_owner_for_object(feature.id))
            throw std::invalid_argument(
                "Sheet Profile children must remain in the owning Body");
        if(binding.width) {
            auto definition=parent->sheet_profile;
            definition.width=*binding.width;
            validate_sheet_profile_width(definition);
        }
        children[parent->id].push_back(&feature);
    }
    for(const auto& profile:history) {
        if(profile.feature_kind!=FeatureKind::SheetProfile)continue;
        const auto source=std::ranges::find(sketches,
            profile.sheet_profile.sketch_id,&zima::sketcher::Sketch::id);
        if(source==sketches.end()||source->owner_container_id!=profile.id)
            throw std::invalid_argument(
                "Sheet Profile must own its driving Sketch");
        const auto route=sheet_profile_route(
            *source,profile.sheet_profile.start_point_id);
        const auto bound=children.find(profile.id);
        if(bound==children.end()||bound->second.size()!=route.spans.size())
            throw std::invalid_argument(
                "Sheet Profile must own one feature for every path span");
        std::map<std::string,const HistoryContainer*> by_curve;
        for(const auto* child:bound->second)
            if(!by_curve.emplace(child->sheet_profile_binding.curve_id,child).second)
                throw std::invalid_argument(
                    "Sheet Profile path span has more than one child");
        std::string first_feature;
        for(const auto& span:route.spans) {
            const auto child=by_curve.find(span.curve_id);
            if(child==by_curve.end()||
               (span.kind==SheetProfileSpanKind::Flat&&
                    child->second->feature_kind!=FeatureKind::Flat)||
               (span.kind==SheetProfileSpanKind::Bend&&
                    child->second->feature_kind!=FeatureKind::Bend)||
               child->second->sheet_profile_binding.reversed!=span.reversed)
                throw std::invalid_argument(
                    "Sheet Profile child does not match its path span");
            if(first_feature.empty())first_feature=child->second->id;
        }
        if(first_feature.empty()||
           profile.sheet_profile.master_feature_id!=first_feature)
            throw std::invalid_argument(
                "Sheet Profile width must be driven by its first feature");
        const auto parent_order=std::ranges::find(history_order,profile.id,
            &PartHistoryEntry::id);
        if(parent_order==history_order.end())
            throw std::invalid_argument(
                "Sheet Profile is missing from Part history");
        // The parent and its ordinary executable children are one atomic
        // history group. Logical route order is stored by curve identity and
        // presented below the Profile in the Tree.
        std::set<std::string> remaining;
        for(const auto& [curve,child]:by_curve)remaining.insert(child->id);
        auto row=std::next(parent_order);
        while(row!=history_order.end()&&remaining.erase(row->id))++row;
        if(!remaining.empty())
            throw std::invalid_argument(
                "Sheet Profile children must remain one history group");
        const auto* owner=body_owner_for_object(profile.id);
        if(!owner)throw std::invalid_argument(
            "Sheet Profile must remain in one Body");
        const auto body_parent=std::ranges::find(owner->entries,profile.id,
            &PartHistoryEntry::id);
        if(body_parent==owner->entries.end())throw std::invalid_argument(
            "Sheet Profile is missing from Body history");
        const auto begin=static_cast<std::size_t>(
            body_parent-owner->entries.begin());
        const auto end=begin+1+route.spans.size();
        if(owner->cursor>begin&&owner->cursor<end)
            throw std::invalid_argument(
                "History insertion cannot split a Sheet Profile");
    }
}

const SheetFromBodyChildBinding*
PartDocument::sheet_from_body_binding_for_child(const std::string& id,
        const HistoryContainer** parent) const {
    if(parent)*parent=nullptr;
    for(const auto& candidate:history) {
        if(candidate.feature_kind!=FeatureKind::SheetFromBody)continue;
        const auto binding=std::ranges::find(
            candidate.sheet_from_body.child_bindings,id,
            &SheetFromBodyChildBinding::feature_id);
        if(binding==candidate.sheet_from_body.child_bindings.end()||
                binding->detached)
            continue;
        if(parent)*parent=&candidate;
        return &*binding;
    }
    return nullptr;
}

bool PartDocument::sheet_from_body_child_bound(
        const std::string& id) const {
    return sheet_from_body_binding_for_child(id)!=nullptr;
}

}  // namespace zima::document
