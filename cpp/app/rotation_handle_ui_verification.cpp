#include "../tests/gui_profile_fixture.hpp"
#include "assembly_workspace_window.hpp"
#include "component_properties_dialog.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QApplication>
#include <QDialogButtonBox>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPointer>
#include <QPushButton>
#include <QTreeWidgetItemIterator>
#include <QTableWidget>
#include <cmath>
#include <iostream>

namespace zima::app {
int verify_rotation_handle_ui(QApplication& application, AssemblyWorkspaceWindow& window,
    const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{
        application.processEvents();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
    };
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        flush();return result.data;
    };
    try {
        window.showMaximized();flush();
        const auto stem="rotation-handle-"+document::PartDocument::create_default().document_id;
        run("new",{{"type","part"},{"name",stem+"-part"}});
        zima::test::gui_rectangular_profile(window,30,10,8).data;
        run("save");
        const auto part=document::PartDocument::load(directory/(stem+"-part.prtz"));
        run("new",{{"type","assembly"},{"name",stem}});
        const std::string fixed=run("component.insert",{{"source",part.document_id}}).at("occurrence");
        const std::string moving=run("component.insert",{{"source",part.document_id}}).at("occurrence");
        const auto path=[](const auto& id){return assembly::InstancePath{}.child(id).encoded();};
        run("component.set",{{"instance_path",path(fixed)},{"grounded",true}});
        const auto ref=[&](const auto& id,const char* key) {return commands::Json{{"instance_path",path(id)},{"owner",part.document_id+":origin"},{"key",key}};};
        auto rows=commands::Json::array({
            {{"kind","axis_coincident"},{"component",ref(moving,"origin:axis:z")},{"target",ref(fixed,"origin:axis:z")},{"offset",0}},
            {{"kind","plane_coincident"},{"component",ref(moving,"origin:plane:xy")},{"target",ref(fixed,"origin:plane:xy")},{"offset",8}},
            {{"kind","plane_angle"},{"component",ref(moving,"origin:plane:yz")},{"target",ref(fixed,"origin:plane:yz")},{"offset",0}}});
        run("component.set",{{"instance_path",path(moving)},{"grounded",false},{"placement_references",rows}});
        const std::string follower=run("component.insert",{{"source",part.document_id}}).at("occurrence");
        auto following=rows;
        for(auto& row:following) {
            row["component"]["instance_path"]=path(follower);
            row["target"]["instance_path"]=path(moving);
            row["offset"]=0;
        }
        run("component.set",{{"instance_path",path(follower)},{"grounded",false},{"placement_references",following}});
        run("regenerate");run("save");
        const auto file=directory/(stem+".asmz");
        const auto doc=assembly::AssemblyDocument::load(file);
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"View missing");
        view->set_projection_mode(viewer::ProjectionMode::Orthographic);
        view->set_camera_state({1,0,0,0,60,0,0,60});
        const auto mouse=[&](QEvent::Type type,QPointF position,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,position,QPointF(view->mapToGlobal(position.toPoint())),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        const auto editor = [&]() -> ComponentPropertiesDialog* {
            for (auto* child : window.findChildren<QDialog*>()) {
                auto* dialog = dynamic_cast<ComponentPropertiesDialog*>(child);
                if (dialog && dialog->isVisible()) return dialog;
            }
            return nullptr;
        };
        const auto show=[&] {
            if (editor()) return;
            view->confirm_occurrence(path(moving));
            mouse(QEvent::MouseButtonDblClick,{view->width()/2.,view->height()/2.},Qt::LeftButton,Qt::LeftButton);
        };
        const auto candidate=[&] {
            const auto& dimensions=view->mesh().dimensions;
            for(std::size_t i=0;i<dimensions.size();++i)if(dimensions[i].rotation_handle&&dimensions[i].reference.semantic_key=="placement-reference:"+moving+":2:handle")
                return viewer::ViewerCandidate{viewer::CandidateKind::Dimension,0,i,doc.document_id,dimensions[i].reference.semantic_key,{}};
            throw std::runtime_error("Hinge radial control missing");
        };
        show();
        check(std::ranges::none_of(view->mesh().dimensions,[](const auto& d){return d.rotation_handle;}),
            "Unbounded angle exposes a purple rotation arm");
        rows[2]["lower_limit"]=-180;rows[2]["upper_limit"]=180;
        run("component.set",{{"instance_path",path(moving)},{"placement_references",rows}});
        const auto value=[&]{return run("component.get",{{"instance_path",path(moving)}}).at("placement_references")[2].at("offset").get<double>();};
        const auto project=[&](kernel::Vec3 p) {
            const auto world=[&](QPointF pixel) {
                const auto ray=view->ray_at(pixel);check(ray.has_value(),"No viewport ray");
                const double t=(p.z-ray->first.z)/ray->second.z;
                return kernel::Vec3{ray->first.x+t*ray->second.x,ray->first.y+t*ray->second.y,p.z};
            };
            const auto zero=world({0,0}),x=world({100,0}),y=world({0,100});
            const double ax=x.x-zero.x,ay=x.y-zero.y,bx=y.x-zero.x,by=y.y-zero.y,det=ax*by-ay*bx;
            return QPointF(100*((p.x-zero.x)*by-(p.y-zero.y)*bx)/det,100*(ax*(p.y-zero.y)-ay*(p.x-zero.x))/det);
        };
        const auto drag=[&](double degrees,bool cancel,std::initializer_list<double> intermediates={}) {
            show();const auto c=candidate();const auto d=view->mesh().dimensions[c.geometry_index];
            const auto tip=view->dimension_handle_position(c,0);check(tip.has_value(),"Grip missing");
            // ray_at passes through the float camera matrix; allow a fraction
            // of a screen pixel when independently reconstructing projection.
            check(std::abs(QLineF(project(d.witness_first),*tip).length()-140.)<.1,"Rotation arm did not retain its requested double length");
            const auto offered=view->selection_candidates_at(*tip);
            check(!offered.empty()&&offered.front().semantic_key==c.semantic_key,"Common picker does not offer radial endpoint first");
            auto u=kernel::Vec3{d.line_first.x-d.witness_first.x,d.line_first.y-d.witness_first.y,d.line_first.z-d.witness_first.z};
            const auto n=d.plane_normal;const double nl=std::hypot(std::hypot(n.x,n.y),n.z);
            const kernel::Vec3 v{(n.y*u.z-n.z*u.y)/nl,(n.z*u.x-n.x*u.z)/nl,(n.x*u.y-n.y*u.x)/nl};
            const auto point_at=[&](double angle){const double a=angle*std::acos(-1.)/180.;return project({d.witness_first.x+u.x*std::cos(a)+v.x*std::sin(a),d.witness_first.y+u.y*std::cos(a)+v.y*std::sin(a),d.witness_first.z+u.z*std::cos(a)+v.z*std::sin(a)});};
            const auto at=point_at(degrees);
            mouse(QEvent::MouseMove,*tip,Qt::NoButton,Qt::NoButton);
            mouse(QEvent::MouseButtonPress,*tip,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,*tip+QPointF(3,3),Qt::NoButton,Qt::LeftButton);
            for(double angle:intermediates)mouse(QEvent::MouseMove,point_at(angle),Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,at,Qt::NoButton,Qt::LeftButton);
            if(cancel){QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();}
            mouse(QEvent::MouseButtonRelease,at,Qt::LeftButton,Qt::NoButton);
        };
        drag(45,false);check(std::abs(value()-45)<.05,"Radial drag did not commit the angle");
        run("undo");check(std::abs(value())<1e-8,"Radial drag was not one Undo step");
        run("redo");check(std::abs(value()-45)<.05,"Radial drag Redo failed");
        drag(90,true);check(std::abs(value()-45)<.05,"Escape committed radial drag");
        drag(170,false);drag(190,false);check(std::abs(value()-180)<.05,"Bounded radial drag crossed its 180-degree stop");
        run("save");const auto saved=assembly::AssemblyDocument::load(file);
        check(std::abs(saved.find_occurrence(moving)->placement_references[2].offset-180)<.05,"Native file lost dragged angle");
        const auto driver_plane=saved.resolve_plane(saved.find_occurrence(moving)->placement_references[2].component_reference).plane;
        const auto follower_plane=saved.resolve_plane(saved.find_occurrence(follower)->placement_references[2].component_reference).plane;
        check(driver_plane.normal.x*follower_plane.normal.x+driver_plane.normal.y*follower_plane.normal.y+driver_plane.normal.z*follower_plane.normal.z>1-1e-7,
            "Dependent mechanism component did not follow the dragged angle");
        rows[2]["offset"]=0;rows[2]["lower_limit"]=-90;rows[2]["upper_limit"]=90;
        run("component.set",{{"instance_path",path(moving)},{"placement_references",rows}});
        drag(120,false);check(std::abs(value()-90)<.05,"Rotation arm ignored the angle limit");
        drag(200,false,{120,160,190});check(std::abs(value()-90)<.05,"Upper stop wrapped to the lower stop at 180 degrees");
        drag(80,false,{120,160,200,160,120});check(std::abs(value()-80)<.05,"Rotation did not return smoothly from the upper stop");
        drag(-120,false, {30,0,-30,-90});check(std::abs(value()+90)<.05,"Rotation arm ignored the lower limit");
        drag(-200,false,{-120,-160,-190});check(std::abs(value()+90)<.05,"Lower stop wrapped to the upper stop at minus 180 degrees");
        drag(-80,false,{-120,-160,-200,-160,-120});check(std::abs(value()+80)<.05,"Rotation did not return smoothly from the lower stop");
        drag(90,false,{0,45});
        const auto open_properties = [&] {
            auto* tree = window.findChild<QTreeWidget*>();
            check(tree, "Component Tree missing");
            QTreeWidgetItem* selected{};
            for (QTreeWidgetItemIterator item(tree); *item; ++item) {
                if ((*item)->data(0, Qt::UserRole + 1).toString().toStdString() == path(moving) &&
                    (*item)->data(0, Qt::UserRole + 3).toString() == "part-occurrence") {
                    selected = *item;
                    break;
                }
            }
            check(selected, "Component Properties Tree row missing");
            window.show_tree_item_properties(selected);
            flush();
            check(editor(), "Component Properties did not open");
        };
        const auto body_calls = kernel::body_calculation_count.load();
        // Enter placement rows for the first time and manipulate their draft
        // while reference entry remains armed, before any placement OK.
        open_properties();const auto first_rows=editor()->placement_references();
        editor()->reject();flush();
        run("component.set",{{"instance_path",path(moving)},{"placement_references",commands::Json::array()}});
        open_properties();editor()->set_placement_references(first_rows);flush();
        auto* reference_table=editor()->findChild<QTableWidget*>("componentPlacementTable");
        check(reference_table&&reference_table->item(0,1),"First placement reference input missing");
        const auto reference_at=reference_table->visualItemRect(reference_table->item(0,1)).center();
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,reference_at,reference_table->viewport()->mapToGlobal(reference_at),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(reference_table->viewport(),&event);flush();
        }
        drag(25,false);
        check(editor()&&std::abs(editor()->placement_references()[2].offset-25)<.05,
            "First placement arm ignored dragging while reference entry was armed");
        check(dynamic_cast<ui::ReferenceCellItem*>(reference_table->item(0,1))->is_active_input(),
            "First placement drag lost the active reference field");
        check(run("component.get",{{"instance_path",path(moving)}}).at("placement_references").empty(),
            "First placement drag committed its private reference rows");
        drag(-15,true);
        check(std::abs(editor()->placement_references()[2].offset-25)<.05,"First placement Escape lost its earlier draft");
        editor()->reject();flush();
        check(run("component.get",{{"instance_path",path(moving)}}).at("placement_references").empty(),
            "First placement Cancel committed its draft");
        rows[2]["offset"]=90;
        run("component.set",{{"instance_path",path(moving)},{"placement_references",rows}});
        open_properties();
        drag(40, false);
        check(std::abs(editor()->placement_references()[2].offset - 40) < .05 &&
              std::abs(value() - 90) < .05, "Properties drag did not remain private");
        drag(-30, true);
        check(editor() && std::abs(editor()->placement_references()[2].offset - 40) < .05,
              "Escape lost the preceding Properties draft");
        editor()->buttons()->button(QDialogButtonBox::Cancel)->click();
        flush();
        check(!editor() && std::abs(value() - 90) < .05, "Cancel committed the dragged draft");
        open_properties();
        drag(-45, false);
        editor()->buttons()->button(QDialogButtonBox::Ok)->click();
        flush();
        check(!editor() && std::abs(value() + 45) < .05, "Properties OK lost the dragged angle");
        run("undo");
        check(std::abs(value() - 90) < .05, "Properties drag was not one Undo step");
        run("redo");
        check(std::abs(value() + 45) < .05, "Properties drag Redo failed");
        run("save");
        const auto committed = assembly::AssemblyDocument::load(file);
        const auto normal = [&](const std::string& id) {
            return committed.resolve_plane(committed.find_occurrence(id)->placement_references[2].component_reference).plane.normal;
        };
        const auto a = normal(moving), b = normal(follower);
        check(a.x*b.x + a.y*b.y + a.z*b.z > 1 - 1e-7,
              "Properties drag did not settle its follower");
        check(kernel::body_calculation_count.load() == body_calls,
              "Properties drag regenerated material geometry");
        show();window.grab().save(QString::fromStdString((directory/"rotation-handle.png").string()));
        std::cout<<"Rotation arm: common picker, angle editing, Undo/Redo, Escape, 180-degree crossing, Properties draft/Cancel/OK, followers and native save passed\n";
        // The ordinary origin grip becomes a bounded translation control. The
        // actual mouse path also crosses the stroke sideways, which must not
        // change its constrained Y/Z coordinates or its rotation.
        run("new",{{"type","assembly"},{"name",stem+"-linear"}});
        const std::string cylinder=run("component.insert",{{"source",part.document_id}}).at("occurrence");
        const std::string piston=run("component.insert",{{"source",part.document_id}}).at("occurrence");
        run("component.set",{{"instance_path",path(cylinder)},{"grounded",true}});
        auto linear=commands::Json::array();
        for(const auto* plane:{"origin:plane:yz","origin:plane:xz","origin:plane:xy"})
            linear.push_back({{"kind","plane_coincident"},{"component",ref(piston,plane)},{"target",ref(cylinder,plane)},{"offset",0}});
        linear[0]["offset"]=5;linear[0]["lower_limit"]=-10;linear[0]["upper_limit"]=20;
        run("component.set",{{"instance_path",path(piston)},{"placement_references",linear}});
        view->set_projection_mode(viewer::ProjectionMode::Orthographic);view->set_camera_state({1,0,0,0,80,0,0,60});flush();
        const auto piston_value=[&]{return run("component.get",{{"instance_path",path(piston)}}).at("placement_references")[0].at("offset").get<double>();};
        const auto select_piston=[&] {
            auto* tree=window.findChild<QTreeWidget*>();QTreeWidgetItem* item{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path(piston)&&
                (*it)->data(0,Qt::UserRole+3).toString()=="part-occurrence"){item=*it;break;}
            check(item,"Piston Tree row missing");for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->scrollToItem(item);flush();const auto at=tree->visualItemRect(item).center();
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,at,tree->viewport()->mapToGlobal(at),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(),&event);flush();
            }
        };
        const auto point_drag=[&](double target,bool cancel=false) {
            if(!editor())select_piston();flush();
            const auto before=editor()?editor()->placement_references()[0].offset:piston_value();
            const auto p=project({before,0,0}),q=project({target,12,0});
            const auto offers=view->selection_candidates_at(p);
            check(!offers.empty()&&offers.front().kind==viewer::CandidateKind::Vertex&&
                offers.front().semantic_key=="origin:point"&&offers.front().instance_path==path(piston),
                "Common picker did not offer the bounded translation origin grip");
            mouse(QEvent::MouseMove,p,Qt::NoButton,Qt::NoButton);
            mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,p+QPointF(3,3),Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);
            if(cancel){QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();}
            mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
            std::cout<<"Translation grip target="<<target<<" cancel="<<cancel<<" actual="
                <<(editor()?editor()->placement_references()[0].offset:piston_value())<<std::endl;
        };
        point_drag(50);check(std::abs(piston_value()-20)<1e-7,"Translation grip exceeded its upper stop");
        run("undo");check(std::abs(piston_value()-5)<1e-7,"Bounded translation was not one Undo step");
        run("redo");check(std::abs(piston_value()-20)<1e-7,"Bounded translation Redo failed");
        point_drag(-50);check(std::abs(piston_value()+10)<1e-7,"Translation grip exceeded its lower stop");
        point_drag(0);check(std::abs(piston_value())<.005,"Translation grip did not cross zero within subpixel tolerance");
        const auto zero_pose=piston_value();
        point_drag(8,true);check(piston_value()==zero_pose,"Escape committed bounded translation");
        auto* tree=window.findChild<QTreeWidget*>();
        const auto open_piston_properties=[&] {
            QTreeWidgetItem* piston_item{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path(piston)&&
                    (*it)->data(0,Qt::UserRole+3).toString()=="part-occurrence"){piston_item=*it;break;}
            check(piston_item,"Bounded translation Properties Tree row missing");
            // Opening Properties rebuilds the Tree. No iterator may still be
            // registered with Qt while it removes/reparents the previous rows.
            window.show_tree_item_properties(piston_item);
            flush();check(editor(),"Bounded translation Properties did not open");
        };
        open_piston_properties();point_drag(-4);
        editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(!editor()&&piston_value()==zero_pose,"Bounded Properties Cancel committed a private stroke");
        open_piston_properties();
        point_drag(15);check(std::abs(editor()->placement_references()[0].offset-15)<.005&&piston_value()==zero_pose,
            "Bounded Properties drag did not stay private");
        const auto draft_offset=editor()->placement_references()[0].offset;
        point_drag(-8,true);check(editor()->placement_references()[0].offset==draft_offset,"Escape lost the preceding bounded draft");
        editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!editor()&&piston_value()==draft_offset,"Bounded Properties OK did not commit");
        run("save");const auto linear_saved=assembly::AssemblyDocument::load(directory/(stem+"-linear.asmz"));
        const auto& piston_pose=linear_saved.find_occurrence(piston)->placement;
        check(std::abs(piston_pose.x-draft_offset)<1e-8&&std::abs(piston_pose.y)<1e-7&&std::abs(piston_pose.z)<1e-7&&
            std::abs(piston_pose.rotation_x)+std::abs(piston_pose.rotation_y)+std::abs(piston_pose.rotation_z)<1e-6,
            "Translation grip escaped its axis or failed to persist");
        check(linear_saved.find_occurrence(piston)->placement_references[0].lower_limit==-10&&
            linear_saved.find_occurrence(piston)->placement_references[0].upper_limit==20,"Native save lost stroke limits");
        for(const bool locked:{false,true}) {
            linear[0]["offset"]=15;
            if(locked){linear[0]["lower_limit"]=-10;linear[0]["upper_limit"]=20;linear[0]["locked"]=true;}
            else{linear[0]["lower_limit"]=nullptr;linear[0]["upper_limit"]=nullptr;}
            run("component.set",{{"instance_path",path(piston)},{"placement_references",linear}});
            const auto immobile_offset=piston_value();
            select_piston();flush();
            const auto p=project({15,0,0}),q=project({18,0,0});
            mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
            check(piston_value()==immobile_offset,locked?
                "Origin grip edited a locked driving distance":"Origin grip edited an unbounded driving distance");
        }
        for(const bool flip:{false,true})for(const bool lower_only:{false,true}) {
            linear[0]["offset"]=5;linear[0]["locked"]=false;
            linear[0]["lower_limit"]=lower_only?commands::Json(-10):commands::Json(nullptr);
            linear[0]["upper_limit"]=lower_only?commands::Json(nullptr):commands::Json(20);
            linear[0]["flip"]=flip;linear[1]["flip"]=flip;
            run("component.set",{{"instance_path",path(piston)},{"placement_references",linear}});
            point_drag(-50);check(std::abs(piston_value()-(lower_only?-10:-50))<.005,"One-sided lower bound or opposite plane side failed");
            point_drag(50);check(std::abs(piston_value()-(lower_only?50:20))<.005,"One-sided upper bound or opposite plane side failed");
            run("save");const auto saved_side=assembly::AssemblyDocument::load(directory/(stem+"-linear.asmz"));
            const auto& item=*saved_side.find_occurrence(piston);
            check(item.placement_references[0].flip==flip&&std::abs(item.placement.x-piston_value())<1e-8&&
                std::abs(item.placement.y)<1e-7&&std::abs(item.placement.z)<1e-7,"One-sided motion lost its native side or exact guide equation");
        }
        run("component.set",{{"instance_path",path(piston)},{"grounded",true}});
        const auto grounded=piston_value();select_piston();flush();
        const auto start=project({grounded,0,0}),finish=project({grounded+8,12,0});
        mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,finish,Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,finish,Qt::LeftButton,Qt::NoButton);
        check(piston_value()==grounded,"Grounded component escaped through its bounded origin grip");
        check(kernel::body_calculation_count.load()==body_calls,"Translation grip calculated material geometry");
        std::cout<<"Translation grip: signed stroke, lateral rejection, both/one-sided limits, both plane sides, zero, private Properties/OK/Cancel/Escape, Undo/Redo, grounded/locked/unbounded rejection and native reopen passed\n";
        // A partially placed component has an independent, genuinely free
        // translation. No bounded driving dimension is needed in Properties.
        for (int planes : {0, 1, 2, 3}) {
            auto constraints=commands::Json::array();
            for(int i=0;i<planes;++i) {
                const char* plane=i==0?"origin:plane:xy":i==1?"origin:plane:xz":"origin:plane:yz";
                constraints.push_back({{"kind","plane_coincident"},{"component",ref(piston,plane)},
                    {"target",ref(cylinder,plane)},{"offset",0}});
            }
            run("component.set",{{"instance_path",path(piston)},{"grounded",false},{"placement_references",constraints}});
            const auto stored=run("component.get",{{"instance_path",path(piston)}});
            open_piston_properties();
            editor()->set_active_reference_cell(planes,false);flush();
            if(planes==3)editor()->set_active_reference_cell(std::nullopt);
            const auto initial=editor()->pending_value();
            const auto move=[&](double dx,double dy) {
                const auto before=editor()->pending_value().placement;
                const auto p=project({before.x,before.y,before.z});
                const auto q=project({before.x+dx,before.y+dy,before.z});
                if(planes<3) {
                    const auto offers=view->selection_candidates_at(p);
                    check(!offers.empty()&&offers.front().kind==viewer::CandidateKind::Vertex&&
                        offers.front().semantic_key=="origin:point"&&offers.front().instance_path==path(piston),
                        "Partial placement lost its free origin grip during reference entry");
                }
                mouse(QEvent::MouseMove,p,Qt::NoButton,Qt::NoButton);
                mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
                mouse(QEvent::MouseMove,p+QPointF(3,3),Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
            };
            for(double dx : {9.,-16.,5.}) {
                const auto before=editor()->pending_value().placement;
                move(dx,7.);
                const auto after=editor()->pending_value().placement;
                check(std::abs(after.x-before.x-(planes<3?dx:0.))<.005&&
                    std::abs(after.y-before.y-(planes<2?7.:0.))<.005&&std::abs(after.z-before.z)<1e-7&&
                    after.rotation_x==before.rotation_x&&after.rotation_y==before.rotation_y&&after.rotation_z==before.rotation_z,
                    "Partial placement drag escaped its planes, failed to move or rotated the component");
                check(editor()->placement_references()==initial.placement_references,
                    "Free placement drag changed a driving distance or its identity");
                check(run("component.get",{{"instance_path",path(piston)}})==stored,
                    "Partial placement drag committed before OK");
            }
            editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run("component.get",{{"instance_path",path(piston)}})==stored,"Partial placement Cancel changed the component");
            if(planes==3)continue;
            open_piston_properties();move(11.,6.);
            const auto final=editor()->pending_value().placement;
            editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            const auto committed=run("component.get",{{"instance_path",path(piston)}});
            check(committed!=stored,"Partial placement OK did not commit the move");
            run("undo");check(run("component.get",{{"instance_path",path(piston)}})==stored,"Partial placement Undo failed");
            run("redo");check(run("component.get",{{"instance_path",path(piston)}})==committed,"Partial placement Redo failed");
            run("save");const auto reopened=assembly::AssemblyDocument::load(directory/(stem+"-linear.asmz"));
            check(reopened.find_occurrence(piston)->placement==final,"Partial placement native reopen lost its frame");
        }
        check(kernel::body_calculation_count.load()==body_calls,"Partial placement drag calculated material geometry");
        std::cout<<"Partial placement: zero/one/two/three planes, active reference entry, repeated signed mouse drags, exact planes, private draft, Cancel/OK, Undo/Redo and reopen passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"Rotation arm GUI: "<<error.what()<<'\n';window.grab().save(QString::fromStdString((directory/"rotation-handle-failure.png").string()));return 1;}
}
}
