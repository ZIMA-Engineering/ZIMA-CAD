#pragma once
#include <zima/workspace/workspace.hpp>

namespace zima::workspace {
struct AssemblyFemEdit {
    std::string document_id,study_id;
    std::uint64_t generation{};
    std::shared_ptr<const int> runtime_identity;
    std::optional<assembly::FemStudy> initial;
};
[[nodiscard]] AssemblyFemEdit prepare_assembly_fem_edit(const Workspace&,
    const std::string& document_id,const std::string& study_id = {});
// Drafts are private. Only changed OK commits one metadata transaction;
// preparing, cancelling or unchanged OK neither calculates nor creates Undo.
[[nodiscard]] bool commit_assembly_fem(Workspace&,const AssemblyFemEdit&,assembly::FemStudy);
[[nodiscard]] bool remove_assembly_fem(Workspace&,const AssemblyFemEdit&);
[[nodiscard]] bool commit_assembly_fem_condition(Workspace&,const AssemblyFemEdit&,assembly::FemStudyCondition);
[[nodiscard]] bool erase_assembly_fem_condition(Workspace&,const AssemblyFemEdit&,const std::string& condition_id);
}
