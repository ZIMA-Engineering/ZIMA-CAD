#pragma once
#include <zima/ui/properties_subwindow.hpp>
class QDoubleSpinBox;
class QCheckBox;
namespace zima::app {
class ImportOptionsDialog final : public zima::ui::PropertiesSubWindow {
public:
    ImportOptionsDialog(const QString& path, double default_deflection, QWidget* parent, bool assembly_context = false);
    [[nodiscard]] double mesh_deflection() const;
    [[nodiscard]] bool insert_components_directly() const;
protected:
    bool submit() override;
private:
    QDoubleSpinBox* deflection_{};
    QCheckBox* direct_components_{};
};
}
