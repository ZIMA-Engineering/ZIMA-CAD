#pragma once
#include "profile_solid_fixture.hpp"
#include <zima/workspace/derived_copy_operations.hpp>
#include <QEventLoop>

inline void verify_mirror_axis_ui() {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto events=[]{QApplication::processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QApplication::processEvents();};
    QTemporaryDir directory;check(directory.isValid(),"Mirror axis GUI directory unavailable");
    const auto root=std::filesystem::path(directory.path().toStdString());
    kernel::OcctKernel kernel;workspace::Workspace live;
    auto part=document::PartDocument::create_default();auto stock=test::rectangular_feature(part,{12,16,8});
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Mirror stock"));graph.insert({document::PartHistoryKind::Feature,stock.id});
    part.history={stock};part.set_body_history(graph);part.resolve_constructions();
    const auto source_id=part.document_id;live.add_part(part,kernel.evaluate_history(part.kernel_operations()),root/"mirror.prtz");live.activate(source_id);
    auto edit=workspace::prepare_derived_copy_edit(live,source_id);auto value=edit.initial;
    value.parameters.source_ids={stock.id};value.parameters.reference.semantic_key="origin:plane:yz";value.placement.x=20;
    check(workspace::commit_derived_copy(live,kernel,edit,value),"Mirror axis GUI fixture failed");
    auto* source=live.open_part(source_id);source->session.document().save(root/"mirror.prtz",source->session.calculated_boundaries());
    auto document=drawing::DrawingDocument::create_default();
    auto view=drawing::DrawingDocument::create_view(source_id,root/"mirror.prtz",source->session.calculated_boundaries().back().mesh,drawing::ViewOrientation::Top);
    view.x=110;view.y=150;workspace::DrawingProjection projection(&live,{});projection.project(view,{});
    const auto found=std::ranges::find_if(view.model_annotations,[](const auto& item){return item.source.semantic_id=="mirror:symmetry";});
    check(found!=view.model_annotations.end()&&!found->unresolved,"Mirror axis missing in Top view");const auto reference=found->source;
    document.sheets.front().views={view};live.add_drawing(document,root/"mirror.drwz");live.activate(document.document_id);live.display_top_level(document.document_id);
    source=live.open_part(source_id);
    app::DrawingWindow window(&live,false);window.edit_workspace_document(document.document_id);window.resize(1400,1000);window.show();window.fit_sheet();window.select_view_for_test(view.id);events();
    auto* state=live.open_drawing(document.document_id);auto* canvas=window.findChild<QWidget*>("drawingCanvas");check(canvas,"Mirror axis canvas missing");
    const auto annotation=[&]()->const drawing::ModelAnnotation&{return workspace::drawing_annotation(window.document_for_test(),view.id,reference);};
    const auto open=[&](){
        window.select_view_for_test(view.id);window.findChild<QAction*>("drawingShowEraseAction")->trigger();events();
        QDialog* dialog=nullptr;for(auto* d:window.findChildren<QDialog*>("drawingShowEraseDialog"))if(d->isVisible())dialog=d;
        check(dialog,"Mirror axis Show/Erase did not open");
        for(const auto* name:{"showEraseDimensions","showEraseConstruction","showEraseSymbols"})dialog->findChild<QCheckBox*>(name)->setChecked(false);
        dialog->findChild<QCheckBox*>("showEraseAxes")->setChecked(true);events();return dialog;
    };
    const auto count=kernel::body_calculation_count.load(),source_revision=source->session.revision(),revision=state->revision();
    auto* dialog=open();dialog->findChild<QPushButton*>("showEraseAll")->click();
    check(!annotation().visible,"Mirror axis preview changed the Drawing");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();events();
    check(!annotation().visible&&state->revision()==revision,"Mirror axis Cancel changed the Drawing");
    dialog=open();canvas->grab();events();const auto offered=window.model_annotation_handle_for_test(reference,0,view.id);check(offered.has_value(),"Offered Mirror axis has no View hit");
    for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,*offered,QPointF(canvas->mapToGlobal(offered->toPoint())),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&event);events();
    }
    auto* items=dialog->findChild<QTreeWidget*>("showEraseItems");bool checked=false;
    for(int i=0;i<items->topLevelItemCount();++i)checked|=items->topLevelItem(i)->checkState(0)==Qt::Checked;
    check(checked,"View click did not select the offered Mirror axis");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();events();check(annotation().visible,"Mirror axis Show did not commit");
    const auto shown=annotation();const auto shown_revision=state->revision();
    dialog=open();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();events();
    check(state->revision()==shown_revision,"Unchanged Mirror Show/Erase OK committed");
    check(state->undo(),"Mirror axis Undo unavailable");window.edit_workspace_document(document.document_id);events();check(!annotation().visible,"Mirror axis Undo failed");
    check(state->redo(),"Mirror axis Redo unavailable");window.edit_workspace_document(document.document_id);events();check(annotation()==shown,"Mirror axis Redo changed its identity/geometry");
    const auto printed=window.render_sheet_for_test(true),displayed=window.render_sheet_for_test(false);
    dialog=open();dialog->findChild<QPushButton*>("showEraseErase")->click();dialog->findChild<QPushButton*>("showEraseAll")->click();
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();events();check(!annotation().visible,"Mirror axis Erase failed");
    check(printed!=window.render_sheet_for_test(true)&&displayed!=window.render_sheet_for_test(false),"Mirror axis missing from screen or print paint path");
    check(state->undo(),"Mirror axis Erase Undo unavailable");window.edit_workspace_document(document.document_id);events();
    window.export_pdf(root/"mirror.pdf");check(std::filesystem::file_size(root/"mirror.pdf")>100,"Mirror axis PDF was not written");
    window.document_for_test().save(root/"mirror.drwz");const auto reopened=drawing::DrawingDocument::load(root/"mirror.drwz");
    check(workspace::drawing_annotation(reopened,view.id,reference)==annotation(),"Drawing reopening lost Mirror axis");
    const auto saved_settings=app::ApplicationSettings::load();
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QSettings config(directory.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);
        config.setValue("Paths/Localization",QString::fromStdString(std::filesystem::absolute("config/localization").generic_string()));config.sync();
        auto settings=app::ApplicationSettings::load(directory.path());app::apply_application_translations(*qApp,settings);
        dialog=open();dialog->findChild<QPushButton*>("showEraseErase")->click();items=dialog->findChild<QTreeWidget*>("showEraseItems");bool translated=false;
        for(int i=0;i<items->topLevelItemCount();++i)translated|=items->topLevelItem(i)->text(0).contains(settings.qt_translations.value("Osa zrcadlení"));
        check(translated,"Mirror axis label did not follow the selected language");
        for(const auto* theme:{"light","dark","light"}) {
            settings.theme=theme;app::apply_application_appearance(*qApp,settings);events();
            check(items->isVisible()&&dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled(),"Theme change hid Mirror axis controls");
            // Let the live OpenGL child finish the palette/layout frame before
            // capturing it. Immediate QWidget grabs can contain a cleared FBO.
            QEventLoop painted;QTimer::singleShot(60,&painted,&QEventLoop::quit);painted.exec();events();
            const auto capture=canvas->grab().toImage();const auto grip=window.model_annotation_handle_for_test(reference,0,view.id);
            check(grip.has_value(),"Theme change lost the Mirror axis hit");
            const auto center=(*grip*capture.devicePixelRatio()).toPoint();bool contrast=false;
            for(int y=-12;y<=12;++y)for(int x=-3;x<=3;++x)if(capture.rect().contains(center+QPoint(x,y))) {
                const auto color=capture.pixelColor(center+QPoint(x,y));contrast|=std::max({color.red(),color.green(),color.blue()})>80;
            }
            check(contrast,"Live theme change lost visible Mirror axis contrast");
            capture.save(QString("build/mirror-axis-canvas-%1-%2.png").arg(language,theme));
            window.grab().save(QString("build/mirror-axis-%1-%2.png").arg(language,theme));
        }
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();events();
    }
    app::apply_application_translations(*qApp,saved_settings);app::apply_application_appearance(*qApp,saved_settings);events();
    check(kernel::body_calculation_count.load()==count&&source->session.revision()==source_revision,"Mirror Show/Erase calculated or modified the model");
    std::cout<<"Mirror axis GUI: View picking, Show/Erase, Cancel, unchanged OK, Undo/Redo, screen/print, PDF, native Drawing, five languages and Light/Dark/Light passed\n";
}
