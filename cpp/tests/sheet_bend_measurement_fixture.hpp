#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/metadata.hpp>

namespace zima::test {
inline document::PartDocument sheet_bend_measurement_fixture() {
    auto part=document::PartDocument::create_default();
    static_cast<void>(part.body_history.create_body("Measured sheet bend"));
    document::set_sheet_metal_defaults(part,{3.,.5,{}});
    auto feature=document::PartDocument::create_sketch_container();
    feature.feature_kind=document::FeatureKind::Bend;
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
    document::initialize_bend_start_profile(sketch,40.);
    feature.bend.sketch_id=sketch.id;feature.bend.radius=4.;
    feature.bend.radius_follows_thickness=false;feature.bend.angle_degrees=90.;
    part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
    part.history.push_back(feature);part.sketches.push_back(sketch);
    part.resolve_constructions();return part;
}
}
