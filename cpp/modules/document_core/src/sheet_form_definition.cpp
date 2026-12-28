#include <zima/document/sheet_form_definition.hpp>
#include <zima/document/sheet_form_dimensions.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/document/relation_program.hpp>
#include <numbers>
#include <zima/document/placement_orientation.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <set>
#include <deque>
#include <mutex>
#include <charconv>

namespace zima::document {
namespace {
std::optional<std::pair<std::string,std::string>> internal_dimension_key(const std::string& key) {
    constexpr std::string_view prefix="form:internal:";
    if(!key.starts_with(prefix))return {};
    const auto end=key.find(':',prefix.size());if(end==std::string::npos)return {};
    std::size_t length{};const auto parsed=std::from_chars(key.data()+prefix.size(),key.data()+end,length);
    if(parsed.ec!=std::errc{}||parsed.ptr!=key.data()+end||length>key.size()-end-1)return {};
    const auto separator=end+1+length;if(separator>=key.size()||key[separator]!=':')return {};
    return std::pair{key.substr(end+1,length),key.substr(separator+1)};
}
bool writable_internal_dimension(const sketcher::Sketch& sketch,const std::string& key) {
    if(sketch.suppressed)return false;
    if(key.starts_with("dimension:")) {
        const auto found=std::ranges::find(sketch.dimensions,key.substr(10),&sketcher::SketchDimension::id);
        return found!=sketch.dimensions.end()&&found->driving&&!found->suppressed;
    }
    return key.starts_with("corner_dimension:")&&std::ranges::any_of(sketch.corner_radii,[&](const auto& r){return r.id==key.substr(17)&&!r.suppressed;});
}
template<class Visitor> bool visit_internal_dimension(PartDocument& part,const std::string& owner,Visitor visit) {
    for(auto& sketch:part.sketches)if(sketch.id==owner) {
        const auto* feature=part.find_container(sketch.owner_container_id);
        if(feature&&feature->suppressed)return false;
        visit(sketch);return true;
    }
    bool found=false;
    for(auto& feature:part.history)if(!feature.suppressed)visit_feature_sketches(feature,[&](auto& data,std::size_t){
        auto sketch=sketcher::Sketch::from_serialized(data);if(found||sketch.id!=owner)return;
        const auto before=sketch.serialized();visit(sketch);if(sketch.serialized()!=before)data=sketch.serialized();found=true;
    });
    return found;
}
}
bool sheet_form_internal_dimension_editable(const HistoryContainer& feature,const std::string& key) {
    if(feature.feature_kind!=FeatureKind::SheetForm)return false;
    const auto target=internal_dimension_key(key);if(!target)return false;
    auto source=stored_sheet_form_definition(feature.sheet_form);bool writable=false;
    static_cast<void>(visit_internal_dimension(source.part,target->first,[&](auto& sketch){writable=writable_internal_dimension(sketch,target->second);}));
    return writable;
}
std::optional<double> sheet_form_internal_dimension_value(const PartDocument& part,const std::string& key) {
    const auto target=internal_dimension_key(key);if(!target)return {};
    auto copy=part;std::optional<double> result;
    static_cast<void>(visit_internal_dimension(copy,target->first,[&](auto& sketch) {
        for(const auto& dimension:sketch.viewer_mesh().dimensions)if(dimension.reference.semantic_key==target->second)result=dimension.value;
    }));return result;
}
bool edit_sheet_form_internal_dimension(PartDocument& part,const std::string& key,double value) {
    const auto target=internal_dimension_key(key);if(!target||!std::isfinite(value))throw std::invalid_argument("This dimension is not directly editable");
    bool changed=false;
    const bool found=visit_internal_dimension(part,target->first,[&](auto& sketch) {
        if(!writable_internal_dimension(sketch,target->second))throw std::invalid_argument("This dimension is not directly editable");
        const auto mesh=sketch.viewer_mesh();const auto shown=std::ranges::find_if(mesh.dimensions,[&](const auto& d){return d.reference.semantic_key==target->second;});
        if(shown==mesh.dimensions.end())throw std::invalid_argument("This dimension is not directly editable");
        if(shown->value==value&&std::signbit(value)==std::signbit(shown->value))return;
        if(target->second.starts_with("dimension:")) {
            if(!sketch.set_dimension_value(target->second.substr(10),value))throw std::invalid_argument("Zadanou hodnotu nelze použít: je mimo meze nebo odporuje vazbám skici.");
        }else {
            const auto radius=std::ranges::find(sketch.corner_radii,target->second.substr(17),&sketcher::SketchCornerRadius::id);
            if(value<=0)throw std::invalid_argument("Invalid family corner radius.");
            static_cast<void>(sketch.add_corner_fillet(radius->first_segment_id,radius->second_segment_id,value));
        }
        sketch.validate();changed=true;
    });
    if(!found)throw std::invalid_argument("This dimension is not directly editable");return changed;
}
std::vector<kernel::ViewerDimension> sheet_form_internal_dimensions(const HistoryContainer& feature) {
    if(feature.feature_kind!=FeatureKind::SheetForm)return {};
    const auto source=stored_sheet_form_definition(feature.sheet_form);
    const auto request=sheet_form_request(source,{}, {},{0,1,0},{1,0,0},feature.sheet_form.thickness);
    using namespace kernel::sheet_material;
    const auto& p=feature.placement;const kernel::Vec3 angles{p.rotation_x,p.rotation_y,p.rotation_z};
    const auto x=construction_direction_from_local_axis("x",angles),normal=construction_direction_from_local_axis("y",angles),z=cross(x,normal);
    const auto source_z=cross(request.source_x,request.source_normal);
    const auto vector=[&](kernel::Vec3 v){return add(mul(x,dot(v,request.source_x)),add(mul(normal,dot(v,request.source_normal)),mul(z,dot(v,source_z))));};
    const auto point=[&](kernel::Vec3 v){return add({p.x,p.y,p.z},vector(sub(v,request.source_origin)));};
    std::vector<kernel::ViewerDimension> result;std::set<std::pair<std::string,std::string>> seen;
    const auto append=[&](const sketcher::Sketch& sketch,const std::string& owner) {
        if(sketch.suppressed)return;
        auto mesh=sketch.viewer_mesh();
        if(const auto* body=source.part.body_owner_for_object(owner))mesh=source.part.place_body_mesh(std::move(mesh),body->scope.id);
        for(auto dimension:mesh.dimensions) {
            if(!seen.emplace(dimension.reference.owner_id,dimension.reference.semantic_key).second)continue;
            const auto parent=dimension.reference;
            dimension.reference={feature.id,"form:internal:"+std::to_string(parent.owner_id.size())+":"+parent.owner_id+":"+parent.semantic_key,{}};
            dimension.participant_semantic_keys.clear();dimension.value_lock_key.clear();
            dimension.witness_first=point(dimension.witness_first);dimension.witness_second=point(dimension.witness_second);
            dimension.line_first=point(dimension.line_first);dimension.line_second=point(dimension.line_second);
            dimension.plane_normal=vector(dimension.plane_normal);
            if(dimension.label_position)dimension.label_position=point(*dimension.label_position);
            if(dimension.measurement_direction)dimension.measurement_direction=vector(*dimension.measurement_direction);
            result.push_back(std::move(dimension));
        }
    };
    for(const auto& sketch:source.part.sketches) {
        const auto* owner=source.part.find_container(sketch.owner_container_id);
        if(!owner||!owner->suppressed)append(sketch,sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id);
    }
    for(const auto& owner:source.part.history)if(!owner.suppressed)
        visit_feature_sketches(owner,[&](const auto& data,std::size_t){append(sketcher::Sketch::from_serialized(data),owner.id);});
    return result;
}
std::vector<kernel::ViewerDimension> sheet_form_placement_dimensions(
        const HistoryContainer& feature,const kernel::ViewerReferenceGeometry& geometry) {
    using namespace kernel::sheet_material;
    const auto& p=feature.placement;
    auto dimensions=container_placement_dimensions(feature.id,p,geometry);
    std::erase_if(dimensions,[](const auto& dimension) {
        return dimension.kind==kernel::ViewerDimensionKind::Angular;
    });
    const double degrees=p.absolute_rotation_y;
    if(std::abs(degrees)<=1e-9)return dimensions;
    const kernel::Vec3 angles{p.rotation_x,p.rotation_y,p.rotation_z};
    const auto normal=construction_direction_from_local_axis("y",angles);
    const auto second=construction_direction_from_local_axis("z",angles);
    const double radians=degrees*std::acos(-1.)/180.;
    // Undo only the authored sheet-normal angle in the calculated native frame.
    // Inspecting an existing FORM does not resolve placement or calculate bodies.
    const auto first=add(mul(second,std::cos(radians)),mul(cross(normal,second),-std::sin(radians)));
    const kernel::Vec3 origin{p.x,p.y,p.z};
    dimensions.push_back({origin,origin,add(origin,mul(first,22.)),add(origin,mul(second,22.)),degrees,
        {feature.id,"parameter:placement:rotation_y",{}},"RY = "," °"});
    auto& angle=dimensions.back();angle.kind=kernel::ViewerDimensionKind::Angular;
    angle.plane_normal=normal;angle.sweep_degrees=degrees;angle.value_lock_key="placement:rotation_y";
    return dimensions;
}
namespace {
constexpr std::array<const char*,4> names{"FORM_CUT","FORM","FORM_FLAT","FORM_SYMBOL"};
void local_references(const sketcher::Sketch& sketch,const std::string& document) {
    for(const auto& reference:sketch.external_references)
        if(reference.broken||(!reference.source_document_id.empty()&&reference.source_document_id!=document)||
            !reference.source_instance_path.empty()||!reference.context_assembly_document_id.empty())
            throw std::invalid_argument("FORM requires self-contained native references.");
}
std::string role_sketch(const PartDocument& part,const BodyHistory& body,bool optional) {
    if(optional&&body.entries.empty())return {};
    if(body.suppressed||body.cursor!=body.entries.size()||body.entries.size()!=1)
        throw std::invalid_argument("A FORM sketch role requires one active standalone Sketch.");
    const auto* feature=part.find_container(body.entries.front().id);
    const bool sketch_feature=feature&&(feature->feature_kind==FeatureKind::Sketch||
        (feature->feature_kind==FeatureKind::Feature&&feature->feature.type==FeatureType::Sketch));
    if(!sketch_feature||feature->suppressed)
        throw std::invalid_argument("A FORM sketch role requires one active standalone Sketch.");
    const auto sketch=std::ranges::find(part.sketches,feature->id,&sketcher::Sketch::owner_container_id);
    if(sketch==part.sketches.end())
        throw std::invalid_argument("A FORM sketch role requires one active standalone Sketch.");
    sketch->validate();
    return sketch->id;
}
std::vector<std::string> cut_sketches(const PartDocument& part,const BodyHistory& body) {
    if(body.entries.size()==1)return {role_sketch(part,body,false)};
    if(body.suppressed||body.cursor!=body.entries.size()||body.entries.size()!=2)
        throw std::invalid_argument("FORM_CUT requires one Sketch or two perpendicular corner Sketches.");
    std::array<const sketcher::Sketch*,2> sketches{};
    for(std::size_t i=0;i<2;++i) {
        auto single=body;single.entries={body.entries[i]};single.cursor=1;
        const auto id=role_sketch(part,single,false);
        sketches[i]=&*std::ranges::find(part.sketches,id,&sketcher::Sketch::id);
    }
    using namespace kernel::sheet_material;
    if(std::abs(dot(unit(sketches[0]->normal()),unit(sketches[1]->normal())))>1e-10||
       dot(unit(sketches[0]->resolved_x_axis),unit(sketches[1]->resolved_x_axis))<1.-1e-10)
        throw std::invalid_argument("FORM_CUT requires one Sketch or two perpendicular corner Sketches.");
    // Native definition planes determine the attachment frame, independently
    // of the order in which the two cutting Sketches were authored.
    if(std::abs(dot(unit(sketches[1]->normal()),kernel::Vec3{0,0,1}))>1.-1e-10)std::swap(sketches[0],sketches[1]);
    if(std::abs(dot(unit(sketches[0]->normal()),kernel::Vec3{0,0,1}))<1.-1e-10||
       std::abs(dot(sub(sketches[1]->resolved_origin,sketches[0]->resolved_origin),sketches[1]->normal()))>1e-8)
        throw std::invalid_argument("FORM_CUT requires one Sketch or two perpendicular corner Sketches.");
    return {sketches[0]->id,sketches[1]->id};
}
}
namespace {
SheetFormDefinition definition(PartDocument part,const std::vector<kernel::BodyResult>& calculated,
        const std::array<std::string,4>* stored) {
    part.validate_body_ownership();
    SheetFormDefinition result;
    for(unsigned role=0;role<names.size();++role) {
        const BodyHistory* selected=nullptr;
        for(const auto& body:part.body_history.bodies())if(stored?body.scope.id==(*stored)[role]:body.name==names[role]) {
            if(selected)throw std::invalid_argument("FORM requires four distinct named Body roles.");
            selected=&body;
        }
        if(!selected||selected->derived_copy||selected->link||selected->scale||selected->suppressed)
            throw std::invalid_argument("FORM requires four distinct named Body roles.");
        result.bodies[role]=selected->scope.id;
    }
    if(!part.body_history.booleans().empty())
        throw std::invalid_argument("FORM requires independent native Body roles.");
    if(std::set<std::string>(result.bodies.begin(),result.bodies.end()).size()!=names.size())
        throw std::invalid_argument("FORM requires four distinct named Body roles.");
    for(const auto& feature:part.history)if(feature.feature_kind==FeatureKind::SheetForm)
        throw std::invalid_argument("FORM requires independent native Body roles.");
    for(const auto& body:part.body_history.bodies())if(body.link)
        throw std::invalid_argument("FORM requires self-contained native references.");
    for(const auto& sketch:part.sketches)local_references(sketch,part.document_id);
    for(const auto& feature:part.history)visit_feature_sketches(feature,[&](const auto& data,std::size_t) {
        local_references(sketcher::Sketch::from_serialized(data),part.document_id);
    });
    const auto& cutting=*part.body_history.find(result.bodies[0]);
    const auto cut_output=calculated.empty()?std::map<std::string,kernel::BodySnapshot>::const_iterator{}:calculated.back().body_outputs.find(cutting.scope.id);
    const bool cut_solid=!calculated.empty()&&cut_output!=calculated.back().body_outputs.end()&&cut_output->second->has_solid();
    if(!cutting.entries.empty()&&!cut_solid) {
        result.cut_sketches=cut_sketches(part,cutting);
        result.cut_sketch=result.cut_sketches.front();
    }
    result.flat_sketch=role_sketch(part,*part.body_history.find(result.bodies[2]),true);
    result.symbol_sketch=role_sketch(part,*part.body_history.find(result.bodies[3]),false);
    const auto& shape=*part.body_history.find(result.bodies[1]);
    if(shape.entries.empty()||shape.cursor!=shape.entries.size())
        throw std::invalid_argument("FORM requires a calculated outer surface.");
    if(calculated.empty()||!calculated.back().calculation_errors.empty())
        throw std::invalid_argument("FORM requires a calculated outer surface.");
    const auto source=calculated.back().body_outputs.find(shape.scope.id);
    if(source==calculated.back().body_outputs.end()||source->second->mesh.triangle_references.empty()||
        (source->second->physical_properties_current&&source->second->volume<0.)||!source->second->calculation_errors.empty())
        throw std::invalid_argument("FORM requires a calculated outer surface.");
    std::set<std::pair<std::string,std::string>> faces;
    for(const auto& face:source->second->mesh.triangle_references) {
        if(!face.valid()||(!source->second->has_solid()&&!face.surface_result)||!face.instance_path.empty())
            throw std::invalid_argument("FORM requires a calculated outer surface.");
        faces.emplace(face.owner_id,face.semantic_key);
    }
    // Choose an existing persisted face as the shell anchor. This does not
    // create topology identity from traversal position.
    result.surface={faces.begin()->first,faces.begin()->second,{}};
    result.surface.surface_result=!source->second->has_solid();
    if(source->second->has_solid()||cut_solid) {
        const auto& closed=cut_solid?calculated.back().body_boundaries.at(cutting.scope.id).back():source->second.get();
        auto& openings=cut_solid?result.solid_cut_supports:result.solid_opening_faces;
        if(cut_solid) {
            if(!part.form_outward||source->second->has_solid()||!closed.calculation_errors.empty()||
                std::ranges::find(part.body_history.order(),cutting.scope.id)>=std::ranges::find(part.body_history.order(),shape.scope.id))
                throw std::invalid_argument("Invalid FORM definition.");
        }else {
        if(part.form_outward)throw std::invalid_argument("Invalid FORM definition.");
        if(!result.cut_sketches.empty())throw std::invalid_argument("Invalid FORM definition.");
        std::vector<kernel::HistoryOperation> local;
        for(auto operation:part.kernel_operations())if(operation.body.id==shape.scope.id) {
            operation.body={};local.push_back(std::move(operation));
        }
        const auto boundary=calculated.back().body_boundaries.find(shape.scope.id);
        if(boundary==calculated.back().body_boundaries.end()||boundary->second.empty()||
           boundary->second.back().source_fingerprint!=kernel::history_fingerprint(local,local.size()))
            throw std::invalid_argument("FORM definition calculation failed.");
        }
        using namespace kernel::sheet_material;
        // Only a declared angular input opts a linked cutter in. Existing
        // fixed definitions keep their original closing planes and angle.
        double half=0.;
        if(cut_solid&&part.user_parameters.contains("FORM_ANGLE")) {
            const RelationProgram program(part.relations);
            if(std::ranges::any_of(program.component_relations(),[](const auto& link) {
                return link.occurrence.empty()&&link.input=="FORM_ANGLE"&&link.units==std::array{0,1,0};
            })) {
                const auto& text=part.user_parameters.at("FORM_ANGLE");
                double angle{};
                const auto parsed=std::from_chars(text.data(),text.data()+text.size(),angle);
                if(part.document_units.at("Angle")!="rad")angle*=std::numbers::pi/180.;
                if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||
                   !(angle>1e-8&&angle<std::numbers::pi-1e-8))
                    throw std::invalid_argument("Invalid FORM definition.");
                result.bend_angle=angle;
                half=(std::numbers::pi/2-angle)/2;
            }
        }
        const auto c=std::cos(half),s=std::sin(half);
        for(const auto normal:{kernel::Vec3{0,s,c},kernel::Vec3{0,c,s}}) {
            std::map<std::pair<std::string,std::string>,kernel::FaceReference> closing;
            for(auto face:closed.mesh.triangle_references) {
                // Display triangle tags persist identity; the matching native
                // reference packet owns the analytic geometry after reopening.
                if(!face.surface) {
                    const auto& originals=closed.mesh.original_references.triangle_references;
                    const auto original=std::ranges::find(originals,face);
                    if(original!=originals.end())face.surface=original->surface;
                }
                if(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                    std::abs(dot(unit(face.surface->axis),normal))>1.-1e-10&&
                    std::abs(dot(face.surface->origin,normal))<1e-8)
                    closing.emplace(std::pair{face.owner_id,face.semantic_key},face);
            }
            if(closing.size()!=1)throw std::invalid_argument("Invalid FORM definition.");
            openings.push_back(closing.begin()->second);
        }
        if(result.bend_angle) {
            const auto outward=[](const auto& f){return mul(unit(f.surface->axis),f.surface->reversed?-1.:1.);};
            const auto a=outward(openings[0]),b=outward(openings[1]),axis=cross(a,b);
            if(std::abs(std::atan2(std::sqrt(dot(axis,axis)),dot(a,b))-*result.bend_angle)>1e-10)
                throw std::invalid_argument("Invalid FORM definition.");
        }
    }else if(result.cut_sketch.empty())throw std::invalid_argument("Invalid FORM definition.");
    result.part=std::move(part);
    result.calculated=std::make_shared<const std::vector<kernel::BodyResult>>(calculated);
    return result;
}
}
SheetFormDefinition sheet_form_definition(PartDocument part,const std::vector<kernel::BodyResult>& calculated) {
    return definition(std::move(part),calculated,nullptr);
}
SheetFormDefinition read_sheet_form_definition(const std::filesystem::path& path) {
    auto extension=path.extension().string();
    std::ranges::transform(extension,extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(extension!=".prtz")
        throw std::invalid_argument("Select a native FORM Part (.prtz).");
    std::vector<kernel::BodyResult> calculated;
    auto part=PartDocument::load(path,&calculated);
    return sheet_form_definition(std::move(part),calculated);
}
SheetFormDefinition stored_sheet_form_definition(const SheetFormParameters& value) {
    validate_sheet_form_parameters(value);
    // Placement solving and fingerprints consume the same immutable embedded
    // source repeatedly. Parse it once; never memoize mutable Part documents.
    // Weak source ownership retires entries after their native definition dies.
    struct Parsed {std::weak_ptr<const std::string> source;std::shared_ptr<const SheetFormDefinition> model;};
    static std::mutex mutex;
    static std::deque<Parsed> cache;
    std::shared_ptr<const SheetFormDefinition> source;
    {
        const std::lock_guard lock(mutex);
        std::erase_if(cache,[](const auto& item){return item.source.expired();});
        for(const auto& item:cache)if(item.source.lock()==value.definition){source=item.model;break;}
    }
    if(!source) {
        std::vector<kernel::BodyResult> calculated;
        auto part=PartDocument::from_serialized(nlohmann::json::parse(*value.definition),&calculated);
        source=std::make_shared<const SheetFormDefinition>(definition(std::move(part),calculated,&value.bodies));
        const std::lock_guard lock(mutex);
        cache.push_back({value.definition,source});
        while(cache.size()>4)cache.pop_front();
    }
    if(source->bodies!=value.bodies||source->cut_sketch!=value.cut_sketch||source->flat_sketch!=value.flat_sketch||
        source->symbol_sketch!=value.symbol_sketch||source->surface!=value.surface)
        throw std::invalid_argument("Invalid FORM definition.");
    return *source;
}
SheetFormParameters copy_sheet_form_definition(const SheetFormDefinition& source,
        const std::vector<kernel::BodyResult>& calculated) {
    const auto& boundaries=calculated.empty()&&source.calculated?*source.calculated:calculated;
    auto root=source.part.serialized(boundaries,{kernel::make_stable_id(),{}, {}});
    root["name"]=source.part.name;
    SheetFormParameters value;value.definition=std::make_shared<const std::string>(root.dump());
    value.bodies=source.bodies;value.cut_sketch=source.cut_sketch;value.flat_sketch=source.flat_sketch;
    value.symbol_sketch=source.symbol_sketch;value.source_name=source.part.name;value.surface=source.surface;
    // Namespace remapping may affect a document-owned topology parent.
    const auto copied=stored_sheet_form_definition(value);
    value.surface=copied.surface;return value;
}
HistoryContainer create_sheet_form() {
    auto feature=PartDocument::create_sketch_container();feature.feature_kind=FeatureKind::SheetForm;feature.name="FORM";return feature;
}
std::vector<kernel::ViewerEdge> sheet_form_preview_edges(const SheetFormParameters& value) {
    const auto source=stored_sheet_form_definition(value);
    const auto request=sheet_form_request(source,{}, {},{0,1,0},{1,0,0},value.thickness);
    const auto& outputs=source.calculated->back().body_outputs;
    const auto body=outputs.find(source.bodies[1]);
    if(body==outputs.end())throw std::invalid_argument("FORM requires a calculated outer surface.");
    auto edges=body->second->mesh.edges;
    const auto z=kernel::sheet_material::cross(request.source_x,request.source_normal);
    for(auto& edge:edges) {
        for(auto& point:edge.points) {
            const auto relative=kernel::sheet_material::sub(point,request.source_origin);
            point={kernel::sheet_material::dot(relative,request.source_x),
                kernel::sheet_material::dot(relative,request.source_normal),kernel::sheet_material::dot(relative,z)};
        }
        // A transient wire offers no source-document topology for picking.
        edge.reference={};edge.display_owner_id.clear();edge.exact_spline.reset();
        edge.edge_treatment_side_references.clear();edge.edge_treatment_side_directions.clear();
        edge.edge_treatment_endpoint_references.clear();
    }
    std::erase_if(edges,[](const auto& edge){return edge.parameter_seam;});return edges;
}
Placement sheet_form_attachment(const kernel::FaceReference& face,
        const std::string& body_origin,const kernel::ViewerReferenceGeometry& geometry,
        Placement seed,kernel::Vec3 point) {
    if(!face.valid()||!face.instance_path.empty()||!face.surface||
        face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane||
        (face.sheet_role!=kernel::SheetFaceRole::SideA&&face.sheet_role!=kernel::SheetFaceRole::SideB)||
        !(face.sheet_thickness>0))
        throw std::invalid_argument("Select a planar outer sheet face for FORM.");
    ConstructionReference support;support.owner_id=face.owner_id;
    support.semantic_key=face.semantic_key;support.supports_offset=true;
    const auto plane_normal=[&](const ConstructionReference& reference) {
        const auto base=measure_placement_reference_offset(reference,geometry,{});
        const auto x=measure_placement_reference_offset(reference,geometry,{1,0,0});
        const auto y=measure_placement_reference_offset(reference,geometry,{0,1,0});
        const auto z=measure_placement_reference_offset(reference,geometry,{0,0,1});
        if(!base||!x||!y||!z)throw std::invalid_argument("Navržené reference umístění prvku nelze vyřešit.");
        return kernel::Vec3{*x-*base,*y-*base,*z-*base};
    };
    const auto normal=plane_normal(support);
    const auto distance=measure_placement_reference_offset(support,geometry,point);
    if(!distance)throw std::invalid_argument("Select a planar outer sheet face for FORM.");
    point=kernel::sheet_material::sub(point,kernel::sheet_material::mul(normal,*distance));
    std::array<ConstructionReference,3> datums;
    std::array<kernel::Vec3,3> normals;
    constexpr std::array keys{"origin:plane:xy","origin:plane:xz","origin:plane:yz"};
    for(std::size_t i=0;i<datums.size();++i) {
        auto& reference=datums[i];reference.owner_id=body_origin;
        reference.semantic_key=keys[i];reference.supports_offset=true;
        normals[i]=plane_normal(reference);
        reference.offset=*measure_placement_reference_offset(reference,geometry,point);
    }
    double independent=0;std::array<std::size_t,2> pair{};
    for(std::size_t a=0;a<3;++a)for(std::size_t b=a+1;b<3;++b) {
        const auto determinant=std::abs(kernel::sheet_material::dot(normal,kernel::sheet_material::cross(normals[a],normals[b])));
        if(determinant>independent){independent=determinant;pair={a,b};}
    }
    if(independent<1e-8)throw std::invalid_argument("Navržené reference umístění prvku nelze vyřešit.");
    auto front=support;front.orientation_drives_rotation=true;
    front.orientation_only=true;front.orientation_role="front";
    seed.references={support,datums[pair[0]],datums[pair[1]],front};
    seed.x=point.x;seed.y=point.y;seed.z=point.z;
    seed.rotation_offset_x=0;seed.rotation_offset_z=0;
    seed.orientation_back=false;seed.orientation_quarter_turns=0;
    if(!resolve_placement(seed,geometry))throw std::invalid_argument("Navržené reference umístění prvku nelze vyřešit.");
    // Present the default datums in the same order as point-coordinate entry:
    // X first, then Z in the zero-angle sheet frame. This also permits replacing
    // one datum at a time without temporarily duplicating the other equation.
    auto zero=seed;zero.absolute_rotation_y=0;
    if(!resolve_placement(zero,geometry))throw std::invalid_argument("Navržené reference umístění prvku nelze vyřešit.");
    const auto x=construction_direction_from_local_axis("x",{zero.rotation_x,zero.rotation_y,zero.rotation_z});
    if(std::abs(kernel::sheet_material::dot(normals[pair[0]],x))<std::abs(kernel::sheet_material::dot(normals[pair[1]],x)))
        std::swap(seed.references[1],seed.references[2]);
    return seed;
}
bool sheet_form_position_reference_available(ConstructionReference ref,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 normal) {
    using namespace kernel::sheet_material;
    const auto same=[&](const auto& a) {return a.owner_id==ref.owner_id&&a.semantic_key==ref.semantic_key&&a.instance_path==ref.instance_path;};
    if(ref.owner_id.empty())return false;
    if(std::ranges::any_of(geometry.points,[&](const auto& p){return same(p.reference);}))return true;
    const auto face=std::ranges::find_if(geometry.triangle_references,same);
    const bool datum=ref.semantic_key=="plane"||ref.semantic_key.starts_with("plane:")||ref.semantic_key.starts_with("origin:plane:");
    if(face!=geometry.triangle_references.end()||datum) {
        if(!datum&&(!face->surface||face->surface->kind!=kernel::SurfaceGeometry::Kind::Plane))return false;
        ref.supports_offset=true;
        const auto a=measure_placement_reference_offset(ref,geometry,{}),x=measure_placement_reference_offset(ref,geometry,{1,0,0});
        const auto y=measure_placement_reference_offset(ref,geometry,{0,1,0}),z=measure_placement_reference_offset(ref,geometry,{0,0,1});
        if(!a||!x||!y||!z)return false;
        const auto projected=cross(normal,{*x-*a,*y-*a,*z-*a});return dot(projected,projected)>1e-16;
    }
    kernel::Vec3 direction;
    const auto axis=std::ranges::find_if(geometry.axes,[&](const auto& a){return same(a.reference);});
    if(axis!=geometry.axes.end())direction=axis->direction;
    else {
        const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e){return same(e.reference);});
        if(edge==geometry.edges.end()||edge->points.size()<2)return false;
        direction=sub(edge->points.back(),edge->points.front());const auto length=std::sqrt(dot(direction,direction));
        if(length<1e-10)return false;const auto unit=mul(direction,1./length);
        const auto straight=[&](const auto& points){return std::ranges::all_of(points,[&](const auto& p){const auto v=cross(sub(p,edge->points.front()),unit);return dot(v,v)<=1e-14;});};
        if(!straight(edge->points)||(edge->exact_spline&&!straight(edge->exact_spline->poles)))return false;
    }
    const auto projected=cross(normal,direction);return dot(projected,projected)>1e-16;
}
bool sheet_form_corner_faces_available(const kernel::FaceReference& first,
        const kernel::FaceReference& second,const kernel::ViewerReferenceGeometry& geometry,bool adjustable) {
    using namespace kernel::sheet_material;
    const auto planar=[](const auto& face) {return face.surface&&
        face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&face.sheet_thickness>0.&&
        (face.sheet_role==kernel::SheetFaceRole::SideA||face.sheet_role==kernel::SheetFaceRole::SideB);};
    if(!planar(first)||!planar(second)||first.instance_path!=second.instance_path||
        std::abs(first.sheet_thickness-second.sheet_thickness)>1e-10)return false;
    const auto a=mul(unit(first.surface->axis),first.surface->reversed?-1.:1.),
        b=mul(unit(second.surface->axis),second.surface->reversed?-1.:1.);
    const auto axis=cross(a,b);
    if(dot(axis,axis)<1e-16||(!adjustable&&std::abs(dot(a,b))>1e-10))return false;
    return std::ranges::any_of(geometry.triangle_references,[&](const auto& face) {
        if(!face.surface||face.surface->kind!=kernel::SurfaceGeometry::Kind::Cylinder||
            face.instance_path!=first.instance_path||face.sheet_owner.empty()||
            std::abs(face.sheet_thickness-first.sheet_thickness)>1e-10)return false;
        const auto& cylinder=*face.surface;
        // Outward normals distinguish the outer virtual sharp corner from the
        // inner pair, including zero offsets. No kernel traversal is needed.
        return std::abs(dot(unit(cylinder.axis),unit(cross(a,b))))>1.-1e-10&&
            std::abs(dot(sub(first.surface->origin,cylinder.origin),a)-cylinder.radius)<1e-7&&
            std::abs(dot(sub(second.surface->origin,cylinder.origin),b)-cylinder.radius)<1e-7;
    });
}
std::optional<double> sheet_form_bend_angle(const Placement& placement,
        const kernel::ViewerReferenceGeometry& geometry) {
    using namespace kernel::sheet_material;
    const kernel::FaceReference* first=nullptr;
    for(const auto& row:placement.references)if(!row.orientation_only) {
        const auto found=std::ranges::find_if(geometry.triangle_references,[&](const auto& f) {
            return f.owner_id==row.owner_id&&f.semantic_key==row.semantic_key&&f.instance_path==row.instance_path;
        });
        if(found==geometry.triangle_references.end()||row.offset!=0.)return {};
        if(!first){first=&*found;continue;}
        if(!sheet_form_corner_faces_available(*first,*found,geometry,true))return {};
        const auto a=mul(unit(first->surface->axis),first->surface->reversed?-1.:1.),
            b=mul(unit(found->surface->axis),found->surface->reversed?-1.:1.),axis=cross(a,b);
        return std::atan2(std::sqrt(dot(axis,axis)),dot(a,b));
    }
    return {};
}
namespace {
bool resolve_form_placement(Placement& placement,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3* base_rotation,
        bool* orientation_from_reference,bool corner,bool outer_corner=false,bool adjustable=false) {
    using namespace kernel::sheet_material;
    const auto fail=[&] {placement.reference_valid=false;return false;};
    const auto same=[](const auto& a,const auto& b) {return a.owner_id==b.owner_id&&
        a.semantic_key==b.semantic_key&&a.instance_path==b.instance_path;};
    std::vector<ConstructionReference> rows;
    for(const auto& ref:placement.references)if(!ref.orientation_only)rows.push_back(ref);
    if(rows.size()!=3||std::ranges::any_of(rows,[](const auto& r){return r.owner_id.empty();}))return fail();
    const auto support=std::ranges::find_if(geometry.triangle_references,[&](const auto& f){return same(f,rows[0]);});
    if(support==geometry.triangle_references.end()||!support->surface||
       support->surface->kind!=kernel::SurfaceGeometry::Kind::Plane||
       rows[0].offset!=0.)return fail();
    auto next=placement;auto front=rows[0];front.orientation_only=true;
    front.orientation_drives_rotation=true;front.orientation_role="front";
    next.references={rows[0],front};
    if(corner) {
        const auto other=std::ranges::find_if(geometry.triangle_references,[&](const auto& f){return same(f,rows[1]);});
        if(other==geometry.triangle_references.end()||!other->surface||
           other->surface->kind!=kernel::SurfaceGeometry::Kind::Plane||rows[1].offset!=0.||
           std::abs(other->sheet_thickness-support->sheet_thickness)>1e-10||
           (other->sheet_role!=kernel::SheetFaceRole::SideA&&other->sheet_role!=kernel::SheetFaceRole::SideB)||
           (!adjustable&&std::abs(dot(unit(support->surface->axis),unit(other->surface->axis)))>1e-10))return fail();
        if(outer_corner&&!sheet_form_corner_faces_available(*support,*other,geometry,adjustable))return fail();
        // The two actual sheet sides fix the corner frame. Local +Z faces
        // opposite the projected second normal, so +X follows their intersection.
        auto top=rows[1];top.orientation_only=true;top.orientation_drives_rotation=true;
        top.orientation_role="top";top.flip=!top.flip;next.references.push_back(std::move(top));
        next.absolute_rotation_y=0.;next.rotation_offset_x=next.rotation_offset_y=next.rotation_offset_z=0.;
    }
    kernel::Vec3 base;bool oriented=false;
    if(!resolve_placement(next,geometry,&base,&oriented))return fail();
    auto zero=next;zero.absolute_rotation_y=0;
    if(!resolve_placement(zero,geometry))return fail();
    const auto x=construction_direction_from_local_axis("x",{zero.rotation_x,zero.rotation_y,zero.rotation_z});
    const auto z=construction_direction_from_local_axis("z",{zero.rotation_x,zero.rotation_y,zero.rotation_z});
    const auto normal=construction_direction_from_local_axis("y",{zero.rotation_x,zero.rotation_y,zero.rotation_z});
    const auto origin=support->surface->origin;
    std::array<kernel::Vec3,2> normals;std::array<double,2> rhs;
    for(std::size_t row=0;row<2;++row) {
        const auto& ref=rows[row+1];if(!std::isfinite(ref.offset))return fail();
        const auto face=std::ranges::find_if(geometry.triangle_references,[&](const auto& f){return same(f,ref);});
        const bool datum_plane=ref.semantic_key=="plane"||ref.semantic_key.starts_with("plane:")||
            ref.semantic_key.starts_with("origin:plane:");
        if(face!=geometry.triangle_references.end()||datum_plane) {
            if(!datum_plane&&face!=geometry.triangle_references.end()&&
               (!face->surface||face->surface->kind!=kernel::SurfaceGeometry::Kind::Plane))return fail();
            const auto b=measure_placement_reference_offset(ref,geometry,{});
            const auto dx=measure_placement_reference_offset(ref,geometry,{1,0,0});
            const auto dy=measure_placement_reference_offset(ref,geometry,{0,1,0});
            const auto dz=measure_placement_reference_offset(ref,geometry,{0,0,1});
            if(!b||!dx||!dy||!dz)return fail();
            normals[row]={*dx-*b,*dy-*b,*dz-*b};rhs[row]=ref.offset-*b;
            continue;
        }
        const auto point=std::ranges::find_if(geometry.points,[&](const auto& p){return same(p.reference,ref);});
        if(point!=geometry.points.end()) {normals[row]=(corner||row==0)?x:z;
            rhs[row]=dot(normals[row],point->position)+ref.offset;continue;}
        kernel::Vec3 anchor,direction;
        const auto axis=std::ranges::find_if(geometry.axes,[&](const auto& a){return same(a.reference,ref);});
        if(axis!=geometry.axes.end()) {anchor=axis->point;direction=axis->direction;}
        else {
            const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e){return same(e.reference,ref);});
            if(edge==geometry.edges.end()||edge->points.size()<2)return fail();
            anchor=edge->points.front();direction=sub(edge->points.back(),anchor);
            const auto length=std::sqrt(dot(direction,direction));if(length<1e-10)return fail();
            const auto unit=mul(direction,1./length);
            for(const auto& p:edge->points) {const auto v=cross(sub(p,anchor),unit);
                if(dot(v,v)>1e-14)return fail();}
            if(edge->exact_spline)for(const auto& p:edge->exact_spline->poles) {const auto v=cross(sub(p,anchor),unit);if(dot(v,v)>1e-14)return fail();}
        }
        auto perpendicular=cross(normal,direction);const auto length=std::sqrt(dot(perpendicular,perpendicular));
        if(length<1e-10)return fail();normals[row]=mul(perpendicular,1./length);
        rhs[row]=dot(normals[row],anchor)+ref.offset;
    }
    const auto a=dot(normals[0],x),b=dot(normals[0],z);
    const auto c=dot(normals[1],x),d=dot(normals[1],z);const auto determinant=a*d-b*c;
    if(std::abs(determinant)<1e-8)return fail();
    const auto e=rhs[0]-dot(normals[0],origin),f=rhs[1]-dot(normals[1],origin);
    const auto result=add(origin,add(mul(x,(e*d-b*f)/determinant),mul(z,(a*f-e*c)/determinant)));
    if(!std::isfinite(result.x)||!std::isfinite(result.y)||!std::isfinite(result.z))return fail();
    next.x=result.x;next.y=result.y;next.z=result.z;next.references=placement.references;
    next.reference_valid=true;placement=std::move(next);
    if(base_rotation)*base_rotation=base;if(orientation_from_reference)*orientation_from_reference=oriented;
    return true;
}
}
bool resolve_sheet_form_placement(Placement& placement,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3* base_rotation,
        bool* orientation_from_reference) {
    return resolve_form_placement(placement,geometry,base_rotation,orientation_from_reference,false);
}
bool resolve_sheet_form_feature_placement(const SheetFormParameters& definition,Placement& placement,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3* base_rotation,
        bool* orientation_from_reference) {
    const auto source=stored_sheet_form_definition(definition);
    return resolve_form_placement(placement,geometry,base_rotation,orientation_from_reference,
        source.corner(),source.part.form_outward||!source.solid_opening_faces.empty(),source.bend_angle.has_value());
}
void validate_sheet_form_parameters(const SheetFormParameters& value) {
    if(!value.definition||value.definition->empty()||!value.surface.valid()||
        !value.surface.instance_path.empty()||value.symbol_sketch.empty()||
        std::set<std::string>(value.bodies.begin(),value.bodies.end()).size()!=4||
        std::ranges::any_of(value.bodies,[](const auto& id){return id.empty();})||
        !std::isfinite(value.thickness)||value.thickness<=0)
        throw std::invalid_argument("Invalid FORM definition.");
}
kernel::HistoryOperation sheet_form_operation(const PartDocument& part,const HistoryContainer& feature) {
    if(feature.feature_kind!=FeatureKind::SheetForm)throw std::invalid_argument("Invalid FORM definition.");
    const auto& value=feature.sheet_form;const auto source=stored_sheet_form_definition(value);
    const auto& p=feature.placement;const kernel::Vec3 angles{p.rotation_x,p.rotation_y,p.rotation_z};
    auto request=sheet_form_request(source,value.support,{p.x,p.y,p.z},
        construction_direction_from_local_axis("y",angles),construction_direction_from_local_axis("x",angles),value.thickness);
    kernel::HistoryOperation operation{feature.id,std::move(request),kernel::BooleanOperation::Add,feature.suppressed};
    kernel::SheetMaterialDefinition material;material.kind=kernel::SheetMaterialDefinition::Kind::Form;
    material.owner_id=feature.id;material.feature_owner_id=feature.id;material.parent_owner_id=value.support.sheet_owner;
    material.origin={p.x,p.y,p.z};material.thickness=value.thickness;
    if(source.bend_angle)material.angle=*source.bend_angle;
    material.along=construction_direction_from_local_axis("x",angles);
    material.radial=construction_direction_from_local_axis("y",angles);
    material.tangent=kernel::sheet_material::cross(material.radial,material.along);
    operation.sheet_material=material;return operation;
}
kernel::SheetFormRequest sheet_form_request(const SheetFormDefinition& definition,
        kernel::FaceReference support,kernel::Vec3 position,kernel::Vec3 normal,
        kernel::Vec3 x_direction,double thickness) {
    if(!std::isfinite(thickness)||thickness<=0)
        throw std::invalid_argument("Invalid FORM definition.");
    auto part=definition.part;
    const auto cut=std::ranges::find(part.sketches,definition.cut_sketch,&sketcher::Sketch::id);
    if(cut==part.sketches.end()&&definition.solid_opening_faces.empty()&&definition.solid_cut_supports.empty())throw std::invalid_argument("Invalid FORM definition.");
    kernel::SheetFormRequest result;
    result.definition_id=part.document_id;result.shape_body=definition.bodies[1];
    result.cut_body=definition.bodies[0];result.flat_body=definition.flat_sketch.empty()?std::string{}:definition.bodies[2];
    result.surface=definition.surface;result.support=std::move(support);
    result.position=position;result.normal=normal;result.x_direction=x_direction;result.thickness=thickness;
    result.outward=part.form_outward;
    result.finish_corner=part.form_corner_finish;
    if(!definition.solid_opening_faces.empty()||!definition.solid_cut_supports.empty()) {
        result.solid_opening_faces=definition.solid_opening_faces;
        const auto& supports=definition.solid_cut_supports.empty()?definition.solid_opening_faces:definition.solid_cut_supports;
        const auto& plane=*supports.front().surface;
        result.source_origin={};
        result.source_normal=kernel::sheet_material::mul(plane.axis,plane.reversed?-1.:1.);
        const auto& other=*supports[1].surface;
        result.source_x=kernel::sheet_material::unit(kernel::sheet_material::cross(
            kernel::sheet_material::mul(other.axis,other.reversed?-1.:1.),result.source_normal));
        if(!definition.solid_cut_supports.empty()) {
            const auto& scope=part.body_history.find(result.cut_body)->scope;
            const auto frame=kernel::annotation_frame(scope.translation(),scope.rotation_degrees());
            const auto origin=frame.world({});
            result.source_origin=origin;
            result.source_normal=kernel::sheet_material::sub(frame.world(result.source_normal),origin);
            result.source_x=kernel::sheet_material::sub(frame.world(result.source_x),origin);
        }
    }else {
    const auto& placement=part.body_history.find(result.cut_body)->scope.placement;
    const kernel::Vec3 angles{placement.rotation_x,placement.rotation_y,placement.rotation_z};
    const auto x=construction_direction_from_local_axis("x",angles),
        y=construction_direction_from_local_axis("y",angles),z=construction_direction_from_local_axis("z",angles);
    const auto rotate=[&](kernel::Vec3 v){return kernel::sheet_material::add(
        kernel::sheet_material::mul(x,v.x),kernel::sheet_material::add(
        kernel::sheet_material::mul(y,v.y),kernel::sheet_material::mul(z,v.z)));};
    result.source_origin=kernel::sheet_material::add(rotate(cut->resolved_origin),{placement.x,placement.y,placement.z});
    result.source_normal=rotate(cut->resolved_normal);result.source_x=rotate(cut->resolved_x_axis);
    }
    // Planar tools face into the selected stock face. Reverse the source
    // frame, not the shared placement or its persisted support side.
    if(!definition.corner())result.source_normal=kernel::sheet_material::mul(result.source_normal,-1.);
    const auto symbol=std::ranges::find(part.sketches,definition.symbol_sketch,&sketcher::Sketch::id);
    if(symbol==part.sketches.end())throw std::invalid_argument("Invalid FORM definition.");
    auto symbol_mesh=part.place_body_mesh(symbol->evaluated_profile_sketch().viewer_mesh(),definition.bodies[3]);
    const auto source_z=kernel::sheet_material::cross(result.source_x,result.source_normal);
    for(auto edge:symbol_mesh.edges) {
        if(edge.construction&&!edge.dash_dot)continue;
        const auto local_point=[&](kernel::Vec3 point) {
            const auto delta=kernel::sheet_material::sub(point,result.source_origin);
            return kernel::Vec3{kernel::sheet_material::dot(delta,result.source_x),
                kernel::sheet_material::dot(delta,result.source_normal),kernel::sheet_material::dot(delta,source_z)};
        };
        for(auto& point:edge.points)point=local_point(point);
        if(edge.exact_spline)for(auto& point:edge.exact_spline->poles)point=local_point(point);
        edge.reference.semantic_key="form:symbol:from:"+std::to_string(result.definition_id.size())+":"+
            result.definition_id+":"+std::to_string(edge.reference.owner_id.size())+":"+
            edge.reference.owner_id+":"+edge.reference.semantic_key;
        edge.overlay=true;result.symbol_edges.push_back(std::move(edge));
    }
    if(definition.calculated&&!definition.calculated->empty()) {
        const auto& histories=definition.calculated->back().body_boundaries;
        if(!definition.solid_cut_supports.empty()) {
            const auto operations=part.kernel_operations();
            if(definition.calculated->back().source_fingerprint!=kernel::history_fingerprint(operations,operations.size()))
                throw std::invalid_argument("FORM definition calculation failed.");
            const auto skin=histories.find(result.shape_body),solid=histories.find(result.cut_body);
            if(skin==histories.end()||solid==histories.end()||skin->second.empty()||solid->second.empty())throw std::invalid_argument("FORM definition calculation failed.");
            result.surface_snapshot=std::make_shared<const kernel::BodyResult>(skin->second.back());
            result.solid_cut_snapshot=std::make_shared<const kernel::BodyResult>(solid->second.back());
        }else
        if(const auto body=histories.find(result.shape_body);body!=histories.end()&&!body->second.empty()) {
            const auto& surface=body->second.back();
            std::vector<kernel::HistoryOperation> local;
            for(auto operation:part.kernel_operations())if(operation.body.id==result.shape_body) {
                operation.body={};local.push_back(std::move(operation));
            }
            // A native load verifies the exact persisted definition and rebinds
            // the complete history key to the receiving platform. Its nested
            // Body keys can still contain the source platform's math results.
            // A current complete history therefore also proves this snapshot;
            // changed source operations invalidate both available proofs.
            const auto operations=part.kernel_operations();
            const bool current_definition=definition.calculated->back().source_fingerprint==
                kernel::history_fingerprint(operations,operations.size());
            if(surface.calculation_errors.empty()&&(current_definition||
                surface.source_fingerprint==kernel::history_fingerprint(local,local.size()))) {
                if(!definition.solid_opening_faces.empty())
                    result.solid_cut_snapshot=std::make_shared<const kernel::BodyResult>(surface);
                else if(!surface.kernel_faces.empty())result.surface_snapshot=std::make_shared<const kernel::BodyResult>(surface);
            }
        }
    }
    // The retained independent definition stays untouched. The explicit tool
    // calculation temporarily consumes the same owned Sketch and native IDs.
    auto profiles=definition.cut_sketches;
    if(!definition.flat_sketch.empty())profiles.push_back(definition.flat_sketch);
    for(const auto& id:profiles) {
        const auto sketch=std::ranges::find(part.sketches,id,&sketcher::Sketch::id);
        auto* feature=sketch==part.sketches.end()?nullptr:part.find_container(sketch->owner_container_id);
        if(!feature)throw std::invalid_argument("Invalid FORM definition.");
        feature->feature_kind=FeatureKind::Feature;feature->feature.type=FeatureType::Modeling;
        feature->feature.sketch_id=id;feature->combine_mode=CombineMode::Add;
        feature->feature.result_type=ProfileResultType::Solid;feature->feature.symmetric=false;
        feature->feature.sides={};
        for(auto& side:feature->feature.sides){side.operation=FeatureSideOperation::Extrusion;side.length=thickness*2;}
        // Corner profiles lie on the inner sheet planes. Cut outward through
        // each plate, retaining the curved material between those planes.
        // Ordinary planar FORM keeps its established two-sided cut.
        if(definition.cut_sketches.size()==2&&id!=definition.flat_sketch)
            feature->feature.sides[0].operation=FeatureSideOperation::None;
    }
    result.definition=std::make_shared<const std::vector<kernel::HistoryOperation>>(part.kernel_operations());
    return result;
}
} // namespace zima::document
