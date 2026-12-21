#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/thread_catalog.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::document {
struct CentreHoleSize {
    double angle, pilot, mouth, depth;
    int thread{};
    double thread_length{};
    double cone_depth()const {
        return (mouth-pilot)/(2*std::tan(angle*std::numbers::pi/360.));
    }
};
// ISO 6411, Annex A, type A specifies d and D. The blind pilot depth
// is an editable shop default. The 90 degree and threaded rows are shop
// presets. The single cone does not reproduce the DIN 332-2 relief.
inline constexpr CentreHoleSize centre_holes[]{
    {60,1,2.12,3},{60,1.25,2.65,3.8},{60,1.6,3.35,4.8},{60,2,4.25,6},
    {60,2.5,5.3,7.5},{60,3.15,6.7,9.5},{60,4,8.5,12},{60,5,10.6,15},
    {60,6.3,13.2,19},{60,8,17,24},{60,10,21.2,30},
    {90,2,4,6},{90,2.5,5,7.5},{90,3.15,6.3,9.5},{90,4,8,12},{90,5,10,15},{90,6.3,12.6,19},
    {60,2.5,5.3,12,3,9},{60,3.3,6.7,14,4,10},{60,4.2,8.1,17,5,12.5},
    {60,5,9.6,21,6,16},{60,6.8,12.2,25,8,19},{60,8.5,14.9,30,10,22},
    {60,10.2,18.1,37,12,28},{60,14,23,45,16,36},{60,17.5,28.4,53,20,42}
};
inline void set_centre_hole(HistoryContainer& item,const CentreHoleSize& size) {
    auto& t=item.thread;
    t.enabled=size.thread!=0;
    t.custom_profile_diameter=t.enabled;
    t.nominal_diameter=size.pilot;
    t.end_condition_forward=EndCondition::Length;
    t.length_end_condition=EndCondition::Length;
    if(t.enabled) {
        const auto& catalog=thread_catalog("metric");
        auto match=std::ranges::find(catalog,"M"+std::to_string(size.thread),&ThreadCatalogSize::designation);
        if(match==catalog.end())throw std::invalid_argument("The requested thread designation is not in this catalog.");
        select_opening_thread_size(item,ThreadStandard::Metric,*match);
        t.profile_diameter=size.pilot;
        t.length_forward=size.thread_length;
    }
    t.bore_length=size.depth;
    t.chamfer_enabled=true;
    t.chamfer_angle_degrees=size.angle;
    t.chamfer_depth=size.cone_depth();
    item.hole.drill_point_enabled=true;
    item.hole.drill_point_angle_degrees=118;
}
}
