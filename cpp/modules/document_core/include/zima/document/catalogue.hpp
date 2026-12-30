// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include <map>
#include <memory>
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
    int decimals{3};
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
    bool has_choices{}; // Includes menus enabled by a different branch.
};
struct CatalogueState {
    std::vector<CatalogueInput> inputs;
    // A missing value denotes a target that needs data outside the metadata
    // snapshot (e.g. geometry). Never reuse a previous result for that target.
    std::map<std::string,std::optional<std::string>> outputs;
    bool requirements_met{true};
};
struct RelationProgramData;
class CatalogueProgram {
public:
    explicit CatalogueProgram(const std::string& source);
    [[nodiscard]] CatalogueState preview(const std::map<std::string,std::string>& parameters,
        const std::map<std::string,std::string>& row = {}, int decimals = 3, bool radians = false) const;
private:
    std::shared_ptr<const RelationProgramData> program_;
};
// Presentation hints only. Full validation always uses the normal Relations
// evaluation including guards, dependencies and the selected Family row.
[[nodiscard]] std::vector<CatalogueInput> catalogue_inputs(const std::string& source,
    const std::map<std::string,std::string>& row = {});
}
