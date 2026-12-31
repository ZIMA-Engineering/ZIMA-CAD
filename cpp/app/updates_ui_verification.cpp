#include "updates_ui_verification.hpp"
#include "../tests/guide_snapshot.hpp"
#include "assembly_workspace_window.hpp"
#include "global_settings_dialog.hpp"
#include "../common/technical_font.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <zima/drawing_render/sheet_renderer.hpp>
#include <QFontInfo>
#include <QStyle>
#include <QStyleHints>
#include <QRawFont>
#include "aiprovider.h"
#include "aipreferences.h"
#include "ai_settings_page.hpp"
#include "command_console.hpp"
#include <QLineEdit>
#include <QComboBox>
#include <QToolButton>
#include <QToolBar>
#include "updateservice.h"
#include "updatespage.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QSettings>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace zima::app {
namespace {
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

struct UpdateInteraction {
    UpdatesPage::State state;
    QString blocker;
    int downloads = 0, cancellations = 0, restarts = 0, rollbacks = 0;
    std::unique_ptr<UpdatesPage> page;
    explicit UpdateInteraction(QWidget* parent) {
        state.installed = true;
        state.previous = "2026091501";
        state.offer = {{"availableVersion", "2026091504"}, {"installable", true},
            {"notes", "Update workflow verification\nPreserve projects and configuration."},
            {"manifest", QJsonObject{{"archive", QJsonObject{{"size", 67108864}}}}}};
        page = std::make_unique<UpdatesPage>([this](bool rollback) {
            if (rollback) ++rollbacks; else ++restarts;
        }, UpdatesPage::Backend{
            [this] { return state; },
            [this] { state.prepared.clear(); state.offer = {}; state.phase = "current"; },
            [this] { ++downloads; state.busy = true; state.error.clear(); state.prepared.clear(); state.phase = "downloading"; },
            [this] { ++cancellations; state.busy = false; state.libraryPolicy.clear(); },
            [](bool, QString*) { return true; }, [this] { return blocker; },
            [this](const QString& policy) { state.libraryPolicy = policy; }
        }, parent);
    }
    QPushButton* button(const char* name) { return page->findChild<QPushButton*>(name); }
    void finish(const QString& version = "2026091504") {
        state.busy = false; state.phase = "prepared"; state.prepared = version; page->refresh();
    }
};

void verify_install_interactions(QApplication& app, QWidget& parent) {
    for (const QString choice : {"keep", "replace", "cancel"}) {
        UpdateInteraction test(&parent);
        test.page->show(); test.button("installUpdate")->click();
        test.state.libraryChanges = {{"config/formats/ZE-TITLE-BLOCK.tblz", QJsonObject{{"sha256", "fixture"}}}};
        test.finish(); app.processEvents();
        require(test.restarts == 0 && test.page->findChild<QWidget*>("updateLibraryReview")->isVisible(),
            "Library changes must remain in Settings until explicitly reviewed");
        test.button(choice == "keep" ? "keepUpdatedLibraries" : choice == "replace" ? "replaceUpdatedLibraries" : "cancelLibraryUpdate")->click();
        app.processEvents();
        require(test.restarts == (choice == "cancel" ? 0 : 1), "Library choice did not control restart");
        require(test.state.libraryPolicy == (choice == "cancel" ? QString{} : choice), "Library choice lost in Settings");
    }
    {
        UpdateInteraction test(&parent);
        app.processEvents();
        require(test.downloads == 0 && test.restarts == 0, "An available update must not authorize installation");
        require(test.page->findChild<QPlainTextEdit*>("updateReleaseNotes")->toPlainText() == test.state.offer["notes"].toString(), "Release notes are missing");
        test.button("installUpdate")->click();
        require(test.downloads == 1 && test.restarts == 0 && !test.button("installUpdate")->isEnabled(), "One click must start preparation without premature restart");
        test.state.received = 32; test.state.total = 64; test.page->refresh();
        require(test.page->findChild<QProgressBar*>("updateProgress")->value() == 50, "Download progress is incorrect");
        test.finish(); test.page->refresh(); test.button("installUpdate")->click();
        app.processEvents(); app.processEvents();
        require(test.downloads == 1 && test.restarts == 1, "Prepared update must restart exactly once without a second click");
        require(test.button("installUpdate")->isEnabled(), "Rejected Settings validation must leave an explicit restart retry available");
    }
    {
        UpdateInteraction test(&parent);
        test.blocker = "Save the modified document first.";
        test.button("installUpdate")->click();
        require(test.downloads == 0, "Unsaved documents must block the initial install action");
        test.blocker.clear(); test.button("installUpdate")->click();
        test.blocker = "Document changed during download."; test.finish(); app.processEvents();
        require(test.restarts == 0 && test.button("installUpdate")->isEnabled(), "Newly modified documents must block automatic restart and allow explicit retry");
        bool explained = false;
        for (const auto* label : test.page->findChildren<QLabel*>()) explained |= label->text().contains(test.blocker);
        require(explained, "Restart blocker must be explained inside Updates");
        test.blocker.clear(); test.button("installUpdate")->click();
        require(test.restarts == 1 && test.downloads == 1, "Explicit retry must use the verified prepared update");
    }
    for (const bool queued : {false, true}) {
        UpdateInteraction test(&parent);
        test.button("installUpdate")->click();
        if (queued) test.finish();
        test.button("cancelUpdateDownload")->click();
        test.finish(); app.processEvents();
        require(test.cancellations == 1 && test.restarts == 0, "Cancel must revoke restart even if preparation already completed");
    }
    {
        UpdateInteraction test(&parent);
        test.button("installUpdate")->click();
        test.state.busy = false; test.state.error = "Signature verification failed."; test.page->refresh(); app.processEvents();
        require(test.restarts == 0, "Failed verification must not restart");
        test.button("installUpdate")->click(); test.finish(); app.processEvents();
        require(test.downloads == 2 && test.restarts == 1, "Failed preparation must permit a newly authorized retry");
    }
    {
        UpdateInteraction test(&parent);
        test.button("installUpdate")->click(); test.finish("2026091599"); app.processEvents();
        require(test.restarts == 0, "Approval must apply only to the requested build");
    }
    {
        UpdateInteraction test(&parent);
        test.finish(); app.processEvents();
        require(test.restarts == 0, "Cached preparation must not authorize activation");
        test.button("checkForUpdates")->click();
        require(!test.button("installUpdate")->isEnabled(), "Fresh discovery must retire the previous prepared offer");
        test.button("rollbackUpdate")->click();
        require(test.rollbacks == 1 && test.restarts == 0, "Rollback must retain its separate explicit action");
    }
    for (const bool destroy : {false, true}) {
        UpdateInteraction test(&parent);
        test.button("installUpdate")->click(); test.finish();
        if (destroy) test.page.reset();
        else test.page->cancelPendingInstallation(); // Settings finished, before deferred widget deletion.
        app.processEvents();
        require(test.cancellations == 1 && test.restarts == 0, "Closing Settings must revoke queued restart immediately");
    }
}
}
int verify_updates_ui(QApplication& app, AssemblyWorkspaceWindow& window, const std::filesystem::path& directory) {
    try {
        window.showMaximized(); app.processEvents();
        if (qEnvironmentVariableIsSet("ZIMA_VERIFY_FONTS_ONLY")) {
            const auto original = ApplicationSettings::load();
            const auto iso = zima::technical_font_family();
            require(!iso.isEmpty(), "Bundled ISO font is missing");
            QFont missing; missing.setFamilies({"ZimaDeliberatelyMissingFont",iso});
            require(QFontInfo(missing).family()==iso && QRawFont::fromFont(missing).isValid(),
                "Missing GUI font does not fall back to bundled ISO");
            zima::viewer::MeshView view(&window);
            QTemporaryDir temporary;
            require(ApplicationSettings{}.theme=="light"&&ApplicationSettings::load(temporary.path()).theme==original.theme,"Missing local theme did not inherit global configuration");
            {
                QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Theme","automatic");config.sync();
                require(ApplicationSettings::load(temporary.path()).theme=="light","Unsupported theme did not fall back to light");
            }
            for (const QString language : {"cs","en","de","fr","ru"}) {
                QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",language);
                config.setValue("Application/Theme","light");
                config.setValue("Application/UseISOFont",false);
                config.setValue("Paths/Localization",original.resolved_paths.value("Localization"));
                config.sync();
                auto settings=ApplicationSettings::load(temporary.path());
                require(!settings.use_iso_application_font,"Absent setting must select system GUI font");
                apply_application_translations(app,settings);
                for (const bool force_iso : {true,false}) {
                    settings.use_iso_application_font=force_iso;
                    apply_application_font(app,settings);app.processEvents();
                    const QFontInfo system(QFontDatabase::systemFont(QFontDatabase::GeneralFont));
                    const auto expected=force_iso?iso:system.family();
                    const QFontInfo actual(app.font());
                    require(actual.family()==expected && actual.pixelSize()==system.pixelSize(),
                        "Resolved GUI font family or size differs from the selected mode");
                    require(app.font().families().contains(iso),"GUI lost the technical fallback");
                    require(view.font().family()==iso && zima::drawing_render::drawing_font_family()==iso,
                        "GUI font setting changed View/Sketch/Drawing annotation font");
                    GlobalSettingsDialog dialog(settings,&window);
                    dialog.setAttribute(Qt::WA_DeleteOnClose,false);
                    dialog.show();app.processEvents();
                    auto* field=dialog.findChild<QCheckBox*>("globalApplicationFont");
                    require(field && QFontInfo(field->font()).family()==expected,
                        "Settings checkbox rendered with the wrong GUI font");
                    require(field && field->isChecked()==force_iso,"GUI font checkbox does not reflect configuration");
                    require(field->text()==settings.qt_translations.value("Používat ISO font pro GUI") &&
                        field->toolTip()==settings.qt_translations.value("Výkresy, skici a View vždy používají ISO font."),
                        "GUI font setting is not localized");
                    if (!force_iso) require(dialog.grab().save(QString::fromStdU16String(
                        (directory/("gui-font-"+language.toStdString()+".png")).u16string())),"Cannot capture GUI font setting");
                    dialog.buttons()->button(QDialogButtonBox::Cancel)->click();app.processEvents();
                }
            }
            for(const QString language:{"cs","en","de","fr","ru"}) {
                QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",language);config.setValue("Application/Theme","light");config.sync();
                auto settings=ApplicationSettings::load(temporary.path());
                apply_application_translations(app,settings);
                for(const QString theme:{"light","dark","light"}) {
                    settings.theme=theme;apply_application_appearance(app,settings);app.processEvents();
                    require(app.property("zimaFusionStyle").toBool()&&app.style()->objectName().compare("fusion",Qt::CaseInsensitive)==0,"Fusion style was not installed");
                    require(app.palette().color(QPalette::Window)==QColor(theme=="dark"?"#292d32":"#f0f0f0"),"Explicit theme palette lost");
                    auto* toolbar=window.findChild<QToolBar*>("mainToolbar");
                    require(toolbar,"Document toolbar missing");
                    const auto strip=toolbar->grab().toImage();
                    const auto center=strip.pixelColor(strip.width()/2,strip.height()/2);
                    require(theme=="dark"?center.lightness()<100:center.lightness()>180,
                        "Existing document toolbar painted the previous theme background");
                    for(auto* existing:window.findChildren<QToolBar*>())
                        require(existing->palette().color(QPalette::Window)==app.palette().color(QPalette::Window),
                            "Existing toolbar retained the previous theme palette");
#if QT_VERSION >= QT_VERSION_CHECK(6,8,0)
                    require(app.styleHints()->colorScheme()==(theme=="dark"?Qt::ColorScheme::Dark:Qt::ColorScheme::Light),"Theme still follows the system");
#endif
                    require(view.font().family()==iso&&zima::drawing_render::drawing_font_family()==iso,"Theme changed technical ISO fonts");
                    GlobalSettingsDialog dialog(settings,&window);dialog.setAttribute(Qt::WA_DeleteOnClose,false);
                    dialog.show();app.processEvents();
                    auto* choice=dialog.findChild<QComboBox*>("globalApplicationTheme");
                    require(choice&&choice->count()==2&&choice->currentData()==theme,"Theme offers automatic selection or wrong value");
                    require(choice->itemText(0)==settings.qt_translations.value("Světlý")&&choice->itemText(1)==settings.qt_translations.value("Tmavý"),"Theme choices not localized");
                    require(dialog.grab().save(QString::fromStdU16String((directory/("fusion-"+theme.toStdString()+"-"+language.toStdString()+".png")).u16string())),"Cannot capture theme");
                    choice->setCurrentIndex(theme=="dark"?0:1);
                    dialog.buttons()->button(QDialogButtonBox::Cancel)->click();app.processEvents();
                    require(ApplicationSettings::load(temporary.path()).theme=="light","Theme Cancel wrote configuration");
                }
                settings.theme="light";GlobalSettingsDialog accepted(settings,&window);accepted.setAttribute(Qt::WA_DeleteOnClose,false);
                accepted.show();app.processEvents();accepted.findChild<QComboBox*>("globalApplicationTheme")->setCurrentIndex(1);
                accepted.buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
                require(!accepted.isVisible()&&ApplicationSettings::load(temporary.path()).theme=="dark","Theme OK did not persist to global configuration");
            }
            apply_application_translations(app,original);apply_application_appearance(app,original);apply_application_font(app,original);
            std::cout<<"Fonts and Fusion themes: system GUI, bundled fallback, independent technical views, explicit Light/Dark, persistence, Cancel and five languages passed\n";
            return 0;
        }
        verify_install_interactions(app, window);
        auto* service = UpdateService::get();
        auto* notice = window.findChild<QLabel*>("updateAvailableNotice");
        require(notice && notice->isHidden() && !service->busy(), "Startup must not open an update popup or run during verification");
        require(service->restartBlocker().isEmpty(), "Empty workspace should permit an explicit restart");
        require(window.execute_console_command("new part update-restart-guard").ok, "Cannot prepare unsaved Part");
        require(!service->restartBlocker().isEmpty(), "Unsaved Part must prevent update restart");
        service->rollback();
        require(!service->busy() && !service->error().isEmpty() && window.isVisible(), "Blocked restart must keep the application open");
        const bool automatic = service->automatic();
        auto* action = window.findChild<QAction*>("globalSettingsAction");
        require(action != nullptr, "Missing Settings action"); action->trigger(); app.processEvents();
        auto* dialog = dynamic_cast<GlobalSettingsDialog*>(window.findChild<QDialog*>("globalSettingsDialog"));
        require(dialog && dialog->windowFlags().testFlag(Qt::SubWindow), "Updates must use internal Settings");
        dialog->show_updates(); app.processEvents();
        auto* tabs = dialog->findChild<QTabWidget*>("globalSettingsSections");
        require(tabs && tabs->currentWidget()->objectName() == "updatesPage", "Missing Updates section");
        auto* checkbox = dialog->findChild<QCheckBox*>("updatesAutomatic");
        auto* install = dialog->findChild<QPushButton*>("installUpdate");
        require(checkbox && install && !install->isEnabled(), "Unverified update must not be installable");
        checkbox->setChecked(!automatic);
        const auto image = QString::fromStdU16String((directory / "updates-settings.png").u16string());
        require(window.grab().save(image), "Cannot capture Updates UI");
        require(!cadAiProvider()->connected() && !cadAiProvider()->busy(),"Opening Settings started AI");
        dialog->show_ai();app.processEvents();
        require(tabs->currentWidget()->objectName()=="aiSettingsPage","Missing AI Settings section");
        auto* ai_executable=dialog->findChild<QLineEdit*>("aiExecutable");
        require(ai_executable!=nullptr,"Missing AI executable preference");
        const auto previous_ai=CadAi::preferences();
        ai_executable->setText("cancelled-ai-executable");
        auto* access=dialog->findChild<QComboBox*>("aiAccess");
        require(access && access->count()==3,"Missing AI access selection");
        access->setCurrentIndex(access->findData(int(CadAi::Access::WorkingDirectory)));
        app.processEvents();
        require(dialog->findChild<QLabel*>("aiAccessHint")->isVisible(),"Missing working directory notice");
        require(window.grab().save(QString::fromStdU16String((directory/"ai-settings.png").u16string())),"Cannot capture AI Settings");
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click(); app.processEvents();
        require(CadAi::preferences()==previous_ai,"Settings Cancel persisted AI changes");
        require(service->automatic() == automatic, "Cancel changed startup preference");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if(auto* navigation=window.findChild<QToolButton*>("documentKindButton");navigation&&navigation->isVisible()) {
            navigation->setAttribute(Qt::WA_UnderMouse,false);navigation->setDown(false);
            navigation->grab().save(QString::fromStdU16String((directory/"document-switch-idle.png").u16string()));
            navigation->setAttribute(Qt::WA_UnderMouse,true);
            navigation->grab().save(QString::fromStdU16String((directory/"document-switch-hover.png").u16string()));
            navigation->setDown(true);
            navigation->grab().save(QString::fromStdU16String((directory/"document-switch-pressed.png").u16string()));
            navigation->setDown(false);navigation->setAttribute(Qt::WA_UnderMouse,false);
        }

        QTemporaryDir temp;
        require(temp.isValid(), "Cannot create isolated preference test");
        const auto config = temp.filePath("config.ini");
        service->configure(config, [] { return QString("Test restart is blocked"); });
        auto settings = ApplicationSettings::load();
        settings.config_path = config; settings.base_config_path = config;
        settings.platform_config_path.clear(); settings.installation_root.clear();
        GlobalSettingsDialog isolated(settings, &window);
        isolated.show_updates(); isolated.show(); app.processEvents();
        isolated.findChild<QCheckBox*>("updatesAutomatic")->setChecked(false);
        isolated.show_ai();isolated.findChild<QLineEdit*>("aiExecutable")->setText("chosen-native-codex");
        auto* isolatedAccess=isolated.findChild<QComboBox*>("aiAccess");
        isolatedAccess->setCurrentIndex(isolatedAccess->findData(int(CadAi::Access::ReadOnly)));
        isolated.buttons()->button(QDialogButtonBox::Ok)->click(); app.processEvents();
        require(isolated.result() == QDialog::Accepted && !service->automatic(), "OK must persist startup check preference");
        require(!QSettings(config, QSettings::IniFormat).value("Updates/CheckAtStartup", true).toBool(), "Preference is missing from config");
        require(CadAi::preferences(config).executable=="chosen-native-codex" && CadAi::preferences(config).access==CadAi::Access::ReadOnly,"Settings OK did not persist AI preferences");
        for (const QString language : {"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
            QSettings layer(config,QSettings::IniFormat);
            layer.setValue("Application/Language",language);
            layer.setValue("Paths/Localization",settings.resolved_paths.value("Localization"));
            layer.sync();
            const auto localized=ApplicationSettings::load(temp.path());
            apply_application_translations(app,localized);
            AiSettingsPage page(config,&window);
            CommandConsole::AiOptions options;
            options.snapshot=[]{return QJsonObject{};};
            CommandConsole console({},options,&window);
            console.open_ai();
            auto* permissions=page.findChild<QComboBox*>("aiAccess");
            require(permissions && permissions->currentText()==localized.qt_translations.value("Read only") &&
                permissions->itemText(0)==localized.qt_translations.value("Confirm each change") &&
                permissions->itemText(2)==localized.qt_translations.value("Write without confirmation") &&
                page.findChild<QLabel*>("aiAccessHint")->text()==localized.qt_translations.value("AI can only make changes in the working directory and its subfolders. Catalogues and external files are always read-only, even with approval. AI cannot delete or rename files or change the working directory.") &&
                console.findChild<QLabel*>("consoleAiAccess")->text()==localized.qt_translations.value("Confirm each change"),
                "AI permissions did not use the selected language");
            require(localized.language==language &&
                console.findChild<QPushButton*>("consoleAiPoint")->text()==localized.qt_translations.value("Point in 3D") &&
                console.findChild<QPushButton*>("consoleAiMicrophone")->text()==localized.qt_translations.value("Dictate") &&
                console.findChild<QPushButton*>("commandConsoleRun")->text()==localized.qt_translations.value("Send") &&
                page.findChild<QCheckBox*>("aiShowModelling")->text()==localized.qt_translations.value("Show AI modelling steps in the active document") &&
                page.findChild<QCheckBox*>("aiShowModelling")->toolTip()==localized.qt_translations.value("When off, AI edits run in a separate process. Open the saved result separately.") &&
                page.findChild<QCheckBox*>("aiShowPointer")->text()==localized.qt_translations.value("Show a numbered marker when pointing in 3D") &&
                page.findChild<QComboBox*>("aiMicrophone")->itemText(0)==localized.qt_translations.value("Default microphone"),
                "AI conversation and voice controls did not use the selected language");
            if(qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")) {
                console.resize(1180,244);
                console.show();app.processEvents();
                tests::save_guide_snapshot(console,language,"ai-console");
            }
        }
        apply_application_translations(app,settings);
        std::cout << "Updates UI: one-action install, exact approval/cancellation lifetime, retry, rollback, progress, internal Settings, silent initial state, Cancel/OK and unsaved-document restart guard passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Updates UI: " << error.what() << '\n'; return 1;
    }
}
}
