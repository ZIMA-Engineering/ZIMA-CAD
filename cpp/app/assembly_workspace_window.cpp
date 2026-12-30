#include <zima/command_host/host.hpp>
#include <zima/document/file_path.hpp>
#include "workspace/workspace_internal.hpp"
#include "window_title_icon.hpp"
#include "file_manager_tab.hpp"
#include "dxf/editor.hpp"
#include "figures/figure_tab.hpp"
#include "mechanism_motion_controller.hpp"
#include "flexibility_motion_controller.hpp"
#include "guide_capture.hpp"
#include "workspace_preferences.hpp"
#include "controller_input.hpp"
#include "updateservice.h"
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <QCloseEvent>
#include <QScreen>
#include <QWindow>
#include <QAction>
#include <QScopedValueRollback>
#include <QStatusBar>

namespace zima::app {
using namespace workspace_detail;
AssemblyWorkspaceWindow::AssemblyWorkspaceWindow(const QString& working_directory, const QString& settings_directory,
        AssemblyWorkspaceWindow* main_editor)
    : instance_(main_editor ? main_editor->instance_ : std::make_shared<ApplicationInstance>()),
      main_editor_(main_editor) {
    setProperty("applicationInstance", instance_->number());
    const bool has_explicit_working_directory =
        !working_directory.trimmed().isEmpty();
    if (has_explicit_working_directory) {
        working_directory_ =
            std::filesystem::u8path(QFileInfo(working_directory).absoluteFilePath().toStdString());
    }
    application_settings_ = ApplicationSettings::load(
        !settings_directory.isEmpty() ? settings_directory :
            has_explicit_working_directory ? working_directory : QString{});
    const QString preferences_path = workspace_preferences_path(application_settings_);
    setProperty("workspacePreferencesPath", preferences_path);
    if (!has_explicit_working_directory) {
        const QString remembered = remembered_working_directory(preferences_path);
        const QString configured = remembered.isEmpty()
            ? application_settings_.resolved_paths.value("WorkingDirectory") : remembered;
        if (!configured.trimmed().isEmpty() && QFileInfo(configured).isDir()) {
            working_directory_ = std::filesystem::u8path(QFileInfo(configured).absoluteFilePath().toStdString());
            if (!remembered.isEmpty() && settings_directory.isEmpty())
                application_settings_ = ApplicationSettings::load(remembered);
        }
    }
    // The global config belongs to the source checkout in development.
    const auto& settings=application_settings_;
    auto root=settings.installation_root;
    if(root.isEmpty()&&QFileInfo(settings.base_config_path).isFile()) {
        auto config=QFileInfo(settings.base_config_path).absoluteDir();
        if(config.cdUp())root=config.absolutePath();
    }
    qApp->setProperty("zimaCadRoot",root);
    setProperty("instanceWorkingDirectory",QString::fromStdString(document::path_to_utf8(working_directory_)));
    workspace_.part_write_error=part_library_policy(application_settings_);
    workspace_.file_reservation=[reservation=instance_](const auto& path) {
        reservation->reserve_file(QString::fromStdString(document::path_to_utf8(path)));
    };
    if(main_editor) {
        application_settings_=main_editor->application_settings_;
        workspace_=main_editor->workspace_.editor_view();
    } else {
        apply_application_translations(*qApp, application_settings_);
        apply_application_appearance(*qApp, application_settings_);
        apply_application_font(*qApp, application_settings_);
    }
    // Apply synchronously before child widgets copy and customize this font;
    // QApplication's queued font-change event arrives after their creation.
    setFont(qApp->font());
    setWindowTitle(tr("ZIMA-CAD"));
    install_dialog_button_icons();
    setWindowIcon(window_title_icon());
    resize(1200, 800);
    create_actions();
    create_layout();
    create_command_console();
    install_editor_switching();
    auto* updates = UpdateService::get();
    if(!main_editor)updates->configure(application_settings_.installation_root.isEmpty()
        ? application_settings_.base_config_path
        : application_settings_.installation_root + "/config/config.ini", [this] {
        if (properties_dialog_ || !active_sketch_id_.empty() || (second_editor_&&second_editor_->editor_busy()))
            return tr("Nejprve dokončete nebo zrušte otevřenou úpravu modelu.");
        for (auto* dialog : findChildren<QDialog*>())
            if (dialog != global_settings_dialog_ && dialog->isVisible())
                return tr("Nejprve dokončete nebo zrušte otevřenou úpravu modelu.");
        for (const auto& state : workspace_.documents()) {
            const auto id = std::visit([](const auto& value) {
                if constexpr (std::is_same_v<std::decay_t<decltype(value)>, workspace::DrawingState>) return value.document().document_id;
                else return value.session.document().document_id;
            }, state);
            if (workspace::document_needs_save(workspace_, id))
                return tr("Před instalací uložte nebo zavřete všechny neuložené dokumenty.");
        }
        return QString{};
    });
    auto* update_notice = command_guidance_->notice_label();
    connect(updates, &UpdateService::changed, this, [this, updates] {
        const auto version = updates->offer()["availableVersion"].toString();
        command_guidance_->set_notice(version.isEmpty() ? QString{} : QStringLiteral("<a href=\"updates\">%1</a>").arg(tr("Nová verze %1").arg(version).toHtmlEscaped()));
    });
    const auto show_update_settings = [this] {
        show_global_settings();
        if (auto* settings = dynamic_cast<GlobalSettingsDialog*>(global_settings_dialog_)) settings->show_updates();
    };
    connect(update_notice, &QLabel::linkActivated, this, show_update_settings);
    if(!main_editor)connect(updates, &UpdateService::showSettingsRequested, this, show_update_settings);
    refresh_tabs();
    if(main_editor){refresh_document_display();return;}
    refresh_scene();
    initialize_controllers();
    documentation::install_command_capture(*this,application_settings_.language);
    if(application_settings_.browser.open_on_start)QTimer::singleShot(0,this,[this]{open_browser();});
    remember_working_directory(preferences_path,
        QString::fromStdString(document::path_to_utf8(working_directory_)));
}

#include "workspace/editor_windows.inc"

void AssemblyWorkspaceWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if(event->type()==QEvent::PaletteChange || event->type()==QEvent::ThemeChange)
        setWindowIcon(window_title_icon());
    if(event->type()==QEvent::LanguageChange) {
        // Updating command labels needs no toolbar reconstruction or scene work.
        if(auto* action=findChild<QAction*>("mechHerringboneGearAction"))action->setText(tr("Herringbone gear"));
        if(auto* action=findChild<QAction*>("mechInternalHelicalGearAction"))action->setText(tr("Internal helical gear"));
        if(auto* action=findChild<QAction*>("mechSprocketAction"))action->setText(tr("Roller chain sprocket"));
        if(auto* action=findChild<QAction*>("mechRackGearAction"))action->setText(tr("Straight gear rack"));
        if(auto* action=findChild<QAction*>("mechSpiralBevelGearAction"))action->setText(tr("Spiral bevel gear"));
        if(auto* action=findChild<QAction*>("mechHypoidGearAction"))action->setText(tr("Hypoid gear"));
    }
}

AssemblyWorkspaceWindow::~AssemblyWorkspaceWindow() {
    delete second_editor_.data();
    delete FlexibilityMotionController::find(this);
    delete MechanismMotionController::find(this);
    delete controller_settings_dialog_.data();
    delete controller_input_;controller_input_=nullptr;
    stop_render();
    render_tabs_.clear();active_render_page_=nullptr;
    // File Manager pages are owned by file_manager_stack_. Let Qt destroy that
    // subtree with the central widget; deleting QFileSystemModel pages while
    // their stack is still processing filesystem notifications corrupts the
    // Windows heap when the application exits with a File Manager tab open.
    file_manager_tabs_.clear();active_file_manager_=nullptr;preview_tabs_.clear();active_preview_=nullptr;
    for(const auto& [id,page]:browser_tabs_)delete page;
    browser_tabs_.clear();active_browser_=nullptr;
    delete browser_runtime_;browser_runtime_=nullptr;
    // Qt only destroys QObject children (including any open Properties
    // dialog) from inside the QWidget base-class destructor, which runs
    // after every data member of this derived class has already been
    // destroyed. Several dialogs connect to `destroyed` with a lambda that
    // reads or assigns members such as viewer_, tree_, or
    // construction_reference_geometry_ (see e.g.
    // show_construction_properties). Left to Qt's automatic child deletion,
    // that lambda would run against already-freed members and corrupt the
    // heap (observed as a double free on exit). Deleting the dialog here,
    // while the destructor body is still executing and every member is
    // still valid, guarantees its `destroyed` handler runs safely.
    // Embedded Sketcher clears properties_dialog_, whereas tree_edit_dialog_
    // deliberately retains the outer transaction, not its hidden child editor.
    // All internal dialogs are direct window children. Destroy them in reverse
    // creation order so the child cleanup can still restore its living parent.
    // Refresh the list after each deletion because cleanup may retire siblings.
    for(;;) {
        const auto dialogs=findChildren<QDialog*>(QString{},Qt::FindDirectChildrenOnly);
        if(dialogs.empty())break;
        delete dialogs.back();
    }
    properties_dialog_=nullptr;tree_edit_dialog_.clear();
    orientation_dialog_=nullptr;rename_document_dialog_=nullptr;global_settings_dialog_=nullptr;
}

bool AssemblyWorkspaceWindow::confirm_application_close() {
    if (properties_dialog_) {
        properties_dialog_->show();
        properties_dialog_->raise();
        properties_dialog_->activateWindow();
        return false;
    }
    for (auto* dialog : findChildren<QDialog*>()) {
        if (!dialog->isVisible()) continue;
        dialog->raise();
        dialog->activateWindow();
        return false;
    }
    if ((!active_sketch_id_.empty() && !template_sketch() && !symbol_document_sketch()) ||
        (inline_dimension_edit_ && inline_dimension_edit_->isVisible())) {
        QMessageBox::information(this, tr("Neuložené změny"),
            tr("Nejprve dokončete nebo zrušte otevřenou úpravu modelu."));
        return false;
    }
    persist_sketch_views();
    std::vector<std::string> dirty;
    QStringList names;
    if(!main_editor_)for (const auto& state : workspace_.documents()) {
        const auto id = std::visit([](const auto& value) {
            if constexpr (std::is_same_v<std::decay_t<decltype(value)>, workspace::DrawingState>)
                return value.document().document_id;
            else return value.session.document().document_id;
        }, state);
        if (workspace::family_owner(workspace_, id) != id ||
            !workspace::document_needs_save(workspace_, id)) continue;
        dirty.push_back(id);
        names.push_back(std::visit([](const auto& value) {
            if (!value.path.empty()) return QString::fromStdString(document::path_to_utf8(value.path.filename()));
            if constexpr (std::is_same_v<std::decay_t<decltype(value)>, workspace::DrawingState>)
                return QString::fromStdString(value.document().name);
            else return QString::fromStdString(value.session.document().name);
        }, state));
        if (names.back().isEmpty()) names.back() = QString::fromStdString(id);
    }
    QList<DxfEditor*> drawings;
    for(const auto& [id,page]:preview_tabs_)if(auto* d=dynamic_cast<DxfEditor*>(page);d&&d->dirty()){
        drawings.append(d);names.append(QFileInfo(d->file()).fileName());
    }
    QList<FigureTab*> figures;
    for(const auto& [id,page]:preview_tabs_)if(auto* f=dynamic_cast<FigureTab*>(page);f&&f->dirty()){
        figures.append(f);names.append(QFileInfo(id.mid(8)).fileName());
    }
    if (dirty.empty()&&drawings.isEmpty()&&figures.isEmpty()) return true;
    QMessageBox prompt(QMessageBox::Warning, tr("Neuložené změny"),
        tr("Před zavřením aplikace uložit změny v těchto dokumentech?") +
            QStringLiteral("\n\n") + names.join('\n'),
        QMessageBox::SaveAll | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.setObjectName("applicationCloseConfirmation");
    prompt.setDefaultButton(QMessageBox::Cancel);
    const auto answer = prompt.exec();
    if (answer == QMessageBox::Discard) return true;
    if (answer != QMessageBox::SaveAll) return false;
    for(auto* d:drawings)if(!d->save())return false;
    for(auto* f:figures)if(!f->save())return false;
    if(dirty.empty())return true;
    const auto active = workspace_.active_document_id();
    const auto displayed = workspace_.displayed_document_id();
    const auto occurrence = workspace_.active_occurrence_path();
    for (const auto& id : dirty) {
        workspace_.activate(id);
        workspace_.display_top_level(id);
        save_active_document();
        if (workspace::document_needs_save(workspace_, id)) {
            if (workspace_.find(displayed)) workspace_.display_top_level(displayed);
            if (!occurrence.empty()) static_cast<void>(workspace_.activate_occurrence(displayed, assembly::InstancePath::decode(occurrence)));
            else if (workspace_.find(active)) workspace_.activate(active);
            refresh_tabs();
            preserve_view_on_refresh_ = true;
            refresh_scene();
            return false;
        }
    }
    return true;
}

void AssemblyWorkspaceWindow::closeEvent(QCloseEvent* event) {
    event->ignore();
    if (closing_) return;
    QScopedValueRollback<bool> closing(closing_, true);
    if(second_editor_&&!second_editor_->close())return;
    if (!confirm_application_close()) return;
    if(main_editor_) {
        auto* main=main_editor_.data();
        main->synchronize_editor();
        main->second_editor_.clear();
        event->accept();
        return;
    }
    if (restart_requested_) {
        RestartState next;
        next.working_directory = QString::fromStdString(document::path_to_utf8(working_directory_));
        next.settings_directory = QFileInfo(application_settings_.config_path).absolutePath();
        for (int index = 0; index < tabs_->count(); ++index) {
            const auto id = workspace::family_owner(workspace_, tabs_->tabData(index).toString().toStdString());
            const auto* state = workspace_.find(id);
            if (!state) continue;
            const auto path = std::visit([](const auto& value) { return value.path; }, *state);
            std::error_code error;
            if (path.empty() || !std::filesystem::is_regular_file(path, error)) continue;
            const auto file = QString::fromStdString(document::path_to_utf8(path));
            if (!next.documents.contains(file)) next.documents.push_back(file);
        }
        restart_state_ = std::move(next);
    }
    event->accept();
}

void AssemblyWorkspaceWindow::request_language_restart() {
    if(main_editor_){main_editor_->request_language_restart();return;}
    if (QMessageBox::question(this, tr("Změna jazyka"),
        tr("Pro sjednocení všech nabídek a panelů je nutné znovu otevřít aplikaci. Restartovat nyní?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes) return;
    QScopedValueRollback<bool> requested(restart_requested_, true);
    close();
}

} // namespace zima::app
