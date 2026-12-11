#include <zima/document/mech_v_pulley.hpp>
#include <zima/document/part_document.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>

namespace zima::document {
namespace {
using namespace v_pulley_geometry;
constexpr double pi=std::numbers::pi;
auto frame_of(const HistoryContainer& feature) {
    const auto& p=feature.placement;
    return kernel::annotation_frame({p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z});
}
}
void validate_mech_v_pulley(const MechVPulleyParameters& p) {
    static_cast<void>(catalogue_row(p.profile));
    // Structural validation permits a failed geometric definition to be stored
    // through the shared second-OK lifecycle, without inventing valid material.
    if(!std::isfinite(p.datum_diameter)||!std::isfinite(p.bore_diameter)||
            p.datum_diameter<=0||p.bore_diameter<0||p.grooves<1||p.grooves>1000)
        throw std::invalid_argument("Invalid V-pulley parameters");
    if(!p.section.empty())static_cast<void>(sketcher::Sketch::from_serialized(p.section));
}
nlohmann::json serialize_mech_v_pulley(const MechVPulleyParameters& p) {
    validate_mech_v_pulley(p);
    return {{"version",1},{"profile",static_cast<int>(p.profile)},
        {"datum_diameter",p.datum_diameter},{"bore_diameter",p.bore_diameter},
        {"grooves",p.grooves},{"section",p.section}};
}
MechVPulleyParameters load_mech_v_pulley(const nlohmann::json& j) {
    if(j.at("version")!=1)throw std::invalid_argument("Unsupported V-pulley definition version");
    MechVPulleyParameters p;p.profile=static_cast<Profile>(j.at("profile").get<int>());
    j.at("datum_diameter").get_to(p.datum_diameter);j.at("bore_diameter").get_to(p.bore_diameter);
    const auto count=j.at("grooves").get<std::int64_t>();
    if(count<1||count>1000)throw std::invalid_argument("Invalid V-pulley parameters");
    p.grooves=static_cast<unsigned>(count);j.at("section").get_to(p.section);
    validate_mech_v_pulley(p);return p;
}
HistoryContainer create_mech_v_pulley() {
    auto feature=PartDocument::create_sketch_container();
    feature.feature_kind=FeatureKind::MechVPulley;
    feature.combine_mode=CombineMode::Add;feature.name="V-belt pulley";
    return feature;
}
double v_pulley_first_groove_axial(const MechVPulleyParameters& p) {
    if(!p.section.empty()) {
        const auto section=sketcher::Sketch::from_serialized(p.section);
        const auto start=std::ranges::find(section.points,section.id+":start:bore",&sketcher::SketchPoint::id);
        if(start!=section.points.end()&&start->y==0)
            return catalogue_row(p.profile).edge_distance;
    }
    return 0;
}
HistoryContainer resolve_mech_v_pulley_draft(HistoryContainer feature,
        const kernel::ViewerReferenceGeometry& references) {
    if(feature.feature_kind!=FeatureKind::MechVPulley)
        throw std::invalid_argument("This container is not a V-pulley");
    validate_mech_v_pulley(feature.mech_v_pulley);
    const auto points=meridian(feature.mech_v_pulley,v_pulley_first_groove_axial(feature.mech_v_pulley));
    auto placement=feature.placement;
    if(!resolve_placement(placement,references))
        throw std::invalid_argument("V-pulley placement references are unavailable");
    feature.placement=placement;
    const auto frame=frame_of(feature);
    auto sketch=sketcher::Sketch::create_default();
    sketch.id=feature.id+":pulley-section";sketch.owner_container_id=feature.id;
    sketch.plane_auto=false;sketch.resolved_origin=frame.origin;
    sketch.resolved_x_axis=frame.axes[0];sketch.resolved_y_axis=frame.axes[2];
    sketch.resolved_normal=kernel::dimension_scale(frame.axes[1],-1);
    for(const auto& point:points)
        sketch.points.push_back({sketch.id+":"+point.role,point.radius,point.axial});
    for(std::size_t i=0;i<points.size();++i)
        sketch.segments.push_back({sketch.id+":edge:"+points[i].role,
            sketch.points[i].id,sketch.points[(i+1)%points.size()].id});
    const auto first=sketch.id+":axis-first",last=sketch.id+":axis-last";
    sketch.points.push_back({first,0,points.front().axial-1,false,true});
    sketch.points.push_back({last,0,points.back().axial+1,false,true});
    sketch.segments.push_back({sketch.id+":axis",first,last,true,true});
    sketch.validate();feature.mech_v_pulley.section=sketch.serialized();return feature;
}
std::vector<kernel::ViewerEdge> mech_v_pulley_preview_edges(const HistoryContainer& feature) {
    const auto points=meridian(feature.mech_v_pulley,v_pulley_first_groove_axial(feature.mech_v_pulley));const auto frame=frame_of(feature);
    std::vector<kernel::ViewerEdge> edges;edges.reserve(points.size()+4);
    for(const auto& point:points) {
        if(point.radius==0)continue;
        kernel::ViewerEdge edge;edge.reference={feature.id,"preview:pulley:"+point.role,{}};
        for(unsigned i=0;i<=96;++i) {
            const double a=2*pi*i/96;
            edge.points.push_back(frame.world({point.radius*std::cos(a),point.radius*std::sin(a),point.axial}));
        }
        edges.push_back(std::move(edge));
    }
    for(unsigned i=0;i<4;++i) {
        kernel::ViewerEdge edge;edge.reference={feature.id,"preview:pulley:meridian:"+std::to_string(i),{}};
        const double a=pi*i/2;
        for(const auto& point:points)
            edge.points.push_back(frame.world({point.radius*std::cos(a),point.radius*std::sin(a),point.axial}));
        edge.points.push_back(edge.points.front());edges.push_back(std::move(edge));
    }
    return edges;
}
kernel::ViewerMesh v_pulley_pitch_centerlines(const HistoryContainer& feature,std::optional<unsigned> groove) {
    kernel::ViewerMesh mesh;
    if(feature.suppressed||feature.feature_kind!=FeatureKind::MechVPulley)return mesh;
    const auto& p=feature.mech_v_pulley;const auto d=dimensions(p);
    if(groove&&*groove>=p.grooves)return mesh;
    const auto& row=catalogue_row(p.profile);const auto frame=frame_of(feature);
    const double first=v_pulley_first_groove_axial(p);
    for(unsigned i=groove.value_or(0),last=groove?*groove+1:p.grooves;i<last;++i) {
        const double z=first+i*row.spacing;
        kernel::ViewerEdge edge;edge.reference={feature.id,"centerline:from:v-pulley:groove:"+std::to_string(i),{}};
        edge.display_owner_id=feature.id;edge.construction=true;edge.overlay=true;edge.dash_dot=true;
        edge.measured_length=2*pi*d.datum_radius;
        edge.exact_spline=sketcher::circular_curve_geometry({},d.datum_radius,0,2*pi);
        for(auto& pole:edge.exact_spline->poles)pole=frame.world({pole.x,pole.y,z});
        for(unsigned sample=0;sample<192;++sample) {
            const double a=2*pi*sample/192;
            edge.points.push_back(frame.world({d.datum_radius*std::cos(a),d.datum_radius*std::sin(a),z}));
        }
        edge.points.push_back(edge.points.front());mesh.original_references.edges.push_back(edge);
        mesh.edges.push_back(std::move(edge));
    }
    kernel::ViewerAxis axis;axis.reference={feature.id,"centerline:from:v-pulley:rotation-axis",{}};
    axis.point=frame.world({0,0,first-row.edge_distance+d.width/2});axis.direction=frame.axes[2];axis.display_length=d.width+2;
    mesh.axes.push_back(axis);mesh.original_references.axes.push_back(std::move(axis));return mesh;
}
}
