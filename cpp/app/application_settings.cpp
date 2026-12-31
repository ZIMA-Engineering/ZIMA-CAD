#include "application_settings.hpp"
#include "directory_prototypes.hpp"
#include "document_kind_button_style.hpp"
#include <zima/document/precision.hpp>
#include "../common/factory_template.hpp"
#include "../common/installation.hpp"
#include "../common/technical_font.hpp"
#include <memory>
#include <iostream>
#include <vector>

#include <QCoreApplication>
#include <QApplication>
#include <QWidget>
#include <QToolBar>
#include <QStyleFactory>
#include <QStyleHints>
#include <QPalette>
#include <QFontDatabase>
#include <QFontInfo>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QTextStream>
#include <QSettings>
#include <QScopeGuard>
#include <QTranslator>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

namespace zima::app {
namespace {

// Source-text translations share the configured INI catalogue with keyed UI text.
class IniTranslator final : public QTranslator {
public:
    IniTranslator(QMap<QString, QString> messages, QObject* parent)
        : QTranslator(parent), messages_(std::move(messages)) {}
    QString translate(const char* context, const char* source,
                      const char* = nullptr, int n = -1) const override {
        if (!source || n >= 0) return {}; // Numerus messages require a plural-aware catalogue.
        const auto text = QString::fromUtf8(source);
        const auto specific = messages_.constFind(
            QString::fromUtf8(context ? context : "") + "|" + text);
        if (specific != messages_.cend()) return *specific;
        return messages_.value(text);
    }
    bool isEmpty() const override { return messages_.isEmpty(); }
private:
    QMap<QString, QString> messages_;
};

const QStringList path_keys{
    QStringLiteral("Bending"),
    QStringLiteral("Materials"), QStringLiteral("Templates"),
    QStringLiteral("SketchEquations"), QStringLiteral("Formats"), QStringLiteral("Symbols"), QStringLiteral("Forms"), QStringLiteral("Localization"),
    QStringLiteral("WorkingDirectory"), QStringLiteral("CamMachines"), QStringLiteral("CamTools"), QStringLiteral("CamFixtures"),
    QStringLiteral("DirectoryPrototypes"),QStringLiteral("MetadataPrototypes")};

QString path_setting_key(const QString& key) {
    if(key=="CamMachines")return "CAM/MachinesDirectory";
    if(key=="CamTools")return "CAM/ToolsDirectory";
    if(key=="CamFixtures")return "CAM/FixturesDirectory";
    if(key=="DirectoryPrototypes"||key=="MetadataPrototypes")return "FileManager/"+key;
    return "Paths/"+key;
}

const QMap<QString, QString> path_defaults{
    {QStringLiteral("Bending"), QStringLiteral("lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING")},
    {QStringLiteral("Materials"), QStringLiteral("materials")},
    {QStringLiteral("Templates"), QStringLiteral("templates")},
    {QStringLiteral("Formats"), QStringLiteral("formats")},
    {QStringLiteral("SketchEquations"), QStringLiteral("sketch-equations")},
    {QStringLiteral("Symbols"), QStringLiteral("symbols")},
    {QStringLiteral("Forms"), QStringLiteral("lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM")},
    {QStringLiteral("Localization"), QStringLiteral("localization")},
    {QStringLiteral("WorkingDirectory"), QStringLiteral("../Projects")},
    {QStringLiteral("CamMachines"), QStringLiteral("lib/01-ZIMA-CAD/03-CAM/Machines")},
    {QStringLiteral("CamTools"), QStringLiteral("lib/01-ZIMA-CAD/03-CAM/Tools")},
    {QStringLiteral("CamFixtures"), QStringLiteral("lib/01-ZIMA-CAD/03-CAM/Fixtures")},
    {QStringLiteral("DirectoryPrototypes"),QStringLiteral("file-manager/directory-prototypes")},
    {QStringLiteral("MetadataPrototypes"),QStringLiteral("file-manager/metadata-prototypes")}};

const QMap<QString, QString> unit_defaults{
    {QStringLiteral("Length"), QStringLiteral("mm")},
    {QStringLiteral("Angle"), QStringLiteral("deg")},
    {QStringLiteral("Mass"), QStringLiteral("kg")},
    {QStringLiteral("Time"), QStringLiteral("s")},
    {QStringLiteral("Temperature"), QStringLiteral("C")},
    {QStringLiteral("Stress"), QStringLiteral("MPa")}};

QString locate_base_config_path(const QString& executable_path) {
    const QDir executable(QFileInfo(executable_path).absolutePath());
    // A development binary may live several levels below build/. Its global
    // configuration belongs to that source tree, independently of Explorer's
    // startup directory or an incomplete config left beside a test binary.
    for (QDir source(executable);;) {
        const QString candidate=source.absoluteFilePath("config/config.ini");
        const QString relative=source.relativeFilePath(executable.absolutePath());
        if (relative.startsWith("build/") && QFileInfo(source.absoluteFilePath("cpp/CMakeLists.txt")).isFile() &&
            QFileInfo(source.absoluteFilePath("VERSION")).isFile() && QFileInfo(candidate).isFile())
            return QFileInfo(candidate).canonicalFilePath();
        if (!source.cdUp()) break;
    }
    const QString cwd_config = QDir::current().absoluteFilePath("config/config.ini");
    if (QFileInfo::exists(cwd_config)) return QFileInfo(cwd_config).canonicalFilePath();
    const QString installed = executable.absoluteFilePath("config/config.ini");
    if (QFileInfo::exists(installed)) return QFileInfo(installed).canonicalFilePath();
    const QString source_tree = executable.absoluteFilePath("../../config/config.ini");
    if (QFileInfo::exists(source_tree)) return QFileInfo(source_tree).canonicalFilePath();
    return QDir::cleanPath(cwd_config);
}

QString resolved_path(const QString& config_path, const QString& value) {
    const QString portable = QDir::fromNativeSeparators(value.trimmed());
    if (portable == "~") return QDir::homePath();
    if (QDir::isAbsolutePath(portable)) return QDir::cleanPath(portable);
    return QDir(QFileInfo(config_path).absolutePath()).absoluteFilePath(portable);
}

}  // namespace

QString ApplicationSettings::default_company_logo() const {
    if (installation_root.isEmpty() && base_config_path.isEmpty()) return {};
    const QDir shared = installation_root.isEmpty() ? QFileInfo(base_config_path).dir()
                                                   : QDir(installation_root + "/config");
    return shared.filePath("branding/company-logo.svg");
}

ApplicationSettings ApplicationSettings::load(const QString& working_directory, const QString& executable) {
    ApplicationSettings result;
    const auto qpath = [](const std::filesystem::path& p) {
        const auto bytes = p.generic_u8string();
        return QString::fromUtf8(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size()));
    };
    const auto installed = distribution::locate_installation(std::filesystem::u8path(
        (executable.isEmpty() ? QCoreApplication::applicationFilePath() : executable).toStdString()));
    QStringList paths;
    if (installed) {
        for (const auto& p : distribution::config_layers(*installed)) paths.push_back(qpath(p));
        result.base_config_path = paths.front();
        result.config_path = qpath(installed->config);
        result.platform_config_path = qpath(installed->platform_config);
        result.installation_root = qpath(installed->root);
    } else {
        result.base_config_path = locate_base_config_path(
            executable.isEmpty() ? QCoreApplication::applicationFilePath() : executable);
        result.config_path = result.base_config_path;
        paths.push_back(result.base_config_path);
    }
    const QDir startup_directory(working_directory.trimmed().isEmpty() ? QDir::currentPath() : working_directory);
    const QString local_candidate = startup_directory.absoluteFilePath("config.ini");
    if (QFileInfo::exists(local_candidate) &&
        !paths.contains(QFileInfo(local_candidate).canonicalFilePath()) &&
        !paths.contains(QFileInfo(local_candidate).absoluteFilePath())) {
        result.local_config_path = QFileInfo(local_candidate).canonicalFilePath();
        result.config_path = result.local_config_path;
        result.platform_config_path.clear();
        paths.push_back(result.local_config_path);
    }
    std::vector<std::unique_ptr<QSettings>> layers;
    for (const auto& p : paths) layers.push_back(std::make_unique<QSettings>(p, QSettings::IniFormat));
    const auto value = [&](const QString& key, const QString& fallback, QString* origin = nullptr) {
        for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
            const auto text = (*it)->value(key).toString().trimmed();
            if (!text.isEmpty() || (key == "Browser/HomePage" && (*it)->contains(key))) {
                if (origin) *origin = (*it)->fileName();
                return text;
            }
        }
        if (origin) *origin = result.base_config_path;
        return fallback;
    };
    result.language = value("Application/Language", "en");
    result.controllers=controller::decode(value("Controllers/Preferences",QString{}));
    result.browser.home=value("Browser/HomePage",browser::default_home()).trimmed();
    result.browser.language=result.language;
    result.browser.open_on_start=value("Browser/OpenOnStartup","false").toLower()=="true";
    result.browser.ask_download_path=value("Browser/AskDownloadPath","false").toLower()=="true";
    result.browser.block_third_party_cookies=value("Browser/BlockThirdPartyCookies","true").toLower()=="true";
    result.browser.save_passwords=value("Browser/SavePasswords","true").toLower()=="true";
    result.browser.autofill_passwords=value("Browser/AutofillPasswords","true").toLower()=="true";
    result.theme=value("Application/Theme","light").trimmed().toLower();
    if(result.theme!="dark")result.theme="light";
    result.document_naming.uppercase=value("DocumentNames/Uppercase","false").toLower()=="true";
    result.document_naming.remove_diacritics=value("DocumentNames/RemoveDiacritics","false").toLower()=="true";
    result.document_naming.replace_spaces=value("DocumentNames/ReplaceSpaces","false").toLower()=="true";
    result.use_iso_application_font = value("Application/UseISOFont", "false").toLower() == "true";
    result.stacked_tolerances = value("Dimensions/ToleranceLayout", "inline") == "stacked";
    result.tolerance_parentheses = value("Dimensions/ToleranceParentheses", "false").toLower() == "true";
    result.edit_new_sketch_dimension =
        value("Sketcher/EditNewDimension", "true").compare("false", Qt::CaseInsensitive) != 0;
    result.cad_rain = value("Application/CadRain", "NO").compare("YES", Qt::CaseInsensitive) == 0;
    const auto rain_minutes=value("Application/CadRainMinutes",QString::number(default_rain_minutes)).toInt();
    if(rain_minutes>=1&&rain_minutes<=max_rain_minutes)result.cad_rain_minutes=rain_minutes;
    result.vladimir = value("Application/Vladimir", "YES").compare("NO", Qt::CaseInsensitive) != 0;
    result.sketch_view_confirmation = value("Sketcher/ViewConfirmation", "true").compare("false", Qt::CaseInsensitive) != 0;
    result.sheet_flat_variant_suffix=value("SheetMetal/FlatVariantSuffix","_flat");
    result.bending_tables_enabled=value("SheetMetal/UseBendingTables","false")=="true";
    result.bending_material_group=value("SheetMetal/BendingMaterialGroup","");
    try {
        result.sheet_cut_tolerance=zima::document::sheet_cut_tolerance({
            {"sheet_cut_tolerance",value("SheetMetal/CutTolerance","0.05").toStdString()}});
    } catch(const std::invalid_argument& error) {
        result.sheet_cut_tolerance=.05;
        std::cerr<<"Warning: invalid SheetMetal/CutTolerance; using 0.05 mm. "<<error.what()<<'\n';
    }
    const auto sweep_default=[&](const char* key,double fallback) {
        try {return document::parse_sweep_tolerance(value(key,QString::number(fallback,'g',17)).toStdString());}
        catch(const std::exception&) {std::cerr<<"Warning: invalid "<<key<<"; using "<<fallback<<" mm.\n";return fallback;}
    };
    result.sweep_precision_defaults={sweep_default("SweepPrecision/Sweep2D",.001),
        sweep_default("SweepPrecision/Sweep3D",.001),sweep_default("SweepPrecision/HelicalSweep",.1)};
    // Match old factory paths only at their original relative location or
    // inside this installation's versioned runtime. Custom roots are independent.
    const auto factory_path = [&](const QString& path,const QString& resolved,const QString& expected) {
        if(QDir::cleanPath(QDir::fromNativeSeparators(path))==expected)return true;
        if(QDir::cleanPath(resolved)==QFileInfo(result.base_config_path).absoluteDir().filePath(expected))return true;
        if(!installed)return false;
        const auto relative=QDir(qpath(installed->root)).relativeFilePath(resolved);
        const auto components=relative.split('/');
        const auto suffix=expected.split('/');
        return components.size()==3+suffix.size()&&components[0]==qpath(installed->runtime.parent_path().filename())&&
               components[1].size()==10&&std::ranges::all_of(components[1],[](QChar c){return c>='0'&&c<='9';})&&
               components[2]=="config"&&components.mid(3)==suffix;
    };
    for (const auto& key : path_keys) {
        QString origin;
        const auto fallback = installed && key == "WorkingDirectory" ? qpath(installed->root / "Projects") : path_defaults.value(key);
        auto configured = value(path_setting_key(key), fallback, &origin);
        auto resolved = resolved_path(origin, configured);
        if(installed && (key=="DirectoryPrototypes"||key=="SketchEquations") && factory_path(configured,resolved,fallback)
           && (origin==result.base_config_path || QDir::cleanPath(QDir::fromNativeSeparators(configured))!=fallback)) {
            // Editable starters live with the shared settings, outside the versioned runtime.
            resolved=resolved_path(qpath(installed->config),fallback);
        }
        if(installed&&key=="SketchEquations")
            prepare_directory_prototypes(qpath(installed->root),result.base_config_path,resolved,fallback);
        QStringList retired;
        if(key=="Forms"||key=="Bending")retired<<"lib/01-SHEETMETAL/";
        if(key.startsWith("Cam"))retired<<"lib/04-CAM/"<<"lib/05-CAM/";
        for(const auto& prefix:retired){
            const auto previous=prefix+fallback.section('/',-1);
            if(factory_path(configured,resolved,previous)&&
               (origin==result.base_config_path||!QFileInfo(resolved).isDir()||
                QDir::cleanPath(QDir::fromNativeSeparators(configured))!=previous)){
                configured=fallback;
                origin=result.base_config_path;
                resolved=resolved_path(origin,configured);
            }
        }
        result.resolved_paths.insert(key, resolved);
        // Display relative paths against the writable config, not a hidden lower layer.
        const auto displayed = installed || QFileInfo(origin).absolutePath() != QFileInfo(result.config_path).absolutePath()
            ? QDir(QFileInfo(result.config_path).absolutePath()).relativeFilePath(resolved) : configured;
        result.configured_paths.insert(key, displayed);
    }
    result.initial_configured_paths = result.configured_paths;
    for (auto it = unit_defaults.cbegin(); it != unit_defaults.cend(); ++it)
        result.units.insert(it.key(), value("Units/" + it.key(), it.value()));
    result.part_template = value("Templates/Part", result.units.value("Length")=="in"?"START_PART_in.prtz":"START_PART_mm.prtz");
    result.assembly_template = value("Templates/Assembly", result.units.value("Length")=="in"?"START_ASSEMBLY_in.asmz":"START_ASSEMBLY_mm.asmz");
    result.skeleton_template = value("Templates/Skeleton", result.units.value("Length")=="in"?"START_SKELETON_in.prtz":"START_SKELETON_mm.prtz");
    result.drawing_template = value("Templates/Drawing",QString::fromStdString(distribution::default_drawing(
        std::filesystem::path(result.resolved_paths.value("Templates").toStdU16String()),
        result.language.toStdString(),result.units.value("Length")=="in")));
    for(auto* selected:{&result.part_template,&result.assembly_template,&result.skeleton_template})
        *selected=qpath(distribution::updated_factory_template(
            std::filesystem::u8path(result.resolved_paths.value("Templates").toUtf8().toStdString()),
            std::filesystem::u8path(selected->toUtf8().toStdString()),result.units.value("Length")=="in"));
    result.drawing_pdf_directory=value("Drawing/PdfDirectory","pdf");
    result.drawing_dxf_directory=value("Drawing/DxfDirectory","export");
    result.dxf_template=value("DXF/Template","START_2D_mm.dxf");
    result.dxf_snap=value("DXF/Snap","true")=="true";
    result.dxf_ortho=value("DXF/Ortho","false")=="true";
    result.dxf_arrow=std::clamp(value("DXF/Arrow","0").toInt(),0,2);
    result.dxf_precision=std::clamp(value("DXF/Precision","2").toInt(),0,8);
    result.dxf_text_size=std::clamp(value("DXF/TextSize","2.5").toDouble(),.01,10000.);
    result.dxf_arrow_size=std::clamp(value("DXF/ArrowSize","2.5").toDouble(),.01,10000.);
    result.drawing_view_style=value("Drawing/ViewDisplayStyle","hidden_edges");
    result.drawing_view_orientation=value("Drawing/ViewOrientation","isometric");
    {bool valid{};const int decimals=value("Drawing/DimensionDecimalPlaces","3").toInt(&valid);
        result.drawing_dimension_decimal_places=valid?std::clamp(decimals,0,12):3;}
    if(!QStringList{"front","back","left","right","top","bottom","isometric"}.contains(result.drawing_view_orientation))
        result.drawing_view_orientation="isometric";
    result.drawing_tangent_edges=value("Drawing/TangentEdges","hidden");
    if(!QStringList{"visible","thin","hidden"}.contains(result.drawing_tangent_edges))result.drawing_tangent_edges="hidden";
    result.drawing_view_properties_after_placement=value("Drawing/PropertiesAfterPlacement","true")=="true";
    if (!QStringList{"visible_edges", "hidden_edges", "shaded_with_edges", "shaded"}.contains(result.drawing_view_style))
        result.drawing_view_style = "hidden_edges";
    QFile translations(QDir(result.resolved_paths.value("Localization"))
                           .absoluteFilePath(result.language + ".ini"));
    if (translations.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream stream(&translations);
        QString section;
        while (!stream.atEnd()) {
            const QString line = stream.readLine().trimmed();
            if (line.startsWith('[') && line.endsWith(']')) {
                section = line.mid(1, line.size() - 2);
                continue;
            }
            const int equals = line.indexOf('=');
            if (equals <= 0 || line.trimmed().startsWith('[') ||
                line.trimmed().startsWith('#') || line.trimmed().startsWith(';')) {
                continue;
            }
            auto* messages = section == "Translations" ? &result.translations
                : section == "QtTranslations" ? &result.qt_translations : nullptr;
            if (messages) messages->insert(
                line.left(equals).trimmed(), line.mid(equals + 1).trimmed());
        }
    }
    // JSON preserves leading spaces, multiline text and '=' in source keys.
    QFile supplemental(QDir(result.resolved_paths.value("Localization"))
        .absoluteFilePath(result.language + ".qt.json"));
    if (supplemental.open(QIODevice::ReadOnly)) {
        const auto messages = QJsonDocument::fromJson(supplemental.readAll()).object();
        for (auto it = messages.begin(); it != messages.end(); ++it)
            if (it.value().isString()) result.qt_translations.insert(it.key(), it.value().toString());
    }

    const auto source_label = [&result](const QString& id, const QString& fallback) {
        return result.text(QStringLiteral("file_manager.source.") + id, fallback);
    };
    const QString config_directory = QFileInfo(result.config_path).absolutePath();
    const QString factory_directory = QFileInfo(result.base_config_path).absolutePath();
    QList<FileManagerSource> factory_sources;
    const auto add_factory_source = [&](const QString& id, const QString& fallback,
                                        const QString& configured, const QString& resolved) {
        factory_sources.push_back({
            id, source_label(id, fallback), configured, resolved, true,
            id!="manufacturers" && id!="directory_prototypes" && id!="sketch_equations", true});
    };
    add_factory_source("formats", QStringLiteral("Formáty ZIMA-CAD"),
        QStringLiteral("formats"), result.resolved_paths.value("Formats"));
    add_factory_source("materials", QStringLiteral("Materiály ZIMA-CAD"),
        QStringLiteral("materials"), result.resolved_paths.value("Materials"));
    add_factory_source("sketch_equations", QStringLiteral("Sketch equations"),
        result.configured_paths.value("SketchEquations"), result.resolved_paths.value("SketchEquations"));
    add_factory_source("symbols", QStringLiteral("Symboly ZIMA-CAD"),
        QStringLiteral("symbols"), result.resolved_paths.value("Symbols"));
    add_factory_source("templates", QStringLiteral("Šablony ZIMA-CAD"),
        QStringLiteral("templates"), result.resolved_paths.value("Templates"));
    add_factory_source("directory_prototypes", QStringLiteral("Folder templates"),
        result.configured_paths.value("DirectoryPrototypes"), result.resolved_paths.value("DirectoryPrototypes"));
    add_factory_source("sheet_metal", QStringLiteral("Plechové prvky"),
        QStringLiteral("lib/01-ZIMA-CAD/01-SHEETMETAL"), QDir(factory_directory).absoluteFilePath("lib/01-ZIMA-CAD/01-SHEETMETAL"));
    add_factory_source("native", QStringLiteral("Nativní knihovna ZIMA-CAD"),
        QStringLiteral("lib/01-ZIMA-CAD/02-NATIVE"), QDir(factory_directory).absoluteFilePath("lib/01-ZIMA-CAD/02-NATIVE"));
    // The starter categories ship in the runtime. The editable library survives
    // version switches alongside the user's shared configuration.
    const auto library_config=installed?QFileInfo(qpath(installed->config)).absolutePath():factory_directory;
    const QDir shared(library_config);
    // An editable library may contain private files. Never move or re-seed it on upgrade.
    const QString vendors=installed && !shared.exists("lib/03-MANUFACTURERS") &&
        QFileInfo(shared.filePath("lib/05-MANUFACTURERS")).isDir()
        ? QStringLiteral("lib/05-MANUFACTURERS") : QStringLiteral("lib/03-MANUFACTURERS");
    add_factory_source("manufacturers", QStringLiteral("Manufacturer libraries"),
        vendors, shared.absoluteFilePath(vendors));
    const QMap<QString,QString> old_roots{{"manufacturers","lib/05-MANUFACTURERS"},
        {"native","lib/02-NATIVE"},{"engineering_tables","lib/03-ENGINEERING-TABLES"},
        {"sheet_metal","lib/01-SHEETMETAL"}};
    add_factory_source("engineering_tables", QStringLiteral("Strojnické tabulky"),
        QStringLiteral("lib/02-ENGINEERING-TABLES"), QDir(factory_directory).absoluteFilePath("lib/02-ENGINEERING-TABLES"));
    add_factory_source("documentation", QStringLiteral("Guides"),
        QStringLiteral("../www/0300-documentation"),
        QDir::cleanPath(QDir(factory_directory).absoluteFilePath("../www/0300-documentation")));
    const auto identities = QJsonDocument::fromJson(value("FileManager/Identities",QString{}).toUtf8()).array();
    for(const auto& item:identities){
        const auto obj=item.toObject();
        StorageIdentity identity{obj.value("id").toString(),obj.value("name").toString(),obj.value("company").toString()};
        if(!identity.id.isEmpty()&&!identity.name.trimmed().isEmpty())
            result.file_manager.identities.push_back(identity);
    }
    const QString encoded_sources = value("FileManager/Sources", QString{});
    if (!encoded_sources.isEmpty()) {
        const auto array = QJsonDocument::fromJson(encoded_sources.toUtf8()).array();
        for (const auto& entry : array) {
            const auto object = entry.toObject();
            FileManagerSource source;
            source.id = object.value("id").toString();
            source.name = object.value("name").toString();
            source.path = object.value("path").toString();
            source.enabled = object.value("enabled").toBool(true);
            source.read_only = object.value("readOnly").toBool(true);
            source.part_library = object.value("partLibrary").toBool(false);
            source.storage_identity = object.value("identity").toString();
            source.storage = object.value("storage").toBool(false);
            source.factory = object.value("factory").toBool(false);
            if (source.id.isEmpty() || source.path.trimmed().isEmpty()) continue;
            if (source.factory) source.name = source_label(source.id, source.id);
            source.resolved_path = QDir::isAbsolutePath(source.path)
                ? QDir::cleanPath(source.path)
                : QDir(config_directory).absoluteFilePath(source.path);
            const auto factory=std::ranges::find(factory_sources,source.id,&FileManagerSource::id);
            if(source.factory&&factory!=factory_sources.end()) {
                const bool legacy_catalog=source.id=="manufacturers"&&
                    factory_path(source.path,source.resolved_path,"lib/04-MANUFACTURERS");
                const auto old=old_roots.value(source.id);
                const bool moved=!old.isEmpty()&&factory_path(source.path,source.resolved_path,old);
                if(source.id=="directory_prototypes"||source.id=="sketch_equations"||legacy_catalog||moved||
                   (source.id=="manufacturers"&&factory_path(source.path,source.resolved_path,"lib/03-MANUFACTURERS"))||
                   factory_path(source.path,source.resolved_path,factory->path)){
                    source.path=factory->path;
                    source.resolved_path=factory->resolved_path;
                    // The retired factory path described a locked runtime directory.
                    // Resolve it consistently even before the user saves Settings.
                    if(legacy_catalog)source.read_only=factory->read_only;
                }
            }
            if(source.factory_part_library())source.read_only=true;
            result.file_manager.sources.push_back(std::move(source));
        }
    }
    // A user source list from an older version must acquire newly shipped
    // factory roots. Preserve existing order, disabled states and custom rows.
    auto& sources=result.file_manager.sources;
    for(const auto& source:factory_sources) {
        if(std::ranges::find(sources,source.id,&FileManagerSource::id)!=sources.end())continue;
        if(source.id=="directory_prototypes") {
            const auto templates=std::ranges::find(sources,QStringLiteral("templates"),&FileManagerSource::id);
            if(templates!=sources.end()){sources.insert(templates+1,source);continue;}
        }
        sources.push_back(source);
    }
    result.file_manager.company_name = value("FileManager/CompanyName", "ZIMA-Engineering");
    result.file_manager.backup_targets = value("FileManager/BackupTargets", QString{});
    QString logo_origin;
    const auto logo = value("FileManager/CompanyLogo", QString{}, &logo_origin);
    if (!logo.isEmpty()) result.file_manager.company_logo = resolved_path(logo_origin, logo);
    result.file_manager.company_website = value("FileManager/CompanyWebsite", "https://zima-engineering.cz");
    result.file_manager.default_view = value("FileManager/DefaultView", "files").toLower();
    if (!QStringList{"overview", "files"}.contains(result.file_manager.default_view))
        result.file_manager.default_view = "files";
    bool thumbnail_ok = false;
    result.file_manager.thumbnail_size = value("FileManager/ThumbnailSize", "144").toInt(&thumbnail_ok);
    if (!thumbnail_ok) result.file_manager.thumbnail_size = 144;
    result.file_manager.thumbnail_size = std::clamp(result.file_manager.thumbnail_size, 64, 256);
    result.file_manager.show_hidden = value("FileManager/ShowHidden", "false").toLower() == "true";
    for(auto it=layers.rbegin();it!=layers.rend();++it)if((*it)->contains("FileManager/HiddenPatterns")){result.file_manager.hidden_patterns=(*it)->value("FileManager/HiddenPatterns").toStringList();break;}
    return result;
}

QString ApplicationSettings::text(
    const QString& key, const QString& fallback) const {
    return translations.value(key, fallback);
}

static bool save_values(const QString& config_path, const QMap<QString, QVariant>& values, QString* error) {
    const QFileInfo target_info(config_path);
    if (!target_info.absoluteDir().exists() &&
        !QDir().mkpath(target_info.absolutePath())) {
        if (error != nullptr) {
            *error = QObject::tr("Konfigurační adresář nelze vytvořit: %1")
                         .arg(target_info.absolutePath());
        }
        return false;
    }

    QString temporary_path;
    {
        QTemporaryFile temporary(target_info.absolutePath() + QStringLiteral("/.") +
            target_info.fileName() + QStringLiteral(".XXXXXX.tmp"));
        if (!temporary.open()) {
            if (error != nullptr) *error = QObject::tr("Dočasný konfigurační soubor nelze vytvořit: %1").arg(config_path);
            return false;
        }
        temporary_path = temporary.fileName();
        temporary.setAutoRemove(false);
        // Destroy the native temporary handle before QSettings writes this file.
    }
    const auto cleanup = qScopeGuard([&] { QFile::remove(temporary_path); });

    QSettings output(temporary_path, QSettings::IniFormat);
    // Only this disposable staging file may be written directly. The actual
    // user configuration is replaced atomically by QSaveFile below.
    output.setAtomicSyncRequired(false);
    if (QFileInfo::exists(config_path)) {
        QSettings source(config_path, QSettings::IniFormat);
        for (const auto& key : source.allKeys())
            output.setValue(key, source.value(key));
    }
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        output.setValue(it.key(), it.value());
    output.sync();
    if (output.status() != QSettings::NoError) {
        if (error != nullptr) {
            *error = QObject::tr("Konfiguraci nelze připravit: %1")
                         .arg(config_path);
        }
        QFile::remove(temporary_path);
        return false;
    }

    QFile temporary_file(temporary_path);
    if (!temporary_file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) {
            *error = QObject::tr("Konfiguraci nelze ověřit: %1")
                         .arg(config_path);
        }
        QFile::remove(temporary_path);
        return false;
    }
    const QByteArray contents = temporary_file.readAll();
    temporary_file.close();
    QSettings validator(temporary_path, QSettings::IniFormat);
    if (validator.status() != QSettings::NoError) {
        if (error != nullptr) {
            *error = QObject::tr("Konfigurace není platný INI soubor: %1")
                         .arg(config_path);
        }
        QFile::remove(temporary_path);
        return false;
    }

    QSaveFile replacement(config_path);
    if (!replacement.open(QIODevice::WriteOnly) ||
        replacement.write(contents) != contents.size() ||
        !replacement.commit()) {
        QFile::remove(temporary_path);
        if (error != nullptr) {
            *error = QObject::tr("Konfiguraci nelze atomicky uložit: %1")
                         .arg(config_path);
        }
        return false;
    }
    return true;
}

bool ApplicationSettings::save(QString* error) const {
    for(const auto& folder:{drawing_pdf_directory,drawing_dxf_directory})if(folder.trimmed().isEmpty()||QDir::isAbsolutePath(QDir::fromNativeSeparators(folder))||folder.contains(':')) {
        if(error)*error=QObject::tr("Složka rychlého exportu musí být relativní k výkresu.");return false;
    }
    try {zima::document::validate_sheet_cut_tolerance(sheet_cut_tolerance);sweep_precision_defaults.validate();}
    catch(const std::exception& issue){if(error)*error=QObject::tr(issue.what());return false;}
    QJsonArray identities;
    for(const auto& identity:file_manager.identities)
        identities.append(QJsonObject{{"id",identity.id},{"name",identity.name},{"company",identity.company}});
    QJsonArray file_manager_sources;
    for (const auto& source : file_manager.sources) {
        QJsonObject object;
        object.insert("id", source.id);
        object.insert("name", source.name);
        object.insert("path", QDir::fromNativeSeparators(source.path));
        object.insert("enabled", source.enabled);
        object.insert("readOnly", source.read_only);
        if(source.part_library)object.insert("partLibrary",true);
        object.insert("factory", source.factory);
        if(!source.storage_identity.isEmpty())object.insert("identity",source.storage_identity);
        if(source.storage)object.insert("storage",true);
        file_manager_sources.push_back(object);
    }
    QMap<QString, QVariant> common{
        {"Controllers/Preferences",controller::encode(controllers)},
        {"Drawing/PdfDirectory",drawing_pdf_directory},
        {"Drawing/DxfDirectory",drawing_dxf_directory},
        {"DXF/Template",dxf_template},{"DXF/Ortho",dxf_ortho},{"DXF/Snap",dxf_snap},
        {"DXF/Arrow",dxf_arrow},{"DXF/Precision",dxf_precision},
        {"DXF/TextSize",dxf_text_size},{"DXF/ArrowSize",dxf_arrow_size},
        {"Drawing/ViewDisplayStyle",drawing_view_style},
        {"Drawing/ViewOrientation",drawing_view_orientation},
        {"Drawing/DimensionDecimalPlaces",QString::number(std::clamp(drawing_dimension_decimal_places,0,12))},
        {"Drawing/TangentEdges",drawing_tangent_edges},
        {"Drawing/PropertiesAfterPlacement",drawing_view_properties_after_placement?"true":"false"},
        {"Application/Language", language}, {"Application/Theme", theme=="dark"?"dark":"light"},
        {"Browser/HomePage",browser.home},{"Browser/OpenOnStartup",browser.open_on_start},
        {"Browser/AskDownloadPath",browser.ask_download_path},
        {"Browser/BlockThirdPartyCookies",browser.block_third_party_cookies},
        {"Browser/SavePasswords",browser.save_passwords},{"Browser/AutofillPasswords",browser.autofill_passwords},
        {"FileManager/Identities",QString::fromUtf8(QJsonDocument(identities).toJson(QJsonDocument::Compact))},
        {"FileManager/Sources",QString::fromUtf8(QJsonDocument(file_manager_sources).toJson(QJsonDocument::Compact))},
        {"FileManager/CompanyName",file_manager.company_name},
        {"FileManager/CompanyLogo",file_manager.company_logo},
        {"FileManager/CompanyWebsite",file_manager.company_website},
        {"FileManager/DefaultView",file_manager.default_view},
        {"FileManager/ThumbnailSize",file_manager.thumbnail_size},
        {"FileManager/ShowHidden",file_manager.show_hidden},
        {"FileManager/HiddenPatterns",file_manager.hidden_patterns},
        {"Application/UseISOFont", use_iso_application_font},
        {"Application/Vladimir", vladimir ? "YES" : "NO"},
        {"Application/CadRain", cad_rain ? "YES" : "NO"},
        {"Application/CadRainMinutes",cad_rain_minutes},
        {"Dimensions/ToleranceLayout", stacked_tolerances ? "stacked" : "inline"},
        {"Dimensions/ToleranceParentheses", tolerance_parentheses},
        {"Sketcher/EditNewDimension", edit_new_sketch_dimension},
        {"Sketcher/ViewConfirmation", sketch_view_confirmation},
        {"DocumentNames/Uppercase", document_naming.uppercase},
        {"DocumentNames/RemoveDiacritics", document_naming.remove_diacritics},
        {"DocumentNames/ReplaceSpaces", document_naming.replace_spaces},
        {"SheetMetal/CutTolerance",sheet_cut_tolerance},
        {"SheetMetal/FlatVariantSuffix",sheet_flat_variant_suffix},
        {"SheetMetal/UseBendingTables",bending_tables_enabled},
        {"SheetMetal/BendingMaterialGroup",bending_material_group},
        {"SweepPrecision/Sweep2D",sweep_precision_defaults.sweep2d},
        {"SweepPrecision/Sweep3D",sweep_precision_defaults.sweep3d},
        {"SweepPrecision/HelicalSweep",sweep_precision_defaults.helical},
        {"Templates/Part", part_template}, {"Templates/Assembly", assembly_template},
        {"Templates/Skeleton", skeleton_template}, {"Templates/Drawing", drawing_template}};
    if(!file_manager.backup_targets.isEmpty())
        common.insert("FileManager/BackupTargets",file_manager.backup_targets);
    for (auto it = units.cbegin(); it != units.cend(); ++it) common.insert("Units/" + it.key(), it.value());
    QMap<QString, QVariant> paths;
    for (auto it = configured_paths.cbegin(); it != configured_paths.cend(); ++it) {
        if (!installation_root.isEmpty() && it.value() == initial_configured_paths.value(it.key())) continue;
        auto path = QDir::fromNativeSeparators(it.value().trimmed());
        if (!platform_config_path.isEmpty() && !path.isEmpty() && !QDir::isAbsolutePath(path))
            path = QDir(QFileInfo(platform_config_path).absolutePath()).relativeFilePath(resolved_path(config_path, path));
        paths.insert(path_setting_key(it.key()), path);
    }
    if (platform_config_path.isEmpty()) common.insert(paths);
    if (platform_config_path.isEmpty() || paths.isEmpty()) return save_values(config_path, common, error);
    const bool existed = QFileInfo::exists(platform_config_path);
    QByteArray previous;
    if (existed) {
        QFile input(platform_config_path);
        if (!input.open(QIODevice::ReadOnly)) {
            if (error) *error = QObject::tr("Konfiguraci cest nelze přečíst: %1").arg(platform_config_path);
            return false;
        }
        previous = input.readAll();
        if (input.error() != QFile::NoError) return false;
    }
    if (!save_values(platform_config_path, paths, error)) return false;
    if (save_values(config_path, common, error)) return true;
    // A failed OK must not leave only the path half of the edit committed.
    bool restored = false;
    if (existed) {
        QSaveFile restore(platform_config_path);
        restored = restore.open(QIODevice::WriteOnly) && restore.write(previous) == previous.size() && restore.commit();
    } else restored = QFile::remove(platform_config_path);
    if (!restored && error) *error += QObject::tr("\nZměny cest nelze vrátit: %1").arg(platform_config_path);
    return false;
}

void apply_application_translations(QApplication& application,
    const ApplicationSettings& settings) {
    application.setProperty("zimaLanguage",settings.language);
    application.setLayoutDirection(settings.language=="ar"||settings.language=="fa"||settings.language=="he"
        ? Qt::RightToLeft : Qt::LeftToRight);
    constexpr auto name = "zimaIniTranslator";
    if (auto* previous = application.findChild<QTranslator*>(
            name, Qt::FindDirectChildrenOnly)) {
        application.removeTranslator(previous);
        delete previous;
    }
    auto* translator = new IniTranslator(settings.qt_translations, &application);
    translator->setObjectName(name);
    application.installTranslator(translator);
}

void apply_application_appearance(QApplication& application,const ApplicationSettings& settings) {
    if(!application.property("zimaFusionStyle").toBool()) {
        application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        application.setProperty("zimaFusionStyle",true);
    }
    const bool dark=settings.theme=="dark";
#if QT_VERSION >= QT_VERSION_CHECK(6,8,0)
    application.styleHints()->setColorScheme(dark?Qt::ColorScheme::Dark:Qt::ColorScheme::Light);
#endif
    QPalette palette;
    const auto set=[&](QPalette::ColorRole role,const char* light,const char* night) {
        palette.setColor(QPalette::All,role,QColor(dark?night:light));
    };
    set(QPalette::Window,"#f0f0f0","#292d32");set(QPalette::WindowText,"#202428","#e6edf3");
    set(QPalette::Base,"#ffffff","#1e2227");set(QPalette::AlternateBase,"#f3f5f7","#252a30");
    set(QPalette::Text,"#202428","#e6edf3");set(QPalette::Button,"#e6e9ed","#343a42");
    set(QPalette::ButtonText,"#202428","#e6edf3");set(QPalette::BrightText,"#b00020","#ff8080");
    set(QPalette::ToolTipBase,"#fffbe5","#343a42");set(QPalette::ToolTipText,"#202428","#e6edf3");
    set(QPalette::Highlight,"#00a6ce","#00a6ce");set(QPalette::HighlightedText,"#102027","#102027");
    set(QPalette::Link,"#005fb8","#62b5ff");set(QPalette::LinkVisited,"#7544a0","#c6a0ee");
    set(QPalette::PlaceholderText,"#686e76","#a1aab4");
    set(QPalette::Light,"#ffffff","#505862");set(QPalette::Midlight,"#f7f8fa","#414850");
    set(QPalette::Mid,"#b4bac2","#252a30");set(QPalette::Dark,"#7b838c","#171a1e");
    set(QPalette::Shadow,"#42484f","#080a0c");
#if QT_VERSION >= QT_VERSION_CHECK(6,6,0)
    set(QPalette::Accent,"#00a6ce","#00a6ce");
#endif
    for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText,QPalette::PlaceholderText})
        palette.setColor(QPalette::Disabled,role,QColor(dark?"#85909d":"#747d88"));
    palette.setColor(QPalette::Disabled,QPalette::Highlight,QColor(dark?"#46535f":"#c9d0d8"));
    application.setPalette(palette);
    // Stylesheets retain a resolved palette from their initial polish.
    // Reapply the existing rules so open strips and Properties adopt the theme.
    for(auto* widget:application.allWidgets()) {
        if(widget->objectName()==QStringLiteral("documentKindButton"))
            widget->setStyleSheet(document_kind_button_style(palette));
        else if(!widget->styleSheet().isEmpty()&&
           (qobject_cast<QToolBar*>(widget)||widget->property("zimaPropertiesSubWindow").toBool()||
            widget->objectName()==QStringLiteral("applicationModeSelector")))
            widget->setStyleSheet(widget->styleSheet());
    }
}

void apply_application_font(QApplication& application,
    const ApplicationSettings& settings) {
    application.setProperty("zimaStackedTolerances",settings.stacked_tolerances);
    application.setProperty("zimaToleranceParentheses",settings.tolerance_parentheses);
    for(auto* widget:application.allWidgets())widget->update();
    const auto iso = zima::technical_font_family();
    auto font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    if (!iso.isEmpty()) {
        if (settings.use_iso_application_font) {
            font.setFamily(iso);
            font.setWeight(QFont::DemiBold);
        } else {
            // Qt can prefer a concrete fallback over a generic "Sans Serif".
            // Resolve the platform alias before adding the technical font.
            auto families = font.families();
            const auto systemFamily = QFontInfo(font).family();
            if (!systemFamily.isEmpty() && families.value(0) != systemFamily)
                families.prepend(systemFamily);
            if (!families.contains(iso)) families.push_back(iso);
            font.setFamilies(families);
        }
    }
    application.setFont(font);
    // Workspace windows copy the application font before creating children.
    for (auto* window : application.topLevelWidgets())
        if (window->property("instanceWorkingDirectory").isValid())
            window->setFont(font);
}

}  // namespace zima::app
