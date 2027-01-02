#include "print_workspace.hpp"
#include "command_feedback.hpp"
#include "assembly_workspace_window.hpp"
#include "gui_verification.hpp"
#include "cam_body_dialog.hpp"
#include "print_view.hpp"
#include "../tests/print_fixture.hpp"
#include <QSlider>
#include <QSpinBox>
#include <QCheckBox>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <QDoubleSpinBox>
#include "cam_machine_dialog.hpp"
#include "cam_tools_dialog.hpp"
#include "cam_operations_dialog.hpp"
#include "cam_nc_dialog.hpp"
#include "cam_calculation_dialog.hpp"
#include "cam_clamping_dialog.hpp"
#include "global_settings_dialog.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include <zima/workspace/cam_operations.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/command_host/host.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QLabel>
#include <QScopedValueRollback>
#include <QMouseEvent>
#include <QQuaternion>
#include <QWheelEvent>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolButton>
#include <QToolBar>
#include <QElapsedTimer>
#include <QThread>
#include <QFileDialog>
#include <QFile>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
int verify_cam_body(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    unsigned checks{};
    try {
        const auto check=[&](bool ok,const char* message){++checks;if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CAM_TRACE"))std::cerr<<"CAM check "<<checks<<": "<<message<<" = "<<ok<<std::endl;if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto click=[&](QWidget* widget,QPoint point){for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
            QMouseEvent event(type,QPointF(point),QPointF(widget->mapToGlobal(point)),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(widget,&event);flush();}};
        const auto choose_file=[&](auto* trigger,const std::filesystem::path& file){
            bool chosen=false,timed_out=false;QTimer choose;choose.setInterval(80);
            QObject::connect(&choose,&QTimer::timeout,[&]{if(auto* d=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())){
                if(!chosen){d->setDirectory(QString::fromStdString(document::path_to_utf8(file.parent_path())));d->selectFile(QString::fromStdString(document::path_to_utf8(file.filename())));chosen=true;return;}
                if(auto* name=d->findChild<QLineEdit*>("fileNameEdit"))name->setText(QString::fromStdString(document::path_to_utf8(file)));
                QMetaObject::invokeMethod(d,"accept",Qt::DirectConnection);
            }});
            QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,[&]{timed_out=true;if(auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget()))d->reject();});
            choose.start();timeout.start(10000);
            if constexpr(requires{trigger->click();})trigger->click();
            else trigger->trigger();
            choose.stop();timeout.stop();flush();check(chosen&&!timed_out,"CAM library/export file chooser failed");
        };
        const auto paths = gui_verification_paths();
        const auto library = paths.config / "lib/01-ZIMA-CAD/03-CAM";
        const auto locale_directory = QString::fromStdString(document::path_to_utf8(paths.config / "localization"));
        constexpr const char* languages[]{"cs", "en", "de", "fr", "ru", "it", "pl"};
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PRINT_ONLY")){
#include "print_ui_verification.inc"
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PRESS_BRAKE_ONLY")){
            auto doc=document::PartDocument::create_default();
            document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Brake strip"));
            doc.set_body_history(std::move(graph));
            auto driver=sketcher::Sketch::create_default();
            auto p=document::PartDocument::create_sheet_profile_container(driver.id);
            driver.owner_container_id=p.id;driver.name=p.name;
            p.sheet_profile.width.symmetric=true;p.sheet_profile.width.sides[0].length=45.;
            p.sheet_profile.thickness=1.;p.sheet_profile.thickness_override=true;
            static_cast<void>(driver.add_segment(0,0,35,0));
            static_cast<void>(driver.add_arc(35,5,35,0,40,5));
            static_cast<void>(driver.add_segment(40,5,40,150));
            static_cast<void>(driver.add_arc(35,150,40,150,35,155));
            static_cast<void>(driver.add_segment(35,155,0,155));
            doc=workspace::prepare_sheet_profile(doc,p,driver).document;
            kernel::OcctKernel engine;
            const auto path=directory/"brake-strip.prtz";
            doc.save(path,workspace::calculate_part_with_resolved_references(engine,doc));
            window.resize(1600,1100);window.show();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Brake test Part did not open");
            flush();window.activate_body({});flush();
            auto& session=window.workspace_.open_part(doc.document_id)->session;
            const auto find=[&](const QString& kind)->QTreeWidgetItem*{
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it)if((*it)->data(0,Qt::UserRole+3)==kind)return *it;
                return nullptr;
            };
            auto* cam=find("part-cam-group");check(cam,"CAM group missing");
            window.activate_assembly_group(cam);flush();
            const auto revision=session.revision();
            auto* action=window.findChild<QAction*>("createBrakeAction");check(action&&action->isEnabled(),"Brake creation is unavailable");
            auto* brake_button=qobject_cast<QToolButton*>(window.tools_toolbar_->widgetForAction(action));
            check(brake_button&&brake_button->isVisible(),"Press brake button missing from CAM");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")){
                const auto snapshot=directory/"cam-toolbar.png";
                check(window.tools_toolbar_->grab().save(QString::fromStdString(document::path_to_utf8(snapshot))),"Toolbar capture failed");
            }
            click(brake_button,brake_button->rect().center());
            auto* dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
            check(dialog&&dialog->objectName()=="pressBrakeDialog"&&dialog->parentWidget()==&window&&
                  (dialog->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Internal brake window missing");
            auto* table=dialog->findChild<QTableWidget*>("brakeOrder");
            check(table&&table->rowCount()==2,"Two native bends not found");
            QTemporaryDir temporary;
            for(const auto* language:languages){
                QSettings cfg(temporary.filePath("config.ini"),QSettings::IniFormat);
                cfg.setValue("Application/Language",language);cfg.setValue("Paths/Localization",locale_directory);cfg.sync();
                auto settings=ApplicationSettings::load(temporary.path());apply_application_translations(application,settings);flush();
                window.rebuild_application_toolbar();
                check(action->text()==settings.qt_translations.value("Create press brake study")&&
                    window.findChildren<QAction*>("createBrakeAction").size()==1&&
                    dialog->windowTitle()==settings.qt_translations.value("Press brake")&&
                    dialog->findChild<QComboBox*>("brakeFrame")->itemText(1)==settings.qt_translations.value("Prototype 1000")&&
                    dialog->findChild<QCheckBox*>("brakeSingle")->text()==settings.qt_translations.value("One bend")&&
                    dialog->findChild<QPushButton*>("brakeCopy")->text()==settings.qt_translations.value("Copy sequence")&&
                    dialog->findChild<QComboBox*>("brakePunch")->toolTip()==settings.qt_translations.value("XY section. Punch tip at the origin, body towards +Y. Centre the length on Z = 0.")&&
                    dialog->findChild<QComboBox*>("brakeDie")->toolTip()==settings.qt_translations.value("XY section. Origin on the V centreline at the shoulder tops, body towards −Y. Centre the length on Z = 0.")&&
                    dialog->findChild<QComboBox*>("brakePunch")->currentText()==settings.qt_translations.value("Straight 78° · 12 mm")&&
                    dialog->findChild<QComboBox*>("brakePunch")->itemText(1)==settings.qt_translations.value("Full wedge 80°")&&
                    dialog->findChild<QComboBox*>("brakePunch")->itemText(2)==settings.qt_translations.value("Gooseneck 78° · 18 mm offset")&&
                    dialog->findChild<QComboBox*>("brakePunch")->itemText(3)==settings.qt_translations.value("Deep gooseneck %1° · R3 · H%2 · %3 mm throat").arg(80).arg(163).arg(21)&&
                    dialog->findChild<QComboBox*>("brakePunch")->itemText(4)==settings.qt_translations.value("Deep gooseneck %1° · R3 · H%2 · %3 mm throat").arg(85).arg(250).arg(22)&&
                    dialog->findChild<QComboBox*>("brakeDie")->currentText()==settings.qt_translations.value("V 78° · H 90 mm")&&
                    table->horizontalHeaderItem(3)->text()==settings.qt_translations.value("Lock step")&&
                    dialog->findChild<QComboBox*>("brakeSpeed")->toolTip()==settings.qt_translations.value("Playback speed")&&
                    dialog->findChild<QCheckBox*>("brakeShowPunch")->text()==settings.qt_translations.value("Punch"),
                    "Brake translation failed");
                auto* run=dialog->findChild<QPushButton*>("brakeCalculate");
                auto* bubble=dialog->findChild<QWidget*>("brakeProgress");
                check(run&&bubble&&!bubble->isVisible(),"Missing idle brake progress");
                run->click();
                const auto initial=settings.qt_translations.value("Finding bend order · %1 trials").arg(0);
                check(bubble->isVisible()&&bubble->findChild<QLabel*>()->text()==
                      settings.qt_translations.value("%1 — %2 s").arg(initial,"0"),
                      "Initial progress did not follow language");
                if(const auto out=qEnvironmentVariable("ZIMA_VERIFY_BUBBLE_CAPTURE");!out.isEmpty())
                    check(bubble->grab().save(out+"/brake-"+language+".png"),"Cannot capture localized brake bubble");
                run->click();
                check(!bubble->isVisible(),"Stop left the brake progress visible");
            }
            auto* lock=qobject_cast<QCheckBox*>(table->cellWidget(0,3));check(lock,"Lock input missing");lock->click();
            auto* calculate=dialog->findChild<QPushButton*>("brakeCalculate");
            auto* timeline=dialog->findChild<QSlider*>("brakeTimeline");
            check(calculate&&timeline&&!timeline->isEnabled(),"Unverified sequence playable");
            click(calculate,calculate->rect().center());
            QElapsedTimer elapsed;elapsed.start();
            while(!timeline->isEnabled()&&elapsed.elapsed()<70000&&!dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled()){
                QThread::msleep(20);flush();
            }
            if(!timeline->isEnabled())std::cerr<<dialog->findChild<QLabel*>("brakeStatus")->text().toStdString()<<std::endl;
            check(timeline->isEnabled(),"U sequence failed");
            auto* view=dynamic_cast<viewer::MeshView*>(dialog->findChild<QWidget*>("brakeView"));
            check(view&&view->isVisible(),"Missing 3D player");
            auto* speed=dialog->findChild<QComboBox*>("brakeSpeed");
            check(speed&&speed->isEnabled()&&speed->currentData().toDouble()==1.,"Unexpected playback speed");
            const auto view_start=view->camera_state();
            const auto has_owner=[](const viewer::MeshView* mesh,const std::string& id){
                const auto& refs=mesh->mesh().triangle_references;
                for(std::size_t n=0;n<refs.size();++n)if(refs[n].owner_id==id)return true;
                return false;
            };
            check(has_owner(view,"bend")&&has_owner(view,"ram")&&has_owner(view,"bed"),"Missing active bend or tools");
            auto* punch=dialog->findChild<QCheckBox*>("brakeShowPunch");
            auto* die=dialog->findChild<QCheckBox*>("brakeShowDie");
            punch->click();die->click();flush();
            check(!has_owner(view,"ram")&&!has_owner(view,"bed")&&has_owner(view,"bend")&&
                  view->camera_state()==view_start&&timeline->isEnabled(),"Hiding tools changed the plan or view");
            punch->click();die->click();flush();
            check(view_start[0]>.97f&&std::abs(view_start[3])<.05f,"Unexpected brake camera orientation");
            auto* next=dialog->findChild<QPushButton*>("brakeNext");click(next,next->rect().center());
            check(timeline->value()==500,"Next bend did not seek");
            dialog->findChild<QAction*>("brakePlayAction")->trigger();QThread::msleep(70);flush();
            const auto centre=view->rect().center();
            QWheelEvent wheel(QPointF(centre),QPointF(view->mapToGlobal(centre)),{},QPoint(0,120),
                              Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QApplication::sendEvent(view,&wheel);
            const auto zoomed=view->camera_state();
            check(zoomed!=view_start,"Wheel did not zoom during playback");
            const auto rotate=[&](QEvent::Type type,QPoint pt){
                QMouseEvent event(type,QPointF(pt),QPointF(view->mapToGlobal(pt)),
                    type==QEvent::MouseMove?Qt::NoButton:Qt::MiddleButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::MiddleButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);
            };
            rotate(QEvent::MouseButtonPress,centre);
            rotate(QEvent::MouseMove,centre+QPoint(45,28));
            rotate(QEvent::MouseButtonRelease,centre+QPoint(45,28));
            const auto rotated=view->camera_state();
            check(rotated!=zoomed,"Drag did not rotate during playback");
            const auto played=timeline->value();
            QThread::msleep(100);flush();
            check(timeline->value()>played&&view->camera_state()==rotated,"Playback reset the camera or stopped");
            view->set_camera_state(view_start);
            const auto before_speed=timeline->value();
            speed->setCurrentIndex(4);flush();
            check(timeline->value()>=before_speed&&speed->currentData().toDouble()==4.,"Changing speed rewound playback");
            QThread::msleep(135);flush();
            check(timeline->value()>=before_speed+35,"Playback speed was ignored");
            speed->setCurrentIndex(2);
            dialog->findChild<QAction*>("brakePauseAction")->trigger();check(timeline->value()>500,"Playback did not advance");
            timeline->setValue(750);flush();
            check(view->camera_state()==view_start,"Scrubbing moved the camera");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")){
                QSettings cfg(temporary.filePath("config.ini"),QSettings::IniFormat);
                cfg.setValue("Application/Language","cs");cfg.sync();
                auto settings=ApplicationSettings::load(temporary.path());
                apply_application_translations(application,settings);flush();
                dialog->resize(1160,722);flush();
                for(int pos:{100,250,750,850}){
                    timeline->setValue(pos);flush();
                    const auto file=directory/("brake-"+std::to_string(pos)+".png");
                    check(dialog->grab().save(QString::fromStdString(document::path_to_utf8(file))),"Brake capture failed");
                }
            }
            check(session.revision()==revision,"Preview modified Part");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(session.document().brake_studies.size()==1,"Study not saved");
            const auto stored=session.document().brake_studies;
            check(stored.front().order[0].locked,"Fixed bend lost");
            auto* study=find("press-brake-study");
            check(study&&study->parent()==find("part-cam-group"),"Study is outside CAM");
            const auto saved=directory/"brake-study.prtz";
            session.document().save(saved,session.calculated_boundaries());check(document::PartDocument::load(saved).brake_studies==stored,"Study reopening failed");
            const auto after=session.revision();
            window.tree_->itemDoubleClicked(study,0);flush();
            auto* gear=window.findChild<QAction*>("brakeSettingsAction");
            auto* player=window.findChild<QAction*>("brakePlaybackAction");
            auto* prepare=window.findChild<QAction*>("brakeCalculateAction");
            check(!window.properties_dialog_&&gear&&player&&prepare&&gear->isEnabled()&&
                prepare->isEnabled()&&!player->isEnabled(),"Missing brake commands");
            prepare->trigger();flush();elapsed.restart();
            while(elapsed.elapsed()<30000&&window.properties_dialog_){QThread::msleep(20);flush();}
            check(!window.properties_dialog_&&player->isEnabled()&&!prepare->isEnabled()&&
                session.revision()==after,"Brake calculation did not prepare a read-only result");
            player->trigger();flush();
            dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
            check(dialog&&dialog->findChild<QLabel*>("brakeAssignedMachine")&&
                !dialog->findChild<QComboBox*>("brakeFrame")->isVisible(),"Playback exposes a mutable press");
            dialog->reject();flush();
            check(session.revision()==after,"Playback edited the machine");
            gear->trigger();flush();
            dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
            check(dialog&&!dialog->findChild<QSlider*>("brakeTimeline")->isEnabled(),"Reopened study reused stale result");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(session.revision()==after,"Unchanged OK modified study");
            window.show_press_brake(stored.front().id);flush();
            dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
            auto* clearance=dialog->findChild<QDoubleSpinBox*>("brakeGap");
            clearance->setValue(70.);
            dialog->findChild<QPushButton*>("brakeCalculate")->click();elapsed.restart();
            while(elapsed.elapsed()<30000&&!dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled()){
                QThread::msleep(20);flush();
            }
            auto* example=dialog->findChild<QLabel*>("brakePhase");
            check(!dialog->findChild<QSlider*>("brakeTimeline")->isEnabled()&&
                  example->text().contains("°")&&!example->text().contains('%'),"Rejected stroke not identified");
            clearance->setValue(.05);flush();
            check(example->text().isEmpty(),"Old collision survived a clearance change");
            dialog->findChild<QDoubleSpinBox*>("brakeNose")->setValue(2.);
            dialog->reject();flush();
            check(session.document().brake_studies==stored&&session.revision()==after,"Cancel changed study");
            window.undo_action_->trigger();flush();check(session.document().brake_studies.empty(),"Brake Undo failed");
            window.redo_action_->trigger();flush();check(session.document().brake_studies==stored,"Brake Redo failed");
            window.show_press_brake(stored.front().id,true);flush();
            check(!find("press-brake-study")&&session.document().brake_studies.empty(),"Brake removal failed");
            const auto demo=qEnvironmentVariable("ZIMA_VERIFY_BRAKE_DEMO");
            if(!demo.isEmpty()){
                check(window.open_document_path(demo),"Could not open 3D tool test Part");flush();
                const auto* part=window.workspace_.open_part(window.workspace_.active_document_id());
                check(part&&part->session.document().brake_studies.size()==2,"Expected two 3D studies");
                const auto rows=part->session.document().brake_studies;
                for(int i=0;i<2;++i){
                    window.show_press_brake(rows[i].id);flush();
                    dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
                    check(dialog&&dialog->objectName()=="pressBrakeDialog","Missing 3D study dialog");
                    auto* calculate=dialog->findChild<QPushButton*>("brakeCalculate");
                    check(calculate&&calculate->isEnabled(),"Could not calculate 3D study");
                    calculate->click();elapsed.restart();
                    while(elapsed.elapsed()<70000&&!dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled()){
                        QThread::msleep(20);flush();
                    }
                    auto* slider=dialog->findChild<QSlider*>("brakeTimeline");
                    if(!i)slider->setValue(500);
                    dialog->resize(1160,722);flush();
                    const auto label=dialog->findChild<QLabel*>("brakePhase")->text();
                    std::cout<<"3D test "<<i<<" "<<label.toStdString()<<std::endl;
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")){
                        const auto file=directory/("brake-3d-"+std::to_string(i)+".png");
                        check(dialog->grab().save(QString::fromStdString(document::path_to_utf8(file))),"3D capture failed");
                    }
                    check(i?(!slider->isEnabled()&&label.contains("Stop")):slider->isEnabled(),"3D tool check failed");
                    if(i){
                        auto* blocked=dynamic_cast<viewer::MeshView*>(dialog->findChild<QWidget*>("brakeView"));
                        const auto rejected=blocked->mesh().triangles.size();
                        check(has_owner(blocked,"collision")&&blocked->transient_points().size()==1,"Collision not marked");
                        dialog->findChild<QCheckBox*>("brakeShowFrame")->click();flush();
                        check(blocked->mesh().triangles.size()<rejected&&has_owner(blocked,"collision")&&
                              blocked->transient_points().size()==1&&!slider->isEnabled(),"Hiding the press frame removed collision evidence");
                    }
                    dialog->reject();flush();
                }
            }
            const auto returned=qEnvironmentVariable("ZIMA_VERIFY_BRAKE_RETURNS");
            if(!returned.isEmpty()){
                check(window.open_document_path(returned),"Cannot open the returned box");flush();
                const auto* part=window.workspace_.open_part(window.workspace_.active_document_id());
                check(part,"Missing return document");
                const auto studies=part->session.document().brake_studies;
                const auto revision=part->session.revision();
                if(studies.empty())window.show_press_brake();
                else window.show_press_brake(studies.back().id);
                flush();
                dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
                auto* order=dialog?dialog->findChild<QTableWidget*>("brakeOrder"):nullptr;
                check(order&&order->rowCount()==6,"Missing return bends");
                dialog->resize(1310,855);flush();
                auto* punch=dialog->findChild<QComboBox*>("brakePunch");
                const int neck=punch->findData(QStringLiteral("gooseneck-78"));
                check(neck>=0,"Missing relieved punch");
                if(studies.empty()){
                    punch->setCurrentIndex(neck);punch->activated(neck);flush();
                }else check(punch->currentIndex()==neck,"Missing saved gooseneck");
                const auto calculate=[&]{
                    dialog->findChild<QPushButton*>("brakeCalculate")->click();elapsed.restart();
                    while(elapsed.elapsed()<70000&&!dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled()){
                        QThread::msleep(20);flush();
                    }
                };
                calculate();
                auto* slider=dialog->findChild<QSlider*>("brakeTimeline");
                if(!slider->isEnabled())std::cerr<<dialog->findChild<QLabel*>("brakeStatus")->text().toStdString()<<std::endl;
                check(slider->isEnabled(),"Could not form the two returns");
                const auto report=dialog->findChild<QPushButton*>("brakeCopy")->toolTip();
                check(report.contains("294")&&report.contains("186")&&report.contains("286")&&
                      report.contains(punch->itemText(neck)),"Return route lost tooling");
                auto* player=dynamic_cast<viewer::MeshView*>(dialog->findChild<QWidget*>("brakeView"));
                player->fit_points({{-86.,-122.,0.},{-86.,232.,0.}});
                auto camera=player->camera_state();
                const auto rotation=QQuaternion::fromAxisAndAngle(1,0,0,31.F)*QQuaternion::fromAxisAndAngle(0,1,0,-38.F);
                camera[0]=rotation.scalar();camera[1]=rotation.x();camera[2]=rotation.y();camera[3]=rotation.z();
                player->set_camera_state(camera);
                const bool frames=qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_FRAMES");
                for(int pos=0;pos<=1000;pos+=frames?2:10){
                    if(frames){
                        // Allow room in front of the die during loading and removal.
                        const auto time=pos*.006;
                        const auto x=time<4.?-160.:-115.;
                        const auto radius=time<4.?260.:210.;
                        player->fit_points({{x,72.-radius,0.},{x,72.+radius,0.}});
                        camera=player->camera_state();
                    }
                    slider->setValue(pos);flush();
                    check(has_owner(player,"sheet")&&has_owner(player,"ram")&&!has_owner(player,"collision")&&
                          player->camera_state()==camera,"Invalid return playback");
                    if(frames||(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")&&pos>=900)){
                        const auto file=directory/("return-"+std::to_string(pos/2)+".png");
                        check(dialog->grab().save(QString::fromStdString(document::path_to_utf8(file))),"Return capture failed");
                    }
                }
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")){
                    std::ofstream out(directory/"return.tsv",std::ios::binary);
                    out<<report.toStdString();
                }
                auto* lift=dialog->findChild<QDoubleSpinBox*>("brakeLift");
                if(lift->value()!=48.){lift->setValue(48.);calculate();}
                const auto tilted=dialog->findChild<QPushButton*>("brakeCopy")->toolTip();
                check(slider->isEnabled()&&tilted.count("7°")==2,"Missing alternate withdrawal");
                player->fit_points({{-102.,-115.,0.},{-102.,288.,0.}});
                auto detail=player->camera_state();
                const auto side=QQuaternion::fromAxisAndAngle(1,0,0,15.F)*QQuaternion::fromAxisAndAngle(0,1,0,-22.F);
                detail[0]=side.scalar();detail[1]=side.x();detail[2]=side.y();detail[3]=side.z();
                player->set_camera_state(detail);
                const auto capture=qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_TILT");
                for(int pos=860;pos<=1000;pos+=capture?1:2){
                    slider->setValue(pos);flush();
                    check(has_owner(player,"sheet")&&has_owner(player,"ram")&&!has_owner(player,"collision")&&
                          player->camera_state()==detail,"Invalid tilted extraction");
                    if(capture){
                        const auto file=directory/("tilt-"+std::to_string(pos-860)+".png");
                        check(dialog->grab().save(QString::fromStdString(document::path_to_utf8(file))),"Tilt capture failed");
                    }
                }
                if(capture){
                    std::ofstream out(directory/"tilt.tsv",std::ios::binary);
                    out<<tilted.toStdString();
                }
                lift->setValue(25.);calculate();
                check(!slider->isEnabled()&&has_owner(player,"collision"),"Missing short-lift collision");
                dialog->reject();flush();
                check(part->session.revision()==revision&&part->session.document().brake_studies==studies,
                      "Inspecting the return collision modified the study");
            }
            const auto attached=qEnvironmentVariable("ZIMA_VERIFY_BRAKE_PROFILE_RETURN");
            if(!attached.isEmpty()){
                const auto input=temporary.filePath("brake-return-input.prtz");
                check(QFile::copy(attached,input),"Cannot copy the input box");
                check(window.open_document_path(input),
                      "Cannot open the box with a return Profile");flush();
                const auto* part=window.workspace_.open_part(window.workspace_.active_document_id());
                check(part,"Missing return Profile document");
                const auto revision=part->session.revision();
                window.show_press_brake();flush();
                dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
                auto* source=dialog?dialog->findChild<QComboBox*>("brakeSource"):nullptr;
                check(source&&source->count()==1&&source->currentIndex()==0&&!source->currentText().isEmpty(),
                      "Converted body with a return Profile was not selected");
                check(dialog->findChild<QTableWidget*>("brakeOrder")->rowCount()==5,"Missing return Profile bend");
                auto* stations=dialog->findChild<QComboBox*>("brakeStation");
                check(stations&&stations->count()==3,"Missing third punch span");
                auto* progress=dialog->findChild<QWidget*>("brakeProgress");
                auto* compute=dialog->findChild<QPushButton*>("brakeCalculate");
                check(progress&&progress->property("operationBubble").toBool()&&!progress->isVisible(),"Missing progress bubble");
                compute->click();flush();
                check(progress->isVisible()&&compute->isEnabled()&&
                      !progress->findChild<QLabel*>()->text().isEmpty(),"Missing active brake calculation");
                if(const auto out=qEnvironmentVariable("ZIMA_VERIFY_BUBBLE_CAPTURE");!out.isEmpty())
                    check(progress->grab().save(out+"/brake.png"),"Cannot capture brake bubble");
                compute->click();flush();
                check(!progress->isVisible()&&part->session.revision()==revision,"Stop kept a pending calculation");
                for(const auto& type:{QStringLiteral("slim-punch"),QStringLiteral("gooseneck-78"),
                                      QStringLiteral("deep-80-r3-h163"),QStringLiteral("deep-85-r3-h250")}){
                    auto* punch=dialog->findChild<QComboBox*>("brakePunch");
                    for(int i=0;i<stations->count();++i){
                        stations->setCurrentIndex(i);flush();
                        const int index=punch->findData(type);
                        check(index>=0,"Missing return Profile tooling");
                        punch->setCurrentIndex(index);punch->activated(index);flush();
                        auto* nose=dialog->findChild<QDoubleSpinBox*>("brakeNose");
                        check(nose->isEnabled()!=type.startsWith("deep-")&&nose->value()==3.,
                              "Wrong nose on return Profile tool");
                    }
                    dialog->findChild<QPushButton*>("brakeCalculate")->click();elapsed.restart();
                    while(elapsed.elapsed()<70000&&!dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled()){
                        QThread::msleep(20);flush();
                    }
                    check(dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Return Profile calculation timed out");
                    const auto status=dialog->findChild<QLabel*>("brakeStatus")->text();
                    auto* slider=dialog->findChild<QSlider*>("brakeTimeline");
                    std::cerr<<"Profile return "<<type.toStdString()<<" "<<elapsed.elapsed()<<" ms "
                             <<slider->isEnabled()<<" "<<status.toStdString()<<std::endl;
                    check(!progress->isVisible(),"Brake progress survived calculation");
                    check(!status.isEmpty()&&slider->isEnabled()==type.startsWith("deep-"),
                          "Unexpected result of the Profile return check");
                    auto* player=dynamic_cast<viewer::MeshView*>(dialog->findChild<QWidget*>("brakeView"));
                    if(!slider->isEnabled()){
                        const auto label=dialog->findChild<QLabel*>("brakePhase")->text();
                        std::cerr<<label.toStdString()<<std::endl;
                        check(has_owner(player,"collision")&&!label.isEmpty(),"Missing Profile collision marker");
                    }else{
                        const auto report=dialog->findChild<QPushButton*>("brakeCopy")->toolTip();
                        check(report.contains("12,05")||report.contains("12.05"),"Missing sheet shift in sequence");
                        const auto camera=player->camera_state();
                        // Inspect the actual displayed vertices in the first
                        // five-bend cycle, including the stationary stop at X.
                        const auto point=[&](int pos,const std::string& id){
                            slider->setValue(pos);flush();
                            const auto& mesh=player->mesh();
                            for(std::size_t n=0;n<mesh.triangle_references.size();++n)
                                if(mesh.triangle_references[n].owner_id==id)
                                    return mesh.vertices.at(mesh.triangles.at(3*n));
                            throw std::runtime_error("Missing brake playback object");
                        };
                        const auto same=[](double a,double b){return std::abs(a-b)<1.e-6;};
                        const auto park=point(0,"gauge").x,at=point(24,"gauge").x;
                        check(park>point(12,"gauge").x&&point(12,"gauge").x>at,"Stops did not position first");
                        const auto start=point(0,"sheet"),mid=point(44,"sheet"),seated=point(64,"sheet");
                        check(same(start.x,point(24,"sheet").x)&&mid.x>start.x&&seated.x>mid.x&&
                              same(start.y,seated.y)&&same(start.z,seated.z),"Sheet did not load from the front");
                        for(int pos:{24,44,64,92,103,116,128})
                            check(same(point(pos,"gauge").x,at),"Gauge moved before the bend finished");
                        check(point(138,"gauge").x>at&&point(138,"gauge").x<park&&
                              same(point(148,"gauge").x,park)&&point(138,"ram").y>point(128,"ram").y,
                              "Gauge did not return together with ram");
                        const auto out=point(199,"sheet"),raised=point(184,"sheet");
                        check(out.x<raised.x&&same(out.z,raised.z),"Sheet did not leave towards operator");
                        for(int pos=730;pos<=800;++pos){
                            slider->setValue(pos);flush();
                            check(has_owner(player,"sheet")&&has_owner(player,"ram")&&!has_owner(player,"collision")&&
                                  player->camera_state()==camera,"Invalid sheet shift playback");
                        }
                    }
                }
                dialog->reject();flush();
                check(part->session.revision()==revision,"Inspecting a return Profile modified the Part");
                window.show_press_brake();flush();
                dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
                stations=dialog->findChild<QComboBox*>("brakeStation");
                const QStringList tools{"gooseneck-78","deep-80-r3-h163","deep-85-r3-h250"};
                for(int i=0;i<stations->count();++i){
                    stations->setCurrentIndex(i);flush();
                    auto* punch=dialog->findChild<QComboBox*>("brakePunch");
                    const int index=punch->findData(tools[i]);
                    punch->setCurrentIndex(index);punch->activated(index);flush();
                }
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                const auto studies=part->session.document().brake_studies;
                check(studies.size()==1&&studies.front().stations.size()==3&&studies.front().order.size()==5,
                      "Incomplete return study");
                for(int i=0;i<3;++i){
                    const auto& station=studies.front().stations[i];
                    check(station.punches.size()==1&&station.punches.front().source==tools[i].toStdString()&&
                          station.nose_mm==3.,"Lost gooseneck choice");
                }
                const auto saved_box=directory/"brake-return.prtz";
                part->session.document().save(saved_box,part->session.calculated_boundaries());
                check(document::PartDocument::load(saved_box).brake_studies==studies,"Lost return study on disk");
                window.undo_action_->trigger();flush();
                check(part->session.document().brake_studies.empty(),"Return study Undo failed");
                window.redo_action_->trigger();flush();
                check(part->session.document().brake_studies==studies,"Return study Redo failed");
                const auto after_redo=part->session.revision();
                window.show_press_brake(studies.front().id);flush();
                dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
                stations=dialog->findChild<QComboBox*>("brakeStation");
                for(int i=2;i>=0;--i){
                    stations->setCurrentIndex(i);flush();
                    check(dialog->findChild<QComboBox*>("brakePunch")->currentData().toString()==tools[i]&&
                          dialog->findChild<QDoubleSpinBox*>("brakeNose")->isEnabled()==(i==0),
                          "Wrong punch restored in Properties");
                }
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(part->session.revision()==after_redo,"Unchanged return study generated an edit");
            }
            const auto converted=qEnvironmentVariable("ZIMA_VERIFY_BRAKE_CONVERTED");
            if(!converted.isEmpty()){
                check(window.open_document_path(converted),"Cannot open the converted box");flush();
                window.show_press_brake();flush();
                dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
                check(dialog&&dialog->findChild<QTableWidget*>("brakeOrder")->rowCount()==4,"Converted bends missing");
                dialog->resize(1310,775);flush();
                dialog->findChild<QPushButton*>("brakeCalculate")->click();elapsed.restart();
                while(elapsed.elapsed()<70000&&!dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled()){
                    QThread::msleep(20);flush();
                }
                auto* slider=dialog->findChild<QSlider*>("brakeTimeline");
                if(!slider->isEnabled())std::cerr<<dialog->findChild<QLabel*>("brakeStatus")->text().toStdString()<<std::endl;
                check(slider->isEnabled(),"Converted box calculation failed");
                const auto report=dialog->findChild<QPushButton*>("brakeCopy")->toolTip();
                check(report.contains("286")&&report.contains("186"),"Different punch lengths missing");
                auto* player=dynamic_cast<viewer::MeshView*>(dialog->findChild<QWidget*>("brakeView"));
                player->fit_points({{-180.,-135.,-165.},{18.,147.,165.}});
                for(int pos:{125,375,625,875,913}){
                    slider->setValue(pos);flush();
                    check(has_owner(player,"sheet")&&has_owner(player,"gauge")&&!has_owner(player,"collision"),
                          "Invalid converted playback");
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")){
                        const auto file=directory/("converted-"+std::to_string(pos)+".png");
                        check(dialog->grab().save(QString::fromStdString(document::path_to_utf8(file))),"Converted capture failed");
                        std::ofstream out(directory/"converted.tsv",std::ios::binary);
                        out<<report.toStdString();
                    }
                }
                dialog->reject();flush();
            }
            const auto box_file=qEnvironmentVariable("ZIMA_VERIFY_BRAKE_BOX");
            if(!box_file.isEmpty()){
                check(window.open_document_path(box_file),"Cannot open the native four-wall box");flush();
                const auto* part=window.workspace_.open_part(window.workspace_.active_document_id());
                check(part&&part->session.document().brake_studies.size()==2,"Missing the two box studies");
                const auto rows=part->session.document().brake_studies;
                const auto rev=part->session.revision();
                for(int i=0;i<2;++i){
                    window.show_press_brake(rows[i].id);flush();
                    dialog=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
                    check(dialog&&dialog->findChild<QTableWidget*>("brakeOrder")->rowCount()==4,"Missing box bends");
                    check(dialog->findChild<QComboBox*>("brakePunch")->currentData()=="slim-punch"&&
                          dialog->findChild<QComboBox*>("brakeDie")->currentData()=="die-78","Lost box tooling");
                    const bool prototype=rows[i].machine=="prototype-1000";
                    if(prototype){
                        auto* pieces=dialog->findChild<QComboBox*>("brakeSegments");
                        auto* space=dialog->findChild<QDoubleSpinBox*>("brakeSpace");
                        check(pieces&&space&&space->value()==1.&&pieces->currentText().contains("[1]"),"Missing segments");
                        auto pick=[&](int id){
                            const int n=pieces->findData(id);check(n>=0,"Stock item missing");
                            pieces->setCurrentIndex(n);pieces->activated(n);
                        };
                        pick(-3);pick(2);pick(3);
                        check(pieces->findData(2)<0&&pieces->findData(3)<0,"Third 25 mm punch available");
                        pick(-2);pick(-1);
                        check(space->value()==1.,"Automatic assembly lost central gap");
                        pick(-3);pick(8);pick(6);pick(2);space->setValue(1.);
                        check(pieces->currentText().contains("[1]"),"Manual gap lost");
                    }
                    dialog->resize(1160,722);
                    dialog->findChild<QPushButton*>("brakeCalculate")->click();elapsed.restart();
                    while(elapsed.elapsed()<70000&&!dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled()){
                        QThread::msleep(20);flush();
                    }
                    const auto capture=[&](int position){
                        if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE"))return;
                        const auto file=directory/("box-"+std::to_string(position)+".png");
                        check(dialog->grab().save(QString::fromStdString(document::path_to_utf8(file))),"Box capture failed");
                    };
                    auto* slider=dialog->findChild<QSlider*>("brakeTimeline");
                    auto* viewer=dynamic_cast<viewer::MeshView*>(dialog->findChild<QWidget*>("brakeView"));
                    const bool front_clear=prototype&&rows[i].stations.front().lift_mm==27.;
                    check(viewer&&slider&&slider->isEnabled()==(i==0||front_clear),"Unexpected box result");
                    if(i==0||front_clear){
                        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")&&qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_FRAMES")){
                            for(int position=0;position<=1000;position+=2){
                                slider->setValue(position);flush();capture(position);
                            }
                        }
                        if(prototype){
                            const auto report=dialog->findChild<QPushButton*>("brakeCopy")->toolTip();
                            check(report.count('\n')==6&&report.contains("[1]")&&has_owner(viewer,"gauge"),"Gauge report missing");
                            auto* stops=dialog->findChild<QCheckBox*>("brakeShowFrame");
                            check(stops&&report.contains("46"),"Missing automatic stop position");
                            stops->click();flush();check(!has_owner(viewer,"gauge"),"Gauge did not hide");
                            stops->click();flush();check(has_owner(viewer,"gauge"),"Gauge did not return");
                            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_CAPTURE")){
                                std::ofstream out(directory/"sequence.tsv",std::ios::binary);
                                out<<report.toStdString();
                            }
                            auto* one=dialog->findChild<QCheckBox*>("brakeSingle");
                            auto* speed=dialog->findChild<QComboBox*>("brakeSpeed");
                            one->click();speed->setCurrentIndex(4);
                            slider->setValue(300);flush();
                            dialog->findChild<QAction*>("brakePlayAction")->trigger();
                            elapsed.restart();
                            while(elapsed.elapsed()<3000&&slider->value()<500){QThread::msleep(25);flush();}
                            QThread::msleep(100);flush();
                            check(slider->value()==500&&dialog->findChild<QTableWidget*>("brakeOrder")->currentRow()==1,
                                  "Single bend continued into the next station");
                            one->click();speed->setCurrentIndex(2);
                            slider->setValue(65);flush();capture(65);
                            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BRAKE_DETAIL")){
                                // Magnify the working zone in the same interactive player.
                                const auto overview=viewer->camera_state();
                                viewer->fit_points({{-34.,-54.,0.},{-34.,126.,0.}});
                                speed->setCurrentIndex(1);
                                for(int step:{0,3})for(int tick=40;tick<=210;++tick){
                                    const int position=250*step+tick;
                                    slider->setValue(position);flush();capture(2000+position);
                                }
                                speed->setCurrentIndex(2);
                                viewer->set_camera_state(overview);
                            }
                        }
                        for(int position:{50,125,375,625,875,940,1000}){
                            slider->setValue(position);flush();
                            check(has_owner(viewer,"bend")&&has_owner(viewer,"sheet")&&
                                  has_owner(viewer,"ram")&&!has_owner(viewer,"collision"),"Invalid playback");
                            capture(position);
                        }
                    }else{
                        check(has_owner(viewer,"collision")&&viewer->transient_points().size()==1,"No box contact");
                        capture(-1);
                    }
                    dialog->reject();flush();
                    check(rev==part->session.revision()&&rows==part->session.document().brake_studies,"Box preview edited source");
                }
            }
            std::cout<<"Press brake checks passed "<<checks<<"\n";return 0;
        }
        auto doc=document::PartDocument::create_default();auto stock_feature=test::rectangular_feature(doc,{20,10,6});
        auto target_feature=test::rectangular_feature(doc,{20,10,4});auto fixture_feature=test::rectangular_feature(doc,{30,14,2});doc.history={stock_feature,target_feature,fixture_feature};
        document::BodyHistoryGraph graph;const auto stock=graph.create_body("Authored stock");graph.insert({document::PartHistoryKind::Feature,stock_feature.id});
        const auto target=graph.create_body("Authored target");graph.insert({document::PartHistoryKind::Feature,target_feature.id});
        const auto fixture=graph.create_body("Authored fixture");graph.insert({document::PartHistoryKind::Feature,fixture_feature.id});
        auto fixture_body=*graph.find(fixture);fixture_body.scope.placement.z=-2;fixture_body.visible=false;graph.update_body(fixture_body);
        auto machining_sketch=sketcher::Sketch::create_default();static_cast<void>(machining_sketch.add_circle(0,0,3));
        auto machining_owner=document::PartDocument::create_sketch_container();machining_sketch.owner_container_id=machining_owner.id;
        doc.sketches.push_back(machining_sketch);doc.history.push_back(machining_owner);static_cast<void>(graph.create_body("Machining profiles"));graph.insert({document::PartHistoryKind::Feature,machining_owner.id});
        if(qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")) {
            doc.name="P01";unsigned number=0;
            for(auto& feature:doc.history)feature.name="F"+std::to_string(++number);
            number=0;for(auto& sketch:doc.sketches)sketch.name="S"+std::to_string(++number);
            const auto bodies=graph.bodies();
            number=0;for(auto body:bodies) {body.name="B"+std::to_string(++number);graph.update_body(body);}
        }
        graph.activate({});doc.set_body_history(graph);
        doc.appearance.bodies[stock]={"#B9C2CC",.55,0};doc.appearance.bodies[target]={"#D8483E",.55,0};doc.appearance.bodies[fixture]={"#667685",.55,0};
        kernel::OcctKernel kernel;const auto path=directory/"cam-setup-ui.prtz";doc.save(path,workspace::calculate_part_with_resolved_references(kernel,doc));
        window.resize(1600,1100);window.show();check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"CAM fixture did not open");flush();window.activate_body({});flush();
        auto& session=window.workspace_.open_part(doc.document_id)->session;auto* tree=window.tree_;auto* view=window.viewer_;
        const auto row=[&](const std::string& id,const QString& kind="part-body")->QTreeWidgetItem*{for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(kind.isEmpty()||(*it)->data(0,Qt::UserRole+3).toString()==kind))return *it;return nullptr;};
        const auto current=[&]{return dynamic_cast<CamBodyDialog*>(window.properties_dialog_);};
        const auto choose=[&](int index,const std::string& id){auto* d=current();auto* refs=d->findChild<QTableWidget*>("camBodySources");click(refs->viewport(),refs->visualItemRect(refs->item(index,3)).center());
            check(d->active_input(),"Source field did not arm");auto* item=row(id);check(item!=nullptr,"Source Tree row missing");tree->scrollToItem(item);flush();click(tree->viewport(),tree->visualItemRect(item).center());
            check(!d->active_input(),"Tree reference did not finish input");};
        auto* create=window.findChild<QAction*>("createCamAction");check(create&&create->isEnabled(),"Create CAM is unavailable at Body level");
        const auto count=kernel::body_calculation_count.load(),revision=session.revision();
        const auto material=document::serialize_body_result(session.calculated_boundaries().back().body_outputs.at(stock));
        create->trigger();flush();auto* dialog=current();check(dialog&&dialog->active_input(),"CAM creation did not arm stock selection");
        check(dialog->parentWidget()==&window&&(dialog->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"CAM properties are not internal");
        check(!dialog->buttons()->button(QDialogButtonBox::Apply),"CAM exposes Apply");
        choose(0,stock);choose(1,target);dialog->arm(2);view->fit_all();flush();bool hidden_offered=false;
        for(int y=5;y<view->height();y+=32)for(int x=5;x<view->width();x+=32)
            for(const auto& candidate:view->selection_candidates_at(QPointF(x,y)))hidden_offered|=candidate.owner_id==fixture;
        check(!hidden_offered,"Hidden unselected fixture was offered by View picking");choose(2,fixture);
        dialog->arm(3);check(!dialog->set_source(fixture)&&dialog->pending_value().cam->fixture_ids==std::vector{fixture},"Duplicate fixture accepted");dialog->end_input();
        check(view->mesh().triangles.size()==session.calculated_boundaries().back().body_outputs.at(stock)->mesh.triangles.size()+session.calculated_boundaries().back().body_outputs.at(target)->mesh.triangles.size()+session.calculated_boundaries().back().body_outputs.at(fixture)->mesh.triangles.size(),"Selected hidden fixture was not displayed");
        auto* refs=dialog->findChild<QTableWidget*>("camBodySources");check(!refs->cellWidget(0,1)&&!refs->cellWidget(1,1),"Required sources expose removal");
        choose(0,target);refs->cellWidget(0,4)->findChild<QToolButton*>()->click();flush();
        check(refs->cellWidget(0,4)->findChild<QToolButton*>()->isChecked()&&!refs->cellWidget(1,4)->findChild<QToolButton*>()->isChecked(),"Inspection leaked into another role using the same Body");
        choose(0,stock);check(dialog->inspected_sources().empty()&&view->transient_edges().empty(),"Source replacement retained old inspection");
        click(refs->viewport(),refs->visualItemRect(refs->item(2,3)).center());
        const auto scene_revision=view->base_mesh_revision();
        auto* eye=refs->cellWidget(2,4)->findChild<QToolButton*>();check(eye,"Fixture inspection eye missing");eye->click();flush();
        check(view->base_mesh_revision()==scene_revision,"Inspection republished the base scene");
        check(dialog->active_input()&&!view->transient_edges().empty(),"Inspection changed entry mode or omitted exact wire");
        for(const auto& edge:view->transient_edges())check(edge.overlay&&edge.color=="#00D1FF","Inspection is not azure through-occlusion wire");
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){QMouseEvent e(type,QPointF(20,20),QPointF(view->mapToGlobal(QPoint{20,20})),Qt::MiddleButton,type==QEvent::MouseButtonPress?Qt::MiddleButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();}
        check(!dialog->active_input()&&dialog->inspected_sources().empty()&&view->transient_edges().empty()&&dialog->pending_value().cam->fixture_ids==std::vector{fixture},"Short middle click failed to end entry/inspection while retaining references");
        refs->cellWidget(2,4)->findChild<QToolButton*>()->click();flush();
        dialog->end_input();const auto top=refs->mapTo(dialog,QPoint{}).y();dialog->resize(dialog->width()+70,dialog->height()+80);flush();
        check(refs->mapTo(dialog,QPoint{}).y()==top&&refs->rowHeight(0)==32,"Resize stretched or moved reference rows");
        auto* remove=refs->cellWidget(2,1)->findChild<QPushButton*>();check(remove,"Fixture remove button missing");remove->click();flush();
        check(dialog->pending_value().cam->fixture_ids.empty()&&dialog->inspected_sources().empty()&&dialog->active_input(),"Fixture removal did not delete its row/inspection and rearm");choose(2,fixture);
        // Actual View picking, including coincident stock/design faces.
        dialog->arm(0);view->fit_all();flush();std::optional<QPointF> hit;
        for(int y=5;y<view->height()&&!hit;y+=16)for(int x=5;x<view->width()&&!hit;x+=16)
            for(const auto& c:view->selection_candidates_at(QPointF(x,y))){check(c.kind==viewer::CandidateKind::Container,"CAM offered a leaf source");if(c.owner_id==stock){hit=QPointF(x,y);break;}}
        check(hit.has_value(),"CAM stock absent from View picking");
        QMouseEvent move(QEvent::MouseMove,*hit,QPointF(view->mapToGlobal(hit->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
        for(std::size_t i=0;i<view->selection_candidates_at(*hit).size();++i){if(view->offered_candidate()&&view->offered_candidate()->owner_id==stock)break;
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){QMouseEvent e(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),Qt::RightButton,type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();}}
        static_cast<void>(view->grabFramebuffer());
        check(view->property("gpuSourceWireVertexCount").toInt()>0,"CAM Body hover omitted its source wire");
        click(view,hit->toPoint());check(dialog->pending_value().cam->stock_id==stock&&!dialog->active_input(),"View source selection failed");
        auto* origin=dialog->findChild<QPushButton*>("containerDefaultOriginButton");check(origin&&origin->isEnabled(),"CAM has no default Origin entry");origin->click();flush();
        check(document::placement_references_use_whole_origin(dialog->pending_value().cam->work_frame.references),"CAM whole-Origin placement failed");
        dialog->findChild<QPushButton*>("camEditMachine")->click();flush();auto* machine=dynamic_cast<CamMachineDialog*>(window.properties_dialog_);check(machine&&!dialog->isVisible(),"Machine did not open within CAM draft");
        choose_file(machine->findChild<QPushButton*>("camImportMachine"),library/"Machines/Turning/Two_axis_lathe.prtz");
        check(machine->pending_value().kind==cam::MachineKind::Turning&&machine->pending_value().axes==2&&
            machine->findChild<QTableWidget*>("camMachineTravel")->isRowHidden(1)&&session.revision()==revision,
            "Lathe import lost XZ mode or committed the draft");
        choose_file(machine->findChild<QPushButton*>("camImportMachine"),library/"Machines/Milling/Three_axis_mill.prtz");
        check(!machine->findChild<QTableWidget*>("camMachineTravel")->isRowHidden(1),"Mill import did not restore Y");
        check(machine->pending_value().maximum_spindle_rpm==12000&&machine->pending_value().postprocessor_id=="generic"&&session.revision()==revision,"Machine library import lost capabilities or committed the setup");
        machine->findChild<QDoubleSpinBox*>("camMaximumFeed")->setValue(2345.125);machine->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(current()==dialog&&dialog->pending_value().cam->machine.maximum_feed_mm_min==2345.125&&session.revision()==revision,"Machine edit committed the parent or lost changes");
        dialog->findChild<QPushButton*>("camEditMachine")->click();flush();machine=dynamic_cast<CamMachineDialog*>(window.properties_dialog_);
        machine->findChild<QDoubleSpinBox*>("camMaximumFeed")->setValue(999);machine->reject();flush();check(current()->pending_value().cam->machine.maximum_feed_mm_min==2345.125,"Machine Cancel leaked into setup");
        QMouseEvent short_click(QEvent::MouseButtonPress,QPointF(20,20),QPointF(view->mapToGlobal(QPoint{20,20})),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);QApplication::sendEvent(view,&short_click);flush();check(current()==dialog&&session.revision()==revision,"Short middle click committed CAM");
        const auto id=dialog->pending_value().scope.id;dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!current()&&session.document().body_history.find(id),"CAM creation failed");
        const auto saved=*session.document().body_history.find(id);check(saved.cam->stock_id==stock&&saved.cam->target_id==target&&saved.cam->fixture_ids==std::vector{fixture},"CAM references not persisted");
        check(saved.cam->machine.maximum_feed_mm_min==2345.125&&document::placement_references_use_whole_origin(saved.cam->work_frame.references),"CAM machine/frame not persisted");
        auto precise=saved;precise.cam->work_frame.references.clear();precise.cam->work_frame.x=.123456789123;
        precise.cam->work_frame.rotation_x=precise.cam->work_frame.absolute_rotation_x=17.123456789;
        precise.cam->machine_work_origin.x=42.123456789;precise.cam->machine.maximum_feed_mm_min=2345.123456789;
        auto* precision_dialog=new CamBodyDialog(precise,[](auto){throw std::runtime_error("Precision probe committed");},&window);
        check(document::cam_intent_key(*precision_dialog->pending_value().cam)==document::cam_intent_key(*precise.cam),"CAM opening rounded authored frame/machine precision");delete precision_dialog;
        window.activate_body(id);flush();
        check(row(id)&&row(id)->parent()->data(0,Qt::UserRole+3)=="part-cam-group","CAM setup outside its Tree folder");
        const auto cam_revision=session.revision();
        window.modeling_mode_button_->click();flush();window.cam_mode_button_->click();flush();
        check(session.document().body_history.active_body_id()==id&&session.revision()==cam_revision,"CAM did not resume without edits");
        check(window.active_cam_body()&&!window.sketch_action_->isEnabled()&&!window.fillet_action_->isEnabled(),"CAM exposed material editing");
        std::map<std::string,kernel::SurfaceStyle> styles;window.apply_cam_surface_styles({}, {}, {}, styles);
        const auto alpha=[&](const std::string& body,int value){const auto& faces=session.calculated_boundaries().back().body_outputs.at(body)->mesh.triangle_references;
            check(!faces.empty(),"No CAM display faces");for(const auto& face:faces){const auto key=std::string("\x1f")+face.owner_id+"\x1f"+face.semantic_key;
                check(styles.contains(key)&&QColor(QString::fromStdString(styles.at(key).color)).alpha()==value,"Incorrect CAM role transparency");}};
        alpha(stock,64);alpha(target,255);alpha(fixture,255);
        check(session.document().appearance.bodies.at(stock).color=="#B9C2CC","CAM transparency changed authored appearance");
        window.activate_body(stock);flush();styles.clear();window.apply_cam_surface_styles({}, {}, {}, styles);check(styles.empty(),"CAM transparency escaped into Modeling");window.activate_body(id);flush();
        const auto baseline=session.revision();window.show_cam_body_properties(id);flush();dialog=current();check(dialog,"Existing CAM did not open");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(session.revision()==baseline,"Unchanged CAM OK created Undo");
        window.show_cam_body_properties(id);flush();dialog=current();
        auto* placement=dialog->findChild<QTableWidget*>("camPlacementReferences");placement->cellWidget(0,4)->findChild<QToolButton*>()->click();flush();check(!dialog->highlighted_reference_entries().empty(),"CAM frame inspection failed");
        click(placement->viewport(),placement->visualItemRect(placement->item(0,1)).center());
        auto* source_origin=row(stock+":origin",{});check(source_origin,"Source Origin missing during CAM edit");QTreeWidgetItem* plane=nullptr;
        for(int n=0;n<source_origin->childCount();++n)if(source_origin->child(n)->data(0,Qt::UserRole+5)=="origin:plane:xz")plane=source_origin->child(n);
        check(plane,"Source plane missing");source_origin->setExpanded(true);tree->scrollToItem(plane);flush();click(tree->viewport(),tree->visualItemRect(plane).center());
        check(dialog->pending_value().cam->work_frame.references.front().owner_id==stock+":origin","CAM individual frame replacement failed");
        choose(0,target);dialog->findChild<QPushButton*>("camEditMachine")->click();flush();machine=dynamic_cast<CamMachineDialog*>(window.properties_dialog_);
        machine->findChild<QLineEdit*>("camMachineName")->setText("Discarded machine");machine->buttons()->button(QDialogButtonBox::Ok)->click();flush();current()->reject();flush();
        check(session.revision()==baseline&&document::cam_intent_key(*session.document().body_history.find(id)->cam)==document::cam_intent_key(*saved.cam),"Parent Cancel leaked source/frame/machine changes");
        window.show_cam_body_properties(id);flush();dialog=current();dialog->findChild<QDoubleSpinBox*>("camMachineOriginX")->setValue(42.125);
        QMouseEvent confirm(QEvent::MouseButtonDblClick,QPointF(20,20),QPointF(view->mapToGlobal(QPoint{20,20})),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);QApplication::sendEvent(view,&confirm);flush();
        check(!current()&&session.document().body_history.find(id)->cam->machine_work_origin.x==42.125,"CAM middle double-click did not confirm");
        window.undo_action_->trigger();flush();check(session.document().body_history.find(id)->cam->machine_work_origin.x==0,"CAM Undo failed");
        window.redo_action_->trigger();flush();check(session.document().body_history.find(id)->cam->machine_work_origin.x==42.125,"CAM Redo failed");
        session.document().save(path,session.calculated_boundaries());std::vector<kernel::BodyResult> cached;const auto reopened=document::PartDocument::load(path,&cached);
        check(document::cam_intent_key(*reopened.body_history.find(id)->cam)==document::cam_intent_key(*session.document().body_history.find(id)->cam),"Native reopen changed CAM definition");
        check(kernel::body_calculation_count.load()==count&&document::serialize_body_result(session.calculated_boundaries().back().body_outputs.at(stock))==material,"CAM setup interaction recalculated or changed CAD geometry");
        window.show_cam_body_properties(id);flush();dialog=current();
        QTemporaryDir temporary;check(temporary.isValid(),"Missing settings directory");
        for (const auto* language : languages) {
            QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);config.setValue("Paths/Localization",locale_directory);config.sync();
            auto settings=ApplicationSettings::load(temporary.path());apply_application_translations(application,settings);flush();
            for(const auto* theme:{"light","dark"}){settings.theme=theme;apply_application_appearance(application,settings);flush();
                check(dialog->windowTitle()==settings.qt_translations.value("CAM setup properties"),"CAM title did not follow language");
                check(dialog->findChild<QTableWidget*>("camBodySources")->item(0,2)->text()==settings.qt_translations.value("Stock"),"CAM roles did not follow language");
                check(dialog->pending_value().name==saved.name,"Translation changed authored setup name");
            }
        }
        apply_application_translations(application,window.application_settings_);apply_application_appearance(application,window.application_settings_);flush();
        check(window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"cam-setup.png"))),"CAM capture failed");dialog->reject();flush();view->fit_all();flush();
        check(view->grabFramebuffer().save(QString::fromStdString(document::path_to_utf8(directory/"cam-stock-transparent.png"))),"CAM stock capture failed");
        // Child editors belong to the parent draft. Cancelling the setup after
        // child OK must discard those edits without a document transaction.
        const auto editor_revision=session.revision();window.show_cam_body_properties(id);flush();dialog=current();
        check(!window.tabs_->isEnabled(),"CAM draft allows its scene to move to another document");
        dialog->findChild<QPushButton*>("camEditTools")->click();flush();
        auto* tools=dynamic_cast<CamToolsDialog*>(window.properties_dialog_);check(tools,"CAM tool editor is not connected");
        tools->findChild<QPushButton*>("camAddTool")->click();flush();
        choose_file(tools->findChild<QPushButton*>("camImportTool"),library/"Tools/Milling/End_mill_10.toolz");
        check(tools->pending_value().size()==2&&tools->pending_value()[1].feed_mm_min==2663&&tools->pending_value()[1].cutting.front().z_mm==-22,"Tool library import lost explicit dimensions or cutting conditions");
        tools->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(session.revision()==editor_revision&&dialog->pending_value().cam->tools.size()==2,"Child tool OK committed the document");
        dialog->reject();flush();check(session.revision()==editor_revision&&session.document().body_history.find(id)->cam->tools.empty(),"Parent Cancel published child tools");
        check(window.tabs_->isEnabled(),"CAM Cancel did not release document tabs");
        window.show_cam_body_properties(id);flush();dialog=current();
        dialog->findChild<QPushButton*>("camEditClampings")->click();flush();auto* clamping=dynamic_cast<CamClampingDialog*>(window.properties_dialog_);
        check(clamping,"Clamping editor is not connected");clamping->findChild<QPushButton*>("camAddClamping")->click();flush();
        const auto sketch_id=test::rectangular_sketch_id(stock_feature);auto* sketch_row=row(sketch_id,"part-sketch");check(sketch_row,"Clamping Sketch is missing in Tree");
        tree->expandAll();tree->scrollToItem(sketch_row);flush();click(tree->viewport(),tree->visualItemRect(sketch_row).center());
        check(!clamping->active_input()&&clamping->pending_value()[0].contact_sketch_id==sketch_id,"Clamping Tree reference did not select contact Sketch");
        clamping->arm(1);flush();click(tree->viewport(),tree->visualItemRect(sketch_row).center());
        check(clamping->pending_value()[0].upper_sketch_id==sketch_id,"Clamping upper reference was not independent");
        auto* clamp_table=clamping->findChild<QTableWidget*>("camClampingReferences");
        check(!clamp_table->cellWidget(0,1)&&!clamp_table->cellWidget(1,1),"Required clamping references expose removal");
        const auto clamp_scene=view->base_mesh_revision();clamp_table->cellWidget(0,5)->findChild<QToolButton*>()->click();flush();
        check(!clamping->active_input()&&!view->transient_edges().empty()&&view->base_mesh_revision()==clamp_scene,"Clamping inspection armed entry or rebuilt base scene");
        const auto before_arrow=view->transient_edges()[view->transient_edges().size()-3].points;
        clamping->findChild<QComboBox*>("camClampingSide0")->setCurrentIndex(1);flush();
        const auto after_arrow=view->transient_edges()[view->transient_edges().size()-3].points;
        check(before_arrow[0]==after_arrow[0]&&before_arrow[1]!=after_arrow[1],"Clamping side did not reverse inspected normal");
        for(const auto& edge:view->transient_edges())check(edge.color=="#00D1FF"&&edge.overlay,"Clamping inspection violates azure wire contract");
        clamping->arm(0);view->fit_all();flush();std::optional<QPointF> clamp_hit;
        for(int y=5;y<view->height()&&!clamp_hit;y+=6)for(int x=5;x<view->width()&&!clamp_hit;x+=6)
            for(const auto& c:view->selection_candidates_at(QPointF(x,y)))if(c.owner_id==sketch_id){clamp_hit=QPointF(x,y);break;}
        check(clamp_hit.has_value(),"Clamping Sketch is not available for View picking");
        QMouseEvent clamp_move(QEvent::MouseMove,*clamp_hit,QPointF(view->mapToGlobal(clamp_hit->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&clamp_move);flush();
        for(std::size_t i=0;i<view->selection_candidates_at(*clamp_hit).size();++i){if(view->offered_candidate()&&view->offered_candidate()->owner_id==sketch_id)break;
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){QMouseEvent e(type,*clamp_hit,QPointF(view->mapToGlobal(clamp_hit->toPoint())),Qt::RightButton,type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();}}
        click(view,clamp_hit->toPoint());flush();
        check(!clamping->active_input()&&clamping->pending_value()[0].contact_sketch_id==sketch_id,"Clamping View click did not confirm the Sketch");
        clamping->end_input();clamping->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(session.revision()==editor_revision&&dialog->pending_value().cam->clampings.size()==1,"Clamping child OK committed the setup");
        dialog->findChild<QPushButton*>("camEditTools")->click();flush();tools=dynamic_cast<CamToolsDialog*>(window.properties_dialog_);
        tools->findChild<QPushButton*>("camAddTool")->click();flush();tools->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        dialog->findChild<QPushButton*>("camEditOperations")->click();flush();auto* operations=dynamic_cast<CamOperationsDialog*>(window.properties_dialog_);check(operations,"CAM operation editor is not connected");
        operations->findChild<QPushButton*>("camAddFacing")->click();flush();operations->findChild<QDoubleSpinBox*>("camFacingStepOver")->setValue(4);
        operations->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(session.revision()==editor_revision,"Child operation OK committed the document");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(session.revision()==editor_revision+1,"CAM draft did not commit exactly once");
        const auto calculation_revision=session.revision();window.calculate_cam_body();flush();QElapsedTimer wait;wait.start();
        while(dynamic_cast<CamCalculationDialog*>(window.properties_dialog_)&&wait.elapsed()<60000){flush();QThread::msleep(5);}
        auto* nc=dynamic_cast<CamNcDialog*>(window.properties_dialog_);check(nc,"CAM calculation did not open its generic NC inspector");
        check(!window.tabs_->isEnabled(),"NC inspector allows an overlay in another document");
        // The rectangular fixtures are symmetric around Z=0: stock [-3,3],
        // target [-2,2]. Facing removes the upper 20*10*1 layer only; the lower
        // allowance intentionally remains for a second, turned-over setup.
        const auto calculated=session.document().body_history.find(id)->cam->calculated;
        if(calculated)std::cout<<"GUI CAM removed="<<calculated->removed_mm3<<" mm3; collisions="<<calculated->collisions.size()<<'\n';
        check(calculated&&calculated->collisions.empty()&&std::abs(calculated->removed_mm3-200)<1e-3,"CAM GUI calculated incorrect remaining stock or collisions");
        check(calculated->contacts.size()==1&&std::abs(calculated->contacts[0].remaining_mm2-200)<1e-6,"GUI clamping contact report differs from exact geometry");
        check(session.revision()==calculation_revision+1,"CAM calculation did not publish exactly one transaction");
        const auto inspection_revision=session.revision();const auto nc_count=kernel::body_calculation_count.load();
        // A rerun must exercise export without waiting on an overwrite prompt
        // for an artifact left by a previous verification process.
        QTemporaryDir output_directory;
        check(output_directory.isValid(),"Missing CAM output verification directory");
        const auto output_path=std::filesystem::u8path(output_directory.path().toStdString());
        const auto exported=output_path/"verified-program.nc.txt";
        choose_file(nc->findChild<QPushButton*>("camNcExport"),exported);QFile nc_file(QString::fromStdString(document::path_to_utf8(exported)));
        check(nc_file.open(QIODevice::ReadOnly)&&nc_file.readAll().toStdString()==nc->program_text(),"Generic NC export differs from the calculated program");nc_file.close();
        nc->findChild<QPushButton*>("camNcNext")->click();nc->findChild<QSlider*>("camNcFraction")->setValue(700);nc->findChild<QCheckBox*>("camNcRemaining")->setChecked(true);flush();
        auto* play=nc->findChild<QToolButton*>("camNcPlayButton");
        auto* pause=nc->findChild<QToolButton*>("camNcPauseButton");
        auto* stop=nc->findChild<QToolButton*>("camNcStopButton");
        auto* speed=nc->findChild<QComboBox*>("camNcSpeed");
        auto* timeline=nc->findChild<QSlider*>("camNcTimeline");
        auto* fraction=nc->findChild<QSlider*>("camNcFraction");
        auto* lines=nc->findChild<QListWidget*>("camNcLines");
        check(play&&pause&&stop&&speed&&timeline&&fraction&&lines&&play->isEnabled(),"Missing NC transport");
        const auto& moves=nc->program().motions;
        check(moves.size()>1&&fraction->value()==700,"NC stepping lost the selected move");
        const auto current_block=[&]{return lines->currentItem()->data(Qt::UserRole).toString().toStdString();};
        stop->click();
        check(current_block()==moves.front().block_id&&timeline->value()==0&&fraction->value()==0,"NC stop did not rewind");
        play->click();wait.restart();
        while(timeline->value()==0&&wait.elapsed()<3000){flush();QThread::msleep(5);}
        pause->click();const auto paused=timeline->value();
        check(paused>0&&paused<1000&&play->isEnabled(),"NC clock did not advance");
        QThread::msleep(55);flush();
        check(timeline->value()==paused,"Paused NC clock moved");
        double full=0.;
        for(const auto& move:moves)full+=60.*cam::length_mm(move)/move.feed_mm_min;
        timeline->setValue(1000);
        check(current_block()==moves.back().block_id&&fraction->value()==1000,"NC timeline missed the last endpoint");
        timeline->setValue(650);
        double t=full*.65;
        for(const auto& move:moves) {
            const double seconds=60.*cam::length_mm(move)/move.feed_mm_min;
            if(t<seconds) {
                check(current_block()==move.block_id&&std::abs(fraction->value()-1000*t/seconds)<=.51,
                    "Global NC seek ignored the individual feeds");
                break;
            }
            t-=seconds;
        }
        play->click();speed->setCurrentIndex(speed->findData(50.));wait.restart();
        while(pause->isEnabled()&&wait.elapsed()<10000){flush();QThread::msleep(5);}
        check(play->isEnabled()&&timeline->value()==1000&&fraction->value()==1000&&
            current_block()==moves.back().block_id,"NC playback did not reach the exact final move");
        play->click();
        check(timeline->value()==0&&pause->isEnabled(),"NC restart did not rewind");
        fraction->setValue(700);flush();
        check(play->isEnabled()&&fraction->value()==700,"Manual NC positioning did not pause playback");
        auto* summary = nc->findChild<QListWidget*>("camNcCollisions");
        check(summary && summary->count() > 0, "Missing clamping contact summary");
        const auto block_before_contact = current_block();
        const int time_before_contact = timeline->value();
        summary->setCurrentRow(summary->count() - 1);
        flush();
        check(current_block() == block_before_contact && fraction->isEnabled() &&
                fraction->value() == 700 && timeline->value() == time_before_contact,
            "Clamping contact summary moved NC playback away from the inspected motion");
        check(session.revision()==inspection_revision&&kernel::body_calculation_count.load()==nc_count,
            "NC playback recalculated geometry or modified the document");
        check(window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"cam-nc-program.png"))),"CAM NC capture failed");nc->reject();flush();
        window.calculate_cam_body();flush();check(dynamic_cast<CamNcDialog*>(window.properties_dialog_)&&session.revision()==inspection_revision,"Current CAM recalculated or made an Undo transaction");window.properties_dialog_->reject();flush();
        const auto cancellation_input=workspace::prepare_cam_calculation(window.workspace_,doc.document_id,id);bool cancellation_published=false;
        auto* cancelling=new CamCalculationDialog(cancellation_input,[&](auto){cancellation_published=true;},&window);
        window.properties_dialog_=cancelling;QObject::connect(cancelling,&QDialog::finished,&window,[&]{window.properties_dialog_=nullptr;});cancelling->show();cancelling->reject();wait.restart();
        while(window.properties_dialog_&&wait.elapsed()<60000){flush();QThread::msleep(5);}
        check(!window.properties_dialog_&&!cancellation_published&&session.revision()==inspection_revision,"Cancelled CAM calculation published or did not close");
        check(kernel::body_calculation_count.load()==count,"CAM calculation regenerated source CAD geometry");
        {
            QTemporaryDir config;
            for (const auto* language : languages) {
                QSettings ini(config.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",language);ini.setValue("Paths/Localization",locale_directory);ini.sync();
                auto settings=ApplicationSettings::load(config.path());apply_application_translations(application,settings);
                GlobalSettingsDialog global(settings,&window);global.show();flush();
                for(const auto* key:{"CamTools","CamMachines","CamFixtures"}) {
                    auto* field=global.findChild<QLineEdit*>(QString("globalPath")+key);
                    check(field&&field->text()==settings.configured_paths.value(key),"CAM library path field missing or changed");
                }
                bool translated=false;
                for(auto* label:global.findChildren<QLabel*>())if(label->text()==settings.qt_translations.value("CAM tool library"))translated=true;
                check(translated,"CAM library field was not translated");
                global.findChild<QLineEdit*>("globalPathCamTools")->setText("custom-tools");
                global.buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(global.settings().configured_paths.value("CamTools")=="custom-tools","CAM library path edit was lost");
                auto definition=*session.document().body_history.find(id)->cam;
                auto* translated_tools=new CamToolsDialog(definition,[](auto){},&window);translated_tools->show();flush();
                check(translated_tools->findChild<QPushButton*>("camAddTool")->text()==settings.qt_translations.value("Add tool"),"Tool editor text did not follow language");translated_tools->reject();flush();
                auto* translated_operations=new CamOperationsDialog(definition,[](auto){},&window);translated_operations->show();flush();
                check(translated_operations->findChild<QPushButton*>("camAddFacing")->text()==settings.qt_translations.value("Add facing"),"Operation editor text did not follow language");
                check(translated_operations->findChild<QPushButton*>("camAddPocket")->text()==settings.qt_translations.value("Add pocket"),"Pocket action did not follow language");
                translated_operations->findChild<QPushButton*>("camAddContour")->click();flush();
                check(translated_operations->findChild<QComboBox*>("camContourSide")->itemText(1)==settings.qt_translations.value("Outside"),"Contour side did not follow language");
                check(translated_operations->findChild<QCheckBox*>("camProfileClockwise")->text()==settings.qt_translations.value("Clockwise tool path"),"Profile direction did not follow language");translated_operations->reject();flush();
                auto* translated_clamping=new CamClampingDialog(definition,{{sketch_id,"Authored contact"}},[](auto){},&window);translated_clamping->show();flush();
                check(translated_clamping->findChild<QComboBox*>("camClampingSide0")->itemText(0)==settings.qt_translations.value("Positive normal"),"Clamping side text did not follow language");
                check(translated_clamping->pending_value()==definition.clampings,"Language changed authored clamping data");translated_clamping->reject();flush();
                auto reported=std::make_shared<document::CamCalculated>(*calculated);
                const auto compiled=cam::compile(reported->program,reported->machine,reported->tools,reported->machine_work_origin);const auto& motion=compiled.motions.front();
                const auto& last = compiled.motions.back();
                reported->collisions.push_back({cam::CollisionKind::TargetGouge, last.block_id, last.tool_id, {}, 1.});
                reported->warnings.push_back({cam::ClampingWarningKind::ContactLoss,motion.operation_id,motion.block_id,motion.tool_id,definition.clampings.front().id,0,10,190});
                auto* translated_nc=new CamNcDialog(reported,[](auto,bool){},&window);translated_nc->show();flush();
                check(translated_nc->findChild<QPushButton*>("camNcNext")->text()==settings.qt_translations.value("Next motion"),"NC inspector text did not follow language");
                check(translated_nc->findChild<QToolButton*>("camNcPlayButton")->text()==settings.qt_translations.value("Start playback")&&
                    translated_nc->findChild<QToolButton*>("camNcPauseButton")->text()==settings.qt_translations.value("Pause playback")&&
                    translated_nc->findChild<QToolButton*>("camNcStopButton")->text()==settings.qt_translations.value("Stop playback"),
                    "NC transport text did not follow language");
                auto* reports = translated_nc->findChild<QListWidget*>("camNcCollisions");
                auto* program_lines = translated_nc->findChild<QListWidget*>("camNcLines");
                const auto check_report = [&](int row, const std::string& block_id) {
                    reports->setCurrentRow(row);
                    flush();
                    const auto* selected = program_lines->currentItem();
                    check(selected && selected->data(Qt::UserRole).toString().toStdString() == block_id,
                        "Report selected the wrong NC block");
                    const auto prefix = settings.qt_translations.value("Line %1: %2 — %3")
                        .arg(program_lines->currentRow() + 1).section("%2", 0, 0);
                    check(!prefix.isEmpty() && reports->item(row)->text().startsWith(prefix),
                        "Report line number differs from its NC jump target");
                };
                check_report(0, last.block_id);
                check_report(static_cast<int>(reported->collisions.size() + reported->warnings.size() - 1), motion.block_id);
                reports->setCurrentRow(reports->count() - 1);
                flush();
                check(program_lines->currentItem()->data(Qt::UserRole).toString().toStdString()==motion.block_id,
                    "Selecting the clamping summary lost the warning's NC block");
                translated_nc->reject();flush();
            }
            apply_application_translations(application,window.application_settings_);
        }
        // Exercise native profile selection through actual Tree and View mouse
        // events. Child edits remain private until the setup's own OK.
        const auto profile_revision=session.revision();window.show_cam_body_properties(id);flush();dialog=current();
        dialog->findChild<QPushButton*>("camEditTools")->click();flush();tools=dynamic_cast<CamToolsDialog*>(window.properties_dialog_);
        for(const auto* field:{"camCuttingRadius0","camCuttingRadius1","camShankRadius0","camShankRadius1"})tools->findChild<QDoubleSpinBox*>(field)->setValue(1);
        tools->buttons()->button(QDialogButtonBox::Ok)->click();flush();dialog->findChild<QPushButton*>("camEditOperations")->click();flush();
        operations=dynamic_cast<CamOperationsDialog*>(window.properties_dialog_);check(operations,"Profile operation editor did not open");
        click(operations->findChild<QPushButton*>("camAddPocket"),operations->findChild<QPushButton*>("camAddPocket")->rect().center());
        auto* profile_row=row(machining_sketch.id,"part-sketch");check(profile_row,"Machining profile missing from Tree");tree->expandAll();tree->scrollToItem(profile_row);flush();
        click(tree->viewport(),tree->visualItemRect(profile_row).center());
        check(!operations->active_input()&&std::get<cam::ProfileMilling>(operations->pending_value().back()).sketch_id==machining_sketch.id,"Profile Tree click failed");
        auto* profile_refs=operations->findChild<QTableWidget*>("camProfileReference");const auto profile_scene=view->base_mesh_revision();
        profile_refs->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();
        check(!operations->active_input()&&!view->transient_edges().empty()&&view->base_mesh_revision()==profile_scene,"Profile inspection changed the base scene or armed selection");
        for(const auto& edge:view->transient_edges())check(edge.color=="#00D1FF"&&edge.overlay,"Profile inspection did not use exact azure wire");
        operations->arm_profile();flush();view->fit_all();flush();std::optional<QPointF> profile_hit;
        for(int y=5;y<view->height()&&!profile_hit;y+=4)for(int x=5;x<view->width()&&!profile_hit;x+=4)
            for(const auto& c:view->selection_candidates_at(QPointF(x,y)))if(c.owner_id==machining_sketch.id){profile_hit=QPointF(x,y);break;}
        check(profile_hit.has_value(),"Machining Sketch unavailable in View");
        QMouseEvent profile_move(QEvent::MouseMove,*profile_hit,QPointF(view->mapToGlobal(profile_hit->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&profile_move);flush();
        for(std::size_t i=0;i<view->selection_candidates_at(*profile_hit).size();++i){if(view->offered_candidate()&&view->offered_candidate()->owner_id==machining_sketch.id)break;
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){QMouseEvent e(type,*profile_hit,QPointF(view->mapToGlobal(profile_hit->toPoint())),Qt::RightButton,type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();}}
        click(view,profile_hit->toPoint());check(!operations->active_input(),"Profile View replacement failed");
        operations->findChild<QDoubleSpinBox*>("camProfileTop")->setValue(3);operations->findChild<QDoubleSpinBox*>("camProfileBottom")->setValue(2);
        const auto profile_draft=operations->pending_value();
        for(const auto* theme:{"light","dark","light"}){
            auto settings=window.application_settings_;settings.theme=theme;apply_application_appearance(application,settings);flush();
            check(operations->pending_value()==profile_draft&&session.revision()==profile_revision&&kernel::body_calculation_count.load()==count,"Profile theme change altered machining inputs");
            check(!operations->findChild<QCheckBox*>("camProfileClockwise")->visibleRegion().isEmpty(),"Profile editor did not grow to show its machining fields");
            check(operations->grab().save(QString::fromStdString(document::path_to_utf8(directory/(std::string("cam-profile-editor-")+theme+".png")))),"Profile editor capture failed");
        }
        apply_application_appearance(application,window.application_settings_);flush();
        operations->findChild<QTableWidget*>("camOperations")->cellWidget(0,2)->findChild<QAbstractButton*>()->click();flush();
        check(operations->pending_value().size()==1&&std::holds_alternative<cam::ProfileMilling>(operations->pending_value().front()),"Profile draft did not retain its operation");
        operations->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(session.revision()==profile_revision,"Profile child OK committed setup");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(session.revision()==profile_revision+1,"Profile setup did not commit once");
        window.calculate_cam_body();flush();wait.restart();while(dynamic_cast<CamCalculationDialog*>(window.properties_dialog_)&&wait.elapsed()<60000){flush();QThread::msleep(5);}
        nc=dynamic_cast<CamNcDialog*>(window.properties_dialog_);check(nc,"Profile calculation did not open NC inspector");
        const auto profile_result=session.document().body_history.find(id)->cam->calculated;
        check(profile_result&&profile_result->collisions.empty()&&std::abs(profile_result->removed_mm3-9*std::numbers::pi)<1e-6,"GUI profile pocket removed wrong volume");
        const auto profile_inspection=session.revision();nc->findChild<QPushButton*>("camNcNext")->click();nc->findChild<QSlider*>("camNcFraction")->setValue(700);flush();
        check(session.revision()==profile_inspection&&kernel::body_calculation_count.load()==count,"Profile NC inspection changed design geometry");
        check(window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"cam-profile-pocket.png"))),"Profile pocket capture failed");nc->reject();flush();
        // Use the actual GUI document factory and normal ownership/commands.
        // A .toolz file changes library selection, not the Part editing model.
        for(const auto* unit:{"mm","in"}) {
            window.working_directory_=output_path;window.application_settings_.units["Length"]=unit;
            const auto error=window.create_document("tool",QString("tool-template-")+unit);
            if(!error.isEmpty())std::cerr<<"Tool template creation: "<<error.toStdString()<<'\n';
            check(error.isEmpty(),"GUI tool template creation failed");flush();
            const auto tool_id=window.workspace_.active_document_id();
            auto& tool_session=window.workspace_.open_part(tool_id)->session;
            const auto& tool=tool_session.document();
            const auto cutting=tool.user_parameters.at("cam_cutting_body"),shank=tool.user_parameters.at("cam_shank_body");
            check(tool.document_units.at("Length")==unit&&tool.body_history.bodies().size()==2,"GUI tool template lost units/Bodies");
            check(tool.body_history.active_body_id()==cutting&&window.sketch_action_->isEnabled(),"GUI tool did not activate an editable cutting Body");
            window.activate_body({});flush();
            const auto root_revision=tool_session.revision();
            const auto root_create=window.command_host_->execute({{"command","sketch.create"},{"arguments",{{"name","Rejected root Sketch"},{"plane","XY"}}}});
            check(!root_create.ok&&tool_session.revision()==root_revision,"Tool allowed root-level Sketch creation");
            check(std::ranges::none_of(window.findChildren<QToolButton*>(),[&](auto* button){return button->defaultAction()==window.sketch_action_;}),"Tool root panel exposes the Sketch command");
            window.activate_body(shank);flush();check(window.sketch_action_->isEnabled(),"Tool shank did not expose ordinary Modeling commands");
            const auto result=window.command_host_->execute({{"command","sketch.create"},{"arguments",{{"name","Tool test profile"},{"plane","XY"}}}});
            check(result.ok,"Ordinary Sketch creation failed in tool shank");
            if(window.command_host_->change())window.apply_console_change(*window.command_host_->change());flush();
            check(tool_session.document().sketches.size()==1,"Tool Sketch was not retained");
            check(tool_session.document().body_owner_for_object(tool_session.document().sketches.front().owner_container_id)->scope.id==shank,"Tool Sketch escaped its owning Body");
            {
                const QScopedValueRollback capture_error(window.console_executing_,true);
                window.console_operation_error_.clear();window.save_active_document();
                if(!window.console_operation_error_.isEmpty())throw std::runtime_error(window.console_operation_error_.toStdString());
            }
            flush();
            check(std::filesystem::exists(output_path/(std::string("tool-template-")+unit+".toolz")),"GUI tool save failed");
            const auto reopened=document::PartDocument::load(output_path/(std::string("tool-template-")+unit+".toolz"));
            check(reopened.sketches.size()==1&&reopened.body_history.active_body_id()==shank,"Tool save/reopen lost Sketch or active Body");
            check(!std::filesystem::exists(output_path/(std::string("tool-template-")+unit+".prtz")),"Tool save silently changed the extension");
        }
        {
            const auto tool_path=library / "Tools/Milling/End_mill_10.toolz";
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(tool_path))),"Factory tool did not open in the GUI");flush();
            window.viewer_->fit_all();flush();
            check(window.viewer_->grabFramebuffer().save(QString::fromStdString(document::path_to_utf8(directory/"cam-library-tool.png"))),"Tool framebuffer capture failed");
        }
        std::cout<<"CAM setup and tool template UI: "<<checks<<" checks passed; zero CAD calculations during setup editing\n";return 0;
    }catch(const std::exception& e){std::cerr<<"CAM setup UI after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
}
} // namespace zima::app
