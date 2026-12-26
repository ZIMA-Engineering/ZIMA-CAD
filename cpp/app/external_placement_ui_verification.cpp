#include "assembly_workspace_window.hpp"
#include "primitive_properties_dialog.hpp"
#include "general_surface_dialog.hpp"
#include "external_placement_entry.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QAction>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
// Reject new cross-Part placement entry and retain editing of existing native bindings.
int verify_external_placement_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok){std::cerr<<"External placement check failed: "<<message<<std::endl;throw std::runtime_error(message);}};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto activate_body=[&](app::AssemblyWorkspaceWindow& window,const std::string& id) {
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* item{};
        for(QTreeWidgetItemIterator it(tree);*it&&!item;++it)
            if((*it)->data(0,Qt::UserRole+3).toString()=="part-body"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==id)item=*it;
        if(!item)return false;
        for(auto* parent=item->parent();parent;parent=parent->parent())tree->expandItem(parent);
        tree->scrollToItem(item);bool invoked=false;
        QTimer::singleShot(0,&window,[&] {
            auto* menu=window.findChild<QMenu*>("partActivationMenu");if(!menu)return;
            auto* action=menu->findChild<QAction*>("activateBodyAction");
            if(!action||!action->isEnabled()){menu->close();return;}
            invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
        });
        tree->customContextMenuRequested(tree->visualItemRect(item).center());flush();return invoked;
    };
    const auto click=[&](QWidget* target,QPointF pixel,Qt::MouseButton button=Qt::LeftButton) {
        QMouseEvent press(QEvent::MouseButtonPress,pixel,QPointF(target->mapToGlobal(pixel.toPoint())),button,button,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,pixel,QPointF(target->mapToGlobal(pixel.toPoint())),button,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(target,&press);QApplication::sendEvent(target,&release);flush();
    };
    try {
        for(bool nested:{false,true}) {
            QTemporaryDir temporary(QString::fromStdString((directory/"external-placement-XXXXXX").string()));
            check(temporary.isValid(),"Cannot create external placement fixture");
            const auto folder=std::filesystem::path(temporary.path().toStdString());
            auto source=document::PartDocument::create_default();source.name="Source";
            auto anchor=document::PartDocument::create_construction(document::ConstructionKind::Point);anchor.origin={40,20,10};
            source.constructions={anchor};document::BodyHistoryGraph source_graph;static_cast<void>(source_graph.create_body("Source Body"));
            source_graph.insert({document::PartHistoryKind::Construction,anchor.id});source.set_body_history(source_graph);source.resolve_constructions();
            const auto source_file=folder/"source.prtz";source.save(source_file);
            auto dependent=document::PartDocument::create_default();dependent.name="Dependent";
            document::BodyHistoryGraph graph;const auto body=graph.create_body("Dependent Body");
            auto definition=*graph.find(body);definition.scope.placement.x=5;definition.scope.placement.y=6;definition.scope.placement.z=7;
            graph.update_body(definition);dependent.set_body_history(graph);
            const auto dependent_file=folder/"dependent.prtz";dependent.save(dependent_file);
            const auto read_bytes=[&](const auto& file){QFile stream(QString::fromStdString(file.string()));check(stream.open(QIODevice::ReadOnly),"Cannot inspect source bytes");return stream.readAll();};
            const auto original_source=read_bytes(source_file);
            app::AssemblyWorkspaceWindow window(temporary.path(),temporary.path());window.resize(1280,950);window.show();flush();
            app::AssemblyWorkspaceWindow* current_window=&window;
            const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
                const auto result=current_window->execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump()));
                if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);flush();return result.data;
            };
            check(window.open_document_path(QString::fromStdString(source_file.string())),"Cannot open reference source");
            check(window.open_document_path(QString::fromStdString(dependent_file.string())),"Cannot open reference dependent");flush();
            run("new",{{"type","assembly"},{"name","placement-context"}});
            const auto source_occurrence=run("component.insert",{{"source",source.document_id}}).at("occurrence").get<std::string>();
            const auto dependent_occurrence=run("component.insert",{{"source",dependent.document_id}}).at("occurrence").get<std::string>();
            auto source_path=assembly::InstancePath{}.child(source_occurrence);
            auto dependent_path=assembly::InstancePath{}.child(dependent_occurrence);
            run("component.set",{{"instance_path",source_path.encoded()},{"placement",{{"x_mm",30}}}});
            run("component.set",{{"instance_path",dependent_path.encoded()},{"placement",{{"x_mm",100},{"rotation_z_deg",90}}}});
            run("save");
            if(nested) {
                const auto context=assembly::AssemblyDocument::load(folder/"placement-context.asmz",{},false);
                run("new",{{"type","assembly"},{"name","placement-root"}});
                const auto first=run("component.insert",{{"source",context.document_id}}).at("occurrence").get<std::string>();
                const auto second=run("component.insert",{{"source",context.document_id}}).at("occurrence").get<std::string>();
                run("component.set",{{"instance_path",assembly::InstancePath{}.child(second).encoded()},{"placement",{{"x_mm",400}}}});run("save");
                source_path=assembly::InstancePath{}.child(first).child(source_occurrence);
                dependent_path=assembly::InstancePath{}.child(second).child(dependent_occurrence);
            }
            check(window.activate_occurrence_for_test(dependent_path.encoded()),"Cannot activate dependent occurrence");flush();
            check(activate_body(window,body),"Cannot activate dependent Body");flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"External placement View missing");
            const auto dialog=[&]() -> app::PrimitivePropertiesDialog* {
                for(auto* candidate:current_window->findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(candidate);p&&p->isVisible())return p;
                return nullptr;
            };
            const auto create=[&] {
                auto* action=window.findChild<QAction*>("featureShortcut0Action");check(action&&action->isEnabled(),"Active Part Point unavailable");action->trigger();flush();
                check(dialog(),"External Point Properties missing");return dialog();
            };
            const auto seed_existing_binding=[&](bool rotate=true) {
                // Fixture injection represents a previously persisted binding. New
                // View/Tree entry is tested separately and must reject this support.
                auto* editor=dialog();check(editor,"Existing binding fixture editor missing");
                auto reference=external_placement_pick(window.workspace_,editor,view->base_mesh_revision(),
                    {source_path.encoded(),anchor.container_origin.id,"point"});
                check(reference.has_value(),"Cannot prepare existing external binding fixture");
                auto geometry=external_placement_local_geometry(
                    window.workspace_.open_part(dependent.document_id)->session.document(),body,*reference,
                    external_placement_entry_frame(editor));
                document::history_reference_detail::append(window.primitive_reference_geometry_,geometry);
                window.primitive_reference_geometry_index_.reset();++window.primitive_reference_geometry_generation_;
                check(editor->set_reference(0,*reference,"Existing source"),"Existing binding fixture rejected");flush();
                if(rotate)check(dialog()->set_inline_parameter_value("placement:rotation_x",13)&&
                    dialog()->set_inline_parameter_value("placement:rotation_y",21)&&
                    dialog()->set_inline_parameter_value("placement:rotation_z",-17),"Point orientation is not editable");flush();
            };
            const auto position=[&](const document::Placement& p) {
                check(std::hypot(p.x-15.,p.y-(nested?424.:24.),p.z-3.)<1e-8,"External placement used the wrong Part/Body frame");
                check(std::hypot(p.rotation_x-13,p.rotation_y-21,p.rotation_z+17)<1e-8,"External placement changed the authored orientation");
            };
            const auto calculations=kernel::body_calculation_count.load();const auto before=run("documents");
            auto* pending=create();
            view->set_selection_filter(viewer::SelectionFilter::Points);view->fit_all();flush();
            const auto wanted=[&](const auto& c){return c.instance_path==source_path.encoded()&&
                c.owner_id==anchor.container_origin.id&&c.semantic_key=="point";};
            // Locate a raw source marker for the fixture, then restore the real
            // command filter separately for every tested entry field.
            view->set_candidate_filter({});
            std::optional<QPointF> source_pixel;
            for(int y=8;y<view->height()-8&&!source_pixel;y+=4)
                for(int x=8;x<view->width()-8&&!source_pixel;x+=4)
                    if(std::ranges::any_of(view->selection_candidates_at(QPointF(x,y)),wanted))source_pixel=QPointF(x,y);
            check(source_pixel.has_value(),"Cannot locate visible foreign source point");
            viewer::ViewerCandidate foreign;foreign.kind=viewer::CandidateKind::Vertex;
            foreign.geometry=viewer::CandidateGeometry::OriginalReference;
            foreign.owner_id=anchor.container_origin.id;foreign.semantic_key="point";foreign.instance_path=source_path.encoded();
            for(std::size_t row=0;row<5;++row) {
                window.start_primitive_reference_selection(row,false);flush();
                const auto before_entry=pending->pending_value().placement;
                check(std::ranges::none_of(view->selection_candidates_at(*source_pixel),wanted),
                    "Passive Part support is offered for placement");
                click(view,*source_pixel);window.accept_primitive_reference(foreign,false);flush();
                check(pending->pending_value().placement==before_entry,"Foreign placement confirmation changed a row");
            }
            window.start_primitive_reference_selection(0,false);seed_existing_binding();auto value=pending->pending_value();
            check(value.placement.references.size()==1&&value.placement.references.front().external_source.has_value(),"Existing binding fixture lost its durable source");
            check(value.placement.references.front().external_source->source_instance_path==source_path.encoded(),"Wrong source occurrence persisted");position(value.placement);
            pending->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run("documents")==before,"External placement Cancel changed the documents");
            check(kernel::body_calculation_count.load()==calculations,"External reference entry or Cancel evaluated history");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EXTERNAL_PROFILE_RETURN_ONLY")) {
                auto* extrusion=window.findChild<QAction*>("extrusionAction");
                check(extrusion&&extrusion->isEnabled(),"Active Part Extrusion unavailable");
                extrusion->trigger();flush();pending=dialog();check(pending,"Extrusion Properties missing");
                seed_existing_binding(false);const auto chosen=pending->pending_value();
                check(chosen.placement.references.size()==1&&chosen.placement.references.front().external_source,
                    "Extrusion fixture lost its existing external identity");
                const auto chosen_binding=chosen.placement.references.front();
                check(chosen_binding.owner_id==anchor.container_origin.id&&
                    chosen_binding.semantic_key=="point"&&
                    chosen_binding.external_source->source_instance_path==source_path.encoded(),
                    "Extrusion fixture changed the injected native source identity");
                for(int trial=0;trial<3;++trial) {
                    auto* open=pending->findChild<QPushButton*>("featureSketchButton");check(open&&open->isEnabled(),"Owned Sketch unavailable");
                    open->click();flush();check(window.active_sketch_for_test(),"Sketch entry failed");
                    if(!trial) {
                        auto* circle=window.findChild<QAction*>("sketchCircleAction");check(circle&&circle->isEnabled(),"Circle tool unavailable");circle->trigger();flush();
                        click(view,QPointF(view->rect().center())+QPointF(30,20));
                        click(view,QPointF(view->rect().center())+QPointF(70,20));
                        check(!window.active_sketch_for_test()->circles.empty(),"Circle was not authored");
                    }
                    auto* finish=window.findChild<QAction*>(trial==2?"cancelSketchAction":"finishSketchAction");
                    check(finish&&finish->isEnabled(),"Sketch return unavailable");
                    QElapsedTimer returning;returning.start();finish->trigger();flush();view->grabFramebuffer();
                    std::cout<<"Active Part in Assembly Sketch return nested="<<nested<<" trial="<<trial<<" ms="<<returning.nsecsElapsed()/1e6<<std::endl;
                    pending=dialog();check(pending&&!window.active_sketch_for_test(),"Sketch did not return to Extrusion");
                    const auto returned=pending->pending_value();
                    check(returned.placement.references==chosen.placement.references,
                        "Sketch round trip changed the saved reference identity or side");
                    check(std::hypot(returned.placement.x-chosen.placement.x,returned.placement.y-chosen.placement.y,
                        returned.placement.z-chosen.placement.z)<1e-8,"Sketch round trip moved its last valid frame");
                    check(pending->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),
                        "Sketch return lost the geometry of the unchanged persisted reference");
                    check(kernel::body_calculation_count.load()==calculations,"Sketch return calculated material geometry");
                    check(run("documents")==before,"Sketch return changed the source document");
                }
                const auto completed=pending->pending_value();
                pending->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!dialog(),"Referenced profile OK failed");run("save");
                auto saved=document::PartDocument::load(dependent_file);
                check(saved.find_container(completed.id)&&saved.find_container(completed.id)->placement.references==chosen.placement.references,
                    "Profile save/reopen changed the confirmed reference identity");
                const auto committed_calculations=kernel::body_calculation_count.load();
                run("undo");run("save");
                check(!document::PartDocument::load(dependent_file).find_container(completed.id),"Referenced profile did not Undo");
                run("redo");run("save");saved=document::PartDocument::load(dependent_file);
                check(saved.find_container(completed.id)&&saved.find_container(completed.id)->placement.references==chosen.placement.references,
                    "Profile Redo changed its exact binding");
                auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* item{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==completed.id&&
                        (*it)->data(0,Qt::UserRole+3)=="part-container"&&
                        (*it)->data(0,Qt::UserRole+1).toString().toStdString()==dependent_path.encoded())item=*it;
                check(item,"Committed profile is absent from Tree");window.show_tree_item_properties(item);flush();pending=dialog();
                check(pending,"Reopened profile Properties missing");
                check(pending->pending_value().placement.references==chosen.placement.references,"Reopened profile changed its reference identity");
                check(pending->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Reopened profile lost its exact source geometry");
                pending->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                check(kernel::body_calculation_count.load()==committed_calculations,"Profile reopen/Cancel or Undo/Redo calculated material");
                check(read_bytes(source_file)==original_source,"Profile workflow modified the external source");
                continue;
            }
            pending=create();seed_existing_binding();value=pending->pending_value();position(value.placement);const auto feature=value.id;
            check(kernel::body_calculation_count.load()==calculations,"Repeated external reference entry evaluated history");
            pending->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"External Point OK did not close");
            const auto committed_calculations=kernel::body_calculation_count.load();
            std::cout<<"External Point explicit OK history evaluations="<<(committed_calculations-calculations)<<std::endl;
            run("save");auto saved=document::PartDocument::load(dependent_file);check(saved.find_container(feature),"External Point was not saved");position(saved.find_container(feature)->placement);
            const auto binding=saved.find_container(feature)->placement.references.front();
            run("undo");run("save");check(!document::PartDocument::load(dependent_file).find_container(feature),"External Point did not undo atomically");
            run("redo");run("save");saved=document::PartDocument::load(dependent_file);check(saved.find_container(feature)&&saved.find_container(feature)->placement.references.front()==binding,"External Point Redo lost binding identity");
            check(read_bytes(source_file)==original_source,"External entry modified the source Part");
            check(kernel::body_calculation_count.load()==committed_calculations,"External Point Save or Undo/Redo evaluated history");
            // The same scope restriction applies to bulk whole-Origin Tree entry.
            pending=create();auto* origin_tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* origin_item{};
            for(QTreeWidgetItemIterator it(origin_tree);*it&&!origin_item;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==source.document_id+":origin"&&
                    (*it)->data(0,Qt::UserRole+1).toString().toStdString()==source_path.encoded())origin_item=*it;
            check(origin_item,"Foreign whole Origin is absent from the Tree");
            for(auto* parent=origin_item->parent();parent;parent=parent->parent())origin_tree->expandItem(parent);
            origin_tree->scrollToItem(origin_item);flush();click(origin_tree->viewport(),origin_tree->visualItemRect(origin_item).center());
            check(pending->pending_value().placement.references.empty(),"Foreign whole-Origin Tree click populated placement");
            check(kernel::body_calculation_count.load()==committed_calculations,"Rejected whole-Origin entry evaluated history");
            pending->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            // An owned Sketch consumes the same support in its pending parent
            // frame, after the dependent Part occurrence and Body transforms.
            auto* surface_mode=window.findChild<QAction*>("applicationModeAction3");
            check(surface_mode&&surface_mode->isEnabled(),"Surface mode unavailable in active Part");surface_mode->trigger();flush();
            auto* surface_action=window.findChild<QAction*>("generalSurfaceAction");
            check(surface_action&&surface_action->isEnabled(),"General Surface unavailable in active Part");surface_action->trigger();flush();
            auto* surface=dynamic_cast<GeneralSurfaceDialog*>(window.findChild<QWidget*>("generalSurfaceDialog"));
            check(surface,"General Surface Properties missing");
            check(surface->set_inline_parameter_value("placement:x",11)&&surface->set_inline_parameter_value("placement:y",-13)&&
                surface->set_inline_parameter_value("placement:z",17)&&surface->set_inline_parameter_value("placement:rotation_z",90),
                "Surface parent frame is not editable");flush();
            auto* boundaries=surface->findChild<QTableWidget*>("generalSurfaceBoundaries");
            boundaries->cellWidget(3,1)->findChild<QPushButton*>()->click();flush();
            const kernel::Vec3 local_anchor{nested?437.:37.,-4,-14};
            const std::array<std::array<double,4>,3> lines{{{0,0,10,0},{10,0,0,10},{0,10,0,0}}};
            for(unsigned i=0;i<3;++i) {
                auto sketch=sketcher::Sketch::from_serialized(surface->pending.general_surface.boundaries.at(i).sketch_serialized);
                static_cast<void>(sketch.add_segment(lines[i][0],lines[i][1],lines[i][2],lines[i][3]));
                if(i) {
                    auto& placement=surface->pending.general_surface.boundaries[i].sketch_feature->placement;
                    placement.references.clear();placement.x=local_anchor.x;placement.y=local_anchor.y;placement.z=local_anchor.z;
                }
                surface->set_sketch(i,sketch);
            }
            surface->changed();flush();
            const auto initial_boundaries=surface->pending.general_surface;
            const auto surface_calculations=kernel::body_calculation_count.load();
            for(bool accept:{false,true}) {
                boundaries->cellClicked(0,3);flush();pending=dialog();check(pending,"Owned Surface Sketch Properties missing");
                auto* fields=pending->findChild<QTableWidget*>("primitiveReferenceTable");
                for(int row=2;row>=0;--row)if(auto* cell=fields->cellWidget(row,0))
                    if(auto* clear=cell->findChild<QPushButton*>();clear&&clear->isEnabled())clear->click();
                fields->cellClicked(0,1);flush();seed_existing_binding(false);
                const auto owned=pending->pending_value();
                check(owned.placement.references.size()==1&&owned.placement.references.front().external_source&&
                    std::hypot(owned.placement.x-local_anchor.x,owned.placement.y-local_anchor.y,owned.placement.z-local_anchor.z)<1e-8,
                    "Owned Sketch external entry used the wrong pending parent frame");
                pending->buttons()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(surface->isVisible(),"Owned Sketch did not return to its Surface");
                if(!accept)check(surface->pending.general_surface==initial_boundaries,"Owned Sketch Cancel changed its Surface draft");
            }
            check(kernel::body_calculation_count.load()==surface_calculations,"Owned Sketch placement calculated material");
            const auto surface_id=surface->pending.id;
            const auto owned_placement=surface->pending.general_surface.boundaries[0].sketch_feature->placement;
            surface->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!window.findChild<QWidget*>("generalSurfaceDialog"),"Bound owned Sketch Surface OK failed");run("save");
            saved=document::PartDocument::load(dependent_file);
            check(saved.find_container(surface_id)&&saved.find_container(surface_id)->general_surface.boundaries[0].sketch_feature->placement==owned_placement,
                "Owned Sketch native save lost its external binding or parent-local frame");
            run("undo");run("save");check(!document::PartDocument::load(dependent_file).find_container(surface_id),"Bound Surface did not undo atomically");
            run("redo");run("save");saved=document::PartDocument::load(dependent_file);
            check(saved.find_container(surface_id)&&saved.find_container(surface_id)->general_surface.boundaries[0].sketch_feature->placement==owned_placement,
                "Bound Surface Redo changed its owned Sketch frame");
            run("undo");run("save");check(read_bytes(source_file)==original_source,"Owned Sketch entry modified the source Part");
            app::AssemblyWorkspaceWindow standalone(temporary.path(),temporary.path());
            standalone.resize(1280,950);standalone.show();current_window=&standalone;
            check(standalone.open_document_path(QString::fromStdString(dependent_file.string())),"Cannot reopen the dependent Part alone");flush();
            check(activate_body(standalone,body),"Standalone dependent Body cannot activate");flush();
            const auto edit=[&] {
                auto* tree=current_window->findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* item{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature){item=*it;break;}
                check(item,"Standalone bound feature missing");current_window->show_tree_item_properties(item);flush();check(dialog(),"Standalone reference Properties missing");return dialog();
            };
            const auto revision=standalone.workspace_.open_part(dependent.document_id)->session.revision();
            pending=edit();
            check(standalone.active_occurrence_path_for_test()==dependent_path.encoded()&&
                  standalone.workspace_.displayed_document_id()==binding.external_source->context_assembly_id,
                  "Properties did not open the saved Assembly occurrence");
            pending->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(standalone.workspace_.open_part(dependent.document_id)->session.revision()==revision,
                "Entering a reference context changed Part history");
            const auto unchanged=run("documents");const auto unchanged_calculations=kernel::body_calculation_count.load();
            pending=edit();position(pending->pending_value().placement);
            pending->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!dialog()&&run("documents")==unchanged&&kernel::body_calculation_count.load()==unchanged_calculations,
                "Unchanged standalone OK created a transaction or evaluated history");
            for(bool cancel:{true,false}) {
                pending=edit();position(pending->pending_value().placement);
                check(pending->pending_value().placement.references.front()==binding,"Standalone Properties lost source context");
                auto* table=pending->findChild<QTableWidget*>("primitiveReferenceTable");check(table&&table->rowCount()>0,"Standalone reference row missing");
                auto* indicator=table->cellWidget(0,0);check(indicator,"Standalone reference clear cell missing");
                auto* clear=indicator->findChild<QAbstractButton*>();check(clear&&clear->isEnabled(),"Standalone reference cannot be removed");
                click(clear,clear->rect().center());position(pending->pending_value().placement);
                check(pending->pending_value().placement.references.empty(),"Clear retained external placement binding");
                pending->buttons()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();flush();run("save");
                saved=document::PartDocument::load(dependent_file);position(saved.find_container(feature)->placement);
                check(saved.find_container(feature)->placement.references.empty()!=cancel,"Standalone clear/Cancel persisted the wrong binding state");
            }
            run("undo");run("save");saved=document::PartDocument::load(dependent_file);position(saved.find_container(feature)->placement);
            check(saved.find_container(feature)->placement.references.front()==binding,"Undo clear did not restore external binding");
            run("redo");run("save");saved=document::PartDocument::load(dependent_file);position(saved.find_container(feature)->placement);
            check(saved.find_container(feature)->placement.references.empty(),"Redo clear restored a removed binding");
            if(nested) {
                const auto other=assembly::InstancePath{}.child(source_path.occurrence_ids.front()).child(dependent_occurrence);
                check(standalone.activate_occurrence_for_test(other.encoded()),"Cannot activate repeated Part");
                flush();
                standalone.show_primitive_properties(saved.find_container(feature)->feature_kind,feature);flush();
                check(dialog()&&standalone.active_occurrence_path_for_test()==other.encoded(),
                    "Local Properties changed occurrence");
                dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                run("undo");
                standalone.show_primitive_properties(saved.find_container(feature)->feature_kind,feature);flush();
                check(dialog()&&standalone.active_occurrence_path_for_test()==dependent_path.encoded(),
                    "Restored external binding did not return to its authored occurrence");
                dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                run("redo");
            }
            check(read_bytes(source_file)==original_source,"Standalone binding editing modified the source");
            // Exercise destruction with both the owned editor and its parent
            // hidden behind embedded Sketcher. No draft may outlive the window.
            current_window=&window;surface_action->trigger();flush();
            surface=dynamic_cast<GeneralSurfaceDialog*>(window.findChild<QWidget*>("generalSurfaceDialog"));
            check(surface,"Shutdown Surface fixture is unavailable");
            surface->findChild<QTableWidget*>("generalSurfaceBoundaries")->cellClicked(0,3);flush();
            pending=dialog();check(pending,"Shutdown owned Sketch fixture is unavailable");
            pending->findChild<QPushButton*>("featureSketchButton")->click();flush();
            check(window.active_sketch_for_test(),"Shutdown fixture did not enter embedded Sketcher");
            std::cout<<"External placement GUI "<<(nested?"nested repeated":"flat")<<": foreign View/Tree rejection; existing binding Cancel/OK/Undo/Redo/native save/standalone clear PASS\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<"External placement GUI: "<<error.what()<<'\n';return 1;}
}

} // namespace zima::app
