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
WeldEdgeInput weld_edge_input(const assembly::AssemblyDocument&,const assembly::WeldFace&,const kernel::ViewerEdge&);
bool weld_edge_matches(const WeldEdgeInput&,const assembly::WeldRoute&,const assembly::WeldDefinition&,unsigned row);
// Resolve the exact guide once when the pair of selected faces changes.
assembly::WeldRoute weld_guide(const assembly::AssemblyDocument&,const assembly::WeldDefinition&);
// Walk the exact faces of the same two occurrences, starting with the selected pair.
assembly::WeldDefinition weld_perimeter(const assembly::AssemblyDocument&,const assembly::WeldDefinition&);
bool weld_both_sides(const assembly::WeldRoute&);
double weld_path_length(const assembly::WeldRoute&);
kernel::Vec3 weld_end(const assembly::WeldRoute&);
// Only confirmation and regeneration construct a solid.
void calculate_weld(const assembly::AssemblyDocument& input,assembly::Weld& pending);
std::vector<assembly::WeldPatch> weld_contact_patches(const assembly::AssemblyDocument&,const assembly::Weld&);
void regenerate_welds(assembly::AssemblyDocument&);
std::vector<assembly::WeldContacts> weld_contacts(const assembly::Weld&);
std::vector<kernel::ViewerEdge> weld_preview(const assembly::Weld&);
}
