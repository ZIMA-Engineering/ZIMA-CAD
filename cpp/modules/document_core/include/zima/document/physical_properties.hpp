#pragma once
#include <zima/document/part_document.hpp>
#include <zima/kernel/figure_display.hpp>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <optional>
#include <set>
#include <stdexcept>

namespace zima::document {
inline double length_unit_mm(const std::string& unit) {
    if(unit=="mm")return 1; if(unit=="cm")return 10;
    if(unit=="m")return 1000; if(unit=="in")return 25.4;
    throw std::invalid_argument("Unsupported length unit: "+unit);
}
inline double mass_unit_kg(const std::string& unit) {
    if(unit=="kg")return 1; if(unit=="g")return .001;
    if(unit=="t")return 1000; if(unit=="lb")return .45359237;
    throw std::invalid_argument("Unsupported mass unit: "+unit);
}
template<class Document> void validate_physical_units(const Document& doc) {
    static_cast<void>(length_unit_mm(doc.document_units.at("Length")));
    static_cast<void>(mass_unit_kg(doc.document_units.at("Mass")));
}
inline std::optional<double> material_density_from_fields(const auto& properties,const auto& units) {
    const auto density=properties.find("MASS_DENSITY");
    const auto unit=units.find("MASS_DENSITY");
    if(density==properties.end() || unit==units.end())return {};
    std::size_t count{};double value{};
    try {value=std::stod(density->second,&count);} catch(const std::exception&) {return {};}
    if(count!=density->second.size() || !std::isfinite(value) || value<=0)return {};
    const auto& u=unit->second;
    if(u=="kg/mm^3")return value;
    if(u=="kg/m^3")return value*1e-9;
    if(u=="g/cm^3")return value*1e-6;
    if(u=="lb/in^3")return value*.45359237/std::pow(25.4,3);
    return {};
}
template<class Document> std::optional<double> material_density_kg_mm3(const Document& doc) {
    return material_density_from_fields(doc.physical_parameters,doc.physical_parameter_units);
}
inline std::optional<double> body_density_kg_mm3(const PartDocument& doc,const std::string& id) {
    if(const auto* local=doc.body_history.material_override(id))
        return material_density_from_fields(local->properties,local->units);
    return material_density_kg_mm3(doc);
}
inline MaterialData body_material(const PartDocument& doc,const std::string& id) {
    if(const auto* local=doc.body_history.material_override(id))return *local;
    return {doc.physical_parameters,doc.physical_parameter_units,doc.material_parameter_descriptions};
}
template<class Document> std::map<std::string,double> physical_values_from_totals(
    const Document& doc,double volume_mm3,double area_mm2,std::optional<double> mass_kg,
    std::optional<double> density={}) {
    const double length=length_unit_mm(doc.document_units.at("Length"));
    const double mass=mass_unit_kg(doc.document_units.at("Mass"));
    std::map<std::string,double> result{{"model.volume",volume_mm3/std::pow(length,3)},
        {"model.area",area_mm2/(length*length)}};
    if(mass_kg)result["model.mass"]=*mass_kg/mass;
    if(density)result["material.density"]=*density*std::pow(length,3)/mass;
    return result;
}
// The original source name is retained even when a temporary STEP was
// used for transfer. Only the imported Body is a design reference. A
// separately authored Body in the same Part still contributes material.
inline bool non_material_reference(const HistoryContainer& item) {
    if (item.feature_kind!=FeatureKind::ImportedStep || item.suppressed) return false;
    const auto& path=item.imported_step.source_path;
    if(path.starts_with(kernel::figure::glbPrefix))return true;
    const auto ends=[&](std::string_view suffix) {
        return path.size()>=suffix.size() && std::equal(suffix.begin(),suffix.end(),
            path.end()-suffix.size(),[](char a,unsigned char b){return a==std::tolower(b);});
    };
    return ends(".blend") || ends(".ifc");
}

inline std::set<std::string> non_material_reference_bodies(const PartDocument& doc) {
    std::set<std::string> excluded;
    for(const auto& item:doc.history)if(non_material_reference(item)) {
        if(const auto* body=doc.body_owner_for_object(item.id))
            excluded.insert(body->scope.id);
    }
    return excluded;
}

// Return no override for an ordinary Part. Sum actual contributing Bodies
// rather than subtracting a large reference from a small manufactured Part.
inline std::optional<double> material_volume_override(const PartDocument& doc,
        const kernel::BodyResult& result) {
    const auto excluded=non_material_reference_bodies(doc);
    if(excluded.empty())return {};
    double total=0;
    for(const auto& id:result.kernel_compound_bodies) {
        if(excluded.contains(id))continue;
        const auto it=result.body_outputs.find(id);
        if(it==result.body_outputs.end()||!it->second->physical_properties_current)return {};
        total+=std::abs(it->second->volume);
    }
    return total;
}

// A rig can carry an explicit payload even when its display mesh has no solid.
[[nodiscard]] double figure_mass_kg(const PartDocument& doc);
inline std::optional<double> part_mass_kg(const PartDocument& doc,double material_volume,
                                           std::optional<double> density) {
    if(material_volume!=0 && !density)return {};
    return material_volume*density.value_or(0.) + figure_mass_kg(doc);
}
[[nodiscard]] std::optional<double> machined_body_mass_kg(const PartDocument&,const std::string&,const kernel::BodyResult&);
inline bool has_inserted_stock(const PartDocument& doc) {
    return std::ranges::any_of(doc.history,[](const auto& h){return h.imported_step.weldment&&!h.suppressed;});
}
inline std::optional<double> part_result_mass_kg(const PartDocument& doc,const kernel::BodyResult& result) {
    if(!result.physical_properties_current)return {};
    const bool stock=has_inserted_stock(doc);
    if(!stock&&!doc.body_history.has_material_overrides())
        return part_mass_kg(doc,material_volume_override(doc,result).value_or(std::abs(result.volume)),
                            material_density_kg_mm3(doc));
    const auto excluded=non_material_reference_bodies(doc);
    double mass=figure_mass_kg(doc),volume=0.;
    for(const auto& id:result.kernel_compound_bodies) {
        const auto it=result.body_outputs.find(id);
        if(it==result.body_outputs.end()||!it->second->physical_properties_current)return {};
        const double v=std::abs(it->second->volume);
        volume+=v;
        if(v==0||excluded.contains(id))continue;
        if(stock) {
            const auto body_mass=machined_body_mass_kg(doc,id,it->second.get());
            if(!body_mass)return {};
            mass+=*body_mass;
            continue;
        }
        const auto rho=body_density_kg_mm3(doc,id);
        if(!rho)return {};
        mass+=v * *rho;
    }
    // Never use a pre-cut mass for an Assembly-owned result with no valid partition.
    if(std::abs(volume-std::abs(result.volume))>1.e-8*std::max(1.,volume))return {};
    return mass;
}

inline std::map<std::string,double> physical_values(const PartDocument& doc,
    const std::vector<zima::kernel::BodyResult>& boundaries) {
    const double volume=boundaries.empty()?0:std::abs(boundaries.back().volume);
    const double area=boundaries.empty()?0:std::abs(boundaries.back().surface_area);
    const auto density=material_density_kg_mm3(doc);
    if((boundaries.empty() && !doc.history.empty()) || (!boundaries.empty()&&!boundaries.back().physical_properties_current)) {
        auto result=physical_values_from_totals(doc,0,0,std::nullopt,density);
        result.erase("model.volume");result.erase("model.area");return result;
    }
    const auto mass=boundaries.empty()?part_mass_kg(doc,0,density):part_result_mass_kg(doc,boundaries.back());
    return physical_values_from_totals(doc,volume,area,mass,density);
}
} // namespace zima::document
