#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <nlohmann/json.hpp>

namespace zima::assembly::detail {
[[nodiscard]] nlohmann::json mechanisms_json(const std::vector<PlanarMechanismDefinition>&);
[[nodiscard]] std::vector<PlanarMechanismDefinition> mechanisms_from_json(const nlohmann::json&,int source_version);
}
