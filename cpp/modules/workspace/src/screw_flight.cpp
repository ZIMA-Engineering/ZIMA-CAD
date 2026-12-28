#include <zima/workspace/screw_flight.hpp>
#include <zima/document/metadata.hpp>
#include <charconv>
#include <format>
#include <numbers>

namespace zima::workspace {
namespace {
using Flight=kernel::ScrewFlight;
using Field=std::pair<const char*,double Flight::*>;
constexpr Field fields[]{
    {"FLIGHT_BORE_MM",&Flight::bore},{"FLIGHT_OD_MM",&Flight::diameter},
    {"FLIGHT_PITCH_MM",&Flight::pitch},{"FLIGHT_SHEET_MM",&Flight::thickness},
    {"FLIGHT_SWEEP_DEG",&Flight::sweep},{"FLIGHT_GAP_DEG",&Flight::gap},
    {"FLIGHT_KERF_MM",&Flight::kerf},{"FLIGHT_BORE_DELTA_MM",&Flight::bore_correction},
    {"FLIGHT_OD_DELTA_MM",&Flight::diameter_correction}};
}

Flight flight_inputs(const document::PartDocument& part) {
    Flight p;
    p.thickness=document::sheet_metal_defaults(part).thickness_mm.value_or(p.thickness);
    const auto& params=part.user_parameters;
    if(!params.contains("FLIGHT_CUT"))return p;
    for(const auto& [key,field]:fields)if(auto it=params.find(key);it!=params.end()) {
        double x{};
        const auto& s=it->second;
        const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),x);
        if(error==std::errc{}&&end==s.data()+s.size()&&std::isfinite(x))p.*field=x;
    }
    const auto& mode=params.at("FLIGHT_CUT");
    p.cut=mode=="SLIT"?Flight::Cut::Slit:mode=="ANGLE"?Flight::Cut::Angle:Flight::Cut::Automatic;
    p.left=params.contains("FLIGHT_HAND")&&params.at("FLIGHT_HAND")=="LH";
    return p;
}

void generate_flight(document::PartDocument& part,const Flight& p,bool flat,const std::string& name) {
    const auto b=kernel::develop_flight(p);
    if(!part.history.empty()||part.body_history.active_body_id().empty())
        throw std::invalid_argument("Invalid screw flight dimensions or cut.");
    auto defaults=document::sheet_metal_defaults(part);
    defaults.thickness_mm=p.thickness;
    document::set_sheet_metal_defaults(part,defaults);
    const auto parameter=[&](std::string key,std::string value) {
        if(!part.user_parameters.contains(key))part.user_parameter_order.push_back(key);
        part.user_parameters[key]=part.user_parameter_values[key][""]=value;
    };
    for(const auto& [key,field]:fields)parameter(key,std::format("{}",p.*field));
    parameter("FLIGHT_HAND",p.left?"LH":"RH");
    parameter("FLIGHT_CUT",p.cut==Flight::Cut::Slit?"SLIT":p.cut==Flight::Cut::Angle?"ANGLE":"AUTO");
    auto feature=flat?document::PartDocument::create_sketch_container():
        document::PartDocument::create_imported_step_container("ScrewFlight.brep",{},name);
    feature.name=name;
    if(flat) {
        feature.feature_kind=document::FeatureKind::Flat;
        auto sketch=sketcher::Sketch::create_default();
        sketch.owner_container_id=feature.id;
        feature.flat.sketch_id=sketch.id;
        feature.flat.thickness=p.thickness;
        const double ix=b.inside*std::cos(b.inner_half_angle),iy=b.inside*std::sin(b.inner_half_angle);
        const double ox=b.outside*std::cos(b.outer_half_angle),oy=b.outside*std::sin(b.outer_half_angle);
        (void)sketch.add_arc(0,0,ox,oy,ox,-oy);
        (void)sketch.add_segment(ox,-oy,ix,-iy);
        (void)sketch.add_arc(0,0,ix,-iy,ix,iy,false,1e-6,true);
        (void)sketch.add_segment(ix,iy,ox,oy);
        part.sketches.push_back(std::move(sketch));
    } else {
        const auto frozen=kernel::form_flight(p);
        feature.imported_step.frozen_brep=frozen.brep;
        feature.imported_step.topology=frozen.topology;
    }
    part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
    part.history.push_back(std::move(feature));
    part.resolve_constructions({});
}

std::string flight_dxf(const Flight& p) {
    const auto b=kernel::develop_flight(p);
    std::string out="0\nSECTION\n2\nHEADER\n9\n$INSUNITS\n70\n4\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n";
    for(double r:{b.inside,b.outside}) {
        out+=std::format("0\n{}\n8\n0\n10\n0\n20\n0\n40\n{}\n",b.slit?"CIRCLE":"ARC",r);
        if(!b.slit)out+=std::format("50\n{}\n51\n{}\n",b.gap_degrees/2,360-b.gap_degrees/2);
    }
    const auto line=[&](double angle,const char* layer) {
        const auto c=std::cos(angle),s=std::sin(angle);
        out+=std::format("0\nLINE\n8\n{}\n10\n{}\n20\n{}\n11\n{}\n21\n{}\n",
            layer,b.inside*c,b.inside*s,b.outside*c,b.outside*s);
    };
    if(b.slit)line(0,"SLIT");
    else {line(b.inner_half_angle,"0");line(-b.inner_half_angle,"0");}
    return out+"0\nENDSEC\n0\nEOF\n";
}
}
