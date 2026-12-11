#pragma once
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace zima::document::v_pulley_geometry {
// Native lengths are millimetres. These are the nominal single-belt groove
// dimensions from Optibelt table 14, not the separate banded-belt convention.
enum class Profile { SPZ, SPA, SPB, SPC };
struct CatalogueRow {
    double datum_width, height_above_datum, spacing, edge_distance, depth;
    double minimum_datum_diameter, angle_transition_diameter;
};
inline constexpr std::array<CatalogueRow,4> catalogue{{
    {8.5,2,12,8,11,63,80},{11,2.8,15,10,14,90,118},
    {14,3.5,19,12.5,18,140,190},{19,4.8,25.5,17,24,224,315}}};
struct Parameters {
    Profile profile{Profile::SPA};
    double datum_diameter{100},bore_diameter{20};
    unsigned grooves{2};
    bool operator==(const Parameters&)const=default;
};
struct Dimensions {
    double datum_radius,outer_radius,root_radius,bore_radius,width;
    double angle_degrees,opening_width,root_width;
    bool meets_catalogue_minimum{};
};
inline const CatalogueRow& catalogue_row(Profile profile) {
    const auto index=static_cast<unsigned>(profile);
    if(index>=catalogue.size())throw std::invalid_argument("Invalid V-pulley profile");
    return catalogue[index];
}
inline Dimensions dimensions(const Parameters& p) {
    const auto& row=catalogue_row(p.profile);
    if(!std::isfinite(p.datum_diameter)||!std::isfinite(p.bore_diameter)||
            p.datum_diameter<=0||p.bore_diameter<0||p.grooves==0||p.grooves>1000)
        throw std::invalid_argument("Invalid V-pulley parameters");
    Dimensions d{};d.datum_radius=p.datum_diameter/2;
    d.outer_radius=d.datum_radius+row.height_above_datum;
    d.root_radius=d.outer_radius-row.depth;d.bore_radius=p.bore_diameter/2;
    d.width=(p.grooves-1)*row.spacing+2*row.edge_distance;
    d.angle_degrees=p.datum_diameter<=row.angle_transition_diameter?34:38;
    const double slope=std::tan(d.angle_degrees*std::numbers::pi/360);
    d.opening_width=row.datum_width+2*row.height_above_datum*slope;
    d.root_width=row.datum_width-2*(row.depth-row.height_above_datum)*slope;
    d.meets_catalogue_minimum=p.datum_diameter>=row.minimum_datum_diameter;
    // Catalogue advice is independent of valid geometry. Preserve uncommon
    // positive geometries; reject only a degenerate wall or overlapping grooves.
    constexpr double tolerance=1e-9;
    if(d.root_radius-d.bore_radius<=tolerance||d.root_width<=tolerance||
            row.spacing-d.opening_width<=tolerance||2*row.edge_distance-d.opening_width<=tolerance)
        throw std::invalid_argument("V-pulley grooves leave no valid material");
    return d;
}
struct MeridianPoint {
    std::string role;
    double radius{},axial{};
};
// A closed meridian in local (radius, axial) coordinates. Last-to-first closes
// the bore/axis. Stable roles are authored before calculation, never extracted
// from OCCT faces or viewer triangles. The local rotation axis is +Z.
inline std::vector<MeridianPoint> meridian(const Parameters& p, double first_groove_axial = 0) {
    const auto d=dimensions(p);const auto& row=catalogue_row(p.profile);
    std::vector<MeridianPoint> result;result.reserve(4*p.grooves+4);
    const double start=first_groove_axial-row.edge_distance;
    result.push_back({"start:bore",d.bore_radius,start});
    result.push_back({"start:rim",d.outer_radius,start});
    for(unsigned i=0;i<p.grooves;++i) {
        const auto role="groove:"+std::to_string(i)+":";
        const double centre=first_groove_axial+i*row.spacing;
        result.push_back({role+"entry",d.outer_radius,centre-d.opening_width/2});
        result.push_back({role+"root-entry",d.root_radius,centre-d.root_width/2});
        result.push_back({role+"root-exit",d.root_radius,centre+d.root_width/2});
        result.push_back({role+"exit",d.outer_radius,centre+d.opening_width/2});
    }
    result.push_back({"end:rim",d.outer_radius,start+d.width});
    result.push_back({"end:bore",d.bore_radius,start+d.width});
    return result;
}
// Pappus' theorem for each removed trapezoidal groove, evaluated in long double
// to avoid needless cancellation. Actual kernel mass remains the material oracle.
inline double nominal_volume(const Parameters& p) {
    const auto d=dimensions(p);const auto& row=catalogue_row(p.profile);
    const long double outer=d.outer_radius,bore=d.bore_radius,depth=row.depth;
    const long double opening=d.opening_width,floor=d.root_width;
    const long double area=(opening+floor)*depth/2;
    const long double centroid_depth=depth*(opening+2*floor)/(3*(opening+floor));
    const long double pi=std::numbers::pi_v<long double>;
    return static_cast<double>(pi*(outer-bore)*(outer+bore)*d.width-
        p.grooves*2*pi*area*(outer-centroid_depth));
}
}
