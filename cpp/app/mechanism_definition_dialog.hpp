#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <set>
#include <functional>

class QTableWidget;
class QComboBox;
class QLabel;
class QCheckBox;
namespace zima::ui { class UnitDoubleSpinBox; }
namespace zima::app {
// Definition editing does not prepare motion. OK changes only native metadata;
// the existing manual command explicitly resolves and prepares the equations.
class MechanismDefinitionDialog final : public ui::PropertiesSubWindow {
public:
    enum class Input { None, Member, FirstSupport, SecondSupport, Plane };
    assembly::PlanarMechanismDefinition pending;
    std::function<void()> changed;
    MechanismDefinitionDialog(assembly::AssemblyDocument,assembly::PlanarMechanismDefinition,
        std::function<void(assembly::PlanarMechanismDefinition)>,QWidget*);
    [[nodiscard]] Input active_input() const { return input_; }
    [[nodiscard]] bool accepts_member(const std::string&) const;
    [[nodiscard]] bool accepts_reference(const assembly::MateReference&) const;
    void set_member(const std::string&);
    void set_reference(assembly::MateReference);
    void end_input();
    [[nodiscard]] const std::set<std::string>& inspected_members() const { return inspected_members_; }
    [[nodiscard]] std::vector<assembly::MateReference> inspected_references() const;
protected:
    bool submit() override;
private:
    assembly::AssemblyDocument source_;
    std::function<void(assembly::PlanarMechanismDefinition)> commit_;
    Input input_{Input::None};int member_row_{};
    std::set<std::string> inspected_members_;
    std::set<int> inspected_supports_;
    bool inspect_plane_{};
    QTableWidget *members_{},*adopted_{},*supports_{},*plane_table_{};
    QComboBox *plane_{},*joint_{},*drive_{};
    QCheckBox *lower_enabled_{},*upper_enabled_{};
    ui::UnitDoubleSpinBox *lower_{},*upper_{};
    QLabel* status_{};
    std::string selected_joint_;
    void refresh();
    void refresh_joint();
    void notify();
    void arm(Input,int row=0);
    void add_joint(assembly::MechanismJointKind);
    void remove_joint();
    assembly::MechanismJoint* selected_joint();
    const assembly::MechanismJoint* selected_joint() const;
    QString reference_label(const assembly::MateReference&) const;
    QString member_label(const std::string&) const;
    bool member_is_used(const std::string&) const;
    bool reference_is_available(const assembly::MateReference&) const;
    void set_row_policy(const assembly::PlacementReferenceBinding&,int);
};
}
