#pragma once
#include <zima/assembly/spatial_motion.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/document/mech_v_pulley.hpp>
#include <zima/document/document_session.hpp>

namespace zima::test {
struct PitchFixture {
    using Kind=assembly::MechanismPitchTransmissionKind;
    document::PartDocument first=document::PartDocument::create_default(),second=document::PartDocument::create_default();
    assembly::AssemblyDocument doc=assembly::AssemblyDocument::create_default();
    explicit PitchFixture(Kind kind,bool reverse=false,bool internal=false) {
        using namespace assembly;
        const bool chain=kind==Kind::RollerChain;
        const bool gears=kind==Kind::ParallelGears||chain;
        PlanarMechanismDefinition m;m.name="Wheels";m.kinematics=MechanismKinematics::Spatial;
        MechanismCoupling coupling;coupling.value=123.; // Deliberately stale. Never use as a fallback.
        auto& pitch=coupling.pitch_transmission.emplace();pitch.kind=kind;
        for(int i=0;i<2;++i) {
            auto& part=i?second:first;
            part.name=i?"Output":"Input";
            (void)part.body_history.create_body(part.name);
            auto feature=gears?document::PartDocument::create_feature_container("gear-blank"):document::create_mech_v_pulley();
            if(gears) {
                feature.feature_kind=document::FeatureKind::MechGear;
                feature.mech_gear.teeth=i?(internal?60:40):20;
                if(i&&internal)feature.mech_gear.kind=document::gear_geometry::Kind::Internal;
                feature.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
                feature.feature.sides[0].length=10;
                if(chain) {
                    feature.mech_gear.kind=document::gear_geometry::Kind::Sprocket;
                    feature.feature.sides[0].length=3;
                    feature.feature.sides[1]=feature.feature.sides[0];
                }
            }else {
                feature.mech_v_pulley.datum_diameter=i?200:100;
                feature.mech_v_pulley.grooves=2;
            }
            feature.name=part.name;
            part.history.push_back(feature);part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
            auto wheel=AssemblyDocument::create_part_occurrence(part.name,part.document_id,{},{});
            wheel.placement.x=i?(gears&&!chain?(internal?40:60):300):0;
            auto bearing=AssemblyDocument::create_part_occurrence("Bearing "+part.name,part.document_id,{},{});
            bearing.placement=wheel.placement;bearing.grounded=true;
            if(reverse&&i)bearing.placement.rotation_x=180;
            m.components.push_back({bearing.occurrence_id,true,false});
            m.components.push_back({wheel.occurrence_id,false,false});
            doc.components.push_back(bearing);doc.components.push_back(wheel);
            const auto axis=[](const auto& c) {
                return MateReference{MateReferenceKind::Axis,InstancePath{{c.occurrence_id}},c.source_document_id+":origin","origin:axis:z"};
            };
            MechanismJoint j;j.name=part.name;j.kind=MechanismJointKind::Revolute;
            j.references=MechanismReferencePair{axis(wheel),axis(bearing)};
            if(i)std::swap(j.references->first,j.references->second);
            m.joints.push_back(j);(i?coupling.second_joint:coupling.first_joint)=j.id;
            (i?pitch.second:pitch.first)=MechanismPitchSupport{part.document_id,kernel::EdgeReference{feature.id,gears?std::string(document::gear_pitch_centerline_key):
                "centerline:from:v-pulley:groove:1",InstancePath{{wheel.occurrence_id}}.encoded()}};
        }
        m.driven_joint_id=m.joints.front().id;m.couplings={coupling};doc.mechanisms={m};doc.synchronize_history();
    }
};
}
