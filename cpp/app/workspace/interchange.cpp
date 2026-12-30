#include "workspace_internal.hpp"
#include "import_options.hpp"
#include <zima/interchange/neu.hpp>
#include <zima/interchange/external_step.hpp>
#include <QTemporaryDir>
#include "../cad_rain.hpp"
#include "../figures/part_figure.hpp"
#include <QScopeGuard>
#include "tab_import.hpp"
#include "status_operation_progress_bar.hpp"
#include "step_import_status.hpp"
#include <zima/ui/operation_elapsed.hpp>
#include <zima/ui/operation_bubble.hpp>
#include <QElapsedTimer>
#include <zima/workspace/import_job.hpp>
#include <QHBoxLayout>
#include <zima/kernel/step_source_document.hpp>
#include <zima/document/file_path.hpp>
#include <zima/workspace/import_operations.hpp>
#include <zima/workspace/assembly_import_operations.hpp>
#include <zima/workspace/export_operations.hpp>
#include <zima/drawing_render/image_export.hpp>

namespace zima::app {
using namespace workspace_detail;


void AssemblyWorkspaceWindow::import_sketch_dxf_block() {
    if(properties_dialog_||!active_sketch())return;
    const auto path=open_file(this,tr("DXF"),
        QString::fromStdString(zima::document::path_to_utf8(working_directory_)),
        tr("DXF (*.dxf)"),application_settings_.translations);
    if(path.isEmpty())return;
    const auto owner=workspace_.active_document_id(),sketch_id=active_sketch_id_;
    const auto before=active_sketch()->serialized();
    begin_status_operation(tr("Importuji %1…").arg(QFileInfo(path).fileName()));
    try {
        std::optional<zima::workspace::PreparedSketchDxfBlock> result;
        run_background_task([source=std::filesystem::path(path.toStdU16String()),&result] {
            result=zima::workspace::prepare_sketch_dxf_block(source);
        });
        if(workspace_.active_document_id()!=owner||active_sketch_id_!=sketch_id||
            !active_sketch()||active_sketch()->serialized()!=before)
            throw std::runtime_error("The target document changed while importing the Sketch; its current data was preserved.");
        if(!result)throw std::runtime_error("The import runner did not complete the calculation.");
        finish_status_operation(tr("DXF importováno: %1 entit").arg(result->report.imported_entities));
        if(!result->report.warnings.empty()) {
            QStringList warnings;
            for(const auto& warning:result->report.warnings)
                if(!warnings.contains(QString::fromStdString(warning)))warnings<<QString::fromStdString(warning);
            QMessageBox::information(this,tr("Upozornění importu DXF"),warnings.join("\n"));
        }
        show_symbol_properties({},std::move(result->instance));
    }catch(const std::exception& error) {
        finish_status_operation(tr("Import selhal"),false);
        QMessageBox::warning(this,tr("Import selhal"),tr(error.what()));
    }
}

void workspace_detail::show_import_options(QWidget* owner,QDialog*& active,const ApplicationSettings& settings,
                                           const QString& path,bool assembly,std::function<void(double,bool,bool,bool)> accepted) {
    try {
        const auto precision=assembly?new_assembly_from_template(settings).document_precision
                                     :new_part_from_template(settings).document_precision;
        const auto source=std::filesystem::u8path(path.toStdString());
        const auto type=interchange::format_from_path(source);
        const bool direct=assembly && type!=interchange::Format::FreeCad && !path.endsWith(".ifc",Qt::CaseInsensitive) &&
            (type!=interchange::Format::Neu || interchange::neutral_assembly(source));
        auto* dialog=new ImportOptionsDialog(path,document::precision_value(precision,"mesh_deflection",0.1),owner,direct,
            !assembly && (type==interchange::Format::FreeCad ||
                QFileInfo(path).suffix().compare("sldprt",Qt::CaseInsensitive)==0 ||
                path.endsWith(".f3d",Qt::CaseInsensitive)||path.endsWith(".ipt",Qt::CaseInsensitive)||
                (type==interchange::Format::Neu && !interchange::neutral_assembly(source))));
        active=dialog;
        QObject::connect(dialog,&QDialog::finished,owner,[&active,dialog] {
            if(active==dialog)active=nullptr;
        });
        QObject::connect(dialog,&QDialog::accepted,owner,[owner,dialog,accepted=std::move(accepted)] {
            const double mesh=dialog->mesh_deflection();
            const bool direct=dialog->insert_components_directly();
            const bool invalid=dialog->allow_invalid_step_geometry();
            const bool recover=dialog->recover_history();
            QTimer::singleShot(0,owner,[accepted,mesh,direct,invalid,recover]{accepted(mesh,direct,invalid,recover);});
        });
        dialog->show();
    } catch(const std::exception& error) {
        QMessageBox::warning(owner,QObject::tr("Nastavení importu"),QObject::tr(error.what()));
    }
}

void AssemblyWorkspaceWindow::import_file() {
    if (properties_dialog_) { properties_dialog_->raise(); return; }
    const QString path = open_file(this,
        application_settings_.text("menu.file.import", tr("Importovat")),
        QString::fromStdString(document::path_to_utf8(working_directory_)),
        application_settings_.text("file.filter.import",
            tr("Podporované importní formáty (*.step *.stp *.igs *.iges *.stl *.dxf *.neu *.neu.* *.FCStd *.fcstd *.SLDPRT *.sldprt *.SLDASM *.sldasm *.f3d *.F3D *.ipt *.IPT *.ifc *.IFC *.blend *.glb *.sc *.mitcad);;"
               "STEP (*.step *.stp);;IGES (*.igs *.iges);;STL (*.stl);;DXF (*.dxf);;Pro/E NEU (*.neu *.neu.*);;FreeCAD (*.FCStd *.fcstd);;SolidWorks (*.SLDPRT *.sldprt *.SLDASM *.sldasm);;Fusion (*.f3d *.F3D);;Inventor (*.ipt *.IPT);;IFC (*.ifc *.IFC);;Blender (*.blend);;glTF (*.glb);;SolidCraft (*.sc);;MitCad (*.mitcad)")),
        application_settings_.translations);
    if (path.isEmpty()) return;
    import_selected_file(path);
}

void AssemblyWorkspaceWindow::import_selected_file(const QString& path, std::optional<double> mesh_deflection, bool insert_components_directly, bool allow_invalid_step_geometry, bool recover_history, const QString& transfer_source) {
    const auto context = !active_sketch_id_.empty()
        ? zima::interchange::Context::Sketch
        : workspace_.open_part(workspace_.active_document_id()) != nullptr
            ? zima::interchange::Context::Part : zima::interchange::Context::Assembly;
    const auto format = zima::interchange::format_from_path(std::filesystem::u8path(path.toStdString()));
    const auto suffix=QFileInfo(path).suffix();
    if(suffix.compare("glb",Qt::CaseInsensitive)==0 && context==interchange::Context::Part) {
        editPartFigure(this,viewer_,properties_dialog_,workspace_,path,{},[this]{refresh_tabs();refresh_scene();});
        return;
    }
    const auto via=interchange::external_step::application(suffix);
    if(!via.isEmpty() && context!=interchange::Context::Sketch) {
        const auto id=workspace_.active_document_id();
        if(!mesh_deflection) {
            show_import_options(this,properties_dialog_,application_settings_,path,context==interchange::Context::Assembly,
                [this,path,id](double mesh,bool direct,bool invalid,bool recover) {
                    if(workspace_.active_document_id()!=id||!active_sketch_id_.empty())return;
                    import_selected_file(path,mesh,direct,invalid,recover);
                });
            return;
        }
        const auto program=interchange::external_step::executable(suffix);
        if(program.isEmpty()){
            QMessageBox::warning(this,tr("Import nelze provést"),
                tr("The %1 command-line converter is not installed or configured.").arg(via));
            return;
        }
        auto staging=std::make_shared<QTemporaryDir>();
        begin_status_operation(tr("Importuji %1…").arg(QFileInfo(path).fileName()));
        const auto transfer=run_background_task([&]{
            return interchange::external_step::convert(program,path,*staging);
        });
        if(transfer.isEmpty()){
            finish_status_operation(tr("Import selhal"),false);
            QMessageBox::warning(this,tr("Import selhal"),via=="Blender"?tr("Blender could not convert this scene."):tr("%1 could not export this design to STEP.").arg(via));
            return;
        }
        const bool rig=transfer.endsWith(".glb",Qt::CaseInsensitive);
        finish_status_operation(via+(rig?QStringLiteral(" → GLB"):QStringLiteral(" → STEP")));
        if(rig && context!=interchange::Context::Part){
            QMessageBox::warning(this,tr("Import nelze provést"),tr("Import the rigged figure into a Part first."));
            return;
        }
        if(workspace_.active_document_id()==id && active_sketch_id_.empty()){
            import_selected_file(transfer,mesh_deflection,insert_components_directly,allow_invalid_step_geometry,recover_history,path);
            tab_import::retain_input(this,QString::fromStdString(workspace_.displayed_document_id()),staging);
        }
        return;
    }
    const bool neu=format==interchange::Format::Neu;
    const bool freecad=format==interchange::Format::FreeCad;
    const bool sw=format==interchange::Format::SolidWorks;
    const bool cancellable=sw || neu || freecad || format==interchange::Format::Step;
    if (!zima::interchange::supports(
            format, zima::interchange::Direction::Import, context)) {
        QMessageBox::warning(this, tr("Import nelze provést"), QString::fromStdString(
            zima::interchange::unsupported_reason(
                format, zima::interchange::Direction::Import, context)));
        return;
    }
    if (!mesh_deflection && (cancellable ||
            format == zima::interchange::Format::Iges)) {
        const auto target_id=workspace_.active_document_id();
        show_import_options(this,properties_dialog_,application_settings_,path,context==interchange::Context::Assembly,
            [this,path,target_id,transfer_source](double mesh,bool direct,bool invalid,bool recover) {
                if(workspace_.active_document_id()!=target_id || !active_sketch_id_.empty()) {
                    QMessageBox::warning(this,tr("Import nelze provést"),tr("Cílový dokument se během nastavení importu změnil."));
                    return;
                }
                import_selected_file(path,mesh,direct,invalid,recover,transfer_source);
            });
        return;
    }
    if(context==zima::interchange::Context::Sketch) {
        const auto* sketch=active_sketch();if(!sketch)return;
        const auto id=workspace_.active_document_id();const auto sketch_id=active_sketch_id_;const auto before=sketch->serialized();
        const auto* part=workspace_.open_part(id);const auto* assembly=workspace_.open_assembly(id);if(!part&&!assembly)return;
        const auto identity=part?part->runtime_identity:assembly->runtime_identity;
        const auto revision=part?part->session.revision():assembly->session.revision();
        begin_status_operation(tr("Importuji %1…").arg(QFileInfo(path).fileName()));
        try {
            std::optional<zima::workspace::PreparedSketchImport> result;
            run_background_task([input=*sketch,source=std::filesystem::u8path(path.toStdString()),&result]{result=zima::workspace::prepare_sketch_dxf(input,source);});
            const auto* current_part=workspace_.open_part(id);const auto* current_assembly=workspace_.open_assembly(id);
            const bool same=part?(current_part&&current_part->runtime_identity==identity&&current_part->session.revision()==revision)
                :(current_assembly&&current_assembly->runtime_identity==identity&&current_assembly->session.revision()==revision);
            if(!same||workspace_.active_document_id()!=id||active_sketch_id_!=sketch_id||!active_sketch()||active_sketch()->serialized()!=before)
                throw std::runtime_error("The target document changed while importing the Sketch; its current data was preserved.");
            if(!result||!mutate_active_sketch([&](auto& draft){draft=std::move(result->sketch);}))throw std::runtime_error("The requested Sketch does not exist.");
            preserve_view_on_refresh_=true;refresh_scene();
            finish_status_operation(tr("DXF importováno: %1 entit").arg(result->report.imported_entities));
            if(!result->report.warnings.empty()) {
                QStringList warnings;for(const auto& warning:result->report.warnings)if(!warnings.contains(QString::fromStdString(warning)))warnings<<QString::fromStdString(warning);
                QMessageBox::information(this,tr("Upozornění importu DXF"),warnings.join("\n"));
            }
        }catch(const std::exception& error){finish_status_operation(tr("Import selhal"),false);QMessageBox::warning(this,tr("Import selhal"),tr(error.what()));}
        return;
    }
    const auto cancelled=sw?tr("SolidWorks import cancelled"):freecad?tr("FreeCAD import cancelled"):
        neu?tr("NEU import cancelled"):tr("STEP import cancelled");
    const auto id=workspace_.active_document_id();
    const auto tab=QString::fromStdString(workspace_.displayed_document_id());
    const auto name=QFileInfo(path).fileName();
    if(tab_import::pending(this,tab))return;
    const auto source=std::filesystem::path(path.toStdU16String());
    const bool part=workspace_.open_part(id)!=nullptr;
    if(!part&&!workspace_.open_assembly(id))return;
    if(part&&workspace_.part_read_only(id))return;
    const auto stop=std::make_shared<std::stop_source>();
    workspace::PartImportOptions options;
    options.mesh_deflection=mesh_deflection;
    options.allow_invalid_step_geometry=allow_invalid_step_geometry;
    options.recover_history=recover_history;
    options.transfer_source=std::filesystem::path(transfer_source.toStdU16String());
    if(cancellable)options.step_stop=stop->get_token();
    if(format==interchange::Format::Step)options.step_progress=std::make_shared<kernel::StepImportProgress>();
    const auto start=[=,this](auto job,auto completed) {
        auto* poll=new QTimer(this);
        poll->setObjectName("documentImportTask");
        poll->setProperty("target",tab);
        poll->setProperty("source",name);
        auto* panel=new ui::OperationBubble(viewer_);
        panel->setObjectName("tabImportProgress");
        auto* line=panel->row;
        // Counts belong to one phase of one tab. The full import has no
        // meaningful percentage, so keep its busy indicator independent.
        QElapsedTimer elapsed;
        elapsed.start();
        const auto message=tr("Importuji %1…").arg(name);
        auto* progress=new StatusOperationProgressBar(panel);
        progress->setObjectName("tabImportProgressBar");
        progress->bubble_text_only=true;
        progress->setRange(0,0);
        progress->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        progress->setToolTip(message);
        progress->setTextVisible(true);
        progress->setMinimumHeight(progress->fontMetrics().height()+2);
        line->addWidget(progress,1);
        if(cancellable){
            auto* cancel=new QPushButton(tr("Zrušit"),panel);
            cancel->setObjectName("stepImportCancel");
            line->addWidget(cancel);
            connect(cancel,&QPushButton::clicked,poll,[=,this]{
                stop->request_stop();cancel->setEnabled(false);
                cancel->setText(sw?tr("Cancelling SolidWorks import…"):freecad?tr("Cancelling FreeCAD import…"):
                    neu?tr("Cancelling NEU import…"):tr("Cancelling STEP import…"));
                panel->layout()->activate();
            });
        }
        const auto visible=[this,tab]{return tabs_->tabData(tabs_->currentIndex()).toString()==tab;};
        const auto position=[this,panel,visible,progress,elapsed,message,name,steps=options.step_progress]{
            if(!visible()){panel->hide();return;}
            const int width=std::min(620,std::max(1,viewer_->width()-24));
            panel->resize(width,panel->sizeHint().height());
            panel->move(std::max(0,(viewer_->width()-panel->width())/2),12);
            panel->show();
            const auto ms=elapsed.elapsed();
            const auto metrics=progress->fontMetrics();
            panel->layout()->activate();
            const auto widthLeft=std::max(1,progress->width()-4);
            QString text;
            const auto finalPhase=panel->property("finalPhase").toString();
            if(steps||!finalPhase.isEmpty()){
                const auto phase=finalPhase.isEmpty()?step_import_status(steps->snapshot()):finalPhase;
                const auto timed=ui::operation_elapsed_text(phase,ms);
                const auto free=widthLeft-metrics.horizontalAdvance(timed+" — ");
                // Elide long paths before the counters and elapsed time.
                const auto file=metrics.elidedText(name,Qt::ElideMiddle,std::max(0,free));
                text=file.isEmpty()?timed:ui::operation_elapsed_text(phase+" — "+file,ms);
                const auto hint=phase+" — "+name;
                if(progress->toolTip()!=hint)progress->setToolTip(hint);
            }else text=ui::operation_elapsed_text(message,ms);
            progress->setFormat(metrics.elidedText(text,Qt::ElideMiddle,widthLeft));
            panel->raise();
        };
        const auto final_phase=[panel,position,visible](const QString& text) {
            if(auto* cancel=panel->findChild<QPushButton*>("stepImportCancel"))cancel->hide();
            panel->setProperty("finalPhase",text);
            if(!visible())return;
            position();
            panel->repaint();
        };
        connect(tabs_,&QTabBar::currentChanged,panel,position);
        auto task=std::make_shared<std::future<void>>(tab_import::submit(std::move(job.calculate),stop->get_token()));
        connect(poll,&QObject::destroyed,[stop,task]{
            stop->request_stop();
            if(task->valid())task->wait();
        });
        connect(poll,&QTimer::timeout,this,[=,this,job=std::move(job)]() mutable {
            if(!workspace_.find(id))stop->request_stop();
            position();
            if(task->wait_for(std::chrono::milliseconds(0))!=std::future_status::ready||
               closing_||operation_activity_->active()||QApplication::activeModalWidget())return;
            // Do not reallocate the live document list inside another editor.
            if(!stop->stop_requested()&&(properties_dialog_||!active_sketch_id_.empty()||section_dialog_))return;
            poll->stop();
            QString failure;
            try {
                task->get();
                kernel::check_step_cancelled(stop->get_token());
                if(part)workspace_.require_part_write(id);
                if(job.prepare_write){
                    job.prepare_write(workspace_);
                    job.prepare_write={};
                    *task=tab_import::submit(std::move(job.write),stop->get_token());
                    poll->start();return;
                }
                // Publication is synchronous and no longer cancellable. Never
                // announce completion before the model is ready for navigation.
                if(options.step_progress)final_phase(tr("Finishing STEP import"));
                auto result=job.commit(workspace_);
                poll->setObjectName({});
                const bool current=visible();
                final_phase(tr("Aktualizuji stav dokumentu…"));
                refresh_tabs();
                if(current){
                    final_phase(tr("Připravuji pohled…"));
                    refresh_scene();
                }
                else {
                    const auto displayed=tab.toStdString();
                    document_presented_frames_.erase(displayed);
                    retained_assembly_scenes_.erase(displayed);
                    viewer_->discard_retained_scene(displayed);
                    if(workspace_.displayed_document_id()==displayed)
                        viewer_->setProperty("preImportPublication",QVariant::fromValue<qulonglong>(viewer_->base_mesh_revision()));
                }
                // Release staging links while feedback is still visible, not
                // later from a deferred timer destructor after "completed".
                job.commit={};
                panel->hide();
                completed(result,current);
            } catch(const kernel::StepImportCancelled&) {
                if(visible())state_->setText(cancelled);
            } catch(const std::exception& error) {
                failure=tr(error.what());
            }
            poll->setObjectName({});panel->hide();panel->deleteLater();poll->deleteLater();
            if(!failure.isEmpty()&&workspace_.find(id)){
                if(visible())QMessageBox::warning(this,tr("Import selhal"),failure);
                else tab_import::notify(tabs_,tab,tr("Import selhal")+" — "+name+"\n"+failure);
            }
            tab_import::clear_marker(tabs_,tab);
        });
        poll->start(35);
        position();refresh_tabs();
    };
    try{
        const auto inform=[this,tab](bool current,const QString& title,const QString& detail) {
            if(current)QMessageBox::information(this,title,detail);
            else tab_import::notify(tabs_,tab,title+"\n"+detail);
        };
        if(part){
            start(workspace::prepare_part_import(workspace_,id,source,options),
                [=,this](const workspace::PartImportReport& report,bool current=true){
                const auto finish=[this,current](const QString& text){if(current)state_->setText(text);};
                if (format == zima::interchange::Format::Dxf) {
                    finish(tr("DXF importováno: %1 entit").arg(report.dxf.imported_entities));
                    if (!report.dxf.warnings.empty()) {
                        QStringList warnings;
                        for (const auto& warning : report.dxf.warnings)
                            if (!warnings.contains(QString::fromStdString(warning))) warnings << QString::fromStdString(warning);
                        inform(current, tr("Upozornění importu DXF"), warnings.join("\n"));
                    }
                } else if(format==zima::interchange::Format::Step&&!recover_history)
                    finish(tr("STEP importován: %1 těles").arg(
                        report.body_ids.size()));
                else if(format==zima::interchange::Format::Iges)
                    finish(tr("IGES importován"));
                else if(recover_history) {
                    const auto& r=report.recovery;
                    if(!r.features) finish(tr("Imported the exact solid without editable history."));
                    else {
                        finish(tr("Recovered %1 features and %2 sketches.").arg(r.features).arg(r.sketches));
                        if(r.inferred || !r.skipped.empty()) {
                            QStringList details;
                            for(const auto& item:r.skipped) details<<QString::fromStdString(item);
                            inform(current,tr("Nastavení importu"),r.inferred?
                                ((sw||format==interchange::Format::Step)?tr("The sketch and extrusion were inferred from the final solid. Check the dimensions and direction before editing."):
                                    tr("NEU sketches and end conditions were inferred from the final solid. Check them before editing.")):
                                tr("The shape matches. These dependencies were not transferred. Check the sketches before editing.")+
                                    "\n"+details.mid(0,12).join("\n")+(details.size()>12?"\n…":""));
                        }
                    }
                }
                else if(sw) finish(tr("SolidWorks model imported"));
                else if(neu) finish(tr("NEU imported"));
                else if(freecad) finish(tr("FreeCAD imported"));
                else finish(tr("STL importován"));
            });
        } else {
            workspace::AssemblyImportOptions assembly;
            assembly.geometry=options;assembly.insert_components_directly=insert_components_directly;
            assembly.working_directory=working_directory_;assembly.templates=native_template_settings(application_settings_);
            start(workspace::prepare_assembly_import(workspace_,id,source,assembly),
                [=,this](const workspace::AssemblyImportReport& report,bool current=true){
                if(current)state_->setText(tr("Import dokončen: %1 dílů, %2 podsestav").arg(report.part_ids.size()).arg(report.assembly_ids.size()));
                if(!report.skipped_step_parts.empty()) {
                    QStringList parts;
                    for(const auto& part:report.skipped_step_parts)
                        parts<<QString::fromStdString(part.name+" ["+part.definition_id+"]");
                    inform(current,tr("Upozornění importu STEP"),
                        tr("Následující neplatné STEP díly byly přeskočeny:\n%1")
                            .arg(parts.join("\n")));
                }
                if(!report.dxf.warnings.empty()) {
                    QStringList warnings;for(const auto& warning:report.dxf.warnings)
                        if(!warnings.contains(QString::fromStdString(warning)))warnings << QString::fromStdString(warning);
                    inform(current,tr("Upozornění importu DXF"),warnings.join("\n"));
                }
            });
        }
    } catch(const std::exception& error){
        QMessageBox::warning(this,tr("Import selhal"),tr(error.what()));
    }

}

void AssemblyWorkspaceWindow::export_file() {
    if(active_render_page_){export_render_image();return;}
    if (const auto* drawing = workspace_.open_drawing(workspace_.displayed_document_id())) {
        auto suggested = drawing->path.empty()
            ? working_directory_ / "drawing.pdf" : drawing->path;
        suggested.replace_extension(".pdf");
        const auto path = save_file(this, tr("Exportovat"),
            QString::fromStdString(document::path_to_utf8(suggested)),
            tr("PDF (*.pdf);;JPEG – aktuální pohled (*.jpg *.jpeg);;DXF – aktuální list (*.dxf)"),
            "pdf", application_settings_.translations);
        if (path.isEmpty()) return;
        try {
            const auto target = std::filesystem::u8path(path.toStdString());
            const auto extension = QFileInfo(path).suffix().toLower();
            if (extension == "pdf") drawing_workspace_->export_pdf(target);
            else if (extension == "jpg" || extension == "jpeg") drawing_workspace_->export_jpg(target);
            else if (extension == "dxf") drawing_workspace_->export_dxf(target);
            else throw std::runtime_error("Unsupported Drawing export format");
            state_->setText(tr("Export uložen: %1").arg(path));
        } catch (const std::exception& error) {
            QMessageBox::warning(this, tr("Export selhal"), error.what());
        }
        return;
    }
    const QString path = save_file(this, tr("Exportovat"),
        QString::fromStdString(document::path_to_utf8(working_directory_)),
        tr("DXF (*.dxf);;STEP (*.step *.stp);;IGES (*.igs *.iges);;STL (*.stl);;PNG (*.png);;JPEG (*.jpg *.jpeg)"));
    if (path.isEmpty()) return;
    const auto context = !active_sketch_id_.empty()
        ? zima::interchange::Context::Sketch
        : workspace_.open_part(workspace_.active_document_id()) != nullptr
            ? zima::interchange::Context::Part : zima::interchange::Context::Assembly;
    const auto format = zima::interchange::format_from_path(std::filesystem::u8path(path.toStdString()));
    if (!zima::interchange::supports(
            format, zima::interchange::Direction::Export, context)) {
        QMessageBox::warning(this, tr("Export nelze provést"), QString::fromStdString(
            zima::interchange::unsupported_reason(
                format, zima::interchange::Direction::Export, context)));
        return;
    }
    if (format == zima::interchange::Format::Png ||
        format == zima::interchange::Format::Jpeg) {
        begin_status_operation(tr("Exportuji aktuální 3D pohled…"));
        update_status_operation(tr("Snímám framebuffer View…"));
        const auto image = viewer_->grabFramebuffer();
        update_status_operation(tr("Zapisuji obrazový soubor…"), -1, 0);
        try {
            // Same atomic encoder as export.view; the file dialog confirmed overwrite.
            run_background_task([image,target=std::filesystem::u8path(path.toStdString())] {
                return drawing_render::write_image(image,target,true);
            });
        } catch(const std::exception& error) {
            finish_status_operation(tr("Export obrázku selhal"),false);
            QMessageBox::warning(this,tr("Export obrázku selhal"),tr(error.what()));
            return;
        }
        finish_status_operation(
            tr("Aktuální 3D pohled exportován: %1").arg(path));
        return;
    }
    if (context == zima::interchange::Context::Assembly &&
        (format == zima::interchange::Format::Step || format == zima::interchange::Format::Iges)) {
        auto* dialog = new ExportOptionsDialog(path, this);
        properties_dialog_ = dialog;
        const auto target_id = workspace_.active_document_id();
        connect(dialog, &QDialog::accepted, this, [this, dialog, path, target_id] {
            const bool include_skeletons = dialog->include_skeletons();
            QTimer::singleShot(0, this, [this, path, target_id, include_skeletons] {
                if (workspace_.active_document_id() != target_id ||
                    workspace_.open_assembly(target_id) == nullptr || !active_sketch_id_.empty()) {
                    QMessageBox::warning(this, tr("Export nelze provést"),
                        tr("Cílový dokument se během nastavení exportu změnil."));
                    return;
                }
                export_selected_model_file(path, include_skeletons);
            });
        });
        connect(dialog, &QObject::destroyed, this, [this, dialog] {
            if (properties_dialog_ == dialog) properties_dialog_ = nullptr;
        });
        dialog->show();
        return;
    }
    export_selected_model_file(path, false);
}

void AssemblyWorkspaceWindow::export_selected_model_file(const QString& path, bool include_skeletons) {
    begin_status_operation(tr("Exportuji %1…").arg(QFileInfo(path).fileName()));
    try {
        const zima::workspace::ExportOptions options{
            .sketch_id = active_sketch_id_,
            .overwrite = true,
            .include_skeletons = include_skeletons,
        };
        // QFileDialog has already obtained confirmation for an existing file.
        static_cast<void>(zima::workspace::export_file(workspace_,workspace_.active_document_id(),
            std::filesystem::u8path(path.toStdString()),options,
            [](auto task){run_background_task(std::move(task));}));
        finish_status_operation(tr("Model exportován: %1").arg(path));
    } catch(const std::exception& error) {
        finish_status_operation(tr("Export modelu selhal"),false);
        QMessageBox::warning(this,tr("Export modelu selhal"),tr(error.what()));
    }
}

} // namespace zima::app
