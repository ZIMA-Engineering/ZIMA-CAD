#include <zima/workspace/native_documents.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/document/bend.hpp>
#include <zima/kernel/sheet_reference_aliases.hpp>
#include <zima/document/cache_storage.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/drawing_view_operations.hpp>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/drawing/drawing_template.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <algorithm>
#include <charconv>
#include <limits>
#include <cmath>
#include <tuple>
#include <nlohmann/json.hpp>
#include <iostream>
#include <fstream>
#include <iterator>
#include "drawing_camera_dimension_repair.hpp"
#include "drawing_section_comparison.hpp"

namespace {
auto comparable_history(std::vector<zima::document::HistoryContainer> history) {
    // Regeneration writes embedded native Sketch JSON in its normal
    // formatted representation. Whitespace is not an authored modeling edit;
    // retain every parsed field, including signed floating-point zero.
    for(auto& item:history)zima::document::visit_feature_sketches(item,[](auto& sketch,std::size_t){sketch=nlohmann::json::parse(sketch).dump();});
    return history;
}
bool same_authored_sketch_definition(const zima::sketcher::Sketch& before,
        const zima::sketcher::Sketch& after) {
    auto normalize=[](const zima::sketcher::Sketch& sketch) {
        auto value=nlohmann::json::parse(sketch.serialized());
        for(const auto* field:{"resolved_origin","resolved_x_axis",
                "resolved_y_axis","resolved_normal"})value.erase(field);
        for(auto& reference:value.at("external_references")) {
            // Projected points and exact sampled support packets are derived
            // from the persisted source identity. A format regeneration may
            // refresh them, but never its source, kind, side or editability.
            reference.erase("cached_points");
            reference.erase("cached_paths");
            reference.erase("exact_spline");
        }
        return value;
    };
    auto old_definition=normalize(before);
    const auto new_definition=normalize(after);
    // `broken` is resolved diagnostic state, not authored reference intent.
    // Permit only a successful regeneration improvement; a newly broken
    // reference remains a blocking definition difference.
    auto& old_references=old_definition.at("external_references");
    const auto& new_references=new_definition.at("external_references");
    for(std::size_t index=0;
            index<std::min(old_references.size(),new_references.size());++index)
        if(old_references[index].value("broken",false)&&
                !new_references[index].value("broken",false))
            old_references[index]["broken"]=false;
    return old_definition==new_definition;
}
nlohmann::json reparameterize_legacy_single_orientation_placements(
        zima::document::PartDocument& part,
        const std::vector<zima::kernel::BodyResult>& cached) {
    zima::kernel::ViewerReferenceGeometry geometry;
    for (const auto& boundary : cached)
        zima::workspace::append_reference_geometry(
            geometry, boundary.mesh.original_references);
    zima::workspace::append_reference_geometry(
        geometry, part.origin_viewer_mesh().original_references);
    zima::workspace::append_reference_geometry(
        geometry, part.body_origin_reference_geometry());
    zima::workspace::append_reference_geometry(
        geometry, part.history_origin_reference_geometry_before({}));
    zima::workspace::append_reference_geometry(
        geometry, part.construction_viewer_mesh().original_references);
    zima::workspace::append_reference_geometry(
        geometry, part.sketch_placement_reference_geometry());

    nlohmann::json migrations = nlohmann::json::array();
    const auto normalize = [&](zima::document::Placement& placement,
            const std::string& owner, const char* kind,
            const std::optional<std::size_t> input_boundary) {
        const auto before = placement;
        // A full cache contains successive versions of the same persistent
        // original face. Use each exact boundary from newest to oldest rather
        // than letting an older duplicate in the aggregated geometry choose a
        // different plane. The aggregate remains a fallback for datum-only
        // references which do not belong to a calculated Body boundary.
        bool normalized{};
        if(input_boundary&&*input_boundary<cached.size()) {
            auto candidate=before;
            if(zima::document::reparameterize_single_orientation_placement(
                    candidate,cached[*input_boundary].mesh.original_references)) {
                placement=std::move(candidate);
                normalized=true;
            }
        }
        for (auto boundary = cached.rbegin(); boundary != cached.rend();
                ++boundary) {
            if(normalized)break;
            auto candidate = before;
            if (zima::document::reparameterize_single_orientation_placement(
                    candidate, boundary->mesh.original_references)) {
                placement = std::move(candidate);
                normalized = true;
                break;
            }
        }
        if (!normalized) normalized =
            zima::document::reparameterize_single_orientation_placement(
                placement, geometry);
        if (!normalized || placement == before) return;
        migrations.push_back({
            {"owner", owner}, {"kind", kind},
            {"absolute_rotation_before", {before.absolute_rotation_x,
                before.absolute_rotation_y, before.absolute_rotation_z}},
            {"absolute_rotation_after", {placement.absolute_rotation_x,
                placement.absolute_rotation_y,
                placement.absolute_rotation_z}},
            {"resolved_rotation", {before.rotation_x, before.rotation_y,
                before.rotation_z}}});
    };
    for (std::size_t index=0;index<part.history.size();++index) {
        auto& feature=part.history[index];
        normalize(feature.placement,feature.id,"history",
            index?std::optional<std::size_t>{index-1}:std::nullopt);
    }
    const auto bodies = part.body_history.bodies();
    for (const auto& original : bodies) {
        auto body = original;
        normalize(body.scope.placement,body.scope.id,"body",std::nullopt);
        if (body != original) part.body_history.update_body(std::move(body));
    }
    return migrations;
}
bool settle_declared_placement_migrations(
        zima::document::PartDocument& authored,
        const zima::workspace::Workspace& live,
        nlohmann::json& migrations) {
    bool changed{};
    for(auto& migration:migrations) {
        const auto owner=migration.value("owner",std::string{});
        const auto kind=migration.value("kind",std::string{});
        const auto geometry=zima::workspace::placement_edit_geometry(
            live,authored.document_id,owner);
        if(kind=="history") {
            const auto found=std::ranges::find(
                authored.history,owner,&zima::document::HistoryContainer::id);
            if(found==authored.history.end())
                throw std::runtime_error(
                    "Declared history placement migration owner is missing");
            const auto before=found->placement;
            if(!zima::document::reparameterize_single_orientation_placement(
                    found->placement,geometry))
                throw std::runtime_error(
                    "Declared history placement migration cannot be settled");
            changed=changed||found->placement!=before;
            migration["absolute_rotation_after"]={
                found->placement.absolute_rotation_x,
                found->placement.absolute_rotation_y,
                found->placement.absolute_rotation_z};
        } else if(kind=="body") {
            const auto* existing=authored.body_history.find(owner);
            if(!existing)
                throw std::runtime_error(
                    "Declared Body placement migration owner is missing");
            auto body=*existing;
            const auto before=body.scope.placement;
            if(!zima::document::reparameterize_single_orientation_placement(
                    body.scope.placement,geometry))
                throw std::runtime_error(
                    "Declared Body placement migration cannot be settled");
            changed=changed||body.scope.placement!=before;
            migration["absolute_rotation_after"]={
                body.scope.placement.absolute_rotation_x,
                body.scope.placement.absolute_rotation_y,
                body.scope.placement.absolute_rotation_z};
            if(body.scope.placement!=before)
                authored.body_history.update_body(std::move(body));
        } else {
            throw std::runtime_error(
                "Declared placement migration kind is invalid");
        }
    }
    return changed;
}
void collect_entity_ids(const nlohmann::json& value,std::set<std::string>& ids) {
    if(value.is_object()) {
        if(const auto id=value.find("id");id!=value.end()&&id->is_string())
            ids.insert(id->get<std::string>());
        for(const auto& child:value)collect_entity_ids(child,ids);
    } else if(value.is_array())for(const auto& child:value)
        collect_entity_ids(child,ids);
}
std::vector<std::set<std::string>> sketch_entity_ids(
        const zima::document::PartDocument& part) {
    std::vector<std::set<std::string>> result;
    const auto append=[&](const auto& sketch) {
        std::set<std::string> ids;
        collect_entity_ids(nlohmann::json::parse(sketch),ids);
        result.push_back(std::move(ids));
    };
    for(const auto& sketch:part.sketches)append(sketch.serialized());
    for(const auto& feature:part.history)
        zima::document::visit_feature_sketches(feature,
            [&](const auto& sketch,std::size_t){append(sketch);});
    return result;
}
bool same_history_structure(const zima::document::PartDocument& before,
        const zima::document::PartDocument& after) {
    if(before.body_history!=after.body_history||
            before.history_order!=after.history_order||
            before.history.size()!=after.history.size()||
            before.constructions.size()!=after.constructions.size())return false;
    for(std::size_t index=0;index<before.history.size();++index) {
        const auto& left=before.history[index];const auto& right=after.history[index];
        if(left.id!=right.id||left.feature_id!=right.feature_id||
                left.feature_parent_id!=right.feature_parent_id||
                left.name!=right.name||left.feature_kind!=right.feature_kind||
                left.container_origin!=right.container_origin||
                left.combine_mode!=right.combine_mode||
                left.suppressed!=right.suppressed||
                left.value_locks!=right.value_locks)return false;
    }
    for(std::size_t index=0;index<before.constructions.size();++index)
        if(before.constructions[index].id!=after.constructions[index].id||
                before.constructions[index].kind!=after.constructions[index].kind)
            return false;
    return sketch_entity_ids(before)==sketch_entity_ids(after);
}
bool resolved_reference_state_improvement(const nlohmann::json& change) {
    const auto path=change.value("path",std::string{});
    return change.value("op",std::string{})=="replace"&&
        change.contains("value")&&change.at("value").is_boolean()&&
        ((path.ends_with("/broken")&&!change.at("value").get<bool>())||
         (path.ends_with("/reference_valid")&&
            change.at("value").get<bool>()));
}
bool allowed_topology_migration_change(const nlohmann::json& change) {
    const auto path=change.value("path",std::string{});
    // Regeneration may refresh only derived bookkeeping. In particular, a
    // topology migration must never rewrite an authored reference, placement,
    // Sketch definition, side choice or history parameter merely because the
    // calculated BodyResult uses a newer native representation.
    return path=="/calculation_definition_fingerprint"||
        path=="/user_parameters/mass"||
        path.starts_with("/user_parameter_values/mass/")||
        resolved_reference_state_improvement(change);
}
bool topology_migration_preserves_authored_definition(
        const zima::document::PartDocument& before,
        const zima::document::PartDocument& after,
        nlohmann::json& changes) {
    changes=nlohmann::json::diff(before.serialized(),after.serialized());
    return std::ranges::all_of(changes,allowed_topology_migration_change);
}
// Explicit offline verification: a plane has many valid representative origins.
// Accept only a tangential shift with the same oriented normal and identity;
// do not relax the ordinary topology migration or any product reference solver.
bool equivalent_plane_target_refresh(const nlohmann::json& before,
        const nlohmann::json& after,nlohmann::json& changes) {
    changes=nlohmann::json::diff(before,after);
    for(const auto& change:changes) {
        if(allowed_topology_migration_change(change))continue;
        const auto path=change.value("path",std::string{});
        auto vector=path.rfind("/origin/");
        if(vector==std::string::npos)vector=path.rfind("/normal/");
        if(change.value("op",std::string{})!="replace"||vector==std::string::npos||
                !path.starts_with("/history/")||path.find("/feature/sides/")==std::string::npos||
                path.find("/targets/")==std::string::npos)return false;
        try {
            const auto pointer=nlohmann::json::json_pointer(path.substr(0,vector));
            auto a=before.at(pointer),b=after.at(pointer);
            if(a.value("kind",std::string{})!="plane"||b.value("kind",std::string{})!="plane")return false;
            const auto p=a.at("origin").get<std::array<double,3>>();
            const auto q=b.at("origin").get<std::array<double,3>>();
            const auto n=a.at("normal").get<std::array<double,3>>();
            const auto m=b.at("normal").get<std::array<double,3>>();
            double offset{},norm{},normal_error{};
            for(std::size_t i=0;i<3;++i) {
                if(!std::isfinite(p[i])||!std::isfinite(q[i])||!std::isfinite(n[i])||!std::isfinite(m[i]))return false;
                offset+=(q[i]-p[i])*n[i];norm+=n[i]*n[i];normal_error+=(m[i]-n[i])*(m[i]-n[i]);
            }
            if(norm<1e-20||std::sqrt(normal_error)>1e-12||std::abs(offset)>1e-7*std::sqrt(norm))return false;
            a.erase("origin");a.erase("normal");b.erase("origin");b.erase("normal");
            if(a!=b)return false;
        } catch(const std::exception&) {return false;}
    }
    return true;
}
void verify_equivalent_plane_target_refresh() {
    const auto source=nlohmann::json::parse(R"({"history":[{"feature":{"sides":[{"targets":[{"kind":"plane","origin":[0,0,5],"normal":[0,0,1],"owner_id":"source","semantic_key":"plane-1","side":1}]}],"distance":10}}]})");
    const nlohmann::json::json_pointer target("/history/0/feature/sides/0/targets/0");
    auto verify=[&](const nlohmann::json& before,const nlohmann::json& after,bool expected) {
        nlohmann::json changes;
        if(equivalent_plane_target_refresh(before,after,changes)!=expected)
            throw std::runtime_error("Equivalent plane target verification failed: "+changes.dump());
    };
    verify(source,source,true);
    auto tangent=source;tangent.at(target)["origin"]={100,-50,5};
    verify(source,tangent,true);
    auto changed=tangent;changed.at(target)["origin"][2]=5.001;
    verify(source,changed,false);
    changed=tangent;changed.at(target)["normal"]={0,0,-1};verify(source,changed,false);
    changed=tangent;changed.at(target)["normal"]={0.001,0,1};verify(source,changed,false);
    for(const auto* field:{"owner_id","semantic_key","kind"}) {
        changed=tangent;changed.at(target)[field]="different";verify(source,changed,false);
    }
    changed=tangent;changed.at(target)["side"]=-1;verify(source,changed,false);
    changed=tangent;changed["history"][0]["feature"]["distance"]=11;verify(source,changed,false);
    changed=tangent;changed.at(target)["origin"][0]=std::numeric_limits<double>::infinity();
    verify(source,changed,false);
    auto zero=source;zero.at(target)["normal"]={0,0,0};
    changed=zero;changed.at(target)["origin"]={10,0,5};verify(zero,changed,false);
    changed=tangent;changed.at(target).erase("side");verify(source,changed,false);
    std::cout<<"Equivalent plane refresh: 13 positive and negative checks passed\n";
}
void erase_optional_calculation_caches(nlohmann::json& value) {
    if(value.is_object()) {
        value.erase("measured_area");
        value.erase("kernel_bindings");
        value.erase("measurement_sources");
        value.erase("kernel_shape");
        for(auto& child:value)erase_optional_calculation_caches(child);
    } else if(value.is_array())for(auto& child:value)
        erase_optional_calculation_caches(child);
}
auto reference_identity_key(const auto& reference) {
    return std::tuple{reference.owner_id,reference.semantic_key,
        reference.instance_path};
}
auto edge_order_key(const zima::kernel::ViewerEdge& edge) {
    const auto& first=edge.points.front();
    const auto& last=edge.points.back();
    return std::tuple{edge.reference.owner_id,edge.reference.semantic_key,
        edge.reference.instance_path,edge.reference.display_owner_id,
        edge.measured_length.has_value(),edge.measured_length.value_or(0.0),
        edge.surface_result,edge.parameter_seam,first.x,first.y,first.z,
        last.x,last.y,last.z,edge.points.size()};
}
zima::kernel::ViewerReferenceGeometry canonical_reference_geometry(
        const zima::kernel::ViewerReferenceGeometry& geometry) {
    zima::kernel::ViewerReferenceGeometry result;
    // Display tessellation is deliberately not part of this verification
    // contract. Keep only the exact reference entities and put every parallel
    // serialized array into a deterministic persistent-identity order. OCCT
    // may enumerate the same result in a different traversal order.
    result.triangle_references=geometry.triangle_references;
    std::ranges::sort(result.triangle_references,{},reference_identity_key<
        zima::kernel::FaceReference>);
    result.edges=geometry.edges;
    std::ranges::sort(result.edges,{},edge_order_key);
    result.points=geometry.points;
    std::ranges::sort(result.points,{},[](const zima::kernel::ViewerPoint& point) {
        return std::tuple{point.reference.owner_id,point.reference.semantic_key,
            point.reference.instance_path,point.surface_result};
    });
    result.axes=geometry.axes;
    std::ranges::sort(result.axes,{},[](const zima::kernel::ViewerAxis& axis) {
        return std::tuple{axis.reference.owner_id,axis.reference.semantic_key,
            axis.reference.instance_path,axis.point.x,axis.point.y,axis.point.z,
            axis.direction.x,axis.direction.y,axis.direction.z,
            axis.display_length};
    });
    return result;
}
nlohmann::json calculated_reference_contract(
        const zima::kernel::ViewerReferenceGeometry& geometry) {
    const auto canonical=canonical_reference_geometry(geometry);
    auto result=zima::document::serialize_viewer_reference_geometry(canonical);
    erase_optional_calculation_caches(result);
    for(auto& reference:result.at("references"))
        for(const auto* name:{"surface","contour_surface"}) {
            const auto found=reference.find(name);
            if(found==reference.end())continue;
            auto& surface=*found;
            const auto kind=static_cast<zima::kernel::SurfaceGeometry::Kind>(
                surface.at("kind").get<int>());
            if(kind==zima::kernel::SurfaceGeometry::Kind::Plane) {
                // A plane's persisted side is its oriented normal.  (+N,
                // reversed) and (-N, not reversed) are the same exact support
                // and side. Any point in the plane is an equivalent origin.
                if(surface.at("reversed").get<bool>())
                    for(auto& coordinate:surface.at("axis"))
                        coordinate=-coordinate.get<double>();
                const auto& axis=surface.at("axis");
                const auto& origin=surface.at("origin");
                double length{},distance{};
                for(std::size_t coordinate=0;coordinate<3;++coordinate) {
                    const double a=axis[coordinate],o=origin[coordinate];
                    length+=a*a;distance+=a*o;
                }
                auto canonical_origin=nlohmann::json::array();
                for(const auto& coordinate:axis)
                    canonical_origin.push_back(
                        coordinate.get<double>()*distance/length);
                surface["origin"]=std::move(canonical_origin);
                surface["reversed"]=false;
                surface.erase("radial");
            } else if(kind==zima::kernel::SurfaceGeometry::Kind::Cylinder||
                    kind==zima::kernel::SurfaceGeometry::Kind::Cone) {
                // The angular zero direction is arbitrary on an axially
                // symmetric support. Its exact trim is owned by the boundary.
                surface.erase("radial");
            }
        }
    // Triangles and sampled edge points are display tessellation. They may be
    // regenerated with a different sampling while the exact reference curve,
    // surface and persistent identity remain unchanged.
    for(const auto* field:{"vertices_binary","triangles_binary",
            "triangle_reference_runs_binary","edge_points_binary",
            "edge_offsets_binary","point_positions_binary","edge_splines"})
        result.erase(field);
    // Vertex identities remain exact in point_references_binary. Their
    // coordinates are redundant edge endpoints and periodic seams may choose
    // another parameter origin for the same closed analytic boundary.
    return result;
}
bool approximately_same_contract(const nlohmann::json& left,
        const nlohmann::json& right) {
    if(left.is_number()&&right.is_number()) {
        const double a=left.get<double>(),b=right.get<double>();
        return std::abs(a-b)<=std::max(1.0e-7,
            1.0e-9*std::max(std::abs(a),std::abs(b)));
    }
    if(left.type()!=right.type())return false;
    if(left.is_array()) {
        if(left.size()!=right.size())return false;
        for(std::size_t index=0;index<left.size();++index)
            if(!approximately_same_contract(left[index],right[index]))return false;
        return true;
    }
    if(left.is_object()) {
        if(left.size()!=right.size())return false;
        for(const auto& [key,value]:left.items()) {
            const auto found=right.find(key);
            if(found==right.end()||
                    !approximately_same_contract(value,*found))return false;
        }
        return true;
    }
    return left==right;
}
bool same_reference_curves(const zima::kernel::ViewerReferenceGeometry& left,
        const zima::kernel::ViewerReferenceGeometry& right) {
    if(left.edges.size()!=right.edges.size())return false;
    std::vector<const zima::kernel::ViewerEdge*> left_edges,right_edges;
    left_edges.reserve(left.edges.size());right_edges.reserve(right.edges.size());
    for(const auto& edge:left.edges)left_edges.push_back(&edge);
    for(const auto& edge:right.edges)right_edges.push_back(&edge);
    const auto edge_less=[](const auto* a,const auto* b) {
        return edge_order_key(*a)<edge_order_key(*b);
    };
    std::ranges::sort(left_edges,edge_less);
    std::ranges::sort(right_edges,edge_less);
    const auto distance_squared=[](const auto& a,const auto& b) {
        const double x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
        return x*x+y*y+z*z;
    };
    const auto same_point=[&](const auto& a,const auto& b) {
        return distance_squared(a,b)<=1.0e-12;
    };
    const auto point_segment_distance_squared=[&](const auto& p,
            const auto& a,const auto& b) {
        const double x=b.x-a.x,y=b.y-a.y,z=b.z-a.z;
        const double length=x*x+y*y+z*z;
        const double parameter=length<=1e-24?0.:std::clamp(
            ((p.x-a.x)*x+(p.y-a.y)*y+(p.z-a.z)*z)/length,0.,1.);
        const zima::kernel::Vec3 projected{
            a.x+parameter*x,a.y+parameter*y,a.z+parameter*z};
        return distance_squared(p,projected);
    };
    const auto follows_polyline=[&](const auto& source,const auto& target) {
        if(target.size()<2)return false;
        for(const auto& point:source) {
            double best=std::numeric_limits<double>::infinity();
            for(std::size_t segment=1;segment<target.size();++segment)
                best=std::min(best,point_segment_distance_squared(point,
                    target[segment-1],target[segment]));
            if(best>1.0e-12)return false;
        }
        return true;
    };
    const auto spline_contract=[](const zima::kernel::BSplineGeometry& curve) {
        auto poles=nlohmann::json::array();
        for(const auto& point:curve.poles)
            poles.push_back({point.x,point.y,point.z});
        return nlohmann::json{{"degree",curve.degree},
            {"poles",std::move(poles)},{"knots",curve.knots},
            {"weights",curve.weights}};
    };
    for(std::size_t index=0;index<left_edges.size();++index) {
        const auto& a=*left_edges[index];const auto& b=*right_edges[index];
        if(a.reference!=b.reference||a.points.size()<2||b.points.size()<2)
            return false;
        // A UV seam is not a physical boundary and is deliberately neither
        // drawn nor pickable. Its radial parameter origin may move while the
        // exact supporting periodic face and persistent edge identity remain.
        if(a.parameter_seam||b.parameter_seam)continue;
        const bool closed_a=same_point(a.points.front(),a.points.back());
        const bool closed_b=same_point(b.points.front(),b.points.back());
        if(closed_a!=closed_b)return false;
        if(!closed_a&&(!same_point(a.points.front(),b.points.front())||
                !same_point(a.points.back(),b.points.back())))return false;
        if(a.exact_spline&&b.exact_spline&&
                approximately_same_contract(
                    spline_contract(*a.exact_spline),
                    spline_contract(*b.exact_spline)))continue;
        // Matching vertices are already witnesses for both directed
        // point-to-segment distances. Avoid a quadratic search for unchanged
        // long polylines; retain that search for different tessellations.
        if(a.points.size()==b.points.size()&&
                std::equal(a.points.begin(),a.points.end(),b.points.begin(),same_point))continue;
        if(!follows_polyline(a.points,b.points)||
                !follows_polyline(b.points,a.points))return false;
    }
    return true;
}
nlohmann::json annotated_contract_diff(const nlohmann::json& before,
        const nlohmann::json& after) {
    auto changes=nlohmann::json::diff(before,after);
    for(auto& change:changes)if(change.value("op",std::string{})=="replace"||
            change.value("op",std::string{})=="remove") {
        try {
            const auto pointer=nlohmann::json::json_pointer(
                change.at("path").get<std::string>());
            change["previous"]=before.at(pointer);
        } catch(const std::exception&) {}
    }
    return changes;
}
nlohmann::json compare_semantic_reference_contracts(
    const zima::kernel::ViewerReferenceGeometry& before,
    const zima::kernel::ViewerReferenceGeometry& after);
std::string format_migration_calculated_contract_error(
        const std::vector<zima::kernel::BodyResult>& before,
        const std::vector<zima::kernel::BodyResult>& after,
        bool added_exact_surface_data=false,bool allow_compact_prefix_properties=false) {
    if(before.size()!=after.size())return "boundary count "+
        std::to_string(before.size())+" -> "+std::to_string(after.size());
    for(std::size_t index=0;index<before.size();++index) {
        const auto phase_start=std::chrono::steady_clock::now();
        const auto phase=[&](const char* name) {
            if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::cerr<<"Contract boundary="<<index<<' '<<name<<" elapsed-ms="
                <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-phase_start).count()<<'\n';
        };
        auto old_references=calculated_reference_contract(
            before[index].mesh.original_references);
        auto new_references=calculated_reference_contract(
            after[index].mesh.original_references);
        phase("reference serialization");
        if(added_exact_surface_data) {
            // The upgraded packets add exact support/continuation metadata.
            // Exempt additions only; never hide a changed or removed existing
            // support, side, identity or branch. A second native regeneration
            // below compares the complete new contract without this exemption.
            const auto remove_added_data=[](const auto& self,
                    const nlohmann::json& old_value,nlohmann::json& new_value)->void {
                if(old_value.is_object()&&new_value.is_object()) {
                    for(const auto* field:{"exact_surface","surface",
                            "contour_surface","continuation_group"})
                        if(!old_value.contains(field))new_value.erase(field);
                    for(const auto& [key,child]:old_value.items())
                        if(new_value.contains(key))self(self,child,new_value[key]);
                } else if(old_value.is_array()&&new_value.is_array()&&
                        old_value.size()==new_value.size())
                    for(std::size_t i=0;i<old_value.size();++i)
                        self(self,old_value[i],new_value[i]);
            };
            remove_added_data(remove_added_data,old_references,new_references);
        }
        bool references_equal=approximately_same_contract(old_references,new_references);
        if(!references_equal&&added_exact_surface_data)
            references_equal=compare_semantic_reference_contracts(
                before[index].mesh.original_references,
                after[index].mesh.original_references).at("equal_except_declared_added_surface_data").get<bool>();
        if(!references_equal||
                !same_reference_curves(
                    before[index].mesh.original_references,
                    after[index].mesh.original_references))
            return "boundary "+std::to_string(index)+
                " changed original reference geometry";
        phase("reference comparison");
        // Comparing two scalars must not serialize the complete native BRep,
        // display meshes and all retained history archives a second time.
        const auto same_property=[](double a,double b) {
            return std::abs(a-b)<=std::max(1.0e-6,
                1.0e-8*std::max(std::abs(a),std::abs(b)));
        };
        const bool omitted_prefix_properties=allow_compact_prefix_properties&&index+1<before.size()&&
            !before[index].physical_properties_current&&before[index].kernel_shape.empty()&&
            before[index].kernel_compound_bodies.empty();
        if(!omitted_prefix_properties&&(!same_property(before[index].volume,after[index].volume)||
                !same_property(before[index].surface_area,after[index].surface_area)))
            return "boundary "+std::to_string(index)+
                " changed volume "+nlohmann::json(before[index].volume).dump()+" -> "+
                nlohmann::json(after[index].volume).dump()+" or surface area "+
                nlohmann::json(before[index].surface_area).dump()+" -> "+
                nlohmann::json(after[index].surface_area).dump();
    }
    return {};
}
bool only_declared_placement_numeric_normalization(
        const nlohmann::json& before,const nlohmann::json& after,
        bool allow_absolute_rotation=true) {
    const auto changes=nlohmann::json::diff(before,after);
    if(changes.empty())return true;
    constexpr double zero_tolerance=1.0e-12;
    const std::set<std::string> resolved_rotation_fields{
        "rotation_x","rotation_y","rotation_z"};
    const std::set<std::string> absolute_rotation_fields{
        "absolute_rotation_x","absolute_rotation_y","absolute_rotation_z"};
    for(const auto& change:changes) {
        const auto path=change.value("path",std::string{});
        if(path=="/calculation_definition_fingerprint")continue;
        if(!path.starts_with("/history/"))return false;
        const auto placement=path.find("/placement/");
        if(placement==std::string::npos)return false;
        const auto field=path.substr(placement+std::string("/placement/").size());
        if(field.find('/')!=std::string::npos||
                (!resolved_rotation_fields.contains(field)&&
                    !absolute_rotation_fields.contains(field)))return false;
        try {
            const auto pointer=nlohmann::json::json_pointer(path);
            const auto& old_value=before.at(pointer);
            const auto& new_value=after.at(pointer);
            if(!old_value.is_number()||!new_value.is_number())return false;
            const double old_number=old_value.get<double>();
            const double new_number=new_value.get<double>();
            const bool allowed=resolved_rotation_fields.contains(field)
                ?std::abs(old_number-new_number)<=zero_tolerance
                :allow_absolute_rotation&&std::abs(old_number)<=zero_tolerance&&
                    std::abs(new_number)<=zero_tolerance;
            if(!allowed)
                return false;
        } catch(const std::exception&) {
            return false;
        }
    }
    return true;
}
// Explicit offline authoring operation. Input must already satisfy the current
// native contract; the application retains no legacy reader or dual semantics.
std::map<std::string,double> reexpress_coordinates(zima::document::PartDocument& part) {
    using namespace zima;
    std::map<std::string,double> factors;
    std::set<std::pair<std::string,std::string>> bindings;
    const auto visit=[&](const sketcher::Sketch& sketch) {
        for(const auto& d:sketch.dimensions)if(sketcher::dimension_coordinate_sign(d,sketch.plane)<0) {
            const auto key="dimension:"+d.id;bindings.emplace(sketch.id,key);
            const auto name=part.dimension_identifiers.identifier(sketch.id,key);
            if(!name.empty())factors[name]=-1.;
        }
    };
    for(const auto& sketch:part.sketches)visit(sketch);
    for(const auto& feature:part.history)document::visit_feature_sketches(feature,[&](const auto& data,std::size_t){visit(sketcher::Sketch::from_serialized(data));});
    if(factors.empty()&&bindings.empty())return factors;
    if(!part.relations.empty())part.relations=document::RelationProgram(part.relations).reexpress_values(factors);
    auto table=document::parse_family_table(part.family_table);
    for(const auto& column:table.columns) {
        const auto binding=table.bindings.find(column);
        const bool flipped=binding==table.bindings.end()?factors.contains(column):
            binding->second.kind=="dimension"&&bindings.contains({binding->second.owner_id,binding->second.semantic_key});
        if(flipped)for(auto& row:table.instances)
            if(auto value=row.values.find(column);value!=row.values.end()&&!value->second.empty()) {
                double number{};const auto& text=value->second;
                const auto parsed=std::from_chars(text.data(),text.data()+text.size(),number);
                if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(number))
                    throw std::runtime_error("Family coordinate must be a finite native number");
                char buffer[64];const auto formatted=std::to_chars(buffer,buffer+sizeof(buffer),-number,std::chars_format::general,std::numeric_limits<double>::max_digits10);
                if(formatted.ec!=std::errc{})throw std::runtime_error("Cannot re-express Family coordinate");
                value->second.assign(buffer,formatted.ptr);
            }
    }
    part.family_table=document::serialize_family_table(table);
    return factors;
}
// Embedded FORM definitions own their calculated native source, rather than
// referring to a factory file. Rebuild that source before its receiving Part;
// changing its Sketch contract invalidates the previous calculation key.
std::size_t regenerate_embedded_forms(zima::document::PartDocument& part,
        zima::kernel::OcctKernel& engine,bool reexpress_coordinate_values) {
    using namespace zima;
    std::size_t count{};
    for(auto& feature:part.history)if(feature.feature_kind==document::FeatureKind::SheetForm) {
        auto embedded=document::PartDocument::from_serialized(nlohmann::json::parse(*feature.sheet_form.definition));
        count+=regenerate_embedded_forms(embedded,engine,
            reexpress_coordinate_values);
        if(reexpress_coordinate_values)
            static_cast<void>(reexpress_coordinates(embedded));
        std::set<std::string> evaluated;
        for(const auto& [row,packet]:embedded.family.evaluated)evaluated.insert(row);
        embedded.family.evaluated.clear();
        const auto id=embedded.document_id;workspace::Workspace live;live.add_part(embedded);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;policy.refresh_physical_properties=true;
        static_cast<void>(workspace::regenerate_part(live,engine,id,policy));
        for(const auto& row:document::parse_family_table(embedded.family_table).instances)
            if(evaluated.contains(row.id))static_cast<void>(workspace::open_family_instance(live,engine,id,row.name,false));
        const auto* current=live.open_part(id);
        if(!current)throw std::runtime_error("Embedded FORM conversion lost its Part");
        auto updated=current->session.document();
        auto calculated=current->session.calculated_boundaries();
        static_cast<void>(workspace::complete_part_physical_analysis(
            engine,updated,calculated,true));
        if(comparable_history(updated.history)!=comparable_history(embedded.history)||
                updated.body_history!=embedded.body_history||
                updated.sketches.size()!=embedded.sketches.size())
            throw std::runtime_error("Embedded FORM conversion changed authored history or Body roles");
        for(std::size_t i=0;i<embedded.sketches.size();++i)
            if(embedded.sketches[i].serialized()!=updated.sketches[i].serialized())
                throw std::runtime_error("Embedded FORM conversion changed authored Sketch geometry or references");
        feature.sheet_form.definition=std::make_shared<const std::string>(
            updated.serialized(calculated).dump());
        ++count;
    }
    return count;
}
void migrate_native_part_contract(const std::filesystem::path& source,
        const std::filesystem::path& output,
        const std::filesystem::path& report,bool upgrade_format) {
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal())
        throw std::runtime_error("Migration output must be separate from its source");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&& !input.eof())
        throw std::runtime_error("Cannot read native Part for migration");
    std::string migrated=original;
    constexpr std::string_view prefix="param.cpp_history=";
    std::size_t cursor{},change_count{};
    auto changed=nlohmann::json::array();
    const auto add_individual_centroid_contract=[](auto&& self,
            nlohmann::json& value)->std::size_t {
        std::size_t additions{};
        if(value.is_object()) {
            if(value.contains("origin_centerline")&&
                    value.contains("centroid_centerline")&&
                    !value.contains("individual_centroid_centerlines")) {
                value["individual_centroid_centerlines"]=false;
                ++additions;
            }
            for(auto& [key,child]:value.items())
                additions+=self(self,child);
        } else if(value.is_array())for(auto& child:value)
            additions+=self(self,child);
        return additions;
    };
    while(cursor<migrated.size()) {
        const auto line_end=migrated.find('\n',cursor);
        const auto physical_end=line_end==std::string::npos
            ?migrated.size():line_end;
        auto value_end=physical_end;
        if(value_end>cursor&&migrated[value_end-1]=='\r')--value_end;
        if(migrated.compare(cursor,prefix.size(),prefix)==0) {
            auto packet=nlohmann::json::parse(migrated.substr(
                cursor+prefix.size(),value_end-cursor-prefix.size()));
            const auto type=packet.value("type",std::string{});
            const auto centerline_additions=upgrade_format
                ?add_individual_centroid_contract(
                    add_individual_centroid_contract,packet):0;
            bool packet_changed=centerline_additions!=0;
            auto evidence=nlohmann::json{{"id",packet.value("id",std::string{})},
                {"type",type},
                {"individual_centroid_contracts_added",
                    centerline_additions}};
            if(type=="fillet"||type=="chamfer") {
                const bool add_method=!packet.contains("calculation_method");
                const bool add_end_faces=!packet.contains("route_end_faces");
                // Format 47 predates the selectable calculation path. Its
                // only behavior was the OCCT path, so preserve that authored
                // intent explicitly rather than silently selecting Automatic.
                if(add_method)packet["calculation_method"]="occt";
                const auto& routes=packet.at("routes");
                if(!routes.is_array()||routes.empty())
                    throw std::runtime_error(
                        "Edge-treatment migration found invalid routes");
                if(add_end_faces) {
                    auto ends=nlohmann::json::array();
                    for(std::size_t route=0;route<routes.size();++route)
                        ends.push_back({{"first",nullptr},{"last",nullptr}});
                    packet["route_end_faces"]=std::move(ends);
                }
                packet_changed=packet_changed||add_method||add_end_faces;
                evidence["routes"]=routes.size();
                evidence["calculation_method_added"]=add_method;
                evidence["route_end_faces_added"]=add_end_faces;
            }
            if(packet_changed) {
                const auto replacement=prefix.data()+packet.dump();
                migrated.replace(cursor,value_end-cursor,replacement);
                changed.push_back(std::move(evidence));
                ++change_count;
            }
        }
        const auto next=migrated.find('\n',cursor);
        cursor=next==std::string::npos?migrated.size():next+1;
    }
    bool format_upgraded{};
    if(upgrade_format) {
        constexpr std::string_view old_version="format_version=47";
        std::size_t version_count{};
        for(std::size_t position=migrated.find(old_version);
                position!=std::string::npos;
                position=migrated.find(old_version,position+1)) {
            const bool line_start=position==0||migrated[position-1]=='\n';
            const auto after=position+old_version.size();
            const bool line_end=after==migrated.size()||
                migrated[after]=='\n'||migrated[after]=='\r';
            if(line_start&&line_end)++version_count;
        }
        if(version_count!=1)throw std::runtime_error(
            "Expected exactly one native Part format 47 declaration");
        const auto position=migrated.find(old_version);
        migrated.replace(position,old_version.size(),"format_version=48");
        format_upgraded=true;
    }
    if(change_count==0&&!format_upgraded)throw std::runtime_error(
        "Native Part requires no empty edge-treatment end-face migration");
    // The added authored fields change the calculation fingerprint. A format
    // upgrade also crosses a validation boundary, so never offer its old
    // optional derived packet to the strict reader as current evidence.
    bool cache_removed{};
    if(change_count!=0||format_upgraded) {
        const auto cache=migrated.find("[CachedBodies]");
        if(cache==std::string::npos||
                (cache!=0&&migrated[cache-1]!='\n'))
            throw std::runtime_error("Native Part cache section is missing");
        const auto next_section=migrated.find("\n[",cache+1);
        if(next_section==std::string::npos)
            throw std::runtime_error("Native Part cache section is invalid");
        migrated.erase(cache,next_section+1-cache);
        cache_removed=true;
    }
    std::filesystem::create_directories(output.parent_path());
    std::ofstream native(output,std::ios::binary);
    native.write(migrated.data(),static_cast<std::streamsize>(migrated.size()));
    native.close();
    if(!native)throw std::runtime_error("Cannot write migrated native Part");
    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"migration",upgrade_format
            ?"part-format-47-to-48":"empty-edge-treatment-end-faces"},
        {"format_upgraded",format_upgraded},
        {"stale_derived_cache_removed",cache_removed},
        {"changed_containers",std::move(changed)},
        {"changed_container_count",change_count}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error("Cannot write migration evidence");
}
void upgrade_native_part_format_48_to_49(
        const std::filesystem::path& source,
        const std::filesystem::path& output,
        const std::filesystem::path& report) {
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal())
        throw std::runtime_error(
            "Format migration output must be separate from its source");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error(
        "Cannot read native Part for format migration");
    auto migrated=original;
    constexpr std::string_view old_version="format_version=48";
    std::size_t version_count{};
    for(std::size_t position=migrated.find(old_version);
            position!=std::string::npos;
            position=migrated.find(old_version,position+1)) {
        const bool line_start=position==0||migrated[position-1]=='\n';
        const auto after=position+old_version.size();
        const bool line_end=after==migrated.size()||
            migrated[after]=='\n'||migrated[after]=='\r';
        if(line_start&&line_end)++version_count;
    }
    if(version_count!=1)throw std::runtime_error(
        "Expected exactly one native Part format 48 declaration");
    const auto version=migrated.find(old_version);
    migrated.replace(version,old_version.size(),"format_version=49");
    bool cache_removed{};
    const auto cache=migrated.find("[CachedBodies]");
    if(cache!=std::string::npos&&(cache==0||migrated[cache-1]=='\n')) {
        const auto next_section=migrated.find("\n[",cache+1);
        if(next_section==std::string::npos)
            throw std::runtime_error("Native Part cache section is invalid");
        migrated.erase(cache,next_section+1-cache);
        cache_removed=true;
    }
    std::filesystem::create_directories(output.parent_path());
    std::ofstream native(output,std::ios::binary);
    native.write(migrated.data(),static_cast<std::streamsize>(migrated.size()));
    native.close();
    if(!native)throw std::runtime_error("Cannot write migrated native Part");
    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"migration","part-format-48-to-49"},
        {"format_upgraded",true},
        {"stale_derived_cache_removed",cache_removed},
        {"authored_definition_changed",false}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error("Cannot write migration evidence");
}
void upgrade_native_part_format_49_to_50(
        const std::filesystem::path& source,
        const std::filesystem::path& output,
        const std::filesystem::path& report,
        bool migrate_sheet_profiles=false) {
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal())
        throw std::runtime_error(
            "Format migration output must be separate from its source");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error(
        "Cannot read native Part for format migration");
    // Sheet Profile changed its authored width contract in format 50. Factory
    // assets currently contain no Sheet Profile, so a version-only transport
    // migration is exact for them. The separate explicit user-document route
    // below preserves the old physical interval: Forward [0,W], Reverse
    // [-W,0], and Symmetric [-W/2,W/2]. Generic repository migration keeps
    // rejecting such documents rather than silently choosing that conversion.
    const bool has_sheet_profile=
        original.find("\"type\":\"sheet_profile\"")!=std::string::npos||
        original.find("\"type\": \"sheet_profile\"")!=std::string::npos;
    if(has_sheet_profile&&!migrate_sheet_profiles)
        throw std::runtime_error(
            "Native Part contains Sheet Profile and requires an explicit authored migration");
    auto migrated=original;
    nlohmann::json profile_evidence=nlohmann::json::array();
    if(migrate_sheet_profiles&&has_sheet_profile) {
        std::size_t cursor{};
        while(cursor<migrated.size()) {
            const auto line_end=migrated.find('\n',cursor);
            const auto next=line_end==std::string::npos?
                migrated.size():line_end+1;
            auto content_end=line_end==std::string::npos?
                migrated.size():line_end;
            if(content_end>cursor&&migrated[content_end-1]=='\r')
                --content_end;
            const auto marker=migrated.find("\"type\":\"sheet_profile\"",cursor);
            const auto spaced_marker=migrated.find(
                "\"type\": \"sheet_profile\"",cursor);
            const auto first_marker=std::min(marker,spaced_marker);
            if(first_marker<content_end) {
                const auto equals=migrated.find('=',cursor);
                if(equals==std::string::npos||equals>=content_end)
                    throw std::runtime_error(
                        "Sheet Profile migration found an invalid native field");
                auto packet=nlohmann::json::parse(migrated.substr(
                    equals+1,content_end-equals-1));
                if(packet.value("type",std::string{})!="sheet_profile"||
                        !packet.contains("sheet_profile"))
                    throw std::runtime_error(
                        "Sheet Profile migration found an unexpected packet");
                auto& profile=packet.at("sheet_profile");
                if(profile.contains("width")||
                        !profile.contains("initial_width")||
                        !profile.contains("width_direction"))
                    throw std::runtime_error(
                        "Sheet Profile migration found an unexpected width definition");
                const double old_width=profile.at("initial_width").get<double>();
                const auto old_direction=
                    profile.at("width_direction").get<std::string>();
                if(!std::isfinite(old_width)||old_width<.001||
                        old_width>1000000||
                        (old_direction!="forward"&&old_direction!="reverse"&&
                         old_direction!="symmetric"))
                    throw std::runtime_error(
                        "Sheet Profile migration found invalid legacy width values");
                const bool symmetric=old_direction=="symmetric";
                const double side_length=symmetric?old_width/2:old_width;
                if(side_length<.001)
                    throw std::runtime_error(
                        "Symmetric Sheet Profile is too narrow for format 50");
                const auto side=[&](std::string_view operation) {
                    return nlohmann::json{{"operation",operation},
                        {"length",side_length},
                        {"extrusion_extent","length"},
                        {"angle_degrees",90.0},
                        {"rotation_extent","angle"},
                        {"draft_angle_degrees",0.0},
                        {"targets",nlohmann::json::array()}};
                };
                nlohmann::json width={{"automatic_name",""},
                    {"type","modeling"},
                    {"sketch_id",profile.at("sketch_id")},
                    {"axis_segment_id",""},
                    {"profile_source","internal"},
                    {"profile_plane_offset",0.0},
                    {"result_type","solid"},
                    {"thin_thickness",1.0},
                    {"thin_mode","one_side"},
                    {"symmetric",symmetric},
                    {"origin_centerline",false},
                    {"centroid_centerline",false},
                    {"individual_centroid_centerlines",false},
                    {"show_point",false},
                    {"show_text",false},
                    {"sides",nlohmann::json::array(
                        {side("extrusion"),side("none")})}};
                if(old_direction=="reverse")width["reversed_sides"]=true;
                profile["width"]=std::move(width);
                profile.erase("initial_width");
                profile.erase("width_direction");
                profile_evidence.push_back({
                    {"container_id",packet.value("id",std::string{})},
                    {"old_direction",old_direction},
                    {"old_total_width",old_width},
                    {"new_side_length",side_length},
                    {"preserved_interval",old_direction=="forward"
                        ?nlohmann::json::array({0.0,old_width})
                        :old_direction=="reverse"
                            ?nlohmann::json::array({-old_width,0.0})
                            :nlohmann::json::array(
                                {-old_width/2,old_width/2})}});
                const auto replacement=packet.dump();
                migrated.replace(equals+1,content_end-equals-1,replacement);
                const auto length_delta=static_cast<std::ptrdiff_t>(
                    replacement.size())-static_cast<std::ptrdiff_t>(
                        content_end-equals-1);
                cursor=static_cast<std::size_t>(
                    static_cast<std::ptrdiff_t>(next)+length_delta);
                continue;
            }
            cursor=next;
        }
        if(profile_evidence.empty())
            throw std::runtime_error(
                "Sheet Profile migration did not find its authored packet");
    }
    nlohmann::json derived_copy_evidence=nlohmann::json::array();
    std::size_t derived_copy_entity_mirrors{};
    if(migrate_sheet_profiles) {
        std::size_t cursor{};
        while(cursor<migrated.size()) {
            const auto line_end=migrated.find('\n',cursor);
            const auto next=line_end==std::string::npos?
                migrated.size():line_end+1;
            auto content_end=line_end==std::string::npos?
                migrated.size():line_end;
            if(content_end>cursor&&migrated[content_end-1]=='\r')
                --content_end;
            const auto marker=migrated.find("\"source_id\":",cursor);
            if(marker<content_end) {
                const auto equals=migrated.find('=',cursor);
                if(equals==std::string::npos||equals>=content_end)
                    throw std::runtime_error(
                        "Derived-copy migration found an invalid native field");
                auto packet=nlohmann::json::parse(migrated.substr(
                    equals+1,content_end-equals-1));
                nlohmann::json* definition{};
                const bool authored_history=
                    packet.value("type",std::string{})=="derived_copy"&&
                    packet.contains("derived_copy");
                if(authored_history)definition=&packet.at("derived_copy");
                else if(packet.is_object()&&packet.contains("source_id")&&
                        packet.contains("reference")&&
                        packet.contains("subtract_source"))
                    definition=&packet;
                if(!definition||!definition->contains("source_id")||
                        definition->contains("source_ids"))
                    throw std::runtime_error(
                        "Derived-copy migration found an unexpected definition");
                const auto source_id=
                    definition->at("source_id").get<std::string>();
                if(source_id.empty())throw std::runtime_error(
                    "Derived-copy migration found an empty source");
                (*definition)["source_ids"]=
                    nlohmann::json::array({source_id});
                definition->erase("source_id");
                if(authored_history)
                    derived_copy_evidence.push_back({
                        {"container_id",packet.value("id",std::string{})},
                        {"source_ids",nlohmann::json::array({source_id})}});
                else ++derived_copy_entity_mirrors;
                const auto replacement=packet.dump();
                migrated.replace(equals+1,content_end-equals-1,replacement);
                const auto length_delta=static_cast<std::ptrdiff_t>(
                    replacement.size())-static_cast<std::ptrdiff_t>(
                        content_end-equals-1);
                cursor=static_cast<std::size_t>(
                    static_cast<std::ptrdiff_t>(next)+length_delta);
                continue;
            }
            cursor=next;
        }
    }
    constexpr std::string_view old_version="format_version=49";
    std::size_t version_count{};
    for(std::size_t position=migrated.find(old_version);
            position!=std::string::npos;
            position=migrated.find(old_version,position+1)) {
        const bool line_start=position==0||migrated[position-1]=='\n';
        const auto after=position+old_version.size();
        const bool line_end=after==migrated.size()||
            migrated[after]=='\n'||migrated[after]=='\r';
        if(line_start&&line_end)++version_count;
    }
    if(version_count!=1)throw std::runtime_error(
        "Expected exactly one native Part format 49 declaration");
    const auto version=migrated.find(old_version);
    migrated.replace(version,old_version.size(),"format_version=50");
    // The internal authored packet version changed from 73 to 74. Its exact
    // definition fingerprint therefore changes even when this particular asset
    // has no Sheet Profile. Drop the optional derived cache and require the
    // current implementation to calculate, save and reopen factory assets.
    bool cache_removed{};
    const auto cache=migrated.find("[CachedBodies]");
    if(cache!=std::string::npos&&(cache==0||migrated[cache-1]=='\n')) {
        const auto next_section=migrated.find("\n[",cache+1);
        if(next_section==std::string::npos)
            throw std::runtime_error("Native Part cache section is invalid");
        migrated.erase(cache,next_section+1-cache);
        cache_removed=true;
    }
    std::filesystem::create_directories(output.parent_path());
    std::ofstream native(output,std::ios::binary);
    native.write(migrated.data(),static_cast<std::streamsize>(migrated.size()));
    native.close();
    if(!native)throw std::runtime_error("Cannot write migrated native Part");
    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"migration","part-format-49-to-50"},
        {"format_upgraded",true},
        {"stale_derived_cache_removed",cache_removed},
        {"authored_definition_changed",!profile_evidence.empty()||
            !derived_copy_evidence.empty()},
        {"sheet_profile_present",has_sheet_profile},
        {"sheet_profiles_migrated",std::move(profile_evidence)},
        {"derived_copies_migrated",std::move(derived_copy_evidence)},
        {"derived_copy_entity_mirrors_updated",
            derived_copy_entity_mirrors}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error("Cannot write migration evidence");
}

void upgrade_native_part_format_50_to_51(
        const std::filesystem::path& source,
        const std::filesystem::path& output,
        const std::filesystem::path& report) {
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal())
        throw std::runtime_error(
            "Format migration output must be separate from its source");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error(
        "Cannot read native Part for format migration");
    auto migrated=original;
    std::size_t converted_sheet_boundaries{};
    std::size_t cursor{};
    while(cursor<migrated.size()) {
        const auto line_end=migrated.find('\n',cursor);
        const auto next=line_end==std::string::npos?
            migrated.size():line_end+1;
        auto content_end=line_end==std::string::npos?
            migrated.size():line_end;
        if(content_end>cursor&&migrated[content_end-1]=='\r')--content_end;
        const auto marker=migrated.find("\"type\":\"sheet_from_body\"",
            cursor);
        const auto spaced_marker=migrated.find(
            "\"type\": \"sheet_from_body\"",cursor);
        if(std::min(marker,spaced_marker)<content_end) {
            const auto equals=migrated.find('=',cursor);
            if(equals==std::string::npos||equals>=content_end)
                throw std::runtime_error(
                    "Sheet from Body migration found an invalid native field");
            auto packet=nlohmann::json::parse(migrated.substr(
                equals+1,content_end-equals-1));
            if(packet.value("type",std::string{})!="sheet_from_body"||
                    !packet.contains("sheet_from_body"))
                throw std::runtime_error(
                    "Sheet from Body migration found an unexpected packet");
            auto& definition=packet.at("sheet_from_body");
            if(definition.contains("child_bindings"))
                throw std::runtime_error(
                    "Format 50 Sheet from Body already contains format 51 bindings");
            // Format-50 conversions were independent authored Flat/Bend
            // sequences. Preserve that contract explicitly; only newly
            // authored native-solid conversions may populate associations.
            definition["child_bindings"]=nlohmann::json::array();
            const auto replacement=packet.dump();
            migrated.replace(equals+1,content_end-equals-1,replacement);
            const auto length_delta=static_cast<std::ptrdiff_t>(
                replacement.size())-static_cast<std::ptrdiff_t>(
                    content_end-equals-1);
            cursor=static_cast<std::size_t>(
                static_cast<std::ptrdiff_t>(next)+length_delta);
            ++converted_sheet_boundaries;
            continue;
        }
        cursor=next;
    }
    constexpr std::string_view old_version="format_version=50";
    std::size_t version_count{};
    for(std::size_t position=migrated.find(old_version);
            position!=std::string::npos;
            position=migrated.find(old_version,position+1)) {
        const bool line_start=position==0||migrated[position-1]=='\n';
        const auto after=position+old_version.size();
        const bool line_end=after==migrated.size()||
            migrated[after]=='\n'||migrated[after]=='\r';
        if(line_start&&line_end)++version_count;
    }
    if(version_count!=1)throw std::runtime_error(
        "Expected exactly one native Part format 50 declaration");
    const auto version=migrated.find(old_version);
    migrated.replace(version,old_version.size(),"format_version=51");
    // Associations change the authored definition fingerprint. Never carry a
    // format-50 derived packet across the strict format boundary.
    bool cache_removed{};
    const auto cache=migrated.find("[CachedBodies]");
    if(cache!=std::string::npos&&(cache==0||migrated[cache-1]=='\n')) {
        const auto next_section=migrated.find("\n[",cache+1);
        if(next_section==std::string::npos)
            throw std::runtime_error("Native Part cache section is invalid");
        migrated.erase(cache,next_section+1-cache);
        cache_removed=true;
    }
    std::filesystem::create_directories(output.parent_path());
    std::ofstream native(output,std::ios::binary);
    native.write(migrated.data(),static_cast<std::streamsize>(migrated.size()));
    native.close();
    if(!native)throw std::runtime_error("Cannot write migrated native Part");
    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"migration","part-format-50-to-51"},
        {"format_upgraded",true},
        {"stale_derived_cache_removed",cache_removed},
        {"authored_definition_changed",converted_sheet_boundaries!=0},
        {"independent_sheet_from_body_boundaries",
            converted_sheet_boundaries}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error("Cannot write migration evidence");
}

void upgrade_native_part_format_51_to_52(
        const std::filesystem::path& source,
        const std::filesystem::path& output,
        const std::filesystem::path& report) {
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal())
        throw std::runtime_error(
            "Format migration output must be separate from its source");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error(
        "Cannot read native Part for format migration");
    auto migrated=original;
    constexpr std::string_view old_version="format_version=51";
    std::size_t version_count{};
    for(std::size_t position=migrated.find(old_version);
            position!=std::string::npos;
            position=migrated.find(old_version,position+1)) {
        const bool line_start=position==0||migrated[position-1]=='\n';
        const auto after=position+old_version.size();
        const bool line_end=after==migrated.size()||
            migrated[after]=='\n'||migrated[after]=='\r';
        if(line_start&&line_end)++version_count;
    }
    if(version_count!=1)throw std::runtime_error(
        "Expected exactly one native Part format 51 declaration");
    const auto version=migrated.find(old_version);
    migrated.replace(version,old_version.size(),"format_version=52");
    // Line Bend and Sheet-from-Body RIP data extend the authored definition.
    // Never carry a format-51 derived packet across the strict boundary.
    bool cache_removed{};
    const auto cache=migrated.find("[CachedBodies]");
    if(cache!=std::string::npos&&(cache==0||migrated[cache-1]=='\n')) {
        const auto next_section=migrated.find("\n[",cache+1);
        if(next_section==std::string::npos)
            throw std::runtime_error("Native Part cache section is invalid");
        migrated.erase(cache,next_section+1-cache);
        cache_removed=true;
    }
    std::filesystem::create_directories(output.parent_path());
    std::ofstream native(output,std::ios::binary);
    native.write(migrated.data(),static_cast<std::streamsize>(migrated.size()));
    native.close();
    if(!native)throw std::runtime_error("Cannot write migrated native Part");
    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"migration","part-format-51-to-52"},
        {"format_upgraded",true},
        {"stale_derived_cache_removed",cache_removed},
        {"authored_definition_changed",false}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error("Cannot write migration evidence");
}

std::size_t add_edge_treatment_route_end_modes(nlohmann::json& value) {
    std::size_t changed{};
    if(value.is_array()) {
        for(auto& child:value)changed+=add_edge_treatment_route_end_modes(child);
        return changed;
    }
    if(!value.is_object())return 0;
    const auto type=value.value("type",std::string{});
    if((type=="fillet"||type=="chamfer")&&
            value.contains("route_end_faces")) {
        auto& routes=value.at("route_end_faces");
        if(!routes.is_array())throw std::runtime_error(
            "Format 52 edge-treatment route ends are invalid");
        for(auto& ends:routes) {
            if(!ends.is_object()||!ends.contains("first")||
                    !ends.contains("last")||
                    ends.contains("first_vertex")||
                    ends.contains("last_vertex")||
                    ends.contains("first_mode")||
                    ends.contains("last_mode"))
                throw std::runtime_error(
                    "Format 52 edge-treatment route end has unexpected fields");
            ends["first_vertex"]=nullptr;
            ends["last_vertex"]=nullptr;
            ends["first_mode"]="no_cut";
            ends["last_mode"]="no_cut";
            ++changed;
        }
    }
    for(auto& [key,child]:value.items()) {
        static_cast<void>(key);
        changed+=add_edge_treatment_route_end_modes(child);
    }
    return changed;
}

void upgrade_native_part_format_52_to_53(
        const std::filesystem::path& source,
        const std::filesystem::path& output,
        const std::filesystem::path& report) {
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal())
        throw std::runtime_error(
            "Format migration output must be separate from its source");
    std::ifstream input(source,std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error(
        "Cannot read native Part for format migration");
    auto migrated=original;
    std::size_t route_ends_changed{};
    std::size_t cursor{};
    while(cursor<migrated.size()) {
        const auto line_end=migrated.find('\n',cursor);
        const auto next=line_end==std::string::npos?
            migrated.size():line_end+1;
        auto content_end=line_end==std::string::npos?
            migrated.size():line_end;
        if(content_end>cursor&&migrated[content_end-1]=='\r')--content_end;
        const auto marker=migrated.find("param.cpp_history=",cursor);
        if(marker<content_end) {
            const auto equals=migrated.find('=',marker);
            if(equals==std::string::npos||equals>=content_end)
                throw std::runtime_error(
                    "Format 52 history packet is invalid");
            auto packet=nlohmann::json::parse(migrated.substr(
                equals+1,content_end-equals-1));
            const auto packet_changes=
                add_edge_treatment_route_end_modes(packet);
            if(packet_changes) {
                const auto replacement=packet.dump();
                migrated.replace(equals+1,content_end-equals-1,replacement);
                const auto length_delta=static_cast<std::ptrdiff_t>(
                    replacement.size())-static_cast<std::ptrdiff_t>(
                        content_end-equals-1);
                cursor=static_cast<std::size_t>(
                    static_cast<std::ptrdiff_t>(next)+length_delta);
                route_ends_changed+=packet_changes;
                continue;
            }
        }
        cursor=next;
    }
    constexpr std::string_view old_version="format_version=52";
    std::size_t version_count{};
    for(std::size_t position=migrated.find(old_version);
            position!=std::string::npos;
            position=migrated.find(old_version,position+1)) {
        const bool line_start=position==0||migrated[position-1]=='\n';
        const auto after=position+old_version.size();
        const bool line_end=after==migrated.size()||
            migrated[after]=='\n'||migrated[after]=='\r';
        if(line_start&&line_end)++version_count;
    }
    if(version_count!=1)throw std::runtime_error(
        "Expected exactly one native Part format 52 declaration");
    const auto version=migrated.find(old_version);
    migrated.replace(version,old_version.size(),"format_version=53");
    // Route-end modes extend the authored definition and therefore invalidate
    // every format-52 definition fingerprint, even in a document without an
    // edge treatment. Recalculation below recreates the cache from authored
    // history with the current implementation.
    bool cache_removed{};
    const auto cache=migrated.find("[CachedBodies]");
    if(cache!=std::string::npos&&(cache==0||migrated[cache-1]=='\n')) {
        const auto next_section=migrated.find("\n[",cache+1);
        if(next_section==std::string::npos)
            throw std::runtime_error("Native Part cache section is invalid");
        migrated.erase(cache,next_section+1-cache);
        cache_removed=true;
    }
    std::filesystem::create_directories(output.parent_path());
    std::ofstream native(output,std::ios::binary);
    native.write(migrated.data(),static_cast<std::streamsize>(migrated.size()));
    native.close();
    if(!native)throw std::runtime_error("Cannot write migrated native Part");

    const auto authored=zima::document::PartDocument::load(output);
    const auto definition=authored.serialized();
    zima::kernel::OcctKernel engine;
    auto calculated=engine.evaluate_history(authored.kernel_operations());
    for(const auto& boundary:calculated)
        if(!boundary.calculation_errors.empty())
            throw std::runtime_error(
                "Migrated factory Part calculation contains an error");
    authored.save(output,calculated);
    std::vector<zima::kernel::BodyResult> restored;
    zima::document::NativeCalculatedCachePtr native_cache;
    const auto reopened=zima::document::PartDocument::load(
        output,&restored,&native_cache);
    if(reopened.serialized()!=definition||
            restored.size()!=calculated.size()||
            (!calculated.empty()&&!native_cache))
        throw std::runtime_error(
            "Migrated factory Part readback changed its definition, boundaries or cache");
    for(std::size_t index=0;index<calculated.size();++index)
        if(zima::document::serialize_body_result(restored[index])!=
                zima::document::serialize_body_result(calculated[index]))
            throw std::runtime_error(
                "Migrated factory Part readback lost geometry or references");

    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"migration","part-format-52-to-53"},
        {"format_upgraded",true},
        {"stale_derived_cache_removed",cache_removed},
        {"route_ends_initialized",route_ends_changed},
        {"default_route_end_mode","no_cut"},
        {"calculated_boundaries",calculated.size()},
        {"calculation_errors",0},
        {"native_readback_exact",true}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error("Cannot write migration evidence");
}

std::size_t make_shared_fillet_nodes_explicit(nlohmann::json& value) {
    std::size_t changed{};
    if(value.is_array()) {
        for(auto& child:value)
            changed+=make_shared_fillet_nodes_explicit(child);
        return changed;
    }
    if(!value.is_object())return 0;
    if(value.value("type",std::string{})=="fillet"&&
            value.contains("route_end_faces")) {
        auto& routes=value.at("route_end_faces");
        if(!routes.is_array())throw std::runtime_error(
            "Format 53 Fillet route ends are invalid");
        struct End {nlohmann::json* mode{};std::string vertex;};
        std::vector<End> ends;
        for(auto& route:routes) {
            if(!route.is_object())throw std::runtime_error(
                "Format 53 Fillet route end is invalid");
            for(const auto prefix:{std::string("first"),
                    std::string("last")}) {
                const auto vertex=prefix+"_vertex";
                const auto mode=prefix+"_mode";
                if(!route.contains(vertex)||!route.contains(mode)||
                   route.at(vertex).is_null())continue;
                ends.push_back({&route.at(mode),route.at(vertex).dump()});
            }
        }
        for(std::size_t first=0;first<ends.size();++first) {
            if(*ends[first].mode!="cut")continue;
            std::vector<std::size_t> node;
            for(std::size_t candidate=0;candidate<ends.size();++candidate)
                if(ends[candidate].vertex==ends[first].vertex)
                    node.push_back(candidate);
            if(node.size()<2||node.size()>3||
               std::ranges::any_of(node,[&](const auto index) {
                   return *ends[index].mode!="cut";
               }))continue;
            for(const auto index:node) {
                *ends[index].mode="rounded_join";
                ++changed;
            }
        }
    }
    for(auto& [key,child]:value.items()) {
        static_cast<void>(key);
        changed+=make_shared_fillet_nodes_explicit(child);
    }
    return changed;
}

void upgrade_native_part_format_53_to_54(
        const std::filesystem::path& source,
        const std::filesystem::path& output,
        const std::filesystem::path& report) {
    if(std::filesystem::absolute(source).lexically_normal()==
            std::filesystem::absolute(output).lexically_normal())
        throw std::runtime_error(
            "Format migration output must be separate from its source");
    std::ifstream input(source,std::ios::binary);
    std::string migrated((std::istreambuf_iterator<char>(input)),{});
    if(!input&&!input.eof())throw std::runtime_error(
        "Cannot read native Part for format migration");
    std::size_t rounded_join_ends{};
    std::size_t cursor{};
    while(cursor<migrated.size()) {
        const auto line_end=migrated.find('\n',cursor);
        const auto next=line_end==std::string::npos?
            migrated.size():line_end+1;
        auto content_end=line_end==std::string::npos?
            migrated.size():line_end;
        if(content_end>cursor&&migrated[content_end-1]=='\r')--content_end;
        const auto marker=migrated.find("param.cpp_history=",cursor);
        if(marker<content_end) {
            const auto equals=migrated.find('=',marker);
            if(equals==std::string::npos||equals>=content_end)
                throw std::runtime_error(
                    "Format 53 history packet is invalid");
            auto packet=nlohmann::json::parse(migrated.substr(
                equals+1,content_end-equals-1));
            const auto packet_changes=
                make_shared_fillet_nodes_explicit(packet);
            if(packet_changes) {
                const auto replacement=packet.dump();
                migrated.replace(equals+1,content_end-equals-1,replacement);
                const auto length_delta=static_cast<std::ptrdiff_t>(
                    replacement.size())-static_cast<std::ptrdiff_t>(
                        content_end-equals-1);
                cursor=static_cast<std::size_t>(
                    static_cast<std::ptrdiff_t>(next)+length_delta);
                rounded_join_ends+=packet_changes;
                continue;
            }
        }
        cursor=next;
    }
    constexpr std::string_view old_version="format_version=53";
    std::size_t version_count{};
    for(std::size_t position=migrated.find(old_version);
            position!=std::string::npos;
            position=migrated.find(old_version,position+1)) {
        const bool line_start=position==0||migrated[position-1]=='\n';
        const auto after=position+old_version.size();
        const bool line_end=after==migrated.size()||
            migrated[after]=='\n'||migrated[after]=='\r';
        if(line_start&&line_end)++version_count;
    }
    if(version_count!=1)throw std::runtime_error(
        "Expected exactly one native Part format 53 declaration");
    migrated.replace(migrated.find(old_version),old_version.size(),
        "format_version=54");
    // RoundedJoin changes the calculated meaning of authored route-end modes.
    // Discard all derived format-53 geometry and prove a fresh current-format
    // calculation before replacing a repository-owned asset.
    bool cache_removed{};
    const auto cache=migrated.find("[CachedBodies]");
    if(cache!=std::string::npos&&(cache==0||migrated[cache-1]=='\n')) {
        const auto next_section=migrated.find("\n[",cache+1);
        if(next_section==std::string::npos)
            throw std::runtime_error("Native Part cache section is invalid");
        migrated.erase(cache,next_section+1-cache);
        cache_removed=true;
    }
    std::filesystem::create_directories(output.parent_path());
    std::ofstream native(output,std::ios::binary);
    native.write(migrated.data(),static_cast<std::streamsize>(migrated.size()));
    native.close();
    if(!native)throw std::runtime_error("Cannot write migrated native Part");

    const auto authored=zima::document::PartDocument::load(output);
    const auto definition=authored.serialized();
    zima::kernel::OcctKernel engine;
    auto calculated=engine.evaluate_history(authored.kernel_operations());
    for(const auto& boundary:calculated)
        if(!boundary.calculation_errors.empty())
            throw std::runtime_error(
                "Migrated factory Part calculation contains an error");
    authored.save(output,calculated);
    std::vector<zima::kernel::BodyResult> restored;
    zima::document::NativeCalculatedCachePtr native_cache;
    const auto reopened=zima::document::PartDocument::load(
        output,&restored,&native_cache);
    if(reopened.serialized()!=definition||
            restored.size()!=calculated.size()||
            (!calculated.empty()&&!native_cache))
        throw std::runtime_error(
            "Migrated factory Part readback changed its definition, boundaries or cache");
    for(std::size_t index=0;index<calculated.size();++index)
        if(zima::document::serialize_body_result(restored[index])!=
                zima::document::serialize_body_result(calculated[index]))
            throw std::runtime_error(
                "Migrated factory Part readback lost geometry or references");

    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"migration","part-format-53-to-54"},
        {"format_upgraded",true},
        {"stale_derived_cache_removed",cache_removed},
        {"explicit_rounded_join_ends",rounded_join_ends},
        {"calculated_boundaries",calculated.size()},
        {"calculation_errors",0},
        {"native_readback_exact",true}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error("Cannot write migration evidence");
}

void attach_verified_legacy_part_cache(
        const std::filesystem::path& current_authored,
        const std::filesystem::path& legacy_source,
        const std::filesystem::path& output,
        const std::filesystem::path& report) {
    const auto normalized_output=
        std::filesystem::absolute(output).lexically_normal();
    if(normalized_output==
            std::filesystem::absolute(current_authored).lexically_normal()||
       normalized_output==
            std::filesystem::absolute(legacy_source).lexically_normal())
        throw std::runtime_error(
            "Verified cache output must be separate from both sources");
    std::ifstream authored_input(current_authored,std::ios::binary);
    std::string authored((std::istreambuf_iterator<char>(authored_input)),{});
    if(!authored_input&&!authored_input.eof())throw std::runtime_error(
        "Cannot read current authored Part");
    if(authored.find("format_version=50")==std::string::npos||
            authored.find("[CachedBodies]")!=std::string::npos)
        throw std::runtime_error(
            "Expected a cacheless current-format authored Part");
    const auto current=zima::document::PartDocument::load(current_authored);
    const auto definition=current.serialized();
    const auto fingerprint=definition.at(
        "calculation_definition_fingerprint").get<std::string>();

    std::ifstream legacy_input(legacy_source,std::ios::binary);
    const std::string legacy((std::istreambuf_iterator<char>(legacy_input)),{});
    if(!legacy_input&&!legacy_input.eof())throw std::runtime_error(
        "Cannot read legacy cached Part");
    const auto cache_start=legacy.find("[CachedBodies]");
    if(cache_start==std::string::npos||
            (cache_start!=0&&legacy[cache_start-1]!='\n'))
        throw std::runtime_error("Legacy Part has no native calculated cache");
    const auto next_section=legacy.find("\n[",cache_start+1);
    const auto cache_end=next_section==std::string::npos?
        legacy.size():next_section;
    auto cache=legacy.substr(cache_start,cache_end-cache_start);
    constexpr std::string_view key="definition_fingerprint=";
    const auto fingerprint_start=cache.find(key);
    if(fingerprint_start==std::string::npos||
            cache.find(key,fingerprint_start+key.size())!=std::string::npos)
        throw std::runtime_error(
            "Legacy Part cache fingerprint declaration is invalid");
    const auto value_start=fingerprint_start+key.size();
    auto value_end=cache.find_first_of("\r\n",value_start);
    if(value_end==std::string::npos)value_end=cache.size();
    cache.replace(value_start,value_end-value_start,fingerprint);
    if(!authored.empty()&&authored.back()!='\n')authored.push_back('\n');
    authored.append(cache);
    authored.push_back('\n');

    std::filesystem::create_directories(output.parent_path());
    std::ofstream candidate(output,std::ios::binary);
    candidate.write(authored.data(),static_cast<std::streamsize>(authored.size()));
    candidate.close();
    if(!candidate)throw std::runtime_error(
        "Cannot write current Part with verified legacy cache");
    std::vector<zima::kernel::BodyResult> restored;
    const auto reopened=zima::document::PartDocument::load(output,&restored);
    if(reopened.serialized()!=definition||restored.empty())
        throw std::runtime_error(
            "Legacy calculated cache does not match the current authored Part");
    std::filesystem::create_directories(report.parent_path());
    std::ofstream evidence(report);
    evidence<<nlohmann::json{{"native_readback_exact",true},
        {"authored_definition_unchanged",true},
        {"legacy_calculated_cache_verified",true},
        {"definition_fingerprint",fingerprint},
        {"calculated_boundaries",restored.size()},
        {"calculation_errors",std::ranges::count_if(restored,
            [](const auto& boundary) {
                return !boundary.calculation_errors.empty();
            })}}.dump(2)<<'\n';
    if(!evidence)throw std::runtime_error(
        "Cannot write verified legacy cache evidence");
}
}

#include "angular_format_upgrade.inc"
#include "exact_surface_verification_upgrade.inc"
#include "native_geometry_comparison.inc"
#include "pattern_asset_conversion.inc"
#include "surface_selection_asset_conversion.inc"

int main(int argc,char** argv){try{
    if(argc==2&&std::string_view(argv[1])=="--verify-equivalent-plane-target-refresh") {
        verify_equivalent_plane_target_refresh();return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--verify-section-label-comparison") {
        verify_section_label_comparison();
        std::cout<<"Section label audit retains geometry, sides and reference identities\n";
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])=="--prepare-surface-selection-oracle") {
        prepare_surface_selection_oracle(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--verify-pattern-prefix-comparison") {
        verify_pattern_prefix_comparison();
        std::cout<<"Pattern prefix audit preserves saved curves, points, identities, final geometry and mass\n";
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])=="--prepare-pattern-asset-oracle") {
        prepare_pattern_asset_oracle(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));
        return 0;
    }
    if((argc==2||argc==3)&&(std::string_view(argv[1])=="--create-start-drawings"||
                            std::string_view(argv[1])=="--create-inch-drawings")) {
        using namespace zima;
        const bool inches=std::string_view(argv[1])=="--create-inch-drawings";
        const auto config=std::filesystem::current_path()/"config";
        const auto title=config/(inches?"formats/ZE-TITLE-BLOCK-IN.tblz":"formats/ZE-TITLE-BLOCK.tblz");
        const auto family=document::parse_family_table(document::PartDocument::load(title).family_table);
        for(const auto& [language,label]:std::map<std::string,std::string>{{"cs","List 1"},{"en","Sheet 1"},{"de","Blatt 1"},{"fr","Feuille 1"},{"ru","Лист 1"},{"pl","Arkusz 1"},{"it","Foglio 1"}}) {
            if(argc==3&&language!=argv[2])continue;
            if(inches&&argc==2&&language!="en")continue;
            const auto suffix=inches?(argc==2?std::string("in"):"in_"+language):language;
            const auto target=config/"templates"/("START_DRAWING_"+suffix+".drwz");
            if(std::filesystem::exists(target))throw std::runtime_error("Start Drawing already exists: "+target.string());
            auto document=drawing::DrawingDocument::create_default();
            document.document_id="start-drawing-"+suffix;document.name="START_DRAWING_"+suffix;
            auto& sheet=document.sheets.front();sheet.id=document.document_id+"-sheet-1";sheet.name=label;
            if(inches)sheet.projection_method=drawing::ProjectionMethod::ThirdAngle;
            workspace::load_drawing_template(document,sheet.id,config/"formats/ZE-DRAWING-FRAME.frmz",false,nullptr,{},
                inches?"ze-frame-variant-ANSI_A":"ze-frame-variant-A4");
            auto upper=language;std::ranges::transform(upper,upper.begin(),[](unsigned char c){return std::toupper(c);});
            const auto row=std::ranges::find(family.instances,upper,&document::FamilyInstance::name);
            if(row==family.instances.end())throw std::runtime_error("Missing factory title-block language");
            workspace::load_drawing_template(document,sheet.id,title,true,nullptr,{},row->id);
            document.save(target);
            const auto restored=drawing::DrawingDocument::load(target);
            if(restored.sheets.front().title_block_images.empty()||restored.sheets.front().frame_lines.empty()||restored.sheets.front().title_block_locale!=language)
                throw std::runtime_error("Factory Start Drawing readback failed");
            std::cout<<target.filename().string()<<": saved and reopened\n";
        }
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--verify-semantic-reference-comparison") {
        verify_semantic_reference_comparison();
        std::cout<<"Semantic reference audit accepts added trims and rejects changed identities, sides, axes and existing trims\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--audit-calculated-physical-inputs") {
        audit_native_physical_inputs(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),true);return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--audit-native-physical-inputs") {
        audit_native_physical_inputs(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]));return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--audit-native-body-faces") {
        audit_native_body_faces(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]));return 0;
    }
    if(argc==5&&std::string_view(argv[1])=="--compare-native-contracts") {
        compare_native_contracts(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));return 0;
    }
    if((argc==5||argc==6)&&std::string_view(argv[1])=="--audit-native-prefix") {
        audit_native_prefix(std::filesystem::u8path(argv[2]),std::stoull(argv[3]),std::filesystem::u8path(argv[4]),
            argc==6?std::filesystem::u8path(argv[5]):std::filesystem::path{});return 0;
    }
    if(argc==5&&std::string_view(argv[1])=="--prepare-exact-surface-verification-document") {
        prepare_exact_surface_verification_document(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--audit-exact-surface-capture") {
        audit_exact_surface_capture(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]));return 0;
    }
    if(argc==5&&std::string_view(argv[1])=="--compare-retained-native-geometry") {
        compare_retained_native_geometry(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));return 0;
    }
    if(argc==5&&std::string_view(argv[1])=="--compare-native-surface-samples") {
        compare_native_surface_samples(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));return 0;
    }
    using namespace zima;
    if((argc==5||argc==6)&&std::string_view(argv[1])=="--prepare-exact-surface-verification-part") {
        prepare_exact_surface_verification_part(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]),
            argc==6?std::filesystem::u8path(argv[5]):std::filesystem::path{});
        return 0;
    }
    if(argc==5 && (std::string_view(argv[1])=="--upgrade-angular-native-asset"||
            std::string_view(argv[1])=="--upgrade-angular-sheet-attachment-fixture")) {
        upgrade_angular_native_asset(std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]),
            std::string_view(argv[1])=="--upgrade-angular-sheet-attachment-fixture");
        std::cout<<"Angular native asset calculated, compared, saved and reopened\n";return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--upgrade-part-format53-to54") {
        upgrade_native_part_format_53_to_54(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]));
        std::cout<<"Calculated, saved and reopened one native Part in format 54\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])==
            "--upgrade-repository-part-format53-to54") {
        const auto output_root=std::filesystem::u8path(argv[2]);
        const auto report_root=std::filesystem::u8path(argv[3]);
        std::vector<std::filesystem::path> sources;
        for(const auto& relative_root:{std::filesystem::path("config"),
                std::filesystem::path("cpp/tests/fixtures")}) {
            for(const auto& entry:
                    std::filesystem::recursive_directory_iterator(
                        relative_root)) {
                if(!entry.is_regular_file())continue;
                const auto extension=entry.path().extension();
                if(extension!=".prtz"&&extension!=".frmz"&&
                        extension!=".tblz"&&extension!=".symz")continue;
                std::ifstream input(entry.path(),std::ios::binary);
                const std::string data((std::istreambuf_iterator<char>(input)),{});
                if(data.find("format_version=53")!=std::string::npos)
                    sources.push_back(entry.path());
            }
        }
        std::ranges::sort(sources);
        if(sources.empty())throw std::runtime_error(
            "No repository native Part format 53 assets were found");
        for(const auto& source:sources) {
            const auto relative=std::filesystem::relative(
                source,std::filesystem::current_path());
            auto evidence=report_root/relative;
            evidence+=".json";
            upgrade_native_part_format_53_to_54(
                source,output_root/relative,evidence);
        }
        std::filesystem::create_directories(report_root);
        std::ofstream summary(report_root/"summary.json");
        summary<<nlohmann::json{{"migration","part-format-53-to-54"},
            {"asset_count",sources.size()},
            {"all_outputs_separate_from_sources",true},
            {"all_assets_calculated_saved_and_reopened",true}}.dump(2)<<'\n';
        if(!summary)throw std::runtime_error(
            "Cannot write repository migration evidence");
        std::cout<<"Calculated, saved and reopened "<<sources.size()
            <<" repository native Part assets in format 54\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])==
            "--upgrade-repository-part-format52-to53") {
        const auto output_root=std::filesystem::u8path(argv[2]);
        const auto report_root=std::filesystem::u8path(argv[3]);
        std::vector<std::filesystem::path> sources;
        for(const auto& relative_root:{std::filesystem::path("config"),
                std::filesystem::path("cpp/tests/fixtures")}) {
            for(const auto& entry:
                    std::filesystem::recursive_directory_iterator(
                        relative_root)) {
                if(!entry.is_regular_file())continue;
                const auto extension=entry.path().extension();
                if(extension!=".prtz"&&extension!=".frmz"&&
                        extension!=".tblz"&&extension!=".symz")continue;
                std::ifstream input(entry.path(),std::ios::binary);
                const std::string data((std::istreambuf_iterator<char>(input)),{});
                if(data.find("format_version=52")!=std::string::npos)
                    sources.push_back(entry.path());
            }
        }
        std::ranges::sort(sources);
        if(sources.empty())throw std::runtime_error(
            "No repository native Part format 52 assets were found");
        for(const auto& source:sources) {
            const auto relative=std::filesystem::relative(
                source,std::filesystem::current_path());
            auto evidence=report_root/relative;
            evidence+=".json";
            upgrade_native_part_format_52_to_53(
                source,output_root/relative,evidence);
        }
        std::filesystem::create_directories(report_root);
        std::ofstream summary(report_root/"summary.json");
        summary<<nlohmann::json{{"migration","part-format-52-to-53"},
            {"asset_count",sources.size()},
            {"all_outputs_separate_from_sources",true},
            {"all_assets_calculated_saved_and_reopened",true},
            {"default_route_end_mode","no_cut"}}.dump(2)<<'\n';
        if(!summary)throw std::runtime_error(
            "Cannot write repository migration evidence");
        std::cout<<"Calculated, saved and reopened "<<sources.size()
            <<" repository native Part assets in format 53\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])==
            "--upgrade-repository-part-format51-to52") {
        const auto output_root=std::filesystem::u8path(argv[2]);
        const auto report_root=std::filesystem::u8path(argv[3]);
        std::vector<std::filesystem::path> sources;
        for(const auto& relative_root:{std::filesystem::path("config"),
                std::filesystem::path("cpp/tests/fixtures")}) {
            for(const auto& entry:
                    std::filesystem::recursive_directory_iterator(
                        relative_root)) {
                if(!entry.is_regular_file())continue;
                const auto extension=entry.path().extension();
                if(extension!=".prtz"&&extension!=".frmz"&&
                        extension!=".tblz"&&extension!=".symz")continue;
                std::ifstream input(entry.path(),std::ios::binary);
                const std::string data((std::istreambuf_iterator<char>(input)),{});
                if(data.find("format_version=51")!=std::string::npos)
                    sources.push_back(entry.path());
            }
        }
        std::ranges::sort(sources);
        if(sources.empty())throw std::runtime_error(
            "No repository native Part format 51 assets were found");
        for(const auto& source:sources) {
            const auto relative=std::filesystem::relative(
                source,std::filesystem::current_path());
            auto evidence=report_root/relative;
            evidence+=".json";
            upgrade_native_part_format_51_to_52(
                source,output_root/relative,evidence);
        }
        std::filesystem::create_directories(report_root);
        std::ofstream summary(report_root/"summary.json");
        summary<<nlohmann::json{{"migration","part-format-51-to-52"},
            {"asset_count",sources.size()},
            {"all_outputs_separate_from_sources",true},
            {"authored_definitions_unchanged",true}}.dump(2)<<'\n';
        if(!summary)throw std::runtime_error(
            "Cannot write repository migration evidence");
        std::cout<<"Staged "<<sources.size()
            <<" repository native Part assets in format 52\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])==
            "--recalculate-repository-part-assets") {
        const auto output_root=std::filesystem::u8path(argv[2]);
        const auto report_root=std::filesystem::u8path(argv[3]);
        std::vector<std::filesystem::path> sources;
        for(const auto& relative_root:{std::filesystem::path("config"),
                std::filesystem::path("cpp/tests/fixtures")})
            for(const auto& entry:
                    std::filesystem::recursive_directory_iterator(
                        relative_root)) {
                if(!entry.is_regular_file())continue;
                const auto extension=entry.path().extension();
                if(extension==".prtz"||extension==".frmz"||
                        extension==".tblz"||extension==".symz")
                    sources.push_back(entry.path());
            }
        std::ranges::sort(sources);
        kernel::OcctKernel engine;
        std::size_t boundary_count{};
        for(const auto& source:sources) {
            auto authored=document::PartDocument::load(source);
            const auto definition=authored.serialized();
            auto calculated=engine.evaluate_history(
                authored.kernel_operations());
            for(const auto& boundary:calculated)
                if(!boundary.calculation_errors.empty())
                    throw std::runtime_error(
                        "Factory native calculation contains an error: "+
                        source.string());
            const auto relative=std::filesystem::relative(
                source,std::filesystem::current_path());
            const auto output=output_root/relative;
            std::filesystem::create_directories(output.parent_path());
            authored.save(output,calculated);
            std::vector<kernel::BodyResult> restored;
            document::NativeCalculatedCachePtr native_cache;
            const auto reopened=document::PartDocument::load(
                output,&restored,&native_cache);
            if(reopened.serialized()!=definition||
                    restored.size()!=calculated.size()||
                    (!calculated.empty()&&!native_cache))
                throw std::runtime_error(
                    "Factory native readback changed definition, boundaries or reusable cache: "+
                    source.string());
            for(std::size_t index=0;index<calculated.size();++index)
                if(document::serialize_body_result(restored[index])!=
                        document::serialize_body_result(calculated[index]))
                    throw std::runtime_error(
                        "Factory native readback lost calculated geometry or references: "+
                        source.string());
            auto evidence=report_root/relative;
            evidence+=".json";
            std::filesystem::create_directories(evidence.parent_path());
            std::ofstream report(evidence);
            report<<nlohmann::json{{"native_readback_exact",true},
                {"authored_definition_unchanged",true},
                {"calculated_boundaries",calculated.size()},
                {"calculation_errors",0}}.dump(2)<<'\n';
            if(!report)throw std::runtime_error(
                "Cannot write repository recalculation evidence");
            boundary_count+=calculated.size();
        }
        std::filesystem::create_directories(report_root);
        std::ofstream summary(report_root/"summary.json");
        summary<<nlohmann::json{{"operation",
                "recalculate-repository-part-assets"},
            {"asset_count",sources.size()},
            {"calculated_boundaries",boundary_count},
            {"native_readback_exact",true},
            {"calculation_errors",0}}.dump(2)<<'\n';
        if(!summary)throw std::runtime_error(
            "Cannot write repository recalculation summary");
        std::cout<<"Recalculated and reopened "<<sources.size()
            <<" repository native Part assets\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])==
            "--upgrade-repository-part-format50-to51") {
        const auto output_root=std::filesystem::u8path(argv[2]);
        const auto report_root=std::filesystem::u8path(argv[3]);
        std::vector<std::filesystem::path> sources;
        for(const auto& relative_root:{std::filesystem::path("config"),
                std::filesystem::path("cpp/tests/fixtures")}) {
            for(const auto& entry:
                    std::filesystem::recursive_directory_iterator(
                        relative_root)) {
                if(!entry.is_regular_file())continue;
                const auto extension=entry.path().extension();
                if(extension!=".prtz"&&extension!=".frmz"&&
                        extension!=".tblz"&&extension!=".symz")continue;
                std::ifstream input(entry.path(),std::ios::binary);
                const std::string data((std::istreambuf_iterator<char>(input)),{});
                if(data.find("format_version=50")!=std::string::npos)
                    sources.push_back(entry.path());
            }
        }
        std::ranges::sort(sources);
        if(sources.empty())throw std::runtime_error(
            "No repository native Part format 50 assets were found");
        for(const auto& source:sources) {
            const auto relative=std::filesystem::relative(
                source,std::filesystem::current_path());
            auto evidence=report_root/relative;
            evidence+=".json";
            upgrade_native_part_format_50_to_51(
                source,output_root/relative,evidence);
        }
        std::filesystem::create_directories(report_root);
        std::ofstream summary(report_root/"summary.json");
        summary<<nlohmann::json{{"migration","part-format-50-to-51"},
            {"asset_count",sources.size()},
            {"all_outputs_separate_from_sources",true},
            {"legacy_sheet_conversions_remain_independent",true}}.dump(2)
            <<'\n';
        if(!summary)throw std::runtime_error(
            "Cannot write repository migration evidence");
        std::cout<<"Staged "<<sources.size()
            <<" repository native Part assets in format 51\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])==
            "--upgrade-repository-part-format49-to50") {
        const auto output_root=std::filesystem::u8path(argv[2]);
        const auto report_root=std::filesystem::u8path(argv[3]);
        std::vector<std::filesystem::path> sources;
        for(const auto& relative_root:{std::filesystem::path("config"),
                std::filesystem::path("cpp/tests/fixtures")}) {
            for(const auto& entry:
                    std::filesystem::recursive_directory_iterator(relative_root)) {
                if(!entry.is_regular_file())continue;
                const auto extension=entry.path().extension();
                if(extension!=".prtz"&&extension!=".frmz"&&
                        extension!=".tblz"&&extension!=".symz")continue;
                std::ifstream input(entry.path(),std::ios::binary);
                const std::string data((std::istreambuf_iterator<char>(input)),{});
                if(data.find("format_version=49")!=std::string::npos)
                    sources.push_back(entry.path());
            }
        }
        std::ranges::sort(sources);
        if(sources.empty())throw std::runtime_error(
            "No repository native Part format 49 assets were found");
        for(const auto& source:sources) {
            const auto relative=std::filesystem::relative(
                source,std::filesystem::current_path());
            auto evidence=report_root/relative;
            evidence+= ".json";
            upgrade_native_part_format_49_to_50(
                source,output_root/relative,evidence);
        }
        std::filesystem::create_directories(report_root);
        std::ofstream summary(report_root/"summary.json");
        summary<<nlohmann::json{{"migration","part-format-49-to-50"},
            {"asset_count",sources.size()},
            {"all_outputs_separate_from_sources",true},
            {"sheet_profile_assets_rejected",true}}.dump(2)<<'\n';
        if(!summary)throw std::runtime_error(
            "Cannot write repository migration evidence");
        std::cout<<"Staged "<<sources.size()
            <<" repository native Part assets in format 50\n";
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--upgrade-part-format49-to50") {
        upgrade_native_part_format_49_to_50(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]));
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--upgrade-part-format50-to51") {
        upgrade_native_part_format_50_to_51(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]));
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--upgrade-part-format51-to52") {
        upgrade_native_part_format_51_to_52(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]));
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--upgrade-user-part-format49-to50") {
        upgrade_native_part_format_49_to_50(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]),true);
        return 0;
    }
    if(argc==6&&std::string_view(argv[1])==
            "--attach-verified-legacy-part-cache") {
        attach_verified_legacy_part_cache(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]),
            std::filesystem::u8path(argv[5]));
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--upgrade-part-format48-to49") {
        upgrade_native_part_format_48_to_49(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]));
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--add-empty-edge-treatment-end-faces") {
        migrate_native_part_contract(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]),false);
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--upgrade-part-format47-to48") {
        migrate_native_part_contract(
            std::filesystem::u8path(argv[2]),
            std::filesystem::u8path(argv[3]),
            std::filesystem::u8path(argv[4]),true);
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--inspect-part") {
        std::vector<kernel::BodyResult> boundaries;
        const auto part=document::PartDocument::load(std::filesystem::u8path(argv[2]),&boundaries);
        auto inspection=nlohmann::json::array();
        const auto inspect=[&](auto&& self,const kernel::BodyResult& body,const std::string& path)->void {
            auto points=nlohmann::json::array(),axes=nlohmann::json::array();
            for(const auto* source:{&body.mesh.points,&body.mesh.original_references.points})for(const auto& p:*source)
                points.push_back({{"owner",p.reference.owner_id},{"key",p.reference.semantic_key},{"position",{p.position.x,p.position.y,p.position.z}}});
            for(const auto& a:body.mesh.original_references.axes)axes.push_back({{"owner",a.reference.owner_id},{"key",a.reference.semantic_key},{"point",{a.point.x,a.point.y,a.point.z}},{"direction",{a.direction.x,a.direction.y,a.direction.z}}});
            inspection.push_back({{"path",path},{"points",std::move(points)},{"axes",std::move(axes)},{"physical_properties_current",body.physical_properties_current},{"shape_present",!body.kernel_shape.empty()},{"volume",body.volume},{"errors",body.calculation_errors}});
            for(const auto& [id,history]:body.body_boundaries)for(std::size_t i=0;i<history.size();++i)self(self,history[i],path+"/body/"+id+"/"+std::to_string(i));
            for(const auto& [id,value]:body.body_outputs)self(self,value.get(),path+"/output/"+id);
        };
        for(std::size_t i=0;i<boundaries.size();++i)inspect(inspect,boundaries[i],std::to_string(i));
        std::ofstream output(std::filesystem::u8path(argv[3]));output<<nlohmann::json{{"document",part.serialized()},{"inspection",std::move(inspection)}}.dump(2)<<'\n';return output?0:1;
    }
    if(argc==4&&std::string_view(argv[1])=="--audit-boundary-properties") {
        std::vector<kernel::BodyResult> boundaries;
        static_cast<void>(document::PartDocument::load(std::filesystem::u8path(argv[2]),&boundaries));
        kernel::OcctKernel engine;auto report=nlohmann::json::array();
        for(auto& boundary:boundaries) {
            engine.ensure_body_properties(boundary);
            report.push_back({{"volume",boundary.volume},{"area",boundary.surface_area},{"current",boundary.physical_properties_current}});
        }
        std::ofstream output(std::filesystem::u8path(argv[3]));output<<report.dump(2)<<'\n';return output?0:1;
    }
    if(argc==5&&std::string_view(argv[1])=="--rewrite-template-fixture") {
        const auto source=std::filesystem::u8path(argv[2]),output=std::filesystem::u8path(argv[3]);
        if(std::filesystem::absolute(source).lexically_normal()==std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error("Verification output must be separate from its source");
        const auto prepare=[](auto&){}; // Preserve authored, already embedded glyph contours.
        const auto sketch=drawing::load_template_sketch(source,prepare);
        std::filesystem::create_directories(output.parent_path());drawing::save_template_sketch(sketch,output);
        if(drawing::load_template_sketch(output,prepare).serialized()!=sketch.serialized())
            throw std::runtime_error("Drawing template readback changed its authored Sketch");
        std::ofstream report(std::filesystem::u8path(argv[4]));report<<nlohmann::json{{"native_readback_exact",true},{"sketch_identity_unchanged",true}}.dump(2)<<'\n';
        return report?0:1;
    }
    if(argc==5&&std::string_view(argv[1])=="--rewrite-sketch-fixture") {
        const auto source=std::filesystem::u8path(argv[2]),output=std::filesystem::u8path(argv[3]);
        if(std::filesystem::absolute(source).lexically_normal()==std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error("Verification output must be separate from its source");
        std::ifstream input(source);const std::string data((std::istreambuf_iterator<char>(input)),{});
        const auto sketch=sketcher::Sketch::from_serialized(data);sketch.validate();
        std::filesystem::create_directories(output.parent_path());std::ofstream saved(output);saved<<sketch.serialized();saved.close();
        std::ifstream restored(output);const std::string readback((std::istreambuf_iterator<char>(restored)),{});
        if(sketcher::Sketch::from_serialized(readback).serialized()!=sketch.serialized())
            throw std::runtime_error("Sketch fixture readback changed its definition");
        std::ofstream report(std::filesystem::u8path(argv[4]));report<<nlohmann::json{{"native_readback_exact",true},{"sketch_identity_unchanged",true}}.dump(2)<<'\n';
        return report?0:1;
    }
    if(argc==5&&std::string_view(argv[1])==
            "--rewrite-current-part-fixture") {
        const auto source=std::filesystem::u8path(argv[2]);
        const auto output=std::filesystem::u8path(argv[3]);
        if(std::filesystem::absolute(source).lexically_normal()==
                std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error(
                "Verification output must be separate from its source");
        std::vector<kernel::BodyResult> cached;
        const auto value=document::PartDocument::load(source,&cached);
        std::filesystem::create_directories(output.parent_path());
        value.save(output,cached);
        std::vector<kernel::BodyResult> restored;
        const auto readback=document::PartDocument::load(output,&restored);
        if(readback.serialized()!=value.serialized()||
                restored.size()!=cached.size())
            throw std::runtime_error(
                "Part fixture readback changed its definition or boundary count");
        for(std::size_t index=0;index<cached.size();++index)
            if(document::serialize_body_result(restored[index])!=
                    document::serialize_body_result(cached[index]))
                throw std::runtime_error(
                    "Part fixture readback changed its cached boundary");
        std::ofstream report(std::filesystem::u8path(argv[4]));
        report<<nlohmann::json{{"native_readback_exact",true},
            {"authored_history_unchanged",true},
            {"cached_boundaries_unchanged",true},
            {"calculated_boundaries",cached.size()}}.dump(2)<<'\n';
        return report?0:1;
    }
    if((argc==5||argc==6)&&std::string_view(argv[1])==
            "--recalculate-native-asset") {
        if(argc==6&&std::string_view(argv[5])!="--final-properties")
            throw std::runtime_error("Unknown native calculation verification option");
        const auto source=std::filesystem::u8path(argv[2]);
        const auto output=std::filesystem::u8path(argv[3]);
        const auto report=std::filesystem::u8path(argv[4]);
        if(std::filesystem::absolute(source).lexically_normal()==
                std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error(
                "Verification output must be separate from its source");
        const auto authored=document::PartDocument::load(source);
        const auto definition=authored.serialized();
        kernel::OcctKernel engine;
        // Recovery can compare exact geometry and reference history separately
        // while analyzing only the final material. This explicit option avoids
        // integrating unchanged spline faces at every intermediate boundary.
        kernel::AggregatePropertyScope analysis(argc==6?
            kernel::AggregatePropertyDemand::Final:kernel::AggregatePropertyDemand::All);
        auto calculated=engine.evaluate_history(authored.kernel_operations());
        for(const auto& boundary:calculated)
            if(!boundary.calculation_errors.empty())
                throw std::runtime_error(
                    "Factory native calculation contains an error");
        std::filesystem::create_directories(output.parent_path());
        authored.save(output,calculated);
        std::vector<kernel::BodyResult> restored;
        const auto reopened=document::PartDocument::load(output,&restored);
        if(reopened.serialized()!=definition||restored.size()!=calculated.size())
            throw std::runtime_error(
                "Factory native readback changed definition or boundary count");
        for(std::size_t index=0;index<calculated.size();++index)
            if(document::serialize_body_result(restored[index])!=
                    document::serialize_body_result(calculated[index]))
                throw std::runtime_error(
                    "Factory native readback lost calculated geometry or references");
        std::filesystem::create_directories(report.parent_path());
        std::ofstream evidence(report);
        evidence<<nlohmann::json{{"native_readback_exact",true},
            {"authored_definition_unchanged",true},
            {"calculated_boundaries",calculated.size()},
            {"calculation_errors",0}}.dump(2)<<'\n';
        return evidence?0:1;
    }
    if(argc==5&&std::string_view(argv[1])=="--repair-drawing-cameras") {
        const auto source=std::filesystem::u8path(argv[2]),output=std::filesystem::u8path(argv[3]);
        const auto report=std::filesystem::u8path(argv[4]);
        if(std::filesystem::absolute(source).lexically_normal()==std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error("Camera repair requires a separate staging tree");
        const auto authored=drawing::DrawingDocument::load(source);auto updated=authored;
        nlohmann::json contour_rebindings=nlohmann::json::array();
        nlohmann::json layout_transports=nlohmann::json::array();
        const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto cross=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
        std::size_t changed=0;
        for(auto& sheet:updated.sheets) {
            std::set<std::string> ready,visiting;
            const auto fix=[&](const auto& self,drawing::DrawingView& view)->void {
                if(ready.contains(view.id))return;
                if(!visiting.insert(view.id).second)throw std::runtime_error("Cyclic factory camera hierarchy");
                if(view.parent_view_id.empty()) {
                    // Factory custom views explicitly author paper-right/up.
                    // Keep those choices and derive the eye-facing depth.
                    const auto depth=cross(view.camera.horizontal,view.camera.vertical);
                    if(dot(depth,view.camera.depth)<0){view.camera.depth=depth;++changed;}
                }else {
                    const auto parent=std::ranges::find(sheet.views,view.parent_view_id,&drawing::DrawingView::id);
                    if(parent==sheet.views.end())throw std::runtime_error("Missing factory parent view");
                    self(self,*parent);
                    if(view.detail_view)throw std::runtime_error("Review detailed factory cameras separately");
                    view.camera=drawing::projected_camera(parent->camera,view.projection_direction,sheet.projection_method);++changed;
                }
                workspace::validate_drawing_view(view);ready.insert(view.id);visiting.erase(view.id);
            };
            for(auto& view:sheet.views)fix(fix,view);
        }
        const auto measurements=[&](const drawing::DrawingDocument& doc) {
            using Measurement=std::tuple<drawing::MeasurementState,std::string,std::vector<double>>;
            std::map<std::string,Measurement> values;
            for(const auto& sheet:doc.sheets)for(const auto& dimension:sheet.dimensions) {
                const auto* view=doc.find_view(dimension.view_id);
                if(!view)throw std::runtime_error("Factory dimension lost its view");
                const auto evaluated=drawing::evaluate_drawing_dimension(*view,dimension);
                auto& item=values[dimension.id];std::get<0>(item)=evaluated.state;std::get<1>(item)=evaluated.message;
                for(const auto& value:evaluated.presentations)std::get<2>(item).push_back(value.value);
            }
            return values;
        };
        const auto before=measurements(authored);
        const auto verify=[&](const drawing::DrawingDocument& doc) {
            const auto after=measurements(doc);
            if(before.size()!=after.size())throw std::runtime_error("Camera repair removed factory dimensions");
            for(const auto& [id,measurement]:before) {
                const auto found=after.find(id);
                if(found==after.end())throw std::runtime_error("Camera repair changed dimension identity");
                // Some authored factory drawings already contain unresolved
                // contour references. Retain their exact failure state and
                // message; never count them as measured, silently drop them,
                // or let a formerly resolved dimension become unresolved.
                if(std::get<0>(measurement)!=std::get<0>(found->second)||std::get<1>(measurement)!=std::get<1>(found->second))
                    throw std::runtime_error("Camera repair changed dimension resolution: "+id+
                        " before="+std::to_string(int(std::get<0>(measurement)))+":"+std::get<1>(measurement)+
                        " after="+std::to_string(int(std::get<0>(found->second)))+":"+std::get<1>(found->second));
                const auto& values=std::get<2>(measurement);const auto& current=std::get<2>(found->second);
                if(values.size()!=current.size())throw std::runtime_error("Camera repair changed dimension presentations: "+id);
                for(std::size_t i=0;i<values.size();++i)if(!std::isfinite(values[i])||!std::isfinite(current[i])||std::abs(values[i]-current[i])>1e-6)
                    throw std::runtime_error("Camera repair changed measured value: "+id);
            }
            for(const auto& sheet:doc.sheets)for(const auto& view:sheet.views) {
                workspace::validate_drawing_view(view);
                if(dot(cross(view.camera.horizontal,view.camera.vertical),view.camera.depth)<1.-1e-8)
                    throw std::runtime_error("Camera repair retained a mirrored factory frame");
            }
            for(const auto& entry:layout_transports)for(const auto& sheet:doc.sheets)for(const auto& dimension:sheet.dimensions)
                if(dimension.id==entry.at("id").get<std::string>()) {
                    const auto result=drawing::evaluate_drawing_dimension(*doc.find_view(dimension.view_id),dimension);
                    const auto& expected=entry.at("expected_presentations");
                    if(!expected.empty()&&expected.size()!=result.presentations.size())
                        throw std::runtime_error("Camera repair changed transported presentation count");
                    for(std::size_t i=0;i<expected.size();++i)
                        factory_camera_repair::verify_presentation(document::dimension_geometry_from_json(expected[i]),result.presentations[i],dimension.id);
                }
        };
        // Frames are already explicit before native regeneration, so ordinary
        // reorientation deletion does not discard the reviewed factory measures.
        static_cast<void>(workspace::regenerate_drawing_views(updated,nullptr,output));
        // Regeneration temporarily sees old contour-side keys in the repaired
        // camera. Do not retain any radial layout normalization from that
        // intermediate state; transport the original authored definition below.
        for(auto& sheet:updated.sheets) {
            const auto old=std::ranges::find(authored.sheets,sheet.id,&drawing::DrawingSheet::id);
            if(old==authored.sheets.end())throw std::runtime_error("Camera repair changed sheet identity");
            sheet.dimensions=old->dimensions;
            // Camera authoring must not republish staging-directory names in
            // the sheet's independently authored/cached bill of materials.
            sheet.bom_rows=old->bom_rows;
        }
        // Contour side numbers use cross(surface axis, camera depth). Repairing
        // a left-handed camera reverses that basis. Rebind only an exact
        // analytic contour of the SAME face/occurrence, with identical ordered
        // world points and line/circle geometry. This is explicit factory
        // authoring, never a load fallback.
        const auto rebind=[&](kernel::EdgeReference& reference,const std::string& view_id) {
            const std::string_view key=reference.semantic_key;
            const auto prefix=key.starts_with("drawing-contour:")?std::string_view("drawing-contour:"):
                key.starts_with("drawing-cylinder-diameter:")?std::string_view("drawing-cylinder-diameter:"):std::string_view{};
            if(prefix.empty())return;
            const auto colon=key.find(':',prefix.size());if(colon==key.npos)throw std::runtime_error("Invalid factory contour reference");
            std::size_t length{};const auto parsed=std::from_chars(key.data()+prefix.size(),key.data()+colon,length);
            if(parsed.ec!=std::errc{}||parsed.ptr!=key.data()+colon||!length||length>key.size()-colon-1)
                throw std::runtime_error("Invalid factory contour face identity");
            const auto side=key.substr(colon+1+length);
            if(side!=":side:1"&&side!=":side:-1")throw std::runtime_error("Invalid factory contour side");
            const auto* old_view=authored.find_view(view_id);const auto* new_view=updated.find_view(view_id);
            if(!old_view||!new_view)throw std::runtime_error("Factory contour lost its view");
            const auto find=[](const auto* view,const auto& reference)->const drawing::MeasurementCurve* {
                const auto it=std::ranges::find(view->measurement_geometry->curves,reference,&drawing::MeasurementCurve::source);
                return it==view->measurement_geometry->curves.end()?nullptr:&*it;
            };
            const auto* previous=find(old_view,reference);
            // Existing unresolved references remain unresolved. Never invent
            // a replacement using a neighbouring face or a nearest edge.
            if(!previous)return;
            const auto same=[&](const auto* curve) {
                if(!curve||previous->line!=curve->line||previous->points.size()<2||
                        previous->points.size()!=curve->points.size())return false;
                const auto distance=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
                if(previous->line) {if(previous->points.size()!=2)return false;}
                else {
                    if(!previous->circle||!curve->circle)return false;
                    const auto& a=*previous->circle;const auto& b=*curve->circle;
                    if(distance(a.center,b.center)>1e-7||std::abs(a.radius-b.radius)>1e-7||
                        distance(a.normal,b.normal)>1e-10||distance(a.radial,b.radial)>1e-10)return false;
                }
                for(std::size_t i=0;i<previous->points.size();++i) {
                    const auto a=previous->points[i],b=curve->points[i];
                    if(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)>1e-7)return false;
                }
                return true;
            };
            if(same(find(new_view,reference)))return;
            auto replacement=reference;
            replacement.semantic_key.resize(key.size()-side.size());
            replacement.semantic_key+=side==":side:1"?":side:-1":":side:1";
            const auto* current=find(new_view,replacement);
            if(!same(current))throw std::runtime_error("Factory contour has no identical generator after camera repair: "+reference.semantic_key);
            const auto json=[](const auto& ref){return nlohmann::json{{"owner",ref.owner_id},{"key",ref.semantic_key},{"instance_path",ref.instance_path}};};
            nlohmann::json old_points=nlohmann::json::array(),new_points=nlohmann::json::array();
            for(const auto p:previous->points)old_points.push_back({p.x,p.y,p.z});
            for(const auto p:current->points)new_points.push_back({p.x,p.y,p.z});
            contour_rebindings.push_back({{"view_id",view_id},{"before",json(reference)},{"after",json(replacement)},
                {"old_points",old_points},{"new_points",new_points},{"world_tolerance",1e-7}});
            reference=std::move(replacement);
        };
        for(auto& sheet:updated.sheets) {
            for(auto& dimension:sheet.dimensions) {
                for(auto& attachment:dimension.attachments) {
                    rebind(attachment.reference,dimension.view_id);rebind(attachment.other_reference,dimension.view_id);
                }
                rebind(dimension.parallel_reference,dimension.view_id);
                if(dimension.symmetry_axis)rebind(*dimension.symmetry_axis,dimension.view_id);
                const auto old_sheet=std::ranges::find(authored.sheets,sheet.id,&drawing::DrawingSheet::id);
                const auto old=std::ranges::find(old_sheet->dimensions,dimension.id,&drawing::DrawingDimension::id);
                if(old==old_sheet->dimensions.end())throw std::runtime_error("Camera repair changed dimension identity");
                layout_transports.push_back(factory_camera_repair::transport_dimension(
                    *authored.find_view(dimension.view_id),*updated.find_view(dimension.view_id),*old,dimension));
            }
            for(auto& balloon:sheet.balloons) {
                rebind(balloon.attachment.reference,balloon.view_id);rebind(balloon.attachment.other_reference,balloon.view_id);
            }
        }
        verify(updated);
        std::filesystem::create_directories(output.parent_path());updated.save(output);
        auto reopened=drawing::DrawingDocument::load(output);verify(reopened);
        static_cast<void>(workspace::regenerate_drawing_views(reopened,nullptr,output));verify(reopened);
        nlohmann::json retained_unresolved=nlohmann::json::array();
        for(const auto& [id,measurement]:before)if(std::get<0>(measurement)!=drawing::MeasurementState::Resolved)
            retained_unresolved.push_back({{"id",id},{"state",int(std::get<0>(measurement))},{"message",std::get<1>(measurement)}});
        std::filesystem::create_directories(report.parent_path());std::ofstream evidence(report);
        evidence<<nlohmann::json{{"changed_views",changed},{"dimensions",before.size()},
            {"exact_contour_rebindings",contour_rebindings},
            {"dimension_layout_transports",layout_transports},
            {"retained_preexisting_unresolved_dimensions",retained_unresolved},
            {"native_readback",true},{"repeated_regeneration",true},{"dimension_values_and_ids_preserved",true}}.dump(2)<<'\n';
        return evidence?0:1;
    }
    if(argc==5&&std::string_view(argv[1])=="--regenerate-exact-surface-drawing") {
        const auto source=std::filesystem::u8path(argv[2]),output=std::filesystem::u8path(argv[3]);
        const auto report=std::filesystem::u8path(argv[4]);
        if(std::filesystem::absolute(source).lexically_normal()==std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error("Verification output must be separate from its source");
        std::filesystem::create_directories(output.parent_path());
        const auto authored=drawing::DrawingDocument::load(source);
        auto source_baseline=authored;
        // Obtain current model annotation values from the untouched source
        // Parts as well. A stored Drawing may predate signed-dimension display
        // fixes; its annotation cache is not an independent mathematical oracle.
        static_cast<void>(workspace::regenerate_drawing_views(source_baseline,nullptr,source));
        auto updated=authored;
        // Relative sources resolve into the independently regenerated staging
        // tree. The original factory Drawing and its source Parts stay intact.
        const auto count=workspace::regenerate_drawing_views(updated,nullptr,output);
        const auto packet=[](const std::filesystem::path& path) {
            std::ifstream stream(document::native_file_io_path(path),std::ios::binary);std::string line;
            if(!stream)throw std::runtime_error("Cannot read saved Drawing verification payload");
            while(std::getline(stream,line))if(line.starts_with("param.cpp_drawing=")) {
                auto value=nlohmann::json::parse(line.substr(18));
                // Measuring geometry is keyed by source identity. The reader
                // reconstitutes contour entries after ordinary curves; that
                // derived array order is not a persisted reference identity.
                for(auto& measurement:value.at("measurement_sources"))for(const auto* kind:{"curves","points"})
                    std::sort(measurement.at(kind).begin(),measurement.at(kind).end(),[](const auto& a,const auto& b){return a.at("source").dump()<b.at("source").dump();});
                return value;
            }
            throw std::runtime_error("Saved Drawing payload is missing");
        };
        auto scratch=output;scratch+=".verification.drwz";
        if(std::filesystem::exists(scratch))throw std::runtime_error("Drawing verification target must be unused");
        authored.save(scratch);const auto original_packet=packet(scratch);
        source_baseline.save(scratch);const auto baseline_packet=packet(scratch);
        updated.save(output);const auto regenerated_packet=packet(output);
        std::filesystem::remove(scratch);
        const auto definition=[](nlohmann::json value) {
            value.erase("output_sources");value.erase("measurement_sources");
            // Explicit regeneration refreshes these derived BOM fields from
            // the resolved source. Historical factory caches can still name
            // their former authoring directory. Keep row identity, quantity,
            // parameters, mass, material and all table settings in comparison.
            for(auto& sheet:value.at("sheets"))for(auto& row:sheet.at("bom_rows"))
                for(const auto* field:{"name","designation","source_path"})row.erase(field);
            for(auto& sheet:value.at("sheets"))for(auto& view:sheet.at("views"))
                for(const auto* field:{"projected_edges","projected_triangles","output_source","measurement_source","model_annotations"})
                    view.erase(field);
            return value;
        };
        // Regeneration retains a dimension's paper clearance when the current
        // projected outline changes. Compare that derived line offset and its
        // presentation against an independent refresh from the source tree,
        // while still checking every other authored dimension field directly.
        const auto authored_definition=[&](const nlohmann::json& packet) {
            auto value=definition(packet);
            omit_refreshed_section_labels(value);
            for(auto& sheet:value.at("sheets"))for(auto& dimension:sheet.at("dimensions")) {
                const auto kind=dimension.at("kind").get<int>();
                if(kind!=int(drawing::DrawingDimensionKind::Linear)&&kind!=int(drawing::DrawingDimensionKind::Chain))continue;
                for(auto& segment:dimension.at("segments")) {
                    segment.erase("last_presentation");
                    segment.at("layout").erase("line_offset");
                }
            }
            return value;
        };
        if(!approximately_same_contract(authored_definition(original_packet),authored_definition(regenerated_packet))||
                !approximately_same_contract(definition(baseline_packet),definition(regenerated_packet))) {
            std::ofstream(report)<<nlohmann::json{
                {"authored_difference",nlohmann::json::diff(authored_definition(original_packet),authored_definition(regenerated_packet))},
                {"source_difference",nlohmann::json::diff(definition(baseline_packet),definition(regenerated_packet))}}.dump(2)<<'\n';
            throw std::runtime_error("Drawing regeneration changed authored views, dimensions or sheet content");
        }
        std::size_t measured_views{},exact_patches{},additional_measurement_references{};
        auto preexisting_unresolved_annotations=nlohmann::json::array();
        for(const auto& sheet:updated.sheets)for(const auto& view:sheet.views) {
            const auto* before=authored.find_view(view.id);
            const auto* baseline=source_baseline.find_view(view.id);
            if(!before)throw std::runtime_error("Drawing regeneration changed view identities");
            // Model annotation strokes are derived from current source data.
            // Preserve every authored Show/Erase and paper-layout decision,
            // and require old identities/values to remain resolved. Newly
            // available source annotations must not become visible by default.
            for(const auto& old:before->model_annotations) {
                const auto found=std::ranges::find_if(view.model_annotations,[&](const auto& item){return item.source==old.source;});
                const auto source_value=std::ranges::find_if(baseline->model_annotations,[&](const auto& item){return item.source==old.source;});
                // A stale saved annotation can already be unresolved when the
                // original, untouched Part is refreshed. Record that limitation;
                // conversion must preserve its definition and must not introduce
                // an additional unresolved reference relative to that oracle.
                const bool already_unresolved=source_value!=baseline->model_annotations.end()&&source_value->unresolved;
                if(found==view.model_annotations.end()||found->kind!=old.kind||
                        found->visible!=old.visible||found->paper_handles!=old.paper_handles||
                        found->view_layout!=old.view_layout||
                        found->handle_camera_horizontal!=old.handle_camera_horizontal||
                        found->handle_camera_vertical!=old.handle_camera_vertical||
                        (!old.unresolved&&found->unresolved&&!already_unresolved)) {
                    std::ofstream(report)<<nlohmann::json{{"annotation_owner",old.source.owner_id},
                        {"annotation_semantic",old.source.semantic_id},{"stored_unresolved",old.unresolved},
                        {"original_source_present",source_value!=baseline->model_annotations.end()},
                        {"original_source_unresolved",source_value!=baseline->model_annotations.end()&&source_value->unresolved},
                        {"converted_source_present",found!=view.model_annotations.end()},
                        {"converted_source_unresolved",found!=view.model_annotations.end()&&found->unresolved}}.dump(2)<<'\n';
                    throw std::runtime_error("Drawing regeneration changed an authored annotation decision, value or reference: "+
                        old.source.owner_id+"/"+old.source.semantic_id);
                }
                if(source_value==baseline->model_annotations.end()||source_value->unresolved!=found->unresolved||
                        !approximately_same_contract(nlohmann::json(source_value->value),nlohmann::json(found->value)))
                    throw std::runtime_error("Drawing annotation value differs from the untouched source Part");
                if(!old.unresolved&&already_unresolved)
                    preexisting_unresolved_annotations.push_back({{"view",view.id},
                        {"owner",old.source.owner_id},{"semantic",old.source.semantic_id}});
            }
            for(const auto& item:view.model_annotations)
                if(item.visible&&std::ranges::none_of(before->model_annotations,[&](const auto& old){return item.source==old.source;}))
                    throw std::runtime_error("Drawing regeneration unexpectedly displayed a new annotation");
            const auto old_measurements=nlohmann::json::parse(drawing::serialize_measurement_geometry(*baseline));
            const auto new_measurements=nlohmann::json::parse(drawing::serialize_measurement_geometry(view));
            for(const auto* kind:{"curves","points"}) {
                const auto& old_items=old_measurements.at(kind);const auto& new_items=new_measurements.at(kind);
                for(const auto& item:old_items) {
                    const auto found=std::ranges::find_if(new_items,[&](const auto& candidate){return candidate.at("source")==item.at("source");});
                    if(found==new_items.end()||!approximately_same_contract(item,*found))
                        throw std::runtime_error("Drawing regeneration changed existing measurement geometry or reference identity: "+item.at("source").dump());
                }
                // New centerline ends and exact surface contours may expose
                // additional measuring references. Every previous identity and
                // its geometry must survive; repeated regeneration below also
                // checks the complete expanded packet, without this allowance.
                additional_measurement_references+=new_items.size()-old_items.size();
            }
            if(view.output_source) {
                ++measured_views;
                for(const auto& face:view.output_source->original_references.triangle_references)
                    if(face.exact_surface)++exact_patches;
            }
        }
        const auto reopened=drawing::DrawingDocument::load(output);
        reopened.save(scratch);
        if(packet(scratch)!=regenerated_packet)
            throw std::runtime_error("Drawing native readback changed its exact output or definition");
        std::filesystem::remove(scratch);
        auto repeated=reopened;
        static_cast<void>(workspace::regenerate_drawing_views(repeated,nullptr,output));
        repeated.save(scratch);
        if(!approximately_same_contract(packet(scratch),regenerated_packet))
            throw std::runtime_error("Drawing regeneration is not repeatable");
        std::filesystem::remove(scratch);
        std::filesystem::create_directories(report.parent_path());
        std::ofstream evidence(report);
        evidence<<nlohmann::json{{"native_readback_exact",true},
            {"authored_history_unchanged",true},{"calculated_contracts_preserved",true},
            {"exact_surface_regeneration_repeatable",true},{"views",count},
            {"output_views",measured_views},{"exact_surface_triangles",exact_patches},
            {"additional_measurement_references",additional_measurement_references},
            {"preexisting_unresolved_annotations",preexisting_unresolved_annotations},
            {"dimension_clearance_source_refresh_matches",true}}.dump(2)<<'\n';
        return evidence?0:1;
    }
    if(argc==5&&std::string_view(argv[1])=="--rewrite-native-asset") {
        const auto source=std::filesystem::u8path(argv[2]),output=std::filesystem::u8path(argv[3]);
        if(std::filesystem::absolute(source).lexically_normal()==std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error("Verification output must be separate from its source");
        std::filesystem::create_directories(output.parent_path());
        if(source.extension()==".asmz") {
            const auto value=assembly::AssemblyDocument::load(source);value.save(output);
            if(assembly::AssemblyDocument::load(output).serialized()!=value.serialized())
                throw std::runtime_error("Assembly authoring readback changed its definition");
        } else if(source.extension()==".drwz") {
            const auto value=drawing::DrawingDocument::load(source);value.save(output);
            std::ifstream first(output,std::ios::binary);const std::string original((std::istreambuf_iterator<char>(first)),{});first.close();
            auto readback=output;readback+=".readback.drwz";
            if(std::filesystem::exists(readback))throw std::runtime_error("Readback target must be unused");
            drawing::DrawingDocument::load(output).save(readback);
            std::ifstream second(readback,std::ios::binary);const std::string restored((std::istreambuf_iterator<char>(second)),{});second.close();
            std::filesystem::remove(readback);
            if(restored!=original)throw std::runtime_error("Drawing native readback changed its saved definition");
        } else if(source.extension()==".prtz"||source.extension()==".frmz"||
                source.extension()==".tblz"||source.extension()==".symz") {
            std::vector<kernel::BodyResult> cached,restored;
            document::NativeCalculatedCachePtr native;
            const auto value=document::PartDocument::load(source,&cached,&native);
            const auto expected=value.serialized(cached);
            static_cast<void>(value.save_with_native_cache(output,cached,native));
            const auto reopened=document::PartDocument::load(output,&restored);
            if(reopened.serialized(restored)!=expected)
                throw std::runtime_error("Part authoring or calculated data changed during native rewrite");
        } else throw std::runtime_error("Expected native Part, Assembly or Drawing asset");
        std::ofstream report(std::filesystem::u8path(argv[4]));
        report<<nlohmann::json{{"native_readback_exact",true}}.dump(2)<<'\n';
        return report?0:1;
    }
    if(argc==4&&std::string_view(argv[1])=="--write-assembly-template") {
        std::ifstream input(std::filesystem::u8path(argv[2]));nlohmann::json packet;input>>packet;
        auto value=assembly::AssemblyDocument::from_serialized(packet);
        if(!value.components.empty()||!value.cuts.empty()||!value.sketches.empty()||!value.constructions.empty())
            throw std::runtime_error("Start Assembly must have no authored history");
        const auto path=std::filesystem::u8path(argv[3]);value.save(path);
        if(assembly::AssemblyDocument::load(path).serialized()!=value.serialized())
            throw std::runtime_error("Assembly start template readback changed its definition");
        std::cout<<"Assembly start template written and reopened with the current serializer\n";
        return 0;
    }
    if(argc==5&&(std::string_view(argv[1])=="--regenerate-asset"||
            std::string_view(argv[1])=="--regenerate-pattern-asset"||
            std::string_view(argv[1])=="--regenerate-exact-surface-asset"||
            std::string_view(argv[1])=="--regenerate-format-asset"||
            std::string_view(argv[1])=="--regenerate-additive-format-asset"||
            std::string_view(argv[1])==
                "--regenerate-format-asset-from-authored-history"||
            std::string_view(argv[1])=="--regenerate-topology-asset"||
            std::string_view(argv[1])=="--regenerate-equivalent-plane-targets-asset"||
            std::string_view(argv[1])=="--reexpress-coordinate-asset")) {
        const auto source=std::filesystem::u8path(argv[2]),output=std::filesystem::u8path(argv[3]);
        const auto report=std::filesystem::u8path(argv[4]);
        const bool pattern_extension=std::string_view(argv[1])=="--regenerate-pattern-asset";
        const bool additive_format_extension=
            std::string_view(argv[1])=="--regenerate-additive-format-asset";
        const bool exact_surface_upgrade=std::string_view(argv[1])=="--regenerate-exact-surface-asset";
        const bool authored_history_format_baseline=
            std::string_view(argv[1])==
                "--regenerate-format-asset-from-authored-history";
        const bool equivalent_plane_targets=
            std::string_view(argv[1])=="--regenerate-equivalent-plane-targets-asset";
        const bool topology_migration=equivalent_plane_targets||
            std::string_view(argv[1])=="--regenerate-topology-asset";
        const bool format_migration=pattern_extension||additive_format_extension||
            std::string_view(argv[1])=="--regenerate-format-asset"||
            authored_history_format_baseline;
        if(std::filesystem::absolute(source).lexically_normal()==std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error("Verification output must be separate from its source");
        std::vector<kernel::BodyResult> cached;
        // This explicit recovery mode defines both sides of its oracle from
        // authored history. Do not attach a derived cache whose fingerprint
        // necessarily became stale after a declared definition migration.
        document::NativeCalculatedCachePtr retained_native_cache;
        const auto source_authored=authored_history_format_baseline
            ?document::PartDocument::load(source)
            :document::PartDocument::load(source,&cached,&retained_native_cache);
        auto authored=source_authored;
        kernel::OcctKernel engine;std::size_t embedded_forms{};
        // Some authored tools defer mass/area while retaining the original
        // exact BRep. Measure that saved shape for the comparison; do not
        // substitute regenerated geometry for the input oracle.
        const bool additive_final_cache=additive_format_extension&&retained_native_cache&&
            retained_native_cache->encoding=="zima-final-body-result-v2";
        if(exact_surface_upgrade||pattern_extension||additive_format_extension)
            cached=analyze_retained_native_baseline(cached,engine,additive_final_cache);
        auto omitted_material_prefixes=nlohmann::json::array();
        if(additive_final_cache) {
            for(std::size_t i=0;i+1<cached.size();++i)
                if(additive_deferred_material_packet(cached[i])||
                        (!cached[i].physical_properties_current&&cached[i].kernel_shape.empty()&&
                         cached[i].kernel_compound_bodies.empty())) {
                    // This is a private audit annotation, never saved to the
                    // asset. Final-first packets can also retain reference
                    // geometry without an intermediate material BRep. Exact
                    // saved references and final material compare normally;
                    // absent prefix mass has no independently saved oracle.
                    cached[i].physical_properties_current=false;
                    omitted_material_prefixes.push_back(i);
                }
        }
        std::vector<kernel::BodyResult> authored_history_baseline;
        if(authored_history_format_baseline) {
            workspace::PartCalculationPolicy baseline_policy;
            baseline_policy.reject_errors=true;
            baseline_policy.refresh_physical_properties=true;
            baseline_policy.publish_complete_history=true;
            authored_history_baseline=workspace::calculate_part(
                engine,source_authored,nullptr,baseline_policy);
            for(auto& boundary:authored_history_baseline)
                engine.ensure_body_properties(boundary);
            std::cout<<"Authored-history format baseline calculated: "
                <<authored_history_baseline.size()<<" boundaries"<<std::endl;
        }
        std::map<std::string,double> coordinate_factors;
        const auto& placement_migration_geometry=
            authored_history_format_baseline
                ?authored_history_baseline:cached;
        // An additive format converter must preserve all existing placement
        // definitions. Do not mix the legacy orientation migration into it.
        auto placement_frame_migrations = format_migration&&!additive_format_extension
            ? reparameterize_legacy_single_orientation_placements(
                authored, placement_migration_geometry)
            : nlohmann::json::array();
        if(format_migration||exact_surface_upgrade||
                std::string_view(argv[1])=="--reexpress-coordinate-asset") {
            embedded_forms=regenerate_embedded_forms(authored,engine,
                std::string_view(argv[1])=="--reexpress-coordinate-asset");
        }
        if(std::string_view(argv[1])=="--reexpress-coordinate-asset") {
            coordinate_factors=reexpress_coordinates(authored);
        }
        std::set<std::string> evaluated_rows;
        if(std::string_view(argv[1])=="--reexpress-coordinate-asset") {
            for(const auto& [row,packet]:authored.family.evaluated)evaluated_rows.insert(row);
            authored.family.evaluated.clear();
        }
        const auto id=authored.document_id;workspace::Workspace live;
        const auto& regeneration_baseline=authored_history_format_baseline
            ?authored_history_baseline:cached;
        // Cacheless format recovery already calculated a complete, exact
        // authored-history oracle above. Reuse it as the regeneration input so
        // consumers of historical references can materialize their demanded
        // source boundary instead of starting from an intentionally empty
        // cache.
        live.add_part(authored,regeneration_baseline,source);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;policy.refresh_physical_properties=true;
        static_cast<void>(workspace::regenerate_part(live,engine,id,policy));
        if(!evaluated_rows.empty())for(const auto& row:document::parse_family_table(authored.family_table).instances)
            if(evaluated_rows.contains(row.id))static_cast<void>(workspace::open_family_instance(live,engine,id,row.name,false));
        const auto* current=live.open_part(id);if(!current)throw std::runtime_error("Factory asset disappeared");
        auto updated=current->session.document();auto calculated=current->session.calculated_boundaries();
        // After reference settling, publish a complete offline native history.
        // FORM insertion also consumes hidden role Bodies; deferred interactive
        // prefixes are deliberately not the factory authoring output.
        {
            // Historical physical properties are an explicit migration oracle.
            // Ordinary authoring needs complete reference history and current
            // final Body properties, not repeated integration of every prefix.
            kernel::AggregatePropertyScope all(format_migration||exact_surface_upgrade?
                kernel::AggregatePropertyDemand::All:kernel::AggregatePropertyDemand::Final);
            calculated=engine.evaluate_history(updated.kernel_operations());
        }
        // A legacy single-direction reference may expose the same oriented
        // plane through two equivalent Euler bases. Settle the explicit
        // migration once against the geometry produced by the current
        // resolver, while `authored` still carries the original final frame.
        // The second regeneration must then reproduce that frame exactly.
        if(format_migration&&!placement_frame_migrations.empty()) {
            if(settle_declared_placement_migrations(
                    authored,live,placement_frame_migrations)) {
                workspace::Workspace settled_live;
                settled_live.add_part(authored,regeneration_baseline,source);
                static_cast<void>(workspace::regenerate_part(
                    settled_live,engine,id,policy));
                const auto* settled_current=settled_live.open_part(id);
                if(!settled_current)
                    throw std::runtime_error(
                        "Settled factory asset disappeared");
                updated=settled_current->session.document();
                {
                    kernel::AggregatePropertyScope all(
                        kernel::AggregatePropertyDemand::All);
                    calculated=engine.evaluate_history(
                        updated.kernel_operations());
                }
                auto convergence_probe=authored;
                auto convergence_migrations=placement_frame_migrations;
                if(settle_declared_placement_migrations(convergence_probe,
                        settled_live,convergence_migrations))
                    throw std::runtime_error(
                        "Placement-frame format migration did not converge");
            }
        }
        static_cast<void>(workspace::complete_part_physical_analysis(
            engine,updated,calculated,true));
        // Format verification compares every old full history boundary, not
        // only the final Body. Ordinary calculation deliberately publishes
        // compact intermediate packets, so replay a complete offline oracle
        // without changing the packets persisted by normal regeneration.
        auto verification_calculated=calculated;
        if(format_migration||exact_surface_upgrade) {
            auto verification_policy=policy;
            verification_policy.publish_complete_history=true;
            verification_calculated=workspace::calculate_part(
                engine,updated,nullptr,verification_policy);
            for(auto& boundary:verification_calculated)
                engine.ensure_body_properties(boundary);
            std::cout<<"Migrated complete-history verification calculated: "
                <<verification_calculated.size()<<" boundaries; placement "
                <<"migrations: "<<placement_frame_migrations.size()
                <<std::endl;
        }
        const auto& format_baseline=authored_history_format_baseline
            ?authored_history_baseline:cached;
        auto pattern_added_references=nlohmann::json::array();
        const auto calculated_contract_error=(pattern_extension||additive_format_extension)
            ?pattern_asset_contract_error(format_baseline,verification_calculated,pattern_added_references,
                !omitted_material_prefixes.empty())
            :(format_migration||exact_surface_upgrade)
            ?format_migration_calculated_contract_error(
                format_baseline,verification_calculated,exact_surface_upgrade)
            :std::string{};
        const bool calculated_contracts_preserved=
            calculated_contract_error.empty();
        if(!calculated_contracts_preserved) {
            nlohmann::json boundary_differences=nlohmann::json::array();
            nlohmann::json reference_field_differences=nlohmann::json::array();
            nlohmann::json reference_parameter_changes=nlohmann::json::array();
            nlohmann::json reference_definition_changes=nlohmann::json::array();
            for(std::size_t index=0;
                    index<std::min(format_baseline.size(),
                        verification_calculated.size());++index) {
                auto before=calculated_reference_contract(
                    format_baseline[index].mesh.original_references);
                auto after=calculated_reference_contract(
                    verification_calculated[index].mesh.original_references);
                if(!approximately_same_contract(before,after))
                    boundary_differences.push_back({
                    {"boundary",index},
                    {"changes",annotated_contract_diff(before,after)}});
                const auto& before_definitions=before.at("references");
                const auto& after_definitions=after.at("references");
                for(std::size_t reference=0;reference<std::min(
                        before_definitions.size(),after_definitions.size());
                        ++reference)
                    if(!approximately_same_contract(before_definitions[reference],
                            after_definitions[reference]))
                        reference_definition_changes.push_back({
                            {"boundary",index},{"index",reference},
                            {"before",before_definitions[reference]},
                            {"after",after_definitions[reference]}});
                const auto& old_geometry=
                    format_baseline[index].mesh.original_references;
                const auto& new_geometry=
                    verification_calculated[index].mesh.original_references;
                const auto same_point=[](const auto& a,const auto& b) {
                    return std::abs(a.x-b.x)<=1e-7&&
                        std::abs(a.y-b.y)<=1e-7&&std::abs(a.z-b.z)<=1e-7;
                };
                for(std::size_t edge=0;edge<std::min(old_geometry.edges.size(),
                        new_geometry.edges.size());++edge) {
                    const auto& a=old_geometry.edges[edge];
                    const auto& b=new_geometry.edges[edge];
                    if(a.points.empty()||b.points.empty()||
                            (same_point(a.points.front(),b.points.front())&&
                             same_point(a.points.back(),b.points.back())))continue;
                    reference_parameter_changes.push_back({{"boundary",index},
                        {"kind","edge"},{"index",edge},
                        {"owner",a.reference.owner_id},
                        {"key",a.reference.semantic_key},
                        {"parameter_seam_before",a.parameter_seam},
                        {"parameter_seam_after",b.parameter_seam}});
                }
                for(std::size_t point=0;point<std::min(old_geometry.points.size(),
                        new_geometry.points.size());++point) {
                    const auto& a=old_geometry.points[point];
                    const auto& b=new_geometry.points[point];
                    if(same_point(a.position,b.position))continue;
                    reference_parameter_changes.push_back({{"boundary",index},
                        {"kind","point"},{"index",point},
                        {"owner",a.reference.owner_id},
                        {"key",a.reference.semantic_key}});
                }
                const auto old_packet=document::serialize_body_result(
                    format_baseline[index]);
                const auto new_packet=document::serialize_body_result(
                    verification_calculated[index]);
                for(const auto* field:{"face_references","edge_references",
                        "point_references","axes","dimensions",
                        "solid_state_reference_views","sheet_cuts"}) {
                    const auto old_value=old_packet.value(field,nlohmann::json(nullptr));
                    const auto new_value=new_packet.value(field,nlohmann::json(nullptr));
                    if(old_value!=new_value)
                        reference_field_differences.push_back({
                            {"boundary",index},{"field",field},
                            {"changes",nlohmann::json::diff(old_value,new_value)}});
                }
            }
            std::filesystem::create_directories(report.parent_path());
            std::ofstream diagnostic(report);
            diagnostic<<nlohmann::json{
                {"calculated_contract_error",calculated_contract_error},
                {"format_migration_baseline",authored_history_format_baseline
                    ?"recalculated-authored-history":"persisted-cache"},
                {"placement_frame_migrations",placement_frame_migrations},
                {"original_reference_changes",boundary_differences},
                {"reference_field_changes",reference_field_differences},
                {"reference_definition_changes",reference_definition_changes},
                {"reference_parameter_changes",reference_parameter_changes}}
                .dump(2)<<'\n';
            throw std::runtime_error(
                "Format migration changed calculated contracts: "+
                calculated_contract_error);
        }
        nlohmann::json topology_changes=nlohmann::json::array();
        const bool authored_definition_preserved=!topology_migration||
            (equivalent_plane_targets
                ?equivalent_plane_target_refresh(authored.serialized(),updated.serialized(),topology_changes)
                :topology_migration_preserves_authored_definition(authored,updated,topology_changes));
        const bool declared_placement_numeric_normalization=
            ((format_migration&&!placement_frame_migrations.empty())||exact_surface_upgrade)&&
            only_declared_placement_numeric_normalization(
                authored.serialized(),updated.serialized(),!exact_surface_upgrade);
        if((topology_migration&&(!same_history_structure(authored,updated)||
                    !authored_definition_preserved))||
                (!topology_migration&&(comparable_history(updated.history)!=
                    comparable_history(authored.history)||
                    updated.body_history!=authored.body_history||
                    updated.sketches.size()!=authored.sketches.size())&&
                    !declared_placement_numeric_normalization)) {
            std::filesystem::create_directories(report.parent_path());
            std::ofstream diagnostic(report);diagnostic<<nlohmann::json{{"authored_definition_changes",
                annotated_contract_diff(
                    authored.serialized(),updated.serialized())}}.dump(2)<<'\n';
            throw std::runtime_error("Factory regeneration changed authored history, sides or Body ownership");
        }
        for(std::size_t i=0;!topology_migration&&i<authored.sketches.size();++i)
            if(format_migration?
                    !same_authored_sketch_definition(
                        authored.sketches[i],updated.sketches[i]):
                    authored.sketches[i].serialized()!=updated.sketches[i].serialized()) {
                auto diagnostic=report;
                diagnostic.replace_extension(".sketch-diff.json");
                std::filesystem::create_directories(diagnostic.parent_path());
                std::ofstream stream(diagnostic);
                stream<<nlohmann::json{{"sketch_index",i},
                    {"sketch_id",authored.sketches[i].id},
                    {"differences",nlohmann::json::diff(
                        nlohmann::json::parse(authored.sketches[i].serialized()),
                        nlohmann::json::parse(updated.sketches[i].serialized()))}}
                    .dump(2)<<'\n';
                throw std::runtime_error("Factory regeneration changed authored Sketch geometry or references");
            }
        std::filesystem::create_directories(output.parent_path());updated.save(output,calculated);
        std::vector<kernel::BodyResult> restored;const auto reopened=document::PartDocument::load(output,&restored);
        if(reopened.serialized()!=updated.serialized()||restored.size()!=calculated.size())
            throw std::runtime_error("Factory native readback changed definition or boundary count");
        for(std::size_t i=0;i<calculated.size();++i) {
            auto persisted=calculated[i];
            // Exact-request coverage is a disposable calculation proof. Native
            // reopen rebuilds it and compacts the corresponding document-level
            // narrow packet; branch geometry and durable bindings remain saved.
            // Match restore_final_body_cache, without excluding any durable data.
            if(i+1<calculated.size()&&!persisted.history_reference_coverage.empty()) {
                persisted.mesh.original_references={};
                persisted.incremental_history.reset();
            }
            if(document::serialize_body_result(restored[i])!=document::serialize_body_result(persisted)) {
                auto diagnostic=report;diagnostic.replace_extension(".native-diff.json");
                std::filesystem::create_directories(diagnostic.parent_path());
                std::ofstream stream(diagnostic);
                stream<<nlohmann::json{{"boundary",i},{"differences",nlohmann::json::diff(
                    document::serialize_body_result(persisted),document::serialize_body_result(restored[i]))}}.dump(2)<<'\n';
                throw std::runtime_error("Factory native readback lost geometry or side identities");
            }
        }
        if(exact_surface_upgrade) {
            workspace::Workspace repeated;
            repeated.add_part(reopened,restored,output);
            auto repeated_policy=policy;
            repeated_policy.publish_complete_history=true;
            static_cast<void>(workspace::regenerate_part(repeated,engine,id,repeated_policy));
            const auto* again=repeated.open_part(id);
            if(!again)throw std::runtime_error("Repeated factory regeneration lost the document");
            auto repeated_boundaries=workspace::calculate_part(
                engine,again->session.document(),nullptr,repeated_policy);
            for(auto& boundary:repeated_boundaries)engine.ensure_body_properties(boundary);
            const auto difference=format_migration_calculated_contract_error(
                verification_calculated,repeated_boundaries);
            if(!difference.empty())throw std::runtime_error(
                "Repeated exact-surface regeneration changed calculated contracts: "+difference);
            if(comparable_history(again->session.document().history)!=comparable_history(updated.history)||
                    again->session.document().body_history!=updated.body_history)
                throw std::runtime_error("Repeated exact-surface regeneration changed history or ownership");
        }
        nlohmann::json evidence={{"calculated_boundaries",calculated.size()},{"history_count",updated.history.size()},
            {"authored_history_unchanged",!topology_migration&&
                placement_frame_migrations.empty()},
            {"authored_history_preserved_after_declared_migration",
                !topology_migration},
            {"placement_frame_reparameterized",
                !placement_frame_migrations.empty()},
            {"placement_frame_migrations",placement_frame_migrations},
            {"authored_structure_unchanged",true},
            {"sketches_unchanged",!topology_migration},
            {"sketch_entity_id_sets_unchanged",true},
            {"topology_reference_migration",topology_migration},
            {"equivalent_oriented_plane_targets",equivalent_plane_targets},
            {"format_migration",format_migration},
            {"additive_format_extension",additive_format_extension},
            {"exact_surface_upgrade",exact_surface_upgrade},
            {"resolved_frame_roundoff_only",declared_placement_numeric_normalization},
            {"exact_surface_regeneration_repeatable",exact_surface_upgrade},
            {"format_migration_baseline",authored_history_format_baseline
                ?"recalculated-authored-history":"persisted-cache"},
            {"persisted_cache_contract_checked",
                (format_migration||exact_surface_upgrade)&&!authored_history_format_baseline},
            {"calculated_contracts_preserved",
                (format_migration||exact_surface_upgrade)&&calculated_contracts_preserved},
            {"native_readback_exact",true}};
        if(pattern_extension||additive_format_extension)
            evidence["additional_intermediate_reference_counts"]=pattern_added_references;
        if(additive_format_extension)
            evidence["source_omitted_material_prefixes"]=omitted_material_prefixes;
        if(topology_migration) {
            evidence["authored_definition_change_count"]=topology_changes.size();
            evidence["authored_definition_change_paths"]=nlohmann::json::array();
            for(const auto& change:topology_changes)
                evidence["authored_definition_change_paths"].push_back(
                    change.value("path",std::string{}));
            evidence["authored_reference_identities_unchanged"]=true;
            evidence["resolved_reference_state_improvements"]=
                std::ranges::count_if(topology_changes,
                    resolved_reference_state_improvement);
        }
        evidence["coordinate_reexpression"]=coordinate_factors;
        evidence["embedded_form_definitions_recalculated"]=embedded_forms;
        if(!calculated.empty()) {
            evidence["volume"]=calculated.back().volume;evidence["area"]=calculated.back().surface_area;
            evidence["physical_properties_current"]=calculated.back().physical_properties_current;
            evidence["errors"]=calculated.back().calculation_errors;
        }
        if(!cached.empty()){evidence["previous_volume"]=cached.back().volume;evidence["previous_area"]=cached.back().surface_area;}
        evidence["parameters"]=updated.serialized().value("user_parameter_values",nlohmann::json::object());
        std::filesystem::create_directories(report.parent_path());
        std::ofstream stream(report);stream<<evidence.dump(2)<<'\n';stream.close();
        if(!stream)throw std::runtime_error("Cannot write factory verification evidence");
        return 0;
    }
    const auto root=std::filesystem::current_path()/"config/templates";
    for(const auto* name:{"START_PART_mm.prtz","START_PART_in.prtz","START_SKELETON_mm.prtz","START_SKELETON_in.prtz"}) {
        const auto path=root/name;auto part=document::PartDocument::load(path);
        if(!part.history.empty()||!part.body_history.order().empty())throw std::runtime_error("Start template must have no modeling history");
        if(std::string_view(name).starts_with("START_PART_")&&part.manufacturing_tolerance.grade.empty())
            part.manufacturing_tolerance.grade="m";
        part.save(path);static_cast<void>(document::PartDocument::load(path));
    }
    for(const auto* name:{"START_ASSEMBLY_mm.asmz","START_ASSEMBLY_in.asmz"}) {
    const auto path=root/name;auto assembly=assembly::AssemblyDocument::load(path);
    if(!assembly.components.empty())throw std::runtime_error("Start Assembly must have no components");
    if(assembly.manufacturing_tolerance.grade.empty())assembly.manufacturing_tolerance.grade="m";
    assembly.save(path);static_cast<void>(assembly::AssemblyDocument::load(path));
    }
    if(argc==2&&std::string_view(argv[1])=="--all-factory") {
        kernel::OcctKernel engine;
        for(const auto& entry:std::filesystem::recursive_directory_iterator(root.parent_path())) {
            if(!entry.is_regular_file()||entry.path().parent_path()==root)continue;
            const auto extension=entry.path().extension();
            if(extension!=".prtz"&&extension!=".frmz"&&extension!=".tblz"&&extension!=".symz")continue;
            const auto part=document::PartDocument::load(entry.path());
            const auto authored=part.serialized();
            const auto calculated=engine.evaluate_history(part.kernel_operations());
            part.save(entry.path(),calculated);
            std::vector<kernel::BodyResult> restored;
            const auto reopened=document::PartDocument::load(entry.path(),&restored);
            if(reopened.serialized()!=authored||restored.size()!=calculated.size())
                throw std::runtime_error("Factory asset changed its authored definition or cache count: "+entry.path().string());
            for(std::size_t i=0;i<calculated.size();++i)
                if(document::serialize_body_result(restored[i])!=document::serialize_body_result(calculated[i]))
                    throw std::runtime_error("Factory asset lost calculated geometry or reference data: "+entry.path().string());
            std::cout<<entry.path().filename().string()<<": calculated, saved and reopened\n";
        }
    }
    std::cout<<"Native start templates rewritten and reopened with the current serializer\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
