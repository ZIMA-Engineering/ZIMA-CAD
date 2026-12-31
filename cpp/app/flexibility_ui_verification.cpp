#include "assembly_workspace_window.hpp"
#include <QQuaternion>
#include "console_ui_verification.hpp"
#include "application_settings.hpp"
#include "flexibility_definition_dialog.hpp"
#include "flexibility_motion_controller.hpp"
#include "mechanism_definition_dialog.hpp"
#include "mechanism_motion_controller.hpp"
#include "sketch_properties_dialog.hpp"
#include "document_tools_dialogs.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include "../tests/sweep_test_support.hpp"
#include <zima/document/body_flexibility.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/shading.hpp>
#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QDir>
#include <QTableWidget>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QToolButton>
#include <QComboBox>
#include <QCheckBox>
#include <QMenu>
#include <QTimer>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QAction>
#include <QElapsedTimer>
#include <QLabel>
#include <QScrollArea>
#include <QThread>
#include <iostream>
#include <fstream>
#include <numbers>

namespace zima::app {
int verify_flexibility_ui(QApplication& application,AssemblyWorkspaceWindow&,const std::filesystem::path& directory) {
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto original=ApplicationSettings::load(QDir::currentPath());
    const auto restore=qScopeGuard([&]{apply_application_translations(application,original);apply_application_appearance(application,original);});
    try {
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HOSE_ONLY")) {
            for(const auto* lang:{"cs","en","de","fr","ru","it","pl","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
                QTemporaryDir base;
                QSettings ini(base.filePath("config.ini"),QSettings::IniFormat);ini.setValue("Application/Language",lang);
                ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                const auto settings=ApplicationSettings::load(base.path());apply_application_translations(application,settings);
                AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()),base.path());
                window.resize(1440,970);window.show();flush();
                auto part=document::PartDocument::create_default();
                const auto body=part.body_history.create_body("Hose");
                auto sweep=test_support::sweep_fixture(document::FeatureKind::Sweep3D);
                part.history.push_back(sweep);part.insert_history_entry(document::PartHistoryKind::Feature,sweep.id);
                part.resolve_constructions();
                kernel::OcctKernel engine;
                const auto file=directory/("hose-"+std::string(lang)+".prtz");
                part.save(file,engine.evaluate_history(part.kernel_operations()));
                check(window.open_document_path(QString::fromStdWString(file.wstring())),"Hose GUI open");flush();
                auto& session=window.workspace_.open_part(part.document_id)->session;
                const auto calc=kernel::body_calculation_count.load();
                window.show_flexibility_properties(body);flush();
                auto* editor=dynamic_cast<FlexibilityDefinitionDialog*>(window.properties_dialog_);
                check(editor,"Hose GUI editor");
                auto* kind=editor->findChild<QComboBox*>("flexibilityKind");
                kind->setCurrentIndex(3);flush();
                check(kind->currentText()==settings.qt_translations.value("Hose or cable"),"Hose label");
                check(!editor->findChild<QTableWidget*>("flexibilityAttachments")->isVisible(),"Spring attachments visible");
                const auto& faces=window.viewer_->mesh().triangle_references;
                check(!faces.empty(),"Missing hose face");
                viewer::ViewerCandidate pick;pick.kind=viewer::CandidateKind::Face;
                pick.owner_id=faces[0].owner_id;pick.semantic_key=faces[0].semantic_key;
                editor->set_reference(pick);flush();
                check(editor->pending.regions.size()==1&&!editor->pending.regions[0].face&&
                      editor->pending.regions[0].feature_id==sweep.id,"Sweep face did not bind hose");
                editor->findChild<QDoubleSpinBox*>("hoseRadius")->setValue(4);
                editor->findChild<QDoubleSpinBox*>("hoseBias")->setValue(.6);flush();
                auto* test=editor->findChild<QPushButton*>("tryFlexibilityButton");
                test->click();flush();
                check(test->isChecked()&&session.document().flexibility.empty(),"Hose trial committed or rejected");
                auto* view=window.viewer_;
                auto* controller=FlexibilityMotionController::find(&window);
                check(controller&&controller->active(),"No hose control");
                view->set_camera_frame({0,60,10},{0,-1,0},{1,0,0},viewer::ProjectionMode::Orthographic,32,45);
                flush();view->grabFramebuffer();
                const auto grip=view->motion_control_handle_position();
                check(grip.has_value(),"Invisible hose grip");
                const auto original_vertices=view->mesh().vertices;
                const auto mouse=[&](QEvent::Type type,double dx) {
                    const QPointF p=*grip+QPointF(dx,0);
                    QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),
                        type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                        type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);flush();
                };
                mouse(QEvent::MouseButtonPress,0);
                mouse(QEvent::MouseMove,-32);
                check(controller->coordinate()<0&&view->mesh().vertices!=original_vertices,"No hose drag");
                const double previous=controller->coordinate();
                mouse(QEvent::MouseMove,-50);
                check(controller->coordinate()<previous,"Repeated drag failed");
                mouse(QEvent::MouseMove,32);
                check(controller->coordinate()==0&&view->mesh().vertices==original_vertices,"Taut hose moved past grip");
                check(window.state_->text()==settings.qt_translations.value("The hose or cable is taut. Further extension is blocked."),
                      "Hose stop feedback");
                mouse(QEvent::MouseButtonRelease,32);
                test->click();flush();
                if(auto output=qEnvironmentVariable("ZIMA_HOSE_CAPTURES");!output.isEmpty())editor->grab().save(output+"/hose-"+lang+".png");
                editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!window.properties_dialog_&&session.document().flexibility.size()==1,"Hose GUI OK");
                const auto def=session.document().flexibility[0];const auto rev=session.revision();
                check(def.minimum_bend_radius==4&&std::abs(def.bow_bias-.6)<1e-8,"GUI lost hose settings");
                for(bool cancel:{true,false}) {
                    window.show_flexibility_properties(def.id);flush();
                    auto* edit=dynamic_cast<FlexibilityDefinitionDialog*>(window.properties_dialog_);
                    if(cancel)edit->findChild<QDoubleSpinBox*>("hoseRadius")->setValue(2);
                    edit->buttons()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();flush();
                    check(!window.properties_dialog_&&session.revision()==rev,"Hose Cancel/unchanged OK");
                }
                check(session.undo()&&session.document().flexibility.empty()&&session.redo()&&
                      session.document().flexibility.front()==def&&kernel::body_calculation_count.load()==calc,"Hose GUI Undo/Redo");
                session.mark_saved();
#include "hose_ends_ui_verification.inc"
                window.close();flush();std::cout<<"Hose GUI passed "<<lang<<std::endl;
            }
            return 0;
        }
        if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_LEAF_AXLE");!file.isEmpty()) {
#include "leaf_axle_ui_verification.inc"
            return 0;
        }
        if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_FLEXIBILITY_FILE");!file.isEmpty()) {
            QTemporaryDir settings_dir;AssemblyWorkspaceWindow window(settings_dir.path());window.resize(1366,900);window.show();flush();
            check(window.grab().save(QString::fromStdWString((directory/"startup-nine.png").wstring())),"Startup capture failed");
            check(window.open_document_path(file),"Cannot open saved spring");flush();
            auto& session=window.workspace_.open_part(window.workspace_.active_document_id())->session;
            const auto before=session.document().serialized();const auto calculations=kernel::body_calculation_count.load();
            check(!session.document().flexibility.empty(),"Saved spring has no definition");
            window.show_flexibility_preview(session.document().flexibility.front().id);flush();
            auto* controller=FlexibilityMotionController::find(&window);
            std::cerr<<"Saved spring preview: "<<window.state_->text().toStdString()<<std::endl;
            const bool preview_active=controller&&controller->active();
            check(preview_active,"Saved spring preview failed");
            if(preview_active) {
                auto* view=window.viewer_;document::PreparedBodyFlexibility oracle(session,session.document().flexibility.front());
                const auto frame=oracle.definition().frame;const auto length=oracle.definition().length;
                const bool coil=oracle.definition().kind==mechanisms::FlexibilityKind::HelicalSpring;
                const bool leaf=oracle.definition().kind==mechanisms::FlexibilityKind::LeafSpring;
                const double stop=oracle.definition().upper.value_or(0)>0?*oracle.definition().upper:*oracle.definition().lower;
                const auto axis=frame.direction({1,0,0});
                const auto nominal=oracle.mesh().vertices;
                const auto endpoint=oracle.moving_attachment().translation;
                view->set_camera_frame(frame.point({length/2,0,length*3}),frame.direction({0,0,-1}),frame.direction({0,1,0}),viewer::ProjectionMode::Orthographic,length*1.6,45);
                view->fit_points(nominal);flush();view->grabFramebuffer();
                const auto source=view->mesh().vertices;const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons held){QMouseEvent e(type,p,view->mapToGlobal(p.toPoint()),button,held,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
                const auto spiral_position=[&](double degrees) {
                    const double a=degrees*std::numbers::pi/180.;const auto p=frame.point({length*std::cos(a),length*std::sin(a),0});
                    const auto base=view->ray_at({0,0})->first,right=view->ray_at({100,0})->first,down=view->ray_at({0,100})->first;
                    const auto component=[&](kernel::Vec3 q) {
                        const kernel::Vec3 d{q.x-base.x,q.y-base.y,q.z-base.z};
                        return 100*((p.x-base.x)*d.x+(p.y-base.y)*d.y+(p.z-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                    };return QPointF(component(right),component(down));
                };
                std::vector<double> timings;
                for(int trial=0;trial<3;++trial) {
                    check(view->motion_control_handle_position().has_value(),"Saved spring grip is invisible");const auto p=*view->motion_control_handle_position();
                    const double pixels_per_mm=leaf?100/std::abs(frame.inverse_point(view->ray_at({0,100})->first).y-
                        frame.inverse_point(view->ray_at({0,0})->first).y):0;
                    mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
                    for(int step=1;step<=12;++step){
                        const auto previous=controller->coordinate();QElapsedTimer timer;timer.start();
                        const double distance=16+step*3; // First sample passes the normal mouse drag threshold.
                        const double sign=stop>0?1.:-1.;
                        const auto next=coil?p+QPointF(sign*distance,0):leaf?p+QPointF(0,-sign*(4+step*1.5)*pixels_per_mm):
                            spiral_position(sign*step*2.);
                        mouse(QEvent::MouseMove,next,Qt::NoButton,Qt::LeftButton);
                        view->grabFramebuffer();timings.push_back(timer.nsecsElapsed()/1e6);
                        if(std::abs(controller->coordinate()-previous)<=1e-8)
                            std::cerr<<"Unchanged sample trial="<<trial<<" step="<<step<<" px/mm="<<pixels_per_mm<<" coordinate="<<previous<<'\n';
                        check(std::abs(controller->coordinate()-previous)>1e-8,"Spring timing sampled an unchanged/clamped frame");
                    }
                    mouse(QEvent::MouseMove,coil?p+QPointF((stop>0?1:-1)*960,0):leaf?p+QPointF(0,stop>0?-960:960):spiral_position(stop+(stop>0?5:-5)),Qt::NoButton,Qt::LeftButton);view->grabFramebuffer();
                    check(std::abs(controller->coordinate()-stop)<1e-8&&view->mesh().vertices!=source,"Saved spring did not reach its authored stop");
                    check(oracle.move_to(stop).valid&&std::equal(oracle.mesh().vertices.begin(),oracle.mesh().vertices.end(),view->mesh().vertices.end()-oracle.mesh().vertices.size()),"Saved spring display differs from native motion");
                    const auto first=view->mesh().vertices.size()-nominal.size();
                    if(coil)for(std::size_t i=0;i<nominal.size();++i) {
                        const auto a=nominal[i],b=view->mesh().vertices[first+i];
                        const auto x=frame.inverse_point(a),y=frame.inverse_point(b);
                        check(std::hypot(y.y-x.y,y.z-x.z)<1e-8,"Saved spring drag left the authored axial direction");
                    }
                    const auto moved_endpoint=oracle.moving_attachment().translation;
                    if(coil)check(std::hypot(moved_endpoint.x-endpoint.x-axis.x*stop,moved_endpoint.y-endpoint.y-axis.y*stop,moved_endpoint.z-endpoint.z-axis.z*stop)<1e-8,
                        "Saved spring endpoint grip did not move along the authored axis");
                    if(trial==2) {
                        view->set_standard_view(viewer::StandardView::Isometric);view->fit_points(view->mesh().vertices);flush();
                        check(window.grab().save(QString::fromStdWString((directory/"saved-spring-extended.png").wstring())),"Spring extension capture failed");
                    }
                    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
                    mouse(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
                    check(controller->coordinate()==0&&view->mesh().vertices==source,"Saved spring Escape did not restore coordinates exactly");
                }
                check(view->property("gpuMeshUploadCount").toULongLong()==uploads,"Saved spring gesture rebuilt the whole material scene");
                std::ranges::sort(timings);std::cout<<"Saved spring drag/readback p50_ms="<<timings[timings.size()/2]<<" max_ms="<<timings.back()<<std::endl;
            }
            check(window.grab().save(QString::fromStdWString((directory/"saved-spring-preview.png").wstring())),"Spring preview capture failed");
            controller->retire();flush();
            if(session.document().flexibility.front().kind==mechanisms::FlexibilityKind::SpiralSpring) {
                const auto revision=session.revision();
                const auto feature=session.document().history.front().id,definition=session.document().flexibility.front().id;
                for(const auto* language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
                    QSettings ini(settings_dir.filePath("config.ini"),QSettings::IniFormat);
                    ini.setValue("Application/Language",language);
                    ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                    const auto settings=ApplicationSettings::load(settings_dir.path());
                    apply_application_translations(application,settings);
                    window.show_helical_sweep_properties(feature);flush();
                    auto* editor=window.properties_dialog_;
                    check(editor&&editor->objectName()=="helicalSweepDialog","Saved spiral properties did not open");
                    auto* type=editor->findChild<QComboBox*>("helicalPathType");
                    check(type&&type->currentIndex()==1&&type->currentText()==settings.qt_translations.value("Flat spiral")&&
                        !editor->findChild<QPushButton*>("helicalSketch1")->isVisible()&&
                        editor->findChild<QPushButton*>("helicalSketch2")->isVisible()&&
                        editor->findChild<QDoubleSpinBox*>("helicalTurns")->value()==4.25,"Saved spiral inputs or translation changed");
                    if(std::string_view(language)=="cs")
                        check(window.grab().save(QString::fromStdWString((directory/"flat-spiral-properties.png").wstring())),"Spiral capture failed");
                    editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!window.properties_dialog_&&session.revision()==revision&&session.document().serialized()==before&&
                        kernel::body_calculation_count.load()==calculations,"Unchanged spiral Properties calculated or committed");
                    window.show_flexibility_properties(definition);flush();
                    auto* properties=window.properties_dialog_;
                    check(properties&&properties->findChild<QComboBox*>("flexibilityKind")->currentText()==settings.qt_translations.value("Flat spiral")&&
                        properties->findChild<QTableWidget*>("flexibilityAttachments")->rowCount()==2,"Missing spiral flexibility controls");
                    properties->reject();flush();
                }
                apply_application_translations(application,original);
            }
            if(file.contains("SPRING-COMPRESSION-FLAT")) {
                const auto definition=session.document().flexibility.front();auto* view=window.viewer_;
                const auto camera=view->camera_state();const auto anchor=view->camera_viewport_anchor();
                for(std::size_t region=0;region<definition.regions.size();++region) {
                    window.show_flexibility_properties(definition.id);flush();
                    auto* dialog=dynamic_cast<FlexibilityDefinitionDialog*>(window.properties_dialog_);
                    check(dialog,"Trimmed spring properties did not open");
                    auto* table=dialog->findChild<QTableWidget*>("flexibilityRegions");
                    table->scrollToItem(table->item(int(region),2));flush();
                    const auto field=table->visualItemRect(table->item(int(region),2)).center();
                    const auto click=[&](QWidget* widget,QPointF p) {
                        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,p,widget->mapToGlobal(p.toPoint()),Qt::LeftButton,
                                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(widget,&event);flush();
                        }
                    };
                    click(table->viewport(),field);
                    bool selected=false;
                    for(const auto direction:{kernel::Vec3{1,1,1},kernel::Vec3{0,0,1},kernel::Vec3{0,0,-1}}) {
                        view->set_projection_mode(viewer::ProjectionMode::Orthographic);view->set_view_direction(direction,0,false,0);
                        view->fit_points(view->mesh().vertices);flush();
                        const auto base=view->ray_at({0,0})->first,right=view->ray_at({100,0})->first,down=view->ray_at({0,100})->first;
                        const auto project=[&](kernel::Vec3 p) {
                            const auto component=[&](kernel::Vec3 q) {
                                const kernel::Vec3 d{q.x-base.x,q.y-base.y,q.z-base.z};
                                return 100*((p.x-base.x)*d.x+(p.y-base.y)*d.y+(p.z-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                            };return QPointF(component(right),component(down));
                        };
                        const auto& mesh=view->mesh();
                        for(std::size_t triangle=0;triangle<mesh.triangle_references.size()&&!selected;++triangle) {
                            const auto& face=mesh.triangle_references[triangle];
                            if(face.owner_id!=definition.regions[region].feature_id)continue;
                            kernel::Vec3 center{};
                            for(int corner=0;corner<3;++corner){const auto p=mesh.vertices[mesh.triangles[triangle*3+corner]];center.x+=p.x/3;center.y+=p.y/3;center.z+=p.z/3;}
                            const auto pixel=project(center);if(!view->rect().contains(pixel.toPoint()))continue;
                            const auto hits=view->selection_candidates_at(pixel);
                            if(hits.empty()||hits.front().kind!=viewer::CandidateKind::Face||hits.front().owner_id!=face.owner_id||hits.front().semantic_key!=face.semantic_key)continue;
                            const auto key=face.semantic_key;click(view,pixel);
                            check(dialog->pending.regions[region].face&&dialog->pending.regions[region].face->semantic_key==key&&
                                dialog->pending.regions[region].role==definition.regions[region].role,"Trimmed spring View selection lost the exact face or region role");selected=true;
                        }
                        if(selected)break;
                    }
                    check(selected,"Trimmed spring region has no selectable face in View");dialog->reject();flush();
                    check(session.document().serialized()==before,"Trimmed spring face entry Cancel changed native data");
                }
                view->set_camera_state(camera);view->set_camera_viewport_anchor(anchor);flush();
                std::cout<<"Trimmed spring: actual View replacement of coil and both seating faces, retained roles and Cancel passed\n";
            }
            std::cerr<<"Saved spring: opening Sketch"<<std::endl;QElapsedTimer timer;timer.start();
            window.sketch_action_->trigger();flush();
            std::cout<<"Saved spring Sketch properties ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            check(window.properties_dialog_,"Saved spring Sketch did not open Properties");window.properties_dialog_->reject();flush();
            window.sketch_action_->trigger();flush();auto* sketch=dynamic_cast<SketchPropertiesDialog*>(window.properties_dialog_);check(sketch,"Endpoint Sketch Properties missing");
            const auto& endpoint=session.document().flexibility.front().moving_point;timer.restart();
            check(sketch->set_reference(0,{endpoint.instance_path,endpoint.owner_id,endpoint.semantic_key},QStringLiteral("Spring end")),"Sketch rejected exact spring endpoint");flush();
            std::cout<<"Saved spring endpoint reference ms="<<timer.nsecsElapsed()/1e6<<std::endl;timer.restart();
            sketch->findChild<QPushButton*>("sketchOpenButton")->click();flush();
            check(window.active_sketch_for_test(),"Endpoint Sketch did not enter editor");
            QEventLoop settled;QTimer::singleShot(1000,&settled,&QEventLoop::quit);settled.exec();flush();
            std::cout<<"Saved spring endpoint Sketch entry including natural camera settling ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            if(session.document().flexibility.front().kind==mechanisms::FlexibilityKind::HelicalSpring) {
                auto* view=window.viewer_;const auto target=*window.active_sketch_for_test();
                auto* action=window.findChild<QAction*>("sketchExternalReferenceAction");
                check(action&&action->isEnabled(),"Spring endpoint Reference action is unavailable");
                const auto coil=std::ranges::find(session.document().history,document::FeatureKind::HelicalSweep,&document::HistoryContainer::feature_kind);
                check(coil!=session.document().history.end(),"Spring example has no authored coil");
                const auto references=view->mesh().original_references.points;
                for(const std::string_view prefix:{"helical:axis-point:end","sweep:path-point:end:"}) {
                    const auto point=std::ranges::find_if(references,[&](const auto& p){return p.reference.owner_id==coil->id&&p.reference.semantic_key.starts_with(prefix);});
                    check(point!=references.end(),"Spring endpoint missing from Sketch context");
                    if(!action->isChecked())action->trigger();flush();
                    const auto local=[&](QPointF p){const auto ray=view->ray_at(p);check(ray.has_value(),"Spring reference ray missing");const auto q=target.intersect_ray(ray->first,ray->second);check(q.has_value(),"Spring reference plane is not visible");return *q;};
                    const auto o=local({0,0}),u=local({100,0}),v=local({0,100});
                    const double ux=(u[0]-o[0])/100,uy=(u[1]-o[1])/100,vx=(v[0]-o[0])/100,vy=(v[1]-o[1])/100,det=ux*vy-uy*vx;
                    const auto p=target.local_point(point->position);
                    const QPointF at(((p[0]-o[0])*vy-(p[1]-o[1])*vx)/det,(ux*(p[1]-o[1])-uy*(p[0]-o[0]))/det);
                    const auto mouse=[&](QEvent::Type type,Qt::MouseButton button){QMouseEvent e(type,at,view->mapToGlobal(at.toPoint()),button,type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
                    mouse(QEvent::MouseMove,Qt::NoButton);
                    const auto wanted=[&]{const auto c=view->offered_candidate();return c&&c->owner_id==point->reference.owner_id&&c->semantic_key==point->reference.semantic_key;};
                    for(int i=0;i<64&&!wanted();++i){mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);}
                    check(wanted(),"Common Reference picker did not offer the exact spring endpoint");
                    const auto count=window.active_sketch_for_test()->external_references.size();
                    mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
                    const auto& draft=*window.active_sketch_for_test();
                    check(draft.external_references.size()==count+1&&draft.external_references.back().source_semantic_key==point->reference.semantic_key&&!draft.external_references.back().broken,
                        "Spring endpoint click did not create its stable reference cross");
                }
                std::cout<<"Spring Sketch Reference: actual axis and wire endpoint mouse clicks produced exact reference crosses\n";
            }
            window.findChild<QAction*>("cancelSketchAction")->trigger();flush();if(window.properties_dialog_)window.properties_dialog_->reject();flush();
            check(session.document().serialized()==before&&kernel::body_calculation_count.load()==calculations,"Spring preview/Sketch Cancel changed native model");
            if(session.document().flexibility.front().kind==mechanisms::FlexibilityKind::LeafSpring) {
                const auto revision=session.revision();
                for(const auto& feature:session.document().history) {
                    check(feature.feature_kind==document::FeatureKind::Feature,"Teaching leaf contains a legacy extrusion");
                    window.show_primitive_properties(feature.feature_kind,feature.id);flush();
                    auto* properties=window.properties_dialog_;
                    check(properties&&properties->objectName()=="featurePropertiesDialog"&&
                        properties->findChild<QComboBox*>("featureSideMode0"),"Teaching leaf opened legacy Properties");
                    check(window.grab().save(QString::fromStdWString((directory/"modern-leaf-properties.png").wstring())),"Modern leaf capture failed");
                    properties->reject();flush();
                    window.show_primitive_properties(feature.feature_kind,feature.id);flush();
                    const auto before_ok_calls=kernel::body_calculation_count.load();
                    window.properties_dialog_->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    if(window.properties_dialog_||session.revision()!=revision||session.document().serialized()!=before||kernel::body_calculation_count.load()!=before_ok_calls) {
                        std::cerr<<"Modern leaf unchanged OK: feature="<<feature.name<<" revision="<<revision<<" -> "<<session.revision()<<" calculations="<<before_ok_calls<<" -> "<<kernel::body_calculation_count.load()<<" dialog_open="<<bool(window.properties_dialog_)<<'\n';
                        std::ofstream(directory/"modern-leaf-before.txt")<<before;
                        std::ofstream(directory/"modern-leaf-after.txt")<<session.document().serialized();
                    }
                    check(!window.properties_dialog_&&session.revision()==revision&&
                        session.document().serialized()==before&&kernel::body_calculation_count.load()==before_ok_calls,
                        "Unchanged modern leaf Properties calculated or committed");
                }
            }
            session.mark_saved();window.close();check(preview_active,"Saved spring preview failed");return 0;
        }
        kernel::OcctKernel engine;auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Flexible body");
        auto feature=test::rectangular_feature(part,{100,2,4});part.history.push_back(feature);part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        std::vector<std::string> points;
        for(double x:{-50.,50.}) {
            auto p=document::PartDocument::create_construction(document::ConstructionKind::Point);p.origin={x,0,0};p.name=x<0?"Fixed attachment":"Moving attachment";
            points.push_back(p.id);part.constructions.push_back(p);part.insert_history_entry(document::PartHistoryKind::Construction,p.id);
        }
        const auto rigid_id=part.body_history.create_body("Rigid context");auto rigid=test::rectangular_feature(part,{10,10,10});rigid.placement.x=140;
        part.history.push_back(rigid);part.insert_history_entry(document::PartHistoryKind::Feature,rigid.id);part.body_history.activate(body);
        part.resolve_constructions();const auto calculated=engine.evaluate_history(part.kernel_operations());
        for(const auto* language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
            const auto file=directory/(std::string("flexibility-author-")+language+".prtz");part.save(file,calculated);
            QTemporaryDir settings_dir;check(settings_dir.isValid(),"Flexibility settings directory failed");
            QSettings ini(settings_dir.filePath("config.ini"),QSettings::IniFormat);ini.setValue("Application/Language",language);
            ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
            auto settings=ApplicationSettings::load(settings_dir.path());apply_application_translations(application,settings);
            AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()),settings_dir.path());window.resize(1400,950);window.show();
            check(window.open_document_path(QString::fromStdWString(file.wstring())),"Flexibility fixture failed to open");flush();
            auto* tree=window.tree_;auto& session=window.workspace_.open_part(part.document_id)->session;
            const auto before=session.document().serialized();const auto revision=session.revision();const auto calculations=kernel::body_calculation_count.load();
            const auto verify_point_visibility=[&] {
                auto* view=window.viewer_;view->clear_selection();
                view->set_camera_frame({0,0,500},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,280,45);flush();
                auto* action=window.findChild<QAction*>("showPointsAction");check(action,"Points visibility action missing");
                action->setChecked(true);flush();const auto shown=view->grabFramebuffer();
                action->trigger();flush();const auto hidden=view->grabFramebuffer();
                check(hidden!=shown,"Hiding Points left spring attachment markers/labels visible");
                const auto nominal=view->mesh();auto oracle=nominal;
                const auto datum=[](const auto& p){return p.always_visible&&p.reference.semantic_key=="point";};
                check(std::erase_if(oracle.points,datum)>=2,"Point visibility fixture has no attachments");
                view->set_mesh(std::move(oracle),false);flush();
                check(view->grabFramebuffer()==hidden,"Hidden attachment pixels differ from removing their display markers");
                view->set_mesh(nominal,false);action->trigger();flush();
                check(view->grabFramebuffer()==shown,"Showing Points failed to restore attachment markers and labels");
            };
            verify_point_visibility();
            const auto row=[&](const char* role,const std::string& id=std::string{})->QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)==role&&(id.empty()||(*it)->data(0,Qt::UserRole).toString().toStdString()==id))return *it;
                return nullptr;
            };
            auto* renders=row("document-renders");auto* fem=row("part-fem-group");auto* cam=row("part-cam-group");
            check(renders&&fem&&cam&&!row("part-flexibility-group")&&!row("part-flexibility-definition"),"Unexpected empty Flexibility row");
            auto* root=tree->topLevelItem(0);check(root&&root->data(0,Qt::UserRole+3)=="model-file","Missing displayed file");const int start=root->indexOfChild(renders);
            auto* simulations=row("document-simulations");
            check(start==0&&simulations&&root->indexOfChild(simulations)==1&&simulations->childCount()==3&&simulations->child(2)==row("simulation-analysis")&&
                simulations->child(0)==fem&&simulations->child(1)==row("document-cfd")&&
                root->indexOfChild(cam)==2&&root->indexOfChild(row("part-result-body"))==3,
                "Expected Renders, Simulations (FEM, CFD, Analysis), CAM and Part");
            const auto click=[&](QWidget* widget,QPointF p) {
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,p,widget->mapToGlobal(p.toPoint()),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(widget,&event);flush();
                }
            };
            const auto pick=[&](QTreeWidgetItem* item){check(item,"Flexibility Tree reference missing");for(auto* p=item->parent();p;p=p->parent())p->setExpanded(true);tree->scrollToItem(item);flush();click(tree->viewport(),tree->visualItemRect(item).center());};
            const auto launch=[&](const std::string& id=std::string{},const std::string& source=std::string{}) {
                auto* item=id.empty()?row("part-body",source.empty()?body:source):row("part-flexibility-definition",id);
                check(item,"Flexibility Tree entry missing");
                for(auto* p=item->parent();p;p=p->parent())p->setExpanded(true);
                tree->scrollToItem(item);flush();bool triggered=false;
                QTimer::singleShot(0,[&]{
                    auto* menu=window.findChild<QMenu*>(id.empty()?"partActivationMenu":"flexibilityGroupMenu");
                    auto* action=menu?menu->findChild<QAction*>(id.empty()?"bodyFlexibilityPropertiesAction":"defineFlexibilityAction"):nullptr;
                    if(!action){if(menu)menu->close();return;}
                    check(action->text()==settings.qt_translations.value("Flexibility properties"),"Flexibility context action is not the localized Properties action");
                    triggered=true;menu->setActiveAction(action);QKeyEvent event(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&event);
                });
                tree->customContextMenuRequested(tree->visualItemRect(item).center());flush();
                auto* dialog=dynamic_cast<FlexibilityDefinitionDialog*>(window.properties_dialog_);check(triggered&&dialog,"Flexibility context action did not open Properties");
                check(dialog->parentWidget()==&window&&(dialog->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow&&window.rect().contains(dialog->geometry()),"Flexibility properties bypassed internal presentation");
                check(dialog->windowTitle()==settings.qt_translations.value("Flexibility properties"),"Flexibility properties title not localized");
                const auto* axis_hint=dialog->findChild<QLabel*>("flexibilityAxisHint");
                check(axis_hint&&axis_hint->text()==settings.qt_translations.value("A Helical Sweep compresses and extends perpendicular to its first Sketch."),"Flexibility axis hint not localized");return dialog;
            };
            auto* other=launch({},rigid_id);
            check(other->pending.body_id==rigid_id,"Flexibility context action ignored the clicked Body");
            other->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(!window.properties_dialog_&&session.revision()==revision&&session.document().serialized()==before,
                "Cancelling Flexibility changed the active Body or its history");
            auto* dialog=launch();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(window.properties_dialog_==dialog&&session.revision()==revision,"Incomplete flexibility committed");
            const auto field=[&](QTableWidget* table,int r){check(table&&table->item(r,2),"Flexibility reference field missing");table->scrollToItem(table->item(r,2));flush();click(table->viewport(),table->visualItemRect(table->item(r,2)).center());};
            auto* attachments=dialog->findChild<QTableWidget*>("flexibilityAttachments");
            for(int i=0;i<2;++i){field(attachments,i);pick(row("part-construction",points[i]));}
            check(dialog->pending.fixed_point.owner_id==part.constructions[0].container_origin.id&&dialog->pending.moving_point.owner_id==part.constructions[1].container_origin.id,"Native attachment Tree entry failed");
            // Hidden passive Points remain available to explicit attachment
            // entry. Exercise the real View click and independent eye while
            // keeping the user's category switch off.
            auto* show_points=window.findChild<QAction*>("showPointsAction");show_points->setChecked(false);
            auto* point_view=window.viewer_;
            point_view->set_camera_frame({0,0,500},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,280,45);flush();
            const auto project_point=[&](kernel::Vec3 p) {
                const auto base=point_view->ray_at({0,0})->first,right=point_view->ray_at({100,0})->first,down=point_view->ray_at({0,100})->first;
                const auto component=[&](kernel::Vec3 q) {
                    const kernel::Vec3 d{q.x-base.x,q.y-base.y,q.z-base.z};
                    return 100*((p.x-base.x)*d.x+(p.y-base.y)*d.y+(p.z-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                };
                return QPointF(component(right),component(down));
            };
            for(int i=0;i<2;++i) {
                field(attachments,i);const auto pixel=project_point(part.constructions[i].origin);
                const auto candidates=point_view->selection_candidates_at(pixel);
                const auto wanted=[&](const auto& candidate){return candidate.owner_id==part.constructions[i].container_origin.id&&candidate.semantic_key=="point";};
                check(std::ranges::any_of(candidates,wanted),
                    "Hidden Point unavailable for explicit attachment entry");
                QMouseEvent move(QEvent::MouseMove,pixel,point_view->mapToGlobal(pixel.toPoint()),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(point_view,&move);flush();
                for(std::size_t n=0;n<candidates.size()&&(!point_view->offered_candidate()||!wanted(*point_view->offered_candidate()));++n)
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent cycle(type,pixel,point_view->mapToGlobal(pixel.toPoint()),Qt::RightButton,type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(point_view,&cycle);flush();
                    }
                check(point_view->offered_candidate()&&wanted(*point_view->offered_candidate()),"Attachment candidate cycle lost the exact Point");
                click(point_view,pixel);
                check(dialog->active_input()==FlexibilityDefinitionDialog::Input::None,"View attachment click failed to end entry");
                auto* eye=attachments->cellWidget(i,3)->findChild<QToolButton*>();check(eye&&eye->isEnabled(),"Attachment inspection unavailable");
                eye->click();flush();check(!dialog->inspected().empty()&&!show_points->isChecked(),"Inspecting hidden attachment changed category visibility");
                attachments->cellWidget(i,3)->findChild<QToolButton*>()->click();flush();
            }
            check(dialog->pending.fixed_point.owner_id==part.constructions[0].container_origin.id&&dialog->pending.moving_point.owner_id==part.constructions[1].container_origin.id&&
                session.document().serialized()==before&&session.revision()==revision,"Hidden attachment entry changed source identity or document");
            show_points->setChecked(true);flush();
            auto* regions=dialog->findChild<QTableWidget*>("flexibilityRegions");field(regions,0);
            auto* region_view=window.viewer_;
            region_view->set_projection_mode(viewer::ProjectionMode::Orthographic);
            region_view->set_view_direction({0,0,1},0,false,0);
            region_view->fit_points({{-50,-2,0},{50,2,4}});flush();
            const auto project_region=[&](kernel::Vec3 p) {
                const auto base=region_view->ray_at({0,0})->first,right=region_view->ray_at({100,0})->first,down=region_view->ray_at({0,100})->first;
                const auto component=[&](kernel::Vec3 q) {
                    const kernel::Vec3 d{q.x-base.x,q.y-base.y,q.z-base.z};
                    return 100*((p.x-base.x)*d.x+(p.y-base.y)*d.y+(p.z-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                };
                return QPointF(component(right),component(down));
            };
            const auto region_pixel=project_region({-25,0,2});
            const auto offered=region_view->selection_candidates_at(region_pixel);
            check(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Face&&offered.front().owner_id==feature.id,
                "Flexibility View entry did not offer the actual face first");
            click(region_view,region_pixel);
            check(dialog->pending.regions.size()==1&&dialog->pending.regions.front().face&&
                dialog->pending.regions.front().face->semantic_key==offered.front().semantic_key,
                "Actual View click did not store the selected flexibility face");
            check(session.document().serialized()==before&&session.revision()==revision,"Face entry modified the model before OK");
            field(regions,0);pick(row("part-container",feature.id));
            check(dialog->pending.regions.size()==1&&dialog->pending.regions[0].feature_id==feature.id,"Whole-feature region Tree entry failed");
            auto* eye=regions->cellWidget(0,3)->findChild<QToolButton*>();check(eye,"Region eye missing");eye->click();flush();
            check(dialog->inspected().size()==1&&dialog->active_input()==FlexibilityDefinitionDialog::Input::None,"Independent region inspection armed entry");
            auto* lower_enabled=dialog->findChild<QCheckBox*>("flexibilityLowerEnabled");auto* upper_enabled=dialog->findChild<QCheckBox*>("flexibilityUpperEnabled");
            lower_enabled->setChecked(true);upper_enabled->setChecked(true);dialog->findChild<QDoubleSpinBox*>("flexibilityLower")->setValue(-30);dialog->findChild<QDoubleSpinBox*>("flexibilityUpper")->setValue(40);
            check(session.document().serialized()==before&&session.revision()==revision,"Pending flexibility changed the native Part");
            const auto try_draft=[&](FlexibilityDefinitionDialog* editor,bool leaf) {
                const auto native=session.document().serialized();const auto rev=session.revision();
                const auto nominal=window.viewer_->mesh().vertices;
                auto* button=editor->findChild<QPushButton*>("tryFlexibilityButton");
                check(button&&button->isEnabled()&&button->text()==settings.qt_translations.value("Try")&&
                    !button->icon().pixmap(18,18).isNull(),"Localized Try action/icon missing");
                button->click();flush();
                auto* controller=FlexibilityMotionController::find(&window);auto* view=window.viewer_;
                check(controller&&controller->active()&&button->isChecked()&&window.properties_dialog_==editor,"Pending flexibility test did not start inside Properties");
                check(button->text()==settings.qt_translations.value("End preview"),"Pending test exit is not localized");
                view->set_camera_frame({0,150,500},{0,-.3,-1},{0,1,0},viewer::ProjectionMode::Orthographic,280,45);flush();view->grabFramebuffer();
                check(view->motion_control_handle_position().has_value(),"Pending test has no control");
                const auto start=*view->motion_control_handle_position();const auto end=start+(leaf?QPointF(-300,-1000):QPointF(1000,0));
                const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton key,Qt::MouseButtons held){
                    QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),key,held,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
                };
                mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                mouse(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
                check(std::abs(controller->coordinate())>1e-5,"Draft control did not move");
                document::PreparedBodyFlexibility oracle(session,editor->pending);
                check(oracle.move_to(controller->coordinate()).valid&&std::equal(oracle.mesh().vertices.begin(),oracle.mesh().vertices.end(),view->mesh().vertices.end()-oracle.mesh().vertices.size()),"Draft test did not use the pending definition");
                button->click();flush();
                check(!view->deformation_active()&&view->mesh().vertices==nominal&&session.revision()==rev&&session.document().serialized()==native,"End pending test changed the source/nominal scene");
                button->click();flush();
                auto* limit=editor->findChild<QDoubleSpinBox*>("flexibilityUpper");const auto value=limit->value();limit->setValue(value+1);flush();
                check(!view->deformation_active()&&!button->isChecked()&&view->mesh().vertices==nominal,"Changing a tested limit retained stale preview geometry");
                limit->setValue(value);flush();
            };
            try_draft(dialog,false);
            for(const auto* theme:{"light","dark","light"}) {
                settings.theme=theme;apply_application_appearance(application,settings);dialog->resize(760,680);flush();
                check(window.rect().contains(dialog->geometry()),"Resized flexibility properties escaped the application");
            }
            dialog->resize(760,730);flush();
            const auto top=dialog->findChild<QComboBox*>("flexibilityKind")->geometry();
            const auto number_width=dialog->findChild<QDoubleSpinBox*>("flexibilityLower")->width();
            const int row_height=regions->rowHeight(0),table_height=regions->height();
            dialog->resize(1050,900);flush();
            check(dialog->findChild<QComboBox*>("flexibilityKind")->y()==top.y()&&regions->rowHeight(0)==row_height&&regions->height()>table_height,
                "Flexibility resizing stretched upper rows instead of the lower table viewport");
            check(dialog->findChild<QDoubleSpinBox*>("flexibilityLower")->width()==number_width,"Flexibility resizing stretched compact numeric editors");
            for(int r=0;r<regions->rowCount();++r)if(auto* role=qobject_cast<QComboBox*>(regions->cellWidget(r,4)))
                check(regions->columnWidth(4)>=role->sizeHint().width(),"Localized flexibility role is truncated");
            check(dialog->grab().save(QString::fromStdWString((directory/(std::string("flexibility-editor-")+language+".png")).wstring())),"Flexibility GUI capture failed");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!window.properties_dialog_&&session.document().flexibility.size()==1,"Valid flexibility did not commit");
            const auto definition=session.document().flexibility.front();check(definition.nominal_length==100&&definition.lower==-30&&definition.upper==40,"Flexibility committed the wrong frame or bounds");
            const auto verify_precision=[&] {
                const auto initial=session.document().serialized();
                auto exact=session.document();exact.flexibility.front().lower=-30.123456789;exact.flexibility.front().upper=40.123456789;
                session.commit_metadata(exact);window.refresh_tabs();window.refresh_scene();flush();
                const auto exact_revision=session.revision();const auto exact_native=session.document().serialized();
                const auto decimals=window.property("zimaDocumentDecimalPlaces");
                for(int precision:{0,3,6}) {
                    window.setProperty("zimaDocumentDecimalPlaces",precision);
                    auto* numeric=launch(definition.id);
                    for(const auto* name:{"flexibilityLower","flexibilityUpper"}) {
                        auto* spin=dynamic_cast<ui::UnitDoubleSpinBox*>(numeric->findChild<QDoubleSpinBox*>(name));
                        check(spin&&spin->display_decimals()==precision,"Flexibility limits ignored global display precision");
                        check(spin->text()==spin->locale().toString(spin->value()/spin->native_per_unit(),'f',precision)+spin->suffix(),"Flexibility limits lost locale or trailing zero format");
                        const auto native=spin->value();spin->setFocus();spin->interpretText();flush();
                        check(spin->value()==native,"Unchanged rounded flexibility input truncated its exact value");
                    }
                    numeric->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!window.properties_dialog_&&session.revision()==exact_revision&&session.document().serialized()==exact_native,"Unchanged precision-formatted OK changed the native definition");
                }
                window.setProperty("zimaDocumentDecimalPlaces",decimals);
                check(session.undo()&&session.document().serialized()==initial,"Precision fixture did not restore the authored definition");
                window.refresh_tabs();window.refresh_scene();flush();
            };
            auto* direct=row("part-flexibility-definition",definition.id);
            check(direct&&direct->parent()&&direct->parent()==row("part-body",body)&&direct->parent()->indexOfChild(direct)==1&&
                direct->parent()->child(0)->data(0,Qt::UserRole+3)=="document-origin"&&!direct->childCount()&&!row("part-flexibility-group")&&
                direct->text(0)==settings.qt_translations.value("Flexibility"),"Expected localized Flexibility directly after its Body origin");
            {
                auto next=session.document();auto another=definition;
                another.id=kernel::make_stable_id();another.input_id=kernel::make_stable_id();
                another.body_id=rigid_id;another.regions={{rigid.id}};
                next.flexibility.push_back(another);session.commit_metadata(next);window.refresh_scene();flush();
                auto* first=row("part-flexibility-definition",definition.id);auto* second=row("part-flexibility-definition",another.id);
                check(first&&second&&first->parent()==row("part-body",body)&&second->parent()==row("part-body",rigid_id)&&
                    second->parent()->child(1)==second&&first->text(0)==second->text(0),"Two same-name definitions lost Body ownership");
                auto* edit=launch({},rigid_id);
                check(edit->pending.id==another.id,"Body context did not reopen its own definition");
                edit->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                check(session.undo(),"Unable to undo the second definition");window.refresh_scene();flush();
                check(!row("part-flexibility-definition",another.id)&&row("part-flexibility-definition",definition.id),
                    "Undo removed the wrong Body definition");
            }
            verify_precision();
            {
                const auto before=session.document().serialized();const auto revision=session.revision();
                const auto calculations=kernel::body_calculation_count.load();
                auto* view=window.viewer_;view->set_view_direction({0,0,1},0,false,0);
                view->fit_points({{-80,-60,-10},{100,60,10}});flush();
                window.edit_family_table();flush();
                auto* family=dynamic_cast<FamilyTableDialog*>(window.properties_dialog_);
                check(family&&family->active_column()>=0,"Family did not arm a new column");
                tree->clearSelection();pick(row("part-flexibility-definition",definition.id));
                for(bool lower:{true,false}) {
                    if(!lower){family->findChild<QPushButton*>("familyAddColumn")->click();flush();}
                    viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
                    candidate.owner_id=definition.id;candidate.semantic_key=lower?"parameter:flexibility_lower":"parameter:flexibility_upper";
                    candidate.geometry_index=view->mesh().dimensions.size()+(lower?0:1);
                    const auto value=view->candidate_dimension_value(candidate);
                    const auto pixel=view->candidate_dimension_label_position(candidate);
                    check(value&&*value==(lower?*definition.lower:*definition.upper)&&pixel,"Family click did not display both exact flexible limits");
                    QMouseEvent hover(QEvent::MouseMove,*pixel,view->mapToGlobal(*pixel),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&hover);flush();
                    const auto offered=view->selection_candidates_at(*pixel);
                    if(offered.empty()||offered.front().semantic_key!=candidate.semantic_key) {
                        std::cerr<<"Flexibility Family label "<<candidate.semantic_key<<" at "<<pixel->x()<<','<<pixel->y()<<" offered="<<offered.size()<<'\n';
                        for(const auto& item:offered)std::cerr<<" offered "<<int(item.kind)<<" "<<item.semantic_key<<'\n';
                    }
                    click(view,*pixel);
                    auto* table=family->findChild<QTableWidget*>("familyTableTable");
                    const int column=lower?4:6;
                    const auto* binding=table?dynamic_cast<ui::ReferenceCellItem*>(table->item(0,column)):nullptr;
                    check(binding&&binding->reference().endsWith(QString::fromStdString(candidate.semantic_key)),
                        "Clicking the visible flexible limit did not bind the Family column");
                }
                check(window.grab().save(QString::fromStdWString((directory/(std::string("flexibility-family-")+language+".png")).wstring())),"Family flexibility capture failed");
                family->reject();flush();
                check(session.revision()==revision&&session.document().serialized()==before&&kernel::body_calculation_count.load()==calculations,
                    "Family limit selection/Cancel changed or calculated the document");
            }
            document::PreparedBodyFlexibility native(session,definition);check(native.move_to(40).valid,"GUI-authored native flexibility is unusable");
            const auto committed=session.document().serialized();
            const auto preview=[&](bool leaf) {
                auto* item=row("part-flexibility-definition",definition.id);check(item,"Preview definition Tree entry missing");tree->scrollToItem(item);flush();
                auto* view=window.viewer_;view->set_view_direction({0,0,1},0,false,0);view->fit_points({{-80,-60,-10},{80,60,10}});flush();
                const auto source=view->mesh();const auto native=session.document().serialized();const auto revision=session.revision();
                bool triggered=false;
                QTimer::singleShot(0,[&]{if(auto* menu=window.findChild<QMenu*>("flexibilityGroupMenu"))if(auto* action=menu->findChild<QAction*>("previewFlexibilityAction")) {
                    triggered=true;menu->setActiveAction(action);QKeyEvent event(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&event);
                }});
                QElapsedTimer prepare;prepare.start();tree->customContextMenuRequested(tree->visualItemRect(item).center());flush();view->grabFramebuffer();
                auto* controller=FlexibilityMotionController::find(&window);
                if(!controller||!controller->active())std::cerr<<"Flexibility preview status: "<<window.state_->text().toStdString()<<'\n';
                check(triggered&&controller&&controller->active()&&view->motion_control_handle_position(),"Flexibility preview did not expose a live purple control");
                const double prepare_ms=prepare.nsecsElapsed()/1e6;
                view->set_camera_frame({0,150,500},{0,-.3,-1},{0,1,0},viewer::ProjectionMode::Orthographic,280,45);flush();view->grabFramebuffer();
                const auto uploads=view->property("gpuMeshUploadCount").toULongLong();const auto* vertices=view->mesh().vertices.data();
                const auto initial=view->mesh().vertices;std::vector<double> timings;
                const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons) {
                    QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
                };
                for(int repeat=0;repeat<4;++repeat) {
                    const auto p=*view->motion_control_handle_position();
                    const auto q=p+(leaf?QPointF(-300,repeat%2?1000:-1000):QPointF(repeat%2?-1000:1000,0));
                    const auto image=view->grabFramebuffer();const auto before=controller->coordinate();
                    mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
                    QElapsedTimer latency;latency.start();mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);const auto moved=view->grabFramebuffer();timings.push_back(latency.nsecsElapsed()/1e6);
                    check(std::abs(controller->coordinate()-before)>1e-5&&view->mesh().vertices!=initial&&moved!=image,"Purple flexibility control did not deform the displayed material");
                    check(std::equal(source.vertices.begin(),source.vertices.end(),view->mesh().vertices.begin()),"Flexibility changed stationary scene coordinates");
                    const auto& d=session.document().flexibility.front();check(controller->coordinate()>=*d.lower&&controller->coordinate()<=*d.upper,"GUI flexibility exceeded a native limit");
                    check(std::abs(controller->coordinate()-(repeat%2?*d.lower:*d.upper))<1e-8,"GUI flexibility gesture did not reach its expected stop");
                    if(repeat%2) {
                        QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
                        check(controller->coordinate()==before,"Flexibility Escape changed accepted motion");
                    }
                    mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
                    controller->reset();flush();check(controller->coordinate()==0&&view->mesh().vertices==initial,"Flexibility Reset drifted");
                }
                check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->mesh().vertices.data()==vertices,"Flexibility drag rebuilt the complete scene");
                const auto p=*view->motion_control_handle_position(),q=p+(leaf?QPointF(-300,-500):QPointF(1000,0));
                mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
                const auto displaced=view->mesh();const auto incremental=view->grabFramebuffer();
                document::PreparedBodyFlexibility oracle(session,session.document().flexibility.front());
                check(oracle.move_to(controller->coordinate()).valid,"GUI flexibility oracle rejected the accepted pose");
                check(std::equal(oracle.mesh().vertices.begin(),oracle.mesh().vertices.end(),displaced.vertices.end()-oracle.mesh().vertices.size()),"GUI material differs from independently prepared native motion");
                const auto full_shading=viewer::shaded_triangle_vertices(displaced),region_shading=viewer::shaded_triangle_vertices(oracle.mesh());
                check(std::equal(region_shading.begin(),region_shading.end(),full_shading.end()-region_shading.size()),"Incremental flexibility normals differ from full-scene normals");
                // Force the established complete upload in the same View.
                // Keep its camera, viewport and helpers bit-for-bit unchanged;
                // exiting/re-entering can rebase the camera at float precision.
                QImage fresh;
                {
                    const auto old_verify=qgetenv("ZIMA_CPP_VERIFY_GPU_UPLOAD");
                    const auto old_adjacency=view->property("forceAdjacencyBuild");
                    const auto restore_upload=qScopeGuard([&]{
                        if(old_verify.isNull())qunsetenv("ZIMA_CPP_VERIFY_GPU_UPLOAD");else qputenv("ZIMA_CPP_VERIFY_GPU_UPLOAD",old_verify);
                        view->setProperty("forceAdjacencyBuild",old_adjacency);
                    });
                    qputenv("ZIMA_CPP_VERIFY_GPU_UPLOAD","1");view->setProperty("forceAdjacencyBuild",true);view->setProperty("forceMeshUpload",true);
                    const auto before_upload=view->property("gpuMeshUploadCount").toULongLong();fresh=view->grabFramebuffer();
                    check(view->property("gpuMeshUploadCount").toULongLong()==before_upload+1,"Rendering oracle did not rebuild the complete GPU scene");
                }
                if(fresh!=incremental) {
                    std::cerr<<"Flexibility render oracle leaf="<<leaf<<" language="<<language<<'\n';
                    incremental.save(QString::fromStdWString((directory/"flexibility-incremental.png").wstring()));
                    fresh.save(QString::fromStdWString((directory/"flexibility-fresh.png").wstring()));
                }
                check(fresh==incremental,"Incremental flexibility shading/wires/silhouettes differ from a complete GPU rebuild");
                check(fresh.save(QString::fromStdWString((directory/(std::string("flexibility-")+(leaf?"leaf-":"axial-")+language+".png")).wstring())),"Flexible preview capture failed");
                auto* finish=window.findChild<QAction*>("finishFlexibilityAction");check(finish&&finish->isEnabled()&&!finish->icon().pixmap(18,18).isNull(),"Flexibility preview exit/icon missing");finish->trigger();flush();
                check(!view->deformation_active()&&!view->motion_control_handle_position()&&view->mesh().vertices==source.vertices,"Ending flexibility preview did not restore the ordinary Part");
                check(session.document().serialized()==native&&session.revision()==revision,"Flexibility preview changed the source document");
                verify_point_visibility();
                std::ranges::sort(timings);std::cout<<"Flexibility "<<(leaf?"leaf":"axial")<<' '<<language<<" prepare/readback_ms="<<prepare_ms<<" event/readback_p50_ms="<<timings[timings.size()/2]<<" max_ms="<<timings.back()<<" (not OS presentation)\n";
            };
            preview(false);
            auto suppressed=session.document();suppressed.constructions.front().suppressed=true;session.commit_metadata(suppressed);
            window.refresh_tabs();window.refresh_scene();flush();dialog=launch(definition.id);
            attachments=dialog->findChild<QTableWidget*>("flexibilityAttachments");
            check(static_cast<ui::ReferenceCellItem*>(attachments->item(0,2))->is_missing(),"Suppressed flexibility attachment is not marked missing");
            check(!attachments->cellWidget(0,3)->findChild<QToolButton*>()->isEnabled(),"Missing attachment still offers geometry inspection");
            check(dialog->pending.last_frame==definition.last_frame&&dialog->pending.fixed_point==definition.fixed_point,"Missing attachment lost its saved identity/frame");
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(session.undo()&&session.document().serialized()==committed,"Restoring a suppressed attachment changed the definition");
            window.refresh_tabs();window.refresh_scene();flush();
            const auto restored_revision=session.revision();
            dialog=launch(definition.id);dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!window.properties_dialog_&&session.revision()==restored_revision&&session.document().serialized()==committed,"Unchanged flexibility OK created a transaction");
            dialog=launch(definition.id);dialog->findChild<QDoubleSpinBox*>("flexibilityUpper")->setValue(12);try_draft(dialog,false);
            dialog->findChild<QPushButton*>("tryFlexibilityButton")->click();flush();
            check(window.viewer_->deformation_active(),"Cancel fixture did not enter preview");
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(!window.viewer_->deformation_active()&&session.revision()==restored_revision&&session.document().serialized()==committed,"Cancel from Try committed pending changes");
            dialog=launch(definition.id);regions=dialog->findChild<QTableWidget*>("flexibilityRegions");
            auto* clear=regions->cellWidget(0,1)->findChild<QPushButton*>();check(clear,"Region remove control missing");clear->click();flush();
            check(dialog->pending.regions.empty()&&dialog->active_input()==FlexibilityDefinitionDialog::Input::Region,"Region removal did not retain an input row");
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(session.document().serialized()==committed&&session.revision()==restored_revision,"Cancel committed a region deletion");
            check(session.undo()&&session.document().flexibility.empty()&&session.redo()&&session.document().flexibility==std::vector{definition},"Flexibility Undo/Redo failed");
            session.document().save(file,session.calculated_boundaries());
            check(document::PartDocument::load(file).flexibility==std::vector{definition},"GUI-authored flexibility save/reopen failed");
            dialog=launch(definition.id);dialog->findChild<QComboBox*>("flexibilityKind")->setCurrentIndex(1);flush();
            check(!dialog->pending.lower&&!dialog->pending.upper,"Changing flexibility quantity reinterpreted the old limits");
            attachments=dialog->findChild<QTableWidget*>("flexibilityAttachments");field(attachments,2);
            QTreeWidgetItem* plane=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="origin-reference"&&(*it)->data(0,Qt::UserRole+5)=="origin:plane:xy"){plane=*it;break;}
            pick(plane);check(dialog->pending.bend_plane.has_value(),"Leaf bend-plane Tree entry failed");
            dialog->findChild<QCheckBox*>("flexibilityLowerEnabled")->setChecked(true);dialog->findChild<QCheckBox*>("flexibilityUpperEnabled")->setChecked(true);
            dialog->findChild<QDoubleSpinBox*>("flexibilityLower")->setValue(-40);dialog->findChild<QDoubleSpinBox*>("flexibilityUpper")->setValue(40);
            const auto* travel=dialog->findChild<QLabel*>("flexibilityLeafTravel");
            check(travel&&travel->isVisible()&&travel->text().startsWith(settings.qt_translations.value("End travel ΔL (mm)"))&&
                travel->text().contains("33"),"Leaf Properties lost its localized endpoint range");
            try_draft(dialog,true);
            QMouseEvent confirm(QEvent::MouseButtonDblClick,QPointF(30,30),window.viewer_->mapToGlobal(QPoint(30,30)),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            QApplication::sendEvent(window.viewer_,&confirm);flush();
            check(!window.properties_dialog_&&session.document().flexibility.front().kind==mechanisms::FlexibilityKind::LeafSpring,"Middle double-click did not confirm leaf properties from View");
            document::PreparedBodyFlexibility leaf(session,session.document().flexibility.front());check(leaf.move_to(-40).valid,"GUI-authored leaf bend plane is unusable");
            verify_precision();
            preview(true);
            if(std::string_view(language)=="cs") {
                auto unbounded=session.document();unbounded.flexibility.front().lower.reset();unbounded.flexibility.front().upper.reset();
                session.commit_metadata(unbounded);window.refresh_tabs();window.refresh_scene();flush();
                const auto source=window.viewer_->mesh();const auto native=session.document().serialized();const auto revision=session.revision();
                window.show_flexibility_preview(definition.id);flush();auto* view=window.viewer_;
                auto* controller=FlexibilityMotionController::find(&window);check(controller&&controller->active(),"Unbounded leaf preview failed");
                view->set_camera_frame({0,0,500},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,280,45);flush();view->grabFramebuffer();
                const auto start=*view->motion_control_handle_position();const double scale=view->height()/280.;
                const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons) {
                    QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
                };
                mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                for(int mm:{10,40,60,70,30,0,-10,-40,-70,-90}) {
                    mouse(QEvent::MouseMove,start+QPointF(0,-mm*scale),Qt::NoButton,Qt::LeftButton);
                    const double a=controller->coordinate()*std::numbers::pi/180.;
                    const double x=a==0?100:100*std::sin(a)/a,y=a==0?0:100*(1-std::cos(a))/a;
                    check(mm==-90?(y<-72.46&&y>-72.47):std::abs(y-mm)<1e-7,"Leaf lost linear travel during a drag");
                    const auto grip=start+QPointF((x-100)*scale,-y*scale);
                    check(QLineF(grip,*view->motion_control_handle_position()).length()<1e-3,"Leaf grip left the moving end");
                }
                const auto rebuilds=view->property("gpuMeshUploadCount").toULongLong()-uploads;
                check(rebuilds<=1,"Unbounded leaf did not reuse its prepared display budgets");
                QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
                check(controller->coordinate()==0&&QLineF(start,*view->motion_control_handle_position()).length()<1e-5,"Escape after preview growth lost the original pose");
                mouse(QEvent::MouseButtonRelease,start,Qt::LeftButton,Qt::NoButton);
                window.findChild<QAction*>("finishFlexibilityAction")->trigger();flush();
                check(view->mesh().vertices==source.vertices&&session.revision()==revision&&session.document().serialized()==native,"Unbounded gesture changed the native Part or its normal display");
                check(session.undo(),"Unbounded preview fixture restoration failed");window.refresh_tabs();window.refresh_scene();flush();
                std::cout<<"Leaf GUI: signed linear stroke, end tracking, "<<rebuilds<<" display-budget changes, exact Escape and exit passed\n";
            }
            check(session.undo()&&session.document().flexibility==std::vector{definition}&&session.redo(),"Changing flexibility type lost Undo/Redo");
            const auto valid_leaf=session.document().flexibility.front();
            for(bool create:{false,true}) {
                if(create&&std::string_view(language)!="cs")continue;
                if(create) {
                    auto empty=session.document();empty.flexibility.clear();session.commit_metadata(empty);
                    window.refresh_tabs();window.refresh_scene();flush();
                }
                const auto input=session.document().serialized();const auto input_revision=session.revision();
                const auto open_bad=[&] {
                    auto* bad=launch(create?std::string{}:valid_leaf.id);
                    if(create) {
                        bad->findChild<QComboBox*>("flexibilityKind")->setCurrentIndex(1);
                        bad->pending=valid_leaf;bad->pending.nominal_length=0;bad->refresh_references();
                    }
                    bad->findChild<QDoubleSpinBox*>("flexibilityUpper")->setValue(10000);return bad;
                };
                auto* bad=open_bad();bad->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(window.properties_dialog_==bad&&session.revision()==input_revision&&session.document().serialized()==input,"First failed flexibility OK committed a draft");
                bad->findChild<QDoubleSpinBox*>("flexibilityUpper")->setValue(9000);
                bad->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(window.properties_dialog_==bad&&session.revision()==input_revision,"Changed failed flexibility input reused acknowledgement");
                bad->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                check(session.document().serialized()==input,"Failed flexibility Cancel changed the Part");
                bad=open_bad();bad->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(window.properties_dialog_==bad,"Reopened failure retained a cancelled acknowledgement");
                bad->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                if(window.properties_dialog_||session.revision()==input_revision||!session.document().reference_errors.contains(valid_leaf.id)) {
                    std::cerr<<"Flexibility confirmation create="<<create<<" dialog="<<bool(window.properties_dialog_)<<" revisions="<<input_revision<<","<<session.revision()<<" error="<<session.document().reference_errors.contains(valid_leaf.id)<<'\n';
                    if(window.properties_dialog_)for(auto* label:bad->findChildren<QLabel*>())if(!label->text().isEmpty())std::cerr<<label->objectName().toStdString()<<": "<<label->text().toStdString()<<'\n';
                }
                // Revision IDs are not recycled after the earlier undone
                // unbounded fixture. Exact Undo below counts transactions.
                check(!window.properties_dialog_&&session.revision()!=input_revision&&session.document().reference_errors.contains(valid_leaf.id),"Second unchanged OK did not save unresolved flexibility");
                check(session.document().flexibility.front().last_frame==valid_leaf.last_frame,"Unresolved GUI definition lost its real frame");
                auto* failed_row=row("part-flexibility-definition",valid_leaf.id);
                check(failed_row&&failed_row->foreground(0).color()==QColor(Qt::red)&&!failed_row->toolTip(0).isEmpty(),"Unresolved flexibility is not marked in Tree");
                bad=launch(valid_leaf.id);bad->findChild<QDoubleSpinBox*>("flexibilityUpper")->setValue(40);
                bad->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!window.properties_dialog_&&!session.document().reference_errors.contains(valid_leaf.id),"Flexibility repair did not clear its error");
                check(session.undo()&&session.document().reference_errors.contains(valid_leaf.id)&&session.redo()&&!session.document().reference_errors.contains(valid_leaf.id),"GUI flexibility repair Undo/Redo failed");
                auto expected_input=document::PartDocument::from_serialized(input);
                expected_input.dimension_identifiers.retain(session.document().dimension_identifiers);
                check(session.undo()&&session.undo()&&session.document().serialized()==expected_input.serialized(),"GUI failure transactions could not be undone exactly");
                if(create)check(session.undo()&&session.document().flexibility==std::vector{valid_leaf},"GUI creation fixture restoration failed");
                window.refresh_tabs();window.refresh_scene();flush();
            }
            check(kernel::body_calculation_count.load()==calculations,"Flexibility properties invoked material calculation");
            {
#include "flexible_mechanism_ui_verification.inc"
            }
            window.workspace_.open_part(part.document_id)->session.mark_saved();window.close();flush();std::cout<<"Flexibility editor "<<language<<": Tree creation, source picks, limits, inspection, resize, OK/Cancel, Undo/Redo and reopen passed\n";
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"Flexibility GUI: "<<e.what()<<'\n';return 1;}
}
}
