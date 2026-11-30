#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/document/engineering_metadata.hpp>
namespace zima::workspace {
struct RelationData {
    std::string relations;
    std::map<std::string,std::string> parameters;
    std::map<std::string,double> model_values;
    int decimal_places{};
};
[[nodiscard]] RelationData model_relations(const Workspace&,const std::string&);
[[nodiscard]] bool set_model_relations(Workspace&,const std::string&,std::string);
[[nodiscard]] document::MaterialData material_data(const Workspace&,const std::string&);
[[nodiscard]] bool set_material_data(Workspace&,const std::string&,document::MaterialData);
[[nodiscard]] document::FamilyTable family_table(const Workspace&,const std::string&);
// Prepare a private Family draft. Only the selected Unbend presence is changed;
// history order, downstream operations and the current document remain untouched.
[[nodiscard]] document::FamilyTable prepare_unbend_family_table(
    const Workspace&,const std::string& document,const std::string& unbend,std::string name);
[[nodiscard]] bool set_family_table(Workspace&,const std::string&,document::FamilyTable);
}
