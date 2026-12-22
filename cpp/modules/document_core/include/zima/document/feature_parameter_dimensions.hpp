#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/opening_dimension_policy.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/kernel/dimension_layout.hpp>
namespace zima::document {
// Read-only parameter annotations shared by modeling inspection and Drawings.
// Consume resolved placement data without solving references or bodies.
inline bool has_primitive_parameter_dimensions(FeatureKind kind) {
        return kind==FeatureKind::MechVPulley||kind==FeatureKind::MechGear||kind==FeatureKind::Hole||kind==FeatureKind::Thread||
        kind==FeatureKind::Loft||kind==FeatureKind::TwistedSheet;
}
inline kernel::ViewerMesh primitive_parameter_dimensions(const HistoryContainer& feature) {
    kernel::ViewerMesh mesh;
    const auto* container=&feature;
    constexpr double visible_parameter_dimension_epsilon=1e-12;
        const auto append_dimension = [&](const std::string& owner,
                const char* key, const char* label,
                zima::kernel::Vec3 witness_first,
                zima::kernel::Vec3 witness_second,
                zima::kernel::Vec3 offset, double value) {
            if (std::abs(value) <= visible_parameter_dimension_epsilon) return;
            // Keep every non-degenerate linear dimension in one modeling
            // plane.  The measured segment supplies the first in-plane
            // direction; project the preferred offset perpendicular to it so
            // both witness lines are true perpendiculars.  This also gives a
            // stable plane for an arbitrary point-to-point measurement.
            const zima::kernel::Vec3 measured{
                witness_second.x - witness_first.x,
                witness_second.y - witness_first.y,
                witness_second.z - witness_first.z};
            const auto dot = [](const zima::kernel::Vec3& left,
                                 const zima::kernel::Vec3& right) {
                return left.x * right.x + left.y * right.y +
                    left.z * right.z;
            };
            const double measured_squared = dot(measured, measured);
            const double requested_offset_length = std::sqrt(dot(offset, offset));
            if (measured_squared > 1.0e-18 &&
                requested_offset_length > 1.0e-9) {
                const double parallel = dot(offset, measured) / measured_squared;
                offset = {offset.x - measured.x * parallel,
                    offset.y - measured.y * parallel,
                    offset.z - measured.z * parallel};
                double perpendicular_length = std::sqrt(dot(offset, offset));
                if (perpendicular_length <= 1.0e-9) {
                    const std::array basis{
                        zima::kernel::Vec3{1.0, 0.0, 0.0},
                        zima::kernel::Vec3{0.0, 1.0, 0.0},
                        zima::kernel::Vec3{0.0, 0.0, 1.0}};
                    const auto fallback = *std::min_element(
                        basis.begin(), basis.end(), [&](const auto& left,
                            const auto& right) {
                            return std::abs(dot(left, measured)) <
                                std::abs(dot(right, measured));
                        });
                    const double fallback_parallel =
                        dot(fallback, measured) / measured_squared;
                    offset = {fallback.x - measured.x * fallback_parallel,
                        fallback.y - measured.y * fallback_parallel,
                        fallback.z - measured.z * fallback_parallel};
                    perpendicular_length = std::sqrt(dot(offset, offset));
                }
                const double scale = requested_offset_length /
                    perpendicular_length;
                offset = {offset.x * scale, offset.y * scale, offset.z * scale};
            }
            mesh.dimensions.push_back({witness_first, witness_second,
                {witness_first.x + offset.x, witness_first.y + offset.y,
                    witness_first.z + offset.z},
                {witness_second.x + offset.x, witness_second.y + offset.y,
                    witness_second.z + offset.z}, value,
                {owner, std::string("parameter:") + key, {}}, {}});
            if (measured_squared > 1.0e-18) {
                const zima::kernel::Vec3 normal{
                    measured.y * offset.z - measured.z * offset.y,
                    measured.z * offset.x - measured.x * offset.z,
                    measured.x * offset.y - measured.y * offset.x};
                const double normal_length = std::sqrt(dot(normal, normal));
                if (normal_length > 1.0e-9) {
                    mesh.dimensions.back().plane_normal = {
                        normal.x / normal_length,
                        normal.y / normal_length,
                        normal.z / normal_length};
                }
            }
            static_cast<void>(label);
        };
                const auto origin = zima::kernel::Vec3{
                    container->placement.x, container->placement.y,
                    container->placement.z};
                // Feature dimensions are authored only in local coordinates;
                // this shared frame is their sole conversion into View space.
                const auto dimension_frame =
                    kernel::annotation_frame(origin, {container->placement.rotation_x,container->placement.rotation_y,container->placement.rotation_z});
                const auto local = [&](double x, double y, double z) {
                    return dimension_frame.world({x, y, z});
                };
                const auto local_vector = [&](zima::kernel::Vec3 value) {
                    return kernel::dimension_sub(dimension_frame.world(value), origin);
                };
                const auto linear = [&](const char* key, const char* label,
                        zima::kernel::Vec3 first, zima::kernel::Vec3 second,
                        zima::kernel::Vec3 offset, double value) {
                    append_dimension(container->id, key, label, first, second,
                        local_vector(offset), value);
                };
                const auto radius = [&](const char* key,
                        zima::kernel::Vec3 center, zima::kernel::Vec3 rim,
                        zima::kernel::Vec3 offset, double value) {
                    if (std::abs(value) <=
                            visible_parameter_dimension_epsilon) return;
                    append_dimension(container->id, key, "", center, rim,
                        local_vector(offset), value);
                    mesh.dimensions.back().kind =
                        zima::kernel::ViewerDimensionKind::Radius;
                };
                using zima::document::FeatureKind;
                if(container->feature_kind==FeatureKind::MechVPulley) {
                    v_pulley_geometry::Dimensions d;
                    try{d=v_pulley_geometry::dimensions(container->mech_v_pulley);}catch(const std::exception&){return mesh;}
                    const auto diameter=[&](const char* key,double radius,double angle,bool driving) {
                        if(radius<=0)return;
                        const auto rim=local(radius*std::cos(angle),radius*std::sin(angle),0);
                        kernel::ViewerDimension value{origin,rim,origin,rim,2*radius,{container->id,std::string("parameter:")+key,{}},""};
                        value.kind=kernel::ViewerDimensionKind::Diameter;value.label_prefix="⌀ ";
                        value.plane_normal=local_vector({0,0,1});value.driving=driving&&!container->value_locks.contains(key);
                        if(driving)value.value_lock_key=key;
                        mesh.dimensions.push_back(std::move(value));
                    };
                    diameter("pulley_datum_diameter",d.datum_radius,2.4,true);
                    diameter("pulley_bore_diameter",d.bore_radius,.5,true);
                    diameter("pulley_outer_diameter",d.outer_radius,3.8,false);
                    const double start=v_pulley_first_groove_axial(container->mech_v_pulley)-
                        v_pulley_geometry::catalogue_row(container->mech_v_pulley.profile).edge_distance;
                    linear("pulley_width","",local(d.outer_radius,0,start),local(d.outer_radius,0,start+d.width),{8,0,0},d.width);
                    mesh.dimensions.back().driving=false;
                }
                if(container->feature_kind==FeatureKind::MechGear) {
                    const auto values=gear_parameter_values(*container);
                    const auto value=[&](const char* key){const auto found=std::ranges::find(values,std::string(key),&GearParameterValue::key);return found==values.end()?0.:found->value;};
                    const bool rack=container->mech_gear.kind==gear_geometry::Kind::Rack;
                    const bool face_milled=gear_geometry::is_face_milled(container->mech_gear.kind);
                    const double cone=value("gear_pitch_cone_angle")*std::numbers::pi/180.;
                    const double r=rack?value("gear_rack_length")/2:value("gear_reference_diameter")/2;
                    if(rack) {
                        linear("gear_rack_length","",local(-r,0,0),local(r,0,0),{0,8,0},2*r);
                        mesh.dimensions.back().driving=false;
                    }
                    unsigned index=0;
                    for(const auto* key:{"gear_tip_diameter","gear_reference_diameter","gear_base_diameter","gear_root_diameter"}) {
                        const double d=value(key),a=(135.+30.*index++)*std::numbers::pi/180.;
                        if(d<=0)continue;
                        const auto rim=local(d*.5*std::cos(a),d*.5*std::sin(a),0);
                        kernel::ViewerDimension dimension{origin,rim,origin,rim,d,{container->id,std::string("parameter:")+key,{}},""};
                        dimension.kind=kernel::ViewerDimensionKind::Diameter;dimension.label_prefix="⌀ ";
                        dimension.plane_normal=local_vector({0,0,1});dimension.driving=false;
                        mesh.dimensions.push_back(std::move(dimension));
                    }
                    if(container->mech_gear.kind==gear_geometry::Kind::Herringbone||container->mech_gear.kind==gear_geometry::Kind::Sprocket) {
                        const double width=value("gear_width");
                        linear("gear_width","",local(r,0,-width/2),local(r,0,width/2),{8,0,0},width);
                        mesh.dimensions.back().value_lock_key="gear_width";
                    }else for(unsigned side=0;side<2;++side) {
                        const char* key=side?"side1_length":"side0_length";const double width=value(key);
                        if(width<=0)continue;
                        const double radial=side?-r:r;
                        if(face_milled) {
                            const double station=side?-width:width;
                            linear(key,"",local(r,0,0),local(r+station*std::sin(cone),0,station*std::cos(cone)),{8,0,0},width);
                        }else linear(key,"",local(radial,0,0),local(radial,0,side?-width:width),{side?-8.:8.,0,0},width);
                        mesh.dimensions.back().value_lock_key=key;
                    }
                    const double degrees=container->mech_gear.pressure_degrees,alpha=degrees*std::numbers::pi/180.;
                    const double beta=(face_milled?value("gear_member_spiral_angle"):container->mech_gear.helix_degrees)*std::numbers::pi/180.;
                    const double cb=std::cos(beta),sb=std::sin(beta);
                    const double arm=std::max(3.,r*.3);const auto pitch=local(r,0,0);
                    // The authored pressure angle is normal to the tooth's
                    // pitch-cylinder helix, not the transverse XY angle.
                    kernel::ViewerDimension angle{pitch,pitch,local(r,arm*cb,-arm*sb),
                        local(r+arm*std::sin(alpha),arm*std::cos(alpha)*cb,-arm*std::cos(alpha)*sb),degrees,
                        {container->id,"parameter:gear_pressure_angle",{}},"","°"};
                    angle.kind=kernel::ViewerDimensionKind::Angular;angle.sweep_degrees=degrees;
                    angle.plane_normal=local_vector({0,-sb,-cb});angle.driving=false;
                    if(rack) {
                        const double space=container->mech_gear.module*std::numbers::pi/4+container->mech_gear.thickness_reduction/2;
                        const auto flank=local(-r+space,0,0);
                        angle.witness_first=angle.witness_second=flank;
                        angle.line_first=local(-r+space,arm,0);
                        angle.line_second=local(-r+space+arm*std::sin(alpha),arm*std::cos(alpha),0);
                    }
                    if(container->mech_gear.kind==gear_geometry::Kind::Bevel) {
                        const double delta=value("gear_pitch_cone_angle")*std::numbers::pi/180.;
                        // Normal pressure plane at the pitch-cone generator.
                        angle.line_second=local(r+arm*std::sin(alpha)*std::cos(delta),arm*std::cos(alpha),-arm*std::sin(alpha)*std::sin(delta));
                        angle.plane_normal=local_vector({-std::sin(delta),0,-std::cos(delta)});
                    }
                    if(face_milled) {
                        const kernel::Vec3 across{-std::sin(cone)*sb,cb,-std::cos(cone)*sb},normal{std::cos(cone),0,-std::sin(cone)};
                        const auto first=kernel::dimension_scale(across,arm);
                        const auto second=kernel::dimension_scale(kernel::dimension_add(kernel::dimension_scale(across,std::cos(alpha)),
                            kernel::dimension_scale(normal,std::sin(alpha))),arm);
                        angle.line_first=local(r+first.x,first.y,first.z);angle.line_second=local(r+second.x,second.y,second.z);
                        angle.plane_normal=local_vector(kernel::dimension_cross(across,normal));
                    }
                    if(container->mech_gear.kind==gear_geometry::Kind::Worm) {
                        // ZA worm pressure angle belongs to the axial section.
                        angle.line_first=local(r,0,arm);
                        angle.line_second=local(r+arm*std::sin(alpha),0,arm*std::cos(alpha));
                        angle.plane_normal=local_vector({0,1,0});
                    }
                    if(beta!=0)angle.label_prefix="αₙ ";
                    mesh.dimensions.push_back(std::move(angle));
                    if(beta!=0){
                        kernel::ViewerDimension helix{pitch,pitch,local(r,0,arm),local(r,arm*sb,arm*cb),
                            container->mech_gear.helix_degrees,{container->id,"parameter:gear_helix_angle",{}},"","°"};
                        helix.kind=kernel::ViewerDimensionKind::Angular;helix.sweep_degrees=container->mech_gear.helix_degrees;
                        helix.plane_normal=local_vector({-1,0,0});helix.driving=false;helix.label_prefix="β ";
                        if(face_milled) {
                            helix.value=helix.sweep_degrees=value("gear_member_spiral_angle");
                            helix.reference.semantic_key="parameter:gear_member_spiral_angle";
                            helix.line_first=local(r+arm*std::sin(cone),0,arm*std::cos(cone));
                            helix.line_second=local(r+arm*std::sin(cone)*cb,arm*sb,arm*std::cos(cone)*cb);
                            helix.plane_normal=local_vector({-std::cos(cone),0,std::sin(cone)});
                        }
                        mesh.dimensions.push_back(std::move(helix));
                    }
                }
                if(container->feature_kind==FeatureKind::TwistedSheet) {
                    const auto& p=container->twisted_sheet;
                    const double width_sign=p.sheet_attachment&&container->placement.references.size()>=3&&
                        container->placement.references[2].flip?-1.:1.;
                    const kernel::Vec3 center=p.sheet_attachment?kernel::Vec3{-p.attachment_material_side*p.thickness/2,
                        sheet_attachment_at_midpoint(container->placement.references)?0.:width_sign*p.width/2,0}:kernel::Vec3{};
                    const kernel::Vec3 radial=p.sheet_attachment?kernel::Vec3{0,width_sign,0}:kernel::Vec3{1,0,0};
                    const kernel::Vec3 across=p.sheet_attachment?kernel::Vec3{-static_cast<double>(p.attachment_material_side),0,0}:kernel::Vec3{0,1,0};
                    const auto start=local(center.x,center.y,0),end=local(center.x,center.y,p.length);
                    const double arm=p.width/2+12;
                    linear("length","",start,end,kernel::dimension_scale(radial,arm),p.length);
                    const double sign=p.reverse?-1.:1.;
                    const double radians=sign*p.angle_degrees*std::numbers::pi/180.;
                    const auto ray=local_vector(kernel::dimension_scale(radial,arm));
                    const auto turned=local_vector(kernel::dimension_scale(kernel::dimension_add(
                        kernel::dimension_scale(radial,std::cos(radians)),kernel::dimension_scale(across,std::sin(radians))),arm));
                    kernel::ViewerDimension angle{end,end,kernel::dimension_add(end,ray),kernel::dimension_add(end,turned),
                        p.angle_degrees,{container->id,"parameter:angle",{}},"","°"};
                    angle.kind=kernel::ViewerDimensionKind::Angular;
                    angle.plane_normal=local_vector(kernel::dimension_scale(kernel::dimension_cross(radial,across),sign));
                    angle.sweep_degrees=p.angle_degrees;angle.value_lock_key="angle";
                    mesh.dimensions.push_back(std::move(angle));
                    const auto anchor=local(center.x-radial.x*arm,center.y-radial.y*arm,p.length/2);
                    kernel::ViewerDimension direction{anchor,anchor,anchor,anchor,p.reverse?1.:0.,
                        {container->id,"parameter:twist_direction",{}},"",""};
                    direction.label_only=true;direction.label_position=anchor;
                    direction.display_text_override=p.reverse?"L":"R";
                    mesh.dimensions.push_back(std::move(direction));
                }
                if(container->feature_kind==FeatureKind::Loft&&container->loft.result_type==ProfileResultType::Thin)
                    linear("thickness","t = ",local(0,0,0),local(container->loft.thickness,0,0),{0,8,0},container->loft.thickness);
                if (container->feature_kind == FeatureKind::Thread) {
                    const double diameter=container->thread.enabled
                        ? container->thread.profile_diameter : container->thread.nominal_diameter;
                    const bool referenced_work_plane = !placement_references_use_whole_origin(container->placement.references)&&std::any_of(
                        container->placement.references.begin(),
                        container->placement.references.end(),
                        [](const auto& reference) {
                            return !reference.orientation_only &&
                                reference.supports_offset && !reference.perpendicular_distance &&
                                !reference.owner_id.empty();
                        });
                    const auto axial = [&](double distance) {
                        if (container->thread.direction == zima::document::ExtrusionDirection::Reverse)
                            distance = -distance;
                        return referenced_work_plane
                            ? local(0,-distance,0)
                            : local(0,0,distance);
                    };
                    const auto diameter_dimension = [&](const char* key, double size,
                            double depth, const std::string& text) {
                        const auto center = axial(depth);
                        const auto radial = local_vector({size*0.5,0,0});
                        const zima::kernel::Vec3 rim{center.x+radial.x,
                            center.y+radial.y,center.z+radial.z};
                        mesh.dimensions.push_back({center, rim, center, rim, size,
                            {container->id,std::string("parameter:")+key,{}},""});
                        auto& dimension=mesh.dimensions.back();
                        dimension.kind=zima::kernel::ViewerDimensionKind::Diameter;
                        dimension.label_prefix="⌀ ";
                        const auto axis_point=axial(1.0);
                        dimension.plane_normal={axis_point.x-origin.x,
                            axis_point.y-origin.y,axis_point.z-origin.z};
                        dimension.display_text_override=text;
                    };
                    const double resolved_length=zima::document::PartDocument::thread_length(*container);
                    const double display_length=std::isfinite(resolved_length) && resolved_length>0
                        ? resolved_length : container->thread.length_forward;
                    const double bore_start=container->thread.chamfer_enabled
                        ? container->thread.chamfer_depth : 0.0;
                    diameter_dimension("bore_diameter", diameter,
                        container->thread.enabled
                            ? std::max(bore_start,display_length*0.5)
                            : bore_start, "");
                    if (container->thread.enabled) {
                        auto& bore_dimension=mesh.dimensions.back();
                        // Opposite leaders keep bore and thread labels distinct
                        // even when looking straight down the opening axis.
                        const auto center=bore_dimension.witness_first;
                        const auto rim=bore_dimension.witness_second;
                        bore_dimension.witness_second={2*center.x-rim.x,
                            2*center.y-rim.y,2*center.z-rim.z};
                        bore_dimension.line_second=bore_dimension.witness_second;
                        bore_dimension.driving=false;
                        bore_dimension.reference.semantic_key="measurement:bore_diameter";
                        diameter_dimension("thread_designation",
                            container->thread.nominal_diameter,
                            display_length,
                            container->thread.designation);
                        if (container->thread.length_end_condition == zima::document::EndCondition::Length)
                        linear("thread_length", "Délka závitu = ", origin,
                            axial(container->thread.length_forward), {8,8,0},
                            container->thread.length_forward);
                    }
                    if (container->thread.end_condition_forward == zima::document::EndCondition::Length) {
                        linear("bore_length", "Hloubka otvoru = ", origin,
                            axial(container->thread.bore_length), {14,14,0},
                            container->thread.bore_length);
                    }
                    const auto cone_angle = [&](const char* key, double degrees,
                            double rim_depth, double rim_radius) {
                        auto angle=opening_cone_angle_dimension(container->id, key,
                            degrees,rim_depth,rim_radius);
                        if (!angle) return;
                        const auto radial=local_vector({1,0,0});
                        const auto along=axial(1.0);
                        const zima::kernel::Vec3 axis{along.x-origin.x,
                            along.y-origin.y,along.z-origin.z};
                        const auto point=[&](const zima::kernel::Vec3& p) {
                            const auto center=axial(p.y);
                            return zima::kernel::Vec3{center.x+radial.x*p.x,
                                center.y+radial.y*p.x,center.z+radial.z*p.x};
                        };
                        angle->witness_first=point(angle->witness_first);
                        angle->witness_second=point(angle->witness_second);
                        angle->line_first=point(angle->line_first);
                        angle->line_second=point(angle->line_second);
                        if (angle->label_position)
                            angle->label_position=point(*angle->label_position);
                        angle->plane_normal={radial.y*axis.z-radial.z*axis.y,
                            radial.z*axis.x-radial.x*axis.z,
                            radial.x*axis.y-radial.y*axis.x};
                        mesh.dimensions.push_back(std::move(*angle));
                    };
                    if (container->thread.chamfer_enabled) {
                        linear("chamfer_depth", "Sražení = ", origin,
                            axial(container->thread.chamfer_depth), {-10,0,0},
                            container->thread.chamfer_depth);
                        const double mouth_radius=diameter*0.5+
                            container->thread.chamfer_depth*std::tan(
                                container->thread.chamfer_angle_degrees*std::numbers::pi/360.0);
                        cone_angle("chamfer_angle", container->thread.chamfer_angle_degrees,
                            0.0, mouth_radius);
                    }
                    if (container->hole.drill_point_enabled &&
                        container->thread.end_condition_forward == zima::document::EndCondition::Length)
                        cone_angle("drill_point_angle", container->hole.drill_point_angle_degrees,
                            container->thread.bore_length, diameter*0.5);
                }
                if (container->feature_kind == FeatureKind::Hole &&
                        container->hole.thread_enabled &&
                        container->hole.thread_end_condition ==
                            zima::document::EndCondition::Length) {
                    const bool referenced_work_plane =
                        !placement_references_use_whole_origin(
                            container->placement.references) &&
                        std::any_of(container->placement.references.begin(),
                            container->placement.references.end(),
                            [](const auto& reference) {
                                return !reference.orientation_only &&
                                    reference.supports_offset && !reference.perpendicular_distance &&
                                    !reference.owner_id.empty();
                            });
                    const auto axial = [&](double distance) {
                        return referenced_work_plane
                            ? local(0,distance,0)
                            : local(0,0,distance);
                    };
                    linear("thread_length", "Délka závitu = ", origin,
                        axial(container->hole.thread_length), {8,8,0},
                        container->hole.thread_length);
                }
    return mesh;
}
} // namespace zima::document
