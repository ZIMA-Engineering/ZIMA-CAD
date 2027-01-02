#include "fem_assembly_calculation.hpp"
#include <algorithm>
#include <zima/document/physical_properties.hpp>
#include <zima/document/weldment_source.hpp>
#include <zima/kernel/inertia.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <sstream>

namespace zima::app {
namespace {
gp_Trsf stock_frame(const document::Placement& p) {
    const auto r=kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z});
    gp_Trsf t;t.SetValues(r[0],r[1],r[2],p.x,r[3],r[4],r[5],p.y,r[6],r[7],r[8],p.z);
    return t;
}
std::string placed_stock(const std::string& data,const gp_Trsf& frame,double* area=nullptr) {
    TopoDS_Shape shape;
    BRep_Builder builder;
    std::istringstream input(data);
    BRepTools::Read(shape,input,builder);
    if(shape.IsNull())throw std::invalid_argument("Invalid inserted stock definition.");
    shape.Move(TopLoc_Location(frame));
    if(area) {
        GProp_GProps properties;BRepGProp::SurfaceProperties(shape,properties,1.e-10);
        *area=properties.Mass();
    }
    std::ostringstream stream;
    BRepTools::Write(shape,stream,false,false,TopTools_FormatVersion_CURRENT);
    return stream.str();
}
}
StockFemInput stock_fem_input(const document::PartDocument& doc,const kernel::BodyResult& source,
                              const document::FemDefinition& definition) try {
    StockFemInput result;
    const auto* body=doc.body_history.find(definition.source_id);
    if(!body)return result;
    double occupied=0.;
    auto& domains=result.mesh;
    for(std::size_t i=0;i<body->cursor;++i) {
        const auto* feature=doc.find_container(body->entries.at(i).id);
        if(!feature||feature->suppressed||feature->combine_mode==document::CombineMode::Subtract)continue;
        const auto& stock=feature->imported_step.weldment;
        if(!stock)continue;
        if(stock->result_key.empty()||stock->result_key!=source.source_fingerprint)
            throw std::invalid_argument("FEM requires a valid calculated solid. Regenerate the source first.");
        const auto transform=stock_frame(body->scope.placement)*stock_frame(feature->placement);
        std::map<std::string,std::size_t> indices;
        for(const auto& region:stock->regions)if(region.volume>0.) {
            occupied+=region.volume;
            indices.emplace(region.key,result.materials.size());
            result.materials.push_back(region.material);
            domains.stock_regions.push_back(placed_stock(region.trimmed.empty()?region.brep:region.trimmed,transform));
        }
        for(const auto& joint:stock->joints) {
            if(!indices.contains(joint.first)||!indices.contains(joint.second))continue;
            const std::array supports{indices.at(joint.first),indices.at(joint.second)};
            for(const auto& spot:joint.spots) {
                const auto p=gp_Pnt(spot[0],spot[1],spot[2]).Transformed(transform);
                const auto n=gp_Vec(spot[3],spot[4],spot[5]).Transformed(transform);
                domains.spot_interfaces.push_back({supports,{{p.X(),p.Y(),p.Z()},{n.X(),n.Y(),n.Z()},spot[6]}});
            }
            if(!joint.deposit.empty()) {
                // A machined deposit bonds only on its surviving common faces
                // with its two original supports. Never join the adjacent walls.
                if(indices.contains(joint.deposit))for(auto support:supports)
                    domains.bonded_bodies.push_back({support,indices.at(joint.deposit)});
            } else for(const auto& [side,data]:joint.patches) {
                assembly::WeldPatch patch;patch.side=side;
                patch.brep=placed_stock(data,transform,&patch.area);
                domains.spot_interfaces.push_back({supports,{},std::move(patch)});
            }
        }
    }
    if(result.materials.empty())return result;
    if(document::fem_thermal_analysis(definition.analysis))
        throw std::invalid_argument("Only static FEM is available for inserted stock.");
    if(!source.physical_properties_current) {
        GProp_GProps properties;
        BRepGProp::VolumeProperties(kernel::read_calculated_body_shape(source),properties,1.e-10);
        occupied-=std::abs(properties.Mass());
    } else occupied-=std::abs(source.volume);
    if(occupied < -1.e-7*std::max(1.,std::abs(source.volume))) {
        result.materials.push_back(document::body_material(doc,definition.source_id));
        domains.stock_regions.emplace_back();
    }
    for(const auto& cond:definition.conditions)
        for(std::size_t i=0;i<result.materials.size();++i)domains.condition_bodies[cond.id].push_back(i);
    return result;
} catch(const Standard_Failure&){throw std::invalid_argument("Invalid inserted stock definition.");}

FemAssemblyMeshDefinition fem_assembly_mesh_definition(const assembly::FemStudy& study,
        const workspace::AssemblyFemSources& sources) {
    assembly::validate_fem_study(study);
    const auto index=[&](const assembly::FemSourceSelection& source) {
        const auto found=std::ranges::find(sources.bodies,source,&workspace::AssemblyFemSourceBody::source);
        if(found==sources.bodies.end())
            throw std::invalid_argument("The Assembly FEM source is unavailable. Check its occurrence and Body selection.");
        return static_cast<std::size_t>(found-sources.bodies.begin());
    };
    FemAssemblyMeshDefinition result;
    for(const auto& bond:study.connections)result.bonded_bodies.push_back({index(bond.first),index(bond.second)});
    if(study.welds.size()!=sources.welds.size())throw std::invalid_argument("Invalid FEM weld selection or elastic properties.");
    auto deposit=sources.bodies.size();
    for(std::size_t i=0;i<sources.welds.size();++i) {
        const auto& weld=sources.welds[i];
        if(weld.selection!=study.welds[i]||
           (weld.definition.is_spot()?(!weld.spots||(weld.spots->empty()&&weld.patches.empty())):weld.segments.empty()&&weld.patches.empty()))
            throw std::invalid_argument("Invalid FEM weld selection or elastic properties.");
        if(weld.definition.is_spot()) {
            for(const auto& patch:weld.patches)result.spot_interfaces.push_back({weld.supports,{},patch});
            for(const auto& disc:*weld.spots)result.spot_interfaces.push_back({weld.supports,disc});
            continue;
        }
        for(const auto& patch:weld.patches) {
            const auto pair=weld.interface_only?weld.supports:std::array{weld.supports.at(patch.side),deposit};
            result.spot_interfaces.push_back({pair,{},patch});
        }
        if(weld.interface_only)continue;
        for(const auto& segment:weld.segments)for(unsigned side=0;side<2;++side)
            result.weld_interfaces.push_back({deposit,weld.supports[side],segment[side]});
        ++deposit;
    }
    for(const auto& condition:study.conditions)if(!condition.targets.empty()) {
        auto& bodies=result.condition_bodies[condition.definition.id];
        for(const auto& target:condition.targets)bodies.push_back(index(target));
    }
    return result;
}
std::vector<FemElasticMaterial> fem_assembly_element_materials(
        const workspace::AssemblyFemSources& sources,std::span<const std::size_t> element_bodies) {
    std::vector<FemElasticMaterial> bodies,result;
    for(const auto& body:sources.bodies)bodies.push_back(fem_elastic_material(body.material));
    for(const auto& weld:sources.welds)if(!weld.selection.spot&&!weld.interface_only)bodies.push_back({weld.selection.young_MPa,weld.selection.poisson});
    result.reserve(element_bodies.size());
    for(const auto body:element_bodies) {
        if(body>=bodies.size())throw std::invalid_argument("The FEM generator returned an invalid mesh.");
        result.push_back(bodies[body]);
    }
    return result;
}
}
