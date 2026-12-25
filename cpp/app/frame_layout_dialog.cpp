#include "assembly_workspace_window.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/frame_parts.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace zima::app {
namespace {
namespace fr=workspace::frame;
using fr::Joint;
QString position_number(int i){return QString::number(i+1).rightJustified(2,'0');}
QString stock_name(const fr::Settings& s){return QString::fromStdString(s.section.stock);}
class PlanView final : public QWidget {
public:
    fr::Layout graph;
    std::vector<fr::Member> members;
    std::map<int,QPointF> marks;
    int selected=-1,active=-1;
    std::function<void(int)> choose;
    PlanView(){setMinimumSize(250,160);setObjectName("framePlan");}
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()!=Qt::LeftButton)return;
        double best=13.;
        int node=-1;
        for(auto [i,p]:marks){
            auto d=QLineF(p,e->position()).length();
            if(d<best){best=d;node=i;}
        }
        if(node>=0)choose(node);
    }
    void paintEvent(QPaintEvent*) override {
        using namespace kernel;
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        p.setRenderHint(QPainter::Antialiasing);
        marks.clear();
        if(graph.lines.empty())return;
        auto y=dimension_sub(Vec3{0,0,1},dimension_scale(graph.normal,graph.normal.z));
        if(std::hypot(y.x,y.y,y.z)<1.e-8)y={0,1,0};
        y=dimension_unit(y);
        const auto x=dimension_unit(dimension_cross(y,graph.normal));
        const auto project=[&](Vec3 v){
            v=dimension_sub(v,graph.nodes.front().location);
            return QPointF(dimension_dot(v,x),-dimension_dot(v,y));
        };
        QRectF box;
        for(const auto& m:members)for(auto v:m.outline)box|=QRectF(project(v),QSizeF(.01,.01));
        for(auto& n:graph.nodes)box|=QRectF(project(n.location),QSizeF(.01,.01));
        double factor=std::min((width()-48.)/box.width(),(height()-48.)/box.height());
        auto map=[&](Vec3 v){return QPointF(rect().center())+(project(v)-box.center())*factor;};
        const auto color=palette().highlight().color();
        if(members.empty()){
            for(int i=0;i<int(graph.lines.size());++i){
                const auto& line=graph.lines[i];
                const QLineF axis(map(line.a),map(line.b));
                p.setPen(QPen(i==selected?color:palette().text().color(),i==selected?2.:1.));
                p.drawLine(axis);
                p.drawText(axis.center()+QPointF(5,-5),position_number(i));
            }
        }
        for(int i=0;i<int(members.size());++i){
            const auto& m=members[i];
            p.setPen(QPen(m.manual?QColor("#e87447"):i==selected?color:palette().text().color(),i==selected?2.:1.));
            QPolygonF shape;
            for(const auto& v:m.outline)shape<<map(v);
            p.drawPolygon(shape);
            auto centre=map(m.midpoint);
            p.fillRect(QRectF(centre-QPointF(15,9),QSizeF(30,18)),palette().base());
            p.drawText(QRectF(centre-QPointF(15,10),QSizeF(30,20)),Qt::AlignCenter,position_number(i));
        }
        for(int i=0;i<int(graph.nodes.size());++i){
            if(graph.nodes[i].kind==Joint::Free&&graph.nodes[i].sources.size()>1)continue;
            const auto where=map(graph.nodes[i].location);
            marks[i]=where;
            p.setBrush(i==active?color:palette().base().color());
            p.setPen(QPen(color,2));
            p.drawEllipse(where,5.,5.);
        }
    }
};

class FrameDialog final : public ui::PropertiesSubWindow {
    std::vector<workspace::truss::SketchInput> inputs;
    std::vector<fr::Section> stock;
    std::map<fr::Position,fr::Settings> edits;
    std::map<fr::Position,fr::Position> pairs;
    std::vector<std::size_t> suggestions;
    fr::Settings defaults;
    QTreeWidget* tree=new QTreeWidget;
    QTreeWidgetItem *sketches=new QTreeWidgetItem(tree),*segments=new QTreeWidgetItem(tree),*nodes=new QTreeWidgetItem(tree);
    PlanView* view=new PlanView;
    QTableWidget* rows=new QTableWidget;
    QTabWidget* modes=new QTabWidget;
    QLabel* status=new QLabel;
    QComboBox *profile=new QComboBox,*joint=new QComboBox,*master=new QComboBox;
    QDoubleSpinBox *gap=new QDoubleSpinBox,*first=new QDoubleSpinBox,*last=new QDoubleSpinBox;
    QCheckBox* turn=new QCheckBox(tr("Rotate 90°"));
    QPushButton* accept_pairs=new QPushButton(tr("Use matches"));
    bool busy{};
    using SourceKey=std::pair<std::string,std::string>;
    using Commit=std::function<void(assembly::FrameDefinition,std::span<const fr::Member>,const fr::StockPaths&)>;
    assembly::FrameDefinition original;
    Commit commit;
    fr::StockPaths paths;
    std::map<SourceKey,assembly::FramePosition> cached;
    std::map<std::vector<std::string>,double> gaps;
    std::vector<std::string> selected;
    bool missing{};
    static SourceKey key(const fr::Line& l){return {l.source.sketch,l.source.segment};}
    std::vector<std::string> supports(std::size_t node) const{
        const auto& g=view->graph;
        std::vector<std::string> ids;
        for(auto i:g.nodes[node].sources){
            const auto& p=cached.at(key(g.lines[i]));
            const auto& stops=g.stations[i];
            ids.push_back(p.occurrence+"/"+(stops.front()==node?p.first_point:stops.back()==node?p.last_point:"through"));
        }
        std::ranges::sort(ids);
        return ids;
    }
    void remember(){
        const auto& g=view->graph;
        for(std::size_t i=0;i<g.lines.size();++i){
            auto& p=cached.at(key(g.lines[i]));
            const fr::Position pos{i,g.stations[i].front(),g.stations[i].back()};
            const auto& s=edits.contains(pos)?edits.at(pos):defaults;
            p.section=s.section.stock;p.width=s.section.width_mm;p.height=s.section.height_mm;
            p.quarter_turn=s.quarter_turn;p.corrections=s.correction_mm;
            p.master=pairs.contains(pos)?cached.at(key(g.lines.at(pairs.at(pos).source))).occurrence:"";
        }
        for(std::size_t i=0;i<g.nodes.size();++i)if(g.nodes[i].kind!=Joint::Free)
            gaps[supports(i)]=g.nodes[i].gap_mm;
    }
    void restore(){
        auto& g=view->graph;
        std::map<std::string,fr::Position> ids;
        for(std::size_t i=0;i<g.lines.size();++i){
            const auto& l=g.lines[i];
            auto& p=cached[key(l)];
            const fr::Position pos{i,g.stations[i].front(),g.stations[i].back()};
            if(p.occurrence.empty())p.occurrence=kernel::make_stable_id();
            if(p.first_point==l.second_point&&p.last_point==l.first_point)std::swap(p.corrections[0],p.corrections[1]);
            p.sketch=l.source.sketch;p.segment=l.source.segment;
            p.first_point=l.first_point;p.last_point=l.second_point;
            p.first=l.a;p.last=l.b;
            if(!p.section.empty())edits[pos]={{p.section,p.width,p.height},p.corrections,p.quarter_turn};
            if(!p.master.empty()&&ids.contains(p.master))pairs[pos]=ids.at(p.master);
            ids.emplace(p.occurrence,pos);
        }
        for(std::size_t i=0;i<g.nodes.size();++i)if(g.nodes[i].kind!=Joint::Free){
            const auto it=gaps.find(supports(i));
            if(it!=gaps.end())g.nodes[i].gap_mm=it->second;
        }
    }
    bool submit() override{
        if(missing){show_submission_error(tr("Missing sketch geometry. Restore the sketch or deselect it to keep its parts independent."));return false;}
        if(view->graph.lines.empty()||stock.empty()){show_submission_error(status->text());return false;}
        remember();
        const auto members=fr::solve(view->graph,defaults,edits);
        assembly::FrameDefinition frame;
        frame.id=original.id;frame.sketches=selected;
        int errors=0;
        for(const auto& m:members){
            const auto pos=m.position;
            auto p=cached.at(key(view->graph.lines[pos.source]));
            if(m.manual||!paths.contains(p.section)||(pairs.contains(pos)&&
                    (pairs.contains(pairs.at(pos))||!fr::match(members[pairs.at(pos).source],m))))++errors;
            p.reach=m.reach_mm;p.slope=m.slope;
            frame.positions.push_back(std::move(p));
        }
        if(errors){show_submission_error(tr("Positions to review: %1").arg(errors));return false;}
        for(std::size_t i=0;i<view->graph.nodes.size();++i)if(view->graph.nodes[i].gap_mm>0)
            frame.gaps.push_back({supports(i),view->graph.nodes[i].gap_mm});
        if(frame==original)return true;
        try{commit(std::move(frame),members,paths);return true;}
        catch(const std::exception& e){
            qWarning()<<"Frame structure:"<<e.what();
            const std::string_view error(e.what());
            show_submission_error(error=="Frame source changed."?tr("Frame source changed."):
                error=="Save the assembly first."?tr("Save the assembly first."):
                tr("Cannot create frame parts. Check the sections, cuts and output folder."));
            return false;
        }
    }
    void load_sections(const FileManagerPreferences& preferences){
        const QRegularExpression pattern("^(SHS|RHS)-EN10219-2-([0-9.]+)x([0-9.]+)x([0-9.]+)-L200[.]prtz$");
        for(const auto& source:preferences.sources)if(source.enabled&&source.id=="engineering_tables"&&!source.resolved_path.isEmpty()){
            for(const auto& folder:{"01-SHS","02-RHS"}){
                QDir dir(QDir(source.resolved_path).filePath(QString("15-SEMI-FINISHED/16-HOLLOW-SECTIONS/")+folder));
                for(const auto& name:dir.entryList({"*.prtz"},QDir::Files,QDir::Name)){
                    auto m=pattern.match(name);
                    if(!m.hasMatch())continue;
                    const double h=m.captured(2).toDouble(),b=m.captured(3).toDouble(),t=m.captured(4).toDouble();
                    if(std::min(h,b)<=2*t||t<=0.)continue;
                    const auto label=QString("%1 %2×%3×%4").arg(m.captured(1)).arg(h).arg(b).arg(t);
                    paths[label.toStdString()]=std::filesystem::path(dir.absoluteFilePath(name).toStdU16String());
                    stock.push_back({label.toStdString(),h,b});profile->addItem(label);
                    if(h==40&&b==40&&t==3)defaults.section=stock.back();
                }
            }
        }
        if(!stock.empty()&&defaults.section.stock.empty())defaults.section=stock.front();
    }
    void rebuild(){
        if(busy)return;
        QScopedValueRollback guard(busy,true);
        const QSignalBlocker block(tree);
        qDeleteAll(segments->takeChildren());qDeleteAll(nodes->takeChildren());
        remember();selected.clear();missing=false;
        edits.clear();pairs.clear();suggestions.clear();
        view->selected=-1;modes->setCurrentIndex(0);rows->setRowCount(0);
        view->graph={};view->members.clear();joint->clear();view->active=-1;
        std::vector<fr::Line> lines;
        bool arcs=false;
        for(int i=0;i<sketches->childCount();++i)if(sketches->child(i)->checkState(0)==Qt::Checked){
            selected.push_back(inputs[i].id);
            for(const auto& line:inputs[i].lines)if(line.arc.sweep)arcs=true;else lines.push_back(line);
        }
        std::map<SourceKey,std::size_t> order;
        for(const auto& p:original.positions)order.emplace(SourceKey{p.sketch,p.segment},order.size());
        const auto rank=[&](const auto& l){const auto it=order.find(key(l));return it==order.end()?order.size():it->second;};
        std::ranges::stable_sort(lines,{},rank);
        std::set<SourceKey> present;
        for(const auto& l:lines)present.insert(key(l));
        for(const auto& p:original.positions)
            if(std::ranges::find(selected,p.sketch)!=selected.end()&&!present.contains({p.sketch,p.segment}))missing=true;
        if(!lines.empty()&&!arcs){
            try{view->graph=fr::prepare(lines);}
            catch(const std::invalid_argument&){}
        }
        for(int i=0;i<int(view->graph.lines.size());++i){
            const auto& line=view->graph.lines[i];
            const auto delta=kernel::dimension_sub(line.a,line.b);
            auto* item=new QTreeWidgetItem(segments,{tr("Line %1").arg(position_number(i))+"  ·  "+
                QLocale().toString(std::hypot(delta.x,delta.y,delta.z),'f',2)+" mm"});
            for(const auto& sk:inputs)if(line.source.sketch==sk.id)item->setToolTip(0,QString::fromStdString(sk.name));
        }
        restore();
        int number=0;
        for(int i=0;i<int(view->graph.nodes.size());++i){
            const auto& n=view->graph.nodes[i];
            if(n.kind==Joint::Free&&n.sources.size()>1)continue;
            auto label=n.kind==Joint::Free?tr("Endpoint"):n.kind==Joint::Mitre?tr("Mitre"):n.kind==Joint::Tee?tr("T joint"):
                n.kind==Joint::Cross?tr("Cross joint"):tr("Manual trim");
            if(n.through)label+=" · "+tr("Through line %1").arg(position_number(int(*n.through)));
            const auto title=position_number(number++)+" · "+label;
            auto* item=new QTreeWidgetItem(nodes,{title});
            item->setData(0,Qt::UserRole,i);
            const auto& v=n.location;
            item->setToolTip(0,QString("(%1, %2, %3) mm").arg(v.x).arg(v.y).arg(v.z));
            if(n.kind!=Joint::Free)joint->addItem(title,i);
        }
        const bool ok=!view->graph.lines.empty();
        segments->setExpanded(true);nodes->setExpanded(true);
        modes->setTabEnabled(1,ok&&!stock.empty());modes->setTabEnabled(2,ok&&!stock.empty());
        if(ok)network();
        else{
            rows->setRowCount(0);
            status->setText(arcs?tr("Choose sketches with straight segments only."):
                lines.empty()?tr("Select one or more sketches."):tr("Check the working plane and overlapping segments."));
            view->update();
        }
        if(missing)status->setText(tr("Missing sketch geometry. Restore the sketch or deselect it to keep its parts independent."));
    }
    void network(){
        view->members.clear();rows->hide();
        status->setText(stock.empty()?tr("No SHS or RHS stock in Engineering Tables."):
            tr("%1 members · %2 nodes").arg(segments->childCount()).arg(nodes->childCount()));
        view->update();
    }
    void calculate(){
        QScopedValueRollback guard(busy,true);
        suggestions.clear();accept_pairs->setEnabled(false);
        view->members=fr::solve(view->graph,defaults,edits);
        refresh();
    }
    void refresh(){
        QScopedValueRollback guard(busy,true);
        const auto& members=view->members;
        if(members.empty())return;
        const auto current=std::clamp(rows->currentRow(),0,int(members.size()-1));
        const bool post=modes->currentIndex()==2;
        rows->setColumnCount(5);rows->setRowCount(int(members.size()));
        rows->setHorizontalHeaderLabels({tr("Position"),tr("Section"),tr("Blank [mm]"),
            post?tr("Assigned part"):tr("Side 1 [mm]"),post?tr("Match"):tr("Side 2 [mm]")});
        std::map<fr::Position,int> index;
        for(int i=0;i<int(members.size());++i)index[members[i].position]=i;
        int unique=0,errors=0;
        for(int i=0;i<int(members.size());++i){
            const auto& m=members[i];
            const auto pair=pairs.find(m.position);
            const auto other=pair==pairs.end()?index.end():index.find(pair->second);
            const int target=other==index.end()?i:other->second;
            const bool mismatch=pair!=pairs.end()&&(other==index.end()||pairs.contains(other->first)||!fr::match(members[target],m));
            const bool bad=mismatch||m.manual||!paths.contains(m.settings.section.stock);
            if(pair==pairs.end())++unique;
            if(bad)++errors;
            const auto fmt=[&](double v){return m.manual?QString("—"):QLocale().toString(v,'f',3);};
            auto key=[&](int n){return tr("Profile %1").arg(position_number(n));};
            QString state=m.manual?tr("Manual trim"):mismatch?tr("Mismatch"):
                !suggestions.empty()&&suggestions[i]!=std::size_t(i)?key(int(suggestions[i])):
                target!=i?tr("Paired"):QString("—");
            const QStringList cells{position_number(i),stock_name(m.settings)+(m.settings.quarter_turn?"  90°":""),fmt(m.blank_mm()),
                post?key(target):fmt(m.reach_mm[0]),post?state:fmt(m.reach_mm[1])};
            for(int j=0;j<cells.size();++j){
                auto* item=new QTableWidgetItem(cells[j]);
                if(bad)item->setForeground(QColor("#e87447"));
                rows->setItem(i,j,item);
            }
        }
        status->setText(errors?tr("Positions to review: %1").arg(errors):
            tr("%1 positions · %2 distinct parts").arg(members.size()).arg(unique));
        rows->setCurrentCell(current,0);
        fields();
    }
    void fields(){
        QScopedValueRollback guard(busy,true);
        int row=rows->currentRow();
        if(row<0||row>=int(view->members.size()))return;
        const auto& m=view->members[row];
        view->selected=row;
        profile->setCurrentIndex(profile->findText(stock_name(m.settings)));turn->setChecked(m.settings.quarter_turn);
        first->setValue(m.settings.correction_mm[0]);last->setValue(m.settings.correction_mm[1]);
        master->clear();master->addItem(tr("Independent"),row);
        for(int i=0;i<row;++i)if(!pairs.contains(view->members[i].position)&&fr::match(view->members[i],m)){
            master->addItem(tr("Profile %1").arg(position_number(i)),i);
            if(auto it=pairs.find(m.position);it!=pairs.end()&&it->second==view->members[i].position)
                master->setCurrentIndex(master->count()-1);
        }
        if(pairs.contains(m.position)&&master->currentIndex()==0)master->setCurrentIndex(-1);
        view->active=joint->currentIndex()<0?-1:joint->currentData().toInt();
        if(view->active>=0){
            auto& n=view->graph.nodes[view->active];
            gap->setValue(n.gap_mm);
            gap->setEnabled(n.kind==Joint::Mitre||n.through.has_value());
        }else gap->setEnabled(false);
        view->update();
    }
public:
    FrameDialog(QWidget* parent,const FileManagerPreferences& preferences,std::vector<workspace::truss::SketchInput> sources,
            assembly::FrameDefinition saved,Commit callback)
        :PropertiesSubWindow(tr("Frame structure"),parent),inputs(std::move(sources)),original(std::move(saved)),commit(std::move(callback)){
        for(const auto& p:original.positions)cached.emplace(SourceKey{p.sketch,p.segment},p);
        for(const auto& g:original.gaps)gaps[g.supports]=g.distance;
        for(const auto& id:original.sketches)if(std::ranges::none_of(inputs,[&](const auto& s){return s.id==id;}))
            inputs.push_back({tr("Missing sketch").toStdString(),id});
        setObjectName("frameLayoutDialog");setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({940,730});setProperty("expandBottomTable",true);
        load_sections(preferences);
        auto* body=content_layout();
        auto* note=new QLabel(tr("OK creates the parts beside the saved assembly. Deselected sketches keep their parts as independent components."));
        note->setWordWrap(true);body->addWidget(note);
        auto* top=new QHBoxLayout;
        tree->setObjectName("frameSources");tree->setHeaderHidden(true);tree->setMinimumWidth(270);
        tree->setMaximumWidth(340);tree->setMinimumHeight(220);tree->setUniformRowHeights(true);
        sketches->setText(0,tr("Sketches"));segments->setText(0,tr("Members"));nodes->setText(0,tr("Nodes"));
        sketches->setExpanded(true);
        top->addWidget(tree);top->addWidget(view,1);
        body->addLayout(top,2);
        for(const auto& sk:inputs){
            auto* item=new QTreeWidgetItem(sketches,{QString::fromStdString(sk.name.empty()?sk.id:sk.name)});
            const auto checked=original.sketches.empty()?inputs.size()==1:std::ranges::find(original.sketches,sk.id)!=original.sketches.end();
            item->setCheckState(0,checked?Qt::Checked:Qt::Unchecked);
        }
        auto* solver=new QWidget;
        auto* controls=new QGridLayout(solver);
        auto* post=new QWidget;
        auto* pairing=new QHBoxLayout(post);
        modes->setObjectName("frameModes");
        auto* help=new QLabel(tr("One sketch segment makes one member. Split a segment in the source sketch to end it at a joint."));
        help->setWordWrap(true);help->setMargin(8);
        modes->addTab(help,tr("Network"));
        modes->addTab(solver,tr("Joint solver"));modes->addTab(post,tr("Postprocessing"));
        body->addWidget(modes);
        auto field=[&](int row,int column,const QString& name,QWidget* widget){
            controls->addWidget(new QLabel(name),row,column);
            controls->addWidget(widget,row,column+1);
        };
        auto* all=new QPushButton(tr("Assign to all"));
        profile->setObjectName("frameSection");profile->setMinimumContentsLength(14);
        profile->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        field(0,0,tr("Section"),profile);controls->addWidget(turn,0,2,1,2);controls->addWidget(all,0,4,1,2);
        for(auto* value:{gap,first,last}){
            value->setRange(value==gap?0.:-1.e6,1.e6);
            value->setDecimals(3);value->setSuffix(" mm");value->setKeyboardTracking(false);
        }
        joint->setObjectName("frameJoint");
        gap->setObjectName("frameGap");first->setObjectName("frameFirst");last->setObjectName("frameLast");
        controls->addWidget(new QLabel(tr("Joint")),1,0);controls->addWidget(joint,1,1,1,3);field(1,4,tr("Weld gap"),gap);
        field(2,0,tr("Correction 1"),first);field(2,2,tr("Correction 2"),last);
        auto* find=new QPushButton(tr("Find matches"));find->setObjectName("frameFind");
        accept_pairs->setObjectName("frameUse");master->setObjectName("frameMaster");
        pairing->addWidget(new QLabel(tr("Assigned part")));pairing->addWidget(master,1);
        pairing->addWidget(find);pairing->addWidget(accept_pairs);
        rows->setObjectName("framePositions");
        rows->setSelectionBehavior(QAbstractItemView::SelectRows);
        rows->setSelectionMode(QAbstractItemView::SingleSelection);
        rows->setEditTriggers(QAbstractItemView::NoEditTriggers);
        rows->verticalHeader()->hide();rows->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        body->addWidget(rows,1);body->addWidget(status);
        rows->hide();
        connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem* item){
            if(item->parent()==sketches)rebuild();
        });
        connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){
            if(busy||!item)return;
            if(item->parent()==segments){
                view->selected=segments->indexOfChild(item);
                if(!view->members.empty())rows->setCurrentCell(view->selected,0);
                view->update();
            }else if(item->parent()==nodes){
                view->active=item->data(0,Qt::UserRole).toInt();
                const int idx=joint->findData(view->active);
                if(idx>=0)joint->setCurrentIndex(idx);
                view->update();
            }
        });
        connect(rows,&QTableWidget::currentCellChanged,this,[this]{if(!busy)fields();});
        connect(modes,&QTabWidget::currentChanged,this,[this](int tab){
            if(busy)return;
            if(!tab){network();return;}
            rows->show();
            if(view->members.empty()){
                const int selected=view->selected;
                calculate();
                if(selected>=0)rows->setCurrentCell(selected,0);
            }else refresh();
        });
        view->choose=[this](int i){
            for(int j=0;j<nodes->childCount();++j)
                if(nodes->child(j)->data(0,Qt::UserRole).toInt()==i)tree->setCurrentItem(nodes->child(j));
        };
        connect(joint,&QComboBox::currentIndexChanged,this,[this]{if(!busy)fields();});
        auto change=[this]{
            if(busy||view->selected<0||profile->currentIndex()<0||view->members.empty())return;
            auto& m=view->members.at(view->selected);
            edits[m.position]={stock.at(profile->currentIndex()),{first->value(),last->value()},turn->isChecked()};
            calculate();
        };
        connect(first,&QDoubleSpinBox::valueChanged,this,change);connect(last,&QDoubleSpinBox::valueChanged,this,change);
        connect(turn,&QCheckBox::toggled,this,change);connect(profile,&QComboBox::currentIndexChanged,this,change);
        connect(all,&QPushButton::clicked,this,[this]{
            if(profile->currentIndex()<0)return;
            defaults.section=stock.at(profile->currentIndex());defaults.quarter_turn=turn->isChecked();
            for(auto& [key,s]:edits){s.section=defaults.section;s.quarter_turn=defaults.quarter_turn;}
            calculate();
        });
        connect(gap,&QDoubleSpinBox::valueChanged,this,[this](double v){
            if(!busy&&view->active>=0){view->graph.nodes.at(view->active).gap_mm=v;calculate();}
        });
        connect(master,&QComboBox::activated,this,[this]{
            const int target=master->currentData().toInt();
            const auto key=view->members.at(view->selected).position;
            if(target==view->selected)pairs.erase(key);
            else pairs[key]=view->members.at(target).position;
            suggestions.clear();accept_pairs->setEnabled(false);refresh();
        });
        connect(find,&QPushButton::clicked,this,[this]{
            suggestions=fr::find_matches(view->members);accept_pairs->setEnabled(true);refresh();
        });
        connect(accept_pairs,&QPushButton::clicked,this,[this]{
            if(suggestions.size()!=view->members.size())return;
            pairs.clear();
            for(std::size_t i=0;i<suggestions.size();++i)if(i!=suggestions[i])
                pairs[view->members[i].position]=view->members[suggestions[i]].position;
            suggestions.clear();accept_pairs->setEnabled(false);refresh();
        });
        rebuild();
    }
};
}

void AssemblyWorkspaceWindow::show_frame_layout(const std::string& frame_id){
    if(properties_dialog_||!active_sketch_id_.empty()||section_dialog_)return;
    const auto id=workspace_.active_document_id();
    const auto* state=workspace_.open_assembly(id);
    if(!state)return;
    std::vector<workspace::truss::SketchInput> sources;
    try{sources=workspace::truss::sketches(workspace_,id,{state->session.document().name,{},id});}
    catch(const std::exception&){state_->setText(tr("Check the working plane and overlapping segments."));return;}
    assembly::FrameDefinition saved;
    if(frame_id.empty())saved.id=kernel::make_stable_id();
    else{
        const auto& frames=state->session.document().frames;
        auto found=std::ranges::find(frames,frame_id,&assembly::FrameDefinition::id);
        if(found==frames.end())return;
        saved=*found;
    }
    auto publish=[this,id,identity=state->runtime_identity,generation=state->session.data_generation()]
            (assembly::FrameDefinition frame,std::span<const fr::Member> members,const fr::StockPaths& paths){
        auto* current=workspace_.open_assembly(id);
        if(!current||current->runtime_identity!=identity||current->session.data_generation()!=generation||
           id!=workspace_.active_document_id())throw std::runtime_error("Frame source changed.");
        if(current->path.empty()||!std::filesystem::is_regular_file(current->path))
            throw std::runtime_error("Save the assembly first.");
        fr::publish(workspace_,*current,kernel_,std::move(frame),paths,members);
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    };
    auto* dialog=new FrameDialog(this,application_settings_.file_manager,std::move(sources),std::move(saved),publish);
    properties_dialog_=dialog;
    connect(dialog,&QDialog::finished,this,[this,dialog]{
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
        update_application_actions();rebuild_application_toolbar();
    });
    update_application_actions();rebuild_application_toolbar();dialog->show();
}
void AssemblyWorkspaceWindow::dissolve_frame(const std::string& id){
    auto* state=workspace_.open_assembly(workspace_.active_document_id());
    if(!state||properties_dialog_||!active_sketch_id_.empty())return;
    auto next=state->session.document();
    if(!std::erase_if(next.frames,[&](const auto& frame){return frame.id==id;}))return;
    state->session.commit(std::move(next));
    preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
}
} // namespace zima::app
