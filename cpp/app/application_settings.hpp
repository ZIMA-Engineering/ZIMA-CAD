#pragma once

#include <QMap>
#include <QVector>
#include <zima/document/sweep_precision.hpp>
#include <QString>
#include <QStringList>
#include "../common/document_naming.hpp"
#include "../browser/preferences.hpp"
#include "controller_preferences.hpp"

class QApplication;

namespace zima::app {

struct FileManagerSource {
    QString id;
    QString name;
    QString path;
    QString resolved_path;
    bool enabled{true};
    bool read_only{true};
    bool factory{};
    bool storage{};
    QString storage_identity;
    bool part_library{};
    [[nodiscard]] bool factory_part_library() const {
        return factory && (id=="native" || id=="sheet_metal" || id=="engineering_tables");
    }
    [[nodiscard]] bool is_part_library() const { return factory_part_library() || part_library; }
};

struct StorageIdentity {
    QString id, name, company;
};

struct FileManagerPreferences {
    QVector<FileManagerSource> sources;
    QVector<StorageIdentity> identities;
    QString company_name{QStringLiteral("ZIMA-Engineering")};
    QString company_logo;
    QString company_website{QStringLiteral("https://zima-engineering.cz")};
    QString default_view{QStringLiteral("files")};
    int thumbnail_size{144};
    bool show_hidden{};
    QStringList hidden_patterns{QStringLiteral("0000-index")};
    QString backup_targets;
};

struct StartupContext {
    QString working_directory;
    QString document_path;
    QString local_config_path;
};

struct ApplicationSettings {
    DocumentNaming document_naming;
    QString language{QStringLiteral("en")};
    QString config_path;
    QString base_config_path;
    QString local_config_path;
    QString platform_config_path;
    QString installation_root;
    QMap<QString, QString> initial_configured_paths;
    QMap<QString, QString> configured_paths;
    QMap<QString, QString> resolved_paths;
    QMap<QString, QString> units;
    QMap<QString, QString> translations;
    QMap<QString, QString> qt_translations;
    QString part_template{QStringLiteral("START_PART_mm.prtz")};
    QString assembly_template{QStringLiteral("START_ASSEMBLY_mm.asmz")};
    QString skeleton_template{QStringLiteral("START_SKELETON_mm.prtz")};
    QString drawing_template;
    QString drawing_pdf_directory{QStringLiteral("pdf")};
    QString drawing_dxf_directory{QStringLiteral("export")};
    QString dxf_template{QStringLiteral("START_2D_mm.dxf")};
    bool dxf_snap{true},dxf_ortho{};
    int dxf_arrow{},dxf_precision{2};
    double dxf_text_size{2.5},dxf_arrow_size{2.5};
    QString drawing_view_style{QStringLiteral("hidden_edges")};
    QString drawing_view_orientation{QStringLiteral("isometric")};
    int drawing_dimension_decimal_places{3};
    QString drawing_tangent_edges{QStringLiteral("hidden")};
    bool drawing_view_properties_after_placement{true};
    QString theme{QStringLiteral("light")};
    bool use_iso_application_font{false};
    bool stacked_tolerances{};
    bool tolerance_parentheses{};
    bool edit_new_sketch_dimension{true};
    bool sketch_view_confirmation{true};
    bool vladimir{true};
    bool cad_rain{};
    static constexpr int default_rain_minutes=5, max_rain_minutes=24*60;
    int cad_rain_minutes{default_rain_minutes};
    browser::Preferences browser;
    FileManagerPreferences file_manager;
    controller::Preferences controllers;
    double sheet_cut_tolerance{0.05};
    QString sheet_flat_variant_suffix{QStringLiteral("_flat")};
    bool bending_tables_enabled{};
    QString bending_material_group;
    document::SweepPrecisionDefaults sweep_precision_defaults;

    [[nodiscard]] static ApplicationSettings load(
        const QString& working_directory = {}, const QString& executable = {});
    [[nodiscard]] QString default_company_logo() const;
    [[nodiscard]] bool save(QString* error = nullptr) const;
    [[nodiscard]] QString text(const QString& key, const QString& fallback) const;
};

void apply_application_translations(QApplication& application,
    const ApplicationSettings& settings);

void apply_application_appearance(QApplication& application,
    const ApplicationSettings& settings);

void apply_application_font(QApplication& application,
    const ApplicationSettings& settings);

}  // namespace zima::app
