#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <stdexcept>

namespace zima::workspace {
struct WeldCalculationError : std::invalid_argument { using std::invalid_argument::invalid_argument; };
// Resolve the exact guide once when the pair of selected faces changes.
assembly::WeldRoute weld_guide(const assembly::AssemblyDocument&,const assembly::WeldDefinition&);
// Only confirmation and regeneration construct a solid.
void calculate_weld(const assembly::AssemblyDocument& input,assembly::Weld& pending);
void regenerate_welds(assembly::AssemblyDocument&);
std::vector<assembly::WeldContacts> weld_contacts(const assembly::Weld&);
std::vector<kernel::ViewerEdge> weld_preview(const assembly::Weld&);
}
