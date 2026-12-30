#include <zima/sketcher/sketch_check.hpp>
#include <QElapsedTimer>
#include "document_tools_dialogs.hpp"
#include "workspace/step_import_status.hpp"
#include "application_settings.hpp"
#include "k_factor_calibration.hpp"
#include "../tests/native_property_fixture.hpp"
#include "../tests/guide_snapshot.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include <zima/document/history_cursor_scope.hpp>
#include <zima/ui/background_task.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include "../tests/broken_reference_fixture.hpp"
#include "../tests/thin_wire_verification.hpp"
#include <zima/sketcher/face_curve_reference.hpp>
#include <zima/sketcher/point_presentation.hpp>
#include <zima/document/feature_serialization.hpp>
#include "feature_parameter_panel.hpp"
#include "resource_icon.hpp"
#include "pdf_preview_tab.hpp"
#include "file_manager_tab.hpp"
#include <QPdfWriter>
#include "sketch_geometry_roles.hpp"
#include "thumbnail_image.hpp"
#include "../common/interaction_colors.hpp"
#include "../tests/gui_profile_fixture.hpp"
#include <QCheckBox>
#include <QToolButton>
#include <zima/document/component_source.hpp>
#include <zima/document/relation_program.hpp>
#include <QToolBar>
#include <QRadioButton>
#include <QStackedWidget>
#include <QUuid>
#include <QSettings>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <limits>
#include <QGroupBox>
#include <QScrollArea>
#include "primitive_properties_dialog.hpp"
#include "mech_keyway_parameter_panel.hpp"
#include "mech_spline_parameter_panel.hpp"
#include <zima/workspace/mech_keyway_operations.hpp>
#include "sweep2d_dialog.hpp"
#include "feature_view_cues.hpp"
#include "authored_feature_wire.hpp"
#include <zima/document/general_surface.hpp>
#include <zima/workspace/model_calculation.hpp>
#include "orientation_dialog.hpp"
#include "boundary_surface_dialog.hpp"
#include "surface_sewing_dialog.hpp"
#include "surface_thicken_dialog.hpp"
#include "general_surface_dialog.hpp"
#include "loft_dialog.hpp"
#include "surface_intersection_dialog.hpp"
#include "surface_trim_dialog.hpp"
#include "global_settings_dialog.hpp"
#include "controller_dialog.hpp"
#include "surface_wire_visibility.hpp"
#include "confirmed_face_hit.hpp"
#include "construction_reference_candidate_policy.hpp"
#include <zima/document/sheet_form_definition.hpp>
#include <zima/document/sheet_form_dimensions.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/transition_edge_display.hpp>
#include <QVariantAnimation>
#include <zima/document/named_views.hpp>
#include <zima/document/placement_json.hpp>
#include "sketch_properties_dialog.hpp"
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/flat_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <QTabBar>
#include <QTabWidget>
#include <QLabel>
#include <zima/document/dimension_layout_json.hpp>
#include <zima/drawing/drawing_template.hpp>
#include <zima/sketcher/text_geometry.hpp>
#include "primitive_properties_dialog.hpp"
#include "construction_properties_dialog.hpp"
#include "../tests/drill_point_test_support.hpp"
#include <QListWidget>
#include "../tests/sweep_test_support.hpp"
#include "../tests/construction_query_test_support.hpp"
#include "../tests/dxf_export_test_support.hpp"
#include "../tests/dxf_spline_import_test_support.hpp"
#include "../tests/stl_export_test_support.hpp"
#include <QFile>
#include "drawing_window.hpp"
#include <zima/drawing/measurement_dimension.hpp>
#include "console_ui_verification.hpp"
#include <zima/viewer/sweep_axis_route.hpp>
#include "history_tree_widget.hpp"
#include <QMenu>
#include <QFileDialog>
#include <zima/interchange/dxf.hpp>
#include <zima/interchange/step_model.hpp>
#include "component_properties_dialog.hpp"
#include "import_options_dialog.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include <zima/document/file_path.hpp>
#include <QTimer>
#include <QQuaternion>
#include <QMessageBox>
#include "assembly_workspace_window.hpp"
#include <zima/document/part_document.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <QApplication>
#include <QAction>
#include <QDockWidget>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QDialog>
#include <QPointer>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QCursor>
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QEventLoop>
#include <QThread>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QDoubleSpinBox>
#include <QProgressBar>
#include <QComboBox>
#include <QTableWidget>
#include <QSpinBox>
#include <zima/ui/reference_cell.hpp>
#include <cmath>
#include <zima/viewer/mesh_view.hpp>
#include <chrono>
#include <iostream>
#include <stdexcept>

#include "confirmed_face_hit.hpp"

namespace zima::app {
int verify_render_body(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
#include "ordered_up_to_ui_verification.inc"
#include "cylindrical_up_to_ui_verification.inc"
#include "assembly_preview_wire_ui_verification.inc"
#include "broken_reference_ui_verification.inc"
#include "partial_generator_ui_verification.inc"
#include "sheet_form_ui_verification.inc"
#include "routing_port_ui_verification.inc"
#include "sketch_exit_ui_verification.inc"
#include "sketch_reference_retirement_ui_verification.inc"
#include "sketch_toolbar_ui_verification.inc"
#include "sketch_check_ui_verification.inc"
#include "sheet_transform_ui_verification.inc"
#include "import_origin_ui_verification.inc"
#include "component_parameters_ui_verification.inc"
#include "modeled_thread_ui_verification.inc"
// Specialized GUI suites must not inherit the large general console suite's
// local document snapshots on the Windows main-thread stack.
Q_NEVER_INLINE static int verify_general_command_console(QApplication& application,
    AssemblyWorkspaceWindow& window,const std::filesystem::path& directory);
Q_NEVER_INLINE static int verify_axis_up_to(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        auto document=zima::document::PartDocument::create_default();
        document.history.clear();document.sketches.clear();document.constructions.clear();
        auto plane=zima::document::PartDocument::create_construction(zima::document::ConstructionKind::Plane);
        plane.base_plane=zima::document::LocalDatumPlane::XZ;plane.base_plane_auto=false;
        plane.origin=plane.entity_origin={0,60,0};plane.direction={0,1,0};plane.name="End plane";
        document.constructions={plane};
        zima::document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Axis test"));
        graph.insert({zima::document::PartHistoryKind::Construction,plane.id});document.set_body_history(graph);
        const auto file=directory/"axis-up-to-ui.prtz";document.save(file);
        window.showMaximized();flush();check(window.open_document_path(QString::fromStdString(file.string())),"Axis fixture open failed");flush();
        auto* action=window.findChild<QAction*>("constructionAxisAction");check(action&&action->isEnabled(),"Axis action unavailable");action->trigger();flush();
        const auto find_dialog=[&]() -> ConstructionPropertiesDialog* {
            for(auto* item:window.findChildren<QDialog*>())if(item->isVisible())
                if(auto* typed=dynamic_cast<ConstructionPropertiesDialog*>(item))return typed;
            return nullptr;
        };
        auto* dialog=find_dialog();check(dialog,"Axis properties missing");
        dialog->findChild<QComboBox*>("axisEndMode0")->setCurrentIndex(1);flush();
        auto* table=dialog->findChild<QTableWidget*>("axisEndTarget0");
        QMetaObject::invokeMethod(table,"cellClicked",Qt::DirectConnection,Q_ARG(int,0),Q_ARG(int,1));flush();
        auto* view=dynamic_cast<zima::viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Axis View missing");
        std::optional<QPointF> pixel;
        for(int y=20;y<view->height()-20&&!pixel;y+=8)for(int x=20;x<view->width()-20&&!pixel;x+=8) {
            const auto hits=view->selection_candidates_at({double(x),double(y)});
            if(!hits.empty()&&hits.front().owner_id==plane.entity_id&&hits.front().semantic_key=="plane")pixel=QPointF(x,y);
        }
        check(pixel.has_value(),"Axis target plane not offered by common picker");
        const auto global=view->mapToGlobal(pixel->toPoint());
        QMouseEvent move(QEvent::MouseMove,*pixel,global,Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
        QMouseEvent press(QEvent::MouseButtonPress,*pixel,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(view,&press);
        QMouseEvent release(QEvent::MouseButtonRelease,*pixel,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&release);flush();
        check(dialog->pending_value().axis_ends[0].target.owner_id==plane.entity_id,"Axis target click differs from hover");
        const auto id=dialog->pending_value().id;
        window.grab().save(QString::fromStdString((directory/"axis-up-to-ui.png").string()));
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(find_dialog()==nullptr,"Axis Up-to OK rejected");
        const auto run=[&](const QString& command){auto result=window.execute_console_command(command);if(!result.ok)throw std::runtime_error(result.message);return result;};
        const QString get=QString::fromStdString(commands::Json{{"command","construction.get"},{"arguments",{{"construction",id}}}}.dump());
        std::cout<<"Axis after OK "<<id<<": "<<run("construction.list").data.dump()<<std::endl;
        check(run(get).data.at("forward_end").at("owner_id")==plane.entity_id,"Axis commit lost end target");
        run("undo");run("redo");
        std::cout<<"Axis after Redo: "<<run("construction.list").data.dump()<<std::endl;
        check(run(get).data.at("forward_end").at("condition")=="up_to","Axis Up-to Redo failed");
        std::cout<<"Axis Up-to GUI picker, OK and Undo/Redo passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
Q_NEVER_INLINE static int verify_sketch_roles(QApplication& application, AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        auto part=document::PartDocument::create_default();
        auto feature=document::PartDocument::create_sketch_container();
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
        const auto line=sketch.add_segment(5,5,25,5);
        const auto circle=sketch.add_circle(40,15,5);
        const auto arc=sketch.add_arc(65,5,70,5,65,10);
        const auto ellipse=sketch.add_ellipse(90,5,98,5,90,9);
        const auto elliptical_arc=sketch.add_elliptical_arc(
            120,5,128,5,120,9,128,5,120,9);
        const auto spline=sketch.add_bspline(
            {{145,5},{150,13},{155,-3},{160,5}});
        part.history={feature};part.sketches={sketch};
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Construction roles");
        graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        const auto path=directory/"sketch-roles-ui.prtz";part.save(path);
        window.showMaximized();check(window.open_document_path(QString::fromStdString(path.string())),"Sketch role fixture failed to open");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Body activation failed");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Tree missing");
        const auto find_row=[&](const std::string& id){QTreeWidgetItem* found{};for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==id && (id!=sketch.id || (*it)->data(0,Qt::UserRole+3).toString()=="part-sketch")){found=*it;break;}return found;};
        auto* row=find_row(sketch.id);check(row,"Sketch row missing");window.show_tree_item_properties(row);flush();
        auto* open=window.findChild<QPushButton*>("sketchOpenButton");check(open,"Sketch button missing");open->click();flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"View missing");
        const auto visible_points=[&] {
            static_cast<void>(view->grabFramebuffer());flush();
            return view->property("paintedActiveSketchPointCount").toULongLong();
        };
        view->fit_all();flush();
        // A full ellipse has two solver-only cardinal handles which are
        // intentionally absent from the editable point overlay.
        const auto visible_count=sketch.points.size()-sketcher::hidden_derived_control_points(sketch).size();
        check(visible_points()==visible_count,"Profile Sketch points are not all visible");
        const auto context=[&](const std::string& id,const char* action_name,bool expect_both){
            auto* item=find_row(id);check(item,"Geometry row missing");tree->setCurrentItem(item);tree->scrollToItem(item);flush();
            bool found=false,both=false;
            QTimer::singleShot(0,&window,[&]{
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                both=menu->findChild<QAction*>("sketchAuxiliaryRoleAction")&&menu->findChild<QAction*>("sketchConstructionRoleAction");
                auto* action=menu->findChild<QAction*>(action_name);
                if(action){found=!action->icon().isNull();action->trigger();}menu->close();
            });
            QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(item).center()));flush();
            check(found,"Construction context action missing");check(!expect_both||both,"Normal geometry must offer both alternative roles");
        };
        // A real rectangle selection has no confirmed single candidate. Right
        // click must retain it and convert all of its native items atomically.
        const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        view->clear_selection();
        mouse(QEvent::MouseMove,{2,2},Qt::NoButton,Qt::NoButton);
        mouse(QEvent::MouseButtonPress,{2,2},Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,{double(view->width()-2),double(view->height()-2)},Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,{double(view->width()-2),double(view->height()-2)},Qt::LeftButton,Qt::NoButton);
        check(view->sketch_selection().size()>=6,"Rectangle did not select the fixture curves");
        const auto initial=*window.active_sketch_for_test();
        // Inspect the actual selected stroke before any deselect or mouse movement.
        const auto check_selected_stroke=[&](SketchGeometryRole role) {
            const auto image=view->grabFramebuffer();
            const auto local=[&](QPointF at){
                const auto ray=view->ray_at(at);
                check(ray.has_value(),"Missing Sketch role ray");
                return sketch.intersect_ray(ray->first,ray->second).value();
            };
            const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
            const double ux=b[0]-a[0],uy=b[1]-a[1],vx=c[0]-a[0],vy=c[1]-a[1];
            const auto screen=[&](double x){
                return QPointF((x-a[0])*vy-(5-a[1])*vx,ux*(5-a[1])-uy*(x-a[0]))*(100./(ux*vy-uy*vx));
            };
            const auto p=screen(5),q=screen(25);
            const auto ratio=view->devicePixelRatioF();
            const int length=int(QLineF(p,q).length()*ratio);
            int ink=0,gap=0;
            for(int i=8;i<length-8;++i) {
                const auto at=((p+(q-p)*(double(i)/length))*ratio).toPoint();
                if(!image.rect().adjusted(2,2,-2,-2).contains(at))continue;
                bool selected=false;
                for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x) {
                    const auto color=image.pixelColor(at+QPoint(x,y));
                    selected|=color.red()<100&&color.green()>140&&color.blue()>175;
                }
                if(selected)++ink;else ++gap;
            }
            check(ink>6&&(role==SketchGeometryRole::Profile?gap==0:gap>0),
                "Selected Sketch role was painted with the wrong stroke before deselection");
        };
        const auto batch=[&](const char* action_name,SketchGeometryRole role) {
            bool found=false;QTimer::singleShot(0,&window,[&]{
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                if(auto* action=menu->findChild<QAction*>(action_name)){found=!action->icon().isNull();action->trigger();}menu->close();
            });
            mouse(QEvent::MouseButtonPress,{2,2},Qt::RightButton,Qt::RightButton);
            mouse(QEvent::MouseButtonRelease,{2,2},Qt::RightButton,Qt::NoButton);
            check(found,"Multi-selection right click did not offer the role action");
            for(const auto& id:{line,circle,arc,ellipse,elliptical_arc,spline})
                check(sketch_geometry_role(*window.active_sketch_for_test(),id)==role,"Batch conversion omitted a selected curve");
            check(view->sketch_selection().size()>=6,"Batch conversion lost the View selection");
            check_selected_stroke(role);
        };
        batch("sketchAuxiliaryRoleAction",SketchGeometryRole::Construction);
        const auto auxiliary=*window.active_sketch_for_test();
        auto* undo=window.findChild<QAction*>("undoAction");
        auto* redo=window.findChild<QAction*>("redoAction");
        check(undo&&undo->isEnabled(),"Batch Undo unavailable");undo->trigger();flush();
        check(window.active_sketch_for_test()->serialized()==initial.serialized(),"Batch conversion was not one Undo step");
        check(redo&&redo->isEnabled(),"Batch Redo unavailable");redo->trigger();flush();
        check(window.active_sketch_for_test()->serialized()==auxiliary.serialized(),"Batch Redo changed geometry");
        // Undo may retire picking state. Recreate the same rectangle explicitly.
        view->clear_selection();
        mouse(QEvent::MouseMove,{2,2},Qt::NoButton,Qt::NoButton);
        mouse(QEvent::MouseButtonPress,{2,2},Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,{double(view->width()-2),double(view->height()-2)},Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,{double(view->width()-2),double(view->height()-2)},Qt::LeftButton,Qt::NoButton);
        batch("sketchConstructionRoleAction",SketchGeometryRole::Centerline);
        batch("sketchProfileRoleAction",SketchGeometryRole::Profile);
        check(window.active_sketch_for_test()->points.size()==initial.points.size(),"Batch roles changed native point ownership");
        view->clear_selection();tree->clearSelection();flush();
        const auto before_tree_group=window.active_sketch_for_test()->serialized();
        const std::set<std::string> tree_group{line,circle,spline};
        bool first_tree_click=true;
        for(const auto& id:tree_group) {
            auto* item=find_row(id);check(item,"Tree group curve missing");
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->scrollToItem(item);flush();const QPointF p=tree->visualItemRect(item).center();
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,p,tree->viewport()->mapToGlobal(p.toPoint()),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,first_tree_click?Qt::NoModifier:Qt::ControlModifier);
                QApplication::sendEvent(tree->viewport(),&event);flush();
            }
            first_tree_click=false;
        }
        check(tree->selectedItems().size()==3,"Ctrl-click did not retain the Tree curve group");
        auto* tree_group_row=find_row(line);tree->scrollToItem(tree_group_row);flush();
        bool tree_action=false;
        QTimer::singleShot(0,&window,[&] {
            auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            if(auto* action=menu->findChild<QAction*>("sketchAuxiliaryRoleAction")) {
                tree_action=menu->property("sketchRoleSelectionCount").toInt()==3;action->trigger();
            }
            menu->close();
        });
        tree->customContextMenuRequested(tree->visualItemRect(tree_group_row).center());flush();
        check(tree_action&&tree->selectedItems().size()==3,"Tree context conversion lost its selection group");
        const auto tree_candidates=view->sketch_selection();
        for(const auto& id:tree_group) {
            check(window.active_sketch_for_test()->geometry_role(id)==sketcher::GeometryRole::Construction,"Tree batch omitted a selected curve");
            check(std::ranges::any_of(tree_candidates,[&](const auto& c){return c.semantic_key.ends_with(":"+id);}),"Tree batch omitted a curve's View highlight");
        }
        check(window.active_sketch_for_test()->geometry_role(arc)==sketcher::GeometryRole::Profile,"Tree batch modified an unselected curve");
        const auto after_tree_group=window.active_sketch_for_test()->serialized();
        undo->trigger();flush();check(window.active_sketch_for_test()->serialized()==before_tree_group,"Tree group was not one Undo step");
        redo->trigger();flush();check(window.active_sketch_for_test()->serialized()==after_tree_group,"Tree group Redo changed geometry");
        undo->trigger();flush();view->clear_selection();tree->clearSelection();flush();
        const auto verify_roles=[&](const std::string& geometry,const char* kind) {
            context(geometry,"sketchAuxiliaryRoleAction",true);
            if(geometry==line)check_selected_stroke(SketchGeometryRole::Construction);
            check(visible_points()==visible_count,
                (std::string(kind)+" points disappeared after conversion to auxiliary geometry").c_str());
            context(geometry,"sketchProfileRoleAction",false);
            check(visible_points()==visible_count,
                (std::string(kind)+" points disappeared after returning to profile geometry").c_str());
            context(geometry,"sketchConstructionRoleAction",true);
            check(visible_points()==visible_count,
                (std::string(kind)+" points disappeared after conversion to construction geometry").c_str());
        };
        verify_roles(line,"Segment");
        verify_roles(circle,"Circle");
        verify_roles(arc,"Arc");
        verify_roles(ellipse,"Ellipse");
        verify_roles(elliptical_arc,"Elliptical arc");
        verify_roles(spline,"B-spline");
        // Construction curves now start hidden. Explicitly show the segment,
        // and exercise both visibility transitions on the circle.
        context(line,"sketchGeometryVisible3DAction",false);
        context(circle,"sketchGeometryVisible3DAction",false);
        context(circle,"sketchGeometryVisible3DAction",false);
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        SketchPropertiesDialog* properties{};
        for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* typed=dynamic_cast<SketchPropertiesDialog*>(dialog))properties=typed;
        check(properties,"Sketch properties did not resume");properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto saved=zima::test::load_part_with_properties(path);const auto& result=saved.sketches.front();
        check(result.geometry_is_centerline(line)&&result.geometry_is_centerline(circle)&&
            result.geometry_is_centerline(arc)&&result.geometry_is_centerline(ellipse)&&
            result.geometry_is_centerline(elliptical_arc)&&result.geometry_is_centerline(spline)&&
            !result.geometry_visible_in_3d(circle),"Role or visibility not persisted");
        bool line_shown=false,circle_shown=false;
        for(const auto& edge:view->mesh().edges){if(edge.reference.semantic_key=="segment:"+line){line_shown=true;check(edge.dash_dot&&!edge.infinite,"Construction segment not finite dash-dot");}if(edge.reference.semantic_key=="circle:"+circle)circle_shown=true;}
        check(line_shown&&!circle_shown,"3D construction visibility differs from saved settings");
        window.grab().save(QString::fromStdString((directory/"sketch-roles-ui.png").string()));
        std::cout<<"Sketch role context menus, finite 3D display and visibility persistence passed\n";return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
#include "feature_ui_verification.inc"
#include "feature_selection_ui_verification.inc"
#include "feature_side_reversal_ui_verification.inc"
#include "boundary_surface_ui_verification.inc"
#include "planar_surface_ui_verification.inc"
#include "curve_arc_ui_verification.inc"
#include "sheet_cut_skin_ui_verification.inc"
#include "surface_wire_visibility_ui_verification.inc"
#include "general_surface_ui_verification.inc"
#include "profile_point_order_ui_verification.inc"
#include "cursor_orbit_ui_verification.inc"
#include "controller_ui_verification.inc"
#include "point_circle_ui_verification.inc"
#include "loft_intersection_ui_verification.inc"
#include "loft_ui_verification.inc"
#include "surface_intersection_ui_verification.inc"
#include "surface_trim_ui_verification.inc"
#include "relief_confirmation_ui_verification.inc"
#include "projection_ui_verification.inc"
#include "wrapping_ui_verification.inc"
#include "mech_keyway_ui_verification.inc"
#include "mech_spline_ui_verification.inc"
#include "drawing_file_rename_ui_verification.inc"
#include "drawing_sheet_axes_ui_verification.inc"

#include "cylinder_mate_ui_verification.inc"
#include "subassembly_mate_ui_verification.inc"
#include "pdf_preview_ui_verification.inc"
#include "component_reference_flow_ui_verification.inc"
#include "sphere_mate_ui_verification.inc"
#include "tangent_mate_ui_verification.inc"
#include "create_component_ui_verification.inc"
#include "vector_profiles_ui_verification.inc"
#include "sheet_calibration_ui_verification.inc"
#include "assembly_curves_ui_verification.inc"
#include "placement_origin_drag_ui_verification.inc"
Q_NEVER_INLINE static int verify_feature_axis_ends(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
            if(!result.ok)throw std::runtime_error(result.message);return result.data;
        };
        window.showMaximized();flush();
        for(const auto* kind:{"part","assembly"}) {
            const auto name=std::string("feature-axis-")+kind+"-"+
                QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
            const auto created=run("new",{{"type",kind},{"name",name}});flush();
            const auto active=std::ranges::find_if(created,[](const auto& row){return row.at("active").template get<bool>();});
            check(active!=created.end(),"New Feature document is inactive");
            const auto owner=active->at("id").get<std::string>();
            const auto native_path=std::filesystem::u8path(active->at("path").get<std::string>());
            const auto target=run("construction.create",{{"kind","plane"},{"base_plane","xy"},{"offset_mm",25},{"name","Axis target"}});
            const auto revision=run("documents");
            auto* action=window.findChild<QAction*>("featureShortcut1Action");
            check(action&&action->isEnabled(),"Shared Axis shortcut unavailable");action->trigger();flush();
            const auto editor=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
            auto* dialog=editor();check(dialog&&dialog->isVisible(),"Shared Axis dialog missing");
            check(dialog->findChild<QGroupBox*>("featurePlaneGroup")->isVisible()&&
                dialog->findChild<QWidget*>("featureAxisDirectionSelector")->isVisible()&&
                !dialog->findChild<QWidget*>("featureProfilePlaneSelector")->isVisible()&&
                !dialog->findChild<QComboBox*>("featureProfilePlane")->isVisible(),
                "Axis must expose direction while hiding its inactive work-plane selector");
            check(dialog->set_reference(0,{{},owner+":origin","origin:point"},"Origin"),"Axis Origin entry rejected");flush();
            const auto id=dialog->container_id();
            auto* first=dialog->findChild<QComboBox*>("featureSideEnd0");
            auto* second=dialog->findChild<QComboBox*>("featureSideEnd1");
            auto* length=dialog->findChild<QDoubleSpinBox*>("featureSideValue0");
            check(first&&second&&first->isVisible()&&second->isVisible(),"Axis end controls missing");
            length->setValue(17.25);second->setCurrentIndex(2);first->setCurrentIndex(2);flush();
            check(!dialog->pending_value().feature.sides[0].axis_enabled&&dialog->pending_value().feature.sides[0].length==17.25,
                "Disabling an Axis end destroyed its authored length");
            first->setCurrentIndex(1);
            dialog->set_extrusion_target({target.at("entity").get<std::string>(),"plane",{}},{0,0,25},{0,0,1},"Axis target");flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Axis View missing");
            const auto find_axis=[&](const auto& axes){return std::ranges::find_if(axes,[&](const auto& value){return value.reference.owner_id==id&&value.reference.semantic_key=="axis";});};
            const auto base_axis=find_axis(view->mesh().axes);
            const auto context_axis=find_axis(view->transient_context_mesh().axes);
            check((base_axis!=view->mesh().axes.end()&&std::abs(base_axis->display_length-25)<1e-8)||
                  (context_axis!=view->transient_context_mesh().axes.end()&&std::abs(context_axis->display_length-25)<1e-8),
                "Axis Up-to preview did not update");
            check(run("documents")==revision,"Axis draft changed the document");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Axis OK did not commit and close");
            run("save");
            const auto saved=std::string(kind)=="part"?zima::test::load_part_with_properties(native_path):
                assembly::AssemblyDocument::load(native_path).feature_document();
            const auto* stored=saved.find_container(id);check(stored,"Shared Axis did not persist");
            check(!stored->feature.sides[1].axis_enabled&&stored->feature.sides[0].length==17.25&&
                stored->feature.sides[0].extrusion_extent==document::EndCondition::UpTo,"Axis native file lost inactive settings");
            const auto row=[&]() -> QTreeWidgetItem* {
                for(QTreeWidgetItemIterator i(window.findChild<QTreeWidget*>("documentTree"));*i;++i)
                    if((*i)->data(0,Qt::UserRole).toString().toStdString()==id&&
                        ((*i)->data(0,Qt::UserRole+3)=="part-container"||(*i)->data(0,Qt::UserRole+3)=="assembly-cut"))return *i;
                throw std::runtime_error("Axis Tree row missing");
            };
            window.show_tree_item_properties(row());flush();dialog=editor();check(dialog,"Axis Properties did not reopen");
            const auto before=run("documents");dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&run("documents")==before,"Unchanged Axis OK created a transaction");
            window.show_tree_item_properties(row());flush();dialog=editor();check(dialog,"Axis Cancel editor missing");
            dialog->findChild<QComboBox*>("featureSideEnd0")->setCurrentIndex(0);
            dialog->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(41);
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run("documents")==before,"Axis Cancel committed pending values");
            window.show_tree_item_properties(row());flush();dialog=editor();
            check(dialog,"Feature owned Sketch editor missing");
            dialog->findChild<QComboBox*>("featureType")->setCurrentIndex(3);flush();
            dialog->findChild<QPushButton*>("featureSketchButton")->click();flush();
            check(!editor(),"Feature properties remained open inside its Sketcher");
            auto* finish=window.findChild<QAction*>("finishSketchAction");
            check(finish&&finish->isEnabled(),"Feature owned Sketch did not enter Sketcher");
            finish->trigger();flush();dialog=editor();
            check(dialog,"Feature owned Sketch did not return to its shared properties");
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run("documents")==before,"Cancelling Feature Sketch round trip created a transaction");
            auto* sketch_action=window.findChild<QAction*>("featureShortcut3Action");
            check(sketch_action&&sketch_action->isEnabled(),"Shared Sketch shortcut unavailable");
            sketch_action->trigger();flush();dialog=editor();check(dialog,"New Sketch Feature dialog missing");
            check(dialog->set_reference(0,{{},owner+":origin","origin:point"},"Origin"),"New Sketch Feature Origin entry rejected");flush();
            dialog->findChild<QPushButton*>("featureSketchButton")->click();flush();
            check(!editor()&&finish->isEnabled(),"New Feature Sketch draft did not enter Sketcher");
            finish->trigger();flush();dialog=editor();check(dialog,"New Feature Sketch draft did not return to Properties");
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run("documents")==before,"Cancelling a new Feature Sketch draft created a transaction");
        }
        std::cout<<"Ordinary Feature Axis: Part/Assembly shared dialog, Up-to preview, disabled ends, retained lengths, native files, unchanged OK and Cancel passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Feature Axis GUI: "<<error.what()<<'\n';return 1;}
}

Q_NEVER_INLINE static int verify_feature_prototype(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        window.showMaximized();flush();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHEET_AXES_FILE")){verify_drawing_sheet_axes_ui(application,window,directory);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAWING_RENAME_ONLY")){verify_drawing_file_rename_ui(application,window,directory);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_CONTEXT_ONLY")){verify_sketch_context_conversion(application,window,directory);return 0;}
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","new"},{"arguments",{{"type","part"},{"name","feature-gui"}}}}.dump())).ok,"Prototype Part creation failed");flush();
        auto* action=window.findChild<QAction*>("featurePrototypeAction");check(action&&action->isEnabled(),"Feature command unavailable");action->trigger();flush();
        auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));check(dialog&&dialog->isVisible(),"Feature GUI did not open");
        auto* first=dialog->findChild<QComboBox*>("featureSideMode0");auto* second=dialog->findChild<QComboBox*>("featureSideMode1");
        check(first->currentIndex()==1&&second->currentIndex()==0,"Unexpected initial side modes");
        second->setCurrentIndex(2);flush();
        auto* angle=dialog->findChild<QDoubleSpinBox*>("featureSideValue1");check(angle->maximum()==360&&angle->value()==90,"Rotation controls not updated");
        angle->setValue(123);second->setCurrentIndex(1);angle->setValue(37);
        auto* side_end=dialog->findChild<QComboBox*>("featureSideEnd1");side_end->setCurrentIndex(1);
        second->setCurrentIndex(0);second->setCurrentIndex(2);
        check(angle->value()==123&&side_end->currentIndex()==0,"Switching a side discarded its rotation settings");
        second->setCurrentIndex(1);
        check(angle->value()==37&&side_end->currentIndex()==1,"Switching a side discarded its extrusion settings");
        second->setCurrentIndex(2);
        const auto pending=dialog->pending_value().feature;
        check(pending.sides[1].length==37&&pending.sides[1].angle_degrees==123&&
              pending.sides[1].extrusion_extent==document::EndCondition::UpTo,
            "Feature editing definition lost inactive operation parameters");
        auto* symmetric=dialog->findChild<QCheckBox*>("featureSymmetric");symmetric->setChecked(true);check(!second->isEnabled(),"Symmetry did not lock second side");symmetric->setChecked(false);
        check(dialog->pending_value().feature.sides==pending.sides,"Symmetry discarded independent side settings");
        dialog->findChild<QComboBox*>("featureResult")->setCurrentIndex(2);check(dialog->findChild<QDoubleSpinBox*>("featureThickness")->isEnabled(),"Thin mode did not enable thickness");
        auto* result=dialog->findChild<QComboBox*>("featureResult");
        for(int a=0;a<3;++a)for(int b=0;b<3;++b)for(int r=0;r<3;++r){
            first->setCurrentIndex(a);second->setCurrentIndex(b);result->setCurrentIndex(r);
            auto* add=dialog->findChild<QPushButton*>("featureAdd");
            auto* cut=dialog->findChild<QPushButton*>("featureSubtract");
            const bool enabled=r!=1;
            check(add->isEnabled()==enabled&&cut->isEnabled()==enabled,"Common operation availability differs from modes");
            if(enabled){
                if(cut->isChecked())add->click();
                cut->click();check(cut->isChecked()&&!add->isChecked(),"Subtract is not exclusive");
                const auto active=dialog->pending_value();
                cut->click();
                check(!cut->isChecked()&&!add->isChecked()&&dialog->pending_value().feature.sketch_only(),"Subtract cannot be disabled");
                cut->click();check(dialog->pending_value().feature==active.feature,"Re-enabling Subtract lost side settings");
                add->click();check(add->isChecked()&&!cut->isChecked(),"Add is not exclusive");
                add->click();check(!add->isChecked()&&!cut->isChecked()&&dialog->pending_value().feature.sketch_only(),"Add cannot be disabled");
                add->click();
            }
        }
        first->setCurrentIndex(1);second->setCurrentIndex(2);result->setCurrentIndex(0);
        dialog->findChild<QPushButton*>("featureSubtract")->click();
        auto* plus=dialog->findChild<QPushButton*>("featureAdd");
        const auto icon_color=[](QPushButton* button){const auto icon=button->icon().pixmap({18,18}).toImage();return icon.pixelColor(icon.width()/2,icon.height()/2);};
        check(icon_color(plus)==QColor("#4DD811"),"Add icon is not green at rest");
        QEnterEvent enter(QPointF(2,2),QPointF(2,2),QPointF(plus->mapToGlobal(QPoint(2,2))));QApplication::sendEvent(plus,&enter);
        check(icon_color(plus)==QColor("#4DD811"),"Add icon lost its green identity on hover");
        QEvent leave(QEvent::Leave);QApplication::sendEvent(plus,&leave);
        check(icon_color(plus)==QColor("#4DD811"),"Add icon did not restore green after hover");
        plus->click();QApplication::sendEvent(plus,&leave);
        check(plus->isChecked()&&icon_color(plus)==QColor("#4DD811"),"Selected Add lost its checked state or green icon after pointer leave");
        dialog->findChild<QPushButton*>("featureSubtract")->click();
        check(icon_color(plus)==QColor("#4DD811"),"Deselected Add icon did not restore green");
        check(icon_color(dialog->findChild<QPushButton*>("featureSubtract"))==QColor("#FF0000"),"Subtract icon is not red");
        window.grab().save(QString::fromStdString((directory/"feature-prototype-ui.png").string()));
        dialog->reject();flush();
        check(!window.findChild<QWidget*>("featurePropertiesDialog"),"Feature prototype did not close");
        action->trigger();flush();dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));check(dialog,"Feature prototype cannot reopen");dialog->reject();flush();
        auto restored=pending;restored.symmetric=true;restored.result_type=document::ProfileResultType::Thin;
        restored.thin_thickness=.75123456789;restored.thin_mode=document::ThinMode::Symmetric;
        restored.origin_centerline=restored.centroid_centerline=true;restored.profile_plane_offset=-3.5123456789;
        restored.sides[0].length=51.123456789;restored.sides[1].angle_degrees=123.123456789;
        restored.sketch_id="owned-sketch";restored.axis_segment_id="construction-axis";
        auto definition=document::PartDocument::create_feature_container(restored.sketch_id);definition.feature=restored;
        definition.name=restored.automatic_name;
        dialog=new PrimitivePropertiesDialog(definition,false,true,[](document::HistoryContainer){},&window);dialog->show();flush();
        check(dialog->pending_value().feature==restored,"Feature dialog failed to restore its complete editing definition");
        check(dialog->pending_value().feature.effective_side(1)==restored.sides[0],"Symmetric Feature did not derive its effective second side");
        dialog->reject();flush();
        verify_sketch_context_conversion(application,window,directory);
        verify_feature_empty_preview(application,window,directory);
        verify_feature_sketch_visibility(application,window,directory);
        verify_feature_modeling(application,window,directory);
        verify_feature_operation_tree(application,window,directory);
        verify_placed_origin_visibility(application,window,directory);
        std::cout<<"Feature GUI: parameter modes, Sketch creation, OK, Cancel and Undo/Redo passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
#include "history_deletion_ui_verification.inc"
#include "assembly_history_cursor_ui_verification.inc"
#include "part_history_cursor_ui_verification.inc"
#include "bolt_sketch_ui_verification.inc"
Q_NEVER_INLINE static int verify_shaft_thread_dialog(AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[] {QApplication::processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QApplication::processEvents();};
        const auto call=[&](const char* command,commands::Json arguments=commands::Json::object()) {
            auto answer=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
            if(!answer.ok)throw std::runtime_error(answer.message);flush();return answer;
        };
        window.showMaximized();flush();
        {
            const auto sleeve="thread-bore-"+kernel::make_stable_id();
            call("new",{{"type","part"},{"name",sleeve}});
            const auto stock=test::circular_commands(call,{{"radius_mm",12},{"height_mm",30}}).data.at("container").get<std::string>();
            const auto bore=test::circular_commands([&](const char* command,commands::Json args) {
                if(std::string_view(command)=="feature.create")args["combine"]="subtract";
                return call(command,std::move(args));
            },{{"radius_mm",4.25},{"height_mm",30}}).data.at("container").get<std::string>();
            call("save");
            const auto part=zima::test::load_part_with_properties(directory/(sleeve+".prtz"));
            const auto thread=call("shaft_thread.create",{{"cylinder",{{"owner",bore},{"key",test::profile_key(part,bore,"side")}}},
                {"start",{{"owner",stock},{"key",test::profile_key(part,stock,"z_min")}}},{"designation","M10"},{"length_mm",15}}).data.at("container").get<std::string>();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
            auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"Bore View or Tree missing");
            const auto camera=view->camera_state();
            // The centre ray enters through the opening, then strikes the far wall.
            view->set_camera_frame({0,-70,-70},{0,1,1},{0,0,1},viewer::ProjectionMode::Orthographic,100.,45.);flush();
            const auto offers=view->selection_candidates_at(QPointF(view->width()*.5,view->height()*.5));
            check(!offers.empty()&&offers.front().owner_id==thread,"Internal thread not offered on the bore");
            view->set_camera_state(camera);
            QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==thread&&(*i)->data(0,Qt::UserRole+3)=="part-container"){row=*i;break;}
            check(row,"Bore thread Tree row missing");window.show_tree_item_properties(row);flush();
            auto* dialog=window.findChild<QDialog*>("shaftThreadDialog");check(dialog&&dialog->isVisible(),"Bore thread Properties missing");
            auto* sizes=dialog->findChild<QComboBox*>("shaftThreadSize");
            auto* root=dialog->findChild<QDoubleSpinBox*>("shaftThreadRootDiameter");
            check(root&&!root->isEnabled()&&root->value()==8.5,"Internal thread must use the actual bore");
            if(qEnvironmentVariableIsSet("ZIMA_THEME_PREVIEW"))
                dialog->grab().save(qEnvironmentVariable("ZIMA_THEME_PREVIEW")+"-bore.png");
            check(sizes&&sizes->currentText()=="M10"&&sizes->findText("M12")<0,"Pilot diameter filter failed");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            call("save");
        }
        const auto name="shaft-dialog-"+kernel::make_stable_id();
        call("new",{{"type","part"},{"name",name}});
        const auto shaft=test::circular_commands(call,{{"radius_mm",4.9},{"height_mm",30}}).data.at("container").get<std::string>();call("save");
        const auto part=zima::test::load_part_with_properties(directory/(name+".prtz"));
        const auto id=call("shaft_thread.create",{{"cylinder",{{"owner",shaft},{"key",test::profile_key(part,shaft,"side")}}},
            {"start",{{"owner",shaft},{"key",test::profile_key(part,shaft,"z_min")}}},{"designation","M10"},{"length_mm",15}}).data.at("container").get<std::string>();
        const auto get=[&]{return call("shaft_thread.get",{{"container",id}}).data;};
        {
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
            auto* rows=window.findChild<QTreeWidget*>("documentTree");check(view&&rows,"Thread View or Tree missing");
            const auto before=call("documents").data;
            const auto calculations=kernel::body_calculation_count.load();
            const auto camera=view->camera_state();
            const QPointF pixel(view->width()*.5,view->height()*.5);
            for(double z:{25.,7.}) {
                view->set_camera_frame({0,-100,z},{0,1,0},{0,0,1},viewer::ProjectionMode::Orthographic,100.,45.);flush();
                const auto offers=view->selection_candidates_at(pixel);
                check(!offers.empty()&&offers.front().owner_id==(z>15?shaft:id),z>15?"Thread priority extended beyond the threaded length":"Thread did not take priority on the shaft");
                check(std::ranges::any_of(offers,[&](const auto& c){return c.owner_id==shaft;}),"Thread removed the stock from the selection cycle");
            }
            const auto click=[&](QEvent::Type type) {
                QMouseEvent event(type,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            const auto designation=[&]{return std::ranges::any_of(view->mesh().dimensions,[&](const auto& d) {
                return d.reference.owner_id==id&&d.kind==kernel::ViewerDimensionKind::Diameter&&
                    d.display_text_override=="M10"&&d.value==10.;
            });};
            click(QEvent::MouseButtonPress);click(QEvent::MouseButtonRelease);
            check(!designation()&&std::ranges::any_of(rows->selectedItems(),[&](const auto* row) {
                return row->data(0,Qt::UserRole).toString().toStdString()==id;
            }),"Thread click lost Tree synchronization or inspected prematurely");
            click(QEvent::MouseButtonDblClick);click(QEvent::MouseButtonRelease);
            check(designation(),"Thread double click did not expose M10");
            if(qEnvironmentVariableIsSet("ZIMA_THEME_PREVIEW"))
                window.grab().save(qEnvironmentVariable("ZIMA_THEME_PREVIEW")+"-thread.png");
            check(call("documents").data==before&&kernel::body_calculation_count.load()==calculations,"Thread inspection modified geometry");
            view->set_camera_state(camera);
        }
        for(const bool commit:{false,true}) {
            QTreeWidgetItem* row{};auto* tree=window.findChild<QTreeWidget*>("documentTree");
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==id&&(*i)->data(0,Qt::UserRole+3)=="part-container"){row=*i;break;}
            check(row,"Shaft thread Tree row missing");window.show_tree_item_properties(row);flush();
            auto* dialog=window.findChild<QDialog*>("shaftThreadDialog");check(dialog&&dialog->isVisible(),"Shaft thread Properties missing");
            check(!dialog->findChild<QPushButton*>("containerOriginSelectionButton"),"Shaft thread exposes an unused Origin button");
            check(dialog->findChild<QTableWidget*>("shaftThreadReferences")->rowCount()==4,"Shaft thread lost face-reference rows");
            auto* sizes=dialog->findChild<QComboBox*>("shaftThreadSize");
            check(sizes&&sizes->count()==5&&sizes->currentText()=="M10","9.8 mm shaft did not retain the five M10 pitches");
            for(int i=0;i<sizes->count();++i)check(sizes->itemText(i).startsWith("M10"),"Non-M10 designation offered");
            dialog->findChild<QDoubleSpinBox*>("shaftThreadLength")->setValue(20);flush();check(get().at("length_mm")==15,"Shaft thread preview committed early");
            dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            check(get().at("length_mm")==(commit?20:15),"Shaft thread OK/Cancel failed");
        }
        call("undo");check(get().at("length_mm")==15,"Shaft thread Undo failed");call("redo");
        check(get().at("length_mm")==20&&get().at("cylinder").at("owner")==shaft,"Shaft thread Redo lost parameters or face identity");call("save");
        std::string source_thread=id,sketch;
        const auto fixture=qEnvironmentVariable("ZIMA_VERIFY_SHAFT_THREAD_FILE");
        if(!fixture.isEmpty()) {
            const auto opened=call("open",{{"path",fixture.toStdString()}}).data;
            check(std::ranges::any_of(opened,[&](const commands::Json& item) {
                return item.value("active",false)&&std::filesystem::equivalent(
                    std::filesystem::u8path(item.at("path").get<std::string>()),std::filesystem::u8path(fixture.toStdString()));
            }),"Thread GUI verification did not activate its isolated fixture copy");
            const auto source=document::PartDocument::load(std::filesystem::u8path(fixture.toStdString()));
            const auto thread=std::ranges::find(source.history,document::FeatureKind::ShaftThread,&document::HistoryContainer::feature_kind);
            check(thread!=source.history.end()&&!source.sketches.empty(),"Thread reference fixture is incomplete");
            source_thread=thread->id;sketch=source.sketches.back().id;
            const auto* body=source.body_owner_for_object(sketch);check(body,"Thread Sketch Body missing");
            call("body.activate",{{"body",body->scope.id}});
            call("regenerate");
        } else sketch=call("sketch.create",{{"name","Thread end reference"},{"plane","XZ"}}).data.at("sketch").get<std::string>();
        std::optional<sketcher::Sketch> displaced_sketch;
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHAFT_THREAD_OFFSET_ONLY")) {
            check(fixture.isEmpty(),"Offset test must use its isolated generated document");
            call("sketch.set",{{"sketch",sketch},{"plane_offset_mm",100.0}});call("save");
            const auto saved=document::PartDocument::load(directory/(name+".prtz"));
            const auto found=std::ranges::find(saved.sketches,sketch,&sketcher::Sketch::id);
            check(found!=saved.sketches.end(),"Displaced reference Sketch is missing");displaced_sketch=*found;
        }
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* sketch_row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)
            if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch &&
                (*i)->data(0,Qt::UserRole+3).toString()=="part-sketch"){sketch_row=*i;break;}
        check(sketch_row,"Longitudinal thread reference Sketch missing");window.show_tree_item_properties(sketch_row);flush();
        auto* open=window.findChild<QPushButton*>("sketchOpenButton");
        if(!open)open=window.findChild<QPushButton*>("featureSketchButton");
        if(!open)open=window.findChild<QPushButton*>("primitiveOwnSketchButton");
        const auto* finish=window.findChild<QAction*>("finishSketchAction");
        if(!finish||!finish->isEnabled()) {
            check(open,"Sketch editor button missing");open->click();flush();
        }
        QEventLoop alignment;QTimer::singleShot(950,&alignment,&QEventLoop::quit);alignment.exec();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_CONSTRUCTION_ONLY")) {
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Construction reference View missing");
            view->fit_all();flush();
            const auto source=document::PartDocument::load(std::filesystem::u8path(fixture.toStdString()));
            const auto profile=std::ranges::find(source.sketches,sketch,&sketcher::Sketch::id);check(profile!=source.sketches.end(),"Construction fixture Sketch missing");
            const auto axis=std::ranges::find_if(profile->segments,[](const auto& line){return line.construction&&line.centerline;});
            check(axis!=profile->segments.end(),"Construction fixture has no native axis");
            const auto wanted=[&](const auto& c){return c.kind==viewer::CandidateKind::SketchSegment&&c.owner_id==sketch&&c.semantic_key=="segment:"+axis->id;};
            const auto pick_axis=[&](bool cycle) {
                std::optional<QPointF> hit;
                for(int y=20;y<view->height()-20&&!hit;y+=3)for(int x=20;x<view->width()-20&&!hit;x+=3) {
                    const auto candidates=view->selection_candidates_at(QPointF(x,y));
                    if(std::ranges::any_of(candidates,wanted)&&(cycle||wanted(candidates.front())))hit=QPointF(x,y);
                }
                check(hit.has_value(),"Native construction axis is not pickable");
                const auto mouse=[&](QEvent::Type type,Qt::MouseButton button){
                    QMouseEvent event(type,*hit,view->mapToGlobal(hit->toPoint()),button,type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);flush();
                };
                mouse(QEvent::MouseMove,Qt::NoButton);
                const auto count=view->selection_candidates_at(*hit).size();
                for(std::size_t i=0;cycle&&i<count&&(!view->offered_candidate()||!wanted(*view->offered_candidate()));++i) {
                    mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);
                }
                check(view->offered_candidate()&&wanted(*view->offered_candidate()),"Construction axis hover/cycling does not match picking");
                mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
                check(view->confirmed_candidate()&&wanted(*view->confirmed_candidate()),"Construction axis LMB selection failed");
                view->clear_selection();flush();
            };
            pick_axis(true);
            const auto edge=std::ranges::find_if(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==sketch&&e.reference.semantic_key=="segment:"+axis->id;});
            check(edge!=view->mesh().edges.end(),"Construction display edge missing");view->fit_points(edge->points);flush();
            pick_axis(false);
            std::cout<<"Actual last-revolution construction axis: RMB overlap cycling, zoomed hover and LMB selection passed\n";return 0;
        }
        auto* external=window.findChild<QAction*>("sketchExternalReferenceAction");check(external&&external->isEnabled(),"Thread external reference command unavailable");external->trigger();flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Thread reference View missing");view->fit_all();flush();
        const auto pick_reference=[&](viewer::CandidateKind kind,const std::string& key) {
        auto* filter=window.findChild<QComboBox*>("selectionFilterCombo");check(filter,"Reference selection filter missing");
        filter->setCurrentIndex(kind==viewer::CandidateKind::Face?1:5);flush();
        const auto wanted=[&](const auto& candidate){return candidate.kind==kind&&candidate.owner_id==source_thread&&candidate.semantic_key==key;};
        std::optional<QPointF> hit;
        for(int y=20;y<view->height()-20&&!hit;y+=4)for(int x=20;x<view->width()-20&&!hit;x+=4) {
            const auto candidates=view->selection_candidates_at(QPointF(x,y));
            if(std::ranges::any_of(candidates,wanted))hit=QPointF(x,y);
        }
        if(!hit) {
            std::cerr<<"Missing outline key="<<key<<" original edges="<<view->mesh().original_references.edges.size()<<'\n';
            for(const auto& edge:view->mesh().original_references.edges)if(sketcher::is_face_curve_key(edge.reference.semantic_key))std::cerr<<"Offered outline "<<edge.reference.owner_id<<" "<<edge.reference.semantic_key<<'\n';
            for(const auto& face:view->mesh().original_references.triangle_references)if(face.owner_id==source_thread&&face.semantic_key=="thread:surface:root") {
                std::cerr<<"Root face analytical="<<bool(face.surface)<<" kind="<<(face.surface?int(face.surface->kind):-1)<<" axial="<<(face.surface?face.surface->axial_min:0)<<","<<(face.surface?face.surface->axial_max:0)<<'\n';break;
            }
        }
        check(hit.has_value(),"Thread surface/rim is unavailable for GUI external references");
        const auto offered=view->selection_candidates_at(*hit);
        check(std::ranges::count_if(offered,wanted)==1,"One reference rim was offered more than once");
        check(std::ranges::none_of(offered,[&](const auto& c) {
            return kind==viewer::CandidateKind::Face?c.kind==viewer::CandidateKind::Edge:c.kind==viewer::CandidateKind::Face;
        }),"Reference selection ignored the face/curve filter");
        const auto mouse=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons){
            QMouseEvent event(type,*hit,view->mapToGlobal(hit->toPoint()),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        const auto count=view->selection_candidates_at(*hit).size();
        for(std::size_t i=0;i<count&&(!view->offered_candidate()||!wanted(*view->offered_candidate()));++i) {
            mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        }
        check(view->offered_candidate()&&wanted(*view->offered_candidate()),"Thread surface/rim cannot be offered with RMB cycling");
        mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        };
        pick_reference(viewer::CandidateKind::Edge,sketcher::face_curve_key("thread:surface:root",-1));
        pick_reference(viewer::CandidateKind::Edge,sketcher::face_curve_key("thread:surface:root",1));
        check(std::ranges::any_of(view->mesh().edges,[&](const auto& edge){return edge.reference.owner_id==sketch&&edge.reference.semantic_key.starts_with("external_");}),"Thread face click failed to create its longitudinal external reference");
        if(displaced_sketch) {
            bool checked=false;
            for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==sketch&&edge.reference.semantic_key.starts_with("external_face:")) {
                for(const auto& p:edge.points) {
                    const auto local=displaced_sketch->local_point(p);
                    const auto projected=displaced_sketch->world_point(local[0],local[1]);
                    check(std::hypot(p.x-projected.x,p.y-projected.y,p.z-projected.z)<1e-7,
                        "GUI face reference remained on the source instead of the displaced Sketch plane");
                }
                checked=true;
            }
            check(checked,"Displaced face reference has no projected boundary");
        }
        // The root rim is behind the shaft wall. Reference entry only offers
        // visible edges, so expose hidden edges before picking this exact rim.
        view->set_display_mode(viewer::DisplayMode::HiddenEdges);flush();
        pick_reference(viewer::CandidateKind::Edge,"thread:boundary:root:end");
        check(std::ranges::any_of(view->mesh().edges,[&](const auto& edge){return edge.reference.owner_id==sketch&&edge.reference.semantic_key.starts_with("external_edge:");}),"Thread end-rim click failed to create its exact external reference");
        window.findChild<QComboBox*>("selectionFilterCombo")->setCurrentIndex(0);flush();
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        auto* properties=window.findChild<QPushButton*>("sketchOpenButton");
        if(!properties)properties=window.findChild<QPushButton*>("featureSketchButton");
        if(!properties)properties=window.findChild<QPushButton*>("primitiveOwnSketchButton");
        check(properties,"Sketch Properties did not resume");
        auto* dialog=properties->window();auto* actions=dialog->findChild<QDialogButtonBox*>();check(actions,"Sketch Properties actions missing");actions->button(QDialogButtonBox::Cancel)->click();flush();
        std::cout<<"Shaft thread GUI: reference rows, OK/Cancel, Undo/Redo, cylinder identity and both individual root outlines/end-rim external-reference picking passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
#include "template_console_ui_verification.inc"
int verify_command_console(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_PARAMETERS_ONLY"))return verify_component_parameters_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_MODELED_THREAD_ONLY"))return verify_modeled_thread_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_ORIGIN_ONLY"))return verify_import_origin_ui(application,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CONSOLE_TEMPLATES_ONLY"))return verify_template_console_ui(application,window,directory,"template-focused");
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHEET_TRANSFORM_ONLY"))return verify_sheet_transform_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_CHECK_ONLY"))return verify_sketch_check_ui(application,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_TOOLBAR_ONLY"))return verify_sketch_toolbar_ui(application,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CONTROLLERS_ONLY"))return verify_controller_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_EXIT_ONLY"))return verify_sketch_exit_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_REFERENCE_RETIREMENT_ONLY"))return verify_sketch_reference_retirement_ui(application,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BROKEN_REFERENCE_ONLY"))return verify_broken_reference_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PARTIAL_GENERATOR_SOURCE"))return verify_partial_generator_ui(application,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PREVIEW_WIRE"))return verify_assembly_preview_wire_ui(application,window);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CYLINDRICAL_UP_TO_ONLY"))return verify_cylindrical_up_to_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ORDERED_UP_TO_ONLY"))return verify_ordered_up_to_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_LOCKING_HOLE_ONLY"))return verify_locking_hole_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHAFT_THREAD_DIALOG_ONLY"))return verify_shaft_thread_dialog(window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BOLT_SKETCH_ONLY"))return verify_bolt_sketch_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_HISTORY_CURSOR_ONLY")) {
        verify_assembly_history_cursor(application,window,directory);return 0;
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PART_HISTORY_CURSOR_ONLY")) {
        verify_part_history_cursor(application,window,directory);return 0;
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_SELECTION_ONLY")) {
        verify_feature_selection(application,window,directory);return 0;
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_SIDE_REVERSAL_ONLY")) {
        verify_feature_side_reversal(application,window,directory);return 0;
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_MODELING_ONLY")) {
        try {verify_feature_modeling(application,window,directory);std::cout<<"Feature modeling and pending profile wire passed\n";return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLACEMENT_ORIGIN_PREVIEW_ONLY")) {
        try {verify_placed_origin_visibility(application,window,directory);verify_polar_datum_placement(application,window,directory);verify_single_planar_origin_projection(application,window,directory);verify_existing_feature_origin_replacement(application,window,directory);std::cout<<"Placement preview Origin projection/replacement, polar datum planes, persistence and OK/Cancel restoration passed\n";return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_TYPE_TRANSITION_ONLY")) {
        try {verify_feature_sketch_visibility(application,window,directory);std::cout<<"Feature type transitions, Sketcher round trip and Tree state passed\n";return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ROUTING_PORTS_ONLY"))return verify_routing_ports(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_FORM_ONLY"))return verify_corner_sheet_form_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHEET_FORM_ONLY"))return verify_sheet_form_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TWIST_AXES_ONLY")) {
        try {verify_twist_centroid_endpoints(application,window,directory);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_AXES_ONLY")) {
        try {verify_feature_profile_axes(application,directory);std::cout<<"Feature profile/origin/centroid axes: five languages, Tree, View selection and native reopening passed\n";return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_MISSING_PROFILE_SCENE_ONLY"))
        return verify_missing_profile_scene(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HISTORY_DELETION_ONLY"))return verify_history_deletion(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SURFACE_PLACEMENT_ONLY")) {
        try {verify_feature_surface_placement(application,window,directory);std::cout<<"Feature surface placement and shortcuts passed\n";return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_PROTOTYPE_ONLY")) return verify_feature_prototype(application,window,directory);
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_ROLES_ONLY")) return verify_sketch_roles(application,window,directory);
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_AXIS_UP_TO_ONLY")) return verify_axis_up_to(application,window,directory);
    if(const auto output=qEnvironmentVariable("ZIMA_EXPORT_WINDOWS_ICON");!output.isEmpty()) {
        const auto icon=system_application_icon();
        for(int size:{16,24,32,48,64,128,256}) {
            const auto pixels=icon.pixmap(size,size).toImage();int low=size,high=-1;
            for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x)if(pixels.pixelColor(x,y).alpha()>128){low=std::min(low,y);high=std::max(high,y);}
            if(high-low+1<size*.75||!pixels.save(output+QStringLiteral("-%1.png").arg(size)))return 1;
        }
        std::cout<<"Taller Windows icon: seven native sizes exported and height verified\n";return 0;
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLACEMENT_ORIGIN_DRAG_ONLY"))return verify_placement_origin_drag_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_CURVE_MODEL"))return verify_assembly_curves_ui(application,window);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHEET_CALIBRATION_ONLY"))return verify_sheet_calibration_ui(application,window);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_VECTOR_PROFILES_ONLY"))return verify_vector_profiles_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SPHERE_MATE_ONLY"))return verify_sphere_mate(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TANGENT_MATE_ONLY"))return verify_tangent_mate(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CREATE_COMPONENT_ONLY"))return verify_create_component(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CYLINDER_MATE_ONLY"))return verify_cylinder_mate(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SUBASSEMBLY_MATE_ONLY"))return verify_subassembly_mate(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PDF_PREVIEW_ONLY"))return verify_pdf_preview_ui(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_REFERENCE_FLOW"))return verify_component_reference_flow(application,window,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_AXIS_ENDS_ONLY"))return verify_feature_axis_ends(application,window,directory);
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_WORK_PLANE_ONLY")) return verify_work_plane_ui(application,window,directory);
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_ROTATION_HANDLE_ONLY")) return verify_rotation_handle_ui(application,window,directory);
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_RENDER_ONLY")) return verify_render_body(application,window,directory);
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_HOLES_ONLY")) return verify_holes_ui(application,window,directory);
    if (qEnvironmentVariableIsSet("ZIMA_VERIFY_EDGE_TREATMENT_ONLY")||
        qEnvironmentVariableIsSet("ZIMA_VERIFY_TREATMENT_CLI_ROUTES_ONLY")) return verify_edge_treatment_ui(application,window,directory);
    return verify_general_command_console(application,window,directory);
}

#include "direct_import_ui_verification.inc"

static int verify_general_command_console(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    const auto check=[](bool condition,const char* message){if(!condition)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const QString& command){
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CONSOLE_TRACE"))std::cerr<<"GUI command: "<<command.toStdString()<<std::endl;
        auto result=window.execute_console_command(command);if(!result.ok)throw std::runtime_error(command.toStdString()+": "+result.code+": "+result.message);return result;
    };
    try {
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DIRECT_IMPORT_ROUTING"))
            return verify_direct_import_routing(application,window,directory,run,flush);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FACTORY_TREE_NAMES")) {
            window.showMaximized();flush();QTemporaryDir temporary;
            check(temporary.isValid(),"Cannot isolate factory Tree verification");
            const auto source=qEnvironmentVariable("ZIMA_VERIFY_FACTORY_TREE_NAMES");
            const auto copy=temporary.filePath("factory-tree.prtz");
            check(QFile::copy(source,copy),"Cannot copy factory Tree fixture");
            for(const auto* language:{"cs","en","de","fr","ru"}) {
                QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",language);
                config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));config.sync();
                const auto settings=ApplicationSettings::load(temporary.path());
                apply_application_translations(application,settings);
                AssemblyWorkspaceWindow localized_window(QString::fromStdWString(directory.wstring()),temporary.path());
                localized_window.showMaximized();
                check(localized_window.open_document_path(copy),"Cannot open factory Tree fixture");flush();
                auto* tree=localized_window.findChild<QTreeWidget*>("documentTree");check(tree,"Factory Tree is missing");
                tree->expandAll();flush();
                const auto query=localized_window.execute_console_command("tree");
                check(query.ok,"Factory Tree native query failed");const auto native=query.data;
                check(!native.at("truncated").get<bool>(),"Factory Tree oracle is truncated");
                std::size_t verified{};
                for(const auto& item:native.at("items")) {
                    const auto kind=item.at("type").get<std::string>();
                    if(kind!="body"&&kind!="history-container"&&kind!="sketch"&&kind!="section")continue;
                    // Sections are flat rows in the GUI. Their internal Sketch
                    // remains part of the native name/persistence audit only.
                    if(kind=="sketch"&&std::ranges::any_of(native.at("items"),[&](const auto& parent) {
                        return parent.at("id")==item.at("parent_id")&&parent.at("type")=="section";
                    }))continue;
                    const auto id=QString::fromStdString(item.at("id").get<std::string>());
                    const auto label=QString::fromStdString(item.at("label").get<std::string>());
                    bool found=false;
                    for(QTreeWidgetItemIterator it(tree);*it;++it)
                        if((*it)->data(0,Qt::UserRole).toString()==id&&(*it)->text(0)==label){found=true;break;}
                    if(!found) {
                        std::cerr<<"Factory Tree mismatch kind="<<kind<<" id="<<id.toStdString()<<" expected="<<label.toStdString()<<std::endl;
                        for(QTreeWidgetItemIterator it(tree);*it;++it)
                            if((*it)->data(0,Qt::UserRole).toString()==id)
                                std::cerr<<"Actual Tree label="<<(*it)->text(0).toStdString()<<" role="<<(*it)->data(0,Qt::UserRole+3).toString().toStdString()<<std::endl;
                    }
                    check(found,"Visible factory Tree changed an authored English name");++verified;
                }
                check(verified>=5,"Factory Tree fixture did not cover owned features and Sketches");
                localized_window.grab().save(QString::fromStdString((directory/(std::string("factory-tree-")+language+".png")).string()));
                std::cout<<"Factory Tree "<<language<<" native/visible authored names="<<verified<<std::endl;
                check(localized_window.execute_console_command("close").ok,"Factory Tree fixture did not close");flush();
            }
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IGES_EXPORT_ONLY")) {
            window.showMaximized();flush();run("new part iges-ui-verification");
            check(test::gui_rectangular_profile(window,10,20,30).ok,"IGES stock creation failed");flush();
            auto* action=window.findChild<QAction*>("exportDocumentAction");check(action&&action->isEnabled(),"IGES export menu unavailable");
            const auto target=std::filesystem::absolute(directory/"iges-ui-verification.iges");
            std::filesystem::remove(target);bool chosen=false,timed_out=false;
            QTimer chooser;chooser.setInterval(50);
            QObject::connect(&chooser,&QTimer::timeout,[&]{
                if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                    if(!chosen){dialog->setDirectory(QString::fromStdString(document::path_to_utf8(target.parent_path())));dialog->selectNameFilter("IGES (*.igs *.iges)");chosen=true;return;}
                    if(auto* filename=dialog->findChild<QLineEdit*>("fileNameEdit"))filename->setText(QString::fromStdString(document::path_to_utf8(target)));
                    QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);
                }else if(auto* message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){std::cerr<<message->text().toStdString()<<'\n';message->accept();}
            });
            QTimer timeout;timeout.setSingleShot(true);
            QObject::connect(&timeout,&QTimer::timeout,[&]{timed_out=true;if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});
            chooser.start();timeout.start(10000);action->trigger();chooser.stop();timeout.stop();flush();
            check(chosen&&!timed_out&&std::filesystem::is_regular_file(target),"IGES menu did not publish its file");
            kernel::OcctKernel engine;const auto imported=engine.import_iges(document::path_to_utf8(target),"iges-ui",.1);
            check(imported.calculation_errors.empty()&&std::abs(imported.volume-6000.)<1e-6,"IGES menu changed geometry");
            std::cout<<"IGES menu filter, file publication and exact solid roundtrip passed\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FORM_LIBRARY_PATH_ONLY")) {
            window.showMaximized();flush();QTemporaryDir temporary;
            check(temporary.isValid(),"Cannot isolate FORM library settings");
            const auto library=QDir::current().absoluteFilePath("config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM");
            for(const auto* language:{"cs","en","de","fr","ru"}) {
                QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",language);
                config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
                config.setValue("Paths/Forms",library);config.sync();
                const auto initial=ApplicationSettings::load(temporary.path());
                check(initial.resolved_paths.value("Forms")==library,"FORM library path did not resolve");
                apply_application_translations(application,initial);flush();
                for(const bool commit:{false,true}) {
                    auto* dialog=new GlobalSettingsDialog(initial,&window);dialog->show();flush();
                    auto* field=dialog->findChild<QLineEdit*>("globalPathForms");
                    auto* sheet_page=dialog->findChild<QWidget*>("globalSheetSettings");
                    auto* sections=dialog->findChild<QTabWidget*>("globalSettingsSections");
                    check(field&&sheet_page&&sections,"Global settings FORM path field missing");
                    sections->setCurrentWidget(sheet_page);flush();
                    check(field->isVisible(),"Global settings FORM path field missing");
                    check(sheet_page&&sheet_page->isAncestorOf(field),
                        "Global settings FORM path is not on the Sheet Metal tab");
                    const auto labels=dialog->findChildren<QLabel*>();
                    check(std::ranges::any_of(labels,[&](auto* label){return label->text()==initial.translations.value("global.path.forms");}),"Global FORM path label is not localized");
                    field->setText("custom-forms");
                    dialog->buttons()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                    const auto saved=ApplicationSettings::load(temporary.path());
                    check(saved.resolved_paths.value("Forms")== (commit?temporary.filePath("custom-forms"):library),"Global FORM path OK/Cancel changed the wrong settings");
                    check(QDir::cleanPath(saved.resolved_paths.value("Symbols"))==QDir::cleanPath(initial.resolved_paths.value("Symbols")),"FORM path edit changed the symbol library");
                }
            }
            std::cout<<"FORM library settings: five languages, native shared dialog and OK/Cancel passed\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_RETAINED_FEATURE_ONLY")) {
            window.showMaximized();flush();
            const auto fixture_name="retained-feature-ui-"+QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
            run(QString::fromStdString("new part "+fixture_name));
            check(test::gui_rectangular_profile(window,10,10,10).ok,"Retained feature stock creation failed");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
            auto* action=window.findChild<QAction*>("filletAction");
            check(tree&&view&&action&&action->isEnabled(),"Retained feature GUI context unavailable");
            const auto input=view->mesh();
            const auto edge=std::ranges::find_if(input.edges,[](const auto& edge){return !edge.parameter_seam&&edge.edge_treatment_side_references.size()==2;});
            check(edge!=input.edges.end(),"Retained feature GUI input edge missing");
            const auto editor=[&]() -> PrimitivePropertiesDialog* {
                for(auto* dialog:window.findChildren<QDialog*>())
                    if(auto* properties=dynamic_cast<PrimitivePropertiesDialog*>(dialog);properties&&properties->isVisible()&&properties->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary"))return properties;
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())
                    std::cerr<<"Visible editor: "<<dialog->objectName().toStdString()<<'\n';
                throw std::runtime_error("Retained feature Properties missing");
            };
            const auto path=directory/(fixture_name+".prtz");
            const auto native=[&]() {run("save");std::vector<kernel::BodyResult> cache;auto doc=zima::test::load_part_with_properties(path,&cache);return std::pair{std::move(doc),std::move(cache)};};
            for(const bool commit:{false,true}) {
                std::cout<<"Failed creation "<<(commit?"OK":"Cancel")<<std::endl;
                action->trigger();flush();auto* dialog=editor();
                dialog->set_edge_groups({{edge->reference}});
                dialog->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary")->setValue(100);flush();
                const auto id=dialog->pending_value().id;
                dialog->buttons()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                auto [saved,cache]=native();
                if(!commit){check(!saved.find_container(id),"Failed creation Cancel retained its definition");continue;}
                check(saved.find_container(id)&&saved.find_container(id)->edge_treatment.primary_size==100&&cache.back().calculation_errors.contains(id),"Failed OK lost definition, parameters or diagnostics");
                check(std::abs(cache.back().volume-1000)<1e-8,"Failed OK replaced preceding valid geometry");
                const auto row=[&]() -> QTreeWidgetItem* {
                    for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==id&&(*i)->data(0,Qt::UserRole+3)=="part-container")return *i;
                    throw std::runtime_error("Failed feature Tree row missing");
                };
                check(row()->foreground(0).color()==QColor(210,75,65)&&row()->text(0).contains(QObject::tr(" [nevypočítáno]")),"Failed feature did not show its red localized state");
                const auto revision=run("documents").data;
                std::cout<<"Open retained feature Properties"<<std::endl;
                window.show_tree_item_properties(row());flush();dialog=editor();
                check(dialog->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary")->value()==100,"Failed Properties lost radius");
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                const auto unchanged_revision=run("documents").data;
                if(unchanged_revision!=revision)std::cerr<<"Before unchanged OK: "<<revision.dump()<<"\nAfter unchanged OK: "<<unchanged_revision.dump()<<'\n';
                check(unchanged_revision==revision,"Unchanged failed OK created a transaction");
                for(const bool repair:{false,true}) {
                    window.show_tree_item_properties(row());flush();dialog=editor();
                    dialog->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary")->setValue(1);flush();
                    dialog->buttons()->button(repair?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                    auto [state,bodies]=native();
                    check(state.find_container(id)->edge_treatment.primary_size==(repair?1:100)&&bodies.back().calculation_errors.contains(id)!=repair,"Failed feature repair OK/Cancel lost state");
                }
                run("undo");auto [failed,before]=native();check(before.back().calculation_errors.contains(id)&&failed.find_container(id)->edge_treatment.primary_size==100,"Repair Undo lost failed definition");
                run("redo");auto [repaired,after]=native();check(after.back().calculation_errors.empty()&&after.back().volume<1000,"Repair Redo lost geometry");
                const auto working_revision=run("documents").data;
                window.show_tree_item_properties(row());flush();dialog=editor();
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(run("documents").data==working_revision,"Unchanged working treatment OK created a transaction");
            }
            const auto sweep_name=fixture_name+"-sweep";
            run(QString::fromStdString("new part "+sweep_name));flush();
            window.findChild<QAction*>("sweep2dAction")->trigger();flush();
            auto* sweep=dynamic_cast<Sweep2DDialog*>(window.findChild<QDialog*>("sweep2dDialog"));
            check(sweep,"Failed Sweep Properties missing");
            auto guide=sketcher::Sketch::from_serialized(sweep->pending.sweep2d.path_sketch);
            static_cast<void>(guide.add_segment(0,0,0,20));sweep->set_sketch(0,guide);
            const auto sweep_id=sweep->pending.id;
            sweep->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            run("save");
            const auto sweep_path=directory/(sweep_name+".prtz");
            std::vector<kernel::BodyResult> failed_cache;
            const auto failed_sweep=zima::test::load_part_with_properties(sweep_path,&failed_cache);
            check(failed_sweep.find_container(sweep_id) && failed_cache.back().calculation_errors.contains(sweep_id),
                "Save lost the red unfinished Sweep");
            const auto sweep_row=[&]() -> QTreeWidgetItem* {
                for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sweep_id&&
                    (*i)->data(0,Qt::UserRole+3)=="part-container")return *i;
                throw std::runtime_error("Failed Sweep Tree row missing");
            };
            check(sweep_row()->foreground(0).color()==QColor(210,75,65),"Failed Sweep is not red");
            window.show_tree_item_properties(sweep_row());flush();
            sweep=dynamic_cast<Sweep2DDialog*>(window.findChild<QDialog*>("sweep2dDialog"));
            auto profile=sketcher::Sketch::from_serialized(sweep->pending.sweep2d.sketch_data(1));
            static_cast<void>(profile.add_circle(0,0,1));sweep->set_sketch(1,profile);
            sweep->buttons()->button(QDialogButtonBox::Ok)->click();flush();run("save");
            std::vector<kernel::BodyResult> repaired_cache;
            static_cast<void>(zima::test::load_part_with_properties(sweep_path,&repaired_cache));
            check(repaired_cache.back().calculation_errors.empty() && repaired_cache.back().volume>60,
                "Saved red Sweep could not be repaired");
            run("undo");run("save");failed_cache.clear();
            static_cast<void>(zima::test::load_part_with_properties(sweep_path,&failed_cache));
            check(failed_cache.back().calculation_errors.contains(sweep_id),"Sweep repair Undo lost the saved error state");
            run("redo");run("save");repaired_cache.clear();
            static_cast<void>(zima::test::load_part_with_properties(sweep_path,&repaired_cache));
            check(repaired_cache.back().calculation_errors.empty(),"Sweep repair Redo lost calculated geometry");
            std::cout<<"Retained feature GUI: creation OK/Cancel, red Tree, Properties, repair, native persistence and Undo/Redo passed\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DESKTOP_SETTINGS")) {
            window.showMaximized();flush();
            auto* action=window.findChild<QAction*>("globalSettingsAction");
            check(action,"Settings action missing");action->trigger();flush();
            auto* dialog=window.findChild<QDialog*>("globalSettingsDialog");
            auto* page=dialog?dialog->findChild<QWidget*>("desktopIntegrationPage"):nullptr;
            auto* tabs=dialog?dialog->findChild<QTabWidget*>():nullptr;
            check(page&&tabs&&dialog->windowFlags().testFlag(Qt::SubWindow),"Desktop Settings page missing");
            tabs->setCurrentWidget(page);flush();
            auto* choice=page->findChild<QComboBox*>("desktopIntegrationAction");
            check(choice&&choice->count()==3,"Desktop registration actions missing");
            choice->setCurrentIndex(1);
            window.grab().save(QString::fromStdString((directory/"desktop-settings.png").string()));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(!window.findChild<QDialog*>("globalSettingsDialog"),"Cancel did not close Settings");
            std::cout<<"Desktop integration Settings and Cancel passed\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PENDING_CURVE_POINT_ONLY")) {
            window.showMaximized();flush();
            const auto prior_oracle=qgetenv("ZIMA_VERIFY_CURVE_DRAFT_ORACLE");
            qputenv("ZIMA_VERIFY_CURVE_DRAFT_ORACLE","1");
            const auto restore_oracle=qScopeGuard([&] {
                if(prior_oracle.isNull())qunsetenv("ZIMA_VERIFY_CURVE_DRAFT_ORACLE");
                else qputenv("ZIMA_VERIFY_CURVE_DRAFT_ORACLE",prior_oracle);
            });
            for(const bool upstream:{false,true})for(const char* kind:{"part","assembly"}) {
                run(QString("new %1 pending-curve-%2").arg(kind,QUuid::createUuid().toString(QUuid::Id128)));flush();
                std::string source_point;
                if(upstream) {
                    const auto created=run(QString::fromStdString(commands::Json{{"command","construction.create"},
                        {"arguments",{{"kind","point"},{"name","Upstream curve support"},
                            {"values",{{"x",3.},{"y",4.},{"z",0.}}}}}}.dump())).data;
                    source_point=created.at("entity").get<std::string>();flush();
                }
                const auto before=run("construction.list").data;
                auto* action=window.findChild<QAction*>("curve3DAction");
                check(action&&action->isEnabled(),"Curve creation unavailable");action->trigger();flush();
                const auto editor=[&]() -> ConstructionPropertiesDialog* {
                    for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                        if(auto* typed=dynamic_cast<ConstructionPropertiesDialog*>(candidate))return typed;
                    return nullptr;
                };
                auto* curve=editor();check(curve,"Curve editor missing");
                const QPointer<ConstructionPropertiesDialog> curve_guard=curve;
                const auto close_draft=qScopeGuard([&] {
                    if(!curve_guard)return;
                    if(auto* child=editor();child&&child!=curve_guard){child->reject();flush();}
                    if(curve_guard){curve_guard->reject();flush();}
                });
                auto first=document::create_owned_point(curve->pending_value().id);first.origin={10,0,0};
                curve->set_curve_point(std::nullopt,first);flush();
                const auto curve_id=curve->pending_value().entity_id;
                auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
                const auto route_edges=[&] {
                    const auto owned=[&](const auto& edge){return edge.reference.owner_id==curve_id;};
                    return std::ranges::count_if(view->mesh().edges,owned)+
                        std::ranges::count_if(view->transient_context_mesh().edges,owned);
                };
                curve->findChild<QTableWidget*>("curve3DPoints")->cellClicked(1,0);flush();
                auto* point=editor();check(point&&point!=curve,"New point editor missing");
                check(route_edges()==0,"New point connected before its first reference");
                view->set_camera_frame({10,0,100},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,100,45);flush();
                const auto preceding=view->selection_candidates_at(QPointF(view->rect().center()));
                const auto first_point=std::ranges::find_if(preceding,[&](const auto& candidate) {
                    return candidate.kind==viewer::CandidateKind::Vertex&&candidate.owner_id==first.container_origin.id&&
                        candidate.semantic_key=="point"&&candidate.instance_path.empty();
                });
                if(first_point==preceding.end()) {
                    std::cerr<<"Private Curve View probe: "<<kind<<" upstream="<<upstream
                        <<" expected="<<first.container_origin.id<<" candidates="<<preceding.size()<<'\n';
                    for(const auto& candidate:preceding)std::cerr<<static_cast<int>(candidate.kind)<<' '
                        <<candidate.owner_id<<' '<<candidate.semantic_key<<' '<<candidate.instance_path<<'\n';
                }
                check(first_point!=preceding.end(),"Previously authored private Curve point is unavailable in View reference picking");
                const auto exact_first=view->candidate_point(*first_point);
                check(exact_first&&exact_first->position==kernel::Vec3{10,0,0},"Private Curve point picking lost exact coordinates");
                const auto picked=*first_point;
                const QPointF pixel(view->rect().center());
                const auto click_point=[&](Qt::MouseButton button) {
                    for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent event(type,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),button,
                            type==QEvent::MouseButtonRelease?Qt::NoButton:button,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);flush();
                    }
                };
                QMouseEvent hover(QEvent::MouseMove,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&hover);flush();
                for(std::size_t i=0;i<preceding.size()&&view->hovered_candidate()!=picked;++i)click_point(Qt::RightButton);
                check(view->hovered_candidate()==picked,"Private Curve point is unavailable to the actual mouse cycle");
                click_point(Qt::LeftButton);
                check(std::ranges::any_of(point->pending_value().references,[&](const auto& reference) {
                    return reference.owner_id==first.container_origin.id&&reference.semantic_key=="point"&&reference.instance_path.empty();
                }),"View confirmation lost the private Curve Point reference");
                point->reject();flush();
                check(curve->pending_value().curve_points.size()==1,"Private Point reference Cancel inserted a child");
                curve->findChild<QTableWidget*>("curve3DPoints")->cellClicked(1,0);flush();
                point=editor();check(point&&point!=curve,"Fresh Point editor missing after reference Cancel");
                std::string origin;
                for(QTreeWidgetItemIterator it(window.findChild<QTreeWidget*>("documentTree"));*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="document-origin") {origin=(*it)->data(0,Qt::UserRole).toString().toStdString();break;}
                check(!origin.empty(),"Origin reference missing");
                check(point->set_reference(0,{{},upstream?source_point:origin,upstream?"point":"origin:point"},"Support"),"Point reference rejected");flush();
                check(route_edges()>0,"Point did not connect after its first reference");
                auto* references=point->findChild<QTableWidget*>("constructionReferenceTable");
                auto* clear=references->cellWidget(0,0)->findChild<QPushButton*>();
                check(clear,"Reference clear control missing");clear->click();flush();
                check(route_edges()==0,"Cleared draft point still connects the curve");
                point->reject();flush();check(curve->pending_value().curve_points.size()==1,"Cancel inserted the pending point");
                auto second=document::create_owned_point(curve->pending_value().id);second.origin={20,0,0};
                curve->set_curve_point(std::nullopt,second);flush();
                curve->findChild<QTableWidget*>("curve3DPoints")->cellClicked(1,0);flush();
                point=editor();check(point&&point!=curve&&route_edges()>0,"Existing numeric point disappeared during editing");
                point->reject();flush();
                if(std::string_view(kind)=="assembly") {
                    // A cached child prefix belongs to one exact parent frame.
                    // Changing translation/rotation must take the full native
                    // conversion before subsequent same-frame child reuse.
                    for(const auto* field_name:{"constructionX","constructionRotationZ"}) {
                        auto* field=curve->findChild<QDoubleSpinBox*>(field_name);
                        check(field&&field->isEnabled(),"Curve parent frame is not editable");
                        field->setValue(field->value()+17.);flush();
                        for(int repeat=0;repeat<2;++repeat) {
                            curve->findChild<QTableWidget*>("curve3DPoints")->cellClicked(1,0);flush();
                            point=editor();check(point&&point!=curve,"Point frame reentry failed");
                            point->reject();flush();
                        }
                    }
                    // A replaced base publication invalidates the retained
                    // source even when this test publishes equivalent geometry.
                    view->set_mesh(view->mesh(),false);flush();
                    curve->findChild<QTableWidget*>("curve3DPoints")->cellClicked(1,0);flush();
                    point=editor();check(point&&point!=curve&&route_edges()>0,"Point source invalidation lost geometry");
                    point->reject();flush();
                }
                curve->reject();flush();
                check(run("construction.list").data==before,"Curve Cancel changed the document or upstream support");
                check(!view->property("curveDraftOracleFailure").toBool(),"Private Point oracle reported a caught preview failure");
                if(std::string_view(kind)=="assembly")
                    check(view->property("curveDraftOracleComparisonCount").toULongLong()>0,"Private Point oracle was not exercised");
            }
            std::cout<<"Pending Curve point preview passed in Part and Assembly\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_SELECTION")) {
            window.showMaximized();flush();
            check(window.open_document_path(qEnvironmentVariable("ZIMA_VERIFY_CURVE_SELECTION")),
                "Curve selection document did not open");flush();
            auto* view=dynamic_cast<zima::viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            check(view&&tree,"Curve selection UI missing");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_POINT_SWEEP_CONTEXT")) {
                const auto source=document::PartDocument::load(std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_CURVE_SELECTION").toStdString()));
                const auto point=std::ranges::find_if(source.history,[](const auto& c){return c.feature_kind==document::FeatureKind::Feature&&c.feature.type==document::FeatureType::Point;});
                check(point!=source.history.end(),"Sweep context fixture has no Point");
                check(!view->mesh().triangles.empty(),"Sweep context fixture has no visible solid");
                const auto tree_row=[&](const std::string& id,const char* role)->QTreeWidgetItem* {
                    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)==role)return *it;
                    return nullptr;
                };
                const auto sweep=std::ranges::find_if(source.history,[](const auto& c){return c.feature_kind==document::FeatureKind::Sweep3D;});
                if(sweep!=source.history.end()) {
                    auto* row=tree_row(sweep->id,"part-container");check(row,"3D Sweep Tree row missing");
                    window.show_tree_item_properties(row);flush();
                    auto* trajectory=dynamic_cast<ConstructionPropertiesDialog*>(window.findChild<QWidget*>("constructionPropertiesDialog"));
                    if(!trajectory)for(auto* widget:window.findChildren<QWidget*>())if(auto* candidate=dynamic_cast<ConstructionPropertiesDialog*>(widget);candidate&&candidate->isVisible())trajectory=candidate;
                    check(trajectory,"3D Sweep Properties missing");
                    trajectory->findChild<QComboBox*>("trajectoryFeatureType")->setCurrentIndex(0);flush();
                    trajectory->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    row=tree_row(sweep->sweep3d.path.id,"part-construction");check(row,"Sweep conversion did not restore its Curve Tree row");
                    view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
                    QEventLoop curve_settle;QTimer::singleShot(950,&curve_settle,&QEventLoop::quit);curve_settle.exec();
                    std::optional<QPoint> curve_hit;
                    for(int y=10;y<view->height()-10&&!curve_hit;y+=3)for(int x=10;x<view->width()-10&&!curve_hit;x+=3) {
                        const auto offered=view->selection_candidates_at(QPointF(x,y));
                        if(!offered.empty()&&offered.front().owner_id==sweep->sweep3d.path.id)curve_hit=QPoint(x,y);
                    }
                    check(curve_hit.has_value(),"Converted Curve has no selectable View target");
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent event(type,QPointF(*curve_hit),QPointF(view->mapToGlobal(*curve_hit)),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);flush();
                    }
                    bool view_action=false;
                    QTimer::singleShot(0,&window,[&]{if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                        view_action=menu->findChild<QAction*>("curve3DSweepAction")!=nullptr;menu->close();
                    }});
                    QMouseEvent context(QEvent::MouseButtonPress,QPointF(*curve_hit),QPointF(view->mapToGlobal(*curve_hit)),Qt::RightButton,Qt::RightButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&context);flush();check(view_action,"3D Curve View context omitted 3D Sweep");
                    for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
                    tree->setCurrentItem(row);tree->scrollToItem(row);flush();bool offered=false;
                    QTimer::singleShot(0,&window,[&]{
                        auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                        auto* action=menu->findChild<QAction*>("curve3DSweepAction");
                        if(!action){menu->close();return;}offered=true;menu->setActiveAction(action);
                        QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
                    });
                    tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();
                    check(offered,"3D Curve context menu omitted 3D Sweep");trajectory=nullptr;
                    for(auto* widget:window.findChildren<QWidget*>())if(auto* candidate=dynamic_cast<ConstructionPropertiesDialog*>(widget);candidate&&candidate->isVisible())trajectory=candidate;
                    check(trajectory&&trajectory->sweep_mode(),"3D Sweep context action did not select Sweep mode");
                    // Create the profile row through the same station action
                    // as the user; an empty Curve owns no Sweep profiles yet.
                    trajectory->set_sweep_profile_edit_request_callback([](std::size_t){});
                    qobject_cast<QPushButton*>(trajectory->findChild<QTableWidget*>("sweep3DProfiles")->cellWidget(0,1))->click();flush();
                    trajectory->set_sweep_profile_sketch(0,sketcher::Sketch::from_serialized(sweep->sweep3d.profiles.front().sketch_serialized));
                    const auto converted_id=trajectory->pending_sweep_value().id;
                    trajectory->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!view->mesh().triangles.empty(),"Live Curve to Sweep conversion lost its solid");
                    const auto selection_state=run("documents").data;
                    view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
                    QEventLoop settle;QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();
                    std::optional<QPoint> hit;
                    for(int y=10;y<view->height()-10&&!hit;y+=3)for(int x=10;x<view->width()-10&&!hit;x+=3) {
                        const auto choices=view->selection_candidates_at(QPointF(x,y));
                        if(!choices.empty()&&choices.front().owner_id==converted_id)hit=QPoint(x,y);
                    }
                    check(hit.has_value(),"Converted Sweep has no selectable View geometry");
                    const auto mouse=[&](QEvent::Type type) {
                        QMouseEvent event(type,QPointF(*hit),QPointF(view->mapToGlobal(*hit)),Qt::LeftButton,
                            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);flush();
                    };
                    mouse(QEvent::MouseButtonPress);mouse(QEvent::MouseButtonRelease);
                    check(tree_row(converted_id,"part-container")->isSelected(),"Sweep View selection lost Tree synchronization");
                    check(std::ranges::none_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==converted_id;}),"Sweep single click exposed dimensions");
                    mouse(QEvent::MouseButtonDblClick);mouse(QEvent::MouseButtonRelease);
                    check(std::ranges::any_of(view->container_inspection_wire(),[](const auto& edge){return edge.reference.semantic_key.starts_with("curve:segment:");}),
                        "Selected 3D Sweep authored wire omitted its entire path");
                    check(run("documents").data==selection_state,"Sweep selection or inspection modified the document");
                }
                const auto before=run("documents").data;
                for(int repeat=0;repeat<3;++repeat) {
                    QTreeWidgetItem* row{};
                    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==point->id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
                    check(row,"Route Point Tree row missing");window.show_tree_item_properties(row);flush();
                    auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
                    check(dialog,"Route Point Properties missing");
                    check(!view->mesh().triangles.empty(),"Opening Point Properties hid the preceding Sweep solid");
                    dialog->reject();flush();
                    check(!view->mesh().triangles.empty()&&run("documents").data==before,"Point Properties Cancel changed the solid or document");
                }
                std::cout<<"Repeated route Point Properties retain the preceding Sweep solid and Cancel state\n";return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SWEEP_ROUTE_ENTRY")) {
                const auto source=document::PartDocument::load(std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_CURVE_SELECTION").toStdString()));
                const auto sweep=std::ranges::find_if(source.history,[](const auto& c){return c.feature_kind==document::FeatureKind::Sweep3D||c.feature_kind==document::FeatureKind::Sweep2D||c.feature_kind==document::FeatureKind::HelicalSweep;});
                check(sweep!=source.history.end(),"Route entry fixture has no Sweep");
                const bool planar=sweep->feature_kind==document::FeatureKind::Sweep2D;
                const auto path_sketch=planar?std::optional{sketcher::Sketch::from_serialized(sweep->sweep2d.path_sketch)}:std::nullopt;
                const auto owner=planar?path_sketch->id:sweep->feature_kind==document::FeatureKind::Sweep3D?sweep->sweep3d.path.entity_id:sweep->id;
                const auto route_key=planar?"placement-route:segment:"+path_sketch->segments.front().id:std::string("placement-route:3d");
                const auto before=run("documents").data;
                auto* action=window.findChild<QAction*>("featureShortcut0Action");check(action&&action->isEnabled(),"Point action unavailable");action->trigger();flush();
                auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));check(dialog,"Point dialog missing");
                dialog->findChild<QTableWidget*>("primitiveReferenceTable")->cellClicked(0,1);flush();
                view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
                QEventLoop camera;QTimer::singleShot(950,&camera,&QEventLoop::quit);camera.exec();
                std::optional<QPoint> pixel;std::size_t route_index{};
                for(int y=12;y<view->height()-12&&!pixel;y+=3)for(int x=12;x<view->width()-12&&!pixel;x+=3) {
                    const auto all=view->selection_candidates_at(QPointF(x,y));
                    for(std::size_t i=0;i<all.size();++i)if(all[i].owner_id==owner&&all[i].semantic_key==route_key) {
                        const auto axis_source=i?viewer::sweep_axis_route_source(all[i-1],view->mesh().original_references.edges):std::nullopt;
                        check(i>0&&((all[i-1].owner_id==owner&&kernel::is_placement_route_member(all[i-1].semantic_key))||axis_source),"Sweep whole route is not immediately after its segment");
                        if((planar||sweep->feature_kind==document::FeatureKind::Sweep3D)&&!axis_source)continue;
                        pixel=QPoint(x,y);route_index=i;break;
                    }
                }
                check(pixel.has_value(),"Sweep centerline does not offer its authored route to Point entry");
                const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
                    QMouseEvent event(type,QPointF(*pixel),QPointF(view->mapToGlobal(*pixel)),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
                };
                send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                for(std::size_t i=0;i<route_index;++i){send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);}
                check(view->hovered_candidate()&&view->hovered_candidate()->owner_id==owner&&view->hovered_candidate()->semantic_key==route_key,"RMB did not offer the authored Sweep route");
                send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
                check(!dialog->pending_value().placement.references.empty()&&dialog->pending_value().placement.references.front().owner_id==owner&&dialog->pending_value().placement.references.front().semantic_key==route_key,"Point entry replaced the retained route identity");
                dialog->reject();flush();check(run("documents").data==before,"Cancelled route entry changed the document");
                std::cout<<"Sweep Point entry: authored segment/whole-route order, actual hover/RMB/LMB, retained identity and Cancel passed\n";return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_POINT_DIMENSIONS")) {
                const auto file=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_CURVE_SELECTION").toStdString());
                const auto original=document::PartDocument::load(file);
                const auto curve=std::ranges::find(original.constructions,document::ConstructionKind::Curve3D,&document::ConstructionObject::kind);
                check(curve!=original.constructions.end()&&curve->curve_points.size()==3,"Curve dimension fixture is missing");
                const auto owner=curve->id,child=curve->curve_points.back().id;
                const auto events=[&](QWidget* widget,QPoint pixel,bool twice) {
                    const QPointF p(pixel),global(widget->mapToGlobal(pixel));
                    QMouseEvent move(QEvent::MouseMove,p,global,Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(widget,&move);
                    QMouseEvent press(twice?QEvent::MouseButtonDblClick:QEvent::MouseButtonPress,p,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(widget,&press);
                    QMouseEvent release(QEvent::MouseButtonRelease,p,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(widget,&release);flush();
                };
                tree->expandAll();flush();QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==owner){item=*it;break;}
                check(item,"Curve Tree row missing");tree->scrollToItem(item);flush();
                view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
                QEventLoop camera;QTimer::singleShot(950,&camera,&QEventLoop::quit);camera.exec();
                const auto before=run("documents").data;
                events(tree->viewport(),tree->visualItemRect(item).center(),false);
                check(std::ranges::none_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==child;}),"Single Curve click exposed its Point dimensions");
                events(tree->viewport(),tree->visualItemRect(item).center(),true);
                check(run("documents").data==before,"Curve inspection changed the document");
                const auto dimension=[&]() {
                    const auto& all=view->mesh().dimensions;
                    const auto d=std::ranges::find_if(all,[&](const auto& d){return d.reference.owner_id==child&&d.reference.semantic_key=="parameter:placement:reference_offset:2";});
                    check(d!=all.end(),"Curve double-click did not show owned Point placement offset");
                    viewer::ViewerCandidate c;c.kind=viewer::CandidateKind::Dimension;c.geometry_index=static_cast<std::size_t>(d-all.begin());c.owner_id=child;c.semantic_key=d->reference.semantic_key;return c;
                };
                for(double x:{170.,185.,160.}) {
                    const auto label=view->candidate_dimension_label_position(dimension());check(label.has_value(),"Curve Point dimension cannot be clicked");events(view,*label,true);
                    auto* edit=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(edit,"Curve Point double-click did not open the value editor");
                    edit->setText(QString::number(x-100.));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(edit,&enter);flush();
                    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                    const auto saved=document::PartDocument::load(file);const auto* point=saved.find_construction(child);
                    check(point&&std::abs(point->origin.x-x)<1e-7&&point->origin.y==0&&point->origin.z==36,"Curve Point edit moved the wrong coordinate");
                    check(saved.find_construction(owner)->curve_points[0]==curve->curve_points[0]&&saved.find_construction(owner)->curve_points[1]==curve->curve_points[1],"Curve Point edit changed another owned Point");
                    check(tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==owner,"Curve Point edit lost its owning Curve Tree selection");
                    const auto dependent=std::ranges::find_if(saved.history,[](const auto& c){return c.feature_kind==document::FeatureKind::Feature&&c.feature.type==document::FeatureType::Point;});
                    check(dependent!=saved.history.end()&&dependent->placement.reference_valid,"Curve edit lost the dependent route Point");
                    const double fraction=(dependent->placement.references[1].offset-100.)/std::hypot(x-100.,36.);
                    check(std::abs(dependent->placement.x-(100.+fraction*(x-100.)))<1e-6&&std::abs(dependent->placement.z-36.*fraction)<1e-6,"Dependent Point did not follow the edited Curve");
                    static_cast<void>(dimension());
                }
                window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                check(document::PartDocument::load(file).find_construction(child)->origin.x==185.,"Curve Point Undo failed");
                window.findChild<QAction*>("redoAction")->trigger();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                check(document::PartDocument::load(file).find_construction(child)->origin.x==160.,"Curve Point Redo failed");
                window.grab().save(QString::fromStdString((directory/"curve-point-dimensions.png").string()));
                std::cout<<"Curve Point dimensions: Tree single/double-click, three View value edits, retained parent inspection, native reopen and Undo/Redo passed\n";return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_POINT_STATION_ONLY")) {
                const auto file=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_CURVE_SELECTION").toStdString());
                const auto original=document::PartDocument::load(file);
                const auto found=std::ranges::find_if(original.history,[](const auto& feature){return feature.feature_kind==document::FeatureKind::Feature&&feature.feature.type==document::FeatureType::Point;});
                check(found!=original.history.end(),"Station fixture has no Point feature");const auto owner=found->id;
                const std::string key="parameter:placement:reference_offset:1";
                const auto events=[&](QWidget* widget,QPoint pixel,bool twice) {
                    const QPointF p(pixel),global(widget->mapToGlobal(pixel));
                    QMouseEvent move(QEvent::MouseMove,p,global,Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(widget,&move);
                    QMouseEvent press(twice?QEvent::MouseButtonDblClick:QEvent::MouseButtonPress,p,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(widget,&press);
                    QMouseEvent release(QEvent::MouseButtonRelease,p,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(widget,&release);flush();
                };
                view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
                QEventLoop camera;QTimer::singleShot(950,&camera,&QEventLoop::quit);camera.exec();
                std::optional<QPoint> hit;
                for(int y=8;y<view->height()-8&&!hit;y+=3)for(int x=8;x<view->width()-8&&!hit;x+=3) {
                    const auto offered=view->selection_candidates_at(QPointF(x,y));
                    if(!offered.empty()&&offered.front().owner_id==owner)hit=QPoint(x,y);
                }
                check(hit.has_value(),"Point cannot be picked in View");
                const auto revision=run("documents").data;
                events(view,*hit,false);
                check(std::ranges::none_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==owner&&d.reference.semantic_key==key;}),"Single Point click exposed its station");
                events(view,*hit,true);
                const auto dimension=[&]() {
                    const auto& all=view->mesh().dimensions;
                    const auto value=std::ranges::find_if(all,[&](const auto& d){return d.reference.owner_id==owner&&d.reference.semantic_key==key;});
                    check(value!=all.end()&&value->label_only,"Point double-click did not show its route station");
                    viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.geometry_index=static_cast<std::size_t>(value-all.begin());candidate.owner_id=owner;candidate.semantic_key=key;
                    return candidate;
                };
                static_cast<void>(dimension());check(run("documents").data==revision,"Point inspection changed the document");
                for(double value:{115.,140.,125.}) {
                    const auto candidate=dimension();const auto label=view->candidate_dimension_label_position(candidate);
                    check(label.has_value(),"Station label has no clickable position");events(view,*label,true);
                    auto* edit=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(edit,"Station double-click did not open its value editor");
                    edit->setText(QString::number(value)+" mm");QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(edit,&enter);flush();
                    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                    const auto saved=document::PartDocument::load(file);const auto* point=saved.find_container(owner);check(point,"Edited Point lost its identity");
                    const auto& p=point->placement;const double fraction=(value-100.)/std::hypot(54.,36.);
                    check(std::abs(p.references[1].offset-value)<1e-7&&std::abs(p.x-(100.+54.*fraction))<1e-6&&std::abs(p.y)<1e-6&&std::abs(p.z-36.*fraction)<1e-6,"Station edit has the wrong independent arc-length position");
                    check(saved.constructions==original.constructions,"Point station edit changed its source Curve");
                }
                window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                check(std::abs(document::PartDocument::load(file).find_container(owner)->placement.references[1].offset-140.)<1e-7,"Station Undo lost the prior value");
                window.findChild<QAction*>("redoAction")->trigger();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                check(std::abs(document::PartDocument::load(file).find_container(owner)->placement.references[1].offset-125.)<1e-7,"Station Redo lost the edited value");
                window.grab().save(QString::fromStdString((directory/"point-station.png").string()));
                std::cout<<"Point station View single/double-click, three double-click value edits, independent coordinates, source preservation, native reopen and Undo/Redo passed\n";return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_REFERENCE_TREE")) {
                int checked=0,features=0;
                for(QTreeWidgetItemIterator it(tree);*it;++it) {
                    const auto kind=(*it)->data(0,Qt::UserRole+3).toString();
                    if(kind!="part-construction"&&kind!="curve3d-point"&&kind!="part-container")continue;
                    check(!(*it)->data(0,Qt::UserRole+40).toBool(),"Valid construction has a red missing-reference Tree state");
                    if(kind=="part-container")++features;else ++checked;
                }
                check(checked>=4,"Curve and child Tree rows were not checked");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_POINT_REFERENCE_TREE"))check(features>0,"Point feature Tree row was not checked");
                window.grab().save(QString::fromStdString((directory/"curve-reference-tree.png").string()));
                std::cout<<"Curve, child and "<<features<<" feature reference Tree states passed\n";return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_POINTS")) {
                const auto objects=run("construction.list").data;
                for(const auto& object:objects.at("items")) {
                    if(object.at("kind")!="curve3d")continue;
                    QTreeWidgetItem* item=nullptr;
                    for(QTreeWidgetItemIterator it(tree);*it;++it)
                        if((*it)->data(0,Qt::UserRole).toString().toStdString()==object.at("construction").get<std::string>()){item=*it;break;}
                    check(item,"Curve tree item missing");window.show_tree_item_properties(item);flush();
                    ConstructionPropertiesDialog* curve=nullptr;
                    for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                        if(auto* typed=dynamic_cast<ConstructionPropertiesDialog*>(candidate))curve=typed;
                    check(curve,"Curve Properties missing");
                    const auto children=curve->pending_value().curve_points;
                    auto* points=curve->findChild<QTableWidget*>("curve3DPoints");
                    for(std::size_t i=0;i<children.size();++i) for(int pass=0;pass<2;++pass) {
                        points->cellClicked(static_cast<int>(i),0);flush();
                        ConstructionPropertiesDialog* editor=nullptr;
                        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                            if(auto* typed=dynamic_cast<ConstructionPropertiesDialog*>(candidate))editor=typed;
                        check(editor&&editor!=curve,"Point Properties missing");
                        const auto value=editor->pending_value();
                        std::cout<<"Point "<<value.id<<" references before="<<children[i].references.size()<<" after="<<value.references.size()<<std::endl;
                        window.grab().save(QString::fromStdString((directory/("point-"+value.id+".png")).string()));
                        check(children[i].references==value.references,"Point Properties lost stored references");
                        for(const char* name:{"constructionReferenceTable","constructionOrientationTable"}) {
                            auto* references=editor->findChild<QTableWidget*>(name);
                            if(!references)continue;
                            for(int row=0;row<references->rowCount();++row) {
                                auto* field=dynamic_cast<zima::ui::ReferenceCellItem*>(references->item(row,1));
                                if(!field||!field->has_reference())continue;
                                check(!field->is_missing()&&!field->text().isEmpty(),
                                    "Point Properties displays a stored reference as missing");
                            }
                        }
                        editor->buttons()->button(pass==0?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                        check(curve->isVisible(),"Point editor did not return to Curve Properties");
                        check(curve->curve_point(i)->references==children[i].references,
                            "Point OK/Cancel changed stored references");
                    }
                    curve->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                }
                return 0;
            }
            view->set_projection_mode(zima::viewer::ProjectionMode::Orthographic);flush();
            std::set<std::string> inactive_features,inactive_sketches;
            const auto body_list=run("body.list").data;
            const auto sketch_list=run("sketch.list").data;
            for(const auto& body:body_list.at("items"))
                if(!body.at("active").get<bool>()||!body.at("visible").get<bool>())
                    for(const auto& entry:body.at("history"))inactive_features.insert(entry.get<std::string>());
            for(const auto& sketch:sketch_list.at("items"))
                if(inactive_features.contains(sketch.at("owner").get<std::string>()))
                    inactive_sketches.insert(sketch.at("sketch").get<std::string>());
            const auto dot=[](const auto& a,const auto& b){return a.x*b.x+a.y*b.y+a.z*b.z;};
            const auto sub=[](const auto& a,const auto& b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
            const auto project=[&](const kernel::Vec3& point){
                const auto base=view->ray_at({0,0})->first;
                const auto dx=sub(view->ray_at({1,0})->first,base);
                const auto dy=sub(view->ray_at({0,1})->first,base);
                const auto delta=sub(point,base);
                return QPointF(dot(delta,dx)/dot(dx,dx),dot(delta,dy)/dot(dy,dy));
            };
            std::map<std::string,std::pair<int,int>> counts;
            std::map<std::string,int> first_counts;
            std::map<std::string,QPointF> click_pixels;
            std::map<std::string,QPointF> overlap_pixels;
            const auto edges=view->mesh().edges;
            for(const auto& edge:edges) {
                if(!zima::viewer::is_curve3d_edge(edge.reference.semantic_key))continue;
                auto& count=counts[edge.display_owner_id];
                for(std::size_t i=1;i<edge.points.size();i+=std::max<std::size_t>(1,edge.points.size()/12)) {
                    const auto& a=edge.points[i-1];const auto& b=edge.points[i];
                    const auto pixel=project({(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2});
                    if(!view->rect().contains(pixel.toPoint()))continue;
                    const auto hits=view->selection_candidates_at(pixel);++count.first;
                    check(std::none_of(hits.begin(),hits.end(),[&](const auto& hit){return inactive_sketches.contains(hit.owner_id);}),
                        "Inactive or hidden Body Sketch stole ordinary Curve hover");
                    if(count.first==1&&!hits.empty())std::cout<<"First offered over "<<edge.display_owner_id
                        <<": "<<hits.front().owner_id<<" key="<<hits.front().semantic_key<<std::endl;
                    const bool found=std::any_of(hits.begin(),hits.end(),[&](const auto& hit){
                        return hit.kind==zima::viewer::CandidateKind::Container&&hit.owner_id==edge.display_owner_id;});
                    count.second+=found;
                    if(found)overlap_pixels[edge.display_owner_id]=pixel;
                    if(!hits.empty()&&hits.front().owner_id==edge.display_owner_id) {
                        ++first_counts[edge.display_owner_id];click_pixels[edge.display_owner_id]=pixel;
                    }
                    if(!found)std::cout<<"Missing curve "<<edge.display_owner_id<<" at "<<pixel.x()<<","<<pixel.y()<<" hits="<<hits.size()<<std::endl;
                }
            }
            check(!counts.empty(),"Source contains no displayed 3D Curves");
            for(const auto& [owner,count]:counts) {
                std::cout<<"Curve hover "<<owner<<": "<<count.second<<"/"<<count.first
                    <<"; offered first="<<first_counts[owner]<<std::endl;
            }
            window.grab().save(QString::fromStdString((directory/"curve-selection.png").string()));
            for(const auto& [owner,count]:counts)check(count.first>0&&count.second==count.first,
                "Visible Curve samples are absent from ordinary hover");
            for(const auto& [owner,pixel]:click_pixels) {
                view->clear_selection();view->reset_candidate_cycle();
                const auto global=view->mapToGlobal(pixel.toPoint());
                QMouseEvent move(QEvent::MouseMove,pixel,global,Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&move);flush();
                QMouseEvent press(QEvent::MouseButtonPress,pixel,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&press);
                QMouseEvent release(QEvent::MouseButtonRelease,pixel,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&release);flush();
                const auto confirmed=view->confirmed_candidate();
                std::cout<<"Curve click "<<owner<<" -> "<<(confirmed?confirmed->owner_id:"none")<<std::endl;
                check(confirmed&&confirmed->owner_id==owner,"Real mouse click failed to select the offered Curve");
            }
            for(const auto& [owner,pixel]:overlap_pixels)if(!click_pixels.contains(owner)) {
                view->clear_selection();view->reset_candidate_cycle();
                const auto global=view->mapToGlobal(pixel.toPoint());
                QMouseEvent move(QEvent::MouseMove,pixel,global,Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&move);flush();
                const auto hits=view->selection_candidates_at(pixel);
                const auto target=std::find_if(hits.begin(),hits.end(),[&](const auto& hit){return hit.owner_id==owner;});
                check(target!=hits.end(),"Overlapping Curve vanished before cycling");
                for(auto it=hits.begin();it!=target;++it) {
                    QMouseEvent press(QEvent::MouseButtonPress,pixel,global,Qt::RightButton,Qt::RightButton,Qt::NoModifier);
                    QMouseEvent release(QEvent::MouseButtonRelease,pixel,global,Qt::RightButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);flush();
                }
                QMouseEvent press(QEvent::MouseButtonPress,pixel,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                QMouseEvent release(QEvent::MouseButtonRelease,pixel,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);flush();
                const auto confirmed=view->confirmed_candidate();
                check(confirmed&&confirmed->owner_id==owner,"RMB cycling could not select an overlapping Curve");
                std::cout<<"Overlapping Curve selected by RMB cycling: "<<owner<<std::endl;
            }
            QTreeWidgetItem* selected=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==counts.rbegin()->first){selected=*it;break;}
            check(selected,"Curve is absent from Tree");window.show_tree_item_properties(selected);flush();
            window.grab().save(QString::fromStdString((directory/"curve-edit-selection.png").string()));
            for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())
                if(auto* curve=dynamic_cast<ConstructionPropertiesDialog*>(dialog)) {
                    curve->buttons()->button(QDialogButtonBox::Cancel)->click();flush();break;
                }
            if(!click_pixels.empty()) {
                const auto& [owner,pixel]=*click_pixels.begin();
                const auto hits=view->selection_candidates_at(pixel);
                check(std::any_of(hits.begin(),hits.end(),[&](const auto& hit){return hit.owner_id==owner;}),
                    "Closing Curve Properties disabled ordinary Curve hover");
            }
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ORIGIN_PERF")) {
            window.showMaximized();flush();
            const auto source=qEnvironmentVariable("ZIMA_VERIFY_ORIGIN_PERF");
            const auto fixture_name="origin-placement-contract-"+QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
            if(source=="synthetic") {run(QString::fromStdString("new part "+fixture_name));zima::test::gui_rectangular_profile(window,10,20,30);}
            else check(window.open_document_path(source),"Origin benchmark document did not open");
            flush();
            const auto original_constructions=run("construction.list").data;
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* action=window.findChild<QAction*>("curve3DAction");
            check(tree&&action&&action->isEnabled(),"Origin benchmark has no active Part context");
            const auto verify_origin_icons=[&](QDialog* dialog,const QIcon& expected) {
                auto* shortcut=dialog->findChild<QPushButton*>("containerDefaultOriginButton");
                auto* general=dialog->findChild<QPushButton*>("containerOriginSelectionButton");
                check(shortcut&&general&&!shortcut->icon().isNull()&&!general->icon().isNull(),"Origin button artwork missing");
                const auto saved=application.palette();
                const auto restore=qScopeGuard([&]{application.setPalette(saved);flush();});
                for(bool dark:{false,true,false}) {
                    auto palette=saved;
                    palette.setColor(QPalette::WindowText,dark?QColor("#EEEEEE"):QColor("#202020"));
                    palette.setColor(QPalette::Text,palette.color(QPalette::WindowText));
                    palette.setColor(QPalette::ButtonText,palette.color(QPalette::WindowText));
                    palette.setColor(QPalette::Window,dark?QColor("#202020"):QColor("#FFFFFF"));
                    palette.setColor(QPalette::Button,palette.color(QPalette::Window));
                    application.setPalette(palette);flush();
                    for(auto mode:{QIcon::Normal,QIcon::Active,QIcon::Selected,QIcon::Disabled}) {
                        check(shortcut->icon().pixmap(18,18,mode).toImage()==expected.pixmap(18,18,mode).toImage(),
                            "Default Origin does not show its actual parent icon in the current theme/state");
                        check(general->icon().pixmap(18,18,mode).toImage()==resource_icon("origin-document").pixmap(18,18,mode).toImage(),
                            "General Origin icon does not follow the theme palette");
                    }
                }
            };
            int resets=0;
            const auto connection=QObject::connect(tree->model(),&QAbstractItemModel::modelReset,&window,[&]{++resets;});
            QTemporaryDir translation_directory;
            check(translation_directory.isValid(),"Cannot isolate Default Origin translations");
            const QStringList languages{"cs","en","de","fr","ru"};
            commands::Json tree_references;
            for(int iteration=0;iteration<languages.size();++iteration) {
                QSettings config(translation_directory.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",languages[iteration]);
                config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
                config.sync();
                const auto settings=ApplicationSettings::load(translation_directory.path());
                apply_application_translations(application,settings);
                action->trigger();flush();
                ConstructionPropertiesDialog* dialog=nullptr;
                for(auto* candidate:window.findChildren<QDialog*>())
                    if(candidate->isVisible())if(auto* typed=dynamic_cast<ConstructionPropertiesDialog*>(candidate))dialog=typed;
                check(dialog,"Origin benchmark curve dialog did not open");
                auto* table=dialog->findChild<QTableWidget*>("constructionReferenceTable");
                check(table,"Origin benchmark placement table missing");
                auto* shortcut=dialog->findChild<QPushButton*>("containerDefaultOriginButton");
                check(shortcut && shortcut->text()==settings.qt_translations.value("Default Origin") &&
                    shortcut->toolTip()==settings.qt_translations.value("Použít celý Počátek nadřazeného kontejneru nebo tělesa"),
                    "Default Origin shortcut is missing or untranslated");
                auto* origin_button=dialog->findChild<QPushButton*>("containerOriginSelectionButton");
                check(origin_button && shortcut->isVisible() &&
                    shortcut->mapTo(dialog,QPoint{}).x()+shortcut->width()<=origin_button->mapTo(dialog,QPoint{}).x() &&
                    std::abs(shortcut->mapTo(dialog,QPoint{}).y()-origin_button->mapTo(dialog,QPoint{}).y())<=2,
                    "Default Origin is not in the same row immediately left of Origin");
                emit table->cellClicked(0,1);flush();
                QTreeWidgetItem* origin=nullptr;
                const auto origin_id=run("body.list").data.at("active_body").get<std::string>()+":origin";
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==origin_id){origin=*it;break;}
                check(origin,"Origin benchmark active Body Origin missing");
                verify_origin_icons(dialog,origin->icon(0));
                resets=0;QElapsedTimer timer;timer.start();
                if (iteration == 0) tree->setCurrentItem(origin);
                else shortcut->click();
                flush();
                const auto elapsed=timer.nsecsElapsed()/1000000.0;
                const auto pending=dialog->pending_value();
                check(dialog->first_empty_position_index()==3,"Whole Origin did not fill three position rows");
                check(resets==1,"Whole Origin rebuilt the scene more than once");
                for(const auto& reference:pending.references)
                    check(reference.owner_id==origin_id,"Whole Origin changed the reference owner");
                if(iteration==0)tree_references=commands::Json(pending.references);
                else check(commands::Json(pending.references)==tree_references,"Default Origin differs from the complete Tree Origin");
                std::cout<<"Origin benchmark "<<iteration<<": "<<elapsed<<" ms; scene resets="<<resets
                    <<"; references="<<pending.references.size()<<std::endl;
                if(iteration+1<languages.size()) {
                    dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                    check(run("construction.list").data==original_constructions,"Origin Cancel changed the document");
                } else {
                    for(int point_index=0;point_index<2;++point_index) {
                        auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
                        point.origin={double(point_index)*10,0,0};dialog->set_curve_point(std::nullopt,point);
                    }
                    const auto expected=dialog->pending_value();
                    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    QTreeWidgetItem* created=nullptr;
                    for(QTreeWidgetItemIterator it(tree);*it;++it)
                        if((*it)->data(0,Qt::UserRole).toString().toStdString()==expected.id){created=*it;break;}
                    check(created,"Origin OK did not create the curve");
                    window.show_tree_item_properties(created);flush();
                    ConstructionPropertiesDialog* reopened=nullptr;
                    for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                        if(auto* typed=dynamic_cast<ConstructionPropertiesDialog*>(candidate))reopened=typed;
                    check(reopened,"Origin placement could not reopen");
                    const auto restored=reopened->pending_value();
                    check(commands::Json(restored.references)==commands::Json(expected.references),"Origin OK/reopen changed reference sides or offsets");
                    check(restored.origin.x==expected.origin.x&&restored.origin.y==expected.origin.y&&restored.origin.z==expected.origin.z&&
                        restored.rotation.x==expected.rotation.x&&restored.rotation.y==expected.rotation.y&&restored.rotation.z==expected.rotation.z,
                        "Origin OK/reopen changed placement");
                    reopened->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                    run("undo");flush();
                    check(run("construction.list").data==original_constructions,"Origin creation Undo changed the original document");
                    run("redo");flush();
                    if(source=="synthetic") {
                        run("save");
                        const auto native=zima::test::load_part_with_properties(directory/(fixture_name+".prtz"));
                        const auto* stored=native.find_construction(expected.id);
                        check(stored && commands::Json(stored->references)==tree_references,"Default Origin Redo/save/reopen changed the reference identities");
                    }
                    run("undo");flush();
                }
            }
            QObject::disconnect(connection);
            QTreeWidgetItem* body_row{};
            const auto active_body=run("body.list").data.at("active_body").get<std::string>();
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==active_body&&
                    (*it)->data(0,Qt::UserRole+3).toString()=="part-body"){body_row=*it;break;}
            check(body_row,"Default document-Origin test Body missing");
            window.show_tree_item_properties(body_row);flush();
            QDialog* body_dialog{};
            for(auto* candidate:window.findChildren<QDialog*>())
                if(candidate->isVisible()&&candidate->findChild<QTableWidget*>("bodyReferenceTable")){body_dialog=candidate;break;}
            check(body_dialog,"Default document-Origin properties missing");
            verify_origin_icons(body_dialog,resource_icon("origin-document"));
            body_dialog->reject();flush();
            // The actual View must paint the container Origin, including
            // before its first reference, rather than an XZ display carrier.
            auto* frame_view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
            check(frame_view,"Default XY viewport missing");
            for(const auto& language:languages) {
                QSettings config(translation_directory.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",language);config.sync();
                apply_application_translations(application,ApplicationSettings::load(translation_directory.path()));
                window.findChild<QAction*>("sketchAction")->trigger();flush();
                SketchPropertiesDialog* dialog=nullptr;
                for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                    if(auto* typed=dynamic_cast<SketchPropertiesDialog*>(candidate))dialog=typed;
                check(dialog,"Default XY Sketch Properties did not open");
                const auto initial=dialog->pending_value();
                check(initial.first.plane_auto&&initial.first.plane==sketcher::SketchPlane::XY,"New Sketch is not XY");
                const auto axes=[&] {
                    std::array<kernel::Vec3,3> result;
                    for(unsigned i=0;i<3;++i) {
                        const auto key=std::string("origin:axis:")+std::array{"x","y","z"}[i];
                        const auto found=std::ranges::find_if(frame_view->mesh().axes,[&](const auto& axis){return
                            axis.reference.owner_id==initial.first.owner_container_id+":origin"&&axis.reference.semantic_key==key;});
                        check(found!=frame_view->mesh().axes.end(),"Actual Sketch preview Origin axis missing");
                        result[i]=found->direction;
                        const auto expected=document::construction_direction_from_local_axis(std::array<std::string,3>{"x","y","z"}[i],{});
                        check(std::hypot(found->direction.x-expected.x,found->direction.y-expected.y,found->direction.z-expected.z)<1e-6,
                            "Free Sketch preview Origin is rotated relative to Default");
                    }
                    return result;
                };
                const auto before=axes();
                QTreeWidgetItem* parent_origin{};
                for(QTreeWidgetItemIterator it(tree);*it&&!parent_origin;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==active_body&&
                        (*it)->data(0,Qt::UserRole+3)=="part-body")
                        for(int i=0;i<(*it)->childCount();++i) {
                            auto* child=(*it)->child(i);const auto role=child->data(0,Qt::UserRole+3).toString();
                            if(role=="document-origin"||role=="construction-origin"){parent_origin=child;break;}
                        }
                check(parent_origin,"Default Sketch owning Body Origin missing");
                const auto parent_origin_id=parent_origin->data(0,Qt::UserRole).toString().toStdString();
                verify_origin_icons(dialog,parent_origin->icon(0));
                dialog->findChild<QPushButton*>("containerDefaultOriginButton")->click();flush();
                check(dialog->pending_value().first.plane==sketcher::SketchPlane::XY&&axes()==before,
                    "Default changed the actual XY Sketch preview frame");
                const auto placed=dialog->pending_value().second;
                check(document::placement_references_use_whole_origin(placed.references)&&
                    std::ranges::all_of(placed.references,[&](const auto& ref){return ref.owner_id==parent_origin_id;}),
                    "Default Sketch did not attach to its owning Body Origin");
                const auto key="Automaticky: celý Počátek používá XY, jinak první rovinnou referenci. Výběr XY/XZ/YZ uloží ruční volbu v místních souřadnicích kontejneru.";
                check(dialog->findChild<QComboBox*>("sketchPlane")->toolTip()==ApplicationSettings::load(translation_directory.path()).qt_translations.value(key),
                    "Default XY work-plane explanation is untranslated");
                dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            }
            std::cout<<"Default XY: actual preview axes before/after Default and five translated tooltips PASS"<<std::endl;
            auto flat_source=document::PartDocument::create_default();
            static_cast<void>(document::create_origin_bound_body(flat_source.body_history,flat_source.document_id,"Sheet"));
            auto stock=document::PartDocument::create_sketch_container();stock.feature_kind=document::FeatureKind::Bend;
            stock.bend.thickness=1.;
            auto outline=sketcher::Sketch::create_default();outline.owner_container_id=stock.id;
            static_cast<void>(outline.add_segment(-50,0,50,0));stock.bend.sketch_id=outline.id;
            document::prepare_bend_sketches(stock,outline,document::sheet_metal_defaults(flat_source));
            flat_source.history.push_back(stock);flat_source.sketches.push_back(outline);
            flat_source.insert_history_entry(document::PartHistoryKind::Feature,stock.id);
            kernel::OcctKernel flat_kernel;const auto flat_boundaries=flat_kernel.evaluate_history(flat_source.kernel_operations());
            const auto flat_path=directory/(fixture_name+"-flat.prtz");flat_source.save(flat_path,flat_boundaries);
            check(window.open_document_path(QString::fromStdString(flat_path.string())),"Cannot open Flat Default fixture");flush();
            const auto body_id=flat_source.body_owner_for_object(stock.id)->scope.id;
            run(QString::fromStdString("body.activate "+body_id));flush();
            window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
            const auto flat_editor=[&]() -> SketchPropertiesDialog* {
                for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible()&&candidate->objectName()=="flatPropertiesDialog")
                    return dynamic_cast<SketchPropertiesDialog*>(candidate);return nullptr;
            };
            for(const auto& language:languages) {
                QSettings config(translation_directory.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",language);config.sync();
                apply_application_translations(application,ApplicationSettings::load(translation_directory.path()));
                window.findChild<QAction*>("flatAction")->trigger();flush();auto* dialog=flat_editor();check(dialog,"Flat creation did not open");
                auto* shortcut=dialog->findChild<QPushButton*>("containerDefaultOriginButton");check(shortcut,"Flat Default shortcut missing");
                verify_origin_icons(dialog,resource_icon("origin"));
                shortcut->click();flush();const auto first=dialog->pending_value();
                check(first.first.plane==sketcher::SketchPlane::XY,"Flat Default did not choose XY");
                check(dialog->first_empty_position_index()==3&&first.second.references.size()>=3,"Flat Default did not fill the complete Origin");
                for(const auto& ref:first.second.references)check(ref.owner_id==body_id+":origin","Flat Default chose another Origin");
                shortcut->click();flush();check(commands::Json(dialog->pending_value().second.references)==commands::Json(first.second.references),"Repeated Flat Default changed references");
                dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            }
            window.findChild<QAction*>("flatAction")->trigger();flush();auto* attached=flat_editor();check(attached,"Flat edge fixture did not open");
            attached->findChild<QPushButton*>("containerDefaultOriginButton")->click();flush();
            const auto edge=std::ranges::find_if(flat_boundaries.back().mesh.original_references.edges,[](const auto& e){
                try {static_cast<void>(document::flat_sheet_references(e));return true;}catch(const std::exception&){return false;}
            });
            check(edge!=flat_boundaries.back().mesh.original_references.edges.end(),"Flat Default fixture has no boundary edge");
            const document::ConstructionReference ref{{},edge->reference.owner_id,edge->reference.semantic_key};
            check(attached->sheet_reference_allowed(0,ref)&&attached->set_reference(0,ref,"Boundary"),"Flat Default broke subsequent edge attachment");flush();
            const auto edge_placement=attached->pending_value();
            check(edge_placement.second.references.size()==3&&edge_placement.second.references.front().semantic_key==edge->reference.semantic_key&&
                !attached->findChild<QComboBox*>("sketchPlane")->isEnabled()&&edge_placement.first.external_references.size()==2,
                "Flat edge placement lost its inherited frame or endpoints after Default");
            attached->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(zima::test::load_part_with_properties(flat_path).serialized()==flat_source.serialized(),"Flat Default/edge Cancel modified the source");
            std::cout<<"Flat Default: five languages, repeated complete Origin, then sheet boundary attachment PASS"<<std::endl;
            return 0;
        }
        const auto verify_named_views=[&] {
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Named-view viewport missing");
            const auto stem="named-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
            const auto json_run=[&](const char* command,commands::Json arguments){return run(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));};
        for(const bool in_assembly:{false,true}) {
            const auto name=stem+(in_assembly?"-named-assembly":"-named-part");
            json_run("new",{{"type","part"},{"name",name+"-source"}});
            zima::test::gui_rectangular_profile(window,10,20,30);
            run("save");const auto source=run("context").data.at("active_document");
            if(in_assembly) {
                json_run("new",{{"type","assembly"},{"name",name}});
                json_run("component.insert",{{"source",source}});
            }
            const auto path=directory/((in_assembly?name:name+"-source")+(in_assembly?".asmz":".prtz"));
            const auto before_orbit=run("documents").data;
            verify_cursor_orbit_view(application,window);
            check(run("documents").data==before_orbit,"Orbit navigation changed document data or Undo revision");
            const auto edit_views=[&] {
                auto* action=window.findChild<QAction*>("normalViewAction");
                check(action && action->isEnabled(),"Named-view action missing");action->trigger();flush();
                for(auto* candidate:window.findChildren<QDialog*>())
                    if(candidate->isVisible())if(auto* dialog=dynamic_cast<OrientationDialog*>(candidate))return dialog;
                throw std::runtime_error("Orientation dialog did not open");
            };
            const auto same_camera=[&](const std::array<float,11>& expected) {
                const auto actual=view->camera_state();double dot=0;
                for(std::size_t i=0;i<4;++i)dot+=double(expected[i])*actual[i];
                if(std::abs(std::abs(dot)-1)>1e-6)return false;
                for(std::size_t i=4;i<expected.size();++i)if(std::abs(expected[i]-actual[i])>1e-5)return false;
                return true;
            };
            const auto bytes=[&]{
                QFile file(QString::fromStdString(document::path_to_utf8(path)));
                check(file.open(QIODevice::ReadOnly),"Cannot read named-view parity fixture");return file.readAll();
            };
            auto* dialog=edit_views();
            view->set_camera_state({0.5F,0.5F,0.5F,0.5F,2.75F,-23.5F,51.25F,6.5F,13.25F,-4.5F,9.75F});
            const auto captured=view->camera_state();
            auto* name_edit=dialog->findChild<QLineEdit*>("orientationViewName");
            auto* save=dialog->findChild<QPushButton*>("orientationSaveViewButton");
            auto* list=dialog->findChild<QListWidget*>("orientationViewList");
            auto* error=dialog->findChild<QLabel*>("orientationViewError");
            check(name_edit && save && list && error,"Named-view controls missing");
            name_edit->setText(QString(1025,QChar('x')));save->click();flush();
            check(name_edit->text().size()==1025 && error->isVisible() && list->count()==7 &&
                json_run("view.named.list",commands::Json::object()).data.at("views").empty(),"Failed view save changed data or cleared the input");
            name_edit->setText(QString::fromUtf8("Čtvrtotáčka"));save->click();flush();
            check(name_edit->text().isEmpty() && !error->isVisible() && list->count()==8,"GUI view save failed");
            auto* standard=list->itemWidget(list->item(0));
            auto* custom=list->itemWidget(list->item(7));
            auto* lock=standard?standard->findChild<QLabel*>("nonRemovableIndicator"):nullptr;
            auto* remove=custom?custom->findChild<QPushButton*>("orientationDeleteViewButton"):nullptr;
            check(lock && remove && lock->x()==remove->x() && lock->x()<10 &&
                  !standard->findChild<QPushButton*>() && !custom->findChild<QLabel*>("nonRemovableIndicator"),
                  "Named view protection or left action column");
            check(json_run("view.named.list",commands::Json::object()).data.at("views").empty(),"Pending named view escaped before OK");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto saved=json_run("view.named.get",{{"name","Čtvrtotáčka"}}).data.at("view");
            check(window.findChild<QComboBox*>("standardViewCombo")->count()==9,"Saved view missing in standard views");
            dialog=edit_views();list=dialog->findChild<QListWidget*>("orientationViewList");
            name_edit=dialog->findChild<QLineEdit*>("orientationViewName");save=dialog->findChild<QPushButton*>("orientationSaveViewButton");
            check(document::parse_named_views(commands::Json::array({saved}).dump()).front().camera==captured,
                "GUI view save lost part of the camera snapshot");
            const auto revision=json_run("view.named.list",commands::Json::object()).data.at("revision");
            name_edit->setText(QString::fromUtf8("Čtvrtotáčka"));save->click();flush();
            check(json_run("view.named.list",commands::Json::object()).data.at("revision")==revision && list->count()==8,
                "Repeated GUI view save created an Undo entry or duplicate");
            const auto initial_size=dialog->size();
            for(const auto* detail:{"Detail 1","Detail 2"}) {
                name_edit->setText(QString::fromLatin1(detail));save->click();flush();
            }
            check(list->count()==10 && dialog->size()==initial_size &&
                  list->viewport()->rect().contains(list->visualItemRect(list->item(0))) &&
                  list->viewport()->rect().contains(list->visualItemRect(list->item(9))),
                  "The initial saved views list must fit seven standard and three custom views");
            if(!in_assembly)dialog->grab().save(QString::fromStdString((directory/"named-views-ui.png").string()));
            auto* references=dialog->findChild<QTableWidget*>("orientationReferenceTable");
            check(references,"Orientation references missing");
            const auto reference_rect=references->geometry();
            const auto list_height=list->height();
            const auto row_height=list->visualItemRect(list->item(0)).height();
            const auto name_y=name_edit->mapTo(dialog,QPoint()).y();
            for(const int delta:{3*row_height,-2*row_height,0}) {
                dialog->resize(initial_size.width(),initial_size.height()+delta);flush();
                check(dialog->height()==initial_size.height()+delta && list->height()==list_height+delta &&
                      name_edit->mapTo(dialog,QPoint()).y()==name_y+delta &&
                      list->visualItemRect(list->item(0)).height()==row_height && references->geometry()==reference_rect,
                      "Resizing Views must give the extra height to the list and keep the footer together");
            }
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(same_camera(captured),"Cancel did not restore the camera preceding the dialog");
            run("save");const auto gui_bytes=bytes();
            run("undo");auto camera=saved;camera.erase("name");
            json_run("view.named.set",{{"name","Čtvrtotáčka"},{"camera",camera}});run("save");
            check(bytes()==gui_bytes,"GUI and CLI named-view native files differ");
            json_run("close",{{"discard",true}});
            json_run("open",{{"path",document::path_to_utf8(path)}});flush();
            view->set_camera_state({1,0,0,0,1,0,0,1});
            dialog=edit_views();list=dialog->findChild<QListWidget*>("orientationViewList");
            check(list && list->count()==8,"Reopened document lost the named view");
            list->itemActivated(list->item(7));
            QElapsedTimer animation;animation.start();
            while(!same_camera(captured) && animation.elapsed()<1500){QThread::msleep(10);flush();}
            check(same_camera(captured),"Reopened named view did not restore rotation, zoom, pan and reference scale");
            const QPointF confirm_at(view->width()*.4,view->height()*.6);
            window.findChild<QAction*>("cursorOrbitAction")->setChecked(true);
            const QPointer<OrientationDialog> confirming(dialog);
            for(const auto type:{QEvent::MouseButtonDblClick,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,confirm_at,QPointF(view->mapToGlobal(confirm_at.toPoint())),Qt::MiddleButton,
                    type==QEvent::MouseButtonDblClick?Qt::MiddleButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            }
            check(!confirming||!confirming->isVisible(),"Cursor orbit blocked middle-double-click confirmation");
            window.findChild<QAction*>("cursorOrbitAction")->setChecked(false);
            check(same_camera(captured),"Confirming the named view changed its camera");
            // Failed persistence must not optimistically remove a displayed row.
            dialog=edit_views();list=dialog->findChild<QListWidget*>("orientationViewList");list->setCurrentRow(7);
            dialog->set_delete_view_callback([](const QString&){throw std::out_of_range("Named view not found.");});
            dialog->findChild<QPushButton*>("orientationDeleteViewButton")->click();flush();
            check(list->count()==8 && dialog->findChild<QLabel*>("orientationViewError")->isVisible(),
                "Failed named-view deletion removed the row");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            dialog=edit_views();dialog->findChild<QListWidget*>("orientationViewList")->setCurrentRow(7);
            dialog->findChild<QPushButton*>("orientationDeleteViewButton")->click();flush();
            check(dialog->findChild<QListWidget*>("orientationViewList")->count()==7,"GUI view deletion failed");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            run("save");
            const auto persisted=in_assembly?assembly::AssemblyDocument::load(path).named_views:zima::test::load_part_with_properties(path).named_views;
            check(document::parse_named_views(persisted).empty(),"Native file retained a deleted named view");
            // An open orientation dialog must be retired before its window's members.
            {
                auto closing=std::make_unique<AssemblyWorkspaceWindow>(QString::fromStdString(document::path_to_utf8(directory)));
                check(closing->open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Cannot open camera teardown fixture");
                closing->findChild<QAction*>("normalViewAction")->trigger();
                check(closing->findChild<QListWidget*>("orientationViewList"),"Camera teardown dialog missing");
                closing.reset();flush();
            }
            json_run("close",{{"discard",true}});flush();
            if(in_assembly)json_run("close",{{"document",source},{"discard",true}});
        }
        };
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_NAMED_VIEWS_ONLY")){window.showMaximized();flush();verify_named_views();std::cout<<"Named-view GUI contract passed\n";return 0;}
        window.showMaximized();flush();
        auto* dock=window.findChild<QDockWidget*>("commandConsoleDock");
        auto* toggle=window.findChild<QAction*>("showCommandConsoleAction");
        check(dock && toggle && !dock->isVisible(),"Console must start hidden");
        toggle->trigger();flush();
        check(dock->isVisible() && !dock->isFloating(),"Console is not an internal panel");
        auto* console_close=dock->findChild<QPushButton*>("commandConsoleClose");
        auto* console_title=dock->findChild<QLabel*>("commandConsoleTitle");
        check(console_close && console_close->isVisible() && !console_close->accessibleName().isEmpty() &&
              console_title && console_title->text()==dock->windowTitle(),"Console dock title or close button missing");
        console_close->click();flush();
        check(!dock->isVisible() && !toggle->isChecked(),"Console close did not update its menu action");
        toggle->trigger();flush();
        check(dock->isVisible() && toggle->isChecked(),"Console cannot reopen after closing");
        auto* input=window.findChild<QLineEdit*>("commandConsoleInput");
        auto* output=window.findChild<QPlainTextEdit*>("commandConsoleOutput");
        check(input && output,"Console input/output missing");
        window.resizeDocks({dock},{1},Qt::Vertical);flush();
        check(output->height()<90 && input->isVisible(),"Console cannot shrink below its former output minimum");
        check(window.grab().save(QString::fromStdString((directory/"command-console-compact.png").string())),"Compact screenshot failed");
        window.resizeDocks({dock},{260},Qt::Vertical);flush();
        input->setText("help");QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(input,&enter);flush();
        check(output->toPlainText().contains("regenerate"),"Enter did not dispatch help");
        check(output->toPlainText().contains("holes.create") && output->toPlainText().contains(QString::fromStdString(run("help").data.back().at("name").get<std::string>())),"Console truncated the command catalog");
        QKeyEvent up(QEvent::KeyPress,Qt::Key_Up,Qt::NoModifier);QApplication::sendEvent(input,&up);check(input->text()=="help","Command history failed");
        input->clear();
        const auto catalog=run("thread.catalog metric M10").data;
        check(catalog.at("items").size()==1 && catalog.at("items")[0].at("pitch_mm")==1.5 &&
            run("documents").data.empty(),"GUI console catalog query failed or created a document");
        check(window.execute_console_command("save").code=="no_document","Empty save is not rejected");
        const auto stem="console-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        run(QString::fromStdString("new part "+stem));flush();
        const auto context=run("context").data;const auto id=context.at("active_document").get<std::string>();
        check(!id.empty(),"New document has no identity");
        check(window.execute_console_command(R"({"command":"save","arguments":{"document":"wrong-id"}})").code=="document_changed","Stale target was accepted");
        const auto initial_profile=zima::test::gui_rectangular_profile(window,100,80,50);
        check(initial_profile.ok,"Cannot create profile fixture through commands");flush();
        auto* initial_tree=window.findChild<QTreeWidget*>("documentTree");
        QTreeWidgetItem* initial_row{};
        for(QTreeWidgetItemIterator it(initial_tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==initial_profile.data.at("container").get<std::string>()&&
               (*it)->data(0,Qt::UserRole+3).toString()=="part-container"){initial_row=*it;break;}
        check(initial_row,"Profile row missing");window.show_tree_item_properties(initial_row);flush();
        check(window.execute_console_command("regenerate").code=="editing_in_progress","Command overwrote pending edit");
        run("context");run("tree");
        QDialog* properties=nullptr;
        for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>("featureSideValue0"))properties=dialog;
        check(properties,"Profile properties did not open");
        properties->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(30);
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        const auto before=run("documents").data;
        auto* model_tree=window.findChild<QTreeWidget*>("documentTree");
        check(model_tree,"Model tree widget missing");
        auto* decoration=new QTreeWidgetItem(model_tree,QStringList{"UI-only-test-decoration"});
        const auto model_snapshot=run("tree").data;
        check(model_snapshot.at("projection")=="model" && model_snapshot.dump().find("UI-only-test-decoration")==std::string::npos,"Command enumerates widget decorations instead of model data");
        delete decoration;
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
        check(view,"Model View missing");
        if (qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSISTANT_ONLY")) {
            auto* assistant=window.findChild<QAction*>("showAiAssistantAction");
            auto* toolbar=window.findChild<QToolBar*>("mainToolbar");
            check(assistant && toolbar && toolbar->actions().contains(assistant) && !assistant->icon().isNull(),
                "AI is missing from the main toolbar");
            for(const auto* name:{"commandConsoleRun","commandConsoleClear","consoleAiMicrophone","consoleAiDiscard",
                                  "consoleAiPoint","consoleAiClearPoints","consoleAiSettings","consoleAiConnect",
                                  "consoleAiStop","consoleAiAllow","consoleAiDeny"}) {
                auto* button=dock->findChild<QPushButton*>(name);
                check(button && !button->icon().pixmap(16,16).isNull(),"Console action icon missing");
            }
            const auto manualHeight=dock->height();
            dock->hide();
            input->setText("partial CAD command");
            assistant->trigger();flush();
            auto* point=window.findChild<QPushButton*>("consoleAiPoint");
            auto* clear_points=window.findChild<QPushButton*>("consoleAiClearPoints");
            auto* draft=window.findChild<QPlainTextEdit*>("consoleAiInput");
            check(draft && draft->isVisible() && !input->isVisible() && draft->toPlainText().isEmpty()
                && draft->height()>=3*draft->fontMetrics().lineSpacing() && dock->height()>=window.height()*2/5-2,
                "The assistant did not expand the console and voice draft");
            check(dock->isVisible() && console_title->text()==dock->windowTitle() && dock->windowTitle().contains("Codex")
                && point && point->isVisible() && point->isEnabled() && clear_points, "AI toolbar did not open the shared console");
            const auto original_settings=ApplicationSettings::load(QDir::currentPath());
            const auto calls=kernel::body_calculation_count.load();
            for(const auto* theme:{"light","dark","light"}) {
                auto themed=original_settings;themed.theme=theme;
                apply_application_appearance(application,themed);flush();
                const auto check_icon=[&](const char* name,const char* icon) {
                    auto* button=dock->findChild<QPushButton*>(name);
                    for(const auto mode:{QIcon::Normal,QIcon::Active,QIcon::Disabled})
                        check(button&&button->icon().pixmap(18,18,mode).toImage()==
                            resource_icon(icon).pixmap(18,18,mode).toImage(),
                            "AI icon did not follow a live theme change");
                };
                check_icon("commandConsoleRun","ai-send");
                check_icon("consoleAiConnect","ai-connect");
                check_icon("consoleAiSettings","settings");
                check_icon("consoleAiPoint","ai-point");
                check(dock->grab().save(QString::fromStdString(document::path_to_utf8(
                    directory/(std::string("ai-console-")+theme+".png")))),"Cannot capture AI console");
            }
            apply_application_appearance(application,original_settings);flush();
            check(kernel::body_calculation_count.load()==calls,"Switching the console theme recalculated geometry");
            view->fit_all();flush();
            const auto before_pick=run("context").data.at("selection");
            std::optional<QPoint> pick;
            for (int y=1; y<20 && !pick; ++y) for (int x=1; x<20 && !pick; ++x) {
                const QPoint position(view->width()*x/20,view->height()*y/20);
                if (!view->selection_candidates_at(position).empty()) pick=position;
            }
            check(pick.has_value(),"Missing AI pick fixture");
            point->click();
            for (const auto type : {QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent mouse(type,*pick,view->mapToGlobal(*pick),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&mouse);
            }
            flush();
            check(!point->isChecked() && clear_points->isVisible() && run("context").data.at("selection")==before_pick
                && run("documents").data==before, "AI point changed the selection, document or missed the target");
            check(window.grab().save(QString::fromStdString((directory/"ai-pointer.png").string())),"AI pointer screenshot failed");
            draft->setPlainText("/exit");QApplication::sendEvent(draft,&enter);flush();
            check(input->isVisible() && !draft->isVisible() && std::abs(dock->height()-manualHeight)<=2,
                "The assistant did not restore the manual console height");
            check(!point->isVisible() && input->text()=="partial CAD command" && !dock->windowTitle().contains("Codex"),
                "Leaving the AI console lost the manual command");
            std::cout<<"AI toolbar, provider name, 3D pointing and manual command restoration passed\n";
            return 0;
        }
        struct CursorRestore { QPoint position=QCursor::pos(); ~CursorRestore(){QCursor::setPos(position);} } restore_cursor;
        const auto move_pointer=[&](QWidget* target) {
            window.raise();window.activateWindow();flush();
            const auto destination=target->mapToGlobal(QPoint(target->width()/3,target->height()/3));
            QCursor::setPos(destination);
            QElapsedTimer timer;timer.start();
            do { flush(); if(QCursor::pos()==destination && QApplication::widgetAt(destination)==target)break; QThread::msleep(10); } while(timer.elapsed()<1000);
            flush();
        };
        move_pointer(view);
        // Desktop automation may leave another native window above this one.
        // Context must follow the real topmost widget, not merely View bounds.
        const bool inside=QApplication::widgetAt(QCursor::pos())==view;
        const auto pointing=run("context").data;
        check(pointing.at("pointer").at("inside_view")==inside,"Context ignored actual desktop hit target");
        check(pointing.at("captured_at_unix_ms").is_number_integer() && pointing.at("camera").is_array(),"Context timestamp/camera missing");
        check(view->ray_at(QPoint(view->width()/3,view->height()/3)).has_value(),"View camera ray missing");
        check(pointing.at("pointer").at("ray").is_null()!=inside,"Context ray visibility mismatch");
        const auto offered=inside && view->last_pointer_position()==view->mapFromGlobal(QCursor::pos())?view->hovered_candidate():std::nullopt;
        check(offered?pointing.at("hover").at("owner_id")==offered->owner_id:pointing.at("hover").is_null(),"Context recomputed a different hover candidate");
        std::cout<<"Pointer context verified with View exposed="<<inside<<'\n';
        move_pointer(input);
        const auto typing=run("context").data;
        check(typing.at("pointer").at("inside_view")==false && typing.at("hover").is_null(),"Stale View hover leaked into console context");
        check(run("documents").data==before,"Read commands changed document state");
        const auto expected_view=view->grabFramebuffer();const auto camera_before=view->camera_state();
        for(const auto* suffix:{"png","jpg"}) {
            const auto image_path=directory/(stem+"-view."+suffix);
            const auto request=commands::Json{{"command","export.view"},{"arguments",{{"path",image_path.generic_string()}}}};
            const auto captured=run(QString::fromStdString(request.dump())).data;
            const QImage image(QString::fromStdString(image_path.string()));
            check(!image.isNull()&&image.size()==expected_view.size()&&captured.at("width_px")==image.width()&&captured.at("height_px")==image.height(),"View export has wrong dimensions or codec");
            if(std::string(suffix)=="png")check(image.convertToFormat(QImage::Format_ARGB32)==expected_view.convertToFormat(QImage::Format_ARGB32),"View PNG did not preserve framebuffer pixels");
            check(captured.at("document")==id&&captured.at("displayed_document")==id&&captured.at("model_changed")==false,"View capture context is wrong");
            check(window.execute_console_command(QString::fromStdString(request.dump())).code=="file_exists","View export overwrote without permission");
        }
        check(run("documents").data==before&&view->camera_state()==camera_before,"View export changed geometry, history or camera");
        run("save");
        const auto path=directory/(stem+".prtz");
        auto loaded=zima::test::load_part_with_properties(path);check(loaded.history.size()==1,"Console did not save the GUI feature");
        check(std::any_of(model_snapshot.at("items").begin(),model_snapshot.at("items").end(),[&](const auto& item){return item.at("id")==loaded.history.front().id && item.at("type")=="history-container";}),"Model query omitted GUI-created feature");
        run("undo");run("save");loaded=zima::test::load_part_with_properties(path);check(loaded.history.front().feature.sides[0].length==25,"Console Undo did not use GUI history");
        run("redo");run("regenerate");run("save");loaded=zima::test::load_part_with_properties(path);check(loaded.history.size()==1,"Console Redo/regenerate lost feature");
        const auto feature_id=loaded.history.front().id;
        const auto parameters=[&]{return run(QString::fromStdString("feature.get "+feature_id)).data;};
        check(parameters().at("parameters")["sides"][0]["length"]==loaded.history.front().feature.sides[0].length,"Console cannot read GUI Box");
        run(QString::fromStdString(commands::Json{{"command","feature.set"},{"arguments",{{"container",feature_id},{"parameters",zima::test::feature_profile_parameters(150,true)}}}}.dump()));flush();
        run(QString::fromStdString(commands::Json{{"command","feature.set"},{"arguments",{{"container",feature_id},{"parameters",[&]{auto p=parameters().at("parameters");p["symmetric"]=false;p["sides"][1]["operation"]="extrude";return p;}()}}}}.dump()));
        const auto edit_box=[&]() -> QDialog* {
            QTreeWidgetItem* item=nullptr;
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature_id &&
                   (*it)->data(0,Qt::UserRole+3).toString()=="part-container") {item=*it;break;}
            check(item,"Updated Box not present in GUI tree");window.show_tree_item_properties(item);flush();
            for(auto* dialog:window.findChildren<QDialog*>())
                if(dialog->isVisible() && dialog->findChild<QDoubleSpinBox*>("featureSideValue0"))return dialog;
            throw std::runtime_error("Edited Box properties did not open");
        };
        auto* edit=edit_box();auto* length=edit->findChild<QDoubleSpinBox*>("featureSideValue0");
        check(length->value()==150,"GUI did not read command-edited dimensions");length->setValue(125);
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","feature.set"},{"arguments",{{"container",feature_id},{"parameters",zima::test::feature_profile_parameters(140,true)}}}}.dump())).code=="editing_in_progress","Box patch ignored pending GUI edit");
        edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(parameters().at("parameters")["sides"][0]["length"]==150,"Cancel committed pending Box dimensions");
        edit=edit_box();edit->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(125);
        edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(parameters().at("parameters")["sides"][0]["length"]==125,"GUI edit did not use shared Box transaction");
        run("undo");check(parameters().at("parameters")["sides"][0]["length"]==150,"Undo did not restore the command change");
        run("redo");check(parameters().at("parameters")["sides"][0]["length"]==125,"Redo lost GUI edit");run("save");
        auto precise_parameters=parameters().at("parameters");precise_parameters["sides"][1]["length"]=80.123456789;precise_parameters["profile_plane_offset"]=50.987654321;
        commands::Json precise_patch={{"command","feature.set"},{"arguments",{{"container",feature_id},{"parameters",precise_parameters}}}};
        run(QString::fromStdString(precise_patch.dump()));
        const auto lock_request=[&](bool locked){return commands::Json{{"command","value_lock.set"},{"arguments",{{"object",feature_id},{"key","side1_length"},{"locked",locked}}}};};
        run(QString::fromStdString(lock_request(true).dump()));flush();
        check(window.parameter_value_locked(feature_id,"parameter:side1_length").value_or(false),"CLI lock is not visible to the View action");
        const auto lock_revision=parameters().at("revision");
        check(run(QString::fromStdString(lock_request(true).dump())).data.at("changed")==false&&parameters().at("revision")==lock_revision,"Repeated GUI console lock committed again");
        edit=edit_box();auto* width=edit->findChild<QDoubleSpinBox*>("featureSideValue1");
        check(width && width->isReadOnly(),"Persisted width lock did not reach GUI");
        check(window.execute_console_command(QString::fromStdString(lock_request(false).dump())).code=="editing_in_progress","Console changed a lock during pending Properties");
        edit->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(130);
        edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(parameters().at("parameters")["sides"][1]["length"]==80.123456789 && parameters().at("parameters")["profile_plane_offset"]==50.987654321,
            "GUI rounded an untouched locked or unlocked command dimension");
        const auto precise_revision=parameters().at("revision");
        edit=edit_box();edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(parameters().at("revision")==precise_revision,"Unchanged precise Box created an Undo step");
        edit=edit_box();width=edit->findChild<QDoubleSpinBox*>("featureSideValue1");
        auto* width_lock=width->findChild<QAction*>("valueLock:side1_length");check(width_lock,"Width lock action missing");
        width_lock->trigger();check(!width->isReadOnly(),"Width did not unlock");width->setValue(81.5);width_lock->trigger();
        edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(parameters().at("parameters")["sides"][1]["length"]==81.5 && window.parameter_value_locked(feature_id,"parameter:side1_length").value_or(false),
            "Unlock, edit and relock in one GUI OK failed");
        precise_patch["arguments"]["parameters"]["sides"][1]["length"]=82;
        check(window.execute_console_command(QString::fromStdString(precise_patch.dump())).code=="value_locked",
            "Command bypassed GUI-restored lock");
        run("undo");check(parameters().at("parameters")["sides"][1]["length"]==80.123456789,"Undo lost precise locked width");
        run("redo");run("save");
        const commands::Json placement_patch = {{"command", "placement.set"},
            {"arguments", {{"object", feature_id}, {"values", {{"x", 17.25}, {"rotation_z", 25}}}}}};
        run(QString::fromStdString(placement_patch.dump()));
        edit = edit_box();
        QDoubleSpinBox* placement_x = nullptr;
        for (auto* field : edit->findChildren<QDoubleSpinBox*>("primitiveTranslation"))
            if (field->findChild<QAction*>("valueLock:placement:x")) placement_x = field;
        check(placement_x && std::abs(placement_x->value() - 17.25) < 1e-8,
            "Properties did not consume CLI placement");
        check(window.execute_console_command(QString::fromStdString(placement_patch.dump())).code == "editing_in_progress",
            "Placement command overwrote pending Properties");
        edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click(); flush();
        run("undo");
        const auto placement_read = run(QString::fromStdString("placement.get " + feature_id)).data;
        check(placement_read.at("placement").at("x") == 0, "Placement Undo did not restore GUI model");
        const auto component_menu_action=[&](const std::string& container,const char* node_kind,const char* role,const char* action_name) {
            QTreeWidgetItem* item=nullptr;
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==container&&
                (*it)->data(0,Qt::UserRole+3).toString()==node_kind&&(*it)->data(0,Qt::UserRole+5).toString()==role){item=*it;break;}
            check(item,"Opening component missing from Tree");model_tree->clearSelection();model_tree->setCurrentItem(item);item->setSelected(true);model_tree->scrollToItem(item);flush();
            bool invoked=false;QString issue;QStringList offered;QTimer messages;messages.setInterval(10);
            QObject::connect(&messages,&QTimer::timeout,[&]{if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){issue=box->text();box->accept();}});
            QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,[&]{if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget()))menu->close();});
            messages.start();timeout.start(8000);
            QTimer::singleShot(0,&window,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* action:menu->actions())offered.append(action->objectName()+":"+action->text());
                if(!action_name){invoked=true;menu->close();return;}
                for(auto* action:menu->actions())if(action->objectName()==action_name){invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;}menu->close();});
            const auto menu_position=model_tree->visualItemRect(item).center();
            check(model_tree->itemAt(menu_position)==item,"Context menu row is not visible");
            model_tree->customContextMenuRequested(menu_position);messages.stop();timeout.stop();flush();
            if(!invoked||!issue.isEmpty())throw std::runtime_error(std::string("Tree context menu failed: ")+(action_name?action_name:"dismiss")+"; offered="+offered.join(", ").toStdString()+"; issue="+issue.toStdString());
        };
        {
            run(QString::fromStdString("new part "+stem+"-native-hole"));zima::test::gui_rectangular_profile(window,40,40,40);
            commands::Json create={{"command","hole.create"},{"arguments",{{"diameter_mm",10},{"bore_length_mm",10.123456789},{"placement",{{"z",-20}}}}}};
            const auto made=run(QString::fromStdString(create.dump())).data;const auto id=made.at("container").get<std::string>();flush();
            const auto open_hole=[&]() -> QDialog* {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&
                    (*it)->data(0,Qt::UserRole+3).toString()=="part-container"){item=*it;break;}
                check(item,"CLI Hole absent from tree");window.show_tree_item_properties(item);flush();
                for(auto* d:window.findChildren<QDialog*>())if(d->isVisible()&&d->findChild<QDoubleSpinBox*>("holeDiameter"))return d;
                throw std::runtime_error("Hole properties did not open");
            };
            auto* dialog=open_hole();dialog->findChild<QDoubleSpinBox*>("holeDiameter")->setValue(8);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run(QString::fromStdString("hole.get "+id)).data.at("diameter_mm")==10,"Hole Cancel committed draft");
            dialog=open_hole();dialog->findChild<QDoubleSpinBox*>("holeDiameter")->setValue(8);
            dialog->findChild<QDoubleSpinBox*>("holeEntranceChamfer")->setValue(1);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto changed=run(QString::fromStdString("hole.get "+id)).data;
            check(changed.at("diameter_mm")==8&&changed.at("bore_length_mm")==10.123456789,"GUI Hole edit rounded untouched depth");
            check(changed.at("bore_circle")==made.at("bore_circle"),"GUI Hole edit changed the circle identity");
            dialog=open_hole();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(run(QString::fromStdString("hole.get "+id)).data.at("revision")==changed.at("revision"),"Unchanged Hole OK created history");
            run("undo");check(run(QString::fromStdString("hole.get "+id)).data.at("diameter_mm")==10,"GUI Hole did not Undo in one step");
            run("redo");run("save");
            std::vector<kernel::BodyResult> cache;
            const auto saved=zima::test::load_part_with_properties(directory/(stem+"-native-hole.prtz"),&cache);
            check(std::abs(cache.back().volume-(64000-std::acos(-1.0)*(16*10.123456789+4+1.0/3)))<1e-5,"GUI Hole saved wrong bore/chamfer volume");
            const auto targets=commands::Json::array({commands::Json{{"owner",saved.document_id+":origin"},{"key","origin:plane:xy"},{"label","Origin XY"}}});
            const commands::Json target_patch={{"command","hole.set"},{"arguments",{{"container",id},{"bore_end","up_to"},{"bore_targets",targets}}}};
            const auto targeted=run(QString::fromStdString(target_patch.dump())).data;dialog=open_hole();
            check(dialog->findChild<QComboBox*>("holeBoreEnd")->currentData()=="up_to"&&dialog->findChild<QLineEdit*>("holeBoreEndTarget")->text()=="Origin XY",
                "GUI Hole did not consume the CLI original end reference");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto target_after=run(QString::fromStdString("hole.get "+id)).data;
            check(target_after.at("revision")==targeted.at("revision")&&target_after.at("bore_targets")==targeted.at("bore_targets"),
                "Unchanged GUI Hole target lost identity or added history");
            run("save");const auto target_saved=zima::test::load_part_with_properties(directory/(stem+"-native-hole.prtz"),&cache);
            check(std::abs(cache.back().volume-(64000-std::acos(-1.0)*(320+4+1.0/3)))<1e-5&&
                target_saved.history.back().hole.circle_id==saved.history.back().hole.circle_id,"GUI Hole target changed its profile or depth");
            const auto hole_command=[&](const char* command,commands::Json args){return run(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump())).data;};
            hole_command("hole.set",{{"container",id},{"type","metric"},{"thread_diameter_mm",10},{"thread_pitch_mm",1.5},{"thread_length_mm",8}});flush();
            const auto thread_components=hole_command("hole.components",{{"container",id}});
            check(thread_components.at("items").back().at("role")=="thread","GUI Hole query omitted thread row");
            const auto removed=hole_command("hole.component.remove",{{"container",id},{"role","thread"}});flush();
            check(removed.at("changed")==true&&removed.at("body_calculated")==false&&!removed.at("thread_enabled").get<bool>(),"GUI console did not remove derived thread wire");
            dialog=open_hole();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("undo");flush();
            component_menu_action(id,"part-hole-component","thread","deleteHoleThread");run("save");
            const auto without_thread=zima::test::load_part_with_properties(directory/(stem+"-native-hole.prtz"),&cache);
            check(!without_thread.find_container(id)->hole.thread_enabled&&without_thread.hole_thread_edges(*without_thread.find_container(id)).empty()&&without_thread.find_container(id)->hole.circle_id==saved.history.back().hole.circle_id,"GUI Hole removal lost native identity or retained wire");
            check(std::abs(cache.back().volume-(64000-std::acos(-1.0)*(320+4+1.0/3)))<1e-5,"GUI Hole thread removal changed bore volume");
            run("undo");check(hole_command("hole.get",{{"container",id}}).at("thread_enabled")==true,"GUI Hole thread removal did not Undo");

        }
        {
            run(QString::fromStdString("new part "+stem+"-appearance"));zima::test::gui_rectangular_profile(window,40,40,40);
            commands::Json set={{"command","appearance.set"},{"arguments",{{"style",{{"color","#2288CC"},{"roughness",.123456789},{"metallic",.456789123}}}}}};
            run(QString::fromStdString(set.dump()));flush();const auto initial=run("appearance.get").data;
            auto* action=window.findChild<QAction*>("customBodyColorAction");check(action&&action->isEnabled(),"Appearance action missing");
            const auto open_appearance=[&]() {
                action->trigger();flush();auto* dialog=window.findChild<QDialog*>("bodyColorPropertiesDialog");
                check(dialog&&dialog->isVisible(),"Appearance properties did not open");return dialog;
            };
            const auto color=[&](QDialog* dialog,const QString& text) {
                auto* field=dialog->findChild<QLineEdit*>("appearanceColor");check(field,"Appearance color input missing");field->setText(text);
                check(QMetaObject::invokeMethod(field,"textEdited",Qt::DirectConnection,Q_ARG(QString,text)),"Appearance color event failed");flush();
            };
            auto* dialog=open_appearance();color(dialog,"#BB6633");
            check(window.execute_console_command(QString::fromStdString(set.dump())).code=="editing_in_progress","Console overwrote appearance preview");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run("appearance.get").data==initial,"Appearance Cancel changed stored style");
            dialog=open_appearance();color(dialog,"#BB6633");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto edited=run("appearance.get").data;
            check(QColor(QString::fromStdString(edited.at("style").at("color").get<std::string>()))==QColor("#BB6633")&&
                edited.at("style").at("roughness")==.123456789&&edited.at("style").at("metallic")==.456789123,"GUI color edit rounded untouched style parameters");
            dialog=open_appearance();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(run("appearance.get").data.at("revision")==edited.at("revision"),"Unchanged appearance OK added history");
            run("undo");check(run("appearance.get").data.at("style")==initial.at("style"),"Appearance GUI edit did not undo once");
            run("redo");run("save");
            const auto saved=zima::test::load_part_with_properties(directory/(stem+"-appearance.prtz"));
            check(QColor(QString::fromStdString(saved.appearance.bodies.at(saved.body_history.active_body_id()).color))==QColor("#BB6633"),"GUI appearance did not persist");
        }
        commands::Json restore_box={{"command","open"},{"arguments",{{"path",path.generic_string()}}}};
        run(QString::fromStdString(restore_box.dump()));flush();
        const auto missing=(directory/(stem+"-missing.prtz")).generic_string();
        commands::Json open={{"command","open"},{"arguments",{{"path",missing}}}};
        check(!window.execute_console_command(QString::fromStdString(open.dump())).ok,"Missing file reported success");
        check(QApplication::activeModalWidget()==nullptr,"Command error opened a modal message box");
        run(QString::fromStdString("new part "+stem+"-io-error"));
        const auto other_id=run("context").data.at("active_document");
        run(QString::fromStdString("tree "+id));
        check(run("context").data.at("active_document")==other_id,"Reading inactive model switched GUI context");
        const auto blocked=directory/(stem+"-io-error.prtz");std::filesystem::create_directory(blocked);
        const auto failed_save=window.execute_console_command("save");std::filesystem::remove(blocked);
        check(!failed_save.ok && QApplication::activeModalWidget()==nullptr,"I/O error reported success or blocked on a dialog");
        open["arguments"]["path"]=path.generic_string();run(QString::fromStdString(open.dump()));flush();
        commands::Json activate={{"command","activate"},{"arguments",{{"document",other_id}}}};
        run(QString::fromStdString(activate.dump()));flush();
        check(run("context").data.at("active_document")==other_id,"Command activation did not switch GUI");
        check(window.execute_console_command("close").code=="unsaved_changes" && QApplication::activeModalWidget()==nullptr,"Unsafe close was accepted or opened a dialog");
        run(R"({"command":"close","arguments":{"discard":true}})");flush();
        activate["arguments"]["document"]=id;run(QString::fromStdString(activate.dump()));flush();
        const auto copy_path=directory/(stem+"-copy.prtz");
        commands::Json copy_command={{"command","save_as"},{"arguments",{{"path",copy_path.generic_string()}}}};
        run(QString::fromStdString(copy_command.dump()));flush();
        check(zima::test::load_part_with_properties(copy_path).document_id!=id && run("context").data.at("active_document")==id,"GUI console copy altered original identity/context");
        run(QString::fromStdString("new drawing "+stem+"-drawing"));flush();
        const auto drawing_id=run("context").data.at("active_document");
        run("save");flush();
        check(run("documents").data.back().at("dirty")==false,"Displaying saved Drawing made it dirty");
        auto* add_sheet=window.findChild<QAction*>("addDrawingSheetAction");check(add_sheet,"Drawing sheet action missing");
        add_sheet->trigger();flush();
        check(run("documents").data.back().at("dirty")==true,"GUI sheet edit was not tracked by command host");
        check(window.execute_console_command("close").code=="unsaved_changes","GUI drawing edit was discarded");
        const auto drawing_sheets=run("drawing.sheet.list").data.at("items");check(drawing_sheets.size()==2,"GUI sheet creation did not use shared model");
        const auto sheet_id=drawing_sheets[1].at("sheet").get<std::string>();
        const auto drawing_run=[&](const char* command,commands::Json args){return run(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump()));};
        drawing_run("drawing.sheet.set",{{"sheet",sheet_id},{"scale",2},{"locale","de"}});flush();
        check(window.findChild<QDoubleSpinBox*>("drawingSheetScaleNumerator")->value()==2 && window.findChild<QDoubleSpinBox*>("drawingSheetScaleDenominator")->value()==1,"Enlarged sheet scale was displayed incorrectly");
        auto* edit_sheet=window.findChild<QAction*>("editDrawingSheetAction");check(edit_sheet,"Sheet properties action missing");edit_sheet->trigger();flush();
        auto* sheet_dialog=window.findChild<QDialog*>("drawingSheetProperties");check(sheet_dialog,"Shared sheet properties dialog missing");
        auto* language=sheet_dialog->findChild<QComboBox*>("drawingSheetLanguage");check(language && language->currentText()=="de","Sheet dialog did not read CLI settings");
        language->setCurrentText("");sheet_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.findChild<QDialog*>("drawingSheetProperties") && window.execute_console_command("undo").code=="editing_in_progress","Invalid sheet properties closed or allowed a conflicting history edit");
        language->setCurrentText("fr");sheet_dialog->findChild<QDoubleSpinBox*>("drawingSheetScale")->setValue(.5);
        sheet_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("drawingSheetProperties") && drawing_run("drawing.sheet.get",{{"sheet",sheet_id}}).data.at("scale")==.5,"Sheet GUI did not commit shared properties");
        auto* drawing_undo=window.findChild<QAction*>("undoAction");check(drawing_undo && drawing_undo->isEnabled(),"Drawing GUI Undo remained disabled");drawing_undo->trigger();flush();
        check(drawing_run("drawing.sheet.get",{{"sheet",sheet_id}}).data.at("locale")=="de","Drawing GUI Undo did not restore properties");run("redo");
        edit_sheet->trigger();flush();sheet_dialog=window.findChild<QDialog*>("drawingSheetProperties");sheet_dialog->findChild<QComboBox*>("drawingSheetLanguage")->setCurrentText("ru");
        sheet_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(drawing_run("drawing.sheet.get",{{"sheet",sheet_id}}).data.at("locale")=="fr","Sheet Cancel committed pending values");
        drawing_run("drawing.sheet.delete",{{"sheet",sheet_id}});run("undo");check(run("drawing.sheet.list").data.at("items").size()==2,"Sheet deletion Undo did not restore GUI hierarchy");
        run("save");run("close");flush();
        run(QString::fromStdString(activate.dump()));flush();
        run(QString::fromStdString("new part "+stem+"-bodies"));
        const auto base_body=zima::test::gui_rectangular_profile(window,10,10,10).data.at("body").get<std::string>();
        const auto tool_body=run("body.create Tool").data.at("body").get<std::string>();
        const auto tool_feature=zima::test::gui_rectangular_profile(window,4,4,4).data.at("container").get<std::string>();flush();
        view->confirm_container(tool_feature);check(view->confirmed_candidate().has_value(),"Body activation fixture has no confirmed selection");
        const auto selection_before_reference=run("context").data.at("selection");
        const auto offered_faces=run(QString::fromStdString("reference.list "+tool_feature+" face")).data;
        check(offered_faces.at("total")==12,"GUI console lost original reference faces");
        commands::Json read_reference={{"command","reference.get"},{"arguments",offered_faces.at("items")[0]}};
        const auto read_face=run(QString::fromStdString(read_reference.dump())).data;flush();
        check(read_face.at("surface").at("kind")=="plane" && run("context").data.at("selection")==selection_before_reference &&
            view->confirmed_candidate().has_value(),"Reference query altered GUI confirmation or lost original surface");
        run(QString::fromStdString("body.activate "+base_body));flush();
        check(!view->confirmed_candidate() && run("context").data.at("selection").is_null(),"Body command activation kept a stale confirmed selection");
        run(QString::fromStdString("body.activate "+tool_body));flush();
        const auto edit_object=[&](const std::string& object_id,const char* kind) {
            QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==object_id && (*it)->data(0,Qt::UserRole+3).toString()==kind){row=*it;break;}
            check(row,"Body command result missing from GUI tree");window.show_tree_item_properties(row);flush();
        };
        const auto visible_properties=[&](const char* field) {
            for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible() && dialog->findChild<QWidget*>(field))return dialog;
            return static_cast<QDialog*>(nullptr);
        };
        edit_object(tool_body,"part-body");properties=visible_properties("bodyName");check(properties,"Body Properties missing");
        properties->findChild<QLineEdit*>("bodyName")->setText("Pending tool");
        check(window.execute_console_command("body.create forbidden").code=="editing_in_progress","Body command overwrote pending Properties");
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run(QString::fromStdString("body.get "+tool_body)).data.at("name")=="Tool","Body Cancel committed pending name");
        edit_object(tool_body,"part-body");properties=visible_properties("bodyName");properties->findChild<QLineEdit*>("bodyName")->setText("GUI tool");
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(run(QString::fromStdString("body.get "+tool_body)).data.at("name")=="GUI tool","GUI Body properties did not reach command model");
        run("undo");check(run(QString::fromStdString("body.get "+tool_body)).data.at("name")=="Tool","Body edit lost shared Undo");run("redo");
        const auto base_origin=run(QString::fromStdString("body.get "+base_body)).data.at("origin").get<std::string>();
        const commands::Json body_reference={{"command","body.reference.set"},{"arguments",{{"body",tool_body},{"index",0},{"reference",{{"owner",base_origin},{"key","origin:plane:xy"}}},{"offset_mm",7}}}};
        run(QString::fromStdString(body_reference.dump()));edit_object(tool_body,"part-body");properties=visible_properties("bodyName");check(properties,"Referenced Body Properties missing");
        auto* body_reference_table=properties->findChild<QTableWidget*>("bodyReferenceTable");check(body_reference_table,"Body reference table missing");
        auto* body_offset=qobject_cast<QDoubleSpinBox*>(body_reference_table->cellWidget(0,3));check(body_offset&&std::abs(body_offset->value()-7)<1e-8,"Body Properties did not consume CLI reference offset");
        check(window.execute_console_command(QString::fromStdString(body_reference.dump())).code=="editing_in_progress","Body reference overwrote pending Properties");
        body_offset->setValue(9);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        const auto body_reference_read=run(QString::fromStdString("body.get "+tool_body)).data.at("placement");
        check(body_reference_read.at("z")==9&&body_reference_read.at("references")[0].at("owner_id")==base_origin,"GUI Body reference edit lost CLI source or offset");
        run("undo");check(run(QString::fromStdString("body.get "+tool_body)).data.at("placement").at("z")==7,"GUI Body reference Undo lost command value");
        run("undo");check(run(QString::fromStdString("body.get "+tool_body)).data.at("placement").at("z")==0,"Body reference Undo did not restore original attachment");
        const auto boolean=run(QString::fromStdString("body.boolean.create subtract "+base_body+" "+tool_body)).data.at("boolean").get<std::string>();flush();
        edit_object(boolean,"part-body-boolean");properties=visible_properties("bodyBooleanOperation");check(properties,"Body Boolean Properties missing");
        auto* boolean_mode=properties->findChild<QComboBox*>("bodyBooleanOperation");
        boolean_mode->setCurrentIndex(boolean_mode->findData(static_cast<int>(kernel::BodyCombination::Intersect)));
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(run(QString::fromStdString("body.boolean.get "+boolean)).data.at("operation")=="intersect","GUI Boolean properties did not reach command model");
        run("save");std::vector<kernel::BodyResult> body_cache;
        const auto body_document=zima::test::load_part_with_properties(directory/(stem+"-bodies.prtz"),&body_cache);
        check(body_document.body_history.find_boolean(boolean) && !body_cache.empty() && std::abs(body_cache.back().volume-64)<1e-6,"GUI Boolean edit saved the wrong volume");
        run(QString::fromStdString("new part "+stem+"-history"));
        const auto history_first=zima::test::gui_rectangular_profile(window,10,10,10).data.at("container").get<std::string>();
        const auto history_second=zima::test::gui_rectangular_profile(window,4,4,4).data.at("container").get<std::string>();flush();
        auto* history_tree=dynamic_cast<HistoryTreeWidget*>(model_tree);check(history_tree,"History widget missing");
        const auto history_row=[&](const std::string& object) {
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==object && (*it)->data(0,Qt::UserRole+3).toString()=="part-container")return *it;
            return static_cast<QTreeWidgetItem*>(nullptr);
        };
        auto* moving=history_row(history_second);check(moving && history_tree->reorder_enabled(moving),"History drag not enabled");
        const auto history_revision=run("history.list").data.at("revision");
        check(history_tree->reorder_requested(moving,QString::fromStdString(history_first),false),"GUI drag dependency check failed");
        check(run("history.list").data.at("revision")==history_revision,"GUI drag preview committed history");
        check(history_tree->reorder_requested(moving,QString::fromStdString(history_first),true),"GUI history move failed");flush();
        check(run("history.list").data.at("items")[0].at("object")==history_second,"GUI history move diverged from command model");
        history_tree->history_cursor_moved(0);flush();check(run("history.list").data.at("cursor")==0,"GUI history cursor diverged");
        history_tree->history_cursor_moved(2);flush();
        const auto history_menu=[&](const std::string& object,const char* action_name,bool confirm) {
            auto* row=history_row(object);check(row,"History menu target missing");
            for(auto* parent=row->parent();parent;parent=parent->parent())model_tree->expandItem(parent);
            model_tree->scrollToItem(row);model_tree->clearSelection();model_tree->setCurrentItem(row);row->setSelected(true);
            bool invoked=false;
            QTimer::singleShot(0,&window,[&] {
                auto* menu=window.findChild<QMenu*>("partHistoryMenu");if(!menu)return;
                auto* action=menu->findChild<QAction*>(action_name);if(!action){menu->close();return;}
                if(confirm)QTimer::singleShot(0,&window,[&]{
                    if(auto* confirmation=window.findChild<QDialog*>("deleteHistoryDialog");confirmation&&confirmation->isVisible())
                        confirmation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                });
                invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
            });
            model_tree->customContextMenuRequested(model_tree->visualItemRect(row).center());flush();check(invoked,"History context action missing");
        };
        history_menu(history_first,"suppressHistoryObject",false);
        check(run("history.list").data.at("items")[1].at("suppressed")==true,"GUI suppression diverged from commands");
        run("save");std::vector<kernel::BodyResult> history_cache;
        static_cast<void>(zima::test::load_part_with_properties(directory/(stem+"-history.prtz"),&history_cache));
        check(!history_cache.empty() && std::abs(history_cache.back().volume-64)<1e-6,"GUI suppression calculated wrong volume");
        run("undo");history_menu(history_second,"deleteHistoryObject",true);
        check(run("history.list").data.at("items").size()==1 && run("history.list").data.at("items")[0].at("object")==history_first,"GUI deletion diverged from commands");
        run("undo");check(run("history.list").data.at("items").size()==2,"GUI history deletion lost shared Undo");
        run(QString::fromStdString("new part "+stem+"-sketch"));
        auto* sketch_action=window.findChild<QAction*>("sketchAction");check(sketch_action && sketch_action->isEnabled(),"Sketch GUI action unavailable");
        sketch_action->trigger();flush();properties=visible_properties("sketchName");check(properties,"Sketch Properties missing");
        properties->findChild<QLineEdit*>("sketchName")->setText("GUI profile");
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(run("sketch.list").data.at("items")[0].at("name")=="GUI profile","GUI Sketch creation did not reach shared insertion");
        const auto projection_box=zima::test::gui_rectangular_profile(window,10,10,10).data.at("container").get<std::string>();
        const auto command_sketch=run("sketch.create Profile XY").data.at("sketch").get<std::string>();
        commands::Json projected_reference=commands::Json::object();
        const auto projection_sources=run(QString::fromStdString(commands::Json{{"command","reference.list"},{"arguments",{{"kind","edge"},{"owner",projection_box}}}}.dump())).data.at("items");
        for(const auto& source:projection_sources) {
            // The two authored sides also expose their original internal rims.
            // Profile projection needs an edge on the actual calculated body.
            if(source.at("key").get<std::string>().starts_with("start:"))continue;
            const auto source_data=run(QString::fromStdString(commands::Json{{"command","reference.get"},{"arguments",source}}.dump())).data;
            const auto& points=source_data.at("segments")[0].at("points");
            if(points.size()<2 || std::hypot(points.front()[0].get<double>()-points.back()[0].get<double>(),points.front()[1].get<double>()-points.back()[1].get<double>())<1)continue;
            projected_reference=source;break;
        }
        check(!projected_reference.empty(),"GUI projection fixture has no original edge");projected_reference["sketch"]=command_sketch;projected_reference["profile"]=true;
        run(QString::fromStdString(commands::Json{{"command","sketch.reference.create"},{"arguments",projected_reference}}.dump()));flush();
        commands::Json circle_command={{"command","sketch.circle.create"},{"arguments",{{"sketch",command_sketch},{"center",{0,0}},{"radius_mm",8}}}};
        run(QString::fromStdString(circle_command.dump()));flush();
        check(run(QString::fromStdString("sketch.get "+command_sketch)).data.at("counts").at("circles")==1,"Console Sketch geometry did not reach GUI document");
        run("undo");check(run(QString::fromStdString("sketch.get "+command_sketch)).data.at("counts").at("circles")==0,"GUI console Sketch Undo failed");run("redo");
        const auto sketch_geometry=run(QString::fromStdString("sketch.entities "+command_sketch)).data.at("items");std::string circle_id;
        for(const auto& item:sketch_geometry)if(item.at("kind")=="circle")circle_id=item.at("id").get<std::string>();
        commands::Json offset_command={{"command","sketch.offset.create"},{"arguments",{{"sketch",command_sketch},{"source",circle_id},{"distance_mm",1}}}};
        const auto offset_id=run(QString::fromStdString(offset_command.dump())).data.at("geometry").get<std::string>();flush();
        check(run(QString::fromStdString("sketch.offset.get "+command_sketch+" "+offset_id)).data.at("source")==circle_id,"GUI console offset lost native source");
        commands::Json relation_line_command={{"command","sketch.segment.create"},{"arguments",{{"sketch",command_sketch},{"first",{30,40}},{"second",{40,42}}}}};
        const auto relation_line=run(QString::fromStdString(relation_line_command.dump())).data.at("geometry").get<std::string>();
        commands::Json relation_command={{"command","sketch.constraint.create"},{"arguments",{{"sketch",command_sketch},{"kind","horizontal"},{"geometry",{relation_line}}}}};
        run(QString::fromStdString(relation_command.dump()));flush();
        check(run(QString::fromStdString("sketch.solve_status "+command_sketch)).data.at("maximum_residual").get<double>()<1e-6,"GUI console relation did not solve");
        commands::Json dimension_command={{"command","sketch.dimension.create"},{"arguments",{{"sketch",command_sketch},{"kind","radius"},{"geometry",{circle_id}},{"value",10},{"locked",true},{"layout",{{"text_along",3}}}}}};
        const auto dimension_id=run(QString::fromStdString(dimension_command.dump())).data.at("dimension").get<std::string>();flush();
        const auto dimension_query=QString::fromStdString("sketch.dimension.get "+command_sketch+" "+dimension_id);
        check(run(dimension_query).data.at("value")==10 && run(dimension_query).data.at("document_layout").at("text_along")==3,"Console dimension did not reach GUI document");
        run("undo");check(run(QString::fromStdString("sketch.get "+command_sketch)).data.at("counts").at("dimensions")==0,"GUI console dimension Undo failed");run("redo");
        commands::Json text_command={{"command","sketch.text.create"},{"arguments",{{"sketch",command_sketch},{"value","ZIMA"},{"position",{40,40}},{"height_mm",2},{"modeling_geometry",false}}}};
        const auto text_id=run(QString::fromStdString(text_command.dump())).data.at("text").get<std::string>();flush();
        check(run(QString::fromStdString("sketch.text.get "+command_sketch+" "+text_id)).data.at("contour_count").get<int>()>0,"Console did not create native text outlines");
        commands::Json spline_command={{"command","sketch.bspline.create"},{"arguments",{{"sketch",command_sketch},{"points",{{50,0},{53,8},{57,-3},{60,0}}},{"degree",3}}}};
        const auto spline_id=run(QString::fromStdString(spline_command.dump())).data.at("geometry").get<std::string>();
        commands::Json spline_patch={{"command","sketch.bspline.set"},{"arguments",{{"sketch",command_sketch},{"geometry",spline_id},{"points",{{50,0},{53,10},{57,2},{60,0}}}}}};
        run(QString::fromStdString(spline_patch.dump()));flush();
        check(run(QString::fromStdString("sketch.bspline.get "+command_sketch+" "+spline_id)).data.at("points")[1][1]==10,"Console spline edit did not reach document");
        run("save");const auto saved_sketch=zima::test::load_part_with_properties(directory/(stem+"-sketch.prtz"));
        check(saved_sketch.sketches.back().id==command_sketch && saved_sketch.sketches.back().circles.front().radius==10 && saved_sketch.sketches.back().dimensions.front().locked && saved_sketch.dimension_layouts.back().layout.text_along==3,"GUI console did not persist native Sketch");
        check(saved_sketch.sketches.back().texts.size()==1 && saved_sketch.sketches.back().texts.front().value=="ZIMA","Console did not persist native text");
        const auto& projected=saved_sketch.sketches.back();
        check(projected.external_references.size()==4 && projected.import_blocks.empty() &&
            !projected.segments.empty(),"Console did not persist the linked native segment, endpoints and exact midpoint");
        for(const auto kind:{sketcher::ExternalReferenceKind::Edge,sketcher::ExternalReferenceKind::EdgeStart,
                sketcher::ExternalReferenceKind::EdgeEnd,sketcher::ExternalReferenceKind::EdgeMidpoint}) {
            const auto reference=std::ranges::find(projected.external_references,kind,&sketcher::SketchExternalReference::kind);
            check(reference!=projected.external_references.end() && !reference->broken &&
                reference->source_owner_id==projected_reference.at("owner").get<std::string>() &&
                reference->source_semantic_key==projected_reference.at("key").get<std::string>(),
                "Console projection lost the persisted source or an endpoint/midpoint identity");
        }
        auto dxf_profile=sketcher::Sketch::create_default();static_cast<void>(dxf_profile.add_rectangle(0,0,12,6));
        const auto dxf_source=directory/std::filesystem::path(u8"obrys konzole.dxf");interchange::export_dxf(dxf_source,dxf_profile);
        commands::Json dxf_import={{"command","import.dxf"},{"arguments",{{"path",document::path_to_utf8(dxf_source)}}}};
        const auto dxf_result=run(QString::fromStdString(dxf_import.dump())).data;flush();
        check(dxf_result.at("imported_entities")==4 && !dxf_result.at("body_calculated").get<bool>(),"Console import did not use the DXF transaction");
        const auto verify_dxf_tree_icons=[&] {
            auto* import_tree=window.findChild<QTreeWidget*>("documentTree");
            check(import_tree,"DXF import Tree missing");
            QTreeWidgetItem* geometry_row=nullptr;
            const auto imported_sketch=dxf_result.at("sketch").get<std::string>();
            for(QTreeWidgetItemIterator it(import_tree);*it;++it)
                if((*it)->data(0,Qt::UserRole+3)=="part-sketch"&&
                        (*it)->data(0,Qt::UserRole).toString().toStdString()==imported_sketch) {
                    geometry_row=*it;break;
                }
            check(geometry_row&&geometry_row->parent(),"DXF geometry lost its imported container");
            const auto icon=[](const QIcon& value){return value.pixmap(24,24).toImage();};
            check(icon(geometry_row->parent()->icon(0))==icon(resource_tree_icon("import-dxf")),
                "DXF container does not show its format badge");
            check(icon(geometry_row->icon(0))==icon(resource_icon("geometry"))&&
                    icon(geometry_row->icon(0))!=icon(geometry_row->parent()->icon(0)),
                "DXF child does not show a distinct geometry icon");
        };
        verify_dxf_tree_icons();
        const auto before_menu_import=run("sketch.list").data.at("total").get<int>();
        auto* import_action=window.findChild<QAction*>("importDocumentAction");check(import_action,"Import menu action missing");
        auto menu_import_source=dxf_source;
        bool chosen=false, timed_out=false;QTimer choose_import;choose_import.setInterval(50);
        QObject::connect(&choose_import,&QTimer::timeout,[&]{
            if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                if (!chosen) {
                    const auto absolute=std::filesystem::absolute(menu_import_source);
                    dialog->setDirectory(QString::fromStdString(document::path_to_utf8(absolute.parent_path())));
                    dialog->selectFile(QString::fromStdString(document::path_to_utf8(absolute.filename())));
                    chosen=true;
                    return; // Let QFileSystemModel populate the chosen directory first.
                }
                // A visible QFileDialog with a proxy model can discard selectFile()
                // while its directory loads. Enter the path in the same field as a user.
                if (auto* filename=dialog->findChild<QLineEdit*>("fileNameEdit"))
                    filename->setText(QString::fromStdString(document::path_to_utf8(std::filesystem::absolute(menu_import_source))));
                std::cout<<"Import chooser: "<<dialog->selectedFiles().join(" | ").toStdString()<<'\n';
                QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);
            } else if (auto* message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                std::cout<<"Import menu message: "<<message->text().toStdString()<<'\n';
                message->accept();
            }
        });
        QTimer import_timeout;import_timeout.setSingleShot(true);
        QObject::connect(&import_timeout,&QTimer::timeout,[&]{timed_out=true;if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});
        choose_import.start();import_timeout.start(10000);import_action->trigger();choose_import.stop();import_timeout.stop();flush();
        const auto after_menu_import=run("sketch.list").data.at("total").get<int>();
        std::cout<<"Menu import result: selected="<<chosen<<", timeout="<<timed_out<<", sketches="<<before_menu_import<<" -> "<<after_menu_import<<'\n';
        check(chosen && !timed_out && after_menu_import==before_menu_import+1,"Menu import did not use the shared model transaction");
        verify_dxf_tree_icons();
        const auto exported_profile=directory/(stem+"-export.dxf");
        commands::Json export_dxf={{"command","export.dxf"},{"arguments",{{"path",document::path_to_utf8(exported_profile)},{"sketch",dxf_result.at("sketch")}}}};
        check(run(QString::fromStdString(export_dxf.dump())).data.at("model_changed")==false && std::filesystem::file_size(exported_profile)>0,"Console export did not write its model snapshot");
        const auto exported_model=std::filesystem::absolute(directory/(stem+"-menu.step"));
        auto menu_export_target=exported_model;QString menu_export_filter="STEP (*.step *.stp)";
        auto* menu_export_action=window.findChild<QAction*>("exportDocumentAction");check(menu_export_action,"Export menu action missing");
        bool export_chosen=false,export_timed_out=false;QTimer choose_export;choose_export.setInterval(50);
        QObject::connect(&choose_export,&QTimer::timeout,[&]{
            if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                if(!export_chosen) {dialog->setDirectory(QString::fromStdString(document::path_to_utf8(menu_export_target.parent_path())));dialog->selectNameFilter(menu_export_filter);export_chosen=true;return;}
                if(auto* filename=dialog->findChild<QLineEdit*>("fileNameEdit"))filename->setText(QString::fromStdString(document::path_to_utf8(menu_export_target)));
                QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);
            } else if(auto* message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                std::cout<<"Export menu message: "<<message->text().toStdString()<<'\n';message->accept();
            }
        });
        QTimer export_timeout;export_timeout.setSingleShot(true);
        QObject::connect(&export_timeout,&QTimer::timeout,[&]{export_timed_out=true;if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});
        choose_export.start();export_timeout.start(10000);menu_export_action->trigger();choose_export.stop();export_timeout.stop();flush();
        check(export_chosen && !export_timed_out && std::filesystem::is_regular_file(exported_model) && std::filesystem::file_size(exported_model)>0,"Menu export did not publish a STEP model");
        menu_export_target=std::filesystem::absolute(directory/(stem+"-menu.iges"));menu_export_filter="IGES (*.igs *.iges)";
        export_chosen=false;export_timed_out=false;
        choose_export.start();export_timeout.start(10000);menu_export_action->trigger();choose_export.stop();export_timeout.stop();flush();
        check(export_chosen&&!export_timed_out&&std::filesystem::is_regular_file(menu_export_target)&&
            std::filesystem::file_size(menu_export_target)>0,"Menu export did not publish an IGES model");
        kernel::OcctKernel iges_export_kernel;
        const auto iges_exported=iges_export_kernel.import_iges(document::path_to_utf8(menu_export_target),"ui-iges-export",.1);
        check(iges_exported.volume>0&&iges_exported.calculation_errors.empty(),"GUI IGES export did not retain a solid");
        run("save");
        const auto nested_native=std::filesystem::absolute(directory/(stem+"-nested-stl.asmz"));
        const kernel::OcctKernel stl_kernel;test::nested_stl_fixture(stl_kernel,directory).save(nested_native);
        run(QString::fromStdString(commands::Json{{"command","open"},{"arguments",{{"path",document::path_to_utf8(nested_native)}}}}.dump()));
        menu_export_target=std::filesystem::absolute(directory/(stem+"-nested-menu.stl"));menu_export_filter="STL (*.stl)";
        export_chosen=false;export_timed_out=false;
        choose_export.start();export_timeout.start(10000);menu_export_action->trigger();choose_export.stop();export_timeout.stop();flush();
        check(export_chosen&&!export_timed_out,"Nested STL export menu timed out");test::check_nested_stl(menu_export_target);
        const auto curves_native=std::filesystem::absolute(directory/(stem+"-dxf-curves.prtz"));
        auto curves_part=document::PartDocument::create_default();curves_part.sketches.push_back(test::dxf_curve_fixture());curves_part.save(curves_native);
        run(QString::fromStdString(commands::Json{{"command","open"},{"arguments",{{"path",document::path_to_utf8(curves_native)}}}}.dump()));
        const auto curves_dxf=std::filesystem::absolute(directory/(stem+"-dxf-curves.dxf"));
        run(QString::fromStdString(commands::Json{{"command","export.dxf"},{"arguments",{{"path",document::path_to_utf8(curves_dxf)},{"sketch",curves_part.sketches.front().id}}}}.dump()));
        test::check_dxf_curves(curves_dxf);
        run(QString::fromStdString("new part "+stem+"-dxf-roundtrip"));menu_import_source=curves_dxf;chosen=false;timed_out=false;
        choose_import.start();import_timeout.start(10000);import_action->trigger();choose_import.stop();import_timeout.stop();flush();
        check(chosen&&!timed_out,"Exact DXF import menu did not finish");
        const auto imported_curve_sketch=run("sketch.list").data.at("items").back().at("sketch");
        const auto imported_curves_dxf=std::filesystem::absolute(directory/(stem+"-dxf-roundtrip.dxf"));
        run(QString::fromStdString(commands::Json{{"command","export.dxf"},{"arguments",{{"path",document::path_to_utf8(imported_curves_dxf)},{"sketch",imported_curve_sketch}}}}.dump()));
        test::check_dxf_curves(imported_curves_dxf);run("save");menu_import_source=dxf_source;

        const auto points_source=std::filesystem::absolute(directory/(stem+"-only-points.dxf"));test::write_dxf_points(points_source);
        run(QString::fromStdString("new part "+stem+"-dxf-points"));menu_import_source=points_source;chosen=false;timed_out=false;
        choose_import.start();import_timeout.start(10000);import_action->trigger();choose_import.stop();import_timeout.stop();flush();
        check(chosen&&!timed_out,"POINT-only DXF import menu did not finish");run("save");
        const auto points_file=directory/(stem+"-dxf-points.prtz");const auto points_before=zima::test::load_part_with_properties(points_file);
        check(points_before.sketches.back().points.size()==3&&points_before.sketches.back().import_blocks.size()==1&&points_before.sketches.back().import_blocks[0].geometry_ids.empty(),"GUI import lost POINT-only native block");
        run("undo");run("redo");run("save");
        check(zima::test::load_part_with_properties(points_file).sketches.back().serialized()==points_before.sketches.back().serialized(),"GUI POINT import Undo/Redo changed identities");menu_import_source=dxf_source;

        const auto splines_source=std::filesystem::absolute(directory/(stem+"-unclamped-splines.dxf"));test::write_unclamped_dxf(splines_source);
        run(QString::fromStdString("new part "+stem+"-dxf-splines"));menu_import_source=splines_source;chosen=false;timed_out=false;
        choose_import.start();import_timeout.start(10000);import_action->trigger();choose_import.stop();import_timeout.stop();flush();
        check(chosen&&!timed_out,"Unclamped DXF spline import menu did not finish");run("save");
        const auto splines_file=directory/(stem+"-dxf-splines.prtz");const auto splines_before=zima::test::load_part_with_properties(splines_file);test::check_unclamped_dxf_sketch(splines_before.sketches.back());
        run("undo");run("redo");run("save");check(zima::test::load_part_with_properties(splines_file).sketches.back().serialized()==splines_before.sketches.back().serialized(),"GUI spline import Undo/Redo changed native geometry");menu_import_source=dxf_source;

        const auto details_native=std::filesystem::absolute(directory/(stem+"-dxf-details.prtz"));
        auto details_part=document::PartDocument::create_default();details_part.sketches.push_back(test::dxf_detail_fixture());details_part.save(details_native);
        run(QString::fromStdString(commands::Json{{"command","open"},{"arguments",{{"path",document::path_to_utf8(details_native)}}}}.dump()));
        const auto details_dxf=std::filesystem::absolute(directory/(stem+"-dxf-details.dxf"));
        run(QString::fromStdString(commands::Json{{"command","export.dxf"},{"arguments",{{"path",document::path_to_utf8(details_dxf)},{"sketch",details_part.sketches.front().id}}}}.dump()));
        test::check_dxf_details(details_dxf,details_part.sketches.front());

        run(QString::fromStdString("new assembly "+stem+"-import-owner"));
        commands::Json assembly_import={{"command","import.step"},{"arguments",{{"path",document::path_to_utf8(exported_model)}}}};
        const auto assembly_result=run(QString::fromStdString(assembly_import.dump())).data;
        check(!assembly_result.at("parts").empty() && !assembly_result.at("occurrence").get<std::string>().empty(),"GUI console Assembly STEP import failed");
        chosen=false;timed_out=false;choose_import.start();import_timeout.start(10000);
        import_action->trigger();choose_import.stop();import_timeout.stop();flush();
        check(chosen && !timed_out,"Assembly menu import did not finish");run("save");
        const auto imported_owner=assembly::AssemblyDocument::load(directory/(stem+"-import-owner.asmz"));
        check(imported_owner.components.size()==2,"Assembly menu import did not add exactly one component");
        const auto imported_dxf_part=zima::test::load_part_with_properties(imported_owner.components.back().source_path);
        check(imported_dxf_part.sketches.back().segments.size()==4,"Assembly menu DXF did not preserve native geometry");
        run(QString::fromStdString("new part "+stem+"-metadata"));
        const auto json_run=[&](const char* command,commands::Json arguments) {return run(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));};
        const auto metadata_box=zima::test::gui_rectangular_profile(window,10,20,30).data.at("container").get<std::string>();
        const auto metadata_sketch=json_run("feature.get",{{"container",metadata_box}}).data.at("sketch");
        const auto metadata_entities=json_run("sketch.entities",{{"sketch",metadata_sketch}}).data.at("items");
        const auto metadata_segment=std::ranges::find_if(metadata_entities,[](const auto& item){return item.at("kind")=="segment";});
        check(metadata_segment!=metadata_entities.end(),"Metadata profile has no dimensionable segment");
        json_run("sketch.dimension.create",{{"sketch",metadata_sketch},{"kind","distance"},
            {"geometry",{metadata_segment->at("id")}},{"driving",false}});
        commands::Json metadata_parameters=commands::Json::array({{{"key","CLI_TEST"},{"values",{{"","before"}}}}});
        run(QString::fromStdString(commands::Json{{"command","document.parameters.set"},{"arguments",{{"parameters",metadata_parameters}}}}.dump()));
        auto* parameter_action=window.findChild<QAction*>("documentParametersAction");check(parameter_action,"Parameters action missing");
        parameter_action->trigger();flush();auto* parameter_dialog=window.findChild<QDialog*>("documentParametersDialog");
        auto* parameter_table=parameter_dialog?parameter_dialog->findChild<QTableWidget*>("documentParametersTable"):nullptr;
        check(parameter_table && parameter_table->rowCount()>=1 && parameter_table->item(0,1)->text()=="CLI_TEST","GUI did not read common parameter data");
        parameter_table->item(0,4)->setText("after GUI");parameter_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("documentParametersDialog") && run("document.parameters.get").data.at("parameters")[0].at("values").at("")=="after GUI","GUI parameter callback did not use shared transaction");
        parameter_action->trigger();flush();parameter_dialog=window.findChild<QDialog*>("documentParametersDialog");
        parameter_dialog->findChild<QTableWidget*>("documentParametersTable")->item(0,4)->setText("cancelled");
        parameter_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run("document.parameters.get").data.at("parameters")[0].at("values").at("")=="after GUI","Parameter Cancel committed pending values");
        auto* settings_action=window.findChild<QAction*>("fileSettingsAction");check(settings_action,"File settings action missing");settings_action->trigger();flush();
        auto* settings_dialog=window.findChild<QDialog*>("fileSettingsDialog");check(settings_dialog,"File settings dialog missing");
        settings_dialog->findChild<QComboBox*>("fileUnitLength")->setCurrentText("cm");
        settings_dialog->findChild<QDoubleSpinBox*>("filePrecisionmesh_deflection")->setValue(2);
        settings_dialog->findChild<QSpinBox*>("filePrecisiondecimal_places")->setValue(6);
        settings_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        const auto metadata_settings=run("document.settings.get").data;
        check(!window.findChild<QDialog*>("fileSettingsDialog") && metadata_settings.at("units").at("Length")=="cm" && metadata_settings.at("precision").at("mesh_deflection")==2 && window.property("zimaDocumentDecimalPlaces").toInt()==6,"GUI settings callback did not share the metadata transaction");
        run("save");const auto metadata_saved=zima::test::load_part_with_properties(directory/(stem+"-metadata.prtz"));
        check(metadata_saved.user_parameters.at("CLI_TEST")=="after GUI" && metadata_saved.document_units.at("Length")=="cm","GUI metadata did not persist");

        const auto saved_bytes=[&](const std::filesystem::path& file) {
            run("save");
            QFile input(QString::fromStdString(document::path_to_utf8(file)));
            check(input.open(QIODevice::ReadOnly),"Cannot read inline-edit native document");
            return input.readAll();
        };
        const auto inline_candidate=[&](const std::string& owner,const std::string& key) {
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=owner;candidate.semantic_key=key;
            for(std::size_t index=0;index<200;++index) {
                candidate.geometry_index=index;
                if(view->candidate_dimension_value(candidate)) {
                    if(index<view->mesh().dimensions.size())
                        candidate.instance_path=view->mesh().dimensions[index].reference.instance_path;
                    return candidate;
                }
            }
            std::string offered;
            for(const auto& dimension:view->mesh().dimensions)
                offered+=" "+dimension.reference.owner_id+"/"+dimension.reference.semantic_key;
            throw std::runtime_error("Inline dimension missing: "+owner+"/"+key+"; offered:"+offered);
        };
        const auto inline_number=[&](const viewer::ViewerCandidate& candidate,double value) {
            window.edit_dimension_inline(candidate);flush();
            auto* edit=window.findChild<QLineEdit*>("inlineDimensionValueEdit");
            check(edit&&edit->isVisible(),"Inline dimension editor missing");
            edit->setText(QString::number(value,'g',12));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(edit,&enter);flush();
        };
        const auto verify_inline_radius=[&](const std::string& owner,const std::string& point,
                                            const std::filesystem::path& file,double radius,bool sweep=false) {
            const auto get=[&]{return json_run("construction.get",{{"construction",point}}).data;};
            const auto before=get().at("radius_mm");
            std::cout<<"Inline radius parity: "<<file.filename().string()<<", owner="<<owner<<", point="<<point<<std::endl;
            const auto edit=[&](double value) {
                window.show_parameter_dimensions(owner);flush();
                inline_number(inline_candidate(point,"parameter:radius"),value);
            };
            edit(radius);check(get().at("radius_mm")==radius,"Inline radius did not commit");
            const auto changed=get();
            edit(radius);check(get()==changed,"Unchanged inline radius created a transaction");
            edit(100000);check(get()==changed,"Invalid inline radius changed the document");
            const auto gui=saved_bytes(file);
            run("undo");check(get().at("radius_mm")==before,"Inline radius Undo failed");
            if(sweep) {
                const auto children=json_run("construction.get",{{"construction",changed.at("parent")}}).data.at("children");
                auto points=commands::Json::array();
                for(const auto& child:children) {
                    commands::Json value={{"construction",child}};
                    if(child==point)value["radius_mm"]=radius;
                    points.push_back(std::move(value));
                }
                json_run("sweep3d.set",{{"container",owner},{"path",{{"points",points}}}});
            } else json_run("construction.set",{{"construction",point},{"radius_mm",radius}});
            check(saved_bytes(file)==gui,"Inline and CLI radius native files differ");
            run("undo");check(get().at("radius_mm")==before,"CLI radius Undo failed");
            window.finish_parameter_dimensions();flush();
        };

        verify_named_views();
        {
            const auto name=stem+"-body-display";
            json_run("new",{{"type","part"},{"name",name}});
            zima::test::gui_rectangular_profile(window,10,10,10);
            const auto first=run("body.list").data.at("active_body").get<std::string>();
            const auto tool=json_run("body.create",{{"name","Tool"}}).data.at("body").get<std::string>();
            zima::test::gui_rectangular_profile(window,4,4,4);run("save");flush();
            const auto path=directory/(name+".prtz");
            const auto bytes=[&] {
                QFile file(QString::fromStdString(document::path_to_utf8(path)));
                check(file.open(QIODevice::ReadOnly),"Cannot read Body display parity fixture");return file.readAll();
            };
            const auto menu_action=[&](const std::string& body,const char* action_name) {
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==body &&
                       (*it)->data(0,Qt::UserRole+3).toString()=="part-body"){row=*it;break;}
                check(row,"Body context row missing");
                for(auto* parent=row->parent();parent;parent=parent->parent())model_tree->expandItem(parent);
                model_tree->clearSelection();model_tree->setCurrentItem(row);row->setSelected(true);
                model_tree->scrollToItem(row);flush();
                bool invoked=false;QTimer timeout;timeout.setSingleShot(true);
                QObject::connect(&timeout,&QTimer::timeout,[&]{if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget()))menu->close();});
                timeout.start(8000);
                QTimer::singleShot(0,&window,[&]{
                    auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                    for(auto* action:menu->actions())if(action->objectName()==action_name) {
                        invoked=true;menu->setActiveAction(action);
                        QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;
                    }
                    menu->close();
                });
                const auto position=model_tree->visualItemRect(row).center();
                check(model_tree->itemAt(position)==row,"Body menu row is outside the visible Tree");
                model_tree->customContextMenuRequested(position);timeout.stop();flush();
                check(invoked,"Body context action missing");
            };
            for(const bool visible:{false,true}) {
                menu_action(first,"bodyVisibilityAction");
                check(json_run("body.get",{{"body",first}}).data.at("visible")==visible,"Body context visibility toggle failed");
                run("save");const auto gui=bytes();
                run("undo");
                check(json_run("body.set",{{"body",first},{"visible",visible}}).data.at("body_calculated")==false,
                    "CLI Body visibility used calculation");
                run("save");check(bytes()==gui,"GUI and CLI Body visibility native files differ");
            }
            for(const bool after:{true,false}) {
                json_run("body.activate",{{"body",tool}});
                dynamic_cast<HistoryTreeWidget*>(model_tree)->body_cursor_moved(QString{},after?2:0);flush();
                const auto index=after?2:0;const auto gui_state=run("body.list").data;
                check(gui_state.at("active_body")=="" && gui_state.at("insertion_cursor")==index,
                    "Body Tree cursor did not return to the global history");
                run("save");const auto gui=bytes();
                run("undo");
                const auto cli=json_run("body.cursor",{{"index",index}}).data;
                check(cli.at("active_body")=="" && cli.at("body_calculated")==false,"CLI global cursor retained Body activation or calculated geometry");
                run("save");check(bytes()==gui,"GUI and CLI global Body cursor native files differ");
            }
            json_run("body.activate",{{"body",tool}});
            auto* tree=dynamic_cast<HistoryTreeWidget*>(model_tree);
            check(tree && tree->body_cursor_moved,"Body Tree cursor adapter missing");
            tree->body_cursor_moved(QString{},0);flush();
            check(run("body.list").data.at("active_body")=="","Tree cursor at an unchanged index retained Body activation");
            run("save");const auto marker=bytes();run("undo");
            json_run("body.cursor",{{"index",0}});run("save");
            check(bytes()==marker,"Tree marker and CLI global Body cursor differ");
            json_run("close",{{"discard",true}});flush();
        }
        for (const bool in_assembly : {false,true}) {
            const auto verify_properties = [&](auto native) {
            using Native=std::decay_t<decltype(native)>;
            native.name=stem+(in_assembly?"-assembly-sketch-properties":"-sketch-properties");
            const auto container_of=[&](const auto& doc,const std::string& owner) {
                if constexpr(requires{doc.find_container(owner);})return doc.find_container(owner);
                else return doc.find_sketch_container(owner);
            };
            auto sketch=sketcher::Sketch::create_default();auto container=document::PartDocument::create_sketch_container();
            sketch.owner_container_id=container.id;sketch.name="Properties source";
            static_cast<void>(sketch.add_circle(0,0,3));
            const auto sid=sketch.id,owner=container.id,origin=native.document_id+":origin";
            if constexpr(requires{native.history;})workspace::insert_new_sketch(native,sketch,container);
            else native.insert_sketch(sketch,container);
            native.resolve_constructions();
            const auto path=directory/(native.name+(in_assembly?".asmz":".prtz"));native.save(path);
            json_run("open",{{"path",document::path_to_utf8(path)}});flush();
            const auto get=[&]{return json_run("sketch.get",{{"sketch",sid}}).data;};
            const auto edit=[&](){
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==owner){item=*it;break;}
                check(item,"Sketch container missing from Tree");window.show_tree_item_properties(item);flush();
                for(auto* candidate:window.findChildren<QDialog*>())
                    if(candidate->isVisible())if(auto* result=dynamic_cast<SketchPropertiesDialog*>(candidate))return result;
                throw std::runtime_error("Sketch Properties missing");
            };
            for(const bool commit:{false,true}){
                SketchPropertiesDialog* dialog=edit();
                dialog->findChild<QLineEdit*>("sketchName")->setText("GUI properties");
                dialog->findChild<QComboBox*>("sketchPlane")->setCurrentIndex(
                    dialog->findChild<QComboBox*>("sketchPlane")->findData(static_cast<int>(sketcher::SketchPlane::YZ)));
                dialog->findChild<QDoubleSpinBox*>("sketchPlaneOffset")->setValue(6);
                dialog->findChild<QPushButton*>("containerOrientationFlipButton")->click();
                dialog->findChild<QPushButton*>("containerOrientationRotateButton")->click();
                check(get().at("plane_offset_mm")==0,"Pending Sketch Properties escaped into document");
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(get().at("plane_offset_mm")== (commit?6:0),"Sketch Properties violated OK/Cancel");
            }
            run("save");const auto gui=Native::load(path);
            run("undo");json_run("sketch.set",{{"sketch",sid},{"name","GUI properties"},{"plane","YZ"},{"plane_offset_mm",6},{"back",true},{"quarter_turns",1}});
            run("save");const auto cli=Native::load(path);
            check(*container_of(gui,owner)==*container_of(cli,owner)&&gui.sketches.front().serialized()==cli.sketches.front().serialized(),
                "GUI and CLI Sketch Properties differ");
            json_run("sketch.reference.set",{{"sketch",sid},{"index",0},{"reference",{{"owner",origin},{"key","origin:plane:xy"}}},{"offset_mm",4}});flush();
            for(const bool commit:{false,true}){
                SketchPropertiesDialog* dialog=edit();auto* table=dialog->findChild<QTableWidget*>("sketchReferenceTable");
                auto* value=table?qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3)):nullptr;
                check(value&&value->isEnabled()&&std::abs(value->value()-4)<1e-7,"Sketch Properties lost CLI reference offset");
                value->setValue(7);
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            }
            run("save");const auto gui_reference=Native::load(path);
            run("undo");json_run("sketch.reference.set",{{"sketch",sid},{"index",0},{"reference",{{"owner",origin},{"key","origin:plane:xy"}}},{"offset_mm",7}});
            run("save");const auto cli_reference=Native::load(path);
            if(*container_of(gui_reference,owner)!=*container_of(cli_reference,owner)||
                gui_reference.sketches.front().serialized()!=cli_reference.sketches.front().serialized()){
                std::cerr<<"Sketch placement diff: "<<commands::Json::diff(commands::Json(container_of(gui_reference,owner)->placement),
                    commands::Json(container_of(cli_reference,owner)->placement)).dump()<<"\nSketch data diff: "<<
                    commands::Json::diff(commands::Json::parse(gui_reference.sketches.front().serialized()),
                        commands::Json::parse(cli_reference.sketches.front().serialized())).dump()<<'\n';
            }
            check(*container_of(gui_reference,owner)==*container_of(cli_reference,owner)&&
                gui_reference.sketches.front().serialized()==cli_reference.sketches.front().serialized(),"GUI and CLI referenced Sketch differ");
            run("undo");run("undo"); // Return to a Sketch without positional sources.
            SketchPropertiesDialog* orientation_dialog=edit();
            document::ConstructionReference front;front.owner_id=origin;front.semantic_key="origin:plane:xy";front.supports_offset=true;
            check(orientation_dialog->set_reference(3,front,QString{}),"Sketch rejected independent FRONT");
            orientation_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            run("save");const auto gui_front=Native::load(path);
            check(std::ranges::any_of(container_of(gui_front,owner)->placement.references,[](const auto& ref){
                return ref.orientation_only&&ref.orientation_role=="front";}),"Sketch Properties dropped its independent FRONT");
            run("undo");json_run("sketch.reference.set",{{"sketch",sid},{"index",3},{"reference",{{"owner",origin},{"key","origin:plane:xy"}}}});
            run("save");const auto cli_front=Native::load(path);
            check(*container_of(gui_front,owner)==*container_of(cli_front,owner)&&
                gui_front.sketches.front().serialized()==cli_front.sketches.front().serialized(),"GUI and CLI independent Sketch FRONT differ");
            json_run("close",{{"discard",true}});flush();
            };
            if(in_assembly)verify_properties(assembly::AssemblyDocument::create_default());
            else verify_properties(document::PartDocument::create_default());
        }
        {
            json_run("new",{{"type","part"},{"name",stem+"-history-source"}});
            zima::test::gui_rectangular_profile(window,10,10,10);
            run("save");const auto source=run("context").data.at("active_document");
            json_run("new",{{"type","assembly"},{"name",stem+"-history-owner"}});
            const auto first=json_run("component.insert",{{"source",source}}).data.at("occurrence").get<std::string>();
            const auto second=json_run("component.insert",{{"source",source}}).data.at("occurrence").get<std::string>();
            const auto point1=json_run("construction.create",{{"kind","point"},{"name","First point"}}).data.at("construction").get<std::string>();
            const auto point2=json_run("construction.create",{{"kind","point"},{"name","Second point"}}).data.at("construction").get<std::string>();
            json_run("sketch.create",{{"name","First Sketch"}});
            json_run("sketch.create",{{"name","Second Sketch"}});
            run("save");flush();
            const auto path=directory/(stem+"-history-owner.asmz");
            const auto original=assembly::AssemblyDocument::load(path);
            const auto sketch1=original.sketch_containers[0].id,sketch2=original.sketch_containers[1].id;
            auto* tree=dynamic_cast<HistoryTreeWidget*>(window.findChild<QTreeWidget*>("documentTree"));
            check(tree && tree->reorder_requested && tree->reorder_enabled,"History Tree reorder adapter is missing");
            const auto row=[&](const std::string& id) {
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id && tree->reorder_enabled(*it))return *it;
                throw std::runtime_error("Reorderable Assembly history row is missing: "+id);
            };
            const auto bytes=[&] {
                QFile file(QString::fromStdString(document::path_to_utf8(path)));
                check(file.open(QIODevice::ReadOnly),"Cannot read native history parity fixture");return file.readAll();
            };
            for(const auto& [moved,before]:std::vector<std::pair<std::string,std::string>>{
                {second,first},{point2,point1},{sketch2,sketch1}}) {
                const auto initial=run("history.list").data;
                check(tree->reorder_requested(row(moved),QString::fromStdString(before),false) &&
                    run("history.list").data==initial,"GUI reorder query changed history");
                check(tree->reorder_requested(row(moved),QString::fromStdString(before),true),"GUI reorder was rejected");
                flush();run("save");const auto gui=bytes();
                run("undo");
                check(json_run("history.move",{{"object",moved},{"before",before}}).data.at("body_calculated")==false,
                    "CLI metadata reorder calculated geometry");
                run("save");check(gui==bytes(),"GUI and CLI history moves produced different native Assembly files");
            }
            json_run("history.move",{{"object",point1},{"before",point2}});
            json_run("construction.reference.set",{{"construction",point2},{"index",0},
                {"reference",{{"owner",original.find_construction(point1)->container_origin.id},{"key","point"}}}});
            const auto before_rejection=run("history.list").data;
            check(!tree->reorder_requested(row(point2),QString::fromStdString(point1),false) &&
                !tree->reorder_requested(row(point2),QString::fromStdString(point1),true) &&
                run("history.list").data==before_rejection,"GUI reordered a point before its reference");
            const auto rejected=window.execute_console_command(QString::fromStdString(commands::Json{
                {"command","history.move"},{"arguments",{{"object",point2},{"before",point1}}}}.dump()));
            check(!rejected.ok && rejected.code=="history_dependency" &&
                run("history.list").data==before_rejection,"GUI and CLI dependency rejection differ");
            check(!tree->reorder_requested(row(point2),QString::fromStdString(first),true),
                "GUI moved an object into another Assembly list");
            json_run("close",{{"discard",true}});json_run("close",{{"discard",true}});flush();
        }
        {
            const auto previous = run("context").data.at("active_document");
            const auto previous_directory = run("pwd").data.at("path");
            const auto removal_directory = directory / (stem + "-file-removal");
            std::filesystem::create_directory(removal_directory);
            json_run("cd", {{"path",document::path_to_utf8(removal_directory)}});
            const auto menu = [&](const char* name, bool accept, bool dirty = false) {
                auto* action = window.findChild<QAction*>(name);
                check(action && action->isEnabled(), "File removal menu action missing or disabled");
                int confirmations = 0;
                bool unexpected = false, discard_explained = false;
                std::vector<QPointer<QMessageBox>> answered;
                QTimer responder; responder.setInterval(5);
                QObject::connect(&responder, &QTimer::timeout, [&] {
                    for (auto* widget : QApplication::topLevelWidgets()) {
                        auto* message = qobject_cast<QMessageBox*>(widget);
                        if (!message || !message->isVisible() ||
                            std::ranges::any_of(answered,[&](const auto& seen){return seen==message;})) continue;
                        // Removal can process events while the confirmation's
                        // click is still unwinding. Count each actual dialog
                        // once; keep watching for a second Save prompt.
                        answered.push_back(message);
                        auto* button = message->button(accept ? QMessageBox::Yes : QMessageBox::No);
                        discard_explained = message->text().contains(window.tr("Unsaved changes in this document will also be discarded."));
                        if (!button) { unexpected = true; message->reject(); }
                        else { ++confirmations; button->click(); }
                        break;
                    }
                });
                responder.start(); action->trigger(); responder.stop(); flush();
                if(confirmations!=1||unexpected||discard_explained!=dirty)
                    std::cerr<<"File removal confirmation: count="<<confirmations<<" unexpected="<<unexpected
                        <<" discard_explained="<<discard_explained<<" dirty="<<dirty<<std::endl;
                check(confirmations == 1 && !unexpected && discard_explained == dirty,
                    "File removal lacked its single confirmation/discard explanation or asked Save after deletion");
            };
            for (const auto& kind : {"part","assembly","drawing"}) {
                const std::string type = kind;
                const auto name = document::path_to_utf8(std::filesystem::path(u8"mazaný díl ")) + type;
                const auto file = removal_directory / std::filesystem::u8path(name + (type == "part" ? ".prtz" : type == "assembly" ? ".asmz" : ".drwz"));
                auto archive = file; archive += ".1";
                json_run("new", {{"type",type},{"name",name}}); run("save"); run("save"); flush();
                { QFile legacy(QString::fromStdString(document::path_to_utf8(archive))); check(legacy.open(QIODevice::WriteOnly) && legacy.write("legacy") == 6, "Legacy numbered fixture write failed"); }
                const auto id = run("context").data.at("active_document");
                const auto state_before = run("documents").data;
                menu("deleteCurrentFileAction", false);
                check(std::filesystem::exists(file) && std::filesystem::exists(archive) &&
                    run("documents").data == state_before, "File deletion confirmation No changed document/files");
                menu("deleteCurrentFileAction", true);
                bool still_open = false;
                for (const auto& doc : run("documents").data) if (doc.at("id") == id) still_open = true;
                check(!still_open && !std::filesystem::exists(file) && std::filesystem::exists(archive),
                    "GUI deletion failed to close exact native document or changed a numbered file");
            }
            const auto dirty_name = stem + "-dirty-removal";
            const auto dirty_file = removal_directory / (dirty_name + ".prtz");
            json_run("new", {{"type","part"},{"name",dirty_name}}); run("save"); zima::test::gui_rectangular_profile(window,10,20,30); flush();
            const auto dirty_state = run("documents").data;
            const auto rejected = window.execute_console_command("delete_file");
            check(!rejected.ok && rejected.code == "unsaved_changes" && std::filesystem::exists(dirty_file) &&
                run("documents").data == dirty_state, "Console deleted a dirty document without discard");
            menu("deleteCurrentFileAction", false, true);
            check(std::filesystem::exists(dirty_file) && run("documents").data == dirty_state,
                "GUI discard rejection lost pending model edits");
            menu("deleteCurrentFileAction", true, true);
            check(!std::filesystem::exists(dirty_file), "GUI accepted discard did not delete file");

            const auto guarded_name = stem + "-guarded-removal";
            const auto guarded_file = removal_directory / (guarded_name + ".prtz");
            json_run("new", {{"type","part"},{"name",guarded_name}}); run("save"); flush();
            auto* action = window.findChild<QAction*>("featurePrototypeAction"); check(action && action->isEnabled(), "Box action missing");
            action->trigger(); flush();
            QPointer<QDialog> properties;
            for (auto* candidate : window.findChildren<QDialog*>())
                if (dynamic_cast<PrimitivePropertiesDialog*>(candidate) && candidate->isVisible()) { properties = candidate; break; }
            check(properties, "Box Properties did not open for file deletion guard");
            const auto blocked = window.execute_console_command("delete_file");
            check(!blocked.ok && blocked.code == "editing_in_progress" && std::filesystem::exists(guarded_file),
                "Console file deletion interrupted Properties");
            window.findChild<QAction*>("deleteCurrentFileAction")->trigger(); flush();
            check(properties && properties->isVisible() && std::filesystem::exists(guarded_file) &&
                !QApplication::activeModalWidget(), "GUI file deletion interrupted Properties");
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click(); flush();
            const auto deleted = json_run("delete_file", commands::Json::object());
            check(deleted.data.at("closed") == true && !std::filesystem::exists(guarded_file),
                "Console file deletion did not update GUI after Properties closed");
            json_run("activate", {{"document",previous}});
            json_run("cd", {{"path",previous_directory}}); flush();
        }

        {
            const auto previous = run("context").data.at("active_document");
            const auto previous_directory = run("pwd").data.at("path");
            const auto rename_directory = directory / (stem + "-native-rename");
            std::filesystem::create_directories(rename_directory / "nested");
            const auto original = rename_directory / std::filesystem::path(u8"původní.prtz");
            const auto renamed = rename_directory / std::filesystem::path(u8"nový název.prtz");
            const auto final_path = rename_directory / std::filesystem::path(u8"název z CLI.prtz");
            auto companion = original; companion.replace_extension(".drwz");
            auto renamed_companion = renamed; renamed_companion.replace_extension(".drwz");
            auto final_companion = final_path; final_companion.replace_extension(".drwz");
            const auto path_text = [](const auto& path) { return document::path_to_utf8(path); };
            json_run("cd", {{"path",path_text(rename_directory)}});
            json_run("new", {{"type","part"},{"name",path_text(original.stem())}});
            zima::test::gui_rectangular_profile(window,10,20,30); run("save"); run("save"); flush();
            std::vector<kernel::BodyResult> saved_body;
            const auto saved = zima::test::load_part_with_properties(original, &saved_body);
            check(!saved_body.empty(), "No calculated Part for GUI rename");
            auto drawing = drawing::DrawingDocument::create_default();
            drawing.source_document_id = saved.document_id; drawing.source_path = original; drawing.source_name = saved.name;
            drawing.sheets.front().views.push_back(drawing::DrawingDocument::create_view(saved.document_id, original, saved_body.back().mesh));
            drawing::BomRow row; row.item_number = 1; row.source_document_id = saved.document_id;
            row.source_path = original; row.file_stem = path_text(original.stem());
            drawing.sheets.front().bom_rows.push_back(row); drawing.save(companion);
            auto group = assembly::AssemblyDocument::create_default();
            group.components.push_back(assembly::AssemblyDocument::create_part_occurrence("actual Part", saved.document_id, original, saved_body.back()));
            const auto closed_assembly = rename_directory / "nested" / "closed.asmz"; group.save(closed_assembly);
            json_run("open", {{"path",path_text(companion)}});
            json_run("activate", {{"document",saved.document_id}});
            json_run("feature.set", {{"container",saved.history.front().id},{"parameters",zima::test::feature_profile_parameters(30,true)}});
            flush();
            const auto span_z = [&] {
                const auto& vertices = view->mesh().vertices;
                check(!vertices.empty(), "GUI rename lost visible Part geometry");
                const auto [low,high] = std::ranges::minmax_element(vertices, {}, &kernel::Vec3::z);
                return high->z - low->z;
            };
            const auto before_depth = span_z();
            const auto camera = view->camera_state();
            const auto docs_before = run("documents").data;
            auto* rename_action = window.findChild<QAction*>("renameDocumentAction");
            check(rename_action && rename_action->isEnabled(), "Rename action missing or disabled");
            const auto open_rename = [&] {
                rename_action->trigger(); flush();
                QPointer<QDialog> dialog = window.findChild<QDialog*>("renameDocumentDialog");
                check(dialog && dialog->isVisible() && (dialog->windowFlags() & Qt::WindowType_Mask) == Qt::SubWindow,
                    "Rename did not use its shared in-application properties dialog");
                return dialog;
            };
            auto dialog = open_rename();
            const auto blocked = window.execute_console_command("rename_file blocked.prtz");
            check(!blocked.ok && blocked.code == "editing_in_progress", "CLI rename interrupted its open GUI dialog");
            dialog->findChild<QLineEdit*>("renameDocumentName")->setText("../forbidden.prtz");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click(); flush();
            check(dialog && dialog->isVisible() && dialog->findChild<QLabel*>("renameDocumentError")->isVisible() &&
                run("documents").data == docs_before && std::filesystem::exists(original),
                "Invalid GUI filename closed the dialog or changed its document");
            dialog->findChild<QLineEdit*>("renameDocumentName")->setText(QString::fromStdString(path_text(renamed.stem())));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click(); flush();
            check(std::filesystem::exists(original) && !std::filesystem::exists(renamed) && run("documents").data == docs_before,
                "Rename Cancel committed pending file metadata");
            dialog = open_rename();
            dialog->findChild<QLineEdit*>("renameDocumentName")->setText(QString::fromStdString(path_text(renamed.stem())));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click(); flush();
            check((!dialog || !dialog->isVisible()) && !std::filesystem::exists(original) && std::filesystem::exists(renamed) &&
                !std::filesystem::exists(companion) && std::filesystem::exists(renamed_companion) &&
                std::abs(span_z() - before_depth) < 1e-8 && view->camera_state() == camera,
                "GUI rename failed or changed live geometry/camera");
            const auto renamed_group = assembly::AssemblyDocument::load(closed_assembly,{},false);
            check(renamed_group.components.front().source_document_id == saved.document_id &&
                renamed_group.components.front().source_path == original &&
                renamed_group.components.front().occurrence_id == group.components.front().occurrence_id,
                "GUI rename changed a closed Assembly reference or occurrence identity");
            std::vector<kernel::BodyResult> disk_body;
            const auto renamed_part = zima::test::load_part_with_properties(renamed, &disk_body);
            check(renamed_part.document_id == saved.document_id && !disk_body.empty() &&
                std::abs(disk_body.back().volume - saved_body.back().volume) < 1e-8,
                "GUI rename saved the pending Part geometry");
            run("undo"); flush(); check(span_z() < before_depth - 1, "Rename cleared Part Undo");
            run("redo"); flush(); check(std::abs(span_z() - before_depth) < 1e-8, "Rename cleared Part Redo");
            window.findChild<QAction*>("saveDocumentAction")->trigger(); flush();
            std::vector<kernel::BodyResult> gui_saved_body;
            const auto gui_saved = zima::test::load_part_with_properties(renamed, &gui_saved_body);
            check(gui_saved.document_id == saved.document_id && !gui_saved_body.empty() &&
                std::abs(gui_saved_body.back().volume - 2 * saved_body.back().volume) < 1e-8,
                "GUI Save after Unicode rename missed the file or live geometry");
            const auto result = json_run("rename_file", {{"name",path_text(final_path.filename())}}); flush();
            check(result.data.at("changed") == true && result.data.at("document") == saved.document_id &&
                !std::filesystem::exists(renamed) && std::filesystem::exists(final_path) &&
                std::filesystem::exists(final_companion) &&
                assembly::AssemblyDocument::load(closed_assembly,{},false).components.front().source_path == original,
                "Console rename did not update real files and dependencies after GUI rename");
            auto* document_tabs = window.findChild<QTabBar*>("documentTabs");
            bool part_tab = false, drawing_tab = false;
            check(document_tabs, "Document tabs missing");
            for (int i = 0; i < document_tabs->count(); ++i) {
                const auto id = document_tabs->tabData(i).toString().toStdString();
                if (id == saved.document_id)
                    part_tab = document_tabs->tabText(i) == QString::fromStdString(path_text(final_path.filename()));
                if (id == drawing.document_id)
                    drawing_tab = document_tabs->tabText(i) == QString::fromStdString(path_text(final_companion.filename()));
            }
            check(part_tab && drawing_tab, "Rename did not refresh Part and companion Drawing tabs");
            auto* material_action = window.findChild<QAction*>("materialAction"); check(material_action, "Material action missing");
            material_action->trigger(); flush();
            auto* material_dialog = window.findChild<QDialog*>("materialDialog"); check(material_dialog, "Material dialog missing");
            rename_action->trigger();
            window.findChild<QAction*>("deleteCurrentFileAction")->trigger(); flush();
            check(!window.findChild<QDialog*>("renameDocumentDialog") && !QApplication::activeModalWidget() &&
                material_dialog->isVisible() && std::filesystem::exists(final_path),
                "File menu interrupted pending Material properties");
            material_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click(); flush();
            json_run("activate", {{"document",drawing.document_id}}); flush();
            // Clean GUI Save is intentionally a no-op. Make a real edit so
            // this path/Unicode check exercises persistence without creating an archive.
            json_run("drawing.sheet.set",{{"sheet",drawing.sheets.front().id},{"locale","en"}});flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger(); flush();
            auto companion_archive = final_companion; companion_archive += ".1";
            check(drawing::DrawingDocument::load(final_companion).source_path == final_path &&
                !std::filesystem::exists(companion_archive),
                "GUI Drawing Save after Unicode rename used a different native path");
            group.components.front().source_path = final_path;
            group.save(closed_assembly);
            json_run("open", {{"path",path_text(closed_assembly)}}); flush();
            json_run("rename_file", {{"name",path_text(std::filesystem::path(u8"přejmenovaná sestava.asmz"))}}); flush();
            const auto assembly_path = closed_assembly.parent_path() / std::filesystem::path(u8"přejmenovaná sestava.asmz");
            json_run("component.set",{{"instance_path",assembly::InstancePath{{group.components.front().occurrence_id}}.encoded()},{"name","Saved after rename"}});flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger(); flush();
            auto assembly_archive = assembly_path; assembly_archive += ".1";
            check(assembly::AssemblyDocument::load(assembly_path).components.front().source_path == final_path &&
                !std::filesystem::exists(assembly_archive),
                "GUI Assembly Save after Unicode rename used a different native path");
            json_run("close", {{"document",group.document_id},{"discard",true}});
            json_run("close", {{"document",drawing.document_id},{"discard",true}});
            json_run("close", {{"document",saved.document_id},{"discard",true}});
            json_run("activate", {{"document",previous}});
            json_run("cd", {{"path",previous_directory}}); flush();
        }
        {
            const auto previous=run("context").data.at("active_document");
            for (const bool iges : {false,true}) {
                const auto name=stem+(iges?"-iges-properties":"-step-properties");
                json_run("new",{{"type","part"},{"name",name}});
                const auto imported=json_run(iges?"import.iges":"import.step",
                    {{"path",document::path_to_utf8(iges?std::filesystem::absolute("cpp/tests/fixtures/import/cube-10mm.igs"):exported_model)}}).data;
                const auto container=imported.at("containers").front().get<std::string>();
                const auto owner=imported.at("document").get<std::string>();
                const auto get=[&]{return json_run("import.get",{{"container",container}}).data;};
                json_run("import.set",{{"container",container},{"name","Import z konzole"}});
                const commands::Json reference={{"container",container},{"index",0},
                    {"reference",{{"owner",owner+":origin"},{"key","origin:plane:yz"}}},{"offset_mm",3}};
                json_run("import.reference.set",reference);flush();run("save");
                const auto file=directory/(name+".prtz");std::vector<kernel::BodyResult> before_cache;
                const auto before=zima::test::load_part_with_properties(file,&before_cache);
                check(!before_cache.empty(),"Imported GUI fixture has no calculated body");
                const auto minimum_x=[&](const kernel::ViewerMesh& mesh) {
                    check(!mesh.vertices.empty(),"Imported GUI mesh is empty");
                    return std::ranges::min_element(mesh.vertices,{},&kernel::Vec3::x)->x;
                };
                const auto view_before=minimum_x(view->mesh());
                const auto edit=[&]() {
                    QTreeWidgetItem* item=nullptr;
                    {
                        for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                            if((*it)->data(0,Qt::UserRole).toString().toStdString()==container&&
                               (*it)->data(0,Qt::UserRole+3).toString()=="part-container") {item=*it;break;}
                    }
                    check(item,"Imported CLI feature is missing from the tree");
                    window.show_tree_item_properties(item);flush();
                    for(auto* widget:window.findChildren<QDialog*>())
                        if(auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(widget);dialog&&dialog->isVisible())
                            return QPointer<PrimitivePropertiesDialog>(dialog);
                    throw std::runtime_error("Imported Properties did not open");
                };
                for(const bool accept:{false,true}) {
                    auto dialog=edit();
                    const auto wire_minimum_x=[&] {
                        double minimum=1e100;
                        std::size_t count=0;
                        for(const auto& edge:view->transient_edges())
                            for(const auto& point:edge.points) {minimum=std::min(minimum,point.x);++count;}
                        check(count>0,"Imported Properties hid the source body wire");
                        return minimum;
                    };
                    const auto preview_before=wire_minimum_x();
                    auto* rows=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
                    auto* offset=rows?qobject_cast<QDoubleSpinBox*>(rows->cellWidget(0,3)):nullptr;
                    check(offset&&offset->isEnabled()&&offset->value()==3,"Imported Properties lost the CLI reference");
                    offset->setValue(4);
                    flush();
                    check(std::abs(wire_minimum_x()-preview_before-1)<1e-6,
                        "Imported Properties preview did not follow its pending placement");
                    check(get().at("placement").at("x")==3,"Imported preview committed before OK");
                    const auto blocked=window.execute_console_command(QString::fromStdString(
                        commands::Json{{"command","import.set"},{"arguments",{{"container",container},{"name","Blocked"}}}}.dump()));
                    check(!blocked.ok&&blocked.code=="editing_in_progress","Import property command interrupted GUI editing");
                    dialog->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                    check(!dialog||!dialog->isVisible(),"Imported Properties did not close");
                    check(get().at("placement").at("x")==(accept?4:3),"Imported Properties OK/Cancel lost its offset");
                }
                run("undo");check(get().at("placement").at("x")==3,"Imported GUI Undo failed");
                run("redo");flush();check(std::abs(minimum_x(view->mesh())-view_before-1)<1e-6,"Imported View geometry did not follow the GUI offset");
                run("save");std::vector<kernel::BodyResult> after_cache;
                const auto after=zima::test::load_part_with_properties(file,&after_cache);
                check(after.find_container(container)->imported_step==before.find_container(container)->imported_step&&
                    after.find_container(container)->placement.references.front().offset==4&&!after_cache.empty()&&
                    std::abs(after_cache.back().volume-before_cache.back().volume)<1e-4&&
                    std::abs(minimum_x(after_cache.back().mesh)-minimum_x(before_cache.back().mesh)-1)<1e-6,
                    "Imported GUI properties changed native source geometry or lost their placement");
                json_run("close",{{"discard",true}});
            }
            json_run("activate",{{"document",previous}});flush();
        }
        const auto aluminum=commands::Json::array({{{"key","MATERIAL_NAME"},{"value","Hliník"}},{{"key","MASS_DENSITY"},{"value","2700"},{"unit","kg/m^3"}}});
        json_run("document.material.set",{{"properties",aluminum}});
        auto* material_action=window.findChild<QAction*>("materialAction");check(material_action,"Material action missing");material_action->trigger();flush();
        auto* material_dialog=window.findChild<QDialog*>("materialDialog");auto* material_table=material_dialog?material_dialog->findChild<QTableWidget*>("materialTable"):nullptr;
        check(material_table,"Material dialog missing");int density_row=-1;
        auto* pages=material_dialog->findChild<QTabWidget*>("materialPages");
        auto* e1=material_dialog->findChild<QLineEdit*>("materialAxis_YOUNG_MODULUS_1");
        check(pages&&pages->count()==2&&e1,"Directional material tab missing");
        pages->setCurrentIndex(1);flush();
        e1->setText("-4");
        material_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.findChild<QDialog*>("materialDialog")&&e1->text()=="-4","Invalid direction committed");
        e1->setText("10,5");
        pages->setCurrentIndex(0);flush();
        int e_row=-1;
        for(int i=0;i<material_table->rowCount();++i)
            if(auto* key=material_table->item(i,1);key&&key->text()=="YOUNG_MODULUS_1")e_row=i;
        check(e_row>=0&&material_table->item(e_row,2)->text()=="10.5","Missing directional table value");
        material_table->item(e_row,2)->setText("950");
        pages->setCurrentIndex(1);flush();
        check(e1->text()=="950","Directional tab lost table edit");
        e1->clear();
        pages->setCurrentIndex(0);flush();
        for(int row=0;row<material_table->rowCount();++row)if(material_table->item(row,1) && material_table->item(row,1)->text()=="MASS_DENSITY")density_row=row;
        check(density_row>=0,"GUI did not read CLI material");material_table->item(density_row,2)->setText("-1");
        material_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.findChild<QDialog*>("materialDialog") && material_table->item(density_row,2)->text()=="-1" && QApplication::activeModalWidget()==nullptr,"Material validation lost pending data or closed the editor");
        material_table->item(density_row,2)->setText("7800");material_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("materialDialog") && std::abs(run("document.relations.get").data.at("model_values").at("model.mass").get<double>()-.0468)<1e-9,"Material GUI did not update cached physical mass");
        const auto library_source=std::filesystem::absolute(std::filesystem::path("config/materials/01_steels/structural/S235JR.matz"));
        const auto load_gui_library=[&](bool confirm) {
            material_action->trigger();flush();auto* dialog=window.findChild<QDialog*>("materialDialog");
            auto* load=dialog?dialog->findChild<QPushButton*>("loadMaterialLibrary"):nullptr;check(load,"Material library button missing");
            bool chosen=false,failed=false;QTimer chooser;chooser.setInterval(50);
            QObject::connect(&chooser,&QTimer::timeout,[&]{
                if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                    if(!chosen){file->setDirectory(QString::fromStdString(document::path_to_utf8(library_source.parent_path())));chosen=true;return;}
                    if(auto* input=file->findChild<QLineEdit*>("fileNameEdit"))input->setText(QString::fromStdString(document::path_to_utf8(library_source)));
                    QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);
                }else if(auto* message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){failed=true;message->accept();}
            });
            QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,[&]{failed=true;if(auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget()))modal->reject();});
            chooser.start();timeout.start(10000);load->click();chooser.stop();timeout.stop();flush();check(chosen && !failed,"GUI material library read failed");
            auto* table=dialog->findChild<QTableWidget*>("materialTable");bool found=false;
            for(int row=0;row<table->rowCount();++row)if(table->item(row,1) && table->item(row,1)->text()=="MASS_DENSITY")found=table->item(row,4)->text()=="Hustota";
            check(found,"GUI library lost the Czech description");
            dialog->findChild<QDialogButtonBox*>()->button(confirm?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
        };
        load_gui_library(false);check(std::abs(run("document.relations.get").data.at("model_values").at("model.mass").get<double>()-.0468)<1e-9,"Library Cancel committed its pending material");
        load_gui_library(true);check(std::abs(run("document.relations.get").data.at("model_values").at("model.mass").get<double>()-.0471)<1e-9,"Library OK did not use the shared material transaction");
        json_run("document.relations.set",{{"relations","double_volume = model.volume * 2\n"}});
        auto* relations_action=window.findChild<QAction*>("relationsAction");check(relations_action,"Relations action missing");relations_action->trigger();flush();
        auto* relations_dialog=window.findChild<QDialog*>("relationsDialog");auto* relations_editor=relations_dialog?relations_dialog->findChild<QPlainTextEdit*>("relationsEditor"):nullptr;
        check(relations_editor && relations_editor->toPlainText()=="double_volume = model.volume * 2\n","GUI did not read CLI relation source");
        relations_editor->setPlainText("double_volume = model.volume * 3\n");relations_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("relationsDialog")&&!run("document.relations.get").data.at("parameters").contains("double_volume"),"Relations GUI evaluated before Regenerate");
        run("regenerate");check(run("document.relations.get").data.at("parameters").at("double_volume")=="18","Relations GUI source was not evaluated on Regenerate");
        json_run("document.relations.set",{{"relations",""}});relations_action->trigger();flush();relations_dialog=window.findChild<QDialog*>("relationsDialog");
        relations_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(run("document.relations.get").data.at("relations").get<std::string>().empty(),"Opening empty relations invented a mass relation");
        const commands::Json family_table={
            {"columns",{"LENGTH"}},
            {"bindings",{{"LENGTH",{{"kind","dimension"},{"owner",metadata_box},{"key","parameter:side0_length"}}}}},
            {"instances",commands::Json::array({{{"shared_name",true},{"labels",nlohmann::json::object()},{"name","Varianta 10"},{"id","console-length-variant"},{"values",{{"LENGTH","10"}}}}})}};
        json_run("document.family.set",{{"table",family_table}});auto* family_action=window.findChild<QAction*>("familyTableAction");check(family_action,"Family action missing");family_action->trigger();flush();
        auto* family_dialog=window.findChild<QDialog*>("familyTableDialog");auto* family_widget=family_dialog?family_dialog->findChild<QTableWidget*>("familyTableTable"):nullptr;
        check(family_widget && family_widget->item(1,4)->data(Qt::UserRole).toDouble()==10 &&
            family_widget->item(1,4)->text().toDouble()==1,"GUI did not read native family table in document centimetres");family_widget->item(1,4)->setText("2");
        family_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("familyTableDialog") && run("document.family.get").data.at("table").at("instances")[0].at("values").at("LENGTH")=="20","Family GUI did not commit common data");
        family_action->trigger();flush();family_dialog=window.findChild<QDialog*>("familyTableDialog");family_dialog->findChild<QTableWidget*>("familyTableTable")->item(1,4)->setText("999");
        family_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run("document.family.get").data.at("table").at("instances")[0].at("values").at("LENGTH")=="20","Family Cancel committed pending values");
        const auto family_after=run("document.family.get").data.at("table");
        check(family_after.at("bindings")==family_table.at("bindings") &&
            family_after.at("instances")[0].at("id")==family_table.at("instances")[0].at("id"),
            "Family GUI changed the bound dimension or variant identity");
        run("save");const auto engineering_saved=zima::test::load_part_with_properties(directory/(stem+"-metadata.prtz"));
        check(commands::Json::parse(engineering_saved.family_table)==family_after,
            "Native save lost family values, bindings or variant identity");
        check(std::abs(std::stod(engineering_saved.physical_parameters.at("MASS_DENSITY"))-7.85e-6)<1e-12 && engineering_saved.relations.empty() && engineering_saved.family_table.find("20")!=std::string::npos,"GUI engineering metadata did not persist");
        run(QString::fromStdString("new assembly "+stem+"-components"));
        const auto component_owner=run("context").data.at("active_document").get<std::string>();
        const auto console_occurrence=json_run("component.insert",{{"source",engineering_saved.document_id},{"name","CLI component"}}).data;
        check(run("component.list").data.at("total")==1,"Console component insertion did not reach Assembly");
        check(json_run("component.dependencies",{{"instance_path",console_occurrence.at("instance_path")}}).data.at("owning_document")==component_owner,"GUI console dependency query lost the component owner");
        auto* insert_menu=window.findChild<QMenu*>("insertComponentMenu");check(insert_menu,"Component menu missing");
        QMetaObject::invokeMethod(insert_menu,"aboutToShow",Qt::DirectConnection);QAction* insert_source=nullptr;
        for(auto* action:insert_menu->actions())if(action->objectName()=="insertSourceAction" && action->text().startsWith(QString::fromStdString(stem+"-metadata")))insert_source=action;
        check(insert_source && insert_source->isEnabled(),"Open Part missing from component menu");insert_source->trigger();flush();
        QDialog* component_dialog=nullptr;for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible() && dialog->findChild<QTableWidget*>("componentPlacementTable"))component_dialog=dialog;
        check(component_dialog,"GUI insertion did not open original component properties");component_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run("component.list").data.at("total")==1,"GUI insertion Cancel retained a pending component");
        QMetaObject::invokeMethod(insert_menu,"aboutToShow",Qt::DirectConnection);insert_source=nullptr;
        for(auto* action:insert_menu->actions())if(action->objectName()=="insertSourceAction" && action->text().startsWith(QString::fromStdString(stem+"-metadata")))insert_source=action;
        check(insert_source && insert_source->isEnabled(),"Open Part missing after insertion Cancel");insert_source->trigger();flush();
        component_dialog=nullptr;for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible() && dialog->findChild<QTableWidget*>("componentPlacementTable"))component_dialog=dialog;
        check(component_dialog,"Repeated GUI insertion did not open component properties");component_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(run("component.list").data.at("total")==2 && json_run("component.get",{{"instance_path",console_occurrence.at("instance_path")}}).data.at("name")=="CLI component","GUI insertion did not share native command transaction");
        run("save");const auto saved_components=assembly::AssemblyDocument::load(directory/(stem+"-components.asmz"));check(saved_components.components.size()==2,"GUI component insertion did not persist");
        {
            const auto occurrence=console_occurrence.at("occurrence").get<std::string>();
            const auto path=console_occurrence.at("instance_path").get<std::string>();
            const auto get=[&]{return json_run("component.get",{{"instance_path",path}}).data;};
            commands::Json row={{"kind","plane_coincident"},
                {"component",{{"instance_path",path},{"owner",engineering_saved.document_id+":origin"},{"key","origin:plane:xy"}}},
                {"target",{{"instance_path",""},{"owner",component_owner+":origin"},{"key","origin:plane:xy"}}},
                {"offset",2},{"locked",false},{"lower_limit",0},{"upper_limit",10}};
            const auto set=[&]{return json_run("component.set",{{"instance_path",path},{"grounded",false},
                {"placement_references",commands::Json::array({row})}});};
            set();flush();
            const auto show=[&] {
                view->confirm_occurrence(path);
                const QPointF at(view->width()/2,view->height()/2);
                QMouseEvent event(QEvent::MouseButtonDblClick,at,QPointF(view->mapToGlobal(at.toPoint())),
                    Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
                return inline_candidate(component_owner,"placement-reference:"+occurrence+":0");
            };
            const auto offset=[&]{return get().at("placement_references")[0].at("offset").get<double>();};
            inline_number(show(),5);check(offset()==5,"Inline component offset did not commit");
            const auto changed=get();inline_number(show(),5);
            check(get()==changed,"Unchanged inline component offset created a transaction");
            inline_number(show(),11);check(get()==changed,"Out-of-bounds inline component offset committed");
            const auto file=directory/(stem+"-components.asmz");
            const auto gui=saved_bytes(file);
            run("undo");check(offset()==2,"Inline component offset Undo failed");
            row["offset"]=5;set();
            check(saved_bytes(file)==gui,"Inline and CLI component offset native files differ");
            run("undo");row["offset"]=2;row["locked"]=true;set();flush();
            window.edit_dimension_inline(show());flush();
            check(!window.findChild<QLineEdit*>("inlineDimensionValueEdit"),"Locked mate opened inline value editor");
            const auto locked=get();row["offset"]=3;
            const auto rejected=window.execute_console_command(QString::fromStdString(commands::Json{
                {"command","component.set"},{"arguments",{{"instance_path",path},
                    {"placement_references",commands::Json::array({row})}}}}.dump()));
            check(!rejected.ok&&rejected.code=="value_locked"&&get()==locked,"CLI changed a locked mate");
            run("undo");run("undo");window.finish_parameter_dimensions();run("save");flush();
        }
        run(QString::fromStdString("new assembly "+stem+"-component-top"));json_run("component.insert",{{"source",component_owner}});
        check(json_run("component.list",{{"recursive",true}}).data.at("total")==3,"Console nested component query lost its hierarchy");
        const auto nested_rows=json_run("component.list",{{"recursive",true}}).data.at("items");std::string source_path;
        for(const auto& row:nested_rows)if(row.at("kind")=="part"){source_path=row.at("instance_path").get<std::string>();break;}
        check(!source_path.empty(),"Nested source path missing");
        json_run("close",{{"document",engineering_saved.document_id}});json_run("close",{{"document",component_owner}});flush();
        QTreeWidgetItem* source_item=nullptr;
        for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==source_path){source_item=*it;break;}
        check(source_item,"Nested source tree item missing");model_tree->setCurrentItem(source_item);model_tree->scrollToItem(source_item);flush();
        bool chose_source=false;QTimer::singleShot(0,[&]{
            for(auto* menu:window.findChildren<QMenu*>())if(menu->isVisible())for(auto* action:menu->actions())if(action->objectName()=="openComponentSourceAction") {
                chose_source=true;menu->setActiveAction(action);QKeyEvent accept(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&accept);return;
            }
        });
        QTimer source_menu_timeout;source_menu_timeout.setSingleShot(true);
        QObject::connect(&source_menu_timeout,&QTimer::timeout,[&]{for(auto* menu:window.findChildren<QMenu*>())if(menu->isVisible())menu->close();});
        source_menu_timeout.start(10000);model_tree->customContextMenuRequested(model_tree->visualItemRect(source_item).center());source_menu_timeout.stop();flush();
        check(chose_source && run("context").data.at("active_document")==engineering_saved.document_id,"GUI source context action did not use shared source opening");
        bool middle_open=false;for(const auto& doc:run("documents").data)if(doc.at("id")==component_owner)middle_open=true;
        check(!middle_open,"Opening a source left intermediate assemblies open");
        const auto view_source_path=directory/(stem+"-metadata.prtz");std::vector<kernel::BodyResult> view_source_cache;
        const auto view_source=zima::test::load_part_with_properties(view_source_path,&view_source_cache);check(!view_source_cache.empty(),"Drawing GUI source cache missing");
        auto view_document=drawing::DrawingDocument::create_default();view_document.source_document_id=view_source.document_id;view_document.source_path=view_source_path;
        view_document.sheets.front().selected_source_document_id=view_source.document_id;
        view_document.sheets.front().bom_source_document_id=view_source.document_id;
        auto base_view=drawing::DrawingDocument::create_view(view_source.document_id,view_source_path,view_source_cache.back().mesh);
        auto projected_view=drawing::DrawingDocument::create_view(view_source.document_id,view_source_path,view_source_cache.back().mesh);projected_view.parent_view_id=base_view.id;projected_view.projection_direction=drawing::ProjectionDirection::Right;projected_view.x=50;
        drawing::TitleBlockField console_title_field;console_title_field.id="NAME";console_title_field.expression="&name";console_title_field.editable=true;console_title_field.write_back=true;
        view_document.sheets.front().title_block_fields={console_title_field};
        view_document.sheets.front().views={projected_view,base_view};const auto view_file=directory/(stem+"-drawing-views.drwz");view_document.save(view_file);
        json_run("open",{{"path",document::path_to_utf8(view_file)}});flush();
        check(run("drawing.view.list").data.at("total")==2,"GUI view query lost projected hierarchy");
        auto* drawing_window=dynamic_cast<DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));check(drawing_window,"Drawing workspace missing");
        auto* regenerate_view=window.findChild<QAction*>("regenerateDrawingViewAction");check(regenerate_view&&regenerate_view->isEnabled(),"GUI view regeneration disabled");regenerate_view->trigger();flush();
        check(json_run("drawing.view.get",{{"view",base_view.id}}).data.at("model_annotations").get<int>()>0,"GUI regeneration omitted common model annotations");
        check(json_run("drawing.view.references",{{"view",base_view.id}}).data.at("total").get<int>()>0,"GUI view lacks persisted original references");
        drawing_window->select_view(base_view.id);flush();auto* delete_view=window.findChild<QAction*>("deleteDrawingViewAction");check(delete_view&&delete_view->isEnabled(),"GUI view deletion disabled");delete_view->trigger();flush();
        check(run("drawing.view.list").data.at("total")==0,"GUI view deletion left projected descendants");run("undo");check(run("drawing.view.list").data.at("total")==2,"GUI view deletion Undo lost the hierarchy");
        json_run("drawing.view.set",{{"view",base_view.id},{"x_mm",110},{"name","Z konzole"}});flush();
        check(json_run("drawing.view.get",{{"view",projected_view.id}}).data.at("x_mm")==60,"Console did not move the projected child");
        drawing_window->select_view(base_view.id);auto* edit_view=window.findChild<QAction*>("editDrawingViewAction");check(edit_view&&edit_view->isEnabled(),"View properties disabled");edit_view->trigger();flush();
        auto* view_properties=window.findChild<QDialog*>("drawingViewProperties");check(view_properties&&view_properties->findChild<QLineEdit*>("drawingViewName")->text()=="Z konzole","View dialog did not consume console edits");
        view_properties->findChild<QDoubleSpinBox*>("drawingViewX")->setValue(120);
        check(window.execute_console_command("undo").code=="editing_in_progress","View preview allowed conflicting Undo");
        view_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("drawingViewProperties")&&json_run("drawing.view.get",{{"view",projected_view.id}}).data.at("x_mm")==70,"GUI did not share the view edit operation");
        run("undo");check(json_run("drawing.view.get",{{"view",projected_view.id}}).data.at("x_mm")==60,"GUI view edit Undo did not restore the child");
        const auto console_projection=json_run("drawing.view.create",{{"sheet",view_document.sheets.front().id},{"parent_view",base_view.id},{"projection_direction","top"},{"distance_mm",45}}).data.at("view").get<std::string>();flush();
        check(run("drawing.view.list").data.at("total")==3&&json_run("drawing.view.get",{{"view",console_projection}}).data.at("parent_view")==base_view.id,"Console-created projection was not displayed");
        const auto offered_annotations=json_run("drawing.annotation.list",{{"view",base_view.id},{"mode","show"}}).data.at("items");
        check(!offered_annotations.empty(),"Console did not offer model annotations");
        const auto annotation_ref=offered_annotations[0].at("reference");
        const commands::Json annotation_request={{"views",commands::Json::array({commands::Json{{"view",base_view.id},{"selected",commands::Json::array({annotation_ref})}}})}};
        json_run("drawing.annotation.show_erase",annotation_request);flush();
        const auto visible_annotations=[&]{return json_run("drawing.annotation.list",{{"view",base_view.id},{"mode","erase"}}).data.at("items");};
        check(visible_annotations().size()==1&&visible_annotations()[0].at("reference")==annotation_ref,"Console Show/Erase changed the wrong annotation");
        run("undo");flush();check(visible_annotations().empty(),"Console Show/Erase Undo failed");
        drawing_window->select_view(base_view.id);auto* show_erase=window.findChild<QAction*>("drawingShowEraseAction");check(show_erase&&show_erase->isEnabled(),"GUI Show/Erase disabled");
        show_erase->trigger();flush();auto* annotation_dialog=window.findChild<QDialog*>("drawingShowEraseDialog");check(annotation_dialog,"Show/Erase properties missing");
        const commands::Json blocked_annotation={{"command","drawing.annotation.show_erase"},{"arguments",annotation_request}};
        check(window.execute_console_command(QString::fromStdString(blocked_annotation.dump())).code=="editing_in_progress","Console modified annotations during GUI preview");
        annotation_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        const auto projected_curves=drawing::projected_measurement_curves(*drawing_window->document_for_test().find_view(base_view.id));
        const auto chosen_curve=std::ranges::find_if(projected_curves,[](const auto& c){return c.line&&c.points.size()>1&&std::hypot(c.points.back().x-c.points.front().x,c.points.back().y-c.points.front().y)>1e-6;});
        check(chosen_curve!=projected_curves.end(),"Console dimension fixture has no projected line");
        const commands::Json dimension_ref={{"owner",chosen_curve->source.owner_id},{"key",chosen_curve->source.semantic_key},{"instance_path",chosen_curve->source.instance_path}};
        const commands::Json first_attachment={{"kind","curve_point"},{"reference",dimension_ref},{"parameter",0}},second_attachment={{"kind","curve_point"},{"reference",dimension_ref},{"parameter",.5}};
        const auto console_dimension=json_run("drawing.dimension.create",{{"view",base_view.id},{"attachments",commands::Json::array({first_attachment,second_attachment})}}).data.at("dimension").get<std::string>();flush();
        check(drawing_window->annotation_handle_for_test(console_dimension,0,true).has_value(),"Console-created dimension is not displayed in GUI");
        json_run("drawing.dimension.set",{{"dimension",console_dimension},{"style",{{"prefix","GUI="}}}});flush();
        check(drawing_window->document_for_test().sheets.front().dimensions.back().style.prefix=="GUI=","Console dimension properties did not reach GUI");
        json_run("drawing.dimension.delete",{{"dimension",console_dimension}});flush();check(!drawing_window->annotation_handle_for_test(console_dimension,0,true).has_value(),"Console deletion left a GUI dimension");
        run("undo");flush();check(drawing_window->annotation_handle_for_test(console_dimension,0,true).has_value(),"Console dimension Undo did not restore GUI");
        const auto title_args=commands::Json{{"sheet",view_document.sheets.front().id},{"values",{{"NAME","Console title"}}}};
        json_run("drawing.title.set",title_args);flush();
        check(json_run("drawing.title.get",{{"sheet",view_document.sheets.front().id}}).data.at("fields")[0].at("value")=="Console title","Console title did not update authoritative source");
        auto* title_action=window.findChild<QAction*>("editDrawingTitleBlockAction");check(title_action&&title_action->isEnabled(),"Title properties disabled");title_action->trigger();flush();
        auto* title_dialog=window.findChild<QDialog*>("drawingTitleBlockProperties");check(title_dialog,"Title properties missing");
        auto* title_editor=title_dialog->findChild<QLineEdit*>("titleBlockField:NAME");check(title_editor&&title_editor->text()=="Console title","GUI title did not consume console changes");
        const commands::Json blocked_title={{"command","drawing.title.set"},{"arguments",title_args}};
        check(window.execute_console_command(QString::fromStdString(blocked_title.dump())).code=="editing_in_progress","Console overwrote pending title properties");
        title_editor->setText("GUI title");title_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("drawingTitleBlockProperties")&&json_run("drawing.title.get",{{"sheet",view_document.sheets.front().id}}).data.at("fields")[0].at("value")=="GUI title","GUI title did not use shared source writeback");
        const auto console_pdf=json_run("export.pdf",{{"path",document::path_to_utf8(directory/(stem+"-drawing.pdf"))}}).data;
        check(console_pdf.at("pages")==1&&console_pdf.at("model_changed")==false&&console_pdf.at("bytes").get<std::uint64_t>()>1000,"Console PDF did not use the shared export");
        const auto console_dxf_path=directory/(stem+"-drawing.dxf"),gui_dxf_path=directory/(stem+"-drawing-gui.dxf");
        const auto console_dxf=json_run("export.dxf",{{"path",document::path_to_utf8(console_dxf_path)},{"sheet",view_document.sheets.front().id}}).data;
        drawing_window->export_dxf(gui_dxf_path);
        QFile console_dxf_file(QString::fromStdString(document::path_to_utf8(console_dxf_path))),gui_dxf_file(QString::fromStdString(document::path_to_utf8(gui_dxf_path)));
        check(console_dxf.at("model_changed")==false&&console_dxf_file.open(QIODevice::ReadOnly)&&gui_dxf_file.open(QIODevice::ReadOnly)&&console_dxf_file.readAll()==gui_dxf_file.readAll(),"GUI and console Drawing DXF differ");
        const auto console_image_path=directory/(stem+"-drawing.png");
        const auto console_image=json_run("export.image",{{"path",document::path_to_utf8(console_image_path)},{"sheet",view_document.sheets.front().id},{"dpi",127},{"crop_mm",{0,0,80,60}}}).data;
        const QImage decoded_image(QString::fromStdString(document::path_to_utf8(console_image_path)));
        check(decoded_image.size()==QSize(400,300)&&console_image.at("model_changed")==false,"Console sheet image output invalid");
        check(window.grab().save(QString::fromStdString((directory/"command-drawing-views.png").string())),"Drawing view screenshot failed");
        json_run("close",{{"discard",true}});
        run(QString::fromStdString(activate.dump()));flush();
        const auto construction_native = test::construction_query_fixture();
        const auto construction_path = directory / (stem + "-constructions.prtz");
        construction_native.save(construction_path);
        json_run("open", {{"path", document::path_to_utf8(construction_path)}}); flush();
        const auto construction_before = run("documents").data;
        check(json_run("construction.list", commands::Json::object()).data.at("total") == 7, "GUI console construction list failed");
        const auto& construction_curve = construction_native.constructions[3];
        test::check_construction_child(json_run("construction.get", {{"construction", construction_curve.curve_points[1].id}}).data,
            construction_curve, construction_native.body_history.active_body_id());
        check(run("documents").data == construction_before, "GUI construction query changed document state");
        json_run("close", {{"discard", true}}); run(QString::fromStdString(activate.dump())); flush();

        run(QString::fromStdString("new part "+stem+"-construction-edit"));flush();
        const auto created_plane=json_run("construction.create",{{"kind","plane"},{"name","Console Plane"},
            {"base_plane","xy"},{"offset_mm",12.5}}).data;flush();
        const auto plane_id=created_plane.at("construction").get<std::string>();
        const auto edit_plane=[&]() {
            QTreeWidgetItem* item=nullptr;
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==plane_id) {item=*it;break;}
            check(item,"CLI-created construction missing from tree");window.show_tree_item_properties(item);flush();
            for(auto* dialog:window.findChildren<QDialog*>())
                if(dialog->findChild<QDoubleSpinBox*>("constructionOffset")) return dialog;
            throw std::runtime_error("Construction Properties missing");
        };
        auto* plane_dialog=edit_plane();auto* plane_offset=plane_dialog->findChild<QDoubleSpinBox*>("constructionOffset");
        check(std::abs(plane_offset->value()-12.5)<1e-8,"Properties did not consume console-created plane");
        const commands::Json plane_patch={{"command","construction.set"},{"arguments",{{"construction",plane_id},{"offset_mm",15}}}};
        check(window.execute_console_command(QString::fromStdString(plane_patch.dump())).code=="editing_in_progress","CLI construction set overwrote pending dialog");
        plane_offset->setValue(21.25);plane_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(json_run("construction.get",{{"construction",plane_id}}).data.at("offset_mm")==12.5,"Cancelled plane properties committed");
        plane_dialog=edit_plane();plane_dialog->findChild<QDoubleSpinBox*>("constructionOffset")->setValue(21.25);
        plane_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(json_run("construction.get",{{"construction",plane_id}}).data.at("offset_mm")==21.25,"GUI OK did not share construction transaction");
        run("undo");check(json_run("construction.get",{{"construction",plane_id}}).data.at("offset_mm")==12.5,"GUI construction Undo failed");
        json_run("construction.set",{{"construction",plane_id},{"offset_mm",15}});flush();
        plane_dialog=edit_plane();check(std::abs(plane_dialog->findChild<QDoubleSpinBox*>("constructionOffset")->value()-15)<1e-8,"Properties did not consume construction.set");
        plane_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        const auto made_curve=json_run("construction.create",{{"kind","curve3d"},{"name","Console rounded curve"},
            {"curve_type","polyline"},{"rounding_enabled",true},{"points",commands::Json::array({
                commands::Json{{"values",{{"x",0},{"y",0}}}},commands::Json{{"values",{{"x",10},{"y",0}}},{"radius_mm",2}},
                commands::Json{{"values",{{"x",10},{"y",10}}}}})}}).data;flush();
        const auto curve_id=made_curve.at("construction").get<std::string>();
        const auto curve_middle=made_curve.at("children")[1].get<std::string>();
        const auto edit_curve=[&]() {
            QTreeWidgetItem* item=nullptr;
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==curve_id) {item=*it;break;}
            check(item,"CLI-created curve missing from tree");window.show_tree_item_properties(item);flush();
            for(auto* dialog:window.findChildren<QDialog*>())
                if(dialog->findChild<QComboBox*>("curve3DType")) return dialog;
            throw std::runtime_error("Curve Properties missing");
        };
        auto* curve_dialog=edit_curve();
        check(curve_dialog->findChild<QTableWidget*>("curve3DPoints")->rowCount()==4 &&
            curve_dialog->findChild<QTableWidget*>("curve3DPoints")->item(3,0)!=nullptr &&
            std::abs(curve_dialog->findChild<QDoubleSpinBox*>("curve3DRadius2")->value()-2)<1e-8,"GUI lost CLI curve points/radius");
        curve_dialog->findChild<QDoubleSpinBox*>("curve3DRadius2")->setValue(3);
        curve_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(json_run("construction.get",{{"construction",curve_middle}}).data.at("radius_mm")==2,"Curve Cancel committed pending radius");
        curve_dialog=edit_curve();curve_dialog->findChild<QDoubleSpinBox*>("curve3DRadius2")->setValue(3);
        curve_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(json_run("construction.get",{{"construction",curve_middle}}).data.at("radius_mm")==3,"GUI curve OK did not share model transaction");
        run("undo");check(json_run("construction.get",{{"construction",curve_middle}}).data.at("radius_mm")==2,"GUI curve Undo lost radius");
        verify_inline_radius(curve_id,curve_middle,directory/(stem+"-construction-edit.prtz"),3);
        json_run("construction.set",{{"construction",curve_id},{"curve_type","interpolating_spline"}});flush();
        curve_dialog=edit_curve();check(curve_dialog->findChild<QComboBox*>("curve3DType")->currentData().toInt()==
            static_cast<int>(document::Curve3DType::InterpolatingSpline),"GUI did not consume CLI spline type");
        curve_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        const auto remove_tree_construction=[&](const std::string& object) {
            QTreeWidgetItem* item=nullptr;
            for(QTreeWidgetItemIterator i(model_tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==object&&
                ((*i)->data(0,Qt::UserRole+3).toString()=="part-construction"||(*i)->data(0,Qt::UserRole+3).toString()=="assembly-construction")){item=*i;break;}
            check(item,"Construction removal row is missing");model_tree->clearSelection();model_tree->setCurrentItem(item);item->setSelected(true);model_tree->scrollToItem(item);flush();
            bool invoked=false;QString issue;QTimer messages;messages.setInterval(10);
            QObject::connect(&messages,&QTimer::timeout,[&]{if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if(auto* yes=box->button(QMessageBox::Yes))yes->click();else{issue=box->text();box->accept();}
            }});
            messages.start();QTimer::singleShot(0,&window,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* action:menu->actions())if(action->objectName()=="deleteHistoryObject"||action->text()==QObject::tr("Odstranit")) {
                    invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;
                }menu->close();
            });
            model_tree->customContextMenuRequested(model_tree->visualItemRect(item).center());messages.stop();flush();
            if(auto* confirmation=window.findChild<QDialog*>("deleteHistoryDialog");confirmation&&confirmation->isVisible()) {
                confirmation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            }
            check(invoked&&issue.isEmpty(),"GUI construction removal failed");
        };
        remove_tree_construction(curve_id);check(json_run("construction.list",commands::Json::object()).data.at("total")==1,"GUI root curve removal left its owned Points");
        run("undo");check(json_run("construction.get",{{"construction",curve_middle}}).data.at("parent")==curve_id,"GUI construction Undo lost owned Points");
        json_run("construction.delete",{{"construction",curve_id}});flush();
        check(json_run("construction.list",commands::Json::object()).data.at("total")==1,"Console construction removal left the root Curve");
        json_run("close",{{"discard",true}});
        run(QString::fromStdString("new assembly "+stem+"-construction-delete"));
        const auto assembly_axis=json_run("construction.create",{{"kind","axis"},{"name","Axis to remove"}}).data.at("construction").get<std::string>();flush();
        remove_tree_construction(assembly_axis);check(json_run("construction.list",commands::Json::object()).data.at("total")==0,"Assembly menu removal left its construction");
        run("undo");json_run("construction.delete",{{"construction",assembly_axis}});run("save");
        check(assembly::AssemblyDocument::load(directory/(stem+"-construction-delete.asmz")).constructions.empty(),"Shared GUI/CLI Assembly removal did not persist");
        const auto assembly_curve=json_run("construction.create",{{"kind","curve3d"},{"name","Assembly rounded curve"},
            {"curve_type","polyline"},{"rounding_enabled",true},{"points",commands::Json::array({
                commands::Json{{"values",{{"x",0},{"y",0}}}},commands::Json{{"values",{{"x",10},{"y",0}}},{"radius_mm",2}},
                commands::Json{{"values",{{"x",10},{"y",10}}}}})}}).data;
        const auto assembly_curve_id=assembly_curve.at("construction").get<std::string>();
        const auto assembly_point=assembly_curve.at("children")[1].get<std::string>();
        const auto curve_file=directory/(stem+"-construction-delete.asmz");
        verify_inline_radius(assembly_curve_id,assembly_point,curve_file,3);
        const auto curve_assembly=run("context").data.at("active_document");
        run("save");
        json_run("new",{{"type","assembly"},{"name",stem+"-curve-context"}});
        const auto curve_occurrence=json_run("component.insert",{{"source",curve_assembly}}).data.at("instance_path").get<std::string>();
        json_run("component.insert",{{"source",curve_assembly}});
        json_run("component.activate",{{"instance_path",curve_occurrence}});flush();
        window.show_parameter_dimensions(assembly_curve_id);flush();
        std::size_t offered_radius=0;
        for(const auto& dimension:view->mesh().dimensions)
            if(dimension.reference.owner_id==assembly_point&&dimension.reference.semantic_key=="parameter:radius") {
                ++offered_radius;
                check(dimension.reference.instance_path==curve_occurrence,"Radius offered on the wrong Assembly occurrence");
            }
        check(offered_radius==1,"Repeated Assembly offered duplicate or missing radius dimensions");
        verify_inline_radius(assembly_curve_id,assembly_point,curve_file,3);
        json_run("component.deactivate",commands::Json::object());
        json_run("close",{{"discard",true}});
        json_run("activate",{{"document",curve_assembly}});
        json_run("close",{{"discard",true}});run(QString::fromStdString(activate.dump()));flush();
        for(const std::string kind:{"extrusion","revolution"}) {
            run(QString::fromStdString("new part "+stem+"-"+kind));flush();
            commands::Json target_upper,target_lower,target_replacement;
            if(kind=="extrusion") {
                const auto plane=[&](const char* name,double offset){return json_run("construction.create",{{"kind","plane"},{"name",name},{"base_plane","xy"},{"offset_mm",offset}}).data;};
                target_upper=plane("Upper",7);target_lower=plane("Lower",-3);target_replacement=plane("Replacement",11);
            }
            const auto sketch=json_run("sketch.create",{{"name","Profile"},{"plane","XY"}}).data.at("sketch");
            json_run("sketch.rectangle.create",{{"sketch",sketch},{"first",{2,0}},{"second",{4,10}}});
            commands::Json args={{"sketch",sketch}};
            args["parameters"]=zima::test::feature_profile_parameters(5);
            if(kind!="extrusion")args["parameters"]["sides"][0]["operation"]="revolution";
            if(kind!="extrusion")args["parameters"]["sides"][0]["angle_degrees"]=360;
            if(kind!="extrusion") {
                const auto axis=json_run("sketch.segment.create",{{"sketch",sketch},{"first",{0,0}},{"second",{0,10}}}).data.at("geometry");
                json_run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});args["parameters"]["axis_segment_id"]=axis;
            }
            const auto created=json_run("feature.create",args).data;flush();
            const auto id=created.at("container").get<std::string>();
            const auto* field="featureSideValue0";
            const auto* key=kind=="extrusion"?"length":"angle_degrees";
            const double initial=kind=="extrusion"?5:360,changed=kind=="extrusion"?8:90;
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){item=*it;break;}
                check(item,"CLI-created profile missing from tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>(field))return dialog;
                throw std::runtime_error("Profile Properties missing");
            };
            const auto get=[&](){return json_run("feature.get",{{"container",id}}).data.at("parameters");};
            run("save");
            const auto batch_path=directory/(stem+"-"+kind+".prtz");
            const auto batch_input=zima::test::load_part_with_properties(batch_path);
            auto batch_operations=commands::Json::array();
            for(const auto& point:batch_input.sketches.front().points)if(std::abs(point.x-4)<1e-9)
                batch_operations.push_back({{"command","sketch.point.move"},{"arguments",{{"point",point.id},{"position",{5,point.y}}}}});
            check(batch_operations.size()==2,"GUI Part batch fixture lacks vertices");
            check(json_run("feature.sketch.edit",{{"container",id},{"operations",batch_operations}}).data.at("body_calculated")==true,"GUI Part batch did not calculate");
            run("save");std::vector<kernel::BodyResult> batch_cache;
            static_cast<void>(zima::test::load_part_with_properties(batch_path,&batch_cache));
            check(std::abs(batch_cache.back().volume-(kind=="extrusion"?150:210*std::acos(-1.0)))<1e-6,"GUI Part batch saved incorrect volume");
            auto* batch_dialog=edit();batch_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("undo");flush();
            auto* dialog=edit();check(std::abs(dialog->findChild<QDoubleSpinBox*>(field)->value()-initial)<1e-8,"Properties lost CLI profile dimension");
            auto changed_parameters=get();changed_parameters["sides"][0][key]=changed;
            commands::Json patch={{"command","feature.set"},{"arguments",{{"container",id},{"parameters",changed_parameters}}}};
            check(window.execute_console_command(QString::fromStdString(patch.dump())).code=="editing_in_progress","CLI overwrote pending profile dialog");
            dialog->findChild<QDoubleSpinBox*>(field)->setValue(changed);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(get().at("sides")[0].at(key)==initial,"Profile Cancel committed a change");
            dialog=edit();auto* result_type=dialog->findChild<QComboBox*>("featureResult");
            check(result_type,"Profile result type missing");result_type->setCurrentIndex(2);
            dialog->findChild<QDoubleSpinBox*>("featureThickness")->setValue(.25);
            dialog->findChild<QComboBox*>("featureThinSide")->setCurrentIndex(2);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("result_type")=="thin" && get().at("thin_thickness")==.25,"GUI Thin OK did not calculate the wall");
            run("save");std::vector<kernel::BodyResult> thin_cache;
            static_cast<void>(zima::test::load_part_with_properties(directory/(stem+"-"+kind+".prtz"),&thin_cache));
            check(std::abs(thin_cache.back().volume-(kind=="extrusion"?30:36*std::acos(-1.0)))<1e-6,"GUI Thin OK saved a solid instead of a wall");
            run("undo");check(get().at("result_type")=="solid","Undo did not restore the solid profile");
            dialog=edit();dialog->findChild<QDoubleSpinBox*>(field)->setValue(changed);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("sides")[0].at(key)==changed,"Profile GUI OK did not commit shared operation");
            run("undo");check(get().at("sides")[0].at(key)==initial,"Profile GUI Undo lost original dimension");
            json_run("feature.set",{{"container",id},{"parameters",changed_parameters}});flush();
            dialog=edit();check(std::abs(dialog->findChild<QDoubleSpinBox*>(field)->value()-changed)<1e-8,"Properties did not consume CLI profile edit");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("save");
            std::vector<kernel::BodyResult> cache;
            const auto native=zima::test::load_part_with_properties(directory/(stem+"-"+kind+".prtz"),&cache);
            check(native.history.front().id==id && std::abs(cache.back().volume-(kind=="extrusion"?160:30*std::acos(-1.0)))<1e-6,"GUI profile saved incorrect geometry");
            if(kind=="extrusion") {
                auto bounded=get();bounded["sides"][1]["operation"]="extrude";
                for(int i=0;i<2;++i){
                    bounded["sides"][i]["extrusion_extent"]="up_to";
                    document::ExtrusionParameters::EndTarget target;target.kind=document::EndTargetKind::Plane;target.reference={(i==0?target_upper:target_lower).at("entity").get<std::string>(),"plane",{}};
                    document::FeatureParameters definition;definition.sides[0].targets={target};
                    bounded["sides"][i]["targets"]=document::serialize_feature_parameters(definition)["sides"][0]["targets"];
                }
                json_run("feature.set",{{"container",id},{"parameters",bounded}});flush();
                const auto choose_replacement=[&](QDialog* properties) {
                    FeatureParameterPanel* panel{};
                    for(auto* widget:properties->findChildren<QWidget*>())if(auto* candidate=dynamic_cast<FeatureParameterPanel*>(widget)){panel=candidate;break;}
                    auto* field=panel?panel->target_control(0):nullptr;check(field,"End target field missing");
                    const QPointF position=field->rect().center(),global=field->mapToGlobal(position.toPoint());
                    QMouseEvent press(QEvent::MouseButtonPress,position,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                    QMouseEvent release(QEvent::MouseButtonRelease,position,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(field,&press);QApplication::sendEvent(field,&release);flush();
                    std::optional<QPointF> hit;
                    for(int y=12;y<view->height()-12&&!hit;y+=4)for(int x=12;x<view->width()-12&&!hit;x+=4) {
                        const auto candidates=view->selection_candidates_at(QPointF(x,y));
                        if(!candidates.empty()&&candidates.front().owner_id==target_replacement.at("entity").get<std::string>()&&candidates.front().semantic_key=="plane")hit=QPointF(x,y);
                    }
                    check(hit.has_value(),"Original replacement plane not offered by shared target picker");
                    const QPointF global_hit=view->mapToGlobal(hit->toPoint());
                    QMouseEvent move(QEvent::MouseMove,*hit,global_hit,Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                    QMouseEvent down(QEvent::MouseButtonPress,*hit,global_hit,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                    QMouseEvent up(QEvent::MouseButtonRelease,*hit,global_hit,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&move);QApplication::sendEvent(view,&down);QApplication::sendEvent(view,&up);flush();
                    const auto pending=dynamic_cast<PrimitivePropertiesDialog*>(properties)->pending_value();
                    check(pending.feature.sides[0].targets.size()==1&&pending.feature.sides[0].targets.front().reference.owner_id==target_replacement.at("entity").get<std::string>(),"GUI click did not resolve the original target plane");
                };
                dialog=edit();check(dialog->findChild<QComboBox*>("featureSideEnd1")->currentIndex()==1,"GUI lost reverse end condition");
                choose_replacement(dialog);
                check(get().at("sides")[0].at("targets")[0].at("owner")==target_upper.at("entity"),"Pending target selection changed committed document");
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                check(get().at("sides")[0].at("targets")[0].at("owner")==target_upper.at("entity"),"Target Cancel lost original reference");
                dialog=edit();choose_replacement(dialog);
                auto* reverse_condition=dialog->findChild<QComboBox*>("featureSideEnd1");reverse_condition->setCurrentIndex(0);
                dialog->findChild<QDoubleSpinBox*>("featureSideValue1")->setValue(4);
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(get().at("sides")[0].at("targets")[0].at("owner")==target_replacement.at("entity"),"GUI OK lost original target identity");
                run("save");std::vector<kernel::BodyResult> target_cache;
                static_cast<void>(zima::test::load_part_with_properties(directory/(stem+"-"+kind+".prtz"),&target_cache));
                check(std::abs(target_cache.back().volume-300)<1e-6,"GUI end target used container origin instead of offset plane");
                run("undo");check(get().at("sides")[0].at("targets")[0].at("owner")==target_upper.at("entity"),"GUI target Undo did not restore the previous reference");
            }
            json_run("close",{{"discard",true}});run(QString::fromStdString(activate.dump()));flush();
        }
        for(const auto kind:{document::FeatureKind::Sweep2D,document::FeatureKind::Sweep3D,document::FeatureKind::HelicalSweep}) {
            const bool helical=kind==document::FeatureKind::HelicalSweep;
            const bool planar=kind==document::FeatureKind::Sweep2D;
            const std::string prefix=helical?"helical":planar?"sweep2d":"sweep3d";
            auto native=document::PartDocument::create_default();native.name=stem+"-"+prefix;
            auto feature=test_support::sweep_fixture(kind);
            if(!helical) {
                (planar?feature.sweep2d.result_type:feature.sweep3d.result_type)=document::ProfileResultType::Thin;
                (planar?feature.sweep2d.thin_mode:feature.sweep3d.thin_mode)=document::ThinMode::Symmetric;
                (planar?feature.sweep2d.thickness:feature.sweep3d.thickness)=.5;
            }
            native.history={feature};document::BodyHistoryGraph graph;
            static_cast<void>(graph.create_body("Sweep"));graph.insert({document::PartHistoryKind::Feature,feature.id});
            native.set_body_history(graph);native.resolve_constructions();
            {
                const auto name=native.name;native=test_support::standalone_sweep_sources(feature);native.name=name;
                if(helical){native.sketches.front().plane_offset=3;native.resolve_constructions();}
            }
            const auto path=directory/(native.name+".prtz");native.save(path);
            json_run("open",{{"path",document::path_to_utf8(path)}});flush();
            if(helical) {
                const auto created=json_run("helical.create",{{"base_sketch",native.sketches[0].id},
                    {"guide_sketch",native.sketches[1].id},{"profile_sketch",native.sketches[2].id},
                    {"circle",feature.helical.circle_id},{"start_point",feature.helical.start_point_id},
                    {"guide_start_point",feature.helical.guide_start_point_id}}).data;
                feature.id=created.at("container").get<std::string>();flush();
                check(created.at("base_offset_mm")==3,"GUI console creation lost Helical base offset");
                for(std::size_t i=0;i<3;++i)check(created.at("sketches")[i]==native.sketches[i].id,"GUI Helical creation lost source Sketch identity");
            } else {
                const auto source_path=planar?native.sketches.front().id:feature.sweep3d.path.id;
                const auto point=planar?native.sketches.front().segments.front().first_point_id:feature.sweep3d.path.curve_points.front().id;
                const auto created=json_run((prefix+".create").c_str(),{{"source_path",source_path},
                    {"result_type","thin"},{"thin_mode","symmetric"},{"thickness_mm",.5},
                    {"profiles",commands::Json::array({commands::Json{{"sketch",native.sketches.back().id},{"point",point}}})}}).data;
                feature.id=created.at("container").get<std::string>();flush();
                if(planar) {
                    feature.container_origin.id=created.at("path_plane").at("owner").get<std::string>();
                    check(created.at("path_sketch")==source_path,"GUI console creation lost original path Sketch identity");
                } else check(json_run("construction.get",{{"construction",feature.sweep3d.path.id}}).data.at("owning_feature")==feature.id,
                    "GUI console creation lost the path owner");
            }
            const auto* field=helical?"helicalPitch":planar?"sweep2dThickness":"sweep3DThickness";
            const auto* key=helical?"pitch_mm":"thickness_mm";
            const double initial=helical?5:.5,changed=helical?10:1;
            const auto get=[&]{return json_run((prefix+".get").c_str(),{{"container",feature.id}}).data;};
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id){item=*it;break;}
                check(item,"Sweep missing from tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>(field))return dialog;
                throw std::runtime_error("Sweep Properties missing");
            };
            if(helical)for(const bool commit:{false,true}) {
                auto* offset_dialog=edit();auto* value=offset_dialog->findChild<QDoubleSpinBox*>("helicalBaseOffset");
                check(value&&value->value()==3,"Helical Properties lost inherited base offset");value->setValue(7);
                check(get().at("base_offset_mm")==3,"Pending Helical base offset escaped into the document");
                offset_dialog->findChild<QPushButton*>("helicalSketch0")->click();flush();
                bool base_wire=false;
                for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==native.sketches.front().id&&
                    edge.reference.semantic_key.starts_with("circle:"+feature.helical.circle_id)) {
                    base_wire=true;for(const auto& point:edge.points)check(std::abs(point.z-7)<1e-8,
                        "Helical Sketcher displayed the base in the wrong offset plane");
                }
                check(base_wire,"Helical Sketcher lost the adopted base circle");
                window.findChild<QAction*>("finishSketchAction")->trigger();flush();
                check(offset_dialog->isVisible()&&value->value()==7&&get().at("base_offset_mm")==3,
                    "Returning from Helical Sketcher lost pending offset or committed prematurely");
                if(commit)check(offset_dialog->grab().save(QString::fromStdString((directory/"helical-offset-properties.png").string())),
                    "Helical offset Properties screenshot failed");
                offset_dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(get().at("base_offset_mm")== (commit?7:3),"Helical base offset violated OK/Cancel");
            }
            auto* dialog=edit();
            check(dialog->findChild<QDoubleSpinBox*>(field)->value()==initial,"Sweep Properties lost initial dimension");
            commands::Json patch={{"command",prefix+".set"},{"arguments",{{"container",feature.id},{key,changed}}}};
            check(window.execute_console_command(QString::fromStdString(patch.dump())).code=="editing_in_progress","CLI overwrote pending Sweep properties");
            dialog->findChild<QDoubleSpinBox*>(field)->setValue(changed);
            check(get().at(key)==initial,"Pending Sweep property escaped into model query");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(get().at(key)==initial,"Sweep Cancel committed the pending dimension");
            dialog=edit();dialog->findChild<QDoubleSpinBox*>(field)->setValue(changed);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at(key)==changed,"Sweep GUI OK did not use shared transaction");
            run("undo");check(get().at(key)==initial,"Sweep GUI Undo lost the initial dimension");
            run(QString::fromStdString(patch.dump()));flush();
            dialog=edit();check(dialog->findChild<QDoubleSpinBox*>(field)->value()==changed,"Sweep Properties did not consume CLI edit");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("save");
            std::vector<kernel::BodyResult> cache;const auto saved=zima::test::load_part_with_properties(path,&cache);
            const double pi=std::acos(-1.0),expected=helical?pi*.25*std::hypot(2*pi*10,10):80*pi;
            check(saved.history.front().id==feature.id&&!cache.empty()&&std::abs(cache.back().volume-expected)<(helical?expected*.001:1e-5),
                "Sweep GUI/CLI saved incorrect geometry or feature ownership");
            if(helical)check(std::abs(sketcher::Sketch::from_serialized(saved.history.front().helical.sketches[0]).resolved_origin.z-7)<1e-8,
                "Helical GUI confirmation lost the offset base frame");
            if(kind==document::FeatureKind::Sweep3D) {
                const auto first=feature.sweep3d.path.curve_points.front().id;
                const auto last=feature.sweep3d.path.curve_points.back().id;
                json_run("sweep3d.set",{{"container",feature.id},{"path",{
                    {"curve_type","polyline"},{"rounding_enabled",true},{"points",commands::Json::array({
                        commands::Json{{"construction",first}},
                        commands::Json{{"values",{{"x",15},{"z",10}}},{"radius_mm",5}},
                        commands::Json{{"construction",last}}
                    })}}}});
                const auto rounded_path=json_run("construction.get",{{"construction",feature.sweep3d.path.id}}).data;
                verify_inline_radius(feature.id,rounded_path.at("children")[1].get<std::string>(),path,6,true);
                run("undo"); // Restore the straight path before the spline / point tests.
                commands::Json path_patch={{"curve_type","interpolating_spline"},{"points",commands::Json::array({
                    commands::Json{{"construction",first}}, commands::Json{{"values",{{"z",15}}}},
                    commands::Json{{"construction",last},{"values",{{"z",30}}}}
                })}};
                json_run("sweep3d.set",{{"container",feature.id},{"path",path_patch}});flush();
                const auto child_z=[&]{return json_run("construction.get",{{"construction",last}}).data.at("origin_mm")[2].get<double>();};
                for(const bool commit:{false,true}) {
                    dialog=edit();
                    check(dialog->findChild<QComboBox*>("curve3DType")->currentData().toInt()==
                        static_cast<int>(document::Curve3DType::InterpolatingSpline),"Sweep Properties lost CLI path type");
                    auto* rows=dialog->findChild<QTableWidget*>("curve3DPoints");check(rows,"Sweep path table missing");
                    emit rows->cellClicked(2,0);flush();
                    QDialog* point_dialog=nullptr;
                    for(auto* child:window.findChildren<QDialog*>())if(child->isVisible()&&child!=dialog&&child->findChild<QDoubleSpinBox*>("constructionZ")){point_dialog=child;break;}
                    check(point_dialog,"Sweep point Properties did not open");
                    auto* z=point_dialog->findChild<QDoubleSpinBox*>("constructionZ");
                    check(z->value()==30,"Point Properties lost CLI path coordinate");z->setValue(35);
                    point_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(child_z()==30,"Nested point editor committed before Sweep OK");
                    dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                    check(child_z()==(commit?35:30),"Sweep point OK/Cancel violated the shared transaction");
                }
                run("save");cache.clear();static_cast<void>(zima::test::load_part_with_properties(path,&cache));
                check(std::abs(cache.back().volume-140*pi)<1e-5,"GUI-edited Sweep path saved an incorrect volume");
                run("undo");check(child_z()==30,"Sweep path Undo lost the previous coordinate");
                const commands::Json point_reference={{"construction",last},{"index",0},{"reference",{
                    {"owner",get().at("document").get<std::string>()+":origin"},{"key","origin:plane:xy"}}},{"offset_mm",30},{"derive_orientation",false}};
                json_run("construction.reference.set",point_reference);flush();
                for(const bool commit:{false,true}) {
                    dialog=edit();dialog->findChild<QTableWidget*>("curve3DPoints")->selectRow(2);
                    emit dialog->findChild<QTableWidget*>("curve3DPoints")->cellClicked(2,0);flush();
                    QDialog* child=nullptr;for(auto* candidate:window.findChildren<QDialog*>())
                        if(candidate->isVisible()&&candidate!=dialog&&candidate->findChild<QDoubleSpinBox*>("constructionZ")){child=candidate;break;}
                    check(child,"Referenced Sweep Point Properties missing");
                    auto* table=child->findChild<QTableWidget*>("constructionReferenceTable");
                    auto* offset=table?qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3)):nullptr;
                    check(offset&&offset->isEnabled()&&std::abs(offset->value()-30)<1e-7,"Sweep Point Properties lost CLI reference");
                    check(window.execute_console_command(QString::fromStdString(commands::Json{
                        {"command","construction.reference.set"},{"arguments",point_reference}}.dump())).code=="editing_in_progress",
                        "Point reference command interrupted Sweep Properties");
                    offset->setValue(35);child->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(std::abs(child_z()-30)<1e-7,"Referenced Point committed before parent Sweep OK");
                    dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                    check(std::abs(child_z()-(commit?35:30))<1e-7,"Referenced Sweep Point violated parent OK/Cancel");
                }
                run("save");const auto gui_point=*zima::test::load_part_with_properties(path).find_container(feature.id);
                run("undo");check(std::abs(child_z()-30)<1e-7,"Referenced Sweep Point Undo failed");
                auto cli_reference=point_reference;cli_reference["offset_mm"]=35;
                json_run("construction.reference.set",cli_reference);run("save");
                check(*zima::test::load_part_with_properties(path).find_container(feature.id)==gui_point,
                    "GUI and CLI Sweep Point reference produced different native definitions");
                run("undo");json_run("placement.reference.remove",{{"object",last},{"index",0}});

            }
            if(planar) {
                const auto source=json_run("sketch.create",{{"name","Imported station profile"},{"plane","XY"}}).data.at("sketch").get<std::string>();
                const auto circle=json_run("sketch.circle.create",{{"sketch",source},{"center",{0,0}},{"radius_mm",3}}).data.at("geometry").get<std::string>();
                const auto current=get(),station=current.at("stations").back();
                json_run("sweep2d.set",{{"container",feature.id},{"result_type","solid"},
                    {"profiles",commands::Json::array({commands::Json{{"profile",current.at("profiles")[0].at("profile")}},
                        commands::Json{{"sketch",source},{"point",station.at("point")},{"incoming",station.at("incoming")}}})}});flush();
                check(get().at("profiles").size()==2&&get().at("profiles")[1].at("sketch")==source,
                    "GUI console did not adopt the new profile identity");
                dialog=edit();auto* rows=dialog->findChild<QTableWidget*>("sweep2dProfiles");
                check(rows&&rows->rowCount()==2,"Sweep Properties omitted the added profile station");
                dialog->findChild<QPushButton*>("sweep2dStationSketch1")->click();flush();
                check(std::ranges::any_of(view->mesh().edges,[&](const auto& edge){return edge.reference.owner_id==source&&
                    edge.reference.semantic_key.starts_with("circle:"+circle);}),"GUI Sketch editor lost the adopted original circle");
                window.findChild<QAction*>("finishSketchAction")->trigger();flush();
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                check(get().at("profiles").size()==2,"GUI Cancel removed the committed imported profile");
                dialog=edit();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                run("save");cache.clear();const auto profiles_saved=zima::test::load_part_with_properties(path,&cache);
                check(profiles_saved.sketches.empty()&&profiles_saved.history.front().sweep2d.profiles[1].sketch_id==source&&
                    !cache.empty()&&std::abs(cache.back().volume-380*pi/3)<1e-4,
                    "GUI profile confirmation duplicated sources or changed frustum geometry");
                json_run("sweep2d.set",{{"container",feature.id},{"path_plane",{{"owner",feature.container_origin.id},
                    {"key","origin:plane:xy"},{"offset_mm",7}}}});flush();
                dialog=edit();check(dialog->findChild<QComboBox*>("sweep2dPathPlane"),"Path plane combo missing");
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                check(get().at("path_plane").at("offset_mm")==7,"Properties Cancel lost the CLI path plane");
                dialog=edit();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                run("save");cache.clear();const auto plane_saved=zima::test::load_part_with_properties(path,&cache);
                const auto path_sketch=sketcher::Sketch::from_serialized(plane_saved.history.front().sweep2d.path_sketch);
                check(plane_saved.history.front().sweep2d.path_plane->owner_id==feature.container_origin.id&&
                    std::abs(path_sketch.resolved_origin.z-7)<1e-8&&!cache.empty()&&std::abs(cache.back().volume-380*pi/3)<1e-4,
                    "GUI Properties did not preserve the assigned path plane and offset");
            }
            run("save");std::vector<kernel::BodyResult> reference_cache;
            static_cast<void>(zima::test::load_part_with_properties(path,&reference_cache));
            check(!reference_cache.empty(),"Sweep reference fixture has no calculated body");
            const auto reference_volume=reference_cache.back().volume;
            const auto owner=get().at("document").get<std::string>();
            const commands::Json reference={{"container",feature.id},{"index",0},
                {"reference",{{"owner",owner+":origin"},{"key","origin:plane:yz"}}},{"offset_mm",3}};
            json_run((prefix+".reference.set").c_str(),reference);flush();
            const auto placed_x=[&]{return json_run("placement.get",{{"object",feature.id}}).data.at("placement").at("x").get<double>();};
            for(bool accept:{false,true}) {
                QPointer<QDialog> properties=edit();
                auto* rows=properties->findChild<QTableWidget*>(kind==document::FeatureKind::Sweep3D?"constructionReferenceTable":"sweepPlacementReferences");
                auto* offset=rows?qobject_cast<QDoubleSpinBox*>(rows->cellWidget(0,3)):nullptr;
                if(!offset||!offset->isEnabled()||std::abs(offset->value()-3)>=1e-7)
                    throw std::runtime_error(prefix+" Properties reference offset: rows="+
                        std::to_string(rows?rows->rowCount():-1)+", value="+
                        (offset?std::to_string(offset->value()):"missing")+", enabled="+
                        std::to_string(offset&&offset->isEnabled())+", placement="+
                        json_run("placement.get",{{"object",feature.id}}).data.dump());
                const auto blocked=window.execute_console_command(QString::fromStdString(
                    commands::Json{{"command",prefix+".reference.set"},{"arguments",reference}}.dump()));
                check(!blocked.ok&&blocked.code=="editing_in_progress","Sweep reference command interrupted Properties");
                offset->setValue(4);check(std::abs(placed_x()-3)<1e-7,"Pending Sweep reference escaped into the document");
                properties->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(!properties || !properties->isVisible(),"Sweep reference Properties did not close after OK/Cancel");
                const auto actual_x=placed_x();
                if(std::abs(actual_x-(accept?4:3))>=1e-7)
                    throw std::runtime_error(prefix+" reference "+(accept?"OK":"Cancel")+" expected X="+
                        std::to_string(accept?4:3)+", got "+std::to_string(actual_x));

            }
            run("undo");check(std::abs(placed_x()-3)<1e-7,"Sweep reference GUI Undo failed");run("redo");run("save");
            reference_cache.clear();const auto reference_saved=zima::test::load_part_with_properties(path,&reference_cache);
            check(reference_saved.find_container(feature.id)&&reference_saved.find_container(feature.id)->placement.x==4&&
                !reference_saved.find_container(feature.id)->placement.references.empty()&&
                reference_saved.find_container(feature.id)->placement.references.front().owner_id==owner+":origin"&&
                reference_saved.find_container(feature.id)->placement.references.front().offset==4&&
                !reference_cache.empty()&&std::abs(reference_cache.back().volume-reference_volume)<std::max(1e-5,reference_volume*.001),
                "Sweep reference GUI lost native placement or changed its volume");
            json_run("close",{{"discard",true}});run(QString::fromStdString(activate.dump()));flush();
        }
        {
            const auto previous_document=run("context").data.at("active_document");
            json_run("new",{{"type","part"},{"name",stem+"-opening"}});
            zima::test::gui_rectangular_profile(window,40,40,40);
            const auto created=json_run("opening.create",{{"type","metric"},{"designation","M10"},{"bore_length_mm",20},
                {"thread_length_mm",10},{"chamfer_enabled",false},{"drill_point_enabled",false},{"placement",{{"z",-20}}}}).data;
            const auto opening_id=created.at("container").get<std::string>();flush();
            const auto get=[&]{return json_run("opening.get",{{"container",opening_id}}).data;};
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==opening_id&&(*it)->data(0,Qt::UserRole+3).toString()=="part-container"){item=*it;break;}
                check(item,"CLI opening is missing from the tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>("threadBoreLength"))return dialog;
                throw std::runtime_error("Opening Properties did not open");
            };
            for(const bool commit:{false,true}) {
                auto* dialog=edit();auto* depth=dialog->findChild<QDoubleSpinBox*>("threadBoreLength");
                check(depth->value()==20,"Opening Properties lost the CLI depth");depth->setValue(24);flush();
                check(get().at("bore_length_mm")==20,"Opening preview committed before OK");
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(get().at("bore_length_mm")== (commit?24:20),"Opening OK/Cancel did not use the shared transaction");
            }
            run("undo");check(get().at("bore_length_mm")==20,"Opening Properties Undo lost its original depth");
            auto* dialog=edit();auto* size=dialog->findChild<QComboBox*>("threadSize");
            size->setCurrentIndex(size->findData("M12"));flush();
            const auto catalog=json_run("thread.catalog",{{"standard","metric"},{"designation","M12"}}).data.at("items")[0];
            const double bore=catalog.at("internal_root_diameter_mm").get<double>();
            check(std::abs(dialog->findChild<QDoubleSpinBox*>("threadProfileDiameter")->value()-bore)<1e-8,"GUI catalog selection differs from CLI");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("designation")=="M12","GUI catalog selection was not committed");
            const auto file=directory/(stem+"-opening.prtz");run("save");
            std::vector<kernel::BodyResult> calculated;static_cast<void>(zima::test::load_part_with_properties(file,&calculated));
            check(std::abs(calculated.back().volume-(64000-std::acos(-1.0)*bore*bore/4*20))<1e-5,"GUI-edited opening saved an incorrect volume");
            const auto select_inline_size=[&] {
                window.show_parameter_dimensions(opening_id);flush();
                window.edit_dimension_inline(inline_candidate(opening_id,"parameter:thread_designation"));
                QEventLoop wait;QTimer::singleShot(30,&wait,&QEventLoop::quit);wait.exec();
                auto* sizes=window.findChild<QComboBox*>("inlineThreadSizeEdit");
                check(sizes&&sizes->findText("M14")>=0,"Inline thread catalog missing");
                const auto index=sizes->findText("M14");sizes->setCurrentIndex(index);
                QMetaObject::invokeMethod(sizes,"activated",Q_ARG(int,index));sizes->hidePopup();flush();
            };
            select_inline_size();check(get().at("designation")=="M14","Inline thread size did not commit");
            const auto inline_opening=get();select_inline_size();
            check(get()==inline_opening,"Unchanged inline thread size created a transaction");
            const auto inline_native=saved_bytes(file);
            run("undo");check(get().at("designation")=="M12","Inline thread size Undo failed");
            json_run("opening.set",{{"container",opening_id},{"designation","M14"}});
            check(saved_bytes(file)==inline_native,"Inline and CLI thread catalog native files differ");
            run("undo");window.finish_parameter_dimensions();flush();
            const auto targets=nlohmann::json::array({{{"owner",get().at("document").get<std::string>()+":origin"},
                {"key","origin:plane:xy"},{"label","Origin XY"}}});
            json_run("opening.set",{{"container",opening_id},{"bore_end","up_to"},{"bore_targets",targets},
                {"thread_end","up_to"},{"thread_targets",targets}});
            dialog=edit();
            check(dialog->findChild<QComboBox*>("threadEnd")->currentData()=="up_to"&&
                dialog->findChild<QComboBox*>("threadLengthEnd")->currentData()=="up_to"&&
                dialog->findChild<QLineEdit*>("threadBoreEndTarget")->text()=="Origin XY"&&
                dialog->findChild<QLineEdit*>("threadLengthEndTarget")->text()=="Origin XY", "Opening Properties lost CLI end references");
            const QPointer<QDialog> target_dialog(dialog);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check((!target_dialog||!target_dialog->isVisible())&&get().at("bore_targets")[0].at("owner")==targets[0].at("owner"),"Opening Properties did not preserve the original end target");
            check(json_run("opening.components",{{"container",opening_id}}).data.at("total")==2,"Opening component query differs from Tree");
            const auto removed=json_run("opening.component.remove",{{"container",opening_id},{"role","thread"}}).data;flush();
            check(removed.at("changed")==true&&removed.at("body_calculated")==true&&get().at("type")=="plain","Opening console did not remove thread sheet");
            dialog=edit();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("undo");flush();
            component_menu_action(opening_id,"part-opening-component","thread","deleteOpeningComponent");
            check(get().at("type")=="plain"&&json_run("opening.components",{{"container",opening_id}}).data.at("total")==1,"Opening menu did not share component removal");
            run("undo");check(get().at("type")=="metric","Opening component Undo lost original thread");

            json_run("close",{{"discard",true}});json_run("activate",{{"document",previous_document}});flush();
        }
        {
            const auto previous_document=run("context").data.at("active_document");
            json_run("new",{{"type","part"},{"name",stem+"-shaft"}});
            const auto shaft=zima::test::circular_commands([&](const char* n,commands::Json a){return json_run(n,std::move(a));},{{"radius_mm",5},{"height_mm",30}}).data.at("container");
            run("save");const auto shaft_source=zima::test::load_part_with_properties(directory/(stem+"-shaft.prtz"));
            const auto shaft_key=[&](const char* selector){return test::profile_key(shaft_source,shaft.get<std::string>(),selector);};
            const auto created=json_run("shaft_thread.create",{{"cylinder",{{"owner",shaft},{"key",shaft_key("side")}}},
                {"start",{{"owner",shaft},{"key",shaft_key("z_min")}}},{"designation","M10"},{"length_mm",15}}).data;
            const auto id=created.at("container").get<std::string>();flush();
            const auto get=[&]{return json_run("shaft_thread.get",{{"container",id}}).data;};
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3).toString()=="part-container"){item=*it;break;}
                check(item,"CLI shaft thread is missing from the tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->objectName()=="shaftThreadDialog"){check(!dialog->findChild<QPushButton*>("containerOriginSelectionButton"),"Shaft thread exposes an unused Origin button");return dialog;}
                throw std::runtime_error("Shaft thread Properties did not open");
            };
            for(const bool commit:{false,true}) {
                auto* dialog=edit();auto* length=dialog->findChild<QDoubleSpinBox*>("shaftThreadLength");
                check(length&&length->value()==15,"Shaft Properties lost the CLI length");length->setValue(20);flush();
                check(get().at("length_mm")==15,"Shaft preview committed before OK");
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(get().at("length_mm")== (commit?20:15),"Shaft OK/Cancel did not use the shared transaction");
            }
            run("undo");check(get().at("length_mm")==15,"Shaft Properties Undo lost its original length");
            auto* dialog=edit();auto* size=dialog->findChild<QComboBox*>("shaftThreadSize");
            check(size->findText("M12")<0,"Unrelated thread offered on a 10 mm shaft");
            dialog->findChild<QCheckBox*>("shaftThreadAllSizes")->click();
            const auto index=size->findText("M12");check(index>=0,"Missing shaft catalog size");
            size->setCurrentIndex(index);QMetaObject::invokeMethod(size,"activated",Qt::DirectConnection,Q_ARG(int,index));flush();
            check(std::abs(dialog->findChild<QDoubleSpinBox*>("shaftThreadRootDiameter")->value()-9.853)<1e-8,"GUI shaft catalog used an internal thread diameter");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("designation")=="M12"&&get().at("cylinder").at("owner")==shaft,"GUI shaft selection changed its original cylinder");
            dialog=edit();auto* lock=dialog->findChild<QAction*>("valueLock:root_diameter");check(lock,"Shaft diameter lock is missing");
            lock->trigger();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            dialog=edit();size=dialog->findChild<QComboBox*>("shaftThreadSize");const auto locked_index=size->findText("M10");
            size->setCurrentIndex(locked_index);QMetaObject::invokeMethod(size,"activated",Qt::DirectConnection,Q_ARG(int,locked_index));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(dialog->isVisible()&&get().at("designation")=="M12"&&get().at("root_diameter_mm")==9.853,"GUI catalog bypassed the shaft diameter lock");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            run("save");std::vector<kernel::BodyResult> calculated;
            static_cast<void>(zima::test::load_part_with_properties(directory/(stem+"-shaft.prtz"),&calculated));
            check(std::abs(calculated.back().volume-750*std::acos(-1.0))<1e-6,"GUI shaft Properties changed the solid volume");
            json_run("close",{{"discard",true}});json_run("activate",{{"document",previous_document}});flush();
        }
        {
            const auto previous_document=run("context").data.at("active_document");
            const auto file=directory/(stem+"-drill.prtz");const auto fixture=test::drill_point_fixture();
            kernel::OcctKernel fixture_kernel;fixture.save(file,fixture_kernel.evaluate_history(fixture.kernel_operations()));
            json_run("open",{{"path",file.string()}});
            const auto face=[&](std::size_t i){return commands::Json{{"owner",fixture.history.at(i).id},{"key",test::profile_key(fixture,fixture.history.at(i),"z_min")}};};
            const auto id=json_run("drill_point.create",{{"faces",commands::Json::array({face(1),face(2)})}}).data.at("container").get<std::string>();flush();
            const auto get=[&]{return json_run("drill_point.get",{{"container",id}}).data;};
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3).toString()=="part-container"){item=*it;break;}
                check(item,"CLI drill point is missing from the tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>("drillPointIncludedAngle"))return dialog;
                throw std::runtime_error("Drill-point Properties did not open");
            };
            for(const bool commit:{false,true}) {
                auto* dialog=edit();auto* angle=dialog->findChild<QDoubleSpinBox*>("drillPointIncludedAngle");
                check(angle->value()==118&&dialog->findChild<QTableWidget*>("drillPointFaces")->rowCount()==3,"Drill Properties lost its angle or original bottom references");
                angle->setValue(120);flush();check(get().at("angle_degrees")==118,"Drill Properties committed before OK");
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(get().at("angle_degrees")==(commit?120:118),"Drill Properties OK/Cancel failed");
            }
            run("undo");check(get().at("angle_degrees")==118,"Drill Properties Undo failed");
            auto* dialog=edit();dialog->findChild<QTableWidget*>("drillPointFaces")->setCurrentCell(0,1);
            dialog->findChild<QTableWidget*>("drillPointFaces")->cellWidget(0,0)->findChild<QPushButton*>()->click();flush();
            check(get().at("faces").size()==2,"Removing a pending bottom changed the saved feature before OK");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("faces").size()==1&&get().at("faces")[0].at("owner")==fixture.history[2].id,"Drill Properties removed a different bottom");
            run("save");std::vector<kernel::BodyResult> calculated;static_cast<void>(zima::test::load_part_with_properties(file,&calculated));
            check(std::abs(calculated.back().volume-test::drilled_block_volume(118,false,true))<1e-5,"GUI drill point saved an incorrect volume");
            json_run("close",{{"discard",true}});json_run("activate",{{"document",previous_document}});flush();
        }
        {
            const auto previous_document=run("context").data.at("active_document");
            const auto name=stem+"-shell";json_run("new",{{"type","part"},{"name",name}});
            const auto file=directory/(name+".prtz");
            const auto box=zima::test::gui_rectangular_profile(window,10,10,10).data.at("container").get<std::string>();flush();
            // This matrix removes complete adjacent walls. Author one current
            // Default side so each wall has one source face; independent
            // End/Start fragments are covered by the profile matrices.
            json_run("feature.set",{{"container",box},{"parameters",zima::test::feature_profile_parameters(10)},
                {"placement",{{"z",-5}}}});flush();
            const auto dialog_open=[&]() {
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>("shellThickness"))return dialog;
                throw std::runtime_error("Shell Properties did not open");
            };
            const auto edges=json_run("edge_treatment.edges",commands::Json::object()).data;
            check(edges.at("total")==12,"GUI console lost input edges");
            const auto first=edges.at("items")[0];const auto route=json_run("edge_treatment.route",{{"seed",{{"owner",first.at("owner")},{"key",first.at("key")}}}}).data;
            check(route.at("edges").size()==1&&route.at("endpoints").size()==2,"GUI console tangent-route query failed");
            auto* action=window.findChild<QAction*>("shellAction");check(action&&action->isEnabled(),"Shell action is unavailable");
            action->trigger();flush();auto* dialog=dialog_open();dialog->findChild<QDoubleSpinBox*>("shellThickness")->setValue(2);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("save");
            check(zima::test::load_part_with_properties(file).history.size()==1,"Shell creation Cancel changed history");
            action->trigger();flush();dialog=dialog_open();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();run("save");
            std::vector<kernel::BodyResult> calculated;auto saved=zima::test::load_part_with_properties(file,&calculated);
            check(saved.history.size()==2&&saved.history.back().feature_kind==document::FeatureKind::Shell&&std::abs(calculated.back().volume-488)<1e-6,"GUI closed Shell creation failed");
            const auto id=saved.history.back().id;const auto face=[&](const std::string& key){return commands::Json{{"owner",box},{"key",test::profile_key(saved,box,key)}};};
            json_run("shell.set",{{"container",id},{"faces",commands::Json::array({face("z_max"),face("x_max")})}});flush();
            const auto get=[&]{return json_run("shell.get",{{"container",id}}).data;};
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3).toString()=="part-container"){item=*it;break;}
                check(item,"CLI Shell is missing from the tree");window.show_tree_item_properties(item);flush();return dialog_open();
            };
            for(const bool commit:{false,true}) {
                dialog=edit();auto* thickness=dialog->findChild<QDoubleSpinBox*>("shellThickness");
                check(thickness->value()==1&&dialog->findChild<QTableWidget*>("shellFaces")->rowCount()==3,"Shell Properties lost thickness or opening faces");
                thickness->setValue(2);flush();check(get().at("thickness_mm")==1,"Shell Properties committed before OK");
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(get().at("thickness_mm")==(commit?2:1),"Shell Properties OK/Cancel failed");
            }
            run("save");static_cast<void>(zima::test::load_part_with_properties(file,&calculated));check(std::abs(calculated.back().volume-616)<1e-6,"GUI adjacent Shell openings have incorrect wall volume");
            run("undo");check(get().at("thickness_mm")==1,"Shell Properties Undo failed");dialog=edit();
            dialog->findChild<QTableWidget*>("shellFaces")->setCurrentCell(0,1);dialog->findChild<QTableWidget*>("shellFaces")->cellWidget(0,0)->findChild<QPushButton*>()->click();flush();
            check(get().at("faces").size()==2,"Shell opening removal committed before OK");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();run("save");
            saved=zima::test::load_part_with_properties(file,&calculated);
            check(saved.history.back().shell.selected_faces==std::vector<kernel::FaceReference>{{box,test::profile_key(saved,box,"x_max"),{}}}&&std::abs(calculated.back().volume-424)<1e-6,"GUI Shell removed the wrong opening face");
            json_run("close",{{"discard",true}});json_run("activate",{{"document",previous_document}});flush();
        }
        for(const bool fillet:{true,false}) {
            const auto previous_document=run("context").data.at("active_document");
            const std::string prefix=fillet?"fillet":"chamfer";const auto name=stem+"-"+prefix;
            json_run("new",{{"type","part"},{"name",name}});
            const auto box=zima::test::gui_rectangular_profile(window,10,10,10).data.at("container").get<std::string>();flush();
            // Preserve the full-length input edge used by the independent
            // endpoint-radius and chamfer-volume equations below.
            json_run("feature.set",{{"container",box},{"parameters",zima::test::feature_profile_parameters(10)},
                {"placement",{{"z",-5}}}});flush();
            const auto path=directory/(name+".prtz");run("save");
            const auto edge_source=zima::test::load_part_with_properties(path);
            const kernel::EdgeReference edge{box,test::profile_key(edge_source,box,"edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}};
            const auto select_input_edge=[&] {
                auto* treatment_view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
                check(treatment_view,"Edge treatment View missing");
                treatment_view->fit_all();flush();
                const auto wanted=[&](const auto& candidate) {
                    return candidate.kind==viewer::CandidateKind::Edge&&candidate.owner_id==edge.owner_id&&
                        candidate.semantic_key==edge.semantic_key&&candidate.instance_path==edge.instance_path;
                };
                std::optional<QPointF> hit;
                for(int y=12;y<treatment_view->height()-12&&!hit;y+=4)
                    for(int x=12;x<treatment_view->width()-12&&!hit;x+=4)
                        if(std::ranges::any_of(treatment_view->selection_candidates_at(QPointF(x,y)),wanted))hit=QPointF(x,y);
                check(hit.has_value(),"Edge treatment input is not offered by the View");
                const auto mouse=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
                    QMouseEvent event(type,*hit,treatment_view->mapToGlobal(hit->toPoint()),button,buttons,Qt::NoModifier);
                    QApplication::sendEvent(treatment_view,&event);flush();
                };
                mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                const auto count=treatment_view->selection_candidates_at(*hit).size();
                for(std::size_t i=0;i<count&&(!treatment_view->offered_candidate()||!wanted(*treatment_view->offered_candidate()));++i) {
                    mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
                    mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
                }
                check(treatment_view->offered_candidate()&&wanted(*treatment_view->offered_candidate()),
                    "Edge treatment reference cycle did not reach the authored input");
                mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            };
            const auto dialog_open=[&]() {
                for(auto* candidate:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(candidate);dialog&&dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary"))return dialog;
                throw std::runtime_error("Edge treatment Properties did not open");
            };
            auto* action=window.findChild<QAction*>(fillet?"filletAction":"chamferAction");check(action&&action->isEnabled(),"Edge treatment action is unavailable");
            for(const bool commit:{false,true}) {
                action->trigger();flush();auto* dialog=dialog_open();select_input_edge();
                dialog->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary")->setValue(1);
                check(dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled(),
                    "Selected edge treatment route cannot be confirmed");
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();run("save");
                check(zima::test::load_part_with_properties(path).history.size()==(commit?2:1),"GUI edge treatment creation OK/Cancel failed");
            }
            const auto id=zima::test::load_part_with_properties(path).history.back().id;
            const auto input_edges=json_run("edge_treatment.edges",{{"container",id},{"owner",box}}).data.at("items");
            const auto selected=std::ranges::find_if(input_edges,[&](const auto& value){return value.at("key")==edge.semantic_key;});check(selected!=input_edges.end(),"Missing rollback edge");
            auto start=selected->at("segments")[0].at("endpoints")[1];const double start_z=start.at("position_mm")[2];start.erase("position_mm");
            const auto routes=commands::Json::array({commands::Json{{"edges",commands::Json::array({commands::Json{{"owner",box},{"key",edge.semantic_key}}})},{"start",start}}});
            // Variable-radius verification explicitly uses its supported engine.
            // The authored constant-radius GUI default is ZIMA; changing only
            // the radius mode must not silently switch that persisted choice.
            if(fillet)json_run("fillet.set",{{"container",id},{"routes",routes},{"mode","linear"},
                {"calculation_method","occt"},{"radius_mm",2},{"radius_end_mm",3}});
            else json_run("chamfer.set",{{"container",id},{"mode","two_distances"},{"distance_b_mm",2},{"flip",true}});
            flush();const auto get=[&]{return json_run((prefix+".get").c_str(),{{"container",id}}).data;};const auto stored_routes=get().at("routes");
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3).toString()=="part-container"){item=*it;break;}
                check(item,"CLI edge treatment is missing from tree");window.show_tree_item_properties(item);flush();return dialog_open();
            };
            auto* dialog=edit();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(get().at("routes")!=stored_routes)
                std::cerr<<"Unchanged "<<prefix<<" route differences: "
                    <<commands::Json::diff(stored_routes,get().at("routes")).dump()<<std::endl;
            check(get().at("routes")==stored_routes,"Opening Properties silently replaced the stored R1 endpoint");
            for(const bool commit:{false,true}) {
                dialog=edit();auto* value=dialog->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary");check(value->value()==(fillet?2:1),"Properties lost CLI edge treatment size");
                value->setValue(2.5);flush();check(get().at(fillet?"radius_mm":"distance_a_mm")== (fillet?2:1),"Edge preview committed before OK");
                dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(get().at(fillet?"radius_mm":"distance_a_mm")== (commit?2.5:fillet?2:1),"Edge treatment Properties OK/Cancel failed");
                check(get().at("routes")==stored_routes,"Properties changed the explicit input route or R1");
            }
            run("save");std::vector<kernel::BodyResult> calculated;static_cast<void>(zima::test::load_part_with_properties(path,&calculated));
            if(fillet) {
                double radius=-1;for(const auto& value:calculated.back().mesh.edges)if(value.reference.owner_id==id&&!value.points.empty()&&std::ranges::all_of(value.points,[&](const auto& p){return std::abs(p.z-start_z)<1e-6;}))
                    for(const auto& p:value.points)radius=std::max(radius,std::hypot(p.x-5,p.y+5));
                check(std::abs(radius-2.5)<.1,"GUI changed the physical R1 end after CLI creation");
            }else check(std::abs(calculated.back().volume-975)<1e-5,"GUI Chamfer distances produced incorrect volume");
            run("undo");check(get().at(fillet?"radius_mm":"distance_a_mm")== (fillet?2:1),"Edge Properties Undo failed");
            if(fillet) {
                const std::string other_key=test::profile_key(edge_source,box,"edge:x_min:y_max:z_max--x_min:y_max:z_min");
                const auto other=std::ranges::find_if(input_edges,[&](const auto& value){return value.at("key")==other_key;});check(other!=input_edges.end(),"Missing second input route");
                auto other_start=other->at("segments")[0].at("endpoints")[0];other_start.erase("position_mm");
                const commands::Json other_route={{"edges",commands::Json::array({commands::Json{{"owner",box},{"key",other_key}}})},{"start",other_start}};
                auto two_routes=routes;two_routes.push_back(other_route);
                json_run("fillet.set",{{"container",id},{"routes",two_routes}});flush();
                for(const bool commit:{false,true}) {
                    dialog=edit();auto* rows=dialog->findChild<QTreeWidget*>("edgeTreatmentEdges");check(rows&&rows->topLevelItemCount()==3,"Properties lost separate selected items");
                    rows->setCurrentItem(rows->topLevelItem(0));dialog->findChild<QWidget*>("edgeMemberRemove0_0")->findChild<QPushButton*>()->click();flush();
                    check(rows->topLevelItemCount()==2&&get().at("routes").size()==2,"Pending item deletion committed too early");
                    dialog->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                    check(get().at("routes").size()==(commit?1:2),"Selected-item deletion OK/Cancel failed");
                }
                check(get().at("routes")[0].at("start")==other_start,"Deleting an earlier route moved the surviving R1 to the wrong group");
                dialog=edit();auto* rows=dialog->findChild<QTreeWidget*>("edgeTreatmentEdges");rows->setCurrentItem(rows->topLevelItem(0));dialog->findChild<QWidget*>("edgeMemberRemove0_0")->findChild<QPushButton*>()->click();
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(dialog->isVisible()&&get().at("routes").size()==1,"Empty Fillet edit changed the document");
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            }
            const auto before_delete=get();
            const auto deleted=json_run("edge_treatment.remove",{{"container",id},{"route",0}}).data;flush();
            check(deleted.at("removed")==true,"Console did not delete the final route");
            run("save");check(!zima::test::load_part_with_properties(path).find_container(id),"Console retained an empty edge treatment");
            run("undo");flush();check(get().at("routes")==before_delete.at("routes"),"Console deletion Undo lost routes");
            dialog=edit();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            json_run("close",{{"discard",true}});json_run("activate",{{"document",previous_document}});flush();
        }
        run(QString::fromStdString("new part "+stem+"-cut-source"));
        zima::test::gui_rectangular_profile(window,10,10,10);run("save");
        const auto cut_source_id=run("context").data.at("active_document");
        // Material authoring is Part-only. Exercise the supported editing of
        // existing Assembly cuts by loading an authored native fixture, rather
        // than bypassing the production command's authoring restriction.
        const auto seed_existing_assembly_cut=[&](const std::filesystem::path& file,const commands::Json& args) {
            run("save");json_run("close",{{"discard",true}});
            auto native=assembly::AssemblyDocument::load(file);
            const auto sketch_id=args.at("sketch").get<std::string>();
            auto value=workspace::profile_from_sketch(native,sketch_id,document::FeatureKind::Feature);
            auto parameters=document::serialize_feature_parameters(value.feature);
            auto patch=args.at("parameters");
            for(auto& side:patch["sides"])
                if(side.value("operation",std::string{})=="extrude")side["operation"]="extrusion";
            parameters.merge_patch(patch);
            value.feature=document::load_feature_parameters(parameters);value.feature.sketch_id=sketch_id;
            auto& sketch=*std::ranges::find(native.sketches,sketch_id,&sketcher::Sketch::id);
            if(value.feature.effective_side(0).operation==document::FeatureSideOperation::Revolution)
                value.feature.axis_segment_id=workspace::prepare_revolution_axis(sketch,value.feature.axis_segment_id,true);
            const auto id=value.id;sketch.owner_container_id=id;sketch.plane_offset=value.feature.profile_plane_offset;
            workspace::normalize_owned_profile_front_references(value);
            std::erase_if(native.sketch_containers,[&](const auto& row){return row.id==id;});
            for(auto& row:native.history_order)if(row.id==id)row.kind=assembly::AssemblyDocument::HistoryKind::Cut;
            native.cuts.push_back({std::move(value),args.at("targets").get<std::vector<std::string>>()});
            native.synchronize_history();native.validate_sketch_containers();
            kernel::OcctKernel fixture_kernel;workspace::calculate_resolved_assembly_cuts(fixture_kernel,native,false);
            native.save(file);
            json_run("open",{{"path",document::path_to_utf8(file)}});flush();
            return json_run("feature.get",{{"container",id}}).data;
        };
        for(const std::string kind:{"extrusion","revolution"}) {
            const bool extrusion=kind=="extrusion";
            run(QString::fromStdString("new assembly "+stem+"-cut-"+kind));
            const auto occurrence=json_run("component.insert",{{"source",cut_source_id}}).data.at("occurrence");
            const auto sketch=json_run("sketch.create",{{"name","Cut"},{"plane","XY"}}).data.at("sketch");
            json_run("sketch.rectangle.create",{{"sketch",sketch},{"first",extrusion?commands::Json::array({-1,-1.5}):commands::Json::array({1,0})},{"second",extrusion?commands::Json::array({1,1.5}):commands::Json::array({2,4})}});
            commands::Json args={{"sketch",sketch},{"targets",{occurrence}}};
            args["parameters"]=zima::test::feature_profile_parameters(4);
            if(!extrusion) {
                args["parameters"]["sides"][0]["operation"]="revolution";args["parameters"]["sides"][0]["angle_degrees"]=360;
                const auto axis=json_run("sketch.segment.create",{{"sketch",sketch},{"first",{0,0}},{"second",{0,4}}}).data.at("geometry");
                json_run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});args["parameters"]["axis_segment_id"]=axis;
            }
            const auto created=seed_existing_assembly_cut(directory/(stem+"-cut-"+kind+".asmz"),args);
            const auto id=created.at("container").get<std::string>();flush();
            const auto* field="featureSideValue0";
            const auto* key=extrusion?"length":"angle_degrees";
            const double initial=extrusion?4:360,changed=extrusion?3:180;
            const auto edit=[&]() {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){item=*it;break;}
                check(item,"Assembly cut missing from Tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QDoubleSpinBox*>(field))return dialog;
                throw std::runtime_error("Assembly cut Properties missing");
            };
            const auto get=[&](){return json_run("feature.get",{{"container",id}}).data;};
            run("save");
            const auto batch_path=directory/(stem+"-cut-"+kind+".asmz");
            const auto batch_input=assembly::AssemblyDocument::load(batch_path);
            auto batch_operations=commands::Json::array();
            for(const auto& point:batch_input.sketches.front().points)if(std::abs(point.x-(extrusion?1:2))<1e-9)
                batch_operations.push_back({{"command","sketch.point.move"},{"arguments",{{"point",point.id},{"position",{point.x+1,point.y}}}}});
            check(batch_operations.size()==2,"GUI Assembly batch fixture lacks vertices");
            check(json_run("feature.sketch.edit",{{"container",id},{"operations",batch_operations}}).data.at("body_calculated")==true,"GUI Assembly batch did not calculate");
            run("save");const auto batch_saved=assembly::AssemblyDocument::load(batch_path);
            check(std::abs(batch_saved.components.front().calculated_source->volume-(extrusion?964:1000-32*std::acos(-1.0)))<1e-5,"GUI Assembly batch saved incorrect volume");
            auto* batch_dialog=edit();batch_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("undo");flush();
            auto* dialog=edit();check(std::abs(dialog->findChild<QDoubleSpinBox*>(field)->value()-initial)<1e-8,"Assembly Properties lost profile dimensions");
            dialog->findChild<QDoubleSpinBox*>(field)->setValue(changed);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(get().at("parameters").at("sides")[0].at(key)==initial,"Assembly cut Cancel changed model");
            dialog=edit();dialog->findChild<QDoubleSpinBox*>(field)->setValue(changed);
            auto changed_parameters=get().at("parameters");changed_parameters["sides"][0][key]=changed;
            const commands::Json patch={{"command","feature.set"},{"arguments",{{"container",id},{"parameters",changed_parameters}}}};
            check(window.execute_console_command(QString::fromStdString(patch.dump())).code=="editing_in_progress","CLI overwrote Assembly cut Properties");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("parameters").at("sides")[0].at(key)==changed&&get().at("targets")==commands::Json::array({occurrence}),"Assembly cut OK lost dimension or target");
            run("save");const auto saved=assembly::AssemblyDocument::load(directory/(stem+"-cut-"+kind+".asmz"));
            check(std::abs(saved.components.front().calculated_source->volume-(extrusion?982:1000-6*std::acos(-1.0)))<1e-5,"GUI Assembly cut saved incorrect volume");
            check(saved.find_cut(id)->definition.feature_id==created.at("feature").get<std::string>(),"GUI Assembly cut changed feature identity");
            run("undo");check(get().at("parameters").at("sides")[0].at(key)==initial,"Assembly cut Undo failed");
            const auto extra_sketch=json_run("sketch.create",{{"name","Second cut"},{"plane","XY"}}).data.at("sketch");
            json_run("sketch.rectangle.create",{{"sketch",extra_sketch},{"first",{-4,-1}},{"second",{-3,1}}});
            const auto extra=seed_existing_assembly_cut(batch_path,{{"sketch",extra_sketch},
                {"parameters",zima::test::feature_profile_parameters(2)},{"targets",{occurrence}}}).at("container").get<std::string>();flush();
            const auto history_action=[&](const std::string& target,const char* action_name) {
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==target){item=*it;break;}
                check(item,"Cut history row missing");model_tree->clearSelection();model_tree->setCurrentItem(item);item->setSelected(true);model_tree->scrollToItem(item);flush();
                bool invoked=false;QString issue;QTimer messages;messages.setInterval(10);
                QObject::connect(&messages,&QTimer::timeout,[&]{if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    if(auto* yes=box->button(QMessageBox::Yes))yes->click();else{issue=box->text();box->accept();}
                }});
                QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,[&]{for(auto* menu:window.findChildren<QMenu*>())if(menu->isVisible())menu->close();});
                messages.start();timeout.start(8000);
                QTimer::singleShot(0,&window,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                    for(auto* action:menu->actions())if(action->objectName()==action_name) {
                        invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;
                    }menu->close();
                });
                model_tree->customContextMenuRequested(model_tree->visualItemRect(item).center());messages.stop();timeout.stop();flush();
                for(auto* confirmation:window.findChildren<QDialog*>())
                    if(confirmation->isVisible()&&confirmation->objectName()=="deleteHistoryDialog") {
                        auto* buttons=confirmation->findChild<QDialogButtonBox*>();
                        check(buttons&&buttons->button(QDialogButtonBox::Ok),"Assembly cut deletion confirmation is missing");
                        buttons->button(QDialogButtonBox::Ok)->click();flush();
                        break;
                    }
                check(invoked&&issue.isEmpty(),"Assembly cut history menu failed");
            };
            const auto drag_cut=[&](const QString& before) {
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==extra&&
                       (*it)->data(0,Qt::UserRole+3).toString()=="assembly-cut"){row=*it;break;}
                check(row&&history_tree->reorder_enabled(row),"Assembly cut drag is unavailable");
                const auto unchanged=json_run("assembly.cut.list",commands::Json::object()).data;
                check(history_tree->reorder_requested(row,before,false),"Assembly cut drag validation failed");
                check(json_run("assembly.cut.list",commands::Json::object()).data==unchanged,
                    "Assembly cut drag preview committed history");
                check(history_tree->reorder_requested(row,before,true),"Assembly cut drag commit failed");flush();
            };
            drag_cut(QString::fromStdString(id));
            check(json_run("assembly.cut.list",commands::Json::object()).data.at("items").front().at("container")==extra,"GUI cut move-up did not change order");
            drag_cut(QString{});
            check(json_run("assembly.cut.list",commands::Json::object()).data.at("items").front().at("container")==id,"GUI cut move-down did not restore order");
            history_action(id,"assemblyCutSuppressAction");check(get().at("suppressed")==true,"GUI cut suppression failed");
            history_action(id,"assemblyCutSuppressAction");check(get().at("suppressed")==false,"GUI cut restoration failed");
            history_action(id,"assemblyCutRemoveAction");run("save");
            const auto removed=assembly::AssemblyDocument::load(directory/(stem+"-cut-"+kind+".asmz"));
            check(removed.cuts.size()==1&&removed.sketches.size()==1&&removed.cuts.front().definition.id==extra&&std::abs(removed.components.front().calculated_source->volume-996)<1e-5,"GUI removal left an orphan Sketch or incorrect cut body");
            run("undo");check(get().at("sketch")==sketch&&json_run("assembly.cut.list",commands::Json::object()).data.at("total")==2,"GUI cut removal Undo lost ownership");
            json_run("close",{{"discard",true}});flush();
        }
        for(const bool child_mode:{false,true}) {
            const auto name=stem+(child_mode?"-curve-point-reference":"-construction-reference");
            run(QString::fromStdString("new part "+name));zima::test::gui_rectangular_profile(window,10,10,10);
            const auto made=child_mode?json_run("construction.create",{{"kind","curve3d"},{"name","Framed curve"},{"values",{{"x",20},{"z",2},{"rotation_z",90}}},
                {"points",commands::Json::array({{{"values",{{"x",0}}}},{{"values",{{"x",10}}}},{{"values",{{"x",10},{"y",10}}}}})}}).data
                :json_run("construction.create",{{"kind","plane"},{"name","Reference plane"},{"base_plane","xy"}}).data;
            const auto id=child_mode?made.at("children")[1].get<std::string>():made.at("construction").get<std::string>(),owner=made.at("document").get<std::string>()+":origin";
            const double local_z=child_mode?2:0;
            const commands::Json request={{"construction",id},{"index",0},{"reference",{{"owner",owner},{"key","origin:plane:xy"}}},{"offset_mm",7}};
            json_run("construction.reference.set",request);flush();
            const auto get=[&](){return json_run("construction.get",{{"construction",id}}).data;};
            const auto edit=[&](){QTreeWidgetItem* item=nullptr;for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){item=*it;break;}
                check(item,"Referenced construction is missing from Tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QTableWidget*>("constructionReferenceTable"))return dialog;
                throw std::runtime_error("Referenced construction Properties did not open");};
            const auto finish_parent=[&](QDialogButtonBox::StandardButton action){if(!child_mode)return;
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QTableWidget*>("constructionReferenceTable")) {
                    dialog->findChild<QDialogButtonBox*>()->button(action)->click();flush();return;
                }
                throw std::runtime_error("Curve parent Properties did not resume after its point");};
            auto* properties=edit();auto* table=properties->findChild<QTableWidget*>("constructionReferenceTable");auto* offset=qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3));
            check(offset&&offset->isEnabled()&&offset->value()==7,"GUI did not consume CLI reference offset");
            check(window.execute_console_command(QString::fromStdString(commands::Json({{"command","construction.reference.set"},{"arguments",request}}).dump())).code=="editing_in_progress","Reference command interrupted Properties");
            offset->setValue(13);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();finish_parent(QDialogButtonBox::Cancel);check(std::abs(get().at("origin_mm")[2].get<double>()-(7-local_z))<1e-7,"Reference Cancel changed construction");
            properties=edit();table=properties->findChild<QTableWidget*>("constructionReferenceTable");qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3))->setValue(13);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(child_mode)check(std::abs(get().at("origin_mm")[2].get<double>()-5)<1e-7,"Point OK committed before the parent Curve");
            finish_parent(QDialogButtonBox::Ok);
            if(std::abs(get().at("origin_mm")[2].get<double>()-(13-local_z))>=1e-7)throw std::runtime_error("Reference GUI OK mismatch, child="+std::to_string(child_mode)+" data="+get().dump());run("undo");check(std::abs(get().at("origin_mm")[2].get<double>()-(7-local_z))<1e-7,"Reference GUI edit Undo failed");run("redo");run("save");
            std::vector<kernel::BodyResult> cache;const auto saved=zima::test::load_part_with_properties(directory/(name+".prtz"),&cache);
            check(saved.find_construction(id)&&saved.find_construction(id)->references.front().owner_id==owner&&std::abs(saved.find_construction(id)->origin.z-(13-local_z))<1e-7&&!cache.empty()&&std::abs(cache.back().volume-1000)<1e-6,"Reference native save lost position, source or body");
            const auto remove_in_gui=[&](QDialog* dialog) {
                auto* rows=dialog->findChild<QTableWidget*>("constructionReferenceTable");
                auto* cell=rows?rows->cellWidget(0,0):nullptr;auto* button=cell?cell->findChild<QPushButton*>():nullptr;
                check(button,"Construction reference remove button missing");button->click();flush();
            };
            const commands::Json removal={{"object",id},{"index",0}};
            const auto before_removal=*saved.find_construction(id);
            properties=edit();
            check(window.execute_console_command(QString::fromStdString(commands::Json({{"command","placement.reference.remove"},{"arguments",removal}}).dump())).code=="editing_in_progress","Reference removal interrupted Properties");
            remove_in_gui(properties);check(get().at("reference_count")==before_removal.references.size(),"Removing a draft reference committed before OK");
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();finish_parent(QDialogButtonBox::Cancel);
            check(get().at("reference_count")==before_removal.references.size(),"Cancel retained a removed reference");
            properties=edit();remove_in_gui(properties);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(child_mode)check(get().at("reference_count")==before_removal.references.size(),"Child removal committed before parent OK");
            finish_parent(QDialogButtonBox::Ok);check(get().at("reference_count")==0,"GUI removal retained paired orientation");run("save");
            const auto gui_removed=*zima::test::load_part_with_properties(directory/(name+".prtz")).find_construction(id);
            run("undo");check(get().at("reference_count")==before_removal.references.size(),"GUI reference removal Undo failed");run("redo");check(get().at("reference_count")==0,"GUI reference removal Redo failed");
            run("undo");json_run("placement.reference.remove",removal);run("save");
            const auto cli_removed=*zima::test::load_part_with_properties(directory/(name+".prtz")).find_construction(id);
            check(cli_removed==gui_removed,"GUI and CLI construction removal produced different native data");

            json_run("close",{{"discard",true}});flush();
        }
        {
            run(QString::fromStdString("new part "+stem+"-primitive-reference"));
            const auto made=zima::test::gui_rectangular_profile(window,10,10,10).data;
            const auto id=made.at("container").get<std::string>(),owner=made.at("document").get<std::string>()+":origin";
            const commands::Json request={{"object",id},{"index",0},{"reference",{{"owner",owner},{"key","origin:plane:xy"}}},{"offset_mm",7}};
            json_run("placement.reference.set",request);flush();
            const auto get=[&](){return json_run("placement.get",{{"object",id}}).data.at("placement");};
            const auto edit=[&](){QTreeWidgetItem* item=nullptr;for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){item=*it;break;}
                check(item,"Referenced construction is missing from Tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QTableWidget*>("primitiveReferenceTable"))return dialog;
                throw std::runtime_error("Referenced construction Properties did not open");};
            auto* properties=edit();auto* table=properties->findChild<QTableWidget*>("primitiveReferenceTable");auto* offset=qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3));
            check(offset&&offset->isEnabled()&&offset->value()==7,"GUI did not consume CLI reference offset");
            check(window.execute_console_command(QString::fromStdString(commands::Json({{"command","placement.reference.set"},{"arguments",request}}).dump())).code=="editing_in_progress","Reference command interrupted Properties");
            offset->setValue(13);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(get().at("z")==7,"Reference Cancel changed construction");
            properties=edit();table=properties->findChild<QTableWidget*>("primitiveReferenceTable");qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3))->setValue(13);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("z")==13,"Reference GUI OK did not share placement data");run("undo");check(get().at("z")==7,"Reference GUI edit Undo failed");run("redo");run("save");
            std::vector<kernel::BodyResult> cache;const auto saved=zima::test::load_part_with_properties(directory/(stem+"-primitive-reference.prtz"),&cache);
            check(saved.find_container(id)&&saved.find_container(id)->placement.references.front().owner_id==owner&&saved.find_container(id)->placement.z==13&&!cache.empty()&&std::abs(cache.back().volume-1000)<1e-6,"Reference native save lost position, source or body");
            const auto remove_in_gui=[&](QDialog* dialog) {
                auto* rows=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
                auto* cell=rows?rows->cellWidget(0,0):nullptr;auto* button=cell?cell->findChild<QPushButton*>():nullptr;
                check(button,"Primitive reference remove button missing");button->click();flush();
            };
            const auto count=get().at("references").size();properties=edit();remove_in_gui(properties);
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(get().at("references").size()==count,"Primitive removal Cancel changed the model");
            properties=edit();remove_in_gui(properties);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();run("save");
            const auto gui_removed=*zima::test::load_part_with_properties(directory/(stem+"-primitive-reference.prtz")).find_container(id);
            check(gui_removed.placement.references.empty(),"GUI primitive removal retained a paired source");
            run("undo");check(get().at("references").size()==count,"Primitive removal Undo failed");run("redo");check(get().at("references").empty(),"Primitive removal Redo failed");
            run("undo");json_run("placement.reference.remove",{{"object",id},{"index",0}});run("save");
            const auto cli_removed=*zima::test::load_part_with_properties(directory/(stem+"-primitive-reference.prtz")).find_container(id);
            check(cli_removed==gui_removed,"GUI and CLI primitive removal produced different native data");

            json_run("close",{{"discard",true}});flush();
        }
        for(const bool extrusion:{true,false}) {
            const std::string prefix=extrusion?"extrusion":"revolution",name=stem+"-"+prefix+"-reference";
            run(QString::fromStdString("new part "+name));
            const auto sketch=json_run("sketch.create",{{"name","Profile"},{"plane","XY"}}).data.at("sketch").get<std::string>();
            const auto line=[&](double x1,double y1,double x2,double y2){return json_run("sketch.segment.create",{{"sketch",sketch},{"first",{x1,y1}},{"second",{x2,y2}},{"snap_mm",0.000001}}).data.at("geometry").get<std::string>();};
            line(2,1,4,1);line(4,1,4,4);line(4,4,2,4);line(2,4,2,1);
            if(!extrusion){const auto axis=line(0,0,0,5);json_run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});}
            commands::Json values=zima::test::feature_profile_parameters(5);if(!extrusion){values["sides"][0]["operation"]="revolution";values["sides"][0]["angle_degrees"]=360;}
            commands::Json create={{"sketch",sketch},{"parameters",values}};
            const auto made=json_run("feature.create",create).data;
            const auto id=made.at("container").get<std::string>(),owner=made.at("document").get<std::string>()+":origin";
            const commands::Json request={{"object",id},{"index",0},{"reference",{{"owner",owner},{"key","origin:plane:xy"}}},{"offset_mm",7}};
            json_run("placement.reference.set",request);flush();
            const auto get=[&](){return json_run("placement.get",{{"object",id}}).data.at("placement");};
            const auto edit=[&](){QTreeWidgetItem* item=nullptr;for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){item=*it;break;}
                check(item,"Referenced construction is missing from Tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QTableWidget*>("primitiveReferenceTable"))return dialog;
                throw std::runtime_error("Referenced construction Properties did not open");};
            auto* properties=edit();auto* table=properties->findChild<QTableWidget*>("primitiveReferenceTable");auto* offset=qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3));
            check(offset&&offset->isEnabled()&&offset->value()==7,"GUI did not consume CLI reference offset");
            check(window.execute_console_command(QString::fromStdString(commands::Json({{"command","placement.reference.set"},{"arguments",request}}).dump())).code=="editing_in_progress","Reference command interrupted Properties");
            offset->setValue(13);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(get().at("z")==7,"Reference Cancel changed construction");
            properties=edit();table=properties->findChild<QTableWidget*>("primitiveReferenceTable");qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3))->setValue(13);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("z")==13,"Reference GUI OK did not share placement data");run("undo");check(get().at("z")==7,"Reference GUI edit Undo failed");run("redo");run("save");
            std::vector<kernel::BodyResult> cache;const auto saved=zima::test::load_part_with_properties(directory/(name+".prtz"),&cache);
            check(saved.find_container(id)&&saved.find_container(id)->placement.references.front().owner_id==owner&&saved.find_container(id)->placement.z==13&&!cache.empty()&&std::abs(cache.back().volume-(extrusion?30:36*std::acos(-1.0)))<1e-6,"Reference native save lost position, source or body");
            json_run("close",{{"discard",true}});flush();
        }
        for(const bool hole:{true,false}) {
            const std::string prefix=hole?"hole":"opening",name=stem+"-"+prefix+"-reference";
            run(QString::fromStdString("new part "+name));zima::test::gui_rectangular_profile(window,40,40,40);
            commands::Json create={{"bore_length_mm",10},{"placement",{{"z",-20}}}};
            if(hole)create["diameter_mm"]=10;else {create["type"]="metric";create["designation"]="M10";create["thread_length_mm"]=5;create["chamfer_enabled"]=false;create["drill_point_enabled"]=false;}
            const auto made=json_run((prefix+".create").c_str(),create).data;const auto id=made.at("container").get<std::string>(),owner=made.at("document").get<std::string>()+":origin";
            commands::Json request={{"container",id},{"index",0},{"reference",{{"owner",owner},{"key","origin:plane:xy"}}},{"offset_mm",hole?-20:20}};
            json_run((prefix+".reference.set").c_str(),request);request["index"]=1;request["reference"]["key"]="origin:plane:yz";request["offset_mm"]=3;
            json_run((prefix+".reference.set").c_str(),request);flush();
            const auto get=[&](){return json_run("placement.get",{{"object",id}}).data.at("placement");};
            const auto edit=[&](){QTreeWidgetItem* item=nullptr;for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){item=*it;break;}
                check(item,"Referenced opening is missing from Tree");window.show_tree_item_properties(item);flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&dialog->findChild<QTableWidget*>("primitiveReferenceTable"))return dialog;
                throw std::runtime_error("Referenced opening Properties did not open");};
            auto* properties=edit();auto* table=properties->findChild<QTableWidget*>("primitiveReferenceTable");auto* offset=qobject_cast<QDoubleSpinBox*>(table->cellWidget(1,3));
            check(offset&&offset->isEnabled()&&offset->value()==3,"Opening GUI did not consume CLI lateral reference");
            check(window.execute_console_command(QString::fromStdString(commands::Json({{"command",prefix+".reference.set"},{"arguments",request}}).dump())).code=="editing_in_progress","Opening reference command interrupted Properties");
            offset->setValue(7);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(get().at("x")==3,"Opening reference Cancel changed model");
            properties=edit();table=properties->findChild<QTableWidget*>("primitiveReferenceTable");qobject_cast<QDoubleSpinBox*>(table->cellWidget(1,3))->setValue(7);properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("x")==7,"Opening reference GUI OK did not share placement data");run("undo");check(get().at("x")==3,"Opening reference GUI Undo failed");run("redo");run("save");
            std::vector<kernel::BodyResult> cache;const auto saved=zima::test::load_part_with_properties(directory/(name+".prtz"),&cache);const auto* feature=saved.find_container(id);check(feature,"GUI save lost the opening");
            const auto r=hole?5.:feature->thread.profile_diameter/2;
            check(feature->placement.x==7&&feature->placement.references.front().owner_id==owner&&!cache.empty()&&std::abs(cache.back().volume-(64000-std::acos(-1.0)*r*r*10))<1e-5,"GUI reference edit lost native opening geometry");
            json_run("close",{{"discard",true}});flush();
        }
        {
            const auto name=stem+"-section-reference";run(QString::fromStdString("new part "+name));zima::test::gui_rectangular_profile(window,10,20,30);
            const auto section=json_run("section.create",{{"path_mm",{{-50,0},{50,0}}},{"plane","XY"},{"show_cut",true}}).data;
            const auto id=section.at("object").get<std::string>(),owner=section.at("document").get<std::string>()+":origin";
            const commands::Json request={{"object",id},{"index",0},{"reference",{{"owner",owner},{"key","origin:plane:yz"}}},{"offset_mm",2}};
            json_run("section.reference.set",request);flush();
            const auto get=[&](){return json_run("section.get",{{"object",id}}).data;};
            const auto edit=[&](){
                QTreeWidgetItem* item=nullptr;
                for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="document-section"){item=*it;break;}
                check(item,"Referenced Section is missing from Tree");
                window.show_tree_item_properties(item);flush();
                auto* dialog=window.findChild<QDialog*>("sectionProperties");
                check(dialog&&dialog->isVisible(),"Referenced Section Properties did not open");return dialog;
            };
            auto* dialog=edit();auto* table=dialog->findChild<QTableWidget*>("sweepPlacementReferences");
            check(table,"Section placement reference table is missing");auto* offset=qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3));
            check(offset&&offset->isEnabled()&&offset->value()==2,"Section Properties lost the CLI reference offset");
            check(window.execute_console_command(QString::fromStdString(commands::Json({{"command","section.reference.set"},{"arguments",request}}).dump())).code=="editing_in_progress","Section reference command interrupted Properties");
            offset->setValue(3);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(get().at("placement").at("x")==2,"Section reference Cancel changed native placement");
            dialog=edit();table=dialog->findChild<QTableWidget*>("sweepPlacementReferences");qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3))->setValue(3);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("placement").at("x")==3,"Section GUI OK did not share reference placement");run("undo");check(get().at("placement").at("x")==2,"Section reference GUI Undo failed");run("redo");run("save");
            std::vector<kernel::BodyResult> cache;const auto saved=zima::test::load_part_with_properties(directory/(name+".prtz"),&cache);
            check(saved.sections.front().id==id&&saved.sections.front().placement.x==3&&saved.sections.front().placement.references.front().owner_id==owner&&!cache.empty()&&std::abs(cache.back().volume-6000)<1e-6,"Section GUI edit lost reference identity or changed the body");
            json_run("close",{{"discard",true}});flush();
        }
        {
            const auto name=stem+"-model-dimension";
            run(QString::fromStdString("new part "+name));
            const auto id=zima::test::gui_rectangular_profile(window,10,20,30).data.at("container").get<std::string>();
            const commands::Json ref={{"owner",id},{"key","parameter:side0_length"}};
            const auto get=[&](){return json_run("dimension.layout.get",{{"reference",ref}}).data;};
            auto layout=get().at("layout");kernel::DimensionTextStyle style;style.prefix="CLI ";style.suffix=" mm";style.decimals=4;
            layout["text_style"]=document::dimension_text_style_json(style);layout["text_along"]=4;
            json_run("dimension.layout.set",{{"reference",ref},{"layout",layout}});flush();
            const auto edit=[&]() {
                window.show_parameter_dimensions(id,{});flush();
                for(std::size_t i=0;i<10000;++i) {
                    viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.geometry_index=i;
                    const auto source=view->dimension_source(candidate);if(!source)break;
                    if(source->reference.owner_id!=id||source->reference.semantic_key!="parameter:side0_length")continue;
                    candidate.owner_id=id;candidate.semantic_key=source->reference.semantic_key;candidate.instance_path=source->reference.instance_path;
                    window.show_dimension_layout_properties(candidate);flush();
                    auto* dialog=window.findChild<QDialog*>("dimensionPropertiesDialog");check(dialog&&dialog->isVisible(),"Model dimension Properties did not open");return dialog;
                }
                throw std::runtime_error("Model dimension source was not offered by View");
            };
            auto* dialog=edit();auto* prefix=dialog->findChild<QLineEdit*>("sketchDimensionPrefix");
            check(prefix&&prefix->text()=="CLI ","Model dimension Properties lost CLI text style");
            check(window.execute_console_command(QString::fromStdString(commands::Json({{"command","dimension.layout.set"},{"arguments",{{"reference",ref},{"reset",true}}}}).dump())).code=="editing_in_progress","Dimension command interrupted its Properties");
            prefix->setText("GUI ");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(get().at("layout")==layout,"Dimension Cancel changed native layout");
            dialog=edit();dialog->findChild<QLineEdit*>("sketchDimensionPrefix")->setText("GUI ");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get().at("layout").at("text_style").at("prefix")=="GUI ","Dimension GUI OK did not share command data");
            run("undo");check(get().at("layout")==layout,"Dimension GUI Undo lost the CLI layout");run("redo");run("save");
            std::vector<kernel::BodyResult> cache;const auto saved=zima::test::load_part_with_properties(directory/(name+".prtz"),&cache);
            const auto* stored=kernel::find_dimension_layout(saved.dimension_layouts,{id,"parameter:side0_length",{}});
            check(stored&&stored->text_style&&stored->text_style->prefix=="GUI "&&saved.find_container(id)->feature.sides[0].length==15&&!cache.empty()&&std::abs(cache.back().volume-6000)<1e-6,"GUI dimension save changed geometry or lost the text override");
            const auto point=json_run("construction.create",{{"kind","point"},{"name","Dimension point"},{"values",{{"x",7},{"y",3},{"z",4}}}}).data.at("construction").get<std::string>();
            window.show_parameter_dimensions(point,{});flush();std::size_t checked=0;
            for(std::size_t i=0;i<10000;++i) {
                viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.geometry_index=i;
                const auto source=view->dimension_source(candidate);if(!source)break;if(source->reference.owner_id!=point)continue;
                const commands::Json point_ref={{"owner",point},{"key",source->reference.semantic_key},{"instance_path",source->reference.instance_path}};
                json_run("dimension.layout.get",{{"reference",point_ref}});
                window.commit_dimension_layout(source->reference,document::dimension_layout_from_json(layout));flush();
                check(json_run("dimension.layout.get",{{"reference",point_ref}}).data.at("layout")==layout,"Point View layout did not reach native command data");++checked;
            }
            check(checked>=3,"Point dimension identity audit did not inspect visible coordinates");
            json_run("close",{{"discard",true}});flush();
        }
        check(verify_template_console_ui(application,window,directory,stem)==0,"Native template Console checks failed");
        input->setText("context");QApplication::sendEvent(input,&enter);flush();
        check(window.grab().save(QString::fromStdString((directory/"command-console.png").string())),"Console screenshot failed");
        toggle->trigger();flush();check(!dock->isVisible(),"Console toggle did not hide panel");
        const auto remaining=run("documents").data;
        for(const auto& row:remaining) {
            commands::Json close={{"command","close"},{"arguments",{{"document",row.at("id")},{"discard",true}}}};
            run(QString::fromStdString(close.dump()));flush();
        }
        check(run("documents").data.empty() && run("context").data.at("active_document")=="" && QApplication::activeModalWidget()==nullptr,"Closing last document did not clear the GUI workspace");
        std::cout<<"Console panel, shared operations, transactions, stale target and error paths passed\n";
        return 0;
    }catch(const std::exception& error){window.grab().save(QString::fromStdString((directory/"command-console-failure.png").string()));std::cerr<<"Console contract: "<<error.what()<<'\n';return 1;}
}
} // namespace zima::app
