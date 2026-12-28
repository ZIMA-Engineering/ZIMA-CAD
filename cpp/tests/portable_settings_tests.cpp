#include "../app/application_settings.hpp"
#include "../cli/settings.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>
#include <sstream>
#include <stdexcept>

void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
void write(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "fixture write failed");
}
QByteArray read(const QString& path) { QFile f(path); require(f.open(QIODevice::ReadOnly), "fixture read failed"); return f.readAll(); }
QString native_test_path(const QString& path) {
    const auto value=std::filesystem::weakly_canonical(std::filesystem::u8path(path.toUtf8().toStdString())).generic_u8string();
    return QString::fromUtf8(reinterpret_cast<const char*>(value.data()),qsizetype(value.size()));
}
#include "portable_factory_sources_contract.hpp"
void verify_development_configuration() {
    QTemporaryDir fixture;
    require(fixture.isValid(), "Cannot create development settings fixture");
    const QString source=fixture.filePath("source"),runtime=source+"/build/release/command-audit-runtime";
    const QString executable=runtime+"/zima-cad-cpp.exe",base=source+"/config/config.ini";
    write(source+"/cpp/CMakeLists.txt","project(fixture)\n");write(source+"/VERSION","2026121101\n");
    write(executable,"fixture");
    write(base,"[Application]\nLanguage=cs\n[Paths]\nTemplates=templates\nLocalization=localization\nWorkingDirectory=../Projects\n"
               "[FileManager]\nCompanyLogo=art/company.svg\n");
    write(source+"/config/templates/START_PART_mm.prtz","authored template");
    write(runtime+"/config/config.ini","[Application]\nLanguage=en\n[Paths]\nTemplates=templates\n");
    const QString project=fixture.filePath("project"),other=fixture.filePath("other");
    QDir().mkpath(project);QDir().mkpath(other);
    const QString original=QDir::currentPath();
    struct RestoreDirectory { QString path; ~RestoreDirectory(){QDir::setCurrent(path);} } restore{original};
    for (const auto& cwd : QStringList{source,runtime,project,other}) {
        require(QDir::setCurrent(cwd),"Cannot change fixture startup directory");
        const auto loaded=zima::app::ApplicationSettings::load(project,executable);
        require(loaded.base_config_path==QFileInfo(base).canonicalFilePath() && loaded.language=="cs",
                "Development binary selected a project or incomplete runtime configuration");
        require(QFileInfo(QDir(loaded.resolved_paths.value("Templates")).filePath(loaded.part_template)).isFile(),
                "Development template disappeared after a startup directory change");
        require(QDir::cleanPath(loaded.resolved_paths.value("WorkingDirectory"))==source+"/Projects",
                "Development working directory lost its configuration anchor");
    }
    write(project+"/config.ini","[Application]\nLanguage=de\n[Paths]\nTemplates=custom-templates\n");
    auto overridden=zima::app::ApplicationSettings::load(project,executable);
    require(overridden.file_manager.company_logo==source+"/config/art/company.svg" &&
            overridden.default_company_logo()==source+"/config/branding/company-logo.svg",
            "A project configuration redirected an inherited or default company logo");
    require(overridden.language=="de" && overridden.local_config_path==QFileInfo(project+"/config.ini").canonicalFilePath() &&
            overridden.resolved_paths.value("Templates")==project+"/custom-templates",
            "Project overrides were replaced by development defaults");
    require(!QFileInfo(QDir(overridden.resolved_paths.value("Templates")).filePath(overridden.part_template)).exists(),
            "A missing explicitly configured template silently fell back to a different definition");
    const auto next=zima::app::ApplicationSettings::load(other,executable);
    require(next.language=="cs" && next.local_config_path.isEmpty(),"Previous project settings leaked into the next directory");
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    try {
        verify_development_configuration();
        verify_portable_factory_sources();
        const QString sample=QString::fromUtf8("  Příruba   čelní.PRTZ  ");
        require(zima::DocumentNaming{}.normalize(sample)==sample,"Absent naming settings changed a name");
        const zima::DocumentNaming naming{true,true,true};
        require(naming.normalize(QString::fromUtf8("  Příruba   čelní.PRTZ"))=="PRIRUBA_CELNI.prtz","Combined naming policy or native suffix failed");
        require(naming.normalize(QString::fromUtf8("Pr\u030ci\u0301ruba"))=="PRIRUBA","Decomposed Unicode diacritics were not removed");
        require(zima::DocumentNaming{false,true,false}.normalize(QString::fromUtf8("Čelní díl"))=="Celni dil","Independent diacritics option failed");
        require(zima::DocumentNaming{true,false,false}.normalize(QString::fromUtf8("Čelní díl"))==QString::fromUtf8("ČELNÍ DÍL"),"Independent uppercase option failed");
        require(zima::DocumentNaming{false,false,true}.normalize("  front   part  ")=="front_part","Independent whitespace option failed");
        QTemporaryDir temporary; require(temporary.isValid(), "temporary directory unavailable");
        const auto root = native_test_path(temporary.path()) + "/portable space";
#ifdef _WIN32
        const auto platform = QStringLiteral("windows"); const auto executable_name = QStringLiteral("/zima-cad-cpp.exe");
#else
        const auto platform = QStringLiteral("linux"); const auto executable_name = QStringLiteral("/bin/zima-cad-cpp");
#endif
        const auto runtime = root + "/" + platform + "/2026091501";
        const auto exe = runtime + executable_name;
        const auto factory = runtime + "/config/config.ini";
        write(root + "/launcher.ini", "[launcher]\n"); write(runtime + "/version.json", "{}\n"); write(exe, "fixture");
        write(factory, "[Application]\nTheme=light\n");
        QDir().mkpath(root + "/Projects");
        require(zima::app::ApplicationSettings{}.language=="en"&&
            zima::app::ApplicationSettings::load(root+"/Projects",exe).language=="en",
            "First launch without a language must default to English");
        const QByteArray factory_bytes("[Application]\nLanguage=en\n[Paths]\nTemplates=templates\n[Units]\nLength=mm\n[SheetMetal]\nCutTolerance=0.05\n");
        write(factory, factory_bytes);
        write(root + "/config/config.ini", "[Application]\nLanguage=de\n[Units]\nLength=cm\n[SheetMetal]\nCutTolerance=0.025\n");
        write(root + "/config/" + platform + "/config.ini", "[Paths]\nTemplates=../my-templates\n");
        QDir().mkpath(root + "/Projects");
        auto settings = zima::app::ApplicationSettings::load(root + "/Projects", exe);
        require(settings.vladimir,"Missing Vladimir setting must default to YES");
        require(settings.drawing_dimension_decimal_places==3,"Missing Drawing precision must default to three places");
        {
            const auto path=root+"/config/"+platform+"/config.ini";
            for(int precision:{0,2,3,6,12}) {
                auto pending=zima::app::ApplicationSettings::load(root+"/Projects",exe);
                pending.drawing_dimension_decimal_places=precision;QString error;
                require(pending.save(&error),"Drawing precision save failed");
                require(zima::app::ApplicationSettings::load(root+"/Projects",exe).drawing_dimension_decimal_places==precision,
                        "Global Drawing precision did not survive reopen");
            }
            QSettings saved(path,QSettings::IniFormat);saved.remove("Drawing/DimensionDecimalPlaces");saved.sync();
        }
        {
            QSettings shared(root + "/config/config.ini",QSettings::IniFormat);
            shared.setValue("Application/Vladimir","NO");shared.sync();
            require(!zima::app::ApplicationSettings::load(root + "/Projects",exe).vladimir,"Vladimir NO was ignored");
            shared.setValue("Application/Vladimir","yes");shared.sync();
            require(zima::app::ApplicationSettings::load(root + "/Projects",exe).vladimir,"Vladimir YES was ignored");
            shared.remove("Application/Vladimir");shared.sync();
        }
        require(settings.language == "de" && settings.units["Length"] == "cm", "common overrides lost");
        require(QDir::cleanPath(settings.resolved_paths["Templates"]) == root + "/config/my-templates", "platform-relative path wrong");
        require(settings.resolved_paths["WorkingDirectory"] == root + "/Projects", "portable project default wrong");
        require(settings.resolved_paths["CamTools"].endsWith("/config/lib/01-ZIMA-CAD/03-CAM/Tools"),"CAM library default lost its factory configuration anchor");
        for(const auto* retired:{"lib/05-CAM/","lib/04-CAM/"}){
            QSettings previous(root+"/config/config.ini",QSettings::IniFormat);
            previous.setValue("Paths/Forms","lib/01-SHEETMETAL/01-FORM");
            previous.setValue("Paths/Bending","lib/01-SHEETMETAL/02-BENDING");
            for(const auto* kind:{"Tools","Machines","Fixtures"})
                previous.setValue(QString("CAM/%1Directory").arg(kind),QString(retired)+kind);
            previous.sync();
            const auto migrated=zima::app::ApplicationSettings::load(root+"/Projects",exe);
            require(migrated.resolved_paths.value("Forms")==runtime+"/config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM"&&
                    migrated.resolved_paths.value("Bending")==runtime+"/config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING",
                    "Sheet metal defaults did not follow the relocated factory library");
            previous.remove("Paths/Forms");
            previous.remove("Paths/Bending");
            for(const auto* kind:{"Tools","Machines","Fixtures"}){
                require(migrated.resolved_paths.value(QString("Cam")+kind)==runtime+"/config/lib/01-ZIMA-CAD/03-CAM/"+kind,
                        "Old CAM default did not follow renumbered runtime");
                previous.remove(QString("CAM/%1Directory").arg(kind));
            }
            previous.sync();
        }
        {
            QSettings config(root+"/config/"+platform+"/config.ini",QSettings::IniFormat);
            config.setValue("CAM/ToolsDirectory","../custom-tools");config.sync();
            auto cam=zima::app::ApplicationSettings::load(root+"/Projects",exe);
            require(QDir::cleanPath(cam.resolved_paths["CamTools"])==root+"/config/custom-tools","CAM library override is not relative to its configuration");
            cam.configured_paths["CamTools"]="../shared-tools";QString error;
            require(cam.save(&error),"CAM library path save failed");
            auto reopened=zima::app::ApplicationSettings::load(root+"/Projects",exe);
            require(QDir::cleanPath(reopened.resolved_paths["CamTools"])==root+"/shared-tools","CAM library path changed after reopen");
            QSettings saved_cam(root+"/config/"+platform+"/config.ini",QSettings::IniFormat);
            require(saved_cam.contains("CAM/ToolsDirectory")&&!saved_cam.contains("Paths/CamTools"),"CAM path was saved outside its section");
            saved_cam.remove("CAM/ToolsDirectory");saved_cam.sync();
        }
        // Release factory config resolves the receiving user's home, not the build host.
        write(factory, factory_bytes + "[Paths]\nWorkingDirectory=~\n");
        require(zima::app::ApplicationSettings::load(root + "/Projects", exe).resolved_paths["WorkingDirectory"] == QDir::homePath(), "release home default wrong");
        {
            QSettings overrides(root + "/config/" + platform + "/config.ini", QSettings::IniFormat);
            overrides.setValue("Paths/WorkingDirectory", "../user-projects"); overrides.sync();
            require(QDir::cleanPath(zima::app::ApplicationSettings::load(root + "/Projects", exe).resolved_paths["WorkingDirectory"]) == root + "/config/user-projects", "home default replaced user override");
            overrides.remove("Paths/WorkingDirectory"); overrides.sync();
        }
        write(factory, factory_bytes);
        const auto cli = zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()), std::filesystem::u8path((root + "/Projects").toStdString()), {});
        require(cli.documents.units.at("Length") == "cm", "CLI/common settings differ");
        require(settings.sweep_precision_defaults.sweep2d==.001&&settings.sweep_precision_defaults.sweep3d==.001&&
            settings.sweep_precision_defaults.helical==.1&&cli.documents.sweep_precision_defaults.helical==.1,
            "Missing sweep settings lost factory defaults");
        {
            QSettings values(root+"/config/config.ini",QSettings::IniFormat);
            values.setValue("SweepPrecision/Sweep2D",.02);values.setValue("SweepPrecision/Sweep3D",.03);
            values.setValue("SweepPrecision/HelicalSweep",.5);values.sync();
            const auto gui=zima::app::ApplicationSettings::load(root+"/Projects",exe);
            const auto console=zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()),std::filesystem::u8path((root+"/Projects").toStdString()),{});
            require(gui.sweep_precision_defaults.sweep2d==.02&&gui.sweep_precision_defaults.sweep3d==.03&&gui.sweep_precision_defaults.helical==.5&&
                console.documents.sweep_precision_defaults.sweep2d==.02&&console.documents.sweep_precision_defaults.sweep3d==.03&&console.documents.sweep_precision_defaults.helical==.5,
                "GUI/CLI configured sweep defaults differ");
        }
        require(settings.document_naming.normalize(sample)==sample&&cli.documents.normalize_document_name(sample.toStdString())==sample.toStdString(),"Missing configuration enabled name conversion");
        {
            QSettings names(root+"/config/config.ini",QSettings::IniFormat);
            for(const auto* key:{"Uppercase","RemoveDiacritics","ReplaceSpaces"})names.setValue(QString("DocumentNames/")+key,true);
            names.sync();
            const auto gui_names=zima::app::ApplicationSettings::load(root+"/Projects",exe);
            const auto cli_names=zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()),std::filesystem::u8path((root+"/Projects").toStdString()),{});
            require(gui_names.document_naming.normalize(sample)=="PRIRUBA_CELNI.prtz"&&cli_names.documents.normalize_document_name(sample.toStdString())=="PRIRUBA_CELNI.prtz","GUI/CLI naming configuration differs");
        }
        require(settings.sheet_cut_tolerance==.025&&cli.documents.templates.sheet_cut_tolerance==.025,
            "GUI/CLI Sheet Cut default layers differ");
        const auto platform_before = read(root + "/config/" + platform + "/config.ini");
        require(settings.sheet_flat_variant_suffix=="_flat","Missing flat variant suffix default");
        settings.sheet_flat_variant_suffix="_developed";
        settings.language = "fr";settings.sheet_cut_tolerance=.075;settings.vladimir=false; QString error;
        require(settings.drawing_view_style=="hidden_edges"&&settings.drawing_pdf_directory=="pdf"&&settings.drawing_dxf_directory=="export","Drawing defaults are missing");
        settings.drawing_pdf_directory="output/pdf";settings.drawing_dxf_directory="output/dxf";settings.drawing_view_style="shaded_with_edges";
        settings.drawing_template="custom-start.drwz";settings.drawing_view_orientation="top";
        settings.drawing_tangent_edges="thin";settings.drawing_view_properties_after_placement=false;
        if (!settings.save(&error)) throw std::runtime_error("portable save failed: " + error.toStdString());
        require(read(factory) == factory_bytes, "save modified factory defaults");
        require(QDir(root+"/config").entryList({"config.ini.*"},QDir::Files).isEmpty(),
            "Saving configuration created a numbered backup");
        require(read(root + "/config/" + platform + "/config.ini") == platform_before, "unchanged paths were materialized");
        QSettings saved(root + "/config/config.ini", QSettings::IniFormat);
        require(saved.value("Application/Language") == "fr" && !saved.contains("Paths/Localization"), "save pinned version paths");
        require(saved.value("SheetMetal/CutTolerance").toDouble()==.075,"Sheet Cut default was not saved");
        require(saved.value("Application/Vladimir")=="NO"&&!zima::app::ApplicationSettings::load(root+"/Projects",exe).vladimir,"Vladimir did not survive save/reload as NO");
        require(saved.value("SweepPrecision/Sweep2D").toDouble()==.001&&saved.value("SweepPrecision/HelicalSweep").toDouble()==.1,
            "Sweep defaults were not saved");
        const auto drawing_settings=zima::app::ApplicationSettings::load(root+"/Projects",exe);
        require(drawing_settings.sheet_flat_variant_suffix=="_developed","Flat variant suffix did not survive save/reload");
        {
            require(zima::browser::official_url()=="https://zima-cad.org","Factory browser home is not zima-cad.org");
            require(settings.browser.home==zima::browser::default_home(),"Missing home did not use Sponsorship");
            for(const auto* language:{"cs","en","de","fr","ru"}) {
                auto preferences=settings.browser;preferences.language=language;
                require(zima::browser::home_url(preferences).toString()==QString("https://zima-cad.org/0500-support/0000-index/index_%1.html").arg(language),
                    "Factory home did not follow the application language");
                preferences.home="https://example.invalid/custom";
                require(zima::browser::home_url(preferences).toString()==preferences.home,"Custom home was replaced");
                preferences.home.clear();
                require(zima::browser::home_url(preferences).toString()=="about:blank","Blank home was replaced");
            }
            const auto project_b=root+"/ProjectB",without_config=root+"/WithoutConfig";
            require(QDir().mkpath(project_b)&&QDir().mkpath(without_config),"Cannot create project configuration fixtures");
            QSettings local(project_b+"/config.ini",QSettings::IniFormat);
            local.setValue("SheetMetal/FlatVariantSuffix","_laser");
            local.setValue("Drawing/ViewOrientation","back");local.setValue("Browser/HomePage","https://example.invalid/custom");local.sync();
            const auto b=zima::app::ApplicationSettings::load(project_b,exe);
            const auto fallback=zima::app::ApplicationSettings::load(without_config,exe);
            require(b.sheet_flat_variant_suffix=="_laser"&&fallback.sheet_flat_variant_suffix=="_developed",
                "Flat variant suffix did not follow project override/global fallback");
            require(b.drawing_view_orientation=="back"&&b.drawing_tangent_edges==settings.drawing_tangent_edges&&
                b.browser.home=="https://example.invalid/custom","Project configuration did not override and inherit global values");
            require(fallback.drawing_view_orientation==settings.drawing_view_orientation&&
                fallback.browser.home==settings.browser.home,"Missing project config did not restore global values");
        }
        require(drawing_settings.drawing_template=="custom-start.drwz"&&drawing_settings.drawing_view_orientation=="top"&&
            drawing_settings.drawing_tangent_edges=="thin"&&!drawing_settings.drawing_view_properties_after_placement,
            "Drawing template and first-view preferences did not survive reload");
        require(zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()),std::filesystem::u8path((root+"/Projects").toStdString()),{}).documents.templates.drawing_template=="custom-start.drwz",
            "GUI and CLI use different Drawing templates");
        require(drawing_settings.drawing_pdf_directory=="output/pdf"&&drawing_settings.drawing_dxf_directory=="output/dxf"&&drawing_settings.drawing_view_style=="shaded_with_edges","Drawing settings did not survive reload");
        auto invalid_directory=settings;invalid_directory.drawing_pdf_directory=root;
        const auto before_invalid_directory=read(settings.config_path);
        require(!invalid_directory.save(&error)&&read(settings.config_path)==before_invalid_directory,"Absolute export directory modified configuration");
        auto invalid_tolerance=settings;invalid_tolerance.sheet_cut_tolerance=0;
        const auto before_invalid_tolerance=read(settings.config_path);
        require(!invalid_tolerance.save(&error)&&read(settings.config_path)==before_invalid_tolerance,
            "Invalid Sheet Cut default modified configuration");
        settings.configured_paths["Templates"] = "new-templates";
        require(settings.save(&error), "platform save failed");
        require(settings.save(&error), "repeated configuration save failed");
        require(QDir(root+"/config").entryList({"config.ini.*"},QDir::Files).isEmpty()&&
            QDir(root+"/config/"+platform).entryList({"config.ini.*"},QDir::Files).isEmpty(),
            "Repeated common/platform configuration saves created backups");
        settings = zima::app::ApplicationSettings::load(root + "/Projects", exe);
        require(QDir::cleanPath(settings.resolved_paths["Templates"]) == root + "/config/new-templates", "edited path moved after save");
        auto failing = settings;
        const auto before_failure = read(failing.platform_config_path);
        failing.configured_paths["Templates"] = "failed-change";
        failing.config_path = root + "/config/not-a-file";
        QDir().mkpath(failing.config_path);
        require(!failing.save(&error), "invalid common target unexpectedly saved");
        require(read(failing.platform_config_path) == before_failure, "failed OK left a partial path edit");
        // Switching to another complete version must use its own inherited resources.
        const auto personal_title = root + "/config/personal-formats/My-Title.tblz";
        write(personal_title, "User title block must survive a version switch");
        settings.configured_paths["Formats"] = "personal-formats";
        require(settings.save(&error), "Custom formats path could not be saved");
        const auto user_config_before_switch = read(root + "/config/config.ini");
        const auto user_paths_before_switch = read(root + "/config/" + platform + "/config.ini");
        const auto newer = root + "/" + platform + "/2026091502";
        write(newer + "/version.json", "{}\n"); write(newer + executable_name, "fixture"); write(newer + "/config/config.ini", factory_bytes);
        auto switched = zima::app::ApplicationSettings::load(root + "/Projects", newer + executable_name);
        require(switched.language == "fr", "switch lost user language");
        require(QDir::cleanPath(switched.resolved_paths["Formats"]) == root + "/config/personal-formats"
            && read(switched.resolved_paths["Formats"] + "/My-Title.tblz") == "User title block must survive a version switch",
            "Version switch lost the user's custom title-block path or bytes");
        require(read(root + "/config/config.ini") == user_config_before_switch
            && read(root + "/config/" + platform + "/config.ini") == user_paths_before_switch,
            "Loading a new version rewrote user configuration");
        require(switched.drawing_template == "custom-start.drwz", "Version switch replaced the user's drawing template");
        require(QDir::cleanPath(switched.resolved_paths["Localization"]) == newer + "/config/localization", "switch kept previous factory resource path");
        const auto form_path=QStringLiteral("/config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/CornerGusset90.prtz");
        write(runtime+form_path,"old factory FORM");write(newer+form_path,"new native-format FORM");
        require(read(settings.resolved_paths["Forms"]+"/CornerGusset90.prtz")=="old factory FORM",
            "Original version did not use its own factory FORM");
        require(read(switched.resolved_paths["Forms"]+"/CornerGusset90.prtz")=="new native-format FORM",
            "Version switch kept an obsolete factory FORM");
        {
            const auto custom=root+"/config/my-forms";
            write(custom+"/CornerGusset90.prtz","user-authored FORM");
            QSettings overrides(root+"/config/"+platform+"/config.ini",QSettings::IniFormat);
            overrides.setValue("Paths/Forms","../my-forms");overrides.sync();
            const auto custom_settings=zima::app::ApplicationSettings::load(root+"/Projects",newer+executable_name);
            require(read(custom_settings.resolved_paths["Forms"]+"/CornerGusset90.prtz")=="user-authored FORM",
                "Version switch replaced a custom FORM library");
            overrides.remove("Paths/Forms");overrides.sync();
            require(read(runtime+form_path)=="old factory FORM"&&read(newer+form_path)=="new native-format FORM",
                "Resource-path switching modified factory files");
        }
        write(root + "/Projects/config.ini", "[Units]\nLength=in\n[SheetMetal]\nCutTolerance=0.0125\n");
        auto local = zima::app::ApplicationSettings::load(root + "/Projects", exe);
        require(local.units["Length"] == "in" && local.config_path == root + "/Projects/config.ini", "project override contract changed");
        const auto local_cli=zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()),std::filesystem::u8path((root+"/Projects").toStdString()),{});
        require(local.sheet_cut_tolerance==.0125&&local_cli.documents.templates.sheet_cut_tolerance==.0125,
            "Project Sheet Cut tolerance did not override the global default");
        for(const QByteArray invalid:{"nan","invalid","0","0.0000001","1.01"}) {
            const QByteArray invalid_config="[SheetMetal]\nCutTolerance="+invalid+"\n";
            write(root+"/Projects/config.ini",invalid_config);
            std::ostringstream warnings;
            struct RestoreLog {std::streambuf* saved;~RestoreLog(){std::cerr.rdbuf(saved);}} restore{std::cerr.rdbuf(warnings.rdbuf())};
            const auto fallback_gui=zima::app::ApplicationSettings::load(root+"/Projects",exe);
            const auto fallback_cli=zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()),std::filesystem::u8path((root+"/Projects").toStdString()),{});
            require(fallback_gui.sheet_cut_tolerance==.05&&fallback_cli.documents.templates.sheet_cut_tolerance==.05,
                "Invalid Sheet Cut configuration did not use the same safe GUI/CLI default");
            const auto warning=warnings.str();const auto first=warning.find("Warning: invalid SheetMetal/CutTolerance");
            require(first!=std::string::npos&&warning.find("Warning: invalid SheetMetal/CutTolerance",first+1)!=std::string::npos,
                "GUI or CLI did not warn about invalid Sheet Cut configuration");
            require(read(root+"/Projects/config.ini")==invalid_config,"Loading invalid configuration modified the user's file");
        }
        {
            const auto templates=zima::app::ApplicationSettings::load(root+"/Projects",exe).resolved_paths.value("Templates");
            for(const auto* file:{"START_PART_in.prtz","START_ASSEMBLY_in.asmz","START_SKELETON_in.prtz"})
                write(templates+"/"+file,"fixture");
            write(root+"/Projects/config.ini","[Units]\nLength=in\n[Templates]\nPart=START_PART.prtz\nAssembly=START_ASSEMBLY.asmz\nSkeleton=START_SKELETON.prtz\n");
            const auto gui=zima::app::ApplicationSettings::load(root+"/Projects",exe);
            const auto console=zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()),std::filesystem::u8path((root+"/Projects").toStdString()),{});
            require(gui.part_template=="START_PART_in.prtz"&&gui.assembly_template=="START_ASSEMBLY_in.asmz"&&gui.skeleton_template=="START_SKELETON_in.prtz"&&
                console.documents.templates.part_template=="START_PART_in.prtz"&&console.documents.templates.assembly_template=="START_ASSEMBLY_in.asmz"&&
                console.documents.templates.skeleton_template=="START_SKELETON_in.prtz","Removed factory settings did not select the unit variants equally in GUI/CLI");
            // The previous test persisted a personal template at installation level.
            // Test the fallback using a configuration without that explicit override.
            write(root+"/config/config.ini","[Paths]\nTemplates=new-templates\n");
            write(templates+"/START_DRAWING_in_en.drwz","fixture");
            for(const auto* chosen:{"","personal.drwz","START_DRAWING_en.drwz"}) {
                QByteArray config="[Application]\nLanguage=en\n[Units]\nLength=in\n";
                if(*chosen)config+=QByteArray("[Templates]\nDrawing=")+chosen+"\n";
                write(root+"/Projects/config.ini",config);
                const auto expected=*chosen?chosen:"START_DRAWING_in_en.drwz";
                const auto settings=zima::app::ApplicationSettings::load(root+"/Projects",exe);
                const auto command=zima::cli::load_settings(std::filesystem::u8path(exe.toStdString()),std::filesystem::u8path((root+"/Projects").toStdString()),{});
                require(settings.drawing_template==expected&&command.documents.templates.drawing_template==expected,
                    "Inch drawing default or explicit template disagrees between GUI and CLI");
            }
            write(root+"/Projects/config.ini","[Units]\nLength=in\n[Templates]\nPart=START_PART.prtz\nAssembly=START_ASSEMBLY.asmz\nSkeleton=START_SKELETON.prtz\n");
            write(templates+"/START_PART.prtz","user template");
            require(zima::app::ApplicationSettings::load(root+"/Projects",exe).part_template=="START_PART.prtz",
                "An existing custom template was replaced by the factory rename");
        }
        std::cout << "Portable GUI/CLI settings, persistence and version switching passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
