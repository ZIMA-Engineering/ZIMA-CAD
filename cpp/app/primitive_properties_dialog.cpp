#include <zima/assembly/assembly_document.hpp>
#include "feature_parameter_panel.hpp"
#include "resource_icon.hpp"
#include "mech_keyway_parameter_panel.hpp"
#include "mech_groove_parameter_panel.hpp"
#include "mech_v_pulley_parameter_panel.hpp"
#include "mech_spline_parameter_panel.hpp"
#include "mech_gear_parameter_panel.hpp"
#include <zima/document/container_origin_display.hpp>
#include <zima/document/figure_source.hpp>
#include "reference_table_style.hpp"
#include "sketch_button_style.hpp"
#include "work_plane_selection.hpp"
#include "sheet_anchor_controls.hpp"
#include <QGroupBox>
#include <zima/document/hole_profiles.hpp>
#include <zima/document/profile_targets.hpp>
#include <zima/workspace/opening_operations.hpp>
#include <zima/ui/numeric_value_lock.hpp>
#include "feature_operation_buttons.hpp"
#include "primitive_properties_dialog.hpp"
#include <zima/document/centre_holes.hpp>
#include "profile_detach_dialog.hpp"
#include <zima/ui/numeric_placement_toggle.hpp>
#include <zima/ui/equal_button_row.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include "feature_limit_diagnostic.hpp"
#include <zima/document/profile_status.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <zima/kernel/sheet_material.hpp>
#include "sheet_form_placement.hpp"
#include "thread_catalog.hpp"

#include <zima/ui/reference_cell.hpp>

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QTimer>
#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QFormLayout>
#include <QScrollArea>
#include <QTimer>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QBrush>
#include <QColor>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QMenu>
#include <QPalette>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QScopedValueRollback>
#include <QSizePolicy>
#include <QShortcut>
#include <QStringList>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>

#include <exception>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>

namespace zima::app {
// Every primitive solid shares one universal placement contract (origin +
// FRONT/TOP orientation references, manual RX/RY/RZ correction on top).
bool uses_container_placement(zima::document::FeatureKind kind) {
    using zima::document::FeatureKind;
    return kind == FeatureKind::Block || kind == FeatureKind::Extrusion || kind == FeatureKind::Revolution || kind == FeatureKind::Feature ||
        kind == FeatureKind::TwistedSheet || kind == FeatureKind::DerivedCopy ||
        kind == FeatureKind::ImportedStep || kind == FeatureKind::Hole ||
        kind == FeatureKind::Thread || kind == FeatureKind::SheetTransition || kind == FeatureKind::GeneralSurface ||
        kind == FeatureKind::Infill || kind == FeatureKind::SheetForm || kind == FeatureKind::Loft || kind == FeatureKind::MechKeyway ||
        kind == FeatureKind::MechVPulley || kind == FeatureKind::MechGroove || kind == FeatureKind::MechSpline || kind == FeatureKind::MechGear;
}

namespace {

auto displayed_treatment_method(const zima::document::HistoryContainer& value) {
    using Parameters=zima::document::EdgeTreatmentParameters;
    if(value.edge_treatment.calculation_method!=Parameters::CalculationMethod::Automatic)
        return value.edge_treatment.calculation_method;
    return value.feature_kind==zima::document::FeatureKind::Fillet&&
            value.edge_treatment.fillet_mode==Parameters::FilletMode::Linear
        ?Parameters::CalculationMethod::Occt:Parameters::CalculationMethod::Zima;
}

// Mirrors ConstructionPropertiesDialog's readable_reference_kind() so a
// picked position/orientation reference reads the same way in every
// container's placement UI.
QString readable_placement_reference_kind(const std::string& semantic) {
    const auto key = QString::fromStdString(semantic);
    if (key == QStringLiteral("point") || key.contains(QStringLiteral("point")))
        return QObject::tr("Bod");
    if (key.startsWith(QStringLiteral("origin:axis:")))
        return QObject::tr("Osa %1").arg(key.sliced(12).toUpper());
    if (key == QStringLiteral("axis") || key.contains(QStringLiteral("axis")))
        return QObject::tr("Osa");
    if (key.startsWith(QStringLiteral("origin:plane:")))
        return QObject::tr("Rovina %1").arg(key.sliced(13).toUpper());
    if (key == QStringLiteral("plane") || key.contains(QStringLiteral("plane")))
        return QObject::tr("Rovina");
    if (key.contains(QStringLiteral("edge"))) return QObject::tr("Hrana");
    if (key.contains(QStringLiteral("face"))) return QObject::tr("Plocha");
    return QObject::tr("Geometrická reference");
}

QString primitive_properties_title(zima::document::FeatureKind kind) {
    using zima::document::FeatureKind;
    switch (kind) {
        case FeatureKind::Sketch: return QObject::tr("Vlastnosti skici");


        case FeatureKind::TwistedSheet: return QObject::tr("Vlastnosti krouceného plechu");
        case FeatureKind::Block: return QObject::tr("Block properties");
        case FeatureKind::SheetForm: return QObject::tr("Form Properties");
        case FeatureKind::MechKeyway: return QObject::tr("Keyway properties");
        case FeatureKind::MechVPulley: return QObject::tr("V-belt pulley properties");
        case FeatureKind::MechGroove: return QObject::tr("Groove properties");
        case FeatureKind::MechSpline: return QObject::tr("Spline properties");
        case FeatureKind::MechGear: return QObject::tr("Gear properties");
        case FeatureKind::Feature: return QObject::tr("Vlastnosti prvku");
        case FeatureKind::Extrusion: return QObject::tr("Vlastnosti tažení");
        case FeatureKind::Revolution: return QObject::tr("Vlastnosti rotace");
        case FeatureKind::Sweep3D: return QObject::tr("Vlastnosti 3D tažení");
        case FeatureKind::ImportedStep:
            return QObject::tr("Vlastnosti importované geometrie");
        case FeatureKind::Fillet: return QObject::tr("Vlastnosti zaoblení");
        case FeatureKind::Chamfer: return QObject::tr("Vlastnosti sražení");
        case FeatureKind::Shell: return QObject::tr("Vlastnosti Shellu");
        case FeatureKind::Infill: return QObject::tr("Internal infill");
        case FeatureKind::Hole: return QObject::tr("Vlastnosti otvoru");
        case FeatureKind::Thread: return QObject::tr("Vlastnosti otvoru");
        case FeatureKind::DrillPoint:
            return QObject::tr("Vlastnosti špičky");
    }
    return QObject::tr("Vlastnosti prvku");
}

}  // namespace

PrimitivePropertiesDialog::PrimitivePropertiesDialog(
    const zima::document::HistoryContainer& initial,
    bool edit_mode,
    bool allow_subtract,
    LegacyCommitCallback commit,
    QWidget* parent)
    : PrimitivePropertiesDialog(
          initial, edit_mode, allow_subtract,
          [commit = std::move(commit)](
              zima::document::HistoryContainer value,
              std::vector<std::string>) mutable {
              commit(std::move(value));
          }, parent) {}

PrimitivePropertiesDialog::PrimitivePropertiesDialog(
    const zima::document::HistoryContainer& initial,
    bool edit_mode,
    bool allow_subtract,
    CommitCallback commit,
    QWidget* parent,
    std::vector<AssemblyTarget> assembly_targets,
    std::vector<std::string> selected_targets,
    bool assembly_cut_mode)
    : PropertiesSubWindow(
          initial.feature_kind==zima::document::FeatureKind::MechGear&&
                  initial.mech_gear.kind==zima::document::gear_geometry::Kind::Sprocket
              ? QObject::tr("Sprocket properties") : primitive_properties_title(initial.feature_kind), parent),
      initial_(initial), edit_mode_(edit_mode),
      accepted_target_baseline_(selected_targets), commit_(std::move(commit)) {
    if(initial.extrusion.sheet_cut)set_internal_title(tr("Vlastnosti řezu plechem"));
    else if(initial.revolution.sheet_metal)set_internal_title(tr("Vlastnosti rotačního plechu"));
    else if(initial.feature_kind==zima::document::FeatureKind::Shell&&initial.shell.thickness==0.)
        set_internal_title(tr("Vlastnosti ploch z tělesa"));
    setAttribute(Qt::WA_DeleteOnClose, true);
    const bool wide_edge_treatment=
        initial.feature_kind==zima::document::FeatureKind::Fillet||
        initial.feature_kind==zima::document::FeatureKind::Chamfer;
    // One additional ordinary text-column width keeps the route/object table
    // readable and leaves room for the next explicit treatment attribute.
    setMinimumWidth(wide_edge_treatment?680:340);
    auto* header_form = new QFormLayout;
    name_ = new QLineEdit(QString::fromStdString(initial.name), this);
    const bool treatment = initial.feature_kind == zima::document::FeatureKind::Fillet ||
        initial.feature_kind == zima::document::FeatureKind::Chamfer ||
        initial.feature_kind == zima::document::FeatureKind::Shell;
    if (!treatment) header_form->addRow(tr("Název"), name_);
    else name_->hide();
    // A display mesh has no material to combine. Keep the selector for legacy
    // faceted imports and for repairing a previously saved invalid subtraction.
    const bool visual_figure = initial.feature_kind == zima::document::FeatureKind::ImportedStep &&
        zima::document::figure::embedded(initial.imported_step.source_path) &&
        initial.imported_step.topology.empty() && initial.combine_mode == zima::document::CombineMode::Add;
    if (!visual_figure && !treatment && initial.feature_kind !=
            zima::document::FeatureKind::Thread &&
        initial.feature_kind != zima::document::FeatureKind::DrillPoint &&
        initial.feature_kind != zima::document::FeatureKind::Infill &&
        initial.feature_kind != zima::document::FeatureKind::MechKeyway &&
        initial.feature_kind != zima::document::FeatureKind::MechGroove &&
        initial.feature_kind != zima::document::FeatureKind::MechSpline &&
        initial.feature_kind != zima::document::FeatureKind::MechGear &&
        initial.feature_kind != zima::document::FeatureKind::Block &&
        initial.feature_kind != zima::document::FeatureKind::SheetForm) {
        operation_ = new QComboBox(this);
        if (!assembly_cut_mode) operation_->addItem(tr("Přičíst"), "add");
        if (allow_subtract || assembly_cut_mode) {
            operation_->addItem(tr("Odečíst"), "subtract");
        }
        if (initial.combine_mode == zima::document::CombineMode::Subtract) {
            operation_->setCurrentIndex(operation_->findData("subtract"));
        }
        operation_->hide();
        if (assembly_cut_mode) operation_->setEnabled(false);
    }
    content_layout()->addLayout(header_form);

    // Universal container placement (Umístění kontejneru / Orientace
    // kontejneru) is shown immediately below the name/operation header, in
    // the same position as ConstructionPropertiesDialog's Point/Axis/Plane
    // dialogs, before any shape-specific dimension fields.
    if (uses_container_placement(initial.feature_kind)) {
        auto* placement_parent=static_cast<QWidget*>(this);
        auto* placement_layout=content_layout();
        if(is_sheet_form()) {
            auto* adapter=new QWidget(this);adapter->setObjectName("sheetFormNativePlacementAdapter");
            adapter->hide();placement_parent=adapter;placement_layout=new QVBoxLayout(adapter);
        }
        placement_ = std::make_unique<zima::ui::ContainerPlacementSection>(
            placement_parent, placement_layout,
            /*with_orientation=*/initial.feature_kind!=zima::document::FeatureKind::MechGroove,
            /*position_rows_can_define_rotation=*/initial.feature_kind!=zima::document::FeatureKind::MechGroove,
            zima::ui::numeric_decimal_places(this));
        placement_->initialize_from_references(initial.placement.references,
            [](const std::string& semantic) {
                return readable_placement_reference_kind(semantic);
            });
        placement_->initialize_numeric_values(initial.placement);
        placement_->set_point_circle_plane_policy(initial.feature_kind==zima::document::FeatureKind::Feature &&
            initial.feature.type==zima::document::FeatureType::Point);
        placement_->set_planar_face_capture_policy(
            initial.feature_kind==zima::document::FeatureKind::Thread);
        const bool has_orientation_reference = std::any_of(
            initial.placement.references.begin(), initial.placement.references.end(),
            [](const auto& reference) {
                return reference.orientation_drives_rotation;
            });
        placement_->set_orientation_base_rotation(
            {initial.placement.rotation_x, initial.placement.rotation_y,
             initial.placement.rotation_z}, has_orientation_reference);
        translation_ = placement_->translation_fields();
        rotation_ = placement_->rotation_offset_fields();
        for (auto* input : translation_) input->setObjectName("primitiveTranslation");
        for (auto* input : rotation_) if(input) input->setObjectName("primitiveRotation");
        reference_status_ = placement_->reference_status_label();
        dof_label_ = placement_->dof_label();
        placement_->reference_table()->setObjectName(is_sheet_form()?"sheetFormNativeReferenceAdapter":"primitiveReferenceTable");
        if (placement_->orientation_table() != nullptr) {
            placement_->orientation_table()->setObjectName("primitiveOrientationTable");
        }
        placement_->set_reference_request_callback(
            [this](std::size_t index) {
                if (reference_request_) reference_request_(index);
            });
        placement_->set_changed_callback([this] {
            refresh_hole_step_state();
            // Changing a cylindrical face to Axis in the table does not
            // pass through set_reference(). Initialize before publishing either path.
            if(thread_direction_ && !edit_mode_ && !entering_whole_origin() && !opening_direction_initialized_) {
                if(const auto direction=zima::workspace::opening_entry_direction(values(),sheet_reference_geometry())) {
                    opening_direction_initialized_=true;
                    const QSignalBlocker block(thread_direction_);
                    thread_direction_->setCurrentIndex(*direction==zima::document::ExtrusionDirection::Reverse?1:0);
                }
            }
            notify_preview();
        });
        placement_->set_highlights_changed_callback(
            [this] { if (reference_highlights_changed_) reference_highlights_changed_(); });
        placement_->refresh_reference_table();
        placement_->refresh_orientation_table();
        if(is_sheet_form()) {
            sheet_form_placement_=std::make_shared<SheetFormPlacementSection>(this,content_layout(),initial.placement.references,
                [](const auto& semantic){return readable_placement_reference_kind(semantic);});
            sheet_form_placement_->set_corner(zima::document::stored_sheet_form_definition(initial.sheet_form).corner());
            sheet_form_placement_->request=[this](std::size_t index){if(reference_request_)reference_request_(index);};
            sheet_form_placement_->changed=[this]{notify_preview();};
            sheet_form_placement_->highlights_changed=[this]{if(reference_highlights_changed_)reference_highlights_changed_();};
        }
        placement_->install_dof_label(content_layout());
    }

    if (treatment || is_sheet_form() ||
            initial.feature_kind==zima::document::FeatureKind::DrillPoint) {
        // These body operations have no Origin input. Also prevent the
        // workspace's generic dialog binding from adding the action later.
        setProperty("originSelectionBound", true);
    } else if(initial.feature_kind==zima::document::FeatureKind::MechGroove) {
        // Groove has position-only placement, so the shared section has no
        // orientation row. Keep its ordinary Origin actions below references,
        // in the same position as the other placed feature dialogs.
        auto* row=new QHBoxLayout;
        row->setObjectName("containerPlacementActionRow");
        if(auto* numeric=findChild<QPushButton*>("numericPlacementToggle")) {
            for(auto* previous:findChildren<QLayout*>())
                if(previous->indexOf(numeric)>=0)previous->removeWidget(numeric);
            row->addWidget(numeric);
        }
        row->addWidget(zima::ui::create_origin_selection_button(this));
        zima::ui::equalize_button_row(row);
        content_layout()->insertLayout(
            content_layout()->indexOf(placement_->reference_table())+1,row);
    } else {
        static_cast<void>(ensure_origin_selection_button());
    }
    auto* form = new QFormLayout;

    const auto dimension = [this](double value, const char* object_name,
                                  zima::ui::InputQuantity quantity=zima::ui::InputQuantity::Length) {
        auto* field = new zima::ui::UnitDoubleSpinBox(quantity,this);
        field->setRange(0.001, 1'000'000.0);
        field->set_display_decimals(zima::ui::numeric_decimal_places(this,3));
        field->setSingleStep(1.0);
        field->setObjectName(object_name);
        field->setValue(value);
        return field;
    };
    if (initial.feature_kind == zima::document::FeatureKind::Thread) {
        thread_standard_ = new QComboBox(this);
        thread_standard_->setObjectName("threadStandard");
        thread_standard_->addItem(tr("Hladký otvor"), "plain");
        thread_standard_->addItem(tr("Metrický závit ISO"), "metric");
        thread_standard_->addItem(tr("Whitworth BSW"), "whitworth");
        thread_standard_->addItem(tr("Trubkový G (BSPP)"), "pipe");
        thread_standard_->setCurrentIndex(thread_standard_->findData(
            !initial.thread.enabled ? "plain" : initial.thread.standard ==
                zima::document::ThreadStandard::Metric ? "metric" : initial.thread.standard ==
                zima::document::ThreadStandard::Whitworth ? "whitworth" : "pipe"));
        auto* centre=new QComboBox(this);
        centre->setObjectName("centreHolePreset");
        centre->addItem(tr("Custom dimensions"));
        for(const auto& row:document::centre_holes) {
            const auto group=row.thread?QStringLiteral("M%1 · 60°").arg(row.thread):
                row.angle==60?QStringLiteral("ISO 6411 A · 60°"):QStringLiteral("90°");
            centre->addItem(group+QStringLiteral("   Ø%1 / Ø%2").arg(row.pilot).arg(row.mouth));
            if(initial.thread.chamfer_enabled&&initial.thread.enabled==bool(row.thread)&&
               initial.thread.end_condition_forward==document::EndCondition::Length&&
               initial.hole.drill_point_enabled&&initial.hole.drill_point_angle_degrees==118&&
               (!row.thread||(initial.thread.standard==document::ThreadStandard::Metric&&
                 initial.thread.designation=="M"+std::to_string(row.thread)&&
                 initial.thread.length_end_condition==document::EndCondition::Length&&
                 initial.thread.length_forward==row.thread_length&&
                 initial.thread.profile_diameter==row.pilot))&&
               initial.thread.chamfer_angle_degrees==row.angle&&
               std::abs(initial.thread.chamfer_depth-row.cone_depth())<1.e-7&&
               initial.thread.bore_length==row.depth&&
               initial.thread.nominal_diameter==(row.thread?row.thread:row.pilot))
                centre->setCurrentIndex(centre->count()-1);
        }
        centre->setToolTip(tr("90° and threaded sizes are editable workshop presets."));
        form->addRow(tr("Centre hole"),centre);
        form->addRow(tr("Typ otvoru"), thread_standard_);
        thread_size_ = new QComboBox(this);
        thread_size_->setObjectName("threadSize");
        hole_thread_nominal_diameter_ = dimension(initial.thread.nominal_diameter,
            "threadNominalDiameter");
        auto* size_row = new QWidget(this);
        auto* size_layout = new QHBoxLayout(size_row);
        size_layout->setContentsMargins(0, 0, 0, 0);
        size_layout->addWidget(thread_size_);
        size_layout->addWidget(hole_thread_nominal_diameter_);
        form->addRow(tr("Rozměr"), size_row);
        thread_direction_ = new QComboBox(this);
        thread_direction_->setObjectName("openingDirection");
        thread_direction_->addItem(tr("Dopředu"), "forward");
        thread_direction_->addItem(tr("Obrátit"), "reverse");
        thread_direction_->setCurrentIndex(initial.thread.direction == zima::document::ExtrusionDirection::Reverse ? 1 : 0);
        thread_direction_->hide(); // Keep the existing direction/value signal path.
        auto* swap_direction=new QPushButton(resource_icon("swap-sides"),tr("Prohodit strany"),this);
        swap_direction->setObjectName("openingSwapSides");
        swap_direction->setAutoDefault(false);
        form->addRow(QString{},swap_direction);
        connect(swap_direction,&QPushButton::clicked,this,[this] {
            thread_direction_->setCurrentIndex(thread_direction_->currentIndex()==0?1:0);
        });
        thread_custom_profile_diameter_ = new QCheckBox(tr("Vlastní průměr předvrtání"), this);
        thread_custom_profile_diameter_->setObjectName("threadCustomProfileDiameter");
        thread_custom_profile_diameter_->setChecked(initial.thread.custom_profile_diameter);
        thread_profile_diameter_ = dimension(initial.thread.profile_diameter, "threadProfileDiameter");
        form->addRow(thread_custom_profile_diameter_);
        form->addRow(tr("Průměr předvrtání"), thread_profile_diameter_);
        hole_thread_end_ = new QComboBox(this);
        hole_thread_end_->setObjectName("threadEnd");
        hole_thread_end_->addItem(resource_foreground_icon("extent-length"),tr("Délka"), "length");
        hole_thread_end_->addItem(resource_foreground_icon("extent-up-to"),tr("Až k"), "up_to");
        hole_thread_end_->addItem(resource_foreground_icon("extent-through-all"),tr("Skrz vše"), "through_all");
        hole_thread_end_->setCurrentIndex(hole_thread_end_->findData(
            initial.thread.end_condition_forward == zima::document::EndCondition::UpTo
                ? "up_to" : initial.thread.end_condition_forward == zima::document::EndCondition::ThroughAll
                    ? "through_all" : "length"));
        hole_bore_length_ = dimension(initial.thread.bore_length, "threadBoreLength");
        hole_bore_length_->setToolTip(tr("Hloubka válcové části otvoru od lokálního počátku; špička pokračuje za ní."));
        forward_end_condition_ = hole_thread_end_;
        forward_length_ = hole_bore_length_;
        form->addRow(tr("Zakončení otvoru"), hole_thread_end_);
        form->addRow(tr("Hloubka otvoru"), hole_bore_length_);
        forward_end_target_ = new QLineEdit(this);
        forward_end_target_->setObjectName("threadBoreEndTarget");
        forward_end_target_->setReadOnly(true);
        forward_end_target_->setPlaceholderText(tr("Vyberte rovinu nebo plochu…"));
        if (!initial.thread.end_targets_forward.empty()) forward_end_target_->setText(
            QString::fromStdString(initial.thread.end_targets_forward.front().label));
        forward_end_target_->installEventFilter(this);
        forward_end_target_clear_action_ = new QAction(
            tr("Vymazat referenci"), forward_end_target_);
        forward_end_target_clear_action_->setEnabled(
            !initial.thread.end_targets_forward.empty());
        forward_end_target_->addAction(forward_end_target_clear_action_);
        connect(forward_end_target_clear_action_, &QAction::triggered, this,
            [this] { clear_extrusion_target("forward"); });
        forward_end_targets_button_ = zima::ui::build_reference_inspection_button(
            !initial.thread.end_targets_forward.empty(), false,
            [this](bool) { toggle_extrusion_target_highlight("forward"); });
        forward_end_targets_button_->setParent(this);
        auto* target_row = new QWidget(this);
        auto* target_layout = new QHBoxLayout(target_row);
        target_layout->setContentsMargins(0, 0, 0, 0);
        target_layout->addWidget(forward_end_target_, 1);
        target_layout->addWidget(forward_end_targets_button_);
        form->addRow(tr("Cíl otvoru"), target_row);

        hole_thread_length_ = dimension(initial.thread.length_forward, "threadLengthForward");
        hole_thread_length_->setToolTip(tr("Od lokálního počátku ke konci válce závitu. Sražení délku neposouvá; výběh pokračuje za ní."));
        form->addRow(tr("Délka závitu"), hole_thread_length_);
        reverse_end_condition_ = new QComboBox(this);
        reverse_end_condition_->setObjectName("threadLengthEnd");
        reverse_end_condition_->addItem(resource_foreground_icon("extent-length"),tr("Délka"),"length");
        reverse_end_condition_->addItem(resource_foreground_icon("extent-up-to"),tr("Až k"),"up_to");
        reverse_end_condition_->setCurrentIndex(initial.thread.length_end_condition ==
            zima::document::EndCondition::UpTo ? 1 : 0);
        form->addRow(tr("Zakončení závitu"),reverse_end_condition_);
        reverse_end_target_=new QLineEdit(this);
        reverse_end_target_->setObjectName("threadLengthEndTarget");
        reverse_end_target_->setReadOnly(true);
        reverse_end_target_->setPlaceholderText(tr("Vyberte cílovou rovinu závitu…"));
        if (!initial.thread.length_end_targets.empty()) reverse_end_target_->setText(
            QString::fromStdString(initial.thread.length_end_targets.front().label));
        reverse_end_target_->installEventFilter(this);
        reverse_end_target_clear_action_=new QAction(tr("Vymazat referenci"),reverse_end_target_);
        reverse_end_target_->addAction(reverse_end_target_clear_action_);
        connect(reverse_end_target_clear_action_,&QAction::triggered,this,
            [this] { clear_extrusion_target("reverse"); });
        reverse_end_targets_button_=zima::ui::build_reference_inspection_button(
            !initial.thread.length_end_targets.empty(),false,
            [this](bool) { toggle_extrusion_target_highlight("reverse"); });
        auto* thread_target_row=new QWidget(this);
        auto* thread_target_layout=new QHBoxLayout(thread_target_row);
        thread_target_layout->setContentsMargins(0,0,0,0);
        thread_target_layout->addWidget(reverse_end_target_,1);
        thread_target_layout->addWidget(reverse_end_targets_button_);
        form->addRow(tr("Cíl závitu"),thread_target_row);

        thread_chamfer_enabled_ = new QCheckBox(tr("Sražení"), this);
        thread_chamfer_enabled_->setObjectName("threadChamferEnabled");
        thread_chamfer_enabled_->setChecked(initial.thread.chamfer_enabled);
        hole_entrance_chamfer_ = dimension(initial.thread.chamfer_depth, "threadChamferDepth");
        thread_chamfer_angle_ = dimension(initial.thread.chamfer_angle_degrees, "threadChamferAngle",zima::ui::InputQuantity::Angle);
        thread_chamfer_angle_->setRange(1.0, 179.0);
        form->addRow(thread_chamfer_enabled_);
        form->addRow(tr("Osová hloubka sražení"), hole_entrance_chamfer_);
        form->addRow(tr("Vrcholový úhel sražení"), thread_chamfer_angle_);
        hole_drill_point_ = new QCheckBox(tr("Špička"), this);
        hole_drill_point_->setObjectName("threadDrillPoint");
        hole_drill_point_->setChecked(initial.hole.drill_point_enabled);
        hole_drill_angle_ = dimension(initial.hole.drill_point_angle_degrees, "threadDrillPointAngle",zima::ui::InputQuantity::Angle);
        hole_drill_angle_->setRange(1.0, 179.0);
        form->addRow(hole_drill_point_);
        form->addRow(tr("Vrcholový úhel špičky"), hole_drill_angle_);
        thread_runout_factor_ = dimension(std::max(0.001, initial.thread.runout_pitch_factor), "threadRunoutPitchFactor",zima::ui::InputQuantity::Scalar);
        thread_runout_factor_->setRange(0.0, 100.0);
        thread_runout_factor_->setValue(initial.thread.runout_pitch_factor);
        thread_runout_factor_->setSuffix(QStringLiteral(" × P"));
        form->addRow(tr("Výběh za délkou závitu"), thread_runout_factor_);
        hole_left_hand_ = new QCheckBox(tr("Levý závit"), this);
        hole_left_hand_->setChecked(initial.thread.left_hand);
        hole_left_hand_->setObjectName("threadLeftHand");
        form->addRow(hole_left_hand_);
        thread_modeled_ = new QCheckBox(tr("Skutečná geometrie závitu"), this);
        thread_modeled_->setObjectName("threadModeled");
        thread_modeled_->setChecked(initial.thread.modeled);
        form->addRow(thread_modeled_);
        const auto populate_sizes = [this, designation=initial.thread.designation] {
            // Adding the first row emits currentIndexChanged before its numeric
            // catalog data exist. Publish only the fully populated selection.
            const QSignalBlocker sizes_blocker(thread_size_);
            const auto standard=thread_standard_->currentData().toString();
            // Plain bores have no catalog. Keep the last threaded selection so
            // a round trip preserves its designation and pitch.
            if (standard == "plain") return;
            const auto selected_designation = thread_size_->currentIndex() >= 0
                ? thread_size_->currentData().toString()
                : QString::fromStdString(designation);
            thread_size_->clear();
            for (const auto& size : load_thread_catalog(standard)) {
                thread_size_->addItem(size.designation,size.designation);
                const int row=thread_size_->count()-1;
                thread_size_->setItemData(row,size.nominal_diameter,Qt::UserRole+1);
                thread_size_->setItemData(row,size.pitch,Qt::UserRole+2);
                thread_size_->setItemData(row,size.internal_root_diameter,
                    Qt::UserRole+3);
                thread_size_->setItemData(row,size.external_root_diameter,
                    Qt::UserRole+4);
                if (size.preferred) {
                    auto font=thread_size_->itemData(row,Qt::FontRole).value<QFont>();
                    font.setBold(true);
                    thread_size_->setItemData(row,font,Qt::FontRole);
                }
            }
            int selected=thread_size_->findData(selected_designation);
            if (selected<0) {
                double best=std::numeric_limits<double>::infinity();
                for (int row=0;row<thread_size_->count();++row) {
                    const double difference=std::abs(thread_size_->itemData(
                        row,Qt::UserRole+1).toDouble()-hole_thread_nominal_diameter_->value());
                    if (difference<best) { best=difference; selected=row; }
                }
            }
            thread_size_->setCurrentIndex(std::max(0,selected));
        };

        const auto refresh = [this, form, target_row, thread_target_row] {
            const bool threaded = thread_standard_->currentData() != "plain";
            thread_size_->setVisible(threaded);
            hole_thread_nominal_diameter_->setVisible(!threaded);
            for (auto* field : std::initializer_list<QWidget*>{thread_custom_profile_diameter_,
                    thread_profile_diameter_, hole_thread_length_, thread_runout_factor_, hole_left_hand_, thread_modeled_})
                form->setRowVisible(field, threaded);
            const bool thread_up_to=reverse_end_condition_->currentData()=="up_to";
            form->setRowVisible(reverse_end_condition_,threaded);
            form->setRowVisible(hole_thread_length_,threaded && !thread_up_to);
            form->setRowVisible(thread_runout_factor_,threaded && !thread_up_to);
            form->setRowVisible(thread_target_row,threaded && thread_up_to);
            thread_profile_diameter_->setEnabled(thread_custom_profile_diameter_->isChecked());
            form->setRowVisible(hole_bore_length_, hole_thread_end_->currentData() == "length");
            form->setRowVisible(target_row, hole_thread_end_->currentData() == "up_to");
            const bool blind = hole_thread_end_->currentData() == "length";
            if (!blind) {
                const QSignalBlocker blocked(hole_drill_point_);
                hole_drill_point_->setChecked(false);
            }
            hole_drill_point_->setEnabled(blind);
            hole_drill_angle_->setEnabled(blind && hole_drill_point_->isChecked());
            hole_entrance_chamfer_->setEnabled(thread_chamfer_enabled_->isChecked());
            thread_chamfer_angle_->setEnabled(thread_chamfer_enabled_->isChecked());
            notify_preview();
        };
        const auto apply_size = [this, refresh](int) {
            if (thread_standard_->currentData() != "plain" && thread_size_->currentIndex() >= 0) {
                const QSignalBlocker nominal_blocker(hole_thread_nominal_diameter_);
                const QSignalBlocker profile_blocker(thread_profile_diameter_);
                const QSignalBlocker bore_blocker(hole_bore_length_);
                auto pending=values();
                const auto standard=thread_standard_->currentData().toString();
                const auto& catalog=zima::document::thread_catalog(standard.toStdString());
                const auto designation=thread_size_->currentData().toString().toStdString();
                const auto selected=std::ranges::find(catalog,designation,&zima::document::ThreadCatalogSize::designation);
                if(selected!=catalog.end()) {
                    zima::document::select_opening_thread_size(pending,pending.thread.standard,*selected);
                    hole_thread_nominal_diameter_->setValue(pending.thread.nominal_diameter);
                    thread_profile_diameter_->setValue(pending.thread.profile_diameter);
                    hole_bore_length_->setValue(pending.thread.bore_length);
                }
            }
            refresh();
        };
        populate_sizes();
        connect(thread_standard_, &QComboBox::currentIndexChanged, this,
            [this, populate_sizes, apply_size](int) {
                if (thread_standard_->currentData()=="plain" && active_end_target_side_=="reverse") {
                    finish_extrusion_target_entry();
                    if (extrusion_target_cancel_) extrusion_target_cancel_();
                }
                populate_sizes(); apply_size(0);
            });
        connect(thread_size_, &QComboBox::currentIndexChanged, this, apply_size);
        connect(thread_custom_profile_diameter_, &QCheckBox::toggled, this,
            [apply_size](bool) { apply_size(0); });
        connect(hole_thread_end_, &QComboBox::currentIndexChanged, this,
            [this, refresh](int) {
                if (hole_thread_end_->currentData() != "up_to") {
                    finish_extrusion_target_entry();
                    if (extrusion_target_cancel_) extrusion_target_cancel_();
                }
                refresh();
                if (hole_thread_end_->currentData() == "up_to") request_extrusion_target("forward");
            });
        connect(reverse_end_condition_,&QComboBox::currentIndexChanged,this,
            [this,refresh](int) {
                finish_extrusion_target_entry();
                if (extrusion_target_cancel_) extrusion_target_cancel_();
                refresh();
                if (reverse_end_condition_->currentData()=="up_to")
                    request_extrusion_target("reverse");
            });
        for (auto* check : {thread_chamfer_enabled_, hole_drill_point_, hole_left_hand_, thread_modeled_})
            connect(check, &QCheckBox::toggled, this, [refresh](bool) { refresh(); });
        for (auto* field : {hole_thread_nominal_diameter_, thread_profile_diameter_,
                hole_bore_length_, hole_thread_length_, hole_entrance_chamfer_,
                thread_chamfer_angle_, hole_drill_angle_, thread_runout_factor_})
            connect(field, &QDoubleSpinBox::valueChanged, this, [this](double) { notify_preview(); });
        thread_direction_->setObjectName("openingDirection");
        connect(thread_direction_, &QComboBox::currentIndexChanged, this, [this](int) {
            opening_direction_initialized_=true;
            notify_preview();
        });
        // A preset describes the current dimensions only until they are edited.
        const auto custom=[centre]{centre->setCurrentIndex(0);};
        for(auto* field:{hole_thread_nominal_diameter_,thread_profile_diameter_,hole_bore_length_,
                         hole_thread_length_,hole_entrance_chamfer_,thread_chamfer_angle_,hole_drill_angle_})
            connect(field,&QDoubleSpinBox::valueChanged,centre,custom);
        for(auto* field:{thread_standard_,thread_size_,hole_thread_end_,reverse_end_condition_})
            connect(field,&QComboBox::currentIndexChanged,centre,custom);
        for(auto* field:{thread_custom_profile_diameter_,thread_chamfer_enabled_,hole_drill_point_})
            connect(field,&QCheckBox::toggled,centre,custom);
        connect(centre,&QComboBox::activated,this,[this,centre,refresh](int index){
            if(index<=0)return;
            const auto& row=document::centre_holes[index-1];
            auto draft=initial_;
            document::set_centre_hole(draft,row);
            const auto& t=draft.thread;
            thread_standard_->setCurrentIndex(thread_standard_->findData(t.enabled?"metric":"plain"));
            hole_thread_end_->setCurrentIndex(0);
            reverse_end_condition_->setCurrentIndex(0);
            thread_custom_profile_diameter_->setChecked(t.enabled);
            if(t.enabled) {
                thread_size_->setCurrentIndex(thread_size_->findData(QString::fromStdString(t.designation)));
                thread_profile_diameter_->setValue(t.profile_diameter);
                hole_thread_length_->setValue(t.length_forward);
            } else hole_thread_nominal_diameter_->setValue(t.nominal_diameter);
            hole_bore_length_->setValue(t.bore_length);
            hole_drill_point_->setChecked(true);
            hole_drill_angle_->setValue(118);
            thread_chamfer_enabled_->setChecked(true);
            thread_chamfer_angle_->setValue(t.chamfer_angle_degrees);
            hole_entrance_chamfer_->setValue(t.chamfer_depth);
            centre->setCurrentIndex(index);
            refresh();
        });
        refresh();
    } else if (initial.feature_kind == zima::document::FeatureKind::DrillPoint) {
        drill_point_angle_ = dimension(
            initial.drill_point.included_angle_degrees,
            "drillPointIncludedAngle",zima::ui::InputQuantity::Angle);
        drill_point_angle_->setRange(1.0, 179.0);
        form->addRow(tr("Vrcholový úhel"), drill_point_angle_);
        auto* faces_label = new QLabel(tr("Dna kruhových otvorů"), this);
        auto label_font = faces_label->font();
        label_font.setBold(true);
        faces_label->setFont(label_font);
        form->addRow(faces_label);
        drill_point_face_list_ = new QTableWidget(0,2,this);
        drill_point_face_list_->setHorizontalHeaderLabels({QString{},tr("Reference")});
        style_reference_table(drill_point_face_list_,0,1);
        drill_point_face_list_->setObjectName("drillPointFaces");
        drill_point_face_list_->setMinimumHeight(120);
        drill_point_face_list_->viewport()->installEventFilter(this);

        connect(drill_point_face_list_, &QTableWidget::cellPressed, this,
            [this](int row, int column) {
                if(column!=1 && !(column==0 && row==drill_point_face_list_->rowCount()-1))return;
                if (request_drill_point_face_selection_)
                    request_drill_point_face_selection_();
            });
        connect(drill_point_angle_,
            qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this] { notify_preview(); });
        set_drill_point_faces(initial.drill_point.bottom_faces);
    } else if (initial.feature_kind == zima::document::FeatureKind::Hole) {
        hole_type_ = new QComboBox(this);
        hole_type_->setObjectName("holeType");
        hole_type_->addItem(tr("Hladký otvor"), "plain");
        hole_type_->addItem(tr("Metrický závit"), "metric");
        hole_type_->addItem(tr("Trubkový závit"), "pipe");
        hole_type_->addItem(tr("Whitworthův závit"), "whitworth");
        const char* type = initial.hole.type == zima::document::HoleType::MetricThread
            ? "metric" : initial.hole.type == zima::document::HoleType::PipeThread
            ? "pipe" : initial.hole.type == zima::document::HoleType::WhitworthThread
            ? "whitworth" : "plain";
        hole_type_->setCurrentIndex(hole_type_->findData(type));
        form->addRow(tr("Typ otvoru"), hole_type_);
        form->addRow(new QLabel(tr("Vstup / sražení"), this));
        hole_entrance_chamfer_ = dimension(
            std::max(0.001, initial.hole.entrance_chamfer), "holeEntranceChamfer");
        hole_entrance_chamfer_->setRange(0.0, 1'000'000.0);
        hole_entrance_chamfer_->setValue(initial.hole.entrance_chamfer);
        form->addRow(tr("Sražení"), hole_entrance_chamfer_);
        form->addRow(new QLabel(tr("Válcová část"), this));
        hole_diameter_ = dimension(initial.hole.diameter, "holeDiameter");
        form->addRow(tr("Průměr"), hole_diameter_);
        hole_bore_end_ = new QComboBox(this);
        hole_bore_end_->setObjectName("holeBoreEnd");
        hole_bore_end_->addItem(resource_foreground_icon("extent-length"),tr("Délka"), "length");
        hole_bore_end_->addItem(resource_foreground_icon("extent-up-to"),tr("Až k"), "up_to");
        hole_bore_end_->addItem(resource_foreground_icon("extent-through-all"),tr("Skrz vše"), "through_all");
        hole_bore_end_->setCurrentIndex(hole_bore_end_->findData(
            initial.hole.bore_end_condition == zima::document::EndCondition::UpTo
                ? "up_to" : initial.hole.bore_end_condition ==
                    zima::document::EndCondition::ThroughAll ? "through_all" : "length"));
        hole_bore_length_ = dimension(initial.hole.bore_length, "holeBoreLength");
        form->addRow(tr("Ukončení otvoru"), hole_bore_end_);
        form->addRow(tr("Délka otvoru"), hole_bore_length_);
        forward_end_target_ = new QLineEdit(this);
        forward_end_target_->setObjectName("holeBoreEndTarget");
        forward_end_target_->setReadOnly(true);
        forward_end_target_->setPlaceholderText(
            tr("Vyberte rovinu nebo plochu…"));
        if (!initial.hole.bore_end_targets.empty()) {
            forward_end_target_->setText(QString::fromStdString(
                initial.hole.bore_end_targets.front().label));
        }
        forward_end_target_->installEventFilter(this);
        forward_end_target_clear_action_ = new QAction(
            tr("Vymazat referenci"), forward_end_target_);
        forward_end_target_clear_action_->setEnabled(
            !initial.hole.bore_end_targets.empty());
        forward_end_target_->addAction(forward_end_target_clear_action_);
        connect(forward_end_target_clear_action_, &QAction::triggered, this,
            [this] { clear_extrusion_target("forward"); });
        forward_end_targets_button_ =
            zima::ui::build_reference_inspection_button(
                !initial.hole.bore_end_targets.empty(), false,
                [this](bool) { toggle_extrusion_target_highlight("forward"); });
        forward_end_targets_button_->setParent(this);
        auto* hole_target_row = new QWidget(this);
        auto* hole_target_layout = new QHBoxLayout(hole_target_row);
        hole_target_layout->setContentsMargins(0, 0, 0, 0);
        hole_target_layout->addWidget(forward_end_target_, 1);
        hole_target_layout->addWidget(forward_end_targets_button_);
        form->addRow(tr("Cíl otvoru"), hole_target_row);
        hole_drill_point_ = new QCheckBox(tr("Vrtaná špička"), this);
        hole_drill_point_->setChecked(initial.hole.drill_point_enabled);
        hole_drill_angle_ = dimension(initial.hole.drill_point_angle_degrees,
            "holeDrillPointAngle",zima::ui::InputQuantity::Angle);
        form->addRow(hole_drill_point_);
        form->addRow(tr("Úhel špičky"), hole_drill_angle_);
        hole_exit_chamfer_enabled_ = new QCheckBox(
            tr("Srazit konec otvoru"), this);
        hole_exit_chamfer_enabled_->setObjectName("holeExitChamferEnabled");
        hole_exit_chamfer_enabled_->setChecked(
            initial.hole.exit_chamfer_enabled);
        hole_exit_chamfer_ = dimension(
            std::max(0.001, initial.hole.exit_chamfer), "holeExitChamfer");
        hole_exit_chamfer_->setRange(0.0, 1'000'000.0);
        hole_exit_chamfer_->setValue(initial.hole.exit_chamfer);
        form->addRow(hole_exit_chamfer_enabled_);
        form->addRow(tr("Sražení konce"), hole_exit_chamfer_);
        hole_thread_enabled_ = new QCheckBox(tr("Závit"), this);
        hole_thread_enabled_->setChecked(initial.hole.thread_enabled);
        hole_thread_nominal_diameter_ = dimension(
            initial.hole.thread_nominal_diameter, "holeThreadDiameter");
        hole_thread_pitch_ = dimension(initial.hole.thread_pitch, "holeThreadPitch");
        hole_thread_end_ = new QComboBox(this);
        hole_thread_end_->setObjectName("holeThreadEnd");
        hole_thread_end_->addItem(resource_foreground_icon("extent-length"),tr("Délka"), "length");
        hole_thread_end_->addItem(resource_foreground_icon("extent-up-to"),tr("Až k"), "up_to");
        hole_thread_end_->addItem(resource_foreground_icon("extent-through-all"),tr("Skrz válcovou část"), "through_all");
        hole_thread_end_->setCurrentIndex(hole_thread_end_->findData(
            initial.hole.thread_end_condition == zima::document::EndCondition::UpTo
                ? "up_to" : initial.hole.thread_end_condition ==
                    zima::document::EndCondition::ThroughAll ? "through_all" : "length"));
        hole_thread_length_ = dimension(initial.hole.thread_length, "holeThreadLength");
        hole_left_hand_ = new QCheckBox(tr("Levý závit"), this);
        hole_left_hand_->setChecked(initial.hole.left_hand_thread);
        hole_left_hand_->setObjectName("threadLeftHand");
        thread_modeled_ = new QCheckBox(tr("Skutečná geometrie závitu"), this);
        thread_modeled_->setObjectName("threadModeled");
        thread_modeled_->setChecked(initial.hole.thread_modeled);
        form->addRow(hole_thread_enabled_);
        form->addRow(tr("Jmenovitý průměr"), hole_thread_nominal_diameter_);
        form->addRow(tr("Stoupání"), hole_thread_pitch_);
        form->addRow(tr("Ukončení závitu"), hole_thread_end_);
        form->addRow(tr("Délka závitu"), hole_thread_length_);
        form->addRow(hole_left_hand_);
        form->addRow(thread_modeled_);
        const auto refresh_hole = [this] {
            const bool threaded = hole_thread_enabled_->isChecked() ||
                hole_type_->currentData() != "plain";
            hole_thread_enabled_->setChecked(threaded);
            for (auto* field : {hole_thread_nominal_diameter_, hole_thread_pitch_,
                                hole_thread_length_}) field->setEnabled(threaded);
            hole_thread_end_->setEnabled(threaded);
            hole_left_hand_->setEnabled(threaded);
            thread_modeled_->setEnabled(threaded);
            hole_drill_angle_->setEnabled(hole_drill_point_->isChecked());
            hole_exit_chamfer_enabled_->setEnabled(
                !hole_drill_point_->isChecked());
            hole_exit_chamfer_->setEnabled(
                !hole_drill_point_->isChecked() &&
                hole_exit_chamfer_enabled_->isChecked());
            const bool length = hole_bore_end_->currentData() == "length";
            const bool up_to = hole_bore_end_->currentData() == "up_to";
            hole_bore_length_->setVisible(length);
            forward_end_target_->setVisible(up_to);
            forward_end_targets_button_->setVisible(up_to);
            notify_preview();
        };
        connect(hole_type_, &QComboBox::currentIndexChanged, this,
            [refresh_hole](int) { refresh_hole(); });
        connect(hole_thread_enabled_, &QCheckBox::toggled, this,
            [refresh_hole](bool) { refresh_hole(); });
        connect(thread_modeled_, &QCheckBox::toggled, this,
            [refresh_hole](bool) { refresh_hole(); });
        connect(hole_drill_point_, &QCheckBox::toggled, this,
            [refresh_hole](bool) { refresh_hole(); });
        connect(hole_exit_chamfer_enabled_, &QCheckBox::toggled, this,
            [refresh_hole](bool) { refresh_hole(); });
        connect(hole_bore_end_, &QComboBox::currentIndexChanged, this,
            [this, refresh_hole](int) {
                refresh_hole();
                if (hole_bore_end_->currentData() == "up_to") {
                    request_extrusion_target("forward");
                } else if (forward_end_target_pick_active_) {
                    finish_extrusion_target_entry();
                    if (extrusion_target_cancel_) extrusion_target_cancel_();
                }
            });
        refresh_hole();
    } else if (initial.feature_kind == zima::document::FeatureKind::TwistedSheet) {
        content_layout()->addWidget(sheet_anchor::make_row(this,"twistedSheet",[this](int position) {
            sheet_anchor::select(*this,position,placement_->combined_references(3),sheet_reference_geometry());
            lock_sheet_attachment_fields();
        }));
        width_ = dimension(initial.twisted_sheet.width, "twistedSheetWidth");
        length_ = dimension(initial.twisted_sheet.length, "twistedSheetLength");
        radius_ = dimension(initial.twisted_sheet.angle_degrees, "twistedSheetAngle",zima::ui::InputQuantity::Angle);
        radius_->setRange(0.001, 36000.0);
        height_ = dimension(initial.twisted_sheet.thickness, "twistedSheetThickness");
        twist_developed_correction_=dimension(
            initial.twisted_sheet.developed_length_correction,
            "twistedSheetDevelopedLengthCorrection");
        twist_developed_correction_->setRange(-1'000'000.0,1'000'000.0);
        twist_developed_correction_->setValue(
            initial.twisted_sheet.developed_length_correction);
        twist_developed_length_=new QLabel(this);
        twist_developed_length_->setObjectName("twistedSheetDevelopedLength");
        twist_direction_ = new QComboBox(this);
        twist_direction_->setObjectName("twistedSheetDirection");
        twist_direction_->addItem(resource_foreground_icon("rotation-clockwise"), tr("Doprava"), false);
        twist_direction_->addItem(resource_foreground_icon("rotation-counterclockwise"), tr("Doleva"), true);
        twist_direction_->setCurrentIndex(initial.twisted_sheet.reverse ? 1 : 0);
        form->addRow(tr("Šířka"), width_);
        form->addRow(tr("Délka kroucení"), length_);
        form->addRow(tr("Úhel kroucení"), radius_);
        form->addRow(tr("Směr kroucení"), twist_direction_);
        form->addRow(tr("Tloušťka"), height_);
        form->addRow(tr("Korekce rozvinu"),twist_developed_correction_);
        form->addRow(tr("Výsledná délka rozvinu"),twist_developed_length_);
        const auto update_development=[this] {
            auto parameters=initial_.twisted_sheet;
            parameters.width=width_->value();parameters.length=length_->value();
            parameters.angle_degrees=radius_->value();
            parameters.developed_length_correction=twist_developed_correction_->value();
            try {
                const auto unit=zima::ui::document_unit(this,"Length","mm");
                twist_developed_length_->setText(locale().toString(
                    zima::document::twisted_sheet_developed_length(parameters)/zima::document::length_unit_mm(unit.toStdString()),
                    'f',zima::ui::numeric_decimal_places(this,3))+QStringLiteral(" ")+unit);
            } catch(...) {twist_developed_length_->setText(QStringLiteral("—"));}
        };
        for(auto* field:{width_,length_,radius_,height_,twist_developed_correction_})
            connect(field,qOverload<double>(&QDoubleSpinBox::valueChanged),this,
                [this](double){notify_preview();});
        for(auto* field:{width_,length_,radius_,twist_developed_correction_})
            connect(field,qOverload<double>(&QDoubleSpinBox::valueChanged),this,
                [update_development](double){update_development();});
        update_development();
        connect(twist_direction_,&QComboBox::currentIndexChanged,this,
            [this](int){notify_preview();});
        lock_sheet_attachment_fields();
    } else if(initial.feature_kind==zima::document::FeatureKind::Block) {
        setObjectName("partBlockPropertiesDialog");
        if(initial.block) {
            auto* link=new QCheckBox(tr("Keep link to source Part"),this);
            link->setObjectName("blockLink");
            link->setChecked(initial.block->linked);
            link->setEnabled(!edit_mode_||initial.block->linked);
            link->setToolTip(QString::fromStdString(initial.block->source_path));
            form->addRow(link);
        }
    } else if (initial.feature_kind == zima::document::FeatureKind::MechGear) {
        setObjectName("mechGearPropertiesDialog");
        mech_gear_panel_=new MechGearParameterPanel(initial,this);
        form->addRow(mech_gear_panel_);
        mech_gear_panel_->changed=[this]{notify_preview();};
    } else if (initial.feature_kind == zima::document::FeatureKind::Feature ||
               initial.feature_kind == zima::document::FeatureKind::MechSpline) {
        setObjectName("featurePropertiesDialog");
        name_->setObjectName("featureName");
        feature_automatic_name_=initial.feature.automatic_name;
        feature_panel_=new FeatureParameterPanel(this,initial.feature);
        if(initial.feature_kind==zima::document::FeatureKind::MechSpline) {
            setObjectName("mechSplinePropertiesDialog");
            mech_spline_panel_=new MechSplineParameterPanel(initial.mech_spline,this,edit_mode);
            form->addRow(mech_spline_panel_);
            mech_spline_panel_->changed=[this]{notify_preview();};
            feature_panel_->set_spline_tool_extents();
        }
        // Surplus height belongs below ordinary Feature fields.  Only a
        // genuinely visible multi-target limit table benefits from a growing
        // viewport; the fixed three-row placement table does not.
        setProperty("expandBottomTable",feature_panel_->active_limit_tables());
        feature_panel_->on_work_plane_reference([this] {
            if(reference_request_)reference_request_(0);
        });
        if(assembly_cut_mode)feature_panel_->set_assembly_context();
        if(initial.feature_kind!=zima::document::FeatureKind::MechSpline)
            header_form->insertRow(0,tr("Typ prvku"),feature_panel_->type_row());
        feature_panel_->set_subtract(initial.combine_mode==zima::document::CombineMode::Subtract);
        auto* feature_scroll=new QScrollArea(this);
        feature_scroll->setObjectName("featureParametersScroll");
        feature_scroll->setFrameShape(QFrame::NoFrame);
        feature_scroll->setWidgetResizable(true);
        feature_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        feature_scroll->setWidget(feature_panel_);
        form->addRow(feature_scroll);
        const auto fit_feature_controls=[this,feature_scroll] {
            // A compact datum may become a full modeling Feature at any time.
            // Keep natural row sizes and scroll only the variable parameter area
            // when the parent View cannot accommodate the complete form.
            const bool visible=feature_panel_->type_control()->currentIndex()!=0;
            feature_scroll->setVisible(visible);
            for(auto* group:feature_panel_->findChildren<QGroupBox*>()) {
                group->setMinimumHeight(0);
                if(group->layout()){group->layout()->invalidate();group->layout()->activate();}
                group->setMinimumHeight(group->sizeHint().height());
                group->updateGeometry();
            }
            feature_panel_->setMinimumHeight(0);
            feature_panel_->layout()->invalidate();
            const int natural=feature_panel_->layout()->sizeHint().height();
            feature_panel_->setMinimumHeight(natural);
            feature_panel_->setMinimumWidth(0);
            const int natural_width=feature_panel_->layout()->minimumSize().width();
            feature_panel_->setMinimumWidth(natural_width);
            const int available_width=parentWidget()?parentWidget()->width()-20:1400;
            feature_scroll->setMinimumWidth(visible?std::min(natural_width+style()->pixelMetric(QStyle::PM_ScrollBarExtent),
                std::max(180,available_width-60)):0);
            feature_scroll->setMinimumHeight(visible?std::min(180,natural+4):0);
            feature_scroll->setMaximumHeight(visible?(feature_panel_->active_limit_tables()?QWIDGETSIZE_MAX:natural+4):0);
            if(layout())layout()->activate();
            if(isVisible()) {
                // Match the full height cap used by PropertiesSubWindow on disclosure.
                const int available=parentWidget()?parentWidget()->height():1000;
                // The shared outer scroll area's minimum hint excludes most
                // form content. Measure the complete natural form instead;
                // subtracting this inner viewport from minimumSizeHint() used
                // to discard the header and placement rows from the height.
                feature_scroll->setMinimumHeight(visible?natural+4:0);
                content_layout()->invalidate();content_layout()->activate();
                if(layout()){layout()->invalidate();layout()->activate();}
                const int desired=sizeHint().height();
                if(visible&&desired>available) {
                    feature_scroll->setMinimumHeight(std::max(std::min(180,natural+4),
                        natural+4-(desired-available)));
                    content_layout()->invalidate();content_layout()->activate();
                    if(layout()){layout()->invalidate();layout()->activate();}
                }
                const auto margins=layout()->contentsMargins();
                const int desired_width=content_layout()->minimumSize().width()+margins.left()+margins.right()+
                    style()->pixelMetric(QStyle::PM_ScrollBarExtent);
                resize(std::min(available_width,std::max({width(),minimumSizeHint().width(),desired_width})),
                    std::min(available,sizeHint().height()));
            }
        };
        connect(feature_panel_->type_control(),&QComboBox::currentIndexChanged,this,
            [this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);});
        if(auto* numeric=findChild<QPushButton*>("numericPlacementToggle"))
            connect(numeric,&QPushButton::toggled,this,
                [this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);});
        // Side operation changes add/remove rows (notably Extrusion draft).
        // Refit the same natural-height layout used by Feature type changes;
        // otherwise its cached viewport height can clip the Up To eye.
        for(std::size_t side=0;side<2;++side) {
            connect(feature_panel_->findChild<QComboBox*>(QString("featureSideMode%1").arg(side)),
                &QComboBox::currentIndexChanged,this,
                [this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);});
            connect(feature_panel_->findChild<QComboBox*>(QString("featureSideEnd%1").arg(side)),
                &QComboBox::currentIndexChanged,this,
                [this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);});
        }
        connect(feature_panel_->findChild<QCheckBox*>("featureSymmetric"),&QCheckBox::toggled,this,
            [this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);});
        fit_feature_on_show_=fit_feature_controls;
        feature_panel_->projection_panel()->layout_changed=[this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);};
        feature_panel_->wrapping_panel()->layout_changed=[this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);};
        feature_panel_->on_preview_notice_changed([this,fit_feature_controls]{QTimer::singleShot(0,this,fit_feature_controls);});
        profile_plane_=feature_panel_->plane_control();
        feature_axis_direction_=feature_panel_->axis_direction_control();
        profile_plane_offset_=feature_panel_->offset_control();
        thin_thickness_=feature_panel_->thickness_control();
        own_sketch_button_=feature_panel_->sketch_button();
        connect(own_sketch_button_,&QPushButton::clicked,this,[this] {
            const auto open=[this] {
                auto pending=values();
                if(property("retainForSketchEditing").toBool())hide();else accept();
                if(edit_sketch_)edit_sketch_(std::move(pending));
            };
            if(!feature_panel_->parameters().linked_sketch){open();return;}
            auto* confirmation=new ProfileDetachDialog(parentWidget());
            setEnabled(false);
            connect(confirmation,&QDialog::finished,this,[this](int){setEnabled(true);});
            connect(confirmation,&QDialog::accepted,this,[this,open] {
                feature_panel_->profile_input()->end_inspection();
                feature_panel_->set_linked_sketch({},{});set_commit_required(true);
                QTimer::singleShot(0,this,open);
            });
            connect(this,&QDialog::finished,confirmation,&QDialog::reject);
            confirmation->show();confirmation->raise();
        });
        for(std::size_t side=0;side<2;++side) {
            auto* target=feature_panel_->target_control(side);
            target->setPlaceholderText(initial.feature.sides[side].operation==zima::document::FeatureSideOperation::Extrusion?tr("Vyberte bod předchozí skici, rovinu nebo původní plochu."):tr("Reference"));
            (side==0?forward_end_target_:reverse_end_target_)=target;
            target->installEventFilter(this);
            const auto& targets=initial.feature.sides[side].targets;
            if(!targets.empty())target->setText(QString::fromStdString(targets.front().label));
            const std::string key=side==0?"forward":"reverse";
            auto* clear=new QAction(tr("Vymazat referenci"),target);
            target->addAction(clear);clear->setEnabled(!targets.empty());
            (side==0?forward_end_target_clear_action_:reverse_end_target_clear_action_)=clear;
            connect(clear,&QAction::triggered,this,[this,key]{clear_extrusion_target(key);});
            auto* eye=zima::ui::build_reference_inspection_button(!targets.empty(),false,
                [this,key](bool){toggle_extrusion_target_highlight(key);});
            (side==0?forward_end_targets_button_:reverse_end_targets_button_)=eye;
            feature_panel_->target_layout(side)->addWidget(eye);
            auto* limits=feature_panel_->limit_table(side);
            limits->on_pick([this,side,key] {
                feature_panel_->limit_table(1-side)->finish_entry();
                request_extrusion_target(key);
            });
            limits->on_inspection([this] {
                if(reference_highlights_changed_)reference_highlights_changed_();
            });
            feature_panel_->rotation_axis_input(side)->on_inspection([this] {
                if(reference_highlights_changed_)reference_highlights_changed_();
            });
            auto* end=feature_panel_->findChild<QComboBox*>(QString("featureSideEnd%1").arg(side));
            connect(end,&QComboBox::currentIndexChanged,this,[this,side,key](int) {
                const auto value=feature_panel_->parameters();const auto& ending=value.sides[side];
                const bool up_to=(ending.operation==zima::document::FeatureSideOperation::Extrusion&&ending.extrusion_extent==zima::document::EndCondition::UpTo)||
                    (ending.operation==zima::document::FeatureSideOperation::Revolution&&ending.rotation_extent==zima::document::FeatureRotationExtent::UpTo);
                if(up_to&&feature_panel_->target_control(side)->isEnabled()) {
                    if(feature_panel_->modeling_limits())feature_panel_->limit_table(side)->begin_entry(0);
                    else request_extrusion_target(key);
                }
                else if((side==0&&forward_end_target_pick_active_)||(side==1&&reverse_end_target_pick_active_)) {
                    finish_extrusion_target_entry();if(extrusion_target_cancel_)extrusion_target_cancel_();
                }
            });
        }
        feature_panel_->on_swap([this]{
            feature_panel_->swap_sides();
            notify_preview();
        });
        connect(feature_panel_->type_control(),&QComboBox::currentIndexChanged,this,[this] {
            if(feature_name_provider_ && !feature_automatic_name_.empty() &&
                name_->text().trimmed().toStdString()==feature_automatic_name_) {
                feature_automatic_name_=feature_name_provider_(feature_panel_->parameters().type);
                name_->setText(QString::fromStdString(feature_automatic_name_));
            }
            const bool picking=forward_end_target_pick_active_||reverse_end_target_pick_active_;
            forward_end_target_pick_active_=reverse_end_target_pick_active_=false;
            forward_end_target_highlighted_=reverse_end_target_highlighted_=false;
            if(picking&&extrusion_target_cancel_)extrusion_target_cancel_();
            refresh_extrusion_target_styles();
            if(reference_highlights_changed_)reference_highlights_changed_();
        });
        connect(feature_panel_->findChild<QCheckBox*>("featureSymmetric"),&QCheckBox::toggled,this,[this](bool symmetric) {
            if(symmetric&&reverse_end_target_pick_active_) {
                finish_extrusion_target_entry();if(extrusion_target_cancel_)extrusion_target_cancel_();
            }
        });
        // Assembly installs its combined visibility/preview callback after
        // creating the target list. Register once: a second on_change replaces
        // the embedded Projection/Wrap callbacks and duplicates other signals.
        if(!assembly_cut_mode)feature_panel_->on_change([this]{notify_preview();});
        placement_->set_axis_extent_callback([this](double length) {
            if(feature_panel_->parameters().type!=zima::document::FeatureType::Axis || length<=0)return;
            for(std::size_t side=0;side<2;++side) {
                auto* field=feature_panel_->side_value(side);QSignalBlocker block(field);
                field->setValue(length*.5);
            }
        });
    } else if (initial.feature_kind == zima::document::FeatureKind::Extrusion ||
               initial.feature_kind == zima::document::FeatureKind::Revolution) {
        const bool revolve = initial.feature_kind ==
            zima::document::FeatureKind::Revolution;
        if(!revolve||!initial.revolution.sheet_metal) {
        origin_centerline_=new QCheckBox(tr("Osa počátku profilu"),this);
        origin_centerline_->setObjectName("profileOriginCenterline");
        origin_centerline_->setChecked(revolve?initial.revolution.origin_centerline:initial.extrusion.origin_centerline);
        centroid_centerline_=new QCheckBox(tr("Osa těžiště profilu"),this);
        centroid_centerline_->setObjectName("profileCentroidCenterline");
        centroid_centerline_->setChecked(revolve?initial.revolution.centroid_centerline:initial.extrusion.centroid_centerline);
        individual_centroid_centerlines_=new QCheckBox(tr("Osy jednotlivých profilů"),this);
        individual_centroid_centerlines_->setObjectName("profileIndividualCentroidAxes");
        individual_centroid_centerlines_->setChecked(revolve?initial.revolution.individual_centroid_centerlines:initial.extrusion.individual_centroid_centerlines);
        auto* centerline_row = new QHBoxLayout;
        centerline_row->setContentsMargins(0, 0, 0, 0);
        centerline_row->setSpacing(24);
        centerline_row->addWidget(origin_centerline_);
        centerline_row->addWidget(centroid_centerline_);
        centerline_row->addWidget(individual_centroid_centerlines_);
        centerline_row->addStretch();
        form->addRow(centerline_row);
        connect(origin_centerline_,&QCheckBox::toggled,this,[this]{notify_preview();});
        connect(centroid_centerline_,&QCheckBox::toggled,this,[this]{notify_preview();});
        connect(individual_centroid_centerlines_,&QCheckBox::toggled,this,[this]{notify_preview();});
        }
        const auto profile_source = revolve ? initial.revolution.profile_source
                                             : initial.extrusion.profile_source;
        const auto& sketch_id = revolve ? initial.revolution.sketch_id
                                        : initial.extrusion.sketch_id;
        const auto result_type = revolve ? initial.revolution.result_type
                                         : initial.extrusion.result_type;
        const double thin_thickness = revolve ? initial.revolution.thin_thickness
                                              : initial.extrusion.thin_thickness;
        const auto thin_mode = revolve ? initial.revolution.thin_mode
                                       : initial.extrusion.thin_mode;
        const auto extent_mode = revolve ? initial.revolution.extent_mode
                                         : initial.extrusion.extent_mode;
        const auto direction_mode = revolve ? initial.revolution.direction
                                            : initial.extrusion.direction;
        const auto cycle_combo = [](QComboBox* combo) {
            combo->setCurrentIndex((combo->currentIndex() + 1) % combo->count());
        };
        auto* source_row = new QWidget(this);
        auto* source_layout = new QHBoxLayout(source_row);
        source_layout->setContentsMargins(0, 0, 0, 0);
        profile_source_ = new QLineEdit(this);
        profile_source_->setReadOnly(true);
        profile_source_->setText(profile_source ==
                zima::document::ProfileSource::Internal
            ? tr("Vlastní kontejner")
            : QString::fromStdString(sketch_id));
        profile_pick_button_ = new QPushButton(tr("Vybrat"), this);
        profile_pick_button_->setCheckable(true);
        profile_pick_button_->setToolTip(tr("Vybrat zdrojovou skicu"));
        profile_reset_button_ = new QPushButton(QStringLiteral("↶"), this);
        profile_reset_button_->setToolTip(tr("Použít vlastní skicu"));
        source_layout->addWidget(profile_source_, 1);
        source_layout->addWidget(profile_pick_button_);
        source_layout->addWidget(profile_reset_button_);
        form->addRow(tr("Zdroj profilu"), source_row);
        // Extrusion/Revolution always own their Sketch.  A model command must
        // never silently attach the new history container to a Sketch owned
        // by another container.
        source_row->setVisible(false);
        connect(profile_pick_button_, &QPushButton::toggled, this,
            [this](bool checked) {
                if (profile_pick_request_) profile_pick_request_(checked);
            });
        connect(profile_reset_button_, &QPushButton::clicked, this, [this] {
            profile_source_->setText(tr("Vlastní kontejner"));
            profile_pick_button_->setChecked(false);
            notify_preview();
        });
        const bool rolled=revolve&&initial.revolution.sheet_metal;
        const bool sheet_cut=!revolve&&initial.extrusion.sheet_cut;
        const bool sheet_sides=rolled||sheet_cut;
        if(!sheet_cut) {
            profile_status_ = new QLineEdit(this);
            profile_status_->setReadOnly(true);
            profile_status_->setObjectName("profileStatus");
            profile_status_->setText(tr("Prázdný"));
            if(!rolled)form->addRow(tr("Stav profilu"), profile_status_);
        }
        profile_plane_ = new QComboBox(this);
        profile_plane_->setObjectName("profilePlane");
        profile_plane_->addItem("XY", static_cast<int>(zima::sketcher::SketchPlane::XY));
        profile_plane_->addItem("XZ", static_cast<int>(zima::sketcher::SketchPlane::XZ));
        profile_plane_->addItem("YZ", static_cast<int>(zima::sketcher::SketchPlane::YZ));
        install_automatic_work_plane(profile_plane_, true);
        profile_plane_selector_=compact_work_plane_selector(profile_plane_,
            [this] {if(reference_request_)reference_request_(0);});
        form->addRow(tr("Výchozí rovina"),profile_plane_selector_);
        connect(profile_plane_, &QComboBox::currentIndexChanged, this, [this] { notify_preview(); });
        profile_plane_offset_ = dimension(
            revolve ? initial.revolution.profile_plane_offset
                    : initial.extrusion.profile_plane_offset,
            "profilePlaneOffset");
        profile_plane_offset_->setRange(-1'000'000.0, 1'000'000.0);
        profile_plane_offset_->setValue(
            revolve ? initial.revolution.profile_plane_offset
                    : initial.extrusion.profile_plane_offset);
        form->addRow(tr("Odsazení roviny"), profile_plane_offset_);
        connect(profile_plane_offset_,
            qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this] { notify_preview(); });
        result_type_ = new QComboBox(this);
        result_type_->addItem(tr("Těleso"), "solid");
        if (!initial.extrusion.sheet_cut) result_type_->addItem(tr("Tenkostěnný prvek"), "thin");
        result_type_->setObjectName("profileResultType");
        if(!assembly_cut_mode && !initial.extrusion.sheet_cut) result_type_->addItem(tr("Plocha"), "surface");
        result_type_->setCurrentIndex(result_type_->findData(
            result_type == zima::document::ProfileResultType::Thin
                ? "thin" : result_type == zima::document::ProfileResultType::Surface ? "surface" : "solid"));
        auto* result_row = new QWidget(this);
        auto* result_layout = new QHBoxLayout(result_row);
        result_layout->setContentsMargins(0, 0, 0, 0);
        result_type_switch_button_ = new QPushButton(tr("Přepnout"), this);
        result_type_switch_button_->setIcon(resource_icon("swap-sides"));
        result_layout->addWidget(result_type_, 1);
        result_layout->addWidget(result_type_switch_button_);
        form->addRow(tr("Typ výsledku"), result_row);
        if(!revolve&&initial.extrusion.sheet_cut) {
            sheet_cut_method_=new QComboBox(this);
            sheet_cut_method_->setObjectName("sheetCutMethod");
            sheet_cut_method_->addItem(tr("Podle povrchu"),"surface");
            sheet_cut_method_->addItem(tr("Průchod profilu"),"clearance");
            sheet_cut_method_->setCurrentIndex(initial.extrusion.sheet_cut_clearance?1:0);
            form->addRow(tr("Způsob řezu"),sheet_cut_method_);
            connect(sheet_cut_method_,&QComboBox::currentIndexChanged,this,[this]{notify_preview();});
        }
        connect(result_type_switch_button_, &QPushButton::clicked, this,
            [result_type = result_type_, cycle_combo] { cycle_combo(result_type); });
        thin_thickness_ = dimension(
            thin_thickness, "extrusionThinThickness");
        if(!rolled)form->addRow(tr("Tloušťka"), thin_thickness_);
        if(revolve&&initial.revolution.sheet_metal) {
            sheet_default_thickness_=initial.revolution.thin_thickness;
            sheet_thickness_override_=new QCheckBox(tr("Vlastní tloušťka"),this);
            sheet_thickness_override_->setObjectName("sheetRevolutionThicknessOverride");
            sheet_thickness_override_->setChecked(initial.revolution.thickness_override);
            form->addRow(sheet_thickness_override_);
            form->addRow(tr("Tloušťka"),thin_thickness_);
            form->setRowVisible(source_row,false);
            form->setRowVisible(profile_plane_offset_,false);
            form->setRowVisible(result_row,false);
            connect(sheet_thickness_override_,&QCheckBox::toggled,this,[this](bool checked) {
                if(!checked)thin_thickness_->setValue(sheet_default_thickness_);
                lock_sheet_attachment_fields();notify_preview();
            });
        }
        thin_mode_ = new QComboBox(this);
        thin_mode_->addItem(tr("Jedna strana"), "one_side");
        thin_mode_->addItem(tr("Na druhou stranu"), "other_side");
        thin_mode_->addItem(tr("Symetricky"), "symmetric");
        thin_mode_->setCurrentIndex(thin_mode_->findData(
            thin_mode == zima::document::ThinMode::OtherSide
                ? "other_side"
            : thin_mode == zima::document::ThinMode::Symmetric
                ? "symmetric" : "one_side"));
        auto* thin_row = new QWidget(this);
        auto* thin_layout = new QHBoxLayout(thin_row);
        thin_layout->setContentsMargins(0, 0, 0, 0);
        thin_mode_switch_button_ = new QPushButton(tr("Přepnout"), this);
        thin_mode_switch_button_->setIcon(resource_icon("swap-sides"));
        thin_layout->addWidget(thin_mode_, 1);
        thin_layout->addWidget(thin_mode_switch_button_);
        form->addRow(tr("Strana tloušťky"), thin_row);
        connect(thin_mode_switch_button_, &QPushButton::clicked, this,
            [thin_mode = thin_mode_, cycle_combo] { cycle_combo(thin_mode); });
        extent_mode_ = new QComboBox(this);
        extent_mode_->setObjectName("extrusionExtentMode");
        extent_mode_->addItem(tr("Jedna strana"), "one_side");
        extent_mode_->addItem(tr("Obě strany"), "two_sides");
        extent_mode_->addItem(tr("Symetricky"), "symmetric");
        extent_mode_->setCurrentIndex(extent_mode_->findData(
            extent_mode == zima::document::ProfileExtentMode::TwoSides
                ? "two_sides"
            : extent_mode == zima::document::ProfileExtentMode::Symmetric
                ? "symmetric" : "one_side"));
        auto* extent_row = new QWidget(this);
        auto* extent_layout = new QHBoxLayout(extent_row);
        extent_layout->setContentsMargins(0, 0, 0, 0);
        extent_switch_button_ = new QPushButton(tr("Přepnout"), this);
        extent_switch_button_->setIcon(resource_icon("swap-sides"));
        extent_layout->addWidget(extent_mode_, 1);
        extent_layout->addWidget(extent_switch_button_);
        form->addRow(tr("Rozsah"), extent_row);
        if(sheet_sides)form->setRowVisible(extent_row,false);
        connect(extent_switch_button_, &QPushButton::clicked, this,
            [extent = extent_mode_, cycle_combo] { cycle_combo(extent); });
        extrusion_direction_ = new QComboBox(this);
        extrusion_direction_->setObjectName("extrusionDirection");
        if(revolve) {
            extrusion_direction_->addItem(resource_foreground_icon("rotation-clockwise"),
                tr("Po směru hodinových ručiček"), "forward");
            extrusion_direction_->addItem(resource_foreground_icon("rotation-counterclockwise"),
                tr("Proti směru hodinových ručiček"), "reverse");
        }else {
            extrusion_direction_->addItem(QStringLiteral("↑"), "forward");
            extrusion_direction_->addItem(QStringLiteral("↓"), "reverse");
        }
        const char* direction = direction_mode ==
                zima::document::ExtrusionDirection::Reverse ? "reverse" : "forward";
        extrusion_direction_->setCurrentIndex(
            extrusion_direction_->findData(direction));
        auto* direction_row = new QWidget(this);
        auto* direction_layout = new QHBoxLayout(direction_row);
        direction_layout->setContentsMargins(0, 0, 0, 0);
        direction_flip_button_ = new QPushButton(tr("Obrátit"), this);
        direction_flip_button_->setIcon(resource_icon("swap-sides"));
        direction_layout->addWidget(extrusion_direction_, 1);
        direction_layout->addWidget(direction_flip_button_);
        QCheckBox* symmetric=nullptr;
        QComboBox* second_type=nullptr;
        QGroupBox* second_side=nullptr;
        if(sheet_sides) {
            symmetric=new QCheckBox(tr("Symetricky"),this);
            symmetric->setObjectName(rolled?"sheetRevolutionSymmetric":"sheetCutSymmetric");
            direction_layout->insertWidget(0,symmetric);
            direction_layout->insertWidget(1,new QLabel(rolled?tr("Směr rotace"):tr("Směr"),direction_row));
            direction_flip_button_->setObjectName(rolled?"sheetRevolutionSwapSides":"sheetCutSwapSides");
            direction_flip_button_->setText(tr("Prohodit strany"));
            form->addRow(direction_row);
            connect(symmetric,&QCheckBox::toggled,this,[this,sheet_cut,previous=QString("two_sides")](bool on) mutable {
                if(on&&sheet_cut)previous=extent_mode_->currentData().toString();
                extent_mode_->setCurrentIndex(extent_mode_->findData(on?QString("symmetric"):previous));
            });
        } else form->addRow(revolve ? tr("Směr rotace") : tr("Směr"), direction_row);
        forward_length_ = dimension(revolve ? initial.revolution.angle_degrees
                                            : initial.extrusion.length_forward,
                                    revolve ? "revolutionAngle" : "extrusionHeight",
                                    revolve?zima::ui::InputQuantity::Angle:zima::ui::InputQuantity::Length);
        reverse_length_ = dimension(revolve ? initial.revolution.angle_reverse
                                            : initial.extrusion.length_reverse,
                                    revolve ? "revolutionReverseAngle"
                                            : "extrusionReverseLength",
                                    revolve?zima::ui::InputQuantity::Angle:zima::ui::InputQuantity::Length);
        if (revolve) {
            for (auto* spin : {forward_length_, reverse_length_}) {
                spin->setRange(0.001, 360.0);
            }
            auto* axis_hint = new QLabel(
                tr("Zelená konstrukční osa ve skici"), this);
            axis_hint->setObjectName("revolutionAxisHint");
            axis_hint->setWordWrap(true);
            form->addRow(tr("Osa rotace"), axis_hint);
        }
        const auto end_condition = [this](zima::document::EndCondition selected,
                                          const char* name) {
            auto* combo = new QComboBox(this);
            combo->setObjectName(name);
            combo->addItem(resource_foreground_icon("extent-length"), tr("Na délku"), "length");
            combo->addItem(resource_foreground_icon("extent-up-to"), tr("Až k…"), "up_to");
            combo->addItem(resource_foreground_icon("extent-through-all"), tr("Skrz vše"), "through_all");
            combo->setCurrentIndex(combo->findData(
                selected == zima::document::EndCondition::UpTo ? "up_to"
                : selected == zima::document::EndCondition::ThroughAll
                    ? "through_all" : "length"));
            return combo;
        };
        const auto show_end=[](QWidget* row,QComboBox* combo,QDoubleSpinBox* length,
                               QLineEdit* target,QToolButton* collection) {
            const auto value=combo->currentData().toString();
            if(auto* rows=qobject_cast<QFormLayout*>(row->layout())) {
                rows->setRowVisible(1,value=="length");
                rows->setRowVisible(2,value=="up_to");
            } else {
                length->setVisible(value=="length");
                target->setVisible(value=="up_to");
                collection->setVisible(value=="up_to");
            }
        };
        const auto end_row = [this, &end_condition,sheet_cut,show_end](const char* side, QComboBox*& combo,
                QDoubleSpinBox* length, QLineEdit*& target, QToolButton*& collection,
                zima::document::EndCondition condition,
                const std::vector<zima::document::ExtrusionParameters::EndTarget>& targets) {
            auto* row = new QWidget(this);
            combo = end_condition(condition,
                side == std::string_view("forward")
                    ? "extrusionForwardEndCondition" : "extrusionReverseEndCondition");
            target = new QLineEdit(this);
            target->setObjectName(side == std::string_view("forward")
                ? "extrusionForwardEndTarget" : "extrusionReverseEndTarget");
            target->setReadOnly(true);
            target->setPlaceholderText(tr("Vyberte bod předchozí skici, rovinu nebo původní plochu."));
            if (!targets.empty()) target->setText(QString::fromStdString(targets.front().label));
            target->installEventFilter(this);
            target->setContextMenuPolicy(Qt::ActionsContextMenu);
            auto* clear_action = new QAction(tr("Vymazat referenci"), target);
            clear_action->setObjectName(side == std::string_view("forward")
                ? "extrusionForwardEndTargetClear"
                : "extrusionReverseEndTargetClear");
            clear_action->setEnabled(!targets.empty());
            target->addAction(clear_action);
            connect(clear_action, &QAction::triggered, this,
                [this, side = std::string(side)] {
                    clear_extrusion_target(side);
                });
            if (side == std::string_view("forward")) {
                forward_end_target_clear_action_ = clear_action;
            } else {
                reverse_end_target_clear_action_ = clear_action;
            }
            collection = zima::ui::build_reference_inspection_button(
                !targets.empty(), false,
                [this, side = std::string(side)](bool) {
                    toggle_extrusion_target_highlight(side);
                });
            collection->setParent(this);
            collection->setObjectName(side == std::string_view("forward")
                ? "extrusionForwardTargetInspection"
                : "extrusionReverseTargetInspection");
            if(sheet_cut) {
                auto* rows=new QFormLayout(row);
                rows->setContentsMargins(0,0,0,0);
                rows->addRow(tr("Zakončení"),combo);
                rows->addRow(tr("Délka"),length);
                auto* reference=new QHBoxLayout;
                reference->addWidget(target,1);
                reference->addWidget(collection);
                rows->addRow(tr("Reference"),reference);
            } else {
                auto* layout = new QHBoxLayout(row);
                layout->setContentsMargins(0, 0, 0, 0);
                layout->addWidget(combo, 1);
                layout->addWidget(length, 1);
                layout->addWidget(target, 1);
                layout->addWidget(collection);
            }
            const auto refresh = [=] {show_end(row,combo,length,target,collection);};
            connect(combo, &QComboBox::currentIndexChanged, this,
                [this, combo, refresh, side = std::string(side)](int) {
                    refresh();
                    if (combo->currentData().toString() == "up_to") {
                        request_extrusion_target(side);
                    } else {
                        const bool was_active = side == "reverse"
                            ? reverse_end_target_pick_active_
                            : forward_end_target_pick_active_;
                        if (was_active) {
                            finish_extrusion_target_entry();
                            if (extrusion_target_cancel_) extrusion_target_cancel_();
                        }
                    }
                    notify_preview();
            });
            refresh();
            refresh_extrusion_target_styles();
            return row;
        };
        QWidget* forward_row=nullptr;
        if (!revolve) {
            forward_row = end_row("forward", forward_end_condition_,
                forward_length_, forward_end_target_, forward_end_targets_button_,
                initial.extrusion.end_condition_forward,
                initial.extrusion.end_targets_forward);
            reverse_end_row_ = end_row("reverse", reverse_end_condition_,
                reverse_length_, reverse_end_target_, reverse_end_targets_button_,
                initial.extrusion.end_condition_reverse,
                initial.extrusion.end_targets_reverse);
            if(!sheet_cut) {
                form->addRow(tr("Zakončení"), forward_row);
                form->addRow(tr("Zpětné zakončení"), reverse_end_row_);
            }
        }
        connect(direction_flip_button_, &QPushButton::clicked, this, [this,sheet_cut,forward_row,show_end] {
            if(sheet_cut&&extent_mode_->currentData()=="two_sides") {
                // A reference belongs to its end condition. Move them together
                // without arming a new pick or showing a half-swapped preview.
                const QSignalBlocker first(forward_end_condition_),second(reverse_end_condition_),
                    forward(forward_length_),reverse(reverse_length_);
                if(forward_end_target_pick_active_||reverse_end_target_pick_active_) {
                    finish_extrusion_target_entry();
                    if(extrusion_target_cancel_)extrusion_target_cancel_();
                }
                std::swap(initial_.extrusion.end_targets_forward,initial_.extrusion.end_targets_reverse);
                std::swap(forward_end_target_highlighted_,reverse_end_target_highlighted_);
                const auto condition=forward_end_condition_->currentIndex();
                forward_end_condition_->setCurrentIndex(reverse_end_condition_->currentIndex());
                reverse_end_condition_->setCurrentIndex(condition);
                const auto label=forward_end_target_->text();
                forward_end_target_->setText(reverse_end_target_->text());
                reverse_end_target_->setText(label);
                forward_end_target_clear_action_->setEnabled(!profile_end_targets(false).empty());
                reverse_end_target_clear_action_->setEnabled(!profile_end_targets(true).empty());
                show_end(forward_row,forward_end_condition_,forward_length_,forward_end_target_,forward_end_targets_button_);
                show_end(reverse_end_row_,reverse_end_condition_,reverse_length_,reverse_end_target_,reverse_end_targets_button_);
                refresh_extrusion_target_styles();
                const auto length=forward_length_->value();
                forward_length_->setValue(reverse_length_->value());
                reverse_length_->setValue(length);
            }
            extrusion_direction_->setCurrentIndex(extrusion_direction_->currentData()=="forward"?1:0);
            if(!sheet_cut&&extent_mode_->currentData()=="two_sides") {
                const double forward=forward_length_->value();
                forward_length_->setValue(reverse_length_->value());
                reverse_length_->setValue(forward);
            }
        });
        if(sheet_sides) {
            auto* sides=new QHBoxLayout;
            if(rolled)reverse_end_row_=reverse_length_;
            const auto operation=rolled?tr("Rotace"):tr("Řez plechem");
            auto* first_type=new QLabel(operation,this);
            second_type=new QComboBox(this);
            second_type->setObjectName(rolled?"sheetRevolutionSecondType":"sheetCutSecondType");
            second_type->addItem(tr("Bez operace"),"one_side");
            second_type->addItem(resource_foreground_icon(rolled?"rotation-clockwise":"sheet-cut"),operation,"two_sides");
            connect(second_type,&QComboBox::currentIndexChanged,this,[this,second_type] {
                extent_mode_->setCurrentIndex(extent_mode_->findData(second_type->currentData()));
            });
            first_type->setMinimumHeight(second_type->sizeHint().height());
            for(int i=0;i<2;++i) {
                auto* side=new QGroupBox(i?tr("Strana 2"):tr("Strana 1"),this);
                side->setObjectName(rolled?(i?"sheetRevolutionSecond":"sheetRevolutionFirst"):
                                           (i?"sheetCutSecond":"sheetCutFirst"));
                auto* rows=new QFormLayout(side);
                if(i)second_side=side;
                auto* type_label=new QLabel(tr("Typ"),side);
                if(sheet_cut)type_label->setMinimumWidth(fontMetrics().horizontalAdvance(tr("Zakončení")));
                rows->addRow(type_label,i?static_cast<QWidget*>(second_type):first_type);
                if(rolled)rows->addRow(tr("Úhel"),i?reverse_length_:forward_length_);
                else rows->addRow(i?reverse_end_row_:forward_row);
                sides->addWidget(side,1);
            }
            form->addRow(sides);
        } else if(revolve) {
            form->addRow(tr("Úhel"), forward_length_);
            reverse_end_row_ = reverse_length_;
            form->addRow(tr("Zpětný úhel"), reverse_length_);
        }
        own_sketch_button_ = new QPushButton(tr("Skica"), this);
        own_sketch_button_->setObjectName("primitiveOwnSketchButton");
        own_sketch_button_->setMinimumHeight(40);
        style_sketch_button(own_sketch_button_);
        if(rolled) {
            profile_status_->setFrame(false);
            profile_status_->setToolTip(tr("Stav profilu"));
            profile_status_->setFixedWidth(fontMetrics().horizontalAdvance(tr("Uzavřený"))+28);
            profile_plane_selector_->layout()->addWidget(profile_status_);
        }
        if(initial.extrusion.sheet_cut||rolled)
            place_sketch_button_beside_work_plane(
                profile_plane_selector_,own_sketch_button_);
        else form->addRow(own_sketch_button_);
        connect(own_sketch_button_, &QPushButton::clicked, this, [this] {
            auto pending = values();
            accept();
            if (edit_sketch_) edit_sketch_(std::move(pending));
        });
        connect(result_type_, &QComboBox::currentIndexChanged, this, [this](int) {
            const bool thin = result_type_->currentData() == "thin";
            thin_thickness_->setVisible(thin);
            thin_mode_->setVisible(thin);
            notify_preview();
        });
        connect(thin_thickness_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this] { notify_preview(); });
        connect(thin_mode_, &QComboBox::currentIndexChanged,
            this, [this] { notify_preview(); });
        const auto refresh_extent = [this,second_type,second_side,symmetric,sheet_cut] {
            const auto mode = extent_mode_->currentData().toString();
            const bool reverse = mode == "two_sides";
            if(second_type) {
                const QSignalBlocker first(second_type),second(symmetric);
                symmetric->setChecked(mode=="symmetric");
                second_type->setCurrentIndex(mode=="one_side"?0:1);
                second_type->setEnabled((sheet_cut||!initial_.revolution.sheet_attachment)&&!symmetric->isChecked());
                if(sheet_cut) {
                    if(!reverse&&reverse_end_target_pick_active_) {
                        finish_extrusion_target_entry();
                        if(extrusion_target_cancel_)extrusion_target_cancel_();
                    }
                    if(!reverse&&reverse_end_target_highlighted_)toggle_extrusion_target_highlight("reverse");
                    second_side->setVisible(!symmetric->isChecked());
                }
            }
            reverse_end_row_->setEnabled(reverse);
            reverse_end_row_->setVisible(true);
            if (mode == "symmetric"&&!sheet_cut) {
                reverse_length_->setValue(forward_length_->value());
            }
            notify_preview();
        };
        if (revolve) {
            revolution_previous_extent_index_ = extent_mode_->currentIndex();
            revolution_extent_values_[revolution_previous_extent_index_] = {
                forward_length_->value(), reverse_length_->value()};
            connect(extent_mode_, &QComboBox::currentIndexChanged, this,
                [this, refresh_extent](int index) {
                    revolution_extent_values_[revolution_previous_extent_index_] = {
                        forward_length_->value(), reverse_length_->value()};
                    const auto values = revolution_extent_values_[index];
                    if(!sheet_thickness_override_)forward_length_->setValue(values[0]);
                    reverse_length_->setValue(values[1]);
                    revolution_previous_extent_index_ = index;
                    refresh_extent();
                });
        } else {
            connect(extent_mode_, &QComboBox::currentIndexChanged, this,
                [refresh_extent](int) { refresh_extent(); });
        }
        connect(forward_length_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this](double value) {
                if (!sheet_cut_method_&&extent_mode_->currentData() == "symmetric") {
                    reverse_length_->setValue(value);
                }
                notify_preview();
            });
        connect(reverse_length_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this] { notify_preview(); });
        connect(extrusion_direction_, &QComboBox::currentIndexChanged,
            this, [this] { notify_preview(); });
        if (operation_ != nullptr) {
            connect(operation_, &QComboBox::currentIndexChanged,
                this, [this] { notify_preview(); });
        }
        const bool initial_thin = result_type_->currentData() == "thin";
        thin_thickness_->setVisible(initial_thin);
        thin_mode_->setVisible(initial_thin);
        if(revolve&&initial.revolution.sheet_metal) {
            content_layout()->addWidget(sheet_anchor::make_row(this,"sheetRevolution",[this](int position) {
                sheet_anchor::select(*this,position,placement_->combined_references(3),sheet_reference_geometry());
                lock_sheet_attachment_fields();
            }));
            lock_sheet_attachment_fields();
        }
        refresh_extent();
        if(!revolve&&initial.extrusion.sheet_cut) {
            form->setRowVisible(source_row,false);
            form->setRowVisible(result_row,false);form->setRowVisible(thin_thickness_,false);
            form->setRowVisible(thin_row,false);
            const auto hint=tr("Směr a zakončení určují dosah promítnutí profilu. Zasažené plechy se proříznou kolmo celou tloušťkou.");
            symmetric->setToolTip(hint);
            for(auto* field:{second_type,extrusion_direction_,forward_end_condition_,reverse_end_condition_})
                field->setToolTip(hint);
        }
    } else if (initial.feature_kind == zima::document::FeatureKind::Infill) {
        const auto& p=initial.infill;
        infill_pattern_=new QComboBox(this);
        infill_pattern_->setObjectName("infillPattern");
        infill_pattern_->addItems({tr("Parallel ribs"),tr("Square grid"),tr("Honeycomb")});
        infill_pattern_->setCurrentIndex(int(p.pattern));
        form->addRow(tr("Infill pattern"),infill_pattern_);
        infill_wall_=dimension(p.wall,"infillWall");
        infill_rib_=dimension(p.rib,"infillRib");
        infill_pitch_=dimension(p.pitch,"infillPitch");
        form->addRow(tr("Outer wall thickness"),infill_wall_);
        form->addRow(tr("Rib thickness"),infill_rib_);
        form->addRow(tr("Infill pitch"),infill_pitch_);
        connect(infill_pattern_,&QComboBox::currentIndexChanged,this,[this]{notify_preview();});
        for(auto* field:{infill_wall_,infill_rib_,infill_pitch_}){
            field->setMinimum(.001);
            connect(field,&QDoubleSpinBox::valueChanged,this,[this]{notify_preview();});
        }
    } else if (initial.feature_kind == zima::document::FeatureKind::Shell) {
        if(initial.shell.thickness!=0.) {
            shell_thickness_ = dimension(initial.shell.thickness, "shellThickness");
            form->addRow(tr("Tloušťka"), shell_thickness_);
        } else {
            auto* note=new QLabel(tr("Vyberte plochy zdrojového tělesa, které chcete zachovat jako navázané plochy."),this);
            note->setWordWrap(true);form->addRow(note);
            shell_source_table_=new QTableWidget(1,4,this);shell_source_table_->setObjectName("shellSourceBody");
            shell_source_table_->setHorizontalHeaderLabels({QString{},QString{},tr("Zdrojové těleso"),QString{}});
            style_reference_table(shell_source_table_,1,2);shell_source_table_->setFixedHeight(66);shell_source_table_->setRowHeight(0,34);
            // This table owns an explicit row-number column. Keep one number
            // before the shared indicator rather than adding a second header.
            shell_source_table_->verticalHeader()->hide();
            shell_source_table_->horizontalHeader()->moveSection(shell_source_table_->horizontalHeader()->visualIndex(0),0);
            shell_source_table_->setItem(0,0,new QTableWidgetItem("1"));shell_source_table_->item(0,0)->setTextAlignment(Qt::AlignCenter);
            shell_source_table_->setItem(0,2,new zima::ui::ReferenceCellItem);
            auto* indicator=zima::ui::build_reference_row_indicator([this]{if(clear_shell_source_)clear_shell_source_();});
            indicator->findChild<QPushButton*>()->setToolTip(tr("Použít vstup aktivního tělesa"));
            shell_source_table_->setCellWidget(0,1,zima::ui::centered_cell_widget(indicator));
            shell_source_eye_=zima::ui::build_reference_inspection_button(false,false,[this](bool){if(inspect_shell_source_)inspect_shell_source_();});
            shell_source_eye_->setToolTip(tr("Zobrazit zdrojové těleso"));
            shell_source_table_->setCellWidget(0,3,zima::ui::centered_cell_widget(shell_source_eye_));
            shell_source_table_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Fixed);shell_source_table_->setColumnWidth(0,28);
            shell_source_table_->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Fixed);shell_source_table_->setColumnWidth(3,34);
            connect(shell_source_table_,&QTableWidget::cellPressed,this,[this](int,int column){if(column==2&&request_shell_source_)request_shell_source_();});
            set_shell_source(initial.shell.source_body,QString::fromStdString(initial.shell.source_body));
            form->addRow(shell_source_table_);
        }
        auto* faces_label = new QLabel(initial.shell.thickness==0.?tr("Ponechávané plochy"):tr("Otevřené plochy"), this);
        auto label_font = faces_label->font();
        label_font.setBold(true);
        faces_label->setFont(label_font);
        form->addRow(faces_label);
        if(initial.shell.thickness==0.) {
            auto* all=new QPushButton(resource_icon("select"),tr("Vybrat vše"),this);
            all->setObjectName("shellSelectAll");all->setAutoDefault(false);
            form->addRow(all);
        }
        shell_face_list_ = new QTableWidget(0,2,this);
        shell_face_list_->setHorizontalHeaderLabels({QString{},tr("Reference")});
        style_reference_table(shell_face_list_,0,1);
        shell_face_list_->setObjectName("shellFaces");
        shell_face_list_->setMinimumHeight(100);
        shell_face_list_->viewport()->installEventFilter(this);

        connect(shell_face_list_, &QTableWidget::cellPressed, this,
            [this](int row, int column) {
                if(column!=1 && !(column==0 && row==shell_face_list_->rowCount()-1))return;
                if (request_shell_face_selection_)
                    request_shell_face_selection_();
            });
        if(shell_thickness_)connect(shell_thickness_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this] { notify_preview(); });
        set_shell_faces(initial.shell.selected_faces);
    } else if (initial.feature_kind == zima::document::FeatureKind::SheetForm) {
        placement_->rotation_fields()[1]->setObjectName("sheetFormRotation");
        placement_->rotation_fields()[1]->setParent(this);
        form->addRow(tr("In-plane angle"),placement_->rotation_fields()[1]);
        sheet_form_preview_=zima::document::sheet_form_preview_edges(initial.sheet_form);
        sheet_form_source_=new QLabel(QString::fromStdString(initial.sheet_form.source_name),this);
        sheet_form_source_->setObjectName("sheetFormDefinition");
        sheet_form_source_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        sheet_form_source_->setWordWrap(true);
        auto* replace=new QPushButton(tr("Replace definition…"),this);
        replace->setObjectName("sheetFormReplaceDefinition");
        connect(replace,&QPushButton::clicked,this,[this]{
            if(sheet_form_definition_request_)sheet_form_definition_request_();});
        auto* definition_row=new QWidget(this);
        auto* definition_layout=new QHBoxLayout(definition_row);
        definition_layout->setContentsMargins(0,0,0,0);
        definition_layout->addWidget(sheet_form_source_,1);
        definition_layout->addWidget(replace);
        form->addRow(tr("Form definition"),definition_row);
    } else if (initial.feature_kind == zima::document::FeatureKind::ImportedStep) {
        auto* source = new QLabel(
            zima::document::figure::embedded(initial.imported_step.source_path)
                ? QStringLiteral("glTF · GLB") : QString::fromStdString(initial.imported_step.source_path), this);
        source->setTextInteractionFlags(Qt::TextSelectableByMouse);
        source->setWordWrap(true);
        form->addRow(tr("Zdrojový soubor"), source);
    } else if(initial.feature_kind!=zima::document::FeatureKind::MechKeyway &&
              initial.feature_kind!=zima::document::FeatureKind::MechGroove &&
              initial.feature_kind!=zima::document::FeatureKind::MechVPulley) {
        const bool fillet =
            initial.feature_kind == zima::document::FeatureKind::Fillet;
        auto* method_row=new QWidget(this);
        auto* method_layout=new QHBoxLayout(method_row);
        method_layout->setContentsMargins(0,0,0,0);
        method_layout->setSpacing(12);
        // The user-facing contract has two explicit engines.  ZIMA is strict:
        // selecting it must never run OCCT after the ZIMA calculation fails.
        // Opening an existing definition must preserve its calculation policy.
        // Automatic variable Fillets use OCCT; new definitions are explicit.
        treatment_method_zima_=new QCheckBox(QStringLiteral("ZIMA"),this);
        treatment_method_occt_=new QCheckBox(QStringLiteral("OCCT"),this);
        treatment_method_zima_->setObjectName(
            "edgeTreatmentMethodZima");
        treatment_method_occt_->setObjectName("edgeTreatmentMethodOcct");
        auto* method_group=new QButtonGroup(this);
        method_group->setExclusive(true);
        for(auto* method:{treatment_method_zima_,
                treatment_method_occt_}) {
            method_group->addButton(method);
            method_layout->addWidget(method);
        }
        method_layout->addStretch(1);
        using CalculationMethod=
            zima::document::EdgeTreatmentParameters::CalculationMethod;
        (displayed_treatment_method(initial)==
                CalculationMethod::Occt?treatment_method_occt_:
                treatment_method_zima_)->setChecked(true);
        form->addRow(tr("Způsob výpočtu"),method_row);
        treatment_type_ = new QComboBox(this);
        treatment_type_->setObjectName("edgeTreatmentType");
        if (fillet) {
            treatment_type_->addItem(tr("Konstantní"), "constant");
            treatment_type_->addItem(tr("Proměnlivé R1 → R2"), "linear");
            for(int order=2;order<=4;++order)
                treatment_type_->addItem(tr("Přechod ploch G%1").arg(order),
                    QStringLiteral("blend_g%1").arg(order));
            const auto mode=initial.edge_treatment.fillet_mode;
            const auto order=zima::kernel::FilletRequest::blend_order(mode);
            treatment_type_->setCurrentIndex(treatment_type_->findData(order
                ? QStringLiteral("blend_g%1").arg(order)
                : mode==zima::document::EdgeTreatmentParameters::FilletMode::Linear
                    ? QStringLiteral("linear") : QStringLiteral("constant")));
        } else {
            treatment_type_->addItem(tr("A × A"), "equal_distance");
            treatment_type_->addItem(tr("A × B"), "two_distances");
            treatment_type_->addItem(tr("A + úhel"), "distance_angle");
            const char* mode = initial.edge_treatment.chamfer_mode ==
                    zima::document::EdgeTreatmentParameters::ChamferMode::TwoDistances
                ? "two_distances"
                : initial.edge_treatment.chamfer_mode ==
                        zima::document::EdgeTreatmentParameters::ChamferMode::DistanceAngle
                    ? "distance_angle" : "equal_distance";
            treatment_type_->setCurrentIndex(treatment_type_->findData(mode));
        }
        form->addRow(tr("Typ"), treatment_type_);
        treatment_primary_ = dimension(
            initial.edge_treatment.primary_size, "edgeTreatmentPrimary");
        treatment_secondary_ = dimension(
            initial.edge_treatment.secondary_size, "edgeTreatmentSecondary");
        auto* treatment_angle = new zima::ui::UnitDoubleSpinBox(zima::ui::InputQuantity::Angle,this);
        treatment_angle_ = treatment_angle;
        treatment_angle_->setObjectName("edgeTreatmentAngle");
        treatment_angle_->setRange(0.1, 89.9);
        treatment_angle->set_display_decimals(zima::ui::numeric_decimal_places(this,2));
        treatment_angle_->setSingleStep(1.0);
        treatment_angle_->setValue(initial.edge_treatment.angle_degrees);
        treatment_primary_label_ = new QLabel(this);
        treatment_secondary_label_ = new QLabel(this);
        treatment_angle_label_ = new QLabel(tr("Úhel"), this);
        form->addRow(treatment_primary_label_, treatment_primary_);
        form->addRow(treatment_secondary_label_, treatment_secondary_);
        form->addRow(treatment_angle_label_, treatment_angle_);
        treatment_flip_ = new QPushButton(tr("FLIP"), this);
        treatment_flip_->setObjectName("edgeTreatmentFlip");
        treatment_flip_->setCheckable(true);
        treatment_flip_->setChecked(initial.edge_treatment.flip);
        treatment_reverse_ = new QPushButton(tr("OBRÁTIT SMĚR"), this);
        treatment_reverse_->setObjectName("edgeTreatmentReverse");
        treatment_reverse_->setCheckable(true);
        treatment_reverse_->setChecked(initial.edge_treatment.reverse);
        for (auto* button : {treatment_flip_, treatment_reverse_}) {
            button->setMinimumHeight(34);
            form->addRow(button);
        }
        refresh_edge_treatment_fields();
        auto* edges_label = new QLabel(tr("Vybrané hrany"), this);
        auto label_font = edges_label->font(); label_font.setBold(true);
        edges_label->setFont(label_font);
        form->addRow(edges_label);
        edge_list_ = new QTreeWidget(this);
        edge_list_->setObjectName("edgeTreatmentEdges");
        edge_list_->setColumnCount(2);
        edge_list_->setHeaderLabels({QString{},tr("Objekty")});
        edge_list_->setTreePosition(0);
        // Every authored segment is one directly removable item. Runtime
        // routes remain internal calculation data and are not presented as
        // expandable branches.
        edge_list_->setItemsExpandable(false);
        edge_list_->setRootIsDecorated(false);
        edge_list_->header()->setSectionResizeMode(0,QHeaderView::Fixed);
        edge_list_->setColumnWidth(0,34);
        edge_list_->setMouseTracking(true);
        edge_list_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        edge_list_->setMinimumHeight(90);
        set_edge_groups(initial.edge_treatment.routes);
    }

    if(initial.feature_kind==zima::document::FeatureKind::MechVPulley) {
        setObjectName("mechVPulleyPropertiesDialog");
        mech_v_pulley_panel_=new MechVPulleyParameterPanel(initial,this);
        mech_v_pulley_panel_->changed=[this]{notify_preview();};
        content_layout()->addWidget(mech_v_pulley_panel_);
    }
    if(initial.feature_kind==zima::document::FeatureKind::MechGroove) {
        setObjectName("mechGroovePropertiesDialog");
        mech_groove_panel_=new MechGrooveParameterPanel(initial.mech_groove,this);
        mech_groove_panel_->changed=[this]{notify_preview();};
        content_layout()->addWidget(mech_groove_panel_);
        mech_groove_panel_->layout_changed=[this] {
            if(property("grooveLayoutPending").toBool())return;
            setProperty("grooveLayoutPending",true);
            QTimer::singleShot(0,this,[this] {
                setProperty("grooveLayoutPending",false);
                if(!isVisible())return;
                mech_groove_panel_->layout()->activate();
                content_layout()->invalidate();content_layout()->activate();
                if(layout()){layout()->invalidate();layout()->activate();}
                const int natural=sizeHint().height();
                const int available=parentWidget()?parentWidget()->height():natural;
                resize(width(),std::min(available,std::max(height(),natural)));
            });
        };
    }
    if(initial.feature_kind==zima::document::FeatureKind::MechKeyway) {
        setObjectName("mechKeywayPropertiesDialog");
        mech_keyway_panel_=new MechKeywayParameterPanel(initial.mech_keyway,this);
        mech_keyway_panel_->changed=[this]{notify_preview();};
        content_layout()->addWidget(mech_keyway_panel_);
        connect(mech_keyway_panel_->findChild<QCheckBox*>("mechKeyRoughness"),
            &QCheckBox::toggled,this,[this](bool visible) {
                if(!visible)return;
                QTimer::singleShot(0,this,[this] {
                    if(!isVisible()||!mech_keyway_panel_->parameters().show_roughness)return;
                    mech_keyway_panel_->layout()->activate();
                    content_layout()->invalidate();content_layout()->activate();
                    if(layout()){layout()->invalidate();layout()->activate();}
                    const int natural=sizeHint().height();
                    const int available=parentWidget()?parentWidget()->height():natural;
                    resize(width(),std::min(available,std::max(height(),natural)));
                });
            });
    }
    if(initial.feature_kind==zima::document::FeatureKind::Hole) {
        hole_parameters_widget_=new QWidget(this);
        hole_parameters_widget_->setObjectName("holeParameters");
        hole_parameters_widget_->setLayout(form);
        content_layout()->addWidget(hole_parameters_widget_);
        refresh_hole_step_state();
    } else content_layout()->addLayout(form);
    for(auto* table:{shell_face_list_,drill_point_face_list_})if(table) {
        content_layout()->addWidget(table,1);setProperty("expandBottomTable",true);
    }
    if(edge_list_) {
        content_layout()->addWidget(edge_list_,1);
        if(restore_route_button_)
            content_layout()->addWidget(restore_route_button_);
        setProperty("expandBottomTable",true);
    }

    // Sheet creation already forces Add; Sheet Cut always subtracts.
    // Neither exposes a Boolean selector. The hidden combo remains the
    // shared value adapter for other features.
    if (operation_ != nullptr && !feature_panel_ && !is_sheet_edge_feature() && !(initial.feature_kind == zima::document::FeatureKind::Extrusion &&
        initial.extrusion.sheet_cut)) {
        const auto operation_buttons = add_feature_operation_buttons(
            this, content_layout(), operation_->currentData() == "subtract",
            [this](bool subtract_selected) {
                operation_->setCurrentIndex(operation_->findData(
                    subtract_selected ? "subtract" : "add"));
                notify_preview();
            });
        add_operation_button_ = operation_buttons.add;
        subtract_operation_button_ = operation_buttons.subtract;
        if(result_type_ && !assembly_cut_mode) {
            const auto refresh_surface=[this] {
                const bool surface=result_type_->currentData()=="surface";
                subtract_operation_button_->setEnabled(!surface);
                if(surface) {
                    operation_->setCurrentIndex(operation_->findData("add"));
                    add_operation_button_->setChecked(true);
                    subtract_operation_button_->setChecked(false);
                }
                notify_preview();
            };
            connect(result_type_,&QComboBox::currentIndexChanged,this,[refresh_surface]{refresh_surface();});
            refresh_surface();
        }
        if (assembly_cut_mode) {
            add_operation_button_->setEnabled(false);
            subtract_operation_button_->setEnabled(false);
        }
    }

    if (assembly_cut_mode) {
        assembly_targets_ = new QListWidget(this);
        assembly_targets_->setObjectName("assemblyCutTargets");
        assembly_targets_->setMinimumHeight(100);
        for (const auto& [id, label] : assembly_targets) {
            auto* item = new QListWidgetItem(QString::fromStdString(label),
                assembly_targets_);
            item->setData(Qt::UserRole, QString::fromStdString(id));
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(std::find(selected_targets.begin(),
                selected_targets.end(), id) != selected_targets.end()
                    ? Qt::Checked : Qt::Unchecked);
        }
        auto* target_label=new QLabel(tr("Cílové komponenty sestavy"),this);
        content_layout()->addWidget(target_label);
        content_layout()->addWidget(assembly_targets_);
        auto* project=new QCheckBox(tr("Project cut into source Parts"),this);
        project->setObjectName("projectAssemblyCut");
        project->setToolTip(tr("One operation per Part. All occurrences of that Part receive all selected cuts."));
        content_layout()->addWidget(project);
        project->setVisible(initial.feature_kind!=document::FeatureKind::Revolution);
        connect(assembly_targets_,&QListWidget::itemChanged,this,[this]{notify_preview();});
        if(feature_panel_) {
            const auto show_targets=[this,target_label,project] {
                const bool active=!feature_panel_->parameters().sketch_only()&&!zima::assembly::is_reference_curve_feature(pending_value());
                target_label->setVisible(active);assembly_targets_->setVisible(active);
                project->setVisible(active&&feature_panel_->parameters().type==zima::document::FeatureType::Modeling);
            };
            feature_panel_->on_change([this,show_targets]{show_targets();notify_preview();});show_targets();
        }
    }

    error_ = new QLabel(this);
    error_->setObjectName("featureValidationError");
    error_->setStyleSheet("color: #c64b4b;");
    error_->setWordWrap(true);
    content_layout()->addWidget(error_);
    connect(name_, &QLineEdit::textChanged, this, [this](const QString&) {
        error_->clear();
        if(feature_panel_)notify_preview();
    });
    // Basic-solid dimensions drive the analytical wire preview immediately.
    // The OCCT body is still calculated only when OK commits the dialog.
    for (auto* input : {length_, width_, height_, radius_}) {
        if (input != nullptr) connect(input, &QDoubleSpinBox::valueChanged,
            this, [this] { notify_preview(); });
    }
    if (treatment_type_ != nullptr) {
        connect(treatment_type_, &QComboBox::currentIndexChanged,
            this, [this] {
                refresh_edge_treatment_fields();
                notify_preview();
            });
        for (auto* field : {
                 treatment_primary_, treatment_secondary_, treatment_angle_}) {
            connect(field, &QDoubleSpinBox::valueChanged,
                this, [this] { notify_preview(); });
        }
        connect(treatment_flip_, &QPushButton::toggled,
            this, [this] { notify_preview(); });
        connect(treatment_reverse_, &QPushButton::toggled,
            this, [this] { notify_preview(); });
        for(auto* method:{treatment_method_zima_,
                treatment_method_occt_})
            connect(method,&QCheckBox::toggled,this,
                [this](bool checked) {
                    if(!checked)return;
                    set_edge_groups(edge_groups_);
                    notify_preview();
                });
    }
    // These fields belong to ContainerPlacementSection. Its changed callback
    // above already publishes the pending preview, after updating placement
    // state. Connecting the same fields here evaluates every edit twice.
    // Compare edits against the values represented by the fully constructed
    // controls, rather than against the raw persisted object. Some widgets
    // normalize equivalent values while loading (for example a placement or
    // extent combo). Pressing OK without a user-visible change must therefore
    // remain a no-op and must not create an Undo revision.
    const auto remember = [this](QDoubleSpinBox* field, double persisted) {
        primitive_initial_values_.emplace(field,std::pair{field->value(),persisted});
    };
    using Kind = zima::document::FeatureKind;
    switch(initial_.feature_kind) {
    case Kind::Hole:
        remember(hole_diameter_,initial_.hole.diameter);remember(hole_bore_length_,initial_.hole.bore_length);
        remember(hole_entrance_chamfer_,initial_.hole.entrance_chamfer);remember(hole_exit_chamfer_,initial_.hole.exit_chamfer);
        remember(hole_drill_angle_,initial_.hole.drill_point_angle_degrees);remember(hole_thread_nominal_diameter_,initial_.hole.thread_nominal_diameter);
        remember(hole_thread_pitch_,initial_.hole.thread_pitch);remember(hole_thread_length_,initial_.hole.thread_length);break;


    case Kind::Extrusion:
        remember(profile_plane_offset_,initial_.extrusion.profile_plane_offset);
        remember(thin_thickness_,initial_.extrusion.thin_thickness);
        remember(forward_length_,initial_.extrusion.length_forward);
        remember(reverse_length_,initial_.extrusion.length_reverse);break;
    case Kind::Revolution:
        remember(profile_plane_offset_,initial_.revolution.profile_plane_offset);
        remember(thin_thickness_,initial_.revolution.thin_thickness);
        remember(forward_length_,initial_.revolution.angle_degrees);
        remember(reverse_length_,initial_.revolution.angle_reverse);break;
    case Kind::TwistedSheet: remember(width_,initial_.twisted_sheet.width);
        remember(length_,initial_.twisted_sheet.length);
        remember(radius_,initial_.twisted_sheet.angle_degrees);
        remember(height_,initial_.twisted_sheet.thickness);
        remember(twist_developed_correction_,initial_.twisted_sheet.developed_length_correction);break;
    default: break;
    }
    setProperty("zimaValueLockOwner",QString::fromStdString(initial_.id));
    const auto lock=[this](QDoubleSpinBox* field,const std::string& key){zima::ui::bind_numeric_value_lock(field,key,initial_.value_locks,[this]{notify_preview();});};
    lock(length_,"length");
    lock(width_,"width");
    lock(height_,"height");
    lock(twist_developed_correction_,"developed_length_correction");
    lock(profile_plane_offset_,"profile_offset");
    lock(thin_thickness_,"thin_thickness");
    if(feature_panel_)feature_panel_->bind_side_locks(initial_.value_locks,[this]{notify_preview();});
    lock(reverse_length_,"length_reverse");
    lock(hole_diameter_,"diameter");
    lock(hole_bore_length_,"bore_length");
    lock(hole_drill_angle_,"drill_point_angle");
    lock(hole_exit_chamfer_,"exit_chamfer");
    lock(hole_thread_pitch_,"pitch");
    lock(hole_thread_length_,"thread_length");
    lock(thread_chamfer_angle_,"chamfer_angle");
    lock(thread_profile_diameter_,"bore_diameter");
    lock(thread_runout_factor_,"runout_pitch_factor");
    lock(drill_point_angle_,"angle");
    lock(treatment_primary_,"primary");
    lock(treatment_secondary_,"secondary");
    lock(treatment_angle_,"treatment_angle");
    lock(shell_thickness_,"thickness");
    lock(radius_,initial_.feature_kind==zima::document::FeatureKind::TwistedSheet?"angle":"radius");
    lock(forward_length_,initial_.feature_kind==zima::document::FeatureKind::Revolution?"angle":"length_forward");
    lock(hole_entrance_chamfer_,initial_.feature_kind==zima::document::FeatureKind::Thread?"chamfer_depth":"entrance_chamfer");
    lock(hole_thread_nominal_diameter_,initial_.feature_kind==zima::document::FeatureKind::Thread?"nominal_diameter":"thread_diameter");
    accepted_baseline_ = values();
}

zima::document::HistoryContainer PrimitivePropertiesDialog::values() const {
    // A display's decimal precision never rewrites an untouched model value.
    const auto primitive_value = [this](QDoubleSpinBox* field) {
        const auto saved = primitive_initial_values_.find(field);
        return saved != primitive_initial_values_.end() && field->value() == saved->second.first
            ? saved->second.second : field->value();
    };
    const QString name = name_->text().trimmed();
    auto result = initial_;
    result.name = name.toStdString();
    if(mech_keyway_panel_)result.mech_keyway=mech_keyway_panel_->parameters();
    if(mech_v_pulley_panel_)mech_v_pulley_panel_->apply(result);
    if(mech_groove_panel_)result.mech_groove=mech_groove_panel_->parameters();
    if(mech_spline_panel_)result.mech_spline=mech_spline_panel_->parameters();
    if(mech_gear_panel_)mech_gear_panel_->apply(result);
    if (operation_ != nullptr) {
        result.combine_mode = operation_->currentData().toString() == "subtract"
            ? zima::document::CombineMode::Subtract
            : zima::document::CombineMode::Add;
    }
    if (result.feature_kind == zima::document::FeatureKind::Thread) {
        result.thread.nominal_diameter = hole_thread_nominal_diameter_->value();
        result.thread.pitch = thread_size_->currentIndex() >= 0
            ? thread_size_->currentData(Qt::UserRole+2).toDouble() : initial_.thread.pitch;
        result.thread.profile_diameter = thread_profile_diameter_->value();
        result.thread.custom_profile_diameter =
            thread_custom_profile_diameter_->isChecked();
        const auto standard=thread_standard_->currentData().toString();
        result.thread.standard = standard=="metric"
            ? zima::document::ThreadStandard::Metric
            : standard=="whitworth"
            ? zima::document::ThreadStandard::Whitworth
            : zima::document::ThreadStandard::Pipe;
        result.thread.side = zima::document::ThreadSide::Internal;
        result.thread.enabled = standard != "plain";
        result.thread.bore_length = hole_bore_length_->value();
        result.thread.chamfer_enabled = thread_chamfer_enabled_->isChecked();
        result.thread.chamfer_depth = hole_entrance_chamfer_->value();
        result.thread.chamfer_angle_degrees = thread_chamfer_angle_->value();
        result.hole.drill_point_enabled = hole_drill_point_->isChecked();
        result.hole.drill_point_angle_degrees = hole_drill_angle_->value();
        result.combine_mode = zima::document::CombineMode::Subtract;
        result.thread.designation = thread_size_->currentData().toString().toStdString();
        result.thread.direction = thread_direction_->currentData() == "reverse"
            ? zima::document::ExtrusionDirection::Reverse
            : zima::document::ExtrusionDirection::Forward;
        result.thread.extent_mode = zima::document::ProfileExtentMode::OneSide;
        result.thread.end_condition_forward =
            hole_thread_end_->currentData() == "up_to"
            ? zima::document::EndCondition::UpTo
            : hole_thread_end_->currentData() == "through_all"
                ? zima::document::EndCondition::ThroughAll
                : zima::document::EndCondition::Length;
        result.thread.length_forward = hole_thread_length_->value();
        result.thread.length_end_condition = reverse_end_condition_->currentData()=="up_to"
            ? zima::document::EndCondition::UpTo : zima::document::EndCondition::Length;
        result.thread.runout_pitch_factor = thread_runout_factor_->value();
        result.thread.left_hand = hole_left_hand_->isChecked();
        result.thread.modeled = thread_modeled_->isChecked();
    } else if (result.feature_kind == zima::document::FeatureKind::Hole) {
        const auto end = [](const QComboBox* combo) {
            return combo->currentData() == "up_to"
                ? zima::document::EndCondition::UpTo
                : combo->currentData() == "through_all"
                    ? zima::document::EndCondition::ThroughAll
                    : zima::document::EndCondition::Length;
        };
        const auto type = hole_type_->currentData();
        result.hole.type = type == "metric" ? zima::document::HoleType::MetricThread
            : type == "pipe" ? zima::document::HoleType::PipeThread
            : type == "whitworth" ? zima::document::HoleType::WhitworthThread
            : zima::document::HoleType::Plain;
        result.hole.diameter = primitive_value(hole_diameter_);
        result.hole.bore_end_condition = end(hole_bore_end_);
        result.hole.bore_length = primitive_value(hole_bore_length_);
        result.hole.bore_end_targets = initial_.hole.bore_end_targets;
        result.hole.entrance_chamfer = primitive_value(hole_entrance_chamfer_);
        result.hole.drill_point_enabled = hole_drill_point_->isChecked();
        result.hole.drill_point_angle_degrees = primitive_value(hole_drill_angle_);
        result.hole.exit_chamfer_enabled =
            hole_exit_chamfer_enabled_->isChecked() &&
            !result.hole.drill_point_enabled;
        result.hole.exit_chamfer = primitive_value(hole_exit_chamfer_);
        result.hole.thread_enabled = hole_thread_enabled_->isChecked();
        result.hole.thread_nominal_diameter = primitive_value(hole_thread_nominal_diameter_);
        result.hole.thread_pitch = primitive_value(hole_thread_pitch_);
        result.hole.thread_end_condition = end(hole_thread_end_);
        result.hole.thread_length = result.hole.thread_end_condition ==
                zima::document::EndCondition::ThroughAll
            ? result.hole.bore_length : primitive_value(hole_thread_length_);
        result.hole.left_hand_thread = hole_left_hand_->isChecked();
        result.hole.thread_modeled = thread_modeled_->isChecked();
        zima::document::update_hole_profiles(result.hole);
    } else if (result.feature_kind ==
            zima::document::FeatureKind::DrillPoint) {
        result.combine_mode = zima::document::CombineMode::Subtract;
        result.drill_point.bottom_faces = drill_point_faces_;
        result.drill_point.included_angle_degrees =
            drill_point_angle_->value();
    } else if (result.feature_kind == zima::document::FeatureKind::TwistedSheet) {
        result.twisted_sheet.width=primitive_value(width_);
        result.twisted_sheet.length=primitive_value(length_);
        result.twisted_sheet.angle_degrees=primitive_value(radius_);
        result.twisted_sheet.thickness=primitive_value(height_);
        result.twisted_sheet.developed_length_correction=
            primitive_value(twist_developed_correction_);
        result.twisted_sheet.reverse=twist_direction_->currentData().toBool();
        result.combine_mode=zima::document::CombineMode::Add;
    } else if (result.feature_kind == zima::document::FeatureKind::Feature ||
               result.feature_kind == zima::document::FeatureKind::MechSpline) {
        result.feature=feature_panel_->parameters();
        result.feature.automatic_name=result.name==feature_automatic_name_
            ? feature_automatic_name_ : std::string{};
        result.combine_mode=feature_panel_->subtract()?zima::document::CombineMode::Subtract:zima::document::CombineMode::Add;
    } else if (result.feature_kind == zima::document::FeatureKind::Extrusion) {
        result.extrusion.origin_centerline=origin_centerline_->isChecked();
        result.extrusion.centroid_centerline=centroid_centerline_->isChecked();
        result.extrusion.individual_centroid_centerlines=individual_centroid_centerlines_->isChecked();
        result.extrusion.profile_plane_offset = primitive_value(profile_plane_offset_);
        result.extrusion.profile_source =
            zima::document::ProfileSource::Internal;
        result.extrusion.result_type = result_type_->currentData() == "thin"
            ? zima::document::ProfileResultType::Thin
            : result_type_->currentData() == "surface" ? zima::document::ProfileResultType::Surface
            : zima::document::ProfileResultType::Solid;
        result.extrusion.thin_thickness = primitive_value(thin_thickness_);
        result.extrusion.thin_mode = thin_mode_->currentData() == "other_side"
            ? zima::document::ThinMode::OtherSide
            : thin_mode_->currentData() == "symmetric"
                ? zima::document::ThinMode::Symmetric
                : zima::document::ThinMode::OneSide;
        result.extrusion.extent_mode = extent_mode_->currentData() == "two_sides"
            ? zima::document::ProfileExtentMode::TwoSides
            : extent_mode_->currentData() == "symmetric"
                ? zima::document::ProfileExtentMode::Symmetric
                : zima::document::ProfileExtentMode::OneSide;
        result.extrusion.length_forward = primitive_value(forward_length_);
        // Leave the independent second length in its editor while symmetric
        // mode is active. The preview and saved extent use the first length.
        result.extrusion.length_reverse = sheet_cut_method_&&result.extrusion.extent_mode==
            zima::document::ProfileExtentMode::Symmetric?result.extrusion.length_forward:
            primitive_value(reverse_length_);
        const auto condition = [](const QComboBox* combo) {
            return combo->currentData() == "up_to"
                ? zima::document::EndCondition::UpTo
                : combo->currentData() == "through_all"
                    ? zima::document::EndCondition::ThroughAll
                    : zima::document::EndCondition::Length;
        };
        result.extrusion.end_condition_forward = condition(forward_end_condition_);
        result.extrusion.end_condition_reverse = condition(reverse_end_condition_);
        const QString direction =
            extrusion_direction_->currentData().toString();
        result.extrusion.direction = direction == "reverse"
            ? zima::document::ExtrusionDirection::Reverse
            : zima::document::ExtrusionDirection::Forward;
        // The explicit forward/reverse extents own this operation. A native
        // definition can retain an older auxiliary height; opening Properties
        // alone must not normalize it into a new Undo transaction.
        if(result.extrusion.length_forward!=initial_.extrusion.length_forward||
           result.extrusion.length_reverse!=initial_.extrusion.length_reverse||
           result.extrusion.extent_mode!=initial_.extrusion.extent_mode)
            result.extrusion.height = result.extrusion.extent_mode ==
                zima::document::ProfileExtentMode::OneSide
            ? result.extrusion.length_forward
            : result.extrusion.length_forward + result.extrusion.length_reverse;
        if (result.extrusion.sheet_cut) {
            result.combine_mode = zima::document::CombineMode::Subtract;
            result.extrusion.result_type = zima::document::ProfileResultType::Solid;
            result.extrusion.sheet_cut_clearance = sheet_cut_method_->currentData()=="clearance";
        }
    } else if (result.feature_kind == zima::document::FeatureKind::Revolution) {
        if(origin_centerline_) {
            result.revolution.origin_centerline=origin_centerline_->isChecked();
            result.revolution.centroid_centerline=centroid_centerline_->isChecked();
            result.revolution.individual_centroid_centerlines=individual_centroid_centerlines_->isChecked();
        }
        result.revolution.profile_plane_offset = primitive_value(profile_plane_offset_);
        result.revolution.profile_source =
            zima::document::ProfileSource::Internal;
        result.revolution.result_type = result_type_->currentData() == "thin"
            ? zima::document::ProfileResultType::Thin
            : result_type_->currentData() == "surface" ? zima::document::ProfileResultType::Surface
            : zima::document::ProfileResultType::Solid;
        result.revolution.thin_thickness = primitive_value(thin_thickness_);
        result.revolution.thin_mode = thin_mode_->currentData() == "other_side"
            ? zima::document::ThinMode::OtherSide
            : thin_mode_->currentData() == "symmetric"
                ? zima::document::ThinMode::Symmetric
                : zima::document::ThinMode::OneSide;
        result.revolution.extent_mode = extent_mode_->currentData() == "two_sides"
            ? zima::document::ProfileExtentMode::TwoSides
            : extent_mode_->currentData() == "symmetric"
                ? zima::document::ProfileExtentMode::Symmetric
                : zima::document::ProfileExtentMode::OneSide;
        result.revolution.direction = extrusion_direction_->currentData() == "reverse"
            ? zima::document::ExtrusionDirection::Reverse
            : zima::document::ExtrusionDirection::Forward;
        result.revolution.angle_degrees = primitive_value(forward_length_);
        result.revolution.angle_reverse = primitive_value(reverse_length_);
    } else if (result.feature_kind == zima::document::FeatureKind::Infill) {
        result.infill={static_cast<zima::kernel::InfillPattern>(infill_pattern_->currentIndex()),
            infill_wall_->value(),infill_rib_->value(),infill_pitch_->value()};
    } else if (result.feature_kind == zima::document::FeatureKind::Shell) {
        result.shell.selected_faces = shell_faces_;
        result.shell.thickness = shell_thickness_?shell_thickness_->value():0.;
    } else if(result.feature_kind==zima::document::FeatureKind::Block) {
        if(result.block)result.block->linked=findChild<QCheckBox*>("blockLink")->isChecked();
    } else if (result.feature_kind != zima::document::FeatureKind::MechKeyway &&
               result.feature_kind != zima::document::FeatureKind::MechVPulley &&
               result.feature_kind != zima::document::FeatureKind::MechGroove &&
               result.feature_kind != zima::document::FeatureKind::MechGear &&
               result.feature_kind != zima::document::FeatureKind::ImportedStep &&
               result.feature_kind != zima::document::FeatureKind::SheetForm) {
        const auto mode = treatment_type_->currentData().toString();
        if (result.feature_kind == zima::document::FeatureKind::Fillet) {
            using FilletMode=zima::document::EdgeTreatmentParameters::FilletMode;
            result.edge_treatment.fillet_mode = mode=="linear"?FilletMode::Linear:
                mode=="blend_g2"?FilletMode::BlendG2:mode=="blend_g3"?FilletMode::BlendG3:
                mode=="blend_g4"?FilletMode::BlendG4:FilletMode::Constant;
        } else {
            result.edge_treatment.chamfer_mode = mode == "two_distances"
                ? zima::document::EdgeTreatmentParameters::ChamferMode::TwoDistances
                : mode == "distance_angle"
                    ? zima::document::EdgeTreatmentParameters::ChamferMode::DistanceAngle
                    : zima::document::EdgeTreatmentParameters::ChamferMode::EqualDistance;
        }
        result.edge_treatment.primary_size = treatment_primary_->value();
        result.edge_treatment.secondary_size = treatment_secondary_->value();
        result.edge_treatment.angle_degrees = treatment_angle_->value();
        result.edge_treatment.flip = treatment_flip_->isChecked();
        result.edge_treatment.reverse = treatment_reverse_->isChecked();
        result.edge_treatment.calculation_method=
            treatment_method_occt_->isChecked()
                ?zima::document::EdgeTreatmentParameters::
                    CalculationMethod::Occt
                :zima::document::EdgeTreatmentParameters::
                    CalculationMethod::Zima;
        using Parameters=zima::document::EdgeTreatmentParameters;
        if(edit_mode_&&initial_.edge_treatment.calculation_method==
                Parameters::CalculationMethod::Automatic&&
           result.edge_treatment.calculation_method==displayed_treatment_method(initial_)&&
           result.edge_treatment.fillet_mode==initial_.edge_treatment.fillet_mode&&
           result.edge_treatment.chamfer_mode==initial_.edge_treatment.chamfer_mode)
            result.edge_treatment.calculation_method=Parameters::CalculationMethod::Automatic;
    }
    if (uses_container_placement(result.feature_kind)) {
        result.placement = placement_->numeric_placement();
        const auto placement_references = placement_
            ? placement_->combined_references(3)
            : std::vector<zima::document::ConstructionReference>{};
        result.placement.references = placement_references;
    }
    if(result.feature_kind==zima::document::FeatureKind::Thread &&
            (!edit_mode_ || result.placement.references!=initial_.placement.references))
        zima::workspace::orient_opening_axis(result,sheet_reference_geometry());
    if(result.feature_kind==zima::document::FeatureKind::MechGear)
        zima::document::orient_mech_gear_axis_reference(result);
    if(result.feature_kind==zima::document::FeatureKind::SheetForm) {
        result.placement.references=sheet_form_placement_->references();
        result.sheet_form.support={};
        if(!result.placement.references.empty()) {
            const auto& reference=result.placement.references.front();
            const auto face=std::ranges::find_if(sheet_reference_geometry().triangle_references,[&](const auto& candidate){return
                candidate.owner_id==reference.owner_id&&candidate.semantic_key==reference.semantic_key&&
                candidate.instance_path==reference.instance_path;});
            if(face!=sheet_reference_geometry().triangle_references.end()&&face->sheet_thickness>0&&
               (face->sheet_role==zima::kernel::SheetFaceRole::SideA||face->sheet_role==zima::kernel::SheetFaceRole::SideB)) {
                result.sheet_form.support=*face;result.sheet_form.thickness=face->sheet_thickness;
            }
        }
        // Loading precedes publication of the native reference universe.
        // Keep the exact persisted value until that universe is installed.
        if(sheet_reference_geometry().triangle_references.empty()&&!result.placement.references.empty())
            result.sheet_form.support=initial_.sheet_form.support;
    }
    if(result.feature_kind==zima::document::FeatureKind::Revolution&&result.revolution.sheet_metal) {
        result.combine_mode=zima::document::CombineMode::Add;
        result.revolution.thickness_override=sheet_thickness_override_->isChecked();
        result.revolution.result_type=zima::document::ProfileResultType::Thin;
        result.revolution.profile_plane_offset=0;
    }
    return result;
}

void PrimitivePropertiesDialog::add_edge_reference(
    const zima::kernel::EdgeReference& edge) {
    if (!edge.valid()) return;
    auto edges = initial_.edge_treatment.flattened_edges();
    if (std::find(edges.begin(), edges.end(), edge) == edges.end()) {
        edges.push_back(edge);
    }
    if (edge_list_ != nullptr) set_edge_groups({std::move(edges)});
    notify_preview();
}

void PrimitivePropertiesDialog::set_edge_references(
    std::vector<zima::kernel::EdgeReference> edges) {
    initial_.edge_treatment.routes = edges.empty()
        ? std::vector<EdgeGroup>{}
        : std::vector<EdgeGroup>{std::move(edges)};
    if (edge_list_ != nullptr && edge_groups_.empty()) {
        set_edge_groups(initial_.edge_treatment.routes);
    }
    notify_preview();
}

void PrimitivePropertiesDialog::set_edge_groups(std::vector<EdgeGroup> groups) {
    const bool same_groups=groups==edge_groups_;
    set_edge_groups(std::move(groups),same_groups
        ?edge_display_fragments_
        :std::vector<std::vector<zima::kernel::ViewerEdge>>{});
}

void PrimitivePropertiesDialog::set_edge_groups(std::vector<EdgeGroup> groups,
        std::vector<std::vector<zima::kernel::ViewerEdge>> displayed_fragments) {
    const auto previous_groups=initial_.edge_treatment.routes;
    const auto previous_end_faces=initial_.edge_treatment.route_end_faces;
    edge_groups_ = std::move(groups);
    edge_display_fragments_=std::move(displayed_fragments);
    edge_display_fragments_.resize(edge_groups_.size());
    initial_.edge_treatment.routes = edge_groups_;
    // Properties does not currently author terminal-face choices, but it must
    // preserve an exact persisted choice for an unchanged route. A route edit
    // changes its endpoint contract and therefore clears only that route's
    // terminal choice instead of silently discarding all existing choices.
    initial_.edge_treatment.route_end_faces.assign(edge_groups_.size(),{});
    for(std::size_t index=0;index<edge_groups_.size();++index) {
        const auto previous=std::ranges::find(previous_groups,
            edge_groups_[index]);
        if(previous==previous_groups.end())continue;
        const auto previous_index=static_cast<std::size_t>(
            previous-previous_groups.begin());
        if(previous_index<previous_end_faces.size())
            initial_.edge_treatment.route_end_faces[index]=
                previous_end_faces[previous_index];
    }
    if (edge_list_ == nullptr) return;
    edge_list_->clear();
    if(treatment_method_occt_) {
        treatment_method_occt_->setEnabled(!treatment_type_->currentData().toString().startsWith("blend_g"));
        treatment_method_occt_->setToolTip({});
    }
    for (std::size_t group_index = 0; group_index < edge_groups_.size(); ++group_index) {
        const auto& group = edge_groups_[group_index];
        if (group.empty()) continue;
        const auto& displayed=edge_display_fragments_[group_index];
        for (std::size_t member = 0; member < group.size(); ++member) {
            const auto& edge = group[member];
            auto* item = new QTreeWidgetItem(edge_list_, {QString{},
                QString::fromStdString(edge.owner_id + " / " + edge.semantic_key)});
            item->setData(0, Qt::UserRole, static_cast<uint>(group_index));
            item->setData(0, Qt::UserRole + 1, static_cast<uint>(member));
            item->setSizeHint(0,QSize(34,34));
            auto* action=zima::ui::build_reference_row_indicator([this,group_index,member] {
                if(remove_edge_)remove_edge_(group_index,member);
            });
            action->setObjectName(QString("edgeMemberRemove%1_%2").arg(group_index).arg(member));
            zima::ui::set_reference_row_populated(action,true);
            edge_list_->setItemWidget(item,0,zima::ui::centered_cell_widget(action));
            QStringList fragments;
            for(const auto& fragment:displayed)
                if(zima::kernel::edge_reference_matches_or_descends_from(
                        fragment.reference,edge))
                    fragments.push_back(QString::fromStdString(
                        fragment.reference.owner_id+" / "+
                        fragment.reference.semantic_key));
            if(!fragments.empty())item->setToolTip(1,fragments.join('\n'));
        }
    }
    // The command already owns edge entry throughout its lifetime. This row
    // makes the offered input visible without creating an empty model route.
    auto* offered=new QTreeWidgetItem(edge_list_);
    offered->setText(1,tr("Vybrat referenci"));
    offered->setForeground(1,QColor("#00D1FF"));
    offered->setSizeHint(0,QSize(34,34));
    edge_list_->setItemWidget(offered,0,zima::ui::centered_cell_widget(
        zima::ui::build_reference_row_indicator({})));
    if (restore_route_button_) restore_route_button_->setEnabled(false);
    notify_preview();
}

void PrimitivePropertiesDialog::set_edge_group_callbacks(
    std::function<void(std::size_t, std::optional<std::size_t>)> remove,
    std::function<void(std::size_t)> restore) {
    remove_edge_ = std::move(remove);
    restore_route_ = std::move(restore);
}

bool PrimitivePropertiesDialog::requires_planar_end_target() const {
    return initial_.feature_kind==zima::document::FeatureKind::Thread && active_end_target_side_=="reverse";
}
bool PrimitivePropertiesDialog::allows_skeleton_end_target() const {
    if(initial_.feature_kind!=zima::document::FeatureKind::Feature||assembly_targets_||!feature_panel_)return false;
    const auto value=feature_panel_->parameters();
    return value.type==zima::document::FeatureType::Modeling&&
        value.effective_side(active_end_target_side_=="reverse"?1:0).operation==zima::document::FeatureSideOperation::Extrusion;
}
void PrimitivePropertiesDialog::set_extrusion_end_target(zima::document::ExtrusionParameters::EndTarget value) {
    store_extrusion_target(std::move(value));
}

std::size_t PrimitivePropertiesDialog::active_feature_target_side() const {
    return active_end_target_side_=="reverse"?1u:0u;
}

FeatureUpToTargetDecision PrimitivePropertiesDialog::prepare_feature_up_to_target(
        int target_half_space,std::optional<int> other_half_space) {
    if(target_half_space!=-1&&target_half_space!=1)
        return FeatureUpToTargetDecision::Accepted;
    if(initial_.feature_kind==zima::document::FeatureKind::Extrusion) {
        if(!extrusion_direction_||!extent_mode_||!forward_end_condition_||
                !reverse_end_condition_||
                extent_mode_->currentData()=="symmetric")
            return FeatureUpToTargetDecision::Accepted;
        const std::size_t side=active_feature_target_side();
        const bool current_up_to=(side?reverse_end_condition_:
            forward_end_condition_)->currentData()=="up_to";
        const bool other_up_to=(side?forward_end_condition_:
            reverse_end_condition_)->currentData()=="up_to"&&
            !(side?initial_.extrusion.end_targets_forward:
                initial_.extrusion.end_targets_reverse).empty();
        if(current_up_to&&other_up_to&&other_half_space&&
                *other_half_space==target_half_space)
            return FeatureUpToTargetDecision::SameSideConflict;
        // The forward branch owns the shared legacy Extrusion direction.
        // The reverse branch must not turn it and make both inputs fight.
        if(side!=0||!current_up_to)return FeatureUpToTargetDecision::Accepted;
        const bool reversed=target_half_space<0;
        if(extrusion_direction_->currentData()==
                (reversed?"reverse":"forward"))
            return FeatureUpToTargetDecision::Accepted;
        const QSignalBlocker blocked(extrusion_direction_);
        extrusion_direction_->setCurrentIndex(extrusion_direction_->findData(
            reversed?"reverse":"forward"));
        return FeatureUpToTargetDecision::DirectionChanged;
    }
    if(!feature_panel_||(initial_.feature_kind!=zima::document::FeatureKind::Feature&&
            initial_.feature_kind!=zima::document::FeatureKind::MechSpline))
        return FeatureUpToTargetDecision::Accepted;
    const auto pending=feature_panel_->parameters();
    if(pending.type!=zima::document::FeatureType::Modeling||pending.symmetric)
        return FeatureUpToTargetDecision::Accepted;
    const std::size_t side=active_feature_target_side();
    const auto& current=pending.effective_side(side);
    const auto& other=pending.effective_side(1-side);
    const bool current_up_to=current.operation==zima::document::FeatureSideOperation::Extrusion&&
        current.extrusion_extent==zima::document::EndCondition::UpTo;
    const bool other_up_to=other.operation==zima::document::FeatureSideOperation::Extrusion&&
        other.extrusion_extent==zima::document::EndCondition::UpTo&&!other.targets.empty();
    if(current_up_to&&other_up_to&&other_half_space&&
            *other_half_space==target_half_space)
        return FeatureUpToTargetDecision::SameSideConflict;
    // The second logical branch must retain the direction authored through
    // the shared direction control. Automatically changing it would also
    // reverse Side 1 and make the two inputs fight each other.
    if(side!=0||!current_up_to)return FeatureUpToTargetDecision::Accepted;
    const bool reversed=target_half_space<0;
    if(pending.reversed_sides==reversed)return FeatureUpToTargetDecision::Accepted;
    if(!feature_panel_->set_direction(reversed?-1.:1.))
        return FeatureUpToTargetDecision::DirectionLocked;
    return FeatureUpToTargetDecision::DirectionChanged;
}

std::vector<zima::document::ExtrusionParameters::EndTarget>& PrimitivePropertiesDialog::profile_end_targets(bool reverse) {
    return feature_panel_!=nullptr
        ? feature_panel_->targets(reverse?1:0)
        : reverse?initial_.extrusion.end_targets_reverse:initial_.extrusion.end_targets_forward;
}
ProjectionParameterPanel* PrimitivePropertiesDialog::projection_panel()const {
    return feature_panel_?feature_panel_->projection_panel():nullptr;
}
WrappingParameterPanel* PrimitivePropertiesDialog::wrapping_panel()const {
    return feature_panel_?feature_panel_->wrapping_panel():nullptr;
}
void PrimitivePropertiesDialog::initialize_mech_keyway_placement(const zima::document::Placement& value){
    if(!mech_keyway_panel_||!placement_)return;
    placement_->initialize_from_references(value.references,[](const auto& semantic){return readable_placement_reference_kind(semantic);});
    placement_->initialize_numeric_values(value);
}
const std::vector<zima::document::ExtrusionParameters::EndTarget>& PrimitivePropertiesDialog::profile_end_targets(bool reverse) const {
    return feature_panel_!=nullptr
        ? feature_panel_->targets(reverse?1:0)
        : reverse?initial_.extrusion.end_targets_reverse:initial_.extrusion.end_targets_forward;
}

void PrimitivePropertiesDialog::set_extrusion_target(
    zima::kernel::FaceReference reference, zima::kernel::Vec3 origin,
    zima::kernel::Vec3 normal, std::string label,zima::document::EndTargetKind kind) {
    zima::document::ExtrusionParameters::EndTarget target;
    target.kind = kind;
    target.reference = std::move(reference);
    target.label = label.empty()
        ? target.reference.owner_id + " / " + target.reference.semantic_key
        : std::move(label);
    target.fallback_origin = origin;
    target.fallback_normal = normal;
    store_extrusion_target(std::move(target));
}

void PrimitivePropertiesDialog::set_edge_route_start_vertices(
    std::vector<zima::kernel::VertexReference> vertices) {
    initial_.edge_treatment.route_start_vertices = std::move(vertices);
}

bool PrimitivePropertiesDialog::retains_unbound_treatment_ends(std::size_t route) const {
    if(!edit_mode_||!accepted_baseline_||route>=initial_.edge_treatment.routes.size())return false;
    const auto& authored=accepted_baseline_->edge_treatment;
    const auto found=std::ranges::find(authored.routes,initial_.edge_treatment.routes[route]);
    if(found==authored.routes.end())return false;
    const auto index=static_cast<std::size_t>(found-authored.routes.begin());
    if(index>=authored.route_end_faces.size())return true;
    const auto& ends=authored.route_end_faces[index];
    using Mode=zima::document::EdgeTreatmentParameters::RouteEndMode;
    return (!ends.first_vertex.valid()&&ends.first_mode==Mode::NoCut&&!ends.first.valid())||
        (!ends.last_vertex.valid()&&ends.last_mode==Mode::NoCut&&!ends.last.valid());
}

void PrimitivePropertiesDialog::set_edge_route_end_vertices(
        std::size_t route,zima::kernel::VertexReference first,
        zima::kernel::VertexReference last) {
    auto& ends=initial_.edge_treatment.route_end_faces;
    ends.resize(initial_.edge_treatment.routes.size());
    if(route>=ends.size())return;
    auto previous=ends[route];
    const auto assign=[&](zima::kernel::VertexReference vertex,
            zima::document::EdgeTreatmentParameters::RouteEndMode& mode,
            zima::kernel::FaceReference& face) {
        if(vertex.valid()&&vertex==previous.first_vertex) {
            mode=previous.first_mode;
            face=std::move(previous.first);
        } else if(vertex.valid()&&vertex==previous.last_vertex) {
            mode=previous.last_mode;
            face=std::move(previous.last);
        } else {
            // A changed physical endpoint resumes the established automatic
            // local-boundary trim. NoCut is only an explicit user decision.
            // CLI-authored NoCut without endpoint bindings is a valid native
            // choice. Learning its display endpoints is not a request for Cut.
            mode=retains_unbound_treatment_ends(route)
                ?zima::document::EdgeTreatmentParameters::RouteEndMode::NoCut
                :zima::document::EdgeTreatmentParameters::RouteEndMode::Cut;
            face={};
        }
    };
    auto& current=ends[route];
    current.first_vertex=std::move(first);
    current.last_vertex=std::move(last);
    assign(current.first_vertex,current.first_mode,current.first);
    assign(current.last_vertex,current.last_mode,current.last);
}

void PrimitivePropertiesDialog::set_edge_route_end_mode(std::size_t route,
        bool first,
        zima::document::EdgeTreatmentParameters::RouteEndMode mode) {
    set_edge_route_end_modes({{route,first}},mode);
}

void PrimitivePropertiesDialog::set_edge_route_end_modes(
        const std::vector<std::pair<std::size_t,bool>>& route_ends,
        zima::document::EdgeTreatmentParameters::RouteEndMode mode,
        bool initialize_only) {
    if(initialize_only&&std::ranges::any_of(route_ends,[&](const auto& end) {
        return retains_unbound_treatment_ends(end.first);
    }))return;
    set_edge_route_end_choice(route_ends,mode,
        std::vector<zima::kernel::FaceReference>(route_ends.size()));
}

void PrimitivePropertiesDialog::set_edge_route_end_choice(
        const std::vector<std::pair<std::size_t,bool>>& route_ends,
        zima::document::EdgeTreatmentParameters::RouteEndMode mode,
        const std::vector<zima::kernel::FaceReference>& faces) {
    if(faces.size()!=route_ends.size())return;
    auto& ends=initial_.edge_treatment.route_end_faces;
    ends.resize(initial_.edge_treatment.routes.size());
    bool changed{};
    for(std::size_t index=0;index<route_ends.size();++index) {
        const auto [route,first]=route_ends[index];
        if(route>=ends.size())continue;
        auto& current_mode=first?ends[route].first_mode:
            ends[route].last_mode;
        auto& current_face=first?ends[route].first:ends[route].last;
        const auto face=mode==zima::document::
                EdgeTreatmentParameters::RouteEndMode::Cut
            ?faces[index]:zima::kernel::FaceReference{};
        if(current_mode!=mode) {
            current_mode=mode;
            changed=true;
        }
        if(current_face!=face) {
            current_face=face;
            changed=true;
        }
    }
    if(!changed)return;
    set_commit_required(true);
    notify_preview();
}

void PrimitivePropertiesDialog::set_edge_treatment_preview_error(
        const QString& message,bool input_prompt) {
    edge_treatment_preview_error_=message;
    if(error_) {
        error_->setStyleSheet(input_prompt
            ? "color: #4DD811;" : "color: #c64b4b;");
        error_->setText(message);
    }
    if(auto* ok=buttons()->button(QDialogButtonBox::Ok))
        ok->setEnabled(message.isEmpty());
}

void PrimitivePropertiesDialog::set_extrusion_surface_target(
    zima::kernel::FaceReference reference,
    std::vector<zima::kernel::Vec3> triangles, std::string label) {
    zima::document::ExtrusionParameters::EndTarget target;
    target.kind = zima::document::EndTargetKind::Face;
    target.reference = std::move(reference);
    target.label = label.empty()
        ? target.reference.owner_id + " / " + target.reference.semantic_key
        : std::move(label);
    target.fallback_triangles = std::move(triangles);
    store_extrusion_target(std::move(target));
}

void PrimitivePropertiesDialog::store_extrusion_target(
    zima::document::ExtrusionParameters::EndTarget target) {
    const auto label=QString::fromStdString(target.label);
    auto& targets = initial_.feature_kind == zima::document::FeatureKind::Hole
        ? initial_.hole.bore_end_targets
        : initial_.feature_kind == zima::document::FeatureKind::Thread
            ? active_end_target_side_ == "reverse"
                ? initial_.thread.length_end_targets
                : initial_.thread.end_targets_forward
        : active_end_target_side_ == "reverse"
            ? profile_end_targets(true)
            : profile_end_targets(false);
    const auto side=active_end_target_side_=="reverse"?1:0;
    if(initial_.feature_kind==zima::document::FeatureKind::Extrusion&&!targets.empty()&&
            ((targets.front().kind==zima::document::EndTargetKind::Point)!=(target.kind==zima::document::EndTargetKind::Point)))
        throw std::invalid_argument("Clear the Up To targets before switching between a point and faces.");
    if(feature_panel_&&feature_panel_->modeling_limits())
        feature_panel_->limit_table(side)->assign(std::move(target),false);
    else if(feature_panel_)feature_panel_->set_single_target(side,std::move(target));
    else {
        targets.clear();targets.push_back(std::move(target));
    }
    auto* edit = active_end_target_side_ == "reverse"
        ? reverse_end_target_ : forward_end_target_;
    if (edit != nullptr) edit->setText(label);
    if (active_end_target_side_ == "reverse") {
        reverse_end_target_pick_active_ = false;
        if (reverse_end_target_clear_action_)
            reverse_end_target_clear_action_->setEnabled(true);
    } else {
        forward_end_target_pick_active_ = false;
        if (forward_end_target_clear_action_)
            forward_end_target_clear_action_->setEnabled(true);
    }
    refresh_extrusion_target_styles();
    notify_preview();
}

void PrimitivePropertiesDialog::showEvent(QShowEvent* event) {
    zima::ui::PropertiesSubWindow::showEvent(event);
    // A profile may be prepared while Sketcher still owns the View. Measure
    // the visible form after the shared window has settled its controls.
    if(fit_feature_on_show_)QTimer::singleShot(0,this,fit_feature_on_show_);
}

bool PrimitivePropertiesDialog::eventFilter(QObject* watched, QEvent* event) {
    if (drill_point_face_list_ != nullptr &&
        watched == drill_point_face_list_->viewport() &&
        event->type() == QEvent::MouseButtonPress) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton &&
            request_drill_point_face_selection_ &&
            !drill_point_face_list_->indexAt(mouse->position().toPoint()).isValid()) {
            request_drill_point_face_selection_();
        }
    }
    if (shell_face_list_ != nullptr &&
        watched == shell_face_list_->viewport() &&
        event->type() == QEvent::MouseButtonPress) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton &&
            request_shell_face_selection_ &&
            !shell_face_list_->indexAt(mouse->position().toPoint()).isValid()) {
            request_shell_face_selection_();
        }
    }
    if ((watched == forward_end_target_ || watched == reverse_end_target_) &&
        event->type() == QEvent::MouseButtonPress) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton) {
            const std::string side = watched == reverse_end_target_
                ? "reverse" : "forward";
            const auto& targets = side == "reverse"
                ? profile_end_targets(true)
                : profile_end_targets(false);
            static_cast<void>(targets);
            request_extrusion_target(side);
            event->accept();
            return true;
        }
    }
    return PropertiesSubWindow::eventFilter(watched, event);
}

void PrimitivePropertiesDialog::request_extrusion_target(
    const std::string& side) {
    const bool had_highlights = forward_end_target_highlighted_ ||
        reverse_end_target_highlighted_;
    active_end_target_side_ = side;
    forward_end_target_pick_active_ = side == "forward";
    reverse_end_target_pick_active_ = side == "reverse";
    forward_end_target_highlighted_ = false;
    reverse_end_target_highlighted_ = false;
    refresh_extrusion_target_styles();
    if (had_highlights && reference_highlights_changed_)
        reference_highlights_changed_();
    if (extrusion_target_request_) extrusion_target_request_();
}

void PrimitivePropertiesDialog::finish_extrusion_target_entry(bool clear_inspection) {
    if(feature_panel_)for(std::size_t side=0;side<2;++side)
        feature_panel_->limit_table(side)->finish_entry(clear_inspection);
    forward_end_target_pick_active_ = false;
    reverse_end_target_pick_active_ = false;
    refresh_extrusion_target_styles();
}

void PrimitivePropertiesDialog::clear_extrusion_target(
    const std::string& side) {
    const bool was_active = side == "reverse"
        ? reverse_end_target_pick_active_ : forward_end_target_pick_active_;
    auto& targets = initial_.feature_kind == zima::document::FeatureKind::Hole
        ? initial_.hole.bore_end_targets
        : initial_.feature_kind == zima::document::FeatureKind::Thread
            ? side == "reverse" ? initial_.thread.length_end_targets
                                : initial_.thread.end_targets_forward
        : side == "reverse" ? profile_end_targets(true)
                            : profile_end_targets(false);
    if(feature_panel_)feature_panel_->set_single_target(side=="reverse"?1:0,std::nullopt);
    else targets.clear();
    auto* edit = side == "reverse" ? reverse_end_target_ : forward_end_target_;
    if (edit != nullptr) edit->clear();
    if (side == "reverse") {
        reverse_end_target_highlighted_ = false;
        reverse_end_target_pick_active_ = false;
        if (reverse_end_target_clear_action_)
            reverse_end_target_clear_action_->setEnabled(false);
    } else {
        forward_end_target_highlighted_ = false;
        forward_end_target_pick_active_ = false;
        if (forward_end_target_clear_action_)
            forward_end_target_clear_action_->setEnabled(false);
    }
    refresh_extrusion_target_styles();
    if (reference_highlights_changed_) reference_highlights_changed_();
    if (was_active && extrusion_target_cancel_) extrusion_target_cancel_();
    notify_preview();
}

void PrimitivePropertiesDialog::toggle_extrusion_target_highlight(
    const std::string& side) {
    if (side == "reverse") {
        reverse_end_target_highlighted_ = !reverse_end_target_highlighted_;
    } else {
        forward_end_target_highlighted_ = !forward_end_target_highlighted_;
    }
    refresh_extrusion_target_styles();
    if (reference_highlights_changed_) reference_highlights_changed_();
}

void PrimitivePropertiesDialog::refresh_extrusion_target_styles() {
    if(feature_panel_&&!feature_panel_->modeling_limits())for(std::size_t side=0;side<2;++side) {
        auto* edit=side?reverse_end_target_:forward_end_target_;if(!edit)continue;
        const auto& targets=feature_panel_->targets(side);
        edit->setText(targets.size()==1?QString::fromStdString(targets.front().label.empty()?
            targets.front().reference.owner_id+" / "+targets.front().reference.semantic_key:targets.front().label):QString{});
        edit->setPlaceholderText(targets.size()>1?tr("Select exactly one extrusion end reference."):tr("Reference"));
    }
    const auto apply = [](QLineEdit* edit, QToolButton* inspection,
                          bool active, bool highlighted, bool populated) {
        if (edit == nullptr) return;
        const QString background = highlighted
            ? QStringLiteral("background:#4DD811;color:#102027;")
            : QString{};
        const QString border = active
            ? QStringLiteral("border:2px solid #00D1FF;")
            : QStringLiteral("border:1px solid palette(mid);");
        edit->setStyleSheet(QStringLiteral("QLineEdit{%1%2padding:2px 5px}")
            .arg(background, border));
        if (inspection != nullptr) {
            const QSignalBlocker blocked(inspection);
            inspection->setEnabled(populated);
            inspection->setChecked(highlighted && populated);
        }
    };
    apply(forward_end_target_, forward_end_targets_button_,
        forward_end_target_pick_active_, forward_end_target_highlighted_,
        initial_.feature_kind == zima::document::FeatureKind::Hole
            ? !initial_.hole.bore_end_targets.empty()
            : initial_.feature_kind == zima::document::FeatureKind::Thread
                ? !initial_.thread.end_targets_forward.empty()
            : feature_panel_&&!feature_panel_->modeling_limits()?profile_end_targets(false).size()==1:!profile_end_targets(false).empty());
    apply(reverse_end_target_, reverse_end_targets_button_,
        reverse_end_target_pick_active_, reverse_end_target_highlighted_,
        initial_.feature_kind == zima::document::FeatureKind::Thread
            ? !initial_.thread.length_end_targets.empty()
            : feature_panel_&&!feature_panel_->modeling_limits()?profile_end_targets(true).size()==1:!profile_end_targets(true).empty());
}

void PrimitivePropertiesDialog::set_extrusion_target_request(
    std::function<void()> callback) {
    extrusion_target_request_ = std::move(callback);
}

bool PrimitivePropertiesDialog::allows_point_end_target() const {
    const auto pending=values();
    if(pending.feature_kind==zima::document::FeatureKind::Extrusion) {
        const auto& targets=active_end_target_side_=="reverse"?pending.extrusion.end_targets_reverse:pending.extrusion.end_targets_forward;
        return targets.empty()||(targets.size()==1&&targets.front().kind==zima::document::EndTargetKind::Point);
    }
    if(!feature_panel_||pending.feature.type!=zima::document::FeatureType::Modeling)return false;
    const auto side=active_end_target_side_=="reverse"?1:0;
    const auto& ending=pending.feature.sides[side];
    return ending.operation==zima::document::FeatureSideOperation::Extrusion&&
        (ending.targets.empty()||(ending.targets.size()==1&&ending.targets.front().kind==zima::document::EndTargetKind::Point))&&
        feature_panel_->limit_table(side)->active_row().value_or(0)==0;
}

bool PrimitivePropertiesDialog::allows_face_end_target() const {
    const auto pending=values();
    const auto side=active_end_target_side_=="reverse"?1:0;
    if(feature_panel_&&pending.feature.type==zima::document::FeatureType::Modeling) {
        const auto& targets=pending.feature.sides[side].targets;
        return std::ranges::none_of(targets,[](const auto& target){return target.kind==zima::document::EndTargetKind::Point;});
    }
    if(pending.feature_kind==zima::document::FeatureKind::Extrusion) {
        const auto& targets=side?pending.extrusion.end_targets_reverse:pending.extrusion.end_targets_forward;
        return std::ranges::none_of(targets,[](const auto& target){return target.kind==zima::document::EndTargetKind::Point;});
    }
    return true;
}

void PrimitivePropertiesDialog::set_profile_pick_request(
    std::function<void(bool)> callback) {
    profile_pick_request_ = std::move(callback);
}

FeatureAxisInput* PrimitivePropertiesDialog::rotation_axis_input(std::size_t side)const {
    return initial_.feature_kind==zima::document::FeatureKind::Feature&&feature_panel_?feature_panel_->rotation_axis_input(side):nullptr;
}
ProfileSketchInput* PrimitivePropertiesDialog::profile_sketch_input()const {
    return initial_.feature_kind==zima::document::FeatureKind::Feature&&feature_panel_?feature_panel_->profile_input():nullptr;
}
void PrimitivePropertiesDialog::set_linked_sketch(std::optional<zima::document::LinkedSketchSource> source,const QString& label) {
    if(feature_panel_)feature_panel_->set_linked_sketch(std::move(source),label);
}

void PrimitivePropertiesDialog::set_edit_sketch_callback(
    std::function<void(zima::document::HistoryContainer)> callback) {
    edit_sketch_ = std::move(callback);
}

void PrimitivePropertiesDialog::set_commit_required(bool required) {
    commit_required_ = required;
}

void PrimitivePropertiesDialog::set_dimension_layouts(
    const std::vector<zima::kernel::DimensionLayoutEntry>& entries) {
    dimension_layouts_.clear();
    for (const auto& entry : entries)
        if (entry.owner_id == initial_.id) dimension_layouts_.push_back(entry);
}

std::optional<zima::kernel::DimensionLayout> PrimitivePropertiesDialog::pending_dimension_layout(
    const zima::kernel::EdgeReference& reference) const {
    using Kind = zima::document::FeatureKind;
    if ((initial_.feature_kind != Kind::Fillet && initial_.feature_kind != Kind::Chamfer) ||
        reference.owner_id != initial_.id ||
        (reference.semantic_key != "parameter:primary" && reference.semantic_key != "parameter:secondary" &&
         reference.semantic_key != "parameter:treatment_angle")) return {};
    if (const auto* layout = zima::kernel::find_dimension_layout(dimension_layouts_, reference)) return *layout;
    return zima::kernel::DimensionLayout{0,8.0,0,0};
}

bool PrimitivePropertiesDialog::set_pending_dimension_layout(
    const zima::kernel::EdgeReference& reference, zima::kernel::DimensionLayout layout) {
    if (!pending_dimension_layout(reference)) return false;
    zima::kernel::store_dimension_layout(dimension_layouts_, reference, std::move(layout));
    set_commit_required(true);
    notify_preview();
    return true;
}

void PrimitivePropertiesDialog::set_feature_name_provider(
        std::function<std::string(zima::document::FeatureType)> provider) {
    feature_name_provider_=std::move(provider);
}

void PrimitivePropertiesDialog::set_preview_callback(
    std::function<void(const zima::document::HistoryContainer&)> callback) {
    const bool initial_setup = !preview_;
    preview_ = std::move(callback);
    notify_preview();
    // Reference-derived frames and their DOF fields become available only
    // after the first preview. Capture the initial displayed draft here, before
    // user edits, so resolving an axis frame/correction (including equivalent
    // Euler representations) cannot turn unchanged OK into a transaction.
    if(initial_setup && edit_mode_ && uses_container_placement(initial_.feature_kind))
        accepted_baseline_=values();
}

void PrimitivePropertiesDialog::set_profile_sketch_status(const zima::sketcher::Sketch& sketch) {
    if(!profile_status_)return;
    switch(zima::document::profile_status(sketch)) {
        case zima::document::ProfileStatus::Empty:profile_status_->setText(tr("Prázdný"));break;
        case zima::document::ProfileStatus::Open:profile_status_->setText(tr("Otevřený"));break;
        case zima::document::ProfileStatus::Closed:profile_status_->setText(tr("Uzavřený"));break;
        case zima::document::ProfileStatus::Invalid:profile_status_->setText(tr("Neplatný"));break;
    }
}

void PrimitivePropertiesDialog::set_profile_plane_selection(const zima::sketcher::Sketch& sketch,
    std::function<void(zima::sketcher::SketchPlane, bool)> changed) {
    if (!profile_plane_) return;
    for(auto* control:{profile_plane_,feature_axis_direction_})if(control) {
        const QSignalBlocker blocker(control);
        update_automatic_work_plane(control,static_cast<int>(sketch.plane));
        control->setCurrentIndex(control->findData(sketch.plane_auto
            ? QVariant(QStringLiteral("auto"))
            : QVariant(static_cast<int>(sketch.plane))));
        sync_compact_work_plane_selector(control);
        connect(control,&QComboBox::currentIndexChanged,this,[this] {
            // The work-plane mode lives in the owned Sketch rather than the
            // history-container value. Mark it explicitly so unchanged
            // numeric Properties cannot take the normal no-op OK path.
            if(profile_plane_changed_)set_commit_required(true);
        });
    }
    profile_plane_changed_ = std::move(changed);
}

std::optional<std::pair<zima::sketcher::SketchPlane,bool>>
PrimitivePropertiesDialog::profile_plane_selection() const {
    auto* control=feature_panel_&&
            feature_panel_->parameters().type==zima::document::FeatureType::Axis
        ?feature_axis_direction_:profile_plane_;
    if(!control)return std::nullopt;
    return std::pair{
        static_cast<zima::sketcher::SketchPlane>(selected_work_plane(control).toInt()),
        automatic_work_plane(control)};
}

double PrimitivePropertiesDialog::profile_plane_offset() const {
    return profile_plane_offset_ == nullptr ? 0.0 : profile_plane_offset_->value();
}

double PrimitivePropertiesDialog::forward_extent_length() const {
    return forward_length_ == nullptr ? 0.0 : forward_length_->value();
}

double PrimitivePropertiesDialog::reverse_extent_length() const {
    return reverse_length_ == nullptr ? 0.0 : reverse_length_->value();
}

zima::document::ProfileExtentMode
PrimitivePropertiesDialog::profile_extent_mode() const {
    if (extent_mode_ == nullptr)
        return zima::document::ProfileExtentMode::OneSide;
    return extent_mode_->currentData() == "two_sides"
        ? zima::document::ProfileExtentMode::TwoSides
        : extent_mode_->currentData() == "symmetric"
            ? zima::document::ProfileExtentMode::Symmetric
            : zima::document::ProfileExtentMode::OneSide;
}

bool PrimitivePropertiesDialog::extrusion_direction_reversed() const {
    return extrusion_direction_ != nullptr &&
        extrusion_direction_->currentData() == "reverse";
}

void PrimitivePropertiesDialog::set_profile_offset_and_forward_length(
    double offset, double length) {
    if (profile_plane_offset_ == nullptr || forward_length_ == nullptr || profile_plane_offset_->isReadOnly() || forward_length_->isReadOnly()) return;
    const QSignalBlocker offset_blocker(profile_plane_offset_);
    const QSignalBlocker length_blocker(forward_length_);
    profile_plane_offset_->setValue(offset);
    forward_length_->setValue(std::max(0.001, length));
    notify_preview();
}

void PrimitivePropertiesDialog::set_forward_extent_length(double length) {
    if (forward_length_ == nullptr || forward_length_->isReadOnly()) return;
    forward_length_->setValue(std::max(0.001, length));
}

void PrimitivePropertiesDialog::set_forward_extent_and_direction(
        double length, bool reversed) {
    if (forward_length_ == nullptr || extrusion_direction_ == nullptr || forward_length_->isReadOnly()) return;
    // Dragging the angular grip across zero must not reverse an edge-bound roll.
    if(is_sheet_revolution()&&initial_.revolution.sheet_attachment&&reversed!=extrusion_direction_reversed()) {
        set_forward_extent_length(forward_length_->minimum());
        return;
    }
    const QSignalBlocker length_blocker(forward_length_);
    const QSignalBlocker direction_blocker(extrusion_direction_);
    forward_length_->setValue(std::clamp(std::abs(length),
        forward_length_->minimum(), forward_length_->maximum()));
    extrusion_direction_->setCurrentIndex(
        extrusion_direction_->findData(reversed ? "reverse" : "forward"));
    notify_preview();
}

void PrimitivePropertiesDialog::set_reverse_extent_length(double length) {
    if (reverse_length_ == nullptr || reverse_length_->isReadOnly()) return;
    reverse_length_->setValue(std::clamp(std::abs(length),
        reverse_length_->minimum(), reverse_length_->maximum()));
}

void PrimitivePropertiesDialog::set_reverse_extent_and_direction(
        double length, bool reversed) {
    if (reverse_length_ == nullptr || extrusion_direction_ == nullptr || reverse_length_->isReadOnly()) return;
    if(is_sheet_revolution()&&initial_.revolution.sheet_attachment)return;
    const QSignalBlocker length_blocker(reverse_length_);
    const QSignalBlocker direction_blocker(extrusion_direction_);
    reverse_length_->setValue(std::clamp(std::abs(length),
        reverse_length_->minimum(), reverse_length_->maximum()));
    extrusion_direction_->setCurrentIndex(
        extrusion_direction_->findData(reversed ? "reverse" : "forward"));
    notify_preview();
}

std::vector<std::string> PrimitivePropertiesDialog::selected_assembly_targets() const {
    std::vector<std::string> result;
    if(zima::assembly::is_reference_curve_feature(pending_value()))return result;
    if(assembly_targets_)for(int row=0;row<assembly_targets_->count();++row) {
        const auto* item=assembly_targets_->item(row);
        if(item->checkState()==Qt::Checked)result.push_back(item->data(Qt::UserRole).toString().toStdString());
    }
    return result;
}

void PrimitivePropertiesDialog::notify_preview() {
    if(projection_region_required_ && feature_panel_) {
        const auto pending=feature_panel_->parameters();
        if(pending.type!=zima::document::FeatureType::Projection ||
                pending.projection.output!=zima::document::ProjectionOutput::Surface ||
                !pending.projection.regions.empty()) {
            projection_region_required_=false;
            if(error_)error_->clear();
        }
    }
    if(feature_panel_)feature_panel_->update_draft_notice();
    if(placement_ && feature_panel_)
        placement_->set_point_circle_plane_policy(feature_panel_->parameters().type==zima::document::FeatureType::Point);
    auto* active_profile_plane=feature_panel_&&
            feature_panel_->parameters().type==zima::document::FeatureType::Axis
        ? feature_axis_direction_ : profile_plane_;
    if (feature_panel_ && feature_axis_direction_ &&
        active_profile_plane == feature_axis_direction_ && placement_) {
        bool direct_axis = false;
        if (automatic_work_plane(feature_axis_direction_)) {
            const auto references = placement_->combined_references(3);
            const auto direction = std::ranges::find_if(references, [](const auto& ref) {
                return ref.orientation_drives_rotation && !ref.owner_id.empty();
            });
            if (direction != references.end()) {
                const auto matches = [&](const auto& entity) {
                    return entity.reference.owner_id == direction->owner_id &&
                        entity.reference.semantic_key == direction->semantic_key &&
                        entity.reference.instance_path == direction->instance_path;
                };
                direct_axis = direction->use_axis ||
                    (!direction->supports_offset && (std::ranges::any_of(sheet_reference_geometry().axes, matches) ||
                    std::ranges::any_of(sheet_reference_geometry().edges, [&](const auto& edge) {
                        return matches(edge) && (edge.exact_spline
                            ? edge.exact_spline->degree == 1 && edge.exact_spline->poles.size() == 2
                            : edge.points.size() == 2);
                    })));
            }
        }
        feature_panel_->set_axis_plane_offset_available(!direct_axis);
    }
    if (active_profile_plane && profile_plane_changed_)
        profile_plane_changed_(static_cast<zima::sketcher::SketchPlane>(
            selected_work_plane(active_profile_plane).toInt()),
            automatic_work_plane(active_profile_plane));
    if (preview_) preview_(values());
    lock_sheet_form_fields();
    if(mech_groove_panel_&&placement_) {
        // The circumferential command consumes only Axis/Surface entry. Keep
        // the shared placement solver and other commands' modes unchanged.
        for(auto* mode:placement_->reference_table()->findChildren<QComboBox*>()) {
            if(!mode->objectName().startsWith("placementReferenceType"))continue;
            const QSignalBlocker guard(mode);
            if(const int angle=mode->findData(2);angle>=0)mode->removeItem(angle);
            mode->setToolTip({});
        }
    }
}

void PrimitivePropertiesDialog::lock_sheet_form_fields() {
    if(initial_.feature_kind!=zima::document::FeatureKind::SheetForm||!placement_)return;
    // A placed FORM may rotate in its support plane, never tilt away from it.
    for(auto* field:placement_->rotation_offset_fields())field->setEnabled(false);
    for(auto* field:placement_->rotation_fields())field->setEnabled(false);
    const bool corner=zima::document::stored_sheet_form_definition(initial_.sheet_form).corner();
    if(sheet_form_placement_)sheet_form_placement_->set_corner(corner);
    placement_->rotation_fields()[1]->setToolTip(corner?tr("Corner FORM orientation follows the two sheet faces."):QString{});
    if(initial_.sheet_form.support.valid()&&sheet_form_placement_&&
       !sheet_form_placement_->position_reference(0).owner_id.empty()&&!corner) {
        // A FRONT reference leaves the shared absolute local-Y angle free;
        // its local-Y correction is not used by that reference solution.
        placement_->rotation_fields()[1]->setEnabled(true);
    }
    if(auto* flip=findChild<QPushButton*>("containerOrientationFlipButton"))flip->setEnabled(false);
}

void PrimitivePropertiesDialog::replace_sheet_form_definition(zima::document::SheetFormParameters value) {
    // Prepare the entire new wire before touching the pending definition.
    auto preview=zima::document::sheet_form_preview_edges(value);
    value.support=initial_.sheet_form.support;value.thickness=initial_.sheet_form.thickness;
    initial_.sheet_form=std::move(value);sheet_form_preview_=std::move(preview);
    sheet_form_source_->setText(QString::fromStdString(initial_.sheet_form.source_name));
    notify_preview();
}

void PrimitivePropertiesDialog::set_extrusion_target_cancel(
    std::function<void()> callback) {
    extrusion_target_cancel_ = std::move(callback);
}

void PrimitivePropertiesDialog::refresh_edge_treatment_fields() {
    if (treatment_type_ == nullptr) return;
    const bool fillet =
        initial_.feature_kind == zima::document::FeatureKind::Fillet;
    const QString mode = treatment_type_->currentData().toString();
    const bool second = fillet ? mode == "linear" : mode == "two_distances";
    const bool angle = !fillet && mode == "distance_angle";
    const bool blend=fillet&&mode.startsWith("blend_g");
    if(blend&&!treatment_method_zima_->isChecked()) {
        const QSignalBlocker first(treatment_method_occt_),second_method(treatment_method_zima_);
        treatment_method_zima_->setChecked(true);
    }
    treatment_method_occt_->setEnabled(!blend);
    if(fillet)treatment_type_->setToolTip(blend
        ?tr("G2–G4 vyžaduje jednu přímou hranu mezi rovinami. R se měří uprostřed přechodu.")
        :second?tr("ZIMA podporuje jednu otevřenou vnější dráhu mezi kolmými stěnami. Úsečky a kruhové oblouky musí navazovat tečně."):QString{});
    treatment_primary_label_->setText(blend?tr("Poloměr uprostřed R"):fillet
        ? (second ? tr("R1") : tr("Poloměr R")) : tr("Vzdálenost A"));
    treatment_secondary_label_->setText(fillet ? tr("R2") : tr("Vzdálenost B"));
    treatment_secondary_label_->setVisible(second);
    treatment_secondary_->setVisible(second);
    treatment_angle_label_->setVisible(angle);
    treatment_angle_->setVisible(angle);
    treatment_flip_->setVisible(!fillet && mode != "equal_distance");
    treatment_reverse_->setVisible(fillet && second);
}

void PrimitivePropertiesDialog::set_shell_faces(
    std::vector<zima::kernel::FaceReference> faces) {
    shell_faces_ = std::move(faces);
    initial_.shell.selected_faces = shell_faces_;
    if (shell_face_list_ == nullptr) return;
    shell_face_list_->setRowCount(0);
    for (std::size_t index = 0; index < shell_faces_.size(); ++index) {
        shell_face_list_->insertRow(static_cast<int>(index));
        auto* item = new zima::ui::ReferenceCellItem(tr("Plocha %1").arg(index + 1));
        item->set_reference(QString::fromStdString(shell_faces_[index].semantic_key));
        shell_face_list_->setItem(static_cast<int>(index),1,item);
        auto* action=zima::ui::build_reference_row_indicator([this,index]{if(remove_shell_face_)remove_shell_face_(index);});
        zima::ui::set_reference_row_populated(action,true);
        shell_face_list_->setCellWidget(static_cast<int>(index),0,zima::ui::centered_cell_widget(action));
        item->setToolTip(QString::fromStdString(
            shell_faces_[index].owner_id + " / " +
            shell_faces_[index].semantic_key));
    }
    append_face_reference_entry(shell_face_list_);
}

void PrimitivePropertiesDialog::set_shell_source(const std::string& body,const QString& label) {
    if(shell_source_eye_&&initial_.shell.source_body!=body){QSignalBlocker block(shell_source_eye_);shell_source_eye_->setChecked(false);}
    initial_.shell.source_body=body;
    if(!shell_source_table_)return;
    auto* item=static_cast<zima::ui::ReferenceCellItem*>(shell_source_table_->item(0,2));
    const auto text=body.empty()?tr("Aktivní těleso"):label;
    item->setText(text);
    item->set_reference(text);
    item->set_active_input(shell_source_selecting_);
    item->set_inspected(shell_source_inspected());
    zima::ui::set_reference_row_populated(shell_source_table_->cellWidget(0,1)->findChild<QWidget*>(QString{},Qt::FindDirectChildrenOnly),!body.empty());
    shell_source_eye_->setEnabled(!body.empty());
    if(body.empty()){QSignalBlocker block(shell_source_eye_);shell_source_eye_->setChecked(false);item->set_inspected(false);}
}
void PrimitivePropertiesDialog::set_shell_source_callbacks(std::function<void()> select,std::function<void()> clear,std::function<void()> inspect) {
    request_shell_source_=std::move(select);clear_shell_source_=std::move(clear);inspect_shell_source_=std::move(inspect);
}
void PrimitivePropertiesDialog::set_shell_source_selection_active(bool active) {
    shell_source_selecting_=active;
    if(shell_source_table_)static_cast<zima::ui::ReferenceCellItem*>(shell_source_table_->item(0,2))->set_active_input(active);
}
bool PrimitivePropertiesDialog::shell_source_inspected() const {return shell_source_eye_&&shell_source_eye_->isChecked();}
void PrimitivePropertiesDialog::set_shell_source_inspected(bool inspected) {if(shell_source_eye_){QSignalBlocker block(shell_source_eye_);shell_source_eye_->setChecked(inspected);}}

void PrimitivePropertiesDialog::set_drill_point_faces(
        std::vector<zima::kernel::FaceReference> faces,
        const std::vector<QString>& labels) {
    drill_point_faces_ = std::move(faces);
    initial_.drill_point.bottom_faces = drill_point_faces_;
    if (drill_point_face_list_ == nullptr) return;
    drill_point_face_list_->setRowCount(0);
    for (std::size_t index = 0; index < drill_point_faces_.size(); ++index) {
        drill_point_face_list_->insertRow(static_cast<int>(index));
        auto* item = new zima::ui::ReferenceCellItem(
            index < labels.size() && !labels[index].isEmpty() ? labels[index]
                : tr("Dno otvoru %1").arg(index + 1));
        item->set_reference(QString::fromStdString(drill_point_faces_[index].semantic_key));
        drill_point_face_list_->setItem(static_cast<int>(index),1,item);
        auto* action=zima::ui::build_reference_row_indicator([this,index]{if(remove_drill_point_face_)remove_drill_point_face_(index);});
        zima::ui::set_reference_row_populated(action,true);
        drill_point_face_list_->setCellWidget(static_cast<int>(index),0,zima::ui::centered_cell_widget(action));
        item->setToolTip(QString::fromStdString(
            drill_point_faces_[index].owner_id + " / " +
            drill_point_faces_[index].semantic_key));
    }
    append_face_reference_entry(drill_point_face_list_);
    notify_preview();
}

void PrimitivePropertiesDialog::set_drill_point_face_callbacks(
        std::function<void(std::size_t)> remove,
        std::function<void()> request_selection) {
    remove_drill_point_face_ = std::move(remove);
    request_drill_point_face_selection_ = std::move(request_selection);
}

void PrimitivePropertiesDialog::set_drill_point_face_selection_active(
        bool active) {
    if (drill_point_face_list_ == nullptr) return;
    set_face_reference_entry_active(drill_point_face_list_,active);
}

void PrimitivePropertiesDialog::set_shell_face_callbacks(
    std::function<void(std::size_t)> remove,
    std::function<void()> request_selection) {
    remove_shell_face_ = std::move(remove);
    request_shell_face_selection_ = std::move(request_selection);
}

void PrimitivePropertiesDialog::set_shell_face_selection_active(bool active) {
    if (shell_face_list_ == nullptr) return;
    set_face_reference_entry_active(shell_face_list_,active);
}

bool PrimitivePropertiesDialog::submit() {
    if(!edge_treatment_preview_error_.isEmpty()) {
        error_->setText(edge_treatment_preview_error_);
        return false;
    }
    if (name_->text().trimmed().isEmpty()) {
        error_->setText(tr("Název nesmí být prázdný."));
        name_->setFocus();
        return false;
    }
    try {if(feature_panel_)feature_panel_->finish_side_expressions();}
    catch(const std::exception&) {error_->setText(tr("Invalid numeric expression."));return false;}
    auto result = values();
    // Endpoint identities learned solely for node labels/menus remain display
    // data until the user actually chooses an endpoint mode. Preserve authored
    // NoCut slots and terminal ordering when the physical choices are unchanged.
    using Treatment=zima::document::EdgeTreatmentParameters;
    if(edit_mode_&&accepted_baseline_)for(std::size_t route=0;
            route<result.edge_treatment.route_end_faces.size();++route) {
        const auto& authored=accepted_baseline_->edge_treatment;
        if(route>=result.edge_treatment.routes.size())continue;
        const auto found=std::ranges::find(authored.routes,result.edge_treatment.routes[route]);
        if(found==authored.routes.end())continue;
        const auto index=static_cast<std::size_t>(found-authored.routes.begin());
        const auto original=index<authored.route_end_faces.size()
            ?authored.route_end_faces[index]:Treatment::RouteEndFaces{};
        auto& ends=result.edge_treatment.route_end_faces[route];
        const auto same=[](const auto& saved_vertex,auto saved_mode,const auto& saved_face,
                const auto& shown_vertex,auto shown_mode,const auto& shown_face) {
            return saved_mode==shown_mode&&saved_face==shown_face&&
                (saved_vertex.valid()?saved_vertex==shown_vertex:
                    saved_mode==Treatment::RouteEndMode::NoCut&&!saved_face.valid());
        };
        if((same(original.first_vertex,original.first_mode,original.first,ends.first_vertex,ends.first_mode,ends.first)&&
            same(original.last_vertex,original.last_mode,original.last,ends.last_vertex,ends.last_mode,ends.last))||
           (same(original.first_vertex,original.first_mode,original.first,ends.last_vertex,ends.last_mode,ends.last)&&
            same(original.last_vertex,original.last_mode,original.last,ends.first_vertex,ends.first_mode,ends.first)))ends=original;
    }
    if (result.feature_kind == zima::document::FeatureKind::Hole) {
        result.combine_mode = zima::document::CombineMode::Subtract;
        if (result.hole.bore_end_condition ==
                zima::document::EndCondition::UpTo &&
            (result.hole.bore_end_targets.empty() ||
             !result.hole.bore_end_targets.front().reference.valid())) {
            error_->setText(tr("Vyberte cílovou rovinu nebo plochu otvoru."));
            return false;
        }
        if (result.hole.thread_enabled &&
            result.hole.thread_length > result.hole.bore_length) {
            error_->setText(tr(
                "Délka závitu nesmí přesáhnout délku válcové části otvoru."));
            hole_thread_length_->setFocus();
            return false;
        }
    }
    if (result.feature_kind == zima::document::FeatureKind::Thread) {
        const auto missing = [](zima::document::EndCondition condition,
                const auto& targets) {
            return condition == zima::document::EndCondition::UpTo &&
                (targets.empty() || !targets.front().reference.valid());
        };
        if (missing(result.thread.end_condition_forward,
                result.thread.end_targets_forward) ||
            (result.thread.enabled &&
             missing(result.thread.length_end_condition,
                result.thread.length_end_targets))) {
            error_->setText(tr("Vyberte cílovou rovinu nebo plochu závitu."));
            return false;
        }
    }
    if (result.feature_kind == zima::document::FeatureKind::DrillPoint &&
        result.drill_point.bottom_faces.empty() && !edit_mode_) {
        error_->setText(tr("Vyberte alespoň jedno kruhové dno otvoru."));
        return false;
    }
    auto selected_targets=selected_assembly_targets();
    if (assembly_targets_ != nullptr && !zima::assembly::is_reference_curve_feature(result)) {
        if (selected_targets.empty()&&(!feature_panel_||!result.feature.sketch_only())) {
            error_->setText(tr("Vyberte alespoň jednu cílovou komponentu sestavy."));
            return false;
        }
        result.combine_mode = zima::document::CombineMode::Subtract;
    }
    if (result.feature_kind == zima::document::FeatureKind::Extrusion) {
        const auto missing_target = [](zima::document::EndCondition condition,
                                       const auto& targets) {
            return condition == zima::document::EndCondition::UpTo &&
                (targets.empty() || !targets.front().reference.valid());
        };
        if (missing_target(result.extrusion.end_condition_forward,
                           result.extrusion.end_targets_forward) ||
            (result.extrusion.extent_mode ==
                 zima::document::ProfileExtentMode::TwoSides &&
             missing_target(result.extrusion.end_condition_reverse,
                            result.extrusion.end_targets_reverse))) {
            error_->setText(tr("Vyberte bod předchozí skici, rovinu nebo původní plochu."));
            return false;
        }
        if (result.combine_mode != zima::document::CombineMode::Subtract &&
            (result.extrusion.end_condition_forward ==
                 zima::document::EndCondition::ThroughAll ||
             (result.extrusion.extent_mode ==
                  zima::document::ProfileExtentMode::TwoSides &&
              result.extrusion.end_condition_reverse ==
                  zima::document::EndCondition::ThroughAll))) {
            error_->setText(tr("Skrz vše je dostupné pouze pro řez."));
            return false;
        }
    }
    if (!commit_required_ && edit_mode_ && accepted_baseline_ &&
        result == *accepted_baseline_ &&
        selected_targets == accepted_target_baseline_) {
        return true;
    }
    if(result.feature_kind==zima::document::FeatureKind::Feature&&
            result.feature.type==zima::document::FeatureType::Projection&&
            result.feature.projection.output==zima::document::ProjectionOutput::Surface&&
            result.feature.projection.regions.empty()) {
        projection_region_required_=true;
        error_->setText(tr("Select a retained region on the target face before confirming the projection."));
        if(auto* panel=projection_panel())panel->begin_entry(ProjectionParameterPanel::Pick::Region,0);
        return false;
    }
    try {
        commit_(std::move(result), std::move(selected_targets));
    } catch(const zima::kernel::OrderedUpToError& failure) {
        error_->setText(feature_limit_diagnostic(failure));
        return false;
    } catch (const std::exception& failure) {
        error_->setText(QString::fromUtf8(failure.what()));
        return false;
    }
    return true;
}

void PrimitivePropertiesDialog::set_reference_request_callback(
    ReferenceRequestCallback callback) {
    reference_request_ = std::move(callback);
}

void PrimitivePropertiesDialog::set_origin_selection_mode_callback(
        std::function<void(bool)> callback) {
    if (placement_) placement_->set_origin_selection_mode_callback(std::move(callback));
}

void PrimitivePropertiesDialog::set_origin_selection_mode_active(bool active) {
    if (placement_) placement_->set_origin_selection_mode_active(active);
}

void PrimitivePropertiesDialog::set_reference_highlights_changed_callback(
    ReferenceHighlightsChangedCallback callback) {
    reference_highlights_changed_ = std::move(callback);
}

std::set<std::string>
PrimitivePropertiesDialog::highlighted_reference_owner_ids() const {
    auto result = placement_ ? placement_->highlighted_reference_owner_ids()
                             : std::set<std::string>{};
    const auto append_target = [&](bool highlighted, const auto& targets) {
        if (highlighted && !targets.empty() && targets.front().reference.valid())
            result.insert(targets.front().reference.owner_id);
    };
    append_target(forward_end_target_highlighted_,
        initial_.feature_kind == zima::document::FeatureKind::Hole
            ? initial_.hole.bore_end_targets
            : initial_.feature_kind == zima::document::FeatureKind::Thread
                ? initial_.thread.end_targets_forward
            : profile_end_targets(false));
    append_target(reverse_end_target_highlighted_,
        initial_.feature_kind == zima::document::FeatureKind::Thread
            ? initial_.thread.length_end_targets
            : profile_end_targets(true));
    if(feature_panel_)for(std::size_t side=0;side<2;++side) {
        for(const auto& ref:feature_panel_->limit_table(side)->inspected())result.insert(ref.owner_id);
        const auto* axis=feature_panel_->rotation_axis_input(side);
        if(axis->inspected())result.insert(axis->value()->reference.owner_id);
    }
    return result;
}

std::vector<zima::document::ConstructionReference>
PrimitivePropertiesDialog::highlighted_reference_entries() const {
    if(sheet_form_placement_)return sheet_form_placement_->highlighted();
    auto result = placement_ ? placement_->highlighted_reference_entries()
                             : std::vector<zima::document::ConstructionReference>{};
    const auto append_target = [&](bool highlighted, const auto& targets) {
        if (!highlighted || targets.empty() ||
            !targets.front().reference.valid()) return;
        const auto& reference = targets.front().reference;
        result.push_back({reference.instance_path, reference.owner_id,
            reference.semantic_key});
    };
    append_target(forward_end_target_highlighted_,
        initial_.feature_kind == zima::document::FeatureKind::Hole
            ? initial_.hole.bore_end_targets
            : initial_.feature_kind == zima::document::FeatureKind::Thread
                ? initial_.thread.end_targets_forward
            : profile_end_targets(false));
    append_target(reverse_end_target_highlighted_,
        initial_.feature_kind == zima::document::FeatureKind::Thread
            ? initial_.thread.length_end_targets
            : profile_end_targets(true));
    if(feature_panel_)for(std::size_t side=0;side<2;++side) {
        for(const auto& ref:feature_panel_->limit_table(side)->inspected())
            result.push_back({ref.instance_path,ref.owner_id,ref.semantic_key});
        const auto* axis=feature_panel_->rotation_axis_input(side);
        if(axis->inspected())result.push_back(axis->value()->reference);
    }
    return result;
}

void PrimitivePropertiesDialog::lock_sheet_attachment_fields() {
    if(!placement_||!is_sheet_edge_feature())return;
    const bool twist=initial_.feature_kind==zima::document::FeatureKind::TwistedSheet;
    const bool attached=twist?initial_.twisted_sheet.sheet_attachment:initial_.revolution.sheet_attachment;
    const auto refs=placement_->combined_references(3);
    sheet_anchor::refresh(this,twist?"twistedSheet":"sheetRevolution",attached,refs,sheet_reference_geometry());
    if(twist) {
        if(width_)width_->setEnabled(!attached||document::sheet_attachment_at_midpoint(refs));
        if(height_)height_->setEnabled(!attached);
    } else {
        if(!sheet_thickness_override_)return;
        profile_plane_->setEnabled(!attached);
        sheet_anchor::enable_plane(profile_plane_selector_,!attached);
        extrusion_direction_->setEnabled(!attached);
        direction_flip_button_->setEnabled(!attached);
        if(auto* box=findChild<QCheckBox*>("sheetRevolutionSymmetric"))box->setEnabled(!attached);
        if(auto* type=findChild<QComboBox*>("sheetRevolutionSecondType"))
            type->setEnabled(!attached&&extent_mode_->currentData()!="symmetric");
        if(extent_mode_)extent_mode_->setEnabled(!attached);
        if(extent_switch_button_)extent_switch_button_->setEnabled(!attached);
        sheet_thickness_override_->setEnabled(!attached);
        thin_thickness_->setEnabled(!attached&&sheet_thickness_override_->isChecked());
        if(thin_mode_)thin_mode_->setEnabled(!attached);
        if(thin_mode_switch_button_)thin_mode_switch_button_->setEnabled(!attached);
    }
    if(!attached)return;
    for(const auto* name:{"containerOrientationFlipButton","containerOrientationRotateButton"})
        if(auto* button=findChild<QPushButton*>(name))button->setEnabled(false);
    for(auto* field:placement_->rotation_offset_fields())if(field)field->setEnabled(false);
    auto* table=placement_->reference_table();
    for(int row=0;row<table->rowCount();++row) {
        for(int column:{0,2})if(auto* widget=table->cellWidget(row,column))widget->setEnabled(false);
        if(row==1)if(auto* item=table->item(row,1))item->setFlags(item->flags()&~Qt::ItemIsEnabled);
    }
    if(auto* orientation=placement_->orientation_table())for(int row=0;row<orientation->rowCount();++row) {
        for(int column:{0,2,4})if(auto* widget=orientation->cellWidget(row,column))widget->setEnabled(false);
        if(auto* item=orientation->item(row,1))item->setFlags(item->flags()&~Qt::ItemIsEnabled);
    }
}
bool PrimitivePropertiesDialog::sheet_reference_allowed(std::size_t index,const zima::document::ConstructionReference& reference) const {
    if(is_sheet_form()&&index==0) {
        return std::ranges::any_of(sheet_reference_geometry().triangle_references,[&](const auto& face){return
            face.owner_id==reference.owner_id&&face.semantic_key==reference.semantic_key&&
            face.instance_path==reference.instance_path&&reference.instance_path.empty()&&face.surface&&
            face.surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane&&face.sheet_thickness>0&&
            (face.sheet_role==zima::kernel::SheetFaceRole::SideA||face.sheet_role==zima::kernel::SheetFaceRole::SideB);});
    }
    if(is_sheet_form()) {
        if(index>=3||!sheet_form_placement_)return false;
        auto value=values().placement;
        if(value.references.size()!=4)return false;
        const auto support=values().sheet_form.support;
        if(!support.surface)return false;
        const auto normal=zima::kernel::sheet_material::mul(support.surface->axis,support.surface->reversed?-1.:1.);
        if(index==1&&zima::document::stored_sheet_form_definition(initial_.sheet_form).corner()) {
            const auto source=zima::document::stored_sheet_form_definition(initial_.sheet_form);
            return std::ranges::any_of(sheet_reference_geometry().triangle_references,[&](const auto& face){return
                face.owner_id==reference.owner_id&&face.semantic_key==reference.semantic_key&&face.instance_path==reference.instance_path&&
                face.surface&&face.surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane&&
                std::abs(face.sheet_thickness-support.sheet_thickness)<1e-10&&
                (face.sheet_role==zima::kernel::SheetFaceRole::SideA||face.sheet_role==zima::kernel::SheetFaceRole::SideB)&&
                (source.bend_angle||std::abs(zima::kernel::sheet_material::dot(normal,face.surface->axis))<1e-10)&&
                ((!source.part.form_outward&&source.solid_opening_faces.empty())||
                 zima::document::sheet_form_corner_faces_available(support,face,sheet_reference_geometry(),source.bend_angle.has_value()));});
        }
        if(!zima::document::sheet_form_position_reference_available(reference,sheet_reference_geometry(),normal))return false;
        const auto other=index==1?2:1;
        if(!zima::document::sheet_form_position_reference_available(value.references[other],sheet_reference_geometry(),normal))return true;
        auto proposed=reference;proposed.orientation_only=false;proposed.orientation_drives_rotation=false;
        proposed.orientation_role="none";proposed.supports_offset=true;
        proposed.offset=value.references[index].offset;value.references[index]=std::move(proposed);
        return zima::document::resolve_sheet_form_feature_placement(initial_.sheet_form,value,sheet_reference_geometry());
    }
    const bool sheet_feature=initial_.revolution.sheet_metal||
        initial_.feature_kind==zima::document::FeatureKind::TwistedSheet;
    if(!sheet_feature)return true;
    const auto& geometry=sheet_reference_geometry();
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e) {
        return e.reference.owner_id==reference.owner_id&&e.reference.semantic_key==reference.semantic_key&&e.reference.instance_path==reference.instance_path;
    });
    if(edge!=geometry.edges.end()) {
        if(zima::kernel::sheet_edge_role(*edge)==zima::kernel::SheetEdgeRole::Thickness)return false;
        if(index==0&&zima::kernel::sheet_edge_role(*edge)==zima::kernel::SheetEdgeRole::Boundary) {
            try{return zima::document::bend_attachment_profile_direction(zima::document::bend_sheet_references(*edge),geometry).has_value();}
            catch(const std::exception&){return false;}
        }
    }
    const bool attached=initial_.feature_kind==zima::document::FeatureKind::TwistedSheet
        ? initial_.twisted_sheet.sheet_attachment:initial_.revolution.sheet_attachment;
    if(!attached)return true;
    if(index!=2)return false;
    const auto refs=placement_->combined_references(3);if(refs.empty())return false;
    for(const auto& e:geometry.edges)if(e.reference.owner_id==refs[0].owner_id&&e.reference.semantic_key==refs[0].semantic_key&&e.reference.instance_path==refs[0].instance_path) {
        const auto midpoint=zima::kernel::sheet_edge_midpoint_reference(e.reference);
        if(midpoint.owner_id==reference.owner_id&&midpoint.semantic_key==reference.semantic_key&&midpoint.instance_path==reference.instance_path)return true;
        return std::ranges::any_of(e.edge_treatment_endpoint_references,[&](const auto& p){return p.owner_id==reference.owner_id&&p.semantic_key==reference.semantic_key&&p.instance_path==reference.instance_path;});
    }
    return false;
}
zima::document::ConstructionReference PrimitivePropertiesDialog::prepare_reference_candidate(
        std::size_t index,zima::document::ConstructionReference reference) const {
    if(mech_spline_panel_&&index<3&&!entering_whole_origin()) {
        const auto& geometry=sheet_reference_geometry();
        if(index==0) {
            const auto face=std::ranges::find_if(geometry.triangle_references,[&](const auto& f){return
                f.owner_id==reference.owner_id&&f.semantic_key==reference.semantic_key&&f.instance_path==reference.instance_path;});
            if(face!=geometry.triangle_references.end()&&face->surface&&
                    face->surface->kind==zima::kernel::SurfaceGeometry::Kind::Cylinder) {
                reference.use_axis=true;reference.use_angle=false;reference.offset=0.;
                reference.supports_offset=false;reference.orientation_only=false;
                reference.orientation_drives_rotation=false;reference.orientation_role="position_only";
            }
        } else {
            auto references=placement_->combined_references(3);
            const bool other_angle=std::ranges::any_of(references,[&](const auto& ref){
                return ref.use_angle && &ref!=(index<references.size()?&references[index]:nullptr);
            });
            if(!other_angle) {
                auto angular=reference;angular.use_axis=false;angular.use_angle=true;
                angular.orientation_only=false;angular.orientation_drives_rotation=false;
                angular.orientation_role="position_only";angular.supports_offset=true;angular.offset=0.;
                if(const auto frame=zima::document::cylindrical_angle_frame(angular,references,geometry);
                        frame&&frame->on_axis)reference=std::move(angular);
            }
        }
        return reference;
    }
    if(mech_groove_panel_&&!entering_whole_origin()) {
        const auto& faces=sheet_reference_geometry().triangle_references;
        const auto face=std::ranges::find_if(faces,[&](const auto& f){return f.owner_id==reference.owner_id&&
            f.semantic_key==reference.semantic_key&&f.instance_path==reference.instance_path;});
        reference.use_axis=face!=faces.end()&&face->surface&&
            face->surface->kind==zima::kernel::SurfaceGeometry::Kind::Cylinder;
        reference.use_angle=false;reference.orientation_only=false;
        reference.orientation_drives_rotation=false;reference.orientation_role="position_only";
        if(reference.use_axis){reference.offset=0.;reference.supports_offset=false;}
        return reference;
    }
    if(mech_keyway_panel_&&index>0&&index<3&&!entering_whole_origin()) {
        const auto& geometry=sheet_reference_geometry();
        const auto& support=mech_keyway_panel_->parameters().support;
        const auto face=std::ranges::find(geometry.triangle_references,support);
        const auto references=placement_->combined_references(3);
        const bool surface_position=std::ranges::any_of(references,[&](const auto& ref){
            return !ref.use_axis&&!ref.orientation_only&&ref.owner_id==support.owner_id&&ref.semantic_key==support.semantic_key&&ref.instance_path==support.instance_path;
        });
        if(surface_position&&face!=geometry.triangle_references.end()&&face->surface) {
            zima::document::ExtrusionParameters::EndTarget target;
            target.reference={reference.owner_id,reference.semantic_key,reference.instance_path};
            target.kind=zima::document::profile_target_is_datum(target.reference)?zima::document::EndTargetKind::Plane:zima::document::EndTargetKind::Face;
            const auto plane=zima::document::resolve_profile_target(target,geometry);
            if(plane&&(!plane->reference.surface||plane->reference.surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane)) {
                const auto axis=face->surface->axis,normal=plane->fallback_normal;
                const double alignment=std::abs(axis.x*normal.x+axis.y*normal.y+axis.z*normal.z);
                if(alignment<1e-8) {
                    reference.use_angle=true;reference.use_axis=false;reference.supports_offset=true;
                    reference.orientation_only=false;reference.orientation_drives_rotation=false;reference.orientation_role="position_only";
                    reference.offset=zima::document::placement_reference_stored_value(reference,0.);
                }
            }
        }
    }
    const auto* active_profile_plane=feature_panel_&&
            feature_panel_->parameters().type==zima::document::FeatureType::Axis
        ? feature_axis_direction_ : profile_plane_;
    if(!entering_whole_origin()&&active_profile_plane&&automatic_work_plane(active_profile_plane))
        zima::document::prepare_profile_plane_reference(index,reference,placement_->combined_references(3));
    return reference;
}

bool PrimitivePropertiesDialog::set_reference(std::size_t index,
    zima::document::ConstructionReference reference, const QString& label) {
    if (!placement_) return false;
    if(!sheet_reference_allowed(index,reference))return false;
    if(is_sheet_form()&&index==0) {
        const auto face=std::ranges::find_if(sheet_reference_geometry().triangle_references,[&](const auto& candidate){return
            candidate.owner_id==reference.owner_id&&candidate.semantic_key==reference.semantic_key&&
            candidate.instance_path==reference.instance_path;});
        if(face==sheet_reference_geometry().triangle_references.end())return false;
        auto seed=placement_->numeric_placement();
        auto point=zima::kernel::Vec3{seed.x,seed.y,seed.z};
        if(reference.picked_position)point={(*reference.picked_position)[0],(*reference.picked_position)[1],(*reference.picked_position)[2]};
        try {
            auto attached=zima::document::sheet_form_attachment(*face,sheet_form_body_origin_,sheet_reference_geometry(),seed,point);
            // Face selection sets only the support and its normal. Coordinate
            // references belong to the user; retain entered rows on replacement.
            attached.references[1]=sheet_form_placement_->position_reference(1);
            attached.references[2]=sheet_form_placement_->position_reference(2);
            attached.reference_valid=false;
            initial_.sheet_form.support=*face;initial_.sheet_form.thickness=face->sheet_thickness;
            sheet_form_face_entry_=false;
            placement_->initialize_from_references(attached.references,[](const auto& semantic){return readable_placement_reference_kind(semantic);});
            sheet_form_placement_->initialize(attached.references);
            sheet_form_placement_->set_reference(0,reference,label);
            placement_->initialize_numeric_values(attached);error_->clear();notify_preview();return true;
        } catch(const std::exception& failure){error_->setText(tr(failure.what()));return false;}
    }
    if(is_sheet_form()) {
        const bool corner=zima::document::stored_sheet_form_definition(initial_.sheet_form).corner();
        auto current=values().placement;
        if(!corner&&index>0) {
            using namespace zima::kernel::sheet_material;
            const zima::kernel::Vec3 position{current.x,current.y,current.z};
            // Measure in the same native Body frame used by preview and OK.
            // Viewer face packets can choose a different in-plane Euler branch.
            auto probe=values();probe.placement=zima::document::sheet_form_attachment(
                probe.sheet_form.support,sheet_form_body_origin_,sheet_reference_geometry(),current,position);
            probe.placement.references.front()=current.references.front();
            probe.placement.references.back()=current.references.back();
            probe.placement.absolute_rotation_y=0.;
            if(!resolve_sheet_form_draft(probe))return false;
            const auto& frame=probe.placement;
            const zima::kernel::Vec3 angles{frame.rotation_x,frame.rotation_y,frame.rotation_z};
            const auto normal=zima::document::construction_direction_from_local_axis("y",angles);
            const auto same=[&](const auto& r){return r.owner_id==reference.owner_id&&r.semantic_key==reference.semantic_key&&r.instance_path==reference.instance_path;};
            reference.supports_offset=true;
            const auto point=std::ranges::find_if(sheet_reference_geometry().points,[&](const auto& p){return same(p.reference);});
            const bool plane=reference.semantic_key=="plane"||reference.semantic_key.starts_with("plane:")||reference.semantic_key.starts_with("origin:plane:")||
                std::ranges::any_of(sheet_reference_geometry().triangle_references,same);
            if(plane) {
                const auto distance=zima::document::measure_placement_reference_offset(reference,sheet_reference_geometry(),position);
                if(!distance)return false;reference.offset=*distance;
            }else if(point!=sheet_reference_geometry().points.end()) {
                const auto axis=zima::document::construction_direction_from_local_axis(index==1?"x":"z",angles);
                reference.offset=dot(sub(position,point->position),axis);
            }else {
                zima::kernel::Vec3 anchor,direction;
                const auto axis=std::ranges::find_if(sheet_reference_geometry().axes,[&](const auto& a){return same(a.reference);});
                if(axis!=sheet_reference_geometry().axes.end()){anchor=axis->point;direction=axis->direction;}
                else {
                    const auto edge=std::ranges::find_if(sheet_reference_geometry().edges,[&](const auto& e){return same(e.reference);});
                    if(edge==sheet_reference_geometry().edges.end()||edge->points.size()<2)return false;
                    anchor=edge->points.front();direction=sub(edge->points.back(),anchor);
                }
                reference.offset=dot(sub(position,anchor),unit(cross(normal,direction)));
            }
        }
        sheet_form_placement_->set_reference(index,std::move(reference),label,corner);
        if(corner&&index==1) {
            // Consume the ordinary two-plane placement for the pending frame.
            // The station remains free until the third reference is entered.
            const auto rows=sheet_form_placement_->references();auto frame=current;
            auto top=rows[1];top.orientation_only=true;top.orientation_drives_rotation=true;
            top.orientation_role="top";top.flip=!top.flip;
            frame.references={rows[0],rows[1],rows.back(),top};
            frame.absolute_rotation_y=0.;frame.rotation_offset_x=frame.rotation_offset_y=frame.rotation_offset_z=0.;
            if(zima::document::resolve_placement(frame,sheet_reference_geometry()))placement_->initialize_numeric_values(frame);
        }
        error_->clear();notify_preview();return true;
    }
    if((initial_.revolution.sheet_metal||
        initial_.feature_kind==zima::document::FeatureKind::TwistedSheet)&&index==0) {
        const auto edge=std::ranges::find_if(sheet_reference_geometry().edges,[&](const auto& e) {
            return e.reference.owner_id==reference.owner_id&&e.reference.semantic_key==reference.semantic_key&&e.reference.instance_path==reference.instance_path;
        });
        if(edge!=sheet_reference_geometry().edges.end()&&zima::kernel::sheet_edge_role(*edge)==zima::kernel::SheetEdgeRole::Boundary) {
            auto refs=zima::document::bend_sheet_references(*edge);
            if(initial_.feature_kind==zima::document::FeatureKind::TwistedSheet) {
                initial_.twisted_sheet.sheet_attachment=true;
                initial_.twisted_sheet.attachment_material_side=static_cast<int>(
                    *zima::document::bend_attachment_profile_direction(refs,sheet_reference_geometry()));
                initial_.twisted_sheet.thickness_override=false;
                initial_.twisted_sheet.thickness=edge->edge_treatment_side_references.front().sheet_thickness;
                initial_.twisted_sheet.width=edge->measured_length.value_or(
                    edge->points.size()>1?std::sqrt(
                        std::pow(edge->points.back().x-edge->points.front().x,2)+
                        std::pow(edge->points.back().y-edge->points.front().y,2)+
                        std::pow(edge->points.back().z-edge->points.front().z,2)):initial_.twisted_sheet.width);
                {const QSignalBlocker a(width_),b(height_);
                    width_->setValue(initial_.twisted_sheet.width);
                    height_->setValue(initial_.twisted_sheet.thickness);}
            } else {
                initial_.revolution.sheet_attachment=true;initial_.revolution.thickness_override=false;
                // The blocked mode change must also retire any free second side.
                auto* type=findChild<QComboBox*>("sheetRevolutionSecondType");
                auto* symmetric=findChild<QCheckBox*>("sheetRevolutionSymmetric");
                {const QSignalBlocker extent_blocker(extent_mode_),type_blocker(type),symmetry_blocker(symmetric);
                    extent_mode_->setCurrentIndex(extent_mode_->findData("one_side"));
                    type->setCurrentIndex(type->findData("one_side"));
                    symmetric->setChecked(false);}
                reverse_end_row_->setEnabled(false);
                initial_.revolution.thin_thickness=edge->edge_treatment_side_references.front().sheet_thickness;
                {const QSignalBlocker a(sheet_thickness_override_),b(thin_thickness_),c(thin_mode_);
                    sheet_thickness_override_->setChecked(false);thin_thickness_->setValue(initial_.revolution.thin_thickness);
                    thin_mode_->setCurrentIndex(thin_mode_->findData("one_side"));}
            }
            placement_->initialize_from_references(refs,[](const auto& key){return QString::fromStdString(key);});
            lock_sheet_attachment_fields();notify_preview();return true;
        }
    }
    if(initial_.feature_kind==zima::document::FeatureKind::TwistedSheet&&index==2) {
        const auto refs=placement_->combined_references(3);
        if(!refs.empty()) {
            const auto edge=std::ranges::find_if(sheet_reference_geometry().edges,[&](const auto& e) {
                return e.reference.owner_id==refs[0].owner_id&&e.reference.semantic_key==refs[0].semantic_key&&
                    e.reference.instance_path==refs[0].instance_path;
            });
            if(edge!=sheet_reference_geometry().edges.end()&&edge->edge_treatment_endpoint_references.size()==2) {
                const auto& last=edge->edge_treatment_endpoint_references.back();
                reference.flip=reference.owner_id==last.owner_id&&reference.semantic_key==last.semantic_key&&
                    reference.instance_path==last.instance_path;
            }
        }
    }
    reference=prepare_reference_candidate(index,std::move(reference));
    const bool first_plane = index == 0 && reference.supports_offset && !reference.perpendicular_distance;
    const bool point_position_reference = index < 3 &&
        initial_.feature_kind == zima::document::FeatureKind::Feature &&
        feature_panel_ != nullptr &&
        feature_panel_->parameters().type == zima::document::FeatureType::Point;
    QString error;
    // The position row carries the selected orientation role directly.
    // Point does not need a mirrored FRONT/TOP row for that same source.
    // Datum/profile entry updates placement and then its automatic work plane
    // synchronously. Publish only that completed draft. Keep the shared
    // placement notifications and all work-plane state updates in order.
    std::optional<QScopedValueRollback<decltype(preview_)>> datum_preview;
    const bool ordinary_profile=
        (initial_.feature_kind==zima::document::FeatureKind::Extrusion&&!initial_.extrusion.sheet_cut)||
        (initial_.feature_kind==zima::document::FeatureKind::Revolution&&!initial_.revolution.sheet_metal);
    if(profile_plane_ && (ordinary_profile || (initial_.feature_kind==zima::document::FeatureKind::Feature &&
            feature_panel_ &&
            (feature_panel_->parameters().type==zima::document::FeatureType::Point ||
             feature_panel_->parameters().type==zima::document::FeatureType::Axis ||
             feature_panel_->parameters().type==zima::document::FeatureType::Plane))))
        datum_preview.emplace(preview_,decltype(preview_){});
    if (!placement_->set_reference(index, std::move(reference), label, &error,
            !point_position_reference)) {
        if (!error.isEmpty()) error_->setText(error);
        return false;
    }
    if(is_sheet_edge_feature()) {
        if(initial_.feature_kind==zima::document::FeatureKind::TwistedSheet&&
                initial_.twisted_sheet.sheet_attachment&&index==2) {
            const auto refs=placement_->combined_references(3);
            if(!document::sheet_attachment_at_midpoint(refs))
                if(const auto* edge=document::current_sheet_attachment_edge(refs,sheet_reference_geometry()))
                    if(edge->measured_length)width_->setValue(*edge->measured_length);
        }
        lock_sheet_attachment_fields();
    }
    if (profile_plane_ && zima::document::placement_references_use_whole_origin(placement_->combined_references(3))) {
        for(auto* control:{profile_plane_,feature_axis_direction_})if(control)
            update_automatic_work_plane(control,static_cast<int>(zima::sketcher::SketchPlane::XY));
        datum_preview.reset();
        notify_preview();
    } else if (profile_plane_) {
        const auto automatic=static_cast<int>(zima::document::automatic_sketch_work_plane(
            placement_->combined_references(3), sheet_reference_geometry()).value_or(
                zima::sketcher::SketchPlane::XY));
        for(auto* control:{profile_plane_,feature_axis_direction_})if(control)
            update_automatic_work_plane(control,automatic,
                first_plane ? label : QString{});
        datum_preview.reset();
        notify_preview();
    }
    error_->clear();
    refresh_hole_step_state();
    return true;
}

void PrimitivePropertiesDialog::refresh_hole_step_state() {
    if(initial_.feature_kind!=zima::document::FeatureKind::Hole||
       hole_parameters_widget_==nullptr)return;
    const bool entered=edit_mode_||(placement_&&
        !placement_->combined_references(3).empty());
    hole_parameters_widget_->setEnabled(entered);
}

const std::string& PrimitivePropertiesDialog::container_id() const {
    return initial_.id;
}

zima::document::FeatureKind PrimitivePropertiesDialog::feature_kind() const {
    return initial_.feature_kind;
}

bool PrimitivePropertiesDialog::owns_reference_owner(
    const std::string& owner_id) const {
    return owner_id == initial_.id || owner_id == initial_.feature_id ||
        owner_id == initial_.container_origin.id ||
        std::ranges::any_of(initial_.container_origin.children,
            [&](const auto& child) { return child.id == owner_id; });
}

std::vector<zima::document::ConstructionReference>
PrimitivePropertiesDialog::references_without(std::size_t index) const {
    // Replacing FORM's support picks a new insertion point with the common
    // face-hit seed, rather than retaining coordinates constrained to its old face.
    if(initial_.feature_kind==zima::document::FeatureKind::SheetForm&&index==0&&sheet_form_face_entry_)return {};
    if(sheet_form_placement_) {
        auto refs=sheet_form_placement_->references();
        if(index<refs.size())refs.erase(refs.begin()+static_cast<std::ptrdiff_t>(index));
        return refs;
    }
    return placement_ ? placement_->references_without(index)
                       : std::vector<zima::document::ConstructionReference>{};
}

std::size_t PrimitivePropertiesDialog::first_empty_position_index() const {
    if(initial_.feature_kind==zima::document::FeatureKind::SheetForm&&sheet_form_face_entry_)return 0;
    if(sheet_form_placement_)return sheet_form_placement_->first_empty();
    return placement_ ? placement_->first_empty_position_index() : 3;
}

void PrimitivePropertiesDialog::set_active_reference_index(
    std::optional<std::size_t> index) {
    sheet_form_face_entry_=initial_.feature_kind==zima::document::FeatureKind::SheetForm&&index==0;
    if(sheet_form_placement_)sheet_form_placement_->set_active(index);
    if (placement_) placement_->set_active_reference_index(index);
}

void PrimitivePropertiesDialog::set_reference_inspected(
    std::size_t index, bool inspected) {
    if(sheet_form_placement_){sheet_form_placement_->set_inspected(index,inspected);return;}
    if (placement_) placement_->set_reference_inspected(index, inspected);
}

void PrimitivePropertiesDialog::clear_reference_highlights() {
    if(sheet_form_placement_)sheet_form_placement_->clear_highlights();
    if (placement_) placement_->clear_reference_highlights();
    if(feature_panel_)for(std::size_t side=0;side<2;++side) {
        feature_panel_->limit_table(side)->finish_entry(true);
        feature_panel_->rotation_axis_input(side)->finish_entry(true);
    }
    const bool had_target_highlights = forward_end_target_highlighted_ ||
        reverse_end_target_highlighted_;
    forward_end_target_highlighted_ = false;
    reverse_end_target_highlighted_ = false;
    refresh_extrusion_target_styles();
    if (had_target_highlights && reference_highlights_changed_)
        reference_highlights_changed_();
}

void PrimitivePropertiesDialog::set_remaining_translation_dof(int dof) {
    if (!placement_) return;
    placement_->set_remaining_translation_dof(dof);
    remaining_translation_dof_ = placement_->remaining_translation_dof();
}

void PrimitivePropertiesDialog::set_remaining_rotation_dof(int dof) {
    if (!placement_) return;
    if(mech_groove_panel_)dof=0;
    placement_->set_remaining_rotation_dof(dof);
    remaining_rotation_dof_ = placement_->remaining_rotation_dof();
}

void PrimitivePropertiesDialog::set_rotation_constraint_state(
        const zima::document::OrientationConstraintState& state) {
    if (!placement_) return;
    if(mech_groove_panel_){set_remaining_rotation_dof(0);return;}
    placement_->set_rotation_constraint_state(state);
    if(is_sheet_edge_feature())lock_sheet_attachment_fields();
    remaining_rotation_dof_ = placement_->remaining_rotation_dof();
}

void PrimitivePropertiesDialog::set_translation_constraint_state(
    const zima::document::PointConstraintState& state,
    const zima::kernel::Vec3& solution) {
    set_remaining_translation_dof(state.remaining_dof);
    placement_->set_translation_constraint_state(state, solution);
    if(is_sheet_edge_feature())lock_sheet_attachment_fields();
}

void PrimitivePropertiesDialog::set_orientation_base_rotation(
    const zima::kernel::Vec3& rotation, bool constrained) {
    if (!placement_) return;
    placement_->set_orientation_base_rotation(rotation, constrained);
    if(is_sheet_edge_feature())lock_sheet_attachment_fields();
}

void PrimitivePropertiesDialog::set_resolved_rotation(
        const zima::kernel::Vec3& rotation, bool valid) {
    if (!placement_) return;
    placement_->set_resolved_rotation(rotation, valid);
    if(is_sheet_edge_feature())lock_sheet_attachment_fields();
    lock_sheet_form_fields();
}

bool PrimitivePropertiesDialog::open_thread_catalog() {
    if (thread_standard_ == nullptr || thread_size_ == nullptr ||
        thread_standard_->currentData() == "plain") return false;
    if (!thread_catalog_pending_) {
        thread_catalog_pending_=true;
        QTimer::singleShot(0, this,
            &PrimitivePropertiesDialog::show_thread_catalog_after_release);
    }
    return true;
}

void PrimitivePropertiesDialog::show_thread_catalog_after_release() {
    // Opening a popup inside MouseButtonDblClick lets the trailing release
    // outside the combo dismiss it immediately. Wait for that gesture to end.
    if (QApplication::mouseButtons() & Qt::LeftButton) {
        QTimer::singleShot(10, this,
            &PrimitivePropertiesDialog::show_thread_catalog_after_release);
        return;
    }
    thread_catalog_pending_=false;
    if (!isVisible() || thread_standard_->currentData() == "plain") return;
    raise();
    thread_size_->setFocus(Qt::MouseFocusReason);
    thread_size_->showPopup();
}

bool PrimitivePropertiesDialog::set_feature_length_from_drag(std::size_t side,double coordinate,bool baseline_reversed) {
    if(!feature_panel_||!std::isfinite(coordinate))return false;
    const double value=std::copysign(std::max(.001,std::abs(coordinate)),coordinate);
    return feature_panel_->set_signed_length(side,value,baseline_reversed);
}
bool PrimitivePropertiesDialog::set_feature_angle_from_drag(std::size_t side,double angle,bool baseline_reversed) {
    if(!feature_panel_||!std::isfinite(angle))return false;
    const double value=std::copysign(std::max(.001,std::abs(angle)),angle);
    return feature_panel_->set_signed_angle(side,value,baseline_reversed);
}

bool PrimitivePropertiesDialog::set_inline_parameter_value(
    std::string_view key, double value) {
    if(mech_gear_panel_&&(key=="side0_length"||key=="side1_length"||key=="gear_width"))
        return std::isfinite(value)&&value>=0&&mech_gear_panel_->set_width(std::string(key),value);
    const auto set_field = [value](QDoubleSpinBox* field) {
        if (field == nullptr || !field->isEnabled() || field->isReadOnly() || !ui::is_visible_or_collapsed_numeric_editor(field))
            return false;
        field->setValue(value);
        return true;
    };
    if(mech_spline_panel_&&key.starts_with("spline_")) {
        const char* name=key=="spline_minor"?"mechSplineMinor":key=="spline_major"?"mechSplineMajor":key=="spline_cutter"?"mechSplineCutter":key=="spline_offset"?"mechSplineOffset":nullptr;
        auto* field=name?mech_spline_panel_->findChild<QDoubleSpinBox*>(name):nullptr;
        if(!field||!std::isfinite(value)||value<field->minimum()||value>field->maximum())return false;
        return set_field(field);
    }
    if(mech_v_pulley_panel_&&key.starts_with("pulley_")) {
        if(key=="pulley_grooves") {
            auto* field=mech_v_pulley_panel_->findChild<QSpinBox*>("pulley_grooves");
            if(!field||!field->isEnabled()||!std::isfinite(value)||std::floor(value)!=value||value<1||value>1000)return false;
            field->setValue(static_cast<int>(value));return true;
        }
        auto* field=mech_v_pulley_panel_->findChild<QDoubleSpinBox*>(QString::fromStdString(std::string(key)));
        if(!field||!field->isEnabled()||!std::isfinite(value)||value<field->minimum()||value>field->maximum())return false;
        return set_field(field);
    }
    if(mech_groove_panel_&&key.starts_with("groove_")) {
        const char* name=key=="groove_width"?"mechGrooveWidth":key=="groove_depth"?"mechGrooveDepth":key=="groove_radius"?"mechGrooveRadius":
            key=="groove_length"?"mechReliefLength":nullptr;
        auto* field=name?mech_groove_panel_->findChild<QDoubleSpinBox*>(name):nullptr;
        if(!field||!std::isfinite(value)||value<field->minimum()||value>field->maximum())return false;
        return set_field(field);
    }
    if(mech_keyway_panel_&&key.starts_with("mech_")) {
        const char* name=key=="mech_length"?"mechKeyLength":
            key=="mech_forward_length"?"mechKeyLength0":key=="mech_reverse_length"?"mechKeyLength1":
            key=="mech_forward_correction"?"mechKeyCorrection0":key=="mech_reverse_correction"?"mechKeyCorrection1":nullptr;
        auto* field=name?mech_keyway_panel_->findChild<QDoubleSpinBox*>(name):nullptr;
        if(!field||!std::isfinite(value)||value<field->minimum()||value>field->maximum())return false;
        return set_field(field);
    }
    if(initial_.feature_kind==zima::document::FeatureKind::TwistedSheet&&(key=="length"||key=="angle")) {
        auto* field=key=="length"?length_:radius_;
        if(!field||!std::isfinite(value)||value<field->minimum()||value>field->maximum())return false;
        return set_field(field);
    }
    if (initial_.feature_kind == zima::document::FeatureKind::Thread) {
        if (key == "bore_length") return set_field(hole_bore_length_);
        if (key == "chamfer_depth") return set_field(hole_entrance_chamfer_);
        if (key == "chamfer_angle") return set_field(thread_chamfer_angle_);
        if (key == "drill_point_angle") return set_field(hole_drill_angle_);
        if (key == "thread_length" || key == "length_forward")
            return set_field(hole_thread_length_);
        if (key == "bore_diameter") {
            if (thread_standard_->currentData() == "plain")
                return set_field(hole_thread_nominal_diameter_);
            return false;
        }
    }
    constexpr std::string_view placement_prefix{"placement:"};
    if (key.starts_with(placement_prefix)) {
        key.remove_prefix(placement_prefix.size());
        if (key == "x") return set_field(translation_[0]);
        if (key == "y") return set_field(translation_[1]);
        if (key == "z") return set_field(translation_[2]);
        if (key == "rotation_x" || key == "rotation_y" ||
            key == "rotation_z") {
            if (placement_ == nullptr) return false;
            const std::size_t index = key == "rotation_x" ? 0
                : key == "rotation_y" ? 1 : 2;
            if (placement_->rotation_fields()[index] && placement_->rotation_fields()[index]->isEnabled() && placement_->rotation_fields()[index]->isReadOnly()) return false;
            if (set_field(placement_->rotation_fields()[index])) return true;
            return set_field(placement_->rotation_offset_fields()[index]);
        }
        constexpr std::string_view reference_prefix{"reference_offset:"};
        if (!key.starts_with(reference_prefix) || placement_ == nullptr)
            return false;
        const auto suffix = key.substr(reference_prefix.size());
        if (suffix.empty()) return false;
        std::size_t index{};
        for (const char digit : suffix) {
            if (digit < '0' || digit > '9') return false;
            index = index * 10 + static_cast<std::size_t>(digit - '0');
        }
        if(sheet_form_placement_)return sheet_form_placement_->set_reference_offset(index,value);
        return placement_->set_reference_offset(index, value);
    }
    if (feature_panel_) {
        if(key=="relief_depth") {
            const auto p=feature_panel_->parameters();
            if(p.type==document::FeatureType::Projection&&p.projection.output==document::ProjectionOutput::Relief)
                return set_field(feature_panel_->projection_panel()->findChild<QDoubleSpinBox*>("projectionHeight"));
            if(p.type==document::FeatureType::Wrapping&&p.wrapping.output==document::WrappingOutput::Relief)
                return set_field(feature_panel_->wrapping_panel()->findChild<QDoubleSpinBox*>("wrappingHeight"));
            return false;
        }
        if(key=="direction") {
            if(value!=1.&&value!=-1.)return false;
            return set_field(feature_panel_->direction_control());
        }
        if(key=="side0_length")return feature_panel_->set_signed_length(0,value);
        if(key=="side1_length")return feature_panel_->set_signed_length(1,value);
        if(key=="side0_angle"||key=="side1_angle") {
            const auto side=key=="side0_angle"?0:1;
            if(feature_panel_->parameters().sides[side].operation==zima::document::FeatureSideOperation::Revolution)
                return feature_panel_->set_signed_angle(side,value);
            return set_field(feature_panel_->side_angle(side));
        }
        if(key=="side0_draft_angle")return set_field(feature_panel_->side_draft(0));
        if(key=="side1_draft_angle")return set_field(feature_panel_->side_draft(1));
        const auto pending=feature_panel_->parameters();
        for(std::size_t side=0;side<2;++side) {
            const auto& ending=pending.sides[side];
            const auto prefix=side==0?"side0_up_to_":"side1_up_to_";
            const auto expected=std::string(prefix)+(ending.operation==zima::document::FeatureSideOperation::Revolution?
                "angle_correction":"length_correction");
            if(key==expected)return set_field(feature_panel_->side_correction(side));
        }
    }
    if (key == "length") return set_field(length_);
    if (key == "width") return set_field(width_);
    if (key == "height") return set_field(height_);
    if (key == "radius") return set_field(radius_);
    if (key == "length_forward") return set_field(forward_length_);
    if (key == "length_reverse" && extent_mode_ != nullptr &&
        extent_mode_->currentData() == "symmetric") {
        return set_field(forward_length_);
    }
    if (key == "length_reverse") return set_field(reverse_length_);
    if (key == "profile_offset") return set_field(profile_plane_offset_);
    if(initial_.feature_kind==zima::document::FeatureKind::TwistedSheet) {
        if(key=="twist_direction"&&twist_direction_&&(value==0.||value==1.)) {
            twist_direction_->setCurrentIndex(value==1.?1:0);return true;
        }
        if(key=="thickness")return set_field(height_);
        if(key=="angle")return set_field(radius_);
        if(key=="developed_length_correction")return set_field(twist_developed_correction_);
    }
    if (key == "thickness") return set_field(shell_thickness_);
    if (key == "thin_thickness") return set_field(thin_thickness_);
    if (key == "thread_nominal_diameter")
        return set_field(hole_thread_nominal_diameter_);
    if (key == "thread_length") return set_field(hole_thread_length_);
    if (key == "included_angle" || (key=="angle" && initial_.feature_kind==zima::document::FeatureKind::DrillPoint)) return set_field(drill_point_angle_);
    if (key == "angle") return set_field(forward_length_);
    if (key == "size" || key == "primary") return set_field(treatment_primary_);
    if (key == "secondary") return set_field(treatment_secondary_);
    if (key == "treatment_angle") return set_field(treatment_angle_);
    return false;
}

}  // namespace zima::app
