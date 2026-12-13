#pragma once
#include <zima/document/mech_spline.hpp>
#include <string_view>

namespace zima::document {
enum class SplineFamily { Straight, Fine, Involute };
[[nodiscard]] SplineFamily spline_family(std::string_view catalogue);
[[nodiscard]] bool custom_spline(std::string_view catalogue);
struct SplineCatalogRow {
    std::string id;
    unsigned teeth{};
    double minor_diameter{},major_diameter{},tooth_width{},root_radius_max{},relief_diameter_min{};
    double hub_minor{},hub_major{},hub_root{},module{},beta_degrees{};
    [[nodiscard]] double support(bool internal)const{return internal?hub_minor:major_diameter;}
    [[nodiscard]] double root_limit(bool internal)const{return internal?hub_root:root_radius_max;}
};
struct SplineCatalog {
    std::string id,standard;
    std::vector<SplineCatalogRow> rows;
    std::vector<SplineCatalogRow> retired_rows; // Only for existing document keys.
};
[[nodiscard]] const std::vector<SplineCatalog>& spline_catalogues();
[[nodiscard]] const SplineCatalogRow& spline_size(std::string_view catalogue,std::string_view row);
void select_spline_size(MechSplineParameters&);
}
