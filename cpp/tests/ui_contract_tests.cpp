#include <limits>
#include <zima/ui/numeric_placement_toggle.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/fem_presentation.hpp>
#include <zima/document/sheet_profile.hpp>
#include "table_entry.hpp"
#include "shaft_thread_dialog.hpp"
#include "sweep2d_dialog.hpp"
#include "helical_sweep_dialog.hpp"
#include "loft_dialog.hpp"
#include "application_settings.hpp"
#include <QFontMetricsF>
#include <QFontDatabase>
#include <QPainterPath>
#include "shaft_thread_preview.hpp"
#include <QPointer>
#include "sketch_constraints_dialog.hpp"
#include "primitive_properties_dialog.hpp"
#include "construction_properties_dialog.hpp"
#include "component_properties_dialog.hpp"
#include "sketch_properties_dialog.hpp"
#include "sketch_dimension_properties_dialog.hpp"
#include "sketch_text_properties_dialog.hpp"
#include "file_dialog.hpp"
#include "document_tools_dialogs.hpp"
#include "construction_reference_candidate_policy.hpp"
#include <zima/document/sheet_transition.hpp>
#include "extrusion_dimension_policy.hpp"
#include "opening_dimension_policy.hpp"
#include "reference_tree_policy.hpp"
#include "part_reference_index.hpp"
#include "reference_display.hpp"
#include <zima/ui/container_placement_section.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include "tree_reference_state.hpp"
#include "history_tree_widget.hpp"
#include <zima/workspace/history_policy.hpp>
#include <zima/document/sketch_placement.hpp>
#include "resource_icon.hpp"
#include "command_button_paint.hpp"
#include "tool_button_style.hpp"
#include "../common/interaction_colors.hpp"

#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/view_theme.hpp>
#include <zima/kernel/mirror_geometry.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <nlohmann/json.hpp>
#include <zima/ui/reference_cell.hpp>

#include <QAction>
#include <QApplication>
#include "command_feedback.hpp"
#include <QAbstractProxyModel>
#include <QAbstractItemView>
#include <QDialogButtonBox>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include <QDoubleSpinBox>
#include <QStyleOptionSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QListWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QShortcut>
#include <QTimer>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QWidget>
#include <QWheelEvent>
#include <QVBoxLayout>

#include <chrono>
#include <cmath>
#include <QQuaternion>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool widget_contains_azure(QWidget& widget) {
    const auto image=widget.grab().toImage();
    const QColor expected("#00D1FF");
    int pixels{};
    for(int y=0;y<image.height();++y)
        for(int x=0;x<image.width();++x) {
            const auto color=image.pixelColor(x,y);
            if(std::abs(color.red()-expected.red())<=8&&
                    std::abs(color.green()-expected.green())<=8&&
                    std::abs(color.blue()-expected.blue())<=8)
                ++pixels;
        }
    return pixels>image.width()*image.height()/5;
}

void verify_sketch_constraint_active_buttons(QApplication& application,
    QWidget& parent) {
    using namespace zima::app;
    using K=zima::sketcher::ConstraintKind;
    for(const auto& theme:{QStringLiteral("light"),QStringLiteral("dark"),
            QStringLiteral("light")}) {
        ApplicationSettings appearance;appearance.theme=theme;
        apply_application_appearance(application,appearance);
        SketchInferenceSettings settings;
        QAction horizontal(QObject::tr("Vodorovnost"),&parent);
        horizontal.setObjectName("activeHorizontal");
        int manual{};
        QObject::connect(&horizontal,&QAction::triggered,&parent,[&]{++manual;});
        auto* dialog=new SketchConstraintsDialog(settings,
            {{K::Horizontal,&horizontal}},[](auto){},&parent);
        dialog->show();application.processEvents();
        auto* automatic=dialog->findChild<QPushButton*>(
            "activeHorizontalAutomatic");
        auto* choose=dialog->findChild<QPushButton*>(
            "activeHorizontalChoose");
        require(automatic&&choose&&automatic->isChecked()&&
                widget_contains_azure(*automatic)&&
                !widget_contains_azure(*choose),
            "Enabled automatic constraint is not visibly azure");
        choose->click();application.processEvents();
        require(manual==1&&choose->isChecked()&&
                widget_contains_azure(*choose)&&
                widget_contains_azure(*automatic),
            "Active manual constraint is not visibly azure");
        dialog->clear_active_choice();application.processEvents();
        require(!choose->isChecked()&&!widget_contains_azure(*choose)&&
                widget_contains_azure(*automatic),
            "Cleared manual constraint retained the active colour");
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
    }
    std::cout<<"Sketch constraint buttons: automatic and manual active states are azure in Light/Dark/Light\n";
}

int pixels_near(const QImage& image,const QColor& expected,
        const QRect& area = {}) {
    const auto bounds=area.isValid()?area.intersected(image.rect()):image.rect();
    int result{};
    for(int y=bounds.top();y<=bounds.bottom();++y)
        for(int x=bounds.left();x<=bounds.right();++x) {
            const auto color=image.pixelColor(x,y);
            if(color.alpha()>96&&
               std::abs(color.red()-expected.red())<=18&&
               std::abs(color.green()-expected.green())<=18&&
               std::abs(color.blue()-expected.blue())<=18)
                ++result;
        }
    return result;
}

void verify_sketch_reference_icons(QApplication& application) {
    using namespace zima::app;
    const QColor reference_points("#AD6E2E");
    const QColor outline("#FFFFFF");
    for(const auto& theme:{QStringLiteral("light"),QStringLiteral("dark"),
            QStringLiteral("light")}) {
        ApplicationSettings appearance;appearance.theme=theme;
        apply_application_appearance(application,appearance);
        const auto neutral=application.palette().color(QPalette::WindowText);
        const auto rendered=[&](const char* name) {
            const auto image=resource_icon(name).pixmap(
                48,48,QIcon::Normal,QIcon::Off).toImage();
            require(!image.isNull(),"Sketch reference icon did not render");
            return image;
        };
        const auto reference=rendered("sketch-reference");
        for(const auto* name:{"helical-right","helical-left","direction-first","direction-second","direction-symmetric"}) {
            const auto icon=rendered(name);
            require(pixels_near(icon,neutral)>30,"Direction icon did not follow the current theme");
            const auto capture=qEnvironmentVariable("ZIMA_VERIFY_ICON_CAPTURE");
            if(!capture.isEmpty()) {
                QImage visible(icon.size(),QImage::Format_ARGB32);
                visible.fill(application.palette().color(QPalette::Window));
                {QPainter painter(&visible);painter.drawImage(0,0,icon);}
                require(visible.save(capture+"/"+name+"-"+theme+".png"),"Cannot save direction icon verification image");
            }
        }
        for(const auto* name:{"import-step","import-iges","import-stl","import-dxf","geometry"}) {
            const auto imported=rendered(name);
            require(pixels_near(imported,neutral)>30,
                "Import format/content outline did not follow the current theme");
            if(std::string_view(name)!="geometry")require(pixels_near(imported,QColor("#00BDEB"))>12,
                "Import format badge lost its azure color");
            const auto capture=qEnvironmentVariable("ZIMA_VERIFY_ICON_CAPTURE");
            if(!capture.isEmpty()) {
                QImage visible(imported.size(),QImage::Format_ARGB32);
                visible.fill(application.palette().color(QPalette::Window));
                {QPainter painter(&visible);painter.drawImage(0,0,imported);}
                require(visible.save(capture+"/"+name+"-"+theme+".png"),"Cannot save import icon verification image");
            }
        }
        const auto helix_curve=rendered("helical-curve");
        const auto helix_sweep=rendered("helical-sweep");
        require(pixels_near(helix_curve,neutral)>50&&pixels_near(helix_sweep,QColor("#00D1FF"))>50,
            "Helical Curve/Sweep icons lost their neutral/azure colors");
        for(int y=0;y<helix_curve.height();++y)for(int x=0;x<helix_curve.width();++x)
            require(helix_curve.pixelColor(x,y).alpha()==helix_sweep.pixelColor(x,y).alpha(),
                "Helical Curve and Sweep icons have different shapes");
        require(pixels_near(reference,reference_points)>60,
            "Sketch reference icon is not entirely brown");
        const auto reference_outline=rendered("sketch-reference-outline");
        require(pixels_near(reference_outline,reference_points)>40&&
                pixels_near(reference_outline,outline)>20&&
                pixels_near(reference_outline,reference_points,
                    QRect(18,18,12,12))<5&&
                pixels_near(reference_outline,outline,
                    QRect(18,18,12,12))>5,
            "Reference contour icon is not one white line with brown endpoints");
        const auto intersection=rendered("sketch-intersection");
        require(pixels_near(intersection,reference_points,
                    QRect(4,28,16,16))>8&&
                pixels_near(intersection,reference_points,
                    QRect(28,4,16,16))>8&&
                pixels_near(intersection,neutral,
                    QRect(4,4,16,16))>8&&
                pixels_near(intersection,neutral,
                    QRect(28,28,16,16))>8,
            "Intersection icon does not distinguish reference and crossing endpoints");
        const auto intersection_outline=rendered(
            "sketch-intersection-outline");
        require(pixels_near(intersection_outline,reference_points)<5&&
                pixels_near(intersection_outline,outline,
                    QRect(4,28,16,16))>8&&
                pixels_near(intersection_outline,outline,
                    QRect(28,4,16,16))>8&&
                pixels_near(intersection_outline,neutral,
                    QRect(4,4,16,16))>8&&
                pixels_near(intersection_outline,neutral,
                    QRect(28,28,16,16))>8,
            "Intersection contour icon is not the base intersection with a white line and white endpoints");
    }
    std::cout<<"Sketch reference icons: brown reference, white reference contour and white intersection contour passed Light/Dark/Light\n";
}

// Mesh interaction in this executable is driven by explicit synthetic events.
// Delayed native cursor moves after exposing a new child widget must not replace
// the tested hover between sendEvent() and its framebuffer/confirmation check.
class SyntheticViewPointer final : public QObject {
    bool eventFilter(QObject* object,QEvent* event) override {
        return event->spontaneous()&&event->type()==QEvent::MouseMove&&
            dynamic_cast<zima::viewer::MeshView*>(object);
    }
};

bool framebuffer_contains_color_near(const QImage& image,
    const QSize& logical_size, const QPointF& logical_position,
    const QColor& expected, int tolerance = 24) {
    if (image.isNull() || logical_size.isEmpty()) return false;
    const double scale_x = static_cast<double>(image.width()) /
        static_cast<double>(logical_size.width());
    const double scale_y = static_cast<double>(image.height()) /
        static_cast<double>(logical_size.height());
    const int center_x = static_cast<int>(std::lround(
        logical_position.x() * scale_x));
    const int center_y = static_cast<int>(std::lround(
        logical_position.y() * scale_y));
    const int radius_x = static_cast<int>(std::ceil(14.0 * scale_x));
    const int radius_y = static_cast<int>(std::ceil(14.0 * scale_y));
    for (int y = std::max(0, center_y - radius_y);
         y <= std::min(image.height() - 1, center_y + radius_y); ++y) {
        for (int x = std::max(0, center_x - radius_x);
             x <= std::min(image.width() - 1, center_x + radius_x); ++x) {
            const QColor actual = image.pixelColor(x, y);
            if (std::abs(actual.red() - expected.red()) <= tolerance &&
                std::abs(actual.green() - expected.green()) <= tolerance &&
                std::abs(actual.blue() - expected.blue()) <= tolerance) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace

int verify_numeric_fields(QApplication& application, QWidget& parent) {
    const auto flush=[&] { for(int i=0;i<8;++i) application.processEvents(); };
    const auto root=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    const auto directory=root/"Projects/test/numeric-fields";
    std::filesystem::create_directories(directory);
    zima::app::apply_application_font(application,zima::app::ApplicationSettings::load(QString::fromStdString(root.string())));
    parent.resize(1600,1100);
    for(int places:{3,4,6,9,12}) {
        parent.setProperty("zimaDocumentDecimalPlaces",places);
        const auto check=[&](QDialog* dialog, const char* name) {
            dialog->setLocale(QLocale(QLocale::Czech,QLocale::CzechRepublic));
            dialog->show(); flush();
            const auto fields=dialog->findChildren<QDoubleSpinBox*>();
            require(!fields.empty(),"Numeric precision fixture has no fields");
            const auto fits=[&] {
                for(auto* field:fields) if(field->isVisible()) {
                    auto* text=field->findChild<QLineEdit*>(); require(text,"Numeric editor is missing");
                    const auto margins=text->textMargins();
                    const double available=text->contentsRect().width()-margins.left()-margins.right()-4;
                    const double needed=QFontMetricsF(text->font()).horizontalAdvance(text->text());
                    QStyleOptionSpinBox option;
                    option.initFrom(field);option.frame=field->hasFrame();option.buttonSymbols=field->buttonSymbols();
                    option.stepEnabled=QAbstractSpinBox::StepUpEnabled|QAbstractSpinBox::StepDownEnabled;
                    const QRectF painted_text(text->x()+margins.left()+2,text->y(),needed,text->height());
                    const auto native_edit=field->style()->subControlRect(QStyle::CC_SpinBox,&option,QStyle::SC_SpinBoxEditField,field);
                    require(painted_text.left()>=native_edit.left() && painted_text.right()<=native_edit.right()+1,
                        "Numeric text exceeds the native style editor clip");
                    if(field->buttonSymbols()!=QAbstractSpinBox::NoButtons)
                        for(auto control:{QStyle::SC_SpinBoxUp,QStyle::SC_SpinBoxDown})
                            require(!painted_text.intersects(field->style()->subControlRect(QStyle::CC_SpinBox,&option,control,field)),
                                "Numeric text overlaps a native step button");
                    if(auto* lock=field->findChild<QWidget*>("numericValueLockButton"))
                        require(!painted_text.intersects(lock->geometry()),"Numeric text overlaps its lock button");
                    if(needed>available+0.01) {
                        std::cerr<<name<<" "<<places<<" "<<field->objectName().toStdString()<<" text="<<text->text().toStdString()
                            <<" needs="<<needed<<" available="<<available<<'\n';
                        throw std::runtime_error("Displayed numeric value is clipped");
                    }
                    // Kernel approximation tolerance supports 1e-9 mm even in
                    // documents whose ordinary dimensions display fewer places.
                    const int expected_places=field->objectName()=="sweepPrecisionTolerance"?9:places;
                    const auto shown=field->cleanText();
                    const auto decimal_position=shown.lastIndexOf(field->locale().decimalPoint());
                    const int displayed_places=decimal_position<0?0:static_cast<int>(shown.size()-decimal_position-field->locale().decimalPoint().size());
                    if(displayed_places!=expected_places) {
                        std::cerr<<name<<" "<<field->objectName().toStdString()
                            <<" displayed decimals="<<displayed_places<<" expected="<<expected_places<<'\n';
                        throw std::runtime_error("A model field ignores document decimal precision");
                    }
                    QWidget* current=field;
                    while(current && current!=dialog) {
                        if(current->parentWidget() && !current->parentWidget()->rect().contains(current->geometry())) {
                            std::cerr<<name<<" "<<places<<" "<<field->objectName().toStdString()<<" exceeds "
                                <<current->parentWidget()->metaObject()->className()<<'\n';
                            throw std::runtime_error("Numeric field extends outside its cell or properties window");
                        }
                        current=current->parentWidget();
                    }
                }
            };
            fits();
            if (places==4 || places==9)
                dialog->grab().save(QString::fromStdString((directory/(std::string(name)+"-zero-"+std::to_string(places)+".png")).string()));
            // The sizing must follow current digits, not just an all-zero initial value.
            for(auto* field:fields) if(field->isVisible()) {
                const QSignalBlocker blocker(field);
                field->setValue(std::clamp(field->minimum()<0?-123456.123456:123456.123456,field->minimum(),field->maximum()));
            }
            flush(); fits();
            if(places==4 || places==9) {
                dialog->grab().save(QString::fromStdString((directory/(std::string(name)+"-"+std::to_string(places)+".png")).string()));
                QFont larger=dialog->font();larger.setPointSizeF(larger.pointSizeF()+3);dialog->setFont(larger);flush();fits();
            }
            delete dialog; flush();
        };
        auto box=zima::document::PartDocument::create_twisted_sheet_container();
        check(new zima::app::PrimitivePropertiesDialog(box,false,false,[](auto){},&parent),"container");
        check(new zima::app::Sweep2DDialog(zima::document::PartDocument::create_sweep2d_container(),[](auto){},&parent),"sweep");
        check(new zima::app::HelicalSweepDialog(zima::document::PartDocument::create_helical_sweep_container(),[](auto){},&parent),"helix");
        check(new zima::app::ConstructionPropertiesDialog(zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point),false,[](auto){},&parent,places),"point");
        auto curve=zima::document::PartDocument::create_construction(zima::document::ConstructionKind::Curve3D);
        curve.curve_type=zima::document::Curve3DType::Polyline;
        curve.curve_rounding_enabled=true;
        for(int i=0;i<3;++i) {
            auto point=zima::document::PartDocument::create_construction(zima::document::ConstructionKind::Point);
            point.origin={double(i)*20,0,double(i%2)*10};point.curve_radius=1.23456789;
            curve.curve_points.push_back(point);
        }
        auto* curve_dialog=new zima::app::ConstructionPropertiesDialog(curve,false,[](auto){},&parent,places);
        check(curve_dialog,"curve-radius");
        zima::assembly::PartOccurrence occurrence;
        occurrence.occurrence_id="numeric-field-component";occurrence.name="Numeric field component";
        check(new zima::app::ComponentPropertiesDialog(occurrence,[](auto){},&parent),"assembly");
    }
    parent.setProperty("zimaDocumentDecimalPlaces",QVariant{});
    std::cout<<"Numeric fields fit 3/4/6/9/12 decimal places, current values, suffixes and changed fonts\n";
    return 0;
}

int verify_entry_tables(QApplication& application,QWidget& parent) {
    using namespace zima::app;
    const auto flush=[&]{for(int i=0;i<8;++i)application.processEvents();};
    ApplicationSettings settings;
    UserParameterData data;data.order={"a","b"};
    data.values["a"][""]="one";data.values["b"][""]="two";
    data.labels["b"]={{"cs","druhý"},{"en","second label"}};
    bool committed=false;UserParameterData result;
    auto* dialog=new UserParametersDialog(data,"cs",[&](auto value){committed=true;result=std::move(value);},settings,&parent);
    dialog->show();flush();
    auto* table=dialog->findChild<QTableWidget*>("documentParametersTable");
    require(table&&table->rowCount()==3,"Parameters did not offer one empty row");
    require(dialog->width()<760&&table->columnWidth(3)<=170,"Parameters name column or dialog stayed too wide");
    require(!dynamic_cast<EntryRowHeader*>(table->verticalHeader())&&table->verticalHeader()->isVisible()&&
        table->model()->headerData(0,Qt::Vertical).toString()=="1"&&table->cellWidget(0,0),"Parameters lack numbered rows and first-cell actions");
    const auto enter=[&](const QString& value,int expected_row) {
        auto* editor=qobject_cast<QLineEdit*>(application.focusWidget());
        require(editor,"Enter navigation did not leave a text editor ready");editor->setText(value);
        QKeyEvent key(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
        QApplication::sendEvent(editor,&key);flush();
        require(table->currentRow()==expected_row&&qobject_cast<QLineEdit*>(application.focusWidget()),"Enter did not move down and start editing");
        require(!committed&&dialog->isVisible(),"Enter submitted the Parameters dialog");
    };
    parent.raise();parent.activateWindow();table->setFocus();flush();
    edit_table_cell(table,0,4);flush();enter("first",1);enter("second",2);
    require(table->item(0,4)->text()=="first"&&table->item(1,4)->text()=="second","Enter lost the edited cell values");
    table->setFocus();flush();edit_table_cell(table,2,1);flush();enter("c",3);
    require(table->rowCount()==4,"Entering the offered row did not offer a fresh row");
    table->setFocus();flush();table->item(2,4)->setText("third");flush();
    auto* up=dialog->findChild<QPushButton*>("parameterMoveUp");
    auto* down=dialog->findChild<QPushButton*>("parameterMoveDown");
    const auto ordering=[&](int row){return table->cellWidget(row,5)->findChild<QCheckBox*>();};
    require(up&&down&&!up->isEnabled()&&!down->isEnabled()&&!ordering(3)->isEnabled(),
        "Parameter movement requires an explicit populated row selection");
    require(table->horizontalHeader()->visualIndex(5)<table->horizontalHeader()->visualIndex(0),
        "Parameter ordering checkbox must precede removal");
    ordering(0)->click();flush();require(!up->isEnabled()&&down->isEnabled(),"First parameter boundary is wrong");
    down->click();flush();require(table->item(1,1)->text()=="a"&&ordering(1)->isChecked(),"Parameter move lost selection identity");
    down->click();flush();require(table->item(2,1)->text()=="a"&&!down->isEnabled(),"Last parameter boundary is wrong");
    up->click();flush();up->click();flush();
    edit_table_cell(table,1,4);flush();require(ordering(0)->isChecked(),"Editing a value changed ordering selection");
    ordering(1)->click();flush();require(!ordering(0)->isChecked()&&ordering(1)->isChecked(),"Multiple parameters selected for movement");
    auto* remove=table->cellWidget(0,0)->findChild<QPushButton*>();
    require(remove&&remove->isVisible(),"Populated row has no visible red delete action");remove->click();flush();
    require(table->item(0,1)->text()=="b"&&table->rowCount()==3,"Row delete removed the wrong entry");
    require(ordering(0)->isChecked()&&!up->isEnabled(),"Deleting a preceding row lost the ordering selection");
    down->click();flush();
    require(table->item(1,1)->text()=="b"&&table->item(1,4)->text()=="second"&&ordering(1)->isChecked(),
        "Reordering changed parameter values");
    auto* language=dialog->findChild<QComboBox*>("parameterLanguage");language->setCurrentText("en");
    QMetaObject::invokeMethod(language,"activated",Qt::DirectConnection,Q_ARG(int,language->currentIndex()));flush();
    require(table->item(1,3)->text()=="second label"&&ordering(1)->isChecked(),"Language change lost reordered parameter metadata");
    up->click();flush();
    const auto directory=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"Projects/test/entry-tables";
    std::filesystem::create_directories(directory);
    dialog->grab().save(QString::fromStdString((directory/"parameters.png").string()));
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    require(committed&&result.order==std::vector<std::string>{"b","c"}&&result.flat["b"]=="second"&&result.flat["c"]=="third","Parameters OK stored an empty offered row or lost data");
    delete dialog;
    bool cancelled_commit=false;
    auto* cancelled=new UserParametersDialog(result,"en",[&](auto){cancelled_commit=true;},settings,&parent);
    cancelled->show();flush();
    auto* cancelled_table=cancelled->findChild<QTableWidget*>("documentParametersTable");
    cancelled_table->cellWidget(1,5)->findChild<QCheckBox*>()->click();
    cancelled->findChild<QPushButton*>("parameterMoveUp")->click();flush();
    require(cancelled_table->item(0,1)->text()=="c","Pending parameter reorder did not occur");
    cancelled_table->cellWidget(0,0)->findChild<QPushButton*>()->click();flush();
    require(!cancelled->findChild<QPushButton*>("parameterMoveUp")->isEnabled()&&
        !cancelled->findChild<QPushButton*>("parameterMoveDown")->isEnabled(),"Removing the selected parameter retained an ordering target");
    cancelled->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    require(!cancelled_commit,"Cancel committed reordered parameters");delete cancelled;
    auto* material=new MaterialDialog({},[](auto){},settings,&parent);material->show();flush();
    auto* materials=material->findChild<QTableWidget*>("materialTable");
    require(materials->rowCount()==1,"Material lacks its offered row");
    materials->item(0,1)->setText("DENSITY");materials->item(0,2)->setText("7.85");flush();
    require(materials->rowCount()==2,"Material did not extend after text entry");
    require(materials->cellWidget(0,0)&&materials->model()->headerData(0,Qt::Vertical).toString()=="1","Material row actions or numbering are misplaced");
    material->grab().save(QString::fromStdString((directory/"material.png").string()));
    material->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    require(!material->isVisible(),"Material tried to save the empty offered row");delete material;
    bool relations_committed=false;
    auto* relations=new RelationsDialog({{"length","10"}},"length = 20\n",[&](auto source){relations_committed=source=="length = 30\n";},settings,&parent);
    relations->show();flush();auto* relation_editor=relations->findChild<QPlainTextEdit*>("relationsEditor");
    require(relation_editor,"Relations text editor is missing");
    relation_editor->setPlainText("length = 30\n");flush();relations->grab().save(QString::fromStdString((directory/"relations.png").string()));
    relations->buttons()->button(QDialogButtonBox::Ok)->click();flush();require(relations_committed,"Relations shifted columns lost their values");delete relations;
    bool family_committed=false;std::string opened;
    auto* family=new FamilyTableDialog("generic",{},[&](auto value){family_committed=zima::document::parse_family_table(value.family_table).instances.front().name=="Variant";},settings,&parent);
    family->open_instance=[&](const auto& name){opened=name;};family->show();flush();
    auto* family_table=family->findChild<QTableWidget*>("familyTableTable");
    require(family_table->rowCount()==2&&!family_table->cellWidget(0,0)&&family_table->cellWidget(1,0),"Family generic row can be deleted or offered row lacks its first-cell action");
    family_table->item(1,1)->setText("Variant");flush();
    auto* open=family_table->verticalHeader()->findChild<QToolButton*>("tableRowOpen1");
    require(open&&open->isVisible()&&family_table->cellWidget(1,0)->findChild<QPushButton*>(),"Family Open and delete controls are not separate");
    family->grab().save(QString::fromStdString((directory/"family.png").string()));open->click();flush();
    require(family_committed&&opened=="Variant","Family header Open did not commit and open the requested row");delete family;
    std::cout<<"Entry rows, Enter-down editing, delete, blank-row persistence and compact Parameters passed\n";
    return 0;
}

int verify_sketch_line_styles(QApplication& application, QWidget& parent) {
    using namespace zima::viewer;
    for(bool dark:{false,true})
    for (int kind = 0; kind < 4; ++kind) {
        auto sketch = zima::sketcher::Sketch::create_default();
        const auto id = kind == 1 ? sketch.add_circle(0, 0, 10)
            : sketch.add_segment(-15, 0, 15, 0);
        if (kind == 2) sketch.set_segment_centerline(id, true);
        else if(kind!=3)sketch.set_geometry_construction(id, true);
        auto mesh = sketch.viewer_mesh();
        mesh.points.clear(); mesh.axes.clear(); mesh.dimensions.clear();
        MeshView view(&parent);
        auto palette=view.palette();palette.setColor(QPalette::Window,dark?QColor("#202020"):QColor("#FFFFFF"));
        view.setPalette(palette);
        const QColor role_color=kind==2?QColor("#4DD811"):QColor("#8066C2");
        view.setGeometry(0, 0, 600, 380);
        view.set_mesh(mesh);
        auto camera = view.camera_state();
        camera[0] = 1; camera[1] = camera[2] = camera[3] = 0;
        view.set_camera_state(camera);
        if(kind!=3)view.set_active_sketch_owner(sketch.id);
        view.set_selection_contract({CandidateKind::SketchSegment, CandidateKind::SketchCurve});
        view.show(); view.raise();
        application.processEvents();
        const auto idle = view.grabFramebuffer();
        if(kind!=3) {
            const auto count_colour=[&](const QImage& image,const QColor& color){
                int count=0;for(int y=10;y<image.height()-10;++y)for(int x=10;x<image.width()-10;++x) {
                    const auto p=image.pixelColor(x,y);if(std::abs(p.red()-color.red())<25&&std::abs(p.green()-color.green())<25&&std::abs(p.blue()-color.blue())<25)++count;
                }return count;
            };
            require(count_colour(idle,role_color)>80,"Active Sketch role has the wrong color");
            for(const auto& owner:{std::string{},std::string{"another-sketch"}}) {
                view.set_active_sketch_owner(owner);application.processEvents();const auto passive=view.grabFramebuffer();
                require(count_colour(passive,QColor(kind==2?"#AD6E2E":"#8066C2"))>80&&count_colour(passive,QColor("#4DD811"))==0,
                    "Finished/passive construction geometry retained active Sketch green");
            }
            auto property_mesh=mesh;
            for(auto& edge:property_mesh.edges)if(edge.construction)edge.color=role_color.name().toStdString();
            view.set_active_sketch_owner({});view.set_mesh(property_mesh);
            view.set_feature_preview_owners({sketch.id});application.processEvents();
            require(count_colour(view.grabFramebuffer(),role_color)>80,"Editing-profile preview lost its role color");
            view.set_feature_preview_owners({});view.set_mesh(mesh);
            view.set_active_sketch_owner(sketch.id);application.processEvents();
            require(count_colour(view.grabFramebuffer(),role_color)>80,"Re-entering Sketcher did not restore its role color");
        }
        std::optional<QPointF> pointer;
        for (int y = 20; y < view.height() - 20 && !pointer; y += 3)
            for (int x = 20; x < view.width() - 20; x += 3)
                if (!view.selection_candidates_at(QPointF(x, y)).empty()) {
                    pointer = QPointF(x, y); break;
                }
        require(pointer.has_value(), "Styled Sketch curve is not offered by the picker");
        const auto global_pointer=view.mapToGlobal(pointer->toPoint());
        QMouseEvent move(QEvent::MouseMove, *pointer, *pointer, global_pointer,
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &move);
        application.processEvents();
        require(view.hovered_candidate().has_value(), "Styled Sketch curve did not hover");
        const auto hover = view.grabFramebuffer();
        QMouseEvent press(QEvent::MouseButtonPress, *pointer, *pointer, global_pointer,
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, *pointer, *pointer, global_pointer,
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &press);
        QApplication::sendEvent(&view, &release);
        application.processEvents();
        require(view.confirmed_candidate().has_value(), "Styled Sketch curve did not confirm");
        const auto selected = view.grabFramebuffer();
        const auto colored = [](const QColor& actual, const QColor& expected) {
            return std::abs(actual.red() - expected.red()) < 35 &&
                std::abs(actual.green() - expected.green()) < 35 &&
                std::abs(actual.blue() - expected.blue()) < 35;
        };
        for (const auto& [frame, color] : std::array{
                std::pair{hover, QColor("#00D1FF")},
                std::pair{selected, QColor("#00D1FF")}}) {
            int original = 0, highlighted = 0, common = 0;
            for (int y = 10; y < idle.height() - 10; ++y)
                for (int x = 10; x < idle.width() - 10; ++x) {
                    const bool a = colored(idle.pixelColor(x, y), (kind==3?zima::viewer::view_theme(view.palette()).foreground:role_color));
                    const bool b = colored(frame.pixelColor(x, y), color);
                    original += a; highlighted += b; common += a && b;
                }
            if (!(original > 80 && common > original * 0.85 && (kind==3 && frame.cacheKey()==selected.cacheKey() ? highlighted < original * 3.0 : common > highlighted * 0.85))) {
                idle.save("sketch-style-idle.png"); frame.save("sketch-style-highlight.png");
                throw std::runtime_error("Sketch stroke changed: kind=" + std::to_string(kind) +
                    " color=" + color.name().toStdString() + " original=" + std::to_string(original) +
                    " highlighted=" + std::to_string(highlighted) + " common=" + std::to_string(common));
            }
        }
    }
    std::cout << "Sketch Profile/Construction/Centerline colors and strokes survive hover and confirmation in both themes\n";
    return 0;
}

int verify_end_plane_picker(QApplication& application,QWidget& parent) {
    using namespace zima;
    require(!app::placement_reference_candidate_has_stable_geometry({viewer::CandidateKind::Plane,0,0,"datum","plane:end",{},viewer::CandidateGeometry::Display}),
        "Display-only end plane became a persisted placement reference");
    for(int variant=0;variant<4;++variant) {
        const std::string key=variant<2?"plane:end":variant==2?"plane":"origin:plane:xy";
        kernel::ViewerMesh mesh;mesh.original_references.vertices={{-20,-20,0},{20,-20,0},{20,20,0},{-20,20,0}};
        mesh.original_references.triangles={0,1,2,0,2,3};mesh.original_references.triangle_references.assign(2,{"datum",key,{}});
        if(variant<2) {auto transition=document::create_sheet_transition(variant==1);transition.sheet_transition.end_rotation={5,7,0};
            mesh.original_references=document::sheet_transition_profile_plane(transition);}
        if(key!="plane:end") {kernel::ViewerEdge edge;edge.reference={"datum",key=="plane"?"border":key,{}};
            edge.overlay=true;edge.points=mesh.original_references.vertices;edge.points.push_back(edge.points.front());mesh.edges.push_back(edge);}
        mesh.axes={{{0,0,0},{1,0,0},15,{"datum-origin","origin:axis:x",{}}},
            {{0,5,0},{0,1,0},10,{"native-axis","axis","nested/source"}}};
        mesh.original_references.axes=mesh.axes;
        viewer::MeshView view(&parent);view.resize(420,320);view.set_mesh(mesh,true);
        // Pick in the final front frame, not during set_view_direction's
        // animation, which can move the plane between hover and confirmation.
        auto front=view.camera_state();front[0]=0;front[1]=-1;front[2]=front[3]=0;
        view.set_camera_state(front);
        view.set_selection_contract(app::placement_reference_candidate_kinds());view.set_candidate_filter([](const auto& candidate){return app::placement_reference_candidate_has_stable_geometry(candidate);});
        view.show();application.processEvents();std::optional<QPointF> pointer;
        for(int y=5;y<view.height()-5&&!pointer;y+=2)for(int x=5;x<view.width()-5&&!pointer;x+=2) {
            auto candidates=view.selection_candidates_at({double(x),double(y)});
            if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Plane&&candidates.front().semantic_key==key)pointer=QPointF(x,y);
        }
        require(pointer.has_value(),"Persisted end/standard/Origin plane rejected by placement picker");
        QMouseEvent move(QEvent::MouseMove,*pointer,*pointer,*pointer,Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(&view,&move);application.processEvents();
        require(view.hovered_candidate()&&view.hovered_candidate()->semantic_key==key,"Plane hover differs from offered reference");
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){QMouseEvent event(type,*pointer,*pointer,*pointer,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(&view,&event);}application.processEvents();
        require(view.confirmed_candidate()&&view.confirmed_candidate()->semantic_key==key,"Plane click differs from hover");
        view.clear_selection();view.set_candidate_filter({});
        view.set_selection_contract({viewer::CandidateKind::Plane,viewer::CandidateKind::Face,
            viewer::CandidateKind::Edge,viewer::CandidateKind::Axis,viewer::CandidateKind::Vertex});
        const auto offered=[&] {
            std::vector<std::vector<viewer::ViewerCandidate>> result;
            for(int y=8;y<view.height();y+=27)for(int x=8;x<view.width();x+=27)
                result.push_back(view.selection_candidates_at({double(x),double(y)}));
            return result;
        };
        for(const auto mode:{viewer::ProjectionMode::Orthographic,viewer::ProjectionMode::Perspective}) {
            view.set_projection_mode(mode);
            for(double scale:{.5,2.,.75,1.3,1.}) {
                const auto builds=view.reference_mesh_build_count();
                view.navigate_camera({2.,-1.},QQuaternion{},std::log(scale),view.rect().center());
                require(view.reference_mesh_build_count()==builds,"Zoom rebuilt immutable model reference geometry");
                auto camera=view.camera_state();camera[4]*=1.07F;camera[7]*=.97F;view.set_camera_state(camera);
                require(view.reference_mesh_build_count()==builds,"Camera restoration rebuilt immutable reference geometry");
                application.processEvents();
                const auto actual=offered();const auto image=view.grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                // This datum-only packet has no local material faces. Changing
                // eligibility must reuse the identical reference geometry.
                view.set_original_face_selection(true);view.set_original_face_selection(false);
                require(view.reference_mesh_build_count()==builds,"Datum selection mode rebuilt unchanged reference geometry");
                // Re-publish the same native packet at the identical camera as
                // the independent complete-rebuild oracle.
                const auto before_rebuild=view.camera_state();
                view.set_mesh(mesh,false);view.set_camera_state(before_rebuild);
                require(view.reference_mesh_build_count()==builds+1,"Fresh packet failed to rebuild reference geometry");
                require(offered()==actual,"Scaled datum reference identities/order differ from a fresh packet");
                const auto expected=view.grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                require(image.size()==expected.size(),"Zoom comparison changed viewport size");
                for(int y=0;y<image.height();++y)for(int x=0;x<image.width()*4;++x)
                    require(std::abs(int(image.constScanLine(y)[x])-int(expected.constScanLine(y)[x]))<=1,
                        "Scaled datum presentation differs from a fresh packet");
            }
        }
        const auto builds=view.reference_mesh_build_count();view.set_mesh(mesh,false);
        require(view.reference_mesh_build_count()==builds+1,"Replacing the source packet reused stale reference geometry");
    }
    for(bool nested:{false,true}) {
        kernel::ViewerMesh mesh;mesh.vertices={{-20,-20,0},{20,-20,0},{0,20,0}};
        mesh.triangles={0,1,2};mesh.triangle_references={{"solid","face",nested?"component":""}};
        mesh.original_references.vertices=mesh.vertices;mesh.original_references.triangles=mesh.triangles;
        mesh.original_references.triangle_references=mesh.triangle_references;
        viewer::MeshView view(&parent);view.resize(420,320);view.set_mesh(mesh,true);view.show();application.processEvents();
        view.set_selection_contract({viewer::CandidateKind::Face,viewer::CandidateKind::Container});
        const auto offered=[&] {
            std::vector<std::vector<viewer::ViewerCandidate>> result;
            for(int y=15;y<view.height();y+=31)for(int x=15;x<view.width();x+=31)
                result.push_back(view.selection_candidates_at({double(x),double(y)}));
            return result;
        };
        bool original_faces=false,original_containers=false;
        for(const auto flags:std::array{std::pair{true,false},std::pair{true,true},
                std::pair{false,true},std::pair{false,false}}) {
            const auto builds=view.reference_mesh_build_count();
            const bool subset_changed=!nested&&((original_faces||original_containers)!=(flags.first||flags.second));
            view.set_original_face_selection(flags.first);view.set_original_container_selection(flags.second);
            require(view.reference_mesh_build_count()==builds+(subset_changed?1:0),
                "Original selection eligibility did not match its actual face subset");
            const auto actual=offered();const auto camera=view.camera_state();
            view.set_mesh(mesh,false);view.set_camera_state(camera);
            require(offered()==actual,"Reused reference selection differs from complete rebuild");
            original_faces=flags.first;original_containers=flags.second;
        }
    }
    return 0;
}

int verify_curve_placement_picker(QApplication& application,QWidget& parent) {
    using namespace zima::viewer;
    auto sketch=zima::sketcher::Sketch::create_default();
    const auto circle=sketch.add_circle(0,0,10),point=sketch.add_point(10,0);
    auto mesh=sketch.viewer_mesh();mesh.dimensions.clear();mesh.axes.clear();
    mesh.original_references=sketch.placement_reference_geometry();
    MeshView view(&parent);view.setGeometry(0,0,600,380);view.set_mesh(mesh);
    auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;view.set_camera_state(camera);
    view.set_selection_contract(zima::app::placement_reference_candidate_kinds());
    view.set_candidate_filter([](const auto& candidate) {
        return zima::app::placement_reference_candidate_has_stable_geometry(candidate);
    });
    view.show();view.raise();application.processEvents();
    for(const auto& key:{"point:"+point,"circle:"+circle}) {
        std::optional<QPointF> pointer;
        for(int y=10;y<view.height()-10&&!pointer;y+=2)
            for(int x=10;x<view.width()-10;++x) {
                const auto offered=view.selection_candidates_at(QPointF(x,y));
                if(!offered.empty() && offered.front().owner_id==sketch.id && offered.front().semantic_key==key) {
                    pointer=QPointF(x,y);break;
                }
            }
        require(pointer.has_value(),"Container placement did not offer native Sketch point/curve");
        QMouseEvent move(QEvent::MouseMove,*pointer,*pointer,*pointer,Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&move);application.processEvents();
        const auto hover=view.hovered_candidate();
        require(hover && hover->owner_id==sketch.id && hover->semantic_key==key,"Placement hover chose a different native entity");
        QMouseEvent down(QEvent::MouseButtonPress,*pointer,*pointer,*pointer,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease,*pointer,*pointer,*pointer,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&down);QApplication::sendEvent(&view,&up);application.processEvents();
        const auto confirmed=view.confirmed_candidate();
        require(confirmed && confirmed->owner_id==hover->owner_id && confirmed->semantic_key==hover->semantic_key,
            "Placement click did not confirm the hovered native reference");
        view.clear_selection();
    }
    return 0;
}

int verify_numeric_value_locks(QApplication&,QWidget&);
int verify_feature_unit_input(QApplication&,QWidget&);
int verify_translations(QApplication&,QWidget&);
int verify_part_dialog_layout(QApplication&,QWidget&);
int verify_mech_keyway_ui(QApplication&,QWidget&);
int verify_bending_tools_ui(QApplication&,QWidget&);

void verify_sketch_endpoint_dialog(QWidget& parent) {
    using namespace zima;
    auto source=sketcher::Sketch::create_default();
    const auto arc=source.add_arc(0,-10,0,0,-7.66044443118978,-3.572123903134605);
    source.resolved_origin={50,40,.5};source.resolved_x_axis={0,-1,0};
    source.resolved_y_axis={0,0,-1};source.resolved_normal={1,0,0};
    for(const auto& point:{source.arcs.front().start_point_id,source.arcs.front().end_point_id})for(bool rounded:{false,true}) {
        auto sketch=sketcher::Sketch::create_default();
        auto geometry=source.placement_reference_geometry();
        // A solved native endpoint can differ slightly from the analytic arc.
        // Its fixed point must not become a second, redundant position solve
        // merely because the curve is used to define a tangent direction.
        if(rounded)for(auto& p:geometry.points)if(p.reference.semantic_key=="point:"+point)p.position.x+=5e-8;
        QPointer<app::SketchPropertiesDialog> dialog=new app::SketchPropertiesDialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
        dialog->set_reference_geometry(geometry);
        require(dialog->set_reference(0,{{},source.id,"point:"+point},"Endpoint"),"Sketch dialog rejected endpoint");
        require(dialog->set_reference(1,{{},source.id,"arc:"+arc,0,false,"direction",true,true},"Arc tangent"),"Sketch dialog rejected tangent");
        const auto* direction_table=dialog->findChild<QTableWidget*>("sketchReferenceTable");
        require(direction_table,"Sketch placement table missing");
        const auto* direction_type=qobject_cast<QComboBox*>(direction_table->cellWidget(1,2));
        // A single-item combo exposes the direction without offering a type
        // conversion. The shared control need not be disabled to be read-only.
        require(direction_type&&direction_type->currentText()==QObject::tr("Směr")&&
            direction_type->count()==1&&direction_type->currentData().toInt()==3&&!direction_type->isEditable(),
            "Direction-only reference does not retain its sole Direction type");
        const auto [pending,placement]=dialog->pending_value();
        require(placement.references.size()==2&&placement.references[1].orientation_only&&
            placement.references[1].orientation_drives_rotation&&placement.references[1].orientation_role=="direction",
            "Sketch dialog discarded the second reference tangent orientation");
        require(pending.plane==sketcher::SketchPlane::XZ&&pending.plane_auto,"Automatic Sketch plane is not perpendicular to FRONT tangent");
        auto resolved=placement;
        require(document::resolve_placement(resolved,geometry),"Sketch dialog endpoint/tangent cannot resolve");
        const auto anchor=std::ranges::find_if(geometry.points,[&](const auto& p){return p.reference.semantic_key=="point:"+point;});
        require(std::abs(resolved.x-anchor->position.x)<1e-10&&std::abs(resolved.y-anchor->position.y)<1e-10&&
            std::abs(resolved.z-anchor->position.z)<1e-10,"Tangent assignment moved the fixed native endpoint");
        auto* plane=dialog->findChild<QComboBox*>("sketchPlane");
        plane->setCurrentIndex(plane->findData(static_cast<int>(sketcher::SketchPlane::XY)));
        require(dialog->pending_value().first.plane==sketcher::SketchPlane::XY&&!dialog->pending_value().first.plane_auto,
            "Tangent assignment overrode a manual Sketch plane");
        delete dialog;
        dialog=new app::SketchPropertiesDialog(pending,placement,true,{},[](auto,auto,bool){},&parent);
        dialog->set_reference_geometry(geometry);
        require(dialog->pending_value().second.references==placement.references,"Reopened Sketch dialog lost tangent reference");
        delete dialog;
    }
}

void verify_sheet_attachment_dialog(QWidget& parent) {
    using namespace zima;
    auto part=document::PartDocument::create_default();
    auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;
    auto profile=sketcher::Sketch::create_default();profile.owner_container_id=flat.id;flat.flat.sketch_id=profile.id;
    static_cast<void>(profile.add_segment(0,0,40,0));
    static_cast<void>(profile.add_segment(40,0,40,30));
    static_cast<void>(profile.add_segment(40,30,0,30));
    static_cast<void>(profile.add_segment(0,30,0,0));
    part.history={flat};part.sketches={profile};part.resolve_constructions();
    kernel::OcctKernel kernel;const auto result=kernel.evaluate_history(part.kernel_operations()).back();
    const auto geometry=document::sheet_attachment_reference_geometry(result.mesh);
    auto feature=document::PartDocument::create_sketch_container();feature.feature_kind=document::FeatureKind::Bend;
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;feature.bend.sketch_id=sketch.id;
    document::initialize_bend_start_profile(sketch,5);
    app::SketchPropertiesDialog dialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
    dialog.set_reference_geometry(geometry);
    dialog.set_bend_mode(feature.bend,{},feature.value_locks,[&](auto p){feature.bend=p;},[]{},[](auto){});
    dialog.set_preview_callback([](auto,auto){});dialog.show();QApplication::processEvents();
    require(!dialog.findChild<QComboBox*>("sketchPlane")->isVisible(),"Bend still exposes manual profile plane");
    require(!dialog.findChild<QDoubleSpinBox*>("sketchPlaneOffset")->isVisible(),"Bend still exposes plane offset");
    for(const auto& edge:geometry.edges) {
        const document::ConstructionReference reference{{},edge.reference.owner_id,edge.reference.semantic_key};
        if(kernel::sheet_edge_role(edge)==kernel::SheetEdgeRole::Thickness) {
            require(!dialog.sheet_reference_allowed(0,reference)&&!dialog.set_reference(0,reference,"Thickness"),"Bend offered thickness edge");continue;
        }
        if(kernel::sheet_edge_role(edge)!=kernel::SheetEdgeRole::Boundary)continue;
        require(dialog.set_reference(0,reference,"Boundary"),"Bend rejected boundary edge");
        auto pending=dialog.pending_value();
        require(feature.bend.sheet_attachment&&pending.second.references.size()>=3,"One edge did not fill Bend references");
        for(const auto& d:pending.first.dimensions)require(std::abs(d.value)<1e-9,"Initial Bend offset is not zero");
        require(!dialog.set_reference(1,pending.second.references[1],"Face"),"Derived joining face remains editable");
        require(!dialog.findChild<QTableWidget*>("sketchReferenceTable")->cellWidget(1,0)->isEnabled(),"Derived face can be removed");
        const auto before=pending.second.references[2];
        dialog.findChild<QPushButton*>("bendOtherEndpoint")->click();
        const auto after=dialog.pending_value();
        require(after.second.references[2].semantic_key!=before.semantic_key,"Origin endpoint button did not replace the origin");
        require(std::hypot(pending.first.resolved_y_axis.x-after.first.resolved_y_axis.x,pending.first.resolved_y_axis.y-after.first.resolved_y_axis.y,
            pending.first.resolved_y_axis.z-after.first.resolved_y_axis.z)<1e-6,"Origin switch flipped Bend side");
        for(unsigned repeat=0;repeat<2;++repeat) {
            auto* center=dialog.findChild<QPushButton*>("bendMidpoint");center->click();
            auto centered=dialog.pending_value();
            require(center->isChecked()&&document::sheet_attachment_at_midpoint(centered.second.references),"Bend midpoint switch failed");
            require(centered.first.solve().maximum_residual<1e-8,"Bend midpoint constraints conflict");
            center->click();
            require(center->isChecked()&&document::sheet_attachment_at_midpoint(dialog.pending_value().second.references),
                "Repeated Bend click must keep the active midpoint");
            auto* first=dialog.findChild<QPushButton*>("bendFirstEndpoint");
            require(first,"Missing Bend first endpoint");
            first->click();
            require(first->isChecked()&&!center->isChecked(),"Nonexclusive Bend anchor");
            require(!document::sheet_attachment_at_midpoint(dialog.pending_value().second.references),"Bend endpoint restoration failed");
        }
    }

    auto sheet_profile=document::PartDocument::create_sheet_profile_container(
        sketcher::Sketch::create_default().id);
    auto route=sketcher::Sketch::create_default();
    sheet_profile.sheet_profile.sketch_id=route.id;
    route.owner_container_id=sheet_profile.id;
    app::SketchPropertiesDialog profile_dialog(route,{},false,{},
        [](auto,auto,bool){},&parent);
    profile_dialog.set_reference_document_id(part.document_id);
    profile_dialog.set_reference_geometry(geometry);
    int profile_edits=0;
    profile_dialog.set_sheet_profile_mode(sheet_profile.sheet_profile,{},
        sheet_profile.value_locks,[&](auto value) {
            sheet_profile.sheet_profile=value;
        },[&]{++profile_edits;});
    profile_dialog.set_preview_callback([](auto,auto){});
    profile_dialog.show();QApplication::processEvents();
    require(!profile_dialog.findChild<QComboBox*>(
                "sheetProfileMaterialSide")&&
            !profile_dialog.findChild<QPushButton*>(
                "sheetProfileMaterialSideSwitch"),
        "Sheet Profile still exposes manual material side");
    const auto boundary=std::ranges::find_if(geometry.edges,[](const auto& edge) {
        return kernel::sheet_edge_role(edge)==kernel::SheetEdgeRole::Boundary;
    });
    require(boundary!=geometry.edges.end(),
        "Sheet Profile dialog fixture has no boundary edge");
    const document::ConstructionReference boundary_reference{
        boundary->reference.instance_path,boundary->reference.owner_id,
        boundary->reference.semantic_key};
    require(profile_dialog.set_reference(0,boundary_reference,"Boundary"),
        "Sheet Profile rejected an attachable Bend edge");
    auto* profile_edit=profile_dialog.findChild<QPushButton*>("sketchOpenButton");
    require(profile_edit&&profile_edit->isVisible()&&profile_edit->isEnabled(),
        "Attached Sheet Profile hid its Sketch editor with the work plane");
    profile_edit->click();
    require(profile_edits==1,"Attached Sheet Profile cannot open its owned Sketch");
    auto attached=profile_dialog.pending_value();
    const auto attached_route=document::sheet_profile_route(
        attached.first,sheet_profile.sheet_profile.start_point_id);
    require(sheet_profile.sheet_profile.sheet_attachment&&
            sheet_profile.sheet_profile.material_side==1&&
            !sheet_profile.sheet_profile.thickness_override&&
            attached.second.references.size()==3,
        "One edge did not fill Sheet Profile attachment references");
    require(!profile_dialog.findChild<QCheckBox*>(
                "sheetProfileThicknessOverride")->isEnabled()&&
            !profile_dialog.findChild<QDoubleSpinBox*>(
                "sheetProfileThickness")->isEnabled(),
        "Attached Sheet Profile still allows a thickness mismatch");
    require(attached.first.plane_auto&&
            attached.first.plane==sketcher::SketchPlane::XZ&&
            attached_route.spans.size()==2&&
            attached_route.spans[0].kind==
                document::SheetProfileSpanKind::Bend&&
            attached_route.spans[1].kind==
                document::SheetProfileSpanKind::Flat,
        "Attached Sheet Profile did not seed Bend followed by Flat");
    require(std::ranges::count_if(attached.first.constraints,
            [](const auto& constraint) {
                return !constraint.suppressed&&constraint.kind==
                    sketcher::ConstraintKind::Tangent;
            })==1&&
            std::ranges::all_of(attached.first.points,[](const auto& point) {
                return point.x>=-1e-9&&point.y>=-1e-9;
            }),
        "Attached Sheet Profile route is not tangent in positive X/Y");
    require(profile_dialog.findChild<QPushButton*>(
                "sheetProfileOtherEndpoint")&&profile_dialog.findChild<QPushButton*>("sheetProfileMidpoint")&&
            !profile_dialog.findChild<QPushButton*>(
                "sheetProfileManualPlacement"),
        "Sheet Profile anchor controls are incomplete");
    for(unsigned repeat=0;repeat<2;++repeat) {
        auto* center=profile_dialog.findChild<QPushButton*>("sheetProfileMidpoint");center->click();
        require(center->isChecked()&&document::sheet_attachment_at_midpoint(profile_dialog.pending_value().second.references),"Profile midpoint switch failed");
        center->click();
        require(center->isChecked()&&document::sheet_attachment_at_midpoint(profile_dialog.pending_value().second.references),
            "Repeated Profile click must keep the active midpoint");
        auto* first=profile_dialog.findChild<QPushButton*>("sheetProfileFirstEndpoint");
        require(first,"Missing Profile first endpoint");
        first->click();
        require(first->isChecked()&&!center->isChecked(),"Nonexclusive Profile anchor");
        require(!document::sheet_attachment_at_midpoint(profile_dialog.pending_value().second.references),"Profile endpoint restoration failed");
    }
}
void verify_flat_attachment_dialog(QWidget& parent) {
    using namespace zima;
    auto source=document::PartDocument::create_default();
    auto bend=document::PartDocument::create_sketch_container();bend.feature_kind=document::FeatureKind::Bend;
    auto section=sketcher::Sketch::create_default();section.owner_container_id=bend.id;
    static_cast<void>(section.add_segment(0,0,40,0));bend.bend.sketch_id=section.id;
    source.history={bend};source.sketches={section};source.resolve_constructions();
    kernel::OcctKernel kernel;const auto body=kernel.evaluate_history(source.kernel_operations()).back();
    auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=flat.id;flat.flat.sketch_id=sketch.id;
    app::SketchPropertiesDialog dialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
    dialog.set_reference_document_id(source.document_id);
    dialog.set_reference_geometry(document::sheet_attachment_reference_geometry(body.mesh));
    int flat_edits=0;
    dialog.set_flat_mode(flat.flat,{},flat.value_locks,[&](auto p){flat.flat=p;},[&]{++flat_edits;});
    dialog.set_preview_callback([](auto,auto){});dialog.show();QApplication::processEvents();
    int accepted=0,rejected=0,side_a=0,side_b=0;
    for(const auto& edge:body.mesh.original_references.edges) {
        const document::ConstructionReference reference{{},edge.reference.owner_id,edge.reference.semantic_key};
        bool allowed=false;try {static_cast<void>(document::flat_sheet_references(edge));allowed=true;}catch(const std::exception&){}
        require(dialog.sheet_reference_allowed(0,reference)==allowed,"Flat hover contract accepts an invalid Bend edge");
        if(!allowed){require(!dialog.set_reference(0,reference,"Rejected"),"Flat click bypassed edge filter");++rejected;continue;}
        require(dialog.set_reference(0,reference,"Outer"),"Flat rejected outer Bend boundary");++accepted;
        for(const auto& face:edge.edge_treatment_side_references) {
            side_a+=face.sheet_role==kernel::SheetFaceRole::SideA;
            side_b+=face.sheet_role==kernel::SheetFaceRole::SideB;
        }
        auto pending=dialog.pending_value();
        require(flat.flat.sheet_attachment&&flat.flat.direction==document::ExtrusionDirection::Reverse,"Flat did not default to inward thickness");
        require(pending.second.references.size()==3&&pending.first.external_references.size()==2,"Flat did not derive references and external endpoints");
        require(!dialog.findChild<QComboBox*>("sketchPlane")->isEnabled(),"Attached Flat plane is editable");
        require(!dialog.findChild<QComboBox*>("sketchPlane")->isVisible(),"Attached Flat exposes an unrelated automatic plane label");
        auto* edit=dialog.findChild<QPushButton*>("sketchOpenButton");
        require(edit&&edit->isVisible()&&edit->isEnabled(),"Attached Flat hid its Sketch editor with the work plane");
        edit->click();require(flat_edits==accepted,"Attached Flat cannot open its owned Sketch");
        require(!dialog.findChild<QDoubleSpinBox*>("flatThickness")->isEnabled(),"Attached thickness is editable");
        require(!dialog.set_reference(1,pending.second.references[1],"Face"),"Flat derived face can be replaced");
        dialog.findChild<QPushButton*>("flatOtherEndpoint")->click();
        const auto other=dialog.pending_value();
        require(other.second.references[2].semantic_key!=pending.second.references[2].semantic_key,"Flat endpoint switch failed");
        require(other.first.external_references[0].id==pending.first.external_references[0].id,"Flat endpoint switch replaced external identity");
        dialog.set_pending_sketch(other.first);
        require(dialog.pending_value().first.external_references.size()==2,"Sketch return lost Flat endpoints");
        for(unsigned repeat=0;repeat<2;++repeat) {
            auto* center=dialog.findChild<QPushButton*>("flatMidpoint");center->click();
            auto centered=dialog.pending_value();
            require(center->isChecked()&&document::sheet_attachment_at_midpoint(centered.second.references),"Flat midpoint switch failed");
            require(centered.first.solve().maximum_residual<1e-8,"Flat midpoint constraints conflict");
            center->click();
            require(center->isChecked()&&document::sheet_attachment_at_midpoint(dialog.pending_value().second.references),
                "Repeated Flat click must keep the active midpoint");
            auto* first=dialog.findChild<QPushButton*>("flatFirstEndpoint");
            require(first,"Missing Flat first endpoint");
            first->click();
            require(first->isChecked()&&!center->isChecked(),"Nonexclusive Flat anchor");
            require(!document::sheet_attachment_at_midpoint(dialog.pending_value().second.references),"Flat endpoint restoration failed");
        }
    }
    require(accepted==4&&side_a==2&&side_b==2&&rejected>0,
        "Flat must offer both Bend cap boundaries on each material skin");
    require(!dialog.findChild<QPushButton*>("flatManualPlacement")&&flat.flat.sheet_attachment,
        "Flat still exposes the manual attachment override");
    require(dialog.findChild<QPushButton*>("sketchOpenButton")->isEnabled()&&
        !dialog.findChild<QTableWidget*>("sketchPlaneView")->isEnabled(),
        "Attached Flat must lock only its plane selector");
}
void verify_line_bend_dialog(QWidget& parent) {
    using namespace zima;
    auto feature=document::PartDocument::create_sketch_container();
    feature.feature_kind=document::FeatureKind::LineBend;
    auto sketch=sketcher::Sketch::create_default();
    sketch.owner_container_id=feature.id;
    sketch.plane_offset=12;
    feature.line_bend.sketch_id=sketch.id;
    std::set<std::string> locks;
    app::SketchPropertiesDialog dialog(sketch,{},false,{},
        [](auto,auto,bool){},&parent);
    dialog.set_line_bend_mode(feature.line_bend,{},locks,[](auto){},[]{});
    dialog.set_preview_callback([](auto,auto){});
    dialog.show();QApplication::processEvents();
    const auto* offset=dialog.findChild<QDoubleSpinBox*>("sketchPlaneOffset");
    require(offset&&!offset->isVisible()&&std::abs(offset->value())<1e-12&&
            std::abs(dialog.pending_value().first.plane_offset)<1e-12,
        "Line Bend exposes or retains a redundant Sketch plane offset");
}

void verify_container_frame_dialog(QWidget& parent) {
    using namespace zima;
    auto doc=document::PartDocument::create_default();
    auto source=sketcher::Sketch::create_default();
    const auto line=source.add_segment(-10,0,10,0),point=source.add_point(10,0);
    const auto point2=source.add_point(0,10),point3=source.add_point(-5,-7);
    auto geometry=doc.origin_viewer_mesh().original_references;
    const auto sg=source.placement_reference_geometry();
    geometry.points.insert(geometry.points.end(),sg.points.begin(),sg.points.end());
    geometry.edges.insert(geometry.edges.end(),sg.edges.begin(),sg.edges.end());
    const document::ConstructionReference e{{},source.id,"segment:"+line};
    const document::ConstructionReference p{{},source.id,"point:"+point};
    const document::ConstructionReference p2{{},source.id,"point:"+point2};
    const document::ConstructionReference p3{{},source.id,"point:"+point3};
    const document::ConstructionReference f{{},doc.document_id+":origin","origin:plane:xy",0,true};
    const document::ConstructionReference g{{},doc.document_id+":origin","origin:plane:xz",0,true};
    const document::ConstructionReference n{{},doc.document_id+":origin","origin:plane:yz",0,true};
    const std::vector three_points{p,p2,p3};
    const std::vector edge_plane_point{e,f,p};
    for (const auto& sequence : {edge_plane_point,std::vector{f,e,p},
            std::vector{p,e,f},std::vector{g,f,n},three_points}) {
        auto sketch=sketcher::Sketch::create_default();
        app::SketchPropertiesDialog dialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
        dialog.set_reference_geometry(geometry);
        const auto enter_references=[&] {
        for(std::size_t i=0;i<sequence.size();++i) {
            auto baseline=dialog.placement_seed();baseline.references=dialog.references_without(i);
            require(document::resolve_placement(baseline,geometry),"Dialog baseline lost its frame");
            const kernel::Vec3 origin{baseline.x,baseline.y,baseline.z};auto ref=sequence[i];
            const bool direction=document::point_constraint_remaining_dof(baseline.references,geometry,origin)==0;
            if(direction){ref.orientation_only=true;ref.supports_offset=false;ref.orientation_role="direction";ref.orientation_drives_rotation=true;}
            else if(ref.semantic_key!=p.semantic_key)document::assign_container_orientation_role(ref,baseline.references);
            require(dialog.set_reference(i,ref,"Source"),"Dialog rejected ordered reference");
        }
        };
        if(sequence==std::vector{g,f,n}) {
            const auto origin_entry=dialog.whole_origin_entry_scope();
            ui::ContainerPlacementSection* section{};
            for(auto* object:dialog.findChildren<QObject*>())if(auto* candidate=dynamic_cast<ui::ContainerPlacementSection*>(object)){section=candidate;break;}
            require(section,"Whole-Origin test lost the shared placement section");
            section->setProperty("wholeOriginEntry",true);enter_references();section->setProperty("wholeOriginEntry",false);
        } else enter_references();
        if(sequence==edge_plane_point) {
            const auto draft=dialog.pending_value().second;
            require(document::orientation_constraint_remaining_dof(draft.references,geometry,true,{draft.x,draft.y,draft.z})==1,
                "A later positional plane unexpectedly replaced the explicit FRONT");
            auto top=f;top.orientation_only=true;top.supports_offset=false;
            top.orientation_role="top";top.orientation_drives_rotation=true;
            require(dialog.set_reference(4,top,"TOP"),"Dialog rejected explicit TOP support");
        }
        if(sequence==std::vector{f,e,p}) {
            const auto draft=dialog.pending_value().second;
            require(document::orientation_constraint_remaining_dof(draft.references,geometry,true,{draft.x,draft.y,draft.z})==1,
                "A later positional edge unexpectedly replaced the explicit TOP");
            auto front=e;front.orientation_only=true;front.supports_offset=false;
            front.orientation_role="front";front.orientation_drives_rotation=true;
            require(dialog.set_reference(3,front,"FRONT"),"Dialog rejected explicit FRONT support");
        }
        const auto pending=dialog.pending_value();auto solved=pending.second;
        require(document::resolve_placement(solved,geometry),"Dialog draft failed to solve");
        if(document::orientation_constraint_remaining_dof(solved.references,geometry,true,{solved.x,solved.y,solved.z})!=0) {
            std::cerr<<"Unresolved dialog frame sequence:";
            for(const auto& ref:sequence)std::cerr<<' '<<ref.semantic_key;
            std::cerr<<"; actual roles:";
            for(const auto& ref:solved.references)std::cerr<<' '<<ref.semantic_key<<'/'<<ref.orientation_role;
            std::cerr<<'\n';
        }
        require(document::orientation_constraint_remaining_dof(solved.references,geometry,true,{solved.x,solved.y,solved.z})==0,
            "Sketch/Bend/Flat/Holes dialog lost TOP");
        // A freshly picked first support plane and
        // ordered P1/P2/P3 define local XY. Point/curve and the other generic
        // frames use FRONT/local XZ. A whole Origin is an explicit XY frame.
        const auto expected_plane=sequence==std::vector{g,f,n}||
                sequence.front()==f||sequence==edge_plane_point||
                sequence==three_points
            ?sketcher::SketchPlane::XY:sketcher::SketchPlane::XZ;
        if(!pending.first.plane_auto||pending.first.plane!=expected_plane)
            throw std::runtime_error(
                "Dialog lost the automatic FRONT/whole-Origin work plane: automatic="+
                std::to_string(pending.first.plane_auto)+" actual="+
                std::to_string(static_cast<int>(pending.first.plane))+" expected="+
                std::to_string(static_cast<int>(expected_plane))+" first="+
                sequence.front().semantic_key);
        // A positional replacement must remove its own automatic twin from
        // the baseline; otherwise an old plane secretly continues driving it.
        const auto without=dialog.references_without(0);
        require(std::ranges::none_of(without,[&](const auto& ref){return ref.owner_id==sequence[0].owner_id&&ref.semantic_key==sequence[0].semantic_key;}),
            "Replacement baseline retained the old automatic orientation");
        app::SketchPropertiesDialog reopened(pending.first,pending.second,true,{},[](auto,auto,bool){},&parent);
        reopened.set_reference_geometry(geometry);
        const auto second=reopened.pending_value().second;
        require(second.references==pending.second.references,"Reopening properties changed directional references");
        require(std::abs(second.rotation_x-solved.rotation_x)<1e-6&&std::abs(second.rotation_y-solved.rotation_y)<1e-6&&
            std::abs(second.rotation_z-solved.rotation_z)<1e-6,"Preview and reopened frame disagree");
    }
}

void verify_sketch_reference_tree() {
    using namespace zima;
    auto doc=document::PartDocument::create_default();
    auto source=document::PartDocument::create_sketch_container();
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=source.id;
    const auto circle=sketch.add_circle(0,0,10),point=sketch.add_point(10,0);
    auto target=document::PartDocument::create_sketch_container();
    target.placement.references={{{},sketch.id,"point:"+point},{{},sketch.id,"circle:"+circle,0,false,"direction",true,true}};
    doc.sketches={sketch};doc.history={source,target};
    doc.history_order={{document::PartHistoryKind::Feature,source.id},{document::PartHistoryKind::Feature,target.id}};
    doc.resolve_constructions();
    require(doc.find_container(target.id)->placement.reference_valid,"Tree fixture endpoint placement failed");
    const auto issue=[&]{return app::feature_reference_issue(*doc.find_container(target.id),doc,app::part_reference_index(doc));};
    require(issue().empty(),"Tree marked valid native Sketch placement references as missing");
    QTreeWidgetItem item;app::TreeReferenceState state;
    doc.find_container(target.id)->placement.reference_valid=false;
    state.apply(&item,doc.document_id,target.id,issue());
    require(item.data(0,app::missing_reference_role).toBool(),"Tree hid an unresolved placement");
    doc.resolve_constructions();
    state.apply(&item,doc.document_id,target.id,issue());
    require(!item.data(0,app::missing_reference_role).toBool()&&item.toolTip(0).isEmpty()&&
        item.background(0).style()==Qt::NoBrush,"Repaired Sketch placement retained its red Tree marker");
    doc.sketches.front().circles.clear();doc.resolve_constructions();
    state.apply(&item,doc.document_id,target.id,issue());
    require(item.data(0,app::missing_reference_role).toBool(),"Deleted source curve no longer marked the Tree");
}

void verify_point_marker_colours(QApplication& application,QWidget& parent) {
    using namespace zima;
    viewer::MeshView view(&parent);view.setGeometry(0,0,500,360);
    view.set_document_origin("document:origin");
    view.set_reference_visibility(viewer::ReferenceVisibility::Origins,true);
    view.set_reference_visibility(viewer::ReferenceVisibility::Points,true);
    view.set_reference_visibility(viewer::ReferenceVisibility::AxisPoints,true);
    std::vector<kernel::VertexReference> references{
        {"document:origin","origin:point",{}},
        {"feature:origin","origin:point",{}},
        {"document:origin","origin:point","occurrence"},
        {"construction","point",{}},
        {"sketch","point:regular",{}},
        {"sketch","point:construction",{}},
        {"feature","point:from:end",{}},
        {"feature","axis:start",{}},
        {"feature","axis:end",{}}};
    // All axis endpoint families share the datum colour, including centroid
    // and Origin centerlines after Straighten/Restore and repeated states.
    for (const std::string key : {
            "profile:path-point:start:from:centerline:from:centroid:profile",
            "profile:path-point:end:from:centerline:from:centroid:profile",
            "profile:path-point:start:from:centerline:from:origin:origin",
            "profile:path-point:end:from:centerline:from:origin:origin",
            "sweep:path-point:start:from:path", "sweep:path-point:end:from:path",
            "helical:axis-point:start:from:axis", "helical:axis-point:end:from:axis",
            "axis:point:start", "axis:point:end", "axis:start", "axis:end"}) {
        references.push_back({"feature",key,{}});
        const auto straight = kernel::solid_state_child_key("feature",key);
        references.push_back({"straight",straight,{}});
        references.push_back({"restore",kernel::solid_state_child_key("straight",straight),"occurrence"});
    }
    references.push_back({"straight",kernel::solid_state_child_key("feature","generated:vertex:from:profile"),{}});
    for(std::size_t i=0;i<references.size();++i) {
        kernel::ViewerMesh mesh;mesh.vertices={{-1,-1,0},{1,1,0}};
        mesh.points.push_back({{0,0,0},references[i]});mesh.points.back().construction=i==5;
        mesh.original_references.points=mesh.points;
        view.clear_selection();view.set_mesh(mesh);view.set_selection_contract({});view.show();view.raise();
        application.processEvents();
        const auto frame=view.grabFramebuffer();
        const auto expected=(i==0||i==references.size()-1)?QColor(0,0,0):i==4?viewer::view_theme(view.palette()).foreground:QColor(173,110,46);
        const bool correct=framebuffer_contains_color_near(frame,view.size(),{250,180},expected,8);
        if(!correct)std::cerr<<"Point colour fixture index="<<i<<" reference="<<references[i].semantic_key<<" expected="<<expected.name().toStdString()<<" framebuffer="<<frame.width()<<"x"<<frame.height()<<'\n';
        require(correct,
            "Main Origin and construction/feature/occurrence points have incorrect base colours");
        view.confirm_reference(references[i].owner_id,references[i].semantic_key,
            references[i].instance_path,viewer::CandidateKind::Vertex);
        application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},QColor("#00D1FF"),8),
            "Point base colour replaced confirmed azure highlighting");
    }
    view.set_reference_visibility(viewer::ReferenceVisibility::AxisPoints,false);
    // Inspect real stroke pixels independently of yellow labels: the ordinary
    // GL batch used to replace Render edge colors with the model wire color.
    const auto verify_render_wires=[&] {
    for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,
            viewer::DisplayMode::NoHiddenEdges,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
        kernel::ViewerMesh mesh;kernel::ViewerEdge marker;
        marker.reference={"render-wire","render:marker:0",{}};marker.display_owner_id="render-wire";
        marker.color="#F5CD50";marker.points={{-8,0,0},{8,0,0}};mesh.edges.push_back(marker);
        // The fixed-size overlay is projected about the Render object's native
        // label anchor. Empty text keeps the stroke test independent of glyphs.
        mesh.constraint_markers.push_back({{0,0,0},"",{"render-wire","render:label",{}},{}});
        view.clear_selection();view.set_mesh(mesh);view.set_display_mode(mode);
        view.set_selection_contract({viewer::CandidateKind::Container});
        view.fit_points({{-20,-20,0},{20,20,0}});view.set_camera_state({1,0,0,0,20,0,0,20});
        QMouseEvent away(QEvent::MouseMove,QPointF(20,20),QPointF(view.mapToGlobal(QPoint(20,20))),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&away);application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},QColor("#F5CD50"),3),
            "Render marker stroke is not dimension yellow in the current display mode");
        const auto candidates=view.selection_candidates_at({250,180});
        require(std::ranges::any_of(candidates,[](const auto& c){return c.owner_id=="render-wire";}),"Visible Render marker is not selectable");
        QMouseEvent near(QEvent::MouseMove,QPointF(250,180),QPointF(view.mapToGlobal(QPoint(250,180))),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&near);application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},interaction::hover,3),"Render marker hover lost ordinary feedback");
        view.confirm_container("render-wire");application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},interaction::selected,3),"Render marker selection lost ordinary feedback");
        view.clear_selection();QApplication::sendEvent(&view,&away);mesh.edges.front().color="#FF5E52";view.set_mesh(mesh,false);application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},QColor("#FF5E52"),3),"Broken Render reference lost its red marker");
        // Properties draft stays cyan even behind solid geometry, without hover.
        kernel::ViewerMesh blocker;blocker.vertices={{-12,-12,1},{12,-12,1},{12,12,1},{-12,12,1}};blocker.triangles={0,1,2,0,2,3};
        view.set_mesh(blocker,false);mesh.edges.front().color="#F5CD50";view.set_transient_context_mesh(mesh);application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},interaction::selected,3),"Render Properties preview is hidden or not cyan");
        view.set_transient_context_mesh({});
    }
    view.set_display_mode(viewer::DisplayMode::ShadedWithEdges);
    };
    view.set_selection_contract({viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis});
    std::vector<std::string> endpoint_keys;
    for(const std::string key:{"axis:point:start",
            "profile:path-point:start:from:axis:profile:1",
            "sweep:path-point:start:from:path",
            "helical:axis-point:start:from:helical:rotation-axis:from:path",
            "axis:start"}) {
        endpoint_keys.push_back(key);
        const auto mirror=kernel::mirror_source_key("original",key);
        const auto scale="scale:from:8:original"+key;
        endpoint_keys.push_back(mirror);
        endpoint_keys.push_back(scale);
        endpoint_keys.push_back("pattern:copy-1:"+mirror);
        endpoint_keys.push_back("scale:from:6:copiedpattern:copy-1:"+mirror);
        endpoint_keys.push_back(kernel::mirror_source_key("scaled",scale));
        endpoint_keys.push_back("pattern:copy-2:"+kernel::mirror_source_key("scaled",scale));
        endpoint_keys.push_back("pattern:copy-2:pattern:copy-1:"+key);
    }
    const auto original_palette=application.palette();
    const auto original_style=application.styleSheet();
    for(const auto& theme:{QStringLiteral("light"),QStringLiteral("dark"),QStringLiteral("light")}) {
    app::ApplicationSettings appearance;appearance.theme=theme;
    app::apply_application_appearance(application,appearance);
    verify_render_wires();
    for(bool projected:{false,true})for(auto kind:{document::FemConditionKind::Force,document::FemConditionKind::Constraint,document::FemConditionKind::Pressure})
    for(auto region:{document::FemRegionKind::Curve,document::FemRegionKind::Surface}) {
        if(kind==document::FemConditionKind::Pressure&&region!=document::FemRegionKind::Surface)continue;
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;sketch.plane_offset=3;
        sketch.owner_container_id="region";
        static_cast<void>(sketch.add_rectangle(-5,-4,5,4));const auto authored=sketch.serialized();
        document::FemCondition condition;condition.id="region";condition.name="Region";condition.kind=kind;
        condition.region=region;
        condition.projected_sketch=document::FemProjectedSketch{authored,{}, {},projected};
        kernel::ViewerMesh source;source.vertices={{-10,-10,0},{10,-10,0},{10,10,0},{-10,10,0}};
        source.triangles={0,1,2,0,2,3};source.triangle_references={{"stock","face",{}},{"stock","face",{}}};
        if(projected)condition.references={{"stock","face",{}}};
        if(projected&&region==document::FemRegionKind::Surface)condition.projected_sketch->surface_seeds={{0,0,0}};
        document::validate_fem_condition(condition);
        const auto before=condition;auto mesh=document::fem_condition_presentation(condition,source);
        std::size_t region_edges{},projected_edges{};
        for(const auto& edge:mesh.edges)if(edge.reference.semantic_key.starts_with("fem:region:")) {
            ++region_edges;require(edge.color=="#F5CD50"&&edge.reference.owner_id==condition.id&&edge.display_owner_id==condition.id,
                "FEM Sketch region lost its yellow color or condition owner");
            if(edge.reference.semantic_key.find("projection:preview:result")!=std::string::npos) {
                ++projected_edges;for(const auto& point:edge.points)require(std::abs(point.z)<1e-9,"FEM region missed its target surface");
            }
        }
        require(region_edges>=4&&(!projected||projected_edges>=4)&&condition==before&&sketch.serialized()==authored,
            "FEM region display omitted its Sketch or modified authored data");
        if(projected) {
            require(mesh.points.size()==4&&region_edges==projected_edges,
                "Committed FEM condition retained the source Sketch");
            for(const auto& point:mesh.points)require(std::abs(point.position.z)<1e-9,
                "Committed FEM point grip left the target surface");
            const auto editing=document::fem_condition_presentation(condition,source,10,true);
            require(editing.points.size()==8&&std::ranges::any_of(editing.edges,[](const auto& edge){
                return edge.reference.semantic_key.starts_with("fem:region:projection:preview:source:");}),
                "FEM editing lost its source Sketch context");
        }
        require(std::ranges::none_of(sketch.viewer_mesh(false).edges,[](const auto& edge){return edge.color=="#F5CD50";}),
            "Ordinary Sketch geometry inherited FEM region color");
        view.clear_selection();view.set_mesh(mesh);view.set_selection_contract({viewer::CandidateKind::Container});
        view.fit_points({{-20,-20,0},{20,20,0}});view.set_camera_state({1,0,0,0,20,0,0,20});
        QMouseEvent away(QEvent::MouseMove,QPointF(20,20),QPointF(view.mapToGlobal(QPoint(20,20))),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&away);application.processEvents();
        const QPointF wire_pixel(250,216);
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),wire_pixel,QColor("#F5CD50"),3),
            "FEM Sketch region is not painted yellow");
        const auto candidates=view.selection_candidates_at(wire_pixel);
        require(std::ranges::any_of(candidates,[](const auto& c){return c.kind==viewer::CandidateKind::Container&&c.owner_id=="region";}),
            "FEM Sketch region cannot select its owning condition");
        view.confirm_container("region");application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),wire_pixel,interaction::selected,3),
            "FEM Sketch region did not retain ordinary selection feedback");
        view.clear_selection();view.set_mesh({},false);view.set_transient_context_mesh(mesh);
        application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),wire_pixel,QColor("#F5CD50"),3),
            "Pending FEM Sketch region does not match ordinary region color");
        view.set_transient_context_mesh({});
    }
    for(int kind=0;kind<7;++kind) {
        document::FemCondition condition;condition.id="marker";condition.name="Marker";
        condition.kind=static_cast<document::FemConditionKind>(std::min(kind,5));condition.placement.rotation_x=90;
        if(kind==5)condition.distance=document::FemDistanceMeasurement{{"a","b"},{{{-5,0,0},{5,0,0}}},true};
        auto mesh=document::fem_condition_presentation(condition,{});
        require(!mesh.edges.empty()&&std::ranges::all_of(mesh.edges,[](const auto& edge){return edge.color=="#F5CD50";}),
            "FEM marker strokes do not use dimension yellow");
        if(kind==6)for(auto& edge:mesh.edges){edge.reference.semantic_key="render:marker:0";edge.overlay=false;}
        mesh.constraint_markers.front().reference.semantic_key=kind==6?"render:label":"fem:label";
        mesh.constraint_markers.front().position={0,0,0};
        view.clear_selection();view.set_mesh(mesh);view.set_selection_contract({viewer::CandidateKind::Container});
        view.fit_points({{-20,-20,0},{20,20,0}});view.set_camera_state({1,0,0,0,20,0,0,20});
        QMouseEvent away(QEvent::MouseMove,QPointF(20,20),QPointF(view.mapToGlobal(QPoint(20,20))),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&away);application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{283,164},QColor("#F5CD50"),6),
            "FEM/Render label does not use dimension yellow");
        view.confirm_container("marker");application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{283,164},interaction::selected,6),
            "Selected FEM/Render label did not follow its object highlight");
    }
    view.set_selection_contract({viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis});
    for(const auto& key:endpoint_keys) {
        kernel::ViewerMesh mesh;
        kernel::ViewerPoint endpoint{{0,0,0},{"axis-feature",key,{}}};
        endpoint.display_owner_id="axis-feature";endpoint.always_visible=true;
        mesh.points.push_back(endpoint);mesh.original_references.points.push_back(endpoint);
        const auto parent=kernel::axis_endpoint_parent_key(key);
        require(!parent.empty(),"Axis endpoint family has no parent Axis identity");
        view.clear_selection();view.set_mesh(mesh);view.show();view.raise();
        QMouseEvent away(QEvent::MouseMove,QPointF(20,20),QPointF(view.mapToGlobal(QPoint(20,20))),
            Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(&view,&away);
        application.processEvents();
        require(!framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},QColor(173,110,46),5),
            "Reference entry displayed every Axis endpoint while the pointer was distant");
        require(!framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},QColor(0,0,0),5),
            "A copied Axis endpoint was drawn as an ordinary black point");
        const auto candidates=view.selection_candidates_at({250,180});
        require(std::ranges::any_of(candidates,[&](const auto& candidate) {
            return candidate.kind==viewer::CandidateKind::Vertex&&candidate.owner_id=="axis-feature"&&
                candidate.semantic_key==key;
        }),"A hidden Axis endpoint is unavailable to the proximity picker");
        QMouseEvent near(QEvent::MouseMove,QPointF(250,180),QPointF(view.mapToGlobal(QPoint(250,180))),
            Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(&view,&near);
        application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},interaction::hover,6),
            "A nearby Axis endpoint did not appear under the pointer");
        view.confirm_reference("axis-feature",key,{},viewer::CandidateKind::Vertex);application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},interaction::selected,6),
            "A confirmed Axis endpoint did not remain visible");
    }
    }
    application.setPalette(original_palette);application.setStyleSheet(original_style);
    view.set_reference_visibility(viewer::ReferenceVisibility::AxisPoints,true);
    kernel::ViewerMesh solid;
    {
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_circle(0,0,1));
        auto mesh=sketch.viewer_mesh();mesh.vertices={{-2,-2,0},{2,2,0}};
        for(auto& edge:mesh.edges)edge.display_owner_id="sketch-container";
        view.set_mesh(mesh);view.set_active_sketch_owner({});view.set_selection_contract({viewer::CandidateKind::Container});
        view.confirm_container("sketch-container");application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},QColor("#00D1FF"),4),
            "Selecting the Sketch container omitted its owned circle-center point");
    }
    solid.vertices={{-10,-10,-10},{10,-10,-10},{10,10,-10},{-10,10,-10},
        {-10,-10,10},{10,-10,10},{10,10,10},{-10,10,10}};
    solid.triangles={0,2,1,0,3,2,4,5,6,4,6,7,0,1,5,0,5,4,1,2,6,1,6,5,2,3,7,2,7,6,3,0,4,3,4,7};
    kernel::ViewerEdge cut;cut.points={{-5,0,0},{5,0,0}};cut.overlay=true;cut.color="#AD6E2E";cut.reference={"section","section:sketch",{}};
    solid.edges.push_back(cut);view.set_mesh(solid);view.clear_selection();application.processEvents();
    require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{250,180},QColor(173,110,46),8),
        "Section sketch inside a solid is hidden by depth testing");
    view.hide();
}

void verify_rejected_placement_values(QApplication& application) {
    using namespace zima;
    struct Host final : ui::PropertiesSubWindow {
        explicit Host(QWidget* parent) : PropertiesSubWindow("Placement", parent) {}
        bool submit() override { return true; }
    };
    const auto source = document::PartDocument::create_default();
    const auto computations = kernel::body_calculation_count.load();
    for (const char* language : {"cs", "en", "de", "fr", "ru"}) {
        QTemporaryDir fixture;
        { QSettings config(fixture.filePath("config.ini"), QSettings::IniFormat);
          config.setValue("Application/Language", language);
          config.setValue("Paths/Localization", QString::fromStdString((std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization").generic_string()));
          config.sync(); }
        const auto settings = app::ApplicationSettings::load(fixture.path());
        const auto message = QStringLiteral("Zadanou hodnotu nelze vyřešit. Byla obnovena předchozí platná hodnota.");
        require(settings.language == language && settings.qt_translations.contains(message), "Recovery language catalogue is unavailable");
        app::apply_application_translations(application, settings);
        app::apply_application_appearance(application, settings);
        for (const bool point_policy : {false, true}) for (const double side : {-1., 1.}) {
            auto geometry = source.origin_viewer_mesh().original_references;
            auto surface = std::make_shared<kernel::SurfaceGeometry>();
            surface->kind = kernel::SurfaceGeometry::Kind::Cylinder;
            surface->radius = 30; surface->axis = {0, 0, 1}; surface->radial = {1, 0, 0};
            kernel::FaceReference face{"support", "skin", {}}; face.surface = surface;
            geometry.triangle_references.push_back(face);
            QWidget parent; parent.resize(1200, 900); parent.show(); Host host(&parent);
            ui::ContainerPlacementSection section(&host, host.content_layout(), true, true);
            section.install_dof_label(host.content_layout());
            document::Placement seed; seed.x = 6.123456789;
            seed.y = side * std::sqrt(900 - seed.x * seed.x); seed.z = 2;
            section.initialize_numeric_values(seed);
            section.initialize_from_references({{{}, "support", "skin", 0, true},
                {{}, source.document_id + ":origin", "origin:plane:yz", seed.x, true},
                {{}, source.document_id + ":origin", "origin:plane:xy", seed.z, true}}, {});
            section.set_branch_geometry_resolver([&]() -> const auto& { return geometry; });
            section.set_point_circle_plane_policy(point_policy);
            int previews = 0;
            const auto update = [&] {
                ++previews;
                auto p = section.numeric_placement(); p.references = section.combined_references(3);
                kernel::Vec3 base; bool driven = false;
                const bool valid = (point_policy ? document::resolve_point_placement : document::resolve_placement)(p, geometry, &base, &driven);
                section.set_translation_constraint_state(document::point_constraint_state(p.references, geometry, {p.x,p.y,p.z}), {p.x,p.y,p.z});
                section.set_rotation_constraint_state(document::orientation_constraint_state(p.references, geometry, true, {p.x,p.y,p.z}));
                section.set_orientation_base_rotation(base, driven);
                section.set_resolved_rotation({p.rotation_x,p.rotation_y,p.rotation_z}, valid);
            };
            section.set_changed_callback(update); update(); host.show(); application.processEvents();
            auto* field = qobject_cast<QDoubleSpinBox*>(section.reference_table()->cellWidget(1,3));
            require(field && field->isEnabled(), "Recovery offset editor missing");
            auto* ok = host.buttons()->button(QDialogButtonBox::Ok);
            require(ok->isEnabled(), "Recovery fixture is not solvable");
            for (double valid : {6.123456789, 12., -8.}) {
                if (valid != 6.123456789) {
                    const auto before = previews;
                    require(section.set_reference_offset(1, valid), "A valid offset was rejected after recovery");
                    require(previews == before + 1, "A valid offset performed more than one preview calculation");
                }
                const auto before = section.numeric_placement();
                const auto references = section.combined_references(3);
                const double displayed = field->value();
                for (double invalid : {31., -31.}) {
                    const auto count = previews;
                    require(!section.set_reference_offset(1, invalid), "An impossible offset was accepted");
                    require(previews == count + 2, "Recovery did not reuse one failed solve and one restored preview");
                    require(field->value() == displayed && section.combined_references(3) == references,
                        "Rejected offset lost the exact previous reference value or branch");
                    require(section.numeric_placement() == before && ok->isEnabled(), "Rejected offset changed the frame or blocked further confirmation");
                    require(section.reference_status_label()->text() == settings.qt_translations.value(message),
                        "Recovery feedback is missing or not localized");
                    const auto p = section.numeric_placement();
                    require(std::abs(p.x-valid) < 1e-8 && std::abs(p.x*p.x+p.y*p.y-900) < 1e-7 &&
                        std::abs(p.z-2) < 1e-8 && p.y*side > 0, "Recovered point violates its exact supports or changes side");
                }
            }
            field->setReadOnly(true);
            require(!section.set_reference_offset(1, 4), "Read-only offset became editable");
            field->setReadOnly(false);
            // Source loss is not an invalid value edit: preserve the definition
            // so that it can be repaired through intermediate unresolved values.
            surface->radius = 1; update(); require(!ok->isEnabled(), "Unresolved source unexpectedly accepted");
            require(section.set_reference_offset(1, 5) && field->value() == 5,
                "An unresolved draft cannot be repaired through an intermediate value");
            require(section.set_reference_offset(1, .5) && ok->isEnabled(), "Repairing an unresolved draft failed");
            host.reject(); application.processEvents();
        }
    }
    require(kernel::body_calculation_count.load() == computations, "Offset recovery calculated material geometry");
    app::apply_application_translations(application, app::ApplicationSettings::load());
    app::apply_application_appearance(application, app::ApplicationSettings{});
    std::cout << "Placement offset recovery: both branches, repeated invalid/valid edits, exact values, preview counts, read-only and unresolved repair, five languages passed\n";
}

int verify_stable_placement_rows() {
    for (bool alternate_units : {false, true}) {
        QWidget host;
        host.setProperty("zimaDocumentUnits", QVariantMap{
            {"Length", alternate_units ? "in" : "mm"}, {"Angle", alternate_units ? "rad" : "deg"}});
        auto* layout = new QVBoxLayout(&host);
        zima::ui::ContainerPlacementSection section(&host, layout, true, true);
        const auto steps = [](QDoubleSpinBox* field) {
            require(field, "Placement numeric field missing");
            field->setValue(0);
            for (double expected : {-1., -2.}) {
                field->stepDown();
                require(std::abs(field->value() - expected) < 1e-10, "Placement negative step was refined");
            }
            for (double expected : {-1., 0., 1., 2.}) {
                QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
                QApplication::sendEvent(field, &up);
                require(std::abs(field->value() - expected) < 1e-10, "Placement step changed across zero or display units");
            }
            field->setValue(.125);
            field->stepDown();
            require(std::abs(field->value() + .875) < 1e-10, "Placement fixed step rounded an authored fraction");
            field->stepUp();
            require(std::abs(field->value() - .125) < 1e-10, "Placement opposite step lost precision");
        };
        for (const char* name : {"containerPlacementX", "containerPlacementY", "containerPlacementZ",
                "containerRotationOffsetX", "containerRotationOffsetY", "containerRotationOffsetZ"})
            steps(host.findChild<QDoubleSpinBox*>(name));
        const auto source = zima::document::PartDocument::create_default();
        const auto geometry = source.origin_viewer_mesh().original_references;
        section.set_branch_geometry_resolver([&]() -> const auto& { return geometry; });
        QString error;
        require(section.set_reference(0, {{}, source.document_id + ":origin", "origin:plane:xy", 0, true},
            "XY", &error), "Placement step fixture rejected its plane");
        for (int reopen = 0; reopen < 2; ++reopen) {
            auto* field = dynamic_cast<QDoubleSpinBox*>(section.reference_table()->cellWidget(0, 3));
            steps(field);
            require(std::abs(section.references().front().offset - .125) < 1e-10,
                "Reference offset steps did not update the private definition");
            const auto saved = section.combined_references(3);
            section.initialize_from_references(saved, {});
            require(section.combined_references(3) == saved, "Rebuilding placement rows changed fractional values");
        }
    }
    {
        using namespace zima;
        const auto source=document::PartDocument::create_default();
        for(const auto kind:{kernel::SurfaceGeometry::Kind::Cylinder,kernel::SurfaceGeometry::Kind::Cone,kernel::SurfaceGeometry::Kind::Sphere}) {
            auto geometry=source.origin_viewer_mesh().original_references;
            auto surface=std::make_shared<kernel::SurfaceGeometry>();surface->kind=kind;
            surface->radius=30;surface->axis={0,0,1};surface->radial={1,0,0};surface->semi_angle=.2;
            kernel::FaceReference face{"curved","skin",{}};face.surface=surface;geometry.triangle_references.push_back(face);
            QWidget host;auto* layout=new QVBoxLayout(&host);
            ui::ContainerPlacementSection section(&host,layout,true,true);
            section.set_branch_geometry_resolver([&]()->const auto& {return geometry;});
            document::Placement placement;placement.x=30;placement.z=5;section.initialize_numeric_values(placement);
            document::ConstructionReference first{{},"curved","skin",0,true};
            first.orientation_drives_rotation=true;first.orientation_role="top";first.picked_position=std::array<double,3>{30,0,5};
            QString error;require(section.set_reference(0,first,"Curved face",&error),"Curved placement reference rejected");
            const auto normal_reference=section.references().front();
            const auto same_normal=[&] {
                const auto& current=section.references().front();
                return current.owner_id==normal_reference.owner_id&&current.semantic_key==normal_reference.semantic_key&&
                    current.orientation_drives_rotation==normal_reference.orientation_drives_rotation&&
                    current.orientation_role==normal_reference.orientation_role&&current.flip==normal_reference.flip;
            };
            require(section.set_reference(1,{{},source.document_id+":origin","origin:plane:yz",0,true},"YZ",&error)&&
                section.set_reference(2,{{},source.document_id+":origin","origin:plane:xy",0,true},"XY",&error),"Curved placement positioning references rejected");
            require(same_normal()&&!section.references()[1].orientation_drives_rotation&&
                !section.references()[2].orientation_drives_rotation,"Position entry automatically changed the curved face normal");
            auto* box=section.reference_table()->cellWidget(1,5)->findChild<QCheckBox*>();
            require(box&&box->isEnabled()&&!box->isChecked(),"Secondary curved-face orientation is not explicitly available");
            box->click();require(section.references()[1].orientation_drives_rotation,"Manual curved-face orientation was disabled");
            const auto persisted=section.combined_references(3);section.initialize_from_references(persisted,{});
            require(section.combined_references(3)==persisted,"Reopening replaced explicit curved-face orientation");
            section.reference_table()->cellWidget(1,5)->findChild<QCheckBox*>()->click();
            require(!section.references()[1].orientation_drives_rotation&&same_normal(),
                "Removing explicit secondary orientation changed the curved normal reference");
        }
    }
    {
        using namespace zima;
        const auto source=document::PartDocument::create_default();
        const auto geometry=source.origin_viewer_mesh().original_references;
        std::array<std::string,3> keys{"origin:plane:xy","origin:plane:xz","origin:plane:yz"};
        do {
            QWidget parent;auto* layout=new QVBoxLayout(&parent);
            ui::ContainerPlacementSection section(&parent,layout,true,true);
            section.set_branch_geometry_resolver([&]()->const auto& {return geometry;});
            QString error;
            for(unsigned cycle=0;cycle<2;++cycle) {
                for(unsigned i=0;i<3;++i) {
                    require(section.set_reference(i,{{},source.document_id+":origin",keys[i],0,true},QString::fromStdString(keys[i]),&error),"Cannot select placement plane");
                    require(document::orientation_constraint_remaining_dof(section.combined_references(3),geometry,true)==(i==0?1:0),
                        "New manual planes did not automatically complete orientation");
                }
                require(document::point_constraint_remaining_dof(section.combined_references(3),geometry)==0,
                    "Three independent planes did not constrain position");
                auto* table=section.reference_table();
                auto* second=table->cellWidget(1,5)->findChild<QCheckBox*>();
                require(second&&second->isEnabled()&&second->isChecked(),"Automatic orientation cannot be disabled manually");
                second->click();
                require(document::orientation_constraint_remaining_dof(section.combined_references(3),geometry,true)==1&&
                    section.references()[0].orientation_drives_rotation,"Disabling TOP removed the independent FRONT choice");
                second=table->cellWidget(1,5)->findChild<QCheckBox*>();second->click();
                require(document::orientation_constraint_remaining_dof(section.combined_references(3),geometry,true)==0,
                    "Re-enabling TOP did not restore the frame");
                const auto persisted=section.combined_references(3);
                section.initialize_from_references(persisted,{});
                require(section.combined_references(3)==persisted,"Reopening placement changed stored reference choices");
                for(unsigned i=0;i<3;++i)table->cellWidget(i,0)->findChild<QPushButton*>()->click();
                require(section.combined_references(3).empty(),"Clearing placement retained an orientation twin");
            }
        }while(std::next_permutation(keys.begin(),keys.end()));
        QWidget parent;auto* layout=new QVBoxLayout(&parent);
        ui::ContainerPlacementSection section(&parent,layout,true,true);
        auto parallel_geometry=geometry;
        for(const auto& face:geometry.triangle_references) {auto copy=face;copy.owner_id="parallel";parallel_geometry.triangle_references.push_back(copy);}
        const auto offset=parallel_geometry.vertices.size();
        parallel_geometry.vertices.insert(parallel_geometry.vertices.end(),geometry.vertices.begin(),geometry.vertices.end());
        for(auto index:geometry.triangles)parallel_geometry.triangles.push_back(index+offset);
        section.set_branch_geometry_resolver([&]()->const auto& {return parallel_geometry;});QString error;
        require(section.set_reference(0,{{},source.document_id+":origin","origin:plane:xy",0,true},"XY",&error)&&
            section.set_reference(1,{{},"parallel","origin:plane:xy",0,true},"Parallel XY",&error)&&
            !section.references()[1].orientation_drives_rotation&&
            section.set_reference(2,{{},source.document_id+":origin","origin:plane:xz",0,true},"XZ",&error)&&
            section.references()[2].orientation_drives_rotation,"Parallel plane consumed the automatic TOP choice");
    }
    QWidget host;
    auto* layout = new QVBoxLayout(&host);
    zima::ui::ContainerPlacementSection placement(&host, layout, true, true);
    host.resize(660,500);host.show();QApplication::processEvents();
    auto* numeric_panel=host.findChild<QWidget*>("containerPlacementNumericPanel");
    require(numeric_panel!=nullptr,"Placement numeric panel is missing");
    auto* numeric_toggle=host.findChild<QPushButton*>("numericPlacementToggle");
    require(numeric_toggle&&numeric_panel->isHidden()&&!numeric_toggle->isChecked(),
        "Numeric placement must start collapsed");
    auto* numeric_x=placement.translation_fields()[0];
    require(zima::ui::is_visible_or_collapsed_numeric_editor(numeric_x),
        "Collapsed numeric placement disabled View dimension entry");
    numeric_x->hide();
    require(!zima::ui::is_visible_or_collapsed_numeric_editor(numeric_x),
        "Disclosure enabled a command-hidden numeric field");
    numeric_x->show();host.hide();
    require(!zima::ui::is_visible_or_collapsed_numeric_editor(numeric_x),
        "Disclosure enabled numeric entry in a hidden dialog");
    host.show();QApplication::processEvents();
    int visibility_changes{};placement.set_changed_callback([&]{++visibility_changes;});
    const auto numeric_before=placement.numeric_placement();
    numeric_toggle->click();QApplication::processEvents();
    numeric_toggle->click();QApplication::processEvents();
    numeric_toggle->click();QApplication::processEvents();
    require(numeric_panel->isVisible()&&visibility_changes==0&&placement.numeric_placement()==numeric_before,
        "Expanding numeric placement changed its definition or recalculated preview");
    placement.set_changed_callback({});
    for(int i=0;i<3;++i) {
        const auto position=placement.translation_fields()[i]->geometry();
        const auto absolute=placement.rotation_fields()[i]->geometry();
        const auto correction=placement.rotation_offset_fields()[i]->geometry();
        require(position.y()==absolute.y()&&absolute.y()==correction.y()&&
            position.right()<absolute.left()&&absolute.right()<correction.left(),
            "Placement position, absolute rotation and correction are not aligned in three columns");
        require(numeric_panel->rect().contains(correction)&&position.width()>=100,
            "Compact placement fields are clipped or unreadable");
    }
    QString error;
    require(placement.set_reference(0, {{}, "source", "face", 2, true},
        "Face", &error), "Cannot create placement row fixture");
    auto* table = placement.reference_table();
    QPointer<QWidget> offset = table->cellWidget(0, 2);
    auto* reference = table->item(0, 1);
    require(table->rowCount() == 2, "Missing next reference row");
    zima::document::PointConstraintState state;
    state.remaining_dof = 3;
    for (int i = 0; i < 30; ++i) {
        placement.set_translation_constraint_state(state, {});
        placement.set_remaining_rotation_dof(3);
        require(offset && table->cellWidget(0, 2) == offset &&
            table->item(0, 1) == reference,
            "Unchanged placement state rebuilt reference widgets");
    }
    placement.set_remaining_translation_dof(0);
    require(table->rowCount() == 2, "Rotation DOF lost the next position row");
    placement.set_remaining_rotation_dof(0);
    require(table->rowCount() == 1, "Fully constrained placement kept an empty row");
    placement.set_remaining_rotation_dof(1);
    require(table->rowCount() == 2, "Rotation-only change did not restore an empty row");
    require(placement.set_reference(1, {{}, "source", "edge", 0, false},
        "Edge", &error), "Cannot add second reference");
    require(placement.set_reference(2, {{}, "source", "point", 0, false},
        "Point", &error), "Cannot add third reference");
    state.third_point_is_station = true;
    placement.set_translation_constraint_state(state, {});
    require(table->item(2, 1)->text().contains("poloha podél hrany"),
        "Third-point station label did not update");
    state.third_point_is_station = false;
    placement.set_translation_constraint_state(state, {});
    require(!table->item(2, 1)->text().contains("poloha podél hrany"),
        "Third-point station label remained after state changed");
    require(placement.set_reference(0, {{}, "replacement", "face", 7, true},
        "Replacement", &error), "Cannot replace reference");
    require(table->item(0, 1)->text().contains("Replacement") &&
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3))->value() == 7,
        "Reference replacement did not refresh its label and offset");
    placement.set_remaining_translation_dof(0);
    placement.set_remaining_rotation_dof(0);
    std::vector<std::size_t> reference_requests;
    placement.set_reference_request_callback([&](auto index) { reference_requests.push_back(index); });
    emit table->cellClicked(0, 1);
    require(reference_requests == std::vector<std::size_t>{0},
        "Fully constrained placement blocked a populated reference replacement");
    auto* remove = table->cellWidget(1, 0)->findChild<QPushButton*>();
    require(remove && remove->isEnabled(), "Fully constrained placement blocked removal");
    remove->click();
    require(!table->item(1, 1)->flags().testFlag(Qt::ItemIsEnabled),
        "A hole can accept more references while placement is fully constrained");
    emit table->cellClicked(1, 1);
    require(reference_requests == std::vector<std::size_t>{0},
        "Removing a redundant reference armed a fully constrained row");
    placement.set_remaining_rotation_dof(1);
    require(table->item(1, 1)->flags().testFlag(Qt::ItemIsEnabled),
        "An available degree of freedom did not reopen the removed row");
    emit table->cellClicked(1, 1);
    require(reference_requests == std::vector<std::size_t>{0, 1} &&
        placement.set_reference(1, {{}, "source", "edge", 0, false}, "Edge", &error),
        "Cannot enter a reference after releasing a degree of freedom");
    placement.set_remaining_rotation_dof(0);
    placement.set_changed_callback([&] {
        if (placement.populated_references().size() == 2)
            placement.set_remaining_translation_dof(1);
    });
    table->cellWidget(1, 0)->findChild<QPushButton*>()->click();
    require(table->item(1, 1)->flags().testFlag(Qt::ItemIsEnabled) &&
        reference_requests == std::vector<std::size_t>{0, 1, 1},
        "Removing a required reference did not reopen and arm its row");
    placement.set_changed_callback({});
    require(placement.set_reference(1, {{}, "source", "edge", 0, false}, "Edge", &error),
        "Cannot restore the removed reference");
    placement.set_reference_request_callback({});
    // Display rounding must not become an authored placement edit on OK.
    for(auto* field:placement.translation_fields())dynamic_cast<zima::ui::UnitDoubleSpinBox*>(field)->set_display_decimals(3);
    zima::document::Placement precise;
    precise.x=100.123456789;precise.y=2.987654321;precise.z=-155.508836352;
    placement.initialize_numeric_values(precise);
    auto values=placement.numeric_placement();
    require(values.x==precise.x&&values.y==precise.y&&values.z==precise.z,
        "Opening placement quantized untouched coordinates to display precision");
    state.constrained_axes={true,false,true};state.remaining_dof=1;
    const zima::kernel::Vec3 resolved{101.987654321,99.,-156.123456789};
    placement.set_translation_constraint_state(state,resolved);
    values=placement.numeric_placement();
    require(values.x==resolved.x&&values.y==precise.y&&values.z==resolved.z,
        "Resolved placement lost precision or overwrote an unconstrained coordinate");
    placement.translation_fields()[1]->setValue(7.25);
    values=placement.numeric_placement();
    require(values.x==resolved.x&&values.y==7.25&&values.z==resolved.z,
        "A manual coordinate edit reused a stale precise value");
    placement.translation_fields()[1]->setValue(2.988);
    require(placement.numeric_placement().y==2.988,
        "Returning to the old display value resurrected an edited precise coordinate");
    placement.translation_fields()[1]->setValue(7.25);
    const zima::kernel::Vec3 replaced{102.111111111,99.,-157.222222222};
    placement.set_translation_constraint_state(state,replaced);
    values=placement.numeric_placement();
    require(values.x==replaced.x&&values.y==7.25&&values.z==replaced.z,
        "A new reference solution reused previous precise coordinates");
    precise.x=4.444444444;placement.initialize_numeric_values(precise);
    values=placement.numeric_placement();
    require(values.x==precise.x&&values.y==precise.y&&values.z==precise.z,
        "Reinitializing placement retained the previous reference solution");
    for(auto* field:placement.rotation_fields())dynamic_cast<zima::ui::UnitDoubleSpinBox*>(field)->set_display_decimals(2);
    for(auto* field:placement.rotation_offset_fields())dynamic_cast<zima::ui::UnitDoubleSpinBox*>(field)->set_display_decimals(2);
    precise.absolute_rotation_x=12.3456789;precise.absolute_rotation_y=-3.654321;
    precise.absolute_rotation_z=.000123456;
    precise.rotation_offset_x=85.4501346909;precise.rotation_offset_y=-2.3456789;precise.rotation_offset_z=-0.;
    precise.rotation_x=-94.5498653091;precise.rotation_y=7.123456789;precise.rotation_z=-.000123456;
    precise.orientation_back=true;precise.orientation_quarter_turns=3;
    placement.initialize_numeric_values(precise);values=placement.numeric_placement();
    const auto exact_angles=[&](const zima::document::Placement& value) {
        require(value.absolute_rotation_x==precise.absolute_rotation_x&&value.absolute_rotation_y==precise.absolute_rotation_y&&
            value.absolute_rotation_z==precise.absolute_rotation_z&&value.rotation_offset_x==precise.rotation_offset_x&&
            value.rotation_offset_y==precise.rotation_offset_y&&value.rotation_offset_z==precise.rotation_offset_z&&
            std::signbit(value.rotation_offset_z),"Opening placement quantized authored angles or lost signed zero");
    };
    exact_angles(values);
    zima::document::OrientationConstraintState angular;angular.remaining_dof=1;angular.constrained_axes={true,false,true};
    placement.set_rotation_constraint_state(angular);
    require(placement.numeric_placement().rotation_offset_x==precise.rotation_offset_x,
        "Initial DOF refresh cleared the loaded correction before reference resolution");
    placement.set_orientation_base_rotation({17.123456789,0,23.987654321},true);
    placement.set_resolved_rotation({precise.rotation_x,precise.rotation_y,precise.rotation_z});
    values=placement.numeric_placement();
    require(values.absolute_rotation_x==17.123456789&&values.absolute_rotation_y==precise.absolute_rotation_y&&
        values.absolute_rotation_z==23.987654321&&values.rotation_offset_x==precise.rotation_offset_x&&
        values.rotation_offset_y==precise.rotation_offset_y&&values.rotation_x==precise.rotation_x,
        "Reference refresh rounded an angle or changed a free-axis parameter");
    placement.rotation_offset_fields()[0]->setValue(86.25);
    require(placement.numeric_placement().rotation_offset_x==86.25,"Manual correction reused the loaded precise value");
    placement.rotation_offset_fields()[0]->setValue(85.45);
    require(placement.numeric_placement().rotation_offset_x==85.45,"Returning to the old display restored a stale precise correction");
    placement.rotation_fields()[1]->setValue(-3.5);placement.rotation_fields()[1]->setValue(-3.65);
    require(placement.numeric_placement().absolute_rotation_y==-3.65,"Manual free-axis rotation reused a stale precise angle");
    placement.set_orientation_base_rotation({},false);values=placement.numeric_placement();
    require(values.absolute_rotation_x==precise.rotation_x&&values.absolute_rotation_y==precise.rotation_y&&
        values.absolute_rotation_z==precise.rotation_z&&values.rotation_offset_x==0&&values.rotation_offset_y==0&&
        values.rotation_offset_z==0&&!values.orientation_back&&values.orientation_quarter_turns==0,
        "Removing orientation rounded the retained frame or reapplied its correction");
    placement.initialize_numeric_values(precise);exact_angles(placement.numeric_placement());
    {const QSignalBlocker blocker(placement.rotation_offset_fields()[0]);placement.rotation_offset_fields()[0]->setValue(0);}
    require(placement.numeric_placement().rotation_offset_x==0,"A blocked programmatic reset reused the loaded correction");
    std::cout << "Stable placement rows, DOF transitions and coordinate/angular precision passed\n";
    return 0;
}

#include "sketch_axis_visibility_ui.inc"

void verify_feature_axis_highlight(QApplication& application,QWidget& parent) {
    using namespace zima;
    viewer::MeshView view(&parent);view.setGeometry(0,0,600,500);
    kernel::ViewerMesh mesh;
    mesh.vertices={{-50,-50,0},{50,50,0},{-35,-35,0},{-30,-35,0},{-30,35,0},{-35,35,0}};
    mesh.triangles={2,3,4,2,4,5};
    mesh.triangle_references.assign(2,{"feature","side",{}});
    const auto mirrored_axis=kernel::mirror_source_key("axis-source","axis:primary");
    const auto patterned_axis=std::string("pattern:copy-x1-y0-z0:")+mirrored_axis;
    const std::array<std::string,8> keys{"axis:profile:1","axis:profile:from:ellipse",
        "centerline:from:origin:profile","centerline:from:centroid:profile",
        mirrored_axis,patterned_axis,
        "axis:profile:1","axis:profile:1"};
    const auto axis_y=[](std::size_t index) {return -35.+10.*double(index);};
    for(std::size_t i=0;i<keys.size();++i) {
        const double y=axis_y(i);
        const std::string owner=i==6?"other-feature":"feature",path=i==7?"other-instance":"";
        mesh.axes.push_back({{0,y,0},{1,0,0},40,{owner,keys[i],path}});
        for(const double x:{-20.,20.}) {
            kernel::ViewerPoint point;point.position={x,y,0};
            const auto source_point="profile:path-point:"+
                std::string(x<0?"start:from:":"end:from:")+"axis:primary";
            const auto key=i==4?kernel::mirror_source_key("axis-source",source_point):
                i==5?std::string("pattern:copy-x1-y0-z0:")+
                    kernel::mirror_source_key("axis-source",source_point):
                "profile:path-point:"+std::string(x<0?"start:from:":"end:from:")+keys[i];
            point.reference={owner,key,path};
            point.display_owner_id=owner;mesh.points.push_back(point);
        }
    }
    const kernel::Vec3 feature_marker_position{42,42,0};
    kernel::ViewerPoint feature_marker;
    feature_marker.position=feature_marker_position;
    feature_marker.reference={"feature","point",{}};
    feature_marker.display_owner_id="feature";
    feature_marker.always_visible=false;
    feature_marker.label="Feature";
    mesh.points.push_back(feature_marker);
    mesh.original_references.axes=mesh.axes;
    view.set_mesh(mesh);auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;
    view.set_camera_state(camera);view.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);
    view.show();view.raise();application.processEvents();
    const auto project=[&](double x,double y) {
        const double unit=view.world_tolerance_for_pixels(1);
        return QPointF(view.width()/2.+x/unit,view.height()/2.-y/unit);
    };
    const auto check_lines=[&](int selected) {
        const auto frame=view.grabFramebuffer();
        for(int i=0;i<8;++i) {
            const auto center=project(0,axis_y(i));
            const double scale=double(frame.width())/view.width();int azure=0,brown=0;
            // Inspect the middle of each line, never its endpoint markers.
            for(int y=qRound((center.y()-2)*scale);y<=qRound((center.y()+2)*scale);++y)
                for(int x=qRound((center.x()-30)*scale);x<=qRound((center.x()+30)*scale);++x) {
                    const auto color=frame.pixelColor(x,y);
                    if(color.red()<35&&color.green()>170&&color.blue()>210)++azure;
                    if(std::abs(color.red()-173)<25&&std::abs(color.green()-110)<25&&std::abs(color.blue()-46)<25)++brown;
                }
            const bool expected=selected==1?i<6:selected==2?i==0:false;
            require(expected?azure>5:azure==0,"Whole-feature selection did not highlight exactly its own axis lines");
            if(!expected&&brown<=5) {
                std::cerr<<"Axis row "<<i<<" key="<<keys[i]<<" has brown pixels="<<brown<<'\n';
                frame.save("feature-axis-color-failure.png");
            }
            if(!expected)require(brown>5,"Unselected profile axis line lost its normal presentation");
            for(const double x:{-20.,20.})
                require(framebuffer_contains_color_near(frame,view.size(),project(x,axis_y(i)),expected?QColor("#00D1FF"):QColor(173,110,46),3),
                    "Automatic/origin/centroid axis endpoint does not follow its axis color");
        }
        // Labels sit beyond the endpoint-marker radius, so a marker or
        // centerline stroke cannot satisfy this independent pixel check.
        const QColor centroid_color=selected==1?QColor("#00D1FF"):QColor(173,110,46);
        for(double x:{-19.,19.})
            require(framebuffer_contains_color_near(frame,view.size(),project(x,axis_y(3))+QPointF(11,-11),centroid_color,4),
                "Centroid axis lost T at one of its actual endpoints");
        require(view.property("paintedProfileCentroidLabelCount").toULongLong()==2,
            "Feature Text did not publish exactly two centroid endpoint labels");
    };
    {
        auto point_hidden=mesh;
        point_hidden.points.back().label.clear();
        view.set_mesh(point_hidden,false);application.processEvents();
        const auto hidden=view.grabFramebuffer();
        require(!framebuffer_contains_color_near(hidden,view.size(),
            project(feature_marker_position.x,feature_marker_position.y),
            QColor(173,110,46),4),
            "Disabled Feature Point remained visible beside its profile axes");
        point_hidden.points.back().always_visible=true;
        view.set_mesh(point_hidden,false);application.processEvents();
        require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),
            project(feature_marker_position.x,feature_marker_position.y),
            QColor(173,110,46),4),
            "Feature Point checkbox cannot reveal the Feature origin marker");
        auto text_hidden=mesh;text_hidden.points.back().label.clear();
        view.set_mesh(text_hidden,false);application.processEvents();
        static_cast<void>(view.grabFramebuffer());
        require(view.property("paintedProfileCentroidLabelCount").toULongLong()==0,
            "Centroid T remained visible after disabling Feature Text");
        view.set_mesh(mesh,false);application.processEvents();
    }
    check_lines(0);view.confirm_container("feature");application.processEvents();check_lines(1);
    view.grabFramebuffer().save("feature-axis-selected.png");
    view.clear_selection();application.processEvents();check_lines(0);
    const auto p=project(-32,0),global=QPointF(view.mapToGlobal(p.toPoint()));
    QMouseEvent move(QEvent::MouseMove,p,p,global,Qt::NoButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(&view,&move);application.processEvents();
    require(view.hovered_candidate()&&view.hovered_candidate()->owner_id=="feature","Feature View hover fixture missing");
    check_lines(1);
    for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,p,p,global,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&event);
    }
    application.processEvents();require(view.confirmed_candidate()&&view.confirmed_candidate()->owner_id=="feature","Feature View click failed");check_lines(1);
    view.set_selection_contract({viewer::CandidateKind::Axis});
    view.confirm_reference("feature",keys[0],{},viewer::CandidateKind::Axis);application.processEvents();check_lines(2);
    // Restored rotation centerlines retain their authored type through
    // repeated state ancestry and native serialization, in every display mode.
    kernel::BodyResult curved;
    curved.mesh.vertices={{-50,-50,0},{50,50,0}};
    kernel::ViewerEdge arc;
    arc.points={{-25,12,0},{-15,4,0},{0,0,0},{15,4,0},{25,12,0}};
    arc.reference={"feature","centerline:from:centroid:profile",{}};
    arc.display_owner_id="feature";arc.construction=arc.overlay=arc.dash_dot=true;
    curved.mesh.edges.push_back(arc);curved.mesh.original_references.edges=curved.mesh.edges;
    for(const bool start:{true,false}) {
        kernel::ViewerPoint point;point.position=start?arc.points.front():arc.points.back();
        point.reference={"feature","profile:path-point:"+std::string(start?"start:from:":"end:from:")+arc.reference.semantic_key,{}};
        point.display_owner_id="feature";curved.mesh.points.push_back(point);
    }
    curved.mesh.original_references.points=curved.mesh.points;
    for(int state=0;state<4;++state) {
        if(state) {
            auto& reference=curved.mesh.edges.front().reference;
            reference.semantic_key=kernel::solid_state_child_key(reference.owner_id,reference.semantic_key);
            reference.owner_id="state-"+std::to_string(state);
            curved.mesh.original_references.edges=curved.mesh.edges;
            for(auto& point:curved.mesh.points) {
                point.reference.semantic_key=kernel::solid_state_child_key(point.reference.owner_id,point.reference.semantic_key);
                point.reference.owner_id=reference.owner_id;
            }
            curved.mesh.original_references.points=curved.mesh.points;
        }
        for(const bool reopened:{false,true}) {
            const auto packet=reopened?document::load_body_result(document::serialize_body_result(curved)):curved;
            require(packet.mesh.edges.front().construction&&packet.mesh.edges.front().overlay&&packet.mesh.edges.front().dash_dot,
                "Native reopen lost restored rotation centerline style");
            auto display=packet.mesh;
            auto text_marker=feature_marker;text_marker.position={40,40,0};
            display.points.push_back(std::move(text_marker));
            view.set_mesh(std::move(display));view.clear_selection();view.set_selection_contract({});
            for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
                view.set_display_mode(mode);
                view.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);application.processEvents();
                const auto shown=view.grabFramebuffer();
                for(const auto& point:packet.mesh.points)
                    require(framebuffer_contains_color_near(shown,view.size(),project(point.position.x,point.position.y),QColor(173,110,46),3),
                        "Rotation path endpoint lost its brown axis color after state changes or native reopen");
                for(const auto p:{arc.points.front(),arc.points.back()})
                    require(framebuffer_contains_color_near(shown,view.size(),project(p.x,p.y)+QPointF(11,-11),QColor(173,110,46),4),
                        "Centroid rotation path lost T at one endpoint after state change or reopen");
                view.set_reference_visibility(viewer::ReferenceVisibility::Axes,false);application.processEvents();
                const auto hidden=view.grabFramebuffer();
                require(shown!=hidden&&framebuffer_contains_color_near(shown,view.size(),{300,250},QColor(173,110,46),35),
                    "Restored rotation centerline disappeared or ignores axis visibility");
            }
            view.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);
            view.confirm_container("feature");application.processEvents();
            require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),{300,250},QColor("#00D1FF"),35),
                "Restored rotation centerline omitted from authored feature highlighting");
        }
    }
    view.grabFramebuffer().save("build/axis-endpoints-brown.png");
    view.hide();
    {
        viewer::MeshView filter_view(&parent);filter_view.setGeometry(0,0,600,500);
        filter_view.set_mesh(mesh);auto filter_camera=filter_view.camera_state();
        filter_camera[0]=1;filter_camera[1]=filter_camera[2]=filter_camera[3]=0;
        filter_view.set_camera_state(filter_camera);filter_view.show();filter_view.raise();application.processEvents();
        const auto filter_project=[&](double x,double y) {
            const double unit=filter_view.world_tolerance_for_pixels(1);
            return QPointF(filter_view.width()/2.+x/unit,filter_view.height()/2.-y/unit);
        };
        filter_view.set_selection_contract({viewer::CandidateKind::Container});
        filter_view.set_reference_visibility(viewer::ReferenceVisibility::AxisPoints,false);
        const auto face_without_axis_points=filter_view.selection_candidates_at(filter_project(-32,0));
        require(std::ranges::any_of(face_without_axis_points,[](const auto& candidate) {
            return candidate.owner_id=="feature"&&!candidate.marker_derived;
        }),"Hiding axis endpoints suppressed the feature candidate from its visible face");
        filter_view.hide();
    }
    {
        viewer::MeshView sheet_view(&parent);sheet_view.setGeometry(0,0,600,500);
        kernel::ViewerMesh sheet;
        sheet.vertices={{-40,-20,0},{40,-20,0},{40,20,0},{-40,20,0}};
        sheet.triangles={0,1,2,0,2,3};
        sheet.triangle_references.assign(2,{"old-flat","merged-side",{}});
        const auto append_region=[&](double low,double high,const std::string& owner) {
            auto& refs=sheet.original_references;
            const auto base=static_cast<std::uint32_t>(refs.vertices.size());
            refs.vertices.insert(refs.vertices.end(),{{low,-20,0},{high,-20,0},{high,20,0},{low,20,0}});
            refs.triangles.insert(refs.triangles.end(),{base,base+1,base+2,base,base+2,base+3});
            kernel::FaceReference face{owner,"authored-sheet-side",{}};
            face.sheet_owner=owner;face.sheet_role=kernel::SheetFaceRole::SideA;
            refs.triangle_references.push_back(face);refs.triangle_references.push_back(face);
        };
        append_region(-40,0,"old-flat");append_region(0,40,"new-flat");
        append_region(45,60,"consumed-flat");
        sheet.axes.push_back({{20,0,0},{1,0,0},20,{"new-flat","axis:profile:1",{}}});
        kernel::ViewerPoint marker;marker.position={20,0,0};marker.display_owner_id="new-flat";
        marker.reference={"new-flat","profile:path-point:start:from:axis:profile:1",{}};
        sheet.points.push_back(marker);
        sheet_view.set_mesh(std::move(sheet));auto sheet_camera=sheet_view.camera_state();
        sheet_camera[0]=1;sheet_camera[1]=sheet_camera[2]=sheet_camera[3]=0;
        sheet_view.set_camera_state(sheet_camera);sheet_view.set_selection_contract({viewer::CandidateKind::Container});
        sheet_view.set_reference_visibility(viewer::ReferenceVisibility::AxisPoints,false);
        sheet_view.show();sheet_view.raise();application.processEvents();
        const auto sheet_project=[&](double x,double y) {
            const double unit=sheet_view.world_tolerance_for_pixels(1);
            return QPointF(sheet_view.width()/2.+x/unit,sheet_view.height()/2.-y/unit);
        };
        const auto newer=sheet_view.selection_candidates_at(sheet_project(20,0));
        require(!newer.empty()&&newer.front().owner_id=="new-flat"&&!newer.front().marker_derived,
            "A coplanar merged sheet area cannot select its authored Flat");
        const auto older=sheet_view.selection_candidates_at(sheet_project(-20,0));
        require(!older.empty()&&older.front().owner_id=="old-flat",
            "Sheet operational picking changed the older visible Flat region");
        require(sheet_view.selection_candidates_at(sheet_project(52,0)).empty(),
            "A consumed authored sheet region remained selectable without a visible result surface");
        sheet_view.hide();
    }
    std::cout<<"Feature axis lines and grips retain colors, native persistence and instance/reference isolation\n";
    verify_sketch_axis_visibility(application,parent);
}

#include "interaction_color_verification.inc"

#include "origin_display_ui_contract.inc"
#include "face_wire_ui_contract.inc"
static void verify_curve_presentation(QApplication& application,QWidget& parent) {
        {
            // A large outgoing document is retired asynchronously. Its surface
            // cache must not take ownership of the incoming document's source.
            using namespace zima;
            viewer::MeshView view(&parent);
            kernel::ViewerMesh previous;
            previous.points.reserve(65536);
            for(int i=0;i<65536;++i)
                previous.points.push_back({{double(i%256),double(i/256),0},
                    {"previous","point:"+std::to_string(i),{}},{},false});
            kernel::ViewerMesh incoming;
            incoming.vertices={{0,0,0},{10,0,0},{0,10,0},{20,0,0},{30,0,0},{20,10,0}};
            incoming.triangles={0,1,2,3,4,5};
            incoming.triangle_references={{"solid","face",{}},{"surface","face",{}}};
            incoming.triangle_references.back().surface_result=true;
            auto exact_support=std::make_shared<kernel::SurfaceGeometry>();
            incoming.triangle_references.back().surface=exact_support;
            incoming.original_references.vertices=incoming.vertices;
            incoming.original_references.triangles=incoming.triangles;
            incoming.original_references.triangle_references=incoming.triangle_references;
            for(bool initially_visible:{true,false}) {
                view.set_reference_visibility(viewer::ReferenceVisibility::Surfaces,initially_visible);
                view.set_mesh(previous,false);
                view.set_mesh(incoming,false);
                for(int repetition=0;repetition<3;++repetition) {
                    view.set_reference_visibility(viewer::ReferenceVisibility::Surfaces,false);
                    require(view.mesh().triangles.size()==3&&
                        view.mesh().triangle_references.front().owner_id=="solid"&&
                        view.mesh().original_references.triangles.size()==3,
                        "Surface visibility retained hidden geometry after large scene retirement");
                    view.set_reference_visibility(viewer::ReferenceVisibility::Surfaces,true);
                    require(view.mesh().triangles==incoming.triangles&&
                        view.mesh().original_references.triangles==incoming.triangles&&
                        view.mesh().triangle_references.back().owner_id=="surface"&&
                        view.mesh().triangle_references.back().surface==exact_support&&
                        view.mesh().original_references.triangle_references.back().surface==exact_support,
                        "Large scene retirement lost the incoming surface or its exact reference");
                }
            }
            view.setGeometry(0,0,500,360);
            view.set_view_direction({0,0,1});view.set_display_mode(viewer::DisplayMode::Shaded);
            view.fit_all();view.show();application.processEvents();
            const kernel::SurfaceStyle red{"#FF0000",.5,0},blue{"#0000FF",.5,0};
            view.set_body_surface_styles(red,{},{},{});
            const auto red_image=view.grabFramebuffer();
            const auto batch_count=view.property("surfaceBatchBuildCount").toULongLong();
            require(batch_count>0&&!red_image.isNull(),"Material cache test did not render its scene");
            for(int repetition=0;repetition<3;++repetition) {
                view.set_body_surface_styles(red,{},{},{});
                require(view.grabFramebuffer()==red_image&&
                    view.property("surfaceBatchBuildCount").toULongLong()==batch_count,
                    "Unchanged material inputs rebuilt surface batches or changed rendered pixels");
            }
            view.set_body_surface_styles(blue,{},{},{});
            require(view.grabFramebuffer()!=red_image&&
                view.property("surfaceBatchBuildCount").toULongLong()==batch_count+1,
                "Changed material inputs reused stale surface batches");
            view.set_mesh(incoming,false);view.set_body_surface_styles(blue,{},{},{});
            static_cast<void>(view.grabFramebuffer());
            require(view.property("surfaceBatchBuildCount").toULongLong()==batch_count+2,
                "New geometry failed to invalidate surface batches with unchanged styles");
        }
        // A rounding edge is an overlay, so it must be painted even when no
        // straight route segment is present and the solid edge pass skips it.
        zima::kernel::ViewerMesh rounded_route_mesh;
        rounded_route_mesh.vertices = {{-2,-2,-1},{2,2,1}};
        zima::kernel::ViewerEdge rounded_route_edge;
        rounded_route_edge.reference = {"curve-entity","curve:rounding:point-b",{}};
        rounded_route_edge.display_owner_id = "curve-container";
        rounded_route_edge.overlay = true;
        for (int i=0; i<=24; ++i) {
            const double angle = std::acos(-1.0) * (1.0 + i / 24.0);
            rounded_route_edge.points.push_back({std::cos(angle),1+std::sin(angle),0});
        }
        rounded_route_mesh.edges.push_back(rounded_route_edge);
        zima::kernel::ViewerPoint curve_point{{1,1,0},{"curve-child-origin","point",{}},{},true};
        curve_point.display_owner_id="curve-container";
        rounded_route_mesh.points.push_back(curve_point);
        zima::viewer::MeshView rounded_route_view(&parent);
        rounded_route_view.setGeometry(0,0,500,360);
        rounded_route_view.set_mesh(rounded_route_mesh);
        rounded_route_view.set_view_direction({0,0,1});
        rounded_route_view.show();
        for (const auto mode : {zima::viewer::DisplayMode::Wire,
                zima::viewer::DisplayMode::ShadedWithEdges, zima::viewer::DisplayMode::Shaded}) {
            rounded_route_view.set_display_mode(mode);
            application.processEvents();
            require(framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),
                rounded_route_view.size(),QPointF(250,180),zima::viewer::view_theme(rounded_route_view.palette()).foreground),
                "3D rounding arc is absent from the rendered View");
        }
        rounded_route_view.set_selection_contract({zima::viewer::CandidateKind::Container});
        const auto curve_hits = rounded_route_view.selection_candidates_at({250,180});
        require(!curve_hits.empty() && curve_hits.front().owner_id == "curve-container",
            "Visible 3D Curve is absent from ordinary View hover");
        rounded_route_view.set_geometry_editing_presentation(true, "other-curve");
        application.processEvents();
        require(framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),
            rounded_route_view.size(),QPointF(250,180),zima::viewer::view_theme(rounded_route_view.palette()).foreground),
            "Editing another Curve changed this Curve's neutral colour");
        rounded_route_view.set_geometry_editing_presentation(true, "curve-container", "other-instance");
        application.processEvents();
        require(framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),
            rounded_route_view.size(),QPointF(250,180),zima::viewer::view_theme(rounded_route_view.palette()).foreground),
            "Editing another occurrence changed this Curve's neutral colour");
        rounded_route_view.set_geometry_editing_presentation(true, "curve-container");
        application.processEvents();
        require(framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),
            rounded_route_view.size(),QPointF(250,180),zima::viewer::view_theme(rounded_route_view.palette()).foreground),
            "3D rounding arc did not switch to the neutral editing pen");
        rounded_route_view.set_geometry_editing_presentation(false);
        const auto curve_palette=rounded_route_view.palette();
        auto point_mesh=rounded_route_mesh;
        point_mesh.points.front().position={0,0,0};
        point_mesh.edges.front().points={{-1,1,0},{1,1,0}};
        rounded_route_view.set_mesh(point_mesh,false);
        for(const bool dark:{false,true,false}) {
            auto palette=curve_palette;
            palette.setColor(QPalette::Window,dark?QColor("#202020"):QColor("#FFFFFF"));
            palette.setColor(QPalette::WindowText,dark?QColor("#EEEEEE"):QColor("#202020"));
            rounded_route_view.setPalette(palette);
            for(const auto mode:{zima::viewer::DisplayMode::Wire,zima::viewer::DisplayMode::ShadedWithEdges,zima::viewer::DisplayMode::Shaded}) {
                rounded_route_view.set_display_mode(mode);application.processEvents();
                const QPointF position(250,180);
                require(framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),rounded_route_view.size(),position,
                    zima::viewer::view_theme(palette).foreground,3),"Confirmed 3D Curve point did not follow the Sketch colour");
                auto editing_mesh=point_mesh;
                // The real child editor publishes its own Point frame, rather
                // than the confirmed parent's point-only display marker.
                editing_mesh.points.front().display_owner_id="curve-child";
                rounded_route_view.set_mesh(editing_mesh,false);application.processEvents();
                require(framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),rounded_route_view.size(),position,
                    QColor("#AD6E2E"),3),"3D Curve child editor lost its brown Point colour");
                auto trajectory=point_mesh;
                auto& edge=trajectory.edges.front();
                edge.reference={"extrusion","curve:from:source",{}};
                edge.display_owner_id="extrusion";edge.overlay=false;
                auto& endpoint=trajectory.points.front();
                endpoint.reference={"extrusion","point:from:side",{}};endpoint.display_owner_id="extrusion";
                rounded_route_view.set_mesh(trajectory,false);application.processEvents();
                const auto frame=rounded_route_view.grabFramebuffer();
                require(!frame.isNull()&&frame.pixelColor(8,8).lightness()<128&&
                        frame.pixelColor(8,frame.height()-9).lightness()<128,
                    "Model View background did not stay dark across themes");
                require(framebuffer_contains_color_near(frame,rounded_route_view.size(),position,QColor(Qt::white),3)&&
                        !framebuffer_contains_color_near(frame,rounded_route_view.size(),position,QColor("#AD6E2E"),3),
                    "Point trajectory endpoint did not follow the Sketch across themes");
                rounded_route_view.set_mesh(point_mesh,false);application.processEvents();
            }
        }
        {
            // A whole skeleton selection includes the Sketch above the point
            // extrusion, even with no solid or datum faces in the packet.
            auto layout=point_mesh;
            auto& profile=layout.edges.front();
            profile.reference={"profile","segment:top","layout"};
            profile.display_owner_id="sketch";profile.overlay=true;
            profile.points={{-1,0,0},{1,0,0}};
            auto& endpoint=layout.points.front();
            endpoint.reference={"extrusion","point:from:end","layout"};endpoint.display_owner_id="extrusion";
            endpoint.position={1,-1,0};
            auto side=profile;side.points={{1,0,0},{1,-1,0}};
            side.reference={"extrusion","curve:from:source","layout"};side.display_owner_id="extrusion";side.overlay=false;
            layout.edges.push_back(side);
            rounded_route_view.set_mesh(layout,false);
            rounded_route_view.set_camera_frame({0,0,10},{0,0,-1},{0,1,0},
                zima::viewer::ProjectionMode::Orthographic,6.,45.);
            rounded_route_view.confirm_occurrence("layout");application.processEvents();
            const auto frame=rounded_route_view.grabFramebuffer();
            const auto unit=rounded_route_view.world_tolerance_for_pixels(1);
            for(auto p:{zima::kernel::Vec3{0,0,0},zima::kernel::Vec3{1,-.5,0},endpoint.position}) {
                const QPointF pixel(rounded_route_view.width()/2.+p.x/unit,rounded_route_view.height()/2.-p.y/unit);
                require(framebuffer_contains_color_near(frame,rounded_route_view.size(),pixel,QColor("#00D1FF"),3),
                    p.x==0 ? "Whole occurrence selection lost the visible Sketch" :
                    p.y==-.5 ? "Whole occurrence selection lost its extrusion" :
                    "Whole occurrence selection lost its endpoint");
            }
            rounded_route_view.clear_selection();
        }
        rounded_route_view.setPalette(curve_palette);
        rounded_route_view.hide();
        auto solid_centerline_mesh=rounded_route_mesh;
        auto& centerline=solid_centerline_mesh.edges.front();
        centerline.reference={"solid-sweep","centerline:from:rounding",{}};
        centerline.display_owner_id="solid-sweep";centerline.construction=true;centerline.dash_dot=true;
        rounded_route_view.set_mesh(solid_centerline_mesh);rounded_route_view.show();
        rounded_route_view.set_selection_contract({});
        for(const auto mode:{zima::viewer::DisplayMode::Wire,zima::viewer::DisplayMode::ShadedWithEdges,zima::viewer::DisplayMode::Shaded}) {
            rounded_route_view.set_display_mode(mode);
            rounded_route_view.set_reference_visibility(zima::viewer::ReferenceVisibility::Axes,true);
            application.processEvents();const auto shown=rounded_route_view.grabFramebuffer();
            rounded_route_view.set_reference_visibility(zima::viewer::ReferenceVisibility::Axes,false);
            application.processEvents();const auto hidden=rounded_route_view.grabFramebuffer();
            require(shown!=hidden,"Curved solid centerline is absent or ignores axis visibility");
            require(framebuffer_contains_color_near(shown, rounded_route_view.size(),
                QPointF(250,180),QColor(173,110,46)),
                "Solid centerline does not use the standard brown axis colour");
        }
        rounded_route_view.hide();
        auto selected_points_mesh = rounded_route_mesh;
        selected_points_mesh.edges.front().points = {{-1,1,0},{1,1,0}};
        selected_points_mesh.points.clear();
        selected_points_mesh.points.push_back({{0,0,0},
            {"curve-child:origin","point",{}}, {}, true});
        selected_points_mesh.points.back().display_owner_id = "curve-container";
        rounded_route_view.set_mesh(selected_points_mesh);
        rounded_route_view.set_display_mode(zima::viewer::DisplayMode::Wire);
        rounded_route_view.show();
        application.processEvents();
        const auto selected_dot_visible = [&] {
            return framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),
                rounded_route_view.size(),QPointF(250,180),QColor("#00D1FF"),3);
        };
        const auto idle_dot_visible = [&] {
            return framebuffer_contains_color_near(rounded_route_view.grabFramebuffer(),
                rounded_route_view.size(),QPointF(250,180),zima::viewer::view_theme(rounded_route_view.palette()).foreground,3);
        };
        require(idle_dot_visible(), "Unselected Curve hid its entered point");
        rounded_route_view.confirm_container("curve-container");
        application.processEvents();
        require(selected_dot_visible(), "Selected Curve did not expose its entered point");
        rounded_route_view.clear_selection();
        application.processEvents();
        require(idle_dot_visible() && !selected_dot_visible(),
            "Deselected Curve did not restore its ordinary point presentation");
        selected_points_mesh.points.front().reference.instance_path = "other-occurrence";
        rounded_route_view.set_mesh(selected_points_mesh);
        rounded_route_view.confirm_container("curve-container");
        application.processEvents();
        require(!selected_dot_visible(), "Curve selection exposed another occurrence's point");
        rounded_route_view.hide();

        {
        zima::kernel::ViewerMesh inspected_axis_mesh;
        inspected_axis_mesh.axes.push_back({{0,0,0},{1,0,0},100,{"curve-point:origin","origin:axis:x",{}}});
        rounded_route_view.set_mesh(inspected_axis_mesh);
        rounded_route_view.set_reference_visibility(zima::viewer::ReferenceVisibility::Origins,false);
        rounded_route_view.set_reference_visibility(zima::viewer::ReferenceVisibility::Axes,false);
        rounded_route_view.set_selection_contract({});
        rounded_route_view.show();application.processEvents();
        const auto uninspected_axis=rounded_route_view.grabFramebuffer();
        rounded_route_view.set_constraint_reference_highlights({},{{"curve-point:origin","origin:axis:x",{}}});
        application.processEvents();
        require(rounded_route_view.grabFramebuffer()!=uninspected_axis,
            "Inspection eye cannot display an axis with Origins and Axes hidden");
        rounded_route_view.set_constraint_reference_highlights({},{});
        application.processEvents();
        require(rounded_route_view.grabFramebuffer()==uninspected_axis,
            "Ending axis inspection changed ordinary visibility");
        rounded_route_view.hide();
        }
}

static void verify_tree_branches(QApplication& application,QWidget& parent) {
    zima::app::HistoryTreeWidget tree(&parent);tree.setGeometry(20,20,400,300);
    tree.setHeaderHidden(true);tree.setRootIsDecorated(true);
    auto* root=new QTreeWidgetItem(&tree,{"Document"});
    auto* group=new QTreeWidgetItem(root,{"Body"});
    auto* first=new QTreeWidgetItem(group,{"First feature"});
    auto* last=new QTreeWidgetItem(group,{"Second feature"});
    new QTreeWidgetItem(root,{"Next body"});
    tree.expandAll();tree.show();
    int pass=0;
    for(const bool dark:{false,true,false}) {
        auto settings=zima::app::ApplicationSettings{};settings.theme=dark?"dark":"light";
        zima::app::apply_application_appearance(application,settings);
        auto palette=application.palette();
        tree.setPalette(palette);application.processEvents();
        const auto rect=tree.visualItemRect(first);
        const int x=rect.left()-tree.indentation()-tree.indentation()/2;
        const auto image=tree.viewport()->grab().toImage();
        const auto dpr=image.devicePixelRatio();
        const auto is_guide=[&](int px,int py) {
            const auto pixel=image.pixelColor(px,py),base=palette.color(QPalette::Base);
            return std::abs(pixel.red()-base.red())+std::abs(pixel.green()-base.green())+
                std::abs(pixel.blue()-base.blue())>60;
        };
        int maximum=0;
        const int top=qRound(rect.top()*dpr),bottom=qRound(tree.visualItemRect(last).bottom()*dpr);
        for(int dx=-1;dx<=1;++dx) {
            int painted=0;
            for(int y=top;y<=bottom;++y)if(is_guide(qRound(x*dpr)+dx,y))++painted;
            maximum=std::max(maximum,painted);
        }
        QDir().mkpath("build/view-context-followup");
        image.save(QString("build/view-context-followup/tree-branches-%1.png").arg(++pass));
        require(maximum==bottom-top+1,"Tree ancestor connector has a physical-pixel gap across rows after theme change");
        const int corner_x=rect.left()-tree.indentation()/2;
        const int corner_y=rect.center().y();
        const auto near_guide=[&](int gx,int gy) {
            for(int dx=-1;dx<=1;++dx)for(int dy=-1;dy<=1;++dy)
                if(is_guide(qRound(gx*dpr)+dx,qRound(gy*dpr)+dy))return true;
            return false;
        };
        require(near_guide(corner_x,corner_y-3)&&near_guide(corner_x+3,corner_y),
            "Tree branch does not descend and turn right toward its item");
        const auto group_rect=tree.visualItemRect(group);
        const QPointF point(group_rect.left()-tree.indentation()/2,group_rect.center().y());
        const QPointF global=tree.viewport()->mapToGlobal(point.toPoint());
        for(int click=0;click<2;++click) {
            QMouseEvent press(QEvent::MouseButtonPress,point,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease,point,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(tree.viewport(),&press);QApplication::sendEvent(tree.viewport(),&release);application.processEvents();
            require(group->isExpanded()==(click==1),"Tree connector painting changed disclosure-arrow interaction");
        }
        tree.setCurrentItem(first);application.processEvents();
        require(tree.currentItem()==first&&first->isSelected(),"Tree connector painting changed item selection");
        tree.clearSelection();
    }
    std::cout<<"Tree branch guides: Light/Dark/Light solid elbows, contrast, disclosure and selection passed\n";
}

static void verify_hole_step(QApplication& application,QWidget& parent) {
    auto hole=zima::document::PartDocument::create_hole_container();
    bool hole_committed=false;
    auto* hole_create=new zima::app::PrimitivePropertiesDialog(
        hole,false,false,[&](auto){hole_committed=true;},&parent);
    hole_create->show();application.processEvents();
    auto* parameters=hole_create->findChild<QWidget*>("holeParameters");
    auto* diameter=hole_create->findChild<QDoubleSpinBox*>("holeDiameter");
    require(parameters&&diameter&&!parameters->isEnabled(),
        "New Hole exposed parameters before its first placement input");
    zima::document::ConstructionReference first_reference;
    first_reference.owner_id="fixture-point";
    first_reference.semantic_key="point";
    require(hole_create->set_reference(0,first_reference,
                QStringLiteral("Fixture point"))&&parameters->isEnabled(),
        "Hole parameters did not unlock after the first valid placement input");
    diameter->setValue(12.5);
    require(hole_create->pending_value().hole.diameter==12.5,
        "Unlocked Hole parameters did not retain their edited value");
    hole_create->buttons()->button(QDialogButtonBox::Cancel)->click();
    application.processEvents();
    require(!hole_committed,"Cancel committed a stepped Hole creation");

    auto* hole_edit=new zima::app::PrimitivePropertiesDialog(
        hole,true,false,[](auto){},&parent);
    hole_edit->show();application.processEvents();
    require(hole_edit->findChild<QWidget*>("holeParameters")->isEnabled(),
        "Existing Hole did not open with all parameter fields available");
    hole_edit->buttons()->button(QDialogButtonBox::Cancel)->click();
    application.processEvents();
    std::cout<<"Hole staged entry: locked creation, unlock, value retention, Cancel and edit passed\n";
}

static void verify_edge_treatment_fragments(QWidget& parent) {
    const zima::kernel::EdgeReference authored{
        "route-owner","edge:split",{}};
    const auto encode=[](const zima::kernel::EdgeReference& reference) {
        const auto field=[](const std::string& value) {
            return std::to_string(value.size())+":"+value;
        };
        return field(reference.owner_id)+field(reference.semantic_key)+
            field(reference.instance_path);
    };
    const auto child_reference=[&](std::string owner,
            const zima::kernel::EdgeReference& source,std::string suffix) {
        return zima::kernel::EdgeReference{std::move(owner),
            "boolean:cut:split-edge:from:"+encode(source)+
                ":between:"+std::move(suffix),{}};
    };
    const auto first_child=child_reference("first-cut",authored,"first");
    const auto second_child=child_reference("second-cut",authored,"second");
    const auto nested_child=child_reference(
        "third-cut",second_child,"nested");
    zima::kernel::ViewerMesh mesh;
    mesh.edges.push_back({{{-20,0,0},{-15,0,0}},authored});
    mesh.edges.push_back({{{-10,0,0},{0,0,0}},first_child});
    mesh.edges.push_back({{{0,4,0},{10,4,0}},nested_child});
    for(auto& edge:mesh.edges) {
        edge.edge_treatment_side_directions={
            std::vector(edge.points.size(),zima::kernel::Vec3{0,1,0}),
            std::vector(edge.points.size(),zima::kernel::Vec3{0,0,1})};
    }
    auto fillet=zima::document::PartDocument::create_fillet_container(
        {authored});
    const auto resolved=zima::document::current_treatment_selection_wire(
        fillet.edge_treatment,0,std::nullopt,mesh);
    require(resolved.size()==2&&resolved.front().reference==first_child&&
            resolved.back().reference==nested_child,
        "Fillet analytical preview preferred a stale exact parent over its current descendants");
    auto document=zima::document::PartDocument::create_default();
    document.history.push_back(fillet);
    require(zima::app::feature_reference_issue(fillet,document,
            zima::app::part_reference_index(document),&mesh).empty(),
        "Tree marked a Fillet red when all persisted edge descendants were current");
    zima::viewer::MeshView view(&parent);
    view.set_mesh(std::move(mesh));
    const auto fragments=view.display_edges(authored);
    require(fragments.size()==2&&fragments.front().points.front().x==-10&&
            fragments.back().points.back().x==10&&
            fragments.front().edge_treatment_side_directions.size()==2&&
            fragments.back().edge_treatment_side_directions.size()==2,
        "Fillet/Chamfer preview did not prefer all recursively split descendants over a stale parent");

    auto* dialog=new zima::app::PrimitivePropertiesDialog(
        fillet,false,false,[](auto){},&parent);
    dialog->set_edge_groups({{authored}},{fragments});
    auto* rows=dialog->findChild<QTreeWidget*>("edgeTreatmentEdges");
    const auto* item=rows?rows->topLevelItem(0):nullptr;
    require(rows&&rows->columnCount()==2&&rows->topLevelItemCount()==2&&
            item&&item->childCount()==0&&
            item->text(1)==QStringLiteral("route-owner / edge:split")&&
            item->toolTip(1).contains(QString::fromStdString(
                first_child.semantic_key))&&
            item->toolTip(1).contains(QString::fromStdString(
                nested_child.semantic_key))&&
            dialog->findChild<QWidget*>("edgeMemberRemove0_0"),
        "Fillet/Chamfer Properties did not keep one direct stable item with all current fragments in its inspection data");
    dialog->deleteLater();
    std::cout<<"Fillet/Chamfer stable descendant fragments and direct Properties item passed\n";
}

static void verify_adjacent_constraint_hover(QApplication& application,
                                             QWidget& parent) {
    zima::viewer::MeshView view(&parent);
    view.resize(320, 240);
    view.show();
    zima::kernel::ViewerMesh mesh;
    mesh.edges.push_back({
        {{-20.0, 0.0, 0.0}, {20.0, 0.0, 0.0}},
        {"passive-hover-extent", "extent"}});
    mesh.constraint_markers.push_back({
        {0.0, 0.0, 0.0}, "C",
        {"constraint-hover-sketch", "constraint:coincident"}});
    mesh.constraint_markers.push_back({
        {0.0, 0.0, 0.0}, "T",
        {"constraint-hover-sketch", "constraint:tangent"}});
    view.set_mesh(std::move(mesh));
    view.set_active_sketch_owner("constraint-hover-sketch");
    view.set_selection_contract(
        {zima::viewer::CandidateKind::SketchConstraint});
    view.fit_all();
    application.processEvents();

    std::array<std::optional<QPointF>, 2> hover_positions;
    std::array<int,2> hits{};
    for (int y = 0; y < view.height() &&
            (!hover_positions[0] || !hover_positions[1]); ++y) {
        for (int x = 0; x < view.width(); ++x) {
            const QPointF position(x, y);
            const auto candidates = view.selection_candidates_at(position);
            for (std::size_t marker = 0; marker < 2; ++marker) {
                const bool owns_marker = std::ranges::any_of(candidates,
                    [&](const auto& candidate) {
                        return candidate.kind ==
                                zima::viewer::CandidateKind::SketchConstraint &&
                            candidate.geometry_index == marker;
                    });
                const bool owns_other = std::ranges::any_of(candidates,
                    [&](const auto& candidate) {
                        return candidate.kind ==
                                zima::viewer::CandidateKind::SketchConstraint &&
                            candidate.geometry_index == 1 - marker;
                    });
                if(owns_marker)++hits[marker];
                if (owns_marker && !owns_other && !hover_positions[marker])
                    hover_positions[marker] = position;
            }
        }
    }
    if(!hover_positions[0]||!hover_positions[1])
        std::cerr<<"C/T hit counts "<<hits[0]<<" "<<hits[1]<<" independent "<<bool(hover_positions[0])<<" "<<bool(hover_positions[1])<<" DPR "<<view.devicePixelRatioF()<<std::endl;
    require(hover_positions[0] && hover_positions[1],
        "Adjacent C/T constraint glyphs have no independent hover area");

    const auto hover_relation = [&](std::size_t marker) {
        view.clear_selection();
        view.reset_candidate_cycle();
        QMouseEvent move(QEvent::MouseMove, *hover_positions[marker],
            QPointF(view.mapToGlobal(hover_positions[marker]->toPoint())),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &move);
        application.processEvents();
        const auto hovered = view.hovered_candidate();
        require(hovered &&
                hovered->kind ==
                    zima::viewer::CandidateKind::SketchConstraint &&
                hovered->geometry_index == marker,
            "Constraint hover selected an adjacent relation glyph");
        return view.grabFramebuffer();
    };
    const auto first_frame = hover_relation(0);
    const auto second_frame = hover_relation(1);
    const auto color_mask = [](const QImage& image, const QColor& expected) {
        std::vector<std::uint64_t> result;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const auto color = image.pixelColor(x, y);
                if (std::abs(color.red() - expected.red()) <= 14 &&
                    std::abs(color.green() - expected.green()) <= 14 &&
                    std::abs(color.blue() - expected.blue()) <= 14)
                    result.push_back((std::uint64_t(std::uint32_t(y)) << 32) |
                        std::uint32_t(x));
            }
        }
        return result;
    };
    const auto first_azure = color_mask(first_frame, zima::interaction::hover);
    const auto second_azure = color_mask(second_frame, zima::interaction::hover);
    const auto first_green = color_mask(first_frame, QColor("#7CFF6B"));
    const auto second_green = color_mask(second_frame, QColor("#7CFF6B"));
    std::vector<std::uint64_t> shared_azure;
    std::ranges::set_intersection(first_azure, second_azure,
        std::back_inserter(shared_azure));
    require(first_azure.size() > 3 && second_azure.size() > 3 &&
            first_green.size() > 3 && second_green.size() > 3,
        "Constraint hover did not keep one glyph azure and its neighbor green");
    require(shared_azure.size() * 4 <
            std::min(first_azure.size(), second_azure.size()),
        "Hovering one adjacent constraint highlighted both glyphs azure");
    std::cout << "Adjacent constraint hover highlights exactly one glyph passed\n";
}

static void verify_history_tree_contract(QApplication& application, bool hidden=false) {
    using namespace zima::app;
    auto document=zima::document::PartDocument::create_default();
    using namespace zima::workspace;
    auto source=zima::document::PartDocument::create_twisted_sheet_container();
    auto consumer=zima::document::PartDocument::create_twisted_sheet_container();
    auto independent=zima::document::PartDocument::create_twisted_sheet_container();
    zima::document::ConstructionReference ref;
    ref.owner_id=source.feature_id;ref.semantic_key="z_max";
    consumer.placement.references.push_back(ref);
    document.history={source,independent,consumer};
    const std::vector<std::string> order{source.id,independent.id,consumer.id};
    const auto graph=part_history_dependencies(document);
    require(!history_order_preserves_dependencies(order,reordered_history(order,consumer.id,source.id),graph),
        "Moving consumer before source was allowed");
    require(!history_order_preserves_dependencies(order,reordered_history(order,source.id,""),graph),
        "Moving source after consumer was allowed");
    require(history_order_preserves_dependencies(order,reordered_history(order,independent.id,""),graph),
        "Independent feature could not move through history");
    document.history.back().placement.references.clear();
    zima::sketcher::Sketch sketch;
    sketch.id="owned-sketch";sketch.owner_container_id=consumer.id;
    zima::sketcher::SketchExternalReference external;
    external.id="external-edge";external.source_owner_id=source.feature_id;
    external.source_semantic_key="edge";
    sketch.external_references.push_back(external);
    document.sketches.push_back(sketch);
    require(!history_order_preserves_dependencies(order,reordered_history(order,source.id,""),part_history_dependencies(document)),
        "Owned Sketch external reference did not protect its source");
    zima::assembly::AssemblyDocument assembly;
    zima::assembly::PartOccurrence a,b,c;
    a.occurrence_id="a";b.occurrence_id="b";c.occurrence_id="c";
    zima::assembly::ComponentPlacementReference mate;
    mate.target_reference.instance_path.occurrence_ids={"a","nested-part"};
    c.placement_references.push_back(mate);
    assembly.components={a,b,c};
    const std::vector<std::string> components{"a","b","c"};
    require(!history_order_preserves_dependencies(components,{"b","c","a"},assembly_component_dependencies(assembly)),
        "Assembly mate on nested occurrence did not protect parent order");
    assembly.components.back().placement_references.clear();
    zima::assembly::ComponentDependency dependency;
    dependency.prerequisite_occurrence_id="a";dependency.dependent_occurrence_id="c";
    dependency.kind=zima::assembly::ComponentDependencyKind::ExternalSketchReference;
    assembly.dependencies.push_back(dependency);
    require(!history_order_preserves_dependencies(components,{"c","a","b"},assembly_component_dependencies(assembly)),
        "Assembly external Sketch dependency was ignored");

    HistoryTreeWidget tree;
    tree.setAttribute(Qt::WA_DontShowOnScreen,hidden);
    tree.resize(320,340);tree.setHeaderHidden(true);
    auto* root=new QTreeWidgetItem(&tree,{"Part"});root->setExpanded(true);
    std::vector<QTreeWidgetItem*> rows;
    for (const auto& id : {"a","b","c"}) {
        auto* row=new QTreeWidgetItem(root,{id});
        row->setData(0,Qt::UserRole,id);row->setData(0,Qt::UserRole+3,"part-container");
        rows.push_back(row);
    }
    int commits=0;QString target;
    int clicks=0;
    QObject::connect(&tree,&QTreeWidget::itemClicked,&tree,[&]{++clicks;});
    tree.reorder_enabled=[](auto*){return true;};
    tree.reorder_requested=[&](auto*,const QString& before,bool commit) {
        if (before=="a") return false;
        if (commit) { ++commits;target=before; }
        return true;
    };
    tree.show();application.processEvents();
    const auto drag=[&](QTreeWidgetItem* row,const QPoint& destination,bool cancel=false) {
        const QPoint start=tree.visualItemRect(row).center();
        QMouseEvent press(QEvent::MouseButtonPress,QPointF(start),QPointF(tree.viewport()->mapToGlobal(start)),
            Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(tree.viewport(),&press);
        QMouseEvent move(QEvent::MouseMove,QPointF(destination),QPointF(tree.viewport()->mapToGlobal(destination)),
            Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(tree.viewport(),&move);
        if (cancel) { QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(&tree,&escape); }
        else if (destination.y()>tree.visualItemRect(rows.back()).center().y()) {
            const auto frame=tree.viewport()->grab().toImage();
            const int y=tree.visualItemRect(rows.back()).bottom()+1;
            const auto scale=frame.devicePixelRatio();
            require(frame.pixelColor(qRound(8*scale),qRound(y*scale))==QColor("#00D1FF"),
                "History drag did not draw azure line at sibling boundary");
        }
        QMouseEvent release(QEvent::MouseButtonRelease,QPointF(destination),QPointF(tree.viewport()->mapToGlobal(destination)),
            Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(tree.viewport(),&release);
    };
    drag(rows.front(),tree.visualItemRect(rows.front()).center());
    drag(rows.front(),tree.visualItemRect(rows.front()).center());
    require(clicks==2 && commits==0,"Arming a drag swallowed ordinary/repeated Tree clicks");
    const auto bottom=tree.visualItemRect(rows.back()).bottomLeft()+QPoint(25,0);
    drag(rows.front(),bottom);
    require(commits==1 && target.isEmpty(),"Tree drag did not commit end insertion exactly once");
    drag(rows.back(),tree.visualItemRect(rows.front()).topLeft()+QPoint(25,1));
    require(commits==1,"Forbidden Tree drag committed a change");
    rows[0]->setData(0,Qt::UserRole+3,"part-body");
    rows[1]->setData(0,Qt::UserRole+3,"part-body-boolean");
    rows[2]->setData(0,Qt::UserRole+3,"part-body");
    const int body_commits=commits;
    drag(rows[0],tree.visualItemRect(rows[1]).topLeft()+QPoint(25,1));
    require(commits==body_commits+1 && target=="b", "Body and Boolean are not a common drag family");
    drag(rows.front(),bottom,true);
    require(commits==body_commits+1,"Escape did not cancel body history drag");
    auto* cursor = new QTreeWidgetItem(root,{"Vložit zde"});
    cursor->setData(0,Qt::UserRole+3,"part-body-insert-here");
    std::optional<std::size_t> moved_cursor;
    tree.body_cursor_moved=[&](const QString& owner,std::size_t index) {
        require(owner.isEmpty(),"Document cursor acquired a body owner"); moved_cursor=index;
    };
    application.processEvents();
    drag(cursor,tree.visualItemRect(rows[1]).topLeft()+QPoint(25,1));
    require(moved_cursor==1,"Document cursor drag did not count both bodies and Booleans");
    moved_cursor.reset();
    drag(cursor,tree.visualItemRect(rows[0]).topLeft()+QPoint(25,1),true);
    require(!moved_cursor,"Escape committed a body cursor drag");
    // A conversion/Profile row groups executable children. Dropping
    // after the group must reach their real history boundary, whether
    // the presentation is expanded or collapsed.
    tree.reorder_enabled={};
    cursor->setData(0,Qt::UserRole,"body");
    cursor->setData(0,Qt::UserRole+3,"part-insert-here");
    for(std::size_t i=0;i<rows.size();++i) {
        rows[i]->setData(0,Qt::UserRole+3,"part-container");
        rows[i]->setData(0,history_cursor_end_role,
            QVariant::fromValue(static_cast<qulonglong>(i==2?12:i+1)));
    }
    for(int i=0;i<9;++i)new QTreeWidgetItem(rows.back(),{"generated child"});
    tree.body_cursor_moved=[&](const QString& owner,std::size_t index) {
        require(owner=="body","Grouped cursor lost its Body");moved_cursor=index;
    };
    tree.resize(320,600);
    const auto move_marker=[&](QPoint destination) {
        const QPoint start=tree.visualItemRect(cursor).center();
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
            const QPoint point=type==QEvent::MouseButtonPress?start:destination;
            QMouseEvent event(type,QPointF(point),QPointF(tree.viewport()->mapToGlobal(point)),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(tree.viewport(),&event);
        }
    };
    for(bool expanded:{false,true,false}) {
        rows.back()->setExpanded(expanded);application.processEvents();
        move_marker(tree.visualItemRect(rows.back()).topLeft()+QPoint(25,1));
        require(moved_cursor==2,"Rollback before a group skipped its preceding entries");
        move_marker({100,tree.viewport()->height()-20});
        require(moved_cursor==12,"End cursor counted grouped Tree rows instead of executable history");
    }
}

#include "sweep2d_first_plane_ui_contract.inc"

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    zima::app::apply_application_appearance(application, zima::app::ApplicationSettings{});
    zima::app::install_dialog_button_icons();
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLACEMENT_VALUE_RECOVERY_ONLY")) {
        try { verify_rejected_placement_values(application); verify_stable_placement_rows(); return 0; }
        catch(const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HISTORY_TREE_ONLY")) {
        try {
            verify_history_tree_contract(application,true);
            std::cout<<"History Tree selection, reorder and grouped rollback passed\n";
            return 0;
        } catch(const std::exception& error) {
            std::cerr<<error.what()<<'\n';
            return 1;
        }
    }
    SyntheticViewPointer synthetic_pointer;
    application.installEventFilter(&synthetic_pointer);
    QWidget parent;
    parent.setWindowFlag(Qt::WindowStaysOnTopHint); // Real-cursor hover checks require an unobscured test surface.
    parent.resize(900, 650);
    // Windows otherwise lets the shell place this transient harness beside
    // the current foreground window, which can leave most of it beyond the
    // active screen. Real-cursor hover verification requires a deterministic
    // on-screen native surface.
    parent.move(40,40);
    parent.show();
    const auto initial = zima::document::PartDocument::create_twisted_sheet_container();

    try {
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_GUIDANCE_ONLY")) {
            using namespace zima::app;
            zima::viewer::MeshView view(&parent);view.setGeometry(0,0,700,500);
            zima::kernel::ViewerMesh mesh;mesh.edges.push_back({{{-10,0,0},{10,0,0}},{"feature","edge",{}}});
            view.set_mesh(mesh);view.show();view.raise();application.processEvents();view.repaint();application.processEvents();
            const auto camera=view.camera_state();const auto frame=view.grabFramebuffer();const auto plain=view.grab().toImage();
            QWidget drawing(&parent);CommandGuidance guidance(&view);CommandStatusLabel status(&parent);int messages=0;
            status.message_changed=[&](const QString& text){++messages;guidance.set_message(text);};
            const auto hint=QObject::tr("Vyberte díl nebo těleso ve View; jeho řádek se označí v seznamu.");
            status.setText(hint);status.setText(hint);application.processEvents();
            require(messages==1&&guidance.message()==hint,"Command feedback did not preserve/deduplicate the real status");
            require(guidance.isVisible()&&guidance.pos()==QPoint(12,12),"Guidance is not upper-left in the View");
            require(view.grabFramebuffer()==frame&&view.camera_state()==camera,"Guidance changed the native framebuffer or camera");
            require(view.grab().toImage()!=plain,"Guidance is missing from the interactive canvas");
            require(parent.childAt(view.mapTo(&parent,guidance.geometry().center()))!=&guidance,"Guidance intercepts canvas input");
            for(const auto& theme:{QString("light"),QString("dark")}) {
                auto settings=ApplicationSettings{};settings.theme=theme;apply_application_appearance(application,settings);application.processEvents();
                QImage text(guidance.size(),QImage::Format_ARGB32_Premultiplied);text.fill(Qt::transparent);
                guidance.render(&text,QPoint{},QRegion{},QWidget::DrawChildren);
                int transparent=0,ink=0,green=0,white=0;
                for(int y=0;y<text.height();++y)for(int x=0;x<text.width();++x) {
                    const auto color=text.pixelColor(x,y);transparent+=color.alpha()==0;ink+=color.alpha()>128;
                    green+=color.alpha()>128&&color.green()>180&&color.green()>color.red()*1.4&&color.green()>color.blue()*1.4;
                    white+=color.alpha()>128&&color.lightness()>220;
                }
                require(transparent>text.width()*text.height()/2&&ink>20&&green>10&&white>10,"Guidance lost contrast on the dark canvas");
                if(theme=="light")text.save("build/vladimir-light.png");else text.save("build/vladimir-dark.png");
            }
            guidance.set_message(QString(150,'W')+"\n<literal & text>");view.resize(180,150);application.processEvents();
            require(view.rect().contains(guidance.geometry()),"Guidance escaped a small resized canvas");
            require(guidance.message().contains("<literal & text>"),"Guidance lost literal user content");
            drawing.setGeometry(10,10,400,250);drawing.show();guidance.set_view(&drawing);application.processEvents();
            require(guidance.parentWidget()==&drawing&&guidance.isVisible(),"Guidance did not follow the active drawing canvas");
            guidance.set_guidance_enabled(false);require(guidance.isHidden(),"Vladimir NO left guidance visible");
            guidance.set_message("New command while disabled");require(guidance.isHidden(),"Disabled guidance was redisplayed by feedback");
            guidance.set_guidance_enabled(true);require(guidance.isVisible(),"Vladimir YES did not restore current guidance");
            guidance.set_message({});require(guidance.isHidden(),"An empty command left stale guidance visible");
            guidance.set_view(&view); // Restore stack-owned widget ownership before drawing is destroyed.
            std::cout<<"Command guidance status, themes, transparency, canvas input, resize, transfer and visibility passed\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_INTERACTION_COLORS_ONLY")){verify_interaction_colors(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_CONSTRAINT_BUTTONS_ONLY")){verify_sketch_constraint_active_buttons(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_REFERENCE_ICONS_ONLY")){verify_sketch_reference_icons(application);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TREE_BRANCHES_ONLY")){verify_tree_branches(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_PRESENTATION_ONLY")){verify_curve_presentation(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ORIGIN_DISPLAY_ONLY")){verify_origin_display_and_pick_seed(parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HOLE_STEP_ONLY")){verify_hole_step(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_MECH_KEYWAY_ONLY"))return verify_mech_keyway_ui(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BENDING_TOOLS_ONLY"))return verify_bending_tools_ui(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SWEEP_FIRST_PLANE_ONLY")){verify_sweep2d_first_plane(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CONTAINER_FRAME_ONLY")){verify_container_frame_dialog(parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EDGE_TREATMENT_FRAGMENTS_ONLY")){verify_edge_treatment_fragments(parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_UNITS_ONLY"))return verify_feature_unit_input(application,parent);
        // These scoped suites exercise their own widgets and synthetic events;
        // unrelated physical desktop cursor ownership belongs to the full suite.
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_VALUE_LOCKS_ONLY"))return verify_numeric_value_locks(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ENTRY_TABLES_ONLY"))return verify_entry_tables(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_AXIS_HIGHLIGHT_ONLY")) {verify_feature_axis_highlight(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_AXIS_VISIBILITY_ONLY")) {verify_sketch_axis_visibility(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_CONSTRAINT_HOVER_ONLY")) {verify_adjacent_constraint_hover(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_RELATIONS_ONLY")) {
            using namespace zima::app;
            ApplicationSettings settings;std::string saved;bool committed=false;
            RelationsDialog dialog({},"result =  + 2\n",[&](auto source){saved=source;committed=true;},settings,&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            auto* editor=dialog.findChild<QPlainTextEdit*>("relationsEditor");
            auto* arrow=dialog.findChild<QPushButton*>("relationsPickDimension");
            require(editor&&arrow,"Relation editor or selection arrow is missing");
            auto cursor=editor->textCursor();cursor.setPosition(9);editor->setTextCursor(cursor);
            arrow->click();require(dialog.entering_dimension(),"Selection arrow did not arm dimension entry");
            cursor.movePosition(QTextCursor::End);editor->setTextCursor(cursor);
            dialog.insert_dimension("d12","20");
            require(editor->toPlainText()=="result = d12 + 2\n"&&!dialog.entering_dimension(),"Picked identifier missed the saved insertion cursor");
            require(dialog.findChild<QLabel*>("relationsPickedDimension")->text().contains("d12")&&
                dialog.findChild<QLabel*>("relationsPickedDimension")->text().contains("20"),"Picked dimension value is missing");
            editor->undo();require(editor->toPlainText()=="result =  + 2\n","Editor Undo did not remove inserted identifier");
            editor->setPlainText("# arbitrary text\nstock = \"⌀ černá / нержавейка\"\n");
            const auto before=editor->height();const auto top=editor->y();
            parent.resize(1100,900);dialog.resize(dialog.width(),800);application.processEvents();
            if(!(editor->height()>before&&editor->y()==top))throw std::runtime_error("Editor resize: height "+std::to_string(before)+" -> "+std::to_string(editor->height())+", top "+std::to_string(top)+" -> "+std::to_string(editor->y()));
            dialog.buttons()->button(QDialogButtonBox::Cancel)->click();application.processEvents();
            require(!committed,"Cancel saved relation edits");
            RelationsDialog accepted({},"stock = \"⌀ černá / нержавейка\"\n",[&](auto source){saved=source;committed=true;},settings,&parent);
            accepted.setAttribute(Qt::WA_DeleteOnClose,false);accepted.show();application.processEvents();
            accepted.buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            require(committed&&saved=="stock = \"⌀ černá / нержавейка\"\n","OK lost the authored Unicode source");
            {
                const std::string source="d42 = 1\nlabel = d42 & model.mass\nmass = model.mass\n";std::string retained;
                RelationsDialog missing({},source,[&](auto value){retained=value;},settings,&parent);
                missing.setAttribute(Qt::WA_DeleteOnClose,false);missing.set_relation_inputs({{"model.mass",{{1.,{0,0,1}},false,true}}});missing.show();application.processEvents();
                auto* text=missing.findChild<QPlainTextEdit*>("relationsEditor");auto* warning=missing.findChild<QLabel*>("relationsUnavailableDimensions");
                require(text->extraSelections().size()==2&&!warning->isHidden(),"Missing dimension rows or diagnostic were not shown");
                require(text->toPlainText().toStdString()==source,"Marking missing dimensions rewrote authored Relations");
                missing.buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
                require(retained==source,"Unavailable dimensions prevented preserving the source with OK");
            }
            zima::viewer::MeshView view(&parent);view.setGeometry(0,0,700,500);
            zima::kernel::ViewerMesh mesh;
            mesh.edges.push_back({{{-10,0,0},{10,0,0}}, {"feature","edge",{}}});
            mesh.dimensions.push_back({{-10,0,0},{10,0,0},{-10,10,0},{10,10,0},20,{"feature","parameter:length",{}}});
            view.set_mesh(mesh);view.set_reference_visibility(zima::viewer::ReferenceVisibility::Dimensions,true);
            view.show();view.raise();application.processEvents();view.repaint();application.processEvents();
            const auto plain_frame=view.grabFramebuffer();const auto plain_ui=view.grab().toImage();
            view.set_dimension_relations({{{"feature","parameter:length"},"d1 = 20"}});
            view.repaint();application.processEvents();view.repaint();application.processEvents();
            require(view.grabFramebuffer()==plain_frame,"Relation marker leaked into framebuffer output");
            require(view.grab().toImage()!=plain_ui,"Relation-driven dimension has no visible fx marker");
            view.set_dimension_relations({});view.repaint();application.processEvents();
            require(view.grab().toImage()==plain_ui,"Removing a relation retained its marker");
            std::cout<<"Relation editor cursor insertion, value inspection, Undo, resizing, Cancel and Unicode source passed\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_END_PLANES_ONLY"))return verify_end_plane_picker(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_POINT_MARKERS_ONLY")){verify_point_marker_colours(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TRANSLATIONS_ONLY")) return verify_translations(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLACEMENT_FIELD_HEIGHTS_ONLY")) return verify_part_dialog_layout(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SKETCH_LINE_STYLES_ONLY")) return verify_sketch_line_styles(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FACE_WIRE_ONLY")) {verify_face_wire(application,parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_BENCHMARK_SELECTION_WIRE")){benchmark_selection_wire(application,parent);return 0;}
        if(qEnvironmentVariableIsSet(
                "ZIMA_VERIFY_EDGE_TREATMENT_METHOD_ONLY")) {
            const std::vector<zima::kernel::EdgeReference> edges{
                {"source","edge-a",{}},{"source","edge-b",{}}};
            zima::document::HistoryContainer committed;
            auto fillet_definition=
                zima::document::PartDocument::create_fillet_container(edges);
            fillet_definition.edge_treatment.route_end_faces[0].first={
                "source","terminal-face",{}};
            auto* fillet=new zima::app::PrimitivePropertiesDialog(
                fillet_definition,
                false,false,[&](auto value) {
                    committed=std::move(value);
                },&parent);
            fillet->show();application.processEvents();
            auto* fillet_mode=fillet->findChild<QComboBox*>(
                "edgeTreatmentType");
            auto* fillet_zima=fillet->findChild<QCheckBox*>(
                "edgeTreatmentMethodZima");
            auto* fillet_occt=fillet->findChild<QCheckBox*>(
                "edgeTreatmentMethodOcct");
            require(fillet_mode&&fillet_zima&&fillet_occt&&
                    fillet_zima->isChecked()&&!fillet_occt->isChecked()&&
                    !fillet->findChild<QCheckBox*>(
                        "edgeTreatmentMethodAutomatic"),
                "Constant Fillet did not expose exactly ZIMA and OCCT");
            auto* item_tree=fillet->findChild<QTreeWidget*>(
                "edgeTreatmentEdges");
            require(item_tree&&item_tree->columnCount()==2&&
                    item_tree->topLevelItemCount()==3&&
                    item_tree->topLevelItem(0)->childCount()==0&&
                    item_tree->topLevelItem(1)->childCount()==0&&
                    item_tree->itemWidget(item_tree->topLevelItem(0),0)&&
                    item_tree->itemWidget(item_tree->topLevelItem(1),0)&&
                    !fillet->findChild<QTableWidget*>("edgeEndFace_0_0")&&
                    !fillet->findChild<QPushButton*>("restoreRouteButton"),
                "Fillet did not present direct removable items without route branches or end faces");
            fillet_occt->click();
            require(!fillet_zima->isChecked()&&fillet_occt->isChecked(),
                "Fillet method checkboxes are not mutually exclusive");
            for(unsigned order=2;order<=4;++order) {
                const auto row=fillet_mode->findData(QStringLiteral("blend_g%1").arg(order));
                require(row>=0,"Missing surface contact mode");
                fillet_mode->setCurrentIndex(row);
                const auto parameters=fillet->pending_value().edge_treatment;
                require(fillet_zima->isChecked()&&!fillet_occt->isEnabled()&&
                    zima::kernel::FilletRequest::blend_order(parameters.fillet_mode)==order&&
                    parameters.calculation_method==zima::document::EdgeTreatmentParameters::CalculationMethod::Zima,
                    "Surface contact mode did not select the native calculation");
            }
            fillet_mode->setCurrentIndex(
                fillet_mode->findData("linear"));
            require(fillet_zima->isChecked()&&fillet_occt->isEnabled(),
                "Variable Fillet changed or disabled ZIMA/OCCT selection");
            fillet_mode->setCurrentIndex(
                fillet_mode->findData("constant"));
            fillet->buttons()->button(QDialogButtonBox::Ok)->click();
            application.processEvents();
            require(committed.feature_kind==
                        zima::document::FeatureKind::Fillet&&
                    committed.edge_treatment.calculation_method==
                        zima::document::EdgeTreatmentParameters::
                            CalculationMethod::Zima&&
                    committed.edge_treatment.route_end_faces.size()==1&&
                    committed.edge_treatment.route_end_faces[0].first==
                        fillet_definition.edge_treatment.
                            route_end_faces[0].first,
                "Fillet Properties did not commit the ZIMA calculation path or preserve its terminal face");

            committed={};
            auto* chamfer=new zima::app::PrimitivePropertiesDialog(
                zima::document::PartDocument::create_chamfer_container(edges),
                false,false,[&](auto value) {
                    committed=std::move(value);
                },&parent);
            chamfer->show();application.processEvents();
            auto* chamfer_mode=chamfer->findChild<QComboBox*>(
                "edgeTreatmentType");
            auto* chamfer_zima=chamfer->findChild<QCheckBox*>(
                "edgeTreatmentMethodZima");
            auto* chamfer_occt=chamfer->findChild<QCheckBox*>(
                "edgeTreatmentMethodOcct");
            require(chamfer_mode&&chamfer_zima&&chamfer_occt&&
                    chamfer_zima->isChecked(),
                "Chamfer ZIMA/OCCT controls are missing");
            for(const char* mode:{"equal_distance","two_distances",
                    "distance_angle"}) {
                chamfer_mode->setCurrentIndex(
                    chamfer_mode->findData(mode));
                require(chamfer_zima->isChecked()&&
                        chamfer_occt->isEnabled(),
                    "A x A, A x B or A + angle changed the method controls");
            }
            chamfer->buttons()->button(QDialogButtonBox::Ok)->click();
            application.processEvents();
            require(committed.feature_kind==
                        zima::document::FeatureKind::Chamfer&&
                    committed.edge_treatment.chamfer_mode==
                        zima::document::EdgeTreatmentParameters::
                            ChamferMode::DistanceAngle&&
                    committed.edge_treatment.calculation_method==
                        zima::document::EdgeTreatmentParameters::
                            CalculationMethod::Zima,
                "Chamfer Properties did not commit ZIMA A + angle");
            using Parameters=zima::document::EdgeTreatmentParameters;
            for(const bool variable:{false,true}) {
                for(const auto method:{Parameters::CalculationMethod::Automatic,
                        Parameters::CalculationMethod::Zima,
                        Parameters::CalculationMethod::Occt}) {
                    auto existing=fillet_definition;
                    existing.edge_treatment.calculation_method=method;
                    existing.edge_treatment.fillet_mode=variable
                        ?Parameters::FilletMode::Linear:Parameters::FilletMode::Constant;
                    zima::app::PrimitivePropertiesDialog edit(existing,true,false,
                        [](auto){},&parent);
                    edit.setAttribute(Qt::WA_DeleteOnClose,false);
                    auto* occt=edit.findChild<QCheckBox*>("edgeTreatmentMethodOcct");
                    auto* zima=edit.findChild<QCheckBox*>("edgeTreatmentMethodZima");
                    const bool uses_occt=method==Parameters::CalculationMethod::Occt||
                        (method==Parameters::CalculationMethod::Automatic&&variable);
                    require(occt->isChecked()==uses_occt&&
                            edit.pending_value().edge_treatment.calculation_method==method,
                        "Opening Fillet Properties changed the saved calculation policy");
                    (uses_occt?zima:occt)->click();
                    require(edit.pending_value().edge_treatment.calculation_method==
                            (uses_occt?Parameters::CalculationMethod::Zima:
                                Parameters::CalculationMethod::Occt),
                        "Explicit method selection did not replace the saved policy");
                }
            }
            std::cout<<"ZIMA/OCCT Fillet and Chamfer method selection passed\n";
            return 0;
        }
        {
            QToolButton command(&parent);
            command.setGeometry(20,20,180,40);
            command.setText("Command");
            command.setStyleSheet(zima::app::command_button_style());
            new zima::app::LeftAlignedCommandLabel(&command);
            command.show();parent.raise();parent.activateWindow();
            QEventLoop exposed;QTimer::singleShot(200,&exposed,&QEventLoop::quit);exposed.exec();
            const auto previous_cursor=QCursor::pos();
            QCursor::setPos(command.mapToGlobal(command.rect().center()));
            application.processEvents();
            command.setAttribute(Qt::WA_UnderMouse,true);
            const auto hovered=command.grab().toImage();
            const auto native_background = [&](QStyle::State state) {
                QImage image(command.size(),QImage::Format_ARGB32_Premultiplied);
                image.fill(command.palette().color(QPalette::Window));
                QPainter painter(&image);QStyleOptionToolButton option;option.initFrom(&command);
                option.state &= ~(QStyle::State_MouseOver|QStyle::State_On|QStyle::State_Sunken);
                option.state |= state;option.iconSize=command.iconSize();
                option.subControls=QStyle::SC_ToolButton;
                if(state & QStyle::State_MouseOver)option.activeSubControls=QStyle::SC_ToolButton;
                option.toolButtonStyle=Qt::ToolButtonTextBesideIcon;
                command.style()->drawComplexControl(QStyle::CC_ToolButton,&option,&painter,&command);
                return image.pixelColor(160,20);
            };
            const auto background = [](const QImage& image) {
                return image.pixelColor(qRound(160*image.devicePixelRatio()),qRound(20*image.devicePixelRatio()));
            };
            if(background(hovered)!=native_background(QStyle::State_MouseOver)) {
                const auto* hit=QApplication::widgetAt(QCursor::pos());
                std::cerr<<"Command hover actual="<<background(hovered).name().toStdString()
                    <<" expected="<<native_background(QStyle::State_MouseOver).name().toStdString()
                    <<" hit="<<(hit?hit->metaObject()->className():"none")
                    <<" command="<<(hit==&command)<<" cursor="<<QCursor::pos().x()<<','<<QCursor::pos().y()<<'\n';
                hovered.save(QDir::tempPath()+"/zima-command-hover-failure.png");
            }
            require(background(hovered)==native_background(QStyle::State_MouseOver),
                "Command hover differs from the native Qt style");
            QCursor::setPos(parent.mapToGlobal(QPoint(400,200)));
            application.processEvents();
            command.setAttribute(Qt::WA_UnderMouse,true); // Simulate a lost Leave after a command.
            zima::app::CommandButtonHoverTracker::instance().reconcile();
            const auto stale=command.grab().toImage();
            require(background(stale)==native_background(QStyle::State_None),
                "Command retained hover after the cursor left");
            // A command can replace the toolbar/open Properties while Qt is
            // dispatching mouse release. Recover even if Leave/release never
            // reaches that button; repaint alone must not be the recovery trigger.
            QCursor::setPos(command.mapToGlobal(command.rect().center()));
            application.processEvents();
            static_cast<void>(command.grab());
            QCursor::setPos(parent.mapToGlobal(QPoint(400,200)));
            application.processEvents();
            command.setAttribute(Qt::WA_UnderMouse,true);
            command.setDown(true);
            const QPointF outside(400,200);
            QMouseEvent movement(QEvent::MouseMove,outside,outside,parent.mapToGlobal(outside.toPoint()),
                Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&parent,&movement);
            require(!command.testAttribute(Qt::WA_UnderMouse) && !command.isDown(),
                "Command retained hover/press state after a missed Leave/release and movement into View");
            command.setCheckable(true);command.setChecked(true);
            const auto active=command.grab().toImage();
            require(background(active)==QColor("#00D1FF"),
                "Active command is not azure");
            QCursor::setPos(command.mapToGlobal(command.rect().center()));application.processEvents();
            command.setAttribute(Qt::WA_UnderMouse,true);
            require(background(command.grab().toImage())==QColor("#00D1FF"),
                "Checked command hover lost its azure state");
            QCursor::setPos(parent.mapToGlobal(QPoint(400,200)));application.processEvents();
            command.setAttribute(Qt::WA_UnderMouse,false);
            require(background(command.grab().toImage())==QColor("#00D1FF"),
                "Leaving active command did not retain azure checked feedback");
            command.setChecked(false);command.setCheckable(false);
            int clicks=0;
            QObject::connect(&command,&QToolButton::clicked,[&]{++clicks;});
            QKeyEvent key_press(QEvent::KeyPress,Qt::Key_Space,Qt::NoModifier);
            QKeyEvent key_release(QEvent::KeyRelease,Qt::Key_Space,Qt::NoModifier);
            QApplication::sendEvent(&command,&key_press);
            QApplication::sendEvent(&parent,&movement);
            require(command.isDown(),"Hover cleanup cancelled a legitimate keyboard press");
            QApplication::sendEvent(&command,&key_release);
            require(clicks==1,"Hover cleanup changed keyboard command activation");
            QCursor::setPos(previous_cursor);
        }
        verify_point_marker_colours(application,parent);
        verify_rejected_placement_values(application);
        verify_stable_placement_rows();
        verify_interaction_colors(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_STABLE_PLACEMENT_ROWS_ONLY")) return 0;
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SHEET_ATTACHMENT_DIALOG_ONLY")) {verify_sheet_attachment_dialog(parent);verify_flat_attachment_dialog(parent);return 0;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PART_DIALOG_LAYOUT_ONLY")) return verify_part_dialog_layout(application,parent);
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_NUMERIC_ONLY")) return verify_numeric_fields(application,parent);
        for (const auto kind : {zima::document::FeatureKind::Fillet,
                zima::document::FeatureKind::Chamfer, zima::document::FeatureKind::Shell,
                zima::document::FeatureKind::DrillPoint}) for (const bool edit_mode : {false, true}) {
            auto initial = zima::document::PartDocument::create_twisted_sheet_container();
            initial.feature_kind = kind;
            auto* treatment = new zima::app::PrimitivePropertiesDialog(initial, edit_mode, false,
                [](zima::document::HistoryContainer) {}, &parent);
            auto* action = treatment->findChild<QPushButton*>("containerOriginSelectionButton");
            require(!action && treatment->property("originSelectionBound").toBool(),
                "A face/edge body operation exposes or permits rebinding an unrelated Origin action");
            delete treatment;
        }
        std::cout << "Treatment Origin policy passed for creation and editing" << std::endl;
        verify_origin_display_and_pick_seed(parent);
        verify_face_wire(application,parent);
        verify_feature_axis_highlight(application,parent);
        verify_sketch_line_styles(application,parent);
        verify_end_plane_picker(application,parent);
        verify_curve_placement_picker(application,parent);
        verify_sketch_endpoint_dialog(parent);
        verify_container_frame_dialog(parent);
        verify_sheet_attachment_dialog(parent);
        verify_flat_attachment_dialog(parent);
        verify_line_bend_dialog(parent);
        verify_sketch_reference_tree();
        {
            using namespace zima::app;
            int committed=0;
            auto initial=zima::document::PartDocument::create_shaft_thread_container();
            initial.shaft_thread.root_diameter=8.111;
            QPointer<ShaftThreadDialog> dialog=new ShaftThreadDialog(initial,[&](auto) { ++committed; },&parent);
            dialog->show();application.processEvents();
            require(dialog->windowFlags().testFlag(Qt::SubWindow),"Shaft thread dialog is not internal");
            auto* size=dialog->findChild<QComboBox*>("shaftThreadSize");
            auto* root=dialog->findChild<QDoubleSpinBox*>("shaftThreadRootDiameter");
            require(root && std::abs(root->value()-8.111)<1e-8,"Opening properties overwrote a custom root diameter");
            dialog->set_numeric("length",18);
            require(std::abs(dialog->pending().shaft_thread.root_diameter-8.111)<1e-8,"Length edit overwrote custom diameter");
            const auto catalog=load_thread_catalog("metric");
            const auto m10=std::ranges::find_if(catalog,[](const auto& value) { return value.designation=="M10"; });
            require(m10!=catalog.end(),"M10 is missing from the thread catalog");
            size->setCurrentIndex(size->findText("M10"));
            QMetaObject::invokeMethod(size,"activated",Q_ARG(int,size->currentIndex()));
            require(std::abs(root->value()-m10->external_root_diameter)<0.00051,
                "Catalog did not fill the external root diameter");
            root->setValue(8.05);dialog->set_numeric("length",19);
            require(std::abs(dialog->pending().shaft_thread.root_diameter-8.05)<1e-8,
                "Custom external root diameter was overwritten");
            auto wire_feature=dialog->pending();
            zima::kernel::SurfaceGeometry cylinder;
            cylinder.kind=zima::kernel::SurfaceGeometry::Kind::Cylinder;
            cylinder.radius=5;cylinder.axial_max=30;
            zima::kernel::FaceReference cylinder_ref{"wire-source","side",{}};
            cylinder_ref.surface=std::make_shared<const zima::kernel::SurfaceGeometry>(cylinder);
            zima::kernel::FaceReference start_ref{"wire-source","start",{}};
            start_ref.surface=std::make_shared<const zima::kernel::SurfaceGeometry>();
            wire_feature.shaft_thread.cylinder=cylinder_ref;wire_feature.shaft_thread.start=start_ref;
            zima::kernel::ViewerReferenceGeometry wire_refs;
            wire_refs.triangle_references={cylinder_ref,start_ref};
            const auto wire=shaft_thread_preview(wire_feature,wire_refs);
            require(wire.edges.size()==4 &&
                std::ranges::count_if(wire.edges,[](const auto& edge) { return edge.points.size()==3; })==1,
                "Thread preview must have three circles and one continuous generator");
            const auto exit=std::ranges::find_if(wire.edges,[](const auto& edge) {
                return edge.reference.semantic_key=="thread:boundary:runout:end:end";
            });
            require(exit!=wire.edges.end() && exit->points.size()==65 &&
                std::abs(exit->points.front().z-22)<1e-8 && std::abs(exit->points.front().x-5)<1e-8,
                "Preview omitted the nominal-radius circle at the runout end");
            auto* references=dialog->findChild<QTableWidget*>("shaftThreadReferences");
            require(references->columnCount()==4 && !references->verticalHeader()->isHidden() &&
                    references->horizontalHeader()->visualIndex(3)==0,
                "Thread actions replaced row numbering instead of using a separate column");
            references->cellClicked(0,1);dialog->set_reference(cylinder_ref,QStringLiteral("Cylinder"));
            references->cellWidget(0,3)->findChild<QPushButton*>()->click();
            require(references->rowCount()==4 && !dialog->reference(0) && dialog->active_reference()==0,
                "Clearing a mandatory Thread reference deleted its fixed row");
            auto* chamfer=dialog->findChild<QCheckBox*>("shaftThreadChamfer");
            auto* runout=dialog->findChild<QCheckBox*>("shaftThreadRunout");
            auto* end=dialog->findChild<QComboBox*>("shaftThreadEnd");
            require(!references->isRowHidden(2),"Entrance chamfer reference is hidden");
            QMetaObject::invokeMethod(references,"cellClicked",Q_ARG(int,2),Q_ARG(int,1));
            require(dialog->active_reference()==2 && chamfer->isChecked(),
                "Third reference did not arm entrance chamfer selection");
            end->setCurrentIndex(end->findData(static_cast<int>(zima::document::EndCondition::UpTo)));
            require(!runout->isChecked() && !runout->isEnabled() &&
                    !dialog->pending().shaft_thread.runout_enabled && dialog->active_reference()==3,
                "Up-to did not switch off runout and arm its own target");
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();
            require(committed==0,"Cancel committed shaft thread parameters");
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            dialog=new ShaftThreadDialog(initial,[&](auto) { ++committed; },&parent);
            dialog->show();application.processEvents();
            QMouseEvent short_middle(QEvent::MouseButtonRelease,QPointF(40,40),QPointF(40,40),QPointF(40,40),
                Qt::MiddleButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&parent,&short_middle);
            require(committed==0 && dialog->isVisible(),"Short middle click committed shaft thread");
            QMouseEvent double_middle(QEvent::MouseButtonDblClick,QPointF(40,40),QPointF(40,40),QPointF(40,40),
                Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            QApplication::sendEvent(&parent,&double_middle);
            application.processEvents();
            require(committed==1 && !dialog->isVisible(),"Shaft thread did not confirm over the owner View");
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        }
        {
            using namespace zima::app;
            using K=zima::sketcher::ConstraintKind;
            SketchInferenceSettings settings;
            auto sketch=zima::sketcher::Sketch::create_default();
            const auto anchor=sketch.add_point(17.0,23.0);
            static_cast<void>(sketch.add_point(-15.0,-7.0));
            const auto horizontal=infer_sketch_point_alignment(sketch,{40.0,23.05},0.1,settings);
            require(horizontal && horizontal->point_id==anchor && horizontal->kind==K::Horizontal && horizontal->position[1]==23.0,
                "New point did not align horizontally to an existing Sketch point");
            settings.disabled.insert(K::Horizontal);
            require(!infer_sketch_point_alignment(sketch,{40.0,23.05},0.1,settings),
                "Disabled automatic Horizontal still snapped the point");
            const auto vertical=infer_sketch_point_alignment(sketch,{17.05,40.0},0.1,settings);
            require(vertical && vertical->kind==K::Vertical,"Vertical inference was disabled together with Horizontal");
            settings={};
            require(infer_snapped_line_endpoint_direction(
                        {-8.31,3.0},{-20.0,3.05},0.1,settings)==K::Horizontal&&
                    infer_snapped_line_endpoint_direction(
                        {-8.31,3.0},{-8.26,10.0},0.1,settings)==K::Vertical&&
                    !infer_snapped_line_endpoint_direction(
                        {-8.31,3.0},{-20.0,3.2},0.1,settings),
                "Snapped line endpoint did not preserve direct H/V intent");
            settings.disabled.insert(K::Horizontal);
            require(!infer_snapped_line_endpoint_direction(
                        {-8.31,3.0},{-20.0,3.05},0.1,settings),
                "Disabled automatic Horizontal still owned a snapped endpoint");
            settings.disabled.insert(K::Coincident);settings.disabled.insert(K::EqualLength);
            require(!settings.enabled(K::PointOnLine) && !settings.enabled(K::PointReference) && !settings.enabled(K::EqualRadius),
                "Automatic relation aliases ignored their activity toggle");
            settings={};
            auto external=zima::sketcher::Sketch::create_external_reference(zima::sketcher::ExternalReferenceKind::Point);
            external.id="sketch:flat-attachment:last";external.cached_points={{5.,0.}};
            sketch.external_references.push_back(external);
            auto contacts=infer_external_point_contacts(sketch,{0.,0.},{10.,.02},.1,settings);
            require(contacts.size()==2&&contacts.front().midpoint&&contacts.front().reference_id==external.id,
                "External point midpoint and incidence were not offered");
            settings.disabled.insert(K::Midpoint);
            contacts=infer_external_point_contacts(sketch,{0.,0.},{10.,.02},.1,settings);
            require(contacts.size()==1&&!contacts.front().midpoint,"Disabled M still offered external midpoint");
            settings.disabled.insert(K::Coincident);
            require(infer_external_point_contacts(sketch,{0.,0.},{10.,.02},.1,settings).empty(),"Disabled C still offered incidence");
            settings={};sketch.external_references.back().broken=true;
            require(infer_external_point_contacts(sketch,{0.,0.},{10.,.02},.1,settings).empty(),"Broken external point offered for inference");
            QAction horizontal_action("Vodorovnost",&parent);
            horizontal_action.setObjectName("testHorizontal");
            int manual=0,commits=0;
            QObject::connect(&horizontal_action,&QAction::triggered,&parent,[&]{++manual;});
            const auto create=[&] {
                auto* dialog=new SketchConstraintsDialog(settings,{{K::Horizontal,&horizontal_action}},
                    [&](auto next){settings=next;++commits;},&parent);
                dialog->show();application.processEvents();return dialog;
            };
            auto* canceled=create();
            auto* toggle=canceled->findChild<QPushButton*>("testHorizontalAutomatic");
            require(toggle && toggle->isChecked() &&
                    toggle->styleSheet().contains("#00D1FF") &&
                    canceled->windowFlags().testFlag(Qt::SubWindow),
                "Constraint activity dialog is not internal or defaults are not enabled");
            toggle->click();canceled->buttons()->button(QDialogButtonBox::Cancel)->click();
            require(commits==0 && settings.enabled(K::Horizontal),"Cancel committed automatic constraint settings");
            auto* accepted=create();accepted->findChild<QPushButton*>("testHorizontalAutomatic")->click();
            accepted->buttons()->button(QDialogButtonBox::Ok)->click();
            require(commits==1 && !settings.enabled(K::Horizontal),"OK did not commit automatic constraint settings");
            auto* manual_dialog=create();manual_dialog->findChild<QPushButton*>("testHorizontalChoose")->click();
            application.processEvents();
            require(manual==1 && commits==1 && manual_dialog->isVisible() &&
                manual_dialog->findChild<QPushButton*>("testHorizontalChoose")->isChecked() &&
                manual_dialog->findChild<QPushButton*>("testHorizontalChoose")->styleSheet().contains("#00D1FF") &&
                !settings.enabled(K::Horizontal),
                "Manual constraint must stay active without closing or committing the window");
            manual_dialog->findChild<QPushButton*>("testHorizontalChoose")->click();
            require(manual==2 && manual_dialog->isVisible(),"Constraint cannot be selected repeatedly");
            manual_dialog->clear_active_choice();
            require(!manual_dialog->findChild<QPushButton*>("testHorizontalChoose")->isChecked(),
                "Canceled constraint remains active");
            manual_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();
            QPointer<SketchConstraintsDialog> middle=create();
            QMouseEvent middle_ok(QEvent::MouseButtonDblClick,QPointF(40,40),QPointF(40,40),QPointF(40,40),
                Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            QApplication::sendEvent(&parent,&middle_ok);application.processEvents();
            require(commits==2 && (!middle || !middle->isVisible()),"Constraint window did not accept middle double-click over its owner");

            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        }

        verify_history_tree_contract(application);

        {
            using namespace zima::app;
            zima::workspace::ReferenceIndex references;
            zima::document::ConstructionReference ref;
            ref.owner_id="source"; ref.semantic_key="plane:top";
            references.add(ref);
            zima::document::Placement placement;
            placement.references.push_back(ref);
            require(placement_reference_issue(placement,references).empty(),
                "Existing original reference was marked missing");
            placement.references.front().semantic_key="deleted-plane";
            const auto issue=placement_reference_issue(placement,references);
            require(!issue.empty(),"Deleted topology reference was not detected");
            placement.references.clear(); placement.reference_valid=false;
            require(!placement_reference_issue(placement,references).empty(),
                "Persisted unresolved placement was ignored");
            ref.instance_path="second";
            require(!references.missing(ref).empty(),
                "Reference from another occurrence incorrectly resolved");

            zima::assembly::PartOccurrence occurrence;
            zima::assembly::ComponentPlacementReference mate;
            mate.component_reference.owner_id="source";
            mate.component_reference.semantic_key="plane:top";
            mate.target_reference=mate.component_reference;
            occurrence.placement_references.push_back(mate);
            require(occurrence_reference_issue(occurrence,references).empty(),
                "Existing Assembly reference was marked missing");
            occurrence.placement_references.front().target_reference.instance_path.occurrence_ids={"other"};
            require(!occurrence_reference_issue(occurrence,references).empty(),
                "Assembly reference resolved against the wrong instance path");
            auto hidden_assembly=zima::assembly::AssemblyDocument::create_default();
            zima::assembly::PartOccurrence hidden;
            hidden.occurrence_id="hidden";hidden.source_document_id="hidden-source";
            hidden.visible=false;
            zima::assembly::ComponentPlacementReference hidden_mate;
            hidden_mate.component_reference={zima::assembly::MateReferenceKind::Point,zima::assembly::InstancePath{{"hidden"}},"hidden-source:origin","origin:point"};
            hidden_mate.target_reference={zima::assembly::MateReferenceKind::Point,{},hidden_assembly.document_id+":origin","origin:point"};
            hidden.placement_references.push_back(hidden_mate);
            hidden_assembly.components.push_back(hidden);
            const auto hidden_index=assembly_reference_index(hidden_assembly);
            require(occurrence_reference_issue(hidden,hidden_index).empty(),"Hiding a component marked its persisted references missing");
            require(!hidden_assembly.components.front().visible,"Reference validation changed component visibility");
            hidden.placement_references.front().target_reference.semantic_key="deleted";
            require(!occurrence_reference_issue(hidden,hidden_index).empty(),"Hidden component concealed a genuinely missing reference");
            auto document=zima::document::PartDocument::create_default();
            auto plane=zima::document::PartDocument::create_construction(zima::document::ConstructionKind::Plane);
            document.constructions.push_back(plane);
            zima::sketcher::Sketch sketch;
            sketch.plane_reference_owner_id=plane.entity_id;
            require(sketch_reference_issue(sketch,document).empty(),
                "Sketch plane entity identity was incorrectly marked missing");
            document.constructions.clear();
            require(!sketch_reference_issue(sketch,document).empty(),
                "Deleted Sketch plane was not detected");

            auto sweep=zima::document::PartDocument::create_sweep3d_container();
            auto point=zima::document::PartDocument::create_construction(zima::document::ConstructionKind::Point);
            sweep.sweep3d.path.curve_points.push_back(point);
            auto owned=zima::sketcher::Sketch::create_default();
            owned.owner_container_id=sweep.id;
            zima::document::Sweep3DProfile profile;
            profile.id="embedded-profile";profile.point_id=point.id;profile.sketch_id=owned.id;
            owned.plane_reference_owner_id="sweep3d:profile:"+profile.id;
            profile.sketch_serialized=owned.serialized();sweep.sweep3d.profiles.push_back(profile);
            require(feature_reference_issue(sweep,document,references).empty(),
                "Owned Sweep profile plane was mistaken for a missing construction");
            owned.plane_reference_owner_id="deleted-plane";
            sweep.sweep3d.profiles.front().sketch_serialized=owned.serialized();
            require(!feature_reference_issue(sweep,document,references).empty(),
                "Sweep ignored a genuinely missing profile plane");
            owned.plane_reference_owner_id="sweep3d:profile:"+profile.id;
            zima::sketcher::SketchExternalReference broken;
            broken.id="deleted-external";broken.broken=true;
            broken.source_document_id="source-document";broken.source_owner_id="source-feature";
            broken.source_semantic_key="source-edge";broken.cached_points={{0,0},{1,0}};
            owned.external_references.push_back(broken);
            sweep.sweep3d.profiles.front().sketch_serialized=owned.serialized();
            require(!feature_reference_issue(sweep,document,references).empty(),
                "Owned Sweep profile plane hid a broken external reference");

            QWidget host;auto* layout=new QVBoxLayout(&host);
            zima::ui::ContainerPlacementSection placement_fields(&host,layout,true);
            zima::kernel::ViewerReferenceGeometry geometry;
            geometry.triangle_references.push_back({"source-feature","profile-side-face",{}});
            zima::document::ConstructionReference source{{},"source-feature","profile-side-face",0,true};
            // A label's ordinal belongs to the complete owner/occurrence,
            // including noncontiguous repeats, not to a selected-support packet.
            auto numbered=geometry;
            numbered.triangle_references.insert(numbered.triangle_references.begin(),
                {{"other","unrelated",{}},{"source-feature","first",{}},
                 {"source-feature","first",{}},{"source-feature","profile-side-face","another-occurrence"}});
            zima::kernel::ViewerAxis named_axis;named_axis.reference={source.owner_id,source.semantic_key,{}};
            numbered.axes.push_back(named_axis);
            require(reference_display_label(source,numbered)==QString("Plocha 2"),
                "Face numbering or face/axis label precedence changed");
            numbered.triangle_references.clear();
            require(reference_display_label(source,numbered)==QString("Osa 1"),
                "Axis label precedence changed");
            placement_fields.set_reference_label_resolver([&](const auto& ref){return reference_display_label(ref,geometry);});
            QString entry_error;
            require(placement_fields.set_reference(0,source,"obsolete opaque ID",&entry_error),"Cannot enter original face reference");
            auto* reference_table=placement_fields.reference_table();
            require(reference_table->item(0,1)->text().contains("Plocha 1")&&!reference_table->item(0,1)->text().contains("profile-side-face"),
                "Reference label exposes its opaque topology ID");
            geometry.triangle_references.clear();placement_fields.refresh_reference_table();
            auto* missing_field=dynamic_cast<zima::ui::ReferenceCellItem*>(reference_table->item(0,1));
            require(missing_field&&missing_field->text().isEmpty()&&missing_field->is_missing()&&
                placement_fields.references().front().semantic_key==source.semantic_key,
                "Missing reference did not remain repairable in a blank marked field");
            require(!reference_table->cellWidget(0,4)->findChild<QToolButton*>()->isEnabled(),"Missing reference still enables inspection");
            geometry.triangle_references.push_back({source.owner_id,source.semantic_key,{}});placement_fields.refresh_reference_table();
            require(!dynamic_cast<zima::ui::ReferenceCellItem*>(reference_table->item(0,1))->is_missing(),"Repaired reference remains marked missing");
            QTreeWidget tree;
            tree.setColumnCount(1);
            tree.setItemDelegate(new ReferenceTreeDelegate(&tree));
            tree.setStyleSheet("QTreeWidget::item:selected { background: #356E22; } "
                               "QTreeWidget::item:hover { background: transparent; }");
            auto* row=new QTreeWidgetItem(&tree,{"Missing reference"});
            TreeReferenceState state;
            const auto missing=[&]{return row->data(0,missing_reference_role).toBool();};
            state.apply(row,"part","feature",issue);
            require(missing(),"Missing reference did not mark Tree row");
            QStyleOptionViewItem option;
            option.rect=QRect(0,0,240,24);
            option.state=QStyle::State_Enabled|QStyle::State_Selected;
            QImage painted(240,24,QImage::Format_ARGB32);
            painted.fill(Qt::black);
            { QPainter painter(&painted);
              tree.itemDelegate()->paint(&painter,option,tree.model()->index(0,0)); }
            require(painted.pixelColor(220,12)==missing_reference_color(),
                "Selected missing-reference row lost its red background");
            QDialog canceled;

            canceled.reject();
            state.apply(row,"part","feature",issue);
            require(missing(),"Cancel acknowledged a missing reference");
            QDialog accepted;

            accepted.accept();
            state.apply(row,"part","feature",issue);
            require(missing() && !placement.reference_valid,
                "OK must not hide an unresolved reference");
            state.apply(row,"part","feature",issue);
            require(missing(),"Tree refresh hid an unresolved reference");
            state.apply(row,"assembly","feature",issue);
            require(missing(),"OK acknowledged another document's object");
            state.apply(row,"part","feature",issue+"new-reference");
            require(missing(),"A newly lost reference was not marked again");
            state.apply(row,"part","feature","");
            state.apply(row,"part","feature",issue);
            require(missing(),"Repair and subsequent loss reused obsolete acknowledgement");
        }
        require(!zima::app::resource_icon("sketch-3d").isNull(),
                "3D-Curve icon is missing from Qt resources");
        require(!zima::app::resource_icon("sweep").isNull(),
                "3D-Sweep icon is missing from Qt resources");
        require(!zima::app::resource_icon("shell").isNull(),
                "Shell icon is missing from Qt resources");
        require(!zima::app::resource_icon("surface-sewing").isNull(),
                "Surface Sewing icon is missing from Qt resources");
        require(!zima::app::resource_icon("save-as").isNull(),
                "Save-As icon is missing from Qt resources");
        for(const auto* name:{"import-step","import-iges","import-stl","import-dxf","geometry"})
            for(const auto size:{16,24,32}) {
                const auto icon=zima::app::resource_icon(name);
                require(!icon.isNull()&&!icon.pixmap(size,size).isNull(),
                    "Import format/content icon is missing from Qt resources");
            }

        bool cancel_committed = false;
        auto* cancel_dialog = new zima::app::PrimitivePropertiesDialog(
            initial, false, false,
            [&](zima::document::HistoryContainer) { cancel_committed = true; },
            &parent);
        cancel_dialog->show();
        application.processEvents();
        require(cancel_dialog->isSizeGripEnabled(),
                "Shared internal Properties windows must be mouse-resizable");
        cancel_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();
        application.processEvents();
        require(!cancel_committed, "Cancel committed pending Box changes");

        int ok_commits = 0;
        zima::document::HistoryContainer committed;
        auto* ok_dialog = new zima::app::PrimitivePropertiesDialog(
            initial, false, false,
            [&](zima::document::HistoryContainer value) {
                ++ok_commits;
                committed = std::move(value);
            },
            &parent);
        ok_dialog->show();
        application.processEvents();
        require(ok_dialog->windowTitle() ==
                    QStringLiteral("Vlastnosti krouceného plechu"),
                "Create and edit must share the same Properties title");
        auto* length = ok_dialog->findChild<QDoubleSpinBox*>("twistedSheetLength");
        require(length != nullptr, "Box dialog must expose its length");
        int box_preview_updates = 0;
        double previewed_box_length = 0.0;
        ok_dialog->set_preview_callback(
            [&](const zima::document::HistoryContainer& preview) {
                ++box_preview_updates;
                previewed_box_length = preview.twisted_sheet.length;
            });
        auto* box_width = ok_dialog->findChild<QDoubleSpinBox*>("twistedSheetWidth");
        auto* box_height = ok_dialog->findChild<QDoubleSpinBox*>("twistedSheetThickness");
        require(box_width != nullptr && box_height != nullptr &&
                    ok_dialog->set_inline_parameter_value("length", 125.0) &&
                    ok_dialog->set_inline_parameter_value("width", 85.0) &&
                    ok_dialog->set_inline_parameter_value("thickness", 55.0) &&
                    length->value() == 125.0 && box_width->value() == 85.0 &&
                    box_height->value() == 55.0 &&
                    box_preview_updates >= 4 &&
                    previewed_box_length == 125.0,
                "Inline Box dimensions did not reach their live fields or wire preview");
        const auto translations =
            ok_dialog->findChildren<QDoubleSpinBox*>("primitiveTranslation");
        require(translations.size() == 3,
                "Box dialog must expose three translation coordinates");
        translations.front()->setValue(42.0);
        ok_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(ok_commits == 1, "OK must commit exactly once");
        require(committed.twisted_sheet.length == 125.0, "OK did not commit edited length");
        require(committed.twisted_sheet.width == 85.0 &&
                    committed.twisted_sheet.thickness == 55.0,
                "OK did not commit inline-edited Box width/height");
        require(committed.placement.x == 42.0,
                "OK did not commit container placement");

        verify_hole_step(application,parent);

        auto fillet = initial;
        fillet.feature_kind = zima::document::FeatureKind::Fillet;
        fillet.name = "Zaoblení";
        fillet.edge_treatment.routes.clear();
        zima::document::HistoryContainer committed_fillet;
        auto* fillet_dialog = new zima::app::PrimitivePropertiesDialog(
            fillet, false, false,
            [&](zima::document::HistoryContainer value) {
                committed_fillet = std::move(value);
            }, &parent);
        fillet_dialog->show();
        const std::vector<zima::kernel::EdgeReference> grouped_fillet_edges{
            {"body-owner", "edge:first", {}},
            {"body-owner", "edge:second", {}},
            {"body-owner", "edge:third", {}}};
        fillet_dialog->set_edge_groups({grouped_fillet_edges});
        require(fillet_dialog->windowTitle() ==
                    QStringLiteral("Vlastnosti zaoblení"),
                "Fillet create/edit dialog does not use a Properties title");
        auto* fillet_routes = fillet_dialog->findChild<QTreeWidget*>(
            "edgeTreatmentEdges");
        require(fillet_routes != nullptr && fillet_routes->columnCount() == 2 &&
                    fillet_routes->topLevelItemCount() == 4 &&
                    fillet_routes->topLevelItem(0)->childCount() == 0 &&
                    fillet_routes->topLevelItem(1)->childCount() == 0 &&
                    fillet_routes->topLevelItem(2)->childCount() == 0 &&
                    fillet_routes->topLevelItem(3)->childCount() == 0,
                "Fillet did not present every selected segment as a direct item");
        require(fillet_dialog->findChild<QLineEdit*>()->isHidden(),
                "Fillet dialog retained the unrelated container-name editor");
        std::optional<std::size_t> removed_member;std::size_t removed_group=99;
        fillet_dialog->set_edge_group_callbacks([&](std::size_t group,std::optional<std::size_t> member){
            removed_group=group;removed_member=member;
        },[](std::size_t){});
        fillet_dialog->findChild<QWidget*>("edgeMemberRemove0_1")->findChild<QPushButton*>()->click();
        require(removed_group==0 && removed_member==1,"Fillet row removal addressed another edge");
        require(!fillet_dialog->findChild<QWidget*>("edgeRouteRemove0"),
                "Fillet retained a route-level remove control");
        fillet_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(committed_fillet.edge_treatment.flattened_edges() ==
                    grouped_fillet_edges &&
                    committed_fillet.edge_treatment.routes.size() == 1 &&
                    committed_fillet.edge_treatment.routes.front().size() == 3,
                "Fillet dialog did not persist one three-object route");

        std::vector<zima::kernel::FaceReference> shell_faces{
            {"body-owner", "face:top", {}},
            {"body-owner", "face:front", {}}};
        auto shell = zima::document::PartDocument::create_shell_container(
            shell_faces);
        zima::document::HistoryContainer committed_shell;
        auto* shell_dialog = new zima::app::PrimitivePropertiesDialog(
            shell, false, false,
            [&](zima::document::HistoryContainer value) {
                committed_shell = std::move(value);
            }, &parent);
        shell_dialog->show();
        application.processEvents();
        auto* shell_list =
            shell_dialog->findChild<QTableWidget*>("shellFaces");
        auto* shell_thickness =
            shell_dialog->findChild<QDoubleSpinBox*>("shellThickness");
        auto* remove_shell =
            shell_list->cellWidget(1,0)->findChild<QPushButton*>();
        int shell_selection_requests = 0;
        shell_dialog->set_shell_face_callbacks(
            [&](std::size_t index) {
                shell_faces.erase(shell_faces.begin() + index);
                shell_dialog->set_shell_faces(shell_faces);
            },
            [&] { ++shell_selection_requests; });
        shell_dialog->set_shell_face_selection_active(true);
        require(shell_dialog->windowTitle() ==
                    QObject::tr("Vlastnosti Shellu") &&
                    shell_list != nullptr && shell_list->rowCount() == 3 &&
                    shell_thickness != nullptr &&
                    remove_shell != nullptr &&
                    shell_dialog->findChild<QLineEdit*>()->isHidden() &&
                    shell_dialog->findChild<QTableWidget*>(
                        "primitiveReferenceTable") == nullptr &&
                    dynamic_cast<zima::ui::ReferenceCellItem*>(shell_list->item(2,1))->is_active_input(),
                "Shell did not use the shared Properties presentation or "
                "its dedicated face/thickness controls");
        shell_list->setCurrentCell(1,1);
        remove_shell->click();
        require(shell_list->rowCount() == 2 &&
                    shell_faces.size() == 1,
                "Shell face list did not remove the selected entry");
        const auto item_position =
            shell_list->visualItemRect(shell_list->item(0,1)).center();
        QMouseEvent shell_list_click(
            QEvent::MouseButtonPress, item_position, item_position,
            shell_list->viewport()->mapToGlobal(item_position),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(shell_list->viewport(), &shell_list_click);
        require(shell_selection_requests == 1,
                "Clicking the Shell face list did not reactivate picking");
        shell_thickness->setValue(2.5);
        shell_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(committed_shell.feature_kind ==
                    zima::document::FeatureKind::Shell &&
                    committed_shell.shell.selected_faces == shell_faces &&
                    committed_shell.shell.thickness == 2.5,
                "Shell Properties lost its selected faces or thickness");

        bool closed_shell_committed = false;
        auto* closed_shell_dialog = new zima::app::PrimitivePropertiesDialog(
            zima::document::PartDocument::create_shell_container(),
            false, false,
            [&](zima::document::HistoryContainer value) {
                closed_shell_committed =
                    value.feature_kind == zima::document::FeatureKind::Shell &&
                    value.shell.selected_faces.empty();
            }, &parent);
        closed_shell_dialog->show();
        application.processEvents();
        closed_shell_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(closed_shell_committed,
            "Shell Properties rejected a closed shell without opening faces");

        const auto confirmation_feature = zima::document::PartDocument::create_extrusion_container("confirmation-profile");
        int middle_commits = 0;
        zima::document::CombineMode middle_operation =
            zima::document::CombineMode::Add;
        auto* middle_dialog = new zima::app::PrimitivePropertiesDialog(
            confirmation_feature, true, true,
            [&](zima::document::HistoryContainer value) {
                ++middle_commits;
                middle_operation = value.combine_mode;
            },
            &parent);
        middle_dialog->show();
        application.processEvents();
        auto* operation = middle_dialog->findChild<QComboBox*>();
        require(operation != nullptr, "Box dialog has no operation selector");
        operation->setCurrentIndex(operation->findData("subtract"));
        QMouseEvent middle_press(
            QEvent::MouseButtonPress,
            QPointF(50.0, 50.0),
            QPointF(50.0, 50.0),
            QPointF(50.0, 50.0),
            Qt::MiddleButton,
            Qt::MiddleButton,
            Qt::NoModifier);
        QApplication::sendEvent(&parent, &middle_press);
        QMouseEvent middle_release(
            QEvent::MouseButtonRelease,
            QPointF(50.0, 50.0),
            QPointF(50.0, 50.0),
            QPointF(50.0, 50.0),
            Qt::MiddleButton,
            Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(&parent, &middle_release);
        application.processEvents();
        require(middle_commits == 0,
                "A short middle-button click confirmed Properties");
        QMouseEvent middle_double_click(
            QEvent::MouseButtonDblClick,
            QPointF(50.0, 50.0),
            QPointF(50.0, 50.0),
            QPointF(50.0, 50.0),
            Qt::MiddleButton,
            Qt::MiddleButton,
            Qt::NoModifier);
        QWidget unrelated_window;
        QApplication::sendEvent(&unrelated_window, &middle_double_click);
        require(middle_commits == 0,
            "Middle double-click in another workspace confirmed this dialog");
        QApplication::sendEvent(&parent, &middle_double_click);
        application.processEvents();
        require(middle_commits == 1,
                "Middle-button double-click outside dialog did not invoke OK");
        require(middle_operation == zima::document::CombineMode::Subtract,
                "Properties dialog did not commit subtract mode");

        int view_middle_commits = 0;
        auto* view_middle_dialog = new zima::app::PrimitivePropertiesDialog(
            confirmation_feature, false, false,
            [&](zima::document::HistoryContainer) { ++view_middle_commits; },
            &parent);
        zima::viewer::MeshView view(&parent);
        view.setGeometry(0, 0, 500, 360);
        view.show();
        zima::kernel::ViewerMesh empty_document_mesh;
        empty_document_mesh.axes.push_back({
            {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, 8.0,
            {"part-origin", "origin:axis:x", {}}});
        view.set_mesh(std::move(empty_document_mesh));
        const auto startup_camera = view.camera_state();
        require(std::abs(startup_camera[4] - view.height()*25.4/(2.0*view.physicalDpiY())) < 0.01 && startup_camera[7] < startup_camera[4],
                "Empty document camera does not expose a useful metric working area "
                "independently of the screen-constant Origin size");
        // A first sketch can publish its origin more than once through the
        // owned profile and its editing overlay. Those are datums, not bounds.
        zima::kernel::ViewerMesh first_sketch;
        first_sketch.points.push_back({{0,0,0},{"sketch","external_point:sketch_origin",{}},{},true});
        first_sketch.points.push_back(first_sketch.points.front());
        first_sketch.axes.push_back({{0,0,0},{1,0,0},100,{"sketch","sketch_axis:x",{}}});
        view.set_mesh(first_sketch);
        require(std::abs(view.camera_state()[4]-startup_camera[4])<0.01,
            "Duplicated Sketch origins zoomed the first sketch to submillimetre size");
        require(view.projection_mode() ==
                    zima::viewer::ProjectionMode::Orthographic &&
                    !view.fly_navigation_enabled(),
                "Viewer did not start in the established orthographic CAD mode");
        view.set_projection_mode(zima::viewer::ProjectionMode::Perspective);
        // The same wheel direction must widen/narrow the visible model scale
        // in all four independent projection/navigation combinations.
        for(const bool perspective : {false,true}) for(const bool fly : {false,true}) {
            zima::viewer::MeshView navigation(&parent);
            navigation.resize(500,360);
            navigation.set_projection_mode(perspective ? zima::viewer::ProjectionMode::Perspective
                : zima::viewer::ProjectionMode::Orthographic);
            navigation.set_fly_navigation_enabled(fly);
            const auto before=navigation.world_tolerance_for_pixels(10);
            QWheelEvent out(QPointF(250,180),QPointF(250,180),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::ScrollUpdate,false);
            QApplication::sendEvent(&navigation,&out);
            const auto wider=navigation.world_tolerance_for_pixels(10);
            require(wider>before,"Positive wheel step zoomed inward in a navigation mode");
            QWheelEvent in(QPointF(250,180),QPointF(250,180),QPoint(),QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::ScrollUpdate,false);
            QApplication::sendEvent(&navigation,&in);
            require(navigation.world_tolerance_for_pixels(10)<wider,"Negative wheel step zoomed outward in a navigation mode");
        }
        require(view.projection_mode() ==
                    zima::viewer::ProjectionMode::Perspective,
                "Perspective projection was not activated");
        auto displaced_camera = startup_camera;
        displaced_camera[0] = 1.0F;
        displaced_camera[1] = 0.0F;
        displaced_camera[2] = 0.0F;
        displaced_camera[3] = 0.0F;
        displaced_camera[5] = 73.0F;
        displaced_camera[6] = -41.0F;
        view.set_camera_state(displaced_camera);
        view.set_fly_navigation_enabled(true);
        require(view.fly_navigation_enabled() &&
                    view.projection_mode() ==
                        zima::viewer::ProjectionMode::Perspective,
                "Fly navigation did not remain independent of perspective");
        view.set_projection_mode(zima::viewer::ProjectionMode::Orthographic);
        require(view.fly_navigation_enabled() &&
                    view.projection_mode() ==
                        zima::viewer::ProjectionMode::Orthographic,
                "Changing projection unexpectedly disabled Fly navigation");
        const float ortho_fly_scale_before = view.camera_state()[4];
        QWheelEvent ortho_fly_wheel(QPointF(40, 40), QPointF(40, 40),
            QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
            Qt::ScrollUpdate, false);
        QApplication::sendEvent(&view, &ortho_fly_wheel);
        require(std::abs(view.camera_state()[4] - ortho_fly_scale_before) >
                    1.0e-4F,
                "Mouse wheel did not zoom while Fly navigation used Ortho projection");
        view.set_fly_navigation_enabled(false);
        const auto restored_camera = view.camera_state();
        require(view.projection_mode() ==
                    zima::viewer::ProjectionMode::Orthographic &&
                    !view.fly_navigation_enabled() &&
                    std::abs(restored_camera[0] - startup_camera[0]) < 1.0e-4F &&
                    std::abs(restored_camera[1] - startup_camera[1]) < 1.0e-4F &&
                    std::abs(restored_camera[2] - startup_camera[2]) < 1.0e-4F &&
                    std::abs(restored_camera[3] - startup_camera[3]) < 1.0e-4F &&
                    std::abs(restored_camera[5]) < 1.0e-4F &&
                    std::abs(restored_camera[6]) < 1.0e-4F,
                "Leaving Fly did not restore the default isometric CAD camera");
        view.set_reference_visibility(
            zima::viewer::ReferenceVisibility::Origins, false);
        require(!view.reference_visible(
                    zima::viewer::ReferenceVisibility::Origins) &&
                    view.reference_visible(
                        zima::viewer::ReferenceVisibility::Planes) &&
                    view.reference_visible(
                        zima::viewer::ReferenceVisibility::Axes),
                "Hiding the Origin incorrectly changed the independent user "
                "Plane/Axis visibility switches");
        view.set_reference_visibility(
            zima::viewer::ReferenceVisibility::Origins, true);
        {
            zima::viewer::MeshView origins(&parent);
            origins.setGeometry(0,0,500,360);
            zima::kernel::ViewerMesh packet;
            for (const std::string path : {std::string{},std::string{"first"},std::string{"second"}})
                packet.points.push_back({{0,0,0},{"shared-part:origin","origin:point",path}});
            origins.set_mesh(packet);
            origins.set_selection_contract({zima::viewer::CandidateKind::Vertex});
            origins.show();application.processEvents();
            const auto paths = [&] {
                std::set<std::string> found;
                for(const auto& candidate:origins.selection_candidates_at(QPointF(250,180)))
                    if(candidate.semantic_key=="origin:point")found.insert(candidate.instance_path);
                return found;
            };
            require(paths()==std::set<std::string>{"","first","second"},
                "Repeated origin fixture is missing candidates");
            std::set<std::string> requested;
            origins.set_origin_visibility_filter([&](const auto& key) {
                return key.instance_path.empty()||requested.contains(key.instance_path);
            });
            require(paths()==std::set<std::string>{""},
                "Feature command offered unrequested component origins");
            requested.insert("first");
            require(paths()==std::set<std::string>{"","first"},
                "Requesting one origin exposed another occurrence of the same Part");
            requested.clear();
            require(paths()==std::set<std::string>{""},"Origin toggle did not hide its candidates");
            origins.set_origin_visibility_filter({});
            require(paths()==std::set<std::string>{"","first","second"},
                "Closing command failed to restore ordinary origin visibility");
        }
        view_middle_dialog->show();
        application.processEvents();
        QMouseEvent view_middle_double_click(
            QEvent::MouseButtonDblClick,
            QPointF(250.0, 180.0),
            QPointF(250.0, 180.0),
            QPointF(250.0, 180.0),
            Qt::MiddleButton,
            Qt::MiddleButton,
            Qt::NoModifier);
        QApplication::sendEvent(&view, &view_middle_double_click);
        application.processEvents();
        require(view_middle_commits == 1,
                "Middle-button double-click over the owning view did not invoke OK");

        int rebuilding_middle_commits = 0;
        QPointer<QWidget> replaced_view = new QWidget(&parent);
        replaced_view->show();
        auto* rebuilding_dialog = new zima::app::PrimitivePropertiesDialog(
            confirmation_feature, false, false,
            [&](zima::document::HistoryContainer) {
                ++rebuilding_middle_commits;
                delete replaced_view.data();
            }, &parent);
        rebuilding_dialog->show();
        application.processEvents();
        QMouseEvent rebuilding_middle_double_click(
            QEvent::MouseButtonDblClick,
            QPointF(20.0, 20.0), QPointF(20.0, 20.0),
            QPointF(20.0, 20.0), Qt::MiddleButton,
            Qt::MiddleButton, Qt::NoModifier);
        QApplication::sendEvent(replaced_view.data(),
            &rebuilding_middle_double_click);
        application.processEvents();
        require(rebuilding_middle_commits == 1 && !replaced_view,
            "Middle-button confirmation did not survive rebuilding its watched View");

        // Geometry may grow without Fit All: clipping must follow the current
        // mesh while the user's camera remains unchanged (Part or Skeleton).
        {
            zima::viewer::MeshView growing_view(&parent);
            growing_view.setGeometry(0, 0, 500, 360);
            zima::kernel::ViewerMesh packet;
            packet.vertices = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
            packet.triangles = {0, 1, 2};
            packet.triangle_references.push_back({"growing-part", "face", {}});
            growing_view.set_mesh(packet);
            growing_view.fit_all();
            auto camera = growing_view.camera_state();
            camera[0] = 1; camera[1] = camera[2] = camera[3] = 0;
            growing_view.set_camera_state(camera);
            growing_view.show();
            application.processEvents();
            const auto initial_frame = growing_view.grabFramebuffer();
            require(!initial_frame.isNull(), "Missing clipping regression framebuffer");
            const auto face_color = initial_frame.pixelColor(
                initial_frame.width()/2, initial_frame.height()/2);
            for (const auto mode : {zima::viewer::ProjectionMode::Orthographic,
                                     zima::viewer::ProjectionMode::Perspective}) {
                growing_view.set_projection_mode(mode);
                const auto unchanged_camera = growing_view.camera_state();
                for (const double depth : {-10000.0, -1000000.0, 1000000.0}) {
                    if (mode == zima::viewer::ProjectionMode::Perspective && depth > 0) continue;
                    packet.vertices = {{-2000000, -2000000, depth},
                        {2000000, -2000000, depth}, {0, 2000000, depth}};
                    growing_view.set_mesh(packet, false);
                    application.processEvents();
                    require(growing_view.camera_state() == unchanged_camera,
                        "Updating geometry changed the user's camera");
                    require(framebuffer_contains_color_near(growing_view.grabFramebuffer(),
                        growing_view.size(), {250, 180}, face_color, 8),
                        "Geometry grown beyond the last Fit All was depth-clipped");
                }
            }
        }

        zima::kernel::ViewerMesh selection_mesh;
        selection_mesh.vertices = {
            {-0.5, -0.5, 0.0}, {0.5, -0.5, 0.0}, {0.0, 0.5, 0.0}};
        selection_mesh.triangles = {0, 1, 2};
        selection_mesh.triangle_references.push_back(
            {"selection-owner", "face", {}});
        zima::viewer::MeshView selection_view(&parent);
        selection_view.setGeometry(0, 0, 500, 360);
        selection_view.set_mesh(std::move(selection_mesh));
        selection_view.show();
        application.processEvents();
        selection_view.confirm_container("selection-owner");
        require(selection_view.confirmed_candidate().has_value(),
                "Selection fixture did not confirm its candidate");
        int empty_selection_callbacks = 0;
        selection_view.set_empty_confirmation_callback(
            [&] { ++empty_selection_callbacks; });
        QMouseEvent empty_left_click(
            QEvent::MouseButtonPress,
            QPointF(5.0, 5.0),
            QPointF(5.0, 5.0),
            QPointF(5.0, 5.0),
            Qt::LeftButton,
            Qt::LeftButton,
            Qt::NoModifier);
        QApplication::sendEvent(&selection_view, &empty_left_click);
        application.processEvents();
        require(!selection_view.confirmed_candidate().has_value(),
                "Empty LMB click left stale view selection confirmed");
        require(empty_selection_callbacks == 1,
                "Empty LMB click did not notify tree/view selection clearing");

        zima::kernel::ViewerMesh shaded_treatment_mesh;
        shaded_treatment_mesh.vertices = {
            {-1.0, -1.0, 0.0}, {1.0, -1.0, 0.0}, {0.0, 1.0, 0.0}};
        shaded_treatment_mesh.triangles = {0, 1, 2};
        shaded_treatment_mesh.triangle_references.push_back(
            {"fillet-container", "fillet-face", {}});
        zima::kernel::ViewerEdge treatment_edge{
            {{-0.7, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.7, 0.20, 0.0}},
            {"input-solid", "edge:treatment-boundary", {}}};
        treatment_edge.edge_treatment_owner_ids = {"fillet-container"};
        shaded_treatment_mesh.edges.push_back(std::move(treatment_edge));
        auto same_reference_other_edge = shaded_treatment_mesh.edges.front();
        same_reference_other_edge.points = {
            {-0.7, 0.65, 0.0}, {0.7, 0.65, 0.0}};
        same_reference_other_edge.edge_treatment_owner_ids.clear();
        // Reproduce an imperfect kernel-history assignment: even if a
        // non-boundary edge carries the treatment as display owner, the
        // Container must use the exact generated-face boundary indices only.
        same_reference_other_edge.display_owner_id = "fillet-container";
        shaded_treatment_mesh.edges.push_back(
            std::move(same_reference_other_edge));
        auto straight_treatment_edge = shaded_treatment_mesh.edges.front();
        straight_treatment_edge.reference.semantic_key =
            "edge:treatment-longitudinal";
        straight_treatment_edge.points = {
            {-0.7, -0.45, 0.0}, {0.7, -0.45, 0.0}};
        shaded_treatment_mesh.edges.push_back(
            std::move(straight_treatment_edge));
        zima::viewer::MeshView shaded_treatment_view(&parent);
        shaded_treatment_view.setGeometry(0, 0, 500, 360);
        shaded_treatment_view.set_mesh(std::move(shaded_treatment_mesh));
        shaded_treatment_view.set_display_mode(
            zima::viewer::DisplayMode::Shaded);
        shaded_treatment_view.set_selection_contract(
            {zima::viewer::CandidateKind::Container});
        shaded_treatment_view.show();
        shaded_treatment_view.fit_all();
        application.processEvents();
        const QPointF treatment_pointer(250.0, 180.0);
        QMouseEvent treatment_hover(QEvent::MouseMove,
            treatment_pointer, treatment_pointer, treatment_pointer,
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&shaded_treatment_view, &treatment_hover);
        application.processEvents();
        const auto treatment_candidate =
            shaded_treatment_view.hovered_candidate();
        const auto treatment_edge_indices = shaded_treatment_view
            .edge_treatment_boundary_edge_indices("fillet-container");
        require(treatment_edge_indices.size() == 2 &&
                    treatment_edge_indices.contains(0) &&
                    treatment_edge_indices.contains(2),
                "Fillet display highlight omitted a curved or longitudinal "
                "boundary edge, or mixed another occurrence of the same "
                "stable model reference into the treatment boundary");
        shaded_treatment_view.set_feature_hover_edge_indices(
            treatment_edge_indices);
        application.processEvents();
        const auto shaded_treatment_frame =
            shaded_treatment_view.grabFramebuffer();
        require(treatment_candidate &&
                    treatment_candidate->kind ==
                        zima::viewer::CandidateKind::Container &&
                    treatment_candidate->owner_id == "fillet-container" &&
                    framebuffer_contains_color_near(shaded_treatment_frame,
                        shaded_treatment_view.size(), treatment_pointer,
                        QColor("#00D1FF")),
                "Plain Shaded mode did not show the exact orange persisted "
                "Fillet/Chamfer boundary edge offered by the common picker");
        shaded_treatment_view.set_feature_hover_edge_indices({});
        shaded_treatment_view.confirm_container("fillet-container");
        shaded_treatment_view.set_feature_selected_edge_indices(
            treatment_edge_indices);
        application.processEvents();
        const auto selected_treatment_frame =
            shaded_treatment_view.grabFramebuffer();
        require(framebuffer_contains_color_near(selected_treatment_frame,
                    shaded_treatment_view.size(), treatment_pointer,
                    QColor("#00D1FF")),
                "Confirmed Fillet/Chamfer did not show its exact boundary edge "
                "in green");

        // A selected internal wire must survive solid occlusion in every
        // display mode, without confirming an object during dimension edit.
        zima::kernel::ViewerMesh internal_wire_mesh;
        internal_wire_mesh.vertices = {{-2,-2,1},{2,-2,1},{0,2,1},
                                      {-2,-2,-1},{2,-2,-1},{0,2,-1}};
        internal_wire_mesh.triangles = {0,1,2,3,4,5};
        internal_wire_mesh.triangle_references = {{"body","front",{}},{"body","back",{}}};
        internal_wire_mesh.edges.push_back({{{-0.5,0,0},{0.5,0,0}},
            {"opening","internal-wire","part-a"}});
        internal_wire_mesh.edges.front().display_owner_id = "opening";
        auto other_occurrence = internal_wire_mesh.edges.front();
        other_occurrence.reference.instance_path = "part-b";
        internal_wire_mesh.edges.push_back(other_occurrence);
        zima::viewer::MeshView internal_wire_view(&parent);
        internal_wire_view.setGeometry(0,0,500,360);
        internal_wire_view.set_mesh(internal_wire_mesh);
        internal_wire_view.set_view_direction({0,0,1});
        internal_wire_view.show();
        internal_wire_view.set_container_inspection("opening","part-a");
        require(!internal_wire_view.confirmed_candidate() &&
                internal_wire_view.container_inspection_wire().size() == 1 &&
                internal_wire_view.container_inspection_wire().front().reference.instance_path == "part-a",
            "Dimension inspection latched picking or included another occurrence");
        for (const auto mode : {zima::viewer::DisplayMode::Wire,
                zima::viewer::DisplayMode::HiddenEdges,
                zima::viewer::DisplayMode::NoHiddenEdges,
                zima::viewer::DisplayMode::ShadedWithEdges,
                zima::viewer::DisplayMode::Shaded}) {
            internal_wire_view.set_display_mode(mode);
            application.processEvents();
            require(framebuffer_contains_color_near(internal_wire_view.grabFramebuffer(),
                internal_wire_view.size(),QPointF(250,180),QColor("#00D1FF")),
                "Solid occluded the inspected internal wire");
        }
        internal_wire_view.clear_selection();
        require(internal_wire_view.container_inspection_wire().empty(),
            "Clearing selection retained the inspection wire");
        internal_wire_view.confirm_container_component("opening","bore",{0},"part-a");
        application.processEvents();
        require(framebuffer_contains_color_near(internal_wire_view.grabFramebuffer(),
            internal_wire_view.size(),QPointF(250,180),QColor("#00D1FF")),
            "Tree component selection remained hidden inside the solid");
        internal_wire_view.hide();

        // Unbend keeps the authored feature as the selectable display owner,
        // but the wire itself belongs to the current derived sheet state.
        // A stale authored wire is deliberately present at another position:
        // inspection must use the visible unfolded geometry.
        zima::kernel::ViewerMesh unfolded_owner_mesh;
        zima::kernel::ViewerEdge unfolded_wire;
        unfolded_wire.points={{10,0,0},{20,0,0}};
        unfolded_wire.reference={"unbend-state","sheet-state:edge",{}};
        unfolded_wire.display_owner_id="sheet-profile";
        unfolded_owner_mesh.edges.push_back(unfolded_wire);
        zima::kernel::ViewerEdge formed_wire;
        formed_wire.points={{0,0,0},{0,10,0}};
        formed_wire.reference={"sheet-profile","formed-edge",{}};
        unfolded_owner_mesh.original_references.edges.push_back(formed_wire);
        zima::viewer::MeshView unfolded_owner_view(&parent);
        unfolded_owner_view.set_mesh(unfolded_owner_mesh);
        unfolded_owner_view.set_container_inspection("sheet-profile");
        require(unfolded_owner_view.container_inspection_wire().size()==1&&
            unfolded_owner_view.container_inspection_wire().front().reference.owner_id=="unbend-state"&&
            unfolded_owner_view.container_inspection_wire().front().points.front().x==10,
            "Unfolded sheet inspection used the authored formed wire instead of current geometry");

        verify_curve_presentation(application,parent);

        {
        // Camera redraws reuse display data; replacing inputs must invalidate it.
        zima::kernel::ViewerMesh cache_mesh;
        cache_mesh.vertices={{-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0}};
        cache_mesh.triangles={0,1,2,0,2,3};
        cache_mesh.triangle_references={{"body","surface","part"},{"body","surface","part"}};
        zima::viewer::MeshView cache_view(&parent);
        cache_view.setGeometry(0,0,500,360);
        cache_view.set_mesh(cache_mesh);
        cache_view.set_view_direction({0,0,1});
        cache_view.set_display_mode(zima::viewer::DisplayMode::Shaded);
        cache_view.show();
        const auto render_cache=[&]{application.processEvents();return cache_view.grabFramebuffer();};
        const auto center_color=[&]{const auto f=render_cache();return f.pixelColor(f.width()/2,f.height()/2);};
        const zima::kernel::SurfaceStyle red{"#FF0000",.5,0}, green{"#00FF00",.5,0}, blue{"#0000FF",.5,0};
        const auto owner_key=std::string("part")+'\x1f'+"body";
        const auto face_key=owner_key+'\x1f'+"surface";
        cache_view.set_body_surface_styles(red,{}, {},{});
        auto c=center_color();require(c.red()>c.green()+30,"Base material missing");
        cache_view.set_body_surface_styles(red,{{"part",green}}, {},{});
        c=center_color();require(c.green()>c.red()+30,"Instance material cache stale");
        cache_view.set_body_surface_styles(red,{{"part",green}}, {{owner_key,blue}},{});
        c=center_color();require(c.blue()>c.green()+30,"Owner material cache stale");
        cache_view.set_body_surface_styles(red,{{"part",green}}, {{owner_key,blue}},{{face_key,green}});
        c=center_color();require(c.green()>c.blue()+30,"Face material cache stale");
        cache_view.set_body_surface_colors(QColor("#FF0000"),{},{});
        c=center_color();require(c.red()>c.green()+30,"Colour setter retained old batches");
        const auto green_pixels=[&]{
            const auto f=render_cache();int count=0;
            for(int y=0;y<f.height();++y)for(int x=0;x<f.width();++x){
                const auto p=f.pixelColor(x,y);if(p.red()<50&&p.green()>170&&p.blue()>230)++count;
            }return count;
        };
        cache_view.set_constraint_reference_highlights({},{{"body","surface","part"}});
        require(green_pixels()>30,"Face boundary missing");
        auto camera=cache_view.camera_state();camera[5]+=12;cache_view.set_camera_state(camera);
        require(green_pixels()>30,"Camera change lost face boundary");
        cache_view.set_constraint_reference_highlights({},{});
        require(green_pixels()==0,"Cleared reference retained boundary");
        cache_view.set_constraint_reference_highlights({},{{"body","surface","part"}});
        require(green_pixels()>30,"Rearmed reference did not rebuild boundary");
        cache_view.set_body_surface_styles(red,{{"part",green}}, {},{});
        cache_mesh.triangle_references={{"other","other","other"},{"other","other","other"}};
        cache_view.set_mesh(cache_mesh,false);
        require(green_pixels()==0,"Replacement mesh retained old boundary");
        c=center_color();require(c.red()>c.green()+30,"Replacement mesh retained old material");
        cache_view.hide();
        }

        // The later coincident plane must not paint over the inspected frame.
        zima::kernel::ViewerMesh plane_inspection_mesh;
        plane_inspection_mesh.vertices = {{-2,-2,-1},{2,2,1}};
        plane_inspection_mesh.edges.push_back({{{-1,0,0},{1,0,0},{1,1,0},
            {-1,1,0},{-1,0,0}}, {"point-origin","origin:plane:xy","first"}});
        auto coincident_plane = plane_inspection_mesh.edges.front();
        coincident_plane.reference.instance_path = "second";
        plane_inspection_mesh.edges.push_back(coincident_plane);
        zima::viewer::MeshView plane_inspection_view(&parent);
        plane_inspection_view.setGeometry(0,0,500,360);
        plane_inspection_view.set_mesh(plane_inspection_mesh);
        plane_inspection_view.set_view_direction({0,0,1});
        plane_inspection_view.set_editing_origin_visible(true);
        plane_inspection_view.show();
        plane_inspection_view.set_constraint_reference_highlights({},
            {{"point-origin","origin:plane:xy","first"}});
        application.processEvents();
        require(framebuffer_contains_color_near(plane_inspection_view.grabFramebuffer(),
            plane_inspection_view.size(), QPointF(250,180), QColor("#00D1FF")),
            "Coincident plane erased the inspected local plane frame");
        plane_inspection_view.set_constraint_reference_highlights({}, {});
        application.processEvents();
        require(!framebuffer_contains_color_near(plane_inspection_view.grabFramebuffer(),
            plane_inspection_view.size(), QPointF(250,180), QColor("#00D1FF")),
            "Turning off inspection retained the local plane highlight");
        plane_inspection_view.confirm_origin("point-origin", "first");
        application.processEvents();
        require(framebuffer_contains_color_near(plane_inspection_view.grabFramebuffer(),
            plane_inspection_view.size(), QPointF(250,180), QColor("#00D1FF")),
            "Coincident plane erased the Tree-selected Origin frame");
        plane_inspection_view.set_candidate_filter([](const auto&) { return true; }, false);
        plane_inspection_view.confirm_origin("point-origin", "first");
        const auto confirmed_origin = plane_inspection_view.confirmed_candidate();
        QMouseEvent ordinary_move(QEvent::MouseMove, QPointF(20,20), QPointF(20,20),
            QPointF(20,20), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&plane_inspection_view, &ordinary_move);
        require(plane_inspection_view.confirmed_candidate() == confirmed_origin,
            "Ordinary ownership filter cleared a Tree selection on pointer movement");
        plane_inspection_view.confirm_container_component_wire("body", "body",
            plane_inspection_view.mesh().edges, {});
        const auto confirmed_body = plane_inspection_view.confirmed_candidate();
        QApplication::sendEvent(&plane_inspection_view, &ordinary_move);
        require(plane_inspection_view.confirmed_candidate() == confirmed_body,
            "Body selection disappeared on pointer movement");
        plane_inspection_view.set_candidate_filter([](const auto&) { return true; });
        plane_inspection_view.confirm_origin("point-origin", "first");
        QApplication::sendEvent(&plane_inspection_view, &ordinary_move);
        require(!plane_inspection_view.confirmed_candidate(),
            "Reference command stopped advancing to the next candidate");
        plane_inspection_view.hide();

        zima::kernel::ViewerMesh face_cycle_mesh;
        face_cycle_mesh.vertices = {
            {-1.0, -1.0, 1.0}, {1.0, -1.0, 1.0},
            {1.0, 1.0, 1.0}, {-1.0, 1.0, 1.0},
            {-1.0, -1.0, -1.0}, {1.0, -1.0, -1.0},
            {1.0, 1.0, -1.0}, {-1.0, 1.0, -1.0}};
        face_cycle_mesh.triangles = {
            0, 1, 2, 0, 2, 3,
            4, 5, 6, 4, 6, 7};
        face_cycle_mesh.triangle_references = {
            {"front-owner", "front-face", {}},
            {"front-owner", "front-face", {}},
            {"back-owner", "back-face", {}},
            {"back-owner", "back-face", {}}};
        face_cycle_mesh.original_references.vertices =
            face_cycle_mesh.vertices;
        face_cycle_mesh.original_references.triangles =
            face_cycle_mesh.triangles;
        face_cycle_mesh.original_references.triangle_references = {
            {"front-owner", "front-face", {}},
            {"front-owner", "front-face", {}},
            {"back-owner", "back-face", {}},
            {"back-owner", "back-face", {}}};
        zima::viewer::MeshView face_cycle_view(&parent);
        face_cycle_view.setGeometry(0, 0, 500, 360);
        face_cycle_view.set_mesh(std::move(face_cycle_mesh));
        face_cycle_view.set_selection_contract(
            {zima::viewer::CandidateKind::Face});
        face_cycle_view.set_candidate_filter([](const auto& candidate) {
            return candidate.geometry ==
                zima::viewer::CandidateGeometry::Display;
        });
        face_cycle_view.show();
        face_cycle_view.fit_all();
        application.processEvents();
        const QPointF face_pointer(250.0, 180.0);
        face_cycle_view.set_selection_filter(zima::viewer::SelectionFilter::Axes);
        face_cycle_view.set_selection_contract({zima::viewer::CandidateKind::Face});
        face_cycle_view.set_candidate_filter([](const auto&) { return true; });
        require(face_cycle_view.selection_candidates_at(face_pointer).empty(),
            "User Axes filter was bypassed by an active Face command");
        face_cycle_view.set_selection_filter(zima::viewer::SelectionFilter::All);
        face_cycle_view.set_selection_filter(zima::viewer::SelectionFilter::Planes);
        require(face_cycle_view.selection_candidates_at(face_pointer).empty(),
            "Plane user filter offered a solid face");
        face_cycle_view.set_selection_filter(zima::viewer::SelectionFilter::Faces);
        const auto face_candidates =
            face_cycle_view.selection_candidates_at(face_pointer);
        require(face_candidates.size() == 2,
                "Face command did not retain front and hidden back faces in "
                "one ordered candidate list");
        QMouseEvent face_hover(
            QEvent::MouseMove, face_pointer, face_pointer, face_pointer,
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&face_cycle_view, &face_hover);
        const auto first_face = face_cycle_view.hovered_candidate();
        QMouseEvent next_face(
            QEvent::MouseButtonPress, face_pointer, face_pointer, face_pointer,
            Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(&face_cycle_view, &next_face);
        const auto second_face = face_cycle_view.hovered_candidate();
        require(first_face && second_face &&
                    first_face->owner_id != second_face->owner_id &&
                    second_face->owner_id == face_candidates[1].owner_id,
                "RMB did not advance hover to the face behind the front face");
        QMouseEvent confirm_face(QEvent::MouseButtonPress,face_pointer,face_pointer,face_pointer,
            Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&face_cycle_view,&confirm_face);
        require(face_cycle_view.confirmed_candidate()==second_face,
            "LMB did not confirm the filtered RMB candidate");
        face_cycle_view.set_selection_filter(zima::viewer::SelectionFilter::Axes);
        require(!face_cycle_view.hovered_candidate()&&!face_cycle_view.confirmed_candidate(),
            "Changing the user filter retained stale hover or confirmation");
        QApplication::sendEvent(&face_cycle_view,&face_hover);
        QApplication::sendEvent(&face_cycle_view,&next_face);
        QApplication::sendEvent(&face_cycle_view,&confirm_face);
        require(!face_cycle_view.hovered_candidate()&&!face_cycle_view.confirmed_candidate(),
            "Hover, RMB or LMB bypassed the user filter");

        {
            // A Sketch-plane analytical generator is transient, but retains
            // the exact source identity consumed by reference confirmation.
            using namespace zima;
            face_cycle_view.set_camera_frame({0,0,10},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,5,45);
            face_cycle_view.set_active_sketch_owner("private-sketch",true);
            face_cycle_view.set_selection_contract({viewer::CandidateKind::Edge,viewer::CandidateKind::Face});
            face_cycle_view.set_selection_filter(viewer::SelectionFilter::Curves);
            const auto publication=face_cycle_view.base_mesh_revision();
            const auto prefix=face_cycle_view.mesh().original_references.edges.size();
            kernel::ViewerEdge generator;
            generator.points={{-1,0,1},{1,0,1}};
            generator.reference={"analytic-owner","face-curve:generator","nested/source"};
            face_cycle_view.set_sketch_reference_edges({generator});
            const auto offered=face_cycle_view.selection_candidates_at(face_pointer);
            const auto found=std::ranges::find(offered,generator.reference.semantic_key,&viewer::ViewerCandidate::semantic_key);
            require(found!=offered.end()&&found->geometry==viewer::CandidateGeometry::OriginalReference&&
                found->geometry_index==prefix&&found->instance_path=="nested/source",
                "Sketch analytical layer lost exact geometry or occurrence identity");
            require(face_cycle_view.candidate_edge(*found).has_value(),"Sketch analytical candidate cannot resolve its source edge");
            // Exercise the alternate local-face mode that rebuilds the base
            // reference index while the transient suffix is installed.
            face_cycle_view.set_original_face_selection(true);
            face_cycle_view.set_original_face_selection(false);
            face_cycle_view.set_sketch_reference_edges({});
            require(face_cycle_view.selection_candidates_at(face_pointer).empty()&&
                face_cycle_view.mesh().original_references.edges.size()==prefix&&
                face_cycle_view.base_mesh_revision()==publication,
                "Removing Sketch analytical references retained stale picks or republished material");
            face_cycle_view.set_active_sketch_owner({});
        }

        {
            zima::kernel::ViewerMesh imported;
            imported.vertices={{-2,-2,5},{2,-2,5},{0,2,5}, {-2,-2,2},{2,-2,2},{0,2,2}};
            imported.triangles={0,1,2,3,4,5};
            imported.triangle_references={{"","","front"},{"","","rear"}};
            zima::viewer::MeshView view(&parent);
            view.setGeometry(0,0,500,360);view.set_mesh(imported);
            auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;
            view.set_camera_state(camera);
            view.set_selection_contract({zima::viewer::CandidateKind::Occurrence});
            view.show();application.processEvents();
            const QPointF pointer(250,180);
            const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons){
                QMouseEvent event(type,pointer,pointer,pointer,button,buttons,Qt::NoModifier);
                QApplication::sendEvent(&view,&event);
            };
            send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            require(view.hovered_candidate()&&view.hovered_candidate()->instance_path=="front",
                "Assembly hover skipped front imported planar surface");
            send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            require(view.hovered_candidate()&&view.hovered_candidate()->instance_path=="rear",
                "RMB did not cycle imported occurrences");
            send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            require(view.hovered_candidate()&&view.hovered_candidate()->instance_path=="rear",
                "Stationary hover reset RMB choice");
            send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            require(view.confirmed_candidate()&&view.confirmed_candidate()->instance_path=="rear",
                "LMB did not confirm the cycled occurrence");
            int menus=0;
            view.set_context_menu_callback([&](const auto& c,const auto&){
                require(c.instance_path=="rear","Context menu targets a different occurrence");++menus;
            });
            send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            require(menus==1,"RMB did not request confirmed occurrence menu");
            view.hide();
        }

        {
            zima::kernel::ViewerMesh mesh;
            const std::string path="8:assembly4:part";
            mesh.vertices={{-1,-1,4.5},{1,-1,4.5},{0,1,4.5},{9,-1,7},{11,-1,7},{10,1,7},{-11,0,0}};
            mesh.triangles={0,1,2,3,4,5};
            mesh.triangle_references={{"hole","wall",path},{"extrusion","cap",path}};
            mesh.original_references.vertices={{-1,-1,4.5},{1,-1,4.5},{0,1,4.5},{-1,-1,7},{1,-1,7},{0,1,7}};
            mesh.original_references.triangles=mesh.triangles;
            mesh.original_references.triangle_references=mesh.triangle_references;
            for(const bool end:{false,true}) {
                zima::kernel::ViewerEdge ring;ring.display_owner_id="thread";
                ring.reference.semantic_key=end?"thread:wire:test:end":"thread:wire:test:start";
                ring.reference.instance_path=path;
                for(int i=0;i<=32;++i) {
                    const double angle=i*2*std::acos(-1.0)/32;
                    ring.points.push_back({std::cos(angle),end?1.0:-1.0,5+std::sin(angle)});
                }
                mesh.edges.push_back(std::move(ring));
            }
            zima::viewer::MeshView view(&parent);view.setGeometry(0,0,500,360);view.set_mesh(mesh);
            auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;view.set_camera_state(camera);
            view.set_selection_contract({zima::viewer::CandidateKind::Container});
            view.set_candidate_filter([&](const auto& c){return c.instance_path==path;});
            view.show();application.processEvents();
            const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons){
                const QPointF p(250,180);QMouseEvent event(type,p,p,p,button,buttons,Qt::NoModifier);
                QApplication::sendEvent(&view,&event);
            };
            send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            require(view.hovered_candidate()&&view.hovered_candidate()->owner_id=="thread",
                "Active Part hover chose the removed extrusion instead of the visible thread");
            send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            require(view.hovered_candidate()&&view.hovered_candidate()->owner_id=="hole",
                "RMB cannot reach the overlapping hole in the active Part");
            send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            int edits=0,menus=0;
            view.set_double_confirmation_callback([&](const auto& c){
                require(c.owner_id=="hole"&&c.instance_path==path,"Double-click edited another feature/occurrence");++edits;
            });
            view.set_context_menu_callback([&](const auto& c,const auto&){
                require(c.owner_id=="hole"&&c.instance_path==path,"Properties menu lost the selected hole");++menus;
            });
            send(QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            require(edits==1&&menus==1,"Selected hole did not dispatch its edit/context actions");
            view.hide();
        }

        zima::kernel::ViewerMesh tangent_route_mesh;
        tangent_route_mesh.edges = {
            {{{-10.0, 0.0, 0.0}, {0.0, 0.0, 0.0}},
             {"route-owner-a", "edge:left", {}}},
            {{{0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}},
             {"route-owner-b", "edge:right", {}}},
            {{{0.0, 0.0, 0.0}, {0.0, 10.0, 0.0}},
             {"route-owner-c", "edge:branch", {}}},
            // Same geometric point as the route joint, but a distinct stable
            // endpoint. Spatial coincidence must not create a T-junction.
            {{{0.0, 0.0, 0.0}, {-5.0, 0.0, 0.0}},
             {"route-owner-d", "edge:wrong-way", {}}},
            // Geometrically touches edge:right but owns a different ZIMA
            // endpoint, so proximity alone must not connect it.
            {{{10.0, 0.0, 0.0}, {20.0, 0.0, 0.0}},
             {"route-owner-e", "edge:near-only", {}}},
        };
        tangent_route_mesh.edges[0].edge_treatment_endpoint_references = {
            {"vertex-owner", "vertex:left", {}},
            {"vertex-owner", "vertex:joint", {}}};
        tangent_route_mesh.edges[1].edge_treatment_endpoint_references = {
            {"vertex-owner", "vertex:joint", {}},
            {"vertex-owner", "vertex:right", {}}};
        tangent_route_mesh.edges[2].edge_treatment_endpoint_references = {
            {"vertex-owner", "vertex:other-branch-joint", {}},
            {"vertex-owner", "vertex:branch", {}}};
        tangent_route_mesh.edges[3].edge_treatment_endpoint_references = {
            {"vertex-owner", "vertex:other-wrong-way-joint", {}},
            {"vertex-owner", "vertex:wrong-way", {}}};
        tangent_route_mesh.edges[4].edge_treatment_endpoint_references = {
            {"vertex-owner", "vertex:other-at-right", {}},
            {"vertex-owner", "vertex:near-only", {}}};
        for(auto& edge:tangent_route_mesh.edges) {
            zima::kernel::BSplineGeometry exact;exact.degree=1;
            exact.poles={edge.points.front(),edge.points.back()};
            exact.knots={0,0,1,1};exact.weights={1,1};
            exact.validate();edge.exact_spline=std::move(exact);
        }
        zima::viewer::MeshView tangent_route_view(&parent);
        tangent_route_view.setGeometry(0, 0, 500, 360);
        tangent_route_view.set_mesh(std::move(tangent_route_mesh));
        const zima::viewer::ViewerCandidate tangent_seed{
            zima::viewer::CandidateKind::Edge, 0.0, 0,
            "route-owner-a", "edge:left", {},
            zima::viewer::CandidateGeometry::Display};
        const auto tangent_route =
            tangent_route_view.tangent_edge_route(tangent_seed);
        require(tangent_route.size() == 2 &&
                    tangent_route.front().owner_id == "route-owner-a" &&
                    tangent_route.back().owner_id == "route-owner-b",
                "Fillet/Chamfer tangent route stopped at a container provenance "
                "boundary or followed a wrong-way/geometrically-near branch");
        const auto stable_display_edge = tangent_route_view.display_edge(
            {"route-owner-a", "edge:left", {}});
        require(stable_display_edge && stable_display_edge->points.size() == 2 &&
                    stable_display_edge->points.front().x == -10.0 &&
                    !tangent_route_view.display_edge(
                        {"missing-owner", "edge:missing", {}}),
                "Viewer could not resolve a calculated display edge by its "
                "stable ZIMA identity for an analytical preview");

        {
            zima::kernel::ViewerMesh ambiguous;
            ambiguous.edges={*stable_display_edge,*stable_display_edge};
            for(auto& point:ambiguous.edges[1].points)point.y+=4;
            for(auto& vertex:ambiguous.edges[1].edge_treatment_endpoint_references)vertex.semantic_key+=":other";
            zima::viewer::MeshView ambiguous_view(&parent);ambiguous_view.setGeometry(0,0,500,360);
            ambiguous_view.set_mesh(std::move(ambiguous));
            require(ambiguous_view.display_edges(
                    {"route-owner-a","edge:left",{}}).size()==2,
                "Fillet/Chamfer preview omitted a visible fragment sharing one stable edge identity");
            auto restored=tangent_seed;restored.geometry_index=std::numeric_limits<std::size_t>::max();
            require(ambiguous_view.tangent_edge_route(restored).empty(),
                "Programmatic route restoration guessed the first ambiguous mesh edge");
            restored.geometry_index=0;
            require(ambiguous_view.tangent_edge_route(restored).size()==1,
                "Tangent route lost the exact offered geometry index");
        }

        zima::viewer::MeshView pending_point_view(&parent);
        pending_point_view.setGeometry(0,0,500,360);
        zima::kernel::ViewerMesh pending_mesh;
        pending_mesh.vertices={{-10,-10,0},{10,10,0}};
        pending_point_view.set_mesh(pending_mesh);
        pending_point_view.set_view_direction({0,0,1});
        pending_point_view.set_active_sketch_owner("pending-sketch");
        pending_point_view.set_selection_contract({zima::viewer::CandidateKind::SketchPoint});
        pending_point_view.set_command_snap_points({{{0,0,0},
            {"pending-sketch","point:pending-spline-start",{}}}});
        pending_point_view.show();
        application.processEvents();
        const auto pending_candidates=pending_point_view.selection_candidates_at(QPointF(250,180));
        require(!pending_candidates.empty() &&
                pending_candidates.front().semantic_key=="point:pending-spline-start" &&
                pending_point_view.candidate_point(pending_candidates.front()).has_value(),
            "Pending spline start is missing from the shared candidate stream");
        pending_point_view.set_command_snap_points({});
        require(pending_point_view.selection_candidates_at(QPointF(250,180)).empty(),
            "Finished spline retained a transient selectable start point");
        pending_point_view.hide();
        {
            zima::viewer::MeshView origin_filter_view(&parent);
            origin_filter_view.setGeometry(0,0,500,360);
            zima::kernel::ViewerMesh mesh;mesh.vertices={{-10,-10,0},{10,10,0}};
            mesh.points.push_back({{0,0,0},{"component:origin","origin:point","nested/part"}});
            mesh.points.push_back({{0,0,0},{"assembly:origin","origin:point",{}}});
            origin_filter_view.set_mesh(mesh);origin_filter_view.set_view_direction({0,0,1});
            origin_filter_view.set_component_origin_handle(zima::viewer::EdgeKey{
                "component:origin","origin:point","nested/part"});
            origin_filter_view.set_selection_contract({});origin_filter_view.show();application.processEvents();
            origin_filter_view.set_selection_filter(zima::viewer::SelectionFilter::Origins);
            const auto hits=origin_filter_view.selection_candidates_at({250,180});
            require(hits.size()==1&&hits.front().instance_path=="nested/part",
                "Origin filter lost the exact component-origin handle");
            origin_filter_view.set_selection_filter(zima::viewer::SelectionFilter::Axes);
            require(origin_filter_view.selection_candidates_at({250,180}).empty(),
                "Injected component-origin handle bypassed the user Axes filter");
            origin_filter_view.set_selection_filter(zima::viewer::SelectionFilter::Origins);
            origin_filter_view.set_selection_contract({zima::viewer::CandidateKind::Vertex});
            origin_filter_view.set_editing_origin_visible(true);
            require(origin_filter_view.selection_candidates_at({250,180}).size()==2,
                "Placement fixture does not offer both Assembly and component origins");
            const auto purple_pixels=[&] {
                const auto image=origin_filter_view.grabFramebuffer();int count=0;
                for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x) {
                    const auto c=image.pixelColor(x,y);
                    if(c.red()>170&&c.blue()>210&&c.green()<140)++count;
                }
                return count;
            };
            require(purple_pixels()>0,"Visible component origin has no purple handle");
            origin_filter_view.set_reference_visibility(zima::viewer::ReferenceVisibility::Origins,false);
            // The component grip remains a command control when datum
            // origins are hidden. The Assembly datum must leave the cycle.
            const auto controls=origin_filter_view.selection_candidates_at({250,180});
            require(controls.size()==1&&controls.front().instance_path=="nested/part"&&
                    controls.front().owner_id=="component:origin"&&controls.front().semantic_key=="origin:point"&&
                    purple_pixels()>0,"Hidden origins must leave only the selected component manipulation point");
            origin_filter_view.set_reference_visibility(zima::viewer::ReferenceVisibility::Origins,true);
            require(origin_filter_view.selection_candidates_at({250,180}).size()==2&&purple_pixels()>0,
                "Origins switch did not restore the Assembly and component origins");
        }

        zima::kernel::ViewerMesh zero_dimension_mesh;
        zero_dimension_mesh.axes.push_back({
            {0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 20.0,
            {"sketch", "sketch_axis:y", {}}});
        zero_dimension_mesh.points.push_back({
            {0.0, 0.0, 0.0}, {"sketch", "point:dimension-owner", {}}});
        zero_dimension_mesh.constraint_markers.push_back({
            {0.0, 0.0, 0.0}, "C", {"sketch", "constraint:on-axis", {}},
            {"point:dimension-owner", "sketch_axis:y"}});
        zero_dimension_mesh.dimensions.push_back({
            {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0},
            {15.0, 0.0, 0.0}, {15.0, 0.0, 0.0}, 0.0,
            {"sketch", "dimension:zero-y", {}}, "Y "});
        zero_dimension_mesh.dimensions.back().measurement_direction=zima::kernel::Vec3{0,1,0};
        zero_dimension_mesh.dimensions.back().participant_semantic_keys =
            {"point:dimension-owner", "sketch_axis:y"};
        zima::viewer::MeshView zero_dimension_view(&parent);
        zero_dimension_view.set_dimension_decimal_places(5);
        require(zero_dimension_view.dimension_decimal_places() == 5,
                "MeshView did not retain the document dimension precision");
        zero_dimension_view.set_dimension_decimal_places(99);
        require(zero_dimension_view.dimension_decimal_places() == 12,
                "MeshView did not clamp unsafe dimension precision");
        zero_dimension_view.set_dimension_decimal_places(2);
        zero_dimension_view.setGeometry(0, 0, 500, 360);
        zero_dimension_view.set_mesh(std::move(zero_dimension_mesh));
        zero_dimension_view.show();
        application.processEvents();
        zero_dimension_view.confirm_reference("sketch","constraint:on-axis",{},zima::viewer::CandidateKind::SketchConstraint);
        application.processEvents();
        const auto participant_frame=zero_dimension_view.grabFramebuffer();
        std::size_t green_pixels=0;
        for (int y=0;y<participant_frame.height();++y)
            for (int x=0;x<participant_frame.width();++x) {
                const auto pixel=participant_frame.pixelColor(x,y);
                if (pixel.red()<50 && pixel.green()>170 && pixel.blue()>230) ++green_pixels;
            }
        require(green_pixels>300,"Selected constraint highlighted its glyph but not its participating axis");
        zero_dimension_view.confirm_reference("sketch", "dimension:zero-y", {},
            zima::viewer::CandidateKind::Dimension);
        application.processEvents();
        const auto dimension_participants=zero_dimension_view.grabFramebuffer();
        std::size_t dimension_green_pixels=0;
        for (int y=0;y<dimension_participants.height();++y)
            for (int x=0;x<dimension_participants.width();++x) {
                const auto pixel=dimension_participants.pixelColor(x,y);
                if (pixel.red()<50 && pixel.green()>170 && pixel.blue()>230)
                    ++dimension_green_pixels;
            }
        require(dimension_green_pixels>300,
            "Selected dimension did not highlight its participating axis and point");
        const auto zero_dimension_candidate =
            zero_dimension_view.confirmed_candidate();
        const auto zero_dimension_label = zero_dimension_candidate
            ? zero_dimension_view.candidate_dimension_label_position(
                  *zero_dimension_candidate)
            : std::nullopt;
        require(zero_dimension_label.has_value(),
                "Zero-valued point dimension lost its numeric label position");
        // Keep a Dimension confirmed while beginning the next gesture. This
        // reproduces dragging its owning point after selecting the Dimension
        // (including a Dimension reached through RMB candidate cycling).
        zero_dimension_view.confirm_reference("sketch", "dimension:zero-y", {},
            zima::viewer::CandidateKind::Dimension);
        zero_dimension_view.set_selection_contract(
            {zima::viewer::CandidateKind::Dimension});
        QMouseEvent zero_dimension_select(
            QEvent::MouseButtonPress, QPointF(*zero_dimension_label),
            QPointF(*zero_dimension_label), QPointF(*zero_dimension_label),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&zero_dimension_view, &zero_dimension_select);
        application.processEvents();
        const auto selected_zero_dimension =
            zero_dimension_view.confirmed_candidate();
        require(selected_zero_dimension.has_value() &&
                    selected_zero_dimension->kind ==
                        zima::viewer::CandidateKind::Dimension &&
                    selected_zero_dimension->semantic_key == "dimension:zero-y",
                "LMB on a dimension annotation did not confirm the exact dimension");
        int dimension_context_requests{};
        zero_dimension_view.set_context_menu_callback(
            [&](const auto& candidate, const QPoint&) {
                if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
                    candidate.semantic_key == "dimension:zero-y") {
                    ++dimension_context_requests;
                }
            });
        QMouseEvent zero_dimension_context(
            QEvent::MouseButtonPress, QPointF(*zero_dimension_label),
            QPointF(*zero_dimension_label), QPointF(*zero_dimension_label),
            Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(&zero_dimension_view, &zero_dimension_context);
        application.processEvents();
        require(dimension_context_requests == 1,
                "RMB on a confirmed dimension did not request its context menu");
        int zero_dimension_edits{};
        zero_dimension_view.set_double_confirmation_callback(
            [&](const auto& candidate) {
                if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
                    candidate.semantic_key == "dimension:zero-y") {
                    ++zero_dimension_edits;
                }
            });
        QMouseEvent zero_dimension_double_click(
            QEvent::MouseButtonDblClick, QPointF(*zero_dimension_label),
            QPointF(*zero_dimension_label), QPointF(*zero_dimension_label),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(
            &zero_dimension_view, &zero_dimension_double_click);
        application.processEvents();
        require(zero_dimension_edits == 1,
                "Zero-valued point dimension label could not be double-click edited");

        zima::kernel::ViewerMesh overlapping_dimension_mesh;
        overlapping_dimension_mesh.dimensions.push_back({
            {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0},
            {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}, 10.0,
            {"front-owner", "parameter:length", {}}, ""});
        overlapping_dimension_mesh.dimensions.push_back({
            {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0},
            {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}, 20.0,
            {"back-owner", "parameter:length", {}}, ""});
        zima::viewer::MeshView overlapping_dimension_view(&parent);
        overlapping_dimension_view.setGeometry(0, 0, 500, 360);
        overlapping_dimension_view.set_mesh(
            std::move(overlapping_dimension_mesh));
        overlapping_dimension_view.show();
        application.processEvents();
        overlapping_dimension_view.confirm_reference(
            "back-owner", "parameter:length", {},
            zima::viewer::CandidateKind::Dimension);
        const auto back_dimension =
            overlapping_dimension_view.confirmed_candidate();
        const auto back_label = back_dimension
            ? overlapping_dimension_view.candidate_dimension_label_position(
                  *back_dimension)
            : std::nullopt;
        require(back_label.has_value(),
                "Overlapping dimension test has no label position");
        std::string double_clicked_owner;
        overlapping_dimension_view.set_double_confirmation_callback(
            [&](const auto& candidate) {
                double_clicked_owner = candidate.owner_id;
            });
        QMouseEvent overlapping_double_click(
            QEvent::MouseButtonDblClick, QPointF(*back_label),
            QPointF(*back_label), QPointF(*back_label),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(
            &overlapping_dimension_view, &overlapping_double_click);
        application.processEvents();
        require(double_clicked_owner == "back-owner",
                "View double click opened the first overlapping object instead "
                "of the exact confirmed candidate");

        // A double-click with normal pointer jitter must not start a modeling
        // drag (whose end callback may rebuild/reframe the Assembly scene).
        int dimension_begins=0, dimension_updates=0, dimension_ends=0;
        overlapping_dimension_view.set_candidate_drag_callbacks(
            [&](const auto&,const auto&,const auto&){++dimension_begins;return true;},
            [&](const auto&,const auto&){++dimension_updates;},
            [&]{++dimension_ends;});
        const auto dimension_mouse=[&](QEvent::Type type,QPointF at,Qt::MouseButton button,Qt::MouseButtons buttons){
            QMouseEvent event(type,at,at,at,button,buttons,Qt::NoModifier);
            QApplication::sendEvent(&overlapping_dimension_view,&event);
        };
        overlapping_dimension_view.set_selection_contract({zima::viewer::CandidateKind::Dimension});
        QPointF dimension_press(*back_label);
        bool dimension_hit=false;
        for(int y=0;y<overlapping_dimension_view.height()&&!dimension_hit;++y)
            for(int x=0;x<overlapping_dimension_view.width()&&!dimension_hit;++x)
                if(!overlapping_dimension_view.selection_candidates_at({double(x),double(y)}).empty()) {
                    dimension_press={double(x),double(y)};dimension_hit=true;
                }
        require(dimension_hit,"Dimension gesture test has no pickable annotation");
        dimension_mouse(QEvent::MouseButtonPress,dimension_press,Qt::LeftButton,Qt::LeftButton);
        dimension_mouse(QEvent::MouseMove,dimension_press+QPointF(1,1),Qt::NoButton,Qt::LeftButton);
        dimension_mouse(QEvent::MouseButtonRelease,dimension_press+QPointF(1,1),Qt::LeftButton,Qt::NoButton);
        dimension_mouse(QEvent::MouseButtonDblClick,dimension_press,Qt::LeftButton,Qt::LeftButton);
        dimension_mouse(QEvent::MouseMove,dimension_press+QPointF(30,0),Qt::NoButton,Qt::LeftButton);
        dimension_mouse(QEvent::MouseButtonRelease,dimension_press,Qt::LeftButton,Qt::NoButton);
        require(dimension_begins==0 && dimension_updates==0 && dimension_ends==0,
                "Dimension double-click/jitter started a modeling drag");
        dimension_mouse(QEvent::MouseButtonPress,dimension_press,Qt::LeftButton,Qt::LeftButton);
        dimension_mouse(QEvent::MouseMove,dimension_press+QPointF(QApplication::startDragDistance()+2,0),Qt::NoButton,Qt::LeftButton);
        dimension_mouse(QEvent::MouseButtonRelease,dimension_press,Qt::LeftButton,Qt::NoButton);
        require(dimension_begins==1 && dimension_updates==1 && dimension_ends==1,
                "Intentional dimension drag did not run exactly one gesture");
        zero_dimension_view.clear_selection();
        zero_dimension_view.set_selection_contract({
            zima::viewer::CandidateKind::SketchPoint,
            zima::viewer::CandidateKind::Dimension,
            zima::viewer::CandidateKind::SketchConstraint,
            zima::viewer::CandidateKind::SketchAxis});
        std::optional<QPointF> owning_point_position;
        for (int y = 0; y < zero_dimension_view.height() && !owning_point_position;
             ++y) {
            for (int x = 0; x < zero_dimension_view.width(); ++x) {
                const auto candidates = zero_dimension_view.selection_candidates_at(
                    QPointF(x, y));
                const bool point = std::ranges::any_of(candidates,
                    [](const auto& candidate) {
                        return candidate.kind ==
                                zima::viewer::CandidateKind::SketchPoint &&
                            candidate.semantic_key == "point:dimension-owner";
                    });
                if (point) {
                    require(std::ranges::none_of(candidates,
                                [](const auto& candidate) {
                                    return candidate.kind ==
                                            zima::viewer::CandidateKind::Dimension &&
                                        candidate.semantic_key ==
                                            "dimension:zero-y";
                                }),
                        "Dimension witness was offered outside its text label");
                    owning_point_position = QPointF(x, y);
                    break;
                }
            }
        }
        require(owning_point_position.has_value(),
                "Owning Sketch point was not pickable in the test view");
        std::optional<zima::viewer::ViewerCandidate> overlap_drag;
        zero_dimension_view.set_candidate_drag_callbacks(
            [&](const auto& candidate, const auto&, const auto&) {
                overlap_drag = candidate;
                return true;
            }, [](const auto&, const auto&) {}, [] {});
        QMouseEvent overlap_press(QEvent::MouseButtonPress,
            *owning_point_position, *owning_point_position,
            *owning_point_position, Qt::LeftButton, Qt::LeftButton,
            Qt::NoModifier);
        QApplication::sendEvent(&zero_dimension_view, &overlap_press);
        require(overlap_drag && overlap_drag->kind ==
                    zima::viewer::CandidateKind::SketchPoint,
                "Overlapping Dimension stole the owning Sketch point drag");
        QMouseEvent overlap_release(QEvent::MouseButtonRelease,
            *owning_point_position, *owning_point_position,
            *owning_point_position, Qt::LeftButton, Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(&zero_dimension_view, &overlap_release);

        auto cylinder_initial =
            zima::document::PartDocument::create_twisted_sheet_container();
        int cylinder_commits = 0;
        zima::document::HistoryContainer committed_cylinder;
        auto* cylinder_dialog = new zima::app::PrimitivePropertiesDialog(
            cylinder_initial, false, false,
            [&](zima::document::HistoryContainer value) {
                ++cylinder_commits;
                committed_cylinder = std::move(value);
            }, &parent);
        cylinder_dialog->show();
        application.processEvents();
        auto* radius = cylinder_dialog->findChild<QDoubleSpinBox*>("twistedSheetWidth");
        auto* height = cylinder_dialog->findChild<QDoubleSpinBox*>("twistedSheetLength");
        require(radius != nullptr && height != nullptr,
                "Cylinder dialog does not expose its parameters");
        require(cylinder_dialog->findChild<QTableWidget*>(
                    "primitiveReferenceTable") != nullptr &&
                    cylinder_dialog->findChild<QTableWidget*>(
                        "primitiveOrientationTable") != nullptr,
                "Cylinder Properties did not receive the universal placement tables");
        auto* origin_mode = cylinder_dialog->findChild<QPushButton*>(
            "containerOriginSelectionButton");
        std::vector<bool> origin_mode_changes;
        cylinder_dialog->set_origin_selection_mode_callback(
            [&](bool active) { origin_mode_changes.push_back(active); });
        require(origin_mode != nullptr && origin_mode->isCheckable(),
                "Container Properties does not expose the shared POČÁTEK mode");
        origin_mode->click();
        origin_mode->click();
        require(origin_mode_changes == std::vector<bool>({true, false}) &&
                    !origin_mode->isChecked(),
                "POČÁTEK button did not toggle one shared selection mode");
        require(cylinder_dialog->set_reference(
                    0, {{}, "part-origin", "origin:point"}, "Počátek dílu"),
                "Cylinder Properties rejected its placement reference");
        radius->setValue(17.0);
        height->setValue(63.0);
        cylinder_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(cylinder_commits == 1 &&
                    committed_cylinder.feature_kind ==
                        zima::document::FeatureKind::TwistedSheet &&
                    committed_cylinder.twisted_sheet.width == 17.0 &&
                    committed_cylinder.twisted_sheet.length == 63.0 &&
                    committed_cylinder.placement.references.size() == 1 &&
                    committed_cylinder.placement.references[0].owner_id ==
                        "part-origin",
                "Cylinder Properties did not commit exact parameters or its "
                "universal placement reference");

        require(zima::app::uses_container_placement(
                    zima::document::FeatureKind::TwistedSheet),
                "Twisted Sheet is not enrolled in the shared container placement contract");
        auto twisted_initial =
            zima::document::PartDocument::create_twisted_sheet_container();
        int twisted_commits = 0;
        int twisted_preview_updates = 0;
        zima::document::HistoryContainer committed_twisted;
        auto* twisted_dialog = new zima::app::PrimitivePropertiesDialog(
            twisted_initial, false, false,
            [&](zima::document::HistoryContainer value) {
                ++twisted_commits;
                committed_twisted = std::move(value);
            }, &parent);
        twisted_dialog->set_preview_callback(
            [&](const auto&) { ++twisted_preview_updates; });
        twisted_dialog->show();
        application.processEvents();
        auto* twisted_references = twisted_dialog->findChild<QTableWidget*>(
            "primitiveReferenceTable");
        auto* twisted_orientation = twisted_dialog->findChild<QTableWidget*>(
            "primitiveOrientationTable");
        auto* twisted_origin = twisted_dialog->findChild<QPushButton*>(
            "containerOriginSelectionButton");
        require(twisted_references != nullptr && twisted_orientation != nullptr &&
                    twisted_origin != nullptr && twisted_origin->isCheckable(),
                "Twisted Sheet lacks the complete shared container placement UI");
        const char* twisted_origin_planes[] = {
            "origin:plane:yz", "origin:plane:xz", "origin:plane:xy"};
        for (std::size_t index = 0; index < 3; ++index) {
            require(twisted_dialog->set_reference(index,
                        {{}, "part-origin", twisted_origin_planes[index], 0.0, true},
                        QStringLiteral("Počátek dílu")),
                    "Twisted Sheet rejected a whole-Origin placement reference");
        }
        require(twisted_dialog->first_empty_position_index() == 3 &&
                    twisted_preview_updates >= 3,
                "Twisted Sheet did not update its wire preview from whole-Origin placement");
        twisted_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        const auto twisted_position_references=std::ranges::count_if(
            committed_twisted.placement.references,
            [](const auto& reference){return !reference.orientation_only;});
        require(twisted_commits == 1 && twisted_position_references == 3,
                "Twisted Sheet did not persist its whole-Origin placement");

        bool twisted_edit_committed = false;
        auto* twisted_edit = new zima::app::PrimitivePropertiesDialog(
            committed_twisted, true, false,
            [&](zima::document::HistoryContainer) {
                twisted_edit_committed = true;
            }, &parent);
        twisted_edit->show();
        application.processEvents();
        require(twisted_edit->first_empty_position_index() == 3 &&
                    twisted_edit->findChild<QTableWidget*>(
                        "primitiveOrientationTable") != nullptr,
                "Editing Twisted Sheet lost its persisted placement contract");
        twisted_edit->buttons()->button(QDialogButtonBox::Cancel)->click();
        application.processEvents();
        require(!twisted_edit_committed,
                "Cancel committed edited Twisted Sheet placement");

        auto hole_initial =
            zima::document::PartDocument::create_hole_container();
        int hole_commits = 0;
        zima::document::HistoryContainer committed_hole;
        auto* hole_dialog = new zima::app::PrimitivePropertiesDialog(
            hole_initial, false, true,
            [&](zima::document::HistoryContainer value) {
                ++hole_commits;
                committed_hole = std::move(value);
            }, &parent);
        hole_dialog->show();
        application.processEvents();
        auto* hole_type = hole_dialog->findChild<QComboBox*>("holeType");
        auto* bore_length =
            hole_dialog->findChild<QDoubleSpinBox*>("holeBoreLength");
        auto* thread_length =
            hole_dialog->findChild<QDoubleSpinBox*>("holeThreadLength");
        auto* thread_end =
            hole_dialog->findChild<QComboBox*>("holeThreadEnd");
        require(hole_type != nullptr && bore_length != nullptr &&
                    thread_length != nullptr && thread_end != nullptr,
                "Hole dialog does not expose independent bore/thread controls");
        hole_type->setCurrentIndex(hole_type->findData("metric"));
        bore_length->setValue(35.0);
        thread_length->setValue(12.0);
        hole_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(hole_commits == 1 &&
                    committed_hole.feature_kind ==
                        zima::document::FeatureKind::Hole &&
                    committed_hole.combine_mode ==
                        zima::document::CombineMode::Subtract &&
                    committed_hole.hole.thread_enabled &&
                    committed_hole.hole.bore_length == 35.0 &&
                    committed_hole.hole.thread_length == 12.0,
                "Hole Properties did not preserve independent bore/thread lengths");
        const auto cosmetic_thread =
            zima::document::PartDocument{}.hole_thread_edges(committed_hole);
        require(cosmetic_thread.size() == 4 &&
                    std::all_of(cosmetic_thread.begin(), cosmetic_thread.end(),
                        [](const auto& edge) {
                            return !edge.reference.valid() &&
                                edge.reference.semantic_key.starts_with(
                                    "hole:cosmetic-thread:");
                        }),
                "Hole thread must be exactly two circles and two "
                "non-referenceable boundary lines");

        for (double degrees : {60.0,90.0,118.0,120.0}) {
            const auto angle=zima::app::opening_cone_angle_dimension(
                "opening","drill_point_angle",degrees,20.0,5.0);
            require(angle && angle->kind==zima::kernel::ViewerDimensionKind::Angular &&
                        std::abs(std::abs(angle->sweep_degrees)-degrees)<1e-6,
                "Opening did not reuse the total symmetric Sketch angle");
            const double dx1=angle->line_first.x-angle->witness_first.x;
            const double dy1=angle->line_first.y-angle->witness_first.y;
            const double dx2=angle->line_second.x-angle->witness_first.x;
            const double dy2=angle->line_second.y-angle->witness_first.y;
            const double measured=std::acos(std::clamp(
                (dx1*dx2+dy1*dy2)/(std::hypot(dx1,dy1)*std::hypot(dx2,dy2)),
                -1.0,1.0))*180.0/std::acos(-1.0);
            require(std::abs(measured-degrees)<1e-6 &&
                        dy1<0.0 && dy2<0.0 && dx1*dx2<0.0,
                "Cone angle points to the wrong sector or does not span both flanks");
        }
        auto thread_initial =
            zima::document::PartDocument::create_thread_container();
        int thread_commits = 0;
        zima::document::HistoryContainer committed_thread;
        auto* thread_dialog = new zima::app::PrimitivePropertiesDialog(
            thread_initial, false, false,
            [&](zima::document::HistoryContainer value) {
                ++thread_commits;
                committed_thread = std::move(value);
            }, &parent);
        thread_dialog->show();
        application.processEvents();
        auto* thread_standard =
            thread_dialog->findChild<QComboBox*>("threadStandard");
        auto* thread_size =
            thread_dialog->findChild<QComboBox*>("threadSize");
        auto* thread_side =
            thread_dialog->findChild<QComboBox*>("threadSide");
        auto* thread_diameter =
            thread_dialog->findChild<QDoubleSpinBox*>("threadNominalDiameter");
        auto* thread_profile =
            thread_dialog->findChild<QDoubleSpinBox*>("threadProfileDiameter");
        auto* thread_custom = thread_dialog->findChild<QCheckBox*>(
            "threadCustomProfileDiameter");
        auto* thread_label =
            thread_dialog->findChild<QLineEdit*>("threadDimensionLabel");
        auto* thread_extent =
            thread_dialog->findChild<QComboBox*>("threadExtentMode");
        auto* thread_forward_length =
            thread_dialog->findChild<QDoubleSpinBox*>("threadLengthForward");
        auto* thread_reverse_length =
            thread_dialog->findChild<QDoubleSpinBox*>("threadLengthReverse");
        auto* thread_runout = thread_dialog->findChild<QDoubleSpinBox*>(
            "threadRunoutPitchFactor");
        require(thread_standard != nullptr && thread_size != nullptr &&
                    thread_side == nullptr && thread_diameter != nullptr &&
                    thread_profile != nullptr && thread_custom != nullptr &&
                    thread_label == nullptr && thread_extent == nullptr &&
                    thread_forward_length != nullptr &&
                    thread_reverse_length == nullptr && thread_runout != nullptr,
                "Thread dialog does not expose standard, size, side, profile "
                "diameter, extent and runout, or retained custom dimension text");
        require(thread_dialog->findChild<QPushButton*>(
                    "primitiveAddOperation") == nullptr &&
                    thread_dialog->findChild<QPushButton*>(
                    "primitiveSubtractOperation") == nullptr,
                "Thread dialog incorrectly exposes Boolean operation buttons");
        const int metric_m10=thread_size->findData("M10");
        require(thread_size->count() >= 390 && metric_m10 >= 0 &&
                    std::abs(thread_size->itemData(
                        metric_m10,Qt::UserRole+3).toDouble()-8.376) < 1.0e-6,
                "Thread dialog did not load the complete embedded metric ISO "
                "catalog or its tabulated M10 root diameter");
        int switching_previews = 0;
        thread_dialog->set_preview_callback([&](const auto& value) {
            ++switching_previews;
            if (!value.thread.enabled) return;
            require(value.thread.nominal_diameter > value.thread.profile_diameter &&
                        value.thread.profile_diameter > 0.01 && value.thread.pitch > 0.0 &&
                        value.thread.bore_length + 1e-6 >= value.thread.length_forward +
                            value.thread.runout_pitch_factor * value.thread.pitch,
                "Catalog switching published an incomplete or too-deep thread preview");
            zima::document::PartDocument probe;
            probe.history.push_back(value);
            require(!probe.kernel_operations().empty(),
                "Round-trip opening cannot be submitted for calculation");
        });
        auto* roundtrip_depth=thread_dialog->findChild<QDoubleSpinBox*>("threadBoreLength");
        require(roundtrip_depth && std::abs(roundtrip_depth->value()-20.0)<1e-6,
            "New opening depth must default to 20 mm");
        for (int repeat=0; repeat<3; ++repeat) {
            thread_standard->setCurrentIndex(thread_standard->findData("plain"));
            roundtrip_depth->setValue(10.0);
            thread_standard->setCurrentIndex(thread_standard->findData("metric"));
            require(thread_size->currentData()=="M10" &&
                        std::abs(thread_diameter->value()-10.0)<1e-6 &&
                        roundtrip_depth->value()>=18.0,
                "Metric/plain round trip lost M10 or did not accommodate its runout");
        }
        require(switching_previews>0, "Round-trip preview was never published");
        thread_standard->setCurrentIndex(thread_standard->findData("plain"));
        application.processEvents();
        require(thread_diameter->isVisible() && !thread_size->isVisible() &&
                    !thread_forward_length->isVisible(),
                "Plain opening did not exchange the thread catalog for a numerical diameter");
        thread_diameter->setValue(10.0);
        thread_standard->setCurrentIndex(thread_standard->findData("pipe"));
        const int pipe_g_half=thread_size->findData("G 1/2");
        require(thread_size->count() == 24 && pipe_g_half >= 0 &&
                    std::abs(thread_size->itemData(
                        pipe_g_half,Qt::UserRole+1).toDouble()-20.955) < 1.0e-6 &&
                    std::abs(thread_size->itemData(
                        pipe_g_half,Qt::UserRole+3).toDouble()-18.631) < 1.0e-6,
                "Thread dialog did not load the embedded cylindrical G catalog");
        thread_standard->setCurrentIndex(thread_standard->findData("metric"));
        thread_size->setCurrentIndex(thread_size->findData("M12"));
        thread_standard->setCurrentIndex(thread_standard->findData("plain"));
        thread_standard->setCurrentIndex(thread_standard->findData("metric"));
        require(thread_size->currentData()=="M12",
            "Plain opening round trip reset a user-selected thread designation");
        thread_dialog->set_preview_callback({});
        auto* opening_bore_length=thread_dialog->findChild<QDoubleSpinBox*>("threadBoreLength");
        auto* chamfer=thread_dialog->findChild<QCheckBox*>("threadChamferEnabled");
        auto* chamfer_depth=thread_dialog->findChild<QDoubleSpinBox*>("threadChamferDepth");
        auto* chamfer_angle=thread_dialog->findChild<QDoubleSpinBox*>("threadChamferAngle");
        auto* tip=thread_dialog->findChild<QCheckBox*>("threadDrillPoint");
        require(opening_bore_length && chamfer && chamfer_depth && chamfer_angle && tip,
            "Opening dialog is missing bore, chamfer or drill point controls");
        require(chamfer->isChecked() && tip->isChecked(),
            "New opening dialog did not enable chamfer and drill point by default");
        opening_bore_length->setValue(30.0);
        chamfer->setChecked(true);
        chamfer_depth->setValue(2.0);
        chamfer_angle->setValue(90.0);
        tip->setChecked(true);
        thread_custom->setChecked(true);
        thread_profile->setValue(11.8);

        thread_forward_length->setValue(18.0);

        thread_runout->setValue(2.5);
        // View edits must remain in this pending dialog and target independent
        // dimensions on every invocation, including after rebuilding a preview.
        int inline_previews=0;
        zima::document::HistoryContainer latest_thread_preview;
        thread_dialog->set_preview_callback([&](const auto& value) { ++inline_previews; latest_thread_preview=value; });
        for (int repeat=0; repeat<3; ++repeat) {
            require(thread_dialog->set_inline_parameter_value("thread_length", 19.0+repeat),
                "Thread length could not be edited repeatedly from View");
            application.processEvents();
            require(thread_forward_length->value()==19.0+repeat &&
                        opening_bore_length->value()==30.0+repeat,
                "Thread length edited the bore depth");
            require(thread_dialog->set_inline_parameter_value("bore_length", 31.0+repeat),
                "Bore depth could not be edited repeatedly from View");
            application.processEvents();
            require(thread_forward_length->value()==19.0+repeat &&
                        opening_bore_length->value()==31.0+repeat && thread_commits==0,
                "View edit changed the thread length or committed before OK");
        }
        auto* thread_length_end=thread_dialog->findChild<QComboBox*>("threadLengthEnd");
        auto* thread_length_target=thread_dialog->findChild<QLineEdit*>("threadLengthEndTarget");
        require(thread_length_end && thread_length_target,"Thread Up To controls are missing");
        const double unchanged_bore=opening_bore_length->value();
        thread_length_end->setCurrentIndex(thread_length_end->findData("up_to"));
        application.processEvents();
        require(thread_length_target->isVisible() && !thread_forward_length->isVisible() &&
                !thread_runout->isVisible() &&
                !thread_dialog->set_inline_parameter_value("thread_length",10.0) &&
                opening_bore_length->value()==unchanged_bore,
            "Thread Up To retained a driving length/runout or changed bore depth");
        thread_dialog->set_extrusion_target({"test-plane","origin:plane:xy",{}},
            {0,0,15},{0,0,1},"Thread end plane");
        require(latest_thread_preview.thread.length_end_targets.size()==1 &&
                latest_thread_preview.thread.end_targets_forward.empty(),
            "Thread Up To target replaced the bore target");
        thread_length_end->setCurrentIndex(thread_length_end->findData("length"));
        application.processEvents();
        require(thread_runout->isVisible() && thread_runout->value()==2.5 &&
                thread_forward_length->isVisible(),
            "Returning to fixed thread length did not restore runout settings");
        const double bore_before=thread_profile->value();
        require(!thread_dialog->set_inline_parameter_value("bore_diameter", 11.5) &&
                    thread_profile->value()==bore_before && thread_diameter->value()==12.0,
            "Threaded bore diameter must be an informational View dimension");
        require(thread_dialog->set_inline_parameter_value("chamfer_depth", 1.5) &&
                    thread_dialog->set_inline_parameter_value("chamfer_angle", 100.0) &&
                    thread_dialog->set_inline_parameter_value("drill_point_angle", 120.0),
            "Opening chamfer and drill point dimensions are not editable");
        require(chamfer_depth->value()==1.5 && chamfer_angle->value()==100.0 &&
                    thread_dialog->findChild<QDoubleSpinBox*>("threadDrillPointAngle")->value()==120.0,
            "Opening angular dimensions edited the wrong fields");
        chamfer->setChecked(false);
        tip->setChecked(false);
        require(!thread_dialog->set_inline_parameter_value("chamfer_depth", 2.0) &&
                    !thread_dialog->set_inline_parameter_value("drill_point_angle", 118.0),
            "Disabled opening options still accept View dimension edits");
        chamfer->setChecked(true);
        tip->setChecked(true);
        chamfer_depth->setValue(2.0);
        chamfer_angle->setValue(90.0);
        thread_dialog->findChild<QDoubleSpinBox*>("threadDrillPointAngle")->setValue(118.0);
        thread_standard->setCurrentIndex(thread_standard->findData("plain"));
        require(thread_dialog->set_inline_parameter_value("bore_diameter", 14.0) &&
                    thread_diameter->value()==14.0,
            "Plain bore diameter must remain editable from View");
        thread_standard->setCurrentIndex(thread_standard->findData("metric"));
        require(inline_previews>=7 && thread_dialog->open_thread_catalog(),
            "Thread designation cannot open its catalog in the pending dialog");
        require(!thread_size->view()->isVisible(),
            "Catalog popup opened inside the initiating pointer event");
        application.processEvents();
        require(thread_size->view()->isVisible(),
            "Deferred thread catalog did not open after the pointer gesture");
        application.processEvents();
        require(thread_size->view()->isVisible(),
            "Thread catalog disappeared before a size could be chosen");
        thread_size->hidePopup();
        require(!thread_dialog->set_inline_parameter_value("thread_designation", 10.0),
            "Thread designation was accepted as a free numeric dimension");
        thread_dialog->set_preview_callback({});
        opening_bore_length->setValue(30.0);
        thread_forward_length->setValue(18.0);
        require(thread_dialog->set_reference(
                    0, {{}, "part-origin", "origin:plane:xy"}, "Rovina XY"),
                "Thread Properties rejected its defining plane");
        thread_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(thread_commits == 1 &&
                    committed_thread.feature_kind ==
                        zima::document::FeatureKind::Thread &&
                    committed_thread.thread.standard ==
                        zima::document::ThreadStandard::Metric &&
                    committed_thread.thread.side ==
                        zima::document::ThreadSide::Internal &&
                    committed_thread.thread.designation == "M12" &&
                    committed_thread.thread.nominal_diameter == 12.0 &&
                    committed_thread.thread.pitch == 1.75 &&
                    committed_thread.thread.custom_profile_diameter &&
                    committed_thread.thread.profile_diameter == 11.8 &&
                    committed_thread.thread.extent_mode ==
                        zima::document::ProfileExtentMode::OneSide &&
                    committed_thread.thread.length_forward == 18.0 &&
                    committed_thread.thread.bore_length == 30.0 &&
                    committed_thread.thread.chamfer_enabled &&
                    committed_thread.thread.chamfer_depth == 2.0 &&
                    committed_thread.hole.drill_point_enabled &&
                    committed_thread.thread.runout_pitch_factor == 2.5,
                "Thread Properties did not commit its engineering designation "
                "and independent real profile diameter");

        auto drill_point_initial =
            zima::document::PartDocument::create_drill_point_container();
        zima::document::HistoryContainer committed_drill_point;
        auto* drill_point_dialog = new zima::app::PrimitivePropertiesDialog(
            drill_point_initial, false, true,
            [&](zima::document::HistoryContainer value) {
                committed_drill_point = std::move(value);
            }, &parent);
        drill_point_dialog->show();
        application.processEvents();
        auto* drill_angle = drill_point_dialog->findChild<QDoubleSpinBox*>(
            "drillPointIncludedAngle");
        require(drill_angle != nullptr && drill_angle->value() == 118.0,
            "Drill Point Properties does not expose its default included angle");
        require(drill_point_dialog->findChild<QPushButton*>(
                    "primitiveAddOperation") == nullptr &&
                drill_point_dialog->findChild<QPushButton*>(
                    "primitiveSubtractOperation") == nullptr,
            "Drill Point incorrectly exposes a selectable Boolean operation");
        drill_angle->setValue(120.0);
        require(drill_point_dialog->findChild<QTableWidget*>(
                    "drillPointFaces") != nullptr &&
                drill_point_dialog->findChild<QWidget*>(
                    "primitiveReferenceTable") == nullptr,
            "Drill Point does not expose its dedicated face-list contract");
        drill_point_dialog->set_drill_point_faces({
            {"hole-a", "face:bottom", {}},
            {"hole-b", "face:bottom", {}}});
        drill_point_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(committed_drill_point.feature_kind ==
                    zima::document::FeatureKind::DrillPoint &&
                committed_drill_point.combine_mode ==
                    zima::document::CombineMode::Subtract &&
                committed_drill_point.drill_point.included_angle_degrees ==
                    120.0 &&
                committed_drill_point.drill_point.bottom_faces.size() == 2,
            "Drill Point Properties did not commit its faces and included angle");

        auto sphere_initial = zima::document::PartDocument::create_twisted_sheet_container();
        zima::document::HistoryContainer committed_sphere;
        auto* sphere_dialog = new zima::app::PrimitivePropertiesDialog(
            sphere_initial, false, false,
            [&](zima::document::HistoryContainer value) {
                committed_sphere = std::move(value);
            }, &parent);
        sphere_dialog->show();
        application.processEvents();
        auto* sphere_radius = sphere_dialog->findChild<QDoubleSpinBox*>("twistedSheetWidth");
        require(sphere_radius != nullptr, "Sphere dialog does not expose its radius");
        require(sphere_dialog->findChild<QTableWidget*>("primitiveReferenceTable") !=
                    nullptr,
                "Sphere Properties did not receive the universal placement table");
        auto* front_button = sphere_dialog->findChild<QPushButton*>(
            "containerOrientationFront");
        auto* back_button = sphere_dialog->findChild<QPushButton*>(
            "containerOrientationBack");
        auto* rotate_button = sphere_dialog->findChild<QPushButton*>(
            "containerOrientationRotate");
        require(front_button == nullptr && back_button == nullptr &&
                    rotate_button == nullptr &&
                    std::ranges::none_of(sphere_dialog->findChildren<QLabel*>(),
                        [](const auto* label) {
                            return label->isVisible() &&
                                label->text() == QStringLiteral("Pohled na skicu");
                        }) &&
                    sphere_dialog->findChild<QTableWidget*>(
                        "primitiveOrientationTable")->isHidden(),
                "Primitive Properties exposes Sketch-only view controls");
        auto* sphere_absolute_rx = sphere_dialog->findChild<QDoubleSpinBox*>(
            "containerRotationX");
        auto* sphere_absolute_ry = sphere_dialog->findChild<QDoubleSpinBox*>(
            "containerRotationY");
        auto* sphere_absolute_rz = sphere_dialog->findChild<QDoubleSpinBox*>(
            "containerRotationZ");
        const auto sphere_corrections = sphere_dialog->findChildren<QDoubleSpinBox*>(
            "primitiveRotation");
        require(sphere_absolute_rx != nullptr && sphere_absolute_rx->isEnabled() &&
                    sphere_corrections.size() == 3 &&
                    std::ranges::none_of(sphere_corrections,
                        [](const auto* field) { return field->isEnabled(); }),
                "Reference-free primitive enables correction instead of absolute rotation");
        require(sphere_dialog->set_inline_parameter_value(
                    "placement:rotation_x", 17.0) &&
                    std::abs(sphere_absolute_rx->value() - 17.0) < 1.0e-9,
                "Absolute angular View dimension did not update the active "
                "primitive Properties field");
        sphere_dialog->set_rotation_constraint_state(
            {1, {true, false, true}});
        sphere_dialog->set_orientation_base_rotation({10.0, 0.0, 30.0}, true);
        sphere_dialog->set_resolved_rotation({10.0, 0.0, 30.0});
        bool partial_rotation_preview_active = false;
        double preview_absolute_ry = -999.0;
        sphere_dialog->set_preview_callback(
            [&](const zima::document::HistoryContainer& preview) {
                if (!partial_rotation_preview_active) return;
                preview_absolute_ry = preview.placement.absolute_rotation_y;
                sphere_dialog->set_rotation_constraint_state(
                    {1, {true, false, true}});
                sphere_dialog->set_orientation_base_rotation(
                    {10.0, 0.0, 30.0}, true);
                sphere_dialog->set_resolved_rotation(
                    {10.0, preview_absolute_ry, 30.0});
            });
        partial_rotation_preview_active = true;
        require(!sphere_absolute_rx->isEnabled() &&
                    std::abs(sphere_absolute_rx->value() - 10.0) < 1.0e-9 &&
                    sphere_absolute_ry != nullptr &&
                    sphere_absolute_ry->isEnabled() &&
                    sphere_absolute_rz != nullptr &&
                    !sphere_absolute_rz->isEnabled() &&
                    std::abs(sphere_absolute_rz->value() - 30.0) < 1.0e-9 &&
                    std::ranges::count_if(sphere_corrections,
                        [](const auto* field) { return field->isEnabled(); }) == 2 &&
                    sphere_dialog->set_inline_parameter_value(
                        "placement:rotation_y", 24.0) &&
                    std::abs(preview_absolute_ry - 24.0) < 1.0e-9 &&
                    std::abs(sphere_absolute_ry->value() - 24.0) < 1.0e-9 &&
                    sphere_dialog->set_inline_parameter_value(
                        "placement:rotation_x", -6.0),
                "One FRONT reference did not keep absolute RY free while "
                "enabling only the constrained RX/RZ corrections");
        partial_rotation_preview_active = false;

        zima::viewer::ViewerCandidate direction_point_candidate;
        direction_point_candidate.kind = zima::viewer::CandidateKind::Vertex;
        direction_point_candidate.geometry =
            zima::viewer::CandidateGeometry::Display;
        direction_point_candidate.owner_id = "direction-point-owner";
        direction_point_candidate.semantic_key = "point";
        require(zima::app::placement_reference_candidate_can_define_direction(
                    direction_point_candidate),
                "A stable second Point is filtered out before placement hover");
        sphere_dialog->set_rotation_constraint_state(
            {0, {true, true, true}});
        sphere_dialog->set_orientation_base_rotation(
            {10.0, 20.0, 30.0}, true);
        sphere_dialog->set_resolved_rotation({10.0, 20.0, 30.0});
        require(!sphere_absolute_ry->isEnabled() &&
                    std::abs(sphere_absolute_ry->value() - 20.0) < 1.0e-9 &&
                    std::ranges::all_of(sphere_corrections,
                    [](const auto* field) { return field->isEnabled(); }),
                "Fully referenced primitive did not enable rotation correction");
        require(sphere_dialog->set_inline_parameter_value(
                    "placement:rotation_x", -6.0) &&
                    std::abs(sphere_corrections.front()->value() - (-6.0)) <
                        1.0e-9,
                "Referenced angular View dimension did not update the active "
                "rotation-correction field");
        sphere_dialog->set_resolved_rotation({-12.0, 34.0, 56.0});
        require(std::abs(sphere_absolute_rx->value() - (-12.0)) < 1.0e-9 &&
                    std::abs(sphere_absolute_ry->value() - 34.0) < 1.0e-9 &&
                    std::abs(sphere_absolute_rz->value() - 56.0) < 1.0e-9,
                "Referenced Absolute fields do not show the final frame after "
                "FRONT/BACK, quarter-turn, and correction composition");
        sphere_dialog->set_orientation_base_rotation({10.0, 20.0, 30.0}, false);
        require(sphere_absolute_rx->isEnabled() &&
                    sphere_absolute_ry->isEnabled() &&
                    sphere_absolute_rz->isEnabled() &&
                    std::abs(sphere_absolute_rx->value() - (-12.0)) < 1.0e-9 &&
                    std::abs(sphere_absolute_ry->value() - 34.0) < 1.0e-9 &&
                    std::abs(sphere_absolute_rz->value() - 56.0) < 1.0e-9 &&
                    std::ranges::all_of(sphere_corrections,
                        [](const auto* field) {
                            return !field->isEnabled() &&
                                std::abs(field->value()) < 1.0e-9;
                        }),
                "Removing orientation references did not fold the last final "
                "frame into editable absolute rotation");
        sphere_radius->setValue(27.0);
        sphere_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(committed_sphere.feature_kind == zima::document::FeatureKind::TwistedSheet &&
                    committed_sphere.twisted_sheet.width == 27.0 &&
                    committed_sphere.placement.absolute_rotation_x == -12.0 &&
                    committed_sphere.placement.absolute_rotation_y == 34.0 &&
                    committed_sphere.placement.absolute_rotation_z == 56.0 &&
                    committed_sphere.placement.rotation_x == -12.0 &&
                    committed_sphere.placement.rotation_y == 34.0 &&
                    committed_sphere.placement.rotation_z == 56.0,
                "Sphere Properties did not commit its radius and last valid "
                "absolute/final rotation");
        const std::vector<zima::kernel::EdgeReference> treatment_edges{
            {"source-feature", "generated:source-edge", {}}};
        for (const auto kind : {zima::document::FeatureKind::Fillet,
                                zima::document::FeatureKind::Chamfer}) {
            auto treatment_initial = kind == zima::document::FeatureKind::Fillet
                ? zima::document::PartDocument::create_fillet_container(treatment_edges)
                : zima::document::PartDocument::create_chamfer_container(treatment_edges);
            zima::document::HistoryContainer committed_treatment;
            auto* treatment_dialog = new zima::app::PrimitivePropertiesDialog(
                treatment_initial, true, false,
                [&](zima::document::HistoryContainer value) {
                    committed_treatment = std::move(value);
                }, &parent);
            treatment_dialog->show();
            application.processEvents();
            auto* treatment_type = treatment_dialog->findChild<QComboBox*>(
                "edgeTreatmentType");
            auto* treatment_primary = treatment_dialog->findChild<QDoubleSpinBox*>(
                "edgeTreatmentPrimary");
            auto* treatment_secondary = treatment_dialog->findChild<QDoubleSpinBox*>(
                "edgeTreatmentSecondary");
            auto* treatment_angle = treatment_dialog->findChild<QDoubleSpinBox*>(
                "edgeTreatmentAngle");
            auto* treatment_flip = treatment_dialog->findChild<QPushButton*>(
                "edgeTreatmentFlip");
            auto* treatment_reverse = treatment_dialog->findChild<QPushButton*>(
                "edgeTreatmentReverse");
            auto* treatment_method_zima = treatment_dialog->findChild<QCheckBox*>(
                "edgeTreatmentMethodZima");
            auto* treatment_method_occt = treatment_dialog->findChild<QCheckBox*>(
                "edgeTreatmentMethodOcct");
            require(treatment_type != nullptr && treatment_primary != nullptr &&
                        treatment_secondary != nullptr && treatment_angle != nullptr &&
                        treatment_flip != nullptr && treatment_reverse != nullptr &&
                        treatment_method_zima != nullptr &&
                        treatment_method_occt != nullptr,
                    "Fillet/Chamfer edit did not expose the shared mode Properties UI");
            require(treatment_method_zima->isChecked() &&
                        !treatment_method_occt->isChecked(),
                    "A new Fillet/Chamfer did not default to ZIMA calculation");
            int treatment_preview_updates = 0;
            double previewed_treatment_size = 0.0;
            treatment_dialog->set_preview_callback(
                [&](const zima::document::HistoryContainer& preview) {
                    ++treatment_preview_updates;
                    previewed_treatment_size =
                        preview.edge_treatment.primary_size;
                });
            const double inline_primary =
                kind == zima::document::FeatureKind::Fillet ? 2.5 : 3.5;
            require(treatment_dialog->set_inline_parameter_value(
                        "primary", inline_primary) &&
                        treatment_primary->value() == inline_primary,
                    "Inline treatment dimension did not update the active "
                    "Properties field");
            if (kind == zima::document::FeatureKind::Fillet) {
                treatment_type->setCurrentIndex(
                    treatment_type->findData("linear"));
                require(treatment_secondary->isVisible() &&
                            treatment_reverse->isVisible() &&
                            !treatment_flip->isVisible() &&
                            treatment_method_zima->isEnabled() &&
                            treatment_method_occt->isEnabled() &&
                            treatment_method_zima->isChecked(),
                    "Variable Fillet mode did not preserve the selectable calculation method");
                require(treatment_dialog->set_inline_parameter_value(
                            "secondary", 4.5) &&
                            treatment_secondary->value() == 4.5,
                        "Inline R2 dimension did not update the active "
                        "Fillet Properties field");
                treatment_reverse->click();
            } else {
                treatment_type->setCurrentIndex(
                    treatment_type->findData("distance_angle"));
                require(treatment_angle->isVisible() &&
                            treatment_flip->isVisible() &&
                            !treatment_secondary->isVisible() &&
                            treatment_method_zima->isEnabled() &&
                            treatment_method_occt->isEnabled() &&
                            treatment_method_zima->isChecked(),
                    "A + angle Chamfer mode did not retain the selectable ZIMA method, angle and FLIP");
                require(treatment_dialog->set_inline_parameter_value(
                            "treatment_angle", 37.5) &&
                            treatment_angle->value() == 37.5,
                        "Inline angle dimension did not update the active "
                        "Chamfer Properties field");
                treatment_type->setCurrentIndex(
                    treatment_type->findData("two_distances"));
                require(treatment_secondary->isVisible() &&
                            treatment_flip->isVisible() &&
                            !treatment_reverse->isVisible(),
                    "A x B Chamfer mode did not reveal B and FLIP only");
                require(treatment_dialog->set_inline_parameter_value(
                            "secondary", 1.75) &&
                            treatment_secondary->value() == 1.75,
                        "Inline B dimension did not update the active "
                        "Chamfer Properties field");
                treatment_flip->click();
            }
            require(treatment_preview_updates >= 1 &&
                        previewed_treatment_size ==
                            (kind == zima::document::FeatureKind::Fillet
                                ? 2.5 : 3.5),
                    "Changing Fillet/Chamfer size did not update its live "
                    "analytical wire preview");
            treatment_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
            application.processEvents();
            require(committed_treatment.feature_kind == kind &&
                        committed_treatment.edge_treatment.flattened_edges() ==
                            treatment_edges &&
                        committed_treatment.edge_treatment.primary_size ==
                            (kind == zima::document::FeatureKind::Fillet ? 2.5 : 3.5) &&
                        committed_treatment.edge_treatment.secondary_size ==
                            (kind == zima::document::FeatureKind::Fillet ? 4.5 : 1.75) &&
                        (kind == zima::document::FeatureKind::Fillet
                            ? committed_treatment.edge_treatment.fillet_mode ==
                                  zima::document::EdgeTreatmentParameters::FilletMode::Linear &&
                              committed_treatment.edge_treatment.reverse &&
                              committed_treatment.edge_treatment.calculation_method ==
                                  zima::document::EdgeTreatmentParameters::CalculationMethod::Zima
                            : committed_treatment.edge_treatment.chamfer_mode ==
                                  zima::document::EdgeTreatmentParameters::ChamferMode::TwoDistances &&
                              committed_treatment.edge_treatment.flip &&
                              committed_treatment.edge_treatment.calculation_method ==
                                  zima::document::EdgeTreatmentParameters::CalculationMethod::Zima),
                    "Fillet/Chamfer Properties lost its mode, edge identity or values");
        }
        auto imported_step_initial =
            zima::document::PartDocument::create_imported_step_container(
                "/tmp/example.step");
        int imported_step_commits = 0;
        zima::document::HistoryContainer committed_imported_step;
        auto* imported_step_dialog = new zima::app::PrimitivePropertiesDialog(
            imported_step_initial, true, false,
            [&](zima::document::HistoryContainer value) {
                ++imported_step_commits;
                committed_imported_step = std::move(value);
            }, &parent);
        imported_step_dialog->show();
        application.processEvents();
        require(imported_step_dialog->findChild<QTableWidget*>(
                    "primitiveReferenceTable") != nullptr &&
                    imported_step_dialog->findChild<QTableWidget*>(
                        "primitiveOrientationTable") != nullptr,
                "ImportedStep Properties did not receive the universal "
                "placement tables");
        require(imported_step_dialog->set_reference(
                    0, {{}, "part-origin", "origin:point"}, "Počátek dílu"),
                "ImportedStep Properties rejected its placement reference");
        imported_step_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(imported_step_commits == 1 &&
                    committed_imported_step.feature_kind ==
                        zima::document::FeatureKind::ImportedStep &&
                    committed_imported_step.placement.references.size() == 1 &&
                    committed_imported_step.placement.references[0].owner_id ==
                        "part-origin",
                "ImportedStep Properties did not commit its universal "
                "placement reference");

        // Universal container placement PoC: Box exposes the same
        // reference/orientation table contract as ConstructionPropertiesDialog,
        // and a manual RZ correction becomes rotation_offset_z once a
        // reference is present (never overwriting the resolved rotation_z).
        zima::document::HistoryContainer committed_placed_box;
        std::optional<std::size_t> requested_box_reference;
        auto* box_reference_dialog = new zima::app::PrimitivePropertiesDialog(
            initial, false, false,
            [&](zima::document::HistoryContainer value) {
                committed_placed_box = std::move(value);
            }, &parent);
        box_reference_dialog->set_reference_request_callback(
            [&](std::size_t index) { requested_box_reference = index; });
        box_reference_dialog->show();
        application.processEvents();
        auto* box_reference_table = box_reference_dialog->findChild<QTableWidget*>(
            "primitiveReferenceTable");
        auto* box_orientation_table = box_reference_dialog->findChild<QTableWidget*>(
            "primitiveOrientationTable");
        require(box_reference_table != nullptr && box_orientation_table != nullptr &&
                    box_orientation_table->rowCount() == 2,
                "Box Properties does not expose the universal placement tables");
        auto* box_reference_item = box_reference_table->item(0, 1);
        require(box_reference_item != nullptr,
                "Box Properties has no explicit viewer-reference control");
        emit box_reference_table->cellClicked(0, 1);
        require(requested_box_reference == 0,
                "Box Properties did not request viewer reference selection");
        requested_box_reference.reset();
        require(box_reference_dialog->set_reference(
                    0, {{}, "part-origin", "origin:point"}, "Počátek dílu"),
                "Box Properties rejected its first placement reference");
        require(!requested_box_reference,
                "Storing a placement reference recursively re-armed the old "
                "field and cancelled sequential entry");
        box_reference_dialog->set_active_reference_index(0);
        auto* active_box_reference = dynamic_cast<zima::ui::ReferenceCellItem*>(
            box_reference_table->item(0, 1));
        require(active_box_reference != nullptr &&
                    active_box_reference->is_active_input() &&
                    box_reference_table->selectedItems().empty() &&
                    box_reference_table->selectionMode() ==
                        QAbstractItemView::NoSelection,
                "Active placement input is not an exact explicit field state");
        box_reference_dialog->set_active_reference_index(1);
        auto* next_box_reference = dynamic_cast<zima::ui::ReferenceCellItem*>(
            box_reference_table->item(1, 1));
        require(next_box_reference != nullptr &&
                    next_box_reference->is_active_input() &&
                    !active_box_reference->is_active_input(),
                "Sequential placement did not move the azure active state to "
                "the newly offered reference field");
        box_reference_dialog->set_active_reference_index(0);
        auto* box_eye_cell = box_reference_table->cellWidget(0, 4);
        auto* box_eye = box_eye_cell == nullptr
            ? nullptr : box_eye_cell->findChild<QToolButton*>();
        require(box_eye != nullptr && box_eye->isEnabled(),
                "Stored placement reference has no independent inspection eye");
        box_eye->click();
        require(active_box_reference->is_active_input() &&
                    active_box_reference->is_inspected() &&
                    box_reference_dialog->highlighted_reference_entries().size() == 1,
                "Inspection eye replaced the active-input state instead of "
                "remaining independent");
        const auto paint_reference_cell = [&](QStyle::State state) {
            QImage image(260, 36, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            QStyleOptionViewItem option;
            option.rect = image.rect();
            option.state = state;
            option.palette = box_reference_table->palette();
            option.font = box_reference_table->font();
            option.widget = box_reference_table;
            box_reference_table->itemDelegate()->paint(
                &painter, option, box_reference_table->model()->index(0, 1));
            painter.end();
            return image;
        };
        const auto focused_reference_cell = paint_reference_cell(
            QStyle::State_Enabled | QStyle::State_Active |
            QStyle::State_Selected | QStyle::State_HasFocus);
        const auto inactive_reference_cell = paint_reference_cell(
            QStyle::State_Enabled);
        require(focused_reference_cell == inactive_reference_cell,
                "Stored reference text or azure inspection changed when the "
                "Properties window gained/lost focus");
        require(framebuffer_contains_color_near(
                    focused_reference_cell, focused_reference_cell.size(),
                    QPointF(60.0, 18.0), QColor(QStringLiteral("#102027")), 42),
                "Inspected reference label lacks dark text on the azure background");
        require(framebuffer_contains_color_near(focused_reference_cell, focused_reference_cell.size(),
                    QPointF(235,18), QColor(QStringLiteral("#00D1FF")), 3),
                "Inspected reference did not paint its azure background");
        box_reference_dialog->set_active_reference_index(std::nullopt);
        {
            active_box_reference->set_active_input(true);
            const auto position = box_reference_table->visualItemRect(active_box_reference).center();
            QMouseEvent move(QEvent::MouseMove, position,
                box_reference_table->viewport()->mapToGlobal(position),
                Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(box_reference_table->viewport(), &move);
            const auto hovered = paint_reference_cell(QStyle::State_Enabled);
            require(framebuffer_contains_color_near(hovered,hovered.size(),
                QPointF(235,18),QColor("#00D1FF"),3),
                "Reference entry hover did not turn the exact cell azure");
            box_reference_table->setEnabled(false);
            require(paint_reference_cell(QStyle::State_Enabled) == inactive_reference_cell,
                "Disabled reference retained hover feedback");
            box_reference_table->setEnabled(true);
            QEvent leave(QEvent::Leave);
            QApplication::sendEvent(box_reference_table->viewport(), &leave);
            // Restore active state for comparison with the original rendering.
            active_box_reference->set_active_input(true);
            require(paint_reference_cell(QStyle::State_Enabled) == inactive_reference_cell,
                "Leaving reference entry failed to restore inspection and active states");
            active_box_reference->set_active_input(false);
            require(!box_reference_dialog->buttons()->button(QDialogButtonBox::Ok)->icon().isNull() &&
                !box_reference_dialog->buttons()->button(QDialogButtonBox::Cancel)->icon().isNull(),
                "Shared OK/Cancel icons are missing");
        }
        box_reference_dialog->clear_reference_highlights();
        require(!active_box_reference->is_active_input() &&
                    !active_box_reference->is_inspected(),
                "Placement field did not clear its two visual states independently");
        box_reference_dialog->set_translation_constraint_state(
            {0, {true, true, true}}, {10.0, 20.0, 30.0});
        require(box_reference_dialog->owns_reference_owner(initial.id) &&
                    box_reference_dialog->owns_reference_owner(
                        initial.container_origin.id) &&
                    !box_reference_dialog->owns_reference_owner("part-origin"),
                "Box Properties does not recognize every identity of its own Container");
        auto* box_rotation_z = box_reference_dialog->findChildren<QDoubleSpinBox*>(
            "primitiveRotation").at(2);
        box_rotation_z->setValue(30.0);
        box_reference_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_placed_box.placement.references.size() == 1 &&
                    committed_placed_box.placement.references[0].owner_id ==
                        "part-origin" &&
                    committed_placed_box.placement.rotation_offset_z == 30.0,
                "Box Properties lost its universal placement reference or manual "
                "rotation correction");

        auto axis_initial = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Axis);
        zima::document::ConstructionObject committed_axis;
        auto* construction_axis_dialog = new zima::app::ConstructionPropertiesDialog(
            axis_initial, false,
            [&](zima::document::ConstructionObject value) {
                committed_axis = std::move(value);
            }, &parent);
        construction_axis_dialog->show();
        application.processEvents();
        require(construction_axis_dialog->width() <= 660,
                "Axis Properties exceeds the three-column placement width");
        construction_axis_dialog->findChild<QDoubleSpinBox*>("constructionX")->setValue(12.0);
        auto* construction_axis_direction =
            construction_axis_dialog->findChild<QComboBox*>("constructionDirection");
        require(construction_axis_direction != nullptr,
                "Axis Properties does not expose the Python direction selector");
        construction_axis_direction->setCurrentIndex(
            construction_axis_direction->findData("x"));
        construction_axis_dialog->findChild<QDoubleSpinBox*>("constructionDisplaySize")->setValue(80.0);
        construction_axis_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_axis.kind == zima::document::ConstructionKind::Axis &&
                    committed_axis.origin.x == 12.0 &&
                    committed_axis.direction.x == 1.0 &&
                    committed_axis.display_size == 80.0,
                "Construction Properties did not commit exact parameters");
        auto referenced_axis_initial =
            zima::document::PartDocument::create_construction(
                zima::document::ConstructionKind::Axis);
        zima::document::ConstructionObject committed_referenced_axis;
        std::optional<std::size_t> requested_reference;
        int construction_previews = 0;
        auto* referenced_axis_dialog = new zima::app::ConstructionPropertiesDialog(
            referenced_axis_initial, false,
            [&](zima::document::ConstructionObject value) {
                committed_referenced_axis = std::move(value);
            }, &parent);
        referenced_axis_dialog->set_reference_request_callback(
            [&](std::size_t index) { requested_reference = index; });
        referenced_axis_dialog->set_preview_callback(
            [&](zima::document::ConstructionObject) { ++construction_previews; });
        referenced_axis_dialog->show();
        application.processEvents();
        auto* definition = referenced_axis_dialog->findChild<QComboBox*>(
            "constructionDefinition");
        definition->setCurrentIndex(definition->findData(static_cast<int>(
            zima::document::ConstructionDefinition::TwoPointAxis)));
        auto* reference_table = referenced_axis_dialog->findChild<QTableWidget*>(
            "constructionReferenceTable");
        require(reference_table != nullptr,
                "Construction Properties has no Python-parity reference table");
        auto* reference_item = reference_table->item(0, 1);
        require(reference_item != nullptr,
                "Construction Properties has no explicit viewer-reference control");
        emit reference_table->cellClicked(0, 1);
        require(requested_reference == 0,
                "Construction Properties did not request viewer reference selection");
        referenced_axis_dialog->set_reference(
            0, {{}, "point-a", "point"}, "Bod A");
        referenced_axis_dialog->set_reference(
            1, {{}, "point-b", "point"}, "Bod B");
        referenced_axis_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_referenced_axis.definition ==
                    zima::document::ConstructionDefinition::TwoPointAxis &&
                    committed_referenced_axis.references.size() == 2 &&
                    committed_referenced_axis.references[1].owner_id == "point-b" &&
                    construction_previews >= 3,
                "Construction Properties lost associative datum references");

        auto plane_initial = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Plane);
        zima::document::ConstructionObject committed_plane;
        std::optional<std::size_t> requested_orientation_reference;
        auto* plane_dialog = new zima::app::ConstructionPropertiesDialog(
            plane_initial, false,
            [&](zima::document::ConstructionObject value) {
                committed_plane = std::move(value);
            }, &parent);
        plane_dialog->set_reference_request_callback(
            [&](std::size_t index) { requested_orientation_reference = index; });
        plane_dialog->show();
        application.processEvents();
        require(plane_dialog->width() <= 660,
                "Plane Properties exceeds the three-column placement width");
        auto* plane_reference_table = plane_dialog->findChild<QTableWidget*>(
            "constructionReferenceTable");
        auto* orientation_table = plane_dialog->findChild<QTableWidget*>(
            "constructionOrientationTable");
        require(plane_reference_table != nullptr &&
                    orientation_table != nullptr && orientation_table->rowCount() == 2 &&
                    orientation_table->item(0, 1) != nullptr,
                "Plane Properties does not expose its position and FRONT/TOP tables");
        auto* plane_offset = plane_dialog->findChild<QDoubleSpinBox*>(
            "constructionOffset");
        require(plane_offset != nullptr && plane_offset->isEnabled(),
                "Plane work-plane offset was not editable without a position reference");
        require(plane_dialog->set_inline_parameter_value("offset", 6.25) &&
                    std::abs(plane_dialog->plane_offset() - 6.25) < 1.0e-9,
                "Plane drag/inline offset path did not update the live pending value");
        plane_dialog->set_reference(0,
            {{}, "plane-source", "plane", 0.0, true},
            "Zdrojová rovina", zima::document::ConstructionDefinition::PointReference);
        application.processEvents();
        auto* base_plane = plane_dialog->findChild<QComboBox*>(
            "constructionBasePlane");
        require(base_plane != nullptr &&
                    base_plane->currentData() == QStringLiteral("auto") &&
                    base_plane->currentData(Qt::UserRole + 1) == QStringLiteral("xz") &&
                    base_plane->currentText().contains(QStringLiteral("Zdrojová rovina")),
                "First planar reference did not become the Plane offset base");
        auto* first_position_item = plane_reference_table->item(0, 1);
        require(first_position_item != nullptr &&
                    first_position_item->text() == QStringLiteral("1. Zdrojová rovina"),
                "Plane-container first reference did not stay in the position table");
        require(plane_offset->isEnabled(),
                "Plane work-plane offset did not enable after the first position reference");
        plane_dialog->set_orientation_inherited_from_reference(true);
        application.processEvents();
        // The table stays enabled/clickable even while it shows the
        // automatic default (matching Python's
        // `_container_orientation_references`, which is never disabled) --
        // only the placeholder label communicates the default source.
        require(orientation_table->isEnabled(),
                "Plane FRONT/TOP table disabled itself while showing the "
                "automatic default orientation");
        auto* locked_orientation_item = orientation_table->item(0, 1);
        require(locked_orientation_item != nullptr &&
                    locked_orientation_item->text().contains("Zdrojová rovina"),
                "Default Plane orientation row did not name its source reference");
        plane_dialog->set_orientation_inherited_from_reference(false);
        application.processEvents();
        require(orientation_table->isEnabled(),
                "Plane FRONT/TOP table did not unlock once orientation is no "
                "longer inherited");
        // A non-planar second position reference stays positional and does
        // not occupy the TOP plane-mapping slot.
        plane_dialog->set_reference(1,
            {{}, "axis-top", "axis"}, "Osa TOP",
            zima::document::ConstructionDefinition::PointReference);
        require(base_plane != nullptr &&
                    base_plane->findData(QStringLiteral("xy")) >= 0 &&
                    base_plane->findData(QStringLiteral("yz")) >= 0 &&
                    base_plane->findData(QStringLiteral("xz")) >= 0,
                "Plane Properties does not offer all Container Origin planes");
        base_plane->setCurrentIndex(base_plane->findData(QStringLiteral("xy")));
        plane_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_plane.references.size() == 3 &&
                    committed_plane.base_plane ==
                        zima::document::LocalDatumPlane::XY &&
                    committed_plane.references[0].orientation_drives_rotation &&
                    committed_plane.references[0].orientation_role == "front" &&
                    !committed_plane.references[0].orientation_only &&
                    committed_plane.references[0].owner_id == "plane-source" &&
                    !committed_plane.references[1].orientation_only &&
                    committed_plane.references[1].owner_id == "axis-top" &&
                    committed_plane.references[2].orientation_drives_rotation &&
                    committed_plane.references[2].orientation_only &&
                    committed_plane.references[2].orientation_role == "front" &&
                    committed_plane.references[2].owner_id == "plane-source",
                "Plane Properties did not mirror its first planar position "
                "reference into the independent FRONT slot");

        auto* plane_origin_first_dialog = new zima::app::ConstructionPropertiesDialog(
            plane_initial, false, [](zima::document::ConstructionObject) {}, &parent);
        plane_origin_first_dialog->show();
        application.processEvents();
        auto* origin_first_position_table =
            plane_origin_first_dialog->findChild<QTableWidget*>(
                "constructionReferenceTable");
        auto* origin_first_orientation_table =
            plane_origin_first_dialog->findChild<QTableWidget*>(
                "constructionOrientationTable");
        require(origin_first_position_table != nullptr &&
                    origin_first_orientation_table != nullptr,
                "Plane origin-first dialog does not expose its reference tables");
        plane_origin_first_dialog->set_reference(0,
            {{}, "part-origin", "origin:plane:xz", 0.0, true},
            "Počátek dílu — Rovina XZ",
            zima::document::ConstructionDefinition::PointReference);
        application.processEvents();
        require(origin_first_position_table->item(0, 1) != nullptr &&
                    origin_first_position_table->item(0, 1)->text() ==
                        QStringLiteral("1. Počátek dílu — Rovina XZ") &&
                    origin_first_orientation_table->item(0, 1) != nullptr &&
                    origin_first_orientation_table->item(0, 1)->text().contains(
                        "Rovina XZ"),
                "Built-in origin plane did not mirror into Plane FRONT");
        plane_origin_first_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();

        auto* plane_axis_first_dialog = new zima::app::ConstructionPropertiesDialog(
            plane_initial, false, [](zima::document::ConstructionObject) {}, &parent);
        plane_axis_first_dialog->show();
        application.processEvents();
        auto* axis_first_position_table = plane_axis_first_dialog->findChild<QTableWidget*>(
            "constructionReferenceTable");
        auto* axis_first_orientation_table = plane_axis_first_dialog->findChild<QTableWidget*>(
            "constructionOrientationTable");
        require(axis_first_position_table != nullptr &&
                    axis_first_orientation_table != nullptr,
                "Plane axis-first dialog does not expose its reference tables");
        plane_axis_first_dialog->set_reference(0,
            {{}, "axis-front", "axis", 0.0, false, "none", true}, "Osa FRONT",
            zima::document::ConstructionDefinition::PointReference);
        application.processEvents();
        require(axis_first_position_table->item(0, 1) != nullptr &&
                    axis_first_position_table->item(0, 1)->text() ==
                        QStringLiteral("1. Osa FRONT") &&
                    axis_first_orientation_table->item(0, 1) != nullptr &&
                    axis_first_orientation_table->item(0, 1)->text().contains("Vybrat"),
                "Non-plane first reference still auto-filled Plane FRONT/TOP");
        plane_axis_first_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();

        auto* plane_position_only_dialog = new zima::app::ConstructionPropertiesDialog(
            plane_initial, false, [](zima::document::ConstructionObject) {}, &parent);
        plane_position_only_dialog->show();
        application.processEvents();
        auto* position_only_position_table =
            plane_position_only_dialog->findChild<QTableWidget*>(
                "constructionReferenceTable");
        auto* position_only_orientation_table =
            plane_position_only_dialog->findChild<QTableWidget*>(
                "constructionOrientationTable");
        require(position_only_position_table != nullptr &&
                    position_only_orientation_table != nullptr,
                "Plane position-only dialog does not expose its reference tables");
        plane_position_only_dialog->set_reference(1,
            {{}, "plane-second", "origin:plane:xy", 0.0, true},
            "Počátek dílu — Rovina XY",
            zima::document::ConstructionDefinition::PointReference);
        plane_position_only_dialog->set_reference(2,
            {{}, "plane-third", "origin:plane:yz", 0.0, true},
            "Počátek dílu — Rovina YZ",
            zima::document::ConstructionDefinition::PointReference);
        application.processEvents();
        require(position_only_orientation_table->item(0,1)->text().contains("Rovina XY")&&
                    position_only_orientation_table->item(1,1)->text().contains("Vybrat"),
                "A later positional plane silently replaced the first orientation choice");
        // Only the first selected positional support owns automatic orientation.
        // TOP is an independent explicit choice, as in ordinary containers.
        plane_position_only_dialog->set_reference(4,
            {{}, "plane-third", "origin:plane:yz", 0.0, true},
            "Počátek dílu — Rovina YZ",
            zima::document::ConstructionDefinition::PointReference);
        application.processEvents();
        require(position_only_position_table->item(1, 1) != nullptr &&
                    position_only_position_table->item(2, 1) != nullptr &&
                    position_only_orientation_table->item(0, 1) != nullptr &&
                    position_only_orientation_table->item(1, 1) != nullptr &&
                    position_only_orientation_table->item(0, 1)->text().contains("Rovina XY") &&
                    position_only_orientation_table->item(1, 1)->text().contains("Rovina YZ") &&
                    qobject_cast<QComboBox*>(position_only_orientation_table->cellWidget(
                        0, 2)) != nullptr &&
                    qobject_cast<QComboBox*>(position_only_orientation_table->cellWidget(
                        1, 2)) != nullptr &&
                    qobject_cast<QComboBox*>(position_only_orientation_table->cellWidget(
                        0, 2))->findData(QStringLiteral("back")) >= 0 &&
                    qobject_cast<QComboBox*>(position_only_orientation_table->cellWidget(
                        1, 2))->findData(QStringLiteral("right")) >= 0,
                "Plane references did not retain the explicitly selected editable "
                "FRONT/BACK and TOP/BOTTOM/LEFT/RIGHT mappings");
        plane_position_only_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();

        {
            const zima::viewer::ViewerCandidate document_origin_plane{
                zima::viewer::CandidateKind::Plane, 0.0, 0u,
                "part-origin", "origin:plane:xz", {},
                zima::viewer::CandidateGeometry::Display};
            require(zima::app::construction_reference_candidate_passes_static_filters(
                        document_origin_plane, false, false, false),
                    "Position rows unexpectedly reject origin-plane candidates");
            require(zima::app::construction_reference_candidate_passes_static_filters(
                        document_origin_plane, true, false, false),
                    "FRONT/TOP reject stable document-origin plane candidates");
            const zima::viewer::ViewerCandidate edited_plane{
                zima::viewer::CandidateKind::Plane, 0.0, 0u,
                plane_initial.entity_id, "plane", {},
                zima::viewer::CandidateGeometry::OriginalReference};
            require(!zima::app::construction_reference_candidate_passes_static_filters(
                        edited_plane, false, true, false) &&
                    !zima::app::construction_reference_candidate_passes_static_filters(
                        edited_plane, true, true, false),
                "Edited construction still offers itself as a reference candidate");
            const zima::viewer::ViewerCandidate body_face{
                zima::viewer::CandidateKind::Face, 0.0, 0u,
                "box", "z_max", {},
                zima::viewer::CandidateGeometry::OriginalReference};
            const zima::viewer::ViewerCandidate visible_body_face{
                zima::viewer::CandidateKind::Face, 0.0, 0u,
                "box", "z_max", {},
                zima::viewer::CandidateGeometry::Display};
            const zima::viewer::ViewerCandidate visible_body_vertex{
                zima::viewer::CandidateKind::Vertex, 0.0, 0u,
                "box", "x_min:y_min:z_max", {},
                zima::viewer::CandidateGeometry::Display};
            const zima::viewer::ViewerCandidate body_edge{
                zima::viewer::CandidateKind::Edge, 0.0, 0u,
                "box", "edge", {},
                zima::viewer::CandidateGeometry::OriginalReference};
            const auto placement_kinds =
                zima::app::placement_reference_candidate_kinds();
            require(std::find(placement_kinds.begin(), placement_kinds.end(),
                        zima::viewer::CandidateKind::Edge) != placement_kinds.end() &&
                    zima::app::placement_reference_candidate_has_stable_geometry(
                        body_face) &&
                    zima::app::placement_reference_candidate_has_stable_geometry(
                        visible_body_face) &&
                    zima::app::placement_reference_candidate_has_stable_geometry(
                        visible_body_vertex) &&
                    zima::app::placement_reference_candidate_has_stable_geometry(
                        body_edge),
                "Placement contract did not offer or accept a persisted Edge");
        }

        auto point_initial = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point);
        zima::document::ConstructionObject committed_point;
        std::optional<std::size_t> requested_point_reference;
        auto* construction_point_dialog = new zima::app::ConstructionPropertiesDialog(
            point_initial, false,
            [&](zima::document::ConstructionObject value) {
                committed_point = std::move(value);
            }, &parent, 2);
        construction_point_dialog->set_reference_request_callback(
            [&](std::size_t index) { requested_point_reference = index; });
        construction_point_dialog->show();
        application.processEvents();
        require(construction_point_dialog->windowTitle() ==
                    QStringLiteral("Vlastnosti bodu") &&
                    construction_point_dialog->width() <= 660,
                "Point Properties exceeds the three-column placement width");
        auto* point_absolute_rx = construction_point_dialog->findChild<QDoubleSpinBox*>(
            "constructionRotationX");
        const auto point_rotation_offsets =
            construction_point_dialog->findChildren<QDoubleSpinBox*>(
                QRegularExpression(QStringLiteral("constructionRotationOffset[XYZ]")));
        require(point_absolute_rx != nullptr && point_absolute_rx->isEnabled() &&
                    point_rotation_offsets.size() == 3 &&
                    std::ranges::none_of(point_rotation_offsets,
                        [](const auto* field) { return field->isEnabled(); }),
                "Reference-free Point removed editable absolute rotation");
        auto* point_reference_item = construction_point_dialog->findChild<QTableWidget*>(
            "constructionReferenceTable")->item(0, 1);
        require(point_reference_item != nullptr,
                "Point Properties has no explicit viewer-reference control");
        emit construction_point_dialog->findChild<QTableWidget*>(
            "constructionReferenceTable")->cellClicked(0, 1);
        require(requested_point_reference == 0,
                "Point Properties did not arm its first viewer reference");
        construction_point_dialog->set_reference(0,
            {{}, "part-origin", "origin:plane:xy", 0.0, true}, "XY Plane",
            zima::document::ConstructionDefinition::PointReference);
        construction_point_dialog->set_translation_constraint_state(
            {2, {false, false, true}}, {4.0, 5.0, 17.0});
        require(construction_point_dialog->owns_reference_owner(point_initial.id) &&
                    construction_point_dialog->owns_reference_owner(
                        point_initial.entity_id) &&
                    construction_point_dialog->owns_reference_owner(
                        point_initial.container_origin.id) &&
                    !construction_point_dialog->owns_reference_owner("part-origin"),
                "Point Properties does not recognize every identity of its own Container");
        auto* point_x = construction_point_dialog->findChild<QDoubleSpinBox*>(
            "constructionX");
        auto* point_y = construction_point_dialog->findChild<QDoubleSpinBox*>(
            "constructionY");
        auto* point_z = construction_point_dialog->findChild<QDoubleSpinBox*>(
            "constructionZ");
        require(point_x != nullptr && point_y != nullptr && point_z != nullptr &&
                    point_x->isEnabled() && point_y->isEnabled() &&
                    !point_z->isEnabled() && point_z->value() == 17.0,
                "Point Properties did not disable and solve the constrained Z axis");
        auto* construction_point_offset = qobject_cast<QDoubleSpinBox*>(
            construction_point_dialog->findChild<QTableWidget*>(
                "constructionReferenceTable")->cellWidget(0, 3));
        require(construction_point_offset != nullptr &&
                    construction_point_offset->isEnabled() &&
                    zima::ui::numeric_display_decimals(point_x) == 2 &&
                    zima::ui::numeric_display_decimals(construction_point_offset) == 2,
                "Point Properties did not apply document precision to its fields");
        std::optional<zima::document::ConstructionObject> inline_point_preview;
        construction_point_dialog->set_preview_callback(
            [&](zima::document::ConstructionObject value) {
                inline_point_preview = std::move(value);
            });
        require(construction_point_dialog->set_inline_parameter_value(
                    "x", 4.126) &&
                    std::abs(point_x->value() - 4.126) < 1.0e-9 &&
                    point_x->cleanText()==point_x->locale().toString(4.126,'f',2) &&
                    inline_point_preview.has_value() &&
                    std::abs(inline_point_preview->origin.x - 4.126) < 1.0e-9 &&
                    construction_point_dialog->set_inline_parameter_value(
                        "reference_offset:0", 12.346) &&
                    std::abs(construction_point_offset->value() - 12.346) < 1.0e-9 &&
                    construction_point_offset->cleanText()==construction_point_offset->locale().toString(12.346,'f',2) &&
                    inline_point_preview.has_value() &&
                    std::abs(inline_point_preview->references.front().offset -
                        12.346) < 1.0e-9 &&
                    !construction_point_dialog->set_inline_parameter_value(
                        "z", 99.0),
                "Inline Point dimension edit did not update the matching live "
                "exact dialog/preview value and separately rounded display");
        // Clicking a numeric value replaces it even when it already has focus.
        auto* offset_editor = construction_point_offset->findChild<QLineEdit*>();
        require(offset_editor != nullptr, "Offset has no numeric editor");
        for (const auto value : {-123.45, 98.76}) {
            construction_point_offset->setValue(value);
            const QPointF local(8, offset_editor->height() / 2);
            const QPointF global(offset_editor->mapToGlobal(local.toPoint()));
            QMouseEvent press(QEvent::MouseButtonPress, local, global,
                Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(offset_editor, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, local, global,
                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(offset_editor, &release);
            require(offset_editor->selectedText() == construction_point_offset->cleanText(),
                "Numeric click did not select the complete signed decimal value");
            QKeyEvent type(QEvent::KeyPress, Qt::Key_7, Qt::NoModifier, "7");
            QApplication::sendEvent(offset_editor, &type);
            construction_point_offset->interpretText();
            require(construction_point_offset->value() == 7.0,
                "Typing after numeric click appended to the previous value");
            QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
            QApplication::sendEvent(construction_point_offset, &up);
            require(construction_point_offset->value() ==
                    7.0 + construction_point_offset->singleStep(),
                "Numeric click changed keyboard stepping");
        }
        int numeric_dialog_accepts = 0;
        QObject::connect(construction_point_dialog, &QDialog::accepted,
            [&] { ++numeric_dialog_accepts; });
        for (const auto& locale : {QLocale::c(), QLocale(QLocale::Czech)}) {
            construction_point_offset->setLocale(locale);
            for (const auto& input : {QString("24,24"), QString("25.25")}) {
                construction_point_offset->setValue(-123.45);
                construction_point_offset->selectAll();
                for (const auto character : input) {
                    QKeyEvent key(QEvent::KeyPress, 0, Qt::NoModifier, QString(character));
                    QApplication::sendEvent(offset_editor, &key);
                    application.processEvents();
                    require(construction_point_offset->value() == -123.45,
                        "Numeric typing published an incomplete value before Enter");
                }
                QKeyEvent enter(QEvent::KeyPress,
                    input.contains(',') ? Qt::Key_Return : Qt::Key_Enter,
                    Qt::NoModifier);
                QApplication::sendEvent(offset_editor, &enter);
                application.processEvents();
                const double expected = input.contains(',') ? 24.24 : 25.25;
                require(std::abs(construction_point_offset->value() - expected) < 1e-9 &&
                        inline_point_preview &&
                        std::abs(inline_point_preview->references.front().offset - expected) < 1e-9,
                    "Enter did not commit the complete comma/dot decimal to the preview");
                require(numeric_dialog_accepts == 0 && construction_point_dialog->isVisible(),
                    "Numeric Enter accepted the entire Properties dialog");
            }
        }
        construction_point_offset->setLocale(QLocale());
        require(construction_point_dialog->set_inline_parameter_value(
                    "placement:reference_offset:0", -8.25) &&
                construction_point_offset->value() == -8.25,
            "View placement offset key did not update the live signed offset");
        construction_point_offset->setValue(17.0);
        require(construction_point_dialog->findChild<QTableWidget*>(
                    "constructionReferenceTable")->rowCount() == 2,
                "Under-constrained Point Properties did not offer the next reference");
        construction_point_dialog->set_translation_constraint_state(
            {0, {true, true, true}}, {4.0, 5.0, 17.0});
        const auto* fully_constrained_table =
            construction_point_dialog->findChild<QTableWidget*>(
                "constructionReferenceTable");
        require(fully_constrained_table->rowCount() == 2 &&
                    fully_constrained_table->item(1, 1) != nullptr,
                "Positioned Point did not offer another reference for its orientation");
        construction_point_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_point.kind == zima::document::ConstructionKind::Point &&
                    committed_point.definition ==
                        zima::document::ConstructionDefinition::PointReference &&
                    committed_point.references.size() == 2 &&
                    committed_point.references.front().owner_id == "part-origin" &&
                    committed_point.references.front().semantic_key == "origin:plane:xy" &&
                    committed_point.references.front().offset == 17.0 &&
                    committed_point.references.front().supports_offset &&
                    committed_point.references.back().owner_id == "part-origin" &&
                    committed_point.references.back().semantic_key ==
                        "origin:plane:xy" &&
                    committed_point.references.back().orientation_only &&
                    committed_point.references.back().orientation_role == "top",
                "Point Properties did not commit its selected Origin reference "
                "and automatic local XY plane orientation");

        auto point_only_rotation_initial = point_initial;
        point_only_rotation_initial.references = {
            {{}, "fixture-point", "point"}};
        point_only_rotation_initial.absolute_rotation = {11.0, 22.0, 33.0};
        point_only_rotation_initial.rotation = {91.0, 92.0, 93.0};
        auto* point_only_rotation_dialog =
            new zima::app::ConstructionPropertiesDialog(
                point_only_rotation_initial, true,
                [](zima::document::ConstructionObject) {}, &parent);
        point_only_rotation_dialog->show();
        application.processEvents();
        auto* point_only_absolute_rx =
            point_only_rotation_dialog->findChild<QDoubleSpinBox*>(
                "constructionRotationX");
        require(point_only_absolute_rx != nullptr &&
                    point_only_absolute_rx->isEnabled() &&
                    std::abs(point_only_absolute_rx->value() - 11.0) < 1.0e-9,
                "Point-only placement displayed the resolved/final rotation "
                "instead of its editable absolute rotation");
        point_only_rotation_dialog->close();
        application.processEvents();

        zima::document::ConstructionObject committed_point_frame;
        auto* point_frame_dialog = new zima::app::ConstructionPropertiesDialog(
            point_initial, false,
            [&](zima::document::ConstructionObject value) {
                committed_point_frame = std::move(value);
            }, &parent);
        point_frame_dialog->show();
        application.processEvents();
        require(point_frame_dialog->set_reference(
                    0, {{}, "fixture-point", "point"}, "Bod"),
                "Point frame dialog rejected its position point");
        point_frame_dialog->set_translation_constraint_state(
            {0, {true, true, true}}, {10.0, 20.0, 30.0});
        point_frame_dialog->set_rotation_constraint_state(
            {3, {false, false, false}});
        point_frame_dialog->set_orientation_base_rotation({11.0, 22.0, 33.0}, false);
        auto* point_frame_table = point_frame_dialog->findChild<QTableWidget*>(
            "constructionReferenceTable");
        auto* point_frame_absolute_rx = point_frame_dialog->findChild<QDoubleSpinBox*>(
            "constructionRotationX");
        auto* point_frame_absolute_ry = point_frame_dialog->findChild<QDoubleSpinBox*>(
            "constructionRotationY");
        auto* point_frame_absolute_rz = point_frame_dialog->findChild<QDoubleSpinBox*>(
            "constructionRotationZ");
        const auto point_frame_offsets =
            point_frame_dialog->findChildren<QDoubleSpinBox*>(
                QRegularExpression(QStringLiteral("constructionRotationOffset[XYZ]")));
        require(point_frame_table != nullptr && point_frame_table->rowCount() == 2 &&
                    point_frame_absolute_rx != nullptr &&
                    point_frame_absolute_rx->isEnabled() &&
                    std::ranges::none_of(point_frame_offsets,
                        [](const auto* field) { return field->isEnabled(); }),
                "Bare Point did not preserve absolute angles or offer its first plane");

        zima::document::ConstructionReference first_frame_plane{{},
            "part-origin", "origin:plane:xz", 0.0, false,
            "direction", true, true};
        require(point_frame_dialog->set_reference(
                    1, first_frame_plane, "Rovina XZ"),
                "Point frame dialog rejected its first orientation plane");
        point_frame_dialog->set_rotation_constraint_state(
            {1, {true, false, true}});
        point_frame_dialog->set_orientation_base_rotation({0.0, 0.0, 0.0}, true);
        require(point_frame_table->rowCount() == 3 &&
                    !point_frame_absolute_rx->isEnabled() &&
                    point_frame_absolute_ry != nullptr &&
                    point_frame_absolute_ry->isEnabled() &&
                    point_frame_absolute_rz != nullptr &&
                    !point_frame_absolute_rz->isEnabled() &&
                    std::ranges::count_if(point_frame_offsets,
                        [](const auto* field) { return field->isEnabled(); }) == 2,
                "Point plus one plane did not keep local RY absolute and "
                "switch only RX/RZ to correction");

        zima::document::ConstructionReference second_frame_plane{{},
            "part-origin", "origin:plane:xy", 0.0, false,
            "direction", true, true};
        require(point_frame_dialog->set_reference(
                    2, second_frame_plane, "Rovina XY"),
                "Point frame dialog rejected its second orientation plane");
        point_frame_dialog->set_rotation_constraint_state(
            {0, {true, true, true}});
        require(std::ranges::all_of(point_frame_offsets,
                    [](const auto* field) { return field->isEnabled(); }),
                "Point plus two planes did not enable fully constrained corrections");
        auto* correction_rx = point_frame_dialog->findChild<QDoubleSpinBox*>(
            "constructionRotationOffsetX");
        require(correction_rx != nullptr, "Point correction field missing");
        correction_rx->setValue(7.0);
        std::vector<zima::kernel::ViewerDimension> field_dimensions;
        const auto add_field_dimension = [&](const char* key, double value) {
            zima::kernel::ViewerDimension dimension;
            dimension.reference = {point_frame_dialog->pending_value().id, key, {}};
            dimension.value = value;
            field_dimensions.push_back(dimension);
        };
        add_field_dimension("parameter:placement:x", 10);
        add_field_dimension("parameter:placement:y", 20);
        add_field_dimension("parameter:placement:z", 30);
        add_field_dimension("parameter:placement:rotation_x", 90);
        add_field_dimension("parameter:placement:rotation_x", 7);
        point_frame_dialog->filter_parameter_dimensions(field_dimensions);
        require(field_dimensions.size() == 1 && field_dimensions.front().value == 7,
            "Point dimensions offered locked coordinates or absolute angles instead of the editable correction");
        point_frame_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_point_frame.references.size() == 3 &&
                    !committed_point_frame.references[0].orientation_only &&
                    committed_point_frame.references[1].orientation_only &&
                    committed_point_frame.references[2].orientation_only,
                "Point frame did not persist point position separately from two planes");

        int cancelled_point_commits = 0;
        auto* cancelled_point_dialog = new zima::app::ConstructionPropertiesDialog(
            committed_point, true,
            [&](zima::document::ConstructionObject) { ++cancelled_point_commits; },
            &parent);
        cancelled_point_dialog->show();
        application.processEvents();
        auto* replacement_item = cancelled_point_dialog->findChild<QTableWidget*>(
            "constructionReferenceTable")->item(0, 1);
        require(replacement_item != nullptr,
                "Edited Point Properties cannot replace its reference");
        cancelled_point_dialog->set_reference(
            0, {{}, "other-point", "point"}, "Jiný bod");
        cancelled_point_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();
        require(cancelled_point_commits == 0,
                "Cancel committed a pending Point Properties reference change");

        auto curve_initial = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Curve3D);
        zima::document::ConstructionObject committed_curve;
        auto* curve_dialog = new zima::app::ConstructionPropertiesDialog(
            curve_initial, false,
            [&](zima::document::ConstructionObject value) {
                committed_curve = std::move(value);
            }, &parent);
        auto curve_point_a = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point);
        auto curve_point_b = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point);
        curve_point_a.curve_tangent =
            zima::document::Curve3DTangentMode::PositiveX;
        curve_point_a.curve_tangent_enabled = true;
        curve_point_b.curve_tangent =
            zima::document::Curve3DTangentMode::PositiveX;
        curve_point_b.curve_tangent_enabled = true;
        curve_point_b.origin = {0.0, 0.0, 20.0};
        curve_dialog->set_curve_point(std::nullopt, curve_point_a);
        curve_dialog->set_curve_point(std::nullopt, curve_point_b);
        std::optional<std::size_t> requested_curve_axis;
        curve_dialog->set_curve_axis_request_callback(
            [&](std::size_t index) { requested_curve_axis = index; });
        curve_dialog->show();
        application.processEvents();
        auto* curve_table =
            curve_dialog->findChild<QTableWidget*>("curve3DPoints");
        require(curve_table != nullptr && curve_table->columnCount() == 10 &&
                    curve_table->rowCount() == 3 &&
                    curve_table->horizontalHeaderItem(0)->text() == "Bod" &&
                    curve_table->horizontalHeaderItem(1)->text() == "Osa směru" &&
                    curve_table->item(0, 0) != nullptr &&
                    curve_table->item(0, 1) != nullptr &&
                    qobject_cast<QComboBox*>(curve_table->cellWidget(0,1))->currentText() == "X",
                "3D Curve Properties does not expose the two reference-style "
                "Point / Direction Axis columns");
        const auto curve_row_button = [curve_table](int column) {
            auto* cell = curve_table->cellWidget(0, column);
            if (auto* button = qobject_cast<QToolButton*>(cell)) return button;
            return cell != nullptr ? cell->findChild<QToolButton*>() : nullptr;
        };
        auto* cycle_curve_axis = qobject_cast<QComboBox*>(curve_table->cellWidget(0,1));
        auto* up=curve_dialog->findChild<QPushButton*>("curve3DMovePointUp");
        auto* down=curve_dialog->findChild<QPushButton*>("curve3DMovePointDown");
        require(!curve_dialog->findChild<QPushButton*>("curve3DEditPoint") &&
            up && down && !up->isEnabled() && !down->isEnabled(),"Ordering must require explicit selection");
        curve_table->cellWidget(0,9)->findChild<QCheckBox*>()->click();
        require(!up->isEnabled()&&down->isEnabled(),"First selected point ordering bounds incorrect");
        down->click();
        require(curve_dialog->pending_value().curve_points[1].id==curve_point_a.id &&
            curve_table->cellWidget(1,9)->findChild<QCheckBox*>()->isChecked() &&
            up->isEnabled()&&!down->isEnabled(),"Ordering lost the selected point identity");
        up->click();
        require(curve_dialog->pending_value().curve_points[0].id==curve_point_a.id,
            "Moving the selected point back failed");
        curve_table->cellWidget(0,9)->findChild<QCheckBox*>()->click();
        const auto table_height=curve_table->height();
        const auto window_height=curve_dialog->height();
        curve_dialog->resize(curve_dialog->width(),window_height+80);
        application.processEvents();
        require(curve_table->height()-table_height==curve_dialog->height()-window_height,
            "Curve table does not consume added window height");
        cycle_curve_axis=qobject_cast<QComboBox*>(curve_table->cellWidget(0,1));
        require(curve_table->selectionMode()==QAbstractItemView::NoSelection&&
            curve_table->horizontalHeader()->visualIndex(9)==0&&
            curve_table->horizontalHeader()->visualIndex(6)==1&&
            curve_table->horizontalHeader()->visualIndex(7)==3&&
            curve_table->horizontalHeader()->visualIndex(8)==6,
            "Curve reference controls do not follow the shared field layout");
        auto* point_eye=curve_row_button(7);
        auto* axis_eye=curve_row_button(8);
        require(point_eye&&axis_eye,"Curve reference inspection eyes missing");
        point_eye->click();application.processEvents();
        auto inspected=curve_dialog->highlighted_reference_entries();
        require(inspected.size()==1&&inspected.front().owner_id==curve_point_a.container_origin.id&&
            inspected.front().semantic_key=="point"&&!requested_curve_axis,
            "Point inspection changed selection or highlighted the wrong geometry");
        axis_eye=curve_row_button(8);axis_eye->click();application.processEvents();
        require(curve_dialog->highlighted_reference_entries().size()==2&&!requested_curve_axis,
            "Axis inspection must remain independent of point inspection and input");
        curve_dialog->clear_reference_highlights();
        require(curve_dialog->highlighted_reference_entries().empty(),"Ending inspection left curve references highlighted");
        cycle_curve_axis=qobject_cast<QComboBox*>(curve_table->cellWidget(0,1));
        auto* direction_enabled = curve_table->cellWidget(0,4)->findChild<QCheckBox*>();
        require(cycle_curve_axis != nullptr && direction_enabled != nullptr &&
                    cycle_curve_axis->currentText() == QStringLiteral("X") && curve_table->isColumnHidden(2) &&
                    direction_enabled->isChecked(),
                "3D Curve direction row has no SWITCH and direction toggle");
        cycle_curve_axis->setCurrentIndex(1);
        application.processEvents();
        require(qobject_cast<QComboBox*>(curve_table->cellWidget(0,1))->currentText() == "Y" &&
                    curve_dialog->pending_value().curve_points[0].curve_tangent ==
                        zima::document::Curve3DTangentMode::PositiveY,
                "3D Curve X/Y/Z button did not cycle X to Y");
        auto* flip_curve_axis = curve_table->cellWidget(0,3)->findChild<QCheckBox*>();
        require(flip_curve_axis != nullptr &&
                    !flip_curve_axis->isChecked(),
                "3D Curve direction row has no distinct FLIP control");
        flip_curve_axis->click();
        application.processEvents();
        require(qobject_cast<QComboBox*>(curve_table->cellWidget(0,1))->currentText() == "Y" &&
                    curve_dialog->pending_value().curve_points[0].curve_tangent ==
                        zima::document::Curve3DTangentMode::NegativeY,
                "3D Curve FLIP did not reverse the selected tangent axis");
        direction_enabled = curve_table->cellWidget(0,4)->findChild<QCheckBox*>();
        require(direction_enabled != nullptr,
            "3D Curve direction toggle vanished after FLIP");
        direction_enabled->click();
        application.processEvents();
        cycle_curve_axis = qobject_cast<QComboBox*>(curve_table->cellWidget(0,1));
        flip_curve_axis = curve_table->cellWidget(0,3)->findChild<QCheckBox*>();
        direction_enabled = curve_table->cellWidget(0,4)->findChild<QCheckBox*>();
        require(!curve_dialog->pending_value().curve_points[0]
                        .curve_tangent_enabled &&
                    curve_dialog->pending_value().curve_points[0].curve_tangent ==
                        zima::document::Curve3DTangentMode::NegativeY,
                "3D Curve direction toggle did not preserve the disabled axis state");
        require(direction_enabled != nullptr && !direction_enabled->isChecked(),
                "3D Curve direction toggle did not present its disabled state");
        require(cycle_curve_axis != nullptr && !cycle_curve_axis->isEnabled(),
                "3D Curve SWITCH remained enabled with direction control off");
        require(flip_curve_axis != nullptr && !flip_curve_axis->isEnabled(),
                "3D Curve FLIP remained enabled with direction control off");
        direction_enabled->click();
        application.processEvents();
        emit curve_table->cellClicked(0, 1);
        require(!requested_curve_axis &&
                    curve_dialog->findChild<QPushButton*>(
                        "curve3DMovePointUp") != nullptr &&
                    curve_table->cellWidget(0,6) != nullptr,
                "3D Curve direction-axis field did not arm Viewer picking "
                "or select its Point row");
        bool curve_axis_finished_before_point_edit = false;
        bool requested_new_curve_point = false;
        curve_dialog->set_curve_axis_cycle_callback([&] {
            curve_axis_finished_before_point_edit = true;
        });
        curve_dialog->set_curve_point_edit_request_callback(
            [&](std::optional<std::size_t> index) {
                require(curve_axis_finished_before_point_edit,
                    "Point Properties opened before the old direction-axis "
                    "selection was retired");
                requested_new_curve_point = !index.has_value();
            });
        curve_dialog->set_curve_axis_active(0);
        emit curve_table->cellClicked(curve_table->rowCount()-1,0);
        require(curve_axis_finished_before_point_edit &&
                    requested_new_curve_point,
                "Opening a new Curve Point did not transfer Viewer ownership "
                "from the direction-axis field to Point Properties");
        curve_dialog->set_curve_point_tangent(
            1, zima::document::Curve3DTangentMode::PositiveZ);
        curve_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_curve.kind ==
                    zima::document::ConstructionKind::Curve3D &&
                    committed_curve.curve_points.size() == 2 &&
                    committed_curve.curve_points[0].parent_construction_id ==
                        committed_curve.id &&
                    committed_curve.curve_points[1].curve_tangent ==
                        zima::document::Curve3DTangentMode::PositiveZ &&
                    committed_curve.curve_points[0].curve_tangent_enabled &&
                    committed_curve.curve_points[1].curve_tangent_enabled,
                "3D Curve Properties did not commit ordered Points, axes and switches");

        auto sweep_initial =
            zima::document::PartDocument::create_sweep3d_container();
        auto sweep_point_a = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point);
        auto sweep_point_b = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point);
        auto sweep_point_c = zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point);
        sweep_point_a.name = "Bod A";
        sweep_point_b.name = "Bod B";
        sweep_point_c.name = "Bod C";
        sweep_point_a.origin = {0.0, 0.0, 0.0};
        sweep_point_b.origin = {0.0, 0.0, 10.0};
        sweep_point_c.origin = {0.0, 0.0, 20.0};
        for (auto* point : {&sweep_point_a, &sweep_point_b, &sweep_point_c})
            point->parent_construction_id = sweep_initial.sweep3d.path.id;
        sweep_initial.sweep3d.path.curve_points = {
            sweep_point_a, sweep_point_b, sweep_point_c};
        zima::document::HistoryContainer committed_sweep;
        auto* sweep_dialog = new zima::app::ConstructionPropertiesDialog(
            sweep_initial, false, true,
            [&](zima::document::HistoryContainer value) {
                committed_sweep = std::move(value);
            }, &parent);
        std::optional<std::size_t> edited_profile;
        sweep_dialog->set_sweep_profile_edit_request_callback([&](std::size_t index){edited_profile=index;});
        sweep_dialog->show();
        application.processEvents();
        if(sweep_dialog->width()>660)
            throw std::runtime_error("Sweep/Loft properties exceed the three-column placement width: "+
                std::to_string(sweep_dialog->width()));
        auto* thin_result=sweep_dialog->findChild<QComboBox*>("sweep3DResultType");
        auto* thin_side=sweep_dialog->findChild<QComboBox*>("sweep3DThinSide");
        auto* thin_thickness=sweep_dialog->findChild<QDoubleSpinBox*>("sweep3DThickness");
        require(thin_result && thin_side && thin_thickness && !thin_thickness->isVisible(),
            "Solid Sweep must hide the optional thickness controls");
        thin_result->setCurrentIndex(1);thin_thickness->setValue(.4);thin_side->setCurrentIndex(2);
        require(thin_thickness->isVisible() && sweep_dialog->pending_sweep_value().sweep3d.result_type==
                zima::document::ProfileResultType::Thin &&
                sweep_dialog->pending_sweep_value().sweep3d.thin_mode==zima::document::ThinMode::Symmetric &&
                sweep_dialog->pending_sweep_value().sweep3d.thickness==.4 && committed_sweep.id.empty(),
            "Thin controls must update only the pending Sweep until OK");
        thin_result->setCurrentIndex(0);

        require(sweep_dialog->windowTitle() ==
                    QStringLiteral("Vlastnosti 3D tažení") &&
                    sweep_dialog->findChild<QTableWidget*>(
                        "sweep3DProfiles") != nullptr,
                "Sweep/Loft does not reuse the 3D Curve Properties dialog with "
                "its profile table");
        auto* sweep_add_operation = sweep_dialog->findChild<QPushButton*>(
            "sweep3DAddOperation");
        auto* sweep_subtract_operation = sweep_dialog->findChild<QPushButton*>(
            "sweep3DSubtractOperation");
        require(sweep_add_operation != nullptr &&
                    sweep_subtract_operation != nullptr &&
                    sweep_add_operation->isChecked() &&
                    sweep_subtract_operation->isEnabled(),
                "Sweep/Loft does not expose the same Add/Subtract operation "
                "contract as Protrusion");
        sweep_subtract_operation->click();
        require(sweep_dialog->pending_sweep_value().combine_mode ==
                    zima::document::CombineMode::Subtract &&
                    !sweep_add_operation->isChecked() &&
                    sweep_subtract_operation->isChecked(),
                "Sweep/Loft Subtract button did not update the pending history "
                "operation");
        require(sweep_dialog->findChild<QPushButton*>("sweep3DAddProfile")==nullptr,
            "Obsolete manual profile controls remain");
        auto* stations=sweep_dialog->findChild<QTableWidget*>("sweep3DProfiles");
        require(stations->rowCount()==4,"Automatic station rows missing");
        require(qobject_cast<QPushButton*>(stations->cellWidget(1,1))->isEnabled(),"Separate segment input station disabled");
        require(stations->item(1,0)->toolTip()==QString::fromUtf8("Úsek 1 → 2.1 — konec") &&
                stations->item(2,0)->toolTip()==QString::fromUtf8("Úsek 2.2 → 3.2 — začátek"),
            "Sweep/Loft station labels lost their endpoint roles");
        qobject_cast<QPushButton*>(stations->cellWidget(2,1))->click();
        require(edited_profile==0,"Station Sketch did not open its profile");
        auto sweep_sketch=zima::sketcher::Sketch::from_serialized(sweep_dialog->sweep_profile(0)->sketch_serialized);
        static_cast<void>(sweep_sketch.add_rectangle(-2,-3,2,3));
        sweep_dialog->set_sweep_profile_sketch(0,sweep_sketch);
        const auto identity=sweep_dialog->sweep_profile(0)->id;
        auto p=sweep_point_c;p.origin={10,0,10};sweep_dialog->set_curve_point(2,p);
        auto* rounding=sweep_dialog->findChild<QCheckBox*>("curve3DRounding");
        require(rounding!=nullptr,"Rounding checkbox missing");
        rounding->setChecked(true);
        auto* corner_radius=qobject_cast<QDoubleSpinBox*>(sweep_dialog->findChild<QTableWidget*>("curve3DPoints")->cellWidget(1,5));
        require(corner_radius&&corner_radius->isEnabled(),"Internal corner_radius not editable");corner_radius->setValue(2);
        require(qobject_cast<QPushButton*>(stations->cellWidget(1,1))->isEnabled(),"Rounded input station not enabled");
        auto pending=sweep_dialog->pending_sweep_value();
        auto moved=zima::sketcher::Sketch::from_serialized(pending.sweep3d.profiles[0].sketch_serialized);
        require(pending.sweep3d.profiles[0].id==identity&&std::abs(moved.resolved_origin.x-2)<1e-9,"Output profile did not follow rounding");
        require(sweep_dialog->set_curve_point_radius(
                    pending.sweep3d.path.curve_points[1].id, 3),
            "Inline sweep radius was not accepted");
        require(sweep_dialog->pending_value().curve_points[1].curve_radius==3 &&
                corner_radius->value()==3 &&
                sweep_dialog->pending_sweep_value().sweep3d.profiles[0].id==identity,
            "Inline sweep radius lost its table value or station identity");
        require(sweep_dialog->set_curve_point_radius(
                    pending.sweep3d.path.curve_points[1].id, 2),
            "Inline sweep radius could not be restored");
        rounding->setChecked(false);
        corner_radius=qobject_cast<QDoubleSpinBox*>(sweep_dialog->findChild<QTableWidget*>("curve3DPoints")->cellWidget(1,5));
        require(!corner_radius->isEnabled()&&corner_radius->value()==0&&sweep_dialog->pending_value().curve_points[1].curve_radius==2,"Disabled corner_radius lost its stored value");
        rounding->setChecked(true);
        require(qobject_cast<QDoubleSpinBox*>(sweep_dialog->findChild<QTableWidget*>("curve3DPoints")->cellWidget(1,5))->value()==2,"Rounding toggle failed to restore corner_radius");
        require(stations->columnCount()==5 &&
                stations->item(0,3)->text()==QString::fromUtf8("Vyplňte první profil") &&
                stations->item(2,3)->text()==QString::fromUtf8("Vlastní") &&
                stations->item(3,3)->text()==QString::fromUtf8("Z bodu 2.2"),
            "Sweep table did not identify required, explicit and inherited profiles");
        auto* order_button=qobject_cast<QPushButton*>(stations->cellWidget(2,2));
        require(order_button && order_button->isEnabled() &&
                !qobject_cast<QPushButton*>(stations->cellWidget(3,2))->isEnabled(),
            "Point order must be edited on the source profile");
        std::string selected_start;
        for(bool confirm : {false,true}) {
            qobject_cast<QPushButton*>(stations->cellWidget(2,2))->click();
            application.processEvents();
            auto* order_dialog=dynamic_cast<zima::ui::PropertiesSubWindow*>(parent.findChild<QDialog*>("sweepPointOrderDialog"));
            require(order_dialog && order_dialog->isVisible() && !sweep_dialog->isVisible() &&
                    order_dialog->windowType()==Qt::SubWindow,
                "Point order did not use the shared internal properties window");
            auto* first=order_dialog->findChild<QComboBox*>("sweepFirstCorrespondencePoint");
            require(first && first->count()==5,"Rectangle correspondence vertices missing");
            first->setCurrentIndex(2);
            selected_start=first->currentData().toString().toStdString();
            require(sweep_dialog->pending_sweep_value().sweep3d.profiles[0].correspondence_start_point_id==selected_start,
                "First point selection did not update the pending preview");
            order_dialog->buttons()->button(confirm?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();
            application.sendPostedEvents(nullptr,QEvent::DeferredDelete);
            application.processEvents();
            require(sweep_dialog->isVisible() &&
                    sweep_dialog->pending_sweep_value().sweep3d.profiles[0].correspondence_start_point_id==
                        (confirm?selected_start:std::string{}),
                "Point order OK/Cancel lost its transaction or parent dialog");
        }
        sweep_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(committed_sweep.sweep3d.profiles[0].correspondence_start_point_id==selected_start,
            "Sweep did not persist the chosen first point");
        bool thin_edit_committed=false;
        auto* thin_edit=new zima::app::ConstructionPropertiesDialog(committed_sweep,true,true,
            [&](zima::document::HistoryContainer){thin_edit_committed=true;},&parent);
        thin_edit->show();application.processEvents();
        require(thin_edit->findChild<QDoubleSpinBox*>("sweep3DThickness")->value()==.4 &&
                thin_edit->findChild<QComboBox*>("sweep3DThinSide")->currentIndex()==2,
            "Editing a Sweep lost its saved thickness parameters");
        thin_edit->findChild<QComboBox*>("sweep3DResultType")->setCurrentIndex(1);
        thin_edit->findChild<QDoubleSpinBox*>("sweep3DThickness")->setValue(.8);
        thin_edit->buttons()->button(QDialogButtonBox::Cancel)->click();
        require(!thin_edit_committed && committed_sweep.sweep3d.thickness==.4,
            "Cancel committed the pending thickness change");

        require(committed_sweep.sweep3d.path.curve_rounding_enabled&&committed_sweep.sweep3d.profiles.size()==1&&committed_sweep.sweep3d.profiles[0].id==identity,
            "Sweep did not commit station profile and radii");

        // A profile clear retains stations; a point deletion removes the
        // path item and its attached profiles. Neither may commit on Cancel.
        for(const bool remove_point:{false,true}) {
            bool committed=false;
            auto* removal=new zima::app::ConstructionPropertiesDialog(committed_sweep,true,true,
                [&](auto){committed=true;},&parent);
            removal->show();application.processEvents();
            auto* rows=removal->findChild<QTableWidget*>(remove_point?"curve3DPoints":"sweep3DProfiles");
            const auto& profile=committed_sweep.sweep3d.profiles.front();
            int row=-1;
            for(int index=0;index<rows->rowCount();++index) {
                const auto value=removal->pending_sweep_value();
                if(remove_point) {
                    if(static_cast<std::size_t>(index)<value.sweep3d.path.curve_points.size()&&value.sweep3d.path.curve_points[index].id==profile.point_id)row=index;
                } else if(rows->item(index,3)&&rows->item(index,3)->text()==QString::fromUtf8("Vlastní"))row=index;
            }
            require(row>=0,"Explicit profile removal fixture missing");
            const auto count=rows->rowCount();
            auto* indicator=rows->cellWidget(row,remove_point?6:4);
            auto* remove=qobject_cast<QPushButton*>(indicator->property("_removeWidget").value<QObject*>());
            require(remove,"Shared remove control missing");
            remove->click();application.processEvents();
            const auto pending=removal->pending_sweep_value();
            require(pending.sweep3d.profiles.empty()&&
                pending.sweep3d.path.curve_points.size()==committed_sweep.sweep3d.path.curve_points.size()-(remove_point?1:0)&&
                rows->rowCount()==count-(remove_point?1:0),"Remove control changed field/list semantics");
            removal->buttons()->button(QDialogButtonBox::Cancel)->click();
            require(!committed&&committed_sweep.sweep3d.profiles.size()==1,"Removing a row committed before OK");
        }

        // CLI-created placement belongs to the Sweep; its owned path can
        // independently retain an Absolute definition with no root references.
        for (const std::size_t count : {0u, 1u, 3u}) {
            auto placed = committed_sweep;
            placed.sweep3d.path.definition =
                zima::document::ConstructionDefinition::Absolute;
            placed.placement.references.clear();
            const char* keys[] = {"origin:plane:yz", "origin:plane:xz", "origin:plane:xy"};
            for (std::size_t index = 0; index < count; ++index)
                placed.placement.references.push_back(
                    {{}, "part-origin", keys[index], 3.0 + index, true});
            const auto before = placed;
            for (const bool accept : {false, true}) {
                bool committed = false;
                auto* dialog = new zima::app::ConstructionPropertiesDialog(
                    placed, true, true, [&](auto value) {
                        committed = true; placed = std::move(value);
                    }, &parent);
                dialog->show(); application.processEvents();
                auto pending = dialog->pending_sweep_value();
                require(pending.placement.references == before.placement.references,
                    "Sweep dialog discarded CLI placement references on opening");
                if (count) {
                    auto* rows = dialog->findChild<QTableWidget*>("constructionReferenceTable");
                    auto* offset = qobject_cast<QDoubleSpinBox*>(rows->cellWidget(0, 3));
                    require(offset && offset->value() == 3, "Sweep reference offset is missing");
                    offset->setValue(4);
                    pending = dialog->pending_sweep_value();
                    require(pending.placement.references.size() == count &&
                            pending.placement.references.front().offset == 4,
                        "Sweep pending placement discarded an edited reference");
                }
                require(pending.sweep3d.path.references.empty() &&
                        pending.sweep3d.path.definition == before.sweep3d.path.definition &&
                        pending.sweep3d.path.id == before.sweep3d.path.id &&
                        pending.sweep3d.path.curve_points == before.sweep3d.path.curve_points,
                    "Sweep placement leaked into or changed its local owned path");
                dialog->buttons()->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
                require(committed == accept, "Sweep placement OK/Cancel lost its transaction");
                require(placed.placement.references.size() == count &&
                        (!count || placed.placement.references.front().offset == (accept ? 4 : 3)),
                    "Sweep confirmation discarded placement references");
            }
        }

        auto extrusion_initial =
            zima::document::PartDocument::create_extrusion_container("sketch-profile");
        int extrusion_commits = 0;
        zima::document::HistoryContainer committed_extrusion;
        auto* extrusion_dialog = new zima::app::PrimitivePropertiesDialog(
            extrusion_initial, false, false,
            [&](zima::document::HistoryContainer value) {
                ++extrusion_commits;
                committed_extrusion = std::move(value);
            }, &parent);
        extrusion_dialog->show();
        application.processEvents();
        application.processEvents();
        const int extrusion_minimum_width=std::max(extrusion_dialog->minimumWidth(),extrusion_dialog->minimumSizeHint().width());
        if(extrusion_dialog->width()!=extrusion_minimum_width)
            throw std::runtime_error("Extrusion initial width "+std::to_string(extrusion_dialog->width())+
                " exceeds mouse-resize minimum "+std::to_string(extrusion_minimum_width));
        auto* extrusion_height =
            extrusion_dialog->findChild<QDoubleSpinBox*>("extrusionHeight");
        auto* extrusion_direction =
            extrusion_dialog->findChild<QComboBox*>("extrusionDirection");
        auto* extrusion_extent =
            extrusion_dialog->findChild<QComboBox*>("extrusionExtentMode");
        auto* forward_end = extrusion_dialog->findChild<QComboBox*>(
            "extrusionForwardEndCondition");
        auto* extrusion_plane_offset = extrusion_dialog->findChild<QDoubleSpinBox*>(
            "profilePlaneOffset");
        require(extrusion_height != nullptr,
                "Extrusion dialog does not expose its height");
        require(extrusion_direction != nullptr,
                "Extrusion dialog does not expose its direction");
        require(extrusion_extent != nullptr && forward_end != nullptr &&
                    extrusion_plane_offset != nullptr,
                "Extrusion dialog does not expose its extent");
        require(!extrusion_dialog->findChildren<QDoubleSpinBox*>(
                    "primitiveTranslation").empty() &&
                    extrusion_dialog->findChild<QTableWidget*>(
                        "primitiveReferenceTable") != nullptr,
                "Extrusion dialog does not share the universal container "
                "placement UI");
        require(extrusion_dialog->findChild<QPushButton*>(
                    "containerOrientationFront") == nullptr &&
                    extrusion_dialog->findChild<QPushButton*>(
                    "containerOrientationBack") == nullptr &&
                    extrusion_dialog->findChild<QPushButton*>(
                    "containerOrientationRotate") == nullptr,
                "Extrusion Properties still exposes Sketcher camera controls");
        require(extrusion_dialog->set_reference(
                    0, {{}, "part-origin", "origin:point"}, "Počátek dílu"),
                "Extrusion Properties rejected its placement reference");
        extrusion_height->setValue(48.0);
        extrusion_plane_offset->setValue(-7.5);
        extrusion_extent->setCurrentIndex(
            extrusion_extent->findData("symmetric"));
        require(extrusion_dialog->set_inline_parameter_value(
                    "length_reverse", 31.0) &&
                    extrusion_dialog->forward_extent_length() == 31.0,
                "Symmetric reverse-side dimension did not edit the shared "
                "forward extent field");
        extrusion_height->setValue(48.0);
        int preview_updates = 0;
        zima::document::HistoryContainer extrusion_preview;
        extrusion_dialog->set_preview_callback(
            [&](const auto& value) {
                ++preview_updates;
                extrusion_preview = value;
            });
        auto* extrusion_flip = extrusion_dialog->findChild<QPushButton*>(
            "containerOrientationFlipButton");
        auto* extrusion_rotate = extrusion_dialog->findChild<QPushButton*>(
            "containerOrientationRotateButton");
        require(extrusion_flip != nullptr && extrusion_rotate != nullptr,
                "Extrusion placement orientation controls are missing");
        extrusion_plane_offset->setValue(6.25);
        extrusion_flip->click();
        extrusion_rotate->click();
        require(extrusion_preview.extrusion.profile_plane_offset == 6.25 &&
                    extrusion_preview.placement.orientation_back &&
                    extrusion_preview.placement.orientation_quarter_turns == 1,
                "Extrusion offset/FRONT/rotation changes did not reach the "
                "live preview callback");
        const int updates_before_atomic_extent = preview_updates;
        extrusion_dialog->set_profile_offset_and_forward_length(4.0, 37.0);
        require(extrusion_dialog->profile_plane_offset() == 4.0 &&
                    extrusion_dialog->forward_extent_length() == 37.0 &&
                    preview_updates == updates_before_atomic_extent + 1,
                "Extrusion two-end manipulator update did not atomically "
                "change offset and length with one preview rebuild");
        extrusion_dialog->set_profile_offset_and_forward_length(-7.5, 48.0);
        forward_end->setCurrentIndex(forward_end->findData("up_to"));
        require(!zima::app::extrusion_length_dimension_value(
                    extrusion_preview.extrusion, false) &&
                    !extrusion_height->isVisible(),
                "Up-to still exposes its stored fallback length as an active "
                "numeric dimension");
        auto dimension_policy = extrusion_preview.extrusion;
        dimension_policy.end_condition_forward =
            zima::document::EndCondition::Length;
        dimension_policy.extent_mode =
            zima::document::ProfileExtentMode::OneSide;
        dimension_policy.length_forward = 0.0;
        require(!zima::app::extrusion_length_dimension_value(
                    dimension_policy, false),
                "A zero Container Properties value still created a dimension");
        dimension_policy.length_forward = 25.0;
        dimension_policy.extent_mode =
            zima::document::ProfileExtentMode::Symmetric;
        require(zima::app::extrusion_length_dimension_value(
                    dimension_policy, false) == 25.0 &&
                    zima::app::extrusion_length_dimension_value(
                        dimension_policy, true) == 25.0,
                "Symmetric Container Properties dimensions do not share the "
                "active forward value");
        dimension_policy.extent =
            zima::document::ExtrusionExtent::ThroughAll;
        require(!zima::app::extrusion_length_dimension_value(
                    dimension_policy, false) &&
                    !zima::app::extrusion_length_dimension_value(
                        dimension_policy, true) &&
                    !zima::app::extrusion_profile_offset_dimension_value(
                        dimension_policy),
                "Through-all still exposes a stored fallback length as an "
                "active numeric dimension");
        dimension_policy.extent = zima::document::ExtrusionExtent::Blind;
        dimension_policy.extent_mode =
            zima::document::ProfileExtentMode::TwoSides;
        dimension_policy.length_reverse = 12.0;
        dimension_policy.end_condition_reverse =
            zima::document::EndCondition::UpTo;
        require(!zima::app::extrusion_length_dimension_value(
                    dimension_policy, true) &&
                    !zima::app::extrusion_profile_offset_dimension_value(
                        dimension_policy),
                "Two-sided Up-to still exposes its reverse fallback length");
        dimension_policy.extent_mode =
            zima::document::ProfileExtentMode::OneSide;
        dimension_policy.end_condition_forward =
            zima::document::EndCondition::UpTo;
        dimension_policy.profile_plane_offset = 17.552;
        require(!zima::app::extrusion_profile_offset_dimension_value(
                    dimension_policy),
                "Up-to still exposes the stored axial profile offset");
        int target_requests = 0;
        int target_highlight_updates = 0;
        extrusion_dialog->set_extrusion_target_request(
            [&] { ++target_requests; });
        extrusion_dialog->set_reference_highlights_changed_callback(
            [&] { ++target_highlight_updates; });
        extrusion_dialog->set_extrusion_target(
            {"datum-plane", "plane", {}}, {0.0, 0.0, 30.0}, {0.0, 0.0, 1.0});
        auto* forward_target = extrusion_dialog->findChild<QLineEdit*>(
            "extrusionForwardEndTarget");
        auto* clear_forward_target = extrusion_dialog->findChild<QAction*>(
            "extrusionForwardEndTargetClear");
        require(forward_target != nullptr && clear_forward_target != nullptr &&
                    clear_forward_target->isEnabled(),
                "Up-to target does not expose its reference field and clear action");
        forward_end->setCurrentIndex(forward_end->findData("length"));
        forward_end->setCurrentIndex(forward_end->findData("up_to"));
        require(target_requests == 1 &&
                    forward_target->styleSheet().contains("#00D1FF"),
                "Selecting Up-to in the end-condition menu did not immediately "
                "arm its exact target field");
        QMouseEvent replace_target(
            QEvent::MouseButtonPress, QPointF(8.0, 8.0),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(forward_target, &replace_target);
        require(target_requests == 2 &&
                    forward_target->styleSheet().contains("#00D1FF") &&
                    extrusion_dialog->highlighted_reference_entries().empty(),
                "Clicking populated Up-to text did not arm one-shot "
                "replacement independently of inspection");
        auto* forward_target_eye = extrusion_dialog->findChild<QToolButton*>(
            "extrusionForwardTargetInspection");
        require(forward_target_eye != nullptr && forward_target_eye->isEnabled(),
                "Populated Up-to reference has no independent inspection eye");
        forward_target_eye->click();
        const auto highlighted_targets =
            extrusion_dialog->highlighted_reference_entries();
        require(target_highlight_updates == 1 &&
                    forward_target->styleSheet().contains("#4DD811") &&
                    std::any_of(highlighted_targets.begin(),
                        highlighted_targets.end(), [](const auto& reference) {
                            return reference.owner_id == "datum-plane" &&
                                reference.semantic_key == "plane";
                        }),
                "Up-to inspection eye did not highlight the exact stored "
                "target independently of input ownership");
        clear_forward_target->trigger();
        require(forward_target->text().isEmpty() &&
                    !clear_forward_target->isEnabled() &&
                    extrusion_preview.extrusion.end_targets_forward.empty(),
                "Up-to context action did not clear its stored target");
        QMouseEvent request_target(
            QEvent::MouseButtonPress, QPointF(8.0, 8.0),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(forward_target, &request_target);
        require(target_requests == 3 &&
                    forward_target->styleSheet().contains("#00D1FF") &&
                    !forward_target->styleSheet().contains("#4DD811"),
                "Clicking an empty Up-to field did not arm explicit face picking");
        extrusion_dialog->set_extrusion_target(
            {"datum-plane", "plane", {}}, {0.0, 0.0, 30.0}, {0.0, 0.0, 1.0});
        extrusion_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(extrusion_commits == 1 &&
                    committed_extrusion.feature_kind ==
                        zima::document::FeatureKind::Extrusion &&
                    committed_extrusion.extrusion.sketch_id == "sketch-profile" &&
                    committed_extrusion.extrusion.length_forward == 48.0 &&
                    committed_extrusion.extrusion.length_reverse == 48.0 &&
                    committed_extrusion.extrusion.profile_plane_offset == -7.5 &&
                    committed_extrusion.extrusion.extent_mode ==
                        zima::document::ProfileExtentMode::Symmetric &&
                    committed_extrusion.extrusion.end_condition_forward ==
                        zima::document::EndCondition::UpTo &&
                    !committed_extrusion.extrusion.end_targets_forward.empty() &&
                    committed_extrusion.extrusion.end_targets_forward.front()
                        .reference.owner_id == "datum-plane" &&
                    committed_extrusion.placement.references.size() == 1 &&
                    committed_extrusion.placement.references[0].owner_id ==
                        "part-origin" &&
                    preview_updates >= 2,
                "Extrusion Properties did not preserve its Sketch or height");

        int profile_completion_commits = 0;
        auto* completed_profile_dialog =
            new zima::app::PrimitivePropertiesDialog(
                committed_extrusion, true, false,
                [&](zima::document::HistoryContainer) {
                    ++profile_completion_commits;
                }, &parent);
        completed_profile_dialog->set_commit_required(true);
        completed_profile_dialog->show();
        application.processEvents();
        completed_profile_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(profile_completion_commits == 1,
                "Unchanged Extrusion parameters skipped calculation after its "
                "owned Sketch profile changed");

        int unchanged_profile_commits = 0;
        auto* unchanged_profile_dialog =
            new zima::app::PrimitivePropertiesDialog(
                committed_extrusion, true, false,
                [&](zima::document::HistoryContainer) {
                    ++unchanged_profile_commits;
                }, &parent);
        unchanged_profile_dialog->show();
        application.processEvents();
        unchanged_profile_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(unchanged_profile_commits == 0,
                "Unchanged Extrusion Properties requested a calculation");

        auto revolution_initial =
            zima::document::PartDocument::create_revolution_container(
                "sketch-revolution");
        int revolution_commits = 0;
        zima::document::HistoryContainer committed_revolution;
        auto* revolution_dialog = new zima::app::PrimitivePropertiesDialog(
            revolution_initial, false, false,
            [&](zima::document::HistoryContainer value) {
                ++revolution_commits;
                committed_revolution = std::move(value);
            }, &parent);
        revolution_dialog->show();
        application.processEvents();
        application.processEvents();
        require(revolution_dialog->width()==std::max(revolution_dialog->minimumWidth(),revolution_dialog->minimumSizeHint().width()),
            "Revolution initial width exceeds its mouse-resize minimum");
        auto* revolution_axis_hint =
            revolution_dialog->findChild<QLabel*>("revolutionAxisHint");
        auto* revolution_angle =
            revolution_dialog->findChild<QDoubleSpinBox*>("revolutionAngle");
        auto* revolution_plane_offset =
            revolution_dialog->findChild<QDoubleSpinBox*>("profilePlaneOffset");
        require(revolution_axis_hint != nullptr &&
                    revolution_axis_hint->text().contains(
                        QStringLiteral("konstrukční osa")) &&
                    revolution_angle != nullptr &&
                    revolution_plane_offset != nullptr,
                "Revolution dialog does not explain its Sketch centerline axis");
        require(revolution_dialog->set_inline_parameter_value("angle", 210.0) &&
                    revolution_angle->value() == 210.0,
                "Inline Revolution angle edit did not reach the live angle field");
        require(!revolution_dialog->findChildren<QDoubleSpinBox*>(
                    "primitiveTranslation").empty() &&
                    revolution_dialog->findChild<QTableWidget*>(
                        "primitiveReferenceTable") != nullptr,
                "Revolution dialog does not share the universal container "
                "placement UI");
        require(revolution_dialog->set_reference(
                    0, {{}, "part-origin", "origin:point"}, "Počátek dílu"),
                "Revolution Properties rejected its placement reference");
        revolution_angle->setValue(225.0);
        revolution_plane_offset->setValue(12.25);
        revolution_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(revolution_commits == 1 &&
                    committed_revolution.feature_kind ==
                        zima::document::FeatureKind::Revolution &&
                    committed_revolution.revolution.sketch_id ==
                        "sketch-revolution" &&
                    committed_revolution.revolution.axis_segment_id.empty() &&
                    committed_revolution.revolution.angle_degrees == 225.0 &&
                    committed_revolution.revolution.profile_plane_offset == 12.25 &&
                    committed_revolution.placement.references.size() == 1 &&
                    committed_revolution.placement.references[0].owner_id ==
                        "part-origin",
                "Revolution Properties did not preserve exact parameters or "
                "its universal placement reference");

        zima::kernel::BodyResult component_body;
        auto component = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Komponenta", "source-part", "source.prtz", component_body);
        const std::string source_id = component.source_document_id;
        int component_commits = 0;
        zima::assembly::PartOccurrence committed_component;
        auto* component_dialog = new zima::app::ComponentPropertiesDialog(
            component,
            [&](zima::assembly::PartOccurrence value) {
                ++component_commits;
                committed_component = std::move(value);
            }, &parent);
        component_dialog->show();
        application.processEvents();
        require(component_dialog->windowTitle() == QStringLiteral("Vlastnosti dílu"), "Part properties title is incorrect");
        const auto component_translations =
            component_dialog->findChildren<QDoubleSpinBox*>("componentTranslation");
        require(component_translations.size() == 3,
                "Component Properties does not expose Assembly-owned placement");
        component_translations.front()->setValue(88.0);
        component_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(component_commits == 1 && committed_component.placement.x == 88.0 &&
                    committed_component.source_document_id == source_id,
                "Component Properties changed source ownership or lost placement");

        auto subassembly = component;
        subassembly.source_kind = zima::assembly::ComponentSourceKind::Assembly;
        auto* assembly_properties = new zima::app::ComponentPropertiesDialog(subassembly, [](auto) {}, &parent);
        require(assembly_properties->windowTitle() == QStringLiteral("Vlastnosti sestavy"), "Assembly properties title is incorrect");
        delete assembly_properties;
        auto* axis_dialog = new zima::app::ComponentPropertiesDialog(component, [](auto) {}, &parent);
        const auto axis_reference = zima::assembly::MateReference{zima::assembly::MateReferenceKind::Axis,
            zima::assembly::InstancePath{}.child(component.occurrence_id), "part:origin", "origin:axis:z"};
        axis_dialog->set_placement_reference(0, true, axis_reference, "Osa");
        auto target_axis = axis_reference; target_axis.instance_path = {}; target_axis.owner_id = "assembly:origin";
        axis_dialog->set_placement_reference(0, false, target_axis, "Osa");
        require(axis_dialog->placement_references()[0].mate_type == zima::assembly::MateKind::AxisCoincident,
            "Axis picks retained the default Plane mate type");
        auto* axis_types = qobject_cast<QComboBox*>(axis_dialog->findChild<QTableWidget*>("componentPlacementTable")->cellWidget(0,3));
        require(axis_types && axis_types->count() == 1, "Axis row must offer only coaxiality");
        const zima::assembly::ComponentPlacement solved{12,13,14,0,0,25};
        axis_dialog->set_solved_placement(solved, {2, {false,false,true,false,false,true}});
        const auto axis_translations = axis_dialog->findChildren<QDoubleSpinBox*>("componentTranslation");
        const auto axis_rotations = axis_dialog->findChildren<QDoubleSpinBox*>("componentRotation");
        require(!axis_translations[0]->isEnabled() && !axis_translations[1]->isEnabled() && axis_translations[2]->isEnabled() &&
            !axis_rotations[0]->isEnabled() && !axis_rotations[1]->isEnabled() && axis_rotations[2]->isEnabled() &&
            axis_translations[0]->value() == 12 && axis_rotations[2]->value() == 25,
            "Component fields do not reflect solved coordinates and remaining motion");
        auto point_reference = axis_reference; point_reference.kind = zima::assembly::MateReferenceKind::Point;
        point_reference.semantic_key = "origin:point";
        axis_dialog->set_placement_reference(0, true, point_reference, "Bod");
        require(axis_dialog->placement_references()[0].mate_type == zima::assembly::MateKind::PointCoincident &&
            axis_dialog->placement_references()[0].target_reference==target_axis &&
            axis_dialog->placement_references()[0].offset_locked && axis_dialog->placement_references()[0].offset==0.,
            "Replacing Axis by Point lost its compatible support axis");
        auto face_reference=axis_reference;
        face_reference.kind=zima::assembly::MateReferenceKind::Face;
        face_reference.semantic_key="origin:xy";
        axis_dialog->set_placement_reference(0,true,face_reference,"XY");
        require(axis_dialog->placement_references()[0].mate_type==zima::assembly::MateKind::PlaneCoincident &&
            axis_dialog->placement_references()[0].target_reference.owner_id.empty(),
            "Replacing Point by Plane retained an incompatible axis or mate type");
        delete axis_dialog;
        auto malformed = component;
        malformed.placement_references.push_back({zima::assembly::MateKind::PlaneCoincident, axis_reference, target_axis});
        auto* corrected_dialog = new zima::app::ComponentPropertiesDialog(malformed, [](auto) {}, &parent);
        require(corrected_dialog->placement_references()[0].mate_type == zima::assembly::MateKind::AxisCoincident &&
            malformed.placement_references[0].mate_type == zima::assembly::MateKind::PlaneCoincident,
            "Opening pending axis properties failed to match geometry or mutated the source");
        delete corrected_dialog;

        // Embedded placement-reference table (redesign matching Python's
        // AssemblyComponentPropertiesDialog): the dialog itself requests
        // viewer picks per row/side and stores committed rows in
        // placement_references(), which submit() persists onto the
        // committed PartOccurrence.
        std::vector<std::pair<std::size_t, bool>> placement_reference_requests;
        int placement_component_commits = 0;
        zima::assembly::PartOccurrence committed_placement_component;
        auto* placement_dialog = new zima::app::ComponentPropertiesDialog(
            component,
            [&](zima::assembly::PartOccurrence value) {
                ++placement_component_commits;
                committed_placement_component = std::move(value);
            }, &parent);
        placement_dialog->set_reference_request_callback(
            [&](std::size_t index, bool component_side) {
                placement_reference_requests.emplace_back(index, component_side);
            });
        placement_dialog->show();
        application.processEvents();
        require(placement_dialog->placement_references().empty(),
                "New Component Properties dialog started with stale placement references");
        placement_dialog->set_placement_reference(0, true,
            {zima::assembly::MateReferenceKind::Face,
             zima::assembly::InstancePath{}.child("dependent"), "box-a", "z_min"},
            "Plocha");
        placement_dialog->set_placement_reference(0, false,
            {zima::assembly::MateReferenceKind::Face,
             zima::assembly::InstancePath{}.child("prerequisite"), "box-b", "z_max"},
            "Plocha");
        require(placement_dialog->placement_references().size() == 1 &&
                    placement_dialog->placement_references()[0].component_reference
                            .owner_id == "box-a" &&
                    placement_dialog->placement_references()[0].target_reference
                            .owner_id == "box-b",
                "Component Properties did not store the picked placement-reference row");
        auto* mate_table = placement_dialog->findChild<QTableWidget*>(
            "componentPlacementTable");
        require(mate_table != nullptr &&
                    mate_table->selectionMode() == QAbstractItemView::NoSelection,
                "Assembly reference table still relies on table selection styling");
        placement_reference_requests.clear();
        emit mate_table->cellClicked(0, 1);
        require(placement_reference_requests ==
                    std::vector<std::pair<std::size_t, bool>>{{0, true}},
                "Clicking a populated assembly reference did not request replacement");
        placement_dialog->set_active_reference_cell(0, true);
        auto* component_reference_item =
            dynamic_cast<zima::ui::ReferenceCellItem*>(mate_table->item(0, 1));
        auto* target_reference_item =
            dynamic_cast<zima::ui::ReferenceCellItem*>(mate_table->item(0, 2));
        require(component_reference_item != nullptr &&
                    target_reference_item != nullptr &&
                    component_reference_item->is_active_input() &&
                    !target_reference_item->is_active_input() &&
                    mate_table->selectedItems().empty(),
                "Assembly active field leaked its green state into another cell");
        auto* component_eye_cell = mate_table->cellWidget(0, 7);
        auto* component_eye = component_eye_cell == nullptr
            ? nullptr : component_eye_cell->findChild<QToolButton*>();
        require(component_eye != nullptr && component_eye->isEnabled(),
                "Assembly component-side reference has no inspection eye");
        component_eye->click();
        require(component_reference_item->is_active_input() &&
                    component_reference_item->is_inspected() &&
                    !target_reference_item->is_inspected() &&
                    placement_dialog->highlighted_references().size() == 1,
                "Assembly inspection state coloured a different reference cell");
        placement_dialog->set_active_reference_cell(std::nullopt);
        placement_dialog->clear_reference_highlights();
        auto* limits_cell = mate_table == nullptr
            ? nullptr : mate_table->cellWidget(0, 6);
        auto* limits_button = limits_cell == nullptr
            ? nullptr : limits_cell->findChild<QToolButton*>();
        require(limits_button != nullptr && limits_button->isEnabled(),
                "Mate row does not expose its end-of-row limits icon");
        limits_button->click();
        application.processEvents();
        auto* limits_dialog = parent.findChild<QDialog*>("mateLimitsDialog");
        require(limits_dialog != nullptr &&
                    limits_dialog->windowFlags().testFlag(Qt::SubWindow),
                "Mate limits did not open as an internal Properties SubWindow");
        auto* mate_lower_enabled =
            limits_dialog->findChild<QCheckBox*>("mateLowerEnabled");
        auto* mate_upper_enabled =
            limits_dialog->findChild<QCheckBox*>("mateUpperEnabled");
        auto* lower =
            limits_dialog->findChild<QDoubleSpinBox*>("mateLowerLimit");
        auto* upper =
            limits_dialog->findChild<QDoubleSpinBox*>("mateUpperLimit");
        auto* current =
            limits_dialog->findChild<QDoubleSpinBox*>("mateCurrentValue");
        require(mate_lower_enabled && mate_upper_enabled && lower && upper && current &&
                    current->isReadOnly() && current->value() == 0.0,
                "Mate limits window does not show current/lower/upper values");
        mate_lower_enabled->setChecked(true);
        mate_upper_enabled->setChecked(true);
        lower->setValue(-5.0);
        upper->setValue(10.0);
        auto* limits_properties = dynamic_cast<zima::ui::PropertiesSubWindow*>(
            limits_dialog);
        require(limits_properties != nullptr,
                "Mate limits window does not use the shared Properties contract");
        limits_properties->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(placement_dialog->placement_references()[0].lower_limit == -5.0 &&
                    placement_dialog->placement_references()[0].upper_limit == 10.0,
                "Mate limits were not written back into their mate row");
        placement_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(placement_component_commits == 1 &&
                    committed_placement_component.placement_references.size() == 1 &&
                    committed_placement_component.placement_references[0].mate_type ==
                        zima::assembly::MateKind::PlaneCoincident &&
                    committed_placement_component.placement_references[0].lower_limit ==
                        -5.0 &&
                    committed_placement_component.placement_references[0].upper_limit ==
                        10.0,
                "Component Properties did not persist its embedded placement "
                "reference onto the committed occurrence");

        // A row with only one side picked is transient (not yet a valid
        // constraint) and must be discarded on commit rather than persisted
        // half-filled, matching Python's row-cap/discard-incomplete behavior.
        auto* partial_dialog = new zima::app::ComponentPropertiesDialog(
            component, [](zima::assembly::PartOccurrence) {}, &parent);
        partial_dialog->show();
        application.processEvents();
        partial_dialog->set_placement_reference(0, true,
            {zima::assembly::MateReferenceKind::Face,
             zima::assembly::InstancePath{}.child("dependent"), "box-a", "z_min"},
            "Plocha");
        require(partial_dialog->placement_references().size() == 1,
                "Partial placement-reference row was not tracked while incomplete");
        zima::assembly::PartOccurrence committed_partial_component;
        int partial_component_commits = 0;
        auto* partial_dialog_committing = new zima::app::ComponentPropertiesDialog(
            component,
            [&](zima::assembly::PartOccurrence value) {
                ++partial_component_commits;
                committed_partial_component = std::move(value);
            }, &parent);
        partial_dialog_committing->show();
        application.processEvents();
        partial_dialog_committing->set_placement_reference(0, true,
            {zima::assembly::MateReferenceKind::Face,
             zima::assembly::InstancePath{}.child("dependent"), "box-a", "z_min"},
            "Plocha");
        partial_dialog_committing->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        require(partial_component_commits == 1 &&
                    committed_partial_component.placement_references.empty(),
                "Component Properties persisted an incomplete (one-sided) "
                "placement-reference row");
        partial_dialog->close();

        auto sketch = zima::sketcher::Sketch::create_default();
        zima::document::Placement sketch_placement;
        int sketch_commits = 0;
        bool sketch_entry_requested = true;
        zima::kernel::ViewerReferenceGeometry sketch_reference_geometry;
        sketch_reference_geometry.vertices = {{0,0,0},{10,0,0},{0,0,10}};
        sketch_reference_geometry.triangles = {0,1,2};
        sketch_reference_geometry.triangle_references = {{"source-plane","plane",{}}};
        auto* sketch_dialog = new zima::app::SketchPropertiesDialog(
            sketch, sketch_placement, false, {},
            [&](zima::sketcher::Sketch committed,
                zima::document::Placement committed_placement,
                bool enter_sketch) {
                ++sketch_commits;
                sketch = std::move(committed);
                sketch_placement = std::move(committed_placement);
                sketch_entry_requested = enter_sketch;
            }, &parent);
        sketch_dialog->set_reference_geometry(sketch_reference_geometry);
        sketch_dialog->show();
        require(sketch_dialog->windowFlags().testFlag(Qt::SubWindow),
                "Sketch Properties is not an internal SubWindow");
        auto* sketch_offset =
            sketch_dialog->findChild<QDoubleSpinBox*>("sketchPlaneOffset");
        require(sketch_offset != nullptr,
                "Sketch Properties does not expose its plane offset");
        require(sketch_dialog->findChild<QTableWidget*>("sketchReferenceTable") != nullptr,
                "Sketch Properties does not reuse container placement UI");
        auto* sketch_reference_table =
            sketch_dialog->findChild<QTableWidget*>("sketchReferenceTable");
        require(sketch_reference_table->horizontalHeader()->sectionSize(1) >
                    sketch_reference_table->horizontalHeader()->sectionSize(2),
                "Offset column still steals space from placement reference text");
        auto* sketch_dof_label = sketch_dialog->findChild<QLabel*>(
            "containerPlacementDofLabel");
        bool status_row_found=false;
        auto* sketch_status=sketch_dialog->findChild<QLabel*>("containerPlacementStatusLabel");
        for(int index=0;index<sketch_dialog->content_layout()->count();++index)
            if(auto* row=sketch_dialog->content_layout()->itemAt(index)->layout())
                if(row->indexOf(sketch_dof_label)>=0&&row->indexOf(sketch_status)>=0)status_row_found=true;
        require(sketch_dof_label != nullptr && sketch_dof_label->isVisible() &&
                    status_row_found,
                "Sketch placement DOF label is floating outside the dialog layout");
        require(sketch_dialog->set_reference(0,
                    {{}, "source-plane", "plane", 0.0, true},
                    "První rovina"),
                "Sketch Properties rejected its first planar reference");
        auto* sketch_plane = sketch_dialog->findChild<QComboBox*>("sketchPlane");
        require(sketch_plane != nullptr &&
                    sketch_plane->currentData() == QStringLiteral("auto") &&
                    sketch_plane->currentData(Qt::UserRole + 1).toInt() == static_cast<int>(
                        zima::sketcher::SketchPlane::XY) &&
                    sketch_plane->currentText().contains(QStringLiteral("První rovina")),
                "First planar reference did not become the Sketch work plane");
        auto* sketch_front = sketch_dialog->findChild<QPushButton*>(
            "containerOrientationFront");
        auto* sketch_back = sketch_dialog->findChild<QPushButton*>(
            "containerOrientationBack");
        auto* sketch_rotate = sketch_dialog->findChild<QPushButton*>(
            "containerOrientationRotate");
        require(sketch_front == nullptr && sketch_back == nullptr &&
                    sketch_rotate == nullptr,
                "Sketch Properties still exposes Sketcher camera controls");
        auto* container_flip = sketch_dialog->findChild<QPushButton*>(
            "containerOrientationFlipButton");
        auto* container_rotate = sketch_dialog->findChild<QPushButton*>(
            "containerOrientationRotateButton");
        require(container_flip != nullptr && container_rotate != nullptr &&
                    container_flip->text() == QStringLiteral("PŘEDNÍ") &&
                    container_rotate->text().contains(QStringLiteral("0°")),
                "Shared placement FRONT/rotation controls are missing");
        container_flip->click();
        container_rotate->click();
        sketch_offset->setValue(12.5);
        sketch_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(sketch_commits == 1 && sketch.plane_offset == 12.5 &&
                    sketch.plane == zima::sketcher::SketchPlane::XY &&
                    !sketch_placement.references.empty() &&
                    sketch_placement.references.front().owner_id == "source-plane" &&
                    sketch_placement.orientation_back &&
                    sketch_placement.orientation_quarter_turns == 1 &&
                    !sketch_entry_requested,
                "Sketch Properties OK committed incorrectly or entered Sketcher");
        application.processEvents();

        bool explicit_sketch_entry_requested = false;
        auto* sketch_entry_dialog = new zima::app::SketchPropertiesDialog(
            sketch, sketch_placement, true, {},
            [&](zima::sketcher::Sketch,
                zima::document::Placement, bool enter_sketch) {
                explicit_sketch_entry_requested = enter_sketch;
            }, &parent);
        sketch_entry_dialog->set_reference_geometry(sketch_reference_geometry);
        sketch_entry_dialog->show();
        application.processEvents();
        auto* open_sketch_button = sketch_entry_dialog->findChild<QPushButton*>(
            "sketchOpenButton");
        require(open_sketch_button != nullptr,
                "Sketch Properties does not expose its Sketcher entry action");
        open_sketch_button->click();
        require(explicit_sketch_entry_requested,
                "SKETCH did not request entry into Sketcher");
        application.processEvents();

        auto initial_text = zima::sketcher::Sketch::create_text();
        initial_text.value = "O";
        int text_commits = 0;
        zima::sketcher::SketchText committed_text;
        for(const auto value:{"abc", "ZIMA-Engineering", "Příliš žluťoučký", "Horní\nDolní"})for(bool y_up:{false,true})for(int alignment=0;alignment<3;++alignment) {
            zima::sketcher::SketchText text;text.value=value;text.anchor_x=12;text.anchor_y=25;text.height=3;
            text.vertical=static_cast<zima::sketcher::TextVerticalAlignment>(alignment);
            zima::app::rebuild_sketch_text_contours(text,y_up);
            double low=1e30,high=-1e30;
            for(const auto& contour:text.contours)for(const auto& point:contour){low=std::min(low,point[1]);high=std::max(high,point[1]);}
            const double anchor=text.vertical==zima::sketcher::TextVerticalAlignment::Middle?(low+high)/2:
                text.vertical==zima::sketcher::TextVerticalAlignment::Top?(y_up?high:low):(y_up?low:high);
            require(std::abs(anchor-text.anchor_y)<1e-7,"Text ink alignment drifted from its anchor");
        }
        // Independent comparison against the previous Qt font path. Native
        // outlines may have different tessellation but must retain typography.
        const int font_id=QFontDatabase::addApplicationFont(QStringLiteral(":/zima/fonts/osifont-lgpl3fe.ttf"));
        const auto families=QFontDatabase::applicationFontFamilies(font_id);require(!families.empty(),"Bundled font unavailable for text oracle");
        QFont oracle_font(families.front());oracle_font.setPixelSize(1000);const QFontMetricsF oracle_metrics(oracle_font);
        for(const auto& value:{QStringLiteral("H"),QStringLiteral("AV"),QStringLiteral("H H"),QStringLiteral("H\nH"),QStringLiteral("Žluťoučký kůň"),QStringLiteral("0")}) {
            QPainterPath oracle;const auto lines=value.split('\n');for(qsizetype i=0;i<lines.size();++i)oracle.addText(QPointF(0,i*oracle_metrics.lineSpacing()),oracle_font,lines[i]);
            const auto expected=oracle.boundingRect();const double scale=10./oracle_metrics.capHeight();
            auto native=zima::sketcher::Sketch::create_text();native.value=value.toStdString();native.height=10;zima::app::rebuild_sketch_text_contours(native);
            double left=1e30,bottom=1e30,right=-1e30,top=-1e30;for(const auto& c:native.contours)for(const auto& p:c){left=std::min(left,p[0]);bottom=std::min(bottom,p[1]);right=std::max(right,p[0]);top=std::max(top,p[1]);}
            std::cout<<"Text oracle "<<value.toStdString()<<": native "<<right-left<<", "<<top-bottom<<" Qt "<<expected.width()*scale<<", "<<expected.height()*scale<<"\n";
            require(std::abs((right-left)-expected.width()*scale)<.03 && std::abs((top-bottom)-expected.height()*scale)<.03,"Native text metrics diverged from the existing Qt font geometry");
        }
        for(bool template_coordinates:{false,true})for(bool mirrored:{false,true}) {
            auto initial=initial_text;initial.value="ZIMA-Engineering";initial.flipped=mirrored!=template_coordinates;initial.angle_degrees=17;
            zima::app::rebuild_sketch_text_contours(initial,true);
            std::optional<zima::sketcher::SketchText> saved;
            auto* props=new zima::app::SketchTextPropertiesDialog(initial,std::array{initial.anchor_x,initial.anchor_y},
                [](const auto&){},[&](auto text){saved=std::move(text);},&parent,true,false,std::nullopt,false,template_coordinates);
            require(props->findChild<QCheckBox*>("sketchTextFlipped")->isChecked()==mirrored,"Text flip exposes the template coordinate reflection");
            props->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            require(saved&&saved->flipped==initial.flipped&&saved->contours==initial.contours,"Opening and accepting Text mirrored existing geometry");
            saved.reset();props=new zima::app::SketchTextPropertiesDialog(initial,std::array{initial.anchor_x,initial.anchor_y},
                [](const auto&){},[&](auto text){saved=std::move(text);},&parent,true,false,std::nullopt,false,template_coordinates);
            props->findChild<QCheckBox*>("sketchTextFlipped")->setChecked(!mirrored);props->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            require(saved&&saved->flipped!=initial.flipped&&saved->contours!=initial.contours,"Explicit Text flip no longer mirrors text");
        }
        auto* text_dialog = new zima::app::SketchTextPropertiesDialog(
            initial_text, std::array{5.0, 7.0},
            [](const std::optional<zima::sketcher::SketchText>&) {},
            [&](zima::sketcher::SketchText value) {
                ++text_commits;
                committed_text = std::move(value);
            }, &parent);
        text_dialog->show();
        application.processEvents();
        auto* text_value =
            text_dialog->findChild<QPlainTextEdit*>("sketchTextValue");
        require(text_value && text_value->toPlainText() == QStringLiteral("O") &&
                    text_dialog->windowFlags().testFlag(Qt::SubWindow),
                "Editable Sketch Text did not reopen as a semantic internal dialog");
        auto* text_mode=text_dialog->findChild<QComboBox*>("sketchTextMode");
        require(text_mode && text_mode->currentData().toBool(),"Text modeling mode missing");
        text_mode->setCurrentIndex(0);
        text_value->setPlainText(QStringLiteral("OI"));
        text_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        application.processEvents();
        double text_min_y = std::numeric_limits<double>::infinity();
        double text_max_y = -std::numeric_limits<double>::infinity();
        for (const auto& contour : committed_text.contours) {
            for (const auto& point : contour) {
                text_min_y = std::min(text_min_y, point[1]);
                text_max_y = std::max(text_max_y, point[1]);
            }
        }
        require(text_commits == 1 && !committed_text.modeling_geometry && committed_text.value == "OI" &&
                    !committed_text.contours.empty() &&
                    text_min_y < committed_text.anchor_y &&
                    text_max_y <= committed_text.anchor_y + 1.0e-6,
                "Sketch Text OK did not retain upright bottom-aligned profile contours");

        auto* cancel_text_dialog = new zima::app::SketchTextPropertiesDialog(
            committed_text, std::nullopt,
            [](const std::optional<zima::sketcher::SketchText>&) {},
            [&](zima::sketcher::SketchText) { ++text_commits; }, &parent);
        cancel_text_dialog->show();
        application.processEvents();
        cancel_text_dialog->findChild<QPlainTextEdit*>("sketchTextValue")
            ->setPlainText(QStringLiteral("discarded"));
        cancel_text_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();
        application.processEvents();
        require(text_commits == 1,
                "Cancel committed an edited semantic Sketch Text");

        zima::sketcher::SketchDimension dimension{
            "dimension", zima::sketcher::DimensionKind::Distance,
            "first", "second", 20.0};
        int dimension_commits = 0;
        std::optional<zima::kernel::DimensionLayout> committed_placement;
        zima::sketcher::SketchDimension committed_dimension;
        auto* dimension_dialog = new zima::app::SketchDimensionPropertiesDialog(
            dimension, zima::sketcher::SketchPlane::XY, false, [&](zima::sketcher::SketchDimension committed) {
                require(committed_placement&&std::abs(committed_placement->line_offset-12)<1e-9,"Value committed separately from its presentation");
                ++dimension_commits;
                committed_dimension = std::move(committed);
            }, &parent);
        zima::kernel::ViewerDimension property_source;property_source.witness_second={20,0,0};property_source.line_second={20,8,0};property_source.line_first={0,8,0};
        dimension_dialog->set_presentation(property_source,{},[&](auto layout){committed_placement=layout;});
        dimension_dialog->findChild<QDoubleSpinBox*>("dimensionTextOutward")->setValue(12);
        dimension_dialog->set_dimension_identifier("d42");
        require(dimension_dialog->findChild<QLabel*>("sketchDimensionIdentifier")->text() == "d42",
            "Dimension Properties did not expose its immutable identifier");
        dimension_dialog->show();
        auto* dimension_value =
            dimension_dialog->findChild<QDoubleSpinBox*>("sketchDimensionValue");
        auto* dimension_driving =
            dimension_dialog->findChild<QCheckBox*>("sketchDimensionDriving");
        auto* dimension_locked =
            dimension_dialog->findChild<QCheckBox*>("sketchDimensionLocked");
        auto* dimension_prefix =
            dimension_dialog->findChild<QLineEdit*>("sketchDimensionPrefix");
        auto* dimension_display_text =
            dimension_dialog->findChild<QLineEdit*>("sketchDimensionDisplayText");
        auto* tolerance_mode =
            dimension_dialog->findChild<QComboBox*>("sketchDimensionToleranceMode");
        auto* symmetric_tolerance =
            dimension_dialog->findChild<QLineEdit*>("sketchSymmetricTolerance");
        const auto dimension_labels = dimension_dialog->findChildren<QLabel*>();
        const auto has_dimension_label = [&](const QString& text) {
            return std::any_of(dimension_labels.cbegin(), dimension_labels.cend(),
                [&](const QLabel* label) { return label->text() == text; });
        };
        require(dimension_value && dimension_driving && dimension_locked &&
                    dimension_prefix && dimension_display_text &&
                    tolerance_mode && symmetric_tolerance &&
                    dimension_dialog->findChild<QCheckBox*>("sketchLowerEnabled") == nullptr &&
                    has_dimension_label(QStringLiteral("Text před hodnotou")) &&
                    has_dimension_label(QStringLiteral("Text za hodnotou")) &&
                    !has_dimension_label(QStringLiteral("Prefix")) &&
                    !has_dimension_label(QStringLiteral("Suffix")),
                "Sketch dimension Properties is missing style/tolerance fields or retained limits");
        dimension_value->setValue(35.0);
        dimension_driving->setChecked(false);
        require(!dimension_value->isEnabled() && dimension_value->value() == 20.0,
                "Reference dimension remained editable or retained a pending driver value");
        dimension_driving->setChecked(true);
        dimension_locked->setChecked(true);
        require(dimension_value->isEnabled(),
                "Locked driving dimension disabled intentional numeric editing");
        dimension_value->setValue(25.0);
        dimension_prefix->setText(QStringLiteral("⌀"));
        dimension_display_text->setText(QStringLiteral("G 1/2"));
        tolerance_mode->setCurrentIndex(
            tolerance_mode->findData(QStringLiteral("symmetric")));
        symmetric_tolerance->setText(QStringLiteral("0.1"));
        dimension_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(dimension_commits == 1 && committed_dimension.locked &&
                    std::abs(committed_dimension.value - 25.0) < 1.0e-9 &&
                    committed_dimension.prefix == "⌀" &&
                    committed_dimension.display_text_override == "G 1/2" &&
                    committed_dimension.tolerance_mode == "symmetric" &&
                    committed_dimension.symmetric_tolerance == "0.1",
                "Sketch dimension Properties did not commit display/tolerance style");

        auto assembly_extrusion =
            zima::document::PartDocument::create_extrusion_container("assembly-sketch");
        bool assembly_cut_committed = false;
        zima::document::HistoryContainer committed_assembly_cut;
        std::vector<std::string> committed_targets;
        auto* assembly_cut_dialog = new zima::app::PrimitivePropertiesDialog(
            assembly_extrusion, false, true,
            [&](zima::document::HistoryContainer value,
                std::vector<std::string> targets) {
                assembly_cut_committed = true;
                committed_assembly_cut = std::move(value);
                committed_targets = std::move(targets);
            }, &parent,
            {{"occurrence-a", "Díl A"}, {"occurrence-b", "Díl B"}},
            {"occurrence-b"}, true);
        auto* assembly_targets =
            assembly_cut_dialog->findChild<QListWidget*>("assemblyCutTargets");
        require(assembly_targets != nullptr &&
                    assembly_cut_dialog->findChild<QTableWidget*>(
                        "primitiveReferenceTable") != nullptr &&
                    assembly_cut_dialog->findChild<QPushButton*>(
                        "primitiveAddOperation") != nullptr &&
                    assembly_cut_dialog->findChild<QPushButton*>(
                        "primitiveOwnSketchButton") != nullptr &&
                    assembly_targets->count() == 2 &&
                    assembly_targets->item(0)->checkState() == Qt::Unchecked &&
                    assembly_targets->item(1)->checkState() == Qt::Checked,
                "Assembly cut did not expose the shared dialog target selection");
        assembly_cut_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(assembly_cut_committed &&
                    committed_assembly_cut.combine_mode ==
                        zima::document::CombineMode::Subtract &&
                    committed_targets == std::vector<std::string>{"occurrence-b"},
                "Assembly cut did not commit subtract with exact targets");

        zima::app::ApplicationSettings tool_settings;
        bool parameters_committed = false;
        zima::app::UserParameterData parameter_data;
        parameter_data.flat = {{"name", "Bracket"}};
        parameter_data.order = {"name"};
        parameter_data.labels["name"] = {{"cs", "Název"}, {"en", "Name"}};
        parameter_data.values["name"] = {{"", "Bracket"}};
        auto* user_parameters_dialog = new zima::app::UserParametersDialog(
            parameter_data, "cs", [&](zima::app::UserParameterData value) {
                parameters_committed = value.order == std::vector<std::string>{"name"} &&
                    value.labels["name"]["cs"] == "Název" &&
                    value.flat["name"] == "Bracket";
            }, tool_settings, &parent);
        require(user_parameters_dialog->findChild<QTableWidget*>(
                    "documentParametersTable")->columnCount() == 6 &&
                    user_parameters_dialog->findChild<QCheckBox*>("parameterOrder") != nullptr &&
                    user_parameters_dialog->findChild<QComboBox*>(
                        "parameterLanguage") != nullptr,
                "User Parameters does not expose localized values and ordering controls");
        user_parameters_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(parameters_committed,
                "User Parameters OK did not preserve order, labels and shared values");

        bool file_settings_committed = false;
        zima::app::DocumentToolData file_data;
        file_data.units = {{"Length", "mm"}, {"Angle", "deg"}, {"Mass", "kg"},
            {"Time", "s"}, {"Temperature", "C"}, {"Stress", "MPa"}};
        file_data.precision = {{"linear_tolerance", "0.001"},
            {"angular_tolerance", "0.001"}, {"mesh_deflection", "0.1"},
            {"decimal_places", "3"}};
        auto* file_settings_dialog = new zima::app::FileSettingsDialog(
            file_data, [&](zima::app::DocumentToolData value) {
                file_settings_committed = value.units["Length"] == "cm";
            }, tool_settings, &parent);
        file_settings_dialog->findChild<QComboBox*>("fileUnitLength")->setCurrentText("cm");
        file_settings_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(file_settings_committed, "File Settings OK did not commit units");

        bool relation_committed = false;
        auto* relations_dialog = new zima::app::RelationsDialog(
            {{"x", "2"}}, "result = x * 3\n",
            [&](auto relations) {
                relation_committed = relations == "result = x * 3\n";
            }, tool_settings, &parent);
        zima::document::DimensionIdentifiers identifiers;
        const std::vector<zima::document::DimensionParameter> identifier_parameters{
            {"assembly", "placement-reference:component:0", "Component"}};
        identifiers.synchronize(identifier_parameters);
        relations_dialog->set_dimension_catalog(identifier_parameters, identifiers);
        auto* identifier_table = relations_dialog->findChild<QTableWidget*>("documentDimensionIdentifiers");
        require(identifier_table && identifier_table->rowCount() == 1 &&
            identifier_table->item(0,0)->text() == "d1" &&
            identifier_table->editTriggers() == QAbstractItemView::NoEditTriggers,
            "Relations dimension catalog omitted zero dimensions or allowed identifier editing");
        relations_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(relation_committed, "Relations OK did not evaluate and commit");

        bool family_committed = false;
        zima::app::DocumentToolData family_data;
        family_data.family_table = R"({"columns":["d1"],"bindings":{"d1":{"kind":"dimension","owner":"box","key":"parameter:length"}},"instances":[{"id":"long","name":"LONG","values":{"d1":"20"},"shared_name":true,"labels":{}}]})";
        auto* family_dialog = new zima::app::FamilyTableDialog(
            "GENERIC", family_data, [&](zima::app::DocumentToolData value) {
                family_committed = value.family_table.find("LONG") != std::string::npos;
            }, tool_settings, &parent);
        family_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(family_committed, "Family Table OK did not commit table data");

        bool material_committed = false;
        zima::app::DocumentToolData material_data;
        material_data.physical_parameters = {{"MASS_DENSITY", "7.85e-6"}};
        material_data.physical_parameter_units = {{"MASS_DENSITY", "kg/mm^3"}};
        auto* material_dialog = new zima::app::MaterialDialog(
            material_data, [&](zima::app::DocumentToolData value) {
                material_committed = value.physical_parameters["MASS_DENSITY"] ==
                        "7.85e-6" &&
                    value.physical_parameter_units["MASS_DENSITY"] == "kg/mm^3";
            }, tool_settings, &parent);
        material_dialog->show();
        application.processEvents();
        require(material_dialog->width() >= 620 &&
                    material_dialog->height() >= 380 &&
                    material_dialog->isSizeGripEnabled(),
                "Material dialog did not preserve its resizable large-window contract");
        auto* material_unit = material_dialog->findChild<QComboBox*>();
        require(material_unit != nullptr, "Material unit selector is missing");
        const int material_unit_index = material_unit->currentIndex();
        QWheelEvent unit_wheel(QPointF(4, 4), QPointF(4, 4), QPoint(), QPoint(0, 120),
            Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
        QApplication::sendEvent(material_unit, &unit_wheel);
        require(material_unit->currentIndex() == material_unit_index,
                "Mouse wheel changed a Material unit selector");
        material_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
        require(material_committed, "Material OK did not commit material data");

        const auto file_dialog_directory = std::filesystem::temp_directory_path() /
            ("zima-cad-file-dialog-contract-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(file_dialog_directory / "0000-index");
        std::filesystem::create_directories(file_dialog_directory / "visible-folder");
        std::ofstream(file_dialog_directory / "visible.prtz") << "{}";
        std::ofstream(file_dialog_directory / "0000-index.prtz") << "{}";
        bool file_dialog_inspected = false;
        bool file_dialog_contents_valid = false;
        int file_dialog_attempts = 0;
        QTimer file_dialog_probe;
        file_dialog_probe.setInterval(10);
        QObject::connect(&file_dialog_probe, &QTimer::timeout, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (dialog == nullptr) return;
            if (++file_dialog_attempts > 200) {
                file_dialog_inspected = true;
                dialog->reject();
                return;
            }
            auto* proxy = dialog->proxyModel();
            auto* files = proxy == nullptr
                ? nullptr : qobject_cast<QFileSystemModel*>(proxy->sourceModel());
            if (files == nullptr) return;
            const auto source_root = files->index(
                QString::fromStdString(file_dialog_directory.string()));
            if (!source_root.isValid()) return;
            const auto root = proxy->mapFromSource(source_root);
            QStringList names;
            for (int row = 0; row < proxy->rowCount(root); ++row)
                names.push_back(proxy->index(row, 0, root).data().toString());
            if (!names.contains("visible-folder") || !names.contains("visible.prtz") ||
                !names.contains("0000-index.prtz")) return;
            const bool hidden_index = !names.contains("0000-index");
            proxy->sort(0, Qt::DescendingOrder);
            const auto sorted_root = proxy->mapFromSource(source_root);
            bool file_seen = false;
            bool directories_first = true;
            bool document_icon_visible = false;
            for (int row = 0; row < proxy->rowCount(sorted_root); ++row) {
                const auto index = proxy->index(row, 0, sorted_root);
                const auto source_index = proxy->mapToSource(index);
                const bool directory = files->fileInfo(source_index).isDir();
                if (!directory) file_seen = true;
                else if (file_seen) directories_first = false;
                if (index.data().toString() == QStringLiteral("visible.prtz")) {
                    const auto icon = qvariant_cast<QIcon>(
                        index.data(Qt::DecorationRole));
                    document_icon_visible = !icon.isNull() &&
                        !icon.pixmap(QSize(20, 20)).isNull();
                }
            }
            file_dialog_contents_valid = hidden_index && directories_first &&
                document_icon_visible;
            file_dialog_inspected = true;
            dialog->reject();
        });
        file_dialog_probe.start();
        QTimer file_dialog_timeout;
        file_dialog_timeout.setSingleShot(true);
        QObject::connect(&file_dialog_timeout, &QTimer::timeout, [] {
            if (auto* dialog = qobject_cast<QFileDialog*>(
                    QApplication::activeModalWidget())) dialog->reject();
        });
        file_dialog_timeout.start(3000);
        const auto selected_file = zima::app::open_file(
            &parent, "File dialog contract",
            QString::fromStdString(file_dialog_directory.string()),
            "ZIMA-CAD Part (*.prtz)");
        file_dialog_probe.stop();
        file_dialog_timeout.stop();
        bool suffix_correct=false;
        QTimer::singleShot(50,[&] {
            if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                dialog->selectNameFilter("JPEG (*.jpg *.jpeg)");
                QMetaObject::invokeMethod(dialog,"filterSelected",Qt::DirectConnection,Q_ARG(QString,QStringLiteral("JPEG (*.jpg *.jpeg)")));
                suffix_correct=dialog->defaultSuffix()=="jpg" && QFileInfo(dialog->selectedFiles().front()).fileName()=="view.jpg";
                dialog->reject();
            }
        });
        zima::app::save_file(&parent,"Save format contract",QString::fromStdString((file_dialog_directory/"view.prtz").string()),"Part (*.prtz);;JPEG (*.jpg *.jpeg);;DXF (*.dxf)","prtz");
        require(suffix_correct,"Save As format switch did not replace the document extension");
        std::filesystem::remove_all(file_dialog_directory);
        require(selected_file.isEmpty(),
                "Rejected file dialog unexpectedly returned a selection");
        require(file_dialog_inspected && file_dialog_contents_valid,
                "File dialog did not show its document icon, hide 0000-index, "
                "or keep directories first");

        zima::viewer::MeshView gesture_view(&parent);
        gesture_view.resize(320, 240);
        gesture_view.set_mesh({});
        const auto base_revision = gesture_view.base_mesh_revision();
        zima::kernel::ViewerDimension live_dimension;
        live_dimension.reference = {
            "preview-container", "parameter:length_forward", {}};
        live_dimension.value = 25.0;
        live_dimension.measurement_direction=zima::kernel::Vec3{1,0,0};
        // A degenerate anchor at the view centre isolates the picker
        // contract from camera scale; the production treatment dimension is
        // non-degenerate and uses the same combined persistent/transient list.
        live_dimension.witness_first = {};
        live_dimension.witness_second = {};
        live_dimension.line_first = {};
        live_dimension.line_second = {};
        gesture_view.set_transient_dimensions({live_dimension});
        require(gesture_view.base_mesh_revision() == base_revision,
                "Live feature dimension invalidated the base Viewer mesh");
        gesture_view.set_selection_contract(
            {zima::viewer::CandidateKind::Dimension});
        const zima::viewer::ViewerCandidate expected_live_candidate{
            zima::viewer::CandidateKind::Dimension, 0.0, 0,
            "preview-container", "parameter:length_forward", {},
            zima::viewer::CandidateGeometry::Display};
        const auto live_label_position =
            gesture_view.candidate_dimension_label_position(
                expected_live_candidate);
        const auto live_candidates =
            live_label_position
            ? gesture_view.selection_candidates_at(*live_label_position)
            : std::vector<zima::viewer::ViewerCandidate>{};
        const auto live_candidate = std::find_if(live_candidates.begin(),
            live_candidates.end(), [](const auto& candidate) {
                return candidate.kind ==
                        zima::viewer::CandidateKind::Dimension &&
                    candidate.owner_id == "preview-container";
            });
        require(live_candidate != live_candidates.end() &&
                    gesture_view.candidate_dimension_value(*live_candidate) ==
                        std::optional<double>{25.0},
                "Live feature dimension was painted but not offered by the "
                "common Viewer picker");
        gesture_view.set_selection_contract({});
        require(gesture_view.selection_candidates_at({160.0, 120.0}).empty(),
                "Idle Properties selection contract still invoked 3D picking");
        int short_middle_confirmations{};
        int double_middle_finishes{};
        gesture_view.set_short_middle_click_callback([&] {
            ++short_middle_confirmations;
            return true;
        });
        gesture_view.set_double_middle_click_callback([&] {
            ++double_middle_finishes;
            return true;
        });
        int pointer_preview_refreshes{};
        gesture_view.set_world_pointer_callback([&](const auto&, const auto&) {
            ++pointer_preview_refreshes;
        });
        require(gesture_view.refresh_current_pointer_preview() &&
                    pointer_preview_refreshes == 1,
                "RMB inference cycling could not refresh the current View preview");
        require(gesture_view.confirm_current_pointer() &&
                    short_middle_confirmations == 1,
                "View-focused confirmation did not share the short-middle path");
        QMouseEvent middle_double(QEvent::MouseButtonDblClick,
            QPointF(20.0, 20.0), QPointF(20.0, 20.0), QPointF(20.0, 20.0),
            Qt::MiddleButton, Qt::MiddleButton, Qt::NoModifier);
        QApplication::sendEvent(&gesture_view, &middle_double);
        QMouseEvent gesture_middle_release(QEvent::MouseButtonRelease,
            QPointF(20.0, 20.0), QPointF(20.0, 20.0), QPointF(20.0, 20.0),
            Qt::MiddleButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&gesture_view, &gesture_middle_release);
        require(double_middle_finishes == 1 && short_middle_confirmations == 1,
                "Middle double-click did not finish exactly once or leaked a short click");

        verify_adjacent_constraint_hover(application, parent);

        zima::viewer::MeshView box_selection_view(&parent);
        box_selection_view.resize(320, 240);
        box_selection_view.show();
        zima::kernel::ViewerMesh box_selection_mesh;
        box_selection_mesh.edges.push_back({
            {{-10.0, -5.0, 0.0}, {0.0, 0.0, 0.0}},
            {"box-selection-sketch", "segment:box-selection-first"},
            false, true});
        box_selection_mesh.edges.push_back({
            {{0.0, 0.0, 0.0}, {10.0, -5.0, 0.0}},
            {"box-selection-sketch", "segment:box-selection-second"},
            false, true});
        box_selection_mesh.points.push_back({{0.0, 0.0, 0.0},
            {"box-selection-sketch", "point:shared-corner"}});
        box_selection_mesh.constraint_markers.push_back({{0.0, 0.0, 0.0},
            "C", {"box-selection-sketch", "constraint:first"}});
        box_selection_mesh.constraint_markers.push_back({{0.0, 0.0, 0.0},
            "T", {"box-selection-sketch", "constraint:second"}});
        // A repeated source has the same Sketch/geometry IDs. Its distinct
        // occurrence must never enter native editing or rectangle selection.
        auto repeated_edge=box_selection_mesh.edges.front();
        repeated_edge.reference.instance_path="another-occurrence";
        box_selection_mesh.edges.push_back(std::move(repeated_edge));
        auto repeated_point=box_selection_mesh.points.front();
        repeated_point.reference.instance_path="another-occurrence";
        box_selection_mesh.points.push_back(std::move(repeated_point));
        // A passive outer edge establishes a larger camera extent, leaving
        // the active Sketch segment wholly inside the drag rectangle.
        box_selection_mesh.edges.push_back({
            {{-100.0, -60.0, 0.0}, {100.0, 60.0, 0.0}},
            {"passive-context", "segment:passive-context"}, false, true});
        box_selection_view.set_mesh(std::move(box_selection_mesh));
        box_selection_view.set_active_sketch_owner("box-selection-sketch");
        box_selection_view.set_selection_contract(
            {zima::viewer::CandidateKind::SketchSegment});
        std::vector<zima::viewer::ViewerCandidate> box_selected;
        bool box_callback_called = false;
        box_selection_view.set_sketch_box_selection(true,
            [&](auto candidates, bool) {
                box_callback_called = true;
                box_selected = std::move(candidates);
            });
        application.processEvents();
        QMouseEvent box_press(QEvent::MouseButtonPress,
            QPointF(4.0, 4.0), QPointF(4.0, 4.0), QPointF(4.0, 4.0),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &box_press);
        QMouseEvent box_move(QEvent::MouseMove,
            QPointF(316.0, 236.0), QPointF(316.0, 236.0),
            QPointF(316.0, 236.0), Qt::NoButton, Qt::LeftButton,
            Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &box_move);
        QMouseEvent box_release(QEvent::MouseButtonRelease,
            QPointF(316.0, 236.0), QPointF(316.0, 236.0),
            QPointF(316.0, 236.0), Qt::LeftButton, Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &box_release);
        require(box_callback_called,
                "Sketch View did not complete the drag rectangle gesture");
        require(box_selected.size() == 3 &&
                    std::count_if(box_selected.begin(), box_selected.end(),
                        [](const auto& candidate) {
                            return candidate.kind ==
                                zima::viewer::CandidateKind::SketchSegment;
                        }) == 2,
                "Sketch View drag rectangle did not select its enclosed geometry");
        const auto native_box_selection=box_selected;
        for(const auto filter:{zima::viewer::SelectionFilter::Faces,zima::viewer::SelectionFilter::Points,
                zima::viewer::SelectionFilter::Axes,zima::viewer::SelectionFilter::Curves,
                zima::viewer::SelectionFilter::Planes,zima::viewer::SelectionFilter::Origins}) {
            box_selection_view.set_selection_filter(filter);
            QApplication::sendEvent(&box_selection_view,&box_press);
            QApplication::sendEvent(&box_selection_view,&box_move);
            QApplication::sendEvent(&box_selection_view,&box_release);
            require(box_selected==native_box_selection,"Model filter changed native Sketch rectangle selection");
        }
        box_selection_view.set_active_sketch_owner("box-selection-sketch",true);
        box_selection_view.set_selection_filter(zima::viewer::SelectionFilter::Points);
        QApplication::sendEvent(&box_selection_view, &box_press);
        QApplication::sendEvent(&box_selection_view, &box_move);
        QApplication::sendEvent(&box_selection_view, &box_release);
        require(box_selected.size() == 1 &&
                box_selected.front().kind == zima::viewer::CandidateKind::SketchPoint,
            "Rectangle selection bypassed the user Points filter");
        box_selection_view.set_selection_filter(zima::viewer::SelectionFilter::Axes);
        QApplication::sendEvent(&box_selection_view, &box_press);
        QApplication::sendEvent(&box_selection_view, &box_move);
        QApplication::sendEvent(&box_selection_view, &box_release);
        require(box_selected.empty(), "Rectangle selection bypassed the user Axes filter");
        box_selection_view.set_active_sketch_owner("box-selection-sketch");
        box_selection_view.set_selection_filter(zima::viewer::SelectionFilter::All);
        box_selection_view.set_selection_contract({
            zima::viewer::CandidateKind::SketchSegment,
            zima::viewer::CandidateKind::SketchPoint});
        std::optional<QPointF> shared_corner_position;
        for (int y = 0; y < box_selection_view.height() && !shared_corner_position;
             ++y) {
            for (int x = 0; x < box_selection_view.width(); ++x) {
                const QPointF position(x, y);
                const auto candidates =
                    box_selection_view.selection_candidates_at(position);
                if (std::any_of(candidates.begin(), candidates.end(),
                        [](const auto& candidate) {
                            return candidate.kind ==
                                    zima::viewer::CandidateKind::SketchPoint &&
                                candidate.semantic_key == "point:shared-corner";
                        })) {
                    shared_corner_position = position;
                    break;
                }
            }
        }
        require(shared_corner_position.has_value(),
                "Shared Sketch corner was not a View candidate");
        box_selection_view.clear_selection();
        application.processEvents();
        const auto idle_point_frame = box_selection_view.grabFramebuffer();
        require(framebuffer_contains_color_near(idle_point_frame,
                    box_selection_view.size(), *shared_corner_position,
                    QColor(255, 255, 255)) &&
                    !framebuffer_contains_color_near(idle_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#D05CFF")),
                "Idle active SketchPoint did not use the neutral pen or retained the purple "
                "manipulator colour");
        QMouseEvent corner_hover(QEvent::MouseMove,
            *shared_corner_position, *shared_corner_position,
            *shared_corner_position, Qt::NoButton, Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &corner_hover);
        application.processEvents();
        const auto hovered_corner = box_selection_view.hovered_candidate();
        const auto hover_point_frame = box_selection_view.grabFramebuffer();
        require(hovered_corner && hovered_corner->kind ==
                    zima::viewer::CandidateKind::SketchPoint &&
                    framebuffer_contains_color_near(hover_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#00D1FF")) &&
                    !framebuffer_contains_color_near(hover_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#D05CFF")),
                "Hovered active SketchPoint did not use the ordinary orange "
                "Viewer offer colour");
        box_selection_view.set_selection_contract({
            zima::viewer::CandidateKind::SketchConstraint});
        const auto second_relation_candidates =
            box_selection_view.selection_candidates_at(
                *shared_corner_position + QPointF(25.0, -12.0));
        require(!second_relation_candidates.empty() &&
                    second_relation_candidates.front().semantic_key ==
                        "constraint:second",
                "Second visible relation glyph was not directly selectable");
        box_selection_view.set_selection_contract({
            zima::viewer::CandidateKind::SketchSegment,
            zima::viewer::CandidateKind::SketchPoint});
        std::optional<zima::viewer::ViewerCandidate> drag_candidate;
        std::string selected_point_id;
        int point_drag_updates = 0;
        int point_drag_ends = 0;
        box_selection_view.set_confirmation_callback(
            [&](const auto& candidate) {
                if (candidate.kind ==
                        zima::viewer::CandidateKind::SketchPoint &&
                    candidate.semantic_key.starts_with("point:")) {
                    selected_point_id = candidate.semantic_key.substr(6);
                }
            });
        box_selection_view.set_candidate_drag_callbacks(
            [&](const auto& candidate, const auto&, const auto&) {
                drag_candidate = candidate;
                return true;
            },
            [&](const auto&, const auto&) { ++point_drag_updates; },
            [&] { ++point_drag_ends; });
        QMouseEvent corner_press(QEvent::MouseButtonPress,
            *shared_corner_position, *shared_corner_position,
            *shared_corner_position, Qt::LeftButton, Qt::LeftButton,
            Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &corner_press);
        require(drag_candidate && drag_candidate->kind ==
                    zima::viewer::CandidateKind::SketchPoint &&
                    drag_candidate->semantic_key == "point:shared-corner",
                "Two selected segments did not prioritize their shared corner drag");
        application.processEvents();
        const auto pressed_corner = box_selection_view.confirmed_candidate();
        const auto pressed_point_frame = box_selection_view.grabFramebuffer();
        require(pressed_corner && pressed_corner->kind ==
                    zima::viewer::CandidateKind::SketchPoint &&
                    pressed_corner->semantic_key == "point:shared-corner" &&
                    selected_point_id == "shared-corner" &&
                    framebuffer_contains_color_near(pressed_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#00D1FF")) &&
                    !framebuffer_contains_color_near(pressed_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#D05CFF")),
                "LMB-confirmed SketchPoint was not green before its drag");
        QMouseEvent point_click_release(QEvent::MouseButtonRelease,
            *shared_corner_position, *shared_corner_position,
            *shared_corner_position, Qt::LeftButton, Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &point_click_release);
        application.processEvents();
        const auto clicked_corner = box_selection_view.confirmed_candidate();
        const auto clicked_point_frame = box_selection_view.grabFramebuffer();
        require(point_drag_updates == 0 && point_drag_ends == 1 &&
                    clicked_corner && clicked_corner->kind ==
                        zima::viewer::CandidateKind::SketchPoint &&
                    clicked_corner->semantic_key == "point:shared-corner" &&
                    selected_point_id == "shared-corner" &&
                    framebuffer_contains_color_near(clicked_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#00D1FF")),
                "SketchPoint click-release without movement lost its confirmed "
                "azure selection or callback ID needed by Delete");

        QMouseEvent corner_drag_press(QEvent::MouseButtonPress,
            *shared_corner_position, *shared_corner_position,
            *shared_corner_position, Qt::LeftButton, Qt::LeftButton,
            Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &corner_drag_press);
        const QPointF corner_drag_position =
            *shared_corner_position + QPointF(2.0, 1.0);
        QMouseEvent corner_drag(QEvent::MouseMove,
            corner_drag_position, corner_drag_position, corner_drag_position,
            Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &corner_drag);
        application.processEvents();
        const auto dragged_corner = box_selection_view.confirmed_candidate();
        const auto dragged_point_frame = box_selection_view.grabFramebuffer();
        require(dragged_corner && dragged_corner->kind ==
                    zima::viewer::CandidateKind::SketchPoint &&
                    dragged_corner->semantic_key == "point:shared-corner" &&
                    framebuffer_contains_color_near(dragged_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#00D1FF")),
                "Dragged SketchPoint lost its azure confirmed state");
        QMouseEvent corner_release(QEvent::MouseButtonRelease,
            corner_drag_position, corner_drag_position,
            corner_drag_position, Qt::LeftButton, Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(&box_selection_view, &corner_release);
        application.processEvents();
        const auto released_corner = box_selection_view.confirmed_candidate();
        const auto released_point_frame = box_selection_view.grabFramebuffer();
        require(released_corner && released_corner->kind ==
                    zima::viewer::CandidateKind::SketchPoint &&
                    released_corner->semantic_key == "point:shared-corner" &&
                    selected_point_id == "shared-corner" &&
                    point_drag_updates == 1 && point_drag_ends == 2 &&
                    framebuffer_contains_color_near(released_point_frame,
                        box_selection_view.size(), *shared_corner_position,
                        QColor("#00D1FF")),
                "Released SketchPoint did not remain azure and confirmed");

        std::cout << "C++ properties-window contracts passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
