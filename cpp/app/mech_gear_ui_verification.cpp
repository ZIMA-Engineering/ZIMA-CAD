#include "assembly_workspace_window.hpp"
#include "console_ui_verification.hpp"
#include "primitive_properties_dialog.hpp"
#include "mech_gear_parameter_panel.hpp"
#include "drawing_window.hpp"
#include "show_erase_dialog.hpp"
#include "application_settings.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/workspace/drawing_projection.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QAction>
#include <QDialogButtonBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QTableWidget>
#include <QTreeWidgetItemIterator>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QKeyEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QTemporaryDir>
#include <QSettings>
#include <numbers>
#include <QDir>
#include <QScopeGuard>
#include <QEventLoop>
#include <QTimer>
#include <iostream>

namespace zima::app {
int verify_mech_gear_workspace_ui(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    const auto check=[](bool condition,const char* text){if(!condition)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* widget,QPointF point,Qt::MouseButton button=Qt::LeftButton) {
        for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,point,QPointF(widget->mapToGlobal(point.toPoint())),type==QEvent::MouseMove?Qt::NoButton:button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(widget,&event);flush();
        }
    };
    try {
        std::cerr<<"Gear GUI: fixture\n";
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Gear fixture");
        const auto origin_id=part.body_history.find(body)->origin().id;
        const auto file=directory/"mech-gear-gui.prtz";part.save(file);
        window.resize(1500,1100);window.show();check(window.open_document_path(QString::fromStdWString(file.wstring())),"Gear GUI fixture did not open");flush();
        std::cerr<<"Gear GUI: opened\n";
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Gear Body activation failed");flush();
        auto* mode=window.findChild<QAction*>("applicationModeAction9");check(mode&&mode->isEnabled(),"Mechanics unavailable");mode->trigger();flush();
        auto* create=window.findChild<QAction*>("mechGearAction");check(create&&create->isEnabled()&&!create->icon().isNull(),"Gear command/icon missing");
        std::cerr<<"Gear GUI: command ready\n";
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
        auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"Gear workspace missing");
        const auto editor=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("mechGearPropertiesDialog"));};
        const auto state=[&]{return window.execute_console_command("documents").data;};
        const auto baseline=state();auto calls=kernel::body_calculation_count.load();
        create->trigger();flush();check(editor()&&editor()->mech_gear_panel(),"Gear creation dialog missing");
        std::cerr<<"Gear GUI: first dialog\n";
        check(editor()->windowType()==Qt::SubWindow,"Gear properties are not an internal window");
        for(const auto& [key,step]:std::vector<std::pair<const char*,double>>{
                {"gear_module",.1},{"gear_shift",.05},{"gear_pressure_angle",1},{"gear_helix_angle",1},
                {"side0_length",1},{"side1_length",1},{"gear_cutter_depth",.05},
                {"gear_cutter_radius",.05},{"gear_tip_shortening",.05},{"gear_thickness_reduction",.01}}){
            auto* field=editor()->findChild<QDoubleSpinBox*>(key);check(field,"Gear numeric field missing");
            const auto before=field->value();
            QKeyEvent up(QEvent::KeyPress,Qt::Key_Up,Qt::NoModifier);QApplication::sendEvent(field,&up);flush();
            check(std::abs(field->value()-before-step)<1e-10,"Gear numeric increment has the wrong magnitude");
            QKeyEvent down(QEvent::KeyPress,Qt::Key_Down,Qt::NoModifier);QApplication::sendEvent(field,&down);flush();
            check(std::abs(field->value()-before)<1e-10,"Gear numeric decrement did not restore its value");
        }
        auto* fine=editor()->findChild<QDoubleSpinBox*>("gear_shift");
        fine->findChild<QLineEdit*>()->setText(fine->locale().toString(.123456,'f',6));
        QKeyEvent tab(QEvent::KeyPress,Qt::Key_Tab,Qt::NoModifier);QApplication::sendEvent(fine,&tab);fine->interpretText();flush();
        check(std::abs(editor()->pending_value().mech_gear.shift-.123456)<1e-12,"Gear step size quantized typed input");
        editor()->reject();flush();check(state()==baseline&&kernel::body_calculation_count.load()==calls,"Gear create/Cancel changed the document");
        create->trigger();flush();auto* dialog=editor();check(dialog,"Gear could not restart");
        std::cerr<<"Gear GUI: second dialog\n";
        // Pair calculator changes only the pending first gear. Cancel preserves it.
        dialog->findChild<QSpinBox*>("gear_teeth")->setValue(14);flush();
        dialog->findChild<QPushButton*>("gearPairCalculation")->click();flush();
        auto* pair=window.findChild<QDialog*>("gearPairDialog");check(pair&&pair->windowType()==Qt::SubWindow,"Gear pair calculator missing");
        check(pair->findChild<QDoubleSpinBox*>("gearMateShift")->singleStep()==.05,"Mating-gear shift step differs from Properties");
        pair->findChild<QDoubleSpinBox*>("gearCenterDistance")->setValue(55.3);flush();
        pair->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(dialog->pending_value().mech_gear.shift==0&&state()==baseline,"Gear pair Cancel changed the draft or document");
        dialog->findChild<QPushButton*>("gearPairCalculation")->click();flush();pair=window.findChild<QDialog*>("gearPairDialog");
        pair->findChild<QDoubleSpinBox*>("gearCenterDistance")->setValue(55.3);flush();
        QMouseEvent pair_confirm(QEvent::MouseButtonDblClick,QPointF(35,35),QPointF(view->mapToGlobal(QPoint(35,35))),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(view,&pair_confirm);flush();
        check(!window.findChild<QDialog*>("gearPairDialog")&&editor()&&std::abs(dialog->pending_value().mech_gear.shift-.704663418630)<1e-10,"Gear pair middle confirmation did not update only its pending coefficient");
        check(kernel::body_calculation_count.load()==calls&&state()==baseline,"Gear pair helper calculated or committed material");
        dialog->findChild<QSpinBox*>("gear_teeth")->setValue(20);
        dialog->findChild<QDoubleSpinBox*>("gear_shift")->setValue(0);flush();
        auto* references=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
        check(references&&references->item(0,1),"Gear shared placement reference entry missing");
        click(references->viewport(),references->visualItemRect(references->item(0,1)).center());
        QTreeWidgetItem* origin=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==origin_id){origin=*it;break;}
        check(origin,"Gear Body Origin missing");for(auto* a=origin->parent();a;a=a->parent())a->setExpanded(true);
        tree->scrollToItem(origin);flush();click(tree->viewport(),tree->visualItemRect(origin).center());
        check(document::placement_references_use_whole_origin(dialog->pending_value().placement.references),"Gear whole-Origin mouse entry failed");
        std::cerr<<"Gear GUI: placed\n";
        check(dialog->set_inline_parameter_value("placement:reference_offset:0",4),"Gear shared placement correction unavailable");flush();
        check(dialog->set_inline_parameter_value("placement:rotation_z",17),"Gear angular correction unavailable");flush();
        check(std::abs(dialog->pending_value().placement.rotation_z-17)<1e-8,"Gear angular correction did not resolve");
        check(dialog->set_inline_parameter_value("side0_length",7)&&dialog->set_inline_parameter_value("side1_length",3),"Gear two widths unavailable");flush();
        check(!dialog->set_inline_parameter_value("gear_reference_diameter",99),"Gear derived diameter is editable");
        const auto parent_id=dialog->container_id();const auto placement=dialog->pending_value().placement;
        const auto check_pitch_circle=[&] {
            const auto& edges=view->mesh().edges;
            check(std::ranges::count_if(edges,[&](const auto& edge){return edge.reference.owner_id==parent_id&&
                edge.reference.semantic_key==document::gear_pitch_centerline_key&&edge.exact_spline&&edge.dash_dot;})==1,
                "Gear View pitch circle missing or duplicated");
        };
        check_pitch_circle();
        const auto has_dimension=[&](const char* key) {
            return std::ranges::any_of(view->mesh().dimensions,[&](const auto& dimension){return dimension.reference.owner_id==parent_id&&dimension.reference.semantic_key==key;});
        };
        for(const auto* key:{"parameter:side0_length","parameter:side1_length","parameter:gear_reference_diameter","parameter:gear_base_diameter",
                "parameter:gear_tip_diameter","parameter:gear_root_diameter","parameter:gear_pressure_angle"})
            check(has_dimension(key),"Gear live parameter dimension missing");
        check(kernel::body_calculation_count.load()==calls&&!view->transient_edges().empty(),"Gear preview calculated material or omitted wire");
        dialog->set_reference_inspected(0,true);flush();dialog->clear_reference_highlights();
        dialog->resize(dialog->width()+40,dialog->height()+30);flush();
        window.grab().save(QString::fromStdWString((directory/"mech-gear-create.png").wstring()));
        click(view,{35,35},Qt::MiddleButton);check(editor(),"A short middle click committed the gear");
        QElapsedTimer timer;timer.start();
        QMouseEvent confirm(QEvent::MouseButtonDblClick,QPointF(35,35),QPointF(view->mapToGlobal(QPoint(35,35))),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(view,&confirm);flush();check(!editor(),"Gear middle double-click did not confirm");
        std::cout<<"Gear GUI create_ms="<<timer.elapsed()<<'\n'<<std::flush;
        const auto save=[&]{window.findChild<QAction*>("saveDocumentAction")->trigger();flush();check(!view->mesh().triangles.empty(),"Gear final Body disappeared");return document::PartDocument::load(file);};
        auto persisted=save();check(persisted.reference_errors.empty(),"Created gear is unresolved");
        check_pitch_circle();
        auto* axes=window.findChild<QAction*>("showAxesAction");check(axes,"Axes visibility control missing");
        const auto axis_revision=state();const auto axis_calls=kernel::body_calculation_count.load();
        const bool axes_initial=axes->isChecked();
        for(bool visible:{false,true}){
            axes->setChecked(visible);flush();check_pitch_circle();
            check(view->reference_visible(viewer::ReferenceVisibility::Axes)==visible,"Gear axes toggle did not reach the View");
        }
        axes->setChecked(axes_initial);flush();
        check(state()==axis_revision&&kernel::body_calculation_count.load()==axis_calls,"Gear axes toggle calculated or changed the document");
        {
            // Exercise the real axis painter in isolation so other model datums
            // cannot make a missing pitch circle pass an image comparison.
            viewer::MeshView probe(&window);probe.setGeometry(40,240,600,400);
            auto specimen=*persisted.find_container(parent_id);specimen.placement={};
            probe.set_mesh(document::gear_pitch_centerline(specimen));probe.set_selection_contract({});
            probe.set_reference_visibility(viewer::ReferenceVisibility::Origins,false);
            probe.set_standard_view(viewer::StandardView::Top);probe.show();probe.raise();probe.fit_all();flush();
            for(const auto* theme:{"light","dark","light"}){
                auto palette=probe.palette();palette.setColor(QPalette::Window,QString::fromLatin1(theme)=="dark"?Qt::black:Qt::white);
                probe.setPalette(palette);probe.set_reference_visibility(viewer::ReferenceVisibility::Axes,false);flush();
                const auto hidden=probe.grabFramebuffer();
                probe.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);flush();
                const auto shown=probe.grabFramebuffer();
                check(!shown.isNull()&&shown.size()==hidden.size(),"Gear circle framebuffer unavailable");
                unsigned changed=0;
                for(int y=0;y<shown.height();++y)for(int x=0;x<shown.width();++x)
                    if(shown.pixel(x,y)!=hidden.pixel(x,y))++changed;
                check(changed>80&&changed<unsigned(shown.width()*shown.height()/10),"Pitch circle axes toggle did not change only the datum strokes");
                check(shown.save(QString::fromStdWString((directory/(std::string("gear-pitch-circle-")+theme+".png")).wstring())),"Gear pitch circle capture failed");
            }
        }
        check(persisted.find_container(parent_id)&&persisted.find_container(parent_id)->placement==placement,"Gear placement did not persist");
        for(const auto* role:{"blank","cut","pattern"})check(persisted.find_container(parent_id+":"+role),"Gear child missing");
        const auto row=[&]()->QTreeWidgetItem* {
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==parent_id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;
            return nullptr;
        };
        check(row()&&row()->childCount()>=3&&!row()->data(0,Qt::UserRole+40).toBool(),"Gear Tree group is missing or red");
        calls=kernel::body_calculation_count.load();const auto revision=state();timer.restart();
        window.show_tree_item_properties(row());flush();check(editor(),"Gear Properties cannot reopen");
        check(editor()->pending_value().placement.references==placement.references,"Gear reopened references changed");
        editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Gear unchanged OK failed");
        check_pitch_circle();
        check(kernel::body_calculation_count.load()==calls&&state()==revision,"Gear unchanged OK calculated or committed");
        std::cout<<"Gear GUI unchanged_properties_ms="<<timer.elapsed()<<'\n'<<std::flush;
        tree->scrollToItem(row());flush();click(tree->viewport(),tree->visualItemRect(row()).center());
        check(!has_dimension("parameter:side0_length"),"Gear single Tree click exposed dimensions");
        const auto point=QPointF(tree->visualItemRect(row()).center());
        QMouseEvent twice(QEvent::MouseButtonDblClick,point,QPointF(tree->viewport()->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(),&twice);flush();check(has_dimension("parameter:side0_length"),"Gear double Tree click omitted dimensions");
        check_pitch_circle();
        check(kernel::body_calculation_count.load()==calls&&state()==revision,"Gear inspection changed the document");
        check(!view->container_inspection_wire().empty(),"Gear inspection has no authored preview wire");
        for(auto widths:{std::array<double,2>{0,10},{12,0},{6,4}}) {
            const auto previous=save().find_container(parent_id)->feature.sides;
            window.show_tree_item_properties(row());flush();dialog=editor();check(dialog,"Gear width edit unavailable");
            check(dialog->set_inline_parameter_value("side0_length",widths[0])&&dialog->set_inline_parameter_value("side1_length",widths[1]),"Gear width edit failed");flush();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Gear width OK failed");
            persisted=save();check(persisted.reference_errors.empty(),"Gear width edit became unresolved");
            check_pitch_circle();
            const auto current=persisted.find_container(parent_id)->feature.sides;
            for(unsigned side=0;side<2;++side)check(widths[side]==0?current[side].operation==document::FeatureSideOperation::None:
                current[side].operation==document::FeatureSideOperation::Extrusion&&current[side].length==widths[side],"Gear width did not persist");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().find_container(parent_id)->feature.sides==previous,"Gear width Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(save().find_container(parent_id)->feature.sides==current,"Gear width Redo failed");
            check_pitch_circle();
        }
        calls=kernel::body_calculation_count.load();const auto before_cancel=state();
        window.show_tree_item_properties(row());flush();dialog=editor();
        check(dialog->set_inline_parameter_value("placement:reference_offset:0",9),"Reopened gear placement correction missing");
        dialog->findChild<QSpinBox*>("gear_teeth")->setValue(14);flush();dialog->reject();flush();
        check(state()==before_cancel&&kernel::body_calculation_count.load()==calls,"Gear edit/Cancel calculated or committed");
        check(save().find_container(parent_id)->placement==placement,"Gear Cancel changed placement");
        check_pitch_circle();
        view->fit_all();flush();window.grab().save(QString::fromStdWString((directory/"mech-gear-result.png").wstring()));
        window.finish_parameter_dimensions();flush();
        std::optional<QPointF> pick;
        for(int y=15;y<view->height()-15&&!pick;y+=12)for(int x=15;x<view->width()-15&&!pick;x+=12){
            const auto offered=view->selection_candidates_at(QPointF(x,y));
            if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Container&&
                (offered.front().owner_id==parent_id||offered.front().owner_id.starts_with(parent_id+":")))pick=QPointF(x,y);
        }
        check(pick.has_value(),"Gear cannot be selected as a whole in View");
        const auto inspect_state=state();calls=kernel::body_calculation_count.load();
        click(view,*pick);check(tree->currentItem()==row()&&!has_dimension("parameter:side0_length"),"Gear View single click lost Tree synchronization or exposed dimensions");
        static_cast<void>(view->grabFramebuffer());
        check(view->property("gpuSourceWireVertexCount").toInt()>0&&view->property("selectedFeatureFaceTriangleCount").toULongLong()==0,"Gear selection is not authored wire only");
        const auto double_click=[&](QPointF p){
            QMouseEvent event(QEvent::MouseButtonDblClick,p,QPointF(view->mapToGlobal(p.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        double_click(*pick);check(has_dimension("parameter:side0_length")&&tree->currentItem()==row(),"Gear View double click did not inspect its dimensions");
        check(state()==inspect_state&&kernel::body_calculation_count.load()==calls,"Gear View selection calculated or committed");
        const auto dimension_label=[&](const char* key){
            const auto& dims=view->mesh().dimensions;
            const auto found=std::ranges::find_if(dims,[&](const auto& d){return d.reference.owner_id==parent_id&&d.reference.semantic_key==key;});
            check(found!=dims.end(),"Gear dimension missing before mouse edit");
            viewer::ViewerCandidate candidate{viewer::CandidateKind::Dimension,0,static_cast<std::size_t>(found-dims.begin()),parent_id,key,{}};
            const auto label=view->candidate_dimension_label_position(candidate);check(label.has_value(),"Gear dimension has no label");return *label;
        };
        double_click(dimension_label("parameter:gear_reference_diameter"));
        check(!view->findChild<QLineEdit*>("inlineDimensionValueEdit")&&state()==inspect_state,"Read-only gear diameter opened an editor");
        for(unsigned side=0;side<2;++side){
            const auto key=std::string("parameter:side")+std::to_string(side)+"_length";
            double_click(dimension_label(key.c_str()));auto* field=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
            check(field&&field->isVisible(),"Gear width double click did not open its value editor");field->setText(side?"5":"9");
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(field,&enter);flush();
            check(save().find_container(parent_id)->feature.sides[side].length==(side?5.:9.),"Gear width mouse edit did not commit");
        }
        window.finish_parameter_dimensions();flush();
        const auto before_failure=state();calls=kernel::body_calculation_count.load();
        window.show_tree_item_properties(row());flush();dialog=editor();check(dialog,"Gear failure fixture has no Properties");
        dialog->findChild<QDoubleSpinBox*>("gear_cutter_radius")->setValue(20);flush();
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(editor()&&state()==before_failure,"First failed gear GUI OK changed the document");
        const auto failed_calls=kernel::body_calculation_count.load();
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!editor()&&kernel::body_calculation_count.load()==failed_calls,"Second failed gear GUI OK recalculated or did not close");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::PartDocument::load(file).reference_errors.contains(parent_id),"Failed gear GUI definition was not saved unresolved");
        window.findChild<QAction*>("undoAction")->trigger();flush();persisted=save();check(persisted.reference_errors.empty(),"Undo did not repair the failed gear");
        std::cout<<"Gear View selection, readonly diameter, two mouse width edits and failed GUI confirmation passed.\n"<<std::flush;
        std::vector<kernel::BodyResult> bodies;persisted=document::PartDocument::load(file,&bodies);check(!bodies.empty(),"Gear drawing source cache missing");
        auto sheet=drawing::DrawingDocument::create_default();sheet.source_document_id=persisted.document_id;sheet.source_path=file;
        auto top=drawing::DrawingDocument::create_view(persisted.document_id,file,bodies.back().mesh,drawing::ViewOrientation::Top);
        top.x=110;top.y=100;sheet.sheets.front().views={top};
        const auto drawing_file=directory/"mech-gear-dimensions.drwz";sheet.save(drawing_file);
        check(window.open_document_path(QString::fromStdWString(drawing_file.wstring())),"Gear drawing could not open");flush();
        auto* drawing_window=dynamic_cast<DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));check(drawing_window,"Gear drawing workspace missing");
        window.findChild<QAction*>("regenerateDrawingViewAction")->trigger();flush();drawing_window->select_view(top.id);flush();
        auto* show=window.findChild<QAction*>("drawingShowEraseAction");check(show&&show->isEnabled(),"Gear Drawing Show/Erase unavailable");show->trigger();flush();
        auto* annotations=window.findChild<QDialog*>("drawingShowEraseDialog");check(annotations,"Gear Show/Erase dialog missing");
        for(const auto* name:{"showEraseConstruction","showEraseSymbols"})annotations->findChild<QCheckBox*>(name)->setChecked(false);
        auto* items=annotations->findChild<QTreeWidget*>("showEraseItems");unsigned selected=0;
        for(int i=0;i<items->topLevelItemCount();++i){auto* item=items->topLevelItem(i);
            if(item->toolTip(0).startsWith(QString::fromStdString(parent_id+" / parameter:gear_"))||
                item->toolTip(0)==QString::fromStdString(parent_id+" / gear:pitch-circle")){item->setCheckState(0,Qt::Checked);++selected;}}
        check(selected==6,"Gear pitch circle, four diameters and pressure angle missing from Show/Erase");
        annotations->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        const auto visible=[&]{return std::ranges::count_if(drawing_window->document_for_test().find_view(top.id)->model_annotations,[](const auto& a){return a.visible;});};
        check(visible()==6,"Gear Show/Erase did not commit selected annotations");
        window.findChild<QAction*>("undoAction")->trigger();flush();check(visible()==0,"Gear Show/Erase Undo failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();check(visible()==6,"Gear Show/Erase Redo failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(drawing::DrawingDocument::load(drawing_file).find_view(top.id)->model_annotations==drawing_window->document_for_test().find_view(top.id)->model_annotations,"Gear drawing save changed annotations");
        drawing_window->fit_sheet();flush();window.grab().save(QString::fromStdWString((directory/"mech-gear-drawing.png").wstring()));
        drawing_window->export_pdf(directory/"mech-gear-dimensions.pdf");
        drawing_window->export_dxf(directory/"mech-gear-dimensions.dxf");
        check(std::filesystem::file_size(directory/"mech-gear-dimensions.pdf")>1000&&std::filesystem::file_size(directory/"mech-gear-dimensions.dxf")>1000,"Gear vector output is empty");
        std::cout<<"Gear Drawing Show/Erase, Undo/Redo, native persistence and PDF/DXF output passed.\n"<<std::flush;
        // A separate native fixture supplies a real axial section; the open
        // user's/earlier test Part is never changed to add its section definition.
        auto section_part=persisted;section_part.document_id=document::PartDocument::create_default().document_id;
        auto section=document::create_section();static_cast<void>(section.sketch.add_segment(-50,0,50,0));section_part.sections.push_back(section);
        const auto section_file=directory/"gear-section-source.prtz";section_part.save(section_file,bodies);
        auto axial_sheet=drawing::DrawingDocument::create_default();axial_sheet.source_document_id=section_part.document_id;axial_sheet.source_path=section_file;
        auto side=drawing::DrawingDocument::create_view(section_part.document_id,section_file,bodies.back().mesh,drawing::ViewOrientation::Front);
        side.x=105;side.y=190;side.scale=3;side.use_sheet_scale=false;
        auto cut=drawing::DrawingDocument::create_view(section_part.document_id,section_file,bodies.back().mesh,drawing::ViewOrientation::Front);
        cut.section_id=section.id;cut.x=105;cut.y=100;cut.scale=3;cut.use_sheet_scale=false;
        const auto axial_file=directory/"gear-pitch-lines.drwz";
        workspace::DrawingProjection projection(nullptr,axial_file);projection.project(side,{});projection.project(cut,{});
        check(cut.section_snapshot&&std::ranges::any_of(cut.projected_edges,[](const auto& edge){return edge.hatch;}),"Gear axial fixture has no real Section hatch");
        axial_sheet.sheets.front().views={side,cut};axial_sheet.save(axial_file);
        check(window.open_document_path(QString::fromStdWString(axial_file.wstring())),"Gear axial Drawing could not open");flush();
        drawing_window=dynamic_cast<DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));check(drawing_window,"Axial Drawing workspace missing");
        const auto axial_calls=kernel::body_calculation_count.load();
        for(const auto& view_id:{side.id,cut.id}){
            drawing_window->select_view(view_id);flush();window.findChild<QAction*>("drawingShowEraseAction")->trigger();flush();
            annotations=window.findChild<QDialog*>("drawingShowEraseDialog");check(annotations,"Axial Show/Erase missing");
            items=annotations->findChild<QTreeWidget*>("showEraseItems");selected=0;
            for(int i=0;i<items->topLevelItemCount();++i){auto* item=items->topLevelItem(i);
                check(item->toolTip(0)!=QString::fromStdString(parent_id+" / gear:pitch-circle"),"Axial Show/Erase offers a collapsed pitch circle");
                if(item->toolTip(0).startsWith(QString::fromStdString(parent_id+" / gear:pitch-cylinder:"))){item->setCheckState(0,Qt::Checked);++selected;}}
            check(selected==2,"Axial Show/Erase does not offer both pitch lines");
            annotations->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto line_count=[&]{return std::ranges::count_if(drawing_window->document_for_test().find_view(view_id)->model_annotations,[](const auto& a){return a.visible&&drawing::pitch_line_annotation(a);});};
            check(line_count()==2,"Pitch lines did not commit");window.findChild<QAction*>("undoAction")->trigger();flush();check(line_count()==0,"Pitch lines Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(line_count()==2,"Pitch lines Redo failed");
            const auto& current=*drawing_window->document_for_test().find_view(view_id);
            std::vector<kernel::EdgeReference> refs;
            for(const auto& a:current.model_annotations)if(a.visible&&drawing::pitch_line_annotation(a))refs.push_back({a.source.owner_id,a.source.semantic_id,a.source.instance_path});
            auto dimension=drawing::make_drawing_dimension(view_id);dimension.attachments={{drawing::DimensionAttachmentKind::Line,refs[0],{},.5},{drawing::DimensionAttachmentKind::Line,refs[1],{},.5}};
            const auto evaluated=drawing::evaluate_drawing_dimension(current,dimension);
            check(evaluated.state==drawing::MeasurementState::Resolved&&evaluated.presentations.size()==1&&std::abs(evaluated.presentations.front().value-40)<1e-8,"Axial pitch-line measurement is incorrect");
            auto attachments=commands::Json::array();for(const auto& ref:refs)attachments.push_back({{"kind","line"},{"reference",{{"owner",ref.owner_id},{"key",ref.semantic_key},{"instance_path",ref.instance_path}}},{"parameter",.5}});
            const auto created_dimension=window.execute_console_command(QString::fromStdString(commands::Json{{"command","drawing.dimension.create"},{"arguments",{{"view",view_id},{"kind","linear"},{"attachments",attachments}}}}.dump()));
            check(created_dimension.ok,"Associative pitch-line Drawing dimension could not be committed");flush();
        }
        check(kernel::body_calculation_count.load()==axial_calls,"Pitch-line Show/Erase invoked the solid kernel");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto restored=drawing::DrawingDocument::load(axial_file);
        for(const auto& view_id:{side.id,cut.id})check(restored.find_view(view_id)->model_annotations==drawing_window->document_for_test().find_view(view_id)->model_annotations,"Axial annotations lost native persistence");
        check(restored.sheets.front().dimensions.size()==2,"Pitch-line dimensions did not persist");
        for(const auto& dimension:restored.sheets.front().dimensions)check(drawing::evaluate_drawing_dimension(*restored.find_view(dimension.view_id),dimension).state==drawing::MeasurementState::Resolved,"Reopened pitch-line dimension lost its association");
        drawing_window->fit_sheet();flush();window.grab().save(QString::fromStdWString((directory/"gear-pitch-lines.png").wstring()));
        drawing_window->export_pdf(directory/"gear-pitch-lines.pdf");drawing_window->export_dxf(directory/"gear-pitch-lines.dxf");
        std::cout<<"Gear side/Section pitch lines, measurement, Show/Erase Undo/Redo, native persistence and vector output passed.\n"<<std::flush;
        {
            const auto original=ApplicationSettings::load(QString::fromStdWString(directory.wstring()));
            const auto restore=qScopeGuard([&]{apply_application_translations(application,original);});
            for(const auto* language:{"cs","en","de","fr","ru"}){
                QTemporaryDir temporary;QSettings ini(temporary.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",language);ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                const auto settings=ApplicationSettings::load(temporary.path());apply_application_translations(application,settings);
                ShowEraseDialog translated(side,{},[](const auto&){},&window);translated.show();flush();
                auto* rows=translated.findChild<QTreeWidget*>("showEraseItems");unsigned found=0;
                for(int i=0;i<rows->topLevelItemCount();++i){auto* row=rows->topLevelItem(i);
                    if(row->toolTip(0).contains("gear:pitch-cylinder:")){
                        const int number=row->toolTip(0).endsWith("first")?1:2;
                        check(row->text(0)==settings.qt_translations.value("Gear pitch line %1").arg(number),"Pitch-line label is not localized");++found;}}
                check(found==2,"Localized Show/Erase omits a pitch line");translated.reject();flush();
            }
        }
        {
            workspace::Workspace live;kernel::OcctKernel engine;
            auto shaft_part=document::PartDocument::create_default();const auto shaft_body=shaft_part.body_history.create_body("Axis fixture");
            const auto shaft_id=shaft_part.document_id;live.add_part(shaft_part);live.activate(shaft_id);
            auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;static_cast<void>(sketch.add_circle(0,0,3));
            auto shaft=document::PartDocument::create_feature_container(sketch.id);shaft.feature.sides[0].length=25;
            workspace::commit_profile(live,engine,shaft_id,shaft,workspace::ProfileEditMode::Create,sketch);
            const auto* native=live.open_part(shaft_id);const auto shaft_file=directory/"gear-axis-shaft.prtz";
            native->session.document().save(shaft_file,native->session.calculated_boundaries());
            check(window.open_document_path(QString::fromStdWString(shaft_file.wstring())),"Gear Axis fixture could not open");flush();
            check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",shaft_body}}}}.dump())).ok,"Gear Axis Body activation failed");flush();
            window.findChild<QAction*>("applicationModeAction9")->trigger();flush();window.findChild<QAction*>("mechGearAction")->trigger();flush();
            dialog=editor();check(dialog,"Gear Axis Properties missing");dialog->findChild<QSpinBox*>("gear_teeth")->setValue(8);flush();
            view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));view->set_view_direction({-1,-1,-2});view->fit_all();flush();
            // Mouse coordinates must come from the settled camera, as in the
            // existing cylinder-picking Groove fixture.
            {QEventLoop loop;QTimer::singleShot(950,&loop,&QEventLoop::quit);loop.exec();}flush();
            const auto axis_calls=kernel::body_calculation_count.load();std::optional<QPointF> hit;
            const auto& references=native->session.calculated_boundaries().back().body_outputs.at(shaft_body)->mesh.original_references;
            for(int y=20;y<view->height()-20&&!hit;y+=5)for(int x=20;x<view->width()-20&&!hit;x+=5){
                const auto candidates=view->selection_candidates_at({double(x),double(y)});
                if(candidates.empty()||candidates.front().kind!=viewer::CandidateKind::Face)continue;
                const auto& candidate=candidates.front();
                const auto face=std::ranges::find_if(references.triangle_references,[&](const auto& f){return f.owner_id==candidate.owner_id&&f.semantic_key==candidate.semantic_key;});
                if(face!=references.triangle_references.end()&&face->surface&&face->surface->kind==kernel::SurfaceGeometry::Kind::Cylinder)hit=QPointF(x,y);
            }
            check(hit.has_value(),"Gear cylindrical placement face is not mouse selectable");click(view,*hit);
            auto* type=dialog->findChild<QComboBox*>("placementReferenceType0");check(type&&type->findData(1)>=0,"Gear cylindrical reference has no Axis mode");type->setCurrentIndex(type->findData(1));flush();
            const auto pending=dialog->pending_value();check(pending.placement.references.front().use_axis&&pending.placement.references.front().orientation_role=="top","Gear cylinder Axis did not select local Z");
            const auto axis_frame=kernel::annotation_frame({},{pending.placement.rotation_x,pending.placement.rotation_y,pending.placement.rotation_z});
            // Either directed branch is coaxial; the shared orientation control
            // retains the branch chosen from the face instead of forcing +Z.
            check(std::abs(std::abs(axis_frame.axes[2].z)-1)<1e-8&&std::hypot(pending.placement.x,pending.placement.y)<1e-8,"Gear preview is not coaxial with its cylindrical source");
            check(kernel::body_calculation_count.load()==axis_calls,"Gear Axis input calculated material");
            const auto gear_id=dialog->container_id();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Gear Axis OK failed");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();auto axis_saved=document::PartDocument::load(shaft_file);
            check(axis_saved.find_container(gear_id)&&axis_saved.find_container(gear_id)->placement.references.front().orientation_role=="top"&&axis_saved.reference_errors.empty(),"Gear Axis did not persist a valid orientation");
            const auto saved_frame=kernel::annotation_frame({},{axis_saved.find_container(gear_id)->placement.rotation_x,axis_saved.find_container(gear_id)->placement.rotation_y,axis_saved.find_container(gear_id)->placement.rotation_z});
            check(std::abs(saved_frame.axes[2].z-axis_frame.axes[2].z)<1e-8,"Gear Axis OK changed the selected direction");
            window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("redoAction")->trigger();flush();
            window.findChild<QAction*>("regeneratePartAction")->trigger();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            axis_saved=document::PartDocument::load(shaft_file);check(axis_saved.reference_errors.empty()&&axis_saved.find_container(gear_id)->placement.references.front().orientation_role=="top","Gear Axis changed after Undo/Redo or regeneration");
            tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* gear_row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==gear_id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){gear_row=*it;break;}
            check(gear_row,"Gear Axis tree row missing");window.show_tree_item_properties(gear_row);flush();dialog=editor();check(dialog,"Gear Axis edit did not reopen");
            check(dialog->pending_value().placement.references.front().orientation_role=="top","Reopened gear Axis changed orientation");dialog->reject();flush();
            window.grab().save(QString::fromStdWString((directory/"gear-cylinder-axis.png").wstring()));
            std::cout<<"Gear cylinder View pick, Axis selector, coaxial preview, OK, save, Undo/Redo, regeneration and edit/Cancel passed.\n"<<std::flush;
        }
        {
            auto helical=document::PartDocument::create_default();const auto helical_body=helical.body_history.create_body("Helical GUI");
            const auto path=directory/"helical-gear-gui.prtz";helical.save(path);
            check(window.open_document_path(QString::fromStdWString(path.wstring())),"Helical fixture did not open");flush();
            check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",helical_body}}}}.dump())).ok,"Helical Body activation failed");
            window.findChild<QAction*>("applicationModeAction9")->trigger();flush();window.findChild<QAction*>("mechGearAction")->trigger();flush();
            dialog=editor();check(dialog,"Helical Properties missing");const auto initial_calls=kernel::body_calculation_count.load();
            dialog->findChild<QSpinBox*>("gear_teeth")->setValue(14);
            dialog->findChild<QDoubleSpinBox*>("gear_helix_angle")->setValue(25);
            check(dialog->set_inline_parameter_value("side0_length",7)&&dialog->set_inline_parameter_value("side1_length",3),"Helical widths unavailable");flush();
            dialog->findChild<QPushButton*>("gearPairCalculation")->click();flush();
            auto* helper=window.findChild<QDialog*>("gearPairDialog");check(helper,"Helical pair calculator missing");
            check(std::abs(helper->findChild<QDoubleSpinBox*>("gearCenterDistance")->value()-54/std::cos(25*std::numbers::pi/180.))<1e-6,"Helical nominal center uses the normal module as transverse");
            helper->findChild<QDoubleSpinBox*>("gearCenterDistance")->setValue(61);flush();
            helper->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(std::abs(dialog->pending_value().mech_gear.shift-.757653109228)<1e-9,"Helical pair correction is wrong");
            dialog->findChild<QDoubleSpinBox*>("gear_shift")->setValue(0);flush();
            check(kernel::body_calculation_count.load()==initial_calls,"Helical input/preview calculated material");
            const auto gear_id=dialog->container_id();
            window.grab().save(QString::fromStdWString((directory/"helical-preview.png").wstring()));
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Helical creation failed");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            auto saved=document::PartDocument::load(path);check(saved.reference_errors.empty()&&saved.find_container(gear_id)->mech_gear.helix_degrees==25,"Helical creation did not persist");
            tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==gear_id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
            check(row,"Helical Tree row missing");window.show_tree_item_properties(row);flush();dialog=editor();check(dialog,"Helical edit did not open");
            const auto unchanged_calls=kernel::body_calculation_count.load();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&kernel::body_calculation_count.load()==unchanged_calls,"Unchanged helical OK recalculated");
            row=nullptr;tree=window.findChild<QTreeWidget*>("documentTree");
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==gear_id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
            check(row,"Helical Tree row missing after unchanged OK");window.show_tree_item_properties(row);flush();dialog=editor();check(dialog,"Helical second edit did not open");
            dialog->findChild<QDoubleSpinBox*>("gear_helix_angle")->setValue(-25);
            check(dialog->set_inline_parameter_value("side0_length",0)&&dialog->set_inline_parameter_value("side1_length",10),"Helical negative width edit failed");flush();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Helical hand edit failed");
            window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("redoAction")->trigger();flush();
            window.findChild<QAction*>("regeneratePartAction")->trigger();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            saved=document::PartDocument::load(path);const auto* final=saved.find_container(gear_id);
            check(final&&saved.reference_errors.empty()&&final->mech_gear.helix_degrees==-25&&
                final->feature.sides[0].operation==document::FeatureSideOperation::None&&final->feature.sides[1].length==10,"Helical hand/width lost through Undo/Redo, regeneration or save");
            window.grab().save(QString::fromStdWString((directory/"helical-result.png").wstring()));
            std::cout<<"Helical GUI preview, pair correction, creation, unchanged OK, hand/width edits, Undo/Redo, regeneration and native persistence passed.\n"<<std::flush;
        }
        std::cout<<"PASS gear GUI create/Cancel, whole-Origin placement, numeric correction, live readonly dimensions, middle confirmation, grouped Tree, unchanged OK, inspection, repeated widths, Undo/Redo and native persistence.\n";
        return 0;
    }catch(const std::exception& error){window.grab().save(QString::fromStdWString((directory/"mech-gear-failure.png").wstring()));std::cerr<<error.what()<<'\n';return 1;}
}
}
