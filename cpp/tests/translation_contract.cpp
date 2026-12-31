#include "parameter_value_labels.hpp"
#include "workspace/step_import_status.hpp"
#include "reference_repair_dialog.hpp"
#include "drawing_dimension_dialog.hpp"
#include <zima/viewer/dimension_units.hpp>
#include "standard_view_labels.hpp"
#include "file_dialog.hpp"
#include <QTimer>
#include <zima/ui/operation_activity.hpp>
#include <zima/ui/operation_elapsed.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <QLineEdit>
#include <QCheckBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QMenu>
#include <QTableWidget>
#include <QTabWidget>
#include <zima/document/material_library.hpp>
#include <QVBoxLayout>
#include "application_settings.hpp"
#include "document_tools_dialogs.hpp"
#include "construction_properties_dialog.hpp"
#include <QComboBox>
#include "drawing_detail_dialog.hpp"
#include "primitive_properties_dialog.hpp"
#include "mech_spline_parameter_panel.hpp"
#include "mech_groove_parameter_panel.hpp"
#include "wrapping_parameter_panel.hpp"
#include "loft_dialog.hpp"
#include "mech_gear_parameter_panel.hpp"
#include "show_erase_dialog.hpp"
#include <QTreeWidget>
#include "feature_parameter_panel.hpp"
#include "sweep_station_label.hpp"
#include "feature_naming.hpp"
#include "sketch_geometry_roles.hpp"
#include "sketch_curve_fillet_dialog.hpp"
#include "sheet_transition_dialog.hpp"
#include "boundary_surface_dialog.hpp"
#include "surface_sewing_dialog.hpp"
#include "surface_thicken_dialog.hpp"
#include "surface_intersection_dialog.hpp"
#include "surface_trim_dialog.hpp"
#include "general_surface_dialog.hpp"
#include "sketch_properties_dialog.hpp"
#include "helical_sweep_dialog.hpp"
#include "sweep_point_order_dialog.hpp"
#include "sweep2d_dialog.hpp"
#include "shaft_thread_dialog.hpp"
#include "sweep_test_support.hpp"
#include "body_scale_dialog.hpp"
#include "symbol_family_dialog.hpp"
#include "mass_properties_dialog.hpp"
#include "dimension_properties_fields.hpp"
#include "component_properties_dialog.hpp"
#include "sketch_dimension_properties_dialog.hpp"
#include <zima/document/relation_program.hpp>
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QToolButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTranslator>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QRawFont>
#include <QMessageBox>
#include <QFileDialog>
#include <QAbstractButton>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include "material_manager_contract.hpp"

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
QStringList tokens(const QString& text) {
    static const QRegularExpression pattern(R"(%[1-9][0-9]*|&bom\.[a-z_]+|\*\.[a-z0-9]+)");
    QStringList result;
    auto matches = pattern.globalMatch(text);
    while (matches.hasNext()) result.push_back(matches.next().captured());
    result.sort();
    return result;
}
}

int verify_translations(QApplication& application, QWidget& parent) {
    using namespace zima;
    QTemporaryDir directory(QDir::current().filePath(
        QStringLiteral("translation-contract-XXXXXX")));
    check(directory.isValid(), "Cannot create translation test directory");
    const auto catalogue = std::filesystem::path(__FILE__).parent_path()
        .parent_path().parent_path() / "config/localization";
    const auto factory_override=qEnvironmentVariable("ZIMA_TEST_FACTORY_CONFIG");
    const auto factory=factory_override.isEmpty()?catalogue.parent_path():std::filesystem::u8path(factory_override.toStdString());
    const auto load = [&](const QString& language) {
        QSettings config(directory.filePath("config.ini"), QSettings::IniFormat);
        config.setValue("Application/Language", language);
        config.setValue("Paths/Localization", QString::fromStdString(catalogue.generic_string()));
        config.sync();
        return app::ApplicationSettings::load(directory.path());
    };
    const auto sources = load("cs").qt_translations;
    const auto named_sources = load("cs").translations;
    check(sources.size() > 3000, "Complete source catalogs were not loaded");
    // Source coverage is checked against production code, including shared UI.
    const auto source_root = catalogue.parent_path().parent_path() / "cpp";
    QDirIterator files(QString::fromStdString(source_root.generic_string()),
        {"*.cpp", "*.hpp", "*.inc"}, QDir::Files, QDirIterator::Subdirectories);
    const QRegularExpression calls(R"rx(\b(?:tr|QT_TR_NOOP)\s*\(\s*((?:"(?:\\.|[^"\\])*"\s*)+))rx");
    const QRegularExpression literal(R"rx("(?:\\.|[^"\\])*")rx");
    while (files.hasNext()) {
        const auto path = files.next();
        if (path.contains("/tests/") || path.contains("/third_party/") || path.contains("verification")) continue;
        QFile file(path); check(file.open(QIODevice::ReadOnly), "Cannot read translation source");
        auto matches = calls.globalMatch(QString::fromUtf8(file.readAll()));
        while (matches.hasNext()) {
            QString source;
            auto strings = literal.globalMatch(matches.next().captured(1));
            while (strings.hasNext()) {
                const auto json = "[" + strings.next().captured() + "]";
                source += QJsonDocument::fromJson(json.toUtf8()).array().at(0).toString();
            }
            if (!sources.contains(source)) {
                std::cerr << "Missing translation: " << path.toStdString() << ": " << source.toStdString() << '\n';
                throw std::runtime_error("Production UI source is missing from the language catalogs");
            }
        }
    }
    const auto font_path = catalogue.parent_path() / "fonts/osifont-lgpl3fe.ttf";
    QRawFont iso(QString::fromStdString(font_path.generic_string()), 16);
    check(iso.isValid(), "Cannot load ISO font");
    for (char16_t letter = u'А'; letter <= u'я'; ++letter)
        check(iso.supportsCharacter(QChar(letter)), "ISO font is missing a Russian letter");
    check(iso.supportsCharacter(QChar(u'Ё')) && iso.supportsCharacter(QChar(u'ё')), "ISO font is missing Yo");
    const QStringList languages{"cs", "en", "de", "fr", "ru", "pl", "it","es","pt","zh","ja","ar","fa","he","tr","hi"};
    const QStringList locked{"Odemknout hodnotu", "Unlock value", "Wert entsperren", "Déverrouiller la valeur", "Разблокировать значение", "Odblokuj wartość", "Sblocca valore","Desbloquear valor","Desbloquear valor","解锁数值","値のロックを解除","إلغاء قفل القيمة","باز کردن قفل مقدار","ביטול נעילת ערך","Değer kilidini aç","मान का लॉक खोलें"};
    const QStringList unlocked{"Zamknout hodnotu", "Lock value", "Wert sperren", "Verrouiller la valeur", "Заблокировать значение", "Zablokuj wartość", "Blocca valore","Bloquear valor","Bloquear valor","锁定数值","値をロック","قفل القيمة","قفل کردن مقدار","נעילת ערך","Değeri kilitle","मान लॉक करें"};
    const QStringList cancel{"Zrušit", "Cancel", "Abbrechen", "Annuler", "Отмена", "Anuluj", "Annulla","Cancelar","Cancelar","取消","キャンセル","إلغاء","لغو","ביטול","İptal","रद्द करें"};
    for (qsizetype language = 0; language < languages.size(); ++language) {
        const auto filter=qEnvironmentVariable("ZIMA_VERIFY_DIALOG_LANGUAGE");
        if(!filter.isEmpty()&&filter!=languages[language])continue;
        const auto settings = load(languages[language]);
        check(settings.language == languages[language], "Configured language was ignored");
        check(settings.qt_translations.keys() == sources.keys(), "Language has missing or extra messages");
        check(settings.translations.keys() == named_sources.keys(), "Language has missing or extra named messages");
        for (auto it = sources.cbegin(); it != sources.cend(); ++it)
            check(!settings.qt_translations.value(it.key()).isEmpty() &&
                tokens(it.key()) == tokens(settings.qt_translations.value(it.key())),
                "UI translation is empty or changes placeholders");
        for (auto it = named_sources.cbegin(); it != named_sources.cend(); ++it)
            check(!settings.translations.value(it.key()).isEmpty() &&
                tokens(it.value()) == tokens(settings.translations.value(it.key())),
                "Named translation is empty or changes placeholders");
        check(settings.translations.contains("global.language") &&
            !settings.translations.contains("Zamknout hodnotu"), "INI sections were mixed");
        app::apply_application_translations(application, settings);
        for(const auto* key:{"Clipping plane","Select a planar face","Drag vertically to move the plane",
                             "Reverse direction","Close preview"})
            check(QObject::tr(key)==settings.qt_translations.value(key),
                  "Clipping preview did not follow the selected language");
        {
            using Phase=kernel::StepImportProgress::Phase;
            const auto phase=app::workspace_detail::step_import_status({Phase::Geometry,42,170});
            check(phase==settings.qt_translations.value("Converting geometry · parts %1/%2").arg(42).arg(170)
                  &&phase.contains("42/170"),"STEP progress lost translated phase or counts");
            check(app::workspace_detail::step_import_status({Phase::Transfer})==
                  settings.qt_translations.value("Transferring geometry in OCCT"),
                  "STEP transfer label did not follow language change");
        }
        {
            const auto path=directory.filePath("PETG-"+settings.language+".matz");
            const auto source=factory/"materials/09_filament/PETG-FFF.matz";
            check(QFile::copy(QString::fromStdWString(source.wstring()),path),"Filament fixture");
            const auto expected=document::load_material_library(source);
            app::MaterialDialog dialog(path,[](const QString&,bool){return true;},[]{},settings,&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            dialog.show();application.processEvents();
            auto* table=dialog.findChild<QTableWidget*>("materialTable");
            check(table,"Filament property table missing");
            auto remaining=expected.properties;
            for(int i=0;i<table->rowCount();++i){
                const auto key=table->item(i,1)->text().toStdString();
                if(key.empty())continue; // The material editor keeps an empty entry row.
                check(remaining.erase(key)==1,"Unexpected or repeated filament property");
                const auto& text=expected.descriptions.at(key).at(settings.language.toStdString());
                check(!text.empty()&&table->item(i,4)->text()==QString::fromStdString(text),"Filament description language");
            }
            check(remaining.empty(),"Filament properties missing");
            if(auto prefix=qEnvironmentVariable("ZIMA_FILAMENT_CAPTURE");!prefix.isEmpty())
                check(dialog.grab().save(prefix+settings.language+".png"),"Filament material screenshot");
            dialog.reject();
        }
        {
            const auto path=directory.filePath("Spruce-"+settings.language+".matz");
            const auto source=factory/"materials/07_wood/solid_timber/Spruce-MC12.matz";
            check(QFile::copy(QString::fromStdWString(source.wstring()),path),"Material fixture");
            auto expected=document::load_material_library(source);
            int writes=0;
            for(bool save:{false,true}){
                app::MaterialDialog dialog(path,[](const QString&,bool){return true;},[&]{++writes;},settings,&parent);
                dialog.setAttribute(Qt::WA_DeleteOnClose,false);
                dialog.show();
                auto* tabs=dialog.findChild<QTabWidget*>("materialPages");
                check(tabs&&tabs->tabText(1)==settings.qt_translations.value("Directional properties"),"Material tab translation");
                tabs->setCurrentIndex(1);application.processEvents();
                auto* e2=dialog.findChild<QLineEdit*>("materialAxis_YOUNG_MODULUS_2");
                auto* g=dialog.findChild<QLineEdit*>("materialAxis_SHEAR_MODULUS_13");
                check(e2&&g&&e2->isVisible()&&e2->text()=="710"&&g->text()=="620","Directional editor units or values");
                e2->clear();e2->setText("725,5");
                if(save){
                    if(auto prefix=qEnvironmentVariable("ZIMA_MATERIAL_CAPTURE");!prefix.isEmpty())
                        check(dialog.grab().save(prefix+settings.language+".png"),"Directional material screenshot");
                    dialog.buttons()->button(QDialogButtonBox::Ok)->click();
                    expected.properties["YOUNG_MODULUS_2"]="725.5";
                }else dialog.reject();
                application.processEvents();
                check(writes==int(save)&&document::load_material_library(std::filesystem::u8path(path.toStdString()))==expected,
                      "Directional edit changed unrelated material data");
            }
            if(language==0){
                expected.properties["YOUNG_MODULUS_1"]="custom";
                expected.units.erase("YOUNG_MODULUS_1");
                expected.units["SHEAR_MODULUS_12"]="mm";
                const auto bytes=QByteArray::fromStdString(document::serialize_material_library(expected));
                QFile legacy(path);
                check(legacy.open(QIODevice::WriteOnly)&&legacy.write(bytes)==bytes.size(),"Legacy material fixture");
                legacy.close();
                app::MaterialDialog dialog(path,[](const QString&,bool){return true;},[&]{++writes;},settings,&parent);
                dialog.setAttribute(Qt::WA_DeleteOnClose,false);
                dialog.show();
                dialog.findChild<QTabWidget*>("materialPages")->setCurrentIndex(1);
                check(!dialog.findChild<QLineEdit*>("materialAxis_YOUNG_MODULUS_1")->isEnabled()&&
                      !dialog.findChild<QLineEdit*>("materialAxis_SHEAR_MODULUS_12")->isEnabled(),"Legacy fields used as moduli");
                dialog.findChild<QLineEdit*>("materialAxis_YOUNG_MODULUS_2")->setText("720");
                dialog.buttons()->button(QDialogButtonBox::Ok)->click();
                application.processEvents();
                expected.properties["YOUNG_MODULUS_2"]="720";
                check(writes==2&&document::load_material_library(std::filesystem::u8path(path.toStdString()))==expected,
                      "Directional edit changed a legacy custom property");
            }
        }
        const auto importFilter=settings.text("file.filter.import",QString());
        check(importFilter.contains("*.SLDPRT *.sldprt *.SLDASM *.sldasm") &&
              importFilter.contains("*.neu *.neu.*") && importFilter.contains("*.FCStd *.fcstd"),
            "Missing SolidWorks, neutral or FreeCAD import filters");
        for(const auto* text:{"NEU imported","FreeCAD imported","NEU import cancelled",
                             "SolidWorks import cancelled","SolidWorks model imported","OpenSWX could not read this SolidWorks file.",
                             "Invalid or unsupported FreeCAD archive or saved shape.",
                             "Missing NEU member. Keep all exported files in the same folder."}) {
            const auto translated=QCoreApplication::translate("AssemblyWorkspaceWindow",text);
            check(translated==settings.qt_translations.value(text) &&
                  (languages[language]=="en" || translated!=text),"Import translation failed");
        }
        {
            app::ReferenceRepairDialog dialog(&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            dialog.set_items({{"one",{},"part-container","User name",QObject::tr("Žádné nevyřešené prvky."),{}},
                              {"two",{},"component","Second user name",{},{},{},true,app::RepairSuppression::Component}});
            const auto* repair=dialog.findChild<QPushButton*>("referenceRepairEdit");
            const auto* replace=dialog.findChild<QPushButton*>("referenceRepairReplace");
            check(repair->text()==settings.qt_translations.value("Vlastnosti…") && replace->isHidden(),
                "Repair Properties action is not localized or has the wrong context");
            check(dialog.findChild<QPushButton*>("referenceRepairSkip")->text()==settings.qt_translations.value("Přeskočit"),
                "Repair skip action is not localized");
            check(dialog.findChild<QListWidget*>("referenceRepairItems")->item(0)->text()=="User name",
                "Repair guide translated an authored name");
            dialog.findChild<QPushButton*>("referenceRepairSkip")->click();
            check(repair->text()==settings.qt_translations.value("Najít původní soubor…") &&
                  !replace->isHidden() && replace->text()==settings.qt_translations.value("Nahradit komponentu…"),
                "Missing component repair actions are not localized");
            check(std::ranges::any_of(dialog.findChildren<QLabel*>(),[&](const auto* label) {
                return label->text()==settings.qt_translations.value("Nevyřešené prvky: %1").arg(2);
            }),"Repair issue count is not localized");
        }
        {
            QStringList role_labels;
            for(const auto role:{app::SketchGeometryRole::Profile,app::SketchGeometryRole::Construction,app::SketchGeometryRole::Centerline}) {
                const auto label=app::sketch_geometry_role_label(role);role_labels.push_back(label);
                const char* key=role==app::SketchGeometryRole::Profile?"Profile":role==app::SketchGeometryRole::Construction?"Construction":"Centerline";
                check(label==settings.qt_translations.value(key),"Sketch role name is untranslated");
                check(!app::sketch_geometry_role_icon(role).pixmap(24,24).isNull(),"Sketch role icon is missing");
            }
            role_labels.removeDuplicates();check(role_labels.size()==3,"Sketch role menu contains duplicate translated labels");
            const char* mixed="Fillet requires curves of the same type.";
            check(QObject::tr(mixed)==settings.qt_translations.value(mixed),"Mixed-role fillet feedback is untranslated");
            for(const auto a:{sketcher::GeometryRole::Profile,sketcher::GeometryRole::Construction,sketcher::GeometryRole::Centerline})
            for(const auto b:{sketcher::GeometryRole::Profile,sketcher::GeometryRole::Construction,sketcher::GeometryRole::Centerline})
            for(bool reverse:{false,true}) {
                auto sketch=sketcher::Sketch::create_default();
                std::array ids{sketch.add_segment(0,0,25,0),sketch.add_segment(0,0,0,20)};
                sketch.set_geometry_role({ids[0]},a);sketch.set_geometry_role({ids[1]},b);
                if(reverse)std::swap(ids[0],ids[1]);
                const auto before=sketch.serialized();bool committed=false;
                app::SketchCurveFilletDialog dialog(sketch,ids,[&](auto,auto){committed=true;},&parent);
                check(dialog.preview.has_value()==(a==b)&&dialog.buttons()->button(QDialogButtonBox::Ok)->isEnabled()==(a==b),
                    "Fillet dialog did not enforce matching support types");
                if(a!=b) {
                    dialog.buttons()->button(QDialogButtonBox::Ok)->click();
                    check(!committed,"Disabled mixed-role Fillet was committed");
                    const auto labels=dialog.findChildren<QLabel*>();
                    check(std::ranges::any_of(labels,[&](const auto* label){return label->text()==settings.qt_translations.value(mixed);}),
                        "Mixed-role Fillet dialog omitted the localized reason");
                }
                check(dialog.original.serialized()==before&&sketch.serialized()==before,"Fillet preview modified its input");
            }
        }
        {
            auto dimension=drawing::make_drawing_dimension("translation-view");dimension.symmetry_axis=kernel::EdgeReference{};
            app::DrawingDimensionDialog dialog(dimension,false,[](const auto&)->const drawing::DrawingView*{return nullptr;},[](auto){},&parent);
            const auto* control=dialog.findChild<QCheckBox*>("drawingDimensionSymmetric");
            const auto* table=dialog.findChild<QTableWidget*>("drawingDimensionReferences");
            check(control&&control->text()==settings.qt_translations.value("Symmetric dimension"),"Symmetric dimension checkbox is untranslated");
            check(table&&table->rowCount()==3&&table->verticalHeaderItem(2)->text()==settings.qt_translations.value("Symmetry axis"),"Symmetry reference label is untranslated");
            for(const auto* key:{"The selected outlines are not symmetric about the axis, or a reference is missing.","Select the opposite outline for a symmetric dimension, or click empty space to place this dimension."})
                check(!settings.qt_translations.value(key).isEmpty()&&QObject::tr(key)==settings.qt_translations.value(key),"Symmetric dimension feedback is untranslated");
        }
        {
            auto initial=document::PartDocument::create_feature_container("pending-gear-blank");
            initial.feature_kind=document::FeatureKind::MechGear;
            for(bool editing:{false,true}) {
                app::PrimitivePropertiesDialog dialog(initial,editing,false,[](auto){},&parent);
                check(dialog.windowTitle()==settings.qt_translations.value("Gear properties")&&dialog.mech_gear_panel(),"Gear Properties title/panel missing");
                const auto pending=dialog.pending_value();
                check(pending.mech_gear==initial.mech_gear&&pending.feature.sides==initial.feature.sides,"Opening Gear Properties changed its values");
            }
            app::MechGearParameterPanel gear(initial,&parent);
            const auto* form=dynamic_cast<QFormLayout*>(gear.layout());
            for(const auto& [key,source]:std::array{
                    std::pair{"gear_module","Normal module"},std::pair{"gear_teeth","Tooth count"},
                    std::pair{"gear_pressure_angle","Normal pressure angle"},std::pair{"gear_shift","Profile shift coefficient"},
                    std::pair{"gear_helix_angle","Helix angle (+ right / − left)"},
                    std::pair{"side0_length","Width in positive Z"},std::pair{"side1_length","Width in negative Z"},
                    std::pair{"gear_cutter_depth","Rack cutting depth coefficient"},std::pair{"gear_cutter_radius","Rack tip radius coefficient"},
                    std::pair{"gear_tip_shortening","Tip shortening coefficient"},std::pair{"gear_thickness_reduction","Reference tooth thickness reduction"}}) {
                const auto* field=gear.findChild<QWidget*>(key);
                const auto* label=form?qobject_cast<QLabel*>(form->labelForField(const_cast<QWidget*>(field))):nullptr;
                check(field&&label&&label->text()==settings.qt_translations.value(source),"Gear parameter label is not localized");
            }
            constexpr auto error_key="Undercut removes the complete usable involute";
            gear.set_draft_error(error_key);
            check(gear.findChild<QLabel*>("mechGearDraftError")->text()==settings.qt_translations.value(error_key),"Gear draft explanation is not localized");
            check(gear.findChild<QPushButton*>("gearPairCalculation")->text()==settings.qt_translations.value("Calculate for mating gear…"),"Gear pair entry is not localized");
            app::MechGearPairDialog pair(initial.mech_gear,[](double){},&parent);
            check(pair.windowTitle()==settings.qt_translations.value("Fixed-center gear pair"),"Gear pair title is not localized");
            pair.findChild<QDoubleSpinBox*>("gearCenterDistance")->setValue(1);
            check(pair.findChild<QLabel*>("gearPairResult")->text()==settings.qt_translations.value("Center distance must exceed the sum of base radii"),"Gear pair validation is not localized");
            initial.mech_gear.kind=document::gear_geometry::Kind::Internal;initial.mech_gear.teeth=60;
            app::MechGearParameterPanel internal(initial,&parent);
            const auto* internal_form=dynamic_cast<QFormLayout*>(internal.layout());
            for(const auto& [key,source]:std::array{
                    std::pair{"gear_cutter_depth","Pinion cutter addendum coefficient"},
                    std::pair{"gear_cutter_radius","Pinion cutter tip radius coefficient"},
                    std::pair{"gear_pinion_cutter_teeth","Pinion cutter tooth count"},
                    std::pair{"gear_pinion_cutter_shift","Pinion cutter profile shift"},
                    std::pair{"gear_rim_thickness","Rim thickness beyond the root"}}) {
                auto* field=internal.findChild<QWidget*>(key);
                const auto* label=internal_form?qobject_cast<QLabel*>(internal_form->labelForField(field)):nullptr;
                check(field&&label&&!settings.qt_translations.value(source).isEmpty()&&label->text()==settings.qt_translations.value(source),
                    "Internal gear field is not localized");
            }
            app::MechGearPairDialog internal_pair(initial.mech_gear,[](double){},&parent);
            internal_pair.findChild<QDoubleSpinBox*>("gearCenterDistance")->setValue(1);
            check(internal_pair.findChild<QLabel*>("gearPairResult")->text()==settings.qt_translations.value("Center distance must exceed the difference of base radii"),
                "Internal pair validation is not localized");
            initial.mech_gear.kind=document::gear_geometry::Kind::Bevel;initial.mech_gear.teeth=20;
            app::MechGearParameterPanel bevel(initial,&parent);
            const auto* bevel_form=dynamic_cast<QFormLayout*>(bevel.layout());
            for(const auto& [key,source]:std::array{
                    std::pair{"gear_module","Module at reference section"},
                    std::pair{"gear_mating_teeth","Mating gear tooth count"},
                    std::pair{"gear_shaft_angle","Angle between shaft axes"},
                    std::pair{"gear_pitch_cone_angle","Pitch cone angle"},
                    std::pair{"gear_apex_distance","Distance to pitch apex"},
                    std::pair{"gear_cutter_depth","Crown cutter depth coefficient"},
                    std::pair{"gear_cutter_radius","Crown cutter tip radius coefficient"}}) {
                auto* field=bevel.findChild<QWidget*>(key);
                const auto* label=bevel_form?qobject_cast<QLabel*>(bevel_form->labelForField(field)):nullptr;
                check(field&&label&&!settings.qt_translations.value(source).isEmpty()&&label->text()==settings.qt_translations.value(source),
                    "Bevel gear field is not localized");
            }
            bevel.set_draft_error("Bevel gear width reaches the pitch apex");
            check(bevel.findChild<QLabel*>("mechGearDraftError")->text()==settings.qt_translations.value("Bevel gear width reaches the pitch apex"),
                "Bevel validation is not localized");
            initial.mech_gear.kind=document::gear_geometry::Kind::Worm;
            app::MechGearParameterPanel worm(initial,&parent);
            const auto* worm_form=dynamic_cast<QFormLayout*>(worm.layout());
            for(const auto& [key,source]:std::array{
                    std::pair{"gear_module","Axial module"},std::pair{"gear_worm_starts","Number of starts"},
                    std::pair{"gear_worm_diameter_quotient","Diameter quotient q"},std::pair{"gear_worm_hand","Handedness"},
                    std::pair{"gear_worm_lead","Lead per revolution"},std::pair{"gear_pressure_angle","Axial pressure angle"}}) {
                auto* field=worm.findChild<QWidget*>(key);
                const auto* label=worm_form?qobject_cast<QLabel*>(worm_form->labelForField(field)):nullptr;
                check(field&&label&&!settings.qt_translations.value(source).isEmpty()&&label->text()==settings.qt_translations.value(source),
                    "Worm field is not localized");
            }
            const auto* hand=worm.findChild<QComboBox*>("gear_worm_hand");
            check(hand&&hand->itemText(0)==settings.qt_translations.value("Right-hand")&&
                hand->itemText(1)==settings.qt_translations.value("Left-hand"),"Worm handedness is not localized");
            worm.set_draft_error("Invalid worm or generating cutter parameters");
            check(worm.findChild<QLabel*>("mechGearDraftError")->text()==settings.qt_translations.value("Invalid worm or generating cutter parameters"),
                "Worm validation is not localized");
            initial.mech_gear.kind=document::gear_geometry::Kind::WormWheel;
            app::MechGearParameterPanel wheel(initial,&parent);
            const auto* wheel_form=dynamic_cast<QFormLayout*>(wheel.layout());
            for(const auto& [key,source]:std::array{
                    std::pair{"gear_teeth","Tooth count"},std::pair{"gear_worm_starts","Number of starts"},
                    std::pair{"gear_cutter_depth","Worm cutter depth coefficient"},
                    std::pair{"gear_cutter_radius","Worm cutter tip radius coefficient"}}) {
                auto* field=wheel.findChild<QWidget*>(key);
                const auto* label=wheel_form?qobject_cast<QLabel*>(wheel_form->labelForField(field)):nullptr;
                check(field&&label&&!settings.qt_translations.value(source).isEmpty()&&label->text()==settings.qt_translations.value(source),
                    "Worm wheel field is not localized");
            }
            drawing::DrawingView view;view.id="translated-gear-view";
            drawing::ModelAnnotation circle;circle.kind=drawing::ModelAnnotationKind::Axis;
            circle.source={"gear-source","gear","gear:pitch-circle",{}};view.model_annotations.push_back(circle);
            app::ShowEraseDialog show(view,[](const auto&,const auto&,const auto&){},[](const auto&){},&parent);
            const auto* rows=show.findChild<QTreeWidget*>("showEraseItems");
            check(rows&&rows->topLevelItemCount()==1&&rows->topLevelItem(0)->text(0)==settings.qt_translations.value("Gear pitch circle"),"Gear pitch circle Show/Erase label is not localized");
        }
        {
            for(const auto* key:{"Fine spline","Involute spline","Flank centering","Major diameter centering","Invalid spline tooth profile"})
                check(!settings.qt_translations.value(key).isEmpty()&&QObject::tr(key)==settings.qt_translations.value(key),
                    "Spline profile translation missing");
            document::MechSplineParameters involute;involute.catalogue="involute";involute.row="30x2x13";
            document::select_spline_size(involute);
            app::MechSplineParameterPanel profile(involute,&parent);
            auto* standard=profile.findChild<QComboBox*>("mechSplineCatalogue");
            check(standard&&standard->currentText().contains(settings.qt_translations.value("Flank centering")),
                "Spline centering label is not localized");
            app::MechSplineParameterPanel spline({},&parent);
            auto* offset=spline.findChild<QDoubleSpinBox*>("mechSplineOffset");
            auto* form=dynamic_cast<QFormLayout*>(spline.layout());
            auto* label=form?qobject_cast<QLabel*>(form->labelForField(offset)):nullptr;
            check(offset&&offset->value()==0&&offset->minimum()==0&&label&&
                label->text()==settings.qt_translations.value("Tool outline offset"),"Spline zero offset is not localized");
            auto* side=spline.findChild<QComboBox*>("mechSplineSide");
            check(side&&side->itemText(0)==settings.qt_translations.value("External spline (shaft)")&&
                side->itemText(1)==settings.qt_translations.value("Internal spline (hub)"),"Spline support choices are not localized");
            constexpr auto no_size="No nominal spline size matches the selected cylinder. Choose another series or Custom.";
            spline.set_draft_error(no_size);
            const auto* error=spline.findChild<QLabel*>("mechSplineDraftError");
            check(error&&error->text()==settings.qt_translations.value(no_size)&&!error->text().isEmpty(),
                "Spline unmatched-diameter explanation is not localized");
            const auto* trim=spline.findChild<QCheckBox*>("mechSplineTrimRunout");
            check(trim&&trim->text()==settings.qt_translations.value("Trim rotary runout to support cylinder"),
                "Spline runout trim is not localized");
            app::FeatureParameterPanel feature(&parent);
            const auto* rotation=feature.findChild<QCheckBox*>("featureRotationAxis");
            check(rotation&&rotation->text()==settings.qt_translations.value("Show rotation axis"),
                "Common rotation-axis switch is not localized");
        }
        for(const auto* key:{"Obrys nelze přesunout mimo vazby nebo absolutní meze.",
                "Tažení obrysu: změna se uloží po puštění levého tlačítka.",
                "Změna obrysu byla uložena jako jedna revize.","Obrys se nezměnil."})
            check(QObject::tr(key)==settings.qt_translations.value(key),"Sketch contour feedback is not localized");
        for(unsigned kind=0;kind<3;++kind) {
            auto sketch=sketcher::Sketch::create_default();
            app::SketchPropertiesDialog dialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
            std::set<std::string> locks;
            QString prefix;
            if(kind==0) {prefix="flat";dialog.set_flat_mode({}, {}, locks,[](auto){},[]{});}
            else if(kind==1) {prefix="bend";dialog.set_bend_mode({}, {}, locks,[](auto){},[]{},[](auto){});}
            else {prefix="sheetProfile";dialog.set_sheet_profile_mode({}, {}, locks,[](auto){},[]{});}
            if(kind==0) {
                auto* direction=dialog.findChild<QComboBox*>("flatDirection");
                for(int index=0;index<direction->count();++index)
                    check(!direction->itemIcon(index).isNull(),"Flat direction icon is missing");
                check(!dialog.findChild<QPushButton*>("flatDirectionSwitch")->icon().isNull(),"Flat direction switch icon is missing");
            }
            const auto* center=dialog.findChild<QPushButton*>(prefix+"Midpoint");
            check(center&&center->text()==settings.qt_translations.value("Střed hrany")&&
                center->toolTip()==settings.qt_translations.value("Umístit počátek do středu vybraného úseku hrany a kótovat od středu."),
                "Sheet midpoint controls are untranslated");
        }
        check(QObject::tr("Invalid compressed document data.")==
            settings.qt_translations.value("Invalid compressed document data.")&&
            !settings.qt_translations.value("Invalid compressed document data.").isEmpty(),
            "Compressed document error is not localized");
        for(const auto* key:{"Body os","Zobrazit nebo skrýt body os a konstrukčních čar","Tažení","Vlastnosti tažení","Přechod","Krut","Špička","Směr tažení","Stoupání","Úhel pole","Rozteč pole","Počet instancí","Počet instancí v opačném směru","Korekce délky","Korekce úhlu"})
            check(!settings.qt_translations.value(key).isEmpty()&&QObject::tr(key)==settings.qt_translations.value(key),"Modeling name or numeric helper label is untranslated");

        {
            for(const auto sign:{-1.,1.}) {
                std::vector<kernel::ViewerDimension> scene(1),overlay(1);
                scene[0].reference={"label-test","parameter:direction",{}};scene[0].value=sign;
                scene[0].label_only=true;scene[0].unit_suffix.clear();overlay=scene;
                const auto translate=[](const char* text){return QObject::tr(text);};
                app::localize_parameter_value_labels(scene,translate);app::localize_parameter_value_labels(overlay,translate);
                const auto expected=QObject::tr("Směr tažení")+QString(sign>0?": +1":": -1");
                check(QString::fromStdString(viewer::dimension_unit_presentation(scene[0],3,{}).text())==expected&&
                    QString::fromStdString(viewer::dimension_unit_presentation(overlay[0],3,{}).text())==expected,
                    "Scene and live numeric helper labels differ across languages");
                check(scene[0].reference==overlay[0].reference&&overlay[0].value==sign,"Label localization changed its binding or value");
                app::localize_parameter_value_labels(overlay,translate);
                check(overlay[0].label_prefix==scene[0].label_prefix,"Repeated helper presentation duplicated its name or sign");
            }
        }
        {
            struct ValueCase {const char* key;const char* label;double value;const char* unit;bool angle;const char* index;};
            for(const auto& item:std::vector<ValueCase>{
                {"parameter:pitch","Stoupání",12,"mm",false,""},
                {"parameter:thin_thickness","Tloušťka",5,"mm",false,""},
                {"parameter:thickness","Tloušťka skořepiny",5,"mm",false,""},
                {"parameter:pattern:count:0","Počet instancí",6,"",false," 1"},
                {"parameter:pattern:spacing:1","Rozteč pole",15,"mm",false," 2"},
                {"parameter:pattern:angle","Úhel pole",90,"°",true,""},
                {"parameter:side0_up_to_length_correction","Korekce délky",-2,"mm",false,""},
                {"parameter:side1_up_to_angle_correction","Korekce úhlu",5,"°",true,""}}) {
                std::vector<kernel::ViewerDimension> values(1);auto& value=values[0];
                value.reference={"label-test",item.key,{}};value.value=item.value;value.label_only=true;
                value.unit_suffix=item.unit;if(item.angle)value.kind=kernel::ViewerDimensionKind::Angular;
                app::localize_parameter_value_labels(values,[](const char* text){return QObject::tr(text);});
                const auto expected=QObject::tr(item.label)+QString::fromUtf8(item.index)+": "+QString::number(item.value)+QString::fromUtf8(item.unit);
                check(QString::fromStdString(viewer::dimension_unit_presentation(value,3,{}).text())==expected,
                    "Numeric helper name, value or units differ across languages");
                check(value.value==item.value&&value.reference.semantic_key==item.key,"Named helper changed its numeric binding");
            }
        }
        application.processEvents();
        {
            auto pending=document::PartDocument::create_sweep2d_container();
            auto path=sketcher::Sketch::from_serialized(pending.sweep2d.path_sketch);
            static_cast<void>(path.add_segment(0,0,10,0));
            static_cast<void>(path.add_segment(0,0,0,10));
            static_cast<void>(path.add_segment(0,0,-10,0));pending.sweep2d.path_sketch=path.serialized();
            app::Sweep2DDialog dialog(pending,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            const auto expected=QObject::tr("Dráha není platná: %1").arg(
                QObject::tr("Vodicí dráha se větví nebo má neplatné spojení"));
            const auto labels=dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(labels,[&](const auto* label){return label->text()==expected;}),
                "Invalid path explanation did not follow the selected language");
            dialog.reject();
        }
        for(const auto* key:{
            "Stejný poloměr: vyberte kružnici nebo oblouk v této skice.",
            "Vodicí dráha se větví nebo má neplatné spojení",
            "IGES export failed",
            "Cannot initialize document fingerprint",
            "Cannot finish document fingerprint",
            "Calculated history boundary does not match its parameters",
            "The embedded frame has no unique Family variant for this sheet format. Select a matching frame variant first.",
            "Model export supports STEP, IGES, STL and DXF.",
            "DXF (*.dxf);;STEP (*.step *.stp);;IGES (*.igs *.iges);;STL (*.stl);;PNG (*.png);;JPEG (*.jpg *.jpeg)",
            "Uložit kopii dokumentu včetně navázaného modelu nebo výkresů; původní dokument zůstane otevřený.",
            "Uložit nezávislou kopii včetně navázaného modelu nebo výkresů: save_as cesta.",
            "Zdrojový dokument výkresu nelze otevřít.",
            "The source file does not contain the requested model or evaluated family variant."})
            check(QObject::tr(key)==settings.qt_translations.value(key),"Paired Save Copy text did not follow the selected language");
        auto* activity_indicator = ui::OperationActivity::create_confirmation_indicator(&parent);
        check(activity_indicator->findChild<QLabel*>()->text() == settings.qt_translations.value("Pracuji…"),
              "Operation confirmation indicator is not localized");
        delete activity_indicator;
        check(ui::operation_elapsed_text("Import",12000)==settings.qt_translations.value("%1 — %2 s").arg("Import","12"),
              "Operation elapsed seconds are not localized");
        for(bool sheet:{false,true}) {
            auto feature=document::PartDocument::create_revolution_container("rotation-sketch");
            feature.revolution.sheet_metal=sheet;
            app::PrimitivePropertiesDialog dialog(feature,false,false,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            auto* direction=dialog.findChild<QComboBox*>("extrusionDirection");
            check(direction&&direction->itemData(0)=="forward"&&direction->itemData(1)=="reverse","Rotation labels changed persisted direction values");
            check(!direction->itemIcon(0).isNull()&&!direction->itemIcon(1).isNull(),"Rotation direction icons missing");
            check(direction->itemText(0)==settings.qt_translations.value("Po směru hodinových ručiček")&&
                direction->itemText(1)==settings.qt_translations.value("Proti směru hodinových ručiček"),"Rotation directions are untranslated");
            const auto labels=dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(labels,[&](auto* l){return l->text()==settings.qt_translations.value("Směr rotace");}),"Rotation direction row is untranslated");
            for(int index:{1,0,1}){direction->setCurrentIndex(index);check((dialog.pending_value().revolution.direction==document::ExtrusionDirection::Reverse)==(index==1),"Rotation direction label changed the pending value");}
        }
        for(const bool fillet:{true,false}) {
            const std::vector<kernel::EdgeReference> seed{{"source","edge",{}}};
            auto feature=fillet?document::PartDocument::create_fillet_container(seed):
                document::PartDocument::create_chamfer_container(seed);
            feature.edge_treatment.routes.clear();
            feature.edge_treatment.route_end_faces.clear();
            app::PrimitivePropertiesDialog dialog(feature,false,false,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            dialog.show();
            auto* label=dialog.findChild<QLabel*>("featureValidationError");
            check(label,"Treatment input prompt is missing");
            for(const auto* theme:{"light","dark","light"}) {
                auto appearance=settings;appearance.theme=theme;
                app::apply_application_appearance(application,appearance);
                dialog.set_edge_treatment_preview_error(QObject::tr("Select at least one input edge route."),true);
                application.processEvents();
                check(label->text()==settings.qt_translations.value("Select at least one input edge route.")&&
                    label->palette().color(QPalette::WindowText)==QColor("#4DD811")&&
                    !dialog.buttons()->button(QDialogButtonBox::Ok)->isEnabled(),
                    "Treatment selection prompt is untranslated, alarming or permits an empty commit");
                dialog.set_edge_treatment_preview_error(QObject::tr("Edge treatment requires a calculated input body."));
                application.processEvents();
                check(label->palette().color(QPalette::WindowText)==QColor("#c64b4b"),
                    "Treatment calculation error lost its warning color");
            }
            app::apply_application_appearance(application,settings);
            dialog.hide();
        }
        {
            auto feature=document::create_sheet_form();
            feature.sheet_form=document::copy_sheet_form_definition(document::read_sheet_form_definition(
                factory/"lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/VentilationWindow.prtz"));
            feature.placement.references={{{},"sheet","face"},{{},"origin","origin:point"},{{},"origin","origin:plane:yz"}};
            app::PrimitivePropertiesDialog dialog(feature,false,false,[](auto){},&parent);
            check(dialog.windowTitle()==settings.qt_translations.value("Form Properties"),"Form title is not localized");
            check(dialog.findChild<QPushButton*>("sheetFormReplaceDefinition")->text()==settings.qt_translations.value("Replace definition…"),
                "FORM definition replacement is not localized");
            const auto labels=dialog.findChildren<QLabel*>();
            for(const auto* key:{"Form placement","In-plane angle"})
                check(std::ranges::any_of(labels,[&](auto* label){return label->text()==settings.qt_translations.value(key);}),"Form placement label is not localized");
            auto* references=dialog.findChild<QTableWidget*>("primitiveReferenceTable");
            check(references&&references->rowCount()==3,"Form placement rows missing");
            check(references->item(0,1)->text()==settings.qt_translations.value("Plocha")&&
                references->item(1,1)->text()==settings.qt_translations.value("Bod")&&
                references->item(2,1)->text()==settings.qt_translations.value("Rovina %1").arg("YZ"),
                "Reopened Form reference labels are not localized");
            int row=0;for(const auto* key:{"Sheet face","Position 1","Position 2"})
                check(references->item(row++,1)->toolTip()==settings.qt_translations.value(key),"Form reference role tooltip is not localized");
            check(dialog.findChild<QDoubleSpinBox*>("sheetFormOffset1")->toolTip()==settings.qt_translations.value(
                "Signed distance to a line or plane. A point sets sheet-plane X in row 2 or Z in row 3."),"Form offset tooltip is not localized");
            check(std::ranges::any_of(labels,[&](auto* label){return label->text()==settings.qt_translations.value("Form definition");}),
                "FORM definition label is not localized");
            const auto corner_source=document::read_sheet_form_definition(
                factory/"lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/CornerGusset90.prtz");
            auto corner=document::create_sheet_form();corner.sheet_form=document::copy_sheet_form_definition(corner_source);
            app::PrimitivePropertiesDialog corner_dialog(corner,false,true,[](auto){},&parent);
            corner_dialog.setAttribute(Qt::WA_DeleteOnClose,false);corner_dialog.show();application.processEvents();
            const auto* corner_rows=corner_dialog.findChild<QTableWidget*>("primitiveReferenceTable");
            int corner_row=0;for(const auto* key:{"First outer sheet face","Second outer sheet face","Position along bend"})
                check(corner_rows->item(corner_row++,1)->toolTip()==settings.qt_translations.value(key),"Corner reference tooltip is untranslated");
            check(corner_dialog.findChild<QDoubleSpinBox*>("sheetFormOffset2")->toolTip()==settings.qt_translations.value(
                "Signed distance along the bend axis. Select a point or a transverse line or plane."),"Corner station tooltip is untranslated");
            const auto error="Corner FORM cannot fit the prescribed transition radii. Change the bend radius or the definition.";
            check(QObject::tr(error)==settings.qt_translations.value(error),"Corner transition error is untranslated");corner_dialog.hide();
        }
        check(QObject::tr("Disconnected centerline source segments")==
                settings.qt_translations.value("Disconnected centerline source segments"),
            "Axis continuity error did not follow the selected UI language");
        {
            const auto part=document::PartDocument::create_default();app::DocumentToolData data;
            data.units=part.document_units;data.precision=part.document_precision;
            app::FileSettingsDialog dialog(data,[](auto){throw document::RelationError(7,3,"Cannot safely convert relation units.","width");},settings,&parent);
            const auto* annotation_note=dialog.findChild<QLabel*>("fileAnnotationUnitsNote");
            check(annotation_note&&annotation_note->text()==settings.qt_translations.value("Manufacturing limits remain unchanged. ≈ marks an approximate secondary value when exact conversion is not possible."),"Annotation conversion policy is untranslated");
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            dialog.buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            const auto expected=settings.qt_translations.value("Line %1: %2 %3").arg(7).arg(settings.qt_translations.value("Cannot safely convert relation units."),"width");
            const auto labels=dialog.findChildren<QLabel*>();
            check(dialog.isVisible()&&std::ranges::any_of(labels,[&](auto* label){return label->text()==expected;}),"Settings unit conversion error is not localized or closes the dialog");
            dialog.reject();
        }
        {
            sketcher::SketchDimension dimension{"units",sketcher::DimensionKind::Distance,"first","second",10};
            app::SketchDimensionPropertiesDialog dialog(dimension,sketcher::SketchPlane::XY,true,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            auto* field=dialog.findChild<QDoubleSpinBox*>("sketchDimensionValue");
            for(const auto& [input,message]:std::array<std::pair<const char*,const char*>,2>{{
                    {"1rad","Unit does not match the dimension."},{"nonsense","Invalid numeric expression."}}}) {
                field->findChild<QLineEdit*>()->setText(input);
                dialog.buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
                const auto labels=dialog.findChildren<QLabel*>();
                check(std::ranges::any_of(labels,[&](auto* label){return label->text()==settings.qt_translations.value(message);}),
                    "Unit input validation is not translated in the dimension dialog");
            }
            dialog.reject();
        }
        {
            const auto check_modes=[&](auto& dialog,const char* mode_name,const char* thickness_name) {
                dialog.show();application.processEvents();
                auto* mode=dialog.template findChild<QComboBox*>(mode_name);
                auto* thickness=dialog.template findChild<QDoubleSpinBox*>(thickness_name);
                check(mode&&thickness&&mode->count()==3,"Sweep result controls missing");
                for(int index=0;index<mode->count();++index)
                    check(!mode->itemIcon(index).isNull(),"Sweep result icon is missing");
                check(mode->itemText(2)==settings.qt_translations.value("Plocha"),"Sweep Surface result is not localized");
                mode->setCurrentIndex(1);application.processEvents();
                check(thickness->isVisible(),"Thin thickness is hidden");
                mode->setCurrentIndex(2);application.processEvents();
                const auto surface=[&] {if constexpr(requires{dialog.pending;})return dialog.pending.is_surface_result();
                    else return dialog.pending_sweep_value().is_surface_result();};
                check(surface()&&!thickness->isVisible(),"Surface mode did not update pending result");
                auto* subtract=dialog.template findChild<QPushButton*>("primitiveSubtractOperation");
                if(!subtract)subtract=dialog.template findChild<QPushButton*>("sweep3DSubtractOperation");
                check(subtract&&!subtract->isEnabled(),"Surface subtraction is offered");
                check(!subtract->icon().isNull()&&subtract->height()==44&&subtract->styleSheet().contains("border-radius:6px"),
                    "Sweep operation appearance differs from Extrusion");
                check(subtract->text()==settings.qt_translations.value("Odečíst"),"Sweep operation is not localized");
                mode->setCurrentIndex(0);application.processEvents();
                check(!surface()&&!thickness->isVisible(),"Solid mode did not restore controls");
                mode->setCurrentIndex(2);dialog.buttons()->button(QDialogButtonBox::Ok)->click();
                check(!dialog.isVisible(),"Surface OK did not close properties");
            };
            int committed=0;
            const auto commit=[&](auto value){check(value.is_surface_result(),"Properties committed wrong result mode");++committed;};
            app::HelicalSweepDialog helical(test_support::sweep_fixture(document::FeatureKind::HelicalSweep),commit,&parent);
            helical.setAttribute(Qt::WA_DeleteOnClose,false);
            const auto unit=ui::document_unit(&helical,"Length","mm");
            const double unit_scale=document::length_unit_mm(unit.toStdString());
            const auto number=[&](double v){return helical.locale().toString(v/unit_scale,'f',ui::numeric_decimal_places(&helical));};
            check(!helical.findChild<QTableWidget*>("helicalCircle")&&
                helical.findChild<QTableWidget*>("helicalStartPoint")->item(0,2)->text()==
                settings.qt_translations.value("Bod %1 [%2; %3] %4").arg(1).arg(number(10),number(0),unit),
                "Helical choice descriptions are not localized");
            {
                app::HelicalSweepDialog empty(document::PartDocument::create_helical_sweep_container(),[](auto){},&parent);
                empty.setAttribute(Qt::WA_DeleteOnClose,false);empty.set_status({});empty.show();application.processEvents();
                const auto instruction=settings.qt_translations.value("V první skice nakreslete jeden uzavřený základní obrys a vyberte jeho počáteční bod. Pomocné čáry označte jako konstrukční.");
                check(!instruction.isEmpty()&&std::ranges::any_of(empty.findChildren<QLabel*>(),[&](auto* label){return label->text()==instruction;}),
                    "Automatic base-circle instruction is not localized");
                auto mixed=sketcher::Sketch::from_serialized(empty.pending.helical.sketches[0]);
                static_cast<void>(mixed.add_circle(0,0,10));static_cast<void>(mixed.add_segment(30,0,40,0));
                empty.set_sketch(0,mixed);
                check(empty.pending.helical.circle_id.empty(),"New H base silently ignored a second authored contour");
                mixed.segments.front().construction=true;empty.set_sketch(0,mixed);
                check(empty.pending.helical.circle_id==mixed.circles.front().id,"Sole circle with construction helper was not accepted");
                mixed.segments.front().construction=false;empty.set_sketch(0,mixed);
                check(empty.pending.helical.circle_id.empty(),"Edited H base silently retained a subset circle");
                mixed.segments.front().construction=true;empty.set_sketch(0,mixed);
                auto broken=empty.pending;broken.helical.circle_id="missing-circle";
                app::HelicalSweepDialog missing(broken,[](auto){},&parent);
                check(missing.pending.helical.circle_id=="missing-circle","Opening H Properties silently replaced a lost circle identity");
                empty.reject();application.processEvents();
            }
            auto profile=sketcher::Sketch::create_default();static_cast<void>(profile.add_segment(0,0,25.4,50.8));
            app::SweepPointOrderDialog order(profile,{},false,[](auto,bool){},&parent,true);order.setAttribute(Qt::WA_DeleteOnClose,false);
            check(order.findChild<QCheckBox*>("sweepCorrespondenceReversed")->text()==settings.qt_translations.value("Obrátit směr")&&
                order.findChild<QPushButton*>("sweepPickPointOrder")->text()==settings.qt_translations.value("Vybrat ve View"),"Point-order View controls are untranslated");
            auto* coordinates=order.findChild<QTableWidget*>();
            check(coordinates->horizontalHeaderItem(1)->text()==settings.qt_translations.value("X [%1]").arg(unit)&&
                coordinates->horizontalHeaderItem(2)->text()==settings.qt_translations.value("Y [%1]").arg(unit),
                "Profile coordinate unit headers are not localized");
            app::ConstructionPropertiesDialog curve(document::PartDocument::create_construction(document::ConstructionKind::Curve3D),false,[](auto){},&parent);
            curve.setAttribute(Qt::WA_DeleteOnClose,false);
            auto* curve_type=curve.findChild<QComboBox*>("curve3DType");
            for(int index=0;index<curve_type->count();++index)
                check(!curve_type->itemIcon(index).isNull(),"3D curve type icon is missing");
            check(curve.findChild<QTableWidget*>("curve3DPoints")->horizontalHeaderItem(5)->text()==
                settings.qt_translations.value("R [%1]").arg(unit),"Curve radius unit header is not localized");
            auto* base_plane=helical.findChild<QComboBox*>("helicalBasePlane");
            check(base_plane&&base_plane->count()==3,"Helical own-plane combo missing");
            auto* base_offset=helical.findChild<QDoubleSpinBox*>("helicalBaseOffset");
            base_offset->setValue(-7);
            const auto placement=helical.pending.placement;
            for(int index:{1,2,0}) {
                base_plane->setCurrentIndex(index);
                document::PartDocument::reframe_helical_sketches(helical.pending);
                const auto base=sketcher::Sketch::from_serialized(helical.pending.helical.sketches[0]);
                const auto guide=sketcher::Sketch::from_serialized(helical.pending.helical.sketches[1]);
                check(base.plane==static_cast<sketcher::SketchPlane>(index)&&base.plane_offset==-7&&helical.pending.placement==placement,
                    "Helical plane selection lost offset or changed container placement");
                check(std::abs(base.resolved_normal.x-guide.resolved_y_axis.x)<1e-9&&
                    std::abs(base.resolved_normal.y-guide.resolved_y_axis.y)<1e-9&&
                    std::abs(base.resolved_normal.z-guide.resolved_y_axis.z)<1e-9,"Radial guide did not follow base plane");
            }
            helical.show();application.processEvents();
            auto* handedness=helical.findChild<QComboBox*>("helicalHandedness");
            check(handedness&&!handedness->itemIcon(0).isNull()&&!handedness->itemIcon(1).isNull(),"Helical direction icons are missing");
            auto* result=helical.findChild<QComboBox*>("helicalResultType");
            auto* plane_selector=helical.findChild<QWidget*>("helicalBasePlaneSelector");
            auto* plane_group=helical.findChild<QGroupBox*>("helicalPlaneGroup");
            auto* sketch_group=helical.findChild<QGroupBox*>("helicalSketchGroup");
            const auto top=[&](QWidget* control){return control->mapTo(&helical,QPoint{}).y();};
            check(plane_selector&&plane_group&&sketch_group&&top(plane_group)==top(sketch_group)&&
                    top(plane_selector)<top(base_offset)&&top(base_offset)<top(helical.findChild<QPushButton*>("helicalSketch2"))&&
                    top(helical.findChild<QPushButton*>("helicalSketch2"))<top(result),
                "Helical base Plane/Sketch groups must precede the remaining Sketches and result");
            check(plane_group->title()==settings.qt_translations.value("Rovina")&&
                sketch_group->title()==settings.qt_translations.value("Skica"),"Helical Plane/Sketch groups are not localized");
            check_modes(helical,"helicalResultType","helicalThickness");
            app::Sweep2DDialog planar(test_support::sweep_fixture(document::FeatureKind::Sweep2D),commit,&parent);
            planar.setAttribute(Qt::WA_DeleteOnClose,false);
            check_modes(planar,"sweep2dResultType","sweep2dThickness");
            app::ConstructionPropertiesDialog spatial(test_support::sweep_fixture(document::FeatureKind::Sweep3D),false,true,commit,&parent);
            spatial.setAttribute(Qt::WA_DeleteOnClose,false);
            check_modes(spatial,"sweep3DResultType","sweep3DThickness");
            check(committed==3,"Surface dialogs did not each commit once");
            app::HelicalSweepDialog invalid(test_support::sweep_fixture(document::FeatureKind::HelicalSweep),
                [](auto){throw std::runtime_error("Tloušťka uzavírá kruhový profil");},&parent);
            invalid.setAttribute(Qt::WA_DeleteOnClose,false);invalid.show();application.processEvents();
            invalid.buttons()->button(QDialogButtonBox::Ok)->click();
            const auto labels=invalid.findChildren<QLabel*>();
            check(invalid.isVisible()&&std::ranges::any_of(labels,[&](auto* label){return label->text()==settings.qt_translations.value("Tloušťka uzavírá kruhový profil");}),
                "Sweep calculation error is not localized or closed the failed edit");
            invalid.buttons()->button(QDialogButtonBox::Cancel)->click();
        }
        {
            app::PrimitivePropertiesDialog opening(document::PartDocument::create_thread_container(),false,false,[](auto){},&parent);
            opening.setAttribute(Qt::WA_DeleteOnClose,false);opening.show();application.processEvents();
            auto* swap=opening.findChild<QPushButton*>("openingSwapSides");
            auto* direction=opening.findChild<QComboBox*>("openingDirection");
            auto* size=opening.findChild<QComboBox*>("threadSize");
            check(swap&&swap->text()==settings.qt_translations.value("Prohodit strany")&&!swap->icon().isNull()&&
                direction&&direction->isHidden()&&swap->y()>size->parentWidget()->y(),"Opening direction action is missing, untranslated or above its size");
            const auto before=opening.pending_value();swap->click();
            check(opening.pending_value().thread.direction!=before.thread.direction,"Opening swap did not reverse direction");
            swap->click();check(opening.pending_value()==before,"Two opening swaps changed other parameters");
            opening.hide();
            app::ShaftThreadDialog shaft(document::PartDocument::create_shaft_thread_container(),[](auto){},&parent);
            shaft.setAttribute(Qt::WA_DeleteOnClose,false);shaft.show();application.processEvents();
            auto* end=shaft.findChild<QComboBox*>("shaftThreadEnd");
            for(int index=0;index<end->count();++index)check(!end->itemIcon(index).isNull(),"Shaft thread termination icon is missing");
            shaft.hide();
        }
        {
            const auto icons=[&](const QWidget& widget,const char* name) {
                auto* combo=widget.findChild<QComboBox*>(name);
                check(combo&&combo->count()>0,"Requested icon menu is missing");
                for(int index=0;index<combo->count();++index)
                    check(!combo->itemIcon(index).isNull(),"Requested menu item icon is missing");
            };
            app::MechGrooveParameterPanel groove({},&parent);icons(groove,"mechGrooveProfile");
            app::WrappingParameterPanel wrap({},&parent);icons(wrap,"wrappingOutput");
            app::LoftDialog loft(document::create_loft(),[](auto){},true,&parent);
            icons(loft,"loftResultType");
            app::PrimitivePropertiesDialog twist(document::PartDocument::create_twisted_sheet_container(),false,false,[](auto){},&parent);
            icons(twist,"twistedSheetDirection");
            auto cut=document::PartDocument::create_extrusion_container("cut-sketch");cut.extrusion.sheet_cut=true;
            app::PrimitivePropertiesDialog cut_dialog(cut,false,true,[](auto){},&parent);
            icons(cut_dialog,"extrusionForwardEndCondition");icons(cut_dialog,"extrusionReverseEndCondition");
            for(auto* button:cut_dialog.findChildren<QPushButton*>())
                if(button->text()==settings.qt_translations.value("Přepnout")||button->text()==settings.qt_translations.value("Obrátit"))
                    check(!button->icon().isNull(),"Sheet cut switch icon is missing");
        }
        {
            const auto nested=directory.filePath("nested-"+languages[language]);
            check(QDir().mkpath(nested), "Cannot create directory navigation fixture");
            bool inspected = false;
            bool labels_match = true;
            QTimer chooser_ready;
            chooser_ready.setInterval(10);
            QObject::connect(&chooser_ready, &QTimer::timeout, &parent, [&] {
                auto* chooser = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if (!chooser) return;
                chooser_ready.stop();
                auto* buttons = chooser->findChild<QDialogButtonBox*>();
                auto* accept = buttons ? buttons->button(QDialogButtonBox::Open) : nullptr;
                auto* name = chooser->findChild<QLineEdit*>("fileNameEdit");
                inspected = accept && name;
                const auto verify_label = [&](const char* stage) {
                    if (accept && accept->text() != settings.translations.value("button.select"))
                        std::cerr << "Directory label: " << accept->text().toStdString()
                            << "; stage: " << stage << "; expected: " << settings.translations.value("button.select").toStdString() << '\n';
                    labels_match &= accept && accept->text() == settings.translations.value("button.select");
                };
                verify_label("initial");
                chooser->setDirectory(nested);
                if (name) name->setText(".");
                verify_label("nested");
                chooser->setDirectory(directory.path());
                if (name) name->setText(".");
                verify_label("parent");
                chooser->reject();
            });
            chooser_ready.start();
            const auto selected = app::choose_directory(&parent, "Directory translation test",
                directory.path(), settings.translations);
            check(inspected && selected.isEmpty(), "Directory chooser inspection or Cancel failed");
            check(labels_match, "Directory navigation replaced the translated Select button");
        }
        {
            app::RelationsDialog dialog({},"",[](auto){},settings,&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            const auto localized_icon=[&](const char* id,const char* label){
                const auto* button=dialog.findChild<QPushButton*>(id);
                const auto expected=settings.qt_translations.value(label);
                check(button&&!button->icon().isNull()&&!expected.isEmpty()&&
                      button->toolTip()==expected&&button->accessibleName()==expected,id);
            };
            localized_icon("relationsPickDimension","Insert dimension from View");
            localized_icon("relationsImport","Import text…");
            localized_icon("relationsExport","Export text…");
            localized_icon("relationsInsertText","Insert text…");
            localized_icon("relationsMeasurements","Part measurements");
            const auto* port=dialog.findChild<QPushButton*>("relationRoutingPort");
            const auto* refs=dialog.findChild<QTableWidget*>("routingPortReferences");
            check(port&&!port->icon().isNull()&&port->text()==settings.qt_translations.value("Routing port")&&refs,
                  "Missing localized routing port");
            int field=0;
            for(const auto* label:{"Seating face","Axis or cylindrical face","Clocking direction (optional)"})
                check(refs->item(field++,0)->text()==settings.qt_translations.value(label),label);
            auto* editor=dialog.findChild<QPlainTextEdit*>("relationsEditor");editor->setPlainText("d42 = 1\nlabel = d42 & model.mass\nmass = model.mass\n");
            dialog.set_relation_inputs({{"model.mass",{{1.,{0,0,1}},false,true}}});
            const auto* diagnostic=dialog.findChild<QLabel*>("relationsUnavailableDimensions");
            const auto expected=settings.qt_translations.value("Line %1: %2 %3").arg(1).arg(settings.qt_translations.value("This relation refers to an unavailable dimension and will be skipped."),"d42");
            check(diagnostic&&!diagnostic->isHidden()&&diagnostic->text()==expected,"Unavailable dimension diagnostic is untranslated");
            check(editor->extraSelections().size()==2,"Unavailable relation rows are not both marked");
            auto* lengths=dialog.findChild<QPushButton*>("relationsMeasurements");
            check(lengths&&lengths->isHidden(),"Assembly shows Part measurements");
            document::RelationInputs inputs;
            for(const auto* name:{"model.stock_length","model.box_x","model.box_y","model.box_z"})
                inputs[name]={{1.,{1,0,0}},false,true};
            dialog.set_relation_inputs(inputs);
            check(!lengths->isHidden()&&lengths->toolTip()==settings.qt_translations.value("Part measurements"),
                  "Missing localized Part measurements");
            const auto actions=lengths->menu()->actions();
            check(actions.size()==4&&actions[0]->text().startsWith(settings.qt_translations.value("Stock length including mitres")),
                  "Missing localized stock length");
            editor->clear();
            int i=0;
            for(const auto* key:{"model.stock_length","model.box_x","model.box_y","model.box_z"}){
                const QString axis=QString::fromLatin1(key).right(1).toUpper();
                if(i)check(actions[i]->text().startsWith(settings.qt_translations.value("Bounding box along %1").arg(axis)),
                           "Missing localized Part box axis");
                editor->insertPlainText(i?"B"+axis+" = ":"L = ");
                actions[i]->trigger();
                check(editor->toPlainText().endsWith(key),"Wrong measurement inserted");
                editor->insertPlainText(i++?"\n":" + 5\n");
            }
            dialog.set_relation_inputs(inputs);
            check(diagnostic->isHidden()&&editor->extraSelections().isEmpty(),"Part measurements diagnosed as missing");
            if(const auto dir=qEnvironmentVariable("ZIMA_RELATIONS_GUIDE");!dir.isEmpty()){
                dialog.resize(970,420);dialog.show();application.processEvents();
                check(dialog.grab().save(dir+"/length-"+languages[language]+".png"),"Relations screenshot failed");
                dialog.hide();
            }
        }
        for(auto kind:{assembly::MateReferenceKind::SphereFace,assembly::MateReferenceKind::CylinderFace}) {
            assembly::PartOccurrence occurrence;occurrence.name="Tangent component";
            occurrence.placement_references={{assembly::MateKind::Tangent,
                {kind,{},"round","round-face"},
                {assembly::MateReferenceKind::Face,{},"plane","plane-face"}}};
            app::ComponentPropertiesDialog dialog(occurrence,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            auto* table=dialog.findChild<QTableWidget*>("componentPlacementTable");
            auto* type=qobject_cast<QComboBox*>(table->cellWidget(0,3));
            check(type && type->count()==1 && type->currentText()==settings.qt_translations.value("Tečná"),"Tangent mate type is untranslated or offers incompatible equations");
            const auto text=settings.qt_translations.value("Přepnout stranu tečného dotyku s rovinou");
            bool found=false;for(auto* child:table->cellWidget(0,5)->findChildren<QWidget*>())if(child->toolTip()==text)found=true;
            check(found,"Tangent side tooltip is untranslated");
            check(!table->cellWidget(0,4)->isEnabled(),"Tangent offset is editable");
            check(!dialog.findChild<QToolButton*>("mateLimitsButton0")->isEnabled(),"Tangent limits are editable");
        }
        {
            assembly::PartOccurrence occurrence;occurrence.name="Bounded component";
            occurrence.placement_references={{assembly::MateKind::PlaneAngle,
                {assembly::MateReferenceKind::Face,{},"source","face"},
                {assembly::MateReferenceKind::Face,{},"target","face"},450.}};
            app::ComponentPropertiesDialog dialog(occurrence,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            dialog.findChild<QToolButton*>("mateLimitsButton0")->click();application.processEvents();
            QDialog* limits{};for(auto* child:parent.findChildren<QDialog*>("mateLimitsDialog"))if(child->isVisible())limits=child;
            check(limits,"Translated Assembly limits window did not open");
            auto* lower=limits->findChild<QDoubleSpinBox*>("mateLowerLimit");
            auto* upper=limits->findChild<QDoubleSpinBox*>("mateUpperLimit");
            check(lower&&upper&&upper->mapTo(limits,QPoint{}).y()<lower->mapTo(limits,QPoint{}).y(),"Translated limits order is reversed");
            check(lower->toolTip()==settings.qt_translations.value("Šipka nahoru snižuje dolní mez; šipka dolů ji zvyšuje."),
                "Lower-stop arrow tooltip is untranslated");
            check(lower->text().contains(lower->locale().negativeSign()),"Translated default lower stop lost negative zero");
            check(limits->findChild<QDoubleSpinBox*>("mateCurrentValue")->value()==450.,"Translated angle field clips multiple turns");
            limits->reject();dialog.hide();application.processEvents();
        }
        {
            assembly::PartOccurrence occurrence;occurrence.name="Source";
            occurrence.placement={12.25,-3.5,7.125,15.,-20.,35.};
            app::ComponentPropertiesDialog dialog(occurrence,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            auto* option=dialog.findChild<QCheckBox*>("componentBomIgnoreVariant");
            check(option&&option->text()==settings.qt_translations.value("V kusovníku ignorovat variantu"),"Component BOM option is untranslated");
            check(option->toolTip()==settings.qt_translations.value("Použít název zdrojového souboru a sloučit jeho označené varianty do jedné položky kusovníku. Strom a geometrie se nemění."),"Component BOM tooltip is untranslated");
            auto* toggle=dialog.findChild<QPushButton*>("numericPlacementToggle");
            auto* panel=dialog.findChild<QWidget*>("componentPlacementNumericPanel");
            check(toggle&&panel&&toggle->text()==settings.qt_translations.value("Číselné umístění")&&
                toggle->toolTip()==settings.qt_translations.value("Zobrazit nebo skrýt číselné nastavení umístění"),
                "Numeric placement disclosure is untranslated");
            int previews{};dialog.set_preview_callback([&](const auto&){++previews;});
            // Installing the callback publishes the required initial preview.
            // Disclosure must not publish another one.
            previews=0;
            const auto before=dialog.pending_value().placement;
            dialog.show();for(int i=0;i<8;++i)application.processEvents();
            const int collapsed_height=dialog.height();
            check(panel->isHidden()&&!toggle->isChecked(),"Component coordinates did not start collapsed");
            toggle->click();for(int i=0;i<8;++i)application.processEvents();
            check(panel->isVisible(),"Component coordinates did not expand");
            toggle->click();for(int i=0;i<8;++i)application.processEvents();
            check(panel->isHidden()&&dialog.pending_value().placement==before&&previews==0,
                "Disclosure changed the authored placement or recalculated its preview");
            check(dialog.height()==collapsed_height,"Component coordinates left empty height after collapsing");
            dialog.hide();
        }
        {
            document::FamilyTable model;model.instances={{"Base",{},"stable-row",false,{{"en","English label"},{"cs","Cesky popisek"}}}};
            app::DocumentToolData data;data.family_table=document::serialize_family_table(model);
            document::FamilyTable stored;bool accepted=false;
            app::FamilyTableDialog dialog("Generic",data,[&](auto value){stored=document::parse_family_table(value.family_table);accepted=true;},settings,&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            auto* table=dialog.findChild<QTableWidget*>("familyTableTable");
            auto* language_box=dialog.findChild<QComboBox*>("familyLabelLanguage");
            check(language_box&&language_box->count()==languages.size()&&!language_box->isEditable()&&language_box->currentText()==settings.language,"Family label language is not restricted or does not follow initial settings");
            check(table->horizontalHeaderItem(2)->text()==settings.qt_translations.value("Sdílený")&&table->horizontalHeaderItem(3)->text()==settings.qt_translations.value("Lokalizace"),"Family localization headers are untranslated");
            const auto labels=dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(labels,[&](auto* label){return label->text()==settings.qt_translations.value("Jazyk popisků");}),"Family label language caption is untranslated");
            language_box->setCurrentText("en");table->item(1,3)->setText("Authored English");
            language_box->setCurrentText("de");table->item(1,3)->setText("Deutsch");
            language_box->setCurrentText("en");check(table->item(1,3)->text()=="Authored English","Changing language discarded pending labels");
            table->item(1,2)->setCheckState(Qt::Checked);
            check(!table->item(1,3)->flags().testFlag(Qt::ItemIsEditable),"Shared Family label remains editable");
            language_box->setCurrentText("de");table->item(1,2)->setCheckState(Qt::Unchecked);
            check(table->item(1,3)->text()=="Deutsch"&&table->item(1,3)->flags().testFlag(Qt::ItemIsEditable),"Shared toggle lost translations");
            table->item(1,3)->setText("");language_box->setCurrentText("cs");
            table->item(1,1)->setText("Renamed");
            dialog.buttons()->button(QDialogButtonBox::Ok)->click();
            check(accepted&&stored.instances.size()==1&&stored.instances.front().id=="stable-row"&&stored.instances.front().name=="Renamed"&&
                stored.instances.front().labels.at("en")=="Authored English"&&stored.instances.front().labels.at("cs")=="Cesky popisek"&&
                !stored.instances.front().labels.contains("de")&&stored.instances.front().values.empty()&&!stored.instances.front().shared_name,
                "Family localization OK changed identity, values, or pending translations");
            data.family_table=document::serialize_family_table(stored);accepted=false;
            app::FamilyTableDialog reopened("Generic",data,[&](auto value){check(value.family_table==data.family_table,"Unchanged Family UI modified its data");accepted=true;},settings,&parent);
            reopened.setAttribute(Qt::WA_DeleteOnClose,false);reopened.buttons()->button(QDialogButtonBox::Ok)->click();
            check(accepted,"Reopened Family did not confirm");accepted=false;
            app::FamilyTableDialog cancelled("Generic",data,[&](auto){accepted=true;},settings,&parent);
            cancelled.setAttribute(Qt::WA_DeleteOnClose,false);
            cancelled.findChild<QTableWidget*>("familyTableTable")->item(1,3)->setText("Discard");
            cancelled.findChild<QComboBox*>("familyLabelLanguage")->setCurrentText("fr");
            cancelled.buttons()->button(QDialogButtonBox::Cancel)->click();check(!accepted,"Family Cancel committed labels");
        }
        {
            document::FamilyTable model;model.columns={"d1"};
            model.bindings["d1"]={"dimension","owner","parameter:length"};
            model.instances={{"Variant",{{"d1","12.5"}},"row"}};
            app::DocumentToolData data;data.family_table=document::serialize_family_table(model);bool accepted=false;
            app::FamilyTableDialog dialog("Base",data,[&](auto){accepted=true;},settings,&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            dialog.set_references({{model.bindings.at("d1"),"d1","Feature","12.5","in",25.4}});
            dialog.show();application.processEvents();
            const auto expected=settings.qt_translations.value("Invalid value in row %1, column %2.").arg(1).arg("d1");
            for(const auto* input:{"1rad","1/0","1e309","unknown"}) {
                dialog.findChild<QTableWidget*>("familyTableTable")->item(1,4)->setText(input);
                dialog.buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
                const auto labels=dialog.findChildren<QLabel*>();
                check(!accepted&&dialog.isVisible()&&std::ranges::any_of(labels,[&](auto* label){return label->text()==expected;}),
                    "Family unit validation is not localized, lost row/column context, or committed invalid input");
            }
            dialog.reject();
        }
        {
            const auto definition=symbols::Definition::load(factory/"symbols/surface-texture/ZE-SURFACE-TEXTURE-ISO21920.symz");
            bool accepted=false;
            app::SymbolFamilyDialog dialog(definition,[&](auto value){check(value.serialized()==definition.serialized(),"Localized Family Table changed an untouched definition");accepted=true;},&parent);dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            dialog.show();application.processEvents();
            check(!dialog.findChild<QPushButton*>("symbolSketchAdd"),"Symbol Family bypasses ordinary Body Sketch creation");
            auto* table=dialog.findChild<QTableWidget*>("symbolFamilyTable");
            check(table->item(0,0)->text()==settings.qt_translations.value("Způsob výroby neurčen"),"Roughness variant is untranslated");
            check(table->horizontalHeaderItem(table->columnCount()-1)->text()==settings.qt_translations.value("Text")+": "+settings.qt_translations.value("Drsnost"),"Roughness field is untranslated");
            dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            check(accepted,"Localized Family Table did not confirm");
        }
        {
            document::BodyHistory body;body.name="Authored scale";body.scale=document::BodyScale{};
            app::BodyScaleDialog scale(body,[](auto){},&parent);scale.setAttribute(Qt::WA_DeleteOnClose,false);
            scale.show();application.processEvents();
            const auto labels=scale.findChildren<QLabel*>();
            check(std::ranges::any_of(labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Scale factor");}),
                "Scale factor label is untranslated");
            const auto* source=scale.findChild<QTableWidget*>("bodyScaleSource");
            check(source&&source->item(0,1)->text()==settings.qt_translations.value("Zdroj")&&
                source->item(0,2)->text()==settings.qt_translations.value("Vyberte…"),"Scale source field is untranslated");
            check(scale.findChild<QLineEdit*>("bodyScaleName")->text()=="Authored scale","Scale translated an authored name");
            scale.hide();
            {
                auto skin=document::PartDocument::create_shell_container();skin.shell.thickness=0.;skin.name="Authored surface shell";
                app::PrimitivePropertiesDialog skin_dialog(skin,false,false,[](auto){},&parent);
                skin_dialog.setAttribute(Qt::WA_DeleteOnClose,false);skin_dialog.show();application.processEvents();
                const auto labels=skin_dialog.findChildren<QLabel*>();
                check(!skin_dialog.findChild<QDoubleSpinBox*>("shellThickness"),"Surface shell exposes a thickness field");
                for(const auto key:{"Vlastnosti ploch z tělesa","Ponechávané plochy",
                    "Vyberte plochy zdrojového tělesa, které chcete zachovat jako navázané plochy."})
                    check(std::ranges::any_of(labels,[&](const auto* label){return label->text()==settings.qt_translations.value(QString::fromUtf8(key));}),
                        "Surface shell title or instructions are untranslated");
                auto* source_table=skin_dialog.findChild<QTableWidget*>("shellSourceBody");
                check(source_table&&source_table->horizontalHeaderItem(2)->text()==settings.qt_translations.value("Zdrojové těleso")&&
                    static_cast<ui::ReferenceCellItem*>(source_table->item(0,2))->reference()==settings.qt_translations.value("Aktivní těleso")&&
                    source_table->item(0,2)->text()==settings.qt_translations.value("Aktivní těleso"),"Surface source reference is untranslated or invisible");
                check(source_table->verticalHeader()->isHidden()&&source_table->horizontalHeader()->visualIndex(0)==0&&
                    source_table->horizontalHeader()->visualIndex(1)==1,"Surface source has duplicate or misplaced row numbers");
                check(source_table->cellWidget(0,1)->findChild<QPushButton*>()->toolTip()==settings.qt_translations.value("Použít vstup aktivního tělesa")&&
                    source_table->cellWidget(0,3)->findChild<QToolButton*>()->toolTip()==settings.qt_translations.value("Zobrazit zdrojové těleso"),"Surface source controls are untranslated");
                auto* all=skin_dialog.findChild<QPushButton*>("shellSelectAll");
                check(all&&all->text()==settings.qt_translations.value("Vybrat vše"),"Surface Select all is missing or untranslated");
                const auto capture=qEnvironmentVariable("ZIMA_CAPTURE_GUIDE_DIALOGS");
                if(!capture.isEmpty()) {
                    const QDir output(capture+"/dialogs/"+languages[language]);
                    check(QDir().mkpath(output.absolutePath())&&skin_dialog.grab().save(output.filePath("surface-from-solid.png")),
                        "Cannot capture localized surface extraction dialog");
                }
                skin_dialog.hide();
            }
            std::cerr<<"Boundary translations: "<<languages[language].toStdString()<<std::endl;
            auto feature=document::create_boundary_surface();feature.name="Authored surface name";
            app::BoundarySurfaceDialog dialog(feature,[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            check(std::ranges::any_of(dialog.findChildren<QLabel*>(),[&](const auto* label){return label->text()==settings.qt_translations.value("Vlastnosti zaplnění plochy");}),
                "Fill Surface title is untranslated");
            auto* table=dialog.findChild<QTableWidget*>("boundarySurfaceReferences");
            check(table&&table->horizontalHeaderItem(0)&&table->horizontalHeaderItem(2)&&table->item(0,2),"Boundary translation controls missing");
            check(table->horizontalHeaderItem(0)->text()==settings.qt_translations.value("Č.")&&
                table->horizontalHeaderItem(2)->text()==settings.qt_translations.value("Hraniční křivka")&&
                table->item(0,2)->text()==settings.qt_translations.value("Vyberte hranici"),
                "Boundary reference labels are untranslated");
            auto* count=dialog.findChild<QSpinBox*>("boundarySurfaceCount");check(count,"Boundary count control missing");
            check(table->horizontalHeaderItem(4)->text()==settings.qt_translations.value("Návaznost")&&
                table->horizontalHeaderItem(6)->text()==settings.qt_translations.value("Podpůrná plocha")&&
                table->horizontalHeaderItem(8)->text()==settings.qt_translations.value("Opačná strana"),"Fill continuity headers are untranslated");
            dialog.findChild<QComboBox*>("boundaryContinuity0")->setCurrentIndex(1);
            check(table->item(0,6)->text()==settings.qt_translations.value("Vyberte podpůrnou plochu"),"Missing support prompt is untranslated");
            dialog.findChild<QComboBox*>("boundaryContinuity0")->setCurrentIndex(0);
            const auto boundary_labels=dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(boundary_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Počet hranic");})&&
                std::ranges::any_of(boundary_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Vyberte hranice po obvodu: křivky Skici, otevřené 3D křivky nebo původní hrany ploch.");}),
                "Variable boundary count labels are untranslated");
            auto* clear=table->cellWidget(0,1)->findChild<QPushButton*>();
            check(clear,"Boundary clear button missing");
            check(clear->toolTip()==settings.qt_translations.value("Vymazat hranici; řádek zůstane zachován"),
                "Boundary clearing tooltip is untranslated");
            auto* name=dialog.findChild<QLineEdit*>("boundarySurfaceName");check(name,"Boundary name field missing");
            check(name->text()=="Authored surface name",
                "Changing language translated an authored surface name");
            dialog.hide();
            std::cerr<<"Boundary translations checked"<<std::endl;
            auto thick=document::create_surface_thicken();thick.name="Authored thickening";
            app::SurfaceThickenDialog thick_dialog(thick,[](auto){},&parent);thick_dialog.setAttribute(Qt::WA_DeleteOnClose,false);thick_dialog.show();application.processEvents();
            const auto thick_labels=thick_dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(thick_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Vlastnosti zesílení plochy");}),"Thickening title is untranslated");
            auto* thick_side=thick_dialog.findChild<QComboBox*>("surfaceThickenSide");
            check(thick_side&&thick_side->itemText(0)==settings.qt_translations.value("První strana")&&thick_side->itemText(1)==settings.qt_translations.value("Druhá strana")&&thick_side->itemText(2)==settings.qt_translations.value("Symetricky"),"Thickening sides are untranslated");
            check(thick_dialog.findChild<QLineEdit*>("surfaceThickenName")->text()=="Authored thickening","Thickening translated an authored name");thick_dialog.hide();
            auto sewing=document::create_surface_sewing();sewing.name="Authored sewing name";
            app::SurfaceSewingDialog sewing_dialog(sewing,[](auto){},&parent);sewing_dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            sewing_dialog.show();application.processEvents();
            auto* sewing_table=sewing_dialog.findChild<QTableWidget*>("surfaceSewingReferences");
            check(sewing_table&&sewing_table->horizontalHeaderItem(2)->text()==settings.qt_translations.value("Plocha")&&
                sewing_table->item(0,2)->text()==settings.qt_translations.value("Vyberte plochu…"),"Sewing reference labels are untranslated");
            check(sewing_table->cellWidget(0,1)->findChild<QPushButton*>()->toolTip()==settings.qt_translations.value("Odstranit plochu ze seznamu"),
                "Sewing removal tooltip is untranslated");
            const auto sewing_labels=sewing_dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(sewing_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Vlastnosti sešití ploch");})&&
                std::ranges::any_of(sewing_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Vyberte plochy ke spojení do jednoho pláště. Sešití nepřidává objem.");}),
                "Sewing title or instruction is untranslated");
            check(sewing_dialog.findChild<QLineEdit*>("surfaceSewingName")->text()=="Authored sewing name","Sewing translated an authored name");
            sewing_dialog.hide();
            auto intersection=document::create_surface_intersection();intersection.name="Authored intersection";
            app::SurfaceIntersectionDialog intersection_dialog(intersection,[](auto){},&parent);
            intersection_dialog.setAttribute(Qt::WA_DeleteOnClose,false);intersection_dialog.show();application.processEvents();
            auto* intersection_table=intersection_dialog.findChild<QTableWidget*>("surfaceIntersectionReferences");
            check(intersection_table&&intersection_table->horizontalHeaderItem(2)->text()==settings.qt_translations.value("Plocha")&&
                intersection_table->item(0,2)->text()==settings.qt_translations.value("Vyberte plochu…"),"Intersection reference labels are untranslated");
            const auto intersection_labels=intersection_dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(intersection_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Vlastnosti průsečíku ploch");})&&
                std::ranges::any_of(intersection_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Vyberte dvě původní plochy. Výsledkem jsou samostatné 3D křivky a body.");}),
                "Intersection title or instruction is untranslated");
            check(intersection_dialog.findChild<QLineEdit*>("surfaceIntersectionName")->text()=="Authored intersection","Intersection translated an authored name");
            intersection_dialog.hide();
            auto trim=document::create_surface_trim();trim.name="Authored trim";
            app::SurfaceTrimDialog trim_dialog(trim,[](auto){},&parent);trim_dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            trim_dialog.show();application.processEvents();
            auto* trim_table=trim_dialog.findChild<QTableWidget*>("surfaceTrimReferences");
            check(trim_table&&trim_table->item(0,2)->text()==settings.qt_translations.value("Vyberte cílovou plochu…")&&
                trim_table->item(1,2)->text()==settings.qt_translations.value("Vyberte řeznou plochu nebo hranu…"),"Trim reference prompts are untranslated");
            const auto trim_labels=trim_dialog.findChildren<QLabel*>();
            check(std::ranges::any_of(trim_labels,[&](const auto* label){return label->text()==settings.qt_translations.value("Vlastnosti oříznutí plochy");})&&
                trim_dialog.findChild<QTableWidget*>("surfaceTrimRegion")->item(0,2)->text()==settings.qt_translations.value("Vybrat zachovanou část"),"Trim title or region action is untranslated");
            check(trim_dialog.findChild<QLineEdit*>("surfaceTrimName")->text()=="Authored trim","Trim translated an authored name");trim_dialog.hide();
            auto general=document::create_general_surface();general.name="Authored general surface";
            app::GeneralSurfaceDialog general_dialog(general,[](auto){},&parent);general_dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            general_dialog.show();application.processEvents();
            auto* general_table=general_dialog.findChild<QTableWidget*>("generalSurfaceBoundaries");
            check(general_table&&general_table->horizontalHeaderItem(3)->text()==settings.qt_translations.value("Vlastní hranice")&&
                general_table->cellWidget(0,1)->findChild<QPushButton*>()->toolTip()==settings.qt_translations.value("Odstranit vlastní hranici"),
                "General surface boundary labels are untranslated");
            auto* general_type=qobject_cast<QComboBox*>(general_table->cellWidget(4,2));
            check(general_type&&general_type->itemText(0)==settings.qt_translations.value("Skica")&&
                general_type->itemText(1)==settings.qt_translations.value("3D křivka")&&
                general_table->item(4,3)->text()==settings.qt_translations.value("Přidat vlastní hranici…"),
                "General surface row creation actions are untranslated");
            auto* guide_table=general_dialog.findChild<QTableWidget*>("generalSurfaceGuides");
            check(guide_table&&guide_table->rowCount()==1&&
                guide_table->horizontalHeaderItem(3)->text()==settings.qt_translations.value("Řídicí křivka")&&
                guide_table->item(0,3)->text()==settings.qt_translations.value("Přidat řídicí křivku…"),
                "General surface guide entry is untranslated");
            auto guide=document::create_general_surface_curve(general);guide.guide=true;
            general_dialog.pending.general_surface.boundaries.push_back(guide);general_dialog.refresh();
            check(guide_table->rowCount()==2&&general_table->rowCount()==5&&
                guide_table->cellWidget(0,1)->findChild<QPushButton*>()->toolTip()==settings.qt_translations.value("Odstranit řídicí křivku"),
                "General surface guide removal is untranslated or entered the boundary table");
            auto owned=sketcher::Sketch::from_serialized(general.general_surface.boundaries[0].sketch_serialized);
            app::PrimitivePropertiesDialog owned_dialog(*general.general_surface.boundaries[0].sketch_feature,true,false,
                [](document::HistoryContainer){},&parent);owned_dialog.setAttribute(Qt::WA_DeleteOnClose,false);
            owned_dialog.set_profile_plane_selection(owned,[](auto,auto){});
            owned_dialog.findChild<QComboBox*>("featureType")->setEnabled(false);
            owned_dialog.show();application.processEvents();
            check(owned_dialog.findChild<QPushButton*>("featureSketchButton")->text()==settings.qt_translations.value("Skica")&&
                owned_dialog.findChild<QTableWidget*>("primitiveReferenceTable")->isVisible()&&
                owned_dialog.findChild<QDoubleSpinBox*>("featureProfileOffset")->isVisible(),"Owned Sketch fields are untranslated or lose ordinary placement");
            owned_dialog.hide();
            auto boundary=document::create_general_surface_curve(general);
            app::ConstructionPropertiesDialog curve_dialog(*boundary.curve,true,[](auto){},&parent,3,true);
            curve_dialog.setAttribute(Qt::WA_DeleteOnClose,false);curve_dialog.show();application.processEvents();
            check(curve_dialog.findChild<QTableWidget*>("curve3DPoints")->isVisible()&&
                !curve_dialog.findChild<QTableWidget*>("constructionReferenceTable")->isVisible(),
                "Owned Curve lost point editing or exposed independent placement after language change");
            curve_dialog.hide();
            check(general_dialog.findChild<QLineEdit*>("generalSurfaceName")->text()=="Authored general surface","General surface translated an authored name");
            general_dialog.hide();
        }
        {
            app::SweepPrecisionControls controls({},&parent,{});
            check(controls.findChild<QCheckBox*>("sweepCustomPrecision")->text()==settings.qt_translations.value("Vlastní přesnost"),
                "Sweep precision label is not localized");
            check(controls.toolTip()==settings.qt_translations.value("Tolerance aproximace tažení. Menší hodnota znamená přesnější a obvykle pomalejší výpočet."),
                "Sweep precision tooltip is not localized");
        }
        {
            auto part=document::PartDocument::create_default();
            const char* sources[]={"Bod","Osa","Rovina","Skica","Tažení"};
            for(int type=0;type<5;++type)
                check(app::next_feature_name(part,static_cast<document::FeatureType>(type),"")==
                    (settings.qt_translations.value(sources[type])+" 01").toStdString(),
                    "Automatic Feature name is not localized");
            for(const auto* source:{"Tabule","Ohyb","Pole"}) {
                auto feature=document::PartDocument::create_sketch_container();
                feature.name=(settings.qt_translations.value(source)+" 01").toStdString();
                part.history.push_back(std::move(feature));
                check(part.next_numbered_name(settings.qt_translations.value(source).toStdString())==
                    (settings.qt_translations.value(source)+" 02").toStdString(),
                    "Automatic sheet or Pattern name is not localized");
            }
        }
        {
            app::UserParameterData parameters;parameters.order={"test"};parameters.values["test"][""]="1";
            app::UserParametersDialog parameter_dialog(parameters,languages[language],[](auto){},settings,&parent);
            parameter_dialog.setAttribute(Qt::WA_DeleteOnClose,false);parameter_dialog.show();application.processEvents();
            check(parameter_dialog.findChild<QPushButton*>("parameterMoveUp")->text()==settings.qt_translations.value("Nahoru")&&
                parameter_dialog.findChild<QPushButton*>("parameterMoveDown")->text()==settings.qt_translations.value("Dolů"),
                "Parameter movement buttons are untranslated");
            check(parameter_dialog.findChild<QCheckBox*>("parameterOrder")->toolTip()==
                settings.qt_translations.value("Vybrat parametr pro přesun nahoru nebo dolů"),"Parameter ordering tooltip is untranslated");
            parameter_dialog.hide();
            document::BodyProperties row;row.name="Surface";row.area=300;
            row.surface_centroid=kernel::Vec3{1,2,3};row.density_kg_mm3=.00000785;
            row.error="The measured history contains failed features. Values describe the retained geometry.";
            app::MassPropertiesDialog dialog(row,{{"Length","mm"},{"Mass","kg"}},"Surface",[](auto){},[](auto){},&parent);
            dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();application.processEvents();
            const auto text=dialog.findChild<QLabel*>("bodyPropertiesResults")->text();
            check(text.contains(settings.qt_translations.value(QString::fromStdString(row.error))),
                "Retained-geometry measurement warning is untranslated");
            check(text.contains(settings.qt_translations.value("Plošné těžiště — X: %1; Y: %2; Z: %3").section("%1",0,0)),
                "Surface centroid result is untranslated");
            check(text.contains(settings.qt_translations.value("Hmotnost: nelze určit z otevřené plochy bez tloušťky."))&&!text.contains("Ixx"),
                "Surface result fabricated mass inertia or omitted its translated explanation");
            dialog.hide();
        }
        {
            auto feature=document::create_sheet_transition();
            app::SheetTransitionDialog transition(feature,[](auto){},&parent);
            transition.setAttribute(Qt::WA_DeleteOnClose,false);transition.show();application.processEvents();
            check(transition.windowTitle()==settings.qt_translations.value("Vlastnosti přechodu plechu"),"Transition title is untranslated");
            check(transition.findChild<QCheckBox*>("transitionThicknessOverride")->text()==settings.qt_translations.value("Vlastní tloušťka"),"Transition thickness override is untranslated");
            check(transition.findChild<QCheckBox*>("transitionReliefs")->text()==settings.qt_translations.value("Odlehčit oba rohy na obdélníkovém konci"),"Collective corner relief is untranslated");
            check(transition.findChild<QPushButton*>("transitionSketch0")->text()==settings.qt_translations.value("Skica půlkruhu"),"Transition profile prompt is untranslated");
            transition.hide();
            auto rectangular_feature=document::create_sheet_transition(true);
            app::SheetTransitionDialog rectangular(rectangular_feature,[](auto){},&parent);
            rectangular.setAttribute(Qt::WA_DeleteOnClose,false);rectangular.show();application.processEvents();
            check(rectangular.findChild<QTableWidget*>("placementSolutionBranchTable")->item(0,1)->text()==
                settings.qt_translations.value("Větev řešení"),"Solution branch field is untranslated");
            check(rectangular.findChild<QPushButton*>("transitionSketch0")->text()==settings.qt_translations.value("Skica druhého obdélníku"),"Rectangular profile prompt is untranslated");
            const auto* sides=rectangular.findChild<QComboBox*>("transitionSides");
            check(sides&&sides->itemText(0)==settings.qt_translations.value("2 sousední strany (L)")&&sides->itemText(1)==settings.qt_translations.value("3 strany (U)"),"Rectangular side selector is untranslated");
            rectangular.hide();
        }
        {
            app::DrawingDetailDialog detail(drawing::DrawingView{},&parent);
            detail.setAttribute(Qt::WA_DeleteOnClose,false);
            check(detail.findChild<QTableWidget*>("detailSource")->item(0,2)->text()==settings.qt_translations.value("Vybrat bod v pohledu"),"Detail source button is untranslated");
            check(detail.findChild<QCheckBox*>("detailShowBoundary")->text()==settings.qt_translations.value("Zobrazit hranici ve zdrojovém pohledu"),"Detail boundary toggle is untranslated");
        }
        check(app::sweep_station_label("12 — začátek") == settings.qt_translations.value("%1 — začátek").arg(12),
            "Generated Sweep station labels are not translated");
        {
            auto curves=document::PartDocument::create_feature_container("point-profile");
            curves.feature.result_type=document::ProfileResultType::Curves;
            app::PrimitivePropertiesDialog editor(curves,false,true,[](auto){},&parent);
            editor.setAttribute(Qt::WA_DeleteOnClose,false);
            auto* result=editor.findChild<QComboBox*>("featureResult");
            check(result&&result->currentIndex()==3&&result->currentText()==settings.qt_translations.value("Curves")&&
                !result->itemIcon(3).isNull()&&editor.pending_value().feature.point_curves(),"Point curve result unavailable");
            result->setCurrentIndex(0);
            check(!editor.pending_value().feature.point_curves(),"Could not return to solid result");
            result->setCurrentIndex(3);
            check(editor.pending_value().feature.point_curves(),"Could not select curve result");
        }
        {
            auto feature=document::PartDocument::create_feature_container("profile");
            feature.value_locks={"side0_length","side0_draft_angle"};
            feature.feature.sides[0].draft_angle_degrees=5.123456789;
            feature.feature.sides[1].draft_angle_degrees=-2.123456789;
            feature.feature.sides[0].length=51.123456789;
            feature.feature.sides[1].operation=document::FeatureSideOperation::Revolution;
            feature.feature.sides[1].angle_degrees=123.123456789;
            document::ExtrusionParameters::EndTarget target;
            target.label="swap-target";
            feature.feature.sides[0].targets.push_back(target);
            app::PrimitivePropertiesDialog properties(feature,false,true,[](auto){},&parent);
            properties.setAttribute(Qt::WA_DeleteOnClose,false);properties.show();application.processEvents();
            check(properties.windowTitle()==settings.qt_translations.value("Vlastnosti prvku"),"Feature title is untranslated");
            check(!properties.findChild<QCheckBox*>("featureShowPoint")&&
                !properties.findChild<QCheckBox*>("featureShowText"),
                "Removed Feature Point/Text switches are still present");
            auto* individual_profile_axes=properties.findChild<QCheckBox*>("featureIndividualCentroidAxes");
            check(individual_profile_axes&&
                individual_profile_axes->text()==settings.qt_translations.value("Osy jednotlivých profilů")&&
                !individual_profile_axes->isChecked(),
                "Feature individual profile axes control is missing, enabled by default or untranslated");
            check(properties.findChild<QPushButton*>("featureSketchButton")->text()==settings.qt_translations.value("Skica"),"Feature Sketch action is untranslated");
            auto* mode=properties.findChild<QComboBox*>("featureSideMode0");
            auto* relief=properties.findChild<QCheckBox*>("featureFromTargetSurface0");
            check(relief&&relief->text()==settings.qt_translations.value("From target surface")&&
                relief->toolTip()==settings.qt_translations.value("Keep only the layer between the target and its correction along the extrusion direction."),
                "Relief checkbox or tooltip is untranslated");
            check(!relief->isVisible(),"Length Feature exposes its Up To relief option");
            auto* relief_end=properties.findChild<QComboBox*>("featureSideEnd0");relief_end->setCurrentIndex(1);
            check(relief->isVisible(),"Solid Up To hides its relief option");relief->setChecked(true);
            check(properties.pending_value().feature.sides[0].up_to.from_target_surface,"Relief checkbox did not update pending intent");
            relief->setChecked(false);relief_end->setCurrentIndex(0);
            check(mode->itemText(0)==settings.qt_translations.value("Bez operace")&&mode->itemText(2)==settings.qt_translations.value("Rotace"),"Feature side modes are untranslated");
            auto* value=properties.findChild<QDoubleSpinBox*>("featureSideValue0");
            check(value->isReadOnly(),"Feature length lock was not restored");
            auto* draft=properties.findChild<QDoubleSpinBox*>("featureSideDraft0");
            check(draft&&draft->isReadOnly(),"Feature draft lock was not restored");
            bool draft_label=false;
            for(const auto* label:properties.findChildren<QLabel*>())
                if(label->text()==settings.qt_translations.value("Úhel úkosu"))draft_label=true;
            check(draft_label,"Feature draft label is untranslated");
            mode->setCurrentIndex(2);check(!value->isReadOnly(),"Feature angle inherited an unrelated length lock");
            mode->setCurrentIndex(1);check(value->isReadOnly(),"Feature mode switching lost length lock");
            auto* swap=properties.findChild<QPushButton*>("featureSwapSides");
            check(swap&&swap->text()==settings.qt_translations.value("Prohodit strany"),"Feature swap action is untranslated");
            const auto before=properties.pending_value();
            swap->click();
            auto swapped=properties.pending_value();
            check(swapped.id==before.id&&swapped.feature.sides==before.feature.sides&&
                swapped.feature.reversed_sides!=before.feature.reversed_sides,"Feature reversal moved settings, reference or precision between panels");
            check(swapped.value_locks==before.value_locks&&value->isReadOnly()&&draft->isReadOnly(),"Feature reversal moved dimension locks between panels");
            swap->click();
            check(properties.pending_value().feature==before.feature&&properties.pending_value().value_locks==before.value_locks,"Double swap did not restore the authored definition");
            auto* symmetric=properties.findChild<QCheckBox*>("featureSymmetric");
            symmetric->setChecked(true);check(!swap->isEnabled(),"Symmetric Feature offers an ambiguous side swap");
            symmetric->setChecked(false);check(swap->isEnabled(),"Independent Feature sides cannot be swapped");
            properties.reject();application.processEvents();
        }
        for (auto it = sources.cbegin(); it != sources.cend(); ++it) {
            const auto translated = QCoreApplication::translate("QObject", it.key().toUtf8().constData());
            check(!translated.isEmpty() && translated == settings.qt_translations.value(it.key()),
                "Qt did not consume the configured translation");
            check(tokens(it.key()) == tokens(translated), "Translation changed a placeholder, BOM token or file extension");
        }
        {
            QMessageBox prompt(QMessageBox::Warning,QObject::tr("Neuložené změny"),
                QObject::tr("Dokument obsahuje neuložené změny. Chcete je uložit?"),
                QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,&parent);
            prompt.setDefaultButton(QMessageBox::Save);
            const auto clean=[](QString text){return text.remove('&');};
            check(clean(prompt.button(QMessageBox::Save)->text())==settings.qt_translations.value("Save"),"Unsaved-document Save button is untranslated");
            check(clean(prompt.button(QMessageBox::Discard)->text())==settings.qt_translations.value("Discard"),"Unsaved-document Discard button is untranslated");
            check(clean(prompt.button(QMessageBox::Cancel)->text())==settings.qt_translations.value("Cancel"),"Unsaved-document Cancel button is untranslated");
            prompt.show();application.processEvents();
            if(language==0)prompt.grab().save("unsaved-document-cs.png");
            prompt.hide();
            QFileDialog file(&parent);file.setOption(QFileDialog::DontUseNativeDialog);file.setAcceptMode(QFileDialog::AcceptSave);
            check(clean(file.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->text())==settings.qt_translations.value("Save"),"Save-file button is untranslated");
            check(QObject::tr("Vlastnosti offsetu")==settings.qt_translations.value("Vlastnosti offsetu")&&QObject::tr("Flip")==settings.qt_translations.value("Flip"),"Offset properties are untranslated");
        }
        check(QObject::tr("unregistered source") == "unregistered source", "Missing translation did not fall back to source");
        check(QObject::tr("Šablona uložena: %1").arg("logo.tblz").contains("logo.tblz"), "File-name placeholder is broken");
        auto initial = document::PartDocument::create_twisted_sheet_container();
        initial.value_locks = {"length"};
        app::PrimitivePropertiesDialog dialog(initial, true, false, [](auto) {}, &parent);
        dialog.setAttribute(Qt::WA_DeleteOnClose, false);
        dialog.show();
        application.processEvents();
        auto* length = dialog.findChild<QAction*>("valueLock:length");
        check(length && length->toolTip() == locked[language], "Saved lock tooltip is not translated");
        length->trigger();
        check(length->toolTip() == unlocked[language], "Unlocked tooltip is not translated");
        auto* capture = dialog.findChild<QAction*>("valueLock:placement:reference_slot:0");
        check(capture && capture->toolTip() == settings.qt_translations.value(
            "Při výběru reference převzít současnou hodnotu a odemknout"), "One-shot capture tooltip is not translated");
        capture->trigger();
        // Toggling may rebuild the reference row, so find the current control.
        capture = dialog.findChild<QAction*>("valueLock:placement:reference_slot:0");
        check(capture && capture->toolTip() == settings.qt_translations.value(
            "Zrušit převzetí současné hodnoty"), "Armed capture tooltip is not translated");
        check(dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->text() == cancel[language],
            "Shared Cancel button is not translated");
        dialog.reject();
        for(bool twisted:{false,true}) {
            auto sheet=twisted?document::PartDocument::create_twisted_sheet_container():
                document::PartDocument::create_revolution_container("profile");
            if(!twisted)sheet.revolution.sheet_metal=true;
            app::PrimitivePropertiesDialog properties(sheet,true,true,[](auto){},&parent);
            properties.setAttribute(Qt::WA_DeleteOnClose,false);properties.show();application.processEvents();
            check(!properties.findChild<QPushButton*>("primitiveAddOperation")&&
                !properties.findChild<QPushButton*>("primitiveSubtractOperation"),
                "Sheet properties expose Boolean operation buttons");
            check(properties.pending_value().combine_mode==document::CombineMode::Add,
                "Sheet creation changed its additive operation");
            if(!twisted)for(const auto* name:{"profileOriginCenterline","profileCentroidCenterline","profileIndividualCentroidAxes"})
                check(!properties.findChild<QCheckBox*>(name),"Sheet Revolution exposes irrelevant profile-axis controls");
            properties.reject();
        }
        for(bool revolve:{false,true}) {
            auto feature=revolve?document::PartDocument::create_revolution_container("profile"):document::PartDocument::create_extrusion_container("profile");
            std::optional<document::HistoryContainer> committed;
            app::PrimitivePropertiesDialog properties(feature,false,false,[&](document::HistoryContainer value){committed=std::move(value);},&parent);
            properties.setAttribute(Qt::WA_DeleteOnClose,false);properties.show();application.processEvents();
            auto* origin=properties.findChild<QCheckBox*>("profileOriginCenterline");
            auto* centroid=properties.findChild<QCheckBox*>("profileCentroidCenterline");
            auto* individual=properties.findChild<QCheckBox*>("profileIndividualCentroidAxes");
            check(origin&&centroid&&individual&&origin->text()==settings.qt_translations.value("Osa počátku profilu")&&
                centroid->text()==settings.qt_translations.value("Osa těžiště profilu")&&
                individual->text()==settings.qt_translations.value("Osy jednotlivých profilů"),
                "Profile centerline controls are missing or untranslated");
            check(!origin->isChecked()&&!centroid->isChecked()&&!individual->isChecked(),"New centerlines must be opt-in");
            origin->setChecked(true);centroid->setChecked(true);individual->setChecked(true);
            properties.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            check(committed.has_value(),"Profile centerline OK failed");
            check(revolve?(committed->revolution.origin_centerline&&committed->revolution.centroid_centerline&&committed->revolution.individual_centroid_centerlines):
                (committed->extrusion.origin_centerline&&committed->extrusion.centroid_centerline&&committed->extrusion.individual_centroid_centerlines),
                "Profile centerline OK lost choices");
            app::PrimitivePropertiesDialog editing(*committed,true,false,[&](document::HistoryContainer){throw std::runtime_error("Cancel committed profile centerline changes");},&parent);
            editing.setAttribute(Qt::WA_DeleteOnClose,false);editing.show();application.processEvents();
            check(editing.findChild<QCheckBox*>("profileOriginCenterline")->isChecked()&&
                editing.findChild<QCheckBox*>("profileCentroidCenterline")->isChecked()&&
                editing.findChild<QCheckBox*>("profileIndividualCentroidAxes")->isChecked(),
                "Profile centerline edit lost choices");
            editing.findChild<QCheckBox*>("profileOriginCenterline")->setChecked(false);editing.reject();application.processEvents();
        }
        {
            auto axis=document::PartDocument::create_construction(document::ConstructionKind::Axis);
            std::optional<document::ConstructionObject> committed;
            app::ConstructionPropertiesDialog properties(axis,false,[&](auto value){committed=value;},&parent);
            properties.setAttribute(Qt::WA_DeleteOnClose,false);properties.show();application.processEvents();
            auto* mode=properties.findChild<QComboBox*>("constructionAxisExtentMode");
            auto* reverse=properties.findChild<QDoubleSpinBox*>("constructionAxisReverseLength");
            check(mode&&reverse&&mode->itemText(0)==settings.qt_translations.value("Jedna strana")&&mode->itemText(1)==settings.qt_translations.value("Obě strany")&&mode->itemText(2)==settings.qt_translations.value("Symetricky"),"Axis extent modes are untranslated");
            check(!reverse->isVisible(),"One-sided axis exposes second length");
            mode->setCurrentIndex(1);application.processEvents();check(reverse->isVisible(),"Two-sided axis hides second length");
            auto* end=properties.findChild<QComboBox*>("axisEndMode0");
            check(end&&end->count()==3&&end->itemText(0)==settings.qt_translations.value("Na délku")&&end->itemText(1)==settings.qt_translations.value("Až k…")&&end->itemText(2)==settings.qt_translations.value("Nevytvářet"),"Axis end modes are missing or untranslated");
            end->setCurrentIndex(1);application.processEvents();
            auto* target=properties.findChild<QTableWidget*>("axisEndTarget0");
            check(target&&target->isVisible()&&!properties.findChild<QDoubleSpinBox*>("constructionDisplaySize")->isVisible(),"Up-to reference row missing");
            QMetaObject::invokeMethod(target,"cellClicked",Qt::DirectConnection,Q_ARG(int,0),Q_ARG(int,1));
            check(properties.active_axis_target()==0,"Axis target field did not arm");
            properties.set_axis_target({"","target","plane"});
            check(!properties.active_axis_target()&&properties.pending_value().axis_ends[0].target.owner_id=="target","Axis target confirmation failed");
            end->setCurrentIndex(0);application.processEvents();
            reverse->setValue(23);properties.findChild<QDoubleSpinBox*>("constructionDisplaySize")->setValue(71);
            properties.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            check(committed&&committed->axis_extent_mode==document::AxisExtentMode::TwoSides&&committed->axis_reverse_length==23&&committed->display_size==71,"Axis extent OK lost values");
            app::ConstructionPropertiesDialog editing(*committed,true,[](auto){throw std::runtime_error("Axis Cancel committed changes");},&parent);
            editing.setAttribute(Qt::WA_DeleteOnClose,false);editing.show();application.processEvents();
            check(editing.findChild<QComboBox*>("constructionAxisExtentMode")->currentIndex()==1,"Axis edit lost mode");
            editing.findChild<QComboBox*>("constructionAxisExtentMode")->setCurrentIndex(2);application.processEvents();
            check(!editing.findChild<QDoubleSpinBox*>("constructionAxisReverseLength")->isVisible(),"Symmetric axis exposes second length");
            editing.reject();application.processEvents();
            app::ConstructionPropertiesDialog reverse_only(*committed,true,[&](auto value){committed=value;},&parent);
            reverse_only.setAttribute(Qt::WA_DeleteOnClose,false);reverse_only.show();application.processEvents();
            reverse_only.findChild<QComboBox*>("axisEndMode0")->setCurrentIndex(2);application.processEvents();
            check(!reverse_only.findChild<QDoubleSpinBox*>("constructionDisplaySize")->isVisible(),"None exposes forward length");
            check(reverse_only.pending_value().display_size==0&&reverse_only.pending_value().axis_reverse_length==23,"Reverse-only preview lost extents");
            reverse_only.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            check(committed->axis_limits()==std::pair{-23.,0.},"Reverse-only Axis OK changed span");
            app::ConstructionPropertiesDialog forward_only(*committed,true,[&](auto value){committed=value;},&parent);
            forward_only.setAttribute(Qt::WA_DeleteOnClose,false);forward_only.show();application.processEvents();
            check(forward_only.findChild<QComboBox*>("axisEndMode0")->currentIndex()==2,"Reopened Axis lost disabled forward direction");
            forward_only.findChild<QComboBox*>("axisEndMode0")->setCurrentIndex(0);
            forward_only.findChild<QDoubleSpinBox*>("constructionDisplaySize")->setValue(71);
            forward_only.findChild<QComboBox*>("axisEndMode1")->setCurrentIndex(2);application.processEvents();
            check(!forward_only.findChild<QDoubleSpinBox*>("constructionAxisReverseLength")->isVisible(),"None exposes reverse length");
            forward_only.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();
            check(committed->axis_limits()==std::pair{0.,71.},"Forward-only Axis OK changed span");
        }
        {
            app::DimensionTextFields fields({},&parent);
            const auto* basic=fields.findChild<QCheckBox*>("dimensionBasic");
            const auto* zeros=fields.findChild<QCheckBox*>("dimensionTrailingZeros");
            check(zeros&&zeros->text()==settings.qt_translations.value("Zachovat koncové nuly"),"Trailing-zero policy is untranslated");
            bool unit_label=false;
            for(const auto* label:fields.findChildren<QLabel*>())if(label->text()==settings.qt_translations.value("Jednotky hodnoty a tolerancí"))unit_label=true;
            check(unit_label,"Annotation-unit label is untranslated");
            check(basic&&basic->text()==settings.qt_translations.value("Teoreticky přesná kóta (rámeček)"),"Basic dimension label is untranslated");
            check(basic->toolTip()==settings.qt_translations.value("Teoreticky přesná kóta nemá rozměrové tolerance. Platí i pro úhly, poloměry a průměry."),"Basic dimension tooltip is untranslated");
        }
        {
            QWidget owner(&parent);QVBoxLayout layout(&owner);
            ui::ContainerPlacementSection section(&owner,&layout,true);
            auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_circle(0,0,10));
            auto geometry=sketch.placement_reference_geometry();
            auto plane=std::make_shared<kernel::SurfaceGeometry>();plane->axis={0,0,1};
            geometry.triangle_references.push_back({"plane","face",{},plane});
            const auto edge=geometry.edges.front().reference;
            section.initialize_from_references({{{},edge.owner_id,edge.semantic_key},{{},"plane","face",7,true}},[](const auto& key){return QString::fromStdString(key);});
            section.set_point_circle_plane_policy(true);
            section.set_branch_geometry_resolver([&]() -> const kernel::ViewerReferenceGeometry& {return geometry;});
            section.refresh_reference_table();
            const auto text=settings.qt_translations.value("Vzdálenost je daná kružnicí. Původní hodnota se obnoví při naklonění roviny.");
            bool found=false;for(auto* field:owner.findChildren<QDoubleSpinBox*>())
                if(field->property("pointCircleDerivedOffset").toBool()){check(field->isReadOnly() && field->toolTip()==text,"Derived circle plane tooltip untranslated");found=true;}
            check(found,"Derived circle plane UI missing in language test");
        }
        check(app::standard_view_label("front")==settings.qt_translations.value("Front – XZ"),"Normal and Drawing view labels differ after language change");
        for(const auto* key:{"Ohyb","Create or edit a Bend.","Koncová rovina","Odstranit pohled","Zářezy na koncích ohybů","Osy ohybů pouze na koncích","Odlehčit oba rohy na obdélníkovém konci","Výroba"})check(QObject::tr(key)==settings.qt_translations.value(QString::fromUtf8(key)),"Transition/view label is untranslated");
        std::cout << "Translations verified: " << languages[language].toStdString() << '\n';
        verify_material_manager(application,parent,settings);
        for(const auto* key:{"File filters","Filters…","Use global filters","Global filters: %1","Hidden names and patterns","Global file filters","One name or wildcard pattern per line. Matches files and folders, without case sensitivity."})
            check(QObject::tr(key)==settings.qt_translations.value(QString::fromUtf8(key)),"File-filter text is untranslated");
    }
    auto settings = load("en");
    settings.stacked_tolerances=true;settings.tolerance_parentheses=true;QString settings_error;
    check(settings.save(&settings_error),"Cannot persist global tolerance layout");
    check(load("en").stacked_tolerances,"Global tolerance layout did not survive reload");
    check(load("en").tolerance_parentheses,"Tolerance parentheses did not survive reload");
    settings.file_manager.hidden_patterns={QStringLiteral("0000-index"),QStringLiteral("*.TMP"),QStringLiteral("výpočet?.txt")};
    check(settings.save(&settings_error),"Cannot persist global file filters");
    check(load("en").file_manager.hidden_patterns==settings.file_manager.hidden_patterns,"Global file filters did not survive reload");
    settings.file_manager.hidden_patterns.clear();
    check(settings.save(&settings_error),"Cannot persist empty global file filters");
    check(load("en").file_manager.hidden_patterns.isEmpty(),"Empty global file filters restored factory exclusions");
    app::apply_application_font(application,settings);
    check(application.property("zimaStackedTolerances").toBool(),"Global tolerance layout did not reach viewers");
    check(application.property("zimaToleranceParentheses").toBool(),"Tolerance parentheses did not reach viewers");
    settings.stacked_tolerances=false;settings.tolerance_parentheses=false;app::apply_application_font(application,settings);
    settings.qt_translations.insert("Scoped|Obrázek", "Scoped image");
    app::apply_application_translations(application, settings);
    app::apply_application_translations(application, settings);
    check(application.findChildren<QTranslator*>("zimaIniTranslator", Qt::FindDirectChildrenOnly).size() == 1,
        "Language changes accumulated translators");
    check(QCoreApplication::translate("Scoped", "Obrázek") == "Scoped image" && QObject::tr("Obrázek") == "Image",
        "Context-specific translation leaked into another context");
    settings.qt_translations.clear();
    app::apply_application_translations(application, settings);
    check(QObject::tr("Obrázek") == "Obrázek", "Empty catalogue left stale translations installed");
    return 0;
}
