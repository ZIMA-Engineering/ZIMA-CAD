#include "assembly_workspace_window.hpp"
#include "primitive_properties_dialog.hpp"
#include "general_surface_dialog.hpp"
#include "loft_dialog.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/sketcher/profile_transfer.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QFile>
#include <QMouseEvent>
#include <QPointer>
#include <QTemporaryDir>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
int verify_linked_owned_sketch_ui(QApplication& application,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* target,QPointF p,Qt::MouseButton button=Qt::LeftButton) {
        QMouseEvent down(QEvent::MouseButtonPress,p,QPointF(target->mapToGlobal(p.toPoint())),button,button,Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease,p,QPointF(target->mapToGlobal(p.toPoint())),button,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(target,&down);QApplication::sendEvent(target,&up);flush();
    };
    try {for(bool loft:{false,true})for(int context:{0,1,2}) {
        std::cout<<"Owned linked profile: loft="<<loft<<" context="<<context<<std::endl;
        QTemporaryDir temporary(QString::fromStdString((directory/"linked-owned-XXXXXX").string()));
        check(temporary.isValid(),"Cannot create owned linked fixture");const auto folder=std::filesystem::path(temporary.path().toStdString());
        auto source=document::PartDocument::create_default();source.name="Source profile";
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;static_cast<void>(sketch.add_circle(0,0,4));
        auto support=document::PartDocument::create_feature_container(sketch.id);support.feature.type=document::FeatureType::Sketch;
        sketch.owner_container_id=support.id;source.history={support};source.sketches={sketch};
        document::BodyHistoryGraph source_graph;static_cast<void>(source_graph.create_body("Source Body"));
        source_graph.insert({document::PartHistoryKind::Feature,support.id});source.set_body_history(source_graph);source.resolve_constructions();
        auto target=context?document::PartDocument::create_default():source;
        auto parent=loft?document::create_loft():document::create_general_surface();parent.placement.x=20;
        if(loft)for(int i=0;i<2;++i) {
            auto row=document::create_loft_sketch(parent);row.sketch_feature->placement.references.clear();row.sketch_feature->placement.z=i*10.;
            parent.loft.profiles.push_back(row.sketch_feature->id);parent.loft.sketches.push_back(std::move(row));
        }
        else parent.general_surface.boundaries.resize(1);
        const auto rows=[&](auto& value)->auto&{return loft?value.loft.sketches:value.general_surface.boundaries;};
        for(auto& row:rows(parent)) {
            auto local=sketcher::Sketch::from_serialized(row.sketch_serialized);local.plane_auto=false;
            static_cast<void>(local.add_circle(0,0,2));row.sketch_serialized=local.serialized();document::resolve_general_surface_sketch(row,{});
        }
        const auto child_id=rows(parent).front().sketch_feature->id;
        auto graph=target.body_history;if(context)static_cast<void>(graph.create_body("Target Body"));
        graph.insert({document::PartHistoryKind::Feature,parent.id});target.history.push_back(parent);target.set_body_history(graph);
        kernel::OcctKernel fixture_kernel;const auto source_file=folder/"source.prtz",target_file=folder/"target.prtz";
        source.save(source_file,workspace::calculate_part_with_resolved_references(fixture_kernel,source));
        target.save(target_file,workspace::calculate_part_with_resolved_references(fixture_kernel,target));
        const auto bytes=[&](const auto& file){QFile f(QString::fromStdString(file.string()));check(f.open(QIODevice::ReadOnly),"Cannot read owned fixture");return f.readAll();};
        const auto original_source=bytes(source_file);const auto baseline=document::PartDocument::load(target_file).serialized();
        AssemblyWorkspaceWindow window(temporary.path(),temporary.path());window.resize(1280,950);window.show();flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            const auto response=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump()));
            if(!response.ok)throw std::runtime_error(std::string(command)+": "+response.message);flush();return response.data;
        };
        if(context)check(window.open_document_path(QString::fromStdString(source_file.string())),"Cannot open owned source");
        check(window.open_document_path(QString::fromStdString(target_file.string())),"Cannot open owned target");
        assembly::InstancePath source_path,target_path;
        if(context) {
            run("new",{{"type","assembly"},{"name","owned-context"}});
            const auto a=run("component.insert",{{"source",source.document_id}}).at("occurrence").get<std::string>();
            const auto b=run("component.insert",{{"source",target.document_id}}).at("occurrence").get<std::string>();
            source_path=source_path.child(a);target_path=target_path.child(b);run("save");
            if(context==2) {
                const auto nested=assembly::AssemblyDocument::load(folder/"owned-context.asmz",{},false);
                run("new",{{"type","assembly"},{"name","owned-root"}});
                const auto first=run("component.insert",{{"source",nested.document_id}}).at("occurrence").get<std::string>();
                const auto second=run("component.insert",{{"source",nested.document_id}}).at("occurrence").get<std::string>();
                run("component.set",{{"instance_path",assembly::InstancePath{}.child(second).encoded()},{"placement",{{"x_mm",60}}}});run("save");
                source_path=assembly::InstancePath{}.child(first).child(a);target_path=assembly::InstancePath{}.child(second).child(b);
            }
            check(window.activate_occurrence_for_test(target_path.encoded()),"Cannot activate owned target");flush();
        }
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"Owned View missing");
        auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Owned Tree missing");
        const auto open=[&] {
            QTreeWidgetItem* item{};for(QTreeWidgetItemIterator it(tree);*it&&!item;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==parent.id&&(*it)->data(0,Qt::UserRole+1).toString().toStdString()==target_path.encoded())item=*it;
            check(item,"Owned parent missing from Tree");window.show_tree_item_properties(item);flush();
            auto* dialog=dynamic_cast<SweepPlacementDialog*>(window.findChild<QWidget*>(loft?"loftDialog":"generalSurfaceDialog"));check(dialog&&dialog->isVisible(),"Owned parent editor missing");
            auto* table=dialog->findChild<QTableWidget*>(loft?"loftProfiles":"generalSurfaceBoundaries");check(table,"Owned rows missing");
            click(table->viewport(),table->visualItemRect(table->item(0,3)).center());
            auto* child=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("generalSurfaceSketchProperties"));
            check(child&&child->isVisible(),"Owned Sketch editor missing");return std::pair{dialog,child};
        };
        const auto select=[&](PrimitivePropertiesDialog* child) {
            auto* field=child->findChild<QTableWidget*>("featureProfilePlaneView");check(field,"Owned View input missing");
            click(field->viewport(),field->visualItemRect(field->item(0,2)).center());view->fit_all();flush();
            const auto wanted=[&](const auto& c){return c.instance_path==source_path.encoded()&&(c.owner_id==sketch.id||c.owner_id==support.id);};
            std::optional<QPointF> pixel;for(int y=8;y<view->height()-8&&!pixel;y+=4)for(int x=8;x<view->width()-8&&!pixel;x+=4)
                if(std::ranges::any_of(view->selection_candidates_at(QPointF(x,y)),wanted))pixel=QPointF(x,y);
            check(pixel.has_value(),"Owned input does not offer a visible source Sketch");
            QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
            for(int cycle=0;cycle<32&&(!view->offered_candidate()||!wanted(*view->offered_candidate()));++cycle)click(view,*pixel,Qt::RightButton);
            check(view->offered_candidate()&&wanted(*view->offered_candidate()),"Owned Sketch cycle lost the source");click(view,*pixel);
            check(child->pending_value().feature.linked_sketch.has_value(),"Owned input did not store its source");
            check(child->pending_value().id==child_id,"Owned input replaced its feature identity");
        };
        const auto unchanged=run("documents");const auto count=kernel::body_calculation_count.load();
        for(bool accept_child:{false,true}) {
            auto [outer,child]=open();select(child);
            child->buttons()->button(accept_child?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            check(outer->isVisible(),"Owned child did not restore its parent");
            outer->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(run("documents")==unchanged&&kernel::body_calculation_count.load()==count,"Owned linked draft/Cancel changed the document or calculated material");
        }
        auto [outer,child]=open();select(child);child->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        QPointer<SweepPlacementDialog> committed(outer);outer->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!committed||!committed->isVisible(),"Owned linked parent did not calculate/commit");run("save");
        auto saved=document::PartDocument::load(target_file);auto& row=rows(*saved.find_container(parent.id)).front();
        check(row.sketch_feature->feature.linked_sketch&&row.sketch_feature->feature.linked_sketch->available&&
            sketcher::Sketch::from_serialized(row.sketch_serialized).circles.front().radius==4.,"Owned source did not persist its exact native profile");
        run("undo");run("save");check(document::PartDocument::load(target_file).serialized()==baseline,"Owned linked parent did not undo atomically");
        run("redo");run("save");check(bytes(source_file)==original_source,"Owned input changed its read-only source file");
        std::cout<<"Owned linked profile passed"<<std::endl;
    }return 0;}catch(const std::exception& error){std::cerr<<"Owned linked Sketch GUI: "<<error.what()<<std::endl;return 1;}
}
}
