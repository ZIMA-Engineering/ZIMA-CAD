#include "model_tree.hpp"
#include "assembly_reference_packet_verification.hpp"
#include "assembly_navigation_ui_verification.hpp"
#include "assembly_workspace_window.hpp"
#include "application_settings.hpp"
#include "drawing_window.hpp"
#include "directory_metadata.hpp"
#include "file_entry_geometry.hpp"
#include "primitive_properties_dialog.hpp"
#include "sketch_properties_dialog.hpp"
#include "construction_properties_dialog.hpp"
#include "sweep_placement_dialog.hpp"
#include "loft_dialog.hpp"
#include "mech_keyway_parameter_panel.hpp"
#include "assembly_curve_reference.hpp"
#include "assembly_scene_reference.hpp"
#include "component_properties_dialog.hpp"
#include "derived_copy_dialog.hpp"
#include "authored_feature_wire.hpp"
#include "mechanism_motion_controller.hpp"
#include "tree_reference_state.hpp"
#include "boundary_surface_dialog.hpp"
#include "surface_intersection_dialog.hpp"
#include "surface_sewing_dialog.hpp"
#include "surface_trim_dialog.hpp"
#include "surface_thicken_dialog.hpp"
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/derived_copy_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/ui/operation_activity.hpp>
#include <zima/assembly/component_placement_context.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/viewer/mesh_view.hpp>
#include "mechanism_player.hpp"
#include "fem_condition_dialog.hpp"
#include <zima/viewer/shading.hpp>
#include "../tests/shading_reference.hpp"
#include "../tests/placement_index_reference.hpp"
#include "../tests/gui_profile_fixture.hpp"
#include <zima/document/viewer_packet_json.hpp>
#include <unordered_map>
#include <QApplication>
#include <QCursor>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QMessageBox>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuaternion>
#include <QTimer>
#include <QVariantAnimation>
#include <QScopeGuard>
#include <QAction>
#include <QShortcutEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QProgressBar>
#include <QRegularExpression>
#include <QPointer>
#include <QFileInfo>
#include <QFile>
#include <QKeyEvent>
#include <QMenu>
#include <QTabBar>
#include <QThreadPool>
#include <QThread>
#include <QTreeWidget>
#include <QTableWidget>
#include <QSettings>
#include <QTemporaryDir>
#include <QAbstractItemDelegate>
#include <QToolButton>
#include <QToolBar>
#include <QComboBox>
#include <QCheckBox>
#include <QWindow>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <numeric>

namespace zima::app {
namespace {
#include "component_removal_ui_verification.inc"
#include "robot_joint_ui_verification.inc"
#include "assembly_existing_properties_ui_verification.inc"
#include "standalone_part_properties_performance.inc"
#include "assembly_ordinary_selection_performance.inc"
#include "assembly_picking_performance.inc"
#include "assembly_reference_entry_performance.inc"
#include "assembly_sketch_performance.inc"
#include "assembly_drag_history_performance.inc"
#include "assembly_part_hole_refresh_performance.inc"
class NavigationPaintCounter final : public QObject {
public:
    std::size_t paints{};
    bool eventFilter(QObject*,QEvent* event) override {
        if(event->type()==QEvent::Paint)++paints;
        return false;
    }
};
void verify_assembly_lifecycle(QApplication& application,AssemblyWorkspaceWindow& window,viewer::MeshView& view) {
    const auto copy=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_WRITE_COPY");
    if(copy.isEmpty())return;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto directory=QFileInfo(copy).canonicalFilePath();
    check(!directory.isEmpty()&&QDir::fromNativeSeparators(directory).contains("/build/verification/",Qt::CaseInsensitive)&&
        QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalPath()==directory,
        "Lifecycle writes require an explicitly selected private verification copy");
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();view.repaint();view.makeCurrent();view.context()->functions()->glFinish();view.doneCurrent();};
    const auto measure=[&](const char* label,auto operation) {
        QThreadPool::globalInstance()->waitForDone();
        QElapsedTimer timer;timer.start();operation();flush();
        std::cout<<"Assembly lifecycle "<<label<<" ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    };
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* tabs=window.findChild<QTabBar*>("documentTabs");
    check(tree&&tabs,"Missing lifecycle Tree/tabs");
    const auto top_id=tabs->tabData(tabs->currentIndex());
    const auto camera=view.camera_state();const auto calculations=kernel::body_calculation_count.load();
    const auto triangles=view.mesh().triangles.size();
    std::set<std::string> paths;
    for(const auto& face:view.mesh().triangle_references)if(!face.instance_path.empty())paths.insert(face.instance_path);
    QString path;
    for(QTreeWidgetItemIterator it(tree);*it&&path.isEmpty();++it) {
        const auto candidate=(*it)->data(0,Qt::UserRole+1).toString();
        if(candidate.isEmpty())continue;
        const auto decoded=assembly::InstancePath::decode(candidate.toStdString());
        if(decoded.occurrence_ids.size()==1&&(*it)->data(0,Qt::UserRole).toString().toStdString()==decoded.occurrence_ids.back()&&
            std::ranges::any_of(paths,[&](const auto& visible){return visible.starts_with(candidate.toStdString());}))path=candidate;
    }
    check(!path.isEmpty(),"No displayed immediate component for visibility timing");
    for(bool hide:{true,false}) {
        QTreeWidgetItem* row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole+1).toString()==path&&(*it)->data(0,Qt::UserRole).toString().toStdString()==
                assembly::InstancePath::decode(path.toStdString()).occurrence_ids.back()){row=*it;break;}
        check(row,"Visibility timing row missing");
        for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
        tree->scrollToItem(row);flush();bool invoked=false;
        measure(hide?"hide-component":"show-component",[&] {
            QTimer::singleShot(0,&window,[&] {
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* action:menu->actions())if(action->text()==QObject::tr(hide?"Skrýt":"Zobrazit")) {
                    invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);return;
                }
                menu->close();
            });
            tree->customContextMenuRequested(tree->visualItemRect(row).center());
        });
        check(invoked,"Visibility timing did not invoke the real menu action");
        check(hide?view.mesh().triangles.size()<triangles:view.mesh().triangles.size()==triangles,
            "Visibility timing left unexpected geometry");
        check(view.camera_state()==camera,"Visibility timing moved the camera");
    }
    auto* save=window.findChild<QAction*>("saveDocumentAction");check(save&&save->isEnabled(),"Save action unavailable");
    for(const auto* label:{"save-after-visibility","save-unchanged"}) {
        measure(label,[&]{save->trigger();});
        check(!tabs->tabText(tabs->currentIndex()).contains('*'),"Assembly remained dirty after Save");
        check(view.camera_state()==camera&&view.mesh().triangles.size()==triangles,"Save changed camera or geometry");
    }
    auto peer=document::PartDocument::create_default();
    const auto peer_path=QDir(directory).filePath("navigation-peer.prtz");
    peer.save(std::filesystem::u8path(peer_path.toStdString()));
    measure("open-empty-peer",[&]{check(window.open_document_path(peer_path),"Cannot open tab timing peer");});
    const auto peer_id=tabs->tabData(tabs->currentIndex());
    const auto select=[&](const QVariant& id) {
        for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==id){tabs->setCurrentIndex(i);return;}
        throw std::runtime_error("Timing document tab missing");
    };
    for(int repeat=0;repeat<2;++repeat) {
        measure("tab-to-assembly",[&]{select(top_id);});
        std::cout<<"Assembly tab triangles="<<view.mesh().triangles.size()<<" expected="<<triangles<<std::endl;
        if(view.camera_state()!=camera)for(std::size_t i=0;i<camera.size();++i)
            if(view.camera_state()[i]!=camera[i])std::cerr<<"Assembly camera slot "<<i<<": "<<camera[i]<<" -> "<<view.camera_state()[i]<<std::endl;
        check(view.mesh().triangles.size()==triangles,"Tab restoration changed Assembly geometry");
        check(view.camera_state()==camera,"Tab restoration changed Assembly camera");
        measure("tab-to-empty-part",[&]{select(peer_id);});
    }
    select(top_id);flush();
    auto* close=window.findChild<QAction*>("closeDocumentAction");check(close&&close->isEnabled(),"Close action unavailable");
    measure("close-assembly",[&]{close->trigger();});
    for(int i=0;i<tabs->count();++i)check(tabs->tabData(i)!=top_id,"Assembly tab did not close");
    check(kernel::body_calculation_count.load()==calculations,"Lifecycle display/save invoked a body calculation");
    QElapsedTimer retirement;retirement.start();QThreadPool::globalInstance()->waitForDone();
    std::cout<<"Assembly lifecycle background-retirement ms="<<retirement.nsecsElapsed()/1e6<<std::endl;
}
}
int verify_assembly_navigation_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        QTimer modal_errors;
        QObject::connect(&modal_errors,&QTimer::timeout,[]{
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                std::cerr<<"Assembly navigation dialog: "<<box->text().toStdString()<<std::endl;box->reject();
            }
        });modal_errors.start(100);
        window.resize(1300,qEnvironmentVariableIsSet("ZIMA_VERIFY_TALL_FEATURE_WINDOW")?1700:900);
        window.show();window.showNormal();window.raise();flush();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EDITOR_WINDOWS")) {
            auto part=document::PartDocument::create_default();
            auto group=assembly::AssemblyDocument::create_default();
            const auto part_file=directory/"dual-part.prtz",group_file=directory/"dual-assembly.asmz";
            part.save(part_file,{});
            group.save(group_file);
            check(window.open_document_path(QString::fromStdString(group_file.string()))&&
                  window.open_document_path(QString::fromStdString(part_file.string())),"Cannot open two editor fixtures");
            flush();
            const auto generation=window.workspace_.open_assembly(group.document_id)->session.data_generation();
            auto* menu=window.findChild<QMenu*>("windowMenu");
            check(menu&&QMetaObject::invokeMethod(menu,"aboutToShow",Qt::DirectConnection),"Window menu missing");
            auto* action=menu->findChild<QAction*>("showInOtherWindowAction");
            check(action&&action->isEnabled(),"Missing second editor action");
            action->trigger();flush();
            auto* right=window.second_editor_.data();
            check(right&&right->isVisible()&&window.tree_!=right->tree_&&window.viewer_!=right->viewer_&&
                window.workspace_.displayed_document_id()==group.document_id&&
                right->workspace_.displayed_document_id()==part.document_id,"Editors have no independent view");
            const auto edit=[&](AssemblyWorkspaceWindow& editor) {
                auto& session=editor.workspace_.open_part(part.document_id)->session;
                auto changed=session.document();
                changed.name="edited in second window";
                session.commit_metadata(std::move(changed));
                editor.refresh_tabs();flush();
            };
            edit(*right);
            check(window.workspace_.open_part(part.document_id)->session.is_dirty()&&
                 window.workspace_.open_part(part.document_id)==right->workspace_.open_part(part.document_id),
                 "Second editor forked unsaved Part");
            check(right->close(),"Cannot close the extra editor");
            flush();
            check(!window.second_editor_&&window.workspace_.open_part(part.document_id)->session.is_dirty(),
                 "Auxiliary window close dropped unsaved changes");
            auto* bar=window.tabs_;
            int index=0;
            while(index<bar->count()&&bar->tabData(index).toString().toStdString()!=part.document_id)++index;
            check(index<bar->count(),"Shared tab was lost");
            const auto point=bar->tabRect(index).center();
            const auto end=point+QPoint(0,120);
            QMouseEvent press(QEvent::MouseButtonPress,point,bar->mapToGlobal(point),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease,end,bar->mapToGlobal(end),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(bar,&press);QApplication::sendEvent(bar,&release);flush();
            right=window.second_editor_.data();
            check(right&&right->workspace_.active_document_id()==part.document_id&&
                  window.workspace_.displayed_document_id()==group.document_id,"Drag did not send the correct tab");
            check(right->execute_console_command("undo").ok&&!window.workspace_.open_part(part.document_id)->session.is_dirty(),
                  "Second editor Undo not shared");
            check(right->execute_console_command("redo").ok&&right->execute_console_command("save").ok,
                  "Second editor Redo/Save failed");
            flush();
            check(!window.workspace_.open_part(part.document_id)->session.is_dirty()&&
                document::PartDocument::load(part_file).name=="edited in second window","Second editor Save diverged");
            check(window.workspace_.open_assembly(group.document_id)->session.data_generation()==generation,
                  "Switching editors refreshed the Assembly");
            check(right->execute_console_command("close").ok,"Cannot close shared tab");flush();
            check(!window.workspace_.find(part.document_id),"Closed Part still in the shared model");
            const auto open_tab=[&] {
                for(int i=0;i<window.tabs_->count();++i)
                    if(window.tabs_->tabData(i).toString().toStdString()==part.document_id)return true;
                return false;
            };
            QElapsedTimer settle;settle.start();
            while(open_tab()&&settle.elapsed()<2000) {QThread::msleep(10);flush();}
            check(!open_tab(),"Closed Part left a stale tab");
            check(window.workspace_.open_assembly(group.document_id)->session.data_generation()==generation,
                  "Closing the shared tab refreshed the Assembly");
            check(right->close(),"Second editor did not close");flush();
            std::cout<<"Editor windows: menu, drag, independent view, shared edit, close, Undo/Redo and Save passed\n";
            return 0;
        }
        // Hidden diagnostics explicitly render the framebuffer. They cannot
        // measure presentation latency or take the user's mouse cursor.
        const bool diagnostic=qEnvironmentVariableIsSet("ZIMA_VERIFY_UNPRESENTED_RENDER");
        if(diagnostic)std::cout<<"Offscreen diagnostic only, timings include GPU readback, no presentation"<<std::endl;
        if(!diagnostic&&(!qEnvironmentVariableIsSet("ZIMA_VERIFY_GEAR_EXAMPLE_MOTOR_ONLY")||!window.testAttribute(Qt::WA_DontShowOnScreen)))
            check(window.windowHandle()&&window.windowHandle()->isExposed(),
            "Navigation timing requires an exposed window; a hidden repaint is not a rendered frame");
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Assembly navigation View is missing");
        const QSize requested_viewport(qEnvironmentVariableIntValue("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_WIDTH"),
            qEnvironmentVariableIntValue("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_HEIGHT"));
        if(requested_viewport.isValid()&&!requested_viewport.isEmpty()) {
            // Dock and translated toolbar widths may differ between runs.
            // Establish the requested View before the initial model fit.
            view->setFixedSize(requested_viewport);flush();
            check(view->size()==requested_viewport,"Cannot establish the requested navigation viewport");
        }
        if(!diagnostic)QCursor::setPos(window.mapToGlobal(QPoint(5,5)));
        const auto drag_fixture=qEnvironmentVariable("ZIMA_VERIFY_DRAG_FIXTURE_KIND");
        if(!drag_fixture.isEmpty()) {
            check(drag_fixture=="independent"||drag_fixture=="repeated","Unknown drag fixture kind");
            const auto target=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE"));
            check(QDir::fromNativeSeparators(target.absoluteFilePath()).contains("/build/verification/",Qt::CaseInsensitive),
                "Generated drag fixtures require a private verification directory");
            const auto directory=std::filesystem::path(target.absolutePath().toStdWString());
            std::filesystem::create_directories(directory);
            workspace::Workspace fixture;kernel::OcctKernel fixture_kernel;
            const auto make_part=[&](const char* name,kernel::Vec3 size) {
                auto part=document::PartDocument::create_default();
                part.history={zima::test::rectangular_default(part,size)};
                auto bodies=fixture_kernel.evaluate_history(part.kernel_operations());
                const auto file=directory/(std::string(name)+".prtz");part.save(file,bodies);
                const auto id=part.document_id;fixture.add_part(std::move(part),std::move(bodies),file);return id;
            };
            const auto fixed=make_part("fixed",{25,25,25});
            const auto moving=drag_fixture=="repeated"?fixed:make_part("moving",{10,10,10});
            auto document=assembly::AssemblyDocument::create_default();const auto id=document.document_id;
            fixture.add_assembly(document,std::filesystem::path(target.absoluteFilePath().toStdWString()));
            static_cast<void>(fixture.insert_open_part(id,fixed,"Fixed"));
            const auto occurrence=fixture.insert_open_part(id,moving,"Moving");
            document=fixture.open_assembly(id)->session.document();
            document.find_occurrence(occurrence)->placement={50,30,20,0,0,0};
            document.save(std::filesystem::path(target.absoluteFilePath().toStdWString()));
        }
        QElapsedTimer timer;timer.start();
        // Time tab closure and the normal application close event separately.
        // The parent test process measures remaining teardown after the last line.
        const auto shutdown=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_SHUTDOWN");
        const auto check_shutdown=[&] {
            check(shutdown=="tab"||shutdown=="window","Unknown assembly shutdown test");
            check(window.workspace_.open_assembly(window.workspace_.active_document_id()),
                "No active Assembly for shutdown");
            std::cout<<"Assembly shutdown begin mode="<<shutdown.toStdString()
                <<" documents="<<window.workspace_.size()<<std::endl;
            QElapsedTimer clock;clock.start();
            if(shutdown=="tab") {
                window.close_document();
                flush();
                check(window.workspace_.size()==0,"Last tab retained Assembly documents");
                std::cout<<"Assembly last tab closed ms="<<clock.restart()<<std::endl;
                QThreadPool::globalInstance()->waitForDone();
                std::cout<<"Assembly source retirement ms="<<clock.restart()<<std::endl;
            }
            check(window.close()&&!window.isVisible(),"Assembly window close was rejected");
            std::cout<<"Assembly window closed ms="<<clock.elapsed()<<std::endl;
        };
        const auto step=qEnvironmentVariable("ZIMA_VERIFY_NAVIGATION_STEP");
        if(!step.isEmpty()) {
            const auto directory=QFileInfo(step).canonicalPath();
            const auto target=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE"));
            check(diagnostic&&QDir::fromNativeSeparators(directory).contains("/build/verification/",Qt::CaseInsensitive)
                &&directory==QFileInfo(QString::fromStdWString(window.working_directory_.wstring())).canonicalFilePath()
                &&directory==QFileInfo(target.absolutePath()).canonicalFilePath()
                &&QDir(directory).entryList(QDir::Files|QDir::Hidden).size()==1&&!target.exists(),
                "STEP navigation requires a fresh private verification folder");
            check(window.execute_console_command("new assembly "+target.completeBaseName()).ok,"Cannot make STEP owner");
            flush();
            const auto id=window.workspace_.active_document_id();
            auto* assembly=window.workspace_.open_assembly(id);
            check(assembly,"No active STEP owner");
            assembly->path=std::filesystem::path(target.absoluteFilePath().toStdWString());
            window.import_selected_file(step,1.0,true,true,false);
            check(window.findChild<QTimer*>("documentImportTask"),"No STEP import task");
            QElapsedTimer heartbeat;heartbeat.start();qint64 gap=0;
            while(window.findChild<QTimer*>("documentImportTask")&&timer.elapsed()<1200000) {
                application.processEvents();QThread::msleep(8);
                gap=std::max(gap,heartbeat.restart());
            }
            flush();
            check(!window.findChild<QTimer*>("documentImportTask")&&!view->mesh().triangles.empty(),"STEP did not populate the scene");
            check(!view->grabFramebuffer().isNull(),"STEP first frame missing");
            std::cout<<"STEP first frame ms="<<timer.elapsed()<<" max interval ms="<<gap<<" documents="<<window.workspace_.size()<<std::endl;
            timer.restart();
            for(int i=0;i<5;++i){
                view->navigate_camera({},QQuaternion::fromAxisAndAngle(0,1,0,2),0,{});
                flush();check(!view->grabFramebuffer().isNull(),"STEP rotation missing");
                std::cout<<"STEP rotation "<<i<<" ms="<<timer.restart()<<std::endl;
            }
            int ticks=0;
            QTimer pulse;
            QObject::connect(&pulse,&QTimer::timeout,[&] {++ticks;});
            pulse.start(100);
            window.save_active_assembly();flush();pulse.stop();
            std::cout<<"STEP save and return ms="<<timer.elapsed()<<" timer ticks="<<ticks<<std::endl;
            check(target.exists()&&!window.workspace_.open_assembly(id)->session.is_dirty(),"STEP owner was not saved");
            timer.restart();window.save_active_assembly();flush();
            std::cout<<"STEP repeated save ms="<<timer.elapsed()<<std::endl;
            if(!shutdown.isEmpty())check_shutdown();
            return 0;
        }
        check(window.open_document_path(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")),"Cannot open Assembly navigation fixture");
        flush();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAWING_ASSEMBLY_VIEWS")) {
            auto drawing=drawing::DrawingDocument::create_default();
            drawing.source_document_id=window.workspace_.active_document_id();
            drawing.source_path=window.workspace_.open_assembly(drawing.source_document_id)->path;
            auto& sheet=drawing.sheets.front();sheet.format=drawing::SheetFormat::A1;sheet.default_scale=0.2;
            QTemporaryDir directory;check(directory.isValid(),"Missing private Drawing test directory");
            const auto path=directory.filePath("views.drwz");
            drawing.save(std::filesystem::path(path.toStdWString()));
            check(window.open_document_path(path),"Cannot open test Drawing");flush();
            auto* dw=window.drawing_workspace_;
            auto* canvas=window.findChild<QWidget*>("drawingCanvas");
            check(dw&&canvas&&canvas->isVisible(),"Missing Drawing canvas");
            const auto views=[&]() -> const auto& {return dw->document_for_test().sheets.front().views;};
            const auto report=[&](const char* name){flush();canvas->repaint();
                std::cerr<<"Drawing interaction "<<name<<" ms="<<timer.nsecsElapsed()/1e6<<std::endl;timer.restart();};
            const auto mouse=[&](QEvent::Type type,QPointF p) {
                const auto button=type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton;
                QMouseEvent event(type,p,canvas->mapToGlobal(p),button,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(canvas,&event);
            };
            const auto place=[&](QPointF p){
                mouse(QEvent::MouseMove,p);report("move");
                if(!views().empty()) {
                    // Same ray, changed distance. Include Qt painting in the time.
                    const QPointF step=views().size()==1?QPointF(2,0):QPointF(0,2);
                    for(int i=1;i<=5;++i) {
                        mouse(QEvent::MouseMove,p+step*i);flush();canvas->repaint();
                    }
                    mouse(QEvent::MouseMove,p);report("six follow-up moves");
                }
                mouse(QEvent::MouseButtonPress,p);mouse(QEvent::MouseButtonRelease,p);flush();
                if(auto* props=window.findChild<QDialog*>("drawingViewProperties"))
                    props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                report("place");
            };
            const auto rect=dw->sheet_rectangle_for_test();
            timer.restart();window.findChild<QAction*>("insertDrawingViewAction")->trigger();report("insert");
            place(rect.center()-QPointF(rect.width()*.22,0));
            check(views().size()==1,"Drawing view missing after placement");
            const auto id=views().front().id;
            dw->select_view_for_test(id);flush();timer.restart();
            window.findChild<QAction*>("projectDrawingViewAction")->trigger();report("project");
            const auto inside=rect.center()-QPointF(rect.width()*.22,0);
            mouse(QEvent::MouseMove,inside);
            mouse(QEvent::MouseButtonPress,inside);mouse(QEvent::MouseButtonRelease,inside);flush();
            check(views().size()==1,"Click inside the parent frame inserted a view");
            place(rect.center()+QPointF(rect.width()*.24,0));
            check(views().size()==2&&views().back().parent_view_id==id,"Projected view failed");
            const auto target=views().back().id;
            const auto before=views().back();
            dw->select_view_for_test(target);flush();timer.restart();
            window.findChild<QAction*>("editDrawingViewAction")->trigger();report("properties");
            auto* props=window.findChild<QDialog*>("drawingViewProperties");
            check(props,"Cannot open Drawing view properties");
            const auto style=before.display_style==drawing::DisplayStyle::VisibleEdges?drawing::DisplayStyle::HiddenEdges:drawing::DisplayStyle::VisibleEdges;
            props->findChild<QComboBox*>("drawingViewDisplay")->setCurrentIndex(int(style));report("style");
            props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();report("confirm");
            check(views().back().display_style==style&&views().back().camera==before.camera,"Drawing style edit changed camera or failed");
            window.findChild<QAction*>("undoAction")->trigger();report("undo");
            check(views().back().display_style==before.display_style,"Drawing style undo failed");
            window.findChild<QAction*>("redoAction")->trigger();report("redo");
            check(views().back().display_style==style,"Drawing style redo failed");
            dw->select_view_for_test(id);flush();timer.restart();
            window.findChild<QAction*>("projectDrawingViewAction")->trigger();report("project third");
            place(rect.center()+QPointF(-rect.width()*.22,rect.height()*.48));
            check(views().size()==3&&views().back().parent_view_id==id,"Third view failed");
            for(const auto& child:views())check(child.output_source&&child.output_source==views().front().output_source,
                "Unchanged Assembly packet duplicated between projections");
            const auto revision=window.workspace_.open_drawing(drawing.document_id)->revision();
            window.findChild<QAction*>("saveDocumentAction")->trigger();report("save");
            check(window.workspace_.open_drawing(drawing.document_id)->revision()==revision&&QFileInfo(path).size()>10000,"Drawing save failed");
            std::cerr<<"Drawing interaction bytes="<<QFileInfo(path).size()<<std::endl;
            timer.restart();
            const auto restored=drawing::DrawingDocument::load(std::filesystem::path(path.toStdWString()));
            const auto& loaded=restored.sheets.front().views;
            std::cerr<<"Drawing interaction reopen ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            check(loaded.size()==views().size()&&loaded.size()==3,"Drawing reopen lost a view");
            for(std::size_t i=0;i<loaded.size();++i) {
                const auto& a=loaded[i];const auto& b=views()[i];
                check(a.id==b.id&&a.source_document_id==b.source_document_id&&
                    a.output_source&&a.output_source==loaded.front().output_source&&
                    a.x==b.x&&a.y==b.y&&a.scale==b.scale&&
                    a.projected_triangles.size()==b.projected_triangles.size()&&
                    a.projected_edges.size()==b.projected_edges.size()&&
                    *a.measurement_geometry==*b.measurement_geometry,"Reopened Drawing geometry changed");
                for(std::size_t j=0;j<a.projected_triangles.size();++j) {
                    const auto& x=a.projected_triangles[j];const auto& y=b.projected_triangles[j];
                    check(x.source==y.source&&x.points==y.points&&x.depth==y.depth&&
                        x.vertex_depths==y.vertex_depths&&x.light==y.light,
                        "Reopened Drawing face, depth or shading changed");
                }
                for(std::size_t j=0;j<a.projected_edges.size();++j) {
                    const auto& x=a.projected_edges[j];const auto& y=b.projected_edges[j];
                    check(x.source==y.source&&x.points==y.points&&x.vertex_depths==y.vertex_depths&&
                        x.thread==y.thread&&x.thread_leadin==y.thread_leadin&&x.tangent==y.tangent&&
                        x.silhouette==y.silhouette,"Reopened Drawing edge or display flags changed");
                }
            }
            std::cerr<<"Drawing interaction shared source and exact geometry verified"<<std::endl;
            timer.restart();window.findChild<QAction*>("insertDrawingViewAction")->trigger();report("repeat insert");
            place(rect.center()+QPointF(rect.width()*.22,rect.height()*.32));
            check(views().size()==4&&views().back().id!=id&&views().back().parent_view_id.empty()&&
                views().back().camera==views().front().camera&&
                views().back().projected_edges.shares_with(views().front().projected_edges)&&
                views().back().projected_triangles.shares_with(views().front().projected_triangles),
                "Repeated insertion did not reuse the unchanged projection");

            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_GEAR_EXAMPLE_MOTOR_ONLY")) {
#include "gear_example_motor_ui_verification.inc"
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SAVE_ACTIVITY_ONLY")) {
            const auto directory=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).absolutePath();
            check(QDir::fromNativeSeparators(directory).contains("/build/verification/",Qt::CaseInsensitive),"Save activity requires private files");
            struct PaintProbe final:QObject {
                int paints{},shows{};
                bool eventFilter(QObject*,QEvent* event) override {
                    if(event->type()==QEvent::Paint)++paints;
                    if(event->type()==QEvent::Show)++shows;
                    return false;
                }
            } probe;
            auto* activity=ui::OperationActivity::find(&window);check(activity,"Save activity controller missing");
            auto* overlay=activity->overlay();overlay->installEventFilter(&probe);
            for(int kind:{0,1,2}) {
                const bool is_part=kind==0,is_drawing=kind==2;
                const auto path=QDir(directory).filePath(QString::fromStdString(kernel::make_stable_id())+(is_part?".prtz":is_drawing?".drwz":".asmz"));
                const auto native=std::filesystem::path(path.toStdWString());
                if(is_part)document::PartDocument::create_default().save(native);
                else if(is_drawing)drawing::DrawingDocument::create_default().save(native);
                else assembly::AssemblyDocument::create_default().save(native);
                check(window.open_document_path(path),"Save activity fixture did not open");flush();
                auto* save=window.findChild<QAction*>("saveDocumentAction");
                check(save&&save->shortcuts().contains(QKeySequence::Save),"Ctrl+S does not use Save action");
                for(int invocation=0;invocation<3;++invocation) {
                    const auto id=window.workspace_.active_document_id();
                    if(invocation<2) {
                        if(is_part) {auto& session=window.workspace_.open_part(id)->session;auto value=session.document();value.name+=" saved";session.commit_metadata(std::move(value));}
                        else if(is_drawing){auto* state=window.workspace_.open_drawing(id);auto value=state->document();value.name+=" saved";state->commit(std::move(value));}
                        else {auto& session=window.workspace_.open_assembly(id)->session;auto value=session.document();value.name+=" saved";session.commit(std::move(value));}
                    }
                    const auto current_revision=[&]{return is_part?window.workspace_.open_part(id)->session.revision():is_drawing?window.workspace_.open_drawing(id)->revision():window.workspace_.open_assembly(id)->session.revision();};
                    const auto revision=current_revision();
                    const auto calculations=kernel::body_calculation_count.load();probe.paints=probe.shows=0;
                    if(invocation==1) {QShortcutEvent shortcut(QKeySequence::Save,0);QApplication::sendEvent(save,&shortcut);}
                    else save->trigger();
                    flush();
                    check(probe.shows>0&&probe.paints>0,"Save did not display and paint the shared progress window");
                    check(!activity->active()&&!overlay->isVisible(),"Save left the progress window active");
                    check(current_revision()==revision&&
                        kernel::body_calculation_count.load()==calculations,"Save created an undo transaction or calculated geometry");
                    const auto name=is_part?document::PartDocument::load(native).name:is_drawing?drawing::DrawingDocument::load(native).name:assembly::AssemblyDocument::load(native).name;
                    check(name==(is_part?window.workspace_.open_part(id)->session.document().name:is_drawing?window.workspace_.open_drawing(id)->document().name:window.workspace_.open_assembly(id)->session.document().name),"Save progress finished before native data was saved");
                }
            }
            overlay->removeEventFilter(&probe);
            std::cout<<"Save activity: Part/Assembly/Drawing action, registered Ctrl+S shortcut and unchanged Save painted immediate progress and preserved revision\n";
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_REMOVAL_ONLY")) {
            modal_errors.stop();return verify_component_removal_ui(application,window,*view,window.workspace_);
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ROBOT_JOINTS_ONLY"))
            return verify_robot_joints_ui(application,window,*view,window.workspace_);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ROBOT_POSE_ONLY")) {
#include "robot_pose_ui_verification.inc"
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AUTOMATIC_MECHANISM_ONLY")) {
#include "automatic_mechanism_ui_verification.inc"
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ROBOT_MECHANISM_ONLY")) {
#include "robot_mechanism_ui_verification.inc"
        }
        if(requested_viewport.isValid()&&!requested_viewport.isEmpty())
            check(view->size()==requested_viewport,"Opening the Assembly changed the requested navigation viewport");
        NavigationPaintCounter paint_counter;view->installEventFilter(&paint_counter);
        const auto finish=[&]{view->makeCurrent();check(view->context(),"Missing GL context");view->context()->functions()->glFinish();view->doneCurrent();};
        const auto render_frame=[&] {
            if(diagnostic) {
                // Correctness diagnostics may run while the user covers the
                // test window. These timings are explicitly not presentation
                // latency; normal performance gates still require frameSwapped.
                const auto paints=paint_counter.paints;
                check(!view->grabFramebuffer().isNull(),"Unpresented diagnostic could not render the View");
                finish();return paint_counter.paints-paints;
            }
            // QWidget::repaint can be coalesced by the backing store. Wait for
            // both an actual View paint and presentation of that updated FBO.
            const auto paints=paint_counter.paints;
            bool presented=false;QEventLoop frame;
            const auto connection=QObject::connect(view,&QOpenGLWidget::frameSwapped,&frame,[&] {
                if(paint_counter.paints>paints){presented=true;frame.quit();}
            });
            // A diagnostic large-viewport run must report a slow presented
            // frame rather than abort before reaching the command under test.
            // This changes only the watchdog, never the measured elapsed time.
            QTimer::singleShot(qEnvironmentVariableIsSet("ZIMA_VERIFY_SLOW_FRAME_DIAGNOSTIC")?30000:5000,
                &frame,&QEventLoop::quit);
            view->update();frame.exec();QObject::disconnect(connection);
            check(presented,"Navigation timing did not paint and present the requested View frame");
            finish();
            return paint_counter.paints-paints;
        };
        render_frame();
        std::cout<<"Assembly open and first frame ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        view->makeCurrent();
        std::cout<<"Assembly GL renderer="<<reinterpret_cast<const char*>(view->context()->functions()->glGetString(GL_RENDERER))
            <<" version="<<reinterpret_cast<const char*>(view->context()->functions()->glGetString(GL_VERSION))<<std::endl;
        view->doneCurrent();
        QEventLoop settle;QTimer::singleShot(300,&settle,&QEventLoop::quit);settle.exec();
        const auto& mesh=view->mesh();
        std::cout<<"Assembly viewport="<<view->width()<<'x'<<view->height()<<" dpr="<<view->devicePixelRatioF()
            <<" vertices="<<mesh.vertices.size()<<" triangles="<<mesh.triangles.size()/3
            <<" display_edges="<<mesh.edges.size()<<" reference_edges="<<mesh.original_references.edges.size()
            <<" points="<<mesh.points.size()<<" axes="<<mesh.axes.size()<<std::endl;
        std::cout<<"Assembly reference storage display_indexed="<<mesh.triangle_references.indexed()
            <<" display_records="<<mesh.triangle_references.record_count()
            <<" original_indexed="<<mesh.original_references.triangle_references.indexed()
            <<" original_records="<<mesh.original_references.triangle_references.record_count()<<std::endl;
        check(!mesh.triangles.empty(),"Assembly fixture has no displayed geometry");
        if(!shutdown.isEmpty()) {
            view->removeEventFilter(&paint_counter);
            check_shutdown();
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PICKING"))return qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PICKING_SWEEP")
            ?verify_assembly_picking_sweep(*view):verify_assembly_picking_performance(*view);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_LOADING_ONLY"))return 0;
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_REFERENCES")) {
            const auto file=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_COMPONENT_INSERT_REFERENCES")).canonicalFilePath();
            check(QDir::fromNativeSeparators(file).contains("/build/verification/",Qt::CaseInsensitive),
                "Component insertion benchmark requires a private source");
            std::vector<kernel::BodyResult> bodies;
            auto source=document::PartDocument::load(std::filesystem::path(file.toStdWString()),&bodies);
            const auto parent_path=qEnvironmentVariable("ZIMA_VERIFY_INSERT_PARENT").toStdString();
            if(!parent_path.empty()) {
                check(window.activate_occurrence_for_test(parent_path),"Cannot activate insertion parent");
                flush();render_frame();
            }
            const auto source_id=source.document_id,owner=window.workspace_.active_document_id();
            const auto top_id=window.workspace_.displayed_document_id();
            const bool accept_insertion=qEnvironmentVariableIsSet("ZIMA_VERIFY_INSERT_ACCEPT");
            if(!window.workspace_.find(source_id))window.workspace_.add_part(std::move(source),std::move(bodies),std::filesystem::path(file.toStdWString()));
            const auto before=window.workspace_.open_assembly(owner)->session;
            const auto before_vertices=view->mesh().vertices;
            const auto before_triangles=view->mesh().triangles;
            const auto before_references=accept_insertion?QByteArray{}:QCryptographicHash::hash(QByteArray::fromStdString(
                document::serialize_viewer_reference_geometry(view->mesh().original_references).dump()),QCryptographicHash::Sha256);
            const auto before_camera=view->camera_state();
            const auto before_ray=view->ray_at(view->rect().center());
            const auto before_prepared=view->property("preparedAssemblyReferences")
                .value<std::shared_ptr<const AssemblyReferenceSnapshot>>();
            auto calculations=kernel::body_calculation_count.load();
            const auto measure=[&](const std::string& label,auto operation) {
                const auto publications=view->base_mesh_revision();const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto rigid_uploads=view->property("rigidTranslationUploadCount").toULongLong();
                const auto appearance_reuses=view->property("appearanceMaterialReuseCount").toULongLong();
                const auto previous_placement=window.component_placement_dialog_
                    ?std::optional{window.component_placement_dialog_->pending_value().placement}:std::nullopt;
                QElapsedTimer timer;timer.start();operation();flush();render_frame();
                std::cout<<"Component insertion "<<label<<" ready ms="<<timer.nsecsElapsed()/1e6
                    <<" publications="<<view->base_mesh_revision()-publications
                    <<" gpu_uploads="<<view->property("gpuMeshUploadCount").toULongLong()-uploads
                    <<" rigid_uploads="<<view->property("rigidTranslationUploadCount").toULongLong()-rigid_uploads
                    <<" appearance_reuses="<<view->property("appearanceMaterialReuseCount").toULongLong()-appearance_reuses<<std::endl;
                check(kernel::body_calculation_count.load()==calculations,"Component reference entry calculated material");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_RETAIN_SCENE") &&
                        (label.starts_with("arm-")||label.starts_with("pick-"))&&previous_placement&&
                        window.component_placement_dialog_&&
                        *previous_placement==window.component_placement_dialog_->pending_value().placement)
                    check(view->base_mesh_revision()==publications &&
                        view->property("gpuMeshUploadCount").toULongLong()==uploads,
                        "Unmoved component reference entry rebuilt the scene");
            };
            const bool verify_shading_prefix=qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_SHADING_PREFIX");
            if(verify_shading_prefix)qputenv("ZIMA_CPP_VERIFY_GPU_UPLOAD","1");
            const auto shading_reuses=view->property("gpuShadingPrefixReuseCount").toULongLong();
            measure("open",[&]{window.insert_component(source_id);});
            if(verify_shading_prefix) {
                {
                    const auto complete=window.workspace_.authoritative_viewer_mesh(window.workspace_.displayed_document_id());
                    std::set<std::string> paths;
                    for(const auto& face:complete.triangle_references)
                        if(!face.instance_path.empty())paths.insert(face.instance_path);
                    for(const auto& edge:complete.edges)
                        if(!edge.reference.instance_path.empty())paths.insert(edge.reference.instance_path);
                    check(window.appearance_preview_paths_&&window.appearance_preview_paths_->paths==paths,
                        "Appearance inventory omitted or merged an exact occurrence");
                    std::cout<<"Component insertion appearance: complete occurrence inventory passed count="<<paths.size()<<'\n';
                }
                check(view->property("gpuShadingPrefixReuseCount").toULongLong()>shading_reuses,
                    "Insertion did not reuse the completed shading prefix");
                const auto digest=view->property("gpuMeshUploadDigest").toByteArray();
                const auto frame=view->grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                const auto camera=view->camera_state();
                view->setProperty("forceFullSilhouetteAdjacency",true);
                view->setProperty("forceAdjacencyBuild",true);view->setProperty("forceMeshUpload",true);
                view->repaint();flush();
                const auto fresh=view->grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                check(!digest.isEmpty()&&view->property("gpuMeshUploadDigest").toByteArray()==digest,
                    "Retained shading differs from complete GPU preparation");
                check(frame.size()==fresh.size()&&camera==view->camera_state(),
                    "Fresh shading verification changed the view");
                int difference{};
                for(qsizetype i=0;i<frame.sizeInBytes();++i)
                    difference=std::max(difference,std::abs(int(frame.constBits()[i])-int(fresh.constBits()[i])));
                check(difference<=1,"Retained shading changed rendered pixels");
                view->setProperty("forceFullSilhouetteAdjacency",false);
                view->setProperty("forceAdjacencyBuild",false);
                std::cout<<"Component insertion shading prefix: exact GPU data, maximum channel difference="
                    <<difference<<" passed\n";
            }
            auto* dialog=window.component_placement_dialog_;check(dialog,"Inserted component editor is missing");
            const auto occurrence=dialog->occurrence_id(),path=assembly::InstancePath::decode(parent_path).child(occurrence).encoded();
            const auto staged_placement=dialog->pending_value().placement;
            check(staged_placement.rotation_x==0&&staged_placement.rotation_y==0&&staged_placement.rotation_z==0,
                "Visible insertion changed the source orientation");
            const auto camera_rotation=QQuaternion(before_camera[0],before_camera[1],before_camera[2],before_camera[3]);
            double old_left=std::numeric_limits<double>::infinity(),new_right=-old_left;
            for(std::size_t triangle=0;triangle<view->mesh().triangle_references.size();++triangle) {
                const bool moving=view->mesh().triangle_references[triangle].instance_path==path;
                for(unsigned corner=0;corner<3;++corner) {
                    const auto point=view->mesh().vertices.at(view->mesh().triangles.at(triangle*3+corner));
                    const auto projected=camera_rotation.rotatedVector(QVector3D(float(point.x),float(point.y),float(point.z)));
                    if(moving)new_right=std::max(new_right,double(projected.x()));
                    else old_left=std::min(old_left,double(projected.x()));
                }
            }
            check(std::isfinite(old_left)&&std::isfinite(new_right)&&new_right<old_left,
                "Inserted material is not separated from the Assembly in the current camera direction");
            std::cout<<"Component insertion staging: separated screen extents, unchanged source orientation passed\n";
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_INSERT_DRAG")) {
                const auto prefix=assembly::InstancePath::decode(parent_path);
                const auto ray=[&](double dx) {
                    const kernel::Vec3 p{staged_placement.x+dx,staged_placement.y,staged_placement.z+100};
                    return parent_path.empty()?p:window.workspace_.occurrence_point_to_scene(top_id,prefix,p);
                };
                const auto direction=parent_path.empty()?kernel::Vec3{0,0,-1}:
                    window.workspace_.occurrence_direction_to_scene(top_id,prefix,{0,0,-1});
                viewer::ViewerCandidate hit;
                hit.kind=viewer::CandidateKind::Occurrence;hit.instance_path=path;
                const auto publication=view->base_mesh_revision();
                const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                check(window.begin_component_drag(hit,ray(0),direction),"Staged occurrence rejected drag");
                const auto sample=[&](int step) {
                    window.update_component_drag(ray(step),direction);
                    const auto placement=dialog->pending_value().placement;
                    check(view->rigid_motion_active()&&std::abs(placement.x-staged_placement.x-step)<1e-8&&
                        std::abs(placement.y-staged_placement.y)<1e-8&&std::abs(placement.z-staged_placement.z)<1e-8,
                        "Staged drag lost its rigid preview or exact owner frame");
                };
                measure("first-drag",[&]{sample(1);});
                measure("drag-12-frames",[&]{
                    for(int i=2;i<=13;++i){sample(i);flush();render_frame();}
                });
                sample(0);
                check(view->base_mesh_revision()==publication&&
                    view->property("gpuMeshUploadCount").toULongLong()==uploads,
                    "Pointer samples republished the Assembly");
                window.end_component_drag();flush();render_frame();
                check(!view->rigid_motion_active()&&dialog->pending_value().placement==staged_placement,
                    "Staged drag left a transient pose after returning to the initial frame");
            }
            auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");check(table,"Component reference table is missing");
            auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Component insertion Tree is missing");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_INSERT_FIGURE_HOVER")) {
                measure("staged-OK",[&]{dialog->buttons()->button(QDialogButtonBox::Ok)->click();});
                auto& session=window.workspace_.open_assembly(owner)->session;
                const auto revision=session.revision();
                view->clear_selection();view->fit_all();flush();render_frame();
                std::optional<QPointF> pixel;
                const auto is_figure=[&](const auto& candidate) {
                    return candidate.kind==viewer::CandidateKind::Occurrence&&candidate.instance_path==path;
                };
                // Staging guarantees a separated left-hand image. Probe the
                // actual View picker, independent of monitor scale or theme.
                for(int x=1;x<42&&!pixel;++x)for(int y=0;y<40&&!pixel;++y) {
                    const QPointF at(view->width()*x/80.,view->height()*(.5+(y%2?1.:-1.)*(y/2)/40.));
                    const auto offers=view->selection_candidates_at(at);
                    if(!offers.empty()&&is_figure(offers.front()))pixel=at;
                }
                check(pixel.has_value(),"No ordinary occurrence offer over the staged figure");
                const auto mouse=[&](QEvent::Type type,Qt::MouseButton button) {
                    QMouseEvent event(type,*pixel,view->mapToGlobal(*pixel),button,
                        type==QEvent::MouseButtonRelease?Qt::NoButton:button,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);
                };
                measure("figure-hover",[&]{mouse(QEvent::MouseMove,Qt::NoButton);});
                auto hover=view->hovered_candidate();
                check(hover&&is_figure(*hover),"Hover did not offer the exact figure occurrence");
                check(view->property("gpuSourceWireVertexCount").toInt()>0,"Figure hover omitted its preview wire");
                const auto count=view->selection_candidates_at(*pixel).size();
                for(std::size_t n=0;n<count;++n) {
                    mouse(QEvent::MouseButtonPress,Qt::RightButton);
                    mouse(QEvent::MouseButtonRelease,Qt::RightButton);
                }
                hover=view->offered_candidate();
                check(hover&&is_figure(*hover),"Figure occurrence was lost during selection cycling");
                measure("figure-click",[&]{
                    mouse(QEvent::MouseButtonPress,Qt::LeftButton);
                    mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
                });
                check(tree->currentItem()&&tree->currentItem()->isSelected()&&
                    tree->currentItem()->data(0,Qt::UserRole+1).toString().toStdString()==path&&
                    session.revision()==revision,"Figure click did not select its Tree row without editing");
                std::cout<<"Assembly figure hover, outline, cycle and confirmation passed"<<std::endl;
                return 0;
            }
            const std::array keys{"origin:plane:xy","origin:plane:yz","origin:plane:xz"};
            for(std::size_t row=0;row<keys.size();++row)for(bool own:{true,false}) {
                measure("arm-"+std::to_string(row)+(own?"-source":"-target"),[&]{table->cellClicked(int(row),own?1:2);});
                QTreeWidgetItem* item{};
                const auto reference_owner=(own?source_id:owner)+":origin";
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==reference_owner&&
                       (*it)->data(0,Qt::UserRole+1).toString().toStdString()==(own?path:parent_path)&&
                       (*it)->data(0,Qt::UserRole+5).toString().toStdString()==keys[row]){item=*it;break;}
                check(item,"Component insertion plane is missing from Tree");
                measure("pick-"+std::to_string(row)+(own?"-source":"-target"),[&]{tree->clearSelection();tree->setCurrentItem(item);tree->itemClicked(item,0);});
                const auto& rows=dialog->placement_references();
                check(rows.size()>row&&(own?rows[row].component_reference:rows[row].target_reference).semantic_key==keys[row],
                    "Component insertion did not accept the selected reference");
            }
            const auto pending=dialog->pending_value();
            check(pending.placement_references.size()==3,"Component insertion lost a reference pair");
            auto oracle=window.workspace_.open_assembly(owner)->session.document();
            *oracle.find_occurrence(occurrence)=pending;oracle.calculate_placement_references();
            check(oracle.find_occurrence(occurrence)->placement==pending.placement,"Component reference placement differs from native equations");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_RETAIN_SCENE")) {
                auto expected=parent_path.empty()?oracle.build_scene():
                    window.workspace_.build_scene_with_assembly_override(top_id,assembly::InstancePath::decode(parent_path),oracle);
                kernel::append_edge_midpoints(expected.original_references);
                const auto near=[](const auto& a,const auto& b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=1e-8;};
                check(expected.vertices.size()==view->mesh().vertices.size() &&
                    std::equal(expected.vertices.begin(),expected.vertices.end(),view->mesh().vertices.begin(),near) &&
                    expected.triangles==view->mesh().triangles && expected.triangle_references==view->mesh().triangle_references,
                    "Retained component preview differs from ordinary material geometry");
                const auto expected_references=document::serialize_viewer_reference_geometry(expected.original_references);
                auto normalized=view->mesh().original_references;
                const auto& reference=expected.original_references;
                double maximum_reference_error=0.;
                const auto coordinate=[&](auto& actual,const auto& expected) {
                    const double error=std::hypot(actual.x-expected.x,actual.y-expected.y,actual.z-expected.z);
                    check(error<=1e-8,"Translated reference coordinate differs from ordinary geometry");
                    maximum_reference_error=std::max(maximum_reference_error,error);actual=expected;
                };
                const auto coordinates=[&](auto& actual,const auto& expected) {
                    check(actual.size()==expected.size(),"Translated reference coordinate count changed");
                    for(std::size_t i=0;i<actual.size();++i)coordinate(actual[i],expected[i]);
                };
                // Translation from a staged frame can differ from direct
                // source-to-world evaluation by double roundoff. Check the
                // established 1e-8 mm coordinate tolerance, then compare every
                // remaining identity, topology, support and metadata bit exactly.
                coordinates(normalized.vertices,reference.vertices);
                check(normalized.edges.size()==reference.edges.size()&&normalized.points.size()==reference.points.size()&&
                    normalized.axes.size()==reference.axes.size(),"Translated reference item count changed");
                for(std::size_t i=0;i<normalized.edges.size();++i) {
                    coordinates(normalized.edges[i].points,reference.edges[i].points);
                    check(bool(normalized.edges[i].exact_spline)==bool(reference.edges[i].exact_spline),
                        "Translated reference lost its authored curve");
                    if(normalized.edges[i].exact_spline)
                        coordinates(normalized.edges[i].exact_spline->poles,reference.edges[i].exact_spline->poles);
                }
                for(std::size_t i=0;i<normalized.points.size();++i)coordinate(normalized.points[i].position,reference.points[i].position);
                for(std::size_t i=0;i<normalized.axes.size();++i)coordinate(normalized.axes[i].point,reference.axes[i].point);
                const auto actual_references=document::serialize_viewer_reference_geometry(normalized);
                if(expected_references!=actual_references) {
                    unsigned differences=0;
                    const auto diagnose=[&](const auto& self,const auto& a,const auto& b,const std::string& path)->void {
                        if(differences>=8||a==b)return;
                        if(a.is_object()&&b.is_object()&&a.size()==b.size()) {
                            for(auto it=a.begin();it!=a.end();++it)if(b.contains(it.key()))self(self,it.value(),b.at(it.key()),path+"/"+it.key());
                            return;
                        }
                        if(a.is_array()&&b.is_array()&&a.size()==b.size()) {
                            for(std::size_t i=0;i<a.size()&&differences<8;++i)self(self,a[i],b[i],path+"/"+std::to_string(i));
                            return;
                        }
                        ++differences;std::cerr<<"Insertion reference difference "<<path<<" expected="<<a.dump().substr(0,160)
                            <<" actual="<<b.dump().substr(0,160)<<'\n';
                    };
                    diagnose(diagnose,expected_references,actual_references,std::string{});
                }
                check(expected_references==actual_references,
                    "Retained component preview changed exact reference geometry or identity");
                std::cout<<"Component insertion reference oracle: maximum coordinate error mm="<<maximum_reference_error
                    <<", exact identities/supports/metadata passed\n";
                check(dialog->property("componentReferenceLabelSceneBuildCount").toUInt()==0,
                    "Component reference labels rebuilt immutable input geometry");
            }
            if(accept_insertion) {
                measure("OK",[&]{dialog->buttons()->button(QDialogButtonBox::Ok)->click();});
                const auto& session=window.workspace_.open_assembly(owner)->session;
                const auto* committed=session.document().find_occurrence(occurrence);
                check(committed && committed->placement==pending.placement &&
                    committed->placement_references==pending.placement_references &&
                    session.document().components.size()==before.document().components.size()+1 &&
                    window.workspace_.displayed_document_id()==top_id && window.workspace_.active_occurrence_path()==parent_path,
                    "Insertion OK lost the chosen frame, references or owning Assembly");
                if(top_id!=owner)check(!window.workspace_.open_assembly(top_id)->session.document().find_occurrence(occurrence),
                    "Insertion into an active subassembly modified its parent's component list");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_INSERT_SAVE")) {
                    const auto target=window.workspace_.open_assembly(owner)->path;
                    const auto sandbox=std::filesystem::canonical("build/verification");
                    const auto relative=std::filesystem::canonical(target).lexically_relative(sandbox);
                    check(owner==top_id&&!relative.empty()&&*relative.begin()!="..",
                        "Insertion save needs an isolated verification copy");
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_INSERT_FILE_MANAGER")) {
                        auto* tabs=window.findChild<QTabBar*>("documentTabs");
                        check(tabs&&window.open_file_manager(QString::fromStdString(
                            document::path_to_utf8(target.parent_path()))),"Cannot open the private working folder");
                        flush();
                        for(int i=0;i<tabs->count();++i)
                            if(tabs->tabData(i).toString().toStdString()==top_id)tabs->setCurrentIndex(i);
                        flush();render_frame();
                        check(view->isVisible()&&window.workspace_.active_document_id()==owner,
                            "Switching from the private folder lost the Assembly");
                    }
                    const auto revision=session.revision();
                    measure("save",[&]{window.save_active_assembly();});
                    check(session.revision()==revision&&!session.is_dirty(),"Assembly save did not preserve the clean revision");
                    const auto loaded=assembly::AssemblyDocument::load(target);
                    const auto* saved=loaded.find_occurrence(occurrence);
                    check(saved&&saved->source_document_id==source_id&&saved->placement==pending.placement&&
                        saved->placement_references==pending.placement_references,
                        "Reopening an insertion lost the component, its frame or its references");
                    measure("resave",[&]{window.save_active_assembly();});
                    check(session.revision()==revision&&!session.is_dirty(),"Repeated save changed revision");
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_INSERT_DIRTY_SOURCE")) {
                        auto& part=*window.workspace_.open_part(source_id);
                        const auto source_relative=std::filesystem::canonical(part.path).lexically_relative(sandbox);
                        check(!source_relative.empty()&&*source_relative.begin()!="..","Save needs an isolated source");
                        auto changed=part.session.document();
                        changed.name+=" [save check]";
                        const auto name=changed.name;
                        part.session.commit_metadata(std::move(changed));
                        measure("dirty-source-save",[&]{window.save_active_assembly();});
                        check(!part.session.is_dirty()&&!session.is_dirty()&&
                            document::PartDocument::load(part.path).name==name,
                            "Assembly save lost a modified source");
                    }
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_INSERT_FILE_MANAGER")) {
                        auto* tabs=window.findChild<QTabBar*>("documentTabs");
                        int files_index=-1;
                        for(int i=0;i<tabs->count();++i)
                            if(tabs->tabData(i).toString().startsWith("files:"))files_index=i;
                        check(files_index>=0,"Missing private File Manager tab after Save");
                        tabs->setCurrentIndex(files_index);flush();
                        const QString path=QString::fromStdString(document::path_to_utf8(target));
                        const auto preview=document_thumbnail_path(path);
                        auto* files=window.findChild<QTreeWidget*>("fileManagerFiles");
                        bool found=false;
                        if(files)for(int row=0;row<files->topLevelItemCount();++row) {
                            const auto* item=files->topLevelItem(row);
                            if(QFileInfo(item->data(0,Qt::UserRole).toString())==QFileInfo(path))
                                found=!item->icon(file_preview_column).isNull();
                        }
                        check(found&&!QImage(preview).isNull(),"Saved Assembly thumbnail missing on return to Files");
                        std::cout<<"Assembly thumbnail and File Manager row after Save passed"<<std::endl;
                    }
                }
                std::cout<<"Component insertion: three pairs and OK preserved owner, placement and references"<<std::endl;
                return 0;
            }
            const bool change_source=qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_SOURCE_CHANGE");
            QByteArray source_file_hash;
            const auto file_hash=[&] {
                QFile input(file);check(input.open(QIODevice::ReadOnly),"Cannot read private insertion source");
                return QCryptographicHash::hash(input.readAll(),QCryptographicHash::Sha256);
            };
            if(change_source) {
                check(std::ranges::any_of(before.document().components,[&](const auto& component) {
                    return component.source_document_id==source_id&&!component.suppressed;
                }),"Source invalidation requires an existing occurrence before insertion");
                source_file_hash=file_hash();
                auto changed=window.workspace_.open_part(source_id)->session.document();
                check(changed.history.size()==1,"Expected a one-feature private insertion source");
                auto& feature=changed.history.front();
                if(feature.feature_kind==document::FeatureKind::Feature) {
                    check(feature.feature.symmetric,"Expected symmetric source geometry");
                    feature.feature.sides[0].length+=3.;
                } else {
                    check(feature.feature_kind==document::FeatureKind::Extrusion&&
                        feature.extrusion.extent_mode==document::ProfileExtentMode::Symmetric,
                        "Expected a symmetric extrusion source");
                    feature.extrusion.length_forward+=3.;
                }
                auto changed_bodies=window.kernel_.evaluate_history(changed.kernel_operations());
                workspace::commit_part_document(window.workspace_,source_id,std::move(changed),std::move(changed_bodies));
                // This explicit fixture edit calculates the source once. The
                // subsequent Cancel must only display that authoritative data.
                calculations=kernel::body_calculation_count.load();
            }
            const auto restores=view->property("preparedSceneRestoreCount").toULongLong();
            measure("cancel",[&]{dialog->buttons()->button(QDialogButtonBox::Cancel)->click();});
            const auto& after=window.workspace_.open_assembly(owner)->session;
            check(after.revision()==before.revision()&&after.document().components.size()==before.document().components.size(),
                "Cancelled component insertion changed document history");
            check(view->camera_state()==before_camera,"Cancelled component insertion changed the camera");
            const auto restored_ray=view->ray_at(view->rect().center());
            const auto same_point=[](const auto& a,const auto& b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=1e-8;};
            const auto same_ray=[](const auto& a,const auto& b,double tolerance) {
                // ray_at starts at the current clipping plane. Its origin may
                // slide along the same ray when annotation bounds change.
                // Verify the visible ray line within one pixel. In a deeply
                // zoomed perspective the float inverse projection changes
                // slightly with the near/far ratio after material is removed.
                // The authored camera slots are checked for exact equality;
                // native placement/reference coordinates retain the 1e-8 gate.
                const kernel::Vec3 delta{a.first.x-b.first.x,a.first.y-b.first.y,a.first.z-b.first.z};
                const auto& d=a.second;
                return std::hypot(delta.y*d.z-delta.z*d.y,delta.z*d.x-delta.x*d.z,delta.x*d.y-delta.y*d.x)<=tolerance&&
                    std::hypot(d.x-b.second.x,d.y-b.second.y,d.z-b.second.z)<=5e-4;
            };
            check(before_ray&&restored_ray&&same_ray(*before_ray,*restored_ray,view->world_tolerance_for_pixels(1)),
                "Cancelled staging changed the actual viewport camera frame");
            const auto restored=view->property("preparedAssemblyReferences")
                .value<std::shared_ptr<const AssemblyReferenceSnapshot>>();
            if(change_source) {
                auto expected=after.document().build_scene();kernel::append_edge_midpoints(expected.original_references);
                check(view->mesh().vertices!=before_vertices&&view->mesh().vertices==expected.vertices&&
                    view->mesh().triangles==expected.triangles&&view->mesh().triangle_references==expected.triangle_references&&
                    document::serialize_viewer_reference_geometry(view->mesh().original_references)==
                        document::serialize_viewer_reference_geometry(expected.original_references),
                    "Cancelled insertion failed to display the changed authoritative Part and its exact references");
                check(view->property("preparedSceneRestoreCount").toULongLong()==restores&&
                    before_prepared&&restored&&restored->prepared!=before_prepared->prepared&&
                    restored->generation==after.data_generation()&&restored->publication==view->base_mesh_revision(),
                    "Changed source reused stale insertion geometry or exact-reference preparation");
                check(file_hash()==source_file_hash,"Unsaved source invalidation wrote the private source file");
                std::cout<<"Insertion Cancel: changed unsaved source invalidated retained geometry and references\n";
            } else {
                check(view->mesh().vertices==before_vertices && view->mesh().triangles==before_triangles &&
                    QCryptographicHash::hash(QByteArray::fromStdString(document::serialize_viewer_reference_geometry(
                        view->mesh().original_references).dump()),QCryptographicHash::Sha256)==before_references,
                    "Cancelled component insertion did not restore exact material and reference identities");
            }
            if(!change_source&&qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_RESTORE_REQUIRED")) {
                check(before_prepared&&restored&&restored->prepared==before_prepared->prepared &&
                    restored->generation==after.data_generation() && restored->publication==view->base_mesh_revision(),
                    "Cancelled insertion did not retain and rebind its exact immutable reference preparation");
            }
            std::cout<<"Component insertion: three reference pairs, native placement, zero material calculations and Cancel passed\n";
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_STAGING_HISTORY")) {
                const auto baseline=after.document().components.size();
                window.insert_component(source_id);flush();render_frame();
                auto* staged=window.component_placement_dialog_;check(staged,"Staging retry dialog missing");
                const auto accepted=staged->pending_value();
                measure("OK",[&]{staged->buttons()->button(QDialogButtonBox::Ok)->click();});
                const auto run=[&](const char* command) {
                    const auto result=window.execute_console_command(QString::fromStdString(
                        commands::Json{{"command",command},{"arguments",commands::Json::object()}}.dump()));
                    check(result.ok,"Staged insertion history command failed");flush();render_frame();
                };
                auto* state=window.workspace_.open_assembly(owner);
                check(state->session.document().components.size()==baseline+1&&
                    state->session.document().find_occurrence(accepted.occurrence_id)->placement==accepted.placement,
                    "Staged insertion OK changed the selected frame");
                run("undo");check(state->session.document().components.size()==baseline,"Staging added an extra Undo transaction");
                run("redo");check(state->session.document().find_occurrence(accepted.occurrence_id)->placement==accepted.placement,
                    "Staged insertion Redo changed its frame");
                const auto saved=std::filesystem::path(file.toStdWString()).parent_path()/"component-staging-history.asmz";
                state->session.document().save(saved);
                const auto reopened=assembly::AssemblyDocument::load(saved);
                check(reopened.find_occurrence(accepted.occurrence_id)->placement==accepted.placement,
                    "Staged insertion native reopen changed its frame");
                check(kernel::body_calculation_count.load()==calculations,"Staging calculated material");
                run("undo");
                std::cout<<"Component insertion staging: actual OK, one Undo/Redo transaction and native reopen passed\n";
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_INSERT_STAGING_MATRIX")) {
                const auto directory=std::filesystem::path(file.toStdWString()).parent_path();
                auto fixed=before.document().components.front();
                if(fixed.source_path.is_relative())fixed.source_path=
                    window.workspace_.open_assembly(owner)->path.parent_path()/fixed.source_path;
                for(bool nested:{false,true})for(bool empty:{false,true})for(unsigned camera_mode=0;camera_mode<3;++camera_mode) {
                    const bool perspective=camera_mode!=0,fly=camera_mode==2;
                    const auto name=std::string("staging-")+(nested?"nested":"root")+
                        (empty?"-empty":"-populated")+(fly?"-fly":perspective?"-perspective":"-ortho");
                    auto owned=assembly::AssemblyDocument::create_default();
                    owned.name=name;if(!empty)owned.components.push_back(fixed);
                    const auto owner_file=directory/(name+".asmz");owned.save(owner_file);
                    auto top=owned;assembly::InstancePath prefix;
                    auto top_file=owner_file;
                    if(nested) {
                        top=assembly::AssemblyDocument::create_default();top.name=name+"-top";
                        auto child=assembly::AssemblyDocument::create_assembly_occurrence("Rotated owner",owned.document_id,owner_file,owned);
                        child.placement={120,-40,70,25,-20,35};prefix=prefix.child(child.occurrence_id);
                        top.components={fixed,child};top_file=directory/(name+"-top.asmz");top.save(top_file);
                    }
                    check(window.open_document_path(QString::fromStdWString(top_file.wstring())),"Staging matrix fixture cannot open");flush();
                    if(nested)check(window.activate_occurrence_for_test(prefix.encoded()),"Cannot activate staging owner");
                    flush();auto* subject=window.viewer_;subject->set_projection_mode(perspective?
                        viewer::ProjectionMode::Perspective:viewer::ProjectionMode::Orthographic);
                    subject->set_fly_navigation_enabled(fly);subject->fit_all();flush();
                    const auto owner_id=window.workspace_.active_document_id();
                    const auto baseline_session=window.workspace_.open_assembly(owner_id)->session;
                    const auto baseline_vertices=subject->mesh().vertices;
                    const auto baseline_triangles=subject->mesh().triangles;
                    const auto baseline_camera=subject->camera_state();
                    const QPointF pixel(subject->width()*.37,subject->height()*.43);
                    const auto baseline_ray=subject->ray_at(pixel);
                    std::cout<<"Component staging matrix starting "<<name<<std::endl;
                    window.insert_component(source_id);flush();
                    auto* placement=window.component_placement_dialog_;check(placement,"Staging matrix insertion dialog missing");
                    const auto staged=placement->pending_value();
                    check(staged.placement.rotation_x==0&&staged.placement.rotation_y==0&&staged.placement.rotation_z==0,
                        "Staging matrix changed local component orientation");
                    check((empty||fly)?(staged.placement==assembly::ComponentPlacement{}):
                        (staged.placement.x!=0||staged.placement.y!=0||staged.placement.z!=0),
                        "Staging matrix violated first-component or populated-owner placement");
                    const auto path=prefix.child(staged.occurrence_id).encoded();
                    const auto scene_origin=window.workspace_.occurrence_point_to_scene(top.document_id,
                        assembly::InstancePath::decode(path),{});
                    const auto restored_local=nested?window.workspace_.occurrence_point_from_scene(top.document_id,prefix,scene_origin):scene_origin;
                    check(same_point(restored_local,kernel::Vec3{staged.placement.x,staged.placement.y,staged.placement.z}),
                        "Staging matrix owner-local frame differs from exact scene transform");
                    if(!empty&&!fly) {
                        // Recover the actual perspective eye from two picker
                        // rays, independently of the staging bounds helper.
                        const QPointF center(subject->width()*.5,subject->height()*.5);
                        const auto a=subject->ray_at(center),b=subject->ray_at(center+QPointF(100,0));
                        check(a&&b,"Staging matrix camera rays unavailable");
                        const auto camera=subject->camera_state();
                        const auto rotation=QQuaternion(camera[0],camera[1],camera[2],camera[3]).conjugated();
                        const auto right=rotation.rotatedVector(QVector3D(1,0,0));
                        const auto dot=[](const auto& u,const auto& v){return u.x*v.x+u.y*v.y+u.z*v.z;};
                        const kernel::Vec3 horizontal{right.x(),right.y(),right.z()};
                        auto eye=a->first;
                        if(perspective) {
                            const kernel::Vec3 offset{b->first.x-eye.x,b->first.y-eye.y,b->first.z-eye.z};
                            const double depth=dot(offset,horizontal)/dot(b->second,horizontal)*dot(b->second,a->second);
                            eye={eye.x-depth*a->second.x,eye.y-depth*a->second.y,eye.z-depth*a->second.z};
                        }
                        double new_right=-std::numeric_limits<double>::infinity(),old_left=-new_right;
                        for(std::size_t triangle=0;triangle<subject->mesh().triangle_references.size();++triangle) {
                            const bool moving=subject->mesh().triangle_references[triangle].instance_path==path;
                            for(unsigned corner=0;corner<3;++corner) {
                                const auto p=subject->mesh().vertices.at(subject->mesh().triangles.at(3*triangle+corner));
                                const kernel::Vec3 delta{p.x-eye.x,p.y-eye.y,p.z-eye.z};
                                const double x=dot(delta,horizontal)/(perspective?dot(delta,a->second):1.);
                                if(moving)new_right=std::max(new_right,x);else old_left=std::min(old_left,x);
                            }
                        }
                        check(std::isfinite(new_right)&&std::isfinite(old_left)&&new_right<old_left,
                            "Staged component overlaps the Assembly in the actual projection");
                    }
                    placement->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                    const auto& cancelled=window.workspace_.open_assembly(owner_id)->session;
                    const auto ray=subject->ray_at(pixel);
                    check(cancelled.revision()==baseline_session.revision()&&
                        cancelled.document().components.size()==baseline_session.document().components.size(),
                        "Staging matrix Cancel changed owning history");
                    check(subject->mesh().vertices==baseline_vertices&&subject->mesh().triangles==baseline_triangles,
                        "Staging matrix Cancel changed surrounding material");
                    check(subject->camera_state()==baseline_camera&&baseline_ray&&ray&&
                        same_ray(*baseline_ray,*ray,subject->world_tolerance_for_pixels(1)),
                        "Staging matrix Cancel changed the actual camera frame");
                    window.insert_component(source_id);flush();placement=window.component_placement_dialog_;
                    check(placement,"Staging matrix navigation retry missing");
                    subject->navigate_camera({17,-9},QQuaternion{},.08,subject->rect().center());flush();
                    const auto navigated_camera=subject->camera_state();
                    const auto navigated_ray=subject->ray_at(pixel);
                    placement->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                    const auto cancelled_ray=subject->ray_at(pixel);
                    if(navigated_ray&&cancelled_ray&&!same_ray(*navigated_ray,*cancelled_ray,subject->world_tolerance_for_pixels(1))) {
                        std::cerr<<"Staging navigation ray "<<name<<" tolerance="<<subject->world_tolerance_for_pixels(1)<<" origin="
                            <<navigated_ray->first.x<<","<<navigated_ray->first.y<<","<<navigated_ray->first.z<<" -> "
                            <<cancelled_ray->first.x<<","<<cancelled_ray->first.y<<","<<cancelled_ray->first.z<<" direction="
                            <<navigated_ray->second.x<<","<<navigated_ray->second.y<<","<<navigated_ray->second.z<<" -> "
                            <<cancelled_ray->second.x<<","<<cancelled_ray->second.y<<","<<cancelled_ray->second.z<<std::endl;
                    }
                    check(subject->camera_state()==navigated_camera&&navigated_ray&&cancelled_ray&&
                        same_ray(*navigated_ray,*cancelled_ray,subject->world_tolerance_for_pixels(1)),
                        "Staging Cancel discarded user navigation");
                    check(kernel::body_calculation_count.load()==calculations,"Staging matrix calculated material");
                    std::cout<<"Component staging matrix "<<name<<": owner frame, Cancel, camera and user navigation passed\n";
                }
            }
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_DRAG_HISTORY")) {
            verify_assembly_drag_history(application,window,*view,render_frame,[&] {
                window.preserve_view_on_refresh_=true;window.refresh_scene();
            });
            if(!drag_fixture.isEmpty()&&!qEnvironmentVariableIsSet("ZIMA_VERIFY_HISTORY_GUARD_CASE")&&
                    !qEnvironmentVariableIsSet("ZIMA_VERIFY_HISTORY_SOURCE_CHANGE_FILE")) {
                auto* regenerate=window.findChild<QAction*>("regenerateDocumentAction");
                check(regenerate&&regenerate->isEnabled(),"Explicit Assembly regeneration unavailable");
                regenerate->trigger();flush();render_frame();
                const auto id=window.workspace_.active_document_id();
                const auto& session=window.workspace_.open_assembly(id)->session;
                const auto poses=session.document().occurrence_snapshot();
                const auto revision=session.revision();
                const auto publication=view->base_mesh_revision();
                const auto builds=view->reference_mesh_build_count();
                const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto calculations=kernel::body_calculation_count.load();
                const auto camera=view->camera_state();
                regenerate->trigger();flush();render_frame();
                check(view->base_mesh_revision()==publication&&view->reference_mesh_build_count()==builds&&
                    view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->camera_state()==camera,
                    "Unchanged Assembly regeneration republished material or reset the camera");
                const auto& after=window.workspace_.open_assembly(id)->session;
                check(after.revision()==revision&&after.document().occurrence_snapshot()==poses&&
                    kernel::body_calculation_count.load()==calculations&&current_assembly_reference_scene(window.workspace_,*view,id),
                    "Unchanged Assembly regeneration changed occurrences, history or reference state");
                verify_assembly_reference_packets(window.workspace_,*view);
                std::cout<<"Explicit unchanged Assembly regeneration reused the published scene and exact references\n";
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAG_REFERENCE_ORACLE")) {
                const auto cached=view->property("preparedAssemblyReferences")
                    .value<std::shared_ptr<const AssemblyReferenceSnapshot>>();
                check(bool(cached),"Drag reference snapshot is missing");
                const auto equivalent=[&](const auto& actual,const auto& expected) {
                    check(actual.vertices==expected.vertices&&actual.triangles==expected.triangles&&
                        actual.triangle_references==expected.triangle_references,"Drag reference topology or coordinates changed");
                    const auto support=[](const auto& a,const auto& b){return bool(a)==bool(b)&&(!a||*a==*b);};
                    for(std::size_t i=0;i<actual.triangle_references.size();++i) {
                        const auto& a=actual.triangle_references[i];const auto& b=expected.triangle_references[i];
                        check(support(a.surface,b.surface)&&support(a.contour_surface,b.contour_surface),
                            "Drag reused an outdated analytic support frame");
                    }
                };
                const auto* root=window.workspace_.open_assembly(cached->document_id);
                check(root&&cached->generation==root->session.data_generation()&&
                    cached->publication==view->base_mesh_revision(),"Drag reference snapshot has a stale generation");
                equivalent(cached->prepared->geometry,assembly::scene_reference_geometry(root->session.document(),view->mesh().original_references));
                std::map<std::string,const assembly::AssemblyDocument*> sources;
                const auto collect=[&](const auto& self,const auto& parent,const std::filesystem::path& file)->void {
                    for(const auto& component:parent.components) {
                        if(component.source_kind!=assembly::ComponentSourceKind::Assembly||component.source_missing||sources.contains(component.source_document_id))continue;
                        auto path=component.source_path;if(path.is_relative())path=file.parent_path()/path;
                        const auto* opened=window.workspace_.open_assembly(component.source_document_id);
                        const auto* document=opened?&opened->session.document():window.workspace_.cached_assembly_source_document(path,component.source_document_id);
                        check(document,"Drag oracle cannot resolve a nested source");
                        sources.emplace(component.source_document_id,document);self(self,*document,path);
                    }
                };
                collect(collect,root->session.document(),root->path);
                for(const auto& item:*cached->prepared->nested) {
                    check(sources.contains(item.document_id),"Drag oracle omitted a nested reference source");
                    equivalent(item.references(),assembly::scene_reference_geometry(*sources.at(item.document_id),item.source->mesh.original_references));
                }
                std::cout<<"Drag analytic reference-frame oracle passed\n";
            }
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PART_HOLE_REFRESH")) {
            const auto commit_profile=[&](const document::Placement& placement,double radius,double depth) {
                // Seed a small native circle inside the measured source facet.
                // Draft construction is fixture setup; confirmation below uses
                // the real new-Extrusion Properties OK and event-loop teardown.
                auto profile=sketcher::Sketch::create_default();profile.plane_auto=false;
                static_cast<void>(profile.add_circle(0,0,radius));
                auto feature=document::PartDocument::create_feature_container(profile.id);
                feature.feature.type=document::FeatureType::Modeling;
                feature.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
                feature.feature.sides[0].length=depth;
                const bool add=qEnvironmentVariableIsSet("ZIMA_VERIFY_ADDITIVE_PROFILE");
                feature.combine_mode=add?document::CombineMode::Add:document::CombineMode::Subtract;
                feature.placement=placement;profile.owner_container_id=feature.id;
                const auto source_id=window.workspace_.active_document_id();
                window.pending_profile_feature_=feature;window.property_owned_sketch_draft_=profile;
                window.show_primitive_properties(feature.feature_kind);
                flush();render_frame();
                auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.properties_dialog_);
                check(dialog&&dialog->isVisible()&&dialog->pending_value().combine_mode==feature.combine_mode,
                    "Changed profile fixture opened the wrong Extrusion Properties");
                const auto verify_owned_return=[&](const char* phase) {
                    if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_OWNED_SKETCH_RETURN"))return;
                    const auto documents=window.execute_console_command("documents").data;
                    for(int repeat=0;repeat<2;++repeat) {
                        const auto input_vertices=view->mesh().vertices;
                        const auto input_triangles=view->mesh().triangles;
                        const auto input_faces=view->mesh().triangle_references;
                        const auto input_references=QCryptographicHash::hash(QByteArray::fromStdString(
                            document::serialize_viewer_reference_geometry(view->mesh().original_references).dump()),
                            QCryptographicHash::Sha256);
                        auto* open=dialog->findChild<QPushButton*>("featureSketchButton");
                        check(open&&open->isEnabled(),"Owned Extrusion Sketch entry missing");
                        open->click();flush();render_frame();
                        QElapsedTimer settle;settle.start();
                        const auto running=[&] {
                            const auto animations=view->findChildren<QVariantAnimation*>();
                            return std::ranges::any_of(animations,[](const auto* animation) {
                                return animation->state()==QAbstractAnimation::Running;
                            });
                        };
                        while(running()&&settle.elapsed()<5000) {
                            QEventLoop loop;QTimer::singleShot(16,&loop,&QEventLoop::quit);loop.exec();
                        }
                        check(!running()&&window.active_sketch_for_test(),"Owned Extrusion Sketch did not become ready");
                        if(std::string_view(phase)=="edit"&&repeat==1) {
                            const auto original=window.active_sketch_for_test()->circles.front().radius;
                            std::string dimension;
                            check(window.mutate_active_sketch([&](auto& sketch) {
                                auto radius=sketch.create_circle_radius_dimension(sketch.circles.front().id);
                                dimension=radius.id;sketch.apply_dimension(radius);
                            }),"Cannot dimension the private owned circle");
                            for(const double factor:{1.1,.9}) {
                                check(window.mutate_active_sketch([&](auto& sketch) {
                                    check(sketch.set_dimension_value(dimension,original*factor),"Owned circle radius edit failed");
                                }),"Cannot change the private owned radius");
                                check(std::abs(window.active_sketch_for_test()->circles.front().radius-original*factor)<1e-8,
                                    "Owned circle dimension did not change its exact radius");
                            }
                            flush();render_frame();
                        }
                        const auto sketch=window.active_sketch_for_test()->serialized();
                        const auto publications=view->base_mesh_revision(),references=view->reference_mesh_build_count();
                        const auto refreshes=view->property("sourceRefreshCount").toULongLong();
                        const auto calculations=kernel::body_calculation_count.load();
                        auto* finish=window.findChild<QAction*>("finishSketchAction");
                        check(finish&&finish->isEnabled(),"Owned Extrusion Sketch finish missing");
                        QElapsedTimer elapsed;elapsed.start();finish->trigger();flush();render_frame();
                        std::cout<<"Assembly owned Extrusion Sketch return phase="<<phase<<" repeat="<<repeat
                            <<" ready_ms="<<elapsed.nsecsElapsed()/1e6
                            <<" publications="<<view->base_mesh_revision()-publications
                            <<" reference_builds="<<view->reference_mesh_build_count()-references
                            <<" source_refreshes="<<view->property("sourceRefreshCount").toULongLong()-refreshes<<std::endl;
                        dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.properties_dialog_);
                        check(dialog&&dialog->isVisible()&&!window.active_sketch_for_test(),"Owned Extrusion Sketch did not return to Properties");
                        check(window.property_owned_sketch_draft_&&window.property_owned_sketch_draft_->serialized()==sketch,
                            "Owned Extrusion return changed the private Sketch definition");
                        check(window.execute_console_command("documents").data==documents&&
                            kernel::body_calculation_count.load()==calculations,"Owned Sketch return calculated or committed geometry");
                        check(view->mesh().vertices==input_vertices&&view->mesh().triangles==input_triangles&&
                            view->mesh().triangle_references==input_faces&&input_references==QCryptographicHash::hash(
                                QByteArray::fromStdString(document::serialize_viewer_reference_geometry(view->mesh().original_references).dump()),
                                QCryptographicHash::Sha256),"Owned Sketch return changed rollback geometry or exact reference identities");
                        if(std::string_view(phase)=="edit")check(view->reference_mesh_build_count()==references,
                            "Owned Sketch return rebuilt its unchanged rollback reference packet");
                    }
                };
                verify_owned_return("create");
                auto* ok=dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                check(ok&&ok->isEnabled(),"Changed profile fixture has no enabled OK");
                QElapsedTimer timer;timer.start();ok->click();
                const auto clicked=timer.nsecsElapsed();flush();
                const auto flushed=timer.nsecsElapsed();render_frame();
                const auto presented=timer.nsecsElapsed();
                std::cout<<(qEnvironmentVariableIsSet("ZIMA_VERIFY_HOLE_ACTIVE_PART")?"Assembly":"Part")
                    <<" changed "<<(add?"additive":"subtractive")<<" Extrusion OK ready ms="<<presented/1e6
                    <<" click_ms="<<clicked/1e6<<" events_ms="<<(flushed-clicked)/1e6
                    <<" presented_frame_ms="<<(presented-flushed)/1e6<<std::endl;
                check(!window.properties_dialog_,"Changed Extrusion OK did not commit and close");
                const auto* part=window.workspace_.open_part(source_id);
                const auto* committed=part?part->session.document().find_container(feature.id):nullptr;
                check(committed&&committed->combine_mode==feature.combine_mode,
                    "Changed Extrusion OK lost its combination mode");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_OWNED_SKETCH_RETURN")) {
                    const auto documents=window.execute_console_command("documents").data;
                    window.show_primitive_properties(feature.feature_kind,feature.id);flush();render_frame();
                    dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.properties_dialog_);
                    check(dialog&&dialog->isVisible(),"Committed Extrusion Properties did not reopen");
                    verify_owned_return("edit");
                    dialog->reject();flush();render_frame();
                    check(window.execute_console_command("documents").data==documents,
                        "Cancelling existing owned Sketch inspection changed the document");
                }
                return feature.id;
            };
            verify_assembly_part_hole_refresh(application,window,*view,window.workspace_,render_frame,commit_profile);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_LIFECYCLE")) {
            verify_assembly_sketch_lifecycle(application,window,*view,render_frame);
            // Exercise the first real reference command against the changed
            // source in the same process, without reopening or prewarming it.
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_ENTRY"))
                verify_assembly_reference_entry(application,window,*view,render_frame);
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_STANDALONE_PART_PROPERTIES")) {
            verify_standalone_part_properties(application,window,*view,render_frame);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_ENTRY")) {
            verify_assembly_reference_entry(application,window,*view,render_frame);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PROPERTIES")) {
            verify_existing_assembly_properties(application,window,*view,render_frame);return 0;
        }
        const auto state=window.execute_console_command("documents").data;
        const auto revision=view->base_mesh_revision();
        const auto calculations=kernel::body_calculation_count.load();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SHADING")) {
            for(int sample=0;sample<3;++sample) {
                std::vector<float> old,now;double old_ms{},now_ms{};
                const auto baseline=[&]{timer.restart();old=zima::test::reference_shaded_triangle_vertices(mesh);old_ms=timer.nsecsElapsed()/1e6;};
                const auto changed=[&]{timer.restart();now=viewer::shaded_triangle_vertices(mesh);now_ms=timer.nsecsElapsed()/1e6;};
                if(sample%2){changed();baseline();}else{baseline();changed();}
                check(old.size()==now.size()&&(old.empty()||std::memcmp(old.data(),now.data(),old.size()*sizeof(float))==0),
                    "Assembly shading index changed vertex or normal bytes");
                std::cout<<"Assembly shading sample="<<sample<<" baseline_ms="<<old_ms<<" indexed_ms="<<now_ms
                    <<" floats="<<now.size()<<" byte_exact=true"<<std::endl;
            }
            check(kernel::body_calculation_count.load()==calculations&&view->base_mesh_revision()==revision,
                "Shading comparison changed the model");
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_IDENTIFIER_STORAGE")) {
            // Isolated representation experiment; the application packet stays
            // untouched. Timings are identity storage only, not a product speedup.
            const auto& source=view->mesh().original_references;
            const bool face_fields=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_FACE_IDENTIFIER_STORAGE");
            const std::vector<std::string_view> fields=face_fields
                ?std::vector<std::string_view>{"face-owner","face-semantic"}
                :std::vector<std::string_view>{"occurrence"};
            for(const auto field:fields) {
            std::vector<std::string_view> paths;
            paths.reserve(source.triangle_references.size()+source.edges.size()+source.points.size()+source.axes.size());
            for(const auto& ref:source.triangle_references)paths.push_back(field=="face-owner"
                ?std::string_view(ref.owner_id):field=="face-semantic"?std::string_view(ref.semantic_key):std::string_view(ref.instance_path));
            if(!face_fields) {
                for(const auto& item:source.edges)paths.push_back(item.reference.instance_path);
                for(const auto& item:source.points)paths.push_back(item.reference.instance_path);
                for(const auto& item:source.axes)paths.push_back(item.reference.instance_path);
            }
            using SharedPath=std::shared_ptr<const std::string>;
            for(int pass=0;pass<3;++pass) {
                std::vector<std::string> plain;
                std::vector<SharedPath> shared;
                double plain_build{},shared_build{},plain_copy{},shared_copy{},plain_destroy{},shared_destroy{};
                std::size_t unique{};
                const auto build_plain=[&] {
                    timer.restart();plain.reserve(paths.size());
                    for(const auto path:paths)plain.emplace_back(path);
                    plain_build=timer.nsecsElapsed()/1e6;
                };
                const auto build_shared=[&] {
                    timer.restart();
                    std::unordered_map<std::string_view,SharedPath> pool;
                    shared.reserve(paths.size());SharedPath last;
                    for(const auto path:paths) {
                        if(!last||*last!=path) {
                            const auto found=pool.find(path);
                            if(found!=pool.end())last=found->second;
                            else {
                                last=std::make_shared<const std::string>(path);
                                // Pool keys borrow the immutable value owned by
                                // their entry, not reallocatable source geometry.
                                pool.emplace(*last,last);
                            }
                        }
                        shared.push_back(last);
                    }
                    unique=pool.size();pool.clear();last.reset();
                    shared_build=timer.nsecsElapsed()/1e6;
                };
                if(pass%2){build_shared();build_plain();}else{build_plain();build_shared();}
                std::vector<std::string> plain_clone;
                std::vector<SharedPath> shared_clone;
                const auto copy_plain=[&]{timer.restart();plain_clone=plain;plain_copy=timer.nsecsElapsed()/1e6;};
                const auto copy_shared=[&]{timer.restart();shared_clone=shared;shared_copy=timer.nsecsElapsed()/1e6;};
                if(pass%2){copy_shared();copy_plain();}else{copy_plain();copy_shared();}
                for(std::size_t i=0;i<paths.size();++i)
                    check(plain_clone[i]==paths[i]&&*shared_clone[i]==paths[i],"Path-storage experiment changed identity text");
                timer.restart();plain.clear();plain.shrink_to_fit();plain_destroy=timer.nsecsElapsed()/1e6;
                timer.restart();shared.clear();shared.shrink_to_fit();shared_destroy=timer.nsecsElapsed()/1e6;
                // Both copies remain independently valid after their source
                // containers and the temporary intern pool have been retired.
                for(std::size_t i=0;i<paths.size();++i)
                    check(plain_clone[i]==paths[i]&&*shared_clone[i]==paths[i],"Path-storage clone outlived its identity");
                std::cout<<"Assembly path-storage study field="<<field<<" sample="<<pass<<" entries="<<paths.size()<<" unique="<<unique
                    <<" plain_build_ms="<<plain_build<<" shared_build_ms="<<shared_build
                    <<" plain_copy_ms="<<plain_copy<<" shared_copy_ms="<<shared_copy
                    <<" plain_retire_ms="<<plain_destroy<<" shared_retire_ms="<<shared_destroy
                    <<" exact=true product_change=false"<<std::endl;
            }
            }
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_INDEX")) {
            // Read-only attribution of command preparation cost. This does not
            // change reference entry or defer its work to the first hover.
            const auto& source=view->mesh().original_references;
            {
                struct TextStatistics {
                    std::size_t count{},bytes{},longest{};
                    std::unordered_map<std::string_view,std::size_t> values;
                    void add(std::string_view value) {
                        ++count;bytes+=value.size();longest=std::max(longest,value.size());++values[value];
                    }
                };
                std::array<TextStatistics,3> stats;
                const auto add=[&](const auto& ref) {
                    stats[0].add(ref.instance_path);stats[1].add(ref.owner_id);stats[2].add(ref.semantic_key);
                };
                for(const auto& ref:source.triangle_references)add(ref);
                for(const auto& value:source.edges)add(value.reference);
                for(const auto& value:source.points)add(value.reference);
                for(const auto& value:source.axes)add(value.reference);
                const std::array names{"occurrence","owner","semantic"};
                for(std::size_t i=0;i<stats.size();++i) {
                    const auto& s=stats[i];std::size_t unique_bytes{};
                    for(const auto& [value,count]:s.values)unique_bytes+=value.size();
                    std::cout<<"Assembly reference identifier field="<<names[i]<<" entries="<<s.count
                        <<" mean_bytes="<<(s.count?double(s.bytes)/s.count:0.)<<" max_bytes="<<s.longest
                        <<" repeated_text_bytes="<<s.bytes<<" unique_texts="<<s.values.size()
                        <<" unique_text_bytes="<<unique_bytes<<std::endl;
                }
            }
            std::vector<document::ConstructionReference> queries;
            const auto sample=[&](const auto& values,auto reference) {
                for(std::size_t i=0;i<values.size();i+=std::max<std::size_t>(1,values.size()/32)) {
                    const auto& ref=reference(values[i]);
                    queries.push_back({ref.instance_path,ref.owner_id,ref.semantic_key});
                }
            };
            sample(source.triangle_references,[](const auto& ref)->const auto&{return ref;});
            sample(source.edges,[](const auto& value)->const auto&{return value.reference;});
            sample(source.points,[](const auto& value)->const auto&{return value.reference;});
            sample(source.axes,[](const auto& value)->const auto&{return value.reference;});
            queries.push_back({"missing occurrence","missing owner","missing reference"});
            for(int pass=0;pass<3;++pass) {
                std::unique_ptr<test::ReferencePlacementGeometryIndex> old;
                std::unique_ptr<document::PlacementReferenceGeometryIndex> now;
                double old_ms{},now_ms{};
                const auto baseline=[&]{timer.restart();old=std::make_unique<test::ReferencePlacementGeometryIndex>(source);check(old->contains(queries.front()),"Baseline first lookup failed");old_ms=timer.nsecsElapsed()/1e6;};
                const auto changed=[&]{timer.restart();now=std::make_unique<document::PlacementReferenceGeometryIndex>(source);check(now->contains(queries.front()),"Indexed first lookup failed");now_ms=timer.nsecsElapsed()/1e6;};
                if(pass%2){changed();baseline();}else{baseline();changed();}
                for(const auto& ref:queries)check(old->contains(ref)==now->contains(ref),"Compact index changed reference availability");
                check(document::serialize_viewer_reference_geometry(old->select(queries)).dump()==
                    document::serialize_viewer_reference_geometry(now->select(queries)).dump(),
                    "Compact index changed selected geometry, identity or traversal order");
                std::cout<<"Assembly reference index sample="<<pass<<" baseline_ms="<<old_ms<<" indexed_ms="<<now_ms
                    <<" queries="<<queries.size()<<" includes_first_lookup=true exact=true"<<std::endl;
            }
            timer.restart();
            auto index=std::make_unique<document::PlacementReferenceGeometryIndex>(view->mesh().original_references);
            std::cout<<"Assembly reference index construction ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            timer.restart();
            const auto empty=index->select({});
            check(empty.vertices.empty()&&empty.triangles.empty()&&empty.edges.empty()&&
                empty.points.empty()&&empty.axes.empty(),"Empty reference entry selected unrelated geometry");
            std::cout<<"Assembly reference index empty selection ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            timer.restart();check(index->contains(queries.front()),"Deferred first reference lookup failed");
            std::cout<<"Assembly reference index first lookup ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            timer.restart();index.reset();
            std::cout<<"Assembly reference index destruction ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_COMMANDS")) {
            const bool all_commands=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ALL_COMMANDS");
            const auto command_group=qEnvironmentVariable("ZIMA_VERIFY_COMMAND_GROUP");
            const bool mechanical_support=qEnvironmentVariableIsSet("ZIMA_VERIFY_MECHANICAL_SUPPORT");
            const bool surface_support=qEnvironmentVariableIsSet("ZIMA_VERIFY_SURFACE_SUPPORT");
            std::string mechanical_support_owner;
            std::vector<std::string> surface_support_owners;
            if(all_commands) {
                const auto context=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT");
                if(!context.isEmpty()) {
                    std::map<std::string,std::size_t> faces;
                    for(const auto& face:view->mesh().triangle_references)if(!face.instance_path.empty()&&face.surface&&
                            face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)++faces[face.instance_path];
                    check(!faces.empty(),"Command inventory has no representative source");
                    auto path=assembly::InstancePath::decode(std::ranges::max_element(faces,{},[](const auto& entry){return entry.second;})->first);
                    const auto requested=qEnvironmentVariable("ZIMA_VERIFY_COMMAND_INSTANCE_PATH");
                    if(!requested.isEmpty()) {
                        check(faces.contains(requested.toStdString()),"Requested command occurrence has no visible planar geometry");
                        path=assembly::InstancePath::decode(requested.toStdString());
                    }
                    QThreadPool::globalInstance()->waitForDone();
                    const auto activation_calculations=kernel::body_calculation_count.load();
                    const auto activation_publication=view->base_mesh_revision();
                    QElapsedTimer activation_timer;activation_timer.start();
                    if(context=="standalone")check(window.open_component_source(path.encoded()),"Cannot open standalone command fixture");
                    else {
                        if(context=="assembly") {check(path.occurrence_ids.size()>1,"Command fixture has no nested Assembly");path.occurrence_ids.pop_back();}
                        else check(context=="part","Unknown command inventory context");
                        check(window.activate_occurrence_for_test(path.encoded()),"Cannot activate command inventory context");
                    }
                    flush();render_frame();
                    std::cout<<"Command context activation ready ms="<<activation_timer.nsecsElapsed()/1e6
                        <<" path="<<path.encoded()<<" body_calculations="
                        <<kernel::body_calculation_count.load()-activation_calculations<<std::endl;
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ACTIVATION_NO_REBUILD"))
                        check(view->base_mesh_revision()==activation_publication&&
                            kernel::body_calculation_count.load()==activation_calculations,
                            "Activation rebuilt unchanged material instead of retaining the presented source");
                    const auto valid_feature=qEnvironmentVariable("ZIMA_VERIFY_EXPECT_VALID_FEATURE");
                    if(!valid_feature.isEmpty()) {
                        QTreeWidgetItem* found{};
                        for(QTreeWidgetItemIterator it(window.tree_);*it&&!found;++it)
                            if((*it)->data(0,Qt::UserRole).toString()==valid_feature&&
                                    (*it)->data(0,Qt::UserRole+1).toString().toStdString()==path.encoded()&&
                                    (*it)->data(0,Qt::UserRole+3)=="part-container")found=*it;
                        check(found,"Expected native feature is absent from the active occurrence Tree");
                        check(!found->data(0,missing_reference_role).toBool()&&
                            found->data(0,reference_issue_role).toString().isEmpty(),
                            "Expected valid feature still has a Tree reference/calculation error");
                        std::cout<<"Saved feature Tree valid: "<<valid_feature.toStdString()<<std::endl;
                    }
                }
                if(mechanical_support||surface_support) {
                    check((mechanical_support&&command_group=="mechanical")||(surface_support&&command_group=="surface"),
                        "Native support fixture requires its command inventory");
                    window.deactivate_active_occurrence_for_test();flush();
                    auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Cylinder fixture tabs missing");
                    const auto root_tab=tabs->tabData(tabs->currentIndex());
                    const auto fixture=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalFilePath();
                    check(QDir::fromNativeSeparators(fixture).contains("/build/verification/",Qt::CaseInsensitive),
                        "Cylinder fixture requires a private Assembly copy");
                    workspace::Workspace source;kernel::OcctKernel engine;
                    auto native=document::PartDocument::create_default();const auto source_id=native.document_id;
                    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Native support"));
                    native.set_body_history(std::move(graph));
                    const auto file=std::filesystem::path(fixture.toStdWString()).parent_path()/
                        ((mechanical_support?"mechanical-support-":"surface-support-")+source_id+".prtz");
                    if(mechanical_support) {
                        source.add_part(native);source.activate(source_id);
                        auto profile=sketcher::Sketch::create_default();profile.plane_auto=false;
                        static_cast<void>(profile.add_circle(0,0,15));
                        auto shaft=document::PartDocument::create_feature_container(profile.id);
                        shaft.feature.sides[0].length=90;shaft.placement.x=6000;mechanical_support_owner=shaft.id;
                        workspace::commit_profile(source,engine,source_id,shaft,workspace::ProfileEditMode::Create,profile);
                        const auto& session=source.open_part(source_id)->session;
                        session.document().save(file,session.calculated_boundaries());
                    } else {
                        const std::array<kernel::Vec3,4> corners{{{0,0,0},{100,0,0},{100,80,0},{0,80,0}}};
                        for(unsigned side=0;side<2;++side) {
                            auto feature=document::create_general_surface();
                            for(unsigned i=0;i<4;++i) {
                                auto sketch=sketcher::Sketch::from_serialized(feature.general_surface.boundaries[i].sketch_serialized);
                                static_cast<void>(sketch.add_segment(corners[i].x,corners[i].y,corners[(i+1)%4].x,corners[(i+1)%4].y));
                                feature.general_surface.boundaries[i].sketch_serialized=sketch.serialized();
                            }
                            feature.placement.x=6000;
                            if(side){feature.placement.x+=50;feature.placement.z=50;feature.placement.rotation_y=90;feature.placement.absolute_rotation_y=90;}
                            native.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
                            surface_support_owners.push_back(feature.id);native.history.push_back(std::move(feature));
                        }
                        const auto calculated=workspace::calculate_part_with_resolved_references(
                            engine,native,nullptr,{.refresh_physical_properties=true});
                        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Native surface fixture calculation failed");
                        std::cout<<"Native surface fixture area="<<calculated.back().surface_area
                            <<" current="<<calculated.back().physical_properties_current<<std::endl;
                        check(calculated.back().physical_properties_current&&std::abs(calculated.back().surface_area-2.*100.*80.)<1.e-6,
                            "Native surface fixture lost its two exact rectangular faces");
                        native.save(file,calculated);
                    }
                    check(window.open_document_path(QString::fromStdWString(file.wstring())),"Cylinder source did not open");flush();
                    bool restored=false;
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==root_tab){tabs->setCurrentIndex(i);restored=true;break;}
                    check(restored,"Cylinder fixture root tab missing");flush();
                    const auto inserted=window.execute_console_command(QString::fromStdString(commands::Json{
                        {"command","component.insert"},{"arguments",{{"source",source_id},{"name","Native support timing"}}}}.dump()));
                    check(inserted.ok,"Cylinder fixture insertion failed");flush();
                    const auto path=assembly::InstancePath{}.child(inserted.data.at("occurrence").get<std::string>()).encoded();
                    check(window.activate_occurrence_for_test(path),"Cylinder fixture activation failed");flush();render_frame();
                    std::vector<kernel::Vec3> points;
                    const auto& mesh=view->mesh();
                    for(std::size_t i=0;i<mesh.triangle_references.size();++i)
                        if((mesh.triangle_references[i].owner_id==mechanical_support_owner||
                                std::ranges::find(surface_support_owners,mesh.triangle_references[i].owner_id)!=surface_support_owners.end())&&
                                mesh.triangle_references[i].instance_path==path)
                            for(int j=0;j<3;++j)points.push_back(mesh.vertices.at(mesh.triangles.at(3*i+j)));
                    check(!points.empty(),"Cylinder fixture has no displayed material");
                    view->fit_points(points);flush();render_frame();
                    // Finish the independently created/imported source's
                    // queued publication before timing its first command.
                    // This is fixture loading, not command prewarming.
                    QThreadPool::globalInstance()->waitForDone();
                    for(int stable=0,attempt=0;stable<2;++attempt) {
                        check(attempt<20,"Cylinder fixture publications did not settle");
                        const auto publication=view->base_mesh_revision();
                        QEventLoop loop;QTimer::singleShot(50,&loop,&QEventLoop::quit);loop.exec();
                        flush();render_frame();
                        stable=view->base_mesh_revision()==publication?stable+1:0;
                    }
                    std::cout<<"Native support fixture ready; explicit source calculation and loading are outside command timing"<<std::endl;
                }
                if(!command_group.isEmpty()) {
                    const int mode=command_group=="sheet"?2:command_group=="surface"?3:
                        command_group=="mechanical"?9:command_group=="modeling"?0:
                        command_group=="assembly"?1:-1;
                    check(mode>=0,"Unknown command inventory group");
                    auto* application_action=window.findChild<QAction*>(QStringLiteral("applicationModeAction%1").arg(mode));
                    check(application_action&&application_action->isEnabled(),"Command inventory application unavailable");
                    application_action->trigger();flush();render_frame();
                }
            }
            const auto before=window.execute_console_command("documents").data;
            // Explicit private-fixture calculation is setup, outside every
            // measured interactive operation and its no-calculation guard.
            const auto command_calculations=kernel::body_calculation_count.load();
            const auto camera=view->camera_state();
            const auto triangles=view->mesh().triangles.size();
            const auto material_vertices=all_commands?view->mesh().vertices:std::vector<kernel::Vec3>{};
            const auto material_triangles=all_commands?view->mesh().triangles:std::vector<std::uint32_t>{};
            const auto material_faces=all_commands?view->mesh().triangle_references:std::vector<kernel::FaceReference>{};
            bool preview_ok=true;
            const auto measure=[&](const char* name,auto operation) {
                QThreadPool::globalInstance()->waitForDone();
                const auto publications=view->base_mesh_revision();
                const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto adjacency=view->property("gpuAdjacencyBuildCount").toULongLong();
                const auto cached=view->property("gpuAdjacencyCachedRestoreCount").toULongLong();
                const auto surface_batches=view->property("surfaceBatchBuildCount").toULongLong();
                const auto source_refreshes=view->property("sourceRefreshCount").toULongLong();
                const auto appearance_builds=view->property("appearanceStyleBuildCount").toULongLong();
                const auto prepared_restores=view->property("preparedSceneRestoreCount").toULongLong();
                const auto reference_builds=view->reference_mesh_build_count();
                double first_presentation_ms=-1;
                const bool tab_return=std::string_view(name).find("return-to-assembly")!=std::string_view::npos;
                QTimer first_presentation;first_presentation.setInterval(0);
                QObject::connect(&first_presentation,&QTimer::timeout,[&] {
                    auto* retained=window.findChild<QWidget*>("documentViewTransition");
                    if(!retained||!retained->isVisible()||!retained->property("retainedFrame").toBool())return;
                    first_presentation_ms=timer.nsecsElapsed()/1e6;first_presentation.stop();
                });
                std::cout<<"Assembly command beginning "<<name<<std::endl;
                timer.restart();if(tab_return)first_presentation.start();
                operation();const double action_ms=timer.nsecsElapsed()/1e6;
                first_presentation.stop();flush();const double events_ms=timer.nsecsElapsed()/1e6-action_ms;
                double camera_settle_ms{};
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_SKETCH_CAMERA_SETTLED")&&
                        (std::string_view(name)=="owned-sketch-enter"||std::string_view(name)=="owned-sketch-guide-enter")) {
                    QElapsedTimer settle;settle.start();
                    const auto running=[&] {
                        const auto animations=view->findChildren<QVariantAnimation*>();
                        return std::ranges::any_of(animations,[](const auto* animation){return animation->state()==QAbstractAnimation::Running;});
                    };
                    while(running()&&settle.elapsed()<5000) {
                        QEventLoop loop;QTimer::singleShot(16,&loop,&QEventLoop::quit);loop.exec();
                    }
                    check(!running(),"Sketch camera did not settle");
                    camera_settle_ms=settle.nsecsElapsed()/1e6;
                }
                render_frame();
                if(tab_return) {
                    check(first_presentation_ms>=0,"Assembly tab did not present its retained model before refresh");
                    std::cout<<"Assembly tab first retained frame ms="<<first_presentation_ms<<std::endl;
                }
                std::cout<<"Assembly command "<<name<<" ms="<<timer.nsecsElapsed()/1e6
                    <<" action_ms="<<action_ms<<" event_ms="<<events_ms<<" camera_settle_ms="<<camera_settle_ms
                    <<" scene_publications="<<view->base_mesh_revision()-publications
                    <<" gpu_uploads="<<view->property("gpuMeshUploadCount").toULongLong()-uploads
                    <<" adjacency_builds="<<view->property("gpuAdjacencyBuildCount").toULongLong()-adjacency
                    <<" cached_adjacency_restores="<<view->property("gpuAdjacencyCachedRestoreCount").toULongLong()-cached
                    <<" surface_batch_builds="<<view->property("surfaceBatchBuildCount").toULongLong()-surface_batches
                    <<" source_refreshes="<<view->property("sourceRefreshCount").toULongLong()-source_refreshes
                    <<" appearance_builds="<<view->property("appearanceStyleBuildCount").toULongLong()-appearance_builds<<std::endl;
                std::cout<<"Assembly prepared scene restores="
                    <<view->property("preparedSceneRestoreCount").toULongLong()-prepared_restores
                    <<" reference_builds="<<view->reference_mesh_build_count()-reference_builds<<std::endl;
                check(kernel::body_calculation_count.load()==command_calculations,"Opening or cancelling a command calculated material");
            };
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PROGRESSIVE_PREVIEWS")) {
#include "assembly_progressive_preview_verification.inc"
            }
            std::vector<const char*> command_names={"constructionPointAction","featurePrototypeAction","featureShortcut0Action","patternAction"};
            const bool owned_sketch=qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_OWNED_SKETCH");
            if(all_commands)command_names={"constructionPointAction","constructionAxisAction","constructionPlaneAction","sketchAction",
                "curve3DAction","featurePrototypeAction","featureShortcut0Action","featureShortcut1Action","featureShortcut2Action",
                "featureShortcut3Action","featureShortcut4Action","featureShortcut5Action","extrusionAction","revolutionAction",
                "sweep2dAction","sweep3DAction","helicalCurveAction","helicalSweepAction","loftAction","filletAction","chamferAction",
                "shellAction","threadAction","holesAction","shaftThreadAction","drillPointAction","mirrorAction","patternAction","bodyScaleAction"};
            if(command_group=="modeling")command_names={"modelTwistAction","projectionAction","projectionReliefAction",
                "wrapSketchAction","wrapReliefAction","surfaceFeatureAction","straightenAction","restoreShapeAction"};
            if(command_group=="assembly")command_names={"assemblyProjectCurveAction","assemblyWrapCurveAction"};
            if(command_group=="mechanical")command_names={"mechKeywayAction","mechGrooveAction","mechSplineAction","mechFineSplineAction","mechInvoluteSplineAction",
                "mechGearAction","mechInternalGearAction","mechBevelGearAction","mechWormAction","mechWormWheelAction","mechVPulleyAction"};
            if(mechanical_support)command_names={"mechKeywayAction","mechGrooveAction","mechSplineAction","mechFineSplineAction","mechInvoluteSplineAction"};
            if(command_group=="surface")command_names={"generalSurfaceAction","boundarySurfaceAction","surfaceSewingAction",
                "surfaceIntersectionAction","surfaceTrimAction","surfaceFromSolidAction","surfaceThickenAction"};
            if(surface_support)command_names={"boundarySurfaceAction","surfaceSewingAction","surfaceIntersectionAction","surfaceTrimAction","surfaceThickenAction"};
            if(command_group=="sheet")command_names={"sheetFromBodyAction","flatAction","bendAction","lineBendAction",
                "sheetProfileAction","sheetRevolutionAction","twistedSheetAction","sheetFormAction",
                "sheetTransitionAction","rectangularSheetTransitionAction","sheetCutAction","unbendAction","bendBackAction"};
            if(owned_sketch)command_names=command_group=="sheet"
                ? std::vector<const char*>{"flatAction","lineBendAction","sheetProfileAction"}
                : std::vector<const char*>{"extrusionAction","revolutionAction","sweep2dAction","helicalCurveAction","helicalSweepAction"};
            if(all_commands&&!qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_COMMAND_ONLY").isEmpty()) {
                const auto requested=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_COMMAND_ONLY");
                const auto found=std::ranges::find_if(command_names,[&](const auto* name){return requested==QLatin1String(name);});
                check(found!=command_names.end(),"Requested command is absent from the inventory");
                const auto* name=*found;command_names.assign(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_SCENE_ORACLE")?1:3,name);
            }
            std::size_t opened_commands{},disabled_commands{};
            for(const auto* command:command_names) {
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_TABS_ONLY"))break;
                const auto only=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_COMMAND_ONLY");
                if(!only.isEmpty()&&only!=QLatin1String(command))continue;
                auto* action=window.findChild<QAction*>(command);check(action,"Command inventory action missing");
                const auto context=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT");
                const bool verify_copy=context=="part" && qEnvironmentVariableIsSet("ZIMA_VERIFY_NESTED_COPY") &&
                    (std::string_view(command)=="mirrorAction"||std::string_view(command)=="patternAction");
                const auto input_publication=view->base_mesh_revision();
                const bool body_command_in_assembly=std::string_view(command)=="bodyScaleAction"&&context!="part"&&context!="standalone";
                if(all_commands&&(!action->isEnabled()||body_command_in_assembly)) {
                    ++disabled_commands;std::cout<<"Assembly command unavailable-in-context "<<command<<std::endl;continue;
                }
                check(action->isEnabled(),"Assembly command unavailable");
                if(std::string_view(command)=="sheetFormAction") {
                    // The normal creation workflow starts with a native Part
                    // picker. Supply a real factory definition rather than
                    // timing an unattended modal dialog as an application stall.
                    const auto form=qEnvironmentVariable("ZIMA_SHEET_FORM_SOURCE");
                    check(!form.isEmpty()&&std::filesystem::is_regular_file(std::filesystem::path(form.toStdWString())),
                        "Sheet inventory requires an existing native FORM source");
                    bool selected=false;QTimer choose_form;choose_form.setInterval(30);
                    QObject::connect(&choose_form,&QTimer::timeout,&window,[&] {
                        for(auto* widget:QApplication::topLevelWidgets())
                            if(auto* picker=qobject_cast<QFileDialog*>(widget);picker&&picker->isVisible()) {
                                picker->selectFile(form);
                                if(auto* field=picker->findChild<QLineEdit*>("fileNameEdit"))field->setText(form);
                                selected=true;choose_form.stop();QMetaObject::invokeMethod(picker,"accept",Qt::DirectConnection);return;
                            }
                    });
                    choose_form.start();measure(command,[&]{action->trigger();});choose_form.stop();
                    check(selected,"Sheet FORM did not open its native Part picker");
                }else measure(command,[&]{action->trigger();});
                QDialog* dialog=nullptr;
                for(auto* candidate:window.findChildren<QDialog*>())
                    if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>())dialog=candidate;
                check(dialog,"Assembly command did not show its properties");
                if(verify_copy) {
                    check(view->base_mesh_revision()==input_publication && window.primitive_origin_preview_mesh_,
                        "Creating a copy republished the nested Part or lost its draft");
                    const auto& local=window.primitive_origin_preview_mesh_->axes;
                    const auto& shown=view->transient_context_mesh().axes;
                    const auto path=assembly::InstancePath::decode(window.workspace_.active_occurrence_path());
                    check(!path.occurrence_ids.empty()&&!local.empty()&&shown.size()==local.size(),
                        "Nested copy has no occurrence Origin");
                    const auto world=[&](auto point){return window.workspace_.occurrence_point_to_scene(
                        window.workspace_.displayed_document_id(),path,point);};
                    const auto endpoint=[](const auto& axis){return kernel::Vec3{axis.point.x+axis.direction.x,
                        axis.point.y+axis.direction.y,axis.point.z+axis.direction.z};};
                    const auto same=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=1.e-9;};
                    for(std::size_t n=0;n<local.size();++n) {
                        auto expected=local[n].reference;expected.instance_path=path.encoded();
                        check(shown[n].reference==expected && same(shown[n].point,world(local[n].point)) &&
                            same(endpoint(shown[n]),world(endpoint(local[n]))),"Nested copy Origin moved or changed identity");
                    }
                    // Use the fixture's default XY mirror or forward X pattern.
                    // Check the drawn wire independently in world coordinates.
                    auto* editor=dynamic_cast<DerivedCopyDialog*>(dialog);
                    const auto id=window.workspace_.active_document_id();
                    const auto* part=window.workspace_.open_part(id);
                    const auto choices=workspace::derived_copy_sources(window.workspace_,id,{});
                    check(editor&&part&&!choices.items.empty()&&!choices.body_id.empty(),"Missing nested copy source");
                    const auto& source=choices.items.front();
                    const auto& doc=part->session.document();
                    kernel::ViewerReferenceGeometry refs;
                    refs.edges=authored_feature_wire(part->session,source.id);
                    auto wire=doc.construction_reference_geometry_for(choices.body_id,refs).edges;
                    std::erase_if(wire,[](const auto& edge){return edge.parameter_seam||kernel::smooth_transition_junction(edge);});
                    check(!wire.empty()&&!wire.front().points.empty(),"Nested copy source has no wire");
                    kernel::ViewerMesh expected;
                    expected.edges.push_back(wire.front());
                    for(auto& p:expected.edges.front().points) {
                        if(editor->derived_copy.pattern)p.x+=editor->derived_copy.pattern->linear.front().spacing;
                        else p.z=-p.z;
                    }
                    expected=doc.place_body_mesh(std::move(expected),choices.body_id);
                    editor->set_source(source.id,QString::fromStdString(source.name));flush();render_frame();
                    const auto& preview=view->transient_edges();
                    check(!preview.empty()&&std::ranges::equal(preview.front().points,expected.edges.front().points,
                        [&](auto actual,auto p){return same(actual,world(p));}),"Nested copy wire has the wrong occurrence transform");
                }
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SURFACE_PROFILE_TARGETS")) {
                    auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(dialog);
                    const bool wrapping=primitive&&primitive->pending_value().feature.type==document::FeatureType::Wrapping;
                    auto* table=dialog->findChild<QTableWidget*>(wrapping?"wrappingTarget":"projectionTargets");
                    if(table) {
                        check(primitive,"Surface profile command has no shared Properties host");
                        check(table->isVisible(),"Surface profile fixture selected a hidden target panel");
                        measure("surface-profile-target-arm",[&]{
                            const auto at=QPointF(table->visualItemRect(table->item(0,2)).center());
                            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                                QMouseEvent event(type,at,QPointF(table->viewport()->mapToGlobal(at.toPoint())),Qt::LeftButton,
                                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                                QApplication::sendEvent(table->viewport(),&event);
                            }
                        });
                        std::optional<QPointF> pixel;std::optional<viewer::ViewerCandidate> selected;
                        for(int y=30;y<view->height()-30&&!pixel;y+=13)for(int x=30;x<view->width()-30&&!pixel;x+=13)
                            for(const auto& hit:view->selection_candidates_at(QPointF(x,y)))
                                if(hit.kind==viewer::CandidateKind::Face&&hit.geometry==viewer::CandidateGeometry::Display) {
                                    pixel=QPointF(x,y);selected=hit;break;
                                }
                        check(pixel.has_value(),"Projection/Wrap has no selectable target in the actual View");
                        measure("surface-profile-target-query",[&]{check(!view->selection_candidates_at(*pixel).empty(),"Target query lost its candidates");});
                        const auto mouse=[&](QEvent::Type type,Qt::MouseButton button) {
                            QMouseEvent event(type,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),button,
                                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(view,&event);
                        };
                        measure("surface-profile-target-hover",[&]{mouse(QEvent::MouseMove,Qt::NoButton);});
                        const auto candidates=view->selection_candidates_at(*pixel).size();
                        for(std::size_t i=0;i<candidates&&view->hovered_candidate()!=selected;++i)
                            measure("surface-profile-target-cycle",[&]{mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);});
                        check(view->hovered_candidate()==selected,"Target cycle lost exact occurrence identity");
                        const auto previews=primitive->property("primitivePreviewCalculations").toULongLong();
                        measure("surface-profile-target-confirm",[&]{mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);});
                        check(primitive->property("primitivePreviewCalculations").toULongLong()>previews,
                            "Projection/Wrap accepted a target without updating its preview");
                        const auto pending=primitive->pending_value();
                        const auto target=pending.feature.type==document::FeatureType::Projection?
                            pending.feature.projection.targets.at(0).reference:pending.feature.wrapping.target.value().reference;
                        kernel::FaceReference expected{selected->owner_id,selected->semantic_key,{}};
                        if(window.workspace_.open_assembly(window.workspace_.active_document_id())) {
                            const auto local=assembly_curve_local_reference({selected->owner_id,selected->semantic_key,selected->instance_path},
                                window.workspace_.active_occurrence_path());
                            check(local.has_value(),"Selected target escaped its active Assembly");expected=*local;
                        }
                        check(target==expected,"Projection/Wrap changed its exact target identity or occurrence path");
                        const auto eye=[&] {
                            auto* cell=table->cellWidget(0,3);
                            auto* button=cell?cell->findChild<QToolButton*>():nullptr;
                            check(button,"Projection/Wrap inspection eye missing");return button;
                        };
                        const auto inspected=eye()->isChecked();
                        // These panels replace row widgets during refresh.
                        // Reacquire the eye after each real click/event flush.
                        measure("surface-profile-target-inspection-toggle",[&]{eye()->click();});
                        check(eye()->isChecked()!=inspected,"Target inspection did not switch");
                        measure("surface-profile-target-inspection-restore",[&]{eye()->click();});
                        check(eye()->isChecked()==inspected,"Target inspection did not restore");
                        check(window.execute_console_command("documents").data==before,"Target picking mutated the document");
                    }
                }
                if(surface_support) {
                    const bool boundary=std::string_view(command)=="boundarySurfaceAction";
                    auto* table=dialog->findChild<QTableWidget*>(boundary?"boundarySurfaceReferences":
                        std::string_view(command)=="surfaceSewingAction"?"surfaceSewingReferences":
                        std::string_view(command)=="surfaceIntersectionAction"?"surfaceIntersectionReferences":
                        std::string_view(command)=="surfaceTrimAction"?"surfaceTrimReferences":"surfaceThickenReferences");
                    check(table,"Surface support table missing");
                    const unsigned count=std::string_view(command)=="surfaceThickenAction"?1:2;
                    for(unsigned row=0;row<count;++row) {
                        measure("surface-support-arm",[&]{
                            const auto at=QPointF(table->visualItemRect(table->item(row,2)).center());
                            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                                QMouseEvent event(type,at,QPointF(table->viewport()->mapToGlobal(at.toPoint())),Qt::LeftButton,
                                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                                QApplication::sendEvent(table->viewport(),&event);
                            }
                        });
                        std::optional<QPointF> pixel;std::optional<viewer::ViewerCandidate> selected;
                        const auto kind=boundary?viewer::CandidateKind::Edge:viewer::CandidateKind::Face;
                        for(int y=30;y<view->height()-30&&!pixel;y+=11)for(int x=30;x<view->width()-30&&!pixel;x+=11)
                            for(const auto& hit:view->selection_candidates_at(QPointF(x,y)))
                                if(hit.kind==kind&&hit.geometry==viewer::CandidateGeometry::OriginalReference&&
                                        hit.owner_id==surface_support_owners.at(row)&&hit.instance_path==window.active_occurrence_path_for_test()) {
                                    pixel=QPointF(x,y);selected=hit;break;
                                }
                        check(pixel.has_value(),"Native surface support is absent from the actual picker");
                        measure("surface-support-query",[&]{check(!view->selection_candidates_at(*pixel).empty(),"Surface query lost its candidates");});
                        const auto mouse=[&](QEvent::Type type,Qt::MouseButton button) {
                            QMouseEvent event(type,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),button,
                                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(view,&event);
                        };
                        measure("surface-support-hover",[&]{mouse(QEvent::MouseMove,Qt::NoButton);});
                        const auto candidates=view->selection_candidates_at(*pixel).size();
                        for(std::size_t i=0;i<candidates&&view->hovered_candidate()!=selected;++i)
                            measure("surface-support-cycle",[&]{mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);});
                        check(view->hovered_candidate()==selected,"Surface cycle lost exact occurrence identity");
                        measure("surface-support-confirm",[&]{mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);});
                        const kernel::FaceReference expected{selected->owner_id,selected->semantic_key,{}};
                        if(auto* editor=dynamic_cast<BoundarySurfaceDialog*>(dialog)) {
                            const auto& actual=editor->pending.boundary_surface.boundaries.at(row);
                            check(actual.kind==document::BoundaryCurveSource::Kind::Edge&&actual.owner_id==expected.owner_id&&
                                actual.curve_id==expected.semantic_key,"Boundary support identity changed");
                        } else if(auto* editor=dynamic_cast<SurfaceSewingDialog*>(dialog))
                            check(editor->pending.surface_sewing.faces.at(row)==expected,"Sewing support identity changed");
                        else if(auto* editor=dynamic_cast<SurfaceIntersectionDialog*>(dialog))
                            check(editor->pending.surface_intersection.faces.at(row)==expected,"Intersection support identity changed");
                        else if(auto* editor=dynamic_cast<SurfaceTrimDialog*>(dialog)) {
                            const auto& p=editor->pending.surface_trim;
                            check(row==0?p.target==expected:p.tools.at(row-1).face&&p.tools.at(row-1).reference==
                                kernel::EdgeReference{expected.owner_id,expected.semantic_key,{}},"Trim support identity changed");
                        } else if(auto* editor=dynamic_cast<SurfaceThickenDialog*>(dialog))
                            check(editor->pending.surface_thicken.face==expected,"Thicken support identity changed");
                        auto* eye_cell=table->cellWidget(row,3);
                        auto* eye=eye_cell?eye_cell->findChild<QToolButton*>():nullptr;
                        check(eye&&eye->isChecked(),"Surface support inspection eye missing or inactive");
                        measure("surface-support-inspection-off",[&]{eye->click();});
                        check(!eye->isChecked(),"Surface support inspection did not switch off");
                        measure("surface-support-inspection-on",[&]{eye->click();});
                        check(eye->isChecked(),"Surface support inspection did not switch on");
                        check(window.execute_console_command("documents").data==before,"Surface support picking mutated the document");
                    }
                }
                if(mechanical_support) {
                    auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(dialog);
                    check(primitive,"Mechanical support editor missing");
                    if(auto* panel=primitive->mech_keyway_panel())measure("mechanical-support-arm",[&]{panel->begin_entry(0);});
                    std::optional<QPointF> pixel;std::optional<viewer::ViewerCandidate> selected;
                    const auto& refs=view->mesh().original_references;
                    for(int y=30;y<view->height()-30&&!pixel;y+=17)for(int x=30;x<view->width()-30&&!pixel;x+=17) {
                        const QPointF at(x,y);
                        for(const auto& hit:view->selection_candidates_at(at)) {
                            if(hit.kind!=viewer::CandidateKind::Face||hit.owner_id!=mechanical_support_owner||
                                    hit.instance_path!=window.active_occurrence_path_for_test())continue;
                            const auto face=std::ranges::find_if(refs.triangle_references,[&](const auto& face) {
                                return face.owner_id==hit.owner_id&&face.semantic_key==hit.semantic_key&&face.instance_path==hit.instance_path&&
                                    face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&!face.surface->reversed;
                            });
                            if(face!=refs.triangle_references.end()){pixel=at;selected=hit;break;}
                        }
                    }
                    check(pixel.has_value(),"Mechanical cylinder is absent from the actual picker");
                    measure("mechanical-support-query",[&]{check(!view->selection_candidates_at(*pixel).empty(),"Cylinder query lost its candidates");});
                    const auto mouse=[&](QEvent::Type type,Qt::MouseButton button) {
                        QMouseEvent event(type,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),button,
                            type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);
                    };
                    measure("mechanical-support-hover",[&]{mouse(QEvent::MouseMove,Qt::NoButton);});
                    const auto count=view->selection_candidates_at(*pixel).size();
                    for(std::size_t i=0;i<count&&view->hovered_candidate()!=selected;++i)
                        measure("mechanical-support-cycle",[&]{mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);});
                    check(view->hovered_candidate()==selected,"Cylinder cycle lost exact occurrence identity");
                    measure("mechanical-support-confirm",[&]{mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);});
                    const auto pending=primitive->pending_value();
                    check(std::ranges::any_of(pending.placement.references,[&](const auto& reference) {
                        return reference.owner_id==selected->owner_id&&reference.semantic_key==selected->semantic_key&&reference.instance_path.empty();
                    }),"Mechanical support did not retain the exact source identity in its Part frame");
                    check(!view->transient_edges().empty(),"Supported Mechanical command has no operation preview");
                }
                const std::set<std::string_view> material_previews{"extrusionAction","revolutionAction","sweep2dAction",
                    "sweep3DAction","helicalCurveAction","helicalSweepAction","loftAction","threadAction","holesAction","shaftThreadAction"};
                std::function<void()> verify_command_scene;
                const bool construction_preview=std::string_view(command).starts_with("construction")||std::string_view(command)=="curve3DAction";
                if(all_commands&&(construction_preview||material_previews.contains(command)||command_group=="mechanical"||
                        command_group=="assembly"||command_group=="modeling"||command_group=="sheet")) {
                    auto* coordinate=dialog->findChild<QDoubleSpinBox*>("primitiveTranslation");
                    if(!coordinate)coordinate=dialog->findChild<QDoubleSpinBox*>("sweepTranslation0");
                    if(!coordinate)coordinate=dialog->findChild<QDoubleSpinBox*>("constructionX");
                    if(!coordinate)coordinate=dialog->findChild<QDoubleSpinBox*>("containerPlacementX");
                    if(coordinate&&coordinate->isEnabled())for(double value:{17.,-11.,29.}) {
                        const auto previews=dialog->property("primitivePreviewCalculations");
                        measure("material-preview-coordinate-edit",[&]{coordinate->setValue(value);});
                        if(previews.isValid())check(dialog->property("primitivePreviewCalculations").toULongLong()==previews.toULongLong()+1,
                            "A numeric placement edit must evaluate its feature preview exactly once");
                    }
                    if(std::string_view(command)=="sheetProfileAction"&&qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_LABEL_LANGUAGES")) {
                        check(coordinate&&coordinate->isEnabled(),"Sheet Profile coordinate editor is unavailable");
                        const auto original_settings=ApplicationSettings::load();
                        const auto restore_language=qScopeGuard([&]{apply_application_translations(application,original_settings);});
                        QTemporaryDir language_directory;check(language_directory.isValid(),"Missing private language configuration");
                        const double original_value=coordinate->value();
                        int edit=0;
                        for(const QString language:{QString("cs"),QString("en"),QString("de"),QString("fr"),QString("ru")}) {
                            QSettings config(language_directory.filePath("config.ini"),QSettings::IniFormat);
                            config.setValue("Application/Language",language);
                            config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));config.sync();
                            const auto settings=ApplicationSettings::load(language_directory.path());
                            apply_application_translations(application,settings);
                            coordinate->setValue(original_value+(++edit));flush();render_frame();
                            bool found=false;
                            for(std::size_t i=0;i<10000;++i) {
                                viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.geometry_index=i;
                                const auto value=view->dimension_source(candidate);if(!value)break;
                                if(value->reference.semantic_key!="parameter:direction")continue;
                                const auto expected=settings.qt_translations.value("Směr tažení").toStdString()+": "+(value->value>0?"+":"");
                                check(!settings.qt_translations.value("Směr tažení").isEmpty()&&value->label_prefix==expected,
                                    "Retained Sheet Profile direction label does not follow the UI language");
                                found=true;
                            }
                            check(found,"Retained Sheet Profile direction label is missing");
                            std::cout<<"Sheet Profile retained direction label language="<<language.toStdString()<<" passed"<<std::endl;
                        }
                        apply_application_translations(application,original_settings);
                        coordinate->setValue(original_value);flush();render_frame();
                    }
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_SCENE_ORACLE"))verify_command_scene=[&] {
                        auto* coordinate=dialog->findChild<QDoubleSpinBox*>("primitiveTranslation");
                        if(!coordinate)coordinate=dialog->findChild<QDoubleSpinBox*>("sweepTranslation0");
                        if(!coordinate)coordinate=dialog->findChild<QDoubleSpinBox*>("constructionX");
                        if(!coordinate)coordinate=dialog->findChild<QDoubleSpinBox*>("containerPlacementX");
                        const auto dimensions=[&] {
                            std::vector<kernel::ViewerDimension> values;
                            for(std::size_t i=0;i<10000;++i) {
                                viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.geometry_index=i;
                                auto value=view->dimension_source(candidate);if(!value)break;
                                // Passive native mate dimensions remain part of
                                // the complete Assembly packet. Compare their
                                // world frames and occurrence identities too.
                                if(!value->reference.semantic_key.starts_with("placement-reference:")) {
                                    check(value->reference.instance_path.empty()||value->reference.instance_path==window.workspace_.active_occurrence_path(),
                                        "Command dimension escaped its active occurrence");
                                    value->reference.instance_path.clear();
                                }
                                values.push_back(std::move(*value));
                            }
                            std::ranges::sort(values,{},[](const auto& value){return std::tuple{value.reference.owner_id,value.reference.semantic_key,value.reference.instance_path,value.value};});
                            return values;
                        };
                        const auto retained=dimensions();
                        const auto retained_wire=view->transient_edges();
                        // Deliberately publish the established complete scene as
                        // an independent GUI oracle, outside acceptance timing.
                        window.primitive_origin_preview_in_overlay_=false;
                        window.construction_preview_in_overlay_=false;
                        view->set_transient_context_mesh({});view->set_transient_dimensions({});
                        window.preserve_view_on_refresh_=true;window.refresh_scene();flush();render_frame();
                        if(coordinate&&coordinate->isEnabled()) {
                            // Profile editors also own transient dimensions in
                            // their original full-scene path. Regenerate that
                            // path after invalidating the retained publication.
                            const auto value=coordinate->value();
                            coordinate->setValue(value+1.);flush();
                            coordinate->setValue(value);flush();render_frame();
                        }
                        const auto complete=dimensions();
                        std::cout<<"Command dimension oracle "<<command<<" retained="<<retained.size()<<" complete="<<complete.size()<<std::endl;
                        const auto equivalent=[](auto actual,const auto& expected) {
                            // The normal Assembly publisher composes direction
                            // vectors directly; transient vectors subtract two
                            // transformed points. Keep explicit CAD tolerances
                            // for that arithmetic, and exact nonnumeric state.
                            const auto point=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=1.e-9;};
                            const auto optional_point=[&](auto& a,const auto& b){
                                if(a.has_value()!=b.has_value()||(a&&!point(*a,*b)))return false;
                                a=b;return true;
                            };
                            if(!point(actual.witness_first,expected.witness_first)||!point(actual.witness_second,expected.witness_second)||
                                    !point(actual.line_first,expected.line_first)||!point(actual.line_second,expected.line_second)||
                                    !point(actual.plane_normal,expected.plane_normal)||!(std::abs(actual.value-expected.value)<=1.e-10)||
                                    !(std::abs(actual.sweep_degrees-expected.sweep_degrees)<=1.e-10)||
                                    !optional_point(actual.label_position,expected.label_position)||
                                    !optional_point(actual.measurement_direction,expected.measurement_direction))return false;
                            actual.witness_first=expected.witness_first;actual.witness_second=expected.witness_second;
                            actual.line_first=expected.line_first;actual.line_second=expected.line_second;
                            actual.plane_normal=expected.plane_normal;actual.value=expected.value;actual.sweep_degrees=expected.sweep_degrees;
                            return actual==expected;
                        };
                        const bool same=retained.size()==complete.size()&&std::equal(retained.begin(),retained.end(),complete.begin(),equivalent);
                        if(!same) {
                            kernel::BodyResult actual,expected;actual.mesh.dimensions=retained;expected.mesh.dimensions=complete;
                            std::cerr<<"Retained dimensions "<<document::serialize_body_result(actual).dump()<<"\nComplete dimensions "
                                <<document::serialize_body_result(expected).dump()<<std::endl;
                        }
                        check(same,"Retained command dimensions differ from the complete native scene");
                        if(owned_sketch||command_group=="mechanical"||command_group=="assembly"||command_group=="modeling"||command_group=="sheet") {
                            kernel::BodyResult actual,expected;
                            actual.mesh.edges=retained_wire;expected.mesh.edges=view->transient_edges();
                            check(actual.mesh.edges.size()==expected.mesh.edges.size(),"Retained owned-profile preview lost edges");
                            std::map<std::string,std::string> private_profile_owners,reverse_profile_owners;
                            for(std::size_t edge=0;edge<actual.mesh.edges.size();++edge) {
                                auto& points=actual.mesh.edges[edge].points;const auto& reference=expected.mesh.edges[edge].points;
                                check(points.size()==reference.size(),"Retained owned-profile preview changed tessellation");
                                for(std::size_t i=0;i<points.size();++i)
                                    check(std::hypot(points[i].x-reference[i].x,points[i].y-reference[i].y,points[i].z-reference[i].z)<=1.e-9,
                                        "Retained owned-profile preview changed its frame or geometry");
                                points=reference;
                                if(owned_sketch&&std::string_view(command)=="sheetProfileAction") {
                                    // The established Sheet Profile generator creates
                                    // fresh private child containers on each preview.
                                    // No child is persisted until OK. Preserve the
                                    // complete owner grouping bijectively; all source
                                    // identities, semantic keys and other state remain
                                    // subject to the exact serialized comparison below.
                                    auto& a=actual.mesh.edges[edge].reference;
                                    const auto& b=expected.mesh.edges[edge].reference;
                                    if(a.owner_id!=b.owner_id) {
                                        const auto* part=window.workspace_.open_part(window.workspace_.active_document_id());
                                        const auto private_owner=[&](const std::string& id) {
                                            return part&&id.size()==32&&std::ranges::all_of(id,[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');})&&
                                                std::ranges::none_of(part->session.document().history,[&](const auto& feature){return feature.id==id||feature.feature_id==id;});
                                        };
                                        check(a.semantic_key.starts_with("preview:")&&b.semantic_key.starts_with("preview:")&&
                                            private_owner(a.owner_id)&&private_owner(b.owner_id),"Sheet Profile oracle attempted to remap a source identity");
                                        const auto [forward,inserted]=private_profile_owners.emplace(a.owner_id,b.owner_id);
                                        const auto [reverse,reverse_inserted]=reverse_profile_owners.emplace(b.owner_id,a.owner_id);
                                        check(forward->second==b.owner_id&&reverse->second==a.owner_id,"Sheet Profile preview changed child ownership grouping");
                                        a.owner_id=b.owner_id;
                                    }
                                }
                            }
                            if(document::serialize_body_result(actual)!=document::serialize_body_result(expected)) {
                                for(std::size_t edge=0;edge<actual.mesh.edges.size();++edge) {
                                    kernel::BodyResult a,b;a.mesh.edges={actual.mesh.edges[edge]};b.mesh.edges={expected.mesh.edges[edge]};
                                    if(document::serialize_body_result(a)==document::serialize_body_result(b))continue;
                                    std::cerr<<"Preview wire mismatch edge="<<edge<<" actual="<<document::serialize_body_result(a).dump()
                                        <<" expected="<<document::serialize_body_result(b).dump()<<std::endl;break;
                                }
                            }
                            check(document::serialize_body_result(actual)==document::serialize_body_result(expected),
                                "Retained owned-profile wire changed reference identity or display properties");
                            std::cout<<"Command preview wire oracle "<<command<<" edges="<<expected.mesh.edges.size()<<std::endl;
                        }
                    };
                    if(verify_command_scene&&!owned_sketch)verify_command_scene();
                }
                if(std::string_view(command)=="constructionPointAction") {
                    auto* coordinate=dialog->findChild<QDoubleSpinBox*>("constructionX");
                    check(coordinate&&coordinate->isEnabled(),"Point numeric coordinate unavailable");
                    for(double value:{11.,24.,-13.})measure("point-coordinate-edit",[&]{coordinate->setValue(value);});
                }
                if(const auto* error=dialog->findChild<QLabel*>("constructionPreviewError");error&&!error->text().isEmpty()) {
                    preview_ok=false;std::cerr<<"Assembly construction preview: "<<error->text().toStdString()<<std::endl;
                }
                if(owned_sketch) {
                    const bool draw_profile=qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_OWNED_SKETCH_DRAW");
                    std::optional<std::string> definition;
                    for(int repeat=0;repeat<2;++repeat) {
                        const auto button_name=std::string_view(command)=="sweep2dAction"?"sweep2dSketch0":
                            std::string_view(command).starts_with("helical")?"helicalSketch0":
                            command_group=="sheet"?"sketchOpenButton":"primitiveOwnSketchButton";
                        auto* button=dialog->findChild<QPushButton*>(button_name);
                        if(!button)button=dialog->findChild<QPushButton*>("featureSketchButton");
                        check(button&&button->isEnabled(),"Owned Sketch entry button is unavailable");
                        measure("owned-sketch-enter",[&]{button->click();});
                        const auto* sketch=window.active_sketch_for_test();
                        check(sketch,"Owned Sketch button did not enter Sketcher");
                        if(definition)check(sketch->serialized()==*definition,"Reopening an unchanged owned Sketch changed its definition or frame");
                        else if(!draw_profile)definition=sketch->serialized();
                        check(window.execute_console_command("documents").data==before,"Owned Sketch entry changed the native document");
                        // Complete the intentional view alignment outside the
                        // reference/command timings before exercising return.
                        for(auto* animation:view->findChildren<QVariantAnimation*>())animation->setCurrentTime(animation->duration());
                        flush();render_frame();
                        if(draw_profile&&repeat==0) {
                            const bool path=std::string_view(command)=="sweep2dAction"||std::string_view(command)=="lineBendAction"||std::string_view(command)=="sheetProfileAction";
                            const bool rectangle=(std::string_view(command)=="extrusionAction"||std::string_view(command)=="flatAction")&&qEnvironmentVariableIsSet("ZIMA_VERIFY_OWNED_RECTANGLE");
                            auto* tool=window.findChild<QAction*>(path?"sketchSegmentAction":rectangle?"sketchRectangleAction":"sketchCircleAction");
                            check(tool&&tool->isEnabled(),"Owned Sketch drawing tool unavailable");
                            measure("owned-sketch-draw-tool",[&]{tool->trigger();});
                            const auto click=[&](QPointF pixel) {
                                for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                                    QMouseEvent event(type,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),Qt::LeftButton,
                                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                                    QApplication::sendEvent(view,&event);application.processEvents();
                                }
                            };
                            const auto center=QPointF(view->rect().center());
                            measure("owned-sketch-first-click",[&]{click(center+((path||rectangle)?QPointF(-90,-70):QPointF(80,-50)));});
                            measure("owned-sketch-second-click",[&]{click(center+((path||rectangle)?QPointF(90,70):QPointF(110,-50)));});
                            if(std::string_view(command)=="revolutionAction") {
                                auto* axis=window.findChild<QAction*>("sketchConstructionAction");
                                check(axis&&axis->isEnabled(),"Revolution construction-axis tool unavailable");
                                measure("owned-sketch-axis-tool",[&]{axis->trigger();});
                                measure("owned-sketch-axis-first-click",[&]{click(center+QPointF(-40,-110));});
                                measure("owned-sketch-axis-second-click",[&]{click(center+QPointF(-40,110));});
                            }
                            auto* select=window.findChild<QAction*>("viewSelectionAction");check(select,"Sketch selection tool unavailable");
                            measure("owned-sketch-select-tool",[&]{select->trigger();});
                            sketch=window.active_sketch_for_test();
                            check(sketch&&((path||rectangle)?!sketch->segments.empty():!sketch->circles.empty()),"Mouse drawing did not create the owned profile");
                            if(rectangle) {
                                check(sketch->segments.size()==4,"Rectangle did not create four native sides");
                                std::map<std::string,int> contacts;
                                for(const auto& edge:sketch->segments) {
                                    const auto* a=sketch->find_point(edge.first_point_id);
                                    const auto* b=sketch->find_point(edge.second_point_id);
                                    check(a&&b&&std::hypot(a->x-b->x,a->y-b->y)>1e-8&&
                                        (std::abs(a->x-b->x)<1e-8||std::abs(a->y-b->y)<1e-8),
                                        "Rectangle side is degenerate or not axis aligned");
                                    ++contacts[edge.first_point_id];++contacts[edge.second_point_id];
                                }
                                check(contacts.size()==4&&std::ranges::all_of(contacts,[](const auto& contact){return contact.second==2;}),
                                    "Rectangle did not retain four shared native corners");
                            }
                            if(std::string_view(command)=="revolutionAction")
                                check(std::ranges::any_of(sketch->segments,[](const auto& segment){return segment.construction&&segment.centerline;}),
                                    "Mouse drawing did not create the native Revolution axis");
                            definition=sketch->serialized();
                        }
                        auto* finish=window.findChild<QAction*>(repeat?"cancelSketchAction":"finishSketchAction");
                        check(finish&&finish->isEnabled(),"Owned Sketch exit action is unavailable");
                        measure(repeat?"owned-sketch-cancel":"owned-sketch-finish",[&]{finish->trigger();});
                        check(!window.active_sketch_for_test(),"Owned Sketch exit left Sketcher active");
                        dialog=nullptr;
                        for(auto* candidate:window.findChildren<QDialog*>())
                            if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>()) {
                                check(!dialog,"Owned Sketch return showed multiple parent dialogs");dialog=candidate;
                            }
                        check(dialog,"Owned Sketch exit did not return to its parent");
                        if(draw_profile&&(std::string_view(command)=="extrusionAction"||std::string_view(command)=="revolutionAction"))
                            check(!view->transient_edges().empty(),"Authored profile has no operation preview wire");
                        check(window.execute_console_command("documents").data==before,"Owned Sketch return committed its private draft");
                    }
                    if(draw_profile&&std::string_view(command).starts_with("helical")) {
                        auto* guide=dialog->findChild<QPushButton*>("helicalSketch1");
                        check(guide&&guide->isEnabled(),"Authored Helical base did not enable the guide Sketch");
                        measure("owned-sketch-guide-enter",[&]{guide->click();});
                        check(window.active_sketch_for_test(),"Helical guide did not enter Sketcher");
                        const auto context=std::ranges::count_if(view->mesh().edges,[](const auto& edge) {
                            return !edge.overlay&&edge.reference.semantic_key.starts_with("helical:sketch:base:");
                        });
                        check(context>0,"Helical guide lost its authored base circle context");
                        for(auto* animation:view->findChildren<QVariantAnimation*>())animation->setCurrentTime(animation->duration());
                        flush();render_frame();
                        measure("owned-sketch-guide-cancel",[&]{window.findChild<QAction*>("cancelSketchAction")->trigger();});
                        check(dialog->isVisible()&&!window.active_sketch_for_test(),"Helical guide Cancel did not restore its parent");
                        check(window.execute_console_command("documents").data==before,"Helical guide committed its private draft");
                    }
                    // Entering Sketcher intentionally aligns the camera. Reset
                    // that fixture navigation before the ordinary Cancel check.
                    view->set_camera_state(camera);flush();render_frame();
                    if(verify_command_scene)verify_command_scene();
                }
                auto* cancel=dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel);
                check(cancel&&cancel->isEnabled(),"Assembly command has no enabled Cancel");
                measure("cancel",[&]{cancel->click();});
                if(verify_copy)check(view->base_mesh_revision()==input_publication && view->transient_context_mesh().axes.empty(),
                    "Cancel republished the nested copy input or left a draft Origin");
                check(window.execute_console_command("documents").data==before,"Cancel changed native document state");
                check(view->camera_state()==camera&&view->mesh().triangles.size()==triangles,
                    "Cancel changed Assembly camera or material display");
                if(all_commands)check(view->mesh().vertices==material_vertices&&view->mesh().triangles==material_triangles&&
                    view->mesh().triangle_references==material_faces,"Command Cancel changed exact material geometry or face identities");
                ++opened_commands;
            }
            if(all_commands) {
                if(owned_sketch)check(opened_commands==command_names.size(),"Owned Sketch timing requires an editable Part context");
                check(preview_ok,"Command inventory reported a preview error");
                std::cout<<"Assembly property command inventory opened="<<opened_commands<<" unavailable="<<disabled_commands
                    <<"; exact material and document state preserved after Cancel; no body calculation"<<std::endl;
                check(!view->property("featureWorkPlaneOracleFailure").toBool(),"Selected work-plane supports changed the resolved draft");
                if(command_group=="assembly"&&qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_WORK_PLANE_ORACLE")) {
                    const auto count=view->property("featureWorkPlaneOracleComparisons").toULongLong();
                    check(count>0,"Assembly Projection/Wrap work-plane oracle did not run");
                    std::cout<<"Assembly Projection/Wrap full-reference work-plane comparisons="<<count<<std::endl;
                }
                return 0;
            }
            std::map<std::string,std::size_t> occurrence_faces;
            for(const auto& face:view->mesh().triangle_references)
                if(!face.instance_path.empty())++occurrence_faces[face.instance_path];
            check(!occurrence_faces.empty(),"Assembly has no material occurrence to open");
            auto source=std::ranges::max_element(occurrence_faces,{},[](const auto& item){return item.second;})->first;
            auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Document tabs unavailable");
            const auto top=tabs->tabData(tabs->currentIndex());
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SUBASSEMBLY_CLOSE_ONLY")||
                    qEnvironmentVariableIsSet("ZIMA_VERIFY_SUBASSEMBLY_TABS_ONLY")) {
                auto path=assembly::InstancePath::decode(source);
                check(path.occurrence_ids.size()>1,"Close timing requires a nested Part");
                path.occurrence_ids.pop_back();source=path.encoded();
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SUBASSEMBLY_TABS_ONLY")) {
                const auto vertices=view->mesh().vertices;
                const auto indices=view->mesh().triangles;
                const auto references=view->mesh().triangle_references;
                measure("open-subassembly-tab",[&]{check(window.open_component_source(source),"Cannot open subassembly tab");});
                const auto child=tabs->tabData(tabs->currentIndex());
                check(child!=top,"Subassembly did not open its own tab");
                const auto child_vertices=view->mesh().vertices;
                const auto child_indices=view->mesh().triangles;
                const auto child_references=view->mesh().triangle_references;
                const auto child_camera=view->camera_state();
                const auto select_tab=[&](const QVariant& id) {
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==id) {
                        const QPointF at=tabs->tabRect(i).center();
                        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,at,QPointF(tabs->mapToGlobal(at.toPoint())),Qt::LeftButton,
                                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(tabs,&event);
                        }
                        return;
                    }
                    throw std::runtime_error("Switch verification tab disappeared");
                };
                for(int repeat=0;repeat<3;++repeat)for(const bool parent:{true,false}) {
                    const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                    const auto batches=view->property("surfaceBatchBuildCount").toULongLong();
                    const auto builds=view->reference_mesh_build_count();
                    measure(parent?"switch-subassembly-to-root":"switch-root-to-subassembly",[&]{select_tab(parent?top:child);});
                    check(tabs->tabData(tabs->currentIndex())==(parent?top:child),"Tab click selected the wrong document");
                    check(view->camera_state()==(parent?camera:child_camera),"Tab switch changed its retained camera");
                    check(view->mesh().vertices==(parent?vertices:child_vertices)&&
                        view->mesh().triangles==(parent?indices:child_indices)&&
                        view->mesh().triangle_references==(parent?references:child_references),
                        "Unchanged tab switch changed exact material or reference identities");
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_RETAINED_TAB_CONTRACT"))
                        check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&
                            view->reference_mesh_build_count()==builds&&
                            view->property("surfaceBatchBuildCount").toULongLong()==batches,
                            "Unchanged tab rebuilt its prepared scene or appearance batches");
                }
                const auto* child_state=window.workspace_.open_assembly(child.toString().toStdString());
                check(child_state&&!child_state->session.document().components.empty(),"Changed tab fixture has no component");
                const auto component=child_state->session.document().components.front();
                check(window.execute_console_command(QString::fromStdString(commands::Json{
                    {"command","component.set"},{"arguments",{{"instance_path",assembly::InstancePath{}.child(component.occurrence_id).encoded()},
                        {"name",component.name+" tab verification"}}}}.dump())).ok,"Cannot edit private tab fixture");
                flush();render_frame();
                measure("switch-after-subassembly-edit",[&]{select_tab(top);});
                check(view->mesh().vertices==vertices&&view->mesh().triangle_references==references,
                    "Changed source metadata changed native material on return");
                select_tab(child);flush();render_frame();
                check(window.execute_console_command("undo").ok,"Cannot undo private tab fixture edit");
                flush();render_frame();
                measure("switch-after-subassembly-undo",[&]{select_tab(top);});
                check(view->mesh().vertices==vertices&&view->mesh().triangle_references==references,
                    "Source Undo changed native material on return");
                select_tab(child);flush();render_frame();
                const auto* restored_child=window.workspace_.open_assembly(child.toString().toStdString());
                const auto material_component=std::ranges::find_if(restored_child->session.document().components,[&](const auto& value) {
                    const auto path=assembly::InstancePath{}.child(value.occurrence_id).encoded();
                    return value.visible&&!value.suppressed&&std::ranges::any_of(child_references,[&](const auto& face) {
                        return face.instance_path.starts_with(path);
                    });
                });
                check(material_component!=restored_child->session.document().components.end(),"Tab fixture has no visible material component");
                const auto hidden_path=assembly::InstancePath{}.child(material_component->occurrence_id).encoded();
                check(window.execute_console_command(QString::fromStdString(commands::Json{
                    {"command","component.set"},{"arguments",{{"instance_path",hidden_path},{"visible",false}}}}.dump())).ok,
                    "Cannot hide the private source component");
                flush();render_frame();
                measure("switch-after-subassembly-visibility-change",[&]{select_tab(top);});
                const auto root_hidden_path=source+hidden_path;
                check(view->mesh().triangles.size()<indices.size()&&std::ranges::none_of(view->mesh().triangle_references,[&](const auto& face) {
                    return face.instance_path.starts_with(root_hidden_path);
                }),"Returning to the parent reused stale source visibility");
                select_tab(child);flush();render_frame();
                check(window.execute_console_command("undo").ok,"Cannot undo source visibility");flush();render_frame();
                measure("switch-after-subassembly-visibility-undo",[&]{select_tab(top);});
                check(view->mesh().vertices==vertices&&view->mesh().triangles==indices&&view->mesh().triangle_references==references,
                    "Source visibility Undo did not restore exact parent material");
                check(kernel::body_calculation_count.load()==command_calculations,"Tab switching calculated material");
                std::cout<<"Subassembly tabs: three real mouse round trips, exact material/reference identities, cameras, changed source metadata/visibility and Undo passed; fixture not saved\n";
                return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SUBASSEMBLY_CLOSE_ONLY")) {
                const auto vertices=view->mesh().vertices;
                const auto indices=view->mesh().triangles;
                const auto references=view->mesh().triangle_references;
                for(int repeat=0;repeat<3;++repeat) {
                    measure("open-subassembly-source",[&]{check(window.open_component_source(source),"Cannot open subassembly source");});
                    check(tabs->tabData(tabs->currentIndex())!=top,"Subassembly did not open a source tab");
                    measure("close-subassembly-return-to-assembly",[&]{tabs->tabCloseRequested(tabs->currentIndex());});
                    check(tabs->tabData(tabs->currentIndex())==top&&view->camera_state()==camera,
                        "Closing unchanged subassembly changed the destination or camera");
                    check(view->mesh().vertices==vertices&&view->mesh().triangles==indices&&
                        view->mesh().triangle_references==references,"Closing unchanged subassembly changed exact material/face identities");
                }
                check(kernel::body_calculation_count.load()==command_calculations,"Subassembly close calculated material");
                const auto select_tab=[&](const QVariant& id) {
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==id){tabs->setCurrentIndex(i);return;}
                    throw std::runtime_error("Close verification tab disappeared");
                };
                check(window.open_component_source(source),"Cannot open background close fixture");flush();render_frame();
                const auto child=tabs->tabData(tabs->currentIndex());
                select_tab(top);flush();render_frame();
                measure("close-background-subassembly",[&] {
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==child){tabs->tabCloseRequested(i);return;}
                    throw std::runtime_error("Background subassembly tab disappeared");
                });
                check(tabs->tabData(tabs->currentIndex())==top&&view->mesh().vertices==vertices&&
                    view->mesh().triangle_references==references,"Background close changed the displayed Assembly");
                check(window.open_component_source(source),"Cannot open dirty close fixture");flush();render_frame();
                const auto* child_state=window.workspace_.open_assembly(child.toString().toStdString());
                check(child_state&&!child_state->session.document().components.empty(),"Dirty close fixture has no component");
                const auto component=child_state->session.document().components.front();
                const auto renamed=window.execute_console_command(QString::fromStdString(commands::Json{
                    {"command","component.set"},{"arguments",{{"instance_path",assembly::InstancePath{}.child(component.occurrence_id).encoded()},
                        {"name",component.name+" close verification"}}}}.dump()));
                check(renamed.ok,"Cannot prepare a private unsaved subassembly edit");flush();render_frame();
                const auto answer=[&](QMessageBox::StandardButton button) {
                    QTimer::singleShot(0,&window,[button] {
                        if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                            if(auto* action=box->button(button))action->click();
                    });
                };
                modal_errors.stop();
                measure("cancel-dirty-subassembly-close",[&]{answer(QMessageBox::Cancel);tabs->tabCloseRequested(tabs->currentIndex());});
                check(tabs->tabData(tabs->currentIndex())==child&&window.workspace_.open_assembly(child.toString().toStdString()),
                    "Cancelled dirty close removed its source document");
                const auto discard_uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto discard_references=view->reference_mesh_build_count();
                measure("discard-dirty-subassembly-close",[&]{answer(QMessageBox::Discard);tabs->tabCloseRequested(tabs->currentIndex());});
                check(view->property("gpuMeshUploadCount").toULongLong()==discard_uploads&&
                        view->reference_mesh_build_count()==discard_references,
                    "Discarding source metadata rebuilt the unchanged parent material or reference index");
                check(tabs->tabData(tabs->currentIndex())==top&&view->mesh().vertices==vertices&&
                    view->mesh().triangles==indices&&view->mesh().triangle_references==references,
                    "Discarded subassembly edit changed the original Assembly geometry");
                check(kernel::body_calculation_count.load()==command_calculations,"Background or dirty close calculated material");
                std::cout<<"Subassembly background close, dirty Cancel and Discard passed without writing the fixture\n";
                std::cout<<"Subassembly close: three actual tab close cycles retained exact material, reference identities and camera; no body calculation\n";
                return 0;
            }
            for(int repeat=0;repeat<2;++repeat) {
                measure("open-component-source",[&]{check(window.open_component_source(source),"Cannot open component source");});
                check(tabs->tabData(tabs->currentIndex())!=top,"Source command did not switch document tab");
                measure("return-to-assembly",[&]{
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);return;}
                    throw std::runtime_error("Original Assembly tab disappeared");
                });
                check(view->mesh().triangles.size()==triangles,"Returning to Assembly changed material geometry");
                check(view->camera_state()==camera,"Returning to Assembly changed the camera");
            }
            measure("open-source-before-close",[&]{check(window.open_component_source(source),"Cannot open source before close");});
            measure("close-source-return-to-assembly",[&]{tabs->tabCloseRequested(tabs->currentIndex());});
            check(tabs->tabData(tabs->currentIndex())==top&&view->camera_state()==camera&&
                view->mesh().triangles.size()==triangles,"Closing unchanged source changed the Assembly display");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_APPEARANCE")) {
                measure("appearance-source-tab",[&]{check(window.open_component_source(source),"Cannot open appearance source");});
                const auto initial=window.execute_console_command("appearance.get");
                check(initial.ok,"Source appearance cannot be inspected");
                const auto source_triangles=view->mesh().triangles.size();
                auto* action=window.findChild<QAction*>("customBodyColorAction");
                check(action&&action->isEnabled(),"Source appearance command unavailable");
                const auto open=[&] {
                    measure("appearance-open",[&]{action->trigger();});
                    auto* dialog=window.findChild<QDialog*>("bodyColorPropertiesDialog");
                    check(dialog&&dialog->isVisible(),"Source appearance dialog missing");return dialog;
                };
                const auto change=[&](QDialog* dialog) {
                    auto* color=dialog->findChild<QLineEdit*>("appearanceColor");
                    check(color,"Source appearance color editor missing");
                    const QString value=color->text()=="#358CA8"?"#C26432":"#358CA8";
                    measure("appearance-preview",[&] {
                        color->setText(value);
                        check(QMetaObject::invokeMethod(color,"textEdited",Qt::DirectConnection,Q_ARG(QString,value)),
                            "Source appearance editing event failed");
                    });
                };
                auto* dialog=open();change(dialog);
                measure("appearance-cancel",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
                check(window.execute_console_command("appearance.get").data==initial.data,
                    "Source appearance Cancel changed its native definition");
                dialog=open();change(dialog);
                measure("appearance-ok",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
                const auto edited=window.execute_console_command("appearance.get");
                check(edited.ok&&edited.data.at("style")!=initial.data.at("style")&&view->mesh().triangles.size()==source_triangles,
                    "Source appearance commit failed or changed material geometry");
                dialog=open();
                measure("appearance-unchanged-ok",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
                check(window.execute_console_command("appearance.get").data==edited.data,
                    "Unchanged source appearance OK created a revision");
                measure("appearance-return-to-assembly",[&] {
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);return;}
                    throw std::runtime_error("Appearance owning Assembly tab missing");
                });
                check(view->mesh().triangles.size()==triangles,"Source appearance update changed Assembly material");
                measure("appearance-reopen-source",[&]{check(window.open_component_source(source),"Cannot reopen appearance source");});
                measure("appearance-undo",[&]{check(window.execute_console_command("undo").ok,"Source appearance Undo failed");});
                check(window.execute_console_command("appearance.get").data.at("style")==initial.data.at("style"),
                    "Source appearance Undo did not restore its original style");
                std::cout<<"Source appearance lifecycle: preview, Cancel, OK, unchanged OK, Assembly display and Undo passed\n";
            }
            check(preview_ok,"Construction preview reported an error");
            std::cout<<"Assembly command lifecycle: Point, Feature, Point Feature, Pattern, Cancel and source tabs passed\n";
            return 0;
        }
        const auto capture=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_CAPTURE");
        const auto compare=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_COMPARE");
        const int frames=std::max(3,qEnvironmentVariableIntValue("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FRAMES"));
        const auto anchor_x=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_ANCHOR_X");
        if(!anchor_x.isEmpty()) {
            bool valid=false;const double shift=anchor_x.toDouble(&valid);
            check(valid&&std::isfinite(shift),"Invalid requested navigation viewport anchor");
            auto anchor=view->camera_viewport_anchor();anchor[0]=float(shift);
            view->set_camera_viewport_anchor(anchor);
        }
        const auto camera=view->camera_state();
        std::cout<<"Assembly navigation camera=";
        for(const auto value:camera)std::cout<<QString::number(value,'g',17).toStdString()<<',';
        std::cout<<" projection="<<int(view->projection_mode())<<std::endl;
        std::cout<<"Assembly navigation viewport anchor=";
        for(const auto value:view->camera_viewport_anchor())std::cout<<value<<',';
        std::cout<<std::endl;
        view->set_camera_state(camera);view->set_display_mode(viewer::DisplayMode::ShadedWithEdges);
        flush();render_frame();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_HOVER")) {
            QByteArray identities;
            double queries=0,handlers=0,presented=0;
            std::size_t count=0,hits=0;
            const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
            const auto references=view->reference_mesh_build_count();
            for(int repeat=0;repeat<2;++repeat)for(int y=1;y<=3;++y)for(int x=1;x<=4;++x) {
                const QPointF position(view->width()*x/5.,view->height()*y/4.);
                timer.restart();
                const auto candidates=view->selection_candidates_at(position);
                queries+=timer.nsecsElapsed()/1e6;
                hits+=candidates.size();
                for(const auto& candidate:candidates) {
                    identities+=QByteArray::number(int(candidate.kind))+','+QByteArray::number(int(candidate.geometry))+','+
                        QByteArray::number(qulonglong(candidate.geometry_index))+','+QByteArray::number(candidate.distance,'g',17)+','+
                        QByteArray::fromStdString(candidate.owner_id)+','+QByteArray::fromStdString(candidate.semantic_key)+','+
                        QByteArray::fromStdString(candidate.instance_path)+'\n';
                }
                identities+="--\n";
                QMouseEvent event(QEvent::MouseMove,position,QPointF(view->mapToGlobal(position.toPoint())),
                    Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                timer.restart();QApplication::sendEvent(view,&event);
                handlers+=timer.nsecsElapsed()/1e6;render_frame();presented+=timer.nsecsElapsed()/1e6;++count;
            }
            std::cout<<"Assembly hover samples="<<count<<" candidates="<<hits<<" query_mean_ms="<<queries/count
                <<" handler_mean_ms="<<handlers/count<<" presented_mean_ms="<<presented/count
                <<" identity_sha256="<<QCryptographicHash::hash(identities,QCryptographicHash::Sha256).toHex().toStdString()<<std::endl;
            const auto baseline=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_HOVER_BASELINE");
            if(!baseline.isEmpty()) {
                QFile file(baseline);
                if(file.exists()){
                    check(file.open(QIODevice::ReadOnly),"Cannot read hover baseline");
                    const auto expected=file.readAll();
                    if(expected!=identities) {
                        QFile actual(baseline+".actual");
                        check(actual.open(QIODevice::WriteOnly)&&actual.write(identities)==identities.size(),"Cannot save differing hover candidates");
                        check(view->grabFramebuffer().save(baseline+".actual.png"),"Cannot save differing hover frame");
                    }
                    check(expected==identities,"Hover candidate identities/order/distance changed");
                }
                else {check(file.open(QIODevice::WriteOnly),"Cannot write hover baseline");check(file.write(identities)==identities.size(),"Incomplete hover baseline");}
            }
            check(view->camera_state()==camera&&view->base_mesh_revision()==revision,"Hover changed camera/base scene");
            check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->reference_mesh_build_count()==references,
                "Hover rebuilt the base mesh or reference geometry");
            check(kernel::body_calculation_count.load()==calculations&&window.execute_console_command("documents").data==state,
                "Hover calculated geometry or modified documents");
            QEvent leave(QEvent::Leave);QApplication::sendEvent(view,&leave);flush();
        }
        for(const auto mode:{viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded,viewer::DisplayMode::Wire}) {
            std::cerr<<"Assembly orbit mode="<<int(mode)<<std::endl;
            view->set_display_mode(mode);view->set_camera_state(camera);flush();finish();
            const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
            std::vector<double> samples,actions;
            std::size_t paint_events=0,maximum_paints=0;
            for(int frame=-3;frame<frames;++frame) {
                timer.restart();
                view->navigate_camera({},QQuaternion::fromAxisAndAngle(0,1,0,2),0,{});
                const double action=timer.nsecsElapsed()/1e6;
                const auto painted=render_frame();
                const double elapsed=timer.nsecsElapsed()/1e6;
                if(frame>=0){samples.push_back(elapsed);actions.push_back(action);paint_events+=painted;maximum_paints=std::max(maximum_paints,painted);}
                if(frame==0||frame==frames-1) {
                    const auto name=QString("/mode-%1-frame-%2.png").arg(int(mode)).arg(frame);
                    if(!capture.isEmpty()||!compare.isEmpty()) {
                        const auto image=view->grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                        check(!image.isNull(),"Empty Assembly framebuffer");
                        if(!capture.isEmpty()){QDir().mkpath(capture);check(image.save(capture+name),"Cannot save navigation frame");}
                        if(!compare.isEmpty()) {
                            const auto expected=QImage(compare+name).convertToFormat(QImage::Format_RGBA8888);
                            check(expected.size()==image.size(),"Assembly framebuffer size changed");
                            int maximum=0;std::size_t changed=0;
                            for(int y=0;y<image.height();++y)for(int x=0;x<image.width()*4;++x){const int d=std::abs(int(image.constScanLine(y)[x])-int(expected.constScanLine(y)[x]));maximum=std::max(maximum,d);changed+=d!=0;}
                            std::cout<<"Assembly framebuffer "<<name.toStdString()<<" changed_channels="<<changed<<" maximum="<<maximum<<std::endl;
                            check(maximum<=1,"Assembly rendering changed beyond GPU rounding");
                        }
                    }
                }
            }
            std::ranges::sort(samples);
            std::cout<<"Assembly orbit mode="<<int(mode)<<" frames="<<frames<<" mean_ms="<<std::accumulate(samples.begin(),samples.end(),0.)/samples.size()
                <<" median_ms="<<samples[samples.size()/2]<<" max_ms="<<samples.back()
                <<" camera_action_mean_ms="<<std::accumulate(actions.begin(),actions.end(),0.)/actions.size()
                <<" uploads="<<view->property("gpuMeshUploadCount").toULongLong()-uploads
                <<" paint_events="<<paint_events<<" maximum_paints_per_frame="<<maximum_paints
                <<" silhouette_tested="<<view->property("gpuSilhouetteTestedTriangleCount").toULongLong()
                <<" silhouette_total="<<view->property("gpuSilhouetteSourceTriangleCount").toULongLong()
                <<" display_helpers="<<view->property("gpuDisplayHelperLineCount").toULongLong()
                <<" faceted_candidates="<<view->property("gpuSilhouetteFacetedCandidateCount").toULongLong()
                <<" adjacency_candidates="<<view->property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()<<std::endl;
            check(view->property("gpuMeshUploadCount").toULongLong()==uploads,"Orbit reuploaded the base mesh");
        }
        // Keep zoom separate from orbit: screen-constant datum pick geometry
        // changes with scale, whereas the authored model packet does not.
        view->set_display_mode(viewer::DisplayMode::ShadedWithEdges);
        view->set_camera_state(camera);flush();finish();
        for(const bool zoom:{false,true}) {
            std::vector<double> samples,actions;
            const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
            const auto reference_builds=view->reference_mesh_build_count();
            for(int frame=0;frame<3;++frame) {
                timer.restart();
                view->navigate_camera(zoom?QPointF{}:QPointF{5.,-3.},QQuaternion{},
                    zoom?.05:0.,view->rect().center());
                actions.push_back(timer.nsecsElapsed()/1e6);
                render_frame();samples.push_back(timer.nsecsElapsed()/1e6);
            }
            std::cout<<"Assembly "<<(zoom?"zoom":"pan")<<" frames=3 mean_ms="
                <<std::accumulate(samples.begin(),samples.end(),0.)/samples.size()
                <<" camera_action_mean_ms="<<std::accumulate(actions.begin(),actions.end(),0.)/actions.size()
                <<" uploads="<<view->property("gpuMeshUploadCount").toULongLong()-uploads
                <<" reference_builds="<<view->reference_mesh_build_count()-reference_builds<<std::endl;
            check(view->property("gpuMeshUploadCount").toULongLong()==uploads,"Navigation reuploaded the base mesh");
            check(view->reference_mesh_build_count()==reference_builds,"Navigation rebuilt immutable reference geometry");
            if(zoom&&(!capture.isEmpty()||!compare.isEmpty())) {
                const auto image=view->grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                const QString name="/zoom.png";
                if(!capture.isEmpty())check(image.save(capture+name),"Cannot save zoom frame");
                if(!compare.isEmpty()) {
                    const auto expected=QImage(compare+name).convertToFormat(QImage::Format_RGBA8888);
                    check(expected.size()==image.size(),"Zoom framebuffer size changed");
                    int maximum=0;std::size_t changed=0;
                    for(int y=0;y<image.height();++y)for(int x=0;x<image.width()*4;++x){const int d=std::abs(int(image.constScanLine(y)[x])-int(expected.constScanLine(y)[x]));maximum=std::max(maximum,d);changed+=d!=0;}
                    std::cout<<"Assembly zoom framebuffer changed_channels="<<changed<<" maximum="<<maximum<<std::endl;
                    check(maximum<=1,"Zoom rendering changed beyond GPU rounding");
                }
            }
        }
        // Exercise the real mouse-handler path as well as deterministic camera
        // requests. In particular, account for the initial orbit-pivot pick.
        view->set_camera_state(camera);flush();finish();
        const auto mouse_uploads=view->property("gpuMeshUploadCount").toULongLong();
        const auto mouse_references=view->reference_mesh_build_count();
        const QPointF pressed=view->rect().center();
        const auto mouse=[&](QEvent::Type type,QPointF position,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,position,QPointF(view->mapToGlobal(position.toPoint())),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);
        };
        timer.restart();mouse(QEvent::MouseButtonPress,pressed,Qt::MiddleButton,Qt::MiddleButton);
        const auto press_ms=timer.nsecsElapsed()/1e6;
        double move_ms=0,handler_ms=0;
        for(int i=1;i<=3;++i) {
            timer.restart();mouse(QEvent::MouseMove,pressed+QPointF(9*i,2*i),Qt::NoButton,Qt::MiddleButton);
            handler_ms+=timer.nsecsElapsed()/1e6;render_frame();move_ms+=timer.nsecsElapsed()/1e6;
        }
        timer.restart();mouse(QEvent::MouseButtonRelease,pressed+QPointF(27,6),Qt::MiddleButton,Qt::NoButton);
        const auto release_ms=timer.nsecsElapsed()/1e6;flush();
        check(view->camera_state()!=camera,"Actual middle-button drag did not rotate the camera");
        check(view->property("gpuMeshUploadCount").toULongLong()==mouse_uploads&&view->reference_mesh_build_count()==mouse_references,
            "Actual mouse orbit rebuilt base geometry or references");
        std::cout<<"Assembly mouse orbit press_ms="<<press_ms<<" move_mean_ms="<<move_ms/3
            <<" handler_mean_ms="<<handler_ms/3<<" release_ms="<<release_ms<<std::endl;
        check(view->base_mesh_revision()==revision,"Orbit republished the base scene");
        check(kernel::body_calculation_count.load()==calculations,"Orbit calculated geometry");
        check(window.execute_console_command("documents").data==state,"Orbit changed the documents");
        std::cout<<"Assembly orbit preserved documents, base scene and kernel calculation count"<<std::endl;
        verify_assembly_lifecycle(application,window,*view);
        window.close();return 0;
    } catch(const std::exception& e){std::cerr<<"Assembly navigation verification failed: "<<e.what()<<std::endl;return 1;}
}
}
