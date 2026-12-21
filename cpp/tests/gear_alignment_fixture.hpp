#pragma once
#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/assembly/native_pitch_reference.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/kernel/occt_kernel.hpp>
namespace zima::test::alignment {
using Kind=document::gear_geometry::Kind;
inline document::PartDocument make_gear(unsigned teeth,double helix=0,Kind kind=Kind::External) {
    auto part=document::PartDocument::create_default();
    const auto body_id=part.body_history.create_body("Gear");
    auto gear=workspace::create_mech_gear();
    gear.mech_gear.teeth=teeth;
    gear.mech_gear.kind=kind;
    gear.mech_gear.helix_degrees=helix;
    gear.feature.sides[0].operation=gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
    gear.feature.sides[0].length=gear.feature.sides[1].length=5;
    return workspace::prepare_mech_gear(part,std::move(gear),{});
}
}
