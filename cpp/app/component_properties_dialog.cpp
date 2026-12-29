#include <zima/ui/numeric_value_lock.hpp>
#include <zima/ui/numeric_placement_toggle.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include "component_properties_dialog.hpp"
#include <zima/assembly/gear_alignment.hpp>
#include "resource_icon.hpp"
#include "tab_close_button.hpp"

#include <zima/ui/reference_cell.hpp>
#include <zima/assembly/component_positions.hpp>

#include <QComboBox>
#include <QTabBar>
#include <QMenu>
#include <QPainter>
#include <QAction>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <exception>
#include <string_view>

namespace zima::app {

namespace {

// Direction is the existing exact, locked zero-angle relation. Keep the
// persisted angle/Flip representation so published native readers retain its
// mathematical meaning; no second constraint or storage flag is needed.
constexpr int direction_type = 100;
bool direction_reference(const zima::assembly::ComponentPlacementReference& row) {
    return row.mate_type==zima::assembly::MateKind::PlaneAngle &&
        row.offset==0. && row.offset_locked && !row.lower_limit && !row.upper_limit;
}

void fixed_assembly_step(ui::UnitDoubleSpinBox* field) {
    // Assembly placement steps are one canonical mm/degree in either direction,
    // including zero. Text entry and display units retain their full precision.
    field->setProperty("zimaFixedNumericStep",true);
    field->setSingleStep(1./field->native_per_unit());
}

const char* mate_type_label(zima::assembly::MateKind kind) {
    switch (kind) {
    case zima::assembly::MateKind::PlaneCoincident: return QT_TR_NOOP("Vzdálenost");
    case zima::assembly::MateKind::AxisCoincident: return QT_TR_NOOP("Osa");
    case zima::assembly::MateKind::PointCoincident: return QT_TR_NOOP("Bod");
    case zima::assembly::MateKind::PlaneAngle: return QT_TR_NOOP("Úhel ploch");
    case zima::assembly::MateKind::Tangent: return QT_TR_NOOP("Tečná");
    case zima::assembly::MateKind::GearTeeth: return QT_TR_NOOP("Tooth contact");
    }
    return QT_TR_NOOP("Vzdálenost");
}

bool mate_type_accepts(zima::assembly::MateKind type, zima::assembly::MateReferenceKind kind) {
    using namespace zima::assembly;
    if(type==MateKind::Tangent)return is_round_surface_reference(kind) || kind==MateReferenceKind::Face;
    if (is_point_reference(kind)) return type == MateKind::PointCoincident;
    if (is_axis_reference(kind)) return type == MateKind::AxisCoincident;
    return type == MateKind::PlaneCoincident || type == MateKind::PlaneAngle;
}

void match_reference_type(zima::assembly::ComponentPlacementReference& row) {
    using namespace zima::assembly;
    if(row.mate_type==MateKind::GearTeeth)return;
    if(!row.component_reference.owner_id.empty() && !row.target_reference.owner_id.empty() &&
            point_support_pair(row.component_reference.kind,row.target_reference.kind)) {
        row.mate_type=MateKind::PointCoincident;row.flip=false;row.offset=0.;row.offset_locked=true;
        row.lower_limit.reset();row.upper_limit.reset();return;
    }
    if(!row.component_reference.owner_id.empty() && !row.target_reference.owner_id.empty() &&
        round_plane_pair(row.component_reference.kind,row.target_reference.kind)) {
        if(row.mate_type!=MateKind::Tangent)row.flip=false;
        row.mate_type=MateKind::Tangent;row.offset=0;row.offset_locked=true;
        row.lower_limit.reset();row.upper_limit.reset();return;
    }
    const auto& source = row.component_reference.owner_id.empty() ? row.target_reference : row.component_reference;
    const bool complete=!row.component_reference.owner_id.empty() && !row.target_reference.owner_id.empty();
    if (source.owner_id.empty() || (mate_type_accepts(row.mate_type, source.kind) &&
        !(complete && row.mate_type==MateKind::Tangent))) return;
    row.mate_type = is_point_reference(source.kind) ? MateKind::PointCoincident :
        is_axis_reference(source.kind) ? MateKind::AxisCoincident : MateKind::PlaneCoincident;
    row.offset = 0; row.offset_locked=false; row.lower_limit.reset(); row.upper_limit.reset(); row.flip = false;
}

bool mate_type_is_angular(zima::assembly::MateKind kind) {
    return kind == zima::assembly::MateKind::PlaneAngle;
}

// The lower-stop control grows toward the negative side with its up arrow.
// This command-local convention must not reverse other numeric fields.
class MateLowerLimitSpinBox final : public ui::UnitDoubleSpinBox {
public:
    using ui::UnitDoubleSpinBox::UnitDoubleSpinBox;
    void setValue(double number) { negative_zero_=std::signbit(number);ui::UnitDoubleSpinBox::setValue(number);refresh_text(); }
    double value()const {const auto number=ui::UnitDoubleSpinBox::value();return number==0.&&negative_zero_?-0.:number;}
protected:
    QString textFromValue(double number)const override {
        auto text=ui::UnitDoubleSpinBox::textFromValue(number);
        if(number==0.&&negative_zero_&&!text.startsWith(locale().negativeSign()))text.prepend(locale().negativeSign());
        return text;
    }
    double valueFromText(const QString& text)const override {
        negative_zero_=without_units(text).startsWith(locale().negativeSign());
        const auto number=ui::UnitDoubleSpinBox::valueFromText(text);
        return number==0.&&negative_zero_?-0.:number;
    }
    void stepBy(int steps)override {
        if(!steps||isReadOnly()||!hasAcceptableInput())return;
        interpretText();const double before=value(),next=before-static_cast<double>(steps);
        setValue(next==0.?std::copysign(0.,before):next);selectAll();
    }
    StepEnabled stepEnabled()const override {
        if(isReadOnly())return StepNone;
        StepEnabled result=StepNone;if(value()>minimum())result|=StepUpEnabled;if(value()<maximum())result|=StepDownEnabled;return result;
    }
private:
    mutable bool negative_zero_{true};
};

class MateLimitsDialog final : public zima::ui::PropertiesSubWindow {
public:
    using Commit = std::function<void(std::optional<double>, std::optional<double>)>;

    MateLimitsDialog(const zima::assembly::ComponentPlacementReference& row,
        Commit commit, QWidget* parent)
        : PropertiesSubWindow(tr("Meze mate"), parent),
          current_value_(row.offset), commit_(std::move(commit)) {
        setObjectName("mateLimitsDialog");
        const bool angular = mate_type_is_angular(row.mate_type);
        const auto quantity=angular?ui::InputQuantity::Angle:ui::InputQuantity::Length;
        auto* form = new QFormLayout;
        current_ = new ui::UnitDoubleSpinBox(quantity,this);
        lower_enabled_ = new QCheckBox(this);
        lower_ = new MateLowerLimitSpinBox(quantity,this);
        upper_enabled_ = new QCheckBox(this);
        upper_ = new ui::UnitDoubleSpinBox(quantity,this);
        for (auto* field : {current_, static_cast<QDoubleSpinBox*>(lower_), upper_}) {
            fixed_assembly_step(static_cast<ui::UnitDoubleSpinBox*>(field));
            field->setObjectName(field == current_ ? "mateCurrentValue" :
                field == lower_ ? "mateLowerLimit" : "mateUpperLimit");
            field->setRange(-1'000'000'000.0,1'000'000'000.0);
        }
        current_->setValue(row.offset);
        current_->setReadOnly(true);
        current_->setButtonSymbols(QAbstractSpinBox::NoButtons);
        lower_enabled_->setObjectName("mateLowerEnabled");
        upper_enabled_->setObjectName("mateUpperEnabled");
        lower_enabled_->setChecked(row.lower_limit.has_value());
        lower_->setValue(row.lower_limit.value_or(-0.));
        lower_->setToolTip(tr("Šipka nahoru snižuje dolní mez; šipka dolů ji zvyšuje."));
        lower_->setEnabled(lower_enabled_->isChecked());
        upper_enabled_->setChecked(row.upper_limit.has_value());
        upper_->setValue(row.upper_limit.value_or(row.offset));
        upper_->setEnabled(upper_enabled_->isChecked());
        connect(lower_enabled_, &QCheckBox::toggled, lower_,
            &QDoubleSpinBox::setEnabled);
        connect(upper_enabled_, &QCheckBox::toggled, upper_,
            &QDoubleSpinBox::setEnabled);
        form->addRow(tr("Hodnota"), current_);
        form->addRow(tr("Horní mez"), limit_row(upper_enabled_, upper_));
        form->addRow(tr("Dolní mez"), limit_row(lower_enabled_, lower_));
        error_ = new QLabel(this);
    error_->setObjectName("componentPlacementError");
    error_->setWordWrap(true);
        error_->setStyleSheet("color:#c64b4b;");
        error_->setWordWrap(true);
        content_layout()->addLayout(form);
        content_layout()->addWidget(error_);
        set_initial_size({340, 250});
    }

protected:
    bool submit() override {
        const std::optional<double> lower = lower_enabled_->isChecked()
            ? std::optional<double>{lower_->value()} : std::nullopt;
        const std::optional<double> upper = upper_enabled_->isChecked()
            ? std::optional<double>{upper_->value()} : std::nullopt;
        if (lower && upper && *lower > *upper) {
            error_->setText(tr("Dolní mez nesmí být větší než horní mez."));
            return false;
        }
        if ((lower && current_value_ < *lower) ||
            (upper && current_value_ > *upper)) {
            error_->setText(tr("Aktuální hodnota musí ležet v zadaných mezích."));
            return false;
        }
        commit_(lower, upper);
        return true;
    }

private:
    QWidget* limit_row(QCheckBox* enabled, QDoubleSpinBox* value) {
        auto* widget = new QWidget(this);
        auto* layout = new QHBoxLayout(widget);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(enabled);
        layout->addWidget(value, 1);
        return widget;
    }

    double current_value_{};
    Commit commit_;
    QDoubleSpinBox* current_{};
    QCheckBox* lower_enabled_{};
    MateLowerLimitSpinBox* lower_{};
    QCheckBox* upper_enabled_{};
    QDoubleSpinBox* upper_{};
    QLabel* error_{};
};

}  // namespace

ComponentPropertiesDialog::ComponentPropertiesDialog(
    const zima::assembly::PartOccurrence& initial,
    CommitCallback commit,
    QWidget* parent)
    : PropertiesSubWindow(initial.source_kind == zima::assembly::ComponentSourceKind::Assembly
          ? tr("Vlastnosti sestavy") : tr("Vlastnosti dílu"), parent),
      initial_(initial), commit_(std::move(commit)),
      placement_references_(initial.placement_references) {
    setAttribute(Qt::WA_DeleteOnClose, true);
    for (auto& row : placement_references_) match_reference_type(row);
    // The three reference columns must remain readable without horizontal
    // compression; match the proven Python component-properties proportions.
    setMinimumWidth(720);
    resize(820, sizeHint().height());
    auto* form = new QFormLayout;
    source_ = new QLineEdit(this);
    source_->setObjectName("componentSourcePath");
    source_->setReadOnly(true);
    auto* browse = source_->addAction(resource_icon("open"), QLineEdit::TrailingPosition);
    browse->setObjectName("componentBrowseSource");
    browse->setToolTip(tr("Zdrojový soubor…"));
    connect(browse, &QAction::triggered, this, [this] { if (source_request_) source_request_(); });
    form->addRow(tr("Zdroj"), source_);
    auto* identity = new QWidget(this);
    auto* identity_layout = new QHBoxLayout(identity);
    identity_layout->setContentsMargins(0, 0, 0, 0);
    auto* icon = new QLabel(identity);
    source_icon_ = icon;
    icon->setPixmap(resource_icon(zima::assembly::is_skeleton(initial) ? "skeleton" :
        initial.source_kind == zima::assembly::ComponentSourceKind::Assembly ? "assembly" : "part").pixmap(24, 24));
    auto* filename = new QLabel(QString::fromStdString(zima::document::path_to_utf8(initial.source_path.filename())), identity);
    source_filename_ = filename;
    filename->setObjectName("componentFileName");
    filename->setTextFormat(Qt::PlainText);
    filename->setTextInteractionFlags(Qt::TextSelectableByMouse);
    filename->setWordWrap(true);
    identity_layout->addWidget(icon);
    identity_layout->addWidget(filename, 1);
    variant_ = new QComboBox(identity);
    variant_->setObjectName("componentVariant");
    variant_->setToolTip(tr("Varianta se vypočítá po potvrzení OK."));
    variant_->setVisible(false);
    identity_layout->addWidget(variant_);
    form->addRow(identity);
    bom_ignore_variant_ = new QCheckBox(tr("V kusovníku ignorovat variantu"), this);
    bom_ignore_variant_->setObjectName("componentBomIgnoreVariant");
    bom_ignore_variant_->setChecked(initial.bom_ignore_variant);
    bom_ignore_variant_->setToolTip(tr("Použít název zdrojového souboru a sloučit jeho označené varianty do jedné položky kusovníku. Strom a geometrie se nemění."));
    form->addRow(bom_ignore_variant_);
    const auto placement = [this](double value, bool angular) {
        auto* field = new ui::UnitDoubleSpinBox(angular?ui::InputQuantity::Angle:ui::InputQuantity::Length,this);
        field->setRange(angular ? -180.0 : -1'000'000.0,
                        angular ? 180.0 : 1'000'000.0);
        fixed_assembly_step(field);
        field->setValue(value);
        field->setObjectName(
            angular ? "componentRotation" : "componentTranslation");
        return field;
    };
    translation_ = {
        placement(initial.placement.x, false),
        placement(initial.placement.y, false),
        placement(initial.placement.z, false),
    };
    rotation_ = {
        placement(initial.placement.rotation_x, true),
        placement(initial.placement.rotation_y, true),
        placement(initial.placement.rotation_z, true),
    };
    setProperty("zimaValueLockOwner",QString::fromStdString(initial_.occurrence_id));
    for(std::size_t i=0;i<3;++i) {
        const std::string axis=i==0?"x":i==1?"y":"z";
        zima::ui::bind_numeric_value_lock(translation_[i],"placement:"+axis,initial_.value_locks,[this]{notify_preview();});
        zima::ui::bind_numeric_value_lock(rotation_[i],"placement:rotation_"+axis,initial_.value_locks,[this]{notify_preview();});
    }
    content_layout()->addLayout(form);

    // Embedded placement reference table -- Python reference design
    // (AssemblyComponentPropertiesDialog): up to four rows entered directly in
    // THIS dialog rather than via separate Mate commands + a "Vazby" tree
    // branch. Columns: [indicator, component reference, target reference,
    // mate type, offset/angle, flip].
    auto* heading = new QLabel(tr("Umístění komponenty"), this);
    auto heading_font = heading->font();
    heading_font.setBold(true);
    heading->setFont(heading_font);
    content_layout()->addWidget(heading);
    if(!initial.derived_copy&&initial.source_kind!=zima::assembly::ComponentSourceKind::Pattern)
        build_position_controls();
    auto* default_origin = new QPushButton(resource_icon("origin-document"), tr("Default Origin"), this);
    default_origin->setObjectName("componentDefaultOriginButton");
    default_origin->setIconSize(QSize(18,18));
    connect(default_origin, &QPushButton::clicked, this, [this] {
        if (default_origin_request_) default_origin_request_();
    });

    placement_table_ = new QTableWidget(0, 9, this);
    placement_table_->setObjectName("componentPlacementTable");
    placement_table_->setHorizontalHeaderLabels({QString(), tr("Tento díl"),
        tr("Cíl"), tr("Typ"), tr("Hodnota"), tr("Obrátit"), QString(),
        tr("Zobrazit díl"), tr("Zobrazit cíl")});
    placement_table_->horizontalHeader()->setSectionResizeMode(
        0, QHeaderView::ResizeToContents);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        1, QHeaderView::Stretch);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        2, QHeaderView::Stretch);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        3, QHeaderView::ResizeToContents);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        4, QHeaderView::ResizeToContents);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        5, QHeaderView::ResizeToContents);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        6, QHeaderView::ResizeToContents);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        7, QHeaderView::ResizeToContents);
    placement_table_->horizontalHeader()->setSectionResizeMode(
        8, QHeaderView::ResizeToContents);
    placement_table_->verticalHeader()->setDefaultSectionSize(34);
    placement_table_->verticalHeader()->setMinimumSectionSize(34);
    placement_table_->setFixedHeight(
        placement_table_->horizontalHeader()->sizeHint().height() + int(assembly::max_component_mates) * 34 +
        placement_table_->frameWidth() * 2);
    zima::ui::install_reference_cell_delegate(placement_table_);
    content_layout()->addWidget(placement_table_);
    connect(placement_table_, &QTableWidget::cellClicked, this,
        [this](int row, int column) {
            if (row < 0 || static_cast<std::size_t>(row) >= component_items_.size())
                return;
            if (column == 1 || column == 2) {
                const bool component_side = column == 1;
                auto* item = component_side
                    ? component_items_[static_cast<std::size_t>(row)]
                    : target_items_[static_cast<std::size_t>(row)];
                if (item == nullptr) return;
                if (reference_request_)
                    reference_request_(static_cast<std::size_t>(row), component_side);
            }
        });

    auto* numeric_panel=new QWidget(this);
    numeric_panel->setObjectName("componentPlacementNumericPanel");
    auto* coordinates = new QHBoxLayout(numeric_panel);
    coordinates->setContentsMargins(0,0,0,0);
    auto* position_column = new QVBoxLayout;
    auto* position_heading = new QLabel(tr("Poloha"), this);
    position_heading->setFont(heading_font);
    position_column->addWidget(position_heading);
    auto* position_form = new QFormLayout;
    position_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    position_form->addRow(tr("X"), translation_[0]);
    position_form->addRow(tr("Y"), translation_[1]);
    position_form->addRow(tr("Z"), translation_[2]);
    position_column->addLayout(position_form);
    coordinates->addLayout(position_column, 1);

    auto* orientation_heading = new QLabel(tr("Natočení"), this);
    auto orientation_heading_font = orientation_heading->font();
    orientation_heading_font.setBold(true);
    orientation_heading->setFont(orientation_heading_font);
    auto* orientation_column = new QVBoxLayout;
    orientation_column->addWidget(orientation_heading);
    auto* orientation_form = new QFormLayout;
    orientation_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    orientation_form->addRow(tr("RX"), rotation_[0]);
    orientation_form->addRow(tr("RY"), rotation_[1]);
    orientation_form->addRow(tr("RZ"), rotation_[2]);
    orientation_column->addLayout(orientation_form);
    coordinates->addLayout(orientation_column, 1);
    auto* placement_controls=new QHBoxLayout;
    placement_controls->addWidget(ui::create_numeric_placement_toggle(numeric_panel));
    auto* other_position=new QPushButton(tr("Other linkage position"),this);
    other_position->setObjectName("otherLinkagePosition");
    other_position->hide();
    placement_controls->addWidget(other_position);
    connect(other_position,&QPushButton::clicked,this,[this,other_position] {
        other_position->setProperty("switchBranch",true);
        notify_preview();
        other_position->setProperty("switchBranch",false);
    });
    placement_controls->addStretch();
    placement_controls->addWidget(default_origin);
    placement_controls->addWidget(ui::create_origin_selection_button(this));
    content_layout()->addLayout(placement_controls);
    content_layout()->addWidget(numeric_panel);
    freedom_ = new QLabel(this);
    freedom_->setObjectName("componentDegreesOfFreedom");
    content_layout()->addWidget(freedom_);

    error_ = new QLabel(this);
    error_->setObjectName("componentPlacementError");
    error_->setStyleSheet("color: #c64b4b;");
    error_->setWordWrap(true);
    content_layout()->addWidget(error_);
    for (auto* field : translation_) {
        connect(field, &QDoubleSpinBox::valueChanged, this,
            [this](double) { notify_preview(); });
    }
    for (auto* field : rotation_) {
        connect(field, &QDoubleSpinBox::valueChanged, this,
            [this](double) { notify_preview(); });
    }

    refresh_placement_table();
    set_solved_placement(initial.placement, initial.grounded
        ? zima::assembly::ComponentConstraintState{0, {false, false, false, false, false, false}}
        : zima::assembly::ComponentConstraintState{});
}

void ComponentPropertiesDialog::set_solved_placement(
    const zima::assembly::ComponentPlacement& placement,
    const zima::assembly::ComponentConstraintState& state) {
    error_->clear();
    const std::array<double, 6> values{placement.x, placement.y, placement.z,
        placement.rotation_x, placement.rotation_y, placement.rotation_z};
    for (std::size_t i = 0; i < values.size(); ++i) {
        auto* field = i < 3 ? translation_[i] : rotation_[i - 3];
        const QSignalBlocker blocked(field);
        field->setValue(values[i]);
        field->setEnabled(state.coordinate_free[i]);
    }
    freedom_->setText(tr("Zbývající stupně volnosti: %1").arg(state.remaining_dof));
    if(fully_constrained_!=(state.remaining_dof==0)) {
        fully_constrained_=state.remaining_dof==0;
        if(active_reference_index_&&!accepts_reference_row(*active_reference_index_))active_reference_index_.reset();
        refresh_placement_table();
    }
}

void ComponentPropertiesDialog::set_placement_error(const QString& message) {
    error_->setText(message);
    freedom_->setText(tr("Konflikt vazeb"));
    for (auto* field : translation_) field->setEnabled(false);
    for (auto* field : rotation_) field->setEnabled(false);
}

namespace {
using namespace zima::assembly;

bool matches_position(const PartOccurrence& item,const ComponentPosition& position) {
    if(!position.mates.empty()||position.references!=item.placement_references)return false;
    const auto& a=item.placement;
    const auto& b=position.placement;
    return std::abs(a.x-b.x)<=1e-8&&std::abs(a.y-b.y)<=1e-8&&std::abs(a.z-b.z)<=1e-8&&
        std::abs(a.rotation_x-b.rotation_x)<=1e-8&&std::abs(a.rotation_y-b.rotation_y)<=1e-8&&
        std::abs(a.rotation_z-b.rotation_z)<=1e-8;
}
}

namespace {
QString next_position_number(const assembly::PartOccurrence& item) {
    qint64 next=1;
    for(const auto& p:item.positions) {
        bool numeric=false;
        const auto n=QString::fromStdString(p.name).toInt(&numeric);
        if(numeric&&n>=next)next=qint64(n)+1;
    }
    return QString("%1").arg(next,2,10,QChar('0'));
}
}

QString ComponentPropertiesDialog::position_status(const assembly::PartOccurrence& item) {
    const auto position=std::ranges::find(item.positions,item.active_position_id,&assembly::ComponentPosition::id);
    const auto label=position==item.positions.end()?next_position_number(item):QString::fromStdString(position->name);
    return tr("Poloha")+" = "+label;
}

void ComponentPropertiesDialog::select_position(const std::string& id) {
    if(positions_&&id!=initial_.active_position_id)change_position(id,PositionAction::Select);
}

void ComponentPropertiesDialog::store_active_position(assembly::PartOccurrence& draft,bool materialize) const {
    // A single, pre-existing placement has an implicit tab. Opening and
    // accepting it unchanged must not create data or an Undo entry.
    if(draft.active_position_id.empty()){
        if(!materialize)return;
        draft.positions.push_back(assembly::capture_position(draft,next_position_number(draft).toStdString()));
        draft.active_position_id=draft.positions.back().id;
    }else{
        auto it=std::ranges::find(draft.positions,draft.active_position_id,&assembly::ComponentPosition::id);
        if(it==draft.positions.end())throw std::invalid_argument("The selected component position no longer exists.");
        if(!matches_position(draft,*it)){
            auto updated=assembly::capture_position(draft,it->name);
            updated.id=it->id;
            *it=std::move(updated);
        }
    }
    assembly::validate_positions(draft);
}

void ComponentPropertiesDialog::remove_position(int index){
    if(positions_->count()<=1||index<0||index>=positions_->count())return;
    const auto id=positions_->tabData(index).toString().toStdString();
    if(id==initial_.active_position_id){
        const int adjacent=index+1<positions_->count()?index+1:index-1;
        change_position(positions_->tabData(adjacent).toString().toStdString(),PositionAction::Remove);
    }else{
        std::erase_if(initial_.positions,[&](const auto& p){return p.id==id;});
        refresh_positions();
    }
}

void ComponentPropertiesDialog::change_position(const std::string& id,PositionAction action){
    try{
        auto draft=current_value();
        if(action!=PositionAction::Remove){
            if(draft.placement_references.size()!=placement_references_.size())
                throw std::invalid_argument("Complete or remove the unfinished mate before switching positions.");
            store_active_position(draft,true);
        }
        if(action==PositionAction::Add||action==PositionAction::Duplicate){
            if(action==PositionAction::Duplicate&&!id.empty()&&draft.active_position_id!=id)
                assembly::recall_position(draft,id);
            auto copy=assembly::capture_position(draft,next_position_number(draft).toStdString());
            if(action==PositionAction::Add)copy.references.clear();
            draft.positions.push_back(std::move(copy));
            assembly::recall_position(draft,draft.positions.back().id);
        }else{
            assembly::recall_position(draft,id);
            if(action==PositionAction::Remove)
                std::erase_if(draft.positions,[&](const auto& p){return p.id==initial_.active_position_id;});
        }
        assembly::validate_positions(draft);
        if(finish_position_entry_)finish_position_entry_();
        initial_.positions=std::move(draft.positions);
        initial_.active_position_id=draft.active_position_id;
        placement_references_=std::move(draft.placement_references);
        capture_reference_value_.fill(false);
        active_reference_index_.reset();
        inspected_reference_cells_.clear();
        refresh_positions();
        refresh_placement_table();
        if(reference_highlights_changed_)reference_highlights_changed_();
        error_->clear();
        set_pending_placement(draft.placement);
        if(action==PositionAction::Add&&reference_request_)reference_request_(0,true);
    }catch(const std::exception& e){
        refresh_positions();
        error_->setText(tr(e.what()));
    }
}

namespace {
class PositionTabBar final : public QTabBar {
public:
    using QTabBar::QTabBar;

    QSize minimumSizeHint() const override {
        // Avoid reserving room for scroll buttons between a single tab and Add.
        return QTabBar::minimumSizeHint().boundedTo(sizeHint());
    }
protected:
    void tabLayoutChange() override {
        QTabBar::tabLayoutChange();
        for(int i=0;i<count();++i){
            auto* close=tabButton(i,QTabBar::RightSide);
            if(!close)continue;
            const auto tab=tabRect(i);
            const int inset=(tab.height()-close->height())/2;
            close->move(tab.right()+1-inset-close->width(),tab.top()+inset);
        }
    }
    void paintEvent(QPaintEvent* event) override {
        QTabBar::paintEvent(event);
        if(currentIndex()<0)return;
        const auto tab=tabRect(currentIndex());
        QPainter(this).fillRect(tab.left()+3,tab.top(),tab.width()-6,2,palette().highlight());
    }
    QSize tabSizeHint(int index) const override {
        return QTabBar::tabSizeHint(index).expandedTo({100,36});
    }
    QSize minimumTabSizeHint(int index) const override {
        return QTabBar::minimumTabSizeHint(index).expandedTo({100,36});
    }
};
}

void ComponentPropertiesDialog::refresh_positions(){
    const QSignalBlocker blocked(positions_);
    const bool implicit=initial_.active_position_id.empty();
    const auto count=static_cast<int>(initial_.positions.size())+int(implicit);
    while(positions_->count()>count)positions_->removeTab(positions_->count()-1);
    for(int i=0;i<count;++i){
        const auto* p=i<static_cast<int>(initial_.positions.size())?&initial_.positions[i]:nullptr;
        const auto label=p?QString::fromStdString(p->name):next_position_number(initial_);
        const auto id=p?QString::fromStdString(p->id):QString{};
        const auto caption=QString(label).replace("&","&&");
        if(i>=positions_->count())positions_->addTab(caption);
        else positions_->setTabText(i,caption);
        positions_->setTabData(i,id);
        positions_->setTabToolTip(i,tr("Poloha")+" = "+label);
        auto* button=positions_->tabButton(i,QTabBar::RightSide);
        if(!button){
            auto* close=new TabCloseButton(positions_);
            close->setObjectName("componentPositionClose");
            close->setFixedSize(30,26);
            close->setFocusPolicy(Qt::NoFocus);
            button=close;
            positions_->setTabButton(i,QTabBar::RightSide,close);
            connect(close,&QPushButton::clicked,this,[this,close]{
                for(int j=0;j<positions_->count();++j)
                    if(positions_->tabButton(j,QTabBar::RightSide)==close){
                        emit positions_->tabCloseRequested(j);
                        return;
                    }
            });
        }
        button->setEnabled(count>1);
        button->setToolTip(count>1?tr("Delete position and its mates"):tr("This item cannot be removed."));
        button->setAccessibleName(button->toolTip());
        if(!p||p->id==initial_.active_position_id)positions_->setCurrentIndex(i);
    }
}

void ComponentPropertiesDialog::build_position_controls(){
    auto* row=new QHBoxLayout;
    row->setSpacing(4);
    positions_=new PositionTabBar(this);
    positions_->setObjectName("componentPosition");
    positions_->setExpanding(false);
    positions_->setUsesScrollButtons(true);
    positions_->setElideMode(Qt::ElideRight);
    positions_->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Fixed);
    auto font=positions_->font();
    font.setBold(true);
    positions_->setFont(font);
    row->addWidget(positions_);
    auto* add=new QToolButton(this);
    add->setObjectName("componentPositionAdd");
    add->setToolTip(tr("Add a position without mates"));
    add->setAccessibleName(add->toolTip());
    add->setText("+");
    add->setStyleSheet("QToolButton { color: #4dd811; font: bold 22px; padding: 0; }");
    row->addWidget(add);
    row->addStretch();
    content_layout()->addLayout(row);
    refresh_positions();
    add->setFixedSize(44,positions_->sizeHint().height());
    connect(positions_,&QTabBar::currentChanged,this,[this](int i){
        if(i>=0)select_position(positions_->tabData(i).toString().toStdString());
    });
    connect(add,&QToolButton::clicked,this,[this]{change_position({},PositionAction::Add);});
    connect(positions_,&QTabBar::tabCloseRequested,this,&ComponentPropertiesDialog::remove_position);
    positions_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(positions_,&QTabBar::customContextMenuRequested,this,[this](QPoint point){
        const int i=positions_->tabAt(point);
        if(i<0)return;
        const auto id=positions_->tabData(i).toString().toStdString();
        auto* menu=new QMenu(positions_);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addAction(tr("Duplicate position with mates"),this,[this,id]{change_position(id,PositionAction::Duplicate);});
        menu->popup(positions_->mapToGlobal(point));
    });
}

void ComponentPropertiesDialog::set_pending_placement(
    const zima::assembly::ComponentPlacement& placement) {
    const std::array<double,6> values{placement.x,placement.y,placement.z,
        placement.rotation_x,placement.rotation_y,placement.rotation_z};
    for (std::size_t i=0;i<values.size();++i) {
        auto* field = i<3 ? translation_[i] : rotation_[i-3];
        const QSignalBlocker blocked(field);
        field->setValue(values[i]);
    }
    notify_preview();
}

void ComponentPropertiesDialog::set_pending_motion(const zima::assembly::PartOccurrence& occurrence) {
    if(occurrence.occurrence_id!=initial_.occurrence_id||occurrence.placement_references.size()!=placement_references_.size())return;
    for(std::size_t i=0;i<placement_references_.size();++i)
        if(occurrence.placement_references[i].id!=placement_references_[i].id)return;
    for(std::size_t i=0;i<placement_references_.size();++i) {
        placement_references_[i].offset=occurrence.placement_references[i].offset;
        if(auto* field=offset_fields_[i]){const QSignalBlocker blocked(field);field->setValue(placement_references_[i].offset);}
    }
    set_pending_placement(occurrence.placement);
}

bool ComponentPropertiesDialog::set_inline_placement_value(
        const std::string& key, double value) {
    const std::array keys{
        std::string_view{"x"}, std::string_view{"y"},
        std::string_view{"z"}, std::string_view{"rotation_x"},
        std::string_view{"rotation_y"}, std::string_view{"rotation_z"}};
    const auto found = std::ranges::find(keys, key);
    if (found == keys.end()) return false;
    const auto index = static_cast<std::size_t>(found - keys.begin());
    auto* field = index < 3 ? translation_[index] : rotation_[index - 3];
    if (field == nullptr || !field->isEnabled() || field->isReadOnly() ||
        value < field->minimum() || value > field->maximum()) return false;
    field->setValue(value);
    return true;
}

void ComponentPropertiesDialog::set_reference_request_callback(
    ReferenceRequestCallback callback) {
    reference_request_ = std::move(callback);
}

void ComponentPropertiesDialog::set_preview_callback(PreviewCallback callback) {
    preview_ = std::move(callback);
    notify_preview();
}

bool ComponentPropertiesDialog::set_placement_reference(
    std::size_t index, bool component_side,
    zima::assembly::MateReference reference, const QString& label,
    std::optional<bool> initial_flip) {
    if (!accepts_reference_row(index)) return false;
    const bool tooth=reference.kind==assembly::MateReferenceKind::Face&&assembly::is_tooth_flank_key(reference.semantic_key);
    const bool gear_row=index<placement_references_.size()&&placement_references_[index].mate_type==assembly::MateKind::GearTeeth;
    if(tooth&&!gear_row) {
        if(initial_.grounded||initial_.derived_copy) {
            error_->setText(tr("Cannot turn this gear. Check grounding, locks and mates."));return false;
        }
        if(index!=2||placement_references_.size()!=2||
            !std::ranges::any_of(placement_references_,[](const auto& r){return r.mate_type==assembly::MateKind::AxisCoincident;})||
            !std::ranges::any_of(placement_references_,[](const auto& r){return r.mate_type==assembly::MateKind::PlaneCoincident;})||
            current_value().placement_references.size()!=2) {
            error_->setText(tr("First place the gear using its axis and seating plane."));return false;
        }
    }
    if(gear_row&&!tooth) {
        error_->setText(tr("Select an intact involute flank on a cylindrical gear."));return false;
    }
    const auto previous=placement_references_;
    if (placement_references_.size() <= index) {
        placement_references_.resize(index + 1);
    }
    auto& row = placement_references_[index];
    if (component_side) {
        row.component_reference = std::move(reference);
        if (!row.target_reference.owner_id.empty() && !zima::assembly::compatible_reference_kinds(row.target_reference.kind, row.component_reference.kind))
            row.target_reference = {};
    } else {
        row.target_reference = std::move(reference);
        if (!row.component_reference.owner_id.empty() && !zima::assembly::compatible_reference_kinds(row.component_reference.kind, row.target_reference.kind))
            row.component_reference = {};
    }
    if(tooth) {
        row.mate_type=assembly::MateKind::GearTeeth;
        row.offset=0.;row.offset_locked=true;row.flip=false;capture_reference_value_[index]=false;
        row.lower_limit.reset();row.upper_limit.reset();
    } else {
        match_reference_type(row);
        if (initial_flip && row.mate_type!=assembly::MateKind::PointCoincident && row.mate_type != zima::assembly::MateKind::PlaneAngle) row.flip = *initial_flip;
    }
    const bool complete=!row.component_reference.owner_id.empty() && !row.target_reference.owner_id.empty();
    if(complete&&!tooth) {
        if(row.mate_type==zima::assembly::MateKind::AxisCoincident || row.mate_type==zima::assembly::MateKind::PointCoincident || row.mate_type==zima::assembly::MateKind::Tangent) {
            row.offset=0;row.offset_locked=true;capture_reference_value_[index]=false;
        } else if(capture_reference_value_[index] || row.offset_locked) {
            const auto measured=measure_reference_?measure_reference_(current_value(),row):std::nullopt;
            if(!measured){placement_references_=previous;error_->setText(tr("Současnou hodnotu mezi referencemi nelze určit."));return false;}
            row.offset=*measured;capture_reference_value_[index]=false;
        }
    }
    refresh_placement_table();
    notify_preview();
    static_cast<void>(label);
    return true;
}

void ComponentPropertiesDialog::set_placement_references(
    std::vector<zima::assembly::ComponentPlacementReference> references) {
    if (references.size() > assembly::max_component_mates) return;
    for (auto& row : references) match_reference_type(row);
    placement_references_ = std::move(references);
    capture_reference_value_.fill(false);
    active_reference_index_.reset();
    inspected_reference_cells_.clear();
    refresh_placement_table();
    if (reference_highlights_changed_) reference_highlights_changed_();
    notify_preview();
}

void ComponentPropertiesDialog::set_active_reference_cell(
    std::optional<std::size_t> index, bool component_side) {
    active_reference_index_ = index;
    active_reference_component_side_ = component_side;
    apply_reference_visual_states();
}

void ComponentPropertiesDialog::set_reference_inspected(
    std::size_t index, bool component_side, bool inspected) {
    const auto key = std::pair{index, component_side};
    if (inspected) inspected_reference_cells_.insert(key);
    else inspected_reference_cells_.erase(key);
    apply_reference_visual_states();
    if (reference_highlights_changed_) reference_highlights_changed_();
}

void ComponentPropertiesDialog::clear_reference_highlights() {
    if (inspected_reference_cells_.empty()) return;
    inspected_reference_cells_.clear();
    apply_reference_visual_states();
    if (reference_highlights_changed_) reference_highlights_changed_();
}

void ComponentPropertiesDialog::set_reference_highlights_changed_callback(
    ReferenceHighlightsChangedCallback callback) {
    reference_highlights_changed_ = std::move(callback);
}

std::vector<zima::assembly::MateReference>
ComponentPropertiesDialog::highlighted_references() const {
    std::vector<zima::assembly::MateReference> result;
    for (const auto& [index, component_side] : inspected_reference_cells_) {
        if (index >= placement_references_.size()) continue;
        const auto& row = placement_references_[index];
        const auto& reference = component_side
            ? row.component_reference : row.target_reference;
        if (!reference.owner_id.empty() && !reference.semantic_key.empty())
            result.push_back(reference);
    }
    return result;
}

void ComponentPropertiesDialog::apply_reference_visual_states() {
    for (std::size_t index = 0; index < component_items_.size(); ++index) {
        const bool component_inspected =
            inspected_reference_cells_.contains({index, true});
        const bool target_inspected =
            inspected_reference_cells_.contains({index, false});
        if (auto* item = component_items_[index]) {
            item->set_active_input(active_reference_index_ == index &&
                active_reference_component_side_);
            item->set_inspected(component_inspected);
        }
        if (auto* item = target_items_[index]) {
            item->set_active_input(active_reference_index_ == index &&
                !active_reference_component_side_);
            item->set_inspected(target_inspected);
        }
        if (auto* button = component_inspection_buttons_[index]) {
            const QSignalBlocker blocked(button);
            button->setChecked(component_inspected);
        }
        if (auto* button = target_inspection_buttons_[index]) {
            const QSignalBlocker blocked(button);
            button->setChecked(target_inspected);
        }
    }
}

void ComponentPropertiesDialog::toggle_reference_highlight(
    std::size_t index, bool component_side) {
    const auto key = std::pair{index, component_side};
    set_reference_inspected(index, component_side,
        !inspected_reference_cells_.contains(key));
}

void ComponentPropertiesDialog::remove_placement_reference(std::size_t index) {
    if (index >= placement_references_.size()) return;
    const bool had_highlights = !inspected_reference_cells_.empty();
    inspected_reference_cells_.clear();
    placement_references_.erase(placement_references_.begin() +
        static_cast<std::ptrdiff_t>(index));
    for(std::size_t i=index;i+1<capture_reference_value_.size();++i)capture_reference_value_[i]=capture_reference_value_[i+1];
    capture_reference_value_.back()=false;
    refresh_placement_table();
    if (had_highlights && reference_highlights_changed_)
        reference_highlights_changed_();
    notify_preview();
}

void ComponentPropertiesDialog::set_variant_choices(
    const std::vector<std::pair<std::string, std::string>>& choices,
    const std::string& selected, std::function<void(std::string)> changed) {
    const QSignalBlocker blocker(variant_);
    disconnect(variant_, &QComboBox::currentIndexChanged, this, nullptr);
    variant_->clear();
    for (const auto& [id, name] : choices)
        variant_->addItem(QString::fromStdString(name), QString::fromStdString(id));
    variant_->setCurrentIndex(variant_->findData(QString::fromStdString(selected)));
    variant_->setVisible(true);
    variant_->setEnabled(choices.size() > 1);
    connect(variant_, &QComboBox::currentIndexChanged, this,
        [this, changed = std::move(changed)] { changed(variant_->currentData().toString().toStdString()); });
}

void ComponentPropertiesDialog::set_source_request_callback(std::function<void()> callback) {
    source_request_ = std::move(callback);
}

void ComponentPropertiesDialog::preview_source(const assembly::PartOccurrence& replacement) {
    auto draft=current_value();
    const auto previous=initial_.source_document_id;
    const auto adjust=[&](auto& rows) {
        for(auto& row:rows)for(auto* r:{&row.component_reference,&row.target_reference})
            if(r->instance_path.occurrence_ids==std::vector<std::string>{initial_.occurrence_id}&&
               r->owner_id==previous+":origin")r->owner_id=replacement.source_document_id+":origin";
    };
    adjust(placement_references_);
    for(auto& p:draft.positions)adjust(p.references);
    initial_=replacement;
    initial_.positions=std::move(draft.positions);
    initial_.active_position_id=draft.active_position_id;
    initial_.value_locks=std::move(draft.value_locks);
    inspected_reference_cells_.clear();
    active_reference_index_.reset();
    refresh_placement_table();
    if(reference_highlights_changed_)reference_highlights_changed_();
    notify_preview();
}

void ComponentPropertiesDialog::set_source_display(const QString& path, const QString& filename,
        bool assembly, bool skeleton) {
    source_->setText(path);
    source_filename_->setText(filename);
    source_icon_->setPixmap(resource_icon(skeleton ? "skeleton" : assembly ? "assembly" : "part").pixmap(24,24));
}

void ComponentPropertiesDialog::set_reference_label_resolver(ReferenceLabelResolver resolver) {
    reference_label_resolver_ = std::move(resolver);
    refresh_placement_table();
}

void ComponentPropertiesDialog::refresh_placement_table() {
    component_items_.fill(nullptr);
    target_items_.fill(nullptr);
    mate_type_combos_.fill(nullptr);
    offset_fields_.fill(nullptr);
    flip_buttons_.fill(nullptr);
    limit_buttons_.fill(nullptr);
    component_inspection_buttons_.fill(nullptr);
    target_inspection_buttons_.fill(nullptr);
    placement_table_->setRowCount(0);
    const auto visible=placement_references_.size()+
        std::size_t(accepts_reference_row(placement_references_.size()));
    for (std::size_t index = 0; index < visible; ++index) {
        placement_table_->insertRow(static_cast<int>(index));
        const bool populated = index < placement_references_.size();
        auto* indicator = zima::ui::build_reference_row_indicator(
            [this, index] { remove_placement_reference(index); });
        placement_table_->setCellWidget(static_cast<int>(index), 0,
            zima::ui::centered_cell_widget(indicator));
        zima::ui::set_reference_row_populated(indicator, populated);

        const auto& row = populated
            ? placement_references_[index] : zima::assembly::ComponentPlacementReference{};

        auto* component_item = new zima::ui::ReferenceCellItem(
            tr("Vybrat referenci"));
        if (populated && !row.component_reference.semantic_key.empty()) {
            component_item->set_reference(
                QString::fromStdString(row.component_reference.semantic_key));
            const auto label = reference_label_resolver_
                ? reference_label_resolver_(row.component_reference)
                : std::optional<QString>{tr("Geometrická reference")};
            component_item->setText(label ? *label : QString{});
            component_item->set_missing(!label);
            component_item->set_checked(true);
        } else {
            component_item->set_placeholder_style(palette().color(QPalette::Mid));
        }
        component_items_[index] = component_item;
        placement_table_->setItem(static_cast<int>(index), 1, component_item);

        auto* target_item = new zima::ui::ReferenceCellItem(tr("Vybrat referenci"));
        if (populated && !row.target_reference.semantic_key.empty()) {
            target_item->set_reference(
                QString::fromStdString(row.target_reference.semantic_key));
            const auto label = reference_label_resolver_
                ? reference_label_resolver_(row.target_reference)
                : std::optional<QString>{tr("Geometrická reference")};
            target_item->setText(label ? *label : QString{});
            target_item->set_missing(!label);
            target_item->set_checked(true);
        } else {
            target_item->set_placeholder_style(palette().color(QPalette::Mid));
        }
        target_items_[index] = target_item;
        placement_table_->setItem(static_cast<int>(index), 2, target_item);

        const bool teeth=row.mate_type==assembly::MateKind::GearTeeth;
        auto* mate_type = new QComboBox(placement_table_);
        const bool point_support=populated && !row.component_reference.owner_id.empty() &&
            !row.target_reference.owner_id.empty() &&
            assembly::point_support_pair(row.component_reference.kind,row.target_reference.kind);
        if(teeth||point_support)mate_type->addItem(tr(mate_type_label(row.mate_type)),static_cast<int>(row.mate_type));
        else
        for (const auto kind : {zima::assembly::MateKind::PlaneCoincident,
                zima::assembly::MateKind::AxisCoincident,
                zima::assembly::MateKind::PointCoincident,
                zima::assembly::MateKind::PlaneAngle,
                zima::assembly::MateKind::Tangent}) {
            const auto& reference = row.component_reference.owner_id.empty()
                ? row.target_reference : row.component_reference;
            const bool pair_complete=!row.component_reference.owner_id.empty() && !row.target_reference.owner_id.empty();
            const bool tangent_pair=pair_complete && zima::assembly::round_plane_pair(row.component_reference.kind,row.target_reference.kind);
            if ((!pair_complete || tangent_pair==(kind==zima::assembly::MateKind::Tangent)) &&
                (reference.owner_id.empty() || mate_type_accepts(kind, reference.kind)))
                mate_type->addItem(tr(reference.kind==zima::assembly::MateReferenceKind::SphereFace && kind==zima::assembly::MateKind::PointCoincident ? "Koule" : mate_type_label(kind)), static_cast<int>(kind));
        }
        mate_type->setCurrentIndex(mate_type->findData(
            static_cast<int>(row.mate_type)));
        const auto& direction_source=row.component_reference.owner_id.empty()
            ?row.target_reference:row.component_reference;
        if(!teeth&&!point_support&&(direction_source.owner_id.empty() || direction_source.kind==zima::assembly::MateReferenceKind::Face)) {
            mate_type->addItem(tr("Směr"),direction_type);
            if(direction_reference(row))mate_type->setCurrentIndex(mate_type->findData(direction_type));
        }
        mate_type->setEnabled(populated&&!teeth&&!point_support);
        mate_type_combos_[index] = mate_type;
        placement_table_->setCellWidget(static_cast<int>(index), 3, mate_type);
        connect(mate_type, &QComboBox::currentIndexChanged, this,
            [this, index, mate_type] {
                if (index >= placement_references_.size()) return;
                auto& row = placement_references_[index];
                const bool direction=mate_type->currentData().toInt()==direction_type;
                const bool was_direction=direction_reference(row);
                const auto next = direction?zima::assembly::MateKind::PlaneAngle:
                    static_cast<zima::assembly::MateKind>(mate_type->currentData().toInt());
                if (mate_type_is_angular(row.mate_type) !=
                    mate_type_is_angular(next)) {
                    row.lower_limit.reset();
                    row.upper_limit.reset();
                }
                row.mate_type = next;
                if(direction) {
                    row.offset=0.;row.offset_locked=true;row.lower_limit.reset();row.upper_limit.reset();
                } else if(was_direction)row.offset_locked=false;
                if(next==zima::assembly::MateKind::Tangent) {
                    row.offset=0;row.offset_locked=true;row.lower_limit.reset();row.upper_limit.reset();
                }
                if (auto* field = offset_fields_[index]) {
                    const QSignalBlocker blocked(field);
                    const bool angular = mate_type_is_angular(next);
                    field->setRange(-1'000'000'000.0,1'000'000'000.0);
                    static_cast<ui::UnitDoubleSpinBox*>(field)->set_quantity(angular?ui::InputQuantity::Angle:ui::InputQuantity::Length);
                    fixed_assembly_step(static_cast<ui::UnitDoubleSpinBox*>(field));
                    field->setValue(row.offset);
                }
                refresh_placement_table();notify_preview();
            });

        const bool angular = mate_type_is_angular(row.mate_type);
        auto* offset = new ui::UnitDoubleSpinBox(angular?ui::InputQuantity::Angle:ui::InputQuantity::Length,placement_table_);
        fixed_assembly_step(offset);
        offset->setRange(-1'000'000'000.0,1'000'000'000.0);
        offset->setValue(row.offset);
        const bool missing=component_item->is_missing()||target_item->is_missing();
        if(component_item->is_missing())inspected_reference_cells_.erase({index,true});
        if(target_item->is_missing())inspected_reference_cells_.erase({index,false});
        const bool complete=populated && !missing && !row.component_reference.owner_id.empty() && !row.target_reference.owner_id.empty();
        const bool tangent=row.mate_type==zima::assembly::MateKind::Tangent;
        const bool direction=direction_reference(row);
        const bool coincidence=row.mate_type==zima::assembly::MateKind::AxisCoincident || row.mate_type==zima::assembly::MateKind::PointCoincident || tangent;
        offset->setEnabled(!teeth && !missing && !direction && (!complete || !coincidence));
        offset->setReadOnly(!complete);
        zima::ui::bind_numeric_value_lock(offset,"placement:reference_offset:"+std::to_string(index),complete?row.offset_locked:capture_reference_value_[index],[this,index,complete](bool locked){if(complete)placement_references_[index].offset_locked=locked;else capture_reference_value_[index]=locked;notify_preview();},complete&&!tangent&&!direction&&!teeth);
        offset_fields_[index] = offset;
        placement_table_->setCellWidget(static_cast<int>(index), 4, offset);
        connect(offset, &QDoubleSpinBox::valueChanged, this,
            [this, index, offset](double value) {
                if (index < placement_references_.size()) {
                    auto& row = placement_references_[index];
                    if (row.lower_limit) value = std::max(value, *row.lower_limit);
                    if (row.upper_limit) value = std::min(value, *row.upper_limit);
                    if (std::abs(offset->value() - value) > 1.0e-12) {
                        const QSignalBlocker blocked(offset);
                        offset->setValue(value);
                    }
                    row.offset = value;
                    notify_preview();
                }
            });

        // FLIP only has an effect on an orientation-driving row (Axis/Plane
        // coincident or angle -- all of them resolve a direction/normal);
        // PointCoincident carries the field but it is always a no-op there,
        // matching ConstructionReference::flip's semantics.
        const bool flip_enabled = populated && !teeth && !point_support && (tangent || (row.component_reference.kind!=zima::assembly::MateReferenceKind::SphereFace && row.target_reference.kind!=zima::assembly::MateReferenceKind::SphereFace));
        auto* flip_button = zima::ui::build_reference_row_flip_button(
            flip_enabled, row.flip,
            [this, index](bool value) {
                if (index < placement_references_.size()) {
                    placement_references_[index].flip = value;
                    notify_preview();
                }
            });
        flip_buttons_[index] = flip_button;
        if(tangent)flip_button->setToolTip(tr("Přepnout stranu tečného dotyku s rovinou"));
        placement_table_->setCellWidget(static_cast<int>(index), 5,
            zima::ui::centered_cell_widget(flip_button));

        auto* limit_button = new QToolButton(placement_table_);
        limit_button->setObjectName(
            QStringLiteral("mateLimitsButton%1").arg(index));
        limit_button->setIcon(style()->standardIcon(
            QStyle::SP_FileDialogDetailedView));
        limit_button->setToolTip(tr("Hodnota a meze mate"));
        limit_button->setAutoRaise(true);
        limit_button->setProperty("limitsEnabled",
            row.lower_limit.has_value() || row.upper_limit.has_value());
        limit_button->setEnabled(populated&&!tangent&&!direction&&!teeth);
        if(teeth) {
            offset->setSpecialValueText(QStringLiteral("—"));
            offset->setMinimum(0.);
            mate_type->setToolTip(tr("The teeth set the assembly position. Motion releases this mate automatically."));
        }
        limit_buttons_[index] = limit_button;
        placement_table_->setCellWidget(static_cast<int>(index), 6,
            zima::ui::centered_cell_widget(limit_button));
        connect(limit_button, &QToolButton::clicked, this, [this, index] {
            if (index >= placement_references_.size()) return;
            QWidget* owner = parentWidget() != nullptr ? parentWidget() : this;
            auto* dialog = new MateLimitsDialog(placement_references_[index],
                [this, index](std::optional<double> lower,
                    std::optional<double> upper) {
                    if (index >= placement_references_.size()) return;
                    auto& row = placement_references_[index];
                    row.lower_limit = lower;
                    row.upper_limit = upper;
                    if (auto* button = limit_buttons_[index]) {
                        button->setProperty("limitsEnabled", lower || upper);
                        button->setToolTip(lower || upper
                            ? tr("Mate má nastavené meze")
                            : tr("Hodnota a meze mate"));
                    }
                    notify_preview();
                }, owner);
            dialog->setAttribute(Qt::WA_DeleteOnClose, true);
            connect(this, &QObject::destroyed, dialog, &QWidget::close);
            dialog->show();
            dialog->raise();
        });

        const bool component_populated = populated &&
            !row.component_reference.owner_id.empty() &&
            !row.component_reference.semantic_key.empty();
        auto* component_inspection = zima::ui::build_reference_inspection_button(
            component_populated && !component_item->is_missing(),
            inspected_reference_cells_.contains({index, true}),
            [this, index](bool) { toggle_reference_highlight(index, true); });
        component_inspection->setToolTip(component_populated
            ? tr("Zobrazit nebo skrýt referenci tohoto dílu ve View")
            : tr("Nejprve vyberte referenci tohoto dílu"));
        component_inspection_buttons_[index] = component_inspection;
        placement_table_->setCellWidget(static_cast<int>(index), 7,
            zima::ui::centered_cell_widget(component_inspection));

        const bool target_populated = populated &&
            !row.target_reference.owner_id.empty() &&
            !row.target_reference.semantic_key.empty();
        auto* target_inspection = zima::ui::build_reference_inspection_button(
            target_populated && !target_item->is_missing(),
            inspected_reference_cells_.contains({index, false}),
            [this, index](bool) { toggle_reference_highlight(index, false); });
        target_inspection->setToolTip(target_populated
            ? tr("Zobrazit nebo skrýt cílovou referenci ve View")
            : tr("Nejprve vyberte cílovou referenci"));
        target_inspection_buttons_[index] = target_inspection;
        placement_table_->setCellWidget(static_cast<int>(index), 8,
            zima::ui::centered_cell_widget(target_inspection));
    }
    apply_reference_visual_states();
}

zima::assembly::PartOccurrence ComponentPropertiesDialog::current_value() const {
    auto result = initial_;
    result.bom_ignore_variant = bom_ignore_variant_->isChecked();
    result.placement = {
        translation_[0]->value(), translation_[1]->value(), translation_[2]->value(),
        rotation_[0]->value(), rotation_[1]->value(), rotation_[2]->value(),
    };
    result.placement_references.clear();
    for (const auto& row : placement_references_) {
        if (row.component_reference.owner_id.empty() ||
            row.component_reference.semantic_key.empty() ||
            row.target_reference.owner_id.empty() ||
            row.target_reference.semantic_key.empty()) continue;
        result.placement_references.push_back(row);
    }
    return result;
}

void ComponentPropertiesDialog::notify_preview() {
    if (preview_) preview_(current_value());
}

bool ComponentPropertiesDialog::submit() {
    auto result = current_value();
    if(std::ranges::any_of(placement_references_,[](const auto& row){return row.mate_type==assembly::MateKind::GearTeeth;})) {
        if(result.placement_references.size()!=3) {
            error_->setText(tr("Select the axis, seating plane and both tooth flanks."));return false;
        }
        if(property("gearMateConflict").toBool())return false;
    }
    try {
        store_active_position(result,positions_&&inserting_);
        commit_(std::move(result));
    } catch (const std::exception& failure) {
        error_->setText(tr(failure.what()));
        return false;
    }
    return true;
}

}  // namespace zima::app
