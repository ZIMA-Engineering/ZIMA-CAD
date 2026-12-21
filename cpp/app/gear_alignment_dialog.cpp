#include "gear_alignment_dialog.hpp"
#include <zima/ui/reference_cell.hpp>
#include <zima/workspace/component_properties.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {
using namespace assembly;
GearAlignmentDialog::GearAlignmentDialog(workspace::Workspace& live,viewer::MeshView& view,QWidget* parent)
    :PropertiesSubWindow(tr("Align gear teeth…"),parent),live_(live),view_(view),parts_(live),
     owner_(live.active_document_id()),prefix_(live.active_occurrence_path()) {
    setObjectName("gearAlignmentDialog");
    setAttribute(Qt::WA_DeleteOnClose);
    setProperty("originSelectionBound",true);
    const auto top=live.displayed_document_id();
    const auto* a=live.open_assembly(owner_);const auto* b=live.open_assembly(top);
    current_=[this,top,first=a->runtime_identity,second=b->runtime_identity,
              gen=a->session.data_generation(),root=b->session.data_generation()]{
        const auto* owner=live_.open_assembly(owner_);const auto* scene=live_.open_assembly(top);
        return owner&&scene&&owner->runtime_identity==first&&scene->runtime_identity==second&&
            owner->session.data_generation()==gen&&scene->session.data_generation()==root&&
            live_.active_document_id()==owner_&&live_.displayed_document_id()==top&&
            live_.active_occurrence_path()==prefix_&&parts_.current(true);
    };
    auto* hint=new QLabel(tr("Pick a tooth flank on each gear. OK turns only the second gear."),this);
    hint->setWordWrap(true);content_layout()->addWidget(hint);
    table_=new QTableWidget(2,4,this);
    table_->setObjectName("gearFlanks");
    table_->setHorizontalHeaderLabels({tr("Č."),{},tr("Plocha"),{}});
    table_->verticalHeader()->hide();
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui::install_reference_cell_delegate(table_);
    for(int col:{0,1,3}){
        table_->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);
        table_->setColumnWidth(col,36);
    }
    table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
    for(int i:{0,1}){
        table_->setRowHeight(i,34);
        table_->setItem(i,0,new QTableWidgetItem(QString::number(i+1)));
        auto* arrow=ui::build_reference_row_indicator([this,i]{ active_=i;refresh(); });
        ui::set_reference_row_populated(arrow,false);
        table_->setCellWidget(i,1,arrow);
        table_->setItem(i,2,new ui::ReferenceCellItem);
        eyes_[i]=ui::build_reference_inspection_button(false,false,[this](bool){refresh();});
        table_->setCellWidget(i,3,ui::centered_cell_widget(eyes_[i]));
    }
    connect(table_,&QTableWidget::cellClicked,this,[this](int row,int col){
        if(col==2){active_=row;refresh();}
    });
    table_->setFixedHeight(table_->horizontalHeader()->sizeHint().height()+2*table_->frameWidth()+68);
    content_layout()->addWidget(table_);
    status_=new QLabel(this);status_->setObjectName("gearAlignmentStatus");status_->setWordWrap(true);
    content_layout()->addWidget(status_);
    set_initial_size({510,0});
    view_.set_original_face_selection(false);
    view_.set_original_container_selection(false);
    view_.set_visible_reference_selection(true,true);
    view_.set_selection_contract({viewer::CandidateKind::Face});
    view_.set_candidate_filter([this](const auto& face){return !occurrence(face).empty();},false);
    refresh();
}
std::string GearAlignmentDialog::occurrence(const viewer::ViewerCandidate& c) const {
    if(active_<0||c.kind!=viewer::CandidateKind::Face||c.geometry!=viewer::CandidateGeometry::Display||
        !c.instance_path.starts_with(prefix_)||c.owner_id.empty()||c.semantic_key.empty())return {};
    const auto path=InstancePath::decode(c.instance_path.substr(prefix_.size()));
    if(path.occurrence_ids.size()!=1)return {};
    const auto& id=path.occurrence_ids.front();
    const auto& other=selected_[1-active_];
    return other&&other->occurrence==id?std::string{}:id;
}
void GearAlignmentDialog::pick(viewer::ViewerCandidate face) {
    const auto id=occurrence(face);
    if(id.empty())return;
    view_.clear_selection();
    show_submission_error({});
    if(!current_()){show_submission_error(tr("The source changed. Reopen this command."));return;}
    const auto& doc=live_.open_assembly(owner_)->session.document();
    const auto* part=doc.find_occurrence(id);
    std::optional<ToothFlank> flank;
    if(part&&part->source_kind==ComponentSourceKind::Part&&!part->suppressed&&!part->derived_copy) {
        try {
            flank=resolve_tooth_flank(doc,parts_.get(*part).document(),
                {face.owner_id,face.semantic_key,face.instance_path.substr(prefix_.size())});
        } catch(const std::exception&) { /* unavailable source */ }
    }
    if(!flank) {
        selected_[active_].reset();refresh();
        status_->setText(tr("Select an intact involute flank on a cylindrical gear."));return;
    }
    auto label=QString::fromStdString(part->name)+" / "+
        (flank->right?tr("Right flank %1"):tr("Left flank %1")).arg(flank->copy+1);
    selected_[active_]=Selection{std::move(face),id,label,*flank};
    active_=selected_[1-active_]?-1:1-active_;
    refresh();
}
void GearAlignmentDialog::end_input(){active_=-1;refresh();}
void GearAlignmentDialog::refresh(){
    std::vector<viewer::ViewerCandidate> inspected;
    for(int i:{0,1}){
        const auto& s=selected_[i];
        auto* cell=static_cast<ui::ReferenceCellItem*>(table_->item(i,2));
        if(s)cell->set_reference(QString::fromStdString(s->face.instance_path+s->face.owner_id+s->face.semantic_key));
        else cell->clear_reference();
        cell->setText(s?s->label:tr("Vyberte plochu…"));
        cell->set_active_input(i==active_);
        eyes_[i]->setEnabled(bool(s));
        cell->set_inspected(s&&eyes_[i]->isChecked());
        if(s&&eyes_[i]->isChecked())inspected.push_back(s->face);
    }
    table_->viewport()->update();
    view_.set_inspected_faces(std::move(inspected));
    auto* ok=buttons()->button(QDialogButtonBox::Ok);
    ok->setEnabled(false);status_->clear();
    if(!selected_[0]||!selected_[1])return;
    const auto fit=align_tooth_flanks(selected_[0]->flank,selected_[1]->flank);
    if(fit.issue!=ToothFitIssue::None){
        QString message=tr("Check the gear profiles, center distance and axial overlap.");
        if(fit.pitch.issue==PitchTransmissionIssue::NonparallelAxes)message=tr("The wheel axes must be parallel.");
        else if(fit.issue==ToothFitIssue::OppositeFlanks)message=tr("Select the opposite flank of the second gear.");
        else if(fit.issue==ToothFitIssue::DifferentWidths||fit.pitch.issue==PitchTransmissionIssue::NoAxialOverlap)
            message=tr("The selected flanks do not overlap axially.");
        else if(fit.issue==ToothFitIssue::OutsideContact)message=tr("Pick a flank of the first gear in the contact zone.");
        else if(fit.pitch.issue==PitchTransmissionIssue::GearPitch)
            message=tr("Check module, pressure angle, helix and center distance.");
        else if(fit.pitch.issue==PitchTransmissionIssue::NegativeBacklash||fit.pitch.issue==PitchTransmissionIssue::RootTipInterference)
            message=tr("The gears interfere. Check the center distance.");
        status_->setText(message);return;
    }
    const auto number=[this](double v){return locale().toString(v,'f',ui::numeric_decimal_places(this));};
    const auto length=std::hypot(fit.end.x-fit.start.x,fit.end.y-fit.start.y,fit.end.z-fit.start.z);
    status_->setText(tr("Center distance %1 mm · Backlash %2 mm\nNominal contact length %3 mm · Rotation %4°")
        .arg(number(fit.pitch.center_distance),number(std::max(0.,fit.pitch.transverse_backlash)),number(length),number(fit.turn_degrees)));
    ok->setEnabled(true);
}
bool GearAlignmentDialog::submit(){
    if(!current_()){show_submission_error(tr("The source changed. Reopen this command."));return false;}
    if(!selected_[0]||!selected_[1])return false;
    const auto& fixed=*selected_[0];const auto& wheel=*selected_[1];
    const auto fit=align_tooth_flanks(fixed.flank,wheel.flank);
    if(fit.issue!=ToothFitIssue::None)return false;
    if(fit.turn_degrees==0)return true;
    // Solve the existing constraints privately. A rejected placement must never
    // be visible, move the reference wheel or consume an undo step.
    try {
        const auto edit=workspace::prepare_component_edit(live_,owner_,wheel.occurrence);
        auto value=edit.initial;
        if(value.grounded||edit.derived) {
            show_submission_error(tr("Cannot turn the second gear. Check grounding, locks and mates."));
            return false;
        }
        const auto next=rotate_gear(value.placement,wheel.flank.gear,fit.turn_degrees);
        auto candidate=live_;
        std::map<std::string,double> patch;
        const auto add=[&](const char* key,double before,double after){
            if(std::abs(before-after)>1e-10)patch.emplace(key,after);
        };
        const auto& p=value.placement;
        add("x_mm",p.x,next.x);add("y_mm",p.y,next.y);add("z_mm",p.z,next.z);
        add("rotation_x_deg",p.rotation_x,next.rotation_x);
        add("rotation_y_deg",p.rotation_y,next.rotation_y);
        add("rotation_z_deg",p.rotation_z,next.rotation_z);
        workspace::assign_component_coordinates(candidate,edit,value,patch);
        if(workspace::commit_component_properties(candidate,edit,value)){
            const auto& proposed=candidate.open_assembly(owner_)->session.document();
            auto& target=live_.open_assembly(owner_)->session;
            const auto& original=target.document();
            bool valid=proposed.find_occurrence(fixed.occurrence)->placement==original.find_occurrence(fixed.occurrence)->placement;
            for(const auto& part:original.components) {
                const auto* after=proposed.find_occurrence(part.occurrence_id);
                if(!after||(part.placement_valid&&!after->placement_valid)||
                    (part.occurrence_id!=wheel.occurrence&&part.placement!=after->placement))valid=false;
            }
            const auto* placed=proposed.find_occurrence(wheel.occurrence);
            if(valid&&placed&&placed->placement_valid&&current_()) {
                const auto resolved=resolve_tooth_flank(proposed,parts_.get(*placed).document(),
                    {wheel.face.owner_id,wheel.face.semantic_key,wheel.face.instance_path.substr(prefix_.size())});
                if(resolved) {
                    const auto check=align_tooth_flanks(fixed.flank,*resolved);
                    if(check.issue==ToothFitIssue::None&&std::abs(check.turn_degrees)<1e-8){
                        target.commit(proposed);moved_=true;return true;
                    }
                }
            }
        }
    } catch(const std::exception&) { /* constraint, lock or invalid source */ }
    show_submission_error(tr("Cannot turn the second gear. Check grounding, locks and mates."));
    return false;
}
}
