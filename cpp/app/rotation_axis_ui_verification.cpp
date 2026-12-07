#include "assembly_workspace_window.hpp"
#include "primitive_properties_dialog.hpp"
#include "feature_axis_input.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QMouseEvent>
#include <QPushButton>
#include <QPointer>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
int verify_rotation_axis_ui(QApplication& application,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* target,QPointF p,Qt::MouseButton button=Qt::LeftButton) {
        QMouseEvent down(QEvent::MouseButtonPress,p,QPointF(target->mapToGlobal(p.toPoint())),button,button,Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease,p,QPointF(target->mapToGlobal(p.toPoint())),button,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(target,&down);QApplication::sendEvent(target,&up);flush();
    };
    try {for(int context:{0,1,2})for(bool circle:{false,true})for(unsigned side:{0u,1u}) {
        std::cout<<"Axis View case: context="<<context<<" circle="<<circle<<" side="<<side<<std::endl;
        QTemporaryDir temporary(QString::fromStdString((directory/"rotation-axis-XXXXXX").string()));
        check(temporary.isValid(),"Cannot create rotation-axis fixture");const auto folder=std::filesystem::path(temporary.path().toStdString());
        auto source=document::PartDocument::create_default();source.name="Axis source";
        auto support=sketcher::Sketch::create_default();support.plane_auto=false;
        if(circle)static_cast<void>(support.add_circle(0,0,40));
        auto source_feature=document::PartDocument::create_feature_container(support.id);
        source_feature.feature.type=circle?document::FeatureType::Sketch:document::FeatureType::Axis;
        support.owner_container_id=source_feature.id;source.history={source_feature};source.sketches={support};
        document::BodyHistoryGraph source_graph;static_cast<void>(source_graph.create_body("Source Body"));
        source_graph.insert({document::PartHistoryKind::Feature,source_feature.id});source.set_body_history(source_graph);source.resolve_constructions();
        auto target=document::PartDocument::create_default();target.name="Rotating profile";
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;sketch.plane=sketcher::SketchPlane::XZ;
        static_cast<void>(sketch.add_rectangle(10,0,12,3));
        auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
        feature.feature.sides[0].length=2;
        target.history={feature};target.sketches={sketch};document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("Target Body"));
        if(context==0) {
            target.history.insert(target.history.begin(),source_feature);target.sketches.insert(target.sketches.begin(),support);
            graph.insert({document::PartHistoryKind::Feature,source_feature.id});
        }
        graph.insert({document::PartHistoryKind::Feature,feature.id});target.set_body_history(graph);target.resolve_constructions();
        kernel::OcctKernel fixture_kernel;
        const auto source_file=folder/"source.prtz",target_file=folder/"target.prtz";
        source.save(source_file,workspace::calculate_part_with_resolved_references(fixture_kernel,source));
        target.save(target_file,workspace::calculate_part_with_resolved_references(fixture_kernel,target));
        const auto bytes=[&](const auto& file){QFile f(QString::fromStdString(file.string()));check(f.open(QIODevice::ReadOnly),"Cannot read fixture");return f.readAll();};
        const auto source_bytes=bytes(source_file);
        AssemblyWorkspaceWindow window(temporary.path(),temporary.path());window.resize(1280,950);window.show();flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            const auto response=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump()));
            if(!response.ok)throw std::runtime_error(std::string(command)+": "+response.message);flush();return response.data;
        };
        check(window.open_document_path(QString::fromStdString(source_file.string())),"Cannot open axis source");
        check(window.open_document_path(QString::fromStdString(target_file.string())),"Cannot open target");
        assembly::InstancePath source_path,target_path;
        if(context) {
            run("new",{{"type","assembly"},{"name","axis-context"}});
            const auto a=run("component.insert",{{"source",source.document_id}}).at("occurrence").get<std::string>();
            const auto b=run("component.insert",{{"source",target.document_id}}).at("occurrence").get<std::string>();
            source_path=source_path.child(a);target_path=target_path.child(b);run("save");
            if(context==2) {
                const auto nested=assembly::AssemblyDocument::load(folder/"axis-context.asmz",{},false);
                run("new",{{"type","assembly"},{"name","axis-root"}});
                const auto first=run("component.insert",{{"source",nested.document_id}}).at("occurrence").get<std::string>();
                const auto second=run("component.insert",{{"source",nested.document_id}}).at("occurrence").get<std::string>();
                run("component.set",{{"instance_path",assembly::InstancePath{}.child(second).encoded()},{"placement",{{"x_mm",120}}}});run("save");
                source_path=assembly::InstancePath{}.child(first).child(a);target_path=assembly::InstancePath{}.child(second).child(b);
            }
            check(window.activate_occurrence_for_test(target_path.encoded()),"Cannot activate axis target occurrence");flush();
        }
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"View missing");
        auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Tree missing");
        const auto open=[&] {
            QTreeWidgetItem* item{};for(QTreeWidgetItemIterator it(tree);*it&&!item;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&
                    (*it)->data(0,Qt::UserRole+1).toString().toStdString()==target_path.encoded())item=*it;
            check(item,"Rotating feature missing from Tree");window.show_tree_item_properties(item);flush();
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<PrimitivePropertiesDialog*>(candidate);p&&p->isVisible())return p;
            throw std::runtime_error("Rotation Properties missing");
        };
        const auto select=[&](PrimitivePropertiesDialog* pending) {
            auto* mode=pending->findChild<QComboBox*>(QString("featureSideMode%1").arg(side));check(mode,"Rotation type missing");mode->setCurrentIndex(2);
            pending->findChild<QComboBox*>(QString("featureSideMode%1").arg(1-side))->setCurrentIndex(0);flush();
            auto* input=pending->rotation_axis_input(side);check(input&&input->isVisible(),"Axis field missing below Type");
            auto* table=input->table();click(table->viewport(),table->visualItemRect(table->item(0,2)).center());view->fit_all();flush();
            const auto wanted=[&](const auto& c){return c.instance_path==source_path.encoded()&&
                c.owner_id==(circle?support.id:source_feature.id);};
            std::optional<QPointF> pixel;
            for(int y=8;y<view->height()-8&&!pixel;y+=4)for(int x=8;x<view->width()-8&&!pixel;x+=4)
                if(std::ranges::any_of(view->selection_candidates_at(QPointF(x,y)),wanted))pixel=QPointF(x,y);
            check(pixel.has_value(),"Exact rotation support not offered in View");
            QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
            for(int cycle=0;cycle<32&&(!view->offered_candidate()||!wanted(*view->offered_candidate()));++cycle)click(view,*pixel,Qt::RightButton);
            check(view->offered_candidate()&&wanted(*view->offered_candidate()),"Axis cycle lost source occurrence");click(view,*pixel);
            check(pending->pending_value().feature.sides[side].rotation_axis.has_value(),"Click did not retain the exact axis");
        };
        const auto before=run("documents");const auto baseline=document::PartDocument::load(target_file).serialized();
        const auto calculations=kernel::body_calculation_count.load();auto* pending=open();select(pending);
        const auto selected=pending->pending_value();auto* input=pending->rotation_axis_input(side);auto* table=input->table();
        auto* eye=table->cellWidget(0,3)->findChild<QToolButton*>();check(eye&&eye->isEnabled(),"Axis inspection unavailable");click(eye,eye->rect().center());click(eye,eye->rect().center());
        check(pending->pending_value()==selected,"Axis inspection changed the definition");
        auto* clear=table->cellWidget(0,1)->findChild<QPushButton*>();check(clear,"Axis clear unavailable");click(clear,clear->rect().center());
        check(!pending->pending_value().feature.sides[side].rotation_axis&&input->active(),"Axis clear did not restore Sketch-axis entry");
        select(pending);pending->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run("documents")==before&&kernel::body_calculation_count.load()==calculations,"Axis entry/inspection/Cancel changed history or calculated material");
        pending=open();select(pending);const auto retained=pending->pending_value().feature.sides[side].rotation_axis;
        const QPointer<PrimitivePropertiesDialog> committing(pending);
        pending->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!committing||!committing->isVisible(),"Referenced rotation did not commit");run("save");
        auto saved=document::PartDocument::load(target_file);const auto* saved_feature=saved.find_container(feature.id);
        check(saved_feature&&saved_feature->feature.sides[side].rotation_axis&&saved_feature->feature.sides[side].rotation_axis->reference==retained->reference,"Native save lost the exact source identity");
        check(saved_feature->feature.axis_segment_id.empty(),"Referenced rotation manufactured an internal Sketch axis");
        run("undo");run("save");check(document::PartDocument::load(target_file).serialized()==baseline,"Axis change did not undo atomically");
        run("redo");run("save");pending=open();const auto unchanged=run("documents");const auto count=kernel::body_calculation_count.load();
        pending->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(run("documents")==unchanged&&kernel::body_calculation_count.load()==count,"Unchanged axis OK recalculated or changed history");
        check(bytes(source_file)==source_bytes,"Axis selection changed its read-only source");
        // Scope destruction owns this test window. Interactive close would ask
        // to save passive Assembly metadata refreshed by the edited Part.
        std::cout<<"Axis View case passed"<<std::endl;
    }
    std::cout<<"Referenced-axis View matrix passed: local/flat/nested, native Axis/circle, both sides, entry/inspection/clear/Cancel/OK/Undo/Redo/save\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
}
