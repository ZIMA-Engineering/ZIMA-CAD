#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/physical_properties.hpp>
#include <charconv>
namespace zima::assembly {
// A nested calculated scene retains immutable child bodies, including deposits.
// Qualify the deposit packet by density so the mass inspector can integrate it
// even when the source Assembly is closed. The authored data lives on Weld.
inline std::string weld_output_key(const Weld& weld) {
    char buffer[64];
    const auto end=std::to_chars(buffer,buffer+sizeof(buffer),weld.definition.density_kg_m3).ptr;
    return "weld:"+std::string(buffer,end)+":"+weld.id;
}
inline std::optional<double> weld_output_density(std::string_view key) {
    if(!key.starts_with("weld:"))return {};
    key.remove_prefix(5);
    double density{};
    const auto [end,error]=std::from_chars(key.data(),key.data()+key.size(),density);
    if(error!=std::errc{}||end==key.data()+key.size()||*end!=':'||!std::isfinite(density)||density<=0)return {};
    return density*1e-9;
}
// Reuse the supported heterogeneous-source mass snapshot when some of
// the Part's volume is reference geometry. A later cut invalidates it.
inline void capture_part_mass(PartOccurrence& item,const document::PartDocument& part) {
    const auto& data=item.calculated_source.scene_independent_data();
    item.density_kg_mm3=document::material_density_kg_mm3(part);
    item.nested_mass_kg.reset();
    item.mass_volume_mm3=std::abs(data.volume);
    if(part.body_history.has_material_overrides()) {
        item.nested_mass_kg=document::part_result_mass_kg(part,data);
        item.density_kg_mm3.reset();
    } else if(const auto volume=document::material_volume_override(part,data)) {
        item.nested_mass_kg=document::part_mass_kg(part,*volume,item.density_kg_mm3);
        item.density_kg_mm3.reset();
    }
}
inline std::optional<double> occurrence_mass_kg(const PartOccurrence& item) {
    if (is_skeleton(item)) return 0;
    const auto& data=item.calculated_source.scene_independent_data();
    if(!data.physical_properties_current)return {};
    const double volume=std::abs(data.volume);
    if(item.density_kg_mm3)return volume * *item.density_kg_mm3;
    // A changed heterogeneous subassembly needs a new mass snapshot. Do not
    // pretend a volume fraction is an exact mass fraction after a cut.
    if(item.nested_mass_kg && std::abs(volume-item.mass_volume_mm3)<=1e-8*std::max(1.0,volume))return item.nested_mass_kg;
    if(volume==0)return 0;
    return {};
}
inline std::map<std::string,double> physical_values(const AssemblyDocument& doc) {
    double volume=0,area=0,mass=0;bool known=true,geometry_measures_known=true;
    const auto suppressed=doc.effectively_suppressed_occurrences();
    for(const auto& item:doc.components) {
        if(is_skeleton(item)||suppressed.contains(item.occurrence_id))continue;
        const auto& data=item.calculated_source.scene_independent_data();
        geometry_measures_known=geometry_measures_known&&data.physical_properties_current;
        volume+=std::abs(data.volume);area+=std::abs(data.surface_area);
        if(const auto value=occurrence_mass_kg(item))mass+=*value;else known=false;
    }
    for(const auto& weld:doc.welds) {
        if(weld.suppressed)continue;
        if(weld.definition.is_spot()||weld.interface_only)continue;
        if(!weld.solid){geometry_measures_known=false;continue;}
        const auto& data=weld.solid->scene_independent_data();
        geometry_measures_known=geometry_measures_known&&data.physical_properties_current;
        volume+=std::abs(data.volume);area+=std::abs(data.surface_area);
        if(weld.definition.density_kg_m3>0)mass+=weld.mass_kg();else known=false;
    }
    auto result=zima::document::physical_values_from_totals(doc,volume,area,
        known?std::optional<double>{mass}:std::nullopt);
    if(!geometry_measures_known){result.erase("model.volume");result.erase("model.area");result.erase("model.mass");}
    return result;
}
inline void capture_nested_mass(PartOccurrence& item,const AssemblyDocument& source) {
    const auto values=physical_values(source);item.density_kg_mm3.reset();item.nested_mass_kg.reset();
    if(values.contains("model.mass"))item.nested_mass_kg=values.at("model.mass")*zima::document::mass_unit_kg(source.document_units.at("Mass"));
    item.mass_volume_mm3=std::abs(item.calculated_source.scene_independent_data().volume);
}
} // namespace zima::assembly
