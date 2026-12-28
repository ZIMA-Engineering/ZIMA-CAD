#include "primitive_properties_dialog.hpp"
#include "construction_properties_dialog.hpp"
#include "sweep2d_dialog.hpp"
#include "helical_sweep_dialog.hpp"
#include "sweep_point_order_dialog.hpp"
#include "numeric_expression_edit.hpp"
#include "sketch_dimension_properties_dialog.hpp"
#include "sketch_properties_dialog.hpp"
#include "sketch_bspline_properties_dialog.hpp"
#include "sketch_text_properties_dialog.hpp"
#include "sketch_offset_dialog.hpp"
#include "derived_copy_dialog.hpp"
#include "body_scale_dialog.hpp"
#include "component_properties_dialog.hpp"
#include "sheet_transition_dialog.hpp"
#include "sheet_from_body_dialog.hpp"
#include "shaft_thread_dialog.hpp"
#include "mass_properties_dialog.hpp"
#include "document_tools_dialogs.hpp"
#include "dimension_properties_fields.hpp"
#include "symbol_attachment_dialog.hpp"
#include <QTableWidget>
#include <zima/document/physical_properties.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QKeyEvent>
#include <QPushButton>
#include <cmath>
#include <iostream>
#include <filesystem>
#include <numbers>
#include <stdexcept>
#include <source_location>

namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void near(double actual,double expected,std::source_location where=std::source_location::current()) {
    if(std::abs(actual-expected)>=1e-10*std::max(1.,std::abs(expected)))
        throw std::runtime_error("Feature input changed canonical units at line "+std::to_string(where.line())+": "+std::to_string(actual)+" vs "+std::to_string(expected));
}
void enter(QDoubleSpinBox* field,const QString& text) {
    check(field,"Feature numeric field is missing");
    field->findChild<QLineEdit*>()->setText(text);field->interpretText();
}
void feature_side_expression_inputs(QApplication& application,QWidget& parent,double scale) {
    using namespace zima;
    for(bool rotation:{false,true})for(std::size_t side:{0u,1u}) {
        auto initial=document::PartDocument::create_feature_container("expression-profile");
        for(auto& row:initial.feature.sides)row.operation=rotation?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
        initial.feature.sides[0].angle_degrees=65;initial.feature.sides[1].angle_degrees=25;
        int commits{};document::HistoryContainer stored;
        auto* dialog=new app::PrimitivePropertiesDialog(initial,true,false,[&](auto value){stored=value;++commits;},&parent);
        dialog->setLocale(QLocale::c());dialog->show();application.processEvents();
        auto* field=dialog->findChild<QDoubleSpinBox*>(QString("featureSideValue%1").arg(side));
        check(field&&field->property("zimaExpressionInput").toBool(),"Feature extent does not use shared expression input");
        const auto verify=[&](double magnitude,bool reversed) {
            const auto p=dialog->pending_value().feature;
            near(rotation?p.sides[side].angle_degrees:p.sides[side].length,magnitude);
            check(p.reversed_sides==reversed&&p.sides[1-side]==initial.feature.sides[1-side],"Expression changed direction twice or modified the other panel");
        };
        enter(field,rotation?"70-100deg":"70-100");verify(rotation?30:30*scale,true);
        enter(field,field->text());enter(field,field->text());verify(rotation?30:30*scale,true);
        enter(field,rotation?"(20+10)deg":"(20+10)");verify(rotation?30:30*scale,true);
        enter(field,rotation?"0,7-1rad":"(1/2-1)mm");verify(rotation?.3*180/std::numbers::pi:.5,false);
        auto* text=field->findChild<QLineEdit*>();text->setText("1/0");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(commits==0&&dialog->isVisible()&&field->cleanText()=="1/0","Invalid expression committed or was silently replaced");
        verify(rotation?.3*180/std::numbers::pi:.5,false);
        // OK must also parse valid pending text when no focus-out occurred.
        text->setText(rotation?"(2-5)deg":"(70-100)mm");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(commits==1&&stored.feature.reversed_sides,"Pending negative expression did not reverse on OK");
        near(rotation?stored.feature.sides[side].angle_degrees:stored.feature.sides[side].length,rotation?3:30);
        check(stored.feature.sides[1-side]==initial.feature.sides[1-side],"Expression OK changed the other panel");
        initial.value_locks={"direction"};commits=0;
        dialog=new app::PrimitivePropertiesDialog(initial,true,false,[&](auto){++commits;},&parent);
        dialog->setLocale(QLocale::c());dialog->show();application.processEvents();
        field=dialog->findChild<QDoubleSpinBox*>(QString("featureSideValue%1").arg(side));
        enter(field,rotation?"70-100deg":"70-100mm");
        check(dialog->pending_value().feature==initial.feature,"Negative arithmetic ignored the direction lock");
        dialog->reject();application.processEvents();check(commits==0,"Expression Cancel committed changes");
    }
}
void family_inputs(QApplication& application,QWidget& parent,double scale,double angle_scale) {
    using namespace zima;
    const auto unit=ui::document_unit(&parent,"Length","mm").toStdString();
    const auto angle=ui::document_unit(&parent,"Angle","deg").toStdString();
    const std::vector<workspace::FamilyReference> references{
        {{"dimension","length","parameter:length"},"d1","Length","10.5",unit,scale},
        {{"dimension","angle","parameter:angle"},"d2","Angle","90",angle,angle_scale},
        {{"feature","solid",{}},"Solid","Solid","yes"}};
    document::FamilyTable model;model.columns={"d1","d2","Solid"};
    for(const auto& reference:references)model.bindings[reference.name]=reference.binding;
    model.instances={{"Variant",{{"d1","0.12345678901234566"},{"d2","90.123456789012337"},{"Solid","no"}},"row"},
        {"Inherited",{},"inherit"},
        {"Exact",{{"d1","2.54"}},"exact"}};
    app::DocumentToolData data;data.family_table=document::serialize_family_table(model);
    app::ApplicationSettings settings;int commits=0;document::FamilyTable saved;
    const auto make=[&] {
        auto* dialog=new app::FamilyTableDialog("Base",data,[&](auto value){saved=document::parse_family_table(value.family_table);++commits;},settings,&parent);
        dialog->set_references(references);dialog->show();application.processEvents();return dialog;
    };
    auto* dialog=make();auto* table=dialog->findChild<QTableWidget*>("familyTableTable");
    check(table->horizontalHeaderItem(4)->text()==QString("d1 [%1]").arg(QString::fromStdString(unit))&&
        table->horizontalHeaderItem(6)->text()==QString("d2 [%1]").arg(QString::fromStdString(angle)),"Family headers omit document units");
    const QString exact_display=unit=="in"?"0.1":unit=="cm"?"0.254":unit=="m"?"0.00254":"2.54";
    check(table->item(3,4)->text()==exact_display,"Exact Family conversion acquired binary decimal tails");
    near(table->item(0,4)->text().toDouble(),10.5/scale);
    near(table->item(1,4)->text().toDouble(),.12345678901234566/scale);
    near(table->item(0,6)->text().toDouble(),90./angle_scale);
    near(table->item(1,6)->text().toDouble(),90.123456789012337/angle_scale);
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    check(commits==1&&saved==model,
        "Unchanged Family confirmation quantized values, changed identity or lost inheritance");
    dialog=make();table=dialog->findChild<QTableWidget*>("familyTableTable");
    table->item(1,4)->setText("(1/2+0,125)inch");table->item(1,6)->setText("1,5707963267948966rad");
    dialog->end_entry();dialog->set_references(references);
    check(table->item(1,4)->text()=="(1/2+0,125)inch","Refreshing Family inspection overwrote pending input");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    check(commits==2&&saved.instances.front().values.at("Solid")=="no","Family edit changed presence");
    near(std::stod(saved.instances.front().values.at("d1")),.625*25.4);
    near(std::stod(saved.instances.front().values.at("d2")),90.);
    dialog=make();table=dialog->findChild<QTableWidget*>("familyTableTable");
    table->item(1,4)->setText(".125");table->item(1,6)->setText(".25");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    check(commits==3,"Family implicit-unit input did not confirm");
    near(std::stod(saved.instances.front().values.at("d1")),.125*scale);
    near(std::stod(saved.instances.front().values.at("d2")),.25*angle_scale);
    dialog=make();table=dialog->findChild<QTableWidget*>("familyTableTable");
    table->item(1,4)->setText("-0inch");table->item(1,6)->setText("-0deg");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    check(commits==4&&std::signbit(std::stod(saved.instances.front().values.at("d1")))&&
        std::signbit(std::stod(saved.instances.front().values.at("d2"))),"Family input lost signed zero");
    dialog=make();table=dialog->findChild<QTableWidget*>("familyTableTable");
    table->item(1,4)->setText("20mm");dialog->reject();application.processEvents();
    check(commits==4,"Family Cancel committed pending units");
}
void placement_and_pattern_inputs(QApplication& application,QWidget& parent,double scale,double angle_scale) {
    using namespace zima;
    const auto input=[&](QWidget* owner,const char* name,double factor) {
        auto* field=dynamic_cast<ui::UnitDoubleSpinBox*>(owner->findChild<QDoubleSpinBox*>(name));
        check(field&&field->native_per_unit()==factor,"Placement/Pattern input has incorrect units");
        const double original=field->value();enter(field,field->text());
        check(field->value()==original,"Unchanged Placement/Pattern input lost precision");
        enter(field,".125");near(field->value(),.125*factor);
    };
    for(const bool rectangular:{false,true}) {
        auto definition=document::create_sheet_transition(rectangular);
        definition.sheet_transition.thickness=.123456789;
        definition.sheet_transition.thickness_override=true;
        auto* transition=new app::SheetTransitionDialog(definition,[](auto){},&parent);
        transition->setLocale(QLocale::c());
        input(transition,"transitionThickness",scale);near(transition->pending.sheet_transition.thickness,.125*scale);
        input(transition,"transitionRadius",scale);input(transition,"transitionEndPosition0",scale);
        input(transition,"transitionEndRotation0",angle_scale);input(transition,"transitionKFactor",1.);
        near(transition->pending.sheet_transition.end_position.x,.125*scale);
        near(transition->pending.sheet_transition.end_rotation.x,.125*angle_scale);
        near(transition->pending.sheet_transition.k_factor,.125);
        input(transition,"transitionNotchDepth",scale);input(transition,"transitionAxisEndLength",scale);
        if(!rectangular)input(transition,"transitionReliefDepth",scale);
        check(transition->pending.sheet_transition.sketches==definition.sheet_transition.sketches,"Unit fields changed transition Sketches");
        transition->reject();application.processEvents();
    }
    double saved_thickness{};
    bool sheet_override{};
    auto* sheet=new app::SheetFromBodyDialog(.123456789,
        [&](auto,double thickness,bool override_value,auto,auto,auto) {
            saved_thickness=thickness;sheet_override=override_value;
        },&parent);
    sheet->setLocale(QLocale::c());sheet->set_reference({"source","face",{}},.123456789);
    sheet->findChild<QCheckBox*>("sheetSourceThicknessOverride")->click();
    input(sheet,"sheetSourceThickness",scale);sheet->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();near(saved_thickness,.125*scale);
    check(sheet_override,"Sheet from Body did not submit its thickness override");
    auto thread_definition=document::PartDocument::create_shaft_thread_container();
    thread_definition.shaft_thread.length=25.4123456789;
    auto* thread=new app::ShaftThreadDialog(thread_definition,[](auto){},&parent);thread->setLocale(QLocale::c());
    const auto original_thread=thread->pending().shaft_thread;
    input(thread,"shaftThreadLength",scale);input(thread,"shaftThreadRunoutFactor",1.);
    near(thread->pending().shaft_thread.length,.125*scale);near(thread->pending().shaft_thread.runout_pitch_factor,.125);
    check(thread->pending().shaft_thread.standard==original_thread.standard&&thread->pending().shaft_thread.designation==original_thread.designation&&thread->pending().shaft_thread.pitch==original_thread.pitch&&thread->pending().shaft_thread.root_diameter==original_thread.root_diameter,"Unit entry changed the thread catalog selection");
    thread->reject();application.processEvents();
    document::BodyProperties properties;properties.name="Unit measurement";properties.rotation_degrees.x=.123456789;
    const std::map<std::string,std::string> units{{"Length",ui::document_unit(&parent,"Length","mm").toStdString()},{"Angle",ui::document_unit(&parent,"Angle","deg").toStdString()},{"Mass","kg"}};
    auto* measurement=new app::MassPropertiesDialog(properties,units,{},[](auto){},[](auto){},&parent);measurement->setLocale(QLocale::c());
    input(measurement,"bodyPropertiesRotation0",angle_scale);near(measurement->current().rotation_degrees.x,.125*angle_scale);
    measurement->reject();application.processEvents();
    for(const bool circular:{false,true}) {
        document::DerivedCopyParameters parameters;parameters.pattern.emplace();parameters.pattern->circular=circular;
        parameters.pattern->angle_degrees=12.3456789;parameters.pattern->full_circle=false;
        parameters.pattern->linear[0].local_axis=0;parameters.pattern->linear[0].spacing=25.4123456789;
        int commits=0;
        auto* pattern=new app::DerivedCopyDialog(document::PartDocument::create_twisted_sheet_container(),parameters,[&](auto,auto){++commits;},&parent);
        pattern->setLocale(QLocale::c());
        input(pattern,"patternAngle",angle_scale);near(pattern->derived_copy.pattern->angle_degrees,.125*angle_scale);
        input(pattern,"patternTwist0",angle_scale);near(pattern->derived_copy.pattern->linear[0].twist_degrees,.125*angle_scale);
        input(pattern,"patternAxialStep",scale);near(pattern->derived_copy.pattern->axial_step,.125*scale);
        input(pattern,"patternSpacing0",scale);near(pattern->derived_copy.pattern->linear[0].spacing,.125*scale);
        check(pattern->derived_copy.pattern->count==parameters.pattern->count&&pattern->derived_copy.pattern->linear[0].count==parameters.pattern->linear[0].count,"Unit conversion altered Pattern counts");
        pattern->reject();application.processEvents();check(commits==0,"Pattern Cancel committed pending units");
    }
    document::BodyHistory body;body.name="Unit scale";body.scale=document::BodyScale{};
    body.scale->center={.123456789,2.345678912,3.456789123};body.scale->factor=1.25;
    auto* scaling=new app::BodyScaleDialog(body,[](auto){},&parent);scaling->setLocale(QLocale::c());
    input(scaling,"bodyScaleCenter0",scale);near(scaling->pending.scale->center.x,.125*scale);
    check(scaling->pending.scale->center.y==body.scale->center.y&&scaling->pending.scale->factor==1.25,"Scale center input altered another quantity");
    scaling->reject();application.processEvents();
    auto component=assembly::AssemblyDocument::create_part_occurrence("Unit component","source-part","source.prtz",{});
    component.placement.x=25.4123456789;component.placement.rotation_x=12.3456789;
    int commits=0;std::optional<assembly::PartOccurrence> stored;
    auto* dialog=new app::ComponentPropertiesDialog(component,[&](auto value){++commits;stored=std::move(value);},&parent);
    dialog->setLocale(QLocale::c());
    input(dialog,"componentTranslation",scale);input(dialog,"componentRotation",angle_scale);
    near(dialog->pending_value().placement.x,.125*scale);near(dialog->pending_value().placement.rotation_x,.125*angle_scale);
    assembly::ComponentPlacementReference row;
    row.component_reference={assembly::MateReferenceKind::Face,assembly::InstancePath{}.child(component.occurrence_id),"source","face"};
    row.target_reference={assembly::MateReferenceKind::Face,{},"target","face"};
    row.offset=.123456789;row.flip=true;
    for(const bool angular:{false,true}) {
        row.mate_type=angular?assembly::MateKind::PlaneAngle:assembly::MateKind::PlaneCoincident;
        dialog->set_placement_references({row});
        auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");
        auto* field=dynamic_cast<ui::UnitDoubleSpinBox*>(table->cellWidget(0,4));
        const double factor=angular?angle_scale:scale;
        check(field&&field->native_per_unit()==factor,"Mate offset has incorrect units");
        enter(field,field->text());check(dialog->placement_references()[0].offset==row.offset,"Mate no-op lost precision");
        enter(field,".125");near(dialog->placement_references()[0].offset,.125*factor);
        auto* limit_button=table->cellWidget(0,6)->findChild<QToolButton*>("mateLimitsButton0");check(limit_button&&limit_button->isEnabled(),"Mate limits button unavailable");limit_button->click();application.processEvents();
        ui::PropertiesSubWindow* limits=nullptr;for(auto* window:parent.findChildren<QDialog*>("mateLimitsDialog"))if(window->isVisible())limits=dynamic_cast<ui::PropertiesSubWindow*>(window);check(limits,"Mate limits dialog missing");
        limits->setLocale(QLocale::c());
        auto* current=dynamic_cast<ui::UnitDoubleSpinBox*>(limits->findChild<QDoubleSpinBox*>("mateCurrentValue"));
        check(current&&current->native_per_unit()==factor,"Mate limits use different units");near(current->value(),.125*factor);
        auto* lower=limits->findChild<QDoubleSpinBox*>("mateLowerLimit");auto* upper=limits->findChild<QDoubleSpinBox*>("mateUpperLimit");
        check(lower&&upper&&lower->text().startsWith('-'),"Default lower limit does not display negative zero");
        check(upper->mapTo(limits,QPoint{}).y()<lower->mapTo(limits,QPoint{}).y(),"Upper limit is not above lower limit");
        limits->findChild<QCheckBox*>("mateLowerEnabled")->setChecked(true);
        limits->findChild<QCheckBox*>("mateUpperEnabled")->setChecked(true);
        const auto key=[&](int code){QKeyEvent press(QEvent::KeyPress,code,Qt::NoModifier),release(QEvent::KeyRelease,code,Qt::NoModifier);QApplication::sendEvent(lower,&press);QApplication::sendEvent(lower,&release);application.processEvents();};
        key(Qt::Key_Up);near(lower->value(),-1.);key(Qt::Key_Up);near(lower->value(),-2.);
        key(Qt::Key_Down);key(Qt::Key_Down);near(lower->value(),0.);check(lower->text().startsWith('-'),"Returning lower limit to zero lost its negative display");
        key(Qt::Key_Down);near(lower->value(),1.);key(Qt::Key_Up);near(lower->value(),0.);
        if(angular){enter(lower,QString::number(-720./factor,'g',16));enter(upper,QString::number(1080./factor,'g',16));near(lower->value(),-720.);near(upper->value(),1080.);}
        enter(limits->findChild<QDoubleSpinBox*>("mateLowerLimit"),".1");
        enter(limits->findChild<QDoubleSpinBox*>("mateUpperLimit"),".2");
        limits->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        near(dialog->placement_references()[0].lower_limit.value(),.1*factor);
        near(dialog->placement_references()[0].upper_limit.value(),.2*factor);
        check(dialog->placement_references()[0].flip&&dialog->placement_references()[0].component_reference==row.component_reference,"Numeric mate input changed reference or side");
    }
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    check(commits==1&&stored&&stored->source_document_id==component.source_document_id,"Component units changed ownership or commit count");
}
void symbol_inputs(QApplication& application,QWidget& parent,double scale,double angle_scale) {
    using namespace zima;
    const auto definition=symbols::projection_method();
    sketcher::SymbolInstance symbol;symbol.id="unit-symbol";symbol.definition=definition.serialized();symbol.variant=definition.default_variant;
    symbol.x=25.4123456789;symbol.y=-50.8123456789;symbol.angle_degrees=90.123456789;symbol.scale=1.25;
    int commits=0;sketcher::SymbolInstance saved;
    auto* editor=new app::SymbolDialog(symbol,{},[&](auto value){saved=std::move(value);++commits;},&parent);
    for(int i=0;i<3;++i) {
        auto* field=editor->findChild<QDoubleSpinBox*>(QString("symbolPlacement%1").arg(i));
        const auto* units=dynamic_cast<ui::UnitDoubleSpinBox*>(field);
        check(units&&units->native_per_unit()==(i==2?angle_scale:scale),"Model symbol ignores authoring units");
        enter(field,field->text());
    }
    editor->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    check(commits==1&&saved==symbol,"Unchanged symbol properties quantized canonical values");
    symbols::Placement placement;placement.symbol=symbol;placement.frame.origin={25.4,-50.8,76.2};placement.shelf_length=12.7123456789;placement.short_shelf=true;
    for(bool sheet:{false,true}) {
        auto* dialog=new app::SymbolAttachmentDialog(placement,[&](auto){++commits;},&parent,sheet);
        dialog->setLocale(QLocale::c());
        const double length=sheet?1.:scale,angle=sheet?1.:angle_scale;
        const auto edit=[&](const QString& name,double factor) {
            auto* field=dialog->findChild<QDoubleSpinBox*>(name);check(field,"Symbol coordinate field missing");
            if(!sheet){const auto old=field->value();enter(field,field->text());check(field->value()==old,"Symbol no-op rounded canonical value");}
            enter(field,".125");near(field->value(),.125*factor);
        };
        edit("symbolPlacement0",length);edit("symbolPlacement1",length);edit("symbolPlacement2",angle);
        edit("symbolShelfLength",length);edit("symbolOrigin0",length);edit("symbolOrigin1",length);
        if(!sheet)edit("symbolOrigin2",length);
        const auto& pending=dialog->pending_placement();
        near(pending.symbol.x,.125*length);near(pending.symbol.y,.125*length);near(pending.symbol.angle_degrees,.125*angle);
        near(pending.frame.origin.x,.125*length);near(pending.shelf_length,.125*length);
        check(pending.symbol.definition==symbol.definition&&pending.symbol.scale==symbol.scale&&!pending.reference,
            "Symbol numeric edit changed definition, scale or attachment identity");
        dialog->reject();application.processEvents();check(commits==1,"Symbol Cancel committed pending edits");
    }
}
void annotation_inputs(QApplication& application,QWidget& parent,double scale,double angle_scale) {
    using namespace zima;
    for(const bool angular:{false,true}) {
        const auto unit=ui::document_unit(&parent,angular?"Angle":"Length",angular?"deg":"mm").toStdString();
        const auto symbol=unit=="deg"?QString::fromUtf8("°"):QString::fromStdString(unit);
        kernel::DimensionTextStyle initial;initial.suffix=angular?"°":"mm";
        app::DimensionTextFields fields(initial,&parent,true,angular,true);
        check(fields.findChild<QLabel*>("dimensionAnnotationUnits")->text()==symbol,"New annotation uses canonical instead of document units");
        check(fields.value()==initial,"Unchanged annotation properties bound or rewrote units");
        auto* mode=fields.findChild<QComboBox*>("sketchDimensionToleranceMode");mode->setCurrentIndex(mode->findData("symmetric"));
        fields.findChild<QLineEdit*>("sketchSymmetricTolerance")->setText("0.0010");
        const auto specification=fields.value();
        check(specification.value_unit==unit&&specification.symmetric_tolerance=="0.0010","New tolerance did not retain its authored unit/string");
        check(specification.suffix==symbol.toStdString(),"New annotation still shows a native-unit suffix");
        kernel::ViewerDimension d;d.kind=angular?kernel::ViewerDimensionKind::Angular:kernel::ViewerDimensionKind::Linear;
        d.value=angular?90:25.4;
        app::DimensionPropertiesDialog model(d,{},[](auto){},&parent);
        const auto measured=model.findChild<QLabel*>("dimensionMeasuredValue")->text();
        const auto expected=QString::number(d.value/(angular?angle_scale:scale),'f',3)+symbol;
        check(measured.endsWith(expected),"Measured model dimension label ignores document units");
        model.reject();
        auto old=initial;old.decimals=7;old.tolerance_mode="symmetric";old.symmetric_tolerance="0.00254";
        app::DimensionTextFields existing(old,&parent,true,angular,true);
        check(existing.value()==old&&existing.findChild<QLabel*>("dimensionAnnotationUnits")->text()==(angular?QString::fromUtf8("°"):QStringLiteral("mm")),
            "Reopening an existing manufacturing specification changed its basis");
        app::DimensionTextFields paper(initial,&parent,true,angular);
        check(paper.value()==initial&&paper.findChild<QLabel*>("dimensionAnnotationUnits")->text()==(angular?QString::fromUtf8("°"):QStringLiteral("mm")),
            "Model units leaked into Drawing annotations");
        sketcher::SketchDimension sketch{"annotation",angular?sketcher::DimensionKind::AngleBetween:sketcher::DimensionKind::Distance,"first","second",d.value};
        sketch.suffix=initial.suffix;
        std::optional<sketcher::SketchDimension> saved;
        auto* dialog=new app::SketchDimensionPropertiesDialog(sketch,sketcher::SketchPlane::XY,true,[&](auto result){saved=std::move(result);},&parent);
        mode=dialog->findChild<QComboBox*>("sketchDimensionToleranceMode");mode->setCurrentIndex(mode->findData("symmetric"));
        dialog->findChild<QLineEdit*>("sketchSymmetricTolerance")->setText("0.0010");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(saved&&saved->value==sketch.value&&saved->value_unit==unit&&saved->symmetric_tolerance=="0.0010"&&saved->suffix==symbol.toStdString(),
            "Sketch tolerance commit changed geometry or lost document units");
        const auto original=*saved;saved.reset();
        dialog=new app::SketchDimensionPropertiesDialog(original,sketcher::SketchPlane::XY,true,[&](auto result){saved=std::move(result);},&parent);
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(saved&&*saved==original,"Reopened tolerance properties changed the saved specification");
        saved.reset();dialog=new app::SketchDimensionPropertiesDialog(original,sketcher::SketchPlane::XY,true,[&](auto result){saved=std::move(result);},&parent);
        dialog->findChild<QLineEdit*>("sketchSymmetricTolerance")->setText("99");dialog->reject();application.processEvents();
        check(!saved,"Cancel committed a tolerance edit");
    }
    kernel::ViewerDimension d;d.kind=kernel::ViewerDimensionKind::Radius;
    kernel::DimensionLayout initial;initial.text_along=.123456789123;initial.text_outward=-.234567891234;initial.line_offset=.345678912345;
    initial.radius_rotation_degrees=12.3456789123;initial.envelope_offset=.456789123456;
    app::DimensionPlacementFields placement(d,initial,&parent);placement.setLocale(QLocale::c());
    check(placement.value()==initial,"Unchanged annotation placement quantized canonical values");
    for(const auto name:{"dimensionEnvelopeOffset","dimensionTextAlong","dimensionTextOutward","dimensionTextTransverse"}) {
        auto* field=dynamic_cast<ui::UnitDoubleSpinBox*>(placement.findChild<QDoubleSpinBox*>(name));
        // UnitDoubleSpinBox intentionally has no Q_OBJECT; use dynamic_cast.
        check(field&&field->native_per_unit()==scale,"Model annotation offset ignores document units");
        enter(field,".125");near(field->value(),.125*scale);
    }
    auto* rotation=dynamic_cast<ui::UnitDoubleSpinBox*>(placement.findChild<QDoubleSpinBox*>("dimensionRadiusRotation"));
    check(rotation&&rotation->native_per_unit()==angle_scale,"Radial annotation angle ignores document units");enter(rotation,".25");near(placement.value().radius_rotation_degrees,.25*angle_scale);
    app::DimensionPlacementFields paper(d,initial,&parent,true);
    check(paper.findChild<QDoubleSpinBox*>("dimensionTextAlong")->suffix()=="mm"&&paper.findChild<QDoubleSpinBox*>("dimensionRadiusRotation")->suffix()==QString::fromUtf8("°"),
        "Model units leaked into paper-space annotation layout");
}
void sketch_inputs(QApplication& application,QWidget& parent,double scale,double angle_scale) {
    using namespace zima;
    for(const auto quantity:{ui::InputQuantity::Length,ui::InputQuantity::Angle}) {
        const double factor=quantity==ui::InputQuantity::Length?scale:angle_scale;
        app::UnitExpressionDoubleSpinBox field(quantity,&parent);
        field.setLocale(QLocale::c());field.setRange(-1e9,1e9);field.setValue(.123456789123);
        check(field.expression_value()==field.value(),"Unchanged dimension expression lost exact value");
        field.findChild<QLineEdit*>()->setText("1/2 + 0.125");near(field.expression_value(),.625*factor);
        field.interpretText();near(field.value(),.625*factor);
        field.findChild<QLineEdit*>()->setText("-0");
        QFocusEvent out(QEvent::FocusOut);QApplication::sendEvent(&field,&out);
        check(field.expression_value()==0&&std::signbit(field.expression_value()),"Expression focus-out lost authored negative zero");
        field.findChild<QLineEdit*>()->setText("1 / 0");const auto invalid_text=field.findChild<QLineEdit*>()->text();QApplication::sendEvent(&field,&out);
        bool rejected=false;try{static_cast<void>(field.expression_value());}catch(const std::exception&){rejected=true;}
        check(rejected,"Invalid expression was accepted");check(field.findChild<QLineEdit*>()->text()==invalid_text,"Invalid expression was silently repaired");
        field.findChild<QLineEdit*>()->setText(quantity==ui::InputQuantity::Length?"0,254inch":".5rad");
        near(field.expression_value(),quantity==ui::InputQuantity::Length?6.4516:.5*180./std::numbers::pi);
        field.findChild<QLineEdit*>()->setText(quantity==ui::InputQuantity::Length?"25,4mm":"90deg");
        near(field.expression_value(),quantity==ui::InputQuantity::Length?25.4:90.);
        field.findChild<QLineEdit*>()->setText(quantity==ui::InputQuantity::Length?"11 mm + 1":"90 deg + 1");
        near(field.expression_value(),quantity==ui::InputQuantity::Length?11.+factor:90.+factor);
        field.findChild<QLineEdit*>()->setText(quantity==ui::InputQuantity::Length?"(1 cm + 2 mm) / 2":"90 deg + .5 rad");
        near(field.expression_value(),quantity==ui::InputQuantity::Length?6.:90.+.5*180./std::numbers::pi);
        if(quantity==ui::InputQuantity::Length) {
            field.findChild<QLineEdit*>()->setText("10 mm + 0.25 in");
            near(field.expression_value(),16.35);
        }
        field.findChild<QLineEdit*>()->setText(quantity==ui::InputQuantity::Length?"1rad":"1mm");
        rejected=false;try{static_cast<void>(field.expression_value());}catch(const std::exception&){rejected=true;}
        check(rejected,"Incompatible dimension unit was accepted");
    }
    for(const auto kind:{sketcher::DimensionKind::Distance,sketcher::DimensionKind::AngleBetween}) {
        sketcher::SketchDimension initial{"units",kind,"first","second",12.3456789};initial.annotation_decimals=7;
        std::optional<sketcher::SketchDimension> stored;
        auto* dialog=new app::SketchDimensionPropertiesDialog(initial,sketcher::SketchPlane::XY,true,[&](auto d){stored=std::move(d);},&parent);
        dialog->setLocale(QLocale::c());
        auto* field=dialog->findChild<QDoubleSpinBox*>("sketchDimensionValue");
        auto* unit=dynamic_cast<app::UnitExpressionDoubleSpinBox*>(field);
        const double factor=kind==sketcher::DimensionKind::Distance?scale:angle_scale;
        check(unit&&unit->native_per_unit()==factor,"Sketch dimension uses incorrect units");
        unit->findChild<QLineEdit*>()->setText(kind==sketcher::DimensionKind::Distance?"(1/2 + .125)in":"90deg");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(stored.has_value(),"Converted Sketch dimension was not committed");
        check(stored->annotation_decimals==7&&stored->value_unit.empty(),"Editing only the value rewrote inherited annotation formatting");
        near(sketcher::dimension_display_value(*stored,sketcher::SketchPlane::XY),kind==sketcher::DimensionKind::Distance?.625*25.4:90.);
    }
    sketcher::Sketch sketch;sketch.plane_offset=.123456789;
    auto* properties=new app::SketchPropertiesDialog(sketch,{},true,{},[](auto,auto,bool){},&parent);
    properties->setLocale(QLocale::c());
    auto* offset=properties->findChild<QDoubleSpinBox*>("sketchPlaneOffset");
    enter(offset,offset->text());check(properties->pending_value().first.plane_offset==sketch.plane_offset,"Sketch plane no-op lost precision");
    enter(offset,".125");near(properties->pending_value().first.plane_offset,.125*scale);
    properties->reject();application.processEvents();
    const std::vector<std::array<double,2>> points{{.123456789,0},{10,20},{30,40},{50,60}};
    std::vector<std::array<double,2>> saved_points;
    auto* spline=new app::SketchBSplinePropertiesDialog(3,false,points,[&](auto,bool,const auto& p){saved_points=p;},&parent);
    spline->setLocale(QLocale::c());
    auto* x=spline->findChild<QDoubleSpinBox*>("splineX1");enter(x,".125");
    spline->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    check(saved_points.size()==points.size()&&saved_points[0]==points[0],"Spline edit changed untouched precise points");
    near(saved_points[1][0],.125*scale);
    for(const bool paper:{false,true}) {
        sketcher::SketchText text;text.value="A";text.height=2.5123456789;
        std::optional<sketcher::SketchText> saved;
        auto* dialog=new app::SketchTextPropertiesDialog(text,std::array<double,2>{0,0},{},[&](auto t){saved=std::move(t);},&parent,false,paper);
        dialog->setLocale(QLocale::c());
        auto* height=dialog->findChild<QDoubleSpinBox*>("sketchTextHeight");
        auto* angle=dialog->findChild<QDoubleSpinBox*>("sketchTextAngle");
        enter(height,".125");enter(angle,".5");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(saved.has_value(),"Text was not committed");near(saved->height,.125*(paper?1:scale));near(saved->angle_degrees,.5*(paper?1:angle_scale));
    }
    sketcher::SketchOffset definition;definition.distance=.123456789;definition.source_id="source";
    auto* offset_dialog=new app::SketchOffsetDialog(definition,[](auto,bool){},&parent);offset_dialog->setLocale(QLocale::c());
    auto* distance=offset_dialog->findChild<QDoubleSpinBox*>("sketchOffsetDistance");
    enter(distance,distance->text());check(offset_dialog->values().distance==definition.distance,"Unchanged Sketch offset lost precision");
    enter(distance,".125");near(offset_dialog->values().distance,.125*scale);
    offset_dialog->reject();application.processEvents();
}
}

int verify_feature_unit_input(QApplication& app,QWidget& parent) {
    using namespace zima;
    parent.resize(1600,1100);
    parent.setProperty("zimaDocumentDecimalPlaces",3);
    for(const auto unit:{"mm","cm","m","in"})for(const auto angular:{"deg","rad"}) {
        parent.setProperty("zimaDocumentUnits",QVariantMap{{"Length",unit},{"Angle",angular}});
        const double scale=document::length_unit_mm(unit);
        const double angle_scale=QString(angular)=="rad"?180./std::numbers::pi:1.;
        sketch_inputs(app,parent,scale,angle_scale);
        annotation_inputs(app,parent,scale,angle_scale);
        symbol_inputs(app,parent,scale,angle_scale);
        family_inputs(app,parent,scale,angle_scale);
        placement_and_pattern_inputs(app,parent,scale,angle_scale);
        const auto check_primitive=[&](document::HistoryContainer initial,const char* length_name,
                                     const char* angle_name,const char* scalar_name=nullptr) {
            int calls=0;
            auto* dialog=new app::PrimitivePropertiesDialog(initial,true,false,[&](auto){++calls;},&parent);
            dialog->setLocale(QLocale::c());dialog->show();app.processEvents();
            const auto inspect=[&](const char* name,double factor) {
                if(!name)return;
                auto* field=dialog->findChild<QDoubleSpinBox*>(name);
                auto* unit_field=dynamic_cast<ui::UnitDoubleSpinBox*>(field);
                check(unit_field&&unit_field->native_per_unit()==factor,"Primitive quantity uses the wrong units");
                const double original=field->value();
                enter(field,field->text());check(field->value()==original,"Unchanged primitive input lost precision");
                const double authored=std::clamp(1.25,field->minimum()/factor,field->maximum()/factor);
                enter(field,QLocale::c().toString(authored,'g',17));near(field->value(),authored*factor);
                if(field->singleStep()==1. && field->minimum()<.9*factor && field->maximum()>=factor) {
                    field->setValue(factor);field->stepDown();near(field->value(),.9*factor);
                    field->stepUp();near(field->value(),factor);
                }
            };
            inspect(length_name,scale);inspect(angle_name,angle_scale);inspect(scalar_name,1.);
            dialog->reject();app.processEvents();check(calls==0,"Primitive unit edit escaped Cancel");
        };
        check_primitive(document::PartDocument::create_hole_container(),"holeDiameter","holeDrillPointAngle");
        check_primitive(document::PartDocument::create_thread_container(),"threadBoreLength","threadChamferAngle","threadRunoutPitchFactor");
        check_primitive(document::PartDocument::create_drill_point_container(),nullptr,"drillPointIncludedAngle");
        check_primitive(document::PartDocument::create_twisted_sheet_container(),"twistedSheetWidth","twistedSheetAngle");
        check_primitive(document::PartDocument::create_shell_container(),"shellThickness",nullptr);
        const std::vector<kernel::EdgeReference> edges{{"source","profile:edge",{}}};
        check_primitive(document::PartDocument::create_chamfer_container(edges),"edgeTreatmentPrimary","edgeTreatmentAngle");
        check_primitive(document::PartDocument::create_fillet_container(edges),"edgeTreatmentPrimary",nullptr);
        check_primitive(document::PartDocument::create_extrusion_container("profile"),"extrusionHeight",nullptr);
        check_primitive(document::PartDocument::create_revolution_container("profile"),nullptr,"revolutionAngle");
        auto construction=document::PartDocument::create_construction(document::ConstructionKind::Axis);
        construction.display_size=25.4123456789;
        auto* axis=new app::ConstructionPropertiesDialog(construction,true,[](auto){},&parent);
        axis->setLocale(QLocale::c());
        auto* extent=axis->findChild<QDoubleSpinBox*>("constructionDisplaySize");
        check(extent&&extent->suffix()==QString(" ")+unit,"Construction extent ignores document units");
        enter(extent,extent->text());check(axis->pending_value().display_size==construction.display_size,"Unchanged axis length lost precision");
        enter(extent,".125");near(axis->pending_value().display_size,.125*scale);
        axis->reject();app.processEvents();
        for(const auto kind:{document::ConstructionKind::Point,document::ConstructionKind::Axis,
                document::ConstructionKind::Plane}) {
            int preview_count=0,construction_commits=0;
            std::optional<document::ConstructionObject> shown;
            auto* dialog=new app::ConstructionPropertiesDialog(
                document::PartDocument::create_construction(kind),false,
                [&](auto){++construction_commits;},&parent);
            dialog->set_preview_callback([&](const auto& value){shown=value;++preview_count;});
            const std::array names{"constructionX","constructionY","constructionZ",
                "constructionRotationX","constructionRotationY","constructionRotationZ",
                "constructionRotationOffsetX","constructionRotationOffsetY","constructionRotationOffsetZ"};
            for(std::size_t field_index=0;field_index<names.size();++field_index) {
                if(field_index==6) {
                    dialog->set_orientation_base_rotation({3.,5.,7.},true);
                    document::OrientationConstraintState constrained;
                    constrained.remaining_dof=0;constrained.constrained_axes={true,true,true};
                    dialog->set_rotation_constraint_state(constrained);
                }
                auto* field=dialog->findChild<QDoubleSpinBox*>(names[field_index]);
                if(!field||!field->isEnabled())throw std::runtime_error(
                    std::string("Construction numeric input is unavailable: ")+names[field_index]+" kind="+std::to_string(static_cast<int>(kind)));
                for(double next:{11.,-7.}) {
                    preview_count=0;shown.reset();field->setValue(next);
                    check(preview_count==1&&shown.has_value(),"Construction numeric edit did not publish exactly one preview");
                    const std::array actual{shown->origin.x,shown->origin.y,shown->origin.z,
                        shown->absolute_rotation.x,shown->absolute_rotation.y,shown->absolute_rotation.z,
                        shown->rotation_offset_x,shown->rotation_offset_y,shown->rotation_offset_z};
                    near(actual[field_index],next);
                    check(*shown==dialog->pending_value(),"Construction preview differs from pending numeric values");
                }
            }
            dialog->reject();app.processEvents();
            check(construction_commits==0,"Construction numeric preview escaped Cancel");
        }
        auto initial=document::PartDocument::create_feature_container("unit-profile");
        initial.feature.sides[0].length=25.412345678901;
        initial.feature.sides[0].draft_angle_degrees=2.123456789;
        initial.feature.sides[0].angle_degrees=90.123456789;
        initial.feature.thin_thickness=.123456789;
        initial.feature.profile_plane_offset=-.123456789;
        int commits=0;
        document::HistoryContainer stored;
        const auto create=[&] {
            auto* dialog=new app::PrimitivePropertiesDialog(initial,true,false,
                [&](document::HistoryContainer value){stored=std::move(value);++commits;},&parent);
            dialog->setLocale(QLocale::c());dialog->show();app.processEvents();return dialog;
        };
        auto* dialog=create();
        auto* field=dialog->findChild<QDoubleSpinBox*>("featureSideValue0");
        check(field&&field->suffix()==QString(" ")+unit,"Feature displays the wrong document length unit");
        check(field->cleanText()==QLocale::c().toString(initial.feature.sides[0].length/scale,'f',3),"Feature displays an unconverted length");
        if(QString(unit)=="in"&&QString(angular)=="rad") {
            const auto path=std::filesystem::current_path()/"Projects/test/unit-input/feature-in-rad.png";
            std::filesystem::create_directories(path.parent_path());
            check(dialog->grab().save(QString::fromStdString(path.string())),"Cannot capture inch Feature dialog");
        }
        enter(field,field->text());
        check(dialog->pending_value().feature==initial.feature,"Unchanged Feature fields quantized the definition");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
        check(commits==0,"Unchanged Feature OK requested a calculation/transaction");

        dialog=create();field=dialog->findChild<QDoubleSpinBox*>("featureSideValue0");
        enter(field,"1.001");near(dialog->pending_value().feature.sides[0].length,1.001*scale);
        auto* mode=dialog->findChild<QComboBox*>("featureSideMode0");
        mode->setCurrentIndex(2);
        check(field->suffix()==(QString(angular)=="rad"?QString(" rad"):QString::fromUtf8(" °")),"Rotation retained length units");
        near(field->value(),initial.feature.sides[0].angle_degrees);
        enter(field,"1.25");near(dialog->pending_value().feature.sides[0].angle_degrees,1.25*angle_scale);
        mode->setCurrentIndex(1);near(field->value(),1.001*scale);
        mode->setCurrentIndex(2);near(field->value(),1.25*angle_scale);
        dialog->reject();app.processEvents();check(commits==0,"Cancel committed converted values");

        dialog=create();field=dialog->findChild<QDoubleSpinBox*>("featureSideValue0");
        enter(field,"1.001");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
        check(commits==1,"Changed Feature did not commit exactly once");
        near(stored.feature.sides[0].length,1.001*scale);
        check(stored.feature.thin_thickness==initial.feature.thin_thickness&&
            stored.feature.profile_plane_offset==initial.feature.profile_plane_offset&&
            stored.feature.sides[0].draft_angle_degrees==initial.feature.sides[0].draft_angle_degrees,
            "Editing one length changed another native value");
        feature_side_expression_inputs(app,parent,scale);

        auto sweep2d=document::PartDocument::create_sweep2d_container();
        sweep2d.sweep2d.result_type=document::ProfileResultType::Thin;
        sweep2d.sweep2d.thickness=.123456789;
        auto* flat=new app::Sweep2DDialog(sweep2d,[&](auto){++commits;},&parent);
        flat->setLocale(QLocale::c());flat->show();app.processEvents();
        auto* wall=flat->findChild<QDoubleSpinBox*>("sweep2dThickness");
        check(wall&&wall->suffix()==QString(" ")+unit,"2D Sweep thickness ignores document units");
        enter(wall,wall->text());check(flat->pending.sweep2d.thickness==sweep2d.sweep2d.thickness,"Opening 2D Sweep quantized thickness");
        enter(wall,".125");near(flat->pending.sweep2d.thickness,.125*scale);
        flat->reject();app.processEvents();check(commits==1,"2D Sweep Cancel committed input");

        auto helical=document::PartDocument::create_helical_sweep_container();
        helical.helical.pitch=12.345678901;
        auto base=sketcher::Sketch::from_serialized(helical.helical.sketches[0]);
        helical.helical.circle_id=base.add_circle(-25.4,50.8,12.7);
        helical.helical.start_point_id=base.add_point(-12.7,50.8);
        helical.helical.sketches[0]=base.serialized();
        auto* helix=new app::HelicalSweepDialog(helical,[&](auto){++commits;},&parent);
        helix->setLocale(QLocale::c());helix->show();app.processEvents();
        helix->refresh_choices();
        const auto number=[&](double value){return QLocale::c().toString(value/scale,'f',3);};
        auto* circle_choice=helix->findChild<QTableWidget*>("helicalCircle");
        auto* point_choice=helix->findChild<QTableWidget*>("helicalStartPoint");
        check(!circle_choice&&point_choice->item(0,2)->text().endsWith("["+number(-12.7)+"; "+number(50.8)+"] "+unit),
            "H Sweep retains a redundant circle field or ignores point units");
        check(helix->pending.helical.sketches==helical.helical.sketches&&
            helix->pending.helical.circle_id==helical.helical.circle_id&&
            dynamic_cast<ui::ReferenceCellItem*>(point_choice->item(0,2))->reference().toStdString()==helical.helical.start_point_id,
            "Formatting H Sweep choices changed geometry or selected identity");
        auto multiple=base;
        const auto replacement=multiple.add_circle(0,0,6);
        helix->set_sketch(0,multiple);
        check(helix->pending.helical.circle_id.empty()&&helix->pending.helical.sketches[0]==multiple.serialized(),
            "Accepting a multi-contour base edit silently hid an authored curve");
        bool ambiguous_base=false;try{const document::helical_geometry::BaseContour contour(multiple);}catch(const std::exception&){ambiguous_base=true;}
        check(ambiguous_base,"Two disjoint base circles were accepted as one closed contour");
        multiple.remove_geometry(helical.helical.circle_id);helix->set_sketch(0,multiple);
        check(helix->pending.helical.circle_id==replacement,"Redrawing a sole base circle retained its deleted identity");
        static_cast<void>(multiple.add_circle(0,0,7));helix->pending.helical.circle_id.clear();helix->set_sketch(0,multiple);
        check(helix->pending.helical.circle_id.empty(),"Ambiguous base circles were chosen arbitrarily");
        multiple.circles.back().construction=true;helix->set_sketch(0,multiple);
        check(helix->pending.helical.circle_id==replacement,"Construction circle prevented automatic base selection");
        helix->set_sketch(0,base);
        check(helix->pending.helical.circle_id==helical.helical.circle_id,"Restoring the base Sketch did not restore its sole circle");
        auto* pitch=helix->findChild<QDoubleSpinBox*>("helicalPitch");
        check(pitch&&pitch->suffix()==QString(" ")+unit,"H Sweep pitch ignores document units");
        enter(pitch,pitch->text());check(helix->pending.helical.pitch==helical.helical.pitch,"Opening H Sweep quantized pitch");
        enter(pitch,".25");near(helix->pending.helical.pitch,.25*scale);
        auto* offset=helix->findChild<QDoubleSpinBox*>("helicalBaseOffset");
        enter(offset,"-.125");near(sketcher::Sketch::from_serialized(helix->pending.helical.sketches[0]).plane_offset,-.125*scale);
        auto* approximation=helix->findChild<QDoubleSpinBox*>("sweepPrecisionTolerance");
        check(approximation&&approximation->suffix()==" mm","Document units relabelled kernel precision");
        helix->reject();app.processEvents();check(commits==1,"H Sweep Cancel committed input");

        auto profile=sketcher::Sketch::create_default();
        static_cast<void>(profile.add_segment(0,0,25.4,0));static_cast<void>(profile.add_segment(25.4,0,25.4,50.8));
        static_cast<void>(profile.add_segment(25.4,50.8,0,50.8));static_cast<void>(profile.add_segment(0,50.8,0,0));
        const auto profile_before=profile.serialized();
        const auto mapping=document::sweep3d_profile_correspondence(profile,{},false);
        std::string previewed;
        auto* order=new app::SweepPointOrderDialog(profile,{},false,[&](auto id,bool){previewed=std::move(id);},&parent,false);
        auto* table=order->findChild<QTableWidget*>();auto* first=order->findChild<QComboBox*>("sweepFirstCorrespondencePoint");
        check(table->rowCount()==4&&table->horizontalHeaderItem(1)->text()==QString("X [%1]").arg(unit)&&
            table->horizontalHeaderItem(2)->text()==QString("Y [%1]").arg(unit),"Profile correspondence headers omit document units");
        const auto check_points=[&](const auto& correspondence){
            for(std::size_t i=0;i<correspondence.point_ids.size();++i) {
                const auto* point=profile.find_point(correspondence.point_ids[i]);
                check(table->item(i,1)->text()==order->locale().toString(point->x/scale,'f',3)&&
                    table->item(i,2)->text()==order->locale().toString(point->y/scale,'f',3),
                    "Profile correspondence coordinates ignore document units or selected ordering");
            }
        };
        check_points(mapping);first->setCurrentIndex(2);
        check(previewed==mapping.point_ids[1],"Profile ordering selected a displayed coordinate instead of point identity");
        check_points(document::sweep3d_profile_correspondence(profile,previewed,false));
        check(profile.serialized()==profile_before,"Profile coordinate display rewrote native geometry");
        order->reject();app.processEvents();

        auto curve=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
        curve.curve_type=document::Curve3DType::Polyline;curve.curve_rounding_enabled=true;
        for(int i=0;i<3;++i) {
            auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
            point.origin={double(i)*25.4,0,double(i%2)*25.4};point.curve_radius=1.23456789;curve.curve_points.push_back(point);
        }
        auto* curve_dialog=new app::ConstructionPropertiesDialog(curve,true,[](auto){},&parent);
        table=curve_dialog->findChild<QTableWidget*>("curve3DPoints");
        check(table&&table->horizontalHeaderItem(5)->text()==QString("R [%1]").arg(unit),"Curve radius header disagrees with field units");
        auto* radius=curve_dialog->findChild<QDoubleSpinBox*>("curve3DRadius2");
        check(radius&&radius->isEnabled()&&radius->suffix()==QString(" ")+unit,"Curve radius field ignores document units");
        enter(radius,radius->text());check(curve_dialog->pending_value().curve_points[1].curve_radius==1.23456789,"Unchanged radius display rounded geometry");
        curve_dialog->reject();app.processEvents();

        auto sweep3d=document::PartDocument::create_sweep3d_container();
        sweep3d.sweep3d.result_type=document::ProfileResultType::Thin;
        sweep3d.sweep3d.thickness=.123456789;
        auto* spatial=new app::ConstructionPropertiesDialog(sweep3d,true,true,[&](document::HistoryContainer){++commits;},&parent);
        spatial->setLocale(QLocale::c());spatial->show();app.processEvents();
        wall=spatial->findChild<QDoubleSpinBox*>("sweep3DThickness");
        check(wall&&wall->suffix()==QString(" ")+unit,"3D Sweep thickness ignores document units");
        enter(wall,wall->text());check(spatial->pending_sweep_value().sweep3d.thickness==sweep3d.sweep3d.thickness,"Opening 3D Sweep quantized thickness");
        enter(wall,".125");near(spatial->pending_sweep_value().sweep3d.thickness,.125*scale);
        spatial->reject();app.processEvents();check(commits==1,"3D Sweep Cancel committed input");
    }
    parent.setProperty("zimaDocumentUnits",QVariant{});
    parent.setProperty("zimaDocumentDecimalPlaces",QVariant{});
    std::cout<<"Feature and Sweep mm/cm/m/in and deg/rad input, side-mode switching, exact no-op and Cancel passed\n";
    return 0;
}
