#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/mechanism_part_sources.hpp>
#include <zima/assembly/gear_alignment.hpp>
#include <zima/viewer/picking.hpp>
class QTableWidget;
class QToolButton;
namespace zima::viewer { class MeshView; }
namespace zima::app {
class GearAlignmentDialog final : public ui::PropertiesSubWindow {
public:
    GearAlignmentDialog(workspace::Workspace&,viewer::MeshView&,QWidget*);
    void pick(viewer::ViewerCandidate);
    void end_input();
    bool moved() const { return moved_; }
private:
    struct Selection {
        viewer::ViewerCandidate face;
        std::string occurrence;
        QString label;
        assembly::ToothFlank flank;
    };
    workspace::Workspace& live_;
    viewer::MeshView& view_;
    workspace::MechanismPartSources parts_;
    std::string owner_,prefix_;
    std::function<bool()> current_;
    QTableWidget* table_{};
    QLabel* status_{};
    std::array<QToolButton*,2> eyes_{};
    std::array<std::optional<Selection>,2> selected_;
    int active_{};
    bool moved_{};
    void refresh();
    std::string occurrence(const viewer::ViewerCandidate&) const;
    bool submit() override;
};
}
