#include "assembly_workspace_window.hpp"
#include "file_manager_tab.hpp"
#include "component_file_dialog.hpp"
#include "frame_regeneration.hpp"
#include "derived_copy_dialog.hpp"
#include <zima/workspace/frame_layout.hpp>
#include <zima/workspace/frame_source_stamp.hpp>
#include <zima/workspace/file_rename_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/assembly/gear_alignment.hpp>
#include "../tests/gear_alignment_fixture.hpp"
#include <zima/document/component_source.hpp>
#include "resource_icon.hpp"
#include "console_ui_verification.hpp"
#include "application_settings.hpp"
#include "directory_metadata.hpp"
#include "thumbnail_image.hpp"
#include "section_properties_dialog.hpp"
#include "mechanism_motion_controller.hpp"
#include "mechanism_definition_dialog.hpp"
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QTableWidget>
#include <QHeaderView>
#include <QDoubleSpinBox>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QSlider>
#include <QTabBar>
#include "mechanism_graph.hpp"
#include <QComboBox>
#include <QCheckBox>
#include "../tests/planar_motion_fixture.hpp"
#include "../tests/pitch_motion_fixture.hpp"
#include "component_properties_dialog.hpp"
#include "motion_program_dialog.hpp"
#include <zima/assembly/component_positions.hpp>
#include "document_tools_dialogs.hpp"
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/save_properties.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QTimer>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLabel>
#include <QLineF>
#include <QQuaternion>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>

namespace zima::app {
int verify_assembly_modes_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto original=ApplicationSettings::load(QDir::currentPath());
    const auto restore=qScopeGuard([&]{apply_application_translations(application,original);apply_application_appearance(application,original);});
    try {
        if(const auto fixture=qEnvironmentVariable("ZIMA_VERIFY_TREE_FIXTURE");!fixture.isEmpty()){
            QTimer messages;
            QObject::connect(&messages,&QTimer::timeout,[]{
                if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                    std::cerr<<box->text().toStdString()<<std::endl;
                    box->reject();
                }
            });
            messages.start(100);
            window.resize(1500,1000);window.show();flush();
            auto path=fixture;
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TREE_WIDE")){
                const auto nested=assembly::AssemblyDocument::load(fixture.toStdWString());
                auto parent=assembly::AssemblyDocument::create_default();
                for(int i=0;i<50;++i){
                    auto group=assembly::AssemblyDocument::create_assembly_occurrence("Repeated",nested.document_id,
                        fixture.toStdWString(),nested);
                    group.placement.x=i*5000.;parent.components.push_back(std::move(group));
                }
                const auto file=directory/"wide.asmz";parent.save(file);path=QString::fromStdWString(file.wstring());
            }
            QElapsedTimer timer;timer.start();
            check(window.open_document_path(path),"Tree fixture failed to open");
            flush();
            std::cout<<"Assembly open (hidden) ms="<<timer.nsecsElapsed()/1.e6<<std::endl;
            const auto calls=kernel::body_calculation_count.load();
            for(int i=0;i<5;++i){
                timer.restart();
                window.refresh_scene({},true,[]{return true;});
                flush();
                const double elapsed=timer.nsecsElapsed()/1.e6;
                int rows=0;
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it)++rows;
                std::cout<<"Assembly refresh rows="<<rows<<" ms="<<elapsed<<std::endl;
            }
            check(calls==kernel::body_calculation_count.load(),"Tree refresh calculated geometry");
            if(const auto kind=qEnvironmentVariable("ZIMA_VERIFY_TREE_BROWSE");!kind.isEmpty()){
                QTreeWidgetItem *part=nullptr,*group=nullptr;
                const auto active=window.workspace_.active_document_id();
                const auto rev=window.workspace_.open_assembly(active)->session.revision();
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it){
                    if((*it)->data(0,Qt::UserRole+3)=="part-occurrence")part=*it;
                    if((*it)->data(0,Qt::UserRole+3)=="occurrence-operations")group=*it;
                }
                check(part&&group,"Missing passive part or subassembly");
                timer.restart();
                part->setExpanded(true);group->setExpanded(true);flush();
                const int parts=part->childCount(),groups=group->childCount();
                std::cout<<"Passive open ms="<<timer.nsecsElapsed()/1.e6<<" part="<<parts<<" subassembly="<<groups<<std::endl;
                part->setExpanded(false);group->setExpanded(false);
                part->setExpanded(true);group->setExpanded(true);flush();
                check(parts==part->childCount()&&groups==group->childCount()&&parts>1&&groups>0,"History missing or duplicated");
                QTreeWidgetItem* entry=nullptr;
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3).toString()=="passive-"+kind)entry=*it;
                check(entry,"No browsable feature");
                const auto path=entry->data(0,Qt::UserRole+1).toString().toStdString();
                const auto id=entry->data(0,Qt::UserRole+2).toString().toStdString();
                window.tree_->setCurrentItem(entry);flush();
                check(window.workspace_.active_document_id()==active&&calls==kernel::body_calculation_count.load()&&
                    window.workspace_.open_assembly(active)->session.revision()==rev,"Browsing changed the model");
                for(auto* row=entry->parent();row;row=row->parent())row->setExpanded(true);
                window.tree_->scrollToItem(entry);flush();
                bool chosen=false;
                QTimer drive;
                QObject::connect(&drive,&QTimer::timeout,&window,[&]{
                    auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                    if(!menu||chosen)return;
                    for(auto* action:menu->actions())if(action->objectName()=="editOccurrenceHistory"){
                        chosen=true;menu->setActiveAction(action);
                        QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                        QApplication::sendEvent(menu,&enter);return;
                    }
                    menu->close();
                });
                drive.start(10);
                window.tree_->customContextMenuRequested(window.tree_->visualItemRect(entry).center());
                drive.stop();flush();
                check(chosen,"Missing passive edit action");
                check(window.workspace_.active_document_id()==id&&window.workspace_.active_occurrence_path()==path,
                    "Wrong active occurrence");
                check(window.properties_dialog_||window.tree_edit_dialog_||!window.active_sketch_id_.empty(),"No editor");
                std::cout<<"History activation and editor passed"<<std::endl;
                if(window.properties_dialog_)window.properties_dialog_->close();
            }
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_LAYOUT")) {
#include "frame_layout_ui_verification.inc"
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_GEAR_ALIGNMENT")) {
#include "gear_alignment_ui_verification.inc"
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_POSITIONS_ONLY")) {
            std::filesystem::create_directories(directory);
            window.resize(1500,1000);window.show();flush();
            for(const auto* language:{"cs","en","de","fr","ru","it","pl"}) {
                QTemporaryDir dir;check(dir.isValid(),"Missing isolated language settings");
                QSettings ini(dir.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",QString::fromLatin1(language));
                ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                const auto settings=ApplicationSettings::load(dir.path());
                apply_application_translations(application,settings);
                assembly::PartOccurrence slide;slide.name="Slide";slide.occurrence_id=kernel::make_stable_id();
                assembly::ComponentPlacementReference mate;
                mate.component_reference.owner_id=slide.occurrence_id;
                mate.component_reference.semantic_key="origin:xy";
                mate.target_reference.owner_id="frame";
                mate.target_reference.semantic_key="origin:xy";
                slide.placement_references.push_back(mate);
                int commits=0;
                auto* editor=new ComponentPropertiesDialog(slide,[&](auto value){slide=std::move(value);++commits;},&window);
                editor->show();flush();
                auto* choice=editor->findChild<QTabBar*>("componentPosition");
                auto* addTab=editor->findChild<QToolButton*>("componentPositionAdd");
                check(choice&&choice->count()==1&&choice->tabText(0)=="01"&&!choice->tabsClosable()&&
                      addTab&&addTab->isVisible()&&addTab->toolTip()==settings.qt_translations.value("Add a position without mates"),
                      "Initial position controls unavailable");
                const auto check_tabs=[&](const char* capture){
                    flush();
                    const auto last=choice->tabRect(choice->count()-1);
                    const int gap=addTab->x()-choice->x()-last.right()-1;
                    check(last.width()>=96&&last.height()>=36&&gap>=0&&gap<=8&&addTab->height()>=36,
                          "Position tabs or add button are hard to target");
                    if(QString::fromLatin1(language)=="cs"){
                        const auto path=QString::fromStdWString((directory/capture).wstring());
                        check(editor->grab().save(path),"Position screenshot missing");
                        const auto strip=choice->geometry().united(addTab->geometry()).adjusted(-4,-4,4,4);
                        check(choice->parentWidget()->grab(strip).save(QString::fromStdWString((directory/(std::string("detail-")+capture)).wstring())),
                              "Position tab detail missing");
                    }
                };
                const auto check_last=[&]{
                    auto* close=qobject_cast<QPushButton*>(choice->tabButton(0,QTabBar::RightSide));
                    check(close&&close->isVisible()&&!close->isEnabled()&&
                          choice->tabRect(0).contains(close->geometry())&&choice->rect().contains(close->geometry())&&
                          close->toolTip()==settings.qt_translations.value("This item cannot be removed."),
                          "The only position must have a disabled close button");
                    close->click();
                    check(choice->count()==1&&choice->tabText(0)=="01","Removed the last position");
                };
                check_last();
                check_tabs("position-single.png");
                addTab->click();
                check(choice->count()==2&&choice->tabText(1)=="02"&&choice->currentIndex()==1&&
                      choice->tabButton(0,QTabBar::RightSide)->isEnabled(),"Missing new tab or disabled first tab");
                check(editor->placement_references().empty(),"New position inherited mates");
                auto secondMate=mate;
                secondMate.id=kernel::make_stable_id();
                secondMate.target_reference.semantic_key="origin:yz";
                secondMate.offset=35;
                editor->set_placement_references({secondMate});
                editor->set_pending_placement({35,0,0,0,0,30});
                choice->customContextMenuRequested(choice->tabRect(1).center());flush();
                auto* duplicate=choice->findChild<QMenu*>();
                check(duplicate&&duplicate->actions().first()->text()==settings.qt_translations.value("Duplicate position with mates"),"Duplicate menu missing");
                duplicate->actions().first()->trigger();duplicate->close();flush();
                const auto id=choice->tabData(2);
                check(choice->count()==3&&choice->currentIndex()==2&&choice->tabText(2)=="03"&&
                      id!=choice->tabData(1)&&editor->pending_value().placement.x==35&&commits==0,"Invalid copy");
                check(editor->placement_references().size()==1&&editor->placement_references().front()==secondMate,
                    "Duplicate did not retain the selected mate");
                check_tabs("position-tabs.png");
                const auto remove_tab=[&](int i){
                    auto* close=qobject_cast<QPushButton*>(choice->tabButton(i,QTabBar::RightSide));
                    check(close&&close->isEnabled()&&close->isVisible()&&close->width()>=26&&close->height()>=22&&
                          close->toolTip()==settings.qt_translations.value("Delete position and its mates")&&
                          choice->tabRect(i).contains(close->geometry()),"Missing position close button");
                    close->click();flush();
                };
                remove_tab(1);
                check(choice->count()==2&&choice->tabData(1)==id&&choice->tabText(1)=="03"&&
                      ComponentPropertiesDialog::position_status(editor->pending_value())==settings.qt_translations.value("Poloha")+" = 03",
                      "Removing middle tab changed identity or caption");
                choice->setCurrentIndex(0);
                check(editor->pending_value().placement.x==0&&editor->placement_references()==slide.placement_references,
                    "Position or its original references not recalled in editor");
                editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(commits==1&&slide.positions.size()==2&&slide.positions.back().placement.x==35&&
                    slide.active_position_id==slide.positions.front().id,"Component OK lost positions");
                editor=new ComponentPropertiesDialog(slide,[&](auto){++commits;},&window);
                editor->show();flush();
                choice=editor->findChild<QTabBar*>("componentPosition");
                check(choice->currentIndex()==0,"Wrong position after reopening");
                choice->setCurrentIndex(1);
                check(editor->pending_value().placement.rotation_z==30,"Rotation lost on recall");
                remove_tab(1);
                check_last();
                if(QString::fromLatin1(language)=="cs"){
                    addTab=editor->findChild<QToolButton*>("componentPositionAdd");
                    for(int i=1;i<12;++i)addTab->click();
                    flush();
                    check(choice->count()==12&&choice->currentIndex()==11&&
                          choice->rect().contains(choice->tabRect(11).center())&&
                          editor->rect().contains(addTab->geometry()),"Position tab overflow");
                    remove_tab(11);
                    check(choice->currentIndex()==10&&choice->tabText(10)=="11","Overflow position removal");
                }
                editor->reject();flush();
                check(commits==1&&slide.positions.size()==2,"Cancel changed saved positions");
                workspace::FamilyReference ref{{"position",slide.occurrence_id,"position"},slide.name,slide.name,{}};
                for(const auto& p:slide.positions)ref.positions.emplace_back(p.id,p.name);
                document::FamilyTable table;table.instances.push_back({"Working",{}});
                DocumentToolData data;data.family_table=document::serialize_family_table(table);
                auto* family=new FamilyTableDialog("Base",data,[&](auto v){data=std::move(v);},settings,&window);
                family->set_references({ref});family->show();flush();
                auto* add=family->findChild<QPushButton*>("familyAddPosition");
                check(add&&add->isVisible()&&add->text()==settings.qt_translations.value("Add component position")&&
                    add->menu()->actions().size()==1,"Missing position action");
                add->menu()->actions().front()->trigger();flush();
                const auto check_grid=[&](QTableWidget* grid,const char* capture){
                    check(grid&&grid->showGrid()&&grid->gridStyle()==Qt::SolidLine,"Missing Family Table grid");
                    if(QString::fromLatin1(language)!="cs")return;
                    const auto shot=grid->viewport()->grab();
                    check(shot.save(QString::fromStdWString((directory/capture).wstring())),"Family grid screenshot missing");
                    // Sample both dividers next to empty space in the variant-name column.
                    const auto image=shot.toImage();
                    const auto ratio=shot.devicePixelRatio();
                    const int x=qRound((grid->columnViewportPosition(1)+grid->columnWidth(1)-1)*ratio);
                    const int y=qRound((grid->rowViewportPosition(0)+grid->rowHeight(0)-1)*ratio);
                    check(x>=12&&y>=12&&x+2<image.width()&&y+2<image.height(),"Clipped Family cells");
                    const int background=qGray(image.pixel(x-10,y-10));
                    int horizontal=0,vertical=0;
                    for(int i=-2;i<=2;++i){
                        horizontal=std::max(horizontal,std::abs(qGray(image.pixel(x-10,y+i))-background));
                        vertical=std::max(vertical,std::abs(qGray(image.pixel(x+i,y-10))-background));
                    }
                    check(horizontal>=30&&vertical>=30,"Indistinct Family row or column lines");
                };
                auto* grid=family->findChild<QTableWidget*>("familyTableTable");
                check_grid(grid,"family-grid.png");
                auto* cell=qobject_cast<QComboBox*>(grid->cellWidget(1,4));
                check(cell&&cell->count()==3&&cell->itemText(0)==settings.qt_translations.value("Base position")&&
                    cell->itemText(2)=="03","Family position choices lost");
                cell->setCurrentIndex(2);
                check(grid->item(1,4)->text()==id.toString(),"Changed combo did not update native position");
                family->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                table=document::parse_family_table(data.family_table);
                check(table.columns.size()==1&&table.instances.size()==1&&table.bindings.begin()->second==ref.binding&&
                    table.instances.front().values.at(table.columns.front())==slide.positions.back().id,
                    "Family dialog did not store position identity");
                family=new FamilyTableDialog("Base",data,[&](auto){++commits;},settings,&window);
                family->set_references({ref});family->show();flush();
                grid=family->findChild<QTableWidget*>("familyTableTable");
                cell=qobject_cast<QComboBox*>(grid->cellWidget(1,4));
                check(cell&&cell->currentText()=="03","Wrong selection after reopening Family Table");
                cell->setCurrentIndex(0);
                check(cell->currentText().isEmpty()&&grid->item(1,4)->text().isEmpty()&&grid->rowCount()==3,
                    "Inheritance created a phantom Family row");
                family->reject();flush();
                auto policy_settings=settings;
                const auto root=dir.filePath("catalogue");
                check(QDir().mkpath(root+"/project"),"Missing catalogue fixture");
                policy_settings.file_manager.sources.push_back({"library","Library",root,root,true,true,false});
                policy_settings.file_manager.sources.push_back({"local","Local",root+"/project",root+"/project",true,false,false});
                const auto policy=part_library_policy(policy_settings);
                const auto blocked=[&](const QString& name){return policy(std::filesystem::u8path(name.toStdString()));};
                check(blocked(root+"/EXAMPLE.PRTZ")==settings.text("Read only","Read only").toStdString()&&
                      blocked(root+"/project/example.prtz").empty()&&blocked(root+"-copy/example.prtz").empty()&&
                      blocked(root+"/example.asmz").empty(),"Incorrect library protection scope");
                policy_settings.file_manager.sources.back().part_library=true;
                policy_settings.file_manager.sources.back().enabled=false;
                policy_settings.file_manager.sources.push_back({"override","Override",root+"/project",root+"/project",true,false,false});
                policy_settings.base_config_path=dir.filePath("factory/config.ini");
                const auto strict=part_library_policy(policy_settings);
                check(!strict(std::filesystem::u8path((root+"/project/stock.prtz").toStdString())).empty()&&
                    !strict(std::filesystem::u8path(dir.filePath("factory/lib/02-ENGINEERING-TABLES/stock.PRTZ").toStdString())).empty()&&
                    !file_manager_can_write(policy_settings,root,root+"/project"),
                    "A hidden library or the factory root was unlocked by a writable alias");
                const auto before_read=commits;
                family=new FamilyTableDialog("Base",data,[&](auto){++commits;},settings,&window,true);
                family->set_references({ref});family->show();flush();
                grid=family->findChild<QTableWidget*>("familyTableTable");
                check_grid(grid,"family-grid-read-only.png");
                check(grid->rowCount()==2&&grid->editTriggers()==QAbstractItemView::NoEditTriggers&&
                      !grid->cellWidget(1,4)->isEnabled()&&!grid->item(1,2)->flags().testFlag(Qt::ItemIsUserCheckable),
                      "Read-only Family Table exposes edits");
                std::string opened;
                family->open_instance=[&](const std::string& value){opened=value;};
                auto* open=family->findChild<QToolButton*>("tableRowOpen1");
                check(open&&open->isEnabled(),"Read-only Family row cannot open");
                open->click();flush();
                check(commits==before_read&&opened=="Working","Read-only Family selection changed the table");
                assembly::AssemblyDocument program_doc=assembly::AssemblyDocument::create_default();
                program_doc.components.push_back(slide);
                auto tool=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);
                tool.name="Tool";
                tool.references.push_back({assembly::InstancePath{}.child(slide.occurrence_id).encoded(),"slide:origin","origin:point"});
                auto target=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);
                target.name="A";
                program_doc.constructions={tool,target};
                assembly::PlanarMechanismDefinition def;
                def.kinematics=assembly::MechanismKinematics::Spatial;
                def.components.push_back({slide.occurrence_id,false,false});
                auto* empty=make_motion_program_dialog(&window,assembly::AssemblyDocument::create_default(),def,[&](auto){++commits;});
                empty->show();flush();
                check(!empty->buttons()->button(QDialogButtonBox::Ok)->isEnabled()&&
                    !empty->findChild<QPushButton*>("programAdd")->isEnabled(),"Empty program allowed confirmation without a tracked point");
                if(QString::fromLatin1(language)=="cs")
                    check(empty->grab().save(QString::fromStdWString((directory/"motion-empty.png").wstring())),"Missing empty program screenshot");
                empty->reject();flush();
                auto* program=make_motion_program_dialog(&window,program_doc,def,[&](auto v){def.program=std::move(v);});
                program->show();flush();
                auto* add_step=program->findChild<QPushButton*>("programAdd");
                check(add_step&&add_step->isVisible()&&add_step->text()==settings.qt_translations.value("Add step"),"Missing localized program editor");
                auto* steps=program->findChild<QTableWidget*>("programSteps");
                auto* ok=program->buttons()->button(QDialogButtonBox::Ok);
                check(steps&&steps->rowCount()==0&&!ok->isEnabled(),"New empty program allowed confirmation");
                add_step->click();flush();
                check(steps->rowCount()==1&&ok->isEnabled(),"Adding a step did not enable confirmation");
                const int height=steps->viewport()->height(),row_height=steps->rowHeight(0);
                const auto top=steps->mapTo(program,QPoint{}).y();
                const int gap=ok->mapTo(program,QPoint{}).y()-top-steps->height();
                check(height>=8*row_height&&gap>=0&&gap<=add_step->height()+32,"Program table too small or detached from confirmation");
                program->resize(program->width(),program->height()+120);flush();
                check(steps->viewport()->height()==height+120&&steps->rowHeight(0)==row_height&&
                    steps->mapTo(program,QPoint{}).y()==top&&ok->mapTo(program,QPoint{}).y()==top+steps->height()+gap,
                    "Program resize should grow the table and keep confirmation below it");
                program->findChild<QPushButton*>("programRemove")->click();
                check(steps->rowCount()==0&&!ok->isEnabled(),"Removing the only draft step left confirmation enabled");
                add_step->click();
                auto* destinations=program->findChild<QComboBox*>("programTarget");
                check(destinations->count()==3,"Missing tracked positions");
                destinations->setCurrentIndex(2);
                check(!def.program,"Program committed a draft");
                program->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(def.program&&def.program->steps[0].target_id=="position:"+slide.positions.back().id,"Wrong program target");
                program=make_motion_program_dialog(&window,program_doc,def,[&](auto){++commits;});
                program->show();flush();
                check(program->findChild<QComboBox*>("programTarget")->currentIndex()==2,"Program target lost on edit");
                program->findChild<QPushButton*>("programRemove")->click();
                check(program->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Cannot clear an existing program");
                program->reject();flush();
                check(commits==1&&def.program.has_value(),"Cancel published edits");
                program=make_motion_program_dialog(&window,program_doc,def,[&](auto v){def.program=std::move(v);});
                program->show();flush();
                program->findChild<QPushButton*>("programRemove")->click();
                program->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!def.program,"Clearing the saved program did not remove it");
            }
            apply_application_translations(application,original);
            std::filesystem::create_directories(directory);
        }
        if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_SPHERICAL_EXAMPLE");!file.isEmpty()){
            window.resize(1280,860);window.show();flush();
            const auto native=assembly::AssemblyDocument::load(std::filesystem::path(file.toStdWString()));
            check(window.open_document_path(file),"Cannot open spherical example");flush();
            auto* owner=window.workspace_.open_assembly(native.document_id);
            check(owner&&native.mechanisms.size()==1&&native.components.size()==8,"Missing spherical assembly");
            const auto& m=native.mechanisms.front();
            const auto revision=owner->session.revision();
            const auto calls=kernel::body_calculation_count.load();
            auto* mode=window.findChild<QToolButton*>("mechanismsModeButton");
            check(mode&&mode->isEnabled(),"Mechanisms mode unavailable");
            mode->click();flush();
            auto* prepare=window.findChild<QAction*>("prepareMechanismAction");
            check(window.selected_mechanism_id()==m.id&&prepare&&prepare->isEnabled(),"Spherical preparation unavailable");
            prepare->trigger();flush();
            auto* motion=window.mechanism_controller(m.id);
            check(motion&&motion->active(),"Spherical motion did not prepare");
            auto* motor=window.findChild<QAction*>("mechanismPlayerAction");
            check(motor&&motor->isEnabled(),"Spherical motor unavailable");
            window.viewer_->set_camera_frame({220,-440,270},{-155,465,-210},{0,0,1},
                                               viewer::ProjectionMode::Orthographic,270,45);flush();
            const auto frame=window.viewer_->grabFramebuffer();
            motor->trigger();flush();
            auto* player=window.properties_dialog_;
            check(player&&player->findChild<QAction*>("mechanismPlayerPlayAction"),"Missing spherical player");
            player->findChild<QAction*>("mechanismPlayerPlayAction")->trigger();
            check(motion->motor_running(),"Spherical motor did not start");
            const auto coordinate=[&](int i){return motion->joint_coordinate(m.joints.at(i).id).value();};
            const auto prefix=qEnvironmentVariable("ZIMA_SPHERICAL_CAPTURE");
            double travel=0;
            for(int i=1;i<=180;++i){
                const double t=i/30.;
                check(motion->advance_motor(t),"Spherical motor stopped");
                check(std::abs(coordinate(0)-t*m.drive_speed)<1e-8,"Drive angle mismatch");
                travel=std::max(travel,std::abs(coordinate(3)));
                if(i==91)check(window.viewer_->grabFramebuffer()!=frame,"Spherical motor did not visibly move");
                if(!prefix.isEmpty()&&(i==1||i==91)){
                    check(window.grab().save(prefix+QString::number(i)+".png"),"Capture failed");
                }
            }
            player->findChild<QAction*>("mechanismPlayerPauseAction")->trigger();
            player->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(travel>.3&&std::abs(coordinate(3))<1e-8,"Rocker did not return");
            motion->reset();flush();
            check(std::abs(coordinate(0))<1e-10,"Crank did not reset");
            check(owner->session.revision()==revision&&kernel::body_calculation_count.load()==calls,
                  "Spherical motion changed Assembly history or recalculated material");
            return 0;
        }
        if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_CAM_EXAMPLE");!file.isEmpty()) {
            window.resize(1400,950);window.show();flush();
            const auto native=assembly::AssemblyDocument::load(std::filesystem::path(file.toStdWString()));
            check(window.open_document_path(file),"Cam example did not open");flush();
            auto* owner=window.workspace_.open_assembly(native.document_id);
            check(owner&&native.mechanisms.size()==1,"Cam assembly unavailable");
            const auto& m=native.mechanisms.front();
            window.activate_mechanism(m.id);flush();
            const auto generation=owner->session.revision();
            auto* follow=window.findChild<QAction*>("mechanismFollowerAction");
            check(follow&&follow->isEnabled(),"Missing point-on-path command");
            follow->trigger();flush();
            auto* editor=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
            check(editor&&m.follower&&editor->pending.follower==m.follower,"Cannot inspect cam attachment");
            auto* kind=editor->findChild<QComboBox*>("followerContact");
            auto* radius=editor->findChild<QDoubleSpinBox*>("followerRollerRadius");
            const bool roller=m.follower->contact==assembly::FollowerContact::Roller;
            check(kind&&kind->isVisible()&&kind->currentData().toInt()==int(m.follower->contact)&&
                radius&&radius->isVisible()==roller&&(!roller||radius->value()==m.follower->roller_radius),
                "Incorrect follower controls");
            kind->setCurrentIndex(1);radius->setValue(3.75);flush();
            check(radius->isVisible()&&editor->pending.follower->contact==assembly::FollowerContact::Roller&&
                editor->pending.follower->roller_radius==3.75,"Roller radius not applied");
            kind->setCurrentIndex(2);flush();
            check(!radius->isVisible()&&editor->pending.follower->contact==assembly::FollowerContact::Flat&&
                !editor->pending.follower->roller_radius,"Flat follower retained a radius");
            editor->reject();flush();
            if(roller)for(const auto* language:{"cs","en","de","fr","ru","it","pl"}) {
                QTemporaryDir dir;check(dir.isValid(),"Missing isolated language settings");
                QSettings ini(dir.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",QString::fromLatin1(language));
                ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                auto settings=ApplicationSettings::load(dir.path());
                apply_application_translations(application,settings);
                follow->trigger();flush();
                editor=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
                check(editor,"Cannot reopen localized follower editor");
                kind=editor->findChild<QComboBox*>("followerContact");
                check(kind&&kind->count()==3&&kind->currentIndex()==1,"Localized follower type unavailable");
                int item=0;
                for(const auto* key:{"Point follower","Roller follower","Flat follower"})
                    check(kind->itemText(item++)==settings.qt_translations.value(key),"Follower translation mismatch");
                for(const auto* key:{"Follower type","Roller radius","Select the roller centre.",
                       "Select a point on the flat face perpendicular to the slide axis.",
                       "Select a closed planar profile on a carrier. Place the follower in contact before preparing motion.",
                       "Model axes (1 → 2)","ΔX: %1   ΔY: %2   ΔZ: %3"})
                    check(settings.qt_translations.contains(key)&&QObject::tr(key)==settings.qt_translations.value(key),
                          "Missing contact or measurement translation");
                editor->reject();flush();
            }
            auto* motion=window.mechanism_controller(m.id);
            check(motion,"Cam controller unavailable");
            motion->prepare();flush();
            if(!motion->active())std::cout<<motion->status().toStdString()<<std::endl;
            if(!m.flexibility.empty()){
                auto* view=window.viewer_;
                check(motion->active()&&!motion->joint_controls().empty(),"Missing valve train controls");
                for(auto mode:{viewer::ProjectionMode::Orthographic,viewer::ProjectionMode::Perspective}){
                    view->set_camera_frame({0,0,250},{0,0,-1},{0,1,0},mode,180,45);flush();
                    const QPointF center{view->width()/2.,view->height()/2.};
                    for(double scale:{.5,4.,.5}){
                        view->navigate_camera({},QQuaternion{},std::log(scale),center);flush();
                        const auto nodes=view->motion_node_positions();
                        const auto index=nodes.size()-motion->joint_controls().size();
                        check(index<nodes.size()&&nodes[index]&&std::abs(QLineF(*nodes[index],center).length()-56.)<.01,
                              "Cam handle must keep a 56 px radius when zooming");
                    }
                }
            }
            check(motion->active()&&motion->start_motor(),"Cam motor unavailable");
            const auto calls=kernel::body_calculation_count.load();
            for(int i=1;i<=200;++i) {
                const double t=i*.02,a=m.drive_speed*t,x=5*std::sin(a);
                check(motion->advance_motor(t),"Cam motor failed");
                const auto lift=motion->joint_coordinate(m.joints.at(1).id);
                if(m.follower->contact==assembly::FollowerContact::Point)
                    check(lift&&std::abs(*lift+20+5*std::cos(a)-std::sqrt(625-x*x))<1e-7,"Incorrect cam lift");
                else check(lift&&*lift>=-1e-7&&*lift<=5.0000001&&(i!=100||std::abs(*lift-5.)<1e-7)&&
                           (i!=200||std::abs(*lift)<1e-7),"Incorrect shaped cam lift");
            }
            motion->pause_motor();flush();
            check(owner->session.revision()==generation&&kernel::body_calculation_count.load()==calls,
                  "Cam inspection or playback changed the assembly or recalculated material");
            std::cout<<"Cam example: point-on-path dialog, motor and lift verified"<<std::endl;
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PITCH_ONLY")) {
            std::filesystem::create_directories(directory);
            using Kind=assembly::MechanismPitchTransmissionKind;
            window.resize(1500,1000);window.show();flush();
            for(auto kind:{Kind::ParallelGears,Kind::OpenVBelt,Kind::CrossedVBelt,Kind::RollerChain}) {
                test::PitchFixture f(kind);
                auto& definition=f.doc.mechanisms.front();const auto expected=definition.couplings.front().pitch_transmission;
                definition.couplings.clear();
                if(kind==Kind::RollerChain) {
                    auto point=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);
                    point.name="Moving point";
                    point.references.push_back({assembly::InstancePath{{f.doc.components[1].occurrence_id}}.encoded(),
                        f.first.document_id+":origin","origin:point"});
                    auto path=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
                    path.name="Fixed guide";path.curve_type=document::Curve3DType::Polyline;
                    for(double x:{0.,10.}) {
                        auto p=document::create_owned_point(path.id);p.origin={x,0,0};path.curve_points.push_back(p);
                    }
                    f.doc.constructions={point,path};f.doc.synchronize_history();
                }
                assembly::AssemblySession session(f.doc);
                const auto open=[&] {
                    auto* editor=new MechanismDefinitionDialog(session.document(),session.document().mechanisms.front(),
                        [&](auto value){auto next=session.document();next.mechanisms.front()=value;session.commit(std::move(next));},&window);
                    editor->set_pitch_source([&](const std::string& id)->const document::PartDocument*{
                        const auto* part=f.doc.find_occurrence(id);
                        return !part?nullptr:part->source_document_id==f.first.document_id?&f.first:&f.second;
                    });
                    editor->show();flush();return editor;
                };
                QPointer<MechanismDefinitionDialog> editor=open();
                editor->findChild<QPushButton*>("addRotationCoupling")->click();flush();
                auto* table=editor->findChild<QTableWidget*>("mechanismCouplings");
                const auto choose=[&](int column,const char* name,int index) {
                    auto* cell=table->cellWidget(0,column);
                    auto* combo=name?cell->findChild<QComboBox*>(name):qobject_cast<QComboBox*>(cell);
                    check(combo&&index<combo->count(),"Pitch choice unavailable");
                    combo->setCurrentIndex(index);flush();
                };
                choose(1,nullptr,1);choose(2,nullptr,2);choose(0,nullptr,1+int(kind));
                editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(editor&&!session.can_undo(),"Incomplete pitch supports committed");
                for(int i=1;i<=2;++i) {
                    choose(i,"pitchMember",i);
                    choose(i,"pitchFeature",kind==Kind::ParallelGears||kind==Kind::RollerChain?1:i);
                }
                if(kind==Kind::OpenVBelt||kind==Kind::CrossedVBelt) {
                    editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(editor&&!session.can_undo(),"Mismatched groove planes accepted");
                    choose(1,"pitchFeature",2);
                }
                if(kind==Kind::RollerChain) {
                    auto* point=editor->findChild<QComboBox*>("followerPoint");
                    auto* path=editor->findChild<QComboBox*>("followerPath");
                    check(point&&path&&point->isVisible()&&!path->isEnabled(),"Missing follower controls");
                    point->setCurrentIndex(1);flush();
                    editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(editor&&!session.can_undo()&&path->isEnabled(),"Incomplete follower committed");
                    path->setCurrentIndex(1);flush();
                    const auto& follower=editor->pending.follower;
                    check(follower&&follower->point_id==f.doc.constructions[0].id&&
                        follower->curve_id==f.doc.constructions[1].id,"Follower selection changed identity");
                }
                check(editor->pending.couplings.front().pitch_transmission==expected,"Pitch choice changed native identity");
                editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!editor&&session.can_undo(),"Pitch coupling did not commit");
                const auto value=session.document().mechanisms.front().couplings.front();
                check(value.pitch_transmission==expected&&std::abs(value.value-((kind==Kind::OpenVBelt||kind==Kind::RollerChain)?.5:-.5))<1e-10,"Saved pitch ratio mismatch");
                const auto file=directory/("pitch-"+std::to_string(int(kind))+".asmz");
                session.document().save(file);
                check(assembly::AssemblyDocument::load(file,{},false).mechanisms==session.document().mechanisms,"Pitch file changed during reopen");
                const auto revision=session.revision();editor=open();
                table=editor->findChild<QTableWidget*>("mechanismCouplings");
                choose(0,nullptr,0);
                editor->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                check(!editor&&session.revision()==revision&&session.document().mechanisms.front().couplings.front()==value,"Pitch Cancel mutated state");
                if(kind==Kind::ParallelGears) {
                    const auto a=f.doc.components[1].occurrence_id,b=f.doc.components[3].occurrence_id;
                    check(session.undo(),"Cannot return to the uncoupled gears");
                    const auto before=session.revision();
                    const auto start=[&](std::vector<std::string> ids) {
                        auto* d=open();
                        d->begin_command(MechanismDefinitionDialog::AuthoringCommand::GearPair,ids);flush();
                        return d;
                    };
                    editor=start({});
                    auto* gears=editor->findChild<QTableWidget*>("mechanismMembers");
                    check(gears&&gears->rowCount()==2&&gears->isVisible(),"Missing gear reference table");
                    editor->set_member(a);flush();
                    check(!editor->accepts_member(a)&&editor->accepts_member(b),"Gear selection filter");
                    editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(editor&&session.revision()==before,"Single wheel committed");
                    editor->set_member(b);flush();
                    check(gears->item(0,5)&&gears->item(0,5)->text()=="20"&&gears->item(1,5)&&gears->item(1,5)->text()=="40","Automatic tooth counts");
                    editor->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                    check(!editor&&session.revision()==before,"Gear selection Cancel changed the model");
                    editor=start({a,b});
                    editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!editor&&session.document().mechanisms[0].couplings.size()==1,"Automatic gear pair did not commit");
                    const auto auto_pair=session.document().mechanisms[0].couplings[0];
                    check(auto_pair.pitch_transmission==expected&&auto_pair.value==-.5&&
                        auto_pair.first_joint==value.first_joint&&auto_pair.second_joint==value.second_joint,"Incorrect automatic bearing or ratio");
                    check(session.undo()&&session.document().mechanisms[0].couplings.empty()&&session.redo(),"Gear pair undo/redo");
                    const auto unchanged=session.revision();
                    editor=start({b,a});
                    editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!editor&&session.revision()==unchanged,"Reversed picks duplicated the pair");
                    auto draft=session.document();
                    draft.mechanisms[0].couplings[0].pitch_transmission.reset();
                    draft.mechanisms[0].couplings[0].value=42;
                    session.commit(std::move(draft));
                    editor=start({b,a});
                    editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!editor&&session.document().mechanisms[0].couplings==std::vector{auto_pair},"Manual ratio was not replaced in place");
                }
                if(kind==Kind::RollerChain) {
                    auto tip=document::PartDocument::create_construction(document::ConstructionKind::Point);
                    tip.name="Moving tip";f.first.constructions.push_back(tip);
                    auto owner=document::PartDocument::create_sketch_container();
                    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=owner.id;
                    (void)sketch.add_segment(-300,0,-290,0);
                    (void)sketch.add_segment(-290,0,-275,5);
                    (void)sketch.add_circle(0,20,7);
                    f.second.history.push_back(owner);f.second.sketches.push_back(sketch);
                    editor=open();editor->begin_command(MechanismDefinitionDialog::AuthoringCommand::Follower,{});flush();
                    const auto box=[&](const char* name) {
                        auto* c=editor->findChild<QComboBox*>(name);
                        check(c&&c->isVisible(),"Hidden follower selector");return c;
                    };
                    auto* tip_source=box("followerPointSource");auto* guide_source=box("followerPathSource");
                    auto* point=box("followerPoint");auto* path=box("followerPath");
                    const auto& moving=f.doc.components[1].occurrence_id;
                    const auto& carrier=f.doc.components[3].occurrence_id;
                    tip_source->setCurrentIndex(tip_source->findData(QString::fromStdString(moving)));
                    point->setCurrentIndex(1);
                    guide_source->setCurrentIndex(guide_source->findData(QString::fromStdString(carrier)));
                    check(path->count()==3,"Connected Sketch route was not grouped");
                    const auto key="segment:"+sketch.segments[1].id;
                    check(editor->guide_row(moving,sketch.id,key)<0&&editor->guide_row(carrier,sketch.id,key)==1,
                          "Picking did not respect the selected occurrence");
                    editor->select_guide(1,key);flush();
                    assembly::MechanismFollower expected_binding{tip.id,sketch.id,"placement-route:"+key,carrier,
                        moving,f.first.document_id,f.second.document_id};
                    box("followerContact")->setCurrentIndex(1);
                    editor->findChild<QDoubleSpinBox*>("followerRollerRadius")->setValue(2.75);
                    expected_binding.contact=assembly::FollowerContact::Roller;expected_binding.roller_radius=2.75;
                    check(editor->pending.follower==expected_binding&&!box("followerCarrier")->isEnabled(),"Part follower identity");
                    editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!editor&&session.document().mechanisms.front().follower==expected_binding,"Part follower commit failed");
                    editor=open();
                    check(box("followerPoint")->currentIndex()==1&&box("followerPath")->currentIndex()==1,"Part follower selection not restored");
                    check(box("followerContact")->currentIndex()==1&&
                        editor->findChild<QDoubleSpinBox*>("followerRollerRadius")->value()==2.75,"Radius not restored");
                    box("followerContact")->setCurrentIndex(2);
                    box("followerPath")->setCurrentIndex(2);
                    editor->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                    check(!editor&&session.document().mechanisms.front().follower==expected_binding,"Cancel changed selected route");
                }
            }
            std::cout<<"Pitch coupling editor, groove planes, native readback and Cancel passed"<<std::endl;
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CLOSURE_ONLY")) {
            using namespace test::motion_fixture;
            auto f=fixture(directory,1,1,false,true);
            auto& doc=f.document;doc.mechanisms.clear();
            auto& link=doc.components[2];auto& rocker=doc.components[3];
            rocker.placement_references.push_back({assembly::MateKind::AxisCoincident,reference(f,3,false,true),reference(f,0,true,true)});
            link.placement_references.push_back({assembly::MateKind::AxisCoincident,reference(f,2,false,true),reference(f,1,true,true)});
            rocker.placement.rotation_z=42;link.placement.rotation_z=8;
            const auto file=directory/"close-link.asmz";doc.save(file);
            auto rows=link.placement_references;
            rows.push_back({assembly::MateKind::AxisCoincident,reference(f,2,true,true),reference(f,3,true,true)});
            window.resize(1500,1000);window.show();
            check(window.open_document_path(QString::fromStdWString(file.wstring())),"Linkage fixture did not open");flush();
            if(qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")) {
                auto* mode=window.findChild<QAction*>("applicationModeAction10");
                check(mode&&mode->isEnabled(),"Mechanisms unavailable");mode->trigger();flush();
                auto* action=window.findChild<QAction*>("defineMechanismAction");
                check(action&&action->isEnabled(),"Mechanism command missing");
                // The Tree invokes this action without a persistent toolbar button.
                QToolButton example(&window);example.setDefaultAction(action);
                example.setToolButtonStyle(Qt::ToolButtonTextBesideIcon);example.adjustSize();
                check(example.grab().save(QString::fromStdWString((directory/"defineMechanismAction.png").wstring())),
                    "Mechanism command capture failed");
                window.findChild<QAction*>("applicationModeAction1")->trigger();flush();
            }
            auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Assembly tree missing");
            const auto open=[&] {
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==link.occurrence_id&&
                        (*it)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")){row=*it;break;}
                check(row,"Closing link missing");window.show_tree_item_properties(row);flush();
                ComponentPropertiesDialog* editor=nullptr;
                for(auto* candidate:window.findChildren<QDialog*>())if(auto* found=dynamic_cast<ComponentPropertiesDialog*>(candidate);found&&found->isVisible())editor=found;
                check(editor,"Closing link Properties missing");editor->set_placement_references(rows);flush();
                return editor;
            };
            const auto save=[&] {
                window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                return assembly::AssemblyDocument::load(file);
            };
            auto* editor=open();editor->reject();flush();
            check(save().components[3].placement==rocker.placement&&save().components[2].placement_references.size()==1,"Cancel published closure");
            editor=open();
            auto* button=editor->findChild<QPushButton*>("otherLinkagePosition");
            check(button&&button->isVisible(),"Other linkage solution not offered");
            const auto first=editor->pending_value().placement;
            button->click();flush();const auto next=editor->pending_value().placement;
            check(first!=next,"Switch did not change branch");
            editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            const auto closed=save();
            check(closed.components[2].placement_references.size()==2&&closed.components[3].placement!=rocker.placement&&
                std::abs(closed.components[2].placement.rotation_z-next.rotation_z)<.001,"Displayed closure was not committed");
            window.findChild<QAction*>("undoAction")->trigger();flush();
            check(save().components[3].placement==rocker.placement&&save().components[2].placement_references.size()==1,"Closure Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();
            check(save().components[3].placement==closed.components[3].placement&&save().components[2].placement_references.size()==2,"Closure Redo failed");
            std::cout<<"Four-bar Properties, branch selection, Cancel, OK, save, reopen and Undo/Redo passed.\n";
            return 0;
        }
        kernel::OcctKernel kernel;workspace::Workspace live;
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Specimen");
        live.add_part(part);live.activate(part.document_id);
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
        static_cast<void>(sketch.add_rectangle(0,0,20,15));
        auto feature=document::PartDocument::create_feature_container(sketch.id);feature.feature.sides[0].length=10;
        workspace::commit_profile(live,kernel,part.document_id,feature,workspace::ProfileEditMode::Create,sketch);
        const auto* source=live.open_part(part.document_id);
        const auto part_path=directory/"mode-specimen.prtz";
        source->session.document().save(part_path,source->session.calculated_boundaries());
        auto nested=assembly::AssemblyDocument::create_default();
        const auto component=assembly::AssemblyDocument::create_part_occurrence("Specimen",part.document_id,
            part_path.filename(),source->session.calculated_boundaries().back());
        auto section=document::create_section();section.name="Nested section";
        static_cast<void>(section.sketch.add_segment(-5,7.5,25,7.5));document::reframe_section(section);
        section.show_plane=false;section.show_cut=false;nested.sections={section};
        nested.components={component};const auto nested_path=directory/"mode-nested.asmz";nested.save(nested_path);
        auto top=assembly::AssemblyDocument::create_default();
        auto outer=assembly::AssemblyDocument::create_assembly_occurrence("Subassembly",nested.document_id,nested_path.filename(),nested);
        outer.placement.x=100;outer.placement.y=30;outer.placement.z=12;outer.placement.rotation_z=90;
        auto repeated=assembly::AssemblyDocument::create_assembly_occurrence("Repeated subassembly",nested.document_id,nested_path.filename(),nested);
        repeated.placement.x=300;
        top.components={outer,repeated};const auto top_path=directory/"mode-top.asmz";top.save(top_path);
        const auto outer_path=assembly::InstancePath{{outer.occurrence_id}}.encoded();
        const auto inner_path=assembly::InstancePath{{outer.occurrence_id,component.occurrence_id}}.encoded();
        const auto repeated_path=assembly::InstancePath{{repeated.occurrence_id}}.encoded();
        const auto motion_directory=directory/"manual-motion";std::filesystem::create_directories(motion_directory);
        const auto motion_fixture=test::motion_fixture::fixture(motion_directory,1,1,false,false);
        auto motion_parent=assembly::AssemblyDocument::create_default();
        auto moving_group=assembly::AssemblyDocument::create_assembly_occurrence("Moving group",motion_fixture.document.document_id,
            motion_directory/"linkage.asmz",motion_fixture.document);
        moving_group.placement.x=180;moving_group.placement.y=-60;moving_group.placement.rotation_z=35;
        auto passive_group=moving_group;passive_group.occurrence_id=kernel::make_stable_id();passive_group.name="Passive repeated group";
        passive_group.placement.x=-180;motion_parent.components={moving_group,passive_group};
        motion_parent.save(motion_directory/"parent.asmz");
        auto slider_fixture=motion_fixture;
        auto& slider=slider_fixture.document;slider.document_id=kernel::make_stable_id();slider.components.resize(2);
        auto& fixed=slider.components[0];auto& sliding=slider.components[1];const auto sliding_id=sliding.occurrence_id;
        sliding=fixed;sliding.occurrence_id=sliding_id;sliding.grounded=false;fixed.placement={};sliding.placement={};sliding.placement.x=17;
        fixed.placement_references.clear();sliding.placement_references.clear();
        assembly::PlanarMechanismDefinition slider_definition;slider_definition.name="Limited slider";
        slider_definition.components={{fixed.occurrence_id,true,false},{sliding.occurrence_id,false,false}};
        assembly::MechanismJoint slider_joint;slider_joint.kind=assembly::MechanismJointKind::Prismatic;
        slider_joint.references=assembly::MechanismReferencePair{
            test::motion_fixture::reference(slider_fixture,0,false,true,"origin:axis:x"),
            test::motion_fixture::reference(slider_fixture,1,false,true,"origin:axis:x")};
        slider_joint.lower=5;slider_joint.upper=25;slider_definition.joints={slider_joint};slider_definition.driven_joint_id=slider_joint.id;
        slider.mechanisms={slider_definition};slider.synchronize_history();slider.save(motion_directory/"slider.asmz");
        auto moving_drive=motion_fixture.document;moving_drive.document_id=kernel::make_stable_id();
        moving_drive.mechanisms[0].driven_joint_id=moving_drive.mechanisms[0].joints[1].id;
        moving_drive.save(motion_directory/"moving-drive.asmz");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PROGRAM_ONLY")||qEnvironmentVariableIsSet("ZIMA_VERIFY_POSITIONS_ONLY")) {
            auto native=slider;
            auto& m=native.mechanisms.front();
            m.kinematics=assembly::MechanismKinematics::Spatial;
            m.joints.front().lower=-12.;m.joints.front().upper=8.;
            auto& moving=native.components[1];
            auto tool=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);
            tool.name="Tool";tool.origin={17,0,0};
            tool.references.push_back({assembly::InstancePath{}.child(moving.occurrence_id).encoded(),
                moving.source_document_id+":origin","origin:point"});
            native.constructions.push_back(tool);
            moving.positions.push_back(assembly::capture_position(moving,"Home"));
            moving.active_position_id=moving.positions.front().id;
            auto other=assembly::capture_position(moving,"Service");other.placement.x=21;
            moving.positions.push_back(other);
            auto& p=m.program.emplace();p.point_id=tool.id;
            auto& visit=p.steps.emplace_back();visit.timing=2.;visit.target_id="position:"+other.id;
            const auto file=motion_directory/"program.asmz";
            native.synchronize_history();native.save(file);
            window.resize(1400,950);window.show();
            check(window.open_document_path(QString::fromStdWString(file.wstring())),"Program fixture did not open");flush();
            const auto session=[&]() -> const assembly::AssemblySession& {
                const auto* owner=window.workspace_.open_assembly(native.document_id);
                check(owner,"Program assembly unavailable");
                return owner->session;
            };
            const auto path=assembly::InstancePath{}.child(moving.occurrence_id).encoded();
            // Dirty and unchanged saves both pump events. Check the visible
            // intermediate frame as well as the final scene and the PNG.
            auto changed=session().document();
            changed.name="Save frame fixture";
            window.workspace_.open_assembly(native.document_id)->session.replace(std::move(changed));
            const auto revision=session().revision();
            const auto camera=window.viewer_->camera_state();
            const auto origins=window.shown_occurrence_origin_paths_;
            const auto savedOrigins=window.viewer_->reference_visible(viewer::ReferenceVisibility::Origins);
            window.viewer_->set_reference_visibility(viewer::ReferenceVisibility::Origins,true);
            for(bool show:{false,true}) {
                if(show)window.shown_occurrence_origin_paths_.insert(path);
                const auto paths=window.shown_occurrence_origin_paths_;
                window.viewer_->update();flush();
                const auto before=window.viewer_->grabFramebuffer();
                QImage during;
                QObject observer;
                QTimer::singleShot(0,&observer,[&]{
                    auto* frame=window.viewer_->findChild<QWidget*>("assemblySaveFrame");
                    if(frame&&frame->isVisible()&&frame->geometry()==window.viewer_->rect())
                        during=frame->grab().toImage();
                });
                window.save_active_document();flush();
                const auto same=[](const QImage& lhs,const QImage& rhs) {
                    return !lhs.isNull()&&lhs.convertToFormat(QImage::Format_RGB32)==rhs.convertToFormat(QImage::Format_RGB32);
                };
                if(!same(before,during)) {
                    std::cerr<<"Save "<<show<<" dpr="<<window.viewer_->devicePixelRatioF()<<" logical="<<window.viewer_->width()<<"x"<<window.viewer_->height()<<" before="<<before.width()<<"x"<<before.height()<<" during="<<during.width()<<"x"<<during.height()<<std::endl;
                    before.save(QString::fromStdWString((directory/"before.png").wstring()));
                    during.save(QString::fromStdWString((directory/"during.png").wstring()));
                }
                check(same(before,during),"Assembly view changed during Save");
                check(!window.viewer_->findChild<QWidget*>("assemblySaveFrame")&&same(before,window.viewer_->grabFramebuffer()),
                    "Save did not release and restore the view");
                const auto image=QImage(document_thumbnail_path(QString::fromStdWString(file.wstring())));
                check(same(compact_thumbnail_image(before).scaled(320,240,Qt::KeepAspectRatio,Qt::SmoothTransformation),image),
                    "Thumbnail differs from the pre-save view");
                check(window.shown_occurrence_origin_paths_==paths&&window.viewer_->camera_state()==camera&&
                    session().revision()==revision,"Save changed origins, camera or revision");
            }
            window.shown_occurrence_origin_paths_=origins;
            window.viewer_->set_reference_visibility(viewer::ReferenceVisibility::Origins,savedOrigins);
            const auto initial=session().document().serialized();
            const auto publication=window.viewer_->base_mesh_revision();
            const auto mode=window.viewer_->display_mode();
            window.viewer_->set_display_mode(viewer::DisplayMode::Shaded);
            const auto magenta=[&] {
                const auto pixels=window.viewer_->grabFramebuffer();
                int count=0;
                for(int y=0;y<pixels.height();y+=2)for(int x=0;x<pixels.width();x+=2) {
                    const auto c=pixels.pixelColor(x,y);
                    if(c.red()>100&&c.blue()>100&&c.green()<std::min(c.red(),c.blue())/2)++count;
                }
                return count;
            };
            const auto baseline=magenta();
            auto colored=source->session.document();
            colored.body_color=colored.appearance.body.color="#FF00FF";
            const auto colored_path=directory/"colored-specimen.prtz";
            colored.save(colored_path,source->session.calculated_boundaries());
            window.show_component_properties(path,false,{},QString::fromStdWString(colored_path.wstring()));flush();
            check(window.component_placement_dialog_&&
                window.component_placement_dialog_->pending_value().source_document_id==part.document_id&&
                window.viewer_->base_mesh_revision()!=publication,"Replacement preview unavailable before OK");
            check(session().revision()==revision,"Preview modified assembly");
            check(magenta()>baseline+100,"Replacement colors missing before OK");
            window.component_placement_dialog_->reject();flush();
            check(magenta()<=baseline+10,"Replacement colors leaked after Cancel");
            window.viewer_->set_display_mode(mode);
            check(session().document().serialized()==initial,"Replacement Cancel modified assembly");
            window.assembly_dimension_path_=path;
            window.update_assembly_dimension_visibility();flush();
            auto* menu=window.viewer_->findChild<QToolButton*>("inspectedPosition");
            check(menu&&menu->isVisible()&&menu->text().contains("Home"),"Missing current position in View");
            menu->menu()->actions()[1]->trigger();flush();
            check(window.component_placement_dialog_&&window.component_placement_dialog_->pending_value().placement.x==21,
                "View did not preview the selected position");
            window.component_placement_dialog_->reject();flush();
            window.assembly_dimension_path_=assembly::InstancePath{}.child(moving.occurrence_id).encoded();
            window.update_assembly_dimension_visibility();flush();
            menu=window.viewer_->findChild<QToolButton*>("inspectedPosition");
            check(menu,"Position control missing after Cancel");
            menu->menu()->actions().last()->trigger();flush();
            auto* family=dynamic_cast<FamilyTableDialog*>(window.properties_dialog_);
            check(family&&family->findChild<QTableWidget*>("familyTableTable")->columnCount()>=6,"No position column from View");
            viewer::ViewerCandidate pick;
            pick.kind=viewer::CandidateKind::Occurrence;pick.instance_path=path;pick.owner_id=moving.occurrence_id;
            window.accept_family_reference(pick,true);flush();
            auto* position=window.viewer_->findChild<QToolButton*>("familyPositionPick");
            check(position&&position->isVisible()&&position->text().contains(" = Home"),"Missing Family Table position pick");
            position->click();flush();
            check(family->findChild<QTableWidget*>("familyTableTable")->columnCount()==6,"Duplicate Family column");
            family->reject();flush();
            check(session().revision()==revision,"Position inspection modified the document");
            window.activate_mechanism(m.id);flush();
            auto* edit=window.findChild<QAction*>("editMotionProgram");
            auto* play=window.findChild<QAction*>("mechanismPlayerAction");
            check(edit&&play&&edit->isEnabled()&&play->isEnabled(),"Missing Program commands");
            edit->trigger();flush();
            auto* editor=window.findChild<QDialog*>("motionProgramDialog");
            check(editor,"Program command did not open");
            editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(session().revision()==revision,"Unchanged program created a transaction");
            play->trigger();flush();
            auto* player=window.properties_dialog_;
            check(player&&player->findChild<QSlider*>("mechanismPlayerTimeline"),"Program player missing");
            auto* timeline=player->findChild<QSlider*>("mechanismPlayerTimeline");
            auto* controller=MechanismMotionController::find(&window);
            check(controller&&controller->program_paused(),"Program ran on opening");
            timeline->setValue(500);
            const auto middle=controller->joint_coordinate(m.joints.front().id);
            auto* graphs=player->findChild<QPushButton*>("mechanismGraphs");
            auto* plot=dynamic_cast<MechanismChart*>(player->findChild<QWidget*>("mechanismChart"));
            auto* measure=player->findChild<QComboBox*>("mechanismQuantity");
            auto* signal=player->findChild<QComboBox*>("mechanismSignal");
            auto* toggle=player->findChild<QPushButton*>("mechanismToggleCurve");
            check(graphs&&plot&&measure&&signal&&toggle,"Program graphs missing");
            graphs->click();flush();
            check(graphs->isChecked()&&plot->isVisible()&&controller->program_paused()&&
                timeline->value()==500&&middle==controller->joint_coordinate(m.joints.front().id),
                "Sampling changed the program pose");
            measure->setCurrentIndex(measure->findData(MechanismSamples::Slide));
            check(plot->lines.size()==1&&std::abs(std::abs(plot->lines[0].y.back())-4)<1.e-6&&
                std::abs(plot->time-1.)<1.e-8,"Program slide graph disagrees with the solver");
            measure->setCurrentIndex(measure->findData(MechanismSamples::X));
            check(signal->count()==2,"Program point channel missing");
            signal->setCurrentIndex(1);toggle->click();
            check(plot->lines.size()==2&&std::abs(plot->lines[1].y.front()-17.)<1.e-6&&
                std::abs(plot->lines[1].y.back()-21.)<1.e-6,"Tracked point in wrong frame");
            timeline->setValue(900);timeline->setValue(500);
            check(middle&&std::abs(*middle-controller->joint_coordinate(m.joints.front().id).value())<1e-7,"Program rewind changed branch");
            player->findChild<QAction*>("mechanismPlayerStopAction")->trigger();
            auto* start=player->findChild<QAction*>("mechanismPlayerPlayAction");start->trigger();
            check(controller&&controller->program_running(),"Program did not start");
            check(controller->advance_program(1.),"Program midpoint rejected");
            player->findChild<QAction*>("mechanismPlayerPauseAction")->trigger();check(controller->program_paused(),"Pause lost program");
            start->trigger();check(controller->program_running(),"Program did not resume");
            check(controller->advance_program(2.)&&!controller->motor_running(),"Program did not finish");
            const auto end=controller->joint_coordinate(m.joints.front().id);
            check(end&&std::abs(std::abs(*end)-4)<1e-6,"Program did not reach named target");
            player->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            controller->reset();
            check(session().revision()==revision&&session().document().serialized()==initial,"Motion modified assembly");
            std::cout<<"Program toolbar, View position menu, Family Table, playback, pause, resume and reset passed\n";
            return 0;
        }
#include "mechanism_motor_ui_verification.inc"
        for(const auto* language:{"cs","en","de","fr","ru","pl","es","pt","zh","ja","ar","fa","he","tr","hi","it"}) {
            const auto capture_languages=qEnvironmentVariable("ZIMA_GUIDE_LANGUAGES");
            if(qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")&&!capture_languages.isEmpty()&&
               !capture_languages.split(',').contains(QString::fromLatin1(language)))continue;
            if(QStringList{"es","pt","zh","ja","ar","fa","he","tr","hi"}.contains(QString::fromLatin1(language)) &&
               !qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS"))continue;
            nested.save(nested_path);top.save(top_path);
            QTemporaryDir settings_dir;check(settings_dir.isValid(),"Assembly mode settings directory failed");
            QSettings ini(settings_dir.filePath("config.ini"),QSettings::IniFormat);
            ini.setValue("Application/Language",QString::fromLatin1(language));
            ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
            auto settings=ApplicationSettings::load(settings_dir.path());apply_application_translations(application,settings);
            AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()),settings_dir.path());
            window.resize(1400,950);window.show();
            // Optional fixture produced by zima_cpp_component_input_tests.
            if(const auto route=qEnvironmentVariable("ZIMA_VERIFY_ELBOW");!route.isEmpty()) {
                check(window.open_document_path(route),"Route fixture did not open");flush();
                const auto owner=window.workspace_.active_document_id();
                const auto& doc=window.workspace_.open_assembly(owner)->session.document();
                const auto nested_id=doc.components.at(0).source_document_id;
                const auto stored=doc.relations;
                window.edit_relations();flush();
                auto* dialog=window.properties_dialog_;
                auto* button=dialog?dialog->findChild<QPushButton*>("relationComponents"):nullptr;
                check(button&&button->isVisible()&&button->text()==settings.qt_translations.value("Component inputs"),
                    "Component input menu is unavailable or untranslated");
                auto* editor=dialog->findChild<QPlainTextEdit*>("relationsEditor");
                editor->clear();
                button->menu()->aboutToShow();
                QAction* insert=nullptr;
                for(auto* row:button->menu()->actions())if(row->menu()&&row->text().contains("BEND"))
                    for(auto* action:row->menu()->actions())if(action->text()=="ANGLE")insert=action;
                check(insert,"Missing BEND input on hydrated subassembly");
                insert->trigger();
                check(editor->toPlainText().toStdString()==stored,"The inserted drive lost its occurrence");
                editor->appendPlainText("ANGLE = 45");
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(!window.properties_dialog_,"Drive was rejected by the editor");
                window.regenerate_action_->trigger();flush();
                const auto* fitting=window.workspace_.open_assembly(nested_id);
                check(fitting&&fitting->session.document().user_parameters.at("BEND")=="45","Subassembly input not published");
                const auto leaf=fitting->session.document().components.at(0).source_document_id;
                const auto angle=[&] {return window.workspace_.open_part(leaf)->session.document().history.at(0).feature.sides[0].angle_degrees;};
                check(angle()==45&&window.workspace_.active_document_id()==owner&&window.workspace_.displayed_document_id()==owner,
                    "Elbow did not change angle or stole activation");
                window.undo_action_->trigger();flush();check(angle()==90,"Elbow GUI Undo failed");
                window.redo_action_->trigger();flush();check(angle()==45,"Elbow GUI Redo failed");
                std::cout<<"Elbow editor and grouped history passed "<<language<<std::endl;
                continue;
            }
            check(window.open_document_path(QString::fromStdWString(top_path.wstring())),"Assembly mode fixture failed to open");flush();
            // Opening schedules deferred physical analysis. Finish that setup
            // before measuring context-menu invariance: its asynchronous
            // completion may clear needs_save without an authored edit.
            const auto opened_revision=window.workspace_.open_assembly(top.document_id)->session.revision();
            window.run_background_physical_analysis();
            QElapsedTimer analysis_wait;analysis_wait.start();
            const auto analysis_pending=[&] {
                return workspace::save_properties_pending(*window.workspace_.open_assembly(top.document_id),window.workspace_)||
                    !window.background_physical_analysis_jobs_.empty();
            };
            while(analysis_pending()&&analysis_wait.elapsed()<10000)flush();
            check(!analysis_pending()&&window.workspace_.open_assembly(top.document_id)->session.revision()==opened_revision,
                "Assembly fixture physical analysis did not settle without an authored edit");
            auto* tree=window.tree_;auto* toolbar=window.tools_toolbar_;
            auto* assembly_action=window.findChild<QAction*>("applicationModeAction1");
            auto* mechanisms_action=window.findChild<QAction*>("applicationModeAction10");
            const auto row=[&](const char* role,const std::string& path)->QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)==role&&(*it)->data(0,Qt::UserRole+1).toString().toStdString()==path)return *it;
                return nullptr;
            };
            const auto settled_item=[&](QTreeWidgetItem* offered) {
                check(offered,"Tree interaction target is missing");
                std::array<QVariant,6> identity;
                for(int i=0;i<6;++i)identity[i]=offered->data(0,Qt::UserRole+i);
                const auto find=[&]()->QTreeWidgetItem* {
                    for(QTreeWidgetItemIterator it(tree);*it;++it) {
                        bool same=true;for(int i=0;i<6;++i)same&=(*it)->data(0,Qt::UserRole+i)==identity[i];
                        if(same)return *it;
                    }
                    return nullptr;
                };
                QElapsedTimer wait;wait.start();
                do {
                    auto* item=find();check(item,"Tree interaction target disappeared");
                    for(auto* p=item->parent();p;p=p->parent())p->setExpanded(true);
                    tree->doItemsLayout();tree->scrollToItem(item,QAbstractItemView::PositionAtCenter);flush();
                    auto* current=find();if(current!=item)continue;
                    const auto rect=tree->visualItemRect(current).intersected(tree->viewport()->rect());
                    if(!rect.isEmpty()&&tree->itemAt(rect.center())==current)return current;
                }while(wait.elapsed()<1000);
                throw std::runtime_error("Tree interaction target did not settle in the viewport");
            };
            const auto activate_group=[&](const char* role,const std::string& path) {
                auto* item=settled_item(row(role,path));const auto point=tree->visualItemRect(item).intersected(tree->viewport()->rect()).center();
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease,QEvent::MouseButtonDblClick,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,QPointF(point),QPointF(tree->viewport()->mapToGlobal(point)),Qt::LeftButton,
                        type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                    QApplication::sendEvent(tree->viewport(),&event);flush();
                }
            };
            const auto group_menu=[&](const char* role,const std::string& path,bool expected_active,bool choose=false) {
                auto* item=settled_item(row(role,path));bool found=false,correct=false;
                const auto before=window.execute_console_command("documents").data;
                const auto calculations=kernel::body_calculation_count.load();
                const auto owner=window.workspace_.active_document_id(),occurrence=window.workspace_.active_occurrence_path();
                const auto mode=window.active_application_;
                QObject observer;
                QTimer::singleShot(0,&observer,[&] {
                    if(auto* menu=window.findChild<QMenu*>("assemblyGroupMenu")) {
                        if(std::string_view(role)=="assembly-mechanisms-group") {
                            auto* action=menu->findChild<QAction*>("createMechanismFromGroupAction");
                            found=true;correct=menu->findChild<QAction*>("activateAssemblyGroupAction")&&
                                action&&action->isEnabled()&&action->text()==settings.qt_translations.value("Create mechanism")&&
                                (item->background(0).color()==QColor("#4DD811"))==expected_active;
                            if(choose&&correct){menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;}
                            menu->close();return;
                        }
                        if(auto* action=menu->findChild<QAction*>(path.empty()?"activateTopAssemblyAction":"activateAssemblyGroupAction")) {
                            const auto expected_icon=expected_active?resource_icon("active-check"):item->icon(0);
                            found=true;correct=!menu->actions().contains(window.rename_document_action_)&&
                                !action->isCheckable()&&!action->icon().isNull()&&
                                action->icon().pixmap(20).toImage()==expected_icon.pixmap(20).toImage()&&
                                action->text()==settings.qt_translations.value(expected_active?"Aktivní":"Aktivovat");
                            if(choose){menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;}
                        }
                        menu->close();
                    }
                });
                tree->customContextMenuRequested(tree->visualItemRect(item).intersected(tree->viewport()->rect()).center());flush();
                if(!found||!correct)throw std::runtime_error(std::string("Assembly context checkmark/label disagrees: ")+role+" path="+path+" expected="+std::to_string(expected_active));
                if(choose&&std::string_view(role)=="assembly-mechanisms-group")return;
                const auto after=window.execute_console_command("documents").data;
                if(after!=before||kernel::body_calculation_count.load()!=calculations)
                    std::cout<<"Context role="<<role<<" path="<<path<<" choose="<<choose<<" calculations="<<calculations<<" -> "<<kernel::body_calculation_count.load()<<" before="<<before<<" after="<<after<<std::endl;
                check(after==before&&kernel::body_calculation_count.load()==calculations,
                    "Assembly context menu modified native data or calculated geometry");
                if(!choose)check(window.workspace_.active_document_id()==owner&&window.workspace_.active_occurrence_path()==occurrence&&
                    window.active_application_==mode,"Opening an activation menu activated its group");
            };
            auto* root=tree->topLevelItem(0);check(root&&root->data(0,Qt::UserRole+3)=="model-file","Missing displayed file");
            const auto activate_top=[&] {
                auto* item=settled_item(tree->topLevelItem(0));bool invoked=false;
                const auto camera=window.viewer_->camera_state();const auto calculations=kernel::body_calculation_count.load();
                QTimer::singleShot(0,[&] {
                    auto* action=window.findChild<QAction*>("activateTopAssemblyAction");
                    auto* menu=action?qobject_cast<QMenu*>(action->parent()):nullptr;
                    check(menu&&action->isEnabled(),"Top Assembly activation is unavailable");
                    invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
                });
                tree->customContextMenuRequested(tree->visualItemRect(item).center());flush();
                check(invoked&&window.workspace_.active_document_id()==window.workspace_.displayed_document_id()&&
                    window.workspace_.active_occurrence_path().empty()&&assembly_action->isChecked(),"Top Assembly activation did not restore root modeling ownership");
                check(window.viewer_->camera_state()==camera&&kernel::body_calculation_count.load()==calculations,
                    "Top Assembly activation changed camera/datum scale or calculated geometry");
            };
            check(root&&root->childCount()==3&&root->child(0)->data(0,Qt::UserRole+3)=="document-renders"&&
                root->child(1)->data(0,Qt::UserRole+3)=="document-simulations"&&
                root->child(2)->data(0,Qt::UserRole+3)=="assembly-model-group","Assembly group ordering is incorrect");
            for(const auto& path:{std::string{},outer_path,repeated_path}) {
                const auto* simulations=row("document-simulations",path);
                check(simulations&&simulations->childCount()==4&&simulations->child(3)==row("simulation-analysis",path)&&simulations->child(0)==row("assembly-mechanisms-group",path)&&
                    simulations->child(1)==row("assembly-fem-group",path)&&simulations->child(2)==row("document-cfd",path)&&simulations->text(0)==settings.qt_translations.value("Simulations"),
                    "Simulation tools lost their occurrence or translation");
                const auto* model=row("assembly-model-group",path);
                check(model&&model->childCount()>=2&&model->child(0)->data(0,Qt::UserRole+3)=="document-origin"&&
                    model->child(1)==row("document-sections",path)&&model->data(0,model_group_start_role).toBool()==path.empty(),
                    "Assembly model ownership or Origin/Sections order is incorrect");
            }
            check(row("assembly-mechanisms-group",{})->childCount()==0,"Empty Mechanisms group owns model objects");
            check(row("assembly-occurrence",outer_path)->parent()==row("assembly-model-group",{}),"Assembly occurrence lost grouping");
            check(row("assembly-insert-here",{})&&row("assembly-insert-here",{})->parent()==row("assembly-model-group",{}),"Assembly history cursor lost its owner");
            check(window.tree_item_reorder_enabled(row("assembly-occurrence",outer_path)),"Grouping disabled immediate occurrence reorder");
            check(assembly_action->isChecked()&&mechanisms_action->isEnabled()&&window.assembly_mode_button_->isVisible()&&
                !window.mechanisms_mode_button_->isVisible()&&!window.mech_mode_button_->isVisible(),"Assembly modes have incorrect availability");
            check(mechanisms_action->text()==settings.qt_translations.value("Mechanisms")&&
                row("assembly-mechanisms-group",{})->text(0)==mechanisms_action->text(),"Mechanisms action/group are not localized");
            group_menu("assembly-mechanisms-group",{},false);group_menu("assembly-model-group",{},true);
            const auto baseline=window.execute_console_command("documents").data;
            const auto calls=kernel::body_calculation_count.load();const auto* triangles=window.viewer_->mesh().triangles.data();
            const auto check_modes=[&](bool file=false) {
                const bool model=assembly_action->isChecked()&&!file;
                check((tree->topLevelItem(0)->background(0).color()==QColor("#4DD811"))==file,
                      "File and Assembly activation overlapped");
                check(window.applications_menu_->actions().contains(window.file_tool_actions_.first())==file,
                      "Applications menu does not follow Assembly activation");
                for(const auto* role:{"assembly-model-group","assembly-mechanisms-group","document-simulations","assembly-fem-group","document-cfd","document-renders"}) {
                    const auto* button=QString(role)=="assembly-model-group"?window.assembly_mode_button_:
                        QString(role)=="assembly-mechanisms-group"?window.mechanisms_mode_button_:
                        QString(role)=="document-simulations"?window.simulations_mode_button_:
                        QString(role)=="document-cfd"?window.cfd_mode_button_:
                        QString(role)=="assembly-fem-group"?window.fem_mode_button_:window.render_mode_button_;
                    for(const auto& path:{std::string{},outer_path,repeated_path}) {
                        const auto* folder=row(role,path);
                        check(folder&&(folder->background(0).color()==QColor("#4DD811"))==(path.empty()&&button->isChecked()&&!file),
                            "The active Assembly mode is not green on the exact owning branch");
                        if(QString(role)=="assembly-fem-group")check(!folder->icon(0).isNull()&&
                            folder->icon(0).pixmap(24,QIcon::Normal,QIcon::On).toImage()==button->icon().pixmap(24).toImage(),"Assembly FEM icon mismatch");
                    }
                }
                int previous=-1;
                for(auto* button:{window.assembly_mode_button_,window.mechanisms_mode_button_,window.simulations_mode_button_,window.fem_mode_button_,window.cfd_mode_button_,window.render_mode_button_}) {
                    if(file&&(button==window.mechanisms_mode_button_||button==window.fem_mode_button_||button==window.cfd_mode_button_)) {
                        check(!button->isVisible(),"Simulation submode leaked into Assembly overview");continue;
                    }
                    if((model&&button!=window.assembly_mode_button_)||
                       (!file&&!model&&!button->isChecked())) {
                        check(!button->isVisible(),"File tool leaked into Assembly mode");
                        continue;
                    }
                    check(button->isVisible()&&button->isEnabled()&&
                          (previous<0||(window.isRightToLeft()?button->x()<previous:button->x()>previous)),"Assembly mode buttons are unavailable or out of order");
                    previous=button->x();
                }
            };
            check_modes();
            check(!window.command_insert_menu_->actions().contains(window.create_fem_action_)&&
                  !window.command_insert_menu_->actions().contains(window.create_render_action_),
                  "Assembly Insert retained file tools");
            activate_top();check_modes(true);
            window.simulations_mode_button_->click();flush();check_modes();
            check(toolbar->actions().contains(window.mechanisms_mode_button_->defaultAction())&&
                  toolbar->actions().contains(window.fem_mode_button_->defaultAction())&&
                  toolbar->actions().contains(window.cfd_mode_button_->defaultAction()),"Simulation commands missing");
            activate_top();check_modes(true);
            group_menu("assembly-model-group",{},false,true);check_modes();
            activate_group("model-file",{});check_modes(true);
            activate_group("assembly-model-group",{});check_modes();
            activate_top();check_modes(true);
            const auto commands=toolbar->actions();
            const auto component=commands.indexOf(window.findChild<QAction*>("createComponentAction"));
            check(component>=2&&commands[component-1]->isSeparator()&&commands[component-2]==window.selection_action_,
                "Assembly component tools must follow Selection and a separator");
            const auto inserted=window.command_insert_menu_->actions();
            auto* wire=window.findChild<QAction*>("wireFemCreateAction");
            const QList<QAction*> shortcuts{window.section_action_,window.findChild<QAction*>("createMechanismAction"),
                window.create_fem_action_,wire,window.create_render_action_};
            check(inserted.size()>6&&inserted.mid(0,5)==shortcuts&&inserted[5]->isSeparator()&&inserted[6]==commands[component],
                "Assembly Insert shortcuts are missing or out of order");
            for(auto* action:shortcuts)check(action&&action->isEnabled()&&!commands.contains(action),
                "Assembly shortcut disabled or duplicated on the panel");
            auto* prototype=window.findChild<QAction*>("featurePrototypeAction");
            check(prototype&&!commands.contains(prototype)&&inserted.contains(prototype),
                  "Standalone Assembly Feature button or missing Insert action");
            auto* collision=window.findChild<QAction*>("assemblyCollisionAction");
            check(collision&&commands.contains(collision)&&collision->isEnabled()&&
                  collision->text()==settings.qt_translations.value("Collision detection"),"Collision action missing");
            const auto prior_calculations=kernel::body_calculation_count.load();
            collision->trigger();flush();
            auto* inspector=window.findChild<QDialog*>("assemblyCollisionDialog");
            check(inspector&&inspector->isVisible(),"Collision inspector did not open");
            QElapsedTimer collision_wait;collision_wait.start();
            while(!inspector->property("checkFinished").toBool()&&collision_wait.elapsed()<10000)flush();
            auto* results=inspector->findChild<QTableWidget*>("collisionResults");
            check(inspector->property("checkFinished").toBool()&&results&&
                  results->horizontalHeaderItem(2)->text()==settings.qt_translations.value("Overlap [mm³]"),
                  "Missing localized collision results");
            inspector->reject();flush();
            check(!window.properties_dialog_&&collision->isEnabled()&&
                  prior_calculations==kernel::body_calculation_count.load()&&
                  window.workspace_.open_assembly(top.document_id)->session.revision()==opened_revision,
                  "Collision inspection changed Assembly state");
            const auto check_authoring=[&] {
                for(auto* action:{prototype,window.curve_3d_action_,window.symbol_action_,window.construction_point_action_,
                                  window.construction_axis_action_,window.construction_plane_action_,window.sketch_action_})
                    check(action&&action->isEnabled(),"Assembly authoring disabled after returning from another mode");
                for(int i=0;i<6;++i) {
                    auto* shortcut=window.findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i));
                    check(shortcut&&shortcut->isEnabled()==(i<4),"Assembly reference shortcut or material restriction changed");
                }
            };
            check_authoring();
            window.cfd_mode_button_->click();flush();check_modes();
            const QList<QAction*> flow_commands{window.findChild<QAction*>("airfoilFlowAction"),
                window.findChild<QAction*>("externalFlowAction"),window.findChild<QAction*>("pipeNetworkAction")};
            check(window.cfd_mode_button_->isChecked()&&!prototype->isEnabled()&&
                window.command_insert_menu_->actions()==flow_commands,"CFD command scope is incorrect");
            for(auto* action:flow_commands)check(action&&action->isEnabled()&&toolbar->actions().contains(action),
                "Missing CFD command");
            activate_group("assembly-model-group",{});check_modes();check_authoring();
            check(window.execute_console_command("documents").data==baseline&&kernel::body_calculation_count.load()==calls&&
                window.viewer_->mesh().triangles.data()==triangles,"CFD navigation edited or recalculated the Assembly");
            for(auto* button:{window.render_mode_button_,window.fem_mode_button_}) {
                activate_top();check_modes(true);
                button->click();flush();check_modes();
                check(!prototype->isEnabled(),"Analysis workspace retained a modeling shortcut");
                auto* create=button==window.fem_mode_button_?window.create_fem_action_:window.create_render_action_;
                const auto expected=button==window.fem_mode_button_?QList<QAction*>{create,wire}:QList<QAction*>{create};
                check(button->isChecked()&&create&&create->isEnabled()&&toolbar->actions().contains(create)&&
                    window.command_insert_menu_->actions()==expected&&!window.properties_dialog_,
                    "Empty FEM or Render mode did not expose its creation command");
                check(window.execute_console_command("documents").data==baseline&&kernel::body_calculation_count.load()==calls&&
                    window.viewer_->mesh().triangles.data()==triangles,"Empty mode change edited or rebuilt the Assembly");
                activate_group("assembly-model-group",{});check_modes();check_authoring();
                check(window.viewer_->mesh().triangles.data()==triangles&&kernel::body_calculation_count.load()==calls,
                    "Restoring Assembly commands rebuilt the model");
            }
            auto* nested_sections=row("document-sections",outer_path);
            auto* repeated_sections=row("document-sections",repeated_path);
            check(nested_sections&&repeated_sections&&row("assembly-mechanisms-group",outer_path)&&
                row("assembly-mechanisms-group",repeated_path),"Passive subassembly groups are missing");
            check(nested_sections->childCount()==0&&repeated_sections->childCount()==0,"Collapsed Sections loaded their contents eagerly");
            nested_sections->setExpanded(true);flush();
            check(nested_sections->childCount()==2&&repeated_sections->childCount()==0&&
                nested_sections->child(1)->data(0,Qt::UserRole).toString().toStdString()==section.id,
                "Expanding one Section group did not retain occurrence-local lazy loading");
            check(window.workspace_.active_document_id()==top.document_id&&window.viewer_->mesh().triangles.data()==triangles&&
                kernel::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==baseline,
                "Expanding passive Sections activated or calculated a document");
            window.mechanisms_mode_button_->click();flush();
            check(mechanisms_action->isChecked()&&!assembly_action->isChecked(),"Mechanisms button did not activate its application");
            group_menu("assembly-mechanisms-group",{},true);group_menu("assembly-model-group",{},false);
            group_menu("assembly-mechanisms-group",outer_path,false);group_menu("assembly-mechanisms-group",repeated_path,false);
            auto* prepare_action=window.findChild<QAction*>("prepareMechanismAction");
            auto* reset_action=window.findChild<QAction*>("resetMechanismAction");
            const auto motion_commands=window.command_insert_menu_->actions();
            check(motion_commands.size()>=2&&motion_commands.at(motion_commands.size()-2)->isSeparator()&&
                motion_commands.back()==window.findChild<QAction*>("mechanismPlayerAction"),"Player must follow the mechanism commands");
            check(prepare_action&&!prepare_action->isEnabled()&&reset_action&&!reset_action->isEnabled()&&
                toolbar->actions().contains(prepare_action)&&!window.findChild<QAction*>("manualMechanismAction")&&
                !toolbar->actions().contains(window.findChild<QAction*>("insertComponentAction"))&&
                !toolbar->actions().contains(window.findChild<QAction*>("defineMechanismAction"))&&
                motion_commands.mid(0,motion_commands.size()-2)==QList<QAction*>{window.findChild<QAction*>("createMechanismAction"),prepare_action,window.findChild<QAction*>("createManipulationPointAction"),reset_action,
                    window.findChild<QAction*>("traceMechanismPointAction"),window.findChild<QAction*>("saveMechanismPathAction"),
                    window.findChild<QAction*>("editMotionProgram"),
                    window.findChild<QAction*>("groundMechanismComponentAction"),window.findChild<QAction*>("fixMechanismComponentsAction"),
                    window.findChild<QAction*>("addMechanismRevoluteAction"),window.findChild<QAction*>("addMechanismPrismaticAction"),window.findChild<QAction*>("mechanismGearPairAction"),window.findChild<QAction*>("defineMechanismMotorAction"),
                    window.findChild<QAction*>("mechanismFollowerAction")},"Mechanisms command scope is incorrect");
            check(prepare_action->text()==settings.qt_translations.value("Evaluate constraints")&&reset_action->text()==settings.qt_translations.value("Construction position"),"Direct motion actions are not localized");
            prepare_action->trigger();flush();
            check(!window.properties_dialog_&&!window.viewer_->rigid_motion_active(),"Empty Assembly offered invalid preparation");
            check(window.viewer_->mesh().triangles.data()==triangles,"Empty mode switch republished geometry");
            activate_top();check_authoring();
            window.mechanisms_mode_button_->click();flush();
            activate_group("assembly-model-group",{});check(assembly_action->isChecked(),"Assembly Tree activation failed");
            group_menu("assembly-mechanisms-group",{},false);check(assembly_action->isChecked(),"Mechanisms folder activated an implicit mechanism");
            group_menu("assembly-mechanisms-group",{},false);group_menu("assembly-model-group",{},true,true);
            activate_group("assembly-mechanisms-group",{});check(mechanisms_action->isChecked(),"Mechanisms Tree activation failed");
            check(window.execute_console_command("documents").data==baseline&&kernel::body_calculation_count.load()==calls,"Mode switching modified the document or calculated material");
            for(const auto* theme:{"light","dark","light"}) {
                settings.theme=QString::fromLatin1(theme);apply_application_appearance(application,settings);flush();
                check(!window.mechanisms_mode_button_->icon().pixmap(24,24).isNull(),"Mechanisms icon lost theme contrast");
                check(window.assembly_mode_button_->palette().color(QPalette::ButtonText)==application.palette().color(QPalette::ButtonText),"Inactive Assembly button retained the previous theme text color");
                const auto* navigation=window.document_kind_button_;
                const auto expected=settings.theme==QStringLiteral("light")
                    ? QColor(Qt::black) : application.palette().color(QPalette::ButtonText);
                check(navigation&&navigation->isVisible()&&!navigation->text().isEmpty()&&
                    navigation->palette().color(QPalette::ButtonText)==expected,
                    "Tree drawing shortcut retained the previous theme text color");
                group_menu("assembly-mechanisms-group",{},true);group_menu("assembly-model-group",{},false);
                check(window.grab().save(QString::fromStdWString((directory/(std::string("assembly-modes-")+language+"-"+theme+".png")).wstring())),"Assembly mode capture failed");
            }
            // Nested editing remains owned by the immediate Assembly. The
            // top-level context and independent per-document mode stay intact.
            bool owner_action_found=false;
            QTreeWidgetItem* section_owner{};
            QRect section_target;QElapsedTimer layout_wait;layout_wait.start();
            do {
                // Theme/layout delivery can rebuild the Tree. Reacquire by
                // stable occurrence identity rather than use a retired item.
                section_owner=row("document-sections",outer_path);check(section_owner,"Passive Sections row is missing");
                for(auto* p=section_owner->parent();p;p=p->parent())p->setExpanded(true);
                tree->doItemsLayout();tree->scrollToItem(section_owner,QAbstractItemView::PositionAtCenter);flush();
                section_owner=row("document-sections",outer_path);check(section_owner,"Passive Sections row disappeared after layout");
                section_target=tree->visualItemRect(section_owner).intersected(tree->viewport()->rect());
                if(!section_target.isEmpty()&&tree->itemAt(section_target.center())==section_owner)break;
                application.processEvents(QEventLoop::AllEvents,20);
            }while(layout_wait.elapsed()<1000);
            if(section_target.isEmpty()||tree->itemAt(section_target.center())!=section_owner) {
                static_cast<void>(window.grab().save(QString::fromStdWString((directory/"section-target-failed.png").wstring())));
                const auto rect=tree->visualItemRect(section_owner);const auto viewport=tree->viewport()->rect();
                std::cerr<<"Section target="<<rect.x()<<','<<rect.y()<<','<<rect.width()<<','<<rect.height()
                    <<" viewport="<<viewport.width()<<','<<viewport.height()<<" hidden="<<section_owner->isHidden()<<std::endl;
                for(auto* p=section_owner;p;p=p->parent())std::cerr<<"Ancestor "<<p->text(0).toStdString()<<" expanded="<<p->isExpanded()<<" hidden="<<p->isHidden()<<std::endl;
            }
            check(!section_target.isEmpty()&&tree->itemAt(section_target.center())==section_owner,"Passive Section context target is outside the visible Tree");
            QTimer::singleShot(0,[&] {
                auto* action=window.findChild<QAction*>("activateSectionOwnerAction");
                if(auto* menu=action?qobject_cast<QMenu*>(action->parent()):nullptr) {
                    owner_action_found=action&&!menu->findChild<QAction*>("renameTreeItemAction");
                    if(action) {menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);}
                    else menu->close();
                }
            });
            tree->customContextMenuRequested(section_target.center());flush();
            check(owner_action_found,"Passive Sections did not offer only their owning occurrence activation");
            check(window.workspace_.active_document_id()==nested.document_id&&window.workspace_.displayed_document_id()==top.document_id&&assembly_action->isChecked(),"Nested Assembly changed display/owner/mode");
            check(row("part-occurrence",inner_path)->parent()==row("assembly-model-group",outer_path)&&
                window.tree_item_reorder_enabled(row("part-occurrence",inner_path)),"Nested grouping changed immediate history ownership");
#include "nested_sections_ui_verification.inc"
            window.mechanisms_mode_button_->click();flush();
            check(window.activate_occurrence_for_test(inner_path),"Nested Part activation failed");flush();
            check(window.workspace_.active_document_id()==part.document_id&&window.workspace_.displayed_document_id()==top.document_id&&
                !mechanisms_action->isEnabled()&&!window.mechanisms_mode_button_->isVisible()&&window.modeling_mode_button_->isVisible(),"Part inherited Assembly Mechanisms mode");
            activate_top();flush();
            check(window.workspace_.active_document_id()==top.document_id&&assembly_action->isChecked(),"Top Assembly group did not restore ownership");
            check(window.activate_occurrence_for_test(outer_path),"Nested Assembly reactivation failed");flush();
            check(mechanisms_action->isChecked(),"Nested Assembly did not retain its own mode");
            group_menu("assembly-mechanisms-group",outer_path,true);group_menu("assembly-model-group",outer_path,false);
            group_menu("assembly-mechanisms-group",repeated_path,false);group_menu("assembly-mechanisms-group",{},false);
            activate_top();flush();
            check(assembly_action->isChecked()&&kernel::body_calculation_count.load()==calls,"Context activation recalculated material or lost top mode");
            enum class Route { MechanismPanel, Insert, AssemblyInsert, Tree };
            for(auto route:{Route::MechanismPanel,Route::Insert,Route::AssemblyInsert,Route::Tree}) {
                check(assembly_action->isChecked(),"Expected Assembly mode before switching to Mechanisms");
                const bool panel=route==Route::MechanismPanel||route==Route::Insert;
                if(panel){window.mechanisms_mode_button_->click();flush();}
                auto* create=window.findChild<QAction*>("createMechanismAction");
                auto* control=qobject_cast<QToolButton*>(toolbar->widgetForAction(create));
                check(create&&((control&&control->isVisible())==panel)&&create->isEnabled()&&
                    create->text()==settings.qt_translations.value("Create mechanism"),"Create mechanism visibility or translation is incorrect");
                auto* owner=window.workspace_.open_assembly(top.document_id);const auto before=owner->session.document().serialized();
                const auto revision=owner->session.revision();const auto camera=window.viewer_->camera_state();
                check(window.command_insert_menu_->actions().contains(create),"Create mechanism missing from Insert in Mechanisms mode");
                if(route==Route::Tree)group_menu("assembly-mechanisms-group",{},false,true);
                else if(route==Route::Insert||route==Route::AssemblyInsert)create->trigger();
                else control->click();
                flush();
                if(route==Route::MechanismPanel&&qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")) {
                    QEventLoop capture;QTimer::singleShot(250,&capture,&QEventLoop::quit);capture.exec();
                }
                std::cout<<"Mechanism creation route="<<static_cast<int>(route)<<" revision="<<revision<<" -> "<<owner->session.revision()
                    <<" count="<<owner->session.document().mechanisms.size()<<" checked="<<mechanisms_action->isChecked()
                    <<" selected="<<window.selected_mechanism_id()<<std::endl;
                check(owner->session.revision()>revision&&owner->session.history_revision(false)==revision&&owner->session.document().mechanisms.size()==1&&mechanisms_action->isChecked()&&
                    window.selected_mechanism_id()==owner->session.document().mechanisms.front().id,"Creation did not activate one explicit mechanism");
                check(window.viewer_->camera_state()==camera&&kernel::body_calculation_count.load()==calls,
                    "Mechanism creation changed camera/datum scale or calculated material");
                window.undo_action_->trigger();flush();check(owner->session.document().serialized()==before,"New mechanism Undo changed Assembly contents");
                window.redo_action_->trigger();flush();check(owner->session.document().mechanisms.size()==1,"New mechanism Redo failed");
                window.undo_action_->trigger();flush();activate_top();
            }
            window.render_mode_button_->click();flush();
            window.mechanisms_mode_button_->click();flush();
            window.assembly_mode_button_->click();flush();check_authoring();
            prototype->trigger();flush();
            auto* feature_dialog=window.findChild<QDialog*>("featurePropertiesDialog");
            check(feature_dialog&&feature_dialog->isVisible(),"Feature did not open after Render and Mechanisms");
            feature_dialog->reject();flush();
            {
                auto* child=window.workspace_.open_assembly(nested.document_id);
                const auto original=child->session.document().serialized();
                const auto top_revision=window.workspace_.open_assembly(top.document_id)->session.revision();
                group_menu("assembly-mechanisms-group",repeated_path,false,true);
                check(window.workspace_.active_document_id()==nested.document_id&&window.workspace_.active_occurrence_path()==repeated_path&&
                    mechanisms_action->isChecked()&&child->session.document().mechanisms.size()==1&&
                    window.selected_mechanism_id()==child->session.document().mechanisms.front().id&&
                    window.workspace_.open_assembly(top.document_id)->session.revision()==top_revision,
                    "Mechanisms menu did not create in the selected nested owner");
                window.undo_action_->trigger();flush();
                check(child->session.document().serialized()==original,"Nested mechanism creation Undo failed");
                activate_top();
            }
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved=assembly::AssemblyDocument::load(top_path);
            check(saved.components.size()==2&&saved.components.front().occurrence_id==outer.occurrence_id&&saved.complete_history_order()==top.complete_history_order(),"Presentation groups changed native Assembly history");
#include "manual_mechanism_ui_verification.inc"
#include "mechanism_definition_ui_verification.inc"
        }
        std::cout<<"Assembly modes: seven languages, Light/Dark/Light, ordered groups, empty application, mouse activation, nested ownership, history cursor/reorder, native save and zero calculation passed\n";
        std::cout<<"Manual mechanism workspace: 15 four-bar/nested/limited-slider cases, five localized unsupported-drive rejections, real drag/reset/Escape/middle-OK/Cancel/source replacement, resizing and unchanged native state passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"Assembly modes: "<<error.what()<<'\n';return 1;}
}
}
