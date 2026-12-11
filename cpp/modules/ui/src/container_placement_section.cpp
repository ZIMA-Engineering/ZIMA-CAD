#include <zima/document/placement_drag.hpp>
#include <zima/ui/numeric_placement_toggle.hpp>
#include <zima/ui/equal_button_row.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/ui/numeric_value_lock.hpp>
#include <zima/document/placement_reference_assignment.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/document/placement_surface.hpp>
#include <zima/document/placement_exact_surface.hpp>
#include "zima/ui/container_placement_section.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/unit_spin_box.hpp>

#include "zima/ui/reference_cell.hpp"

#include <QBrush>
#include <QColor>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QFormLayout>
#include <QGridLayout>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QSignalBlocker>
#include <cmath>
#include <QSizePolicy>
#include <QStyle>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <utility>

namespace zima::ui {
namespace {

QString readable_reference_kind(const std::string& semantic) {
    if (semantic.starts_with("placement-route:")) return QObject::tr("Celá dráha");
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

}  // namespace

ContainerPlacementSection::ContainerPlacementSection(
    QWidget* parent_widget, QVBoxLayout* layout, bool with_orientation,
    bool position_rows_can_define_rotation, int decimal_places)
    : QObject(parent_widget), parent_widget_(parent_widget),
      with_orientation_(with_orientation),
      position_rows_can_define_rotation_(position_rows_can_define_rotation),
      decimal_places_(std::clamp(decimal_places, 0, 12)) {
    // A section without orientation support never has
    // set_remaining_rotation_dof() called on it by its owning dialog -- the
    // member's {3} default initializer would then permanently keep
    // refresh_reference_table()'s "(translation + rotation) > 0" check true
    // even once translation is fully constrained, wrongly offering another
    // reference row forever. Only sections that actually expose rotation
    // (with_orientation_) start with 3 DOF pending; others start at 0.
    if (!with_orientation_) remaining_rotation_dof_ = 0;
    if (!with_orientation_) rotation_constraint_state_.remaining_dof = 0;
    reference_status_ = new QLabel(parent_widget_);
    reference_status_->setStyleSheet("color:#00D1FF;font-weight:700;");
    reference_status_->setWordWrap(true);
    reference_status_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);
    reference_status_->setObjectName("containerPlacementStatusLabel");
    reference_status_->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    reference_status_->hide();

    auto* placement_heading = new QLabel(tr("Umístění kontejneru"), parent_widget_);
    auto heading_font = placement_heading->font();
    heading_font.setBold(true);
    placement_heading->setFont(heading_font);
    auto* placement_heading_row=new QHBoxLayout;
    placement_heading_row->addWidget(placement_heading);
    placement_heading_row->addStretch(1);
    layout->addLayout(placement_heading_row);

    reference_table_ = new QTableWidget(0, with_orientation_ ? 6 : 5, parent_widget_);
    reference_table_->setObjectName("containerPlacementReferenceTable");
    reference_table_->setHorizontalHeaderLabels(
        {QString(), tr("Reference"), tr("Typ"), tr("Odsazení"), QString()});
    QHBoxLayout* orientation_controls{};
    if (with_orientation_) {
        reference_table_->setHorizontalHeaderItem(5, new QTableWidgetItem(tr("Orientace")));
        reference_table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    }
    reference_table_->horizontalHeader()->setSectionResizeMode(
        0, QHeaderView::ResizeToContents);
    reference_table_->horizontalHeader()->setSectionResizeMode(
        1, QHeaderView::Stretch);
    reference_table_->horizontalHeader()->setSectionResizeMode(
        2, QHeaderView::ResizeToContents);
    reference_table_->horizontalHeader()->setSectionResizeMode(
        3, QHeaderView::ResizeToContents);
    reference_table_->horizontalHeader()->setSectionResizeMode(
        4, QHeaderView::ResizeToContents);
    reference_table_->verticalHeader()->setDefaultSectionSize(34);
    reference_table_->verticalHeader()->setMinimumSectionSize(34);
    reference_table_->setFixedHeight(
        reference_table_->horizontalHeader()->sizeHint().height() + 3 * 34 +
        reference_table_->frameWidth() * 2);
    zima::ui::install_reference_cell_delegate(reference_table_);
    layout->addWidget(reference_table_);
    connect(reference_table_, &QTableWidget::cellClicked, this,
        [this](int row, int column) {
            if (column != 1 || row < 0 ||
                static_cast<std::size_t>(row) >= reference_items_.size())
                return;
            auto* item = reference_items_[static_cast<std::size_t>(row)];
            if (item == nullptr) return;
            if (reference_request_ && can_request_reference(static_cast<std::size_t>(row)))
                reference_request_(static_cast<std::size_t>(row));
        });

    branch_table_=new QTableWidget(1,3,parent_widget_);
    branch_table_->setObjectName("placementSolutionBranchTable");
    branch_table_->horizontalHeader()->hide();branch_table_->verticalHeader()->hide();
    branch_table_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    branch_table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    branch_table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    branch_table_->verticalHeader()->setDefaultSectionSize(34);branch_table_->setFixedHeight(36);
    install_reference_cell_delegate(branch_table_);
    branch_table_->setCellWidget(0,0,centered_cell_widget(build_reference_row_indicator({})));
    branch_item_=new ReferenceCellItem(tr("Větev řešení"));
    branch_item_->set_reference(QStringLiteral("solution-branch"));branch_table_->setItem(0,1,branch_item_);
    branch_eye_=build_reference_inspection_button(true,false,[this](bool checked) {
        set_branch_inspected(checked);
        if(branch_request_)branch_request_(false);
    });
    branch_table_->setCellWidget(0,2,centered_cell_widget(branch_eye_));
    connect(branch_table_,&QTableWidget::cellClicked,this,[this](int,int column) {
        if(column==1 && branch_request_)branch_request_(true);
    });
    layout->addWidget(branch_table_);branch_table_->hide();

    if (with_orientation_) {
        orientation_table_ = new QTableWidget(2, 5, parent_widget_);
        orientation_table_->setObjectName("containerPlacementOrientationTable");
        orientation_table_->setHorizontalHeaderLabels(
            {QString(), tr("Reference"), tr("Rovina kontejneru"),
             tr("Obrátit"), QString()});
        orientation_table_->horizontalHeader()->setSectionResizeMode(
            0, QHeaderView::ResizeToContents);
        orientation_table_->horizontalHeader()->setSectionResizeMode(
            1, QHeaderView::Stretch);
        orientation_table_->horizontalHeader()->setSectionResizeMode(
            2, QHeaderView::ResizeToContents);
        orientation_table_->horizontalHeader()->setSectionResizeMode(
            3, QHeaderView::ResizeToContents);
        orientation_table_->horizontalHeader()->setSectionResizeMode(
            4, QHeaderView::ResizeToContents);
        orientation_table_->verticalHeader()->setDefaultSectionSize(34);
        orientation_table_->setFixedHeight(
            orientation_table_->horizontalHeader()->sizeHint().height() + 2 * 34 +
            orientation_table_->frameWidth() * 2);
        connect(orientation_table_, &QTableWidget::cellClicked, this,
            [this](int row, int column) {
                if (column != 1 || row < 0 ||
                    static_cast<std::size_t>(row) >= orientation_items_.size())
                    return;
                auto* item = orientation_items_[static_cast<std::size_t>(row)];
                if (item == nullptr) return;
                if (reference_request_)
                    reference_request_(static_cast<std::size_t>(row) + 3);
            });
        zima::ui::install_reference_cell_delegate(orientation_table_);
        // Kept as an internal value adapter while old call sites are removed;
        // it is deliberately not presented to the user anymore.
        orientation_table_->hide();

        // Orientation is a property of the final local container frame. It
        // therefore sits directly below the position-reference table and is
        // deliberately independent of reference offsets: FRONT/BACK changes
        // only the normal direction and the quarter turn rotates the in-plane
        // axes without relocating the container origin.
        orientation_controls = new QHBoxLayout;
        orientation_controls->setObjectName("containerPlacementActionRow");
        orientation_flip_button_ = new QPushButton(parent_widget_);
        orientation_flip_button_->setObjectName("containerOrientationFlipButton");
        orientation_rotate_button_ = new QPushButton(parent_widget_);
        orientation_rotate_button_->setObjectName("containerOrientationRotateButton");
        origin_selection_button_ = create_origin_selection_button(parent_widget_);
        orientation_controls->addWidget(orientation_flip_button_);
        orientation_controls->addWidget(orientation_rotate_button_);
        orientation_controls->addWidget(origin_selection_button_);
        layout->addLayout(orientation_controls);
        connect(orientation_flip_button_, &QPushButton::clicked, this, [this] {
            orientation_back_ = !orientation_back_;
            refresh_orientation_controls();
            notify_changed();
        });
        connect(orientation_rotate_button_, &QPushButton::clicked, this, [this] {
            orientation_quarter_turns_ = (orientation_quarter_turns_ + 1) % 4;
            refresh_orientation_controls();
            notify_changed();
        });
        connect(origin_selection_button_, &QPushButton::toggled, this,
            [this](bool active) {
                if (origin_selection_mode_) origin_selection_mode_(active);
            });
        refresh_orientation_controls();
    }

    const auto field = [this](bool angular, const char* object_name,
                             bool notify_on_change = true) {
        auto* input = new UnitDoubleSpinBox(angular?InputQuantity::Angle:InputQuantity::Length,parent_widget_);
        input->setRange(angular ? -360'000.0 : -1'000'000.0,
                        angular ? 360'000.0 : 1'000'000.0);
        input->set_display_decimals(decimal_places_);
        // Placement uses the same canonical mm/degree steps as Assembly,
        // including signed steps through zero and alternative display units.
        input->setProperty("zimaFixedNumericStep", true);
        input->setSingleStep(1.0 / input->native_per_unit());
        if(angular&&document_unit(parent_widget_,"Angle","deg")=="deg")input->setSuffix(tr(" deg"));
        input->setObjectName(object_name);
        if (notify_on_change) {
            connect(input, &QDoubleSpinBox::valueChanged, this,
                [this,input] {
                    for(std::size_t i=0;i<translation_.size();++i)
                        if(translation_[i]==input)picked_translation_values_[i].reset();
                    for(std::size_t i=0;i<rotation_offset_.size();++i)
                        if(rotation_offset_[i]==input)picked_rotation_offset_values_[i].reset();
                    notify_changed();
                });
        }
        return input;
    };
    translation_ = {field(false, "containerPlacementX"),
                    field(false, "containerPlacementY"),
                    field(false, "containerPlacementZ")};
    auto* numeric_panel = new QWidget(parent_widget_);
    numeric_panel->setObjectName("containerPlacementNumericPanel");
    auto* coordinates = new QGridLayout(numeric_panel);
    coordinates->setContentsMargins(0,0,0,0);
    coordinates->setHorizontalSpacing(8);
    coordinates->addWidget(new QLabel(tr("Poloha"),numeric_panel),0,0,1,2);
    coordinates->setColumnStretch(1,1);
    for(int index=0;index<3;++index) {
        coordinates->addWidget(new QLabel(index==0?tr("X"):index==1?tr("Y"):tr("Z"),numeric_panel),index+1,0);
        coordinates->addWidget(translation_[index],index+1,1);
    }
    auto* numeric_toggle=create_numeric_placement_toggle(numeric_panel);
    if(orientation_controls) {
        orientation_controls->insertWidget(2,numeric_toggle);
        equalize_button_row(orientation_controls);
    }
    else placement_heading_row->addWidget(numeric_toggle);
    layout->addWidget(numeric_panel);

    if (with_orientation_) {
        // Absolute rotation needs one ordered signal handler: store the
        // user's free-axis value first, then publish the preview. A separate
        // earlier notify handler let the synchronous resolver refresh the
        // field from its old backing value before the new RY was stored.
        rotation_ = {field(true, "containerRotationX", false),
                     field(true, "containerRotationY", false),
                     field(true, "containerRotationZ", false)};
        rotation_offset_ = {field(true, "containerRotationOffsetX"),
                            field(true, "containerRotationOffsetY"),
                            field(true, "containerRotationOffsetZ")};
        for (std::size_t index = 0; index < rotation_.size(); ++index) {
            connect(rotation_[index],
                qOverload<double>(&QDoubleSpinBox::valueChanged), this,
                [this, index](double value) {
                    picked_rotation_values_[index].reset();
                    if (rotation_[index]->isEnabled())
                        absolute_rotation_values_[index] = value;
                    notify_changed();
                });
        }
        coordinates->addWidget(new QLabel(tr("Natočení"),numeric_panel),0,2,1,2);
        coordinates->addWidget(new QLabel(tr("Korekce natočení"),numeric_panel),0,4,1,2);
        coordinates->setColumnStretch(3,1);coordinates->setColumnStretch(5,1);
        for(int index=0;index<3;++index) {
            const auto label=index==0?tr("RX"):index==1?tr("RY"):tr("RZ");
            coordinates->addWidget(new QLabel(label,numeric_panel),index+1,2);
            coordinates->addWidget(rotation_[index],index+1,3);
            coordinates->addWidget(new QLabel(label,numeric_panel),index+1,4);
            coordinates->addWidget(rotation_offset_[index],index+1,5);
        }
    }

    dof_label_ = new QLabel(parent_widget_);
    dof_label_->setObjectName("containerPlacementDofLabel");
    dof_label_->setWordWrap(true);
    dof_label_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    // A child QWidget without a layout position is still painted by Qt at
    // its default geometry. Keep it hidden until install_dof_label() places
    // it, otherwise a caller that forgets installation gets a floating,
    // clipped "Zbývající stupně volnosti" label over the dialog.
    dof_label_->hide();
}

void ContainerPlacementSection::set_origin_selection_mode_callback(
        OriginSelectionModeCallback callback) {
    origin_selection_mode_ = std::move(callback);
}

void ContainerPlacementSection::set_origin_selection_mode_active(bool active) {
    if (origin_selection_button_ == nullptr ||
        origin_selection_button_->isChecked() == active) return;
    const QSignalBlocker blocker(origin_selection_button_);
    origin_selection_button_->setChecked(active);
}

void ContainerPlacementSection::initialize_numeric_values(
        const zima::document::Placement& placement) {
    resolved_origin_={placement.x,placement.y,placement.z};
    value_locks_=placement.value_locks;
    accept_full_owner_origin_projection_=false;
    picked_translation_values_={};
    picked_rotation_values_={};
    picked_rotation_offset_values_={};
    const std::array position{placement.x, placement.y, placement.z};
    absolute_rotation_values_ = {placement.absolute_rotation_x,
        placement.absolute_rotation_y, placement.absolute_rotation_z};
    resolved_rotation_values_ = {placement.rotation_x,
        placement.rotation_y, placement.rotation_z};
    const std::array correction{placement.rotation_offset_x,
        placement.rotation_offset_y, placement.rotation_offset_z};
    for (std::size_t i = 0; i < 3; ++i) {
        translation_[i]->setValue(position[i]);
        picked_translation_values_[i]=std::pair{translation_[i]->value(),position[i]};
        const std::string axis=i==0?"x":i==1?"y":"z";
        const auto bind=[&](QDoubleSpinBox* field,const std::string& key) {
            if(!field)return;
            bind_numeric_value_lock(field,"placement:"+key,value_locks_.contains(key),[this,key](bool locked){
                if(locked)value_locks_.insert(key);else value_locks_.erase(key);notify_changed();
            });
        };
        bind(translation_[i],axis);bind(rotation_[i],"rotation_"+axis);bind(rotation_offset_[i],"rotation_offset_"+axis);
        if (rotation_[i]) {
            const QSignalBlocker blocker(rotation_[i]);
            rotation_[i]->setValue(absolute_rotation_values_[i]);
            picked_rotation_values_[i]=std::pair{rotation_[i]->value(),absolute_rotation_values_[i]};
        }
        if (rotation_offset_[i]) {
            const QSignalBlocker blocker(rotation_offset_[i]);
            rotation_offset_[i]->setValue(correction[i]);
            picked_rotation_offset_values_[i]=std::pair{rotation_offset_[i]->value(),correction[i]};
        }
    }
    orientation_back_ = placement.orientation_back;
    orientation_quarter_turns_ =
        ((placement.orientation_quarter_turns % 4) + 4) % 4;
    refresh_orientation_controls();
}

void ContainerPlacementSection::refresh_orientation_controls() {
    if (orientation_flip_button_ != nullptr) {
        orientation_flip_button_->setText(
            orientation_back_ ? tr("ZADNÍ") : tr("PŘEDNÍ"));
        orientation_flip_button_->setToolTip(
            tr("Převrátit přední/zadní stranu lokálního rámce bez změny polohy"));
    }
    if (orientation_rotate_button_ != nullptr) {
        orientation_rotate_button_->setText(
            tr("Rotace %1°").arg(orientation_quarter_turns_ * 90));
        orientation_rotate_button_->setToolTip(
            tr("Otočit lokální rámec o 90° bez změny polohy"));
    }
}

void ContainerPlacementSection::set_orientation_back(bool back) {
    if (orientation_back_ == back) return;
    orientation_back_ = back;
    refresh_orientation_controls();
    notify_changed();
}

zima::document::Placement ContainerPlacementSection::numeric_placement() const {
    zima::document::Placement result;
    result.value_locks=value_locks_;
    const auto coordinate=[&](std::size_t i) {
        const auto& picked=picked_translation_values_[i];
        return picked&&translation_[i]->value()==picked->first ? picked->second : translation_[i]->value();
    };
    result.x=coordinate(0);result.y=coordinate(1);result.z=coordinate(2);
    if (rotation_[0]) {
        result.rotation_x = resolved_rotation_values_[0];
        result.rotation_y = resolved_rotation_values_[1];
        result.rotation_z = resolved_rotation_values_[2];
        const auto exact=[](const QDoubleSpinBox* field,const auto& picked) {
            return picked&&field->value()==picked->first?picked->second:field->value();
        };
        result.rotation_offset_x = exact(rotation_offset_[0],picked_rotation_offset_values_[0]);
        result.rotation_offset_y = exact(rotation_offset_[1],picked_rotation_offset_values_[1]);
        result.rotation_offset_z = exact(rotation_offset_[2],picked_rotation_offset_values_[2]);
        std::array absolute = absolute_rotation_values_;
        for (std::size_t index = 0; index < absolute.size(); ++index) {
            if (!orientation_reference_driven_ ||
                !rotation_constraint_state_.constrained_axes[index]) {
                absolute[index] = exact(rotation_[index],picked_rotation_values_[index]);
            }
        }
        result.absolute_rotation_x = absolute[0];
        result.absolute_rotation_y = absolute[1];
        result.absolute_rotation_z = absolute[2];
        result.orientation_back = orientation_back_;
        result.orientation_quarter_turns = orientation_quarter_turns_;
    }
    return result;
}

bool ContainerPlacementSection::begin_origin_drag() {
    if(!branch_geometry_)return false;
    auto baseline=numeric_placement();baseline.references=combined_references(3);
    baseline.x=resolved_origin_.x;baseline.y=resolved_origin_.y;baseline.z=resolved_origin_.z;
    const auto& geometry=branch_geometry_();
    origin_drag_geometry_=document::PlacementReferenceGeometryIndex(geometry,baseline.references).select(baseline.references);
    if(!document::project_placement_origin_drag(baseline,origin_drag_geometry_,resolved_origin_,point_circle_plane_policy_))return false;
    origin_drag_baseline_=std::move(baseline);return true;
}
void ContainerPlacementSection::set_origin_drag_position(kernel::Vec3 point) {
    const std::array values{point.x,point.y,point.z};
    const auto current=numeric_placement();
    if(std::hypot(current.x-point.x,current.y-point.y,current.z-point.z)<=1e-10)return;
    for(std::size_t i=0;i<3;++i) {
        const QSignalBlocker block(translation_[i]);translation_[i]->setValue(values[i]);
        picked_translation_values_[i]=std::pair{translation_[i]->value(),values[i]};
    }
    notify_changed();
}
void ContainerPlacementSection::update_origin_drag(kernel::Vec3 target) {
    if(!origin_drag_baseline_)return;
    if(const auto point=document::project_placement_origin_drag(*origin_drag_baseline_,origin_drag_geometry_,target,point_circle_plane_policy_))
        set_origin_drag_position(*point);
}
void ContainerPlacementSection::end_origin_drag(bool cancel) {
    if(!origin_drag_baseline_)return;
    const auto start=*origin_drag_baseline_;origin_drag_baseline_.reset();origin_drag_geometry_={};
    if(cancel)set_origin_drag_position({start.x,start.y,start.z});
}

void ContainerPlacementSection::set_translation_constraint_state(
        const zima::document::PointConstraintState& state,
        const zima::kernel::Vec3& solution) {
    resolved_origin_=solution;
    if(branch_geometry_ && std::ranges::any_of(references_,[](const auto& r){return r.perpendicular_distance.has_value();})) {
        // Keep the accepted radial bearing in the private draft, including a
        // free origin drag followed by a zero-distance edit. Validate against
        // the complete pending equations before changing this retained side.
        auto accepted=numeric_placement();accepted.references=combined_references(3);
        accepted.x=solution.x;accepted.y=solution.y;accepted.z=solution.z;
        if(document::resolve_placement(accepted,branch_geometry_()) &&
                std::hypot(accepted.x-solution.x,accepted.y-solution.y,accepted.z-solution.z)<1e-8) {
            for(auto& row:references_)if(row.perpendicular_distance)
                for(const auto& solved:accepted.references)
                    if(!solved.orientation_only && row.owner_id==solved.owner_id && row.semantic_key==solved.semantic_key && row.instance_path==solved.instance_path)
                        row.perpendicular_distance=solved.perpendicular_distance;
        }
    }
    third_point_is_station_=state.third_point_is_station;
    set_remaining_translation_dof(state.remaining_dof);
    const std::array values{solution.x, solution.y, solution.z};
    const bool accept_full_projection=
        std::exchange(accept_full_owner_origin_projection_,false);
    for (std::size_t i = 0; i < 3; ++i) {
        translation_[i]->setEnabled(!state.constrained_axes[i]);
        const char* key=i==0?"x":i==1?"y":"z";
        if (state.constrained_axes[i] ||
            (accept_full_projection && !value_locks_.contains(key))) {
            const QSignalBlocker blocker(translation_[i]);
            translation_[i]->setValue(values[i]);
            picked_translation_values_[i]=std::pair{translation_[i]->value(),values[i]};
        }
    }
}

void ContainerPlacementSection::set_orientation_base_rotation(
        const zima::kernel::Vec3& value, bool constrained) {
    const bool was_reference_driven = orientation_reference_driven_;
    if (was_reference_driven && !constrained) {
        // Explicitly removing the last orientation reference must not make
        // the container jump. Fold the last calculated world frame into the
        // now-editable absolute values and clear the reference-only
        // modifiers so they cannot be applied a second time.
        preserve_resolved_orientation_as_absolute();
    }
    // Clear corrections only once the reference solver reports an unreferenced
    // frame. Updating DOF widgets before that result must retain loaded angles.
    if (!constrained) {
        picked_rotation_offset_values_={};
        for (auto* correction : rotation_offset_) {
            if (correction == nullptr) continue;
            const QSignalBlocker blocker(correction);
            correction->setValue(0.0);
        }
    }
    orientation_reference_driven_ = constrained;
    if (constrained) {
        const std::array base{value.x, value.y, value.z};
        for (std::size_t index = 0;
             index < absolute_rotation_values_.size(); ++index) {
            if (rotation_constraint_state_.constrained_axes[index])
                absolute_rotation_values_[index] = base[index];
        }
    }
    refresh_rotation_field_states();
}

void ContainerPlacementSection::preserve_resolved_orientation_as_absolute() {
    absolute_rotation_values_ = resolved_rotation_values_;
    orientation_back_ = false;
    orientation_quarter_turns_ = 0;
    picked_rotation_offset_values_ = {};
    for (auto* correction : rotation_offset_) {
        if (correction == nullptr) continue;
        const QSignalBlocker blocker(correction);
        correction->setValue(0.0);
    }
    refresh_orientation_controls();
}

void ContainerPlacementSection::set_resolved_rotation(
        const zima::kernel::Vec3& value, bool valid) {
    placement_solution_valid_ = valid;
    // Failed references must not be committed, regardless of whether the
    // source is a general face, an analytic face or a curve. Preserve each
    // dialog's other existing confirmation rules.
    for(auto* owner=parent_widget_;owner;owner=owner->parentWidget()) {
        auto* properties=dynamic_cast<PropertiesSubWindow*>(owner);if(!properties)continue;
        auto* ok=properties->buttons()->button(QDialogButtonBox::Ok);if(!ok)break;
        if(!valid) {
            if(!placement_confirmation_blocked_)placement_previous_ok_enabled_=ok->isEnabled();
            placement_confirmation_blocked_=true;ok->setEnabled(false);
            reference_status_->setText(tr("Navržené reference umístění prvku nelze vyřešit."));
        } else if(placement_confirmation_blocked_) {
            placement_confirmation_blocked_=false;ok->setEnabled(placement_previous_ok_enabled_);
            set_remaining_translation_dof(remaining_translation_dof_);
        }
        break;
    }
    if (!valid) return;
    resolved_rotation_values_ = {value.x, value.y, value.z};
    refresh_rotation_field_states();
}

void ContainerPlacementSection::refresh_rotation_field_states() {
    for (std::size_t i = 0; i < rotation_.size(); ++i) {
        const bool constrained = orientation_reference_driven_ &&
            rotation_constraint_state_.constrained_axes[i];
        if (rotation_[i]) {
            const QSignalBlocker blocker(rotation_[i]);
            rotation_[i]->setValue(
                constrained ? resolved_rotation_values_[i]
                            : absolute_rotation_values_[i]);
            picked_rotation_values_[i]=constrained?std::nullopt:
                std::optional{std::pair{rotation_[i]->value(),absolute_rotation_values_[i]}};
            rotation_[i]->setEnabled(!constrained);
        }
        if (!rotation_offset_[i]) continue;
        rotation_offset_[i]->setEnabled(constrained);
    }
}

void ContainerPlacementSection::install_dof_label(QVBoxLayout* layout) {
    if (dof_label_ == nullptr || layout == nullptr) return;
    if (!dof_label_->property("placementStatusInstalled").toBool()) {
        auto* row=new QHBoxLayout;
        row->addWidget(dof_label_,1,Qt::AlignVCenter);
        row->addWidget(reference_status_,0,Qt::AlignRight|Qt::AlignVCenter);
        layout->addLayout(row);
        dof_label_->setProperty("placementStatusInstalled",true);
    }
    dof_label_->show();
    reference_status_->show();
}

void ContainerPlacementSection::set_orientation_locked(
        bool locked, const QString& source_label) {
    if (!with_orientation_) return;
    orientation_inherited_ = locked;
    orientation_inherited_label_ = source_label;
    refresh_orientation_table();
}

QString ContainerPlacementSection::first_position_reference_label() const {
    if (reference_items_[0] == nullptr) return {};
    const bool populated = !references_.empty() &&
        !(references_[0].owner_id.empty() && references_[0].semantic_key.empty());
    if (!populated) return {};
    const QString text = reference_items_[0]->text();
    const auto separator = text.indexOf(QStringLiteral(". "));
    return separator >= 0 ? text.mid(separator + 2) : text;
}

void ContainerPlacementSection::set_reference_request_callback(
    ReferenceRequestCallback callback) {
    reference_request_ = std::move(callback);
}

void ContainerPlacementSection::set_changed_callback(ChangedCallback callback) {
    changed_ = std::move(callback);
}

void ContainerPlacementSection::set_highlights_changed_callback(
    HighlightsChangedCallback callback) {
    highlights_changed_ = std::move(callback);
}

void ContainerPlacementSection::set_active_reference_index(
    std::optional<std::size_t> index) {
    if(index)end_branch_entry();
    active_reference_index_ = index;
    apply_reference_visual_states();
}

void ContainerPlacementSection::set_reference_inspected(
    std::size_t index, bool inspected) {
    auto& rows = index < 3 ? highlighted_reference_rows_
                           : highlighted_orientation_rows_;
    const std::size_t row = index < 3 ? index : index - 3;
    if (inspected) rows.insert(row);
    else rows.erase(row);
    apply_reference_visual_states();
    if (highlights_changed_) highlights_changed_();
}

void ContainerPlacementSection::clear_reference_highlights() {
    if (highlighted_reference_rows_.empty() &&
        highlighted_orientation_rows_.empty()) return;
    highlighted_reference_rows_.clear();
    highlighted_orientation_rows_.clear();
    apply_reference_visual_states();
    if (highlights_changed_) highlights_changed_();
}

bool ContainerPlacementSection::can_request_reference(std::size_t index) const {
    if (index >= reference_items_.size()) return true;
    const bool populated = index < references_.size() &&
        (!references_[index].owner_id.empty() || !references_[index].semantic_key.empty());
    return populated || remaining_translation_dof_ > 0 ||
        (position_rows_can_define_rotation_ && remaining_rotation_dof_ > 0);
}

void ContainerPlacementSection::apply_reference_visual_states() {
    rendered_empty_position_available_ = remaining_translation_dof_ > 0 ||
        (position_rows_can_define_rotation_ && remaining_rotation_dof_ > 0);
    for (std::size_t index = 0; index < reference_items_.size(); ++index) {
        if (auto* item = reference_items_[index]) {
            const bool available = can_request_reference(index);
            if (item->flags().testFlag(Qt::ItemIsEnabled) != available)
                item->setFlags(item->flags().setFlag(Qt::ItemIsEnabled, available));
            item->set_active_input(available && active_reference_index_ == index);
            if (auto* indicator = reference_indicators_[index]) indicator->setVisible(available);
            item->set_inspected(highlighted_reference_rows_.contains(index));
        }
        if (auto* button = reference_inspection_buttons_[index]) {
            const QSignalBlocker blocked(button);
            button->setChecked(highlighted_reference_rows_.contains(index));
        }
    }
    for (std::size_t row = 0; row < orientation_items_.size(); ++row) {
        if (auto* item = orientation_items_[row]) {
            item->set_active_input(active_reference_index_ == row + 3);
            item->set_inspected(highlighted_orientation_rows_.contains(row));
        }
        if (auto* button = orientation_inspection_buttons_[row]) {
            const QSignalBlocker blocked(button);
            button->setChecked(highlighted_orientation_rows_.contains(row));
        }
    }
}

void ContainerPlacementSection::initialize_from_references(
    const std::vector<zima::document::ConstructionReference>& references,
    const std::function<QString(const std::string&)>& label_for_semantic) {
    // `orientation_drives_rotation` alone does NOT mean "belongs in the
    // FRONT/TOP table": Point/Axis position references can drive rotation
    // while still remaining ordinary placement rows. Only the dedicated
    // orientation-table entries carry `orientation_only == true`; route by
    // that field exclusively so reopened dialogs keep every positional row
    // in "Umístění kontejneru" and only the user-picked FRONT/TOP entries
    // in "Orientace kontejneru". FRONT and TOP are fixed semantic slots;
    // never compact them, because a document may intentionally contain TOP
    // without an explicit FRONT override.
    references_.clear();reference_labels_.clear();empty_reference_locks_.fill(false);
    automatic_position_orientation_=references.empty();
    std::vector<zima::document::ConstructionReference> orientation_candidates(2);
    std::vector<QString> orientation_candidate_labels(2);
    for (const auto& reference : references) {
        const auto label = label_for_semantic
            ? label_for_semantic(reference.semantic_key)
            : readable_reference_kind(reference.semantic_key);
        // Route purely by orientation_only now (see the field's doc comment
        // in part_document.hpp): a position-table copy of a Plane/Axis
        // front/top reference has orientation_drives_rotation == true but
        // orientation_only == false, and must load back into the position
        // table like any other row -- only the dedicated, orientation-only
        // twin belongs in orientation_candidates. Each entry now carries
        // its own correct orientation_only flag, so no further pairing
        // reconstruction is needed (unlike before this field existed).
        if (with_orientation_ && reference.orientation_only &&
            reference.orientation_role != "direction") {
            const bool secondary = reference.orientation_role == "top" ||
                reference.orientation_role == "bottom" ||
                reference.orientation_role == "left" ||
                reference.orientation_role == "right";
            const std::size_t slot = secondary ? 1 : 0;
            orientation_candidates[slot] = reference;
            orientation_candidate_labels[slot] = label;
        } else {
            references_.push_back(reference);
            reference_labels_.push_back(label);
        }
    }
    orientation_references_ = std::move(orientation_candidates);
    orientation_labels_ = std::move(orientation_candidate_labels);
}

void ContainerPlacementSection::order_whole_origin_rows() {
    if(references_.size()!=3 || !zima::document::placement_references_use_whole_origin(references_))return;
    const auto rank=[](const auto& ref){return ref.semantic_key.ends_with("plane:xy")?0:ref.semantic_key.ends_with("plane:xz")?1:2;};
    bool changed=false;
    for(std::size_t i=0;i<3;++i)for(std::size_t j=i+1;j<3;++j)if(rank(references_[j])<rank(references_[i])) {
        std::swap(references_[i],references_[j]);
        if(reference_labels_.size()==3)std::swap(reference_labels_[i],reference_labels_[j]);
        std::swap(empty_reference_locks_[i],empty_reference_locks_[j]);
        changed=true;
    }
    if(changed){highlighted_reference_rows_.clear();refresh_reference_table();notify_changed();}
}

zima::document::ConstructionReference ContainerPlacementSection::prepare_reference(
        std::size_t index,zima::document::ConstructionReference reference) const {
    prepare_position_orientation(index,reference);
    auto position=references_;auto orientation=orientation_references_;auto locks=empty_reference_locks_;
    const auto result=zima::document::assign_placement_reference(
        {position,orientation,locks},with_orientation_,index,reference);
    if(result.error==zima::document::PlacementReferenceError::None)
        return index<3?position[index]:orientation[index-3];
    return reference; // set_reference reports the existing assignment error.
}

const zima::document::ConstructionReference* ContainerPlacementSection::position_orientation_driver(
        const zima::document::ConstructionReference& reference) const {
    if(reference.orientation_drives_rotation)return &reference;
    const auto paired=std::ranges::find_if(orientation_references_,[&](const auto& candidate) {
        return candidate.orientation_drives_rotation && candidate.owner_id==reference.owner_id &&
            candidate.semantic_key==reference.semantic_key && candidate.instance_path==reference.instance_path;
    });
    return paired==orientation_references_.end()?nullptr:&*paired;
}

void ContainerPlacementSection::prepare_position_orientation(
        std::size_t index,zima::document::ConstructionReference& reference) const {
    using zima::document::placement_position_only_role;
    if(index<3 && index<references_.size() && references_[index].perpendicular_distance &&
            !property("wholeOriginEntry").toBool() && branch_geometry_) {
        const auto pose=numeric_placement();
        if(zima::document::set_placement_perpendicular_distance(reference,references_without(index),
                branch_geometry_(),{pose.x,pose.y,pose.z})) {
            reference.measured_offset=reference.offset;
            reference.offset=references_[index].offset;
        }
    }
    if (index<references_.size() && index<3 && references_[index].use_angle &&
        !property("wholeOriginEntry").toBool()) {
        reference.use_angle=true;reference.use_axis=false;
        reference.offset=references_[index].offset;
        reference.flip=references_[index].flip;
        reference.orientation_only=false;reference.orientation_drives_rotation=false;
        reference.orientation_role=placement_position_only_role;
        if (branch_geometry_) {
            const auto pose=numeric_placement();
            auto pending=references_without(index);pending.push_back(reference);
            reference.measured_offset=zima::document::measure_placement_reference_value(
                reference,references_,branch_geometry_(),{pose.x,pose.y,pose.z});
            if(!reference.measured_offset)reference.measured_offset=zima::document::measure_placement_frame_angle(
                reference,pending,branch_geometry_(),pose);
        }
        return;
    }
    if(!with_orientation_ || index>=3 || property("wholeOriginEntry").toBool() || reference.orientation_only ||
       reference.station_mode!=zima::document::PlacementStationMode::None ||
       (!reference.orientation_drives_rotation && !reference.supports_offset))return;
    const auto previous=index<references_.size() && !references_[index].owner_id.empty()
        ? &references_[index] : nullptr;
    const bool has_orientation_choice=std::ranges::any_of(references_,[](const auto& value) {
        return value.orientation_drives_rotation || value.orientation_role==placement_position_only_role;
    }) || std::ranges::any_of(orientation_references_,[](const auto& value) {
        return value.orientation_drives_rotation;
    });
    const auto* previous_driver=previous ? position_orientation_driver(*previous) : nullptr;
    reference.orientation_drives_rotation=previous_driver ||
        (automatic_position_orientation_ && !has_orientation_choice);
    if(!previous && !reference.orientation_drives_rotation && automatic_position_orientation_ && branch_geometry_) {
        const auto existing=combined_references(3);
        auto proposed=reference;
        zima::document::assign_container_orientation_role(proposed,existing);
        auto trial=existing;trial.push_back(proposed);
        const auto pose=numeric_placement();const zima::kernel::Vec3 origin{pose.x,pose.y,pose.z};
        const auto& geometry=branch_geometry_();
        // A curved face already supplies the normal at the positioned point.
        // An additional automatic direction can rotate that normal instead of
        // merely locating the point. Preserve it; the explicit Orientation
        // checkbox remains available when the user wants another equation.
        const bool curved_normal=std::ranges::any_of(existing,[&](const auto& driver) {
            if(!driver.orientation_drives_rotation||driver.use_axis||driver.use_angle)return false;
            const auto* surface=zima::document::placement_surface(driver,geometry);
            return zima::document::placement_exact::is_surface(driver,geometry) ||
                (surface&&(surface->kind==zima::kernel::SurfaceGeometry::Kind::Cylinder||
                surface->kind==zima::kernel::SurfaceGeometry::Kind::Cone||
                surface->kind==zima::kernel::SurfaceGeometry::Kind::Sphere));
        });
        if(!curved_normal && zima::document::orientation_constraint_remaining_dof(trial,geometry,true,origin)<
           zima::document::orientation_constraint_remaining_dof(existing,geometry,true,origin))
            reference=std::move(proposed);
    }
    if(!reference.orientation_drives_rotation)
        reference.orientation_role=placement_position_only_role;
    else if(previous_driver)
        reference.orientation_role=previous_driver->orientation_role;
    else if(reference.orientation_role=="none" || reference.orientation_role==placement_position_only_role)
        reference.orientation_role="front";
}

bool ContainerPlacementSection::set_reference(std::size_t index,
    zima::document::ConstructionReference reference, const QString& label,
    QString* error_text, bool derive_orientation) {
    const auto picked=reference.picked_position;
    reference.picked_position.reset();
    const auto has_source=[](const auto& value) {
        return !value.owner_id.empty() || !value.semantic_key.empty();
    };
    const auto same_source=[](const auto& left,const auto& right) {
        return left.owner_id==right.owner_id &&
            left.semantic_key==right.semantic_key &&
            left.instance_path==right.instance_path;
    };
    const bool replacing=index<references_.size()&&has_source(references_[index]);
    const auto previous=replacing
        ?std::optional{references_[index]}
        :std::optional<zima::document::ConstructionReference>{};
    const bool seed=index==0 && references_.empty() && !empty_reference_locks_[0];
    prepare_position_orientation(index,reference);
    if(index<3 && reference.orientation_role==zima::document::placement_position_only_role)
        derive_orientation=false;
    const auto result=zima::document::assign_placement_reference(
        {references_,orientation_references_,empty_reference_locks_},
        with_orientation_,index,std::move(reference),derive_orientation);
    using Error=zima::document::PlacementReferenceError;
    if(result.error!=Error::None) {
        if(result.error==Error::Duplicate&&error_text)
            *error_text=tr("Stejnou referenci nelze zadat vícekrát.");
        if(result.error==Error::MissingMeasuredOffset) {
            if(reference_labels_.size()<=index)reference_labels_.resize(index+1);
            if(error_text)*error_text=tr("Současnou vzdálenost od reference nelze určit.");
        }
        return false;
    }
    if(index<3)for(auto& ref:references_){ref.solution_branch=0;ref.branch_sources.clear();}
    bool seed_from_picked_position=seed && picked.has_value();
    bool seed_from_owner_origin=false;
    if(index==0 && !references_[0].use_axis) {
        const auto* surface=surface_resolver_?surface_resolver_(references_[0]):nullptr;
        if(surface && surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane &&
            !planar_face_capture_policy_) {
            // One ordinary planar support places its container directly above
            // the owning Origin: start at that Origin in the current editing
            // frame, then let resolve_placement() project it normally onto the
            // support.  Never inherit an arbitrary View pick or the tangential
            // coordinates left by a different, previously selected plane.
            seed_from_picked_position=false;
            const bool only_position_reference=std::ranges::none_of(
                references_.begin()+1,references_.end(),has_source);
            const bool changed_source=!previous ||
                !same_source(*previous,references_[0]);
            seed_from_owner_origin=only_position_reference&&changed_source;
        }
        if(seed) {
            bool capture=surface && surface->kind!=
                zima::kernel::SurfaceGeometry::Kind::Plane;
            if(!capture && branch_geometry_) {
                const auto& ref=references_[0];
                const auto& geometry=branch_geometry_();
                capture=zima::document::placement_exact::is_surface(ref,geometry) || std::ranges::any_of(geometry.edges,[&](const auto& edge) {
                    return edge.exact_spline && edge.exact_spline->degree>1 &&
                        edge.reference.owner_id==ref.owner_id && edge.reference.semantic_key==ref.semantic_key &&
                        edge.reference.instance_path==ref.instance_path;
                });
            }
            // Opening/Thread additionally captures signed distances from a
            // point picked on a planar face. Keep this opt-in so ordinary
            // containers and datum planes retain their zero-offset workflow.
            capture|=planar_face_capture_policy_ && picked && surface &&
                surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane;
            if(capture)empty_reference_locks_[1]=
                empty_reference_locks_[2]=true;
        }
    }
    if(error_text)error_text->clear();
    if(seed_from_owner_origin)for(std::size_t axis=0;axis<3;++axis) {
        const char* key=axis==0?"x":axis==1?"y":"z";
        if(!value_locks_.contains(key)) {
            const QSignalBlocker blocked(translation_[axis]);
            translation_[axis]->setValue(0.0);
            picked_translation_values_[axis]=
                std::pair{translation_[axis]->value(),0.0};
        }
    }
    // A picked position has already been projected onto its mathematical
    // support. Keep all unlocked components when publishing that solution,
    // including coordinates that remain tangential degrees of freedom.
    accept_full_owner_origin_projection_=seed_from_owner_origin || seed_from_picked_position;
    if(seed_from_picked_position && picked)for(std::size_t axis=0;axis<3;++axis) {
        const char* key=axis==0?"x":axis==1?"y":"z";
        if(!value_locks_.contains(key) && std::isfinite((*picked)[axis])) {
            const QSignalBlocker blocked(translation_[axis]);
            translation_[axis]->setValue((*picked)[axis]);
            picked_translation_values_[axis]=std::pair{translation_[axis]->value(),(*picked)[axis]};
        }
    }
    if(index>=3) {
        const auto slot=index-3;
        if(orientation_labels_.size()<=slot)orientation_labels_.resize(slot+1);
        orientation_labels_[slot]=label;refresh_orientation_table();notify_changed();return true;
    }
    if(reference_labels_.size()<=index)reference_labels_.resize(index+1);
    reference_labels_[index]=label.trimmed().isEmpty()?readable_reference_kind(references_[index].semantic_key):label;
    if(with_orientation_&&derive_orientation&&references_[index].supports_offset) {
        if(orientation_labels_.size()<2)orientation_labels_.resize(2);
        if(result.mirrored_orientation) {
            orientation_labels_[*result.mirrored_orientation]=reference_labels_[index];
            refresh_orientation_table();
        }
    }
    refresh_reference_table();notify_changed();return true;
}

void ContainerPlacementSection::set_remaining_translation_dof(int dof) {
    remaining_translation_dof_ = std::clamp(dof, 0, 3);
    if (dof_label_ != nullptr) {
        const int total_dof = remaining_translation_dof_ + remaining_rotation_dof_;
        dof_label_->setText(tr("Zbývající stupně volnosti: %1").arg(total_dof));
        if (reference_status_ != nullptr) {
            reference_status_->setText(total_dof == 0 ? tr("Plně určené") : QString());
        }
    }
    // Compare the desired presentation with the rendered table, rather than
    // the previous translation DOF: rotation setters update their state
    // before entering here. Extent dragging must retain the existing row
    // widgets, focus and inspection state when their presentation is unchanged.
    const int position_dof = remaining_translation_dof_ +
        (position_rows_can_define_rotation_ ? remaining_rotation_dof_ : 0);
    const auto visible = std::min<std::size_t>(3, references_.size() +
        (position_dof > 0 ? 1 : 0));
    if (reference_table_ != nullptr &&
        (reference_table_->rowCount() != static_cast<int>(visible) ||
         rendered_third_point_is_station_ != third_point_is_station_))
        refresh_reference_table();
    else if (rendered_empty_position_available_ != (position_dof > 0))
        apply_reference_visual_states();
}

void ContainerPlacementSection::set_remaining_rotation_dof(int dof) {
    zima::document::OrientationConstraintState state;
    state.remaining_dof = std::clamp(dof, 0, 3);
    if (state.remaining_dof == 0) {
        state.constrained_axes = {true, true, true};
    } else if (state.remaining_dof == 1) {
        // Compatibility for callers that only know the rank. All current
        // one-reference automatic placement roles start as FRONT/local-Y.
        state.constrained_axes = {true, false, true};
    }
    set_rotation_constraint_state(state);
}

void ContainerPlacementSection::set_rotation_constraint_state(
        const zima::document::OrientationConstraintState& state) {
    rotation_constraint_state_ = state;
    rotation_constraint_state_.remaining_dof =
        std::clamp(rotation_constraint_state_.remaining_dof, 0, 3);
    remaining_rotation_dof_ = rotation_constraint_state_.remaining_dof;
    refresh_rotation_field_states();
    set_remaining_translation_dof(remaining_translation_dof_);
}

std::vector<zima::document::ConstructionReference>
ContainerPlacementSection::populated_references() const {
    std::vector<zima::document::ConstructionReference> result;
    for (const auto& reference : references_) {
        if (reference.owner_id.empty() && reference.semantic_key.empty()) continue;
        result.push_back(reference);
    }
    return result;
}

std::size_t ContainerPlacementSection::first_empty_position_index() const {
    for (std::size_t index = 0; index < 3; ++index) {
        if (index >= references_.size() ||
            (references_[index].owner_id.empty() &&
             references_[index].semantic_key.empty())) return index;
    }
    return 3;
}

std::vector<zima::document::ConstructionReference>
ContainerPlacementSection::combined_references(std::size_t required) const {
    const auto populated = populated_references();
    std::vector<zima::document::ConstructionReference> result(populated.begin(),
        populated.begin() + static_cast<std::ptrdiff_t>(
            std::min(required, populated.size())));
    for (const auto& reference : orientation_references_) {
        if (reference.owner_id.empty() && reference.semantic_key.empty()) continue;
        result.push_back(reference);
    }
    return result;
}

std::vector<zima::document::ConstructionReference>
ContainerPlacementSection::references_without(std::size_t index) const {
    auto result=zima::document::combined_placement_references(references_,orientation_references_,index);
    if(index<3)for(auto& ref:result){ref.solution_branch=0;ref.branch_sources.clear();}
    return result;
}

std::set<std::string> ContainerPlacementSection::highlighted_reference_owner_ids() const {
    std::set<std::string> owner_ids;
    for (const auto row : highlighted_reference_rows_) {
        if (row < references_.size()) owner_ids.insert(references_[row].owner_id);
    }
    for (const auto row : highlighted_orientation_rows_) {
        if (row < orientation_references_.size())
            owner_ids.insert(orientation_references_[row].owner_id);
    }
    return owner_ids;
}

std::vector<zima::document::ConstructionReference>
ContainerPlacementSection::highlighted_reference_entries() const {
    std::vector<zima::document::ConstructionReference> entries;
    for (const auto row : highlighted_reference_rows_) {
        if (row < references_.size()) entries.push_back(references_[row]);
    }
    for (const auto row : highlighted_orientation_rows_) {
        if (row < orientation_references_.size())
            entries.push_back(orientation_references_[row]);
    }
    return entries;
}

void ContainerPlacementSection::toggle_reference_highlight(std::size_t row) {
    if (highlighted_reference_rows_.count(row)) highlighted_reference_rows_.erase(row);
    else highlighted_reference_rows_.insert(row);
    apply_reference_visual_states();
    if (highlights_changed_) highlights_changed_();
}

void ContainerPlacementSection::toggle_orientation_highlight(std::size_t row) {
    if (highlighted_orientation_rows_.count(row)) highlighted_orientation_rows_.erase(row);
    else highlighted_orientation_rows_.insert(row);
    apply_reference_visual_states();
    if (highlights_changed_) highlights_changed_();
}

void ContainerPlacementSection::set_branch_geometry_resolver(GeometryResolver resolver) {
    branch_geometry_=std::move(resolver);refresh_solution_branch();
}
void ContainerPlacementSection::set_point_circle_plane_policy(bool enabled) {
    if(point_circle_plane_policy_==enabled)return;
    point_circle_plane_policy_=enabled;refresh_solution_branch();
}
void ContainerPlacementSection::refresh_derived_offsets() {
    if(!branch_geometry_)return;
    const auto derived=point_circle_plane_policy_
        ? zima::document::point_circle_plane_offsets(references_,branch_geometry_())
        : std::vector<std::optional<double>>(references_.size());
    for(std::size_t i=0;i<references_.size() && i<reference_offset_fields_.size();++i) {
        auto* field=reference_offset_fields_[i];
        if(!field || (references_[i].owner_id.empty() && references_[i].semantic_key.empty()))continue;
        const QSignalBlocker block(field);
        const bool was_derived=field->property("pointCircleDerivedOffset").toBool();
        if(derived[i] || was_derived) {
            field->setValue(derived[i].value_or(zima::document::placement_reference_display_value(references_[i])));
            field->setReadOnly(derived[i].has_value() || references_[i].offset_locked);
            if(auto* lock=field->findChild<QToolButton*>("numericValueLockButton"))lock->setEnabled(!derived[i]);
            field->setProperty("pointCircleDerivedOffset",derived[i].has_value());
            field->setToolTip(derived[i] ? tr("Vzdálenost je daná kružnicí. Původní hodnota se obnoví při naklonění roviny.") : QString{});
        }
    }
}
std::vector<zima::document::Placement> ContainerPlacementSection::solution_branches() const {
    if(!branch_geometry_)return {};
    auto p=numeric_placement();p.references=combined_references(3);
    if(point_circle_plane_policy_) {
        const auto derived=zima::document::point_circle_plane_offsets(p.references,branch_geometry_());
        for(std::size_t i=0;i<derived.size();++i)if(derived[i])p.references[i].offset=*derived[i];
    }
    return zima::document::placement_solution_branches(std::move(p),branch_geometry_());
}
void ContainerPlacementSection::refresh_solution_branch() {
    if(!branch_geometry_)return;
    refresh_derived_offsets();
    const auto p=numeric_placement();
    auto effective=references_;
    if(point_circle_plane_policy_) {
        const auto derived=zima::document::point_circle_plane_offsets(effective,branch_geometry_());
        for(std::size_t i=0;i<derived.size();++i)if(derived[i])effective[i].offset=*derived[i];
    }
    zima::document::initialize_placement_solution_branch(effective,branch_geometry_(),{p.x,p.y,p.z});
    for(std::size_t i=0;i<references_.size();++i) {
        references_[i].solution_branch=effective[i].solution_branch;
        references_[i].branch_sources=effective[i].branch_sources;
    }
    const bool selected=std::ranges::any_of(references_,[](const auto& ref){return ref.solution_branch!=0;});
    const bool alternatives=!solution_branches().empty();
    branch_table_->setVisible(selected || alternatives);
    branch_eye_->setEnabled(selected || alternatives);
}
void ContainerPlacementSection::set_branch_entry_active(bool active) {
    if(active)set_active_reference_index(std::nullopt);
    branch_item_->set_active_input(active);branch_table_->viewport()->update();
}
void ContainerPlacementSection::end_branch_entry() {
    set_branch_entry_active(false);set_branch_inspected(false);
}
void ContainerPlacementSection::set_branch_inspected(bool inspected) {
    branch_inspected_=inspected;branch_item_->set_inspected(inspected);
    const QSignalBlocker block(branch_eye_);branch_eye_->setChecked(inspected);branch_table_->viewport()->update();
}
void ContainerPlacementSection::select_solution_branch(const zima::document::Placement& p) {
    for(auto& ref:references_)for(const auto& chosen:p.references)
        if(ref.owner_id==chosen.owner_id && ref.semantic_key==chosen.semantic_key && ref.instance_path==chosen.instance_path) {
            ref.solution_branch=chosen.solution_branch;ref.branch_sources=chosen.branch_sources;
        }
    const std::array<double,3> point{p.x,p.y,p.z};
    for(std::size_t i=0;i<3;++i) {
        const QSignalBlocker block(translation_[i]);translation_[i]->setValue(point[i]);
        picked_translation_values_[i]=std::pair{translation_[i]->value(),point[i]};
    }
    set_branch_entry_active(false);notify_changed();
}
void ContainerPlacementSection::notify_changed() {
    if(branch_item_->is_active_input() || branch_inspected_) {
        end_branch_entry();
        if(branch_request_)branch_request_(false);
    }
    refresh_solution_branch();
    if (changed_) changed_();
}

void ContainerPlacementSection::remove_reference(std::size_t index) {
    const bool removed_driver=index<references_.size() &&
        references_[index].orientation_drives_rotation;
    const auto removed = zima::document::remove_placement_reference(
        {references_, orientation_references_, empty_reference_locks_}, with_orientation_, index);
    if (!removed.changed) return;
    if(removed_driver || removed.paired_orientation) automatic_position_orientation_=false;
    const auto remaining = combined_references(3);
    if(remaining.empty())automatic_position_orientation_=true;
    const bool has_orientation_driver = std::ranges::any_of(
        remaining, [](const auto& reference) {
            return reference.orientation_drives_rotation;
        });
    const auto position_count = std::ranges::count_if(
        remaining, [](const auto& reference) {
            return !reference.orientation_only;
        });
    // The changed callback immediately publishes a preview. Preserve the
    // currently displayed world frame before that callback when removal has
    // made orientation free; waiting for the subsequent solver result would
    // let one preview use stale loaded absolute angles and visibly jump.
    if (orientation_reference_driven_ && !has_orientation_driver &&
        (!position_rows_can_define_rotation_ || position_count < 3)) {
        preserve_resolved_orientation_as_absolute();
    }
    if(index<3)for(auto& ref:references_){ref.solution_branch=0;ref.branch_sources.clear();}
    if (index < 3) {
        highlighted_reference_rows_.erase(index);
        if (index < reference_labels_.size()) reference_labels_[index].clear();
        if (reference_labels_.size() > references_.size()) reference_labels_.resize(references_.size());
        if (removed.paired_orientation) {
            const auto slot = *removed.paired_orientation;
            if (slot < orientation_labels_.size())
                orientation_labels_.erase(orientation_labels_.begin() + static_cast<std::ptrdiff_t>(slot));
            // Inspection follows the surviving source when TOP becomes FRONT.
            std::set<std::size_t> retained;
            for (const auto row : highlighted_orientation_rows_)
                if (row != slot) retained.insert(row > slot ? row - 1 : row);
            highlighted_orientation_rows_ = std::move(retained);
            refresh_orientation_table();
        }
        refresh_reference_table();
    } else {
        const auto slot = index - 3;
        highlighted_orientation_rows_.erase(slot);
        if (slot < orientation_labels_.size()) orientation_labels_[slot].clear();
        refresh_orientation_table();
    }
    notify_changed();
    if (highlights_changed_) highlights_changed_();
    // The preview callback can rebuild the View and clear its picking filter.
    // Arm the removed row afterwards, so the next pick replaces that source.
    // Removing the final source compacts all empty rows. Its former slot may
    // no longer exist (including a final FRONT/TOP source): restart at row 0.
    const std::size_t next=remaining.empty()?0:index;
    if (reference_request_ && can_request_reference(next)) reference_request_(next);
}

void ContainerPlacementSection::set_reference_label_resolver(ReferenceLabelResolver resolver) {
    reference_label_resolver_ = std::move(resolver);
    refresh_reference_table();
    refresh_orientation_table();
}

void ContainerPlacementSection::refresh_reference_table() {
    if (reference_table_ == nullptr) return;
    rendered_third_point_is_station_ = third_point_is_station_;
    reference_items_.fill(nullptr);
    reference_indicators_.fill(nullptr);
    reference_offset_fields_.fill(nullptr);
    reference_inspection_buttons_.fill(nullptr);
    reference_table_->setRowCount(0);
    // Offer another empty row whenever ANY degree of freedom (position OR
    // rotation) is still open, not only translation: a plain point reference
    // fully fixes X/Y/Z immediately, but a 2nd/3rd point still carries real
    // information -- it is what lets an Axis/Plane derive its direction/
    // normal from "2 points define an axis"/"3 points define a plane" (the
    // classic history-order-dependent shortcut: 1st point = origin, 2nd =
    // direction, 3rd = plane-completing point), which would otherwise be
    // impossible to enter once translation alone reaches 0.
    const int position_dof = remaining_translation_dof_ +
        (position_rows_can_define_rotation_ ? remaining_rotation_dof_ : 0);
    const std::size_t visible = std::min<std::size_t>(3, references_.size() +
        (position_dof > 0 ? 1 : 0));
    const auto palette = parent_widget_->palette();
    for (std::size_t index = 0; index < visible; ++index) {
        // A middle row can be an empty "hole" left by remove_reference()
        // (only a trailing hole is popped off references_ entirely) --
        // treat it exactly like the trailing not-yet-picked placeholder row.
        const bool populated = index < references_.size() &&
            !(references_[index].owner_id.empty() &&
              references_[index].semantic_key.empty());
        const auto resolved = populated && reference_label_resolver_
            ? reference_label_resolver_(references_[index]) : std::optional<QString>{};
        const bool missing = populated && reference_label_resolver_ && !resolved;
        if (missing) highlighted_reference_rows_.erase(index);
        reference_table_->insertRow(static_cast<int>(index));
        auto* indicator = zima::ui::build_reference_row_indicator(
            [this, index] { remove_reference(index); });
        reference_indicators_[index] = indicator;
        reference_table_->setCellWidget(static_cast<int>(index), 0,
            zima::ui::centered_cell_widget(indicator));

        auto* reference = new zima::ui::ReferenceCellItem(
            QStringLiteral("%1. %2").arg(index + 1).arg(tr("Vybrat referenci")));
        reference_items_[index] = reference;
        reference_table_->setItem(static_cast<int>(index), 1, reference);

        const auto station_mode = populated ? references_[index].station_mode
            : zima::document::PlacementStationMode::None;
        const bool fraction = station_mode == zima::document::PlacementStationMode::Fraction;
        const bool angle=index<references_.size() && references_[index].use_angle;
        auto* offset = new UnitDoubleSpinBox(angle ? InputQuantity::Angle : fraction ? InputQuantity::Scalar : InputQuantity::Length,
            reference_table_);
        offset->setProperty("zimaUniformNumericColumn", true);
        offset->setRange(station_mode == zima::document::PlacementStationMode::None ? -1'000'000'000.0 : 0.,
            fraction ? 1. : 1'000'000'000.0);
        offset->set_display_decimals(decimal_places_);
        if (!fraction) {
            offset->setProperty("zimaFixedNumericStep", true);
            offset->setSingleStep(1.0 / offset->native_per_unit());
        }
        // Keep the offset column no wider than one value at the configured
        // display precision. QDoubleSpinBox::sizeHint() otherwise uses
        // the full ±1e9 range and needlessly steals most of the useful text
        // width from the Reference column.
        const QString zero_text = QStringLiteral("-") +
            offset->locale().toString(0.0, 'f', decimal_places_) +
            offset->suffix();
        const int spin_width = offset->fontMetrics().horizontalAdvance(zero_text) +
            offset->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, offset) +
            2 * offset->style()->pixelMetric(
                    QStyle::PM_SpinBoxFrameWidth, nullptr, offset) +
            36;
        offset->setFixedWidth(spin_width);
        if (populated) {
            reference->set_reference(
                QString::fromStdString(references_[index].semantic_key));
            reference->setText(QStringLiteral("%1. %2").arg(index + 1).arg(
                index < reference_labels_.size()
                    ? reference_labels_[index]
                    : readable_reference_kind(references_[index].semantic_key)));
            reference->set_checked(true);
            reference->setForeground(QBrush());
            if (reference_label_resolver_)
                reference->setText(resolved ? QStringLiteral("%1. %2").arg(index + 1).arg(*resolved) : QString{});
            reference->set_missing(missing);
            if(index==2 && third_point_is_station_) {
                reference->setText(reference->text()+tr(" — poloha podél hrany"));
                reference->setToolTip(tr("Bod určuje polohu svým kolmým průmětem na první vybranou hranu."));
            }
            offset->setValue(zima::document::placement_reference_display_value(references_[index]));
            offset->setEnabled(!missing && references_[index].supports_offset);
            connect(offset, &QDoubleSpinBox::valueChanged, this,
                [this, index](double value) {
                    if (index < references_.size() && !reference_offset_fields_[index]->property("pointCircleDerivedOffset").toBool()) {
                        edit_reference_offset(index, value);
                    }
                });
        } else {
            reference->set_placeholder_style(palette.color(QPalette::Mid));
            offset->setReadOnly(true);
        }
        const bool locked=populated?references_[index].offset_locked:empty_reference_locks_[index];
        const auto populated_index=std::count_if(references_.begin(),references_.begin()+std::min(index,references_.size()),
            [](const auto& value){return !value.owner_id.empty() || !value.semantic_key.empty();});
        const auto lock_key=populated?"placement:reference_offset:"+std::to_string(populated_index)
            :"placement:reference_slot:"+std::to_string(index);
        bind_numeric_value_lock(offset,lock_key,locked,
            [this,index,populated](bool state){
                if(populated)references_[index].offset_locked=state;else empty_reference_locks_[index]=state;
                notify_changed();
            },populated);
        reference_offset_fields_[index] = offset;
        reference_table_->setCellWidget(static_cast<int>(index), 3, offset);
        auto* type=new QComboBox(reference_table_);
        type->setObjectName(QStringLiteral("placementReferenceType%1").arg(index));
        const auto* surface=populated&&surface_resolver_?surface_resolver_(references_[index]):nullptr;
        const bool perpendicular_available=populated && branch_geometry_ &&
            zima::document::placement_reference_supports_perpendicular_distance(references_[index],branch_geometry_());
        bool angle_available=false;
        bool axis_angle=false;
        if (branch_geometry_ && !zima::document::placement_references_use_whole_origin(references_)) {
            const auto& geometry=branch_geometry_();
            const bool other_angle=std::ranges::any_of(references_,[&](const auto& ref) {
                return ref.use_angle && &ref!= (index<references_.size()?&references_[index]:nullptr);
            });
            angle_available=!other_angle && zima::document::placement_angle_cylinder(references_,geometry);
            if (angle_available && populated) {
                auto candidate=references_[index];
                candidate.use_axis=false;candidate.orientation_only=false;candidate.orientation_drives_rotation=false;
                candidate.use_angle=true;candidate.supports_offset=true;candidate.offset=0.;
                const auto frame=zima::document::cylindrical_angle_frame(candidate,references_,geometry);
                angle_available=frame.has_value();axis_angle=frame && frame->on_axis;
            }
        }
        if (station_mode != zima::document::PlacementStationMode::None) {
            type->addItem(tr("Vzdálenost po dráze"),false);
            type->addItem(tr("Poměr délky dráhy"),true);
            type->setCurrentIndex(fraction ? 1 : 0);
        } else if (populated && references_[index].orientation_only) {
            type->addItem(tr("Směr"),3);
            if(angle_available)type->addItem(tr("Úhel"),2);
        } else if(perpendicular_available) {
            type->addItem(tr("Na geometrii"),4);
            type->addItem(tr("Vzdálenost"),5);
            type->setCurrentIndex(references_[index].perpendicular_distance?1:0);
            type->setToolTip(tr("Kolmá vzdálenost počátku kontejneru od hrany nebo osy. Znaménko určuje stranu; nulová vzdálenost zachová zvolenou stranu."));
        } else if(surface || (populated && references_[index].supports_offset) || angle_available || angle) {
            type->addItem(tr("Vzdálenost"),0);
            if(surface && zima::document::placement_surface_has_axis(*surface))type->addItem(tr("Osa"),1);
            if(angle_available || angle)type->addItem(tr("Úhel"),2);
            if(axis_angle)type->addItem(tr("Směr"),3);
            type->setCurrentIndex(type->findData(angle?2:(populated&&references_[index].use_axis?1:0)));
        } else if(populated) {
            type->addItem(tr("Na geometrii"),4);
        }
        if(angle_available || angle)type->setToolTip(tr("Úhel od vybrané roviny: na ploše válce nebo kužele určuje polohu po obvodu, na ose otáčí rámec bez změny polohy. Kladný směr určuje pravidlo pravé ruky."));
        type->setEnabled(type->count()>0&&!missing&&type->currentData().isValid());
        reference_table_->setCellWidget(static_cast<int>(index),2,type);
        connect(type,&QComboBox::currentIndexChanged,this,[this,index,type,axis_angle](int selected) {
            if(selected<0||!type->currentData().isValid())return;
            if(index>=references_.size())references_.resize(index+1);
            auto& ref=references_[index];
            if(type->currentData().toInt()==4 || type->currentData().toInt()==5) {
                const auto previous=ref;
                if(type->currentData().toInt()==5) {
                    const auto pose=numeric_placement();
                    if(!branch_geometry_ || !zima::document::set_placement_perpendicular_distance(
                            ref,references_,branch_geometry_(),{pose.x,pose.y,pose.z})) {
                        ref=previous;refresh_reference_table();return;
                    }
                } else {
                    ref.perpendicular_distance.reset();ref.supports_offset=false;ref.offset=0.;
                }
                for(auto& stored:references_){stored.solution_branch=0;stored.branch_sources.clear();}
                for(auto& oriented:orientation_references_)
                    if(oriented.owner_id==ref.owner_id && oriented.semantic_key==ref.semantic_key && oriented.instance_path==ref.instance_path) {
                        oriented.perpendicular_distance=ref.perpendicular_distance;
                        oriented.supports_offset=ref.supports_offset;oriented.offset=ref.offset;
                    }
                accept_full_owner_origin_projection_=true;
                refresh_reference_table();refresh_orientation_table();notify_changed();return;
            }
            if (ref.station_mode != zima::document::PlacementStationMode::None) {
                const bool fraction=type->currentData().toBool();
                if (!branch_geometry_ || references_.empty()) return;
                const auto& geometry=branch_geometry_();
                const auto anchor=std::ranges::find_if(geometry.points,[&](const auto& point) {
                    return point.reference.owner_id==ref.owner_id && point.reference.semantic_key==ref.semantic_key &&
                        point.reference.instance_path==ref.instance_path;
                });
                if (anchor==geometry.points.end()) return;
                const auto route=zima::document::placement_route_for_reference(references_.front(),geometry);
                const auto span=zima::kernel::placement_route_span(route,anchor->position);
                if (!span) return;
                const double available=span->available();
                if (fraction && ref.offset > available) {
                    const QSignalBlocker unchanged(type);
                    type->setCurrentIndex(0);
                    return;
                }
                ref.offset=fraction ? (available>0. ? ref.offset/available : 0.) : ref.offset*available;
                ref.station_mode=fraction ? zima::document::PlacementStationMode::Fraction
                    : zima::document::PlacementStationMode::Distance;
                refresh_reference_table();
                notify_changed();
                return;
            }
            for(auto& stored:references_){stored.solution_branch=0;stored.branch_sources.clear();}
            const bool was_angle=ref.use_angle;
            ref.use_angle=type->currentData().toInt()==2;
            ref.use_axis=type->currentData().toInt()==1;
            ref.supports_offset=!ref.use_axis;
            if (ref.use_angle!=was_angle) {
                if (ref.use_angle) {
                    // On an axis the Angle replaces only the secondary frame
                    // direction. Keep the authored correction/back/quarter
                    // turn while measuring the current roll in that same frame.
                    if (!axis_angle && position_orientation_driver(ref)) preserve_resolved_orientation_as_absolute();
                    ref.orientation_drives_rotation=false;ref.orientation_only=false;ref.orientation_role="position_only";
                    for (std::size_t slot=0;slot<orientation_references_.size();++slot) {
                        auto& oriented=orientation_references_[slot];
                        if (oriented.owner_id==ref.owner_id && oriented.semantic_key==ref.semantic_key &&
                            oriented.instance_path==ref.instance_path) {
                            oriented={};highlighted_orientation_rows_.erase(slot);
                            if (slot<orientation_labels_.size()) orientation_labels_[slot].clear();
                        }
                    }
                }
                const auto pose=numeric_placement();
                const double initial=zima::document::placement_reference_stored_value(ref,0.);
                auto measured=branch_geometry_ ? zima::document::measure_placement_reference_value(
                    ref,references_,branch_geometry_(),{pose.x,pose.y,pose.z}) : std::nullopt;
                if(!measured && branch_geometry_)measured=zima::document::measure_placement_frame_angle(
                    ref,combined_references(3),branch_geometry_(),pose);
                ref.offset=measured.value_or(initial);
            }
            if(type->currentData().toInt()==3) {
                ref.use_angle=false;ref.use_axis=false;ref.supports_offset=false;ref.offset=0.;
                ref.orientation_only=true;ref.orientation_drives_rotation=true;ref.orientation_role="direction";
            }
            if(ref.use_axis)ref.offset=0;
            for(auto& oriented:orientation_references_)
                if(oriented.owner_id==ref.owner_id&&oriented.semantic_key==ref.semantic_key&&
                    oriented.instance_path==ref.instance_path) {
                    oriented.use_axis=ref.use_axis;oriented.supports_offset=ref.supports_offset;
                    oriented.offset=ref.offset;
                }
            // Seed the freely movable axial position from the full face extent.
            // This is an initial value, not an extra constraint on that station.
            if(ref.use_axis && index==0 && surface_resolver_) {
                if(const auto* s=surface_resolver_(ref)) {
                    const double t=(s->axial_min+s->axial_max)*.5;
                    const std::array values{s->origin.x+s->axis.x*t,
                        s->origin.y+s->axis.y*t,s->origin.z+s->axis.z*t};
                    for(std::size_t i=0;i<3;++i){QSignalBlocker block(translation_[i]);translation_[i]->setValue(values[i]);}
                    if(axis_extent_)axis_extent_(s->axial_max-s->axial_min);
                }
            }
            refresh_reference_table();refresh_orientation_table();
            notify_changed();
        });
        auto* inspection = zima::ui::build_reference_inspection_button(
            populated && !missing, highlighted_reference_rows_.contains(index),
            [this, index](bool) { toggle_reference_highlight(index); });
        reference_inspection_buttons_[index] = inspection;
        reference_table_->setCellWidget(static_cast<int>(index), 4,
            zima::ui::centered_cell_widget(inspection));
        if (with_orientation_) {
            auto* orientation = new QCheckBox(reference_table_);
            orientation->setAccessibleName(tr("Orientace"));
            const auto& ref = populated ? references_[index] : zima::document::ConstructionReference{};
            bool eligible = false;
            if (populated && !missing && !ref.orientation_only && !ref.use_angle) {
                eligible = position_orientation_driver(ref) || ref.supports_offset || ref.use_axis ||
                    ref.orientation_role==zima::document::placement_position_only_role;
                if (!eligible && branch_geometry_) {
                    const auto& geometry=branch_geometry_();
                    const auto matches=[&](const auto& item) {
                        const auto& key=item.reference;
                        return key.owner_id==ref.owner_id && key.semantic_key==ref.semantic_key &&
                            key.instance_path==ref.instance_path;
                    };
                    eligible=std::ranges::any_of(geometry.axes,matches) ||
                        std::ranges::any_of(geometry.edges,matches);
                }
            }
            orientation->setEnabled(eligible);
            orientation->setChecked(eligible && position_orientation_driver(ref));
            reference_table_->setCellWidget(static_cast<int>(index), 5,
                zima::ui::centered_cell_widget(orientation));
            connect(orientation, &QCheckBox::toggled, this, [this,index](bool checked) {
                automatic_position_orientation_=false;
                if(!checked)preserve_resolved_orientation_as_absolute();
                for (std::size_t row=0;row<references_.size();++row) {
                    auto& positional=references_[row];
                    if(positional.orientation_only || row!=index) continue;
                    for(std::size_t slot=0;slot<orientation_references_.size();++slot) {
                        auto& oriented=orientation_references_[slot];
                        if(oriented.owner_id!=positional.owner_id || oriented.semantic_key!=positional.semantic_key ||
                           oriented.instance_path!=positional.instance_path) continue;
                        oriented={};
                        if(slot<orientation_labels_.size())orientation_labels_[slot].clear();
                        highlighted_orientation_rows_.erase(slot);
                    }
                    positional.orientation_drives_rotation=false;
                    positional.orientation_role=zima::document::placement_position_only_role;
                    if(checked)zima::document::assign_container_orientation_role(positional,combined_references(3));
                }
                refresh_reference_table();
                refresh_orientation_table();
                notify_changed();
                if(highlights_changed_)highlights_changed_();
            });
        }
        const int header_width = reference_table_->horizontalHeader()
            ->fontMetrics().horizontalAdvance(tr("Odsazení")) + 14;
        reference_table_->horizontalHeader()->setSectionResizeMode(
            3, QHeaderView::Fixed);
        reference_table_->horizontalHeader()->resizeSection(
            3, std::max(spin_width + 2, header_width));
        zima::ui::set_reference_row_populated(indicator, populated);
    }
    // The empty table can report a zero header hint during construction.
    // Measure after populating it so the third row stays above the branch field.
    reference_table_->setFixedHeight(reference_table_->horizontalHeader()->sizeHint().height() +
        3 * reference_table_->verticalHeader()->defaultSectionSize() + reference_table_->frameWidth() * 2);
    reference_table_->horizontalHeaderItem(3)->setText(
        std::ranges::any_of(references_,[](const auto& ref){return ref.use_angle;}) ? tr("Hodnota") : tr("Odsazení"));
    refresh_derived_offsets();
    apply_reference_visual_states();
}

void ContainerPlacementSection::edit_reference_offset(std::size_t index, double value) {
    const auto previous_valid = placement_solution_valid_;
    const auto previous_numeric = numeric_placement();
    const auto previous_references = references_;
    const auto previous_orientation = orientation_references_;
    const bool previous_driven = orientation_reference_driven_;
    const auto previous_rotation_state = rotation_constraint_state_;
    references_[index].offset = zima::document::placement_reference_stored_value(references_[index], value);
    const auto* support = surface_resolver_ ? surface_resolver_(references_[index]) : nullptr;
    const bool curved = (support && support->kind != zima::kernel::SurfaceGeometry::Kind::Plane) ||
        (branch_geometry_ && zima::document::placement_exact::is_surface(references_[index], branch_geometry_()));
    // Curved offsets move along their exact normal, including free coordinates.
    if (curved || references_[index].perpendicular_distance) accept_full_owner_origin_projection_ = true;
    placement_solution_valid_.reset();
    notify_changed();
    // Consume the owning dialog's ordinary synchronous solve. Valid edits do
    // not run an additional solver or publish another preview. An already
    // unresolved definition remains editable through intermediate values.
    if (previous_valid != true || placement_solution_valid_ != false) return;
    ++rejected_reference_value_edits_;
    references_ = previous_references;
    orientation_references_ = previous_orientation;
    orientation_reference_driven_ = previous_driven;
    rotation_constraint_state_ = previous_rotation_state;
    {
        const QSignalBlocker x(translation_[0]), y(translation_[1]), z(translation_[2]);
        initialize_numeric_values(previous_numeric);
    }
    // Reuse the existing editor: rebuilding the table would discard its focus.
    if (auto* field = reference_offset_fields_[index]) {
        const QSignalBlocker block(field);
        field->setValue(zima::document::placement_reference_display_value(references_[index]));
    }
    notify_changed();
    reference_status_->setText(tr("Zadanou hodnotu nelze vyřešit. Byla obnovena předchozí platná hodnota."));
}

bool ContainerPlacementSection::set_reference_offset(
    std::size_t populated_index, double value) {
    std::size_t current{};
    for (std::size_t row = 0; row < references_.size() &&
            row < reference_offset_fields_.size(); ++row) {
        if (references_[row].owner_id.empty() &&
            references_[row].semantic_key.empty()) continue;
        if (current++ != populated_index) continue;
        auto* field = reference_offset_fields_[row];
        if (field == nullptr || !field->isEnabled() || field->isReadOnly()) return false;
        const auto rejected = rejected_reference_value_edits_;
        field->setValue(value);
        return rejected_reference_value_edits_ == rejected;
    }
    return false;
}

void ContainerPlacementSection::refresh_orientation_table() {
    if (orientation_table_ == nullptr) return;
    orientation_inspection_buttons_.fill(nullptr);
    // The table is always enabled and clickable -- matching Python's
    // `_container_orientation_references`/`_activate_container_orientation_row()`,
    // which never disables the FRONT/TOP table just because row 0 of
    // Umístění kontejneru already supplies a default orientation. An empty
    // row shows a "derived from reference 1" placeholder label when
    // the frame is inherited, but clicking it still arms picking
    // exactly like any other empty row, letting the user override the
    // automatic default with their own reference.
    orientation_table_->setEnabled(true);
    const auto palette = parent_widget_->palette();
    const QString derived_label = orientation_inherited_label_.isEmpty()
        ? tr("první roviny umístění") : orientation_inherited_label_;
    orientation_table_->setToolTip(orientation_inherited_
        ? tr("Lokální roviny FRONT a TOP jsou ve výchozím stavu vypočtené "
             "z umístění kontejneru (%1). Každé z nich můžete kdykoliv "
             "přiřadit vlastní orientační referenci.")
              .arg(derived_label)
        : QString());
    for (std::size_t index = 0; index < 2; ++index) {
        const bool populated = index < orientation_references_.size() &&
            !orientation_references_[index].owner_id.empty();
        const auto resolved = populated && reference_label_resolver_
            ? reference_label_resolver_(orientation_references_[index]) : std::optional<QString>{};
        const bool missing = populated && reference_label_resolver_ && !resolved;
        if (missing) highlighted_orientation_rows_.erase(index);
        auto* indicator = zima::ui::build_reference_row_indicator(
            populated
                ? std::function<void()>([this, index] {
                      remove_reference(index + 3);
                  })
                : std::function<void()>({}));
        orientation_indicators_[index] = indicator;
        orientation_table_->setCellWidget(static_cast<int>(index), 0,
            zima::ui::centered_cell_widget(indicator));

        auto* reference = new zima::ui::ReferenceCellItem(
            orientation_inherited_
                ? tr("Vypočteno z umístění (%1)").arg(derived_label)
                : tr("Vybrat orientační referenci"));
        if (populated) {
            reference->set_reference(
                QString::fromStdString(orientation_references_[index].owner_id));
            reference->setText(index < orientation_labels_.size() &&
                    !orientation_labels_[index].isEmpty()
                ? orientation_labels_[index] : tr("Orientační reference"));
            reference->set_checked(true);
            reference->setForeground(QBrush());
        } else {
            reference->set_placeholder_style(palette.color(QPalette::Mid));
        }
        if (populated && reference_label_resolver_)
            reference->setText(resolved ? *resolved : QString{});
        reference->set_missing(missing);
        orientation_items_[index] = reference;
        orientation_table_->setItem(static_cast<int>(index), 1, reference);
        zima::ui::set_reference_row_populated(indicator, populated);

        auto* role = new QComboBox(orientation_table_);
        if (index == 0) {
            role->addItem(QStringLiteral("FRONT"), QStringLiteral("front"));
            role->addItem(QStringLiteral("BACK"), QStringLiteral("back"));
        } else {
            role->addItem(QStringLiteral("TOP"), QStringLiteral("top"));
            role->addItem(QStringLiteral("BOTTOM"), QStringLiteral("bottom"));
            role->addItem(QStringLiteral("LEFT"), QStringLiteral("left"));
            role->addItem(QStringLiteral("RIGHT"), QStringLiteral("right"));
        }
        const auto stored_role = populated
            ? QString::fromStdString(orientation_references_[index].orientation_role)
            : (index == 0 ? QStringLiteral("front") : QStringLiteral("top"));
        role->setCurrentIndex(std::max(0, role->findData(stored_role)));
        role->setEnabled(populated);
        connect(role, &QComboBox::currentIndexChanged, this, [this, index, role] {
            if (index < orientation_references_.size() &&
                !orientation_references_[index].owner_id.empty()) {
                orientation_references_[index].orientation_role =
                    role->currentData().toString().toStdString();
                notify_changed();
            }
        });
        orientation_table_->setCellWidget(static_cast<int>(index), 2, role);

        auto* flip_button = zima::ui::build_reference_row_flip_button(
            populated, populated && index < orientation_references_.size() &&
                orientation_references_[index].flip,
            [this, index](bool value) {
                if (index < orientation_references_.size()) {
                    orientation_references_[index].flip = value;
                    notify_changed();
                }
            });
        orientation_table_->setCellWidget(static_cast<int>(index), 3,
            zima::ui::centered_cell_widget(flip_button));
        auto* inspection = zima::ui::build_reference_inspection_button(
            populated && !missing, highlighted_orientation_rows_.contains(index),
            [this, index](bool) { toggle_orientation_highlight(index); });
        orientation_inspection_buttons_[index] = inspection;
        orientation_table_->setCellWidget(static_cast<int>(index), 4,
            zima::ui::centered_cell_widget(inspection));
    }
    set_remaining_translation_dof(remaining_translation_dof_);
    apply_reference_visual_states();
}

}  // namespace zima::ui
