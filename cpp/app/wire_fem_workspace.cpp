#include "wire_fem_workspace.hpp"
#include "assembly_workspace_window.hpp"
#include "command_feedback.hpp"
#include "fem_condition_labels.hpp"
#include "resource_icon.hpp"
#include "sketch_truss_dialog.hpp"
#include <zima/document/fem_presentation.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QApplication>
#include <QFormLayout>
#include <QLineEdit>
#include <QTimer>
#include <QToolBar>
#include <QMouseEvent>
#include <QPointer>
#include <QToolButton>
#include <map>
#include <numbers>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/document/component_source.hpp>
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
enum class Tool { Support, Force, Moment, Section };
QString label(Tool tool){
    switch(tool){
    case Tool::Support:return tr("Nodal support");
    case Tool::Force:return fem_condition_name(Kind::Force);
    case Tool::Moment:return fem_condition_name(Kind::Moment);
    case Tool::Section:return tr("Member section");
    }
    return {};
}
QString icon(Tool tool){
    if(tool==Tool::Section)return "properties";
    return fem_condition_icon(tool==Tool::Support?Kind::Constraint:tool==Tool::Force?Kind::Force:Kind::Moment);
}
QString number(double v,int digits=QLocale::FloatingPointShortest){
    QLocale locale;locale.setNumberOptions(QLocale::OmitGroupSeparator);
    return locale.toString(v,'g',digits);
}
QString vector_text(const XYZ& v){
    return QString("(%1, %2, %3)").arg(number(v[0],6),number(v[1],6),number(v[2],6));
}
QString target(bool member,int index){return (member?tr("Member %1"):tr("Node %1")).arg(index+1);}
bool any(const std::array<bool,3>& v){return v[0]||v[1]||v[2];}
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
    QComboBox* level_=new QComboBox;
    QCheckBox* crossings_=new QCheckBox(tr("Connect intersecting members"));
    QCheckBox* frame_=new QCheckBox(tr("3D frame with rigid joints"));
    QLabel* hint_=new QLabel;
    viewer::MeshView& view_;
    double unit_;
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
            hint_->setText(tr("No usable straight sketch segments."));return false;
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
        kernel::ViewerMesh overlay;
        for(int i=0;i<int(inputs_.size());++i)for(int j=0;j<int(inputs_[i].size());++j){
            const auto checked=rows_[i][j]->checkState(0)==Qt::Checked;
            for(const auto& line:inputs_[i][j].lines){
                kernel::ViewerEdge edge;
                edge.points={point(line.a),point(line.b)};edge.overlay=true;
                edge.reference={identity(i,j),"fem:region:wire:"+line.source.segment,{}};
                if(checked)edge.color="#00C8EE";
                overlay.edges.push_back(std::move(edge));
            }
        }
        overlay.original_references.edges=overlay.edges;
        view_.set_transient_context_mesh(overlay);
        (void)view_.set_command_reference_mesh(std::move(overlay),{});
    }
public:
    std::function<void(wire::Mesh,wire::Definition)> accept_mesh;
    Sources(workspace::Workspace& live,const std::string& root,viewer::MeshView& view,double unit,QWidget* parent)
        :PropertiesSubWindow(tr("Member FEM"),parent),live_(live),root_(root),
        sources_(wire::occurrences(live,root)),inputs_(sources_.size()),rows_(sources_.size()),view_(view),unit_(unit){
        setObjectName("wireFemSources");setAttribute(Qt::WA_DeleteOnClose);set_initial_size({390,415});
        setProperty("expandBottomTable",true);
        parts_->setObjectName("wireFemSketches");
        parts_->setHeaderLabel(tr("Parts and sketches"));
        const bool assembly=live.open_assembly(root)!=nullptr;
        hint_->setText(assembly?tr("Pick parts in the 3D view. Switch to Body or Sketch to refine the selection."):
            tr("Pick in the 3D view. Click a line to select its sketch."));
        hint_->setWordWrap(true);
        content_layout()->addWidget(hint_);
        auto* form=new QFormLayout;
        level_->setObjectName("wireFemLevel");
        if(assembly)level_->addItem(tr("Díl"),0);
        level_->addItem(tr("Těleso"),1);
        level_->addItem(tr("Skica"),2);
        if(!assembly)level_->setCurrentIndex(level_->findData(2));
        form->addRow(tr("Výběr"),level_);content_layout()->addLayout(form);
        frame_->setObjectName("wireFemRigid");crossings_->setChecked(true);
        content_layout()->addWidget(frame_);content_layout()->addWidget(crossings_);
        content_layout()->addWidget(parts_,1);
        for(const auto& source:sources_){
            auto* row=new QTreeWidgetItem(parts_,{QString::fromStdString(source.name)});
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
        if(sources_.empty())hint_->setText(tr("No usable straight sketch segments."));
        if(!sources_.empty()&&(!assembly||sources_.size()==1||sources_.front().path.empty())&&load(0)){
            preview();
        }
    }
    bool queued_{};
    void pick(const viewer::ViewerCandidate& c){
        for(int i=0;i<int(sources_.size());++i){
            const bool synthetic=c.owner_id.starts_with("wire:source:");
            if(synthetic?!c.owner_id.starts_with("wire:source:"+std::to_string(i)+":"):sources_[i].path!=c.instance_path)continue;
            if(!load(i))return;
            auto* part=parts_->topLevelItem(i);
            QTreeWidgetItem* chosen=nullptr;
            const int level=level_->currentData().toInt();
            if(level==0)chosen=part;
            for(int j=0;!chosen&&j<int(inputs_[i].size());++j){
                const auto& sk=inputs_[i][j];
                if(c.owner_id==identity(i,j)||c.owner_id==sk.id||c.owner_id==sk.owner||
                   (level==1&&!sk.body.empty()&&(c.owner_id==sk.body||std::ranges::find(sk.body_features,c.owner_id)!=sk.body_features.end())))
                    chosen=level==1&&!sk.body.empty()?rows_[i][j]->parent():rows_[i][j];
            }
            if(chosen){
                chosen->setCheckState(0,chosen->checkState(0)==Qt::Checked?Qt::Unchecked:Qt::Checked);
                parts_->scrollToItem(chosen);
            }
            preview();return;
        }
    }
    bool submit() override {
        std::vector<wire::Line> lines;
        for(int i=0;i<int(inputs_.size());++i)
            for(int j=0;j<int(inputs_[i].size());++j)if(rows_[i][j]->checkState(0)==Qt::Checked){
                const auto& src=inputs_[i][j].lines;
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
        d.frame=frame_->isChecked();
        if(d.frame)for(auto& s:d.sections)s.bending=wire_study::square_example(s);
        try{accept_mesh(std::move(mesh),std::move(d));return true;}
        catch(const std::exception&){hint_->setText(tr("The selected source is unavailable. Check its placement and units."));return false;}
    }
};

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
    QCheckBox* visible_=new QCheckBox(tr("Show symbols"));
    QCheckBox* all_=new QCheckBox(tr("All members"));
    bool loading_{};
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
        if(tool==Tool::Section){
            for(int i=0;i<int(d.sections.size());++i)if(i==index||all_->isChecked()){
                auto& s=d.sections[i];s.young_MPa=get(0);s.area_mm2=get(1);
                if(d.frame)s.bending={get(2),get(3),get(4),get(5),get(6)};
            }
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
        if(tool==Tool::Support){
            for(int i=0;i<(data_.frame?6:3);++i){
                auto* box=new QCheckBox(QStringList{tr("Fix X"),tr("Fix Y"),tr("Fix Z"),tr("Fix θx"),tr("Fix θy"),tr("Fix θz")}[i]);
                box->setObjectName(QString("wireFix%1").arg(i));locks_.push_back(box);
                form->addRow(box);connect(box,&QCheckBox::toggled,this,[this]{changed();});
            }
        }else{
            QStringList labels;
            if(member){
                labels={"E [MPa]","A [mm²]"};
                if(data_.frame)labels+=QStringList{"G [MPa]","Iy [mm⁴]","Iz [mm⁴]","J [mm⁴]",tr("Roll [°]")};
            }else if(tool==Tool::Force)labels={"Fx [N]","Fy [N]","Fz [N]"};
            else labels={"Mx [N·mm]","My [N·mm]","Mz [N·mm]"};
            for(const auto& l:labels){
                auto* f=new QLineEdit;f->setObjectName(QString("wireValue%1").arg(fields_.size()));
                fields_.push_back(f);form->addRow(l,f);connect(f,&QLineEdit::textChanged,this,[this]{changed();});
            }
        }
        if(member){
            form->addRow(all_);
            if(data.frame){
                auto* note=new QLabel(wire_study::frame_help_text());
                note->setWordWrap(true);content_layout()->addWidget(note);
            }
        }else{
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
        visible_->setEnabled(valid);all_->setEnabled(valid);
        if(valid&&tool==Tool::Section){
            const auto& s=data_.sections.at(index);const auto& b=s.bending;
            const double values[]={s.young_MPa,s.area_mm2,b.shear_MPa,b.iy_mm4,b.iz_mm4,b.torsion_mm4,b.roll_deg};
            for(int i=0;i<int(fields_.size());++i)fields_[i]->setText(number(values[i]));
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
        try{auto d=read();commit(std::move(d));return true;}
        catch(const std::exception&){show_submission_error(tr("Check forces, moments and angles. E, A, G, Iy, Iz and J must be positive."));return false;}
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
    int node{-1},member{-1};
    QPointer<Sources> sources;
    QPointer<EditValue> value;
    bool running{};
    explicit State(AssemblyWorkspaceWindow& window)
        :w(window),root(w.workspace_.active_document_id()),edit(wire::prepare(w.workspace_,root)){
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
        mesh=std::move(next);data=std::move(d);solved.reset();node=member=-1;
        std::vector<double> lengths;
        for(auto& m:mesh.members){
            auto a=point(m.a),b=point(m.b);
            lengths.push_back(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z));
        }
        auto mid=lengths.begin()+lengths.size()/2;
        std::nth_element(lengths.begin(),mid,lengths.end());
        size=*mid*.24;
        running=true;
    }
    void restore(){
        auto now=wire::prepare(w.workspace_,root);
        if(now.identity!=edit.identity||!now.initial)throw std::invalid_argument("Unavailable study");
        const auto& d=*now.initial;
        auto next=ui::run_background_task([&]{
            const auto paths=wire::occurrences(w.workspace_,root);
            std::vector<wire::Line> lines;
            std::map<std::string,std::vector<wire::SketchInput>> cache;
            for(const auto& sk:d.sketches){
                if(!cache.contains(sk.occurrence)){
                    const auto src=std::ranges::find(paths,sk.occurrence,&wire::Occurrence::path);
                    if(src==paths.end()||(!sk.occurrence.empty()&&src->document!=sk.document))
                        throw std::invalid_argument("Lost source");
                    cache.emplace(sk.occurrence,wire::sketches(w.workspace_,root,*src));
                }
                const auto& choices=cache.at(sk.occurrence);
                auto it=std::ranges::find(choices,sk.sketch,&wire::SketchInput::id);
                if(it==choices.end())throw std::invalid_argument("Lost sketch");
                lines.insert(lines.end(),it->lines.begin(),it->lines.end());
            }
            auto result=wire::split(lines,d.connect_crossings);
            auto bound=wire::bindings(lines,result,d.connect_crossings,&d);
            return std::pair{std::move(result),std::move(bound)};
        });
        edit=std::move(now);
        install(std::move(next.first),std::move(next.second));
    }
    void save(wire::Definition d){
        if(!current())throw std::invalid_argument("Inactive study");
        if(d==data)return;
        if(wire::commit(w.workspace_,edit,d)){
            edit=wire::prepare(w.workspace_,root);
            data=std::move(d);solved.reset();
            w.refresh_tabs();
        }
    }
    void symbol(kernel::ViewerMesh& out,Tool t,int n,const document::TrussJoint& j)const{
        auto p=point(n);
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
        auto glyph=document::fem_condition_presentation(c,{},size);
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
    template<class F> void conditions(const wire::Definition& d,F visit)const{
        for(int i=0;i<int(d.joints.size());++i){
            const auto& j=d.joints[i];
            if(any(j.fixed)||any(j.rotation.fixed_rotation))visit(Tool::Support,i,j);
            if(j.force_N!=XYZ{})visit(Tool::Force,i,j);
            if(j.rotation.moment_Nmm!=XYZ{})visit(Tool::Moment,i,j);
        }
    }
    void tree_view(){
        const QSignalBlocker block(w.tree_);
        w.tree_->clear();
        auto* top=new QTreeWidgetItem(w.tree_,{data.frame?tr("3D frame with rigid joints"):tr("Member FEM")});
        top->setIcon(0,resource_icon("fem"));top->setData(0,Qt::UserRole+3,"wire-fem");
        QTreeWidgetItem* zGroup=nullptr;
        const bool planar=std::ranges::all_of(data.joints,[](const auto& j){return j.fixed[2];});
        conditions(data,[&](Tool t,int n,const auto& j){
            auto text=label(t)+" · "+target(false,n);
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
            }
            auto* row=new QTreeWidgetItem(zOnly?zGroup:top,{text});
            row->setToolTip(0,text);row->setIcon(0,resource_icon(icon(t)));
            row->setData(0,Qt::UserRole+3,"wire-fem");row->setData(0,Qt::UserRole+6,n);
            row->setData(0,Qt::UserRole+7,int(t));
        });
        top->setExpanded(true);
    }
    kernel::ViewerEdge edge(int i)const{
        const auto& m=mesh.members.at(i);
        kernel::ViewerEdge e;
        e.reference={key(true,i),"fem:region:wire:member",{}};
        e.points={point(m.a),point(m.b)};e.overlay=true;
        if(solved)e.color=solved->axial_N[i]>1e-8?"#499FFF":solved->axial_N[i]<-1e-8?"#FF9838":"#929BAD";
        return e;
    }
    void highlight(){
        const bool inspect=value&&value->inspecting();
        std::vector<kernel::ViewerEdge> edges;
        if(member>=0){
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
        w.viewer_->set_transient_points(node>=0?std::vector{point(node)}:std::vector<V>{});
    }
    void draw(bool fit=false,const wire::Definition* preview=nullptr){
        kernel::ViewerMesh out;
        for(int i=0;i<int(mesh.members.size());++i)out.edges.push_back(edge(i));
        for(int i=0;i<int(mesh.nodes.size());++i)
            out.points.push_back({point(i),{key(false,i),"fem:region:joint",{}},std::to_string(i+1)});
        conditions(preview?*preview:data,[&](Tool t,int n,const auto& j){if(j.visible)symbol(out,t,n,j);});
        w.viewer_->set_mesh(std::move(out),fit);
        highlight();
    }
    void select(bool bar,int i){
        member=bar?i:-1;node=bar?-1:i;
        QString info=target(bar,i);
        if(bar){
            const auto& sec=data.sections.at(i);
            info+="   E = "+number(sec.young_MPa)+" MPa   A = "+number(sec.area_mm2)+" mm²";
            if(solved){
                info+="   N = "+number(solved->axial_N.at(i),6)+" N";
                if(data.frame){
                    const auto& m=solved->end_moment_Nmm.at(i);
                    info+="   M1 = "+vector_text(m[0])+"   M2 = "+vector_text(m[1])+" N·mm";
                }
            }
        }else if(solved){
            info+="   U = "+vector_text(solved->displacement_mm.at(i))+" mm   R = "+vector_text(solved->reaction_N.at(i))+" N";
            if(data.frame)info+="   θ = "+vector_text(solved->rotation_rad.at(i))+" rad   RM = "+vector_text(solved->reaction_Nmm.at(i))+" N·mm";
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
        if(value)view.set_selection_contract({value->tool==Tool::Section?K::Edge:K::Vertex});
        else view.set_selection_contract({K::Vertex,K::Edge});
        view.set_candidate_filter([](const auto& c){
            return c.owner_id.starts_with("wire:node:")||c.owner_id.starts_with("wire:member:");
        });
    }
    void present(bool fit){
        tree_view();rebuild();contract();draw(fit);
        w.undo_action_->setEnabled(workspace::can_step_document_history(w.workspace_,root,workspace::HistoryDirection::Undo));
        w.redo_action_->setEnabled(workspace::can_step_document_history(w.workspace_,root,workspace::HistoryDirection::Redo));
        w.state_->setText(tr("%1 nodes, %2 members. Pick a node or member, then choose a command.")
                          .arg(mesh.nodes.size()).arg(mesh.members.size()));
    }
    void attach(QDialog* dialog){
        w.properties_dialog_=dialog;
        QObject::connect(dialog,&QDialog::finished,&w,[self=shared_from_this(),dialog](int){
            auto& w=self->w;
            if(w.properties_dialog_==dialog)w.properties_dialog_=nullptr;
            if(!w.wire_fem_||w.wire_fem_->state_!=self)return;
            const bool creating=self->sources==dialog;
            self->value=nullptr;self->sources=nullptr;
            if(creating)w.viewer_->set_transient_context_mesh({});
            if(!self->current()||!self->running){WireFemWorkspace::leave(w,true);return;}
            if(creating)self->enter();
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
        sources=new Sources(w.workspace_,root,*w.viewer_,unit,&w);
        sources->accept_mesh=[this](wire::Mesh m,wire::Definition d){
            save(d);
            install(std::move(m),std::move(d));
        };
        attach(sources);
    }
    void open_table(){
        auto* dialog=new wire_study::Dialog(w.workspace_,&w,[this]{
            try{restore();w.refresh_tabs();}
            catch(const std::exception&){running=false;}
        });
        attach(dialog);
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
        value->pick(initial);
        w.state_->setText(tool==Tool::Section?tr("Pick a member in the 3D view."):tr("Pick a node in the 3D view."));
    }
    void calculate(){
        try{
            member=node=-1;
            w.viewer_->clear_selection();
            solved=ui::run_background_task([this]{return wire_study::solve_study(mesh,data);});
            draw();
            w.state_->setText(tr("Blue = tension (+), orange = compression (−). U = displacement, R = reaction."));
        }catch(const std::exception&){
            solved.reset();draw();
            w.state_->setText(data.frame?tr("Unstable frame. Check translational and rotational restraints."):
                tr("Unstable truss. Check restraints in all three directions."));
        }
    }
};

bool WireFemWorkspace::active(AssemblyWorkspaceWindow& w){
    return w.wire_fem_&&w.wire_fem_->state_->running&&w.wire_fem_->state_->current()&&
        w.active_application_==AssemblyWorkspaceWindow::ApplicationMode::Fem;
}
void WireFemWorkspace::start(AssemblyWorkspaceWindow& w){
    if(w.properties_dialog_||w.wire_fem_||!w.active_sketch_id_.empty()||w.workspace_.size()==0||
            w.workspace_.active_document_id()!=w.workspace_.displayed_document_id())return;
    if(auto* p=w.workspace_.open_part(w.workspace_.active_document_id());p&&!p->session.document().body_history.active_body_id().empty())w.activate_body({});
    try{
        auto state=std::make_shared<State>(w);
        auto controller=std::make_shared<WireFemWorkspace>();
        controller->state_=state;w.wire_fem_=controller;
        if(!state->edit.initial)state->open_sources();
        else{
            try{state->restore();state->enter();}
            catch(const std::exception&){state->open_table();}
        }
    }catch(const std::exception&){
        leave(w,true);
        w.state_->setText(tr("The selected source is unavailable. Check its placement and units."));
    }
}
void WireFemWorkspace::leave(AssemblyWorkspaceWindow& w,bool restore){
    if(!w.wire_fem_)return;
    auto s=w.wire_fem_->state_;w.wire_fem_.reset();
    if(s->sources||s->value)if(w.properties_dialog_)w.properties_dialog_->reject();
    auto& view=*w.viewer_;
    view.set_transient_edges({});view.set_transient_points({});view.set_transient_context_mesh({});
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
    if(!s->running)return false;
    if(!active(w)){leave(w,false);return false;}
    try{
        const auto current=wire::prepare(w.workspace_,s->root);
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
    if(!s->running)return true;
    const bool bar=c.owner_id.starts_with("wire:member:");
    if(!bar&&!c.owner_id.starts_with("wire:node:"))return true;
    bool ok=false;
    const int i=QString::fromStdString(c.owner_id).section(':',2).toInt(&ok);
    if(!ok||i<0||i>=int(bar?s->mesh.members.size():s->mesh.nodes.size()))return true;
    if(s->value){
        if(s->value->picking&&bar==(s->value->tool==Tool::Section))s->value->pick(i);
    }else if(!w.properties_dialog_){
        s->select(bar,i);
        if(inspect)s->command(bar?Tool::Section:Tool::Support);
    }
    return true;
}
bool WireFemWorkspace::tree(AssemblyWorkspaceWindow& w,QTreeWidgetItem* item,bool inspect){
    if(!active(w)||!item||item->data(0,Qt::UserRole+3)!="wire-fem")return false;
    auto s=w.wire_fem_->state_;
    if(!item->data(0,Qt::UserRole+6).isValid()||w.properties_dialog_)return true;
    s->select(false,item->data(0,Qt::UserRole+6).toInt());
    if(inspect)s->command(Tool(item->data(0,Qt::UserRole+7).toInt()));
    return true;
}
bool WireFemWorkspace::stop_pick(AssemblyWorkspaceWindow& w){
    if(!active(w))return false;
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
        a->setToolTip(id=="wireFemZ"?tr("Fix Z at all nodes"):title);
        a->setProperty("guideAction","wireFemCreateAction");
        add(a);
    };
    const bool frame=w.wire_fem_->state_->data.frame;
    for(auto t:{Tool::Support,Tool::Force,Tool::Moment,Tool::Section}){
        if(t==Tool::Moment&&!frame)continue;
        action(QStringList{"wireFemSupport","wireFemForce","wireFemMoment","wireFemSection"}[int(t)],
            label(t),icon(t),[t](State& s){s.command(t);});
    }
    action("wireFemZ",tr("Lock all Z"),"fem-constraint",[](State& s){
        auto d=s.data;for(auto& j:d.joints)j.fixed[2]=true;s.save(std::move(d));s.present(false);
    });
    action("wireFemSolve",tr("Calculate"),"fem",[](State& s){s.calculate();});
    action("wireFemTable",tr("Edit in tables…"),"properties",[](State& s){s.open_table();});
    action("wireFemExit",tr("Back to model"),"close",[](State& s){leave(s.w,true);});
}
#include "wire_fem_ui_verification.inc"
} // namespace zima::app
