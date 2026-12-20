#pragma once
#include <zima/ui/background_task.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/sketch_truss.hpp>
#include <zima/workspace/workspace.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QTabWidget>
#include <QDialogButtonBox>
#include <algorithm>
#include <set>
#include <functional>
#include <cmath>

namespace zima::app::wire_study {
namespace wire=workspace::truss;
inline QString frame_help_text() {
        return QObject::tr("Check G, Iy, Iz, J and the section angle. Initial values assume a solid square and ν = 0.3.");
    }
inline document::FrameSection square_example(const document::TrussSection& section){
    const double a2=section.area_mm2*section.area_mm2;
    return {section.young_MPa/2.6,a2/12.,a2/12.,0.140577*a2,0.};
}
inline wire::FrameResult solve_study(const wire::Mesh& mesh,const wire::Definition& d){
    if(d.frame)return wire::solve_frame(mesh,d);
    std::vector<wire::Condition> conditions;
    std::vector<wire::Section> sections;
    for(const auto& j:d.joints)conditions.push_back({j.fixed,j.force_N});
    for(const auto& m:d.sections)sections.push_back({m.young_MPa,m.area_mm2});
    wire::FrameResult result;
    static_cast<wire::Result&>(result)=wire::solve(mesh,sections,conditions);
    return result;
}

class Diagram final : public QWidget {
public:
    wire::Mesh mesh;
    std::vector<double> forces;
    std::vector<document::TrussJoint> markers;
    int projection{},node{-1},member{-1};
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        p.setRenderHint(QPainter::Antialiasing);
        if(mesh.nodes.empty())return;
        QVector<QPointF> points;
        for(auto v:mesh.nodes) {
            switch(projection){
            case 1:points<<QPointF(v.x,-v.y);break;
            case 2:points<<QPointF(v.x,-v.z);break;
            case 3:points<<QPointF(v.y,-v.z);break;
            default:points<<QPointF((v.x-v.y)*std::sqrt(.75),(v.x+v.y)*.5-v.z);break;
            }
        }
        const auto bounds=QPolygonF(points).boundingRect();
        const auto zoom=std::min((width()-96)/std::max(1e-10,bounds.width()),
                                 (height()-96)/std::max(1e-10,bounds.height()));
        for(auto& q:points)q=(q-bounds.center())*zoom+QPointF(width()*.5,height()*.5);
        for(std::size_t i=0;i<mesh.members.size();++i){
            const auto& m=mesh.members[i];
            auto color=palette().text().color();
            if(i<forces.size()&&forces[i]!=0.)color=forces[i]>0?QColor("#1592d0"):QColor("#df7032");
            p.setPen(QPen(color,int(i)==member?5:2));p.drawLine(points[m.a],points[m.b]);
        }
        for(int i=0;i<points.size();++i){
            if(i<int(markers.size())&&markers[i].visible){
                const auto& j=markers[i];
                const auto at=points[i];
                // A restraint normal to a planar view is not an in-plane support.
                const bool horizontal=j.fixed[projection==3?1:0];
                const bool vertical=j.fixed[projection>=2?2:1];
                if(horizontal||vertical){
                    p.save();
                    p.setPen(QPen(QColor("#1aaf80"),2));p.setBrush(Qt::NoBrush);
                    p.translate(at);
                    if(!vertical)p.rotate(90);
                    p.drawPolygon(QPolygonF{{0,5},{-8,17},{8,17}});
                    if(!horizontal||!vertical)p.drawLine(-10,21,10,21);
                    p.restore();
                }
                if(!projection&&j.fixed[2]){
                    p.setPen(QPen(QColor("#1aaf80"),1.5));p.setBrush(Qt::NoBrush);
                    p.drawEllipse(at,7,7);
                }
                if(j.rotation.fixed_rotation!=std::array<bool,3>{}){
                    p.setPen(QPen(QColor("#1aaf80"),2));p.setBrush(Qt::NoBrush);
                    p.drawRect(QRectF(at-QPointF(9,9),QSizeF(18,18)));
                }
                if(j.rotation.moment_Nmm!=wire::Vector{}){
                    p.setPen(QPen(QColor("#b571e8"),2));p.setBrush(Qt::NoBrush);
                    p.drawText(at+QPointF(-20,-10),QStringLiteral("M"));
                }
                const auto [x,y,z]=j.force_N;
                if(x||y||z){
                    QPointF d;
                    switch(projection){
                    case 1:d={x,-y};break;
                    case 2:d={x,-z};break;
                    case 3:d={y,-z};break;
                    default:d={(x-y)*std::sqrt(.75),(x+y)*.5-z};break;
                    }
                    p.setPen(QPen(QColor("#eb5252"),2));
                    const auto size=std::hypot(d.x(),d.y());
                    if(size>0.){
                        d/=size;const QPointF normal(-d.y(),d.x());
                        p.drawLine(at-d*36,at-d*6);
                        for(int side:{-1,1})p.drawLine(at-d*6,at-d*15+normal*(side*4));
                    }else p.drawEllipse(at,9,9);
                }
            }
            p.setPen(palette().text().color());
            p.setBrush(i==node?palette().highlight():palette().base());
            const qreal radius=i==node?7:4;
            p.drawEllipse(points[i],radius,radius);
            if(i==node||points.size()<=80)p.drawText(points[i]+QPointF(5,-6),QString::number(i+1));
        }
    }
};

// Only OK publishes authored inputs. The mesh and result stay in this dialog.
class Dialog final : public ui::PropertiesSubWindow {
    workspace::Workspace& live_;
    std::string root_;
    wire::Edit edit_;
    std::function<void()> changed_;
    wire::Definition draft_;
    bool restored_{};
    std::vector<wire::Occurrence> sources_;
    std::vector<std::vector<wire::SketchInput>> inputs_;
    QTreeWidget* tree_=new QTreeWidget;
    QComboBox* view_mode_=new QComboBox;
    Diagram* view_=new Diagram;
    QTableWidget *nodes_=new QTableWidget, *members_=new QTableWidget;
    QTableWidget *moments_=new QTableWidget, *sections_=new QTableWidget;
    QCheckBox* frame_=new QCheckBox(tr("3D frame with rigid joints"));
    QLabel* note_=new QLabel;
    QTabWidget* tabs_=new QTabWidget;
    QCheckBox* crossings_=new QCheckBox(tr("Connect intersecting members"));
    QPushButton* calculate_=new QPushButton(tr("Calculate truss"));
    QLabel* status_=new QLabel;
    bool solved_{};
    static QString text(const std::string& value){return QString::fromStdString(value);}
    static QString number(double value){return QLocale().toString(value,'g',9);}
    static double value(QTableWidgetItem* item) {
        bool ok=false;
        auto locale=QLocale();locale.setNumberOptions(QLocale::RejectGroupSeparator);
        auto v=locale.toDouble(item->text(),&ok);
        if(!ok)v=item->text().toDouble(&ok);
        if(!ok||!std::isfinite(v))throw std::invalid_argument("Invalid number");
        return v;
    }
    static void cell(QTableWidget* table,int row,int column,const QString& label,bool editable=false){
        auto* item=new QTableWidgetItem(label);
        if(!editable)item->setFlags(item->flags()&~Qt::ItemIsEditable);
        table->setItem(row,column,item);
    }
    void load(QTreeWidgetItem* item){
        if(!item||item->parent()||item->childCount())return;
        const auto i=tree_->indexOfTopLevelItem(item);
        if(i<0)return;
        try{
            auto rows=ui::run_background_task([this,i]{return wire::sketches(live_,root_,sources_[i]);});
            inputs_[i]=std::move(rows);
            const QSignalBlocker block(tree_);
            for(const auto& sk:inputs_[i]){
                auto* child=new QTreeWidgetItem(item,{text(sk.name)+" ("+QString::number(sk.lines.size())+")"});
                child->setToolTip(0,text(sk.id));child->setCheckState(0,Qt::Unchecked);
            }
            if(inputs_[i].empty())status_->setText(tr("No usable straight sketch segments."));
        }catch(const std::exception&){status_->setText(tr("The selected source is unavailable. Check its placement and units."));}
    }
    void reset_result(){
        if(!solved_)return;
        solved_=false;
        const QSignalBlocker a(nodes_),b(members_),c1(moments_),c2(sections_);
        for(int i=0;i<nodes_->rowCount();++i)for(int c=9;c<15;++c)delete nodes_->takeItem(i,c);
        for(int i=0;i<members_->rowCount();++i)delete members_->takeItem(i,5);
        for(int i=0;i<moments_->rowCount();++i)for(int c=6;c<12;++c)delete moments_->takeItem(i,c);
        for(int i=0;i<sections_->rowCount();++i)for(int c=5;c<11;++c)delete sections_->takeItem(i,c);
        view_->forces.clear();view_->update();status_->clear();
    }
    void reset_mesh(){
        restored_=false;draft_={};view_->markers.clear();
        solved_=false;view_->forces.clear();view_->mesh={};view_->update();
        view_->node=view_->member=-1;
        nodes_->setRowCount(0);members_->setRowCount(0);
        moments_->setRowCount(0);sections_->setRowCount(0);
        calculate_->setEnabled(false);status_->clear();
    }
    void build_mesh(const wire::Definition* previous=nullptr){
        std::vector<wire::Line> lines;
        for(int i=0;i<tree_->topLevelItemCount();++i) {
            auto* parent=tree_->topLevelItem(i);
            for(int j=0;j<parent->childCount();++j)if(parent->child(j)->checkState(0)==Qt::Checked){
                const auto& input=inputs_[i][j].lines;
                lines.insert(lines.end(),input.begin(),input.end());
            }
        }
        if(lines.empty()){status_->setText(tr("Select one or more sketches."));return;}
        const bool connect_crossings=crossings_->isChecked();
        try {
            auto& mesh=view_->mesh;
            mesh=ui::run_background_task([&lines,connect_crossings]{return wire::split(lines,connect_crossings);});
            draft_=wire::bindings(lines,mesh,connect_crossings,previous);
            restored_=previous!=nullptr;
            const QSignalBlocker a(nodes_),b(members_),c1(moments_),c2(sections_);
            const auto exact=[](double x){
                QLocale locale;locale.setNumberOptions(QLocale::OmitGroupSeparator);
                return locale.toString(x,'g',QLocale::FloatingPointShortest);
            };
            nodes_->setRowCount(int(mesh.nodes.size()));members_->setRowCount(int(mesh.members.size()));
            moments_->setRowCount(nodes_->rowCount());sections_->setRowCount(members_->rowCount());
            for(int i=0;i<nodes_->rowCount();++i){
                const auto p=mesh.nodes[i];
                cell(nodes_,i,0,number(p.x));cell(nodes_,i,1,number(p.y));cell(nodes_,i,2,number(p.z));
                for(int c=3;c<6;++c){
                    cell(nodes_,i,c,{});
                    nodes_->item(i,c)->setCheckState(draft_.joints[i].fixed[c-3]?Qt::Checked:Qt::Unchecked);
                    cell(nodes_,i,c+3,exact(draft_.joints[i].force_N[c-3]),true);
                }
                const auto& r=draft_.joints[i].rotation;
                for(int c=0;c<3;++c){
                    cell(moments_,i,c,exact(r.moment_Nmm[c]),true);
                    cell(moments_,i,c+3,{});
                    moments_->item(i,c+3)->setCheckState(r.fixed_rotation[c]?Qt::Checked:Qt::Unchecked);
                }
                cell(nodes_,i,15,{});
                nodes_->item(i,15)->setCheckState(draft_.joints[i].visible?Qt::Checked:Qt::Unchecked);
            }
            for(int i=0;i<members_->rowCount();++i){
                const auto& m=mesh.members[i];
                cell(members_,i,0,QString::number(m.a+1));cell(members_,i,1,QString::number(m.b+1));
                const auto a=mesh.nodes[m.a],b=mesh.nodes[m.b];
                cell(members_,i,2,number(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)));
                cell(members_,i,3,exact(draft_.sections[i].young_MPa),true);
                cell(members_,i,4,exact(draft_.sections[i].area_mm2),true);
                // Initial example only. Editing E or A must not overwrite
                // independent properties entered for a different section.
                const auto& section=draft_.sections[i];
                const auto sec=draft_.frame?section.bending:square_example(section);
                int col=0;
                for(double v:{sec.shear_MPa,sec.iy_mm4,sec.iz_mm4,sec.torsion_mm4,sec.roll_deg})
                    cell(sections_,i,col++,exact(v),true);
                members_->item(i,0)->setToolTip(text(m.source.occurrence+"\n"+m.source.sketch+"\n"+m.source.segment));
            }
            calculate_->setEnabled(true);view_->markers=draft_.joints;view_->update();tabs_->setCurrentIndex(0);
            status_->setText(tr("Set restraints, forces, Young’s modulus E and area A. Check the example values."));
            if(frame_->isChecked())status_->setText(frame_help_text());
            if(previous){
                status_->setText(tr("Saved inputs restored. Calculate to see results."));
                // Use a face-on view when all nodes share a restrained plane.
                const auto p=mesh.nodes.front();
                for(int axis:{2,1,0}){
                    const auto flat=[&](auto q){
                        return std::abs(axis==2?q.z-p.z:axis==1?q.y-p.y:q.x-p.x)<=wire::tolerance_mm;
                    };
                    if(std::ranges::all_of(mesh.nodes,flat)&&
                        std::ranges::all_of(draft_.joints,[axis](const auto& j){return j.fixed[axis];})){
                        view_mode_->setCurrentIndex(3-axis);break;
                    }
                }
            }
        } catch(const std::exception&){reset_mesh();status_->setText(tr("Check for overlapping or zero-length segments."));}
    }
    void show_mode(){
        reset_result();
        const bool active=frame_->isChecked();
        tabs_->setTabVisible(2,active);tabs_->setTabVisible(3,active);
        note_->setText(active?tr("Moments act about global axes in N·mm. Restrain rotations at fixed supports. Set section properties for each member."):
            tr("Pin-jointed straight members. OK keeps the inputs in the document. Save the document to keep them on disk."));
        calculate_->setText(active?tr("Calculate frame"):tr("Calculate truss"));
        for(int i=0;i<int(view_->markers.size());++i){
            try{read_joint(view_->markers[i],i);}catch(const std::exception&){view_->markers[i].visible=false;}
        }
        view_->update();
        if(!view_->markers.empty())status_->setText(active?frame_help_text():
            tr("Only axial forces. OK will discard frame moments and rotational restraints."));
    }
    wire::Definition inputs() const {
        auto d=draft_;
        d.frame=frame_->isChecked();
        for(int i=0;i<nodes_->rowCount();++i)read_joint(d.joints[i],i);
        for(int i=0;i<members_->rowCount();++i){
            auto& m=d.sections[i];
            m.young_MPa=value(members_->item(i,3));
            m.area_mm2=value(members_->item(i,4));
            m.bending={};
            if(d.frame){
                const auto input=[&](int c){return value(sections_->item(i,c));};
                m.bending={input(0),input(1),input(2),input(3),input(4)};
            }
        }
        document::validate_truss(d,true);
        return d;
    }
    QString input_error() const {
        return frame_->isChecked()?tr("Check forces, moments and angles. E, A, G, Iy, Iz and J must be positive."):
            tr("Check loads, dimensions and positive values of E and A.");
    }
    void calculate(){
        reset_result();
        try{
            const auto d=inputs();
            const auto& mesh=view_->mesh;
            auto solution=ui::run_background_task([&mesh,&d]{
                return solve_study(mesh,d);
            });
            const QSignalBlocker a(nodes_),b(members_),c1(moments_),c2(sections_);
            for(int i=0;i<nodes_->rowCount();++i)for(int j=0;j<3;++j) {
                cell(nodes_,i,9+j,number(solution.displacement_mm[i][j]));
                cell(nodes_,i,12+j,number(solution.reaction_N[i][j]));
            }
            for(int i=0;i<members_->rowCount();++i)cell(members_,i,5,number(solution.axial_N[i]));
            if(d.frame){
                for(int i=0;i<nodes_->rowCount();++i)for(int j=0;j<3;++j){
                    cell(moments_,i,6+j,number(solution.rotation_rad[i][j]));
                    cell(moments_,i,9+j,number(solution.reaction_Nmm[i][j]));
                }
                for(int i=0;i<members_->rowCount();++i)for(int j=0;j<6;++j)
                    cell(sections_,i,5+j,number(solution.end_moment_Nmm[i][j/3][j%3]));
            }
            view_->forces=std::move(solution.axial_N);view_->update();solved_=true;
            status_->setText(d.frame?tr("RM = reaction moment. M1 and M2 are end moments in local member axes."):
                tr("Blue = tension (+), orange = compression (−). U = displacement, R = reaction."));
        }catch(const std::domain_error&){status_->setText(frame_->isChecked()?tr("Unstable frame. Check translational and rotational restraints."):
            tr("Unstable truss. Check restraints in all three directions."));}
         catch(const std::exception&){status_->setText(input_error());}
    }
    void read_joint(document::TrussJoint& joint,int i) const {
        joint.visible=nodes_->item(i,15)->checkState()==Qt::Checked;
        for(int j=0;j<3;++j) {
            joint.fixed[j]=nodes_->item(i,j+3)->checkState()==Qt::Checked;
            joint.force_N[j]=value(nodes_->item(i,j+6));
            joint.rotation.fixed_rotation[j]=frame_->isChecked()&&moments_->item(i,j+3)->checkState()==Qt::Checked;
            joint.rotation.moment_Nmm[j]=frame_->isChecked()?value(moments_->item(i,j)):0.;
        }
    }
    bool submit() override {
        if(view_->mesh.nodes.empty())return false;
        wire::Definition value_to_save;
        try {value_to_save=inputs();}
        catch(const std::exception&){status_->setText(input_error());return false;}
        try {
            if(live_.active_document_id()!=root_)throw std::invalid_argument("Changed owner");
            if(restored_&&value_to_save==draft_)return true;
            if(wire::commit(live_,edit_,value_to_save))changed_();
            return true;
        }catch(const std::exception&){status_->setText(tr("The document changed. Reopen the truss inputs."));return false;}
    }
    void restore() {
        const auto& d=*edit_.initial;
        frame_->setChecked(d.frame);
        crossings_->setChecked(d.connect_crossings);
        for(const auto& sk:d.sketches){
            bool found=false;
            for(int i=0;i<tree_->topLevelItemCount();++i){
                if(sources_[i].path!=sk.occurrence||(!sk.occurrence.empty()&&sk.document!=sources_[i].document))continue;
                auto* parent=tree_->topLevelItem(i);
                parent->setExpanded(true);
                for(int j=0;j<parent->childCount();++j)if(inputs_[i][j].id==sk.sketch) {
                    parent->child(j)->setCheckState(0,Qt::Checked);found=true;break;
                }
                break;
            }
            if(!found)return;
        }
        build_mesh(&d);
    }
public:
    Dialog(workspace::Workspace& live,QWidget* parent,std::function<void()> changed)
        :PropertiesSubWindow(tr("Truss or frame from sketches…"),parent),live_(live),root_(live.active_document_id()),
         edit_(wire::prepare(live,root_)),changed_(std::move(changed)),
         sources_(wire::occurrences(live,root_)),inputs_(sources_.size()){
        setObjectName("sketchTrussDialog");set_centered_on_show();set_initial_size({1040,760});
        setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        auto* layout=content_layout();
        frame_->setObjectName("trussFrame");
        layout->addWidget(frame_);
        note_->setWordWrap(true);layout->addWidget(note_);
        auto* upper=new QSplitter;
        tree_->setHeaderLabel(tr("Parts and sketches"));
        for(const auto& source:sources_){
            auto* item=new QTreeWidgetItem(tree_,{text(source.name)});
            item->setToolTip(0,text(source.path));item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
        connect(tree_,&QTreeWidget::itemExpanded,this,[this](auto* item){load(item);});
        upper->addWidget(tree_);upper->addWidget(view_);upper->setStretchFactor(1,1);
        view_->setMinimumSize(220,160);layout->addWidget(upper,1);
        auto* row=new QHBoxLayout;
        crossings_->setChecked(true);row->addWidget(crossings_);
        auto* build=new QPushButton(tr("Create nodes and members"));row->addWidget(build);
        row->addStretch();
        view_mode_->addItems({"3D","XY","XZ","YZ"});row->addWidget(view_mode_);
        connect(view_mode_,&QComboBox::currentIndexChanged,this,[this](int i){view_->projection=i;view_->update();});
        layout->addLayout(row);
        nodes_->setObjectName("trussNodes");members_->setObjectName("trussMembers");
        calculate_->setObjectName("trussCalculate");build->setObjectName("trussBuild");
        nodes_->setColumnCount(16);nodes_->setHorizontalHeaderLabels({"X [mm]","Y [mm]","Z [mm]",
            tr("Fix X"),tr("Fix Y"),tr("Fix Z"),"Fx [N]","Fy [N]","Fz [N]",
            "Ux [mm]","Uy [mm]","Uz [mm]","Rx [N]","Ry [N]","Rz [N]",tr("Show symbols")});
        members_->setColumnCount(6);
        members_->setHorizontalHeaderLabels({tr("Od"),tr("Do"),"L [mm]","E [MPa]","A [mm²]","N [N]"});
        moments_->setObjectName("trussMoments");sections_->setObjectName("trussSections");
        moments_->setColumnCount(12);
        moments_->setHorizontalHeaderLabels({"Mx [N·mm]","My [N·mm]","Mz [N·mm]",
            tr("Fix θx"),tr("Fix θy"),tr("Fix θz"),"θx [rad]","θy [rad]","θz [rad]",
            "RMx [N·mm]","RMy [N·mm]","RMz [N·mm]"});
        sections_->setColumnCount(11);
        sections_->setHorizontalHeaderLabels({"G [MPa]","Iy [mm⁴]","Iz [mm⁴]","J [mm⁴]",tr("Roll [°]"),
            "M1x [N·mm]","M1y [N·mm]","M1z [N·mm]","M2x [N·mm]","M2y [N·mm]","M2z [N·mm]"});
        for(auto* table:{nodes_,members_,moments_,sections_}) {
            table->horizontalHeader()->setDefaultSectionSize(table==moments_||table==sections_?120:92);
            connect(table,&QTableWidget::cellChanged,this,[this,table](int row,int column){
                if(table!=nodes_||column!=15)reset_result();
                if((table==nodes_||table==moments_)&&row>=0&&row<int(view_->markers.size())){
                    auto& marker=view_->markers[row];
                    try{read_joint(marker,row);}catch(const std::exception&){marker.visible=false;}
                    view_->update();
                }
            });
            connect(table,&QTableWidget::currentCellChanged,this,[this,table](int i,int,int,int){
                view_->node=table==nodes_||table==moments_?i:-1;view_->member=table==members_||table==sections_?i:-1;view_->update();
            });
        }
        tabs_->addTab(nodes_,tr("Nodes and loads"));tabs_->addTab(members_,tr("Members and forces"));
        tabs_->addTab(moments_,tr("Nodal moments"));tabs_->addTab(sections_,tr("Sections and end moments"));
        connect(frame_,&QCheckBox::toggled,this,[this]{show_mode();});
        show_mode();
        layout->addWidget(tabs_,1);
        auto* actions=new QHBoxLayout;
        status_->setWordWrap(true);actions->addWidget(status_,1);
        auto* fix=new QPushButton(tr("Fix Z at all nodes"));actions->addWidget(fix);
        connect(fix,&QPushButton::clicked,this,[this]{
            for(int i=0;i<nodes_->rowCount();++i)nodes_->item(i,5)->setCheckState(Qt::Checked);
        });
        actions->addWidget(calculate_);layout->addLayout(actions);
        connect(calculate_,&QPushButton::clicked,this,[this]{calculate();});
        const auto controls=[this,build,fix]{
            const bool ready=!view_->mesh.nodes.empty();
            tree_->setEnabled(!ready);crossings_->setEnabled(!ready);fix->setEnabled(ready);
            buttons()->button(QDialogButtonBox::Ok)->setEnabled(ready);
            build->setText(ready?tr("Reset study and change sketches"):tr("Create nodes and members"));
        };
        connect(build,&QPushButton::clicked,this,[this,controls]{
            if(view_->mesh.nodes.empty())build_mesh();
            else reset_mesh();
            controls();
        });
        calculate_->setEnabled(false);fix->setEnabled(false);
        if(edit_.initial){
            restore();
            if(!restored_)status_->setText(tr("Some sketch references changed. Check the selection and reassign the loads. Cancel keeps the saved inputs."));
        }else if(sources_.empty())status_->setText(tr("No usable straight sketch segments."));
        else if(sources_.size()==1&&sources_[0].path.empty())tree_->topLevelItem(0)->setExpanded(true);
        controls();
    }
};
inline void open(workspace::Workspace& live,QDialog*& slot,QWidget* parent,std::function<void()> changed){
    if(slot)return;
    auto* dialog=new Dialog(live,parent,std::move(changed));
    slot=dialog;
    QObject::connect(dialog,&QObject::destroyed,parent,[&slot,dialog]{if(slot==dialog)slot=nullptr;});
    dialog->show();
}
} // namespace zima::app::wire_study
