#include "assembly_workspace_window.hpp"
#include "application_settings.hpp"
#include "derived_copy_dialog.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/document/pattern_path.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QPushButton>
#include <QSettings>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QEventLoop>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
int verify_planar_pattern_ui(QApplication& application,const std::filesystem::path& directory) {
    const auto check=[](bool value,const char* text){if(!value)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        for(const QString language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
            QSettings preferences(QString::fromStdString((directory/"config.ini").string()),QSettings::IniFormat);
            preferences.setValue("Application/Language",language);preferences.sync();
            auto settings=ApplicationSettings::load(QString::fromStdString(directory.string()));
            apply_application_translations(application,settings);
            auto part=document::PartDocument::create_default();
            auto source=test::rectangular_feature(part,{2,4,6});
            for(auto& point:part.sketches.back().points)point.x+=30;
            auto layout=sketcher::Sketch::create_default();layout.plane_auto=false;
            static_cast<void>(layout.add_circle(0,0,30));
            auto layout_feature=document::PartDocument::create_sketch_container();layout.owner_container_id=layout_feature.id;
            document::BodyHistoryGraph graph;const auto body=graph.create_body("Path source");
            graph.insert({document::PartHistoryKind::Feature,source.id});graph.insert({document::PartHistoryKind::Feature,layout_feature.id});
            part.history={source,layout_feature};part.sketches.push_back(layout);part.set_body_history(graph);
            kernel::OcctKernel engine;const auto path=directory/(language.toStdString()+"-planar-pattern.prtz");
            part.save(path,engine.evaluate_history(part.kernel_operations()));
            AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1440,1080);window.show();
            check(window.open_document_path(QString::fromStdString(path.string())),"Cannot open planar Pattern fixture");flush();
            check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Cannot activate path source Body");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(tree&&view,"Path Pattern workspace missing");
            const auto row=[&](const std::string& id)->QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id)return *it;
                return nullptr;
            };
            const auto dialog=[&]{return dynamic_cast<DerivedCopyDialog*>(window.findChild<QDialog*>("patternDialog"));};
            tree->setCurrentItem(row(source.id));window.findChild<QAction*>("patternAction")->trigger();flush();
            auto* edit=dialog();check(edit,"Path Pattern dialog missing");const auto id=edit->pending.id;
            edit->request_input(DerivedCopyDialog::first_source_field);edit->set_source(source.id,QStringLiteral("Source"));
            edit->findChild<QComboBox*>("patternMode")->setCurrentIndex(2);flush();
            auto owned=sketcher::Sketch::create_default();owned.plane_auto=false;
            owned.owner_container_id=id;edit->set_sketch(0,owned);
            edit->request_placement(0);flush();
            auto* origin=row(body+":origin");check(origin,"Path Pattern Body Origin missing");
            tree->setCurrentItem(origin);flush();
            check(document::placement_references_use_whole_origin(edit->pending.placement.references),
                "Path Pattern whole-Origin placement did not use the shared contract");
            edit->request_input(DerivedCopyDialog::first_source_field);edit->set_source(source.id,QStringLiteral("Source"));
            auto* plane=edit->findChild<QComboBox*>("patternPathPlane");
            const auto calculations=kernel::body_calculation_count.load();
            plane->setCurrentIndex(2);plane->setCurrentIndex(0);
            edit->findChild<QDoubleSpinBox*>("patternPathPlaneOffset")->setValue(3);
            edit->findChild<QDoubleSpinBox*>("patternPathPlaneOffset")->setValue(0);
            edit->findChild<QSpinBox*>("patternPathCount")->setValue(4);flush();
            check(edit->findChild<QComboBox*>("patternMode")->itemText(2)==settings.qt_translations.value("Along Sketch"),"Path mode is not localized");
            for(const QString theme:{"light","dark","light"}) {
                settings.theme=theme;apply_application_appearance(application,settings);flush();
                check(edit->findChild<QPushButton*>("patternPathSketch")->isVisible(),"Owned path editor is hidden");
                edit->findChild<QCheckBox*>("patternPathReverse")->setChecked(true);
                edit->findChild<QCheckBox*>("patternPathReverse")->setChecked(false);
                edit->findChild<QCheckBox*>("patternFollowTangent")->setChecked(false);
                edit->findChild<QCheckBox*>("patternFollowTangent")->setChecked(true);flush();
            }
            check(kernel::body_calculation_count.load()==calculations,"Path preview calculated solids");
            edit->findChild<QPushButton*>("patternPathSketch")->click();flush();
            auto* finish=window.findChild<QAction*>("finishSketchAction");
            check(!edit->isVisible()&&finish&&finish->isEnabled()&&window.active_sketch_for_test(),"Owned Pattern Sketch editor did not activate");
            check(window.active_sketch_for_test()->id==owned.id,"Path Sketch editor changed identity");
            // Sketch entry animates the camera for 850 ms. Finish that transition
            // before deriving click coordinates, otherwise it moves between clicks.
            QEventLoop settled;QTimer::singleShot(1000,&settled,&QEventLoop::quit);settled.exec();flush();
            const auto draft=*window.active_sketch_for_test();
            view->fit_points({draft.world_point(-40,-40),draft.world_point(40,40)});flush();
            const auto local=[&](QPointF p) {
                const auto ray=view->ray_at(p);check(ray.has_value(),"Owned path camera ray missing");
                const auto q=draft.intersect_ray(ray->first,ray->second);check(q.has_value(),"Owned path camera does not face its plane");return *q;
            };
            const auto screen=[&](double x,double y) {
                const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
                const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,d=ux*vy-uy*vx;
                check(std::abs(d)>1e-12,"Owned path camera projection is singular");
                return QPointF(((x-a[0])*vy-(y-a[1])*vx)/d,(ux*(y-a[1])-uy*(x-a[0]))/d);
            };
            const auto draw_click=[&](double x,double y) {
                const auto at=screen(x,y);
                for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),
                        type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);flush();
                }
            };
            window.findChild<QAction*>("sketchCircleAction")->trigger();flush();draw_click(0,0);draw_click(24,0);
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(&window,&escape);flush();
            const auto authored=*window.active_sketch_for_test();
            if(authored.circles.size()!=1||std::abs(authored.circles.front().radius-24)>=1e-4) {
                std::cerr<<"Owned path input language="<<language.toStdString()<<" circles="<<authored.circles.size();
                if(!authored.circles.empty())std::cerr<<" radius="<<authored.circles.front().radius;
                std::cerr<<" view="<<view->width()<<"x"<<view->height()<<std::endl;
                window.grab().save(QString::fromStdWString((directory/"planar-path-drawing-failure.png").wstring()));
            }
            check(authored.circles.size()==1&&std::abs(authored.circles.front().radius-24)<1e-4,
                "Mouse input did not create the exact owned path circle");
            const auto* center=authored.find_point(authored.circles.front().center_point_id);
            check(center&&std::hypot(center->x,center->y)<1e-4,"Owned path circle center changed");
            window.findChild<QAction*>("undoAction")->trigger();flush();
            check(window.active_sketch_for_test()->circles.empty(),"Owned path creation Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();
            check(window.active_sketch_for_test()->serialized()==authored.serialized(),"Owned path creation Redo changed identity or geometry");
            finish->trigger();flush();check(edit->isVisible()&&!window.active_sketch_for_test(),"Owned path did not return to Properties");
            check(sketcher::Sketch::from_serialized(edit->derived_copy.path_sketch).circles==authored.circles,
                "Pattern did not retain the privately authored path");
            for(const QString key:{"origin:plane:xz","origin:plane:xy"}) {
                edit->request_input(DerivedCopyDialog::path_plane_field);flush();
                QTreeWidgetItem* plane_row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+5).toString()==key&&
                       (*it)->data(0,Qt::UserRole).toString().toStdString()==body+":origin") {plane_row=*it;break;}
                check(plane_row,"Owned path plane reference is missing from Tree");
                tree->expandAll();tree->scrollToItem(plane_row);flush();
                const auto at=tree->visualItemRect(plane_row).center();
                for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,QPointF(at),QPointF(tree->viewport()->mapToGlobal(at)),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(tree->viewport(),&event);
                }
                flush();check(edit->derived_copy.path_plane&&edit->derived_copy.path_plane->owner_id==body+":origin"&&
                    edit->derived_copy.path_plane->semantic_key==key.toStdString(),"Owned path plane selection/replacement failed");
                const auto* plane_field=edit->findChild<QTableWidget*>("patternPathPlaneView");
                check(plane_field&&plane_field->item(0,1)->text()==QObject::tr("Rovina %1").arg(key.sliced(13).toUpper()),
                    "Path plane exposes a technical identity instead of its localized label");
            }
            check(edit->findChild<QTableWidget*>("patternPathReference")->item(0,1)->text()==QObject::tr("Celá dráha"),
                "Owned path exposes a persisted route identity instead of its localized label");
            edit->toggle_occurrence("copy-path-2");
            if(const auto destination=qEnvironmentVariable("ZIMA_CAPTURE_PATTERN_GUIDES");!destination.isEmpty()) {
                check(QDir::isAbsolutePath(destination),"Pattern guide capture needs an absolute output directory");
                const QDir output(QDir(destination).filePath("dialogs/"+language));
                check(QDir().mkpath(output.absolutePath()),"Cannot create Pattern guide output");
                settings.theme="dark";apply_application_appearance(application,settings);flush();
                check(edit->grab().save(output.filePath("planar-pattern.png")),"Cannot capture native Path Pattern Properties");
            }
            edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            if(dialog())window.grab().save(QString::fromStdWString((directory/"planar-pattern-failure.png").wstring()));
            check(!dialog(),"Planar Pattern OK failed");
            auto* save=window.findChild<QAction*>("saveDocumentAction");save->trigger();flush();
            auto saved=document::PartDocument::load(path);
            check(saved.find_container(id)&&saved.find_container(id)->derived_copy.pattern->path.has_value(),"Saved Pattern lost its path mode");
            check(document::placement_references_use_whole_origin(saved.find_container(id)->placement.references),
                "Path Pattern native persistence lost whole-Origin references");
            const auto result=engine.evaluate_history(saved.kernel_operations());
            check(std::abs(result.back().body_outputs.at(body)->volume-144)<1e-6,"Path exclusion has the wrong exact volume");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(!row(id),"Path Pattern Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(row(id),"Path Pattern Redo failed");
            window.show_tree_item_properties(row(id));flush();edit=dialog();check(edit&&edit->path_mode(),"Path Pattern Properties did not reopen");
            edit->findChild<QSpinBox*>("patternPathCount")->setValue(6);edit->reject();flush();save->trigger();flush();
            check(document::PartDocument::load(path).find_container(id)->derived_copy.pattern->count==4,"Cancel committed path changes");
            window.show_tree_item_properties(row(id));flush();edit=dialog();
            const auto before=window.execute_console_command("documents").data;const auto calls=kernel::body_calculation_count.load();
            edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!dialog()&&window.execute_console_command("documents").data==before&&kernel::body_calculation_count.load()==calls,"Unchanged path OK calculated or committed");
            window.show_tree_item_properties(row(id));flush();edit=dialog();
            edit->findChild<QComboBox*>("patternPathSource")->setCurrentIndex(1);flush();
            edit->request_input(DerivedCopyDialog::path_field);
            auto* layout_row=row(layout_feature.id);check(layout_row,"Existing Sketch Tree row is missing");
            tree->expandAll();tree->scrollToItem(layout_row);flush();
            const auto click=tree->visualItemRect(layout_row).center();
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,QPointF(click),QPointF(tree->viewport()->mapToGlobal(click)),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(),&event);
            }
            flush();
            check(edit->derived_copy.reference.owner_id==layout.id&&edit->derived_copy.path_sketch.empty(),"Existing Sketch selection did not bind the authored route");
            auto* route_table=edit->findChild<QTableWidget*>("patternPathReference");
            auto* eye=route_table->cellWidget(0,2)->findChild<QToolButton*>();check(eye&&eye->isEnabled(),"Path inspection eye missing");
            const auto inspected_state=window.execute_console_command("documents").data;
            const auto inspected_calls=kernel::body_calculation_count.load();
            eye->click();flush();check(edit->inspected(DerivedCopyDialog::path_field),"Path eye did not inspect its route");
            eye->click();flush();check(!edit->inspected(DerivedCopyDialog::path_field),"Path eye did not clear inspection");
            check(window.execute_console_command("documents").data==inspected_state&&kernel::body_calculation_count.load()==inspected_calls,
                "Path inspection changed the document or calculated geometry");
            edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Existing Sketch path failed to commit");
            save->trigger();flush();saved=document::PartDocument::load(path);
            check(saved.find_container(id)->derived_copy.path_sketch.empty()&&saved.find_container(id)->derived_copy.reference.owner_id==layout.id,"Existing route identity did not persist");
            const auto stable=window.execute_console_command("documents").data;
            const auto invalid_spacing=[&] {
                window.show_tree_item_properties(row(id));flush();edit=dialog();check(edit,"Path failure Properties missing");
                edit->findChild<QCheckBox*>("patternFullPath")->setChecked(false);
                edit->findChild<QDoubleSpinBox*>("patternPathSpacing")->setValue(1000000);flush();
            };
            invalid_spacing();edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(dialog()&&window.execute_console_command("documents").data==stable,"First failed path OK changed the document");
            edit->reject();flush();check(window.execute_console_command("documents").data==stable,"Failed path Cancel changed the document");
            invalid_spacing();edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(dialog()&&window.execute_console_command("documents").data==stable,"Repeated first failed path OK committed");
            edit->findChild<QSpinBox*>("patternPathCount")->setValue(6);flush();
            edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(dialog()&&window.execute_console_command("documents").data==stable,"Changed path input reused an obsolete failure acknowledgement");
            const auto failed_calls=kernel::body_calculation_count.load();
            edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!dialog()&&kernel::body_calculation_count.load()==failed_calls,"Second unchanged failed path OK recalculated or remained open");
            save->trigger();flush();std::vector<kernel::BodyResult> unresolved;
            saved=document::PartDocument::load(path,&unresolved);
            check(!saved.find_container(id)->derived_copy.reference_valid&&
                std::ranges::any_of(unresolved,[&](const auto& boundary){return boundary.calculation_errors.contains(id);}),
                "Unresolved path definition did not survive native save/reopen");
            window.findChild<QAction*>("undoAction")->trigger();flush();save->trigger();flush();
            check(document::PartDocument::load(path).reference_errors.empty(),"Undo did not repair the failed path definition");
            std::cout<<language.toStdString()<<": owned/existing planar path, whole Origin, plane/offset, Sketch editor, preview, themes, volume, native persistence, Undo/Redo, Cancel, unchanged OK and failed confirmation passed\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<"Planar Pattern GUI: "<<error.what()<<'\n';return 1;}
}
}
