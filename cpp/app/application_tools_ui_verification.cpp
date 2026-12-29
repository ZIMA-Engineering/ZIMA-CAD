#include "gui_verification.hpp"

#include "application_settings.hpp"
#include "assembly_workspace_window.hpp"
#include "surface_thicken_dialog.hpp"
#include "panel_hem_dialog.hpp"
#include "seam_inspection_dialog.hpp"
#include "document_tools_dialogs.hpp"
#include "drawing_window.hpp"
#include "primitive_properties_dialog.hpp"
#include "sketch_properties_dialog.hpp"
#include "workspace/workspace_internal.hpp"

#include <zima/document/bend.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/profile_status.hpp>
#include <zima/document/sheet_profile.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/workspace/model_calculation.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QFileDialog>
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QMenu>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace zima::app {
void verify_component_sets_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);

int verify_application_tools_ui(QApplication& application,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_segment(0,0,10,0));
        auto feature=document::PartDocument::create_extrusion_container(sketch.id);sketch.owner_container_id=feature.id;
        feature.extrusion.result_type=document::ProfileResultType::Surface;feature.extrusion.height=3;feature.extrusion.length_forward=3;
        part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Application tools");graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        kernel::OcctKernel kernel;const auto path=directory/"application-tools.prtz";part.save(path,kernel.evaluate_history(part.kernel_operations()));
        const auto other_path=directory/"application-other.prtz";
        auto other_part=document::PartDocument::create_default();document::BodyHistoryGraph other_graph;
        static_cast<void>(other_graph.create_body("Other application"));
        auto panel_sketch=sketcher::Sketch::create_default();
        static_cast<void>(panel_sketch.add_rectangle(-20,-.35,20,.35));
        auto plate=document::PartDocument::create_extrusion_container(panel_sketch.id);
        panel_sketch.owner_container_id=plate.id;
        plate.extrusion.length_forward=100.;plate.extrusion.height=100.;
        other_graph.insert({document::PartHistoryKind::Feature,plate.id});
        other_part.history={plate};other_part.sketches={panel_sketch};other_part.set_body_history(other_graph);
        other_part.resolve_constructions();other_part.save(other_path,kernel.evaluate_history(other_part.kernel_operations()));
        const auto drawing_path=directory/"application-drawing.drwz";drawing::DrawingDocument::create_default().save(drawing_path);
        const auto assembly_path=directory/"application-assembly.asmz";
        auto assembly_document=assembly::AssemblyDocument::create_default();
        const auto assembly_occurrence=assembly::AssemblyDocument::create_part_occurrence(
            "Application Part",part.document_id,path.filename(),
            kernel.evaluate_history(part.kernel_operations()).back());
        assembly_document.components={assembly_occurrence};
        assembly_document.save(assembly_path);
        const auto assembly_occurrence_path=assembly::InstancePath{{
            assembly_occurrence.occurrence_id}}.encoded();
        app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(directory)));window.resize(1200,900);window.show();
        const auto capture = [&](const char* name) {
            return window.grab().save(QString::fromStdString(document::path_to_utf8(directory / name)));
        };
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Application fixture failed to open");flush();
        check(activate_test_body(application,window,body),"Cannot activate application fixture body");flush();
        auto* tabs=window.findChild<QTabBar*>("documentTabs");auto* menu=window.findChild<QMenu*>("insertMenu");
        auto* modeling=window.findChild<QAction*>("applicationModeAction0");
        auto* assembly=window.findChild<QAction*>("applicationModeAction1");
        auto* sheet=window.findChild<QAction*>("applicationModeAction2");
        auto* surface=window.findChild<QAction*>("applicationModeAction3");
        auto* extrusion=window.findChild<QAction*>("extrusionAction");
        auto* modeling_feature=window.findChild<QAction*>("featurePrototypeAction");
        const auto selector=[&]{return window.findChild<QToolButton*>("modelingModeButton");};
        const auto assembly_button=[&]{return window.findChild<QToolButton*>("assemblyModeButton");};
        const auto sheet_button=[&]{return window.findChild<QToolButton*>("sheetMetalModeButton");};
        const auto surface_button=[&]{return window.findChild<QToolButton*>("surfaceModeButton");};
        check(tabs&&menu&&modeling&&assembly&&sheet&&surface&&extrusion&&selector()&&
            assembly_button()&&sheet_button()&&surface_button(),"Application controls missing");
        check(selector()->defaultAction()==modeling&&sheet_button()->defaultAction()==sheet&&
            !selector()->icon().isNull()&&!sheet_button()->icon().isNull()&&
            selector()->parentWidget()==sheet_button()->parentWidget()&&
            selector()->parentWidget()->objectName()=="applicationModeSelector"&&
            selector()->y()==sheet_button()->y()&&selector()->x()<sheet_button()->x()&&
            selector()->height()==26&&sheet_button()->height()==26&&
            surface_button()->height()==26&&
            !assembly_button()->isVisible()&&surface_button()->isVisible()&&
            std::abs(selector()->parentWidget()->geometry().right()-
                selector()->parentWidget()->parentWidget()->rect().right())<=1&&
            !window.findChild<QToolBar*>("toolsToolbar")->actions().contains(modeling)&&
            !window.findChild<QToolBar*>("toolsToolbar")->actions().contains(sheet),
            "Part application buttons are not a fixed right-aligned toolbar group");
        window.resize(900,700);flush();
        check(selector()->isVisible()&&sheet_button()->isVisible()&&
            surface_button()->isVisible()&&!assembly_button()->isVisible()&&
            selector()->height()==26&&sheet_button()->height()==26&&
            surface_button()->height()==26&&
            std::abs(selector()->parentWidget()->geometry().right()-
                selector()->parentWidget()->parentWidget()->rect().right())<=1,
            "Compact width hid or moved Part application buttons");
        window.resize(1200,900);flush();
        for(const bool dark:{false,true,false}) {
            auto settings=app::ApplicationSettings{};settings.theme=dark?"dark":"light";
            app::apply_application_appearance(application,settings);flush();
            check(!selector()->icon().pixmap(24,24).isNull()&&
                !sheet_button()->icon().pixmap(24,24).isNull()&&
                !surface_button()->icon().pixmap(24,24).isNull(),
                "Mode icons disappeared after a live theme change");
            window.grab().save(QString::fromStdString(document::path_to_utf8((directory/(dark?"application-modes-dark.png":"application-modes-light.png")))));
        }
        modeling->trigger();flush();
        check(modeling_feature&&menu->actions().contains(modeling_feature)&&modeling->isChecked(),"Modeling Insert commands missing");
        auto* application_toolbar=window.findChild<QToolBar*>("toolsToolbar");
        const auto commands=application_toolbar->actions();
        auto* block=window.findChild<QAction*>("insertPartBlockAction");
        check(!commands.contains(modeling_feature)&&block&&commands.size()>=2&&commands.back()==block&&
            commands.at(commands.size()-2)==window.findChild<QAction*>("insertSymbolAction")&&menu->actions().contains(block),
            "Modeling must keep Feature in Insert and place Block below Symbol");
        auto* stock=window.findChild<QAction*>("insertStockAction");
        check(stock&&commands.contains(stock)&&commands.indexOf(stock)<commands.size()-2&&
              menu->actions().contains(stock),"Insert into Body must precede the Symbol and Block group");
        for(int i=0;i<6;++i)
            check(commands.contains(window.findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i))),
                "Missing direct modeling shortcut");
        surface_button()->click();flush();
        const std::array surface_commands{
            "generalSurfaceAction","boundarySurfaceAction",
            "surfaceSewingAction","surfaceIntersectionAction",
            "surfaceTrimAction","surfaceFromSolidAction",
            "surfaceThickenAction"};
        check(surface_button()->isChecked()&&surface->isChecked()&&
            std::ranges::all_of(surface_commands,[&](const char* name) {
                auto* action=window.findChild<QAction*>(name);
                return action&&application_toolbar->actions().contains(action)&&
                    menu->actions().contains(action);
            })&&std::ranges::none_of(std::array{
                    "featurePrototypeAction","curve3DAction","sweep2dAction",
                    "sweep3DAction","helicalSweepAction","loftAction"},
                [&](const char* name) {
                    return menu->actions().contains(window.findChild<QAction*>(name));
                })&&!menu->actions().contains(window.findChild<QAction*>("threadAction"))&&
            application_toolbar->actions().indexOf(window.findChild<QAction*>("filletAction"))>
                application_toolbar->actions().indexOf(window.findChild<QAction*>("surfaceThickenAction"))&&
            application_toolbar->actions().indexOf(window.findChild<QAction*>("chamferAction"))>
                application_toolbar->actions().indexOf(window.findChild<QAction*>("filletAction")),
            "Surface application is not limited to its ordered surface command group");
        selector()->click();flush();
        sheet_button()->click();flush();
        check(sheet_button()->isChecked()&&!selector()->isChecked()&&!menu->actions().contains(extrusion),"Button did not switch application and Insert commands");
        auto* sheet_properties=window.findChild<QAction*>("sheetMetalPropertiesAction");auto* toolbar=window.findChild<QToolBar*>("toolsToolbar");
        check(sheet_properties&&!sheet_properties->icon().isNull()&&toolbar->actions().contains(sheet_properties),"Sheet properties command missing");
        auto* selection=window.findChild<QAction*>("viewSelectionAction");
        check(selection&&toolbar->actions().indexOf(selection)<toolbar->actions().indexOf(sheet_properties),"Sheet properties must follow Selection");
        const auto settings_dialog=[&]{return dynamic_cast<app::FileSettingsDialog*>(window.findChild<QDialog*>("fileSettingsDialog"));};
        sheet_properties->trigger();flush();auto* file=settings_dialog();
        check(file&&file->findChild<QTabWidget*>("fileSettingsPages")->currentIndex()==1,"Sheet shortcut did not open File Settings sheet page");
        auto* cut_tolerance=file->findChild<QDoubleSpinBox*>("sheetCutTolerance");
        check(cut_tolerance&&cut_tolerance->value()==.05,"File Settings lost the document Sheet Cut tolerance");
        cut_tolerance->setValue(.025);
        check(file->findChild<QDoubleSpinBox*>("sheetMetalThickness")->isEnabled()&&file->findChild<QDoubleSpinBox*>("sheetMetalThickness")->value()==1.,"Sheet thickness must start at an editable 1 mm");
        file->findChild<QDoubleSpinBox*>("sheetMetalThickness")->setValue(2.5);
        file->findChild<QDoubleSpinBox*>("sheetMetalKFactor")->setValue(.42);
        file->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        window.findChild<QAction*>("fileSettingsAction")->trigger();flush();file=settings_dialog();
        check(file&&file->findChild<QTabWidget*>("fileSettingsPages")->currentIndex()==0&&file->findChild<QDoubleSpinBox*>("sheetMetalThickness")->value()==1.,"Cancel committed pending sheet settings");
        check(file->findChild<QDoubleSpinBox*>("sheetCutTolerance")->value()==.05,"Cancel committed pending cut tolerance");
        sheet_properties->trigger();flush();check(file->findChild<QTabWidget*>("fileSettingsPages")->currentIndex()==1,"Shortcut did not reuse open File Settings");
        file->findChild<QDoubleSpinBox*>("sheetMetalThickness")->setValue(2.5);file->findChild<QDoubleSpinBox*>("sheetMetalKFactor")->setValue(.42);
        file->findChild<QDoubleSpinBox*>("sheetCutTolerance")->setValue(.025);
        check(capture("sheet-metal-settings.png"),"Sheet properties screenshot failed");
        auto* model_view=window.findChild<QOpenGLWidget*>();const QPointF click(50,50);
        QMouseEvent middle(QEvent::MouseButtonDblClick,click,QPointF(model_view->mapToGlobal(click.toPoint())),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(model_view,&middle);
        flush();
        check(!settings_dialog(),"View middle-button double-click did not confirm sheet settings");
        check(selector()->isEnabled(),"Sheet settings left application selector disabled");
        auto* panel_action=window.findChild<QAction*>("sheetFromSurfaceAction");
        check(panel_action&&toolbar->actions().contains(panel_action)&&panel_action->isEnabled(),"Sheet from Surface missing");
        panel_action->trigger();flush();
        auto* sheet_panel=window.findChild<QDialog*>("surfaceThickenDialog");
        check(sheet_panel&&sheet_panel->findChild<QDoubleSpinBox*>("surfaceThickenThickness")->value()==2.5,
            "Sheet panel did not inherit thickness");
        auto* skin_side=sheet_panel->findChild<QComboBox*>("surfaceThickenSide");
        check(skin_side&&skin_side->count()==2&&skin_side->currentIndex()==1,"Sheet panel must preserve one skin");
        sheet_panel->reject();flush();
        {
            auto* action=window.findChild<QAction*>("panelBlankAction");
            check(action&&toolbar->actions().contains(action)&&action->isEnabled(),"Missing blank estimate");
            action->trigger();flush();
            auto* blank=dynamic_cast<app::SurfaceThickenDialog*>(window.findChild<QDialog*>("surfaceThickenDialog"));
            check(blank&&blank->findChild<QDoubleSpinBox*>("panelBlankSpine")->value()==50.,"Blank spine default");
            auto* view=dynamic_cast<viewer::MeshView*>(model_view);
            check(view,"No model view for blank");
            const auto& faces=view->mesh().triangle_references;
            const auto face=std::ranges::find_if(faces,[](const auto& f){return f.surface_result;});
            check(face!=faces.end(),"Missing exact surface for blank");
            blank->set_face({face->owner_id,face->semantic_key,{}});flush();
            blank->findChild<QLineEdit*>("surfaceThickenName")->setText("Blank test");
            blank->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(!window.findChild<QDialog*>("surfaceThickenDialog"),"Cannot confirm blank");
            const auto has_blank=[&] {
                for(QTreeWidgetItemIterator it(window.findChild<QTreeWidget*>("documentTree"));*it;++it)
                    if((*it)->text(0).contains("Blank test"))return true;
                return false;
            };
            check(has_blank(),"Editable blank not in tree");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(!has_blank(),"Blank Undo");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(has_blank(),"Blank Redo");
            window.findChild<QAction*>("undoAction")->trigger();flush();
        }
        auto* hem_action=window.findChild<QAction*>("sheetHemAction");
        check(hem_action&&toolbar->actions().contains(hem_action)&&hem_action->isEnabled(),"Missing independent hem action");
        hem_action->trigger();flush();
        auto* hem_stage=window.findChild<QComboBox*>("panelHemStage");
        check(hem_stage&&hem_stage->isVisible()&&hem_stage->count()==3,"Missing hem stages");
        auto* hem_gauge=window.findChild<QDoubleSpinBox*>("panelHemThickness");
        check(hem_gauge&&hem_gauge->isVisible()&&hem_gauge->value()==2.5,"Hem did not inherit sheet gauge");
        auto* hem_dialog=dynamic_cast<PanelHemDialog*>(window.findChild<QDialog*>("panelHemDialog"));
        check(hem_dialog,"Hem properties missing");
        hem_stage->setCurrentIndex(1);flush();hem_dialog->reject();flush();
        selector()->click();flush();
        check(modeling->isChecked()&&menu->actions().contains(modeling_feature),"Cannot return to Modeling after confirming sheet settings");
        sheet->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::sheet_metal_defaults(document::PartDocument::load(path))==document::SheetMetalDefaults{2.5,.42},"Sheet properties did not persist to the native Part");
        check(std::stod(document::PartDocument::load(path).document_precision.at("sheet_cut_tolerance"))==.025,
            "File Settings did not persist the Sheet Cut tolerance");
        window.findChild<QAction*>("fileSettingsAction")->trigger();flush();file=settings_dialog();
        check(file->findChild<QDoubleSpinBox*>("sheetMetalThickness")->value()==2.5&&file->findChild<QDoubleSpinBox*>("sheetMetalKFactor")->value()==.42,"File Settings disagrees with Sheet properties");
        file->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        auto* selector_after_cancel=selector();
        check(selector_after_cancel&&selector_after_cancel->isEnabled(),"Cancelling File Settings removed or disabled the application selector");
        window.findChild<QAction*>("regenerateDocumentAction")->trigger();flush();
        check(sheet->isChecked()&&sheet_button()->isChecked(),"Refresh lost Sheet Metal choice");
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(other_path))),"Other Part failed to open");flush();
        auto* other_selector=selector();
        check(modeling->isChecked()&&other_selector&&other_selector->isChecked(),"New Part inherited another Part application or lost its Modeling selector");
        {
            sheet->trigger();flush();
            auto editor=[&](){return dynamic_cast<PanelHemDialog*>(window.findChild<QDialog*>("panelHemDialog"));};
            {
                auto* action=window.findChild<QAction*>("inspectSeamAction");
                check(action,"Continuity inspector missing");
                const auto before=kernel::body_calculation_count.load();
                action->trigger();flush();
                auto* inspector=dynamic_cast<SeamInspectionDialog*>(window.findChild<QDialog*>("seamInspectionDialog"));
                check(inspector,"Cannot open continuity inspector");
                auto* view=dynamic_cast<viewer::MeshView*>(model_view);
                const auto& edges=view->mesh().edges;
                auto edge=std::ranges::find_if(edges,[](const auto& e){return e.reference.valid()&&e.edge_treatment_side_references.size()==2;});
                check(edge!=edges.end(),"Inspector edge missing");
                inspector->select_edge({edge->reference.owner_id,edge->reference.semantic_key,{}},QStringLiteral("Panel"));
                flush();
                auto* table=inspector->findChild<QTableWidget*>("seamInspectionResults");
                check(table&&table->item(1,1)->text().startsWith("90")&&table->item(4,1)->text().startsWith("0"),
                    "Continuity inspector did not measure perpendicular planes");
                check(capture("continuity.png"),"Continuity inspector screenshot");
                inspector->reject();flush();
                check(kernel::body_calculation_count.load()==before,"Continuity inspection calculated a body");
            }
            window.findChild<QAction*>("sheetHemAction")->trigger();flush();
            auto* dialog=editor();check(dialog,"Cannot open hem");
            const auto draft=dialog->pending;
            check(draft.surface_thicken.hem&&draft.surface_thicken.hem->stage==1,"Cancelled stage leaked to next hem");
            const auto calls=kernel::body_calculation_count.load();
            auto* view=dynamic_cast<viewer::MeshView*>(model_view);
            const auto& mesh=view->mesh();
            const auto edge=std::ranges::find_if(mesh.edges,[](const auto& e){
                return e.edge_treatment_side_references.size()==2&&e.points.size()>=2&&
                    std::ranges::all_of(e.points,[](auto p){return std::abs(p.x+20)<1.e-6&&std::abs(p.y+.35)<1.e-6;});
            });
            check(edge!=mesh.edges.end(),"Hem rail is missing");
            const auto face=std::ranges::find_if(mesh.triangle_references,[&](const auto& f){
                return f.surface&&std::abs(f.surface->axis.y)>.99&&
                    (f==edge->edge_treatment_side_references[0]||f==edge->edge_treatment_side_references[1]);
            });
            check(face!=mesh.triangle_references.end(),"Hem skin is missing");
            viewer::ViewerCandidate pick;
            pick.kind=viewer::CandidateKind::Face;pick.geometry=viewer::CandidateGeometry::Display;
            pick.owner_id=face->owner_id;pick.semantic_key=face->semantic_key;
            check(view->candidate_filter()&&view->candidate_filter()(pick),"Skin was filtered out");
            dialog->set_face({face->owner_id,face->semantic_key,{}});
            pick.kind=viewer::CandidateKind::Edge;pick.owner_id=edge->reference.owner_id;
            pick.semantic_key=edge->reference.semantic_key;
            check(view->candidate_filter()(pick),"Incident edge was filtered out");
            auto unrelated=pick;unrelated.semantic_key="unrelated";
            check(!view->candidate_filter()(unrelated),"Unrelated edge was offered");
            dialog->set_edge({pick.owner_id,pick.semantic_key,{}});
            const auto click_stage=[&](int n){
                auto* sections=dialog->findChild<QWidget*>("panelHemSections");
                auto* combo=dialog->findChild<QComboBox*>("panelHemStage");
                check(sections&&combo&&sections->isVisible(),"Missing hem section selector");
                QPointF at(sections->width()*(n-.5)/3.,sections->height()/2.);
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                    QMouseEvent mouse(type,at,sections->mapToGlobal(at),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(sections,&mouse);
                }
                flush();
                check(combo->currentIndex()==n-1&&dialog->pending.surface_thicken.hem->stage==n&&
                      dialog->findChild<QDoubleSpinBox*>("hem_angle")->isEnabled()==(n==1),
                      "Section click did not synchronize the hem draft");
            };
            const auto clear_reference=[&](int index){
                auto* refs=dialog->findChild<QTableWidget*>("panelHemReferences");
                auto* remove=refs->cellWidget(index,1)->findChild<QPushButton*>();
                check(remove&&remove->isVisible(),"Missing hem clear button");
                remove->click();flush();
                check(!remove->isVisible()&&!dialog->inspected(index)&&dialog->active_row()==index,
                      "Clearing a hem reference did not restore entry");
            };
            clear_reference(1);
            check(dialog->pending.surface_thicken.face.valid()&&dialog->inspected(0)&&
                  !dialog->pending.surface_thicken.hem->edge.valid()&&view->candidate_filter()(pick),
                  "Clearing the edge lost the skin or disabled re-entry");
            dialog->set_edge({pick.owner_id,pick.semantic_key,{}});
            clear_reference(0);
            check(!dialog->pending.surface_thicken.face.valid()&&!dialog->pending.surface_thicken.hem->edge.valid()&&
                  !dialog->inspected(1)&&!view->candidate_filter()(pick),"Clearing the skin retained its edge");
            dialog->set_face({face->owner_id,face->semantic_key,{}});
            dialog->set_edge({pick.owner_id,pick.semantic_key,{}});
            click_stage(3);click_stage(2);click_stage(1);
            dialog->findChild<QDoubleSpinBox*>("hem_angle")->setValue(75.);
            dialog->findChild<QDoubleSpinBox*>("panelHemThickness")->setValue(.7);
            dialog->findChild<QComboBox*>("panelHemProfile")->setCurrentIndex(2);
            dialog->findChild<QComboBox*>("panelHemStage")->setCurrentIndex(1);flush();
            click_stage(3);
            check(kernel::body_calculation_count.load()==calls,"Hem preview calculated a body");
            check(capture("panel-hem.png"),"Hem screenshot");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor(),"Hem could not be committed");
            auto row=[&]() -> QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(window.findChild<QTreeWidget*>("documentTree"));*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==draft.id&&
                       (*it)->data(0,Qt::UserRole+3)=="part-container")return *it;
                return nullptr;
            };
            check(row(),"Hem history row missing");
            const auto saved_count=kernel::body_calculation_count.load();
            window.show_parameter_dimensions(draft.id);flush();
            check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){
                return d.reference.owner_id==draft.id&&d.reference.semantic_key=="parameter:hem_stage"&&
                    d.label_only&&d.display_text_override=="[3]";
            }),"Hem stage label missing from View");
            check(capture("panel-hem-state.png"),"Hem inspection screenshot");
            const auto select_in_view=[&](int from,int to){
                view->fit_all();flush();
                const auto& dimensions=view->mesh().dimensions;
                const auto found=std::ranges::find_if(dimensions,[&](const auto& d){
                    return d.reference.owner_id==draft.id&&d.reference.semantic_key=="parameter:hem_stage";
                });
                check(found!=dimensions.end()&&found->driving&&found->value==from,"Hem stage is not editable in View");
                viewer::ViewerCandidate value;
                value.kind=viewer::CandidateKind::Dimension;value.owner_id=draft.id;
                value.semantic_key=found->reference.semantic_key;value.instance_path=found->reference.instance_path;
                value.geometry_index=static_cast<std::size_t>(found-dimensions.begin());
                const auto at=view->candidate_dimension_label_position(value);
                check(at.has_value(),"Hem stage has no label position");
                const auto start=kernel::body_calculation_count.load();
                QMouseEvent mouse(QEvent::MouseButtonDblClick,QPointF(*at),QPointF(view->mapToGlobal(*at)),
                                  Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&mouse);flush();
                auto* select=view->findChild<QComboBox*>("inlineHemStageEdit");
                check(select&&select->currentIndex()==from-1&&select->count()==3,"Missing hem stage editor in View");
                check(kernel::body_calculation_count.load()==start,"Opening hem stage selector calculated a body");
                if(to){
                    select->setCurrentIndex(to-1);
                    QMetaObject::invokeMethod(select,"activated",Qt::DirectConnection,Q_ARG(int,to-1));
                }
                select->hidePopup();flush();
                check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){
                    return d.reference.owner_id==draft.id&&d.reference.semantic_key=="parameter:hem_stage"&&
                        d.display_text_override=="["+std::to_string(to?to:from)+"]";
                }),"View did not refresh the hem stage");
            };
            select_in_view(3,0);select_in_view(3,3);
            check(window.finish_parameter_dimensions(),"Cannot close panel hem inspection");flush();
            check(kernel::body_calculation_count.load()==saved_count,"Hem inspection calculated a body");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(!row(),"Hem Undo");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(row(),"Hem Redo");
            window.show_tree_item_properties(row());flush();
            dialog=editor();
            check(dialog&&dialog->pending.surface_thicken.hem->stage==3&&dialog->pending.surface_thicken.hem->opening==75.,"Hem edit lost stage or angle");
            const auto before=kernel::body_calculation_count.load();
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&kernel::body_calculation_count.load()==before,"Unchanged hem recalculated");
            window.show_tree_item_properties(row());flush();dialog=editor();
            click_stage(2);clear_reference(0);dialog->reject();flush();
            window.show_tree_item_properties(row());flush();dialog=editor();
            check(dialog&&dialog->pending.surface_thicken.face.valid()&&dialog->pending.surface_thicken.hem->edge.valid()&&
                  dialog->pending.surface_thicken.hem->stage==3,"Cancel changed hem references or stage");
            click_stage(1);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor(),"Could not open hem via the section image");
            window.show_parameter_dimensions(draft.id);flush();
            const auto open_vertices=view->mesh().vertices;
            select_in_view(1,3);
            check(view->mesh().vertices!=open_vertices,"Closing the hem did not change its geometry");
            select_in_view(3,2);
            check(window.finish_parameter_dimensions(),"Cannot finish hem inspection");flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved=document::PartDocument::load(other_path);
            const auto* restored=saved.find_container(draft.id);
            check(restored&&restored->surface_thicken.hem&&restored->surface_thicken.hem->stage==2&&
                restored->surface_thicken.hem->opening==75.,"View stage or opening angle did not persist");
            for(int expected:{3,1,3}){
                window.findChild<QAction*>("undoAction")->trigger();flush();
                window.show_tree_item_properties(row());flush();dialog=editor();
                check(dialog&&dialog->pending.surface_thicken.hem->stage==expected,"Hem stage Undo mismatch");
                dialog->reject();flush();
            }
            window.findChild<QAction*>("undoAction")->trigger();flush();check(!row(),"Unchanged hem inserted history");
            modeling->trigger();flush();
        }
        tabs->setCurrentIndex(0);flush();check(sheet->isChecked(),"Tab switch lost per-document application");
        selector()->click();flush();check(selector()->isChecked()&&!sheet_button()->isChecked()&&menu->actions().contains(modeling_feature),"Mode button failed to sync Applications menu");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto marker=[&]{return tabs->tabButton(tabs->currentIndex(),QTabBar::RightSide)->findChild<QLabel*>("documentTabDirtyMarker");};
        check(marker()&&marker()->text().isEmpty(),"Clean tab displays dirty marker");const auto clean_width=tabs->tabRect(tabs->currentIndex()).width();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
        check(row,"Application fixture feature row missing");window.show_tree_item_properties(row);flush();
        app::PrimitivePropertiesDialog* dialog{};for(auto* d:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(d);p&&p->isVisible())dialog=p;
        // Ordinary legacy extrusions open in the unified Feature panel. Check
        // its actual result and the owned contour through the same status API.
        const auto open_surface=[&] {
            check(dialog&&dialog->pending_value().feature_kind==document::FeatureKind::Feature&&
                dialog->pending_value().feature.result_type==document::ProfileResultType::Surface,
                "Open Surface properties missing");
            const auto saved=document::PartDocument::load(path);
            check(saved.sketches.size()==1&&saved.sketches.front().owner_container_id==feature.id&&
                document::profile_status(saved.sketches.front())==document::ProfileStatus::Open,
                "Surface lost its open profile");
        };
        open_surface();
        auto* own_sketch=dialog->findChild<QPushButton*>("featureSketchButton");check(own_sketch,"Owned Sketch action missing");own_sketch->click();flush();
        check(menu->actions().contains(window.findChild<QAction*>("sketchSegmentAction"))&&!menu->actions().contains(extrusion),"Sketcher Insert contains wrong commands");
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        dialog=nullptr;for(auto* d:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(d);p&&p->isVisible())dialog=p;
        open_surface();
        auto* types=dialog->findChild<QComboBox*>("featureResult");
        check(types&&types->currentIndex()==1,"Reopening lost Surface result");
        types->setCurrentIndex(2);flush();
        check(dialog->pending_value().feature.result_type==document::ProfileResultType::Thin,"Thin result ignored");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(marker()->text()=="*","Editing did not mark tab dirty");
        check(tabs->tabRect(tabs->currentIndex()).width()==clean_width,"Dirty marker resized tab");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(marker()->text().isEmpty()&&tabs->tabRect(tabs->currentIndex()).width()==clean_width,"Saving resized tab or retained dirty marker");
        const auto changed_profile=document::PartDocument::load(path);
        check(changed_profile.sketches.size()==1&&document::profile_status(changed_profile.sketches.front())==document::ProfileStatus::Open,
            "Result type changed actual profile status");
        check(capture("application-tools-view.png"),"Application screenshot failed");
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(drawing_path))),"Drawing fixture failed to open");flush();
        check(menu->actions().contains(window.findChild<QAction*>("insertDrawingViewAction"))&&!menu->actions().contains(extrusion),"Drawing Insert contains wrong commands");
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(assembly_path))),"Assembly fixture failed to open");flush();
        check(menu->actions().contains(window.findChild<QAction*>("insertComponentAction"))&&
            assembly&&assembly->isChecked()&&assembly->isEnabled()&&
            selector()->parentWidget()->isVisible()&&!selector()->isVisible()&&
            assembly_button()->isVisible()&&!sheet_button()->isVisible()&&
            !surface_button()->isVisible()&&!modeling->isEnabled()&&
            !sheet->isEnabled()&&!surface->isEnabled(),
            "An active Assembly exposes the Part application switcher");
        check(window.activate_occurrence_for_test(assembly_occurrence_path),
            "Cannot activate the application-switcher Part occurrence");flush();
        check(selector()->parentWidget()->isVisible()&&selector()->isVisible()&&
            sheet_button()->isVisible()&&surface_button()->isVisible()&&
            !assembly_button()->isVisible()&&modeling->isChecked()&&
            modeling->isEnabled()&&sheet->isEnabled()&&surface->isEnabled(),
            "Activating a Part occurrence did not expose its Part applications");
        window.deactivate_active_occurrence_for_test();flush();
        check(assembly->isChecked()&&assembly_button()->isVisible()&&!selector()->isVisible(),
            "Returning to the Assembly retained the Part application switcher");
        // Flat creation and editing use the same transient container/Sketch dialog.
        auto flat_part=document::PartDocument::create_default();document::BodyHistoryGraph flat_graph;
        const auto flat_body=flat_graph.create_body("Flat body");flat_part.set_body_history(flat_graph);
        document::set_sheet_metal_defaults(flat_part,{2.,.4});const auto flat_path=directory/"flat-ui.prtz";flat_part.save(flat_path);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(flat_path))),"Flat fixture failed to open");flush();
        check(activate_test_body(application,window,flat_body),"Cannot activate Flat body");sheet->trigger();flush();
        auto* flat_action=window.findChild<QAction*>("flatAction");
        check(flat_action&&!flat_action->icon().isNull()&&menu->actions().contains(flat_action),"Flat toolbar/Insert command missing");
        const auto flat_dialog=[&]{return dynamic_cast<app::SketchPropertiesDialog*>(window.findChild<QDialog*>("flatPropertiesDialog"));};
        flat_action->trigger();flush();auto* flat=flat_dialog();check(flat&&flat->windowType()==Qt::SubWindow,"Flat properties are not internal");
        check(!flat->findChild<QDoubleSpinBox*>("sketchPlaneOffset")->isVisible(),"Flat exposes a profile plane offset");
        auto* flat_thickness=flat->findChild<QDoubleSpinBox*>("flatThickness");auto* flat_override=flat->findChild<QCheckBox*>("flatThicknessOverride");
        check(flat_thickness&&flat_override&&!flat_thickness->isEnabled()&&flat_thickness->value()==2.,"Flat did not inherit thickness");
        flat->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();check(flat_dialog(),"Empty Flat was committed");
        const auto flat_sketch_id=flat->pending_value().first.id;
        check(flat->mutate_sketch(flat_sketch_id,[](auto& s){
            static_cast<void>(s.add_rectangle(0,0,40,30));
            static_cast<void>(s.add_circle(20,15,3));static_cast<void>(s.add_ellipse(8,15,12,15,8,17));
        }),"Cannot edit pending Flat profile");
        flat->findChild<QPushButton*>("sketchOpenButton")->click();flush();check(!flat->isVisible(),"Flat did not open Sketcher");
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();check(flat->isVisible(),"Flat did not return from Sketcher");
        flat_override->setChecked(true);flat_thickness->setValue(3.);flat_override->setChecked(false);
        check(!flat_thickness->isEnabled()&&flat_thickness->value()==2.,"Flat override did not restore document value");
        flat->findChild<QComboBox*>("flatDirection")->setCurrentIndex(2);flush();
        check(capture("flat-properties.png"),"Flat screenshot failed");
        QApplication::sendEvent(model_view,&middle);flush();
        if(flat_dialog()) {
            QString messages;for(auto* label:flat_dialog()->findChildren<QLabel*>())messages+=label->text()+"; ";
            throw std::runtime_error("Flat middle-button confirmation failed: "+messages.toStdString());
        }
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        std::vector<kernel::BodyResult> flat_results;const auto saved_flat=document::PartDocument::load(flat_path,&flat_results);
        check(saved_flat.history.size()==1&&saved_flat.history.front().feature_kind==document::FeatureKind::Flat&&
            saved_flat.history.front().flat.direction==document::ExtrusionDirection::Symmetric,"Flat history/side did not persist");
        const double flat_volume=2*(1200-17*std::acos(-1.));
        check(std::abs(flat_results.back().volume-flat_volume)<1e-5,"Flat GUI created wrong volume");
        const auto flat_row=[&]()->QTreeWidgetItem*{for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==saved_flat.history.front().id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;return nullptr;};
        check(flat_row(),"Flat tree row missing");
        int flat_axes=0;for(int i=0;i<flat_row()->childCount();++i)
            if(flat_row()->child(i)->data(0,Qt::UserRole+5).toString().startsWith("axis:"))++flat_axes;
        check(flat_axes==2,"Flat tree does not expose circle and ellipse axes");
        window.show_tree_item_properties(flat_row());flush();flat=flat_dialog();check(flat,"Flat properties did not reopen");
        flat->findChild<QCheckBox*>("flatThicknessOverride")->setChecked(true);flat->findChild<QDoubleSpinBox*>("flatThickness")->setValue(5.);
        flat->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();flat_results.clear();static_cast<void>(document::PartDocument::load(flat_path,&flat_results));
        check(std::abs(flat_results.back().volume-flat_volume)<1e-5,"Flat Cancel committed pending thickness");
        flat_action->trigger();flush();flat=flat_dialog();flat->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();check(document::PartDocument::load(flat_path).history.size()==1,"Flat Cancel inserted a new feature");
        // Sheet Revolution owns one Sketch and reuses the Revolution dialog.
        auto rotation_part=document::PartDocument::create_default();document::BodyHistoryGraph rotation_graph;
        const auto rotation_body=rotation_graph.create_body("Sheet rotation");rotation_part.set_body_history(rotation_graph);
        document::set_sheet_metal_defaults(rotation_part,{2.,.4});const auto rotation_path=directory/"sheet-rotation-ui.prtz";rotation_part.save(rotation_path);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(rotation_path))),"Sheet rotation fixture failed to open");flush();
        check(activate_test_body(application,window,rotation_body),"Cannot activate sheet rotation body");sheet->trigger();flush();
        auto* rotation_action=window.findChild<QAction*>("sheetRevolutionAction");
        check(rotation_action&&menu->actions().contains(rotation_action),"Sheet Revolution command missing from Insert");
        const auto rotation_dialog=[&]() -> app::PrimitivePropertiesDialog* {
            for(auto* d:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(d);p&&p->isVisible())return p;
            return nullptr;
        };
        rotation_action->trigger();flush();auto* rotation=rotation_dialog();
        check(rotation&&rotation->pending_value().revolution.sheet_metal&&rotation->windowType()==Qt::SubWindow,"Sheet Revolution did not open its shared internal dialog");
        check(!rotation->findChild<QCheckBox*>("sheetRevolutionThicknessOverride")->isChecked()&&
            rotation->findChild<QDoubleSpinBox*>("extrusionThinThickness")->value()==2.,"Sheet Revolution did not inherit thickness");
        check(!rotation->findChild<QDoubleSpinBox*>("profilePlaneOffset")->isVisible(),"Sheet Revolution exposed an extra offset plane");
        rotation->findChild<QPushButton*>("primitiveOwnSketchButton")->click();flush();
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();rotation=rotation_dialog();
        check(rotation&&rotation->pending_value().revolution.sheet_metal,"Returning from the one Sketch lost sheet mode");
        rotation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();check(!rotation_dialog(),"Sheet Revolution OK failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        std::vector<kernel::BodyResult> rotation_results;const auto saved_rotation=document::PartDocument::load(rotation_path,&rotation_results);
        check(saved_rotation.history.size()==1&&saved_rotation.sketches.size()==1&&saved_rotation.history.front().revolution.sheet_metal,"Sheet Revolution saved the wrong feature structure");
        check(!rotation_results.empty()&&std::abs(rotation_results.back().volume-360*std::numbers::pi)<1e-5,"GUI Sheet Revolution volume is incorrect");
        check(capture("sheet-revolution-view.png"),"Sheet Revolution screenshot failed");
        QTreeWidgetItem* rotation_row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==saved_rotation.history.front().id&&
                (*it)->data(0,Qt::UserRole+3)=="part-container")rotation_row=*it;
        check(rotation_row,"Sheet Revolution tree row missing");
        window.show_tree_item_properties(rotation_row);flush();rotation=rotation_dialog();
        check(rotation&&rotation->is_sheet_revolution(),"Sheet Revolution properties lost sheet mode on reopen");
        rotation->findChild<QCheckBox*>("sheetRevolutionThicknessOverride")->setChecked(true);
        rotation->findChild<QDoubleSpinBox*>("extrusionThinThickness")->setValue(3.);
        rotation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();rotation_results.clear();
        static_cast<void>(document::PartDocument::load(rotation_path,&rotation_results));
        check(std::abs(rotation_results.back().volume-360*std::numbers::pi)<1e-5,"Sheet Revolution Cancel committed thickness");
        auto* sheet_cut_action=window.findChild<QAction*>("sheetCutAction");
        check(sheet_cut_action&&menu->actions().contains(sheet_cut_action),"Sheet Cut is missing from the Sheet Metal toolbar/Insert");
        sheet_cut_action->trigger();flush();auto* sheet_cut=rotation_dialog();
        check(sheet_cut&&sheet_cut->pending_value().extrusion.sheet_cut&&sheet_cut->windowType()==Qt::SubWindow,"Sheet Cut did not open its shared internal dialog");
        auto* cut_extent=sheet_cut->findChild<QComboBox*>("extrusionExtentMode");
        auto* cut_direction=sheet_cut->findChild<QComboBox*>("extrusionDirection");
        auto* cut_forward=sheet_cut->findChild<QComboBox*>("extrusionForwardEndCondition");
        auto* cut_reverse=sheet_cut->findChild<QComboBox*>("extrusionReverseEndCondition");
        auto* cut_length=sheet_cut->findChild<QDoubleSpinBox*>("extrusionHeight");
        auto* cut_reverse_length=sheet_cut->findChild<QDoubleSpinBox*>("extrusionReverseLength");
        auto* cut_type=sheet_cut->findChild<QComboBox*>("profileResultType");
        auto* cut_method=sheet_cut->findChild<QComboBox*>("sheetCutMethod");
        check(cut_method&&cut_method->isVisible()&&cut_method->count()==2&&
            cut_method->currentData()=="surface"&&!sheet_cut->pending_value().extrusion.sheet_cut_clearance,
            "Sheet Cut must default to its existing surface calculation");
        auto* cut_symmetric=sheet_cut->findChild<QCheckBox*>("sheetCutSymmetric");
        auto* cut_first=sheet_cut->findChild<QGroupBox*>("sheetCutFirst");
        auto* cut_second=sheet_cut->findChild<QGroupBox*>("sheetCutSecond");
        auto* cut_second_type=sheet_cut->findChild<QComboBox*>("sheetCutSecondType");
        auto* cut_swap=sheet_cut->findChild<QPushButton*>("sheetCutSwapSides");
        check(cut_extent&&!cut_extent->isVisible()&&!sheet_cut->findChild<QLineEdit*>("profileStatus")&&
            cut_direction&&cut_direction->isVisible()&&cut_symmetric&&cut_symmetric->isVisible()&&
            cut_swap&&cut_swap->isVisible()&&cut_forward&&cut_forward->isVisible()&&cut_length&&cut_length->isVisible()&&
            cut_first&&cut_first->isVisible()&&cut_second&&cut_second->isVisible()&&
            cut_first->geometry().right()<cut_second->geometry().left()&&
            cut_first->geometry().top()==cut_second->geometry().top()&&
            cut_second_type&&cut_second_type->currentData()=="one_side"&&cut_reverse&&!cut_reverse->isEnabled(),
            "Sheet Cut needs two adjacent side panels and no separate profile status or extent row");
        check(cut_extent->currentData()=="one_side"&&cut_forward->currentData()=="length"&&
            cut_direction->currentData()=="forward","Sheet Cut overrides ordinary Extrusion defaults");
        check(cut_type&&cut_type->count()==1&&cut_type->currentData()=="solid"&&!cut_type->isVisible()&&
            !sheet_cut->findChild<QDoubleSpinBox*>("extrusionThinThickness")->isVisible()&&
            !sheet_cut->findChild<QPushButton*>("primitiveAddOperation")&&
            !sheet_cut->findChild<QPushButton*>("primitiveSubtractOperation"),
            "Sheet Cut exposes Surface, Thin or a fixed operation row");
        const auto check_cut_dialog_layout=[&] {
            auto* sketch=sheet_cut->findChild<QPushButton*>("primitiveOwnSketchButton");
            auto* confirmation=sheet_cut->findChild<QDialogButtonBox*>();
            check(sketch&&sketch->isVisible()&&confirmation&&confirmation->isVisible(),
                "Sheet Cut lost its Sketch or confirmation controls");
            check(sketch->mapTo(sheet_cut,sketch->rect().bottomLeft()).y()<
                confirmation->mapTo(sheet_cut,confirmation->rect().topLeft()).y(),
                "Sheet Cut Sketch action overlaps OK/Cancel");
        };
        cut_second_type->setCurrentIndex(cut_second_type->findData("two_sides"));flush();
        check(cut_reverse->isVisible()&&cut_reverse->isEnabled()&&cut_reverse_length->isEnabled(),
            "Sheet Cut two-sided reverse extent is unavailable");
        check_cut_dialog_layout();
        cut_length->setValue(12.);cut_reverse_length->setValue(7.);
        cut_symmetric->click();flush();
        const auto symmetric_cut=sheet_cut->pending_value().extrusion;
        check(!cut_second->isVisible()&&!cut_reverse->isEnabled()&&symmetric_cut.length_reverse==12.&&
            symmetric_cut.extent_mode==document::ProfileExtentMode::Symmetric,
            "Sheet Cut symmetric range does not follow the forward length");
        cut_symmetric->click();flush();
        check(cut_second->isVisible()&&cut_reverse_length->isEnabled()&&cut_reverse_length->value()==7.,
            "Symmetry overwrote the independent second side");
        cut_reverse->setCurrentIndex(cut_reverse->findData("through_all"));
        cut_swap->click();flush();
        check(cut_direction->currentData()=="reverse"&&cut_forward->currentData()=="through_all"&&
            !cut_length->isVisible()&&cut_reverse->currentData()=="length"&&cut_reverse_length->isVisible()&&
            cut_reverse_length->value()==12.,"Sheet Cut did not swap complete ends");
        cut_swap->click();flush();
        cut_second_type->setCurrentIndex(cut_second_type->findData("one_side"));
        cut_symmetric->click();cut_symmetric->click();flush();
        check(cut_extent->currentData()=="one_side"&&!cut_reverse->isEnabled()&&cut_length->value()==12.,
            "Sheet Cut did not restore one-sided mode");
        auto* cut_view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
        check(cut_view,"Sheet Cut view missing");
        cut_view->set_standard_view(viewer::StandardView::Isometric);cut_view->fit_all();flush();
        // Standard views animate for 850 ms. Read-only rays and mouse events
        // must use the same settled camera when testing a world-space grip.
        {QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();}
        const auto purple_center=[&] {
            const auto image=cut_view->grab().toImage();QPointF sum;int count=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x) {
                const auto color=image.pixelColor(x,y);
                if(std::abs(color.red()-208)<6&&std::abs(color.green()-92)<6&&std::abs(color.blue()-255)<6) {
                    sum+=QPointF(x,y);++count;
                }
            }
            check(count>40,"Sheet Cut direction/extent cue is not painted purple");
            return sum/static_cast<double>(count);
        };
        const auto forward_cue=purple_center();
        cut_direction->setCurrentIndex(cut_direction->findData("reverse"));flush();
        check(QLineF(forward_cue,purple_center()).length()>5&&
            sheet_cut->pending_value().extrusion.direction==document::ExtrusionDirection::Reverse,
            "Sheet Cut reverse direction did not move its purple extent cue");
        cut_direction->setCurrentIndex(cut_direction->findData("forward"));flush();
        const auto world_pixel=[&](kernel::Vec3 target) {
            QPointF best;double distance=1e100;
            for(int y=10;y<cut_view->height()-10;y+=2)for(int x=10;x<cut_view->width()-10;x+=2) {
                const auto ray=cut_view->ray_at(QPointF(x,y));if(!ray)continue;
                const kernel::Vec3 delta{target.x-ray->first.x,target.y-ray->first.y,target.z-ray->first.z};
                const auto& d=ray->second;const double norm=d.x*d.x+d.y*d.y+d.z*d.z;
                const double along=(delta.x*d.x+delta.y*d.y+delta.z*d.z)/norm;
                const double error=std::pow(delta.x-along*d.x,2)+std::pow(delta.y-along*d.y,2)+std::pow(delta.z-along*d.z,2);
                if(error<distance){distance=error;best=QPointF(x,y);}
            }
            return best;
        };
        const auto handle_start=world_pixel({0,0,12.}),handle_finish=world_pixel({0,0,20.});
        check(capture("sheet-cut-length-before-drag.png"),"Sheet Cut length screenshot failed");
        for(const auto& [type,position]:std::array{
                std::pair{QEvent::MouseButtonPress,handle_start},
                std::pair{QEvent::MouseMove,handle_finish},
                std::pair{QEvent::MouseButtonRelease,handle_finish}}) {
            QMouseEvent event(type,position,QPointF(cut_view->mapToGlobal(position.toPoint())),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(cut_view,&event);flush();
        }
        if(cut_length->value()<=13.) {
            std::cerr<<"Sheet Cut drag: start="<<handle_start.x()<<","<<handle_start.y()
                <<" end="<<handle_finish.x()<<","<<handle_finish.y()<<" length="<<cut_length->value()
                <<" offset="<<sheet_cut->profile_plane_offset()<<"\n";
            capture("sheet-cut-length-drag-failure.png");
        }
        check(cut_length->value()>13.,"Dragging the Sheet Cut purple endpoint did not update its length");
        cut_forward->setCurrentIndex(cut_forward->findData("up_to"));flush();
        auto* cut_target=sheet_cut->findChild<QLineEdit*>("extrusionForwardEndTarget");
        check(cut_target&&cut_target->isVisible()&&cut_target->styleSheet().contains("#00D1FF")&&
            !cut_length->isVisible(),"Sheet Cut Up-to does not arm the shared target reference field");
        cut_forward->setCurrentIndex(cut_forward->findData("through_all"));
        cut_second_type->setCurrentIndex(cut_second_type->findData("two_sides"));
        cut_reverse->setCurrentIndex(cut_reverse->findData("through_all"));flush();
        check(!cut_length->isVisible()&&!cut_reverse_length->isVisible(),
            "Sheet Cut Through-all retains numeric length handles");
        static_cast<void>(purple_center());
        cut_method->setCurrentIndex(cut_method->findData("clearance"));
        sheet_cut->findChild<QPushButton*>("primitiveOwnSketchButton")->click();flush();
        {QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();}
        check(cut_view,"Sheet Cut Sketcher view missing");
        const auto sketch_position=[&](double tx,double ty) {
            QPointF best;double distance=1e100;auto plane=sketcher::Sketch::create_default();
            for(int y=10;y<cut_view->height()-10;y+=3)for(int x=10;x<cut_view->width()-10;x+=3) {
                const auto ray=cut_view->ray_at(QPointF(x,y));if(!ray)continue;
                const auto point=plane.intersect_ray(ray->first,ray->second);if(!point)continue;
                const auto delta=std::hypot((*point)[0]-tx,(*point)[1]-ty);
                if(delta<distance){distance=delta;best=QPointF(x,y);}
            }
            check(distance<.5,"Sheet Cut profile point is outside the Sketcher view");return best;
        };
        window.findChild<QAction*>("sketchRectangleAction")->trigger();flush();
        for(const auto& point:{sketch_position(10.7,1.3),sketch_position(20.3,4.7)}) {
            for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(cut_view->mapToGlobal(point.toPoint())),
                    type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(cut_view,&event);flush();
            }
        }
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();sheet_cut=rotation_dialog();
        check(sheet_cut&&sheet_cut->pending_value().extrusion.sheet_cut,"Sheet Cut lost its type on return from Sketcher");
        cut_method=sheet_cut->findChild<QComboBox*>("sheetCutMethod");
        check(cut_method&&cut_method->currentData()=="clearance"&&sheet_cut->pending_value().extrusion.sheet_cut_clearance,
            "Sheet Cut lost its pending calculation method after Sketcher");
        const auto check_cut_preview=[&] {
            const auto& wire=cut_view->transient_edges();
            check(std::ranges::any_of(wire,[](const auto& edge){return edge.reference.semantic_key=="preview:start";}),
                "Sheet Cut lost the analytical extruded Sketch wire");
            check(std::ranges::any_of(wire,[](const auto& edge){return edge.reference.semantic_key.starts_with("preview:sheetcut:");}),
                "Sheet Cut did not offer its estimated cut boundaries before OK");
            check(std::ranges::any_of(wire,[](const auto& edge){return edge.reference.semantic_key=="preview:sheetcut:thickness";}),
                "Sheet Cut preview omitted the wall thickness connectors");
            check(std::ranges::all_of(wire,[](const auto& edge){return edge.color.empty()&&!edge.filled_text;}),
                "Sheet Cut preview replaced the shared azure wire style");
        };
        check_cut_preview();
        cut_method->setCurrentIndex(cut_method->findData("surface"));flush();
        check_cut_preview();
        cut_view->set_standard_view(viewer::StandardView::Isometric);flush();
        {QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();}
        check(capture("sheet-cut-properties.png"),"Sheet Cut Properties screenshot failed");
        sheet_cut->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!rotation_dialog(),"Sheet Cut could not commit its drawn rectangle");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();rotation_results.clear();
        const auto cut_document=document::PartDocument::load(rotation_path,&rotation_results);
        check(cut_document.history.size()==2&&cut_document.history.back().extrusion.sheet_cut&&!rotation_results.back().sheet_cuts.empty(),"GUI Sheet Cut did not persist its operation and material regions");
        check(rotation_results.back().volume>0&&rotation_results.back().volume<360*std::numbers::pi,"GUI Sheet Cut did not remove material from the Revolved Sheet");
        check(capture("sheet-cut-view.png"),"Sheet Cut screenshot failed");
        const auto cut_volume=rotation_results.back().volume;
        QTreeWidgetItem* cut_row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==cut_document.history.back().id&&
                (*it)->data(0,Qt::UserRole+3)=="part-container")cut_row=*it;
        check(cut_row,"Sheet Cut tree row missing");
        window.show_tree_item_properties(cut_row);flush();sheet_cut=rotation_dialog();
        check(sheet_cut&&sheet_cut->pending_value().extrusion.sheet_cut,"Editing Sheet Cut lost its operation type");
        check(sheet_cut->findChild<QComboBox*>("sheetCutMethod")->currentData()=="surface",
            "Sheet Cut did not restore its saved calculation method");
        sheet_cut->findChild<QComboBox*>("sheetCutMethod")->setCurrentIndex(1);
        check(sheet_cut->findChild<QComboBox*>("sheetCutSecondType")->currentData()=="two_sides"&&
            sheet_cut->findChild<QComboBox*>("extrusionForwardEndCondition")->currentData()=="through_all"&&
            sheet_cut->findChild<QComboBox*>("extrusionReverseEndCondition")->currentData()=="through_all",
            "Sheet Cut properties lost its saved two-sided Through-all range");
        sheet_cut->findChild<QComboBox*>("sheetCutSecondType")->setCurrentIndex(0);
        sheet_cut->findChild<QComboBox*>("extrusionDirection")->setCurrentIndex(1);
        sheet_cut->findChild<QComboBox*>("extrusionForwardEndCondition")->setCurrentIndex(0);
        sheet_cut->findChild<QDoubleSpinBox*>("extrusionHeight")->setValue(23.);
        sheet_cut->findChild<QPushButton*>("primitiveOwnSketchButton")->click();flush();
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();sheet_cut=rotation_dialog();
        check(sheet_cut&&sheet_cut->pending_value().extrusion.sheet_cut,"Editing Sheet Cut lost its type after Sketcher");
        check(sheet_cut->pending_value().extrusion.sheet_cut_clearance&&
            sheet_cut->pending_value().extrusion.extent_mode==document::ProfileExtentMode::OneSide&&
            sheet_cut->pending_value().extrusion.direction==document::ExtrusionDirection::Reverse&&
            sheet_cut->pending_value().extrusion.end_condition_forward==document::EndCondition::Length&&
            sheet_cut->pending_value().extrusion.length_forward==23.,
            "Sheet Cut lost its pending direction and range after Sketcher");
        sheet_cut->findChild<QDoubleSpinBox*>("profilePlaneOffset")->setValue(5.);
        sheet_cut->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();rotation_results.clear();
        const auto cancelled_cut=document::PartDocument::load(rotation_path,&rotation_results);
        check(cancelled_cut.history.back().extrusion.profile_plane_offset==cut_document.history.back().extrusion.profile_plane_offset&&
            !cancelled_cut.history.back().extrusion.sheet_cut_clearance&&
            cancelled_cut.history.back().extrusion.extent_mode==document::ProfileExtentMode::TwoSides&&
            cancelled_cut.history.back().extrusion.direction==document::ExtrusionDirection::Forward&&
            cancelled_cut.history.back().extrusion.end_condition_forward==document::EndCondition::ThroughAll&&
            std::abs(rotation_results.back().volume-cut_volume)<1e-5,"Sheet Cut Cancel committed a pending edit");
        cut_row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==cut_document.history.back().id&&
                (*it)->data(0,Qt::UserRole+3)=="part-container")cut_row=*it;
        check(cut_row,"Sheet Cut row missing after Cancel");
        window.show_tree_item_properties(cut_row);flush();sheet_cut=rotation_dialog();
        check(sheet_cut,"Sheet Cut did not reopen for method editing");
        sheet_cut->findChild<QComboBox*>("sheetCutMethod")->setCurrentIndex(1);flush();
        check_cut_preview();
        check_cut_dialog_layout();
        check(capture("sheet-cut-clearance-properties.png"),"Sheet Cut clearance screenshot failed");
        sheet_cut->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!rotation_dialog(),"Sheet Cut profile-clearance method failed to commit");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();rotation_results.clear();
        const auto clearance_cut=document::PartDocument::load(rotation_path,&rotation_results);
        check(clearance_cut.history.back().extrusion.sheet_cut_clearance&&
            rotation_results.back().volume>0&&rotation_results.back().volume<360*std::numbers::pi,
            "Sheet Cut profile-clearance method did not persist and remove material");
        // A placed active Body has local cut data; another visible sheet must
        // neither receive a cut estimate nor apply the placement a second time.
        auto placed_cut=clearance_cut;placed_cut.document_id=document::PartDocument::create_default().document_id;
        auto placed_graph=placed_cut.body_history;
        auto placed_body=*placed_graph.find(rotation_body);placed_body.scope.placement.x=60;placed_graph.update_body(placed_body);
        static_cast<void>(placed_graph.create_body("Unrelated sheet"));
        for(const auto& container:saved_flat.history) {
            placed_cut.history.push_back(container);placed_graph.insert({document::PartHistoryKind::Feature,container.id});
        }
        placed_cut.sketches.insert(placed_cut.sketches.end(),saved_flat.sketches.begin(),saved_flat.sketches.end());
        placed_graph.activate(rotation_body);placed_cut.set_body_history(placed_graph);placed_cut.resolve_constructions();
        check(std::abs(placed_cut.body_history.find(rotation_body)->scope.placement.x-60)<1.e-9,
            "Placed Sheet Cut fixture lost its Body translation");
        const auto placed_path=directory/"sheet-cut-placed-ui.prtz";
        placed_cut.save(placed_path,kernel.evaluate_history(placed_cut.kernel_operations()));
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(placed_path))),"Cannot open the placed Sheet Cut fixture");flush();
        check(activate_test_body(application,window,rotation_body),"Cannot activate the placed sheet Body");sheet->trigger();flush();
        cut_row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==clearance_cut.history.back().id&&
                (*it)->data(0,Qt::UserRole+3)=="part-container")cut_row=*it;
        check(cut_row,"Placed Sheet Cut tree row missing");window.show_tree_item_properties(cut_row);flush();sheet_cut=rotation_dialog();
        check(sheet_cut,"Placed Sheet Cut properties did not open");
        sheet_cut->findChild<QComboBox*>("sheetCutMethod")->setCurrentIndex(0);flush();check_cut_preview();
        double preview_xmin=std::numeric_limits<double>::infinity(),preview_xmax=-preview_xmin;
        for(const auto& edge:cut_view->transient_edges())if(edge.reference.semantic_key.starts_with("preview:sheetcut:"))
            for(const auto p:edge.points){preview_xmin=std::min(preview_xmin,p.x);preview_xmax=std::max(preview_xmax,p.x);}
        check(capture("sheet-cut-placed-properties.png"),"Placed Sheet Cut screenshot failed");
        if(!(preview_xmin>60&&preview_xmax<95))
            std::cerr<<"Sheet Cut expected Body X=60, preview X range="<<preview_xmin<<".."<<preview_xmax<<'\n';
        check(preview_xmin>60&&preview_xmax<95,"Sheet Cut preview used another Body or applied its transform twice");
        sheet_cut->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(cut_view->transient_edges().empty(),"Sheet Cut Cancel left transient boundaries behind");
        // Exercise edge attachment through the real dialog, including source thickness and endpoints.
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(flat_path))),"Cannot return to Flat for Sheet Revolution attachment");flush();
        check(activate_test_body(application,window,flat_body),"Cannot activate attachment body");sheet->trigger();flush();
        rotation_action->trigger();flush();rotation=rotation_dialog();check(rotation,"Attached Sheet Revolution dialog missing");
        const auto& flat_geometry=flat_results.back().mesh.original_references;
        const auto boundary=std::ranges::find_if(flat_geometry.edges,[](const auto& edge) {
            return kernel::sheet_edge_role(edge)==kernel::SheetEdgeRole::Boundary&&
                std::ranges::all_of(edge.points,[](const auto& p){return std::abs(p.y)<1e-7&&std::abs(p.z-1.)<1e-7;});
        });
        check(boundary!=flat_geometry.edges.end(),"Attachment test boundary missing");
        const auto sheet_refs=document::bend_sheet_references(*boundary);
        check(rotation->set_reference(0,sheet_refs.front(),"Sheet boundary"),"Dialog rejected a native sheet boundary");flush();
        check(rotation->pending_value().revolution.sheet_attachment&&
            !rotation->findChild<QCheckBox*>("sheetRevolutionThicknessOverride")->isEnabled()&&
            !rotation->findChild<QDoubleSpinBox*>("extrusionThinThickness")->isEnabled(),"Attached Sheet Revolution did not protect inherited thickness");
        auto expected_rotation=rotation->pending_value();
        auto expected_rotation_sketch=sketcher::Sketch::create_default();
        expected_rotation_sketch.id=expected_rotation.revolution.sketch_id;
        document::initialize_sheet_revolution(expected_rotation,expected_rotation_sketch,{2.,.4});
        auto expected_rotation_document=saved_flat;
        expected_rotation_document.sketches.push_back(expected_rotation_sketch);
        expected_rotation_document.insert_history_entry(document::PartHistoryKind::Feature,expected_rotation.id);
        expected_rotation_document.history.push_back(expected_rotation);
        expected_rotation_document.resolve_constructions(flat_geometry);
        expected_rotation_sketch=*std::ranges::find(expected_rotation_document.sketches,expected_rotation_sketch.id,&sketcher::Sketch::id);
        rotation->findChild<QPushButton*>("primitiveOwnSketchButton")->click();flush();
        const auto verify_rotation_sketch_frame=[&] {
            const auto near=[](const auto& a,const auto& b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-7;};
            auto* rotation_view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(rotation_view,"Sheet Revolution viewer missing");
            for(bool x:{false,true}) {
                const auto& axes=rotation_view->mesh().axes;
                const auto axis=std::ranges::find_if(axes,[&](const auto& a){return a.reference.owner_id==expected_rotation_sketch.id&&
                    a.reference.semantic_key==(x?"sketch_axis:x":"sketch_axis:y");});
                check(axis!=axes.end()&&near(axis->point,expected_rotation_sketch.resolved_origin)&&
                    near(axis->direction,x?expected_rotation_sketch.resolved_x_axis:expected_rotation_sketch.resolved_y_axis),
                    "Attached Sheet Revolution Sketcher frame differs from its calculated profile");
            }
        };
        verify_rotation_sketch_frame();
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();rotation=rotation_dialog();
        check(rotation&&rotation->pending_value().revolution.sheet_attachment,"Sketcher lost Sheet Revolution attachment");
        rotation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!rotation_dialog(),"Attached Sheet Revolution OK failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();rotation_results.clear();
        const auto attached_rotation=document::PartDocument::load(flat_path,&rotation_results);
        check(attached_rotation.history.size()==2&&attached_rotation.history.back().revolution.sheet_attachment,"GUI attachment was not persisted");
        check(std::abs(rotation_results.back().volume-flat_volume-360*std::numbers::pi)<1e-5,"GUI attached Sheet Revolution volume is incorrect");
        const auto attached_sketch=std::ranges::find(attached_rotation.sketches,attached_rotation.history.back().revolution.sketch_id,&sketcher::Sketch::id);
        check(attached_sketch!=attached_rotation.sketches.end()&&attached_sketch->external_references.size()==2,"GUI attachment lost inherited endpoints");
        QTreeWidgetItem* attached_rotation_row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==attached_rotation.history.back().id&&
                (*it)->data(0,Qt::UserRole+3)=="part-container")attached_rotation_row=*it;
        check(attached_rotation_row,"Attached Sheet Revolution tree row missing");
        window.show_tree_item_properties(attached_rotation_row);flush();rotation=rotation_dialog();
        check(rotation,"Attached Sheet Revolution properties did not reopen");
        rotation->findChild<QPushButton*>("primitiveOwnSketchButton")->click();flush();
        verify_rotation_sketch_frame();
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();rotation=rotation_dialog();
        check(rotation,"Attached Sheet Revolution Sketcher did not return");
        rotation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        // A Flat must continue a Revolved Sheet through the same offered edge
        // and three automatic references used for a Sheet Profile end.
        {
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(view,"Revolved Sheet attachment view missing");
            const auto geometry=view->mesh().original_references;
            const auto source_id=attached_rotation.history.back().id;
            const auto terminal=std::ranges::find_if(geometry.edges,[&](const auto& edge) {
                if(edge.reference.owner_id!=source_id)return false;
                try {return document::flat_sheet_references(edge)[1].semantic_key.starts_with("end:from:");}
                catch(const std::exception&){return false;}
            });
            check(terminal!=geometry.edges.end(),"Revolved Sheet has no outer terminal edge for Flat");
            const auto expected_refs=document::flat_sheet_references(*terminal);
            view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
            {QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();}
            flat_action->trigger();flush();flat=flat_dialog();check(flat,"Flat on Revolved Sheet did not open");
            auto* references=flat->findChild<QTableWidget*>("sketchReferenceTable");
            check(references,"Flat placement reference table missing");
            references->cellClicked(0,1);view->set_selection_filter(viewer::SelectionFilter::Curves);flush();
            const auto a=terminal->points.front(),b=terminal->points.back();
            const kernel::Vec3 middle{(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2};
            QPointF projected;double distance=1e100;
            for(int y=10;y<view->height()-10;y+=2)for(int x=10;x<view->width()-10;x+=2) {
                const auto ray=view->ray_at(QPointF(x,y));if(!ray)continue;
                const kernel::Vec3 delta{middle.x-ray->first.x,middle.y-ray->first.y,middle.z-ray->first.z};
                const auto d=ray->second;const double along=(delta.x*d.x+delta.y*d.y+delta.z*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                const double error=std::pow(delta.x-along*d.x,2)+std::pow(delta.y-along*d.y,2)+std::pow(delta.z-along*d.z,2);
                if(error<distance){distance=error;projected=QPointF(x,y);}
            }
            std::optional<QPointF> hit;std::size_t offered_index{};
            for(int dy=-4;dy<=4&&!hit;++dy)for(int dx=-4;dx<=4&&!hit;++dx) {
                const auto pixel=projected+QPointF(dx,dy);const auto candidates=view->selection_candidates_at(pixel);
                for(std::size_t i=0;i<candidates.size();++i)if(candidates[i].kind==viewer::CandidateKind::Edge&&
                    candidates[i].owner_id==source_id&&candidates[i].semantic_key==terminal->reference.semantic_key) {
                    hit=pixel;offered_index=i;break;
                }
            }
            check(hit.has_value(),"Common Flat hover list rejected the Revolved Sheet terminal edge");
            const auto mouse=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
                QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,buttons,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            for(std::size_t i=0;i<offered_index;++i) {
                mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
                mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            }
            check(view->hovered_candidate()&&view->hovered_candidate()->owner_id==source_id&&
                view->hovered_candidate()->semantic_key==terminal->reference.semantic_key,
                "Flat hover does not match its common Revolved Sheet candidate");
            mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            view->set_selection_filter(viewer::SelectionFilter::All);flush();
            const auto pending=flat->pending_value();const auto& frame=pending.first;
            check(pending.second.references.size()==3&&frame.external_references.size()==2,
                "Revolved Sheet edge did not fill Flat references and external endpoints");
            for(std::size_t i=0;i<expected_refs.size();++i)
                check(pending.second.references[i].owner_id==expected_refs[i].owner_id&&
                    pending.second.references[i].semantic_key==expected_refs[i].semantic_key,
                    "Flat click confirmed different Revolved Sheet references");
            check(!flat->findChild<QCheckBox*>("flatThicknessOverride")->isEnabled()&&
                !flat->findChild<QDoubleSpinBox*>("flatThickness")->isEnabled()&&
                flat->findChild<QDoubleSpinBox*>("flatThickness")->value()==2.,
                "Flat did not inherit and protect Revolved Sheet thickness");
            check(!flat->findChild<QWidget*>("flatDirectionRow")->isVisible()&&
                    flat->findChild<QComboBox*>("flatDirection")->currentData().toInt()==
                        static_cast<int>(document::ExtrusionDirection::Reverse),
                "Attached Flat still exposes an invalid thickness direction");
            const auto near=[](const auto& p,const auto& q){return std::hypot(p.x-q.x,p.y-q.y,p.z-q.z)<1e-7;};
            const auto cap=std::ranges::find_if(geometry.triangle_references,[&](const auto& face) {
                return face.owner_id==source_id&&face.semantic_key==expected_refs[1].semantic_key;
            });
            check(cap!=geometry.triangle_references.end(),"Revolved Sheet cap has no persisted triangles");
            const auto triangle=3*std::distance(geometry.triangle_references.begin(),cap);
            const auto p=geometry.vertices[geometry.triangles[triangle]],q=geometry.vertices[geometry.triangles[triangle+1]],r=geometry.vertices[geometry.triangles[triangle+2]];
            const kernel::Vec3 u{q.x-p.x,q.y-p.y,q.z-p.z},v{r.x-p.x,r.y-p.y,r.z-p.z};
            kernel::Vec3 normal{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const double magnitude=std::hypot(normal.x,normal.y,normal.z);normal={normal.x/magnitude,normal.y/magnitude,normal.z/magnitude};
            check(near(frame.resolved_y_axis,normal),"Flat Sketch does not continue out of the Revolved Sheet terminal cap");
            const kernel::Vec3 interior{(p.x+q.x+r.x)/3-middle.x,(p.y+q.y+r.y)/3-middle.y,(p.z+q.z+r.z)/3-middle.z};
            check(frame.resolved_normal.x*interior.x+frame.resolved_normal.y*interior.y+frame.resolved_normal.z*interior.z<0,
                "Flat thickness points away from the Revolved Sheet material");
            for(const auto& ref:frame.external_references) {
                check(ref.cached_points.size()==1,"Flat external endpoint is unresolved");
                const auto world=frame.world_point(ref.cached_points[0][0],ref.cached_points[0][1]);
                check(near(world,a)||near(world,b),"Flat external point moved off its Revolved Sheet endpoint");
            }
            check(frame.segments.size()==4,
                "Flat did not seed one editable continuation profile from the Revolved Sheet endpoints");
            check(flat->mutate_sketch(frame.id,[](auto& s) {
                const auto height=std::ranges::find_if(s.dimensions,[](const auto& dimension) {
                    return dimension.driving&&dimension.kind==sketcher::DimensionKind::DistanceY;
                });
                if(height==s.dimensions.end()||!s.set_dimension_value(height->id,12.))
                    throw std::runtime_error("Cannot edit the seeded Flat continuation length");
            }),"Cannot resize the seeded Flat continuation from Revolved Sheet endpoints");
            flat->findChild<QPushButton*>("sketchOpenButton")->click();flush();
            for(bool x:{false,true}) {
                const auto& axes=view->mesh().axes;
                const auto axis=std::ranges::find_if(axes,[&](const auto& value){return value.reference.owner_id==frame.id&&
                    value.reference.semantic_key==(x?"sketch_axis:x":"sketch_axis:y");});
                check(axis!=axes.end()&&near(axis->point,frame.resolved_origin)&&
                    near(axis->direction,x?frame.resolved_x_axis:frame.resolved_y_axis),
                    "Flat on Revolved Sheet changed its frame in Sketcher");
            }
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            check(flat->isVisible()&&flat->pending_value().first.external_references.size()==2,
                "Flat on Revolved Sheet lost its attachment after Sketcher");
            check(capture("flat-revolved-sheet-attachment.png"),"Revolved Sheet Flat screenshot failed");
            flat->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(!flat_dialog(),"Flat continuation on Revolved Sheet failed to commit");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            std::vector<kernel::BodyResult> continued_results;const auto continued=document::PartDocument::load(flat_path,&continued_results);
            check(continued.history.size()==3&&continued.history.back().flat.sheet_attachment&&
                continued.history.back().flat.direction==document::ExtrusionDirection::Reverse&&
                continued.history.back().placement.references.front().owner_id==source_id,
                "Flat on Revolved Sheet did not persist its source attachment");
            check(std::abs(continued_results.back().volume-rotation_results.back().volume-40.*12.*2.)<1e-5,
                "Flat on Revolved Sheet overlaps material or leaves its terminal cap");
        }
        // Exercise the actual Sheet Metal command on an otherwise empty Body.
        auto bend_part=document::PartDocument::create_default();document::BodyHistoryGraph bend_graph;
        const auto bend_body=bend_graph.create_body("Bend body");bend_part.set_body_history(bend_graph);
        document::set_sheet_metal_defaults(bend_part,{2.,.4});const auto bend_path=directory/"bend-ui.prtz";bend_part.save(bend_path);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(bend_path))),"Bend fixture failed to open");flush();
        check(activate_test_body(application,window,bend_body),"Cannot activate Bend body");sheet->trigger();flush();
        auto* bend_action=window.findChild<QAction*>("bendAction");check(bend_action&&!bend_action->icon().isNull()&&menu->actions().contains(bend_action),"Bend missing from Sheet Metal toolbar/Insert");
        const auto bend_dialog=[&]{return window.findChild<QDialog*>("bendPropertiesDialog");};
        bend_action->trigger();flush();auto* bend=bend_dialog();check(bend&&bend->windowType()==Qt::SubWindow,"Bend properties did not open internally");
        auto* thickness=bend->findChild<QDoubleSpinBox*>("bendThickness");auto* override=bend->findChild<QCheckBox*>("bendThicknessOverride");
        check(thickness&&override&&!override->isChecked()&&!thickness->isEnabled()&&thickness->value()==2.,"Bend did not inherit Part thickness");
        auto* radius_override=bend->findChild<QCheckBox*>("bendRadiusOverride");
        check(radius_override&&!radius_override->isChecked(),"New Bend must inherit its radius by default");flush();
        check(!bend->findChild<QDoubleSpinBox*>("bendRadius")->isEnabled()&&bend->findChild<QDoubleSpinBox*>("bendRadius")->value()==2.,"Bend linked radius does not follow thickness");
        radius_override->setChecked(true);flush();
        check(bend->findChild<QDoubleSpinBox*>("bendRadius")->isEnabled(),"Custom radius did not enable editing");
        bend->findChild<QDoubleSpinBox*>("bendRadius")->setValue(7.);
        radius_override->setChecked(false);flush();
        check(!bend->findChild<QDoubleSpinBox*>("bendRadius")->isEnabled()&&bend->findChild<QDoubleSpinBox*>("bendRadius")->value()==2.,
            "Disabling custom radius did not restore thickness inheritance");
        radius_override->setChecked(true);flush();
        check(bend->findChild<QDoubleSpinBox*>("bendRadius")->value()==2.,"Enabling custom radius changed the effective radius");
        auto* hem=bend->findChild<QCheckBox*>("bendHem");check(hem&&!hem->isChecked(),"New Bend unexpectedly starts as a hem");
        hem->setChecked(true);flush();
        check(bend->findChild<QDoubleSpinBox*>("bendAngle")->value()==180.&&bend->findChild<QDoubleSpinBox*>("bendRadius")->value()==0.&&
            !bend->findChild<QDoubleSpinBox*>("bendAngle")->isEnabled()&&!radius_override->isEnabled(),"Hem must set and protect 180 degrees / zero inner radius");
        hem->setChecked(false);flush();
        check(bend->findChild<QDoubleSpinBox*>("bendAngle")->value()==90.&&bend->findChild<QDoubleSpinBox*>("bendRadius")->value()==2.&&radius_override->isEnabled(),"Disabling hem must restore pending Bend parameters");
        for(const auto* button_name:{"bendPathSketchButton","sketchOpenButton","bendEndSketchButton"}) {
            auto* button=bend->findChild<QPushButton*>(button_name);check(button,"One of the three Bend Sketch editors is missing");
            check(button->styleSheet().contains("#00D1FF"),"Bend Sketch button does not use the shared green style");
            button->click();flush();check(!bend->isVisible(),"Bend properties did not yield to owned Sketch editor");
            auto* finish=window.findChild<QAction*>("finishSketchAction");check(finish&&finish->isEnabled(),"Owned Bend Sketch did not activate");
            finish->trigger();flush();check(bend->isVisible(),"Owned Bend Sketch did not return to properties");
        }
        override->setChecked(true);thickness->setValue(3.);override->setChecked(false);check(thickness->value()==2.,"Disabling local thickness did not restore Part value");
        bend->findChild<QDoubleSpinBox*>("bendRadius")->setValue(7.);bend->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();check(document::PartDocument::load(bend_path).history.empty(),"Bend Cancel inserted history");
        bend_action->trigger();flush();bend=bend_dialog();check(bend&&bend->findChild<QDoubleSpinBox*>("bendRadius")->value()==2.&&
            !bend->findChild<QCheckBox*>("bendRadiusOverride")->isChecked(),"Bend Cancel did not restore the inherited radius default");
        // Remaining scenarios deliberately exercise independent radius editing.
        bend->findChild<QCheckBox*>("bendRadiusOverride")->setChecked(true);flush();
        check(!bend->findChild<QComboBox*>("bendState"),"Obsolete profile state control is still present");flush();capture("bend-properties.png");
        bend->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();check(!bend_dialog(),"Bend OK failed to close");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();const auto saved_bend=document::PartDocument::load(bend_path);
        check(saved_bend.history.size()==1&&saved_bend.history.front().feature_kind==document::FeatureKind::Bend,"Sheet Profile was not committed as one history feature");
        const auto initial_path=sketcher::Sketch::from_serialized(saved_bend.history.front().bend.auxiliary_sketches[0]);
        check(initial_path.arcs.size()==1 && std::ranges::none_of(initial_path.segments,[](const auto& line){return !line.construction;}),
            "New Bend must contain only a circular trajectory");
        QTreeWidgetItem* bend_row{};for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==saved_bend.history.front().id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){bend_row=*it;break;}
        check(bend_row,"Bend history row missing");window.show_tree_item_properties(bend_row);flush();bend=bend_dialog();check(bend,"First Bend history edit cannot enter rollback");
        QApplication::sendEvent(model_view,&middle);flush();check(!bend_dialog(),"Bend middle double-click did not confirm");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();check(document::PartDocument::load(bend_path).history.size()==1,"Sheet Profile edit inserted another feature");
        bend_row=nullptr;for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==saved_bend.history.front().id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){bend_row=*it;break;}
        check(bend_row,"Bend history row missing before hem edit");window.show_tree_item_properties(bend_row);flush();bend=bend_dialog();
        bend->findChild<QCheckBox*>("bendHem")->setChecked(true);
        bend->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();check(!bend_dialog(),"Hem OK failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto saved_hem=document::PartDocument::load(bend_path).history.front().bend;
        check(saved_hem.angle_degrees==180.&&saved_hem.radius==0.&&!saved_hem.radius_follows_thickness,"Hem parameters did not persist");
        bend_row=nullptr;for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==saved_bend.history.front().id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){bend_row=*it;break;}
        check(bend_row,"Hem history row missing");window.show_tree_item_properties(bend_row);flush();bend=bend_dialog();
        check(bend->findChild<QCheckBox*>("bendHem")->isChecked(),"Reopened hem lost its mode");
        bend->findChild<QCheckBox*>("bendHem")->setChecked(false);bend->findChild<QCheckBox*>("bendRadiusOverride")->setChecked(true);
        bend->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();check(!bend_dialog(),"Leaving hem failed");
        const auto bend_id=saved_bend.history.front().id;
        window.show_parameter_dimensions(bend_id);flush();
        check(!model_view->findChild<QPushButton*>("bendViewStateButton"),"Obsolete per-profile View state button is still present");
        const auto inline_edit=[&](const std::string& suffix,const QString& value) {
            const auto& dimensions=dynamic_cast<viewer::MeshView*>(model_view)->mesh().dimensions;
            const auto found=std::ranges::find_if(dimensions,[&](const auto& d){return d.reference.semantic_key.ends_with(suffix);});
            check(found!=dimensions.end(),"Bend driving dimension is absent from View");
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=found->reference.owner_id;candidate.semantic_key=found->reference.semantic_key;
            candidate.instance_path=found->reference.instance_path;candidate.geometry_index=std::distance(dimensions.begin(),found);
            window.edit_dimension_inline(candidate);flush();
            QPointer<QLineEdit> editor=model_view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor&&editor->isVisible(),"Bend inline dimension editor did not open");
            editor->setText(value);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
            check(!editor||!editor->isVisible(),"Bend inline dimension edit failed");
        };
        inline_edit(":radius","10");inline_edit(":angle","180");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(std::abs(document::PartDocument::load(bend_path).history.front().bend.angle_degrees-180.)<1e-8,"View angle edit rejected 180 degrees");
        inline_edit(":angle","45");
        inline_edit(":difference:first","3");inline_edit(":difference:last","10");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto edited_bend=document::PartDocument::load(bend_path);const auto& definition=edited_bend.history.front();
        check(std::abs(definition.bend.radius-8)<1e-6&&std::abs(definition.bend.angle_degrees-45)<1e-6,"Bend inline dimensions did not update feature parameters");
        const auto extensions=document::bend_profile_extensions(definition);
        check(std::abs(extensions[0]-3)<1e-6&&std::abs(extensions[1]-10)<1e-6,"Endpoint difference edits did not persist");
        capture("bend-three-sketch-view.png");
        check(window.finish_parameter_dimensions(),"Bend inspection did not finish");flush();
        check(!model_view->findChild<QPushButton*>("bendViewStateButton"),"Obsolete Bend state button appeared after inspection");
        // Exercise attached Flat through the real preview/Sketcher/commit path.
        std::optional<kernel::ViewerEdge> flat_edge;
        for(const auto& edge:dynamic_cast<viewer::MeshView*>(model_view)->mesh().original_references.edges) {
            if(edge.reference.owner_id!=bend_id)continue;
            try {const auto refs=document::flat_sheet_references(edge);
                if(refs[1].semantic_key.starts_with("sweep:cap:end:from:")){flat_edge=edge;break;}}
            catch(const std::exception&){}
        }
        check(flat_edge.has_value(),"View has no outer Bend End boundary for Flat");
        flat_action->trigger();flush();flat=flat_dialog();check(flat,"Attached Flat properties did not open");
        // Exercise the common viewer candidate stream.  Calling
        // SketchPropertiesDialog::set_reference() directly would miss a
        // regression where the generic placement DOF filter rejects the
        // boundary edge before Flat can expand it into edge + cap + endpoint.
        auto* flat_references=flat->findChild<QTableWidget*>("sketchReferenceTable");
        check(flat_references,"Attached Flat placement reference table missing");
        flat_references->cellClicked(0,1);
        auto* flat_view=dynamic_cast<viewer::MeshView*>(model_view);
        flat_view->set_selection_filter(viewer::SelectionFilter::Curves);flush();
        const auto edge_a=flat_edge->points.front(),edge_b=flat_edge->points.back();
        const kernel::Vec3 edge_middle{(edge_a.x+edge_b.x)/2,
            (edge_a.y+edge_b.y)/2,(edge_a.z+edge_b.z)/2};
        QPointF projected;double closest=std::numeric_limits<double>::infinity();
        for(int y=10;y<flat_view->height()-10;y+=2)for(int x=10;x<flat_view->width()-10;x+=2) {
            const auto ray=flat_view->ray_at(QPointF(x,y));if(!ray)continue;
            const kernel::Vec3 delta{edge_middle.x-ray->first.x,
                edge_middle.y-ray->first.y,edge_middle.z-ray->first.z};
            const auto direction=ray->second;
            const double along=(delta.x*direction.x+delta.y*direction.y+
                delta.z*direction.z)/(direction.x*direction.x+
                direction.y*direction.y+direction.z*direction.z);
            const double error=std::pow(delta.x-along*direction.x,2)+
                std::pow(delta.y-along*direction.y,2)+
                std::pow(delta.z-along*direction.z,2);
            if(error<closest){closest=error;projected=QPointF(x,y);}
        }
        std::optional<QPointF> flat_hit;std::size_t flat_offered_index{};
        for(int dy=-4;dy<=4&&!flat_hit;++dy)for(int dx=-4;dx<=4&&!flat_hit;++dx) {
            const auto pixel=projected+QPointF(dx,dy);
            const auto candidates=flat_view->selection_candidates_at(pixel);
            for(std::size_t i=0;i<candidates.size();++i)
                if(candidates[i].kind==viewer::CandidateKind::Edge&&
                   candidates[i].owner_id==flat_edge->reference.owner_id&&
                   candidates[i].semantic_key==flat_edge->reference.semantic_key) {
                    flat_hit=pixel;flat_offered_index=i;break;
                }
        }
        check(flat_hit.has_value(),"Common Flat hover list rejected the Sheet Profile terminal edge");
        const auto flat_mouse=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,*flat_hit,QPointF(flat_view->mapToGlobal(flat_hit->toPoint())),
                button,buttons,Qt::NoModifier);QApplication::sendEvent(flat_view,&event);flush();
        };
        flat_mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        for(std::size_t i=0;i<flat_offered_index;++i) {
            flat_mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            flat_mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        }
        check(flat_view->hovered_candidate()&&
            flat_view->hovered_candidate()->owner_id==flat_edge->reference.owner_id&&
            flat_view->hovered_candidate()->semantic_key==flat_edge->reference.semantic_key,
            "Flat hover and common candidate disagree on the Sheet Profile edge");
        flat_mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
        flat_mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        flat_view->set_selection_filter(viewer::SelectionFilter::All);flush();
        const auto attached=flat->pending_value();
        check(attached.second.references.size()==3&&attached.first.external_references.size()==2,
            "Sheet Profile edge did not auto-fill Flat references and external endpoints");
        check(attached.first.segments.size()==4,
            "Attached Flat did not seed one editable rectangle from the Bend endpoints");
        flat->findChild<QPushButton*>("sketchOpenButton")->click();flush();
        check(!flat->isVisible(),"Attached Flat did not enter Sketcher");
        for(const auto& ref:attached.first.external_references) {
            check(app::workspace_detail::sketch_external_reference_id_from_key("external_point:"+ref.id)==ref.id,
                "External Flat endpoint key was truncated during snapping");
            check(!app::workspace_detail::sketch_external_reference_id_from_key("external_point:"+ref.id+":broken"),
                "Broken external endpoint was offered for snapping");
        }
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        check(flat->isVisible()&&flat->pending_value().first.external_references.size()==2,"Attached Flat Sketcher return lost endpoints");
        {
            const auto profile=flat->pending_value().first;
            check(profile.segments.size()==4,"Attached Flat mouse rectangle missing");
            for(const auto& source:profile.external_references)check(std::ranges::any_of(profile.constraints,[&](const auto& constraint) {
                return constraint.kind==sketcher::ConstraintKind::PointReference&&constraint.second_point_id==source.id;
            }),"Attached Flat rectangle did not retain both Bend endpoint contacts");
        }
        check(capture("flat-bend-attachment.png"),"Attached Flat screenshot failed");
        flat->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!flat_dialog(),"Attached Flat did not commit");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto attached_part=document::PartDocument::load(bend_path);
        check(attached_part.history.size()==2&&attached_part.history.back().flat.sheet_attachment,
            "Workspace did not persist attached Flat");
        // Exercise the source-picker handoff inside the real tabbed workspace,
        // including the outer window's properties and selection handlers.
        window.findChild<QAction*>("newDocumentAction")->trigger();flush();
        auto* new_drawing=window.findChild<QDialog*>("newDocumentDialog");check(new_drawing,"New Document did not open");
        new_drawing->findChild<QLineEdit*>("newDocumentFileName")->setText("linked-drawing-ui");
        for(auto* radio:new_drawing->findChildren<QRadioButton*>())
            radio->setChecked(radio->property("documentType").toString()=="drawing");
        bool source_requested=false,accept_source=false;QTimer source_picker;
        QObject::connect(&source_picker,&QTimer::timeout,&window,[&] {
            if(auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                source_picker.stop();source_requested=true;
                if(!accept_source){picker->reject();return;}
                picker->selectFile(QString::fromStdString(document::path_to_utf8(bend_path)));
                QMetaObject::invokeMethod(picker,"accept",Qt::QueuedConnection);
            }
        });
        const auto tabs_before_new=tabs->count();
        source_picker.start(10);new_drawing->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();source_picker.stop();flush();
        check(source_requested&&new_drawing->isVisible()&&tabs->count()==tabs_before_new,
            "Canceling Drawing source selection created a tab or closed New Document");
        accept_source=true;source_requested=false;
        source_picker.start(10);new_drawing->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();source_picker.stop();flush();
        check(source_requested&&!window.findChild<QDialog*>("newDocumentDialog"),"New Drawing did not request and accept its source");
        auto* drawing_window=dynamic_cast<app::DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));
        auto* drawing_canvas=window.findChild<QWidget*>("drawingCanvas");
        check(drawing_window&&drawing_canvas&&drawing_canvas->isVisible(),"Drawing canvas is not active");
        check(drawing_window->document_for_test().source_document_id==saved_bend.document_id&&
            drawing_window->document_for_test().sheets.front().views.empty(),"New Drawing did not store its source before inserting views");
        source_requested=false;source_picker.start(10);
        window.findChild<QAction*>("insertDrawingViewAction")->trigger();source_picker.stop();flush();
        check(!source_requested,"Insert View unexpectedly requested a source");
        const QPointF place=drawing_canvas->rect().center();
        for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,place,drawing_canvas->mapToGlobal(place.toPoint()),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(drawing_canvas,&event);
        }
        flush();auto* inserted=window.findChild<QDialog*>("drawingViewProperties");
        check(inserted&&inserted->isVisible(),"Selected source did not continue to view placement in the workspace");
        inserted->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(drawing_window->document_for_test().sheets.front().views.size()==1,
            "Workspace Insert View did not commit the selected source");
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(bend_path))),"Cannot return to source Part");flush();
        source_requested=false;accept_source=false;source_picker.start(10);
        auto* drawing_shortcut=window.findChild<QToolButton*>("documentKindButton");
        check(drawing_shortcut,"Part-to-Drawing shortcut is missing");
        drawing_shortcut->click();source_picker.stop();flush();
        check(!source_requested&&drawing_canvas->isVisible()&&
            drawing_window->document_for_test().source_document_id==saved_bend.document_id,
            "Part-to-Drawing shortcut prompted for an already known source");
        // A later cross-branch reference failure must not reject an earlier
        // View angle edit. The failed wall is red and its geometry is absent.
        auto box=document::PartDocument::load(gui_verification_paths().fixtures / "sheet/box-cross-branch.prtz");
        kernel::OcctKernel box_kernel;
        const auto box_cache=workspace::calculate_part_with_resolved_references(box_kernel,box);
        const auto box_path=directory/"box-reference-recovery.prtz";box.save(box_path,box_cache);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(box_path))),"Cannot open box reference fixture");flush();
        check(activate_test_body(application,window,box.body_history.active_body_id()),"Cannot activate box Body");
        const std::string box_bend="01a0af5d46a97ac7bdafefbc7c826e7d",box_wall="01a0af5d46a97ac7bdafefbc7c826ef7";
        window.show_parameter_dimensions(box_bend);flush();inline_edit(":angle","180");
        const auto wall_row=[&]() -> QTreeWidgetItem* {
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==box_wall&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;
            return nullptr;
        };
        check(wall_row()&&wall_row()->foreground(0).color()==QColor(210,75,65)&&!wall_row()->toolTip(0).isEmpty(),"Reference failure did not mark the later wall red");
        const auto& failed_mesh=dynamic_cast<viewer::MeshView*>(model_view)->mesh();
        check(std::ranges::none_of(failed_mesh.original_references.triangle_references,[&](const auto& r){return r.owner_id==box_wall;}),"Failed wall retained View geometry");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::PartDocument::load(box_path).find_container(box_bend)->bend.angle_degrees==180.,"Later reference failure rejected the earlier View edit");
        inline_edit(":angle","90");
        check(wall_row()&&wall_row()->foreground(0).color()!=QColor(210,75,65),"Repairing the earlier angle left the wall red");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        verify_component_sets_ui(application,window,directory);
        std::cout<<"Application selector, per-document modes, contextual Insert, live profile status and stable Save tabs passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

} // namespace zima::app
