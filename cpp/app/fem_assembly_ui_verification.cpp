#include "assembly_workspace_window.hpp"
#include "fem_assembly_dialog.hpp"
#include "../tests/guide_snapshot.hpp"
#include "fem_condition_dialog.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include <zima/document/component_source.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QMouseEvent>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <iostream>

namespace zima::app {
int verify_assembly_fem(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        std::cout<<std::unitbuf;
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto qpath=[](const auto& path){return QString::fromStdString(document::path_to_utf8(path));};
#ifdef ZIMA_ENABLE_FEM_MESHER
        if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_WELD_STUDY");!file.isEmpty()) {
            window.resize(1600,1000);window.show();flush();
            check(window.open_document_path(file),"Weld example did not open");flush();
            auto& session=window.workspace_.open_assembly(window.workspace_.active_document_id())->session;
            const auto& study=session.document().fem_studies.at(0);
            const auto& welds=session.document().welds;
            const bool spot=welds.size()==1&&welds.front().definition.is_spot();
            const auto revision=session.revision();
            window.fem_mode_button_->click();flush();window.activate_assembly_fem(study.id);flush();
            window.generate_fem_mesh();flush();
            if(!window.active_generated_fem_mesh())throw std::runtime_error(window.state_->text().toStdString());
            window.solve_fem_statics();flush();
            if(!window.active_fem_deformation())throw std::runtime_error(window.state_->text().toStdString());
            window.select_fem_result(AssemblyWorkspaceWindow::FemResultQuantity::Displacement);
            auto* view=window.viewer_;
            view->fit_all();flush();view->grabFramebuffer();
            if(spot) {
                const auto& marks=view->result_markers();
                check(std::ranges::count_if(marks,[](const auto& m){return m.label.startsWith(QStringLiteral("○ "));})==4,
                    "Expected four displaced spot markers");
            }
            check(revision==session.revision(),"Solving changed the native model");
            check(window.grab().save(qpath(directory/"weld-fem.png")),"Cannot capture result");
            window.fem_show_extrema_=true;
            window.select_fem_result(AssemblyWorkspaceWindow::FemResultQuantity::VonMises);flush();
            view->grabFramebuffer();
            check(view->result_patch_count()>0,"Missing weld stress overlay");
            std::cout<<"Weld overlay triangles: "<<view->result_patch_count()<<std::endl;
            for(const auto& marker:view->result_markers()) {
                auto p=marker.position,u=marker.displacement;
                std::cout<<marker.label.toStdString()<<" at "<<p.x-u.x<<", "<<p.y-u.y<<", "<<p.z-u.z<<" mm\n";
            }
            check(window.grab().save(qpath(directory/"weld-stress.png")),"Cannot capture stress");
            if(spot) {
                window.fem_show_extrema_=false;
                window.update_fem_result_presentation();
                view->set_view_direction({0.,0.,1.});
                view->fit_points({{-20.,-22.,-1.},{20.,22.,1.}});
                flush();view->grabFramebuffer();
                check(window.grab().save(qpath(directory/"weld-contact.png")),"Cannot capture direct contact");
                window.select_fem_result(AssemblyWorkspaceWindow::FemResultQuantity::Displacement);
                flush();check(!view->result_patch_count(),"Stress retained after changing quantity");
            }
            std::cout<<"Assembly weld study and result markers verified\n";
            return 0;
        }
#endif
        kernel::OcctKernel kernel;
        auto first=document::PartDocument::create_default(),second=document::PartDocument::create_default();
        std::string first_body,unused_body,second_body;
        const auto prepare=[&](auto& part,const std::string& modulus,bool multibody,std::string& body) {
            part.physical_parameters={{"YOUNG_MODULUS",modulus},{"POISSON_RATIO","0"}};
            part.physical_parameter_units={{"YOUNG_MODULUS","MPa"},{"POISSON_RATIO","1"}};
            auto feature=test::rectangular_feature(part,{2,2,2});part.history={feature};
            document::BodyHistoryGraph graph;body=graph.create_body("B-01");graph.insert({document::PartHistoryKind::Feature,feature.id});
            if(multibody) {
                auto other=test::rectangular_feature(part,{2,2,2});part.history.push_back(other);
                unused_body=graph.create_body("Independent Body");graph.insert({document::PartHistoryKind::Feature,other.id});
                auto placed=*graph.find(unused_body);placed.scope.placement.x=6;graph.update_body(placed);
            }
            graph.activate({});part.set_body_history(graph);return kernel.evaluate_history(part.kernel_operations());
        };
        auto a_geometry=prepare(first,"1000",true,first_body),b_geometry=prepare(second,"2000",false,second_body);
        const auto first_path=directory/"assembly-fem-first.prtz",second_path=directory/"assembly-fem-second.prtz";
        first.save(first_path,a_geometry);second.save(second_path,b_geometry);
        auto model=assembly::AssemblyDocument::create_default();
        auto a=assembly::AssemblyDocument::create_part_occurrence("First Part",first.document_id,first_path,document::component_source(first,a_geometry));
        auto b=assembly::AssemblyDocument::create_part_occurrence("Second Part",second.document_id,second_path,document::component_source(second,b_geometry));b.placement.z=2;
        model.components={a,b};const auto model_path=directory/"assembly-fem-ui.asmz";model.save(model_path);
        window.resize(1500,1000);window.show();
        check(window.open_document_path(qpath(first_path))&&window.open_document_path(qpath(second_path))&&window.open_document_path(qpath(model_path)),"Assembly FEM fixture did not open");flush();
        auto& session=window.workspace_.open_assembly(model.document_id)->session;
        auto* view=window.viewer_;auto* tree=window.tree_;
        const auto create=[&]{return window.findChild<QAction*>("createFemAction");};
        check(create()&&create()->isEnabled(),"Assembly has no enabled Create FEM command");
        const auto current=[&]{return dynamic_cast<FemAssemblyDialog*>(window.properties_dialog_);};
        const auto source_table=[&](QWidget* dialog,const char* name){
            auto* table=dynamic_cast<FemSourceTable*>(dialog->findChild<QWidget*>(name));check(table,"Missing Assembly FEM source control");return table;
        };
        const assembly::FemSourceSelection left{assembly::InstancePath{{a.occurrence_id}}.encoded(),first.document_id,first_body};
        const assembly::FemSourceSelection right{assembly::InstancePath{{b.occurrence_id}}.encoded(),second.document_id,second_body};
        const auto row=[&](const std::string& id,const std::string& path)->QTreeWidgetItem* {
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+1).toString().toStdString()==path)return *it;
            return nullptr;
        };
        const auto tree_pick=[&](const assembly::FemSourceSelection& target,bool whole) {
            auto* item=row(whole?assembly::InstancePath::decode(target.instance_path).occurrence_ids.back():target.body_id,target.instance_path);
            check(item,"Assembly FEM Tree source row missing");
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->scrollToItem(item);flush();const QPointF at(tree->visualItemRect(item).center());
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,at,QPointF(tree->viewport()->mapToGlobal(at.toPoint())),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(),&event);flush();
            }
        };
        const auto mouse=[&](QEvent::Type type,Qt::MouseButton button,const QPointF& at) {
            QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),button,type==QEvent::MouseButtonRelease?Qt::NoButton:button,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        const auto click_candidate=[&](const auto& wanted) {
            view->fit_all();flush();std::optional<QPointF> hit;
            for(int y=4;y<view->height()&&!hit;y+=12)for(int x=4;x<view->width()&&!hit;x+=12)
                for(const auto& candidate:view->selection_candidates_at(QPointF(x,y)))if(wanted(candidate)){hit=QPointF(x,y);break;}
            check(hit.has_value(),"Assembly FEM View offers no matching source/reference");
            QMouseEvent move(QEvent::MouseMove,*hit,QPointF(view->mapToGlobal(hit->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&move);flush();
            const auto count=view->selection_candidates_at(*hit).size();
            for(std::size_t i=0;i<count;++i) {
                if(view->offered_candidate()&&wanted(*view->offered_candidate()))break;
                mouse(QEvent::MouseButtonPress,Qt::RightButton,*hit);mouse(QEvent::MouseButtonRelease,Qt::RightButton,*hit);
            }
            if(!view->offered_candidate()||!wanted(*view->offered_candidate())) {
                std::cerr<<"Pick failed at "<<hit->x()<<","<<hit->y()<<" count="<<count<<"\n";
                for(const auto& candidate:view->selection_candidates_at(*hit))std::cerr<<"Candidate "<<int(candidate.kind)<<" "<<candidate.owner_id<<" "<<candidate.semantic_key<<" "<<candidate.instance_path<<" wanted="<<wanted(candidate)<<"\n";
                if(const auto c=view->offered_candidate())std::cerr<<"Offered "<<int(c->kind)<<" "<<c->owner_id<<" "<<c->semantic_key<<" "<<c->instance_path<<"\n";
                throw std::runtime_error("Assembly FEM reference cycle lost identity");
            }
            mouse(QEvent::MouseButtonPress,Qt::LeftButton,*hit);mouse(QEvent::MouseButtonRelease,Qt::LeftButton,*hit);
        };
        const auto calculations=kernel::body_calculation_count.load(),revision=session.revision();
        window.fem_mode_button_->click();flush();
        check(window.fem_mode_button_->isChecked()&&!window.active_fem_body()&&create()->isEnabled()&&
            session.revision()==revision,"Empty FEM mode created a study or hid Create");
        QElapsedTimer timer;timer.start();create()->trigger();flush();auto* dialog=current();
        check(dialog&&dialog->windowType()==Qt::SubWindow&&dialog->parentWidget()==&window,"Assembly FEM Properties are not internal");
        check(!dialog->buttons()->button(QDialogButtonBox::Apply),"Assembly FEM exposes Apply");
        auto* sources=source_table(dialog,"femStudySources");sources->arm(0);flush();tree_pick(left,true);
        check(sources->values().size()==1&&sources->values()[0].body_id.empty(),"Whole Part Tree selection failed");
        check(workspace::read_assembly_fem_sources(window.workspace_,model.document_id,dialog->pending_value()).bodies.size()==2,"Whole Part omitted its second Body");
        auto* fields=sources->findChild<QTableWidget*>("femSources");
        fields->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();
        check(!sources->active_input()&&!view->transient_edges().empty(),"Source eye armed entry or omitted inspection");
        const auto top=sources->mapTo(dialog,QPoint{}).y();dialog->resize(dialog->width()+50,dialog->height()+90);flush();
        check(sources->mapTo(dialog,QPoint{}).y()==top&&fields->rowHeight(0)==32,"Assembly FEM resizing stretched reference rows");
        sources->arm(0);flush();const QPointF center(view->width()/2.,view->height()/2.);
        mouse(QEvent::MouseButtonPress,Qt::MiddleButton,center);mouse(QEvent::MouseButtonRelease,Qt::MiddleButton,center);
        check(current()&&!sources->active_input()&&sources->values().size()==1&&view->transient_edges().empty(),"Short middle click changed or committed the source");
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(session.revision()==revision&&kernel::body_calculation_count.load()==calculations,"Source inspection/Cancel changed the Assembly");
        std::cout<<"Assembly FEM open/pick/inspect/resize/Cancel lifecycle: "<<timer.elapsed()<<" ms\n";
        window.assembly_mode_button_->click();flush();
        create()->trigger();flush();dialog=current();sources=source_table(dialog,"femStudySources");
        auto* mode=sources->findChild<QComboBox*>("femSourceSelectionMode");mode->setCurrentIndex(mode->findData(false));sources->arm(0);flush();
        click_candidate([&](const auto& c){return c.kind==viewer::CandidateKind::Container&&c.owner_id==left.body_id&&c.instance_path==left.instance_path;});
        check(sources->values()==std::vector{left},"View Body selection lost its occurrence path");
        mode->setCurrentIndex(mode->findData(true));sources->arm(1);flush();tree_pick(right,true);
        check(sources->values().size()==2&&sources->values()[1].body_id.empty(),"Mixed Body/Part study selection failed");
        dialog->findChild<QPushButton*>("femAddBond")->click();flush();auto* bond=source_table(dialog,"femBondSources");
        dialog->findChild<QLineEdit*>("femBondName")->setText("B-01 / B-01");
        bond->arm(0);flush();tree_pick(left,false);bond->arm(1);flush();tree_pick(right,false);
        check(bond->values()==std::vector{left,right},"Bond did not retain both required Body endpoints");
        std::cout<<"Assembly FEM mixed sources and bond selected\n";
        const auto study_id=dialog->pending_value().id;
        mouse(QEvent::MouseButtonDblClick,Qt::MiddleButton,center);
        check(!current()&&window.active_fem_body()&&window.active_fem_id()==study_id,"New Assembly FEM study did not activate");
        check(session.document().fem_studies.size()==1&&session.document().fem_studies.front().connections.size()==1,"Assembly FEM study was not committed");
        check(std::ranges::all_of(view->mesh().vertices,[](auto p){return p.x<2;}),"FEM included an unselected independent Body");
        const auto before_unchanged=session.revision();window.show_assembly_fem_properties(study_id);flush();current()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(session.revision()==before_unchanged,"Unchanged Assembly FEM OK created an Undo transaction");
        std::cout<<"Assembly FEM activation and unchanged OK passed\n";
        const auto add_condition=[&](document::FemConditionKind kind,const assembly::FemSourceSelection& target,double z) {
            std::cout<<"Assembly FEM condition "<<int(kind)<<": opening\n";
            window.show_fem_condition_properties(kind);flush();auto* entry=dynamic_cast<FemConditionDialog*>(window.properties_dialog_);
            check(entry&&entry->windowType()==Qt::SubWindow,"Assembly FEM condition dialog missing");
            auto* targets=entry->assembly_targets();check(targets&&targets->values().size()==2,"Condition has no concrete Body targets");
            const int remove=targets->values()[0]==target?1:0;
            auto* remove_button=targets->findChild<QTableWidget*>("femSources")->cellWidget(remove,1)->findChild<QPushButton*>();
            check(remove_button,"Condition target removal control missing");remove_button->click();flush();
            check(targets->values()==std::vector{target},"Condition target clear deleted the wrong Body");
            std::cout<<"Assembly FEM condition target selected\n";
            auto* region=entry->findChild<QComboBox*>("femConditionRegion");region->setCurrentIndex(3);flush();
            if(kind==document::FemConditionKind::Pressure){entry->findChild<QDoubleSpinBox*>("femPressureValue")->setValue(10);entry->findChild<QCheckBox*>("femPressureReverse")->setChecked(true);}
            entry->arm(0);flush();const auto published=workspace::assembly_fem_published_bodies(window.workspace_,model.document_id);
            document::FemRegionReference cap;
            for(const auto& body:published)if(body.source==target)for(std::size_t t=0;t<body.geometry->mesh.triangle_references.size();++t) {
                bool match=true;for(unsigned n=0;n<3;++n)match&=std::abs(body.geometry->mesh.vertices[body.geometry->mesh.triangles[t*3+n]].z-z)<1e-8;
                if(match){const auto& r=body.geometry->mesh.triangle_references[t];cap={r.owner_id,r.semantic_key,r.instance_path};break;}
            }
            check(!cap.owner_id.empty(),"Condition cap reference missing");
            view->set_standard_view(z<0?viewer::StandardView::Bottom:viewer::StandardView::Top);
            // The shared standard-view animation lasts 850 ms. Pick only after
            // its final frame, otherwise the scanned pixel can move off the cap.
            QEventLoop settled;QTimer::singleShot(950,&settled,&QEventLoop::quit);settled.exec();flush();
            click_candidate([&](const auto& c){return c.kind==viewer::CandidateKind::Face&&c.owner_id==cap.owner_id&&c.semantic_key==cap.semantic_key&&c.instance_path==cap.instance_path;});
            check(entry->pending_value().references==std::vector{cap},"Picked FEM face lost its full occurrence identity");
            std::cout<<"Assembly FEM condition face selected\n";
            entry->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            if(window.properties_dialog_)throw std::runtime_error("Assembly condition OK failed: "+window.state_->text().toStdString());
        };
        add_condition(document::FemConditionKind::Constraint,left,-1);add_condition(document::FemConditionKind::Pressure,right,3);
        check(session.document().fem_studies.front().conditions.size()==2,"Assembly conditions were not persisted");
        const auto snapshot=session.document().fem_studies;
        check(session.undo()&&session.document().fem_studies.front().conditions.size()==1&&session.redo()&&session.document().fem_studies==snapshot,"Assembly condition Undo/Redo changed its source identity");
        const auto roundtrip=directory/"assembly-fem-gui-roundtrip.asmz";session.document().save(roundtrip);
        check(assembly::AssemblyDocument::load(roundtrip).fem_studies==snapshot,"Assembly FEM GUI definitions did not survive native reopen");
#ifdef ZIMA_ENABLE_FEM_MESHER
        window.show_fem_mesh_settings();flush();auto* settings=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
        check(settings,"Assembly FEM mesh settings missing");settings->findChild<QDoubleSpinBox*>("femMeshMaximum")->setValue(.9);
        auto* order=settings->findChild<QComboBox*>("femMeshOrder");order->setCurrentIndex(order->findData(int(document::FemElementOrder::Quadratic)));
        settings->buttons()->button(QDialogButtonBox::Ok)->click();flush();const auto analysis_revision=session.revision();
        timer.restart();window.generate_fem_mesh();flush();
        if(!window.active_generated_fem_mesh())throw std::runtime_error("Assembly GUI meshing failed: "+window.state_->text().toStdString());
        window.solve_fem_statics();flush();
        if(!window.active_fem_deformation())throw std::runtime_error("Assembly GUI solve failed: "+window.state_->text().toStdString());
        check(!view->triangle_scalar_field().empty(),"Assembly result did not display its scalar field");
        window.select_fem_result(AssemblyWorkspaceWindow::FemResultQuantity::Displacement);flush();
        check(window.state_->text().contains("0.03"),"Assembly GUI displacement disagrees with the analytical two-material bar");
        window.select_fem_result(AssemblyWorkspaceWindow::FemResultQuantity::VonMises);flush();
        check(window.state_->text().contains("10"),"Assembly GUI stress disagrees with analytical equilibrium");
        check(session.revision()==analysis_revision&&kernel::body_calculation_count.load()==calculations,"Assembly FEM analysis changed CAD or authored history");
        view->set_standard_view(viewer::StandardView::Isometric);flush();
        check(window.grab().save(qpath(directory/"assembly-fem-result.png")),"Assembly result screenshot failed");
        std::cout<<"Assembly GUI T10 mesh/solve: "<<timer.elapsed()<<" ms; analytical displacement 0.03 mm, stress 10 MPa; no CAD calculation\n";
        const auto* reusable_mesh=window.active_generated_fem_mesh();
        const auto original_material=workspace::material_data(window.workspace_,first.document_id);auto changed_material=original_material;
        changed_material.properties["YOUNG_MODULUS"]="2000";
        check(workspace::set_material_data(window.workspace_,first.document_id,changed_material),"Unsaved source material edit failed");
        check(window.active_generated_fem_mesh()==reusable_mesh&&!window.active_fem_deformation(),"Material edit did not retain the mesh and invalidate the solution");
        window.solve_fem_statics();window.select_fem_result(AssemblyWorkspaceWindow::FemResultQuantity::Displacement);flush();
        check(window.active_fem_deformation()&&window.state_->text().contains("0.02"),"Assembly solve ignored the unsaved Part material");
        check(workspace::set_material_data(window.workspace_,first.document_id,original_material),"Material restoration failed");
        window.solve_fem_statics();flush();
        window.show_fem_condition_properties(document::FemConditionKind::MeasurementPoint);flush();
        auto* point=dynamic_cast<FemConditionDialog*>(window.properties_dialog_);
        check(point&&point->assembly_targets()->active_input()&&point->assembly_targets()->values().empty(),"Measurement did not request its owning Body");
        tree_pick(left,false);point->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.properties_dialog_&&window.active_fem_deformation(),"Measurement changed the reusable solution or failed to commit");
        window.fem_show_extrema_=true;window.update_fem_result_markers();
        const auto local_deformation=*window.active_fem_deformation();const auto local_markers=view->result_markers();
        check(local_markers.size()>=2,"Assembly result extrema missing");
        session.document().save(model_path);
        auto top_model=assembly::AssemblyDocument::create_default();const auto top_path=directory/"assembly-fem-parent.asmz";
        window.workspace_.add_assembly(top_model,top_path);
        const auto peer=window.workspace_.insert_open_part(top_model.document_id,first.document_id,"Passive sibling");
        const auto group=window.workspace_.insert_open_assembly(top_model.document_id,model.document_id,"Analyzed subassembly");
        top_model=window.workspace_.open_assembly(top_model.document_id)->session.document();
        top_model.find_occurrence(peer)->placement.x=-10;top_model.find_occurrence(group)->placement={20,30,40,0,0,90};
        window.workspace_.open_assembly(top_model.document_id)->session.commit(top_model);top_model.save(top_path);
        check(window.open_document_path(qpath(top_path)),"Nested Assembly FEM fixture did not open");flush();
        const assembly::InstancePath nested{{group}};
        check(window.activate_occurrence_for_test(nested.encoded()),"Nested Assembly activation failed");flush();
        window.assembly_mode_button_->click();flush();window.assembly_fem_ids_.erase(model.document_id);
        window.fem_mode_button_->click();flush();
        check(window.active_fem_id()==study_id,"FEM mode failed to resume the nested study");
        check(window.active_fem_deformation(),"Nested Assembly activation lost its reusable calculation");
        window.show_fem_deformation_=true;window.preserve_view_on_refresh_=true;window.refresh_scene();flush();
        const auto range=view->result_mesh_range();
        check(range.first_triangle>0&&range.first_vertex>0&&range.triangle_count==local_deformation.triangles.size()/3&&range.vertex_count==local_deformation.vertices.size(),"Nested Assembly FEM result range is incorrect");
        for(std::size_t i=0;i<range.vertex_count;++i) {
            const auto p=local_deformation.vertices[i],actual=view->mesh().vertices.at(range.first_vertex+i);
            check(std::hypot(actual.x-(20-p.y),actual.y-(30+p.x),actual.z-(40+p.z))<1e-8,"Nested Assembly FEM used the wrong result frame");
        }
        const auto peer_path=assembly::InstancePath{{peer}}.encoded();
        check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& r){return r.instance_path==peer_path;}),"Nested Assembly FEM removed passive context");
        window.fem_probe_enabled_=true;window.update_fem_result_presentation();view->fit_all();flush();view->grabFramebuffer();
        const auto uploads=view->property("gpuMeshUploadCount");
        for(double factor:{0.,1.,2.,.5}) {
            view->set_result_deformation(factor,false);flush();view->grabFramebuffer();std::optional<viewer::MeshView::ResultHit> hit;
            for(int y=10;y<view->height()&&!hit;y+=8)for(int x=10;x<view->width()&&!hit;x+=8)hit=view->result_hit_at(QPointF(x,y));
            check(hit&&hit->triangle<range.triangle_count&&hit->node<range.vertex_count,"Nested Assembly FEM probe crossed its result domain");
        }
        check(view->property("gpuMeshUploadCount")==uploads&&kernel::body_calculation_count.load()==calculations,"Nested result animation rebuilt geometry");
        check(window.grab().save(qpath(directory/"assembly-fem-nested-result.png")),"Nested Assembly result screenshot failed");
        window.show_assembly_fem_properties(study_id);flush();dialog=current();check(dialog,"Nested Assembly study Properties missing");
        auto* nested_sources=source_table(dialog,"femStudySources");
        nested_sources->findChild<QTableWidget*>("femSources")->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();
        const auto nested_catalog=workspace::assembly_fem_published_bodies(window.workspace_,model.document_id);
        const auto selected_body=std::ranges::find(nested_catalog,left,&workspace::AssemblyFemPublishedBody::source);
        check(selected_body!=nested_catalog.end()&&!view->transient_edges().empty(),"Nested source inspection missing");
        check(view->transient_edges().front().points==selected_body->geometry->mesh.edges.front().points,"Source inspection applied the occurrence frame before the viewer");
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        window.fem_probe_enabled_=window.fem_show_extrema_=false;
        check(window.open_document_path(qpath(model_path)),"Cannot return to the analyzed Assembly");flush();window.activate_assembly_fem(study_id);flush();
        std::cout<<"Assembly GUI: unsaved material invalidation, single-Body measurement, nested result placement/passive context, probe domain and GPU mesh reuse passed\n";
#endif
        const QDir config(QFileInfo(window.application_settings_.base_config_path).absolutePath());
        for(const auto* language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
            std::cout<<"Assembly FEM language "<<language<<"\n";
            QTemporaryDir temporary(qpath(directory/"assembly-fem-language-XXXXXX"));check(temporary.isValid(),"Missing localization directory");
            QSettings ini(temporary.filePath("config.ini"),QSettings::IniFormat);ini.setValue("Application/Language",QString::fromLatin1(language));ini.setValue("Paths/Localization",config.filePath("localization"));ini.sync();
            const auto localized=ApplicationSettings::load(temporary.path());apply_application_translations(application,localized);
            window.show_assembly_fem_properties(study_id);flush();dialog=current();check(dialog,"Localized Assembly FEM Properties missing");
            check(dialog->findChild<QPushButton*>("femAddBond")->text()==localized.qt_translations.value("Add bonded connection"),"Bond command not translated");
            const auto* choices=source_table(dialog,"femStudySources")->findChild<QComboBox*>("femSourceSelectionMode");
            check(choices->itemText(0)==localized.qt_translations.value("Whole Part")&&choices->itemText(1)==localized.qt_translations.value("Individual Body"),"Assembly source choices not translated");
            tests::save_guide_snapshot(*dialog,language,"assembly-fem");
            check(window.grab().save(qpath(directory/(std::string("assembly-fem-dialog-")+language+".png"))),"Localized Assembly FEM screenshot failed");
            dialog->add_weld("probe",1,true,{},"S235JR",{},{});
            const auto* weld=dialog->findChild<QCheckBox*>("femWeldSelection");
            check(weld&&!weld->isEnabled()&&weld->text().contains(localized.qt_translations.value("Fillet weld"))&&
                weld->parentWidget()->findChild<QLabel*>()->text().contains(localized.qt_translations.value(
                    "The selected weld is unavailable. Repair it or clear it in the FEM study.")),
                "Missing localized FEM weld description");
            if(std::string_view(language)=="cs") {
                // Reopening the fixture above replaces its session. Do not
                // retain the earlier session reference across that operation.
                const auto before_theme=window.workspace_.open_assembly(model.document_id)->session.revision();auto appearance=localized;
                for(const auto* theme:{"light","dark","light"}) {
                    std::cout<<"Assembly FEM live theme "<<theme<<"\n";
                    appearance.theme=theme;apply_application_appearance(application,appearance);flush();
                    check(current()==dialog&&!choices->itemText(0).isEmpty(),"Live theme change replaced the Assembly FEM editor");
                    check(window.grab().save(qpath(directory/(std::string("assembly-fem-theme-")+theme+".png"))),"Assembly FEM theme screenshot failed");
                }
                check(window.workspace_.open_assembly(model.document_id)->session.revision()==before_theme&&kernel::body_calculation_count.load()==calculations,"Theme switching changed CAD or authored history");
            }
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        }
        std::cout<<"Assembly FEM GUI: whole Part/individual Body, View/Tree picks, required bond endpoints, independent inspection, Cancel/unchanged OK, middle confirmation, exact face targets, Undo/Redo, native reopen and seven languages passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Assembly FEM GUI: "<<error.what()<<'\n';return 1;}
}
}
