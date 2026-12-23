#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <stdexcept>

namespace zima::workspace {
struct WeldCalculationError : std::invalid_argument { using std::invalid_argument::invalid_argument; };
// A picked edge disambiguates support faces during entry only.
struct WeldEdgeInput {
    kernel::Vec3 start,end;
    std::vector<assembly::WeldFace> faces;
};
WeldEdgeInput weld_edge_input(const assembly::PartOccurrence&,const kernel::ViewerEdge&);
bool weld_edge_matches(const WeldEdgeInput&,const assembly::WeldRoute&,const assembly::WeldDefinition&,unsigned row);
// Resolve the exact guide once when the pair of selected faces changes.
assembly::WeldRoute weld_guide(const assembly::AssemblyDocument&,const assembly::WeldDefinition&);
// Only confirmation and regeneration construct a solid.
void calculate_weld(const assembly::AssemblyDocument& input,assembly::Weld& pending);
void regenerate_welds(assembly::AssemblyDocument&);
std::vector<assembly::WeldContacts> weld_contacts(const assembly::Weld&);
std::vector<kernel::ViewerEdge> weld_preview(const assembly::Weld&);
}
