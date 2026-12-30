#include "trail.hpp"
#include "workspace_internal.hpp"
#include "../workspace_preferences.hpp"
#include "../directory_metadata.hpp"
#include <zima/ui/operation_activity.hpp>
#include "../document_numeric_display.hpp"
#include "../body_properties_display.hpp"
#include <zima/command_host/host.hpp>
#include <zima/document/file_path.hpp>
#include "command_console.hpp"
#include "global_settings_dialog.hpp"
#include <QJsonDocument>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <zima/ui/close_button.hpp>
#include <QCursor>
#include <QTreeWidgetItemIterator>

namespace zima::app {
using namespace workspace_detail;
using commands::Json;
using commands::Result;
namespace {
QString file_name(const std::filesystem::path& path){
    const auto name=path.filename().u8string();
    return QString::fromUtf8(reinterpret_cast<const char*>(name.data()),static_cast<qsizetype>(name.size()));
}
const char* candidate_kind(viewer::CandidateKind kind) {
    using Kind=viewer::CandidateKind;
    switch(kind) {
        case Kind::Occurrence:return "occurrence";
        case Kind::Container:return "container";
        case Kind::Plane:return "plane";
        case Kind::Face:return "face";
        case Kind::Edge:return "edge";
        case Kind::Vertex:return "vertex";
        case Kind::Axis:return "axis";
        case Kind::SketchAxis:return "sketch_axis";
        case Kind::SketchSegment:return "sketch_segment";
        case Kind::SketchPoint:return "sketch_point";
        case Kind::Dimension:return "dimension";
        case Kind::SketchConstraint:return "sketch_constraint";
        case Kind::SketchCurve:return "sketch_curve";
        case Kind::SketchText:return "sketch_text";
        case Kind::SketchExternalReference:return "sketch_external_reference";
        case Kind::SketchTrimPiece:return "sketch_trim_piece";
        case Kind::TemplateRegion:return "template_region";
        case Kind::TemplateImage:return "template_image";
        case Kind::Symbol:return "symbol";
    }
    return "unknown";
}
Json candidate_json(const viewer::ViewerCandidate& candidate) {
    return {{"owner_id",candidate.owner_id},{"semantic_key",candidate.semantic_key},
        {"instance_path",candidate.instance_path},{"kind",candidate_kind(candidate.kind)},
        {"geometry",candidate.geometry==viewer::CandidateGeometry::OriginalReference?"original_reference":"display"}};
}
}
void AssemblyWorkspaceWindow::report_operation_error(const QString& title,const QString& message) {
    state_->setText(title + QStringLiteral(": ") + message);
    if(console_executing_)console_operation_error_=title+QStringLiteral(": ")+message;
    else QMessageBox::critical(this,title,message);
}
Result AssemblyWorkspaceWindow::execute_console_command(const QString& text) {
    const auto* peer=main_editor_?main_editor_.data():second_editor_.data();
    if(console_executing_||(peer&&peer->editor_busy()))return Result::failure("busy",tr("Jiný příkaz právě probíhá.").toStdString());
    const QScopedValueRollback running(console_executing_,true);
    trail_console_command(this,text);
    ui::OperationActivity::Scope activity(operation_activity_, tr("Pracuji…"));
    console_operation_error_.clear();console_status_operation_=false;
    auto result=Result::success();
    try {
        result=command_host_->execute_text(text.toStdString());
        if(const auto& change=command_host_->change())apply_console_change(*change);
        if(!console_operation_error_.isEmpty())result=Result::failure("operation_failed",console_operation_error_.toStdString());
    }catch(const std::exception& error){result=Result::failure("operation_failed",error.what());}
    if(console_status_operation_){
        auto message=QString::fromStdString(result.message);
        if(result.ok)if(const auto& change=command_host_->change()){
            const auto* state=workspace_.find(change->document_id);
            const auto name=std::visit([](const auto& value){return file_name(value.path);},*state);
            if(change->kind==command_host::ChangeKind::Rename)
                message=tr("Soubor přejmenován na %1").arg(name);
            else if(change->kind==command_host::ChangeKind::Copy)
                message=tr("Kopie uložena: %1").arg(QString::fromStdString(result.data.at("paths").at(0).get<std::string>()));
            else message=(change->kind==command_host::ChangeKind::Open?tr("Otevřeno: %1")
                :workspace_.open_assembly(change->document_id)?tr("Sestava uložena: %1")
                :workspace_.open_drawing(change->document_id)?tr("Výkres uložen: %1")
                :tr("Part uložen: %1")).arg(name);
        }
        finish_status_operation(message,result.ok);
    }
    synchronize_instance_files();
    return result;
}
void AssemblyWorkspaceWindow::apply_console_change(const command_host::Change& change){
    using Kind=command_host::ChangeKind;
    if(change.clear_selection && viewer_)viewer_->clear_selection();
    if(console_ && (change.kind==Kind::Directory || change.kind==Kind::Save || change.kind==Kind::Copy))
        console_->refresh_permissions();
    if(change.kind==Kind::Rename){preserve_view_on_refresh_=true;refresh_scene();refresh_tabs();return;}
    if(change.kind==Kind::Appearance){update_viewer_body_colors();refresh_tabs();return;}
    if(change.kind==Kind::Metadata || change.kind==Kind::Model) {
        const auto& active_id=workspace_.active_document_id();
        if(const auto* part=workspace_.open_part(active_id))set_document_numeric_context(*this,part->session.document());
        else if(const auto* assembly=workspace_.open_assembly(active_id))set_document_numeric_context(*this,assembly->session.document());
        if(viewer_)update_viewer_numeric_context(*viewer_,*this);
        if(change.kind==Kind::Metadata){
            if(const auto* part=workspace_.open_part(workspace_.displayed_document_id()))
                refresh_body_properties_tooltips(*tree_,part->session.document(),document_decimal_places(part->session.document()));
            refresh_tabs();if(viewer_)viewer_->update();return;
        }
    }
    if(change.kind==Kind::Directory) {refresh_delete_file_actions();return;}
    if(change.kind==Kind::Copy || change.kind==Kind::Files) {refresh_delete_file_actions();return;}
    if(change.kind==Kind::Open||change.kind==Kind::New||change.kind==Kind::Activate||change.kind==Kind::Occurrence||change.kind==Kind::Close){
        if(change.kind!=Kind::Open){
            if(workspace_.open_part(workspace_.active_document_id()))active_application_=ApplicationMode::Modeling;
            else if(workspace_.open_assembly(workspace_.active_document_id()))active_application_=ApplicationMode::Assembly;
            else active_application_=ApplicationMode::Drawing;
        }
        finish_document_switch(change.kind==Kind::Open,change.kind==Kind::New);
    }else if(change.kind==Kind::Save){
        if(workspace_.open_drawing(change.document_id))drawing_workspace_->edit_workspace_document(change.document_id);
        else if(const auto* state=workspace_.find(change.document_id)) {
            const auto path=std::visit([](const auto& value){return QString::fromStdString(document::path_to_utf8(value.path));},*state);
            const auto thumbnail=document_thumbnail_path(path);
            const QFileInfo file(path);
            const auto alias=QFileInfo(thumbnail).dir().filePath(file.completeBaseName()+".png");
            const auto metadata=file.dir().filePath("0000-index/metadata.ini");
            const auto allowed=[this](const QString& name){return command_host_->permits_write(std::filesystem::path(name.toStdU16String()));};
            if(allowed(thumbnail) && allowed(alias) && allowed(metadata))save_model_thumbnail(path);
        }
        refresh_tabs();
    }else{
        if(change.kind==Kind::History)cancel_sketch_segment();
        if(change.kind==Kind::Regenerate||change.kind==Kind::Model)preserve_view_on_refresh_=true;
        refresh_scene();refresh_tabs();
    }
}
void AssemblyWorkspaceWindow::create_command_console() {
    command_host::Options options;
    options.browser_directory=std::filesystem::u8path((application_settings_.installation_root.isEmpty()
        ?QFileInfo(application_settings_.base_config_path).absolutePath():application_settings_.installation_root+"/config").toStdString())/"www";
    options.open_browser=[this](const std::string& url){return open_browser(QUrl(QString::fromStdString(url)))!=nullptr;};
    options.bookmarks_changed=[this]{if(browser_runtime_)browser_runtime_->bookmarks.reload();};
    options.reserve_directory=[this](const auto& path) {
        setProperty("instanceWorkingDirectory",QString::fromStdString(document::path_to_utf8(path)));
        remember_working_directory(property("workspacePreferencesPath").toString(),
            QString::fromStdString(document::path_to_utf8(path)));
    };
    options.translate=[this](const char* text){return tr(text).toStdString();};
    options.settings=[this]{
        command_host::Settings result;result.templates=native_template_settings(application_settings_);
        result.normalize_document_name=application_settings_.document_naming;
        result.sweep_precision_defaults=application_settings_.sweep_precision_defaults;
        for(auto it=application_settings_.units.cbegin();it!=application_settings_.units.cend();++it)
            result.units[it.key().toStdString()]=it.value().toStdString();
        return result;
    };
    options.interaction=[this]{
        command_host::Interaction state;
        state.browser_active=active_browser_!=nullptr;
        state.editing=QApplication::activeModalWidget()!=nullptr||properties_dialog_;
        for(auto* dialog:findChildren<QDialog*>())state.editing|=dialog->isVisible();
        state.editing|=tree_&&tree_->property("commandSelectionActive").toBool();
        state.template_document=template_sketch()!=nullptr;
        state.template_editor_ready=state.template_document&&!state.editing&&!sketch_command_active()&&!sketch_drag_document_&&!assembly_sketch_drag_document_&&!sketch_corner_drag_source_&&!template_region_picking_&&!template_image_anchor_&&!symbol_anchor_;
        state.editing|=!active_sketch_id_.empty();
        state.active_occurrence=workspace_.active_occurrence_path();state.active_sketch=active_sketch_id_;
        if(viewer_ && viewer_->isVisible() && !workspace_.open_drawing(workspace_.displayed_document_id())) {
            if(const auto& candidate=viewer_->confirmed_candidate())state.selection=candidate_json(*candidate);
            state.camera=viewer_->camera_state();
            const auto global=QCursor::pos();const auto position=viewer_->mapFromGlobal(global);
            // An editor or dialog over the View is not a geometry target.
            const bool inside=viewer_->rect().contains(position) && QApplication::widgetAt(global)==viewer_;
            state.pointer={{"inside_view",inside},{"coordinate_system","view_logical_pixels"},
                {"viewport_width",viewer_->width()},{"viewport_height",viewer_->height()},
                {"x",nullptr},{"y",nullptr},{"ray",nullptr}};
            if(inside) {
                state.pointer["x"]=position.x();state.pointer["y"]=position.y();
                if(const auto ray=viewer_->ray_at(position)) {
                    const auto vector=[](const kernel::Vec3& v){return Json::array({v.x,v.y,v.z});};
                    state.pointer["ray"]={{"origin",vector(ray->first)},{"direction",vector(ray->second)}};
                }
                // Consume the offered candidate; never run another picker.
                if(viewer_->last_pointer_position()==position)
                    if(const auto& hovered=viewer_->hovered_candidate())state.hover=candidate_json(*hovered);
            }
        }
        return state;
    };
    options.run_io=[](std::function<void()> task){run_background_task(std::move(task));};
    options.progress=[this](command_host::Activity activity,const std::filesystem::path& path){
        console_status_operation_=true;
        const auto name=file_name(path);
        const auto text=activity==command_host::Activity::Rename?tr("Přejmenovávám %1…").arg(name)
            :activity==command_host::Activity::Read?tr("Otevírám %1…").arg(name)
            : activity==command_host::Activity::Export?tr("Exportuji %1…").arg(name)
            : workspace_.open_assembly(workspace_.active_document_id())?tr("Ukládám sestavu %1…").arg(name)
            : workspace_.open_drawing(workspace_.active_document_id())?tr("Ukládám výkres %1…").arg(name)
            : tr("Ukládám Part %1…").arg(name);
        begin_status_operation(text);update_status_operation(text,-1,0);
    };
    options.fit=[this]{viewer_->fit_all();};
    options.capture_view=[this]{return viewer_&&viewer_->isVisible()?viewer_->grabFramebuffer():QImage{};};
    command_host_=std::make_unique<command_host::Host>(workspace_,kernel_,working_directory_,std::move(options));
    console_dock_=new QDockWidget(tr("Konzole CADu"),this);
    console_dock_->setObjectName("commandConsoleDock");
    console_dock_->setFeatures(QDockWidget::DockWidgetClosable);
    console_dock_->setAllowedAreas(Qt::BottomDockWidgetArea);
    auto* title_bar=new QWidget(console_dock_);
    auto* title_layout=new QHBoxLayout(title_bar);
    title_layout->setContentsMargins(8,2,4,2);
    auto* title=new QLabel(console_dock_->windowTitle(),title_bar);
    title->setObjectName("commandConsoleTitle");
    title->setTextFormat(Qt::PlainText);
    title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    title_layout->addWidget(title,1);
    connect(console_dock_,&QWidget::windowTitleChanged,title,&QLabel::setText);
    auto* close_button=new ui::CloseButton(title_bar);
    close_button->setObjectName("commandConsoleClose");
    close_button->setFixedSize(26,22);
    const auto close_text=application_settings_.text("menu.file.close",QStringLiteral("Zavřít"));
    close_button->setToolTip(close_text);
    close_button->setAccessibleName(close_text);
    title_layout->addWidget(close_button);
    connect(close_button,&QPushButton::clicked,console_dock_,&QDockWidget::close);
    console_dock_->setTitleBarWidget(title_bar);
    CadAi::configurePreferences(application_settings_.installation_root.isEmpty()?application_settings_.base_config_path
        :QDir(application_settings_.installation_root).filePath("config/config.ini"));
    CommandConsole::AiOptions ai;
    ai.snapshot=[this]{
        // Keep catalogue roots local to the permission check, including hidden
        // factory sources and user libraries marked read-only in File Manager.
        QStringList protectedPaths{QFileInfo(application_settings_.base_config_path).absolutePath()};
        if(!application_settings_.installation_root.isEmpty())
            protectedPaths.append(QDir(application_settings_.installation_root).filePath("config"));
        const auto& paths=application_settings_.resolved_paths;
        for(auto it=paths.cbegin();it!=paths.cend();++it)
            if(it.key()!="WorkingDirectory" && !it.value().isEmpty())protectedPaths.append(it.value());
        for(const auto& source:application_settings_.file_manager.sources)
            if((source.factory || source.read_only || source.is_part_library()) && !source.resolved_path.isEmpty())protectedPaths.append(source.resolved_path);
        protectedPaths.removeDuplicates();
        const auto context=command_host_->execute_text("context");
        const auto documents=command_host_->execute_text("documents");
        const auto cad=QJsonDocument::fromJson(QByteArray::fromStdString(context.data.dump())).object();
        return QJsonObject{{"cad",cad},{"documents",QJsonDocument::fromJson(QByteArray::fromStdString(documents.data.dump())).array()},
            {"currentDirectory",cad["working_directory"]},{"language",application_settings_.language},
            {"protectedDirectories",QJsonArray::fromStringList(protectedPaths)}};
    };
    ai.preferences=[]{return CadAi::preferences();};
    ai.config_path=application_settings_.base_config_path;
    ai.workspace=&workspace_;
    ai.desktop_ready=[this]{
        return !closing_&&!properties_dialog_&&active_sketch_id_.empty()&&!console_executing_&&
            !operation_activity_->active()&&!section_dialog_&&!active_file_manager_&&!active_browser_&&!active_preview_;
    };
    ai.desktop_changed=[this]{
        apply_console_change({command_host::ChangeKind::Model,workspace_.active_document_id(),true});
    };
    ai.copy_part=[this](const QString& id,const QString& path) {
        const auto source=id.toStdString();
        if(workspace_.open_part(source)?workspace_.part_read_only(source):
           !workspace_.open_assembly(source)&&!workspace_.open_drawing(source))
            throw std::invalid_argument("access_denied");
        static_cast<void>(workspace_.save_copy(source,std::filesystem::path(path.toStdU16String())));
    };
    ai.open_result=[this](const QString& path){return open_document_path(path,true);};
    ai.working_directory=[this]{return QString::fromStdString(document::path_to_utf8(working_directory_));};
    ai.restricted_execute=[this](const QString& text,const CadAi::CommandSession::WriteCheck& check) {
        return command_host_->with_write_check(check,[&]{return execute_console_command(text);});
    };
    ai.set_title=[this, previousHeight=0](const QString& name) mutable {
        const bool assistant=!name.isEmpty();
        console_dock_->setWindowTitle(assistant ? tr("AI assistant") + " · " + name : tr("Konzole CADu"));
        if (assistant) previousHeight=console_dock_->height();
        const int requested=assistant ? std::max(previousHeight, height()*2/5) : previousHeight;
        if (requested>0) resizeDocks({console_dock_},{requested},Qt::Vertical);
    };
    ai.view=viewer_;
    ai.point_at=[this](QPoint position) -> QJsonObject {
        if (!viewer_ || !viewer_->isVisible() || active_browser_ || properties_dialog_ ||
            !active_sketch_id_.empty() || workspace_.active_document_id().empty() ||
            workspace_.open_drawing(workspace_.displayed_document_id()) ||
            (tree_ && tree_->property("commandSelectionActive").toBool())) return {};
        // Preserve the user's right-click candidate cycle, even when a
        // preceding selection hides ordinary hover feedback.
        auto hit = viewer_->last_pointer_position()==position ? viewer_->offered_candidate() : std::nullopt;
        if (!hit) {
            const auto hits = viewer_->selection_candidates_at(position);
            if (hits.empty()) return {};
            hit = hits.front();
        }
        const auto bytes=QByteArray::fromStdString(candidate_json(*hit).dump());
        auto reference = QJsonDocument::fromJson(bytes).object();
        // Keep the exact occurrence and owner for CAD. Show the same name
        // the user sees in the Tree instead of an opaque document ID.
        for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
            if ((*it)->data(0,Qt::UserRole).toString()!=reference["owner_id"].toString() ||
                (*it)->data(0,Qt::UserRole+1).toString()!=reference["instance_path"].toString()) continue;
            reference["label"]=(*it)->text(0);
            break;
        }
        return reference;
    };
    ai.show_settings=[this]{show_global_settings();if(auto* dialog=dynamic_cast<GlobalSettingsDialog*>(global_settings_dialog_))dialog->show_ai();};
    console_=new CommandConsole([this](const QString& text){return execute_console_command(text);},std::move(ai),console_dock_);
    console_dock_->setWidget(console_);addDockWidget(Qt::BottomDockWidgetArea,console_dock_);console_dock_->hide();
    auto* toggle=console_dock_->toggleViewAction();toggle->setObjectName("showCommandConsoleAction");
    toggle->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+C")));
    toggle->setIcon(resource_icon("terminal"));
    // Keep Regenerate and File Manager Refresh in the shared first toolbar slot.
    // The console toggle belongs with the remaining view controls.
    view_toolbar_->insertAction(custom_body_color_action_,toggle);
    if(auto* menu=findChild<QMenu*>("viewMenu")){menu->addSeparator();menu->addAction(toggle);}
    connect(console_dock_,&QDockWidget::visibilityChanged,this,[this](bool visible){if(visible)console_->focus_input();});
}
} // namespace zima::app
