#pragma once

#include "application_settings.hpp"
#include "desktop_integration.hpp"

#include <zima/ui/properties_subwindow.hpp>

#include <QMap>
#include <functional>

class QComboBox;
class QCheckBox;
class QDoubleSpinBox;
class QLineEdit;
class QPlainTextEdit;
class QTableWidget;
class QTabWidget;
class QSpinBox;
class UpdatesPage;

namespace zima::app {
class AiSettingsPage;
class BackupPage;

class GlobalSettingsDialog final : public zima::ui::PropertiesSubWindow {
public:
    explicit GlobalSettingsDialog(ApplicationSettings settings, QWidget* parent,
        bool system_setup=false,bool first_launch=false,const desktop::Context* desktop_context=nullptr);
    [[nodiscard]] static bool needs_initial_setup(const ApplicationSettings& settings);
    [[nodiscard]] const ApplicationSettings& settings() const;
    [[nodiscard]] const QString& template_to_open() const { return template_to_open_; }
    void show_updates();
    void show_ai();
    void show_browser();
    void show_file_manager();
    std::function<void()> browser_passwords, browser_clear_cookies, browser_clear_cache;

protected:
    bool submit() override;

private:
    void browse_path(const QString& key);
    QString configured_directory(const QString& text) const;
    QWidget* template_row(QComboBox*& field, const QString& kind, const QString& initial, QWidget* parent);
    QString templates_directory() const;
    void edit_template(QComboBox* field, const QString& kind, bool create);

    ApplicationSettings settings_;
    bool system_setup_{};
    bool first_launch_{};
    QComboBox* unit_preset_{};
    QComboBox* part_template_{};
    QComboBox* assembly_template_{};
    QComboBox* skeleton_template_{};
    QComboBox* drawing_template_{};
    QString template_to_open_;
    QWidget* template_page_{};
    QTabWidget* sections_{};
    UpdatesPage* updates_{};
    AiSettingsPage* ai_{};
    QWidget* desktop_{};
    QWidget* browser_page_{};
    QWidget* file_manager_page_{};
    BackupPage* backup_page_{};
    QTableWidget* file_manager_sources_{};
    QLineEdit* file_manager_company_name_{};
    QLineEdit* file_manager_company_logo_{};
    QLineEdit* file_manager_company_website_{};
    QComboBox* file_manager_default_view_{};
    QSpinBox* file_manager_thumbnail_size_{};
    QCheckBox* file_manager_show_hidden_{};
    QPlainTextEdit* file_manager_hidden_patterns_{};
    QLineEdit* browser_home_{};
    QCheckBox* browser_start_{};
    QCheckBox* browser_download_{};
    QCheckBox* browser_cookies_{};
    QCheckBox* browser_save_passwords_{};
    QCheckBox* browser_autofill_{};
    QString ai_preferences_path_;
    QComboBox* language_{};
    QComboBox* theme_{};
    QCheckBox* application_font_{};
    QCheckBox* vladimir_{};
    QCheckBox* cad_rain_{};
    QSpinBox* cad_rain_minutes_{};
    QComboBox* tolerance_layout_{};
    QCheckBox* tolerance_parentheses_{};
    QCheckBox* edit_new_sketch_dimension_{};
    QCheckBox* sketch_view_confirmation_{};
    QCheckBox* names_uppercase_{};
    QCheckBox* names_diacritics_{};
    QCheckBox* names_spaces_{};
    QDoubleSpinBox* sheet_cut_tolerance_{};
    QLineEdit* sheet_flat_variant_suffix_{};
    QCheckBox* bending_tables_enabled_{};
    QComboBox* bending_material_group_{};
    QComboBox* drawing_view_style_{};
    QComboBox* drawing_view_orientation_{};
    QComboBox* drawing_dimension_precision_{};
    QComboBox* drawing_tangent_edges_{};
    QCheckBox* drawing_properties_after_placement_{};
    QLineEdit* drawing_pdf_directory_{};
    QLineEdit* drawing_dxf_directory_{};
    QMap<QString, QComboBox*> unit_fields_;
    QMap<QString, QLineEdit*> path_fields_;
};

}  // namespace zima::app
