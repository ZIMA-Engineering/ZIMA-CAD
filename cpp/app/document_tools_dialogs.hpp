#pragma once

#include "application_settings.hpp"

#include <zima/document/relations.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/dimension_identifiers.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/family_operations.hpp>
#include <QPersistentModelIndex>
#include <QTextCursor>

#include <functional>
#include <map>
#include <string>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QPushButton;
class QLabel;
class QTimer;
class QFileSystemModel;
class QTreeView;
class QListWidget;

namespace zima::app {
class RelationTextEditor;
class RoutingPortPanel;

struct DocumentToolData {
    std::optional<zima::document::SheetMetalDefaults> sheet_metal;
    std::optional<zima::document::ManufacturingTolerance> manufacturing;
    std::map<std::string, std::string> units;
    std::map<std::string, std::string> precision;
    std::map<std::string, std::string> physical_parameters;
    std::map<std::string, std::string> physical_parameter_units;
    std::map<std::string, std::map<std::string, std::string>> descriptions;
    std::string family_table;
};

using ToolDataAccepted = std::function<void(DocumentToolData)>;

using UserParameterData = zima::document::UserParameterData;

class UserParametersDialog final : public zima::ui::PropertiesSubWindow {
public:
    UserParametersDialog(UserParameterData data, QString language,
                         std::function<void(UserParameterData)> accepted,
                         const ApplicationSettings& settings, QWidget* parent, bool part=false);
protected:
    bool submit() override;
private:
    void populate();
    bool read_table();
    void add_row();
    void add_order_control(int row);
    void update_order_controls();
    void move_row(int direction);
    UserParameterData data_;
    QString language_;
    std::function<void(UserParameterData)> accepted_;
    QComboBox* part_type_{};
    QComboBox* language_combo_{};
    QTableWidget* table_{};
    QPersistentModelIndex ordering_index_;
    QPushButton* move_up_{};
    QPushButton* move_down_{};
};

class FileSettingsDialog final : public zima::ui::PropertiesSubWindow {
public:
    FileSettingsDialog(DocumentToolData data, ToolDataAccepted accepted,
                       const ApplicationSettings& settings, QWidget* parent);
    void show_sheet_metal_page();
    void show_tolerance_page();
protected:
    bool submit() override;
private:
    DocumentToolData data_;
    ToolDataAccepted accepted_;
    std::map<std::string, QComboBox*> units_;
    QDoubleSpinBox* linear_{};
    QDoubleSpinBox* angular_{};
    QDoubleSpinBox* mesh_{};
    QSpinBox* decimals_{};
    QTabWidget* pages_{};
    QDoubleSpinBox* thickness_{};
    QDoubleSpinBox* k_factor_{};
    QDoubleSpinBox* sheet_cut_tolerance_{};
};

class RelationsDialog final : public zima::ui::PropertiesSubWindow {
public:
    RelationsDialog(std::map<std::string, std::string> parameters,
                    std::string relations,
                    std::function<void(std::string)> accepted,
                    const ApplicationSettings& settings, QWidget* parent);
    void set_dimension_catalog(std::vector<zima::document::DimensionParameter> parameters,
        const zima::document::DimensionIdentifiers& identifiers,
        const std::map<std::string,std::string>& values = {});
    std::function<void()> entry_changed;
    bool entering_dimension() const;
    RoutingPortPanel* port_panel() const {return ports_;}
    void end_entry();
    void insert_dimension(const QString& identifier,const QString& value);
    void set_relation_inputs(zima::document::RelationInputs);
    std::function<void(const QString&)> guidance_changed;
protected:
    bool submit() override;
private:
    std::function<void(std::string)> accepted_;
    RoutingPortPanel* ports_{};
    RelationTextEditor* editor_{};
    QPushButton* pick_dimension_{};
    QPushButton* measurements_{};
    QLabel* picked_dimension_{};
    QLabel* unavailable_dimensions_{};
    QTimer* diagnostics_timer_{};
    zima::document::RelationInputs relation_inputs_;
    bool has_relation_inputs_{};
    void refresh_dimension_diagnostics();
    QTextCursor insertion_cursor_;
};

class FamilyTableDialog final : public zima::ui::PropertiesSubWindow {
public:
    FamilyTableDialog(QString generic_name, DocumentToolData data,
                      ToolDataAccepted accepted,
                      const ApplicationSettings& settings, QWidget* parent, bool read_only=false);
    void set_references(std::vector<zima::workspace::FamilyReference>);
    void choose_reference(const zima::workspace::FamilyReference&);
    void add_position_column(const std::string& occurrence);
    void end_entry();
    void select_instance(const std::string& name);
    int active_column() const { return active_column_; }
    std::vector<zima::document::FamilyColumn> inspected_references() const;
    std::function<void()> entry_changed;
    std::function<void(const std::string&)> open_instance;
protected:
    bool submit() override;
private:
    bool read_only_{};
    void add_instance();
    void add_column();
    void refresh_references();
    void arm_column(int);
    void refresh_labels();
    void store_labels();
    zima::document::FamilyTable read_table() const;
    QTableWidget* table_{};
    QComboBox* part_type_{};
    QComboBox* language_combo_{};
    QString label_language_;
    QString generic_name_;
    DocumentToolData data_;
    ToolDataAccepted accepted_;
    ApplicationSettings settings_;
    QPushButton* add_position_{};
    std::vector<zima::workspace::FamilyReference> references_;
    std::vector<std::optional<zima::workspace::FamilyReference>> columns_;
    std::set<int> inspected_;
    int active_column_{-1};
    std::string requested_instance_;
};

class FamilyInstanceDialog final : public zima::ui::PropertiesSubWindow {
public:
    FamilyInstanceDialog(QString generic_name, const zima::document::FamilyTable&,
        const std::string& selected_row, bool replacing,
        std::function<void(const std::string&)> accepted, QWidget* parent,
        const ApplicationSettings* opening = nullptr);
protected:
    bool submit() override;
private:
    QTableWidget* table_{};
    std::function<void(const std::string&)> accepted_;
};

class MaterialDialog final : public zima::ui::PropertiesSubWindow {
public:
    MaterialDialog(DocumentToolData data, ToolDataAccepted accepted,
                   const ApplicationSettings& settings, QWidget* parent);
    MaterialDialog(const QString& initial_path,
                   std::function<bool(const QString&,bool)> writable,
                   std::function<void()> changed,
                   const ApplicationSettings& settings, QWidget* parent);
protected:
    bool submit() override;
private:
    void add_row(const QString& name = {}, const QString& value = {},
                 const QString& unit = {}, const QString& description = {});
    QTabWidget* material_pages_{};
    std::function<void()> refresh_axes_;
    void load_library();
    void populate();
    DocumentToolData read_material_table() const;
    QString material_table_signature() const;
    bool abandon_library_edits();
    void browse_material_directory(const QString&);
    void open_library_material(const QString&);
    void save_library_material(const DocumentToolData&,const QString&,bool copy);
    void new_library_material();
    void add_mechanical_properties();
    bool library_mode_{};
    QString library_directory_,library_path_,library_signature_;
    QByteArray library_bytes_;
    QFileSystemModel* library_model_{};
    QTreeView* library_tree_{};
    QListWidget* library_files_{};
    QLabel* library_label_{};
    std::function<bool(const QString&,bool)> library_writable_;
    std::function<void()> library_changed_;
    DocumentToolData data_;
    ToolDataAccepted accepted_;
    ApplicationSettings settings_;
    QTableWidget* table_{};
};

}  // namespace zima::app
