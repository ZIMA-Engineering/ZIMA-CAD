#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/kernel/occt_kernel.hpp>
namespace zima::workspace {
struct MechGearDraft {
    document::HistoryContainer parent,blank,cut,pattern;
    document::GearSections sections;
};
[[nodiscard]] document::HistoryContainer create_mech_gear();
[[nodiscard]] MechGearDraft resolve_mech_gear_draft(document::HistoryContainer,
    const kernel::ViewerReferenceGeometry&,document::HistoryContainer blank={},
    document::HistoryContainer cut={},document::HistoryContainer pattern={});
[[nodiscard]] std::vector<kernel::ViewerEdge> mech_gear_preview_edges(const MechGearDraft&);
[[nodiscard]] document::PartDocument prepare_mech_gear(const document::PartDocument&,
    document::HistoryContainer,const kernel::ViewerReferenceGeometry&);
[[nodiscard]] bool refresh_mech_gears(document::PartDocument&,const kernel::ViewerReferenceGeometry&,
    const document::HistoryReferenceViews&);
[[nodiscard]] bool commit_mech_gear(Workspace&,const kernel::OcctKernel&,
    const std::string&,document::HistoryContainer,
    const std::array<std::string,3>& child_names={"Gear blank","Tooth space","Pattern"});
}
