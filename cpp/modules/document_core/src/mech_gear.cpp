#include <zima/document/mech_gear.hpp>
#include <zima/document/gear_geometry.hpp>
#include <zima/document/internal_gear_geometry.hpp>
#include <zima/document/rack_gear_sections.hpp>
#include <zima/document/sprocket_geometry.hpp>
#include <zima/document/face_milled_gear_sections.hpp>
#include <zima/document/herringbone_groove_section.hpp>
#include <zima/document/cnc_herringbone_parameters.hpp>
#include <zima/kernel/cnc_herringbone_geometry.hpp>
#include <zima/document/bevel_gear_geometry.hpp>
#include <zima/document/worm_gear_sections.hpp>
#include <zima/document/loft.hpp>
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
    double radius=.5*p.module*(p.kind==Kind::Worm?p.worm_diameter_quotient:p.teeth/std::cos(p.helix_degrees*pi/180));
    if(p.kind==Kind::Sprocket)radius=sprocket::Profile(p).pitch;
    if(is_face_milled(p.kind))try{
        const kernel::gearing::HypoidPitch pitch(face_milled_parameters(p));radius=p.face_milled_wheel?pitch.rm2:pitch.rm1;
    }catch(const std::invalid_argument&){return mesh;}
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
    if(p.kind==Kind::Rack) {
        const double half=p.teeth*pi*p.module/2;
        edge.reference.semantic_key="centerline:from:gear:pitch-line";
        edge.measured_length=2*half;edge.points={placed({-half,0,0}),placed({half,0,0})};
        mesh.original_references.edges.push_back(edge);mesh.edges.push_back(std::move(edge));return mesh;
    }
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
    // The rotation line comes from the authored gear frame, including bevel
    // and worm gears whose generated children do not share an extrusion axis.
    // Width affects its finite presentation only; the exact infinite support
    // always passes through the reference-section centre in local +Z.
    const auto width=[&](unsigned side){return feature.feature.sides[side].operation==FeatureSideOperation::None
        ?0.:feature.feature.sides[side].length;};
    const double forward=width(0),reverse=width(1);
    if(std::isfinite(forward)&&std::isfinite(reverse)&&forward>=0&&reverse>=0) {
        kernel::ViewerAxis axis;
        axis.point=kernel::dimension_add(frame.origin,kernel::dimension_scale(frame.axes[2],(forward-reverse)/2));
        axis.direction=frame.axes[2];axis.display_length=forward+reverse+2;
        axis.reference={feature.id,std::string(gear_rotation_axis_key),{}};
        mesh.axes.push_back(axis);mesh.original_references.axes.push_back(std::move(axis));
    }
    return mesh;
}
void validate_mech_gear(const MechGearParameters& p){
    if(p.kind==Kind::Sprocket) {
        static_cast<void>(sprocket::Profile(p));
        MechGearParameters canonical;
        canonical.kind=p.kind;canonical.teeth=p.teeth;canonical.chain_size=p.chain_size;
        require(canonical==p,"Invalid sprocket profile.");
        return;
    }
    // Structural validation permits an unresolved geometric draft to persist.
    // Root trimming and tooth interference are checked during preparation.
    for(double v:{p.module,p.pressure_degrees,p.shift,p.helix_degrees,p.cutter_depth,p.cutter_radius,p.tip_shortening,p.thickness_reduction,p.pinion_cutter_shift,p.rim_thickness,p.shaft_angle_degrees,p.worm_diameter_quotient})
        require(std::isfinite(v),"Gear parameters must be finite");
    require(p.module>0&&p.teeth>=2&&p.teeth<=1000&&p.pressure_degrees>0&&p.pressure_degrees<90&&
        std::abs(p.helix_degrees)<90&&p.cutter_depth>0&&p.cutter_radius>=0&&p.tip_shortening>=0&&p.thickness_reduction>=0,
        "Invalid gear or generating rack parameters");
    require((p.kind==Kind::External||is_internal(p.kind)||is_face_milled(p.kind)||p.kind==Kind::Bevel||p.kind==Kind::Worm||p.kind==Kind::WormWheel||p.kind==Kind::Herringbone||p.kind==Kind::Rack)&&p.pinion_cutter_teeth>=2&&
        p.pinion_cutter_teeth<=1000&&p.rim_thickness>0,"Invalid internal gear or pinion cutter parameters");
    require(p.mating_teeth>=2&&p.mating_teeth<=1000&&p.shaft_angle_degrees>0&&p.shaft_angle_degrees<180,
        "Invalid bevel mating tooth count or shaft angle");
    require(p.worm_diameter_quotient>0&&p.worm_starts>=1&&p.worm_starts<=100&&
        (p.worm_hand==1||p.worm_hand==-1),"Invalid worm or generating cutter parameters");
    if(p.kind==Kind::Herringbone) {
        require(std::isfinite(p.herringbone_groove_width)&&std::isfinite(p.herringbone_groove_depth),"Gear parameters must be finite");
        require(p.herringbone_groove_width>=0&&p.herringbone_groove_depth>=0,"Invalid gear or generating rack parameters");
        for(double v:{p.herringbone_transition_width,p.herringbone_relief_width,p.herringbone_flank_relief})
            require(std::isfinite(v),"Gear parameters must be finite");
        require(p.herringbone_transition_width>0&&p.herringbone_relief_width>0&&
            p.herringbone_flank_relief>=0,"Invalid CNC herringbone tool or path");
    }
    if(is_face_milled(p.kind)) {
        for(double v:{p.face_mill_offset,p.face_mill_radius,p.face_mill_point_width,p.face_mill_wheel_addendum,p.face_mill_clearance})
            require(std::isfinite(v),"Gear parameters must be finite");
        require(p.face_mill_offset>=0&&p.face_mill_radius>0&&p.face_mill_point_width>0&&
            p.face_mill_wheel_addendum>0&&p.face_mill_wheel_addendum<1&&p.face_mill_clearance>=0&&
            p.shift==0&&p.tip_shortening==0&&p.thickness_reduction==0&&p.shaft_angle_degrees==90,
            "Invalid face-milled gear geometry");
    }
}
std::vector<GearParameterValue> gear_parameter_values(const HistoryContainer& feature){
    const auto& p=feature.mech_gear;
    const double beta=p.helix_degrees*pi/180,alpha=std::atan(std::tan(p.pressure_degrees*pi/180)/std::cos(beta));
    const double diameter=p.module*p.teeth/std::cos(beta);
    const auto length=DimensionQuantity::Length,scalar=DimensionQuantity::Scalar,angle=DimensionQuantity::Angle;
    const auto width=[&](unsigned side){return feature.feature.sides[side].operation==FeatureSideOperation::None?0.:feature.feature.sides[side].length;};
    if(p.kind==Kind::Sprocket) {
        const sprocket::Profile g(p);
        const auto& chain=sprocket::chain(p.chain_size);
        return {{"gear_teeth",double(p.teeth),scalar},{"gear_width",width(0)+width(1),length},
            {"gear_pitch",chain.pitch,length,false},{"gear_roller_diameter",chain.roller,length,false},
            {"gear_inner_width",chain.inner,length,false},{"gear_reference_diameter",2*g.pitch,length,false},
            {"gear_tip_diameter",2*g.tip,length,false},{"gear_root_diameter",2*g.root,length,false}};
    }
    if(is_face_milled(p.kind)) {
        double diameter=0,delta=0,apex=0,spiral=0;
        try {
            const kernel::gearing::HypoidPitch pitch(face_milled_parameters(p));
            diameter=2*(p.face_milled_wheel?pitch.rm2:pitch.rm1);delta=p.face_milled_wheel?pitch.delta2:pitch.delta1;
            apex=(p.face_milled_wheel?pitch.R2:pitch.R1)*std::cos(delta);
            spiral=(p.face_milled_wheel?pitch.beta2:pitch.beta1)*180/pi*(p.helix_degrees<0?-1:1);
        }catch(const std::invalid_argument&){} // An unresolved draft still exposes its authored inputs.
        return {{"side0_length",width(0),length},{"side1_length",width(1),length},
            {"gear_module",p.module,length},{"gear_teeth",double(p.teeth),scalar},{"gear_mating_teeth",double(p.mating_teeth),scalar},
            {"gear_face_milled_wheel",p.face_milled_wheel?1.:0.,scalar},
            {"gear_pressure_angle",p.pressure_degrees,angle},{"gear_helix_angle",p.helix_degrees,angle},
            {"gear_cutter_depth",p.cutter_depth,scalar},{"gear_cutter_radius",p.cutter_radius,scalar},
            {"gear_face_mill_offset",p.kind==Kind::SpiralBevel?0:p.face_mill_offset,length,p.kind==Kind::Hypoid},
            {"gear_face_mill_radius",p.face_mill_radius,length},{"gear_face_mill_point_width",p.face_mill_point_width,length},
            {"gear_face_mill_wheel_addendum",p.face_mill_wheel_addendum,scalar},{"gear_face_mill_clearance",p.face_mill_clearance,scalar},
            {"gear_reference_diameter",diameter,length,false},{"gear_pitch_cone_angle",delta*180/pi,angle,false},
            {"gear_apex_distance",apex,length,false},{"gear_member_spiral_angle",spiral,angle,false},{"gear_shaft_angle",90,angle,false}};
    }
    if(p.kind==Kind::Rack)return {{"side0_length",width(0),length},{"side1_length",width(1),length},
        {"gear_module",p.module,length},{"gear_teeth",double(p.teeth),scalar},
        {"gear_pressure_angle",p.pressure_degrees,angle},{"gear_cutter_depth",p.cutter_depth,scalar},
        {"gear_cutter_radius",p.cutter_radius,scalar},{"gear_tip_shortening",p.tip_shortening,scalar},
        {"gear_thickness_reduction",p.thickness_reduction,length},{"gear_rim_thickness",p.rim_thickness,length},
        {"gear_pitch",pi*p.module,length,false},{"gear_rack_length",pi*p.module*p.teeth,length,false}};
    if(p.kind==Kind::Worm||p.kind==Kind::WormWheel) {
        const bool wheel=p.kind==Kind::WormWheel;
        const double diameter=p.module*(wheel?p.teeth:p.worm_diameter_quotient);
        std::vector<GearParameterValue> values{{"side0_length",width(0),length},{"side1_length",width(1),length},
            {"gear_module",p.module,length},{"gear_pressure_angle",p.pressure_degrees,angle},
            {"gear_worm_starts",double(p.worm_starts),scalar},{"gear_worm_diameter_quotient",p.worm_diameter_quotient,scalar},
            {"gear_worm_hand",double(p.worm_hand),scalar},{"gear_cutter_depth",p.cutter_depth,scalar},
            {"gear_cutter_radius",p.cutter_radius,scalar},{"gear_thickness_reduction",p.thickness_reduction,length},
            {"gear_reference_diameter",diameter,length,false},{"gear_tip_diameter",diameter+2*p.module,length,false},
            {"gear_root_diameter",diameter-2*p.module*p.cutter_depth,length,false},
            {"gear_pitch",pi*p.module,length,false},{"gear_worm_lead",pi*p.module*p.worm_starts,length,false}};
        if(wheel)values.push_back({"gear_teeth",double(p.teeth),scalar});
        return values;
    }
    const bool internal=is_internal(p.kind);
    double root_diameter=diameter+2*p.module*(p.shift-p.cutter_depth);
    if(internal) {
        root_diameter=0; // No derived diameter exists for an unresolved cutter setup.
        const double difference=double(p.teeth)-p.pinion_cutter_teeth;
        const double iw=involute(alpha)+2*(p.shift-p.pinion_cutter_shift)*
            std::tan(p.kind==Kind::InternalHelical?p.pressure_degrees*pi/180:alpha)/difference;
        if(difference>0&&std::isfinite(iw)&&iw>=0) {
            const double working=internal_detail::inverse_involute(iw);
            root_diameter=p.kind==Kind::InternalHelical?
                p.module*difference*std::cos(alpha)/(std::cos(working)*std::cos(beta))+
                    p.module*(p.pinion_cutter_teeth/std::cos(beta)+2*(p.cutter_depth+p.pinion_cutter_shift)):
                p.module*difference*std::cos(alpha)/std::cos(working)+
                    p.module*(p.pinion_cutter_teeth+2*(p.cutter_depth+p.pinion_cutter_shift));
        }
    }
    std::vector<GearParameterValue> values{{"side0_length",width(0),length},{"side1_length",width(1),length},
        {"gear_module",p.module,length},{"gear_teeth",double(p.teeth),scalar},
        {"gear_pressure_angle",p.pressure_degrees,angle},{"gear_shift",p.shift,scalar},
        {"gear_helix_angle",p.helix_degrees,angle},{"gear_cutter_depth",p.cutter_depth,scalar},
        {"gear_cutter_radius",p.cutter_radius,scalar},{"gear_tip_shortening",p.tip_shortening,scalar},
        {"gear_thickness_reduction",p.thickness_reduction,length},
        {"gear_reference_diameter",diameter,length,false},{"gear_base_diameter",diameter*std::cos(alpha),length,false},
        {"gear_tip_diameter",diameter+2*p.module*(internal?-1+p.shift+p.tip_shortening:1+p.shift-p.tip_shortening),length,false},
        {"gear_root_diameter",root_diameter,length,false},
        {"gear_pitch",pi*p.module/std::cos(beta),length,false},
        {"gear_base_pitch",pi*p.module*std::cos(alpha)/std::cos(beta),length,false}};
    if(p.kind==Kind::Herringbone) {
        for(auto& parameter:values)if(parameter.key=="side0_length"||parameter.key=="side1_length")parameter.writable=false;
        values.push_back({"gear_width",width(0)+width(1),length});
        values.push_back({"gear_herringbone_groove",p.herringbone_groove?1.:0.,scalar});
        values.push_back({"gear_herringbone_groove_width",p.herringbone_groove_width,length});
        values.push_back({"gear_herringbone_groove_depth",p.herringbone_groove_depth,length});
        values.push_back({"gear_herringbone_transition_width",p.herringbone_transition_width,length});
        values.push_back({"gear_herringbone_relief_width",p.herringbone_relief_width,length});
        values.push_back({"gear_herringbone_flank_relief",p.herringbone_flank_relief,length});
    }
    if(internal) {
        values.push_back({"gear_pinion_cutter_teeth",double(p.pinion_cutter_teeth),scalar});
        values.push_back({"gear_pinion_cutter_shift",p.pinion_cutter_shift,scalar});
        values.push_back({"gear_rim_thickness",p.rim_thickness,length});
    }
    if(p.kind==Kind::Bevel) {
        double delta=0,apex=0,tip=0,root=0;
        try {
            delta=bevel_pitch_angle(p);apex=bevel_apex_distance(p);
            const double R=std::hypot(apex,diameter/2),h=p.module/R*(p.cutter_depth-p.shift);
            tip=2*apex*std::tan(delta+std::atan(p.module/R*(1+p.shift-p.tip_shortening)));
            root=2*apex*(std::sin(delta)-h*std::cos(delta))/(std::cos(delta)+h*std::sin(delta));
        }catch(const std::invalid_argument&){} // Derived values of an unresolved definition are unavailable.
        for(auto& value:values) {
            if(value.key=="gear_tip_diameter")value.value=tip;
            if(value.key=="gear_root_diameter")value.value=root;
            if(value.key=="gear_base_diameter"||value.key=="gear_base_pitch")value.value=0;
        }
        values.push_back({"gear_mating_teeth",double(p.mating_teeth),scalar});
        values.push_back({"gear_shaft_angle",p.shaft_angle_degrees,angle});
        values.push_back({"gear_pitch_cone_angle",delta*180/pi,angle,false});
        values.push_back({"gear_apex_distance",apex,length,false});
        std::erase_if(values,[](const auto& value){return value.key=="gear_base_diameter"||value.key=="gear_base_pitch"||value.key=="gear_helix_angle";});
    }
    return values;
}
void assign_gear_parameter(HistoryContainer& feature,const std::string& key,double value){
    require(std::isfinite(value),"Gear parameters must be finite");
    require(!feature.value_locks.contains(key),"The family dimension is locked.");
    auto next=feature;
    const bool sprocket=next.mech_gear.kind==Kind::Sprocket;
    if(sprocket)require(key=="gear_teeth"||key=="gear_width"||key=="side0_length"||key=="side1_length",
        "Invalid sprocket profile.");
    if((sprocket||next.mech_gear.kind==Kind::Herringbone)&&(key=="gear_width"||key=="side0_length"||key=="side1_length")){
        require(value>=0,"Gear widths cannot be negative");
        for(const auto* width_key:{"gear_width","side0_length","side1_length"})
            require(!feature.value_locks.contains(width_key),"The family dimension is locked.");
        for(auto& side:next.feature.sides){
            side.operation=value==0?FeatureSideOperation::None:FeatureSideOperation::Extrusion;
            if(value>0)side.length=key=="gear_width"?value/2:value;
        }
    }else if(key=="side0_length"||key=="side1_length"){
        require(value>=0,"Gear widths cannot be negative");
        auto& side=next.feature.sides[key=="side0_length"?0:1];
        side.operation=value==0?FeatureSideOperation::None:FeatureSideOperation::Extrusion;
        if(value>0)side.length=value;
    }else if(key=="gear_herringbone_groove") {
        require(next.mech_gear.kind==Kind::Herringbone&&(value==0||value==1),"Invalid gear or generating rack parameters");
        next.mech_gear.herringbone_groove=value==1;
    }else if(key=="gear_face_milled_wheel") {
        require(is_face_milled(next.mech_gear.kind)&&(value==0||value==1),"Invalid face-milled gear geometry");
        if(next.mech_gear.face_milled_wheel!=(value==1)) {
            require(!feature.value_locks.contains("gear_teeth")&&!feature.value_locks.contains("gear_mating_teeth"),"The family dimension is locked.");
            std::swap(next.mech_gear.teeth,next.mech_gear.mating_teeth);next.mech_gear.face_milled_wheel=value==1;
        }
    }else if(key=="gear_worm_starts") {
        require(value>=1&&value<=100&&std::floor(value)==value,"Invalid worm or generating cutter parameters");
        next.mech_gear.worm_starts=static_cast<unsigned>(value);
    }else if(key=="gear_worm_hand") {
        require(value==1||value==-1,"Invalid worm or generating cutter parameters");
        next.mech_gear.worm_hand=static_cast<int>(value);
    }else if(key=="gear_teeth"||key=="gear_pinion_cutter_teeth"||key=="gear_mating_teeth"){
        require(value>=2&&value<=1000&&std::floor(value)==value,"Gear tooth count must be an integer from 2 to 1000");
        (key=="gear_teeth"?next.mech_gear.teeth:key=="gear_mating_teeth"?next.mech_gear.mating_teeth:next.mech_gear.pinion_cutter_teeth)=static_cast<unsigned>(value);
    }else{
        static const std::map<std::string,double MechGearParameters::*> fields{
            {"gear_herringbone_groove_width",&MechGearParameters::herringbone_groove_width},
            {"gear_herringbone_groove_depth",&MechGearParameters::herringbone_groove_depth},
            {"gear_herringbone_transition_width",&MechGearParameters::herringbone_transition_width},
            {"gear_herringbone_relief_width",&MechGearParameters::herringbone_relief_width},
            {"gear_herringbone_flank_relief",&MechGearParameters::herringbone_flank_relief},
            {"gear_module",&MechGearParameters::module},{"gear_pressure_angle",&MechGearParameters::pressure_degrees},
            {"gear_shift",&MechGearParameters::shift},{"gear_helix_angle",&MechGearParameters::helix_degrees},
            {"gear_cutter_depth",&MechGearParameters::cutter_depth},{"gear_cutter_radius",&MechGearParameters::cutter_radius},
            {"gear_tip_shortening",&MechGearParameters::tip_shortening},{"gear_thickness_reduction",&MechGearParameters::thickness_reduction},
            {"gear_pinion_cutter_shift",&MechGearParameters::pinion_cutter_shift},{"gear_rim_thickness",&MechGearParameters::rim_thickness},
            {"gear_shaft_angle",&MechGearParameters::shaft_angle_degrees},
            {"gear_face_mill_offset",&MechGearParameters::face_mill_offset},{"gear_face_mill_radius",&MechGearParameters::face_mill_radius},
            {"gear_face_mill_point_width",&MechGearParameters::face_mill_point_width},
            {"gear_face_mill_wheel_addendum",&MechGearParameters::face_mill_wheel_addendum},{"gear_face_mill_clearance",&MechGearParameters::face_mill_clearance},
            {"gear_worm_diameter_quotient",&MechGearParameters::worm_diameter_quotient}};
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
        if(parent.mech_gear.kind==Kind::Sprocket&&!unresolved)
            require(parent.feature.sides[0].operation==FeatureSideOperation::Extrusion&&
                parent.feature.sides[1].operation==FeatureSideOperation::Extrusion&&
                parent.feature.sides[0].length==parent.feature.sides[1].length&&
                parent.feature.sides[0].length*2<sprocket::chain(parent.mech_gear.chain_size).inner,
                "Sprocket width must be symmetric and less than the inner chain width.");
        if(parent.mech_gear.kind==Kind::Herringbone&&!unresolved)
            require(parent.feature.sides[0].operation==parent.feature.sides[1].operation&&
                parent.feature.sides[0].length==parent.feature.sides[1].length,
                "Herringbone gear width must be symmetric about XY");
        if(unresolved&&found==groups.end())continue;
        if(parent.mech_gear.kind==Kind::Worm||parent.mech_gear.kind==Kind::Rack||parent.mech_gear.kind==Kind::Sprocket||is_face_milled(parent.mech_gear.kind)||uses_cnc_herringbone(parent.mech_gear)) {
            require(found!=groups.end()&&found->second.size()==1&&found->second.contains("blank"),"Invalid gear feature children");
            const auto& child=*found->second.at("blank");
            const auto sketch=std::ranges::find(sketches,child.feature.sketch_id,&sketcher::Sketch::id);
            require(child.feature_kind==FeatureKind::Feature&&sketch!=sketches.end()&&sketch->owner_container_id==child.id&&
                child.combine_mode==CombineMode::Add&&(unresolved||(is_face_milled(parent.mech_gear.kind)?
                    child.feature.sides[0].operation==FeatureSideOperation::Revolution&&
                    child.feature.sides[0].rotation_extent==FeatureRotationExtent::Full&&child.feature.sides[1].operation==FeatureSideOperation::None:
                    child.feature.sides==parent.feature.sides)),"Invalid gear feature children");
            auto row=std::ranges::find(body->entries,parent.id,&PartHistoryEntry::id);
            require(row!=body->entries.end(),"Invalid MECH child binding");
            const auto first=static_cast<std::size_t>(row-body->entries.begin());
            require(++row!=body->entries.end()&&row->id==child.id&&row->kind==PartHistoryKind::Feature&&
                (body->cursor<=first||body->cursor>=first+2),"Gear children must remain one ordered history group");
            continue;
        }
        require(found!=groups.end()&&found->second.size()==3&&found->second.contains("blank")&&
            found->second.contains("cut")&&found->second.contains("pattern"),"Gear is missing its blank, cut or Pattern");
        const auto& blank=*found->second.at("blank"),cut=*found->second.at("cut"),pattern=*found->second.at("pattern");
        for(const auto* feature:{&blank,&cut}){
            if(parent.mech_gear.kind==Kind::Bevel) {
                require(feature->feature_kind==FeatureKind::Loft&&feature->loft.profiles.size()==2&&feature->loft.guides.empty()&&
                    feature->combine_mode==(feature==&blank?CombineMode::Add:CombineMode::Subtract),"Invalid bevel gear Loft children");
                validate_loft(*feature);continue;
            }
            const auto sketch=std::ranges::find(sketches,feature->feature.sketch_id,&sketcher::Sketch::id);
            require(feature->feature_kind==FeatureKind::Feature&&sketch!=sketches.end()&&sketch->owner_container_id==feature->id&&
                feature->combine_mode==(feature==&blank?CombineMode::Add:CombineMode::Subtract),"Invalid gear feature children");
            if((parent.mech_gear.kind==Kind::WormWheel||
                    (parent.mech_gear.kind==Kind::Herringbone&&parent.mech_gear.herringbone_groove))&&feature==&blank) {
                require(feature->feature.sides[0].operation==FeatureSideOperation::Revolution&&
                    feature->feature.sides[0].rotation_extent==FeatureRotationExtent::Full&&
                    feature->feature.sides[1].operation==FeatureSideOperation::None,"Invalid gear feature children");
            } else if(!unresolved)require(feature->feature.sides==parent.feature.sides,"Gear cuts must reach both blank ends");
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
    // A version-5 sprocket is self-contained. Retain the version-4 encoding
    // and calculated-definition fingerprints of every earlier gear.
    if(p.kind==Kind::Sprocket)return {{"version",5},{"kind","roller-sprocket"},
        {"chain_size_b",p.chain_size},{"teeth",p.teeth}};
    nlohmann::json result={{"version",4},{"kind",p.kind==Kind::Internal?"internal":p.kind==Kind::Bevel?"bevel":p.kind==Kind::Worm?"worm":p.kind==Kind::WormWheel?"worm-wheel":p.kind==Kind::Herringbone?"herringbone":p.kind==Kind::InternalHelical?"internal-helical":p.kind==Kind::Rack?"rack":p.kind==Kind::Hypoid?"hypoid":p.kind==Kind::SpiralBevel?"spiral-bevel":"external"},{"module",p.module},{"teeth",p.teeth},
        {"pressure_degrees",p.pressure_degrees},{"shift",p.shift},
        {"helix_degrees",p.helix_degrees},{"cutter_depth",p.cutter_depth},
        {"cutter_radius",p.cutter_radius},{"tip_shortening",p.tip_shortening},
        {"thickness_reduction",p.thickness_reduction},{"pinion_cutter_teeth",p.pinion_cutter_teeth},
        {"pinion_cutter_shift",p.pinion_cutter_shift},{"rim_thickness",p.rim_thickness},
        {"mating_teeth",p.mating_teeth},{"shaft_angle_degrees",p.shaft_angle_degrees},
        {"worm_diameter_quotient",p.worm_diameter_quotient},{"worm_starts",p.worm_starts},{"worm_hand",p.worm_hand}};
    if(is_face_milled(p.kind))result["face_milled"]={{"wheel",p.face_milled_wheel},{"offset",p.face_mill_offset},
        {"radius",p.face_mill_radius},{"point_width",p.face_mill_point_width},
        {"wheel_addendum",p.face_mill_wheel_addendum},{"clearance",p.face_mill_clearance}};
    if(p.kind==Kind::Herringbone)result["central_groove"]={{"enabled",p.herringbone_groove},
        {"width",p.herringbone_groove_width},{"depth_below_root",p.herringbone_groove_depth}};
    if(p.kind==Kind::Herringbone)result["cnc_form_milling"]={{"motion_version",1},
        {"transition_width",p.herringbone_transition_width},{"relief_width",p.herringbone_relief_width},
        {"flank_relief",p.herringbone_flank_relief}};
    return result;
}
MechGearParameters load_mech_gear(const nlohmann::json& value){
    const int version=value.at("version");
    if(version==5) {
        require(value.at("kind")=="roller-sprocket"&&value.size()==4&&
            value.at("teeth").is_number_integer()&&value.at("teeth")>=sprocket::min_teeth&&
            value.at("teeth")<=sprocket::max_teeth&&value.at("chain_size_b").is_number_integer()&&
            value.at("chain_size_b")>=6&&value.at("chain_size_b")<=24,"Invalid sprocket profile.");
        MechGearParameters p;p.kind=Kind::Sprocket;
        p.chain_size=value.at("chain_size_b");p.teeth=value.at("teeth");
        validate_mech_gear(p);return p;
    }
    // Older definitions have no chain selection. Their gear kind and
    // parameters retain their original meaning through default initialization.
    require(version==3||version==4,"Unsupported involute gear definition");
    MechGearParameters p;
    const auto kind=value.at("kind").get<std::string>();
    require(kind=="external"||kind=="internal"||kind=="bevel"||kind=="worm"||kind=="worm-wheel"||
        (version>=4&&(kind=="herringbone"||kind=="internal-helical"||kind=="rack"||kind=="hypoid"||kind=="spiral-bevel")),"Unsupported involute gear definition");
    // Version 3 has no chevron law. Its existing kinds retain their exact
    // parameters and material behavior when converted into version 4.
    p.kind=kind=="internal"?Kind::Internal:kind=="bevel"?Kind::Bevel:kind=="worm"?Kind::Worm:kind=="worm-wheel"?Kind::WormWheel:kind=="herringbone"?Kind::Herringbone:kind=="internal-helical"?Kind::InternalHelical:kind=="rack"?Kind::Rack:kind=="hypoid"?Kind::Hypoid:kind=="spiral-bevel"?Kind::SpiralBevel:Kind::External;
#define READ(field) value.at(#field).get_to(p.field)
    READ(module);READ(teeth);READ(pressure_degrees);READ(shift);READ(helix_degrees);
    READ(cutter_depth);READ(cutter_radius);READ(tip_shortening);READ(thickness_reduction);
    READ(pinion_cutter_teeth);READ(pinion_cutter_shift);READ(rim_thickness);
    READ(mating_teeth);READ(shaft_angle_degrees);
    READ(worm_diameter_quotient);READ(worm_starts);READ(worm_hand);
#undef READ
    if(is_face_milled(p.kind)) {
        const auto& f=value.at("face_milled");f.at("wheel").get_to(p.face_milled_wheel);f.at("offset").get_to(p.face_mill_offset);
        f.at("radius").get_to(p.face_mill_radius);f.at("point_width").get_to(p.face_mill_point_width);
        f.at("wheel_addendum").get_to(p.face_mill_wheel_addendum);f.at("clearance").get_to(p.face_mill_clearance);
    }
    if(p.kind==Kind::Herringbone&&value.contains("central_groove")) {
        const auto& groove=value.at("central_groove");groove.at("enabled").get_to(p.herringbone_groove);
        groove.at("width").get_to(p.herringbone_groove_width);groove.at("depth_below_root").get_to(p.herringbone_groove_depth);
    }
    if(p.kind==Kind::Herringbone) {
        const auto& milling=value.at("cnc_form_milling");
        require(milling.at("motion_version")==1,"Unsupported involute gear definition");
        milling.at("transition_width").get_to(p.herringbone_transition_width);
        milling.at("relief_width").get_to(p.herringbone_relief_width);
        milling.at("flank_relief").get_to(p.herringbone_flank_relief);
    }
    validate_mech_gear(p);return p;
}
GearSections gear_sections(const std::string& blank_owner,const std::string& tool_owner,const MechGearParameters& p,double maximum_scale,double low,double high){
    require(!blank_owner.empty()&&!tool_owner.empty()&&blank_owner!=tool_owner,"Gear section owners are unavailable");
    GearSections result;
    if(is_face_milled(p.kind)) {result.blank=face_milled_blank(blank_owner,p,low,high);return result;}
    if(p.kind==Kind::Sprocket) {result.blank=sprocket::section(blank_owner,p);return result;}
    if(p.kind==Kind::Rack) {result.blank=rack_gear_section(blank_owner,p);return result;}
    if(uses_cnc_herringbone(p)) {
        const kernel::gearing::cnc_herringbone::Envelope envelope(cnc_herringbone_parameters(p));
        auto& blank=result.blank;blank=sketcher::Sketch::create_default();
        blank.id=blank_owner+":gear-blank";blank.owner_container_id=blank_owner;blank.plane_auto=false;
        blank.points.push_back({blank.id+":center",0,0,true,true});
        blank.circles.push_back({blank.id+":tip",blank.id+":center",envelope.tool.profile.ra});
        blank.validate();return result;
    }
    if(p.kind==Kind::Worm) {
        require(p.shift==0&&p.helix_degrees==0&&p.tip_shortening==0,"Invalid worm or generating cutter parameters");
        WormProfile profile({p.module,p.worm_diameter_quotient,p.pressure_degrees,p.worm_starts,p.mating_teeth,
            p.worm_hand,p.cutter_depth,p.cutter_radius,p.thickness_reduction});
        result.blank=worm_transverse_section(blank_owner,profile);result.curve_error_bound=profile.max_bound;
        return result;
    }
    if(p.kind==Kind::WormWheel) {
        require(p.shift==0&&p.helix_degrees==0&&p.tip_shortening==0,"Invalid worm or generating cutter parameters");
        const WormParameters parameters{p.module,p.worm_diameter_quotient,p.pressure_degrees,p.worm_starts,p.teeth,
            p.worm_hand,p.cutter_depth,p.cutter_radius,p.thickness_reduction};
        result.blank=worm_wheel_blank(blank_owner,parameters,low,high);
        result.tool=worm_wheel_section(tool_owner,parameters,result.curve_error_bound);
        return result;
    }
    Point reference,foot,join,tip;
    double ra{},rf{},blank_radius{};
    std::vector<Cubic> root,flank;
    const bool internal=is_internal(p.kind);
    if(internal) {
        const InternalProfile profile({p,p.pinion_cutter_teeth,p.pinion_cutter_shift,p.rim_thickness});
        const double u=(std::sqrt((profile.r-profile.rb)*(profile.r+profile.rb))-
            profile.center_distance*std::sin(profile.working_alpha))/profile.cutter_rb;
        reference=profile.point(false,(u-profile.flank_first)/(profile.flank_last-profile.flank_first));
        foot=profile.point(true,0);join=profile.point(true,1);tip=profile.point(false,1);
        ra=profile.ra;rf=profile.rf;blank_radius=profile.outer_radius;root=profile.root;flank=profile.flank;
        result.root_end=profile.root_last;result.flank_start=profile.flank_first;result.curve_error_bound=profile.max_bound;
    }else if(p.kind==Kind::Bevel) {
        require(p.helix_degrees==0,"Straight bevel gears require zero helix angle");
        const BevelProfile profile(p,bevel_pitch_angle(p),maximum_scale);
        reference=profile.point(2,0);foot=profile.point(0,0);
        join=profile.point(1,profile.root_end);tip=profile.point(2,profile.tip);
        ra=norm(tip);rf=norm(foot);blank_radius=ra;
        const auto append=[&](unsigned branch,std::vector<Cubic>& output,double offset){
            const auto& input=profile.curves[branch];
            const double first=input.front().first,length=input.back().last-first;
            for(auto curve:input){curve.first=offset+(curve.first-first)/length;curve.last=offset+(curve.last-first)/length;output.push_back(curve);}
        };
        append(0,root,0);append(1,root,1);append(2,flank,0);
        result.root_end=profile.root_end;result.flank_start=profile.flank_start;result.curve_error_bound=profile.max_bound;
    }else {
        const Profile profile(p);
        reference=profile.flank_point(std::tan(profile.alpha));
        foot=profile.root_point(-pi/2);join=profile.root_point(profile.root_end);tip=profile.flank_point(profile.flank_end);
        ra=profile.ra;rf=profile.rf;blank_radius=profile.ra;root=profile.root;flank=profile.flank;
        result.root_end=profile.root_end;result.flank_start=profile.flank_start;result.curve_error_bound=profile.max_bound;
    }
    const double rotation=-std::atan2(reference.y,reference.x);
    result.phase_degrees=rotation*180/pi;
    auto& blank=result.blank;blank=sketcher::Sketch::create_default();
    blank.id=blank_owner+":gear-blank";blank.owner_container_id=blank_owner;blank.plane_auto=false;
    blank.points.push_back({blank.id+":center",0,0,true,true});
    blank.circles.push_back({blank.id+":tip",blank.id+":center",blank_radius});
    if(internal)blank.circles.push_back({blank.id+":inside",blank.id+":center",ra});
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
    const double reach=ra+(internal?-.1:.1)*p.module;
    for(int sign:{-1,1}){
        const std::string side=sign<0?"left":"right";
        const auto mirror=[&](Point value){value.x*=sign;return value;};
        point(side+"-foot",mirror(foot));point(side+"-join",mirror(join));point(side+"-tip",mirror(tip));
        point(side+"-outer",mirror(tip*(reach/ra)));
        spline(side+"-root",side+"-foot",side+"-join",root,sign);
        spline(side+"-flank",side+"-join",side+"-tip",flank,sign);
        tool.segments.push_back({id(side+"-exit"),id(side+"-tip"),id(side+"-outer")});
    }
    if(norm(foot-Point{-foot.x,foot.y})>1e-8)arc("floor","right-foot","left-foot",rf);
    else {
        // A zero-width rack tip has one shared incident point.
        for(auto& curve:tool.bsplines)for(auto& pole:curve.control_point_ids)if(pole==id("left-foot"))pole=id("right-foot");
        std::erase_if(tool.points,[&](const auto& value){return value.id==id("left-foot");});
    }
    arc("mouth","right-outer","left-outer",reach);
    if(p.kind==Kind::Herringbone&&p.herringbone_groove)blank=herringbone_groove_blank(blank_owner,p,low,high);
    blank.validate();tool.validate();return result;
}
}
