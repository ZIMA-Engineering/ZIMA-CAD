// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include <optional>

namespace zima::document {
struct UserParameterData;
// Optional output of the existing metadata scan. No geometry or evaluated
// Family packets are loaded. The source remains authoritative at activation.
struct CatalogueMetadata {
    std::string document_id, family_table, relations;
    std::map<std::string,std::string> units;
};
[[nodiscard]] UserParameterData read_catalogue_parameters(
    const std::filesystem::path&, CatalogueMetadata&);

struct CatalogueInput {
    std::string name;
    bool angle{};
    std::vector<double> choices;
    std::optional<double> minimum, maximum, increment, origin;
    bool minimum_exclusive{}, maximum_exclusive{};
    // A guarded direct dimension override can default to its Family value.
    std::string default_dimension;
};
// Presentation hints only. Full validation always uses the normal Relations
// evaluation including guards, dependencies and the selected Family row.
[[nodiscard]] std::vector<CatalogueInput> catalogue_inputs(const std::string& source,
    const std::map<std::string,std::string>& row = {});
}
