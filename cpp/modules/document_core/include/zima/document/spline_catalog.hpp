#pragma once
#include <zima/document/mech_spline.hpp>
#include <string_view>

namespace zima::document {
struct SplineCatalogRow {
    std::string id;
    unsigned teeth{};
    double minor_diameter{},major_diameter{},tooth_width{},root_radius_max{},relief_diameter_min{};
};
struct SplineCatalog {
    std::string id,standard;
    std::vector<SplineCatalogRow> rows;
};
[[nodiscard]] const std::vector<SplineCatalog>& spline_catalogues();
[[nodiscard]] const SplineCatalogRow& spline_size(std::string_view catalogue,std::string_view row);
void select_spline_size(MechSplineParameters&);
}
