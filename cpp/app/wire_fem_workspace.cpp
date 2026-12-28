#include "wire_fem_workspace.hpp"
#include "model_tree.hpp"
#include "activation_action.hpp"
#include "assembly_workspace_window.hpp"
#include "command_feedback.hpp"
#include "fem_condition_labels.hpp"
#include "resource_icon.hpp"
#include "fem_deformation_player.hpp"
#include "wire_fem_results.hpp"
#include "wire_load_player.hpp"
#include "wire_harmonic_player.hpp"
#include <zima/viewer/result_palette.hpp>
#include "component_file_dialog.hpp"
#include "file_dialog.hpp"
#include "material_axes.hpp"
#include <zima/document/material_library.hpp>
#include <zima/document/member_profile.hpp>
#include <zima/ui/background_task.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/sketch_truss.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/workspace.hpp>
#include <QCheckBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <algorithm>
#include <set>
#include <functional>
#include <cmath>
#include <zima/document/fem_presentation.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLineEdit>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QTimer>
#include <QKeyEvent>
#include <QToolBar>
#include <QMouseEvent>
#include <QPointer>
#include <QToolButton>
#include <map>
#include <numbers>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/document/component_source.hpp>
#include <QFileDialog>
#include <QMediaPlayer>
#include <QVideoFrame>
#include <QVideoSink>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QSettings>
#include <iostream>

namespace zima::app {
namespace {
namespace wire=workspace::truss;
using Kind=document::FemConditionKind;
using XYZ=wire::Vector;
using V=kernel::Vec3;
QString tr(const char* source){return QObject::tr(source);}
QString frame_help_text() {
    return tr("Check G, Iy, Iz, J and the section angle. Initial values assume a solid square and ν = 0.3.");
}
document::FrameSection square_example(const document::TrussSection& section){
    const double a2=section.area_mm2*section.area_mm2;
    return {section.material?section.material->shear_MPa:section.young_MPa/2.6,a2/12.,a2/12.,0.140577*a2,0.};
}
enum class Tool { Support, Force, Moment, Section, Joint, Measurement, Gravity, Mass, Material };
QString label(Tool tool){
    switch(tool){
    case Tool::Support:return tr("Nodal support");
    case Tool::Force:return fem_condition_name(Kind::Force);
    case Tool::Moment:return fem_condition_name(Kind::Moment);
    case Tool::Section:return tr("Member section");
    case Tool::Joint:return tr("Joint type");
    case Tool::Measurement:return tr("Measurement point");
    case Tool::Gravity:return tr("Gravity");
    case Tool::Mass:return tr("Point mass");
    case Tool::Material:return tr("Member material");
    }
    return {};
}
QString icon(Tool tool){
    if(tool==Tool::Joint||tool==Tool::Measurement||tool==Tool::Mass)return "point";
    if(tool==Tool::Section)return "properties";
    return fem_condition_icon(tool==Tool::Support?Kind::Constraint:tool==Tool::Force?Kind::Force:Kind::Moment);
}
QString number(double v,int digits=QLocale::FloatingPointShortest){
    QLocale locale;locale.setNumberOptions(QLocale::OmitGroupSeparator);
    return locale.toString(v,'g',digits);
}
// Only the label uses the display threshold. Keep the actual force for
// inspection and calculation of the signed average axial stress.
int axial_state(double force){return force>1e-8?1:force< -1e-8?-1:0;}
const char* axial_sign(double force){
    const auto state=axial_state(force);
    return state>0?"+":state<0?"−":"0";
}
QString signed_value(double v){
    return (v>0?QStringLiteral("+"):v<0?QStringLiteral("−"):QString{})+number(std::abs(v),6);
}
QString member_result(double force,double area){
    const auto state=axial_state(force);
    const QString kind=state>0?tr("Tension"):state<0?tr("Compression"):QStringLiteral("N ≈ 0");
    const bool kilo=std::abs(force)>=1000;
    return kind+"   N = "+signed_value(force/(kilo?1000.:1.))+(kilo?" kN":" N")+
        "   σ = N/A = "+signed_value(force/area)+" MPa";
}
QString vector_text(const XYZ& v){
    return QString("(%1, %2, %3)").arg(number(v[0],6),number(v[1],6),number(v[2],6));
}
QString member_material_text(const document::MemberMaterial& m){
    return (m.from_part?tr("From Part"):tr("From library"))+" · "+QString::fromStdString(m.name)+
        (m.axis?" · "+tr("Axis %1").arg(m.axis):QString{});
}
QString member_material_text(const document::TrussSection& s){
    return s.material?member_material_text(*s.material):tr("Numeric properties");
}
QString target(bool member,int index){return (member?tr("Member %1"):tr("Node %1")).arg(index+1);}
bool any(const std::array<bool,3>& v){return v[0]||v[1]||v[2];}
bool hinged(const wire::Definition& d,int n){return !d.frame||d.joints.at(n).rotation.hinged;}
QString joint_name(const wire::Definition& d,int n){return hinged(d,n)?tr("Hinged"):tr("Rigid");}
void set_frame_mode(wire::Definition& d,bool frame,double torsion){
    d.frame=frame;
    for(auto& sec:d.sections){
        sec.bending=frame?square_example(sec):document::FrameSection{};
        if(frame&&sec.profile){
            const auto& p=d.profiles.at(sec.profile-1);
            sec.bending={sec.material?sec.material->shear_MPa:sec.young_MPa/2.6,p.iy_mm4,p.iz_mm4,torsion,sec.profile_deg+p.principal_deg};
        }
    }
    if(!frame)for(auto& j:d.joints)j.rotation={};
}
// Presets are views of the existing global restraints, never a second
// persisted definition. A roller has exactly one free translation.
enum class Support { Pinned, Roller, Clamped, Custom };
Support support_type(const document::TrussJoint& j){
    const auto translations=std::ranges::count(j.fixed,true);
    const auto rotations=std::ranges::count(j.rotation.fixed_rotation,true);
    if(translations==3&&rotations==3)return Support::Clamped;
    if(translations==3&&rotations==0)return Support::Pinned;
    if(translations==2&&rotations==0)return Support::Roller;
    return Support::Custom;
}
int free_axis(const document::TrussJoint& j){
    return int(std::ranges::find(j.fixed,false)-j.fixed.begin());
}
QString support_name(Support type){
    switch(type){
    case Support::Pinned:return tr("Pinned support");
    case Support::Roller:return tr("Roller support");
    case Support::Clamped:return tr("Clamped support");
    case Support::Custom:return tr("Custom restraints");
    }
    return {};
}
QString support_icon(Support type){
    switch(type){
    case Support::Pinned:return icon(Tool::Support);
    case Support::Roller:return "fem-roller";
    case Support::Clamped:return "fem-clamp";
    case Support::Custom:return "parameters";
    }
    return {};
}
// Keep the ordinary FEM convention of one symbol per restrained direction.
// The two roller bases run parallel to the same free global axis.
kernel::ViewerMesh support_glyph(const document::FemCondition& c,const document::TrussJoint& j,V p,double size){
    const auto type=support_type(j);
    if(type!=Support::Roller&&type!=Support::Clamped)
        return document::fem_condition_presentation(c,{},size);
    kernel::ViewerMesh glyph;
    auto stroke=[&](std::initializer_list<V> points)->kernel::ViewerEdge&{
        auto& e=glyph.edges.emplace_back();
        e.reference={c.id,"fem:mark:"+std::to_string(glyph.edges.size()-1),{}};
        e.overlay=true;e.display_owner_id=c.id;e.points=points;
        auto& symbol=e.annotation.emplace();symbol.contact=symbol.grip=p;symbol.arrow_length=size;
        return e;
    };
    for(int normal=0;normal<3;++normal){
        if(!j.fixed[normal])continue;
        const int tangent=type==Support::Roller?free_axis(j):(normal==0?1:0);
        auto at=[&](double u,double v){
            XYZ q{p.x,p.y,p.z};
            q[tangent]+=size*u;q[normal]-=size*v;
            return V{q[0],q[1],q[2]};
        };
        if(type==Support::Clamped){
            stroke({p,at(0,.4)});
            stroke({at(-.3,.4),at(.3,.4)});
            for(int i=-2;i<=2;++i)stroke({at(.12*i,.4),at(.12*i-.1,.56)});
        }else{
            stroke({p,at(-.31,.45),at(.31,.45),p});
            for(double center:{-.16,.16}){
                auto& wheel=stroke({}).points;
                wheel.reserve(17);
                for(int i=0;i<16;++i){
                    const double a=i*std::numbers::pi/8;
                    wheel.push_back(at(center+.09*std::cos(a),.54+.09*std::sin(a)));
                }
                wheel.push_back(wheel.front());
            }
            stroke({at(-.36,.63),at(.36,.63)});
        }
    }
    glyph.constraint_markers.push_back({p,{}, {c.id,"fem:label",{}},{}});
    return glyph;
}
std::string key(bool member,int index){
    return std::string(member?"wire:member:":"wire:node:")+std::to_string(index);
}

class Sources final : public ui::PropertiesSubWindow {
    workspace::Workspace& live_;
    std::string root_;
    std::vector<wire::Occurrence> sources_;
    std::vector<std::vector<wire::SketchInput>> inputs_;
    std::vector<std::vector<QTreeWidgetItem*>> rows_;
    QTreeWidget* parts_=new QTreeWidget;
    QTableWidget* references_=new QTableWidget(0,4);
    QTreeWidgetItem *body_{},*inspect_{};
    bool assembly_{};
    int level_{2}; // 0 whole occurrence, 1 Body scope, 2 individual sketches
    int replace_i_{-1},replace_j_{-1};
    void arm(int level,int i=-1,int j=-1){
        level_=level;replace_i_=i;replace_j_=j;
        for(int k=0;k<references_->rowCount();++k){
            auto* field=static_cast<ui::ReferenceCellItem*>(references_->item(k,2));
            if(field)field->set_active_input(parts_->isEnabled()&&field->data(Qt::UserRole+10)==level&&
                field->data(Qt::UserRole+11)==i&&field->data(Qt::UserRole+12)==j);
        }
        references_->viewport()->update();
    }
    void references(){
        const QSignalBlocker block(references_);
        references_->setRowCount(0);
        const auto line=[&](int level,int i,int j,QTreeWidgetItem* item){
            const auto row=references_->rowCount();references_->insertRow(row);
            const auto title=level==0?tr("Díl"):level==1?tr("Těleso"):tr("Skica");
            references_->setItem(row,0,new QTableWidgetItem(title));
            auto* field=new ui::ReferenceCellItem;
            field->setData(Qt::UserRole+10,level);field->setData(Qt::UserRole+11,i);field->setData(Qt::UserRole+12,j);
            if(item){
                auto text=item->text(0);
                if(assembly_&&item->parent()){
                    auto* owner=item->parent();while(owner->parent())owner=owner->parent();
                    text=owner->text(0)+" / "+text;
                }
                field->set_reference(text);field->setText(text);field->setToolTip(text);
                field->set_inspected(item==inspect_);
            }
            references_->setItem(row,2,field);
            if(parts_->isEnabled()){
                auto* clear=ui::build_reference_row_indicator([this,item,level]{
                    if(!item)return;
                    if(inspect_==item)inspect_=nullptr;
                    if(level==1)body_=nullptr;
                    else item->setCheckState(0,Qt::Unchecked);
                    arm(level);preview();
                });
                ui::set_reference_row_populated(clear,item!=nullptr);
                references_->setCellWidget(row,1,clear);
            }
            if(item){
                auto* eye=ui::build_reference_inspection_button(true,inspect_==item,[this,item](bool on){
                    inspect_=on?item:nullptr;preview();
                });
                references_->setCellWidget(row,3,ui::centered_cell_widget(eye));
            }
        };
        if(assembly_)line(0,-1,-1,nullptr);
        line(1,-1,-1,body_);
        for(int i=0;i<int(rows_.size());++i)for(int j=0;j<int(rows_[i].size());++j)
            if(rows_[i][j]->checkState(0)==Qt::Checked)line(2,i,j,rows_[i][j]);
        if(parts_->isEnabled())line(2,-1,-1,nullptr);
        arm(level_,replace_i_,replace_j_);
        references_->setFixedHeight(references_->rowHeight(0)*std::min(6,references_->rowCount())+5);
        if(level_==2&&replace_i_<0)references_->scrollToBottom();
    }
    QCheckBox* crossings_=new QCheckBox(tr("Connect intersecting members"));
    QCheckBox* frame_=new QCheckBox(tr("3D frame with rigid joints"));
    QLabel* hint_=new QLabel;
    viewer::MeshView& view_;
    double unit_;
    QCheckBox* reset_{};
    bool was_frame_{};
    bool repair_{};
    bool existing_arcs_{};
    void arc_mode(bool required){
        const QSignalBlocker block(frame_);
        if(required)frame_->setChecked(true);
        frame_->setEnabled(!required);
        frame_->setToolTip(required?tr("Circular arcs require a 3D frame with rigid joints."):QString{});
    }
    void update_mode(){
        const bool rebuilding=repair_||reset_->isChecked();
        if(transition_j)transition_j->parentWidget()->setVisible(!rebuilding&&frame_->isChecked());
        parts_->setEnabled(rebuilding);crossings_->setEnabled(rebuilding);
        if(rebuilding)hint_->setText(repair_?
            tr("Some sketch references changed. Check the selection and reassign the loads. Cancel keeps the saved inputs."):
            tr("Changing sketches resets all supports, loads and sections when you confirm."));
        else if(was_frame_&&!frame_->isChecked())hint_->setText(tr("Switching to a truss removes moments, rotational restraints and bending properties."));
        else hint_->setText(tr("Change the study type or reset the study to select new sketches."));
    }
    // Resolve only occurrences explicitly opened by the user. Selection keys
    // are temporary. Only the original sketch, segment and point IDs persist.
    bool load(int i){
        auto* parent=parts_->topLevelItem(i);
        if(!rows_[i].empty())return true;
        const QSignalBlocker block(parts_);
        try{
            inputs_[i]=ui::run_background_task([this,i]{return wire::sketches(live_,root_,sources_[i]);});
        }catch(const std::exception&){
            hint_->setText(tr("The selected source is unavailable. Check its placement and units."));
            parent->setCheckState(0,Qt::Unchecked);return false;
        }
        if(inputs_[i].empty()){
            parent->setCheckState(0,Qt::Unchecked);parent->setDisabled(true);
            hint_->setText(tr("No usable sketch lines or circular arcs."));return false;
        }
        std::map<std::string,QTreeWidgetItem*> bodies;
        for(const auto& sk:inputs_[i]){
            auto* group=parent;
            if(!sk.body.empty()){
                auto*& body=bodies[sk.body];
                if(!body){
                    body=new QTreeWidgetItem(parent,{QString::fromStdString(sk.body_name)});
                    body->setIcon(0,resource_tree_icon("result-body"));
                    body->setFlags(body->flags()|Qt::ItemIsAutoTristate);
                    body->setCheckState(0,Qt::Unchecked);
                    body->setExpanded(true);
                }
                group=body;
            }
            auto* row=new QTreeWidgetItem(group,{QString::fromStdString(sk.name)+" ("+QString::number(sk.lines.size())+")"});
            row->setIcon(0,resource_tree_icon("sketch"));row->setCheckState(0,Qt::Unchecked);
            rows_[i].push_back(row);
        }
        parent->setFlags(parent->flags()|Qt::ItemIsAutoTristate);
        parent->setExpanded(true);
        return true;
    }
    V point(V p)const{return {p.x/unit_,p.y/unit_,p.z/unit_};}
    static std::string identity(int i,int j){return "wire:source:"+std::to_string(i)+":"+std::to_string(j);}
    void preview(){
        references();
        bool curved=false;
        kernel::ViewerMesh overlay;
        for(int i=0;i<int(inputs_.size());++i)for(int j=0;j<int(inputs_[i].size());++j){
            const auto checked=rows_[i][j]->checkState(0)==Qt::Checked;
            for(const auto& line:inputs_[i][j].lines){
                kernel::ViewerEdge edge;
                curved|=checked&&line.arc.sweep!=0.;
                const int n=wire_results::display_steps(line.arc);
                for(int k=0;k<=n;++k)
                    edge.points.push_back(point(wire::on_path(line.a,line.b,line.arc,double(k)/n)));
                edge.overlay=true;
                edge.reference={identity(i,j),"fem:region:wire:"+line.source.segment,{}};
                if(checked)edge.color="#36D814";
                if(inspect_&&(inspect_==rows_[i][j]||inspect_==rows_[i][j]->parent()||inspect_==parts_->topLevelItem(i)))edge.color="#00BFFF";
                overlay.edges.push_back(std::move(edge));
            }
        }
        arc_mode(parts_->isEnabled()?curved:existing_arcs_);
        overlay.original_references.edges=overlay.edges;
        view_.set_transient_context_mesh(overlay);
        (void)view_.set_command_reference_mesh(std::move(overlay),{});
    }
public:
    std::function<void(wire::Mesh,wire::Definition)> accept_mesh;
    std::function<void(bool,double)> accept_mode;
    QLineEdit* transition_j{};
    Sources(workspace::Workspace& live,const std::string& root,viewer::MeshView& view,double unit,QWidget* parent,
            const wire::Definition* previous,bool repair,bool existing_arcs)
        :PropertiesSubWindow(tr("Member FEM"),parent),live_(live),root_(root),
        sources_(wire::occurrences(live,root)),inputs_(sources_.size()),rows_(sources_.size()),view_(view),unit_(unit){
        setObjectName("wireFemSources");setAttribute(Qt::WA_DeleteOnClose);set_initial_size({455,545});
        setProperty("expandBottomTable",true);
        parts_->setObjectName("wireFemSketches");
        parts_->setHeaderLabel(tr("Parts and sketches"));
        const bool assembly=live.open_assembly(root)!=nullptr;
        assembly_=assembly;
        hint_->setText(tr("Pick a body, then its sketches in the view. Check a body in the list to include all its sketches."));
        hint_->setWordWrap(true);
        content_layout()->addWidget(hint_);
        references_->setObjectName("wireFemSourceReferences");
        references_->horizontalHeader()->hide();references_->setSelectionMode(QAbstractItemView::NoSelection);
        references_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        references_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
        references_->setColumnWidth(1,30);references_->setColumnWidth(3,32);
        references_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        ui::install_reference_cell_delegate(references_);
        content_layout()->addWidget(references_);
        connect(references_,&QTableWidget::cellClicked,this,[this](int row,int column){
            if((column!=2&&column!=0)||!parts_->isEnabled())return;
            auto* field=references_->item(row,2);
            arm(field->data(Qt::UserRole+10).toInt(),field->data(Qt::UserRole+11).toInt(),field->data(Qt::UserRole+12).toInt());
        });
        frame_->setObjectName("wireFemRigid");crossings_->setChecked(true);
        content_layout()->addWidget(frame_);content_layout()->addWidget(crossings_);
        if(previous){
            repair_=repair;was_frame_=previous->frame;existing_arcs_=existing_arcs;
            if(!was_frame_&&!previous->profiles.empty()){
                auto* group=new QWidget;
                auto* f=new QFormLayout(group);
                transition_j=new QLineEdit;
                f->addRow(tr("Initial J for assigned profiles [mm⁴]"),transition_j);
                content_layout()->addWidget(group);
            }
            crossings_->setChecked(previous->connect_crossings);
            frame_->setChecked(was_frame_);
            reset_=new QCheckBox(tr("Reset study and change sketches"));
            reset_->setObjectName("wireResetStudy");
            reset_->setChecked(repair);reset_->setVisible(!repair);
            content_layout()->addWidget(reset_);
            connect(reset_,&QCheckBox::toggled,this,[this]{update_mode();preview();});
            connect(frame_,&QCheckBox::toggled,this,[this]{update_mode();});
        }
        content_layout()->addWidget(parts_,1);
        for(const auto& source:sources_){
            auto* row=new QTreeWidgetItem(parts_,{QString::fromStdString(source.name)});
            if(assembly&&assembly::is_skeleton_file(std::filesystem::u8path(source.name)))
                row->setText(0,tr("Skeleton")+" · "+row->text(0));
            row->setToolTip(0,QString::fromStdString(source.path));row->setCheckState(0,Qt::Unchecked);
            row->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
        connect(parts_,&QTreeWidget::itemExpanded,this,[this](auto* item){
            if(!item->parent()&&load(parts_->indexOfTopLevelItem(item)))preview();
        });
        connect(parts_,&QTreeWidget::itemChanged,this,[this](auto* item,int){
            if(!item->parent()&&!item->childCount()){
                const auto checked=item->checkState(0);
                if(load(parts_->indexOfTopLevelItem(item))){
                    const QSignalBlocker block(parts_);item->setCheckState(0,checked);
                }
            }
            // Auto-tristate propagates one change to many descendants.
            if(!queued_){queued_=true;QTimer::singleShot(0,this,[this]{queued_=false;if(isVisible())preview();});}
        });
        if(assembly)for(int i=0;i<int(sources_.size());++i)
            if(assembly::is_skeleton_file(std::filesystem::u8path(sources_[i].name)))load(i);
        if(sources_.empty())hint_->setText(tr("No usable sketch lines or circular arcs."));
        if(previous){
            const QSignalBlocker block(parts_);
            for(const auto& sk:previous->sketches){
                const auto it=std::ranges::find(sources_,sk.occurrence,&wire::Occurrence::path);
                if(it==sources_.end()||(!sk.occurrence.empty()&&it->document!=sk.document))continue;
                const int i=int(it-sources_.begin());
                if(!load(i))continue;
                const auto found=std::ranges::find(inputs_[i],sk.sketch,&wire::SketchInput::id);
                if(found!=inputs_[i].end())rows_[i][found-inputs_[i].begin()]->setCheckState(0,Qt::Checked);
            }
            update_mode();
            preview();
        }else{
            if(!sources_.empty()&&(!assembly||sources_.size()==1||sources_.front().path.empty()))load(0);
            preview();
        }
    }
    bool queued_{};
    bool end(){if(level_<0)return false;arm(-1);return true;}
    void pick(const viewer::ViewerCandidate& c){
        if(!parts_->isEnabled()||level_<0)return;
        for(int i=0;i<int(sources_.size());++i){
            const bool synthetic=c.owner_id.starts_with("wire:source:");
            if(synthetic?!c.owner_id.starts_with("wire:source:"+std::to_string(i)+":"):sources_[i].path!=c.instance_path)continue;
            if(!load(i))return;
            auto* part=parts_->topLevelItem(i);
            QTreeWidgetItem* chosen=nullptr;
            const int level=level_;
            if(level==0)chosen=part;
            for(int j=0;!chosen&&j<int(inputs_[i].size());++j){
                const auto& sk=inputs_[i][j];
                if(c.owner_id==identity(i,j)||c.owner_id==sk.id||c.owner_id==sk.owner||
                   (level==1&&!sk.body.empty()&&(c.owner_id==sk.body||std::ranges::find(sk.body_features,c.owner_id)!=sk.body_features.end())))
                    chosen=level==1&&!sk.body.empty()?rows_[i][j]->parent():rows_[i][j];
            }
            if(chosen){
                hint_->setText(tr("Pick a body, then its sketches in the view. Check a body in the list to include all its sketches."));
                if(level==1){
                    body_=std::ranges::find(rows_[i],chosen)!=rows_[i].end()?part:chosen;
                    inspect_=nullptr;arm(2);
                }else if(level==2&&body_&&chosen->parent()!=body_){
                    hint_->setText(tr("Pick a sketch of the selected body or clear the body field."));return;
                }else if(level==2&&replace_i_>=0){
                    auto* old=rows_.at(replace_i_).at(replace_j_);
                    if(old==inspect_)inspect_=nullptr;
                    old->setCheckState(0,Qt::Unchecked);chosen->setCheckState(0,Qt::Checked);arm(2);
                }else{
                    if(chosen==inspect_)inspect_=nullptr;
                    chosen->setCheckState(0,chosen->checkState(0)==Qt::Checked?Qt::Unchecked:Qt::Checked);
                }
                parts_->scrollToItem(chosen);
            }
            preview();return;
        }
    }
    bool submit() override {
        if(reset_&&!reset_->isChecked()){
            double j=0.;
            if(transition_j&&frame_->isChecked()){
                bool ok=false;
                QLocale locale;locale.setNumberOptions(QLocale::RejectGroupSeparator);
                j=locale.toDouble(transition_j->text(),&ok);
                if(!ok)j=transition_j->text().toDouble(&ok);
                if(!ok||!(j>0)||!std::isfinite(j)){
                    hint_->setText(tr("Check the profile angle and enter a positive torsion constant for a frame."));return false;
                }
            }
            try{accept_mode(frame_->isChecked(),j);return true;}
            catch(const std::exception&){hint_->setText(tr("The document changed. Reopen the truss inputs."));return false;}
        }
        std::vector<wire::Line> lines;
        std::map<std::string,wire::MaterialInput> materials;
        for(int i=0;i<int(inputs_.size());++i)
            for(int j=0;j<int(inputs_[i].size());++j)if(rows_[i][j]->checkState(0)==Qt::Checked){
                const auto& src=inputs_[i][j].lines;
                if(const auto& mat=inputs_[i][j].materials[0])materials.emplace(sources_[i].path,*mat);
                lines.insert(lines.end(),src.begin(),src.end());
            }
        if(lines.empty()){hint_->setText(tr("Select one or more sketches."));return false;}
        wire::Mesh mesh;
        wire::Definition d;
        const bool connect=crossings_->isChecked();
        try{
            mesh=ui::run_background_task([&]{return wire::split(lines,connect);});
            d=wire::bindings(lines,mesh,connect);
        }catch(const std::exception&){hint_->setText(tr("Check for overlapping or zero-length segments."));return false;}
        d.frame=frame_->isChecked()||std::ranges::any_of(lines,[](const auto& l){return l.arc.sweep!=0.;});
        for(auto& s:d.sections){
            auto it=materials.find(d.sketches.at(s.sketch).occurrence);
            if(it!=materials.end())it->second.assign(s);
            if(d.frame)s.bending=square_example(s);
        }
        try{accept_mesh(std::move(mesh),std::move(d));return true;}
        catch(const std::exception&){hint_->setText(tr("The selected source is unavailable. Check its placement and units."));return false;}
    }
};

#include "wire_fem_profiles.inc"
#include "wire_fem_gravity.inc"
#include "wire_fem_measurement.inc"

// A single pending edit. Choosing another node reloads its own values.
// Edits remain private until the user confirms them.
class EditValue final : public ui::PropertiesSubWindow {
    const wire::Definition& data_;
    QTableWidget* ref_=new QTableWidget(1,3);
    ui::ReferenceCellItem* name_=new ui::ReferenceCellItem;
    QToolButton* eye_{};
    QLabel* hint_=new QLabel;
    std::vector<QLineEdit*> fields_;
    std::vector<QCheckBox*> locks_;
    QComboBox* joint_{};
    QComboBox* support_{};
    QComboBox* direction_{};
    QCheckBox* visible_=new QCheckBox(tr("Show symbols"));
    QCheckBox* all_=new QCheckBox(tr("All members"));
    bool loading_{};
    void show_support(Support type,int axis){
        const QSignalBlocker blockType(support_),blockAxis(direction_);
        support_->setCurrentIndex(support_->findData(int(type)));
        direction_->setEnabled(type==Support::Roller);
        direction_->setCurrentIndex(type==Support::Roller?axis:-1);
    }
    void apply_support(){
        const auto type=Support(support_->currentData().toInt());
        const int axis=std::max(0,direction_->currentIndex());
        show_support(type,axis);
        if(type==Support::Custom)return;
        // Update the complete mask before publishing a single preview.
        for(int i=0;i<int(locks_.size());++i){
            const QSignalBlocker block(locks_[i]);
            locks_[i]->setChecked(i<3 ? type!=Support::Roller||i!=axis : type==Support::Clamped);
        }
        changed();
    }
    void add_support_controls(QFormLayout* form){
        support_=new QComboBox;
        support_->setObjectName("wireSupportType");
        support_->setIconSize({24,24});
        for(auto type:{Support::Pinned,Support::Roller,Support::Clamped,Support::Custom}){
            if(type==Support::Clamped&&!data_.frame)continue;
            support_->addItem(resource_icon(support_icon(type)),support_name(type),int(type));
        }
        form->addRow(tr("Support type"),support_);
        direction_=new QComboBox;
        direction_->setObjectName("wireSlideAxis");
        direction_->addItems({"X","Y","Z"});
        direction_->setToolTip(tr("The node can slide only along this global axis. Rotations are free."));
        form->addRow(tr("Sliding direction"),direction_);
        connect(support_,&QComboBox::currentIndexChanged,this,[this]{apply_support();});
        connect(direction_,&QComboBox::currentIndexChanged,this,[this]{apply_support();});
        auto* grid=new QGridLayout;
        const QStringList labels{tr("Fix X"),tr("Fix Y"),tr("Fix Z"),tr("Fix θx"),tr("Fix θy"),tr("Fix θz")};
        for(int i=0;i<(data_.frame?6:3);++i){
            auto* box=new QCheckBox(labels[i]);
            box->setObjectName(QString("wireFix%1").arg(i));locks_.push_back(box);
            grid->addWidget(box,i%3,i/3);
            connect(box,&QCheckBox::toggled,this,[this]{
                if(loading_)return;
                show_support(Support::Custom,-1);
                changed();
            });
        }
        form->addRow(grid);
    }
    void changed(){
        if(loading_||!preview)return;
        try{preview(read());}catch(const std::exception&){preview({});}
    }
    double get(int i)const{
        bool ok=false;
        QLocale locale;locale.setNumberOptions(QLocale::RejectGroupSeparator);
        const auto text=fields_.at(i)->text().trimmed();
        auto v=locale.toDouble(text,&ok);
        if(!ok)v=text.toDouble(&ok);
        if(!ok||!std::isfinite(v))throw std::invalid_argument("Invalid component");
        return v;
    }
    wire::Definition read()const{
        if(index<0)throw std::invalid_argument("Missing selection");
        auto d=data_;
        if(tool==Tool::Joint){
            const bool pin=joint_->currentIndex()==0;
            if(hinged(d,index)==pin)return d;
            if(!d.frame){
                set_frame_mode(d,true,fields_.empty()?0.:get(0));
                for(auto& j:d.joints)j.rotation.hinged=true;
            }
            d.joints.at(index).rotation.hinged=pin;
        }else if(tool==Tool::Section){
            for(int i=0;i<int(d.sections.size());++i)if(i==index||all_->isChecked()){
                auto& s=d.sections[i];
                if(!s.material&&!data_.sections[index].material)s.young_MPa=get(0);
                s.area_mm2=get(1);
                if(d.frame){
                    const double shear=s.material||data_.sections[index].material?s.bending.shear_MPa:get(2);
                    s.bending={shear,get(3),get(4),get(5),get(6)};
                }
                if(s.profile){
                    const auto& p=d.profiles.at(s.profile-1);
                    if(s.area_mm2!=p.area_mm2||(d.frame&&(s.bending.iy_mm4!=p.iy_mm4||s.bending.iz_mm4!=p.iz_mm4))){
                        s.profile=0;s.profile_deg=0;
                    }else if(d.frame&&s.bending.roll_deg!=s.profile_deg+p.principal_deg)
                        s.profile_deg=s.bending.roll_deg-p.principal_deg;
                }
            }
            prune_profiles(d);
        }else if(tool==Tool::Mass){
            d.joints.at(index).mass_kg=get(0);
        }else{
            auto& j=d.joints.at(index);
            j.visible=visible_->isChecked();
            for(int k=0;k<3;++k){
                if(tool==Tool::Support){
                    j.fixed[k]=locks_[k]->isChecked();
                    if(d.frame)j.rotation.fixed_rotation[k]=locks_[k+3]->isChecked();
                }else if(tool==Tool::Force)j.force_N[k]=get(k);
                else j.rotation.moment_Nmm[k]=get(k);
            }
        }
        document::validate_truss(d,true);
        return d;
    }
public:
    const Tool tool;
    int index{-1};
    std::function<void(std::optional<wire::Definition>)> preview;
    std::function<void(wire::Definition)> commit;
    bool picking{true};
    EditValue(QWidget* parent,Tool type,const wire::Definition& data)
        :PropertiesSubWindow(label(type),parent),data_(data),tool(type){
        setObjectName("wireFemEdit");setAttribute(Qt::WA_DeleteOnClose);set_initial_size({365,350});
        const bool member=tool==Tool::Section;
        hint_->setText(member?tr("Pick a member in the 3D view."):tr("Pick a node in the 3D view."));
        hint_->setWordWrap(true);content_layout()->addWidget(hint_);
        ref_->setObjectName("wireFemReference");ref_->setSelectionMode(QAbstractItemView::NoSelection);
        ref_->horizontalHeader()->hide();ref_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        ref_->setColumnWidth(0,30);ref_->setColumnWidth(2,32);
        ref_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
        ref_->setFixedHeight(ref_->rowHeight(0)+6);
        ui::install_reference_cell_delegate(ref_);
        ref_->setCellWidget(0,0,ui::build_reference_row_indicator([this]{pick(-1);}));
        name_->set_active_input(true);ref_->setItem(0,1,name_);
        eye_=ui::build_reference_inspection_button(false,false,[this](bool on){
            name_->set_inspected(on);ref_->viewport()->update();changed();
        });
        ref_->setCellWidget(0,2,ui::centered_cell_widget(eye_));
        connect(ref_,&QTableWidget::cellClicked,this,[this](int,int col){
            if(col==1){picking=true;name_->set_active_input(true);ref_->viewport()->update();}
        });
        content_layout()->addWidget(ref_);
        auto* form=new QFormLayout;content_layout()->addLayout(form);
        if(tool==Tool::Joint){
            joint_=new QComboBox;
            joint_->setObjectName("wireJointType");
            joint_->addItems({tr("Hinged"),tr("Rigid")});
            form->addRow(label(tool),joint_);
            if(!data.frame&&!data.profiles.empty()){
                auto* torsion=new QLineEdit;
                fields_.push_back(torsion);
                form->addRow(tr("Initial J for assigned profiles [mm⁴]"),torsion);
            }
            connect(joint_,&QComboBox::currentIndexChanged,this,[this]{
                if(!fields_.empty())fields_.front()->setEnabled(joint_->currentIndex()==1);
                changed();
            });
            if(!data.frame){
                auto* note=new QLabel(frame_help_text());
                note->setWordWrap(true);content_layout()->addWidget(note);
            }
        }else if(tool==Tool::Support){
            add_support_controls(form);
        }else{
            QStringList labels;
            if(member){
                labels={"E [MPa]","A [mm²]"};
                if(data_.frame)labels+=QStringList{"G [MPa]","Iy [mm⁴]","Iz [mm⁴]","J [mm⁴]",tr("Roll [°]")};
            }else if(tool==Tool::Mass)labels={tr("Point mass")+" [kg]"};
            else if(tool==Tool::Force)labels={"Fx [N]","Fy [N]","Fz [N]"};
            else labels={"Mx [N·mm]","My [N·mm]","Mz [N·mm]"};
            for(const auto& l:labels){
                auto* f=new QLineEdit;f->setObjectName(QString("wireValue%1").arg(fields_.size()));
                fields_.push_back(f);form->addRow(l,f);connect(f,&QLineEdit::textChanged,this,[this]{changed();});
            }
        }
        if(member){
            form->addRow(all_);
            if(data.frame){
                auto* note=new QLabel(frame_help_text());
                note->setWordWrap(true);content_layout()->addWidget(note);
            }
        }else if(tool==Tool::Mass){
            auto* tip=new QLabel(tr("Enter zero to remove the mass. Gravity adds its weight. Vibration always includes its inertia."));
            tip->setWordWrap(true);content_layout()->addWidget(tip);
        }else if(!joint_){
            form->addRow(visible_);connect(visible_,&QCheckBox::toggled,this,[this]{changed();});
        }
        pick(-1);
    }
    bool inspecting()const{return eye_->isChecked();}
    void end(){picking=false;name_->set_active_input(false);ref_->viewport()->update();}
    void pick(int next){
        if(index==next&&next>=0)return;
        loading_=true;index=next;
        const bool valid=index>=0;
        eye_->setChecked(false);eye_->setEnabled(valid);name_->set_inspected(false);
        if(valid){
            const auto title=target(tool==Tool::Section,index);
            name_->set_reference(title);name_->setText(title);
        }else{name_->clear_reference();name_->setText({});}
        picking=true;name_->set_active_input(true);
        ui::set_reference_row_populated(ref_->cellWidget(0,0),valid);
        ref_->viewport()->update();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(valid);
        for(auto* f:fields_){f->setEnabled(valid);f->clear();}
        for(auto* b:locks_){b->setEnabled(valid);b->setChecked(false);}
        if(support_){
            support_->setEnabled(valid);
            if(valid){
                const auto& j=data_.joints.at(index);
                show_support(support_type(j),free_axis(j));
            }else show_support(Support::Custom,-1);
        }
        visible_->setEnabled(valid);all_->setEnabled(valid);
        if(joint_){
            joint_->setEnabled(valid);
            joint_->setCurrentIndex(valid?(hinged(data_,index)?0:1):-1);
            if(!fields_.empty())fields_.front()->setEnabled(false);
        }else if(valid&&tool==Tool::Section){
            const auto& s=data_.sections.at(index);const auto& b=s.bending;
            const double values[]={s.young_MPa,s.area_mm2,b.shear_MPa,b.iy_mm4,b.iz_mm4,b.torsion_mm4,b.roll_deg};
            for(int i=0;i<int(fields_.size());++i)fields_[i]->setText(number(values[i]));
            fields_[0]->setReadOnly(s.material.has_value());
            if(data_.frame)fields_[2]->setReadOnly(s.material.has_value());
            hint_->setText(s.material?tr("Change E and G in Member material."):tr("Pick a member in the 3D view."));
        }else if(valid&&tool==Tool::Mass){
            fields_[0]->setText(number(data_.joints.at(index).mass_kg));
        }else if(valid){
            const auto& j=data_.joints.at(index);
            visible_->setChecked(j.visible);
            for(int i=0;i<int(locks_.size());++i)locks_[i]->setChecked(i<3?j.fixed[i]:j.rotation.fixed_rotation[i-3]);
            for(int i=0;i<int(fields_.size());++i)
                fields_[i]->setText(number(tool==Tool::Force?j.force_N[i]:j.rotation.moment_Nmm[i]));
        }
        loading_=false;changed();
    }
    bool submit() override {
        if(index<0)return false;
        const auto& joints=data_.joints;
        if(tool==Tool::Joint&&joint_->currentIndex()==0){
            const auto& rotation=joints.at(index).rotation;
            if(any(rotation.fixed_rotation)||rotation.moment_Nmm!=XYZ{}){
                show_submission_error(tr("Remove the moment and rotational restraints before choosing a hinge."));
                return false;
            }
        }
        if((tool==Tool::Moment||(tool==Tool::Support&&locks_.size()==6&&
                (locks_[3]->isChecked()||locks_[4]->isChecked()||locks_[5]->isChecked())))&&hinged(data_,index)){
            show_submission_error(tr("Double-click the node and choose Rigid before applying a moment or rotational restraint."));
            return false;
        }
        try{auto d=read();commit(std::move(d));return true;}
        catch(const std::exception&){show_submission_error(tool==Tool::Mass?tr("Enter a nonnegative mass in kg."):tool==Tool::Joint?
            tr("Check the profile angle and enter a positive torsion constant for a frame."):
            tr("Check forces, moments and angles. E, A, G, Iy, Iz and J must be positive."));return false;}
    }
};
} // namespace

struct WireFemWorkspace::State:std::enable_shared_from_this<State> {
    AssemblyWorkspaceWindow& w;
    const std::string root;
    wire::Edit edit;
    double unit{},size{};
    wire::Mesh mesh;
    wire::Definition data;
    std::optional<wire::FrameResult> solved;
    bool deformed{},original{true},playing{},stress_colors{};
    double peak_axial_MPa{};
    std::vector<std::string> stress_ink;
    QPointer<WireLoadPlayer> load_player;
    WireLoadSettings load_settings;
    std::optional<wire::ModeSet> modes;
    QPointer<WireModePlayer> mode_player;
    WireModeSettings mode_settings;
    std::optional<wire::HarmonicBasis> harmonics;
    QPointer<WireHarmonicPlayer> harmonic_player;
    WireHarmonicSettings harmonic_settings;
    WireVibrationPlayer* vibration()const{
        if(harmonic_player)return harmonic_player.data();
        return mode_player.data();
    }
    const wire::FrameResult& response()const{
        return load_player?*load_player->response():*solved;
    }
    void prepare_stress_colors(){
        // The entire time interval uses one scale, including at a zero crossing.
        const auto& forces=response().axial_N;
        const auto stress=[&](std::size_t i){
            const auto force=forces.at(i);
            return axial_state(force)?std::abs(force/data.sections.at(i).area_mm2):0.;
        };
        peak_axial_MPa=load_player?load_player->peak_stress():0.;
        if(!load_player)for(std::size_t i=0;i<mesh.members.size();++i)
            peak_axial_MPa=std::max(peak_axial_MPa,stress(i));
        stress_ink.resize(mesh.members.size());
        for(std::size_t i=0;i<mesh.members.size();++i)
            stress_ink[i]=viewer::scalar_field_color(peak_axial_MPa>0?stress(i)/peak_axial_MPa:0.).name().toStdString();
    }
    double scale{1},suggested{1},speed{1},fraction{1};
    QPointer<FemDeformationSettingsDialog> player;
    bool results()const{return solved&&(!load_player||load_player->response())&&!value&&!sources&&!profiles&&!measurement;}
    double factor()const{return !vibration()&&results()&&deformed?(load_player?load_player->magnification():scale*fraction):0.;}
    V displayed(int i)const{
        auto p=point(i);
        if(const auto f=factor();f!=0)
            p=kernel::dimension_add(p,kernel::dimension_scale(wire_results::vector(response().displacement_mm[i]),f/unit));
        return p;
    }
    void invalidate(){
        modes.reset();mode_settings={};harmonics.reset();harmonic_settings={};
        solved.reset();load_settings={};stress_ink.clear();peak_axial_MPa=0;deformed=false;fraction=1;
    }
    int node{-1},member{-1};
    QPointer<Sources> sources;
    QPointer<EditValue> value;
    QPointer<MemberAssignment> profiles;
    QPointer<MemberGravityDialog> gravity_dialog;
    QPointer<MemberPointDialog> measurement;
    bool show_profiles{true};
    bool running{},showing_input{};
    explicit State(AssemblyWorkspaceWindow& window,unsigned study)
        :w(window),root(w.workspace_.active_document_id()),edit(wire::prepare(w.workspace_,root,study)){
        auto* part=w.workspace_.open_part(root);
        unit=document::length_unit_mm(part?part->session.document().document_units.at("Length"):
            w.workspace_.open_assembly(root)->session.document().document_units.at("Length"));
    }
    bool current()const{
        return w.workspace_.size() && !w.active_browser_&&!w.active_file_manager_&&!w.active_preview_&&!w.active_render_page_&&
            w.workspace_.active_document_id()==root && w.workspace_.displayed_document_id()==root;
    }
    void rebuild(){
        w.update_application_actions();
        w.rebuild_application_toolbar();
    }
    V point(int n)const{auto p=mesh.nodes.at(n);return {p.x/unit,p.y/unit,p.z/unit};}
    void install(wire::Mesh next,wire::Definition d){
        mesh=std::move(next);data=std::move(d);invalidate();node=member=-1;tree_dirty=true;
        std::vector<double> lengths;
        for(auto& m:mesh.members){
            auto a=point(m.a),b=point(m.b);
            lengths.push_back(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z));
        }
        auto mid=lengths.begin()+lengths.size()/2;
        std::nth_element(lengths.begin(),mid,lengths.end());
        size=*mid*(mesh.members.size()==1&&mesh.members.front().arc.sweep?.13:.24);
        running=true;
    }
    void restore(bool retain_unchanged=false){
        auto now=wire::prepare(w.workspace_,root,edit.study_id);
        if(now.identity!=edit.identity||!now.initial)throw std::invalid_argument("Unavailable study");
        const auto& d=*now.initial;
        auto next=ui::run_background_task([&]{
            const auto paths=wire::occurrences(w.workspace_,root);
            std::vector<wire::Line> lines;
            std::map<std::string,std::vector<wire::SketchInput>> cache;
            // Legacy studies ignored arcs in mixed sketches. Include them only
            // when the user explicitly selects the sketch for a new mesh.
            std::set<std::pair<unsigned,std::string>> authored;
            for(const auto& section:d.sections)authored.emplace(section.sketch,section.segment);
            for(unsigned index=0;index<d.sketches.size();++index){
                const auto& sk=d.sketches[index];
                if(!cache.contains(sk.occurrence)){
                    const auto src=std::ranges::find(paths,sk.occurrence,&wire::Occurrence::path);
                    if(src==paths.end()||(!sk.occurrence.empty()&&src->document!=sk.document))
                        throw std::invalid_argument("Lost source");
                    cache.emplace(sk.occurrence,wire::sketches(w.workspace_,root,*src));
                }
                const auto& choices=cache.at(sk.occurrence);
                auto it=std::ranges::find(choices,sk.sketch,&wire::SketchInput::id);
                if(it==choices.end())throw std::invalid_argument("Lost sketch");
                for(const auto& line:it->lines)
                    if(!line.arc.sweep||authored.contains({index,line.source.segment}))lines.push_back(line);
            }
            auto result=wire::split(lines,d.connect_crossings);
            auto bound=wire::bindings(lines,result,d.connect_crossings,&d);
            return std::pair{std::move(result),std::move(bound)};
        });
        edit=std::move(now);
        // Reopening the assembly input view may publish a dependency snapshot.
        // Keep a solution only if the entire member binding and all points agree.
        if(retain_unchanged&&data==next.second&&mesh.nodes==next.first.nodes&&mesh.members==next.first.members)return;
        install(std::move(next.first),std::move(next.second));
    }
    void save(wire::Definition d,bool measurement_only=false){
        if(!current())throw std::invalid_argument("Inactive study");
        if(d==data)return;
        if(wire::commit(w.workspace_,edit,d)){
            edit=wire::prepare(w.workspace_,root,edit.study_id);
            data=std::move(d);
            if(!measurement_only)invalidate();
            tree_dirty=true;
            w.refresh_tabs();
        }
    }
    void symbol(kernel::ViewerMesh& out,Tool t,int n,const document::TrussJoint& j)const{
        auto p=displayed(n);
        document::FemCondition c;
        c.id="wire:condition:"+std::to_string(int(t))+":"+std::to_string(n);
        c.name=label(t).toStdString();
        c.placement.x=p.x;c.placement.y=p.y;c.placement.z=p.z;
        if(t==Tool::Support){
            c.kind=Kind::Constraint;c.restrained=j.fixed;
        }else if(t==Tool::Force){
            c.kind=Kind::Force;
            auto [x,y,z]=j.force_N;c.force_N=std::hypot(x,y,z);
            c.placement.rotation_y=std::atan2(std::hypot(x,y),z)*180/std::numbers::pi;
            c.placement.rotation_z=std::atan2(y,x)*180/std::numbers::pi;
        }else{
            c.kind=Kind::Moment;
            auto [x,y,z]=j.rotation.moment_Nmm;c.moment_components_Nm={x/1000.,y/1000.,z/1000.};
        }
        auto glyph=t==Tool::Support?support_glyph(c,j,p,size):document::fem_condition_presentation(c,{},size);
        for(auto& e:glyph.edges)out.edges.push_back(std::move(e));
        for(auto& m:glyph.constraint_markers){
            if(t==Tool::Support&&!any(j.rotation.fixed_rotation)&&j.fixed==std::array{false,false,true})continue;
            if(t==Tool::Support){
                m.position={p.x-size*.5,p.y-size*1.35,p.z};
                m.label.clear();
                for(int k=0;k<3;++k){
                    if(j.fixed[k])m.label+=std::string{"U"}+char('X'+k)+" ";
                    if(j.rotation.fixed_rotation[k])m.label+=std::string{"θ"}+char('X'+k)+" ";
                }
            }
            if(t==Tool::Force){
                const bool kilo=c.force_N>=1000;
                m.label=(number(c.force_N/(kilo?1000.:1.),5)+(kilo?" kN":" N")).toStdString();
                if(j.force_N[0]==0&&j.force_N[1]<0&&j.force_N[2]==0){
                    m.position.x-=.85*size;
                    m.position.y+=.32*size;
                }
            }
            if(t==Tool::Moment){
                m.position={p.x-size*.5,p.y+size*1.7,p.z};
                const auto& v=j.rotation.moment_Nmm;
                const auto k=std::ranges::find_if(v,[](double x){return x!=0;})-v.begin();
                const auto text=std::ranges::count(v,0.)==2
                    ? QString("M%1 = %2").arg(QChar('x'+int(k))).arg(number(v[k],6))
                    : "M "+vector_text(v);
                m.label=(text+" N·mm").toStdString();
            }
            out.constraint_markers.push_back(std::move(m));
        }
    }
    template<class F> static void conditions(const wire::Definition& d,F visit){
        for(int i=0;i<int(d.joints.size());++i){
            const auto& j=d.joints[i];
            if(any(j.fixed)||any(j.rotation.fixed_rotation))visit(Tool::Support,i,j);
            if(j.force_N!=XYZ{})visit(Tool::Force,i,j);
            if(j.rotation.moment_Nmm!=XYZ{})visit(Tool::Moment,i,j);
        }
    }
    static void study_tree(QTreeWidgetItem* top,const wire::Definition& data,unsigned id,bool active){
        top->setText(0,(data.frame?tr("3D frame %1"):tr("Truss %1")).arg(id));
        top->setIcon(0,resource_tree_icon("fem"));
        top->setData(0,Qt::UserRole+3,"wire-fem");
        top->setData(0,Qt::UserRole+4,id);
        top->setData(0,Qt::UserRole+2,top->parent()->data(0,Qt::UserRole+2));
        if(active)top->setBackground(0,QBrush(QColor("#4AD000")));
        const auto add=[&](QTreeWidgetItem* parent,Tool tool,int index,const QString& text,const QString& image){
            auto* row=new QTreeWidgetItem(parent,{text});
            row->setToolTip(0,text);row->setIcon(0,resource_tree_icon(image));
            row->setData(0,Qt::UserRole+3,"wire-fem");
            row->setData(0,Qt::UserRole+4,id);
            row->setData(0,Qt::UserRole+6,index);
            row->setData(0,Qt::UserRole+7,int(tool));
        };
        auto* nodes=new QTreeWidgetItem(top,{tr("Nodes")});
        auto* members=new QTreeWidgetItem(top,{tr("Members")});
        for(auto* group:{nodes,members}){
            group->setData(0,Qt::UserRole+3,"wire-fem");
            group->setData(0,Qt::UserRole+4,id);
        }
        for(int i=0;i<int(data.joints.size());++i)
            add(nodes,Tool::Joint,i,target(false,i)+" · "+joint_name(data,i),icon(Tool::Joint));
        for(int i=0;i<int(data.sections.size());++i){
            const auto& sec=data.sections[i];
            const auto description=sec.profile?QString::fromStdString(data.profiles.at(sec.profile-1).name)+
                "  "+number(sec.profile_deg,7)+"°":"A = "+number(sec.area_mm2)+" mm²";
            const auto thermal=sec.temperature.delta_K!=0?"   ΔT = "+number(sec.temperature.delta_K)+" K":QString{};
            const auto cable=sec.cable_initial_N?" · "+tr("Cable")+"  T₀ = "+number(*sec.cable_initial_N)+" N":QString{};
            add(members,Tool::Section,i,target(true,i)+cable+" · "+description+thermal+(sec.material?" · "+member_material_text(sec):QString{}),sec.profile?"sketch":"properties");
        }
        auto* materials=new QTreeWidgetItem(top,{tr("Materials")});
        materials->setData(0,Qt::UserRole+3,"wire-fem");materials->setData(0,Qt::UserRole+4,id);
        std::map<std::tuple<QString,double,double,double>,std::pair<int,int>> assignments;
        for(int i=0;i<int(data.sections.size());++i){
            const auto& s=data.sections[i];
            const auto rho=s.material?s.material->density_kg_m3:data.gravity.density_kg_m3;
            auto& group=assignments[{member_material_text(s),s.young_MPa,rho,s.material?s.material->shear_MPa:0.}];
            if(!group.second++)group.first=i;
        }
        for(const auto& [key,group]:assignments)
            add(materials,Tool::Material,group.first,std::get<0>(key)+" ("+QString::number(group.second)+")","properties");
        for(int i=0;i<int(data.joints.size());++i)if(const auto kg=data.joints[i].mass_kg)
            add(top,Tool::Mass,i,tr("Point mass")+" · "+target(false,i)+" · "+number(kg)+" kg","point");
        for(int i=0;i<int(data.measurements.size());++i)
            add(top,Tool::Measurement,i,measurement_name(i)+" · "+measurement_reference(data.measurements[i]),"point");
        if(data.gravity.enabled)add(top,Tool::Gravity,0,tr("Gravity")+"   "+number(data.gravity.acceleration_m_s2)+
            " m/s²   ·   "+number(data.gravity.azimuth_deg)+"° / "+number(data.gravity.elevation_deg)+"°",icon(Tool::Force));
        QTreeWidgetItem* zGroup=nullptr;
        const bool planar=std::ranges::all_of(data.joints,[](const auto& j){return j.fixed[2];});
        conditions(data,[&](Tool t,int n,const auto& j){
            auto text=label(t)+" · "+target(false,n);
            auto rowIcon=icon(t);
            if(t==Tool::Support){
                const auto type=support_type(j);
                if(type!=Support::Custom){
                    rowIcon=support_icon(type);
                    text=support_name(type);
                    if(type==Support::Roller)text+=" "+QString(QChar('X'+free_axis(j)));
                    text+=" · "+target(false,n);
                }
            }
            if(t==Tool::Force)text+="  "+vector_text(j.force_N)+" N";
            if(t==Tool::Moment)text+="  "+vector_text(j.rotation.moment_Nmm)+" N·mm";
            if(t==Tool::Support)for(int k=0;k<3;++k){
                if(j.fixed[k])text+=QString(" U%1").arg(QChar('x'+k));
                if(j.rotation.fixed_rotation[k])text+=QString(" θ%1").arg(QChar('x'+k));
            }
            const bool zOnly=planar&&t==Tool::Support&&!j.fixed[0]&&!j.fixed[1]&&!any(j.rotation.fixed_rotation);
            if(zOnly&&!zGroup){
                zGroup=new QTreeWidgetItem(top,{tr("Fix Z at all nodes")});
                zGroup->setData(0,Qt::UserRole+3,"wire-fem");
                zGroup->setData(0,Qt::UserRole+4,id);
            }
            add(zOnly?zGroup:top,t,n,text,rowIcon);
        });
        top->setExpanded(active);
    }
    void focus_tree(Tool tool,int index){
        auto* tree=w.tree_;
        const QSignalBlocker block(tree);
        auto* row=tree->itemFromIndex(study_row);
        if(!row)return;
        const auto focus=[&](QTreeWidgetItem* item){
            if(!item||item->data(0,Qt::UserRole+6)!=index||item->data(0,Qt::UserRole+7)!=int(tool))return false;
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect);
            tree->scrollToItem(item);
            return true;
        };
        if(tool==Tool::Joint||tool==Tool::Section){
            focus(row->child(tool==Tool::Joint?0:1)->child(index));
            return;
        }
        for(int i=2;i<row->childCount();++i){
            auto* item=row->child(i);
            if(focus(item))return;
            for(int j=0;j<item->childCount();++j)if(focus(item->child(j)))return;
        }
    }
    QPersistentModelIndex study_row;
    bool tree_dirty{true};
    kernel::ViewerEdge edge(int i)const{
        const auto& m=mesh.members.at(i);
        kernel::ViewerEdge e;
        e.reference={key(true,i),results()?"fem:region:wire:solved":"fem:region:wire:member",{}};
        if(results()&&stress_colors)e.color=stress_ink.at(i);
        e.overlay=true;
        const double f=factor();
        e.points.push_back(displayed(m.a));
        if(m.arc.sweep){
            const auto* path=f!=0?&response().arc_displacements.at(i):nullptr;
            const int n=path?int(path->size())-1:wire_results::display_steps(m.arc);
            for(int j=1;j<n;++j){
                auto p=wire::on_path(mesh.nodes[m.a],mesh.nodes[m.b],m.arc,double(j)/n);
                if(path)p=kernel::dimension_add(p,kernel::dimension_scale(wire_results::vector(path->at(j)),f));
                e.points.push_back(kernel::dimension_scale(p,1./unit));
            }
        }else if(f!=0&&data.frame&&!response().cables.contains(i)){
            const wire_results::Shape shape(mesh,std::size_t(i),response());
            const auto start=point(m.a),delta=kernel::dimension_sub(point(m.b),start);
            e.points.reserve(25);
            for(int j=1;j<24;++j){
                const auto t=j/24.;
                const auto base=kernel::dimension_add(start,kernel::dimension_scale(delta,t));
                e.points.push_back(kernel::dimension_add(base,kernel::dimension_scale(shape.displacement(t),f/unit)));
            }
        }
        e.points.push_back(displayed(m.b));
        return e;
    }
    void highlight(){
        const bool inspect=(value&&value->inspecting())||measurement;
        std::vector<kernel::ViewerEdge> edges;
        if(profiles){
            for(int i:profiles->picked){
                auto e=edge(i);e.color=profiles->inspecting(i)?"#00BFFF":"#36D814";
                if(const auto axis=profiles->material_axis(i)){
                    // A colored direction marker follows the exact path tangent.
                    const auto& m=mesh.members.at(i);
                    const auto a=mesh.nodes[m.a],b=mesh.nodes[m.b];
                    const auto at=[&](double t){return kernel::dimension_scale(wire::on_path(a,b,m.arc,t),1./unit);};
                    const auto p=at(.5);
                    const auto along=kernel::dimension_sub(at(.51),at(.49));
                    const double len=std::hypot(along.x,along.y,along.z);
                    if(len>0.){
                        const auto u=kernel::dimension_scale(along,1./len);
                        const auto v=std::abs(u.z)<.8?V{-u.y,u.x,0}:V{0,-u.z,u.y};
                        const double h=std::min(size*.27,5.*len);
                        const auto tip=kernel::dimension_add(p,kernel::dimension_scale(u,h));
                        kernel::ViewerEdge marker;
                        marker.overlay=true;
                        marker.color=axis==1?"#ff887b":axis==2?"#83d98b":"#6fc5ff";
                        marker.points={kernel::dimension_add(p,kernel::dimension_scale(v,h*.5)),tip,
                                       kernel::dimension_add(p,kernel::dimension_scale(v,-h*.5))};
                        edges.push_back(std::move(marker));
                    }
                }
                edges.push_back(std::move(e));
            }
        }else if(member>=0){
            auto e=edge(member);e.color=inspect?"#00BFFF":"#36D814";edges.push_back(std::move(e));
        }
        if(node>=0&&inspect){
            auto p=point(node);
            for(int k=0;k<3;++k){
                auto a=p,b=p;const double r=.18*size;
                if(!k){a.x-=r;b.x+=r;}else if(k==1){a.y-=r;b.y+=r;}else{a.z-=r;b.z+=r;}
                kernel::ViewerEdge e;e.points={a,b};e.color="#00BFFF";e.overlay=true;edges.push_back(std::move(e));
            }
        }
        w.viewer_->set_transient_edges(std::move(edges));
        w.viewer_->set_transient_points(node>=0?std::vector{displayed(node)}:std::vector<V>{});
    }
    V location(const Measurement& p)const{
        if(!p.member)return mesh.nodes.at(p.index);
        const auto& m=mesh.members.at(p.index);
        return wire::on_path(mesh.nodes[m.a],mesh.nodes[m.b],m.arc,p.fraction);
    }
    V measured_position(const Measurement& p)const{
        auto q=location(p);
        if(factor()!=0)q=kernel::dimension_add(q,kernel::dimension_scale(wire_results::sample(mesh,response(),p),factor()));
        return kernel::dimension_scale(q,1./unit);
    }
    QString measured_label(int i)const{
        const auto& p=data.measurements.at(i);
        auto text=measurement_name(i);
        if(solved&&(!load_player||load_player->response())){
            const auto u=wire_results::sample(mesh,response(),p);
            text+="   U = "+vector_text({u.x,u.y,u.z})+" mm   |U| = "+number(std::hypot(u.x,u.y,u.z),6)+" mm";
        }
        return text;
    }
    void measure(int index=-1){
        if(w.properties_dialog_)return;
        measurement=new MemberPointDialog(&w,index);
        measurement->preview=[this](std::optional<Measurement> p,bool inspect){
            member=p&&p->member&&inspect?int(p->index):-1;node=p&&!p->member&&inspect?int(p->index):-1;
            highlight();
            if(p)w.viewer_->set_transient_points({measured_position(*p)});
        };
        measurement->commit=[this,index](std::optional<Measurement> p){
            auto next=data;
            if(index<0)next.measurements.push_back(p.value());
            else if(p)next.measurements.at(index)=*p;
            else next.measurements.erase(next.measurements.begin()+index);
            save(std::move(next),true);
        };
        node=member=-1;
        attach(measurement);draw();
        if(index>=0)measurement->pick(data.measurements.at(index));
    }
    void select_measurement(int i,bool inspect){
        if(i<0||i>=int(data.measurements.size()))return;
        if(inspect){measure(i);return;}
        node=member=-1;
        focus_tree(Tool::Measurement,i);highlight();
        w.viewer_->set_transient_points({measured_position(data.measurements.at(i))});
        w.state_->setText(measured_label(i)+" · "+measurement_reference(data.measurements.at(i)));
    }
    void gravity_arrow(kernel::ViewerMesh& out,const document::MemberGravity& g)const{
        if(!g.enabled||mesh.nodes.empty())return;
        auto p=point(0);
        for(std::size_t i=1;i<mesh.nodes.size();++i){
            const auto v=point(i);
            p.x=std::min(p.x,v.x);p.y=std::max(p.y,v.y);p.z=std::max(p.z,v.z);
        }
        document::FemCondition c;
        c.id="wire:gravity";c.kind=Kind::Force;c.force_N=g.acceleration_m_s2;
        c.placement.x=p.x;c.placement.y=p.y+1.6*size;c.placement.z=p.z;
        c.placement.rotation_y=90.-g.elevation_deg;
        c.placement.rotation_z=std::remainder(g.azimuth_deg,360.);
        auto glyph=document::fem_condition_presentation(c,{},1.35*size);
        for(auto& e:glyph.edges)out.edges.push_back(std::move(e));
        for(auto& marker:glyph.constraint_markers){
            marker.label=("g = "+number(g.acceleration_m_s2,7)+" m/s²").toStdString();
            out.constraint_markers.push_back(std::move(marker));
        }
    }
    void draw(bool fit=false,const wire::Definition* preview=nullptr,
              const document::MemberGravity* gravity_preview=nullptr){
        kernel::ViewerMesh out;
        const bool comparison=vibration()?vibration()->original():results()&&deformed&&original;
        const bool labels=!load_player||load_player->labels();
        out.edges.reserve(mesh.members.size()*(comparison?2:1));
        if(comparison)for(const auto& m:mesh.members){
            auto& e=out.edges.emplace_back();
            e.reference={"wire:original","fem:region:wire:original",{}};
            const int n=wire_results::display_steps(m.arc);
            for(int j=0;j<=n;++j)
                e.points.push_back(kernel::dimension_scale(wire::on_path(mesh.nodes[m.a],mesh.nodes[m.b],m.arc,double(j)/n),1./unit));
            e.overlay=true;
        }
        if(auto* active=vibration()){
            active->append(out,unit);
            conditions(data,[&](Tool t,int n,const auto& j){
                if(t==Tool::Support&&j.visible)symbol(out,t,n,j);
            });
            w.viewer_->set_transient_context_mesh(std::move(out));
            w.viewer_->set_result_markers({});
            w.viewer_->set_triangle_scalar_field({},active->legend(),0.,active->legend_max());
            w.viewer_->set_result_caption(active->caption());
            return;
        }
        for(int i=0;i<int(mesh.members.size());++i){
            auto& e=out.edges.emplace_back(edge(i));
            if(results()&&labels){
                const auto center=e.points.size()==2?
                    kernel::dimension_scale(kernel::dimension_add(e.points.front(),e.points.back()),.5):
                    e.points[e.points.size()/2];
                out.constraint_markers.push_back({center,axial_sign(response().axial_N[i]),
                    {"wire:sign:"+std::to_string(i),"fem:wire-sign",{}},{}});
            }
        }
        if((profiles||show_profiles)&&!(results()&&deformed)){
            const auto& d=preview?*preview:data;
            if(!d.profiles.empty())for(int i=0;i<int(mesh.members.size());++i){
                const auto& m=mesh.members[i];
                if(!d.sections[i].profile)continue;
                const auto center=wire::on_path(mesh.nodes[m.a],mesh.nodes[m.b],m.arc,.5);
                section_wire(out,d,i,point(m.a),point(m.b),kernel::dimension_scale(center,1./unit),unit);
            }
        }
        for(int i=0;i<int(mesh.nodes.size());++i)
            out.points.push_back({displayed(i),{key(false,i),"fem:region:joint",{}},labels?std::to_string(i+1):std::string{}});
        const auto& input=preview?*preview:(load_player&&results()?load_player->loads():data);
        conditions(input,[&](Tool t,int n,const auto& j){if(j.visible)symbol(out,t,n,j);});
        gravity_arrow(out,gravity_preview?*gravity_preview:input.gravity);
        std::vector<viewer::MeshView::ResultMarker> markers;
        if(!profiles&&!value&&!measurement)for(int i=0;i<int(data.measurements.size());++i){
            const auto p=measured_position(data.measurements[i]);
            out.points.push_back({p,{"wire:measurement:"+std::to_string(i),"fem:region:measurement",{}},
                                  results()?std::string{}:measurement_name(i).toStdString()});
            if(results())markers.push_back({p,{},measured_label(i)});
        }
        if(playing)w.viewer_->set_transient_context_mesh(std::move(out));
        else{
            w.viewer_->set_mesh(std::move(out),fit);
            highlight();
        }
        w.viewer_->set_result_markers(std::move(markers));
        QString caption;
        if(results()){
            caption=labels?tr("+ Tension    − Compression    0 Axial force ≈ 0"):load_player->forces();
            if(!response().cables.empty()){
                const auto slack=std::ranges::count_if(response().cables,[&](const auto& pair){
                    return response().axial_N.at(pair.first)==0.;
                });
                caption=tr("Cables %1 · Slack %2").arg(response().cables.size()).arg(slack)+"      "+caption;
            }
            if(load_player)caption+="      "+tr("Linear statics")+"   t = "+number(load_player->time(),6)+" s   ×"+number(factor(),5);
            else if(deformed)caption+="      "+tr("Deformation ×%1 · static result").arg(number(factor(),5));
        }
        if(results()&&stress_colors)
            w.viewer_->set_triangle_scalar_field({},tr("Axial stress |N/A| [MPa]"),0,peak_axial_MPa);
        else w.viewer_->set_triangle_scalar_field({});
        w.viewer_->set_result_caption(caption);
    }
    void select(bool bar,int i,std::optional<Tool> symbol={}){
        focus_tree(symbol.value_or(bar?Tool::Section:Tool::Joint),i);
        if(symbol&&*symbol!=Tool::Mass)w.viewer_->confirm_container("wire:condition:"+std::to_string(int(*symbol))+":"+std::to_string(i));
        else w.viewer_->clear_selection();
        member=bar?i:-1;node=bar?-1:i;
        QString info=target(bar,i);
        if(!bar){
            info+=" · "+joint_name(data,i);
            if(data.joints[i].mass_kg)info+=" · "+number(data.joints[i].mass_kg)+" kg";
        }
        if(bar){
            const auto& sec=data.sections.at(i);
            info+="   "+member_material_text(sec)+"   ρ = "+number(sec.material?sec.material->density_kg_m3:data.gravity.density_kg_m3,7)+" kg/m³";
            if(sec.profile)info+="   "+QString::fromStdString(data.profiles.at(sec.profile-1).name)+"  "+number(sec.profile_deg,7)+"°";
            if(sec.temperature.expansion_per_K!=0)info+="   ΔT = "+number(sec.temperature.delta_K)+" K   α = "+
                number(sec.temperature.expansion_per_K*1.e6)+" × 10⁻⁶/K";
            if(sec.cable_initial_N){
                info+="   "+(solved?(response().axial_N.at(i)>0.?tr("Taut cable"):tr("Slack cable")):tr("Cable"));
                info+="   T₀ = "+number(*sec.cable_initial_N)+" N";
            }
            if(solved&&mesh.members.at(i).arc.sweep)info+="   "+tr("At mid-arc");
            if(solved)info+="   "+member_result(response().axial_N.at(i),sec.area_mm2);
            info+="   A = "+number(sec.area_mm2)+" mm²   E = "+number(sec.young_MPa)+" MPa";
            if(solved){
                if(data.frame&&!sec.cable_initial_N){
                    const auto& m=response().end_moment_Nmm.at(i);
                    info+="   M1 = "+vector_text(m[0])+"   M2 = "+vector_text(m[1])+" N·mm";
                }
            }
        }else if(solved){
            info+="   U = "+vector_text(response().displacement_mm.at(i))+" mm   R = "+vector_text(response().reaction_N.at(i))+" N";
            if(!hinged(data,i))info+="   θ = "+vector_text(response().rotation_rad.at(i))+" rad   RM = "+vector_text(response().reaction_Nmm.at(i))+" N·mm";
        }else{
            const auto& j=data.joints.at(i);
            info+="   F = "+vector_text(j.force_N)+" N";
            if(data.frame)info+="   M = "+vector_text(j.rotation.moment_Nmm)+" N·mm";
        }
        highlight();w.state_->setText(info);
    }

    void contract(){
        using K=viewer::CandidateKind;
        auto& view=*w.viewer_;
        view.clear_selection();
        view.set_original_container_selection(false);
        if(sources){
            view.set_selection_contract({K::Edge,K::SketchSegment,K::Face,K::Container,K::Occurrence});
            view.set_candidate_filter([](const auto& c){return !c.owner_id.starts_with("wire:condition:");});
            return;
        }
        if(measurement){
            view.set_selection_contract({K::Vertex,K::Edge});
            view.set_candidate_filter([](const auto& c){
                return c.owner_id.starts_with("wire:node:")||c.owner_id.starts_with("wire:member:");
            });return;
        }
        if(profiles&&profiles->choosing()){
            view.set_selection_contract({K::Occurrence,K::Face,K::Container,K::Edge});
            view.set_candidate_filter([](const auto& c){return !c.instance_path.empty();});return;
        }
        if(profiles)view.set_selection_contract({K::Edge});
        else if(value)view.set_selection_contract({value->tool==Tool::Section?K::Edge:K::Vertex});
        else view.set_selection_contract({K::Vertex,K::Edge,K::Container,K::SketchConstraint});
        view.set_candidate_filter([editing=bool(value||profiles)](const auto& c){
            if(!editing&&(c.owner_id=="wire:gravity"||c.owner_id.starts_with("wire:measurement:")||c.owner_id.starts_with("wire:condition:")||c.owner_id.starts_with("wire:sign:")))return true;
            return c.owner_id.starts_with("wire:node:")||c.owner_id.starts_with("wire:member:")||c.owner_id.starts_with("wire:profile:");
        });
    }
    void present(bool fit){
        if(tree_dirty||!study_row.isValid())WireFemWorkspace::populate(w);
        rebuild();contract();draw(fit);
        w.undo_action_->setEnabled(workspace::can_step_document_history(w.workspace_,root,workspace::HistoryDirection::Undo));
        w.redo_action_->setEnabled(workspace::can_step_document_history(w.workspace_,root,workspace::HistoryDirection::Redo));
        w.state_->setText(tr("%1 nodes, %2 members. Pick a node or member, then choose a command.")
                          .arg(mesh.nodes.size()).arg(mesh.members.size()));
    }
    void attach(QDialog* dialog){
        const bool entering=!running;
        w.properties_dialog_=dialog;
        QObject::connect(dialog,&QDialog::finished,&w,[self=shared_from_this(),dialog,entering](int){
            auto& w=self->w;
            if(w.properties_dialog_==dialog)w.properties_dialog_=nullptr;
            if(!w.wire_fem_||w.wire_fem_->state_!=self)return;
            const bool creating=self->sources==dialog;
            self->value=nullptr;self->sources=nullptr;self->profiles=nullptr;self->measurement=nullptr;self->gravity_dialog=nullptr;
            if(creating)w.viewer_->set_transient_context_mesh({});
            if(!self->current()||!self->running){WireFemWorkspace::leave(w,true);return;}
            if(entering)self->enter();
            else self->present(false);
        });
        rebuild();contract();dialog->show();
    }
    void enter(){
        w.active_application_=AssemblyWorkspaceWindow::ApplicationMode::Fem;
        w.document_application_modes_[root]=w.active_application_;
        w.assembly_fem_ids_.erase(root);
        w.refresh_tabs();
        present(true);
    }
    void open_sources(){
        if(running){
            // Picking sketches needs the original Part/Assembly view, including
            // occurrences that were not part of the previous analysis mesh.
            QScopedValueRollback<bool> input(showing_input,true);
            w.preserve_view_on_refresh_=true;
            w.refresh_scene();
            if(wire::prepare(w.workspace_,root,edit.study_id).generation!=edit.generation)restore(true);
        }
        sources=new Sources(w.workspace_,root,*w.viewer_,unit,&w,edit.initial?&*edit.initial:nullptr,
                            !running&&edit.initial.has_value(),
                            std::ranges::any_of(mesh.members,[](const auto& m){return m.arc.sweep!=0.;}));
        sources->accept_mesh=[this](wire::Mesh m,wire::Definition d){
            save(d);
            install(std::move(m),std::move(d));
        };
        sources->accept_mode=[this](bool frame,double j){
            if(data.frame==frame)return;
            auto next=data;
            set_frame_mode(next,frame,j);
            save(std::move(next));
        };
        attach(sources);
    }
    void edit_gravity(){
        if(w.properties_dialog_)return;
        gravity_dialog=new MemberGravityDialog(mesh,data,&w);
        gravity_dialog->preview=[this](const auto& g){draw(false,nullptr,&g);};
        gravity_dialog->commit=[this](const auto& g){
            if(data.gravity==g)return;
            auto next=data;next.gravity=g;save(std::move(next));
        };
        attach(gravity_dialog);
    }
    std::set<int> material_group(int first)const{
        const auto& source=data.sections.at(first);
        std::set<int> ids;
        for(int i=0;i<int(data.sections.size());++i){
            const auto& s=data.sections[i];
            if(s.material==source.material&&s.young_MPa==source.young_MPa)ids.insert(i);
        }
        return ids;
    }
    void assign_material(std::set<int> selection){
        if(w.properties_dialog_)return;
        profiles=new MemberAssignment(&w,data,false,{},nullptr,true);
        profiles->part_material=[this](const document::TrussSketch& sk){
            const auto paths=wire::occurrences(w.workspace_,root);
            const auto it=std::ranges::find(paths,sk.occurrence,&wire::Occurrence::path);
            if(it==paths.end()||(!sk.occurrence.empty()&&it->document!=sk.document))
                throw std::invalid_argument("Lost source");
            const auto choices=wire::sketches(w.workspace_,root,*it);
            const auto sketch=std::ranges::find(choices,sk.sketch,&wire::SketchInput::id);
            if(sketch==choices.end())throw std::invalid_argument("Lost sketch");
            return sketch->materials;
        };
        profiles->browse=[this]{
            const auto& settings=w.application_settings_;
            QPointer<MemberAssignment> dialog=profiles;
            const auto path=open_file(dialog,settings.text("file.select_material","Vybrat materiál"),
                settings.resolved_paths.value("Materials"),settings.text("file.filter.material","Materiál ZIMA-CAD (*.matz)"),settings.translations);
            if(dialog&&dialog==profiles)dialog->load_material(path);
        };
        profiles->commit=[this](wire::Definition d){if(data!=d)save(std::move(d));};
        profiles->preview=[this](const auto&){highlight();};
        attach(profiles);
        draw();
        profiles->begin_material(std::move(selection));
    }
    void assign(bool thermal=false,bool cable=false){
        if(w.properties_dialog_)return;
        const auto available=(thermal||cable)?std::vector<wire::Occurrence>{}:wire::occurrences(w.workspace_,root);
        profiles=new MemberAssignment(&w,data,thermal,available,cable?&mesh:nullptr);
        profiles->switch_view=[this](bool choose){
            if(choose){
                QScopedValueRollback<bool> input(showing_input,true);
                w.preserve_view_on_refresh_=true;w.refresh_scene();
            }
            contract();
        };
        profiles->choose_part=[this,available](const std::string& path){
            if(!profiles||!profiles->choosing()||path.empty())return;
            try{
                const auto source=std::ranges::find(available,path,&wire::Occurrence::path);
                if(source==available.end())return;
                const auto instance=assembly::InstancePath::decode(path);
                const auto address=w.workspace_.resolve_occurrence(root,instance);
                if(!address||address->source_document_id!=source->document)return;
                const auto frames=w.workspace_.occurrence_placements(root,instance);
                const auto* open=w.workspace_.open_part(source->document);
                std::optional<document::PartDocument> owned;
                const auto* part=open?&open->session.document():nullptr;
                if(!part){
                    const auto file=w.workspace_.occurrence_source_file(root,instance);
                    if(!file)throw std::invalid_argument("Unavailable component");
                    part=w.workspace_.cached_part_source_document(*file,source->document);
                    if(!part){
                        std::vector<kernel::BodyResult> boundaries;
                        owned=workspace::read_family_part(&w.workspace_,*file,source->document,boundaries);
                        part=&*owned;
                    }
                }
                if(part->document_id!=source->document)throw std::invalid_argument("Changed component");
                const sketcher::Sketch* sketch=nullptr;
                auto profile=document::read_member_profile(*part,source->name,&sketch);
                std::optional<double> angle;
                if(!profiles->picked.empty()){
                    using namespace kernel;
                    const auto& m=mesh.members.at(*profiles->picked.begin());
                    const auto axis=dimension_unit(dimension_sub(mesh.nodes[m.b],mesh.nodes[m.a]));
                    const auto& body=part->body_history.bodies().front().scope;
                    const auto point=[&](double u,double v){
                        auto p=annotation_frame(body.translation(),body.rotation_degrees()).world(sketch->world_point(u,v));
                        for(auto f=frames.rbegin();f!=frames.rend();++f)
                            p=annotation_frame(f->translation,f->rotation_degrees).world(p);
                        return p;
                    };
                    const auto u=dimension_unit(dimension_sub(point(1,0),point(0,0)));
                    const auto v=dimension_unit(dimension_sub(point(0,1),point(0,0)));
                    const double alignment=dimension_dot(axis,dimension_cross(u,v));
                    // Use the first target's basis only for a normal section.
                    // Otherwise retain manual alignment, as in library import.
                    if(std::abs(alignment)>1.-1.e-9){
                        auto y=dimension_cross({0,0,1},axis);
                        y=dimension_unit(dimension_dot(y,y)>1.e-20?y:dimension_cross(axis,{1,0,0}));
                        angle=std::atan2(dimension_dot(u,dimension_cross(axis,y)),dimension_dot(u,y))*180/std::numbers::pi;
                        if(alignment<0){
                            for(auto& loop:profile.loops)for(auto& pt:loop){
                                pt.z=-pt.z;pt.cz=-pt.cz;pt.sweep=-pt.sweep;
                            }
                            profile.principal_deg=-profile.principal_deg;
                        }
                    }
                }
                profiles->from_assembly(std::move(profile),angle);
            }catch(const std::exception&){
                profiles->show_submission_error(tr("Select a Part whose first body starts with a closed sketch of lines and circular arcs."));
            }
        };
        profiles->preview=[this](const wire::Definition& draft){draw(false,&draft);};
        profiles->commit=[this,thermal,cable](wire::Definition d){save(std::move(d));if(!thermal&&!cable)show_profiles=true;};
        profiles->browse=[this]{
            auto* picker=ComponentFileDialog::source_picker(w.application_settings_,
                QString::fromStdString(document::path_to_utf8(w.working_directory_)),&w,tr("Choose profile…"),
                [this](const QString& path){return w.file_manager_native_parameters(path);});
            profiles->hide();w.properties_dialog_=picker;
            QObject::connect(picker,&QDialog::finished,&w,[self=shared_from_this(),picker](int accepted){
                auto& w=self->w;
                if(w.properties_dialog_==picker)w.properties_dialog_=nullptr;
                if(!self->profiles)return;
                if(!self->current()||!w.wire_fem_||w.wire_fem_->state_!=self){self->profiles->reject();return;}
                w.properties_dialog_=self->profiles;self->profiles->show();self->profiles->raise();
                if(accepted)self->profiles->load(picker->selected_file());
            });
            picker->show();
        };
        attach(profiles);
        if(member>=0)profiles->toggle(member);
        else draw();
    }
    void command(Tool tool){
        if(w.properties_dialog_||(tool==Tool::Moment&&!data.frame))return;
        value=new EditValue(&w,tool,data);
        value->preview=[this](const std::optional<wire::Definition>& d){
            node=value->tool==Tool::Section?-1:value->index;
            member=value->tool==Tool::Section?value->index:-1;
            if(value->tool==Tool::Section)highlight();
            else draw(false,d?&*d:nullptr);
        };
        value->commit=[this](wire::Definition d){save(std::move(d));};
        const auto initial=tool==Tool::Section?member:node;
        attach(value);
        if(solved&&tool==Tool::Section)draw();
        value->pick(initial);
        w.state_->setText(tool==Tool::Section?tr("Pick a member in the 3D view."):tr("Pick a node in the 3D view."));
    }
    std::filesystem::path video_path()const{
        const auto* part=w.workspace_.open_part(root);
        const auto* assembly=w.workspace_.open_assembly(root);
        auto file=part?part->path:assembly->path;
        if(file.empty())file=w.working_directory_/std::filesystem::u8path(part?
            part->session.document().name:assembly->session.document().name);
        return file;
    }
    template<class Player> void connect_video(Player* target){
        target->export_video=[this](double duration,const auto& seek,const auto& progress)->QString{
            auto file=video_path();
            file.replace_extension(".mp4");
            const auto path=save_file(&w,tr("Save video"),QString::fromStdString(document::path_to_utf8(file)),
                tr("MP4 video (*.mp4)"),"mp4",w.application_settings_.translations);
            if(path.isEmpty())return {};
            ui::OperationActivity::InputBlock input;
            write_fem_video(path,duration,[&](double phase){
                seek(phase);return w.viewer_->grabFramebuffer();
            },progress);
            return tr("Video saved: %1").arg(path);
        };
    }
    void play_modes(bool forced=false){
        if(w.properties_dialog_)return;
        const bool fixed_mass=data.gravity.enabled||std::ranges::any_of(data.sections,[](const auto& s){return bool(s.material);})||
            std::ranges::any_of(data.joints,[](const auto& j){return j.mass_kg>0.;});
        if(fixed_mass)mode_settings.density=data.gravity.density_kg_m3;
        try{
            if(forced){
                if(!harmonics)harmonics=ui::run_background_task([this]{return wire::harmonic_basis(mesh,data,mode_settings.density);});
                auto initial=harmonic_settings;
                if(initial.frequency<0.)initial.density=mode_settings.density;
                harmonic_player=new WireHarmonicPlayer(&w,*harmonics,mesh,data,initial,fixed_mass);
                harmonic_player->commit=[this](const WireHarmonicSettings& settings){harmonic_settings=settings;};
            }else{
                if(!modes){
                    if(harmonics){
                        modes.emplace();
                        modes->mesh=harmonics->mesh;
                        modes->density_kg_m3=harmonics->density_kg_m3;
                        modes->mass_kg=harmonics->mass_kg;
                        const auto& all=harmonics->modes;
                        modes->modes.assign(all.begin(),all.begin()+std::min<std::size_t>(6,all.size()));
                    }else modes=ui::run_background_task([this]{return wire::natural_modes(mesh,data,mode_settings.density);});
                }
                mode_player=new WireModePlayer(&w,*modes,mode_settings,fixed_mass);
                mode_player->commit=[this](const WireModeSettings& settings){mode_settings=settings;};
            }
        }catch(const std::domain_error&){
            w.state_->setText(tr("Check the supports. The structure must be stable and able to vibrate."));
            return;
        }catch(const std::exception&){
            w.state_->setText(tr("Could not verify the natural frequencies. Check the sections and supports."));
            return;
        }
        const auto camera=w.viewer_->camera_state();
        auto* active=vibration();
        member=node=-1;
        playing=true;
        highlight();w.viewer_->set_mesh({},false);
        active->preview=[this]{draw();};
        connect_video(active);
        QObject::connect(active,&QDialog::finished,&w,[self=shared_from_this(),camera](int result){
            self->playing=false;self->mode_player=nullptr;self->harmonic_player=nullptr;
            self->w.viewer_->set_transient_context_mesh({});
            if(result==QDialog::Rejected)self->w.viewer_->set_camera_state(camera);
        });
        attach(active);
        auto* view=w.viewer_;
        const int offset=std::max(0,view->height()-active->height()-48);
        active->move(12,view->mapTo(&w,QPoint(0,offset)).y());
        w.state_->setText(forced?tr("Forced vibration"):tr("Natural frequencies"));
        active->preview();
    }
    void play_loads(){
        if(!solved||w.properties_dialog_||!wire_results::ForceGroups::make(mesh,data,-1))return;
        const bool display=deformed,colors=stress_colors;
        const auto camera=w.viewer_->camera_state();
        load_player=new WireLoadPlayer(&w,mesh,data,load_settings);
        member=node=-1;
        deformed=playing=stress_colors=true;
        highlight();w.viewer_->set_mesh({},false);
        load_player->preview=[this]{
            if(results())prepare_stress_colors();
            draw();
        };
        load_player->commit=[this](const WireLoadSettings& settings){load_settings=settings;};
        connect_video(load_player.data());
        QObject::connect(load_player,&QDialog::finished,&w,[self=shared_from_this(),display,colors,camera](int result){
            self->playing=false;self->load_player=nullptr;
            self->deformed=display;self->stress_colors=colors;
            self->stress_ink.clear();
            if(colors&&self->solved)self->prepare_stress_colors();
            self->w.viewer_->set_transient_context_mesh({});
            if(result==QDialog::Rejected)self->w.viewer_->set_camera_state(camera);
        });
        attach(load_player);
        auto* view=w.viewer_;
        // Cover the inactive tree first and leave the right-hand stress scale visible.
        load_player->move(12,view->mapTo(&w,QPoint(0,view->height()-load_player->height()-12)).y());
        w.state_->setText(tr("Linear statics")+" · "+tr("Load history"));
        load_player->preview();
    }
    void play(){
        if(!solved)return;
        const auto initialScale=scale;
        const bool initialDisplay=deformed;
        const auto camera=w.viewer_->camera_state();
        node=member=-1;
        deformed=true;playing=true;
        highlight();
        // Only the static pose needs a picking index. Playback reuses the
        // solved vectors through the presentation-only overlay channel.
        w.viewer_->set_mesh({},false);
        const auto preview=[this](double mag,double phase){
            scale=mag;fraction=phase;
            if(playing)draw();
        };
        auto confirm=[this](double mag,double rate){scale=mag;speed=rate;};
        auto video=[this](double duration){
            return export_deformation_video(&w,player,video_path(),w.application_settings_.translations,duration,
                fraction,[this]{draw();},[this]{return w.viewer_->grabFramebuffer();});
        };
        player=new FemDeformationSettingsDialog(scale,speed,suggested,.5,preview,confirm,video,&w);
        QObject::connect(player,&QDialog::finished,&w,[self=shared_from_this(),initialDisplay,initialScale,camera](int result){
            self->playing=false;self->player=nullptr;self->fraction=1;
            auto& view=*self->w.viewer_;
            view.set_transient_context_mesh({});
            if(result==QDialog::Rejected){
                self->scale=initialScale;self->deformed=initialDisplay;view.set_camera_state(camera);
            }else if(self->scale!=initialScale){
                std::vector<V> bounds;
                for(int i=0;i<int(self->mesh.members.size());++i){
                    auto curve=self->edge(i);
                    bounds.insert(bounds.end(),curve.points.begin(),curve.points.end());
                }
                for(int i=0;i<int(self->mesh.nodes.size());++i)bounds.push_back(self->point(i));
                view.fit_points(bounds);
            }
        });
        attach(player);player->set_anchor(w.viewer_);
    }
    void calculate(){
        try{
            member=node=-1;
            w.viewer_->clear_selection();
            solved=ui::run_background_task([this]{return wire_results::solve_study(mesh,data);});
            if(stress_colors)prepare_stress_colors();
            else stress_ink.clear();
            suggested=scale=wire_results::fit_scale(mesh,*solved);fraction=1;
            draw();rebuild();
            w.state_->setText(tr("Click a member for axial force and stress, or a node for displacement and reaction."));
        }catch(const std::exception&){
            invalidate();draw();rebuild();
            QStringList free;
            for(int axis=0;axis<3;++axis)if(std::ranges::none_of(data.joints,[&](const auto& j){return j.fixed[axis];}))
                free.append(QString(QChar('X'+axis)));
            if(!free.isEmpty())w.state_->setText(tr("Unstable model. No support restrains translation along %1.").arg(free.join(", ")));
            else if(wire::has_cables(data))w.state_->setText(tr("No stable cable equilibrium found. Check the supports, loads and initial tension."));
            else w.state_->setText(data.frame?tr("Unstable frame. Check translational and rotational restraints."):
                tr("Unstable truss. Check restraints in all three directions."));
        }
    }
};

bool WireFemWorkspace::active(AssemblyWorkspaceWindow& w){
    return w.wire_fem_&&w.wire_fem_->state_->running&&w.wire_fem_->state_->current()&&
        w.active_application_==AssemblyWorkspaceWindow::ApplicationMode::Fem;
}
void WireFemWorkspace::populate(AssemblyWorkspaceWindow& w){
    const auto root=w.workspace_.displayed_document_id();
    auto* part=w.workspace_.open_part(root);
    auto* assembly=w.workspace_.open_assembly(root);
    if(!part&&!assembly)return;
    const auto& studies=part?part->session.document().sketch_trusses:assembly->session.document().sketch_trusses;
    auto* state=active(w)?w.wire_fem_->state_.get():nullptr;
    auto* tree=w.tree_;
    const QSignalBlocker block(tree);
    auto* groups=model_tree_simulations(tree);
    for(int i=0;groups&&i<groups->childCount();++i){
        auto* group=groups->child(i);
        const auto role=group->data(0,Qt::UserRole+3);
        if(role!="part-fem-group"&&role!="assembly-fem-group")continue;
        // Only member studies belong to this controller. Keep solid studies,
        // model history and all other application branches attached.
        std::map<unsigned,QTreeWidgetItem*> existing;
        for(int j=group->childCount()-1;j>=0;--j){
            auto* row=group->child(j);
            if(row->data(0,Qt::UserRole+3)!="wire-fem")continue;
            const auto id=row->data(0,Qt::UserRole+4).toUInt();
            if(!studies.contains(id))delete row;
            else existing.emplace(id,row);
        }
        for(const auto& [id,data]:studies){
            const bool current=state&&id==state->edit.study_id;
            auto* row=existing.contains(id)?existing.at(id):new QTreeWidgetItem(group);
            if(!current&&row->childCount()){
                row->setBackground(0,QBrush{});
                continue;
            }
            const bool expanded=row->isExpanded();
            std::vector<bool> open;
            for(int j=0;j<row->childCount();++j)open.push_back(row->child(j)->isExpanded());
            qDeleteAll(row->takeChildren());
            State::study_tree(row,current?state->data:data,id,current);
            if(expanded)row->setExpanded(true);
            for(int j=0;j<std::min(2,int(open.size()));++j)row->child(j)->setExpanded(open[j]);
            if(current){
                groups->setExpanded(true);
                group->setExpanded(true);
                state->study_row=tree->indexFromItem(row);
                state->tree_dirty=false;
            }
        }
        return;
    }
}
void WireFemWorkspace::start(AssemblyWorkspaceWindow& w,unsigned study_id){
    if(w.properties_dialog_||w.tree_edit_dialog_||w.section_dialog_||!w.active_sketch_id_.empty()||w.workspace_.size()==0||
            w.workspace_.active_document_id()!=w.workspace_.displayed_document_id())return;
    if(w.wire_fem_){
        if(!active(w)||w.wire_fem_->state_->edit.study_id==study_id)return;
        leave(w,!study_id);
    }
    if(auto* p=w.workspace_.open_part(w.workspace_.active_document_id());p&&!p->session.document().body_history.active_body_id().empty())w.activate_body({});
    try{
        auto state=std::make_shared<State>(w,study_id);
        if(study_id&&!state->edit.initial)return;
        auto controller=std::make_shared<WireFemWorkspace>();
        controller->state_=state;w.wire_fem_=controller;
        if(!state->edit.initial)state->open_sources();
        else{
            try{state->restore();state->enter();}
            catch(const std::exception&){
                w.refresh_scene();
                state->open_sources();
            }
        }
    }catch(const std::exception&){
        leave(w,true);
        w.state_->setText(tr("The selected source is unavailable. Check its placement and units."));
    }
}
void WireFemWorkspace::leave(AssemblyWorkspaceWindow& w,bool restore){
    if(!w.wire_fem_)return;
    auto s=w.wire_fem_->state_;w.wire_fem_.reset();
    if(s->sources||s->value||s->player||s->load_player||s->vibration()||s->profiles||s->measurement||s->gravity_dialog)if(w.properties_dialog_)w.properties_dialog_->reject();
    auto& view=*w.viewer_;
    view.set_transient_edges({});view.set_transient_points({});view.set_transient_context_mesh({});view.set_result_caption({});view.set_triangle_scalar_field({});view.set_result_markers({});
    view.set_selection_contract({});view.set_candidate_filter({});view.clear_selection();
    if(restore&&s->current()){
        w.preserve_view_on_refresh_=true;
        w.refresh_scene();
        s->rebuild();
    }
}
bool WireFemWorkspace::scene(AssemblyWorkspaceWindow& w){
    if(!w.wire_fem_)return false;
    auto s=w.wire_fem_->state_;
    if(!s->current()){leave(w,false);return false;}
    if(!s->running||s->showing_input)return false;
    if(s->playing)return true;
    if(!active(w)){leave(w,false);return false;}
    try{
        const auto current=wire::prepare(w.workspace_,s->root,s->edit.study_id);
        if(!current.initial||current.identity!=s->edit.identity){leave(w,false);return false;}
        if(current.generation!=s->edit.generation){
            if(w.properties_dialog_)w.properties_dialog_->reject();
            s->restore();w.refresh_tabs();
        }
        s->present(false);return true;
    }catch(const std::exception&){
        leave(w,false);
        w.state_->setText(tr("Some sketch references changed. Check the selection and reassign the loads. Cancel keeps the saved inputs."));
        return false;
    }
}
bool WireFemWorkspace::confirm(AssemblyWorkspaceWindow& w,const viewer::ViewerCandidate& c,bool inspect){
    if(!w.wire_fem_)return false;
    auto s=w.wire_fem_->state_;
    if(!s->current())return false;
    if(s->sources){if(!inspect)s->sources->pick(c);return true;}
    if(s->profiles&&s->profiles->choosing()){
        if(!inspect)s->profiles->choose_part(c.instance_path);
        return true;
    }
    if(!s->running)return true;
    if(c.owner_id.starts_with("wire:condition:")){
        if(w.properties_dialog_)return true;
        const auto key=QString::fromStdString(c.owner_id);
        bool valid=false;
        const int tool=key.section(':',2,2).toInt(&valid);
        if(!valid||tool<0||tool>int(Tool::Moment))return true;
        const int n=key.section(':',3).toInt(&valid);
        if(!valid||n<0||n>=int(s->data.joints.size()))return true;
        s->select(false,n,Tool(tool));
        if(inspect)s->command(Tool(tool));
        return true;
    }
    if(c.owner_id=="wire:gravity"){
        if(!w.properties_dialog_){
            s->focus_tree(Tool::Gravity,0);
            if(inspect)s->edit_gravity();
        }
        return true;
    }
    if(c.owner_id.starts_with("wire:measurement:")){
        if(!w.properties_dialog_)s->select_measurement(QString::fromStdString(c.owner_id).section(':',2).toInt(),inspect);
        return true;
    }
    const bool profile=c.owner_id.starts_with("wire:profile:");
    const bool bar=profile||c.owner_id.starts_with("wire:member:")||c.owner_id.starts_with("wire:sign:");
    if(!bar&&!c.owner_id.starts_with("wire:node:"))return true;
    bool ok=false;
    const int i=QString::fromStdString(c.owner_id).section(':',2).toInt(&ok);
    if(!ok||i<0||i>=int(bar?s->mesh.members.size():s->mesh.nodes.size()))return true;
    if(s->measurement){
        if(!inspect&&s->measurement->picking){
            double t=0;
            if(bar){
                const auto ray=w.viewer_->ray_at(w.viewer_->last_pointer_position());
                if(!ray)return true;
                t=wire_results::station(s->mesh,i,kernel::dimension_scale(ray->first,s->unit),ray->second);
            }
            s->measurement->pick(Measurement{bar,unsigned(i),t});
        }
    }else if(s->profiles){
        if(!inspect&&bar&&s->profiles->picking&&w.properties_dialog_==s->profiles)s->profiles->toggle(i);
    }else if(s->value){
        if(s->value->picking&&bar==(s->value->tool==Tool::Section))s->value->pick(i);
    }else if(!w.properties_dialog_){
        s->select(bar,i);
        if(inspect&&bar&&(profile||s->data.sections.at(i).profile))s->assign();
        else if(inspect)s->command(bar?Tool::Section:Tool::Joint);
    }
    return true;
}
bool WireFemWorkspace::clear_selection(AssemblyWorkspaceWindow& w){
    if(!active(w))return false;
    if(!w.properties_dialog_){
        auto s=w.wire_fem_->state_;
        s->node=s->member=-1;
        s->highlight();
        w.viewer_->clear_selection();
        const QSignalBlocker block(w.tree_);
        w.tree_->setCurrentItem(nullptr);
    }
    return true;
}
bool WireFemWorkspace::study_menu(AssemblyWorkspaceWindow& w,QTreeWidgetItem* item,const QPoint& pos){
    if(!item||!item->parent())return false;
    const auto parent=item->parent()->data(0,Qt::UserRole+3);
    if(parent!="part-fem-group"&&parent!="assembly-fem-group")return false;
    const auto role=item->data(0,Qt::UserRole+3);
    const bool member=role=="wire-fem";
    // Ordinary solid studies already have their own complete menu outside a wire session.
    if(!member&&(!active(w)||(role!="part-body"&&role!="assembly-fem")))return false;
    if(w.properties_dialog_||w.tree_edit_dialog_||w.section_dialog_||!w.active_sketch_id_.empty()||
        w.workspace_.active_document_id()!=w.workspace_.displayed_document_id())return true;
    const unsigned id=item->data(0,Qt::UserRole+4).toUInt();
    const bool current=member&&active(w)&&w.wire_fem_->state_->edit.study_id==id;
    QMenu menu(&w);
    auto* activate=add_activation_action(menu,item->icon(0),current);
    activate->setObjectName("activateFemStudyAction");
    auto* properties=member?menu.addAction(resource_icon("settings"),tr("Study settings…")):nullptr;
    const auto* chosen=w.exec_tree_menu(menu,item,pos);
    if(!chosen||(chosen!=activate&&chosen!=properties))return true;
    if(!member)tree(w,item,true);
    else{
        if(!current)start(w,id);
        if(chosen==properties&&active(w)&&w.wire_fem_->state_->edit.study_id==id&&!w.properties_dialog_)
            w.wire_fem_->state_->open_sources();
    }
    return true;
}
bool WireFemWorkspace::tree(AssemblyWorkspaceWindow& w,QTreeWidgetItem* item,bool inspect){
    if(!item)return false;
    const auto role=item->data(0,Qt::UserRole+3);
    if(role!="wire-fem"){
        if(!active(w))return false;
        if(w.properties_dialog_)return true;
        if(inspect&&(role=="assembly-fem"||role=="part-body")){
            const auto id=item->data(0,Qt::UserRole).toString().toStdString();
            if(item->data(0,Qt::UserRole+2).toString().toStdString()!=w.workspace_.active_document_id())return true;
            leave(w,true);
            if(role=="assembly-fem")w.activate_assembly_fem(id);
            else w.activate_body(id);
        }else{
            auto s=w.wire_fem_->state_;
            s->node=s->member=-1;s->highlight();w.viewer_->clear_selection();
        }
        return true;
    }
    if(w.properties_dialog_)return true;
    const auto study=item->data(0,Qt::UserRole+4).toUInt();
    const auto index=item->data(0,Qt::UserRole+6);
    const auto tool=Tool(item->data(0,Qt::UserRole+7).toInt());
    if(!active(w)||w.wire_fem_->state_->edit.study_id!=study){
        if(!inspect)return true;
        start(w,study);
    }
    if(!active(w)||w.properties_dialog_||!index.isValid())return true;
    auto s=w.wire_fem_->state_;
    if(s->edit.study_id!=study)return true;
    const int i=index.toInt();
    if(tool==Tool::Material){
        if(i<0||i>=int(s->data.sections.size()))return true;
        const auto group=s->material_group(i);
        if(inspect)s->assign_material(group);
        else{
            std::vector<kernel::ViewerEdge> edges;
            for(int j:group){auto e=s->edge(j);e.color="#36D814";edges.push_back(std::move(e));}
            w.viewer_->set_transient_edges(std::move(edges));
        }
        return true;
    }
    if(tool==Tool::Gravity){if(inspect)s->edit_gravity();return true;}
    if(tool==Tool::Measurement){s->select_measurement(i,inspect);return true;}
    const bool bar=tool==Tool::Section;
    if(i<0||i>=int(bar?s->data.sections.size():s->data.joints.size()))return true;
    if(bar||tool==Tool::Joint)s->select(bar,i);
    else s->select(false,i,tool);
    if(inspect){
        if(bar&&s->data.sections.at(i).profile)s->assign();
        else s->command(tool);
    }
    return true;
}
bool WireFemWorkspace::stop_pick(AssemblyWorkspaceWindow& w){
    if(w.wire_fem_&&w.wire_fem_->state_->sources)return w.wire_fem_->state_->sources->end();
    if(!active(w))return false;
    if(auto* m=w.wire_fem_->state_->measurement.data();m&&m->picking){m->end();return true;}
    if(auto* p=w.wire_fem_->state_->profiles.data();p){
        if(p->choosing()){p->end_component();return true;}
        if(p->picking){p->end();return true;}
    }
    auto* value=w.wire_fem_->state_->value.data();
    if(!value||!value->picking)return false;
    value->end();return true;
}
void WireFemWorkspace::toolbar(AssemblyWorkspaceWindow& w,const std::function<void(QAction*)>& add){
    auto action=[&](QString id,QString title,QString iconName,auto callback){
        auto* a=w.findChild<QAction*>(id);
        if(!a){
            a=new QAction(resource_icon(iconName),title,&w);
            a->setObjectName(id);
            QObject::connect(a,&QAction::triggered,&w,[&w,callback]{
                if(!active(w)||w.properties_dialog_)return;
                auto state=w.wire_fem_->state_;
                try{callback(*state);}
                catch(const std::exception&){w.state_->setText(tr("The selected source is unavailable. Check its placement and units."));}
            });
        }
        a->setEnabled(!w.properties_dialog_);a->setText(title);
        a->setToolTip(id=="wireFemZ"?tr("Fix Z at all nodes"):
                      id=="wireFemOriginal"?tr("Transparent original"):title);
        a->setProperty("guideAction","wireFemCreateAction");
        add(a);
        return a;
    };
    const auto& state=*w.wire_fem_->state_;
    const bool frame=state.data.frame;
    action("wireFemSetup",tr("Study settings…"),"settings",[](State& s){s.open_sources();});
    action("wireFemNew",tr("Create member FEM"),"fem",[](State& s){start(s.w);});
    for(auto t:{Tool::Support,Tool::Force,Tool::Moment,Tool::Section}){
        if(t==Tool::Moment&&!frame)continue;
        action(QStringList{"wireFemSupport","wireFemForce","wireFemMoment","wireFemSection"}[int(t)],
            label(t),icon(t),[t](State& s){s.command(t);});
    }
    action("wireFemMass",tr("Point mass…"),"point",[](State& s){s.command(Tool::Mass);});
    action("wireFemGravity",tr("Gravity…"),icon(Tool::Force),[](State& s){s.edit_gravity();});
    action("wireFemCable",tr("Cable…"),"sketch",[](State& s){s.assign(false,true);});
    action("wireFemTemperature",tr("Thermal expansion"),"fem-heat",[](State& s){s.assign(true);});
    action("wireFemAssign",tr("Assign section"),"sketch",[](State& s){s.assign();});
    action("wireFemMaterial",tr("Member material…"),"properties",[](State& s){
        s.assign_material(s.member<0?std::set<int>{}:std::set<int>{s.member});
    });
    if(!state.data.profiles.empty()){
        auto* show=action("wireFemShowProfiles",tr("Show sections"),"display-wire",[](State& s){
            s.show_profiles=!s.show_profiles;s.draw();
        });
        show->setCheckable(true);show->setChecked(state.show_profiles);
        show->setEnabled(!w.properties_dialog_&&!(state.results()&&state.deformed));
    }
    action("wireFemMeasure",tr("Measurement point"),"point",[](State& s){s.measure();});
    action("wireFemZ",tr("Lock all Z"),"fem-constraint",[](State& s){
        auto d=s.data;for(auto& j:d.joints)j.fixed[2]=true;s.save(std::move(d));s.present(false);
    });
    action("wireFemSolve",tr("Calculate"),"fem",[](State& s){s.calculate();});
    const auto linear=[&](QAction* a){
        if(wire::has_cables(state.data)){
            a->setEnabled(false);
            a->setToolTip(tr("Only static analysis is available for cables."));
        }
    };
    linear(action("wireFemModes",tr("Natural frequencies"),"media-play",[](State& s){s.play_modes();}));
    const bool forces=std::ranges::any_of(state.data.joints,[](const auto& j){return j.force_N!=XYZ{};});
    if(forces)linear(action("wireFemHarmonic",tr("Forced vibration"),"media-play",[](State& s){s.play_modes(true);}));
    if(state.solved){
        auto* stress=action("wireFemStress",tr("Axial stress |N/A| [MPa]"),"fem",[](State& s){
            s.stress_colors=!s.stress_colors;
            if(s.stress_colors&&s.stress_ink.empty())s.prepare_stress_colors();
            s.draw();
        });
        stress->setCheckable(true);stress->setChecked(!state.vibration()&&state.stress_colors);
        auto* show=action("wireFemDeformation",tr("Show deformation"),"display-shaded",[](State& s){
            s.deformed=!s.deformed;s.draw();s.rebuild();
        });
        show->setCheckable(true);show->setChecked(state.vibration()||state.deformed);
        auto* base=action("wireFemOriginal",tr("Original shape"),"display-hidden",[](State& s){
            s.original=!s.original;s.draw();
        });
        base->setCheckable(true);base->setChecked(state.vibration()?state.vibration()->original():state.original);
        base->setEnabled(state.deformed&&!w.properties_dialog_);
        if(forces)
            linear(action("wireFemLoadHistory",tr("Load history"),"media-play",[](State& s){s.play_loads();}));
        action("wireFemPlayer",tr("Deformation player"),"media-play",[](State& s){s.play();});
    }
    action("wireFemExit",tr("Back to model"),"close",[](State& s){leave(s.w,true);});
}
#include "wire_fem_ui_verification.inc"
} // namespace zima::app
