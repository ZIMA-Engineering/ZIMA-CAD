#pragma once
#include "profile_solid_fixture.hpp"

namespace zima::test {
// Two feet, 22 mm bridge and a one-sided 42 mm overhang.
inline document::PartDocument print_bracket(){
    auto doc=document::PartDocument::create_default();
    doc.name="ZC Print 01";
    auto block=rectangular_feature(doc,{112,26,52});
    auto cut=[&](double first,double last){
        auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_rectangle(first,-14,last,14));
        auto f=document::PartDocument::create_extrusion_container(sketch.id);
        sketch.owner_container_id=f.id;
        doc.sketches.push_back(std::move(sketch));
        f.extrusion.extent_mode=document::ProfileExtentMode::TwoSides;
        f.extrusion.length_reverse=28;
        f.extrusion.length_forward=14;
        f.combine_mode=document::CombineMode::Subtract;
        return f;
    };
    doc.history={block,cut(-32,-10),cut(14,58)};
    document::BodyHistoryGraph graph;
    static_cast<void>(graph.create_body("Bracket"));
    for(const auto& f:doc.history)graph.insert({document::PartHistoryKind::Feature,f.id});
    graph.activate({});
    doc.set_body_history(graph);
    return doc;
}
}
