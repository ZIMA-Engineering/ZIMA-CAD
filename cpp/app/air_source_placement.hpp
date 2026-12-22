#pragma once
#include "placement_reference_dialog.hpp"
#include <zima/ui/container_placement_section.hpp>
#include <zima/ui/numeric_placement_toggle.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/document/placement_json.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <QDoubleSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <charconv>
#include "profile_plane_controls.hpp"
#include <zima/ui/reference_cell.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <QHeaderView>

namespace zima::app {
// Study metadata owns a reference frame, like the work frame of a CAM setup.
// No geometry feature or sketch is inserted when editing an air source.
class AirSourcePlacement:public ui::PropertiesSubWindow,public PlacementReferenceDialog {
protected:
    using ui::PropertiesSubWindow::PropertiesSubWindow;
    ui::ContainerPlacementSection* placement_{};
    document::Placement frame_;
    bool frame_valid_=true;
    bool resolving_{};
    std::function<void()> changed_;
    ProfilePlaneControls* plane_{};
    std::function<void(std::size_t)> request_;
    QTableWidget* table_{};
    ui::ReferenceCellItem* field_{};
    QToolButton* eye_{};
    QComboBox* bodies_{};
    bool inspected_{};
    bool active_{};
    void install_body_field(QVBoxLayout* layout,QComboBox* choices) {
        bodies_=choices;
        choices->hide();
        table_=new QTableWidget(1,4,this);table_->setObjectName("flowBodySource");
        table_->horizontalHeader()->hide();table_->verticalHeader()->setDefaultSectionSize(32);
        table_->setFixedHeight(38);table_->setSelectionMode(QAbstractItemView::NoSelection);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setColumnWidth(0,32);table_->setColumnWidth(3,32);
        table_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Fixed);
        table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        table_->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Fixed);
        ui::install_reference_cell_delegate(table_);
        table_->setCellWidget(0,0,ui::build_reference_row_indicator([this]{arm_body();}));
        table_->setItem(0,1,new QTableWidgetItem(tr("Solid body")));
        field_=new ui::ReferenceCellItem;table_->setItem(0,2,field_);
        eye_=ui::build_reference_inspection_button(false,false,[this](bool on){inspected_=on;update_body_field();frame_changed();});
        table_->setCellWidget(0,3,ui::centered_cell_widget(eye_));layout->addWidget(table_);
        connect(table_,&QTableWidget::cellClicked,this,[this](int,int column){if(column==2)arm_body();});
        connect(choices,&QComboBox::currentIndexChanged,this,[this]{inspected_=false;update_body_field();});
        update_body_field();
    }
    void update_body_field() {
        const bool filled=bodies_->currentIndex()>=0;
        if(filled) {
            field_->set_reference(bodies_->currentData(Qt::UserRole+1).toString());
            field_->setText(bodies_->currentText());
        } else {
            field_->clear_reference();
            field_->setText(bodies_->placeholderText().isEmpty()?tr("Vyberte…"):bodies_->placeholderText());
        }
        field_->setToolTip(filled?tr("Click the field to choose a different Body."):QString{});
        table_->cellWidget(0,0)->setVisible(!filled||active_);
        field_->set_active_input(active_);
        field_->set_inspected(inspected_&&filled);
        const QSignalBlocker blocked(eye_);
        eye_->setEnabled(filled);eye_->setChecked(inspected_&&filled);
        table_->viewport()->update();
    }
    void install_source_frame(QVBoxLayout* page,const std::string& saved) {
        frame_.rotation_y=frame_.absolute_rotation_y=90.;
        if(!saved.empty())frame_=nlohmann::json::parse(saved).get<document::Placement>();
        placement_=new ui::ContainerPlacementSection(this,page,true,true);
        placement_->reference_table()->setObjectName("flowPlacementReferences");
        placement_->orientation_table()->setObjectName("flowOrientationReferences");
        placement_->initialize_numeric_values(frame_);
        placement_->initialize_from_references(frame_.references,[](const auto& k){return QString::fromStdString(k);});
        placement_->install_dof_label(page);
        plane_=new ProfilePlaneControls(this,"tunnel",[this]{if(request_)request_(0);});
        page->addWidget(plane_);
        connect(plane_->plane,&QComboBox::currentIndexChanged,this,[this]{frame_changed();});
        connect(plane_->offset,&QDoubleSpinBox::valueChanged,this,[this]{frame_changed();});
        connect(plane_->sketch,&QPushButton::clicked,this,[this]{if(edit_inlet)edit_inlet();});
        placement_->set_changed_callback([this]{if(!resolving_&&changed_)changed_();});
    }
public:
    std::function<void()> edit_inlet,body_input;
    kernel::ViewerMesh model_origins;
    virtual std::vector<workspace::AssemblyFemPublishedBody> available_bodies()const=0;
    virtual std::optional<sketcher::Sketch> inlet_draft()=0;
    virtual void set_inlet_sketch(std::optional<sketcher::Sketch>)=0;
    virtual std::string stored_inlet()const=0;
    void redraw_source(){frame_changed();}
    bool body_active()const{return active_;}
    void arm_body(){
        if(active_)return;
        active_=true;setProperty("airBodyInput",true);
        update_body_field();if(body_input)body_input();
    }
    void end_body(){
        if(!active_)return;
        active_=false;setProperty("airBodyInput",false);
        update_body_field();if(body_input)body_input();
    }
    bool choose_body(const assembly::FemSourceSelection& key) {
        for(int i=0;i<bodies_->count();++i)
            if(bodies_->itemData(i).toString().toStdString()==key.instance_path&&
               bodies_->itemData(i,Qt::UserRole+1).toString().toStdString()==key.body_id) {
                bodies_->setCurrentIndex(i);end_body();return true;
            }
        return false;
    }
    bool has_frame()const{return placement_;}
    std::string stored_frame()const{return nlohmann::json(frame_).dump();}
    void bind_frame(std::shared_ptr<const document::PlacementReferenceGeometryIndex> index,std::function<void(int)> notify) {
        changed_=[this,index,notify]{
            if(resolving_)return;
            QScopedValueRollback guard(resolving_,true);
            auto p=placement_->numeric_placement();
            p.references=placement_->combined_references(3);
            kernel::Vec3 rotation{};bool oriented=false;
            const auto geometry=index->select(p.references);
            const bool valid=document::resolve_placement(p,geometry,&rotation,&oriented);
            const auto constraint=document::point_constraint_state(p.references,geometry,{p.x,p.y,p.z});
            set_translation_constraint_state(constraint,{p.x,p.y,p.z});
            set_rotation_constraint_state(document::orientation_constraint_state(p.references,geometry,true,{p.x,p.y,p.z}));
            set_orientation_base_rotation(rotation,oriented);
            set_resolved_rotation({p.rotation_x,p.rotation_y,p.rotation_z},valid);
            if(valid) {
                const auto automatic=document::automatic_sketch_work_plane(p.references,geometry);
                update_automatic_work_plane(plane_->plane,int(automatic.value_or(sketcher::SketchPlane::XY)));
                frame_=std::move(p);
            }
            notify(constraint.remaining_dof);
            frame_changed();
        };
        changed_();
    }
    virtual void frame_changed()=0;
    document::Placement placement_seed()const override{return placement_->numeric_placement();}
    bool owns_reference_owner(const std::string&)const override{return false;}
    auto references_without(std::size_t i)const->std::vector<document::ConstructionReference> override{return placement_->references_without(i);}
    document::ConstructionReference prepare_reference_candidate(std::size_t i,document::ConstructionReference r)const override{
        r=placement_->prepare_reference(i,std::move(r));
        if(!entering_whole_origin()&&automatic_work_plane(plane_->plane))
            document::prepare_profile_plane_reference(i,r,placement_->combined_references(3));
        return r;
    }
    bool set_reference(std::size_t i,document::ConstructionReference r,const QString& label)override{
        if(owns_reference_owner(r.owner_id))return false;QString error;
        const bool ok=placement_->set_reference(i,prepare_reference_candidate(i,std::move(r)),label,&error);show_submission_error(error);return ok;
    }
    void set_reference_request_callback(std::function<void(std::size_t)> f){request_=f;placement_->set_reference_request_callback(std::move(f));}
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
    void set_resolved_rotation(const kernel::Vec3& v,bool valid=true)override{frame_valid_=valid;placement_->set_resolved_rotation(v,valid);}
    bool set_inline_parameter_value(std::string_view key,double value)override {
        const auto set=[value](QDoubleSpinBox* w){if(!w||!w->isEnabled()||w->isReadOnly()||!ui::is_visible_or_collapsed_numeric_editor(w))return false;w->setValue(value);return true;};
        const std::array<std::string_view,3> xyz{"placement:x","placement:y","placement:z"},rot{"placement:rotation_x","placement:rotation_y","placement:rotation_z"};
        for(int i=0;i<3;++i){if(key==xyz[i])return set(placement_->translation_fields()[i]);if(key==rot[i]){if(placement_->rotation_fields()[i]->isEnabled()&&placement_->rotation_fields()[i]->isReadOnly())return false;return set(placement_->rotation_fields()[i])||set(placement_->rotation_offset_fields()[i]);}}
        constexpr std::string_view prefix="placement:reference_offset:";
        if(key.starts_with(prefix)){key.remove_prefix(prefix.size());std::size_t i{};const auto [end,error]=std::from_chars(key.data(),key.data()+key.size(),i);return error==std::errc{}&&end==key.data()+key.size()&&placement_->set_reference_offset(i,value);}return false;
    }
};
}
