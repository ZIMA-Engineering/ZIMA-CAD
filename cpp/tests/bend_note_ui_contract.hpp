#pragma once
#include "sheet_bend_measurement_fixture.hpp"
#include "symbol_attachment_dialog.hpp"
#include "application_settings.hpp"
#include <QSettings>

inline void verify_bend_note_ui() {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto events=[]{QApplication::processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QApplication::processEvents();};
    const auto send=[&](QWidget* target,QEvent::Type type,QPointF point,Qt::MouseButton button,Qt::MouseButtons buttons){
        QMouseEvent event(type,point,QPointF(target->mapToGlobal(point.toPoint())),button,buttons,Qt::NoModifier);
        QApplication::sendEvent(target,&event);events();
    };
    QTemporaryDir directory;check(directory.isValid(),"Bend note GUI directory unavailable");
    const auto root=std::filesystem::path(directory.path().toStdString());
    auto part=test::sheet_bend_measurement_fixture();
    document::BendingToolRecord tool;tool.id="note-tool";tool.group_id="steel";tool.group_name="Steel";
    tool.name="OZU352";tool.thickness_mm=3;tool.opening_mm=24;tool.inside_radius_mm=4;tool.k_factor=.5;
    part.history.back().bend.tooling=tool;part.history.back().name="Bend 01";
    kernel::OcctKernel kernel;const auto cache=kernel.evaluate_history(part.kernel_operations());part.save(root/"bend.prtz",cache);
    workspace::Workspace live;live.add_part(part,cache,root/"bend.prtz");
    auto document=drawing::DrawingDocument::create_default();
    auto view=drawing::DrawingDocument::create_view(part.document_id,root/"bend.prtz",cache.back().mesh,drawing::ViewOrientation::Top);
    view.x=110;view.y=150;
    workspace::DrawingProjection projection(&live,{});projection.project(view,{});
    const auto found=std::ranges::find_if(view.model_annotations,[](const auto& item){return item.model_symbol&&item.model_symbol->symbol.id.starts_with("bend-note:");});
    check(found!=view.model_annotations.end(),"Bend note GUI source missing");const auto reference=found->source;
    document.sheets.front().views={view};live.add_drawing(document,root/"bend.drwz");live.activate(document.document_id);live.display_top_level(document.document_id);
    app::DrawingWindow window(&live,false);window.edit_workspace_document(document.document_id);window.resize(1400,1000);window.show();window.fit_sheet();window.select_view_for_test(view.id);events();
    auto* canvas=window.findChild<QWidget*>("drawingCanvas");check(canvas,"Bend note canvas missing");
    auto* show=window.findChild<QAction*>("drawingShowEraseAction");check(show,"Bend note Show/Erase action missing");show->trigger();events();
    auto* chooser=window.findChild<QDialog*>("drawingShowEraseDialog");check(chooser,"Bend note Show/Erase did not open");
    for(const auto* name:{"showEraseDimensions","showEraseAxes","showEraseConstruction"})chooser->findChild<QCheckBox*>(name)->setChecked(false);
    chooser->findChild<QPushButton*>("showEraseAll")->click();chooser->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();events();
    const auto annotation=[&]()->const drawing::ModelAnnotation&{return workspace::drawing_annotation(window.document_for_test(),view.id,reference);};
    check(annotation().visible&&annotation().model_symbol->leader,"Show/Erase did not display the bend note leader");
    const auto count=kernel::body_calculation_count.load();const auto source_revision=live.open_part(part.document_id)->session.revision();
    auto* state=live.open_drawing(document.document_id);
    const auto open=[&](){
        canvas->grab();events();const auto point=window.model_annotation_handle_for_test(reference,0,view.id);check(point.has_value(),"Bend note text grip missing");
        send(canvas,QEvent::MouseButtonPress,*point,Qt::LeftButton,Qt::LeftButton);send(canvas,QEvent::MouseButtonRelease,*point,Qt::LeftButton,Qt::NoButton);
        send(canvas,QEvent::MouseButtonDblClick,*point,Qt::LeftButton,Qt::LeftButton);send(canvas,QEvent::MouseButtonRelease,*point,Qt::LeftButton,Qt::NoButton);
        app::SymbolAttachmentDialog* dialog=nullptr;for(auto* d:window.findChildren<QDialog*>("symbolAttachmentDialog"))if(d->isVisible())dialog=dynamic_cast<app::SymbolAttachmentDialog*>(d);
        check(dialog,"Bend note double-click did not open shared Symbol Properties");
        check(dialog->windowFlags().testFlag(Qt::SubWindow)&&!dialog->findChild<QTableWidget*>("symbolReference")->isVisible()&&
            !dialog->findChild<QComboBox*>("symbolVariant")->isVisible(),"Generated note exposes source reference/definition editing");
        return dialog;
    };
    const auto initial=annotation_layout_test::snapshot(window.document_for_test());const auto revision=state->revision();
    auto* dialog=open();dialog->buttons()->button(QDialogButtonBox::Ok)->click();events();
    check(state->revision()==revision&&annotation_layout_test::snapshot(window.document_for_test())==initial,"Unchanged note OK changed the Drawing");
    dialog=open();dialog->findChild<QCheckBox*>("symbolLeader")->setChecked(false);dialog->findChild<QComboBox*>("symbolShelfMode")->setCurrentIndex(1);
    dialog->buttons()->button(QDialogButtonBox::Cancel)->click();events();
    check(state->revision()==revision&&annotation_layout_test::snapshot(window.document_for_test())==initial,"Bend note Cancel committed the preview");
    dialog=open();dialog->findChild<QComboBox*>("symbolShelfMode")->setCurrentIndex(1);dialog->findChild<QDoubleSpinBox*>("symbolShelfLength")->setValue(6);
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();events();
    check(annotation().model_symbol->short_shelf&&annotation().model_symbol->shelf_length==6,"Short note shelf did not commit");
    check(state->undo(),"Bend note Undo unavailable");window.edit_workspace_document(document.document_id);events();
    check(!annotation().model_symbol->short_shelf,"Bend note Undo lost full underline");
    check(state->redo(),"Bend note Redo unavailable");window.edit_workspace_document(document.document_id);events();
    check(annotation().model_symbol->short_shelf,"Bend note Redo lost short shelf");
    dialog=open();dialog->findChild<QCheckBox*>("symbolLeader")->setChecked(false);
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();events();
    check(!annotation().model_symbol->leader,"Bend note leader could not be disabled");
    dialog=open();dialog->findChild<QCheckBox*>("symbolLeader")->setChecked(true);dialog->findChild<QComboBox*>("symbolShelfMode")->setCurrentIndex(0);
    send(canvas,QEvent::MouseButtonDblClick,{20,20},Qt::MiddleButton,Qt::MiddleButton);
    send(canvas,QEvent::MouseButtonRelease,{20,20},Qt::MiddleButton,Qt::NoButton);
    check(!window.findChild<QDialog*>("symbolAttachmentDialog")&&annotation().model_symbol->leader&&!annotation().model_symbol->short_shelf,
        "Middle-button double-click did not commit note Properties over the View");
    const auto contact=annotation().model_symbol->frame;canvas->grab();events();const auto grip=window.model_annotation_handle_for_test(reference,0,view.id);check(grip.has_value(),"Bend note drag grip missing");
    send(canvas,QEvent::MouseButtonPress,*grip,Qt::LeftButton,Qt::LeftButton);
    send(canvas,QEvent::MouseMove,*grip+QPointF(48,-25),Qt::NoButton,Qt::LeftButton);
    send(canvas,QEvent::MouseButtonRelease,*grip+QPointF(48,-25),Qt::LeftButton,Qt::NoButton);
    check(annotation().paper_handles.contains("text")&&annotation().model_symbol->frame==contact,"Dragging note moved its model contact or failed to move text");
    auto refreshed=window.document_for_test();const auto sources=workspace::drawing_annotation_sources(&live,part.document_id,root/"bend.prtz");
    drawing::refresh_model_annotations(*refreshed.find_view(view.id),sources);
    const auto& refreshed_note=workspace::drawing_annotation(refreshed,view.id,reference);
    check(refreshed_note.model_symbol->leader&&!refreshed_note.model_symbol->short_shelf&&refreshed_note.paper_handles==annotation().paper_handles,"Refresh lost bend note presentation");
    refreshed.save(root/"bend.drwz");const auto reopened=drawing::DrawingDocument::load(root/"bend.drwz");
    check(annotation_layout_test::snapshot(reopened)==annotation_layout_test::snapshot(refreshed),"Reopening lost bend note presentation");
    const auto saved_settings=app::ApplicationSettings::load();
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QSettings config(directory.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);
        config.setValue("Paths/Localization",QString::fromStdString(std::filesystem::absolute("config/localization").generic_string()));config.sync();
        auto settings=app::ApplicationSettings::load(directory.path());app::apply_application_translations(*qApp,settings);
        dialog=open();
        check(dialog->findChild<QCheckBox*>("symbolLeader")->text()==settings.qt_translations.value("Odkazová čára")&&
            dialog->findChild<QComboBox*>("symbolShelfMode")->itemText(0)==settings.qt_translations.value("Pod symbolem")&&
            dialog->findChild<QComboBox*>("symbolLeaderEnding")->itemText(0)==settings.qt_translations.value("Šipka"),"Bend note controls did not follow the selected language");
        for(const auto* theme:{"light","dark","light"}) {
            settings.theme=theme;app::apply_application_appearance(*qApp,settings);events();
            check(dialog->findChild<QCheckBox*>("symbolLeader")->isVisible()&&dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Theme change hid bend note controls");
            dialog->grab().save(QString("build/bend-note-%1-%2.png").arg(language,theme));
        }
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();events();
    }
    app::apply_application_translations(*qApp,saved_settings);app::apply_application_appearance(*qApp,saved_settings);events();
    check(kernel::body_calculation_count.load()==count&&live.open_part(part.document_id)->session.revision()==source_revision,"Bend note editing recalculated or modified the model");
    window.grab().save("build/bend-note-leader.png");
    std::cout<<"Bend note GUI: Show/Erase, shared Properties, leader/shelf, Cancel, unchanged OK, middle confirmation, drag, Undo/Redo, reopening, five languages and live Light/Dark/Light passed\n";
}
