#include "assembly_workspace_window.hpp"
#include "sketch_properties_dialog.hpp"
#include "primitive_properties_dialog.hpp"
#include <zima/document/bend.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QVariantAnimation>
#include <QApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QFileDialog>
#include <QCheckBox>
#include <QTimer>
#include <QLineEdit>
#include <QToolButton>
#include <zima/document/placement_orientation.hpp>
#include "sheet_tab_dialog.hpp"
#include "derived_copy_dialog.hpp"
#include <QLabel>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QTableWidget>
#include <QTreeWidget>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>

namespace zima::app {
int verify_sheet_revolution_anchors_ui(QApplication& application,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()));window.resize(1400,1000);window.show();flush();
        const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",arguments}}.dump()));
            if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
        };
        auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Sheet Revolution anchors");part.set_body_history(graph);
        const auto file=directory/"sheet-revolution-anchors-ui.prtz";part.save(file);
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"Revolution anchor fixture did not open");flush();
        run("body.activate",{{"body",body}});window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Missing Revolution View");
        // Fit and project the scripted mouse events only after the view has
        // reached its requested orientation.
        const auto finish_camera = [&] {
            for (auto* animation : view->findChildren<QVariantAnimation*>())
                if (animation->state() == QAbstractAnimation::Running)
                    animation->setCurrentTime(animation->duration());
            flush();
        };
        const auto flat=run("flat.create",{{"width_mm",30.},{"height_mm",12.},{"thickness_mm",1.}}).at("container").get<std::string>();
        const auto found=std::ranges::find_if(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==flat&&
            kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&e.points.size()==2&&
            std::abs(e.points.front().x-30)<1e-7&&std::abs(e.points.back().x-30)<1e-7&&
            std::abs(e.points.front().z)<1e-7&&std::abs(e.points.back().z)<1e-7;});
        check(found!=view->mesh().edges.end(),"Revolution attachment edge missing");const auto edge=*found;
        const auto editor=[&]() -> PrimitivePropertiesDialog* {
            for(auto* dialog:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<PrimitivePropertiesDialog*>(dialog);p&&p->isVisible())return p;
            return nullptr;
        };
        const auto click=[&](QPushButton* button) {
            if(!button||!button->isVisible()||!button->isEnabled()) {
                static_cast<void>(window.grab().save(QString::fromStdWString((directory/"sheet-revolution-anchors-failed.png").wstring())));
                throw std::runtime_error("Required Revolution button is unavailable: "+(button?
                    button->objectName().toStdString()+" visible="+std::to_string(button->isVisible())+" enabled="+std::to_string(button->isEnabled()):"missing"));
            }
            const QPointF at=button->rect().center(),global=button->mapToGlobal(at.toPoint());
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,at,global,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(button,&event);
            }
            flush();
        };
        window.findChild<QAction*>("sheetRevolutionAction")->trigger();flush();check(editor(),"Sheet Revolution command did not open");
        const auto check_direction=[&](bool attached) {
            auto* direction=editor()->findChild<QComboBox*>("extrusionDirection");
            auto* swap=editor()->findChild<QPushButton*>("sheetRevolutionSwapSides");
            check(direction&&swap&&direction->isEnabled()!=attached&&swap->isEnabled()!=attached,
                "Rolled sheet direction and swap must be locked only on a sheet edge");
            const auto prior=editor()->extrusion_direction_reversed();
            swap->click();flush();
            check(editor()->extrusion_direction_reversed()==(attached?prior:!prior),"Wrong rolled sheet swap behavior");
            if(!attached){swap->click();flush();}
        };
        const auto check_plane=[&](bool attached) {
            auto* plane=editor()->findChild<QWidget*>("profilePlaneSelector");
            auto* sketch=editor()->findChild<QPushButton*>("primitiveOwnSketchButton");
            check(plane&&plane->isVisible()&&sketch&&sketch->parentWidget()==plane&&sketch->isEnabled(),
                "Rolled sheet plane and Sketch must share a row");
            for(const auto* name:{"profilePlaneChoiceXY","profilePlaneChoiceXZ","profilePlaneChoiceYZ","profilePlaneView"}) {
                auto* item=editor()->findChild<QWidget*>(name);
                check(item&&item->isVisible()&&item->isEnabled()!=attached,"Wrong rolled sheet plane state");
            }
        };
        check_plane(false);check_direction(false);
        auto* second=editor()->findChild<QComboBox*>("sheetRevolutionSecondType");
        auto* symmetric=editor()->findChild<QCheckBox*>("sheetRevolutionSymmetric");
        auto* forward=editor()->findChild<QDoubleSpinBox*>("revolutionAngle");
        auto* reverse=editor()->findChild<QDoubleSpinBox*>("revolutionReverseAngle");
        check(second&&symmetric&&forward&&reverse&&!reverse->isEnabled(),"Missing sheet revolution side controls");
        const double original=forward->value();
        second->setCurrentIndex(1);forward->setValue(45);reverse->setValue(30);flush();
        check(reverse->isEnabled()&&editor()->pending_value().revolution.angle_reverse==30,"Independent angles failed");
        symmetric->click();flush();
        check(forward->value()==45&&reverse->value()==45&&!reverse->isEnabled(),"Symmetric rolled sheet lost its angle");
        symmetric->click();flush();
        check(reverse->value()==30,"Symmetry lost the separate second angle");
        forward->setValue(original);flush();
        check(editor()->set_reference(0,{edge.reference.instance_path,edge.reference.owner_id,edge.reference.semantic_key},"Sheet edge"),"Sheet Revolution rejected a valid edge");flush();
        const auto feature=editor()->pending_value();const auto sketch_id=feature.revolution.sketch_id;
        check(feature.revolution.sheet_attachment,"Sheet Revolution did not enable edge attachment");
        check_plane(true);
        check_direction(true);
        check(!second->isEnabled()&&second->currentData()=="one_side"&&!symmetric->isEnabled()&&
              !symmetric->isChecked()&&!reverse->isEnabled(),"Attached roll allows a reverse side");
        const auto reversed=editor()->extrusion_direction_reversed();
        editor()->set_forward_extent_and_direction(20,!reversed);flush();
        check(editor()->extrusion_direction_reversed()==reversed&&forward->value()==forward->minimum(),
              "Dragging across zero flipped the attached roll");
        editor()->set_forward_extent_and_direction(original,reversed);flush();
        auto* table=editor()->findChild<QTableWidget*>("primitiveReferenceTable");
        check(table&&table->rowCount()>=3,"Missing rolled sheet placement rows");
        for(int i=0;i<3;++i)for(int col:{0,2})if(auto* field=table->cellWidget(i,col))
            check(!field->isEnabled(),"Unlocked automatic rolled sheet reference");
        const auto points=[&] {
            check(editor(),"Revolution Properties disappeared before Sketch entry");
            click(editor()->findChild<QPushButton*>("primitiveOwnSketchButton"));
            check(!editor(),"Revolution Sketch editor did not open");
            std::map<std::string,kernel::Vec3> positions;
            for(const auto& point:view->mesh().points)if(point.reference.owner_id==sketch_id&&point.reference.semantic_key.starts_with("point:"))
                positions.emplace(point.reference.semantic_key,point.position);
            check(positions.size()==4,"Revolution Sketch lost profile/axis point identities");
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();check(editor(),"Revolution Sketch did not return to Properties");
            return positions;
        };
        const auto expected=points();
        const auto equivalent=[&](const auto& actual) {
            check(actual.size()==expected.size(),"Revolution changed point count");
            for(const auto& [id,p]:expected) {
                const auto q=actual.find(id);check(q!=actual.end(),"Revolution changed point identity");
                check(std::hypot(p.x-q->second.x,p.y-q->second.y,p.z-q->second.z)<1e-7,"Revolution anchor/Sketch entry moved its profile or axis");
            }
        };
        for(const auto* name:{"sheetRevolutionMidpoint","sheetRevolutionOtherEndpoint","sheetRevolutionFirstEndpoint","sheetRevolutionMidpoint"}) {
            click(editor()->findChild<QPushButton*>(name));
            check(editor()->findChild<QPushButton*>(name)->isChecked(),"Wrong active sheet anchor");
            check_direction(true);
            equivalent(points());
            check(editor()->findChild<QPushButton*>(name)->isChecked(),"Sketch return lost the selected anchor");
            check_direction(true);
        }
        click(editor()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok));
        if(editor()) {
            QString details;
            for(auto* label:editor()->findChildren<QLabel*>())if(label->isVisible())details+=label->text()+"; ";
            static_cast<void>(window.grab().save(QString::fromStdWString((directory/"sheet-revolution-anchors-failed.png").wstring())));
            throw std::runtime_error("Attached Revolution OK failed: "+details.toStdString());
        }
        run("save");
        std::vector<kernel::BodyResult> cache;const auto saved=document::PartDocument::load(file,&cache);
        check(!cache.empty()&&cache.back().calculation_errors.empty(),"Revolution GUI saved unresolved material");
        const auto verify_native=[&](const document::PartDocument& document) {
            const auto sketch=std::ranges::find(document.sketches,sketch_id,&sketcher::Sketch::id);
            check(sketch!=document.sketches.end(),"Native Revolution lost its Sketch");
            std::map<std::string,kernel::Vec3> positions;
            for(const auto& p:sketch->points)positions.emplace("point:"+p.id,sketch->world_point(p.x,p.y));
            equivalent(positions);
        };
        verify_native(saved);
        const auto open=[&] {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&
                (*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
            check(row,"Revolution Tree row missing");window.show_tree_item_properties(row);flush();check(editor(),"Revolution Properties did not reopen");
            check_direction(true);
        };
        for(bool cancel:{true,false}) {
            open();const auto revision=run("documents");const auto count=kernel::body_calculation_count.load();
            click(editor()->findChild<QPushButton*>("sheetRevolutionOtherEndpoint"));equivalent(points());
            if(cancel)check(kernel::body_calculation_count.load()==count,"Revolution preview recalculated material");
            click(editor()->findChild<QDialogButtonBox*>()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok));check(!editor(),"Revolution confirmation did not close");
            if(cancel)check(run("documents")==revision&&kernel::body_calculation_count.load()==count,"Revolution Cancel changed the model");
            run("save");verify_native(document::PartDocument::load(file));
            // Both the retained midpoint and the changed endpoint must accept
            // an untouched confirmation without a calculation or Undo record.
            open();const auto unchanged_revision=run("documents");const auto unchanged_count=kernel::body_calculation_count.load();
            click(editor()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok));
            check(!editor()&&run("documents")==unchanged_revision&&kernel::body_calculation_count.load()==unchanged_count,
                "Unchanged endpoint/midpoint Properties recalculated or changed history");
        }
        run("undo");run("redo");run("save");verify_native(document::PartDocument::load(file));
        run("close",{{"discard",true}});check(window.open_document_path(QString::fromStdWString(file.wstring())),"Revolution native reopen failed");flush();
        run("body.activate",{{"body",body}});open();equivalent(points());
        const auto revision=run("documents");const auto count=kernel::body_calculation_count.load();
        const auto before_unchanged=document::PartDocument::load(file).serialized();
        click(editor()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok));
        const auto after_revision=run("documents");
        if(editor()||after_revision!=revision||kernel::body_calculation_count.load()!=count) {
            std::cerr<<"Unchanged OK dialog="<<bool(editor())<<" calculations="<<kernel::body_calculation_count.load()-count
                <<" before="<<revision.dump()<<" after="<<after_revision.dump()<<'\n';
            if(!editor()) {run("save");std::cerr<<commands::Json::diff(before_unchanged,document::PartDocument::load(file).serialized()).dump(2)<<'\n';}
            throw std::runtime_error("Unchanged Revolution OK changed history or calculated geometry");
        }
        check(window.grab().save(QString::fromStdWString((directory/"sheet-revolution-anchors.png").wstring())),"Revolution screenshot failed");
        // Move the existing oriented axis across the attached generator in
        // Sketcher. The material must continue to leave the edge on the same side.
        open();
        const auto original_direction=editor()->pending_value().revolution.direction;
        const auto cross_axis=[&](double sign) {
            click(editor()->findChild<QPushButton*>("primitiveOwnSketchButton"));
            check(!editor(),"Missing attached Revolution Sketch");
            window.findChild<QAction*>("sketchNormalViewAction")->trigger();flush();finish_camera();
            const auto initial=*window.active_sketch_for_test();
            view->fit_points({initial.world_point(-45,-20),initial.world_point(45,20)});flush();
            const auto axis=std::ranges::find(initial.segments,feature.revolution.axis_segment_id,&sketcher::SketchSegment::id);
            check(axis!=initial.segments.end(),"Missing attached Revolution axis");
            const auto local=[&](QPointF at){
                const auto ray=view->ray_at(at);
                return initial.intersect_ray(ray->first,ray->second).value();
            };
            const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
            const double ux=b[0]-a[0],uy=b[1]-a[1],vx=c[0]-a[0],vy=c[1]-a[1];
            const auto screen=[&](double x,double y){
                return QPointF((x-a[0])*vy-(y-a[1])*vx,ux*(y-a[1])-uy*(x-a[0]))*(100./(ux*vy-uy*vx));
            };
            const auto send=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
                QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            for(const auto& pid:{axis->first_point_id,axis->second_point_id}) {
                const auto* p=window.active_sketch_for_test()->find_point(pid);
                if(p->y*sign>0)continue;
                const auto start=screen(p->x,p->y),end=screen(p->x,10.*sign);
                send(QEvent::MouseMove,start,Qt::NoButton,Qt::NoButton);
                send(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                for(double t:{.15,.7,1.})send(QEvent::MouseMove,start+(end-start)*t,Qt::NoButton,Qt::LeftButton);
                send(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
                check(window.active_sketch_for_test()->find_point(pid)->y*sign>1,"Attached Revolution axis point did not cross the generator");
            }
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            check(editor()&&editor()->pending_value().revolution.direction==(sign>0?original_direction:
                (original_direction==document::ExtrusionDirection::Forward?document::ExtrusionDirection::Reverse:document::ExtrusionDirection::Forward)),
                "Attached Revolution reversed its departure tangent after dragging the axis");
        };
        cross_axis(-1.);
        click(editor()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok));
        check(!editor(),"Crossed Revolution could not be calculated");
        run("save");const auto crossed=document::PartDocument::load(file);
        const auto tangent=[&](const auto& model) {
            for(const auto& op:model.kernel_operations())if(op.owner_id==feature.id&&op.sheet_material)
                return op.sheet_material->tangent;
            throw std::runtime_error("Missing attached Revolution material");
        };
        check(kernel::sheet_material::dot(tangent(saved),tangent(crossed))>1.-1e-8,"Material after axis drag left the opposite side");
        run("undo");run("save");verify_native(document::PartDocument::load(file));
        run("redo");run("save");
        check(document::PartDocument::load(file).serialized()==crossed.serialized(),"Axis crossing Redo changed definition");
        open();cross_axis(1.);
        click(editor()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel));
        run("save");check(document::PartDocument::load(file).serialized()==crossed.serialized(),"Cancel changed the attached direction");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHEET_TAB")) {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto row=[&](const std::string& id) -> QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id)return *it;
                throw std::runtime_error("Missing native Tree row "+id);
            };
            auto send=[&](QWidget* w,QPoint at) {
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent mouse(type,at,w->mapToGlobal(at),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(w,&mouse);
                }
                flush();
            };
            const auto select=[&](QTreeWidgetItem* item){
                for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
                tree->scrollToItem(item);flush();send(tree->viewport(),tree->visualItemRect(item).center());
            };
            window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
            select(row(feature.id));
            auto* action=window.findChild<QAction*>("sheetTabAction");
            check(action&&action->isEnabled(),"Missing tab command");
            action->trigger();flush();
            auto* tab=dynamic_cast<SheetTabDialog*>(window.findChild<QDialog*>("sheetTabDialog"));
            check(tab,"No tab dialog");
            check(tab->selecting()&&tab->definition().sheet_tab.source_id.empty(),"A whole roll preselected a rim");
            auto* rimTable=tab->findChild<QTableWidget*>("sheetTabSource");
            check(tab->findChild<QWidget*>("sheetTabAnchors")->isHidden(),"Anchor row without a rim");
            const auto replace=[&]{
                send(rimTable->viewport(),rimTable->visualItemRect(rimTable->item(0,1)).center());
                check(tab->selecting(),"Tab field did not arm replacement");
            };
            const auto pick=[&](bool second) {
                using namespace kernel::sheet_material;
                view->set_standard_view(viewer::StandardView::Isometric);finish_camera();view->fit_all();flush();
                // Pick well away from the midpoint on the outer skin of the
                // 12 mm long roll, including the Boolean edge at the far end.
                const auto& edges=view->mesh().edges;
                const auto it=std::ranges::find_if(edges,[&](const auto& e){
                    return e.points.size()>3&&e.measured_length&&std::abs(*e.measured_length-11.*std::numbers::pi/2)<1e-5&&
                        std::abs(e.points.front().y-(second?12.:0.))<1e-5;
                });
                check(it!=edges.end(),"Missing circular rim in tab input");
                const auto p=it->points[it->points.size()/4];
                const auto origin=view->ray_at({0.,0.})->first;
                const auto pixel=[&](QPointF at){
                    const auto step=sub(view->ray_at(at)->first,origin);
                    return qRound(100.*dot(sub(p,origin),step)/dot(step,step));
                };
                const QPoint at(pixel({100.,0.}),pixel({0.,100.}));
                const auto offers=view->selection_candidates_at(at);
                check(!offers.empty()&&offers.front().kind==viewer::CandidateKind::Edge&&
                    offers.front().semantic_key==it->reference.semantic_key,"Tab picker missed the requested arc");
                send(view,at);
                const auto& draft=tab->definition().sheet_tab;
                check(!tab->selecting()&&draft.source_id==feature.id&&draft.second_end==second&&
                    draft.rim&&draft.rim->edge.semantic_key==it->reference.semantic_key&&
                    draft.rim->edge.owner_id==it->reference.owner_id&&!draft.rim->missing&&
                    draft.offset==0.&&!view->transient_edges().empty(),"Tab did not centre on the selected rim");
                check(tab->findChild<QCheckBox*>("sheetTabEnd")->isChecked()==second,"Axial end control out of sync");
                auto* first=tab->findChild<QPushButton*>("sheetTabFirstEndpoint");
                auto* middle=tab->findChild<QPushButton*>("sheetTabMidpoint");
                auto* last=tab->findChild<QPushButton*>("sheetTabOtherEndpoint");
                auto* width=tab->findChild<QDoubleSpinBox*>("sheetTabWidth");
                check(first&&middle&&last&&middle->isVisibleTo(tab)&&middle->isChecked(),"Tab must start at the middle");
                const auto check_anchor=[&](QPushButton* selected) {
                    for(auto* button:{first,middle,last}) {
                        const auto image=button->grab().toImage();
                        check(button->isChecked()==(button==selected)&&
                            (image.pixelColor(10,image.height()/2)==QColor("#00D1FF"))==(button==selected),
                            "Only the selected Tab anchor should be azure");
                    }
                };
                check_anchor(middle);
                const double previous=draft.width;
                for(auto* target:{first,last}) {
                    click(target);check_anchor(target);
                    for(double w:{previous,previous-1.,previous}) {
                        width->setValue(w);flush();
                        const double m=.5*(draft.rim->lower+draft.rim->upper)+draft.offset;
                        const double error=target==first?m-w*.5-draft.rim->lower:m+w*.5-draft.rim->upper;
                        check(target->isChecked()&&!middle->isChecked()&&first->isChecked()!=last->isChecked()&&
                            std::abs(error)<1e-10&&draft.second_end==second&&!view->transient_edges().empty(),
                            "Tab end alignment or preview changed during a width edit");
                    }
                }
                click(middle);check_anchor(middle);
                check(middle->isChecked()&&draft.offset==0.,"Tab did not return to the arc midpoint");
            };
            pick(true);
            auto* eye=rimTable->cellWidget(0,2)->findChild<QToolButton*>();
            send(eye,eye->rect().center());
            check(tab->inspecting()&&!tab->selecting(),"Inspection entered replacement");
            click(rimTable->cellWidget(0,0)->findChild<QPushButton*>());
            check(tab->selecting()&&!tab->inspecting()&&tab->definition().sheet_tab.source_id.empty()&&
                rimTable->rowCount()==1&&view->transient_edges().empty()&&!tab->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),
                "Clearing the rim retained selection or draft material");
            pick(false);
            tab->findChild<QDoubleSpinBox*>("sheetTabOffset")->setValue(1.);
            replace();pick(true);replace();pick(false);
            tab->findChild<QDoubleSpinBox*>("sheetTabOffset")->setValue(.75);
            tab->findChild<QDoubleSpinBox*>("sheetTabWidth")->setValue(5.);
            tab->findChild<QDoubleSpinBox*>("sheetTabHeight")->setValue(7.);
            check(tab->findChild<QPushButton*>("sheetTabMidpoint")->isChecked(),
                "A custom Tab offset must keep the midpoint datum selected");
            const auto tab_id=tab->definition().id;
            const auto picked_rim=tab->definition().sheet_tab.rim;
            flush();static_cast<void>(window.grab().save(QString::fromStdWString((directory/"tab-preview.png").wstring())));
            click(tab->buttons()->button(QDialogButtonBox::Ok));
            check(!window.findChild<QDialog*>("sheetTabDialog"),"Sheet tab OK failed");
            run("save");const auto doc=document::PartDocument::load(file);
            check(doc.find_container(tab_id)&&doc.find_container(tab_id)->sheet_tab==
                document::SheetTabParameters{feature.id,false,.75,5.,7.,picked_rim},"Wrong rim or dimensions after save");
            window.show_tree_item_properties(row(tab_id));flush();
            tab=dynamic_cast<SheetTabDialog*>(window.findChild<QDialog*>("sheetTabDialog"));
            check(tab&&tab->definition().sheet_tab==doc.find_container(tab_id)->sheet_tab,"Tab edit");
            check(tab->findChild<QPushButton*>("sheetTabMidpoint")->isChecked(),
                "Reopened Tab lost the midpoint datum of its custom offset");
            rimTable=tab->findChild<QTableWidget*>("sheetTabSource");
            replace();pick(true);
            tab->findChild<QDoubleSpinBox*>("sheetTabHeight")->setValue(8.);
            click(tab->buttons()->button(QDialogButtonBox::Cancel));
            run("save");check(document::PartDocument::load(file).serialized()==doc.serialized(),"Tab Cancel");
            select(row(tab_id));
            window.findChild<QAction*>("patternAction")->trigger();flush();
            auto* pattern=dynamic_cast<DerivedCopyDialog*>(window.findChild<QDialog*>("patternDialog"));
            check(pattern&&pattern->derived_copy.source_ids==std::vector<std::string>{tab_id},
                "Standard Pattern did not accept the selected tab");
            pattern->findChild<QComboBox*>("patternMode")->setCurrentIndex(1);
            pattern->findChild<QSpinBox*>("patternCircularCount")->setValue(2);
            pattern->findChild<QCheckBox*>("patternFullCircle")->setChecked(false);
            pattern->findChild<QDoubleSpinBox*>("patternAngle")->setValue(-30.);
            pattern->set_plane({{},feature.id,"axis:primary"},"Roll axis");flush();
            const auto pattern_id=pattern->pending.id;
            click(pattern->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok));
            check(!window.findChild<QDialog*>("patternDialog"),"Pattern on the parent roll axis failed");
            run("save");
            std::vector<kernel::BodyResult> boundaries;
            const auto patterned=document::PartDocument::load(file,&boundaries);
            const auto* copy=patterned.find_container(pattern_id);
            check(copy&&copy->derived_copy.source_ids==std::vector<std::string>{tab_id}&&
                copy->derived_copy.reference.owner_id==feature.id&&!boundaries.empty()&&
                boundaries.back().calculation_errors.empty(),"Tab Pattern lost its inputs or material");
            std::cout<<"Sheet tab rim entry, native save, edit Cancel and circular Pattern passed"<<std::endl;
            run("close",{{"discard",true}});
            auto host=document::PartDocument::create_default();
            document::BodyHistoryGraph graph;
            const auto base=graph.create_body("Host");graph.activate(base);
            auto sk=sketcher::Sketch::create_default();
            static_cast<void>(sk.add_rectangle(-4,-6,0,6));
            auto stock=document::PartDocument::create_feature_container(sk.id);
            stock.feature.type=document::FeatureType::Modeling;
            stock.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
            stock.feature.sides[0].length=5.;stock.feature.symmetric=true;
            sk.owner_container_id=stock.id;
            host.history={stock};host.sketches={sk};
            graph.insert({document::PartHistoryKind::Feature,stock.id});host.set_body_history(graph);host.resolve_constructions();
            const auto input=directory/"block-host.prtz";host.save(input,kernel::OcctKernel{}.evaluate_history(host.kernel_operations()));
            check(window.open_document_path(QString::fromStdWString(input.wstring())),"Block host");flush();
            run("body.activate",{{"body",base}});
            window.findChild<QAction*>("applicationModeAction0")->trigger();flush();
            const auto hook=QString::fromStdWString(std::filesystem::absolute("config/lib/01-ZIMA-CAD/03-BLOCKS/Snap-A-2-Hook.prtz").wstring());
            check(QFileInfo::exists(hook),"Missing factory Hook");
            QTimer chooser;
            int attempts=0;
            QObject::connect(&chooser,&QTimer::timeout,&window,[&] {
                if(auto* choose=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                    if(++attempts>50){choose->reject();return;}
                    choose->selectFile(hook);
                    if(auto* edit=choose->findChild<QLineEdit*>("fileNameEdit"))edit->setText(hook);
                    QMetaObject::invokeMethod(choose,"accept",Qt::DirectConnection);
                }
            });
            auto* insert=window.findChild<QAction*>("insertPartBlockAction");
            check(insert&&insert->isEnabled(),"Missing Insert Block action");
            chooser.start(200);
            insert->trigger();chooser.stop();flush();
            check(editor()&&editor()->findChild<QCheckBox*>("blockLink"),"Missing Block placement");
            auto* table=editor()->findChild<QTableWidget*>("primitiveReferenceTable");
            check(table&&table->item(0,1),"Block placement reference entry missing");
            send(table->viewport(),table->visualItemRect(table->item(0,1)).center());
            select(row(stock.container_origin.id));
            auto definition=editor()->pending_value();
            check(document::placement_references_use_whole_origin(definition.placement.references),"Missing whole Origin entry");
            click(editor()->buttons()->button(QDialogButtonBox::Ok));
            check(!editor(),"Block OK failed");
            run("save");const auto attached=document::PartDocument::load(input);
            check(attached.find_container(definition.id)&&attached.find_container(definition.id)->block&&
                attached.find_container(definition.id)->placement.references==definition.placement.references,"Block placement roundtrip");
            window.show_tree_item_properties(row(definition.id));flush();
            check(editor()&&editor()->pending_value().placement.references==definition.placement.references,"Block edit");
            click(editor()->buttons()->button(QDialogButtonBox::Cancel));
            run("save");check(document::PartDocument::load(input).serialized()==attached.serialized(),"Block Cancel");
            std::cout<<"Block placement, whole Origin, native save and edit Cancel passed"<<std::endl;
            auto* mech=window.findChild<QToolButton*>("mechModeButton");check(mech,"Mechanics button");mech->click();flush();
            auto* centre=window.findChild<QAction*>("mechCentreHoleAction");
            check(centre&&centre->isEnabled(),"Missing centre hole command");
            centre->trigger();flush();check(editor(),"Missing centre hole editor");
            auto* preset=editor()->findChild<QComboBox*>("centreHolePreset");
            check(preset&&preset->count()==27,"Missing centre hole sizes");
            for(int index:{1,12,18}) {
                preset->setCurrentIndex(index);preset->activated(index);flush();
                const auto t=editor()->pending_value().thread;
                check(t.enabled==(index==18)&&t.chamfer_enabled&&t.chamfer_angle_degrees==(index==12?90.:60.),"Incorrect centre hole");
            }
            auto* depth=editor()->findChild<QDoubleSpinBox*>("threadBoreLength");
            check(depth&&preset->currentIndex()==18,"Incorrect active preset");
            depth->setValue(depth->value()+1);flush();
            check(preset->currentIndex()==0,"Editing depth retained a stale centre-hole size");
            click(editor()->buttons()->button(QDialogButtonBox::Cancel));
            std::cout<<"Opening presets passed"<<std::endl;
        }
        std::cout<<"Sheet Revolution GUI: creation, endpoint/midpoint buttons, repeated Sketch entry, native identity, Cancel, unchanged OK, Undo/Redo and reopen passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
void verify_bend_side_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",arguments}}.dump()));
        if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
    };
    auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
    const auto body=graph.create_body("Bend side attachment");part.set_body_history(graph);
    const auto file=directory/"bend-side-ui.prtz";part.save(file);
    check(window.open_document_path(QString::fromStdString(file.string())),"Side Bend fixture did not open");flush();
    run("body.activate",{{"body",body}});
    window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Missing side Bend View");
    const auto base=run("flat.create",{{"width_mm",166.303955078125},{"height_mm",105.4449462890625},{"thickness_mm",1.}}).at("container").get<std::string>();
    const auto find_edge=[&](const std::string& owner,double x,double z,bool side) {
        for(const auto& e:view->mesh().edges)if(e.reference.owner_id==owner&&kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&
                e.points.size()>1&&std::abs(e.points.front().x-x)<1e-7&&std::abs(e.points.back().x-x)<1e-7&&
                (side?std::abs(e.points.back().z-e.points.front().z)>40:
                    std::abs(e.points.front().z-z)<1e-7&&std::abs(e.points.back().z-z)<1e-7))return e;
        throw std::runtime_error("Missing current sheet boundary in side Bend fixture");
    };
    const auto base_edge=find_edge(base,166.303955078125,0,false);
    const auto first=run("bend.create",{{"edge_owner",base},{"edge_key",base_edge.reference.semantic_key},{"radius_mm",1.},{"angle_degrees",90.}}).at("container").get<std::string>();
    const auto end=find_edge(first,168.303955078125,2,false);
    const auto flat=run("flat.create",{{"edge_owner",first},{"edge_key",end.reference.semantic_key},{"height_mm",50.}}).at("container").get<std::string>();
    const auto side=find_edge(flat,167.303955078125,0,true);
    const auto joining=document::bend_sheet_references(side)[1];
    check(joining.owner_id==base,"Side Bend fixture lost the oldest joining-face owner");
    window.findChild<QAction*>("bendAction")->trigger();flush();
    const auto editor=[&]{return dynamic_cast<SketchPropertiesDialog*>(window.findChild<QDialog*>("bendPropertiesDialog"));};
    auto* dialog=editor();check(dialog,"Side Bend Properties did not open");
    dialog->findChild<QTableWidget*>("sketchReferenceTable")->cellClicked(0,1);
    view->set_selection_filter(viewer::SelectionFilter::Curves);view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
    const auto a=side.points.front(),b=side.points.back();const kernel::Vec3 middle{(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2};
    QPointF projected;double closest=std::numeric_limits<double>::infinity();
    for(int y=10;y<view->height()-10;y+=2)for(int x=10;x<view->width()-10;x+=2) {
        const auto ray=view->ray_at({double(x),double(y)});if(!ray)continue;
        const kernel::Vec3 d{middle.x-ray->first.x,middle.y-ray->first.y,middle.z-ray->first.z};const auto n=ray->second;
        const double t=(d.x*n.x+d.y*n.y+d.z*n.z)/(n.x*n.x+n.y*n.y+n.z*n.z);
        const double error=std::pow(d.x-t*n.x,2)+std::pow(d.y-t*n.y,2)+std::pow(d.z-t*n.z,2);
        if(error<closest){closest=error;projected={double(x),double(y)};}
    }
    std::optional<QPointF> hit;std::size_t offer{};
    for(int dy=-4;dy<=4&&!hit;++dy)for(int dx=-4;dx<=4&&!hit;++dx) {
        const auto pixel=projected+QPointF(dx,dy);const auto candidates=view->selection_candidates_at(pixel);
        for(std::size_t i=0;i<candidates.size();++i)if(candidates[i].kind==viewer::CandidateKind::Edge&&
                candidates[i].owner_id==side.reference.owner_id&&candidates[i].semantic_key==side.reference.semantic_key){hit=pixel;offer=i;break;}
    }
    check(hit.has_value(),"Side Bend edge was rejected by the ordinary picker");
    const auto mouse=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
        QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
    };
    mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
    for(std::size_t i=0;i<offer;++i){mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);}
    mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
    view->set_selection_filter(viewer::SelectionFilter::All);flush();
    check(dialog->pending_value().second.references.size()==3&&dialog->pending_value().second.references[1].owner_id==base,
        "Side Bend mouse selection lost its joining face");
    check(dialog->findChild<QWidget*>("bendWidthControls")->isHidden(),
        "Sheet-edge Bend must derive width from the edge rather than show general width controls");
    const auto check_end_offsets=[&] {
        // Compare the actual projected arrow tips (including transient overlays)
        // with the end sketch's outside-arc placement before envelope layout.
        viewer::ViewerCandidate c;c.kind=viewer::CandidateKind::Dimension;
        int count=0;
        for(c.geometry_index=0;;++c.geometry_index) {
            const auto source=view->dimension_source(c);
            if(!source)break;
            if(!source->reference.semantic_key.ends_with(":difference:first")&&
               !source->reference.semantic_key.ends_with(":difference:last"))continue;
            c.owner_id=source->reference.owner_id;c.semantic_key=source->reference.semantic_key;
            c.instance_path=source->reference.instance_path;
            const auto tip=view->dimension_handle_position(c,1);
            check(tip&&std::abs(source->value)<1.e-8,"Missing zero end offset in Bend preview");
            const auto ray=view->ray_at(*tip);
            check(ray.has_value(),"Missing ray through Bend end offset");
            const auto delta=kernel::dimension_sub(source->line_first,ray->first);
            const auto miss=kernel::dimension_cross(delta,kernel::dimension_unit(ray->second));
            const double tolerance=view->world_length_for_pixels_at(source->line_first,.5);
            check(kernel::dimension_dot(miss,miss)<tolerance*tolerance,
                "Bend zero offset was moved away from its outside-arc position");
            ++count;
        }
        check(count==2,"Expected both Bend end offsets in preview");
    };
    check_end_offsets();
    dialog->findChild<QPushButton*>("bendOtherEndpoint")->click();flush();
    dialog->findChild<QPushButton*>("bendMidpoint")->click();flush();
    check(document::sheet_attachment_at_midpoint(dialog->pending_value().second.references),"Side Bend midpoint did not activate");
    check_end_offsets();
    check(window.grab().save(QString::fromStdString((directory/"bend-midpoint-preview.png").string())),"Bend midpoint screenshot failed");
    dialog->findChild<QPushButton*>("bendMidpoint")->click();flush();
    check(document::sheet_attachment_at_midpoint(dialog->pending_value().second.references),"Repeated click cleared midpoint");
    dialog->findChild<QPushButton*>("bendFirstEndpoint")->click();flush();
    check(!dialog->findChild<QPushButton*>("bendManualPlacement")&&dialog->findChild<QPushButton*>("bendFirstEndpoint")->isChecked(),
        "Bend attachment selector did not retain the first endpoint");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Valid side Bend OK failed");run("save");
    std::vector<kernel::BodyResult> cache;auto saved=document::PartDocument::load(file,&cache);
    check(saved.history.size()==4&&!cache.empty()&&cache.back().calculation_errors.empty(),"Side Bend GUI did not save valid native material");
    const auto feature=saved.history.back().id;
    check(window.grab().save(QString::fromStdString((directory/"bend-side-success.png").string())),"Side Bend screenshot failed");

    // A geometrically unresolved stored definition is still editable. Exercise
    // real Properties/OK/Cancel with the workspace's shared confirmation guard.
    saved.find_container(feature)->placement.references.front().flip=true;
    const auto broken=directory/"bend-side-unresolved-ui.prtz";saved.save(broken,cache);
    run("close",{{"discard",true}});
    check(window.open_document_path(QString::fromStdString(broken.string())),"Unresolved Bend fixture did not open");flush();
    run("body.activate",{{"body",body}});
    const auto open_properties=[&] {
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature&&
                (*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
        check(row,"Unresolved Bend Tree entry missing");window.show_tree_item_properties(row);flush();check(editor(),"Unresolved Bend Properties missing");
    };
    for(bool cancel:{true,false}) {
        open_properties();dialog=editor();dialog->findChild<QDoubleSpinBox*>("bendAngle")->setValue(75);flush();
        const auto revision=run("documents");dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(editor()&&run("documents")==revision,"First failed Bend OK changed history or closed Properties");
        auto* notice=editor()->findChild<QLabel*>("propertiesSubmitError");
        check(notice&&notice->isVisible()&&!notice->text().isEmpty(),"Failed Bend did not offer unresolved confirmation");
        const auto count=kernel::body_calculation_count.load();
        editor()->buttons()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();flush();
        check(!editor()&&kernel::body_calculation_count.load()==count,"Second Bend OK/Cancel repeated material calculation");
        if(cancel)check(run("documents")==revision,"Failed Bend Cancel changed history");
    }
    run("save");saved=document::PartDocument::load(broken,&cache);
    check(saved.find_container(feature)->bend.angle_degrees==75&&cache.back().calculation_errors.contains(feature),"Second Bend OK lost unresolved definition");
    run("undo");run("redo");
    open_properties();dialog=editor();
    check(dialog->set_reference(0,{side.reference.instance_path,side.reference.owner_id,side.reference.semantic_key},"Side edge"),"Bend reference repair was rejected");flush();
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Repaired Bend OK failed");run("save");
    saved=document::PartDocument::load(broken,&cache);check(cache.back().calculation_errors.empty(),"Repaired Bend kept an obsolete error");
    std::cout<<"Side Bend mouse attachment, endpoints/midpoint, first/second OK, Cancel, save, Undo/Redo and reference repair passed\n";
}
}
