#include <zima/workspace/stock_measurements.hpp>
#include <zima/document/catalogue.hpp>
#include <zima/document/v_pulley_parameters.hpp>
#include "group_solid_state_calculation.hpp"
#include "legacy_fasteners.hpp"
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/workspace/flexibility_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <numbers>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/primitive_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/assembly/component_positions.hpp>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/document/thread_catalog.hpp>
#include <zima/document/feature_direction.hpp>
#include <zima/document/loft.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/pattern_dimensions.hpp>
#include <zima/document/document_copy_json.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/physical_properties.hpp>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <stdexcept>

namespace zima::workspace {
namespace {
using document::FeatureKind;
using document::FamilyColumn;
using Slots=std::map<std::string,double*>;
Slots feature_slots(document::HistoryContainer& f) {
    switch(f.feature_kind) {
    case FeatureKind::Feature: {
        Slots result{{"profile_offset",&f.feature.profile_plane_offset}};
        if(f.feature.result_type==document::ProfileResultType::Thin)result.emplace("thin_thickness",&f.feature.thin_thickness);
        for(std::size_t i=0;i<2;++i) {
            if(i==1&&f.feature.symmetric)continue;
            const auto side=f.feature.effective_side(i);const auto prefix="side"+std::to_string(i);
            if(side.operation==document::FeatureSideOperation::Extrusion&&side.extrusion_extent==document::EndCondition::Length)result.emplace(prefix+"_length",&f.feature.sides[i].length);
            if(side.operation==document::FeatureSideOperation::Revolution&&side.rotation_extent==document::FeatureRotationExtent::Angle)result.emplace(prefix+"_angle",&f.feature.sides[i].angle_degrees);
            if(side.operation==document::FeatureSideOperation::Extrusion&&f.feature.type==document::FeatureType::Modeling)result.emplace(prefix+"_draft_angle",&f.feature.sides[i].draft_angle_degrees);
            if(f.feature.type==document::FeatureType::Modeling) {
                if(side.operation==document::FeatureSideOperation::Extrusion&&side.extrusion_extent==document::EndCondition::UpTo)
                    result.emplace(prefix+"_up_to_length_correction",&f.feature.sides[i].up_to.length_correction);
                if(side.operation==document::FeatureSideOperation::Revolution&&side.rotation_extent==document::FeatureRotationExtent::UpTo)
                    result.emplace(prefix+"_up_to_angle_correction",&f.feature.sides[i].up_to.angle_correction_degrees);
            }
        }
        return result;
    }
    case FeatureKind::SheetTransition: {
        Slots result{{"end_x",&f.sheet_transition.end_position.x},{"end_y",&f.sheet_transition.end_position.y},{"end_z",&f.sheet_transition.end_position.z},{"end_rx",&f.sheet_transition.end_rotation.x},{"end_ry",&f.sheet_transition.end_rotation.y},{"end_rz",&f.sheet_transition.end_rotation.z},{"inside_radius",&f.sheet_transition.inside_radius}};
        if(f.sheet_transition.thickness_override)result.emplace("thickness",&f.sheet_transition.thickness);
        return result;
    }
    case FeatureKind::Extrusion: return {{"length_forward",&f.extrusion.length_forward},{"length_reverse",&f.extrusion.length_reverse},{"profile_offset",&f.extrusion.profile_plane_offset},{"thin_thickness",&f.extrusion.thin_thickness}};
    case FeatureKind::Revolution: return {{"angle",&f.revolution.angle_degrees},{"length_reverse",&f.revolution.angle_reverse},{"profile_offset",&f.revolution.profile_plane_offset},{"thin_thickness",&f.revolution.thin_thickness}};
    case FeatureKind::Fillet: return {{"primary",&f.edge_treatment.primary_size},{"secondary",&f.edge_treatment.secondary_size}};
    case FeatureKind::Chamfer: return {{"primary",&f.edge_treatment.primary_size},{"secondary",&f.edge_treatment.secondary_size},{"treatment_angle",&f.edge_treatment.angle_degrees}};
    case FeatureKind::SurfaceThicken: {
        Slots result{{"thickness",&f.surface_thicken.thickness}};
        if(auto& h=f.surface_thicken.hem) {
            result.emplace("hem_length",&h->developed);
            result.emplace("hem_clearance",&h->clearance);
            result.emplace("hem_angle",&h->opening);
        }
        return result;
    }
    case FeatureKind::Shell: return f.shell.thickness==0.?Slots{}:Slots{{"thickness",&f.shell.thickness}};
    case FeatureKind::Flat: return f.flat.thickness_override?Slots{{"thickness",&f.flat.thickness}}:Slots{};
    case FeatureKind::Bend: {
        Slots result{{"angle",&f.bend.angle_degrees}};
        if(!f.bend.radius_follows_thickness)result.emplace("radius",&f.bend.radius);
        return result;
    }
    case FeatureKind::LineBend: {
        Slots result{{"angle",&f.line_bend.angle_degrees},
            {"radius",&f.line_bend.radius}};
        if(f.line_bend.thickness_override)
            result.emplace("thickness",&f.line_bend.thickness);
        if(f.line_bend.k_factor_override)
            result.emplace("k_factor",&f.line_bend.k_factor);
        return result;
    }
    case FeatureKind::Holes: return {{"diameter",&f.holes.diameter}};
    case FeatureKind::Hole: return {{"diameter",&f.hole.diameter},{"bore_length",&f.hole.bore_length},{"entrance_chamfer",&f.hole.entrance_chamfer},{"exit_chamfer",&f.hole.exit_chamfer},{"drill_point_angle",&f.hole.drill_point_angle_degrees},{"thread_diameter",&f.hole.thread_nominal_diameter},{"thread_pitch",&f.hole.thread_pitch},{"thread_length",&f.hole.thread_length}};
    case FeatureKind::Thread: return {{"bore_diameter",&f.thread.nominal_diameter},{"bore_length",&f.thread.bore_length},{"thread_length",&f.thread.length_forward},{"length_reverse",&f.thread.length_reverse},{"chamfer_depth",&f.thread.chamfer_depth},{"chamfer_angle",&f.thread.chamfer_angle_degrees},{"drill_point_angle",&f.hole.drill_point_angle_degrees}};
    case FeatureKind::ShaftThread: return {{"root_diameter",&f.shaft_thread.root_diameter},{"length",&f.shaft_thread.length}};
    case FeatureKind::Sweep2D: return {{"thickness",&f.sweep2d.thickness}};
    case FeatureKind::Sweep3D: return {{"thickness",&f.sweep3d.thickness}};
    case FeatureKind::Loft: return {{"thickness",&f.loft.thickness}};
    case FeatureKind::HelicalSweep: return {{"pitch",&f.helical.pitch},{"thickness",&f.helical.thickness}};
    case FeatureKind::DrillPoint: return {{"angle",&f.drill_point.included_angle_degrees}};
    default: return {};
    }
}
// Owned Loft placements use the existing placement editor in the parent-local frame.
template<class Visitor> void loft_placement_values(const document::PartDocument& doc,
    const document::HistoryContainer& parent,Visitor visit) {
    if(parent.feature_kind!=FeatureKind::Loft)return;
    const auto carrier=document::loft_sketch_editor_carrier(parent);
    const auto source=doc.construction_reference_geometry_for(parent.id,doc.history_origin_reference_geometry_before(parent.id));
    for(std::size_t i=0;i<parent.loft.sketches.size();++i) {
        const auto& owned=parent.loft.sketches[i];if(!owned.sketch_feature)continue;
        const auto& f=*owned.sketch_feature;const auto& p=f.placement;
        const auto geometry=document::general_surface_boundary_reference_geometry(carrier,i,source);
        const auto add=[&](const std::string& key,double value,bool angular=false) {
            auto trial=p;
            const bool writable=assign_placement_dimension(trial,geometry,key,value);
            visit(f.id,f.name,"parameter:placement:"+key,value,angular,writable);
        };
        add("x",p.x);add("y",p.y);add("z",p.z);
        const std::array<double,3> absolute{p.absolute_rotation_x,p.absolute_rotation_y,p.absolute_rotation_z};
        const std::array<double,3> correction{p.rotation_offset_x,p.rotation_offset_y,p.rotation_offset_z};
        for(std::size_t axis=0;axis<3;++axis)
            add(std::string("rotation_")+"xyz"[axis],placement_angle_uses_reference_correction(p.references,geometry,{p.x,p.y,p.z},axis)?correction[axis]:absolute[axis],true);
        std::size_t index=0;
        for(const auto& ref:p.references)if(!ref.orientation_only&&(!ref.owner_id.empty()||!ref.semantic_key.empty()))
            add("reference_offset:"+std::to_string(index++),ref.offset);
        visit(f.id,f.name,"parameter:profile_offset",f.feature.profile_plane_offset,false,!f.value_locks.contains("profile_offset"));
    }
}
std::string number(double value) {
    char buffer[64];
    const auto [end,error]=std::to_chars(std::begin(buffer),std::end(buffer),value);
    if(error!=std::errc{}||!std::isfinite(value))throw std::invalid_argument("Family dimensions must be finite numbers.");
    return {buffer,end};
}
double native_number(const std::string& text) {
    double value{};const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value);
    if(error!=std::errc{}||end!=text.data()+text.size()||!std::isfinite(value))
        throw std::invalid_argument("Family dimensions must be finite numbers.");
    return value;
}
bool has_feature_solid(const document::HistoryContainer& f) {
    return f.feature_kind!=FeatureKind::Sketch &&
        f.feature_kind!=FeatureKind::SheetFromBody &&
        f.feature_kind!=FeatureKind::SheetProfile;
}
// Only a complete standard metric coarse thread has an unambiguous
// catalogue selection by nominal diameter. Preserve custom and fine sizes.
const document::ThreadCatalogSize* coarse_metric(double diameter) {
    const auto& sizes=document::thread_catalog("metric");
    const auto found=std::ranges::find_if(sizes,[&](const auto& size) {
        return size.preferred&&std::abs(size.nominal_diameter-diameter)<1.e-9;
    });
    return found==sizes.end()?nullptr:&*found;
}
bool family_opening_size(const document::HistoryContainer& f) {
    const auto& t=f.thread;
    if(f.feature_kind!=FeatureKind::Thread||!t.enabled||t.standard!=document::ThreadStandard::Metric||
        t.custom_profile_diameter||f.value_locks.contains("thread_designation")||
        f.value_locks.contains("pitch")||f.value_locks.contains("bore_diameter"))return false;
    const auto* size=coarse_metric(t.nominal_diameter);
    return size&&size->designation==t.designation&&std::abs(size->pitch-t.pitch)<1.e-9&&
        std::abs(size->internal_root_diameter-t.profile_diameter)<1.e-9;
}
bool family_thread_size(const document::HistoryContainer& f) {
    const auto& t=f.shaft_thread;
    if(f.feature_kind!=FeatureKind::ShaftThread||t.standard!=document::ThreadStandard::Metric||
        f.value_locks.contains("nominal_diameter")||f.value_locks.contains("pitch")||
        f.value_locks.contains("root_diameter")||f.value_locks.contains("designation"))return false;
    const auto* size=coarse_metric(t.nominal_diameter);
    return size&&size->designation==t.designation&&std::abs(size->pitch-t.pitch)<1.e-9&&
        std::abs(size->external_root_diameter-t.root_diameter)<1.e-9;
}
// Fine series require a paired nominal size and pitch. Match the complete
// catalog row and its derived root, so a custom thread cannot become a preset.
const document::ThreadCatalogSize* fine_metric(const document::HistoryContainer& f) {
    const bool shaft=f.feature_kind==FeatureKind::ShaftThread;
    if(!shaft&&f.feature_kind!=FeatureKind::Thread)return nullptr;
    if(f.value_locks.contains("pitch")||f.value_locks.contains("nominal_diameter")||
       f.value_locks.contains("bore_diameter")||f.value_locks.contains("thread_designation")||
       f.value_locks.contains("designation")||f.value_locks.contains("root_diameter"))return nullptr;
    const auto& outer=f.shaft_thread;
    const auto& inner=f.thread;
    if((shaft?outer.standard:inner.standard)!=document::ThreadStandard::Metric||
        (!shaft&&(!inner.enabled||inner.custom_profile_diameter)))return nullptr;
    const auto& sizes=document::thread_catalog("metric");
    for(const auto& size:sizes)if(!size.preferred&&size.designation==(shaft?outer.designation:inner.designation)&&
        std::abs(size.nominal_diameter-(shaft?outer.nominal_diameter:inner.nominal_diameter))<1.e-9&&
        std::abs(size.pitch-(shaft?outer.pitch:inner.pitch))<1.e-9&&
        std::abs(shaft?size.external_root_diameter-outer.root_diameter:size.internal_root_diameter-inner.profile_diameter)<1.e-9)
        return &size;
    return nullptr;
}
template<class Doc> void add_feature_references(std::vector<FamilyReference>& out,const Doc& doc,document::HistoryContainer f) {
    if(!f.mech_gear_binding.parent_id.empty())return;
    if(has_feature_solid(f)||f.feature_kind==FeatureKind::Sketch)out.push_back({{"feature",f.id,{}},f.name,f.name,f.suppressed?"no":"yes"});
    const auto add=[&](const std::string& key,double value) {
        if(f.value_locks.contains(key))return;
        const auto semantic="parameter:"+key;
        const auto name=doc.dimension_identifiers.identifier(f.id,semantic);
        if(!name.empty())out.push_back({{"dimension",f.id,semantic},name,f.name,number(value)});
    };
    if(f.feature_kind==FeatureKind::MechVPulley){
        for(const auto& p:document::v_pulley_parameter_values(f))if(p.writable)add(p.key,p.value);
    }else if(f.feature_kind==FeatureKind::MechGear){
        for(const auto& p:document::gear_parameter_values(f))if(p.writable)add(p.key,p.value);
    }else if(primitive_definition(f.feature_kind))for(const auto& [key,value]:primitive_dimensions(f))add(key,value);
    else for(const auto& [key,value]:feature_slots(f))add(key,*value);
    if(f.feature_kind==FeatureKind::SurfaceThicken&&f.surface_thicken.hem)add("hem_stage",f.surface_thicken.hem->stage);
    if(const auto* fine=fine_metric(f)) {
        add(f.feature_kind==FeatureKind::Thread?"thread_designation":"nominal_diameter",fine->nominal_diameter);
        add("pitch",fine->pitch);
    }
    if(family_opening_size(f))add("thread_designation",f.thread.nominal_diameter);
    if(family_thread_size(f))add("nominal_diameter",f.shaft_thread.nominal_diameter);
    if(f.feature_kind==FeatureKind::Feature&&(f.feature.type==document::FeatureType::Axis||f.feature.type==document::FeatureType::Modeling))
        add("direction",document::feature_direction(f.feature));
    if(f.feature_kind==FeatureKind::Sketch || f.feature_kind==FeatureKind::Holes ||
            f.feature_kind==FeatureKind::Bend||
            f.feature_kind==FeatureKind::LineBend)
        for(const auto& sketch:doc.sketches)if(sketch.owner_container_id==f.id)add("profile_offset",sketch.plane_offset);
}
template<class Doc> void add_sketch_references(std::vector<FamilyReference>& out,const Doc& doc,const sketcher::Sketch& sketch) {
    for(const auto& dimension:sketch.dimensions) {
        const auto key="dimension:"+dimension.id;
        const auto name=doc.dimension_identifiers.identifier(sketch.id,key);
        if(!name.empty() && dimension.driving && !dimension.suppressed && !dimension.locked)out.push_back({{"dimension",sketch.id,key},name,sketch.name,number(sketcher::dimension_display_value(dimension,sketch.plane))});
    }
    for(const auto& radius:sketch.corner_radii) {
        const auto key="corner_dimension:"+radius.id;
        const auto name=doc.dimension_identifiers.identifier(sketch.id,key);
        if(!name.empty())out.push_back({{"dimension",sketch.id,key},name,sketch.name,number(radius.radius)});
    }
}
void assign_feature(document::HistoryContainer& f,const std::string& key,double value) {
    if(!f.mech_gear_binding.parent_id.empty())throw std::invalid_argument("The family dimension is not editable.");
    if(f.feature_kind==FeatureKind::MechVPulley){document::assign_v_pulley_parameter(f,key,value);return;}
    if(f.feature_kind==FeatureKind::MechGear){document::assign_gear_parameter(f,key,value);return;}
    if(f.feature_kind==FeatureKind::DerivedCopy&&document::assign_pattern_dimension(f.derived_copy,key,value))return;
    if(f.value_locks.contains(key))throw std::invalid_argument("The family dimension is locked.");
    if(f.feature_kind==FeatureKind::SurfaceThicken&&f.surface_thicken.hem&&key=="hem_stage"){
        if(value!=1&&value!=2&&value!=3)throw std::invalid_argument("Invalid hem stage.");
        f.surface_thicken.hem->stage=static_cast<int>(value);
        return;
    }
    if(f.feature_kind==FeatureKind::Thread&&key=="thread_designation") {
        const auto* size=coarse_metric(value);
        if(!size||!family_opening_size(f))throw std::invalid_argument("The requested thread designation is not in this catalog.");
        document::select_opening_thread_size(f,document::ThreadStandard::Metric,*size);
        return;
    }
    if(f.feature_kind==FeatureKind::ShaftThread&&key=="nominal_diameter") {
        const auto* size=coarse_metric(value);
        if(!size||!family_thread_size(f))throw std::invalid_argument("The requested thread designation is not in this catalog.");
        document::select_shaft_thread_size(f,document::ThreadStandard::Metric,*size);
        return;
    }
    if(f.feature_kind==FeatureKind::Feature&&key=="direction") {
        if(!document::set_feature_direction(f.feature,value))throw std::invalid_argument(document::feature_direction_error);
        return;
    }
    if(primitive_definition(f.feature_kind)){assign_primitive_dimensions(f,{{key,value}});return;}
    auto slots=feature_slots(f);const auto found=slots.find(key);
    if(found==slots.end())throw std::invalid_argument("The family dimension is not editable.");
    const bool zero_bend_angle=((f.feature_kind==FeatureKind::Bend&&
        (key=="angle"||key=="radius"))||
        (f.feature_kind==FeatureKind::LineBend&&key=="angle"))&&value==0;
    const bool up_to_correction=f.feature_kind==FeatureKind::Feature&&(key.ends_with("_up_to_length_correction")||key.ends_with("_up_to_angle_correction"));
    const bool signed_value=key=="profile_offset"||key.ends_with("draft_angle")||up_to_correction||(f.feature_kind==FeatureKind::SheetTransition&&key.starts_with("end_"));
    const bool zero_line_bend_k=f.feature_kind==FeatureKind::LineBend&&
        key=="k_factor"&&value==0;
    if(!signed_value && value<=0&&!zero_bend_angle&&!zero_line_bend_k)
        throw std::invalid_argument("Family feature dimensions must be positive.");
    if(key.ends_with("draft_angle")&&std::abs(value)>=90)throw std::invalid_argument("Draft angle must be between -90 and 90 degrees.");
    if(up_to_correction&&key.ends_with("_angle_correction")&&std::abs(value)>=360)
        throw std::invalid_argument("The family angle is outside its allowed range.");
    if(f.feature_kind==FeatureKind::Feature&&(key=="side0_angle"||key=="side1_angle")) {
        const auto side=key=="side0_angle"?0:1;
        const bool twist=f.feature.sides[side].operation==document::FeatureSideOperation::Twist;
        if(value>(twist?36000:360))throw std::invalid_argument(twist?
            "The family angle is outside its allowed range.":"Revolution angle must be in (0, 360]");
    }
    if((f.feature_kind==FeatureKind::Revolution&&(key=="angle"||key=="length_reverse")&&value>360) ||
        ((f.feature_kind==FeatureKind::Bend||
          f.feature_kind==FeatureKind::LineBend)&&key=="angle"&&value>180) ||
        (f.feature_kind==FeatureKind::LineBend&&key=="k_factor"&&value>1) ||
        (key=="treatment_angle"&&value>=90) || ((key=="drill_point_angle"||key=="chamfer_angle")&&value>=180))
        throw std::invalid_argument("The family angle is outside its allowed range.");
    *found->second=value;
}
bool assign_sketch(sketcher::Sketch& sketch,const FamilyColumn& binding,double value) {
    if(sketch.id!=binding.owner_id)return false;
    if(binding.semantic_key.starts_with("dimension:")) {
        if(!sketch.set_dimension_value(binding.semantic_key.substr(10),value))throw std::invalid_argument("The family Sketch dimension cannot be solved.");
    } else if(binding.semantic_key.starts_with("corner_dimension:")) {
        const auto found=std::ranges::find(sketch.corner_radii,binding.semantic_key.substr(17),&sketcher::SketchCornerRadius::id);
        if(found==sketch.corner_radii.end()||value<=0)throw std::invalid_argument("Invalid family corner radius.");
        static_cast<void>(sketch.add_corner_fillet(found->first_segment_id,found->second_segment_id,value));
    } else return false;
    return true;
}
template<class Doc> bool assign_dimension(Doc& doc,const FamilyColumn& binding,double value) {
    if constexpr(requires {doc.flexibility;}) {
        for(auto& definition:doc.flexibility)if(definition.id==binding.owner_id) {
            const bool lower=binding.semantic_key=="parameter:flexibility_lower";
            if(!lower&&binding.semantic_key!="parameter:flexibility_upper")return false;
            auto& limit=lower?definition.lower:definition.upper;
            if(!limit)return false;
            if(!std::isfinite(value)||(lower?value>0:value<0))
                throw std::invalid_argument("Invalid flexibility definition or nominal range");
            limit=value;return true;
        }
    }
    if(binding.semantic_key.starts_with("parameter:pattern:")) {
        const auto key=binding.semantic_key.substr(10);
        if constexpr(requires {doc.body_history;}) {
            if(const auto* body=doc.body_history.find(binding.owner_id);body&&body->derived_copy) {
                auto next=*body;
                if(!document::assign_pattern_dimension(*next.derived_copy,key,value))return false;
                doc.body_history.update_body(std::move(next));return true;
            }
        } else if(auto* component=doc.find_occurrence(binding.owner_id);component&&component->derived_copy)
            return document::assign_pattern_dimension(*component->derived_copy,key,value);
    }
    if constexpr(requires {doc.history;}) {
        if(binding.semantic_key.starts_with("parameter:placement:rotation_"))
            for(auto& plane:doc.constructions)if(plane.id==binding.owner_id&&
                plane.kind==document::ConstructionKind::Plane&&plane.references.empty()) {
                return assign_placement_dimension(plane,{},binding.semantic_key.substr(20),value);
            }
        for(auto& f:doc.history)if(f.id==binding.owner_id && binding.semantic_key.starts_with("parameter:")) {
            const auto key=binding.semantic_key.substr(10);
            if(key=="profile_offset" && (f.feature_kind==FeatureKind::Sketch||
                    f.feature_kind==FeatureKind::Holes||
                    f.feature_kind==FeatureKind::Bend||
                    f.feature_kind==FeatureKind::LineBend)) {
                for(auto& sketch:doc.sketches)if(sketch.owner_container_id==f.id){sketch.plane_offset=value;return true;}
                throw std::invalid_argument("The family profile Sketch is missing.");
            }
            assign_feature(f,key,value);
            if(key=="profile_offset")for(auto& sketch:doc.sketches)if(sketch.owner_container_id==f.id)sketch.plane_offset=value;
            return true;
        }
    } else {
        for(auto& cut:doc.cuts)if(cut.definition.id==binding.owner_id&&binding.semantic_key.starts_with("parameter:")) {
            assign_feature(cut.definition,binding.semantic_key.substr(10),value);return true;
        }
    }
    if constexpr(requires {doc.history;})for(auto& parent:doc.history)if(parent.feature_kind==FeatureKind::Loft) {
        const auto carrier=document::loft_sketch_editor_carrier(parent);
        for(std::size_t i=0;i<parent.loft.sketches.size();++i) {
            auto& owned=parent.loft.sketches[i];if(!owned.sketch_feature||owned.sketch_feature->id!=binding.owner_id)continue;
            auto& f=*owned.sketch_feature;
            if(binding.semantic_key=="parameter:profile_offset") {
                if(f.value_locks.contains("profile_offset"))throw std::invalid_argument("The family dimension is locked.");
                f.feature.profile_plane_offset=value;
                auto sketch=sketcher::Sketch::from_serialized(owned.sketch_serialized);sketch.plane_offset=value;owned.sketch_serialized=sketch.serialized();
            } else if(binding.semantic_key.starts_with("parameter:placement:")) {
                const auto source=doc.construction_reference_geometry_for(parent.id,doc.history_origin_reference_geometry_before(parent.id));
                const auto geometry=document::general_surface_boundary_reference_geometry(carrier,i,source);
                if(!assign_placement_dimension(f.placement,geometry,binding.semantic_key.substr(20),value))
                    throw std::invalid_argument("The family dimension is not editable.");
            } else continue;
            const auto source=doc.construction_reference_geometry_for(parent.id,doc.history_origin_reference_geometry_before(parent.id));
            document::resolve_loft_sketches(parent,source);return true;
        }
    }
    for(auto& sketch:doc.sketches)if(assign_sketch(sketch,binding,value))return true;
    bool changed=false;
    if constexpr(requires {doc.history;})for(auto& f:doc.history)document::visit_feature_sketches(f,[&](auto& serialized,std::size_t stage){
        auto sketch=sketcher::Sketch::from_serialized(serialized);
        if(assign_sketch(sketch,binding,value)){
            if(f.feature_kind==FeatureKind::Bend) {
                const auto start=std::ranges::find(doc.sketches,f.bend.sketch_id,&sketcher::Sketch::id);
                if(start==doc.sketches.end())throw std::invalid_argument("Bend start profile is missing.");
                document::accept_bend_sketch(f,*start,stage,std::move(sketch),document::sheet_metal_defaults(doc));
            } else serialized=sketch.serialized();
            changed=true;
        }
    });
    return changed;
}
void presence(document::PartDocument& doc,const FamilyColumn& binding,bool present) {
    if(binding.kind=="feature") {
        auto* f=doc.find_container(binding.owner_id);if(!f)throw std::invalid_argument("Family feature no longer exists.");f->suppressed=!present;return;
    }
    if(binding.kind=="body") {
        if(!present&&doc.body_history.active_body_id()==binding.owner_id)doc.body_history.activate({});
        if(const auto* body=doc.body_history.find(binding.owner_id)) {
            auto value=*body;value.suppressed=!present;doc.body_history.update_body(std::move(value));
        } else if(const auto* operation=doc.body_history.find_boolean(binding.owner_id)) {
            auto value=*operation;value.suppressed=!present;doc.body_history.update_boolean(std::move(value));
        } else throw std::invalid_argument("Family Body no longer exists.");
        return;
    }
    throw std::invalid_argument("Invalid Part family presence reference.");
}
const assembly::FrameDefinition& bound_frame(const assembly::AssemblyDocument& doc,const std::string& id) {
    const auto it=std::ranges::find(doc.frames,id,&assembly::FrameDefinition::id);
    if(it==doc.frames.end()||it->route)throw std::invalid_argument("Remove the frame from the Family Table first.");
    return *it;
}
void presence(assembly::AssemblyDocument& doc,const FamilyColumn& binding,bool present) {
    if(binding.kind=="component") {auto* c=doc.find_occurrence(binding.owner_id);if(!c)throw std::invalid_argument("Family component no longer exists.");c->suppressed=!present;return;}
    if(binding.kind=="feature")for(auto& cut:doc.cuts)if(cut.definition.id==binding.owner_id){cut.definition.suppressed=!present;return;}
    if(binding.kind=="feature")for(auto& weld:doc.welds)if(weld.id==binding.owner_id){
        weld.suppressed=!present;
        if(!present)weld.invalidate();
        return;
    }
    throw std::invalid_argument("Invalid Assembly family presence reference.");
}

template<class Doc> const auto& bound_group(const Doc& doc,const std::string& id) {
    const auto it=std::ranges::find(doc.feature_groups,id,&document::FeatureGroup::id);
    if(it==doc.feature_groups.end())throw std::invalid_argument("Invalid feature group.");
    return *it;
}
template<class Doc> std::set<std::string> group_mask(const Doc& doc,const document::FamilyTable& table,
                                                   const document::FamilyInstance& row) {
    std::set<std::string> masked;
    for(const auto& [name,binding]:table.bindings)if(binding.kind=="group"){
        const auto& group=bound_group(doc,binding.owner_id);
        const auto cell=row.values.find(name);
        if(cell==row.values.end()||cell->second!="no")continue;
        for(const auto& id:group.members){
            if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>){
                const auto frame=std::ranges::find(doc.frames,id,&assembly::FrameDefinition::id);
                if(frame!=doc.frames.end()){
                    for(const auto& p:frame->positions)masked.insert(p.occurrence);
                    continue;
                }
            }
            masked.insert(id);
        }
    }
    return masked;
}
document::FamilyColumn member_presence(const document::PartDocument& doc,const std::string& id) {
    return {doc.find_container(id)?"feature":"body",id,{}};
}
document::FamilyColumn member_presence(const assembly::AssemblyDocument& doc,const std::string& id) {
    return {doc.find_occurrence(id)?"component":"feature",id,{}};
}
const document::ThreadCatalogSize* family_pair(const document::HistoryContainer& f,
        const document::FamilyTable& table,const document::FamilyInstance& row) {
    std::optional<double> diameter,pitch;
    for(const auto& [key,ref]:table.bindings)if(ref.owner_id==f.id&&ref.kind=="dimension") {
        const auto it=row.values.find(key);
        if(it==row.values.end()||it->second.empty())continue;
        if(ref.semantic_key=="parameter:pitch")pitch=native_number(it->second);
        if(ref.semantic_key=="parameter:nominal_diameter"||ref.semantic_key=="parameter:thread_designation")
            diameter=native_number(it->second);
    }
    if(!diameter&&!pitch)return nullptr;
    if(diameter&&pitch)for(const auto& size:document::thread_catalog("metric"))
        if(!size.preferred&&std::abs(size.nominal_diameter-*diameter)<1.e-9&&std::abs(size.pitch-*pitch)<1.e-9)
            return &size;
    throw std::invalid_argument("The requested thread designation is not in this catalog.");
}
template<class Doc> void apply(Doc& doc,const document::FamilyTable& table,const document::FamilyInstance& row) {
    // An unset positive override inherits the actual dimension of this row.
    // Leave explicit inputs, formulas and unrelated Family columns alone.
    if(doc.relations.find("input")!=std::string::npos) {
        for(const auto& input:document::catalogue_inputs(doc.relations,row.values)) {
            const auto& key=input.default_dimension;
            const auto value=row.values.find(key);
            if(key.empty()||value==row.values.end()||value->second.empty()||
               !table.bindings.contains(key)||table.bindings.at(key).kind!="dimension"||
               !doc.user_parameters.contains(input.name)||doc.user_parameters.at(input.name)!="0")continue;
            const auto scale=input.angle?(doc.document_units.at("Angle")=="rad"?180./std::numbers::pi:1.):
                document::length_unit_mm(doc.document_units.at("Length"));
            const auto initial=number(native_number(value->second)/scale);
            doc.user_parameters[input.name]=initial;
            doc.user_parameter_values[input.name][""]=initial;
        }
    }
    // Dimension values are applied before presence, independent of column order.
    for(const auto& [name,binding]:table.bindings)if(binding.kind=="dimension") {
        const auto value=row.values.find(name);if(value==row.values.end()||value->second.empty())continue;
        if constexpr(std::is_same_v<Doc,document::PartDocument>) {
            if(binding.semantic_key=="parameter:pitch"||binding.semantic_key=="parameter:nominal_diameter"||
                binding.semantic_key=="parameter:thread_designation") {
                if(auto* f=doc.find_container(binding.owner_id);f&&fine_metric(*f)) {
                    const auto* size=family_pair(*f,table,row);
                    if(binding.semantic_key!="parameter:pitch") {
                        if(f->feature_kind==FeatureKind::Thread)
                            document::select_opening_thread_size(*f,document::ThreadStandard::Metric,*size);
                        else document::select_shaft_thread_size(*f,document::ThreadStandard::Metric,*size);
                    }
                    continue;
                }
            }
        }
        if(!assign_dimension(doc,binding,native_number(value->second)))throw std::invalid_argument("Family dimension no longer exists.");
    }
    for(const auto& [name,binding]:table.bindings)if(binding.kind!="dimension"&&binding.kind!="frame"&&binding.kind!="group") {
        const auto value=row.values.find(name);
        if(value==row.values.end()||value->second.empty())continue;
        if(binding.kind=="position") {
            if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>) {
                auto* component=doc.find_occurrence(binding.owner_id);
                if(!component)throw std::invalid_argument("Family component no longer exists.");
                assembly::recall_position(*component,value->second);
            } else throw std::invalid_argument("Invalid family column reference.");
        } else presence(doc,binding,value->second=="yes");
    }
    // Apply the frame mask last. Yes and inheritance keep the individual
    // flags, including any component columns. No covers all current pieces.
    for(const auto& [name,binding]:table.bindings)if(binding.kind=="frame") {
        if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>) {
            const auto& frame=bound_frame(doc,binding.owner_id);
            const auto it=row.values.find(name);
            if(it==row.values.end()||it->second!="no")continue;
            std::set<std::string> pieces;
            for(const auto& p:frame.positions)pieces.insert(p.occurrence);
            for(auto& c:doc.components)if(pieces.contains(c.occurrence_id))c.suppressed=true;
        } else throw std::invalid_argument("Invalid family column reference.");
    }
    // A group masks individual choices for this row only. Yes and an empty
    // cell leave the individual feature, body and component settings intact.
    for(const auto& id:group_mask(doc,table,row))presence(doc,member_presence(doc,id),false);
    doc.name=row.name;doc.family_table=document::serialize_family_table({});
    doc.user_parameters["name"]=row.name;doc.user_parameter_values["name"][""]=row.name;
}
}

bool assign_driving_dimension(document::PartDocument& doc,const document::FamilyColumn& binding,double value) {
    return assign_dimension(doc,binding,value);
}

namespace {
template<class Doc> std::map<std::string,RelationDimension> dimension_inputs(const Doc& doc) {
    std::map<std::string,RelationDimension> result;
    const double length=document::length_unit_mm(doc.document_units.at("Length"));
    const double angle=doc.document_units.at("Angle")=="rad"?180./std::numbers::pi:1.;
    const auto add=[&](const std::string& owner,const std::string& key,double native,bool angular,bool writable,bool count=false) {
        const auto name=doc.dimension_identifiers.identifier(owner,key);if(name.empty())return;
        const double scale=count?1.:angular?angle:length;
        result[name]={{"dimension",owner,key},{{native/scale,count?std::array<int,3>{}:angular?std::array<int,3>{0,1,0}:std::array<int,3>{1,0,0}},writable},scale};
    };
    const auto pattern=[&](const std::string& owner,const document::DerivedCopyParameters& copy) {
        for(const auto& d:document::pattern_dimension_values(copy))add(owner,"parameter:"+d.key,d.value,d.angular,d.writable,d.count);
    };
    const auto feature=[&](document::HistoryContainer f) {
        // Generated members are driven exclusively by their gear definition.
        if(!f.mech_gear_binding.parent_id.empty())return;
        if(f.feature_kind==FeatureKind::MechVPulley){
            for(const auto& p:document::v_pulley_parameter_values(f))add(f.id,"parameter:"+p.key,p.value,
                p.quantity==document::DimensionQuantity::Angle,p.writable&&!f.value_locks.contains(p.key),
                p.quantity==document::DimensionQuantity::Scalar);
            return;
        }
        if(f.feature_kind==FeatureKind::MechGear){
            for(const auto& p:document::gear_parameter_values(f))add(f.id,"parameter:"+p.key,p.value,
                p.quantity==document::DimensionQuantity::Angle,p.writable&&!f.value_locks.contains(p.key),
                p.quantity==document::DimensionQuantity::Scalar);
            return;
        }
        if(f.feature_kind==FeatureKind::Feature&&(f.feature.type==document::FeatureType::Axis||f.feature.type==document::FeatureType::Modeling))
            add(f.id,"parameter:direction",document::feature_direction(f.feature),false,!f.value_locks.contains("direction"),true);
        if(f.feature_kind==FeatureKind::DerivedCopy)pattern(f.id,f.derived_copy);
        const auto slot=[&](const std::string& key,double value) {
            const bool angular=key.find("angle")!=std::string::npos||key=="end_rx"||key=="end_ry"||key=="end_rz"||(f.feature_kind==FeatureKind::Revolution&&key=="length_reverse");
            add(f.id,"parameter:"+key,value,angular,!f.value_locks.contains(key)&&f.mech_gear_binding.parent_id.empty());
        };
        if(primitive_definition(f.feature_kind))for(const auto& [key,value]:primitive_dimensions(f))slot(key,value);
        else for(const auto& [key,value]:feature_slots(f))slot(key,*value);
        if(f.feature_kind==FeatureKind::SurfaceThicken&&f.surface_thicken.hem)
            add(f.id,"parameter:hem_stage",f.surface_thicken.hem->stage,false,!f.value_locks.contains("hem_stage"),true);
        if(f.feature_kind==FeatureKind::ShaftThread) {
            add(f.id,"parameter:nominal_diameter",f.shaft_thread.nominal_diameter,false,false);
            add(f.id,"parameter:pitch",f.shaft_thread.pitch,false,false);
        }
        if(f.feature_kind==FeatureKind::Thread&&f.thread.enabled) {
            // Catalog choices are observable in Relations, never assignable
            // scalar substitutes for selecting a complete thread size.
            add(f.id,"parameter:thread_designation",f.thread.nominal_diameter,false,false);
            add(f.id,"parameter:pitch",f.thread.pitch,false,false);
        }
        if(f.feature_kind==FeatureKind::Sketch||f.feature_kind==FeatureKind::Holes||
                f.feature_kind==FeatureKind::Bend||
                f.feature_kind==FeatureKind::LineBend)
            for(const auto& sketch:doc.sketches)if(sketch.owner_container_id==f.id)slot("profile_offset",sketch.plane_offset);
    };
    const auto sketch=[&](const sketcher::Sketch& s) {
        using K=sketcher::DimensionKind;
        for(const auto& d:s.dimensions) {
            const bool angular=d.kind==K::Angle||d.kind==K::AngleBetween||d.kind==K::AngleThreePoint||d.kind==K::AngleSymmetric||d.kind==K::EllipseRotation;
            add(s.id,"dimension:"+d.id,sketcher::dimension_display_value(d,s.plane),angular,d.driving&&!d.suppressed&&!d.locked);
            const auto name=doc.dimension_identifiers.identifier(s.id,"dimension:"+d.id);
            if(result.contains(name))result.at(name).input.calculated=!d.driving;
        }
        for(const auto& r:s.corner_radii)add(s.id,"corner_dimension:"+r.id,r.radius,false,true);
    };
    if constexpr(requires{doc.history;})for(const auto& f:doc.history){feature(f);document::visit_feature_sketches(f,[&](const auto& data,std::size_t){sketch(sketcher::Sketch::from_serialized(data));});}
    else for(const auto& cut:doc.cuts)feature(cut.definition);
    if constexpr(requires {doc.history;})for(const auto& f:doc.history)
        loft_placement_values(doc,f,[&](const auto& owner,const auto&,const auto& key,double value,bool angular,bool writable){add(owner,key,value,angular,writable);});
    // Independent datum planes already have stable angle identifiers. Leave
    // reference-driven orientations to their existing placement solver.
    if constexpr(requires {doc.history;})for(const auto& plane:doc.constructions) {
        if(plane.kind!=document::ConstructionKind::Plane||!plane.references.empty())continue;
        const auto rotation=plane.absolute_rotation;
        const std::array values{rotation.x,rotation.y,rotation.z};
        for(unsigned i=0;i<3;++i) {
            const auto key=std::string("rotation_")+"xyz"[i];
            auto trial=plane;
            add(plane.id,"parameter:placement:"+key,values[i],true,assign_placement_dimension(trial,{},key,values[i]));
        }
    }
    for(const auto& s:doc.sketches)sketch(s);
    if constexpr(requires {doc.flexibility;})for(const auto& definition:doc.flexibility) {
        const bool angular=definition.kind!=mechanisms::FlexibilityKind::HelicalSpring&&definition.kind!=mechanisms::FlexibilityKind::Hose;
        if(definition.lower)add(definition.id,"parameter:flexibility_lower",*definition.lower,angular,true);
        if(definition.upper)add(definition.id,"parameter:flexibility_upper",*definition.upper,angular,true);
    }
    if constexpr(requires{doc.body_history;}) {
        for(const auto& body:doc.body_history.bodies())if(body.derived_copy)pattern(body.scope.id,*body.derived_copy);
    } else for(const auto& c:doc.components)if(c.derived_copy)pattern(c.occurrence_id,*c.derived_copy);
    return result;
}
template<class Doc> void dimension_units(std::vector<FamilyReference>& references,const Doc& doc) {
    const auto dimensions=dimension_inputs(doc);
    for(auto& reference:references)if(reference.binding.kind=="dimension") {
        const auto found=dimensions.find(reference.name);
        if(found==dimensions.end()||found->second.binding!=reference.binding)continue;
        const auto& dimension=found->second;
        reference.native_scale=dimension.native_scale;
        if(dimension.input.value.units==std::array<int,3>{1,0,0})reference.unit=doc.document_units.at("Length");
        else if(dimension.input.value.units==std::array<int,3>{0,1,0})reference.unit=doc.document_units.at("Angle");
    }
}
}
std::map<std::string,RelationDimension> relation_dimensions(const document::PartDocument& doc){return dimension_inputs(doc);}
std::map<std::string,RelationDimension> relation_dimensions(const assembly::AssemblyDocument& doc){return dimension_inputs(doc);}
void apply_family_variant(document::PartDocument& doc,const document::FamilyTable& table,const document::FamilyInstance& row) { apply(doc,table,row); }
bool assign_driving_dimension(assembly::AssemblyDocument& doc,const document::FamilyColumn& binding,double value) {
    return assign_dimension(doc,binding,value);
}

std::vector<FamilyReference> family_references(const Workspace& live,const std::string& id) {
    std::vector<FamilyReference> out;
    const auto groups=[&](const auto& doc){
        for(const auto& group:doc.feature_groups){
            const auto label="Group "+std::to_string(group.number);
            out.push_back({{"group",group.id,{}},label,label,"yes"});
        }
    };
    if(const auto* state=live.open_part(id)) {
        const auto& doc=state->session.document();
        groups(doc);
        for(const auto& body:doc.body_history.bodies()) {
            const bool present=!body.suppressed;
            out.push_back({{"body",body.scope.id,{}},body.name,body.name,present?"yes":"no"});
        }
        for(const auto& id:doc.body_history.order())if(const auto* body=doc.body_history.find_boolean(id))
            out.push_back({{"body",id,{}},body->name,body->name,body->suppressed?"no":"yes"});
        for(const auto& f:doc.history) {
            add_feature_references(out,doc,f);
            loft_placement_values(doc,f,[&](const auto& owner,const auto& label,const auto& key,double value,bool,bool writable) {
                const auto name=doc.dimension_identifiers.identifier(owner,key);
                if(writable&&!name.empty())out.push_back({{"dimension",owner,key},name,label,number(value)});
            });
            document::visit_feature_sketches(f,[&](const auto& serialized,std::size_t){add_sketch_references(out,doc,sketcher::Sketch::from_serialized(serialized));});
        }
        for(const auto& sketch:doc.sketches)add_sketch_references(out,doc,sketch);
        for(const auto& definition:doc.flexibility)for(bool lower:{true,false}) {
            const auto& value=lower?definition.lower:definition.upper;if(!value)continue;
            const std::string key=lower?"parameter:flexibility_lower":"parameter:flexibility_upper";
            const auto name=doc.dimension_identifiers.identifier(definition.id,key);
            if(!name.empty())out.push_back({{"dimension",definition.id,key},name,definition.name,number(*value)});
        }
        dimension_units(out,doc);
    } else if(const auto* state=live.open_assembly(id)) {
        const auto& doc=state->session.document();
        groups(doc);
        for(std::size_t i=0;i<doc.welds.size();++i){
            const auto& weld=doc.welds[i];
            const auto label="Weld "+std::to_string(i+1);
            out.push_back({{"feature",weld.id,{}},label,label,weld.suppressed?"no":"yes"});
        }
        for(const auto& c:doc.components)out.push_back({{"component",c.occurrence_id,{}},c.name,c.name,c.suppressed?"no":"yes"});
        for(std::size_t i=0;i<doc.frames.size();++i)if(!doc.frames[i].route) {
            const auto label="Frame "+std::to_string(i+1);
            out.push_back({{"frame",doc.frames[i].id,{}},label,label,"yes"});
        }
        for(const auto& c:doc.components)if(!c.positions.empty()) {
            FamilyReference ref{{"position",c.occurrence_id,"position"},c.name,c.name,{}};
            for(const auto& p:c.positions)ref.positions.emplace_back(p.id,p.name);
            out.push_back(std::move(ref));
        }
        for(const auto& cut:doc.cuts)add_feature_references(out,doc,cut.definition);
        for(const auto& sketch:doc.sketches)add_sketch_references(out,doc,sketch);
        dimension_units(out,doc);
    } else throw std::invalid_argument("Family Table requires a Part or Assembly.");
    std::set<std::pair<std::string,std::string>> seen;
    std::erase_if(out,[&](const auto& r){return !seen.emplace(r.binding.owner_id,r.binding.semantic_key).second;});
    return out;
}
void validate_family_references(const Workspace& live,const std::string& id,const document::FamilyTable& table) {
    const auto references=family_references(live,id);
    for(const auto& [name,binding]:table.bindings)if(std::ranges::none_of(references,[&](const auto& r){return r.binding==binding;}))
        throw std::invalid_argument("A family column references a missing or unsupported model parameter: "+name);
    if(const auto* state=live.open_part(id))for(const auto& [key,b]:table.bindings)if(b.kind=="dimension"&&
            (b.semantic_key=="parameter:pitch"||b.semantic_key=="parameter:nominal_diameter"||b.semantic_key=="parameter:thread_designation"))
        if(const auto* f=state->session.document().find_container(b.owner_id);f&&fine_metric(*f))
            for(const auto& row:table.instances)static_cast<void>(family_pair(*f,table,row));
    for(const auto& [name,b]:table.bindings)if(b.kind=="dimension"&&(b.semantic_key=="parameter:nominal_diameter"||b.semantic_key=="parameter:thread_designation")) {
        for(const auto& [other,child]:table.bindings)
            if(child.owner_id==b.owner_id&&(child.semantic_key=="parameter:root_diameter"||child.semantic_key=="parameter:bore_diameter"))
                throw std::invalid_argument("Choose either the thread size or its root diameter in the Family Table.");
        for(const auto& row:table.instances) {
            const auto v=row.values.find(name);
            if(v!=row.values.end()&&!v->second.empty()&&!coarse_metric(native_number(v->second)))
                throw std::invalid_argument("The requested thread designation is not in this catalog.");
        }
    }
    for(const auto& [name,b]:table.bindings)if(b.kind=="position") {
        const auto& choices=std::ranges::find(references,b,&FamilyReference::binding)->positions;
        for(const auto& row:table.instances) {
            const auto v=row.values.find(name);
            if(v!=row.values.end()&&!v->second.empty()&&
               std::ranges::none_of(choices,[&](const auto& p){return p.first==v->second;}))
                throw std::invalid_argument("The selected component position no longer exists.");
        }
    }
    for(const auto& [name,b]:table.bindings)if(b.kind=="body")if(const auto* state=live.open_part(id))
        for(const auto& [other,child]:table.bindings)if(child.kind=="feature")
            if(const auto* body=state->session.document().body_history.owner(child.owner_id);body&&body->scope.id==b.owner_id)
                throw std::invalid_argument("Choose either Body presence or its feature presence, not both.");
}
namespace {
struct FamilyTransaction {
    Workspace& live;
    explicit FamilyTransaction(Workspace& value):live(value){live.family_transaction_active=true;}
    ~FamilyTransaction(){live.family_transaction_active=false;}
};
template<class Doc> std::vector<FamilyReference> catalog(const Doc& doc) {
    Workspace draft;
    if constexpr(std::is_same_v<Doc,document::PartDocument>)draft.add_part(doc);
    else draft.add_assembly(doc);
    return family_references(draft,doc.document_id);
}
void share_component_source(assembly::PartOccurrence& component,const assembly::PartOccurrence& source) {
    component.calculated_source=source.calculated_source;component.nested_snapshot=source.nested_snapshot;
    component.body_color=source.body_color;component.face_colors=source.face_colors;component.appearance=source.appearance;
    component.density_kg_mm3=source.density_kg_mm3;component.nested_mass_kg=source.nested_mass_kg;
    component.mass_volume_mm3=source.mass_volume_mm3;component.source_missing=source.source_missing;
}
template<class Doc> Doc reidentify(Doc doc,const std::string& id) {
    doc.family={};
    auto packet=doc.serialized();
    document::remap_document_identity(packet,doc.document_id,id);
    auto next=Doc::from_serialized(packet);
    if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>) {
        // The native packet retains occurrence order and IDs but omits linked
        // geometry. Resolve mates against the parent's published calculation.
        next.native_source_path=doc.native_source_path;
        for(std::size_t i=0;i<next.components.size();++i) {
            auto& target=next.components[i];const auto& source=doc.components.at(i);
            if(target.occurrence_id==source.occurrence_id&&!source.derived_copy&&
               (doc.cuts.empty()||!doc.owns_component_result(source.occurrence_id)))
                share_component_source(target,source);
        }
    }
    return next;
}
template<class Doc> Doc member(const Doc& base,const document::FamilyTable& table,const document::FamilyInstance& row) {
    auto next=reidentify(base,base.document_id+":family:"+row.id);
    // Mechanisms belong to this particular construction variant. A newly
    // evaluated member must not inherit the generic's potentially absent links.
    if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>)next.mechanisms.clear();
    apply(next,table,row);
    if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>) {
        std::vector<std::string> positioned;
        for(const auto& [name,b]:table.bindings)
            if(b.kind=="position"&&row.values.contains(name)&&!row.values.at(name).empty())
                positioned.push_back(b.owner_id);
        if(!positioned.empty()) {
            next.calculate_placement_references();
            for(const auto& id:positioned) {
                const auto& component=*next.find_occurrence(id);
                if(!component.suppressed&&!component.placement_valid)
                    throw std::invalid_argument("Select existing original geometry for both component mate references.");
            }
        }
    }
    next.family.parent_id=base.document_id;next.family.row_id=row.id;
    return next;
}
template<class Doc> Doc merge_member(const Doc& base,const Doc& before,Doc next) {
    const auto nested=document::parse_family_table(next.family_table);
    if(!nested.columns.empty()||!nested.instances.empty())throw std::invalid_argument("A variant cannot own a nested Family Table. Edit the parent table instead.");
    auto table=document::parse_family_table(base.family_table);
    auto row=std::ranges::find(table.instances,before.family.row_id,&document::FamilyInstance::id);
    if(row==table.instances.end())throw std::invalid_argument("Family variant no longer exists.");
    // Never publish the disabled row's mask into the parent or its siblings.
    // Editing another field in this variant must preserve the original flags.
    std::set<std::string> masked;
    if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>) {
        for(const auto& [name,binding]:table.bindings)if(binding.kind=="frame") {
            const auto& frame=bound_frame(next,binding.owner_id);
            const auto cell=row->values.find(name);
            if(cell==row->values.end()||cell->second!="no")continue;
            if(frame!=bound_frame(before,binding.owner_id))
                throw std::invalid_argument("Edit the suppressed frame in the parent assembly.");
            for(const auto& p:frame.positions)masked.insert(p.occurrence);
        }
        if(!masked.empty()){
            std::set<std::string> suppressed;
            for(const auto& c:base.components)if(c.suppressed)suppressed.insert(c.occurrence_id);
            for(auto& c:next.components)if(masked.contains(c.occurrence_id)){
                if(!c.suppressed)throw std::invalid_argument("Edit the suppressed frame in the parent assembly.");
                c.suppressed=suppressed.contains(c.occurrence_id);
            }
        }
    }
    const auto base_values=catalog(base);
    const auto grouped=group_mask(base,table,*row);
    for(const auto& id:grouped){
        const auto binding=member_presence(base,id);
        const auto generic=std::ranges::find(base_values,binding,&FamilyReference::binding);
        if(generic==base_values.end())throw std::invalid_argument("Invalid feature group.");
        presence(next,binding,generic->value=="yes");
    }
    const auto old_values=catalog(before),new_values=catalog(next);
    std::vector<std::string> removed;
    bool restore_placement=false;
    for(const auto& [name,binding]:table.bindings) {
        if(binding.kind=="frame"||binding.kind=="group"||(binding.kind=="component"&&masked.contains(binding.owner_id))||
           (binding.kind!="dimension"&&binding.kind!="position"&&grouped.contains(binding.owner_id)))continue;
        const auto old=std::ranges::find_if(old_values,[&](const auto& r){return r.binding==binding;});
        const auto value=std::ranges::find_if(new_values,[&](const auto& r){return r.binding==binding;});
        const auto generic=std::ranges::find_if(base_values,[&](const auto& r){return r.binding==binding;});
        if(value==new_values.end()){removed.push_back(name);continue;}
        if(old!=old_values.end()&&old->value!=value->value)row->values[name]=value->value;
        // Remove row-specific overrides before publishing the shared definition.
        if(generic==base_values.end())continue;
        if(binding.kind=="dimension") {
            if(value->value!=generic->value && !assign_dimension(next,binding,native_number(generic->value)))
                throw std::invalid_argument("Cannot restore the generic family dimension.");
        } else if constexpr(std::is_same_v<Doc,document::PartDocument>) {
            if(binding.kind=="body") {
                presence(next,binding,generic->value=="yes");
            } else if(auto* f=next.find_container(binding.owner_id))f->suppressed=base.find_container(binding.owner_id)->suppressed;
        } else if(binding.kind=="position") {
            if(!row->values.contains(name)||row->values.at(name).empty())continue;
            auto& target=*next.find_occurrence(binding.owner_id);
            const auto& parent=*base.find_occurrence(binding.owner_id);
            const auto& previous=*before.find_occurrence(binding.owner_id);
            if(target.placement!=previous.placement||target.placement_references!=previous.placement_references||
               target.positions!=previous.positions||target.active_position_id!=previous.active_position_id)
                throw std::invalid_argument("Edit this component position in the parent assembly.");
            // The parent's references already use its own document identity.
            target.placement=parent.placement;
            target.placement_references=parent.placement_references;
            target.active_position_id=parent.active_position_id;
            restore_placement=true;
        } else presence(next,binding,generic->value=="yes");
    }
    for(const auto& name:removed) {
        std::erase(table.columns,name);table.bindings.erase(name);
        for(auto& instance:table.instances)instance.values.erase(name);
    }
    if(next.name!=before.name)row->name=next.name;
    else if(next.user_parameters.contains("name")&&before.user_parameters.contains("name")&&next.user_parameters.at("name")!=before.user_parameters.at("name"))row->name=next.user_parameters.at("name");
    document::validate_family_table(table,base.name);
    // Publish shared model edits without publishing a member's motion definition
    // into the generic or into its sibling variants.
    if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>)next.mechanisms=base.mechanisms;
    next=reidentify(std::move(next),base.document_id);
    if constexpr(std::is_same_v<Doc,document::PartDocument>)next.flexibility=base.flexibility;
    next.name=base.name;next.user_parameters["name"]=base.user_parameters.contains("name")?base.user_parameters.at("name"):base.name;
    next.user_parameter_values["name"]=base.user_parameter_values.contains("name")?base.user_parameter_values.at("name"):std::map<std::string,std::string>{};
    next.family_table=document::serialize_family_table(table);
    next.family=base.family;
    if constexpr(std::is_same_v<Doc,assembly::AssemblyDocument>)
        if(restore_placement)next.calculate_placement_references();
    return next;
}
std::vector<kernel::BodyResult> evaluated_part(document::PartDocument& next,
    const std::vector<kernel::BodyResult>& previous,const kernel::OcctKernel& kernel,
    const std::vector<kernel::BodyResult>* shared=nullptr,bool reject_errors=true,bool* reused=nullptr,
    bool merged_generic=false) {
    // A member and the generic reconstructed by merge_member each need
    // their own relation outputs after row overrides have been applied or
    // removed. Direct generic edits keep their normal regeneration policy.
    const bool relations=(merged_generic||!next.family.parent_id.empty())&&!next.relations.empty();
    if(relations)apply_relation_dimensions(next,document::physical_values(next,previous));
    const auto finish=[&](std::vector<kernel::BodyResult>& frames) {
        refresh_flexibility_definitions(next,frames);
        if(!relations||(!frames.empty()&&!frames.back().calculation_errors.empty()))return;
        if(next.relations.find("model.")!=std::string::npos&&!frames.empty()&&!frames.back().physical_properties_current) {
            if(complete_part_physical_analysis(kernel,next,frames,true)&&reused)*reused=false;
        }
        apply_relation_parameters(next,part_relation_values(next,frames));
    };
    const auto operations=group_solid_state_cached_operations(next,&previous);
    bool exact=previous.size()==operations.size();
    for(std::size_t i=0;exact&&i<previous.size();++i)exact=previous[i].source_fingerprint==kernel::history_fingerprint(operations,i+1);
    if(reused)*reused=exact;
    auto input=previous;
    if(exact){finish(input);return input;}
    if(shared&&!shared->empty()) {
        // A row may change only Body visibility/mirroring. Reuse an already
        // calculated local Body from this transaction when more of its actual
        // input prefix matches. The kernel still validates dependency keys and
        // native bindings; this never substitutes a result for changed inputs.
        std::map<std::string,std::vector<kernel::HistoryOperation>> branches;
        for(auto operation:operations) {
            const auto body=operation.body.id;operation.body={};
            branches[body].push_back(std::move(operation));
        }
        if(input.empty())input.resize(1);
        for(const auto& operation:operations)
            if(operation.body.combination==kernel::BodyCombination::Mirror)
                if(const auto found=shared->back().body_outputs.find(operation.body.id);
                        found!=shared->back().body_outputs.end())
                    input.back().body_outputs.insert_or_assign(found->first,found->second);
        for(const auto& [body,local]:branches) {
            const auto candidate=shared->back().body_boundaries.find(body);
            if(candidate==shared->back().body_boundaries.end())continue;
            const auto keys=kernel::history_fingerprints(local);
            const auto prefix=[&](const auto& values) {
                std::size_t count=0;
                while(count<values.size()&&count<local.size()&&values[count].calculation_errors.empty()&&
                    values[count].source_fingerprint==keys[count+1])++count;
                return count;
            };
            auto& current=input.back().body_boundaries;
            const auto old=current.find(body);
            if(prefix(candidate->second)>(old==current.end()?0:prefix(old->second)))
                current.insert_or_assign(body,candidate->second);
        }
    }
    auto calculated=calculate_part_with_resolved_references(kernel,next,&input,{reject_errors});
    const auto resolved=group_solid_state_cached_operations(next,&calculated);
    exact=calculated.size()==resolved.size();
    for(std::size_t i=0;exact&&i<calculated.size();++i)exact=calculated[i].source_fingerprint==kernel::history_fingerprint(resolved,i+1);
    if(!exact)calculated=calculate_part(kernel,next,&calculated,{reject_errors});
    finish(calculated);
    return calculated;
}
std::set<std::string> evaluated_rows(const document::FamilyDocument& family) {
    std::set<std::string> result;for(const auto& [row,packet]:family.evaluated)result.insert(row);return result;
}
bool same_assembly_calculation(const assembly::AssemblyDocument& a,const assembly::AssemblyDocument& b) {
    if(a.cuts!=b.cuts||a.components.size()!=b.components.size())return false;
    for(std::size_t i=0;i<a.components.size();++i) {
        const auto& x=a.components[i];const auto& y=b.components[i];
        if(x.occurrence_id!=y.occurrence_id||x.source_document_id!=y.source_document_id||
            x.placement!=y.placement||x.suppressed!=y.suppressed||x.derived_copy!=y.derived_copy||
            x.calculated_source->source_fingerprint!=y.calculated_source->source_fingerprint)return false;
    }
    return true;
}
void evaluate_assembly(assembly::AssemblyDocument& next,const assembly::AssemblyDocument* before,
    const kernel::OcctKernel& kernel,const Workspace& sources,const assembly::AssemblyDocument& inherited) {
    const bool reuse=before&&same_assembly_calculation(next,*before)&&next.cuts==inherited.cuts;
    if(!reuse){
        // Members inherit the generic's final geometry. A row can suppress
        // or resize a cut, so replay from its real uncut input boundary.
        if(!next.cuts.empty()){
            const auto& input=next.cuts.front().input_component_bodies;
            for(auto& c:next.components)if(const auto it=input.find(c.occurrence_id);it!=input.end())
                c.calculated_source=it->second;
        }
        next.resolve_constructions();
        const bool curve_points=std::ranges::any_of(next.sketches,[](const auto& sketch){
            return std::ranges::any_of(sketch.external_references,[](const auto& reference){return reference.curve_intersection.has_value();});
        });
        if(curve_points||!next.cuts.empty()||std::ranges::any_of(next.components,[](const auto& c){return c.derived_copy.has_value();}))
            calculate_resolved_assembly_cuts(kernel,next,false,&sources);
    }
    // The starting deposits belong to the copied source, not the previous
    // evaluated row. A restored weld may have no deposit in that source.
    if(!next.welds.empty()&&(!same_assembly_calculation(next,inherited)||
       std::ranges::any_of(next.welds,[](const auto& w){return !w.suppressed&&!w.calculated();})))
        regenerate_welds(next);
}
}
std::string family_owner(const Workspace& live,const std::string& id) {
    if(const auto* part=live.open_part(id))return part->session.document().family.parent_id.empty()?id:part->session.document().family.parent_id;
    if(const auto* assembly=live.open_assembly(id))return assembly->session.document().family.parent_id.empty()?id:assembly->session.document().family.parent_id;
    return id;
}
bool commit_family_part(Workspace& live,const std::string& id,document::PartDocument& candidate,
    std::vector<kernel::BodyResult>& calculated) {
    if(live.family_transaction_active)return false;
    const auto owner=family_owner(live,id);
    const auto* source=std::as_const(live).open_part(id);const auto* parent=std::as_const(live).open_part(owner);
    if(!parent)throw std::invalid_argument("The owning family document is not open.");
    if(owner==id&&parent->session.document().family.evaluated.empty())return false;
    auto phase_start=std::chrono::steady_clock::now();
    const auto phase=[&](const char* label) {
        const auto now=std::chrono::steady_clock::now();
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Family commit %s: %.3f ms\n",label,
            std::chrono::duration<double,std::milli>(now-phase_start).count());
        phase_start=now;
    };
    FamilyTransaction transaction(live);
    auto base=owner==id?candidate:merge_member(parent->session.document(),source->session.document(),candidate);
    const auto table=document::parse_family_table(base.family_table);document::validate_family_table(table,base.name);
    for(const auto& state:live.documents())std::visit([&](const auto& value){
        if constexpr(requires{value.session;}) {
            const auto& doc=value.session.document();
            if(doc.family.parent_id==owner&&std::ranges::none_of(table.instances,[&](const auto& row){return row.id==doc.family.row_id;}))
                throw std::invalid_argument("Close the variant tab before deleting its Family Table row.");
        }
    },state);
    const kernel::OcctKernel kernel;
    bool base_reused=false;
    auto base_calculated=evaluated_part(base,owner==id?calculated:parent->session.calculated_boundaries(),
        kernel,nullptr,true,&base_reused,owner!=id);
    phase("base");
    auto rows=evaluated_rows(parent->session.document().family);if(owner!=id)rows.insert(source->session.document().family.row_id);
    base.family={};
    std::map<std::string,document::DocumentSession> members;
    for(const auto& row:table.instances)if(rows.contains(row.id)) {
        auto next=member(base,table,row);std::vector<kernel::BodyResult> previous;
        phase("member definition");
        const auto* existing=std::as_const(live).open_part(next.document_id);
        std::optional<document::PartDocument> previous_document;
        if(existing)previous=existing->session.calculated_boundaries();
        else if(const auto old=parent->session.document().family.evaluated.find(row.id);old!=parent->session.document().family.evaluated.end())
            previous_document=document::PartDocument::from_serialized(*old->second,&previous);
        // Existing variants retain their own flexible inputs and limits. New
        // variants inherit the generic definition with remapped local references.
        if(next.document_id==id)next.flexibility=candidate.flexibility;
        else if(existing)next.flexibility=existing->session.document().flexibility;
        else if(previous_document)next.flexibility=previous_document->flexibility;
        phase("previous member");
        bool member_reused=false;
        auto result=evaluated_part(next,previous,kernel,&base_calculated,true,&member_reused);
        phase("member calculation");
        auto session=existing?existing->session:document::DocumentSession(next,result);
        if(existing) {
            if(member_reused)session.commit_metadata(std::move(next));
            else session.commit(std::move(next),std::move(result));
        }
        base.family.evaluated[row.id]=std::make_shared<const nlohmann::json>(session.document().serialized(session.calculated_boundaries()));
        phase("member storage");
        members.emplace(session.document().document_id,std::move(session));
    }
    auto prepared=parent->session;
    // Exact input fingerprints prove the existing calculated packet is still
    // current. Metadata-only Family edits retain its allocation and Undo data.
    if(base_reused&&owner!=id)prepared.commit_metadata(std::move(base));
    else prepared.commit(std::move(base),std::move(base_calculated));
    phase("base transaction");
    // Prepared session copies retain monotonic revisions/generations for viewers and commands.
    // Rebind routing immediately after publication for callers retaining a state pointer.
    live.open_part(owner)->session=std::move(prepared);
    static_cast<void>(live.find(owner));
    for(auto& [member_id,session]:members)if(auto* existing=live.open_part(member_id)) {
        existing->session=std::move(session);static_cast<void>(live.find(member_id));
    }
    return true;
}
bool commit_family_part_metadata(Workspace& live,const std::string& id,
    document::PartDocument& candidate) {
    if(live.family_transaction_active)return false;
    const auto owner=family_owner(live,id);
    const auto* source=std::as_const(live).open_part(id);
    const auto* parent=std::as_const(live).open_part(owner);
    if(!source||!parent)throw std::invalid_argument(
        "The owning family document is not open.");
    if(owner==id&&parent->session.document().family.evaluated.empty())return false;
    auto calculated=source->session.calculated_boundaries();
    return commit_family_part(live,id,candidate,calculated);
}
bool commit_family_assembly(Workspace& live,const std::string& id,assembly::AssemblyDocument& candidate) {
    if(live.family_transaction_active)return false;
    const auto owner=family_owner(live,id);
    const auto* source=std::as_const(live).open_assembly(id);const auto* parent=std::as_const(live).open_assembly(owner);
    if(!parent)throw std::invalid_argument("The owning family document is not open.");
    if(owner==id&&candidate.frames.size()<parent->session.document().frames.size())
        for(const auto& [name,binding]:document::parse_family_table(candidate.family_table).bindings)
            if(binding.kind=="frame")bound_frame(candidate,binding.owner_id);
    if(owner==id&&parent->session.document().family.evaluated.empty())return false;
    FamilyTransaction transaction(live);
    auto base=owner==id?candidate:merge_member(parent->session.document(),source->session.document(),candidate);
    const auto table=document::parse_family_table(base.family_table);document::validate_family_table(table,base.name);
    for(const auto& state:live.documents())std::visit([&](const auto& value){
        if constexpr(requires{value.session;}) {
            const auto& doc=value.session.document();
            if(doc.family.parent_id==owner&&std::ranges::none_of(table.instances,[&](const auto& row){return row.id==doc.family.row_id;}))
                throw std::invalid_argument("Close the variant tab before deleting its Family Table row.");
        }
    },state);
    const kernel::OcctKernel kernel;
    if(owner!=id)evaluate_assembly(base,&parent->session.document(),kernel,live,candidate);
    auto rows=evaluated_rows(parent->session.document().family);if(owner!=id)rows.insert(source->session.document().family.row_id);
    base.family={};std::map<std::string,assembly::AssemblySession> members;
    for(const auto& row:table.instances)if(rows.contains(row.id)) {
        auto next=member(base,table,row);const auto* existing=std::as_const(live).open_assembly(next.document_id);
        std::optional<assembly::AssemblyDocument> previous;
        if(!existing)if(const auto old=parent->session.document().family.evaluated.find(row.id);old!=parent->session.document().family.evaluated.end())previous=assembly::AssemblyDocument::from_serialized(*old->second);
        // The native evaluated packet owns the variant's definitions, including
        // unresolved links. Suppression changes availability, never identity.
        if(next.document_id==id)next.mechanisms=candidate.mechanisms;
        else if(existing)next.mechanisms=existing->session.document().mechanisms;
        else if(previous)next.mechanisms=previous->mechanisms;
        evaluate_assembly(next,existing?&existing->session.document():previous?&*previous:nullptr,kernel,live,base);
        auto session=existing?existing->session:assembly::AssemblySession(next);
        if(existing)session.commit(std::move(next));
        base.family.evaluated[row.id]=std::make_shared<const nlohmann::json>(session.document().serialized());
        members.emplace(session.document().document_id,std::move(session));
    }
    auto prepared=parent->session;prepared.commit(std::move(base));
    live.open_assembly(owner)->session=std::move(prepared);
    static_cast<void>(live.find(owner));
    for(auto& [member_id,session]:members)if(auto* existing=live.open_assembly(member_id)) {
        existing->session=std::move(session);static_cast<void>(live.find(member_id));
    }
    return true;
}
document::PartDocument family_part_source(document::PartDocument base,std::vector<kernel::BodyResult>& calculated,const std::string& expected) {
    if(expected.empty()||expected==base.document_id)return base;
    for(const auto& [id,packet]:base.family.evaluated)if(packet->at("document_id")==expected)
        return document::PartDocument::from_serialized(*packet,&calculated);
    // A read-only catalogue never acquires an evaluated row on disk.
    // Rebuild only the exact persisted member ID, never a name or ordinal.
    const auto prefix=base.document_id+":family:";
    if(expected.starts_with(prefix)&&expected.size()>prefix.size()&&!base.family_table.empty()) {
        const auto table=document::parse_family_table(base.family_table);
        for(const auto& row:table.instances)if(prefix+row.id==expected) {
            auto next=member(base,table,row);
            calculated=evaluated_part(next,{},kernel::OcctKernel{},nullptr,true);
            return document::DocumentSession(std::move(next),calculated).document();
        }
    }
    throw DrawingOperationError("source_identity","The source file does not contain the requested model or evaluated family variant.");
}
assembly::AssemblyDocument family_assembly_source(assembly::AssemblyDocument base,const std::string& expected,bool resolve_sources) {
    if(expected.empty()||expected==base.document_id)return base;
    for(const auto& [id,packet]:base.family.evaluated)if(packet->at("document_id")==expected) {
        auto member=assembly::AssemblyDocument::from_serialized(*packet);
        if(resolve_sources)member.hydrate_sources(base.native_source_path,[&](auto& component) {
            for(const auto& source:base.components)if(source.source_document_id==component.source_document_id && !base.owns_component_result(source.occurrence_id)) {
                share_component_source(component,source);return true;
            }
            return false;
        });
        return member;
    }
    throw DrawingOperationError("source_identity","The source file does not contain the requested model or evaluated family variant.");
}
void restore_family_tabs(Workspace& live,const std::string& owner) {
    FamilyTransaction transaction(live);
    std::vector<std::string> close;
    for(auto& state:live.documents())std::visit([&](auto& value) {
        if constexpr(requires{value.session;}) {
            const auto& doc=value.session.document();if(doc.family.parent_id!=owner)return;
            const auto id=doc.document_id;
            if constexpr(std::is_same_v<std::decay_t<decltype(value)>,PartState>) {
                const auto* parent=std::as_const(live).open_part(owner);
                if(!parent->session.document().family.evaluated.contains(doc.family.row_id)){close.push_back(id);return;}
                std::vector<kernel::BodyResult> cache;
                auto next=family_part_source(parent->session.document(),cache,id);
                value.session.commit(std::move(next),std::move(cache));value.path=parent->path;
            } else {
                const auto* parent=std::as_const(live).open_assembly(owner);
                if(!parent->session.document().family.evaluated.contains(doc.family.row_id)){close.push_back(id);return;}
                value.session.commit(family_assembly_source(parent->session.document(),id));value.path=parent->path;
            }
            static_cast<void>(live.find(id));
        }
    },state);
    for(const auto& id:close)static_cast<void>(live.remove(id));
}
document::PartDocument read_family_part(const Workspace* live,const std::filesystem::path& path,
    const std::string& expected,std::vector<kernel::BodyResult>& cache) {
    if(live) {
        const auto root=expected.substr(0,expected.find(":family:"));
        if(const auto* source=live->open_part(root)){cache=source->session.calculated_boundaries();return family_part_source(source->session.document(),cache,expected);}
    }
    if(auto recovered=legacy_fasteners::recover(path,expected)) {
        cache=recovered->bodies;
        return recovered->part;
    }
    auto base=document::PartDocument::load(path,&cache);return family_part_source(std::move(base),cache,expected);
}
assembly::AssemblyDocument read_family_assembly(const Workspace* live,const std::filesystem::path& path,
    const std::string& expected,bool resolve_sources) {
    if(live)if(const auto* source=live->open_assembly(expected.substr(0,expected.find(":family:")))) {
        auto member=family_assembly_source(source->session.document(),expected,false);
        if(resolve_sources && member.document_id!=source->session.document().document_id)
            member.hydrate_sources(source->path,native_source_resolver(*live));
        return member;
    }
    return family_assembly_source(assembly::AssemblyDocument::load(path,live&&resolve_sources?native_source_resolver(*live):legacy_fasteners::resolve,resolve_sources),expected,resolve_sources);
}
std::string open_family_instance(Workspace& live,const kernel::OcctKernel& kernel,const std::string& requested,const std::string& name,bool activate) {
    const auto id=family_owner(live,requested);
    const auto table=family_table(live,id);validate_family_references(live,id,table);
    const auto row=std::ranges::find(table.instances,name,&document::FamilyInstance::name);
    if(row==table.instances.end()||row->id.empty())throw std::invalid_argument("Family variant no longer exists.");
    const auto instance_id=id+":family:"+row->id;
    if(live.find(instance_id)){if(activate){live.display_top_level(instance_id);live.activate(instance_id);}return instance_id;}
    FamilyTransaction transaction(live);
    if(auto* source=live.open_part(id)) {
        auto family=source->session.document().family;const auto path=source->path;
        document::PartDocument next;std::vector<kernel::BodyResult> cache;
        if(const auto found=family.evaluated.find(row->id);found!=family.evaluated.end())next=document::PartDocument::from_serialized(*found->second,&cache);
        else {
            // Opening an authored row is ordinary document calculation. Keep
            // unresolved downstream definitions visible for repair; this does
            // not relax the strict checks used when committing Family edits.
            next=member(source->session.document(),table,*row);cache=evaluated_part(next,{},kernel,nullptr,false);
            document::DocumentSession prepared(next,cache);next=prepared.document();
            family.evaluated[row->id]=std::make_shared<const nlohmann::json>(next.serialized(cache));
            const bool keep_clean=live.part_read_only(id)&&!source->session.is_dirty();
            source->session.update_family_evaluated(std::move(family));
            if(keep_clean)source->session.mark_saved();
        }
        const bool native_template=source->native_drawing_template;
        const auto symbol_definition=source->symbol_definition;
        live.add_part(std::move(next),std::move(cache),path);
        live.open_part(instance_id)->native_drawing_template=native_template;
        live.open_part(instance_id)->symbol_definition=symbol_definition;
    } else if(auto* source=live.open_assembly(id)) {
        auto family=source->session.document().family;const auto path=source->path;assembly::AssemblyDocument next;
        if(const auto found=family.evaluated.find(row->id);found!=family.evaluated.end())next=assembly::AssemblyDocument::from_serialized(*found->second);
        else {
            next=member(source->session.document(),table,*row);evaluate_assembly(next,nullptr,kernel,live,source->session.document());
            const bool keep_clean=live.part_read_only(id)&&!source->session.is_dirty();
            family.evaluated[row->id]=std::make_shared<const nlohmann::json>(next.serialized());
            source->session.update_family_evaluated(std::move(family));
            if(keep_clean)source->session.mark_saved();
        }
        next.hydrate_sources(path,native_source_resolver(live));
        live.add_assembly(std::move(next),path);
    } else throw std::invalid_argument("Family Table requires a Part or Assembly.");
    if(activate){live.display_top_level(instance_id);live.activate(instance_id);}return instance_id;
}
void select_family_drawing_source(drawing::DrawingDocument& drawing,const Workspace& live,
    const std::string& sheet_id,const std::string& source) {
    const auto sources=drawing.data_sources();
    if(std::ranges::none_of(sources,[&](const auto& s){return source==s.document_id||source.starts_with(s.document_id+":family:");}))
        throw std::invalid_argument("The model is not registered as a Drawing source.");
    std::filesystem::path path;std::string name;
    if(const auto* part=live.open_part(source)){path=part->path;name=part->session.document().name;}
    else if(const auto* assembly=live.open_assembly(source)){path=assembly->path;name=assembly->session.document().name;}
    else throw std::invalid_argument("Open the family variant before selecting it in the Drawing.");
    if(path.empty()||!std::filesystem::is_regular_file(path))throw std::invalid_argument("Save the owning family document before using it as a Drawing source.");
    auto next=drawing;auto* sheet=next.find_sheet(sheet_id);
    if(!sheet)throw std::invalid_argument("The Drawing sheet no longer exists.");
    if(next.source_document_id.empty()) {
        next.source_document_id=source;next.source_path=path;next.source_name=name;
    }
    sheet->selected_source_document_id=source;
    drawing=std::move(next);
}
}
