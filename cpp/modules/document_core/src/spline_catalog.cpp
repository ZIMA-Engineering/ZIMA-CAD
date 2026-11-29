#include <zima/document/spline_catalog.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zima::document {
std::string_view bundled_spline_catalog();
const std::vector<SplineCatalog>& spline_catalogues() {
    static const auto all=[] {
        const auto root=nlohmann::json::parse(bundled_spline_catalog());
        if(root.at("schema")!=1)throw std::runtime_error("Invalid spline catalogue schema");
        std::vector<SplineCatalog> result;
        for(const auto& value:root.at("catalogues")) {
            SplineCatalog c;c.id=value.at("id");c.standard=value.at("standard");
            for(const auto& entry:value.at("rows")) {
                SplineCatalogRow row;
#define READ(field) entry.at(#field).get_to(row.field)
                READ(id);READ(teeth);READ(minor_diameter);READ(major_diameter);READ(tooth_width);
                READ(root_radius_max);READ(relief_diameter_min);
#undef READ
                MechSplineParameters p;p.teeth=row.teeth;p.minor_diameter=row.minor_diameter;
                p.major_diameter=row.major_diameter;p.tooth_width=row.tooth_width;
                p.root_radius=row.root_radius_max;
                validate_mech_spline(p);
                if(!std::isfinite(row.relief_diameter_min)||row.relief_diameter_min<=0||row.relief_diameter_min>row.minor_diameter||
                    std::ranges::any_of(c.rows,[&](const auto& old){return old.id==row.id;}))
                    throw std::runtime_error("Invalid spline catalogue row");
                c.rows.push_back(std::move(row));
            }
            result.push_back(std::move(c));
        }
        return result;
    }();return all;
}
const SplineCatalogRow& spline_size(std::string_view catalogue,std::string_view row) {
    for(const auto& c:spline_catalogues())if(c.id==catalogue)
        for(const auto& value:c.rows)if(value.id==row)return value;
    throw std::invalid_argument("Spline catalogue size is unavailable");
}
void select_spline_size(MechSplineParameters& p) {
    if(p.catalogue.empty()){p.row.clear();return;}
    const auto& row=spline_size(p.catalogue,p.row);
    p.teeth=row.teeth;p.minor_diameter=row.minor_diameter;p.major_diameter=row.major_diameter;p.tooth_width=row.tooth_width;
    if(p.root_radius>row.root_radius_max)
        throw std::invalid_argument("Spline root radius exceeds the selected catalogue limit");
    validate_mech_spline(p);
}
}
