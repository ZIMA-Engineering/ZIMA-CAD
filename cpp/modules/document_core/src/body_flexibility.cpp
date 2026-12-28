#include <zima/document/body_flexibility.hpp>
#include <zima/kernel/boolean_face_ancestry.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <zima/kernel/transition_edge_display.hpp>
#include <zima/document/helical_geometry.hpp>
#include <algorithm>
#include <zima/document/precision.hpp>
#include <zima/mechanisms/hose.hpp>
#include <map>
#include <set>
#include <tuple>
#include <numbers>

namespace zima::document {
namespace {
using Vec=kernel::Vec3;using Role=mechanisms::FlexibilityRole;
using Key=std::tuple<std::string,std::string,std::string>;
template<class R> Key key(const R& ref){return {ref.owner_id,ref.semantic_key,ref.instance_path};}
[[noreturn]] void fail(FlexibilityPreparationIssue issue,const std::string& id){throw FlexibilityPreparationError(issue,id);}
Vec sub(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec scale(Vec a,double b){return {a.x*b,a.y*b,a.z*b};}
double dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
double norm(Vec a){return std::hypot(a.x,a.y,a.z);}
Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
Vec unit(Vec a,const std::string& id){const double n=norm(a);if(!std::isfinite(n)||n<1e-10)fail(FlexibilityPreparationIssue::InvalidFrame,id);return scale(a,1/n);}
std::optional<mechanisms::CoilSectionField> coil_section_field(const PartDocument& doc,
        const BodyFlexibilityDefinition& authored,const mechanisms::FlexibilityDefinition& definition) {
    if(authored.kind!=mechanisms::FlexibilityKind::HelicalSpring||!authored.lower||!authored.upper||
            std::getenv("ZIMA_DISABLE_COIL_SECTION_PRESERVATION"))return {};
    const auto* body=doc.body_history.find(authored.body_id);
    if(!body||body->scale||body->derived_copy||body->link)return {};
    const HistoryContainer* coil{};
    for(const auto& region:authored.regions)if(region.role==Role::Deforming) {
        auto source=region.feature_id;
        if(region.face) {
            auto semantic=region.face->semantic_key;source=region.face->owner_id;
            while(const auto parent=kernel::boolean_face_parent(semantic)){source=parent->first;semantic=parent->second;}
        }
        const auto* feature=doc.find_container(source);
        if(!feature||feature->feature_kind!=FeatureKind::HelicalSweep||(coil&&coil!=feature))return {};
        coil=feature;
    }
    if(!coil)return {};
    auto feature=*coil;
    PartDocument::reframe_helical_sketches(feature);
    const auto guide=sketcher::Sketch::from_serialized(feature.helical.sketches[1]).evaluated_profile_sketch();
    if(std::ranges::count_if(guide.segments,[](const auto& line){return !line.construction;})!=1||
        std::ranges::any_of(guide.arcs,[](const auto& curve){return !curve.construction;})||
        std::ranges::any_of(guide.bsplines,[](const auto& curve){return !curve.construction;})||
        std::ranges::any_of(guide.elliptical_arcs,[](const auto& curve){return !curve.construction;}))return {};
    const auto path=helical_geometry::path(feature);
    if(path.contour||path.curves.size()!=1||std::abs(path.curves[0].start[0])>1e-10||
        std::abs(path.curves[0].end[0])>1e-10||path.curves[0].end[1]<=0)return {};
    const kernel::RigidTransform placement{kernel::inertia_frame(body->scope.rotation_degrees()),body->scope.translation()};
    const auto axis=definition.frame.inverse_direction(placement.direction(path.axis));
    if(norm(sub(axis,{1,0,0}))>1e-10)return {};
    const auto origin=definition.frame.inverse_point(placement.point(path.origin));
    const auto radial=definition.frame.inverse_direction(placement.direction(path.radial));
    return mechanisms::CoilSectionField{origin.x,path.curves[0].end[1],path.radius,
        path.left?-path.pitch:path.pitch,std::atan2(radial.z,radial.y),origin.y,origin.z,definition.length};
}
std::vector<mechanisms::CoilSectionWeight> coil_section_weights(
        const std::optional<mechanisms::CoilSectionField>& field,const mechanisms::FlexibilityDefinition& definition,
        const std::vector<mechanisms::FlexibilitySample>& samples) {
    if(!field)return {};
    std::vector<mechanisms::CoilSectionWeight> weights;weights.reserve(samples.size());
    for(const auto& sample:samples) {
        if(sample.role!=Role::Deforming){weights.emplace_back();continue;}
        const auto bound=field->bind(definition.frame.inverse_point(sample.point));
        if(!bound)return {};
        weights.push_back(*bound);
    }
    return weights;
}
bool derived_face(const kernel::FaceReference& candidate,const FlexibilityRegion& region) {
    auto owner=candidate.owner_id,semantic=candidate.semantic_key;
    for(unsigned depth=0;depth<64;++depth) {
        if(region.face?owner==region.face->owner_id&&semantic==region.face->semantic_key:owner==region.feature_id)return true;
        const auto parent=kernel::boolean_face_parent(semantic);if(!parent)return false;owner=parent->first;semantic=parent->second;
    }
    fail(FlexibilityPreparationIssue::AmbiguousRegion,candidate.owner_id);
}
bool generated_closure(const HistoryContainer* feature,const kernel::FaceReference& face) {
    // The native helical sweep's terminal disks close its selected side face.
    // Treat only the authored caps as closure patches, never an arbitrary
    // unselected face or an entire feature. Explicit face roles still win.
    if(feature&&feature->feature_kind==FeatureKind::HelicalSweep&&
        (face.semantic_key.starts_with("start:from:")||face.semantic_key.starts_with("end:from:")||
         face.semantic_key.starts_with("sweep:cap:")))return true;
    return feature&&(feature->combine_mode==CombineMode::Subtract||feature->feature_kind==FeatureKind::Fillet||
        feature->feature_kind==FeatureKind::Chamfer||feature->feature_kind==FeatureKind::Hole||feature->feature_kind==FeatureKind::Holes||
        feature->feature_kind==FeatureKind::DrillPoint||feature->feature_kind==FeatureKind::SurfaceTrim);
}
// Current Boolean vertex identities explicitly retain their incident face set.
// Read the length-delimited native tokens; names, coordinates and tessellation
// never decide which material region owns a newly created trim vertex.
std::vector<Key> vertex_supports(std::string_view input) {
    if(!input.starts_with("boolean:"))return {};
    const auto operation=input.find(':',8);
    if(operation==std::string_view::npos||!input.substr(operation).starts_with(":vertex:at:"))return {};
    input.remove_prefix(operation+std::string_view(":vertex:at:").size());
    const auto read=[](std::string_view& text,std::string_view& value) {
        const auto colon=text.find(':');if(colon==std::string_view::npos)return false;
        std::size_t length{};const auto [end,error]=std::from_chars(text.data(),text.data()+colon,length);
        if(error!=std::errc{}||end!=text.data()+colon)return false;
        text.remove_prefix(colon+1);if(length>text.size())return false;
        value=text.substr(0,length);text.remove_prefix(length);return true;
    };
    std::vector<Key> supports;
    while(!input.starts_with(":edges:")) {
        std::string_view token,owner,semantic,path;
        if(!read(input,token)||!read(token,owner)||!read(token,semantic)||!read(token,path)||!token.empty()||owner.empty()||semantic.empty())return {};
        supports.emplace_back(owner,semantic,path);
    }
    return supports;
}
}
bool flexibility_reference_source_available(const PartDocument& doc,const std::string& owner) {
    if(const auto* body=doc.body_owner_for_object(owner);body&&
            (body->suppressed||!body->scope.placement.reference_valid))return false;
    for(const auto& feature:doc.history)if(owner==feature.id||owner==feature.feature_id||owner==feature.container_origin.id)
        return !feature.suppressed&&feature.placement.reference_valid;
    const auto visit=[&](const auto& self,const ConstructionObject& object,bool parent_valid)->std::optional<bool> {
        const bool valid=parent_valid&&!object.suppressed&&object.reference_valid;
        if(owner==object.id||owner==object.entity_id||owner==object.container_origin.id)return valid;
        for(const auto& child:object.curve_points)if(const auto found=self(self,child,valid))return found;
        return {};
    };
    for(const auto& object:doc.constructions)if(const auto found=visit(visit,object,true))return *found;
    return true; // Exact reference lookup still rejects absent/unknown identities.
}
namespace {
kernel::BodySnapshot flexible_body(const DocumentSession& session,const BodyFlexibilityDefinition& authored) {
    const auto& doc=session.document();
    const auto* body=doc.body_history.find(authored.body_id);
    if(!body||body->suppressed||!body->scope.placement.reference_valid||body->kind()!=BodyKind::Material||session.calculated_boundaries().empty())fail(FlexibilityPreparationIssue::MissingBody,authored.body_id);
    const auto& final=session.calculated_boundaries().back();const auto output=final.body_outputs.find(authored.body_id);
    if(output==final.body_outputs.end())fail(FlexibilityPreparationIssue::MissingBody,authored.body_id);
    return output->second;
}
struct ResolvedFlexibilityFrame {
    mechanisms::FlexibilityDefinition definition;
    Vec moving;
};
kernel::Sweep3DRequest hose_request(const PartDocument& doc,const std::string& id) {
    auto operations=doc.kernel_operations(true,true);
    auto it=std::ranges::find(operations,id,&kernel::HistoryOperation::owner_id);
    if(it==operations.end()||it->suppressed||!it->input_error.empty()||!flexibility_reference_source_available(doc,id))
        fail(FlexibilityPreparationIssue::MissingReference,id);
    auto* sweep=std::get_if<kernel::Sweep3DRequest>(&it->primitive);
    const auto* feature=doc.find_container(id);
    if(!feature||(feature->feature_kind!=FeatureKind::Sweep3D&&feature->feature_kind!=FeatureKind::Sweep2D)||
       !sweep||!sweep->make_solid||sweep->path_segments.empty()||sweep->path_point_ids.size()<2)
        fail(FlexibilityPreparationIssue::InvalidFrame,id);
    return std::move(*sweep);
}
ResolvedFlexibilityFrame hose_frame(const PartDocument& doc,const BodyFlexibilityDefinition& authored) {
    if(authored.regions.size()!=1)fail(FlexibilityPreparationIssue::MissingFeature,authored.id);
    const auto& id=authored.regions.front().feature_id;
    const auto* body=doc.body_history.owner(id);
    if(!body||body->scope.id!=authored.body_id||body->scale||body->derived_copy||body->link)
        fail(FlexibilityPreparationIssue::MissingBody,id);
    auto request=hose_request(doc,id);
    if(authored.fixed_point.semantic_key!="hose:"+request.path_point_ids.front()||
       authored.moving_point.semantic_key!="hose:"+request.path_point_ids.back())
        fail(FlexibilityPreparationIssue::MissingReference,id);
    const kernel::RigidTransform placement{kernel::inertia_frame(body->scope.rotation_degrees()),body->scope.translation()};
    auto path=std::make_shared<mechanisms::HosePath>();
    path->radius=authored.minimum_bend_radius;path->bias=authored.bow_bias;
    path->spans=std::move(request.path_segments);
    for(auto& s:path->spans) {
        s.start=placement.point(s.start);s.end=placement.point(s.end);
        if(s.arc_midpoint)s.arc_midpoint=placement.point(*s.arc_midpoint);
        for(auto& p:s.bezier_control_points)p=placement.point(p);
        for(auto& piece:s.bezier_spans)for(auto& p:piece)p=placement.point(p);
    }
    const auto& feature=*doc.find_container(id);
    if(feature.feature_kind==FeatureKind::Sweep3D) {
        const auto& curve=feature.sweep3d.path;
        if(curve.curve_points.size()<2)fail(FlexibilityPreparationIssue::MissingReference,id);
        const auto locked=[](const auto& p){return p.curve_tangent_enabled&&p.curve_tangent!=Curve3DTangentMode::Automatic;};
        path->lock_first_grip=locked(curve.curve_points[1]);
        path->lock_start=locked(curve.curve_points[curve.curve_points.size()-2])||
            (curve.curve_type==Curve3DType::Arc&&curve.curve_points.size()==2);
        path->lock_end=locked(curve.curve_points.back());
    }
    const auto& last=path->spans.back();
    const double tol=precision_value(doc.document_precision,"linear_tolerance",.001);
    const auto chord=sub(last.end,last.start);
    const auto distance=norm(chord);
    if(!(tol>0)||distance<=tol||norm(sub(last.end,path->spans.front().start))<=tol)
        fail(FlexibilityPreparationIssue::InvalidFrame,id);
    const auto x=unit(chord,id);
    auto z=authored.last_frame.direction({0,0,1});
    if(norm(cross(z,x))<1e-8)z=std::abs(x.z)<.9?Vec{0,0,1}:Vec{0,1,0};
    const auto y=unit(cross(z,x),id);z=cross(x,y);
    mechanisms::FlexibilityDefinition result{authored.kind,{{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},last.start},
        distance,authored.lower,authored.upper};
    const auto slack=std::max(0.,mechanisms::hose_span_length(last,tol)-distance);
    path->taut_travel=slack;
    result.upper=std::min(result.upper.value_or(slack),slack);
    result.linear_tolerance=tol;result.hose=std::move(path);
    return {result,last.end};
}
ResolvedFlexibilityFrame resolve_frame(const DocumentSession& session,const BodyFlexibilityDefinition& authored) {
    const auto& doc=session.document();const auto nominal=flexible_body(session,authored);
    if(authored.kind==mechanisms::FlexibilityKind::Hose)return hose_frame(doc,authored);
    const auto& final=session.calculated_boundaries().back();
    const auto origin=doc.origin_viewer_mesh().original_references;
    const auto body_origins=doc.body_origin_reference_geometry();
    const auto history_origins=doc.history_origin_reference_geometry_before({});
    const auto constructions=doc.construction_viewer_mesh().original_references;
    const std::array sources{&nominal->mesh.original_references,&final.mesh.original_references,&origin,&body_origins,&history_origins,&constructions};
    const auto point=[&](const kernel::VertexReference& ref) {
        if(!ref.instance_path.empty()||!flexibility_reference_source_available(doc,ref.owner_id))fail(FlexibilityPreparationIssue::MissingReference,ref.owner_id);
        std::optional<Vec> found;
        for(const auto* source:sources) {
            for(const auto& p:source->points)if(p.reference==ref) {
                if(found&&norm(sub(*found,p.position))>1e-8)fail(FlexibilityPreparationIssue::MissingReference,ref.owner_id);found=p.position;
            }
            if(!found)if(const auto midpoint=kernel::find_edge_midpoint(*source,ref))found=midpoint->position;
        }
        if(!found)fail(FlexibilityPreparationIssue::MissingReference,ref.owner_id);return *found;
    };
    const auto fixed=point(authored.fixed_point),moving=point(authored.moving_point);
    if(authored.kind==mechanisms::FlexibilityKind::SpiralSpring) {
        const HistoryContainer* coil=nullptr;
        for(const auto& region:authored.regions)if(region.role==Role::Deforming) {
            const auto* feature=doc.find_container(region.feature_id);
            if(!feature||feature->feature_kind!=FeatureKind::HelicalSweep||!feature->helical.spiral||
                    feature->helical.curve_only||(coil&&coil!=feature))
                fail(FlexibilityPreparationIssue::InvalidFrame,region.feature_id);
            if(!feature->helical.reference_valid||!flexibility_reference_source_available(doc,feature->id))
                fail(FlexibilityPreparationIssue::MissingReference,region.feature_id);
            coil=feature;
        }
        if(!coil)fail(FlexibilityPreparationIssue::MissingFeature,authored.id);
        const auto path=helical_geometry::path(*coil,false);
        const double inner=path.radius,outer=inner+path.pitch*coil->helical.spiral->turns;
        for(const auto* source:sources)for(const auto& axis:source->axes) {
            if(axis.reference.owner_id!=coil->id||!axis.reference.instance_path.empty()||
                !axis.reference.semantic_key.starts_with("helical:rotation-axis:"))continue;
            const auto z=unit(axis.direction,coil->id);
            const auto center=sub(axis.point,scale(z,dot(sub(axis.point,fixed),z)));
            const auto x=unit(sub(fixed,center),authored.id),y=cross(z,x);
            const kernel::RigidTransform frame{{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},center};
            const auto local=frame.inverse_point(moving);
            const double rf=norm(sub(fixed,center)),rm=std::hypot(local.x,local.y);
            const bool inside=rf<rm;
            if(std::min(rf,rm)>inner+1e-7||std::max(rf,rm)<outer-1e-7)
                fail(FlexibilityPreparationIssue::InvalidFrame,authored.id);
            mechanisms::SpiralMotion spiral{inside?inner:outer,inside?outer:inner,local};
            return {{authored.kind,frame,norm(sub(moving,fixed)),authored.lower,authored.upper,spiral},moving};
        }
        fail(FlexibilityPreparationIssue::MissingReference,coil->id);
    }
    auto x=unit(sub(moving,fixed),authored.id);
    double length=norm(sub(moving,fixed));
    if(authored.kind==mechanisms::FlexibilityKind::HelicalSpring) {
        std::optional<Vec> normal;
        std::set<std::string> visited;
        for(const auto& region:authored.regions) {
            if(region.role!=Role::Deforming||!visited.insert(region.feature_id).second)continue;
            const auto* feature=doc.find_container(region.feature_id);
            if(!feature||feature->feature_kind!=FeatureKind::HelicalSweep)continue;
            if(feature->helical.spiral)fail(FlexibilityPreparationIssue::InvalidFrame,feature->id);
            if(!feature->helical.reference_valid||!flexibility_reference_source_available(doc,feature->id))
                fail(FlexibilityPreparationIssue::MissingReference,feature->id);
            // This exact axis was authored from the first (base-circle) Sketch
            // and transformed with the Body. Never infer it from end-wire
            // points, a fitted display mesh or an unrelated first history row.
            bool found=false;
            for(const auto* source:sources)for(const auto& axis:source->axes) {
                if(axis.reference.owner_id!=feature->id||!axis.reference.instance_path.empty()||
                    !axis.reference.semantic_key.starts_with("helical:rotation-axis:"))continue;
                auto direction=unit(axis.direction,feature->id);
                if(dot(direction,sub(moving,fixed))<0)direction=scale(direction,-1);
                if(normal&&norm(sub(*normal,direction))>1e-10)
                    fail(FlexibilityPreparationIssue::InvalidFrame,feature->id);
                normal=direction;found=true;
            }
            if(!found)fail(FlexibilityPreparationIssue::MissingReference,feature->id);
        }
        if(normal) {
            x=*normal;length=dot(sub(moving,fixed),x);
            if(!std::isfinite(length)||length<=1e-9)fail(FlexibilityPreparationIssue::InvalidFrame,authored.id);
        }
    }
    Vec z=authored.last_frame.direction({0,0,1});
    if(authored.bend_plane) {
        if(!authored.bend_plane->instance_path.empty()||!flexibility_reference_source_available(doc,authored.bend_plane->owner_id))
            fail(FlexibilityPreparationIssue::MissingReference,authored.bend_plane->owner_id);
        std::optional<Vec> normal;
        for(const auto* source:sources)for(const auto& ref:source->triangle_references)if(ref==*authored.bend_plane) {
            const auto& plane=ref.contour_surface?ref.contour_surface:ref.surface;
            if(!plane||plane->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
            auto n=unit(plane->axis,ref.owner_id);if(plane->reversed)n=scale(n,-1);
            if(normal&&norm(sub(*normal,n))>1e-10)fail(FlexibilityPreparationIssue::MissingReference,ref.owner_id);normal=n;
        }
        if(!normal)fail(FlexibilityPreparationIssue::MissingReference,authored.bend_plane->owner_id);z=*normal;
        if(std::abs(dot(x,z))>1e-10)fail(FlexibilityPreparationIssue::InvalidFrame,authored.id);
    }else if(norm(cross(z,x))<1e-10)z=std::abs(x.z)<.9?Vec{0,0,1}:Vec{0,1,0};
    const auto y=unit(cross(z,x),authored.id);z=cross(x,y);
    return {{authored.kind,{{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},fixed},length,authored.lower,authored.upper},moving};
}
}
void bind_hose_sweep(const PartDocument& doc,BodyFlexibilityDefinition& d,const std::string& id) {
    const auto request=hose_request(doc,id);
    d.fixed_point={id,"hose:"+request.path_point_ids.front(),{}};
    d.moving_point={id,"hose:"+request.path_point_ids.back(),{}};
    d.regions={{id,{},Role::Deforming}};
    d.bend_plane.reset();d.kind=mechanisms::FlexibilityKind::Hose;
}
mechanisms::FlexibilityDefinition resolve_body_flexibility_frame(const DocumentSession& session,const BodyFlexibilityDefinition& authored) {
    return resolve_frame(session,authored).definition;
}
PreparedBodyFlexibility::PreparedBodyFlexibility(const DocumentSession& session,const BodyFlexibilityDefinition& authored)
    :PreparedBodyFlexibility(session,authored,std::max({90.,std::abs(authored.lower.value_or(0)),std::abs(authored.upper.value_or(0))})) {}
PreparedBodyFlexibility::PreparedBodyFlexibility(const DocumentSession& session,const BodyFlexibilityDefinition& authored,double preview_angle)
    :session_(&session),document_(&session.document()),generation_(session.data_generation()),authored_(authored),preview_angle_(preview_angle) {
    const auto& doc=session.document();nominal_=flexible_body(session,authored);
    if(nominal_->invalid_imported_geometry||!nominal_->calculation_errors.empty()||nominal_->mesh.triangles.empty())fail(FlexibilityPreparationIssue::InvalidGeometry,authored.body_id);
    for(const auto& region:authored.regions) {
        const auto* feature=doc.find_container(region.feature_id);const auto* owner=doc.body_history.owner(region.feature_id);
        if(!feature||feature->suppressed||!feature->placement.reference_valid||!owner||owner->scope.id!=authored.body_id)fail(FlexibilityPreparationIssue::MissingFeature,region.feature_id);
    }
    const auto resolved_frame=resolve_frame(session,authored);
    const auto& definition=resolved_frame.definition;
    const auto length=definition.length;
    if(authored.kind==mechanisms::FlexibilityKind::HelicalSpring)
        moving_offset_=sub(resolved_frame.moving,definition.frame.point({length,0,0}));
    auto resolved=authored;resolved.last_frame=definition.frame;resolved.nominal_length=definition.length;validate_flexibility_definitions({resolved});
    const auto& mesh=nominal_->mesh;
    if(mesh.triangles.size()!=mesh.triangle_references.size()*3)fail(FlexibilityPreparationIssue::InvalidGeometry,authored.body_id);
    // Restore Shape publishes its own face, edge and point identities. Resolve
    // the authored spiral region through that explicit parent only. A straight
    // blank has no active spiral and must not inherit its winding motion.
    const auto restored_parent=[&](const auto& reference) {
        if(definition.spiral)if(auto parent=kernel::solid_state_parent(reference.semantic_key)) {
            const auto* state=doc.find_container(reference.owner_id);
            if(state&&state->feature_kind==FeatureKind::RestoreShape)return parent;
        }
        return std::optional<std::pair<std::string,std::string>>{};
    };
    const auto region_owner=[&](const auto& reference,const std::string& id) {
        if(reference.owner_id==id)return true;
        const auto parent=restored_parent(reference);
        return parent&&parent->first==id;
    };
    struct Face {kernel::FaceReference reference;std::optional<Role> role;std::set<std::size_t> neighbors;};
    std::vector<Face> faces;std::map<Key,std::size_t> face_index;std::vector<std::size_t> triangles;
    std::vector<bool> used(authored.regions.size());
    for(const auto& ref:mesh.triangle_references) {
        auto [it,inserted]=face_index.emplace(key(ref),faces.size());triangles.push_back(it->second);if(!inserted)continue;
        if(!ref.valid()||!ref.instance_path.empty())fail(FlexibilityPreparationIssue::AmbiguousRegion,ref.owner_id);
        if(definition.hose&&!derived_face(ref,authored.regions.front()))
            fail(FlexibilityPreparationIssue::AmbiguousRegion,ref.owner_id);
        Face face{ref};bool explicit_face=false;
        for(std::size_t i=0;i<authored.regions.size();++i) {
            const auto& region=authored.regions[i];
            if(!derived_face(ref,region)) {
                const auto parent=restored_parent(ref);
                if(!parent||!derived_face({parent->first,parent->second,ref.instance_path},region))continue;
            }
            used[i]=true;
            if(explicit_face&&!region.face)continue;
            if(region.face&&!explicit_face){face.role.reset();explicit_face=true;}
            if(face.role&&*face.role!=region.role)fail(FlexibilityPreparationIssue::AmbiguousRegion,ref.owner_id);face.role=region.role;
        }
        if(!face.role&&!generated_closure(doc.find_container(ref.owner_id),ref))face.role=Role::Fixed;
        faces.push_back(std::move(face));
    }
    for(std::size_t i=0;i<used.size();++i)if(!used[i])fail(FlexibilityPreparationIssue::MissingReference,authored.regions[i].feature_id);
    for(const auto& edge:mesh.edges) {
        std::vector<std::size_t> adjacent;
        for(const auto& ref:edge.edge_treatment_side_references)if(const auto it=face_index.find(key(ref));it!=face_index.end())adjacent.push_back(it->second);
        for(auto a:adjacent)for(auto b:adjacent)if(a!=b)faces[a].neighbors.insert(b);
    }
    // A closure patch inherits a role only when its complete native boundary
    // reaches exactly one role. Mixed/absent ancestry requires an explicit repair.
    std::vector<bool> visited(faces.size());
    for(std::size_t seed=0;seed<faces.size();++seed)if(!faces[seed].role&&!visited[seed]) {
        std::vector<std::size_t> group{seed};visited[seed]=true;std::set<Role> boundary;
        for(std::size_t at=0;at<group.size();++at)for(auto other:faces[group[at]].neighbors) {
            if(faces[other].role)boundary.insert(*faces[other].role);
            else if(!visited[other]){visited[other]=true;group.push_back(other);}
        }
        if(boundary.size()!=1)fail(FlexibilityPreparationIssue::AmbiguousRegion,faces[seed].reference.owner_id);
        for(auto face:group)faces[face].role=*boundary.begin();
    }
    std::map<Key,std::set<Role>> support_roles;
    for(const auto& face:faces) {
        auto reference=face.reference;
        for(unsigned depth=0;depth<64;++depth) {
            support_roles[key(reference)].insert(*face.role);
            const auto parent=kernel::boolean_face_parent(reference.semantic_key);if(!parent)break;
            reference.owner_id=parent->first;reference.semantic_key=parent->second;
        }
    }
    const auto section_field=coil_section_field(doc,authored,definition);
    std::string oblique_interface;
    const auto interface=[&](Role a,Role b,Vec p,const std::string& id) {
        if(a==b)return;
        if(a!=Role::Deforming&&b!=Role::Deforming)fail(FlexibilityPreparationIssue::IncompatibleInterface,id);
        const auto rigid=a==Role::Deforming?b:a;const double station=definition.frame.inverse_point(p).x;
        if(definition.spiral) {
            const auto local=definition.frame.inverse_point(p);
            const auto& spiral=*definition.spiral;
            const double weight=(std::hypot(local.x,local.y)-spiral.fixed_radius)/(spiral.moving_radius-spiral.fixed_radius);
            if(rigid==Role::Fixed?weight<=1e-9:weight>=1-1e-9)return;
            fail(FlexibilityPreparationIssue::IncompatibleInterface,id);
        }
        if(std::abs(station-(rigid==Role::Fixed?0:length))<=1e-8)return;
        // A continued wire joins at the helix's oblique terminal profile.
        // Certify its authored plane; display facets never define this plane.
        // The entire rational boundary lies in it when all exact poles do.
        if(section_field) {
            const auto& f=*section_field;const double q=rigid==Role::Fixed?0:f.height;
            const double x=f.start+q,angle=f.phase+2*std::numbers::pi*q/f.pitch;
            const Vec center{x,f.center_y+f.radius*std::cos(angle),f.center_z+f.radius*std::sin(angle)};
            const Vec tangent=unit({1,-f.radius*2*std::numbers::pi/f.pitch*std::sin(angle),
                f.radius*2*std::numbers::pi/f.pitch*std::cos(angle)},id);
            if(std::abs(x-(rigid==Role::Fixed?0:length))<=1e-8&&
                    std::abs(dot(sub(definition.frame.inverse_point(p),center),tangent))<=1e-8) {
                oblique_interface=id;return;
            }
        }
        fail(FlexibilityPreparationIssue::IncompatibleInterface,id);
    };
    std::vector<std::optional<Role>> vertex_roles(mesh.vertices.size());
    for(std::size_t i=0;i<triangles.size();++i) {
        const auto role=*faces[triangles[i]].role;face_roles_.push_back(role);
        for(int k=0;k<3;++k) {
            const auto index=mesh.triangles[3*i+k];if(index>=mesh.vertices.size())fail(FlexibilityPreparationIssue::InvalidGeometry,authored.body_id);
            auto& previous=vertex_roles[index];if(previous)interface(*previous,role,mesh.vertices[index],faces[triangles[i]].reference.owner_id);
            if(!previous||role==Role::Deforming)previous=role;
        }
    }
    std::vector<mechanisms::FlexibilitySample> samples;samples.reserve(mesh.vertices.size());
    for(std::size_t i=0;i<mesh.vertices.size();++i)samples.push_back({mesh.vertices[i],{1,0,0},vertex_roles[i].value_or(Role::Fixed)});
    std::map<Key,std::set<Role>> endpoint_roles;
    std::vector<Role> edge_roles,point_roles;
    for(const auto& edge:mesh.edges) {
        std::set<Role> roles;
        for(const auto& ref:edge.edge_treatment_side_references)if(const auto it=face_index.find(key(ref));it!=face_index.end())roles.insert(*faces[it->second].role);
        if(roles.empty())for(const auto& region:authored.regions)if(!region.face&&region_owner(edge.reference,region.feature_id))roles.insert(region.role);
        if(roles.size()>1) {
            // Exact curve poles prove interface planarity for the complete edge;
            // two endpoints suffice only for the established native line packet.
            const auto& proof=edge.exact_spline?edge.exact_spline->poles:edge.points;
            if(!edge.exact_spline&&edge.points.size()!=2)fail(FlexibilityPreparationIssue::IncompatibleInterface,edge.reference.owner_id);
            for(auto a:roles)for(auto b:roles)for(auto p:proof)interface(a,b,p,edge.reference.owner_id);
        }
        const auto role=roles.contains(Role::Deforming)?Role::Deforming:roles.empty()?Role::Fixed:*roles.begin();
        edge_roles.push_back(role);
        for(const auto& endpoint:edge.edge_treatment_endpoint_references)endpoint_roles[key(endpoint)].insert(role);
        edge_offsets_.push_back(samples.size());for(auto p:edge.points)samples.push_back({p,{1,0,0},role});
    }
    for(const auto& p:mesh.points) {
        std::set<Role> roles;
        if(const auto found=endpoint_roles.find(key(p.reference));found!=endpoint_roles.end())roles=found->second;
        // A closed circular rim has one native seam vertex, so the ordinary
        // two-distinct-endpoints packet does not contain it. Its authored
        // source-curve identity nevertheless identifies the incident swept
        // face exactly, including Boolean descendants in support_roles.
        if(roles.empty())if(const auto* feature=doc.find_container(p.reference.owner_id);
                feature&&feature->feature_kind==FeatureKind::HelicalSweep) {
            for(const std::string_view prefix:{"seam:start:generated:","seam:end:generated:"})
                if(p.reference.semantic_key.starts_with(prefix)) {
                    const Key support{p.reference.owner_id,"generated:"+p.reference.semantic_key.substr(prefix.size()),p.reference.instance_path};
                    if(const auto found=support_roles.find(support);found!=support_roles.end())roles=found->second;
                }
            if(p.reference.semantic_key.starts_with("helical:axis-point:")||p.reference.semantic_key.starts_with("sweep:path-point:")) {
                // Authored axis/path handles belong to the helical definition,
                // not to a material rim. Follow its deforming side selection.
                for(const auto& region:authored.regions)if(region.feature_id==feature->id&&region.role==Role::Deforming)
                    roles.insert(Role::Deforming);
            }
        }
        for(const auto& support:vertex_supports(p.reference.semantic_key)) {
            const auto found=support_roles.find(support);
            if(found!=support_roles.end())roles.insert(found->second.begin(),found->second.end());
            else {
                // Joining successive wire sweeps consumes their internal cap.
                // A surviving native vertex still records that exact support.
                // Its explicit authored region remains authoritative even when
                // the cap no longer contributes any displayed triangle.
                const kernel::FaceReference reference{std::get<0>(support),std::get<1>(support),std::get<2>(support)};
                std::optional<Role> role;bool explicit_face=false;
                for(const auto& region:authored.regions)if(derived_face(reference,region)) {
                    if(explicit_face&&!region.face)continue;
                    if(region.face&&!explicit_face){role.reset();explicit_face=true;}
                    if(role&&*role!=region.role)fail(FlexibilityPreparationIssue::AmbiguousRegion,p.reference.owner_id);
                    role=region.role;
                }
                if(!role)fail(FlexibilityPreparationIssue::AmbiguousRegion,p.reference.owner_id);
                roles.insert(*role);
            }
        }
        if(roles.empty())for(const auto& r:authored.regions)if(!r.face&&region_owner(p.reference,r.feature_id))roles.insert(r.role);
        for(auto a:roles)for(auto b:roles)interface(a,b,p.position,p.reference.owner_id);
        const auto role=roles.contains(Role::Deforming)?Role::Deforming:roles.empty()?Role::Fixed:*roles.begin();
        point_roles.push_back(role);
        point_offsets_.push_back(samples.size());samples.push_back({p.position,{1,0,0},role});
    }
    // Validate the actual authored interval before allocating derived display
    // subdivisions. In particular, a folding leaf cannot request a huge mesh.
    auto sections=coil_section_weights(section_field,definition,samples);
    if(!definition.hose)motion_=std::make_unique<mechanisms::PreparedFlexibility>(definition,std::move(samples),std::move(sections));
    display_=mesh;
    if(!oblique_interface.empty()&&!motion_->preserves_coil_sections())
        fail(FlexibilityPreparationIssue::IncompatibleInterface,oblique_interface);
    if(definition.hose||authored.kind==mechanisms::FlexibilityKind::LeafSpring) {
        double transverse=0;
        for(std::size_t i=0;i<mesh.vertices.size();++i)if(vertex_roles[i]==Role::Deforming)
            transverse=std::max(transverse,std::abs(definition.frame.inverse_point(mesh.vertices[i]).y));
        // Along an affine source triangle/segment the circular section map's
        // second derivative is bounded by k + k^2 |y| + 2 k |dy/dx|.
        // Clipping at common axial stations bounds the first two terms; split
        // across the transverse span too to bound the mixed term below.
        constexpr double tolerance=.02; // mm, disposable display geometry only
        const double k=preview_angle_*std::numbers::pi/180/length;
        const double station_step=definition.hose?length/32:std::sqrt(4*tolerance/(k+k*k*transverse));
        const double transverse_step=definition.hose?std::numeric_limits<double>::infinity():std::sqrt(tolerance/std::max(k,1e-12));
        const auto append=[&](Vec p,Role role) {
            if(display_.vertices.size()>=2'000'000)fail(FlexibilityPreparationIssue::InvalidGeometry,authored.id);
            const auto index=static_cast<std::uint32_t>(display_.vertices.size());display_.vertices.push_back(p);vertex_roles.push_back(role);return index;
        };
        const auto midpoint=[&](std::uint32_t a,std::uint32_t b,Role role) {
            const auto p=display_.vertices[a],q=display_.vertices[b];return append({(p.x+q.x)/2,(p.y+q.y)/2,(p.z+q.z)/2},role);
        };
        const auto split_edge=[&](Vec a,Vec b) {
            a=definition.frame.inverse_point(a);b=definition.frame.inverse_point(b);
            return std::abs(a.x-b.x)>station_step||
                (std::abs(a.x-b.x)>1e-12&&std::abs(a.y-b.y)>transverse_step);
        };
        display_.triangles.clear();display_.triangle_references.clear();face_roles_.clear();
        struct Triangle {std::uint32_t a,b,c;};std::vector<Triangle> pending;
        for(std::size_t t=0;t<triangles.size();++t) {
            const auto role=*faces[triangles[t]].role;const auto& reference=mesh.triangle_references[t];
            pending.push_back({mesh.triangles[3*t],mesh.triangles[3*t+1],mesh.triangles[3*t+2]});
            while(!pending.empty()) {
                const auto [a,b,c]=pending.back();pending.pop_back();
                if(role==Role::Deforming) {
                    // Bisect the longest offending edge. Shared vertices use
                    // the same analytic map; no independently moved triangles.
                    const std::array pairs{std::pair{a,b},std::pair{b,c},std::pair{c,a}};
                    int selected=-1;double longest=0;
                    for(int i=0;i<3;++i) {
                        const auto p=display_.vertices[pairs[i].first],q=display_.vertices[pairs[i].second];
                        if(split_edge(p,q))if(const double distance=norm(sub(p,q));distance>longest){longest=distance;selected=i;}
                    }
                    if(selected>=0) {
                        const auto m=midpoint(pairs[selected].first,pairs[selected].second,role);
                        if(selected==0){pending.push_back({a,m,c});pending.push_back({m,b,c});}
                        else if(selected==1){pending.push_back({b,m,a});pending.push_back({m,c,a});}
                        else {pending.push_back({c,m,b});pending.push_back({m,a,b});}
                        continue;
                    }
                }
                display_.triangles.insert(display_.triangles.end(),{a,b,c});display_.triangle_references.push_back(reference);face_roles_.push_back(role);
            }
        }
        for(std::size_t i=0;i<display_.edges.size();++i)if(edge_roles[i]==Role::Deforming) {
            auto& points=display_.edges[i].points;std::vector<Vec> refined;
            for(std::size_t j=0;j<points.size();++j) {
                if(j) {
                    const auto a=definition.frame.inverse_point(points[j-1]),b=definition.frame.inverse_point(points[j]);
                    const auto count=std::ceil(std::max(std::abs(a.x-b.x)/station_step,std::abs(a.x-b.x)>1e-12?std::abs(a.y-b.y)/transverse_step:1.));
                    if(!std::isfinite(count)||count>2'000'000)fail(FlexibilityPreparationIssue::InvalidGeometry,authored.id);
                    for(std::size_t at=1;at<static_cast<std::size_t>(count);++at) {
                        const double ratio=at/count;const auto p=points[j-1],q=points[j];
                        refined.push_back({std::lerp(p.x,q.x,ratio),std::lerp(p.y,q.y,ratio),std::lerp(p.z,q.z,ratio)});
                    }
                }
                refined.push_back(points[j]);
            }
            points=std::move(refined);
        }
        samples.clear();samples.reserve(display_.vertices.size());edge_offsets_.clear();point_offsets_.clear();
        for(std::size_t i=0;i<display_.vertices.size();++i)samples.push_back({display_.vertices[i],{1,0,0},vertex_roles[i].value_or(Role::Fixed)});
        for(std::size_t i=0;i<display_.edges.size();++i) {
            edge_offsets_.push_back(samples.size());for(auto p:display_.edges[i].points)samples.push_back({p,{1,0,0},edge_roles[i]});
        }
        for(std::size_t i=0;i<display_.points.size();++i) {point_offsets_.push_back(samples.size());samples.push_back({display_.points[i].position,{1,0,0},point_roles[i]});}
        motion_=std::make_unique<mechanisms::PreparedFlexibility>(definition,std::move(samples));
    }
    display_.original_references={};display_.axes.clear();display_.dimensions.clear();display_.constraint_markers.clear();display_.annotation_frames.clear();
    // Keep the ordinary View's material-edge presentation. Native seam and
    // transition topology remains in nominal_; a displaced display must not
    // acquire extra lines or lose its coordinate-buffer mapping at publication.
    std::vector<kernel::ViewerEdge> visible_edges;std::vector<std::size_t> visible_offsets;
    visible_edges.reserve(display_.edges.size());visible_offsets.reserve(edge_offsets_.size());
    for(std::size_t i=0;i<display_.edges.size();++i) {
        auto& edge=display_.edges[i];if(kernel::opposite_feature_side_faces(edge))edge.parameter_seam=false;
        // Authored route/axis annotations are nominal modeling references.
        // Manual motion suspends them alongside original_references/axes;
        // they must not enter the material-only deformation buffer. Keep the
        // complete native packet in nominal_ for restoration and exact picks.
        if(edge.overlay||edge.annotation||edge.parameter_seam||kernel::smooth_transition_junction(edge))continue;
        visible_edges.push_back(std::move(edge));visible_offsets.push_back(edge_offsets_[i]);
    }
    display_.edges=std::move(visible_edges);edge_offsets_=std::move(visible_offsets);
    for(auto& face:display_.triangle_references){face.surface.reset();face.exact_surface.reset();face.contour_surface.reset();}
    // Leaf refinement repeats the complete same face record at every triangle.
    // Share those immutable records once, preserving all semantic metadata;
    // pointer frames change coordinates only and never need expanded tags.
    display_.triangle_references.compact();
    for(auto& edge:display_.edges){edge.exact_spline.reset();edge.measured_length.reset();edge.edge_treatment_side_directions.clear();}
}
bool PreparedBodyFlexibility::source_current() const {return document_==&session_->document()&&generation_==session_->data_generation();}
mechanisms::FlexibilityResult PreparedBodyFlexibility::move_to(double value) {
    if(!source_current())return {false,false,coordinate()};
    double clamped=value;if(authored_.lower)clamped=std::max(clamped,*authored_.lower);if(authored_.upper)clamped=std::min(clamped,*authored_.upper);
    if(std::isfinite(clamped)&&authored_.kind==mechanisms::FlexibilityKind::LeafSpring&&std::abs(clamped)>preview_angle_) {
        // An unbounded control grows a reusable preview budget only when it
        // actually leaves the prepared interval; regular pointer frames reuse it.
        const auto previous=coordinate();const auto trial=motion_->move_to(value);
        if(!trial.valid)return trial;
        static_cast<void>(motion_->move_to(previous));
        try {
            PreparedBodyFlexibility candidate(*session_,authored_,std::max(2*preview_angle_,std::abs(clamped)));
            const auto result=candidate.move_to(value);if(!result.valid)return {false,false,coordinate()};
            *this=std::move(candidate);return result;
        }catch(const std::exception&){return {false,false,coordinate()};}
    }
    const auto result=motion_->move_to(value);if(!result.valid)return result;
    publish_samples();
    return result;
}
mechanisms::FlexibilityResult PreparedBodyFlexibility::move_ends(const kernel::RigidTransform& first,const kernel::RigidTransform& last,mechanisms::HoseRoll* roll) {
    if(!source_current())return {false,false,coordinate()};
    const auto result=motion_->move_ends(first,last,roll);
    if(result.valid)publish_samples();
    return result;
}
void PreparedBodyFlexibility::publish_samples() {
    const auto& samples=motion_->samples();for(std::size_t i=0;i<display_.vertices.size();++i)display_.vertices[i]=samples[i].point;
    for(std::size_t edge=0;edge<display_.edges.size();++edge)for(std::size_t point=0;point<display_.edges[edge].points.size();++point)display_.edges[edge].points[point]=samples[edge_offsets_[edge]+point].point;
    for(std::size_t i=0;i<display_.points.size();++i)display_.points[i].position=samples[point_offsets_[i]].point;
}
}
