#include <zima/document/physical_properties.hpp>
#include <zima/document/weldment_source.hpp>

namespace zima::document {
std::optional<double> machined_body_mass_kg(const PartDocument& doc,const std::string& id,
                                             const kernel::BodyResult& output) {
    const auto volume=std::abs(output.volume);
    double remaining=volume, mass=0.;
    const auto* body=doc.body_history.find(id);
    if(body)for(std::size_t i=0;i<body->cursor;++i) {
        const auto* feature=doc.find_container(body->entries.at(i).id);
        if(!feature||feature->suppressed||feature->combine_mode==CombineMode::Subtract)continue;
        const auto& stock=feature->imported_step.weldment;
        if(!stock)continue;
        if(stock->result_key.empty()||stock->result_key!=output.source_fingerprint)return {};
        for(const auto& region:stock->regions) {
            if(region.volume<=0.)continue;
            const auto rho=material_density_from_fields(region.material.properties,region.material.units);
            if(!rho)return {};
            remaining-=region.volume;
            mass+=region.volume * *rho;
        }
    }
    const auto tolerance=1.e-8*std::max(1.,volume);
    if(remaining < -tolerance)return {};
    if(remaining>tolerance) {
        const auto rho=body_density_kg_mm3(doc,id);
        if(!rho)return {};
        mass+=remaining * *rho;
    }
    return mass;
}
}
