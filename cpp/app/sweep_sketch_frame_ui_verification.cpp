#include "assembly_workspace_window.hpp"
#include "sweep2d_dialog.hpp"
#include "sweep2d_station_markers.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/view_theme.hpp>
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScopeGuard>
#include <QTimer>
#include <QTreeWidget>
#include <cmath>
#include <iostream>
#include <numbers>

namespace zima::app {
int verify_sweep_sketch_frame_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto settle=[&]{QEventLoop loop;QTimer::singleShot(950,&loop,&QEventLoop::quit);loop.exec();flush();};
    try {
        std::filesystem::create_directories(directory);
        auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Sweep Sketch frame");part.set_body_history(graph);
        const auto file=directory/"sweep-sketch-frame.prtz";part.save(file);
        window.show();check(window.open_document_path(QString::fromStdString(file.string())),"Sweep frame fixture cannot open");flush();
        auto response=window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump()));
        check(response.ok,"Sweep frame Body cannot activate");flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Missing Sweep frame View");
        auto* action=window.findChild<QAction*>("sweep2dAction");check(action&&action->isEnabled(),"Sweep frame command unavailable");
        action->trigger();flush();
        auto* dialog=dynamic_cast<Sweep2DDialog*>(window.findChild<QDialog*>("sweep2dDialog"));check(dialog,"Sweep frame Properties missing");
        const auto empty=dialog->pending;
        auto rounded_path=sketcher::Sketch::from_serialized(empty.sweep2d.path_sketch);
        const auto a=rounded_path.add_segment(0,0,50,0),b=rounded_path.add_segment(50,0,50,60);
        static_cast<void>(rounded_path.add_corner_fillet(a,b,5));
        dialog->set_sketch(0,rounded_path);flush();
        const auto rounded_route=document::PartDocument::sweep2d_route(dialog->pending);
        const auto station=std::ranges::find_if(rounded_route.stations,[&](const auto& s){return !rounded_path.find_point(s.point_id);});
        check(station!=rounded_route.stations.end(),"Rounded path fixture has no derived tangent station");
        const auto retained_index=document::PartDocument::ensure_sweep2d_profile(dialog->pending,station->point_id,station->incoming);
        auto& retained=dialog->pending.sweep2d.profiles[retained_index];
        auto retained_sketch=sketcher::Sketch::from_serialized(retained.sketch_serialized);
        const auto retained_circle=retained_sketch.add_circle(2,3,7);
        retained.sketch_serialized=retained_sketch.serialized();
        const auto retained_point=station->point_id;const bool retained_incoming=station->incoming;
        for(double delta:{12.,-7.,3.}) {
            for(auto& p:rounded_path.points){p.x+=delta;p.y+=delta*.5;}
            rounded_path.corner_radii.front().radius+=1;
            dialog->set_sketch(0,rounded_path);flush();
            const auto saved=std::ranges::find_if(dialog->pending.sweep2d.profiles,[&](const auto& p){return p.point_id==retained_point&&p.incoming==retained_incoming;});
            check(saved!=dialog->pending.sweep2d.profiles.end(),"Editing rounded path erased its authored station profile");
            const auto preserved=sketcher::Sketch::from_serialized(saved->sketch_serialized);
            check(preserved.id==retained_sketch.id&&preserved.points==retained_sketch.points&&preserved.circles.front().id==retained_circle&&preserved.circles.front().radius==7,
                "Editing rounded path replaced or distorted its station profile");
        }
        std::cout<<"Rounded Sweep station profile survived three path translations/radius edits\n";
        dialog->pending=empty;
        auto path=sketcher::Sketch::from_serialized(dialog->pending.sweep2d.path_sketch);
        static_cast<void>(path.add_segment(37,13,90,86));
        static_cast<void>(path.add_segment(90,86,130,110));
        dialog->set_sketch(0,path);flush();
        const auto route=document::PartDocument::sweep2d_route(dialog->pending);
        check(route.stations.size()==4,"Sweep frame fixture lost its stations");
        for(const auto& station:route.stations) {
            const auto text=sweep_station_label(station.label).toStdString();
            check(std::ranges::any_of(view->transient_labels(),[&](const auto& p){return p.first==station.origin&&p.second.find(text)!=std::string::npos;}),
                "Properties View is missing a table station label at its exact node");
        }
        const auto open_profile=[&](int row) {
            auto* button=dialog->findChild<QPushButton*>(QString("sweep2dStationSketch%1").arg(row));check(button,"Sweep profile button missing");
            button->click();flush();settle();check(window.active_sketch_for_test(),"Sweep profile did not open Sketcher");
        };
        open_profile(0);
        auto frame=*window.active_sketch_for_test();
        // Invert the actual camera ray in the independently retained Sketch frame.
        const auto screen=[&](double x,double y) {
            const auto local=[&](QPointF p){const auto r=view->ray_at(p);check(r.has_value(),"Missing camera ray");
                const auto hit=frame.intersect_ray(r->first,r->second);check(hit.has_value(),"Camera ray misses profile plane");return *hit;};
            const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
            const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
            check(std::abs(det)>1e-12,"Singular profile projection");
            return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);
        };
        const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons held=Qt::NoButton){
            QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,type==QEvent::MouseButtonPress?Qt::MouseButtons(button):held,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();};
        const auto click=[&](double x,double y){const auto p=screen(x,y);mouse(p,QEvent::MouseMove,Qt::NoButton);mouse(p,QEvent::MouseButtonPress,Qt::LeftButton);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton);};
        auto* circle_action=window.findChild<QAction*>("sketchCircleAction");check(circle_action&&circle_action->isEnabled(),"Circle tool unavailable in Sweep profile");
        view->fit_points({frame.world_point(-20,-20),frame.world_point(30,30)});flush();settle();
        const auto camera=view->camera_state();const auto calculations=kernel::body_calculation_count.load();
        circle_action->trigger();flush();click(6.7,8.2);click(18.,8.2);
        const auto* active=window.active_sketch_for_test();check(active&&active->circles.size()==1,"Mouse-created profile circle missing");
        const auto circle=active->circles.front();const auto* center=active->find_point(circle.center_point_id);
        const double center_x=center->x,center_y=center->y;
        std::cout<<"Circle input: center="<<center->x<<","<<center->y<<" radius="<<circle.radius<<std::endl;
        check(std::hypot(center->x-6.7,center->y-8.2)<.002&&std::abs(circle.radius-11.3)<.002,"Circle jumped away from authored mouse coordinates");
        check(view->camera_state()==camera,"Circle creation changed the camera");
        auto* point_action=window.findChild<QAction*>("sketchPointAction");check(point_action&&point_action->isEnabled(),"Point tool unavailable in Sweep profile");
        point_action->trigger();flush();
        for(double angle:{.61,2.38,3.83,5.47})click(center_x+circle.radius*std::cos(angle),center_y+circle.radius*std::sin(angle));
        active=window.active_sketch_for_test();
        check(active->points.size()>=5,"Mouse-created circle contacts missing");
        const auto equations=[&](const sketcher::Sketch& s) {
            check(s.resolved_origin==frame.resolved_origin&&s.resolved_x_axis==frame.resolved_x_axis&&s.resolved_y_axis==frame.resolved_y_axis&&s.resolved_normal==frame.resolved_normal,"Profile editing changed its world frame");
            const auto* c=s.find_point(circle.center_point_id);check(c,"Profile circle center identity lost");
            for(const auto& p:s.points)if(p.id!=circle.center_point_id)
                check(std::abs(std::hypot(p.x-c->x,p.y-c->y)-s.circles.front().radius)<1e-6,"Circle contact is off its exact authored circle");
            for(const auto& edge:s.viewer_mesh().edges)if(edge.reference.semantic_key=="circle:"+circle.id)
                for(const auto& p:edge.points){const auto q=s.local_point(p);check(std::abs(std::hypot(q[0]-c->x,q[1]-c->y)-s.circles.front().radius)<1e-6,"Circle wire uses a different frame");}
        };
        equations(*active);
        QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(&window,&escape);flush();
        // Rendering must agree with mouse unprojection, not only native equations.
        {
            const auto saved_palette=application.palette();
            const auto restore=qScopeGuard([&]{application.setPalette(saved_palette);flush();});
            for(bool dark:{false,true}) {
                auto palette=saved_palette;
                palette.setColor(QPalette::Window,dark?QColor(35,40,46):QColor(235,240,245));
                application.setPalette(palette);flush();
                const auto image=view->grabFramebuffer();
                image.save(QString::fromStdString((directory/(dark?"sweep-circle-input-dark.png":"sweep-circle-input-light.png")).string()));
                const auto foreground=viewer::view_theme(view->palette()).foreground;
                const double ratio=image.width()/double(view->width());
                const auto visible_at=[&](double radius) {
                    unsigned visible=0;
                    for(unsigned i=0;i<80;++i) {
                        const double angle=2*std::numbers::pi*i/80.;
                        const auto p=screen(center_x+radius*std::cos(angle),center_y+radius*std::sin(angle))*ratio;
                        bool found=false;
                        for(int y=-3;y<=3;++y)for(int x=-3;x<=3;++x)if(image.rect().contains(int(p.x())+x,int(p.y())+y)) {
                            const auto color=image.pixelColor(int(p.x())+x,int(p.y())+y);
                            found|=std::abs(color.red()-foreground.red())<85&&std::abs(color.green()-foreground.green())<85&&
                                std::abs(color.blue()-foreground.blue())<85;
                        }
                        visible+=found;
                    }
                    return visible;
                };
                const auto visible=visible_at(circle.radius),outside=visible_at(circle.radius*1.35);
                std::cout<<"Circle framebuffer "<<(dark?"dark":"light")<<": "<<visible<<"/80 expected positions; outside="<<outside<<std::endl;
                check(visible>=78,"Displayed circle and mouse projection disagree");
                check(outside<=8,"Circle framebuffer check accepted background or displaced geometry");
            }
        }
        auto* finish=window.findChild<QAction*>("finishSketchAction");check(finish,"Missing Finish Sketch action");
        const auto authored=window.active_sketch_for_test()->serialized();
        for(unsigned edit=0;edit<3;++edit){finish->trigger();flush();open_profile(0);equations(*window.active_sketch_for_test());
            check(window.active_sketch_for_test()->serialized()==authored,"Reopening profile changed authored geometry");}
        check(kernel::body_calculation_count.load()==calculations,"Sketch input calculated a solid");
        finish->trigger();flush();dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        if(const auto source=qEnvironmentVariable("ZIMA_VERIFY_SWEEP_SKETCH_SOURCE");!source.isEmpty()) {
            const auto copy=directory/"representative-sweep.prtz";
            std::filesystem::copy_file(std::filesystem::path(source.toStdWString()),copy,std::filesystem::copy_options::overwrite_existing);
            const auto original=document::PartDocument::load(copy);
            check(window.open_document_path(QString::fromStdString(copy.string())),"Representative Sweep cannot open");flush();
            const auto found=std::ranges::find_if(original.history,[](const auto& c){return c.feature_kind==document::FeatureKind::Sweep2D;});
            check(found!=original.history.end(),"Representative document has no Sweep");
            const auto* owner=original.body_owner_for_object(found->id);check(owner,"Representative Sweep has no Body");
            response=window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",owner->scope.id}}}}.dump()));
            check(response.ok,"Representative Sweep Body cannot activate");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* item{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==found->id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){item=*it;break;}
            check(item,"Representative Sweep Tree row missing");window.show_tree_item_properties(item);flush();
            dialog=dynamic_cast<Sweep2DDialog*>(window.findChild<QDialog*>("sweep2dDialog"));check(dialog,"Representative Sweep Properties missing");
            const auto baseline=dialog->pending;
            const auto stations=document::PartDocument::sweep2d_route(baseline);
            for(const auto& profile:baseline.sweep2d.profiles) {
                const auto expected=sketcher::Sketch::from_serialized(profile.sketch_serialized);
                const auto station=std::ranges::find_if(stations.stations,[&](const auto& s){return s.point_id==profile.point_id&&s.incoming==profile.incoming;});
                check(station!=stations.stations.end(),"Representative profile station missing");
                for(unsigned edit=0;edit<3;++edit) {
                    open_profile(int(station-stations.stations.begin()));
                    const auto* current=window.active_sketch_for_test();
                    check(current->points==expected.points&&current->circles==expected.circles,"Opening representative profile changed authored circle data");
                    for(const auto& point:expected.points) {
                        const auto a=expected.world_point(point.x,point.y),b=current->world_point(point.x,point.y);
                        check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-7,"Opening representative profile moved its world geometry");
                    }
                    finish->trigger();flush();
                }
            }
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(document::PartDocument::load(copy).serialized()==original.serialized(),"Representative inspection changed the copied native document");
            std::cout<<"Representative Sweep: "<<baseline.sweep2d.profiles.size()<<" profiles, three reopen cycles each passed"<<std::endl;
        }
        std::cout<<"Sweep profile: mouse circle, exact contacts, framebuffer and repeated entry passed"<<std::endl;return 0;
    }catch(const std::exception& e){std::cerr<<"Sweep Sketch frame verification failed: "<<e.what()<<std::endl;return 1;}
}
}
