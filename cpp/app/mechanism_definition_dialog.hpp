#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/mechanisms/flexibility.hpp>
#include <set>
#include <map>
#include <functional>

class QTableWidget;
class QComboBox;
class QLabel;
class QCheckBox;
namespace zima::ui { class UnitDoubleSpinBox; }
namespace zima::document { class PartDocument; }
namespace zima::app {
// Definition editing does not prepare motion. OK changes only native metadata;
// the existing manual command explicitly resolves and prepares the equations.
class MechanismDefinitionDialog final : public ui::PropertiesSubWindow {
public:
    enum class Input { None, Member, FirstSupport, SecondSupport, Plane, Guide };
    assembly::PlanarMechanismDefinition pending;
    std::function<void()> changed;
    MechanismDefinitionDialog(assembly::AssemblyDocument,assembly::PlanarMechanismDefinition,
        std::function<void(assembly::PlanarMechanismDefinition)>,QWidget*);
    [[nodiscard]] Input active_input() const { return input_; }
    [[nodiscard]] bool accepts_member(const std::string&) const;
    [[nodiscard]] bool accepts_partner(const std::string&) const;
    void set_partner(const std::string&);
    [[nodiscard]] bool accepts_reference(const assembly::MateReference&) const;
    void set_member(const std::string&);
    void set_reference(assembly::MateReference);
    [[nodiscard]] int guide_row(const std::string& occurrence,const std::string& owner,const std::string& key) const;
    void select_guide(int row,const std::string& key);
    void end_input();
    void select_joint(const std::string&);
    void select_member(const std::string&);
    enum class AuthoringCommand { Ground, Revolute, Prismatic, Fixed, Motor, Follower, GearPair };
    void begin_command(AuthoringCommand,const std::vector<std::string>& selected={});
    void edit_joint(const std::string&);
    void edit_anchor(const std::string&);
    struct FlexibleInput {std::string definition_id,input_id,name;mechanisms::FlexibilityKind kind;};
    using FlexibleInputs=std::function<std::vector<FlexibleInput>(const std::string& occurrence)>;
    void set_flexible_inputs(FlexibleInputs);
    using PitchSource=std::function<const document::PartDocument*(const std::string&)>;
    void set_pitch_source(PitchSource);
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
    bool guided_supports_{}, ground_member_{};
    std::optional<AuthoringCommand> command_;
    std::vector<QWidget*> overview_controls_,joint_controls_,motor_controls_;
    std::vector<assembly::MechanismComponent> initial_members_;
    std::vector<std::string> command_joints_;
    std::string ground_target_,edited_anchor_;
    QTableWidget *members_{},*adopted_{},*supports_{},*plane_table_{},*couplings_{};
    QComboBox *plane_{},*joint_{},*drive_{},*mode_{},*coordinate_{};
    QCheckBox *lower_enabled_{},*upper_enabled_{};
    ui::UnitDoubleSpinBox *lower_{},*upper_{},*motor_speed_{};
    QLabel* status_{};
    QTableWidget* flexibility_{};
    FlexibleInputs flexible_inputs_;
    std::string selected_joint_;
    void refresh();
    void refresh_command();
    void refresh_joint();
    void refresh_motor();
    PitchSource pitch_source_;
    void refresh_follower(bool points,bool restore);
    std::string guide_occurrence_;
    std::map<std::pair<std::string,std::string>,int> guide_rows_;
    QWidget* pitch_partner(int,bool,QComboBox*);
    QString pitch_ratio(const assembly::MechanismCoupling&,double&,assembly::MechanismCoupling* inferred=nullptr) const;
    assembly::MechanismCoupling gear_pair_;
    void refresh_gears();
    void select_gear(const std::string&);
    QString gear_candidate(assembly::MechanismCoupling&,bool&) const;
    void refresh_couplings();
    void refresh_flexibility();
    void add_flexibility();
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
