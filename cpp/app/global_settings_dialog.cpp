#include <zima/ui/decimal_spin_box.hpp>
#include <zima/ui/reference_cell.hpp>
#include "global_settings_dialog.hpp"
#include "../common/factory_template.hpp"
#include "directory_prototypes.hpp"
#include "backup_page.hpp"
#include "resource_icon.hpp"
#include "bending_tools_editor.hpp"
#include <QPlainTextEdit>
#include "desktop_integration.hpp"
#include "file_dialog.hpp"
#include "updatespage.h"
#include "updateservice.h"
#include "ai_settings_page.hpp"
#include "aipreferences.h"
#include "new_document_options.hpp"
#include "standard_view_labels.hpp"
#include <QTabWidget>
#include <QTabBar>
#include <QVBoxLayout>
#include <QDialogButtonBox>

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDesktopServices>
#include <QUrl>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QHeaderView>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include "directory_metadata.hpp"
#include <QUuid>
#include <QWidget>
#include <QSettings>
#include <QSaveFile>
#include <algorithm>
#include <vector>
#include <zima/document/part_document.hpp>
#include <zima/assembly/assembly_document.hpp>

namespace zima::app {

namespace {
QStringList drawing_starters(const QDir& directory) {
    auto names=directory.entryList({"*.drwz"},QDir::Files);
    if(names.removeOne(distribution::inch_master)) {
        for(const auto& item:distribution::inch_starters) {
            const auto name=QString::fromStdString(distribution::start_drawing(item.language,true));
            if(!names.contains(name))names.append(name);
        }
        names.sort();
    }
    return names;
}
bool shared_drawing_starter(const QString& path) {
    return distribution::inch_variant(std::filesystem::path(path.toStdU16String()))!=nullptr;
}
void append_identity_row(QTableWidget* table,const StorageIdentity& identity={}) {
    const int row=table->rowCount();
    table->insertRow(row);
    const QPersistentModelIndex index(table->model()->index(row,0));
    auto* name=new QLineEdit(identity.name);
    auto* company=new QLineEdit(identity.company);
    name->setAccessibleName(QObject::tr("Identity name"));
    company->setAccessibleName(QObject::tr("Company"));
    name->setProperty("identityId",identity.id);
    auto* indicator=ui::build_reference_row_indicator([table,index]{
        if(index.isValid())table->removeRow(index.row());
    });
    auto* remove=indicator->findChild<QPushButton*>();
    remove->setToolTip(QObject::tr("Remove identity"));
    remove->setAccessibleName(remove->toolTip());
    indicator->findChild<QLabel*>()->setToolTip(QObject::tr("Add identity"));
    table->setCellWidget(row,0,ui::centered_cell_widget(indicator));
    table->setCellWidget(row,1,name);
    table->setCellWidget(row,2,company);
    ui::set_reference_row_populated(indicator,!identity.id.isEmpty());
    if(!identity.id.isEmpty())return;

    // Keep exactly one input row without an ID. Only typed content creates
    // an identity, and its ID stays stable across edits and row removals.
    name->setPlaceholderText(QObject::tr("Add identity"));
    const auto start=[table,name,company,indicator]{
        if(!name->property("identityId").toString().isEmpty() ||
           (name->text().trimmed().isEmpty() && company->text().trimmed().isEmpty()))return;
        name->setProperty("identityId",QUuid::createUuid().toString(QUuid::WithoutBraces));
        name->setPlaceholderText({});
        ui::set_reference_row_populated(indicator,true);
        append_identity_row(table);
    };
    QObject::connect(name,&QLineEdit::textChanged,indicator,start);
    QObject::connect(company,&QLineEdit::textChanged,indicator,start);
}
StorageIdentity identity_row(QTableWidget* table,int row) {
    auto* name=qobject_cast<QLineEdit*>(table->cellWidget(row,1));
    auto* company=qobject_cast<QLineEdit*>(table->cellWidget(row,2));
    return {name->property("identityId").toString(),name->text().trimmed(),company->text().trimmed()};
}
QString setup_config(const ApplicationSettings& settings) {
    return settings.installation_root.isEmpty()?settings.base_config_path:settings.installation_root+"/config/config.ini";
}
bool save_setup_status(const ApplicationSettings& settings,const QString& status) {
    QSettings preferences(setup_config(settings),QSettings::IniFormat);
    preferences.setValue("Setup/Status",status);preferences.sync();return preferences.status()==QSettings::NoError;
}
}

bool GlobalSettingsDialog::needs_initial_setup(const ApplicationSettings& settings) {
    if(settings.installation_root.isEmpty())return false;
    QSettings shared(setup_config(settings),QSettings::IniFormat);
    if(!shared.value("Setup/Status").toString().isEmpty())return false;
    // Factory defaults and a version switch do not identify a new installation.
    // Existing user configuration must never trigger setup after an update.
    for(const auto& key:shared.allKeys())if(key.startsWith("Application/")||key.startsWith("Units/")||
        key.startsWith("Templates/")||key.startsWith("Paths/"))return false;
    return true;
}

GlobalSettingsDialog::GlobalSettingsDialog(
    ApplicationSettings settings, QWidget* parent,bool system_setup,bool first_launch,const desktop::Context* desktop_context)
    : PropertiesSubWindow(system_setup?tr("System Setup"):settings.text(
          "dialog.options.title", tr("Globální nastavení")), parent),
      settings_(std::move(settings)),system_setup_(system_setup),first_launch_(first_launch) {
    setObjectName(system_setup_?"systemSetupDialog":"globalSettingsDialog");
    setMinimumWidth(820);
    auto* config_label = new QLabel(
        QStringLiteral("%1: %2").arg(
            settings_.text("label.options", tr("Nastavení")),
            settings_.config_path), this);
    config_label->setWordWrap(system_setup_);
    content_layout()->addWidget(config_label);

    sections_ = new QTabWidget(this);
    sections_->setObjectName("globalSettingsSections");
    auto* general = new QWidget(sections_);
    auto* general_layout = new QVBoxLayout(general);
    sections_->addTab(general, tr("Obecné"));
    content_layout()->addWidget(sections_);
    auto* form = new QFormLayout;
    if(system_setup_) {
        auto* note=new QLabel(first_launch_?
            tr("Vítejte v ZIMA-CAD. Projděte nastavení, šablony a volitelnou registraci. OK nastavení uloží. Cancel úvodní nastavení přeskočí; později je otevřete přes Nástroje → System Setup."):
            tr("Upravte nastavení, výchozí šablony a volitelnou registraci do systému. Změny potvrdíte tlačítkem OK."),general);
        note->setWordWrap(true);general_layout->addWidget(note);
        unit_preset_=new QComboBox(this);unit_preset_->setObjectName("setupUnitPreset");
        unit_preset_->addItem(tr("Zachovat aktuální jednotky"),"");
        unit_preset_->addItem(tr("Metrické jednotky (mm)"),"mm");
        unit_preset_->addItem(tr("Palcové jednotky (in)"),"in");
        form->addRow(tr("Předvolba jednotek"),unit_preset_);
    }
    language_ = new QComboBox(this);
    language_->setObjectName("globalSettingsLanguage");
    language_->addItems({"cs", "de", "en", "fr", "ru", "pl", "it","es","pt","zh","ja","ar","fa","he","tr","hi"});
    language_->setIconSize(QSize(24,24));
    for(int i=0;i<language_->count();++i)
        language_->setItemIcon(i,resource_icon("language-"+language_->itemText(i)));
    language_->setCurrentText(settings_.language);
    form->addRow(settings_.text("global.language", tr("Jazyk aplikace")), language_);

    theme_=new QComboBox(this);theme_->setObjectName("globalApplicationTheme");
    theme_->setIconSize(QSize(24,24));
    theme_->addItem(resource_icon("theme-light"),tr("Světlý"),"light");
    theme_->addItem(resource_icon("theme-dark"),tr("Tmavý"),"dark");
    theme_->setCurrentIndex(settings_.theme=="dark"?1:0);
    theme_->setToolTip(tr("Motiv se řídí tímto nastavením, nikoli motivem operačního systému."));
    form->addRow(tr("Motiv aplikace"),theme_);

    application_font_ = new QCheckBox(tr("Používat ISO font pro GUI"), this);
    application_font_->setObjectName("globalApplicationFont");
    application_font_->setChecked(settings_.use_iso_application_font);
    application_font_->setToolTip(tr("Výkresy, skici a View vždy používají ISO font."));
    form->addRow(application_font_);
    vladimir_ = new QCheckBox(tr("Show Vladimír guidance"), this);
    vladimir_->setObjectName("globalVladimirGuidance");
    vladimir_->setChecked(settings_.vladimir);
    vladimir_->setToolTip(tr("Show idle hints from Vladimír. Operation results and errors remain visible."));
    form->addRow(vladimir_);
    cad_rain_ = new QCheckBox(tr("Digital rain in the view"), this);
    cad_rain_->setObjectName("globalCadRain");
    cad_rain_->setChecked(settings_.cad_rain);
    cad_rain_->setToolTip(tr("Show falling CAD symbols after the selected idle time. During STEP import, they appear after 4 seconds."));
    auto* rain_row=new QHBoxLayout;
    rain_row->addWidget(cad_rain_);
    rain_row->addSpacing(12);
    auto* idle_label=new QLabel(tr("Idle time"),this);
    cad_rain_minutes_=new QSpinBox(this);
    cad_rain_minutes_->setObjectName("globalCadRainMinutes");
    cad_rain_minutes_->setRange(1,ApplicationSettings::max_rain_minutes);
    cad_rain_minutes_->setSuffix(tr(" min"));
    cad_rain_minutes_->setValue(settings_.cad_rain_minutes);
    cad_rain_minutes_->setToolTip(cad_rain_->toolTip());
    idle_label->setBuddy(cad_rain_minutes_);
    for(QWidget* control:{static_cast<QWidget*>(idle_label),static_cast<QWidget*>(cad_rain_minutes_)}){
        control->setEnabled(settings_.cad_rain);
        connect(cad_rain_,&QCheckBox::toggled,control,&QWidget::setEnabled);
        rain_row->addWidget(control);
    }
    rain_row->addStretch();
    form->addRow(rain_row);
    tolerance_layout_ = new QComboBox(this);
    tolerance_layout_->setObjectName("globalToleranceLayout");
    tolerance_layout_->addItem(tr("V řádku"), false);
    tolerance_layout_->addItem(tr("Nad sebou"), true);
    tolerance_layout_->setCurrentIndex(settings_.stacked_tolerances ? 1 : 0);
    tolerance_parentheses_ = new QCheckBox(tr("Tolerance in parentheses"), this);
    tolerance_parentheses_->setObjectName("globalToleranceParentheses");
    tolerance_parentheses_->setChecked(settings_.tolerance_parentheses);
    auto* tolerances = new QHBoxLayout;
    tolerances->addWidget(tolerance_layout_);
    tolerances->addWidget(tolerance_parentheses_);
    tolerances->addStretch();
    form->addRow(tr("Zobrazení tolerancí"), tolerances);
    edit_new_sketch_dimension_ = new QCheckBox(
        tr("Po vytvoření kóty ihned upravit její hodnotu"), this);
    edit_new_sketch_dimension_->setObjectName(
        "globalEditNewSketchDimension");
    edit_new_sketch_dimension_->setChecked(
        settings_.edit_new_sketch_dimension);
    edit_new_sketch_dimension_->setToolTip(tr(
        "Po umístění nové řídicí kóty otevře její hodnotu pro okamžité zadání."));
    form->addRow(edit_new_sketch_dimension_);
    sketch_view_confirmation_ = new QCheckBox(tr("Show Sketcher confirmation in the View"), this);
    sketch_view_confirmation_->setObjectName("globalSketchViewConfirmation");
    sketch_view_confirmation_->setChecked(settings_.sketch_view_confirmation);
    sketch_view_confirmation_->setToolTip(tr("Show large OK and Cancel symbols in the upper-right corner. Tree actions remain available."));
    form->addRow(sketch_view_confirmation_);

    auto* naming_page = new QWidget(sections_);
    auto* naming_layout = new QVBoxLayout(naming_page);
    names_uppercase_ = new QCheckBox(tr("Převádět názvy na velká písmena"), naming_page);
    names_uppercase_->setObjectName("globalNamesUppercase");
    names_uppercase_->setChecked(settings_.document_naming.uppercase);
    names_diacritics_ = new QCheckBox(tr("Odstraňovat diakritiku z názvů"), naming_page);
    names_diacritics_->setObjectName("globalNamesRemoveDiacritics");
    names_diacritics_->setChecked(settings_.document_naming.remove_diacritics);
    names_spaces_ = new QCheckBox(tr("Nahrazovat mezery v názvech podtržítkem"), naming_page);
    names_spaces_->setObjectName("globalNamesReplaceSpaces");
    names_spaces_->setChecked(settings_.document_naming.replace_spaces);
    naming_layout->addWidget(names_uppercase_);
    naming_layout->addWidget(names_diacritics_);
    naming_layout->addWidget(names_spaces_);
    naming_layout->addStretch();
    sections_->addTab(naming_page, tr("Názvy souborů"));

    const QMap<QString, QStringList> choices{
        {"Length", {"mm", "cm", "m", "in"}},
        {"Angle", {"deg", "rad"}},
        {"Mass", {"kg", "g", "t", "lb"}},
        {"Time", {"s", "min"}},
        {"Temperature", {"C", "K", "F"}},
        {"Stress", {"Pa", "kPa", "MPa", "GPa", "psi"}}};
    const QMap<QString, QString> unit_labels{
        {"Length", settings_.text("document.unit.length", tr("Jednotka délky"))},
        {"Angle", settings_.text("document.unit.angle", tr("Jednotka úhlu"))},
        {"Mass", settings_.text("document.unit.mass", tr("Jednotka hmotnosti"))},
        {"Time", settings_.text("document.unit.time", tr("Jednotka času"))},
        {"Temperature", settings_.text("document.unit.temperature", tr("Jednotka teploty"))},
        {"Stress", settings_.text("document.unit.stress", tr("Jednotka napětí"))}};
    for (auto it = choices.cbegin(); it != choices.cend(); ++it) {
        auto* combo = new QComboBox(this);
        combo->setObjectName(QStringLiteral("globalUnit") + it.key());
        combo->addItems(it.value());
        combo->setCurrentText(settings_.units.value(it.key(), it.value().front()));
        unit_fields_.insert(it.key(), combo);
        form->addRow(unit_labels.value(it.key()), combo);
    }

    auto* sheet_page=new QWidget(sections_);
    sheet_page->setObjectName("globalSheetSettings");
    auto* sheet_form=new QFormLayout(sheet_page);
    const QMap<QString, QString> path_labels{
        {"WorkingDirectory", settings_.text("global.path.working_directory",
            tr("Výchozí pracovní adresář"))},
        {"Materials", settings_.text("global.path.materials", tr("Knihovna materiálů"))},
        {"Templates", settings_.text("global.path.templates", tr("Šablony"))},
        {"Formats", settings_.text("global.path.formats", tr("Formáty výkresů"))},
        {"SketchEquations", settings_.text("file_manager.source.sketch_equations", QStringLiteral("Sketch equations"))},
        {"Symbols", settings_.text("global.path.symbols", tr("Symboly"))},
        {"Forms", settings_.text("global.path.forms", tr("Knihovna FORM"))},
        {"Bending", tr("Bending tool library")},
        {"Localization", settings_.text("global.path.localization", tr("Překlady"))}};
    for (auto it = path_labels.cbegin(); it != path_labels.cend(); ++it) {
        const bool sheet_path=it.key()=="Forms"||it.key()=="Bending";
        auto* page=sheet_path?sheet_page:general;
        auto* row = new QWidget(page);
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(0, 0, 0, 0);
        auto* edit = new QLineEdit(settings_.configured_paths.value(it.key()), row);
        edit->setObjectName(QStringLiteral("globalPath") + it.key());
        auto* browse = new QPushButton(
            settings_.text("button.browse", tr("Procházet...")), row);
        connect(browse, &QPushButton::clicked, this,
                [this, key = it.key()] { browse_path(key); });
        row_layout->addWidget(edit, 1);
        row_layout->addWidget(browse);
        path_fields_.insert(it.key(), edit);
        auto* row_form = sheet_path ? sheet_form : form;
        row_form->addRow(it.value(), row);
        if(system_setup_&&it.key()!="WorkingDirectory"&&it.key()!="Templates") {
            row->hide();
            if (auto* label = row_form->labelForField(row)) label->hide();
        }
    }
    general_layout->addLayout(form);
    auto* language_note = new QLabel(tr("Po změně jazyka restartujte aplikaci, aby se přeložily i všechny otevřené nabídky a panely."), this);
    language_note->setWordWrap(true);
    general_layout->addWidget(language_note);
    if(system_setup_) {
        template_page_=new QWidget(sections_);auto* template_form=new QFormLayout(template_page_);
        part_template_=new QComboBox(template_page_);part_template_->setEditable(true);part_template_->setObjectName("setupPartTemplate");
        assembly_template_=new QComboBox(template_page_);assembly_template_->setEditable(true);assembly_template_->setObjectName("setupAssemblyTemplate");
        skeleton_template_=new QComboBox(template_page_);skeleton_template_->setEditable(true);skeleton_template_->setObjectName("setupSkeletonTemplate");
        drawing_template_=new QComboBox(template_page_);drawing_template_->setEditable(true);drawing_template_->setObjectName("setupDrawingTemplate");
        const QDir templates(settings_.resolved_paths.value("Templates"));
        part_template_->addItems(templates.entryList({"*.prtz"},QDir::Files));part_template_->setCurrentText(settings_.part_template);
        assembly_template_->addItems(templates.entryList({"*.asmz"},QDir::Files));assembly_template_->setCurrentText(settings_.assembly_template);
        skeleton_template_->addItems(templates.entryList({"*.prtz"},QDir::Files));skeleton_template_->setCurrentText(settings_.skeleton_template);
        drawing_template_->addItems(drawing_starters(templates));drawing_template_->setCurrentText(settings_.drawing_template);
        template_form->addRow(tr("Výchozí šablona dílu"),part_template_);
        template_form->addRow(tr("Výchozí šablona sestavy"),assembly_template_);
        template_form->addRow(tr("Výchozí šablona Skeletonu"),skeleton_template_);
        template_form->addRow(tr("Startovací výkres"),drawing_template_);
        auto* note=new QLabel(tr("Jednotky šablon dílu, sestavy a Skeletonu musí odpovídat předvolbě. Startovací výkres určuje listy, rámeček a razítko."),template_page_);
        note->setWordWrap(true);template_form->addRow(note);
        sections_->addTab(template_page_,tr("Šablony"));
        connect(unit_preset_,&QComboBox::currentIndexChanged,this,[this]{
            const auto unit=unit_preset_->currentData().toString();if(unit.isEmpty())return;
            unit_fields_["Length"]->setCurrentText(unit);unit_fields_["Angle"]->setCurrentText("deg");
            unit_fields_["Mass"]->setCurrentText(unit=="mm"?"kg":"lb");
            unit_fields_["Stress"]->setCurrentText(unit=="mm"?"MPa":"psi");
            unit_fields_["Temperature"]->setCurrentText(unit=="mm"?"C":"F");
            unit_fields_["Time"]->setCurrentText("s");
            part_template_->setCurrentText("START_PART_"+unit+".prtz");
            assembly_template_->setCurrentText("START_ASSEMBLY_"+unit+".asmz");
            skeleton_template_->setCurrentText("START_SKELETON_"+unit+".prtz");
        });
    }
    if(!system_setup_) {
        auto* part_page=new QWidget(sections_);part_page->setObjectName("globalPartSettings");
        auto* part_form=new QFormLayout(part_page);
        part_form->addRow(tr("Výchozí šablona dílu"),template_row(part_template_,"Part",settings_.part_template,part_page));
        part_form->addRow(tr("Výchozí šablona Skeletonu"),template_row(skeleton_template_,"Skeleton",settings_.skeleton_template,part_page));
        sections_->addTab(part_page,tr("Díl"));
        auto* assembly_page=new QWidget(sections_);assembly_page->setObjectName("globalAssemblySettings");
        auto* assembly_form=new QFormLayout(assembly_page);
        assembly_form->addRow(tr("Výchozí šablona sestavy"),template_row(assembly_template_,"Assembly",settings_.assembly_template,assembly_page));
        sections_->addTab(assembly_page,tr("Sestava"));
    }
    sheet_cut_tolerance_=new ui::DecimalDoubleSpinBox(sheet_page);
    sheet_cut_tolerance_->setObjectName("globalSheetCutTolerance");
    sheet_cut_tolerance_->setDecimals(6);sheet_cut_tolerance_->setRange(.000001,1.);
    sheet_cut_tolerance_->setSingleStep(.01);sheet_cut_tolerance_->setSuffix(" mm");
    sheet_cut_tolerance_->setValue(settings_.sheet_cut_tolerance);
    sheet_form->addRow(tr("Tolerance řezu plechem"),sheet_cut_tolerance_);
    auto* sheet_note=new QLabel(tr("Výchozí hodnota pro nové díly. Otevřené a uložené díly používají své vlastní nastavení."),sheet_page);
    sheet_note->setWordWrap(true);sheet_form->addRow(sheet_note);
    sheet_flat_variant_suffix_=new QLineEdit(settings_.sheet_flat_variant_suffix,sheet_page);
    sheet_flat_variant_suffix_->setObjectName("globalSheetFlatVariantSuffix");
    sheet_flat_variant_suffix_->setToolTip(tr("Připojí se k názvu souboru bez přípony, například konzola_flat. Název lze před potvrzením upravit ve Family Table."));
    sheet_form->addRow(tr("Přípona názvu rozvinuté varianty"),sheet_flat_variant_suffix_);
    bending_tables_enabled_=new QCheckBox(tr("Use bending tables for new parts"),sheet_page);
    bending_tables_enabled_->setObjectName("globalUseBendingTables");
    bending_tables_enabled_->setChecked(settings_.bending_tables_enabled);sheet_form->addRow(bending_tables_enabled_);
    bending_material_group_=new QComboBox(sheet_page);bending_material_group_->setObjectName("globalBendingMaterialGroup");
    const auto directory=[this]{return QDir(QFileInfo(settings_.config_path).absolutePath()).absoluteFilePath(path_fields_["Bending"]->text().trimmed());};
    const auto refresh_groups=[this,directory]{
        const auto selected=bending_material_group_->currentIndex()<0?settings_.bending_material_group:bending_material_group_->currentData().toString();
        bending_material_group_->clear();bending_material_group_->addItem(tr("Choose a bending material group"),QString{});
        try {for(const auto& group:read_bending_catalogue(directory()).groups)
            bending_material_group_->addItem(bending_group_name(group,settings_.language),QString::fromStdString(group.id));}
        catch(const std::exception& error){show_submission_error(tr(error.what()));}
        const int index=bending_material_group_->findData(selected);bending_material_group_->setCurrentIndex(std::max(0,index));
    };
    refresh_groups();sheet_form->addRow(tr("Bending material group"),bending_material_group_);
    auto* edit_bending=new QPushButton(tr("Manage bending tables..."),sheet_page);edit_bending->setObjectName("globalEditBendingTables");sheet_form->addRow(edit_bending);
    connect(path_fields_["Bending"],&QLineEdit::editingFinished,this,refresh_groups);
    connect(edit_bending,&QPushButton::clicked,this,[this,directory,refresh_groups]{
        try {
            const auto path=directory();
            BendingToolsEditor editor(read_bending_catalogue(path),settings_.language,
                [path](const auto& catalogue){write_bending_catalogue(path,catalogue);},parentWidget());
            editor.exec();refresh_groups();
        }catch(const std::exception& error){show_submission_error(tr(error.what()));}
    });
    auto* bending_note=new QLabel(tr("Bending groups are independent of physical materials. Saved parts keep their selected tool data; editing the library does not update them."),sheet_page);
    bending_note->setWordWrap(true);sheet_form->addRow(bending_note);
    sections_->addTab(sheet_page,tr("Plechy"));
    auto* cam_page=new QWidget(sections_);cam_page->setObjectName("globalCamSettings");
    auto* cam_layout=new QVBoxLayout(cam_page);auto* cam_form=new QFormLayout;
    cam_layout->addLayout(cam_form);
    for(const auto& [key,label]:{std::pair{"CamMachines",tr("CAM machine library")},
                               std::pair{"CamTools",tr("CAM tool library")},
                               std::pair{"CamFixtures",tr("CAM workholding library")}}) {
        auto* row=new QWidget(cam_page);auto* layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);
        auto* edit=new QLineEdit(settings_.configured_paths.value(key),row);edit->setObjectName(QStringLiteral("globalPath")+key);
        auto* browse=new QPushButton(settings_.text("button.browse",tr("Procházet...")),row);
        browse->setObjectName(QStringLiteral("globalBrowse")+key);
        connect(browse,&QPushButton::clicked,this,[this,key]{browse_path(key);});
        layout->addWidget(edit,1);layout->addWidget(browse);path_fields_.insert(key,edit);cam_form->addRow(label,row);
    }
    auto* cam_note=new QLabel(tr("Libraries may contain subfolders. Paths are relative to this configuration file. A CAM setup keeps its own copy of each selected definition."),cam_page);
    cam_note->setWordWrap(true);cam_layout->addWidget(cam_note);cam_layout->addStretch();sections_->addTab(cam_page,tr("CAM"));
    auto* drawing_page=new QWidget(sections_);drawing_page->setObjectName("globalDrawingSettings");
    auto* drawing_form=new QFormLayout(drawing_page);
    if(!system_setup_)
        drawing_form->addRow(tr("Startovací výkres"),template_row(drawing_template_,"Drawing",settings_.drawing_template,drawing_page));
    const auto starter=[this](const QString& language,bool inches) {
        const auto directory=std::filesystem::path(settings_.resolved_paths.value("Templates").toStdU16String());
        return QString::fromStdString(distribution::default_drawing(directory,language.toStdString(),inches));
    };
    connect(language_,&QComboBox::currentTextChanged,this,[this,starter,previous=settings_.language](const QString& language) mutable {
        for(const bool inches:{false,true})
            if(drawing_template_->currentText()==starter(previous,inches)) {
                drawing_template_->setCurrentText(starter(language,inches));
                break;
            }
        previous=language;
    });
    connect(unit_fields_["Length"],&QComboBox::currentTextChanged,this,[this,starter](const QString& unit) {
        const auto language=language_->currentText();
        const auto old=starter(language,unit!="in");
        const auto next=starter(language,unit=="in");
        if(drawing_template_->currentText()==old && drawing_template_->findText(next)>=0)
            drawing_template_->setCurrentText(next);
    });
    drawing_view_orientation_=new QComboBox(drawing_page);drawing_view_orientation_->setObjectName("globalDrawingViewOrientation");
    for(const auto* key:{"front","back","left","right","top","bottom","isometric"})
        drawing_view_orientation_->addItem(standard_view_label(std::string_view(key)=="isometric"?"default":key),key);
    drawing_view_orientation_->setCurrentIndex(std::max(0,drawing_view_orientation_->findData(settings_.drawing_view_orientation)));
    drawing_form->addRow(tr("Základní pohled"),drawing_view_orientation_);
    drawing_dimension_precision_=new QComboBox(drawing_page);
    drawing_dimension_precision_->setObjectName("globalDrawingDimensionPrecision");
    for(int decimals=0;decimals<=12;++decimals)
        drawing_dimension_precision_->addItem(locale().toString(0.,'f',decimals),decimals);
    drawing_dimension_precision_->setCurrentIndex(std::clamp(settings_.drawing_dimension_decimal_places,0,12));
    drawing_dimension_precision_->setToolTip(tr("Automatic dimensions use a linear distance when the angle from parallel is below one increment of this precision in degrees. Existing dimensions retain their own precision."));
    drawing_form->addRow(tr("Default dimension precision"),drawing_dimension_precision_);
    drawing_view_style_=new QComboBox(drawing_page);drawing_view_style_->setObjectName("globalDrawingViewStyle");
    drawing_view_style_->addItem(tr("Pouze viditelné hrany"),"visible_edges");
    drawing_view_style_->addItem(tr("Viditelné a skryté hrany"),"hidden_edges");
    drawing_view_style_->addItem(tr("Stínované s hranami"),"shaded_with_edges");
    drawing_view_style_->addItem(tr("Stínované bez hran"),"shaded");
    drawing_view_style_->setCurrentIndex(std::max(0,drawing_view_style_->findData(settings_.drawing_view_style)));
    drawing_form->addRow(tr("Výchozí zobrazení pohledu"),drawing_view_style_);
    drawing_tangent_edges_=new QComboBox(drawing_page);drawing_tangent_edges_->setObjectName("globalDrawingTangentEdges");
    drawing_tangent_edges_->addItem(tr("Silné čáry"),"visible");
    drawing_tangent_edges_->addItem(tr("Tenké čáry"),"thin");
    drawing_tangent_edges_->addItem(tr("Skrýt"),"hidden");
    drawing_tangent_edges_->setCurrentIndex(std::max(0,drawing_tangent_edges_->findData(settings_.drawing_tangent_edges)));
    drawing_form->addRow(tr("Tečné hrany"),drawing_tangent_edges_);
    drawing_properties_after_placement_=new QCheckBox(tr("Po umístění pohledu otevřít vlastnosti"),drawing_page);
    drawing_properties_after_placement_->setObjectName("globalDrawingPropertiesAfterPlacement");
    drawing_properties_after_placement_->setChecked(settings_.drawing_view_properties_after_placement);
    drawing_form->addRow(drawing_properties_after_placement_);
    drawing_pdf_directory_=new QLineEdit(settings_.drawing_pdf_directory,drawing_page);drawing_pdf_directory_->setObjectName("globalDrawingPdfDirectory");
    drawing_dxf_directory_=new QLineEdit(settings_.drawing_dxf_directory,drawing_page);drawing_dxf_directory_->setObjectName("globalDrawingDxfDirectory");
    drawing_form->addRow(tr("Složka PDF"),drawing_pdf_directory_);
    drawing_form->addRow(tr("Složka DXF"),drawing_dxf_directory_);
    auto* drawing_note=new QLabel(tr("Cesty jsou relativní k uloženému výkresu. PDF obsahuje všechny listy, DXF pouze aktuální list. Projekční pohled přebírá zobrazení rodiče."),drawing_page);
    drawing_note->setWordWrap(true);drawing_form->addRow(drawing_note);
    sections_->addTab(drawing_page,tr("Výkres"));
    auto* dxf=new QWidget(sections_);
    auto* dxf_form=new QFormLayout(dxf);
    auto* start=new QLineEdit(settings_.dxf_template,dxf);start->setObjectName("dxfTemplate");
    auto* browse=new QPushButton(resource_icon("open"),tr("Open DXF"),dxf);
    auto* source=new QHBoxLayout;source->addWidget(start);source->addWidget(browse);
    dxf_form->addRow(tr("DXF template"),source);
    connect(browse,&QPushButton::clicked,this,[this,start] {
        const auto path=open_file(this,tr("Open DXF"),settings_.resolved_paths.value("Templates"),
            tr("DXF (*.dxf)"),settings_.translations);
        if(!path.isEmpty())start->setText(path);
    });
    auto* snap=new QCheckBox(tr("Object snaps"),dxf);snap->setObjectName("dxfSnapDefault");snap->setChecked(settings_.dxf_snap);
    auto* ortho=new QCheckBox(tr("Ortho"),dxf);ortho->setObjectName("dxfOrthoDefault");ortho->setChecked(settings_.dxf_ortho);
    dxf_form->addRow(snap);dxf_form->addRow(ortho);
    auto* arrow=new QComboBox(dxf);arrow->setObjectName("dxfArrow");
    arrow->addItems({tr("Filled arrow"),tr("Open arrow"),tr("Tick")});
    arrow->setCurrentIndex(settings_.dxf_arrow);dxf_form->addRow(tr("Dimension ends"),arrow);
    for(const bool text:{true,false}) {
        auto* field=new QDoubleSpinBox(dxf);field->setRange(.01,10000.);field->setDecimals(2);
        field->setObjectName(text?"dxfTextSize":"dxfArrowSize");
        field->setValue(text?settings_.dxf_text_size:settings_.dxf_arrow_size);
        dxf_form->addRow(text?tr("Text height"):tr("Arrow size"),field);
    }
    auto* digits=new QSpinBox(dxf);digits->setObjectName("dxfPrecision");
    digits->setRange(0,8);digits->setValue(settings_.dxf_precision);dxf_form->addRow(tr("Decimal places"),digits);
    sections_->addTab(dxf,"DXF");
    browser_page_=new QWidget(sections_);
    auto* browser_form=new QFormLayout(browser_page_);
    browser_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    browser_home_=new QLineEdit(settings_.browser.home,browser_page_);
    browser_home_->setObjectName("browserHomePage");
    browser_home_->setPlaceholderText(tr("Leave empty for a blank page."));
    browser_form->addRow(tr("Home page"),browser_home_);
    const auto browser_check=[&](const char* name,const QString& label,bool checked){
        auto* field=new QCheckBox(label,browser_page_);field->setObjectName(name);field->setChecked(checked);browser_form->addRow(field);return field;
    };
    browser_start_=browser_check("browserOpenOnStartup",tr("Open browser on startup"),settings_.browser.open_on_start);
    browser_download_=browser_check("browserAskDownloadPath",tr("Always ask where to download files"),settings_.browser.ask_download_path);
    browser_cookies_=browser_check("browserBlockThirdPartyCookies",tr("Block third-party cookies"),settings_.browser.block_third_party_cookies);
    browser_save_passwords_=browser_check("browserSavePasswords",tr("Offer to save passwords"),settings_.browser.save_passwords);
    browser_autofill_=browser_check("browserAutofillPasswords",tr("Fill saved passwords"),settings_.browser.autofill_passwords);
    const auto browser_button=[&](const QString& label,std::function<void()> action){
        auto* button=new QPushButton(label,browser_page_);browser_form->addRow(button);connect(button,&QPushButton::clicked,this,action);
    };
    browser_button(tr("Manage passwords"),[this]{if(browser_passwords)browser_passwords();});
    browser_button(tr("Clear cookies"),[this]{
        if(browser_clear_cookies&&QMessageBox::question(this,tr("Clear cookies"),tr("Clear website cookies? This signs you out of websites and keeps saved passwords."))==QMessageBox::Yes)browser_clear_cookies();
    });
    browser_button(tr("Clear cache"),[this]{if(browser_clear_cache)browser_clear_cache();});
    sections_->addTab(browser_page_,tr("Web browser"));
    auto* identities_page=new QWidget(sections_);
    auto* identity_layout=new QVBoxLayout(identities_page);
    auto* identities=new QTableWidget(0,3,identities_page);
    identities->setObjectName("storageIdentities");
    identities->setHorizontalHeaderLabels({QString{},tr("Identity name"),tr("Company")});
    identities->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    identities->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Fixed);
    identities->setColumnWidth(0,34);
    identities->verticalHeader()->setDefaultSectionSize(34);
    identities->setSelectionMode(QAbstractItemView::NoSelection);
    identities->setTabKeyNavigation(false);
    identity_layout->addWidget(identities,1);
    for(const auto& id:settings_.file_manager.identities)append_identity_row(identities,id);
    append_identity_row(identities);
    connect(identities,&QTableWidget::cellClicked,identities,[identities](int row,int column){
        if(column==0 && row==identities->rowCount()-1)identities->cellWidget(row,1)->setFocus();
    });
    sections_->addTab(identities_page,tr("Identities"));
    file_manager_page_=new QWidget(sections_);file_manager_page_->setObjectName("globalFileManagerSettings");
    auto* file_manager_layout=new QVBoxLayout(file_manager_page_);
    auto* source_label=new QLabel(tr("Zdroje dat"),file_manager_page_);
    auto source_font=source_label->font();source_font.setBold(true);source_label->setFont(source_font);
    file_manager_layout->addWidget(source_label);
    class SourceTable final : public QTableWidget {
    public:
        using QTableWidget::QTableWidget;
        QSize sizeHint()const override {
            auto hint=QTableWidget::sizeHint();
            const auto rows=std::min(12,rowCount());
            const auto header=horizontalHeader()->sizeHint().height();
            hint.setHeight(std::max(hint.height(),header+rows*verticalHeader()->defaultSectionSize()+2*frameWidth()));
            return hint;
        }
    };
    file_manager_sources_=new SourceTable(file_manager_page_);
    file_manager_sources_->setObjectName("fileManagerSources");
    file_manager_sources_->setColumnCount(7);
    file_manager_sources_->setHorizontalHeaderLabels({tr("Zapnuto"),tr("Název"),tr("Cesta"),tr("Pouze pro čtení"),QStringLiteral("STORAGE"),tr("Identity"),tr("Part library")});
    file_manager_sources_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    file_manager_sources_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    file_manager_sources_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
    file_manager_sources_->horizontalHeader()->setSectionResizeMode(3,QHeaderView::ResizeToContents);
    file_manager_sources_->horizontalHeader()->setSectionResizeMode(4,QHeaderView::ResizeToContents);
    file_manager_sources_->horizontalHeader()->setSectionResizeMode(5,QHeaderView::ResizeToContents);
    file_manager_sources_->horizontalHeader()->setSectionResizeMode(6,QHeaderView::ResizeToContents);
    file_manager_sources_->horizontalHeader()->moveSection(6,4);
    file_manager_sources_->verticalHeader()->hide();
    file_manager_sources_->setSelectionBehavior(QAbstractItemView::SelectRows);
    file_manager_sources_->setSelectionMode(QAbstractItemView::SingleSelection);
    const auto fill_identities=[identities](QComboBox* box,const QString& selected){
        box->clear();box->addItem(QStringLiteral("—"),QString{});
        for(int i=0;i<identities->rowCount()-1;++i){
            const auto id=identity_row(identities,i);
            if(id.name.isEmpty())continue;
            box->addItem(id.name+(id.company.isEmpty()?QString{}:" · "+id.company),id.id);
        }
        box->setCurrentIndex(std::max(0,box->findData(selected)));
    };
    connect(sections_,&QTabWidget::currentChanged,this,[this,fill_identities]{
        if(sections_->currentWidget()!=file_manager_page_)return;
        for(int i=0;i<file_manager_sources_->rowCount();++i)
            if(auto* box=qobject_cast<QComboBox*>(file_manager_sources_->cellWidget(i,5)))
                fill_identities(box,box->currentData().toString());
    });
    const auto add_source_row=[this,fill_identities](const FileManagerSource& source){
        const int row=file_manager_sources_->rowCount();file_manager_sources_->insertRow(row);
        auto* enabled=new QTableWidgetItem;enabled->setCheckState(source.enabled?Qt::Checked:Qt::Unchecked);
        enabled->setFlags(enabled->flags()&~Qt::ItemIsEditable);
        enabled->setData(Qt::UserRole,source.id);enabled->setData(Qt::UserRole+1,source.factory);
        auto* name=new QTableWidgetItem(source.name);
        if(source.factory){
            name->setData(Qt::UserRole,source.name);
            name->setText(localized_directory_label(source.resolved_path,settings_.language,source.name));
            name->setFlags(name->flags()&~Qt::ItemIsEditable);
        }
        auto* path=new QTableWidgetItem(QDir::toNativeSeparators(source.path));
        if(source.factory && (source.id=="directory_prototypes"||source.id=="sketch_equations"))
            path->setFlags(path->flags()&~Qt::ItemIsEditable);
        auto* read_only=new QTableWidgetItem;read_only->setCheckState(source.read_only?Qt::Checked:Qt::Unchecked);
        read_only->setFlags(read_only->flags()&~Qt::ItemIsEditable);
        file_manager_sources_->setItem(row,0,enabled);file_manager_sources_->setItem(row,1,name);
        file_manager_sources_->setItem(row,2,path);file_manager_sources_->setItem(row,3,read_only);
        auto* storage=new QTableWidgetItem;
        storage->setFlags(storage->flags()&~Qt::ItemIsEditable);
        storage->setCheckState(source.storage ? Qt::Checked : Qt::Unchecked);
        storage->setToolTip(tr("Enable manual folder publishing to STORAGE. Source ID: %1").arg(source.id));
        file_manager_sources_->setItem(row,4,storage);
        auto* box=new QComboBox(file_manager_sources_);
        box->setMinimumContentsLength(12);box->setMaximumWidth(230);
        fill_identities(box,source.storage_identity);
        file_manager_sources_->setCellWidget(row,5,box);
        auto* library=new QTableWidgetItem;
        library->setCheckState(source.is_part_library()?Qt::Checked:Qt::Unchecked);
        library->setFlags(library->flags()&~Qt::ItemIsEditable);
        library->setToolTip(tr("Protect this source and its subfolders. Insert Parts as read-only links or editable working copies."));
        if(source.factory)library->setFlags(library->flags()&~Qt::ItemIsUserCheckable&~Qt::ItemIsEnabled);
        if(source.factory_part_library())
            read_only->setFlags(read_only->flags()&~Qt::ItemIsUserCheckable&~Qt::ItemIsEnabled);
        file_manager_sources_->setItem(row,6,library);
    };
    const auto source_group=[&](const QString& title,const QString& id){
        auto* table=file_manager_sources_;
        const int row=table->rowCount();table->insertRow(row);
        table->setSpan(row,0,1,table->columnCount());
        auto* toggle=new QToolButton(table);
        toggle->setObjectName(id);toggle->setText(title);toggle->setCheckable(true);toggle->setChecked(true);
        toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);toggle->setArrowType(Qt::DownArrow);
        table->setCellWidget(row,0,toggle);
        connect(toggle,&QToolButton::toggled,table,[table,toggle,row](bool open){
            toggle->setArrowType(open?Qt::DownArrow:Qt::RightArrow);
            for(int i=row+1;i<table->rowCount()&&table->item(i,0);++i){
                if(!open&&table->currentRow()==i)table->setCurrentCell(-1,-1);
                table->setRowHidden(i,!open);
            }
        });
        return toggle;
    };
    auto* factory_group=source_group("ZIMA-CAD","fileManagerFactoryGroup");
    for(const auto& source:settings_.file_manager.sources)
        if(source.factory&&source.id!="engineering_tables")add_source_row(source);
    factory_group->setChecked(false);
    for(const auto& source:settings_.file_manager.sources){
        if(!source.factory||source.id!="engineering_tables")continue;
        auto* engineering_group=source_group(localized_directory_label(source.resolved_path,settings_.language,source.name),"fileManagerEngineeringGroup");
        add_source_row(source);
        engineering_group->setChecked(false);
    }
    auto* user_group=source_group(tr("My sources"),"fileManagerUserGroup");
    for(const auto& source:settings_.file_manager.sources)
        if(!source.factory)add_source_row(source);
    file_manager_layout->addWidget(file_manager_sources_,1);
    auto* source_actions=new QHBoxLayout;
    const auto source_button=[&](const QString& text,const char* name,std::function<void()> action){
        auto* button=new QPushButton(text,file_manager_page_);button->setObjectName(name);source_actions->addWidget(button);
        connect(button,&QPushButton::clicked,this,std::move(action));return button;
    };
    source_button(tr("Přidat"),"fileManagerAddSource",[this,add_source_row,user_group]{
        const QString path=choose_directory(this,tr("Vybrat zdroj dat"),
            QDir::homePath(),settings_.translations);
        if(path.isEmpty())return;
        FileManagerSource source;source.id=QStringLiteral("custom-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
        source.name=QFileInfo(path).fileName();source.path=QDir::toNativeSeparators(path);source.resolved_path=path;
        source.enabled=true;source.read_only=false;
        user_group->setChecked(true);add_source_row(source);
        file_manager_sources_->selectRow(file_manager_sources_->rowCount()-1);
    });
    const auto source_row=[this](int row){
        return row>=0&&row<file_manager_sources_->rowCount()&&file_manager_sources_->item(row,0);
    };
    auto* remove_source=source_button(tr("Odebrat"),"fileManagerRemoveSource",[this,source_row]{
        const int row=file_manager_sources_->currentRow();
        if(source_row(row)&&!file_manager_sources_->item(row,0)->data(Qt::UserRole+1).toBool())
            file_manager_sources_->removeRow(row);
    });
    connect(path_fields_.value("SketchEquations"),&QLineEdit::textChanged,this,[this](const QString& path){
        for(int row=0;row<file_manager_sources_->rowCount();++row){
            const auto* id=file_manager_sources_->item(row,0);
            if(id&&id->data(Qt::UserRole).toString()=="sketch_equations")
                file_manager_sources_->item(row,2)->setText(QDir::toNativeSeparators(path.trimmed()));
        }
    });
    auto* browse_source=source_button(tr("Procházet…"),"fileManagerBrowseSource",[this,source_row]{
        const int row=file_manager_sources_->currentRow();if(!source_row(row))return;
        if(file_manager_sources_->item(row,0)->data(Qt::UserRole).toString()=="sketch_equations"){
            browse_path("SketchEquations");return;
        }
        if(file_manager_sources_->item(row,0)->data(Qt::UserRole).toString()=="directory_prototypes"){
            browse_path("DirectoryPrototypes");return;
        }
        const QString path=choose_directory(this,tr("Vybrat zdroj dat"),
            file_manager_sources_->item(row,2)->text(),settings_.translations);
        if(!path.isEmpty())file_manager_sources_->item(row,2)->setText(QDir::toNativeSeparators(path));
    });
    source_actions->addStretch();
    const auto move_source=[this,source_row](int delta){
        const int row=file_manager_sources_->currentRow(),target=row+delta;
        if(!source_row(row)||!source_row(target))return;
        auto* a=qobject_cast<QComboBox*>(file_manager_sources_->cellWidget(row,5));
        auto* b=qobject_cast<QComboBox*>(file_manager_sources_->cellWidget(target,5));
        const int previous=a->currentIndex();
        a->setCurrentIndex(b->currentIndex());b->setCurrentIndex(previous);
        for(int column:{0,1,2,3,4,6}){
            auto* first=file_manager_sources_->takeItem(row,column);
            auto* second=file_manager_sources_->takeItem(target,column);
            file_manager_sources_->setItem(target,column,first);file_manager_sources_->setItem(row,column,second);
        }
        file_manager_sources_->selectRow(target);
    };
    auto* up_source=source_button(tr("Nahoru"),"fileManagerSourceUp",[move_source]{move_source(-1);});
    auto* down_source=source_button(tr("Dolů"),"fileManagerSourceDown",[move_source]{move_source(1);});
    const auto update_sources=[=,this]{
        const int row=file_manager_sources_->currentRow();
        const bool valid=source_row(row);
        remove_source->setEnabled(valid&&!file_manager_sources_->item(row,0)->data(Qt::UserRole+1).toBool());
        browse_source->setEnabled(valid);
        up_source->setEnabled(valid&&source_row(row-1));
        down_source->setEnabled(valid&&source_row(row+1));
    };
    connect(file_manager_sources_,&QTableWidget::currentCellChanged,this,update_sources);
    connect(file_manager_sources_->model(),&QAbstractItemModel::rowsRemoved,this,update_sources);
    update_sources();
    file_manager_layout->addLayout(source_actions);
    auto* file_manager_form=new QFormLayout;
    for(const auto& [key,label]:{std::pair{"DirectoryPrototypes",tr("Directory prototypes")},
            std::pair{"MetadataPrototypes",tr("Metadata templates")}}) {
        auto* row=new QWidget(file_manager_page_);auto* layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);
        auto* edit=new QLineEdit(settings_.configured_paths.value(key),row);edit->setObjectName(QStringLiteral("fileManager")+key);
        auto* browse=new QPushButton(tr("Procházet…"),row);layout->addWidget(edit,1);layout->addWidget(browse);
        path_fields_.insert(key,edit);file_manager_form->addRow(label,row);
        connect(browse,&QPushButton::clicked,this,[this,key]{browse_path(key);});
        if(QLatin1String(key)=="DirectoryPrototypes"){
            connect(edit,&QLineEdit::textChanged,this,[this](const QString& path){
                for(int row=0;row<file_manager_sources_->rowCount();++row){
                    const auto* id=file_manager_sources_->item(row,0);
                    if(id && id->data(Qt::UserRole).toString()=="directory_prototypes")
                        file_manager_sources_->item(row,2)->setText(QDir::toNativeSeparators(path.trimmed()));
                }
            });
        }
        auto* open=new QPushButton(resource_icon("web-folder"),tr("Open folder"),row);
        open->setObjectName(QStringLiteral("fileManagerOpen")+key);
        layout->addWidget(open);
        connect(open,&QPushButton::clicked,this,[this,edit]{
            const auto path=configured_directory(edit->text());
            if(path.isEmpty() || !QFileInfo(path).isDir() || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
                QMessageBox::warning(this,tr("Správce souborů"),tr("Cannot open folder %1").arg(QDir::toNativeSeparators(path)));
        });
    }
    file_manager_company_name_=new QLineEdit(settings_.file_manager.company_name,file_manager_page_);
    prepare_company_logo(settings_.default_company_logo());
    file_manager_company_logo_=new QLineEdit(settings_.file_manager.company_logo,file_manager_page_);
    file_manager_company_logo_->setObjectName("fileManagerCompanyLogo");
    file_manager_company_logo_->setPlaceholderText(QDir::toNativeSeparators(settings_.default_company_logo()));
    file_manager_company_website_=new QLineEdit(settings_.file_manager.company_website,file_manager_page_);
    auto* logo_row=new QWidget(file_manager_page_);auto* logo_layout=new QHBoxLayout(logo_row);logo_layout->setContentsMargins(0,0,0,0);
    logo_layout->addWidget(file_manager_company_logo_,1);auto* logo_browse=new QPushButton(tr("Procházet…"),logo_row);logo_layout->addWidget(logo_browse);
    logo_browse->setObjectName("fileManagerBrowseCompanyLogo");
    const auto logo_path=[this]{
        const auto choice=file_manager_company_logo_->text().trimmed();
        return choice.isEmpty()?settings_.default_company_logo():configured_directory(choice);
    };
    connect(logo_browse,&QPushButton::clicked,this,[this,logo_path]{
        const QString path=open_file(this,tr("Vybrat firemní logo"),logo_path(),
            tr("Obrázky (*.svg *.png *.jpg *.jpeg *.webp)"),settings_.translations);
        if(!path.isEmpty())file_manager_company_logo_->setText(QDir::toNativeSeparators(path));
    });
    auto* logo_open=new QPushButton(resource_icon("web-folder"),tr("Open folder"),logo_row);
    logo_open->setObjectName("fileManagerOpenCompanyLogo");
    logo_layout->addWidget(logo_open);
    connect(logo_open,&QPushButton::clicked,this,[this,logo_path]{
        const auto file=logo_path();
        const auto path=QFileInfo(file).absolutePath();
        if(file.isEmpty()||!QFileInfo(path).isDir()||!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            QMessageBox::warning(this,tr("Správce souborů"),tr("Cannot open folder %1").arg(QDir::toNativeSeparators(path)));
    });
    file_manager_default_view_=new QComboBox(file_manager_page_);
    file_manager_default_view_->addItem(tr("Přehled"),"overview");file_manager_default_view_->addItem(tr("Soubory"),"files");
    file_manager_default_view_->setCurrentIndex(std::max(0,file_manager_default_view_->findData(settings_.file_manager.default_view)));
    file_manager_thumbnail_size_=new QSpinBox(file_manager_page_);file_manager_thumbnail_size_->setRange(64,256);
    file_manager_thumbnail_size_->setSuffix(" px");file_manager_thumbnail_size_->setValue(settings_.file_manager.thumbnail_size);
    file_manager_show_hidden_=new QCheckBox(tr("Zobrazovat skryté a systémové soubory"),file_manager_page_);
    file_manager_show_hidden_->setChecked(settings_.file_manager.show_hidden);
    file_manager_form->addRow(tr("Název firmy"),file_manager_company_name_);
    file_manager_form->addRow(tr("Firemní logo"),logo_row);
    file_manager_form->addRow(tr("Web firmy"),file_manager_company_website_);
    file_manager_form->addRow(tr("Výchozí zobrazení"),file_manager_default_view_);
    file_manager_form->addRow(tr("Velikost náhledů"),file_manager_thumbnail_size_);
    file_manager_form->addRow(file_manager_show_hidden_);
    file_manager_hidden_patterns_=new QPlainTextEdit(settings_.file_manager.hidden_patterns.join('\n'),file_manager_page_);file_manager_hidden_patterns_->setObjectName("fileManagerGlobalFilters");file_manager_hidden_patterns_->setMaximumHeight(100);file_manager_hidden_patterns_->setToolTip(tr("One name or wildcard pattern per line. Matches files and folders, without case sensitivity."));
    file_manager_form->addRow(tr("Global file filters"),file_manager_hidden_patterns_);
    file_manager_layout->addLayout(file_manager_form);
    sections_->addTab(file_manager_page_,tr("Správce souborů"));
    if(!system_setup_){
        backup_page_=new BackupPage(settings_,file_manager_sources_,sections_);
        sections_->addTab(backup_page_,tr("Backups"));
    }
    updates_ = new UpdatesPage([this](bool rollback) {
        auto* service = UpdateService::get();
        const auto blocker = service->restartBlocker();
        if (!blocker.isEmpty()) {
            QMessageBox::information(this, tr("Před restartem"), blocker);
            return;
        }
        // Use the same validated OK path as the ordinary confirmation action.
        bool accepted = false;
        const auto connection = connect(this, &QDialog::accepted, this, [&accepted] { accepted = true; });
        buttons()->button(QDialogButtonBox::Ok)->click();
        disconnect(connection);
        if (accepted) { if (rollback) service->rollback(); else service->restartPrepared(); }
    }, sections_);
    sections_->addTab(updates_, tr("Aktualizace"));
    ai_preferences_path_ = settings_.installation_root.isEmpty() ? settings_.base_config_path
        : settings_.installation_root + "/config/config.ini";
    ai_ = new AiSettingsPage(ai_preferences_path_, sections_);
    sections_->addTab(ai_, tr("AI"));
    desktop_ = desktop_context?desktop::settings_page(sections_,*desktop_context):desktop::settings_page(sections_);
    sections_->addTab(desktop_, tr("Desktop integration"));
    if(!system_setup_) {
        // Give the file manager's source table the spare height. Other pages
        // keep the normal top-aligned form layout, including after switching back.
        setProperty("expandBottomTable",true);
        const int space=content_layout()->count();
        content_layout()->addStretch(1);
        connect(sections_,&QTabWidget::currentChanged,this,[this,space]{
            const bool sources=sections_->currentWidget()==file_manager_page_||sections_->currentWidget()==backup_page_;
            content_layout()->setStretchFactor(sections_,sources?1:0);
            content_layout()->setStretch(space,sources?0:1);
        });
        // Include the current language/style's complete tab strip in the
        // initial width; the shared subwindow helper bounds it to the owner.
        const auto margins=content_layout()->contentsMargins();
        const int width=std::max(820,sections_->tabBar()->sizeHint().width()+margins.left()+margins.right()+32);
        set_initial_size({width,0});
    }
    if(system_setup_) {
        // Hidden tabs still contribute to QStackedWidget's minimum size.
        // Remove the setup-inapplicable pages from the stack, retaining their
        // controls and existing settings values without sizing the wizard by them.
        for(int i=sections_->count()-1;i>=0;--i)if(sections_->widget(i)!=general&&sections_->widget(i)!=template_page_&&sections_->widget(i)!=desktop_)sections_->removeTab(i);
        const int natural_height=layout()->totalHeightForWidth(800);
        set_initial_size({800,natural_height>0?natural_height:minimumSizeHint().height()});set_centered_on_show();
        if(first_launch_)connect(this,&QDialog::rejected,this,[this]{
            if(!save_setup_status(settings_,"skipped"))QMessageBox::critical(this,tr("Uložení selhalo"),tr("Průběh nastavení nelze uložit."));
        });
    }
    connect(this, &QDialog::finished, updates_, [this] { updates_->cancelPendingInstallation(); });
    connect(this, &QDialog::rejected, this, [] {
        if (UpdateService::get()->busy()) UpdateService::get()->cancel();
    });
}

void GlobalSettingsDialog::show_updates() { sections_->setCurrentWidget(updates_); }
void GlobalSettingsDialog::show_ai() { sections_->setCurrentWidget(ai_); }
void GlobalSettingsDialog::show_browser() { sections_->setCurrentWidget(browser_page_); }
void GlobalSettingsDialog::show_file_manager() { sections_->setCurrentWidget(file_manager_page_); }

const ApplicationSettings& GlobalSettingsDialog::settings() const {
    return settings_;
}

QString GlobalSettingsDialog::templates_directory() const {
    const auto configured=QDir::fromNativeSeparators(path_fields_.value("Templates")->text().trimmed());
    return QDir(QFileInfo(settings_.config_path).absolutePath()).absoluteFilePath(configured);
}

QWidget* GlobalSettingsDialog::template_row(QComboBox*& field,const QString& kind,
        const QString& initial,QWidget* parent) {
    auto* row=new QWidget(parent);auto* layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);
    field=new QComboBox(row);field->setEditable(true);field->setObjectName("global"+kind+"Template");
    field->setMinimumContentsLength(18);field->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    const QString extension=kind=="Drawing"?"drwz":kind=="Assembly"?"asmz":"prtz";
    const QDir folder(templates_directory());
    field->addItems(kind=="Drawing"?drawing_starters(folder):folder.entryList({"*."+extension},QDir::Files));
    field->setCurrentText(initial);layout->addWidget(field,1);
    auto* browse=new QPushButton(tr("Procházet..."),row);browse->setObjectName("browse"+kind+"Template");layout->addWidget(browse);
    connect(browse,&QPushButton::clicked,this,[this,field,extension] {
        const auto path=open_file(this,tr("Startovací soubor"),QDir(templates_directory()).absoluteFilePath(field->currentText()),"*."+extension,settings_.translations);
        if(!path.isEmpty())field->setCurrentText(QDir(templates_directory()).relativeFilePath(path));
    });
    for(bool create:{true,false}) {
        auto* button=new QPushButton(create?tr("Vytvořit novou"):tr("Otevřít pro úpravu"),row);
        button->setObjectName((create?"create":"open")+kind+"Template");
        button->setToolTip(tr("Uloží nastavení a otevře startovací soubor pro úpravu."));
        layout->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this,field,kind,create]{edit_template(field,kind,create);});
    }
    return row;
}

void GlobalSettingsDialog::edit_template(QComboBox* field,const QString& kind,bool create) {
    auto path=QDir(templates_directory()).absoluteFilePath(field->currentText().trimmed());
    try {
        if(create) {
            const QString extension=kind=="Drawing"?"drwz":kind=="Assembly"?"asmz":"prtz";
            path=save_file(this,tr("Vytvořit startovací soubor"),
                QDir(templates_directory()).filePath("START_"+kind.toUpper()+"_custom."+extension),"*."+extension,extension,settings_.translations);
            if(path.isEmpty())return;
            if(QFileInfo::exists(path)) {
                show_submission_error(tr("Soubor již existuje. Zvolte nový název nebo otevřete existující šablonu."));return;
            }
            const auto target=std::filesystem::u8path(path.toStdString());
            if(kind=="Drawing") {
                auto pending=settings_;
                pending.language=language_->currentText();
                pending.units["Length"]=unit_fields_["Length"]->currentText();
                pending.resolved_paths["Formats"]=QDir(QFileInfo(settings_.config_path).absolutePath()).absoluteFilePath(path_fields_["Formats"]->text());
                workspace::NativeTemplateSettings templates;
                templates.first_sheet_name=tr("List %1").arg(1).toStdString();
                configure_new_drawing(templates,new_drawing_options(pending));
                auto drawing=workspace::drawing_from_template(templates);
                drawing.name=QFileInfo(path).completeBaseName().toStdString();drawing.save(target);
            } else {
                const auto initialize=[&](auto& document) {
                    document.name=QFileInfo(path).completeBaseName().toStdString();
                    for(auto it=unit_fields_.cbegin();it!=unit_fields_.cend();++it)
                        document.document_units[it.key().toStdString()]=it.value()->currentText().toStdString();
                    document.save(target);
                };
                if(kind=="Assembly") {auto document=assembly::AssemblyDocument::create_default();initialize(document);}
                else {auto document=document::PartDocument::create_default();initialize(document);}
            }
            field->setCurrentText(QDir(templates_directory()).relativeFilePath(path));
        }
        // Explicit editing creates a private language override, so changing
        // one starter cannot change the other six or the shared definition.
        if(!create&&kind=="Drawing"&&shared_drawing_starter(path)) {
            workspace::NativeTemplateSettings templates;
            templates.drawing_template=std::filesystem::path(path.toStdU16String());
            auto drawing=workspace::drawing_from_template(templates);
            drawing.save(templates.drawing_template);
        }
        if(!QFileInfo(path).isFile()) {show_submission_error(tr("Startovací soubor neexistuje."));return;}
        template_to_open_=path;
        buttons()->button(QDialogButtonBox::Ok)->click();
        if(result()!=QDialog::Accepted)template_to_open_.clear();
    } catch(const std::exception& error) {
        template_to_open_.clear();show_submission_error(tr("Startovací soubor nelze použít: %1").arg(tr(error.what())));
    }
}

QString GlobalSettingsDialog::configured_directory(const QString& text) const {
    const auto path=QDir::fromNativeSeparators(text.trimmed());
    if(path.isEmpty())return {};
    if(path=="~")return QDir::homePath();
    return QDir::cleanPath(QFileInfo(settings_.config_path).dir().absoluteFilePath(path));
}

void GlobalSettingsDialog::browse_path(const QString& key) {
    auto* edit = path_fields_.value(key);
    if (edit == nullptr) return;
    const auto initial = configured_directory(edit->text());
    const QString selected = choose_directory(
        this, settings_.text("file.select_directory", tr("Vybrat adresář")),
        initial.isEmpty()?QDir::homePath():initial, settings_.translations);
    if (selected.isEmpty()) return;
    const QDir config_directory(QFileInfo(settings_.config_path).absolutePath());
    QString display = config_directory.relativeFilePath(selected);
    if (display.startsWith("../")) display = selected;
    edit->setText(QDir::fromNativeSeparators(display));
}

bool GlobalSettingsDialog::submit() {
    if(!system_setup_&&(part_template_->currentText().trimmed()!=settings_.part_template||
            assembly_template_->currentText().trimmed()!=settings_.assembly_template||
            skeleton_template_->currentText().trimmed()!=settings_.skeleton_template||
            drawing_template_->currentText().trimmed()!=settings_.drawing_template||
            path_fields_["Templates"]->text().trimmed()!=settings_.configured_paths.value("Templates")||!template_to_open_.isEmpty())) {
        try {
            for(auto* field:{part_template_,assembly_template_,skeleton_template_,drawing_template_}) {
                const auto path=QDir(templates_directory()).absoluteFilePath(field->currentText().trimmed());
                if(field->currentText().trimmed().isEmpty()||
                   (!QFileInfo(path).isFile()&&!(field==drawing_template_&&shared_drawing_starter(path)))) {
                    show_submission_error(tr("Startovací soubor neexistuje.")+" "+path);field->setFocus();return false;
                }
            }
            workspace::NativeTemplateSettings templates;
            templates.directory=std::filesystem::u8path(templates_directory().toStdString());
            templates.part_template=std::filesystem::u8path(part_template_->currentText().trimmed().toStdString());
            templates.assembly_template=std::filesystem::u8path(assembly_template_->currentText().trimmed().toStdString());
            templates.drawing_template=std::filesystem::u8path(drawing_template_->currentText().trimmed().toStdString());
            static_cast<void>(workspace::part_from_template(templates));
            static_cast<void>(workspace::assembly_from_template(templates));
            static_cast<void>(workspace::drawing_from_template(templates));
            templates.part_template=std::filesystem::u8path(skeleton_template_->currentText().trimmed().toStdString());
            static_cast<void>(workspace::part_from_template(templates));
        } catch(const std::exception& error) {
            show_submission_error(tr("Startovací soubor nelze použít: %1").arg(tr(error.what())));return false;
        }
    }
    settings_.part_template=part_template_->currentText().trimmed();
    settings_.assembly_template=assembly_template_->currentText().trimmed();
    settings_.skeleton_template=skeleton_template_->currentText().trimmed();
    settings_.drawing_template=drawing_template_->currentText().trimmed();
    settings_.document_naming = {names_uppercase_->isChecked(), names_diacritics_->isChecked(), names_spaces_->isChecked()};
    settings_.stacked_tolerances = tolerance_layout_->currentData().toBool();
    settings_.tolerance_parentheses = tolerance_parentheses_->isChecked();
    settings_.edit_new_sketch_dimension =
        edit_new_sketch_dimension_->isChecked();
    settings_.vladimir = vladimir_->isChecked();
    settings_.cad_rain = cad_rain_->isChecked();
    settings_.cad_rain_minutes = cad_rain_minutes_->value();
    settings_.sketch_view_confirmation = sketch_view_confirmation_->isChecked();
    settings_.browser.home=browser_home_->text().trimmed();
    if(!settings_.browser.home.isEmpty()&&!browser::allowed_url(QUrl(settings_.browser.home))){
        show_browser();QMessageBox::warning(this,tr("Web browser"),tr("Enter a valid HTTP or HTTPS address."));return false;
    }
    settings_.browser.open_on_start=browser_start_->isChecked();
    settings_.browser.ask_download_path=browser_download_->isChecked();
    settings_.browser.block_third_party_cookies=browser_cookies_->isChecked();
    settings_.browser.save_passwords=browser_save_passwords_->isChecked();
    settings_.browser.autofill_passwords=browser_autofill_->isChecked();
    auto* identities=findChild<QTableWidget*>("storageIdentities");
    settings_.file_manager.identities.clear();
    for(int row=0;row<identities->rowCount()-1;++row){
        const auto id=identity_row(identities,row);
        if(id.name.isEmpty()){
            sections_->setCurrentWidget(identities->parentWidget());identities->setCurrentCell(row,1);
            identities->cellWidget(row,1)->setFocus();
            QMessageBox::warning(this,tr("Identities"),tr("Enter an identity name."));return false;
        }
        settings_.file_manager.identities.append(id);
    }
    settings_.file_manager.sources.clear();
    for(int row=0;row<file_manager_sources_->rowCount();++row){
        if(!file_manager_sources_->item(row,0))continue;
        FileManagerSource source;
        source.id=file_manager_sources_->item(row,0)->data(Qt::UserRole).toString();
        source.factory=file_manager_sources_->item(row,0)->data(Qt::UserRole+1).toBool();
        source.enabled=file_manager_sources_->item(row,0)->checkState()==Qt::Checked;
        const auto* name=file_manager_sources_->item(row,1);
        source.name=source.factory?name->data(Qt::UserRole).toString():name->text().trimmed();
        source.path=QDir::fromNativeSeparators(file_manager_sources_->item(row,2)->text().trimmed());
        source.read_only=file_manager_sources_->item(row,3)->checkState()==Qt::Checked;
        source.part_library=!source.factory&&file_manager_sources_->item(row,6)->checkState()==Qt::Checked;
        source.storage=file_manager_sources_->item(row,4)->checkState()==Qt::Checked;
        source.storage_identity=qobject_cast<QComboBox*>(file_manager_sources_->cellWidget(row,5))->currentData().toString();
        const auto& ids=settings_.file_manager.identities;
        if(std::ranges::find(ids,source.storage_identity,&StorageIdentity::id)==ids.end())source.storage_identity.clear();
        if(source.storage&&source.storage_identity.isEmpty()){
            show_file_manager();file_manager_sources_->selectRow(row);
            QMessageBox::warning(this,tr("Správce souborů"),tr("Select an identity for STORAGE."));return false;
        }
        if(source.name.isEmpty()||source.path.isEmpty()){
            show_file_manager();
            for(int group=row-1;group>=0;--group)
                if(auto* toggle=qobject_cast<QToolButton*>(file_manager_sources_->cellWidget(group,0))){toggle->setChecked(true);break;}
            file_manager_sources_->selectRow(row);
            QMessageBox::warning(this,tr("Správce souborů"),tr("Každý zdroj musí mít název a cestu."));return false;
        }
        settings_.file_manager.sources.push_back(std::move(source));
    }
    if(backup_page_&&!backup_page_->store(settings_.file_manager.backup_targets)){
        sections_->setCurrentWidget(backup_page_);
        return false;
    }
    settings_.file_manager.company_name=file_manager_company_name_->text().trimmed();
    settings_.file_manager.company_logo=configured_directory(file_manager_company_logo_->text());
    settings_.file_manager.company_website=file_manager_company_website_->text().trimmed();
    settings_.file_manager.default_view=file_manager_default_view_->currentData().toString();
    settings_.file_manager.thumbnail_size=file_manager_thumbnail_size_->value();
    settings_.file_manager.show_hidden=file_manager_show_hidden_->isChecked();
    settings_.file_manager.hidden_patterns.clear();for(const auto& pattern:file_manager_hidden_patterns_->toPlainText().split('\n'))if(!pattern.trimmed().isEmpty())settings_.file_manager.hidden_patterns<<pattern.trimmed();
    settings_.sheet_cut_tolerance=sheet_cut_tolerance_->value();
    settings_.sheet_flat_variant_suffix=sheet_flat_variant_suffix_->text().trimmed();
    settings_.bending_tables_enabled=bending_tables_enabled_->isChecked();
    settings_.bending_material_group=bending_material_group_->currentData().toString();
    if(settings_.bending_tables_enabled&&settings_.bending_material_group.isEmpty()) {
        show_submission_error(tr("Choose a bending material group"));return false;
    }
    settings_.drawing_view_style=drawing_view_style_->currentData().toString();
    settings_.drawing_view_orientation=drawing_view_orientation_->currentData().toString();
    settings_.drawing_dimension_decimal_places=drawing_dimension_precision_->currentData().toInt();
    settings_.drawing_tangent_edges=drawing_tangent_edges_->currentData().toString();
    settings_.drawing_view_properties_after_placement=drawing_properties_after_placement_->isChecked();
    settings_.drawing_pdf_directory=drawing_pdf_directory_->text().trimmed();
    settings_.drawing_dxf_directory=drawing_dxf_directory_->text().trimmed();
    settings_.dxf_template=findChild<QLineEdit*>("dxfTemplate")->text().trimmed();
    if(settings_.dxf_template.isEmpty())settings_.dxf_template="START_2D_mm.dxf";
    settings_.dxf_snap=findChild<QCheckBox*>("dxfSnapDefault")->isChecked();
    settings_.dxf_ortho=findChild<QCheckBox*>("dxfOrthoDefault")->isChecked();
    settings_.dxf_arrow=findChild<QComboBox*>("dxfArrow")->currentIndex();
    settings_.dxf_precision=findChild<QSpinBox*>("dxfPrecision")->value();
    settings_.dxf_arrow_size=findChild<QDoubleSpinBox*>("dxfArrowSize")->value();
    settings_.dxf_text_size=findChild<QDoubleSpinBox*>("dxfTextSize")->value();
    settings_.language = language_->currentText();
    settings_.browser.language = settings_.language;
    settings_.theme=theme_->currentData().toString();
    settings_.use_iso_application_font =
        application_font_->isChecked();
    for (auto it = unit_fields_.cbegin(); it != unit_fields_.cend(); ++it) {
        settings_.units[it.key()] = it.value()->currentText();
    }
    for (auto it = path_fields_.cbegin(); it != path_fields_.cend(); ++it) {
        settings_.configured_paths[it.key()] = it.value()->text().trimmed();
    }
    QString error;
    if(system_setup_) {
        settings_.part_template=part_template_->currentText().trimmed();settings_.assembly_template=assembly_template_->currentText().trimmed();
        settings_.skeleton_template=skeleton_template_->currentText().trimmed();
        const QDir config(QFileInfo(settings_.config_path).absolutePath());
        const QDir templates(config.absoluteFilePath(settings_.configured_paths.value("Templates")));
        try {
            const auto part=zima::document::PartDocument::load(std::filesystem::u8path(templates.absoluteFilePath(settings_.part_template).toStdString()));
            const auto assembly=zima::assembly::AssemblyDocument::load(std::filesystem::u8path(templates.absoluteFilePath(settings_.assembly_template).toStdString()));
            const auto skeleton=zima::document::PartDocument::load(std::filesystem::u8path(templates.absoluteFilePath(settings_.skeleton_template).toStdString()));
            for(auto it=settings_.units.cbegin();it!=settings_.units.cend();++it)
                if(part.document_units.at(it.key().toStdString())!=it.value().toStdString()||assembly.document_units.at(it.key().toStdString())!=it.value().toStdString()||skeleton.document_units.at(it.key().toStdString())!=it.value().toStdString()) {
                    sections_->setCurrentWidget(template_page_);QMessageBox::critical(this,tr("Uložení selhalo"),tr("Jednotky šablon neodpovídají zvoleným jednotkám."));return false;
                }
        } catch(const std::exception&) {
            sections_->setCurrentWidget(template_page_);QMessageBox::critical(this,tr("Uložení selhalo"),tr("Vyberte platné nativní šablony dílu, sestavy a Skeletonu."));return false;
        }
        const auto starter=templates.absoluteFilePath(settings_.drawing_template);
        if(settings_.drawing_template.isEmpty()||(!QFileInfo(starter).isFile()&&!shared_drawing_starter(starter))) {
            sections_->setCurrentWidget(template_page_);show_submission_error(tr("Startovací soubor neexistuje."));return false;
        }
        try {
            workspace::NativeTemplateSettings native;
            native.directory=std::filesystem::u8path(templates.absolutePath().toStdString());
            native.drawing_template=std::filesystem::u8path(settings_.drawing_template.toStdString());
            static_cast<void>(workspace::drawing_from_template(native));
        } catch(const std::exception& error) {
            sections_->setCurrentWidget(template_page_);
            show_submission_error(tr("Startovací soubor nelze použít: %1").arg(tr(error.what())));return false;
        }
        struct Snapshot {QString path;QByteArray bytes;bool existed;};std::vector<Snapshot> snapshots;
        for(const auto& path:{settings_.config_path,settings_.platform_config_path,setup_config(settings_)}) {
            if(path.isEmpty()||std::ranges::any_of(snapshots,[&](const auto& s){return s.path==path;}))continue;
            QFile file(path);const bool existed=file.exists();
            if(existed&&!file.open(QIODevice::ReadOnly)){QMessageBox::critical(this,tr("Uložení selhalo"),tr("Průběh nastavení nelze uložit."));return false;}
            snapshots.push_back({path,existed?file.readAll():QByteArray{},existed});
        }
        const QString working=config.absoluteFilePath(settings_.configured_paths.value("WorkingDirectory"));
        const bool created=!QDir(working).exists();
        if(!QDir().mkpath(working)){QMessageBox::critical(this,tr("Uložení selhalo"),tr("Pracovní adresář nelze vytvořit."));return false;}
        bool saved=settings_.save(&error);
        if(saved&&!save_setup_status(settings_,"completed")){saved=false;error=tr("Průběh nastavení nelze uložit.");}
        if(saved&&desktop::submit_settings(desktop_))return true;
        bool restored=true;
        for(const auto& snapshot:snapshots) {
            if(snapshot.existed){QSaveFile file(snapshot.path);restored=(file.open(QIODevice::WriteOnly)&&file.write(snapshot.bytes)==snapshot.bytes.size()&&file.commit())&&restored;}
            else if(QFileInfo::exists(snapshot.path))restored=QFile::remove(snapshot.path)&&restored;
        }
        if(created)QDir().rmdir(working);
        sections_->setCurrentWidget(desktop_);
        if(!restored||!error.isEmpty())QMessageBox::critical(this,tr("Uložení selhalo"),error.isEmpty()?tr("Průběh nastavení nelze uložit."):error);
        return false;
    }
    auto* update_service = UpdateService::get();
    const bool previous_automatic = update_service->automatic();
    const auto previous_ai = CadAi::preferences(ai_preferences_path_);
    if (updates_->save(&error)) {
        if (CadAi::savePreferences(ai_->values(), ai_preferences_path_, &error)) {
            if (settings_.save(&error)) {
                if (desktop::submit_settings(desktop_)) { ai_->activate(); return true; }
                sections_->setCurrentWidget(desktop_);
                return false;
            }
            QString restore_ai_error;
            if (!CadAi::savePreferences(previous_ai, ai_preferences_path_, &restore_ai_error)) error += '\n' + restore_ai_error;
        }
        QString restore_error;
        if (!update_service->saveAutomatic(previous_automatic, &restore_error)) error += '\n' + restore_error;
    }
    QMessageBox::critical(this, tr("Uložení selhalo"), error);
    return false;
}

}  // namespace zima::app
