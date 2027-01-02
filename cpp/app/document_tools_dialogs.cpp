#include <zima/ui/decimal_spin_box.hpp>
#include "k_factor_calibration.hpp"
#include "bending_tools_editor.hpp"
#include "document_tools_dialogs.hpp"
#include "column_filter_header.hpp"
#include "material_axes.hpp"
#include <QTabWidget>
#include <QGridLayout>
#include "relation_text_editor.hpp"
#include "routing_port_panel.hpp"
#include "numeric_expression_edit.hpp"
#include <zima/document/relation_program.hpp>
#include <zima/document/exact_unit_conversion.hpp>
#include <QFile>
#include <QSaveFile>
#include <QStringDecoder>
#include "file_dialog.hpp"
#include "table_entry.hpp"
#include "resource_icon.hpp"
#include "path_name_dialog.hpp"
#include <QFileSystemModel>
#include <QSortFilterProxyModel>
#include <QTreeView>
#include <QListWidget>
#include <QSplitter>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QApplication>
#include <QItemSelectionModel>

#include <zima/document/relations.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <zima/document/material_library.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QMenu>
#include <QToolButton>
#include <QTimer>

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <nlohmann/json.hpp>

#include <set>
#include <algorithm>
#include <utility>

namespace zima::app {
namespace {



class NoWheelComboBox final : public QComboBox {
public:
    using QComboBox::QComboBox;
protected:
    void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};

QString value_or(const std::map<std::string, std::string>& values,
                 const char* key, const char* fallback) {
    const auto found = values.find(key);
    return QString::fromStdString(found == values.end() ? fallback : found->second);
}

// Keep the original native string for untouched cells: displaying inches must
// not round a stored millimetre value through a second floating-point conversion.
constexpr int family_native_role=Qt::UserRole;
constexpr int family_display_role=Qt::UserRole+1;
QString family_display_value(const QString& native,const zima::workspace::FamilyReference& reference) {
    bool valid{};const double value=native.toDouble(&valid);
    if(!valid||!std::isfinite(value)||reference.binding.kind!="dimension")return native;
    const auto source_unit=reference.unit=="deg"||reference.unit=="rad"?"deg":"mm";
    if(const auto exact=document::exact_decimal_unit_conversion(native.toStdString(),source_unit,reference.unit))
        return QString::fromStdString(*exact);
    // Ordinary Family input can be approximate in the selected display unit;
    // unchanged cells retain their exact native strings independently.
    auto result=QString::number(value/reference.native_scale,'g',17);
    if(value==0&&std::signbit(value)&&!result.startsWith('-'))result.prepend('-');
    return result;
}
ui::InputQuantity family_quantity(const zima::workspace::FamilyReference& reference) {
    if(reference.unit=="deg"||reference.unit=="rad")return ui::InputQuantity::Angle;
    return reference.unit.empty()?ui::InputQuantity::Scalar:ui::InputQuantity::Length;
}

}  // namespace

UserParametersDialog::UserParametersDialog(
    UserParameterData data, QString language,
    std::function<void(UserParameterData)> accepted,
    const ApplicationSettings& settings, QWidget* parent, bool part)
    : PropertiesSubWindow(settings.text("dialog.parameters.title", "Parametry"), parent),
      data_(std::move(data)), language_(std::move(language)),
      accepted_(std::move(accepted)) {
    setObjectName("documentParametersDialog");
    setProperty("expandBottomTable", true);
    setMinimumSize(600, 420);
    set_initial_size(QSize(690, 560));
    auto* language_form = new QFormLayout;
    if(part){
        part_type_=new NoWheelComboBox(this);
        part_type_->setObjectName("partType");
        part_type_->addItem(tr("Unspecified"),QString{});
        part_type_->addItem(tr("Bolt or screw"),QStringLiteral("bolt"));
        part_type_->addItem(tr("Threaded stud"),QStringLiteral("stud"));
        part_type_->addItem(tr("Nut"),QStringLiteral("nut"));
        part_type_->addItem(tr("Washer"),QStringLiteral("washer"));
        part_type_->addItem(tr("Clevis pin"),QStringLiteral("clevis_pin"));
        part_type_->addItem(tr("Dowel pin"),QStringLiteral("dowel"));
        part_type_->addItem(tr("Split pin"),QStringLiteral("cotter_pin"));
        part_type_->addItem(tr("Linch pin"),QStringLiteral("linch_pin"));
        part_type_->addItem(tr("Retaining clip"),QStringLiteral("clip"));
        part_type_->addItem(tr("Retaining ring"),QStringLiteral("retaining_ring"));
        part_type_->addItem(tr("Locking plate"),QStringLiteral("locking_plate"));
        part_type_->addItem(tr("Shaft key"),QStringLiteral("key"));
        part_type_->addItem(tr("Bearing"),QStringLiteral("bearing"));
        part_type_->addItem(tr("Seal"),QStringLiteral("seal"));
        part_type_->addItem(tr("O-ring"),QStringLiteral("o_ring"));
        part_type_->addItem(tr("Flat gasket"),QStringLiteral("gasket"));
        part_type_->addItem(tr("Shaft"),QStringLiteral("shaft"));
        part_type_->addItem(tr("Gear wheel"),QStringLiteral("gear"));
        part_type_->addItem(tr("Cover plate"),QStringLiteral("cover"));
        part_type_->addItem(tr("Housing"),QStringLiteral("housing"));
        part_type_->addItem(tr("Spacer"),QStringLiteral("spacer"));
        part_type_->addItem(tr("Vessel head"),QStringLiteral("vessel_head"));
        part_type_->addItem(tr("Flange"),QStringLiteral("flange"));
        part_type_->addItem(tr("Pipe elbow"),QStringLiteral("elbow"));
        part_type_->addItem(tr("Tube"),QStringLiteral("tube"));
        part_type_->addItem(tr("Structural section"),QStringLiteral("profile"));
        part_type_->addItem(tr("Sheet stock"),QStringLiteral("sheet"));
        part_type_->addItem(tr("Bar stock"),QStringLiteral("bar"));
        part_type_->addItem(tr("Rail"),QStringLiteral("rail"));
        if(auto it=data_.flat.find("part.type");it!=data_.flat.end()){
            const auto code=QString::fromStdString(it->second);
            if(part_type_->findData(code)<0)part_type_->addItem(code,code);
            part_type_->setCurrentIndex(part_type_->findData(code));
            std::erase(data_.order,"part.type");data_.flat.erase(it);
            data_.values.erase("part.type");data_.labels.erase("part.type");
        }
        language_form->addRow(tr("Component type"),part_type_);
    }
    language_combo_ = new NoWheelComboBox(this);
    language_combo_->setObjectName("parameterLanguage");
    language_combo_->setEditable(true);
    std::set<QString> languages{"cs", "de", "en", "fr", "ru", "pl", "it","es","pt","zh","ja","ar","fa","he","tr","hi", language_};
    for (const auto& [key, localized] : data_.labels)
        for (const auto& [item_language, value] : localized)
            if (!item_language.empty()) languages.insert(QString::fromStdString(item_language));
    for (const auto& [key, localized] : data_.values)
        for (const auto& [item_language, value] : localized)
            if (!item_language.empty()) languages.insert(QString::fromStdString(item_language));
    for (const auto& item : languages) language_combo_->addItem(item);
    language_combo_->setCurrentText(language_);
    language_form->addRow(settings.text("label.language", "Jazyk"), language_combo_);
    content_layout()->addLayout(language_form);
    table_ = new QTableWidget(0, 6, this);
    table_->setObjectName("documentParametersTable");
    table_->setHorizontalHeaderLabels({QString{},settings.text("column.key", "Klíč"),
        settings.text("column.shared", "Sdílená"),
        settings.text("column.label", "Popisek"),
        settings.text("column.value", "Hodnota"),QString{}});
    table_->horizontalHeader()->setSectionResizeMode(5,QHeaderView::Fixed);
    table_->setColumnWidth(5,34);
    table_->horizontalHeader()->moveSection(5,0);
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    table_->setColumnWidth(3, 160);
    table_->setItemDelegate(new EnterDownDelegate(table_));
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    content_layout()->addWidget(table_, 1);
    auto* ordering_buttons=new QHBoxLayout;
    move_up_=new QPushButton(zima::ui::reference_arrow_icon(Qt::UpArrow),tr("Nahoru"),this);
    move_down_=new QPushButton(zima::ui::reference_arrow_icon(Qt::DownArrow),tr("Dolů"),this);
    move_up_->setObjectName("parameterMoveUp");move_down_->setObjectName("parameterMoveDown");
    for(auto* button:{move_up_,move_down_}) {
        button->setIconSize({20,20});button->setAutoDefault(false);
        ordering_buttons->addWidget(button);
    }
    ordering_buttons->addStretch();content_layout()->addLayout(ordering_buttons);
    connect(move_up_,&QPushButton::clicked,this,[this]{move_row(-1);});
    connect(move_down_,&QPushButton::clicked,this,[this]{move_row(1);});
    connect(table_,&QTableWidget::itemChanged,this,[this]{update_order_controls();});
    connect(table_->model(),&QAbstractItemModel::rowsRemoved,this,[this]{update_order_controls();});
    const auto change_language = [this] {
            const QString next_language = language_combo_->currentText();
            if (next_language.trimmed().isEmpty() || next_language == language_) return;
            if (!read_table()) return;
            language_ = next_language.trimmed();
            populate();
        };
    connect(language_combo_, &QComboBox::activated, this,
        [change_language](int) { change_language(); });
    if (language_combo_->lineEdit() != nullptr)
        connect(language_combo_->lineEdit(), &QLineEdit::editingFinished,
            this, change_language);
    populate();
    new TableEntryRows(table_,[this]{add_row();});
}

void UserParametersDialog::populate() {
    const auto selected_key=ordering_index_.data().toString().trimmed();
    const QSignalBlocker block(table_);
    table_->setRowCount(0);
    for (const auto& key : data_.order) {
        const int row = table_->rowCount(); table_->insertRow(row);
        table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(key)));
        auto* check = new QCheckBox(table_);
        check->setChecked(data_.values[key].contains(""));
        auto* cell = new QWidget(table_); auto* layout = new QHBoxLayout(cell);
        layout->setContentsMargins(0, 0, 0, 0); layout->setAlignment(Qt::AlignCenter);
        layout->addWidget(check); table_->setCellWidget(row, 2, cell);
        const auto label = data_.labels[key].find(language_.toStdString());
        table_->setItem(row, 3, new QTableWidgetItem(label == data_.labels[key].end()
            ? QString{} : QString::fromStdString(label->second)));
        const auto& values = data_.values[key];
        const auto shared = values.find("");
        const auto localized = values.find(language_.toStdString());
        table_->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(
            shared != values.end() ? shared->second :
            localized != values.end() ? localized->second : std::string{})));
        add_order_control(row);
        if(!selected_key.isEmpty()&&selected_key==QString::fromStdString(key))
            ordering_index_=table_->model()->index(row,1);
    }
    update_order_controls();
}

void UserParametersDialog::add_order_control(int row) {
    auto* check=new QCheckBox(table_);
    check->setObjectName("parameterOrder");
    check->setToolTip(tr("Vybrat parametr pro přesun nahoru nebo dolů"));
    check->setEnabled(table_->item(row,1)&&!table_->item(row,1)->text().trimmed().isEmpty());
    const QPersistentModelIndex index(table_->model()->index(row,1));
    connect(check,&QCheckBox::toggled,this,[this,index](bool checked) {
        if(checked)ordering_index_=index;
        else if(ordering_index_==index)ordering_index_=QPersistentModelIndex{};
        update_order_controls();
    });
    table_->setCellWidget(row,5,zima::ui::centered_cell_widget(check));
}

void UserParametersDialog::update_order_controls() {
    const bool selected=ordering_index_.isValid()&&!ordering_index_.data().toString().trimmed().isEmpty();
    if(!selected)ordering_index_=QPersistentModelIndex{};
    bool before=false,after=false;
    for(int row=0;row<table_->rowCount();++row) {
        const bool populated=table_->item(row,1)&&!table_->item(row,1)->text().trimmed().isEmpty();
        if(auto* cell=table_->cellWidget(row,5))if(auto* check=cell->findChild<QCheckBox*>()) {
            const QSignalBlocker block(check);check->setEnabled(populated);
            check->setChecked(selected&&ordering_index_.row()==row);
        }
        if(populated&&selected) {
            before|=row<ordering_index_.row();after|=row>ordering_index_.row();
        }
    }
    move_up_->setEnabled(before);move_down_->setEnabled(after);
}

void UserParametersDialog::move_row(int direction) {
    if(!ordering_index_.isValid()||!read_table())return;
    const auto key=ordering_index_.data().toString().trimmed().toStdString();
    const auto selected=std::ranges::find(data_.order,key);
    if(selected==data_.order.end())return;
    const auto index=std::distance(data_.order.begin(),selected);
    const auto target=index+direction;
    if(target<0||target>=static_cast<std::ptrdiff_t>(data_.order.size()))return;
    std::swap(data_.order[index],data_.order[target]);
    populate();
    table_->scrollTo(ordering_index_);
}

bool UserParametersDialog::read_table() {
    table_->clearFocus();
    std::vector<std::string> order;
    std::set<std::string> seen;
    for (int row = 0; row < table_->rowCount(); ++row) {
        if (!table_row_has_text(table_,row)) continue;
        const QString key_text = table_->item(row, 1) == nullptr ? QString{} :
            table_->item(row, 1)->text().trimmed();
        const std::string key = key_text.toStdString();
        if (key.empty() || !seen.insert(key).second) {
            QMessageBox::information(this, windowTitle(),
                key.empty() ? tr("Klíč parametru je povinný.") :
                tr("Klíč parametru musí být jedinečný."));
            return false;
        }
        order.push_back(key);
        const QString label = table_->item(row, 3) == nullptr ? QString{} :
            table_->item(row, 3)->text();
        const QString value = table_->item(row, 4) == nullptr ? QString{} :
            table_->item(row, 4)->text();
        if (label.isEmpty()) data_.labels[key].erase(language_.toStdString());
        else data_.labels[key][language_.toStdString()] = label.toStdString();
        auto* check = table_->cellWidget(row, 2) == nullptr ? nullptr :
            table_->cellWidget(row, 2)->findChild<QCheckBox*>();
        if (check != nullptr && check->isChecked()) {
            data_.values[key][""] = value.toStdString();
            data_.values[key].erase(language_.toStdString());
        } else {
            data_.values[key][language_.toStdString()] = value.toStdString();
            data_.values[key].erase("");
        }
    }
    data_.order = std::move(order);
    for (auto it = data_.labels.begin(); it != data_.labels.end();) {
        if (!seen.contains(it->first)) it = data_.labels.erase(it); else ++it;
    }
    for (auto it = data_.values.begin(); it != data_.values.end();) {
        if (!seen.contains(it->first)) it = data_.values.erase(it); else ++it;
    }
    return true;
}

void UserParametersDialog::add_row() {
    const int row=table_->rowCount();table_->insertRow(row);
    for(int column:{1,3,4}) table_->setItem(row,column,new QTableWidgetItem);
    auto* check=new QCheckBox(table_);check->setChecked(true);
    table_->setCellWidget(row,2,zima::ui::centered_cell_widget(check));
    add_order_control(row);
}

bool UserParametersDialog::submit() {
    if (!read_table()) return false;
    try {
        auto updated=data_;
        if(part_type_){
            if(updated.values.contains("part.type"))throw std::invalid_argument("Klíč parametru musí být jedinečný.");
            const auto code=part_type_->currentData().toString().toStdString();
            if(!code.empty()){
                updated.order.push_back("part.type");
                updated.values["part.type"][""]=code;
            }
        }
        zima::document::normalize_user_parameters(updated);
        accepted_(std::move(updated));
    } catch(const std::exception& error) {
        throw std::runtime_error(tr(error.what()).toStdString());
    }
    return true;
}

FileSettingsDialog::FileSettingsDialog(
    DocumentToolData data, ToolDataAccepted accepted,
    const ApplicationSettings& settings, QWidget* parent)
    : PropertiesSubWindow(settings.text("dialog.file_settings.title", "Nastavení souboru"), parent),
      data_(std::move(data)), accepted_(std::move(accepted)) {
    setObjectName("fileSettingsDialog");
    auto* form = new QFormLayout;
    for (const auto& [key, values] : zima::document::file_unit_choices()) {
        auto* combo = new NoWheelComboBox(this);
        combo->setObjectName(QStringLiteral("fileUnit") + QString::fromStdString(key));
        for(const auto& value:values)combo->addItem(QString::fromStdString(value));
        combo->setCurrentText(value_or(data_.units, key.c_str(), values.front().c_str()));
        units_[key] = combo;
        form->addRow(settings.text(QStringLiteral("document.unit.") +
            QString::fromStdString(key).toLower(), QString::fromStdString(key)), combo);
    }
    auto* annotation_note=new QLabel(tr("Manufacturing limits remain unchanged. ≈ marks an approximate secondary value when exact conversion is not possible."),this);
    annotation_note->setObjectName("fileAnnotationUnitsNote");annotation_note->setWordWrap(true);form->addRow(annotation_note);
    const auto precision = [&](const char* key, const char* fallback) {
        auto* spin = new ui::DecimalDoubleSpinBox(this);
        spin->setObjectName(QStringLiteral("filePrecision")+QString::fromLatin1(key));
        spin->setDecimals(9); spin->setRange(0.0, 1000000.0);
        spin->setValue(value_or(data_.precision, key, fallback).toDouble());
        return spin;
    };
    linear_ = precision("linear_tolerance", "0.001");
    angular_ = precision("angular_tolerance", "0.001");
    mesh_ = precision("mesh_deflection", "0.1");
    mesh_->setMinimum(0.000000001);
    decimals_ = new QSpinBox(this); decimals_->setObjectName("filePrecisiondecimal_places");decimals_->setRange(0, 12);
    decimals_->setValue(value_or(data_.precision, "decimal_places", "3").toInt());
    form->addRow(settings.text("document.precision.linear_tolerance", "Lineární tolerance"), linear_);
    form->addRow(settings.text("document.precision.angular_tolerance", "Úhlová tolerance"), angular_);
    form->addRow(settings.text("document.precision.mesh_deflection", "Odchylka triangulace"), mesh_);
    form->addRow(settings.text("document.precision.decimal_places", "Počet desetinných míst"), decimals_);
    if(data_.sheet_metal) {
        pages_=new QTabWidget(this);pages_->setObjectName("fileSettingsPages");
        auto* general=new QWidget(pages_);general->setLayout(form);pages_->addTab(general,tr("Obecné"));
        auto* sheet=new QWidget(pages_);sheet->setObjectName("sheetMetalSettingsPage");
        auto* sheet_form=new QFormLayout(sheet);
        thickness_=new ui::DecimalDoubleSpinBox(sheet);thickness_->setObjectName("sheetMetalThickness");
        thickness_->setDecimals(6);thickness_->setRange(.000001,1000000);thickness_->setSuffix(" mm");
        thickness_->setValue(data_.sheet_metal->thickness_mm.value_or(1));
        sheet_form->addRow(tr("Výchozí tloušťka materiálu"),thickness_);
        auto* exact_factor=new zima::ui::UnitDoubleSpinBox(zima::ui::InputQuantity::Scalar,sheet);exact_factor->set_display_decimals(6);k_factor_=exact_factor;k_factor_->setObjectName("sheetMetalKFactor");
        k_factor_->setRange(0,1);k_factor_->setSingleStep(.01);k_factor_->setValue(data_.sheet_metal->k_factor);
        sheet_form->addRow(tr("Výchozí K faktor"),k_factor_);
        auto* test_angle=new zima::ui::UnitDoubleSpinBox(zima::ui::InputQuantity::Angle,sheet);
        test_angle->setObjectName("kFactorTestBendAngle");test_angle->setRange(.001,180);test_angle->setValue(90);test_angle->set_display_decimals(3);
        auto* calibration=new KFactorCalibration(k_factor_,[this]{return thickness_->value();},[test_angle]{return test_angle->value();},sheet);
        sheet_form->addRow(tr("Correction"),calibration);
        sheet_form->addRow(tr("Test bend angle"),test_angle);
        document::BendingCatalogue catalogue;
        try {catalogue=read_bending_catalogue(settings.resolved_paths.value("Bending"));}
        catch(const std::exception&){show_submission_error(tr("Cannot read the bending catalogue."));}
        auto* tools=new BendingToolPicker(std::move(catalogue),settings.language,
            data_.sheet_metal->tooling,[this](auto tool){
                data_.sheet_metal->tooling=tool;
                if(tool)k_factor_->setValue(tool->k_factor);
            },sheet);
        const auto refresh_tools=[this,tools,test_angle] {
            tools->set_context(thickness_->value(),tools->selection()?tools->selection()->inside_radius_mm:0,
                k_factor_->value(),test_angle->value(),false);
        };
        connect(thickness_,&QDoubleSpinBox::valueChanged,tools,refresh_tools);
        connect(k_factor_,&QDoubleSpinBox::valueChanged,tools,refresh_tools);
        connect(test_angle,&QDoubleSpinBox::valueChanged,tools,refresh_tools);
        refresh_tools();sheet_form->addRow(tools);
        const auto refresh_calibration_units=[this,sheet,test_angle,calibration] {
            QVariantMap values;for(const auto& [key,combo]:units_)values.insert(QString::fromStdString(key),combo->currentText());
            sheet->setProperty("zimaDocumentUnits",values);calibration->refresh_units();test_angle->set_quantity(zima::ui::InputQuantity::Angle);
        };
        refresh_calibration_units();
        for(const auto* key:{"Length","Angle"})if(const auto found=units_.find(key);found!=units_.end())
            connect(found->second,&QComboBox::currentTextChanged,this,refresh_calibration_units);
        sheet_cut_tolerance_=new ui::DecimalDoubleSpinBox(sheet);sheet_cut_tolerance_->setObjectName("sheetCutTolerance");
        sheet_cut_tolerance_->setDecimals(6);sheet_cut_tolerance_->setRange(.000001,1.);
        sheet_cut_tolerance_->setSingleStep(.01);sheet_cut_tolerance_->setSuffix(" mm");
        sheet_cut_tolerance_->setValue(value_or(data_.precision,"sheet_cut_tolerance","0.05").toDouble());
        sheet_form->addRow(tr("Tolerance řezu plechem"),sheet_cut_tolerance_);
        auto* note=new QLabel(tr("Výchozí hodnoty jsou uložené v tomto dílu."),sheet);note->setWordWrap(true);sheet_form->addRow(note);
        pages_->addTab(sheet,tr("Plechy"));content_layout()->addWidget(pages_);
        if(data_.manufacturing){
            auto* page=new QWidget(pages_);auto* form=new QFormLayout(page);
            auto* grade=new NoWheelComboBox(page);grade->setObjectName("manufacturingClass");
            grade->addItem(tr("Not specified"),QString{});
            for(const auto* item:{"f","m","c","v"})grade->addItem(QStringLiteral("ISO 2768-1:1989 · ")+item,item);
            grade->addItem(tr("Custom table"),"*");
            const auto& rule=*data_.manufacturing;
            grade->setCurrentIndex(rule.ranges.empty()?std::max(0,grade->findData(QString::fromStdString(rule.grade))):5);
            form->addRow(tr("Manufacturing tolerances"),grade);
            auto* note=new QLabel(tr("Individual tolerances take priority. Missing tolerances remain undefined."),page);
            note->setWordWrap(true);form->addRow(note);
            auto* name=new QLineEdit(QString::fromStdString(rule.ranges.empty()?std::string{}:rule.grade),page);
            name->setObjectName("manufacturingName");form->addRow(tr("Name"),name);
            auto* ranges=new QTableWidget(0,4,page);ranges->setObjectName("manufacturingRanges");
            ranges->setHorizontalHeaderLabels({tr("Type"),tr("From (mm)"),tr("To (mm)"),QString::fromUtf8("± (mm, °)")});
            ranges->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);form->addRow(ranges);
            const auto append=[ranges](const document::ManufacturingTolerance::Range& r){
                int row=ranges->rowCount();ranges->insertRow(row);
                auto* type=new NoWheelComboBox(ranges);type->addItem(tr("Linear"),"linear");
                type->addItem(tr("Broken edge"),"edge");type->addItem(tr("Angle"),"angle");
                type->setCurrentIndex(std::max(0,type->findData(QString::fromStdString(r.kind))));
                ranges->setCellWidget(row,0,type);
                int column=1;for(double n:{r.from,r.through,r.deviation})
                    ranges->setItem(row,column++,new QTableWidgetItem(QLocale().toString(n,'g',15)));
            };
            for(const auto& r:rule.ranges)append(r);
            auto* add=new QPushButton(tr("Add range"),page);auto* erase=new QPushButton(tr("Remove range"),page);
            form->addRow(add,erase);
            connect(add,&QPushButton::clicked,page,[append]{append({"linear",0.,100.,.1});});
            connect(erase,&QPushButton::clicked,page,[ranges]{if(ranges->currentRow()>=0)ranges->removeRow(ranges->currentRow());});
            const auto visible=[=]{const bool custom=grade->currentIndex()==5;
                form->setRowVisible(name,custom);form->setRowVisible(ranges,custom);form->setRowVisible(add,custom);};
            connect(grade,&QComboBox::currentIndexChanged,page,visible);visible();
            pages_->addTab(page,tr("Manufacturing tolerances"));
        }
    } else content_layout()->addLayout(form);
}

void FileSettingsDialog::show_tolerance_page(){if(pages_&&pages_->count()>2)pages_->setCurrentIndex(2);}
void FileSettingsDialog::show_sheet_metal_page() {if(pages_)pages_->setCurrentIndex(1);}

bool FileSettingsDialog::submit() {
    for (const auto& [key, combo] : units_) data_.units[key] = combo->currentText().trimmed().toStdString();
    data_.precision["linear_tolerance"] = QString::number(linear_->value(), 'g', 15).toStdString();
    data_.precision["angular_tolerance"] = QString::number(angular_->value(), 'g', 15).toStdString();
    data_.precision["mesh_deflection"] = QString::number(mesh_->value(), 'g', 15).toStdString();
    data_.precision["decimal_places"] = QString::number(decimals_->value()).toStdString();
    try {
        if(data_.sheet_metal) {
            data_.sheet_metal->thickness_mm=thickness_->value();
            data_.sheet_metal->k_factor=k_factor_->value();
            data_.precision["sheet_cut_tolerance"]=QString::number(sheet_cut_tolerance_->value(),'g',15).toStdString();
        }
        if(auto* grade=findChild<QComboBox*>("manufacturingClass")){
            auto& rule=*data_.manufacturing;rule={};rule.grade=grade->currentData().toString().toStdString();
            if(rule.grade=="*"){
                rule.grade=findChild<QLineEdit*>("manufacturingName")->text().trimmed().toStdString();
                auto* rows=findChild<QTableWidget*>("manufacturingRanges");
                if(rule.grade.empty()||rows->rowCount()==0)throw std::invalid_argument("Invalid tolerance analysis.");
                for(int i=0;i<rows->rowCount();++i){
                    const auto value=[&](int j){bool ok=false;const double n=rows->item(i,j)?QLocale().toDouble(rows->item(i,j)->text(),&ok):0.;
                        if(!ok)throw std::invalid_argument("Invalid tolerance analysis.");return n;};
                    rule.ranges.push_back({static_cast<QComboBox*>(rows->cellWidget(i,0))->currentData().toString().toStdString(),value(1),value(2),value(3)});
                }
            }
        }
        zima::document::validate_file_settings({data_.units,data_.precision,data_.sheet_metal});
        accepted_(data_);
    } catch(const zima::document::RelationError& error) {
        throw std::runtime_error(tr("Line %1: %2 %3").arg(error.line).arg(tr(error.message.c_str()),QString::fromStdString(error.detail)).toStdString());
    } catch(const std::exception& error) {
        throw std::runtime_error(tr(error.what()).toStdString());
    }
    return true;
}

RelationsDialog::RelationsDialog(
    std::map<std::string, std::string> parameters,
    std::string relations,
    std::function<void(std::string)> accepted,
    const ApplicationSettings& settings, QWidget* parent)
    : PropertiesSubWindow(settings.text("dialog.relations.title", "Relace"), parent),
      accepted_(std::move(accepted)) {
    setObjectName("relationsDialog"); resize(900, 680);
    setProperty("expandBottomTable", true);
    auto* explanation = new QLabel(tr("One assignment per line. Text uses quotes; & joins text. OK saves the source; Regenerate calculates it."), this);
    explanation->setWordWrap(true); content_layout()->addWidget(explanation);
    auto* actions=new QHBoxLayout;
    auto* import_button=new QPushButton(tr("Import text…"),this);import_button->setObjectName("relationsImport");
    auto* export_button=new QPushButton(tr("Export text…"),this);export_button->setObjectName("relationsExport");
    auto* insert_button=new QPushButton(tr("Insert text…"),this);insert_button->setObjectName("relationsInsertText");
    actions->addWidget(import_button);actions->addWidget(export_button);actions->addWidget(insert_button);actions->addStretch();content_layout()->addLayout(actions);
    auto* components=new QPushButton(tr("Component inputs"),this);
    components->setObjectName("relationComponents");
    components->setMenu(new QMenu(components));
    components->hide();
    actions->insertWidget(0,components);
    auto* port=new QPushButton(resource_icon("centre-hole"),tr("Routing port"),this);
    port->setObjectName("relationRoutingPort");actions->insertWidget(1,port);
    // Keep the command strip compact even for long translated labels.
    const auto compact=[](QPushButton* button,const char* icon) {
        button->setIcon(resource_icon(icon));button->setToolTip(button->text());
        button->setAccessibleName(button->text());button->setText({});
    };
    compact(import_button,"import");compact(export_button,"export");compact(insert_button,"sketch-text");
    components->setIcon(resource_icon("insert-component"));
    editor_=new RelationTextEditor(this);editor_->setPlainText(QString::fromStdString(relations));
    ports_=new RoutingPortPanel(editor_,port,this);
    content_layout()->addWidget(ports_);content_layout()->addWidget(editor_,3);
    unavailable_dimensions_=new QLabel(this);unavailable_dimensions_->setObjectName("relationsUnavailableDimensions");
    unavailable_dimensions_->setWordWrap(true);unavailable_dimensions_->hide();content_layout()->addWidget(unavailable_dimensions_);
    diagnostics_timer_=new QTimer(this);diagnostics_timer_->setSingleShot(true);diagnostics_timer_->setInterval(150);
    connect(editor_,&QPlainTextEdit::textChanged,diagnostics_timer_,qOverload<>(&QTimer::start));
    connect(diagnostics_timer_,&QTimer::timeout,this,[this]{refresh_dimension_diagnostics();});
    pick_dimension_=new QPushButton(zima::ui::reference_arrow_icon(Qt::RightArrow),tr("Insert dimension from View"),this);
    pick_dimension_->setObjectName("relationsPickDimension");pick_dimension_->setCheckable(true);actions->insertWidget(0,pick_dimension_);
    compact(pick_dimension_,"drawing-dimension");
    measurements_=new QPushButton(tr("Part measurements"),this);compact(measurements_,"measure");
    ports_->changed=[this,import_button,export_button,insert_button,components] {
        const bool editing=!ports_->isHidden();
        if(editing)pick_dimension_->setChecked(false);
        for(auto* button:{import_button,export_button,insert_button,components,pick_dimension_,measurements_})
            button->setEnabled(!editing);
        if(entry_changed)entry_changed();
    };
    ports_->report=[this](const QString& text){picked_dimension_->setText(text);};
    measurements_->setObjectName("relationsMeasurements");measurements_->hide();
    auto* lengths=new QMenu(measurements_);
    const auto add_length=[&](const QString& label,const QString& id){
        auto* action=lengths->addAction(label+QStringLiteral("  ·  ")+id);
        action->setData(id);
        connect(action,&QAction::triggered,this,[this,id]{
            end_entry();editor_->insertPlainText(id);editor_->setFocus();
        });
    };
    add_length(tr("Stock length including mitres"),"model.stock_length");
    for(const auto& axis:{"x","y","z"})
        add_length(tr("Bounding box along %1").arg(QString::fromLatin1(axis).toUpper()),QStringLiteral("model.box_")+axis);
    measurements_->setMenu(lengths);actions->insertWidget(1,measurements_);
    picked_dimension_=new QLabel(this);picked_dimension_->setObjectName("relationsPickedDimension");content_layout()->addWidget(picked_dimension_);
    connect(pick_dimension_,&QPushButton::toggled,this,[this](bool enabled){if(enabled)insertion_cursor_=editor_->textCursor();if(entry_changed)entry_changed();});
    connect(import_button,&QPushButton::clicked,this,[this]{
        const auto path=open_file(this,tr("Import relations"),{},tr("UTF-8 text (*.txt)"));if(path.isEmpty())return;
        QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>1024*1024){QMessageBox::warning(this,windowTitle(),tr("Cannot read the relation text file (maximum 1 MiB)."));return;}
        QStringDecoder decoder(QStringDecoder::Utf8);const QString source=decoder(file.readAll());
        if(decoder.hasError()){QMessageBox::warning(this,windowTitle(),tr("The file is not valid UTF-8 text."));return;}
        editor_->selectAll();editor_->insertPlainText(source);
    });
    connect(export_button,&QPushButton::clicked,this,[this]{
        const auto path=save_file(this,tr("Export relations"),{},tr("UTF-8 text (*.txt)"),"txt");if(path.isEmpty())return;
        QSaveFile file(path);const auto bytes=editor_->toPlainText().toUtf8();
        if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())QMessageBox::warning(this,windowTitle(),tr("Cannot save the relation text file."));
    });
    connect(insert_button,&QPushButton::clicked,this,[this]{
        class TextDialog final:public zima::ui::PropertiesSubWindow {
            QPlainTextEdit* text_;std::function<void(QString)> accepted_;
            bool submit() override {accepted_(text_->toPlainText());return true;}
        public:
            TextDialog(QWidget* parent,std::function<void(QString)> accepted):PropertiesSubWindow(QObject::tr("Insert text"),parent),accepted_(std::move(accepted)){
                setObjectName("relationInsertTextDialog");resize(480,260);text_=new QPlainTextEdit(this);text_->setObjectName("relationLiteralText");content_layout()->addWidget(text_,1);
            }
        };
        const QPointer<RelationsDialog> owner(this);
        auto* dialog=new TextDialog(parentWidget(),[owner](const QString& text){if(owner)owner->editor_->insertPlainText(QString::fromStdString(zima::document::quote_relation_text(text.toStdString())));});
        connect(this,&QObject::destroyed,dialog,&QWidget::close);
        dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->show();
    });
}

void RelationsDialog::set_relation_inputs(zima::document::RelationInputs values) {
    measurements_->setVisible(values.contains("model.stock_length"));
    relation_inputs_=std::move(values);has_relation_inputs_=true;refresh_dimension_diagnostics();
}
void RelationsDialog::refresh_dimension_diagnostics() {
    if(!has_relation_inputs_)return;
    std::vector<zima::document::RelationError> issues;
    try {static_cast<void>(zima::document::RelationProgram(editor_->toPlainText().toStdString()).without_missing_dimensions(relation_inputs_,&issues));}
    catch(const zima::document::RelationError& error){
        unavailable_dimensions_->hide();editor_->mark_lines({});
        if(guidance_changed)guidance_changed(tr("Line %1: %2 %3").arg(error.line).arg(tr(error.message.c_str()),QString::fromStdString(error.detail)));
        return;
    }
    std::vector<int> lines;for(const auto& issue:issues)lines.push_back(issue.line);editor_->mark_lines(lines);
    unavailable_dimensions_->setVisible(!issues.empty());
    if(!issues.empty()) {
        const auto& issue=issues.front();unavailable_dimensions_->setText(tr("Line %1: %2 %3").arg(issue.line).arg(tr(issue.message.c_str()),QString::fromStdString(issue.detail)));
    }
    if(guidance_changed)guidance_changed(issues.empty()
        ? tr("Edit Relations or select a dimension to insert its identifier.")
        : unavailable_dimensions_->text()+QStringLiteral("\n")+
          tr("Check the dimension reference in Relations; affected expressions are skipped until it is restored."));
}
void RelationsDialog::set_dimension_catalog(
    std::vector<zima::document::DimensionParameter> parameters,
    const zima::document::DimensionIdentifiers& identifiers,
    const std::map<std::string,std::string>& values) {
    std::sort(parameters.begin(), parameters.end(), [&](const auto& a, const auto& b) {
        const auto first = identifiers.identifier(a.owner_id, a.semantic_key);
        const auto second = identifiers.identifier(b.owner_id, b.semantic_key);
        return first.size() != second.size() ? first.size() < second.size() : first < second;
    });
    auto* title = new QLabel(tr("Document dimensions — double-click to insert an identifier"), this);
    content_layout()->addWidget(title);
    auto* catalog = new QTableWidget(static_cast<int>(parameters.size()), 4, this);
    catalog->setObjectName("documentDimensionIdentifiers");
    catalog->setHorizontalHeaderLabels({tr("Identifikace"), tr("Objekt"), tr("Kóta / parametr"),tr("Hodnota")});
    catalog->setEditTriggers(QAbstractItemView::NoEditTriggers);
    catalog->horizontalHeader()->setStretchLastSection(true);
    const auto parameter_label = [&](const std::string& semantic) -> QString {
        if (semantic.starts_with("dimension:")) return tr("Kóta skici");
        if (semantic.starts_with("corner_dimension:")) return tr("Poloměr rohu");
        if (semantic.starts_with("parameter:pattern:spacing:")) return tr("Rozteč");
        if (semantic=="parameter:pattern:angle") return tr("Úhel");
        if (semantic.starts_with("parameter:pattern:count")) return tr("Počet");
        if (semantic.starts_with("parameter:pattern:reverse_count:")) return tr("Počet vzad");
        auto key = QString::fromStdString(semantic);
        const bool placement = key.startsWith("parameter:placement:");
        if (key.startsWith("placement-reference:") || key.contains("reference_offset:")) {
            const auto parts = key.split(':');
            const bool lower = parts.back() == "lower_limit";
            const bool upper = parts.back() == "upper_limit";
            const int index = parts[parts.size() - (lower || upper ? 2 : 1)].toInt() + 1;
            return lower ? tr("Vazba %1 – dolní mez").arg(index)
                : upper ? tr("Vazba %1 – horní mez").arg(index)
                : tr("Vazba %1 – odsazení / úhel").arg(index);
        }
        if (placement) key.remove(0, 20);
        else if (key.startsWith("parameter:")) key.remove(0, 10);
        const std::map<QString, QString> labels{
            {"x",tr("Poloha X")}, {"y",tr("Poloha Y")}, {"z",tr("Poloha Z")},
            {"rotation_x",tr("Natočení X")}, {"rotation_y",tr("Natočení Y")}, {"rotation_z",tr("Natočení Z")},
            {"length",tr("Délka")}, {"width",tr("Šířka")}, {"height",tr("Výška")},
            {"radius",tr("Poloměr")}, {"bottom_radius",tr("Dolní poloměr")}, {"top_radius",tr("Horní poloměr")},
            {"top_offset",tr("Horní posun")}, {"profile_offset",tr("Odsazení profilu")},
            {"length_forward",tr("Rozsah vpřed")}, {"length_reverse",tr("Rozsah vzad")},
            {"thin_thickness",tr("Tloušťka stěny")}, {"thickness",tr("Tloušťka")},
            {"angle",tr("Úhel")}, {"primary",tr("První rozměr")}, {"secondary",tr("Druhý rozměr")},
            {"treatment_angle",tr("Úhel sražení")}, {"diameter",tr("Průměr")},
            {"bore_diameter",tr("Průměr otvoru")}, {"bore_length",tr("Hloubka otvoru")},
            {"entrance_chamfer",tr("Vstupní sražení")}, {"exit_chamfer",tr("Výstupní sražení")},
            {"drill_point_angle",tr("Úhel hrotu")}, {"thread_diameter",tr("Průměr závitu")},
            {"thread_pitch",tr("Stoupání závitu")}, {"thread_length",tr("Délka závitu")},
            {"thread_designation",tr("Jmenovitý průměr závitu")}, {"pitch",tr("Stoupání")},
            {"chamfer_depth",tr("Hloubka sražení")}, {"chamfer_angle",tr("Úhel sražení")},
            {"runout_pitch_factor",tr("Součinitel výběhu")}, {"nominal_diameter",tr("Jmenovitý průměr")},
            {"root_diameter",tr("Průměr jádra")}, {"offset",tr("Odsazení")}};
        const auto found = labels.find(key);
        return found == labels.end() ? key : found->second;
    };
    int row = 0;
    for (const auto& parameter : parameters) {
        const auto name=identifiers.identifier(parameter.owner_id,parameter.semantic_key);
        const QStringList cells{QString::fromStdString(name),
            QString::fromStdString(parameter.owner_name), parameter_label(parameter.semantic_key),
            values.contains(name)?QString::fromStdString(values.at(name)):QString{}};
        for (int column=0; column<cells.size(); ++column) {
            auto* item = new QTableWidgetItem(cells[column]);
            item->setToolTip(QString::fromStdString(parameter.owner_id + " / " + parameter.semantic_key));
            catalog->setItem(row, column, item);
        }
        ++row;
    }
    catalog->resizeColumnsToContents();
    catalog->setMaximumHeight(170);
    connect(catalog,&QTableWidget::cellDoubleClicked,this,[this,catalog](int row,int){if(const auto* item=catalog->item(row,0))editor_->insertPlainText(item->text());});
    content_layout()->addWidget(catalog, 1);
    resize(820, 620);
}

bool RelationsDialog::submit() {
    try { ports_->write_draft();const auto source=editor_->toPlainText().toStdString();static_cast<void>(zima::document::RelationProgram(source));accepted_(source); }
    catch(const zima::document::RelationError& error){editor_->show_error(error.line);throw std::runtime_error(tr("Line %1: %2 %3").arg(error.line).arg(tr(error.message.c_str()),QString::fromStdString(error.detail)).toStdString());}
    catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
    return true;
}
bool RelationsDialog::entering_dimension() const{return pick_dimension_->isChecked();}
void RelationsDialog::end_entry(){ports_->end_entry();pick_dimension_->setChecked(false);}
void RelationsDialog::insert_dimension(const QString& identifier,const QString& value) {
    if(insertion_cursor_.isNull())insertion_cursor_=editor_->textCursor();
    insertion_cursor_.insertText(identifier);editor_->setTextCursor(insertion_cursor_);
    picked_dimension_->setText(tr("Selected dimension: %1 = %2").arg(identifier,value));
    end_entry();editor_->setFocus();
}

FamilyInstanceDialog::FamilyInstanceDialog(QString generic_name,const zima::document::FamilyTable& model,
    const std::string& selected_row,bool replacing,std::function<void(const std::string&)> accepted,QWidget* parent,
    const ApplicationSettings* opening)
    : PropertiesSubWindow(opening?opening->text("dialog.family_table.open","Open variant"):replacing?tr("Replace — vybrat variantu"):tr("Vložit — vybrat variantu"),parent),accepted_(std::move(accepted)) {
    setObjectName("componentFamilyDialog");setProperty("expandBottomTable",true);
    setMinimumSize(430,280);set_initial_size(QSize(560,360));
    auto* heading=new QLabel(tr("Vyberte výchozí model nebo variantu Family Table."),this);
    heading->setWordWrap(true);content_layout()->addWidget(heading);
    QStringList headers{tr("Název"),tr("Typ")};
    if(opening) {
        for(const auto& key:model.columns)headers<<QString::fromStdString(key);
        set_initial_size(QSize(std::clamp(480+int(model.columns.size())*125,620,1140),440));
    }
    table_=new QTableWidget(static_cast<int>(model.instances.size()+1),static_cast<int>(headers.size()),this);
    table_->setObjectName("componentFamilyTable");
    auto* header=new ColumnFilterHeader(table_);
    table_->setHorizontalHeader(header);
    table_->setHorizontalHeaderLabels(headers);
    table_->setShowGrid(true);
    table_->setStyleSheet("QTableWidget#componentFamilyTable { gridline-color: #536271; }");
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table_->verticalHeader()->setDefaultSectionSize(std::max(28,table_->fontMetrics().height()+10));
    table_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    table_->setItem(0,0,new QTableWidgetItem(std::move(generic_name)));
    table_->setItem(0,1,new QTableWidgetItem(tr("Výchozí (nativní)")));
    int selected=0;
    for(int index=1;index<table_->rowCount();++index) {
        const auto& row=model.instances[index-1];
        const auto name=opening?row.display_name(opening->language.toStdString()):row.name;
        auto* item=new QTableWidgetItem(QString::fromStdString(name));
        item->setData(Qt::UserRole,QString::fromStdString(row.id));
        item->setData(Qt::UserRole+1,QString::fromStdString(row.name));
        table_->setItem(index,0,item);
        table_->setItem(index,1,new QTableWidgetItem(tr("Varianta")));
        if(row.id==selected_row)selected=index;
        for(int column=2;column<table_->columnCount();++column) {
            const auto it=row.values.find(model.columns[column-2]);
            if(it!=row.values.end())table_->setItem(index,column,new QTableWidgetItem(QString::fromStdString(it->second)));
        }
    }
    header->setMinimumSectionSize(std::max(90,header->fontMetrics().horizontalAdvance(tr("Filtrovat…"))+32));
    table_->resizeColumnsToContents();
    if(!opening)header->setSectionResizeMode(0,QHeaderView::Stretch);
    header->configure(headers,QStringLiteral("familyColumnFilter_"));
    header->filters_changed=[this,header] {
        const int current=table_->currentRow();
        int first=-1;
        for(int row=0;row<table_->rowCount();++row) {
            bool visible=true;
            for(int col=0;col<table_->columnCount()&&visible;++col) {
                auto query=header->filter(col);
                if(query.isEmpty())continue;
                const auto* cell=table_->item(row,col);
                auto value=cell?cell->text():QString{};
                if(col>=2) {
                    query.replace(',', '.');
                    value.replace(',', '.');
                }
                visible=value.contains(query,Qt::CaseInsensitive)||
                    (col==0&&cell&&cell->data(Qt::UserRole+1).toString().contains(query,Qt::CaseInsensitive));
            }
            table_->setRowHidden(row,!visible);
            if(visible&&first<0)first=row;
        }
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(first>=0);
        if(first<0) {
            table_->clearSelection();
            table_->setCurrentCell(-1,-1);
        } else if(current<0||table_->isRowHidden(current)) {
            table_->selectRow(first);
        }
    };
    table_->selectRow(selected);content_layout()->addWidget(table_,1);
    connect(table_,&QTableWidget::cellDoubleClicked,this,[this]{buttons()->button(QDialogButtonBox::Ok)->click();});
}
bool FamilyInstanceDialog::submit() {
    const auto row=table_->currentRow();
    if(row<0||table_->isRowHidden(row))return false;
    accepted_(table_->item(row,0)->data(Qt::UserRole).toString().toStdString());return true;
}

FamilyTableDialog::FamilyTableDialog(
    QString generic_name, DocumentToolData data, ToolDataAccepted accepted,
    const ApplicationSettings& settings, QWidget* parent, bool read_only)
    : PropertiesSubWindow(settings.text("dialog.family_table.title", "Family Table"), parent),
      generic_name_(std::move(generic_name)), data_(std::move(data)),
      accepted_(std::move(accepted)), settings_(settings) {
    read_only_=read_only;
    setObjectName("familyTableDialog");setMinimumSize(600,280);
    setProperty("expandBottomTable", true);
    set_initial_size(QSize(2280,440));setSizeGripEnabled(true);
    const auto model=data_.family_table.empty()?zima::document::FamilyTable{}:zima::document::parse_family_table(data_.family_table);
    auto* language_form=new QFormLayout;
    language_combo_=new NoWheelComboBox(this);language_combo_->setObjectName("familyLabelLanguage");
    language_combo_->addItems({"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"});
    language_combo_->setFixedWidth(90);
    language_combo_->setCurrentText(settings.language);
    label_language_=language_combo_->currentText();
    language_form->addRow(tr("Jazyk popisků"),language_combo_);content_layout()->addLayout(language_form);
    table_=new QTableWidget(1,4,this);table_->setObjectName("familyTableTable");
    table_->setHorizontalHeaderItem(0,new QTableWidgetItem);
    // The shared reference delegate uses the established light reference text.
    auto palette=table_->palette();palette.setColor(QPalette::Base,QColor("#20252b"));
    palette.setColor(QPalette::Text,QColor("#e6edf3"));table_->setPalette(palette);
    table_->setShowGrid(true);
    table_->setGridStyle(Qt::SolidLine);
    table_->setStyleSheet("QTableWidget#familyTableTable { gridline-color: #536271; }");
    table_->setHorizontalHeaderItem(1,new QTableWidgetItem(settings.text("dialog.family_table.instance","Variant")));
    table_->setHorizontalHeaderItem(2,new QTableWidgetItem(tr("Sdílený")));
    table_->setHorizontalHeaderItem(3,new QTableWidgetItem(tr("Lokalizace")));
    table_->setColumnWidth(2,80);table_->setColumnWidth(3,220);
    for(const int column:{2,3}) {
        auto* item=new QTableWidgetItem;item->setFlags(Qt::NoItemFlags);table_->setItem(0,column,item);
    }
    table_->setColumnWidth(1,200);table_->setItem(0,1,new QTableWidgetItem(generic_name_));
    table_->item(0,1)->setFlags(Qt::ItemIsEnabled);zima::ui::install_reference_cell_delegate(table_);
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    for(const auto& name:model.columns) {
        const auto& binding=model.bindings.at(name);
        columns_.push_back(zima::workspace::FamilyReference{binding,name,name,{}});
        table_->setColumnCount(4+2*static_cast<int>(columns_.size()));
    }
    for(const auto& row:model.instances) {
        add_instance();const int r=table_->rowCount()-1;table_->item(r,1)->setText(QString::fromStdString(row.name));
        table_->item(r,1)->setData(Qt::UserRole,QString::fromStdString(row.id));
        QVariantMap labels;for(const auto& [language,label]:row.labels)labels[QString::fromStdString(language)]=QString::fromStdString(label);
        table_->item(r,1)->setData(Qt::UserRole+1,labels);
        table_->item(r,2)->setCheckState(row.shared_name?Qt::Checked:Qt::Unchecked);
        for(int i=0;i<static_cast<int>(model.columns.size());++i)if(auto found=row.values.find(model.columns[i]);found!=row.values.end()) {
            auto* cell=table_->item(r,4+2*i);const auto native=QString::fromStdString(found->second);
            cell->setText(native);cell->setData(family_native_role,native);
        }
    }
    refresh_labels();
    connect(language_combo_,&QComboBox::currentTextChanged,this,[this](const QString& language){
        store_labels();label_language_=language;refresh_labels();
    });
    connect(table_,&QTableWidget::itemChanged,this,[this](QTableWidgetItem* item){
        if(item->row()>0 && item->column()==2){store_labels();refresh_labels();}
    });
    if(read_only_)content_layout()->addWidget(new QLabel(settings.text("Read only","Read only")+" · "+
        settings.text("dialog.family_table.open","Open variant"),this));
    else {
        auto* hint=new QLabel(settings.text("dialog.family_table.hint",
            "Click a base cell, then pick a solid in View. Double-click the solid to show its dimensions. Use the row header icon to open a variant."),this);
        hint->setObjectName("familyEntryHint");
        content_layout()->addWidget(hint);
    }
    content_layout()->addWidget(table_, 1);
    auto* actions=new QHBoxLayout;
    auto* add=new QPushButton(settings.text("dialog.family_table.add_column","Add column"),this);add->setObjectName("familyAddColumn");
    auto* remove=new QPushButton(settings.text("dialog.family_table.delete_column","Delete column"),this);remove->setObjectName("familyDeleteColumn");
    connect(add,&QPushButton::clicked,this,&FamilyTableDialog::add_column);
    connect(remove,&QPushButton::clicked,this,[this]{
        const int i=active_column_>=0?active_column_:(table_->currentColumn()-4)/2;
        if(i<0||i>=static_cast<int>(columns_.size())||(active_column_<0&&table_->currentColumn()<4))return;
        end_entry();table_->removeColumn(4+2*i);table_->removeColumn(4+2*i);columns_.erase(columns_.begin()+i);
        inspected_.clear();refresh_references();
    });
    add_position_=new QPushButton(tr("Add component position"),this);
    add_position_->setObjectName("familyAddPosition");
    add_position_->setMenu(new QMenu(add_position_));
    add_position_->hide();
    actions->addWidget(add);actions->addWidget(add_position_);actions->addWidget(remove);
    actions->addStretch();content_layout()->addLayout(actions);
    connect(table_,&QTableWidget::cellClicked,this,[this](int row,int column){if(row==0&&column>=4&&(column%2)==0)arm_column((column-4)/2);});
    const auto open_row=[this](int row){
        if(row<=0||!table_->item(row,1)||table_->item(row,1)->text().trimmed().isEmpty())return;
        requested_instance_=table_->item(row,1)->text().trimmed().toStdString();buttons()->button(QDialogButtonBox::Ok)->click();
    };
    connect(table_,&QWidget::customContextMenuRequested,this,[this,open_row](const QPoint& point){
        const auto item=table_->itemAt(point);if(!item||item->row()<=0)return;
        QMenu menu(this);auto* action=menu.addAction(settings_.text("dialog.family_table.open","Open variant"));
        if(menu.exec(table_->viewport()->mapToGlobal(point))==action)open_row(item->row());
    });
    if(columns_.empty()&&!read_only_)add_column();else refresh_references();
    if(read_only_) {
        add->hide();remove->hide();table_->setColumnHidden(0,true);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        auto* header=entry_row_header(table_);
        for(int row=1;row<table_->rowCount();++row)
            header->set_open_action(row,resource_icon("open"),[open_row,row]{open_row(row);});
    } else new TableEntryRows(table_,[this]{add_instance();},1,open_row,resource_icon("open"));
}
void FamilyTableDialog::add_position_column(const std::string& occurrence) {
    for(const auto& ref:references_)if(ref.binding.kind=="position"&&ref.binding.owner_id==occurrence) {
        for(int i=0;i<static_cast<int>(columns_.size());++i)
            if(columns_[i]&&columns_[i]->binding==ref.binding) {
                arm_column(i);table_->setCurrentCell(0,4+2*i);return;
            }
        if(active_column_<0||columns_[active_column_])add_column();
        choose_reference(ref);
        table_->setCurrentCell(0,4+2*active_column_);
        return;
    }
}
void FamilyTableDialog::set_references(std::vector<zima::workspace::FamilyReference> references) {
    references_=std::move(references);
    if(std::ranges::any_of(references_,[](const auto& r){return r.binding.kind=="frame";}))
        if(auto* hint=findChild<QLabel*>("familyEntryHint")){
            hint->setWordWrap(true);
            hint->setText(tr("Select a component or dimension, or select a whole frame in the assembly tree. No suppresses all its members. Yes preserves individual settings."));
        }
    auto* menu=add_position_->menu();
    menu->clear();
    int index=0;
    for(const auto& ref:references_)if(ref.binding.kind=="position") {
        // Occurrence names can repeat, including two copies of the same Part.
        auto* action=menu->addAction(QString::number(++index)+"  "+QString::fromStdString(ref.owner_name).replace("&","&&"));
        connect(action,&QAction::triggered,this,[this,id=ref.binding.owner_id] {add_position_column(id);});
    }
    add_position_->setVisible(!read_only_&&!menu->isEmpty());
    for(auto& column:columns_)if(column) {
        const auto match=std::ranges::find_if(references_,[&](const auto& r){return r.binding==column->binding;});
        if(match!=references_.end()) {const auto saved_name=column->name;column=*match;column->name=saved_name;}
    }
    refresh_references();
}
void FamilyTableDialog::refresh_references() {
    const QSignalBlocker blocker(table_);table_->clearSpans();
    const auto prompt=std::ranges::any_of(references_,[](const auto& r){return r.binding.kind=="frame"||r.binding.kind=="group";})
        ?tr("Vyberte…"):settings_.text("dialog.family_table.pick","Pick a solid or dimension");
    for(int i=0;i<static_cast<int>(columns_.size());++i) {
        const int c=4+2*i;const auto& column=columns_[i];
        table_->setColumnWidth(c,150);table_->setColumnWidth(c+1,30);
        auto header=column?QString::fromStdString(column->name):QStringLiteral("+");
        if(column&&!column->unit.empty())header+=QStringLiteral(" [%1]").arg(QString::fromStdString(column->unit));
        table_->setHorizontalHeaderItem(c,new QTableWidgetItem(header));
        table_->setHorizontalHeaderItem(c+1,new QTableWidgetItem);
        auto* ref=new zima::ui::ReferenceCellItem(column?(column->binding.kind=="dimension"
            ?family_display_value(QString::fromStdString(column->value),*column):QString::fromStdString(column->owner_name))
            :prompt);
        if(column) {
            ref->set_reference(QString::fromStdString(column->binding.owner_id+":"+column->binding.semantic_key));
            ref->setToolTip(column->binding.kind=="position"
                ?tr("Position of %1").arg(QString::fromStdString(column->owner_name))
                :QString::fromStdString(column->owner_name+" / "+column->binding.semantic_key));
            ref->set_missing(std::ranges::none_of(references_,[&](const auto& r){return r.binding==column->binding;}));
        }
        ref->set_active_input(active_column_==i);ref->set_inspected(inspected_.contains(i));table_->setItem(0,c,ref);
        auto* eye=zima::ui::build_reference_inspection_button(column.has_value(),inspected_.contains(i),[this,i](bool checked){
            if(checked)inspected_.insert(i);else inspected_.erase(i);refresh_references();if(entry_changed)entry_changed();
        });
        if(auto* old=table_->cellWidget(0,c+1))old->hide();
        table_->setCellWidget(0,c+1,zima::ui::centered_cell_widget(eye));
        for(int row=1;row<table_->rowCount();++row) {
            if(!table_->item(row,c))table_->setItem(row,c,new QTableWidgetItem);
            auto* cell=table_->item(row,c);
            // A reference refresh must never overwrite an edited cell. Missing
            // references retain their native text until their unit is known.
            if(column&&!column->unit.empty()&&cell->data(family_native_role).isValid()&&
                !cell->data(family_display_role).isValid()) {
                const auto display=family_display_value(cell->data(family_native_role).toString(),*column);
                cell->setText(display);cell->setData(family_display_role,display);
            }
            const auto value=cell->text();
            table_->setSpan(row,c,1,2);
            if(column&&column->binding.kind!="dimension") {
                if(auto* old=table_->cellWidget(row,c))old->hide();
                auto* combo=new NoWheelComboBox(table_);
                // The item retains the native ID or presence value for persistence.
                // Cover its text before painting the localized cell editor.
                combo->setBackgroundRole(QPalette::Base);
                combo->setAutoFillBackground(true);
                if(column->binding.kind=="position") {
                    combo->setObjectName("familyPosition");
                    combo->addItem(tr("Base position"),QString());
                    // The offered final row must stay empty. TableEntryRows
                    // treats a nonempty currentText() as authored input.
                    combo->setPlaceholderText(tr("Base position"));
                    for(const auto& [id,label]:column->positions)
                        combo->addItem(QString::fromStdString(label),QString::fromStdString(id));
                    if(!value.isEmpty()&&combo->findData(value)<0)combo->addItem(tr("Missing position"),value);
                } else {
                    combo->addItem(QString(),QString());
                    combo->addItem(settings_.text("dialog.family_table.yes","Yes"),"yes");
                    combo->addItem(settings_.text("dialog.family_table.no","No"),"no");
                }
                combo->setToolTip(settings_.text("dialog.family_table.inherit","Empty = use the base value"));
                const bool position=column->binding.kind=="position";
                combo->setCurrentIndex(position&&value.isEmpty()?-1:std::max(0,combo->findData(value)));
                table_->setCellWidget(row,c,combo);
                const QPersistentModelIndex index(table_->model()->index(row,c));
                connect(combo,&QComboBox::currentIndexChanged,this,[this,combo,index,position](int selected){
                    if(!index.isValid())return;
                    if(position&&selected==0){const QSignalBlocker blocked(combo);combo->setCurrentIndex(-1);}
                    table_->item(index.row(),index.column())->setText(combo->currentData().toString());
                });
            } else {if(auto* old=table_->cellWidget(row,c))old->hide();table_->removeCellWidget(row,c);}
        }
    }
    if(read_only_) {
        for(int r=0;r<table_->rowCount();++r)for(int c=0;c<table_->columnCount();++c) {
            if(auto* item=table_->item(r,c))item->setFlags(item->flags()&~(Qt::ItemIsEditable|Qt::ItemIsUserCheckable));
            if(r>0)if(auto* widget=table_->cellWidget(r,c))widget->setEnabled(false);
        }
    }
}
void FamilyTableDialog::arm_column(int column) {
    if(read_only_)return;
    active_column_=column;refresh_references();if(entry_changed)entry_changed();
}
void FamilyTableDialog::choose_reference(const zima::workspace::FamilyReference& reference) {
    if(active_column_<0||active_column_>=static_cast<int>(columns_.size()))return;
    for(int i=0;i<static_cast<int>(columns_.size());++i)if(i!=active_column_&&columns_[i]&&columns_[i]->binding==reference.binding)return;
    auto selected=reference;
    if(selected.binding.kind=="position")
        selected.name=tr("Position of %1").arg(QString::fromStdString(selected.owner_name)).toStdString();
    const auto original=selected.name;int suffix=2;
    const auto used=[&](const std::string& name){for(int i=0;i<static_cast<int>(columns_.size());++i)if(i!=active_column_&&columns_[i]&&columns_[i]->name==name)return true;return false;};
    while(used(selected.name))selected.name=original+" ("+std::to_string(suffix++)+")";
    const int column=4+2*active_column_;
    if(!columns_[active_column_]||columns_[active_column_]->binding!=reference.binding)
        for(int row=1;row<table_->rowCount();++row)if(auto* cell=table_->item(row,column)) {
            cell->setText({});cell->setData(family_native_role,QVariant{});cell->setData(family_display_role,QVariant{});
        }
    columns_[active_column_]=std::move(selected);refresh_references();if(entry_changed)entry_changed();
}
void FamilyTableDialog::end_entry(){active_column_=-1;inspected_.clear();refresh_references();if(entry_changed)entry_changed();}
void FamilyTableDialog::select_instance(const std::string& name) {
    for(int row=1;row<table_->rowCount();++row)if(table_->item(row,1)->text().toStdString()==name) {
        table_->setCurrentCell(row,1);table_->scrollToItem(table_->item(row,1));return;
    }
}
std::vector<zima::document::FamilyColumn> FamilyTableDialog::inspected_references() const {
    std::vector<zima::document::FamilyColumn> result;for(const auto i:inspected_)if(columns_[i])result.push_back(columns_[i]->binding);return result;
}
void FamilyTableDialog::add_instance() {
    const QSignalBlocker blocker(table_);
    const int row=table_->rowCount();table_->insertRow(row);
    for(int column=1;column<table_->columnCount();++column)table_->setItem(row,column,new QTableWidgetItem);
    table_->item(row,2)->setFlags(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable);
    table_->item(row,2)->setCheckState(Qt::Checked);
    table_->item(row,3)->setFlags(Qt::ItemIsSelectable);
    refresh_references();
}
void FamilyTableDialog::add_column() {
    const int i=static_cast<int>(columns_.size());columns_.push_back(std::nullopt);table_->setColumnCount(4+2*static_cast<int>(columns_.size()));arm_column(i);
}
void FamilyTableDialog::store_labels() {
    const QSignalBlocker blocker(table_);
    for(int row=1;row<table_->rowCount();++row) {
        auto* name=table_->item(row,1);auto* label=table_->item(row,3);
        if(!name || !label || !label->flags().testFlag(Qt::ItemIsEditable))continue;
        auto labels=name->data(Qt::UserRole+1).toMap();const auto value=label->text().trimmed();
        if(value.isEmpty())labels.remove(label_language_);else labels[label_language_]=value;
        name->setData(Qt::UserRole+1,labels);
    }
}
void FamilyTableDialog::refresh_labels() {
    const QSignalBlocker blocker(table_);
    for(int row=1;row<table_->rowCount();++row) {
        const auto* name=table_->item(row,1);auto* label=table_->item(row,3);
        const bool shared=table_->item(row,2)->checkState()==Qt::Checked;
        label->setText(name->data(Qt::UserRole+1).toMap().value(label_language_).toString());
        label->setFlags(read_only_?Qt::ItemFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable):shared?Qt::ItemFlags(Qt::ItemIsSelectable):Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsEditable);
        label->setToolTip(tr("Prázdná lokalizace použije název varianty."));
    }
}
zima::document::FamilyTable FamilyTableDialog::read_table() const {
    zima::document::FamilyTable result;
    for(const auto& column:columns_)if(column){result.columns.push_back(column->name);result.bindings[column->name]=column->binding;}
    for(int row=1;row<table_->rowCount();++row) {
        if(!table_row_has_text(table_,row)&&table_->item(row,1)->data(Qt::UserRole+1).toMap().isEmpty())continue;
        zima::document::FamilyInstance instance;instance.name=table_->item(row,1)->text().trimmed().toStdString();
        instance.id=table_->item(row,1)->data(Qt::UserRole).toString().toStdString();
        instance.shared_name=table_->item(row,2)->checkState()==Qt::Checked;
        const auto labels=table_->item(row,1)->data(Qt::UserRole+1).toMap();
        for(auto it=labels.begin();it!=labels.end();++it)instance.labels[it.key().toStdString()]=it.value().toString().toStdString();
        for(int i=0;i<static_cast<int>(columns_.size());++i)if(columns_[i]) {
            const auto* cell=table_->item(row,4+2*i);auto value=cell->text().trimmed();
            if(columns_[i]->binding.kind=="dimension"&&!value.isEmpty()) {
                const auto original=cell->data(family_native_role);
                const auto display=cell->data(family_display_role);
                if(original.isValid()&&value==(display.isValid()?display.toString():original.toString()))value=original.toString();
                else try {
                    const double native=quantity_expression_value(value,family_quantity(*columns_[i]),columns_[i]->native_scale);
                    if(!std::isfinite(native))throw std::invalid_argument("Family dimensions must be finite numbers.");
                    value=QString::number(native,'g',17);
                    if(native==0&&std::signbit(native)&&!value.startsWith('-'))value.prepend('-');
                } catch(const std::exception&) {
                    throw std::invalid_argument(tr("Invalid value in row %1, column %2.")
                        .arg(row).arg(QString::fromStdString(columns_[i]->name)).toStdString());
                }
            }
            if(!value.isEmpty()||cell->data(family_native_role).isValid())
                instance.values[columns_[i]->name]=value.toStdString();
        }
        result.instances.push_back(std::move(instance));
    }
    zima::document::validate_family_table(result,generic_name_.toStdString());return result;
}
bool FamilyTableDialog::submit() {
    if(!read_only_) {
        store_labels();
        data_.family_table=zima::document::serialize_family_table(read_table());accepted_(data_);
    }
    if(!requested_instance_.empty()&&open_instance)open_instance(requested_instance_);
    return true;
}

MaterialDialog::MaterialDialog(DocumentToolData data, ToolDataAccepted accepted,
    const ApplicationSettings& settings, QWidget* parent)
    : PropertiesSubWindow(settings.text("dialog.material.title", "Materiál"), parent),
      data_(std::move(data)), accepted_(std::move(accepted)), settings_(settings) {
    setObjectName("materialDialog");
    setProperty("expandBottomTable", true);
    setMinimumSize(620, 380);
    set_initial_size(QSize(1100, 700));
    setSizeGripEnabled(true);
    auto* top = new QHBoxLayout; top->addWidget(new QLabel(settings.text("dialog.material.current_data", "Data materiálu uložená v dokumentu")));
    top->addStretch(); auto* load = new QPushButton(settings.text("dialog.material.load", "Načíst z knihovny..."));
    load->setObjectName("loadMaterialLibrary");
    connect(load, &QPushButton::clicked, this, &MaterialDialog::load_library); top->addWidget(load); content_layout()->addLayout(top);
    table_ = new QTableWidget(0, 5, this); table_->setObjectName("materialTable");
    table_->setHorizontalHeaderLabels({QString{},settings.text("column.parameter", "Parametr"), settings.text("column.value", "Hodnota"), settings.text("column.unit", "Jednotka"), settings.text("column.description", "Popis")});
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    material_pages_=new QTabWidget;
    material_pages_->setObjectName("materialPages");
    material_pages_->addTab(table_,tr("Properties"));
    content_layout()->addWidget(material_pages_,1);
    auto* page=new QWidget;
    auto* grid=new QGridLayout(page);
    auto* axes=new MaterialAxes;
    grid->addWidget(axes,0,0,4,1);
    auto* hint=new QLabel(tr("Wood: 1 along the grain, 2 radial, 3 tangential. Panels: 1 major axis, 2 minor axis, 3 thickness."));
    hint->setWordWrap(true);
    grid->addWidget(hint,0,1,1,3);
    const auto find_row=[this](const QString& name){
        for(int r=0;r<table_->rowCount();++r)
            if(auto* key=table_->item(r,1);key&&key->text().trimmed()==name)return r;
        return -1;
    };
    // Both tabs edit the same private property table. This preserves units,
    // translated descriptions and the usual save/discard behavior.
    std::map<QString,QLineEdit*> editors;
    const QStringList prefixes{"YOUNG_MODULUS_","SHEAR_MODULUS_","POISSON_RATIO_"};
    const QStringList labels{"E","G",QStringLiteral("ν")};
    const QStringList pairs{"12","13","23"};
    for(int col=0;col<3;++col)for(int row=0;row<3;++row){
        const auto suffix=col==0?QString::number(row+1):pairs[row];
        const auto key=prefixes[col]+suffix;
        auto* field=new QLineEdit;
        field->setObjectName("materialAxis_"+key);
        field->setMinimumWidth(55);
        field->setToolTip(key);
        editors.emplace(key,field);
        auto* box=new QVBoxLayout;
        auto* label=new QLabel(labels[col]+suffix);
        label->setObjectName("label_"+key);box->addWidget(label);
        box->addWidget(field);
        grid->addLayout(box,1+row,1+col);
        connect(field,&QLineEdit::textChanged,this,[this,find_row,key,col,suffix,axes](const QString& text){
            axes->select(col==0?suffix.toUInt():0);
            auto r=find_row(key);
            if(r<0&&text.trimmed().isEmpty())return;
            auto v=text.trimmed();
            v.replace(QLatin1Char(','),QLatin1Char('.'));
            if(r<0)add_row(key,v,col==2?"1":"MPa");
            else if(auto* cell=table_->item(r,2))cell->setText(v);
            else table_->setItem(r,2,new QTableWidgetItem(v));
        });
    }
    auto* info=new QLabel(tr("E and G use the units shown in each field. New values use MPa. Leave unknown values empty. Member FEM uses axial E and one shear modulus for torsion. Poisson ratios are stored for reference."));
    info->setWordWrap(true);grid->addWidget(info,4,0,1,4);
    grid->setRowStretch(5,1);
    material_pages_->addTab(page,tr("Directional properties"));
    refresh_axes_=[this,editors,find_row,axes]{
        axes->select(0);
        for(auto& [key,field]:editors){
            const auto r=find_row(key);
            const QSignalBlocker block(field);
            const auto* cell=r<0?nullptr:table_->item(r,2);
            field->setText(cell?cell->text():QString{});
            auto* units=r<0?nullptr:qobject_cast<QComboBox*>(table_->cellWidget(r,3));
            const auto unit=units?units->currentText():QString("MPa");
            // A legacy custom field with no compatible unit stays editable in the table.
            const auto choices=zima::document::material_unit_choices(key.toStdString());
            field->setEnabled(!units||std::ranges::find(choices,unit.toStdString())!=choices.end());
            field->setPlaceholderText(key.startsWith("POISSON")?QString{}:unit);
            field->setToolTip(key+(key.startsWith("POISSON")?QString{}:" ["+unit+"]"));
            auto* label=field->parentWidget()->findChild<QLabel*>("label_"+key);
            if(label)label->setText(label->text().section(" ",0,0)+(key.startsWith("POISSON")?QString{}:" ["+unit+"]"));
        }
    };
    connect(material_pages_,&QTabWidget::currentChanged,this,[this](int index){if(index==1)refresh_axes_();});
    populate();
    new TableEntryRows(table_,[this]{add_row();});
    connect(table_,&QTableWidget::itemChanged,this,[this](QTableWidgetItem* item){if(!library_mode_||item->column()!=1)return;if(auto* combo=qobject_cast<QComboBox*>(table_->cellWidget(item->row(),3))){const auto unit=combo->currentText();combo->clear();for(const auto& choice:zima::document::material_unit_choices(item->text().toStdString()))combo->addItem(QString::fromStdString(choice));combo->setEnabled(combo->count()>1||!combo->itemText(0).isEmpty());if(combo->findText(unit)>=0)combo->setCurrentText(unit);}});
}

void MaterialDialog::populate() {
    QSignalBlocker block(table_);
    table_->setRowCount(0);
    for (const auto& [key, value] : data_.physical_parameters) {
        const auto unit = data_.physical_parameter_units.find(key);
        const auto description = data_.descriptions.find(key);
        QString description_text;
        if (description != data_.descriptions.end()) {
            auto localized = description->second.find(settings_.language.toStdString());
            if (localized != description->second.end()) description_text = QString::fromStdString(localized->second);
        }
        add_row(QString::fromStdString(key), QString::fromStdString(value), unit == data_.physical_parameter_units.end() ? QString{} : QString::fromStdString(unit->second), description_text);
    }
    if(refresh_axes_)refresh_axes_();
}

void MaterialDialog::add_row(const QString& name, const QString& value, const QString& unit, const QString& description) {
    const int row = table_->rowCount(); table_->insertRow(row);
    table_->setItem(row, 1, new QTableWidgetItem(name)); table_->setItem(row, 2, new QTableWidgetItem(value));
    auto* combo = new NoWheelComboBox(table_); combo->setEditable(false);
    for(const auto& choice:zima::document::material_unit_choices(name.toStdString()))combo->addItem(QString::fromStdString(choice));
    if(combo->findText(unit)<0&&data_.physical_parameters.contains(name.toStdString()))combo->addItem(unit);
    if(combo->count()==1 && combo->itemText(0).isEmpty())combo->setEnabled(false);
    combo->setCurrentText(unit); table_->setCellWidget(row, 3, combo);
    auto* description_item = new QTableWidgetItem(description);
    if(!library_mode_)description_item->setFlags(description_item->flags() & ~Qt::ItemIsEditable);
    table_->setItem(row, 4, description_item);
}

void MaterialDialog::load_library() {
    const QString file = open_file(this, settings_.text("file.select_material", "Vybrat materiál"), settings_.resolved_paths.value("Materials"), settings_.text("file.filter.material", "Materiál ZIMA-CAD (*.matz)"), settings_.translations);
    if (file.isEmpty()) return;
    try {
        auto material=zima::document::load_material_library(std::filesystem::u8path(file.toStdString()));
        data_.physical_parameters=std::move(material.properties);data_.physical_parameter_units=std::move(material.units);data_.descriptions=std::move(material.descriptions);
        populate();
    }catch(const std::exception& error){QMessageBox::warning(this,windowTitle(),tr(error.what()));}
}

DocumentToolData MaterialDialog::read_material_table() const {
  auto next = data_;
  next.physical_parameters.clear();
  next.physical_parameter_units.clear();
  try {
    for (int row = 0; row < table_->rowCount(); ++row) {
      if (!table_row_has_text(table_, row))
        continue;
      const auto key =
          table_->item(row, 1)
              ? table_->item(row, 1)->text().trimmed().toStdString()
              : "";
      const auto value = table_->item(row, 2)
                             ? table_->item(row, 2)->text().toStdString()
                             : "";
      const bool modulus=key=="YOUNG_MODULUS_1"||key=="YOUNG_MODULUS_2"||key=="YOUNG_MODULUS_3"||
                         key=="SHEAR_MODULUS_12"||key=="SHEAR_MODULUS_13"||key=="SHEAR_MODULUS_23";
      auto* combo=qobject_cast<QComboBox*>(table_->cellWidget(row,3));
      const auto unit=combo?combo->currentText().toStdString():std::string{};
      if(modulus||key=="POISSON_RATIO_12"||key=="POISSON_RATIO_13"||key=="POISSON_RATIO_23"){
        const auto choices=zima::document::material_unit_choices(key);
        const auto original=data_.physical_parameters.find(key);
        const auto original_unit=data_.physical_parameter_units.find(key);
        const bool unchanged=original!=data_.physical_parameters.end()&&original->second==value&&
            (original_unit==data_.physical_parameter_units.end()?unit.empty():original_unit->second==unit);
        if(!unchanged&&std::ranges::find(choices,unit)!=choices.end()){
          if(value.empty())continue;
          bool ok=false;
          const auto v=QString::fromStdString(value).toDouble(&ok);
          if(!ok||!std::isfinite(v)||(modulus&&v<=0.))
            throw std::invalid_argument("Enter finite directional values. E and G must be positive.");
        }
      }
      if (!next.physical_parameters.emplace(key, value).second)
        throw std::invalid_argument("Material property names must be unique.");
      if (!unit.empty())next.physical_parameter_units[key]=unit;
      if (table_->item(row, 4)) {
        const auto language = settings_.language.toStdString();
        const auto description = table_->item(row, 4)->text().toStdString();
        const auto existing = next.descriptions.find(key);
        if (!description.empty() ||
            (library_mode_ && existing != next.descriptions.end() &&
             existing->second.contains(language)))
          next.descriptions[key][language] = description;
      }
    }
    std::erase_if(next.descriptions, [&](const auto &entry) {
      return !next.physical_parameters.contains(entry.first);
    });
    zima::document::validate_material({next.physical_parameters,
                                       next.physical_parameter_units,
                                       next.descriptions});
    return next;
  } catch (const std::exception &error) {
    throw std::runtime_error(tr(error.what()).toStdString());
  }
}

bool MaterialDialog::submit() {
  if (library_mode_ && QApplication::focusWidget() && table_->isAncestorOf(QApplication::focusWidget()))
    table_->setFocus();
  if (library_mode_ && material_table_signature() == library_signature_)
    return true;
  auto next = read_material_table();
  if (library_mode_) {
    if (library_path_.isEmpty())
      throw std::runtime_error(
          tr("Use Save As to name the new material.").toStdString());
    save_library_material(next, library_path_, false);
  } else
    accepted_(next);
  data_ = std::move(next);
  return true;
}

QString MaterialDialog::material_table_signature() const {
  QJsonArray rows;
  for (int row = 0; row < table_->rowCount(); ++row) {
    if (!table_row_has_text(table_, row))
      continue;
    QJsonArray values;
    for (int column : {1, 2, 4})
      values.append(table_->item(row, column)
                        ? table_->item(row, column)->text()
                        : QString{});
    auto *unit = qobject_cast<QComboBox *>(table_->cellWidget(row, 3));
    values.append(unit ? unit->currentText() : QString{});
    rows.append(values);
  }
  return QString::fromUtf8(QJsonDocument(rows).toJson(QJsonDocument::Compact));
}

MaterialDialog::MaterialDialog(
    const QString &initial_path,
    std::function<bool(const QString &, bool)> writable,
    std::function<void()> changed, const ApplicationSettings &settings,
    QWidget *parent)
    : MaterialDialog(DocumentToolData{}, ToolDataAccepted{}, settings, parent) {
  library_mode_ = true;
  library_writable_ = std::move(writable);
  library_changed_ = std::move(changed);
  setObjectName("materialLibraryDialog");
  set_internal_title(tr("Material manager"));
  auto *old_top = content_layout()->takeAt(0);
  if (old_top->layout()) {
    while (auto *item = old_top->layout()->takeAt(0)) {
      delete item->widget();
      delete item;
    }
  }
  delete old_top;
  content_layout()->removeWidget(material_pages_);
  auto* exchange=new QPushButton("CSV / JSON",material_pages_);
  material_pages_->setCornerWidget(exchange);
  exchange->setObjectName("materialExchange");
  auto* menu=new QMenu(exchange);
  exchange->setMenu(menu);
  const auto import_title=settings_.text("menu.file.import","Import…");
  const auto export_title=settings_.text("menu.file.export","Export…");
  const auto exchange_error=settings_.text("material.exchange_error","Check the file format, material data and units.");
  connect(menu->addAction(import_title),&QAction::triggered,this,[this,import_title,exchange_error]{
      const auto path=open_file(this,import_title,library_directory_,"CSV / JSON (*.csv *.json)",settings_.translations);
      if(path.isEmpty())return;
      try{
          const auto material=document::load_material_exchange(std::filesystem::u8path(path.toStdString()));
          if(!abandon_library_edits())return;
          data_={};
          data_.physical_parameters=material.properties;
          data_.physical_parameter_units=material.units;
          data_.descriptions=material.descriptions;
          library_path_.clear();
          library_bytes_.clear();
          library_signature_.clear();
          if(library_files_){QSignalBlocker block(library_files_);library_files_->setCurrentItem(nullptr);}
          library_label_->setText(QDir::toNativeSeparators(path));
          populate();
      }catch(const std::exception&){QMessageBox::warning(this,windowTitle(),exchange_error);}
  });
  for(const auto& type:{QStringLiteral("CSV"),QStringLiteral("JSON")}){
      connect(menu->addAction(type+" · "+export_title),&QAction::triggered,this,[this,type,export_title,exchange_error]{
          try{
              const auto pending=read_material_table();
              const auto bytes=document::serialize_material_exchange(
                  {pending.physical_parameters,pending.physical_parameter_units,pending.descriptions},type=="CSV");
              const auto ext=type.toLower();
              const auto path=save_file(this,export_title,library_directory_,type+" (*."+ext+")",ext,settings_.translations);
              if(path.isEmpty())return;
              if(QFileInfo(path).suffix().toLower()!=ext){QMessageBox::warning(this,windowTitle(),exchange_error);return;}
              if(!library_writable_(QFileInfo(path).absolutePath(),false)){
                  QMessageBox::warning(this,windowTitle(),tr("The destination is read-only or protected."));
                  return;
              }
              QFile file(path);
              if(!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)){
                  QMessageBox::warning(this,windowTitle(),QFileInfo::exists(path)?
                      tr("A file with this name already exists."):file.errorString());
                  return;
              }
              if(file.write(bytes.data(),qint64(bytes.size()))!=qint64(bytes.size())||!file.flush()){
                  const auto error=file.errorString();
                  file.remove();
                  QMessageBox::warning(this,windowTitle(),error);
              }
          }catch(const std::exception&){QMessageBox::warning(this,windowTitle(),exchange_error);}
      });
  }
  menu->addSeparator();
  connect(menu->addAction(settings_.text("material.mechanical","Add mechanical properties")),&QAction::triggered,this,[this]{
      auto previous=data_;
      try{
          data_=read_material_table();
          add_mechanical_properties();
          populate();
      }catch(const std::exception& error){data_=std::move(previous);QMessageBox::warning(this,windowTitle(),QString::fromUtf8(error.what()));}
  });
  const auto save_as_callback=[this] {

    try {
      const auto next = read_material_table();
      const QString directory = choose_directory(
          this, tr("Save As…"), library_directory_, settings_.translations);
      if (directory.isEmpty())
        return;
      if (!library_writable_(directory, false)) {
        QMessageBox::warning(this, windowTitle(),
                             tr("The destination is read-only or protected."));
        return;
      }
      auto *dialog = new PathNameDialog(
          tr("Save As…"), QFileInfo(library_path_).fileName(),
          [this, next, directory](const QString &name) {
            const QString path = QDir(directory).filePath(
                name.endsWith(".matz", Qt::CaseInsensitive) ? name
                                                            : name + ".matz");
            if (QFileInfo::exists(path))
              throw std::runtime_error(
                  tr("A file with this name already exists.").toStdString());
            save_library_material(next, path, true);
            if(library_tree_)browse_material_directory(directory);
            open_library_material(path);
          },
          parentWidget());
      dialog->setAttribute(Qt::WA_DeleteOnClose);
      connect(this, &QObject::destroyed, dialog, &QWidget::close);
      dialog->show();
    } catch (const std::exception &error) {
      QMessageBox::warning(this, windowTitle(), tr(error.what()));
    }
  };
  if(QFileInfo(initial_path).isFile()) {
    setObjectName("materialPropertiesDialog");
    set_internal_title(tr("Material properties"));
    library_label_=new QLabel(this);
    library_label_->setObjectName("materialLibraryPath");
    library_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    library_label_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    content_layout()->addWidget(library_label_);
    content_layout()->addWidget(material_pages_,1);
    auto* save_as=buttons()->addButton(tr("Save As…"),QDialogButtonBox::ActionRole);
    save_as->setObjectName("materialLibrarySaveAs");
    connect(save_as,&QPushButton::clicked,this,save_as_callback);
    open_library_material(QFileInfo(initial_path).absoluteFilePath());
    return;
  }
  auto *split = new QSplitter(Qt::Horizontal, this);
  library_tree_ = new QTreeView(split);
  library_tree_->setObjectName("materialLibraryTree");
  library_tree_->setMinimumWidth(180);
  library_tree_->setHeaderHidden(true);
  library_model_ = new QFileSystemModel(library_tree_);
  library_model_->setFilter(QDir::Dirs | QDir::NoDotAndDotDot |
                            QDir::NoSymLinks);
  auto* directories=new QSortFilterProxyModel(library_tree_);
  directories->setSourceModel(library_model_);
  directories->setFilterRole(QFileSystemModel::FileNameRole);
  directories->setFilterRegularExpression(QRegularExpression(
      QStringLiteral("^(?!0000-index\\z)"),QRegularExpression::CaseInsensitiveOption));
  library_tree_->setModel(directories);
  for (int col = 1; col < library_model_->columnCount(); ++col)
    library_tree_->hideColumn(col);
  auto *right = new QWidget(split);
  auto *layout = new QVBoxLayout(right);
  layout->setContentsMargins(0, 0, 0, 0);
  auto *operations = new QHBoxLayout;
  const auto action = [&](const QString &text, const char *name) {
    auto *button = new QPushButton(text, right);
    button->setObjectName(name);
    operations->addWidget(button);
    return button;
  };
  auto *folder = action(tr("New folder…"), "materialLibraryNewFolder");
  auto *material = action(tr("New material"), "materialLibraryNew");
  auto *save_as = action(tr("Save As…"), "materialLibrarySaveAs");
  operations->addStretch();
  layout->addLayout(operations);
  library_label_ = new QLabel(right);
  library_label_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
  library_label_->setObjectName("materialLibraryPath");
  library_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(library_label_);
  auto *vertical = new QSplitter(Qt::Vertical, right);
  library_files_ = new QListWidget(vertical);
  library_files_->setObjectName("materialLibraryFiles");
  vertical->addWidget(material_pages_);
  vertical->setStretchFactor(0, 1);
  vertical->setStretchFactor(1, 3);
  layout->addWidget(vertical, 1);
  split->addWidget(right);
  split->setSizes({240, 820});
  split->setStretchFactor(1, 1);
  content_layout()->addWidget(split, 1);
  QString root = settings.resolved_paths.value("Materials");
  const QFileInfo initial(initial_path);
  const QString directory =
      initial.isDir() ? initial.absoluteFilePath() : initial.absolutePath();
  if (root.isEmpty() || !QDir(root).exists() ||
      (!initial_path.isEmpty() &&
       (QDir(root).relativeFilePath(directory)==".."||QDir(root).relativeFilePath(directory).startsWith("../"))))
    root = directory;
  if (root.isEmpty())
    root = QDir::currentPath();
  library_model_->setRootPath(root);
  library_tree_->setRootIndex(directories->mapFromSource(library_model_->index(root)));
  library_signature_ = material_table_signature();
  browse_material_directory(directory.isEmpty() ? root : directory);
  if (initial.isFile())
    open_library_material(initial.absoluteFilePath());
  connect(library_tree_->selectionModel(), &QItemSelectionModel::currentChanged, this,
          [this,directories](const QModelIndex &index,const QModelIndex&) {
            if(!index.isValid())return;
            const QString path = library_model_->filePath(directories->mapToSource(index));
            if (path == library_directory_)
              return;
            if (!abandon_library_edits()) {
              library_tree_->setCurrentIndex(
                  directories->mapFromSource(library_model_->index(library_directory_)));
              return;
            }
            browse_material_directory(path);
          });
  connect(library_files_, &QListWidget::currentItemChanged, this,
          [this](QListWidgetItem *item,QListWidgetItem*) {
            if(!item)return;
            const QString path = item->data(Qt::UserRole).toString();
            if (path != library_path_ && abandon_library_edits())
              open_library_material(path);
            for (int row = 0; row < library_files_->count(); ++row)
              if (library_files_->item(row)->data(Qt::UserRole).toString() ==
                  library_path_)
                library_files_->setCurrentRow(row);
          });
  connect(material, &QPushButton::clicked, this, [this] {
    if (abandon_library_edits())
      new_library_material();
  });
  connect(folder, &QPushButton::clicked, this, [this] {
    const QString directory = library_directory_;
    if (!library_writable_(directory, false)) {
      QMessageBox::warning(this, windowTitle(),
                           tr("The destination is read-only or protected."));
      return;
    }
    auto *dialog = new PathNameDialog(
        tr("New folder…"), {},
        [this, directory](const QString &name) {
          if (!library_writable_(directory, false) ||
              QFileInfo::exists(QDir(directory).filePath(name)) ||
              !QDir(directory).mkdir(name))
            throw std::runtime_error(
                tr("The folder cannot be created.").toStdString());
          if (library_changed_)
            library_changed_();
        },
        parentWidget());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(this, &QObject::destroyed, dialog, &QWidget::close);
    dialog->show();
  });
  connect(save_as, &QPushButton::clicked, this, save_as_callback);
}


bool MaterialDialog::abandon_library_edits() {
  return material_table_signature() == library_signature_ ||
         QMessageBox::question(this, windowTitle(),
                               tr("Discard unsaved material changes?"),
                               QMessageBox::Discard | QMessageBox::Cancel,
                               QMessageBox::Cancel) == QMessageBox::Discard;
}
void MaterialDialog::browse_material_directory(const QString &directory) {
  library_directory_ = directory;
  const auto* directories=static_cast<QSortFilterProxyModel*>(library_tree_->model());
  library_tree_->setCurrentIndex(directories->mapFromSource(library_model_->index(directory)));
  library_files_->clear();
  findChild<QPushButton *>("materialLibraryNewFolder")
      ->setEnabled(library_writable_(directory, false));
  for (const auto &info :
       QDir(directory).entryInfoList(QDir::Files, QDir::Name))
    if (info.suffix().compare("matz", Qt::CaseInsensitive) == 0) {
      auto *item = new QListWidgetItem(resource_icon("material"),
                                       info.fileName(), library_files_);
      item->setData(Qt::UserRole, info.absoluteFilePath());
    }
  data_ = {};
  library_path_.clear();
  library_bytes_.clear();
  populate();
  library_signature_ = material_table_signature();
  library_label_->setText(QDir::toNativeSeparators(directory));
}
void MaterialDialog::open_library_material(const QString &path) {
  try {
    const auto loaded = zima::document::load_material_library(
        std::filesystem::u8path(path.toStdString()));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
      throw std::runtime_error(file.errorString().toStdString());
    library_bytes_ = file.readAll();
    data_.physical_parameters = loaded.properties;
    data_.physical_parameter_units = loaded.units;
    data_.descriptions = loaded.descriptions;
    library_path_ = path;
    library_directory_=QFileInfo(path).absolutePath();
    populate();
    library_signature_ = material_table_signature();
    library_label_->setText(QDir::toNativeSeparators(path));
    for (int row = 0; library_files_&&row < library_files_->count(); ++row)
      if (library_files_->item(row)->data(Qt::UserRole).toString() == path)
        library_files_->setCurrentRow(row);
  } catch (const std::exception &error) {
    QMessageBox::warning(this, windowTitle(), tr(error.what()));
  }
}
void MaterialDialog::save_library_material(const DocumentToolData &data,
                                           const QString &path, bool copy) {
  const QString directory = QFileInfo(path).absolutePath();
  if (!library_writable_(directory, !copy))
    throw std::runtime_error(
        tr("The destination is read-only or protected.").toStdString());
  const auto serialized = zima::document::serialize_material_library(
      {data.physical_parameters, data.physical_parameter_units,
       data.descriptions});
  if (!copy) {
    QFile original(path);
    if (!original.open(QIODevice::ReadOnly) ||
        original.readAll() != library_bytes_)
      throw std::runtime_error(
          tr("The material changed on disk. Reopen it before saving.")
              .toStdString());
  } else if (QFileInfo::exists(path))
    throw std::runtime_error(
        tr("A file with this name already exists.").toStdString());
  QSaveFile output(path);
  output.setDirectWriteFallback(false);
  if (!output.open(QIODevice::WriteOnly) ||
      output.write(serialized.data(), static_cast<qint64>(serialized.size())) !=
          static_cast<qint64>(serialized.size()) ||
      !output.commit())
    throw std::runtime_error(output.errorString().toStdString());
  library_bytes_ =
      QByteArray(serialized.data(), static_cast<qsizetype>(serialized.size()));
  library_signature_ = material_table_signature();
  if (library_changed_)
    library_changed_();
}
void MaterialDialog::add_mechanical_properties() {
  for(const std::string key:{"YIELD_STRENGTH","PROOF_STRENGTH_0_2","TENSILE_STRENGTH","ELONGATION_PERCENT",
                             "ELONGATION_GAUGE_LENGTH","FATIGUE_LIMIT","FATIGUE_CONDITIONS"}){
      if(!data_.physical_parameters.try_emplace(key,"").second)continue;
      if(key.ends_with("STRENGTH")||key=="PROOF_STRENGTH_0_2"||key=="FATIGUE_LIMIT")
          data_.physical_parameter_units[key]="MPa";
      data_.descriptions[key][settings_.language.toStdString()]=
          settings_.text(QString::fromStdString("material."+key),QString::fromStdString(key)).toStdString();
  }
}
void MaterialDialog::new_library_material() {
  data_ = {};
  data_.physical_parameters["MATERIAL_NAME"] = tr("New material").toStdString();
  add_mechanical_properties();
  library_path_.clear();
  library_bytes_.clear();
  populate();
  library_signature_.clear();
  library_files_->clearSelection();
  library_files_->setCurrentItem(nullptr);
  library_label_->setText(tr("New material"));
}

} // namespace zima::app
