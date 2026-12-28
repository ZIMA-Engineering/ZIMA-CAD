#include "assembly_workspace_window.hpp"
#include "application_settings.hpp"
#include "derived_copy_dialog.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
int verify_planar_pattern_ui(QApplication&,const std::filesystem::path&);
#include "pattern_exclusion_context_ui_verification.inc"
int verify_pattern_exclusion_ui(QApplication& application,const std::filesystem::path& directory) {
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLANAR_PATTERN_ONLY")) {
        if(const auto result=verify_planar_pattern_ui(application,directory))return result;
        try {verify_pattern_exclusion_contexts(application,directory,true);return 0;}
        catch(const std::exception& error){std::cerr<<"Planar Pattern contexts: "<<error.what()<<'\n';return 1;}
    }
    using namespace zima;
    const auto check=[](bool value,const char* text){if(!value)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        for(const QString language:{"cs","en","de","fr","ru"})for(bool circular:{false,true}) {
            QSettings preferences(QString::fromStdString((directory/"config.ini").string()),QSettings::IniFormat);
            preferences.setValue("Application/Language",language);preferences.sync();
            auto settings=app::ApplicationSettings::load(QString::fromStdString(directory.string()));
            app::apply_application_translations(application,settings);
            auto part=document::PartDocument::create_default();
            auto source=test::rectangular_feature(part,{8,6,4});
            for(auto& point:part.sketches.back().points)point.x+=20;
            document::BodyHistoryGraph graph;const auto body=graph.create_body("Pattern source");
            graph.insert({document::PartHistoryKind::Feature,source.id});part.history={source};part.set_body_history(graph);
            kernel::OcctKernel engine;
            const auto path=directory/(language.toStdString()+(circular?"-circular.prtz":"-linear.prtz"));
            part.save(path,engine.evaluate_history(part.kernel_operations()));
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));
            // Leave actual mouse access beside the longest translated form.
            // The former 1440px fixture put its first grip behind the German
            // dialog; points covered by a properties window are not clickable.
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(2200,1000);window.show();
            check(window.open_document_path(QString::fromStdString(path.string())),"Cannot open Pattern exclusion fixture");flush();
            check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,
                "Pattern source Body cannot be activated");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(tree&&view,"Pattern exclusion view missing");
            const auto row=[&](const std::string& id) -> QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;
                return nullptr;
            };
            check(row(source.id),"Pattern source row missing");tree->setCurrentItem(row(source.id));
            window.findChild<QAction*>("patternAction")->trigger();flush();
            const auto find_dialog=[&]{return dynamic_cast<app::DerivedCopyDialog*>(window.findChild<QDialog*>("patternDialog"));};
            auto* dialog=find_dialog();check(dialog,"Pattern dialog missing");
            const auto id=dialog->pending.id;
            // End placement through the ordinary source-entry callback.
            dialog->request_input(app::DerivedCopyDialog::first_source_field);
            dialog->set_source(source.id,QStringLiteral("Source"));
            dialog->findChild<QComboBox*>("patternMode")->setCurrentIndex(circular?1:0);
            dialog->findChild<QSpinBox*>(circular?"patternCircularCount":"patternCount0")->setValue(4);
            if(!circular)dialog->findChild<QDoubleSpinBox*>("patternSpacing0")->setValue(18);
            const auto increment=circular?"patternAxialStep":"patternTwist0";
            const auto step=circular?5.0:15.0;
            auto* control=dialog->findChild<QDoubleSpinBox*>(increment);
            check(control&&control->isEnabled(),"Missing Pattern increment");
            control->setValue(step);
            // Use an immediate frame: animated standard-view transitions move
            // a grip between hover and press and are not this test's subject.
            view->set_camera_frame({circular?-20.:35.,0,100},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,150,45);
            dialog->move(8,8);flush();
            const auto key=circular?"copy-1":"copy-x1-y0-z0";
            const auto semantic="pattern:occurrence:"+std::string(key);
            const auto locate=[&]() {
                std::optional<QPointF> result;double closest=std::numeric_limits<double>::max();
                for(int y=8;y<view->height()-8;y+=6)for(int x=8;x<view->width()-8;x+=6) {
                    if(dialog->geometry().contains(view->mapTo(&window,QPoint(x,y))))continue;
                    for(const auto& offer:view->selection_candidates_at(QPointF(x,y)))
                        if(offer.owner_id==id&&offer.semantic_key==semantic&&offer.distance<closest){result=QPointF(x,y);closest=offer.distance;}
                }
                if(!result) {
                    window.grab().save(QString::fromStdWString((directory/(language.toStdString()+"-grip-missing.png")).wstring()));
                    std::cerr<<"Missing grip language="<<language.toStdString()<<" circular="<<circular
                        <<" input="<<dialog->active_input()<<" view="<<view->width()<<'x'<<view->height()
                        <<" dialog="<<dialog->width()<<'x'<<dialog->height()<<std::endl;
                }
                check(result.has_value(),"Common picker does not offer a Pattern copy grip");return *result;
            };
            const auto mouse=[&](QPointF pixel,QEvent::Type type,Qt::MouseButton button) {
                QMouseEvent event(type,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),button,
                    type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            const auto toggle=[&](QPointF pixel) {
                mouse(pixel,QEvent::MouseMove,Qt::NoButton);
                for(int count=0;count<30&&(!view->offered_candidate()||view->offered_candidate()->semantic_key!=semantic);++count)
                    mouse(pixel,QEvent::MouseButtonPress,Qt::RightButton);
                check(view->offered_candidate()&&view->offered_candidate()->semantic_key==semantic,"Pattern grip cannot be offered");
                mouse(pixel,QEvent::MouseButtonPress,Qt::LeftButton);
                mouse(pixel,QEvent::MouseButtonRelease,Qt::LeftButton);
                mouse(QPointF(1,1),QEvent::MouseMove,Qt::NoButton);
            };
            const auto help_key=QString::fromUtf8("Kliknutím na bod kopii vypnete nebo zapnete. Fialová: zapnuto. Bílá: vypnuto. Zdroj zůstává zachován.");
            check(dialog->findChild<QLabel*>("patternOccurrenceHelp")->text()==settings.qt_translations.value(help_key),"Pattern exclusion help is not localized");
            const auto prior_hit=locate();
            dialog->request_placement(0);flush();
            check(std::ranges::none_of(view->selection_candidates_at(prior_hit),[&](const auto& candidate){return candidate.semantic_key==semantic;}),
                "A Pattern grip leaked into placement reference entry");
            mouse(QPointF(1,1),QEvent::MouseButtonPress,Qt::MiddleButton);
            mouse(QPointF(1,1),QEvent::MouseButtonRelease,Qt::MiddleButton);
            flush();check(find_dialog()==dialog,"Ending placement committed Pattern Properties");
            static_cast<void>(locate());
            for(const QString theme:{"light","dark","light"}) {
                settings.theme=theme;app::apply_application_appearance(application,settings);flush();
                const auto hit=locate();
                const auto document_state=window.execute_console_command("documents").data;
                const auto base=view->base_mesh_revision(),calculations=kernel::body_calculation_count.load();
                const auto before_camera=view->camera_state();const auto original_wire=view->transient_edges();
                const auto enabled_image=view->grabFramebuffer();
                toggle(hit);
                if(!dialog->derived_copy.pattern->excluded_copies.contains(key))
                    window.grab().save(QString::fromStdWString((directory/"pattern-click-failure.png").wstring()));
                check(dialog->derived_copy.pattern->excluded_copies.contains(key),"Click did not exclude the intended copy");
                check(view->transient_edges().size()<original_wire.size(),"Excluded copy remains in the wire preview");
                const auto image=view->grabFramebuffer();check(!image.isNull(),"Pattern grip framebuffer absent");
                bool white=false;
                const double ratio=image.width()/static_cast<double>(view->width());
                for(int y=std::max(0,int((hit.y()-10)*ratio));y<std::min(image.height(),int((hit.y()+10)*ratio));++y)
                    for(int x=std::max(0,int((hit.x()-10)*ratio));x<std::min(image.width(),int((hit.x()+10)*ratio));++x) {
                        const auto pixel=image.pixelColor(x,y),prior=enabled_image.pixelColor(x,y);
                        white|=pixel.red()>245&&pixel.green()>245&&pixel.blue()>245&&
                            std::abs(prior.red()-208)<5&&std::abs(prior.green()-92)<5&&prior.blue()>245;
                    }
                check(white,"Excluded Pattern copy has no visible white grip");
                toggle(hit);check(!dialog->derived_copy.pattern->excluded_copies.contains(key),"Second click did not restore the copy");
                kernel::BodyResult old_preview,new_preview;
                old_preview.mesh.edges=original_wire;new_preview.mesh.edges=view->transient_edges();
                check(document::serialize_body_result(old_preview)==document::serialize_body_result(new_preview),
                    "Restoring a copy changed the preview wire");
                check(view->base_mesh_revision()==base&&kernel::body_calculation_count.load()==calculations,
                    "Toggling a copy republished the base scene or calculated geometry");
                check(view->camera_state()==before_camera&&window.execute_console_command("documents").data==document_state,
                    "Toggling a pending copy changed the camera or committed the document");
            }
            toggle(locate());
            auto* count=dialog->findChild<QSpinBox*>(circular?"patternCircularCount":"patternCount0");
            count->setValue(2);count->setValue(4);flush();
            check(dialog->derived_copy.pattern->excluded_copies.contains(key),"Changing the count lost the exclusion");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!find_dialog(),"Pattern exclusion OK failed");
            auto* save=window.findChild<QAction*>("saveDocumentAction");save->trigger();flush();
            auto saved=document::PartDocument::load(path);
            check(saved.find_container(id)&&saved.find_container(id)->derived_copy.pattern->excluded_copies.contains(key),"Native Part lost excluded copy");
            const auto calculated=engine.evaluate_history(saved.kernel_operations());
            check(std::abs(calculated.back().volume-3*8*6*4)<1e-7,"Excluded copy has the wrong native volume");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(!row(id),"Pattern creation Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(row(id),"Pattern creation Redo failed");
            window.show_tree_item_properties(row(id));flush();dialog=find_dialog();
            check(dialog&&dialog->derived_copy.pattern->excluded_copies.contains(key),"Reopened Pattern lost exclusion");
            check(std::abs(dialog->findChild<QDoubleSpinBox*>(increment)->value()-step)<1e-8,
                "Reopened Pattern lost its screw increment");
            dialog->move(8,8);
            view->set_camera_frame({circular?-20.:35.,0,100},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,150,45);flush();
            toggle(locate());
            check(!dialog->derived_copy.pattern->excluded_copies.contains(key),"Reopened Pattern mouse click did not restore its copy");
            toggle(locate());
            check(dialog->derived_copy.pattern->excluded_copies.contains(key),"Reopened Pattern mouse click did not exclude its copy");
            toggle(locate());dialog->reject();flush();save->trigger();flush();
            saved=document::PartDocument::load(path);
            check(saved.find_container(id)->derived_copy.pattern->excluded_copies.contains(key),"Cancel committed a pending inclusion");
            window.show_tree_item_properties(row(id));flush();dialog=find_dialog();
            const auto state=window.execute_console_command("documents").data;
            const auto calls=kernel::body_calculation_count.load();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!find_dialog()&&kernel::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==state,
                "Unchanged Pattern OK recalculated or created an edit");
            std::cout<<language.toStdString()<<' '<<(circular?"circular":"linear")<<": copy grips, themes, no-work toggles, native volume, Undo/Redo, Cancel and unchanged OK passed\n";
        }
        verify_pattern_exclusion_contexts(application,directory);
        return 0;
    }catch(const std::exception& error){std::cerr<<"Pattern exclusion GUI: "<<error.what()<<'\n';return 1;}
}
} // namespace zima::app
