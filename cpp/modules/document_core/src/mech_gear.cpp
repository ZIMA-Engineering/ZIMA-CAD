#include <zima/document/mech_gear.hpp>
#include <zima/document/gear_geometry.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/feature_serialization.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <nlohmann/json.hpp>
#include <cmath>

namespace zima::document {
void orient_mech_gear_axis_reference(HistoryContainer& feature) {
    if(feature.feature_kind!=FeatureKind::MechGear)return;
    auto& references=feature.placement.references;
    const auto first=std::ranges::find_if(references,[](const auto& r){return !r.owner_id.empty()&&!r.orientation_only&&r.orientation_drives_rotation;});
    if(first==references.end()||!first->use_axis||first->orientation_role!="front")return;
    for(auto& reference:references)if(reference.orientation_drives_rotation) {
        if(reference.orientation_role=="front")reference.orientation_role="top";
        else if(reference.orientation_role=="top")reference.orientation_role="front";
    }
}
using namespace gear_geometry;
kernel::ViewerMesh gear_pitch_centerline(const HistoryContainer& feature){
    kernel::ViewerMesh mesh;
    if(feature.feature_kind!=FeatureKind::MechGear||feature.suppressed)return mesh;
    const auto& p=feature.mech_gear;
    const double radius=.5*p.module*p.teeth/std::cos(p.helix_degrees*pi/180);
    if(!std::isfinite(radius)||radius<=0)return mesh;
    const auto& placement=feature.placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const auto placed=[&](kernel::Vec3 point){return kernel::dimension_add(frame.origin,
        kernel::dimension_add(kernel::dimension_scale(frame.axes[0],point.x),
        kernel::dimension_scale(frame.axes[1],point.y)));};
    kernel::ViewerEdge edge;
    edge.reference={feature.id,std::string(gear_pitch_centerline_key),{}};
    edge.display_owner_id=feature.id;
    edge.construction=true;edge.overlay=true;edge.dash_dot=true;
    edge.measured_length=2*pi*radius;
    edge.exact_spline=sketcher::circular_curve_geometry({},radius,0,2*pi);
    for(auto& pole:edge.exact_spline->poles)pole=placed(pole);
    // Samples are presentation only. Contacts use the exact rational circle.
    constexpr unsigned samples=192;
    edge.points.reserve(samples+1);
    for(unsigned i=0;i<samples;++i){const double angle=2*pi*i/samples;
        edge.points.push_back(placed({radius*std::cos(angle),radius*std::sin(angle),0}));}
    edge.points.push_back(edge.points.front());
    mesh.original_references.edges.push_back(edge);
    mesh.edges.push_back(std::move(edge));
    return mesh;
}
void validate_mech_gear(const MechGearParameters& p){
    // Structural validation permits an unresolved geometric draft to persist.
    // Root trimming and tooth interference are checked during preparation.
    for(double v:{p.module,p.pressure_degrees,p.shift,p.helix_degrees,p.cutter_depth,p.cutter_radius,p.tip_shortening,p.thickness_reduction})
        require(std::isfinite(v),"Gear parameters must be finite");
    require(p.module>0&&p.teeth>=2&&p.teeth<=1000&&p.pressure_degrees>0&&p.pressure_degrees<90&&
        std::abs(p.helix_degrees)<90&&p.cutter_depth>0&&p.cutter_radius>=0&&p.tip_shortening>=0&&p.thickness_reduction>=0,
        "Invalid gear or generating rack parameters");
}
std::vector<GearParameterValue> gear_parameter_values(const HistoryContainer& feature){
    const auto& p=feature.mech_gear;
    const double beta=p.helix_degrees*pi/180,alpha=std::atan(std::tan(p.pressure_degrees*pi/180)/std::cos(beta));
    const double diameter=p.module*p.teeth/std::cos(beta);
    const auto length=DimensionQuantity::Length,scalar=DimensionQuantity::Scalar,angle=DimensionQuantity::Angle;
    const auto width=[&](unsigned side){return feature.feature.sides[side].operation==FeatureSideOperation::None?0.:feature.feature.sides[side].length;};
    return {{"side0_length",width(0),length},{"side1_length",width(1),length},
        {"gear_module",p.module,length},{"gear_teeth",double(p.teeth),scalar},
        {"gear_pressure_angle",p.pressure_degrees,angle},{"gear_shift",p.shift,scalar},
        {"gear_helix_angle",p.helix_degrees,angle},{"gear_cutter_depth",p.cutter_depth,scalar},
        {"gear_cutter_radius",p.cutter_radius,scalar},{"gear_tip_shortening",p.tip_shortening,scalar},
        {"gear_thickness_reduction",p.thickness_reduction,length},
        {"gear_reference_diameter",diameter,length,false},{"gear_base_diameter",diameter*std::cos(alpha),length,false},
        {"gear_tip_diameter",diameter+2*p.module*(1+p.shift-p.tip_shortening),length,false},
        {"gear_root_diameter",diameter+2*p.module*(p.shift-p.cutter_depth),length,false},
        {"gear_pitch",pi*p.module/std::cos(beta),length,false},
        {"gear_base_pitch",pi*p.module*std::cos(alpha)/std::cos(beta),length,false}};
}
void assign_gear_parameter(HistoryContainer& feature,const std::string& key,double value){
    require(std::isfinite(value),"Gear parameters must be finite");
    require(!feature.value_locks.contains(key),"The family dimension is locked.");
    auto next=feature;
    if(key=="side0_length"||key=="side1_length"){
        require(value>=0,"Gear widths cannot be negative");
        auto& side=next.feature.sides[key=="side0_length"?0:1];
        side.operation=value==0?FeatureSideOperation::None:FeatureSideOperation::Extrusion;
        if(value>0)side.length=value;
    }else if(key=="gear_teeth"){
        require(value>=2&&value<=1000&&std::floor(value)==value,"Gear tooth count must be an integer from 2 to 1000");
        next.mech_gear.teeth=static_cast<unsigned>(value);
    }else{
        static const std::map<std::string,double MechGearParameters::*> fields{
            {"gear_module",&MechGearParameters::module},{"gear_pressure_angle",&MechGearParameters::pressure_degrees},
            {"gear_shift",&MechGearParameters::shift},{"gear_helix_angle",&MechGearParameters::helix_degrees},
            {"gear_cutter_depth",&MechGearParameters::cutter_depth},{"gear_cutter_radius",&MechGearParameters::cutter_radius},
            {"gear_tip_shortening",&MechGearParameters::tip_shortening},{"gear_thickness_reduction",&MechGearParameters::thickness_reduction}};
        const auto found=fields.find(key);require(found!=fields.end(),"The family dimension is not editable.");
        next.mech_gear.*found->second=value;
    }
    validate_mech_gear(next.mech_gear);validate_feature_parameters(next.feature);feature=std::move(next);
}
void PartDocument::validate_mech_gears()const{
    std::map<std::string,std::map<std::string,const HistoryContainer*>> groups;
    for(const auto& item:history){
        const auto& binding=item.mech_gear_binding;
        if(binding.parent_id.empty()){require(binding.role.empty(),"Invalid MECH child binding");continue;}
        const auto* parent=find_container(binding.parent_id);
        require(parent&&parent->feature_kind==FeatureKind::MechGear&&!is_mechanics_compound(item.feature_kind)&&
            item.mech_keyway_binding.parent_id.empty()&&item.mech_spline_binding.parent_id.empty()&&item.sheet_profile_binding.parent_id.empty()&&
            body_owner_for_object(parent->id)==body_owner_for_object(item.id)&&parent->suppressed==item.suppressed&&
            groups[parent->id].emplace(binding.role,&item).second,"Invalid MECH child binding");
    }
    for(const auto& parent:history)if(parent.feature_kind==FeatureKind::MechGear){
        validate_mech_gear(parent.mech_gear);validate_feature_parameters(parent.feature);
        require(parent.combine_mode==CombineMode::Add&&parent.feature.type==FeatureType::Modeling&&
            parent.feature.result_type==ProfileResultType::Solid&&!parent.feature.symmetric&&!parent.feature.reversed_sides&&
            parent.feature.profile_plane_offset==0,"Invalid gear width definition");
        unsigned sides=0;
        for(const auto& side:parent.feature.sides){
            require(side.operation==FeatureSideOperation::None||side.operation==FeatureSideOperation::Extrusion,"Invalid gear width definition");
            require(side.extrusion_extent==EndCondition::Length&&side.targets.empty()&&side.draft_angle_degrees==0,"Invalid gear width definition");
            if(side.operation==FeatureSideOperation::Extrusion)++sides;
        }
        require(sides>0||reference_errors.contains(parent.id),"Gear width must be positive on at least one side");
        const auto* body=body_owner_for_object(parent.id);require(body,"Gear requires an editable Part Body");
        const auto found=groups.find(parent.id);const bool unresolved=reference_errors.contains(parent.id);
        if(unresolved&&found==groups.end())continue;
        require(found!=groups.end()&&found->second.size()==3&&found->second.contains("blank")&&
            found->second.contains("cut")&&found->second.contains("pattern"),"Gear is missing its blank, cut or Pattern");
        const auto& blank=*found->second.at("blank"),cut=*found->second.at("cut"),pattern=*found->second.at("pattern");
        for(const auto* feature:{&blank,&cut}){
            const auto sketch=std::ranges::find(sketches,feature->feature.sketch_id,&sketcher::Sketch::id);
            require(feature->feature_kind==FeatureKind::Feature&&sketch!=sketches.end()&&sketch->owner_container_id==feature->id&&
                feature->combine_mode==(feature==&blank?CombineMode::Add:CombineMode::Subtract),"Invalid gear feature children");
            if(!unresolved)require(feature->feature.sides==parent.feature.sides,"Gear cuts must reach both blank ends");
        }
        require(pattern.feature_kind==FeatureKind::DerivedCopy&&pattern.combine_mode==CombineMode::Subtract&&
            pattern.derived_copy.source_ids==std::vector<std::string>{cut.id}&&pattern.derived_copy.pattern&&
            pattern.derived_copy.pattern->circular&&pattern.derived_copy.pattern->full_circle&&
            (unresolved||pattern.derived_copy.pattern->count==parent.mech_gear.teeth),"Invalid gear feature children");
        auto row=std::ranges::find(body->entries,parent.id,&PartHistoryEntry::id);
        require(row!=body->entries.end(),"Invalid MECH child binding");const auto first=static_cast<std::size_t>(row-body->entries.begin());
        for(const auto* child:{&blank,&cut,&pattern})require(++row!=body->entries.end()&&row->kind==PartHistoryKind::Feature&&row->id==child->id,
            "Gear children must remain one ordered history group");
        require(body->cursor<=first||body->cursor>=first+4,"History insertion cannot split a gear");
    }
}
nlohmann::json serialize_mech_gear(const MechGearParameters& p){
    validate_mech_gear(p);
    return {{"version",1},{"module",p.module},{"teeth",p.teeth},
        {"pressure_degrees",p.pressure_degrees},{"shift",p.shift},
        {"helix_degrees",p.helix_degrees},{"cutter_depth",p.cutter_depth},
        {"cutter_radius",p.cutter_radius},{"tip_shortening",p.tip_shortening},
        {"thickness_reduction",p.thickness_reduction}};
}
MechGearParameters load_mech_gear(const nlohmann::json& value){
    require(value.at("version")==1,"Unsupported involute gear definition");
    MechGearParameters p;
#define READ(field) value.at(#field).get_to(p.field)
    READ(module);READ(teeth);READ(pressure_degrees);READ(shift);READ(helix_degrees);
    READ(cutter_depth);READ(cutter_radius);READ(tip_shortening);READ(thickness_reduction);
#undef READ
    validate_mech_gear(p);return p;
}
GearSections gear_sections(const std::string& blank_owner,const std::string& tool_owner,const MechGearParameters& p){
    require(!blank_owner.empty()&&!tool_owner.empty()&&blank_owner!=tool_owner,"Gear section owners are unavailable");
    const Profile profile(p);
    GearSections result;
    const auto reference=profile.flank_point(std::tan(profile.alpha));
    const double rotation=-std::atan2(reference.y,reference.x);
    result.phase_degrees=rotation*180/pi;result.root_end=profile.root_end;
    result.flank_start=profile.flank_start;result.curve_error_bound=profile.max_bound;
    auto& blank=result.blank;blank=sketcher::Sketch::create_default();
    blank.id=blank_owner+":gear-blank";blank.owner_container_id=blank_owner;blank.plane_auto=false;
    blank.points.push_back({blank.id+":center",0,0,true,true});
    blank.circles.push_back({blank.id+":tip",blank.id+":center",profile.ra});
    auto& tool=result.tool;tool=sketcher::Sketch::create_default();
    tool.id=tool_owner+":gear-space";tool.owner_container_id=tool_owner;tool.plane_auto=false;
    const auto id=[&](const std::string& role){return tool.id+":"+role;};
    const auto point=[&](const std::string& role,Point value,bool construction=false){
        value=rotate(value,rotation);tool.points.push_back({id(role),value.x,value.y,true,construction});return id(role);
    };
    const auto arc=[&](const std::string& role,const std::string& first,const std::string& last,double radius){
        const auto* a=tool.find_point(id(first));const auto* b=tool.find_point(id(last));
        const double start=std::atan2(a->y,a->x);double end=std::atan2(b->y,b->x);
        while(end<=start)end+=2*pi;
        tool.arcs.push_back({id(role),id("center"),id(first),id(last),radius,start,end});
    };
    const auto spline=[&](const std::string& role,const std::string& first,const std::string& last,
            const std::vector<Cubic>& curve,int sign){
        sketcher::SketchBSpline spline;spline.id=id(role);spline.degree=3;
        spline.control_point_ids.push_back(id(first));
        for(std::size_t i=0;i<curve.size();++i){
            const auto& c=curve[i];
            spline.knots.insert(spline.knots.end(),i==0?4:3,c.first);
            for(unsigned j=1;j<=3;++j){
                if(i+1==curve.size()&&j==3){spline.control_point_ids.push_back(id(last));continue;}
                Point value=c.poles[j];value.x*=sign;
                spline.control_point_ids.push_back(point(role+":pole:"+std::to_string(3*i+j),value,true));
            }
        }
        spline.knots.insert(spline.knots.end(),4,curve.back().last);
        spline.weights.assign(spline.control_point_ids.size(),1.);
        tool.bsplines.push_back(std::move(spline));
    };
    point("center",{},true);
    const auto foot=profile.root_point(-pi/2),join=profile.root_point(profile.root_end),tip=profile.flank_point(profile.flank_end);
    const double reach=profile.ra+.1*p.module;
    for(int sign:{-1,1}){
        const std::string side=sign<0?"left":"right";
        const auto mirror=[&](Point value){value.x*=sign;return value;};
        point(side+"-foot",mirror(foot));point(side+"-join",mirror(join));point(side+"-tip",mirror(tip));
        point(side+"-outer",mirror(tip*(reach/profile.ra)));
        spline(side+"-root",side+"-foot",side+"-join",profile.root,sign);
        spline(side+"-flank",side+"-join",side+"-tip",profile.flank,sign);
        tool.segments.push_back({id(side+"-exit"),id(side+"-tip"),id(side+"-outer")});
    }
    if(norm(foot-Point{-foot.x,foot.y})>1e-8)arc("floor","right-foot","left-foot",profile.rf);
    else {
        // A zero-width rack tip has one shared incident point.
        for(auto& curve:tool.bsplines)for(auto& pole:curve.control_point_ids)if(pole==id("left-foot"))pole=id("right-foot");
        std::erase_if(tool.points,[&](const auto& value){return value.id==id("left-foot");});
    }
    arc("mouth","right-outer","left-outer",reach);
    blank.validate();tool.validate();return result;
}
}
