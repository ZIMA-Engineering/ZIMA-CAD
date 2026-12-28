#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/kernel/occt_kernel.hpp>
namespace zima::workspace {
// Settle a private FORM placement from its already calculated input boundary.
// Does not calculate material or change the session or another feature.
[[nodiscard]] bool resolve_sheet_form_draft(const document::DocumentSession&,
    document::HistoryContainer&);
// Refresh only private, angle-driven copies at their own input boundaries.
void refresh_sheet_form_angles(const kernel::OcctKernel&,document::PartDocument&,
    const kernel::ViewerReferenceGeometry&,const document::HistoryReferenceViews&);
[[nodiscard]] bool commit_sheet_form(Workspace&,const kernel::OcctKernel&,
    const std::string& document,document::HistoryContainer);
[[nodiscard]] bool set_sheet_form_dimension(Workspace&,const kernel::OcctKernel&,
    const std::string& document,const std::string& feature,const std::string& dimension,double value);
}
