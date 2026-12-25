#include "../tests/gui_profile_fixture.hpp"
#include "../tests/profile_solid_fixture.hpp"
#include "../tests/sheet_bend_measurement_fixture.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include "../tests/failed_history_measurement_fixture.hpp"
#include "measurement_ui_verification.hpp"
#include "assembly_workspace_window.hpp"
#include "measurement_dialog.hpp"
#include "mass_properties_dialog.hpp"
#include "primitive_properties_dialog.hpp"
#include "tree_reference_state.hpp"
#include <QTableWidget>
#include <QComboBox>
#include "drawing_window.hpp"
#include "drawing_dimension_dialog.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/measurement_record.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/commands/dispatcher.hpp>
#include <QAction>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QTabBar>
#include <QMenu>
#include <QTimer>
#include <QElapsedTimer>
#include <iostream>
#include <numbers>

namespace zima::app {
int verify_measurement_inspector(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory){
try{
    const auto check=[](bool condition,const char* message){if(!condition)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);};
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BODY_MEASUREMENT_SOURCE_ONLY")) {
        const auto source=std::filesystem::path(qEnvironmentVariable("ZIMA_BODY_MEASUREMENT_SOURCE").toStdWString());
        check(!source.empty()&&std::filesystem::exists(source),"Body measurement source is missing");
        check(window.open_document_path(QString::fromStdString(source.string())),"Cannot open body measurement source");
        window.resize(1200,850);window.show();flush();
        if(const auto capture=qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE");
                !capture.isEmpty()) {
            auto* view=dynamic_cast<viewer::MeshView*>(
                window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(view,"Body measurement source View is unavailable");
            view->fit_all();flush();
            check(view->grabFramebuffer().save(capture),
                "Cannot capture body measurement source View");
        }
        auto* action=window.findChild<QAction*>("massPropertiesAction");
        check(action&&action->isEnabled(),"Body properties action is unavailable for the source");
        const auto dialog=[&]()->MassPropertiesDialog* {
            for(auto* child:window.findChildren<QDialog*>())
                if(auto* value=dynamic_cast<MassPropertiesDialog*>(child);value&&value->isVisible())return value;
            return nullptr;
        };
        const auto before=window.execute_console_command("documents").data;
        const auto initial_calls=kernel::body_calculation_count.load();
        for(int attempt=1;attempt<=2;++attempt) {
            QElapsedTimer timer;timer.start();action->trigger();flush();
            const auto elapsed=timer.elapsed();auto* opened=dialog();
            check(opened,"Body properties did not open for the source");
            if(const auto& measured=opened->assembly_measurement()) {
                std::cout<<"Assembly measurement "<<attempt<<": "<<elapsed<<" ms, occurrences="<<measured->count
                         <<", volume="<<measured->volume<<", area="<<measured->area<<", mass="<<measured->mass_kg.value_or(-1)
                         <<", inertia="<<measured->inertia_kg_mm2.has_value()<<std::endl;
                const auto expected=qEnvironmentVariableIntValue("ZIMA_MEASUREMENT_EXPECT_EXCLUDED");
                check(measured->complete==(expected==0)&&measured->excluded==std::size_t(expected)&&
                      measured->count&&measured->volume>0&&kernel::body_calculation_count.load()==initial_calls,
                      "Unexpected measurement exclusions or solid recalculation");
                if(expected) {
                    const auto* label=opened->findChild<QLabel*>("bodyPropertiesResults");
                    check(label&&!measured->first_excluded.empty()&&label->text().contains(
                        QObject::tr("Subtotal only. Excluded components: %1. First excluded: %2.")
                            .arg(expected).arg(QString::fromStdString(measured->first_excluded)))&&
                        !measured->mass_kg&&!measured->inertia_kg_mm2,"Unlabelled partial assembly measurement");
                    std::cout<<"Excluded: "<<expected<<" first="<<measured->first_excluded<<std::endl;
                }
                opened->reject();flush();continue;
            }
            const auto row=opened->current();
            check(row.error.empty()&&row.integrals&&row.volume>0&&row.area>0,
                "Body properties source values are incomplete");
            std::cout<<"Body measurement source open "<<attempt<<": "<<elapsed<<" ms; volume="
                <<row.volume<<" area="<<row.area<<'\n';
            opened->reject();flush();
        }
        check(window.execute_console_command("documents").data==before,
            "Body properties inspection changed the source document");
        std::cout<<"Body measurement source preview and repeat-cache check passed\n";return 0;
    }
    auto part=document::PartDocument::create_default();auto box=test::rectangular_feature(part,{10,20,30});part.history={box};
    part.physical_parameters["MASS_DENSITY"]="7850";part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    kernel::OcctKernel kernel;const auto bodies=kernel.evaluate_history(part.kernel_operations());
    const auto path=directory/"measurement-ui.prtz";part.save(path,bodies);
    check(window.open_document_path(QString::fromStdString(path.string())),"Cannot open measurement fixture");
    window.resize(1200,850);window.show();flush();
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
    auto* action=window.findChild<QAction*>("measureAction");
    check(view&&action&&action->isEnabled()&&!action->icon().isNull(),"Measurement toolbar action missing");
    const auto dialog=[&]()->MeasurementDialog*{
        for(auto* child:window.findChildren<QDialog*>())
            if(auto* d=dynamic_cast<MeasurementDialog*>(child);d&&d->isVisible())return d;
        return nullptr;
    };
    const auto mouse=[&](QEvent::Type type,QPointF at,Qt::MouseButton button){
        QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),button,
            type==QEvent::MouseButtonRelease||type==QEvent::MouseMove?Qt::NoButton:button,Qt::NoModifier);
        QApplication::sendEvent(view,&event);
    };
    const auto click=[&](QPointF at,Qt::MouseButton button){
        mouse(QEvent::MouseMove,at,Qt::NoButton);mouse(QEvent::MouseButtonPress,at,button);
        mouse(QEvent::MouseButtonRelease,at,button);flush();
    };
    const auto select=[&](viewer::CandidateKind kind,const std::string& occurrence=std::string{},const std::string& owner=std::string{},const std::string& key=std::string{}){
        const auto matches=[&](const auto& c){return c.kind==kind&&(occurrence.empty()||c.instance_path==occurrence)&&(owner.empty()||c.owner_id==owner)&&(key.empty()||c.semantic_key==key);};
        for(int y=20;y<view->height()-20;y+=5)for(int x=20;x<view->width()-20;x+=5){
            const QPointF at(x,y);const auto candidates=view->selection_candidates_at(at);
            if(std::ranges::none_of(candidates,matches))continue;
            mouse(QEvent::MouseMove,at,Qt::NoButton);
            for(std::size_t i=0;i<candidates.size();++i){
                const auto offered=view->offered_candidate();
                if(offered&&matches(*offered)){
                    mouse(QEvent::MouseButtonPress,at,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,at,Qt::LeftButton);flush();return;
                }
                mouse(QEvent::MouseButtonPress,at,Qt::RightButton);mouse(QEvent::MouseButtonRelease,at,Qt::RightButton);
            }
        }
        throw std::runtime_error("Measurement reference kind not offered by common picker");
    };
    // Closing a Drawing property window must release the shared command owner
    // before returning to Part and invoking the View inspector.
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CIRCULAR_MEASUREMENT_ONLY")) {
        auto circular=document::PartDocument::create_default();auto feature=test::circular_feature(circular,5,12);circular.history={feature};
        const auto cache=kernel.evaluate_history(circular.kernel_operations());const auto file=directory/"measurement-circle-ui.prtz";circular.save(file,cache);
        check(window.open_document_path(QString::fromStdString(file.string())),"Cannot open circular measurement fixture");flush();view->fit_all();flush();
        const auto before=window.execute_console_command("documents").data;action->trigger();flush();
        const auto& edges=view->mesh().original_references.edges;
        const auto edge=std::ranges::find_if(edges,[](const auto& e){return e.measured_length&&std::abs(*e.measured_length-10*std::numbers::pi)<1e-7;});
        check(edge!=edges.end(),"Circular measurement fixture has no exact rim");
        select(viewer::CandidateKind::Edge,edge->reference.instance_path,edge->reference.owner_id,edge->reference.semantic_key);
        const auto label=dialog()->findChild<QLabel*>("measurementInfo1")->text();
        check(label.contains(QObject::tr("Poloměr: %1").arg("5mm"))&&label.contains(QObject::tr("Průměr: %1").arg("10mm"))&&label.contains(QObject::tr("Délka: %1").arg("31,416mm")),"Circular measurement omits its localized radius, diameter or length");
        if(qEnvironmentVariableIsSet("ZIMA_MEASUREMENT_CAPTURE"))window.grab().save(qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE"));
        dialog()->reject();flush();check(window.execute_console_command("documents").data==before,"Circular measurement inspection changed document revision");
        for(const auto* unit:{"mm","in"}) {
            auto sheet=test::sheet_bend_measurement_fixture();sheet.document_units["Length"]=unit;
            const auto sheet_cache=kernel.evaluate_history(sheet.kernel_operations());
            const auto sheet_file=directory/(std::string("sheet-radius-")+unit+".prtz");sheet.save(sheet_file,sheet_cache);
            check(window.open_document_path(QString::fromStdString(sheet_file.string())),"Cannot reopen sheet measurement fixture");
            flush();view->fit_all();flush();
            std::map<double,kernel::FaceReference> sides;
            for(const auto& face:view->mesh().original_references.triangle_references)
                if(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder)
                    sides.emplace(face.surface->radius,face);
            check(sides.size()==2&&std::abs(sides.begin()->first-4.)<1e-8&&std::abs(sides.rbegin()->first-7.)<1e-8,
                "Sheet GUI fixture lost inner/outer cylinder supports");
            const auto state=window.execute_console_command("documents").data;
            const auto calculations=kernel::body_calculation_count.load();
            for(const auto& [radius,face]:sides) {
                action->trigger();flush();check(dialog(),"Sheet measurement inspector did not open");
                select(viewer::CandidateKind::Face,face.instance_path,face.owner_id,face.semantic_key);
                const auto shown=dialog()->findChild<QLabel*>("measurementInfo1")->text();
                const auto number=[&](double value){return QString::fromStdString(kernel::dimension_number(value/document::length_unit_mm(unit),3))+unit;};
                check(shown.contains(QObject::tr("Poloměr: %1").arg(number(radius)))&&
                    shown.contains(QObject::tr("Průměr: %1").arg(number(2*radius))),
                    "Sheet face inspector omits localized radius/diameter or uses incorrect units");
                if(const auto capture=qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE");!capture.isEmpty()&&std::string(unit)=="mm")
                    check(window.grab().save(capture+QStringLiteral("-R%1.png").arg(radius)),"Cannot capture sheet measurement inspector");
                dialog()->reject();flush();
            }
            check(window.execute_console_command("documents").data==state&&kernel::body_calculation_count.load()==calculations,
                "Sheet measurement inspection changed revision or calculated geometry");
        }
        std::cout<<"Circular and sheet bend measurement: exact radius/diameter, inner/outer faces, mm/in, localization and unchanged revision passed\n";return 0;
    }
    {
        std::vector<kernel::FaceReference> planar_faces;
        for(const auto& face:view->mesh().original_references.
                triangle_references) {
            if(!face.surface||face.surface->kind!=
                    kernel::SurfaceGeometry::Kind::Plane)continue;
            if(std::ranges::find(planar_faces,face)!=planar_faces.end())
                continue;
            planar_faces.push_back(face);
        }
        const auto cosine=[](const auto& first,const auto& second) {
            const auto& a=first.surface->axis;
            const auto& b=second.surface->axis;
            const double aa=a.x*a.x+a.y*a.y+a.z*a.z;
            const double bb=b.x*b.x+b.y*b.y+b.z*b.z;
            return std::abs(a.x*b.x+a.y*b.y+a.z*b.z)/
                std::sqrt(aa*bb);
        };
        std::optional<std::array<std::size_t,2>> perpendicular,parallel;
        for(std::size_t i=0;i<planar_faces.size();++i)
            for(std::size_t j=i+1;j<planar_faces.size();++j) {
                const double value=cosine(planar_faces[i],planar_faces[j]);
                if(!perpendicular&&value<1e-8)perpendicular={{i,j}};
                if(!parallel&&value>1-1e-8)parallel={{i,j}};
            }
        check(perpendicular&&parallel,
            "Measurement fixture has no planar angle/distance pairs");
        const auto reference=[&](std::size_t index) {
            const auto& face=planar_faces[index];
            return kernel::MeasurementReference{
                kernel::MeasurementKind::Face,face.owner_id,
                face.semantic_key,face.instance_path};
        };
        action->trigger();flush();
        dialog()->select_reference(reference((*perpendicular)[0]));
        dialog()->select_reference(reference((*perpendicular)[1]));
        check(dialog()->angle()&&!dialog()->distance()&&
                std::abs(dialog()->angle()->value-90)<1e-8&&
                dialog()->findChild<QLabel*>("measurementDistance")->text().
                    contains(QObject::tr("Úhel ploch")),
            "Two nonparallel planar faces did not show their angle");
        dialog()->reject();flush();
        action->trigger();flush();
        dialog()->select_reference(reference((*parallel)[0]));
        dialog()->select_reference(reference((*parallel)[1]));
        check(!dialog()->angle()&&dialog()->distance(),
            "Two parallel planar faces did not retain shortest distance");
        dialog()->reject();flush();
    }
    auto drawing=drawing::DrawingDocument::create_default();
    drawing.sheets.front().views.push_back(drawing::DrawingDocument::create_view(part.document_id,path,bodies.back().mesh));
    const auto drawing_path=directory/"measurement-lifecycle.drwz";drawing.save(drawing_path);
    check(window.open_document_path(QString::fromStdString(drawing_path.string())),"Cannot open lifecycle Drawing");
    window.findChild<QAction*>("drawingDimensionAction")->trigger();flush();
    DrawingDimensionDialog* dimension_properties{};
    for(auto* child:window.findChildren<QDialog*>())
        if(auto* d=dynamic_cast<DrawingDimensionDialog*>(child);d&&d->isVisible())dimension_properties=d;
    check(dimension_properties,"Drawing dimension properties did not open");
    dimension_properties->reject();flush();
    check(window.open_document_path(QString::fromStdString(path.string())),"Cannot return to Part after Drawing properties");
    flush();
    const auto camera=view->camera_state();action->trigger();flush();
    check(dialog()&&dialog()->windowFlags().testFlag(Qt::SubWindow)&&dialog()->parentWidget()==&window,"Measurement is not an internal Properties window");
    const int empty_height=dialog()->height();
    check(!dialog()->findChild<QLabel*>("measurementInfo1")->isVisible()&&
        !dialog()->findChild<QLabel*>("measurementInfo2")->isVisible()&&
        !dialog()->findChild<QLabel*>("measurementDistance")->isVisible(),
        "Empty measurement reserves unused result rows");
    select(viewer::CandidateKind::Vertex);
    check(dialog()->height()>empty_height&&dialog()->findChild<QLabel*>("measurementInfo1")->isVisible(),
        "Measurement did not grow for point coordinates");
    check(dialog()->active_reference()==1&&dialog()->geometries()[0]&&dialog()->geometries()[0]->values.position,"First point did not produce coordinates and arm second field");
    auto* clear=dialog()->findChild<QTableWidget*>("measurementReference1")->cellWidget(0,0)->findChild<QPushButton*>();
    check(clear&&clear->isVisible(),"Measurement reference has no clear control");
    clear->click();flush();
    check(dialog()->height()==empty_height&&!dialog()->findChild<QLabel*>("measurementInfo1")->isVisible(),
        "Cleared measurement kept unused result height");
    select(viewer::CandidateKind::Vertex);
    click({20,20},Qt::MiddleButton);
    check(dialog()&&dialog()->active_reference()==-1&&!dialog()->inspected()[0],"Short MMB closed inspector or retained entry/highlight");
    mouse(QEvent::MouseButtonDblClick,{20,20},Qt::MiddleButton);flush();
    check(!dialog(),"Double MMB over View did not close inspector");
    check(view->camera_state()==camera,"Measurement close changed camera");
    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
    check(document::PartDocument::load(path).measurements.empty(),"Closing inspector implicitly saved measurement");
    action->trigger();flush();select(viewer::CandidateKind::Edge);
    check(dialog()->geometries()[0]&&dialog()->geometries()[0]->values.length,"Edge length unavailable");
    select(viewer::CandidateKind::Face);
    check(dialog()->geometries()[1]&&dialog()->geometries()[1]->values.area&&dialog()->distance(),"Second face has no area/distance");
    check(dialog()->findChild<QPushButton*>("saveMeasurement")->isEnabled(),"Valid measurement cannot be saved");
    check(dialog()->findChild<QLabel*>("measurementInfo2")->isVisible()&&
        dialog()->findChild<QLabel*>("measurementDistance")->isVisible(),"Measurement hides populated result rows");
    const int narrow_width=dialog()->width();
    dialog()->resize(narrow_width+160,dialog()->height());flush();
    dialog()->resize(narrow_width,dialog()->height());flush();
    check(window.rect().contains(dialog()->geometry()),"Measurement grew outside its parent");
    const auto* result_label=dialog()->findChild<QLabel*>("measurementDistance");
    check(result_label->height()>=result_label->heightForWidth(result_label->width()),
        "Resized measurement clips the wrapped result");
    const auto gui_value=commands::Json::parse(document::serialize_measurements({dialog()->current()})).at(0);
    const commands::Json evaluate_request={{"command","measurement.evaluate"},{"arguments",{{"references",gui_value.at("references")}}}};
    const auto from_console=window.execute_console_command(QString::fromStdString(evaluate_request.dump()));
    check(from_console.ok&&from_console.data.at("values")==gui_value.at("values")&&from_console.data.at("distance")==gui_value.at("distance"),
        "Read-only console measurement disagrees with the active GUI inspector");
    check(dialog()!=nullptr,"Measurement query closed the active inspector");

    auto* tree=window.findChild<QTreeWidget*>();tree->collapseAll();
    dialog()->findChild<QPushButton*>("saveMeasurement")->click();flush();check(!dialog(),"Save did not close inspector");
    check(tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole+3)=="document-measurement","Save did not reveal/select its Tree record");
    const auto check_before_cursor=[&] {
        auto* record=tree->currentItem();auto* parent=record->parent();check(parent!=nullptr,"Measurement has no owning tree branch");
        check(!parent->data(0,Qt::UserRole+3).toString().endsWith("insert-here"),"Measurement became a child of Insert Here");
        for(int i=0;i<parent->childCount();++i)if(parent->child(i)->data(0,Qt::UserRole+3).toString().endsWith("insert-here"))
            check(parent->indexOfChild(record)<i,"Saved measurement follows Insert Here");
    };
    check_before_cursor();
    for(auto* parent=tree->currentItem()->parent();parent;parent=parent->parent())check(parent->isExpanded(),"Saved measurement is hidden in a collapsed parent");
    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
    auto stored=document::PartDocument::load(path);
    check(stored.measurements.size()==1&&stored.measurements[0].references.size()==2,"Save did not persist two references");
    const auto saved_list=window.execute_console_command("measurement.list");
    const commands::Json get_request={{"command","measurement.get"},{"arguments",{{"object",stored.measurements[0].id}}}};
    const auto saved_get=window.execute_console_command(QString::fromStdString(get_request.dump()));
    check(saved_list.ok&&saved_list.data.at("total")==1&&saved_get.ok&&saved_get.data.at("values")==gui_value.at("values"),
        "Console cannot read a measurement saved by GUI");

    const auto execute=[&](const char* command,commands::Json args=commands::Json::object()) {
        const commands::Json request={{"command",command},{"arguments",std::move(args)}};
        const auto result=window.execute_console_command(QString::fromStdString(request.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.code+": "+result.message);return result;
    };
    const auto measurement_id=stored.measurements[0].id;
    check(execute("measurement.set",{{"object",measurement_id},{"name","CLI renamed"}}).data.at("changed")==true,"Console did not edit GUI measurement");
    QTreeWidgetItem* row{};
    for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole+3)=="document-measurement"){row=*i;break;}
    check(row,"Saved measurement not in tree");
    window.show_tree_item_properties(row);flush();
    check(dialog()&&dialog()->distance()&&dialog()->active_reference()==-1,"Saved measurement cannot reopen");
    check(dialog()->findChild<QLineEdit*>("measurementName")->text()=="CLI renamed","Properties did not display the CLI rename");
    dialog()->findChild<QLineEdit*>("measurementName")->setText("GUI renamed");
    dialog()->findChild<QPushButton*>("saveMeasurement")->click();flush();check(!dialog(),"Shared GUI measurement commit did not close");
    const auto renamed=execute("measurement.get",{{"object",measurement_id}}).data;
    check(renamed.at("name")=="GUI renamed"&&renamed.at("references")==gui_value.at("references"),"GUI mutation changed original identities");
    const auto reopen=[&] {
        row=nullptr;for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole+3)=="document-measurement"){row=*i;break;}
        check(row,"Measurement disappeared from tree");window.show_tree_item_properties(row);flush();check(dialog()!=nullptr,"Cannot reopen measurement properties");
    };
    reopen();dialog()->findChild<QPushButton*>("saveMeasurement")->click();flush();
    check(!dialog()&&execute("measurement.get",{{"object",measurement_id}}).data.at("revision")==renamed.at("revision"),"Unchanged GUI Save added history");
    execute("measurement.delete",{{"object",measurement_id}});execute("undo");reopen();
    // A broken reference remains editable through the same reference-entry control.
    const auto saved_ref=dialog()->current().references[0];
    dialog()->reject();flush();
    auto mesh=view->mesh();
    std::erase_if(mesh.edges,[&](const auto& e){return e.reference.owner_id==saved_ref.owner_id&&e.reference.semantic_key==saved_ref.semantic_key;});
    std::erase_if(mesh.original_references.edges,[&](const auto& e){return e.reference.owner_id==saved_ref.owner_id&&e.reference.semantic_key==saved_ref.semantic_key;});
    view->set_mesh(mesh,false);
    row=nullptr;for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole+3)=="document-measurement"){row=*i;break;}
    window.show_tree_item_properties(row);flush();
    check(dialog()&&!dialog()->geometries()[0]&&!dialog()->findChild<QPushButton*>("saveMeasurement")->isEnabled(),"Broken reference is silently accepted");
    dialog()->findChild<QTableWidget*>("measurementReference1")->cellClicked(0,1);select(viewer::CandidateKind::Vertex);
    check(dialog()->geometries()[0]&&dialog()->findChild<QPushButton*>("saveMeasurement")->isEnabled(),"Broken reference cannot be replaced");
    dialog()->reject();flush();
    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
    check(document::PartDocument::load(path).measurements[0].references[0]==saved_ref,"Cancel committed replacement");
    // The same dialog's mass/volume path is exercised by selecting a whole object.
    action->trigger();flush();select(viewer::CandidateKind::Container);
    check(dialog()->geometries()[0]&&dialog()->geometries()[0]->values.volume,"Whole object volume unavailable");
    check(std::abs(dialog()->geometries()[0]->values.volume->value-6000)<1e-8,"Object inspector has wrong volume");
    check(dialog()->geometries()[0]->values.mass&&std::abs(dialog()->geometries()[0]->values.mass->value-.0471)<1e-10,"Inspector did not use material density");
    if(qEnvironmentVariableIsSet("ZIMA_MEASUREMENT_CAPTURE"))window.grab().save(qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE"));
    dialog()->reject();flush();
    // Body measurement shares the inspector's explicit Save contract.
    auto* mass_action=window.findChild<QAction*>("massPropertiesAction");
    check(mass_action&&mass_action->isEnabled()&&!mass_action->icon().isNull(),"Body properties action missing");
    const auto mass_dialog=[&]()->MassPropertiesDialog* {
        for(auto* child:window.findChildren<QDialog*>())if(auto* d=dynamic_cast<MassPropertiesDialog*>(child);d&&d->isVisible())return d;
        return nullptr;
    };
    view->set_reference_visibility(viewer::ReferenceVisibility::Origins,true);
    mass_action->trigger();flush();check(mass_dialog(),"Body properties did not open");
    check(mass_action->text()==QObject::tr("Měření tělesa")&&mass_dialog()->windowTitle()==QObject::tr("Měření tělesa"),"Body measurement is confused with Body placement properties");
    check(mass_dialog()->parentWidget()==&window&&(mass_dialog()->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Body properties uses a native window");
    check(mass_dialog()->buttons()->standardButtons()==(QDialogButtonBox::Ok|QDialogButtonBox::Cancel),"Body properties has extra commit actions");
    mass_dialog()->resize(460,260);flush();
    const auto* mass_ok=mass_dialog()->buttons()->button(QDialogButtonBox::Ok);
    const auto ok_rect=QRect(mass_ok->mapTo(mass_dialog(),QPoint()),mass_ok->size());
    check(mass_ok->isVisible()&&mass_ok->isEnabled()&&mass_dialog()->rect().contains(ok_rect),"Body properties OK was clipped by results on a small window");
    auto* mass_save=mass_dialog()->findChild<QPushButton*>("saveBodyProperties");
    check(mass_save&&mass_save->isEnabled()&&mass_dialog()->rect().contains(QRect(mass_save->mapTo(mass_dialog(),QPoint()),mass_save->size())),"Explicit Save is missing or clipped");
    mass_dialog()->resize(460,430);flush();
    check(mass_dialog()->current().integrals&&std::abs(mass_dialog()->current().volume-6000)<1e-8,"Body properties shows wrong geometry");
    const auto draft_id=mass_dialog()->current().id;
    check(std::ranges::any_of(view->mesh().points,[&](const auto& p){
            return p.reference.owner_id==part.document_id+":origin"&&
                p.reference.semantic_key=="origin:point";
        }),"Body measurement preview removed the visible Part Origin");
    check(execute("body_properties.list").data.at("total")==0,"Opening body measurement inserted a record");
    for(QTreeWidgetItemIterator it(tree);*it;++it)check((*it)->data(0,Qt::UserRole).toString().toStdString()!=draft_id,"Preview appeared in Tree before Save");
    check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==draft_id+":origin","Initial centroid preview is not azure");
    mass_dialog()->reject();flush();check(execute("body_properties.list").data.at("total")==0,"Cancel created a mass feature");
    mass_action->trigger();flush();
    click(QPointF(25,25),Qt::MiddleButton);check(mass_dialog(),"Short MMB committed mass properties");
    mouse(QEvent::MouseButtonDblClick,QPointF(25,25),Qt::MiddleButton);mouse(QEvent::MouseButtonRelease,QPointF(25,25),Qt::MiddleButton);flush();
    check(!mass_dialog(),"Double MMB over View did not confirm mass properties");
    check(execute("body_properties.list").data.at("total")==0,"Double MMB implicitly saved a body measurement");
    mass_action->trigger();flush();mass_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(execute("body_properties.list").data.at("total")==0,"OK implicitly saved a body measurement");
    mass_action->trigger();flush();mass_dialog()->findChild<QPushButton*>("saveBodyProperties")->click();flush();
    const auto mass_id=execute("body_properties.list").data.at("items").at(0).at("object").get<std::string>();
    check(tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole+3)=="body-properties","Mass feature not selected in Tree");
    check_before_cursor();
    check(std::ranges::any_of(view->mesh().points,[&](const auto& p){return p.reference.owner_id==mass_id+":origin";}),"COG Origin missing from View");
    const auto centroid_before=execute("body_properties.get",{{"object",mass_id}}).data;
    const auto centroid_geometry=view->mesh();const auto* centroid_tree_row=tree->currentItem();
    for(const auto* unit:{"mm","cm","m","in","mm"}) {
        const auto* angular=std::string_view(unit)=="cm"||std::string_view(unit)=="in"?"rad":"deg";
        if(std::string_view(unit)=="cm") {
            window.findChild<QAction*>("fileSettingsAction")->trigger();flush();
            auto* settings=window.findChild<QDialog*>("fileSettingsDialog");check(settings,"Centroid unit test cannot open File Settings");
            settings->findChild<QComboBox*>("fileUnitLength")->setCurrentText(unit);
            settings->findChild<QComboBox*>("fileUnitAngle")->setCurrentText(angular);
            settings->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(!window.findChild<QDialog*>("fileSettingsDialog"),"File Settings did not accept centroid unit change");
        } else {
            const auto settings=execute("document.settings.set",{{"units",{{"Length",unit},{"Angle",angular}}},{"precision",{{"decimal_places",6}}}}).data;flush();
            check(!settings.at("calculated").get<bool>(),"Centroid tooltip unit change calculated geometry");
        }
        QTreeWidgetItem* row{};for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==mass_id&&(*it)->data(0,Qt::UserRole+3)=="body-properties"){row=*it;break;}
        check(row==centroid_tree_row&&row->childCount()>0,"Centroid unit change rebuilt or lost the saved Tree row");
        const auto c=centroid_before.at("integrals").at("centroid_mm").get<std::array<double,3>>();
        const double scale=document::length_unit_mm(unit);
        const auto number=[&](double v){return QString::fromStdString(kernel::dimension_number(v/scale,6));};
        kernel::ViewerDimension length_probe;length_probe.value=25.4;length_probe.unit_suffix="mm";
        kernel::ViewerDimension angle_probe;angle_probe.value=90;angle_probe.kind=kernel::ViewerDimensionKind::Angular;angle_probe.unit_suffix="°";
        const double angular_scale=std::string_view(angular)=="rad"?180./std::numbers::pi:1.;
        check(view->dimension_label_text(length_probe)==number(25.4)+unit&&
            view->dimension_label_text(angle_probe)==QString::fromStdString(kernel::dimension_number(90/angular_scale,6))+
                (std::string_view(angular)=="rad"?QStringLiteral("rad"):QString::fromUtf8("°")),
            "Metadata-only settings left stale View dimension units or precision");
        check(row->child(0)->toolTip(0)==QStringLiteral("X: %1; Y: %2; Z: %3 %4").arg(number(c[0]),number(c[1]),number(c[2]),unit),
            "Centroid Tree coordinates or unit disagree with document settings");
        check(execute("body_properties.get",{{"object",mass_id}}).data.at("integrals")==centroid_before.at("integrals")&&
            view->mesh().vertices==centroid_geometry.vertices&&view->mesh().triangles==centroid_geometry.triangles,
            "Centroid tooltip conversion changed stored properties or geometry");
        tree->setCurrentItem(row);
    }
    auto* centroid_item=tree->currentItem()->child(0);check(centroid_item&&centroid_item->text(0)==QObject::tr("Těžiště"),"Centroid Tree label is ambiguous");
    tree->setCurrentItem(centroid_item);flush();
    check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==mass_id+":origin","Selecting centroid in Tree does not highlight its own frame");
    click({25,25},Qt::LeftButton);check(!view->confirmed_candidate()&&tree->selectedItems().empty(),"Empty View click retained centroid selection");
    const auto before_centroid_inspection=execute("measurement.get",{{"object",measurement_id}}).data.at("revision");
    action->trigger();flush();check(dialog()!=nullptr,"Centroid measurement inspector unavailable");
    select(viewer::CandidateKind::Plane,{},mass_id+":origin");
    check(dialog()->geometries()[0]&&dialog()->geometries()[0]->plane,
        "Saved centroid plane became a missing measurement reference");
    check(dialog()->findChild<QPushButton*>("saveMeasurement")->isEnabled(),"Centroid measurement cannot be saved");
    dialog()->reject();flush();
    check(execute("measurement.get",{{"object",measurement_id}}).data.at("revision")==before_centroid_inspection,
        "Centroid inspection or Cancel created an Undo transaction");
    const auto mass_reopen=[&] {
        QTreeWidgetItem* item{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==mass_id){item=*i;break;}
        check(item,"Mass row missing");window.show_tree_item_properties(item);flush();check(mass_dialog(),"Mass edit window missing");
    };
    mass_reopen();mass_dialog()->findChild<QDoubleSpinBox*>("bodyPropertiesRotation2")->setValue(90);
    const auto axis=std::ranges::find_if(view->mesh().axes,[&](const auto& a){return a.reference.owner_id==mass_id+":origin"&&a.reference.semantic_key=="origin:axis:x";});
    check(axis!=view->mesh().axes.end()&&std::abs(axis->direction.y-1)<1e-8,"Origin rotation preview did not update");
    if(qEnvironmentVariableIsSet("ZIMA_MEASUREMENT_CAPTURE"))window.grab().save(qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE")+".mass.png");
    mass_dialog()->reject();flush();check(execute("body_properties.get",{{"object",mass_id}}).data["rotation_degrees"][2]==0,"Cancel changed Origin axes");
    zima::test::gui_rectangular_profile(window,100,200,300);flush();
    const auto full_vertices=view->mesh().vertices;
    mass_reopen();double extent{};for(const auto& p:view->mesh().vertices)extent=std::max(extent,std::abs(p.z));
    check(mass_dialog()->current().integrals&&std::abs(mass_dialog()->current().volume-6000)<1e-8,"Downstream edit broke mass history anchor");
    check(extent<31,"Mass properties displayed downstream geometry");
    mass_dialog()->reject();flush();check(view->mesh().vertices==full_vertices,"Cancel did not restore full history display");
    execute("undo");flush();
    // Active Body rows and the insertion marker deliberately carry the same
    // Body ID. Information records must resolve the real owning Body row.
    const auto before_analysis_revision=execute("measurement.get",{{"object",measurement_id}}).data.at("revision");
    const auto active_body=execute("body.create",{{"name","Analysis owner"}}).data.at("body").get<std::string>();
    const auto analysis_box=zima::test::gui_rectangular_profile(window,10,8,6).data.at("container").get<std::string>();
    const auto in_body=execute("body_properties.create").data.at("object").get<std::string>();
    const auto first_mass=execute("body_properties.get",{{"object",in_body}}).data;
    // The first Body adopts the existing 10 x 20 x 30 solid; the small box
    // lies wholly inside it, so the measured volume remains 6000 mm3.
    check(std::abs(first_mass.at("volume_mm3").get<double>()-6000)<1e-8,"Active Body measurement ignored its existing solid");
    const auto body_measurement=execute("measurement.create",{{"references",commands::Json::array({{{"kind","object"},{"owner",analysis_box},{"key",""},{"instance_path",""}}})}}).data.at("object").get<std::string>();
    const auto analysis_row=[&](const std::string& id){
        QTreeWidgetItem* found{};for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){found=*it;break;}
        check(found&&found->parent(),"Information feature disappeared from Tree");
        check(found->parent()->data(0,Qt::UserRole+3)=="part-body"&&found->parent()->data(0,Qt::UserRole).toString().toStdString()==active_body,"Information feature is not a direct child of its Body");
        tree->setCurrentItem(found);check_before_cursor();return found;
    };
    analysis_row(in_body);analysis_row(body_measurement);
    const auto later_box=zima::test::gui_rectangular_profile(window,100,80,60).data.at("container").get<std::string>();
    for(const auto& id:{in_body,body_measurement}) {
        auto* row=analysis_row(id);auto* parent=row->parent();int later=-1;
        for(int i=0;i<parent->childCount();++i)if(parent->child(i)->data(0,Qt::UserRole).toString().toStdString()==later_box)later=i;
        check(later>parent->indexOfChild(row),"Later feature moved an earlier measurement below itself");
    }
    const auto later_mass=execute("body_properties.get",{{"object",in_body}}).data;
    check(std::abs(later_mass.at("volume_mm3").get<double>()-6000)<1e-8,"Later feature changed historical volume");
    for(bool expected:{false,true}) {
        auto* item=analysis_row(in_body);tree->scrollToItem(item);flush();bool invoked=false;
        QTimer::singleShot(0,&window,[&]{
            auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!menu)return;
            for(auto* action:menu->actions())if(action->objectName()=="bodyPropertiesVisibilityAction") {
                invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;
            }
            menu->close();
        });
        QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(item).center()));flush();
        check(invoked,"Body properties visibility context action missing");
        check(execute("body_properties.get",{{"object",in_body}}).data.at("visible")==expected,"Context menu did not save Origin visibility");
        check((analysis_row(in_body)->foreground(0).color()==QColor(125,125,125))==!expected&&
            (analysis_row(in_body)->child(0)->foreground(0).color()==QColor(125,125,125))==!expected,
            "Centroid visibility does not shade both the saved record and its Origin");
        check(std::ranges::any_of(view->mesh().points,[&](const auto& p){return p.reference.owner_id==in_body+":origin";})==expected,"Origin picker/display ignored visibility");
    }
    for(bool visible:{false,true}) {
        execute("body.set",{{"body",active_body},{"visible",visible}});flush();
        check((analysis_row(in_body)->foreground(0).color()==QColor(125,125,125))==!visible&&
            (analysis_row(in_body)->child(0)->foreground(0).color()==QColor(125,125,125))==!visible,
            "Centroid rows do not inherit hidden Body names");
        auto* measurement=analysis_row(body_measurement);
        if(!measurement->data(0,missing_reference_role).toBool())
            check((measurement->foreground(0).color()==QColor(125,125,125))==!visible,"Measurement name does not inherit hidden Body state");
        else check(measurement->foreground(0).color()==QColor("#d85858"),"Body visibility erased a reference error");
        check(execute("body_properties.get",{{"object",in_body}}).data.at("visible").get<bool>(),
            "Body visibility changed the centroid's independent display choice");
    }
    // Restore the original source before the existing Assembly inspector test.
    // Each profile fixture now uses six public editing commands; two profiles
    // plus the analysis records require more than the old ten-Undo limit.
    auto restored_revision=execute("measurement.get",{{"object",measurement_id}}).data.at("revision").get<std::uint64_t>();
    while(restored_revision>before_analysis_revision.get<std::uint64_t>()) {
        execute("undo");
        const auto previous=execute("measurement.get",{{"object",measurement_id}}).data.at("revision").get<std::uint64_t>();
        check(previous<restored_revision,"Analysis Undo made no progress");restored_revision=previous;
    }
    check(execute("measurement.get",{{"object",measurement_id}}).data.at("revision")==before_analysis_revision,"Analysis history could not be undone");flush();
    auto second_part=document::PartDocument::create_default();
    auto second_box=test::rectangular_feature(second_part,{20,20,30});second_part.history={second_box};
    second_part.document_units["Length"]="in";second_part.document_units["Mass"]="lb";
    second_part.physical_parameters["MASS_DENSITY"]="2700";second_part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    const auto second_bodies=kernel.evaluate_history(second_part.kernel_operations());
    const auto second_path=directory/"measurement-second.prtz";second_part.save(second_path,second_bodies);
    auto assembly=assembly::AssemblyDocument::create_default();
    auto first=assembly::AssemblyDocument::create_part_occurrence("Steel",part.document_id,path,bodies.back());
    first.grounded=true;first.density_kg_mm3=7.85e-6;first.mass_volume_mm3=6000;
    auto second=assembly::AssemblyDocument::create_part_occurrence("Aluminium",second_part.document_id,second_path,second_bodies.back());
    second.grounded=true;second.placement.x=40;second.density_kg_mm3=2.7e-6;second.mass_volume_mm3=12000;
    assembly.components={first,second};
    const auto assembly_path=directory/"measurement-ui.asmz";assembly.save(assembly_path);
    check(window.open_document_path(QString::fromStdString(assembly_path.string())),"Cannot open two-body Assembly");
    flush();
    check(mass_action->isVisible()&&mass_action->isEnabled(),"Missing Assembly body measurement command");
    const auto before_mass=execute("documents").data;
    const auto calls=kernel::body_calculation_count.load();
    for(bool accept:{false,true}) {
        mass_action->trigger();flush();
        auto* inspector=mass_dialog();
        check(inspector&&inspector->assembly_measurement()&&!inspector->findChild<QPushButton*>("saveBodyProperties"),
              "Assembly inspection must not create Part history");
        const auto& measured=*inspector->assembly_measurement();
        check(measured.complete&&measured.count==2&&std::abs(measured.volume-18000)<1e-6&&
              measured.mass_kg&&std::abs(*measured.mass_kg-.0795)<1e-10,"Assembly mixed-density totals");
        check(measured.mass_center&&std::abs(measured.mass_center->x-40*.0324/.0795)<1e-7&&measured.inertia_kg_mm2,
              "Mixed-density centroid or inertia missing");
        auto* text=inspector->findChild<QLabel*>("bodyPropertiesResults");
        check(text&&text->text().contains("Ixx")&&text->text().contains(QObject::tr("Measured occurrences: %1").arg(2)),
              "Assembly measurement UI did not show translated totals");
        inspector->buttons()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
        check(!mass_dialog()&&kernel::body_calculation_count.load()==calls&&execute("documents").data==before_mass,
              "Assembly measurement recalculated or mutated the document");
    }
    flush();action->trigger();flush();
    select(viewer::CandidateKind::Occurrence,assembly::InstancePath{{first.occurrence_id}}.encoded());
    select(viewer::CandidateKind::Occurrence,assembly::InstancePath{{second.occurrence_id}}.encoded());
    check(dialog()&&dialog()->geometries()[0]&&dialog()->geometries()[1]&&dialog()->distance(),"Two-body results unavailable");
    const auto& info=dialog()->geometries();
    check(info[0]->values.volume&&info[1]->values.volume&&std::abs(info[0]->values.volume->value-6000)<1e-8&&
          std::abs(info[1]->values.volume->value-12000)<1e-8,"Second body reused first body volume");
    check(info[0]->values.mass&&info[1]->values.mass&&std::abs(info[0]->values.mass->value-.0471)<1e-10&&
          std::abs(info[1]->values.mass->value-.0324)<1e-10,"Second body reused first body material");
    for(int i=1;i<=2;++i){
        const auto text=dialog()->findChild<QLabel*>(QString("measurementInfo%1").arg(i))->text();
        check(text.contains(QObject::tr("Objem: %1").section("%1",0,0))&&text.contains(QObject::tr("Hmotnost: %1").section("%1",0,0))&&text.contains(','),"Entity summary omitted volume, mass or decimal comma");
    }
    check(std::abs(dialog()->distance()->distance.value-25)<1e-8,"Two-body gap differs from analytic 25mm");
    if(qEnvironmentVariableIsSet("ZIMA_MEASUREMENT_CAPTURE"))window.grab().save(qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE")+".assembly.png");
    tree->collapseAll();dialog()->findChild<QPushButton*>("saveMeasurement")->click();flush();
    check(tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole+3)=="document-measurement","Assembly Save did not reveal record");
    check_before_cursor();
    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
    check(assembly::AssemblyDocument::load(assembly_path).measurements.size()==1,"Assembly lost saved measurement");
    const auto assembly_measurement=assembly::AssemblyDocument::load(assembly_path).measurements.front().id;
    const auto saved_assembly_measurement=execute("measurement.get",{{"object",assembly_measurement}}).data;
    const auto native_scene=view->mesh();
    const std::array<std::pair<const char*,const char*>,4> measurement_units{{{"mm","kg"},{"cm","g"},{"m","t"},{"in","lb"}}};
    for(const auto& [length_unit,mass_unit]:measurement_units) {
        execute("document.settings.set",{{"units",{{"Length",length_unit},{"Mass",mass_unit}}},{"precision",{{"decimal_places",6}}}});flush();
        const auto before=execute("measurement.get",{{"object",assembly_measurement}}).data;
        reopen();
        const double length=document::length_unit_mm(length_unit),mass=document::mass_unit_kg(mass_unit);
        const auto formatted=[](double value){return QString::fromStdString(kernel::dimension_number(value,6));};
        for(int i=0;i<2;++i) {
            const double volume=i?12000.:6000.,weight=i?.0324:.0471,area=i?3200.:2200.;
            const auto text=dialog()->findChild<QLabel*>(QString("measurementInfo%1").arg(i+1))->text();
            check(text.contains(QObject::tr("Objem: %1").arg(formatted(volume/(length*length*length))+length_unit+QStringLiteral("³"))),"Reopened measurement volume has wrong display units");
            check(text.contains(QObject::tr("Obsah: %1").arg(formatted(area/(length*length))+length_unit+QStringLiteral("²"))),"Reopened measurement area has wrong display units");
            check(text.contains(QObject::tr("Hmotnost: %1").arg(formatted(weight/mass)+mass_unit)),"Reopened measurement mass has wrong display units");
        }
        check(dialog()->distance_text()==(dialog()->distance()->distance.approximate?QStringLiteral("≈ "):QString{})+formatted(25/length)+length_unit,"Reopened measurement gap has wrong display units");
        check(dialog()->findChild<QLabel*>("measurementDistance")->text().contains(
            QObject::tr("ΔX: %1   ΔY: %2   ΔZ: %3").arg(formatted(25/length)+length_unit,
                formatted(0)+length_unit,formatted(0)+length_unit)),"Reopened assembly components use wrong axes or units");
        check(dialog()->current().distance->distance.value==25,"Measurement display conversion changed canonical stored distance");
        dialog()->findChild<QPushButton*>("saveMeasurement")->click();flush();
        const auto after=execute("measurement.get",{{"object",assembly_measurement}}).data;
        check(after.at("revision")==before.at("revision")&&after.at("values")==saved_assembly_measurement.at("values")&&after.at("distance")==saved_assembly_measurement.at("distance"),"Unchanged converted measurement Save changed history or native values");
        check(view->mesh().vertices==native_scene.vertices&&view->mesh().triangles==native_scene.triangles,"Measurement unit change moved source geometry");
    }
    execute("component.activate",{{"instance_path",assembly::InstancePath{{first.occurrence_id}}.encoded()}});flush();
    action->trigger();flush();check(dialog()!=nullptr,"Read-only measurement inspector unavailable during activation");
    select(viewer::CandidateKind::Vertex);
    check(dialog()->geometries()[0]&&!dialog()->findChild<QPushButton*>("saveMeasurement")->isEnabled(),
        "Inactive displayed Assembly allowed a measurement write through the active Part");
    dialog()->reject();flush();execute("component.deactivate");
    if(qEnvironmentVariableIsSet("ZIMA_BODY_MEASUREMENT_SOURCE")) {
        const auto source=std::filesystem::path(qEnvironmentVariable("ZIMA_BODY_MEASUREMENT_SOURCE").toStdWString());
        std::vector<kernel::BodyResult> cached;const auto source_doc=document::PartDocument::load(source,&cached);
        const auto probe_path=directory/"centroid-source.prtz";source_doc.save(probe_path,cached);
        check(window.open_document_path(QString::fromStdString(probe_path.string())),"Cannot open centroid source copy");flush();
        const auto before=execute("body_properties.list").data.at("total").get<int>();
        const auto body_before=execute("body.list").data;
        view->set_reference_visibility(viewer::ReferenceVisibility::Origins,false);
        mass_action->trigger();flush();check(mass_dialog(),"Source body measurement did not open");
        const auto draft=mass_dialog()->current();check(draft.integrals&&draft.error.empty(),"Source centroid unavailable");
        const auto c=draft.integrals->centroid;
        check(std::abs(c.x)>1&&std::abs(c.y)>1&&std::abs(c.z)>1,"Source centroid must distinguish the Body origin");
        const auto point=std::ranges::find_if(view->mesh().points,[&](const auto& p){return p.reference.owner_id==draft.id+":origin";});
        check(point!=view->mesh().points.end()&&point->position==c&&point->label==QObject::tr("Těžiště").toStdString(),"Source preview reused Body origin or label");
        check(execute("body_properties.list").data.at("total")==before,"Source preview was persisted before Save");
        click({25,25},Qt::LeftButton);
        check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==draft.id+":origin","Preview lost azure color on empty View click");
        if(qEnvironmentVariableIsSet("ZIMA_MEASUREMENT_CAPTURE"))window.grab().save(qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE")+".source.png");
        mass_dialog()->findChild<QPushButton*>("saveBodyProperties")->click();flush();
        check(execute("body_properties.list").data.at("total")==before+1,"Save did not insert exactly one source measurement");
        const auto body_after=execute("body.list").data;
        check(body_before.at("items")[0].at("placement")==body_after.at("items")[0].at("placement")&&body_before.at("items")[0].at("origin")==body_after.at("items")[0].at("origin"),"Measurement changed Body placement or identity");
        auto* saved_origin=tree->currentItem()->child(0);tree->setCurrentItem(saved_origin);flush();
        check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==draft.id+":origin","Source centroid Tree selection is wrong");
        if(qEnvironmentVariableIsSet("ZIMA_MEASUREMENT_CAPTURE"))window.grab().save(qEnvironmentVariable("ZIMA_MEASUREMENT_CAPTURE")+".source-tree.png");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::PartDocument::load(probe_path).body_properties.size()==static_cast<std::size_t>(before+1),"Explicitly saved source measurement did not persist");
        check(document::PartDocument::load(source).body_properties==source_doc.body_properties,"User source was modified");
    }
    {
        auto driver=document::PartDocument::create_default();
        auto base=test::rectangular_feature(driver,{10,8,6});base.placement.x=12;base.placement.y=7;base.placement.z=4;driver.history={base};
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Centroid placement");graph.insert({document::PartHistoryKind::Feature,base.id});driver.set_body_history(graph);
        driver.resolve_constructions();const auto cached=kernel.evaluate_history(driver.kernel_operations());
        document::BodyProperties record;record.id="gui-centroid-driver";record.name="Centroid driver";record.body_id=body;record.after_object_id=base.id;
        driver.body_properties={document::evaluate_body_properties(driver,cached,record)};
        const auto driver_path=directory/"centroid-placement-ui.prtz";driver.save(driver_path,cached);
        check(window.open_document_path(QString::fromStdString(driver_path.string())),"Cannot open centroid placement fixture");flush();
        const auto point_dialog=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
        auto* point_action=window.findChild<QAction*>("featureShortcut0Action");check(point_action&&point_action->isEnabled(),"Centroid fixture has no Point command");
        point_action->trigger();flush();check(point_dialog(),"Point dialog unavailable");
        point_dialog()->findChild<QTableWidget*>("primitiveReferenceTable")->cellClicked(0,1);flush();view->fit_all();flush();
        select(viewer::CandidateKind::Vertex,{},record.id+":origin");
        check(point_dialog()->pending_value().placement.references.front().owner_id==record.id+":origin","Common picker rejected centroid point");
        point_dialog()->reject();flush();
        point_action->trigger();flush();check(point_dialog(),"Point creation could not restart after Cancel");
        point_dialog()->findChild<QTableWidget*>("primitiveReferenceTable")->cellClicked(0,1);flush();
        QTreeWidgetItem* origin{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole+3)=="body-properties-origin"&&(*i)->data(0,Qt::UserRole).toString().toStdString()==record.id+":origin"){origin=*i;break;}
        check(origin&&origin->childCount()==7,"Centroid tree lacks shared Origin references");tree->setCurrentItem(origin);flush();
        const auto pending=point_dialog()->pending_value();check(point_dialog()->first_empty_position_index()==3,"Whole centroid Origin did not fill position references");
        for(const auto& ref:pending.placement.references)check(ref.owner_id==record.id+":origin","Centroid Origin reference owner changed");
        point_dialog()->set_reference_inspected(0,true);flush();
        point_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!point_dialog(),"Centroid Point OK failed");
        const auto reopen=[&] {
            QTreeWidgetItem* item{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==pending.id){item=*i;break;}
            check(item,"Centroid-driven Point missing from Tree");window.show_tree_item_properties(item);flush();check(point_dialog(),"Centroid Point could not reopen");
        };
        reopen();check(point_dialog()->pending_value().placement.references==pending.placement.references,"Centroid references changed on reopening");
        check(point_dialog()->set_reference(0,{{},body+":origin","origin:point"},"Body"),"Centroid replacement preview rejected");flush();point_dialog()->reject();flush();
        reopen();check(point_dialog()->pending_value().placement.references==pending.placement.references,"Cancel committed centroid replacement");point_dialog()->reject();flush();
        execute("save");execute("undo");execute("redo");flush();reopen();
        check(point_dialog()->pending_value().placement.references==pending.placement.references,"Undo/Redo lost centroid references");point_dialog()->reject();flush();
    }
    for(bool following_cut:{false,true}) {
        auto retained=test::failed_history_measurement(following_cut);
        const auto calculated=workspace::calculate_part_with_resolved_references(kernel,retained);
        check(calculated.back().calculation_errors.size()==1,"Retained GUI fixture did not fail exactly one feature");
        const auto file=directory/(following_cut?"retained-after-cut.prtz":"retained-before-cut.prtz");
        retained.save(file,calculated);
        check(window.open_document_path(QString::fromStdString(file.string())),"Cannot open retained measurement fixture");flush();
        const auto before=execute("documents").data;
        for(bool accept:{false,true}) {
            mass_action->trigger();flush();auto* opened=mass_dialog();check(opened,"Retained Body inspector did not open");
            const auto row=opened->current();
            check(!row.error.empty()&&row.integrals&&std::abs(row.volume-(following_cut?384:480))<1e-7,
                "Retained inspector omitted the warning or measured the wrong boundary");
            const auto text=opened->findChild<QLabel*>("bodyPropertiesResults")->text();
            check(text.contains(QObject::tr(row.error.c_str()))&&text.contains("Ixx"),
                "Retained inspector did not show its warning alongside measured values");
            check(std::ranges::any_of(view->mesh().points,[&](const auto& point){return point.reference.owner_id==row.id+":origin";}),
                "Retained inspector has no read-only centroid preview");
            if(accept)opened->buttons()->button(QDialogButtonBox::Ok)->click();else opened->reject();flush();
            const auto after=execute("documents").data;
            if(after!=before)std::cerr<<"Retained inspection document changes: "<<commands::Json::diff(before,after).dump()<<'\n';
            check(after==before&&execute("body_properties.list").data.at("total")==0,
                "Retained inspection OK/Cancel changed the document");
        }
        mass_action->trigger();flush();const auto row=mass_dialog()->current();
        mass_dialog()->findChild<QPushButton*>("saveBodyProperties")->click();flush();
        check(!mass_dialog()&&execute("body_properties.list").data.at("total")==1,"Retained measurement Save failed");
        execute("save");const auto stored=document::PartDocument::load(file);
        check(stored.body_properties.size()==1&&stored.body_properties.front()==row,"Retained GUI measurement did not persist");
        check(document::body_properties_reference_geometry(stored).points.empty(),"Retained GUI measurement became a valid material reference");
        execute("undo");check(execute("body_properties.list").data.at("total")==0,"Retained measurement GUI Undo failed");
        execute("redo");check(execute("body_properties.list").data.at("total")==1,"Retained measurement GUI Redo failed");
    }
    // Distinct rotated occurrences. The displayed Assembly owns the axes.
    auto lights=assembly::AssemblyDocument::create_default();
    first.placement={449,-970,-480};first.placement.rotation_y=90;
    second.placement={470.5,500,480};second.placement.rotation_z=-90;
    lights.components={first,second};
    const auto lights_file=directory/"measurement-lights.asmz";lights.save(lights_file);
    check(window.open_document_path(QString::fromStdString(lights_file.string())),"Cannot open point offset fixture");flush();
    const auto origin=[](const auto& item) {
        return kernel::MeasurementReference{kernel::MeasurementKind::Point,item.source_document_id+":origin",
            "origin:point",assembly::InstancePath{{item.occurrence_id}}.encoded()};
    };
    for(int sign:{1,-1}) {
        action->trigger();flush();check(dialog(),"Cannot inspect Assembly point offsets");
        dialog()->select_reference(origin(sign==1?first:second));
        dialog()->select_reference(origin(sign==1?second:first));flush();
        const auto value=[&](double x){return QString::fromStdString(kernel::dimension_number(sign*x,3))+"mm";};
        auto* label=dialog()->findChild<QLabel*>("measurementDistance");
        check(dialog()->distance()&&std::abs(dialog()->distance()->distance.value-std::hypot(21.5,1470.,960.))<1e-8&&
            label->text().contains(QObject::tr("ΔX: %1   ΔY: %2   ΔZ: %3").arg(value(21.5),value(1470),value(960))),
            "Signed point offsets do not follow the Assembly origin axes");
        dialog()->reject();flush();
    }
    {
        auto source=document::PartDocument::create_default();
        auto block=test::rectangular_feature(source,{10,8,6});
        source.history={block};
        document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Occurrence body");
        graph.insert({document::PartHistoryKind::Feature,block.id});source.set_body_history(graph);
        source.resolve_constructions();
        const auto cache=kernel.evaluate_history(source.kernel_operations());
        const auto file=directory/"occurrence-mass.prtz";source.save(file,cache);
        auto root=assembly::AssemblyDocument::create_default();
        for(int i=0;i<2;++i){
            auto instance=assembly::AssemblyDocument::create_part_occurrence("Test "+std::to_string(i),source.document_id,file,cache.back());
            instance.grounded=true;
            if(i)instance.placement={80,50,10,0,0,90};
            root.components.push_back(std::move(instance));
        }
        const auto assembly_file=directory/"occurrence-mass.asmz";root.save(assembly_file);
        const auto active=assembly::InstancePath{{root.components[1].occurrence_id}}.encoded();
        const auto passive=assembly::InstancePath{{root.components[0].occurrence_id}}.encoded();
        const auto find_action=[&](const char* name){
            auto* command=window.findChild<QAction*>(name);
            check(command,"Missing Body-level action");return command;
        };
        for(bool nested:{false,true}){
            check(window.open_document_path(QString::fromStdString((nested?assembly_file:file).string())),"Cannot open Body scope fixture");
            if(nested)execute("component.activate",{{"instance_path",active}});
            execute("body.activate",{{"body",body}});flush();
            const auto context=nested?active:std::string{};
            const auto check_scene=[&]{
                if(!nested)return;
                for(const auto& path:{active,passive})check(std::ranges::any_of(view->mesh().triangle_references,
                    [&](const auto& face){return face.instance_path==path;}),"Body inspector lost Assembly context");
            };
            const auto before=execute("body.list").data;
            const auto count=kernel::body_calculation_count.load();
            check(mass_action->isEnabled()&&find_action("featureShortcut3Action")->isEnabled(),"Missing active Body commands");
            mass_action->trigger();flush();
            check(mass_dialog()&&!mass_dialog()->assembly_measurement(),"Expected active Part measurement");
            const auto draft=mass_dialog()->current();
            check(draft.body_id==body&&draft.centroid()&&std::abs(draft.volume-480)<1.e-7,"Wrong Body input");
            const auto c=*draft.centroid();
            const auto expected=nested?kernel::Vec3{80-c.y,50+c.x,10+c.z}:c;
            const auto check_origin=[&](const auto& id){
                const auto point=std::ranges::find_if(view->mesh().points,[&](const auto& p){return p.reference.owner_id==id+":origin";});
                check(point!=view->mesh().points.end(),id==draft.id?"Missing preview centroid":"Missing saved centroid");
                check(point->reference.instance_path==context&&
                    std::hypot(point->position.x-expected.x,point->position.y-expected.y,point->position.z-expected.z)<1.e-7,
                    "Centroid shown on the wrong occurrence");
                check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==id+":origin"&&
                    view->confirmed_candidate()->instance_path==context,"Wrong centroid selection");
            };
            check_scene();check_origin(draft.id);
            mass_dialog()->reject();flush();
            check(execute("body.list").data==before&&execute("body_properties.list").data.at("total")==0,"Cancel changed Body");
            mass_action->trigger();flush();
            const auto saved=mass_dialog()->current().id;
            mass_dialog()->findChild<QPushButton*>("saveBodyProperties")->click();flush();
            check(!mass_dialog()&&execute("body_properties.list").data.at("total")==1,"Active Part Save failed");
            auto* item=tree->currentItem();
            check(item&&item->parent()&&item->data(0,Qt::UserRole+3)=="body-properties"&&
                item->data(0,Qt::UserRole+1).toString().toStdString()==context&&
                item->parent()->data(0,Qt::UserRole).toString().toStdString()==body,"Wrong saved Body row");
            tree->setCurrentItem(item->child(0));flush();check_origin(saved);check_scene();
            window.show_tree_item_properties(item);flush();
            check(mass_dialog()&&mass_dialog()->current().id==saved,"Cannot inspect saved Body row");
            mass_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(kernel::body_calculation_count.load()==count,"Inspection recalculated material");
            execute("undo");flush();check(execute("body_properties.list").data.at("total")==0,"Measurement Undo failed");
            execute("redo");flush();check(execute("body_properties.list").data.at("total")==1,"Measurement Redo failed");
            execute("undo");execute("body.activate");flush();
            for(auto name:{"createBodyAction","bodyCopyAction","bodyScaleAction","mirrorAction","patternAction"})
                check(find_action(name)->isEnabled(),"Body-list action disabled");
            check(!find_action("bodyBooleanAction")->isEnabled()&&!find_action("featureShortcut3Action")->isEnabled(),
                "Wrong commands after Body deactivation");
            mass_action->trigger();flush();
            check(mass_dialog()&&mass_dialog()->current().body_id.empty()&&std::abs(mass_dialog()->current().volume-480)<1.e-7,
                "Deactivated Body should measure whole Part");
            check_scene();mass_dialog()->reject();flush();
            find_action("createBodyAction")->trigger();flush();
            QDialog* creation{};
            for(auto* child:window.findChildren<QDialog*>())if(child->isVisible()&&child->findChild<QLineEdit*>("bodyName"))creation=child;
            check(creation,"New Body unavailable after deactivation");check_scene();
            creation->reject();flush();
            check(execute("body.list").data.at("items").size()==1,"Cancelled Body creation persisted");
            execute("body.activate",{{"body",body}});flush();
            check(find_action("featureShortcut3Action")->isEnabled(),"Body reactivation did not restore commands");
            if(nested)execute("component.deactivate");
        }
    }
    std::cout<<"Measurement inspector picking, explicit Save, centroid preview, MMB, persistence, retained failed-history geometry and repair passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
}
