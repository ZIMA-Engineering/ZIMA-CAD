#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/assembly/planar_motion_input.hpp>
#include <QPointer>
#include <functional>

class QComboBox;
class QLabel;
class QPushButton;
namespace zima::viewer { class MeshView; }
namespace zima::app {

// Transient inspection of an existing native definition. The owner keeps the
// session alive and rejects document/context replacement through current().
class ManualMechanismDialog final : public ui::PropertiesSubWindow {
public:
    ManualMechanismDialog(QWidget*, viewer::MeshView*, const assembly::AssemblySession&,
        assembly::InstancePath, kernel::RigidTransform, std::function<bool()> current);
    ~ManualMechanismDialog() override;
    void done(int) override;
protected:
    bool submit() override { return true; }
private:
    void prepare();
    void retire();
    void reset();
    bool publish();
    void install_controls();
    bool current() const;
    void source_changed();
    QPointer<viewer::MeshView> view_;
    const assembly::AssemblySession* session_;
    assembly::InstancePath prefix_;
    kernel::RigidTransform parent_;
    std::function<bool()> current_;
    std::unique_ptr<assembly::PreparedPlanarMotion> motion_;
    std::unique_ptr<assembly::PlanarMotionInput> input_;
    std::vector<std::size_t> visible_;
    QComboBox* choice_{};
    QLabel* status_{};
    QPushButton* prepare_{};
    QPushButton* reset_{};
    double radius_{1};
};
}
