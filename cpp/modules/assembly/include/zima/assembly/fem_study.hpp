#pragma once
#include <zima/document/fem_definition.hpp>
#include <zima/kernel/stable_id.hpp>

namespace zima::assembly {

// Paths are relative to the owning Assembly and use InstancePath::encoded().
// The source document identity prevents replacing an occurrence from silently
// transferring its analysis to another Part. An empty Body ID selects the Part.
struct FemSourceSelection {
    std::string instance_path;
    std::string source_document_id;
    std::string body_id;
    bool operator==(const FemSourceSelection&) const = default;
};

// A bonded connection is explicit. Both endpoints name individual resulting
// material Bodies, even when the study selected their complete Part occurrence.
// Only their common material interface transfers load; placement is not a bond.
struct FemBondedConnection {
    std::string id{kernel::make_stable_id()};
    std::string name;
    FemSourceSelection first,second;
    bool operator==(const FemBondedConnection&) const = default;
};

struct FemStudyCondition {
    document::FemCondition definition;
    // Explicit Body ownership also disambiguates a placed point or projected
    // region on touching, mechanically independent Bodies. Distance records
    // refer to measurement-point identities and therefore have no targets.
    std::vector<FemSourceSelection> targets;
    bool operator==(const FemStudyCondition&) const = default;
};

// Assembly-local stable weld identity and material snapshot. Geometry is
// always taken from the current calculated deposit in the owning Assembly.
struct FemWeldSelection {
    std::string weld_id,material;
    double young_MPa{},poisson{};
    bool spot{}; // Direct sheet contact has no filler or elastic snapshot.
    bool operator==(const FemWeldSelection&) const = default;
};

struct FemStudy {
    std::string id{kernel::make_stable_id()};
    std::string name;
    std::vector<FemSourceSelection> sources;
    document::FemMeshControls mesh;
    std::vector<FemStudyCondition> conditions;
    std::vector<FemBondedConnection> connections;
    std::vector<FemWeldSelection> welds;
    bool operator==(const FemStudy&) const = default;
};

// Reuse the common linear-static solver/condition contract for the explicitly
// calculated aggregate. This is a transient adapter, not a persisted Part link.
[[nodiscard]] document::FemDefinition fem_calculation_definition(const FemStudy&);
void validate_fem_study(const FemStudy&);
void validate_fem_studies(const std::vector<FemStudy>&);
void to_json(nlohmann::json&,const FemStudy&);
void from_json(const nlohmann::json&,FemStudy&);

} // namespace zima::assembly
