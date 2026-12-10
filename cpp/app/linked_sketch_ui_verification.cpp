#include "assembly_workspace_window.hpp"
#include "primitive_properties_dialog.hpp"
#include "profile_detach_dialog.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QAction>
#include <QDialogButtonBox>
#include <QFile>
#include <QEventLoop>
#include <QLineEdit>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
int verify_linked_owned_sketch_ui(QApplication&,const std::filesystem::path&);
int verify_linked_sketch_ui(QApplication& application,const std::filesystem::path& directory) {
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_LINKED_OWNED_ONLY"))return verify_linked_owned_sketch_ui(application,directory);
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* target,QPointF p,Qt::MouseButton button=Qt::LeftButton) {
        QMouseEvent down(QEvent::MouseButtonPress,p,QPointF(target->mapToGlobal(p.toPoint())),button,button,Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease,p,QPointF(target->mapToGlobal(p.toPoint())),button,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(target,&down);QApplication::sendEvent(target,&up);flush();
    };
    try {for(bool assembly_target:{false,true})for(bool nested:{false,true}) {
        QTemporaryDir temporary(QString::fromStdString((directory/"linked-sketch-XXXXXX").string()));
        check(temporary.isValid(),"Cannot create linked Sketch fixture");const auto folder=std::filesystem::path(temporary.path().toStdString());
        if(const auto templates=qEnvironmentVariable("ZIMA_VERIFY_START_TEMPLATE_DIRECTORY");!templates.isEmpty()) {
            QSettings settings(temporary.filePath("config.ini"),QSettings::IniFormat);
            settings.setValue("Paths/Templates",templates);settings.sync();
        }
        auto source=document::PartDocument::create_default();source.name="Source profile";
        auto sketch=sketcher::Sketch::create_default();sketch.name="Circular profile";
        const auto circle_id=sketch.add_circle(9,-7,4);
        auto radius=sketch.create_circle_radius_dimension(circle_id);radius.driving=true;radius.locked=false;sketch.apply_dimension(radius);
        auto feature=document::PartDocument::create_feature_container(sketch.id);feature.feature.type=document::FeatureType::Sketch;
        sketch.owner_container_id=feature.id;feature.placement.x=20;feature.placement.rotation_z=17;
        source.history={feature};source.sketches={sketch};document::BodyHistoryGraph source_graph;
        static_cast<void>(source_graph.create_body("Source Body"));source_graph.insert({document::PartHistoryKind::Feature,feature.id});
        source.set_body_history(source_graph);source.resolve_constructions();const auto source_file=folder/"source.prtz";
        kernel::OcctKernel fixture_kernel;const auto source_calculated=workspace::calculate_part_with_resolved_references(fixture_kernel,source);
        source.save(source_file,source_calculated);
        auto target=document::PartDocument::create_default();target.name="Target";
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Target Body");target.set_body_history(graph);
        const auto target_file=folder/"target.prtz";target.save(target_file);
        const auto bytes=[&](const auto& file){QFile f(QString::fromStdString(file.string()));check(f.open(QIODevice::ReadOnly),"Cannot read fixture");return f.readAll();};
        const auto source_bytes=bytes(source_file);
        AssemblyWorkspaceWindow window(temporary.path(),temporary.path());window.resize(1280,950);window.show();flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            const auto response=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump()));
            if(!response.ok)throw std::runtime_error(std::string(command)+": "+response.message);flush();return response.data;
        };
        check(window.open_document_path(QString::fromStdString(source_file.string())),"Cannot open source");
        check(window.open_document_path(QString::fromStdString(target_file.string())),"Cannot open target");
        run("new",{{"type","assembly"},{"name","profile-context"}});
        const auto source_occurrence=run("component.insert",{{"source",source.document_id}}).at("occurrence").get<std::string>();
        const auto target_occurrence=run("component.insert",{{"source",target.document_id}}).at("occurrence").get<std::string>();
        auto source_path=assembly::InstancePath{}.child(source_occurrence),target_path=assembly::InstancePath{}.child(target_occurrence);
        run("component.set",{{"instance_path",source_path.encoded()},{"placement",{{"x_mm",30},{"rotation_z_deg",23}}}});run("save");
        auto edit_path=assembly_target?assembly::InstancePath{}:target_path;
        const auto edit_file=assembly_target?folder/"profile-context.asmz":target_file;
        const auto read_target=[&] {return assembly_target?assembly::AssemblyDocument::load(edit_file,{},false).feature_document():document::PartDocument::load(edit_file);};
        if(nested) {
            const auto context=assembly::AssemblyDocument::load(folder/"profile-context.asmz",{},false);
            run("new",{{"type","assembly"},{"name","profile-root"}});
            const auto first=run("component.insert",{{"source",context.document_id}}).at("occurrence").get<std::string>();
            const auto second=run("component.insert",{{"source",context.document_id}}).at("occurrence").get<std::string>();
            run("component.set",{{"instance_path",assembly::InstancePath{}.child(second).encoded()},{"placement",{{"x_mm",120}}}});run("save");
            source_path=assembly::InstancePath{}.child(first).child(source_occurrence);
            target_path=assembly::InstancePath{}.child(second).child(target_occurrence);
            edit_path=assembly_target?assembly::InstancePath{}.child(second):target_path;
        }
        const auto displayed_document=assembly::AssemblyDocument::load(
            folder/(nested?"profile-root.asmz":"profile-context.asmz"),{},false).document_id;
        if(!edit_path.occurrence_ids.empty())check(window.activate_occurrence_for_test(edit_path.encoded()),"Cannot activate target occurrence");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* body_item{};
        if(!assembly_target)for(QTreeWidgetItemIterator it(tree);*it&&!body_item;++it)
            if((*it)->data(0,Qt::UserRole+3).toString()=="part-body"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==body)body_item=*it;
        if(!assembly_target) {check(body_item,"Target Body missing");for(auto* p=body_item->parent();p;p=p->parent())tree->expandItem(p);tree->scrollToItem(body_item);
        bool activated=false;QTimer::singleShot(0,&window,[&] {
            auto* menu=window.findChild<QMenu*>("partActivationMenu");if(!menu)return;
            auto* action=menu->findChild<QAction*>("activateBodyAction");if(!action||!action->isEnabled()){menu->close();return;}
            activated=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
        });tree->customContextMenuRequested(tree->visualItemRect(body_item).center());flush();check(activated,"Cannot activate target Body");}
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"View missing");
        const auto dialog=[&]()->PrimitivePropertiesDialog* {
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<PrimitivePropertiesDialog*>(candidate);p&&p->isVisible())return p;
            return nullptr;
        };
        const auto create=[&] {
            auto* action=window.findChild<QAction*>("featureShortcut3Action");check(action&&action->isEnabled(),"Sketch command unavailable");action->trigger();flush();
            auto* pending=dialog();check(pending,"Sketch Properties missing");
            auto* plane=pending->findChild<QToolButton*>("featureProfilePlaneChoiceXZ");check(plane,"Target plane preset missing");click(plane,plane->rect().center());return pending;
        };
        const auto pick=[&] {
            auto* field=dialog()->findChild<QTableWidget*>("featureProfilePlaneView");check(field&&field->columnCount()==4,"Shared Sketch input missing");
            click(field->viewport(),field->visualItemRect(field->item(0,2)).center());view->fit_all();flush();
            const auto wanted=[&](const auto& c){return c.instance_path==source_path.encoded()&&(c.owner_id==sketch.id||c.owner_id==feature.id);};
            std::optional<QPointF> pixel;
            for(int y=8;y<view->height()-8&&!pixel;y+=4)for(int x=8;x<view->width()-8&&!pixel;x+=4)
                if(std::ranges::any_of(view->selection_candidates_at(QPointF(x,y)),wanted))pixel=QPointF(x,y);
            check(pixel.has_value(),"Source Sketch not offered in View");
            QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
            for(int cycle=0;cycle<32&&(!view->offered_candidate()||!wanted(*view->offered_candidate()));++cycle)click(view,*pixel,Qt::RightButton);
            check(view->offered_candidate()&&wanted(*view->offered_candidate()),"Sketch cycle lost source occurrence");click(view,*pixel);
            const auto value=dialog()->pending_value();check(value.feature.linked_sketch.has_value(),"Click did not retain the Sketch link");
            check(value.feature.linked_sketch->source_instance_path==source_path.encoded()&&
                value.feature.linked_sketch->dependent_instance_path==edit_path.encoded(),"Link lost occurrence context");
            check(dialog()->profile_plane_selection()->first==sketcher::SketchPlane::XZ,"Selecting source changed target plane");
        };
        const auto before=run("documents");const auto calculations=kernel::body_calculation_count.load();
        auto* pending=create();pick();pending->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run("documents")==before&&kernel::body_calculation_count.load()==calculations,"Source selection/Cancel changed history or calculated material");
        pending=create();pick();
        auto* input=pending->findChild<QTableWidget*>("featureProfilePlaneView");
        auto* eye=input->cellWidget(0,3)->findChild<QToolButton*>();check(eye&&eye->isEnabled(),"Linked Sketch inspection is unavailable");
        const auto inspected=pending->pending_value();click(eye,eye->rect().center());click(eye,eye->rect().center());
        check(pending->pending_value()==inspected&&kernel::body_calculation_count.load()==calculations,"Inspection changed the definition or calculated material");
        auto* clear=input->cellWidget(0,1)->findChild<QPushButton*>();check(clear,"Linked Sketch removal is unavailable");
        click(clear,clear->rect().center());check(!pending->pending_value().feature.linked_sketch,"Clear did not remove the assignment");
        pick();
        for(const auto* name:{"featureProfilePlaneChoiceYZ","featureProfilePlaneChoiceXZ"}) {
            auto* plane=pending->findChild<QToolButton*>(name);check(plane,"Profile plane preset disappeared");click(plane,plane->rect().center());
        }
        check(pending->set_inline_parameter_value("profile_offset",6.),"Linked Sketch plane offset cannot be edited");flush();
        const auto retained=pending->pending_value();
        pending->findChild<QPushButton*>("featureSketchButton")->click();flush();
        auto* confirmation=dynamic_cast<ProfileDetachDialog*>(window.findChild<QDialog*>("profileDetachDialog"));check(confirmation,"Detach confirmation missing");
        confirmation->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(dialog()&&dialog()->pending_value().feature==retained.feature&&!window.active_sketch_for_test(),"Cancelled detachment changed the link");
        pending->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Linked Sketch OK failed");run("save");
        const auto saved=read_target();const auto* saved_feature=saved.find_container(retained.id);
        check(saved_feature&&saved_feature->feature.linked_sketch==retained.feature.linked_sketch,"Saved linked Sketch lost its source");
        const auto profile=std::ranges::find(saved.sketches,retained.feature.sketch_id,&sketcher::Sketch::id);
        check(profile!=saved.sketches.end()&&profile->circles==sketch.circles&&profile->points==sketch.points&&profile->plane==sketcher::SketchPlane::XZ,"Native profile was projected instead of mapped in local coordinates");
        check(profile->plane_offset==6.&&std::hypot(profile->resolved_origin.x,profile->resolved_origin.y-6.,profile->resolved_origin.z)<1e-8,
            "Linked profile did not follow its target work plane and offset");
        run("undo");run("save");check(!read_target().find_container(retained.id),"Linked Sketch did not undo atomically");
        run("redo");run("save");
        QTreeWidgetItem* feature_item{};for(QTreeWidgetItemIterator it(tree);*it&&!feature_item;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==retained.id)feature_item=*it;
        check(feature_item,"Saved linked Sketch missing from Tree");window.show_tree_item_properties(feature_item);flush();pending=dialog();check(pending,"Linked Sketch cannot reopen Properties");
        const auto unchanged_documents=run("documents"),unchanged_definition=read_target().serialized();
        const auto unchanged_calculations=kernel::body_calculation_count.load();
        pending->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!dialog()&&run("documents")==unchanged_documents&&kernel::body_calculation_count.load()==unchanged_calculations,
            "Unchanged linked Sketch OK changed history or calculated material");
        run("save");check(read_target().serialized()==unchanged_definition,"Unchanged linked Sketch OK rewrote its definition");
        feature_item=nullptr;for(QTreeWidgetItemIterator it(tree);*it&&!feature_item;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==retained.id)feature_item=*it;
        check(feature_item,"Unchanged linked Sketch disappeared");window.show_tree_item_properties(feature_item);flush();pending=dialog();check(pending,"Linked Sketch Properties did not reopen");
        pending->findChild<QPushButton*>("featureSketchButton")->click();flush();
        confirmation=dynamic_cast<ProfileDetachDialog*>(window.findChild<QDialog*>("profileDetachDialog"));check(confirmation,"Edit detachment confirmation missing");
        confirmation->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.active_sketch_for_test()&&window.active_sketch_for_test()->circles==sketch.circles,"Independent profile did not enter Sketcher");
        QEventLoop settle;QTimer::singleShot(1000,&settle,&QEventLoop::quit);settle.exec();flush();
        std::vector<kernel::Vec3> fit;
        for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==retained.feature.sketch_id)
            fit.insert(fit.end(),edge.points.begin(),edge.points.end());
        check(!fit.empty(),"Independent profile has no View strokes");view->fit_points(fit);flush();
        const auto mouse=[&](QEvent::Type type,QPointF point,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,point,QPointF(view->mapToGlobal(point.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
        };
        for(double value:{4.5,5.,4.}) {
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=retained.feature.sketch_id;candidate.semantic_key="dimension:"+radius.id;
            const auto shown=std::ranges::find_if(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==candidate.owner_id&&d.reference.semantic_key==candidate.semantic_key;});
            check(shown!=view->mesh().dimensions.end(),"Transferred dimension is not displayed");candidate.geometry_index=std::size_t(shown-view->mesh().dimensions.begin());
            view->confirm_reference(candidate.owner_id,candidate.semantic_key,{},viewer::CandidateKind::Dimension);flush();
            const auto label=view->candidate_dimension_label_position(candidate);check(label.has_value(),"Transferred dimension has no label");
            mouse(QEvent::MouseButtonDblClick,*label,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,*label,Qt::LeftButton,Qt::NoButton);
            auto* editor=window.findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor&&editor->isVisible(),"Transferred radius did not open its value editor");
            editor->setText(QString::number(value));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
            const auto* active=window.active_sketch_for_test();check(active&&std::abs(active->circles.front().radius-value)<1e-8,"Transferred circle radius did not follow its dimension");
            check(std::abs(std::ranges::find(active->dimensions,radius.id,&sketcher::SketchDimension::id)->value-value)<1e-8,"Transferred dimension identity or value changed");
        }
        const auto center=sketch.circles.front().center_point_id;
        for(unsigned repeat=0;repeat<3;++repeat) {
            view->clear_selection();flush();std::optional<QPointF> hit;
            for(int y=8;y<view->height()-8&&!hit;y+=3)for(int x=8;x<view->width()-8&&!hit;x+=3) {
                const auto candidates=view->selection_candidates_at(QPointF(x,y));
                if(!candidates.empty()&&candidates.front().owner_id==retained.feature.sketch_id&&candidates.front().semantic_key=="point:"+center)hit=QPointF(x,y);
            }
            check(hit.has_value(),"Transferred centre is not pickable for dragging");const auto before_point=*window.active_sketch_for_test()->find_point(center);
            mouse(QEvent::MouseMove,*hit,Qt::NoButton,Qt::NoButton);mouse(QEvent::MouseButtonPress,*hit,Qt::LeftButton,Qt::LeftButton);
            const auto to=*hit+QPointF(18,-12);mouse(QEvent::MouseMove,to,Qt::NoButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton);
            const auto moved=*window.active_sketch_for_test()->find_point(center);
            check(std::hypot(moved.x-before_point.x,moved.y-before_point.y)>1e-5,"Transferred free centre did not move");
            check(std::abs(window.active_sketch_for_test()->circles.front().radius-4.)<1e-8,"Centre drag changed the dimensioned radius");
            window.findChild<QAction*>("undoAction")->trigger();flush();const auto restored=*window.active_sketch_for_test()->find_point(center);
            check(std::hypot(restored.x-before_point.x,restored.y-before_point.y)<1e-8,"Transferred point drag Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();const auto redone=*window.active_sketch_for_test()->find_point(center);
            check(std::hypot(redone.x-moved.x,redone.y-moved.y)<1e-8,"Transferred point drag Redo failed");
        }
        auto* finish=window.findChild<QAction*>("finishSketchAction");check(finish&&finish->isEnabled(),"Sketch exit unavailable");finish->trigger();flush();
        check(dialog()&&!dialog()->pending_value().feature.linked_sketch,"Independent profile retained source binding");
        dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();run("save");
        check(read_target().find_container(retained.id)->feature.linked_sketch.has_value(),"Owner Cancel did not restore the linked definition");
        check(bytes(source_file)==source_bytes,"Linked input or independent editing wrote the source Part");
        const auto verify_unsaved_source=[&](double value) {
            const auto before_navigation=kernel::body_calculation_count.load();
            run("activate",{{"document",displayed_document}});
            if(!edit_path.occurrence_ids.empty())
                check(window.activate_occurrence_for_test(edit_path.encoded()),"Cannot reactivate linked target");
            flush();
            check(kernel::body_calculation_count.load()==before_navigation,"Tab/context activation regenerated linked geometry");
            run("regenerate");
            const auto current=run("sketch.entity.get",{{"document",saved.document_id},
                {"sketch",retained.feature.sketch_id},{"entity",circle_id}}).at("entity");
            check(std::abs(current.at("radius").get<double>()-value)<1e-8,
                "Linked profile did not follow the authoritative unsaved source");
            check(current.at("center")==profile->circles.front().center_point_id,
                "Unsaved source update changed transferred point identity");
            check(bytes(source_file)==source_bytes,"Linked regeneration saved its unsaved source implicitly");
        };
        for(double value:{5.5,3.75}) {
            run("activate",{{"document",source.document_id}});
            run("sketch.dimension.set",{{"sketch",sketch.id},{"dimension",radius.id},{"value",value}});
            verify_unsaved_source(value);
        }
        run("activate",{{"document",source.document_id}});run("undo");verify_unsaved_source(5.5);
        run("activate",{{"document",source.document_id}});run("redo");verify_unsaved_source(3.75);
    }
    std::cout<<"Linked Sketch GUI: Part/Assembly flat/nested View picking, XY to XZ, Cancel, native OK, Undo/Redo, detach confirmation, repeated dimensions/dragging, unchanged OK, unsaved-source updates and source immutability passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Linked Sketch GUI: "<<error.what()<<'\n';return 1;}
}
}
