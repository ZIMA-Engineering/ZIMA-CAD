#include <zima/workspace/family_operations.hpp>
#include "tab_import.hpp"
#include <zima/workspace/engineering_metadata_operations.hpp>
#include "workspace_internal.hpp"
#include "model_label.hpp"
#include "../file_manager_tab.hpp"
#include "../dxf/editor.hpp"
#include "../figures/figure_tab.hpp"
#include "../document_view_transition.hpp"
#include "../assembly_scene_reference.hpp"
#include "../assembly_annotation_scene.hpp"
#include "new_document_options.hpp"
#include <zima/workspace/template_operations.hpp>
#include <zima/workspace/symbol_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/document/file_path.hpp>
#include <QThreadPool>
#include <QScopeGuard>
#include <QElapsedTimer>
#include <cstdio>

namespace zima::app {
using namespace workspace_detail;

namespace {


class NewDocumentDialog final : public zima::ui::PropertiesSubWindow {
public:
    using Accepted = std::function<QString(QString, QString, QString, QString)>;

    NewDocumentDialog(Accepted accepted, const NewDrawingOptions& drawing_options, DocumentNaming naming, QMainWindow* parent)
        : PropertiesSubWindow(QObject::tr("Nový dokument"), parent),
          accepted_(std::move(accepted)) {
        setObjectName("newDocumentDialog");
        set_centered_on_show();
        setMinimumWidth(420);
        auto* content = new QWidget(this);
        auto* layout = new QVBoxLayout(content);
        auto* form = new QFormLayout;
        name_ = new QLineEdit(content);
        name_->setObjectName("newDocumentFileName");
        connect(name_, &QLineEdit::textEdited, this, [this, naming](const QString& text) {
            if(error_)error_->clear();
            // Keep an unfinished trailing space while converting it to an underscore.
            const auto convert = [&naming](QString input) {
                input = naming.normalize(input + QLatin1Char('|'));
                input.chop(1);
                return input;
            };
            const auto cursor = convert(text.left(name_->cursorPosition())).size();
            const auto converted = convert(text);
            if (converted != text) {
                name_->setText(converted);
                name_->setCursorPosition(static_cast<int>(cursor));
            }
        });
        form->addRow(QObject::tr("Název souboru"), name_);
        layout->addLayout(form);
        layout->addWidget(new QLabel(QObject::tr("Typ dokumentu"), content));
        part_mode_=new QComboBox(this);
        part_mode_->setObjectName("newDocumentPartMode");
        part_mode_->setAccessibleName(QObject::tr("Typ aplikace"));
        part_mode_->addItem(resource_icon("part"),QObject::tr("Modelování"),"modeling");
        part_mode_->addItem(resource_icon("bend"),QObject::tr("Plech"),"sheet_metal");
        part_mode_->addItem(resource_icon("skeleton"),QObject::tr("Skeleton"),"skeleton");
        part_mode_->addItem(resource_icon("surface"),QObject::tr("Plochy"),"surface");
        part_mode_->addItem(resource_icon("mech"),QObject::tr("MECH"),"mech");
        part_ = add_type(layout, QObject::tr("Díl"), "part", "part", true,part_mode_);
        add_type(layout, QObject::tr("Sestava"), "assembly", "assembly", true);
        drawing_format_=new QComboBox(this);
        drawing_format_->setObjectName("newDocumentDrawingFormat");
        drawing_format_->setAccessibleName(QObject::tr("Formát výkresu"));
        drawing_format_->addItem(QObject::tr("Podle startovacího výkresu"),QString{});
        if(std::ranges::none_of(drawing_options.formats,[](const auto& format){return format.format==drawing::SheetFormat::A4;}))
            drawing_format_->addItem("A4",QString{});
        for(const auto& format:drawing_options.formats)drawing_format_->addItem(format.label,format.selection_key());
        add_type(layout, QObject::tr("Výkres"), "drawing", "drawing", true,drawing_format_);
        add_type(layout,QObject::tr("2D drawing (DXF)"),"dxf","export-dxf",true);
        add_type(
            layout, QObject::tr("Formát výkresu"), "drawing_format",
            "drawing-format", true);
        add_type(
            layout, QObject::tr("Razítko výkresu"), "title_block",
            "title-block", true);
        part_->setChecked(true);
        add_type(layout, QObject::tr("Symbol"), "symbol", "symbol", true);
        add_type(layout, QObject::tr("CAM tool"), "tool", "part", true);
        error_ = new QLabel(content);
        error_->setObjectName("newDocumentError");
        error_->setWordWrap(true);
        error_->setStyleSheet(QStringLiteral("color:#F08A85;"));
        // Reserve a status area before validation. A hidden label did not
        // contribute to the initial height, so a duplicate-file message could
        // appear below the visible content on shorter workspaces.
        error_->setMinimumHeight(3*error_->fontMetrics().lineSpacing());
        layout->addWidget(error_);
        content_layout()->addWidget(content);
        setAttribute(Qt::WA_DeleteOnClose);
    }

private:
    QLineEdit* name_{};
    QRadioButton* part_{};
    QLabel* error_{};
    QComboBox* part_mode_{};
    QComboBox* drawing_format_{};
    Accepted accepted_;

    QRadioButton* add_type(QVBoxLayout* layout, const QString& label,
                           const QString& type, const QString& icon,
                           bool enabled, QWidget* options=nullptr) {
        auto* radio = new QRadioButton(label, this);
        radio->setIcon(resource_icon(icon));
        radio->setProperty("documentType", type);
        radio->setEnabled(enabled);
        auto* row=new QHBoxLayout;
        row->addWidget(radio,1);
        if(options) {
            row->addWidget(options,1);
            options->setEnabled(false);
            connect(radio,&QRadioButton::toggled,options,&QWidget::setEnabled);
        }
        layout->addLayout(row);
        return radio;
    }

    bool submit() override {
        const QString stem = QFileInfo(name_->text().trimmed())
                                 .completeBaseName().trimmed();
        if (stem.isEmpty()) {
            error_->setText(QObject::tr("Zadejte název souboru."));
            error_->show();
            return false;
        }
        const auto radios = findChildren<QRadioButton*>();
        const auto selected = std::find_if(radios.begin(), radios.end(),
            [](const auto* radio) { return radio->isChecked(); });
        if (selected == radios.end()) return false;
        const QString error = accepted_(
            (*selected)->property("documentType").toString(), stem,
            part_mode_->currentData().toString(),drawing_format_->currentData().toString());
        if (!error.isEmpty()) {
            error_->setText(error);
            error_->show();
            return false;
        }
        return true;
    }
};

} // namespace



void AssemblyWorkspaceWindow::new_document() {
    if(section_dialog_&&!active_sketch_id_.empty())return;
    if (properties_dialog_ != nullptr) {
        properties_dialog_->raise();
        return;
    }
    auto* dialog = new NewDocumentDialog(
        [this](QString type, QString stem, QString mode, QString frame) {
            return create_document(type, stem,mode,frame);
        }, new_drawing_options(application_settings_),application_settings_.document_naming,this);
    properties_dialog_ = dialog;
    connect(dialog, &QDialog::finished, this, [this, dialog] {
        if (properties_dialog_ != dialog) return;
        properties_dialog_ = nullptr;
        preserve_view_on_refresh_ = true;
        refresh_scene();
    });
    connect(dialog, &QObject::destroyed, this, [this, dialog] {
        if (properties_dialog_ == dialog) properties_dialog_ = nullptr;
    });
    dialog->show();
}

void AssemblyWorkspaceWindow::create_component() {
    if (properties_dialog_ || !active_sketch_id_.empty() ||
        !workspace_.open_assembly(workspace_.active_document_id())) return;
    const auto owner=workspace_.active_document_id();
    auto created=std::make_shared<std::string>();
    auto* dialog=new NewDocumentDialog(
        [this,created](QString type,QString stem,QString mode,QString frame) {
            const auto application=active_application_;
            const auto error=create_document(type,stem,mode,frame,created.get());
            active_application_=application;
            return error;
        },new_drawing_options(application_settings_),application_settings_.document_naming,this);
    for(auto* type:dialog->findChildren<QRadioButton*>()) {
        const auto value=type->property("documentType").toString();
        type->setEnabled(value=="part" || value=="assembly");
    }
    properties_dialog_=dialog;
    connect(dialog,&QDialog::finished,this,[this,dialog,created,owner](int result) {
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
        if(result==QDialog::Accepted && !created->empty())
            QTimer::singleShot(0,this,[this,created,owner] {
                if(workspace_.active_document_id()==owner)insert_component(*created,true);
            });
    });
    connect(dialog,&QObject::destroyed,this,[this,dialog] {
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
    });
    dialog->show();
}

QString AssemblyWorkspaceWindow::create_document(
    const QString& document_type, const QString& file_stem,
    const QString& part_mode,const QString& drawing_frame,std::string* created_id) {
    auto stem = file_stem.trimmed();
    if (stem.isEmpty()) return tr("Zadejte název souboru.");
    if (document_type == "part" && part_mode == "skeleton" && !stem.endsWith("_skeleton", Qt::CaseInsensitive)) stem += "_skeleton";
    stem=application_settings_.document_naming.normalize(stem);
    const std::string name = stem.toStdString();
    if (name.empty()) return tr("Zadejte název souboru.");
    if(document_type=="dxf"){
        const auto file=QString::fromStdString(document::path_to_utf8(working_directory_ / std::filesystem::u8path(name+".dxf")));
        if(QFileInfo::exists(file))return tr("Soubor %1 již existuje nebo je otevřený.").arg(stem+".dxf");
        return open_dxf_tab(file,true)?QString{}:tr("Check the DXF template and file name.");
    }
    const QString suffix = document_type == QStringLiteral("part")
        ? QStringLiteral(".prtz")
        : document_type == QStringLiteral("assembly")
            ? QStringLiteral(".asmz")
            : document_type == QStringLiteral("drawing")
                ? QStringLiteral(".drwz") : document_type == "title_block" ? QStringLiteral(".tblz")
                    : document_type == "drawing_format" ? QStringLiteral(".frmz") : document_type == "symbol" ? QStringLiteral(".symz") : document_type == "tool" ? QStringLiteral(".toolz") : QString{};
    if (suffix.isEmpty()) return tr("Tento typ dokumentu zatím není podporován.");
    const std::filesystem::path path = working_directory_ /
        std::filesystem::u8path(name + suffix.toStdString());
    if (std::filesystem::exists(path) || workspace_.document_id_for_path(path)) {
        return tr("Soubor %1 již existuje nebo je otevřený.").arg(
            QString::fromStdString(zima::document::path_to_utf8(path.filename())));
    }
    remember_document_camera();
    std::string id;
    try {
        if(document_type=="symbol") {
            id=workspace::create_symbol_document(workspace_,name,path);
        } else if (document_type == "title_block" || document_type == "drawing_format") {
            id=workspace::create_drawing_template(workspace_,document_type=="title_block",name,path);
        } else {
            const auto type=workspace::native_document_type(path);
            std::map<std::string,std::string> units;
            for(auto it=application_settings_.units.cbegin();it!=application_settings_.units.cend();++it)
                units[it.key().toStdString()]=it.value().toStdString();
            auto templates=native_template_settings(application_settings_);
            if(type==workspace::NativeDocumentType::Drawing&&!drawing_frame.isEmpty())
                configure_new_drawing(templates,new_drawing_options(application_settings_),drawing_frame);
            auto prepared=workspace::prepare_new_native_document(type,name,path,templates,units);
            if(type==workspace::NativeDocumentType::Drawing) {
                const auto selected=open_file(this,tr("Zdroj výkresu"),
                    QString::fromStdString(zima::document::path_to_utf8(working_directory_)),
                    tr("Model ZIMA-CAD (*.prtz *.toolz *.asmz)"),application_settings_.translations);
                if(selected.isEmpty())return tr("Vyberte zdrojový díl nebo sestavu pro nový výkres.");
                const auto source_path=std::filesystem::u8path(selected.toStdString());
                const auto source=workspace::read_native_document(source_path,workspace::native_source_resolver(workspace_));
                if(source.type()==workspace::NativeDocumentType::Drawing)
                    return tr("Vyberte zdrojový díl nebo sestavu pro nový výkres.");
                prepared.set_drawing_source(source.id(),source_path,zima::document::path_to_utf8(source_path.stem()));
            }
            id=workspace::insert_native_document(workspace_,std::move(prepared));
            switch(type) {
                case workspace::NativeDocumentType::Part:
                    active_application_=part_mode=="sheet_metal"?ApplicationMode::SheetMetal:
                        part_mode=="surface"?ApplicationMode::Surface:
                        part_mode=="mech"?ApplicationMode::Mech:ApplicationMode::Modeling;break;
                case workspace::NativeDocumentType::Assembly: active_application_=ApplicationMode::Assembly;break;
                case workspace::NativeDocumentType::Drawing: active_application_=ApplicationMode::Drawing;break;
            }
            document_application_modes_[id]=active_application_;
        }
    } catch (const std::exception& error) {
        if(document_type=="symbol")return tr("Symbol nelze vytvořit. Zkontrolujte název a cílovou složku.");
        return tr("Dokument nelze vytvořit: %1").arg(error.what());
    }
    if (created_id) { *created_id=id; return {}; }
    workspace_.activate(id);
    workspace_.display_top_level(id);
    finish_document_switch(false, true);
    return {};
}

void AssemblyWorkspaceWindow::close_document(int tab_index) {
    if(close_render_tab(tab_index<0?tabs_->currentIndex():tab_index))return;
    if(close_browser(tab_index<0?tabs_->currentIndex():tab_index))return;
    if(close_file_manager(tab_index<0?tabs_->currentIndex():tab_index))return;
    if(close_model_preview(tab_index<0?tabs_->currentIndex():tab_index))return;
    if(section_dialog_&&!active_sketch_id_.empty())return;
    if (properties_dialog_ != nullptr) {
        state_->setText(tr("Nejprve dokončete nebo zrušte otevřené vlastnosti."));
        properties_dialog_->raise();
        return;
    }
    if (tab_index < 0) tab_index = tabs_->currentIndex();
    if (tab_index < 0 || tab_index >= tabs_->count()) return;
    const std::string id = tabs_->tabData(tab_index).toString().toStdString();
    const auto closing_label=tabs_->tabText(tab_index);
    if(id==workspace_.active_document_id())persist_sketch_views();
    const auto* state = workspace_.find(id);
    if (state == nullptr) return;
    // The closing visible tab will not need its scene again. Preserve the
    // parent's parked packet without preparing retention of the dying tab.
    // A background close still retains the displayed document as before.
    remember_document_camera(id!=workspace_.displayed_document_id());
    bool discard=false;
    // A regenerated member is one side of an Assembly history entry. Closing
    // its tab must not discard the only editable copy or break linked Undo.
    const auto* member=std::get_if<workspace::PartState>(state);
    const auto frame_owner=member&&member->generated_revision()&&workspace_.open_assembly(member->frame_edits->owner)
        ?member->frame_edits->owner:std::string{};
    const bool dirty=frame_owner.empty()&&workspace::family_owner(workspace_,id)==id && workspace::document_needs_save(workspace_,id);
    if (dirty) {
        const auto answer = QMessageBox::warning(
            this, tr("Neuložené změny"),
            tr("Dokument obsahuje neuložené změny. Chcete je uložit?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (answer == QMessageBox::Cancel) return;
        discard=answer==QMessageBox::Discard;
        if (answer == QMessageBox::Save) {
            workspace_.activate(id);
            workspace_.display_top_level(id);
            save_active_document();
            if(!workspace_.find(id) || workspace::document_needs_save(workspace_,id))return;
        }
    }
    // Closing and restoring the remaining document may transfer calculated
    // source data and rebuild a large Assembly scene. Publish the shared
    // activity before that synchronous phase, after any Save/Cancel prompt.
    ui::OperationActivity::InputBlock input_block(viewer_);
    begin_status_operation(tr("Zavírám dokument %1…").arg(closing_label),true);
    bool closed=false;
    const auto finish=qScopeGuard([&]{
        const bool empty=closed&&workspace_.size()==0&&!active_browser_&&!active_file_manager_&&!active_preview_&&!active_render_page_;
        finish_status_operation(empty?tr("Připraveno."):closed?tr("Dokument zavřen."):tr("Zavírání dokumentu nebylo dokončeno."),closed);
    });
    const auto release=[](workspace::DocumentState&& state) {
        // Closing must detach the tab immediately. Destruction of the large
        // immutable native history and its OCCT archives has no UI work and
        // can safely finish after the Workspace no longer exposes it.
        auto retired=std::make_shared<workspace::DocumentState>(std::move(state));
        QThreadPool::globalInstance()->start([retired=std::move(retired)] {});
    };
    std::vector<std::string> sketch_views;
    if(workspace_.open_part(id)||workspace_.open_assembly(id))
        workspace::visit_document_sketches(workspace_,id,[&](const auto& sketch){sketch_views.push_back(sketch.id);return true;});
    const bool closing_view=id==workspace_.displayed_document_id()&&viewer_->isVisible()&&viewer_->updatesEnabled();
    const auto owner=workspace::family_owner(workspace_,id);
    if(!frame_owner.empty()) {
        workspace_.open_part(id)->background_import_source=true;
        if(workspace_.displayed_document_id()==id||workspace_.active_document_id()==id) {
            workspace_.activate(frame_owner);
            workspace_.display_top_level(frame_owner);
        }
    } else if (workspace::close_document(workspace_,id,discard,release)!=workspace::CloseDocumentResult::Closed) return;
    if(family_open_sources_.contains(owner)&&!std::ranges::any_of(workspace_.documents(),[&](const auto& state){
        if(const auto* part=std::get_if<workspace::PartState>(&state))
            return part->session.document().family.parent_id==owner;
        const auto* assembly=std::get_if<workspace::AssemblyState>(&state);
        return assembly&&assembly->session.document().family.parent_id==owner;
    })) {
        family_open_sources_.erase(owner);
        if(workspace::close_document(workspace_,owner,false,release)!=workspace::CloseDocumentResult::Closed) {
            if(auto* source=workspace_.open_part(owner))source->background_import_source=false;
            if(auto* source=workspace_.open_assembly(owner))source->background_import_source=false;
        }
    }
    closed=true;
    // A selected mechanism belongs to the closed runtime instance, while
    // this mode cache is keyed only by the persistent document id.
    if(auto mode=document_application_modes_.find(id);
            mode!=document_application_modes_.end()&&mode->second==ApplicationMode::Mechanisms)
        document_application_modes_.erase(mode);
    // The viewer still owns the outgoing mesh, but its origin visibility
    // filter already reads the new document. Progress updates pump paints.
    // Keep the last frame until refresh_document_display publishes the next
    // scene and camera. Leave the progress overlay and other widgets live.
    if(closing_view)viewer_->setUpdatesEnabled(false);
    const auto resume_view=qScopeGuard([&]{
        if(closing_view)viewer_->setUpdatesEnabled(true);
    });
    viewer_->discard_retained_scene(id);
    retained_assembly_scenes_.erase(id);
    document_presented_frames_.erase(id);
    document_camera_states_.erase(id);
    for(const auto& sketch:sketch_views)sketch_view_states_.erase(sketch);
    sketch_view_state_id_.clear();
    active_sketch_id_.clear();
    selected_sketch_id_.clear();
    selected_sketch_segment_id_.clear();
    selected_sketch_point_id_.clear();
    selected_sketch_circle_id_.clear();
    selected_sketch_arc_id_.clear();
    selected_sketch_ellipse_id_.clear();
    selected_sketch_elliptical_arc_id_.clear();
    selected_sketch_bspline_id_.clear();
    selected_sketch_text_id_.clear();
    cancel_sketch_segment();
    update_status_operation(tr("Obnovuji zobrazení po zavření dokumentu…"));
    refresh_tabs();
    refresh_document_display();
}

void AssemblyWorkspaceWindow::new_part() {
    static_cast<void>(create_document(QStringLiteral("part"), tr("Nový díl")));
}

void AssemblyWorkspaceWindow::new_assembly() {
    static_cast<void>(create_document(
        QStringLiteral("assembly"), tr("Nová sestava")));
}

void AssemblyWorkspaceWindow::new_drawing() {
    static_cast<void>(create_document(
        QStringLiteral("drawing"), tr("Nový výkres")));
}

void AssemblyWorkspaceWindow::open_document() {
    const QString path = open_file(this,
        application_settings_.text("file.open_document", tr("Otevřít dokument")),
        QString::fromStdString(zima::document::path_to_utf8(working_directory_)),
        application_settings_.text("file.filter.document",
            tr("Dokumenty ZIMA-CAD (*.prtz *.asmz *.drwz *.frmz *.tblz *.symz *.toolz *.dxf)"))+QStringLiteral(";;")+tr("DXF (*.dxf)")+QStringLiteral(";;DWG (*.dwg);;glTF (*.glb);;")+tr("PDF (*.pdf)"),
        application_settings_.translations);
    if (path.isEmpty()) return;
    static_cast<void>(open_document_path(path,true));
}

bool AssemblyWorkspaceWindow::open_document_path(const QString& path,bool choose_family,
        std::optional<std::pair<std::string,std::string>> family_selection) {
    if(section_dialog_||(choose_family&&properties_dialog_))return false;
    if(path.endsWith(".dxf",Qt::CaseInsensitive)||path.endsWith(".dwg",Qt::CaseInsensitive))return open_dxf_tab(path);
    if(path.endsWith(".pdf",Qt::CaseInsensitive)||path.endsWith(".glb",Qt::CaseInsensitive))return open_model_preview(path);
    if(path.endsWith(".matz",Qt::CaseInsensitive)){manage_materials(path);return true;}
    // Opening a document bypasses the existing-tab currentChanged handler.
    // Keep the outgoing View before insertion changes the active document.
    remember_document_camera();
    const std::filesystem::path opened_path = std::filesystem::u8path(path.toStdString());
    bool missing_on_open=false;
    begin_status_operation(tr("Otevírám %1…").arg(
        QString::fromStdString(zima::document::path_to_utf8(opened_path.filename()))));
    try {
        workspace_.reserve_file(opened_path);
        std::string id,member;
        const auto choose=[&](const auto* definition) {
            if(definition&&family_selection) {
                const auto& [owner,row_id]=*family_selection;
                if(owner!=definition->document_id)
                    throw std::invalid_argument(tr("Family variant no longer exists.").toStdString());
                if(row_id.empty())return true; // Explicitly open the original.
                const auto table=document::parse_family_table(definition->family_table);
                const auto row=std::ranges::find(table.instances,row_id,&document::FamilyInstance::id);
                if(row==table.instances.end())throw std::invalid_argument(tr("Family variant no longer exists.").toStdString());
                member=row->name;
                return true;
            }
            if(!choose_family||!definition||
               !(path.endsWith(".prtz",Qt::CaseInsensitive)||path.endsWith(".asmz",Qt::CaseInsensitive))||
               definition->family_table.empty())return true;
            const auto table=document::parse_family_table(definition->family_table);
            if(table.instances.empty())return true;
            const auto title=application_settings_.text("dialog.family_table.open","Open variant");
            finish_status_operation(title,true);
            FamilyInstanceDialog picker(QString::fromStdString(definition->name),table,{},false,
                [&](const std::string& row_id){
                    if(row_id.empty())return;
                    const auto row=std::ranges::find(table.instances,row_id,&document::FamilyInstance::id);
                    if(row!=table.instances.end())member=row->name;
                },this,&application_settings_);
            QScopedValueRollback guard(properties_dialog_,static_cast<QDialog*>(&picker));
            if(picker.exec()!=QDialog::Accepted) {
                synchronize_instance_files();
                state_->setText(tr("Připraveno."));
                return false;
            }
            begin_status_operation(title);
            return true;
        };
        bool inserted=false;
        if (const auto already_open = workspace_.document_id_for_path(opened_path)) {
            update_status_operation(tr("Aktivuji již otevřený dokument…"));
            id = *already_open;
            if(choose_family&&(workspace_.open_part(id)||workspace_.open_assembly(id))) {
                id=workspace::family_owner(workspace_,id);
                if(const auto* original=workspace_.open_part(id)) {
                    if(!choose(&original->session.document()))return true;
                }else if(const auto* original=workspace_.open_assembly(id)) {
                    if(!choose(&original->session.document()))return true;
                }else throw std::invalid_argument("The owning family document is not open.");
            }
        } else if(path.endsWith(".symz",Qt::CaseInsensitive)) {
            id=workspace::open_symbol_document(workspace_,opened_path);
        } else if (path.endsWith(".frmz",Qt::CaseInsensitive) || path.endsWith(".tblz",Qt::CaseInsensitive)) {
            id=workspace::open_drawing_template(workspace_,opened_path);
        } else {
            const auto type=workspace::native_document_type(opened_path);
            switch(type) {
                case workspace::NativeDocumentType::Part:
                    update_status_operation(tr("Čtu Part, parametry a uloženou geometrii…"),-1,0);break;
                case workspace::NativeDocumentType::Assembly:
                    update_status_operation(tr("Čtu sestavu a její uložené výskyty…"),-1,0);break;
                case workspace::NativeDocumentType::Drawing:
                    update_status_operation(tr("Čtu výkres, listy a pohledy…"),-1,0);break;
            }
            const auto sources=type==workspace::NativeDocumentType::Assembly ? workspace::native_source_resolver(workspace_) : zima::assembly::AssemblyDocument::SourceResolver{};
            QElapsedTimer load_timer;load_timer.start();
            auto loaded=run_background_task([opened_path,sources] { return workspace::read_native_document(opened_path,sources); });
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Native open source reading: %.3f ms\n",load_timer.nsecsElapsed()/1e6);
            load_timer.restart();
            switch(type) {
                case workspace::NativeDocumentType::Part:
                    update_status_operation(tr("Vkládám Part do pracovního prostoru…"));break;
                case workspace::NativeDocumentType::Assembly:
                    update_status_operation(tr("Vkládám sestavu do pracovního prostoru…"));break;
                case workspace::NativeDocumentType::Drawing:
                    update_status_operation(tr("Vkládám výkres do pracovního prostoru…"));break;
            }
            if(!choose(loaded.part_definition())||!choose(loaded.assembly_definition()))return true;
            id=workspace::insert_native_document(workspace_,std::move(loaded));
            inserted=true;
            if(const auto* opened=workspace_.open_assembly(id))
                missing_on_open=std::ranges::any_of(opened->session.document().components,
                    [](const auto& c){return c.source_missing&&!c.suppressed&&!c.derived_copy;});
            if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Native open document insertion: %.3f ms\n",load_timer.nsecsElapsed()/1e6);
        }
        if(!member.empty()) {
            const auto generic=id;
            try {
                id=workspace::open_family_instance(workspace_,kernel_,generic,member);
                if(inserted) {
                    // Only the derived evaluation cache changed on this fresh load.
                    const auto hide=[](auto& source){
                        source.session.mark_saved();
                        source.background_import_source=true;
                    };
                    if(auto* source=workspace_.open_part(generic))hide(*source);
                    else hide(*workspace_.open_assembly(generic));
                    family_open_sources_.insert(generic);
                }
            } catch(...) {
                if(inserted)static_cast<void>(workspace::close_document(workspace_,generic,true));
                throw;
            }
        }
        workspace_.activate(id);
        workspace_.display_top_level(id);
    } catch (const std::exception& error) {
        synchronize_instance_files();
        finish_status_operation(tr("Otevření dokumentu selhalo"), false);
        report_operation_error(tr("Otevření dokumentu selhalo"), path.endsWith(".symz",Qt::CaseInsensitive)
            ? tr("Symbol nelze načíst. Zkontrolujte jeho definici.") : QString::fromUtf8(error.what()));
        return false;
    }
    // Shell startup chooses its directory before constructing the window.
    // Opening another document in this session must keep that working root.
    update_status_operation(tr("Připravuji strom a View…"));
    finish_document_switch(true);
    finish_status_operation(tr("Otevřeno: %1").arg(
        QString::fromStdString(zima::document::path_to_utf8(opened_path.filename()))));
    if(missing_on_open)show_reference_repair(false);
    return true;
}

void AssemblyWorkspaceWindow::refresh_document_display() {
    QScopedValueRollback navigation_guard(cached_document_navigation_,true);
    const auto id=workspace_.displayed_document_id();
    if(id.empty()||!isVisible()){refresh_scene();restore_document_camera(id);return;}
    QElapsedTimer presentation_timer;presentation_timer.start();
    ui::OperationActivity::InputBlock input_block;
    QScopedValueRollback transition_guard(document_display_transition_,true);
    const auto retained=document_presented_frames_.find(id);
    DocumentViewTransition transition(workspace_stack_,retained==document_presented_frames_.end()
        ?QImage{}:retained->second);
    transition.setProperty("documentId",QString::fromStdString(id));
    transition.setProperty("retainedFrame",retained!=document_presented_frames_.end());
    const int tab=tabs_->currentIndex();
    if(tab>=0&&tabs_->tabData(tab).toString().toStdString()==id)
        setWindowTitle(QStringLiteral("ZIMA-CAD — %1 — %2").arg(instance_->label(),tabs_->tabText(tab)));
    document_splitter_->show();
    workspace_stack_->setCurrentWidget(workspace_.open_drawing(id)
        ?static_cast<QWidget*>(drawing_workspace_):model_workspace_);
    transition.show();transition.raise();
    // Paint the destination tab and its retained model before any dependency,
    // Tree, reference-index or GPU preparation. Input is blocked throughout:
    // retained pixels must never be selectable as current native geometry.
    tabs_->repaint();transition.repaint();
    const bool own_activity=status_activity_token_==0;
    if(own_activity)begin_status_operation(tr("Obnovuji zobrazení…"),true);
    else update_status_operation(tr("Obnovuji zobrazení…"));
    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
        "Document tab first presentation: %.3f ms retained=%d\n",
        presentation_timer.nsecsElapsed()/1e6,retained!=document_presented_frames_.end());
    bool complete=false;
    const auto finish=qScopeGuard([&] {
        transition.hide();
        if(own_activity)finish_status_operation(complete?tr("Zobrazení obnoveno."):
            tr("Obnovení zobrazení selhalo."),complete);
    });
    const auto restore_scene=[this,id] {
        const auto found=retained_assembly_scenes_.find(id);
        if(found==retained_assembly_scenes_.end())return false;
        const auto* assembly=workspace_.open_assembly(id);
        const auto retained=std::move(found->second);
        retained_assembly_scenes_.erase(found);
        const auto& references=retained.references;
        const auto& annotations=retained.annotations;
        const auto restore_annotations=[&] {
            if(annotations&&annotations->publication==retained.publication) {
                auto restored=std::make_shared<AssemblyAnnotationScene>(*annotations);
                restored->publication=viewer_->base_mesh_revision();
                viewer_->setProperty("assemblyAnnotationScene",QVariant::fromValue(std::shared_ptr<const AssemblyAnnotationScene>{std::move(restored)}));
            }
        };
        if(assembly&&qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND")) {
            std::size_t changed_sources{};
            const auto& document=assembly->session.document();
            for(std::size_t i=0;i<document.components.size();++i)
                if(i>=retained.sources.size()||!retained.sources[i].shares_with(document.components[i].calculated_source))++changed_sources;
            std::fprintf(stderr,"Assembly retained validation generation=%llu/%llu authored=%llu/%llu dimensions=%llu/%llu hierarchy=%d changed_sources=%zu parked=%d\n",
                static_cast<unsigned long long>(retained.generation),static_cast<unsigned long long>(assembly->session.data_generation()),
                static_cast<unsigned long long>(retained.authored_generation),static_cast<unsigned long long>(assembly->session.authored_generation()),
                static_cast<unsigned long long>(retained.dimension_allocations),static_cast<unsigned long long>(document.dimension_identifiers.allocation_count()),
                retained.occurrences==document.occurrence_snapshot(),changed_sources,viewer_->has_retained_scene(id));
        }
        if(assembly&&retained_assembly_scene_current(retained,*assembly)) {
            // Closing a background tab never replaced this live Assembly.
            if(viewer_->base_mesh_revision()==retained.publication) {
                viewer_->discard_retained_scene(id);restore_annotations();
                return retained.active_occurrence.empty();
            }
            std::string outgoing;
            for(const auto& [key,scene]:retained_assembly_scenes_) {
                const auto* source=workspace_.open_assembly(key);
                if(scene.publication==viewer_->base_mesh_revision()&&source&&
                        source->runtime_identity==scene.runtime_identity&&
                        source->session.data_generation()==scene.generation) {
                    outgoing=key;break;
                }
            }
            // The existing View operation swaps its one parked packet with
            // the outgoing upload, so repeated tab round trips reuse both.
            if(viewer_->restore_retained_scene(id,outgoing)) {
                auto restored_references=references;
                if(references&&references->generation==retained.generation&&
                        references->generation!=assembly->session.data_generation()) {
                    // The authored generation, exact native source allocations
                    // and complete hierarchy matched above. Only the source
                    // refresh counter changed during the discarded edit.
                    auto restored=std::make_shared<AssemblyReferenceSnapshot>(*references);
                    restored->generation=assembly->session.data_generation();
                    restored_references=std::move(restored);
                }
                restore_assembly_reference_snapshot(workspace_,*viewer_,restored_references,retained.publication);
                restore_annotations();
                // Returning to the root changes edit context. Recompose only
                // its small annotation layer over the restored native material.
                return retained.active_occurrence.empty();
            }
        }
        viewer_->discard_retained_scene(id);
        return false;
    };
    refresh_scene({},true,restore_scene);
    restore_document_camera(id);
    // Keep the retained frame over the View until the real paint has also
    // completed its pending GPU upload. No intermediate outgoing model flash.
    if(workspace_.open_drawing(id))document_presented_frames_[id]=drawing_workspace_->grab().toImage();
    else document_presented_frames_[id]=viewer_->grabFramebuffer();
    complete=true;
}

void AssemblyWorkspaceWindow::finish_document_switch(bool opening, bool creating) {
    active_render_page_=nullptr;
    active_browser_=nullptr;
    active_file_manager_=nullptr;
    active_preview_=nullptr;
    if(opening)section_tree_expanded_.erase(workspace_.displayed_document_id());
    active_sketch_id_.clear();
    selected_sketch_id_.clear();
    selected_sketch_segment_id_.clear();
    selected_sketch_point_id_.clear();
    selected_sketch_circle_id_.clear();
    selected_sketch_arc_id_.clear();
    selected_sketch_ellipse_id_.clear();
    selected_sketch_elliptical_arc_id_.clear();
    selected_sketch_bspline_id_.clear();
    selected_sketch_text_id_.clear();
    cancel_sketch_segment();
    if(opening)activate_first_part_body();
    const auto& id=workspace_.displayed_document_id();
    if(creating && viewer_ && (workspace_.open_part(id) || workspace_.open_assembly(id)))
        viewer_->reset_model_orientation();
    refresh_tabs();refresh_document_display();
}

void AssemblyWorkspaceWindow::synchronize_instance_files() {
    QStringList reserved_paths;
    for(const auto& state:workspace_.documents())std::visit([&](const auto& value) {
        if(!value.path.empty())reserved_paths.push_back(QString::fromStdString(document::path_to_utf8(value.path)));
    },state);
    instance_->retain_files(reserved_paths);
}
void AssemblyWorkspaceWindow::refresh_tabs() {
    QElapsedTimer tabs_timer;tabs_timer.start();
    const auto tabs_phase=[&](const char* phase) {
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Workspace tabs %s: %.3f ms\n",phase,tabs_timer.nsecsElapsed()/1e6);
        tabs_timer.restart();
    };
    synchronize_instance_files();
    refresh_render_tabs();
    tabs_phase("files and render");
    const int previous_index=tabs_->currentIndex();
    QStringList previous_order;
    for(int index=0;index<tabs_->count();++index)
        previous_order.push_back(tabs_->tabData(index).toString());
    tabs_->blockSignals(true);
    while (tabs_->count() > 0) tabs_->removeTab(0);
    int displayed_index = -1;
    QString displayed_label = tr("Bez dokumentu");
    for (auto& state : workspace_.documents()) {
        std::visit([&](auto& document) {
            using State = std::decay_t<decltype(document)>;
            if constexpr(std::is_same_v<State,zima::workspace::DrawingState>) {
                const QString label = document.path.empty()
                    ? QString::fromStdString(document.document().name)
                    : QString::fromStdString(zima::document::path_to_utf8(document.path.filename()));
                const int index=tabs_->addTab(resource_icon("drawing"),
                    label);
                tabs_->setTabData(index,QString::fromStdString(document.document().document_id));
                if(document.document().document_id==workspace_.displayed_document_id()) {
                    displayed_index=index;
                    displayed_label=label;
                }
            } else {
                const auto& model = document.session.document();
                if(model.document_id==workspace_.displayed_document_id()) {
                    document.background_import_source=false;
                    family_open_sources_.erase(model.document_id);
                }
                if(document.background_import_source)return;
                const QString label = model_label(document);
                const int index = tabs_->addTab(
                    resource_icon([&]() -> QString {
                        if constexpr(std::is_same_v<State,zima::workspace::PartState>) {
                            if(document.symbol_definition)return "symbol";
                            if(!model.sketches.empty()&&model.sketches.front().drawing_template)
                                return model.sketches.front().drawing_template->kind=="title_block"?"title-block":"drawing-format";
                            return "part";
                        } else return "assembly";
                    }()),
                    label);
                tabs_->setTabData(index, QString::fromStdString(model.document_id));
                if (model.document_id == workspace_.displayed_document_id()) {
                    displayed_index = index;
                    displayed_label = label;
                }
            }
        }, state);
    }
    for(const auto& [id,page]:browser_tabs_) {
        const int index=tabs_->addTab(page->tab_icon(),page->title().left(60));
        tabs_->setTabData(index,id);
        if(active_browser_==page){displayed_index=index;displayed_label=page->title();}
    }
    for(const auto& [id,page]:file_manager_tabs_) {
        const int index=tabs_->addTab(QString{});
        tabs_->setTabData(index,id);
        page->update_document_tab(tabs_,index);
        if(active_file_manager_==page){displayed_index=index;displayed_label=page->tab_title();}
    }
    for(const auto& [id,page]:preview_tabs_){
        auto* dxf=dynamic_cast<DxfEditor*>(page);
        const auto label=QFileInfo(dxf?dxf->file():id.mid(8)).fileName();
        const int index=tabs_->addTab(resource_icon(dxf?"export-dxf":"file-manager"),label);tabs_->setTabData(index,id);
        if(active_preview_==page){displayed_index=index;displayed_label=label;}
    }
    for(const auto& [id,page]:render_tabs_) {
        const auto label=page->property("renderTitle").toString();
        const int index=tabs_->addTab(resource_icon("template-image"),label);tabs_->setTabData(index,id);
        if(active_render_page_==page){displayed_index=index;displayed_label=label;}
    }
    // Documents and utility pages live in separate collections. Keep surviving
    // tabs in their visual order and leave newly visible pages at the right.
    if(displayed_index>=0)tabs_->setCurrentIndex(displayed_index);
    int next=0;
    for(const auto& id:previous_order) {
        for(int index=next;index<tabs_->count();++index) {
            if(tabs_->tabData(index).toString()!=id)continue;
            if(index!=next)tabs_->moveTab(index,next);
            ++next;
            break;
        }
    }
    if(displayed_index>=0)displayed_index=tabs_->currentIndex();
    tabs_phase("labels");
    for (int index = 0; index < tabs_->count(); ++index) {
        const auto key=tabs_->tabData(index).toString();
        if(tab_import::pending(this,key))tabs_->setTabText(index,"… "+tabs_->tabText(index));
        if(const auto msg=tabs_->property("importAlerts").toMap().value(key).toString();!msg.isEmpty())
            tab_import::notify(tabs_,key,msg);
        // Keep the slot width stable, with the close button near the tab's right edge.
        auto* close_slot = new QWidget(tabs_);
        close_slot->setFixedSize(48, 22);
        auto* close_layout = new QHBoxLayout(close_slot);
        close_layout->setContentsMargins(8, 0, 2, 0);
        close_layout->setSpacing(0);
        // The dirty marker owns a fixed slot: saving must not resize the tab.
        auto* dirty_marker=new QLabel(close_slot);dirty_marker->setObjectName("documentTabDirtyMarker");
        dirty_marker->setFixedSize(12,22);dirty_marker->setAlignment(Qt::AlignCenter);
        const auto tab_id=tabs_->tabData(index).toString();
        const bool utility=browser_tabs_.contains(tab_id)||file_manager_tabs_.contains(tab_id)||preview_tabs_.contains(tab_id)||render_tabs_.contains(tab_id);
        auto* dxf=preview_tabs_.contains(tab_id)?dynamic_cast<DxfEditor*>(preview_tabs_.at(tab_id)):nullptr;
        auto* figure=preview_tabs_.contains(tab_id)?dynamic_cast<FigureTab*>(preview_tabs_.at(tab_id)):nullptr;
        const bool dirty=dxf?dxf->dirty():figure?figure->dirty():!utility&&workspace::document_needs_save(workspace_,tab_id.toStdString());
        dirty_marker->setText(dirty?QStringLiteral("*"):QString{});
        dirty_marker->setToolTip(dirty?tr("Neuložené změny"):QString{});
        close_layout->addWidget(dirty_marker);
        auto* close = new TabCloseButton(close_slot);
        close_layout->addWidget(close);
        close->setObjectName("documentTabCloseButton");
        close->setFixedSize(26, 22);
        close->setFocusPolicy(Qt::NoFocus);
        const QString close_text=render_tabs_.contains(tab_id)?tr("Close Render gallery"):file_manager_tabs_.contains(tab_id)?tr("Zavřít Správce souborů"):
            browser_tabs_.contains(tab_id)?tr("Zavřít webový prohlížeč"):tr("Zavřít dokument");
        close->setToolTip(close_text);
        close->setAccessibleName(close_text);
        // Match the reference-row remove button. An actual widget
        // avoids the platform-specific QTabBar close subcontrol/icon.
        const auto document_id = tabs_->tabData(index);
        connect(close, &QPushButton::clicked, this, [this, document_id] {
            for (int current = 0; current < tabs_->count(); ++current) {
                if (tabs_->tabData(current) != document_id) continue;
                emit tabs_->tabCloseRequested(current);
                return;
            }
        });
        tabs_->setTabButton(index, QTabBar::RightSide, close_slot);
    }
    tabs_phase("dirty markers");
    const bool select_remaining=displayed_index<0&&tabs_->count()>0;
    if(select_remaining) {
        displayed_index=std::clamp(previous_index,0,tabs_->count()-1);
        const auto files=file_manager_tabs_.find(tabs_->tabData(displayed_index).toString());
        displayed_label=files==file_manager_tabs_.end()?tabs_->tabText(displayed_index):files->second->tab_title();
    }
    tabs_->setCurrentIndex(displayed_index);
    tabs_->blockSignals(false);
    // Closing the last CAD document leaves utility tabs outside Workspace.
    // Blocking rebuild signals must not leave a selected tab without its page.
    if(select_remaining) {
        const QString id=tabs_->tabData(displayed_index).toString();
        if(browser_tabs_.contains(id))select_browser(id);
        else if(file_manager_tabs_.contains(id))select_file_manager(id);
        else if(preview_tabs_.contains(id))select_model_preview(id);
        else if(render_tabs_.contains(id))select_render_tab(id);
    }
    setWindowTitle(QStringLiteral("ZIMA-CAD — %1 — %2")
        .arg(instance_->label(), displayed_label));
    update_document_area_visibility();
    tabs_phase("display visibility");
    auto* peer=main_editor_?main_editor_.data():second_editor_.data();
    if(peer&&!syncing_editor_&&!peer->syncing_editor_) {
        // A tab switch may pump Qt events while it is still publishing the
        // new scene. Coalesce pending notifications until the publisher exits.
        auto* pending=peer->findChild<QTimer*>("editorRefresh",Qt::FindDirectChildrenOnly);
        if(!pending) {
            pending=new QTimer(peer);
            pending->setObjectName("editorRefresh");
            pending->setSingleShot(true);
            connect(pending,&QTimer::timeout,peer,[peer,pending] {
                auto* source=peer->main_editor_?peer->main_editor_.data():peer->second_editor_.data();
                if(!source)return;
                if(source->status_activity_token_||source->document_display_transition_||source->console_executing_) {
                    pending->start(30);
                    return;
                }
                peer->synchronize_editor();
            });
        }
        pending->start(0);
    }
}

void AssemblyWorkspaceWindow::update_document_kind_button() {
    if(auto* tools=tree_->header()->findChild<QWidget*>("treeDocumentTools"))
        tools->setVisible(!workspace_.displayed_document_id().empty()&&active_sketch_id_.empty()&&!template_sketch());
    if (document_kind_button_ == nullptr) return;
    const std::string displayed = workspace_.displayed_document_id();
    if (displayed.empty() || !active_sketch_id_.empty()) {
        document_kind_button_->hide();
        return;
    }
    QString label;
    QString tooltip;
    if(template_sketch()||symbol_document_sketch()){document_kind_button_->hide();return;}
    if (const auto* drawing = workspace_.open_drawing(displayed)) {
        const auto source=drawing_workspace_->selected_source_id();
        if(source.empty()){document_kind_button_->hide();return;}
        const auto source_path=drawing->document().data_source_path(source);
        const bool assembly_source=workspace_.open_assembly(source)!=nullptr||QString::fromStdWString(source_path.extension().wstring()).compare(".asmz",Qt::CaseInsensitive)==0;
        document_kind_button_->setIcon(resource_icon(assembly_source?"assembly":"part"));
        label = assembly_source ? tr("SESTAVA") : tr("DÍL");
        tooltip = assembly_source ? tr("Přejít na zdrojovou sestavu")
                                  : tr("Přejít na zdrojový díl");
    } else if (workspace_.open_part(displayed) != nullptr ||
               workspace_.open_assembly(displayed) != nullptr) {
        label = tr("VÝKRES");
        document_kind_button_->setIcon(resource_icon("drawing"));
        tooltip = tr("Otevřít nebo vytvořit výkres tohoto dokumentu");
    } else {
        document_kind_button_->hide();
        return;
    }
    document_kind_button_->setText(label);
    document_kind_button_->setToolTip(tooltip);
    document_kind_button_->show();
    QTimer::singleShot(0, this, [this] {
        if (document_kind_button_ == nullptr || !document_kind_button_->isVisible()) return;
        const QSize hint = document_kind_button_->sizeHint();
        const int height = std::min(tree_->header()->height() - 6, hint.height());
        const int width = std::max(72, hint.width() + 8);
        document_kind_button_->setGeometry(
            tree_->header()->width() - width - 5,
            std::max(2, (tree_->header()->height() - height) / 2), width, height);
        document_kind_button_->raise();
    });
}

void AssemblyWorkspaceWindow::navigate_document_kind() {
    if(!active_sketch_id_.empty())return;
    const std::string displayed = workspace_.displayed_document_id();
    if (const auto* drawing = workspace_.open_drawing(displayed)) {
        const auto source_document_id=drawing_workspace_->selected_source_id();
        auto source_path=drawing->document().data_source_path(source_document_id);
        const auto drawing_directory=drawing->path.parent_path();
        if (source_document_id.empty()) {
            state_->setText(tr("Výkres nemá přiřazený zdrojový dokument."));
            return;
        }
        if (!source_path.empty() && source_path.is_relative()) source_path = drawing_directory / source_path;
        try {
            const auto root=source_document_id.substr(0,source_document_id.find(":family:"));
            if(!workspace_.find(root)) {
                if(source_path.empty()||!open_document_path(QString::fromStdString(zima::document::path_to_utf8(source_path))))
                    throw std::runtime_error("Zdrojový dokument výkresu nelze otevřít.");
                if(!workspace_.find(root))throw std::runtime_error("Zdrojový soubor patří jinému dokumentu.");
            }
            if(source_document_id!=root&&!workspace_.find(source_document_id)) {
                const auto table=zima::workspace::family_table(workspace_,root);
                const auto row=std::ranges::find(table.instances,source_document_id.substr(root.size()+8),&zima::document::FamilyInstance::id);
                if(row==table.instances.end())throw std::runtime_error("Varianta zdroje již neexistuje.");
                zima::kernel::OcctKernel kernel;
                static_cast<void>(zima::workspace::open_family_instance(workspace_,kernel,root,row->name,false));
            }
            workspace_.activate(source_document_id);workspace_.display_top_level(source_document_id);
            activate_first_part_body();viewer_->clear_selection();refresh_tabs();refresh_scene();
        } catch(const std::exception& error){state_->setText(tr(error.what()));}
        return;
    }

    std::filesystem::path source_path;
    QString source_name;
    if (const auto* part = workspace_.open_part(displayed)) {
        source_path = part->path;
        source_name = QString::fromStdString(part->session.document().name);
    } else if (const auto* assembly = workspace_.open_assembly(displayed)) {
        source_path = assembly->path;
        source_name = QString::fromStdString(assembly->session.document().name);
    } else return;
    if (source_path.empty()) {
        state_->setText(tr("Nejprve zdrojový dokument uložte."));
        return;
    }
    auto drawing_path = source_path;
    drawing_path.replace_extension(".drwz");
    if (const auto open = workspace_.document_id_for_path(drawing_path)) {
        workspace_.activate(*open);
        workspace_.display_top_level(*open);
        refresh_tabs(); refresh_scene();
        return;
    }
    if (std::filesystem::is_regular_file(drawing_path)) {
        static_cast<void>(open_document_path(
            QString::fromStdString(zima::document::path_to_utf8(drawing_path))));
        return;
    }
    try {
    auto drawing = workspace::drawing_from_template(native_template_settings(application_settings_));
    drawing.name = source_name.toStdString();
    drawing.source_document_id = displayed;
    drawing.source_path = source_path;
    drawing.source_name = source_name.toStdString();
    if (!drawing.sheets.empty()) {
        drawing.sheets.front().bom_source_document_id = displayed;
        drawing.sheets.front().bom_rows =
            zima::workspace::build_bom_rows_for_source(displayed, source_path, &workspace_);
    }
    const std::string drawing_id = drawing.document_id;
    workspace_.add_drawing(std::move(drawing), drawing_path);
    workspace_.activate(drawing_id);
    workspace_.display_top_level(drawing_id);
    refresh_tabs(); refresh_scene();
    state_->setText(tr("Nový výkres vytvořen. Pokračujte příkazem Vložit pohled."));
    } catch(const std::exception& error) {
        state_->setText(tr("Dokument nelze vytvořit: %1").arg(QString::fromUtf8(error.what())));
    }
}

std::optional<std::string> AssemblyWorkspaceWindow::selected_occurrence_path() const {
    if (tree_ != nullptr && tree_->currentItem() != nullptr) {
        const auto path = tree_->currentItem()->data(0, Qt::UserRole + 1)
                              .toString().toStdString();
        if (!path.empty()) return path;
    }
    if (viewer_ != nullptr) {
        if (const auto selected = viewer_->confirmed_candidate();
            selected && !selected->instance_path.empty()) {
            return selected->instance_path;
        }
    }
    return std::nullopt;
}

} // namespace zima::app
