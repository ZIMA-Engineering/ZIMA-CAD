#include "assembly_workspace_window.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QToolButton>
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
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTabWidget>
#include <QTableWidget>
#include <QStackedLayout>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace zima::app {
namespace {
namespace fr=workspace::frame;
using fr::Joint;
QString position_number(int i){return QString::number(i+1).rightJustified(2,'0');}
QString stock_name(const fr::Settings& s){return QString::fromStdString(s.section.stock);}
// Both previews use the same solved outlines. Only their viewing frames differ.
struct PlanProjection {
    fr::Point origin,x,y;
    PlanProjection(const fr::Layout& g,fr::Point centre):origin(centre){
        using namespace kernel;
        y=dimension_sub(Vec3{0,0,1},dimension_scale(g.normal,g.normal.z));
        if(std::hypot(y.x,y.y,y.z)<1.e-8)y={0,1,0};
        y=dimension_unit(y);
        x=dimension_unit(dimension_cross(y,g.normal));
    }
    QPointF operator()(fr::Point v)const{
        v=kernel::dimension_sub(v,origin);
        return {kernel::dimension_dot(v,x),-kernel::dimension_dot(v,y)};
    }
};
class PlanView final : public QWidget {
public:
    fr::Layout graph;
    std::vector<fr::Member> members;
    std::map<int,QPointF> marks;
    int selected=-1,active=-1;
    bool node_mode=false;
    struct Pick { QRectF label; QPainterPath shape; };
    std::vector<Pick> picks;
    std::function<void(int)> choose_node,choose_member,choose_line;
    std::function<void()> overview;
    PlanView(){setMinimumSize(250,160);setObjectName("framePlan");}
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()!=Qt::LeftButton)return;
        double best=13.;
        int node=-1;
        for(auto [i,p]:marks){
            auto d=QLineF(p,e->position()).length();
            if(d<best){best=d;node=i;}
        }
        if(node>=0&&best<=6.)return choose_node(node);
        for(int i=int(picks.size())-1;i>=0;--i)
            if(picks[i].label.contains(e->position()))return choose_member(i);
        if(node>=0)return choose_node(node);
        const QRectF target(e->position()-QPointF(5,5),QSizeF(10,10));
        for(int i=int(picks.size())-1;i>=0;--i)
            if(picks[i].shape.intersects(target))return choose_line(i);
        overview();
    }
    void paintEvent(QPaintEvent*) override {
        using namespace kernel;
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        p.setRenderHint(QPainter::Antialiasing);
        marks.clear();picks.clear();
        if(graph.lines.empty())return;
        const PlanProjection project(graph,graph.nodes.front().location);
        QRectF box;
        for(const auto& m:members)for(auto v:m.outline)box|=QRectF(project(v),QSizeF(.01,.01));
        for(auto& n:graph.nodes)box|=QRectF(project(n.location),QSizeF(.01,.01));
        double factor=std::min((width()-48.)/box.width(),(height()-48.)/box.height());
        auto map=[&](Vec3 v){return QPointF(rect().center())+(project(v)-box.center())*factor;};
        const auto color=palette().highlight().color();
        // A T or cross node can lie exactly at the middle of a through
        // member. Put its number in the longest uninterrupted interval.
        const auto label_point=[&](int i,QPointF middle){
            const auto& stops=graph.stations[i];
            if(stops.size()<=2)return middle;
            QLineF longest;
            for(std::size_t j=1;j<stops.size();++j){
                QLineF span(map(graph.nodes[stops[j-1]].location),map(graph.nodes[stops[j]].location));
                if(span.length()>longest.length())longest=span;
            }
            return longest.center();
        };
        const int emphasized=node_mode?-1:selected;
        if(members.empty()){
            for(int i=0;i<int(graph.lines.size());++i){
                const auto& line=graph.lines[i];
                const QLineF axis(map(line.a),map(line.b));
                p.setPen(QPen(i==emphasized?color:palette().text().color(),i==emphasized?2.:1.));
                p.drawLine(axis);
                const auto text=position_number(i);
                const auto at=label_point(i,axis.center())+QPointF(5,-5);
                p.drawText(at,text);
                QPainterPath path(axis.p1());path.lineTo(axis.p2());
                picks.push_back({QRectF(p.fontMetrics().boundingRect(text)).translated(at).adjusted(-3,-3,3,3),
                    path});
            }
        }
        for(int i=0;i<int(members.size());++i){
            const auto& m=members[i];
            p.setPen(QPen(i==emphasized?color:m.manual?QColor("#e87447"):palette().text().color(),i==emphasized?2.:1.));
            QPolygonF shape;
            for(const auto& v:m.outline)shape<<map(v);
            p.drawPolygon(shape);
            auto centre=label_point(i,map(m.midpoint));
            p.fillRect(QRectF(centre-QPointF(15,9),QSizeF(30,18)),palette().base());
            const QRectF label(centre-QPointF(15,10),QSizeF(30,20));
            p.drawText(label,Qt::AlignCenter,position_number(i));
            QPainterPath path;path.addPolygon(shape);path.closeSubpath();
            path.setFillRule(Qt::WindingFill);
            picks.push_back({label,path});
        }
        for(int i=0;i<int(graph.nodes.size());++i){
            if(graph.nodes[i].kind==Joint::Free&&graph.nodes[i].sources.size()>1)continue;
            const auto where=map(graph.nodes[i].location);
            marks[i]=where;
            p.setBrush(node_mode&&i==active?color:palette().base().color());
            p.setPen(QPen(color,2));
            p.drawEllipse(where,5.,5.);
        }
    }
};

class SelectionDetail final : public QWidget {
    const PlanView& plan;
public:
    explicit SelectionDetail(const PlanView& source):plan(source){
        setMinimumSize(210,130);
        setObjectName("frameDetail");
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        p.setRenderHint(QPainter::Antialiasing);
        if(plan.members.empty()||plan.selected<0)return;
        const auto color=palette().highlight().color();
        const auto centre=QPointF(rect().center());
        if(plan.node_mode&&plan.active>=0){
            const auto& node=plan.graph.nodes[plan.active];
            const PlanProjection project(plan.graph,node.location);
            double radius=1.;
            for(auto i:node.sources){
                const auto& m=plan.members[i];
                const auto& s=m.settings;
                const double width=s.quarter_turn?s.section.height_mm:s.section.width_mm;
                radius=std::max(radius,1.8*width+node.gap_mm);
            }
            const auto scale=std::min(width(),height())/(2.*radius);
            for(auto i:node.sources){
                const auto& m=plan.members[i];
                QPolygonF shape;
                for(auto v:m.outline)shape<<centre+project(v)*scale;
                const auto ink=m.manual?QColor("#e87447"):palette().text().color();
                p.setPen(QPen(ink,1.5));
                p.drawPolygon(shape);
                const auto& line=plan.graph.lines[i];
                const auto a=project(line.a),b=project(line.b);
                auto dir=m.position.last==std::size_t(plan.active)?a-b:b-a;
                dir/=std::hypot(dir.x(),dir.y());
                const auto at=centre+dir*(radius*scale*.72);
                const QRectF label(at-QPointF(15,10),QSizeF(30,20));
                p.fillRect(label,palette().base());
                p.drawText(label,Qt::AlignCenter,position_number(int(i)));
            }
            p.setPen(QPen(color,1.5));
            p.drawEllipse(centre,3.,3.);
        }else{
            const auto& m=plan.members[plan.selected];
            PlanProjection project(plan.graph,m.midpoint);
            project.x=m.tangent;project.y=m.transverse;
            QPolygonF outline;
            for(auto v:m.outline)outline<<project(v);
            const auto box=outline.boundingRect();
            if(box.isEmpty())return;
            const auto factor=std::min((width()-56.)/box.width(),(height()-24.)/box.height());
            for(auto& q:outline)q=centre+(q-box.center())*factor;
            p.setPen(QPen(color,1.5));
            p.drawPolygon(outline);
            const auto bounds=outline.boundingRect();
            p.setPen(palette().text().color());
            p.drawText(QRectF(bounds.left()-26,centre.y()-10,22,20),Qt::AlignCenter,"1");
            p.drawText(QRectF(bounds.right()+4,centre.y()-10,22,20),Qt::AlignCenter,"2");
        }
    }
};

class FrameDialog final : public ui::PropertiesSubWindow {
    std::map<std::string,fr::SketchSource> inputs;
    std::map<std::pair<std::string,std::string>,std::string> pick_ids;
    std::set<std::string> inspected;
    std::string last_pick;
    int active{};
    QTableWidget* references=new QTableWidget(0,4);
    QLabel* mixed=new QLabel;
    std::vector<fr::Section> stock;
    std::map<fr::Position,fr::Settings> edits;
    std::map<fr::Position,fr::Position> pairs;
    std::vector<std::size_t> suggestions;
    fr::Settings defaults;
    QTreeWidget* tree=new QTreeWidget;
    QTreeWidgetItem *segments=new QTreeWidgetItem(tree),*profiles=new QTreeWidgetItem(tree),*nodes=new QTreeWidgetItem(tree);
    PlanView* view=new PlanView;
    SelectionDetail* detail=new SelectionDetail(*view);
    QTableWidget* rows=new QTableWidget;
    QTabWidget* modes=new QTabWidget;
    QLabel* status=new QLabel;
    QComboBox *whole_section=new QComboBox,*profile=new QComboBox,*joint=new QComboBox,*master=new QComboBox;
    std::array<QDoubleSpinBox*,2> gap_side{new QDoubleSpinBox,new QDoubleSpinBox};
    std::array<QLabel*,2> gap_label{new QLabel,new QLabel};
    QLabel* total_label=new QLabel;
    QDoubleSpinBox *gap=new QDoubleSpinBox,*first=new QDoubleSpinBox,*last=new QDoubleSpinBox;
    QCheckBox* whole_turn=new QCheckBox(tr("Rotate 90°"));
    QPushButton* all=new QPushButton(tr("Assign to all"));
    QPushButton* back=new QPushButton(tr("Back to overview"));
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
        if(view->members.empty())view->members=fr::solve(view->graph,defaults,edits);
        const auto& members=view->members;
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
    void fit_reference_rows(){
        // Let PropertiesSubWindow fit the dialog to its parent. Reserve the existing
        // preview height while the source list grows, then scroll just the list.
        const int base_height=std::clamp(parentWidget()->height()-200,730,1060);
        const int row=references->verticalHeader()->defaultSectionSize();
        const int notice=mixed->isHidden()?0:mixed->sizeHint().height()+content_layout()->spacing();
        const int room=parentWidget()->height()-(isVisible()?y():12)-base_height-notice;
        const int count=std::min(references->rowCount(),std::clamp(1+room/row,2,4));
        references->setFixedHeight(references->horizontalHeader()->sizeHint().height()+count*row+2*references->frameWidth());
        set_initial_size({1220,base_height+(count-1)*row+notice});
    }
    void refresh_input(){
        for(int row=0;row<references->rowCount();++row){
            auto* field=static_cast<ui::ReferenceCellItem*>(references->item(row,2));
            field->set_active_input(active==row);
            field->set_inspected(row<int(selected.size())&&inspected.contains(selected[row]));
        }
        references->viewport()->update();
        if(selection_changed)selection_changed();
    }
    void update_references(){
        references->setRowCount(0);
        references->setRowCount(int(selected.size())+1);
        for(int row=0;row<references->rowCount();++row){
            const bool filled=row<int(selected.size());
            const auto id=filled?selected[row]:std::string{};
            const auto found=inputs.find(id);
            const bool valid=found!=inputs.end();
            references->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
            references->item(row,0)->setTextAlignment(Qt::AlignCenter);
            auto* indicator=ui::build_reference_row_indicator([this,row]{
                if(row>=int(selected.size()))return;
                inspected.erase(selected[row]);
                selected.erase(selected.begin()+row);
                active=int(selected.size());last_pick.clear();
                rebuild();
            });
            ui::set_reference_row_populated(indicator,filled);
            indicator->setToolTip(filled?tr("Remove this source from the selection."):tr("Pick in the 3D view. Click a line to select its sketch."));
            if(filled)indicator->findChild<QPushButton*>()->setToolTip(indicator->toolTip());
            references->setCellWidget(row,1,indicator);
            auto* field=new ui::ReferenceCellItem;
            if(filled){
                field->set_reference(QString::fromStdString(id));
                field->setText(valid?QString::fromStdString(found->second.name):tr("Missing sketch"));
                field->set_missing(!valid);
            }else field->setText(tr("Vyberte…"));
            field->setToolTip(filled?field->text():indicator->toolTip());
            references->setItem(row,2,field);
            auto* eye=ui::build_reference_inspection_button(valid,inspected.contains(id),[this,id](bool on){
                last_pick.clear();
                if(on)inspected.insert(id);else inspected.erase(id);
                refresh_input();
            });
            references->setCellWidget(row,3,ui::centered_cell_widget(eye));
        }
        fit_reference_rows();
        references->doItemsLayout();
        if(active>=0)references->scrollToItem(references->item(active,2),QAbstractItemView::PositionAtBottom);
        refresh_input();
    }
    void rebuild(){
        if(busy)return;
        QScopedValueRollback guard(busy,true);
        const QSignalBlocker block(tree);
        qDeleteAll(segments->takeChildren());qDeleteAll(profiles->takeChildren());qDeleteAll(nodes->takeChildren());
        remember();missing=false;
        edits.clear();pairs.clear();suggestions.clear();
        view->selected=-1;view->node_mode=false;modes->setCurrentIndex(0);rows->setRowCount(0);
        view->marks.clear();view->picks.clear();
        view->graph={};view->members.clear();joint->clear();view->active=-1;
        std::vector<fr::Line> lines;
        bool arcs=false,local=false,skeleton=false;
        for(const auto& id:selected){
            const auto found=inputs.find(id);
            if(found==inputs.end()){missing=true;continue;}
            const auto& sk=found->second;
            if(sk.lines.front().source.occurrence.empty())local=true;else skeleton=true;
            for(const auto& line:sk.lines)if(line.arc.sweep)arcs=true;else lines.push_back(line);
        }
        mixed->setVisible(local&&skeleton);
        update_references();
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
            item->setToolTip(0,QString::fromStdString(inputs.at(line.source.sketch).name));
        }
        restore();
        for(int i=0;i<segments->childCount();++i){
            const auto& stops=view->graph.stations[i];
            const fr::Position pos{std::size_t(i),stops.front(),stops.back()};
            new QTreeWidgetItem(profiles,{profile_label(i,edits.contains(pos)?edits.at(pos):defaults)});
        }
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
            joint->addItem(title,i);
        }
        const bool ok=!view->graph.lines.empty();
        all->setEnabled(ok&&!stock.empty());
        back->hide();rows->hide();
        segments->setExpanded(true);profiles->setExpanded(true);nodes->setExpanded(true);
        modes->setTabEnabled(1,ok&&!stock.empty());modes->setTabEnabled(2,ok&&!stock.empty());
        if(ok)network();
        else{
            rows->setRowCount(0);
            status->setText(arcs?tr("Choose sketches with straight segments only."):
                lines.empty()?tr("Pick in the 3D view. Click a line to select its sketch."):tr("Check the working plane and overlapping segments."));
            view->update();
        }
        if(missing)status->setText(tr("Missing sketch geometry. Restore the sketch or deselect it to keep its parts independent."));
    }
    QString profile_label(int i,const fr::Settings& s)const{
        return tr("Profile %1").arg(position_number(i))+"  ·  "+stock_name(s)+(s.quarter_turn?"  90°":"");
    }
    void network(){
        const QSignalBlocker block(tree);
        tree->setCurrentItem(nullptr);tree->clearSelection();
        view->picks.clear();view->marks.clear();
        view->selected=-1;view->active=-1;view->node_mode=false;
        rows->hide();back->hide();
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
            profiles->child(i)->setText(0,profile_label(i,m.settings));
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
        if(view->node_mode)rows->clearSelection();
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
        update_gap();
        detail->update();view->update();
    }
    void update_gap(){
        if(view->active<0)return;
        const QScopedValueRollback guard(busy,true);
        const auto& n=view->graph.nodes[view->active];
        const bool split=n.kind==Joint::Mitre;
        total_label->setText(split?tr("Total gap"):tr("Weld gap"));
        gap->setEnabled(split||n.through.has_value());
        const auto distances=split?fr::mitre_gaps(n,view->members):std::array<double,2>{};
        const auto total=split?distances[0]+distances[1]:n.gap_mm;
        gap->setRange(std::min(0.,total),std::max(1.e6,total));
        gap->setValue(total);
        for(int i:{0,1}){
            gap_label[i]->setVisible(split);gap_side[i]->setVisible(split);
            if(!split)continue;
            gap_label[i]->setText(tr("Profile %1").arg(position_number(int(n.sources[i]))));
            // A positive axial correction can already extend beyond the plane.
            gap_side[i]->setRange(std::min(0.,distances[i]),std::max(1.e6,distances[i]));
            gap_side[i]->setValue(distances[i]);
        }
    }
public:
    std::function<void()> selection_changed;
    void finish_input(){
        active=-1;last_pick.clear();
        refresh_input();
    }
    const std::string* offer(const viewer::ViewerCandidate& c)const{
        if(active<0||c.geometry!=viewer::CandidateGeometry::Display||
            (c.kind!=viewer::CandidateKind::SketchSegment&&c.kind!=viewer::CandidateKind::SketchCurve))return nullptr;
        const auto it=pick_ids.find({c.instance_path,c.owner_id});
        return it==pick_ids.end()?nullptr:&it->second;
    }
    void pick(const viewer::ViewerCandidate& c){
        const auto* id=offer(c);
        if(!id)return;
        if(std::ranges::find(selected,*id)!=selected.end())return;
        if(active==int(selected.size()))selected.push_back(*id);
        else{inspected.erase(selected[active]);selected[active]=*id;}
        last_pick=*id;
        active=int(selected.size());
        rebuild();
    }
    std::set<viewer::EdgeKey> highlights()const{
        std::set<viewer::EdgeKey> keys;
        for(const auto& id:selected)if(inspected.contains(id)||id==last_pick){
            const auto& sk=inputs.at(id);
            for(const auto& line:sk.lines){
                keys.insert({sk.sketch,(line.arc.sweep?"arc:":"segment:")+line.source.segment,sk.occurrence});
                keys.insert({sk.sketch,"point:"+line.first_point,sk.occurrence});
                keys.insert({sk.sketch,"point:"+line.second_point,sk.occurrence});
            }
        }
        return keys;
    }
    FrameDialog(QWidget* parent,const FileManagerPreferences& preferences,std::vector<fr::SketchSource> sources,
            const std::string& prefix,
            assembly::FrameDefinition saved,Commit callback)
        :PropertiesSubWindow(tr("Frame structure"),parent),original(std::move(saved)),commit(std::move(callback)),selected(original.sketches){
        for(auto& sk:sources){
            sk.occurrence=prefix+sk.occurrence;
            pick_ids.emplace(SourceKey{sk.occurrence,sk.sketch},sk.id);
            inputs.emplace(sk.id,std::move(sk));
        }
        active=selected.empty()?0:-1;
        for(const auto& p:original.positions)cached.emplace(SourceKey{p.sketch,p.segment},p);
        for(const auto& g:original.gaps)gaps[g.supports]=g.distance;
        setObjectName("frameLayoutDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);
        load_sections(preferences);
        auto* body=content_layout();
        auto* note=new QLabel(tr("OK creates the parts beside the saved assembly. Deselected sketches keep their parts as independent components."));
        note->setWordWrap(true);body->addWidget(note);
        references->setObjectName("frameSketchReferences");
        references->setHorizontalHeaderLabels({"#",{},tr("Sketches"),{}});
        references->verticalHeader()->hide();references->verticalHeader()->setDefaultSectionSize(34);
        references->setSelectionMode(QAbstractItemView::NoSelection);
        references->setEditTriggers(QAbstractItemView::NoEditTriggers);
        for(int col:{0,1,3}){
            references->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);
            references->setColumnWidth(col,col==0?28:34);
        }
        references->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        ui::install_reference_cell_delegate(references);
        connect(references,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(column==2){active=row;last_pick.clear();refresh_input();}
        });
        body->addWidget(references);
        mixed->setObjectName("frameMixedSources");mixed->setWordWrap(true);
        mixed->setText(tr("This frame combines assembly and skeleton sketches. Check that they lie in the same plane."));
        body->addWidget(mixed);
        auto* top=new QHBoxLayout;
        tree->setObjectName("frameSources");tree->setHeaderHidden(true);tree->setMinimumWidth(320);
        tree->setMaximumWidth(340);tree->setMinimumHeight(190);tree->setUniformRowHeights(true);
        segments->setText(0,tr("Members"));profiles->setText(0,tr("Profiles"));nodes->setText(0,tr("Nodes"));
        top->addWidget(tree);top->addWidget(view,1);
        body->addLayout(top,2);
        auto* solver=new QWidget;
        auto* editor=new QHBoxLayout(solver);
        editor->addWidget(detail,2);
        auto* controls=new QStackedLayout;
        editor->addLayout(controls,3);
        auto page=[&]{
            auto* widget=new QWidget;
            controls->addWidget(widget);
            return new QHBoxLayout(widget);
        };
        auto* sections=page();
        auto* lengths=page();
        auto* joint_page=new QWidget;
        controls->addWidget(joint_page);
        auto* joint_form=new QVBoxLayout(joint_page);
        auto* joints=new QHBoxLayout;
        joint_form->addLayout(joints);
        auto* section_name=new QLabel;
        auto* line_name=new QLabel;
        auto* post=new QWidget;
        auto* pairing=new QHBoxLayout(post);
        modes->setObjectName("frameModes");
        auto* help=new QLabel(tr("One sketch segment makes one member. Split a segment in the source sketch to end it at a joint."));
        help->setWordWrap(true);
        auto* hint=new QLabel(tr("Click a line to edit a member, a number to change its profile or a point to edit a joint."));
        hint->setWordWrap(true);
        auto* overview=new QWidget;
        auto* global=new QVBoxLayout(overview);
        global->addWidget(help);
        global->addWidget(hint);
        auto* tools=new QHBoxLayout;
        global->addLayout(tools);
        tools->addWidget(new QLabel(tr("All members")));
        whole_section->setObjectName("frameAllSection");
        whole_section->setModel(profile->model());
        const auto& initial=original.positions.empty()?defaults.section.stock:original.positions.front().section;
        whole_section->setCurrentIndex(whole_section->findText(QString::fromStdString(initial)));
        whole_turn->setChecked(!original.positions.empty()&&original.positions.front().quarter_turn);
        all->setObjectName("frameAssignAll");
        tools->addWidget(whole_section,1);tools->addWidget(whole_turn);tools->addWidget(all);
        modes->addTab(overview,tr("Network"));
        back->setObjectName("frameBack");
        modes->setCornerWidget(back,Qt::TopRightCorner);
        view->overview=[this]{modes->setCurrentIndex(0);};
        connect(back,&QPushButton::clicked,this,view->overview);
        modes->addTab(solver,tr("Properties"));modes->addTab(post,tr("Postprocessing"));
        body->addWidget(modes);
        auto field=[](QHBoxLayout* layout,const QString& name,QWidget* widget){
            layout->addWidget(new QLabel(name));
            layout->addWidget(widget);
        };
        profile->setObjectName("frameSection");profile->setMinimumContentsLength(14);
        profile->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        sections->addWidget(section_name);sections->addWidget(profile,1);
        sections->addWidget(turn);
        for(auto* value:{gap,first,last}){
            value->setRange(value==gap?0.:-1.e6,1.e6);
            value->setDecimals(3);value->setSuffix(" mm");value->setKeyboardTracking(false);
        }
        joint->setObjectName("frameJoint");
        gap->setObjectName("frameGap");first->setObjectName("frameFirst");last->setObjectName("frameLast");
        field(joints,tr("Joint"),joint);
        joints->addWidget(total_label);joints->addWidget(gap);
        auto* sides=new QHBoxLayout;
        joint_form->addLayout(sides);
        for(int i:{0,1}){
            auto* side=gap_side[i];
            side->setObjectName(i?"frameGapB":"frameGapA");
            side->setRange(0.,1.e6);
            side->setDecimals(4);side->setSuffix(" mm");side->setKeyboardTracking(false);
            sides->addWidget(gap_label[i]);sides->addWidget(side,1);
            connect(side,&QDoubleSpinBox::valueChanged,this,[this,i](double value){
                if(busy||!view->node_mode||view->active<0)return;
                auto& n=view->graph.nodes.at(view->active);
                if(n.kind!=Joint::Mitre)return;
                auto distances=fr::mitre_gaps(n,view->members);
                distances[i]=value;
                fr::set_mitre_gaps(n,view->members,edits,distances);
                calculate();
            });
        }
        lengths->addWidget(line_name);field(lengths,tr("Correction 1"),first);field(lengths,tr("Correction 2"),last);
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
        // One editor per selection. Keep the table's position and node IDs
        // independent, including when a source line passes through a joint.
        const auto inspect=[this,controls,section_name,line_name](QTreeWidgetItem* item){
            if(busy||!item||!item->parent())return;
            auto* group=item->parent();
            const int row=group->indexOfChild(item);
            if(!modes->isTabEnabled(1))return;
            if(modes->currentIndex()!=1){
                const QSignalBlocker block(tree);
                tree->setCurrentItem(item);
                modes->setCurrentIndex(1);
                return;
            }
            const QScopedValueRollback guard(busy,true);
            group->setExpanded(true);
            tree->setCurrentItem(item);tree->scrollToItem(item);
            if(group==nodes){
                controls->setCurrentIndex(2);
                joint->setCurrentIndex(joint->findData(item->data(0,Qt::UserRole)));
                rows->clearSelection();
                view->node_mode=true;
            }else{
                controls->setCurrentIndex(group==segments?1:0);
                section_name->setText(tr("Profile %1").arg(position_number(row)));
                line_name->setText(tr("Line %1").arg(position_number(row)));
                rows->setCurrentCell(row,0);rows->selectRow(row);
                view->node_mode=false;
            }
            fields();
        };
        connect(tree,&QTreeWidget::currentItemChanged,this,inspect);
        connect(tree,&QTreeWidget::itemClicked,this,[this,inspect](QTreeWidgetItem* item){
            if(modes->currentIndex()!=1)inspect(item);
        });
        connect(rows,&QTableWidget::currentCellChanged,this,[this,inspect]{
            if(busy||rows->currentRow()<0)return;
            if(modes->currentIndex()==1)inspect(profiles->child(rows->currentRow()));
            else{
                fields();
                const QSignalBlocker block(tree);
                tree->setCurrentItem(profiles->child(rows->currentRow()));
            }
        });
        connect(rows,&QTableWidget::cellClicked,this,[this,inspect](int row,int){
            if(modes->currentIndex()==1&&tree->currentItem()!=profiles->child(row))inspect(profiles->child(row));
        });
        connect(modes,&QTabWidget::currentChanged,this,[this,inspect](int tab){
            if(busy)return;
            if(!tab){network();return;}
            finish_input();
            rows->show();back->show();
            {
                const QScopedValueRollback guard(busy,true);
                view->node_mode=false;
                if(view->members.empty())calculate();else refresh();
                if(tab==2){
                    rows->selectRow(rows->currentRow());
                    tree->setCurrentItem(profiles->child(rows->currentRow()));
                }
            }
            if(tab==1){
                auto* item=tree->currentItem();
                inspect(item&&item->parent()?item:profiles->child(rows->currentRow()));
            }
        });
        view->choose_line=[this,inspect](int i){inspect(segments->child(i));};
        view->choose_member=[this,inspect](int i){inspect(profiles->child(i));};
        view->choose_node=[this,inspect](int i){inspect(nodes->child(joint->findData(i)));};
        connect(joint,&QComboBox::currentIndexChanged,this,[this](int row){
            if(!busy&&row>=0)view->choose_node(joint->itemData(row).toInt());
        });
        auto change=[this](int end){
            if(busy||view->selected<0||profile->currentIndex()<0||view->members.empty())return;
            const auto& m=view->members.at(view->selected);
            auto settings=m.settings;
            if(end>=0)settings.correction_mm[end]=end?last->value():first->value();
            else{
                settings.section=stock.at(profile->currentIndex());
                settings.quarter_turn=turn->isChecked();
            }
            edits[m.position]=std::move(settings);
            calculate();
        };
        connect(first,&QDoubleSpinBox::valueChanged,this,[change]{change(0);});
        connect(last,&QDoubleSpinBox::valueChanged,this,[change]{change(1);});
        connect(turn,&QCheckBox::toggled,this,[change]{change(-1);});
        connect(profile,&QComboBox::currentIndexChanged,this,[change]{change(-1);});
        connect(all,&QPushButton::clicked,this,[this]{
            if(whole_section->currentIndex()<0)return;
            defaults.section=stock.at(whole_section->currentIndex());defaults.quarter_turn=whole_turn->isChecked();
            for(auto& [key,s]:edits){s.section=defaults.section;s.quarter_turn=defaults.quarter_turn;}
            calculate();network();
        });
        connect(gap,&QDoubleSpinBox::valueChanged,this,[this](double v){
            if(busy||view->active<0)return;
            auto& n=view->graph.nodes.at(view->active);
            if(n.kind==Joint::Mitre)fr::set_mitre_gaps(n,view->members,edits,{v*.5,v*.5});
            else if(n.through)n.gap_mm=v;
            else return;
            calculate();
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
    std::vector<fr::SketchSource> sources;
    try{sources=fr::sketch_sources(workspace_,id);}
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
    };
    const auto prefix=workspace_.active_occurrence_path();
    auto* dialog=new FrameDialog(this,application_settings_.file_manager,std::move(sources),prefix,std::move(saved),publish);
    properties_dialog_=dialog;properties_dialog_instance_path_=prefix;
    tree_->setProperty("commandSelectionActive",true);
    viewer_->clear_selection();
    viewer_->set_selection_contract({viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve});
    viewer_->set_candidate_filter([dialog](const auto& c){return dialog->offer(c)!=nullptr;},false);
    dialog->selection_changed=[this,dialog]{
        viewer_->clear_selection();
        viewer_->set_constraint_reference_highlights({},dialog->highlights());
    };
    feature_reference_pick_=[this,dialog](const auto& c){dialog->pick(c);viewer_->clear_selection();};
    feature_reference_end_=[dialog]{dialog->finish_input();};
    connect(dialog,&QDialog::finished,this,[this,dialog](int result){
        dialog->selection_changed={};feature_reference_pick_={};feature_reference_end_={};
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();
        viewer_->set_constraint_reference_highlights({},{});viewer_->set_candidate_filter({});
        viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
        if(result==QDialog::Accepted)refresh_tabs();
        preserve_view_on_refresh_=true;refresh_scene();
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
