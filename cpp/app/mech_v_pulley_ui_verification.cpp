#include "assembly_workspace_window.hpp"
#include "console_ui_verification.hpp"
#include "primitive_properties_dialog.hpp"
#include "mech_v_pulley_parameter_panel.hpp"
#include "application_settings.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QAction>
#include <QDialogButtonBox>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTreeWidgetItemIterator>
#include <QTemporaryDir>
#include <QSettings>
#include <QDir>
#include <QScopeGuard>
#include <QEventLoop>
#include <QTimer>
#include <QElapsedTimer>
#include <iostream>

namespace zima::app {
int verify_mech_v_pulley_workspace_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    const auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* target,QPointF point,Qt::MouseButton button=Qt::LeftButton) {
        for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,point,QPointF(target->mapToGlobal(point.toPoint())),type==QEvent::MouseMove?Qt::NoButton:button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(target,&event);flush();
        }
    };
    const auto original=ApplicationSettings::load(QString::fromStdWString(directory.wstring()));
    const auto restore=qScopeGuard([&]{apply_application_translations(application,original);});
    try {
        for(const auto* language:{"cs","en","de","fr","ru"}) {
            QTemporaryDir configuration;QSettings ini(configuration.filePath("config.ini"),QSettings::IniFormat);
            ini.setValue("Application/Language",language);ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
            const auto settings=ApplicationSettings::load(configuration.path());apply_application_translations(application,settings);
            auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Pulley fixture");
            const auto origin_id=part.body_history.find(body)->origin().id;
            const auto file=directory/(std::string("pulley-")+language+".prtz");part.save(file);
            window.resize(1500,1050);window.show();check(window.open_document_path(QString::fromStdWString(file.wstring())),"Pulley GUI fixture did not open");flush();
            check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Pulley Body activation failed");flush();
            window.findChild<QAction*>("applicationModeAction9")->trigger();flush();
            auto* create=window.findChild<QAction*>("mechVPulleyAction");
            check(create&&create->isEnabled()&&!create->icon().isNull(),"Pulley action unavailable");
            check(create->text()==settings.qt_translations.value("V-belt pulley"),"Pulley action is not localized");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
            auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"Pulley workspace missing");
            const auto state=[&]{return window.execute_console_command("documents").data;};
            const auto editor=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("mechVPulleyPropertiesDialog"));};
            const auto save=[&]{window.findChild<QAction*>("saveDocumentAction")->trigger();flush();return document::PartDocument::load(file);};
            const auto baseline=state();auto calls=kernel::body_calculation_count.load();QElapsedTimer timer;timer.start();
            create->trigger();flush();auto* dialog=editor();check(dialog,"Pulley creation dialog missing");
            const auto open_ms=timer.elapsed();
            check(dialog->windowType()==Qt::SubWindow,"Pulley properties are not an internal window");
            check(dialog->windowTitle()==settings.qt_translations.value("V-belt pulley properties"),"Pulley title is not localized");
            check(!view->transient_edges().empty(),"Pulley creation has no preview");
            for(int profile=0;profile<4;++profile) {
                dialog->findChild<QDoubleSpinBox*>("pulley_datum_diameter")->setValue(350);
                dialog->findChild<QComboBox*>("pulley_profile")->setCurrentIndex(profile);
                dialog->findChild<QSpinBox*>("pulley_grooves")->setValue(profile+1);flush();
                check(!view->transient_edges().empty(),"Profile selection lost the pulley preview");
            }
            dialog->reject();flush();check(state()==baseline&&kernel::body_calculation_count==calls,"Pulley preview/Cancel changed the document or calculated material");
            // A preparation failure must use the same two-OK confirmation as
            // a kernel failure, including creation before any valid section.
            create->trigger();flush();dialog=editor();
            dialog->findChild<QDoubleSpinBox*>("pulley_bore_diameter")->setValue(1000);flush();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            check(editor()&&state()==baseline,"First failed pulley creation committed or closed Properties");
            dialog->reject();flush();check(state()==baseline,"Failed pulley creation Cancel changed the document");
            create->trigger();flush();dialog=editor();const auto failed_id=dialog->container_id();
            dialog->findChild<QDoubleSpinBox*>("pulley_bore_diameter")->setValue(1000);flush();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            calls=kernel::body_calculation_count.load();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            check(!editor()&&kernel::body_calculation_count==calls,"Second failed pulley creation recalculated or stayed open");
            check(save().reference_errors.contains(failed_id),"Failed pulley creation was not persisted as unresolved");
            window.findChild<QAction*>("undoAction")->trigger();flush();
            check(!save().find_container(failed_id),"Failed pulley creation did not undo in one transaction");
            const auto before_references=state();calls=kernel::body_calculation_count.load();
            create->trigger();flush();dialog=editor();
            for(int index=0;index<3;++index) {
                auto* table=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
                click(table->viewport(),table->visualItemRect(table->item(index,1)).center());
                const auto key=std::array{"origin:plane:xz","origin:plane:xy","origin:plane:yz"}[index];
                QTreeWidgetItem* plane=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==origin_id&&
                        (*it)->data(0,Qt::UserRole+5).toString()==key){plane=*it;break;}
                check(plane,"Pulley placement source plane missing");
                for(auto* parent=plane->parent();parent;parent=parent->parent())parent->setExpanded(true);
                tree->scrollToItem(plane);flush();click(tree->viewport(),tree->visualItemRect(plane).center());
                const auto pending=dialog->pending_value();
                check(pending.placement.references.size()>index&&pending.placement.references[index].semantic_key==key,
                    "Pulley individual plane entry lost its exact source");
            }
            check(dialog->set_inline_parameter_value("placement:reference_offset:0",12),"Pulley plane offset cannot be edited");flush();
            const auto placed=dialog->pending_value();
            check(std::abs(placed.placement.references.front().offset-12)<1e-9&&!view->transient_edges().empty(),
                "Pulley reference offset lost its authored value or preview");
            for(const auto* theme:{"light","dark"}) {
                auto themed=settings;themed.theme=theme;apply_application_appearance(application,themed);flush();
                check(dialog->pending_value()==placed,"Pulley theme change modified its pending definition");
            }
            apply_application_appearance(application,settings);flush();
            dialog->reject();flush();check(state()==before_references&&kernel::body_calculation_count==calls,
                "Pulley individual-reference preview or Cancel changed/calculated the document");
            create->trigger();flush();dialog=editor();
            auto* references=dialog->findChild<QTableWidget*>("primitiveReferenceTable");check(references,"Pulley shared placement missing");
            click(references->viewport(),references->visualItemRect(references->item(0,1)).center());
            QTreeWidgetItem* origin=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==origin_id){origin=*it;break;}
            check(origin,"Pulley Body Origin missing");for(auto* p=origin->parent();p;p=p->parent())p->setExpanded(true);
            tree->scrollToItem(origin);flush();click(tree->viewport(),tree->visualItemRect(origin).center());
            check(document::placement_references_use_whole_origin(dialog->pending_value().placement.references),"Pulley whole-Origin entry failed");
            dialog->set_reference_inspected(0,true);flush();dialog->clear_reference_highlights();flush();
            dialog->resize(dialog->width()+70,dialog->height()+100);flush();
            check(kernel::body_calculation_count==calls,"Pulley reference entry/inspection/resize calculated geometry");
            const auto feature_id=dialog->container_id();
            dialog->grab().save(QString::fromStdWString((directory/(std::string("pulley-properties-")+language+".png")).wstring()));
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            check(!editor(),"Pulley creation did not commit");auto saved=save();
            check(saved.find_container(feature_id)&&saved.reference_errors.empty(),"Pulley creation saved an unresolved definition");
            const auto row=[&]{for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature_id)return *it;return static_cast<QTreeWidgetItem*>(nullptr);};
            check(row(),"Pulley Tree row missing");
            window.show_tree_item_properties(row());flush();dialog=editor();check(dialog,"Pulley Properties cannot reopen");
            calls=kernel::body_calculation_count.load();const auto unchanged=state();timer.restart();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            const auto close_ms=timer.elapsed();
            check(!editor()&&state()==unchanged&&kernel::body_calculation_count==calls,"Unchanged pulley OK calculated or changed the document");
            for(double diameter:{110.,120.}) {
                window.show_tree_item_properties(row());flush();dialog=editor();check(dialog,"Pulley edit cannot reopen");
                check(dialog->set_inline_parameter_value("pulley_datum_diameter",diameter),"Pulley dimension is not editable");flush();
                click(view,{25,25},Qt::MiddleButton);check(editor(),"Short middle click committed pulley");
                QMouseEvent confirm(QEvent::MouseButtonDblClick,QPointF(25,25),QPointF(view->mapToGlobal(QPoint(25,25))),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
                QApplication::sendEvent(view,&confirm);flush();check(!editor(),"Middle double click did not commit pulley");
                check(save().find_container(feature_id)->mech_v_pulley.datum_diameter==diameter,"Edited pulley diameter did not persist");
            }
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().find_container(feature_id)->mech_v_pulley.datum_diameter==110,"Pulley GUI Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(save().find_container(feature_id)->mech_v_pulley.datum_diameter==120,"Pulley GUI Redo failed");
            view->fit_all();{QEventLoop loop;QTimer::singleShot(450,&loop,&QEventLoop::quit);loop.exec();}flush();click(view,{3,3});
            std::optional<QPointF> hit;
            for(int y=20;y<view->height()-20&&!hit;y+=5)for(int x=20;x<view->width()-20&&!hit;x+=5) {
                const auto candidates=view->selection_candidates_at({double(x),double(y)});
                if(!candidates.empty()&&candidates.front().owner_id==feature_id)hit=QPointF(x,y);
            }
            check(hit.has_value(),"Pulley cannot be selected in View");calls=kernel::body_calculation_count.load();const auto inspection=state();
            click(view,*hit);check(tree->currentItem()==row(),"Pulley selection did not synchronize Tree");
            const auto parameter=[&](const auto& dimension){return dimension.reference.owner_id==feature_id&&dimension.reference.semantic_key=="parameter:pulley_datum_diameter";};
            check(std::ranges::none_of(view->mesh().dimensions,parameter),"Single click exposed pulley dimensions");
            QMouseEvent inspect(QEvent::MouseButtonDblClick,*hit,QPointF(view->mapToGlobal(hit->toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(view,&inspect);flush();
            check(std::ranges::any_of(view->mesh().dimensions,parameter),"Double click omitted pulley dimensions");
            check(kernel::body_calculation_count==calls&&state()==inspection,"Pulley inspection changed the document");
            const auto& dimensions=view->mesh().dimensions;const auto dimension=std::ranges::find_if(dimensions,parameter);
            const viewer::ViewerCandidate candidate{viewer::CandidateKind::Dimension,0,static_cast<std::size_t>(dimension-dimensions.begin()),feature_id,dimension->reference.semantic_key,{}};
            const auto label=view->candidate_dimension_label_position(candidate);check(label.has_value(),"Pulley dimension label is unavailable");
            QMouseEvent edit(QEvent::MouseButtonDblClick,*label,QPointF(view->mapToGlobal(*label)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(view,&edit);flush();auto* field=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
            check(field&&field->isVisible(),"Pulley dimension click did not open value editor");field->setText("130");
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(field,&enter);flush();
            check(save().find_container(feature_id)->mech_v_pulley.datum_diameter==130,"Pulley View edit changed the wrong value");
            check(window.execute_console_command("regenerate").ok,"Pulley GUI regeneration failed");flush();
            check(save().reference_errors.empty(),"Pulley GUI regeneration left broken references");
            window.grab().save(QString::fromStdWString((directory/(std::string("pulley-result-")+language+".png")).wstring()));
            const auto valid=save();const auto valid_state=state();
            window.show_tree_item_properties(row());flush();dialog=editor();
            for(double invalid:{1000.,1001.}) {
                dialog->findChild<QDoubleSpinBox*>("pulley_bore_diameter")->setValue(invalid);flush();
                click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
                check(editor()&&state()==valid_state,"Changed failed pulley input reused the preceding acknowledgement");
            }
            dialog->reject();flush();check(state()==valid_state,"Failed pulley edit Cancel changed the document");
            window.show_tree_item_properties(row());flush();dialog=editor();
            dialog->findChild<QDoubleSpinBox*>("pulley_bore_diameter")->setValue(1000);flush();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            check(editor()&&state()==valid_state,"First failed pulley edit changed the source");
            calls=kernel::body_calculation_count.load();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            const auto failed=save();check(!editor()&&kernel::body_calculation_count==calls&&failed.reference_errors.contains(feature_id),
                "Second failed pulley edit did not save its unresolved definition without recalculation");
            check(failed.find_container(feature_id)->mech_v_pulley.section==valid.find_container(feature_id)->mech_v_pulley.section,
                "Failed pulley edit discarded the last valid section");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().find_container(feature_id)->mech_v_pulley==valid.find_container(feature_id)->mech_v_pulley,
                "Failed pulley edit Undo did not restore the valid definition");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(save().reference_errors.contains(feature_id),"Failed pulley edit Redo lost the unresolved definition");
            window.show_tree_item_properties(row());flush();dialog=editor();
            dialog->findChild<QDoubleSpinBox*>("pulley_bore_diameter")->setValue(20);flush();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            check(!editor()&&save().reference_errors.empty(),"Unresolved pulley could not be repaired in Properties");
            std::cout<<language<<" pulley GUI passed; create dialog "<<open_ms<<" ms; unchanged OK "<<close_ms<<" ms\n"<<std::flush;
        }
        // A transformed, two-level active Part keeps the complete Assembly as
        // passive context. Editing its source must not move either occurrence
        // or transfer feature ownership to an Assembly.
        {
            const auto part_file=directory/"pulley-ru.prtz";
            std::vector<kernel::BodyResult> cache;
            const auto part=document::PartDocument::load(part_file,&cache);
            const auto feature=std::ranges::find_if(part.history,[](const auto& value){return value.feature_kind==document::FeatureKind::MechVPulley;});
            check(feature!=part.history.end(),"Nested pulley fixture has no feature");
            const auto feature_id=feature->id;
            workspace::Workspace fixture;fixture.add_part(part,cache,part_file);
            auto inner=assembly::AssemblyDocument::create_default();const auto inner_file=directory/"pulley-inner.asmz";
            fixture.add_assembly(inner,inner_file);
            const auto leaf=fixture.insert_open_part(inner.document_id,part.document_id,"Pulley");
            inner=fixture.open_assembly(inner.document_id)->session.document();
            inner.find_occurrence(leaf)->placement={20,30,40,0,0,90};
            fixture.open_assembly(inner.document_id)->session.commit(inner);inner.save(inner_file);
            auto root=assembly::AssemblyDocument::create_default();const auto root_file=directory/"pulley-root.asmz";
            fixture.add_assembly(root,root_file);
            const auto outer=fixture.insert_open_assembly(root.document_id,inner.document_id,"Subassembly");
            const auto passive=fixture.insert_open_part(root.document_id,part.document_id,"Passive source occurrence");
            root=fixture.open_assembly(root.document_id)->session.document();
            root.find_occurrence(outer)->placement={10,200,30,90,0,0};
            root.find_occurrence(passive)->placement={250,0,0,0,0,0};root.save(root_file);
            const auto path=assembly::InstancePath{{outer,leaf}}.encoded();
            const auto passive_path=assembly::InstancePath{{passive}}.encoded();
            check(window.open_document_path(QString::fromStdWString(root_file.wstring())),"Nested pulley Assembly did not open");flush();
            check(window.activate_occurrence_for_test(path),"Nested pulley Part could not activate");flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            const auto context=[&]{
                for(const auto& occurrence:{path,passive_path})check(std::ranges::any_of(view->mesh().triangle_references,
                    [&](const auto& ref){return ref.instance_path==occurrence;}),"Nested pulley editing lost Assembly context");
            };
            const auto row=[&]{for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature_id&&
                   (*it)->data(0,Qt::UserRole+1).toString().toStdString()==path)return *it;
                return static_cast<QTreeWidgetItem*>(nullptr);};
            const auto editor=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("mechVPulleyPropertiesDialog"));};
            check(row(),"Nested pulley Tree feature missing");context();
            const auto camera=view->camera_state();const auto calls=kernel::body_calculation_count.load();
            const auto state=window.execute_console_command("documents").data;
            window.show_tree_item_properties(row());flush();auto* dialog=editor();check(dialog,"Nested pulley Properties unavailable");
            check(dialog->set_inline_parameter_value("pulley_datum_diameter",140),"Nested pulley draft edit failed");flush();
            check(!view->transient_edges().empty(),"Nested pulley draft preview missing");
            dialog->reject();flush();context();
            check(window.execute_console_command("documents").data==state&&kernel::body_calculation_count==calls&&view->camera_state()==camera,
                "Nested pulley Cancel changed the source, camera or calculated geometry");
            check(document::PartDocument::load(part_file).serialized()==part.serialized(),"Nested pulley preview wrote its source");
            window.show_tree_item_properties(row());flush();dialog=editor();
            check(dialog->set_inline_parameter_value("pulley_datum_diameter",140),"Nested pulley value edit failed");flush();
            click(dialog->buttons()->button(QDialogButtonBox::Ok),dialog->buttons()->button(QDialogButtonBox::Ok)->rect().center());
            check(!editor(),"Nested pulley changed OK did not commit");context();
            window.findChild<QAction*>("undoAction")->trigger();flush();context();
            window.show_tree_item_properties(row());flush();dialog=editor();
            check(dialog&&dialog->pending_value().mech_v_pulley.datum_diameter==130,"Nested pulley Undo changed the wrong owner");
            dialog->reject();flush();
            window.findChild<QAction*>("redoAction")->trigger();flush();context();
            window.show_tree_item_properties(row());flush();dialog=editor();
            check(dialog&&dialog->pending_value().mech_v_pulley.datum_diameter==140,"Nested pulley Redo lost its source edit");
            dialog->reject();flush();
            check(window.open_component_source(path),"Nested pulley source could not open separately");flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved=document::PartDocument::load(part_file);
            check(saved.find_container(feature_id)->mech_v_pulley.datum_diameter==140&&saved.reference_errors.empty(),
                "Nested pulley source edit did not persist");
            check(assembly::AssemblyDocument::load(inner_file).serialized()==inner.serialized()&&
                assembly::AssemblyDocument::load(root_file).serialized()==root.serialized(),"Nested pulley edit rewrote its owning Assemblies");
            std::cout<<"Nested pulley source editing, passive context, Cancel, Undo/Redo and persistence passed\n"<<std::flush;
        }
        return 0;
    }catch(const std::exception& error){window.grab().save(QString::fromStdWString((directory/"pulley-gui-failure.png").wstring()));std::cerr<<error.what()<<'\n';return 1;}
}
}
