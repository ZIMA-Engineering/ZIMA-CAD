#include <zima/document/spline_catalog.hpp>
#include "spline_profile.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <set>

namespace zima::document {
std::string_view bundled_spline_catalog();

SplineFamily spline_family(std::string_view id) {
    if(id=="fine"||id=="fine-involute"||id=="custom-fine"||id=="custom-fine-involute")return SplineFamily::Fine;
    if(id=="involute"||id=="involute-major"||id=="custom-involute"||id=="custom-involute-major")return SplineFamily::Involute;
    return SplineFamily::Straight;
}
bool custom_spline(std::string_view id) {
    return id.empty()||id=="custom-fine"||id=="custom-fine-involute"||
        id=="custom-involute"||id=="custom-involute-major";
}

namespace {
void apply_row(MechSplineParameters& p,const SplineCatalogRow& row) {
    p.teeth=row.teeth;
    p.minor_diameter=p.internal?row.hub_minor:row.minor_diameter;
    p.major_diameter=p.internal?row.hub_major:row.major_diameter;
    p.tooth_width=row.tooth_width;
}
SplineCatalogRow read_row(const nlohmann::json& entry,const std::string& id) {
    using namespace spline_profile;
    SplineCatalogRow row;
    row.id=entry.at("id");row.teeth=entry.at("teeth");
    if(spline_family(id)==SplineFamily::Involute) {
        const double d=entry.at("diameter"),m=entry.at("module");
        const double shift=(d-m*row.teeth-1.1*m)/2;
        row.module=m;
        row.major_diameter=id=="involute-major"?d:d-.2*m;
        row.minor_diameter=d-2.2*m;
        row.hub_minor=d-2*m;row.hub_major=d;
        row.tooth_width=pi*m/2+2*shift*std::tan(pressure);
        row.root_radius_max=row.hub_root=.15*m;
        return row;
    }
    row.minor_diameter=entry.at("minor_diameter");row.major_diameter=entry.at("major_diameter");
    row.root_radius_max=entry.at("root_radius_max");
    if(spline_family(id)==SplineFamily::Fine) {
        row.hub_minor=entry.at("hub_minor");row.hub_major=entry.at("hub_major");
        row.hub_root=entry.at("hub_root");row.beta_degrees=entry.at("beta_degrees");
        const double diameter=entry.at("diameter"),shift=entry.at("shift");
        if(id=="fine-involute") {
            row.module=fine_module;
            row.tooth_width=pi*fine_module/2+2*shift*std::tan(fine_pressure);
        } else row.tooth_width=pi*diameter/(2*row.teeth);
        for(bool internal:{false,true}) {
            MechSplineParameters p;p.catalogue=id;p.internal=internal;apply_row(p,row);
            auto& radius=internal?row.hub_root:row.root_radius_max;
            radius=Flank(p,row.beta_degrees*pi/180).fine_radius(radius);
        }
        return row;
    }
    row.tooth_width=entry.at("tooth_width");row.relief_diameter_min=entry.at("relief_diameter_min");
    row.hub_minor=row.minor_diameter;row.hub_major=row.major_diameter;row.hub_root=row.root_radius_max;
    MechSplineParameters p;apply_row(p,row);p.root_radius=row.root_radius_max;
    validate_mech_spline(p);
    if(!std::isfinite(row.relief_diameter_min)||row.relief_diameter_min<=0||row.relief_diameter_min>row.minor_diameter)
        throw std::runtime_error("Invalid spline catalogue row");
    return row;
}
}

const std::vector<SplineCatalog>& spline_catalogues() {
    static const auto all=[] {
        const auto root=nlohmann::json::parse(bundled_spline_catalog());
        if(root.at("schema")!=1)throw std::runtime_error("Invalid spline catalogue schema");
        std::vector<SplineCatalog> result;
        for(const auto& value:root.at("catalogues")) {
            const auto append=[&](const std::string& id) {
                SplineCatalog c;c.id=id;c.standard=value.at("standard");
                std::set<std::string> ids;
                for(const auto& entry:value.at("rows")) {
                    auto row=read_row(entry,id);
                    if(!ids.insert(row.id).second)throw std::runtime_error("Invalid spline catalogue row");
                    c.rows.push_back(std::move(row));
                }
                // Preserve previously saved tools. Only corrected sizes are
                // offered for creation, even when the support is unchanged.
                const auto retain=[&](const char* key,unsigned z,double minor,double major,double width,double r,double relief) {
                    c.retired_rows.push_back({key,z,minor,major,width,r,relief,minor,major,r});
                };
                if(id=="medium") {
                    retain("8x62x72x2",8,62,72,2,.5,57.8);
                    retain("10x72x82x2",10,72,82,2,.5,67.4);
                    retain("10x82x92x2",10,82,92,2,.5,77.1);
                } else if(id=="heavy") {
                    retain("10x32x42x4",10,32,42,4,.3,5);
                    retain("10x36x45x4",10,36,45,4,.3,5);
                    retain("10x42x52x4",10,42,52,4,.3,6);
                }
                result.push_back(std::move(c));
            };
            append(value.at("id"));
            if(value.at("id")=="involute")append("involute-major");
        }
        return result;
    }();return all;
}
const SplineCatalogRow& spline_size(std::string_view catalogue,std::string_view row) {
    for(const auto& c:spline_catalogues())if(c.id==catalogue) {
        for(const auto& value:c.rows)if(value.id==row)return value;
        for(const auto& value:c.retired_rows)if(value.id==row)return value;
    }
    throw std::invalid_argument("Spline catalogue size is unavailable");
}
void select_spline_size(MechSplineParameters& p) {
    if(custom_spline(p.catalogue)){
        // A custom fine involute keeps the source row's hub flank angle.
        if(p.catalogue!="custom-fine-involute")p.row.clear();
        return;
    }
    const auto& row=spline_size(p.catalogue,p.row);
    apply_row(p,row);
    if(spline_family(p.catalogue)!=SplineFamily::Straight)p.root_radius=row.root_limit(p.internal);
    if(p.root_radius>row.root_limit(p.internal))
        throw std::invalid_argument("Spline root radius exceeds the selected catalogue limit");
    validate_mech_spline(p);
}
}
