#include "gui_verification.hpp"

#include "assembly_workspace_window.hpp"
#include "document_tools_dialogs.hpp"
#include "primitive_properties_dialog.hpp"
#include "sheet_state_dialog.hpp"

#include <zima/document/bend.hpp>
#include <zima/document/file_path.hpp>
#include <zima/kernel/annotation_layout.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/workspace/model_calculation.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTemporaryDir>
#include "screw_flight_dialog.hpp"
#include "application_settings.hpp"
#include <QTreeWidget>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace zima::app {

int verify_sheet_state_ui(QApplication& application,const std::filesystem::path& directory) {
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_FLIGHT");!file.isEmpty()) {
            QTemporaryDir trial;
            check(trial.isValid(),"No flight trial folder");
            const auto source=trial.filePath("Flight.prtz");
            check(QFile::copy(file,source),"Flight trial copy");
            const auto capture=qEnvironmentVariable("ZIMA_VERIFY_FLIGHT_GUIDES");
            if(!capture.isEmpty())for(const auto* lang:{"cs","en","de","fr","ru","it","pl","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
                QTemporaryDir settings;check(settings.isValid(),"No guide settings folder");
                QSettings ini(settings.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",lang);
                ini.setValue("Paths/Localization",QDir(qEnvironmentVariable("ZIMA_VERIFY_GUIDE_ROOT",QDir::currentPath())).absoluteFilePath("config/localization"));ini.sync();
                const auto localized=ApplicationSettings::load(settings.path());apply_application_translations(application,localized);
                AssemblyWorkspaceWindow ui(trial.path(),settings.path());ui.resize(1660,1050);ui.show();flush();
                check(ui.open_document_path(source),"Cannot open guide fixture");flush();
                const auto model=document::PartDocument::load(std::filesystem::u8path(source.toStdString()));
                check(activate_test_body(application,ui,model.body_history.bodies().front().scope.id),"Guide Body");flush();
                const auto capture_action=[&](const char* command,const char* key,const char* dialog_name,const char* slug) {
                    auto* action=ui.findChild<QAction*>(command);
                    check(action&&action->isEnabled(),"Missing or disabled guide action");
                    if(action->text()!=localized.qt_translations.value(key))
                        throw std::runtime_error(std::string(lang)+" "+command+" "+action->text().toStdString()+" vs "+localized.qt_translations.value(key).toStdString());
                    QToolButton* actual=nullptr;
                    for(auto* button:ui.findChildren<QToolButton*>())if(button->defaultAction()==action&&button->isVisible())actual=button;
                    check(actual,"Missing command button");
                    QDir root(capture);const auto suffix="/"+QString::fromLatin1(lang)+"/";
                    check(root.mkpath("commands"+suffix)&&root.mkpath("dialogs"+suffix),"Guide folders");
                    check(actual->grab().save(root.filePath("commands"+suffix+command+".png")),"Command screenshot");
                    actual->click();flush();
                    auto* dialog=ui.findChild<QDialog*>(dialog_name);
                    check(dialog&&dialog->isVisible()&&dialog->grab().save(root.filePath("dialogs"+suffix+slug+".png")),"Dialog screenshot");
                    dialog->reject();flush();
                };
                auto* sheet=ui.findChild<QToolButton*>("sheetMetalModeButton");
                check(sheet&&sheet->isEnabled(),"No sheet mode");sheet->click();flush();
                capture_action("screwFlightAction","Screw flight","screwFlightDialog","screw-flight");
                auto* tree=ui.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* group{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="document-simulations")group=*it;
                check(group,"No Simulations branch");tree->itemDoubleClicked(group,0);flush();
                capture_action("combinedPressureAction","Combined pressure loads","simulationAnalysisDialog","combined-pressure");
            }
            AssemblyWorkspaceWindow window(trial.path());window.resize(1366,850);window.show();flush();
            check(window.open_document_path(source),"Flight cannot open");flush();
            const auto part=document::PartDocument::load(std::filesystem::u8path(file.toStdString()));
            check(activate_test_body(application,window,part.body_history.bodies().front().scope.id),"Flight Body");flush();
            auto* sheet=window.findChild<QToolButton*>("sheetMetalModeButton");
            check(sheet&&sheet->isEnabled(),"No sheet button");
            sheet->click();flush();
            const auto open=[&] {
                auto* action=window.findChild<QAction*>("screwFlightAction");
                check(action&&action->isEnabled(),"Flight unavailable");action->trigger();flush();
                auto* dialog=dynamic_cast<ScrewFlightDialog*>(window.findChild<QDialog*>("screwFlightDialog"));
                check(dialog&&dialog->isVisible(),"Flight window");
                return dialog;
            };
            auto* dialog=open();
            const auto before=window.execute_console_command("documents").data;
            const auto calls=kernel::body_calculation_count.load();
            auto* cut=dialog->findChild<QComboBox*>("flightCut");
            cut->setCurrentIndex(1);
            auto* kerf=dialog->findChild<QDoubleSpinBox*>("flightKerf");
            check(kerf->isEnabled(),"Zero angle slit");
            dialog->findChild<QDoubleSpinBox*>("flightGap")->setValue(10.);
            check(!kerf->isEnabled(),"Kerf active with angular gap");
            dialog->reject();flush();
            check(before==window.execute_console_command("documents").data&&kernel::body_calculation_count.load()==calls,"Flight Cancel changed source");
            for(int output:{1,0,2}) {
                dialog=open();
                dialog->findChild<QComboBox*>("flightOutput")->setCurrentIndex(output);
                dialog->findChild<QLineEdit*>("flightName")->setText(QStringLiteral("Trial%1").arg(output));
                if(output==2)dialog->findChild<QComboBox*>("flightCut")->setCurrentIndex(2);
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!window.findChild<QDialog*>("screwFlightDialog"),"Flight OK failed");
                if(output!=2) {
                    check(window.execute_console_command("documents").data!=before,"Missing generated Part");
                    check(window.execute_console_command("undo").ok,"Flight Undo failed");
                    check(window.execute_console_command("redo").ok,"Flight Redo failed");flush();
                }
            }
            check(!QDir(trial.path()).entryList({"*.dxf"},QDir::Files).isEmpty(),"Missing slit DXF");
            std::cout<<"Screw flight creation, cancel, undo and DXF passed"<<std::endl;
            return 0;
        }
        if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_SHEET_AXIS_FILE");!file.isEmpty()) {
            std::vector<kernel::BodyResult> calculated;
            const auto part=document::PartDocument::load(std::filesystem::u8path(file.toStdString()),&calculated);
            check(!calculated.empty(),"Sheet axis fixture has no calculated packet.");
            const auto& mesh=calculated.back().mesh;
            std::vector<kernel::ViewerPoint> endpoints;
            for(const auto& axis:mesh.axes)if(axis.reference.semantic_key.starts_with("sheet-state:from:"))
                for(const auto& point:mesh.points)
                    if(point.reference.owner_id==axis.reference.owner_id&&kernel::axis_endpoint_parent_key(point.reference.semantic_key)==axis.reference.semantic_key)
                        endpoints.push_back(point);
            check(endpoints.size()>=2,"Sheet state has no current axis endpoints.");
            app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(directory)));window.resize(1366,850);window.show();flush();
            for(int reopen=0;reopen<2;++reopen) {
                check(window.open_document_path(file),"Sheet axis document cannot open.");flush();
                check(activate_test_body(application,window,part.body_history.bodies().front().scope.id),"Sheet axis Body activation failed.");flush();
                auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"Sheet axis View missing.");
                window.findChild<QAction*>("showAxesAction")->setChecked(true);
                view->set_view_direction({1,1,.2});{QEventLoop wait;QTimer::singleShot(950,&wait,&QEventLoop::quit);wait.exec();}flush();
                view->fit_all();flush();
                const auto revision=window.execute_console_command("documents").data;
                for(const auto& endpoint:endpoints) {
                    auto* action=window.findChild<QAction*>("featureShortcut0Action");check(action&&action->isEnabled(),"Point command missing for sheet axis.");action->trigger();flush();
                    auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));check(dialog,"Sheet endpoint Point Properties missing.");
                    const auto a=view->ray_at({0,0})->first,b=view->ray_at({100,0})->first,c=view->ray_at({0,100})->first;
                    const auto u=kernel::dimension_scale(kernel::dimension_sub(b,a),.01),v=kernel::dimension_scale(kernel::dimension_sub(c,a),.01),d=kernel::dimension_sub(endpoint.position,a);
                    const auto dot=[](auto p,auto q){return kernel::dimension_dot(p,q);};
                    const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),det=uu*vv-uv*uv;
                    const QPointF at((dot(d,u)*vv-dot(d,v)*uv)/det,(dot(d,v)*uu-dot(d,u)*uv)/det);
                    const auto click=[&](Qt::MouseButton button) {
                        for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),type==QEvent::MouseMove?Qt::NoButton:button,
                                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
                        }
                    };
                    const auto candidates=view->selection_candidates_at(at);
                    const auto selected=std::ranges::find_if(candidates,[&](const auto& candidate){return candidate.owner_id==endpoint.reference.owner_id&&candidate.semantic_key==endpoint.reference.semantic_key;});
                    check(selected!=candidates.end(),"Transformed sheet axis endpoint cannot be picked.");
                    for(auto i=candidates.begin();i!=selected;++i)click(Qt::RightButton);click(Qt::LeftButton);
                    const auto pending=dialog->pending_value();
                    check(std::ranges::any_of(pending.placement.references,[&](const auto& ref){return ref.owner_id==endpoint.reference.owner_id&&ref.semantic_key==endpoint.reference.semantic_key;}),"Sheet endpoint click lost its current-state identity.");
                    check(std::hypot(pending.placement.x-endpoint.position.x,pending.placement.y-endpoint.position.y,pending.placement.z-endpoint.position.z)<1e-7,"Sheet endpoint Point preview uses the old material frame.");
                    dialog->reject();flush();check(window.execute_console_command("documents").data==revision,"Sheet endpoint inspection changed the document.");
                }
                window.grab().save(QString::fromStdString(document::path_to_utf8((directory/("sheet-axis-"+std::to_string(reopen)+".png")))));
                check(window.execute_console_command("close").ok,"Sheet axis document cannot close.");flush();
            }
            std::cout<<"Sheet axis GUI: current-state endpoints, real mouse references, exact position/identity, Cancel and native reopen passed\n";
            return 0;
        }
        for(bool context:{false,true}) {
            auto part=document::PartDocument::create_default();
            auto feature=document::PartDocument::create_sketch_container();feature.feature_kind=document::FeatureKind::Bend;
            auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;feature.bend.sketch_id=sketch.id;
            static_cast<void>(sketch.add_segment(0,0,40,0));feature.bend.radius=8;feature.bend.radius_follows_thickness=false;
            feature.bend.thickness_override=true;feature.bend.thickness=2;
            document::prepare_bend_sketches(feature,sketch,document::sheet_metal_defaults(part));
            const auto path_sketch_id=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[0]).id;
            part.history={feature};part.sketches={sketch};
            document::BodyHistoryGraph graph;const auto body=graph.create_body("Sheet");
            graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
            kernel::OcctKernel kernel;const auto calculated=kernel.evaluate_history(part.kernel_operations());
            const auto fixture=directory/(context?"sheet-state-context":"sheet-state-part");std::filesystem::create_directories(fixture);
            QSettings fixture_settings(QString::fromStdString(document::path_to_utf8((fixture/"config.ini"))),QSettings::IniFormat);
            fixture_settings.setValue("SheetMetal/FlatVariantSuffix","_flat");fixture_settings.sync();
            const auto path=fixture/"source.prtz";part.save(path,calculated);
            auto assembly=assembly::AssemblyDocument::create_default();std::string active_path,passive_path;
            auto open_path=path;
            if(context) {
                workspace::Workspace setup;setup.add_part(part,calculated,path);
                const auto id=assembly.document_id;const auto assembly_path=fixture/"context.asmz";setup.add_assembly(assembly,assembly_path);
                const auto first=setup.insert_open_part(id,part.document_id,"Active"),second=setup.insert_open_part(id,part.document_id,"Passive");
                assembly=setup.open_assembly(id)->session.document();assembly.find_occurrence(second)->placement={85,0,0,0,0,0};assembly.save(assembly_path);
                active_path=assembly::InstancePath{{first}}.encoded();passive_path=assembly::InstancePath{{second}}.encoded();open_path=assembly_path;
            }
            app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(fixture)));window.resize(1200,850);window.show();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(open_path))),"Cannot open the sheet state GUI fixture.");flush();
            if(context)check(window.activate_occurrence_for_test(active_path),"Cannot activate sheet Part in Assembly.");flush();
            check(activate_test_body(application,window,body),"Cannot activate the sheet state body.");flush();
            auto* sheet_mode=window.findChild<QAction*>("applicationModeAction2");
            check(sheet_mode,"Missing Sheet Metal application mode.");sheet_mode->trigger();flush();
            {
                auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
                check(view,"Missing sheet View for Twisted Sheet creation.");
                const auto before_creation=window.execute_console_command("documents").data;
                window.findChild<QAction*>("twistedSheetAction")->trigger();flush();
                app::PrimitivePropertiesDialog* twist{};
                for(auto* item:window.findChildren<QDialog*>())if(auto* candidate=dynamic_cast<app::PrimitivePropertiesDialog*>(item);candidate&&candidate->isVisible())twist=candidate;
                check(twist&&view->transient_edges().empty(),"Twisted Sheet appears before the first entity.");
                auto* width=twist->findChild<QDoubleSpinBox*>("twistedSheetWidth");check(width,"Missing twist width.");
                width->setValue(35);flush();
                check(view->transient_edges().empty(),"Editing a number displayed an unplaced Twisted Sheet.");
                auto geometry=calculated.back().mesh.original_references;
                twist->set_sheet_reference_geometry(geometry);
                const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e) {
                    document::ConstructionReference reference{e.reference.instance_path,e.reference.owner_id,e.reference.semantic_key};
                    return kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&twist->sheet_reference_allowed(0,reference);
                });
                check(edge!=geometry.edges.end(),"No eligible profile edge for Twisted Sheet GUI test.");
                check(twist->set_reference(0,{edge->reference.instance_path,edge->reference.owner_id,edge->reference.semantic_key},"Profile edge"),"Twisted Sheet rejected its first edge.");flush();
                check(!view->transient_edges().empty(),"Twisted Sheet did not appear after the first entity.");
                const auto operation_axis=[&](const std::string& owner)->const kernel::ViewerAxis* {
                    for(const auto* mesh:{&view->mesh(),&view->transient_context_mesh()})
                        for(const auto& axis:mesh->axes)
                            if(axis.reference.owner_id==owner&&axis.reference.semantic_key=="axis")return &axis;
                    return nullptr;
                };
                const auto start=std::ranges::find_if(view->transient_edges(),[](const auto& e){return e.reference.semantic_key=="preview:twist:start";});
                const auto* axis=operation_axis(twist->pending_value().feature_id);
                check(start!=view->transient_edges().end()&&axis,"Twist preview has no operation axis.");
                const auto a=start->points[0],b=start->points[2];
                check(std::hypot(std::hypot(axis->point.x-(a.x+b.x)/2,axis->point.y-(a.y+b.y)/2),axis->point.z-(a.z+b.z)/2)<1e-7,
                    "Twist axis misses the centre of its starting section.");
                const auto check_axis=[&](app::PrimitivePropertiesDialog* dialog) {
                    const auto& edges=view->transient_edges();
                    const auto first=std::ranges::find_if(edges,[](const auto& e){return e.reference.semantic_key=="preview:twist:start";});
                    const auto last=std::ranges::find_if(edges,[](const auto& e){return e.reference.semantic_key=="preview:twist:end";});
                    const auto* shown=operation_axis(dialog->pending_value().feature_id);
                    check(first!=edges.end()&&last!=edges.end()&&shown,"Twisted Sheet axis or section preview is missing.");
                    const auto center=[](const auto& edge) {const auto a=edge.points.at(0),b=edge.points.at(2);return kernel::Vec3{(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2};};
                    const auto from=center(*first),to=center(*last);
                    const double length=std::hypot(to.x-from.x,to.y-from.y,to.z-from.z);
                    check(length>1e-7&&std::hypot(shown->point.x-from.x,shown->point.y-from.y,shown->point.z-from.z)<1e-7,
                        "Twisted Sheet axis does not pass through its section centre.");
                    check(std::hypot(shown->direction.x-(to.x-from.x)/length,shown->direction.y-(to.y-from.y)/length,shown->direction.z-(to.z-from.z)/length)<1e-7,
                        "Twisted Sheet axis does not follow the placed strip direction.");
                };
                check_axis(twist);
                const auto initial_width=width->value();
                const auto choose=[&](const char* name) {
                    auto* button=twist->findChild<QPushButton*>(name);
                    check(button&&button->isVisible()&&button->isEnabled(),"Missing twist anchor");
                    button->click();flush();
                    check(button->isChecked(),"Twist anchor did not stay selected");
                    check_axis(twist);
                };
                choose("twistedSheetMidpoint");
                check(width->isEnabled(),"Midpoint twist width should be editable");
                width->setValue(initial_width*.5);flush();check_axis(twist);
                check(std::abs(twist->pending_value().twisted_sheet.width-initial_width*.5)<1e-6,
                    "Twist midpoint ignored width");
                choose("twistedSheetOtherEndpoint");
                check(!width->isEnabled()&&std::abs(width->value()-initial_width)<1e-6,"Twist did not inherit edge width");
                choose("twistedSheetFirstEndpoint");
                for(double length:{75.,110.,100.}) {
                    twist->findChild<QDoubleSpinBox*>("twistedSheetLength")->setValue(length);flush();check_axis(twist);
                }
                const auto dimension_candidate=[&](const std::string& owner,const std::string& key) {
                    viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
                    candidate.owner_id=owner;candidate.semantic_key="parameter:"+key;candidate.instance_path=active_path;
                    for(std::size_t i=0;i<10000;++i) {
                        candidate.geometry_index=i;
                        const auto dimension=view->dimension_source(candidate);if(!dimension)break;
                        if(dimension->reference.owner_id==candidate.owner_id&&dimension->reference.semantic_key==candidate.semantic_key)
                            return candidate;
                    }
                    throw std::runtime_error("Twisted Sheet View parameter is missing.");
                };
                const auto open_view_parameter=[&](const viewer::ViewerCandidate& candidate) {
                    view->fit_all();flush();
                    const auto at=view->candidate_dimension_label_position(candidate);
                    check(at.has_value(),"Twisted Sheet parameter has no visible label position.");
                    QMouseEvent double_click(QEvent::MouseButtonDblClick,QPointF(*at),QPointF(view->mapToGlobal(*at)),
                        Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&double_click);flush();
                };
                for(const auto& [key,value]:std::vector<std::pair<std::string,double>>{{"length",85},{"angle",60},{"length",105},{"angle",120},{"length",100},{"angle",90}}) {
                    open_view_parameter(dimension_candidate(twist->pending_value().id,key));
                    auto* edit=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(edit,"Twisted Sheet inline parameter editor is missing.");
                    edit->setText(QString::number(value));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(edit,&enter);flush();
                    check(std::abs((key=="length"?twist->pending_value().twisted_sheet.length:twist->pending_value().twisted_sheet.angle_degrees)-value)<1e-7,
                        "Twisted Sheet View edit did not update its pending parameter.");
                    check_axis(twist);
                }
                for(int index:{1,0,1,0}) {
                    open_view_parameter(dimension_candidate(twist->pending_value().id,"twist_direction"));
                    auto* selector=view->findChild<QComboBox*>("inlineTwistDirectionEdit");
                    if(!selector) {
                        const auto candidate=dimension_candidate(twist->pending_value().id,"twist_direction");
                        const auto at=view->candidate_dimension_label_position(candidate);
                        std::cerr<<"Missing Twist selector context="<<context<<" expected owner="<<candidate.owner_id
                            <<" path="<<candidate.instance_path<<" index="<<candidate.geometry_index<<std::endl;
                        if(const auto source=view->dimension_source(candidate))std::cerr<<"Twist source path="<<source->reference.instance_path<<std::endl;
                        if(at)for(const auto& hit:view->selection_candidates_at(QPointF(*at)))
                            std::cerr<<"Twist label candidate kind="<<static_cast<int>(hit.kind)<<" owner="<<hit.owner_id
                                <<" key="<<hit.semantic_key<<" path="<<hit.instance_path<<std::endl;
                    }
                    check(selector,"Twisted Sheet L/R selector is missing.");
                    selector->setCurrentIndex(index);QMetaObject::invokeMethod(selector,"activated",Qt::DirectConnection,Q_ARG(int,index));
                    selector->hidePopup();flush();
                    check(twist->pending_value().twisted_sheet.reverse==(index==1),"Twisted Sheet L/R selection did not update the draft.");
                    const auto candidate=dimension_candidate(twist->pending_value().id,"twist_direction");
                    const auto dimension=view->dimension_source(candidate);
                    check(dimension&&dimension->display_text_override.ends_with(index==1?"L":"R"),"Twisted Sheet direction label is stale.");
                    check_axis(twist);
                }
                window.grab().save(QString::fromStdString(document::path_to_utf8((directory/(context?"twist-attached-context.png":"twist-attached-profile.png")))));
                check(window.execute_console_command("documents").data==before_creation,"Twisted Sheet draft View edits changed the document.");
                std::cout<<"Twisted Sheet draft View edits passed, context="<<context<<std::endl;
                if(context) {
                    twist->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                    check(view->transient_edges().empty(),
                        "Assembly-context Twisted Sheet Cancel retained its preview.");
                    check(window.execute_console_command("documents").data==before_creation,"Twisted Sheet Cancel changed the document.");
                } else {
                const auto twist_id=twist->pending_value().id;
                twist->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(view->transient_edges().empty(),"Twisted Sheet OK retained its transient preview.");
                view->fit_all();flush();
                std::optional<QPointF> twist_hit;
                const auto dot=[](kernel::Vec3 x,kernel::Vec3 y) {
                    return x.x*y.x+x.y*y.y+x.z*y.z;
                };
                const auto sub=[](kernel::Vec3 x,kernel::Vec3 y) {
                    return kernel::Vec3{x.x-y.x,x.y-y.y,x.z-y.z};
                };
                const auto project=[&](kernel::Vec3 point) -> std::optional<QPointF> {
                    const auto center=view->ray_at({view->width()*.5,view->height()*.5});
                    if(!center)return {};
                    const auto hit=[&](QPointF screen) -> std::optional<kernel::Vec3> {
                        const auto ray=view->ray_at(screen);if(!ray)return {};
                        const double denominator=dot(ray->second,center->second);
                        if(std::abs(denominator)<1e-12)return {};
                        const double t=dot(sub(point,ray->first),center->second)/denominator;
                        return kernel::Vec3{ray->first.x+t*ray->second.x,
                            ray->first.y+t*ray->second.y,ray->first.z+t*ray->second.z};
                    };
                    const auto origin=hit({0,0}),right=hit({100,0}),down=hit({0,100});
                    if(!origin||!right||!down)return {};
                    const auto u=sub(*right,*origin),v=sub(*down,*origin),r=sub(point,*origin);
                    const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),det=uu*vv-uv*uv;
                    if(std::abs(det)<1e-12)return {};
                    return QPointF(100*(dot(r,u)*vv-dot(r,v)*uv)/det,
                        100*(dot(r,v)*uu-dot(r,u)*uv)/det);
                };
                for(const auto& shown:view->mesh().edges) {
                    if(shown.reference.owner_id!=twist_id&&shown.display_owner_id!=twist_id)continue;
                    for(std::size_t point=1;point<shown.points.size()&&!twist_hit;++point) {
                        const auto& a=shown.points[point-1];const auto& b=shown.points[point];
                        const auto pixel=project({(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2});
                        if(!pixel||!view->rect().contains(pixel->toPoint()))continue;
                        const auto candidates=view->selection_candidates_at(*pixel);
                        if(!candidates.empty()&&
                                candidates.front().kind==viewer::CandidateKind::Container&&
                                candidates.front().owner_id==twist_id&&
                                candidates.front().instance_path==active_path)
                            twist_hit=*pixel;
                    }
                }
                check(twist_hit.has_value(),"Twisted Sheet is absent from the ordinary View picker.");
                const auto send_click=[&](Qt::MouseButton button) {
                    for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent event(type,*twist_hit,*twist_hit,
                            QPointF(view->mapToGlobal(twist_hit->toPoint())),
                            type==QEvent::MouseMove?Qt::NoButton:button,
                            type==QEvent::MouseButtonPress?button:Qt::NoButton,
                            Qt::NoModifier);
                        QApplication::sendEvent(view,&event);flush();
                    }
                };
                send_click(Qt::LeftButton);
                auto* twist_tree=window.findChild<QTreeWidget*>("documentTree");
                check(twist_tree&&twist_tree->currentItem()&&
                        twist_tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==twist_id,
                    "Twisted Sheet View selection did not synchronize its Tree row.");
                check(view->container_inspection_wire().empty(),
                    "Twisted Sheet single-click exposed parameter inspection.");
                bool menu_seen=false,properties_seen=false;
                QTimer::singleShot(0,[&] {
                    if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                        menu_seen=menu->objectName()==QStringLiteral("partHistoryMenu");
                        properties_seen=std::ranges::any_of(menu->actions(),[](const auto* action) {
                            return action->text().contains(QObject::tr("Vlastnosti"));
                        });
                        menu->close();
                    }
                });
                for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,*twist_hit,*twist_hit,
                        QPointF(view->mapToGlobal(twist_hit->toPoint())),Qt::RightButton,
                        type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,
                        Qt::NoModifier);
                    QApplication::sendEvent(view,&event);flush();
                }
                check(menu_seen&&properties_seen,
                    "Twisted Sheet View context menu has no Properties action.");
                QMouseEvent double_click(QEvent::MouseButtonDblClick,*twist_hit,*twist_hit,
                    QPointF(view->mapToGlobal(twist_hit->toPoint())),
                    Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&double_click);flush();
                check(!view->container_inspection_wire().empty(),
                    "Twisted Sheet View double-click did not open parameter inspection.");
                for(const auto& [key,value]:std::vector<std::pair<std::string,double>>{{"length",120},{"angle",60},{"twist_direction",1}}) {
                    std::cout<<"Twisted Sheet inspection edit: "<<key<<std::endl;
                    window.show_parameter_dimensions(twist_id);flush();
                    const double before=*view->candidate_dimension_value(dimension_candidate(twist_id,key));
                    open_view_parameter(dimension_candidate(twist_id,key));
                    if(key=="twist_direction") {
                        auto* selector=view->findChild<QComboBox*>("inlineTwistDirectionEdit");check(selector,"Inspection L/R selector is missing.");
                        selector->setCurrentIndex(1);QMetaObject::invokeMethod(selector,"activated",Qt::DirectConnection,Q_ARG(int,1));selector->hidePopup();flush();
                    } else {
                        auto* editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor,"Inspection numeric editor is missing.");
                        editor->setText(QString::number(value));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
                    }
                    check(std::abs(*view->candidate_dimension_value(dimension_candidate(twist_id,key))-value)<1e-7,"Twisted Sheet inspection edit did not commit.");
                    for(bool redo:{false,true,false}) {
                        window.findChild<QAction*>(redo?"redoAction":"undoAction")->trigger();flush();
                        window.show_parameter_dimensions(twist_id);flush();
                        check(std::abs(*view->candidate_dimension_value(dimension_candidate(twist_id,key))-(redo?value:before))<1e-7,"Twisted Sheet View edit Undo/Redo changed its value.");
                    }
                }
                check(window.finish_parameter_dimensions(),
                    "Twisted Sheet parameter inspection did not close.");flush();
                const auto twist_row=[&]() -> QTreeWidgetItem* {
                    auto* tree=window.findChild<QTreeWidget*>("documentTree");
                    for(QTreeWidgetItemIterator item(tree);*item;++item)
                        if((*item)->data(0,Qt::UserRole).toString().toStdString()==twist_id)return *item;
                    throw std::runtime_error("Twisted Sheet is absent from Tree after inspection.");
                };
                window.show_tree_item_properties(twist_row());flush();
                const auto before_reopen=window.execute_console_command("documents").data;
                app::PrimitivePropertiesDialog* reopened{};
                for(auto* item:window.findChildren<QDialog*>())
                    if(auto* candidate=dynamic_cast<app::PrimitivePropertiesDialog*>(item);
                            candidate&&candidate->isVisible())reopened=candidate;
                check(reopened&&reopened->findChild<QDoubleSpinBox*>("twistedSheetWidth"),
                    "Twisted Sheet Properties did not reopen from its Tree row.");
                check_axis(reopened);
                reopened->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                check(window.execute_console_command("documents").data==before_reopen,"Twisted Sheet reopened Cancel changed the document.");
                std::cout<<"Twisted Sheet reopened Cancel passed"<<std::endl;
                window.show_tree_item_properties(twist_row());flush();
                reopened=nullptr;
                for(auto* item:window.findChildren<QDialog*>())
                    if(auto* candidate=dynamic_cast<app::PrimitivePropertiesDialog*>(item);candidate&&candidate->isVisible())reopened=candidate;
                check(reopened,"Twisted Sheet no-op Properties did not reopen.");
                reopened->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(window.execute_console_command("documents").data==before_reopen,"Unchanged Twisted Sheet OK changed the document.");
                window.findChild<QAction*>("undoAction")->trigger();flush();
                check(std::ranges::none_of(view->mesh().triangle_references,[&](const auto& face) {
                        return face.owner_id==twist_id;
                    }),"Undo retained the Twisted Sheet result.");
                }
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TWISTED_SHEET_ONLY"))continue;
            auto* sheet_toolbar=window.findChild<QToolBar*>("toolsToolbar");
            const auto separated=[&](const char* first,const char* last) {
                bool seen=false,separator=false;
                if(sheet_toolbar)for(const auto* action:sheet_toolbar->actions()) {
                    if(action->objectName()==first)seen=true;
                    else if(seen&&action->isSeparator())separator=true;
                    else if(action->objectName()==last)return seen&&separator;
                }
                return false;
            };
            check(separated("sheetMetalPropertiesAction","sheetFromBodyAction")&&
                separated("sheetTransitionAction","sheetCutAction")&&separated("sheetCutAction","unbendAction")&&
                separated("bendBackAction","sheetDxfAction")&&separated("sheetDxfAction","insertSymbolAction"),
                "Sheet Metal toolbar does not separate Properties, Revolved Sheet, Sheet Cut and Bend Back.");
            if(!context) {
                QImage icons(720,135,QImage::Format_ARGB32);icons.fill(window.palette().color(QPalette::Window));
                QPainter painter(&icons);painter.setPen(window.palette().color(QPalette::WindowText));
                int column=0;
                for(const auto* name:{"flatAction","bendAction","sheetRevolutionAction","sheetCutAction","unbendAction","bendBackAction"}) {
                    const auto* action=window.findChild<QAction*>(name);check(action&&!action->icon().isNull(),"Sheet command icon is missing.");
                    painter.drawPixmap(column*120+36,5,action->icon().pixmap(48,48));
                    painter.drawPixmap(column*120+48,65,action->icon().pixmap(24,24));
                    painter.drawText(QRect(column*120,100,120,28),Qt::AlignCenter,action->text());++column;
                }
                painter.end();icons.save(QString::fromStdString(document::path_to_utf8((directory/"sheet-command-icons.png"))));
                auto* piping=window.findChild<QAction*>("applicationModeAction4");
                check(piping&&!piping->isVisible(),"Retired Piping mode is still visible.");
            }
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"Missing sheet state workspace.");
            const auto inspect_wire=[&] {
                window.show_parameter_dimensions(feature.id);flush();
                check(!view->container_inspection_wire().empty(),"Sheet inspection has no authored wire.");
                nlohmann::json points=nlohmann::json::array();
                for(const auto& edge:view->container_inspection_wire())for(const auto& point:edge.points)
                    points.push_back({point.x,point.y,point.z});
                check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& d) {
                    return d.reference.owner_id==path_sketch_id;
                }),"Sheet inspection lost authored dimensions.");
                QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
                QApplication::sendEvent(view,&escape);flush();
                check(view->container_inspection_wire().empty(),"Sheet inspection retained its wire after Escape.");
                return points;
            };
            const auto authored_wire=inspect_wire();
            const auto tree_path=[](QTreeWidgetItem* row) {
                std::string path;
                for(;row&&path.empty();row=row->parent())path=row->data(0,Qt::UserRole+1).toString().toStdString();
                return path;
            };
            auto* unfold_action=window.findChild<QAction*>("unbendAction");auto* back_action=window.findChild<QAction*>("bendBackAction");
            check(unfold_action&&back_action,"Missing sheet state toolbar actions.");
            const auto dialog=[&]() -> app::SheetStateDialog* {
                for(auto* item:window.findChildren<QDialog*>())if(auto* d=dynamic_cast<app::SheetStateDialog*>(item);d&&d->isVisible())return d;
                return nullptr;
            };
            const auto click=[&](QPointF point,Qt::MouseButton button) {
                for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,point,point,QPointF(view->mapToGlobal(point.toPoint())),
                        type==QEvent::MouseMove?Qt::NoButton:button,type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);flush();
                }
            };
            const auto hit=[&]() -> std::optional<QPointF> {
                for(int y=5;y<view->height();y+=7)for(int x=5;x<view->width();x+=7)
                    if(const auto candidates=view->selection_candidates_at({double(x),double(y)});!candidates.empty()) {
                        for(const auto& candidate:candidates)check(candidate.instance_path==active_path,"Sheet state offered a passive Assembly occurrence.");
                        return QPointF(x,y);
                    }
                return {};
            };
            unfold_action->trigger();flush();check(dialog(),"Unbend did not open its internal dialog.");
            check(dialog()->parentWidget()==&window&&dialog()->windowFlags().testFlag(Qt::SubWindow),"Unbend opened outside the internal properties contract.");
            check(!dialog()->findChild<QPushButton*>("containerOriginSelectionButton"),"Sheet state incorrectly requested an Origin placement reference.");
            dialog()->findChild<QCheckBox*>("sheetStateIndividual")->setChecked(true);flush();
            view->set_selection_filter(viewer::SelectionFilter::Axes);check(!hit(),"Unbend bypassed the axes-only user filter.");
            view->set_selection_filter(viewer::SelectionFilter::All);view->fit_all();flush();
            QTreeWidgetItem* source_row{};
            for(QTreeWidgetItemIterator item(tree);*item;++item)if((*item)->data(0,Qt::UserRole+3)=="part-container"&&
                (*item)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&tree_path(*item)==active_path) {source_row=*item;break;}
            check(source_row,"Sheet source has no editable Tree row.");
            for(bool selected:{true,false}) {
                tree->clearSelection();tree->setCurrentItem(source_row);source_row->setSelected(true);flush();
                check(dialog()->selected().empty()!=selected,"Tree selection did not toggle the exact active source region.");
            }
            const auto offered=hit();check(offered.has_value(),"Unbend has no common View candidate.");
            click(*offered,Qt::LeftButton);check(dialog()->selected()==std::vector<std::string>{feature.id},"View click did not select the source region.");
            click(*offered,Qt::LeftButton);check(dialog()->selected().empty(),"Second View click did not remove the source region.");
            click(*offered,Qt::LeftButton);click(*offered,Qt::MiddleButton);check(!dialog()->selecting()&&!dialog()->selected().empty(),"Short MMB committed or erased the sheet selection.");
            dialog()->reject();flush();check(!dialog(),"Cancel left the sheet state command active.");
            unfold_action->trigger();flush();check(dialog(),"Cannot restart Unbend after Cancel.");
            dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Unbend OK failed to commit.");
            check(std::ranges::any_of(view->mesh().axes,[&](const auto& axis){return axis.reference.instance_path==active_path&&axis.reference.semantic_key.starts_with("sheet-bend-line:from:");}),"View did not receive the active bend line.");
            window.grab().save(QString::fromStdString(document::path_to_utf8((fixture/"sheet-state-bend-line.png"))));
            auto* selection_action=window.findChild<QAction*>("viewSelectionAction");
            check(selection_action,"Missing ordinary View Selection action.");
            check(selection_action->isChecked(),"Unbend did not restore ordinary View Selection.");
            view->fit_all();flush();
            QTreeWidgetItem* edited{};
            for(QTreeWidgetItemIterator item(tree);*item;++item)if((*item)->data(0,Qt::UserRole+3)=="part-container"&&
                tree_path(*item)==active_path&&(*item)->text(0).contains(unfold_action->text())) {edited=*item;break;}
            check(edited,"Unbend has no editable history row.");
            const auto state_id=edited->data(0,Qt::UserRole).toString().toStdString();
            check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& face) {
                    return face.instance_path==active_path&&face.owner_id==state_id&&
                        face.display_owner_id==feature.id;
                }),"Unbend View geometry lost its authored display owner.");
            bool authored_offered=false;std::optional<QPointF> authored_hit;
            for(int y=5;y<view->height();y+=7)for(int x=5;x<view->width();x+=7)
                for(const auto& candidate:view->selection_candidates_at({double(x),double(y)}))
                    if(candidate.kind==viewer::CandidateKind::Container&&candidate.instance_path==active_path) {
                        check(candidate.owner_id!=state_id,"Unbend is selectable as an ordinary View Container.");
                        authored_offered|=candidate.owner_id==feature.id;
                        if(candidate.owner_id==feature.id&&!authored_hit)authored_hit=QPointF(x,y);
                    }
            check(authored_offered,"The authored sheet feature is not selectable through Unbend geometry.");
            check(authored_hit.has_value(),"Cannot locate the unfolded authored feature for double-click.");
            QMouseEvent unfolded_double_click(QEvent::MouseButtonDblClick,*authored_hit,
                *authored_hit,QPointF(view->mapToGlobal(authored_hit->toPoint())),
                Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(view,&unfolded_double_click);flush();
            check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& dimension) {
                    return dimension.reference.owner_id==path_sketch_id;
                }),"Double-click lost authored dimensions of an unfolded sheet feature.");
            window.grab().save(QString::fromStdString(document::path_to_utf8((fixture/"authored-wire-unfolded.png"))));
            check(inspect_wire()==authored_wire,"Unbend moved the authored inspection wire.");
            // Parameter inspection rebuilt the Tree. Reacquire the state row
            // by persisted identity rather than using its retired UI pointer.
            edited=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="part-container"&&
                (*it)->data(0,Qt::UserRole).toString().toStdString()==state_id&&tree_path(*it)==active_path){edited=*it;break;}
            check(edited,"Unbend disappeared from Tree after parameter inspection.");
            window.show_tree_item_properties(edited);flush();
            check(dialog(),"Unbend editing did not reopen the shared dialog.");
            check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& face){return face.instance_path==active_path&&face.owner_id==feature.id;}),
                "Unbend editing did not display the real folded input.");
            dialog()->reject();flush();
            back_action->trigger();flush();check(dialog(),"Bend Back did not open.");
            dialog()->findChild<QCheckBox*>("sheetStateIndividual")->setChecked(true);flush();
            const auto unfolded_hit=hit();check(unfolded_hit.has_value(),"Derived Unbend geometry cannot select its source for Bend Back.");
            click(*unfolded_hit,Qt::LeftButton);check(dialog()->selected()==std::vector<std::string>{feature.id},"Derived source ancestry was lost in View selection.");
            window.grab().save(QString::fromStdString(document::path_to_utf8((fixture/"sheet-state-properties.png"))));
            QMouseEvent middle(QEvent::MouseButtonDblClick,*unfolded_hit,QPointF(view->mapToGlobal(unfolded_hit->toPoint())),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            QApplication::sendEvent(view,&middle);flush();check(!dialog(),"Bend Back middle-button double-click did not commit.");
            check(inspect_wire()==authored_wire,"Bend Back changed the authored inspection wire.");
            check(std::ranges::none_of(view->mesh().axes,[&](const auto& axis){return axis.reference.instance_path==active_path&&axis.reference.semantic_key.starts_with("sheet-bend-line:from:");}),"View retained a flat bend line after Bend Back.");
            check(window.active_occurrence_path_for_test()==active_path,"Sheet state changed the active occurrence.");
            if(context)check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& face){return face.instance_path==passive_path;}),"Sheet state hid the passive Assembly context.");
            // The selected Unbend is followed by a live Bend Back. Creating a
            // Family draft must neither require the last history row nor alter it.
            const auto before_family=window.execute_console_command("documents").data;
            const auto family_calls=kernel::body_calculation_count.load();
            QElapsedTimer family_timer;family_timer.start();
            const auto open_flat_variant=[&]() {
                QTreeWidgetItem* row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="part-container"&&
                    (*it)->data(0,Qt::UserRole).toString().toStdString()==state_id&&tree_path(*it)==active_path){row=*it;break;}
                check(row,"Unbend row disappeared before creating a flat variant");tree->scrollToItem(row);flush();
                bool offered=false;
                QTimer::singleShot(0,&window,[&] {
                    if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                        for(auto* entry:menu->actions())if(entry->objectName()=="createUnbendFamilyVariantAction") {
                            offered=entry->isEnabled()&&!entry->icon().isNull();menu->setActiveAction(entry);
                            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;
                        }menu->close();
                    }
                });
                tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();
                check(offered,"Non-final Unbend has no flat variant context action");
                auto* family=dynamic_cast<app::FamilyTableDialog*>(window.findChild<QDialog*>("familyTableDialog"));
                check(family&&family->isVisible(),"Flat variant did not open the shared Family Table");
                auto* table=family->findChild<QTableWidget*>("familyTableTable");
                check(table->item(1,1)->text()=="source_flat"&&table->currentRow()==1,"Flat variant did not use the filename/suffix or select the draft row");
                auto* enabled=qobject_cast<QComboBox*>(table->cellWidget(1,4));
                check(enabled&&enabled->currentData().toString()=="yes","Draft did not enable the selected Unbend");
                return family;
            };
            auto* family=open_flat_variant();
            check(kernel::body_calculation_count.load()==family_calls&&window.execute_console_command("documents").data==before_family,
                "Opening a flat variant draft calculated or committed material");
            family->reject();flush();
            check(window.execute_console_command("documents").data==before_family,"Flat variant Cancel changed the document");
            family=open_flat_variant();family->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!window.findChild<QDialog*>("familyTableDialog")&&kernel::body_calculation_count.load()==family_calls,
                "Flat variant OK failed or calculated material");
            const auto stored=window.execute_console_command(QString::fromStdString(commands::Json{{"command","document.family.get"},
                {"arguments",{{"document",part.document_id}}}}.dump()));
            check(stored.ok&&stored.data.at("table").at("instances")[0].at("name")=="source_flat",
                "Flat variant OK did not store the prepared row");
            std::cout<<"Flat variant GUI (Assembly context="<<context<<"): menu, two drafts, Cancel and OK "
                <<family_timer.elapsed()<<" ms, zero material calculations\n";
            // Fixture teardown must not enter the unrelated unsaved-document prompt.
            window.hide();flush();
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TWISTED_SHEET_ONLY")) {
            std::cout<<"Twisted Sheet GUI: attached axis, repeated View length/angle/L/R edits, Part and Assembly Cancel/OK passed\n";
            return 0;
        }
        {
            auto part=document::PartDocument::load(gui_verification_paths().fixtures / "sheet/tilted-cone-with-bends.prtz");
            auto unbend=document::PartDocument::create_sketch_container();unbend.feature_kind=document::FeatureKind::Unbend;unbend.name="Rozvinout";
            part.insert_history_entry(document::PartHistoryKind::Feature,unbend.id);part.history.push_back(unbend);
            kernel::OcctKernel kernel;const auto calculated=workspace::calculate_part_with_resolved_references(kernel,part);
            check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Cannot calculate the tilted-cone GUI fixture.");
            const auto rotation=std::ranges::find_if(part.history,[](const auto& f){return f.revolution.sheet_metal;});
            check(rotation!=part.history.end(),"Tilted cone has no source feature.");
            const auto fixture=directory/"sheet-state-cone";std::filesystem::create_directories(fixture);
            const auto path=fixture/"tilted-cone.prtz";part.save(path,calculated);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(fixture)));window.resize(1200,850);window.show();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Cannot open the tilted-cone GUI fixture.");flush();
            check(activate_test_body(application,window,part.body_history.bodies().front().scope.id),"Cannot activate the tilted-cone body.");flush();
            window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"Missing tilted-cone View.");
            view->fit_all();flush();
            const auto rotation_visible=[&] {return std::ranges::any_of(view->mesh().axes,[&](const auto& a){return a.reference.owner_id==rotation->id&&a.reference.semantic_key=="axis:primary";});};
            check(!rotation_visible(),"Unfolded cone displays its rotation axis.");
            check(std::ranges::count_if(view->mesh().axes,[](const auto& a){return a.reference.semantic_key.starts_with("sheet-bend-line:from:");})==3,"Unfolded model is missing one of its three bend lines.");
            window.grab().save(QString::fromStdString(document::path_to_utf8((fixture/"tilted-cone-unfolded.png"))));
            window.findChild<QAction*>("showAxesAction")->setChecked(true);flush();
            const auto key="sheet-bend-line:from:"+rotation->id+":";
            const auto axis=std::ranges::find_if(view->mesh().axes,[&](const auto& a){return a.reference.semantic_key.starts_with(key);});
            check(axis!=view->mesh().axes.end(),"Missing cone development generator");
            const auto generator=*axis;
            const auto revision=window.execute_console_command("documents").data;
            for(bool cut:{true,false}) {
                if(!cut){window.findChild<QAction*>("applicationModeAction0")->trigger();flush();}
                auto* action=window.findChild<QAction*>(cut?"sheetCutAction":"extrusionAction");
                check(action&&action->isEnabled(),"Missing cut or extrusion in developed sheet");
                action->trigger();flush();
                app::PrimitivePropertiesDialog* properties{};
                for(auto* item:window.findChildren<QDialog*>())
                    if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(item);p&&p->isVisible())properties=p;
                check(properties&&properties->pending_value().extrusion.sheet_cut==cut,"Missing placement dialog");
                view->fit_all();flush();
                const auto a=view->ray_at({0,0})->first,b=view->ray_at({100,0})->first,c=view->ray_at({0,100})->first;
                const auto u=kernel::dimension_scale(kernel::dimension_sub(b,a),.01),v=kernel::dimension_scale(kernel::dimension_sub(c,a),.01);
                const auto d=kernel::dimension_sub(generator.point,a);
                const auto dot=[](auto p,auto q){return kernel::dimension_dot(p,q);};
                const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),det=uu*vv-uv*uv;
                const QPointF at((dot(d,u)*vv-dot(d,v)*uv)/det,(dot(d,v)*uu-dot(d,u)*uv)/det);
                const auto click=[&](Qt::MouseButton button) {
                    for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),type==QEvent::MouseMove?Qt::NoButton:button,
                            type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
                    }
                };
                for(bool face:{true,false}) {
                    const auto candidates=view->selection_candidates_at(at);
                    const auto selected=std::ranges::find_if(candidates,[&](const auto& candidate){
                        return candidate.owner_id==unbend.id&&(face?candidate.kind==viewer::CandidateKind::Face:
                            candidate.semantic_key==generator.reference.semantic_key);
                    });
                    check(selected!=candidates.end(),face?"Cannot pick Unbend face":"Cannot pick cone development line after face");
                    for(auto i=candidates.begin();i!=selected;++i)click(Qt::RightButton);
                    click(Qt::LeftButton);
                    const auto pending=properties->pending_value();
                    check(std::ranges::any_of(pending.placement.references,[&](const auto& ref){
                        return ref.owner_id==unbend.id&&(ref.semantic_key==selected->semantic_key||
                            (!face&&ref.semantic_key=="sheet-opposite:"+selected->semantic_key));
                    }),face?"Incorrect Unbend face identity":"Incorrect Unbend generator identity");
                }
                properties->reject();flush();
                check(window.execute_console_command("documents").data==revision,"Placement Cancel modified sheet history");
            }
            window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
            window.findChild<QAction*>("bendBackAction")->trigger();flush();
            app::SheetStateDialog* dialog{};
            for(auto* item:window.findChildren<QDialog*>())if(auto* candidate=dynamic_cast<app::SheetStateDialog*>(item);candidate&&candidate->isVisible())dialog=candidate;
            check(dialog&&!dialog->findChild<QCheckBox*>("sheetStateIndividual")->isChecked(),"Bend Back did not default to processing all regions.");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(rotation_visible(),"Bend Back did not restore the cone rotation axis in View.");
            view->fit_all();flush();window.grab().save(QString::fromStdString(document::path_to_utf8((fixture/"tilted-cone-folded.png"))));
            window.hide();flush();
        }
        std::cout<<"Sheet state GUI: Part and repeated Assembly occurrences, common picking/filter, toggle, MMB, Cancel and OK passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"Sheet state GUI: "<<error.what()<<'\n';return 1;}
}

} // namespace zima::app
