#pragma once
#include <zima/ui/decimal_spin_box.hpp>
#include "placement_reference_dialog.hpp"
#include "fem_condition_labels.hpp"
#include "fem_load_picker.hpp"
#include "fem_source_table.hpp"
#include <zima/document/fem_condition.hpp>
#include <zima/ui/container_placement_section.hpp>
#include <zima/ui/numeric_placement_toggle.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <zima/sketcher/sketch.hpp>
#include "sketch_button_style.hpp"
#include "profile_plane_controls.hpp"
#include <zima/document/sketch_placement.hpp>
#include <zima/ui/numeric_value_lock.hpp>
#include <QStandardItemModel>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QEvent>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QToolButton>
#include <algorithm>
#include <charconv>

namespace zima::app {
class FemConditionDialog final : public ui::PropertiesSubWindow, public PlacementReferenceDialog {
public:
    std::function<void()> changed;
    std::function<QString(const document::FemRegionReference&)> reference_label;
    std::function<void(std::size_t)> request_geometry;
    std::function<void()> stop_geometry;
    std::function<void(sketcher::Sketch)> edit_sketch;
    std::function<const kernel::ViewerReferenceGeometry&()> work_plane_geometry;
    FemConditionDialog(document::FemCondition value,std::function<void(document::FemCondition)> commit,QWidget* parent,bool fixed_kind=false,
            document::FemReferenceScope scope=document::FemReferenceScope::Part)
        : PropertiesSubWindow(tr("FEM condition properties"),parent),initial_(std::move(value)),commit_(std::move(commit)),scope_(scope) {
        setObjectName("femConditionDialog");setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        auto* form=new QFormLayout;
        form_=form;
        name_=new QLineEdit(QString::fromStdString(initial_.name),this);name_->setObjectName("femConditionName");
        kind_=new QComboBox(this);kind_->setObjectName("femConditionKind");
        const bool independent_kind=fixed_kind||initial_.kind==document::FemConditionKind::MeasurementPoint||initial_.kind==document::FemConditionKind::HeatSource;
        if(independent_kind)
            kind_->addItem(fem_condition_name(initial_.kind),int(initial_.kind));
        else for(auto k:{document::FemConditionKind::Constraint,document::FemConditionKind::Force,document::FemConditionKind::Moment,document::FemConditionKind::Pressure})
            kind_->addItem(fem_condition_name(k),static_cast<int>(k));
        kind_->setCurrentIndex(kind_->findData(static_cast<int>(initial_.kind)));
        form->addRow(tr("Condition type"),kind_);form->setRowVisible(kind_,!independent_kind);form->addRow(tr("Název"),name_);content_layout()->addLayout(form);
        placement_=new ui::ContainerPlacementSection(this,content_layout(),true,true);
        placement_->reference_table()->setObjectName("femPlacementReferences");
        placement_->orientation_table()->setObjectName("femOrientationReferences");
        placement_->initialize_numeric_values(initial_.placement);
        placement_->initialize_from_references(initial_.placement.references,[](const auto& key){return QString::fromStdString(key);});
        placement_->install_dof_label(content_layout());
        placement_->set_changed_callback([this]{notify();});
        auto* parameters=new QFormLayout;
        parameters_=parameters;
        region_=new QComboBox(this);region_->setObjectName("femConditionRegion");
        region_->addItem(tr("Bod"),int(document::FemRegionKind::Point));
        region_->addItem(tr("Křivka"),int(document::FemRegionKind::Curve));
        region_->addItem(tr("Plocha"),int(document::FemRegionKind::Surface));
        region_->addItem(tr("Body surface"),body_surface_choice);
        region_->addItem(tr("Cylindrical region"),cylindrical_choice);
        region_->setCurrentIndex(region_->findData(initial_.cylindrical_region?cylindrical_choice:initial_.region==document::FemRegionKind::Surface&&
            !initial_.projected_sketch?body_surface_choice:int(initial_.region)));
        parameters->addRow(tr("Region of action"),region_);parameters->setRowVisible(region_,initial_.kind!=document::FemConditionKind::MeasurementPoint);
        project_=new QCheckBox(tr("Project Sketch onto body"),this);
        project_->setObjectName("femProjectSketch");
        project_->setChecked(initial_.projected_sketch&&initial_.projected_sketch->project_to_body);
        plane_controls_=new ProfilePlaneControls(this,"fem",[this] {
            if(reference_request_)reference_request_(0);
        });
        plane_=plane_controls_->plane;
        if(initial_.projected_sketch) {
            const auto sketch=sketcher::Sketch::from_serialized(initial_.projected_sketch->serialized);
            update_automatic_work_plane(plane_,int(sketch.plane));
            plane_->setCurrentIndex(plane_->findData(sketch.plane_auto?QVariant("auto"):QVariant(int(sketch.plane))));
        }
        sketch_offset_=plane_controls_->offset;
        sketch_offset_->setObjectName("femSketchOffset");
        sketch_offset_->setRange(-1e9,1e9);
        if(initial_.projected_sketch)sketch_offset_->setValue(
            sketcher::Sketch::from_serialized(initial_.projected_sketch->serialized).plane_offset);
        offset_locked_=initial_.placement.value_locks.contains("profile_offset");
        setProperty("zimaValueLockOwner",QString::fromStdString(initial_.id));
        ui::bind_numeric_value_lock(sketch_offset_,"profile_offset",offset_locked_,[this](bool locked){offset_locked_=locked;notify();});
        parameters->addRow(plane_controls_);
        sketch_button_=plane_controls_->sketch;
        sketch_button_->setObjectName("femEditSketch");
        parameters->addRow(project_);
        cylinder_offset_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
        cylinder_length_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
        cylinder_offset_->setObjectName("femCylinderOffset");cylinder_length_->setObjectName("femCylinderLength");
        cylinder_offset_->setRange(-1e9,1e9);cylinder_length_->setRange(1e-6,1e9);
        cylinder_offset_->setValue(initial_.cylindrical_region?initial_.cylindrical_region->offset_mm:0);
        cylinder_length_->setValue(initial_.cylindrical_region?initial_.cylindrical_region->length_mm:20);
        cylinder_reverse_=new QCheckBox(tr("Reverse direction"),this);cylinder_reverse_->setObjectName("femCylinderReverse");
        cylinder_reverse_->setChecked(initial_.cylindrical_region&&initial_.cylindrical_region->reversed);
        parameters->addRow(tr("Offset"),cylinder_offset_);parameters->addRow(tr("Length"),cylinder_length_);parameters->addRow(cylinder_reverse_);
        moment_frame_=new QComboBox(this);moment_frame_->setObjectName("femMomentFrame");
        moment_frame_->addItem(tr("Global X/Y/Z"),int(document::FemMomentFrame::Global));
        moment_frame_->addItem(tr("Container X/Y/Z"),int(document::FemMomentFrame::Container));
        moment_frame_->addItem(tr("Cylinder axis"),int(document::FemMomentFrame::Cylinder));
        moment_frame_->setCurrentIndex(moment_frame_->findData(int(initial_.moment_frame)));
        parameters->addRow(tr("Moment frame"),moment_frame_);
        const std::array components{initial_.moment_components_Nm.x,initial_.moment_components_Nm.y,initial_.moment_components_Nm.z};
        for(unsigned i=0;i<3;++i) {
            auto* field=moment_components_[i]=new ui::DecimalDoubleSpinBox(this);
            field->setObjectName(QString("femMoment%1").arg(QChar('X'+i)));field->setDecimals(6);
            field->setRange(-1e12,1e12);field->setSuffix(" N·m");field->setValue(components[i]);
            initial_moment_components_[i]=field->value();parameters->addRow(QString("M%1").arg(QChar('x'+i)),field);
            connect(field,&QDoubleSpinBox::valueChanged,this,[this]{notify();});
        }
        moment_=new ui::DecimalDoubleSpinBox(this);moment_->setObjectName("femMomentValue");moment_->setDecimals(6);moment_->setRange(0,1e12);moment_->setSuffix(" N·m");moment_->setValue(initial_.moment_Nm);
        initial_moment_display_=moment_->value();parameters->addRow(tr("Moment"),moment_);
        moment_reverse_=new QCheckBox(tr("Reverse moment"),this);moment_reverse_->setObjectName("femMomentReverse");moment_reverse_->setChecked(initial_.moment_reversed);
        parameters->addRow(moment_reverse_);
        support_=new QComboBox(this);support_->setObjectName("femSupportMode");
        support_->addItem(tr("Translations X/Y/Z"));support_->addItem(tr("Radial support"));support_->setCurrentIndex(initial_.radial_support?1:0);
        axial_=new QCheckBox(tr("Restrain axial translation"),this);axial_->setObjectName("femAxialRestraint");axial_->setChecked(initial_.axially_restrained);
        parameters->addRow(tr("Restraint mode"),support_);parameters->addRow(axial_);
        force_=new ui::DecimalDoubleSpinBox(this);force_->setObjectName("femForceValue");force_->setDecimals(6);force_->setRange(-1e12,1e12);force_->setSuffix(" N");force_->setValue(initial_.force_N);
        pressure_=new ui::DecimalDoubleSpinBox(this);pressure_->setObjectName("femPressureValue");pressure_->setDecimals(6);pressure_->setRange(0,1e12);pressure_->setSuffix(" MPa");pressure_->setValue(initial_.pressure_MPa);
        heat_=new ui::DecimalDoubleSpinBox(this);heat_->setObjectName("femHeatPower");heat_->setDecimals(6);heat_->setRange(-1e12,1e12);heat_->setSuffix(" W");heat_->setValue(initial_.heat_W);
        heat_->setToolTip(tr("Total power over the selected area. Positive adds heat; negative removes heat."));
        heat_label_=new QLabel(tr("Thermal power"),this);parameters->addRow(heat_label_,heat_);
        initial_heat_display_=heat_->value();
        initial_force_display_=force_->value();initial_pressure_display_=pressure_->value();
        force_label_=new QLabel(tr("Force"),this);pressure_label_=new QLabel(tr("Pressure"),this);
        parameters->addRow(force_label_,force_);parameters->addRow(pressure_label_,pressure_);
        restraints_=new QWidget(this);auto* row=new QHBoxLayout(restraints_);row->setContentsMargins(0,0,0,0);
        for(int i=0;i<3;++i){fixed_[i]=new QCheckBox(QString("U%1").arg(QChar('X'+i)),restraints_);fixed_[i]->setObjectName(QString("femRestraint%1").arg(i));fixed_[i]->setChecked(initial_.restrained[i]);row->addWidget(fixed_[i]);}
        restraint_label_=new QLabel(tr("Restrained translations"),this);parameters->addRow(restraint_label_,restraints_);
        reverse_=new QCheckBox(tr("Reverse pressure normal"),this);reverse_->setObjectName("femPressureReverse");reverse_->setChecked(initial_.pressure_reversed);parameters->addRow(reverse_);
        if(auto load=FemLoadSnapshot::current(parent)) {
            history_=new FemLoadPicker(std::move(load),this);
            parameters->addRow(history_);
            history_->use=[this](double value){
                const auto kind=current_kind();
                if(!history_->matches(kind))return;
                if(kind==document::FemConditionKind::Pressure) {
                    const QSignalBlocker a(pressure_),b(reverse_);
                    pressure_->setValue(std::abs(value));reverse_->setChecked(value<0.);
                }else {
                    auto* field=kind==document::FemConditionKind::Force?force_:heat_;
                    const QSignalBlocker block(field);
                    field->setValue(value);
                }
                notify();
            };
        }
        content_layout()->addLayout(parameters);
        table_=new ReferenceTable(this);table_->setObjectName("femConditionGeometry");table_->setColumnCount(4);
        table_->setHorizontalHeaderLabels({tr("Č."),{},tr("Geometry"),{}});table_->verticalHeader()->hide();
        table_->verticalHeader()->setDefaultSectionSize(32);table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        for(int col:{0,1,3}){table_->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);table_->setColumnWidth(col,32);}
        table_->setSelectionMode(QAbstractItemView::NoSelection);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);ui::install_reference_cell_delegate(table_);
        content_layout()->addWidget(table_,1);
        hint_=new QLabel(tr("Use a point, curve or bounded surface from Projection. An empty point region uses the container origin."),this);hint_->setWordWrap(true);content_layout()->addWidget(hint_);
        status_=new QLabel(this);status_->setObjectName("femConditionStatus");status_->setWordWrap(true);content_layout()->addWidget(status_);
        connect(table_,&QTableWidget::cellClicked,this,[this](int row,int column){if(column==2)arm(row);});
        connect(kind_,&QComboBox::currentIndexChanged,this,[this]{
            if((current_kind()==document::FemConditionKind::Pressure||current_kind()==document::FemConditionKind::HeatSource||current_kind()==document::FemConditionKind::Moment)&&current_region()!=document::FemRegionKind::Surface)
                region_->setCurrentIndex(region_->findData(body_surface_choice));
            refresh_kind();notify();
        });
        connect(region_,&QComboBox::currentIndexChanged,this,[this]{
            if(initial_.cylindrical_region)cylinder_cache_=pending_value().cylindrical_region;
            reset_targets();
            if(region_->currentData().toInt()==cylindrical_choice)initial_.cylindrical_region=cylinder_cache_.value_or(document::FemCylindricalRegion{});
            else initial_.cylindrical_region.reset();
            {const QSignalBlocker blocker(support_);support_->setCurrentIndex(0);}
            if(uses_sketch())ensure_sketch();
            else {
                if(initial_.projected_sketch)sketch_cache_=initial_.projected_sketch;
                initial_.projected_sketch.reset();
            }
            refresh_kind();notify();
        });
        connect(project_,&QCheckBox::toggled,this,[this](bool enabled){
            reset_targets();
            if(uses_sketch()) {
                ensure_sketch();
                initial_.projected_sketch->project_to_body=enabled;
            }
            refresh_kind();notify();
        });
        connect(sketch_offset_,&QDoubleSpinBox::valueChanged,this,[this]{
            if(initial_.projected_sketch)
                set_owned_sketch(sketcher::Sketch::from_serialized(initial_.projected_sketch->serialized));
        });
        connect(plane_,&QComboBox::currentIndexChanged,this,[this]{
            if(initial_.projected_sketch)set_owned_sketch(sketcher::Sketch::from_serialized(initial_.projected_sketch->serialized));
        });
        connect(sketch_button_,&QPushButton::clicked,this,[this]{
            ensure_sketch();
            if(edit_sketch&&initial_.projected_sketch)
                edit_sketch(sketcher::Sketch::from_serialized(initial_.projected_sketch->serialized));
        });
        for(auto* field:{force_,pressure_,heat_,moment_})connect(field,&QDoubleSpinBox::valueChanged,this,[this]{notify();});
        for(auto* field:{cylinder_offset_,cylinder_length_})connect(field,&QDoubleSpinBox::valueChanged,this,[this]{notify();});
        for(auto* field:{cylinder_reverse_,moment_reverse_,axial_})connect(field,&QCheckBox::toggled,this,[this]{notify();});
        connect(moment_frame_,&QComboBox::currentIndexChanged,this,[this]{refresh_kind();notify();});
        connect(support_,&QComboBox::currentIndexChanged,this,[this]{refresh_kind();notify();});
        for(auto* field:fixed_)connect(field,&QCheckBox::toggled,this,[this]{notify();});
        connect(reverse_,&QCheckBox::toggled,this,[this]{notify();});
        connect(name_,&QLineEdit::textChanged,this,[this]{notify();});
        refresh_kind();refresh_references();set_initial_size({610,780});
    }
    document::FemCondition pending_value()const {
        auto v=initial_;v.name=name_->text().trimmed().toStdString();v.kind=current_kind();v.region=current_region();
        v.placement=placement_->numeric_placement();v.placement.references=placement_->combined_references(3);
        if(offset_locked_)v.placement.value_locks.insert("profile_offset");else v.placement.value_locks.erase("profile_offset");
        // Preserve exact loaded values until the field was actually changed.
        if(force_->value()!=initial_force_display_)v.force_N=force_->value();
        if(pressure_->value()!=initial_pressure_display_)v.pressure_MPa=pressure_->value();
        if(heat_->value()!=initial_heat_display_)v.heat_W=heat_->value();
        if(moment_->value()!=initial_moment_display_)v.moment_Nm=moment_->value();
        v.moment_reversed=moment_reverse_->isChecked();v.moment_frame=static_cast<document::FemMomentFrame>(moment_frame_->currentData().toInt());
        std::array<double*,3> components{&v.moment_components_Nm.x,&v.moment_components_Nm.y,&v.moment_components_Nm.z};
        for(unsigned i=0;i<3;++i)if(moment_components_[i]->value()!=initial_moment_components_[i])*components[i]=moment_components_[i]->value();
        v.radial_support=v.kind==document::FemConditionKind::Constraint&&support_->currentIndex()==1;
        v.axially_restrained=axial_->isChecked();
        if(v.cylindrical_region) {
            v.cylindrical_region->offset_mm=cylinder_offset_->value();
            v.cylindrical_region->length_mm=cylinder_length_->value();
            v.cylindrical_region->reversed=cylinder_reverse_->isChecked();
        }
        for(int i=0;i<3;++i)v.restrained[i]=fixed_[i]->isChecked();v.pressure_reversed=reverse_->isChecked();return v;
    }
    void set_status(const QString& text){status_->setText(text);}
    FemSourceTable* set_assembly_targets(std::vector<assembly::FemSourceSelection> values) {
        targets_=new FemSourceTable(std::move(values),this,false);targets_->setObjectName("femConditionTargets");
        content_layout()->insertWidget(1,targets_);return targets_;
    }
    FemSourceTable* assembly_targets()const{return targets_;}
    void set_cylindrical_support_available(bool available) {
        cylinder_available_=available;
        if(auto* model=qobject_cast<QStandardItemModel*>(support_->model()))model->item(1)->setEnabled(available);
        refresh_kind();
    }
    bool accepts_target_faces()const{return region_->currentData().toInt()==body_surface_choice||region_->currentData().toInt()==cylindrical_choice||
        (uses_sketch()&&project_->isChecked());}
    void arm(std::size_t row){if(!accepts_target_faces())return;active_=row;refresh_references();if(request_geometry)request_geometry(row);}
    void end_input(){active_.reset();refresh_references();}
    bool active_input()const{return active_.has_value();}
    void set_owned_sketch(sketcher::Sketch sketch) {
        if(!initial_.projected_sketch)initial_.projected_sketch.emplace();
        initial_.projected_sketch->project_to_body=project_->isChecked();
        sketch.plane_offset=sketch_offset_->value();
        sketch.plane=static_cast<sketcher::SketchPlane>(selected_work_plane(plane_).toInt());
        sketch.plane_auto=automatic_work_plane(plane_);
        sketch.refresh_default_frame();
        initial_.projected_sketch->serialized=sketch.serialized();
        notify();
    }
    void set_geometry(std::size_t row,document::FemRegionReference value,std::optional<kernel::Vec3> seed={}) {
        if(!accepts_target_faces()||row>initial_.references.size())return;
        const auto existing=std::ranges::find(initial_.references,value);
        if(existing!=initial_.references.end()&&std::size_t(existing-initial_.references.begin())!=row)return;
        if(initial_.projected_sketch&&current_region()==document::FemRegionKind::Surface) {
            if(!seed)return;
            auto& seeds=initial_.projected_sketch->surface_seeds;
            if(row==seeds.size())seeds.push_back(*seed);else seeds[row]=*seed;
            auto& keys=initial_.projected_sketch->surface_region_keys;
            if(!keys.empty()) {
                keys.resize(seeds.size());
                keys[row].clear();
            }
        }
        if(row==initial_.references.size())initial_.references.push_back(std::move(value));else initial_.references[row]=std::move(value);
        active_.reset();inspected_.clear();refresh_references();notify();
    }
    const auto& inspected_geometry()const{return inspected_;}
    void refresh_references(){
        table_->setRowCount(int(initial_.references.size()+1));
        for(int row=0;row<table_->rowCount();++row) {
            const bool filled=row<int(initial_.references.size());table_->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
            auto* indicator=ui::build_reference_row_indicator([this,row]{
                if(row<int(initial_.references.size())){
                    initial_.references.erase(initial_.references.begin()+row);
                    if(initial_.projected_sketch&&row<int(initial_.projected_sketch->surface_seeds.size()))
                        initial_.projected_sketch->surface_seeds.erase(initial_.projected_sketch->surface_seeds.begin()+row);
                    if(initial_.projected_sketch&&row<int(initial_.projected_sketch->surface_region_keys.size()))
                        initial_.projected_sketch->surface_region_keys.erase(initial_.projected_sketch->surface_region_keys.begin()+row);
                    inspected_.clear();active_.reset();refresh_references();notify();arm(std::min<std::size_t>(row,initial_.references.size()));
                }
                else arm(row);
            });indicator->findChild<QPushButton*>()->setToolTip(tr("Odstranit cílovou referenci a její řádek"));
            ui::set_reference_row_populated(indicator,filled);table_->setCellWidget(row,1,indicator);
            auto* field=new ui::ReferenceCellItem;
            if(filled){const auto& ref=initial_.references[row];field->set_reference(QString::fromStdString(ref.owner_id+":"+ref.semantic_key));field->setText(reference_label?reference_label(ref):QString::fromStdString(ref.semantic_key));}
            else field->setText(tr("Vyberte…"));
            field->set_active_input(active_&&*active_==std::size_t(row));field->set_inspected(inspected_.contains(row));table_->setItem(row,2,field);
            auto* eye=ui::build_reference_inspection_button(filled,inspected_.contains(row),[this,row](bool on){if(on)inspected_.insert(row);else inspected_.erase(row);refresh_references();notify();});
            table_->setCellWidget(row,3,ui::centered_cell_widget(eye));
        }
        table_->setMinimumHeight(table_->horizontalHeader()->sizeHint().height()+2*table_->frameWidth()+32*std::min(5,table_->rowCount()));
    }
    // The same placement section and View picker used by ordinary containers.
    document::Placement placement_seed()const override{return placement_->numeric_placement();}
    bool owns_reference_owner(const std::string& id)const override{return id==initial_.id||id==initial_.id+":origin";}
    auto references_without(std::size_t i)const->std::vector<document::ConstructionReference> override{return placement_->references_without(i);}
    document::ConstructionReference prepare_reference_candidate(std::size_t i,document::ConstructionReference r)const override{
        r=placement_->prepare_reference(i,std::move(r));
        if(!entering_whole_origin()&&automatic_work_plane(plane_))
            document::prepare_profile_plane_reference(i,r,placement_->combined_references(3));
        return r;
    }
    bool set_reference(std::size_t i,document::ConstructionReference r,const QString& label)override{
        if(owns_reference_owner(r.owner_id))return false;
        // The shared picker already prepared this reference and supplied the
        // measured offset required by a locked empty row. Preparing it again
        // consumes that measurement before the actual assignment.
        QString error;bool ok=placement_->set_reference(i,std::move(r),label,&error);
        set_status(error);return ok;
    }
    void set_reference_request_callback(std::function<void(std::size_t)> f){reference_request_=f;placement_->set_reference_request_callback(std::move(f));}
    void set_reference_highlights_changed_callback(std::function<void()> f){placement_->set_highlights_changed_callback(std::move(f));}
    auto highlighted_reference_entries()const{return placement_->highlighted_reference_entries();}
    std::size_t first_empty_position_index()const override{return placement_->first_empty_position_index();}
    void set_active_reference_index(std::optional<std::size_t> i)override{placement_->set_active_reference_index(i);}
    void set_reference_inspected(std::size_t i,bool v)override{placement_->set_reference_inspected(i,v);}
    void clear_reference_highlights()override{placement_->clear_reference_highlights();}
    void set_origin_selection_mode_callback(std::function<void(bool)> f)override{placement_->set_origin_selection_mode_callback(std::move(f));}
    void set_origin_selection_mode_active(bool v)override{placement_->set_origin_selection_mode_active(v);}
    void set_translation_constraint_state(const document::PointConstraintState& s,const kernel::Vec3& p)override{placement_->set_translation_constraint_state(s,p);}
    void set_remaining_rotation_dof(int n)override{placement_->set_remaining_rotation_dof(n);}
    void set_rotation_constraint_state(const document::OrientationConstraintState& s)override{placement_->set_rotation_constraint_state(s);}
    void set_orientation_base_rotation(const kernel::Vec3& v,bool c)override{placement_->set_orientation_base_rotation(v,c);}
    void set_resolved_rotation(const kernel::Vec3& v,bool valid=true)override{placement_->set_resolved_rotation(v,valid);}
    bool set_inline_parameter_value(std::string_view key,double value)override {
        const auto set=[value](QDoubleSpinBox* w){if(!w||!w->isEnabled()||w->isReadOnly()||!ui::is_visible_or_collapsed_numeric_editor(w))return false;w->setValue(value);return true;};
        const std::array<std::string_view,3> xyz{"placement:x","placement:y","placement:z"},rot{"placement:rotation_x","placement:rotation_y","placement:rotation_z"};
        for(int i=0;i<3;++i){if(key==xyz[i])return set(placement_->translation_fields()[i]);if(key==rot[i]){if(placement_->rotation_fields()[i]->isEnabled()&&placement_->rotation_fields()[i]->isReadOnly())return false;return set(placement_->rotation_fields()[i])||set(placement_->rotation_offset_fields()[i]);}}
        constexpr std::string_view prefix="placement:reference_offset:";
        if(key.starts_with(prefix)){key.remove_prefix(prefix.size());std::size_t i{};const auto [end,error]=std::from_chars(key.data(),key.data()+key.size(),i);return error==std::errc{}&&end==key.data()+key.size()&&placement_->set_reference_offset(i,value);}
        return false;
    }
protected:
    void changeEvent(QEvent* event)override {
        PropertiesSubWindow::changeEvent(event);
        if(event->type()!=QEvent::LanguageChange||!table_)return;
        set_internal_title(tr("FEM condition properties"));
        if(history_)history_->retranslate();
        const auto label=[](QFormLayout* form,QWidget* field,const QString& text){if(auto* l=qobject_cast<QLabel*>(form->labelForField(field)))l->setText(text);};
        label(form_,kind_,tr("Condition type"));label(form_,name_,tr("Název"));label(parameters_,region_,tr("Region of action"));
        for(int i=0;i<kind_->count();++i)kind_->setItemText(i,fem_condition_name(static_cast<document::FemConditionKind>(kind_->itemData(i).toInt())));
        region_->setItemText(0,tr("Bod"));region_->setItemText(1,tr("Křivka"));region_->setItemText(2,tr("Plocha"));
        region_->setItemText(3,tr("Body surface"));
        region_->setItemText(4,tr("Cylindrical region"));
        label(parameters_,cylinder_offset_,tr("Offset"));label(parameters_,cylinder_length_,tr("Length"));
        label(parameters_,moment_,tr("Moment"));label(parameters_,support_,tr("Restraint mode"));
        support_->setItemText(0,tr("Translations X/Y/Z"));support_->setItemText(1,tr("Radial support"));
        axial_->setText(tr("Restrain axial translation"));cylinder_reverse_->setText(tr("Reverse direction"));
        moment_reverse_->setText(tr("Reverse moment"));label(parameters_,moment_frame_,tr("Moment frame"));
        moment_frame_->setItemText(0,tr("Global X/Y/Z"));moment_frame_->setItemText(1,tr("Container X/Y/Z"));moment_frame_->setItemText(2,tr("Cylinder axis"));
        heat_label_->setText(tr("Thermal power"));heat_->setToolTip(tr("Total power over the selected area. Positive adds heat; negative removes heat."));
        force_label_->setText(tr("Force"));pressure_label_->setText(tr("Pressure"));restraint_label_->setText(tr("Restrained translations"));reverse_->setText(tr("Reverse pressure normal"));
        project_->setText(tr("Project Sketch onto body"));plane_controls_->retranslate();
        refresh_kind();refresh_references();
    }
    bool submit()override{auto v=pending_value();document::validate_fem_condition(v,scope_);commit_(std::move(v));return true;}
private:
    static constexpr int body_surface_choice=3;
    static constexpr int cylindrical_choice=4;
    class ReferenceTable final:public QTableWidget {
    public:
        explicit ReferenceTable(QWidget* parent):QTableWidget(parent){}
        QSize sizeHint()const override {auto size=QTableWidget::sizeHint();size.setHeight(minimumHeight());return size;}
    };
    document::FemCondition initial_;std::function<void(document::FemCondition)> commit_;
    document::FemReferenceScope scope_{document::FemReferenceScope::Part};FemSourceTable* targets_{};
    FemLoadPicker* history_{};
    QLineEdit* name_{};QComboBox *kind_{},*region_{};QDoubleSpinBox *force_{},*pressure_{},*heat_{};
    QCheckBox* project_{};ui::UnitDoubleSpinBox* sketch_offset_{};QPushButton* sketch_button_{};
    QCheckBox* fixed_[3]{};QCheckBox* reverse_{};QWidget* restraints_{};QLabel *heat_label_{},*force_label_{},*pressure_label_{},*restraint_label_{},*hint_{},*status_{};
    QTableWidget* table_{};ui::ContainerPlacementSection* placement_{};std::optional<std::size_t> active_;std::set<std::size_t> inspected_;
    QFormLayout *form_{},*parameters_{};
    double initial_heat_display_{},initial_force_display_{},initial_pressure_display_{};
    std::optional<document::FemProjectedSketch> sketch_cache_;
    ProfilePlaneControls* plane_controls_{};QComboBox* plane_{};
    std::function<void(std::size_t)> reference_request_;
    bool offset_locked_{};
    ui::UnitDoubleSpinBox *cylinder_offset_{},*cylinder_length_{};
    QDoubleSpinBox* moment_{};QComboBox *support_{},*moment_frame_{};
    std::array<QDoubleSpinBox*,3> moment_components_{};
    std::array<double,3> initial_moment_components_{};
    QCheckBox *cylinder_reverse_{},*moment_reverse_{},*axial_{};
    double initial_moment_display_{};bool cylinder_available_{};
    std::optional<document::FemCylindricalRegion> cylinder_cache_;
    document::FemConditionKind current_kind()const{return static_cast<document::FemConditionKind>(kind_->currentData().toInt());}
    document::FemRegionKind current_region()const{return region_->currentData().toInt()>=body_surface_choice?
        document::FemRegionKind::Surface:static_cast<document::FemRegionKind>(region_->currentData().toInt());}
    bool uses_sketch()const{return region_->currentData().toInt()==int(document::FemRegionKind::Curve)||
        region_->currentData().toInt()==int(document::FemRegionKind::Surface);}
    void ensure_sketch() {
        if(initial_.projected_sketch)return;
        if(!initial_.references.empty())reset_targets();
        if(sketch_cache_)initial_.projected_sketch=sketch_cache_;
        else {
            auto sketch=sketcher::Sketch::create_default();
            sketch.owner_container_id=initial_.id;
            sketch.plane=static_cast<sketcher::SketchPlane>(selected_work_plane(plane_).toInt());
            sketch.plane_auto=automatic_work_plane(plane_);
            sketch.plane_offset=sketch_offset_->value();
            initial_.projected_sketch=document::FemProjectedSketch{sketch.serialized(),{}};
        }
        initial_.projected_sketch->project_to_body=project_->isChecked();
        initial_.projected_sketch->surface_seeds.clear();
        initial_.projected_sketch->surface_region_keys.clear();
    }
    void notify(){
        if(plane_) {
            const auto refs=placement_->combined_references(3);
            const auto automatic=work_plane_geometry?document::automatic_sketch_work_plane(refs,work_plane_geometry()):document::automatic_sketch_work_plane(refs);
            update_automatic_work_plane(plane_,int(automatic.value_or(sketcher::SketchPlane::XY)));
            if(initial_.projected_sketch) {
                auto sketch=sketcher::Sketch::from_serialized(initial_.projected_sketch->serialized);
                sketch.plane=static_cast<sketcher::SketchPlane>(selected_work_plane(plane_).toInt());
                sketch.plane_auto=automatic_work_plane(plane_);
                sketch.refresh_default_frame();initial_.projected_sketch->serialized=sketch.serialized();
            }
        }
        if(changed)changed();
    }
    void reset_targets() {
        if(stop_geometry)stop_geometry();
        initial_.references.clear();
        if(initial_.projected_sketch) {
            initial_.projected_sketch->surface_seeds.clear();
            initial_.projected_sketch->surface_region_keys.clear();
        }
        active_.reset();inspected_.clear();refresh_references();
    }
    void refresh_kind(){
        const auto k=current_kind();
        if(history_)parameters_->setRowVisible(history_,history_->matches(k));
        heat_->setVisible(k==document::FemConditionKind::HeatSource);heat_label_->setVisible(heat_->isVisibleTo(this));
        force_->setVisible(k==document::FemConditionKind::Force);force_label_->setVisible(force_->isVisibleTo(this));
        pressure_->setVisible(k==document::FemConditionKind::Pressure);pressure_label_->setVisible(pressure_->isVisibleTo(this));
        restraints_->setVisible(k==document::FemConditionKind::Constraint&&support_->currentIndex()==0);restraint_label_->setVisible(restraints_->isVisibleTo(this));
        const bool cylindrical=region_->currentData().toInt()==cylindrical_choice;
        parameters_->setRowVisible(cylinder_offset_,cylindrical);parameters_->setRowVisible(cylinder_length_,cylindrical);parameters_->setRowVisible(cylinder_reverse_,cylindrical);
        const bool moment=k==document::FemConditionKind::Moment;
        const bool cylinder_axis=moment_frame_->currentData().toInt()==int(document::FemMomentFrame::Cylinder);
        parameters_->setRowVisible(moment_frame_,moment);
        parameters_->setRowVisible(moment_,moment&&cylinder_axis);
        for(auto* field:moment_components_)parameters_->setRowVisible(field,moment&&!cylinder_axis);
        parameters_->setRowVisible(moment_reverse_,k==document::FemConditionKind::Moment);
        if(auto* model=qobject_cast<QStandardItemModel*>(moment_frame_->model()))
            model->item(2)->setEnabled(cylinder_available_||cylinder_axis);
        parameters_->setRowVisible(support_,k==document::FemConditionKind::Constraint&&(cylinder_available_||support_->currentIndex()==1));
        parameters_->setRowVisible(axial_,k==document::FemConditionKind::Constraint&&support_->currentIndex()==1);
        reverse_->setVisible(k==document::FemConditionKind::Pressure);
        if(auto* model=qobject_cast<QStandardItemModel*>(region_->model()))
            for(int i=0;i<2;++i)model->item(i)->setEnabled(k!=document::FemConditionKind::Pressure&&k!=document::FemConditionKind::HeatSource&&k!=document::FemConditionKind::Moment);
        const bool sketch=uses_sketch();
        parameters_->setRowVisible(project_,sketch);
        const bool projecting=sketch&&project_->isChecked();
        parameters_->setRowVisible(plane_controls_,sketch);
        table_->setVisible(accepts_target_faces());
        hint_->setVisible(accepts_target_faces());
        table_->setHorizontalHeaderLabels({tr("Č."),{},projecting?tr("Cílové plochy"):tr("Geometry"),{}});
        hint_->setText(projecting?(current_region()==document::FemRegionKind::Surface?
            tr("Select each target face inside the region to retain."):
            tr("Select the target faces for the Sketch."))
            :tr("Select the body faces where the condition acts."));
    }
};
} // namespace zima::app
