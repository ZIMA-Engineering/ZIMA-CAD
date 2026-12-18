#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/document/part_document.hpp>
#include <zima/viewer/picking.hpp>
#include <functional>
#include <set>

class QComboBox;
class QTableWidget;
class QCheckBox;
namespace zima::ui {class UnitDoubleSpinBox;}
namespace zima::app {
class FlexibilityDefinitionDialog final : public ui::PropertiesSubWindow {
public:
    enum class Input {None,FixedPoint,MovingPoint,BendPlane,Region};
    document::BodyFlexibilityDefinition pending;
    std::function<void()> changed;
    std::function<void(bool)> try_requested;
    std::function<bool(const viewer::ViewerCandidate&)> reference_available;
    FlexibilityDefinitionDialog(document::PartDocument,document::BodyFlexibilityDefinition,
        std::function<void(document::BodyFlexibilityDefinition)>,QWidget*);
    [[nodiscard]] Input active_input() const{return input_;}
    [[nodiscard]] bool accepts(const viewer::ViewerCandidate&) const;
    void set_reference(const viewer::ViewerCandidate&);
    void end_input();
    void set_preview_active(bool);
    void set_preview_available(bool);
    void show_leaf_travel(double length);
    void refresh_references(){refresh();}
    [[nodiscard]] std::vector<viewer::ViewerCandidate> inspected() const;
protected:
    bool submit() override;
private:
    document::PartDocument source_;
    std::function<void(document::BodyFlexibilityDefinition)> commit_;
    QComboBox *body_{},*kind_{};
    QTableWidget *attachments_{},*regions_{};
    QCheckBox *lower_enabled_{},*upper_enabled_{};
    QPushButton* try_{};
    ui::UnitDoubleSpinBox *lower_{},*upper_{};
    Input input_{Input::None};int region_row_{};
    std::set<int> inspected_attachments_,inspected_regions_;
    void refresh();
    void arm(Input,int row=0);
    void notify();
    QString reference_label(const std::string&,const std::string&) const;
};
}
