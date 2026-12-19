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
#include <cmath>

namespace zima::app::wire_study {
namespace wire=workspace::truss;
class Diagram final : public QWidget {
public:
    wire::Mesh mesh;
    std::vector<double> forces;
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
        const auto zoom=std::min((width()-56)/std::max(1e-10,bounds.width()),
                                 (height()-56)/std::max(1e-10,bounds.height()));
        for(auto& q:points)q=(q-bounds.center())*zoom+QPointF(width()*.5,height()*.5);
        for(std::size_t i=0;i<mesh.members.size();++i){
            const auto& m=mesh.members[i];
            auto color=palette().text().color();
            if(i<forces.size()&&forces[i]!=0.)color=forces[i]>0?QColor("#1592d0"):QColor("#df7032");
            p.setPen(QPen(color,int(i)==member?5:2));p.drawLine(points[m.a],points[m.b]);
        }
        for(int i=0;i<points.size();++i){
            p.setPen(palette().text().color());
            p.setBrush(i==node?palette().highlight():palette().base());
            const qreal radius=i==node?7:4;
            p.drawEllipse(points[i],radius,radius);
            if(i==node||points.size()<=80)p.drawText(points[i]+QPointF(5,-6),QString::number(i+1));
        }
    }
};

// A private, read-only inspector. Closing it publishes no model history.
class Dialog final : public ui::PropertiesSubWindow {
    const workspace::Workspace& live_;
    std::string root_;
    std::vector<wire::Occurrence> sources_;
    std::vector<std::vector<wire::SketchInput>> inputs_;
    QTreeWidget* tree_=new QTreeWidget;
    Diagram* view_=new Diagram;
    QTableWidget *nodes_=new QTableWidget, *members_=new QTableWidget;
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
        const QSignalBlocker a(nodes_),b(members_);
        for(int i=0;i<nodes_->rowCount();++i)for(int c=9;c<15;++c)delete nodes_->takeItem(i,c);
        for(int i=0;i<members_->rowCount();++i)delete members_->takeItem(i,5);
        view_->forces.clear();view_->update();status_->clear();
    }
    void reset_mesh(){
        solved_=false;view_->forces.clear();view_->mesh={};view_->update();
        view_->node=view_->member=-1;
        nodes_->setRowCount(0);members_->setRowCount(0);
        calculate_->setEnabled(false);status_->clear();
    }
    void build_mesh(){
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
            const QSignalBlocker a(nodes_),b(members_);
            nodes_->setRowCount(int(mesh.nodes.size()));members_->setRowCount(int(mesh.members.size()));
            for(int i=0;i<nodes_->rowCount();++i){
                const auto p=mesh.nodes[i];
                cell(nodes_,i,0,number(p.x));cell(nodes_,i,1,number(p.y));cell(nodes_,i,2,number(p.z));
                for(int c=3;c<6;++c){
                    cell(nodes_,i,c,{});
                    nodes_->item(i,c)->setCheckState(Qt::Unchecked);
                    cell(nodes_,i,c+3,"0",true);
                }
            }
            for(int i=0;i<members_->rowCount();++i){
                const auto& m=mesh.members[i];
                cell(members_,i,0,QString::number(m.a+1));cell(members_,i,1,QString::number(m.b+1));
                const auto a=mesh.nodes[m.a],b=mesh.nodes[m.b];
                cell(members_,i,2,number(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)));
                cell(members_,i,3,"210000",true);cell(members_,i,4,"100",true);
                members_->item(i,0)->setToolTip(text(m.source.occurrence+"\n"+m.source.sketch+"\n"+m.source.segment));
            }
            calculate_->setEnabled(true);view_->update();tabs_->setCurrentIndex(0);
            status_->setText(tr("Set restraints, forces, Young’s modulus E and area A. Check the example values."));
        } catch(const std::exception&){reset_mesh();status_->setText(tr("Check for overlapping or zero-length segments."));}
    }
    void calculate(){
        reset_result();
        try{
            std::vector<wire::Condition> conditions(nodes_->rowCount());
            for(int i=0;i<nodes_->rowCount();++i)for(int j=0;j<3;++j) {
                conditions[i].fixed[j]=nodes_->item(i,j+3)->checkState()==Qt::Checked;
                conditions[i].force_N[j]=value(nodes_->item(i,j+6));
            }
            std::vector<wire::Section> sections;
            for(int i=0;i<members_->rowCount();++i)
                sections.push_back({value(members_->item(i,3)),value(members_->item(i,4))});
            const auto& mesh=view_->mesh;
            auto solution=ui::run_background_task([&mesh,&sections,&conditions]{return wire::solve(mesh,sections,conditions);});
            const QSignalBlocker a(nodes_),b(members_);
            for(int i=0;i<nodes_->rowCount();++i)for(int j=0;j<3;++j) {
                cell(nodes_,i,9+j,number(solution.displacement_mm[i][j]));
                cell(nodes_,i,12+j,number(solution.reaction_N[i][j]));
            }
            for(int i=0;i<members_->rowCount();++i)cell(members_,i,5,number(solution.axial_N[i]));
            view_->forces=std::move(solution.axial_N);view_->update();solved_=true;
            status_->setText(tr("Blue = tension (+), orange = compression (−). U = displacement, R = reaction."));
        }catch(const std::domain_error&){status_->setText(tr("Unstable truss. Check restraints in all three directions."));}
         catch(const std::exception&){status_->setText(tr("Check loads, dimensions and positive values of E and A."));}
    }
    bool submit() override {return true;}
public:
    Dialog(const workspace::Workspace& live,QWidget* parent)
        :PropertiesSubWindow(tr("Truss from sketches…"),parent),live_(live),root_(live.active_document_id()),
         sources_(wire::occurrences(live,root_)),inputs_(sources_.size()){
        setObjectName("sketchTrussDialog");set_centered_on_show();set_initial_size({1040,760});
        setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        auto* layout=content_layout();
        auto* note=new QLabel(tr("Temporary study of straight segments with pin joints. Closing discards the study."));
        note->setWordWrap(true);layout->addWidget(note);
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
        auto* view=new QComboBox;view->addItems({"3D","XY","XZ","YZ"});row->addWidget(view);
        connect(view,&QComboBox::currentIndexChanged,this,[this](int i){view_->projection=i;view_->update();});
        layout->addLayout(row);
        nodes_->setColumnCount(15);nodes_->setHorizontalHeaderLabels({"X [mm]","Y [mm]","Z [mm]",
            tr("Fix X"),tr("Fix Y"),tr("Fix Z"),"Fx [N]","Fy [N]","Fz [N]",
            "Ux [mm]","Uy [mm]","Uz [mm]","Rx [N]","Ry [N]","Rz [N]"});
        members_->setColumnCount(6);
        members_->setHorizontalHeaderLabels({tr("Od"),tr("Do"),"L [mm]","E [MPa]","A [mm²]","N [N]"});
        for(auto* table:{nodes_,members_}) {
            table->horizontalHeader()->setDefaultSectionSize(92);
            connect(table,&QTableWidget::cellChanged,this,[this]{reset_result();});
            connect(table,&QTableWidget::currentCellChanged,this,[this,table](int i,int,int,int){
                view_->node=table==nodes_?i:-1;view_->member=table==members_?i:-1;view_->update();
            });
        }
        tabs_->addTab(nodes_,tr("Nodes and loads"));tabs_->addTab(members_,tr("Members and forces"));
        layout->addWidget(tabs_,1);
        auto* actions=new QHBoxLayout;
        status_->setWordWrap(true);actions->addWidget(status_,1);
        auto* fix=new QPushButton(tr("Fix Z at all nodes"));actions->addWidget(fix);
        connect(fix,&QPushButton::clicked,this,[this]{
            for(int i=0;i<nodes_->rowCount();++i)nodes_->item(i,5)->setCheckState(Qt::Checked);
        });
        actions->addWidget(calculate_);layout->addLayout(actions);
        connect(calculate_,&QPushButton::clicked,this,[this]{calculate();});
        connect(build,&QPushButton::clicked,this,[this,build,fix]{
            if(view_->mesh.nodes.empty())build_mesh();
            else reset_mesh();
            const bool ready=!view_->mesh.nodes.empty();
            tree_->setEnabled(!ready);crossings_->setEnabled(!ready);fix->setEnabled(ready);
            build->setText(ready?tr("Reset study and change sketches"):tr("Create nodes and members"));
        });
        calculate_->setEnabled(false);fix->setEnabled(false);
        if(sources_.empty())status_->setText(tr("No usable straight sketch segments."));
        else if(sources_.size()==1&&sources_[0].path.empty())tree_->topLevelItem(0)->setExpanded(true);
    }
};
inline void open(const workspace::Workspace& live,QDialog*& slot,QWidget* parent){
    if(slot)return;
    auto* dialog=new Dialog(live,parent);
    slot=dialog;
    QObject::connect(dialog,&QObject::destroyed,parent,[&slot,dialog]{if(slot==dialog)slot=nullptr;});
    dialog->show();
}
} // namespace zima::app::wire_study
