#include "../model_tree.hpp"
#include <QElapsedTimer>
#include <QScopeGuard>
#include <cstdio>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/feature_groups.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/component_copy.hpp>
#include <zima/workspace/metadata_operations.hpp>
#include "workspace_internal.hpp"
#include "../cad_rain.hpp"
#include "../command_console.hpp"
#include "../workspace_preferences.hpp"
#include "../sketch_confirmation_controls.hpp"
#include <zima/ui/operation_elapsed.hpp>
#include "ordinary_selection.hpp"
#include "../thumbnail_image.hpp"
#include "../pdm_thumbnail.hpp"
#include "../document_view_transition.hpp"
#include "../branding_image.hpp"
#include <zima/ui/operation_activity.hpp>
#include <zima/workspace/symbol_operations.hpp>
#include "updateservice.h"
#include <zima_build_info.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/file_removal_operations.hpp>
#include <zima/workspace/file_rename_operations.hpp>
#include <zima/command_host/host.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/versioned_file.hpp>
#include <QSvgRenderer>
#include <QPainter>
#include "../surface_wire_visibility.hpp"
#include "../file_manager_tab.hpp"
#include "../directory_metadata.hpp"
#include <QSaveFile>
#include <QSettings>

namespace zima::app {
using namespace workspace_detail;

namespace {


class RenameDocumentDialog final : public zima::ui::PropertiesSubWindow {
public:
    RenameDocumentDialog(const QString& initial_name,
                         std::function<QString(QString)> accepted,
                         const ApplicationSettings& settings, QMainWindow* parent,
                         DocumentNaming naming = {})
        : PropertiesSubWindow(settings.text("dialog.rename.title", tr("Přejmenovat")),
                              parent),
          accepted_(std::move(accepted)) {
        setObjectName("renameDocumentDialog");
        set_centered_on_show();
        setMinimumWidth(360);
        auto* form = new QFormLayout;
        name_ = new QLineEdit(initial_name, this);
        name_->setObjectName("renameDocumentName");
        connect(name_, &QLineEdit::textEdited, this, [this, naming](const QString& text) {
            const auto convert = [&naming](QString input) {
                // Preserve an unfinished trailing space, as in New Document.
                input = naming.normalize(input + QLatin1Char('|'));
                input.chop(1);
                return naming.normalize(input); // Keep native extensions lowercase.
            };
            const auto cursor = convert(text.left(name_->cursorPosition())).size();
            const auto converted = convert(text);
            if (converted != text) {
                name_->setText(converted);
                name_->setCursorPosition(static_cast<int>(cursor));
            }
        });
        form->addRow(settings.text("dialog.rename.label", tr("Nový název:")), name_);
        content_layout()->addLayout(form);
        error_ = new QLabel(this);
        error_->setObjectName("renameDocumentError");
        error_->setWordWrap(true);
        error_->setStyleSheet(QStringLiteral("color:#F08A85;"));
        error_->hide();
        content_layout()->addWidget(error_);
        setAttribute(Qt::WA_DeleteOnClose);
    }

private:
    QLineEdit* name_{};
    QLabel* error_{};
    std::function<QString(QString)> accepted_;

    bool submit() override {
        const QString error = accepted_(name_->text().trimmed());
        if (!error.isEmpty()) {
            error_->setText(error);
            error_->show();
            return false;
        }
        return true;
    }
};

class AboutSubWindow final : public zima::ui::PropertiesSubWindow {
public:
    explicit AboutSubWindow(QMainWindow* parent)
        : PropertiesSubWindow(QObject::tr("O aplikaci ZIMA-CAD"), parent) {
        setMinimumWidth(520);
        setObjectName("aboutDialog");
        auto* artwork = new QLabel(this);
        artwork->setObjectName("aboutCompanyLogo");
        artwork->setAlignment(Qt::AlignCenter);
        const auto pixmap=branding_pixmap(QStringLiteral(":/zima/branding/ZIMA-Engineering.svg"),{420,100},palette(),devicePixelRatioF());
        if (!pixmap.isNull()) {
            artwork->setPixmap(pixmap);
            content_layout()->addWidget(artwork);
        }
        auto* description = new QLabel(
            QObject::tr(
                "ZIMA-CAD\nOpen-source parametrický 3D CAD založený na geometrickém "
                "jádře OCCT a napsaný v jazyce C++.\n\n"
                "Vydání: ZIMA-CAD-%1")
                .arg(QString::fromUtf8(distribution::version.data(), static_cast<qsizetype>(distribution::version.size()))),
            this);
        description->setObjectName(QStringLiteral("aboutDescription"));
        description->setAlignment(Qt::AlignCenter);
        description->setWordWrap(true);
        content_layout()->addWidget(description);
        auto* author = new QLabel(QObject::tr("Autor koncepce a vývoje: %1\n%2")
            .arg(QString::fromUtf8("Ing. Vladimír Zima"), QStringLiteral("ZIMA-Engineering")), this);
        author->setObjectName("aboutAuthor");
        author->setAlignment(Qt::AlignCenter);
        author->setWordWrap(true);
        content_layout()->addWidget(author);
        auto* contact = new QLabel(QStringLiteral(
            "<a href=\"mailto:kontakt@zima-engineering.cz\">kontakt@zima-engineering.cz</a><br>"
            "<a href=\"https://www.zima-engineering.cz\">www.zima-engineering.cz</a>"), this);
        contact->setObjectName("aboutContact");
        contact->setAlignment(Qt::AlignCenter);
        contact->setOpenExternalLinks(true);
        contact->setTextInteractionFlags(Qt::TextBrowserInteraction);
        content_layout()->addWidget(contact);
        setAttribute(Qt::WA_DeleteOnClose);
    }

private:
    bool submit() override { return true; }
};

} // namespace



void AssemblyWorkspaceWindow::begin_status_operation(
    const QString& message, bool immediate) {
    if (!operation_activity_->update_message(status_activity_token_, message))
        status_activity_token_ = operation_activity_->begin(message,nullptr,immediate
            ?ui::OperationActivity::Presentation::Immediate:ui::OperationActivity::Presentation::Deferred);
    ++operation_progress_generation_;
    operation_progress_->setRange(0, 0);
    operation_progress_->setProperty("operationMessage",message);
    operation_progress_->setFormat(ui::operation_elapsed_text(message,ui::operation_elapsed_milliseconds(*operation_activity_)));
    operation_progress_->findChild<QTimer*>("operationElapsedTimer")->start();
    state_->setText(message);
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 1);
}

void AssemblyWorkspaceWindow::update_status_operation(
    const QString& message, int value, int maximum) {
    if (!operation_activity_->update_message(status_activity_token_, message)) {
        begin_status_operation(message);
    }
    if (maximum == 0) {
        operation_progress_->setRange(0, 0);
    } else if (maximum > 0) {
        operation_progress_->setRange(0, maximum);
    }
    if (value >= 0 && operation_progress_->maximum() > 0) {
        operation_progress_->setValue(
            std::clamp(value, operation_progress_->minimum(),
                       operation_progress_->maximum()));
    }
    const bool percentage = operation_progress_->maximum() > 0;
    operation_progress_->setProperty("operationMessage",message);
    const auto timed_message=ui::operation_elapsed_text(message,ui::operation_elapsed_milliseconds(*operation_activity_));
    operation_progress_->setFormat(
        percentage ? timed_message + QStringLiteral(" — %p%") : timed_message);
    state_->setText(message);
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 1);
}

void AssemblyWorkspaceWindow::finish_status_operation(
    const QString& message, bool success) {
    const auto elapsed=ui::operation_elapsed_milliseconds(*operation_activity_);
    operation_activity_->end(status_activity_token_);
    status_activity_token_ = 0;
    operation_progress_->findChild<QTimer*>("operationElapsedTimer")->stop();
    synchronize_instance_files();
    operation_progress_->setRange(0, 100);
    operation_progress_->setValue(success ? 100 : 0);
    operation_progress_->setFormat(elapsed<0?message:ui::operation_elapsed_text(message,elapsed));
    state_->setText(message);
    // Keep the shared status publisher's diagnostic intact; elapsed time is
    // presentation, and a still-active parent owns the central feedback.
    if (!operation_activity_->active() && message != tr("Připraveno."))
        command_guidance_->set_message(operation_progress_->format(), true);
    const int generation = ++operation_progress_generation_;
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 1);
    QTimer::singleShot(1400, this, [this, generation] {
        if (generation == operation_progress_generation_) {
            operation_progress_->hide();
        }
    });
}

static bool write_model_thumbnail(const QString& path,const QImage& frame,
                                  const std::map<QString,FileManagerTab*>& pages) {
    // A catalogue mannequin shares an authored preview with its GLB.
    // A view capture would both cover that image and shadow it for the Part.
    const QFileInfo document(path);
    const auto base=document.completeBaseName();
    if(document.suffix().compare("prtz",Qt::CaseInsensitive)==0&&
       document.dir().exists(base+".glb")&&
       document.dir().exists("0000-index/thumbnails/"+base+".png")) {
        QSettings catalogue(document.dir().filePath("0000-index/metadata.ini"),QSettings::IniFormat);
        if(catalogue.contains("Parts/"+base+"/figure_height_mm")) {
            for(const auto& [id,page]:pages)page->model_saved(path);
            return true;
        }
    }
    QImage image=compact_thumbnail_image(frame).scaled(320,240,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    const QString thumbnail=document_thumbnail_path(path);const QFileInfo output(thumbnail);
    if(image.isNull()||!QDir().mkpath(output.absolutePath()))return false;
    mark_pdm_thumbnail(image,path);
    QSaveFile file(thumbnail);
    if(!file.open(QIODevice::WriteOnly)||!image.save(&file,"PNG")||!file.commit())return false;
    QSettings metadata(QDir(document.absolutePath()).filePath("0000-index/metadata.ini"),QSettings::IniFormat);metadata.setAtomicSyncRequired(true);
    metadata.setValue("Files/"+document.fileName()+"/Thumbnail",QDir(document.absolutePath()).relativeFilePath(thumbnail));metadata.sync();
    // Parts consumes basename images. Keep this interoperable alias only when
    // it is unambiguous; exact-extension previews always remain independent.
    const auto siblings=QDir(document.absolutePath()).entryList({document.completeBaseName()+".prtz",document.completeBaseName()+".asmz",document.completeBaseName()+".drwz"},QDir::Files);
    if(siblings.size()==1){QSaveFile alias(QDir(output.absolutePath()).filePath(document.completeBaseName()+".png"));if(alias.open(QIODevice::WriteOnly)&&image.save(&alias,"PNG"))alias.commit();}
    for(const auto& [id,page]:pages)page->model_saved(path);
    return true;
}

void AssemblyWorkspaceWindow::save_model_thumbnail(const QString& path) {
    // Capture only the document actually displayed. An activated nested Part
    // must never receive a thumbnail of the enclosing Assembly.
    if(!viewer_||!viewer_->isVisible()||workspace_.active_document_id()!=workspace_.displayed_document_id())return;
    if(!write_model_thumbnail(path,viewer_->grabFramebuffer(),file_manager_tabs_))
        state_->setText(tr("Dokument je uložen, ale miniaturu nelze vytvořit."));
}

void AssemblyWorkspaceWindow::save_active_assembly() {
    const bool profile_save=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_DOCUMENT_SAVE");
    QElapsedTimer save_clock;
    if(profile_save)save_clock.start();
    const auto phase=[&](const char* label) {
        if(profile_save)std::fprintf(stderr,"Assembly save %s ms=%.2f\n",label,save_clock.nsecsElapsed()/1e6);
    };
    persist_sketch_views();
    auto* assembly = workspace_.open_assembly(workspace_.active_document_id());
    if (assembly == nullptr) return;
    QString path = QString::fromStdString(zima::document::path_to_utf8(assembly->path));
    if (path.isEmpty()) path = save_file(
        this, application_settings_.text("file.save_assembly", tr("Uložit sestavu ZIMA-CAD")),
        QString::fromStdString(zima::document::path_to_utf8(working_directory_ / "assembly.asmz")),
        application_settings_.text("file.filter.assembly",
            tr("Sestava ZIMA-CAD (*.asmz)")), "asmz",
        application_settings_.translations);
    if (path.isEmpty()) return;
    if (!path.endsWith(".asmz", Qt::CaseInsensitive)) {
        auto normalized = std::filesystem::u8path(path.toStdString());
        normalized.replace_extension(".asmz");
        path = QString::fromStdString(zima::document::path_to_utf8(normalized));
    }
    const auto id = assembly->session.document().document_id;
    // Save pumps paint events while writing and refreshing the tabs. Keep the
    // pre-save view on screen and use the same single readback for the thumbnail.
    // The activity indicator is a sibling above the viewer and remains live.
    const bool own_view=id==workspace_.displayed_document_id();
    const auto frame=viewer_&&viewer_->isVisible()?viewer_->grabFramebuffer():QImage{};
    std::optional<DocumentViewTransition> cover;
    if(!frame.isNull()) {
        cover.emplace(viewer_,frame);
        cover->setObjectName("assemblySaveFrame");
        cover->show();
        cover->raise();
    }
    const auto thumbnail=[&] {
        if(own_view&&viewer_&&viewer_->isVisible()&&!write_model_thumbnail(path,frame,file_manager_tabs_))
            state_->setText(tr("Dokument je uložen, ale miniaturu nelze vytvořit."));
    };
    // Keep the existing elapsed-time overlay and present this operation's
    // phase above the frozen frame, also during synchronous preparation.
    const auto place_progress=[this] {
        const auto width=std::min(620,std::max(1,viewer_->width()-24));
        operation_progress_->setGeometry(QRect(viewer_->mapTo(this,QPoint((viewer_->width()-width)/2,12)),
            QSize(width,operation_progress_->height())));
        operation_progress_->show();
        operation_progress_->raise();
    };
    const auto retire=qScopeGuard([this]{operation_progress_->hide();});
    begin_status_operation(tr("Ukládám sestavu %1…").arg(QFileInfo(path).fileName()),true);
    place_progress();
    operation_progress_->repaint();
    std::optional<workspace::DocumentSave> pending;
    try {pending=workspace::prepare_document_save_if_needed(
        workspace_,id,std::filesystem::u8path(path.toStdString()));}
    catch(const std::exception& error) {
        finish_status_operation(tr("Uložení sestavy selhalo"),false);
        report_operation_error(application_settings_.text("message.save_failed",
            tr("Uložení se nezdařilo")),QObject::tr(error.what()));return;
    }
    phase("prepared");
    if(!pending){thumbnail();finish_status_operation(tr("Sestava uložena: %1").arg(QFileInfo(path).fileName()));return;}
    try {
        auto job = std::move(*pending);
        std::size_t total=0;
        static_cast<void>(job.allows_targets([&](const auto&){++total;return true;}));
        std::atomic_size_t written{};
        QTimer poll;
        const auto writing=[&] {
            const auto done=written.load(std::memory_order_relaxed);
            const auto message=tr("Writing files · %1/%2").arg(done).arg(total);
            // Do not pump a nested event loop from this timer.
            operation_progress_->setProperty("operationMessage",message);
            operation_progress_->setFormat(ui::operation_elapsed_text(message,
                ui::operation_elapsed_milliseconds(*operation_activity_)));
            place_progress();
        };
        connect(&poll,&QTimer::timeout,this,writing);
        writing();poll.start(125);
        const auto saved = run_background_task([job = std::move(job),&written] { return job.write(&written); });
        poll.stop();
        phase("written");
        update_status_operation(tr("Aktualizuji stav dokumentu…"));
        if (!workspace::complete_document_save(workspace_, saved))
            throw std::runtime_error(tr("Uložený dokument byl mezitím zavřen nebo změnil cestu.").toStdString());
        phase("completed");
        thumbnail();
        phase("thumbnail");
        change_working_directory(workspace_.open_assembly(id)->path.parent_path());
        phase("directory");
        refresh_tabs();
        phase("tabs");
        finish_status_operation(tr("Sestava uložena: %1").arg(
            QFileInfo(path).fileName()));
    } catch (const std::exception& error) {
        finish_status_operation(tr("Uložení sestavy selhalo"), false);
        report_operation_error(
            application_settings_.text("message.save_failed", tr("Uložení se nezdařilo")),
            error.what());
    }
}

void AssemblyWorkspaceWindow::save_active_document() {
    if(workspace_.part_read_only(workspace_.active_document_id()))return;
    persist_sketch_views();
    if(workspace::is_symbol_document(workspace_,workspace_.active_document_id())){save_symbol_document(false);return;}
    if(template_sketch()||(workspace_.open_part(workspace_.active_document_id())&&workspace_.open_part(workspace_.active_document_id())->native_drawing_template)){save_template_document(false);return;}
    if(auto* drawing=workspace_.open_drawing(workspace_.active_document_id())) {
        QString path=QString::fromStdString(zima::document::path_to_utf8(drawing->path));
        if(path.isEmpty()) path=save_file(
            this, application_settings_.text("file.save_drawing", tr("Uložit výkres")),
            QString::fromStdString(zima::document::path_to_utf8(working_directory_ / "drawing.drwz")),
            application_settings_.text("file.filter.drawing",
                tr("Výkres ZIMA-CAD (*.drwz)")), "drwz",
            application_settings_.translations);
        if(path.isEmpty()) return;
        if(!path.endsWith(".drwz", Qt::CaseInsensitive)) {
            auto normalized = std::filesystem::u8path(path.toStdString());
            normalized.replace_extension(".drwz");
            path = QString::fromStdString(zima::document::path_to_utf8(normalized));
        }
        const auto id = drawing->document().document_id;
        begin_status_operation(tr("Ukládám výkres %1…").arg(QFileInfo(path).fileName()),true);
        std::optional<workspace::DocumentSave> pending;
        try {pending=workspace::prepare_document_save_if_needed(
            workspace_,id,std::filesystem::u8path(path.toStdString()));}
        catch(const std::exception& error) {
            finish_status_operation(tr("Uložení výkresu selhalo"),false);
            report_operation_error(application_settings_.text("message.save_failed",
                tr("Uložení se nezdařilo")),QObject::tr(error.what()));return;
        }
        if(!pending){finish_status_operation(tr("Výkres uložen: %1").arg(QFileInfo(path).fileName()));return;}
        try {
            update_status_operation(
                tr("Zapisuji listy, pohledy a popisové pole…"), -1, 0);
            auto job = std::move(*pending);
            const auto saved = run_background_task([job = std::move(job)] { return job.write(); });
            if (!workspace::complete_document_save(workspace_, saved))
                throw std::runtime_error(tr("Uložený dokument byl mezitím zavřen nebo změnil cestu.").toStdString());
            change_working_directory(workspace_.open_drawing(id)->path.parent_path());
            drawing_workspace_->edit_workspace_document(id);
            update_status_operation(tr("Aktualizuji stav dokumentu…"));
            refresh_tabs();
            finish_status_operation(tr("Výkres uložen: %1").arg(
                QFileInfo(path).fileName()));
        }
        catch(const std::exception& error) {
            finish_status_operation(tr("Uložení výkresu selhalo"), false);
            report_operation_error(
                application_settings_.text("message.save_failed", tr("Uložení se nezdařilo")),
                error.what()); }
        return;
    }
    if (workspace_.open_assembly(workspace_.active_document_id()) != nullptr) {
        save_active_assembly();
        return;
    }
    auto* part = workspace_.open_part(workspace_.active_document_id());
    if (part == nullptr) return;
    QString path = QString::fromStdString(zima::document::path_to_utf8(part->path));
    if (path.isEmpty()) path = save_file(
        this, application_settings_.text("file.save_part", tr("Uložit díl ZIMA-CAD")),
        QString::fromStdString(zima::document::path_to_utf8(working_directory_ / "part.prtz")),
        application_settings_.text("file.filter.part",
            tr("Díl ZIMA-CAD (*.prtz)")), "prtz",
        application_settings_.translations);
    if (path.isEmpty()) return;
    if (!path.endsWith(".prtz", Qt::CaseInsensitive)&&!path.endsWith(".toolz", Qt::CaseInsensitive)) {
        auto normalized = std::filesystem::u8path(path.toStdString());
        normalized.replace_extension(".prtz");
        path = QString::fromStdString(zima::document::path_to_utf8(normalized));
    }
    const auto id = part->session.document().document_id;
    begin_status_operation(tr("Ukládám Part %1…").arg(QFileInfo(path).fileName()),true);
    std::optional<workspace::DocumentSave> pending;
    try {pending=workspace::prepare_document_save_if_needed(
        workspace_,id,std::filesystem::u8path(path.toStdString()));}
    catch(const std::exception& error) {
        finish_status_operation(tr("Uložení Partu selhalo"),false);
        report_operation_error(application_settings_.text("message.save_failed",
            tr("Uložení se nezdařilo")),QObject::tr(error.what()));return;
    }
    if(!pending){save_model_thumbnail(path);finish_status_operation(tr("Part uložen: %1").arg(QFileInfo(path).fileName()));return;}
    try {
        update_status_operation(
            tr("Připravuji neměnný snímek dokumentu…"));
        auto job = std::move(*pending);
        update_status_operation(
            tr("Zapisuji parametry, B-Rep a data pro View…"), -1, 0);
        const auto saved = run_background_task([job = std::move(job)] { return job.write(); });
        if (!workspace::complete_document_save(workspace_, saved))
            throw std::runtime_error(tr("Uložený dokument byl mezitím zavřen nebo změnil cestu.").toStdString());
        save_model_thumbnail(path);
        change_working_directory(workspace_.open_part(id)->path.parent_path());
        update_status_operation(tr("Aktualizuji stav dokumentu…"));
        refresh_tabs();
        // Saving changes persistence state and the tab's dirty marker only.
        // Rebuilding an unchanged scene would invoke the viewer's automatic
        // fit and unexpectedly move the user's camera.
        finish_status_operation(tr("Part uložen: %1").arg(
            QFileInfo(path).fileName()));
    } catch (const std::exception& error) {
        finish_status_operation(tr("Uložení Partu selhalo"), false);
        report_operation_error(
            application_settings_.text("message.save_failed", tr("Uložení se nezdařilo")),
            error.what());
    }
}

void AssemblyWorkspaceWindow::save_active_document_as() {
    const bool catalogue=workspace_.part_read_only(workspace_.active_document_id());
    if(!catalogue)persist_sketch_views();
    if(workspace::is_symbol_document(workspace_,workspace_.active_document_id())){save_symbol_document(true);return;}
    if(template_sketch()||(workspace_.open_part(workspace_.active_document_id())&&workspace_.open_part(workspace_.active_document_id())->native_drawing_template)){save_template_document(true);return;}
    const std::string document_id = workspace_.active_document_id();
    if (document_id.empty()) return;
    QString caption;
    std::filesystem::path source_name;
    QString fallback_name;
    QString filter;
    QString suffix;
    if (const auto* drawing = workspace_.open_drawing(document_id)) {
        source_name = drawing->path.filename();
        caption = application_settings_.text("file.save_drawing", tr("Uložit výkres"));
        fallback_name = QStringLiteral("drawing.drwz");
        filter = application_settings_.text("file.filter.drawing",
            tr("Výkres ZIMA-CAD (*.drwz)"));
        suffix = "drwz";
    } else if (const auto* assembly = workspace_.open_assembly(document_id)) {
        source_name = assembly->path.filename();
        caption = application_settings_.text("file.save_assembly",
            tr("Uložit sestavu ZIMA-CAD"));
        fallback_name = QStringLiteral("assembly.asmz");
        filter = application_settings_.text("file.filter.assembly",
            tr("Sestava ZIMA-CAD (*.asmz)"));
        suffix = "asmz";
    } else if (const auto* part = workspace_.open_part(document_id)) {
        source_name = part->path.filename();
        caption = application_settings_.text("file.save_part",
            tr("Uložit díl ZIMA-CAD"));
        fallback_name = QStringLiteral("part.prtz");
        filter = application_settings_.text("file.filter.part",
            tr("Díl ZIMA-CAD (*.prtz)"));
        suffix = "prtz";
        if(QString::fromStdString(document::path_to_utf8(part->path)).endsWith(".toolz",Qt::CaseInsensitive)) {
            fallback_name="tool.toolz";filter=tr("CAM tool (*.toolz)");suffix="toolz";
        }
    } else {
        return;
    }
    if (source_name.empty()) source_name = std::filesystem::u8path(fallback_name.toStdString());
    const QString initial = QString::fromStdString(
        zima::document::path_to_utf8(working_directory_ / source_name));
    QString selected = save_file(this, caption, initial, filter, suffix,
                                 application_settings_.translations);
    if (selected.isEmpty()) return;
    const QString dotted_suffix = QStringLiteral(".") + suffix;
    std::filesystem::path target = std::filesystem::u8path(selected.toStdString());
    if (QString::fromStdString(zima::document::path_to_utf8(target.extension())).compare(
            dotted_suffix, Qt::CaseInsensitive) != 0) {
        target.replace_extension(dotted_suffix.toStdString());
        selected = QString::fromStdString(zima::document::path_to_utf8(target));
    }
    target.replace_filename(std::filesystem::u8path(application_settings_.document_naming(
        zima::document::path_to_utf8(target.filename()))));
    if (const auto owner = workspace_.document_id_for_path(target);
        owner && *owner != document_id) {
        QMessageBox::warning(
            this, tr("Soubor je již otevřen"),
            tr("Cílový soubor již používá jiný otevřený dokument."));
        return;
    }
    // The part library policy also protects the directory from an Assembly
    // Save As. Check the destination before staging anything.
    const auto directory=QString::fromStdU16String(target.parent_path().u16string());
    if((suffix=="prtz"||suffix=="asmz")&&
       !file_manager_can_write(application_settings_,directory,directory)) {
        QMessageBox::warning(this,tr("Uložení kopie se nezdařilo"),tr("The destination is read-only or protected."));
        return;
    }
    begin_status_operation(tr("Připravuji kopii dokumentu a výkresu…"));
    try {
        auto snapshot = workspace_;
        const auto files = run_background_task(
            [snapshot = std::move(snapshot), document_id, target, catalogue,
             search_directory = working_directory_] {
                if(catalogue) {
                    workspace::copy_catalogue_model(snapshot,document_id,target);
                    return std::vector<std::filesystem::path>{target};
                }
                return snapshot.save_copy(document_id, target, search_directory);
            });
        if (!target.parent_path().empty()) change_working_directory(target.parent_path());
        finish_status_operation(tr("Uložena kopie: %1 (%2 souborů)").arg(
            QString::fromStdString(zima::document::path_to_utf8(target.filename()))).arg(files.size()));
    } catch (const std::exception& error) {
        finish_status_operation(tr("Vytvoření kopie selhalo"), false);
        QMessageBox::critical(this, tr("Uložení kopie se nezdařilo"), QObject::tr(error.what()));
    }
}

void AssemblyWorkspaceWindow::change_working_directory(const std::filesystem::path& path,bool required) {
    static_cast<void>(required);
    const bool changed=working_directory_.lexically_normal()!=path.lexically_normal();
    working_directory_=path;
    if(changed && console_)console_->refresh_permissions();
    setProperty("instanceWorkingDirectory",QString::fromStdString(document::path_to_utf8(path)));
    const QString directory=QString::fromStdString(document::path_to_utf8(path));
    for(const auto& [id,page]:file_manager_tabs_)page->set_working_directory(directory);
    if(changed) {
        // Load the new project's overrides over global defaults. Never carry
        // the preceding project's values into a directory without config.ini.
        auto next=ApplicationSettings::load(directory);
        // Existing UI keeps one language until the ordinary restart flow.
        next.language=application_settings_.language;
        next.translations=application_settings_.translations;
        next.qt_translations=application_settings_.qt_translations;
        application_settings_=std::move(next);
        workspace_.part_write_error=part_library_policy(application_settings_);
        cad_rain_->configure(application_settings_.cad_rain,std::chrono::minutes(application_settings_.cad_rain_minutes));
        drawing_workspace_->set_formats_directory(application_settings_.resolved_paths.value("Formats"));
        drawing_workspace_->set_view_defaults(application_settings_);
        command_guidance_->set_guidance_enabled(application_settings_.vladimir);
        sketch_confirmation_->set_overlay_enabled(application_settings_.sketch_view_confirmation);
        if(browser_runtime_)browser_runtime_->configure(application_settings_.browser);
        apply_application_appearance(*qApp,application_settings_);
        apply_application_font(*qApp,application_settings_);
        reload_file_managers();
    }
    auto* peer=main_editor_?main_editor_.data():second_editor_.data();
    if(changed&&peer&&peer->working_directory_!=path)peer->change_working_directory(path,required);
    remember_working_directory(property("workspacePreferencesPath").toString(), directory);
}

void AssemblyWorkspaceWindow::set_working_directory() {
    const QString selected = choose_directory(
        this, application_settings_.text("file.set_working_directory",
            tr("Nastavit pracovní adresář")),
        QString::fromStdString(zima::document::path_to_utf8(working_directory_)),
        application_settings_.translations);
    if (selected.isEmpty()) return;
    const std::filesystem::path target = std::filesystem::u8path(selected.toStdString());
    if (!std::filesystem::is_directory(target)) {
        QMessageBox::warning(this, tr("Neplatný adresář"),
            tr("Vybraná cesta není existující adresář."));
        return;
    }
    change_working_directory(target,true);
    state_->setText(tr("Pracovní adresář: %1").arg(selected));
}

std::optional<std::filesystem::path>
AssemblyWorkspaceWindow::active_document_file_path() const {
    const std::string id = workspace_.active_document_id();
    if (id.empty()) return std::nullopt;
    if (const auto* part = workspace_.open_part(id);
        part != nullptr && !part->path.empty()) return part->path;
    if (const auto* assembly = workspace_.open_assembly(id);
        assembly != nullptr && !assembly->path.empty()) return assembly->path;
    if (const auto* drawing = workspace_.open_drawing(id);
        drawing != nullptr && !drawing->path.empty()) return drawing->path;
    return std::nullopt;
}

void AssemblyWorkspaceWindow::refresh_delete_file_actions() {
    const auto target = active_document_file_path();
    const bool has_saved_document = target.has_value() && std::filesystem::is_regular_file(*target);
    if(workspace_.part_read_only(workspace_.active_document_id())) {
        rename_document_action_->setEnabled(false);
        delete_current_file_action_->setEnabled(false);
        return;
    }
    const auto active=workspace_.active_document_id();
    const auto* drawing=workspace_.open_drawing(workspace_.displayed_document_id());
    rename_document_action_->setEnabled((drawing&&!drawing->path.empty()&&std::filesystem::is_regular_file(drawing->path))||
        has_saved_document||(!active.empty()&&workspace::family_owner(workspace_,active)!=active));
    delete_current_file_action_->setEnabled(has_saved_document);
}

bool AssemblyWorkspaceWindow::native_file_operation_ready(QDialog* own_dialog) {
    QDialog* other = nullptr;
    for (auto* dialog : findChildren<QDialog*>())
        if (dialog != own_dialog && dialog->isVisible()) { other = dialog; break; }
    const auto* modal = QApplication::activeModalWidget();
    const bool editing = other || (modal && modal != own_dialog) || properties_dialog_ ||
        !active_sketch_id_.empty() || template_sketch() ||
        (tree_ && tree_->property("commandSelectionActive").toBool());
    if (!editing) return true;
    state_->setText(tr("Nejprve dokončete nebo zrušte otevřené vlastnosti."));
    if (other) other->raise();
    else if (properties_dialog_) properties_dialog_->raise();
    return false;
}

void AssemblyWorkspaceWindow::add_object_rename_action(QMenu& menu,const std::string& document,const std::string& kind,const std::string& object) {
    if(properties_dialog_||!active_sketch_id_.empty()||(document!=workspace_.active_document_id()&&
        !(document==workspace_.displayed_document_id()&&workspace_.open_drawing(document))))return;
    const auto initial=workspace::tree_object_name(workspace_,document,kind,object);
    if(!initial)return;
    auto* action=menu.addAction(resource_icon("rename"),tr("Přejmenovat…"));action->setObjectName("renameTreeItemAction");
    connect(action,&QAction::triggered,this,[this,document,kind,object,initial] {
        auto* dialog=new RenameDocumentDialog(QString::fromStdString(*initial),[this,document,kind,object](QString name) {
            try {static_cast<void>(workspace::rename_tree_object(workspace_,document,kind,object,name.toStdString()));return QString{};}
            catch(const std::exception& error){return tr(error.what());}
        },application_settings_,this);
        dialog->setObjectName("renameTreeItemDialog");
        dialog->findChild<QLineEdit*>("renameDocumentName")->setObjectName("renameTreeItemName");
        properties_dialog_=dialog;
        connect(dialog,&QDialog::finished,this,[this,dialog](int result) {
            if(properties_dialog_==dialog)properties_dialog_=nullptr;
            if(result==QDialog::Accepted){preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();}
        });
        dialog->show();
    });
}

void AssemblyWorkspaceWindow::add_tree_rename_action(QMenu& menu,QTreeWidgetItem* item) {
    if(!item||properties_dialog_||!active_sketch_id_.empty())return;
    if(item->data(0,Qt::UserRole+3).toString().startsWith("document-section")&&!section_tree_editable(item))return;
    const auto target=workspace_.open_drawing(workspace_.displayed_document_id())?workspace_.displayed_document_id():workspace_.active_document_id();
    if(!item->parent()||item==model_tree_root(tree_)) {
        if(item->data(0,Qt::UserRole+3)=="assembly-model-group")return;
        if(!workspace_.open_drawing(workspace_.displayed_document_id())&&item!=model_tree_root(tree_))return;
        if(target!=workspace_.displayed_document_id())return;
        if(rename_document_action_->isEnabled())menu.addAction(rename_document_action_);
        else add_object_rename_action(menu,target,"document",target);
        return;
    }
    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();
    if(!path.empty()&&path!=resolve_active_occurrence(workspace_.active_document_id()).value_or(std::string{}))return;
    const auto kind=item->data(0,Qt::UserRole+3).toString().toStdString();
    add_object_rename_action(menu,target,kind,item->data(0,Qt::UserRole).toString().toStdString());
}

void AssemblyWorkspaceWindow::add_feature_group_action(QMenu& menu,QTreeWidgetItem* item) {
    if(!item||!item->parent()||properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
    const auto selected=tree_->selectedItems();
    const auto unpack=item->data(0,Qt::UserRole+3)=="feature-group";
    if(!unpack&&(selected.size()<2||!selected.contains(item)))return;
    const auto id=workspace_.active_document_id();
    const auto* part=workspace_.open_part(id);
    const auto* assembly=workspace_.open_assembly(id);
    if((!part&&!assembly)||workspace_.part_read_only(id)||workspace::family_owner(workspace_,id)!=id)return;
    const auto path=workspace_.active_occurrence_path();
    const auto group=item->data(0,Qt::UserRole).toString().toStdString();
    std::vector<std::string> members;
    if(unpack){
        if(item->data(0,Qt::UserRole+1).toString().toStdString()!=path||
           item->data(0,Qt::UserRole+2).toString().toStdString()!=id)return;
    }else{
        auto* parent=item->parent();
        const auto parent_role=parent->data(0,Qt::UserRole+3).toString();
        if(parent_role=="feature-group"||parent_role=="assembly-frame"||parent_role=="part-container")return;
        int first=parent->childCount(),last=-1;
        for(auto* row:selected){
            if(row->parent()!=parent)return;
            const auto index=parent->indexOfChild(row);
            first=std::min(first,index);last=std::max(last,index);
        }
        if(last-first+1!=selected.size())return;
        const auto refs=workspace::family_references(workspace_,id);
        for(int i=first;i<=last;++i){
            auto* row=parent->child(i);
            const auto role=row->data(0,Qt::UserRole+3).toString();
            const auto owner=row->data(0,Qt::UserRole).toString().toStdString();
            const auto location=row->data(0,Qt::UserRole+1).toString().toStdString();
            if(role=="part-occurrence"||role=="assembly-occurrence"){
                if(!assembly||row->data(0,Qt::UserRole+4).toString().toStdString()!=id||
                   location!=zima::assembly::InstancePath::decode(path).child(owner).encoded())return;
            }else if(location!=path||(part?role!="part-container"&&role!="part-body"&&role!="part-body-boolean":
                       role!="assembly-weld"&&role!="assembly-cut"&&role!="assembly-frame"))return;
            if(std::ranges::none_of(refs,[&](const auto& ref){return ref.binding.owner_id==owner&&
                    ref.binding.kind!="dimension"&&ref.binding.kind!="position"&&ref.binding.kind!="group";}))return;
            members.push_back(owner);
        }
    }
    auto* action=menu.addAction(resource_icon("web-folder"),unpack?tr("Ungroup"):tr("Group selected items"));
    action->setObjectName(unpack?"ungroupFeatures":"groupFeatures");
    if(unpack){
        const auto table=workspace::family_table(workspace_,id);
        for(const auto& [key,ref]:table.bindings)if(ref.kind=="group"&&ref.owner_id==group){
            action->setEnabled(false);menu.setToolTipsVisible(true);
            action->setToolTip(tr("Remove the group column from the Family Table first."));
        }
    }
    connect(action,&QAction::triggered,this,[this,id,group,unpack,members]{
        try {
            if(unpack)workspace::ungroup_features(workspace_,id,group);
            else workspace::group_features(workspace_,id,members);
            tree_->clearSelection();viewer_->clear_selection();
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        }catch(const std::exception& e){state_->setText(tr(e.what()));}
    });
}

QAction* AssemblyWorkspaceWindow::exec_tree_menu(QMenu& menu,QTreeWidgetItem* item,const QPoint& position) {
    if(item&&!properties_dialog_&&active_sketch_id_.empty())if(auto* part=workspace_.open_part(workspace_.active_document_id())) {
        const auto role=item->data(0,Qt::UserRole+3).toString();
        std::optional<std::string> owner;
        const auto id=item->data(0,Qt::UserRole).toString().toStdString();
        const auto& document=part->session.document();
        if(role=="general-surface-boundary") {
            const auto* feature=document.find_container(id);const auto index=item->data(0,Qt::UserRole+6).toUInt();
            if(feature&&index<feature->general_surface.boundaries.size())owner=surface_boundary_wire_owner(feature->general_surface.boundaries[index]);
        }else if(role=="part-sketch"||role=="part-construction")owner=surface_wire_owner(document,id);
        else if(role=="part-container")owner=surface_wire_container_owner(document,id);
        if(owner) {
            const bool visible=!hidden_surface_wires(document).contains(*owner);
            auto* visibility=menu.addAction(resource_icon(visible?"hide":"show"),visible?tr("Skrýt"):tr("Zobrazit"));
            visibility->setObjectName("surfaceWireVisibilityAction");
            connect(visibility,&QAction::triggered,this,[this,document_id=document.document_id,owner=*owner,visible] {
                auto* current=workspace_.open_part(document_id);if(!current)return;
                auto next=current->session.document();next.surface_wire_visibility[owner]=!visible;
                current->session.commit(std::move(next),current->session.calculated_boundaries());
                viewer_->clear_selection();tree_->clearSelection();
                preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
            });
        }
    }
    add_feature_group_action(menu,item);
    add_tree_rename_action(menu,item);
    return menu.exec(tree_->viewport()->mapToGlobal(position));
}

void AssemblyWorkspaceWindow::rename_document_file(std::string document_id) {
    if (rename_document_dialog_) { rename_document_dialog_->raise(); return; }
    if (!native_file_operation_ready()) return;
    const auto id = document_id.empty()?(workspace_.open_drawing(workspace_.displayed_document_id())?
        workspace_.displayed_document_id():workspace_.active_document_id()):document_id;
    if(workspace_.part_read_only(id))return;
    const bool family_instance=!id.empty()&&workspace::family_owner(workspace_,id)!=id;
    const auto* selected=workspace_.find(id);
    const auto target=selected?std::visit([](const auto& value)->std::optional<std::filesystem::path> {
        return value.path.empty()?std::nullopt:std::optional<std::filesystem::path>{value.path};
    },*selected):std::nullopt;
    if (!target&&!family_instance) return;
    const auto old_path = target?std::filesystem::absolute(*target).lexically_normal():std::filesystem::path{};
    const auto text_path = [](const auto& path) { return QString::fromStdString(document::path_to_utf8(path)); };
    const auto initial=family_instance?QString::fromStdString(workspace::user_parameters(workspace_,id).flat.at("name")):text_path(old_path.filename());
    auto* dialog = new RenameDocumentDialog(initial,
        [this, id, old_path, text_path, family_instance](QString name) -> QString {
            name=application_settings_.document_naming.normalize(name);
            if (!native_file_operation_ready(rename_document_dialog_))
                return tr("Nejprve dokončete nebo zrušte otevřené vlastnosti.");
            const auto* current = workspace_.find(id);
            if(family_instance) {
                if(!current)return tr("Dokument již není otevřený.");
                try {
                    auto values=workspace::user_parameters(workspace_,id);
                    values.flat["name"]=name.toStdString();values.values["name"][""]=name.toStdString();
                    static_cast<void>(workspace::set_user_parameters(workspace_,id,std::move(values)));
                    apply_console_change({command_host::ChangeKind::Rename,id});
                    return {};
                }catch(const std::exception& error){return tr(error.what());}
            }
            if (!current || std::visit([](const auto& state) {
                    return std::filesystem::absolute(state.path).lexically_normal();
                }, *current) != old_path)
                return tr("Open documents changed before native file rename.");
            bool started = false;
            try {
                auto job = workspace::prepare_document_file_rename(workspace_, id, name.toStdString(), working_directory_, application_settings_.document_naming);
                const auto progress = tr("Přejmenovávám %1…").arg(text_path(old_path.filename()));
                begin_status_operation(progress); update_status_operation(progress, -1, 0); started = true;
                run_background_task([&job] { job.stage(); });
                const auto result = job.commit(workspace_);
                if (!result.ok()) {
                    auto message = tr(result.message.c_str()) + QStringLiteral("\n") + text_path(result.failed_path);
                    if (!result.recovery_paths.empty()) {
                        message += QStringLiteral("\n") + tr("Original files could not all be restored. Recovery data:");
                        for (const auto& path : result.recovery_paths) message += QStringLiteral("\n") + text_path(path);
                    }
                    if (result.changed) apply_console_change({command_host::ChangeKind::Files, id});
                    finish_status_operation(message, false);
                    return message;
                }
                if (result.changed) apply_console_change({command_host::ChangeKind::Rename, id});
                finish_status_operation(tr("Soubor přejmenován na %1").arg(text_path(result.to.filename())), true);
                return {};
            } catch (const std::exception& error) {
                const auto message = tr(error.what());
                if (started) finish_status_operation(message, false);
                return message;
            }
        }, application_settings_, this, application_settings_.document_naming);
    rename_document_dialog_ = dialog;
    connect(dialog, &QObject::destroyed, this, [this, dialog] {
        if (rename_document_dialog_ == dialog) rename_document_dialog_ = nullptr;
    });
    dialog->show();
}

void AssemblyWorkspaceWindow::delete_current_document_file() {
    delete_document_file();
}

void AssemblyWorkspaceWindow::delete_document_file() {
    if (!native_file_operation_ready()) return;
    const auto id = workspace_.active_document_id();
    if (id.empty()) return;
    const auto title = tr("Odstranit aktuální soubor");
    try {
        // This is a read-only draft; Yes confirms deletion and any stated discard.
        const auto plan = workspace::prepare_document_file_removal(workspace_, id, true);
        const auto name = QString::fromStdString(document::path_to_utf8(plan.path().filename()));
        auto message = tr("Opravdu chcete odstranit soubor %1?").arg(name);
        if (plan.has_unsaved_changes())
            message += QStringLiteral("\n\n") + tr("Unsaved changes in this document will also be discarded.");
        if (QMessageBox::warning(this, title, message, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        const auto result = workspace::remove_document_file(workspace_, plan);
        if (!result.closed_document.empty())
            apply_console_change({command_host::ChangeKind::Close, workspace_.displayed_document_id()});
        else refresh_delete_file_actions();
        if (!result.ok()) {
            const auto failed_path = QString::fromStdString(document::path_to_utf8(result.failed_path));
            QMessageBox::critical(this, tr("Odstranění selhalo"), tr(result.message.c_str()) +
                QStringLiteral("\n") + failed_path + QStringLiteral("\n") +
                tr("Files removed before the failure:") + QStringLiteral(" ") + QString::number(result.removed.size()));
            return;
        }
        state_->setText(tr("Soubor %1 odstraněn.").arg(name));
    } catch (const std::exception& error) {
        QMessageBox::critical(this, tr("Odstranění selhalo"), tr(error.what()));
    }
}

void AssemblyWorkspaceWindow::offer_system_setup() {
    if(GlobalSettingsDialog::needs_initial_setup(application_settings_))
        QTimer::singleShot(0,this,[this]{show_global_settings(true,true);});
}

void AssemblyWorkspaceWindow::show_global_settings(bool system_setup,bool first_launch) {
    if(controller_settings_dialog_) {controller_settings_dialog_->raise();controller_settings_dialog_->activateWindow();return;}
    if (global_settings_dialog_ != nullptr) {
        global_settings_dialog_->raise();
        global_settings_dialog_->activateWindow();
        return;
    }
    auto pending = application_settings_;
    if(system_setup)pending=ApplicationSettings::load(QFileInfo(application_settings_.installation_root.isEmpty()
        ?application_settings_.base_config_path:application_settings_.installation_root+"/config/config.ini").absolutePath());
    if(!system_setup)pending.language = ApplicationSettings::load(
        QFileInfo(application_settings_.config_path).absolutePath()).language;
    auto* dialog = new GlobalSettingsDialog(std::move(pending), this,system_setup,first_launch);
    dialog->browser_passwords=[this]{ensure_browser_runtime();browser_runtime_->show_passwords();};
    dialog->browser_clear_cookies=[this]{ensure_browser_runtime();browser_runtime_->profile();browser_runtime_->clear_cookies();};
    dialog->browser_clear_cache=[this]{ensure_browser_runtime();browser_runtime_->profile();browser_runtime_->clear_cache();};
    global_settings_dialog_ = dialog;
    connect(dialog, &QDialog::accepted, this, [this,dialog] {
        const auto template_path=dialog->template_to_open();
        const auto previous_working_directory=application_settings_.configured_paths.value("WorkingDirectory");
        auto next = ApplicationSettings::load(
            QFileInfo(application_settings_.config_path).absolutePath());
        const bool language_changed = next.language != application_settings_.language;
        if (language_changed) {
            // Keep every existing and newly opened surface in the current
            // language until the complete workspace window is reconstructed.
            next.language = application_settings_.language;
            next.translations = application_settings_.translations;
            next.qt_translations = application_settings_.qt_translations;
        }
        application_settings_ = std::move(next);
        workspace_.part_write_error=part_library_policy(application_settings_);
        cad_rain_->configure(application_settings_.cad_rain,std::chrono::minutes(application_settings_.cad_rain_minutes));
        if(console_)console_->refresh_permissions();
        command_guidance_->set_guidance_enabled(application_settings_.vladimir);
        sketch_confirmation_->set_overlay_enabled(application_settings_.sketch_view_confirmation);
        reload_file_managers();
        if(browser_runtime_)browser_runtime_->configure(application_settings_.browser);
        drawing_workspace_->set_formats_directory(application_settings_.resolved_paths.value("Formats"));
        drawing_workspace_->set_view_defaults(application_settings_);
        if (!language_changed) apply_application_translations(*qApp, application_settings_);
        apply_application_appearance(*qApp, application_settings_);
        apply_application_font(*qApp, application_settings_);
        const QString configured =
            application_settings_.resolved_paths.value("WorkingDirectory");
        if (application_settings_.configured_paths.value("WorkingDirectory")!=previous_working_directory&&
                !configured.trimmed().isEmpty() && QFileInfo(configured).isDir()) {
            change_working_directory(std::filesystem::u8path(QFileInfo(configured).absoluteFilePath().toStdString()),true);
            refresh_delete_file_actions();
        }
        if (language_changed) QTimer::singleShot(0, this, [this] {
            // Update installation already owns process shutdown and restart.
            if (UpdateService::get()->phase() != "waiting") request_language_restart();
        });
        if(!template_path.isEmpty()&&!language_changed)
            QTimer::singleShot(0,this,[this,template_path]{static_cast<void>(open_document_path(template_path));});
    });
    connect(dialog, &QObject::destroyed, this, [this] {
        global_settings_dialog_ = nullptr;
    });
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}

void AssemblyWorkspaceWindow::show_about() {
    if (properties_dialog_ != nullptr) {
        properties_dialog_->raise();
        return;
    }
    auto* dialog = new AboutSubWindow(this);
    properties_dialog_ = dialog;
    connect(dialog, &QObject::destroyed, this, [this] {
        properties_dialog_ = nullptr;
    });
    dialog->show();
}

} // namespace zima::app
