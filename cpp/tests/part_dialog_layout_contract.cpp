#include "application_settings.hpp"
#include "primitive_properties_dialog.hpp"
#include "construction_properties_dialog.hpp"
#include "sketch_properties_dialog.hpp"
#include "sweep2d_dialog.hpp"
#include "helical_sweep_dialog.hpp"
#include "shaft_thread_dialog.hpp"
#include "body_properties_dialog.hpp"
#include "section_properties_dialog.hpp"
#include "derived_copy_dialog.hpp"
#include "sheet_state_dialog.hpp"
#include "general_surface_dialog.hpp"
#include "boundary_surface_dialog.hpp"
#include "surface_sewing_dialog.hpp"
#include "surface_thicken_dialog.hpp"
#include "surface_intersection_dialog.hpp"
#include "surface_trim_dialog.hpp"
#include "component_properties_dialog.hpp"
#include "mass_properties_dialog.hpp"
#include "sketch_dimension_properties_dialog.hpp"
#include "drawing_dimension_dialog.hpp"
#include <zima/document/sheet_form_definition.hpp>
#include <zima/document/bend.hpp>
#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QScrollArea>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QDialogButtonBox>
#include <QDir>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QRegion>
#include <QSaveFile>
#include <filesystem>
#include <iostream>
#include <memory>

namespace {

QString capture_guide_dialog(QWidget& dialog, const QString& output_directory,
        const QString& language, const QString& name, const QSize& available,
        const QStringList& layout_errors) {
    // Name fields are authored data, so the translator correctly leaves them
    // alone. Give these disposable fixtures neutral identifiers before capture.
    const QStringList fixture_names{"Špička","Kroucený plech","Otvor","Skica",
        "Bod001","3D křivka001","Osa001","Rovina001","Tažení","Rotace",
        "Zaplnit plochu","Obecná plocha","H-tažení","Sešít plochy","Závit",
        "Průsečík ploch","2D tažení","3D tažení","Zesílit plochu","Oříznout plochu"};
    for(auto* field:dialog.findChildren<QLineEdit*>())
        if(fixture_names.contains(field->text()))field->setText("F01");
    if(auto* definition=dialog.findChild<QLabel*>("sheetFormDefinition"))definition->setText("FORM01");
    const QDir output(QDir(output_directory).filePath(language));
    if(!QDir().mkpath(output.absolutePath()))
        return QStringLiteral("could not create capture directory: ")+
            output.absolutePath();

    const auto image=dialog.grab();
    const auto image_path=output.filePath(name+QStringLiteral(".png"));
    if(image.isNull()||!image.save(image_path))
        return QStringLiteral("could not save capture image: ")+image_path;

    const auto geometry=[](const QRect& rect) {
        return QJsonObject{{"x",rect.x()},{"y",rect.y()},
            {"width",rect.width()},{"height",rect.height()}};
    };
    const auto normalized=[&](const QRect& rect) {
        return QJsonObject{{"x",double(rect.x())/dialog.width()},
            {"y",double(rect.y())/dialog.height()},
            {"width",double(rect.width())/dialog.width()},
            {"height",double(rect.height())/dialog.height()}};
    };
    QJsonArray widgets;
    auto visible_widgets=dialog.findChildren<QWidget*>();
    visible_widgets.prepend(&dialog);
    for(auto* widget:visible_widgets) {
        if(!widget->isVisible())continue;
        const auto visible_region=widget->visibleRegion();
        if(visible_region.isEmpty())continue;
        const QRect bounds(widget->mapTo(&dialog,QPoint{}),widget->size());
        const auto visible_local=visible_region.boundingRect();
        const auto visible_bounds=QRect(
            widget->mapTo(&dialog,visible_local.topLeft()),
            visible_local.size()).intersected(dialog.rect());
        if(visible_bounds.isEmpty())continue;
        // Keep both authored widget bounds and their visible clipped portion;
        // guide markers must not point into scrolled-out content.
        QString text=widget->property("text").toString();
        if(auto* combo=qobject_cast<QComboBox*>(widget))
            text=combo->currentText();
        else if(auto* group=qobject_cast<QGroupBox*>(widget))
            text=group->title();
        else if(widget==&dialog)
            text=dialog.windowTitle();
        QJsonObject entry{{"objectName",widget->objectName()},
            {"class",QString::fromLatin1(widget->metaObject()->className())},
            {"text",text},{"enabled",widget->isEnabled()},
            {"geometry",geometry(bounds)},
            {"normalizedGeometry",normalized(bounds)},
            {"visibleGeometry",geometry(visible_bounds)},
            {"visibleNormalizedGeometry",normalized(visible_bounds)}};
        if(auto* table=qobject_cast<QTableWidget*>(widget)) {
            QJsonArray cells;
            for(int row=0;row<table->rowCount();++row)
                for(int column=0;column<table->columnCount();++column) {
                    const auto cell=table->visualRect(
                        table->model()->index(row,column)).intersected(
                            table->viewport()->rect());
                    if(cell.isEmpty())continue;
                    const auto cell_bounds=QRect(table->viewport()->mapTo(
                        &dialog,cell.topLeft()),cell.size()).intersected(
                            visible_bounds);
                    if(cell_bounds.isEmpty())continue;
                    const auto* item=table->item(row,column);
                    cells.append(QJsonObject{{"row",row},{"column",column},
                        {"text",item?item->text():QString{}},
                        {"normalizedGeometry",normalized(cell_bounds)}});
                }
            entry.insert("cells",cells);
        }
        widgets.append(entry);
    }
    const QJsonObject metadata{{"language",language},{"case",name},
        {"image",name+QStringLiteral(".png")},
        {"imageSize",QJsonObject{{"width",image.width()},
            {"height",image.height()}}},
        {"dialogSize",QJsonObject{{"width",dialog.width()},
            {"height",dialog.height()}}},
        {"availableSize",QJsonObject{{"width",available.width()},
            {"height",available.height()}}},
        {"devicePixelRatio",image.devicePixelRatio()},
        {"normalizedGeometryUnits",QStringLiteral("fraction-of-dialog")},
        {"layoutPassed",layout_errors.isEmpty()},
        {"layoutErrors",QJsonArray::fromStringList(layout_errors)},
        {"widgets",widgets}};
    QSaveFile metadata_file(output.filePath(name+QStringLiteral(".json")));
    const auto bytes=QJsonDocument(metadata).toJson(QJsonDocument::Indented);
    if(!metadata_file.open(QIODevice::WriteOnly)||
            metadata_file.write(bytes)!=bytes.size()||!metadata_file.commit())
        return QStringLiteral("could not save capture metadata: ")+
            metadata_file.fileName();
    return {};
}

}

int verify_part_dialog_layout(QApplication& application, QWidget& parent) {
    using namespace zima;
    const auto root=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    const auto capture_directory=qEnvironmentVariable("ZIMA_CAPTURE_GUIDE_DIALOGS");
    if(!capture_directory.isEmpty()&&!QDir::isAbsolutePath(capture_directory)) {
        std::cerr<<"ZIMA_CAPTURE_GUIDE_DIALOGS requires an absolute output directory\n";
        return 1;
    }
    QTemporaryDir temporary;
    const auto flush=[&]{for(int i=0;i<12;++i)application.processEvents();};
    int failures=0, count=0;
    for(const QString language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
        const auto language_filter=qEnvironmentVariable("ZIMA_VERIFY_DIALOG_LANGUAGE");
        if(!language_filter.isEmpty()&&language!=language_filter)continue;
        QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
        config.setValue("Application/Language",language);
        if(!capture_directory.isEmpty()) {
            config.setValue("Application/Theme","dark");
            config.setValue("Application/UseISOFont",false);
        }
        const auto theme=qEnvironmentVariable("ZIMA_VERIFY_DIALOG_THEME");
        if(theme=="light"||theme=="dark")config.setValue("Application/Theme",theme);
        config.setValue("Paths/Localization",QString::fromStdString((root/"config/localization").generic_string()));config.sync();
        auto settings=app::ApplicationSettings::load(temporary.path());
        app::apply_application_translations(application,settings);app::apply_application_font(application,settings);
        app::apply_application_appearance(application,settings);
        for(const QSize available:{QSize(900,650),QSize(1366,768),QSize(1920,1080)}) {
            parent.resize(available);flush();
            const auto check=[&](ui::PropertiesSubWindow* raw,const QString& name) {
                std::unique_ptr<ui::PropertiesSubWindow> dialog(raw);dialog->setAttribute(Qt::WA_DeleteOnClose,false);
                const auto dialog_filter=qEnvironmentVariable("ZIMA_VERIFY_DIALOG_FILTER");
                if(!dialog_filter.isEmpty()&&!name.contains(dialog_filter))return;
                dialog->show();flush();++count;
                QStringList errors;
                if(auto* row=dialog->findChild<QHBoxLayout*>("containerPlacementActionRow")) {
                    const auto check_row=[&] {
                        int width=-1,right=-1,gap=-1;
                        for(int i=0;i<row->count();++i)if(auto* button=qobject_cast<QPushButton*>(row->itemAt(i)->widget())) {
                            if(width>=0&&std::abs(button->width()-width)>1)errors<<"placement action widths differ";
                            if(right>=0) {
                                const int current=button->geometry().left()-right-1;
                                if(gap>=0&&std::abs(current-gap)>1)errors<<"placement action spacing differs";
                                gap=current;
                            }
                            width=button->width();right=button->geometry().right();
                        }
                    };
                    check_row();const auto size=dialog->size();
                    dialog->resize(std::min(available.width(),size.width()+160),size.height());flush();check_row();
                    dialog->resize(size);flush();
                }
                for(auto* scroll:dialog->findChildren<QScrollArea*>())
                    if(scroll->isVisible()&&scroll->verticalScrollBar()->maximum()>0&&dialog->height()<available.height()-30)
                        errors<<scroll->objectName()+": initial command height hides content while parent space is available";
                if(auto* toggle=dialog->findChild<QPushButton*>("numericPlacementToggle");toggle&&toggle->isVisible()) {
                    auto* beside=dialog->findChild<QPushButton*>("containerOrientationRotateButton");
                    if(!beside)beside=dialog->findChild<QPushButton*>("componentDefaultOriginButton");
                    if(beside&&beside->isVisible()&&std::abs(
                            toggle->mapTo(dialog.get(),toggle->rect().center()).y()-
                            beside->mapTo(dialog.get(),beside->rect().center()).y())>1)
                        errors<<"numeric disclosure occupies a separate action row";
                    if(beside&&beside->objectName()=="containerOrientationRotateButton"&&
                            (dialog->isRightToLeft()
                                ? toggle->mapTo(dialog.get(),QPoint(toggle->width(),0)).x()>=beside->mapTo(dialog.get(),QPoint{}).x()
                                : toggle->mapTo(dialog.get(),QPoint{}).x()<=beside->mapTo(dialog.get(),QPoint(beside->width(),0)).x()))
                        errors<<"numeric disclosure is not after quarter-turn rotation";
                    if(auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");table&&
                            toggle->mapTo(dialog.get(),QPoint{}).y()<=
                            table->mapTo(dialog.get(),QPoint(0,table->height())).y())
                        errors<<"component placement actions are not below the reference table";
                    const int collapsed_height=dialog->height();
                    const int collapsed_width=dialog->width();
                    if(toggle->isChecked())errors<<"numeric placement initially expanded";
                    toggle->click();flush();
                    auto* numeric=dialog->findChild<QWidget*>("containerPlacementNumericPanel");
                    if(!numeric)numeric=dialog->findChild<QWidget*>("componentPlacementNumericPanel");
                    if(!numeric||!numeric->isVisible())errors<<"numeric placement did not expand";
                    if(auto* scroll=dialog->findChild<QScrollArea*>("propertiesContentScrollArea");
                            scroll&&scroll->verticalScrollBar()->maximum()>0&&dialog->height()<available.height()-30)
                        errors<<QString("expanded numeric placement scrolls despite available parent height (height %1, hint %2, range %3, width %4, viewport %5x%6, content %7x%8, hfw %9/%10, minimum %11)")
                            .arg(dialog->height()).arg(dialog->sizeHint().height()).arg(scroll->verticalScrollBar()->maximum())
                            .arg(dialog->width()).arg(scroll->viewport()->width()).arg(scroll->viewport()->height())
                            .arg(scroll->widget()->width()).arg(scroll->widget()->height())
                            .arg(dialog->content_layout()->heightForWidth(scroll->viewport()->width()))
                            .arg(dialog->content_layout()->heightForWidth(scroll->width()))
                            .arg(dialog->content_layout()->minimumSize().height());
                    toggle->click();flush();
                    if(numeric&&!numeric->isHidden())errors<<"numeric placement did not collapse";
                    // Revealing the three numeric columns may widen a small
                    // form. At that width wrapped notes legitimately use fewer
                    // lines; verify exact height restoration at a stable width.
                    if(dialog->width()==collapsed_width&&dialog->height()!=collapsed_height)errors<<QString("collapsing numeric placement did not restore natural height (%1x%2 -> %3x%4, hint %5)")
                        .arg(collapsed_width).arg(collapsed_height).arg(dialog->width()).arg(dialog->height()).arg(dialog->sizeHint().height());
                    const auto settled=dialog->size();
                    toggle->click();flush();toggle->click();flush();
                    if(dialog->size()!=settled)errors<<"repeated disclosure did not restore the settled form size";
                }
                if(name=="default-extrusion") {
                    const auto settled=dialog->size();
                    const auto message=QString(12,QChar(' ')).replace(" ",
                        QStringLiteral("A long submission failure must remain readable beside the confirmation controls. "));
                    dialog->show_submission_error(message);flush();
                    auto* error=dialog->findChild<QLabel*>("propertiesSubmitError");
                    if(!error||!error->isVisible()||error->height()<error->heightForWidth(error->width()))
                        errors<<"wrapped submission error is clipped";
                    dialog->show_submission_error({});flush();
                    if(dialog->size()!=settled)errors<<"clearing a submission error did not restore the form size";
                }
                std::vector<std::pair<QWidget*,int>> anchored;
                for(auto* field:dialog->findChildren<QTableWidget*>())if(field->isVisible())
                    anchored.emplace_back(field,field->mapTo(dialog.get(),QPoint{}).y());
                const auto original_size=dialog->size();
                std::vector<std::pair<QAbstractItemView*,int>> expanding;
                if(dialog->property("expandBottomTable").toBool())
                    // Sweep's expanding profile table is inside its options
                    // panel. The direct child is the intentionally fixed
                    // point table, so include nested editable tables too.
                    for(auto* view:dialog->findChildren<QTableWidget*>())
                        if(view->isVisible()&&view->maximumHeight()>view->minimumHeight())
                            expanding.emplace_back(view,view->height());
                dialog->resize(dialog->width(),std::min(available.height(),dialog->height()+100));flush();
                for(const auto& [field,y]:anchored) {
                    int preceding_growth{};
                    for(const auto& [view,height]:expanding)
                        if(view!=field&&view->mapTo(dialog.get(),QPoint{}).y()<field->mapTo(dialog.get(),QPoint{}).y())
                            preceding_growth+=view->height()-height;
                    if(field->mapTo(dialog.get(),QPoint{}).y()!=y+preceding_growth)
                        errors<<field->objectName()+QString(": fields moved vertically on resize (%1 -> %2, expected table growth %3, height %4 -> %5)").arg(y).arg(field->mapTo(dialog.get(),QPoint{}).y()).arg(preceding_growth).arg(original_size.height()).arg(dialog->height());
                }
                const auto growth=dialog->height()-original_size.height();
                if(growth>10&&!expanding.empty()) {
                    int gained=0;for(const auto& [view,height]:expanding)gained+=view->height()-height;
                    if(gained<growth/2)errors<<"extra window height did not reach the reference table";
                }
                dialog->resize(original_size);flush();
                if(name=="revolution"&&available.width()<=1366) {
                    auto* scroll=dialog->findChild<QScrollArea*>("propertiesContentScrollArea");
                    if(!scroll)errors<<"properties content viewport is missing";
                    else if(scroll->verticalScrollBar()->maximum()>0) {
                        const auto confirmation=dialog->buttons()->mapTo(dialog.get(),QPoint{});
                        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());flush();
                        if(dialog->buttons()->mapTo(dialog.get(),QPoint{})!=confirmation)errors<<"scrolling moved confirmation controls";
                        scroll->verticalScrollBar()->setValue(0);flush();
                    }
                }
                auto* status=dialog->findChild<QLabel*>("containerPlacementStatusLabel");
                auto* dof=dialog->findChild<QLabel*>("containerPlacementDofLabel");
                if(status&&dof&&status->isVisible()&&dof->isVisible()&&
                    std::abs(status->mapTo(dialog.get(),status->rect().center()).y()-dof->mapTo(dialog.get(),dof->rect().center()).y())>1)
                    errors<<"placement status is not beside degrees of freedom";
                if(name=="body") {
                    auto* active=dialog->findChild<QCheckBox*>("bodyActive");
                    auto* visible=dialog->findChild<QCheckBox*>("bodyVisible");
                    if(!active||!visible||active->parentWidget()!=visible->parentWidget()||
                            std::abs(active->mapTo(dialog.get(),active->rect().center()).y()-
                                visible->mapTo(dialog.get(),visible->rect().center()).y())>1||
                            (dialog->isRightToLeft()?-1:1)*active->mapTo(dialog.get(),active->rect().center()).x()>=
                                (dialog->isRightToLeft()?-1:1)*visible->mapTo(dialog.get(),visible->rect().center()).x())
                        errors<<"Active Body and Visible are not beside each other";
                }
                if(name=="holes") {
                    auto* plane=dialog->findChild<QGroupBox*>("holesPlaneGroup");
                    auto* sketch_group=dialog->findChild<QGroupBox*>("holesSketchGroup");
                    auto* sketch=dialog->findChild<QPushButton*>("sketchOpenButton");
                    auto* selector=dialog->findChild<QWidget*>("sketchPlaneSelector");
                    auto* offset=dialog->findChild<QDoubleSpinBox*>("sketchPlaneOffset");
                    const auto mapped=[&](const QWidget* widget) {
                        return QRect(widget->mapTo(dialog.get(),QPoint{}),widget->size());
                    };
                    if(!plane||!sketch_group||!sketch||!selector||!offset||
                            sketch->parentWidget()!=sketch_group||
                            mapped(plane).top()!=mapped(sketch_group).top()||
                            mapped(plane).height()!=mapped(sketch_group).height()||
                            (dialog->isRightToLeft()?mapped(sketch_group).right()>=mapped(plane).left():
                                mapped(plane).right()>=mapped(sketch_group).left())||
                            sketch->height()<mapped(offset).bottom()-mapped(selector).top()||
                            sketch->icon().isNull())
                        errors<<"Holes Plane/Sketch groups do not match the two-row Feature layout";
                }
                if(name=="flat"||name=="line-bend"||name=="sheet-cut") {
                    const bool primitive=name=="sheet-cut";
                    auto* sketch=dialog->findChild<QPushButton*>(
                        primitive?"primitiveOwnSketchButton":
                            "sketchOpenButton");
                    auto* plane=dialog->findChild<QWidget*>(
                        primitive?"profilePlaneSelector":
                            "sketchPlaneSelector");
                    auto* view=dialog->findChild<QTableWidget*>(
                        primitive?"profilePlaneView":"sketchPlaneView");
                    const auto mapped=[&](const QWidget* widget) {
                        return QRect(widget->mapTo(dialog.get(),QPoint{}),
                            widget->size());
                    };
                    if(!sketch||!plane||!view||
                            sketch->parentWidget()!=plane||
                            (dialog->isRightToLeft()?mapped(view).left()<=mapped(sketch).right():mapped(view).right()>=mapped(sketch).left())||
                            mapped(view).intersects(mapped(sketch)))
                        errors<<name+
                            ": Sketch is not placed after the View work-plane field";
                }
                if(name.startsWith("sheet-profile")) {
                    auto* profile_scroll=dialog->findChild<QScrollArea*>(
                        "sheetProfileWidthScroll");
                    auto* options=dialog->findChild<QWidget*>(
                        "featureExtentOptions");
                    auto* side_mode=dialog->findChild<QComboBox*>(
                        "featureSideMode0");
                    auto* side=qobject_cast<QGroupBox*>(
                        side_mode?side_mode->parentWidget():nullptr);
                    auto* thickness=dialog->findChild<QDoubleSpinBox*>(
                        "sheetProfileThickness");
                    auto* sketch=dialog->findChild<QPushButton*>(
                        "sketchOpenButton");
                    auto* plane=dialog->findChild<QWidget*>(
                        "sketchPlaneSelector");
                    const auto mapped=[&](const QWidget* widget) {
                        return QRect(widget->mapTo(dialog.get(),QPoint{}),
                            widget->size());
                    };
                    if(!profile_scroll||!options||!side||!thickness||
                            !sketch||!plane||sketch->parentWidget()!=plane||
                            mapped(thickness).bottom()>=
                                mapped(profile_scroll).top()||
                            mapped(options).bottom()>=mapped(side).top())
                        errors<<"Sheet Profile rows overlap or are out of order";
                    for(const auto* object:{"featureType","featureOriginAxis",
                            "featureCentroidAxis",
                            "featureIndividualCentroidAxes"})
                        if(auto* control=dialog->findChild<QWidget*>(object);
                                !control||control->isVisible())
                            errors<<QString(object)+
                                ": extent-only control is visible";
                    if(name.endsWith("up-to")) {
                        auto* targets=dialog->findChild<QTableWidget*>(
                            "featureSideTargets0");
                        if(!targets||!targets->isVisible()||
                                !mapped(side).contains(mapped(targets)))
                            errors<<"Sheet Profile Up To table is clipped";
                    }
                    if(options) {
                        const auto controls=options->findChildren<QWidget*>(
                            QString{},Qt::FindDirectChildrenOnly);
                        for(int first=0;first<controls.size();++first)
                            if(controls[first]->isVisible())
                                for(int second=first+1;
                                        second<controls.size();++second)
                                    if(controls[second]->isVisible()&&
                                            controls[first]->geometry().intersects(
                                                controls[second]->geometry()))
                                        errors<<"Sheet Profile direction controls overlap";
                    }
                }
                if(!parent.rect().contains(dialog->geometry()))errors<<"window exceeds parent";
                for(auto* widget:dialog->findChildren<QWidget*>()) {
                    if(!widget->isVisible() || !widget->parentWidget())continue;
                    const bool editor=qobject_cast<QAbstractSpinBox*>(widget)||qobject_cast<QLineEdit*>(widget)||
                        qobject_cast<QComboBox*>(widget)||qobject_cast<QAbstractButton*>(widget);
                    if(qobject_cast<QAbstractSpinBox*>(widget)&&widget->height()<widget->minimumSizeHint().height())
                        errors<<widget->objectName()+QString(": numeric editor height %1 is below its minimum hint %2").arg(widget->height()).arg(widget->minimumSizeHint().height());
                    if(auto* spin=qobject_cast<QAbstractSpinBox*>(widget))if(auto* edit=spin->findChild<QLineEdit*>()) {
                        const auto margins=edit->textMargins();
                        const int text_height=edit->contentsRect().height()-margins.top()-margins.bottom();
                        // The font line box includes unused leading; Qt's
                        // native editor can be one pixel shorter without
                        // clipping any glyph. Check actual numeric/unit ink.
                        const int ink_height=edit->fontMetrics().tightBoundingRect(QStringLiteral("0123456789+-.,eE")+edit->text()).height();
                        if(text_height<ink_height)errors<<widget->objectName()+
                            QString(": numeric text height %1 clips glyph height %2").arg(text_height).arg(ink_height);
                    }
                    auto* owner=widget->parentWidget();
                    const bool viewport=owner->parentWidget()&&qobject_cast<QAbstractScrollArea*>(owner->parentWidget());
                    if(editor&&!viewport&&!owner->rect().contains(widget->geometry()))
                        errors<<widget->objectName()+": editor exceeds its container";
                }
                for(auto* table:dialog->findChildren<QTableWidget*>())if(table->isVisible())
                    for(int row=0;row<table->rowCount();++row)for(int col=0;col<table->columnCount();++col)
                        if(auto* widget=table->cellWidget(row,col);widget&&widget->isVisible()) {
                            const auto cell=table->visualRect(table->model()->index(row,col));
                            if(widget->width()>cell.width()+1||widget->height()>cell.height()+1)
                                errors<<table->objectName()+": cell overflow";
                        }
                if(!dialog->rect().contains(QRect(dialog->buttons()->mapTo(dialog.get(),QPoint()),dialog->buttons()->size())))
                    errors<<"confirmation buttons outside window";
                errors.removeDuplicates();
                if(!errors.empty()) {
                    ++failures;std::cerr<<language.toStdString()<<" "<<available.width()<<" "<<name.toStdString()<<": "<<errors.join(", ").toStdString()<<'\n';
                }
                if(!errors.empty()||(language=="cs"&&name.startsWith("default-"))||name=="sweep2d"||name=="shaft-thread"||name=="fillet"||name=="chamfer"||name=="shell"||dialog->findChild<QTableWidget*>("curve3DPoints")) {
                    const auto output=root/"build/dialog-layout";std::filesystem::create_directories(output);
                    dialog->grab().save(QString::fromStdString(output.generic_string())+"/"+language+"-"+name+"-"+QString::number(available.width())+".png");
                }
                if(!capture_directory.isEmpty()&&available==QSize(1920,1080)) {
                    const auto error=capture_guide_dialog(*dialog,capture_directory,
                        language,name,available,errors);
                    if(!error.isEmpty()) {
                        ++failures;
                        std::cerr<<language.toStdString()<<" "<<name.toStdString()
                            <<": "<<error.toStdString()<<'\n';
                    }
                }
                dialog->hide();
            };
            using Part=document::PartDocument;
            assembly::PartOccurrence component;component.name="Source";
            component.placement={12.25,-3.5,7.125,15.,-20.,35.};
            check(new app::ComponentPropertiesDialog(component,[](auto){},&parent),"component");
            document::BodyProperties measurement;measurement.name="Surface";
            measurement.area=300;measurement.surface_centroid=kernel::Vec3{1,2,3};
            check(new app::MassPropertiesDialog(measurement,{{"Length","mm"},{"Mass","kg"}},"Surface",
                [](auto){},[](auto){},&parent),"body-measurement");
            sketcher::SketchDimension sketch_dimension{"units",sketcher::DimensionKind::Distance,"first","second",10};
            check(new app::SketchDimensionPropertiesDialog(sketch_dimension,sketcher::SketchPlane::XY,true,
                [](auto){},&parent),"sketch-dimension");
            drawing::DrawingDimension drawing_dimension;
            check(new app::DrawingDimensionDialog(drawing_dimension,false,
                [](const auto&)->const drawing::DrawingView*{return nullptr;},[](auto){},&parent),"drawing-dimension");
            for(bool revolve:{false,true}) {
                auto feature=Part::create_feature_container("profile");
                for(auto& side:feature.feature.sides)
                    side.operation=revolve?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
                check(new app::PrimitivePropertiesDialog(feature,false,true,[](auto){},&parent),revolve?"default-revolution":"default-extrusion");
            }
            const std::array factories{&Part::create_hole_container,&Part::create_thread_container,&Part::create_drill_point_container,&Part::create_twisted_sheet_container};
            for(const auto factory:factories) {
                auto feature=factory();check(new app::PrimitivePropertiesDialog(feature,false,true,[](auto){},&parent),QString::number(static_cast<int>(feature.feature_kind)));
            }
            for(bool revolve:{false,true}) {
                auto feature=revolve?Part::create_revolution_container("profile"):Part::create_extrusion_container("profile");
                check(new app::PrimitivePropertiesDialog(feature,false,true,[](auto){},&parent),revolve?"revolution":"extrusion");
            }
            auto sheet_cut=Part::create_extrusion_container("profile");
            sheet_cut.extrusion.sheet_cut=true;
            sheet_cut.combine_mode=document::CombineMode::Subtract;
            check(new app::PrimitivePropertiesDialog(sheet_cut,false,true,
                [](auto){},&parent),"sheet-cut");
            check(new app::PrimitivePropertiesDialog(Part::create_shell_container(),false,true,[](auto){},&parent),"shell");
            auto skin=Part::create_shell_container();skin.shell.thickness=0.;skin.name="Surfaces from solid";
            check(new app::PrimitivePropertiesDialog(skin,false,true,[](auto){},&parent),"surface-from-solid");
            auto form=document::create_sheet_form();
            form.sheet_form=document::copy_sheet_form_definition(document::read_sheet_form_definition(
                root/"config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/VentilationWindow.prtz"));
            check(new app::PrimitivePropertiesDialog(form,false,true,[](auto){},&parent),"form");
            check(new app::GeneralSurfaceDialog(document::create_general_surface(),[](auto){},&parent),"general-surface");
            check(new app::BoundarySurfaceDialog(document::create_boundary_surface(),[](auto){},&parent),"fill-surface");
            check(new app::SurfaceThickenDialog(document::create_surface_thicken(),[](auto){},&parent),"thicken-surface");
            check(new app::SurfaceSewingDialog(document::create_surface_sewing(),[](auto){},&parent),"sew-surfaces");
            check(new app::SurfaceIntersectionDialog(document::create_surface_intersection(),[](auto){},&parent),"surface-intersection");
            check(new app::SurfaceTrimDialog(document::create_surface_trim(),[](auto){},&parent),"trim-surface");
            for(auto kind:{document::FeatureKind::Fillet,document::FeatureKind::Chamfer}) {
                auto feature=Part::create_twisted_sheet_container();feature.feature_kind=kind;
                check(new app::PrimitivePropertiesDialog(feature,false,true,[](auto){},&parent),kind==document::FeatureKind::Fillet?"fillet":"chamfer");
            }
            for(auto kind:{document::ConstructionKind::Point,document::ConstructionKind::Axis,document::ConstructionKind::Plane,document::ConstructionKind::Curve3D}) {
                auto feature=Part::create_construction(kind);
                if(kind==document::ConstructionKind::Curve3D) {
                    feature.curve_type=document::Curve3DType::Polyline;
                    for(int i=0;i<3;++i) {
                        auto point=Part::create_construction(document::ConstructionKind::Point);
                        point.origin={double(i)*10,0,0};point.curve_tangent_enabled=true;
                        point.curve_tangent=document::Curve3DTangentMode::PositiveX;
                        feature.curve_points.push_back(point);
                    }
                }
                check(new app::ConstructionPropertiesDialog(feature,false,[](auto){},&parent),"construction"+QString::number(static_cast<int>(kind)));
            }
            check(new app::ConstructionPropertiesDialog(Part::create_sweep3d_container(),false,true,[](auto){},&parent),"sweep3d");
            auto* sweep=new app::Sweep2DDialog(Part::create_sweep2d_container(),[](auto){},&parent);
            auto path=sketcher::Sketch::from_serialized(sweep->pending.sweep2d.path_sketch);
            auto invalid_path=path;static_cast<void>(invalid_path.add_segment(10,0,40,0));
            static_cast<void>(invalid_path.add_segment(50,10,70,10));
            sweep->set_sketch(0,invalid_path);sweep->set_status("preview status");
            const auto error_prefix=settings.qt_translations.value("Dráha není platná: %1").section("%1",0,0);
            bool explained=false;for(auto* label:sweep->findChildren<QLabel*>())
                if(!error_prefix.isEmpty()&&label->text().startsWith(error_prefix))explained=true;
            if(!explained){++failures;std::cerr<<"Invalid Sweep path did not retain its localized error\n";}
            static_cast<void>(path.add_segment(0,0,40,0));sweep->set_sketch(0,path);
            for(auto* label:sweep->findChildren<QLabel*>())if(!error_prefix.isEmpty()&&label->text().startsWith(error_prefix)) {
                ++failures;std::cerr<<"Valid Sweep path retained its previous error\n";
            }
            check(sweep,"sweep2d");
            check(new app::HelicalSweepDialog(Part::create_helical_sweep_container(),[](auto){},&parent),"helix");
            check(new app::ShaftThreadDialog(Part::create_shaft_thread_container(),[](auto){},&parent),"shaft-thread");
            check(new app::SketchPropertiesDialog(sketcher::Sketch::create_default(),{},false,{},[](auto,auto,auto){},&parent),"sketch");
            check(new app::BodyPropertiesDialog({},true,[](auto,auto){},&parent),"body");
            check(new app::BodyBooleanPropertiesDialog({},{{"first","First"},{"second","Second"}},[](auto){},&parent),"boolean");
            auto revolved_sheet=Part::create_revolution_container("profile");revolved_sheet.revolution.sheet_metal=true;
            check(new app::PrimitivePropertiesDialog(revolved_sheet,false,true,[](auto){},&parent),"revolved-sheet");
            auto section=document::create_section();
            check(new app::SectionPropertiesDialog(&parent,section,[](auto){return true;},[]{}),"section");
            for(int mode=0;mode<3;++mode) {
                const bool pattern=mode>0;
                document::DerivedCopyParameters parameters;
                if(pattern){parameters.pattern.emplace();parameters.pattern->circular=mode==2;}
                check(new app::DerivedCopyDialog(Part::create_twisted_sheet_container(),parameters,[](auto,auto){},&parent),mode==0?"mirror":mode==1?"linear-pattern":"circular-pattern");
            }
            for(int mode=0;mode<4;++mode) {
                std::set<std::string> locks;
                auto sketch=sketcher::Sketch::create_default();
                if(mode==1)document::initialize_bend_start_profile(sketch,40);
                auto* dialog=new app::SketchPropertiesDialog(sketch,{},false,{},[](auto,auto,auto){},&parent);
                if(mode==0)dialog->set_holes_mode(5,locks,[](double){},[]{});
                if(mode==1)dialog->set_bend_mode({}, {},locks,[](auto){},[]{});
                if(mode==2)dialog->set_flat_mode({}, {},locks,[](auto){},[]{});
                if(mode==3)dialog->set_line_bend_mode({}, {},locks,
                    [](auto){},[]{});
                check(dialog,mode==0?"holes":mode==1?"bend":
                    mode==2?"flat":"line-bend");
            }
            for(bool up_to:{false,true}) {
                auto route=sketcher::Sketch::create_default();
                auto profile=Part::create_sheet_profile_container(route.id);
                profile.sheet_profile.width.sides[0].extrusion_extent=
                    up_to?document::EndCondition::UpTo:
                        document::EndCondition::Length;
                std::set<std::string> locks;
                auto* dialog=new app::SketchPropertiesDialog(route,{},false,{},
                    [](auto,auto,auto){},&parent);
                dialog->set_sheet_profile_mode(profile.sheet_profile,{},locks,
                    [](auto){},[]{});
                check(dialog,up_to?"sheet-profile-up-to":
                    "sheet-profile-length");
            }
            for(bool unbend:{false,true}) {
                auto feature=Part::create_sketch_container();
                feature.feature_kind=unbend?document::FeatureKind::Unbend:document::FeatureKind::BendBack;
                check(new app::SheetStateDialog(feature,{},[](auto){},&parent),unbend?"unbend":"bend-back");
            }
        }
    }
    std::cout<<count<<" Part dialog/language/window-size combinations; failures="<<failures<<'\n';
    return failures?1:0;
}
