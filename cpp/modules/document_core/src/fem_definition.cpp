#include <zima/document/fem_definition.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <set>
#include <algorithm>

namespace zima::document {
void require_resolved_fem_conditions(const FemDefinition& definition) {
    for(const auto& condition:definition.conditions)
        if(fem_condition_applies_to_analysis(condition.kind,definition.analysis,fem_thermal_expansion(definition))&&
                (!condition.calculation_error.empty()||(condition.cylindrical_region&&!condition.cylindrical_region->reference_valid)))
            throw std::invalid_argument("Repair unresolved FEM conditions before calculation.");
}
void refresh_fem_distances(FemDefinition& value) {
    for(auto& condition:value.conditions)if(condition.distance) {
        auto& distance=*condition.distance;std::array<kernel::Vec3,2> positions;bool valid=true;
        for(unsigned i=0;i<2;++i) {
            const auto point=std::ranges::find(value.conditions,distance.point_ids[i],&FemCondition::id);
            if(point==value.conditions.end()||point->kind!=FemConditionKind::MeasurementPoint||!point->placement.reference_valid) {valid=false;break;}
            const auto& p=point->placement;positions[i]={p.x,p.y,p.z};
        }
        if(valid)distance.positions=positions;
        distance.reference_valid=valid;
    }
}
void validate_fem_definition(const FemDefinition& value) {
    std::set<std::string> ids;
    for(const auto& condition:value.conditions) {
        validate_fem_condition(condition,value.reference_scope);
        if(!ids.insert(condition.id).second)
            throw std::invalid_argument("Invalid FEM condition definition.");
        if(condition.distance)for(const auto& id:condition.distance->point_ids) {
            const auto point=std::ranges::find(value.conditions,id,&FemCondition::id);
            if(point!=value.conditions.end()&&point->kind!=FemConditionKind::MeasurementPoint)
                throw std::invalid_argument("Select measurement points from the same FEM Body.");
        }
    }
    if(value.source_id.empty())
        throw std::invalid_argument("FEM requires a source Body or Boolean result.");
    if(value.analysis!=FemAnalysisKind::LinearElasticStatic&&!fem_thermal_analysis(value.analysis))
        throw std::invalid_argument("Unsupported FEM analysis type.");
    if((fem_thermal_analysis(value.analysis)&&!value.thermal)||
        (value.thermal&&(!std::isfinite(value.thermal->ambient_C)||value.thermal->ambient_C< -273.15||
            !std::isfinite(value.thermal->convection_W_m2K)||value.thermal->convection_W_m2K<=0)))
        throw std::invalid_argument("Set a valid ambient temperature and a positive heat transfer coefficient.");
    const auto& mesh=value.mesh;
    if(!std::isfinite(mesh.minimum_size_mm)||!std::isfinite(mesh.maximum_size_mm)||
            mesh.minimum_size_mm<=0||mesh.maximum_size_mm<mesh.minimum_size_mm||
            mesh.elements_through_thickness==0||
            (mesh.order!=FemElementOrder::Linear&&mesh.order!=FemElementOrder::Quadratic))
        throw std::invalid_argument("Invalid FEM volume mesh controls.");
}

void to_json(nlohmann::json& json,const FemDefinition& value) {
    if(value.reference_scope!=FemReferenceScope::Part)
        throw std::invalid_argument("Invalid FEM condition geometry reference.");
    validate_fem_definition(value);
    json={{"source",value.source_id},{"analysis",value.analysis==FemAnalysisKind::ThermalMechanical?"thermal-mechanical-static":
        value.analysis==FemAnalysisKind::SteadyStateThermal?"steady-state-thermal":"linear-elastic-static"},
        {"mesh",{{"minimum_size_mm",value.mesh.minimum_size_mm},
            {"maximum_size_mm",value.mesh.maximum_size_mm},
            {"elements_through_thickness",value.mesh.elements_through_thickness},
            {"order",static_cast<int>(value.mesh.order)}}}};
    if(!value.conditions.empty())json["conditions"]=value.conditions;
    if(value.thermal)json["thermal"]={{"ambient_C",value.thermal->ambient_C},
        {"convection_W_m2K",value.thermal->convection_W_m2K}};
    if(value.thermal&&value.thermal->expansion)json["thermal"]["expansion"]=true;
}

void from_json(const nlohmann::json& json,FemDefinition& value) {
    FemDefinition next;
    next.source_id=json.at("source").get<std::string>();
    const auto analysis=json.at("analysis").get<std::string>();
    if(analysis!="linear-elastic-static"&&analysis!="steady-state-thermal"&&analysis!="thermal-mechanical-static")
        throw std::invalid_argument("Unsupported FEM analysis type.");
    next.analysis=analysis=="thermal-mechanical-static"?FemAnalysisKind::ThermalMechanical:
        analysis=="steady-state-thermal"?FemAnalysisKind::SteadyStateThermal:FemAnalysisKind::LinearElasticStatic;
    if(json.contains("thermal")) {
        const auto& thermal=json.at("thermal");
        next.thermal=FemThermalSettings{thermal.at("ambient_C"),thermal.at("convection_W_m2K")};
        next.thermal->expansion=thermal.value("expansion",false);
    }
    const auto& mesh=json.at("mesh");
    next.mesh.minimum_size_mm=mesh.at("minimum_size_mm").get<double>();
    next.mesh.maximum_size_mm=mesh.at("maximum_size_mm").get<double>();
    const auto& layers=mesh.at("elements_through_thickness");
    // Reject negative/fractional/overflowed integers before narrowing; JSON's
    // numeric conversion otherwise silently wraps or truncates these values.
    if(!layers.is_number_integer()||layers.get<double>()<1||
            layers.get<double>()>std::numeric_limits<unsigned>::max())
        throw std::invalid_argument("Invalid FEM volume mesh controls.");
    next.mesh.elements_through_thickness=layers.get<unsigned>();
    const auto& order=mesh.at("order");
    if(!order.is_number_integer()||(order!=1&&order!=2))
        throw std::invalid_argument("Invalid FEM volume mesh controls.");
    next.mesh.order=static_cast<FemElementOrder>(order.get<int>());
    if(json.contains("conditions"))next.conditions=json.at("conditions").get<std::vector<FemCondition>>();
    validate_fem_definition(next);
    refresh_fem_distances(next);
    value=std::move(next);
}
} // namespace zima::document
